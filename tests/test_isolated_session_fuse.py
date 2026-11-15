#!/usr/bin/env python3
"""Opt-in real GVFS/FUSE tests. Use AWM_REAL_FUSE_TESTS=1 explicitly."""
import errno
import importlib.util
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import time
import unittest

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('isolated_session', HERE / 'isolated_session.py')
session = importlib.util.module_from_spec(spec)
spec.loader.exec_module(session)


def fixture(mode):
    session.check_test_session()
    root = Path(os.environ['AWM_TEST_ROOT'])
    print(json.dumps({'root': str(root)}), flush=True)
    target = root / 'runtime/gvfs'
    target.mkdir()
    # Explicit daemons on the private bus; never use --replace or the user bus.
    daemon_log = (root / 'gvfsd.log').open('w')
    fuse_log = (root / 'fuse.log').open('w')
    subprocess.Popen(['/usr/libexec/gvfsd', '--no-fuse'], stdout=daemon_log, stderr=subprocess.STDOUT)
    for _ in range(100):
        result = subprocess.run(['dbus-send', '--session', '--print-reply',
            '--dest=org.freedesktop.DBus', '/org/freedesktop/DBus',
            'org.freedesktop.DBus.NameHasOwner', 'string:org.gtk.vfs.Daemon'], capture_output=True)
        if b'boolean true' in result.stdout:
            break
        time.sleep(.05)
    else:
        raise RuntimeError('Private gvfsd did not register')
    fuse = subprocess.Popen(['/usr/libexec/gvfsd-fuse', '-f', str(target)],
                            stdout=fuse_log, stderr=subprocess.STDOUT)
    for _ in range(100):
        if session.mounts().get(str(target)) == 'fuse.gvfsd-fuse':
            break
        if fuse.poll() is not None:
            raise RuntimeError('Private FUSE daemon exited: ' + (root / 'fuse.log').read_text())
        time.sleep(.05)
    else:
        raise RuntimeError('Private GVFS mount did not appear')
    print(json.dumps({'mounted': str(target)}), flush=True)
    if mode == 'stale':
        fuse.kill()
        fuse.wait(timeout=5)
        try:
            os.statvfs(target)
        except OSError as error:
            if error.errno != errno.ENOTCONN:
                raise
            print('CONFIRMED ENOTCONN on private GVFS mount', flush=True)
        else:
            raise AssertionError('Expected disconnected FUSE endpoint')
        return 7
    if mode == 'wait':
        time.sleep(60)
    return 7 if mode == 'failure' else 0


@unittest.skipUnless(os.environ.get('AWM_REAL_FUSE_TESTS') == '1', 'Real FUSE requires explicit opt-in')
class RealFuseTest(unittest.TestCase):
    def run_case(self, mode, sig=None):
        self.assertTrue(Path('/dev/fuse').exists(), '/dev/fuse is unavailable')
        before = set(Path('/proc/self/mountinfo').read_text().splitlines())
        p = subprocess.Popen([sys.executable, str(HERE / 'isolated_session.py'),
            'awm-session-test.', sys.executable, str(Path(__file__).resolve()), '--fixture', mode],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
        root = None
        output = ''
        try:
            # Each fixture reports only its freshly allocated supervisor root.
            for key in ('root', 'mounted'):
                if not select.select([p.stdout], [], [], 15)[0]:
                    self.fail('Fixture readiness timeout: ' + output)
                line = p.stdout.readline().decode()
                output += line
                event = json.loads(line)
                self.assertIn(key, event)
                if key == 'root':
                    root = Path(event['root'])
            if sig:
                p.send_signal(sig)
            rest, _ = p.communicate(timeout=15)
            output += rest.decode()
            expected = 128 + sig if sig else (7 if mode in ('failure', 'stale') else 0)
            self.assertEqual(p.returncode, expected, output)
            if mode == 'stale':
                self.assertIn('CONFIRMED ENOTCONN', output)
            self.assertFalse(any(path.startswith(str(root) + '/') for path in session.mounts()))
            after = set(Path('/proc/self/mountinfo').read_text().splitlines())
            self.assertTrue(before.issubset(after), 'A pre-existing mount disappeared')
            print(output.strip(), flush=True)
        finally:
            if p.poll() is None:
                p.terminate()
                p.wait(timeout=15)
            p.stdout.close()
            # Recovery is limited to the exact root just reported by our fixture.
            if root is not None:
                self.assertTrue(session.cleanup_mounts(root))

    def test_normal_exit(self): self.run_case('normal')
    def test_failure(self): self.run_case('failure')
    def test_disconnected_endpoint(self): self.run_case('stale')
    def test_sigint(self): self.run_case('wait', signal.SIGINT)
    def test_sigterm(self): self.run_case('wait', signal.SIGTERM)
    def test_sighup(self): self.run_case('wait', signal.SIGHUP)


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--fixture':
        sys.exit(fixture(sys.argv[2]))
    unittest.main()
