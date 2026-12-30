"""Bake Manny arm layers in an isolated UE editor project containing the source clips.
The exported animations have no runtime dependency on Lyra or on the editor tools.
"""
import math
import unreal as u

ROOT = '/Game/Lee_FPS/'
OUT = ROOT + 'Animations/Combat/Carry/'
LYRA = '/Game/Characters/Heroes/Mannequin/Animations/'
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
ap = u.AnimPoseExtensions


def load(path):
    asset = assets.load_asset(path)
    if not asset:
        raise RuntimeError(path)
    return asset


# All transforms below use XYZW quaternions and centimetres.
def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def mul(a, s):
    return tuple(x * s for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def norm(a):
    return math.sqrt(dot(a, a))


def unit(a):
    return mul(a, 1.0 / max(1e-8, norm(a)))


def cross(a, b):
    return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])


def inv(q):
    return (-q[0], -q[1], -q[2], q[3])


def qm(a, b):
    xyz = add(add(mul(a[:3], b[3]), mul(b[:3], a[3])), cross(a, b))
    return xyz + (a[3]*b[3] - dot(a[:3], b[:3]),)


def rot(q, v):
    c = mul(cross(q, v), 2)
    return add(v, add(mul(c, q[3]), cross(q, c)))


def axis(v, deg):
    half_angle = math.radians(deg) * 0.5
    return mul(unit(v), math.sin(half_angle)) + (math.cos(half_angle),)


def swing(a, b):
    a, b = unit(a), unit(b)
    return unit(cross(a, b) + (1.0 + dot(a, b),))


def blend(a, b, k):
    return add(mul(a, 1-k), mul(b, k))


def between(a, low, high):
    return max(low, min(high, a))


neutral = axis((0, 1, 0), -90)

# Source cycle, seconds, centre in chest space (left, forward, up), yaw across
# the torso, elevation, bank, and the weight of the source wrist excursion.
LAYERS = {
    'Draw':       ('Equip',          .55, (-6, 27, -18), 47, -22,  0, .20),
    'Idle':       ('Idle_Hipfire',  8.33, (-6, 27, -18), 47, -22,  0, .98),
    'Walk':       ('Walk_Fwd',      2.00, (-7, 26, -16), 52, -20, -3, .75),
    'Run':        ('Jog_Fwd',       1.70, (-6, 24, -12), 65, -16, -8, .44),
    'Stop':       ('Jog_Fwd_Stop',   .70, (-7, 26, -15), 54, -21, -5, .72),
    'Jump':       ('Jump_Start',     .53, (-6, 25, -11), 61, -11, -6, .38),
    'Fall':       ('Jump_Fall_Loop', 2.50, (-7, 26, -12), 55, -14,  3, .60),
    'Land':       ('Jump_Fall_Land', .43, (-6, 26, -13), 60, -10, -8, .74),
    'Crouch':     ('Crouch_Idle',   4.67, (-6, 27, -11), 54,  -6, -4, .95),
    'CrouchWalk': ('Crouch_Walk_Fwd',1.93,(-7, 26, -10), 56,  -5, -7, .74),
    'Slide':      ('Crouch_Walk_Fwd',1.0, (-5, 24, -12), 68,  -6,-12, .48),
    'Roll':       ('Jump_Apex',      .84, (-5, 20, -13), 78,  -1,-18, .20),
    'Hop':        ('Jump_Apex',      .62, (-6, 24, -11), 62, -12,-10, .52),
}


def sample(clip, t):
    return ap.get_anim_pose_at_time(clip, t * clip.get_play_length(), u.AnimPoseEvaluationOptions())


def pose_bone(pose, name, space=u.AnimPoseSpaces.WORLD):
    transform = ap.get_bone_pose(pose, name, space)
    p, q = transform.translation, transform.rotation
    return (p.x, p.y, p.z), (q.x, q.y, q.z, q.w)


def chest(pose):
    origin, spine = pose_bone(pose, 'spine_05')
    correction = qm(neutral, inv(spine))
    def relative(name):
        p, q = pose_bone(pose, name)
        return rot(correction, sub(p, origin)), qm(correction, q)
    return relative


def arm_rotations(rest, side, end, wrist, source_elbow):
    # Two rigid segments. Project the elbow pole into the plane normal to the
    # shoulder-wrist vector, preserving the side of the bend throughout a roll.
    shoulder, upper_q = rest('upperarm_' + side)
    elbow, lower_q = rest('lowerarm_' + side)
    hand, _ = rest('hand_' + side)
    a, b = sub(elbow, shoulder), sub(hand, elbow)
    line = sub(end, shoulder)
    d = norm(line)
    if not abs(norm(a) - norm(b)) < d < norm(a) + norm(b):
        raise RuntimeError('Unreachable grip on ' + side + ': ' + str(d))
    axis_dir = unit(line)
    along = (dot(a, a) + d*d - dot(b, b)) / (2*d)
    height = math.sqrt(max(0., dot(a, a) - along*along))
    hint = (-18 if side == 'r' else 15, -9, -26)
    pole = blend(hint, sub(source_elbow, shoulder), .23)
    bend = unit(sub(pole, mul(axis_dir, dot(pole, axis_dir))))
    goal_a = add(mul(axis_dir, along), mul(bend, height))
    goal_b = sub(line, goal_a)
    # Match the original elbow plane as well as the long axis to avoid wrist flips.
    old_n = unit(cross(a, b))
    new_n = unit(cross(goal_a, goal_b))
    def align(v, target, q):
        turn = swing(v, target)
        return qm(swing(rot(turn, old_n), new_n), qm(turn, q))
    upper = align(a, goal_a, upper_q)
    lower = align(b, goal_b, lower_q)
    return {'upperarm_' + side: qm(inv(rest('clavicle_' + side)[1]), upper),
            'lowerarm_' + side: qm(inv(upper), lower),
            'hand_' + side: qm(inv(lower), wrist)}


def gather(source, count):
    keys = []
    for i in range(count+1):
        rel = chest(sample(source, i/count))
        keys.append([rel(b)[0] for b in ('hand_r','hand_l','lowerarm_r','lowerarm_l')])
    # Remove drift from the root and match the first and last samples for looping.
    return [[sub(pos, mul(sub(keys[-1][j], keys[0][j]), i/count))
             for j, pos in enumerate(row)] for i, row in enumerate(keys)]


def build_keys(name, rest, grips, source):
    _, seconds, centre, yaw, elevation, bank, gain = LAYERS[name]
    count = round(seconds*30)
    motion = gather(source, count)
    mean = [tuple(sum(p)/len(motion) for p in zip(*column)) for column in zip(*motion)]
    keys = []
    for frame, row in enumerate(motion):
        t = frame / count
        delta = mul(sub(row[0], mean[0]), gain)
        sway = mul(sub(sub(row[1], mean[1]), sub(row[0], mean[0])), gain)
        origin = add(centre, tuple(between(x, -4., 4.) for x in delta))
        angles = (yaw + between(sway[0]*1.3,-7,7), elevation + between(sway[2]*1.4,-8,8), bank + sway[1]*.35)
        if name == 'Draw':
            k = t*t*(3.-2.*t)
            origin = add(blend((-25, 17, -36), centre, k), mul(delta, (1.-k)*.6))
            angles = blend((18,-55,-22), (yaw,elevation,bank), k)
        gun = qm(axis((0,0,1),-angles[0]), qm(axis((1,0,0),angles[1]), axis((0,1,0),angles[2])))
        result = {}
        for side, pole in [('r',row[2]),('l',row[3])]:
            pos, q = grips[side]
            target = add(origin, rot(gun, pos))
            if name == 'Draw' and side == 'l':
                # The support hand meets the fore-end after the stock clears the hip.
                reach = between((t - .12) / .58, 0., 1.)
                target = blend((16., 15., -29.), target, reach*reach*(3.-2.*reach))
            result.update(arm_rotations(rest, side, target, qm(gun, q), pole))
        keys.append(result)
    return keys


def write_layer(name, keys, local, skeleton, manny):
    factory = u.AnimSequenceFactory()
    factory.set_editor_property('target_skeleton', skeleton)
    factory.set_editor_property('preview_skeletal_mesh', manny)
    label = 'M_OS_Bullpup_' + name
    clip = u.AssetToolsHelpers.get_asset_tools().create_asset(label, OUT.rstrip('/'), u.AnimSequence, factory)
    if not clip:
        raise RuntimeError(label)
    ctl = clip.get_editor_property('controller')
    ctl.open_bracket('Bake two-hand rifle carry', False)
    try:
        ctl.remove_all_bone_tracks(False)
        ctl.set_frame_rate(u.FrameRate(numerator=30, denominator=1), False)
        ctl.set_number_of_frames(u.FrameNumber(value=len(keys)-1), False)
        for bone, (pos, ref) in local.items():
            ctl.add_bone_curve(bone, False)
            rotations = []
            previous = ref
            for frame in keys:
                q = unit(frame.get(bone, ref))
                if dot(q, previous) < 0:
                    q = mul(q, -1)
                rotations.append(u.Quat(*q))
                previous = q
            if not ctl.set_bone_track_keys(bone, [u.Vector(*pos)]*len(keys), rotations, [u.Vector(1,1,1)]*len(keys), False):
                raise RuntimeError(bone)
    finally:
        ctl.close_bracket(False)
    if not assets.save_loaded_asset(clip, False):
        raise RuntimeError(label)
    u.log('OS_PC baked '+name+' '+str(clip.get_play_length()))


def grip_poses(manny):
    model = load(ROOT + 'Weapons/Bullpup/mesh/SKEL_assault_rifle_bullpup')
    mount = manny.find_socket('WeaponSocket')
    support = model.find_socket('LeftHandSocket')
    if not mount or not support:
        raise RuntimeError('Create the mesh sockets with setup_input.bullpup_sockets(model) first')
    component = u.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(model)
    root = component.get_ref_pose_transform(0)

    def unpack(transform):
        p, q = transform.translation, transform.rotation
        return (p.x, p.y, p.z), (q.x, q.y, q.z, q.w)

    # Both wrists in the bullpup's local space. The socket on Manny is relative to hand_r.
    return {'r': unpack(mount.get_socket_local_transform().inverse()),
            'l': unpack(support.get_socket_local_transform() * root)}


def bake():
    skeleton = load(ROOT+'Characters/Manny/Meshes/SK_Mannequin')
    manny = load(ROOT+'Characters/Manny/Meshes/SKM_Manny')
    idle = load(ROOT+'Animations/Combat/Locomotion/Rifle/MM_Rifle_Idle_Hipfire')
    ref = sample(idle, .90)
    rest = chest(ref)
    grips = grip_poses(manny)
    prefixes = ('clavicle_', 'upperarm_', 'lowerarm_', 'hand_', 'thumb_', 'index_', 'middle_', 'ring_', 'pinky_')
    bones = [str(b) for b in ap.get_bone_names(ref) if str(b).startswith(prefixes)]
    local = {b: pose_bone(ref,b,u.AnimPoseSpaces.LOCAL) for b in bones}
    local['root'] = ((0,0,0),(0,0,0,1))
    for name, (key, *_) in LAYERS.items():
        if assets.does_asset_exist(OUT+'M_OS_Bullpup_'+name):
            continue
        folder = 'Actions/' if key == 'Equip' else 'Locomotion/Rifle/'
        clip = idle if key == 'Idle_Hipfire' else load(LYRA+folder+'MM_Rifle_'+key)
        keys = build_keys(name, rest, grips, clip)
        write_layer(name, keys, local, skeleton, manny)


if __name__ == '__main__':
    bake()
