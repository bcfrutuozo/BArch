"""The prompt (bash/.config/bash/prompt.bash) and ssh-tint's reading of the theme."""
import importlib.machinery
import importlib.util
import os
import pathlib
import subprocess
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parents[2]
PROMPT = REPO / "bash/.config/bash/prompt.bash"
GREEN, ORANGE, RED, YELLOW = "\x1b[1;32m", "\x1b[1;38;5;208m", "\x1b[1;31m", "\x1b[0;33m"


def prompt(before="", after="", root=False, cwd="/", **env):
    """The prompt as bash would print it after running `after`."""
    script = f"{before}\n. '{PROMPT}'\n{after}\n__p_prompt\nprintf '%s' \"${{PS1@P}}\""
    base = {k: v for k, v in os.environ.items() if k not in ("SSH_CONNECTION", "BARCH_LOCAL", "PROMPT_COMMAND")}
    argv = (["unshare", "-r"] if root else []) + ["bash", "--norc", "--noprofile", "-i", "-c", script]
    out = subprocess.run(argv, cwd=cwd, env={**base, **env}, capture_output=True, text=True, start_new_session=True).stdout
    return out.replace("\x01", "").replace("\x02", "")


@unittest.skipIf(os.name == "nt", "the desktop's bash")
class Colors(unittest.TestCase):
    def test_a_pipe_gets_the_plain_command(self):
        with tempfile.TemporaryDirectory() as tmp:
            pathlib.Path(tmp, "a.py").write_text("print(1)\n")
            for cmd in ("ls -la", "cat a.py", "df -h /", "du -s ."):
                script = f". '{REPO}/bash/.config/bash/colors.bash'\n{cmd}"
                run = lambda *a: subprocess.run(["bash", "--norc", "--noprofile", *a], cwd=tmp, capture_output=True, text=True, start_new_session=True).stdout
                self.assertEqual(run("-i", "-c", script), run("-c", cmd))


@unittest.skipIf(os.name == "nt", "the desktop's bash")
class Prompt(unittest.TestCase):
    def test_where(self):
        self.assertIn(GREEN, prompt("BARCH_LOCAL=1"))
        self.assertIn(ORANGE, prompt())                                       # a machine that says nothing is another one
        self.assertIn(ORANGE, prompt("BARCH_LOCAL=1", SSH_CONNECTION="x"))    # this one, seen from another

    def test_root_is_the_only_red(self):
        if subprocess.run(["unshare", "-r", "true"], capture_output=True).returncode:
            self.skipTest("no user namespaces")
        p = prompt("BARCH_LOCAL=1", root=True)
        self.assertIn(RED + "root", p)
        self.assertIn(RED + "#", p)
        self.assertNotIn("\x1b[1;31m", prompt("BARCH_LOCAL=1", "__p_started=$EPOCHSECONDS; (exit 3)"))

    def test_failure_and_time(self):
        self.assertIn(YELLOW + " ✘ 3", prompt(after="__p_started=$EPOCHSECONDS; (exit 3)"))
        self.assertNotIn("✘", prompt(after="(exit 3)"))                       # Enter alone: nothing ran
        self.assertNotIn("✘", prompt(after="__p_started=$EPOCHSECONDS; (exit 130)"))
        self.assertIn(" 1m5s", prompt(after="__p_started=$((EPOCHSECONDS - 65)); true"))

    def test_a_branch_name_is_only_text(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(["git", "init", "-q", "-b", "a$(touch${IFS}hit)`touch${IFS}hit`", d], check=True)
            pathlib.Path(d, "new").touch()
            p = prompt(cwd=d)
            self.assertIn("a$(touch${IFS}hit)`touch${IFS}hit` ●1", p)
            self.assertFalse(pathlib.Path(d, "hit").exists())


class Tint(unittest.TestCase):
    def test_colors(self):
        loader = importlib.machinery.SourceFileLoader("ssh_tint", str(REPO / "bin/.local/bin/ssh-tint"))
        mod = importlib.util.module_from_spec(importlib.util.spec_from_loader("ssh_tint", loader))
        loader.exec_module(mod)
        text = "[main]\ninitial-color-theme=light\n# remote-dark=312518\n# remote-light=f2e5d8\n"
        self.assertEqual(mod.colors(text), ("light", {"dark": "312518", "light": "f2e5d8"}))
        self.assertEqual(mod.colors(""), ("dark", {}))
        self.assertEqual(mod.command(["nas"], "x")[:3], ["ssh", "-t", "nas"])
        for plain in (["nas", "ls"], ["-v", "nas"], ["router"], []):
            self.assertEqual(mod.command(plain, "x"), ["ssh", *plain])


if __name__ == "__main__":
    unittest.main()
