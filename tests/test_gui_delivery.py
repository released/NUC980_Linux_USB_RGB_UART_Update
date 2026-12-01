"""Verify the single approved prebuilt delivery and its rejection boundaries."""
import copy
import hashlib
import json
from pathlib import Path
import runpy
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
CHECK = runpy.run_path(str(ROOT / 'scripts/verify_public_source.py'))['check_gui_delivery']


class GuiDelivery(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (ROOT / 'build/NUC980AppUpdater.exe').is_file():
            raise unittest.SkipTest('The source-only archive does not include the Windows GUI delivery')
        cls.data = (ROOT / 'build/NUC980AppUpdater.exe').read_bytes()
        cls.manifest = json.loads((ROOT / 'scripts/gui_delivery.json').read_text(encoding='utf-8'))
        cls.version = (ROOT / 'VERSION').read_text().strip()

    def test_approved_formal_gui(self):
        CHECK(self.data, self.manifest, self.version)

    def test_changed_content_is_rejected(self):
        data = bytearray(self.data)
        data[-1] ^= 1
        with self.assertRaises(RuntimeError):
            CHECK(data, self.manifest, self.version)

    def test_wrong_path_version_and_size_are_rejected(self):
        for key, value in [('path', 'build/debug/NUC980AppUpdater.exe'),
                           ('version', '9.9.9.999'), ('bytes', 1)]:
            with self.subTest(key=key):
                manifest = copy.deepcopy(self.manifest)
                manifest[key] = value
                with self.assertRaises(RuntimeError):
                    CHECK(self.data, manifest, self.version)

    def test_other_pe_machine_is_rejected_even_with_valid_hash(self):
        data = bytearray(self.data)
        pe = struct.unpack_from('<I', data, 0x3c)[0]
        struct.pack_into('<H', data, pe + 4, 0x14c)
        manifest = copy.deepcopy(self.manifest)
        manifest['sha256'] = hashlib.sha256(data).hexdigest()
        with self.assertRaises(RuntimeError):
            CHECK(data, manifest, self.version)

    def test_non_pe_is_rejected_even_with_valid_hash(self):
        data = b'not an executable' * 32
        manifest = copy.deepcopy(self.manifest)
        manifest.update(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
        with self.assertRaises(RuntimeError):
            CHECK(data, manifest, self.version)


if __name__ == '__main__':
    unittest.main(verbosity=2)
