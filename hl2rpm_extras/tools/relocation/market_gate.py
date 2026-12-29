"""The line was cut here first. Civil Protection occupies the old level crossing."""
from architecture import Surface, fit, out, sides
from facades import BT, Elevation
from railway import ASHLAR, BASE, BRICK, IRON, LIME, PUBLIC, RUBBLE, STEEL, STONE, WHITE

ALIEN = "metal/metalcombine001"
ARMOUR = "metal/metalcombine002"
COMBINE = "props_combine/"


def inspection_lights(m):
    # Steel outriggers on the pivot housings, above the moving leaves.
    # Light the passenger queue more strongly than the sealed lane. From
    # the tram stop the camera LED must read separately from both lamps.
    t = m.trim
    for x, y, half, foot in ((1946, -1013, 18, 120), (1922, -1498, 29, 126)):
        t((x-half-6, y-half, foot-8), (2042, y+half, foot), ARMOUR, 16)
        t((x-half-7, y-half-1, foot-8), (x-half+4, y+half+1, foot-3), ALIEN, 16)
        for edge in (y-half+5, y+half-5):
            m.girder("xz", (x+9, foot-11), (2044, foot-65), edge-3, edge+3, 9, ARMOUR)
        t((2032, y-half, foot-73), (2045, y+half, foot-56), ALIEN)
    # The two stock models have different pivots, at 3 and 20 units
    # above the soles of their feet respectively.
    m.prop(COMBINE+"combine_light001a", (1946, -1013, 123), 12, solid=0)
    m.prop(COMBINE+"combine_light001b", (1922, -1498, 146), -13, solid=0)
    blue = (160, 210, 242)
    m.lamp((1892, -1027, 125), blue, 78, 253)
    m.lamp((1847, -1474, 121), blue, 89, 265)
    # The VRAD pool on the masonry is the fill. Aim the live cones
    # inwards along the two armoured leaves, away from the flats.
    m.mixed_lights = True
    for side, at, aim, strength, fill, radius, inner, outer in (
            ("line", (1840, -1032, 139), "48 -37 0", 173, 51, 340, 74, 117),
            ("booth", (1822, -1451, 144), "51 38 0", 180, 54, 333, 75, 111)):
        m.entity("light_deferred", at, targetname="sq_inspection_"+side,
                 angles=aim, light_type=1, spawnflags=3, autoshadow=1,
                 diffuse=f"164 207 245 {strength}", ambient=f"162 209 247 {fill}",
                 radius=radius, power=2, spot_cone_inner=inner, spot_cone_outer=outer,
                 vis_dist=940, vis_range=360, shadow_dist=780, shadow_range=192)
    m.entity("light_spot", (1895, -1033, 141), angles="0 192 0", pitch=-31,
             _inner_cone=17, _cone=40, _exponent=1,
             _light="167 211 241 535", _lightHDR="-1 -1 -1 1", _lightscaleHDR=1,
             _quadratic_attn=1, _linear_attn=0, _constant_attn=0, _distance=597)


def throat(m, lane):
    """A piece of the inner wall has sheared through the Market route."""
    # Old track disappears on the other side of the guard house. The
    # concrete abutment seals the last narrow gap to the back of the line.
    b, t = m.structural, m.trim
    b((2122, -1580, lane), (2234, -952, 233), ALIEN, 32)
    m.prop(COMBINE+"combineinnerwallcluster1024_001a", (2192, -1172, 461), 180)
    # Steel fins alone would leave the sky visible down to street level.
    # Slide the backing shutters behind the ribs in four sections,
    # keeping the staggered upper jaw visible against the skyline.
    for i in range(4):
        m.prop(COMBINE+"combineinnerwall001c", (2192, -1548+i*250, 458-(i%2)*52),
               180, solid=0)
    for height in (327, 620):
        t((2178, -1666, height), (2230, -682, height+19), ARMOUR, 32)
    # Pivot housings, set on concrete sills. The barrier has been pushed
    # up against the first tenement and breaks across the tram tracks.
    for y, h in ((-997, 330), (-1496, 253)):
        b((2038, y-39, lane), (2162, y+39, h), ARMOUR, 32)
        t((2029, y-44, lane), (2151, y+44, lane+47), BASE)
        t((2037, y-43, h-26), (2136, y+43, h-4), IRON)
        m.girder("xz", (1928, lane+20), (2049, h-32), y-21, y+21, 41, ARMOUR)
        m.girder("xz", (1911, lane+8), (2032, h-45), y-12, y+12, 9, ALIEN)
    inspection_lights(m)
    # West-facing booth. One paired barrier spans each former traffic lane.
    m.prop(COMBINE+"combine_booth_med01a", (1948, -1360, lane+5), 180)
    for slot, model in ((-1040, "02b"), (-1168, "02a")):
        m.prop(COMBINE+"combine_barricade_med"+model, (1948, slot, lane), 180)
    m.prop(COMBINE+"combine_barricade_med01a", (1948, -1520, lane+6), 180)
    # Concrete footings are still visible through the slit over the obstacle.
    b((1952, -1568, lane), (2003, -1509, 98), ALIEN)
    t((1918, -1567, lane), (2009, -1541, 43), BASE)
    # The cabling has been cut at the last transverse span. A lighter
    # steel jib holds a tracking eye just outside the guard's blind spot.
    b((1893, -1261, lane), (1913, -1239, 169), ARMOUR)
    t((1889, -1264, lane), (1916, -1236, 7), ALIEN)
    t((1772, -1261, 156), (1916, -1239, 170), ARMOUR)
    t((1768, -1264, 154), (1791, -1236, 175), ALIEN)
    m.girder("xz", (1901, 84), (1834, 162), -1256, -1244, 11, ALIEN)
    # Offset the sides of the bracket so it reads in silhouette on
    # the approach from the boarding house.
    for y in (-1263, -1240):
        m.girder("xz", (1894, 116), (1813, 160), y, y+3, 9, ALIEN)
        t((1781, y-1, 157), (1853, y+3, 162), STEEL)
        t((1816, y-1, 156), (1822, y+3, 170), IRON)
    t((1878, -1267, 151), (1904, -1233, 174), ALIEN)
    t((1772, -1258, 150), (1792, -1242, 155), STEEL)
    m.entity("npc_combine_camera", (1796, -1250, 148), targetname="sq_market_eye",
             angles="0 180 0", spawnflags=32, checkpoint=1, innerradius=354, outerradius=719,
             events=[out("OnPhotographPlayer", "tr_shutter"),
                     out("OnDamaged", "tr_ruin", times=1)])
    # This camera fires OnDamaged only for the shot that destroys it.
    # No story signal is sent just for stepping into the field of view.
    m.entity("rpm_signal", (1780, -1282, 145), targetname="tr_shutter")
    m.entity("rpm_signal", (1780, -1282, 121), targetname="tr_ruin")
    # The waiting line spans one track. Leave both rails exposed.
    for lo, hi in ((-1110, -1089), (-1079, -1027), (-1017, -995)):
        t((1558, lo, lane+1), (1567, hi, lane+1.25), sides(top=WHITE))
    for y in (-1110, -1002):
        t((1567, y, lane+1), (1627, y+7, lane+1.25), sides(top=WHITE))
    # Chicane towards the checkpoint. The remaining path is visible in
    # both directions around the breach in the old pavement.
    m.prop("props_c17/concrete_barrier001a", (1673, -1061, lane+1), 7, skin=1)
    m.prop("props_c17/concrete_barrier001a", (1726, -1428, lane+6), -17, skin=1)
    m.entity("infodecal", (1674, -1188, lane+1), texture="decals/decalstain008a")
    m.entity("infodecal", (1817, -1514, lane+6), texture="decals/trashdecal02a")
    m.entity("infodecal", (1894, -976, lane+50), texture="decals/decalstain001a")
    m.lamp((1850, -1340, 85), PUBLIC, 40, 182)
    for x, y in ((1617, -1226), (1743, -1172), (1813, -1047),
                 (1591, -1320), (1792, -1325), (1852, -1466)):
        m.node(x, y, lane+12)
    m.finish()


def tramway_returns(m, lane):
    # Match the former corner flats facing the shed and occupation wall.
    # The lower half of each blank fire wall shows the brick of the court.
    e = Elevation(m, (1822, -976, lane), "south")
    b = e.band
    b(-3, 311, -2, 8, 0, 34, RUBBLE)
    b(-3, 308, -2, 8, 201, 208, LIME)
    b(-4, 311, -2, 13, 251, 262, STONE)
    for i, u in enumerate((44, 126)):
        b(u-32, u+32, 0, 5, 67, 178, e.front(fit("brick/brickwall031b")))
        b(u-32, u+32, 5, 8, 67, 172, Surface("metal/metalwall001c", .14, .17, i*67, 5))
        m.girder("xz", (1822+u-29, lane+80), (1822+u+29, lane+153), -989, -984, 5, STEEL)
    for u in (2, 87, 168):
        b(u-6, u+6, -2, 11, 25, 254, BRICK)
    for u in (8, 151):
        for j in range(3):
            low = 304+j*138
            b(u, u+129, -5, 4, low, low+138, e.front(fit(BT+"005d")))
            b(u+13, u+115, 4, 10, low+20, low+24, LIME)
    b(-4, 370, -6, 18, 718, 731, ASHLAR)
    m.finish()
