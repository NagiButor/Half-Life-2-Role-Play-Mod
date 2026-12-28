"""Build the English City 27 Creation Kit project and its staging game tree.

Use the approved English takes, never a live TTS request during the build.
Only the local mix uses the two radio squelches from the installed game.
"""
from __future__ import annotations

import argparse
import io
import json
from pathlib import Path
import wave

import numpy as np

from story import (HERE, IVO, MIRA, WARD, ZORA, LEV, BELA,
                   OSKAR, HANA, MALIN, CONSTABLE, EMIL, KAREL, TIBOR, ROSA, make_project)
from dlgedit import audio, exporter, model, validate
from dlgedit.world.vpk import VPK

RATE = 44100
TAKES = HERE.parents[1] / "art" / "relocation" / "voices" / "en"
CAST = {MIRA: "mira", IVO: "ivo", WARD: "ward", ZORA: "zora", LEV: "lev", BELA: "bela",
        OSKAR: "oskar", HANA: "hana", MALIN: "malin", CONSTABLE: "detail", EMIL: "emil",
        KAREL: "karel", TIBOR: "tibor", ROSA: "rosa"}
PA = {"arrival": "pa", "work": "pa", "hold": "dispatch"}
LANG = "english"


def samples(data):
    with wave.open(io.BytesIO(data)) as f:
        rate, channels, width = f.getframerate(), f.getnchannels(), f.getsampwidth()
        if width not in (1, 2):
            raise ValueError("Expected 8 or 16 bit PCM")
        raw = f.readframes(f.getnframes())
    x = ((np.frombuffer(raw, dtype=np.uint8).astype(float) - 128.) / 128.
         if width == 1 else np.frombuffer(raw, dtype="<i2").astype(float) / 32768.)
    x = x.reshape((-1, channels)).mean(axis=1)
    if rate != RATE:
        x = np.interp(np.arange(round(len(x)*RATE/rate))*(rate/RATE), np.arange(len(x)), x)
    if not len(x) or not np.all(np.isfinite(x)):
        raise ValueError("Empty sound")
    return x


def squelches(hl2):
    archive = VPK(str(hl2 / "hl2_sound_misc_dir.vpk"))
    try:
        clips = {}
        for role, folder in (("ward", "metropolice"), ("dispatch", "combine_soldier")):
            def click(channel):
                path = "sound/npc/" + folder + "/vo/" + channel + "1.wav"
                data = archive.read(path)
                if not data:
                    raise FileNotFoundError(path)
                x = samples(data)
                return x * (.34 / max(.001, np.abs(x).max()))
            clips[role] = (click("on"), click("off"))
        return clips
    finally:
        archive.close()


def match_level(x, goal, peak=.9):
    # Reference voiced 30 ms windows, not the pauses at each end.
    power = np.add.reduceat(x*x, np.arange(0, len(x), 1323)) / 1323
    reference = np.sqrt(np.quantile(power, .86))
    return x * min(goal / max(.0001, reference), peak / max(.0001, np.abs(x).max()))


def speaker(x, radio):
    # Band-limited loudspeaker with a mid-range horn resonance. Padding keeps
    # the response to the final word from wrapping to the beginning of the line.
    low, high, mid = (340., 3520., 1900.) if radio else (210., 4700., 1550.)
    pad = 4096
    n = len(x) + pad * 2
    freq = np.fft.rfftfreq(n, 1/RATE)
    gain = (1 - np.exp(-(freq/low)**4)) / np.sqrt(1 + (freq/high)**12)
    gain *= 1 + .75 * np.exp(-.5 * ((freq-mid)/560.)**2)
    y = np.fft.irfft(np.fft.rfft(np.pad(x, (pad, pad))) * gain, n=n)[pad:pad+len(x)]
    y = np.tanh(match_level(y, .25 if radio else .19, peak=1.6))
    if not radio:
        # Reflections from the train shed and the short wall opposite the horn.
        taps = ((.022, .30), (.051, .20), (.092, .13), (.149, .08), (.202, .044))
        wet = np.pad(y, (0, round(RATE * taps[-1][0])))
        for delay, gain in taps:
            i = round(delay * RATE)
            wet[i:i+len(y)] += gain*y
        y = wet
    return match_level(y, .19 if radio else .16)


def mix(x, role, switches):
    x = x - np.mean(x)
    if role in switches:
        start, end = switches[role]
        silence = np.zeros(round(.028*RATE))
        return np.concatenate([start, silence, speaker(x, True), silence, end])
    if role == "pa":
        return speaker(x, False)
    return match_level(x, .165)


def take_id(role, key):
    return role + "_" + ("999" if key == "returning" else key.zfill(3))


def generate(p, game, hl2, bank=TAKES):
    manifest = json.loads((bank / "lines.json").read_text(encoding="utf-8"))
    clicks = squelches(hl2)
    clicks["detail"] = clicks["ward"]

    def write(tag, role, rel, words=None):
        path = bank / (tag + ".wav")
        record = manifest[tag]
        if (words is not None and record["text"] != words) or audio.audio_hash(path) != record["pcm"]:
            raise ValueError(f"Stale take or subtitle for {tag}")
        dest = game / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        audio.write_wav16_mono(dest, mix(samples(path.read_bytes()), role, clicks), RATE)
        if not audio.wav_info(dest).source_ready():
            raise ValueError(f"Invalid mix for {tag}")

    for n in p.npcs:
        role = CAST[n.targetname]
        for key, text, voices, _ in model.iter_voiced_texts(n):
            if text.get(LANG):
                voice = model.Voice()
                voice.wav = model.canonical_wav(n.targetname, LANG, key)
                write(take_id(role, key), role, voice.wav, text[LANG])
                voices[LANG] = voice
    for tag, role in PA.items():
        write(tag, role, f"sound/city27/west/{tag}.wav")


# Deliberate accents in seconds, checked against the model's own gesture
# library. Unlisted lines rely on lip, eye and head movement alone.
BEATS = {
    "zora_000": ("hg_nod_right", 1.80, 2.65),
    "zora_010": ("hg_headshake", 4.70, 5.78),
    "zora_012": ("hg_nod_right", 2.45, 3.41),
    "zora_013": ("hg_headshake", 2.07, 3.53),
    "zora_031": ("hg_nod_right", 2.21, 3.07),
    "mira_000": ("g_right_openhand", .14, 2.47),  # "can I see the number"
    "mira_010": ("hg_headshake", 1.72, 2.78),
    "mira_011": ("hg_nod_right", .21, 1.11),
    "mira_012": ("g_display_left", 1.58, 3.29),   # "here, write this down"
    "mira_013": ("g_left_openhand", .12, 2.23),
    "mira_015": ("g_left_openhand", .24, 2.04),
    "mira_016": ("hg_headshake", 1.84, 2.92),
    "mira_020": ("hg_nod_right", .66, 1.61),
    "mira_021": ("g_display_left", .47, 2.20),
    "mira_022": ("hg_headshake", .05, 1.22),
    "mira_024": ("hg_nod_right", 2.59, 3.44),
    # Lev works behind a narrow hatch. Keep his elbows off the counter.
    "lev_000": ("hg_headshake", .99, 2.09),
    "lev_010": ("hg_nod_right", 2.22, 3.07),
    "lev_011": ("hg_nod_left", 3.63, 4.54),
    "lev_015": ("hg_headshake", .09, 1.18),
    "lev_021": ("hg_nod_left", 2.05, 2.88),
    "lev_023": ("hg_headshake", 2.63, 3.67),
    "lev_025": ("hg_headshake", .00, 1.18),
    "lev_026": ("hg_nod_left", .88, 1.69),
    "lev_032": ("hg_headshake", .00, 1.18),
    "lev_034": ("hg_nod_right", .10, .95),
    "oskar_023": ("hg_headshake", 2.10, 3.28),
    "bela_000": ("hg_nod_right", 1.38, 2.25),
    "bela_011": ("G_righthandmotion", .13, 1.52),
    "bela_021": ("hg_nod_left", 1.83, 2.69),
    "bela_022": ("G_shrug", 1.88, 3.29),
    "bela_023": ("G_righthandmotion", 2.74, 4.10),
    "bela_024": ("hg_headshake", 4.14, 5.39),
    "bela_025": ("G_righthandmotion", 1.16, 2.66),
    "bela_028": ("G_shrug", 1.32, 2.32),
    "bela_029": ("hg_headshake", 1.22, 2.48),
    "bela_030": ("hg_headshake", .21, .94),
    "bela_031": ("G_righthandmotion", 1.59, 2.64),
    "karel_014": ("hg_nod_left", .18, .96),
    "karel_015": ("G_shrug", 1.44, 2.51),
    "karel_016": ("G_righthandmotion", .52, 1.66),
    "karel_017": ("hg_headshake", 1.36, 2.22),
    "karel_018": ("hg_nod_right", 1.98, 2.74),
    "ivo_023": ("G_noway_small", .40, 1.65),
    "ivo_024": ("hg_nod_right", 1.74, 2.41),
    "ivo_010": ("G_look_small", 2.96, 4.64),
    "ivo_011": ("G_righthandmotion", .16, 1.46),
    "ivo_012": ("hg_nod_left", .05, .86),
    "ivo_013": ("hg_nod_right", .12, .93),
    "ivo_020": ("G_shrug", .78, 2.12),
    "ivo_021": ("hg_headshake", 2.3, 3.39),
    "ivo_022": ("hg_nod_left", 1.29, 2.06),
}


def direct_scene(path, tag, duration):
    # The editor supplies English VDAT, flex curves and a placeholder gesture.
    # Retain its speaker/turn/look channels. Never request human flexes on
    # the masked police model or a random unverified arm sequence.
    text = path.read_text(encoding="utf-8")
    start = text.index('\n  channel "facial"')
    close = text.index("\n}\n", start)
    keep = '' if tag.startswith(("ward_", "detail_")) else text[start:close].split('\n  channel "Gesture"')[0]
    if tag in BEATS:
        seq, a, b = BEATS[tag]
        if not 0 <= a < b <= duration:
            raise ValueError(f"Bad gesture time for {tag}")
        keep += f"""
  channel "Gesture"
  {{
    event gesture "{seq}"
    {{
      time {a:.6f} {b:.6f}
      param "{seq}"
      sequenceduration {b-a:.6f}
    }}
  }}"""
    path.write_text(text[:start] + keep + text[close:], encoding="utf-8", newline="\n")


def export(output, hl2, create=True, voice=True):
    output = output.resolve()
    game = output / "hl2rpm"
    # Never write the editor's shared event/item tables over an installed mod.
    if (game / "gameinfo.txt").exists() or (game / "bin").is_dir():
        raise ValueError("Use a staging directory separate from the playable mod")
    game.mkdir(parents=True, exist_ok=True)
    p = make_project(game, create=create)
    p.path = str(output / "West.hl2dlg")
    if voice:
        generate(p, game, hl2)
    for issue in validate.validate(p, check_files=True):
        if issue.severity != "info":
            print(issue.severity, issue.npc, issue.where, issue.message)
        if issue.severity == "error":
            raise ValueError(issue.message)
    report = exporter.Exporter(p).run()
    print(report.summary())
    if report.errors:
        raise ValueError("\n".join(report.errors))
    if voice:
        for n in p.npcs:
            for key, text, voices, _ in model.iter_voiced_texts(n):
                if not text.get(LANG):
                    continue
                v = voices[LANG]
                info = audio.wav_info(game / v.wav)
                if not (v.vcd and (game / v.vcd).is_file() and info.source_ready() and info.has_phonemes):
                    raise ValueError(f"Incomplete scene for {n.targetname}/{key}")
                direct_scene(game / v.vcd, take_id(CAST[n.targetname], key), info.duration)
                v.vcd_kind = "custom"
    p.save()
    print(f"{len(p.npcs)} actors, {len(p.events)} events, {len(p.quests)} quests. {p.path}")
    return p


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path, help="Staging directory")
    parser.add_argument("--hl2", type=Path, help="Half-Life 2/hl2 for the local radio cues")
    parser.add_argument("--skip-character", action="store_true", help="Skip creation for repeatable tests")
    parser.add_argument("--text-only", action="store_true", help="Check scripts without generating scenes")
    args = parser.parse_args()
    if not args.text_only and not args.hl2:
        parser.error("Supply --hl2 or use --text-only")
    export(args.output, args.hl2, not args.skip_character, not args.text_only)
