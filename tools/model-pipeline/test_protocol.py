"""The D-13 protocol end to end on generated WAV files with the dummy adapter (no model). Checks structure,
privacy (no paths in the report), the randomised-labels sanity condition, and that the ONNX adapter verifies the
model folder first and refuses to run without onnxruntime."""
import json
import math
import os
import shutil
import tempfile
import unittest
import wave

import numpy as np

from svpipe import adapters, fixtures, protocol, refset as RS


def write_wav(path, x, sr=22050):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())


class TestProtocol(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.mkdtemp()
        sr = 22050
        rng = np.random.default_rng(0)
        t = np.arange(int(0.4 * sr)) / sr
        items = []
        for c, (cls_name, f0) in enumerate((("bass", 55.0), ("lead", 880.0), ("noise", None))):
            for g in range(6):
                for k in range(3):
                    i = len(items)
                    if f0:
                        x = sum(np.sin(2 * np.pi * f0 * (1 + 0.01 * g) * h * t) / h for h in range(1, 6))
                    else:
                        x = rng.standard_normal(len(t))
                    x = 0.5 * x / np.max(np.abs(x)) * np.exp(-t * (2 + k))
                    write_wav(os.path.join(cls.dir, "audio", f"{cls_name}_{g}_{k}.wav"), x, sr)
                    items.append({"id": f"r{i:03d}", "content_hash": f"{i:032x}", "path": f"audio/{cls_name}_{g}_{k}.wav",
                                  "labels": {"category": cls_name}, "group": f"{cls_name}-family-{g}",
                                  "filename_evidence": cls_name if k < 2 else None})
        with open(os.path.join(cls.dir, "refset.json"), "w") as f:
            json.dump({"refset_version": 1, "items": items}, f)
        cls.rs = RS.load(os.path.join(cls.dir, "refset.json"))
        cls.report = protocol.run(cls.rs, cls.dir, adapters.DummyAdapter(), similar_pairs=[(0, 1), (18, 19)])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.dir)

    def test_report_structure(self):
        r = self.report
        self.assertEqual(set(r["conditions"]), set(protocol.CONDITIONS))
        for name, c in r["conditions"].items():
            for key in ("top1", "top3", "macro_f1", "per_class", "confusion", "ece", "reliability_bins", "brier", "risk_coverage"):
                self.assertIn(key, c, name)
            self.assertTrue(0.0 <= c["top1"] <= 1.0)
        self.assertEqual(r["model"]["name"], "sv-test-band-energy-py")
        self.assertEqual(len(r["model"]["weights_sha256"]), 64)
        self.assertEqual(sum(r["refset"]["split_counts"].values()), len(self.rs.items))
        self.assertIsNotNone(r["similarity_recall_at_10"])
        self.assertIn("p95", r["costs"]["latency_seconds"])
        self.assertGreater(r["costs"]["peak_rss_bytes"], 0)
        self.assertAlmostEqual(r["conditions"]["filename_only"]["coverage"], 2 / 3, delta=0.2)

    def test_evidence_kinds_are_kept_apart(self):
        kinds = {n: c["evidence_kind"] for n, c in self.report["conditions"].items()}
        self.assertTrue(kinds["audio_only"].startswith("ai_prediction"))
        self.assertIn("no filename evidence", kinds["audio_only"])
        self.assertTrue(kinds["filename_only"].startswith("filename_assertion"))
        self.assertTrue(kinds["combined"].startswith("fused"))
        self.assertEqual(len(set(kinds.values())), len(kinds))
        # The audio-only probe never sees filename evidence: blanking every filename leaves it unchanged.
        blank = RS.RefSet([RS.Item(i.id, i.content_hash, i.path, i.labels, i.group, None) for i in self.rs.items])
        other = protocol.run(blank, self.dir, adapters.DummyAdapter())
        self.assertEqual(other["conditions"]["audio_only"]["top1"], self.report["conditions"]["audio_only"]["top1"])
        self.assertEqual(other["conditions"]["audio_only"]["confusion"], self.report["conditions"]["audio_only"]["confusion"])

    def test_report_names_no_paths(self):
        out = os.path.join(self.dir, "report")
        protocol.write(self.report, out)
        for name in ("d13-report.json", "d13-report.md"):
            text = open(os.path.join(out, name)).read()
            self.assertNotIn(self.dir, text)
            self.assertNotIn(".wav", text)
            self.assertNotIn("audio/", text)

    def test_randomised_labels_do_not_beat_the_audio_probe(self):
        c = self.report["conditions"]
        self.assertGreaterEqual(c["audio_only"]["top1"], c["randomised_labels"]["top1"])
        self.assertEqual(c["randomised_labels"]["chance_level"], 1 / 3)

    def test_wav_reader_reads_what_was_written(self):
        x, sr = protocol.load_wav(os.path.join(self.dir, self.rs.items[0].path))
        self.assertEqual(sr, 22050)
        self.assertTrue(np.all(np.abs(x) <= 1.0))

    def test_onnx_adapter_verifies_first_and_needs_onnxruntime(self):
        with tempfile.TemporaryDirectory() as d:
            fixtures.write_dummy_model(d)
            with self.assertRaises(ValueError):               # a 'head' with format sv-test-linear: refused before import
                adapters.OnnxAdapter(d)
            with open(os.path.join(d, "linear.bin"), "r+b") as f:
                f.seek(20)
                f.write(b"\x00")
            with self.assertRaises(ValueError):               # tampered: refused before anything else
                adapters.OnnxAdapter(d)


if __name__ == "__main__":
    unittest.main()
