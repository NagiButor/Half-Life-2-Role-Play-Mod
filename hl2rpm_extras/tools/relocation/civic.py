"""Shared painted plates, staircase geometry and distant City 27 skyline."""
from __future__ import annotations

from architecture import SKY, CLIP, fit, sides

IRON = "metal/metalwall074a"
STEEL = "metal/metalwall085a"
TIMBER = "wood/woodfloor005a"
RISER = "concrete/concretestair004a"
SLAB = "concrete/concretefloor039a"
INVISIBLE = "tools/toolsinvisible"
PLATES = "city27/rail/"
PROFILES = {"paper": (1024, 128), "arrivals": (512, 1024),
            "bank_c": (256, 256), "bank_b": (256, 256), "bank_seal": (256, 512), "bank_meals": (256, 512),
            "trams": (1024, 128), "tram_schedule": (1024, 512), "tram_stop": (1024, 256), "tram_end": (1024, 256),
            "gw_jobs": (512, 256), "timetable_out": (512, 1024), "timetable_back": (512, 1024),
            "chemist": (1024, 128), "rx_yard": (1024, 512), "extension": (512, 512), "circuit": (1024, 512), "works": (512, 512), "ledger": (1024, 256), "west": (1024, 256), "time": (1024, 512),
            **{f"platform{i}": (256, 256) for i in range(1, 5)}}


def enamel(m, name, origin, face, width, height, back=False, thickness=2):
    """origin is at the centre of the exposed face, signs extend back."""
    x, y, z = origin
    w, h = width/2, height/2
    if face in ("north", "south"):
        lo, hi = (y-thickness, y) if face == "north" else (y, y+thickness)
        a, b = (x-w, lo, z-h), (x+w, hi, z+h)
        other = "south" if face == "north" else "north"
    elif face in ("east", "west"):
        lo, hi = (x-thickness, x) if face == "east" else (x, x+thickness)
        a, b = (lo, y-w, z-h), (hi, y+w, z+h)
        other = "west" if face == "east" else "east"
    else:
        raise ValueError(face)
    tex = fit(PLATES+name, *PROFILES.get(name, (512, 128)))
    material = {face: tex}
    if back:
        material[other] = tex
    m.trim(a, b, sides(IRON, **material), 8)


def rail(m, axis, u0, u1, at, z, z2=None, posts=2, color=IRON, wood=True, *, shared_start=False):
    """Tubular guardrail. z and z2 are finished floor heights at the ends."""
    z2 = z if z2 is None else z2
    def point(u, v, h):
        return (u, v, h) if axis == "x" else (v, u, h)
    for off, size, mat in ((18, 2, color), (37, 3.5, TIMBER if wood else color)):
        m.girder(axis+"z", (u0, z+off), (u1, z2+off), at-size/2, at+size/2, size, mat)
    for i in range(int(shared_start), posts):
        u = u0+(u1-u0)*i/(posts-1)
        h = z+(z2-z)*i/(posts-1)
        m.trim(point(u-1.25, at-1.25, h-7), point(u+1.25, at+1.25, h+36), color)


def stair_finish(sheet, axis, nosing, run, top, centre, slab=SLAB):
    """Register a 512 x 128 HL2 stair atlas across each nosing.

    Rows 0..47 cover the tread. The lip at 48..55 wraps down onto the
    riser. Keep it on the leading edge even on a return flight. Leave
    the sides and underside plain.
    """
    from architecture import Surface
    forward = 1 if run > 0 else -1
    front = (("west", "east") if axis == "x" else ("south", "north"))[run < 0]
    cross = forward*(-1 if axis == "x" else 1)
    u = (256-cross*centre*4) % 512
    pitch = abs(run)/48
    tread = Surface(sheet, .25*forward, pitch*forward, u,
                    (48+forward*nosing/pitch) % 128, rotate=axis == "x")
    face = Surface(sheet, .25, .25, u, (48+top*4) % 128)
    return sides(slab, top=tread, **{front: face})


def stairs(m, axis, start, end, left, right, z0, z1, count, decking=SLAB, handrail=None, outer=False, *, overlap=6,
           square_ends=False, flush_stringer=False, riser=RISER, sheet=None):
    """Flight with a continuous stringer and player clip over the nosings."""
    if flush_stringer and not square_ends:
        raise ValueError("Flush stringers need a vertical end cut")
    if count < 2 or z0 >= z1 or (z1-z0)/count > 8 or abs(end-start)/count < 10:
        raise ValueError("Unsafe stair dimensions")
    def point(u, v, h):
        return (u, v, h) if axis == "x" else (v, u, h)
    rise = (z1-z0)/count
    run = (end-start)/count
    for i in range(count):
        a, b = sorted((start+i*run, start+(i+1)*run))
        z = z0+i*rise
        surfaces = (stair_finish(sheet, axis, start+i*run, run, z+rise, (left+right)/2, decking)
                    if sheet else sides(riser, top=decking))
        m.trim(point(a, left, z-overlap), point(b, right, z+rise), surfaces, 8)
    plane = axis + "z"
    m.detail.append(m.prism(plane, [(start, z0-15), (end, z1-15),
                                    (end, z1-6), (start, z0-6)], left, right, STEEL))
    offset = 2 if square_ends else int(outer)
    for v in (left-offset, right+offset):
        if square_ends:
            # End a stringer against a masonry landing with a vertical
            # cut. Keeping both arrises on the stair grid also prevents
            # hairline BSP cuts at the nosings of a long iron flight.
            # At a half-unit rise six treads give integral end cuts.
            # Keep the flange flush with the lower corner of each riser
            # instead of shaving a diagonal sliver off every tread.
            fractional = not rise.is_integer()
            length = 6 if fractional else 5
            # The public return is open to both landings. A raised lip
            # here would leave the end sticking up through the floor.
            cap = 0 if fractional or flush_stringer else 5
            for i in range(0, count, length):
                j = min(count, i+length)
                a, h = start+run*i, z0+rise*i
                b, k = start+run*j, z0+rise*j
                line = [(a, h-6), (b, k-6), (b, k+cap), (a, h+cap)]
                m.detail.append(m.prism(plane, line, v-2, v+2, IRON))
        else:
            m.girder(plane, (start, z0), (end, z1), v-2, v+2, 11, IRON)
    # A ramp from the first nosing to the last avoids a bumpy camera.
    clip = [(start, z0-2), (end-run, z1-2), (end-run, z1), (start, z0+rise)]
    m.detail.append(m.prism(plane, clip, left, right, CLIP))
    if handrail is not None:
        rail(m, axis, start, end, handrail, z0+4, z1+4, 4, wood=not outer)
    m.finish()


def skyline(m, city_east=0, city_north=0, floor=0):
    """A consistent 1:16 view of the rail quarter across outdoor cells.

    The real station occupies the origin. The industrial district sits
    beyond the rail bridge to the north, flats are east of the terminal,
    and the tram square runs past lower offices to the south.
    """
    a, b, c = 4096, 0, -2048
    def xyz(x, y, z):
        return a+x, b+y, c+z
    def wall(p, q):
        m.structural(xyz(*p), xyz(*q), SKY, 64)
    wall((-736, -664, -24), (736, 720, -16))
    wall((-736, -664, 272), (736, 720, 280))
    for u0, u1 in ((-736, -728), (728, 736)):
        wall((u0, -664, -16), (u1, 720, 272))
    for v0, v1 in ((-664, -656), (712, 720)):
        wall((-728, v0, -16), (728, v1, 272))
    m.entity("sky_camera", xyz(city_east/16, city_north/16, floor/16),
             scale=16, fogenable=1, fogblend=1, angles="0 145 0",
             fogcolor="150 172 192", fogcolor2="203 209 202",
             fogstart=1580, fogend=10950, fogmaxdensity=.88, use_angles=1)
    # These scenery models were authored at skybox scale. Full-size
    # props always go in the playable level, never in this cluster.
    for model, x, y, z, yaw in (
        ("row_industrial_cluster", -49, 470, -7, 180),
        ("row_res_2", -21, 252, 0, 0),
        ("row_corner_1", -204, 273, -3, 180),
        ("row_corner_2", 165, 245, -1, 90),
        ("project_building01_skybox", 206, 364, -9, 158),
        ("project_building03_skybox", -232, 414, -3, 90),
        ("row_upscale", -55, -315, 0, 180),
        ("row_corner_1", 148, -352, 0, 0),
        ("row_res_2", 277, 78, 0, -90),
        ("row_res_2", -248, 73, 1, 90),
        ("long_building001a", -410, 116, 60, 180),
    ):
        # The back row in the square skyline is now full-scale
        # playable canal frontage. Show the next block behind it.
        if city_north < -5000 and y in (-315, -352):
            y -= 241
        m.prop("props_buildings/"+model, xyz(x, y, z), yaw, solid=0,
               disableshadows=1, disableselfshadowing=1)
    # The broadcast mast is a fixed bearing across the station quarter.
    # Its base remains beyond the tenements, visible from both cells.
    m.prop("props_radiostation/radio_antenna01_skybox", xyz(-152, -491, 1),
           128, solid=0, disableshadows=1, disableselfshadowing=1)
    for y in (-160, -109, -51):
        m.prop("props_buildings/row_res_2", xyz(242, y, -5), -90, solid=0,
               disableshadows=1, disableselfshadowing=1)
    for u in (-1, 1):
        x0, x1 = sorted((150*u, 310*u))
        m.structural(xyz(x0, -130, 11), xyz(x1, -111, 14), SLAB, 32)
        for y in (-130, -112):
            m.trim(xyz(x0, y, 14), xyz(x1, y+1, 17), IRON)
        for x in range(x0+32, x1, 40):
            m.trim(xyz(x, -125, -15), xyz(x+4, -116, 11), SLAB)
    m.finish()
