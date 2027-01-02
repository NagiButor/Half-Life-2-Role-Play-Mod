"""Judit's hand luggage at the station. The plate outlives the shift."""
from foundry import PARTS
import tailor_case as frame

NAME = "shift_case"
MODEL = "models/city27/"+NAME
FILES = [MODEL+k for k in (*PARTS,".phy")] + [
    "materials/"+MODEL+k for k in (".vmt",".vtf","_normal.vtf")]
SCALE = 1.35
# Hold the cover open while the player takes the card. Retrace the
# hinge travel on the way down. The left and right catches close in
# the reverse order in which they were released.
CONTACT = frame.FRAMES+13
MOTION = (*range(frame.FRAMES+1), *((frame.FRAMES,)*26), *range(frame.FRAMES-1,-1,-1))
DURATION = (len(MOTION)-1)/frame.FPS
RESET = round(DURATION+.08,2)
FIXED = 1  # SF_BUTTON_DONTMOVE
USABLE = FIXED | 1024  # SF_BUTTON_USE_ACTIVATES
PALETTE = dict(frame.PALETTE, hide=(86,52,29), lid=(86,52,29),
               piping=(133,88,48), binding=(51,34,20), brass=(141,113,70),
               stamp=(194,174,132), docket=(193,184,158),
               liner=(68,76,85), lining=(64,70,77), hem=(89,90,83), chalk=(128,127,112))


def labels(fabric):
    from PIL import ImageDraw
    from signshop import inscription, RED, CHARCOAL
    pen = ImageDraw.Draw(fabric)
    ink = (51,63,74)
    pen.rounded_rectangle((418,799,653,927),12,outline=CHARCOAL,width=4)
    inscription(fabric,(436,833,639,890),"J. SIPOS",CHARCOAL,family="courbd.ttf")
    for x in (426,644):
        pen.ellipse((x-4,858,x+5,867),fill=(84,61,28))
    inscription(fabric,(697,800,998,833),"MUNICIPAL GAS WORKS",ink,family="courbd.ttf")
    pen.line((695,839,1000,839),fill=ink,width=3)
    inscription(fabric,(705,848,992,872),"SIPOS, J. / NIGHTS",RED,family="courbd.ttf")
    for i,mark in enumerate(("19.58  06.13","19.56  06.22","19.59  06.10")):
        y = 880+40*i
        pen.line((697,y,996,y),fill=(102,115,121),width=2)
        pen.line((740,y,740,y+40),fill=RED,width=2)
        pen.ellipse((708,y+11,725,y+28),fill=(52,45,39))
        inscription(fabric,(766,y+5,969,y+33),mark,ink,family="cour.ttf")


def studio_text():
    seq = []
    for name in ("fetch", "check"):
        seq += [f'$sequence "{name}" "inspect.smd" {{',
                f'    fps {frame.FPS} fadein 0 fadeout 0',
                '    { event 1004 1 "DoorHandles.Unlocked3" }']
        if name == "fetch":
            seq.append(f'    {{ event 1100 {CONTACT} "FireUser1" }}')
        seq += [f'    {{ event 1004 {len(MOTION)-8} "DoorHandles.Locked1" }}', '}']
    return frame.studio_text(name=NAME,body="timecard",scale=SCALE,
                             extra="\n".join(seq)+"\n", lod=(308,685))


def build(work, game, bindir, env):
    frame.bake(work, game, bindir, env, root=MODEL, script="shift_luggage.py",
               qc_text=studio_text(),body="timecard",cycle=MOTION,
               fabric=lambda:frame.cloth(PALETTE,labels))
    data = (game/(MODEL+".mdl")).read_bytes()
    if any(k+b"\x00" not in data for k in (b"fetch",b"check",b"FireUser1")):
        raise ValueError("Missing inspection cycle or handoff")
