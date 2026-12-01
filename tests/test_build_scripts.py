import importlib.util,json,struct,tempfile,unittest
from pathlib import Path
PROJECT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('configure_bsp',PROJECT/'scripts/configure_bsp.py')
configure=importlib.util.module_from_spec(spec);spec.loader.exec_module(configure)
spec=importlib.util.spec_from_file_location('package_nuwriter',PROJECT/'scripts/package_nuwriter.py')
packager=importlib.util.module_from_spec(spec);spec.loader.exec_module(packager)

def chili_source(partitions):
    return ('/ { apb { qspi0: spi@b0060000 { flash: flash@0 {\n'+partitions+
            '\n}; }; }; ahb { fmi@b0019000 { status = "disabled"; nand@0 { partitions {\n'
            'kernel@200000 { label = "kernel"; reg = <0x200000 0x1400000>; };\n'
            '}; }; }; }; };\n')

class BuildScripts(unittest.TestCase):
    def test_layout_bounds_and_environment(self):
        layout=json.loads((PROJECT/'board/chili/layout.json').read_text())
        self.assertEqual(layout['nor_path'],'/apb/spi@b0060000/flash@0')
        self.assertEqual(layout['rootfs'][0]+layout['rootfs'][1],layout['flash_bytes'])
        self.assertEqual(layout['kernel'][0]+layout['kernel'][1],layout['dtb'][0])
        self.assertEqual(layout['dtb'][0]+layout['dtb'][1],layout['rootfs'][0])
        env=dict(x.split('=',1) for x in (PROJECT/'board/chili/environment.txt').read_text().splitlines() if x)
        self.assertEqual([int(n,0) for n in env['loadkernel'].split()[2:]],[layout['kernel_read_ram']]+layout['kernel'])
        self.assertEqual([int(n,0) for n in env['loaddtb'].split()[2:]],[layout['dtb_ram']]+layout['dtb'])
        self.assertLess(layout['kernel_read_ram']+layout['kernel'][1],layout['dtb_ram'])
    def test_configuration_preserves_hooks_backups_and_is_idempotent(self):
        with tempfile.TemporaryDirectory(prefix='config-') as tmp:
            br=Path(tmp)
            source='BR2_TARGET_ROOTFS_INITRAMFS=y\nBR2_TARGET_ROOTFS_CPIO=y\nBR2_PACKAGE_LIBUSB=y\nBR2_LINUX_KERNEL_INTREE_DTS_NAME="nuvoton/nuc980-chili"\nBR2_ROOTFS_POST_BUILD_SCRIPT="board/vendor/setup.sh"\n'
            (br/'.config').write_text(source)
            dts=br/'output/build/linux/arch/arm/boot/dts/nuvoton/nuc980-chili.dts';dts.parent.mkdir(parents=True)
            original=chili_source('\n'.join('partition%d { label = "%s"; reg = <0 1>; };' % (i,n) for i,n in enumerate(['kernel','dtb','rootfs'])))
            dts.write_text(original)
            # Every input is checked before either canonical file is changed.
            dts.write_text(original.replace('"rootfs"','"unknown"'))
            with self.assertRaises(RuntimeError):configure.configure(br,PROJECT)
            self.assertEqual((br/'.config').read_text(),source)
            dts.write_text(original);configure.configure(br,PROJECT)
            once=(br/'.config').read_text();self.assertIn('board/vendor/setup.sh',once)
            configure.configure(br,PROJECT);self.assertEqual((br/'.config').read_text(),once)
            self.assertEqual(len(list(br.glob('.config.pre-rgb-*'))),1)
            self.assertEqual(next(br.glob('.config.pre-rgb-*')).read_text(),source)
            self.assertEqual(len(list(dts.parent.glob('nuc980-chili.dts.pre-rgb-*'))),1)
            self.assertIn('reg = <0x200000 0x1400000>',dts.read_text())
            self.assertIn('label = "kernel"; reg = <0x00200000 0x01000000>',dts.read_text())
    def test_source_scope_preserves_nand_comments_and_strings(self):
        layout=json.loads((PROJECT/'board/chili/layout.json').read_text())
        comment='/* } label = "kernel"; reg = <9 9>; { */'
        parts=comment+'\nnotice = "literal } {";\n'+ '\n'.join(
            'partition%d { label = "%s"; /* keep */ reg = <0 /* cells */ 1>; };' % (i,n)
            for i,n in enumerate(['kernel','dtb','rootfs']))
        source=chili_source(parts)
        updated=configure.update_nor_partitions(source,layout)
        self.assertIn(comment,updated)
        self.assertIn('0x00200000 /* cells */ 0x01000000',updated)
        self.assertEqual(updated[updated.index('ahb {'):],source[source.index('ahb {'):])
        self.assertEqual(configure.update_nor_partitions(updated,layout),updated)
    def test_missing_duplicate_or_malformed_nor_is_rejected(self):
        layout=json.loads((PROJECT/'board/chili/layout.json').read_text())
        parts='\n'.join('partition%d { label = "%s"; reg = <0 1>; };' % (i,n)
                        for i,n in enumerate(['kernel','dtb','rootfs']))
        for bad in (parts.replace('"rootfs"','"unknown"'),
                    parts+'\nother { label = "kernel"; reg = <2 3>; };',
                    parts.replace('<0 1>','<0 1 2>')):
            with self.assertRaises(RuntimeError):configure.update_nor_partitions(chili_source(bad),layout)
        with self.assertRaises(RuntimeError):
            configure.update_nor_partitions(chili_source(parts).replace('spi@b0060000','spi@b0061000'),layout)
    def test_compiled_partition_scope_ignores_nand_and_rejects_bad_nor(self):
        layout=json.loads((PROJECT/'board/chili/layout.json').read_text())
        root=layout['nor_path'];nodes={root:{'compatible':b'w25q256\0'}}
        for label in ('kernel','dtb','rootfs'):
            nodes[root+'/'+label]={'label':label.encode()+b'\0','reg':struct.pack('>II',*layout[label])}
        nodes['/ahb/fmi@b0019000/nand@0/partitions/kernel']={'label':b'kernel\0','reg':struct.pack('>II',0x200000,0x1400000)}
        self.assertEqual(packager.nor_partitions(nodes,root),{n:tuple(layout[n]) for n in ('kernel','dtb','rootfs')})
        duplicate=dict(nodes);duplicate[root+'/duplicate']={'label':b'kernel\0','reg':struct.pack('>II',1,2)}
        with self.assertRaises(RuntimeError):packager.nor_partitions(duplicate,root)
        missing=dict(nodes);del missing[root+'/dtb']
        with self.assertRaises(RuntimeError):packager.nor_partitions(missing,root)
        invalid=dict(nodes);invalid[root+'/dtb']={'label':b'dtb\0','reg':b'\0'*4}
        with self.assertRaises(RuntimeError):packager.nor_partitions(invalid,root)

if __name__=='__main__':unittest.main(verbosity=2)
