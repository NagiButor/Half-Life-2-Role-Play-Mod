"""The former cab rank and the issue bay on Terez.

The public walk is continuous from station steps to tram rails. The
northbound and southbound views turn around different trees. The old
porter bench faces the issue point across the walk. The mail cart can
still run up a separate ramp east of the pier.
"""
from math import atan2, cos, degrees, radians, sin
from architecture import MOMENTARY, Surface, sides, out, vec
from foundry import path as casting
from railway import ASHLAR, BASE, GRANITE, SLABS, POST
from tram_gardens import LOAM, TREE, pairs
from viaduct_cast import HALF_SPAN
import issue_display

# West face of the post office pier. The moving arm of the dispenser
# faces west. Its pivot is offset from the machine's centre line.
PIVOT = (426, 280)
HAND = "sq_issue_arm"
SLIDE = "sq_issue_pack"
RELEASE = "sq_issue_release"
SLOT = "sq_issue_slot"
CALL = "sq_issue_call"
HORN = (425.25,270,121)
QUEUES = ((225, 219), (225, 319))
PLANTINGS = ((-378, 601, "01a", 225), (439, -84, "03a", 80))
SPRING = (-644, 452)
BENCHES = ((-607,252,0), (-377,501,-90))
LITTER_BIN = (300,-118)
# Keep the walking line on the same side of the bin as the next node
# beyond the plane trees. The cast-iron rim projects 17 HU in plan.
TREE_WALK = ((248,-82),(248,-147),(248,-233))


def seat_positions():
    for (x,y,angle), names in zip(BENCHES,(("shelter","end"),("plane","yard"))):
        u,v = round(cos(radians(angle))),round(sin(radians(angle)))
        for name,s in zip(names,(-18,18)):
            yield name, (x+28*u-s*v,y+28*v+s*u), angle


def station_setts(offset):
    """Register each stone to the same physical grid on both sides of the doors."""
    return Surface(SLABS, .25, .25, sy=(4*offset) % 512)


def flagstones(offset=0, *, distant=False):
    """Survey in square coordinates. Translate only after setting out the cuts.

    The old cab rank retains setts outside the walking line. Large flags
    run out from the steps and give way to the patched slab under Terez.
    The bookstall and the tram landing have separate service aprons.
    """
    setts = station_setts(offset)
    def stone(name):
        return Surface(name,.25,.25,sy=setts.sy)
    flags = stone("concrete/concretefloor016a")
    edging = stone(GRANITE)
    old = stone("brick/brickfloor001a")
    tar = stone("concrete/concretefloor026a")
    pad = stone("concrete/concretefloor023a")
    x0, x1, back = (-2400,2400,-2272) if distant else (-768,676,-941)

    def course(y0,y1,*bands):
        end=x0
        for x,mat in bands:
            yield end,x,y0+offset,y1+offset,mat
            end=x

    # Four flags on either side of the passage through the doors. The
    # soldier course at the drip line takes the two stone gully covers.
    yield from course(448,752,(-144,setts),(-128,edging),(128,flags),
                      (144,edging),(x1,setts))
    yield from course(432,448,(x1,edging))
    # The public queue was cut into the cab road on a later repair. The
    # parallel seams align with the face of the former ticket barrier.
    yield from course(128,432,(-128,tar),(-112,edging),(112,flags),
                      (128,edging),(448,pad),(464,edging),(x1,tar))
    yield from course(112,128,(x1,edging))
    # Cross the underpass from either curb. Paving runs uninterrupted
    # between the two kiosks. The brick area is under the news awning,
    # with a straight kerb between its downpipe and the stair landing.
    for y0,y1,west in (
            (-544,-528,((-576,setts),(-152,edging))),
            (-528,-96,((-576,setts),(-560,edging),(-168,old),(-152,edging))),
            (-96,-80,((-576,setts),(-152,edging))),
            (-80,112,())):
        yield from course(y0,y1,*west,(-112,setts),(-96,edging),
                          (96,flags),(112,edging),(x1,setts))
    yield from course(-704,-544,(-112,setts),(-96,edging),(96,flags),(112,edging),(x1,setts))
    # The stop was repaved when the westbound line closed. Align its
    # edge with the pedestrian crossing, inside the carriageway kerb.
    yield from course(-720,-704,(x1,edging))
    yield from course(back,-720,(-256,setts),(-240,edging),(240,pad),
                      (256,edging),(x1,setts))


def walk(m, level, bottom, offset=0, *, distant=False):
    """Partition the ground. No added walking surface on top of a solid."""
    paving = []
    for lo,hi,y0,y1,finish in flagstones(offset,distant=distant):
        ids = []
        m.structural((lo,y0,bottom), (hi,y1,level),
                     sides("concrete/concretefloor039b", top=finish),
                     40 if distant else 16, side_ids=ids)
        paving.append((lo,hi,y0,y1,ids[0]))
    if not distant:
        sweepings(m, level, paving)


def sweepings(m, level, paving):
    """Project onto the walking surface only, clear of plinths and stair risers."""
    def patch(name, x, y, w, h, angle=0, order=0):
        co,si = cos(radians(angle)),sin(radians(angle))
        uv = [((i*w*co-j*h*si)*.5, (i*w*si+j*h*co)*.5, 0)
              for i,j in ((-1,-1),(-1,1),(1,1),(1,-1))]
        radius = max(p[0] for p in uv)
        depth = max(p[1] for p in uv)
        faces = [str(side) for a,b,c,d,side in paving
                 if x+radius>a and x-radius<b and y+depth>c and y-depth<d]
        assert faces
        material = "decals/"+name
        at = (x,y,level+2)
        m.materials.add(material)
        m.entity("info_overlay",at,material=material,
                 sides=" ".join(faces), RenderOrder=order,
                 fademindist=980, fademaxdist=1420,
                 StartU=0, EndU=1, StartV=0, EndV=1,
                 BasisNormal="0 0 1", BasisU="1 0 0", BasisV="0 1 0",
                 BasisOrigin=vec(at), **{f"uv{j}":vec(p) for j,p in enumerate(uv)})

    # Downhill ends of the gullies by the foot of the stairs and the
    # tram road. The covers face across the fall of the paving.
    # The last tread projects 84 HU beyond the landing at y=752.
    # Keep the entire rim in the open, on the low side of that step.
    patch("decalmetalgrate014a", -56, 640, 28, 28)
    patch("decalmetalgrate014a", 88, 640, 28, 28)
    patch("decalmetalgrate022a", -64, -905, 24, 24)
    patch("decalmetalgrate022a", 96, -905, 24, 24)
    # The leaves collect against the iron guards, under the west seat
    # and along the downwind edge of the second tree. Keep the path open.
    patch("leaves_ground01", -423, 516, 138, 104, 28)
    patch("leaves_ground02", 513, -116, 139, 91, 72)
    patch("leaves_ground02", -459, 29, 116, 97, -32)
    patch("trashdecal04a", -335, -11, 96, 71, -17, 1)
    patch("trashdecal04a", -524, 477, 114, 97, -11, 1)
    # Empty wrappers have caught in the foot of the queue barrier.
    # People have worn a darker patch in front of the slot.
    patch("trashdecal05a", 243, 226, 19, 82, -87)
    patch("decalstain007a", 359, 268, 109, 94, 71)
    patch("trashdecal01a", 297, -128, 116, 94, 31)
    patch("trashdecal04a", -590, 247, 111, 162, 7)
    # The rear bench catches waste paper. A small cast-iron inspection
    # cover is let into the apron at the supply end of the bookstall.
    patch("trashdecal05a", -420,-444, 67,93, 26)
    patch("decalmetalgrate022a", -194,-473,32,32)
    patch("decalstain007a", -365,-192, 81,99, -9)
    patch("decalmetalgrate014a", -153, 105, 26,26)
    patch("decalmetalgrate014a", 138, 105, 26,26)


def coping(centre, inset):
    # Mitre the eight edges to the two ends of each standard iron panel.
    h = 32.25-round(inset*.4142)
    t = 77.75-inset
    x,y = centre
    return [(x+a,y+b) for a,b in ((-h,-t),(h,-t),(t,-h),(t,h),
                                  (h,t),(-h,t),(-t,h),(-t,-h))]


def plots(m, level):
    for x,y,_,_ in PLANTINGS:
        p = (x,y)

        def bed(path, lo, hi, material):
            m.detail.append(m.prism("xy", path, level+lo, level+hi, material))

        inside = coping(p, 7)
        bed(coping(p,-4), 0, 7, GRANITE)
        bed(inside, 7, 10, LOAM)
        for (a,b),(c,d) in zip(pairs(coping(p,-6)), pairs(inside)):
            bed([a,b,d,c], 7, 13, ASHLAR)
        for (a,b),(c,d) in zip(pairs(coping(p,-2)), pairs(coping(p,2))):
            bed([a,b,d,c], 13, 50, "tools/toolsclip")
        for (u,v),(s,t) in pairs(coping(p,0)):
            yaw = degrees(atan2(t-v,s-u))-90
            m.prop(POST+"handrail_64decoration001a",
                   ((u+s)*.5,(t+v)*.5,level+31.75),yaw,solid=0,
                   fademindist=1300,fademaxdist=1950)
        m.finish()


def iron(m, level, offset=0, *, distant=False):
    from rank_garden import install
    install(m,level,offset,distant=distant)
    issue_display.install(m,offset,distant=distant)
    # Two leaves of the same girder meet flush at the crown.
    assert SPRING[0] + 2*HALF_SPAN == SPRING[1]
    for x,ang in zip(SPRING,(0,180)):
        for y in (195,345):
            m.prop(casting("bearing_girder"), (x,y+offset,0), ang, solid=0)
    for x,y,var,yaw in PLANTINGS:
        proxy = "-lod" if distant and var == "01a" else ""
        m.prop(TREE+var+proxy, (x,y+offset,level+9.55), yaw,
               solid=0 if distant else 6)
    m.prop(casting("issue_standard"), (306,450+offset,0), solid=0)
    m.prop(casting("issue_plate"), (PIVOT[0],PIVOT[1]+offset,level), 180, solid=0)
    for x,y in QUEUES:
        m.prop(casting("issue_barrier"), (x,y+offset,level), solid=0 if distant else 6)


def issue(m, level):
    """One physical arm and one audio source shared by NPC and player."""
    x,y = PIVOT
    h = level+57
    # No .phy on the dispenser. Seal the metal back and the base of the
    # machine, leaving its moving shelf visible above the button apron.
    m.trim((407,226,level),(441,315,level+34), sides(BASE,top=GRANITE))
    m.trim((417,227,level+34),(438,314,level+132),"tools/toolsclip")
    m.finish()
    m.prop("props_combine/combine_dispenser", (x,y,h), 180, name=HAND, kind="dynamic",
           solid=0, DefaultAnim="idle", RandomAnimation=0, DisableBoneFollowers=1,
           ResponseContext=MOMENTARY)
    m.prop("weapons/w_package",(x-11.2,y-23.6,h-8.),180,kind="dynamic",solid=0,
           name=SLIDE,StartDisabled=1,parentname=HAND,DisableBoneFollowers=1,
           ResponseContext=MOMENTARY)
    m.entity("logic_auto",(x-22,y,h+40),spawnflags=1,
             events=[out("OnMapSpawn",SLIDE,"SetParentAttachment","package_attachment")])
    m.entity("ambient_generic",(x-15,y-2,h+6),targetname="sq_issue_return",
             message="buttons/combine_button_locked.wav",
             health=7,spawnflags=48,radius=448,pitch=100,pitchstart=100)
    s = "sq_issue_bell"
    m.entity("ambient_generic",(x-15, y-2,h+6),targetname=s,
             message="ambient/machines/combine_terminal_idle4.wav",
             health=9,spawnflags=48,radius=513,pitch=100,pitchstart=100)
    m.entity("logic_relay",(x-23,y,h+29),targetname=RELEASE,spawnflags=0,
             ResponseContext=MOMENTARY,
             events=[out("OnTrigger",HAND,"SetAnimation","dispense_package"),
                     out("OnTrigger",SLIDE,"TurnOn"),out("OnTrigger",s,"PlaySound"),
                     out("OnTrigger",SLIDE,"TurnOff",delay=1.48)]+issue_display.pulse("packet"))
    m.entity("func_button", (398,270,h-6),targetname=SLOT,spawnflags=1025,
             ResponseContext="rpm_control:Ration dispenser,"+MOMENTARY, sounds=0, wait=2.,
             children=[m.brush((390,249,h-21),(411,291,h+16),"tools/toolsinvisible")])
    m.lamp((366,268,level+97), (133,190,222),60,184)
    # The queue starts moving on the first call. The tannoy is mounted
    # under the cap, well above the arm, clear of the metal drip hood.
    # Its solid back is let into the splayed concrete bearing at the top.
    m.detail.append(m.prism("xz",[(439,110),(452,110),(452,118),
                                 (440.4,134),(439,134)],262,278,"metal/metalcombine002"))
    m.trim((438,267,level+138),(440.25,273,110),"metal/metalwall074a")
    m.finish()
    m.prop("props_wasteland/speakercluster01a",HORN,180,solid=0)
    m.entity("ambient_generic",(HORN[0]-10,HORN[1],HORN[2]),targetname=CALL,
             message="buttons/combine_button1.wav",health=8,spawnflags=48,
             radius=981,pitch=93,pitchstart=93)


def arcade(m, level):
    plots(m, level)
    iron(m, level)
    issue(m, level)
    # The first waiting seat backs onto the cab rank rail. The last is
    # under the bridge, facing the point where the queue is inspected.
    for x,y,yaw in BENCHES:
        m.prop(POST+"benchoutdoor01a", (x,y,level+11.35), yaw)
    m.prop(POST+"trashcan_indoor001b", (-479,490,level+20.), -36)
    m.prop(POST+"trashcan_indoor001b", (*LITTER_BIN,level+20.), 169)
    # Reuse the notice light on the old cab-rank pier. The bell over
    # the walk lights faces from in front without changing exposure.
    m.prop("props_c17/light_cagelight01_on", (-644,254,109), solid=0)
    m.lamp((-622,254,94), (245,186,120), 44, 162)
    m.entity("infodecal", (-643,264,64), texture="decals/decal_posters005a")
    m.entity("infodecal", (492,199,58), texture="decals/decal_posters003a")
    # Leave a direct line on both sides of the old cab-rank island.
    for x,y in ((-399,149),(-342,-45),(-443,-48)):
        m.node(x,y,level+5)
    # Crossing space at BOTH ends. The mail-office pier, the kiosk,
    # and the steps can all be reached without walking down the queue.
    for x,y in ((368,268),(302,268),(234,268),(168,268),(348,371),
                (353,150),(186,160),(194,397),(-427,393),(-272,469),
                (-246,634),(-567,492),(526,14),TREE_WALK[1]):
        m.node(x,y,level+5)
