"""Voice commands (Super+B): the three ways a sentence can take, and what waits for the confirmation window.
Nothing here reaches the desktop: run/spawn, the windows, the speaker and Claude are fakes."""
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import voice  # noqa: E402

WINDOWS = [{"address": "0x1", "class": "foot", "title": "shell"}, {"address": "0x2", "class": "spotify", "title": "Song"}]


class Desk(voice.Desktop):
    def __init__(self):
        super().__init__(dict(voice.DEFAULTS))
        self.apps = {"spotify": "spotify.desktop", "gimp": "gimp.desktop"}
        self.projects = {"fragmenta": "/src/Fragmenta", "barch": "/src/BArch"}
        self.focus = "0x1"
        self.is_locked = False

    def refresh(self, force=False):
        pass

    def clients(self):
        return WINDOWS

    def active_window(self):
        return next(w for w in WINDOWS if w["address"] == self.focus)

    def locked(self):
        return self.is_locked


class Command(unittest.TestCase):
    def setUp(self):
        self.ran, self.spawned, self.asked = [], [], []
        v = voice.Voice.__new__(voice.Voice)
        v.cfg = dict(voice.DEFAULTS, confirm_s=0.2)
        v.state, v.statelock, v.cmdlock, v.worklock = {}, threading.Lock(), threading.Lock(), threading.Lock()
        v.dictating, v.language, v.dict_language, v.downloading = False, "pt", "follow", ""
        v.speaker, v.whisper = mock.Mock(available=True), mock.Mock(model="", available=True)
        v.speaker.say.return_value = True
        v.desktop = Desk()
        v.language_info = lambda: {}
        self.reply = {"matched": True, "say": "feito", "intent": "claude"}
        v.ask_claude = lambda q, confirmed=False, lang="pt": self.asked.append((q, confirmed)) or dict(self.reply)
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)

        def run(cmd, timeout=20, **kw):
            self.ran.append(cmd)
            if "focus" in cmd[-1] and "address:" in cmd[-1]:
                v.desktop.focus = cmd[-1].split("address:")[1].split("'")[0]
            return mock.Mock(returncode=0, stdout="ok", stderr="")
        for name, to in {"run": run, "spawn": lambda c, cwd=None: self.spawned.append(c), "STATE_FILE": t / "s.json",
                         "HISTORY": t / "h", "UNMATCHED": t / "u"}.items():
            p = mock.patch.object(voice, name, to)
            p.start()
            self.addCleanup(p.stop)
        self.addCleanup(self.tmp.cleanup)
        v.intents = voice.Intents(v.cfg, v.desktop, v.speaker, v.ask_claude)
        v.intents.watch_launch = lambda: None
        self.v = v

    def closed(self):
        return [c for c in self.ran if "window.close" in c[-1]]

    def test_simple_runs_at_once(self):
        self.v.run_text("Abre o Spotify.")
        self.assertEqual(self.spawned, [["uwsm", "app", "--", "spotify-launcher.desktop"]])
        self.assertEqual(self.asked, [])

    def test_unknown_goes_to_claude_as_said(self):
        self.v.run_text("Qual janela está usando mais memória?")
        self.assertEqual(self.asked, [("Qual janela está usando mais memória?", False)])

    def test_two_things_are_not_an_app(self):
        for s in ("Abre o Spotify e aumenta o volume.", "Roda os testes do Fragmenta e me mostra o que falhou.",
                  "Abre o Claude no Fragmenta e arruma o login"):
            self.asked.clear()
            self.v.run_text(s)
            self.assertEqual((len(self.asked), self.spawned), (1, []), s)

    def test_agent_by_name(self):
        for s, folder in {"Agente, arruma o widget do clima": "/src/x", "A gente, corrige o login no Fragmenta.": "/src/Fragmenta",
                          "Pede pro agente revisar": None, "Pede pro agente para revisar o README do BArch": "/src/BArch"}.items():
            self.spawned.clear()
            self.v.cfg["agent_dir"] = "/src/x"
            self.v.run_text(s)
            if folder is None:
                self.assertEqual(self.spawned, [], s)
            else:
                self.assertEqual(self.spawned[0][5], folder, s)
                self.assertEqual(self.spawned[0][-2], "claude")
        self.assertIsNone(voice.agent_task("A gente precisa sair mais cedo hoje"))

    def test_claude_hands_work_to_an_agent(self):
        self.v.run_text("x")                 # through open_agent, as ask_claude does
        self.v.open_agent("melhora o gráfico", "Fragmenta")
        self.assertEqual(self.spawned[0][5], "/src/Fragmenta")
        self.assertTrue(self.spawned[0][-1].startswith("melhora o gráfico\n\n"))

    def test_deleting_agent_waits(self):
        self.v.run_text("Agente, apaga os branches antigos do Fragmenta")
        self.assertEqual(self.spawned, [])
        self.assertIn("Fragmenta", self.v.state["confirm"]["text"])
        self.assertTrue(self.v.answer(True, self.v.state["confirm"]["id"])["confirmed"])
        self.assertEqual(self.spawned[0][5], "/src/Fragmenta")
        self.assertIsNone(self.v.state["confirm"])

    def test_close_asks_and_closes_the_window_it_named(self):
        self.v.run_text("Fecha a janela")
        self.assertEqual(self.closed(), [])
        self.v.desktop.focus = "0x2"         # he clicked elsewhere meanwhile
        self.v.answer(True)
        self.assertEqual((len(self.closed()), self.v.desktop.focus), (1, "0x1"))

    def test_no_and_late_do_nothing(self):
        self.v.run_text("Fecha o Spotify")
        self.assertFalse(self.v.answer(False)["confirmed"])
        self.v.run_text("Desliga o computador")
        voice.time.sleep(0.25)
        self.assertFalse(self.v.answer(True)["ok"])
        self.v.run_text("Desliga o computador")
        self.assertFalse(self.v.answer(True, 1)["ok"])       # another question's id
        self.assertEqual((self.closed(), [c for c in self.ran if "poweroff" in c]), ([], []))

    def test_yes_can_be_said(self):
        self.v.run_text("Desliga o computador")
        self.v.run_text("Sim.")
        self.assertIn(["systemctl", "poweroff"], self.ran)

    def test_stray_yes_and_locked(self):
        self.v.run_text("Sim")
        self.v.desktop.is_locked = True
        self.v.run_text("Agente, arruma o clima")
        self.assertEqual((self.asked, self.spawned, self.ran), ([], [], []))

    def test_dictation_keeps_its_microphone(self):
        self.v.state["state"], self.v.dictating = "dictating", True
        with mock.patch.object(voice.subprocess, "Popen"):
            self.v.run_text("Que tal um café?")
        self.assertEqual(self.v.state["state"], "dictating")
        self.v.speaker.say.assert_not_called()
        self.v.speaker.chime.assert_not_called()

    def test_yes_no(self):
        self.assertIs(voice.yes_no("sim"), True)
        self.assertIs(voice.yes_no("não"), False)
        self.assertIsNone(voice.yes_no("abre o terminal"))


if __name__ == "__main__":
    unittest.main()
