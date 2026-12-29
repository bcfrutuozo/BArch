"""agent/hardware_pics.py: the pure parsing and naming, and the manifest round trip.

    python3 -m unittest discover -s agent/tests
"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import hardware_pics as hp  # noqa: E402


class Slug(unittest.TestCase):
    def test_lowercases_and_dashes(self):
        self.assertEqual(hp.slug("AMD Ryzen 9 9950X3D"), "amd-ryzen-9-9950x3d")

    def test_collapses_punctuation(self):
        self.assertEqual(hp.slug("G.Skill F5-6000J3040G32G"), "g-skill-f5-6000j3040g32g")

    def test_strips_edges(self):
        self.assertEqual(hp.slug("  MEG X870E GODLIKE (MS-7E48)  "), "meg-x870e-godlike-ms-7e48")


class LogoSubject(unittest.TestCase):
    def test_a_family_word_in_the_model_wins_over_the_bare_vendor(self):
        self.assertEqual(hp.logo_subject("AMD", "AMD Ryzen 9 9950X3D", "cpu"), "ryzen")

    def test_an_amd_gpu_gets_radeon_not_the_bare_amd_logo(self):
        self.assertEqual(hp.logo_subject("AMD", "Radeon RX 7900 XTX", "gpu"), "radeon")

    def test_a_cpu_with_no_family_word_falls_back_to_the_vendor(self):
        self.assertEqual(hp.logo_subject("AMD", "AMD A10-7860K", "cpu"), "amd")

    def test_nvidia_gpu_gets_geforce(self):
        self.assertEqual(hp.logo_subject("NVIDIA", "GeForce RTX 5090", "gpu"), "geforce")

    def test_intel_core_only_when_both_vendor_and_word_match(self):
        self.assertEqual(hp.logo_subject("Intel", "Core i9-14900K", "cpu"), "intel core")

    def test_intel_arc_only_for_a_gpu(self):
        self.assertEqual(hp.logo_subject("Intel", "Arc A770", "gpu"), "intel arc")

    def test_board_vendor_micro_star_is_recognised(self):
        self.assertEqual(hp.logo_subject("Micro-Star", "MEG X870E GODLIKE (MS-7E48)", "board"), "micro-star")

    def test_memory_vendor_g_skill_is_recognised(self):
        self.assertEqual(hp.logo_subject("G.Skill", "F5-6000J3040G32G", "memory"), "g.skill")

    def test_disk_brand_found_in_the_bare_model_when_vendor_is_blank(self):
        self.assertEqual(hp.logo_subject("", "WD_BLACK SN8100 2000GB", "disk"), "wd_black")

    def test_nothing_recognised_falls_back_to_the_lowercased_vendor(self):
        self.assertEqual(hp.logo_subject("Nobody Really", "Some Part", "board"), "nobody really")

    def test_none_without_any_vendor_or_recognised_word(self):
        self.assertIsNone(hp.logo_subject("", "Some Part", "board"))

    def test_the_system_itself_is_arch_linux(self):
        self.assertEqual(hp.logo_subject("Arch Linux", "Arch Linux", "system"), "arch linux")

    def test_windows_in_the_model_wins_over_the_bare_microsoft_vendor(self):
        self.assertEqual(hp.logo_subject("Microsoft", "Microsoft Windows", "system"), "windows")

    def test_a_screen_made_by_dell(self):
        self.assertEqual(hp.logo_subject("Dell", "AW3225QF", "screen"), "dell")

    def test_a_network_card_brand_found_in_its_name(self):
        self.assertEqual(hp.logo_subject("", "Aquantia AQtion AQC113CS NBase-T", "network"), "aquantia")
        self.assertEqual(hp.logo_subject("", "Realtek RTL8126 5GbE Controller", "network"), "realtek")

    def test_a_usb_peripheral_brand_found_in_its_name(self):
        self.assertEqual(hp.logo_subject("", "Logitech BRIO", "usb"), "logitech")


class ManifestRoundTrip(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.state, self.manifest = hp.STATE, hp.MANIFEST
        hp.STATE = Path(self.dir.name)
        hp.MANIFEST = hp.STATE / "manifest.json"

    def tearDown(self):
        hp.STATE, hp.MANIFEST = self.state, self.manifest

    def test_empty_when_there_is_none(self):
        self.assertEqual(hp.load_manifest(), {})

    def test_saves_and_loads_back(self):
        hp.save_manifest({"ryzen": {"file": "x.jpg"}})
        self.assertEqual(hp.load_manifest()["ryzen"]["file"], "x.jpg")

    def test_resolve_reuses_a_cached_file_without_any_network(self):
        key = hp.slug("ryzen")
        pic = hp.STATE / f"{key}.jpg"
        hp.STATE.mkdir(parents=True, exist_ok=True)
        pic.write_bytes(b"cached")
        hp.save_manifest({key: {"file": str(pic)}})
        out = hp.resolve("AMD", "AMD Ryzen 9 9950X3D", "cpu")
        self.assertEqual(out, {"ok": True, "path": str(pic)})

    def test_resolve_with_blank_model(self):
        self.assertEqual(hp.resolve("AMD", "", "cpu"), {"ok": False})

    def test_resolve_with_an_unrecognised_brand_asks_for_nothing_and_fails(self):
        calls = []
        real_find_logo = hp.find_logo
        hp.find_logo = lambda subject: calls.append(subject) or None
        try:
            out = hp.resolve("Nobody Really", "Some Part", "board")
        finally:
            hp.find_logo = real_find_logo
        self.assertEqual(out, {"ok": False})
        self.assertEqual(calls, ["nobody really"])

    def test_resolve_fetches_the_brand_logo_once_and_shares_it_with_another_part(self):
        fetched = []

        def fake_find_logo(subject):
            fetched.append(subject)
            return ("https://example.com/page", "https://example.com/logo.png")

        real_find_logo, real_fetch_bytes = hp.find_logo, hp.fetch_bytes
        hp.find_logo = fake_find_logo
        hp.fetch_bytes = lambda url, timeout=8: b"a logo"
        try:
            first = hp.resolve("Micro-Star", "MEG X870E GODLIKE (MS-7E48)", "board")
            second = hp.resolve("Micro-Star", "A620M PRO", "board")
        finally:
            hp.find_logo, hp.fetch_bytes = real_find_logo, real_fetch_bytes

        self.assertTrue(first["ok"])
        self.assertEqual(first, second)          # the same shared, brand-level file
        self.assertEqual(fetched, ["micro-star"])          # fetched once, reused for the second board


if __name__ == "__main__":
    unittest.main()
