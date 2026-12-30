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
    for name in ("Move", "Look", "Run", "Jump", "Dodge", "Crouch", "FirstPerson", "ToggleRifle"):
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
    defaults = context.get_editor_property("default_key_mappings")
    bindings = list(defaults.get_editor_property("mappings"))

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

    if created:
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
    # Only replace our old Alt binding. Run and Tap share both Shift keys.
    old = len(bindings)
    bindings[:] = [m for m in bindings if not (
        m.get_editor_property("action") == actions["Dodge"]
        and m.get_editor_property("key").export_text() == "LeftAlt")]
    for key in ("LeftShift", "RightShift"):
        if not any(m.get_editor_property("action") == actions["Dodge"]
                   and m.get_editor_property("key").export_text() == key for m in bindings):
            bind("Dodge", key)
    # A single button owns both the initial slide decision and the held stance.
    bindings[:] = [m for m in bindings if not (m.get_editor_property("action")
                       and m.get_editor_property("action").get_path_name() == ACTIONS + "/IA_Slide.IA_Slide")]
    if not any(m.get_editor_property("action") == actions["Crouch"] for m in bindings):
        if any(m.get_editor_property("key").export_text() == "C" for m in bindings):
            raise RuntimeError("C is already assigned in IMC_Player")
        bind("Crouch", "C")
    # Replace only the old first-person button. Preserve other actions and modifiers.
    first_person = actions["FirstPerson"]
    if any(m.get_editor_property("key").export_text() == "RightMouseButton"
           and m.get_editor_property("action") != first_person for m in bindings):
        raise RuntimeError("Right mouse button is already assigned in IMC_Player")
    bindings[:] = [m for m in bindings if not (
        m.get_editor_property("action") == first_person
        and m.get_editor_property("key").export_text() == "LeftMouseButton")]
    if not any(m.get_editor_property("action") == first_person
               and m.get_editor_property("key").export_text() == "RightMouseButton" for m in bindings):
        bind("FirstPerson", "RightMouseButton")
    if not any(m.get_editor_property("action") == actions["ToggleRifle"] for m in bindings):
        if any(m.get_editor_property("key").export_text() == "One" for m in bindings):
            raise RuntimeError("1 is already assigned in IMC_Player")
        bind("ToggleRifle", "One")
    dodge = actions["Dodge"]
    if not dodge.get_editor_property("triggers"):
        tap = u.InputTriggerTap(outer=dodge)
        tap.set_editor_property("tap_release_time_threshold", 0.20)
        dodge.set_editor_property("triggers", [tap])
        save(dodge)
    if not created and old == len(bindings) and list(defaults.get_editor_property("mappings")) == bindings:
        return context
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

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Look`
  (params (ActionValue))
  (:`Triggered`
    (bind (yaw pitch) (`KismetMathLibrary.BreakVector2D` ActionValue))
    (`self.AddControllerYawInput` yaw)
    (`self.AddControllerPitchInput` pitch)))
"""


FORWARD_RUN_GRAPH = """
(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Run`
  (:`Started`
    (if (<= (`self.PreRunWalkSpeed`) 0.0)
      (bind movement (`self.CharacterMovement`))
      (set `self.PreRunWalkSpeed` (`CharacterMovementComponent.MaxWalkSpeed` movement))
      (`self.RefreshRunSpeed`)))
  (:`Completed` (set `self.SprintTime` 0.0) (`self.RestoreWalkingSpeed`))
  (:`Canceled` (set `self.SprintTime` 0.0) (`self.RestoreWalkingSpeed`)))

(fn `RefreshRunSpeed`
  (bind axes (`self.MoveAxes`))
  (set `self.StraightAhead` (and (> (.x axes) 0.1) (< (`KismetMathLibrary.Abs` (.y axes)) 0.01)))
  (if (> (`self.PreRunWalkSpeed`) 0.0)
    (bind movement (`self.CharacterMovement`))
    (bind speed (`KismetMathLibrary.SelectFloat` (`self.ForwardRunSpeed`) (`self.RunSpeed`) (`self.StraightAhead`)))
    (bind limit (`KismetMathLibrary.FMax` (`self.PreRunWalkSpeed`) speed))
    (if (> (`KismetMathLibrary.Abs` (- (`CharacterMovementComponent.MaxWalkSpeed` movement) limit)) 0.01)
      (set `CharacterMovementComponent.MaxWalkSpeed` movement limit))))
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


# Lock the path only during the committed part of each dodge. Keep sampling
# axes for the landing and pass normal movement through during recovery.
# The diagonal mesh turn is confined to the tucked part of a roll.
# Clip indices: 0/1 roll, 2/3 left/right, 4 back, 5/6 back-left/back-right. Distances in cm.
# Stretch time and distance by 1.25. Reducing launch Z by 1.25 and gravity
# by 1.25 squared keeps the low hop (~10 cm) while extending flight to 0.306 s.
# Roll braking is scaled by 1/1.25 so the same entry speed covers the longer roll.
DODGE_GRAPH = """
(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Move`
  (params (ActionValue))
  (:`Triggered`
    (bind (strafe advance) (`KismetMathLibrary.BreakVector2D` ActionValue))
    (set `self.MoveAxes` (`KismetMathLibrary.MakeVector` advance strafe 0.0))
    (`self.RefreshRunSpeed`)
    (bind rolling (< (`self.DodgeClipIndex`) 2))
    (bind steerRoll (>= (`self.DodgeElapsed`) 0.775))
    (bind steerHop (or (not (`self.HopLaunched`)) (`self.HopCut`)))
    (if (and (or (not (`self.Sliding`)) (`self.SlideFree`))
             (or (not (`self.Dodging`)) (and rolling steerRoll) (and (not rolling) steerHop)))
      (`self.AddMovementInput` (`self.GetActorForwardVector`) advance false)
      (`self.AddMovementInput` (`self.GetActorRightVector`) strafe false)))
  (:`Completed` (set `self.MoveAxes` (0 0 0)) (`self.RefreshRunSpeed`))
  (:`Canceled` (set `self.MoveAxes` (0 0 0)) (`self.RefreshRunSpeed`)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Dodge`
  (:`Triggered`
    (if (and (not (`self.LowActive`)) (not (`self.CrouchHeld`)) (not (`self.Sliding`)) (not (`self.Dodging`)) (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
      (`self.StopJumping`)
      (set `self.DodgeQueued` true))))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Jump`
  (:`Started`
    (if (not (or (`self.LowActive`) (`self.CrouchHeld`) (`self.Sliding`) (`self.Dodging`) (`self.DodgeQueued`))) (`self.Jump`)))
  (:`Completed` (`self.StopJumping`))
  (:`Canceled` (`self.StopJumping`)))

(event `self.ReceiveControllerChanged`
  (`self.CancelLow`)
  (`self.CancelSlide`)
  (`self.CancelDodge`)
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`))

(event `self.ReceiveEndPlay`
  (`self.CancelLow`)
  (`self.CancelSlide`)
  (`self.CancelDodge`)
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`))

(fn `ChooseDodgeDirection`
  (bind axes (`self.MoveAxes`))
  (bind angle (`KismetMathLibrary.DegAtan2` (.y axes) (.x axes)))
  (bind sector (`KismetMathLibrary.Round` (/ angle 45.0)))
  (bind yaw (`KismetMathLibrary.SelectFloat` 180.0 (* 45.0 sector) (< (`KismetMathLibrary.VSizeXY` axes) 0.1)))
  (bind absYaw (`KismetMathLibrary.Abs` yaw))
  (set `self.DodgeDirection` (`KismetMathLibrary.RotateAngleAxis` (`self.GetActorForwardVector`) yaw (0 0 1)))
  (bind mesh (`self.Mesh`))
  (set `self.SavedMeshRotation` (`SceneComponent.RelativeRotation` mesh))
  (bind leftZ (.z (`SceneComponent.GetSocketLocation` mesh "foot_l")))
  (bind rightZ (.z (`SceneComponent.GetSocketLocation` mesh "foot_r")))
  (bind useLeft (or (< yaw -1.0) (and (< absYaw 1.0) (<= leftZ rightZ))))
  (bind roll (`KismetMathLibrary.SelectInt` 0 1 useLeft))
  (bind side (`KismetMathLibrary.SelectInt` 2 3 (< yaw 0.0)))
  (bind diagonal (`KismetMathLibrary.SelectInt` 5 6 (< yaw 0.0)))
  (bind rear (`KismetMathLibrary.SelectInt` 4 diagonal (> absYaw 157.5)))
  (bind hop (`KismetMathLibrary.SelectInt` side rear (< absYaw 112.5)))
  (set `self.DodgeClipIndex` (`KismetMathLibrary.SelectInt` roll hop (< absYaw 67.5)))
  (bind turn (`KismetMathLibrary.SelectFloat` yaw 0.0 (< absYaw 67.5)))
  (set `self.DodgeFacing` (`KismetMathLibrary.MakeRotator` 0.0 0.0 turn)))

(fn `BeginDodge`
  (set `self.DodgeQueued` false)
  (bind movement (`self.CharacterMovement`))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (and (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1) (not (`self.Sliding`))
           (`NavMovementComponent.IsMovingOnGround` movement) (`KismetSystemLibrary.IsValid` post))
    (`self.ChooseDodgeDirection`)
    (bind index (`self.DodgeClipIndex`))
    (bind clip (`KismetArrayLibrary.Array_Get` (`self.DodgeClips`) index))
    (bind roll (< index 2))
    (bind rate (`KismetMathLibrary.SelectFloat` 1.257143 1.6 roll))
    (bind montage (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post clip "DefaultSlot" 0.06875 0.10625 rate 1 -1.0 0.0))
    (if (`KismetSystemLibrary.IsValid` montage)
      (set `self.Dodging` true)
      (set `self.StopArmed` false)
      (set `self.StopPendingExit` false)
      (set `self.DodgeElapsed` 0.0)
      (set `self.HopLaunched` false)
      (set `self.HopCut` false)
      (if roll
        (set `self.PreRollBraking` (`CharacterMovementComponent.BrakingDecelerationWalking` movement))
        (set `CharacterMovementComponent.BrakingDecelerationWalking` movement 320.0)
        (bind speed (+ (/ (`self.RollDistance`) 0.875) 144.0))
        (set `MovementComponent.Velocity` movement (* (`self.DodgeDirection`) speed))))))

(fn `FaceDodge`
  (bind elapsed (`self.DodgeElapsed`))
  (bind entering (`KismetMathLibrary.FClamp` (/ elapsed 0.10) 0.0 1.0))
  (bind leaving (`KismetMathLibrary.FClamp` (/ (- 0.48 elapsed) 0.14) 0.0 1.0))
  (bind base (`self.SavedMeshRotation`))
  (bind angle (+ (.yaw base) (* (.yaw (`self.DodgeFacing`)) entering leaving)))
  (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`KismetMathLibrary.MakeRotator` (.roll base) (.pitch base) angle) false true))

(fn `EndDodge`
  (if (`self.Dodging`)
    (bind movement (`self.CharacterMovement`))
    (if (< (`self.DodgeClipIndex`) 2)
      (set `CharacterMovementComponent.BrakingDecelerationWalking` movement (`self.PreRollBraking`)))
    (if (and (`self.HopLaunched`) (not (`self.HopCut`)))
      (`self.CutHopMomentum`))
    (if (< (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1)
      (bind z (.z (`MovementComponent.Velocity` movement)))
      (set `MovementComponent.Velocity` movement (`KismetMathLibrary.MakeVector` 0.0 0.0 z)))
    (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`self.SavedMeshRotation`) false true)
    (set `self.Dodging` false)
    (set `self.StopArmed` false)))

(fn `CancelDodge`
  (set `self.DodgeQueued` false)
  (set `self.MoveAxes` (0 0 0))
  (if (or (`self.Dodging`) (`self.StopPendingExit`))
    (`self.EndDodge`)
    (set `self.StopPendingExit` false)
    (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.StopSlotAnimation` post 0.08 "DefaultSlot"))))

(fn `StartHop`
  (bind movement (`self.CharacterMovement`))
  (set `self.PreHopGravity` (`CharacterMovementComponent.GravityScale` movement))
  (set `CharacterMovementComponent.GravityScale` movement (* (`self.PreHopGravity`) 0.64))
  (set `self.HopLaunched` true)
  (bind distance (`KismetMathLibrary.SelectFloat` (`self.BackHopDistance`) (`self.SideHopDistance`) (>= (`self.DodgeClipIndex`) 4)))
  (bind horizontal (* (`self.DodgeDirection`) (/ distance 0.30625)))
  (`self.LaunchCharacter` (+ horizontal (`KismetMathLibrary.MakeVector` 0.0 0.0 134.4)) true true))

(fn `CutHopMomentum`
  (bind movement (`self.CharacterMovement`))
  (bind axes (`KismetMathLibrary.Vector_ClampSizeMax` (`self.MoveAxes`) 1.0))
  (bind direction (+ (* (`self.GetActorForwardVector`) (.x axes)) (* (`self.GetActorRightVector`) (.y axes))))
  (bind resume (* direction (`CharacterMovementComponent.MaxWalkSpeed` movement)))
  (bind z (.z (`MovementComponent.Velocity` movement)))
  (set `MovementComponent.Velocity` movement (+ resume (`KismetMathLibrary.MakeVector` 0.0 0.0 z)))
  (set `CharacterMovementComponent.GravityScale` movement (`self.PreHopGravity`))
  (set `self.HopCut` true))

(event `self.OnLanded`
  (if (and (`self.Dodging`) (`self.HopLaunched`) (not (`self.HopCut`)))
    (`self.CutHopMomentum`)))

(fn `AdvanceDodge`
  (if (< (`self.DodgeClipIndex`) 2)
    (`self.FaceDodge`)
    (if (not (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
      (`self.CancelDodge`)
      (elif (>= (`self.DodgeElapsed`) 0.875) (`self.EndDodge`)))
    (else (`self.AdvanceHop`))))

(fn `AdvanceHop`
  (bind elapsed (`self.DodgeElapsed`))
  (bind grounded (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
  (if (not (`self.HopLaunched`))
    (if (not grounded)
      (`self.CancelDodge`)
      (elif (>= elapsed 0.125) (`self.StartHop`)))
    (else (`self.RecoverHop`))))

(fn `RecoverHop`
  (bind elapsed (`self.DodgeElapsed`))
  (bind grounded (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
  (if (and (not (`self.HopCut`)) (or grounded (>= elapsed 0.45)))
    (`self.CutHopMomentum`))
  (bind moving (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (and moving (`self.StopPendingExit`))
    (set `self.StopPendingExit` false)
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.StopSlotAnimation` post 0.08 "DefaultSlot")))
  (if (and grounded (not moving) (>= elapsed 0.4875) (not (`self.StopPendingExit`)))
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post (`self.HopRecoveryIdle`) "DefaultSlot" 0.1375 0.125 1.0 1 -1.0 0.0)
      (set `self.StopPendingExit` true)))
  (if (>= elapsed 0.625) (`self.EndDodge`)))
"""


DODGE_CLIPS = ("M_Neutral_Jump_F_Land_Roll_Lfoot", "M_Neutral_Jump_F_Land_Roll_Rfoot",
               "MM_Dash_Left", "MM_Dash_Right", "M_OS_Hop_B", "M_OS_Hop_BL", "M_OS_Hop_BR")
DODGE_PATH = ROOT + "/Animations/Locomotion/Dodge/"


def configure_dodge(bp):
    if editor.find_graph(bp, "BeginDodge"):
        return
    original = read_graph(bp)
    clips = [assets.load_asset(DODGE_PATH + name) for name in DODGE_CLIPS]
    idle = assets.load_asset(ROOT + "/Animations/Locomotion/Idle/M_Neutral_Stand_Idle_Loop")
    if not idle or not all(clips):
        raise RuntimeError("Missing dodge or idle sequence")
    # Reuse movement updates for timing and guard the existing stop selector.
    stop = next((s for s in original.split("\n\n") if s.startswith("(event `HandleGroundStop`")), None)
    if stop is None:
        stop = """(event `HandleGroundStop` :!signature `self.OnCharacterMovementUpdated`
  (params (DeltaSeconds) (OldLocation) (OldVelocity))
  (if (and (`self.StopPendingExit`) (or (not (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
      (> (`KismetMathLibrary.VSizeXY` (`CharacterMovementComponent.GetCurrentAcceleration` (`self.CharacterMovement`))) 1.0)))
    (set `self.StopPendingExit` false)
    (`AnimInstance.StopSlotAnimation` (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)) 0.1 "DefaultSlot")))"""
        setup = """(event `self.ReceiveBeginPlay`
  (`SkeletalMeshComponent.SetOverridePostProcessAnimBP` (`self.Mesh`) "/Game/Lee_FPS/Blueprints/ABP_OSStopPostProcess.ABP_OSStopPostProcess_C" true)
  (add `self.OnCharacterMovementUpdated` (`|CreateDelegate` :!event `HandleGroundStop`)))"""
        for flag in ("StopArmed", "StopPendingExit"):
            add_variable(bp, flag, editor.get_basic_type_by_name("bool"))
    else:
        setup = ""
    head, params, body = stop.strip().split("\n", 2)
    if "DeltaSeconds" not in params or not body.endswith(")"):
        raise RuntimeError("Unexpected movement update signature")
    gate = """  (if (`self.Dodging`)
    (set `self.DodgeElapsed` (+ (`self.DodgeElapsed`) DeltaSeconds))
    (`self.AdvanceDodge`)
    (elif (`self.DodgeQueued`) (`self.BeginDodge`)
    (else
"""
    stop = head + "\n" + params + "\n" + gate + body[:-1] + "))))"
    seq = editor.get_object_reference_type(u.AnimSequence.static_class())
    entries = [
        (editor.get_basic_type_by_name("bool"), "Dodging DodgeQueued HopLaunched HopCut"),
        (editor.get_basic_type_by_name("int"), "DodgeClipIndex"),
        (editor.get_basic_type_by_name("double"), "DodgeElapsed PreRollBraking PreHopGravity RollDistance SideHopDistance BackHopDistance"),
        (editor.get_struct_type(u.Vector.static_struct()), "MoveAxes DodgeDirection"),
        (editor.get_struct_type(u.Rotator.static_struct()), "SavedMeshRotation DodgeFacing"),
        (seq, "HopRecoveryIdle"),
        (editor.get_array_type(seq), "DodgeClips"),
    ]
    for pin, names in entries:
        for name in names.split():
            add_variable(bp, name, pin)
            editor.set_blueprint_variable_category(bp, name, "Dodge" if name.endswith("Distance") or name in ("DodgeClips", "HopRecoveryIdle") else "Dodge|State")
    for name in ("ChooseDodgeDirection", "BeginDodge", "FaceDodge", "EndDodge", "CancelDodge",
                 "StartHop", "CutHopMomentum", "AdvanceDodge", "AdvanceHop", "RecoverHop"):
        add_function(bp, name)
    compile_asset(bp)
    write_graph(bp, DODGE_GRAPH + "\n" + setup + "\n" + stop)
    defaults = u.get_default_object(bp.generated_class())
    for name, value in (("RollDistance", 437.5), ("SideHopDistance", 312.5), ("BackHopDistance", 275.0),
                        ("DodgeClips", clips), ("HopRecoveryIdle", idle)):
        defaults.set_editor_property(name, value)
    save(bp)


# The movement update clocks both the uninterrupted sprint and the slide.
# Slots 0/1 include the entry and glide, 2 holds a low ceiling, 3/4/5 exit.
SLIDE_GRAPH = """
(fn `BeginSlide`
  (set `self.SlideRequested` false)
  (bind movement (`self.CharacterMovement`))
  (bind mesh (`self.Mesh`))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` mesh))
  (if (and (`KismetSystemLibrary.IsValid` post) (`self.CanCrouch`))
    (bind leftZ (.z (`SceneComponent.GetSocketLocation` mesh "foot_l")))
    (bind rightZ (.z (`SceneComponent.GetSocketLocation` mesh "foot_r")))
    (bind foot (`KismetMathLibrary.SelectInt` 0 1 (<= leftZ rightZ)))
    (bind clip (`KismetArrayLibrary.Array_Get` (`self.SlideClips`) foot))
    (bind montage (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post clip "DefaultSlot" 0.09 0.10 1.0 1 -1.0 0.0))
    (if (`KismetSystemLibrary.IsValid` montage)
      (set `self.Sliding` true)
      (set `self.SlideTime` 0.0)
      (set `self.SprintTime` 0.0)
      (set `self.SlideRising` false)
      (set `self.SlideFree` false)
      (set `self.StopArmed` false)
      (set `self.StopPendingExit` false)
      (set `self.SavedMeshRotation` (`SceneComponent.RelativeRotation` mesh))
      (set `self.SlideCameraBase` (`SpringArmComponent.TargetOffset` (`self.CameraArm`)))
      (set `self.StandingHeight` (`CapsuleComponent.GetUnscaledCapsuleHalfHeight` (`self.CapsuleComponent`)))
      (set `self.PreSlideBraking` (`CharacterMovementComponent.BrakingDecelerationWalking` movement))
      (set `CharacterMovementComponent.BrakingDecelerationWalking` movement (`self.SlideBraking`))
      (bind forward (`self.GetActorForwardVector`))
      (bind flat (`KismetMathLibrary.MakeVector` (.x forward) (.y forward) 0.0))
      (set `self.SlideFacing` (`KismetMathLibrary.MakeRotFromX` flat))
      (set `MovementComponent.Velocity` movement (* (`KismetMathLibrary.Normal` flat 0.0001) (`self.SlideSpeed`))))))

(fn `FaceSlide`
  (bind t (`self.SlideTime`))
  (bind enter (`KismetMathLibrary.FClamp` (/ t 0.18) 0.0 1.0))
  (bind leave (`KismetMathLibrary.SelectFloat` (`KismetMathLibrary.FClamp` (/ (- 1.15 t) 0.36) 0.0 1.0) 1.0 (`self.SlideRising`)))
  (bind delta (`KismetMathLibrary.NormalizedDeltaRotator` (`self.SlideFacing`) (`self.K2_GetActorRotation`)))
  (bind base (`self.SavedMeshRotation`))
  (bind yaw (+ (.yaw base) (* (.yaw delta) enter leave)))
  (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`KismetMathLibrary.MakeRotator` (.roll base) (.pitch base) yaw) false true)
  (bind height (`CapsuleComponent.GetUnscaledCapsuleHalfHeight` (`self.CapsuleComponent`)))
  (bind lower (* 42.0 (`KismetMathLibrary.FClamp` (/ t 0.34) 0.0 1.0) leave))
  (bind dz (- (- (`self.StandingHeight`) height) lower))
  (set `SpringArmComponent.TargetOffset` (`self.CameraArm`) (+ (`self.SlideCameraBase`) (`KismetMathLibrary.MakeVector` 0.0 0.0 dz))))

(fn `ReleaseSlideControl`
  (set `CharacterMovementComponent.BrakingDecelerationWalking` (`self.CharacterMovement`) (`self.PreSlideBraking`))
  (set `self.SlideFree` true))

(fn `RiseFromSlide`
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (or (`self.CrouchHeld`) (and (`self.bIsCrouched`) (>= (`self.SlideTime`) 0.78)))
    (`self.EnterLow`)
    (else
      (`self.UnCrouch`)
      (if (not (`self.bIsCrouched`))
        (set `self.SlideRising` true)
        (set `self.SlideTime` 0.70)
        (bind gait (`KismetMathLibrary.SelectInt` 5 4 (> (`self.PreRunWalkSpeed`) 0.0)))
        (bind idx (`KismetMathLibrary.SelectInt` gait 3 (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1)))
        (bind clip (`KismetArrayLibrary.Array_Get` (`self.SlideClips`) idx))
        (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post clip "DefaultSlot" 0.085 0.12 2.0 1 -1.0 0.0)))))

(fn `AdvanceSlide`
  (bind movement (`self.CharacterMovement`))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (or (not (`NavMovementComponent.IsMovingOnGround` movement)) (not (`KismetSystemLibrary.IsValid` post)))
    (`self.CancelSlide`)
    (else
      (`self.FaceSlide`)
      (bind t (`self.SlideTime`))
      (if (`self.SlideRising`)
        (if (>= t 1.20) (`self.EndSlide`)
          (elif (and (>= t 0.81) (not (`self.SlideFree`))) (`self.ReleaseSlideControl`)))
        (elif (or (>= t 0.70) (< (`KismetMathLibrary.VSizeXY` (`MovementComponent.Velocity` movement)) 65.0))
          (set `self.SlideTime` (`KismetMathLibrary.FMax` t 0.70))
          (`self.RiseFromSlide`)
          (elif (and (>= t 0.18) (not (`self.bIsCrouched`))) (`self.Crouch`)))))))

(fn `EndSlide`
  (`self.UnCrouch`)
  (`self.ReleaseSlideControl`)
  (set `SpringArmComponent.TargetOffset` (`self.CameraArm`) (`self.SlideCameraBase`))
  (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`self.SavedMeshRotation`) false true)
  (set `self.Sliding` false)
  (set `self.StopArmed` false))

(fn `CancelSlide`
  (set `self.SprintTime` 0.0)
  (set `self.SlideRequested` false)
  (if (`self.Sliding`)
    (`self.EndSlide`)
    (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.StopSlotAnimation` post 0.1 "DefaultSlot"))))
"""


SLIDE_NAMES = ("Into_Lfoot", "Into_Rfoot", "Loop", "Out_Idle_Stand", "Out_Moving_Walk", "Out_Moving_Run")


def declare_slide(bp):
    seq = editor.get_object_reference_type(u.AnimSequence.static_class())
    for pin, names in (
        (editor.get_basic_type_by_name("bool"), "SlideRequested Sliding SlideRising SlideFree"),
        (editor.get_basic_type_by_name("double"), "SprintTime SlideTime PreSlideBraking StandingHeight SlideRunSeconds SlideSpeed SlideBraking"),
        (editor.get_struct_type(u.Vector.static_struct()), "SlideCameraBase"),
        (editor.get_struct_type(u.Rotator.static_struct()), "SlideFacing"),
        (editor.get_array_type(seq), "SlideClips"),
    ):
        for name in names.split():
            add_variable(bp, name, pin)
            category = "Slide" if name in ("SlideClips", "SlideRunSeconds", "SlideSpeed", "SlideBraking") else "Slide|State"
            editor.set_blueprint_variable_category(bp, name, category)
    for name in ("BeginSlide", "FaceSlide", "ReleaseSlideControl", "RiseFromSlide", "AdvanceSlide",
                 "EndSlide", "CancelSlide"):
        add_function(bp, name)
    compile_asset(bp)


# Use the net input for the speed limit. Slide qualification also checks the
# velocity cone, so running into a wall or coasting sideways earns no time.
FORWARD_ALIGNMENT = """(and (`self.StraightAhead`)
  (> (`KismetMathLibrary.Dot_VectorVector` (`self.GetVelocity`) (`self.GetActorForwardVector`))
     (* 0.92388 (`KismetMathLibrary.VSizeXY` (`self.GetVelocity`)))))"""


def declare_forward_run(bp):
    add_variable(bp, "ForwardRunSpeed", editor.get_basic_type_by_name("double"))
    add_variable(bp, "StraightAhead", editor.get_basic_type_by_name("bool"))
    add_function(bp, "RefreshRunSpeed")
    compile_asset(bp)


def configure_forward_run(bp, upgrade):
    graph = FORWARD_RUN_GRAPH
    if upgrade:
        # Keep user changes to the rest of the existing movement delegate.
        stop = next(s for s in read_graph(bp).split("\n\n") if s.startswith("(event `HandleGroundStop`"))
        marker = "(and (> (`self.PreRunWalkSpeed`) 0.0) (not (`self.Sliding`))"
        if stop.count(marker) != 1:
            raise RuntimeError("Unexpected slide qualification graph")
        stop = stop.replace(marker, marker + " " + FORWARD_ALIGNMENT)
        move = DODGE_GRAPH.strip().split("\n\n")[0]
        slide = next(s for s in SLIDE_GRAPH.strip().split("\n\n") if s.startswith("(fn `BeginSlide`"))
        graph += "\n\n" + "\n\n".join((move, slide, stop))
    write_graph(bp, graph)
    actor = u.get_default_object(bp.generated_class())
    actor.set_editor_property("ForwardRunSpeed", 600.0)
    _, animation = component(bp, "MovementAnimation")
    running = list(animation.get_editor_property("running"))
    clip = assets.load_asset(ROOT + "/Animations/Locomotion/Run/M_OS_Run_Fast_F")
    if not clip or len(running) != 8:
        raise RuntimeError("Missing forward run clip or directional run slots")
    running[0] = clip
    animation.set_editor_property("running", running)
    save(bp)


def configure_slide(bp):
    clips = [assets.load_asset(ROOT + "/Animations/Locomotion/Slide/M_Neutral_Slide_FootOut_" + n)
             for n in SLIDE_NAMES]
    if not all(clips):
        raise RuntimeError("Missing slide clips")
    stop = next(s for s in read_graph(bp).split("\n\n") if s.startswith("(event `HandleGroundStop`"))
    header, params, body = stop.strip().split("\n", 2)
    if "DeltaSeconds" not in params or not body.endswith(")") or "AdvanceSlide" in body:
        raise RuntimeError("Unexpected movement update graph")
    # A C press is consumed on this update, never buffered until a future sprint.
    gate = """  (bind motion (`self.CharacterMovement`))
  (bind running (and """ + FORWARD_ALIGNMENT + """ (> (`self.PreRunWalkSpeed`) 0.0) (not (`self.Sliding`))
    (not (`self.Dodging`)) (not (`self.DodgeQueued`)) (not (`self.bIsCrouched`))
    (`NavMovementComponent.IsMovingOnGround` motion)
    (> (`KismetMathLibrary.VSizeXY` (`CharacterMovementComponent.GetCurrentAcceleration` motion)) 1.0)
    (> (`KismetMathLibrary.VSizeXY` (`MovementComponent.Velocity` motion)) 210.0)))
  (set `self.SprintTime` (`KismetMathLibrary.SelectFloat` (+ (`self.SprintTime`) DeltaSeconds) 0.0 running))
  (if (`self.Sliding`)
    (set `self.SlideTime` (+ (`self.SlideTime`) DeltaSeconds))
    (`self.AdvanceSlide`)
    (elif (and (`self.SlideRequested`) running (>= (`self.SprintTime`) (`self.SlideRunSeconds`)))
      (`self.BeginSlide`)
      (else
        (set `self.SlideRequested` false)
"""
    stop = header + "\n" + params + "\n" + gate + body[:-1] + "))))"
    # Upgrade just the input and dodge entries that need the new guards.
    updated = [s for s in DODGE_GRAPH.strip().split("\n\n")
               if s.startswith(("(event `EnhancedInput|", "(event `self.Receive", "(fn `BeginDodge`"))]
    write_graph(bp, "\n\n".join(updated + [SLIDE_GRAPH, stop]))
    actor = u.get_default_object(bp.generated_class())
    for name, value in (("SlideClips", clips), ("SlideRunSeconds", 0.8),
                        ("SlideSpeed", 720.0), ("SlideBraking", 540.0)):
        actor.set_editor_property(name, value)
    movement = actor.get_editor_property("character_movement")
    nav = movement.get_editor_property("nav_agent_props")
    nav.set_editor_property("can_crouch", True)
    movement.set_editor_property("nav_agent_props", nav)
    movement.set_editor_property("crouched_half_height", 48.0)
    save(bp)


LOW_GRAPH = """
(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Crouch`
  (:`Started`
    (set `self.CrouchHeld` true)
    (if (and (not (`self.LowActive`)) (not (`self.Sliding`)) (not (`self.Dodging`)) (not (`self.DodgeQueued`)))
      (set `self.SlideRequested` true)))
  (:`Completed` (set `self.CrouchHeld` false))
  (:`Canceled` (set `self.CrouchHeld` false) (set `self.SlideRequested` false)))

(fn `PlayLowPose`
  (bind idx (`self.LowWanted`))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (and (not (== idx (`self.LowPlaying`))) (`KismetSystemLibrary.IsValid` post))
    (bind clip (`KismetArrayLibrary.Array_Get` (`self.CrouchClips`) idx))
    (bind loop (< idx 6))
    (bind gait (`KismetMathLibrary.SelectFloat` 1.0 (/ (`self.CrouchSpeed`) (`KismetMathLibrary.SelectFloat` 232.0 207.0 (< idx 4))) (== idx 0)))
    (bind action (`KismetMathLibrary.SelectFloat` 2.0 (`KismetMathLibrary.SelectFloat` 1.6 1.4 (< idx 8)) (>= idx 18)))
    (bind rate (`KismetMathLibrary.SelectFloat` gait action loop))
    (bind loops (`KismetMathLibrary.SelectInt` 1000 1 loop))
    (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post clip "DefaultSlot" 0.12 0.12 rate loops -1.0 0.0)
    (set `self.LowPlaying` idx)
    (set `self.LowAge` 0.0)))

(fn `EnterLow`
  (bind mesh (`self.Mesh`))
  (bind movement (`self.CharacterMovement`))
  (set `self.SprintTime` 0.0)
  (set `self.StopArmed` false)
  (set `self.StopPendingExit` false)
  (set `self.LowActive` true)
  (set `self.LowPlaying` -1)
  (set `self.LowYaw` 0.0)
  (set `self.LowTarget` 0.0)
  (set `self.LowTurn` 1.0)
  (set `self.LowDuration` 0.4)
  (set `self.LowWasMoving` false)
  (set `self.SavedLowSpeed` (`CharacterMovementComponent.MaxWalkSpeedCrouched` movement))
  (set `CharacterMovementComponent.MaxWalkSpeedCrouched` movement (`self.CrouchSpeed`))
  (if (`self.Sliding`)
    (`self.ReleaseSlideControl`)
    (set `self.Sliding` false)
    (set `self.SlideRising` false)
    (set `self.LowDrop` 42.0)
    (`SceneComponent.K2_SetRelativeRotation` mesh (`self.SavedMeshRotation`) false true)
    (set `self.LowWanted` (`KismetMathLibrary.SelectInt` 19 18 (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1)))
    (else
      (set `self.SavedMeshRotation` (`SceneComponent.RelativeRotation` mesh))
      (set `self.SlideCameraBase` (`SpringArmComponent.TargetOffset` (`self.CameraArm`)))
      (set `self.StandingHeight` (`CapsuleComponent.GetUnscaledCapsuleHalfHeight` (`self.CapsuleComponent`)))
      (set `self.LowDrop` 0.0)
      (set `self.LowWanted` 6)))
  (`self.Crouch`)
  (`self.PlayLowPose`))

(fn `SelectLowWalk`
  (bind axes (`self.MoveAxes`))
  (bind moving (> (`KismetMathLibrary.VSizeXY` axes) 0.1))
  (bind side (> (`KismetMathLibrary.Abs` (.y axes)) 0.1))
  (bind left (< (.y axes) 0.0))
  (bind rear (< (.x axes) -0.1))
  (bind diagonal (`KismetMathLibrary.SelectFloat` -135.0 135.0 left))
  (bind heading (`KismetMathLibrary.SelectFloat` (`KismetMathLibrary.SelectFloat` diagonal 180.0 side) 0.0 rear))
  (bind change (`KismetMathLibrary.Abs` (`KismetMathLibrary.NormalizeAxis` (- heading (`self.LowTarget`)))))
  (if (and moving (> change 1.0))
    (set `self.LowTarget` heading)
    (`self.StartLowTurn`))
  (if (>= (`self.LowTurn`) 1.0)
    (bind strafe (`KismetMathLibrary.SelectInt` 4 5 left))
    (bind forwardSide (`KismetMathLibrary.SelectInt` 2 3 left))
    (bind lateral (`KismetMathLibrary.SelectInt` forwardSide strafe (> (.x axes) 0.1)))
    (bind walk (`KismetMathLibrary.SelectInt` lateral 1 (and side (not rear))))
    (set `self.LowWanted` (`KismetMathLibrary.SelectInt` walk 0 moving))
    (`self.PlayLowPose`))
  (set `self.LowWasMoving` moving))

(fn `StartLowTurn`
  (bind mesh (`self.Mesh`))
  (bind leftFoot (<= (.z (`SceneComponent.GetSocketLocation` mesh "foot_l")) (.z (`SceneComponent.GetSocketLocation` mesh "foot_r"))))
  (bind delta (`KismetMathLibrary.NormalizeAxis` (- (`self.LowTarget`) (`self.LowYaw`))))
  (bind magnitude (`KismetMathLibrary.Abs` delta))
  (bind left (`KismetMathLibrary.SelectFloat` -180.0 180.0 leftFoot))
  (set `self.LowArc` (`KismetMathLibrary.SelectFloat` left delta (> magnitude 179.9)))
  (set `self.LowStart` (`self.LowYaw`))
  (set `self.LowTurn` 0.0)
  (bind reface (and (not (`self.LowWasMoving`)) (> magnitude 157.5)))
  (bind longTurn (`KismetMathLibrary.SelectFloat` 0.47 0.39 reface))
  (set `self.LowDuration` (`KismetMathLibrary.SelectFloat` longTurn 0.20 (> magnitude 110.0)))
  (bind turnLeft (< (`self.LowArc`) 0.0))
  (bind foot (`KismetMathLibrary.SelectInt` 0 1 leftFoot))
  (bind pair (`KismetMathLibrary.SelectInt` 0 2 turnLeft))
  (bind base (`KismetMathLibrary.SelectInt` 14 10 (> magnitude 157.5)))
  (bind moving (+ base pair foot))
  (bind start (`KismetMathLibrary.SelectInt` 8 9 turnLeft))
  (bind turn (`KismetMathLibrary.SelectInt` start moving reface))
  (set `self.LowWanted` (`KismetMathLibrary.SelectInt` turn 1 (> magnitude 110.0)))
  (set `self.LowPlaying` -1)
  (`self.PlayLowPose`))

(fn `FaceLow`
  (bind dt (`self.LowDelta`))
  (bind exiting (== (`self.LowPlaying`) 7))
  (if exiting
    (set `self.LowYaw` (`KismetMathLibrary.FInterpTo` (`self.LowYaw`) 0.0 dt 12.0))
    (else
      (set `self.LowTurn` (`KismetMathLibrary.FMin` 1.0 (+ (`self.LowTurn`) (/ dt (`self.LowDuration`)))))
      (bind progress (`self.LowTurn`))
      (bind ease (* progress progress (- 3.0 (* 2.0 progress))))
      (bind blend (`KismetMathLibrary.SelectFloat` progress ease (or (== (`self.LowPlaying`) 8) (== (`self.LowPlaying`) 9))))
      (bind rotated (+ (`self.LowStart`) (* blend (`self.LowArc`))))
      (set `self.LowYaw` (`KismetMathLibrary.SelectFloat` (`self.LowTarget`) rotated (>= progress 1.0)))))
  (bind base (`self.SavedMeshRotation`))
  (bind angle (+ (.yaw base) (`self.LowYaw`)))
  (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`KismetMathLibrary.MakeRotator` (.roll base) (.pitch base) angle) false true)
  (bind lowSpeed (`KismetMathLibrary.SelectFloat` 80.0 (`self.CrouchSpeed`) (< (`self.LowTurn`) 0.72)))
  (set `CharacterMovementComponent.MaxWalkSpeedCrouched` (`self.CharacterMovement`) lowSpeed)
  (bind target (`KismetMathLibrary.SelectFloat` 0.0 40.0 exiting))
  (set `self.LowDrop` (`KismetMathLibrary.FInterpTo` (`self.LowDrop`) target dt 12.0))
  (bind height (`CapsuleComponent.GetUnscaledCapsuleHalfHeight` (`self.CapsuleComponent`)))
  (bind dz (- (- (`self.StandingHeight`) height) (`self.LowDrop`)))
  (set `SpringArmComponent.TargetOffset` (`self.CameraArm`) (+ (`self.SlideCameraBase`) (`KismetMathLibrary.MakeVector` 0.0 0.0 dz))))

(fn `UpdateLow`
  (bind grounded (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`)))
  (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
  (if (or (not grounded) (not (`KismetSystemLibrary.IsValid` post)))
    (`self.EndLow`)
    (elif (not (`self.LowActive`))
      (`self.EnterLow`)
      (else
        (set `self.LowAge` (+ (`self.LowAge`) (`self.LowDelta`)))
        (if (`self.CrouchHeld`)
          (`self.Crouch`)
          (else (`self.UnCrouch`)))
        (if (or (`self.CrouchHeld`) (`self.bIsCrouched`))
          (`self.StayLow`)
          (else (`self.LeaveLow`)))))))

(fn `StayLow`
  (bind idx (`self.LowPlaying`))
  (if (== idx 7)
    (set `self.LowWanted` 6)
    (`self.PlayLowPose`))
  (bind moving (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1))
  (bind wait (`KismetMathLibrary.SelectFloat` 0.16 0.34 moving))
  (bind entering (and (== idx 6) (< (`self.LowAge`) wait)))
  (bind landing (and (>= idx 18) (< (`self.LowAge`) 0.38)))
  (if (not (or entering landing))
    (`self.SelectLowWalk`))
  (`self.FaceLow`))

(fn `LeaveLow`
  (if (not (== (`self.LowPlaying`) 7))
    (set `self.LowWanted` 7)
    (`self.PlayLowPose`))
  (`self.FaceLow`)
  (bind moving (> (`KismetMathLibrary.VSizeXY` (`self.MoveAxes`)) 0.1))
  (if (>= (`self.LowAge`) (`KismetMathLibrary.SelectFloat` 0.16 0.30 moving))
    (`self.EndLow`)))

(fn `EndLow`
  (if (`self.LowActive`)
    (`self.UnCrouch`)
    (set `self.LowActive` false)
    (set `self.StopArmed` false)
    (set `CharacterMovementComponent.MaxWalkSpeedCrouched` (`self.CharacterMovement`) (`self.SavedLowSpeed`))
    (set `SpringArmComponent.TargetOffset` (`self.CameraArm`) (`self.SlideCameraBase`))
    (`SceneComponent.K2_SetRelativeRotation` (`self.Mesh`) (`self.SavedMeshRotation`) false true)
    (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.StopSlotAnimation` post 0.12 "DefaultSlot"))))

(fn `CancelLow`
  (set `self.CrouchHeld` false)
  (`self.EndLow`))
"""


# Keep indices aligned with PlayLowPose and StartLowTurn. 0..5 are loops,
# 6/7 enter/exit, 8..17 turns, 18/19 low slide exits.
LOW_PATHS = (["Idle/M_Neutral_Crouch_Idle_Loop"]
             + ["Crouch/M_OS_Crouch_Loop_" + d for d in ("F", "FL", "FR", "LL", "RR")]
             + ["Crouch/M_OS_Crouch_Enter", "Crouch/M_OS_Crouch_Exit"]
             + [f"Crouch/M_OS_Crouch_Reface_Start_F_{s}_180" for s in "LR"]
             + [f"Crouch/M_OS_Crouch_Turn_{s}_{angle}_{foot}foot"
                for angle in (135, 180) for s in "LR" for foot in "LR"]
             + [f"Slide/M_OS_Slide_FootOut_Out_{g}_Crouch" for g in ("Idle", "Moving")])


def declare_low(bp):
    seq = editor.get_object_reference_type(u.AnimSequence.static_class())
    for pin, names in (
        (editor.get_basic_type_by_name("bool"), "CrouchHeld LowActive LowWasMoving"),
        (editor.get_basic_type_by_name("int"), "LowPlaying LowWanted"),
        (editor.get_basic_type_by_name("double"), "CrouchSpeed SavedLowSpeed LowYaw LowTarget LowStart LowArc LowTurn LowDuration LowAge LowDelta LowDrop"),
        (editor.get_array_type(seq), "CrouchClips"),
    ):
        for name in names.split():
            add_variable(bp, name, pin)
            category = "Crouch" if name in ("CrouchClips", "CrouchSpeed") else "Crouch|State"
            editor.set_blueprint_variable_category(bp, name, category)
    for name in ("PlayLowPose", "EnterLow", "SelectLowWalk", "StartLowTurn", "FaceLow",
                 "UpdateLow", "StayLow", "LeaveLow", "EndLow", "CancelLow"):
        add_function(bp, name)
    compile_asset(bp)


def configure_low(bp):
    clips = [assets.load_asset(ROOT + "/Animations/Locomotion/" + path) for path in LOW_PATHS]
    if not all(clips):
        raise RuntimeError("Missing crouch animation")
    original = read_graph(bp)
    stop = next(s for s in original.split("\n\n") if s.startswith("(event `HandleGroundStop`"))
    # Check a fresh C press for a slide first. Holding it never starts a late slide.
    marker = "(set `self.SlideRequested` false)"
    if stop.count(marker) != 1 or "UpdateLow" in stop:
        raise RuntimeError("Unexpected movement delegate")
    gate = """(set `self.SlideRequested` false)
        (if (or (`self.LowActive`) (and (`self.CrouchHeld`) (not (`self.Dodging`)) (not (`self.DodgeQueued`))
              (`NavMovementComponent.IsMovingOnGround` (`self.CharacterMovement`))))
          (set `self.LowDelta` DeltaSeconds)
          (`self.UpdateLow`)
          (else"""
    stop = stop.strip().replace(marker, gate) + "))"
    stop = stop.replace("(not (`self.bIsCrouched`))", "(not (`self.bIsCrouched`)) (not (`self.LowActive`))")
    updated = [s for s in DODGE_GRAPH.strip().split("\n\n")
               if s.startswith(("(event `EnhancedInput|", "(event `self.Receive"))]
    updated.extend(s for s in SLIDE_GRAPH.strip().split("\n\n")
                   if s.startswith(("(fn `RiseFromSlide`", "(fn `AdvanceSlide`")))
    legacy = "(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Slide`"
    if legacy in original:
        updated.append(legacy + " :!delete)")
    write_graph(bp, "\n\n".join(updated + [LOW_GRAPH, stop]))
    actor = u.get_default_object(bp.generated_class())
    actor.set_editor_property("CrouchClips", clips)
    actor.set_editor_property("CrouchSpeed", 160.0)
    save(bp)


# The movement delegate is attached only while the camera is away from the
# shoulder. TargetOffset remains owned by crouch and slide. Match Manny's
# ~52 cm eye drop to the arm's 40 cm drop. Sweep from the capsule center in
# first person. A 1 cm arm (canceled in socket space) keeps collision enabled.
# Bring the camera slightly closer when looking down past 30 degrees. Manny's
# head shares a material with the legs, so only hide the head bone.
VIEW_GRAPH = """
(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_FirstPerson`
  (params (ActionValue))
  (:`Started`
    (set `self.FirstPersonHeld` true)
    (if (not (`self.ViewActive`))
      (set `self.ShoulderLength` (`SpringArmComponent.TargetArmLength` (`self.CameraArm`)))
      (set `self.ShoulderSocket` (`SpringArmComponent.SocketOffset` (`self.CameraArm`)))
      (set `self.ShoulderOrigin` (`SceneComponent.RelativeLocation` (`self.CameraArm`)))
      (set `self.ViewActive` true)
      (add `self.OnCharacterMovementUpdated` (`|CreateDelegate` :!event `BlendPlayerView`))))
  (:`Completed` (set `self.FirstPersonHeld` false))
  (:`Canceled` (set `self.FirstPersonHeld` false)))

(event `BlendPlayerView` :!signature `self.OnCharacterMovementUpdated`
  (params (DeltaSeconds) (OldLocation) (OldVelocity))
  (bind step (/ DeltaSeconds (`KismetMathLibrary.FMax` 0.01 (`self.ViewBlendSeconds`))))
  (if (`self.ViewActive`)
    (set `self.ViewProgress` (`KismetMathLibrary.FClamp` (+ (`self.ViewProgress`) (* step (`KismetMathLibrary.SelectFloat` 1.0 -1.0 (`self.FirstPersonHeld`)))) 0.0 1.0))
    (if (and (not (`self.FirstPersonHeld`)) (<= (`self.ViewProgress`) 0.0))
      (`self.RestoreShoulderView`)
      (else
        (`self.ApplyFirstPersonView`)))))

(fn `ApplyFirstPersonView`
  (bind t (`self.ViewProgress`))
  (bind alpha (* t t (- 3.0 (* 2.0 t))))
  (bind arm (`self.CameraArm`))
  (bind height (.z (`SpringArmComponent.TargetOffset` arm)))
  (bind drop (- (- (`self.StandingHeight`) (`CapsuleComponent.GetUnscaledCapsuleHalfHeight` (`self.CapsuleComponent`))) (- height (.z (`self.SlideCameraBase`)))))
  (bind lower (`KismetMathLibrary.SelectFloat` (* 0.3 drop) 0.0 (or (`self.LowActive`) (`self.Sliding`))))
  (bind eyeZ (- (+ height (`self.EyeLift`)) lower))
  (bind aim (`SpringArmComponent.GetTargetRotation` arm))
  (bind down (`KismetMathLibrary.FClamp` (* 2.0 (- -0.5 (.z (`KismetMathLibrary.GetForwardVector` aim)))) 0.0 1.0))
  (bind reach (`KismetMathLibrary.Lerp` (`self.EyeForward`) (* 0.75 (`self.EyeForward`)) down))
  (bind eye (+ (* (`self.GetActorForwardVector`) reach) (`KismetMathLibrary.MakeVector` 0.0 0.0 eyeZ)))
  (bind localEye (`KismetMathLibrary.LessLess_VectorRotator` eye aim))
  (bind origin (`KismetMathLibrary.MakeVector` 0.0 0.0 (- 0.0 height)))
  (`SceneComponent.K2_SetRelativeLocation` arm (`KismetMathLibrary.VLerp` (`self.ShoulderOrigin`) origin alpha) false true)
  (set `SpringArmComponent.TargetArmLength` arm (`KismetMathLibrary.Lerp` (`self.ShoulderLength`) 1.0 alpha))
  (set `SpringArmComponent.SocketOffset` arm (`KismetMathLibrary.VLerp` (`self.ShoulderSocket`) (+ localEye (`KismetMathLibrary.MakeVector` 1.0 0.0 0.0)) alpha))
  (if (>= alpha 0.85)
    (if (not (`self.ViewHidHead`))
      (bind hidden (`SkinnedMeshComponent.IsBoneHiddenByName` (`self.Mesh`) "head"))
      (if (not hidden)
        (`SkinnedMeshComponent.HideBoneByName` (`self.Mesh`) "head" "PBO_None")
        (set `self.ViewHidHead` true)))
    (else
      (`self.RestoreViewHead`))))

(fn `RestoreViewHead`
  (if (`self.ViewHidHead`)
    (`SkinnedMeshComponent.UnHideBoneByName` (`self.Mesh`) "head")
    (set `self.ViewHidHead` false)))

(fn `RestoreShoulderView`
  (set `self.FirstPersonHeld` false)
  (if (`self.ViewActive`)
    (remove `self.OnCharacterMovementUpdated` (`|CreateDelegate` :!event `BlendPlayerView`))
    (set `self.ViewActive` false)
    (set `self.ViewProgress` 0.0)
    (set `SpringArmComponent.TargetArmLength` (`self.CameraArm`) (`self.ShoulderLength`))
    (set `SpringArmComponent.SocketOffset` (`self.CameraArm`) (`self.ShoulderSocket`))
    (`SceneComponent.K2_SetRelativeLocation` (`self.CameraArm`) (`self.ShoulderOrigin`) false true)
    (`self.RestoreViewHead`)))
"""


def configure_view(bp):
    for pin, fields in (
        (editor.get_basic_type_by_name("bool"), "FirstPersonHeld ViewActive ViewHidHead"),
        (editor.get_basic_type_by_name("double"), "ViewBlendSeconds EyeForward EyeLift ShoulderLength ViewProgress"),
        (editor.get_struct_type(u.Vector.static_struct()), "ShoulderSocket ShoulderOrigin"),
    ):
        for name in fields.split():
            add_variable(bp, name, pin)
            category = "First Person" if name in ("ViewBlendSeconds", "EyeForward", "EyeLift") else "First Person|State"
            editor.set_blueprint_variable_category(bp, name, category)
    for name in ("ApplyFirstPersonView", "RestoreShoulderView", "RestoreViewHead"):
        add_function(bp, name)
    compile_asset(bp)
    # Preserve the existing input and movement cleanup in both lifecycle events.
    events = read_graph(bp).split("\n\n")
    updates = []
    for name in ("ReceiveControllerChanged", "ReceiveEndPlay"):
        event = next(s for s in events if s.startswith("(event `self." + name + "`"))
        header, params, body = event.split("\n", 2)
        if not params.strip().startswith("(params "):
            raise RuntimeError("Unexpected signature for " + name)
        updates.append("\n".join((header, params, "  (`self.RestoreShoulderView`)", body)))
    write_graph(bp, "\n\n".join([VIEW_GRAPH] + updates))
    actor = u.get_default_object(bp.generated_class())
    actor.set_editor_property("ViewBlendSeconds", 0.18)
    actor.set_editor_property("EyeForward", 22.0)
    actor.set_editor_property("EyeLift", 8.0)
    save(bp)


def upgrade_view(bp):
    """Replace the whole-mesh visibility switch without resetting camera tuning."""
    add_variable(bp, "ViewHidHead", editor.get_basic_type_by_name("bool"))
    editor.set_blueprint_variable_category(bp, "ViewHidHead", "First Person|State")
    add_function(bp, "RestoreViewHead")
    compile_asset(bp)
    write_graph(bp, VIEW_GRAPH)
    # Only clean up the two obsolete flags when no other variable is unused.
    graph = read_graph(bp)
    names = {str(n) for n in editor.list_member_variable_names(bp) if not str(n).startswith("/")}
    obsolete = {"SavedOwnerHidden", "SavedHiddenShadow"}
    if {n for n in names if "`self." + n + "`" not in graph} == obsolete:
        editor.remove_unused_variables(bp)
        compile_asset(bp)
        if not names.difference(obsolete).issubset({str(n) for n in editor.list_member_variable_names(bp)}):
            raise RuntimeError("Unexpected change to character variables")
    save(bp)


RIFLE = ROOT + "/Weapons/Bullpup/BP_OSBullpupRifle"
RIFLE_EVENT = """(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_ToggleRifle`
  (params (ActionValue))
  (:`Started` (`OSRifleCarryComponent.ToggleRifle` (`self.RifleCarry`))))"""


def add_mesh_socket(mesh, name, bone, local):
    """Create a mesh-only socket without overwriting an artist's adjustments."""
    existing = mesh.find_socket(name)
    if existing:
        if str(existing.bone_name) != bone:
            raise RuntimeError(name + " must be on " + bone)
        return False
    socket = u.SkeletalMeshSocket(outer=mesh)
    socket.set_socket_parent(mesh, bone)
    socket.set_socket_local_transform(local)
    mesh.add_socket(socket)
    if not mesh.rename_socket(socket.socket_name, name) or not mesh.find_socket(name):
        raise RuntimeError("Could not add " + name + " to " + mesh.get_path_name())
    return True


def bullpup_sockets(model):
    manny = assets.load_asset(ROOT + "/Characters/Manny/Meshes/SKM_Manny")
    # The previous hand_r attachment transform now lives on Manny's socket.
    grip = u.Transform()
    grip.translation = u.Vector(-7.945, 1.616, 1.245)
    grip.rotation = u.Quat(-0.01895226, 0.09888519, -0.63524792, -0.76571705)
    grip.scale3d = u.Vector(1, 1, 1)
    added_mount = add_mesh_socket(manny, "WeaponSocket", "hand_r", grip)
    if added_mount:
        save(manny)

    # Socket positions below are measured in mesh space. The FBX root is rotated.
    component = u.SkeletalMeshComponent()
    component.set_skeletal_mesh_asset(model)
    root = component.get_ref_pose_transform(0)
    if str(component.get_bone_name(0)) != "root":
        raise RuntimeError("Unexpected bullpup root")

    def add(name, xyz, rotation):
        target = u.Transform()
        target.translation = u.Vector(*xyz)
        target.rotation = rotation
        target.scale3d = u.Vector(1, 1, 1)
        return add_mesh_socket(model, name, "root", target.make_relative(root))

    # X forward on the sockets, +Y down the barrel in this mesh.
    forward = u.Rotator(yaw=90).quaternion()
    changed = add("MuzzleSocket", (0, 32.75, 7.37), forward)
    changed |= add("ADSSocket", (0, -6.0, 15.85), forward)
    if not model.find_socket("LeftHandSocket"):
        # Use the wrist orientation of the pose used to bake the support grip.
        idle = assets.load_asset(ROOT + "/Animations/Combat/Locomotion/Rifle/MM_Rifle_Idle_Hipfire")
        ap = u.AnimPoseExtensions
        pose = ap.get_anim_pose_at_time(idle, .9 * idle.get_play_length(), u.AnimPoseEvaluationOptions())
        chest = ap.get_bone_pose(pose, "spine_05", u.AnimPoseSpaces.WORLD)
        wrist = ap.get_bone_pose(pose, "hand_l", u.AnimPoseSpaces.WORLD)
        neutral = u.Transform()
        neutral.rotation = u.Quat(0, -0.70710678, 0, 0.70710678)
        rotation = (wrist.make_relative(chest) * neutral).rotation
        changed |= add("LeftHandSocket", (8, 12.8, 4.15), rotation)
    if changed:
        save(model)
    return added_mount


def rifle_blueprint():
    model = assets.load_asset(ROOT + "/Weapons/Bullpup/mesh/SKEL_assault_rifle_bullpup")
    if not model:
        raise RuntimeError("Missing bullpup skeletal mesh")
    added_mount = bullpup_sockets(model)
    created = not assets.does_asset_exist(RIFLE)
    if created:
        bp = editor.create_blueprint_asset_with_parent(RIFLE, u.OSWeaponBase.static_class())
        compile_asset(bp)
    else:
        bp = assets.load_asset(RIFLE)
    actor = u.get_default_object(bp.generated_class())
    if not created and not added_mount:
        return bp.generated_class()
    if created:
        mesh = actor.get_editor_property("weapon_mesh")
        mesh.set_skeletal_mesh_asset(model)
        mesh.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    actor.set_editor_property("hand_socket", "WeaponSocket")
    actor.set_editor_property("grip_offset", u.Transform())
    actor.set_editor_property("muzzle_socket", "MuzzleSocket")
    actor.set_editor_property("muzzle_offset", u.Vector(0, 32.75, 7.37))
    save(bp)
    return bp.generated_class()


def configure_rifle(bp):
    pose = u.OSRiflePose
    labels = ("Draw", "Idle", "Walk", "Run", "Stop", "Jump", "Fall", "Land",
              "Crouch", "CrouchWalk", "Slide", "Roll", "Hop")
    clips = {getattr(pose, name.replace("CrouchWalk", "Crouch_Walk").upper()):
             assets.load_asset(ROOT + "/Animations/Combat/Carry/M_OS_Bullpup_" + name)
             for name in labels}
    if not all(clips.values()):
        raise RuntimeError("Missing rifle arm layers")
    rifle = rifle_blueprint()
    post = assets.load_asset(BLUEPRINTS + "/ABP_OSStopPostProcess")
    if not isinstance(u.get_default_object(post.generated_class()), u.OSRifleAnimInstance):
        editor.reparent_blueprint(post, u.OSRifleAnimInstance.static_class())
        compile_asset(post)
        if not isinstance(u.get_default_object(post.generated_class()), u.OSRifleAnimInstance):
            raise RuntimeError("Unexpected post-process parent")
        save(post)
    if not component(bp, "RifleCarry")[1]:
        owner, _ = component(bp)
        params = u.AddNewSubobjectParams(parent_handle=owner, new_class=u.OSRifleCarryComponent.static_class(),
                                         blueprint_context=bp)
        handle, reason = subobjects.add_new_subobject(params)
        if not data.is_handle_valid(handle) or not subobjects.rename_subobject(handle, u.Text("RifleCarry")):
            raise RuntimeError("Cannot add RifleCarry: " + str(reason))
        compile_asset(bp)
    write_graph(bp, RIFLE_EVENT)
    actor = u.get_default_object(bp.generated_class())
    actions = {seq: pose.STOP for seq in actor.get_editor_property("StopClips")}
    for i, seq in enumerate(actor.get_editor_property("DodgeClips")):
        actions[seq] = pose.ROLL if i < 2 else pose.HOP
    for seq in actor.get_editor_property("SlideClips"):
        actions[seq] = pose.SLIDE
    for i, seq in enumerate(actor.get_editor_property("CrouchClips")):
        actions[seq] = pose.CROUCH if i in (0, 6, 7, 18) else pose.CROUCH_WALK
    _, carry = component(bp, "RifleCarry")
    carry.set_editor_property("rifle_class", rifle)
    carry.set_editor_property("carry_clips", clips)
    carry.set_editor_property("action_poses", actions)
    save(bp)


def configure_input(bp):
    """Keep existing editor changes when re-running the test level setup."""
    legacy_handle, legacy = component(bp, "PlayerControls")
    if legacy and not isinstance(legacy, u.OSInputComponent):
        raise RuntimeError("Unexpected PlayerControls type")
    direct_input = (not legacy and editor.find_graph(bp, "RestoreWalkingSpeed")
                    and not editor.find_graph(bp, "ApplyPlayerMapping"))
    if direct_input and component(bp, "RifleCarry")[1] and assets.does_asset_exist(CONTROLLER):
        rifle_blueprint()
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
    new_forward = not editor.find_graph(bp, "RefreshRunSpeed")
    if new_forward:
        declare_forward_run(bp)
    new_slide = not editor.find_graph(bp, "BeginSlide")
    if new_slide:
        declare_slide(bp)
    new_low = not editor.find_graph(bp, "UpdateLow")
    if new_low:
        declare_low(bp)
    configure_dodge(bp)
    if new_slide:
        configure_slide(bp)
    if new_forward:
        configure_forward_run(bp, upgrade=not new_slide)
    if new_low:
        configure_low(bp)
    if not editor.find_graph(bp, "ApplyFirstPersonView"):
        configure_view(bp)
    elif not editor.find_graph(bp, "RestoreViewHead"):
        upgrade_view(bp)
    configure_rifle(bp)
    return controller.generated_class()
