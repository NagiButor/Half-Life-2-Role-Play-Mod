"""Bent-sheet canopy and storefront, Evening Post on Terez.

The cap flares out beyond the round corners of the display case. The
rear timber partition is square, with a sliding door on the tram side.
In local space the customer stands on -Y looking at the hatch.
"""
from math import cos, pi, sin

from mathutils import Vector
from station_iron import IRON, EDGE, TIN, X, Y, Z, clip_rect, curve


def roof_xy(theta):
    x,y = cos(theta),sin(theta)
    k = (abs(x)**3.2+abs(y)**3.2)**(-1/3.2)
    return Vector((x*159*k, y*145*k, 0))


def news_roof(m):
    q = m.lod
    centre = Vector((0,56,0))
    count = (64,40,24,16)[q]
    def at(i,f,z):
        return centre + roof_xy(i*2*pi/count)*f + Z*z
    def band(profile,material):
        m.skin([[at(i,f,z) for i in range(count)] for f,z in profile],material)

    if q == 3:
        # The collision shell covers the overhang above head height.
        band([(.75,117),(.99,131),(.99,136)], IRON)
        return
    m.section("canopy")
    # A shallow, pressed pan falls towards the internal rain pipe.
    under = [(.765,116.58), (.816,116.97), (.87,119.6), (.937,124.7),
             (.996,130.2), (.996,133.2), (.946,133.2), (.74,123.8)]
    if q == 1:
        under = [under[i] for i in (0,2,4,5,7)]
    if q == 2:
        under = [under[i] for i in (0,4,5,7)]
    band(under,"press_cream")
    # Separate dark standing edge captures a bright folded return.
    def perimeter(f,z,w,h,material,bevel=0):
        m.sweep([at(i,f,z) for i in range(count)],
                clip_rect(h,w,bevel if not q else 0),Z,material,closed=True)

    perimeter(.997,133,2.8,6.5,TIN,.65)
    if q < 2:
        perimeter(1.002,130.1,2.6,1.14,EDGE,.23)
        perimeter(1.001,136.,3.24,1.45,EDGE,.25)
        perimeter(.758,116.13,2.6,1.9,IRON,.3)
        # Folded seams follow the rise. Their rolled ends turn up under
        # the drip and terminate inside the inner compression ring.
        m.section("seams")
        for i in range(0,count,2):
            path = [at(i,f,z-.32) for f,z in under[:-1] if z<=130.2]
            m.sweep(path,clip_rect(1.09,1.32,.19 if not q else 0),
                    Z.cross(roof_xy(i*2*pi/count)).normalized(), EDGE)
    m.section("flashing")
    # Zinc roof above the soffit, visible from the foot of the iron stair.
    band([(.715,123.05), (.746,124.95), (.965,135.15), (.991,135.31),
          (.991,136.17), (.954,136.05), (.742,125.87)], TIN)
    if not q:
        for i in range(0,count,4):
            m.beam(at(i,.742,125.91),at(i,.965,136.18),1.3,.83,
                   Z.cross(roof_xy(i*2*pi/count)).normalized(), IRON)
    m.section("type rail")
    # Uprights sit behind the V, I, P and S in the view along the walk.
    for x in (-74,-25.6,31.1,73):
        m.beam((x,-74,128.7),(x,-74,164.8),2.36,2.8,X,IRON,.33)
        if q < 2:
            m.beam((x,-27,121),(x,-74,161),1.7,2.1,X,TIN,.27)
    for z in (148.6,162.6):
        m.beam((-93,-76.25,z),(93,-76.25,z),1.38,2.12,Z,TIN,.22)


def news_name(m):
    """Sloping red sheet-metal letters on a pair of horizontal tie rails."""
    q = m.lod
    m.section("masthead")
    name = "EVENING POST"
    widths = dict(E=13,V=16,N=15,I=4,G=16,P=14,O=16,S=14,T=15,**{" ":8})
    gap = 3.44
    left = -(sum(widths[c] for c in name)+gap*(len(name)-1))/2-1.3
    depth = 3.12
    def on(x,z,y=0.):
        return Vector((left+x+.132*z, -77.26-y,145.+z))
    def plate(points, width=depth):
        if sum(i*l-j*k for (i,j),(k,l) in zip(points,points[1:]+points[:1]))<0:
            points = points[::-1]
        m.skin([[on(x,z,y) for x,z in points] for y in (0,width)],"press_red")
    def stroke(path,loop=False):
        m.sweep(path,clip_rect(depth,3.79,.32 if not q else 0),Y,
                "press_red",closed=loop)
    count = (9,6,4)[q]
    for c in name:
        w = widths[c]
        if c=="E":
            plate([(0,0),(13,0),(13,3.8),(4,3.8),(4,8.68),(11.85,8.68),
                   (11.85,12.32),(4,12.32),(4,17.2),(13,17.2),(13,21),(0,21)])
        elif c=="V":
            plate([(0,21),(4.2,21),(8,5.9),(11.8,21),(16,21),(10.1,0),(5.9,0)])
        elif c=="N":
            plate([(0,0),(3.69,0),(3.69,13.0),(11.1,0),(15,0),(15,21),
                   (11.3,21),(11.3,8.1),(3.82,21),(0,21)])
        elif c=="I":
            plate([(0,0),(4,0),(4,21),(0,21)])
        elif c=="O" or c=="G":
            full = c=="O"
            start = 0 if full else .60
            end = 2*pi if full else 2*pi+.01
            n = 4*count
            stroke([on(8+6.07*cos(a),10.5+8.85*sin(a),depth/2)
                    for a in (start+(end-start)*i/n for i in range(n+int(not full)))],full)
            if not full:
                plate([(8.,8.),(14.2,8.),(14.2,11.23),(8.,11.23)],depth+.16)
        elif c=="T":
            plate([(5.5,0),(9.5,0),(9.5,17.24),(15,17.24),(15,21),(0,21),(0,17.24),(5.5,17.24)])
        elif c in "PS":
            if c=="P":
                plate([(0,0),(4,0),(4,21),(0,21)])
                curves = [[(4.,19.1),(8.1,19.1),(12.26,19.52),(12.26,14.34)],
                          [(12.26,14.34),(12.26,9.23),(8.25,9.74),(4.,9.74)]]
            else:
                curves = [[(12.2,16.29),(10.22,21.33),(1.97,19.51),(1.97,15.03)],
                          [(1.97,15.03),(1.97,9.8),(12.41,11.28),(12.41,5.94)],
                          [(12.41,5.94),(12.41,1.29),(4.14,-.52),(1.5,4.31)]]
            points = []
            for part in curves:
                chain = curve([on(x,z,depth/2) for x,z in part],count)
                points += chain[1:] if points else chain
            stroke(points)
        left += gap+w

def news_display(m):
    """The side showcases carry the papers saved from the railway bookstall.

    The counter, clips and muntins are continuous around the corner. There
    is an 84 HU break in the middle for the transaction and Lev's use ray.
    """
    q = m.lod
    n = (12,8,4)[q]
    def corner(side,theta,extra=0,z=0):
        return Vector((side*(58+(38+extra)*sin(theta)),
                       38-(38+extra)*cos(theta), z))

    def fascia(height,thick,off,z,surface):
        run = [corner(side,j*pi/(2*n),off,z)
               for side in (-1,1) for j in (range(n,-1,-1) if side<0 else range(n+1))]
        m.sweep(run,clip_rect(height,thick,.37 if not q and min(height,thick)>1 else 0),
                Z,surface)

    m.section("plinth")
    fascia(39,6,-2,19.5,TIN)
    fascia(6.4,9,-1,3.2,IRON)
    fascia(2,8,-.8,36.6,EDGE)
    if q < 2:
        # Slim folded ribs stiffen the front of the pressing.
        for side in (-1,1):
            points = [Vector((side*(4.5+i*8.94),-1,6.4)) for i in range(7)]
            points += [corner(side,i*pi/14,1,6.4) for i in range(1,8)]
            for p in points:
                m.round(p,p+Z*29.2,.91,Y,IRON,6)
    m.section("cornice")
    fascia(19.4,9,-.5,106.55,"press_cream")
    fascia(3.3,13,-1,96.2,TIN)
    fascia(2.4,15,-1,114.86,IRON)
    if q<2:
        for x in (-57,-42,-21,0,21,42,57):
            m.box((x,-4.85,105.5),(1.31,1.7,15.8),IRON,.26)
        m.beam((-57,-5,99), (57,-5,99),1.,1.86,Z,EDGE)
    m.section("glass racks")
    # Four curved panes at either hand. The paper slips are still held by
    # brass clips, even on the side taken over by Civil Protection.
    for side in (-1,1):
        post = side*44.8
        m.box((post,-1,69.6), (5.6,8,53.2), IRON,.83)
        m.box((side*52.8,1.2,69.38), (10.55,4.32,52.77), TIN,.34)
        for z in (44,93):
            m.box((post,-1,z),(6.72,9.1,2.3),EDGE,.35)
        for j in range(5):
            a = j*pi/8
            p = corner(side,a,0,43)
            m.round(p,p+Z*53,1.9,Y,IRON,10)
            if q<2:
                p = corner(side,a,4.6,97.78)
                m.round(p,p+Z*16.4,1.13,Y,IRON)
        for j in range(4):
            a = corner(side,j*pi/8,-1.25)
            b = corner(side,(j+1)*pi/8,-1.25)
            m.beam(a+Z*69.2,b+Z*69.2,52.4,2.45,Z,TIN)
            if q:
                continue
            for z in (45,69.5,93.6):
                if side>0 and j==1 and z==69.5:
                    continue
                m.beam(a+Z*z,b+Z*z,2.2,4.89,Z,EDGE,.29)

    if q==2:
        return
    m.section("counter copies")
    # Old issues in the side rack. Someone has left the next two
    # clips empty. The warning is pinned over the vacant eastern rack.
    for side,j,z,w,h,slip,angle in (
            (-1,0,79.9,11.72,19., "walk", .32),
            (-1,2,81.4,11.89,16.7,"press_page",-.36),
            (-1,3,57.5,11.,15.4,"press_page",.65),
            (1,0,58.3,10.6,20.2, "removal",-.48),
            (1,1,71.6,12.3,24.6, "dispatch", .07)):
        a=(j+.5)*pi/8
        out=Vector((side*sin(a),-cos(a),0))
        page(m,corner(side,a,-.70,z),out,w,h,slip,fall=angle)
    if not q:
        for side,j,h in ((1,2,89.),(1,2,67.),(-1,1,89.),(-1,3,89.)):
            a=(j+.5)*pi/8
            p=corner(side,a,-.5,h)
            t=Z.cross(Vector((side*sin(a),-cos(a),0)))
            m.beam(p-t*1.27,p+t*1.27,1.61,.91,Z,IRON,.18)
        # A single old copy hangs from the lower price rail.
        page(m,Vector((-29,-2.22,23.32)),-Y,15.37,20.46,"press_page",fold=1.76,fall=-.75)
        m.beam((-38,-2.12,34.31),(38,-2.12,34.31),1.34,1.73,Z,IRON,.28)


def page(m,mid,normal,width,height,stock,*,fold=.52,fall=0.,pin=False):
    """One folded leaf and a fastener. Keep the print continuous at the folds."""
    from postal_paper import STOCK
    # Tilt the page as a whole so the corners and ruled lines stay square.
    t = (Z.cross(normal)*width + Z*fall).normalized()
    up = normal.cross(t)
    rings = []
    folds = [(0.,fold),(.39,.17),(.72,.04),(1.,0.)] if not m.lod else [(0.,fold),(.58,.1),(1.,0.)]
    for z,bow in folds:
        c = mid+normal*bow+up*((z-.5)*height)
        rings.append([c+t*u+normal*v
                      for u,v in ((-width*.5,.091),(width*.5,.091),(width*.5,-.06),(-width*.5,-.06))])
    first = len(m.charts)
    if stock in STOCK:
        mat = "press_notes"
        x0,y0,x1,y1 = STOCK[stock]
        u0,v0,u1,v1 = (x0+2)/1024,(y0+2)/1024,(x1-2)/1024,(y1-2)/1024
    else:
        mat = stock
        u0,v0,u1,v1 = .015,.015,.985,.985
    m.skin(rings,mat)
    for j,((a,_),(b,_)) in enumerate(zip(folds,folds[1:])):
        low,high = v1+(v0-v1)*a,v1+(v0-v1)*b
        m.charts[first+4*j] = (mat,((u0,low),(u1,low),(u1,high),(u0,high)))
    if not m.lod:
        cap = mid+up*(height*.5-.74)
        if pin:
            m.round(cap-normal*1.46,cap+normal*.47,.51,Z,IRON,7)
        else:
            cap+=normal*.24
            m.beam(cap-t*1.2,cap+t*1.2,1.54,.76,Z,IRON,.17)


def news_board(m):
    """A pencilled time links Jan's note to the single remaining train."""
    m.section("posting wall")
    # Seen from outside looking north. Left of the old train schedule is
    # the separate Civil Protection poster on the body of the bookstall.
    for x,z,w,h,key,angle,f in (
            (-25.3,2.,30.,29.3,"departure",.43,.57),
            (23.65,2.4,31.6,29.2,"addresses",-1.15,.83),
            (53.,-2.4,13.02,26.3,"returned",.72,1.47)):
        page(m,Vector((x,-.14,z)),-Y,w,h,key,fall=angle,fold=f,pin=True)
    # Only the lower corner overlaps. Leave the 07.16 readable.
    page(m,Vector((-3.45,-.86,-4.1)),-Y,13.6,25.4,"train",fall=-1.76,fold=1.95,pin=True)
    if m.lod<2:
        for x,z in ((4,14),(42,11),(61,12),(57,13),(-32,-15)):
            p=Vector((x,0,z))
            m.round(p+Y*.19,p-Y*.54,.46,Z,IRON,7)
        # Sheet metal flashing above the board turns water away from the paper.
        m.beam((-42,-1.,19),(68,-1.,19),.98,2.4,Z,TIN,.23)
