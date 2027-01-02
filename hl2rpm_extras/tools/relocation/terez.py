"""The old Terez road and its two service ends.

The east viaduct has been taken over as a vehicle checkpoint. Westbound
traffic had to turn back beside the recovery truck. Both approaches are
visible from platform level as well as from the two pedestrian stairs.
"""
from architecture import CLIP, fit, sides
from civic import enamel
from facades import Elevation
from railway import BASE, BRICK, CONC, IRON, NAVY, PUBLIC, STEEL, WARM, ZINC

CP = "props_combine/combine_"
CAR = "props_vehicles/"
CITY = "props_c17/"


def control(m, h):
    t = m.trim
    # A vehicle barrier with one service hatch facing the traffic.
    # Turn the mounting plate outwards so the inspection lane stays clear.
    m.prop(CP+"booth_short01a", (1826, 347, h+21), 180)
    for y in (157, 221):
        m.prop(CP+"barricade_tall01a", (1826, y, h+21), 180)
    for y in (263, 419):
        t((1793, y-7, h), (1838, y+7, h+151), NAVY)
        t((1783, y-11, h+124), (1853, y+11, h+158), IRON)
    # Scan housing and the narrow blue access display over the passage
    # head. The inset civil notice remains readable at eye level.
    t((1779, 115, h+149), (1856, 437, h+173), NAVY)
    t((1771, 121, h+155), (1780, 430, h+170), STEEL)
    t((1744, 248, h+166), (1847, 305, h+214), IRON)
    t((1736, 251, h+169), (1747, 302, h+210),
      sides(NAVY, west=fit("props/combine_display01b", 256, 256)))
    t((1757, 295, h+19), (1765, 367, h+55),
      sides(STEEL, west=fit("props/signcheckpoint001b", 256, 128)))
    t((1764, 311, h+23), (1793, 349, h+48), IRON)
    m.prop(CP+"light001a", (1812, 393, h+173), 181, solid=0)
    m.lamp((1726, 352, h+146), PUBLIC, 162, 314)
    # A pole and receiver aerial interrupt the silhouette of the post.
    for core, dh, radius, texture in ((0, 288, 5, IRON), (258, 390, 2, STEEL),
                                      (233, 256, 9, STEEL), (198, 225, 11, NAVY)):
        t((1840-radius, 131-radius, h+core), (1840+radius, 131+radius, h+dh), texture)
    for z in (311, 376):
        t((1838, 108, h+z), (1842, 155, h+z+3), IRON)
    m.prop("props_wasteland/speakercluster01a", (1821, 131, h+205), 180, solid=0)
    # Nominal collision on the stock pieces leaves climbable slots at
    # the junction between the roof and the parapet.
    t((1812, 111, h), (1841, 441, h+451), CLIP)
    # The white line is inlaid in the wearing course (square.bridge).
    m.prop(CITY+"concrete_barrier001a", (1576, 217, h), 349, skin=1)
    m.prop(CITY+"concrete_barrier001a", (1440, 348, h), 15, skin=1)
    # Nose points towards the booth. Deliberately leave the vehicle
    # access beyond it open, with a graded continuation in the 3D sky.
    m.prop(CAR+"apc001", (2093, 305, h+47), 270, solid=0, kind="dynamic_override")
    m.finish()


def ramp(m, h):
    t = m.trim
    # The western end became a fenced recovery yard. The tow truck
    # faces a car which stopped against the kerb.
    m.prop(CAR+"truck003a", (-2134, 335, h+57), 174)
    m.prop(CAR+"car004b", (-1871, 301, h+22), 25)
    m.prop(CAR+"car002b", (-2201, 178, h+21), 352)
    m.prop(CITY+"concrete_barrier001a", (-1511, 190, h), 14, skin=1)
    m.prop(CITY+"concrete_barrier001a", (-1519, 302, h), 354, skin=1)
    # A second row of chain link above the cracked motorway barrier.
    # The short end posts bear on the concrete cap. Terminate the run
    # between the two side kerbs so the guardrail feet can stay intact.
    t((-1683, 135, h), (-1653, 417, h+39), BASE)
    t((-1687, 135, h+39), (-1649, 417, h+46), CONC)
    for y in (139, 230, 322, 413):
        t((-1678, y-4, h+46), (-1663, y+4, h+164), STEEL)
    for a, c in ((143, 226), (234, 318), (326, 409)):
        t((-1673, a, h+46), (-1668, c, h+146), "metal/metalfence007a")
        for z in (55, 141):
            t((-1668, a, h+z), (-1664, c, h+z+6), STEEL)
    t((-1676, 112, h), (-1664, 437, h+270), CLIP)
    t((-1662, 244, h+71), (-1656, 304, h+131),
      sides(IRON, east=fit("props/signstreet001a", 128, 128)))
    for y in (253, 301):
        t((-1668, y-3, h+69), (-1661, y+3, h+141), IRON)
    # Municipal crossing lights were switched off with the trams.
    t((-1622, 402, h), (-1613, 411, h+211), IRON)
    t((-1622, 163, h+200), (-1614, 411, h+209), STEEL)
    m.girder("yz", (319, h+203), (407, h+175), -1620, -1616, 4, IRON)
    for y in (195, 348):
        t((-1621, y-2, h+177), (-1615, y+3, h+201), STEEL)
        m.prop(CITY+"traffic_light001a", (-1611, y, h+171), solid=0)
    m.finish()
