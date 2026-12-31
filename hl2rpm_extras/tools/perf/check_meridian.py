"""Image checks for Meridian's fixed-camera and gameplay fixtures.
Feed this command one or more run directories produced by meridian.py.
The checks use Pillow for JPEG decoding. No perceptual model or network.
"""
import argparse
import json
import re
from pathlib import Path

from meridian import HERE, steps


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def measure_lamps(image):
    # Rectangles on the cold lamp's pool and the wall behind the warm lamp,
    # away from the shadow edges. Fractions assume a 16:9 view, FOV 90.
    from PIL import ImageStat
    w, h = image.size

    def average(x, y, dx, dy):
        box = (round(w*x), round(h*y), round(w*(x+dx)), round(h*(y+dy)))
        return ImageStat.Stat(image.crop(box)).mean
    return (average(.12, .50, .13, .145), average(.754, .349, .084, .18))


def verify_lamps(values):
    cold_off, warm_off = values['coldoff'], values['warmoff']
    first = values['pair0Lamp2']
    drop = (first[0][2] - cold_off[0][2], first[1][0] - warm_off[1][0])
    require(min(drop) > 20, 'Each lamp must darken its own side when disabled')
    require(abs(cold_off[1][0] - first[1][0]) < 12 and abs(warm_off[0][2] - first[0][2]) < 12,
            'One of the lights disappeared when the other one was disabled')
    for label, (cold, warm) in values.items():
        if label in ('coldoff', 'warmoff', 'away'):
            continue
        require(cold[2] - cold[0] > 10 and warm[0] - warm[2] > 35, f'Lamp colour missing at {label}')
        require(abs(first[0][2] - cold[2]) < 15 and abs(first[1][0] - warm[0]) < 15,
                f'Brightness changed at {label}')
    return {'cold_drop_blue': round(drop[0], 2), 'warm_drop_red': round(drop[1], 2),
            'checks': len(values) - 1}


def blue_pixels(image):
    # In this locked view the opening between the steel beams contains a
    # patch of sky. Empty scattering LUTs yield grey gaps between clouds.
    tile = image.resize((640, 360)).crop((29, 56, 289, 191))
    pixels = tile.get_flattened_data() if hasattr(tile, 'get_flattened_data') else tile.getdata()
    return sum(1 for r, g, b in pixels if g > 130 and b > 165 and g > r + 3 and b > r + 17)


def verify_sky(values):
    counts = [value for label, value in values.items() if 'H1P1' in label]
    require(len(counts) == 3, 'Missing HDR reference or return view')
    require(min(counts) > 350 and min(counts) > .33 * max(counts),
            f'Atmosphere did not survive a resize at a fixed time of day, blue samples {counts}')
    return {'blue_samples': counts}


def verify_frame_sizes(sizes, width, height):
    native = (str(width), str(height))
    scaled = tuple(str(max(64, int(n * .75 + .5) & ~1)) for n in (width, height))
    require(len(sizes) >= 2 and sizes[-2:] == [native, scaled],
            f'Expected native frame then 75% resolution, observed {sizes[-2:]}')


def verify_station_metrics(report):
    require(report['sky_texels'] == 6144 and not report['sky_misses'],
            'Sky palette differs from the full-face reference')
    require(report['screen_std'] > 7 and report['screen_delta'] > 1,
            'The monitor is blank or did not advance')
    require(report['glass_pixels'] > 650, 'No glass material at the test facade')
    require(report['pcc_fraction'] > .4 and report['raw_fraction'] > .6,
            'No parallax projection, or the raw probe did not bypass it')
    require(report['reflection_delta'] > 1 and report['projection_delta'] > .5,
            'The actual facade reflection did not change')
    require(report['fog_delta'] > 1, 'Authored fog did not reach the distant street')
    require(report['storm_delta'] > 2 and report['night_delta'] > 10,
            'The sky did not change with weather and clock')
    return report


def measure_station(images, log):
    from PIL import ImageChops, ImageStat
    verify = re.search(r'^\[sky-art\] verified \S+ hdr=[01] samples=1088 texels=(\d+) mismatches=(\d+)', log, re.M)
    require(verify, 'Sky reference check did not run')
    def diff(a, b, crop=None):
        delta = ImageChops.difference(images[a], images[b]).convert('L')
        return ImageStat.Stat(delta.crop(crop) if crop else delta).mean[0]
    # Camera panel on the pillar, far half of the plaza, strip of open sky.
    panel = (265, 128, 278, 171)
    plaza = (285, 106, 454, 195)
    sky = (212, 6, 351, 81)
    screen_delta = diff('monitor_on', 'monitor_next', panel)
    screen_std = ImageStat.Stat(images['monitor_on'].crop(panel).convert('L')).stddev[0]
    # Pick only pixels that the G-buffer explicitly tags as facade glass.
    def pixels(key):
        return images[key].crop((51, 0, 277, 224)).tobytes()
    mask = pixels('glass_mask')
    ids = [k for k in range(0, len(mask), 3)
           if mask[k] > 215 and mask[k+1] < 45 and mask[k+2] < 45]
    box, cube = pixels('pcc_box'), pixels('cube')
    count = max(1, len(ids))
    projected = sum(box[i+1] > box[i+2]+70 for i in ids) / count
    raw = sum(cube[i+2] > cube[i+1]+70 for i in ids) / count
    def change(key):
        before, after = pixels(key), pixels('projected')
        return sum(abs(before[i+j]-after[i+j]) for i in ids for j in range(3))/(3*count)
    return dict(sky_texels=int(verify[1]), sky_misses=int(verify[2]), screen_std=screen_std,
                screen_delta=screen_delta, glass_pixels=len(ids), pcc_fraction=projected,
                raw_fraction=raw, reflection_delta=change('disabled'), projection_delta=change('raw'),
                fog_delta=diff('weather','original',plaza), storm_delta=diff('rain','original',sky),
                night_delta=diff('rain','night',sky))


def measure_storm(images):
    """Fixed sky patch away from the tower. Exclude rain streaks via the route."""
    import statistics
    result = {}
    for label in [f'b{i}' for i in range(8)] + ['partlycloudy', 'cumulus']:
        sky = images[label].crop((114, 14, 299, 163))
        data = sky.get_flattened_data() if hasattr(sky, 'get_flattened_data') else sky.getdata()
        values = [sum(pixel) / 3 for pixel in data]
        result[label] = (round(sum(l > 211 for l in values) / len(values), 5),
                         round(statistics.pstdev(values), 2))
    return result


def verify_storm(metrics):
    samples = [metrics[f'b{i}'] for i in range(8)]
    require(max(fraction for fraction, _ in samples) < .017,
            'Bright gaps in the thunderstorm bank')
    require(min(contrast for _, contrast in samples) > 7, 'Flat or missing storm clouds')
    require(min(metrics[k][0] for k in ('partlycloudy', 'cumulus')) > .045,
            'The storm layer also obscured the fair-weather highlights')
    return dict(storm_max_bright=max(p[0] for p in samples),
                storm_min_contrast=min(p[1] for p in samples), phases=len(samples))


def measure_window_flux(images):
    from PIL import ImageStat

    def luma(key, box=(282, 104, 356, 166)):
        return round(ImageStat.Stat(images[key].convert("L").crop(box)).mean[0], 2)

    return dict(dark=luma("stoneblack"), normal=luma("stonenormal"), bright=luma("stonebright"),
                evening=luma("stonedusk"), rain=luma("stonerain"), noon=luma("stoneday"),
                skylight=luma("glassnormal"), skylight_rain=luma("glassrain"),
                skylight_day=luma("glassday"), machine=luma("doornormal"),
                machine_dim=luma("doorblack"), machine_day=luma("doorday"))


def verify_window_flux(m):
    require(m["dark"] + .75 < m["normal"] < m["bright"] - .75,
            "Window irradiance ignores the night ambient light")
    require(12 < m["evening"] < m["noon"] and 15 < m["normal"] < m["rain"] < m["noon"] < 120,
            "Window wall overexposed or weather response inverted")
    require(8 < m["skylight"] < m["skylight_rain"] < m["skylight_day"],
            "The lobby no longer follows the exterior sky")
    require(m["machine"] > .65 * m["machine_day"] > 39 and abs(m["machine_dim"] - m["machine"]) < 6,
            "Artificial light followed the window exposure")
    return m


def measure_station_gi(images, log):
    """The north roof should respond to time even with the old station volume."""
    from PIL import ImageStat
    require(re.search(r'\[deferred\] \.fpgi: .*7 hours \+ overcast \+ fixed lights', log),
            'The station GI check requires a loaded .fpgi file')
    roof, doorway = (135, 9, 161, 45), (192, 178, 199, 194)
    def green(tag, box=roof):
        return round(ImageStat.Stat(images[tag].crop(box)).mean[1], 2)
    return dict(gi=green('skyNight'), off=green('skyRef'), noon=green('skyDay'),
                dusk=green('skyDusk'), back=green('skyBack'), lamp=green('skyNight', doorway))


def verify_station_gi(m):
    require(8 < m['off'] and m['off'] + 2 < m['gi'] < m['off'] + 32,
            'Roof probes are absent or retain full-strength daylight after sunset')
    require(m['noon'] > m['gi'] + 55 and m['gi'] - 5 <= m['dusk'] <= m['noon'] + 5,
            'Station roof stopped following the time of day')
    require(abs(m['back'] - m['gi']) < 6, 'Stale light remained after returning to night')
    require(m['lamp'] > 42, 'The electric light at the exit went dark with the roof')
    return m


def measure_windows(images, log):
    from PIL import ImageStat
    def region(label, box):
        return ImageStat.Stat(images[label].crop(box)).mean

    pane, floor, ceiling = (236, 38, 257, 85), (196, 146, 217, 168), (201, 23, 309, 67)
    out = {}
    for label in ['rain', 'sun', 'night', 'unlit', 'default', 'double', 'diffuse', 'debugL']:
        out[label] = round(region(label, floor)[1], 2)
    out['pane_day'] = round(region('sun', pane)[0], 2)
    night = region('night', pane)
    out['pane_night'] = round(night[0], 2)
    out['pane_blue'] = round(night[2], 2)
    for label in ['tubeD', 'tubeN']:
        out[label] = round(region(label, ceiling)[0], 2)
    fields = re.findall(r'\[deferred\] VRAD lamp field: (\d+) sources, (\d+) window faces', log)
    require(bool(fields), 'Daylight field was not generated')
    out['lamps'], out['panes'] = map(int, fields[-1])
    return out


def verify_windows(m):
    require(min(m['lamps'], m['panes']) > 0, 'Lost electric lights or daylight sources')
    require(m['pane_day'] > m['pane_night'] + 70 and m['pane_blue'] > m['pane_night'] + 6,
            'Sunlit glass still emits white light at night')
    require(m['sun'] > 1.35 * m['rain'] > 1.8 * m['night'] and m['sun'] > 45,
            'Sunlight on the floor did not track weather and time')
    require(m['diffuse'] > 85 and m['debugL'] < 42, 'The window is still classified as a lamp')
    require(m['tubeN'] > .67 * m['tubeD'] > 45, 'The lamp in the other passage went dark')
    require(m['unlit'] + 3 < m['default'] < m['double'] - 2,
            'Window bounce control did not affect the floor')
    return m


def measure_pitch(images):
    """Sky culling must not remove light between the viewer and the floor."""
    from PIL import ImageChops, ImageStat
    out = {}
    for pitch in (39, 43, 59, 82):
        first, second = (images[f'tilt{pitch}_{flag}'].convert("L") for flag in (1, 0))
        difference = ImageChops.difference(first, second).crop((60, 0, 380, 124))
        out[f'tilt{pitch}_mean'] = round(ImageStat.Stat(difference).mean[0], 3)
        out[f'tilt{pitch}_changed'] = round(sum(difference.histogram()[12:]) / (320 * 124), 4)
    return out


def verify_pitch(m):
    for pitch in (39, 43, 59, 82):
        require(m[f'tilt{pitch}_mean'] < 3 and m[f'tilt{pitch}_changed'] < .05,
                f'Light depends on off-screen sky culling at {pitch} degrees')
    return m


def measure_shafts(images):
    """Compare the same barn with legacy, layered and disabled scattering."""
    from PIL import ImageChops, ImageFilter, ImageStat

    def average(img, box):
        return round(ImageStat.Stat(img.crop(box).convert('L')).mean[0], 2)

    def pit(img, box):
        # Closing on the downsampled image separates small black holes from
        # continuous beams and broad changes in brightness or exposure.
        roi = img.crop(box).convert('L')
        closed = roi.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.MinFilter(5))
        return ImageChops.subtract(closed, roi).getextrema()[1]

    rays = (140, 104, 217, 167)
    mesh = (268, 166, 318, 190)
    wood = (181, 30, 296, 50)
    out = {name: average(images[label], rays) for name, label in (
        ('low', 'view0_1'), ('medium', 'alt1'), ('high', 'alt2'),
        ('off', 'alt0'), ('spatial', 'alt3'), ('night', 'alt4'))}
    out['foreground'] = average(images['view0_1'], wood)
    out['mesh_peak'] = pit(images['view1_1'], mesh)
    out['legacy_mesh_peak'] = pit(images['view1_0'], mesh)
    patch = images['view1_1'].crop(mesh).convert('L')
    out['mesh_min'] = patch.getextrema()[0]
    out['mesh_median'] = ImageStat.Stat(patch).median[0]
    return out


def verify_shafts(m):
    for key in ('low', 'medium', 'high', 'spatial'):
        require(m[key] > m['off'] + 22, f'Missing light through the barn roof on {key}')
    require(m['foreground'] < .55 * m['low'], 'Scattering leaked onto the foreground beam')
    require(m['night'] < .45 * m['low'], 'Stale daylight at night')
    # Dust changes the overall pedestal. Check both the local closing
    # residual and the darkest receiver relative to its neighbourhood.
    require(m['mesh_peak'] < 30 and m['mesh_min'] > max(26, .69 * m['mesh_median']),
            'Black blocks beside the wire fence')
    return m


def measure_corridor(images):
    """Sample adjacent BSP faces 10510 and 10627 clear of debris."""
    from PIL import ImageStat
    def mean(key, x):
        region = images[key].crop((x, 209, x + 25, 254)).convert("L")
        return round(ImageStat.Stat(region).mean[0], 2)
    result = {}
    for label in ("lit", "irradiance", "all_leaves", "sky_pass", "back"):
        result[label + "_right"] = mean(label, 358)
        result[label + "_left"] = mean(label, 171)
    result["sky_visibility"] = mean("exposure", 358)
    green = images["lightmaps"].getchannel("G")
    result["baked_fraction"] = round(sum(green.crop((358, 209, 383, 254)).histogram()[110:]) / (25 * 45), 5)
    return result


def verify_corridor(m):
    require(m["baked_fraction"] > .98, "The floor no longer receives BSP lightmaps")
    require(m["sky_visibility"] < 20, "Direct sky contribution in the sealed hallway")
    for label in ("lit", "irradiance", "all_leaves", "sky_pass", "back"):
        a, b = m[label + "_right"], m[label + "_left"]
        require(min(a, b) > (65 if label == "irradiance" else 25)
                and min(a, b) > .5 * max(a, b), f"Uneven lightmap on the corridor floor in {label}")
    return m


def measure_ravenholm(images):
    """Fixed 16:9 view. The gable is clear of the halo and the slope contains no actors."""
    from PIL import ImageStat
    def gray(label):
        return images[label].convert("L")

    def mean(label, box):
        return round(ImageStat.Stat(gray(label).crop(box)).mean[0], 2)

    slope = gray("visibility").crop((200, 201, 344, 266))
    grass = (210, 218, 302, 261)
    gate = (238, 203, 299, 232)
    return dict(
        slope_dark_fraction=round(sum(slope.histogram()[:97]) / (slope.width * slope.height), 5),
        gate_day=mean("gate", gate), gate_return=mean("return", gate),
        gate_rock=mean("gate", (201, 164, 233, 191)),
        gable_night=mean("moon", (215, 80, 261, 129)),
        pool_night=mean("moon", grass), pool_day=mean("church", grass),
        wall_night=mean("moon", (106, 144, 130, 183)))


def verify_ravenholm(m, log):
    require("Deferred lights summary:" in log, "Missing light inventory")
    require(not re.search(r"spot pos=\(-4915\.9 529\.7 -2963\.0\)", log),
            "A visual-only beam became a second light")
    require(m["slope_dark_fraction"] < .006, "False roof detected on open ground")
    require(m["gate_day"] > m["gate_rock"] + 15 and m["gate_return"] > m["gate_rock"] + 15,
            "Lamp at the entrance is missing after a camera turn")
    require(55 < m["pool_day"] < 185, "Daylight has removed or saturated the pool of light")
    require(m["pool_night"] > 85 and m["pool_night"] > m["wall_night"] + 45,
            "The compiled light no longer reaches the ground")
    require(m["gable_night"] < 60, "Duplicated spotlight fog covers the gable")
    return m


def measure_tunnels(images):
    """Two sloping soffits beside the player, with and without the sky mask."""
    from statistics import median
    from PIL import ImageStat

    # Rectangles at 512x288 exclude the white tunnel mouth, pickup glows,
    # vehicle and wall below the bevel. Check each side independently.
    def y(label, rect):
        return round(ImageStat.Stat(images[label].crop(rect).convert("L")).mean[0], 2)

    bevels = ((68, 61, 100, 98), (392, 105, 436, 123))
    def ridge(label):
        # The thinner direct-sun leak can be less than 2 pixels wide.
        # Walk the two perspective lines and compare peak to the local
        # median. Ignore isolated specular pixels and JPEG outliers.
        pixels = images[label].convert("L").load()

        def line(first, stop, slope, offset):
            def prominence(x):
                centre = round(slope * x + offset)
                band = [pixels[x, centre + dy] for dy in range(-7, 8)]
                return max(band) - median(band)
            return median(prominence(x) for x in range(first, stop))

        return [line(100, 172, .95, -73), line(363, 475, -.316, 214)]

    labels = ("spawn", "access", "rain", "clear")
    return dict(daylight=y("spawn", (224, 132, 261, 145)),
                far_exit=y("out", (114, 169, 186, 191)),
                seams={label: [y(label, box) for box in bevels] for label in labels},
                lines={label: ridge(label) for label in labels},
                vault=[y(label, (285, 30, 432, 103)) for label in ("vault", "entrance")])


def verify_tunnels(m):
    require(m["daylight"] > 105 and m["far_exit"] > 90, "Tunnel exit was lost")
    for label in ("spawn", "access", "rain", "clear"):
        limit = 12 if label == "access" else 16
        require(max(m["seams"][label]) < limit,
                f"Skylight leak at the tunnel ceiling in {label}: {m['seams'][label]}")
        require(max(m["lines"][label]) < 8,
                f"Bright line along the ceiling in {label}: {m['lines'][label]}")
    require(max(m["vault"]) < 13, f"Scattering behind the vault: {m['vault']}")
    return m


def measure_overlay(images):
    from PIL import ImageStat
    # Interior of a single overlay, avoiding the ragdoll and the edge
    # shared with the neighbouring displacement.
    return {label: [round(v, 2) for v in ImageStat.Stat(im.crop((172, 186, 236, 248))).mean]
            for label, im in images.items()}


def verify_overlay(means):
    for key in ("overlay", "reloaded", "restored"):
        red, green, blue = means[key]
        require(blue > 238 and red < 180 and green < 190, f"Missing UV gradient at {key}")
    require(means["base"][2] < 145, "Overlay remained visible when disabled")
    for key in ("colour", "colour2", "colour3"):
        require(means["base"][1] - means[key][1] > 15, f"Missing dirt layer at {key}")
        require(max(abs(x - y) for x, y in zip(means[key], means["colour"])) < 8,
                f"Overlay changed at {key}")
    return means


def measure_glazing(level, images):
    """Compare night and day for each pane, and guard the lamp beside the last one."""
    from PIL import ImageStat

    def green(label, rect):
        return ImageStat.Stat(images[label].crop(rect)).mean[1]

    center = (240, 105, 271, 179)
    zones = {
        "ep2_outland_06": [(0, (173, 131, 199, 157)), (0, (240, 130, 268, 153))],
        "ep1_c17_02": [(0, center), (1, center), (2, (103, 109, 135, 172))],
        "d3_c17_10b": [(1, center), (4, center), (7, (374, 106, 408, 178))],
    }[level]
    if level == "d3_c17_10b":
        wall = green("pane4N", (288, 168, 320, 191))
        near = green("pane4N", (276, 151, 288, 171))
        require(wall < near + 32, "Invisible window emitter still shines through the adjacent wall")
        for phase in ("N", "D"):
            require(green("pane7" + phase, (327, 106, 341, 133)) > 175,
                    "Powered Combine lamp went dark with the window")
    return [verify_glazing({p: green(f"pane{index}{p}", rect) for p in ("N", "D")})
            for index, rect in zones]


def verify_glazing(values):
    require(values["D"] > 70, "Sunlit pane lost its daytime light")
    require(values["N"] < values["D"] * .5, "Baked daylight still glows on night glass")
    return dict(night=round(values["N"], 2), day=round(values["D"], 2))


def measure_paint(images, log):
    for texture in ("car003b_01", "car002a_01"):
        require(f"MRAO=pbr/models/props_vehicles/{texture}_mrao" in log,
                f"Missing auto-packed material for {texture}")

    def p99(name):
        # Hood in two views, and a second car roof beside the farm.
        box = (184, 160, 261, 189) if name.endswith("5") else (
            (251, 139, 299, 165) if name.endswith("1") else (221, 154, 317, 209))
        levels = sorted(images[name].crop(box).convert("L").tobytes())
        return levels[int(.99 * (len(levels) - 1))]
    return {key: p99(key) for key in images}


def verify_paint(m):
    for name in ("hood", "night1", "night5", "after1"):
        require(42 < m[name] < 147, f"Missing highlight or excessive moon reflection on {name}")
    for name in ("day0", "day1", "day5"):
        require(155 < m[name] < 249, f"Dim or clipped paint in daylight on {name}")
    for key in ("0", "1", "5"):
        require(3 < m["wet" + key] < m["rain" + key] < 132, f"Unexpected wet paint on view {key}")
    require(abs(m["after1"] - m["night1"]) < 25, "Car failed to recover after rain")
    return m


def wire_area(image):
    mask = image.getchannel("G").point([0]*120 + [255]*136)
    area = mask.histogram()[255] / (image.width * image.height)
    box = mask.getbbox()
    u = (box[0] + box[2]) / (2 * image.width) if box else 0
    return area, u


def wire_coverage(image, u):
    from PIL import ImageFilter
    # Dark wire over the bright sky at the top of the moving gate.
    # The local closing estimates the background without assuming a
    # particular sky colour or exposure. Use the unscaled capture here.
    w, h = image.size
    region = image.getchannel("G").crop((int(w * (u - .048)), int(h * .366),
                                         int(w * (u + .048)), int(h * .39)))
    sky = region.filter(ImageFilter.MaxFilter(7)).filter(ImageFilter.MinFilter(7))
    samples = [1 - min(1, a / b) ** 2.2 for a, b in zip(region.tobytes(), sky.tobytes()) if b > 80]
    return sum(samples) / max(1, len(samples))


def verify_wire(images):
    right, x = wire_area(images["rectRight"])
    left, y = wire_area(images["rectLeft"])
    # A tree still sways after the gate is removed. Green must disappear
    # without disabling the wind vectors (blue outside the rigid bounds).
    tree = images["clearWire"]
    wind = sum(tree.getchannel("B").histogram()[60:]) / (tree.width * tree.height)
    return check_wire(dict(left=round(left, 4), right=round(right, 4), x=round(x, 4), y=round(y, 4),
                           wind=round(wind, 4), clear=round(wire_area(tree)[0], 4),
                           coverage=round(wire_coverage(images["crossRight"], x), 4)))


def check_wire(m):
    require(.085 < min(m["left"], m["right"]) and max(m["left"], m["right"]) < .126,
            "Moving surface mask is absent, clipped, or extends outside the gate")
    require(.54 < m["x"] < .61 and .39 < m["y"] < .46 and m["clear"] < .002,
            "Motion bounds did not follow the gate or persisted after removal")
    require(.12 < m["wind"] < .7, "Missing or excessive wind coverage outside the rigid bounds")
    require(.117 < m["coverage"] < .186, "Thin wire coverage is too weak or too strong against the sky")
    return m


def measure_steam(images, log):
    from PIL import ImageStat

    def rgb(frame, x=255):
        return [round(c, 1) for c in ImageStat.Stat(images[frame].crop((x-11, 138, x+11, 152))).mean]

    # The plume flows towards the square (screen left). Keep both samples
    # off the post in the foreground and clear of the feathered end.
    probes = {}
    for xyz, sky, field, fixed, outdoor, gain in re.findall(
            r"\[particle-light\] xyz=([0-9.,-]+) sky=(\d) field=(\d) fixed=([.0-9-]+) "
            r"outdoor=([.0-9]+) gain=([.0-9]+)", log):
        if float(outdoor) < 0.18 and field == "1":
            probes[xyz] = (int(sky), float(fixed), float(gain))
    points = ("-3010.0,-1823.0,112.0", "-2970.0,-1823.0,112.0", "-3341.0,-1955.0,160.0")
    require(all(p in probes for p in points), "Missing night particle lighting samples")
    return dict(outside=rgb("profile", 168), inside=rgb("profile", 284), noon=rgb("lit"),
                lamp=rgb("hall"), lamp_day=rgb("hallDay"), lamp_return=rgb("again"),
                background=rgb("noJet"), tint=rgb("tinted"), emission=rgb("emissive"),
                probes=[probes[p] for p in points])


def verify_steam(m):
    roof, street, lamp = m["probes"]
    require(roof[0] == 0 and street[0] == 1, "The fixture no longer crosses the canopy edge")
    require(0.08 < roof[2] < 0.48 and abs(street[2]-roof[2]) < 0.04,
            "Baked daylight or a hard lighting cut remained at the edge")
    require(lamp[1] > 0.65 and lamp[2] > 0.78, "A lamp was classified as daylight")
    a, b = m["outside"], m["inside"]
    require(abs(a[1]-b[1]) < 22 and min(a[1], b[1]) > m["background"][1]+6,
            "Smoke went black or changed abruptly at the edge")
    require(all(12 < g < 76 and blue > red+6 for red, g, blue in (a, b)),
            "White steam still has a daytime tint at night")
    require(m["noon"][1] > 85 and m["noon"][0] > m["noon"][2]+25,
            "Sunlit steam lost the original warm light")
    r, g, blue = m["lamp"]
    require(r > 55 and r > blue+28 and abs(m["lamp_day"][0]-r) < 33 and
            abs(m["lamp_return"][0]-r) < 20, "Steam under the lamp lost colour or changed with the clock")
    require(m["tint"][1] > max(m["tint"][0], m["tint"][2])+16, "Lost authored steam colour")
    require(min(m["emission"]) > 180, "An explicitly emissive steam jet was dimmed")
    return m


def measure_trail(images):
    from PIL import ImageStat
    # Green in a patch inside the trail. The first/last frames show the
    # same part of the house without particles. A missing emitter fails too.
    return {label: round(ImageStat.Stat(image.crop((245, 157, 266, 183))).mean[1], 1)
            for label, image in images.items()}


def verify_trail(m):
    night = [m[key] for key in ("startNight", "night", "again")]
    day = min(m["afternoon"], m["day"])
    require(abs(m["empty"] - m["clearNight"]) < 8, "Smoke or lighting persisted after removing the emitter")
    require(min(night) > max(m["clearNight"], m["empty"]) + 8, "Trail disappeared at night")
    require(day > 120 and max(night) < 0.66 * day, "Legacy smoke kept its daylight colour")
    require(max(night) - min(night) < 32, "Trail did not recover after a day/night cycle")
    return m


def measure_panels(images):
    from PIL import ImageChops, ImageStat
    # Right roof opening well inside the tile edge. The seam between
    # the boards is part of the geometry, not a black placeholder.
    aperture = (1008, 348, 1051, 377)
    beam = (992, 344, 1002, 398)
    boards = (888, 529, 1010, 593)
    roof = (955, 344, 1050, 390)

    def patch(label, box):
        return images[label].crop(box).convert('L')

    def mean(label, box):
        return ImageStat.Stat(patch(label, box)).mean[0]

    def contrast(label, box):
        return ImageStat.Stat(patch(label, box)).stddev[0]

    def change(first, second):
        return max(ImageStat.Stat(ImageChops.difference(patch(first, box), patch(second, box))).mean[0]
                   for box in [roof, boards])

    return dict(shine=mean('openRoof', aperture), boards=contrast('openRoof', boards),
                gap=contrast('openRoof', beam), half=contrast('halfRoof', beam),
                closed=contrast('shutRoof', beam), dark=mean('hiddenLoft', aperture),
                cut=change('shutRoof', 'hiddenLoft'), noon=change('shutNoon', 'hiddenNoon'),
                reopen=change('openRoof', 'reopenRoof'), daylight=mean('openNoon', aperture),
                rafters=contrast('loft', (740, 219, 1230, 691)))


def verify_panels(m):
    require(6 < m['shine'] < 55 and m['boards'] > 2.0 and m['gap'] > 5.5 and m['rafters'] > 4,
            "Open portal hid the boards / rafters or became a bright mirror")
    require(m['closed'] + 1 < m['half'] < m['gap'] - 1.5,
            "The opaque side of a two-pass window popped in or failed to fade")
    require(m['dark'] < 38 and m['cut'] < 3 and m['noon'] < 7,
            "Sky or sun leaked through when the engine hid the area behind the portal")
    require(m['reopen'] < 3 and m['daylight'] > m['shine'] + 10, "Panel failed to reopen after lighting changed")
    return m


def measure_impacts(images, log):
    from PIL import ImageChops, ImageStat
    anchors = {"impactPane": (3324, -577, -82), "impactRepeat": (3324, -577, -82),
               "impactDoor": (3360, -735, -94), "fire": (3360, -735, -94)}
    pulses = {key: [] for key in anchors}
    phase = None
    # The hit lasts much less than one tour step. Observe every emitted
    # light in the log, then use the final images to check recovery.
    pattern = re.compile(r"^\[firelight\] (\S+) \(\w+\) pos (-?\d+) (-?\d+) (-?\d+) size \d+ "
                         r"r (\d+) level (\S+)( shadow)? ent 1 age (\S+) rgb (\S+) (\S+) (\S+)$")
    for line in log.splitlines():
        if line.startswith("BENCH_"):
            phase = line.split()[0][6:]
        m = pattern.match(line)
        if not m or phase not in pulses:
            continue
        effect = "explosion_turret_break" if phase == "fire" else "hunter_projectile_explosion_1"
        if m[1] != effect:
            continue
        drift = max(abs(int(m[i + 2]) - v) for i, v in enumerate(anchors[phase]))
        pulses[phase].append((float(m[6]), drift, int(m[5]), bool(m[7]), float(m[8]),
                              float(m[9]), float(m[10]), float(m[11])))
    result = {}
    for key, rows in pulses.items():
        require(len(rows) >= 3, f"Missing samples for {key}. Enable particle effects and fire lights")
        peak = max(rows)
        result[key] = dict(peak=peak[0], drift=max(v[1] for v in rows), radius=max(v[2] for v in rows),
                           shadow=any(v[3] for v in rows), duration=max(v[4] for v in rows),
                           color=list(peak[5:]))

    def delta(a, b):
        diff = ImageChops.difference(images[a].convert("L"), images[b].convert("L"))
        return ImageStat.Stat(diff).mean[0]

    result["recovery"] = max(delta("impactAmbient", "impactEnd"), delta("impactFront", "impactFinish"))
    return result


def verify_impacts(m):
    for key in ("impactPane", "impactRepeat", "impactDoor"):
        hit = m[key]
        require(hit["drift"] <= 1 and 120 <= hit["radius"] <= 136 and not hit["shadow"],
                "Impact followed debris or consumed a cubemap shadow")
        r, g, b = hit["color"]
        require(.85 < hit["peak"] < 1.15 and b > g > r > 0 and .16 < hit["duration"] <= .34,
                "Flechette produced a fireball, vanished or left a lingering light")
    fire = m["fire"]
    r, g, b = fire["color"]
    require(fire["drift"] <= 1 and 300 < fire["radius"] < 520 and r > g > b > 0 and fire["peak"] > 3,
            "A conventional explosion lost its warm flash or followed debris")
    require(m["recovery"] < 3.0, "Illumination did not settle after a hit")
    return m


def measure_skylights(images):
    from PIL import ImageStat
    areas = {"roof": (174, 45, 330, 105), "tile": (180, 185, 354, 271),
             "shed": (172, 28, 328, 126), "bench": (15, 181, 210, 275),
             "wall": (104, 109, 388, 154), "bunker": (96, 197, 410, 266)}

    def sample(name, time):
        green = images[name + time].crop(areas[name]).getchannel("G")
        if name in ("tile", "bench", "bunker"):
            return round(ImageStat.Stat(green).mean[0], 2)
        remaining = green.width * green.height * .98
        for value, count in enumerate(green.histogram()):
            remaining -= count
            if remaining <= 0:
                return value
        return 255

    return {k: [sample(k, t) for t in ("Night", "Day")] for k in areas}


def verify_skylights(m):
    for key in ("roof", "shed"):
        night, day = m[key]
        require(12 < night < 75 and day > 100 and day > 2 * night,
                f"Missing or permanently lit roof panel ({key})")
    require(12 < m["tile"][0] < 46 and 5 < m["bench"][0] < 24, "Skylight spill kept the room lit at night")
    require(m["tile"][1] > 20 and m["bench"][1] > 8, "Daylight disappeared below the roof")
    require(m["wall"][0] > 165 and m["wall"][1] > 110 and m["bunker"][0] > 26 and m["bunker"][1] > 14,
            "Powered basement lights using the same texture were relit as skylights")
    return m


def measure_rooms(images):
    from PIL import ImageChops, ImageStat
    # Inside the three window frames. The server still sends the room at
    # fade end + 10 units. Measure that final cull independently of fading.
    boxes = {"room": (915, 484, 995, 574), "ground": (887, 466, 1032, 604),
             "gable": (943, 512, 975, 576)}

    def patch(label):
        key = next(k for k in boxes if label.startswith(k))
        return images[label].crop(boxes[key]).getchannel("G")

    def value(label):
        region = patch(label)
        target = region.width * region.height * .94
        for level, count in enumerate(region.histogram()):
            target -= count
            if target <= 0:
                return level
        return 255

    def change(first, second):
        return ImageStat.Stat(ImageChops.difference(patch(first), patch(second))).mean[0]

    def trio(suffix):
        return [value(k + suffix) for k in boxes]

    return dict(near=trio("Open"), far=trio("Hidden"), day=trio("Noon"), proxy=trio("HiddenNoon"),
                half=value("roomHalf"), dawn=[value("room" + x + "Dawn") for x in ("", "Hidden")],
                dusk=[value("room" + x + "Dusk") for x in ("", "Hidden")],
                cut=change("roomOpaque", "roomHidden"), sun=change("roomShutNoon", "roomHiddenNoon"),
                pcc=change("groundHidden", "groundFlat"), reopen=change("roomOpen", "roomReopen"))


def verify_rooms(m):
    for near, far in zip(m["near"], m["far"]):
        require(18 < near < 58 and abs(near - far) < 11, "Closed room brightened or went black at night")
    for near, far in zip(m["day"], m["proxy"]):
        require(min(near, far) > 82 and abs(near - far) < 36, "Daylit room lost its interior lighting")
    for near, far in (m["dawn"], m["dusk"]):
        require(min(near, far) > 10 and abs(near - far) < 10, "Window flashed at twilight")
    require(abs(m["half"] - m["near"][0]) < 8, "Room brightness jumped during the fade")
    require(max(m["cut"], m["sun"], m["reopen"]) < 3.0, "PVS change leaked light or left a stale image")
    require(1.0 < m["pcc"] < 12.0, "Room did not respond to box projection or used the wrong cubemap")
    return m


def measure_perimeter(images, log):
    from PIL import ImageChops
    def bright(channel, box, fraction):
        window = channel.crop(box)
        threshold = window.width * window.height * fraction
        for i, n in enumerate(window.histogram()):
            threshold -= n
            if threshold <= 0:
                return i
        return 255

    def glass(name):
        return bright(images[name].getchannel('G'), (241, 125, 267, 152), .98)

    def field(name, side=False):
        r, g, _ = images[name].split()
        box = (280, 104, 464, 216) if side else (130, 133, 250, 202)
        return bright(ImageChops.subtract(g, r), box, .97)

    ratios = re.findall(r'^\[response\].*comshieldwall3\S*\s+\S+\s+perimeter\s+\$color (\S+) -> (\S+)$',
                        log, re.M | re.I)
    gains = [float(b) / float(a) for a, b in ratios if float(a) > .001]
    require(gains, 'No perimeter material was registered')
    return dict(near=glass('east385'), mid=glass('east640'), far=glass('east828'), noon=glass('eastDay'),
                fence=field('forest'), side=field('track', True), back=field('revisit'),
                night_gain=round(min(gains), 3), day_gain=round(max(gains), 3))


def verify_perimeter(m):
    glass = (m['near'], m['mid'], m['far'])
    require(min(glass) > 28 and max(glass) - min(glass) < 14,
            'The far view through a window has different illumination')
    require(m['noon'] > max(glass) + 50, 'The room impostor was darkened at noon')
    # The sky on this map reaches about 84% of the reference radiance
    # under the clear preset. Its daylight gain can remain below one.
    require(.58 < m['night_gain'] < .84 and .9 < m['day_gain'] <= 1.01
            and m['day_gain'] > 1.22 * m['night_gain'],
            'The large perimeter shield did not track night and day')
    field = (m['fence'], m['side'], m['back'])
    require(14 < min(field) and max(field) < 40 and abs(m['fence'] - m['back']) < 6,
            'Outer fence faded, flashed, or remained at full brightness')
    return m


def measure_fx(images, log, kind):
    from PIL import ImageChops, ImageStat
    barrier = kind == "barrier"
    if barrier:
        pattern = r"[\w/.-]*/combineshield/comshieldwall\S*\s+\S+\s+field\s+\$color"
        label = "projector"
    else:
        pattern = r"particle/\S*smoke\S*\s+Spritecard\s+scatter\s+\$overbrightfactor"
        label = "farm"
    samples = re.findall(r"^\[response\] " + pattern + r" (\S+) -> (\S+)$", log, re.M | re.I)
    gains = [float(b) / float(a) for a, b in samples if float(a) > .001]
    require(gains, f"Missing {kind} material measurements")

    def feature(im):
        red, green, blue = im.split()
        if barrier:
            cyan = ImageChops.subtract(green, red)
            return ImageStat.Stat(cyan.crop((180, 65, 235, 200))).mean[0]
        # A moving column can change shape. Compare its dark tail to a
        # patch of clear sky immediately to its left, over both night views.
        bg = ImageStat.Stat(green.crop((150, 8, 183, 55))).mean[0]
        return bg - ImageStat.Stat(green.crop((224, 12, 269, 112))).mean[0]

    return dict(gain=min(gains), start=feature(images[label + "23v1"]),
                end=feature(images[label + "23v2"]), day=feature(images[label + "13v1"]))


def verify_fx(m, kind):
    require(.01 < m["gain"] < .85, f"Missing or excessive night correction on {kind}")
    if kind == "barrier":
        require(min(m["start"], m["end"]) > 6, "Shield no longer visible")
        require(max(m["start"], m["end"]) < 40, "Shield masks the doorway")
        require(m["day"] > 12, "Daytime shield vanished")
        require(abs(m["start"] - m["end"]) < 9, "Field brightness drifted over a day/night cycle")
    else:
        require(max(m["start"], m["end"]) > 3 and min(m["start"], m["end"]) > -6,
                "Night plume is brighter than the sky")
    return {key: round(value, 3) for key, value in m.items()}


def measure_meter(images, log):
    """The 16x9 reduction has to write all four channels, including alpha."""
    from PIL import ImageStat

    require(re.search(r"\[sky-art\] verified .*\bmismatches=0\b", log),
            "The directional sky colours do not match the original VTFs")
    current, readings = None, {}
    for event in re.finditer(r"\bBENCH_(\w+)|\[postfx\] luminance now ([\d.]+), adapted [\d.]+ -> exposure ([\d.]+)", log):
        label, luminance, exposure = event.groups()
        if label:
            current = label
        elif current in images:
            readings[current] = (float(luminance), float(exposure))
    require(readings.keys() == images.keys(), "Incomplete metering trace")
    means = {key: ImageStat.Stat(image.convert("L")).mean[0] for key, image in images.items()}
    return readings, means


def verify_meter(samples):
    meter, luma = samples
    baseline = meter["lampMean"][0]
    require(baseline > .002, "Dark room did not reach the luminance meter")
    for sample in ("lampArea", "lampReturn"):
        require(abs(meter[sample][0] / baseline - 1) < .18, "A small lamp took over exposure")
        require(abs(luma[sample] - luma["lampMean"]) < 3, "Lamp brightness changed after a camera cut")
    ratio = meter["streetArea"][1] / max(.01, meter["streetMean"][1])
    require(.42 < ratio < .82, "Broad highlights did not limit street exposure correctly")
    require(luma["streetMean"] - luma["streetArea"] > 9, "The correction did not reach the image")
    require(.55 < meter["skyArea"][1] <= meter["streetArea"][1] + .1, "Sky metering outside range")
    for sample in ("streetClear", "streetHalf"):
        require(abs(meter[sample][1] - meter["streetArea"][1]) < .12, "Bloom fed exposure")
        require(abs(luma[sample] - luma["streetArea"]) < 9, "Bloom changed the street's overall brightness")
    return dict(lamp=baseline, street=meter["streetArea"][1], sky=meter["skyArea"][1],
                street_drop=round(luma["streetMean"] - luma["streetArea"], 2))


def check_wire_perf(timeline, log):
    # A rotating skybox effect is outside the projection on this map.
    # Allow for map startup, the rain transition and ordinary refreshes.
    require([t["label"] for t in timeline] ==
            ["empty", "right", "debug", "normal", "clear", "left", "rain", "rainClear"],
            "Record meridian_wire_perf.txt with --frames")
    require(all(t["seconds"] > 1 and t["frames"] > 0 for t in timeline), "Partial wire capture")
    for direction in (72, -72):
        require(f"[wire-perf] crossed {direction}" in log, f"Fence never crossed at {direction}")
    times = [float(x) for x in re.findall(r"^\[rain-cover\] ([\d.]+) revision \d+ -> \d+", log, re.M)]
    duration = sum(t["seconds"] for t in timeline)
    require(1 <= len(times) <= 5 + duration * .27,
            f"Expected infrequent refreshes for a fixed camera, got {len(times)} in {duration:.1f} seconds")
    normal = [t for t in timeline if t["label"] != "debug"]
    frames = sum(t["frames"] for t in normal)
    return dict(refreshes=len(times), frames=frames, fps=round(frames / sum(t["seconds"] for t in normal), 2),
                late=sum(t["late_frames"] for t in normal))


def verify_rotation(images):
    """Pure rotation cannot depend on how far the wall is from the BSP origin."""
    from PIL import ImageChops, ImageStat
    rms = []
    for index, red in enumerate((69, 69, 120, 147, 69, 112)):
        a = images[f"near{index}"]
        b = images[f"far{index}"]
        channel = ImageStat.Stat(a).median
        require(abs(channel[0] - red) < 18 and 2 < channel[1] < 50 and channel[2] < 4,
                f"rotation {index}: expected velocity debug view, got {channel}")
        diff = ImageStat.Stat(ImageChops.difference(a, b))
        rms.append(round((sum(x*x for x in diff.rms)/3) ** .5, 3))
        require(rms[-1] < 1.2, f"rotation {index}: location-dependent motion {rms[-1]}")
    return dict(velocity_rms=rms)


def measure_shelter(image, label):
    from PIL import ImageStat

    def sample(rect):
        grey = image.crop(rect).convert("L")
        return ImageStat.Stat(grey).median[0], round(sum(grey.histogram()[:3]) * 100 / (grey.width * grey.height), 2)

    if label.startswith("booth"):
        face, black = sample((350, 260, 1000, 750))
        return dict(face=face, black=black, stone=sample((1290, 282, 1525, 606))[0])
    region = {"kiosk": (783, 385, 1227, 546), "gate": (583, 537, 835, 676),
              "eaves": (1194, 515, 1776, 676), "flux": (920, 344, 1350, 705),
              "hall": (915, 537, 1280, 792), "arch": (423, 195, 598, 445)}
    rect = next(bounds for name, bounds in region.items() if label.startswith(name))
    return dict(face=sample(rect)[0])


def verify_shelter(values):
    report = {}
    for key in ("booth23clear", "booth23rain", "booth13rain"):
        a, b = values[key + "ref"], values[key + "fill"]
        require(a["face"] + 2 <= b["face"] <= (19 if "13" in key else 12),
                f"{key}: lost detail or raised black level {a} {b}")
        require(a["stone"] + 6 <= b["stone"] <= (53 if "13" in key else 33),
                f"{key}: unexpected diffuse stone response {a} {b}")
        if "23" in key:
            require(a["black"] >= 72 and b["black"] < 43, f"{key}: crushed shadows {a} {b}")
        report[key] = [a, b]
    for key in ("gate23clear", "kiosk23clear"):
        a, b = values[key + "ref"]["face"], values[key + "fill"]["face"]
        require(2 <= b - a <= 15, f"{key}: missing or excessive indirect light {a} {b}")
    for key, limit in (("flux23clear", 5), ("hall23clear", 6), ("arch23clear", 6),
                       ("eaves23clear", 6), ("eaves13rain", 7), ("eaves13clear", 2), ("booth13clear", 2)):
        a, b = values[key + "ref"], values[key + "fill"]
        require(a["face"] > 8 and abs(a["face"] - b["face"]) <= limit, f"{key}: unstable control {a} {b}")
    return report


def measure_clock_cut(image):
    from PIL import ImageChops, ImageFilter, ImageStat
    # The pole silhouettes against a brick wall, away from the bright sky.
    # Detect thin positive residuals independently of the exposure level.
    pole = image.crop((948, 366, 1060, 545)).convert("L")
    branches = image.crop((1100, 320, 1254, 553)).convert("L")

    def count(region):
        background = region.filter(ImageFilter.MedianFilter(size=13))
        return sum(ImageChops.subtract(region, background).histogram()[41:])

    return dict(wall=ImageStat.Stat(pole).median[0], pole=count(pole), branches=count(branches))


def verify_clock_cut(values):
    result = {}
    for mode in ("base", "static", "nofilter", "fxaa"):
        night, day = values[mode + "night"], values[mode + "hold"]
        require(15 <= night["wall"] <= 65 and day["wall"] >= night["wall"] + 52,
                f"{mode}: expected a visible daylight change")
        for step in ("dusk", "after", "end"):
            m = values[mode + step]
            require(abs(m["wall"] - night["wall"]) < 18, f"{mode}/{step}: residual daylight")
            require(m["pole"] < 70 and m["branches"] < 155, f"{mode}/{step}: bright edge history {m}")
        result[mode] = {k: max(values[mode + t][k] for t in ("dusk", "after", "end"))
                        for k in ("pole", "branches")}
    return result


def measure_steps(images):
    """Compare flat pavement and 12-unit treads with the same material."""
    from math import radians, sin, cos
    w, h = images['full'].size
    a = radians(89)
    groups = {"top": [], "near": [], "flat": []}
    # Project the ray onto both candidate planes. Stay inside the raised
    # strip or outside its silhouette to exclude risers, edges and feet.
    for y in range(0, h, 3):
        yn = (.5*h-y-.5)/(h*2/3)
        top = 360 / (sin(a)-cos(a)*yn)
        floor = 368 / (sin(a)-cos(a)*yn)
        if not 14 < top * (cos(a)+sin(a)*yn) < 265:
            continue
        for x in range(0, w, 3):
            xn = (x+.5-.5*w)/(h*2/3)
            # Keep samples inside the full-strength area of a 1024-unit map.
            if top**2*((cos(a)+sin(a)*yn)**2 + xn**2) >= 289**2:
                continue
            dt = abs((top*xn+36) % 72-36)
            df = abs((floor*xn+36) % 72-36)
            if dt < 3.1:
                groups["top"].append((x, y))
            elif dt > 13 and 12 < df < 19:
                groups["near"].append((x, y))
            elif df > 25 and dt > 15:
                groups["flat"].append((x, y))
    def coverage(label):
        # Green is the pool mask. The cover check is neutral white.
        channel = images[label].getchannel("G").load()
        return {name: round(100 * sum(channel[x, y] > 191 for x, y in pts) / len(pts), 2)
                for name, pts in groups.items()}
    return {k: coverage(k) for k in ("cover", "full", "half", "tight", "large", "widest", "smallest", "return")}


def verify_steps(m):
    require(min(m["cover"].values()) > 91, "Drainage fixture is in shelter")
    for k in ("full", "tight", "large", "widest", "smallest", "return"):
        p = m[k]
        require(20 < p["flat"] < 62 and p["top"] < .2 * p["flat"] and p["near"] > .4 * p["flat"],
                f"Pooling on narrow raised strips ({k}): {p}")
    require(1 < m["half"]["flat"] < m["full"]["flat"] - 3,
            "Water level did not recede over the same surface")
    flat = [row["flat"] for k, row in m.items() if k not in ("cover", "half")]
    require(max(flat) - min(flat) < 3,
            "Changing rain projection altered the original pool footprint")
    return m


def measure_canopy(images, log):
    """Compare the two floor patches. Ignore the player and the roof posts."""
    from PIL import ImageStat
    def patches(label, channel=0):
        return [round(ImageStat.Stat(images[label].crop((x, 45, x + 116, 242))).mean[channel], 2)
                for x in (44, 353)]

    names = ["closed", "shade", "unshade", "control", "back"]
    names += [f"open{i}" for i in range(1, 6)] + [f"closed{i}" for i in range(1, 5)]
    data = {name: patches(name) for name in names}
    data.update(water=patches("water", 1), waterOpen=patches("waterOpen", 1),
                exposed=patches("visibility"), sheltered=patches("visibility", 2))
    data["updates"] = len(re.findall(r"^\[rain-cover\] [\d.]+ revision \d+ -> \d+", log, re.M))
    return data


def verify_canopy(m):
    def check_pair(label, left, right, minimum=215):
        for value, exposed in zip(m[label], (left, right)):
            require(value > minimum if exposed else value < 12, f"Stale overhead cover at {label}: {m[label]}")

    for name in ("closed", "unshade", "back", "sheltered"):
        check_pair(name, True, False)
    for name in ("shade", "control"):
        check_pair(name, False, False)
    for i in range(1, 6):
        check_pair(f"open{i}", False, True)
    for i in range(1, 5):
        check_pair(f"closed{i}", True, False)
    check_pair("exposed", False, True)
    check_pair("water", True, False, 20)
    check_pair("waterOpen", False, True, 20)
    require(5 <= m["updates"] <= 36, "Missing mover refreshes or continuous redraw while stationary")
    return m


def measure_prison(images, log, lift):
    """The ceiling aperture and the powered lift share a similar silhouette."""
    from PIL import ImageStat
    effect = "sky_plate_world" if lift else "sky_plate"
    changes = re.findall(r"\[response\] skybox/sky_fake_white\s+\S+\s+" + effect +
                         r"\s+\$color ([\d.]+) -> ([\d.]+)", log)
    gain = [float(b) / float(a) for a, b in changes if float(a) > .001]
    require(gain and min(gain) < .25 and max(gain) > .72, "Missing daylight response on prison sky cards")

    def mean(key, rect):
        return round(ImageStat.Stat(images[key].convert("L").crop(rect)).mean[0], 2)

    result = {key: mean("plate" + key, (247, 90, 265, 168)) for key in ("Day", "Night", "Dusk", "Back", "Noon")}
    patch = (249, 93, 263, 112) if lift else (250, 136, 261, 149)
    result.update({key: mean(key, patch) for key in ("nearDay", "nearNight")})
    return result


def verify_prison(m, lift):
    require(m["Day"] > 190 and 7 < m["Night"] < .48 * m["Day"], "Prison opening missing or still white at night")
    require(abs(m["Back"] - m["Night"]) < 6 and abs(m["Day"] - m["Noon"]) < 6,
            "Prison opening retained an earlier light level")
    require(m["Night"] + 5 < m["Dusk"] <= m["Day"] + 2, "No light left in the evening")
    require(m["nearDay"] > 175, "Missing second light source in prison")
    if lift:
        require(m["nearNight"] > .85 * m["nearDay"], "Powered lift darkened with daylight")
    else:
        require(7 < m["nearNight"] < .48 * m["nearDay"], "Far exit retained the white sky card")
    return m


def measure_backdrop(images, log, target):
    from PIL import ImageStat
    mouth = target == "tunnel"
    prefix = "mouth" if mouth else "ruin"
    material = "nature/blue_sky02" if mouth else "effects/rubble_card01"
    gains = re.findall(r"^\[response\] " + re.escape(material) +
                       r"\s+\S+\s+" + ("sky_plate" if mouth else "backdrop") +
                       r"\s+\$color ([\d.]+) -> ([\d.]+)\s*$", log, re.M | re.I)
    gain = [float(b) / float(a) for a, b in gains if float(a) > .001]
    require(gain, f"Missing backdrop response for {material}")
    bounds = (210, 116, 308, 192) if mouth else (146, 103, 230, 144)

    def sample(key, rect=bounds):
        patch = images[prefix + key].convert("L").crop(rect)
        return round(ImageStat.Stat(patch).mean[0], 2)

    return dict(day=sample("Day"), night=sample("Night"), back=sample("Back"),
                noon=sample("Noon"), dusk=sample("Dusk"),
                reference=sample("Night", (320, 132, 408, 184)),
                low=round(min(gain), 4), high=round(max(gain), 4))


def verify_backdrop(m, target):
    mouth = target == "tunnel"
    require(m["high"] > .7 and .025 < m["low"] < .36, "Backdrop did not follow ambient lighting")
    require(abs(m["day"] - m["noon"]) < 9 and abs(m["night"] - m["back"]) < 5,
            "Backdrop failed to recover after a time change")
    require(m["day"] > (194 if mouth else 55), "Backdrop too dark at noon")
    require((10 if mouth else 6) < m["night"] < m["day"] * .47,
            "Night scenery is either missing or still daylit")
    require(2 < m["dusk"] < m["day"] * .86, "Evening still displays the midday background")
    if not mouth:
        require(.22 * m["reference"] < m["night"] < 1.3 * m["reference"],
                "Rubble plate does not match adjacent terrain")
    return m


def measure_cavity(images, log):
    from PIL import ImageChops, ImageFilter, ImageStat
    require("MRAO=pbr/concrete/concretewall032d_mrao" in log, "Test wall has no generated AO")
    lamps, detail = [], {}
    for key, image in images.items():
        crop = image.convert("L").crop((1160, 271, 1578, 610))
        lamps.append(ImageStat.Stat(crop).mean[0])
        residual = ImageChops.difference(crop, crop.filter(ImageFilter.GaussianBlur(4)))
        detail[key] = round(ImageStat.Stat(residual).mean[0], 3)
    return dict(detail, shift=round(max(lamps) - min(lamps), 3))


def verify_cavity(m):
    require(m["shift"] < 2, "Reducing cavity contrast changed wall brightness")
    require(m["original"] > m["cavity"] + .65 and m["cavity"] > m["flat"] + .16 > 8,
            "Generated AO is absent, too strong or blurring the concrete")
    require(abs(m["restored"] - m["cavity"]) < .26, "Default AO did not recover")
    return m


def measure_flare(images):
    from PIL import ImageChops, ImageStat
    values = {}
    for pos in ("arrival", "tunnel", "past", "near"):
        for hour in (13, 23):
            key = f"{pos}{hour}"
            a, b = (images[f"{key}glow{i}"].convert("L").crop((225, 126, 287, 156))
                    for i in (1, 0))
            values[key] = round(ImageStat.Stat(ImageChops.difference(a, b)).mean[0], 2)
    return values


def verify_flare(m):
    require(m["tunnel13"] > 45 and m["arrival13"] > 20 and m["past13"] > 1,
            "The authored daytime halo is gone")
    require(max(m[p + "23"] for p in ("arrival", "tunnel", "past", "near")) < 8,
            "Daylight halo visible against the night sky")
    require(m["near13"] < 2, "Exit glow is no longer fading with distance")
    return m


def measure_moving_edge(images, log):
    from PIL import ImageStat, ImageChops

    def spread(i, box, flipped):
        im = images[f"{i}v{flipped}"].crop(box).convert("L")
        return round(ImageStat.Stat(im).stddev[0], 2)

    def pair(i, box):
        return [spread(i, box, j) for j in (0, 1)]

    def shift(i):
        # Compare the part of the grating at risk of clipping. Flowing
        # reflections at the far wall change even with an identical view.
        a, b = [images[f"{i}v{j}"].crop((112, 209, 444, 285)).convert("L") for j in (0, 1)]
        return round(ImageStat.Stat(ImageChops.difference(a, b)).mean[0], 2)

    # The hardware near plane exposes the high-frequency grating in a
    # horizontal strip below the player's eye. Water refraction obscures it.
    bottom = (200, 266, 463, 287)
    above = (140, 16, 453, 82)
    steps = re.split(r"^BENCH_(\w+)", log, flags=re.M)
    distances = {}
    for label, text in zip(steps[1::2], steps[2::2]):
        near = re.findall(r"^\[water-edge\].* near ([\d.]+)", text, flags=re.M)
        if near:
            distances[label] = float(near[-1])
    return dict(bottom=[pair(i, bottom) for i in ("high", "one", "lip", "flat", "skim")],
                steep=[pair(i, above) for i in ("steep", "reverse", "down", "up")],
                far=shift("clear"), manual=pair("manual", bottom), distances=distances)


def verify_moving_edge(m):
    for old, new in m["bottom"]:
        require(old > 10 and new < 8 and new < .66 * old, "Near clip revealed a strip of bare grating")
    for old, new in m["steep"]:
        require(new < old * .7, "Water line clipped at a steep or reverse angle")
    require(m["far"] < 2, "Unnecessary near-plane change away from the water")
    require(min(m["manual"]) > 10 and abs(m["manual"][0] - m["manual"][1]) < 1.5,
            "The automatic clip plane superseded a manual r_nearz")
    near = m["distances"]
    require(0 < near.get("lipv1", 10) < .20 and near.get("clearv1", 0) > 6.2,
            "The near plane must follow the moving water surface")
    return m


def measure_canals_metal(images, log):
    from PIL import ImageChops, ImageStat
    rows = re.findall(r"^\[pbr\] (.+)", log, re.M)
    for material, puddles in (("metalgrate016a", 1), ("metalpipe009a", 0)):
        require(any(material in row and "DEFERRED_BRUSH" in row and "MRAO=pbr/" in row
                    and f"noPuddle={puddles}" in row and "legacyMetal=1" in row for row in rows),
                f"Missing converted gloss mask or drainage for {material}")
    air = re.findall(r"-> exposure ([\d.]+)", log.split("BENCH_air")[-1])
    require(air and float(air[-1]) > 3.2, "Moving-water exposure did not release on the ramp")

    def average(key, box=None):
        target = images[key].convert("L")
        return round(ImageStat.Stat(target.crop(box) if box else target).mean[0], 2)

    def difference(a, b):
        return round(max(ImageStat.Stat(ImageChops.difference(images[a], images[b])).mean), 2)

    def black(key):
        h = images[key].convert("L").histogram()
        return round(sum(h[:8]) * 100 / sum(h), 2)

    pipe = (6, 195, 99, 262)
    m = {k: average(k, pipe) for k in ("packed", "converted", "legacy", "reset")}
    m.update(rawBlack=black("packed"), black=black("converted"),
             resetDelta=difference("reset", "converted"), legacyDelta=difference("legacy", "legacyCoat"))
    for name in ("ladder", "edge", "pool"):
        m[name] = [average(name + mode) for mode in ("local", "free", "restore")]
    return m


def verify_canals_metal(m):
    require(7 < m["converted"] < 14 and m["converted"] > m["packed"] + 4,
            "The dark pipe lost its original gloss signal")
    require(m["black"] < 17 and m["black"] < 0.6 * m["rawBlack"], "Excessive black clipping below the grate")
    require(m["legacyDelta"] < 1.5 and m["resetDelta"] < 1.5 and abs(m["reset"] - m["converted"]) < 1.0,
            "Conversion leaked into legacy shading or did not reset")
    for key in ("ladder", "edge", "pool"):
        active, off, back = m[key]
        require(15 < active < 40 and off - active > 4 and abs(active - back) < 2.8,
                f"Moving-water exposure inconsistent at {key}")
    return m


def measure_flood(images, log):
    from PIL import ImageChops, ImageStat
    require(re.search(r"^\[FogView\].*\bpl 3 leaf -1 eye 0 fog 0 600 .*usesMap 1", log, re.M),
            "The player never entered moving water outside a BSP water leaf")
    require(re.search(r"^\[FogView\].*\bpl 0 .*fog 512 10000 .*usesMap 0", log, re.M),
            "Weather fog never returned")

    def channels(key):
        return [round(x, 2) for x in ImageStat.Stat(images[key].crop((190, 34, 301, 79))).mean]

    def difference(a, b):
        delta = ImageChops.difference(images[a], images[b])
        return round(max(ImageStat.Stat(delta).mean), 2)

    return dict(dive=channels("dive"), ladder=channels("ladder"), boundary=channels("boundary"),
                surface=channels("surface"), auto=difference("dive", "authored"),
                reset=difference("again", "authored"), air=difference("dry", "air"),
                mismatch=difference("weather", "authored"))


def verify_flood(m):
    for side in ("dive", "ladder", "boundary"):
        r, g, b = m[side]
        require(24 < g < 88 and r + 14 < min(g, b), f"Missing immersion fog at {side}")
    require(max(m["surface"]) < 79, "White fog leaked into the moving water surface")
    require(m["mismatch"] > 10 and max(m["auto"], m["reset"]) < 4,
            "Automatic fog does not match the local fog controller")
    require(m["air"] < 6, "Underwater haze survived surfacing")
    return m


def aa_layout(mode, scale, hdr, motion, upsample, width, height):
    """Input, history, extra depth and use of the object vector channel."""
    temporal = mode >= 3
    frame = (int(width * scale + .5) & ~1, int(height * scale + .5) & ~1)
    history = (width, height) if hdr and upsample else frame
    return (mode, mode, *frame, *(history if temporal else (0, 0)),
            int(temporal and not hdr), int(temporal and hdr and motion))


def verify_aa_cache(block, tag, mode, hdr):
    """Check actual named textures, including those still held by cached materials."""
    readings = re.findall(r"\[aa-cache\] hist=([01]{2}) depth=([01]) smaa=([01]{2})", block)
    require(readings, f"Missing AA texture cache diagnostics at {tag}")
    expected = ("11" if mode >= 3 else "00", str(int(mode >= 3 and not hdr)),
                "11" if mode == 2 else "00")
    require(readings[-1] == expected, f"{tag} expected AA textures {expected}, got {readings[-1]}")
    # Older captures only recorded motion16. On the mixed-MRT 960M
    # fixture HDR retains material precision independently of that switch.
    if "material16=" in block:
        wide = re.findall(r"^\[aa\] .*? material16=([01])\s*$", block, re.M)
        require(wide and int(wide[-1]) == int(bool(hdr)), f"{tag} wrong HDR material precision")


def measure_aa_modes(images, log, route, width, height):
    from PIL import ImageStat

    blocks = re.split(r"^BENCH_(\w+)", log, flags=re.M)
    by_tag = dict(zip(blocks[1::2], blocks[2::2]))
    regex = (r"^\[aa\] requested=(\d+) active=(\d+) frame=(\d+)x(\d+) "
             r"history=(\d+)x(\d+) depth=(\d+) motion16=(\d+)")
    report = {}
    for flags, cmd in route:
        if "shot" not in flags:
            continue
        tag = re.search(r"BENCH_(\w+)", cmd)[1]
        options = dict(re.findall(r"\b(r_\w+)\s+([\d.]+)", cmd))
        expected = aa_layout(int(options["r_deferred_aa"]), float(options["r_hl2rpm_renderscale"]),
                             int(options["r_hl2rpm_hdr_scene"]), int(options["r_deferred_motion"]),
                             int(options["r_deferred_taau"]), width, height)
        samples = re.findall(regex, by_tag.get(tag, ""), re.M)
        require(len(samples) >= 2, f"Missing AA diagnostics at {tag}")
        actual = tuple(map(int, samples[-1]))
        require(expected == actual, f"{tag} expected {expected}, got {actual}")
        verify_aa_cache(by_tag[tag], tag, actual[1], int(options["r_hl2rpm_hdr_scene"]))
        stats = ImageStat.Stat(images[tag].convert("L"))
        if options.get("r_deferred_taa_debug") == "1":
            # At rest the vectors should be nearly black. In particular, an
            # FXAA fallback would leave the ordinary colour image on screen.
            require(stats.mean[0] < 3 and stats.stddev[0] < 10, f"Unexpected camera motion or no TAA at {tag}")
        else:
            require(8 < stats.mean[0] < 245 and stats.stddev[0] > 9, f"Invalid image at {tag}")
        report[tag] = round(stats.mean[0], 2)
    if "aacompact" in report:
        require(abs(report["aacompact"] - report["aaback"]) < 5, "Image changed after restoring AA")
    return report


def check_visible_hands(paths):
    from PIL import Image, ImageStat
    require(len(paths) == 9, "Use the full meridian_hands.txt capture")
    # Compare red/green chromaticity of the grip under the same light.
    # A stale generated albedo used to override all suit changes even
    # while the material variables in the console were correct.
    samples = []
    for path in paths:
        with Image.open(path) as image:
            require(image.size == (1280, 720), "Use the 1280x720 viewmodel fixture")
            r, g, b = ImageStat.Stat(image.crop((788, 612, 960, 716))).mean
            samples.append((r-g) / max(r+g+b, 1.0))
    bare = [samples[i] for i in (0, 1, 7, 8)]
    work = samples[2:4]
    hazmat = samples[4:6]
    require(min(bare) > max(work) + .04, "Citizen arms still use the worker or HEV sheet")
    require(min(work) > max(hazmat) + .06 and max(hazmat) < -.02, "Hazmat arms did not change")
    require(max(hazmat) + .06 < samples[6] < min(bare) - .03, "HEV arms did not return")
    require(max(bare)-min(bare) < .045, "Suit did not survive a full material reload")
    return [round(v, 3) for v in samples]


def check_hands(log):
    expected = ("citizen", "citizen", "worker", "worker", "hazmat", "hazmat", "hev", "citizen")
    names = ["models/weapons/v_hand/" + ("v_hand_sheet" if key == "hev"
             else "hl2rpm/v_hand_sheet_" + key) for key in expected]
    for key, suffix in (("basetexture", ""), ("bumpmap", "_normal")):
        textures = re.findall(rf"(?m)^\s*\${key}: found 1 type 3 texture (\S+)", log)
        require(textures == [path + suffix for path in names],
                f"Check {key} after specular switch and material reload")
    require(len(re.findall(r"\[weapon\] active 'weapon_pistol', vm drawn 1", log)) == 9,
            "Check viewmodel visibility through reloads")
    return dict(suit_samples=len(names), weapon="weapon_pistol")


def measure_plaster(images):
    """Lift on d1_trainstation_03. Sample actual shaded frames on both sides
    of a camera turn. The debug pass can choose a different texture mip.
    Include the near wall at the right edge where it still sees the mask.
    """
    from PIL import ImageChops, ImageStat

    def portion(img, limit):
        return sum(img.histogram()[limit:]) / (img.width * img.height)

    def plaster(key, box):
        sleeve = images[key].crop(box).convert("L")
        stats = ImageStat.Stat(sleeve)
        med = max(1, stats.median[0])
        delta = ImageChops.difference(sleeve.crop((0, 0, sleeve.width, sleeve.height-1)),
                                      sleeve.crop((0, 1, sleeve.width, sleeve.height)))
        return {"median": med,
                "dark": 1 - portion(sleeve, round(med * .68)),
                "variation": stats.stddev[0] / max(stats.mean[0], 1),
                "gradient": ImageStat.Stat(delta).mean[0] / med}

    def covered(key):
        red, green, _ = images[key].split()
        return portion(ImageChops.subtract(green, red), 36)

    front = (287, 196, 352, 449)
    after_turn = (891, 257, 956, 518)
    wall = (1810, 0, 1920, 450)
    red, green, blue = images["plasterEnergy"].crop(wall).split()
    missing = ImageChops.subtract(ImageChops.darker(red, blue), green)
    mask = images["plasterMask"].crop(wall).getchannel("B")
    return {"plaster": [plaster("pilaster", front), plaster("pilasterRight", after_turn),
                        plaster("pilasterReturn", front)],
            "baked": min(covered(k) for k in ("plasterLightmap", "plasterBack")),
            "missing": portion(missing, 24),
            "emitting": portion(mask, 11),
            "irradiance": ImageStat.Stat(green).mean[0]}


def verify_plaster(m):
    require(m["baked"] > .999 and m["missing"] < .004,
            "A partial self illumination mask displaced baked lighting")
    require(.002 < m["emitting"] < .25 and 12 < m["irradiance"] < 145,
            "Expected both emission and irradiance on the wall by the lift")
    for sample in m["plaster"]:
        require(27 < sample["median"] < 106, "Lost exposure on stair plaster")
        require(sample["dark"] < .12 and .056 < sample["variation"] < .245,
                "Dark islands on lift pilaster or missing surface detail")
        require(.012 < sample["gradient"] < .072,
                "Lift pilaster lost detail or has sharp holes in its lightmap")
    return m


def measure_cobbles(images):
    """Scan the street below the shield. Use actual 8-bit G-buffer diagnostics."""
    from PIL import ImageChops

    w, h = images["stoneWet"].size
    require((w, h) == (1280, 720), "Use 1280x720 for cobble rim gradients")
    crop = (140, 435, 1140, 704)
    def channel(key):
        return images["stone"+key].crop(crop).getchannel("G")

    mask = channel("Water")
    rough = channel("Rough")
    planes = {k: images["stone"+k].crop(crop).convert("L") for k in ("Flat", "Back", "Wet")}
    delta = ImageChops.difference(planes["Back"], planes["Flat"])
    drift = ImageChops.difference(planes["Back"], planes["Wet"])
    n = mask.width * mask.height
    def pct(k):
        return round(100 * k / n, 3)

    def average(image, lo, hi):
        keys = mask.point(lambda v: 255 if lo <= v <= hi else 0)
        hist = image.histogram(keys)
        return round(sum(i*c for i,c in enumerate(hist))/max(1, sum(hist)), 2)

    jumps = 0
    for x, y in ((1, 0), (0, 1)):
        a = mask.crop((x, y, mask.width, mask.height))
        b = mask.crop((0, 0, mask.width-x, mask.height-y))
        jumps += sum(ImageChops.difference(a, b).histogram()[154:])
    hist = mask.histogram()
    return dict(pool=pct(sum(hist[192:])), rim=pct(sum(hist[28:227])), jumps=jumps,
                half=pct(sum(channel("Half").histogram()[192:])),
                film=pct(sum(channel("Film").histogram()[192:])),
                edge_roughness=average(rough, 66, 178), pool_roughness=average(rough, 246, 255),
                reflection=average(delta, 230, 255), outside=average(delta, 0, 7),
                repeat=average(drift, 230, 255))


def verify_cobbles(m):
    require(12 < m["pool"] < 64 and 1 < m["half"] < m["pool"]-2,
            f"Missing or saturated waterline: {m}")
    require(m["film"] < .5, "Wet cobbles acquired standing water with zero fill")
    require(m["rim"] > 6 and m["jumps"] < 360, f"Hard cut between water and pavement: {m}")
    require(m["pool_roughness"] + 13 < m["edge_roughness"] < 106,
            f"Shallow water reflects as a polished mirror: {m}")
    require(m["reflection"] > 8 and max(m["outside"], m["repeat"]) < m["reflection"] * .55,
            f"Unstable or missing planar contribution: {m}")
    return m


def measure_checkpoint(image):
    from PIL import ImageStat

    # 512x288, 4:3 base FOV 90. Avoid frame bars, the two side
    # lights and the moving scanner. The upper wall is behind the glass.
    def sample(rect):
        return ImageStat.Stat(image.crop(rect)).median
    return dict(left=sample((222, 125, 246, 132)),
                right=sample((261, 125, 284, 132)),
                wall=sample((228, 102, 246, 111)))


def verify_checkpoint(samples):
    # Disabling planar reflection or rebuilding the leaf list used to
    # restore the panes. Compare the same camera with both controls.
    for label, row in samples.items():
        wall = row["wall"][1]
        for side in ("left", "right"):
            red, green, _ = row[side]
            require(35 < green < 180 and green - red > 10 and wall - green > 26,
                    f"{label} {side} pane is missing, unfiltered or obscured")
    for label, other in (("portalRain", "portalNoMirror"),
                         ("portalRain", "portalRebuild"),
                         ("portalReuse", "portalRebuild"),
                         ("portalWet", "portalSun")):
        for side in ("left", "right"):
            delta = abs(samples[label][side][1] - samples[other][side][1])
            require(delta < 22, f"{label} {side} pane changed by {delta} vs {other}")
    return dict(checkpoint=samples)


def check(folder):
    from PIL import Image
    root = folder.resolve(strict=True)
    meta = json.loads((root / 'summary.json').read_bytes())
    level = meta['map']
    lights = level == 'rpm_lab_dynamic'
    station = level == 'd1_trainstation_02'
    ravenholm = level == 'd1_town_02a'
    first = meta["steps"][0]["label"] if meta["steps"] else ""
    if level == "c27_luggage" and first == "citizen":
        log = (root / 'hl2rpm' / 'console.log').read_text(encoding="utf-8", errors="replace")
        paths = sorted((root / 'hl2rpm/screenshots').glob('c27_luggage*.jpg'))
        return dict(map=level, grip=check_visible_hands(paths), **check_hands(log))
    clock_cut = station and first == "basenight"
    sheltered = station and first == "booth23clearref"
    steam = station and first == "emptyCanopy"
    if level == "ep2_outland_07" and first == "empty":
        log = (root / 'hl2rpm' / 'console.log').read_text(encoding='utf-8', errors='replace')
        return dict(map=level, **check_wire_perf(meta.get("timeline", []), log))
    aa_modes = level == "ep2_outland_06" and first in ("aacompact", "aaldr3step0")
    cavity = level == "ep2_outland_06" and first == "cavity"
    corridor = level == 'ep2_outland_06' and first == 'lit'
    fx = {("ep2_outland_06", "projector23v1"): "barrier",
          ("ep2_outland_07", "farm23v1"): "smoke"}.get((level, first))
    glazing = first.startswith("pane") and level in ("ep2_outland_06", "ep1_c17_02", "d3_c17_10b")
    plaster = level == "d1_trainstation_03" and first == "pilaster"
    wire = level == 'ep2_outland_07' and first == 'wireSky'
    panels = level == 'ep2_outland_07' and first == 'openRoof'
    shafts = level == 'ep2_outland_07' and not fx and not wire and not panels
    tunnels = level == 'd2_coast_05'
    overlay = level == "ep2_outland_06" and first == "overlay"
    rooms = level == "ep2_outland_10" and first == "roomOpen"
    skylights = level == "ep2_outland_06a" and first == "roofNight"
    impacts = level == "ep2_outland_10" and first == "impactAmbient"
    perimeter = level == "ep2_outland_10" and first == "forest"
    trail = level == "ep2_outland_10" and first == "clearNight"
    paint = level == "ep2_outland_10" and first == "hood"
    flood = level == "d1_canals_03" and first == "flood"
    flare = level == "ep2_outland_10" and first == "arrival23glow1"
    backdrop = {("ep2_outland_10", "mouthDay"): "tunnel",
                ("ep1_c17_01", "ruinDay"): "rubble"}.get((level, first))
    prison = level in ("d2_prison_06", "d2_prison_08") and first == "plateDay"
    steps_map = level == "rpm_lab_steps"
    rotation = level == "rpm_lab_rotation"
    canopy = level == "rpm_lab_canopy"
    water_edge = level == "d1_canals_03" and first == "risingLip"
    metal = level == "d1_canals_03" and first == "rising"
    inspect_images = (plaster or impacts or skylights or rooms or panels or water_edge or metal or canopy or rotation or steps_map or prison or aa_modes or flood or cavity or flare or bool(backdrop) or wire or paint or trail or perimeter
                      or station or ravenholm or corridor or shafts or tunnels or overlay or glazing or bool(fx))
    require(lights or inspect_images or level == 'ep2_outland_06', f'Unexpected scene {level}')
    require(meta['fov_desired'] == 90 and meta['width']*9 == meta['height']*16, 'Requires FOV 90 and 16:9')
    fixture = 'meridian_light_switch.txt' if lights else 'meridian_resize.txt'
    if tunnels:
        fixture = 'meridian_coast_tunnels.txt'
    if shafts:
        fixture = 'meridian_shafts.txt'
        if first == 'tilt39_1':
            fixture = 'meridian_pitch.txt'
    if aa_modes:
        fixture = "meridian_aa_modes.txt" if first == "aacompact" else "meridian_aa_vectors.txt"
    if cavity:
        require((meta["width"], meta["height"]) == (1920, 1080), "Cavity test requires 1920x1080")
        fixture = "meridian_cavity.txt"
    if overlay:
        fixture = "meridian_overlays.txt"
    if corridor:
        fixture = 'meridian_corridor.txt'
    if ravenholm:
        fixture = 'meridian_ravenholm.txt'
    if station:
        fixture = {'booth23clearref': 'meridian_shelter.txt',
                   'basenight': 'meridian_clock_cut.txt',
                   'portalRain': 'meridian_checkpoint.txt',
                   'stoneWet': 'meridian_cobbles.txt',
                   'rain': 'meridian_station_windows.txt',
                   'lampMean': 'meridian_meter.txt',
                   'skyNight': 'meridian_station_gi.txt',
                   'stonenormal': 'meridian_station_flux.txt',
                   'b0': 'meridian_storm_banks.txt'}.get(first, 'meridian_station_check.txt')
    if wire:
        require((meta["width"], meta["height"]) == (1920, 1080), "Wire coverage requires 1920x1080")
        fixture = "meridian_wire.txt"
    if paint:
        fixture = "meridian_paint.txt"
    if trail:
        fixture = "meridian_smoke_trail.txt"
    if perimeter:
        fixture = "meridian_night_perimeter.txt"
    if fx:
        fixture = f'meridian_night_{fx}.txt'
    if glazing:
        fixture = f'meridian_panes_{level}.txt'
    if flood:
        fixture = "meridian_flood.txt"
    if flare:
        fixture = "meridian_tunnel_flare.txt"
    if backdrop:
        fixture = f"meridian_backdrop_{backdrop}.txt"
    if prison:
        fixture = f"meridian_{level}.txt"
    if steps_map:
        fixture = "meridian_steps.txt"
    if canopy:
        fixture = "meridian_canopy.txt"
    if water_edge:
        fixture = "meridian_canals_edge.txt"
    if metal:
        fixture = "meridian_canals_metal.txt"
    if rotation:
        fixture = "meridian_rotation.txt"
    if steam:
        fixture = "meridian_steam.txt"
    if panels:
        fixture = "meridian_window_panels.txt"
    if impacts:
        fixture = "meridian_impacts.txt"
    if skylights:
        fixture = "meridian_skylights.txt"
    if rooms:
        fixture = "meridian_window_rooms.txt"
    if plaster:
        fixture = "meridian_plaster.txt"
    if clock_cut or sheltered or steam or rotation or panels or rooms or plaster:
        require((meta["width"], meta["height"]) == (1920, 1080), f"{fixture} requires 1920x1080")
    route = steps((HERE / fixture).read_text(encoding='utf-8'))
    labels = [re.search(r'BENCH_(\w+)', cmd)[1] for flags, cmd in route if 'shot' in flags]
    require([s['label'] for s in meta['steps']] == labels, f'Expected {fixture}')
    require(len(meta.get('images', [])) == len(labels), 'Requires screenshots, omit --frames')
    log = (root / 'hl2rpm' / 'console.log').read_text(encoding='utf-8', errors='replace')
    matches = re.findall(r'^\[deferred\] Resize complete in ([\d.]+) ms, lamps (\d+)/(\d+)', log, re.M)
    require(inspect_images or len(matches) >= (8 if lights else 4), 'The render targets did not change')
    if lights:
        sizes = [(int(s), int(p)) for _, s, p in matches]
        require((128,128) in sizes and (2048,1024) in sizes and sizes[-1] == (512,256),
                'Shadow map dimensions did not follow the selected quality')
    elif not inspect_images:
        sizes = re.findall(r'^\[deferred\] screen RTs resized: back=\S+ frame=(\d+)x(\d+)', log, re.M)
        verify_frame_sizes(sizes, meta['width'], meta['height'])
    values = {}
    for label, file in zip(labels, meta['images']):
        path = (root / file).resolve(strict=True)
        require(path.is_relative_to(root) and path.suffix.lower() == '.jpg', f'Unexpected image path at {label}')
        with Image.open(path) as jpeg:
            require(jpeg.size == (meta['width'], meta['height']), f'Unexpected resolution at {label}')
            image = jpeg.convert('RGB')
            if rotation:
                w, h = image.size
                values[label] = image.crop((w//5, h//5, w*4//5, h*4//5))
            elif sheltered:
                values[label] = measure_shelter(image, label)
            elif clock_cut:
                values[label] = measure_clock_cut(image)
            elif plaster or cavity or wire or steps_map or panels or rooms or fixture == 'meridian_cobbles.txt':
                values[label] = image
            elif inspect_images:
                values[label] = image.resize((512, 288), Image.Resampling.BILINEAR)
            else:
                values[label] = measure_lamps(image) if lights else blue_pixels(image)
    if rotation:
        return dict(map=level, **verify_rotation(values))
    if impacts:
        return dict(map=level, **verify_impacts(measure_impacts(values, log)))
    if skylights:
        return dict(map=level, **verify_skylights(measure_skylights(values)))
    if rooms:
        return dict(map=level, **verify_rooms(measure_rooms(values)))
    if panels:
        return dict(map=level, **verify_panels(measure_panels(values)))
    if steam:
        return dict(map=level, **verify_steam(measure_steam(values, log)))
    if sheltered:
        return dict(map=level, **verify_shelter(values))
    if clock_cut:
        return dict(map=level, **verify_clock_cut(values))
    if aa_modes:
        return dict(map=level, **measure_aa_modes(values, log, route, meta["width"], meta["height"]))
    if cavity:
        return dict(map=level, **verify_cavity(measure_cavity(values, log)))
    if flood:
        return dict(map=level, **verify_flood(measure_flood(values, log)))
    if flare:
        return dict(map=level, **verify_flare(measure_flare(values)))
    if water_edge:
        return dict(map=level, **verify_moving_edge(measure_moving_edge(values, log)))
    if metal:
        return dict(map=level, **verify_canals_metal(measure_canals_metal(values, log)))
    if plaster:
        return dict(map=level, **verify_plaster(measure_plaster(values)))
    if steps_map:
        return dict(map=level, **verify_steps(measure_steps(values)))
    if canopy:
        return dict(map=level, **verify_canopy(measure_canopy(values, log)))
    if prison:
        lift = level == "d2_prison_08"
        return dict(map=level, **verify_prison(measure_prison(values, log, lift), lift))
    if backdrop:
        return dict(map=level, **verify_backdrop(measure_backdrop(values, log, backdrop), backdrop))
    if wire:
        return dict(map=level, **verify_wire(values))
    if paint:
        return dict(map=level, **verify_paint(measure_paint(values, log)))
    if trail:
        return dict(map=level, **verify_trail(measure_trail(values)))
    if perimeter:
        return dict(map=level, **verify_perimeter(measure_perimeter(values, log)))
    if fx:
        return dict(map=level, **verify_fx(measure_fx(values, log, fx), fx))
    if glazing:
        return dict(map=level, windows=measure_glazing(level, values))
    if tunnels:
        return dict(map=level, **verify_tunnels(measure_tunnels(values)))
    if fixture == 'meridian_pitch.txt':
        return dict(map=level, **verify_pitch(measure_pitch(values)))
    if shafts:
        return dict(map=level, **verify_shafts(measure_shafts(values)))
    if overlay:
        return dict(map=level, **verify_overlay(measure_overlay(values)))
    if corridor:
        return dict(map=level, **verify_corridor(measure_corridor(values)))
    if ravenholm:
        return dict(map=level, **verify_ravenholm(measure_ravenholm(values), log))
    if fixture == 'meridian_cobbles.txt':
        return dict(map=level, **verify_cobbles(measure_cobbles(values)))
    if fixture == 'meridian_checkpoint.txt':
        samples = {k: measure_checkpoint(im) for k, im in values.items()}
        return dict(map=level, **verify_checkpoint(samples))
    if fixture == 'meridian_meter.txt':
        return dict(map=level, **verify_meter(measure_meter(values, log)))
    if fixture == 'meridian_station_flux.txt':
        return dict(map=level, **verify_window_flux(measure_window_flux(values)))
    if fixture == 'meridian_station_gi.txt':
        return dict(map=level, **verify_station_gi(measure_station_gi(values, log)))
    if fixture == 'meridian_station_windows.txt':
        return dict(map=level, **verify_windows(measure_windows(values, log)))
    if fixture == 'meridian_storm_banks.txt':
        return dict(map=level, **verify_storm(measure_storm(values)))
    if station:
        return dict(map=level, **verify_station_metrics(measure_station(values, log)))
    result = verify_lamps(values) if lights else verify_sky(values)
    return dict(map=level, changes=len(matches), **result)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('runs', nargs='+', type=Path)
    opts = ap.parse_args()
    for path in opts.runs:
        print(json.dumps(check(path)))


if __name__ == '__main__':
    main()
