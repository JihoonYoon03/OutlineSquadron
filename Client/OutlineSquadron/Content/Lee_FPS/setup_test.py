"""Create the editable Test player and level-specific game mode using UE editor APIs."""
from pathlib import Path
import runpy

import unreal as u

ROOT = "/Game/Lee_FPS"
PLAYER = ROOT + "/Blueprints/BP_OSPlayerCharacter"
MODE = ROOT + "/Blueprints/BP_OSMovementTestGameMode"
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
subobjects = u.get_engine_subsystem(u.SubobjectDataSubsystem)
data = u.SubobjectDataBlueprintFunctionLibrary
editor = u.BlueprintEditorLibrary


def blueprint(path, parent):
    if assets.does_asset_exist(path):
        bp = assets.load_asset(path)
        cls = assets.load_blueprint_class(path)
        if not cls or not isinstance(u.get_default_object(cls), parent):
            raise RuntimeError("Unexpected existing asset at " + path)
        return bp, False
    bp = editor.create_blueprint_asset_with_parent(path, parent.static_class())
    if not bp:
        raise RuntimeError("Cannot create " + path)
    return bp, True


def nodes(bp):
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(bp):
        item = data.get_data(handle)
        yield handle, item


def find_node(bp, name):
    for handle, item in nodes(bp):
        if (name is None and data.is_root_actor(item)) or str(data.get_variable_name(item)) == name:
            return handle
    return None


def add_component(bp, name, cls, parent=None):
    if find_node(bp, name):
        if template(bp, name).get_class() != cls:
            raise RuntimeError("Unexpected component type for " + name)
        return False
    owner = find_node(bp, parent)
    if not owner:
        raise RuntimeError(f"Missing parent {parent} for {name}")
    params = u.AddNewSubobjectParams(parent_handle=owner, new_class=cls, blueprint_context=bp)
    handle, reason = subobjects.add_new_subobject(params)
    if not data.is_handle_valid(handle):
        raise RuntimeError(f"{name} creation failed: {reason}")
    if str(data.get_variable_name(data.get_data(handle))) != name:
        if not subobjects.rename_subobject(handle, u.Text(name)):
            raise RuntimeError("Could not name " + name)
    return True


def template(bp, name):
    handle = find_node(bp, name)
    if not handle:
        raise RuntimeError("Missing component " + name)
    return data.get_object_for_blueprint(data.get_data(handle), bp)


def save(asset):
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError("Cannot save " + asset.get_name())


def configure_manny(bp):
    defaults = u.get_default_object(bp.generated_class())
    defaults.set_editor_property("replicates", False)
    defaults.set_editor_property("replicate_movement", False)
    defaults.set_editor_property("use_controller_rotation_yaw", True)
    defaults.get_editor_property("capsule_component").set_capsule_size(42.0, 96.0, False)
    movement = defaults.get_editor_property("character_movement")
    movement.set_editor_property("max_walk_speed", 180.0)
    movement.set_editor_property("jump_z_velocity", 1000.0)
    movement.set_editor_property("air_control", 0.35)
    movement.set_editor_property("gravity_scale", 1.4)
    mesh = defaults.get_editor_property("mesh")
    manny = assets.load_asset(ROOT + "/Characters/Manny/Meshes/SKM_Manny")
    anim = u.load_class(None, "/Script/OutlineSquadron.OSAnimInstance")
    if not manny or not anim:
        raise RuntimeError("Missing Manny or OSAnimInstance")
    mesh.set_skeletal_mesh_asset(manny)
    mesh.set_editor_property("relative_location", u.Vector(0, 0, -96))
    mesh.set_editor_property("relative_rotation", u.Rotator(yaw=-90.0))
    mesh.set_editor_property("anim_class", anim)


def configure_camera(bp):
    arm = template(bp, "CameraArm")
    arm.set_editor_property("target_arm_length", 320.0)
    arm.set_editor_property("target_offset", u.Vector(0, 0, 64))
    arm.set_editor_property("socket_offset", u.Vector(0, 65, 0))
    arm.set_editor_property("use_pawn_control_rotation", True)
    camera = template(bp, "Camera")
    camera.set_editor_property("relative_location", u.Vector(0, 0, 0))
    camera.set_editor_property("relative_rotation", u.Rotator(0, 0, 0))


def configure_clips(component):
    def load(group, name):
        path = f"{ROOT}/Animations/Locomotion/{group}/M_Neutral_{name}"
        clip = assets.load_asset(path)
        if not isinstance(clip, u.AnimSequence):
            raise RuntimeError("Missing animation " + path)
        return clip

    component.set_editor_property("idle", load("Idle", "Stand_Idle_Loop"))
    component.set_editor_property("takeoff", load("Jump", "Jump_F_Start_Stand_Lfoot"))
    component.set_editor_property("fall", load("Jump", "Jump_Loop_Fall"))
    component.set_editor_property("landing", load("Jump", "Jump_F_Land_Stand_Light_Lfoot"))
    for prop, group in (("walking", "Walk"), ("running", "Run")):
        clips = [load(group, group + "_Loop_" + direction)
                 for direction in ("F", "FR", "RR", "BR", "B", "BL", "LL", "FL")]
        component.set_editor_property(prop, clips)


def soldier_blueprint():
    """Keep the existing player's graph and component templates when changing its native base."""
    soldier = getattr(u, "OSSoldierCharacter", None)
    if not soldier:
        raise RuntimeError("Build OutlineSquadronEditor with AOSSoldierCharacter before running setup_test.py")
    if not assets.does_asset_exist(PLAYER):
        return blueprint(PLAYER, soldier)

    bp, _ = blueprint(PLAYER, u.Character)
    defaults = u.get_default_object(bp.generated_class())
    if isinstance(defaults, soldier):
        return bp, False
    if type(defaults).__base__ is not u.Character:
        raise RuntimeError("Refusing to replace a custom player parent at " + PLAYER)

    editor.reparent_blueprint(bp, soldier.static_class())
    if not editor.compile_blueprint(bp) or not isinstance(u.get_default_object(bp.generated_class()), soldier):
        raise RuntimeError("Failed to reparent " + PLAYER + " to AOSSoldierCharacter")
    save(bp)
    return bp, False


def player_blueprint():
    bp, created = soldier_blueprint()
    added = set()
    for name, cls, parent in (
        ("CameraArm", u.SpringArmComponent, None),
        ("Camera", u.CameraComponent, "CameraArm"),
        ("Locomotion", u.OSLocomotionComponent, None),
        ("MovementAnimation", u.OSAnimationComponent, None),
    ):
        if add_component(bp, name, cls.static_class(), parent):
            added.add(name)
    if created or added:
        if not editor.compile_blueprint(bp):
            raise RuntimeError("Failed to compile player asset")
        if created:
            configure_manny(bp)
        if "CameraArm" in added or "Camera" in added:
            configure_camera(bp)
        if "MovementAnimation" in added:
            configure_clips(template(bp, "MovementAnimation"))
        save(bp)
    content = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_content_dir()))
    script = content / "Lee_FPS" / "setup_input.py"
    controller = runpy.run_path(str(script))["configure_input"](bp)
    for handle, item in nodes(bp):
        name = data.get_variable_name(item)
        parent = data.get_parent_handle(item)
        parent_name = data.get_variable_name(data.get_data(parent)) if data.is_handle_valid(parent) else ""
        u.log(f"LEE_COMPONENT {name} parent={parent_name}")
    return bp.generated_class(), controller


def setup():
    level = u.get_editor_subsystem(u.LevelEditorSubsystem)
    if not level.load_level(ROOT + "/Test"):
        raise RuntimeError("Test map missing")
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    settings = world.get_world_settings()
    current = settings.get_editor_property("default_game_mode")
    if current and current.get_path_name() not in (
        "/Script/OutlineSquadron.OSMovementTestGameMode", MODE + ".BP_OSMovementTestGameMode_C"
    ):
        raise RuntimeError("Test already has a custom game mode")

    player, controller = player_blueprint()
    u.log("LEE_PLAYER " + player.get_path_name())

    mode_bp, new_mode = blueprint(MODE, u.GameModeBase)
    mode = mode_bp.generated_class()
    defaults = u.get_default_object(mode)
    previous = defaults.get_editor_property("default_pawn_class")
    previous_controller = defaults.get_editor_property("player_controller_class")
    if not new_mode and previous != player:
        raise RuntimeError("Existing game mode has a different pawn")
    if not new_mode and previous_controller not in (u.PlayerController.static_class(), controller):
        raise RuntimeError("Existing game mode has a different player controller")
    if new_mode or previous_controller != controller:
        defaults.set_editor_property("default_pawn_class", player)
        defaults.set_editor_property("player_controller_class", controller)
        save(mode_bp)
    if current != mode:
        settings.set_editor_property("default_game_mode", mode)
        if not level.save_current_level():
            raise RuntimeError("Failed to save Test")
    u.log("LEE_MODE " + mode.get_path_name())


if __name__ == "__main__":
    setup()
