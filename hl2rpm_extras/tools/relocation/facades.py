"""Street elevations for City 27. Coordinates are in Hammer units.

Use one structural mass per occupied frontage. Cornices, alternating
window surrounds, lintels and rainwater goods share its local grid.
The street face is v=0 and positive v projects towards a pedestrian.
"""
from __future__ import annotations

from architecture import CARDINAL, ND, Surface, fit, sides
from civic import enamel
from railway import ASHLAR, BASE, BRICK, CORNICE, IRON, LIME, RUBBLE, STEEL, STONE

BT = "building_template/building_template"
PITCH = "metal/metalroof006a"
SEAM = "metal/metalroof002a"
TIN = "metal/metalroof008a"
COPPER = "metal/metalroof003a"
PARAPET = "brick/brickwall036a"


# wall, raised ground floor, street door, first, middle,
# attic (half storey), roof, trim
FAMILIES = {
    "mustard": ("005a", "005c", "005h", "005b", "005d", "005e", PITCH, STONE),
    "limestone": ("002a", "002c", "002e", "002b", "002l", "002d", TIN, ASHLAR),
    "apricot": ("012a", "012g", "012l", "012b", "012c", "012f", SEAM, LIME),
    "ministry": ("004a", "004c", "002e", "004d", "004b", "004e", PITCH, LIME),
    "office": ("014a", "014l", "014i", "014b", "014n", "014h", TIN, STONE),
}


def bay(code, w=512, h=512, nx=1):
    return fit(BT+code, w, h, repeats=nx)


class Elevation:
    """u increases to the viewer's right. v points out of the wall."""
    def __init__(self, m, origin, direction):
        self.m, self.xyz, self.face = m, origin, direction
        self.x, self.y = ((1, 0), (0, 1), (-1, 0), (0, -1))[CARDINAL.index(direction)]

    def p(self, u, v, z):
        x, y, h = self.xyz
        return x+self.x*v-self.y*u, y+self.y*v+self.x*u, h+z

    def front(self, tex, others=ND):
        return sides(others, **{self.face: tex})

    def band(self, start, end, back, front, a, b, mat, lm=16, *, world=False):
        if start >= end or back >= front or a >= b:
            raise ValueError((start, end, back, front, a, b))
        edge = self.p(start, back, a), self.p(end, front, b)
        fn = self.m.structural if world else self.m.trim
        fn(tuple(map(min, *edge)), tuple(map(max, *edge)), mat, lm)

    def dado(self, bottom, top):
        """Place the cut stone course relative to the sill, also on returns.

        The 512-square sheet has a moulding near row 300 and a black
        weathered toe. A repeating world projection puts the toe halfway
        up a pier wherever the pavement drops below Z=0. Leave the last
        84 texels to the separate rubble base. The UVs in the horizontal
        plane stay at the same scale as neighbouring masonry.
        """
        if not 0 < top-bottom <= 128:
            raise ValueError("use unbanded stone above a single storey")
        scale = max(.25, (top-bottom)/416)
        offset = (428+(self.xyz[2]+bottom)/scale) % 512
        return sides(Surface(ASHLAR, v=scale, sy=offset), top=STONE, bottom=STONE)

    def sign(self, name, u, v, z, width, height, d=3):
        enamel(self.m, name, self.p(u, v, z), self.face, width, height, thickness=d)

    def pitch(self, u0, u1, v0, v1, z, height, inset, material=PITCH, *, end=None, top=TIN):
        """Hipped roof, including a real ridge and a continuous roof edge."""
        shrink = inset if end is None else end
        if 2*shrink >= u1-u0 or 2*inset >= v1-v0 or height <= 0:
            raise ValueError("roof crosses its ridge")
        def rim(u, v, dz):
            return [self.p(x, y, z+dz) for x, y in
                    ((u0+u, v0+v), (u1-u, v0+v), (u1-u, v1-v), (u0+u, v1-v))]
        base, crown = rim(0, 0, 0), rim(shrink, inset, height)
        faces = [base, crown] + [[base[i-1], base[i], crown[i], crown[i-1]] for i in range(4)]
        mat = Surface(material, .25, .25, align=True)
        self.m.detail.append(self.m.polyhedron(faces, [ND, top]+[mat]*4, 32))

    def stack(self, u, v, z, width=28, length=38, height=94):
        """Chimney group with a cap and a dark flue."""
        b = self.band
        l, r, f, t = u-width/2, u+width/2, v-length/2, v+length/2
        b(l, r, f, t, z, z+height-8, BRICK, 32)
        b(l-4, r+4, f-4, t+4, z+height-8, z+height, STONE, 32)
        b(l+3, r-3, f+3, t-3, z+height, z+height+3, IRON, 32)

    def plinth(self, width, depth, height, wall, side=None):
        self.band(0, width, -depth, 0, 0, height,
                  self.front(wall, side or wall), 32, world=True)

    def pipes(self, u, top):
        self.band(u-3, u+3, 11, 17, 4, top, STEEL, 32)
        for z in range(31, top-7, 165):
            self.band(u-4, u+4, 0, 19, z, z+5, IRON, 32)
        self.band(u-4, u+4, 10, 20, 6, 64, IRON)

    def rainwater(self, u, eave):
        """Round stock pipe, with the shoe draining onto the pavement.

        The pipe runs from the top of each section towards local -Z.
        Its attachment plane is local Y=0, 4.25 HU behind the centre.
        Keep the continuous shaft clear of the projecting string courses.
        """
        height = eave+84
        count = height//128
        yaw = (CARDINAL.index(self.face)+1)*90 % 360
        while count:
            step = 256 if count > 1 else 128
            self.m.prop(f"props_rooftop/gutter_pipe_{step}", self.p(u, 18, height),
                        yaw, solid=0)
            # Fixing shoes connect to the wall at the pipe clips.
            self.band(u-2, u+2, 2, 20, height-6, height-3, IRON, 16)
            height -= step
            count -= step//128
        self.band(u-2, u+2, 2, 20, height+4, height+7, IRON, 16)
        if height > 16:
            self.m.prop("props_rooftop/gutter_drain001", self.p(u, 18, height), yaw, solid=0)

    def balcony(self, centre, floor, width=125, *, facing=0):
        lo, hi = centre-width/2, centre+width/2
        self.band(lo, hi, 0, 40, floor-8, floor, LIME)
        self.band(lo-1, hi+1, 38, 42, floor, floor+36,
                  self.front(Surface("metal/metalfence007a", .14, .14)))
        self.band(lo-3, hi+3, 36, 43, floor+34, floor+39, STEEL)
        for x in (lo, hi):
            self.band(x-2, x+2, 0, 38, floor+34, floor+39, STEEL)
            self.band(x-2, x+2, 36, 42, floor, floor+36, IRON)
        # The balcony bears inside the corner pier. A tapered stone shoe
        # rests against the finished facing, clear of the next window.
        for u in (lo+12, hi-12):
            cross = [(facing, floor-32), (10, floor-32), (26, floor-14),
                     (26, floor-8), (facing, floor-8)]
            idx = 0 if self.x else 1
            profile = [(self.p(u, v, z)[idx], self.xyz[2]+z) for v, z in cross]
            mid = self.p(u, 0, 0)[1-idx]
            self.m.detail.append(self.m.prism("xz" if self.x else "yz", profile,
                                              mid-6, mid+6, STONE))

    def tenement(self, code, bays, floors, *, door=1, depth=256, bay_width=152, balcony=(), smoke=(),
                 shop_from=None, drain=None, sealed_door=False):
        """One plot with a unique stair, service frontage and street number.

        The VMTs here are Valve's matched component sets, each has its
        own sill and cornice height. Preserve a single light direction.
        """
        wall, foot, entrance, noble, windows, attic, roof, trim = FAMILIES[code]
        if not 0 <= door < bays or floors < 2 or bays < 2:
            raise ValueError("invalid street plot")
        pitch = bay_width
        w, h = bays*pitch, 160+138*(floors-1)
        b = self.band
        self.plinth(w, depth, h+82, BT+wall)
        b(-3, w+3, -3, 12, 145, 156, trim)
        b(-4, w+4, -3, 17, 156, 161, STONE)
        b(-4, w+4, -3, 15, h, h+7, trim)
        b(-8, w+8, -3, 18, h+72, h+80, trim)
        b(-9, w+9, -5, 24, h+80, h+87, STONE)
        b(-11, w+11, -7, 26, h+87, h+91, STEEL)
        for i in range(bays):
            lo, hi = i*pitch, (i+1)*pitch
            l, r = lo+7, hi-7
            if shop_from is None or i < shop_from:
                if i == door:
                    # The labour office has been sealed behind a steel plate.
                    # Preserve the head moulding above the newer reader.
                    panel = "metal/metalcombine001" if sealed_door else bay(entrance)
                    b(l, r, 0, 4, 0, 145, self.front(panel, BT+wall))
                    b(l-5, r+5, 0, 22, 119, 124, trim)
                    b(l-4, r+4, 0, 27, 124, 128, STEEL)
                    for x in (l+9, r-9):
                        b(x-3, x+3, 0, 18, 111 if sealed_door else 106, 119, IRON)
                    b(l-2, r+2, 0, 26, 0, 5, ASHLAR)
                else:
                    # The two former postal windows have their own reveals
                    # and sashes. Leave plain stone behind their arches.
                    lower = wall if sealed_door and abs(i-door) == 1 else foot
                    b(lo, hi, 0, 4, 0, 145, self.front(bay(lower), BT+wall))
                    b(lo, hi, 4, 10, 0, 23, RUBBLE)
                    b(lo, hi, 4, 12, 23, 28, trim)
            # Stepped plaster resists a strong directional sun without
            # asking a distant baked window texture to do all the work.
            for level in range(1, floors):
                base = 160+138*(level-1)
                mat = noble if level == 1 else windows
                if code == "limestone" and i in smoke and level >= floors-2:
                    mat = "002m"
                if code == "apricot" and i in balcony:
                    mat = "012e"
                b(lo, hi, 0, 4, base, base+138, self.front(bay(mat), BT+wall), 24)
                if i in balcony and level < 3:
                    self.balcony((lo+hi)/2, base+3, facing=4)
                if level == 1 and i not in balcony:
                    b(l, r, 3, 9, base+23, base+27, trim)
            b(lo, hi, 0, 4, h+7, h+72, self.front(bay(attic, h=256), BT+wall), 32)
        for u in (7, w-7):
            # Finish at the arris. A one-unit reveal between two
            # independent dressings reads as a crack from the street.
            a, c = (0, 13) if u == 7 else (w-13, w)
            b(a, c, 0, 11, 28, 145, ASHLAR)
            b(a, c, 0, 9, 161, h-6, BT+wall)
            b(u-9, u+9, 0, 14, h-6, h, trim)
        if drain is not None:
            self.rainwater(drain, h)
        else:
            self.pipes(w-19, h+87)
        slope = min(112, depth//2-9)
        self.pitch(-10, w+10, -depth-7, 24, h+91, slope*.82, slope, roof)
        for slot in smoke:
            self.stack((slot+.5)*pitch, -depth/2, h+95, width=42, height=slope+62)
        self.m.finish()

    def stair_return(self, span, floors, code, *, blind=False, depth=None, southern=False, bays=1):
        """One exposed bay between the street line and a setback.

        When the street runs north of the plot the outside arris is at
        u=0 on a west face, u=span on an east face. Reverse this for
        the houses on the northern side of the station square.
        """
        if self.face not in ("east", "west") or span < 112:
            raise ValueError("street return must fit a stair bay")
        if depth is not None and (depth-span < 224 or floors < 5):
            raise ValueError("the two rear bays must clear the service roof")
        wall, foot, _, noble, windows, attic, _, trim = FAMILIES[code]
        outside = (self.face == "west") != southern
        if bays not in (1, 2) or span < 112*bays:
            raise ValueError("stair return too narrow")
        h = 160+138*(floors-1)
        b = self.band

        def nose(back, front, end, projection, lo, hi, finish):
            # Cut the exposed return through 45 degrees. The front band
            # ends exactly at 'end' and this profile fills the outside
            # corner without leaving two strips of bare wall between.
            bevel = min(4, projection-end-1)
            shape = [(back, end), (back, projection), (front-bevel, projection),
                     (front, projection-bevel), (front, end)]
            rim = [self.p(-t if outside else span+t, v, 0)[:2] for t, v in shape]
            z = self.xyz[2]
            self.m.detail.append(self.m.prism("xy", rim, z+lo, z+hi, finish, 16))

        def turn(joint, projection, lo, hi, finish, end=0):
            length = depth if depth and lo >= h else span-4
            a, c = (joint, length) if outside else (span-length, span-joint)
            b(a, c, 0, projection, lo, hi, finish, 24)
            nose(-joint, projection, end, projection, lo, hi, finish)

        # The basement and sill share the street datum. The back of the
        # stair by the old chemist has a blind foot for a notice case.
        if not blind:
            b(5, span-5, 0, 4, 0, 145, self.front(bay(foot, nx=bays), BT+wall))
        turn(0, 10, 0, 23, RUBBLE)
        turn(0, 12, 23, 28, trim)
        turn(3, 12, 145, 156, trim, 3)
        turn(3, 17, 156, 161, STONE, 4)
        turn(3, 15, h, h+7, trim, 4)
        turn(3, 18, h+72, h+80, trim, 8)
        turn(5, 24, h+80, h+87, STONE, 9)
        turn(7, 26, h+87, h+91, STEEL, 11)
        for level in range(1, floors):
            z = 160+138*(level-1)
            b(5, span-5, 0, 4, z, z+138,
              self.front(bay(noble if level == 1 else windows, nx=bays), BT+wall), 24)
            if level == 1:
                b(12, span-12, 4, 9, z+23, z+27, trim)
        b(5, span-5, 0, 4, h+7, h+72, self.front(bay(attic, h=256, nx=bays), BT+wall), 32)
        if depth:
            # Above the substation roof the whole gable, including the
            # back rooms, is visible from below. Keep lower courses blind
            # behind the flashing. A 5th-floor window clears the ridge.
            tail = depth-span
            for j in range(2):
                edge = span if outside else -tail
                a, c = edge+j*tail//2+4, edge+(j+1)*tail//2-4
                b(a, c, 0, 4, h-138, h, self.front(bay(windows), BT+wall), 32)
                b(a, c, 0, 4, h+7, h+72, self.front(bay(attic, h=256), BT+wall), 32)
        nose(-12, 11, 0, 10, 28, 145, ASHLAR)
        nose(-12, 9, 0, 9, 161, h-6, BT+wall)
        pier = 7 if outside else span-7
        b(pier-7, pier+7, 0, 14, h-6, h, trim)
        nose(0, 14, 2, 14, h-6, h, trim)
        # The east corner already drains through the lower yellow house.
        if southern:
            self.rainwater(span-17 if outside else 17, h)
        elif outside:
            self.pipes(span-17, h+87)
        self.m.finish()
