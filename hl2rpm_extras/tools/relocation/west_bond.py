"""Platform property office. Dimensions are local to the station survey."""
from architecture import fit, sides
from civic import enamel
from foundry import path as casting
from hall import fixed
from railway import ASHLAR, RUBBLE, PLASTER, IRON, PUBLIC, WARM


def bonded_store(m):
    """Form a real reveal on the east arcade behind the arrival line.

    The porters put held luggage where the owner can see it. No one can
    retrieve a case here. Claims still go to the baggage desk across the
    platform. There is no nav connection into the store or implied door.
    """
    b, t = m.structural, m.trim
    # Align the two stone arrises with the inside of the oak jambs. Only
    # this opening is cut out of the office. The wired fan is opaque.
    b((600, 66, 0), (624, 190, 36), RUBBLE)
    b((600, 66, 36), (624, 85, 89), ASHLAR)
    b((600, 171, 36), (624, 190, 89), ASHLAR)
    b((600, 66, 89), (624, 190, 128), ASHLAR)
    b((745, 36, 0), (758, 224, 200), PLASTER)
    m.prop(casting("bonded"), (600, 128, 0), 90)
    # The old sorting rail, below the impost of the continuous arcade.
    # Put the notice at hand height where the concourse can read it.
    m.prop("props_c17/light_cagelight02_on", (600, 128, 156), 180, solid=0)
    m.lamp((559, 128, 129), (235, 212, 182), 46, 154)
    # Hang the folded seizure docket off the left pair of bars, with
    # one narrow steel clip on the lower crossrail. Leave the slot clear.
    t((591.5, 140, 48), (592.5, 162, 70),
      sides(PLASTER, west=fit("city27/rail/bond", 512, 512)), 4)
    t((592.5, 146, 46), (596, 148, 51), IRON)
    t((592.5, 156, 46), (596, 158, 51), IRON)
    # Surveyed shelf decks are at 12, 35.8 and 75.1, base at zero. A
    # suitcase pivot is ten units above the feet, the handle is at +9.4.
    # Do not let scroll handles or the case edges pass through a shelf.
    fixed(m, "props_wasteland/kitchen_shelf001a", (721, 138, 0), 90, solid=0)
    for y, h, yaw in ((143, 12, 89), (128, 35.8, 97), (146, 75.1, 86)):
        fixed(m, "props_c17/suitcase001a", (720, y, h+10), yaw, solid=0)
    # The counting desk sits on the inside of the window. The turned
    # chair leaves a sightline to the shelving between the two lamps.
    fixed(m, "props_interiors/furniture_desk01a", (644, 142, 19.6), solid=0)
    fixed(m, "props_c17/chair_office01a", (679, 168, 0), 200, solid=0)
    fixed(m, "props_lab/desklamp01", (645, 167, 48.2), 119, solid=0)
    fixed(m, "props_junk/garbage_newspaper001a", (643, 125, 41.3), -3, solid=0)
    fixed(m, "props_wasteland/controlroom_filecabinet002a", (727, 91, 35), 180, solid=0)
    m.prop("props_c17/light_cagelight02_on", (745, 145, 130), 180, solid=0)
    m.lamp((696, 131, 103), PUBLIC, 87, 166)
    m.lamp((658, 157, 60), WARM, 24, 81)
    m.finish()


def impounded_cart(m):
    """Police have reserved the strip between the post and the weighing window.

    The seized effects go into store here. The mail handcart is still on
    the island. Keep the sill and the step up from the track unobstructed.
    """
    # Stock pushcart: deck at local -17; the two bows stand 68 apart.
    # The consignment is secured to the deck. No loose quest physics in
    # the station return lane where it could obstruct NPCs or a save.
    fixed(m, "props_junk/pushcart01a", (528, 65, 34), 90)
    fixed(m, "props_junk/cardboard_box001a", (528, 52, 29), 90)
    case = (531, 76, 27)
    fixed(m, "props_c17/suitcase001a", case, -3)
    m.prop(casting("claim_tag"), case, -3, solid=0, fademindist=400, fademaxdist=550)
    fixed(m, "props_c17/briefcase001a", (521, 89, 25.65), 5)
    fixed(m, "props_junk/cardboard_box004a", (537, 49, 45), -8, solid=0)
    fixed(m, "props_lab/clipboard", (518, 55, 41), -74, solid=0)
    # The paper is on the near corner of the sealed carton. Do not
    # intercept Use on the cases or block the route to the cashier.
    m.entity("func_button", (518, 55, 42), targetname="kin_list", spawnflags=1025,
             responsecontext="rpm_document:Claim register", wait=.75, sounds=0, children=[
                 m.brush((509, 48, 41), (527, 62, 44), "tools/toolsinvisible")])
    # A single set of folded ration slips at the old wicket. The official
    # now works across the tracks. The dirt stays on the turning circle.
    m.entity("infodecal", (485, 44, 1), texture="decals/decalstain006a")
    m.entity("infodecal", (-534, -384, 1), texture="overlays/rationpapers03")


def old_claims(m):
    """The closed west counter was filled when the staff stair was installed."""
    # The old access was only 96 HU wide and its head was at 128.
    # Fill the redundant opening flush, with the arch proud of the
    # plaster face. The name stays above the shutter, not across it.
    m.structural((-624, -432, 0), (-600, -336, 128), ASHLAR)
    m.prop(casting("remittance"), (-600, -384, 0), -90)
    enamel(m, "counter", (-596, -384, 149), "east", 87, 20, thickness=4)
    m.prop("props_c17/light_cagelight02_on", (-600, -320, 116), solid=0)
    m.lamp((-540, -346, 104), (235, 224, 185), 62, 149)
    m.finish()
