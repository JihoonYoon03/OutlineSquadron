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
loc = out+'Animations/Locomotion/'
if os.environ['LEE_MODE']=='bake':
    source = load(ga+'Meshes/SKM_UEFN_Mannequin')
    rtg = load('/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin')
    for folder, names in groups.items():
        args = u.IKRetargetBatchOperationInputs()
        args.source_mesh = source
        args.target_mesh = target
        args.ik_retarget_asset = rtg
        args.include_referenced_assets = False
        args.target_path = loc+folder
        # GASP stores stops with their gait. Lee_FPS keeps the pairs together.
        args.assets_to_retarget = [
            lib.find_asset_data(ga+'Animations/'+(n.split('_', 1)[0] if folder == 'Stop' else folder)+'/M_Neutral_'+n)
            for n in names]
        results = u.IKRetargetBatchOperation.run_batch_retarget(args)
        u.log('BAKED '+str([str(r.package_name) for r in results]))
        assert len(results)==len(names)
        for result in results:
            seq = result.get_asset()
            u.AnimationLibrary.remove_all_animation_notify_tracks(seq)
            if folder == 'Stop':
                u.AnimationLibrary.set_root_motion_enabled(seq, False)
                seq.set_editor_property('root_motion_root_lock', u.RootMotionRootLock.REF_POSE)
                u.AnimationLibrary.set_is_root_motion_lock_forced(seq, True)
            assert lib.save_loaded_asset(seq,False)

    for p in lib.list_assets(out):
        a=load(p)
        assert lib.save_loaded_asset(a,False),p
    u.log('BAKE_OK')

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
    assert not bad,bad
    u.log(f'VERIFIED {len(paths)} assets, {count} movements')


