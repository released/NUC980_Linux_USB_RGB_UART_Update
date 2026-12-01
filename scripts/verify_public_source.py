#!/usr/bin/env python3
"""Read-only checks for the complete Git-selected public source snapshot."""
import argparse
import ast
import hashlib
import json
import re
import subprocess
import struct
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parents[1]
TOP_FILES = {'.gitattributes', '.gitignore', 'README.md', 'README.en.md',
             'USB_HID_PROTOCOL.md', 'VERSION', 'NUC980AppUpdater.vcxproj'}
FOLDERS = {'LinuxHost', 'assets', 'board', 'docs', 'linux', 'scripts', 'shared', 'src', 'tests'}
TEXT_SUFFIXES = {'.c', '.h', '.cpp', '.md', '.py', '.ps1', '.json', '.bat', '.sh',
                 '.txt', '.rc', '.manifest', '.vcxproj'}
PRIVATE = re.compile(r'(^|/)(internal|build|__pycache__|\.git|\.vs|logs|tmp)(/|$)')
SECRET = re.compile(r'-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----|ghp_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,}|sk-(?:proj-)?[A-Za-z0-9_-]{24,}')
GUI_PATH = 'build/NUC980AppUpdater.exe'


def check_gui_delivery(data, manifest, version):
    if (manifest['path'] != GUI_PATH or manifest['version'] != version or
            manifest['bytes'] != len(data) or
            manifest['sha256'] != hashlib.sha256(data).hexdigest()):
        raise RuntimeError('GUI delivery identity differs from its published manifest')
    if len(data) < 256 or data[:2] != b'MZ':
        raise RuntimeError('GUI delivery is not a PE executable')
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if pe + 96 > len(data) or data[pe:pe+4] != b'PE\0\0':
        raise RuntimeError('Invalid GUI PE header')
    machine = struct.unpack_from('<H', data, pe + 4)[0]
    magic = struct.unpack_from('<H', data, pe + 24)[0]
    subsystem = struct.unpack_from('<H', data, pe + 24 + 68)[0]
    if (machine, magic, subsystem) != (0x8664, 0x20b, 2):
        raise RuntimeError('GUI delivery must be a Windows x64 GUI executable')


def selected_files():
    raw = subprocess.check_output(['git', '-C', str(ROOT), 'ls-files', '--cached',
                                   '--others', '--exclude-standard', '-z'])
    return sorted(set(p.decode('utf-8') for p in raw.split(b'\0') if p))


def inspect():
    records = []
    names = selected_files()
    if not names:
        raise RuntimeError('No public source files selected')
    delivery = json.loads((ROOT / 'scripts/gui_delivery.json').read_text(encoding='utf-8'))
    version = (ROOT / 'VERSION').read_text(encoding='ascii').strip()
    if GUI_PATH not in names:
        raise RuntimeError('The ready-to-run GUI delivery is missing')
    for name in names:
        path = ROOT / name
        parts = Path(name).parts
        gui = name == GUI_PATH
        if not gui and (PRIVATE.search(name) or (len(parts) == 1 and name not in TOP_FILES)):
            raise RuntimeError('Unreviewed public path: ' + name)
        if not gui and len(parts) > 1 and parts[0] not in FOLDERS:
            raise RuntimeError('Unreviewed public directory: ' + name)
        if not path.is_file() or path.is_symlink() or any(p.is_symlink() for p in path.parents):
            raise RuntimeError('Missing or indirect source file: ' + name)
        data = path.read_bytes()
        if gui:
            check_gui_delivery(data, delivery, version)
            records.append({'path': name, 'sha256': delivery['sha256'], 'bytes': len(data)})
            continue
        if len(data) > 10 * 1024 * 1024 or data.startswith((b'\x7fELF', b'MZ')):
            raise RuntimeError('Build output or oversized file selected: ' + name)
        binary = path.suffix.lower() in {'.png', '.jpg', '.ico'}
        if not binary:
            if path.suffix.lower() not in TEXT_SUFFIXES and path.name not in {
                    '.gitignore', '.gitattributes', 'Makefile', 'VERSION', 'nu-update-start', 'm032_rgb_usb'}:
                raise RuntimeError('Unreviewed file format: ' + name)
            text = data.decode('utf-8-sig')
            if '\ufffd' in text or SECRET.search(text):
                raise RuntimeError('Invalid text or possible credential: ' + name)
            if path.suffix == '.py':
                ast.parse(text, filename=name, feature_version=(3, 8))
            if path.suffix == '.sh' or name in {'board/chili/nu-update-start', 'board/chili/m032_rgb_usb'}:
                if b'\r' in data:
                    raise RuntimeError('Linux executable text requires LF: ' + name)
            if path.suffix == '.md':
                if re.search(r'\b[A-Za-z]:[\\/]', text):
                    raise RuntimeError('Personal absolute path in public guide: ' + name)
                if len(re.findall(r'^\s*```', text, re.M)) % 2:
                    raise RuntimeError('Unbalanced Markdown fences: ' + name)
                prose = re.sub(r'^```[^\n]*\n.*?^```\s*$', '', text, flags=re.M | re.S)
                ids = re.findall(r'\bid="([^"]+)"', prose)
                if len(ids) != len(set(ids)):
                    raise RuntimeError('Duplicate explicit anchor: ' + name)
                for reference in re.findall(r'!?\[[^\]]*\]\(<?([^\s)>]+)>?(?:\s+"[^"]*")?\)', prose):
                    if re.match(r'^(https?:|mailto:|#)', reference):
                        continue
                    target = unquote(reference.split('#')[0].split('?')[0])
                    if target and not (path.parent / target).is_file():
                        raise RuntimeError('Missing guide resource: ' + name + ' -> ' + reference)
        records.append({'path': name, 'sha256': hashlib.sha256(data).hexdigest(), 'bytes': len(data)})
    return records


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--snapshot', action='store_true')
    args = parser.parse_args()
    files = inspect()
    if args.snapshot:
        print(json.dumps(files, sort_keys=True))
    else:
        print('PASS complete public source: %d files, %d bytes' %
              (len(files), sum(p['bytes'] for p in files)))
