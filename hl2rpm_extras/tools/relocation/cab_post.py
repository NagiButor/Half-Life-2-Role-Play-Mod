"""The morning list, on the former cab rank.

Passengers can check the writing from either end of the square. From the
station they see the handbill first. Walking behind the news stand reveals
the matching note, out of sight of the patrol on the other side of Terez.
"""
from math import cos, sin, pi

CENTRE = (-156, -12)
POST = "sq_rank_notice"
REPLY = "sq_jan_slip"
RADIUS = 29.
# The middle bay of the municipal drum looks north, straight up the steps.
YAW = 60
BILL = ("dispatch", "paste", "bird")


def handbill():
    """Blue laundry pencil on the back of a spoiled yellow requisition."""
    from PIL import ImageDraw
    from postal_paper import paper
    from signshop import inscription
    note = paper("addresses",(218,194,145), .53)
    ink = (31,40,58)
    draw = ImageDraw.Draw(note)
    # The lines of the old form show through the cheap stock.
    for y in range(66,495,46):
        draw.line((14,y,492,y+3),(163,144,121),1)
    for x in (82,366,456):
        draw.line((x,18,x-3,486),(171,141,107),1)
    for a,b,c,d,text in ((79,41,394,140,"Jan"),
                         (73,208,419,251,"I kept your"),
                         (25,278,471,321,"mother's place."),
                         (57,364,401,401,"Cab rank. Mornings."),
                         (343,428,474,461,"Piroska")):
        inscription(note,(a,b,c,d),text,ink,"segoeprb.ttf")
    draw.line((48,171,257,166,402,168,340,172),ink,5)
    # Two old staple holes. The new drawing pins miss both.
    for x,y in ((32,34),(469,44)):
        draw.ellipse((x-6,y-4,x+7,y+9),(143,107,70))
        draw.ellipse((x-2,y,x+4,y+6),(67,51,35))
    return note


def skin(m, steps, first):
    """Fit patches into the same segments as the underlying boards.

    All pasted sheets share ring cuts at the same angles. A paper with a
    lifted edge returns through the surface between two cuts. There is no
    second, flat polygon directly over the curved casting.
    """
    from mathutils import Vector
    from station_iron import Z, EDGE, TIN
    q = m.lod
    unit = 2*pi/(3*steps)
    middle = first+unit*steps*1.5

    def at(u,z,r):
        a = middle+u*unit
        return Vector((r*cos(a),r*sin(a),z))

    def patch(name, count, top, bottom, *, gain=.0, wrap=0, uv=(0.,0.,1.,1.)):
        # Within the central bay (+/- 30.36 HU). Keep every outward
        # corner off the seams of the two half-round uprights.
        cuts = [j+.5*(steps%2) for j in range(-steps//2,steps//2+1)]
        # The two free edges can fall between ribs. Preserve the same
        # width and UV locations when the cylinder switches mesh.
        cuts = [-count]+[u for u in cuts if abs(u)<count-.1]+[count]
        def fraction(i):
            return .5+.5*cuts[i]/count
        def lerp(stops,u):
            i = min(len(stops)-2,int(u*(len(stops)-1)))
            return stops[i]+(stops[i+1]-stops[i])*(u*(len(stops)-1)-i)
        end = len(cuts)-1
        rings=[]
        for i,j in enumerate(cuts):
            t=fraction(i)
            a,b=lerp(bottom,t),lerp(top,t)
            r=RADIUS+.35+gain
            # A pair of low creases, and a curled lower right corner.
            rise=wrap*(.04+.13*abs(1.-2.*t)+1.1*max(0.,(t-.75)*4.)**2)
            rings.append([at(j,b,r),at(j,a,r+rise),at(j,a,RADIUS-.4),at(j,b,RADIUS-.4)])
        mark=len(m.charts)
        m.skin(rings,"paste")
        left,upper,right,lower=uv
        def coord(i,h):
            return (left+(right-left)*fraction(i), lower+(upper-lower)*
                    (h-min(bottom))/(max(top)-min(bottom)))
        for i in range(end):
            m.charts[mark+i*4] = name, [coord(j,rings[j][k].z)
                                          for j,k in ((i,0),(i,1),(i+1,1),(i+1,0))]
    m.section("pasted orders")
    patch("bird", (7,3.5,1.5)[q], [130.,129.], [84,82,89,76,71,74,85,82],
          uv=(.018,.021,.991,.52))
    # This leaf covers part of the older notice. Its lower edge is
    # free. Ink remains on the same physical corner at every LOD.
    m.section("morning message")
    patch("cab_note", steps*.175, [77.,79.], [53.,54.,53.,55.],
          gain=.42,wrap=1.,uv=(.008,.008,.992,.992))
    if q < 2:
        for u in (-1,1):
            a=u*steps*.137
            h=75.7+.75*u
            m.round(at(a,h,29.2),at(a,h,30.47),.61,Z,EDGE,8)
        # The stub of an older, lower sheet remains below the message.
        patch("paste", (6,3.5)[q], [36,39,37,33,44,43,41], [25.,24.],
              wrap=.44,uv=(.07,.31,.92,.55))
        if not q:
            for u in (-3.,5.):
                m.round(at(u,34.,29.),at(u,34.,29.9),.39,Z,TIN,6)


def reader(m, key, legend, at, half):
    x,y,z=at
    dx,dy,dz=half
    m.entity("func_button",at,targetname=key,spawnflags=1025,
             responsecontext="rpm_document:"+legend,wait=.65,sounds=0,
             children=[m.brush((x-dx,y-dy,z-dz),(x+dx,y+dy,z+dz),"tools/toolsinvisible")])


def front(m, level, offset=0):
    x,y=CENTRE
    # Only the paper is a usable object, not the full collision cylinder.
    reader(m,POST,"Laundry pencil",(x,y+31+offset,level+66),(9,1.75,10))


def back(m, origin):
    x,y,z=origin
    # The tilted 13.6 x 25.4 sheet and its folded edge. Leave the
    # timetable on the left and the address list on the right inert.
    reader(m,REPLY,"Note from the 7.16",(x-2.5,y-159,z+61),(7.5,2,13))
