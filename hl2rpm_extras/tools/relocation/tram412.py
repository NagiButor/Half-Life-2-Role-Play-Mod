"""Car 412. Local X points towards the bridge and local Z starts at rail head."""
from __future__ import annotations

from math import cos, sin, tau

import numpy as np

import cloth
from tram_finish import BORDER, RECT, SIZE, sheet


MODEL = "models/city27/car412"
SKIN = "materials/"+MODEL
FILES = cloth.files(MODEL, SKIN) + [MODEL+".phy"]
# Gauge and orientation match the two tracks on West Station Square.
ORIGIN = (-1476, -1219, -46)
DOOR = (115, 191)
WINDOWS = (-115, -69, -23, 23, 69, 115)


class Body:
    def __init__(self):
        self.v, self.n, self.uv, self.tri = [], [], [], []
        self.end = 1

    def face(self, pts, paint, normal=None, coords=None):
        pts = np.asarray(pts, dtype=float)
        direction = (self.end, self.end, 1)
        pts *= direction
        if normal is None:
            normal = np.cross(pts[1]-pts[0], pts[2]-pts[0])
            normal = np.broadcast_to(normal/np.linalg.norm(normal), pts.shape)
        else:
            normal = np.broadcast_to(normal, pts.shape)*direction
        if coords is None:
            coords = [(0, 1), (1, 1), (1, 0), (0, 0)][:len(pts)]
        if len(coords) != len(pts):
            raise ValueError("UV count")
        u, v, x, y = RECT[paint]
        start = len(self.v)
        self.v.extend(pts)
        self.n.extend(normal)
        for a, b in coords:
            self.uv.append(((u+BORDER+a*(x-u-2*BORDER))/SIZE, (v+BORDER+b*(y-v-2*BORDER))/SIZE))
        self.tri.extend((start, j, j+1) for j in range(start+1, start+len(pts)-1))

    def box(self, lo, hi, paint, **finish):
        if min(np.subtract(hi, lo)) <= 0:
            raise ValueError((lo, hi))
        x, y, z = lo
        a, b, c = hi
        ring = [(x, y), (a, y), (a, b), (x, b)]
        for i, k in enumerate(("south", "east", "north", "west")):
            one, two = ring[i], ring[(i+1) % 4]
            self.wall(one, two, z, c, finish.get(k, paint))
        for k, h, loop in (("top", c, ring), ("bottom", z, ring[::-1])):
            self.face([(*pt, h) for pt in loop], finish.get(k, paint))

    def wall(self, a, b, lo, hi, paint):
        self.face([(*a, lo), (*b, lo), (*b, hi), (*a, hi)], paint)

    def pack(self):
        return tuple(np.asarray(v) for v in (self.v, self.n, self.uv, self.tri))

    def tube(self, start, end, r, paint, n=8, cap=None):
        axis = np.subtract(end, start)
        axis = axis/np.linalg.norm(axis)
        u = np.cross((0, 0, 1) if abs(axis[2]) < .9 else (0, 1, 0), axis)
        u /= np.linalg.norm(u)
        v = np.cross(axis, u)
        ring = [u*cos(tau*i/n)+v*sin(tau*i/n) for i in range(n)]
        a = [start + r*t for t in ring]
        b = [end + r*t for t in ring]
        for i in range(n):
            j = (i+1) % n
            self.face((a[i], a[j], b[j], b[i]), paint, (ring[i], ring[j], ring[j], ring[i]),
                      ((i/n, 1), ((i+1)/n, 1), ((i+1)/n, 0), (i/n, 0)))
        uv = [(.5+.498*cos(tau*i/n), .5-.498*sin(tau*i/n)) for i in range(n)]
        self.face(a[::-1], paint, -axis, uv[::-1])
        self.face(b, cap or paint, axis, uv)



def chassis(m):
    box, pipe = m.box, m.tube
    # The vestibule steps consume the outer 29 inches on opposite corners.
    # Leave the apron open there, right down to the footboard.
    box((-232, -26, 32), (232, 26, 44), "iron", top="floor")
    for end in (1, -1):
        m.end = end
        box((-232, -55, 34), (115, -26, 44), "iron", top="floor")
        box((191, -55, 34), (232, -26, 44), "iron", top="floor")
        box((-215, -45, 25), (109, -37, 34), "iron")
        # Flanges on the inside of the running faces, with axle boxes,
        # leaf springs and vertical suspension links outside.
        for x in (-96, 96):
            pipe((x, -29, 15), (x, -34, 15), 15, "iron", 16)
            pipe((x, -28, 15), (x, -29.5, 15), 16, "black", 16)
            pipe((x, -34, 15), (x, -36, 15), 9, "black", 12)
            pipe((x, -36, 15), (x, -42, 15), 5, "steel")
            box((x-6, -47, 10), (x+6, -41, 21), "iron")
            for half in (-1, 1):
                j = x+half*21
                box((j-2, -46, 17), (j+2, -42, 29), "black")
                pipe((x, -44, 23), (j, -44, 19), 2, "steel", 5)
        pipe((96, -31, 15), (96, 31, 15), 5, "black")
        box((-65, -41, 13), (55, -5, 33), "iron", south="vent")
        box((-181, -50, 19), (-131, -27, 33), "iron", south="vent")
        for y0, y1, h, upper in ((-65, -45, 13, 28), (-45, -26, 28, 44)):
            box((115, y0, h-4), (191, y1, h), "iron", top="step", south="pole")
            box((115, y1-2, h), (191, y1, upper), "iron")
        # Vestibule floor extension out to the three-sided bonnet.
        ring = [(232, -55), (254, -46), (266, -30), (266, 30), (254, 46), (232, 55)]
        m.face([(u, v, 44) for u, v in ring], "step",
               coords=[((u-232)/34, (55-v)/110) for u, v in ring])
        m.face([(u, v, 32) for u, v in ring[::-1]], "iron",
               coords=[((u-232)/34, (55-v)/110) for u, v in ring[::-1]])
        # Exposed drawbar between the skirts.
        box((222, -8, 19), (274, 8, 27), "black")
        box((272, -15, 16), (278, 15, 30), "iron", east="steel")
        for side in (-1, 1):
            y = side*31
            box((226, y-4, 11), (235, y+4, 32), "iron")
            box((249, y-13, 13), (254, y+13, 32), "steel", east="vent")
    m.end = 1



def windows(m):
    b, tube = m.box, m.tube
    for end in (1, -1):
        m.end = end
        # One side, from the rear driving position to the open platform.
        # On the far side the open door is at the other end of the car.
        for left, right in ((-232, -192), (-115, 0), (0, 115), (191, 232)):
            b((left, -55, 43), (right, -51, 80), "red", south="side", north="oak")
            b((left, -56, 76), (right, -50, 81), "ivory", top="oak")
            b((left, -56, 41), (right, -53, 44), "iron")
            b((left, -56, 69), (right, -55, 70), "trim")
        b((-232, -55, 130), (232, -51, 144), "ivory")
        for x0, x1 in ((-232, 115), (191, 232)):
            b((x0, -56, 129), (x1, -50, 132), "steel")
            b((x0, -56, 143), (x1, -51, 146), "red")
        for x in (*WINDOWS, -192, 191):
            b((x-2, -55, 79), (x+2, -50, 132), "ivory", north="oak")
        for x in (-230, 230):
            b((x-2, -55, 80), (x+2, -50, 132), "ivory")
        for start, stop in zip(WINDOWS, WINDOWS[1:]):
            # Fixed lower glazing and a narrow hinged top light above.
            b((start+2, -54, 116), (stop-2, -51, 118), "steel")
            b((start+2, -54, 81), (stop-2, -51, 83), "black")
            for x in (start+2, stop-3):
                b((x, -54, 81), (x+1, -52, 129), "black")
        # Folding doors at the closed vestibule. The two little windows
        # repeat the trim of the side lights, but have a lower sill.
        for x in (-191, -153):
            b((x, -54, 42), (x+37, -51, 78), "red", north="oak")
            b((x, -55, 126), (x+37, -51, 132), "ivory")
            for edge in (x, x+32):
                b((edge, -54, 78), (edge+5, -51, 126), "ivory")
            b((x+35, -55, 43), (x+37, -50, 131), "black")
            b((x+5, -55, 48), (x+30, -54, 59), "vent")
        # Recessed step cheeks and the two folded leaves on the open side.
        b((113, -56, 13), (117, -27, 78), "iron", south="red")
        b((189, -56, 13), (193, -27, 78), "iron", south="red")
        for x in (116, 190):
            b((x-2, -56, 74), (x+2, -28, 130), "oak", south="ivory")
            b((x-2, -55, 28), (x+2, -27, 74), "red", south="ivory")
            tube((x, -55, 47), (x, -55, 127), 1, "black")
        for x in (121, 185):
            tube((x, -45, 28), (x, -45, 119), 1.15, "pole")
            tube((x, -45, 119), (x, -28, 131), 1.15, "steel")
        b((112, -56, 129), (194, -29, 134), "ivory", south="iron")
        # A poster painted on the metal between the windows and roof.
        m.wall((-89, -55.14), (-37, -55.14), 132, 143, "fare")
        m.wall((68, -55.16), (95, -55.16), 49, 62, "number")
    m.end = 1


def bonnets(m):
    b, tube = m.box, m.tube
    rim = [(232, -55), (254, -46), (266, -30), (266, 30), (254, 46), (232, 55)]
    inside = [(232, -51), (251, -42), (262, -28), (262, 28), (251, 42), (232, 51)]
    for end in (1, -1):
        m.end = end
        for i, (a, c) in enumerate(zip(rim, rim[1:])):
            u, v = inside[i:i+2]
            for lo, hi, paint in ((32, 42, "iron"), (42, 75, "side"), (75, 81, "ivory"),
                                  (130, 144, "ivory"), (144, 146, "red")):
                m.wall(a, c, lo, hi, paint)
                m.wall(v, u, lo, hi, "oak" if hi < 90 else "ivory")
            m.face([(*a, 81), (*c, 81), (*v, 81), (*u, 81)], "oak")
            m.face([(*a, 130), (*u, 130), (*v, 130), (*c, 130)], "ivory")
        for (x, y), (u, v) in zip(rim, inside):
            b((min(x, u)-1.5, min(y, v)-1, 80), (max(x, u)+1.5, max(y, v)+1, 131), "ivory")
        b((266, -30, 130), (268, 30, 145), "black", east="out" if end == 1 else "in")
        b((266, -26, 145), (272, 26, 147), "steel")
        b((264, -31, 75), (268, 31, 78), "steel")
        tube((265, 0, 57), (270, 0, 57), 10, "black", 16)
        tube((270, 0, 57), (271, 0, 57), 8.8, "steel", 16, cap="head")
        for y in (-24, 24):
            tube((266, y, 54), (269, y, 54), 3.7, "steel", 12, cap="tail")
        b((265, -33, 32), (272, 33, 41), "black", east="iron")
        # The dead windscreen wiper has come to rest off centre.
        tube((267.5, -12, 80), (267.5, 12, 101), .7, "steel", 5)
        tube((267.5, 1, 93), (267.5, 24, 110), 1.1, "black", 5)
        # Controller, brake spindle and the small fold-out driver's stool.
        b((239, -27, 44), (262, 27, 76), "oak", west="vent", top="black")
        b((239, -26, 75), (261, 26, 78), "steel")
        tube((245, 15, 78), (245, 15, 85), 6.4, "iron", 12)
        tube((245, 15, 86), (235, 8, 86), 1.4, "steel", 6)
        tube((235, 8, 86), (235, 8, 90), 1.6, "oak")
        m.face(((240, -10, 78.2), (240, -23, 78.2),
                (249, -23, 78.2), (249, -10, 78.2)), "plate")
        tube((215, -11, 44), (215, -11, 66), 2.4, "steel", 8)
        tube((215, -11, 66), (215, -11, 69), 9, "bench", 12)
    m.end = 1


def seating(m):
    b, tube = m.box, m.tube
    # Two facing oak benches, divided by the paired window mullions.
    # The long brass rails turn down into the end armrests. The aisle
    # and both vestibules stay clear of the standing passengers' feet.
    for end in (1, -1):
        m.end = end
        b((-110, -49, 45), (110, -36, 59), "oak", north="vent")
        for start, stop in ((-111, 0), (0, 111)):
            for y in (-50, -45, -40, -35):
                b((start, y, 59), (stop, y+4.6, 61), "bench", top="oak")
            for z in (63, 68, 73):
                b((start, -50, z), (stop, -48, z+4.5), "oak")
        for x in (-111, -23, 69, 111):
            b((x-1, -48, 57), (x+1, -47, 78), "steel")
            b((x-1, -45, 44), (x+1, -33, 59), "iron")
            tube((x, -47, 70), (x, -32, 70), 1.1, "pole", 6)
            tube((x, -32, 70), (x, -32, 60), 1.1, "pole", 6)
        for x in (-111, 111):
            tube((x, -32, 70), (x, -32, 144), 1, "pole")
            for z in (69, 125, 140):
                tube((x, -32, z), (x, -32, z+3), 1.48, "steel")
        tube((-113, -32, 126), (113, -32, 126), 1, "pole")
        tube((0, -32, 126), (0, -32, 144), .8, "steel")
        # The rear validator faces a boarding passenger from across the aisle.
        b((-164, -45, 44), (-161, -42, 140), "steel")
        b((-169, -47, 89), (-156, -37, 102), "red", top="pole")
        b((-167, -41, 96), (-158, -36.6, 98), "black")
        m.wall((-39, -50.8), (-86, -50.8), 133.5, 142, "fare")
    m.end = 1
    for x in (-163, -60, 60, 163):
        b((x-16, -6, 141), (x+16, 6, 145), "oak")
        b((x-14, -4, 138), (x+14, 4, 141), "steel", bottom="lamp")
        for dx in (-9, 9):
            b((x+dx-1, -4.5, 137.7), (x+dx+1, 4.5, 141), "iron")
    for x in (-116, -23, 23, 116):
        b((x-1, -51, 141.5), (x+1, 51, 144.5), "oak")


PICKUP_Z = 226


def roof(m):
    b, tube = m.box, m.tube
    # A twelve-sided eaves line with a shallow barrel over the clerestory.
    def edge(a, r, z):
        corner = [(a-34, -r), (a-12, 9-r), (a, 25-r),
                  (a, r-25), (a-12, r-9), (a-34, r)]
        return [(s*x, s*y, z) for s in (1, -1) for x, y in corner]

    def lid(ring, width, depth, paint):
        m.face(ring, paint, coords=[(.5+x/(2*width), .5-y/(2*depth)) for x, y, z in ring])

    eaves = edge(271, 59, 145)
    lid(eaves[::-1], 271, 59, "ivory")
    for other, paint in ((edge(271, 59, 148), "iron"), (edge(265, 55, 153), "roof"),
                         (edge(247, 39, 157), "roof")):
        for i in range(len(eaves)):
            m.face([eaves[i-1], eaves[i], other[i], other[i-1]], paint)
        eaves = other
    lid(eaves, 247, 39, "roof")
    b((-176, -37, 157), (176, 37, 165), "steel")
    b((-179, -39, 165), (179, 39, 168), "roof")
    for end in (-1, 1):
        m.end = end
        for x in (-153, -91, -29, 33, 95):
            b((x, -38, 158), (x+52, -37, 164), "steel", south="vent")
        for x in (-152, -56, 56, 152):
            b((x-1.2, -39, 168), (x+1.2, 1, 169), "steel")
        # Roof-mounted current collector. Both bows narrow towards the shoe.
        for y in (-18, 18):
            tube((54, y, 168), (54, y, 175), 3.4, "black")
            tube((54, y, 175), (54, y, 178), 4.7, "iron")
            tube((54, y, 178), (78, y, 201), 2, "steel")
            tube((78, y, 201), (4, .6*y, PICKUP_Z-4), 1.45, "iron")
        tube((78, -21, 201), (78, 21, 201), 2.8, "black")
        tube((54, -21, 178), (54, 21, 178), 2.3, "iron")
        tube((54, -18, 178), (78, 18, 201), 1, "steel")
        tube((4, -32, PICKUP_Z-2), (4, 32, PICKUP_Z-2), 1.6, "iron")
        for y in (-32, 32):
            tube((4, y, PICKUP_Z-2), (4, y*1.23, PICKUP_Z-9), 1.6, "steel")
    m.end = 1
    b((-5, -30, PICKUP_Z-3), (5, 30, PICKUP_Z), "black")
    b((-55, -4, 175), (55, 4, 179), "iron")


def mesh():
    m = Body()
    for stage in (chassis, windows, bonnets, seating, roof):
        stage(m)
    return m.pack()


def parts():
    """Separate closed convexes. Leave room for two Source players in the
    aisle and for one to turn from the footboard into each vestibule.
    Thin window glass is handled by the breakables in the map.
    """
    yield (-236, -26, 8), (236, 26, 44)
    yield (-259, -55, 144), (259, 55, 155)
    for end in (-1, 1):
        for lo, hi in (
            ((-232, -55, 12), (115, -26.1, 44)),
            ((191, -55, 12), (232, -26.1, 44)),
            ((115.1, -65, 9), (190.9, -45, 13)),
            ((115.1, -44.9, 9), (190.9, -26.1, 28)),
            ((-232, -55, 44.1), (115, -51, 81)),
            ((191, -55, 44.1), (232, -51, 81)),
            ((-231, -55, 130), (231, -51, 143.9)),
            ((-111, -50, 44.1), (111, -31, 68)),
            ((236.1, -27, 12), (265, 27, 80)),
            ((236.1, -50, 32), (259, -27.1, 81)),
            ((236.1, 27.1, 32), (259, 50, 81)),
            ((208, -18, 44.1), (222, -4, 69)),
            ((112, -55, 81.1), (118, -28, 129.9)),
            ((188, -55, 81.1), (194, -28, 129.9)),
        ):
            if end == 1:
                yield lo, hi
            else:
                yield (-hi[0], -hi[1], lo[2]), (-lo[0], -lo[1], hi[2])


def hull():
    m = Body()
    # StudioMDL groups faces at a shared corner only if the normals
    # also agree. Hard edges turn 30 solids into 180 open quads, at
    # which point the compiler falls back to a hull around the whole cabin.
    for lo, hi in parts():
        start = len(m.v)
        m.box(lo, hi, "iron")
        m.n[start:] = np.sign(m.v[start:]-(np.add(lo, hi)/2))/np.sqrt(3)
    pos, normals, uv, tris = m.pack()
    uv[:] = .5
    return pos, normals, uv, tris


def check_compound(log):
    parts_found = [int(line.split()[2]) for line in log.splitlines()
                   if line.startswith("Model has ") and "convex sub-parts" in line]
    expected = len(list(parts()))
    if parts_found != [expected] or "building single convex" in log:
        raise RuntimeError(f"Car 412 requires {expected} collision parts, StudioMDL reported {parts_found}")


def build(work, game, bindir, env):
    cloth.build(work, game, bindir, env, MODEL, SKIN, mesh(), sheet(),
                surface="metal", mass=12000, hull=hull(), compound=True)
    check_compound((work / 'car412.log').read_text(errors='replace'))
