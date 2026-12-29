"""agent/sensors.py: the readings of barch-sensors as metrics, and the conversation with it."""
import json
import os
import socket
import sys
import tempfile
import threading
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import sensors  # noqa: E402

NAMES = [["Processor", "All of it", "load", None, "cpu.pct"], ["Processor", "Tctl", "temp", 95, "cpu.temp"], ["Memory", "Used", "data", 64 * 2**30, "ram.used_gb"],
         ["Memory", "Swap used", "data", 2**30, ""], ["RTX", "Memory used", "data", 32 * 2**30, "gpu.vram_gb"], ["Network a", "Received", "rate", None, "net.rx_mb"],
         ["Power supply", "Fan", "fan", None, "psu.fan"], ["Board", "VIN0", "volt", None, ""]]
VALUES = [12.5, 50, 16 * 2**30, 2**29, 8 * 2**30, 2e6, 900, 1]


class Sensors(unittest.TestCase):
    def test_rows(self):
        self.assertEqual(dict(sensors.rows(NAMES, VALUES)),
                         {"cpu.pct": 12.5, "cpu.temp": 50.0, "temp.k10temp": 50.0, "ram.used_gb": 16.0, "ram.pct": 25.0, "swap.pct": 50.0, "gpu.vram_gb": 8.0,
                          "gpu.vram_pct": 25.0, "net.rx_mb": 2.0})

    @unittest.skipUnless(hasattr(socket, "AF_UNIX"), "barch-sensors is Linux's")
    def test_ask(self):
        with tempfile.TemporaryDirectory() as d:
            os.environ["BARCH_SENSORS"] = f"{d}/s"
            self.addCleanup(os.environ.pop, "BARCH_SENSORS")
            client = sensors.Client()
            self.assertIsNone(client.ask())          # nobody there
            server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            self.addCleanup(server.close)
            server.bind(f"{d}/s")
            server.listen()

            def serve():
                c, _ = server.accept()
                f = c.makefile("rwb")
                for turn in range(2):
                    f.readline()
                    said = [{"k": "names", "names": NAMES}] if not turn else [{"k": "now", "at": 1, "v": [0] * 8}, {"k": "psu", "at": 1, "error": "old"}]
                    for o in [*said, {"k": "now", "at": 9e9, "v": VALUES}, {"k": "psu", "at": 9e9, "telemetry": "00"}]:
                        f.write(json.dumps(o).encode() + b"\n")
                    f.flush()
                f.close()
                c.close()

            t = threading.Thread(target=serve)
            t.start()
            self.assertEqual(dict(client.ask()["rows"])["cpu.pct"], 12.5)
            self.assertEqual(client.ask()["psu"]["telemetry"], "00")          # not what was told before the question
            t.join()
            self.assertIsNone(client.ask(1))          # it went away: said so, and tried again the next time
            client.close()


if __name__ == "__main__":
    unittest.main()
