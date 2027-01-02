"""Folded work socks and the punched card on top, in the station case."""
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from case_work import create, plate, Vector, circle, Y
from shift_case import NAME, PALETTE


def socks(m):
    if m.lod == 2:
        return
    m.section("base.wool")
    # Fold round the toes, leaving a short cuff turned over each one.
    # The folded tops support the flat card just under the lock seam.
    steps = ((-5.97,.58,.66),(-5.58,.91,.87),(-4.88,1.,1.),
             (-2.8,.94,1.),(2.47,.95,1.),(4.34,.92,.96),
             (5.3,.79,.81),(5.71,.4,.55))
    if m.lod:
        steps = steps[::2]+steps[-1:]
    for i in (-1,1):
        x0 = i*4.64
        def knit(y,w,h):
            # A rounded, flattened section lofted towards the hinge.
            def curve(a):
                return (1. if a>=0 else -1.)*abs(a)**.63
            return [Vector((x0+4.29*w*curve(u)+.057*y, y,
                            2.27-1.38*h*curve(v)))
                    for u,v in circle(1.,14 if not m.lod else 8)]
        m.skin([knit(*p) for p in steps],"liner")
        a = 2.48 if i < 0 else 3.05
        m.skin([knit(a-.11,.946,1.),knit(a,.984,1.082),
                knit(a+1.26,.956,1.037),knit(a+1.37,.921,1.)],"hem")
        if not m.lod:
            for off in (.23,.52):
                m.skin([knit(a+off,.992,1.09),knit(a+off+.121,.99,1.09)],"chalk")
    # The thin retaining web is bowed over the fabric. The card is
    # slipped next to it. Removing it leaves a continuous folded pair.
    m.section("base.web")
    from station_iron import clip_rect
    m.sweep([(-9.72,-3.83,2.64),(-8.2,-3.83,3.61),(-6.71,-3.83,3.76),
             (6.1,-3.83,3.76),(8.41,-3.83,3.46),(9.74,-3.83,2.4)],
            clip_rect(1.06,.15),Y,"binding")


def punched(m):
    m.section("base.timecard")
    plate(m,(3.81,-.24,3.614),4.23,2.67,.17,.102,"docket",2)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else sys.argv[1:]
    create(Path(args[0]),name=NAME,title="West Station | Judit Sipos",palette=PALETTE,
           contents=socks,docket=punched,documents=False)
