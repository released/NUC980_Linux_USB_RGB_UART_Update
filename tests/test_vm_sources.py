"""Exercise source replacement and preservation without touching a real VM/BSP."""
import hashlib
import importlib.util
import io
from pathlib import Path
import tarfile
import tempfile
import unittest

PROJECT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('install_vm_sources',PROJECT/'scripts/install_vm_sources.py')
installer=importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


class VmSources(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='vm-sources-')
        self.addCleanup(self.temporary.cleanup)
        self.root=Path(self.temporary.name)
        self.target=self.root/'product'
        self.old=self.make_archive('old.tar.gz',{'README.md':b'old\n'})
        self.new=self.make_archive('new.tar.gz',{'README.md':b'new\n','board/chili/environment.txt':b'bootdelay=3\n'})

    def make_archive(self,name,files):
        path=self.root/name
        with tarfile.open(path,'w:gz') as archive:
            for name,data in files.items():
                info=tarfile.TarInfo(name);info.size=len(data);info.mode=0o644
                archive.addfile(info,io.BytesIO(data))
        return path

    def test_upgrade_preserves_old_tree_and_repeated_entry(self):
        installer.install(self.old,self.target)
        (self.target/'local-notes.txt').write_bytes(b'preserve unknown file\n')
        installer.install(self.new,self.target,self.old)
        backup=self.root/('product.before-'+hashlib.sha256(self.new.read_bytes()).hexdigest()[:12])
        self.assertEqual((backup/'README.md').read_bytes(),b'old\n')
        self.assertEqual((backup/'local-notes.txt').read_bytes(),b'preserve unknown file\n')
        self.assertEqual((self.target/'README.md').read_bytes(),b'new\n')
        self.assertTrue((self.target/'board/chili/environment.txt').is_file())
        installer.install(self.new,self.target,self.old)
        self.assertEqual(len(list(self.root.glob('product.before-*'))),1)

    def test_edited_source_stops_before_replacement(self):
        installer.install(self.old,self.target)
        (self.target/'README.md').write_bytes(b'user edit\n')
        with self.assertRaisesRegex(RuntimeError,'edited or removed'):
            installer.install(self.new,self.target,self.old)
        self.assertEqual((self.target/'README.md').read_bytes(),b'user edit\n')
        self.assertFalse(list(self.root.glob('product.before-*')))

    def test_unsafe_archive_stops_before_target_creation(self):
        bad=self.make_archive('bad.tar.gz',{'../outside.txt':b'escape'})
        with self.assertRaisesRegex(RuntimeError,'Unsafe'):
            installer.install(bad,self.target)
        self.assertFalse(self.target.exists())
        self.assertFalse((self.root/'outside.txt').exists())


if __name__=='__main__':
    unittest.main(verbosity=2)
