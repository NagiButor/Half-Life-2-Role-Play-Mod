"""Patterns for the West Station canopy and ticket hall. Units are HU.

The fixed rail is Valve's trainstation/handrail_64decoration001a. The
newel is specific to this station. The redundant second lamp socket
has been capped just above the handrail.
"""
from math import cos, pi, sin

from mathutils import Vector
from station_iron import IRON, EDGE, X, Y, Z, clip_rect, curve


def post(m, live):
    q = m.lod
    sides = (16, 10, 6, 8)[q]
    if q == 3:
        # Single convex collision sleeve. Keep the floor clear either side
        # of the socket and avoid projecting the lamp hull onto people's feet.
        m.turn((0, 0, 0), [(0, 3.7), (74 if live else 43, 3.7)], IRON, sides)
        return
    m.section("shoe")
    foot = [(0, 4.26), (1.1, 4.26), (1.49, 3.67), (2., 3.67), (2.53, 3.18),
            (3.3, 3.18), (3.73, 2.61), (7, 2.41), (8.2, 2.74),
            (8.86, 2.68), (9.58, 2.14), (10.4, 1.93)]
    m.turn((0,0,0), (foot, [foot[i] for i in (0,1,4,7,10,11)], foot[::11])[q],
           IRON, sides, pi/sides)
    m.section("stem")
    m.turn((0,0,0), [(10.4, 1.93), (36., 1.51), (39., 1.88)], IRON, sides)
    # Sleeve covering the joint with the tubular rail, pointing east.
    m.round((.6,0,37.5), (4.86,0,37.5), 1.93, Y, IRON, 12)
    if q != 2:
        m.round((4.13,0,37.5), (4.84,0,37.5), 2.1, Y, "ferrule", 12)
        for z in (10.56, 35.8):
            r = 2.26 if z < 20 else 1.95
            m.turn((0,0,z), [(0,r), (.7,r), (1.,r-.29)], "ferrule", sides)
    if not q:
        for i in range(8):
            a = 2*pi*i/8.
            m.round((1.87*cos(a), 1.87*sin(a), 11.1), (1.51*cos(a), 1.51*sin(a), 36.3),
                    .24, X, IRON, 5)
        for side in (-1,1):
            m.round((0,side*3.52, .91), (0,side*3.52, 1.62), .45, X, EDGE, 6)
    if not live:
        m.section("blanking plug")
        lip = [(39,1.88), (39.6,2.59), (41,2.59), (42,2.07), (42.62,1.18)]
        m.turn((0,0,0), lip if q == 0 else [lip[0],lip[2],lip[-1]], IRON, sides)
        if q < 2:
            m.turn((0,0,0), [(42.57,.8), (43.1,.8)], "ferrule", 6)
        return
    m.section("standard")
    profile = [(39,1.88), (40.2,2.63), (40.82,2.63), (41.3,2.06), (42.5,1.43),
               (60.,1.11), (60.84,1.66), (61.35,1.66), (62.,1.25),
               (62.8,1.25), (64.,2.84), (64.68,3.72)]
    if q:
        profile = [profile[i] for i in ((0,2,4,5,8,10,11) if q == 1 else (0,5,11))]
    m.turn((0,0,0), profile, IRON, sides)
    m.turn((0,0,0), [(64.68,3.72), (65.25,3.94), (66.2,3.94)], "ferrule", sides)
    m.section("opal")
    # An acorn shade, not an additive sprite. The lamp and socket
    # occlude each other when looking back from the office.
    glass = [(66.2,3.57), (67.5,4.46), (69.7,5.16), (71.5,5.29),
             (73.5,4.91), (75.4,3.52), (76.63,1.89), (77.65,1.02), (78.8,.5)]
    m.turn((0,0,0), glass[::(1,2,4)[q]], "opal", sides, pi/sides)
    # Four brass straps protect the glass from suitcase handles. The
    # small retaining nut caps the top of the removable shade.
    if q < 2:
        m.turn((0,0,0), [(77.35,1.23), (78.69,1.23), (79.17,.68)], IRON, sides)
        for i in range(4):
            a = (i+.5)*pi/2
            ribs = [(66.17,3.86), (67.7,4.84), (69.8,5.42), (71.5,5.53),
                    (73.8,5.04), (75.71,3.65), (76.99,1.87), (78.1,1.09)]
            path = [(r*cos(a),r*sin(a),z) for z,r in ribs]
            m.sweep(path, clip_rect(.36,.48), Vector((-sin(a),cos(a),0)), IRON)
    if not q:
        for i in range(4):
            a = (i+.5)*pi/2
            m.round((3.3*cos(a),3.3*sin(a),65.64), (4.4*cos(a),4.4*sin(a),65.64),
                    .29, Z, IRON, 6)


def booking_lamp(m):
    post(m, True)


def booking_cap(m):
    post(m, False)


def booking_name(m):
    """Porcelain channel letters on the existing canopy ironwork.

    These are the sign painter's measured outlines. Each letter has its own
    perimeter, depth, and end grain. No font, sprites or alpha cutouts.
    """
    q = m.lod
    count = (11, 6, 4)[q]
    widths = dict(W=21, E=12, S=13, T=14, A=16, I=3.3, O=14, N=14, **{" ": 5})
    legend = "WEST STATION"
    gap = 4.
    left = -.5*(sum(widths[c] for c in legend) + gap*(len(legend)-1))
    face = "porcelain"
    m.section("fascia")
    # x, z are in sign space. The back sits on the iron tablet at local y=0.
    def contour(points, depth=1.84):
        twice = sum(a*d-b*c for (a,b),(c,d) in zip(points, points[1:]+points[:1]))
        if twice < 0:
            points = points[::-1]
        m.skin([[Vector((left+x, -y, z-9)) for x,z in points] for y in (0.,depth)], face)

    for character in legend:
        w = widths[character]
        if character == "W":
            contour([(0,18),(3.24,18),(6.1,5),(9,18),(12,18),(14.9,5),(17.76,18),
                     (21,18),(16.7,0),(13.4,0),(10.5,12),(7.6,0),(4.3,0)])
        elif character == "E":
            contour([(0,0),(12,0),(12,2.7),(3.2,2.7),(3.2,7.87),(10.4,7.87),
                     (10.4,10.5),(3.2,10.5),(3.2,15.3),(12,15.3),(12,18),(0,18)])
        elif character == "T":
            contour([(5.4,0),(8.6,0),(8.6,15.3),(14,15.3),(14,18),(0,18),(0,15.3),(5.4,15.3)])
        elif character == "A":
            contour([(0,0),(3.45,0),(8,14.22),(12.55,0),(16,0),(9.86,18),(6.14,18)])
            contour([(4.55,4.2),(11.45,4.2),(10.55,6.78),(5.45,6.78)], 1.62)
        elif character == "N":
            contour([(0,0),(3,0),(3,12.5),(10.83,0),(14,0),(14,18),(11,18),(11,5.5),
                     (3.17,18),(0,18)])
        elif character == "I":
            contour([(0,0),(w,0),(w,18),(0,18)])
        elif character == "O":
            pts = []
            for k in range(count*3):
                a = k*2*pi/(count*3)
                pts.append((left+7+5.60*cos(a), -.92, 7.75*sin(a)))
            m.sweep(pts, clip_rect(1.84, 2.97, .24 if not q else 0), Y, face, closed=True)
        elif character == "S":
            segs = [[(11.52,14.3),(9.17,18.81),(1.66,17.25),(1.66,13.45)],
                    [(1.66,13.45),(1.66,8.38),(11.47,10.54),(11.47,5.1)],
                    [(11.47,5.1),(11.47,1.03),(4.23,-.82),(1.14,3.8)]]
            pts = []
            for seg in segs:
                block = curve([(left+x,-.92,z-9) for x,z in seg], count)
                pts += block[1:] if pts else block
            m.sweep(pts, clip_rect(1.84, 2.93, .24 if not q else 0), Y, face)
        left += w+gap
