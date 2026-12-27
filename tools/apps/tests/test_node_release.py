"""Exercise the node publisher with a fresh ZX image and a temporary store."""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

APPS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APPS / "scripts"))
from node_release import import_node_app, node_app_release, signing_message

APP_ID = "org.ziran.greeting"


class NodeReleaseTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "greeting.zx"
            subprocess.run([APPS.parents[1] / "ziran", "build", APPS / "tests/fixture/greeting.ts",
                            "-o", image], check=True)
            cls.image = image.read_bytes()

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.key = Ed25519PrivateKey.generate()
        public = self.key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
        self.pins = [dict(node_app_ids=[APP_ID], key_id="fixture", public_key=public.hex())]

    def sign(self, data, sequence=1, revision=1):
        ledger = self.root / "ledger.json"
        app = dict(id=APP_ID, sequence=sequence, version=f"1.0.{sequence}")
        ledger.write_text(json.dumps(dict(zx_revision=revision, host_api=1, module_api=1,
                                          node_apps={"greeting": app})))
        (self.root / "greeting.zx").write_bytes(data)
        return node_app_release("greeting", self.key, "fixture", ledger_path=ledger,
                                bundle_directory=self.root, publishers=self.pins)

    def packet(self, value, data):
        # Give malformed images matching digests and signatures to isolate header checks.
        artifact = dict(variant="module", size=len(data), sha256=sha256(data).hexdigest())
        value = dict(value, artifacts=[artifact])
        value["signature"] = self.key.sign(signing_message(value)).hex()
        encoded = json.dumps(value).encode("ascii")
        path = f"{APP_ID}/{artifact['sha256']}.zx"
        return {path: data, path + ".release-v2.json": encoded,
                f"{APP_ID}/latest-v2.json": encoded,
                f"{APP_ID}/release-{value['sequence']}.json": encoded}

    def test_header_required_for_signing_and_import(self):
        value, data = self.sign(self.image)
        with self.assertRaisesRegex(ValueError, "ledger"):
            self.sign(data, revision=4)
        for offset in (3, 4, 8, 12, 15):
            with self.subTest(offset=offset):
                damaged = bytearray(data)
                if offset == 15:
                    del damaged[15:]
                else:
                    damaged[offset] ^= 1
                with self.assertRaisesRegex(ValueError, "ZX01|executable size"):
                    self.sign(damaged)
                with self.assertRaisesRegex(ValueError, "ZX header|module artifact"):
                    import_node_app(self.packet(value, bytes(damaged)), self.root, self.pins, APP_ID)
        self.assertFalse((self.root / APP_ID).exists())

    def test_optional_sections_and_unknown_bits(self):
        for mask in (7, 23, 39, 55):
            with self.subTest(mask=mask):
                data = bytearray(self.image)
                data[12:16] = mask.to_bytes(4, "little")
                value, payload = self.sign(data, sequence=mask)
                import_node_app(self.packet(value, payload), self.root, self.pins, APP_ID)
        for bit in (8, 64, 128, 1 << 31):
            with self.subTest(bit=bit):
                data[12:16] = (55 | bit).to_bytes(4, "little")
                with self.assertRaisesRegex(ValueError, "ZX01"):
                    self.sign(data)
                with self.assertRaisesRegex(ValueError, "ZX header"):
                    import_node_app(self.packet(value, bytes(data)), self.root, self.pins, APP_ID)

    def test_history_keeps_only_current_images(self):
        first, data = self.sign(self.image)
        import_node_app(self.packet(first, data), self.root, self.pins, APP_ID)
        second, _ = self.sign(self.image, sequence=2)
        damaged = bytearray(data)
        damaged[3] ^= 1
        damaged[4] ^= 1
        for name, content in self.packet(second, bytes(damaged)).items():
            if name.endswith((".zx", "release-2.json")):
                (self.root / name).write_bytes(content)
        third, data = self.sign(self.image, sequence=3)
        import_node_app(self.packet(third, data), self.root, self.pins, APP_ID)
        store = self.root / APP_ID
        self.assertEqual(json.loads((store / "latest-v2.json").read_bytes()), third)
        history = json.loads((store / "history-v2.json").read_bytes())
        self.assertEqual(history["versions"], [third, first])


if __name__ == "__main__":
    unittest.main()
