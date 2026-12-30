"""Builds the library and runs every test of AntiFake with one command.

    python source_dll/tests/run_all.py                      everything that needs no database
    python source_dll/tests/run_all.py --mariadb DIR        also aflinks, afmysql, afshared and afweb, on a throwaway
                                                            MariaDB (DIR = the folder of mariadbd)
    python source_dll/tests/run_all.py --only lint,core     only the tests whose name holds one of these words

A test ends as ok, FAILED or skipped with the reason; the exit code is 1 when one failed. Everything is built and run in a
copy (--work FOLDER keeps it for the next run), so the checkout stays as it is and a running server keeps its library. The
database files the tests start from are made up by mkdb; no file of a real server is needed. --old names the library of
2.1.1: afcore then compares how both read settings.ini, and afweb runs a server of each side by side.

Needed: Python 3.9 or newer and Free Pascal 3.2.2 for 32-bit programs (--fpc)."""
import argparse
import filecmp
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = os.name == 'nt'
EXE = '.exe' if WINDOWS else ''
LIBRARY = 'antifake_dll.dll' if WINDOWS else 'antifake_dll.so'
PASSWORD = 'aftest'
TESTS = ('afcore', 'afexamples', 'affixture', 'aflint', 'aftest', 'afconv', 'afstress', 'afwebcmd', 'aflinks', 'afmysql', 'afshared', 'afweb')
# the made-up ZitroStats library of afwebcmd, as the compiler names it and under the name AntiFake looks for
ZITRO = ('afzitro.dll', 'zitrostats_dll.dll') if WINDOWS else ('libafzitro.so', 'zitrostats_dll.so')
SQL = ('aflinks', 'afmysql', 'afshared', 'afweb')
WINDOWS_ONLY = ('aftest',)


def linux_options():
    """The packages of the compiler (FPCUNITS, as build.sh takes them) and, from glibc 2.34 on, the two functions the start
    code of a program names and the C library no longer has."""
    options = ['-Pi386', '-Tlinux']
    if os.environ.get('FPCUNITS'):
        options.append('-Fu%s/*' % os.environ['FPCUNITS'])
    glibc = os.confstr('CS_GNU_LIBC_VERSION') if 'CS_GNU_LIBC_VERSION' in getattr(os, 'confstr_names', {}) else ''
    if glibc and tuple(int(n) for n in glibc.split()[-1].split('.')[:2]) >= (2, 34):
        options += ['-k--defsym=__libc_csu_init=0', '-k--defsym=__libc_csu_fini=0']
    return options


def run(command, cwd, log, timeout=900, env=None):
    """The exit code (or 'timeout'); everything the program said goes to the log."""
    with open(log, 'wb') as out:
        try:
            return subprocess.run([str(c) for c in command], cwd=cwd, stdin=subprocess.DEVNULL, stdout=out,
                                  stderr=subprocess.STDOUT, timeout=timeout, env=env).returncode
        except subprocess.TimeoutExpired:
            return 'timeout'
        except OSError as exc:
            out.write(str(exc).encode())
            return 'not started'


class Database:
    """A MariaDB of its own on a free port of 127.0.0.1, gone with the run."""

    def __init__(self, folder, work):
        self.bin = Path(folder)
        self.data = work / 'mariadb'
        self.process = None

    def program(self, *names):
        for name in names:
            if (self.bin / (name + EXE)).exists():
                return self.bin / (name + EXE)
        raise SystemExit('Not found in %s: %s' % (self.bin, names[0]))

    def start(self):
        shutil.rmtree(self.data, ignore_errors=True)
        with socket.socket() as probe:
            probe.bind(('127.0.0.1', 0))
            self.port = probe.getsockname()[1]
        install = self.program('mariadb-install-db', 'mysql_install_db')
        subprocess.run([str(install), '--datadir=%s' % self.data] + (['--password=' + PASSWORD] if WINDOWS else [
            '--no-defaults', '--auth-root-authentication-method=normal']), check=True, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL)
        server = [self.program('mariadbd', 'mysqld'), '--no-defaults', '--datadir=%s' % self.data, '--port=%d' % self.port,
                  '--bind-address=127.0.0.1', '--character-set-server=utf8mb4', '--innodb-flush-log-at-trx-commit=2']
        if not WINDOWS:
            server.append('--socket=%s' % (self.data / 'test.sock'))
        self.log = open(self.data.parent / 'mariadb.log', 'wb')
        self.process = subprocess.Popen([str(c) for c in server], stdin=subprocess.DEVNULL, stdout=self.log, stderr=self.log)
        for _ in range(120):
            if self.sql('SELECT 1', PASSWORD if WINDOWS else ''):
                break
            time.sleep(0.25)
        else:
            self.stop()
            raise SystemExit('The test database did not start: see %s' % (self.data.parent / 'mariadb.log'))
        if not WINDOWS:
            self.sql("ALTER USER root@localhost IDENTIFIED BY '%s'" % PASSWORD, '')
        for name in SQL:
            self.sql('CREATE DATABASE t_%s CHARACTER SET utf8mb4' % name)

    def sql(self, text, password=PASSWORD):
        command = [self.program('mariadb', 'mysql'), '--no-defaults', '-h127.0.0.1', '-P%d' % self.port, '-uroot', '-e', text]
        return subprocess.run([str(c) for c in command], env=dict(os.environ, MYSQL_PWD=password), stdin=subprocess.DEVNULL,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0

    def stop(self):
        if self.process is None:
            return
        self.sql('SHUTDOWN')
        try:
            self.process.wait(30)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.process = None
        self.log.close()
        shutil.rmtree(self.data, ignore_errors=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--only', type=lambda s: s.split(','), default=[])
    parser.add_argument('--work', type=Path, help='a folder that is kept for the next run')
    parser.add_argument('--mariadb', help='the folder of mariadbd and mariadb-install-db')
    parser.add_argument('--old', type=Path, help='the library of 2.1.1')
    parser.add_argument('--fpc', default='fpc')
    parser.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args()
    fpc = shutil.which(args.fpc)
    if not fpc:
        raise SystemExit('No Free Pascal: %s' % args.fpc)
    work = (args.work or Path(tempfile.mkdtemp(prefix='antifake-tests-'))).resolve()
    tree, logs, build = work / 'af', work / 'logs', work / 'build'
    if tree.exists():
        shutil.rmtree(tree)
    shutil.copytree(ROOT, tree, ignore=shutil.ignore_patterns('.git', 'build', '__pycache__', '*.o', '*.ppu', '*.dll', '*.so', '*.exe'))
    logs.mkdir(parents=True, exist_ok=True)
    source = tree / 'source_dll'
    results = []

    # ---- the library, as build.bat and build.sh make it
    log = logs / 'build-library.log'
    options = ['-Pi386', '-Twin32'] if WINDOWS else linux_options()
    if WINDOWS:
        (build / 'library').mkdir(parents=True, exist_ok=True)
        done = run([fpc, '-B', *options, '-Mobjfpc', '-Sh', '-O2', '-Xs', '-XX', '-CX', '-Fu.', '-Fi.', '-FU%s' % (build / 'library'),
                    '-FE%s' % (build / 'library'), '-o%s' % LIBRARY, 'af_main.pas'], source, log) == 0
        if done:
            shutil.copy2(build / 'library' / LIBRARY, tree / LIBRARY)
    else:
        done = run(['sh', 'build.sh'], source, log, env=dict(os.environ, FPC=fpc)) == 0
    text = log.read_text(encoding='latin-1')
    for line in [l for l in text.splitlines() if 'Warning:' in l][:10]:
        print('    ' + line[:200])
    if not done:
        print('\n'.join(l[:200] for l in text.splitlines() if 'rror' in l or 'atal' in l)[:2000])
        raise SystemExit('The library does not build: see %s' % log)

    # ---- the installer, on a made-up server
    if not args.only or any(word in 'install' for word in args.only):
        begun = time.monotonic()
        code = run([sys.executable, '-I', '-X', 'utf8', '-B', source / 'tests' / 'install_test.py'], source, logs / 'install.log')
        results.append(('install', 'FAILED' if code else 'ok', 'see %s' % logs if code else '', time.monotonic() - begun))

    # ---- the programs, each with its units in a folder of its own
    names = [t for t in TESTS if not args.only or any(word in t for word in args.only)]
    helpers = [n for n, users in (('mkdb', ('afconv', 'afmysql', 'afshared', 'aftest')), ('afforget', ('afweb',)), ('afzitro', ('afwebcmd',)))
               if set(users) & set(names)]

    def compile_one(name):
        folder = build / name
        folder.mkdir(parents=True, exist_ok=True)
        place = 'tools' if name == 'afforget' else 'tests'
        return name, run([fpc, *options, '-Mobjfpc', '-Sh', '-O2', '-Fu.', '-Fi.', '-FU%s' % folder, '-FE%s' % folder,
                          '%s/%s.pas' % (place, name)], source, logs / ('build-%s.log' % name)) == 0
    wanted = [n for n in names + helpers if WINDOWS or n not in WINDOWS_ONLY]
    with ThreadPoolExecutor(args.jobs) as pool:
        built = dict(pool.map(compile_one, wanted))
    base = Database(args.mariadb, work) if args.mariadb and set(SQL) & set(names) else None
    try:
        if base:
            base.start()
        start = work / 'start.dat'
        if 'mkdb' in helpers:
            start.unlink(missing_ok=True)
            if not built['mkdb'] or run([build / 'mkdb' / ('mkdb' + EXE), tree / LIBRARY, start], build / 'mkdb', logs / 'mkdb.log') != 0:
                raise SystemExit('mkdb made no database file: see %s' % logs)

        def test(name):
            folder = work / 'run' / name
            shutil.rmtree(folder, ignore_errors=True)
            folder.mkdir(parents=True)
            shutil.copy2(tree / LIBRARY, folder / LIBRARY)
            shutil.copy2(build / name / (name + EXE), folder)
            library = './' + LIBRARY if not WINDOWS else LIBRARY
            database = ['127.0.0.1', base.port, 't_' + name, 'root', PASSWORD] if base else []
            if args.old:
                shutil.copy2(args.old, folder / ('old-' + LIBRARY))
            old = [folder / ('old-' + LIBRARY)] if args.old else []
            if name == 'afwebcmd':
                shutil.copy2(build / 'afzitro' / ZITRO[0], folder / ZITRO[1])
            arguments = {'afcore': [library, source] + old, 'afexamples': [library, tree / 'Example-configs'],
                         'affixture': [folder / 'fixtures'], 'aftest': [library, start], 'afconv': [library, start],
                         'afwebcmd': [library, ZITRO[1]], 'aflinks': [library] + database + ['links.json'],
                         'afmysql': [library, start] + database, 'afshared': [library, start] + database,
                         'afweb': [library] + database + [build / 'afforget' / ('afforget' + EXE)] + old}.get(name, [library])
            begun = time.monotonic()
            code = run([folder / (name + EXE), *arguments], folder, logs / (name + '.log'))
            note = ''
            if name == 'affixture' and code == 0:
                fixtures = source / 'tests' / 'fixtures'
                there, here = ({p.name for p in f.iterdir()} - {'links.json'} for f in (fixtures, folder / 'fixtures'))
                differ = sorted((there ^ here) | {n for n in there & here if not filecmp.cmp(fixtures / n, folder / 'fixtures' / n, False)})
                if differ:
                    code, note = 1, 'other files than in tests/fixtures: %s' % ' '.join(differ[:6])
            if name == 'aflinks' and code == 0:
                # the dates in the file are those of the run: only what the library says is compared
                there, here = (json.loads(p.read_text(encoding='utf-8'))['export']
                               for p in (source / 'tests' / 'fixtures' / 'links.json', folder / 'links.json'))
                differ = [str(n) for n in range(max(len(there), len(here))) if there[n:n + 1] != here[n:n + 1]]
                if differ:
                    code, note = 1, 'other links than in tests/fixtures/links.json: accounts #%s' % ' #'.join(differ[:12])
            return name, code, note, time.monotonic() - begun

        ready = []
        for name in names:
            if name in SQL and not base:
                results.append((name, 'skipped', 'no database: --mariadb FOLDER', 0))
            elif name not in built:
                results.append((name, 'skipped', 'only on Windows', 0))
            elif not built[name] or (name == 'afweb' and not built['afforget']) or (name == 'afwebcmd' and not built['afzitro']):
                results.append((name, 'FAILED', 'it does not compile: see %s' % logs, 0))
            else:
                ready.append(name)
        with ThreadPoolExecutor(args.jobs) as pool:
            outcomes = list(pool.map(test, ready))
    finally:
        if base:
            base.stop()
    for name, code, note, seconds in outcomes:
        lines = (logs / (name + '.log')).read_text(encoding='utf-8', errors='replace').splitlines()
        wrong = [l for l in lines if 'FAIL' in l]
        if code == 0 and not wrong:
            results.append((name, 'ok', lines[-1].strip()[:120] if lines else '', seconds))
        else:
            results.append((name, 'FAILED', note or 'exit %s' % code, seconds))
            print('--- %s\n    %s' % (name, '\n    '.join(l[:200] for l in (wrong[:12] or lines[-8:]))))
    for name, state, note, seconds in results:
        print('%-8s %-11s %4.0f s  %s' % (state, name, seconds, note))
    failed = sum(r[1] == 'FAILED' for r in results)
    print('%d ok, %d failed, %d skipped%s' % (sum(r[1] == 'ok' for r in results), failed, sum(r[1] == 'skipped' for r in results),
                                              '' if args.work else ''))
    if not args.work:
        if failed:
            print('Kept for a look: %s' % work)
        else:
            shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
