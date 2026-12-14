"""Model manifests: the same rules as the C++ registry, deterministic building, verification, and the dummy
model fixture shared with the C++ tests."""
import copy
import hashlib
import json
import os
import shutil
import tempfile
import unittest

from svpipe import fixtures, manifest as M

FIXTURE = os.path.join(os.path.dirname(__file__), "..", "..", "tests", "streams", "ai-dsp", "fixtures", "dummy-model")


class TestManifest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.m = fixtures.write_dummy_model(self.dir)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def test_built_manifest_is_valid_and_verifies(self):
        self.assertEqual(M.problems(self.m), [])
        self.assertEqual(M.verify_folder(self.dir)["name"], "sv-test-linear-fixture")
        # Independent reference: hashlib over the bytes written.
        self.assertEqual(self.m["files"][0]["sha256"], hashlib.sha256(fixtures.linear_model_bytes()).hexdigest())
        self.assertEqual(self.m["files"][0]["bytes"], 48)
        self.assertEqual(M.weights_sha256(self.m), self.m["files"][0]["sha256"])

    def test_committed_fixture_is_exactly_what_the_builder_writes(self):
        for name in ("linear.bin", "manifest.json"):
            with open(os.path.join(FIXTURE, name), "rb") as a, open(os.path.join(self.dir, name), "rb") as b:
                self.assertEqual(a.read(), b.read(), name)

    def test_tampering_is_detected(self):
        with open(os.path.join(self.dir, "linear.bin"), "r+b") as f:
            f.seek(20)
            f.write(b"\x7f")
        with self.assertRaises(ValueError):
            M.verify_folder(self.dir)

    def test_rules(self):
        def bad(**changes):
            m = copy.deepcopy(self.m)
            for k, v in changes.items():
                m[k] = v
            return M.problems(m)
        for path in ("../x.bin", "/x.bin", "a\\b.bin", "a//b.bin", "./x.bin", "C:x.bin", "manifest.json", ""):
            self.assertTrue(bad(files=[{"path": path, "sha256": "a" * 64, "bytes": 1}]), path)
        self.assertTrue(bad(files=[{"path": "x", "sha256": "A" * 64, "bytes": 1}]))
        self.assertTrue(bad(files=[{"path": "x", "sha256": "a" * 64, "bytes": -1}]))
        self.assertTrue(bad(name="../m"))
        self.assertTrue(bad(role="downloader"))
        self.assertTrue(bad(manifest_version=2))
        self.assertTrue(bad(auto_update=True))
        self.assertTrue(bad(licence={"code": "MIT"}))
        self.assertTrue(bad(role="embedding", output={"dims": 0}))
        self.assertTrue(bad(runtime={}))
        self.assertTrue(bad(preprocessing_version=""))

    def test_multi_file_weights_hash_matches_the_cpp_definition(self):
        m = {"files": [{"path": "a", "sha256": "1" * 64, "bytes": 1}, {"path": "b/c", "sha256": "2" * 64, "bytes": 2}]}
        expected = hashlib.sha256(("a\t" + "1" * 64 + "\nb/c\t" + "2" * 64 + "\n").encode()).hexdigest()
        self.assertEqual(M.weights_sha256(m), expected)

    def test_build_refuses_invalid(self):
        with self.assertRaises(ValueError):
            M.build(self.dir, ["linear.bin"], name="bad name", version="1", role="head", licence={"code": "MIT", "weights": "MIT"},
                    input={"sample_rate": 1, "channels": 1}, output={}, preprocessing_version="p", runtime={"format": "f"})


if __name__ == "__main__":
    unittest.main()
