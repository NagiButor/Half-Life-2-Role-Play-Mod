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

from story import (HERE, IVO, MIRA, WARD, ZORA, LEV, BELA, JUDIT, VIKTOR, ANDOR, NELLI, SAVA, DENI,
                   OSKAR, HANA, MALIN, CONSTABLE, EMIL, KAREL, TIBOR, ROSA, LIDA, BARTA, make_project)
from other_rail import ILKA, PALI, POST
from between_blows import EDA, FERENC
from second_draw import LAJOS, METER
from seam_allowance import AGNES, MARTA
from kin_scene import ESZTER, HAVAS
from bench_scene import IRMA, OTTO
from blue_check import JAN, PIROSKA
from dlgedit.sounddata import bark_media_key
from dlgedit import audio, exporter, model, validate
from dlgedit.world.vpk import VPK

RATE = 44100
TAKES = HERE.parents[1] / "art" / "relocation" / "voices" / "en"
CAST = {MIRA: "mira", IVO: "ivo", WARD: "ward", ZORA: "zora", LEV: "lev", BELA: "bela",
        OSKAR: "oskar", HANA: "hana", MALIN: "malin", CONSTABLE: "detail", EMIL: "emil",
        KAREL: "karel", TIBOR: "tibor", ROSA: "rosa", LIDA: "lida", BARTA: "barta",
        JUDIT: "judit", VIKTOR: "viktor", ANDOR: "andor", NELLI: "nelli",
        SAVA: "sava", DENI: "deni", ILKA: "ilka", PALI: "pali", POST: "market",
        EDA: "eda", FERENC: "ferenc", LAJOS: "lajos", METER: "meter",
        AGNES: "agnes", MARTA: "marta", ESZTER: "eszter", HAVAS: "havas",
        IRMA: "irma", OTTO: "otto", JAN: "jan", PIROSKA: "piroska"}
PA = {"arrival": "pa", "work": "pa", "hold": "dispatch", "claimant": "pa"}
LANG = "english"
MASKED = ("ward","detail","market","meter")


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


def telephone(x):
    # Long copper pair and a small earpiece. No police squelch.
    n = len(x) + 4096
    f = np.fft.rfftfreq(n, 1/RATE)
    line = (1 - np.exp(-(f/395.)**4)) / np.sqrt(1 + (f/3040.)**14)
    line *= 1 + .45*np.exp(-.5*((f-1620.)/465.)**2)
    y = np.fft.irfft(np.fft.rfft(np.pad(x, (2048, 2048))) * line, n=n)[2048:-2048]
    y = np.pad(np.tanh(match_level(y, .27, peak=1.5)), (round(.075*RATE), round(.13*RATE)))
    # The first contact bounces as the handset comes off the hook.
    t = np.arange(len(y))/RATE
    rng = np.random.default_rng(2707)
    y += .0025*rng.standard_normal(len(t)) + .002*np.sin(2*np.pi*100*t)
    for at, gain in ((.006, .55), (.029, .23), (t[-1]-.090, .39)):
        u = np.maximum(t-at, 0.)
        y += gain*np.exp(-165*u)*(np.sin(2*np.pi*718*u)+.5*np.sin(2*np.pi*1617*u))
    y *= np.clip((t[-1]-t)*55., 0., 1.)
    return match_level(y, .19)


def double_ring():
    # Polarised striker alternating between the two steel gongs. Slightly
    # inharmonic resonances decay through the gap between the two bursts.
    t = np.arange(round(3.08 * RATE))/RATE
    y = np.zeros_like(t)
    for start in (.03, 1.56):
        for i in range(24):
            u = np.maximum(t-start-.026*i, 0.)
            pitch = 1086 if i % 2 else 1321
            strike = np.clip(u*4600., 0., 1.)
            for ratio, level, decay in ((1., .82, 11), (1.59, .7, 14), (2.32, .5, 23), (3.76, .31, 56)):
                y += level*strike*np.exp(-u*decay)*np.sin(2*np.pi*pitch*ratio*u)
    return match_level(y, .13, peak=.74)


def respirator(x):
    """Sava speaks through the mask of the industrial work helmet."""
    # The diaphragm still carries the consonants. Leave a high band
    # under the soft roll-off, with no radio key clicks or added noise.
    n = len(x) + 4096
    f = np.fft.rfftfreq(n, 1/RATE)
    cutoff, resonance, bleed = 3600., 1260., .34
    response = bleed + (1-bleed) / np.sqrt(1+(f/cutoff)**8)
    response *= 1 + .49*np.exp(-.5*((f-resonance)/295.)**2)
    response *= 1 - .64*np.exp(-.5*(f/190.)**2)
    y = np.fft.irfft(np.fft.rfft(np.pad(x, (2048, 2048))) * response, n=n)
    return match_level(y[2048:-2048], .165)


def mix(x, role, switches):
    x = x - np.mean(x)
    if role in switches:
        start, end = switches[role]
        silence = np.zeros(round(.028*RATE))
        return np.concatenate([start, silence, speaker(x, True), silence, end])
    if role == "sava":
        return respirator(x)
    if role == "handset":
        return telephone(x)
    if role == "pa":
        return speaker(x, False)
    return match_level(x, .165)


def notice_sounds():
    """Short paper and ticket-punch sounds for the local HUD, all mono."""
    rng = np.random.default_rng(270617)

    def card(seconds, centre, peak):
        # The edge flexes, brushes the next card, then falls back.
        n = round(RATE*seconds)
        t = np.arange(n)/RATE
        f = np.fft.rfftfreq(n, 1/RATE)
        noise = np.fft.rfft(rng.standard_normal(n))
        noise *= (1-np.exp(-(f/490.)**4)) / (1 + (f/4300.)**4)
        noise *= 1 + 1.6*np.exp(-.5*((f-centre)/390.)**2)
        steps = np.arange(0., seconds+.006, .006)
        flutter = np.interp(t, steps, rng.uniform(.12, 1, len(steps)))
        drag = np.fft.irfft(noise, n=n) * flutter * np.sin(np.pi*t/seconds)**1.4
        return drag*(peak/max(.001, abs(drag).max()))

    def key(seconds, strikes):
        # Decay times are those of a damped pressed-steel lever, with a
        # much shorter impact at the stop. The return stroke is lighter.
        t = np.arange(round(RATE*seconds))/RATE
        y = np.zeros_like(t)
        for when, force, base in strikes:
            u = np.maximum(t-when, 0.)
            impact = np.clip(u*7300., 0., 1.)*force
            y += impact*rng.standard_normal(len(t))*np.exp(-u*590.)*.41
            for ratio, level, decay in ((1., .9, 79), (1.87, .56, 96), (4.15, .39, 139), (7.2, .32, 228)):
                y += impact*level*np.sin(2*np.pi*base*ratio*u)*np.exp(-decay*u)
        return y

    def cut(y, ceiling):
        y = y - y.mean()
        y[-256:] *= np.linspace(1., 0., 256)
        return y*min(1., ceiling/max(.001, abs(y).max()))

    page = card(.23, 1850, .09) + key(.23, ((.127, .024, 467),))
    punch = card(.33, 1120, .039) + key(.33, ((.019, .053, 660), (.065, .127, 257),
                                             (.075, .043, 483), (.189, .046, 809), (.203, .024, 532)))
    jam = key(.28, ((.008, .07, 289), (.028, .035, 592), (.089, .094, 184), (.108, .039, 230)))
    fold = card(.32, 920, .071) + key(.32, ((.061, .023, 280), (.081, .026, 330)))
    return {
        "quest_started": cut(page, .085),
        "quest_completed_or_good_karma": cut(punch, .155),
        "relations_ruined_or_bad_karma": cut(jam, .126),
        "area_discovered": cut(fold, .075),
    }


def take_id(role, key):
    return role + "_" + ("999" if key == "returning" else key.zfill(3))


def voiced_lines(npc):
    yield from model.iter_voiced_texts(npc)
    for bark in npc.actor.barks:
        yield bark_media_key(bark.id), bark.text, bark.voices, ("bark", bark.id)


def generate(p, game, hl2, bank=TAKES):
    manifest = json.loads((bank / "lines.json").read_text(encoding="utf-8"))
    clicks = squelches(hl2)
    for role in MASKED:
        clicks[role] = clicks["ward"]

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
        for key, text, voices, _ in voiced_lines(n):
            if text.get(LANG):
                # Routine-only residents have no lines to cast. An uncast
                # actor with actual dialogue still fails at the first take.
                role = CAST[n.targetname]
                voice = model.Voice()
                voice.wav = model.canonical_wav(n.targetname, LANG, key)
                write(take_id(role, key), role, voice.wav, text[LANG])
                voices[LANG] = voice
    for tag, role in PA.items():
        write(tag, role, f"sound/city27/west/{tag}.wav")
    from luggage import LINE_WORDS
    write("malin_line", "handset", "sound/city27/west/line.wav",
          " ".join(words for _, _, words in LINE_WORDS))
    audio.write_wav16_mono(game / "sound/city27/west/bell.wav", double_ring(), RATE)
    # These files are mounted ahead of the optional long legacy sounds.
    # The export directory guard excludes an installed game.
    folder = game / "sound/hl2rpm/ui"
    folder.mkdir(parents=True, exist_ok=True)
    for cue, signal in notice_sounds().items():
        audio.write_wav16_mono(folder / (cue+".wav"), signal, RATE)


# Deliberate accents in seconds, checked against the model's own gesture
# library. Unlisted lines rely on lip, eye and head movement alone.
BEATS = {
    "eszter_000": ("g_Clutch_Chainlink_HandtoChest", 3.67, 5.28),
    "eszter_010": ("hg_headshake", .68, 1.87),
    "eszter_011": ("hg_nod_left", 3.15, 3.99),
    "eszter_012": ("hg_headshake", .29, 1.69),
    "eszter_014": ("hg_nod_right", .11, .87),
    "eszter_015": ("hg_headshake", 1.86, 3.06),
    "eszter_016": ("hg_nod_right", .12, .97),
    "eszter_017": ("hg_headshake", 1.52, 2.84),
    "eszter_018": ("hg_headshake", 2.65, 3.72),
    "eszter_019": ("hg_nod_left", .36, 1.94),
    "eszter_020": ("hg_nod_left", 2.49, 3.52),
    "eszter_022": ("G_puncuate", .12, 1.52),
    "eszter_025": ("hg_headshake", .14, 1.67),
    "eszter_026": ("hg_headshake", .08, .96),
    "havas_000": ("G_lefthandmotion", .09, 1.44),
    "havas_010": ("hg_nod_right", 5.83, 7.22),
    "havas_011": ("hg_headshake", 4.78, 6.14),
    "havas_012": ("hg_nod_left", .23, 1.12),
    "havas_013": ("hg_nod_left", 1.17, 2.26),
    "havas_014": ("hg_headshake", 2.66, 3.81),
    "havas_015": ("hg_headshake", .08, 1.43),
    "havas_018": ("G_lefthandmotion", 3.16, 4.72),
    "havas_019": ("hg_headshake", .12, 1.21),
    "havas_020": ("G_shrug", 2.32, 3.76),
    "havas_022": ("G_lefthandmotion", .37, 1.96),
    "lev_042": ("hg_nod_right", 3.61, 4.79),
    "lev_043": ("hg_headshake", .74, 2.52),
    "lajos_000": ("G_lefthandmotion", .09, 1.57),
    "lajos_010": ("hg_headshake", 5.19, 7.01),
    "lajos_011": ("hg_headshake", .92, 2.12),
    "lajos_012": ("hg_nod_left", .76, 1.65),
    "lajos_013": ("hg_nod_right", 1.34, 2.66),
    "lajos_016": ("G_lefthandmotion", 3.48, 4.64),
    "lajos_019": ("G_lefthandmotion", .17, 1.69),
    "lajos_020": ("hg_headshake", .88, 2.33),
    "lajos_023": ("hg_nod_right", 1.35, 2.49),
    "oskar_026": ("hg_nod_left", 4.12, 5.81),
    "oskar_027": ("hg_headshake", 2.27, 3.75),
    "eda_010": ("g_left_openhand", 1.22, 3.14),
    "eda_011": ("hg_headshake", 3.63, 5.58),
    "eda_013": ("g_display_left", .12, 1.68),
    "eda_014": ("g_right_openhand", 3.81, 5.71),
    "eda_016": ("g_left_openhand", 2.41, 4.60),
    "eda_017": ("hg_nod_right", 2.12, 3.16),
    "eda_019": ("hg_headshake", 3.92, 5.41),
    "ferenc_000": ("G_lefthandmotion", .1, 1.39),
    "ferenc_011": ("hg_headshake", .18, 1.81),
    "ferenc_012": ("hg_nod_left", 2.39, 3.72),
    "ferenc_013": ("G_righthandmotion", 1.78, 3.73),
    "ferenc_014": ("hg_headshake", 2.64, 4.30),
    "ferenc_018": ("G_righthandmotion", 2.57, 4.12),
    "ferenc_020": ("hg_headshake", .19, 1.55),
    "hana_050": ("g_display_left", .94, 2.78),
    "hana_052": ("g_right_openhand", .17, 2.19),
    # Keep the fitter's arms clear of the handwheel and cab glazing.
    # Ilka glances down the street and warns us to avoid pointing.
    "ilka_000": ("hg_headshake", 5.13, 6.26),
    "ilka_010": ("hg_nod_right", .05, .91),
    "ilka_011": ("hg_headshake", 3.04, 4.56),
    "ilka_012": ("hg_nod_left", 2.02, 3.06),
    "ilka_013": ("g_left_openhand", .18, 1.61),
    "ilka_014": ("hg_headshake", 2.78, 3.83),
    "ilka_015": ("hg_nod_right", .04, .89),
    "ilka_017": ("hg_headshake", .12, 1.45),
    "ilka_018": ("hg_headshake", 2.84, 3.97),
    "pali_000": ("hg_nod_left", .07, .84),
    "pali_010": ("hg_nod_right", 2.21, 3.1),
    "pali_011": ("hg_nod_left", 1.34, 2.09),
    "pali_013": ("hg_nod_right", .04, .8),
    "pali_014": ("hg_headshake", 5.8, 7.36),
    "pali_015": ("hg_nod_left", .08, .85),
    "pali_018": ("hg_headshake", 1.39, 2.51),
    "sava_000": ("G_righthandmotion", .24, 1.49),
    "sava_010": ("G_lefthandmotion", 2.62, 4.54),
    "sava_011": ("hg_headshake", .1, 1.08),
    "sava_013": ("G_righthandmotion", .17, 1.55),
    "sava_016": ("hg_headshake", 2.36, 3.68),
    "sava_017": ("hg_nod_left", .16, 1.11),
    "sava_019": ("G_shrug", 1.89, 3.18),
    "deni_010": ("G_lefthandmotion", 1.42, 3.38),
    "deni_012": ("hg_headshake", 3.27, 4.62),
    "deni_014": ("G_righthandmotion", .04, 1.27),
    "deni_016": ("hg_headshake", .18, 1.52),
    "deni_017": ("hg_nod_right", .22, 1.18),
    "deni_020": ("hg_nod_left", 1.75, 2.87),
    "hana_030": ("g_left_openhand", 4.84, 6.49),
    "hana_031": ("hg_nod_left", 3.34, 4.44),
    "judit_000": ("hg_nod_right", 1.1, 2.04),
    "judit_010": ("hg_headshake", 5.06, 6.17),
    "judit_013": ("hg_nod_left", .12, 1.12),
    "judit_015": ("hg_headshake", .2, 1.36),
    "viktor_010": ("hg_headshake", .08, 1.25),
    "viktor_014": ("hg_nod_left", 1.42, 2.34),
    "andor_000": ("hg_headshake", 1.25, 2.66),
    "andor_010": ("G_lefthandmotion", 2.76, 4.37),
    "andor_012": ("G_righthandmotion", .36, 1.65),
    "andor_017": ("G_shrug", .65, 1.95),
    "andor_019": ("hg_headshake", .84, 2.30),
    "andor_020": ("hg_nod_left", .23, 1.12),
    "nelli_010": ("hg_headshake", .27, 1.65),
    "nelli_012": ("hg_nod_left", .42, 1.28),
    "nelli_014": ("hg_headshake", 1.14, 2.5),
    "nelli_015": ("g_left_openhand", .07, 1.77),
    "nelli_017": ("hg_nod_right", .12, 1.04),
    "nelli_020": ("hg_headshake", .16, 1.62),
    "zora_000": ("hg_nod_right", 1.80, 2.65),
    "zora_010": ("hg_headshake", 4.70, 5.78),
    "zora_012": ("hg_nod_right", 2.45, 3.41),
    "zora_013": ("hg_headshake", 2.07, 3.53),
    "zora_031": ("hg_nod_right", 2.21, 3.07),
    "zora_033": ("hg_nod_right", 0.10, 0.98),
    "zora_034": ("hg_headshake", 3.68, 4.83),
    # The pharmacist works between a tray and a grille. Do not let his
    # hands go through either side of the hatch when giving a warning.
    "barta_000": ("hg_nod_left", 1.48, 2.35),
    "barta_020": ("hg_nod_right", .11, .98),
    "barta_022": ("hg_nod_right", .02, .89),
    "barta_026": ("hg_headshake", .13, 1.31),
    "barta_032": ("hg_headshake", 1.20, 2.38),
    "barta_041": ("hg_nod_left", 2.39, 3.26),
    "lida_000": ("hg_headshake", .05, 1.22),
    "lida_011": ("hg_nod_left", .01, .88),
    "lida_012": ("g_display_left", .22, 1.92),
    "lida_019": ("hg_headshake", 1.48, 2.65),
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
    keep = '' if tag.partition("_")[0] in MASKED else text[start:close].split('\n  channel "Gesture"')[0]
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
    if "_bark_" in tag:
        # Overheard lines belong to the people on the platform. Retain the
        # expression and lip track without turning the actor to the player.
        start = text.index('\n  channel "look at"')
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
            for key, text, voices, _ in voiced_lines(n):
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
