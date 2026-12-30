"""Joinery of the former municipal baths on the station bank.

The front is local -Y. A unit spans 184 Hammer units from axis to axis.
Heights are measured off the footpath and shared with the masonry in
nine.py. The mesh sits 7 units out from the face of the structural wall.
"""
from math import cos, sin, pi

from mathutils import Vector

X, Y, Z = Vector((1,0,0)), Vector((0,1,0)), Vector((0,0,1))
LIME, WOOD, GLASS = "limewash", "joinery", "bath_glass"
IRON, SEAL, CAP = "oxidised", "enamel", "zinc"
RED = "rose_plaster"


def rect(w,d):
    return [(-w*.5,-d*.5),(w*.5,-d*.5),(w*.5,d*.5),(-w*.5,d*.5)]


def stamp(m, profile, back, front, mat, uv=None):
    """Pressed sheet or stone. Keep the front UV in elevation, including
    the field under the curve. A fitted arch cannot use perimeter UVs.
    """
    m.skin([[Vector((x,y,z)) for x,z in profile] for y in (back,front)],mat)
    if uv is not None:
        m.charts[-1] = (mat,[uv(x,z) for x,z in profile])


def half_round(radius,height,spring,n):
    return [(radius*cos(t),spring+height*sin(t))
            for t in (pi*j/n for j in range(n+1))]


def eyebrow(m):
    k = m.lod
    n = (28,16,10)[k]
    m.section("attic above the bath doors")
    def cornice(x):
        return 392+50*(.5+.5*cos(pi*min(abs(x)/80,1)))**1.63
    points = [(x,cornice(x)) for x in (92-184*i/n for i in range(n+1))]
    stamp(m,[(-92,377),(92,377),*points],4.3,-1,RED,lambda x,z: (x/131,1-(z-377)/128))
    def run(y,dz):
        return [(x,y,z+dz) for x,z in points]
    m.sweep(run(-2.35,0), rect(14,11), Y,LIME)
    if k < 2:
        m.sweep(run(-4.28,-8),rect(6.2,4.32),Y,LIME)
    m.sweep(run(-3.7,7), rect(19,3.55),Y,CAP)
    if not k:
        m.sweep(run(-10.4,3.3),rect(3.5,4.62),Y,LIME)
    m.section("oval loft vent")
    eye = [(25*cos(t),404+14*sin(t)) for t in (2*pi*i/n for i in range(n))]
    stamp(m,eye,-.68,-2.12,GLASS,lambda x,z:(.05+.90*(x+25)/50,.29-(z-404)/69))
    m.sweep([(x,-5,z) for x,z in eye],rect(8,4),Y,LIME,closed=True)
    if k < 2:
        for x in (-12,0,12):
            m.box((x,-3.25,404),(2.5,2.7,26 if x==0 else 23),WOOD)
        m.box((0,-3.27,404),(48,2.5,1.87),WOOD)
        if not k:
            m.sweep([(x*1.076,-7,404+(z-404)*1.14) for x,z in eye[:1+n//2]],
                    rect(7,3.24),Y,LIME)


def lantern(m):
    # Top light over three vertically pivoted casements. Keep the
    # glazing opaque to avoid sorting against the background windows.
    k = m.lod
    n = (28,16,10)[k]
    m.section("fanlight and sashes")
    arch = half_round(54,53,289,n)
    stamp(m,[(-54,211),(54,211),*arch],2.21,-2.16,GLASS,
          lambda x,z: (.011+.978*(x+54)/108,.992-.984*(z-211)/131))
    architrave = [(x,-5.92,z) for x,z in [(54,212),*arch,(-54,212)]]
    m.sweep(architrave,rect(13.10,6.87),Y,LIME)
    m.box((0,-6.9,209),(117,17,7),LIME,.93)
    if k < 2:
        bead = [(x,-5.87,z) for x,z in [(49.5,213),*half_round(49.5,48,289,n),(-49.5,213)]]
        m.sweep(bead,rect(6.62,3.7),Y,WOOD)
        if not k:
            m.sweep([(x,-12,z) for x,z in half_round(56.84,55.84,289,n)],rect(4.53,4),
                    Y,LIME)
            for x in (-54,54):
                m.box((x,-6,286),(12,18.85,5),LIME,.65)
    for x in (-18,18):
        m.box((x,-4.64,274.8),(5.84,7.74,124),WOOD,.64)
    head = [(x,-6.06,z) for x,z in half_round(18,6,284,(10,6,4)[k])]
    m.sweep(head,rect(9.25,5.26),Y,WOOD)
    for x in (-34.5,34.5):
        m.box((x,-5.82,284),(32.4,8.66,4.93),WOOD,.53)
    if not k:
        for x in (-34,0,34):
            m.box((x,-3.48,248),(1.86,3.52,72.49),WOOD)
            m.box((x,-3.63,265),(30,3.54,2.31),WOOD)
        m.box((0,-4.1,309),(91,4.31,3.84),WOOD)
        m.box((0,-3.2,314),(2.11,3.46,48),WOOD)
    # Narrow recessed field. A cast pair of loops was the old water
    # board's insignia. The requisitioned ground floor has lost its sign.
    m.section("drops on the spandrel")
    for x in (-54,54):
        m.box((x,-.16,176),(5.6,7.48,62),LIME)
    m.box((0,-1.73,145),(113,9,4),LIME)
    if k < 2:
        for z,r in ((165,10),(184,13)):
            m.hoop((0,-.14,z),r,3.07,Y,LIME,(22,12)[k],depth=7.1)
        if not k:
            m.turn((0,-4,192),[(-1.1,5.8),(1.4,5.63),(2.9,4.94),(4.1,3.26)],
                   LIME,14,axes=(X,Z,-Y))


def quay_brow(m):
    eyebrow(m)
    lantern(m)


def quay_screen(m):
    """Former changing-room windows, guarded on the street side."""
    k = m.lod
    m.section("wired panes")
    stamp(m,[(-52,26),(52,26),(52,144),(-52,144)],2.8,-.69,GLASS,
          lambda x,z:(.014+.97*(x+52)/104,.995-.99*(z-26)/118))
    for x in (-54,54):
        m.box((x,-.71,85),(6.7,10.98,117),LIME,.57)
    m.box((0,-2.13,24),(117,16,6),LIME,.61)
    for x in (-25.8,25.8):
        m.box((x,-2.34,84.62),(4.83,5.15,117.6),WOOD,.51)
    m.box((0,-2.81,109),(103,5.76,4.27),WOOD,.52)
    if k == 2:
        return
    m.section("security grille")
    for z in (32,82,134):
        m.box((0,-11.21,z),(109,2.36,2.82),IRON,.39)
        for x in (-54,54):
            m.box((x,-7.27,z),(3.55,10.05,3.42),IRON)
    for i in range(-6,7):
        x = 8.032*i
        m.round((x,-10.66,31.24),(x,-10.66,135.38),.64,Y,SEAL,7)
    if not k:
        for z in (47.3,64.7,98.3,115.7):
            m.box((0,-10.32,z),(97.23,1.19,1.14),SEAL)
        for x in (-47.95,0,47.95):
            for z in (32,82,134):
                m.round((x,-12.26,z),(x,-13.25,z),1.06,X,CAP,8)

def quay_type(m):
    """Cast lettering over the old blue doors. Mounted on a metal tray.

    FÜRDŐ survives from the municipal baths. No instructions or quest
    information require the player to read it.
    """
    k = m.lod
    n = (16,10,6)[k]
    m.section("sign tray")
    m.box((0,.8,0),(146,4.54,33),SEAL,1.14)
    # The handrail sheet is four times as wide as it is tall. Wrapping
    # a 146-unit panel in the narrow rail crop pulls the chips into streaks.
    # The first (south) face is flat, including on the unbevelled LODs.
    m.charts[0] = (SEAL,[(.036,.923),(.964,.923),(.964,.077),(.036,.077)])
    if k < 2:
        for z in (-15.21,15.21):
            m.box((0,-1.6,z),(143,1.14,1.38),CAP)
        for x in (-70.5,70.5):
            m.box((x,-1.51,0),(1.11,1.04,29.2),CAP)
    m.section("white vitreous enamel")
    def stroke(points,depth=0.,w=2.25):
        m.sweep([(x,-2.27-depth,z) for x,z in points],rect(2.2,w),Y,LIME)
    stroke([(-56,-10),(-56,9.17)])
    stroke([(-57.1,8.26),(-43,8.26)],.19)
    stroke([(-56.,.27),(-45.3,.27)],.13)
    # Both the bowl of the U and the broad O have tangent arcs.
    stroke([(-33,8.6),*[(-26-7*cos(pi*i/n),-3-7*sin(pi*i/n))
                           for i in range(n+1)],(-19,8.6)])
    for x in (-29,-23):
        m.turn((x,-2,11.64),[(-.71,1.42),(1.44,1.42)],LIME,(12,8,6)[k],axes=(X,Z,-Y))
    stroke([(-6.5,-10),(-6.5,9.19)])
    stroke([(-7.52,8.26),*[(1.26+4.72*sin(pi*i/n),3.54+4.72*cos(pi*i/n))
                          for i in range(n+1)],(-6.4,-1.18)],.132)
    stroke([(-.32,-1.1),(6.11,-10.22)],.31)
    stroke([(18,-10.57),(18,9.18)])
    stroke([(16.95,8.21),*[(22.8+8.46*sin(pi*i/n),-.64+8.85*cos(pi*i/n))
                           for i in range(n+1)],(16.96,-9.49)],.18)
    egg = [(50+8.36*cos(pi*i/n),-1.31+9.14*sin(pi*i/n)) for i in range(2*n)]
    m.sweep([(x,-2.25,z) for x,z in egg],rect(2.2,2.25),Y,LIME,closed=True)
    for x in (46,52):
        stroke([(x,9.79),(x+2.28,13.15)],.05,1.91)
    # Keep each letter in the chalky field below the drip course.
    for i,(mat,coords) in enumerate(m.charts):
        m.charts[i] = (mat,[(u+.31,v+.364) for u,v in coords])


def quay_order(m):
    """An administration sheet on a screen, clipped to the upper rail.

    Cut from the green municipal overprint in the original materials.
    It bows in front of the grating and has its own two narrow hems.
    """
    k = m.lod
    n = (12,7,4)[k]
    m.section("paper and rolled bottom")
    rings = []
    for i in range(n+1):
        t = i/n
        x = 1.36*t
        y = -3.2-4.91*(1.-t)**.73-.52*sin(t*2*pi)
        z = 134-101*t
        rings.append([Vector((x+u,y+v,z)) for u,v in
                      ((-24,-.18),(-24,.18),(24,.18),(24,-.18))])
    j = len(m.charts)
    m.skin(rings,"oxidised")
    for i in range(n):
        lo,hi = .004+.992*i/n,.004+.992*(i+1)/n
        m.charts[j+4*i+3] = ("mandate",[(.996,lo),(.004,lo),(.004,hi),(.996,hi)])
    for x,y,z in ((0,-8.09,134),(1.36,-3.2,33)):
        m.round((x-25,y,z),(x+25,y,z),1.06,Y,SEAL,8)
    for x in (-19,19):
        m.box((x,-3.7,134),(2.86,10.8,3.1),IRON,.38)


def quay_tag(m):
    """An inventory seal wired through the requisition lock.

    The insignia is the lower left print on the yellow street bill.
    The two numerals are separate pressed strokes on the brass face.
    """
    k = m.lod
    m.section("water account")
    stamp(m,[(-6.94,-2.6),(-6.36,-3.18),(6.36,-3.18),(6.94,-2.6),
             (6.94,2.6),(6.36,3.18),(-6.36,3.18),(-6.94,2.6)],.27,-.19,IRON)
    def foil(a,b,u,v,du,dv):
        stamp(m,[(a,-2.62),(b,-2.62),(b,2.62),(a,2.62)],-.11,-.28,"dispatch",
              lambda x,z: (u+du*(x-a)/(b-a),v+dv*(2.62-z)/5.24))
    foil(-6.39,-1.25,.115,.701,.461,.238)
    foil(-1.25,6.39,.065,.024,.776,.263)
    if k == 2:
        return
    for x in (-6.59,6.59):
        m.round((x,-.04,0),(x,-.386,0),.184,X,CAP,8)
    m.section("register thirty six")
    count = (9,6)[k]
    def stroke(points):
        m.sweep([(x,-.33,z) for x,z in points],rect(.156,.463),Y,"armour")
    def lobe(x,z,rx,rz,a,b,n):
        return [(x+rx*cos(t),z+rz*sin(t)) for t in (a+(b-a)*j/n for j in range(n+1))]
    stroke([(-.38,1.31),*lobe(.576,.94,.914,.878,.736*pi,-.5*pi,count)])
    stroke([(.498,.06),*lobe(.57,-.92,1.014,.982,.454*pi,-.87*pi,count)])
    loop = [(x,-.33,z) for x,z in lobe(4.22,-.798,1.061,1.076,0.,2*pi,2*count)[:-1]]
    m.sweep(loop,rect(.156,.463),Y,"armour",closed=True)
    stroke([(3.16,-.798),(3.21,.41),(3.34,1.1),(3.69,1.63),(4.39,1.9),(5.12,1.67)])
    m.section("lead wire and eyelets")
    for x in (-2.66,2.66):
        m.sweep([(x,.064,2.6),(x,.04,4.21),(x*.84,.21,4.76),(x*.36,7.3,6.34)],
                [(cos(t)*.119,sin(t)*.119) for t in
                 (i*2*pi/(7-2*k) for i in range(7-2*k))],X,SEAL)
    if k == 0:
        m.round((-1.98,2.48,5.26),(1.98,2.48,5.26),.44,Y,CAP,11)
        for h in (-2.85,2.85):
            m.box((0,-.192,h),(12.76,.084,.148),SEAL)


def quay_jar(m):
    """A small preserving jar. Six game units high at actual size.

    The neck fits inside the hand; the wider glass shoulder starts below
    the thumb. Cut a weathered green label and a red screw cap from the
    ordinary household materials rather than the laboratory jar atlas.
    """
    k = m.lod
    n = (24,14,8)[k]
    m.section("old kitchen glass")
    profile = [
        [(-3.19,1.72),(-3.13,1.91),(-2.98,2.02),(-2.76,2.025),(-2.67,1.975),
         (.62,1.975),(.74,2.02),(.92,1.98),(1.08,1.84),(1.41,1.55),
         (1.67,1.445),(2.02,1.415),(2.31,1.46),(2.62,1.44)],
        [(-3.19,1.78),(-2.96,2),(.88,2),(1.38,1.57),(1.71,1.42),(2.62,1.43)],
        [(-3.19,1.94),(.94,1.94),(1.61,1.48),(2.62,1.48)]
    ][k]
    glass, lid = "bottle_glass", "pressed_tin"
    m.turn((0,0,0),profile,glass,n,pi*.57)
    def label(h):
        return .286+.672*(.88-min(.88,max(-2.98,h)))/3.86
    for j in range(len(profile)-1):
        a,b = label(profile[j][0]),label(profile[j+1][0])
        if a==b:
            a,b = .051,.258
        for i in range(n):
            l,r = .013+.59*i/n,.013+.59*(i+1)/n
            m.charts[j*n+i]=(glass,[(l,a),(r,a),(r,b),(l,b)])
    if not k:
        m.turn((0,0,1.88),[(-.088,1.44),(0,1.56),(.103,1.45)],glass,n)
    m.section("screw lid")
    rims = [[(2.31,1.56),(2.35,1.69),(2.45,1.7),(2.52,1.59),
             (2.97,1.59),(3.08,1.53),(3.12,1.38),(3.095,1.26)],
            [(2.31,1.65),(2.95,1.63),(3.12,1.40)],
            [(2.31,1.6),(3.12,1.6)]][k]
    m.turn((0,0,0),rims,lid,n)
    for j,(mat,uv) in enumerate(m.charts):
        m.charts[j]=(mat,[(.011+2.75*u,.248+3*v) for u,v in uv])
