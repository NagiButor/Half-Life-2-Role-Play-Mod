"""Chair motions for a citizen who still owns the ration issued at a dispenser.

The bag is bone-merged to the right wrist. Use the resident's own receive
grip as a pair: independently animated wrists would separate from the bag.
All distances are in Hammer units, model space (+X facing, +Y left).
"""
import numpy as np

from .. import ik, layers, posebuilder as pb, qmath as q, rig as R
from . import sit_chair as chair

PREFIX = "rpm_parcel_chair_"
PARTS = ("enter", "idle", "exit")


def _wait(rig, skel, h, name):
    """Check the seal, listen out for another number, pull the parcel closer.

    The feet stay planted. The three neutral holds allow the same phase
    separation as a bench of unladen citizens.
    """
    stand, sit = chair.bases(rig, skel)
    g = chair.seat_geometry(h)
    neutral = [0, 0, 0]
    tracks = {
        "base": pb.Track((0, 1)),
        "pelvis": pb.Track((0, g["pelvis"])),
        "l_foot": pb.Track((0, g["l_foot"])),
        "r_foot": pb.Track((0, g["r_foot"])),
        "l_knee": pb.Track((0, [1, 0.18, 0.1])),
        "r_knee": pb.Track((0, [1, -0.18, 0.1])),
        "spine": pb.Track((0, neutral), (1.7, neutral), (3.0, [7, -3, 0]),
                          (4.6, [6, -1, 0]), (6.2, neutral), (9.9, neutral),
                          (11.6, [-2, 6, 1]), (13.2, [-2, 6, 1]), (14.8, neutral),
                          (17.4, neutral), (19.0, [3, 0, -2]), (20.1, [3, 0, -2]),
                          (21.7, neutral)),
        "head": pb.Track((0, [chair.SEAT_HEAD, 0, 0]), (1.2, [-3, 0, 0]),
                         (2.0, [23, -1, 3]), (4.8, [19, 3, 4]), (5.7, [-3, 0, 0]),
                         (9.1, [-3, 0, 0]), (9.85, [-6, 31, 2]),
                         (12.6, [-5, 25, 0]), (13.5, [2, 6, 0]), (14.5, [-3, 0, 0]),
                         (17.6, [-3, 0, 0]), (18.5, [8, -20, 1]), (20.4, [4, -22, 1]),
                         (21.3, [-4, -5, 1]), (22.1, [-3, 0, 0])),
    }
    c = pb.build(rig, stand, sit, tracks, 24, name=name, loop=True, flat_feet=stand)
    layers.breathe(c, seated=True, amount=0.7)
    return c


def _pair(points, rig, key):
    return 0.5 * (points[..., rig.index("l_" + key), :] + points[..., rig.index("r_" + key), :])


def _grip(c, ref, skel, part):
    rig = c.rig
    # Keep the receive grip, including fingers and shoulder roll. IK will
    # correct for the weight shift of the body relative to the parcel.
    for side in ("l", "r"):
        base = rig.index(side + "_clavicle")
        bones = [base] + rig.descendants(base)
        c.pos[:, bones] = ref.pos[0, bones]
        c.quat[:, bones] = ref.quat[0, bones]
    points, _ = c.world()
    rest, angles = (x[0] for x in ref.world())
    times = np.arange(c.frames) / c.fps
    on_lap = {"enter": pb.Track((1.15, 0), (1.75, 0.66), (2.32, 1)),
              "idle": pb.Track((0, 1)),
              "exit": pb.Track((0, 1), (0.68, 0))}[part].sample(times).reshape(-1, 1)
    shift = np.zeros((c.frames, 3))
    if part == "idle":
        shift = pb.Track((0, [0, 0, 0]), (1.55, [0, 0, 0]), (2.65, [1.1, -0.3, 1.3]),
                         (4.7, [1.1, -0.3, 1.3]), (5.95, [0, 0, 0]), (17.55, [0, 0, 0]),
                         (18.45, [0.6, 0, 1.8]), (19.22, [-0.2, -0.4, 1.65]),
                         (20.4, [0, 0, 0])).sample(times)
    shoulder = _pair(points, rig, "upperarm")
    hip = _pair(points, rig, "thigh")
    knee = _pair(points, rig, "calf")
    wrist = rest[rig.index("r_hand")]
    carried = shoulder + (wrist - _pair(rest, rig, "upperarm"))
    lap = hip * 0.5 + knee * 0.5
    lap[:, 1] = wrist[1]
    lap[:, 2] += 7.2 if skel == "female" else 7.7
    lap[:, 2] += np.maximum(0., hip[:, 2] - knee[:, 2]) * 0.3
    anchor = carried * (1.0 - on_lap) + lap * on_lap + shift
    if skel == "female":
        anchor[:, 0] += 3.4 - 1.55 * on_lap[:, 0]
        anchor[:, 2] += 0.65
    else:
        anchor[:, 0] -= 0.42
    anchor[:, 2] = np.maximum(anchor[:, 2], hip[:, 2] * 0.40 + knee[:, 2] * 0.60 + 8.65)
    anchor[:, 2] -= (1.05 if skel == "female" else 0.72) * on_lap[:, 0]
    # Rotate the package and the supporting hand about the right wrist.
    tilt = np.radians((46.5 if skel == "female" else 32.0) * on_lap[:, 0] - 4 * shift[:, 2])
    if part == "exit":
        # The trunk inclines before the seat clears. Tip the top seam
        # out so the chin can pass it during the push-off.
        swing = pb.Track((0, 0), (.45, .70), (.90, 1.), (1.18, 1.), (1.72, 0)).sample(times)
        tilt += np.radians(35) * swing * (1.0 - on_lap[:, 0])
        anchor[:, 0] += 4.2 * swing
    if part == "enter":
        reach = pb.Track((0.94, 0), (1.30, 1), (1.65, 1), (2.25, 0)).sample(times)
        tilt += np.radians(12) * reach * (1.0 - on_lap[:, 0])
        anchor[:, 0] += 1.3 * reach
    rot = q.from_axis_angle(np.array([0., 1., 0.]), tilt)
    for side in ("l", "r"):
        h = rig.index(side + "_hand")
        offset = q.rotate(rot, rest[h] - wrist)
        pole = rest[rig.index(side + "_forearm")] - rest[rig.index(side + "_upperarm")]
        if skel == "male":
            pole[1] *= 0.46
            pole[0] -= 2.0
        ik.arm(c, side, anchor + offset, elbow_dir=pole, hand_world=q.mul(rot, angles[h]))
    return c


def pose(rig, skel, h, part):
    from ..library import STOCK
    if skel not in ("female", "male"):
        raise ValueError(skel)
    fn = {"enter": chair.enter, "idle": _wait, "exit": chair.exit_}[part]
    base = fn(rig, skel, h, name=PREFIX + part)
    grip = R.stock_clip(rig, STOCK[skel][0], "idlepackage")
    return _grip(base, grip, skel, part)
