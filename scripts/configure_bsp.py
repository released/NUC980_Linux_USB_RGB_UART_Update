#!/usr/bin/env python3
"""Apply only the product post-build hook and explicit Chili NOR partitions."""
import argparse, hashlib, json, re
from pathlib import Path

def mask_dts(source, strings=False):
    tokens = r'"(?:\\.|[^"\\])*"|/\*.*?\*/|//[^\r\n]*'
    return re.sub(tokens, lambda m: m[0] if m[0].startswith('"') and not strings
                  else ' ' * len(m[0]), source, flags=re.S)

def nor_source_span(source, node_path):
    if not node_path.startswith('/') or '//' in node_path:
        raise RuntimeError('Invalid SPI NOR node path.')
    structure = mask_dts(source, strings=True)
    start, end = 0, len(source)
    for name in node_path.strip('/').split('/'):
        pattern = r'(?<![\w@,.-])' + re.escape(name) + r'\s*\{'
        matches = list(re.finditer(pattern, structure[start:end]))
        if len(matches) != 1:
            raise RuntimeError('Expected one DTS node %s in %s; found %d' %
                               (name, node_path, len(matches)))
        opening = start + matches[0].end() - 1
        depth = 0
        for at in range(opening, end):
            if structure[at] == '{': depth += 1
            elif structure[at] == '}': depth -= 1
            if depth == 0:
                start, end = opening + 1, at
                break
        else:
            raise RuntimeError('Unbalanced DTS node: ' + name)
    return start, end

def update_nor_partitions(source, layout):
    start, end = nor_source_span(source, layout['nor_path'])
    clean = mask_dts(source[start:end])
    cell = r'(?:0[xX][0-9a-fA-F]+|[0-9]+)'
    edits = []
    for label in ('kernel', 'dtb', 'rootfs'):
        pattern = r'\blabel\s*=\s*"' + label + r'"\s*;\s*reg\s*=\s*<([^>]+)>\s*;'
        matches = list(re.finditer(pattern, clean))
        if len(matches) != 1:
            raise RuntimeError('Expected one %s partition in %s; found %d' %
                               (label, layout['nor_path'], len(matches)))
        match = matches[0]
        if not re.fullmatch(r'\s*' + cell + r'\s+' + cell + r'\s*', match[1]):
            raise RuntimeError('Expected offset/size cells for SPI NOR partition: ' + label)
        for index, value in enumerate(re.finditer(cell, match[1])):
            offset = start + match.start(1)
            edits.append((offset + value.start(), offset + value.end(),
                          '0x%08x' % layout[label][index]))
    for begin, finish, value in sorted(edits, reverse=True):
        source = source[:begin] + value + source[finish:]
    return source

def change(path, data):
    original = path.read_bytes()
    encoded = data.encode()
    if original == encoded:
        return
    backup = path.with_name(path.name + '.pre-rgb-' + hashlib.sha256(original).hexdigest()[:12])
    if not backup.exists():
        backup.write_bytes(original)
    elif backup.read_bytes() != original:
        raise RuntimeError('Existing backup identity differs: ' + str(backup))
    path.write_bytes(encoded)

def configure(br, project):
    br, project = Path(br).resolve(), Path(project).resolve()
    if any(c.isspace() for c in str(br) + str(project)):
        raise RuntimeError('Buildroot hook paths require workspace paths without whitespace.')
    config = br / '.config'
    text = config.read_text()
    for option in ('BR2_TARGET_ROOTFS_INITRAMFS=y', 'BR2_TARGET_ROOTFS_CPIO=y', 'BR2_PACKAGE_LIBUSB=y'):
        if option not in text.splitlines():
            raise RuntimeError('Required existing Buildroot setting missing: ' + option)
    if not re.search(r'^BR2_LINUX_KERNEL_INTREE_DTS_NAME="[^"\n]*nuc980-chili', text, re.M):
        raise RuntimeError('Existing Buildroot configuration must select the Chili DTS.')
    hook = str(project / 'scripts/post_build.sh')
    pattern = r'^BR2_ROOTFS_POST_BUILD_SCRIPT="([^"\n]*)"$'
    match = re.search(pattern, text, re.M)
    hooks = match.group(1).split() if match else []
    if hook not in hooks:
        hooks.append(hook)
    line = 'BR2_ROOTFS_POST_BUILD_SCRIPT="' + ' '.join(hooks) + '"'
    text = re.sub(pattern, lambda _: line, text, flags=re.M) if match else text + '\n' + line + '\n'
    dts = br / 'output/build/linux/arch/arm/boot/dts/nuvoton/nuc980-chili.dts'
    source = dts.read_text()
    layout = json.loads((project / 'board/chili/layout.json').read_text())
    source = update_nor_partitions(source, layout)
    # No writes occur until all input contracts have been checked.
    change(config, text)
    change(dts, source)
    print('Configured product hook and 16 MiB kernel / 64 KiB DTB / 0xdf0000 JFFS2 layout.')

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('buildroot')
    parser.add_argument('project')
    args = parser.parse_args()
    configure(args.buildroot, args.project)
