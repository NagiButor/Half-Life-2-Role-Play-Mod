"""Regression tests for streamed speech imported into Source dialogs."""
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

from dlgedit import audio


def wav(stream=False, vdat=False):
    samples = struct.pack("<6h", -52, 183, 105, -176, 54, 1)
    fmt = struct.pack("<4sIHHIIHH", b"fmt ", 16, 1, 1, 44100, 88200, 2, 16)
    other = struct.pack("<4sI", b"fshw", 94) + bytes(range(94))
    size = 0xffffff00 if stream else len(samples)
    body = b"WAVE" + fmt + other + struct.pack("<4sI", b"data", size) + samples
    if vdat:
        body += struct.pack("<4sI", b"VDAT", 4) + b"test"
    return struct.pack("<4sI", b"RIFF", 0xffffff8a if stream else len(body)) + body


class SpeechImport(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.src = Path(work.name) / "line.wav"
        self.dst = self.src.with_name("final.wav")

    @patch.object(audio, "np", None)
    def test_stream(self):
        raw = wav(stream=True)
        self.src.write_bytes(raw)
        info = audio.wav_info(self.src)
        self.assertTrue(info.ok)
        self.assertTrue(info.streaming)
        self.assertFalse(info.source_ready())
        self.assertEqual(info.data_offset, 146)
        self.assertEqual(info.frames, 6)
        self.assertTrue(audio.convert_for_source(self.src, self.dst)[0])
        self.assertEqual(self.src.read_bytes(), raw)
        self.assertEqual(self.dst.read_bytes(), wav())
        self.assertEqual(audio.audio_hash(self.dst), audio.audio_hash(self.src))
        self.assertTrue(audio.wav_info(self.dst).source_ready())

    def test_export_in_place(self):
        self.src.write_bytes(wav(stream=True))
        self.assertTrue(audio.convert_for_source(self.src, self.src)[0])
        self.assertEqual(self.src.read_bytes(), wav())
        self.assertEqual(list(self.src.parent.iterdir()), [self.src])

    def test_ready_vdat_survives(self):
        self.src.write_bytes(wav(vdat=True))
        self.assertTrue(audio.wav_info(self.src).has_phonemes)
        self.assertTrue(audio.convert_for_source(self.src, self.dst)[0])
        self.assertEqual(self.dst.read_bytes(), self.src.read_bytes())

    def test_bad_lengths_never_replace_target(self):
        self.dst.write_bytes(b"good")
        for raw in (wav()[:-2], wav()[:21], wav()[:16] + struct.pack("<I", 4) + wav()[20:],
                    wav(stream=True)[:-1], wav(stream=True)[:8] + wav()[8:],
                    wav()[:8] + wav(stream=True)[8:], wav()[:32] + b"\0\0" + wav()[34:]):
            with self.subTest(length=len(raw)):
                self.src.write_bytes(raw)
                self.assertFalse(audio.wav_info(self.src).ok)
                self.assertFalse(audio.convert_for_source(self.src, self.dst)[0])
                self.assertEqual(self.dst.read_bytes(), b"good")

    def test_failed_inplace_write_keeps_stream(self):
        raw = wav(stream=True)
        self.src.write_bytes(raw)
        with patch.object(audio.os, "replace", side_effect=PermissionError("file locked")):
            self.assertFalse(audio.convert_for_source(self.src, self.src)[0])
        self.assertEqual(self.src.read_bytes(), raw)
        self.assertEqual(list(self.src.parent.iterdir()), [self.src])


if __name__ == "__main__":
    unittest.main()
