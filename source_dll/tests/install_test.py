"""install.py on a made-up server: a new installation, an upgrade, an upgrade that fails half way, and what it refuses."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[2]
PROGRAM = ('config.ini', 'antifake.pas', 'antifake_dll.dll', 'antifake_dll.so')


class Install(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.server = self.root / 'server'
        self.server.mkdir()
        (self.server / 'server.ini').write_text('[NETWORK]\n')
        self.there = self.server / 'scripts' / 'AntiFake-Extended'

    def tearDown(self):
        self.temp.cleanup()

    def release(self, version):
        folder = self.root / f'release-{version}'
        (folder / 'Example-configs').mkdir(parents=True)
        shutil.copy2(REPO / 'install.py', folder)
        for name in PROGRAM:
            (folder / name).write_text(f"AF_VERSION = '{version}'; {name}")
        (folder / 'settings.ini').write_text(f'; template of {version}')
        (folder / 'Example-configs' / 'privacy-strict.ini').write_text('; strict')
        return folder

    def run_it(self, release, *more):
        done = subprocess.run([sys.executable, '-I', '-X', 'utf8', '-B', str(release / 'install.py'), str(self.server), *more],
                              capture_output=True, text=True, encoding='utf-8')
        return done.returncode, done.stdout + done.stderr

    def test_install_and_upgrade(self):
        code, said = self.run_it(self.release('1.0'), '--settings', 'privacy-strict')
        self.assertEqual(code, 0, said)
        self.assertEqual((self.there / 'settings.ini').read_text(), '; strict')
        self.assertIn('template of 1.0', (self.there / 'settings.example.ini').read_text())
        (self.there / 'settings.ini').write_text('mine')
        (self.there / 'antifake.psb').write_text('compiled 1.0')
        new = self.release('2.0')
        code, said = self.run_it(new, '--settings', 'privacy-strict')
        self.assertEqual(code, 1)
        self.assertIn('without --settings', said)
        code, said = self.run_it(new)
        self.assertEqual(code, 0, said)
        self.assertIn('from 1.0 to 2.0', said)
        for name in PROGRAM:
            self.assertIn("'2.0'", (self.there / name).read_text())
        self.assertEqual((self.there / 'settings.ini').read_text(), 'mine')
        self.assertFalse((self.there / 'antifake.psb').exists())
        kept, = (self.server / 'antifake-program').iterdir()
        self.assertEqual({p.name for p in kept.iterdir()}, {*PROGRAM, 'antifake.psb', 'settings.example.ini'})
        self.assertIn("'1.0'", (kept / 'antifake.pas').read_text())

    def test_settings_of_another_server(self):
        theirs = self.root / 'theirs.ini'
        theirs.write_bytes(b'; mine \xb3\r\n[MySQL]\r\nEngine = local\r\n; ServerId of old\r\nMysqlServerId = 1 ; one\r\n[Commands]\r\nBan=1\r\n')
        code, said = self.run_it(self.release('1.0'), '--settings', str(theirs), '--set', 'mysql.engine=mysql', '--set', 'MySQL.MysqlServerId=2',
                                 '--set', 'MySQL.Host=127.0.0.1', '--set', 'Rights.Admins=7656,7657')
        self.assertEqual(code, 0, said)
        self.assertIn('theirs.ini)', said)
        self.assertEqual((self.there / 'settings.ini').read_bytes(), b'; mine \xb3\r\n[MySQL]\r\nengine = mysql\r\n; ServerId of old\r\nMysqlServerId = 2\r\n'
                         b'Host = 127.0.0.1\r\n[Commands]\r\nBan=1\r\n\r\n[Rights]\r\nAdmins = 7656,7657\r\n')
        code, said = self.run_it(self.release('1.1'), '--set', 'MySQL.Host=x')
        self.assertEqual((code, 'without --settings and --set' in said), (1, True), said)

    def test_wrong_settings_change_nothing(self):
        release = self.release('1.0')
        for options, words in ((('--settings', 'no-such'), 'neither a file nor one of the examples (privacy-strict)'), (('--set', 'Password'), 'Section.Key=Value, not Password')):
            code, said = self.run_it(release, *options)
            self.assertEqual((code, words in said, self.there.exists()), (1, True, False), said)

    def test_half_an_upgrade_goes_back(self):
        self.assertEqual(self.run_it(self.release('1.0'))[0], 0)
        # a folder in the place of the library cannot be replaced by a file
        (self.there / 'antifake_dll.so').unlink()
        (self.there / 'antifake_dll.so').mkdir()
        (self.there / 'antifake_dll.so' / 'x').write_text('')
        code, said = self.run_it(self.release('2.0'))
        self.assertEqual(code, 1, said)
        for name in ('config.ini', 'antifake.pas', 'antifake_dll.dll'):
            self.assertIn("'1.0'", (self.there / name).read_text())

    def test_refusals(self):
        release = self.release('1.0')
        (release / 'antifake_dll.so').unlink()
        self.assertIn('no whole release', self.run_it(release)[1])
        release = self.release('1.1')
        self.there.mkdir(parents=True)
        self.assertIn('without antifake.pas', self.run_it(release)[1])
        os.remove(self.server / 'server.ini')
        self.assertIn('server.ini', self.run_it(release)[1])


if __name__ == '__main__':
    unittest.main()
