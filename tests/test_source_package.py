"""Verify delivered archive contents and run configuration tests after extraction."""
import contextlib
import importlib.util
import io
import os
from pathlib import Path, PurePosixPath
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile

PROJECT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('package_sources',PROJECT/'scripts/package_sources.py')
packager=importlib.util.module_from_spec(spec)
spec.loader.exec_module(packager)


class SourcePackage(unittest.TestCase):
    def setUp(self):
        self.temporary=tempfile.TemporaryDirectory(prefix='source-package-')
        self.addCleanup(self.temporary.cleanup)
        self.work=Path(self.temporary.name)
        self.extracted=self.work/'extracted'
        self.extracted.mkdir()
        with contextlib.redirect_stdout(io.StringIO()):
            self.bundle=packager.package(PROJECT,self.work/'delivery')
        self.archive=self.work/'delivery'/self.bundle['source_archive']
        with tarfile.open(self.archive,'r:gz') as tar:
            self.members=tar.getmembers()
            for member in self.members:
                path=PurePosixPath(member.name)
                self.assertTrue(member.isfile())
                self.assertFalse(path.is_absolute())
                self.assertNotIn('..',path.parts)
                target=self.extracted.joinpath(*path.parts)
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(tar.extractfile(member).read())
                if os.name!='nt':target.chmod(member.mode)

    def test_delivered_environment_and_extracted_build_tests(self):
        names={x.name for x in self.members}
        # This specific required text file was omitted from the first delivery.
        environment='board/chili/environment.txt'
        self.assertIn(environment,names)
        self.assertEqual((self.extracted/environment).read_bytes(),(PROJECT/environment).read_bytes())
        with zipfile.ZipFile(self.work/'delivery'/self.bundle['delivery_archive']) as archive:
            self.assertEqual(archive.read(environment),(PROJECT/environment).read_bytes())
            for image in packager.REQUIRED_DOCUMENT_IMAGES:
                self.assertIn(image,names)
                self.assertEqual((self.extracted/image).read_bytes(),(PROJECT/image).read_bytes())
                self.assertEqual(archive.read(image),(PROJECT/image).read_bytes())
        for member in self.members:
            path=PurePosixPath(member.name)
            self.assertNotIn('internal',path.parts)
            self.assertNotIn('ReadImage.bin',path.parts)
            self.assertNotEqual(path.name,'user_config.ini')
            self.assertFalse(len(path.parts)==1 and path.suffix.lower()=='.jpg')
            if path.suffix=='.sh' or member.name in ('board/chili/nu-update-start','board/chili/m032_rgb_usb'):
                self.assertNotIn(b'\r',(self.extracted/member.name).read_bytes())
                self.assertTrue(member.mode&0o111)
        environment_vars=dict(os.environ,PYTHONDONTWRITEBYTECODE='1')
        result=subprocess.run([sys.executable,'-B','tests/test_build_scripts.py'],cwd=self.extracted,
                              env=environment_vars,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        self.assertEqual(result.returncode,0,result.stdout)

    def test_missing_environment_stops_before_output(self):
        (self.extracted/'board/chili/environment.txt').unlink()
        output=self.work/'incomplete-delivery'
        with self.assertRaisesRegex(RuntimeError,'board/chili/environment.txt'):
            packager.package(self.extracted,output)
        self.assertFalse(output.exists())

    def test_missing_document_image_stops_before_output(self):
        image='assets/rgb-command-logs/01-static-red.jpg'
        (self.extracted/image).unlink()
        output=self.work/'incomplete-image-delivery'
        with self.assertRaisesRegex(RuntimeError,'01-static-red.jpg'):
            packager.package(self.extracted,output)
        self.assertFalse(output.exists())

    def test_missing_clock_porting_image_stops_before_output(self):
        image='assets/m032-clock-porting/02-spi0-hirc.png'
        (self.extracted/image).unlink()
        output=self.work/'incomplete-clock-image-delivery'
        with self.assertRaisesRegex(RuntimeError,'02-spi0-hirc.png'):
            packager.package(self.extracted,output)
        self.assertFalse(output.exists())

    def test_missing_protocol_guide_stops_before_output(self):
        (self.extracted/'docs/USB_RGB_PROTOCOL.md').unlink()
        output=self.work/'incomplete-protocol-delivery'
        with self.assertRaisesRegex(RuntimeError,'USB_RGB_PROTOCOL.md'):
            packager.package(self.extracted,output)
        self.assertFalse(output.exists())

    def test_text_exception_does_not_admit_unrelated_notes(self):
        private=self.extracted/'docs/internal/private-note.txt'
        private.parent.mkdir(parents=True)
        private.write_text('Synthetic private fixture.\n')
        (self.extracted/'docs/unrelated-note.txt').write_text('Synthetic unrelated fixture.\n')
        names={p.relative_to(self.extracted).as_posix() for p in packager.sources(self.extracted)}
        self.assertIn('board/chili/environment.txt',names)
        self.assertNotIn('docs/internal/private-note.txt',names)
        self.assertNotIn('docs/unrelated-note.txt',names)


if __name__=='__main__':
    unittest.main(verbosity=2)
