#!/usr/bin/env python3
"""Validate real build outputs and collect the complete blank-NOR input set."""
import hashlib, json, re, shutil, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

def elf(path):
    b=path.read_bytes()
    if len(b)<52 or b[:6]!=b'\x7fELF\x01\x01' or struct.unpack_from('<H',b,18)[0]!=40:
        raise RuntimeError('Expected ARM32 little-endian ELF: '+str(path))
    return b

def dtb_properties(data):
    magic,total,ost,oss,_,_,_,_,ns,nst=struct.unpack_from('>10I',data)
    if magic!=0xd00dfeed or total>len(data):raise RuntimeError('Invalid DTB')
    strings=data[oss:oss+ns];at=ost;stack=[];nodes={}
    while at<ost+nst:
        token=struct.unpack_from('>I',data,at)[0];at+=4
        if token==1:
            end=data.index(0,at);stack.append(data[at:end].decode());at=(end+4)&~3
        elif token==2:stack.pop()
        elif token==3:
            n,k=struct.unpack_from('>II',data,at);at+=8
            name=strings[k:strings.index(0,k)].decode();nodes.setdefault('/'.join(stack),{})[name]=data[at:at+n];at=(at+n+3)&~3
        elif token==9:break
        elif token!=4:raise RuntimeError('Unknown DTB token')
    return nodes

def nor_partitions(nodes, node_path):
    if node_path not in nodes:
        raise RuntimeError('SPI NOR flash node missing in compiled DTB: ' + node_path)
    targets = {b'kernel': 'kernel', b'dtb': 'dtb', b'rootfs': 'rootfs'}
    result = {}
    for path, values in nodes.items():
        if not path.startswith(node_path + '/'):
            continue
        label = targets.get(values.get('label', b'').rstrip(b'\0'))
        if label is None:
            continue
        if label in result or len(values.get('reg', b'')) != 8:
            raise RuntimeError('Duplicate or invalid compiled SPI NOR partition: ' + label)
        result[label] = struct.unpack('>II', values['reg'])
    if set(result) != set(targets.values()):
        raise RuntimeError('Missing compiled SPI NOR kernel/dtb/rootfs partitions.')
    return result

def package(br, project, out):
    br,project,out=map(lambda p:Path(p).resolve(),(br,project,out))
    layout=json.loads((project/'board/chili/layout.json').read_text())
    if out.exists():raise RuntimeError('Release directory already exists; preserve previous release.')
    image=br/'output/images'
    kernel=(image/'uImage').read_bytes()
    if len(kernel)<64:raise RuntimeError('Short uImage')
    magic,hcrc,_,size,load,entry,dcrc,os_,arch,kind,compression,_=struct.unpack('>7I4B32s',kernel[:64])
    header=bytearray(kernel[:64]);header[4:8]=b'\0'*4
    if (magic!=0x27051956 or zlib.crc32(header)!=hcrc or len(kernel)!=size+64 or
        zlib.crc32(kernel[64:])!=dcrc or (os_,arch,kind,compression)!=(5,2,2,0) or
        (load,entry)!=(0x8000,0x8000) or len(kernel)>0x1000000):raise RuntimeError('uImage header/CRC/load/partition contract failed')
    boot=(image/'u-boot.bin').read_bytes()
    cfg=(br/'output/build/uboot-custom/u-boot.cfg').read_text()
    for name,value in [('SYS_TEXT_BASE',0xe00000),('ENV_OFFSET',0x80000),('ENV_SIZE',0x10000)]:
        m=re.search(r'^#define CONFIG_'+name+r'\s+(0x[0-9a-fA-F]+|[0-9]+)\b',cfg,re.M)
        if not m or int(m[1],0)!=value:raise RuntimeError('U-Boot contract differs: '+name)
    if len(boot)+4096>0x40000:raise RuntimeError('Loader plus conservative header allowance exceeds reserved partition')
    dtb=(image/'nuc980-chili.dtb').read_bytes();nodes=dtb_properties(dtb)
    partitions=nor_partitions(nodes, layout['nor_path'])
    if partitions!={name:tuple(layout[name]) for name in ['kernel','dtb','rootfs']}:raise RuntimeError('Compiled DTB does not match the product partition map')
    env=dict(line.split('=',1) for line in (project/'board/chili/environment.txt').read_text().splitlines() if line)
    if [int(n,0) for n in env['loadkernel'].split()[2:]] != [layout['kernel_read_ram']]+layout['kernel'] or [int(n,0) for n in env['loaddtb'].split()[2:]] != [layout['dtb_ram']]+layout['dtb']:raise RuntimeError('Environment and partition layout differ')
    uart=nodes.get('/apb/serial@b0074000',{})
    pc=nodes.get('/apb/pinctrl@b0000000/uart4/uart4-PC',{})
    if uart.get('status')!=b'okay\0' or uart.get('pinctrl-0')!=pc.get('phandle'):raise RuntimeError('UART4 PC9/PC10 not active in compiled DTB')
    if len(dtb)>0x10000:raise RuntimeError('DTB exceeds partition')
    elf(project/'build/linux/m032_rgb_usb');elf(project/'build/linux/nu_uart_updated')
    mkfs=next((p for p in [br/'output/host/sbin/mkfs.jffs2',br/'output/host/bin/mkfs.jffs2'] if p.is_file()),None)
    if not mkfs:raise RuntimeError('Buildroot host mkfs.jffs2 missing')
    out.mkdir(parents=True)
    try:
        # The persistent partition is app/data storage, not a duplicate Linux root.
        with tempfile.TemporaryDirectory(prefix='factory-jffs2-',dir=out.parent) as temp:
            tree=Path(temp);(tree/'rgb-host').mkdir()
            (tree/'factory-info.txt').write_text('NUC980 Chili RGB UART product schema1\nKernel/rootfs: built-in initramfs\n')
            subprocess.run([str(mkfs),'-r',str(tree),'-o',str(out/'rootfs.jffs2'),'-e','0x10000','--pad=0x10000','-l','-n','--squash'],check=True)
        filesystem=(out/'rootfs.jffs2').read_bytes()
        at=0
        while at+12<=len(filesystem):
            if filesystem[at:at+4]==b'\xff'*4:
                if any(n!=255 for n in filesystem[at:]):raise RuntimeError('Unexpected factory JFFS2 padding')
                break
            magic,_,length=struct.unpack_from('<HHI',filesystem,at)
            if magic!=0x1985 or length<12 or at+length>len(filesystem) or at%4096+length>4096:
                raise RuntimeError('Factory JFFS2 node exceeds the reference Kernel 4KiB erase boundary')
            at=(at+length+3)&~3
        for name in ['u-boot.bin','uImage','nuc980-chili.dtb']:shutil.copy2(image/name,out/name)
        (out/'env.txt').write_bytes((project/'board/chili/environment.txt').read_text().replace('\r\n','\n').replace('\n','\r\n').encode('ascii'))
        shutil.copy2(project/'build/linux/m032_rgb_usb',out/'m032_rgb_usb')
        shutil.copy2(project/'build/linux/nu_uart_updated',out/'nu_uart_updated')
        files={p.name:{'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in out.iterdir() if p.is_file()}
        if files['rootfs.jffs2']['bytes']>0xdf0000:raise RuntimeError('JFFS2 exceeds partition')
        manifest={'schema':1,'board':'NUC980 Chili / NUC980DR61YC / 64MiB DDR / 32MiB W25Q256','board_acceptance':'pending for this exact product build','partitions':partitions,'files':files}
        (out/'release.json').write_text(json.dumps(manifest,indent=2)+'\n')
        (out/'NuWriter-plan.md').write_text('''# Blank SPI NOR installation

Board: NUC980 Chili, NUC980DR61YC, 64 MiB DDR, W25Q256 32 MiB.
USB boot mode and NuWriter DDR Init must match this board. UART0 is the console.
This is the complete input set for a new/empty Flash. Program and Verify each row.

| Order | File | NuWriter Image Type | Flash offset | Execute address |
|---|---|---|---|---|
| 1 | u-boot.bin | Loader | 0x00000000 | 0x00e00000 |
| 2 | env.txt | Environment | 0x00080000 | N/A |
| 3 | uImage | Data | 0x00200000 | N/A |
| 4 | nuc980-chili.dtb | Data | 0x01200000 | N/A |
| 5 | rootfs.jffs2 | Data | 0x01210000 | N/A |

NuWriter imports env.txt and generates the CRC-bearing environment image.
m032_rgb_usb and nu_uart_updated are Linux ELF files for reference/UART update;
do not program them as independent raw Flash images. They are already integrated
inside the built-in rootfs in uImage. rootfs.jffs2 initializes persistent app storage.

After all five Verify operations succeed, return to SPI-NOR boot and Reset.
Use UART0 to check Linux boot and the UART4 receiver. Connect the PC updater to
J2 pin10 PC9 TX -> adapter RX, pin11 PC10 RX <- adapter TX, pin12 GND.
Use 3.3V TTL, 115200 8N1, no flow control. J4 remains SHORT for the USB Host.

This partition map differs from a 12 MiB Kernel layout. Use this env/DTB/image
set together. No preexisting board is flashed by the build/package scripts.
''')
        names=sorted(p.name for p in out.iterdir() if p.is_file())
        (out/'SHA256SUMS').write_text(''.join(hashlib.sha256((out/n).read_bytes()).hexdigest()+'  '+n+'\n' for n in names))
    except Exception:
        (out/'INCOMPLETE.txt').write_text('Packaging failed; this directory is not a flashable release.\n')
        raise
    print('Validated complete NuWriter release:',out)

if __name__=='__main__':
    if len(sys.argv)!=4:raise SystemExit('Usage: package_nuwriter.py BUILDROOT PROJECT NEW_RELEASE_DIRECTORY')
    package(*sys.argv[1:])
