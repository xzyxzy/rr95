"""Verify that the retained fork assembly still matches its upstream instructions."""

from pathlib import Path
import re
import subprocess
import unittest

from scripts.game_functions import definitions

ROOT = Path(__file__).resolve().parent.parent
BRANCHES = {"jmp", "je", "jne", "jle", "jl", "jge", "jg", "jae"}


def git(*arguments):
    return subprocess.run(["git", "-C", str(ROOT), *arguments], capture_output=True, check=True).stdout


def imported_bodies(name):
    """The bodies of a function as src/game was first imported; None without git history."""
    try:
        commits = git("log", "--diff-filter=A", "--format=%H", "--", "src/game").split()
        if not commits:
            return None
        commit = commits[-1].decode()
        paths = [line.decode().split(":", 1)[1] for line in git("grep", "-l", name, commit, "--", "src/game").split()]
        texts = [git("show", f"{commit}:{path}").decode("latin-1") for path in paths
                 if path.upper().endswith((".C", ".CPP"))]
    except (OSError, subprocess.CalledProcessError):
        return None
    return [text[found["body"]:found["end"]] for text in texts for found in definitions(text, {name})]


def instructions(text, constants):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    labels = {}
    rows = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(("#", ".intel", ".text", ".p2align", ".globl", ".def")):
            continue
        if line.endswith(":"):
            labels[line[:-1]] = len(rows)
        else:
            rows.append(line)
    normalized = []
    for row in rows:
        mnemonic, _, operands = row.partition(" ")
        if mnemonic in BRANCHES:
            operands = str(labels[operands])
        elif mnemonic == "call":
            operands = operands.strip('"')
            if operands.startswith("@"):
                operands = operands[1:].rsplit("@", 1)[0]
        else:
            for name, value in constants.items():
                operands = re.sub(r"\b" + name + r"\b", str(value), operands)
            def number(match):
                value = match.group().lower()
                return str(int(value[:-1], 16) if value.endswith("h") else
                           int(value, 16) if value.startswith("0x") else int(value))
            operands = re.sub(r"\b0x[0-9a-fA-F]+\b|\b[0-9][0-9a-fA-F]*h\b|\b[0-9]+\b", number, operands)
        operands = re.sub(r"\s+", "", operands).lower()
        operands = re.sub(r"\+0(?=\])", "", operands)
        normalized.append((mnemonic.lower(), operands))
    return normalized


class ForkAssemblyTests(unittest.TestCase):
    def test_instruction_and_branch_identity_across_owner_joins(self):
        bodies = imported_bodies("ReconcileForkProfiles")
        if bodies is None:
            self.skipTest("needs the git history: the upstream assembly is in the commit that imported src/game")
        self.assertEqual(len(bodies), 1, "the function must have exactly one upstream owner")
        original = re.search(r"__asm\s*\{(.*?)\}\s*\}", bodies[0], re.S)
        self.assertIsNotNone(original, "upstream changed the body; review the retained override")
        constants = {"TILE_SHAPE_RHIL": 4, "FORK_EVENT_BEFORE_MERGE": 4, "FORK_EVENT_MERGE_SPAN": 6}
        header = (ROOT / "src/compat/fork_profiles_constants.h").read_text()
        constants.update({name: int(value, 0) for name, value in
                          re.findall(r"(?m)^#define\s+(RR_\w+)\s+(0x[0-9a-f]+|\d+)$", header)})
        retained = (ROOT / "src/compat/fork_profiles_i686.S").read_text()
        expected = instructions(original[1], constants)
        actual = instructions(retained, constants)
        self.assertEqual(len(expected), len(actual), "instruction count changed")
        for index, (left, right) in enumerate(zip(expected, actual)):
            self.assertEqual(left, right, f"instruction {index} changed")


if __name__ == "__main__":
    unittest.main()
