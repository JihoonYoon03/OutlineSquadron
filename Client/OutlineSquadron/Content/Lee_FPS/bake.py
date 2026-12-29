import unreal as u, os
from pathlib import Path
stage = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
if stage.name != 'Clean' and not stage.name.startswith('.fps-'):
    raise RuntimeError('Use import_fps.py')
reg = u.AssetRegistryHelpers.get_asset_registry()
reg.search_all_assets(True)
lib = u.EditorAssetLibrary

ga = '/Game/Characters/UEFN_Mannequin/'
out = '/Game/Lee_FPS/'
def load(path):
    a = lib.load_asset(path)
    if not a: raise RuntimeError(path)
    return a
def deps(paths):
    todo = set(paths)
    seen = set()
    while todo:
        p = todo.pop()
        seen.add(p)
        for q in reg.get_dependencies(p,u.AssetRegistryDependencyOptions(include_soft_package_references=True,include_hard_package_references=True)) or []:
            if str(q).startswith('/Game/') and str(q) not in seen: todo.add(str(q))
    return sorted(seen)
combat = ['Locomotion/Rifle/MM_Rifle_Idle_'+n for n in ['ADS','Hipfire']] + ['Actions/MM_Rifle_'+n for n in ['Fire','Reload','Reload_Additive']] + ['AimOffsets/AO_MM_Rifle_Idle_'+n for n in ['ADS','Hipfire']]

manny = out+'Characters/Manny/Meshes/'
target = load(manny+'SKM_Manny')
sk = load(manny+'SK_Mannequin')
directions = ('F','FR','RR','BR','B','BL','LL','FL')
groups = {k:[k+'_Loop_'+d for d in directions] for k in ('Walk','Run','Crouch')}
groups['Stop'] = [f'{gait}_Stop_{direction}_{foot}foot'
                  for gait in ('Walk', 'Run') for direction in directions for foot in 'LR']
groups['Idle'] = ['Stand_Idle_Loop','Crouch_Idle_Loop']
groups['Crouch'] += ['Transition_Stand_to_Crouch','Transition_Crouch_to_Stand']
groups['Sprint'] = ['Sprint_Loop_F']
groups['Jump'] = ['Jump_F_Start_Stand_Lfoot','Jump_Loop_Fall','Jump_F_Land_Stand_Light_Lfoot']
groups['Dodge'] = ['Jump_F_Land_Roll_Lfoot', 'Jump_F_Land_Roll_Rfoot']
dashes = ['MM_Dash_' + direction for direction in ('Left', 'Right', 'Backward')]
loc = out+'Animations/Locomotion/'


def bake_forward_run():
    """Keep the run cycle intact. OSAnimInstance samples seconds directly."""
    assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
    src = loc + 'Run/M_Neutral_Run_Loop_F'
    clip = assets.duplicate_asset(src, loc + 'Run/M_OS_Run_Fast_F')
    if not clip:
        raise RuntimeError('Failed to create forward run')
    anim = u.AnimPoseExtensions
    opts = u.AnimPoseEvaluationOptions()
    duration = clip.get_play_length()
    rate = round((u.AnimationLibrary.get_num_keys(clip) - 1) / duration)
    poses = [anim.get_anim_pose_at_time(clip, t, opts) for t in (0.0, duration)]
    roots = [anim.get_bone_pose(p, 'root', u.AnimPoseSpaces.WORLD).translation for p in poses]
    distance = abs(roots[1].y - roots[0].y)
    frames = round(distance * rate / 600.0)
    if frames < 2:
        raise RuntimeError('Expected a run cycle with root displacement')
    keys = {str(b): ([], [], []) for b in u.AnimationLibrary.get_animation_track_names(clip)}
    for i in range(frames + 1):
        pose = anim.get_anim_pose_at_time(clip, duration * i / frames, opts)
        for bone, (pos, rot, scale) in keys.items():
            t = anim.get_bone_pose(pose, bone, u.AnimPoseSpaces.LOCAL)
            pos.append(t.translation)
            rot.append(t.rotation)
            scale.append(t.scale3d)
    controller = clip.get_editor_property('controller')
    controller.open_bracket('Match forward run to 600 cm/s', False)
    try:
        u.AnimationLibrary.remove_all_curve_data(clip)
        controller.set_number_of_frames(u.FrameNumber(value=frames), False)
        for bone, arrays in keys.items():
            if not controller.set_bone_track_keys(bone, *arrays, False):
                raise RuntimeError(bone)
    finally:
        controller.close_bracket(False)
    if not assets.save_loaded_asset(clip, False):
        raise RuntimeError(clip.get_name())


def lock_root(seq):
    u.AnimationLibrary.set_root_motion_enabled(seq, False)
    seq.set_editor_property('root_motion_root_lock', u.RootMotionRootLock.REF_POSE)
    u.AnimationLibrary.set_is_root_motion_lock_forced(seq, True)


# Manny's neck and head are solved in mesh space, then written as local tracks.
GAZE_BONES = ('neck_01', 'neck_02', 'head')


def forward_gaze(pose, reference, phase, roll, backward):
    def world(sample, bone):
        return u.AnimPoseExtensions.get_bone_pose(sample, bone, u.AnimPoseSpaces.WORLD).rotation

    def local(bone):
        return u.AnimPoseExtensions.get_bone_pose(pose, bone, u.AnimPoseSpaces.LOCAL).rotation

    def smooth(value):
        t = max(0.0, min(1.0, value))
        return t * t * (3.0 - 2.0 * t)

    # Leave the neck tucked while the shoulders carry the roll.
    weight = 1.0
    if roll:
        weight = 1.0 - smooth(phase / 0.10) + smooth((phase - 0.41) / 0.20)
    if weight == 0.0:
        return {bone: local(bone) for bone in GAZE_BONES}

    result = {}
    spine = world(pose, 'spine_05')
    if backward:
        # This dash pivots the whole body. Unwind the pelvis first so the neck
        # never has to counter a near half-turn. Keep tilt and footwork.
        delta = world(reference, 'pelvis') * world(pose, 'pelvis').inversed()
        twist = u.Quat(x=0.0, y=0.0, z=delta.z, w=delta.w).normalized()
        unwind = u.Quat.IDENTITY.slerp_quat(twist, 0.80)
        result['pelvis'] = world(pose, 'root').inversed() * unwind * world(pose, 'pelvis')
        spine = unwind * spine

    lean = spine * world(reference, 'spine_05').inversed()
    parent = spine
    for bone, share in zip(GAZE_BONES, (0.36, 0.67, 1.0)):
        target = lean.slerp_quat(u.Quat.IDENTITY, share) * world(reference, bone)
        desired = parent.inversed() * target
        result[bone] = local(bone).slerp_quat(desired, weight).normalized()
        parent = target
    return result


def prepare_dodge(clip, roll):
    """Extract the grounded roll or reduce the vertical displacement of a dash."""
    library = u.AnimationLibrary
    poses = u.AnimPoseExtensions
    options = u.AnimPoseEvaluationOptions()
    reference = poses.get_anim_pose_at_time(load(loc + 'Idle/M_Neutral_Stand_Idle_Loop'), 0.0, options)
    backward = clip.get_name() == 'MM_Dash_Backward'
    controller = clip.get_editor_property('controller')
    length = clip.get_play_length()
    frames = library.get_num_keys(clip) - 1
    fps = round(frames / length)
    if fps < 15 or (roll and length < 2.1 - 1 / fps):
        raise RuntimeError('Unexpected source timing for ' + clip.get_name())
    end = round(fps * 1.10) if roll else frames
    tracks = [str(t) for t in library.get_animation_track_names(clip)]
    keys = {t: ([], [], []) for t in tracks
            if roll or t in GAZE_BONES or t in ('root', 'pelvis', 'ik_foot_root', 'ik_hand_root')}
    for i in range(end + 1):
        time = min(length, (1.0 if roll else 0.0) + i / fps)
        pose = poses.get_anim_pose_at_time(clip, time, options)

        def height(bone):
            return poses.get_bone_pose(pose, bone, u.AnimPoseSpaces.WORLD).translation.z

        down = 0.0
        if not roll:
            # CharacterMovement supplies the hop. Keep the soles clear of the floor.
            clearance = min(height('ball_l') - 2, height('ball_r') - 2,
                            height('foot_l') - 8, height('foot_r') - 8)
            down = max(0, min(clearance, (height('pelvis') - 87) * 0.62))
        gaze = forward_gaze(pose, reference, i / end, roll, backward)
        for bone, (positions, rotations, scales) in keys.items():
            transform = poses.get_bone_pose(pose, bone, u.AnimPoseSpaces.LOCAL)
            v = transform.translation
            positions.append(u.Vector(0, 0, 0) if bone == 'root' else u.Vector(v.x, v.y, v.z - down))
            rotations.append(gaze.get(bone, transform.rotation))
            scales.append(transform.scale3d)
    controller.open_bracket('Prepare grounded roll or short evasive hop', False)
    try:
        if roll:
            library.remove_all_curve_data(clip)
            controller.set_number_of_frames(u.FrameNumber(value=end), False)
        for bone, arrays in keys.items():
            if not controller.set_bone_track_keys(bone, *arrays, False):
                raise RuntimeError(clip.get_name() + ': ' + bone)
    finally:
        controller.close_bracket(False)
    assert lib.save_loaded_asset(clip, False)


# These sources live only in the import project. The game loads three baked hops.
REAR_STAGE = '/Game/RearSources/'
REAR_HOPS = ('M_OS_Hop_B', 'M_OS_Hop_BL', 'M_OS_Hop_BR')


def rear_sources():
    for direction, push, land in (('B', 'LR', 'LR'), ('LL', 'R', 'L'), ('RL', 'L', 'R')):
        for stage_name, feet in (('Start', push), ('Land_Stand_Light', land)):
            for foot in feet:
                yield f'M_Neutral_Jump_{direction}_{stage_name}_{foot}foot'


def bake_rear_hops():
    """Align the push, flight and landing phases of GASP's backward and side jumps."""
    anim = u.AnimPoseExtensions
    options = u.AnimPoseEvaluationOptions()
    assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
    sources = {n: load(REAR_STAGE + n) for n in rear_sources()}
    idle = anim.get_anim_pose_at_time(load(loc + 'Idle/M_Neutral_Stand_Idle_Loop'), 0.0, options)
    frames = 30  # 1 s at 30 fps. Played at 1.6x with the other hops.
    template = sources['M_Neutral_Jump_B_Start_Lfoot']
    tracks = [str(n) for n in u.AnimationLibrary.get_animation_track_names(template)]
    for src in sources.values():
        if abs((u.AnimationLibrary.get_num_keys(src) - 1) / src.get_play_length() - 30) > 0.01:
            raise RuntimeError('Expected 30 fps for ' + src.get_name())

    def smooth(x):
        t = max(0.0, min(1.0, x))
        return t * t * (3.0 - 2.0 * t)

    def sample(direction, kind, foot, frame):
        seq = sources[f'M_Neutral_Jump_{direction}_{kind}_{foot}foot']
        return anim.get_anim_pose_at_time(seq, frame / 30.0, options)

    def local(pose, bone):
        t = anim.get_bone_pose(pose, bone, u.AnimPoseSpaces.LOCAL)
        return t.translation, t.rotation, t.scale3d

    def blend(a, b, alpha):
        return (a[0] + (b[0] - a[0]) * alpha, a[1].slerp_quat(b[1], alpha),
                a[2] + (b[2] - a[2]) * alpha)

    def write(clip, keys, resize=False):
        controller = clip.get_editor_property('controller')
        controller.open_bracket('Author rear hop', False)
        try:
            if resize:
                u.AnimationLibrary.remove_all_curve_data(clip)
                controller.set_number_of_frames(u.FrameNumber(value=frames), False)
            for bone, values in keys.items():
                pos, rot, scale = map(list, zip(*values))
                if not controller.set_bone_track_keys(bone, pos, rot, scale, False):
                    raise RuntimeError(clip.get_name() + ': ' + bone)
        finally:
            controller.close_bracket(False)

    strides = ((None, 'L', 'R'), ('LL', 'R', 'L'), ('RL', 'L', 'R'))
    for name, (side, push, land) in zip(REAR_HOPS, strides):
        clip = assets.duplicate_asset(template.get_path_name().split('.')[0], loc + 'Dodge/' + name)
        if not clip:
            raise RuntimeError('Cannot create ' + name)
        keys = {bone: [] for bone in tracks}
        for i in range(frames + 1):
            # Frame 6 is launch, frame 21 is contact. GASP landing contact is frame 15.
            start = min(15.0, i * 0.86)
            arrival = max(8.0, i - 6.0) + max(0, i - 24) * 1.4
            take_a = sample('B', 'Start', push, start)
            land_a = sample('B', 'Land_Stand_Light', land, arrival)
            if side:
                # Push with the opposite leg, catch with the leading leg.
                take_b = sample(side, 'Start', push, max(0, start - (2 if side == 'LL' else 1)))
                land_b = sample(side, 'Land_Stand_Light', land, arrival)
            else:
                # Balance both strides for a centred hop without a lateral pivot.
                take_b = sample('B', 'Start', 'R', start)
                land_b = sample('B', 'Land_Stand_Light', 'L', arrival)
            flight = smooth((i - 10) / 10)
            for bone in tracks:
                if bone == 'root':
                    keys[bone].append(local(idle, bone))
                    continue
                take = blend(local(take_a, bone), local(take_b, bone), 0.5)
                catch = blend(local(land_a, bone), local(land_b, bone), 0.5)
                # Reduce the original high-jump stride and ease out of the catch.
                neutral = 0.32 * (1 - smooth((i - 9) / 10)) + 0.32 * smooth((i - 24) / 6)
                keys[bone].append(blend(blend(take, catch, flight), local(idle, bone), neutral))
        # Smooth the transition between the two captures around foot contact.
        for bone, values in keys.items():
            values = values.copy()
            for i in range(1, frames):
                adjacent = blend(values[i - 1], values[i + 1], 0.5)
                keys[bone][i] = blend(values[i], adjacent, 0.45)
        write(clip, keys, True)

        # Correct floor contact after blending, since blending rotations changes
        # the sole heights. CharacterMovement supplies the actual jump arc.
        corrected = {bone: [] for bone in (*GAZE_BONES, 'pelvis', 'ik_foot_root', 'ik_hand_root')}
        for i in range(frames + 1):
            pose = anim.get_anim_pose_at_time(clip, i / 30.0, options)
            def height(bone):
                return anim.get_bone_pose(pose, bone, u.AnimPoseSpaces.WORLD).translation.z
            floor = min(height('ball_l') - 1, height('ball_r') - 1,
                        height('foot_l') - 8, height('foot_r') - 8)
            tuck = max(5.0, min(18.0, 88 - (height('pelvis') - floor)))
            lift = tuck * smooth((i - 6) / 5) * smooth((21 - i) / 8)
            gaze = forward_gaze(pose, idle, i / frames, False, False)
            for bone, samples in corrected.items():
                pos, rot, scale = keys[bone][i]
                if bone in gaze:
                    rot = gaze[bone]
                else:
                    pos = u.Vector(pos.x, pos.y, pos.z + lift - floor)
                samples.append((pos, rot, scale))
        write(clip, corrected)
        if not assets.save_loaded_asset(clip, False):
            raise RuntimeError('Cannot save ' + name)


SLIDE_CUTS = {
    'Into_Lfoot': (18, 48), 'Into_Rfoot': (18, 48), 'Loop': (0, 60),
    'Out_Idle_Stand': (4, 34), 'Out_Moving_Walk': (4, 34), 'Out_Moving_Run': (4, 34),
}
SLIDE_PREFIX = 'M_Neutral_Slide_FootOut_'


CROUCH_SOURCES = ['Crouch_Reface_Start_F_' + side + '_180' for side in 'LR'] + [
    f'Crouch_Turn_{side}_{angle}_{foot}foot' for angle in ('135', '180') for side in 'LR' for foot in 'LR']
CROUCH_EXITS = ['Slide_FootOut_Out_' + gait + '_Crouch' for gait in ('Idle', 'Moving')]

def crouch_cuts():
    for side in ('F', 'FL', 'FR', 'LL', 'RR'):
        yield (loc + 'Crouch/M_Neutral_Crouch_Loop_' + side, 'Crouch/M_OS_Crouch_Loop_' + side, 0, None)
    for transition, suffix, last in (('Stand_to_Crouch', 'Enter', 22), ('Crouch_to_Stand', 'Exit', 19)):
        yield (loc + 'Crouch/M_Neutral_Transition_' + transition, 'Crouch/M_OS_Crouch_' + suffix, 0, last)
    for name in CROUCH_SOURCES:
        # Align frames with the root yaw pivot, compensating for the lead foot.
        if 'Reface' in name:
            first, last = 0, 25
        else:
            first = 30 if name.endswith(('L_180_Rfoot', 'R_180_Lfoot')) else 35
            last = first + 20
        yield ('/Game/CrouchSources/M_Neutral_' + name, 'Crouch/M_OS_' + name, first, last)
    for name in CROUCH_EXITS:
        yield ('/Game/CrouchSources/M_Neutral_' + name, 'Slide/M_OS_' + name, 4, 34)


def bake_in_place(cuts):
    """Trim the 30 fps lead-ins and exits. CharacterMovement owns displacement."""
    assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
    options = u.AnimPoseEvaluationOptions()
    anim = u.AnimPoseExtensions
    for source_path, name, first, last in cuts:
        clip = assets.duplicate_asset(source_path, loc + name)
        if not clip:
            raise RuntimeError(name)
        frames = u.AnimationLibrary.get_num_keys(clip) - 1
        if last is None:
            last = frames
        if frames < last or abs(frames / clip.get_play_length() - 30) > 0.01:
            raise RuntimeError('Unexpected sequence timing for ' + name)
        keys = {str(b): ([], [], []) for b in u.AnimationLibrary.get_animation_track_names(clip)}
        for frame in range(first, last + 1):
            pose = anim.get_anim_pose_at_time(clip, frame / 30.0, options)
            for bone, (pos, rot, scale) in keys.items():
                t = anim.get_bone_pose(pose, bone, u.AnimPoseSpaces.LOCAL)
                pos.append(u.Vector(0, 0, 0) if bone == 'root' else t.translation)
                rot.append(u.Quat.IDENTITY if bone == 'root' else t.rotation)
                scale.append(t.scale3d)
        controller = clip.get_editor_property('controller')
        controller.open_bracket('Trim motion and lock root', False)
        try:
            u.AnimationLibrary.remove_all_curve_data(clip)
            controller.set_number_of_frames(u.FrameNumber(value=last - first), False)
            for bone, arrays in keys.items():
                if not controller.set_bone_track_keys(bone, *arrays, False):
                    raise RuntimeError(name + ': ' + bone)
        finally:
            controller.close_bracket(False)
        lock_root(clip)
        if not assets.save_loaded_asset(clip, False):
            raise RuntimeError('Could not save ' + name)


def bake_slides():
    bake_in_place(('/Game/SlideSources/' + SLIDE_PREFIX + suffix, 'Slide/' + SLIDE_PREFIX + suffix, first, last)
                  for suffix, (first, last) in SLIDE_CUTS.items())
    bake_in_place(crouch_cuts())


if os.environ['LEE_MODE']=='bake':
    source = load(ga+'Meshes/SKM_UEFN_Mannequin')
    rtg = load('/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin')
    for folder, names in [*groups.items(), ('RearSources', list(rear_sources())),
                          ('SlideSources', [SLIDE_PREFIX + n for n in SLIDE_CUTS]),
                          ('CrouchSources', CROUCH_SOURCES + CROUCH_EXITS)]:
        args = u.IKRetargetBatchOperationInputs()
        args.source_mesh = source
        args.target_mesh = target
        args.ik_retarget_asset = rtg
        args.include_referenced_assets = False
        if folder == 'CrouchSources':
            args.target_path = '/Game/CrouchSources'
            paths = [ga + 'Animations/' + n.split('_')[0] + '/M_Neutral_' + n for n in names]
        elif folder == 'SlideSources':
            args.target_path = '/Game/SlideSources'
            paths = [ga + 'Animations/Slide/' + name for name in names]
        elif folder == 'RearSources':
            args.target_path = REAR_STAGE.rstrip('/')
            paths = [ga + 'Animations/Jump/' + name for name in names]
        else:
            args.target_path = loc + folder
            # GASP stores stops with their gait and rolls with jumps.
            paths = [ga + 'Animations/' + (n.split('_', 1)[0] if folder in ('Stop', 'Dodge') else folder)
                     + '/M_Neutral_' + n for n in names]
        args.assets_to_retarget = [lib.find_asset_data(path) for path in paths]
        results = u.IKRetargetBatchOperation.run_batch_retarget(args)
        u.log('BAKED '+str([str(r.package_name) for r in results]))
        assert len(results)==len(names)
        for result in results:
            seq = result.get_asset()
            u.AnimationLibrary.remove_all_animation_notify_tracks(seq)
            if folder in ('Stop', 'Dodge', 'RearSources', 'SlideSources', 'CrouchSources'):
                lock_root(seq)
            if folder in ('Dodge', 'RearSources', 'SlideSources', 'CrouchSources'):
                seq.set_editor_property('rate_scale', 1.0)
            assert lib.save_loaded_asset(seq,False)

    assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
    for name in dashes:
        seq = assets.duplicate_asset('/Game/Characters/Heroes/Mannequin/Animations/Actions/' + name,
                                     loc + 'Dodge/' + name)
        if not seq or seq.get_editor_property('skeleton') != sk:
            raise RuntimeError(name)
        u.AnimationLibrary.remove_all_animation_notify_tracks(seq)
        lock_root(seq)
        seq.set_editor_property('rate_scale', 1.0)
        assert lib.save_loaded_asset(seq, False)

    for p in lib.list_assets(out):
        a=load(p)
        assert lib.save_loaded_asset(a,False),p
    u.log('BAKE_OK')

if os.environ['LEE_MODE'] == 'dodge':
    for name in groups['Dodge']:
        prepare_dodge(load(loc + 'Dodge/M_Neutral_' + name), True)
    for name in dashes:
        prepare_dodge(load(loc + 'Dodge/' + name), False)
    bake_rear_hops()
    bake_slides()
    bake_forward_run()
    u.log('DODGE_OK')

if os.environ['LEE_MODE']=='verify':
    paths = [p.split('.')[0] for p in lib.list_assets(out)]
    assert target.get_editor_property('skeleton')==sk
    assert target.get_editor_property('physics_asset')
    assert all(m.material_interface for m in target.get_editor_property('materials'))
    for p in paths: load(p)
    bad = [p for p in deps(paths) if p not in paths]
    u.log("BROKEN "+str(bad))
    for name in combat:
        a = load(out+'Animations/Combat/'+name)
        assert a.get_editor_property('skeleton')==sk,name
    count=0
    for folder,names in groups.items():
        for n in names:
            seq=load(loc+folder+'/M_Neutral_'+n)
            assert seq.get_editor_property('skeleton')==sk,n
            frames=u.AnimationLibrary.get_num_frames(seq)
            tracks=u.AnimationLibrary.get_animation_track_names(seq)
            assert frames>1 and len(tracks)>40,n
            u.log(f'CHECK {n} {frames} {len(tracks)} root={seq.get_editor_property("enable_root_motion")}')
            count+=1
    for name in [*dashes, *REAR_HOPS]:
        seq = load(loc + 'Dodge/' + name)
        assert seq.get_editor_property('skeleton') == sk and seq.get_play_length() > 0, name
        count += 1
    for suffix in SLIDE_CUTS:
        seq = load(loc + 'Slide/' + SLIDE_PREFIX + suffix)
        assert seq.get_editor_property('skeleton') == sk and not seq.get_editor_property('enable_root_motion'), suffix
        count += 1
    fast = load(loc + 'Run/M_OS_Run_Fast_F')
    assert fast.get_editor_property('skeleton') == sk and fast.get_play_length() > 0
    count += 1
    for _, name, _, _ in crouch_cuts():
        seq = load(loc + name)
        assert seq.get_editor_property('skeleton') == sk and not seq.get_editor_property('enable_root_motion'), name
        count += 1
    assert not bad,bad
    u.log(f'VERIFIED {len(paths)} assets, {count} movements')


