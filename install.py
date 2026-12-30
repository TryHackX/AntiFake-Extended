#!/usr/bin/env python3
"""Install AntiFake Extended on a Soldat server, or upgrade the one that is there: the script and its library together.
The same command does both; settings.ini and the database of an installed one stay as they are. Stop the server first."""
import argparse
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
FOLDER = 'AntiFake-Extended'
PROGRAM = ('config.ini', 'antifake.pas', 'antifake_dll.dll', 'antifake_dll.so')
# the compiled script: the server may run an old one in place of the new antifake.pas
COMPILED = 'antifake.psb'
# every setting with its explanation, for people: the script reads settings.ini alone
TEMPLATE = 'settings.example.ini'
EXAMPLES = sorted(path.stem for path in (ROOT / 'Example-configs').glob('*.ini'))


def version(folder):
    match = re.search(r"AF_VERSION = '([0-9A-Za-z.\-]{1,20})'", (folder / 'antifake.pas').read_text(encoding='latin-1'))
    return match[1] if match else 'old'


def first_settings(name):
    """--settings: an example of Example-configs by its name, else a file - the settings.ini of another server, for one"""
    if name is None:
        return ROOT / 'settings.ini'
    if name in EXAMPLES:
        return ROOT / 'Example-configs' / f'{name}.ini'
    if not Path(name).is_file():
        raise ValueError(f'--settings {name}: neither a file nor one of the examples ({", ".join(EXAMPLES)}).')
    return Path(name)


def with_values(data, words):
    """The bytes of a settings.ini with the values of --set Section.Key=Value: in the line of the key, or at the end of its
    section. The other lines stay as they are, letters of any code page included."""
    text = data.decode('utf-8', 'surrogateescape')
    end_of_line = '\r\n' if '\r\n' in text else '\n'
    lines = text.splitlines()
    for word in words:
        match = re.fullmatch(r'(\w+)\.(\w+)=([^\r\n\0]*)', word)
        if not match:
            raise ValueError(f'--set wants Section.Key=Value, not {word.split("=")[0]}.')
        section, key, new = match[1], match[2], f'{match[2]} = {match[3].strip()}'
        inside, line_of_key, end = False, None, None
        for i, line in enumerate(line.strip(' \t\ufeff') for line in lines):
            if line.startswith('['):
                inside = line[1:].split(']')[0].strip().casefold() == section.casefold()
                end = i + 1 if inside else end
            elif inside and line and line[0] not in ';#':
                end = i + 1
                if line.split('=')[0].strip().casefold() == key.casefold():
                    line_of_key = i
        if end is None:
            lines += ['', f'[{section}]', new]
        elif line_of_key is None:
            lines.insert(end, new)
        else:
            lines[line_of_key] = new
    return (end_of_line.join(lines) + end_of_line).encode('utf-8', 'surrogateescape')


def give(root, paths):
    """Root installs, but the game runs as the owner of the server folder: the files belong to that account."""
    if hasattr(os, 'geteuid') and os.geteuid() == 0:
        about = root.stat()
        for path in paths:
            os.chown(path, about.st_uid, about.st_gid)


def install(root, target, settings, values):
    source = first_settings(settings)
    data = source.read_bytes()
    if values:
        data = with_values(data, values)
    made = not target.parent.exists()
    target.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.antifake-', dir=target.parent) as temp:
        stage = Path(temp) / FOLDER
        stage.mkdir()
        for name in PROGRAM:
            shutil.copyfile(ROOT / name, stage / name)
        shutil.copyfile(ROOT / 'settings.ini', stage / TEMPLATE)
        # a password of the database and a Steam key may stand in it
        (stage / 'settings.ini').touch(mode=0o600)
        (stage / 'settings.ini').write_bytes(data)
        give(root, [*([target.parent] if made else []), stage, *stage.iterdir()])
        stage.rename(target)
    print(f'AntiFake {version(ROOT)} installed in {target}')
    print(f'Its settings: {target / "settings.ini"}' + (f' (the example {settings})' if settings in EXAMPLES else f' (from {source})' if settings else ''))
    print('Turn on [NETWORK] Scripting=1 and [ScriptCore3] AllowDlls=1 in server.ini, then start the server.')


def upgrade(root, target):
    before, after = version(target), version(ROOT)
    keep = root / 'antifake-program'
    keep.mkdir(mode=0o700, exist_ok=True)
    backup = Path(tempfile.mkdtemp(prefix=f'{before}-', dir=keep))
    with tempfile.TemporaryDirectory(prefix='.antifake-', dir=target.parent) as temp:
        stage = Path(temp)
        for name in PROGRAM:
            shutil.copyfile(ROOT / name, stage / name)
        shutil.copyfile(ROOT / 'settings.ini', stage / TEMPLATE)
        give(root, [keep, backup, *stage.iterdir()])
        names = (*PROGRAM, TEMPLATE)
        for name in (*names, COMPILED):
            if (target / name).is_file():
                shutil.copy2(target / name, backup / name)
        done = []
        try:
            for name in names:
                os.replace(stage / name, target / name)
                done.append(name)
            (target / COMPILED).unlink(missing_ok=True)
        except OSError:
            # all of it or nothing: a script and a library of two versions do not work together
            for name in done:
                if (backup / name).is_file():
                    shutil.copy2(backup / name, stage / name)
                    os.replace(stage / name, target / name)
                else:
                    (target / name).unlink()
            raise
    print(f'AntiFake upgraded from {before} to {after} in {target}')
    print(f'The files it replaced: {backup}. To go back, copy them over the new ones while the server is stopped.')
    print(f'settings.ini and the database are as they were; {TEMPLATE} beside it explains every setting, the new ones too.')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('server', type=Path, help='the folder of the Soldat server, with server.ini in it')
    cli.add_argument('--settings', metavar='NAME|FILE', help='a new installation starts with this example of Example-configs '
                     f'({", ".join(EXAMPLES)}) or with this file, the settings.ini of another server for example')
    cli.add_argument('--set', action='append', default=[], metavar='SECTION.KEY=VALUE',
                     help='one value for the settings.ini of a new installation; may be repeated')
    args = cli.parse_args()
    root = args.server.resolve()
    target = root / 'scripts' / FOLDER
    missing = [name for name in (*PROGRAM, 'settings.ini') if not (ROOT / name).is_file()]
    if missing:
        raise ValueError(f'This is no whole release: {", ".join(missing)} missing beside install.py.')
    if not (root / 'server.ini').is_file():
        raise ValueError('Give the folder of the Soldat server, the one with server.ini.')
    if target.resolve() == ROOT:
        raise ValueError('Extract the release into a folder of its own and run install.py there.')
    if not target.exists():
        install(root, target, args.settings, args.set)
    elif not (target / 'antifake.pas').is_file():
        raise ValueError(f'{target} is there, but without antifake.pas: move that folder away first.')
    elif args.settings or args.set:
        raise ValueError('AntiFake is installed already and keeps its settings.ini: run the command without --settings and --set.')
    else:
        upgrade(root, target)


if __name__ == '__main__':
    try:
        main()
    except PermissionError as exc:
        sys.exit(f'{exc}\nStop the server first, and run this under an account that may write there.')
    except (ValueError, OSError) as exc:
        sys.exit(str(exc))
