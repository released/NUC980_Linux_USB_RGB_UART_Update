#!/usr/bin/env python3
"""Create shareable source/delivery archives without local records or live INI."""
import argparse,datetime,hashlib,json,tarfile,zipfile
from pathlib import Path

EXPLICIT_SOURCE_FILES={'board/chili/environment.txt','assets/app.ico'}
REQUIRED_DOCUMENT_IMAGES={
    'assets/rgb-command-logs/'+name+'.jpg' for name in (
        '01-static-red','02-static-green','03-static-blue','04-static-yellow',
        '05-static-white','06-breathing-red','07-blink-red','08-gradient-green',
        '09-flow-rainbow','10-off')
}
REQUIRED_DOCUMENT_IMAGES.update({
    'assets/rgb-vendor-logs/'+name+'.jpg' for name in (
        '01-check','02-static-red','03-static-green','04-static-blue',
        '05-static-yellow','06-static-white','07-breathing-red',
        '08-breathing-red-repeat','09-strobe-red','10-wave','11-rainbow','12-off')
})
REQUIRED_DOCUMENT_FILES={'docs/INSTALLATION.md','docs/USB_RGB_PROTOCOL.md'}
REQUIRED_DOCUMENT_IMAGES.update({
    'assets/m032-clock-porting/'+name+'.png' for name in (
        '01-disable-pll','02-spi0-hirc','03-data-flash-one-page')
})
EXPLICIT_SOURCE_FILES.update(REQUIRED_DOCUMENT_IMAGES)
REQUIRED_BUILD_INPUTS={
    'NUC980AppUpdater.vcxproj', 'VERSION', 'assets/app.ico', 'src/resource.h',
    'board/chili/environment.txt', 'board/chili/layout.json',
    'board/chili/nu-update-start', 'board/chili/m032_rgb_usb',
    'scripts/build_product.sh', 'scripts/post_build.sh',
    'scripts/configure_bsp.py', 'scripts/package_nuwriter.py',
    'linux/updater/Makefile', 'linux/updater/main.c',
    'linux/updater/store.c', 'linux/updater/store.h',
    'shared/update_protocol.c', 'shared/update_protocol.h',
    'shared/sha256.c', 'shared/sha256.h',
    'LinuxHost/Makefile', 'LinuxHost/src/usb_control.c',
    'LinuxHost/src/usb_probe.c', 'LinuxHost/src/usb_session.h',
    'LinuxHost/src/rgb_protocol.c', 'LinuxHost/src/rgb_protocol.h',
    'tests/test_build_scripts.py', 'tests/test_updater_linux.py',
    'tests/test_source_package.py', 'scripts/install_vm_sources.py',
    'tests/test_vm_sources.py'
}

def sources(root):
    top={'README.md','README.en.md','USB_HID_PROTOCOL.md','VERSION','NUC980AppUpdater.vcxproj','.gitignore','.gitattributes'}
    folders={'board','docs','linux','LinuxHost','assets','scripts','shared','src','tests'}
    suffixes={'.c','.h','.cpp','.md','.py','.ps1','.bat','.sh','.json','.rc','.manifest','.png'}
    for path in sorted(root.rglob('*')):
        if not path.is_file() or path.is_symlink():continue
        parts=path.relative_to(root).parts
        if parts[0]=='docs' and len(parts)>1 and parts[1]=='internal':continue
        if any(x in {'build','.git','__pycache__'} for x in parts):continue
        if len(parts)==1 and parts[0] in top:yield path;continue
        if parts[0] in folders and (path.relative_to(root).as_posix() in EXPLICIT_SOURCE_FILES or path.suffix.lower() in suffixes or path.name in {'Makefile','nu-update-start','m032_rgb_usb'}):
            # The launcher is text, whereas an ELF in LinuxHost is a build output.
            data=path.read_bytes()
            if data[:4]==b'\x7fELF':continue
            if (path.suffix=='.sh' or path.name in {'nu-update-start','m032_rgb_usb'}) and b'\r' in data:
                raise RuntimeError('Linux executable text requires LF: '+str(path.relative_to(root)))
            yield path

def package(root,output):
    files=list(sources(root))
    missing=(REQUIRED_BUILD_INPUTS|REQUIRED_DOCUMENT_IMAGES|REQUIRED_DOCUMENT_FILES)-{p.relative_to(root).as_posix() for p in files}
    if missing:raise RuntimeError('Missing required source package inputs: '+', '.join(sorted(missing)))
    output.mkdir(parents=True,exist_ok=True)
    stamp=datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    archive=output/('nuc980-rgb-uart-src-'+stamp+'.tar.gz')
    delivery=output/('NUC980_Linux_USB_RGB_UART_Update-'+stamp+'.zip')
    if archive.exists() or delivery.exists():raise RuntimeError('Archive name already exists.')
    with tarfile.open(archive,'w:gz') as tar:
        for path in files:
            info=tar.gettarinfo(str(path),arcname=path.relative_to(root).as_posix())
            if path.suffix=='.sh' or path.name in {'nu-update-start','m032_rgb_usb'}:info.mode=0o755
            with path.open('rb') as source:tar.addfile(info,source)
    with zipfile.ZipFile(delivery,'w',zipfile.ZIP_DEFLATED) as z:
        for path in files:z.write(path,str(path.relative_to(root)))
        gui=root/'build/NUC980AppUpdater.exe'
        if gui.exists():z.write(gui,'build/NUC980AppUpdater.exe')
    record={'source_archive':archive.name,'source_sha256':hashlib.sha256(archive.read_bytes()).hexdigest(),
            'delivery_archive':delivery.name,'delivery_sha256':hashlib.sha256(delivery.read_bytes()).hexdigest(),'source_files':len(files)}
    (output/'bundle.json').write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps(record,indent=2))
    return record

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,default=None);a=p.parse_args()
    root=Path(__file__).resolve().parents[1];package(root,a.output or root/'build/delivery')
