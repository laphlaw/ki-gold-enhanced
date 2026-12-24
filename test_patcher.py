"""Small tests with synthetic data only. See README for the full acceptance test."""

from pathlib import Path
import tempfile, unittest, zipfile
from unittest.mock import patch
import patcher
import inputs


class PatcherTests(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root = Path(d.name)

    def test_no_overwrite(self):
        out = self.root / "keep.z64"
        out.write_bytes(b"keep")
        with self.assertRaises(FileExistsError):
            patcher.rebuild(out, out, out, out)
        self.assertEqual(out.read_bytes(), b"keep")

    def test_wrong_gold(self):
        rom = self.root / "bad.z64"
        rom.write_bytes(bytes(12582912))
        with self.assertRaisesRegex(ValueError, "Rev 2"):
            patcher.verify_gold(rom)

    def test_reject_missing_chips_and_ignore_paths(self):
        z = self.root / "wrong.zip"
        with zipfile.ZipFile(z, "w") as f:
            f.writestr("../outside", b"no")
            f.writestr("ki2-l14.u98", bytes(524288))
        with self.assertRaisesRegex(ValueError, "ki2-l14.u98"):
            inputs.chips(z, self.root / "chips")
        self.assertFalse((self.root / "outside").exists())

    def test_nested_chip_names(self):
        import hashlib

        z = self.root / "chips.zip"
        mock = bytes(524288)
        with zipfile.ZipFile(z, "w") as f:
            f.writestr("nested/TEST.U98", mock)
        with patch.dict(
            inputs.ki2.ROMS, {"test.u98": hashlib.sha1(mock).hexdigest()}, clear=True
        ):
            inputs.chips(z, self.root / "chips")
        self.assertEqual((self.root / "chips/test.u98").read_bytes(), mock)

    def test_vadpcm_alignment(self):
        from sound import aligned_shorts

        for count in (8, 16, 64, 128):
            buffer = aligned_shorts(count)
            self.assertEqual(buffer.nbytes, 2 * count)
            self.assertEqual(buffer.ctypes.data % 16, 0)
            self.assertFalse(buffer.any())

    def test_palette_tie_order(self):
        # Every color is a center, isolating the seed order from nearest ties.
        import hashlib
        import numpy as np
        from hybrid_palette import pal

        a = np.arange(1024)
        pixels = np.repeat(2 * a + 1, 1 + a % 7)
        _, centers = pal(pixels, 1024)
        self.assertEqual(
            hashlib.sha256(centers.astype("u1").tobytes()).hexdigest(),
            "7cda4f805a9c23a3ac0ebc55c61aa828aae53904c64cec918d93887fec840f60",
        )

    def test_reject_raw(self):
        raw = self.root / "short.raw"
        raw.write_bytes(bytes(1024))
        with self.assertRaisesRegex(ValueError, "disk"):
            inputs.disk(raw, self.root)


if __name__ == "__main__":
    unittest.main()
