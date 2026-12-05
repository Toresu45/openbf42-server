from pathlib import Path
import shutil
import struct
import tempfile
import unittest

from test_host import run, write_rfa


class PrepareNeo(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.install = self.root / "dedicated"
        self.base = self.install / "Mods/BF1942"
        settings = self.base / "Settings"
        settings.mkdir(parents=True)
        self.settings = settings / "ServerSettings.con"
        self.settings.write_text('game.serverName "Original"\ngame.serverContentCheck 2\n')
        (self.base / "init.con").write_text('game.addModPath Mods/BF1942/\n')
        (self.install / "bf1942_lnxded.static").write_text("fixture only")
        self.data = self.root / "Game Data"
        libs = self.data / "Mods"
        for name in ("DC_Neo", "DC_Final", "DesertCombat"):
            directory = libs / name
            directory.mkdir(parents=True)
            (directory / "init.con").write_text(f"game.addModPath Mods/{name}/\n")
        neo = libs / "DC_Neo"
        (neo / "init.con").write_text("game.addModPath Mods/DC_Neo/\nrun Mods/DC_Final/init.con\n")
        final = libs / "DC_Final"
        (final / "init.con").write_text("game.addModPath Mods/DC_Final/\ngame.addModPath Mods/BF1942/\n")
        ext = neo / "openbf42"
        ext.mkdir()
        (ext / "manifest").write_text("openbf42-api 1\nmodule rules.js\n")
        (ext / "rules.js").write_text('({equipmentTemplates(){return [{op:"setMountedLaunch",name:"GameWeapon",velocity:61}]}})')
        self.source_name = "objects/vehicles/land/mortar/weapons.con"
        write_rfa(final / "Archives/Objects.rfa", {self.source_name:
            "ObjectTemplate.create FireArms GameWeapon\nObjectTemplate.velocity 60\nObjectTemplate.create Projectile Round\n"})
        write_rfa(self.base / "Archives/bf1942/game.rfa", {"bf1942/game/init.con": "rem test\n"})
        prefix = "bf1942/levels/example/"
        write_rfa(final / "Archives/Bf1942/Levels/Example.rfa", {
            prefix + "init.con": "rem test\n",
            prefix + "conquest.con": "game.setNumberOfTickets 1 50\ngame.setNumberOfTickets 2 50\n"
                                     "game.setTicketLostPerMin 1 1\ngame.setTicketLostPerMin 2 1\n",
        })
        self.dest = self.root / "instance"

    def prepare(self, *extra):
        return run("prepare-neo", self.install, self.data, self.dest, "--map", "Example", *extra, check=False)

    def test_instance_and_client_equipment(self):
        result = self.prepare("--bind", "127.0.0.1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((self.dest / "bf1942_lnxded").samefile(self.dest / "bf1942_lnxded.static"))
        overlay = self.dest / "mods/dc_neo/archives/objects.rfa"
        contents = overlay.read_bytes()
        table = struct.unpack_from("<I", contents)[0]
        self.assertEqual(struct.unpack_from("<I", contents, 152)[0] - sum(contents[8:152]), 0x48128321)
        self.assertEqual(len(contents) - table, 8 + len(self.source_name) + 24 + 4)
        self.assertIn(b"ObjectTemplate.velocity 61\r\nObjectTemplate.create Projectile", contents[156:table])
        self.assertIn(self.source_name.encode(), contents[table:])
        self.assertTrue((self.dest / "start-neo").stat().st_mode & 0o100)
        self.assertIn("client_equipment_sha256=", result.stdout)
        self.assertEqual((self.dest / "mods/dc_neo/mods/dc_final/init.con").read_bytes(),
                         (self.dest / "mods/dc_final/init.con").read_bytes())
        settings = self.dest / "mods/bf1942/settings"
        written = (settings / "serversettings.con").read_text()
        self.assertIn("game.serverInternet 0", written)
        self.assertIn("game.serverContentCheck 2", written)
        self.assertIn("game.serverIP 127.0.0.1", written)
        self.assertEqual((settings / "maplist.con").read_text().splitlines(),
                         ["game.addLevel Example GPM_CQ DC_Neo", "game.setCurrentLevel Example GPM_CQ DC_Neo"])
        self.assertIn('"Original"', self.settings.read_text())
        self.assertNotEqual(self.prepare().returncode, 0)
        self.assertEqual(overlay.read_bytes(), contents)

    def test_approval_and_missing_map_fail_before_publication(self):
        self.assertNotEqual(self.prepare("--require-digest", "0"*64).returncode, 0)
        self.assertFalse(self.dest.exists())
        self.assertNotEqual(self.prepare("--map", "NotInstalled").returncode, 0)
        self.assertFalse(self.dest.exists())

    def test_dedicated_parent_mods_supply_server_archives(self):
        parents = self.root / "server-mods"
        for name in ("DC_Final", "DesertCombat"):
            shutil.copytree(self.data / "Mods" / name, parents / name)
        source = parents / "DesertCombat/init.con"
        source.write_bytes(source.read_bytes() + b"rem server distribution\r\n")
        result = self.prepare("--dedicated-mods", parents)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual((self.dest / "mods/desertcombat/init.con").read_bytes(), source.read_bytes())

    def test_private_huey_archive_has_a_classic_directory_and_keeps_source_bytes(self):
        name = "DC_Neo_DesertShield_Huey"
        prefix = f"bf1942/levels/{name}/"
        source = self.data / "Mods/DC_Neo/Archives/Bf1942/Levels" / (name + ".rfa")
        entries = {prefix + "init.con": "rem private map\n",
                   prefix + "conquest.con": "game.setNumberOfTickets 1 50\ngame.setNumberOfTickets 2 50\n"
                                            "game.setTicketLostPerMin 1 1\ngame.setTicketLostPerMin 2 1\n"}
        write_rfa(source, entries)
        self.assertNotEqual(self.prepare("--map", name).returncode, 0)
        self.assertFalse(self.dest.exists())
        entries[prefix + "openbf42/huey-map-import"] = "OpenBF42 private Desert Shield Huey map\n"
        write_rfa(source, entries)
        original = source.read_bytes()
        result = self.prepare("--map", name)
        self.assertEqual(result.returncode, 0, result.stderr)
        written = (self.dest / "mods/dc_neo/archives/bf1942/levels" / (name.lower() + ".rfa")).read_bytes()
        self.assertEqual(written[156:], original[156:] + bytes(4))
        self.assertEqual(struct.unpack_from("<I", written, 152)[0] - sum(written[8:152]), 0x48128321)
        self.assertEqual(source.read_bytes(), original)

    def test_trusted_approval_file_requires_every_map_and_only_installs_data(self):
        reference = self.root / "contentCrc32.con"
        for record in ("game.addContentCrc32 DC_Final Example GPM_CQ 3",
                       "game.addContentCrc32 DC_Neo Example GPM_CQ 4294967296",
                       "game.serverContentCheck 0"):
            reference.write_text(record)
            self.assertNotEqual(self.prepare("--approved-content", reference).returncode, 0)
            self.assertFalse(self.dest.exists())
        reference.write_text("rem Operator export\n"
                             "game.addContentCrc32 DC_Neo Example GPM_CQ 42\n"
                             "game.addContentCrc32 DC_Final Other GPM_CQ 123\n")
        self.settings.write_text("game.serverContentCheck 1\n")
        result = self.prepare("--approved-content", reference)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual((self.dest / "mods/dc_neo/contentcrc32.con").read_bytes(),
                         b"game.addContentCrc32 DC_Neo Example GPM_CQ 42\r\n")
        self.assertIn("game.serverContentCheck 2",
                      (self.dest / "mods/bf1942/settings/serversettings.con").read_text())
