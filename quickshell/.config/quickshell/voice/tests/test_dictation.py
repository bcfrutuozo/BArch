"""When a dictation ends."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import typist  # noqa: E402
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


class Modifiers(unittest.TestCase):
    def wait(self, answers, most=0.2):
        real, typist.held = typist.held, lambda: answers.pop(0) if answers else False
        try:
            typist.wait_released(most)
        finally:
            typist.held = real

    def test_waits_until_released(self):
        answers = [True, True, False, True]
        self.wait(answers)
        self.assertEqual(answers, [True])           # asked until the first "no", and no more

    def test_gives_up(self):
        with self.assertRaises(typist.Held):
            self.wait([True] * 1000)

    def test_held_key_never_falls_back_to_wtype(self):
        class Result:
            returncode, stderr = 3, "held"
        calls, real, log = [], voice.run, voice.log
        voice.run, voice.log = lambda cmd, **_: calls.append(cmd) or Result, lambda *_: None
        try:
            self.assertFalse(voice.type_text("text"))
        finally:
            voice.run, voice.log = real, log
        self.assertEqual(len(calls), 1)


class Typist(unittest.TestCase):
    def test_batches_give_the_text_back(self):
        for text in ("Não, ação! Três vezes: aa bb.", "".join(chr(0x4E00 + i) for i in range(600)), ""):
            back = "".join(chars[k - 1] for run, chars in typist.batches(text) for k in run)
            self.assertEqual(back, text)
            self.assertTrue(all(len(chars) <= typist.MAX_KEYS for _, chars in typist.batches(text)))

    def test_control_characters_become_spaces(self):
        self.assertEqual([chars for _, chars in typist.batches("\n\x1b")], [[" "]])

    def test_keymap(self):
        self.assertIn(b"key <K1> { [ U00E7 ] };", typist.keymap(["ç"]))


if __name__ == "__main__":
    unittest.main()
