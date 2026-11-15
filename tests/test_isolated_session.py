#!/usr/bin/env python3
"""Controlled integration tests; never use the desktop bus or existing mounts."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import time
import unittest
from unittest import mock
import importlib.util

spec = importlib.util.spec_from_file_location("isolated_session", Path(__file__).with_name("isolated_session.py"))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

HELPER = str(Path(__file__).with_name('isolated_session.py'))


class SessionTest(unittest.TestCase):
    def run_case(self, status=0, sig=None, crash=False, detached=False, stubborn=False, ignore_chld=False):
        before = Path('/proc/self/mountinfo').read_text()
        code = '''import os, pathlib, subprocess, time, sys
root = pathlib.Path(os.environ['AWM_TEST_ROOT'])
args = ['sleep', '60']
if sys.argv[4] == 'stubborn':
    args = [sys.executable, '-c', 'import signal,time; signal.signal(signal.SIGTERM, signal.SIG_IGN); time.sleep(60)']
p = subprocess.Popen(args, start_new_session=sys.argv[3] == 'detached')
(root / 'payload.pid').write_text(str(os.getpid()))
(root / 'child.pid').write_text(str(p.pid))
(root / 'ready').touch()
time.sleep(60 if sys.argv[2] == 'wait' else .3)
sys.exit(int(sys.argv[1]))
'''
        p = subprocess.Popen([sys.executable, HELPER, 'awm-session-test.',
                              sys.executable, '-c', code, str(status),
                              'wait' if sig or crash else 'exit',
                              'detached' if detached else 'grouped',
                              'stubborn' if stubborn else 'normal'], stdout=subprocess.PIPE, text=True,
                              preexec_fn=(lambda: signal.signal(signal.SIGCHLD, signal.SIG_IGN))
                              if ignore_chld else None)
        self.addCleanup(p.stdout.close)
        def stop():
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=10)
        self.addCleanup(stop)
        # Discover only the directory created by this supervisor, via its child env.
        root = None
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline and p.poll() is None:
            children = Path(f'/proc/{p.pid}/task/{p.pid}/children').read_text().split()
            for pid in children:
                try:
                    entries = Path(f'/proc/{pid}/environ').read_bytes().split(b'\0')
                    for entry in entries:
                        if entry.startswith(b'AWM_TEST_ROOT='):
                            root = Path(os.fsdecode(entry.split(b'=', 1)[1]))
                except (FileNotFoundError, ProcessLookupError):
                    pass
            if root and (root / 'ready').exists():
                break
            time.sleep(.01)
        self.assertIsNotNone(root)
        self.assertTrue((root / 'ready').exists())
        if crash:
            os.kill(int((root / 'payload.pid').read_text()), signal.SIGKILL)
        if sig:
            p.send_signal(sig)
        output, _ = p.communicate(timeout=10)
        self.assertEqual(p.returncode, 128 + sig if sig else (137 if crash else status), output)
        pid = (root / 'child.pid').read_text()
        stat = Path(f'/proc/{pid}/stat')
        self.assertFalse(stat.exists(), "Descendant must be terminated and reaped")
        self.assertIn(str(root / 'runtime/bus'), (root / 'bus.conf').read_text())
        self.assertFalse((root / 'runtime/bus').exists(), "Private bus socket must be removed")
        self.assertFalse(any(str(root) in line for line in Path('/proc/self/mountinfo').read_text().splitlines()))
        # No unmounting of any pre-existing filesystem.
        after = Path('/proc/self/mountinfo').read_text().splitlines()
        self.assertTrue(set(before.splitlines()).issubset(after))

    def test_no_desktop_activation(self):
        p = subprocess.run([sys.executable, HELPER, 'awm-session-test.',
            'dbus-send', '--session', '--print-reply', '--dest=org.freedesktop.DBus',
            '/org/freedesktop/DBus', 'org.freedesktop.DBus.StartServiceByName',
            'string:org.gtk.vfs.Daemon', 'uint32:0'], capture_output=True, text=True, timeout=10)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn('org.freedesktop.DBus.Error.ServiceUnknown', p.stderr)

    def test_mountinfo_escapes_and_type(self):
        with mock.patch.object(Path, 'read_text', return_value=
                '1 0 0:1 / /tmp/with\\040space/runtime/gvfs rw - fuse.gvfsd-fuse gvfs rw\n'
                '2 0 0:2 / /run/user/1000/gvfs rw - fuse.gvfsd-fuse gvfs rw\n'):
            self.assertEqual(module.mounts(), {'/tmp/with space/runtime/gvfs': 'fuse.gvfsd-fuse',
                                             '/run/user/1000/gvfs': 'fuse.gvfsd-fuse'})

    def test_unmount_scope(self):
        root = Path('/tmp/awm-session-test.owned')
        target = str(root / 'runtime/gvfs')
        legitimate = {'/run/user/1000/gvfs': 'fuse.gvfsd-fuse',
                      '/home/test-user/OneDrive': 'fuse.onedriver',
                      '/tmp/awm-session-test.other/runtime/gvfs': 'fuse.gvfsd-fuse'}
        with mock.patch.object(module, 'mounts', side_effect=[
                dict(legitimate, **{target: 'fuse.gvfsd-fuse'}), legitimate, legitimate]), \
                mock.patch.object(module.subprocess, 'run') as run:
            self.assertTrue(module.cleanup_mounts(root))
            run.assert_called_once_with(['fusermount3', '-u', '--', target],
                                        check=False, timeout=5)
        with mock.patch.object(module, 'mounts', return_value=legitimate), \
                mock.patch.object(module.subprocess, 'run') as run:
            self.assertTrue(module.cleanup_mounts(root))
            run.assert_not_called()
        for filesystem in ('ext4', 'fuse.onedriver', 'fuse.portal'):
            with mock.patch.object(module, 'mounts', return_value={target: filesystem}), \
                    mock.patch.object(module.subprocess, 'run') as run, \
                    mock.patch.object(module.sys, 'stderr'):
                self.assertFalse(module.cleanup_mounts(root))
                run.assert_not_called()

    def test_inherited_sigchld_ignored(self): self.run_case(ignore_chld=True)
    def test_payload_killed(self): self.run_case(crash=True)
    def test_detached_descendant(self): self.run_case(detached=True)
    def test_term_ignored(self): self.run_case(detached=True, stubborn=True)

    def test_external_process_is_untouched(self):
        with subprocess.Popen(['sleep', '60'], start_new_session=True) as sentinel:
            try:
                p = subprocess.run([sys.executable, HELPER, 'awm-session-test.',
                    sys.executable, HELPER, '--terminate', str(sentinel.pid)],
                    capture_output=True, text=True, timeout=10)
                self.assertNotEqual(p.returncode, 0)
                self.assertIn('outside this test session', p.stderr)
                self.assertIsNone(sentinel.poll())
            finally:
                sentinel.terminate()

    def test_lazy_unmount_fallback(self):
        root = Path('/tmp/awm-session-test.owned')
        target = str(root / 'runtime/gvfs')
        owned = {target: 'fuse.gvfsd-fuse'}
        with mock.patch.object(module, 'mounts', side_effect=[owned, owned, {}, {}]), \
                mock.patch.object(module.subprocess, 'run') as run:
            self.assertTrue(module.cleanup_mounts(root))
            self.assertEqual(run.call_args_list, [
                mock.call(['fusermount3', '-u', '--', target], check=False, timeout=5),
                mock.call(['fusermount3', '-uz', '--', target], check=False, timeout=5)])

    def test_unmount_failure_is_reported(self):
        root = Path('/tmp/awm-session-test.owned')
        owned = {str(root / 'runtime/gvfs'): 'fuse.gvfsd-fuse'}
        with mock.patch.object(module, 'mounts', return_value=owned), \
                mock.patch.object(module.subprocess, 'run', side_effect=OSError('unavailable')), \
                mock.patch.object(module.sys, 'stderr'):
            self.assertFalse(module.cleanup_mounts(root))

    def test_success(self): self.run_case()
    def test_failure(self): self.run_case(7)
    def test_term(self): self.run_case(sig=signal.SIGTERM)
    def test_int(self): self.run_case(sig=signal.SIGINT)
    def test_hup(self): self.run_case(sig=signal.SIGHUP)


if __name__ == '__main__':
    unittest.main()
