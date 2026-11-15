#!/usr/bin/env python3
"""Own one test process group and a bus with no desktop service activation."""
import ctypes
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time


def check_test_session():
    root = Path(os.environ['AWM_TEST_ROOT'])
    if int((root / 'session.pid').read_text()) != os.getsid(0):
        raise ValueError('Caller is not in the supervised test session')


def terminate_owned_process(pid):
    """Signal through a pidfd, only inside the caller's private test session."""
    check_test_session()
    fd = os.pidfd_open(pid)
    try:
        if pid == os.getpid() or os.getsid(pid) != os.getsid(0):
            raise ValueError('Refusing to signal a process outside this test session')
        signal.pidfd_send_signal(fd, signal.SIGTERM)
    finally:
        os.close(fd)


def reap_owned_children():
    """Subreaper adoption also covers test descendants that called setsid()."""
    started = time.monotonic()
    children_file = Path(f'/proc/{os.getpid()}/task/{os.getpid()}/children')
    while time.monotonic() - started < 3:
        try:
            while os.waitpid(-1, os.WNOHANG)[0]:
                pass
        except ChildProcessError:
            return True
        children = children_file.read_text().split()
        for child in children:
            fd = None
            try:
                fd = os.pidfd_open(int(child))
                # Check kernel parentage after acquiring the stable reference.
                status = Path(f'/proc/{child}/status').read_text().splitlines()
                parent = next(line.split()[1] for line in status if line.startswith('PPid:'))
                if int(parent) == os.getpid():
                    sig = signal.SIGTERM if time.monotonic() - started < .3 else signal.SIGKILL
                    signal.pidfd_send_signal(fd, sig)
            except (ProcessLookupError, FileNotFoundError):
                pass
            finally:
                if fd is not None:
                    os.close(fd)
        time.sleep(.02)
    print('ERROR test children did not exit: ' + children_file.read_text(), file=sys.stderr)
    return False


def mounts():
    result = {}
    for line in Path('/proc/self/mountinfo').read_text().splitlines():
        fields = line.split()
        path = fields[4]
        for code, char in [('040', ' '), ('011', '\t'), ('012', '\n'), ('134', '\\')]:
            path = path.replace('\\' + code, char)
        result[path] = fields[fields.index('-') + 1]
    return result


def cleanup_mounts(root):
    # Only the exact GVFS mount in the freshly allocated private runtime.
    target = str(root / 'runtime/gvfs')
    if mounts().get(target) == 'fuse.gvfsd-fuse':
        for flags in (['-u'], ['-uz']):
            try:
                subprocess.run(['fusermount3', *flags, '--', target], check=False, timeout=5)
            except (OSError, subprocess.TimeoutExpired) as error:
                print('Unmount failed: ' + str(error), file=sys.stderr)
            if target not in mounts():
                break
    residual = [p for p in mounts() if p.startswith(str(root) + '/')]
    if residual:
        print('ERROR residual mounts: ' + repr(residual), file=sys.stderr)
        return False
    return True


def main():
    # An inherited SIG_IGN would auto-reap the leader and invalidate WNOWAIT.
    signal.signal(signal.SIGCHLD, signal.SIG_DFL)
    # Adopt orphaned grandchildren, including children of dbus-run-session.
    if ctypes.CDLL(None, use_errno=True).prctl(36, 1, 0, 0, 0) != 0:
        raise OSError(ctypes.get_errno(), "PR_SET_CHILD_SUBREAPER")
    prefix, *command = sys.argv[1:]
    if prefix not in ('awm-csd-test.', 'awm-deploy-apps.', 'awm-session-test.') or not command:
        raise SystemExit('Expected allowed prefix and command')
    root = Path(tempfile.mkdtemp(prefix=prefix, dir='/tmp'))
    env = os.environ.copy()
    for name, directory in [('HOME', 'home'), ('XDG_CONFIG_HOME', 'config-home'),
                            ('XDG_CACHE_HOME', 'cache'), ('XDG_DATA_HOME', 'data'),
                            ('XDG_RUNTIME_DIR', 'runtime')]:
        path = root / directory
        path.mkdir(mode=0o700)
        env[name] = str(path)
    # Deliberately no standard_session_servicedirs, includes or systemd activation.
    config = root / 'bus.conf'
    config.write_text(f'''<busconfig><type>session</type><listen>unix:path={root}/runtime/bus</listen>
<auth>EXTERNAL</auth><policy context="default"><allow send_destination="*"/>
<allow receive_sender="*"/><allow own="*"/></policy></busconfig>''')
    for name in ('DBUS_SESSION_BUS_ADDRESS', 'DBUS_SESSION_BUS_PID', 'AT_SPI_BUS_ADDRESS',
                 'DBUS_STARTER_ADDRESS', 'DBUS_STARTER_BUS_TYPE'):
        env.pop(name, None)
    env.update(AWM_TEST_ROOT=str(root), GIO_USE_VFS='local',
               GIO_USE_VOLUME_MONITOR='unix', GTK_USE_PORTAL='0', NO_AT_BRIDGE='1')
    caught = []
    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, lambda number, frame: caught.append(number))
    child = None
    status = 1
    try:
        child = subprocess.Popen([sys.executable, str(Path(__file__).resolve()),
                                  '--session-exec', str(config), *command],
                                 env=env, start_new_session=True)
        # waitid WNOWAIT retains the leader PID until group cleanup (no PID reuse).
        while not caught:
            if os.waitid(os.P_PID, child.pid, os.WEXITED | os.WNOHANG | os.WNOWAIT):
                break
            time.sleep(.05)
        if caught:
            status = 128 + caught[0]
        else:
            info = os.waitid(os.P_PID, child.pid, os.WEXITED | os.WNOWAIT)
            status = info.si_status if info.si_code == os.CLD_EXITED else 128 + info.si_status
    finally:
        if child:
            for sig in (signal.SIGTERM, signal.SIGKILL):
                try:
                    os.killpg(child.pid, sig)
                except ProcessLookupError:
                    pass
                if sig == signal.SIGTERM:
                    time.sleep(.3)
            child.wait()
            if not reap_owned_children():
                status = 1
        if not cleanup_mounts(root):
            status = 1
        print('Evidence: ' + str(root), flush=True)
    return status


if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == '--session-exec':
        if os.getsid(0) != os.getpid():
            raise SystemExit('Session bootstrap must be a new session leader')
        root = Path(os.environ['AWM_TEST_ROOT'])
        (root / 'session.pid').write_text(str(os.getpid()))
        os.execvp('dbus-run-session', ['dbus-run-session', '--config-file=' + sys.argv[2],
                                     '--', *sys.argv[3:]])
    elif len(sys.argv) == 2 and sys.argv[1] == '--check-session':
        try:
            check_test_session()
        except (KeyError, OSError, ValueError):
            sys.exit(1)
    elif len(sys.argv) == 3 and sys.argv[1] == '--terminate':
        try:
            terminate_owned_process(int(sys.argv[2]))
        except ProcessLookupError:
            pass
    else:
        sys.exit(main())
