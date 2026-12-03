"""The pipeline is local only: no module imports networking or download libraries (static check)."""
import os
import re
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
FORBIDDEN = re.compile(r"^\s*(import|from)\s+(socket|ssl|urllib|http|requests|httpx|aiohttp|ftplib|smtplib|websocket|huggingface_hub|torch\.hub)\b", re.M)


class TestNoNetwork(unittest.TestCase):
    def test_no_network_imports(self):
        files = [os.path.join(HERE, "run_eval.py")] + [os.path.join(HERE, "svpipe", f) for f in os.listdir(os.path.join(HERE, "svpipe")) if f.endswith(".py")]
        self.assertGreater(len(files), 5)
        for path in files:
            with open(path) as f:
                text = f.read()
            self.assertIsNone(FORBIDDEN.search(text), path)
            self.assertNotIn("http://", text, path)
            self.assertNotIn("https://", text, path)


if __name__ == "__main__":
    unittest.main()
