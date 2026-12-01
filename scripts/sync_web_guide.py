#!/usr/bin/env python3
"""Project maintained installation/protocol guides and their reviewed images."""
import argparse
import re
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--web-root',type=Path,required=True)
p.add_argument('--check',action='store_true')
a=p.parse_args()
root=Path(__file__).resolve().parents[1]
topic=a.web_root.resolve()/'slide_NUC980_Chili_Linux_6_6'
if not topic.is_dir() or not (a.web_root/'web-site.json').exists():
    raise SystemExit('Expected existing website/topic not found.')
projections=(
    ('INSTALLATION.md','product-uart.md','[指南首頁](index.html) · [上一章：libusb 與 M032](libusb.html) · [下一章：USB 逐 byte 格式](usb-protocol.html)'),
    ('USB_RGB_PROTOCOL.md','usb-protocol.md','[指南首頁](index.html) · [上一章：產品映像與 RGB 控制](product-uart.html)')
)
images=set()
layout_source=root/'board/chili/layout.json'
layout_target=topic/'contracts/chili-layout.json'
if a.check:
    if not layout_target.is_file() or layout_target.read_bytes()!=layout_source.read_bytes():
        raise SystemExit('Website Chili layout differs from the canonical source.')
else:
    layout_target.parent.mkdir(parents=True,exist_ok=True)
    layout_target.write_bytes(layout_source.read_bytes())
for source_name,target_name,navigation in projections:
    source=(root/'docs'/source_name).read_text(encoding='utf-8')
    assets=sorted(set(re.findall(r'!\[[^\]]*\]\(\.\./assets/((?:rgb-(?:command|vendor)-logs/[a-z0-9-]+\.jpg|m032-clock-porting/[a-z0-9-]+\.png))\)',source)))
    for name in assets:
        original=root/'assets'/name
        projected=topic/'assets'/name
        data=original.read_bytes()
        if a.check:
            if not projected.is_file() or projected.read_bytes()!=data:
                raise SystemExit('Website image differs from the canonical source: '+name)
        else:
            projected.parent.mkdir(parents=True,exist_ok=True)
            if not projected.exists() or projected.read_bytes()!=data:
                projected.write_bytes(data)
        images.add(name)
    text=source.replace('[USB 測試指南](../LinuxHost/QUICKSTART.md)','[USB 協定與操作](libusb.html)')
    for folder in ('rgb-command-logs','rgb-vendor-logs','m032-clock-porting'):
        text=text.replace('../assets/'+folder+'/','assets/'+folder+'/')
    text=text.replace('(USB_RGB_PROTOCOL.md','(usb-protocol.html').replace('(INSTALLATION.md','(product-uart.html')
    text=navigation+'\n\n<a id="article_top"></a>\n\n'+text+'\n[回到指南首頁](index.html)\n'
    target=topic/target_name
    if a.check:
        if not target.is_file() or target.read_text(encoding='utf-8')!=text:
            raise SystemExit('Website guide differs from the canonical source: '+source_name)
    else:
        target.write_text(text,encoding='utf-8')
print('PASS '+str(len(projections))+' canonical guide, Chili layout and '+str(len(images))+' image projections'+(' (read-only)' if a.check else ''))
