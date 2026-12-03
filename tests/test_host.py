import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / "bin" / "openbf42-server"


def run(*args, check=True):
    return subprocess.run([SERVER, *args], capture_output=True, text=True, check=check, timeout=10)


def write_rfa(path, entries):
    # Minimal uncompressed archive made entirely from this test's map scripts.
    data = bytearray(156)
    records = bytearray(struct.pack("<I", len(entries)))
    for name, body in entries.items():
        key = name.encode()
        content = body.encode()
        records.extend(struct.pack("<I", len(key)) + key)
        records.extend(struct.pack("<6I", len(content), len(content), len(data), 0, 0, 0))
        data.extend(content)
    struct.pack_into("<I", data, 0, len(data))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data + records)


class Host(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.mod = self.root / "Mods" / "Example"
        self.ext = self.mod / "openbf42"
        self.ext.mkdir(parents=True)
        (self.mod / "init.con").write_text("game.addModPath Mods/Example/\n")
        self.rules = '({vehicleStep(e){return [{op:"accelerateAt",x:e.vx+1,y:0,z:0,px:0,py:0,pz:0}]}})'
        (self.ext / "rules.js").write_text(self.rules)
        (self.ext / "manifest").write_text("openbf42-api 1\nmodule rules.js\n")

    def test_base_exec_uses_install_directory_and_passes_arguments(self):
        backend = self.root / "bf1942_lnxded.static"
        backend.write_text('#!/bin/sh\npwd\nprintf "%s\\n" "$@"\nexit 19\n')
        backend.chmod(0o755)
        result = run("base", self.root, "+config", "settings with spaces.con", check=False)
        self.assertEqual(result.returncode, 19)
        cwd, *args = result.stdout.splitlines()
        self.assertEqual(Path(cwd).resolve(), self.root.resolve())
        self.assertEqual(args, ["+config", "settings with spaces.con"])

    def test_script_dispatch(self):
        result = run("mod", self.mod, "vehicleStep", "--number", "vx", "4.5")
        self.assertIn('command="accelerateAt"', result.stdout)
        self.assertIn("x=5.5", result.stdout)

    def test_digest_covers_loaded_bytes_and_order_but_excludes_art(self):
        (self.ext / "ui.js").write_text("({hudDraw(){return []}})")
        digests = []
        for names in [("rules.js", "ui.js"), ("ui.js", "rules.js")]:
            manifest = "openbf42-api 1\n" + "".join(f"module {name}\n" for name in names)
            (self.ext / "manifest").write_text(manifest + "optional-image hud missing.dds\n")
            digest = hashlib.sha256(b"openbf42-api 1\n")
            for name in names:
                for field in (name.encode(), (self.ext / name).read_bytes()):
                    digest.update(struct.pack(">I", len(field)) + field)
            self.assertIn("script_sha256=" + digest.hexdigest(), run("mod", self.mod).stdout)
            digests.append(digest.digest())
        self.assertNotEqual(*digests)

    def test_base_round_skips_installed_manifest(self):
        write_rfa(self.mod / "Archives/bf1942/game.rfa", {"bf1942/game/init.con": "rem test\n"})
        prefix = "bf1942/levels/testmap/"
        write_rfa(self.mod / "Archives/bf1942/levels/TestMap.rfa", {
            prefix + "init.con": "rem test\n",
            prefix + "conquest.con": "game.setNumberOfTickets 1 43\ngame.setNumberOfTickets 2 67\n"
                                   "game.setTicketLostPerMin 1 1\ngame.setTicketLostPerMin 2 2\n",
        })
        args = ("round", self.root, "example", "TestMap")
        self.assertIn("mod_api=1", run(*args, "--extensions").stdout)
        (self.ext / "manifest").write_text("openbf42-api 99\n")
        base = run(*args)
        self.assertIn("axis_tickets=43\nallied_tickets=67\nmod_api=off", base.stdout)
        self.assertNotEqual(run(*args, "--extensions", check=False).returncode, 0)
