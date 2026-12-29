"""Author the Lee_FPS controller mappings and character input actions in UE 5.9."""
import unreal as u

ROOT = "/Game/Lee_FPS"
INPUT = ROOT + "/Input"
ACTIONS = INPUT + "/Actions"
CONTEXT = INPUT + "/IMC_Player"
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
editor = u.BlueprintEditorLibrary
subobjects = u.get_engine_subsystem(u.SubobjectDataSubsystem)
data = u.SubobjectDataBlueprintFunctionLibrary


def save(asset):
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError("Could not save " + asset.get_path_name())


def component(bp, name=None):
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(bp):
        item = data.get_data(handle)
        if (name is None and data.is_root_actor(item)) or str(data.get_variable_name(item)) == name:
            return handle, data.get_object_for_blueprint(item, bp)
    return None, None


def asset_at(folder, name, cls, factory):
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        asset = assets.load_asset(path)
        if not isinstance(asset, cls):
            raise RuntimeError("Unexpected asset at " + path)
        return asset, False
    asset = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory())
    if not asset:
        raise RuntimeError("Could not create " + path)
    return asset, True


def input_assets(yaw, pitch):
    actions = {}
    for name in ("Move", "Look", "Run", "Jump"):
        action, created = asset_at(ACTIONS, "IA_" + name, u.InputAction, u.InputAction_Factory)
        kind = u.InputActionValueType.AXIS2D if name in ("Move", "Look") else u.InputActionValueType.BOOLEAN
        if created:
            action.set_editor_property("value_type", kind)
            if name == "Move":
                # Opposing keys cancel on each axis, including W+S while strafing.
                action.set_editor_property("accumulation_behavior", u.InputActionAccumulationBehavior.CUMULATIVE)
            save(action)
        elif action.get_editor_property("value_type") != kind:
            raise RuntimeError("Unexpected value type for IA_" + name)
        actions[name] = action

    context, created = asset_at(INPUT, "IMC_Player", u.InputMappingContext, u.InputMappingContext_Factory)
    if not created:
        return context

    bindings = []

    def bind(name, key_name, *modifiers):
        key = u.Key()
        key.import_text(key_name)
        if key.export_text() != key_name:
            raise RuntimeError("Invalid input key " + key_name)
        mapping = u.EnhancedActionKeyMapping()
        mapping.set_editor_property("action", actions[name])
        mapping.set_editor_property("key", key)
        mapping.set_editor_property("modifiers", list(modifiers))
        bindings.append(mapping)

    def swap_xy():
        modifier = u.InputModifierSwizzleAxis(outer=context)
        modifier.set_editor_property("order", u.InputAxisSwizzle.YXZ)
        return modifier

    bind("Move", "W", swap_xy())
    bind("Move", "S", u.InputModifierNegate(outer=context), swap_xy())
    bind("Move", "A", u.InputModifierNegate(outer=context))
    bind("Move", "D")
    mouse = u.InputModifierScalar(outer=context)
    mouse.set_editor_property("scalar", u.Vector(yaw, pitch, 1.0))
    bind("Look", "Mouse2D", mouse)
    bind("Jump", "SpaceBar")
    bind("Run", "LeftShift")
    bind("Run", "RightShift")
    defaults = u.InputMappingContextMappingData()
    defaults.set_editor_property("mappings", bindings)
    context.set_editor_property("default_key_mappings", defaults)
    save(context)
    return context


BLUEPRINTS = ROOT + "/Blueprints"
CONTROLLER = BLUEPRINTS + "/BP_OSPlayerController"


def read_graph(bp):
    return u.get_default_object(u.BlueprintDslToolset).call_method(
        "Read", (bp.get_path_name(), "", False)).get_editor_property("dsl")


def write_graph(bp, graph):
    u.get_default_object(u.BlueprintDslToolset).call_method("Write", (bp.get_path_name(), graph, ""))
    compile_asset(bp)


def compile_asset(bp):
    if not editor.compile_blueprint(bp):
        raise RuntimeError("Cannot compile Blueprint " + bp.get_path_name())


def add_function(bp, name):
    graph = editor.add_function_graph(bp, name)
    if not graph or graph.get_name() != name:
        raise RuntimeError("Cannot add function " + name)
    return graph


def add_variable(bp, name, pin_type):
    if not editor.add_member_variable(bp, name, pin_type):
        raise RuntimeError("Cannot add variable " + name)
    editor.set_blueprint_variable_category(bp, name, "Player Input")


CONTROLLER_GRAPH = """
(event `self.ReceiveBeginPlay`
  (if (`self.IsLocalPlayerController`)
    (add `self.OnPossessedPawnChanged` (`|CreateDelegate` :!event `InputPawnChanged`))
    (`self.RefreshPlayerMapping`)))

(event `InputPawnChanged` :!signature `self.OnPossessedPawnChanged`
  (params (OldPawn) (NewPawn))
  (`self.RefreshPlayerMapping`))

(event `self.ReceiveEndPlay`
  (remove `self.OnPossessedPawnChanged` (`|CreateDelegate` :!event `InputPawnChanged`))
  (`self.RemovePlayerMapping`))

(fn `RefreshPlayerMapping`
  (`self.RemovePlayerMapping`)
  (bind (character isCharacter) (cast `Character` (`self.K2_GetPawn`) :!pure true))
  (bind inputs (pcsubsystem `EnhancedInputLocalPlayerSubsystem` self))
  (bind context (`self.MappingContext`))
  (if (and isCharacter (`KismetSystemLibrary.IsValid` inputs) (`KismetSystemLibrary.IsValid` context))
    (`EnhancedInputSubsystemInterface.AddMappingContext` :`self` inputs :`MappingContext` context :`Priority` 0)
    (set `self.ActiveMappingContext` context)))

(fn `RemovePlayerMapping`
  (bind inputs (pcsubsystem `EnhancedInputLocalPlayerSubsystem` self))
  (if (and (`KismetSystemLibrary.IsValid` inputs) (`KismetSystemLibrary.IsValid` (`self.ActiveMappingContext`)))
    (`EnhancedInputSubsystemInterface.RemoveMappingContext` :`self` inputs :`MappingContext` (`self.ActiveMappingContext`)))
  (set `self.ActiveMappingContext` null))
"""


def controller_asset(context):
    if assets.does_asset_exist(CONTROLLER):
        return assets.load_asset(CONTROLLER)
    pc = editor.create_blueprint_asset_with_parent(CONTROLLER, u.PlayerController.static_class())
    if not pc:
        raise RuntimeError("Could not create " + CONTROLLER)
    context_type = editor.get_object_reference_type(u.InputMappingContext.static_class())
    add_variable(pc, "MappingContext", context_type)
    add_variable(pc, "ActiveMappingContext", context_type)
    for name in ("RemovePlayerMapping", "RefreshPlayerMapping"):
        add_function(pc, name)
    compile_asset(pc)
    write_graph(pc, CONTROLLER_GRAPH)
    defaults = u.get_default_object(pc.generated_class())
    defaults.set_editor_property("MappingContext", context)
    defaults.set_editor_property("replicates", False)
    defaults.set_editor_property("replicate_movement", False)
    save(pc)
    return pc


PLAYER_GRAPH = """
(fn `RestoreWalkingSpeed`
  (if (> (`self.PreRunWalkSpeed`) 0.0)
    (set `CharacterMovementComponent.MaxWalkSpeed` (`self.CharacterMovement`) (`self.PreRunWalkSpeed`))
    (set `self.PreRunWalkSpeed` 0.0)))

(event `self.ReceiveControllerChanged`
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`))

(event `self.ReceiveEndPlay`
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Move`
  (params (ActionValue))
  (:`Triggered`
    (bind (strafe advance) (`KismetMathLibrary.BreakVector2D` ActionValue))
    (`self.AddMovementInput` (`self.GetActorForwardVector`) advance false)
    (`self.AddMovementInput` (`self.GetActorRightVector`) strafe false)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Look`
  (params (ActionValue))
  (:`Triggered`
    (bind (yaw pitch) (`KismetMathLibrary.BreakVector2D` ActionValue))
    (`self.AddControllerYawInput` yaw)
    (`self.AddControllerPitchInput` pitch)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Jump`
  (:`Started` (`self.Jump`))
  (:`Completed` (`self.StopJumping`))
  (:`Canceled` (`self.StopJumping`)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Run`
  (:`Started`
    (if (<= (`self.PreRunWalkSpeed`) 0.0)
      (bind movement (`self.CharacterMovement`))
      (set `self.PreRunWalkSpeed` (`CharacterMovementComponent.MaxWalkSpeed` movement))
      (set `CharacterMovementComponent.MaxWalkSpeed` movement (`KismetMathLibrary.FMax` (`self.PreRunWalkSpeed`) (`self.RunSpeed`)))))
  (:`Completed` (`self.RestoreWalkingSpeed`))
  (:`Canceled` (`self.RestoreWalkingSpeed`)))
"""


def configure_character(bp, run_speed):
    # Migrate the early character-only setup without rewriting animation and camera graphs.
    if editor.find_graph(bp, "ApplyPlayerMapping"):
        original = read_graph(bp)
        begin = next(entry for entry in original.split("\n\n") if entry.startswith("(event `self.ReceiveBeginPlay`"))
        begin = begin.replace("\n  (`self.ApplyPlayerMapping`)", "")
        write_graph(bp, begin + "\n(event `self.ReceiveRestarted` :!delete)")
        for name in ("ApplyPlayerMapping", "RemovePlayerMapping"):
            editor.remove_function_graph(bp, name)
        u.get_default_object(u.BlueprintToolset).call_method("RemoveVariable", (bp, "InputOwner", None))

    new_player = not editor.find_graph(bp, "RestoreWalkingSpeed")
    if new_player:
        scalar = editor.get_basic_type_by_name("double")
        for name in ("PreRunWalkSpeed", "RunSpeed"):
            add_variable(bp, name, scalar)
        add_function(bp, "RestoreWalkingSpeed")
    compile_asset(bp)
    write_graph(bp, PLAYER_GRAPH)
    if new_player:
        u.get_default_object(bp.generated_class()).set_editor_property("RunSpeed", run_speed)
    save(bp)


def configure_input(bp):
    """Keep existing editor changes when re-running the test level setup."""
    legacy_handle, legacy = component(bp, "PlayerControls")
    if legacy and not isinstance(legacy, u.OSInputComponent):
        raise RuntimeError("Unexpected PlayerControls type")
    direct_input = (not legacy and editor.find_graph(bp, "RestoreWalkingSpeed")
                    and not editor.find_graph(bp, "ApplyPlayerMapping"))
    if direct_input and assets.does_asset_exist(CONTROLLER):
        return assets.load_blueprint_class(CONTROLLER)

    if not hasattr(u, "BlueprintDslToolset"):
        raise RuntimeError("Enable BlueprintToolsets for Blueprint authoring in the editor.")
    yaw = legacy.get_editor_property("yaw_sensitivity") if legacy else 1.0
    pitch = legacy.get_editor_property("pitch_sensitivity") if legacy else -2.0
    context = input_assets(yaw, pitch)
    controller = controller_asset(context)
    if not direct_input:
        _, movement = component(bp, "Locomotion")
        speed = movement.get_editor_property("run_speed")
        if legacy:
            owner, _ = component(bp)
            if subobjects.delete_subobject(owner, legacy_handle, bp) != 1:
                raise RuntimeError("Could not remove the old PlayerControls binding")
        configure_character(bp, speed)
    return controller.generated_class()
