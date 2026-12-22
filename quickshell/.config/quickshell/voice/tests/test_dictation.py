"""When a dictation ends."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import voice  # noqa: E402


def ends(stop="", tail=0, speech=100, silence=0, frames=500, start=4, end=0, wait=0, most=90000):
    return voice.dictation_end(stop, tail, speech, silence, frames, start, end, wait, most)


class DictationEnd(unittest.TestCase):
    def test_defaults_wait_for_the_shortcut(self):
        self.assertEqual(voice.DEFAULTS["dictation_end_ms"], 0)
        self.assertEqual(voice.DEFAULTS["dictation_wait_s"], 0)
        self.assertEqual(ends(silence=50000, frames=60000), "")
        self.assertEqual(ends(speech=0, silence=50000, frames=50000), "")

    def test_shortcut_keeps_the_tail(self):
        self.assertEqual(ends(stop="stop", tail=1), "")
        self.assertEqual(ends(stop="stop", tail=voice.DICT_TAIL_FRAMES), "stop")
        self.assertEqual(ends(stop="cancel", tail=1), "cancel")

    def test_limit(self):
        self.assertEqual(ends(frames=90000), "max")

    def test_pause_and_wait_when_set(self):
        self.assertEqual(ends(silence=125, end=125), "pause")
        self.assertEqual(ends(silence=124, end=125), "")
        self.assertEqual(ends(speech=0, silence=900, end=125), "")
        self.assertEqual(ends(speech=0, frames=500, wait=500), "cancel")


class PasteOrType(unittest.TestCase):
    def test_pastes_unless_the_clipboard_is_another_machines(self):
        cfg = dict(voice.DEFAULTS)
        self.assertTrue(voice.dictation_pastes(cfg, "foot"))
        self.assertTrue(voice.dictation_pastes(cfg, "brave-origin"))
        self.assertFalse(voice.dictation_pastes(cfg, "parsecd"))
        self.assertFalse(voice.dictation_pastes(cfg, "virt-manager"))
        self.assertFalse(voice.dictation_pastes(cfg, ""))
        self.assertTrue(voice.dictation_pastes(cfg | {"dictation_type_classes": ""}, "parsecd"))

    def test_settings(self):
        for change in ({"dictation_paste": False}, {"dictation_output": "type"}, {"dictation_output": "clipboard"}):
            self.assertFalse(voice.dictation_pastes(voice.DEFAULTS | change, "foot"))


if __name__ == "__main__":
    unittest.main()
