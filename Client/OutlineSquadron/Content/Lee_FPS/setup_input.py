"""Create the Lee_FPS Enhanced Input assets and wire the Character Blueprint in UE 5.9."""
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


GRAPH = """
(fn `RestoreWalkingSpeed`
  (if (> (`self.PreRunWalkSpeed`) 0.0)
    (set `CharacterMovementComponent.MaxWalkSpeed` (`self.CharacterMovement`) (`self.PreRunWalkSpeed`))
    (set `self.PreRunWalkSpeed` 0.0)))

(fn `RemovePlayerMapping`
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`)
  (if (`KismetSystemLibrary.IsValid` (`self.InputOwner`))
    (bind localInput (pcsubsystem `EnhancedInputLocalPlayerSubsystem` (`self.InputOwner`)))
    (if (`KismetSystemLibrary.IsValid` localInput)
      (`EnhancedInputSubsystemInterface.RemoveMappingContext` :`self` localInput :`MappingContext` "/Game/Lee_FPS/Input/IMC_Player.IMC_Player"))
    (set `self.InputOwner` null)))

(fn `ApplyPlayerMapping`
  (if (and (`self.IsLocallyControlled`) (not (`KismetSystemLibrary.IsValid` (`self.InputOwner`))))
    (bind pc (cast `PlayerController` (`self.GetController`)))
    (bind localInput (pcsubsystem `EnhancedInputLocalPlayerSubsystem` pc))
    (if (`KismetSystemLibrary.IsValid` localInput)
      (set `self.InputOwner` pc)
      (`EnhancedInputSubsystemInterface.AddMappingContext` :`self` localInput :`MappingContext` "/Game/Lee_FPS/Input/IMC_Player.IMC_Player" :`Priority` 0))))

(event `self.ReceiveControllerChanged`
  (`self.RemovePlayerMapping`)
  (`self.ApplyPlayerMapping`))

(event `self.ReceiveRestarted`
  (`self.ApplyPlayerMapping`))

(event `self.ReceiveEndPlay`
  (`self.RemovePlayerMapping`))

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
    (bind movement (`self.CharacterMovement`))
    (set `self.PreRunWalkSpeed` (`CharacterMovementComponent.MaxWalkSpeed` movement))
    (set `CharacterMovementComponent.MaxWalkSpeed` movement (`KismetMathLibrary.FMax` (`self.PreRunWalkSpeed`) (`self.RunSpeed`))))
  (:`Completed` (`self.RestoreWalkingSpeed`))
  (:`Canceled` (`self.RestoreWalkingSpeed`)))
"""


def configure_input(bp):
    if not hasattr(u, "BlueprintDslToolset"):
        raise RuntimeError("Enable BlueprintToolsets for Blueprint authoring in the editor.")
    tool = u.get_default_object(u.BlueprintDslToolset)
    path = bp.get_path_name()
    original = tool.call_method("Read", (path, "", False)).get_editor_property("dsl")
    legacy_handle, legacy = component(bp, "PlayerControls")
    _, movement = component(bp, "Locomotion")
    if legacy and not isinstance(legacy, u.OSInputComponent):
        raise RuntimeError("Unexpected PlayerControls type")
    if "EnhancedInput|" in original:
        raise RuntimeError("Input events are already present. Keep the existing graphs.")
    yaw = legacy.get_editor_property("yaw_sensitivity") if legacy else 1.0
    pitch = legacy.get_editor_property("pitch_sensitivity") if legacy else -2.0
    run_speed = movement.get_editor_property("run_speed")
    input_assets(yaw, pitch)

    if legacy:
        owner, _ = component(bp)
        if subobjects.delete_subobject(owner, legacy_handle, bp) != 1:
            raise RuntimeError("Could not remove the old PlayerControls binding")

    scalar = editor.get_basic_type_by_name("double")
    controller = editor.get_object_reference_type(u.PlayerController.static_class())
    for name, pin in (("InputOwner", controller), ("PreRunWalkSpeed", scalar), ("RunSpeed", scalar)):
        if not editor.add_member_variable(bp, name, pin):
            raise RuntimeError("Could not add " + name)
        editor.set_blueprint_variable_category(bp, name, "Player Input")
    for name in ("RestoreWalkingSpeed", "RemovePlayerMapping", "ApplyPlayerMapping"):
        if not editor.add_function_graph(bp, name):
            raise RuntimeError("Could not create " + name)
    if not editor.compile_blueprint(bp):
        raise RuntimeError("Failed to prepare player input")

    begin = "(event `self.ReceiveBeginPlay`"
    if begin in original:
        original = original.replace(begin, begin + "\n  (`self.ApplyPlayerMapping`)", 1)
    else:
        original += "\n" + begin + " (`self.ApplyPlayerMapping`))\n"
    tool.call_method("Write", (path, original + GRAPH, ""))
    if not editor.compile_blueprint(bp):
        raise RuntimeError("Failed to create player input graph")
    u.get_default_object(bp.generated_class()).set_editor_property("RunSpeed", run_speed)
    save(bp)
