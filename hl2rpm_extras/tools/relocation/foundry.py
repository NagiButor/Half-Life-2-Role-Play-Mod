"""Build West Station's authored castings via Blender, SMD and StudioMDL.

The bpy interpreter is separate from the mapper's Python installation.
Set CITY27_BLENDER_PYTHON to a Python with bpy (5.2 LTS) or set
CITY27_BLENDER to the Blender executable. Rebuilds keep editable .blend,
QC, body, collision and LOD sources under the map build directory.
"""
from __future__ import annotations

import json
import os
from pathlib import Path
import struct
import subprocess
import sys

from issue_display import PANELS

# Refer to the player's mounted materials. The wrappers let lit studio
# geometry share a surface with the adjacent lightmapped world brushes.
SURFACES = {
    **{"signal_"+code: ("models/city27/west_signal_"+code, "glass") for code in PANELS},
    "cutstone": ("stone/stonewall050a", "concrete"),
    "socle": ("stone/stonewall050d", "concrete"),
    "mill_red": ("metal/metalwall013a", "metal"),
    "roll_iron": ("metal/metalshutters001a", "metal"),
    "ticking": ("models/props_c17/furnituremattress002a", "cloth"),
    "homespun": ("models/props_c17/furniturefabric003a", "cloth"),
    "workcoat": ("models/humans/female/group01/citizen_sheet", "cloth"),
    "bottle_glass": ("models/props_junk/glassbottle01a", "glass"),
    "pressed_tin": ("models/props_junk/popcan02a", "metal"),
    "mandate": ("props/paperposter003a", "paper"),
    "menders": ("models/city27/west_menders", "paper"),
    "slips": ("models/city27/west_slips", "paper"),
    "weighbill": ("models/city27/west_weighbill", "paper"),
    "rose_plaster": ("plaster/plasterwall036a", "plaster"),
    "limewash": ("plaster/plasterwall003b", "plaster"),
    "north_light": ("glass/glasswindow037c", "glass"),
    "bath_glass": ("glass/glasswindow032a", "glass"),
    "pest_render": ("plaster/plasterwall005a", "plaster"),
    "pest_glass": ("glass/glasswindow037a", "glass"),
    "verdigris": ("metal/metalroof003a", "metal"),
    "well_blue": ("metal/metaldoor009a", "metal"),
    "bowser": ("models/props_wasteland/coolingtank02_skin2", "metal"),
    "rill": ("models/debug/debugwhite", "water"),
    "aggregate": ("concrete/concretewall001a", "concrete"),
    "potting": ("nature/dirtfloor009c", "dirt"),
    "cab_oak": ("wood/woodwall043a", "wood"),
    "sleeper": ("wood/woodwall043a", "wood"),
    "joinery": ("wood/woodwall050a", "wood"),
    "casein": ("wood/woodwall050a", "wood"),
    "linden": ("wood/woodwall050a", "wood"),
    "earthenware": ("tile/tileroof004a", "tile"),
    "keeper_brick": ("brick/brickwall003a", "concrete"),
    "walnut": ("models/props_c17/furniturecupboard001a", "wood"),
    "booking_oak": ("models/props_c17/furniturecupboard001a", "wood"),
    "ferrule": ("metal/metalwall086a", "metal"),
    "opal": ("models/props_c17/lamppost03a_glow", "glass"),
    "porcelain": ("metal/metalwall086a", "metal"),
    "press_cream": ("metal/metalwall086a", "metal"),
    "press_red": ("metal/metalwall013a", "metal"),
    "press_page": ("models/props_c17/paper01", "paper"),
    "press_notes": ("models/city27/west_press_notes", "paper"),
    "zinc": ("metal/metalroof002a", "metal"),
    "tin": ("metal/metalwall077a", "metal"),
    "oxidised": ("models/props_trainstation/trainstation_ornament001", "metal"),
    "enamel": ("models/props_c17/handrailmetal002a", "metal"),
    "newsprint": ("models/props_c17/paper01", "paper"),
    "dressing": ("metal/metalwall086a", "cloth"),
    "armour": ("metal/metalcombine002", "metal"),
    "wired": ("glass/glasswindow007a", "glass"),
    "shutter": ("metal/metalshutters001a", "metal"),
    "dispatch": ("props/paperposter005a", "paper"),
    "union": ("props/paperposter003b", "paper"),
    "herald": ("props/paperposter002b", "paper"),
    "bird": ("props/paperposter001b", "paper"),
    "paste": ("props/paperposter008a", "paper"),
    "cab_note": ("models/city27/west_cab_note", "paper"),
    "transfer": ("props/paperposter003a", "paper"),
}
PROFILES = {
    "porch": ("metal", (480, 1100), True),
    "marquise": ("metal", (760, 1520), False),
    "fan87": ("metal", (490, 960), False),
    "fan112": ("metal", (490, 960), False),
    "baluster": ("metal", (490, 1000), True),
    "return_rail": ("metal", (490, 1080), True),
    "latch": ("metal", (310, 700), False),
    "lantern": ("concrete", (990, 1930), False),
    "dormer": ("concrete", (940, 1720), False),
    "loge": ("concrete", (900, 1700), False),
    "apron": ("metal", (850, 1700), False),
    "pier": ("concrete", (420, 830), True),
    "jamb": ("wood", (330, 710), False),
    "booking_lamp": ("metal", (360, 690), True),
    "booking_cap": ("metal", (340, 645), True),
    "booking_name": ("metal", (815, 1560), False),
    "booking_span": ("metal", (627, 1180), False),
    "booking_exchange": ("wood", (391, 728), False),
    "booking_lantern": ("metal", (588, 1024), False),
    "booking_gate": ("metal", (320, 718), True),
    "news_roof": ("metal", (770, 1670), True),
    "news_name": ("metal", (811, 1630), False),
    "news_display": ("metal", (580, 1260), False),
    "news_board": ("wood", (490, 1000), False),
    "teller": ("wood", (460, 905), False),
    "bridge_rail": ("metal", (585, 1340), False),
    "sorting_frame": ("wood", (285, 495), False),
    "parcel_light": ("metal", (508, 1150), False),
    "viaduct_bow": ("metal", (586, 1370), False),
    "bridge_vent": ("metal", (492, 1080), False),
    "winding_gear": ("metal", (330, 595), False),
    "dressing_case": ("metal", (236, 395), False),
    "field_tray": ("metal", (246, 414), False),
    "bill_column": ("metal", (532, 1410), True),
    "cab_column": ("metal", (574, 1476), True),
    "register_arm": ("metal", (550, 1360), False),
    "remittance": ("concrete", (421, 1024), True),
    "register_case": ("concrete", (421, 1024), True),
    "bonded": ("concrete", (440, 990), True),
    "coach_rail": ("metal", (379, 726), True),
    "parcel_scale": ("metal", (315, 753), True),
    "claim_tag": ("paper", (129, 285), False),
    "coach_socket": ("metal", (238, 505), False),
    "heating_return": ("metal", (192, 434), False),
    "duty_board": ("wood", (205, 454), False),
    "stair_loop": ("metal", (310, 690), True),
    "service_rail": ("metal", (227, 524), True),
    "dial_hour": ("metal", (284, 642), False),
    "dial_minute": ("metal", (284, 642), False),
    "writing_desk": ("wood", (186, 474), True),
    "bearing_girder": ("metal", (665, 1280), False),
    "issue_barrier": ("metal", (412, 1146), True),
    "issue_plate": ("metal", (395, 855), False),
    "issue_standard": ("cloth", (512, 1250), False),
    "issue_screen": ("glass", (486, 1132), False),
    "issue_cradle": ("metal", (486, 1132), False),
    "notice_frame": ("metal", (812, 1610), False),
    "cab_garden": ("concrete", (454, 1068), True),
    "blue_tie": ("cloth", (440, 628), False),
    "switch_lights": ("glass", (810, 1780), False),
    "switch_steps": ("glass", (772, 1640), False),
    "switch_dial": ("concrete", (675, 1380), False),
    "switch_crown": ("metal", (1120, 2210), False),
    "switch_shelter": ("metal", (527, 1008), False),
    "switch_grille": ("metal", (572, 1280), False),
    "hotel_bow": ("concrete", (842, 1740), False),
    "hotel_lights": ("glass", (762, 1560), False),
    "hotel_service": ("glass", (674, 1420), False),
    "hotel_shutters": ("wood", (622, 1265), False),
    "hotel_vane": ("metal", (815, 1670), False),
    "studio_sashes": ("glass", (866, 1720), False),
    "studio_wings": ("plaster", (730, 1610), False),
    "studio_attic": ("concrete", (825, 1605), False),
    "studio_roof": ("metal", (823, 1900), False),
    "studio_door": ("wood", (471, 1150), False),
    "studio_case": ("wood", (354, 816), False),
    "platform_sash": ("metal", (430, 910), False),
    "shed_standard": ("concrete", (412, 984), True),
    "requisition": ("metal", (630, 1420), False),
    "validator": ("metal", (435, 914), True),
    "return_hatch": ("metal", (320, 582), False),
    "vial_press": ("metal", (235, 430), False),
    "pocket_pull": ("metal", (184, 386), False),
    "skew_arch": ("concrete", (900, 2100), False),
    "cable_chase": ("metal", (370, 735), False),
    "allotment_eaves": ("wood", (765, 1650), False),
    "seed_frame": ("metal", (460, 1210), False),
    "kitchen_canopy": ("metal", (337, 740), False),
    "wash_trays": ("metal", (176, 375), False),
    "pump_lantern": ("metal", (1080, 2440), False),
    "quarry_roof": ("metal", (1030, 2700), False),
    "quarry_deck": ("metal", (774, 1610), False),
    "quarry_tail": ("metal", (881, 2150), False),
    "quarry_sash": ("metal", (584, 1490), False),
    "quarry_span": ("metal", (1480, 3620), True),
    "quarry_bent_low": ("metal", (910, 2070), False),
    "quarry_bent_high": ("metal", (1150, 2820), False),
    "quarry_standard": ("metal", (830, 2470), True),
    "quarry_hopper": ("metal", (1580, 3880), True),
    "quarry_head": ("metal", (1270, 3290), True),
    "quarry_throat": ("metal", (713, 1710), True),
    "quarry_mast": ("metal", (513, 1520), False),
    "quarry_spur": ("metal", (248, 645), False),
    "water_pillar": ("metal", (315, 899), True),
    "water_handle": ("metal", (248, 599), False),
    "water_jet": ("water", (174, 412), False),
    "quay_brow": ("concrete", (894, 1940), False),
    "quay_screen": ("metal", (513, 1402), False),
    "quay_type": ("metal", (429, 941), False),
    "quay_order": ("paper", (385, 962), False),
    "quay_tag": ("metal", (165, 469), False),
    "quay_jar": ("glass", (136, 384), False),
    "bank_oriel": ("plaster", (723, 1616), False),
    "bank_lantern": ("metal", (956, 1930), False),
    "bank_balcony": ("metal", (567, 1492), False),
    "bank_marquee": ("metal", (428, 1054), False),
    "bank_grille": ("metal", (318, 877), False),
    "bank_casement": ("wood", (524, 1229), False),
    "bank_shoe": ("metal", (315, 839), False),
    "gantry_column": ("metal", (398, 1038), False),
    "gantry_knee": ("metal", (293, 739), False),
    "gantry_fan": ("wood", (409, 806), False),
    "gantry_light": ("wood", (433, 889), False),
    "gantry_single": ("wood", (251, 631), False),
    "gantry_paired": ("wood", (302, 716), False),
    "gantry_frost": ("wood", (312, 709), False),
    "gantry_blind": ("wood", (418, 842), False),
    "gantry_door": ("wood", (340, 724), False),
    "gantry_hooks": ("wood", (180, 457), False),
    "gantry_letters": ("metal", (190, 423), False),
    "gantry_copy": ("paper", (210, 400), False),
    "gantry_verandah": ("metal", (461, 1024), False),
    "gantry_flight": ("metal", (385, 833), False),
    "gantry_long": ("metal", (431, 903), False),
    "gantry_short": ("metal", (398, 810), False),
    "gantry_return": ("metal", (338, 741), False),
    "gantry_turn": ("metal", (381, 779), False),
    "gantry_outside": ("metal", (438, 943), False),
    "gantry_well": ("metal", (327, 785), False),
    "gantry_half": ("metal", (320, 749), False),
    "gantry_end": ("metal", (320, 749), False),
    "drying_cot": ("metal", (253, 571), True),
    "drying_jacket": ("cloth", (192, 509), False),
    "drying_airer": ("metal", (174, 475), False),
    "drying_towels": ("cloth", (186, 471), False),
    "drying_return": ("metal", (649, 1229), False),
    "drying_supply": ("metal", (284, 600), False),
    "water_crook": ("metal", (641, 1380), False),
    "water_cistern": ("metal", (701, 1810), True),
    "keeper_eaves": ("wood", (930, 2160), False),
    "keeper_eye": ("concrete", (477, 1188), False),
    "keeper_case": ("wood", (358, 1084), False),
    "keeper_escape": ("wood", (358, 1084), False),
    "keeper_door": ("wood", (358, 1084), False),
    "keeper_elbow": ("metal", (270, 720), False),
    "keeper_valve": ("metal", (238, 525), False),
    "keeper_exchange": ("wood", (311, 750), False),
    "keeper_leads": ("metal", (430, 1070), False),
}
HERE = Path(__file__).resolve().parent
AUTHOR = HERE / "station_iron.py"
PREFIX = "models/city27/west_"
ROSE = "city27/west/smoke_glass"
PARTS = (".mdl", ".vvd", ".dx90.vtx")


def path(key):
    if key not in PROFILES:
        raise KeyError(key)
    return PREFIX + key + ".mdl"


def used(report):
    return [key for key in PROFILES if path(key) in report["models"]]


def files(keys):
    if not keys:
        return
    if "apron" in keys:
        yield "materials/"+ROSE+".vmt"
    for key in keys:
        for ext in PARTS + ((".phy",) if PROFILES[key][2] else ()):
            yield PREFIX + key + ext
    frames = ("keeper_door", "keeper_case", "keeper_escape")
    woodwork = (*frames,"keeper_eaves")
    exclusive = {"transfer": ("requisition",),
                 "mill_red": tuple(k for k in PROFILES if k.startswith("quarry_")),
                 "roll_iron": ("quarry_span",),
                 "well_blue": ("water_pillar","water_handle","water_cistern","gantry_letters"),
                 "casein": ("gantry_light","gantry_single","gantry_paired",
                            "gantry_frost","gantry_blind","gantry_door","gantry_letters","gantry_copy"),
                 "linden": ("studio_sashes","studio_case","gantry_blind","gantry_door"),
                 "mandate": ("quay_order",), "menders": ("gantry_copy","gantry_hooks"),
                 "slips": ("writing_desk",),
                 "ticking": ("studio_sashes","drying_cot","drying_towels"),
                 "homespun": ("drying_cot","drying_towels","blue_tie"),
                 "workcoat": ("drying_jacket",),
                 "bottle_glass": ("quay_jar",), "pressed_tin": ("quay_jar",),
                 "rose_plaster": ("studio_wings","quay_brow",),
                 "limewash": ("booking_lantern","switch_lights","switch_steps","switch_dial","hotel_bow","hotel_lights","hotel_service","studio_roof","studio_wings","studio_attic","quay_brow","quay_screen","quay_type","bank_oriel",
                              "bank_lantern","bank_balcony","bank_casement"),
                 "bath_glass": ("studio_roof","quay_brow","quay_screen","bank_marquee"),
                 "pest_render": ("hotel_bow","bank_oriel","bank_lantern"),
                 "north_light": ("switch_lights","switch_steps","switch_grille","studio_sashes"),
                 "pest_glass": ("switch_lights","hotel_lights","hotel_service","studio_roof","studio_wings","studio_attic","studio_door","bank_oriel","bank_lantern","bank_casement"),
                 "verdigris": ("switch_dial","switch_crown","switch_shelter","studio_wings","studio_sashes","studio_roof","bank_oriel","bank_lantern","bank_marquee"),
                 "bowser": ("water_cistern",),
                 "rill": ("water_jet",),
                 "aggregate": ("cab_garden",), "potting": ("cab_garden",),
                 "cab_oak": ("cab_garden",),
                 "sleeper": ("seed_frame","quarry_roof",*woodwork),
                 "joinery": ("hotel_lights","hotel_service","hotel_shutters","studio_roof","studio_wings","studio_attic","allotment_eaves","keeper_eye","keeper_valve","keeper_exchange",
                             "quay_brow","quay_screen","bank_oriel","bank_lantern","bank_casement","gantry_fan","gantry_light","gantry_hooks",*woodwork),
                 "earthenware": ("keeper_eye",*woodwork),
                 "keeper_brick": frames,
                 "booking_oak": ("jamb", "teller", "booking_exchange"),
                 "ferrule": ("booking_gate","booking_lantern","booking_exchange","switch_shelter","latch","booking_span","jamb", "teller", "booking_lamp", "booking_cap"),
                 "opal": ("booking_lamp",), "porcelain": ("switch_crown","switch_shelter","booking_name","booking_exchange"),
                 "press_cream": ("news_roof", "news_display"), "press_red": ("news_name",),
                 "press_page": ("news_display",),
                 "press_notes": ("news_display", "news_board"),
                 "weighbill": ("parcel_scale", "claim_tag"),
                 "newsprint": ("studio_case","claim_tag", "parcel_scale", "sorting_frame", "field_tray", "register_case", "keeper_exchange"),
                 "wired": ("register_case", "remittance", "bonded"),
                 "dispatch": ("register_case","quay_tag","issue_standard","news_display","cab_column"), "shutter": ("remittance",),
                 "dressing": ("dressing_case", "field_tray", "return_hatch", "seed_frame", "wash_trays", "issue_standard"),
                 "armour": ("register_arm","water_pillar","quay_tag","validator","issue_plate","issue_cradle","notice_frame"),
                 "union": ("bill_column",), "herald": ("bill_column",), "bird": ("bill_column","notice_frame","cab_column"),
                 "paste": ("cab_column",), "cab_note": ("cab_column",)}
    for code in PANELS:
        exclusive["signal_"+code] = ("issue_screen",)
        if "issue_screen" in keys:
            yield "materials/"+PREFIX+"signal_"+code+".vtf"
    if "parcel_scale" in keys or "claim_tag" in keys:
        yield "materials/"+PREFIX+"weighbill.vtf"
    if "news_display" in keys or "news_board" in keys:
        yield "materials/"+PREFIX+"press_notes.vtf"
    if "cab_column" in keys:
        yield "materials/"+PREFIX+"cab_note.vtf"
    if "writing_desk" in keys:
        yield "materials/"+PREFIX+"slips.vtf"
    for name in SURFACES:
        if name not in exclusive or any(owner in keys for owner in exclusive[name]):
            yield "materials/" + PREFIX + name + ".vmt"
            if name == "menders":
                yield "materials/" + PREFIX + name + ".vtf"


def wrappers(game):
    gable = game / ("materials/"+ROSE+".vmt")
    gable.parent.mkdir(parents=True, exist_ok=True)
    # The original gable is self-lit. A closed shed without a working
    # light circuit should go dark at night, including its alpha panes.
    gable.write_text(
        '"LightmappedGeneric"\n{\n'
        '    "$basetexture" "building_template/building_trainstation_window002e"\n'
        '    "$surfaceprop" "glass"\n}\n', encoding="ascii", newline="\n")
    folder = game / "materials" / PREFIX
    folder.parent.mkdir(parents=True, exist_ok=True)
    for name, (tex, surface) in SURFACES.items():
        path_out = folder.with_name(folder.name+name+".vmt")
        # The yellow sheet has a bright green ink channel in the original
        # VTF. Age the paper here, without changing the shared HL2 poster.
        tint = '    "$color2" "[0.63 0.61 0.56]"\n' if name == "union" else ""
        if name == "booking_oak":
            tint = '    "$color2" "[0.57 0.68 0.77]"\n'
        if name == "ferrule":
            tint = '    "$color2" "[0.83 0.57 0.25]"\n    "$phong" "1"\n    "$phongexponent" "26"\n'
        if name == "opal":
            tint = '    "$selfillum" "1"\n    "$selfillumtint" "[0.49 0.405 0.286]"\n'
        if name.startswith("signal_"):
            tint = ('    "$selfillum" "1"\n'
                    '    "$selfillumtint" "[0.71 0.79 0.83]"\n')
        if name == "press_red":
            tint = '    "$color2" "[1 0.68 0.47]"\n'
        if name == "press_page":
            tint = '    "$color2" "[0.74 0.72 0.64]"\n'
        if name == "press_cream":
            tint = '    "$color2" "[0.86 0.85 0.73]"\n'
        if name == "porcelain":
            tint = '    "$color2" "[1 0.94 0.78]"\n'
        if name == "rill":
            # Light with the same local sources as the handle and drain.
            # Scroll only the variation in the stream. Keep the water
            # legible against both the shade and sunlit paving.
            tint = ('    "$color2" "[0.46 0.63 0.75]"\n    "$translucent" "1"\n'
                    '    "$alpha" ".69"\n    "$detail" "effects/splash2"\n'
                    '    "$detailblendfactor" ".68"\n    "$detailscale" "1"\n'
                    '    "Proxies"\n    {\n        "TextureScroll"\n        {\n'
                    '            "texturescrollvar" "$detailtexturetransform"\n'
                    '            "texturescrollrate" "1.52"\n'
                    '            "texturescrollangle" "90"\n        }\n    }\n')
        if name == "north_light":
            # The glazed box sees the sky over the tram tracks. It is
            # not a lamp and does not share the flat sash VMT upstairs.
            tint = ('    "$envmap" "env_cubemap"\n'
                    '    "$envmaptint" "[0.14 0.18 0.21]"\n'
                    '    "$envmapfresnel" "1"\n')
        if name == "linden":
            tint = '    "$color2" "[0.26 0.45 0.39]"\n'
        if name == "wired":
            # A covered fanlight over a boarded-up room. Keep the wire
            # pattern in the putty without looking into the solid wall.
            tint = '    "$color2" "[0.48 0.52 0.58]"\n'
        path_out.write_text(
            f'"VertexLitGeneric"\n{{\n    "$basetexture" "{tex}"\n'
            f'{tint}    "$surfaceprop" "{surface}"\n}}\n',
            encoding="ascii", newline="\n")


def author_cmd(folder, keys):
    argv = [str(folder.resolve()), *keys]
    blender = os.getenv("CITY27_BLENDER")
    if blender:
        return [blender, "-b", "--factory-startup", "--python-exit-code", "2",
                "--python", str(AUTHOR), "--", *argv]
    return [os.getenv("CITY27_BLENDER_PYTHON", sys.executable), str(AUTHOR), *argv]


# Interior clearance is part of the gameplay contract for these castings.
COMPOUND_HULLS = {"booking_gate": 3, "stair_loop": 3, "parcel_scale": 3, "coach_rail": 4, "quarry_throat": 4,
                  "cab_garden": 2, "water_cistern": 2}


def studio(folder, key, game, bindir, env):
    surf, lods, solid = PROFILES[key]
    root = "west_"+key
    base = folder / root
    qc = base.with_suffix(".qc")
    pieces = "    $concave\n" if key in COMPOUND_HULLS else ""
    collision = (f'$collisionmodel "{root}_phys.smd"\n'
                 '{\n'+pieces+'    $mass 200\n    $inertia 2\n}\n') if solid else ""
    mode, anim = "$staticprop\n", '$sequence "idle" "still.smd" fps 1\n'
    if key == "water_jet":
        from water_jet import rig
        mode, anim = rig(folder, root)
    if key == "issue_screen":
        from issue_raster import texturegroup
        mode = ""
        anim += texturegroup()
    qc.write_text(
        f'$modelname "city27/{root}.mdl"\n{mode}$origin 0 0 0 -90\n'
        f'$body "{key}" "{root}.smd"\n$cdmaterials "models/city27"\n'
        f'$surfaceprop "{surf}"\n{anim}'
        + "".join(f'$lod {d}\n{{\n    replacemodel "{root}.smd" "{root}_{n}.smd"\n}}\n'
                  for n, d in enumerate(lods, 1)) + collision,
        encoding="ascii", newline="\n")
    log = base.with_suffix(".log")
    with log.open("wb") as dst:
        p = subprocess.run([str(bindir/"studiomdl.exe"), "-game", str(game),
                            "-nop4", str(qc.resolve())], cwd=folder, env=env,
                           stdout=dst, stderr=subprocess.STDOUT)
    data = log.read_text(errors="replace")
    if p.returncode or "ERROR" in data or "too many" in data.lower():
        raise RuntimeError(f"StudioMDL {key}\n{data[-1500:]}")
    if key in COMPOUND_HULLS:
        expected = f"Model has {COMPOUND_HULLS[key]} convex sub-parts"
        if expected not in data or "building single convex" in data:
            raise RuntimeError(f"Bad collision in {key}: expected {expected}. See {log}")
    sums = set()
    for ext, offset in zip(PARTS, (8, 8, 16)):
        with (game/(PREFIX+key+ext)).open("rb") as stream:
            stream.seek(offset)
            sums.add(struct.unpack("<I", stream.read(4))[0])
            if ext == ".vvd":
                count, high, mid, low = struct.unpack("<4i", stream.read(16))
                if count != 3 or not high > mid > low > 0:
                    raise ValueError(f"Lost LOD in {key}: {count}, {high}, {mid}, {low}")
    if solid:
        with (game/(PREFIX+key+".phy")).open("rb") as stream:
            size, _, solids, crc = struct.unpack("<4I", stream.read(16))
        if size != 16 or solids != 1:
            raise ValueError(f"Collision failure in {key}")
        sums.add(crc)
    if len(sums) != 1:
        raise ValueError(f"MDL/VVD/VTX/PHY mismatch for {key}")
    print(root, high, mid, low, "vertices", "hull" if solid else "detail", flush=True)


def inspect_arcade(bsp, step):
    """The closed panels must really isolate one room from the street.

    VBSP removes the portal brush models. Match the three numbered controls
    with the two directional records for each opening in the area lump.
    """
    import re

    blocks = [dict(re.findall(r'"([^"]*)"\s*"([^"]*)"', block))
              for block in bytes(bsp.read(0)).decode("latin1").split("}")]
    windows = {}
    for side in ("west", "centre", "east"):
        name = "ws_screen_"+side
        panels = [e for e in blocks if e.get("targetname") == name]
        gates = [e for e in blocks if e.get("target") == name and
                 e.get("classname") == "func_areaportalwindow"]
        if (len(panels) != 1 or len(gates) != 1 or panels[0].get("solidity") != "1"
                or panels[0].get("classname") != "func_brush"
                or not panels[0].get("model", "").startswith("*")):
            raise ValueError(f"Missing or obstructed window {name}")
        gate = gates[0]
        number = int(gate.get("portalnumber", 0))
        if (number <= 0 or number in windows or float(gate["TranslucencyLimit"]) != 0
                or not 0 < float(gate["FadeStartDist"]) < float(gate["FadeDist"])):
            raise ValueError(f"Invalid fade or portal number for {name}")
        windows[number] = side

    reveals = {"west": (-381, -207, 49, 180), "centre": (-112, 112, 32, 180),
               "east": (207, 381, 49, 180)}
    return inspect_openings(bsp, windows, reveals, step+10, step+32)


def inspect_openings(bsp, windows, reveals, front, back):
    """Check the actual portal cut in both directions, not just area IDs.

    VBSP can give adjacent windows valid controls and disjoint area
    records but the same convex hull across all of the masonry.
    """
    areas = list(bsp.rows(20, "2i"))
    portals = list(bsp.rows(21, "4Hi"))
    points = list(bsp.rows(41, "3f"))
    pairs = {number: [] for number in windows}
    for area, (count, offset) in enumerate(areas):
        for number, other, start, size, plane in portals[offset:offset+count]:
            if number not in pairs:
                continue
            if (area == other or not 0 < other < len(areas) or not area
                    or size < 3 or start+size > len(points)):
                raise ValueError(f"Bad opening for {windows[number]}")
            pairs[number].append((area, other, points[start:start+size]))
    rooms, planes = set(), {}
    for num, edges in pairs.items():
        name = windows[num]
        if len(edges) != 2 or edges[0][:2] != edges[1][:2][::-1]:
            raise ValueError(f"Unsealed window at {name}")
        rooms.update(edges[0][:2])
        left, right, bottom, top = reveals[name]
        for _, _, winding in edges:
            y = winding[0][1]
            corners = {(x, y, z) for x in (left, right) for z in (bottom, top)}
            if (len(winding) != 4 or set(winding) != corners or not front < y < back
                    or planes.setdefault(name, y) != y):
                raise ValueError(f"Incorrect portal cut at {name}: {winding}")
    if len(rooms) != 2:
        raise ValueError("The windows do not serve the same two areas")
    if set(planes) != set(reveals) or len(set(planes.values())) != len(windows):
        raise ValueError("Missing or coplanar window cuts")
    return {"areas": sorted(rooms), "panels": list(windows.values()), "depths": planes}


def inspect_frontage(path, approach):
    """Detect a solid proxy shadow across a daylight window or door."""
    from statistics import median
    from surface_check import Map

    materials = {ROSE: "gable", "metal/metaldoor001a": "doors", "glass/glasswindow008a": "windows"}
    groups = {k: [] for k in materials.values()}
    bsp = Map(path)
    for face in bsp.faces(hdr=True):
        if face.mat not in materials or face.normal[1] > -.99:
            continue
        if not all(abs(x) <= 449 and abs(y-approach) < 9 for x, y, _ in face.verts):
            continue
        groups[materials[face.mat]].extend(bsp.irradiance(face.index))
    report = {}
    for label, samples in groups.items():
        if not samples:
            raise ValueError(f"No HDR samples at station {label}. Check the frontage material and position.")
        report[label] = dict(luxels=len(samples), black=samples.count(0.), median=median(samples))
        # This is a sun-facing daylight bake. Flag only catastrophic loss
        # of irradiance. The corresponding in-game check is still required.
        if report[label]["median"] < .25:
            raise ValueError(f"Dark station {label}: {report[label]}. Check VRAD prop shadows.")
    return report


def build(folder, game, bindir, env, keys):
    if not keys:
        return
    folder.mkdir(exist_ok=True, parents=True)
    log = folder/"blender.log"
    with log.open("wb") as dst:
        p = subprocess.run(author_cmd(folder, keys), cwd=HERE, env=env,
                           stdout=dst, stderr=subprocess.STDOUT)
    if p.returncode or not (folder/"western.blend").is_file():
        raise RuntimeError(log.read_text(errors="replace")[-1700:])
    report = json.loads((folder/"cutlist.json").read_bytes())
    wrappers(game)
    if "parcel_scale" in keys or "claim_tag" in keys:
        from signshop import weighbill, np, write_vtf
        sheets = np.array(weighbill().convert("RGBA"))
        write_vtf(str(game / ("materials/"+PREFIX+"weighbill.vtf")), sheets, 0x10, False)
    if "news_display" in keys or "news_board" in keys:
        from postal_paper import postal_atlas
        from signshop import inscription, np, write_vtf
        sheets = np.array(postal_atlas(inscription).convert("RGBA"))
        write_vtf(str(game / ("materials/"+PREFIX+"press_notes.vtf")), sheets, 0x10, False)
    if "cab_column" in keys:
        from cab_post import handbill
        from signshop import np, write_vtf
        image = np.array(handbill().convert("RGBA"))
        write_vtf(str(game / ("materials/"+PREFIX+"cab_note.vtf")), image, 0x10, False)
    if "issue_screen" in keys:
        from issue_raster import raster
        from signshop import write_vtf
        for code in PANELS:
            target = game / ("materials/"+PREFIX+"signal_"+code+".vtf")
            write_vtf(str(target), raster(code), 0x10, True)
    if "writing_desk" in keys:
        from signshop import counter_pads, np, write_vtf
        sheets = np.array(counter_pads().convert("RGBA"))
        write_vtf(str(game / ("materials/"+PREFIX+"slips.vtf")), sheets, 0x10, False)
    if "gantry_copy" in keys or "gantry_hooks" in keys:
        from signshop import alterations_cards, np, write_vtf
        sheets = np.array(alterations_cards().convert("RGBA"))
        write_vtf(str(game / ("materials/"+PREFIX+"menders.vtf")), sheets, 0x10, False)
    for key in keys:
        if not report[key][0] > report[key][1] > report[key][2] > 0:
            raise ValueError(f"Check triangle counts for {key}")
        studio(folder, key, game, bindir, env)
