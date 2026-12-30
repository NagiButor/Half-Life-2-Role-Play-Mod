"""Hammer gets exactly the local artwork that was packed into a district."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import hammer_review


class Review(unittest.TestCase):
    def test_brush_sign_and_model_survive(self):
        files = ["materials/city27/rail/bend_left."+ext for ext in ("vmt","vtf")]
        files += ["models/city27/west_quarry_hopper."+ext for ext in ("mdl","vvd","dx90.vtx","phy")]
        files.append("materials/models/city27/west_tin.vmt")
        with patch("zipfile.ZipFile") as pak:
            pak.read.side_effect=lambda name: name.encode()
            items=dict(hammer_review.artwork(pak, files+["scripts/soundscapes_c27_road.txt"]))
        self.assertEqual(items,{name:name.encode() for name in files})

    def test_unrelated_or_missing_art(self):
        with patch("zipfile.ZipFile") as pak:
            for key in ("scripts/game_sounds_manifest.txt", "materials/city27/../../bad.vmt",
                        "models/city27/bad.cfg", "materials/city27/z.vtf.exe"):
                with self.assertRaises(ValueError):
                    list(hammer_review.artwork(pak, [key]))
            pak.read.assert_not_called()
            pak.read.side_effect=KeyError
            with self.assertRaises(KeyError):
                list(hammer_review.artwork(pak, ["materials/city27/rail/bend_left.vmt"]))

    def test_keep_existing_workspace(self):
        with tempfile.TemporaryDirectory() as tmp:
            mount=Path(tmp)/"review"
            with patch.object(hammer_review, "review_files", return_value={"c27_road.vmf":b"draft"}):
                self.assertEqual(hammer_review.prepare(None, mount),0)
                work=mount/"c27_road.vmf"
                work.write_bytes(b"edited")
                with self.assertRaises(FileExistsError):
                    hammer_review.prepare(None, mount)
                self.assertEqual(work.read_bytes(),b"edited")
