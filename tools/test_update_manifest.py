import json
import subprocess
import tempfile
import unittest
from pathlib import Path

import update_manifest as updates


class ManifestTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.manifest = self.folder / "updates.json"
        self.signature = self.folder / "updates.json.sig"
        self.args = (
            self.folder,
            "1.2.3",
            "stable",
            12,
            "2027-01-01T00:00:00Z",
            "2027-01-31T00:00:00Z",
            "https://example.org/v1.2.3",
        )
        for name in updates.packages("1.2.3"):
            (self.folder / name).write_bytes(b"binary")
        self.asset = self.folder / "nounn-1.2.3-windows-x64-setup.exe"

    def keypair(self, name):
        key, public = self.folder / name, self.folder / (name + ".pub")
        updates.openssl("genpkey", "-algorithm", "Ed25519", "-out", key)
        updates.openssl("pkey", "-in", key, "-pubout", "-out", public)
        return key, public

    def test_deterministic_unsigned_output(self):
        self.signature.write_bytes(b"stale")
        payload = updates.canonical(*self.args)
        updates.generate(self.folder, payload, None)
        self.assertFalse(self.signature.exists())
        self.assertEqual(updates.canonical(*self.args), self.manifest.read_bytes())
        data = json.loads(payload)
        self.assertEqual(data["schema_version"], 1)
        self.assertEqual(len(data["assets"]), 7)
        installer = next(a for a in data["assets"] if a["filename"] == self.asset.name)
        self.assertEqual(installer["url"], f"{self.args[-1]}/{self.asset.name}")
        self.assertEqual(installer["size"], 6)
        self.assertEqual(installer["package_type"], "setup")

    def test_sign_and_verify_exact_bytes(self):
        key, public = self.keypair("key")
        payload = updates.canonical(*self.args)
        updates.generate(self.folder, payload, key)
        updates.verify(self.folder, public)
        first = self.signature.read_bytes()
        updates.generate(self.folder, payload, key)
        self.assertEqual(first, self.signature.read_bytes())
        self.manifest.write_bytes(payload + b"\n")
        with self.assertRaises(subprocess.CalledProcessError):
            updates.verify(self.folder, public)

    def test_wrong_public_key(self):
        key, _ = self.keypair("key")
        _, wrong = self.keypair("wrong")
        updates.generate(self.folder, updates.canonical(*self.args), key)
        with self.assertRaises(subprocess.CalledProcessError):
            updates.verify(self.folder, wrong)

    def test_changed_or_missing_asset(self):
        key, public = self.keypair("key")
        updates.generate(self.folder, updates.canonical(*self.args), key)
        self.asset.write_bytes(b"edited")
        with self.assertRaisesRegex(ValueError, "digest"):
            updates.verify(self.folder, public)
        self.asset.unlink()
        with self.assertRaisesRegex(ValueError, "missing"):
            updates.verify(self.folder, public)
        with self.assertRaisesRegex(ValueError, "missing"):
            updates.canonical(*self.args)

    def test_invalid_metadata(self):
        for index, value in [
            (1, "../1"),
            (3, 0),
            (5, self.args[4]),
            (6, "http://example.org"),
        ]:
            args = list(self.args)
            args[index] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                updates.canonical(*args)
