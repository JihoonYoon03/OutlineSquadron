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
  (:`Completed` (`OSCharacterActionComponent.ResetSprint` (`self.CharacterActions`)) (`self.RestoreWalkingSpeed`))
  (:`Canceled` (`OSCharacterActionComponent.ResetSprint` (`self.CharacterActions`)) (`self.RestoreWalkingSpeed`)))

(fn `RefreshRunSpeed`
  (bind axes (`self.MoveAxes`))
  (bind forward (`OSCharacterActionComponent.IsStraightAhead` (`self.CharacterActions`) axes))
  (if (> (`self.PreRunWalkSpeed`) 0.0)
    (bind movement (`self.CharacterMovement`))
    (bind speed (`KismetMathLibrary.SelectFloat` (`self.ForwardRunSpeed`) (`self.RunSpeed`) forward))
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


# Enhanced Input supplies intent. CharacterActions owns motion, posture and montage timing.
ACTION_INPUT = """
(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Move`
  (params (ActionValue))
  (:`Triggered`
    (bind (strafe advance) (`KismetMathLibrary.BreakVector2D` ActionValue))
    (set `self.MoveAxes` (`KismetMathLibrary.MakeVector` advance strafe 0.0))
    (`self.RefreshRunSpeed`)
    (if (`OSCharacterActionComponent.CanSteer` (`self.CharacterActions`))
      (`self.AddMovementInput` (`self.GetActorForwardVector`) advance false)
      (`self.AddMovementInput` (`self.GetActorRightVector`) strafe false)))
  (:`Completed` (set `self.MoveAxes` (0 0 0)) (`self.RefreshRunSpeed`))
  (:`Canceled` (set `self.MoveAxes` (0 0 0)) (`self.RefreshRunSpeed`)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Dodge`
  (:`Triggered`
    (bind accepted (`OSCharacterActionComponent.RequestDodge` (`self.CharacterActions`)))
    (if accepted (`self.StopJumping`))))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Jump`
  (:`Started`
    (if (`OSCharacterActionComponent.CanRequestJump` (`self.CharacterActions`)) (`self.Jump`)))
  (:`Completed` (`self.StopJumping`))
  (:`Canceled` (`self.StopJumping`)))

(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Crouch`
  (:`Started` (`OSCharacterActionComponent.SetCrouchInput` (`self.CharacterActions`) true false))
  (:`Completed` (`OSCharacterActionComponent.SetCrouchInput` (`self.CharacterActions`) false false))
  (:`Canceled` (`OSCharacterActionComponent.SetCrouchInput` (`self.CharacterActions`) false true)))

"""

ACTION_UPDATE = """
(event `HandleGroundStop` :!signature `self.OnCharacterMovementUpdated`
  (params (DeltaSeconds) (OldLocation) (OldVelocity))
  (bind handled (`OSCharacterActionComponent.AdvanceActions` (`self.CharacterActions`)
      DeltaSeconds (`self.MoveAxes`) (> (`self.PreRunWalkSpeed`) 0.0)))
  (if handled
    (set `self.StopArmed` false)
    (set `self.StopPendingExit` false)
    (else
      __GROUND_STOP__)))
"""

ACTION_CLEANUP = """
(event `self.__EVENT__`
  __RESTORE_VIEW__
  (set `self.MoveAxes` (0 0 0))
  (set `self.StopArmed` false)
  (if (`self.StopPendingExit`)
    (set `self.StopPendingExit` false)
    (bind post (`SkeletalMeshComponent.GetPostProcessInstance` (`self.Mesh`)))
    (if (`KismetSystemLibrary.IsValid` post)
      (`AnimInstance.StopSlotAnimation` post 0.08 "DefaultSlot")))
  (`OSCharacterActionComponent.ResetActionState` (`self.CharacterActions`))
  (`self.RestoreWalkingSpeed`)
  (`self.StopJumping`))
"""


DODGE_CLIPS = ("M_Neutral_Jump_F_Land_Roll_Lfoot", "M_Neutral_Jump_F_Land_Roll_Rfoot",
               "MM_Dash_Left", "MM_Dash_Right", "M_OS_Hop_B", "M_OS_Hop_BL", "M_OS_Hop_BR")
DODGE_PATH = ROOT + "/Animations/Locomotion/Dodge/"


SLIDE_NAMES = ("Into_Lfoot", "Into_Rfoot", "Loop", "Out_Idle_Stand", "Out_Moving_Walk", "Out_Moving_Run")


# Keep indices aligned with PlayCrouchPose and StartCrouchTurn. 0..5 are loops,
# 6/7 enter/exit, 8..17 turns, 18/19 low slide exits.
LOW_PATHS = (["Idle/M_Neutral_Crouch_Idle_Loop"]
             + ["Crouch/M_OS_Crouch_Loop_" + d for d in ("F", "FL", "FR", "LL", "RR")]
             + ["Crouch/M_OS_Crouch_Enter", "Crouch/M_OS_Crouch_Exit"]
             + [f"Crouch/M_OS_Crouch_Reface_Start_F_{s}_180" for s in "LR"]
             + [f"Crouch/M_OS_Crouch_Turn_{s}_{angle}_{foot}foot"
                for angle in (135, 180) for s in "LR" for foot in "LR"]
             + [f"Slide/M_OS_Slide_FootOut_Out_{g}_Crouch" for g in ("Idle", "Moving")])


# Same eight directions, two foot phases, and walk/run banks as the authored stop clips.
GROUND_STOP = """
(bind mesh (`self.Mesh`))
(bind post (`SkeletalMeshComponent.GetPostProcessInstance` mesh))
(bind motion (`self.CharacterMovement`))
(bind grounded (`NavMovementComponent.IsMovingOnGround` motion))
(bind accelerating (> (`KismetMathLibrary.VSizeXY` (`CharacterMovementComponent.GetCurrentAcceleration` motion)) 1.0))
(if (and grounded (not accelerating))
  (if (`self.StopArmed`)
    (set `self.StopArmed` false)
    (bind speed (`KismetMathLibrary.VSizeXY` OldVelocity))
    (if (and (> speed 80.0) (`KismetSystemLibrary.IsValid` post))
      (bind angle (`KismetMathLibrary.DegAtan2` (`KismetMathLibrary.Dot_VectorVector` OldVelocity (`self.GetActorRightVector`))
          (`KismetMathLibrary.Dot_VectorVector` OldVelocity (`self.GetActorForwardVector`))))
      (bind sector (mod (+ (`KismetMathLibrary.Round` (/ angle 45.0)) 8) 8))
      (bind first (+ (* sector 2) (`KismetMathLibrary.SelectInt` 16 0 (> speed 210.0))))
      (bind second (+ first 1))
      (bind feet (`KismetMathLibrary.InverseTransformDirection` (`SceneComponent.K2_GetComponentToWorld` mesh)
        (- (`SceneComponent.GetSocketLocation` mesh "foot_l") (`SceneComponent.GetSocketLocation` mesh "foot_r"))))
      (bind d0 (`KismetMathLibrary.Vector_DistanceSquared` feet (`KismetArrayLibrary.Array_Get` (`self.StopFeet`) first)))
      (bind d1 (`KismetMathLibrary.Vector_DistanceSquared` feet (`KismetArrayLibrary.Array_Get` (`self.StopFeet`) second)))
      (bind idx (`KismetMathLibrary.SelectInt` first second (<= d0 d1)))
      (`AnimInstance.PlaySlotAnimationAsDynamicMontage` post (`KismetArrayLibrary.Array_Get` (`self.StopClips`) idx)
        "DefaultSlot" 0.09 0.18 1.0 1 (`KismetArrayLibrary.Array_Get` (`self.StopExits`) idx)
        (`KismetArrayLibrary.Array_Get` (`self.StopStarts`) idx))
      (set `self.StopPendingExit` true)))
  (else
    (set `self.StopArmed` grounded)
    (if (`self.StopPendingExit`)
      (set `self.StopPendingExit` false)
      (if (`KismetSystemLibrary.IsValid` post)
        (`AnimInstance.StopSlotAnimation` post 0.10 "DefaultSlot")))))
"""


def declare_forward_run(bp):
    add_variable(bp, "ForwardRunSpeed", editor.get_basic_type_by_name("double"))
    add_function(bp, "RefreshRunSpeed")
    compile_asset(bp)


def configure_forward_run(bp):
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
  (bind lower (* 0.3 (`OSCharacterActionComponent.GetActionCameraDrop` (`self.CharacterActions`))))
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
RIFLE_DATA = ROOT + "/Weapons/Bullpup/DA_OSBullpupRifle"
EQUIPMENT_EVENT = """(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_ToggleRifle`
  (params (ActionValue))
  (:`Started` (`OSEquipmentComponent.ToggleWeapon` (`self.Equipment`) 0)))"""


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


def bullpup_data():
    """Create the sample definition once. Re-running setup preserves authored tuning."""
    if assets.does_asset_exist(RIFLE_DATA):
        existing = assets.load_asset(RIFLE_DATA)
        if not isinstance(existing, u.OSWeaponDataAsset):
            raise RuntimeError("Unexpected asset at " + RIFLE_DATA)
        return existing

    model = assets.load_asset(ROOT + "/Weapons/Bullpup/mesh/SKEL_assault_rifle_bullpup")
    if not model:
        raise RuntimeError("Missing bullpup skeletal mesh")
    bullpup_sockets(model)
    if not assets.does_asset_exist(RIFLE):
        weapon_bp = editor.create_blueprint_asset_with_parent(RIFLE, u.OSWeaponBase.static_class())
        compile_asset(weapon_bp)
        save(weapon_bp)
    weapon_class = assets.load_blueprint_class(RIFLE)
    if not weapon_class or not isinstance(u.get_default_object(weapon_class), u.OSWeaponBase):
        raise RuntimeError("Unexpected bullpup weapon class")

    pose = u.OSWeaponPose
    labels = ("Draw", "Idle", "Walk", "Run", "Stop", "Jump", "Fall", "Land",
              "Crouch", "CrouchWalk", "Slide", "Roll", "Hop")
    clips = {getattr(pose, name.replace("CrouchWalk", "Crouch_Walk").upper()):
             assets.load_asset(ROOT + "/Animations/Combat/Carry/M_OS_Bullpup_" + name)
             for name in labels}
    if not all(clips.values()):
        raise RuntimeError("Missing rifle arm layers")

    factory = u.DataAssetFactory()
    factory.set_editor_property("data_asset_class", u.OSWeaponDataAsset.static_class())
    folder, name = RIFLE_DATA.rsplit("/", 1)
    definition = u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, u.OSWeaponDataAsset.static_class(), factory)
    if not definition:
        raise RuntimeError("Cannot create " + RIFLE_DATA)
    spec = definition.get_editor_property("spec")
    spec.set_editor_property("weapon_id", "wpn_crew_rifle")
    definition.set_editor_property("spec", spec)
    definition.set_editor_property("weapon_class", weapon_class)
    definition.set_editor_property("mesh", model)
    definition.set_editor_property("muzzle_offset", u.Vector(0, 32.75, 7.37))
    definition.set_editor_property("carry_clips", clips)
    if not definition.is_usable():
        raise RuntimeError("Invalid bullpup definition")
    save(definition)
    return definition


def equipment_defaults(bp):
    actor = u.get_default_object(bp.generated_class())
    equipment = actor.get_editor_property("equipment")
    if not equipment or not isinstance(equipment, u.OSEquipmentComponent):
        raise RuntimeError("Build OutlineSquadronEditor with UOSEquipmentComponent first")
    return equipment


def configure_equipment(bp):
    if equipment_defaults(bp).get_editor_property("weapon_slots"):
        return
    definition = bullpup_data()
    pose = u.OSWeaponPose
    post = assets.load_asset(BLUEPRINTS + "/ABP_OSStopPostProcess")
    if not isinstance(u.get_default_object(post.generated_class()), u.OSRifleAnimInstance):
        editor.reparent_blueprint(post, u.OSRifleAnimInstance.static_class())
        compile_asset(post)
        if not isinstance(u.get_default_object(post.generated_class()), u.OSRifleAnimInstance):
            raise RuntimeError("Unexpected post-process parent")
        save(post)
    write_graph(bp, EQUIPMENT_EVENT)
    actor = u.get_default_object(bp.generated_class())
    # A fresh BP can use the action update before the optional stop clips are authored.
    names = {str(name) for name in editor.list_member_variable_names(bp)}
    stops = actor.get_editor_property("StopClips") if "StopClips" in names else ()
    actions = {seq: pose.STOP for seq in stops}
    motion = character_actions(bp)
    for i, seq in enumerate(motion.get_editor_property("dodge_clips")):
        actions[seq] = pose.ROLL if i < 2 else pose.HOP
    for seq in motion.get_editor_property("slide_clips"):
        actions[seq] = pose.SLIDE
    for i, seq in enumerate(motion.get_editor_property("crouch_clips")):
        actions[seq] = pose.CROUCH if i in (0, 6, 7, 18) else pose.CROUCH_WALK
    slot = u.OSEquipmentSlot()
    slot.set_editor_property("weapon_data", definition)
    equipment = equipment_defaults(bp)
    equipment.set_editor_property("weapon_slots", [slot])
    equipment.set_editor_property("action_poses", actions)
    save(bp)


ACTION_SETTINGS = {
    "DodgeClips": "dodge_clips", "HopRecoveryIdle": "hop_recovery_idle",
    "RollDistance": "roll_distance", "SideHopDistance": "side_hop_distance",
    "BackHopDistance": "back_hop_distance", "SlideClips": "slide_clips",
    "SlideRunSeconds": "slide_run_seconds", "SlideSpeed": "slide_speed",
    "SlideBraking": "slide_braking", "CrouchClips": "crouch_clips", "CrouchSpeed": "crouch_speed",
}
LEGACY_ACTION_FUNCTIONS = """
    ChooseDodgeDirection BeginDodge FaceDodge EndDodge CancelDodge StartHop CutHopMomentum
    AdvanceDodge AdvanceHop RecoverHop BeginSlide FaceSlide ReleaseSlideControl RiseFromSlide
    AdvanceSlide EndSlide CancelSlide PlayLowPose EnterLow SelectLowWalk StartLowTurn
    FaceLow UpdateLow StayLow LeaveLow EndLow CancelLow
""".split()
LEGACY_ACTION_FIELDS = set(ACTION_SETTINGS) | set("""
    DodgeClipIndex DodgeDirection DodgeElapsed DodgeFacing HopCut HopLaunched PreHopGravity
    PreRollBraking SavedMeshRotation PreSlideBraking SlideCameraBase SlideFacing SlideFree
    SlideRising SlideTime StandingHeight LowAge LowArc LowDelta LowDrop LowDuration LowPlaying
    LowStart LowTarget LowTurn LowWanted LowWasMoving LowYaw SavedLowSpeed
    Dodging DodgeQueued Sliding SlideRequested LowActive CrouchHeld SprintTime StraightAhead
""".split())


def character_actions(bp):
    actor = u.get_default_object(bp.generated_class())
    actions = actor.get_editor_property("character_actions")
    if not actions or not hasattr(actions, "advance_actions"):
        raise RuntimeError("Build OutlineSquadronEditor with native character actions first")
    return actions


def action_settings(bp, names):
    actor = u.get_default_object(bp.generated_class())
    settings = {}
    for old, native in ACTION_SETTINGS.items():
        if old in names:
            value = actor.get_editor_property(old)
            # Copy arrays before compiling invalidates the old Blueprint CDO.
            settings[native] = list(value) if old.endswith("Clips") else value
    defaults = {
        "dodge_clips": [DODGE_PATH + name for name in DODGE_CLIPS],
        "slide_clips": [ROOT + "/Animations/Locomotion/Slide/M_Neutral_Slide_FootOut_" + n for n in SLIDE_NAMES],
        "crouch_clips": [ROOT + "/Animations/Locomotion/" + path for path in LOW_PATHS],
    }
    for key, paths in defaults.items():
        if key not in settings:
            settings[key] = [assets.load_asset(path) for path in paths]
        if len(settings[key]) != len(paths) or not all(settings[key]):
            raise RuntimeError("Missing or incomplete action clips for " + key)
    if "hop_recovery_idle" not in settings:
        settings["hop_recovery_idle"] = assets.load_asset(ROOT + "/Animations/Locomotion/Idle/M_Neutral_Stand_Idle_Loop")
    if not settings["hop_recovery_idle"]:
        raise RuntimeError("Missing hop recovery idle")
    return settings


def migrate_character_actions(bp):
    """Move the three authored actions to the inherited component without recreating the pawn."""
    def members():
        return {str(n) for n in editor.list_member_variable_names(bp) if not str(n).startswith("/")}

    names = members()
    legacy = names & LEGACY_ACTION_FIELDS
    if not legacy and "MoveAxes" in names:
        return
    if not hasattr(u, "BlueprintDslToolset"):
        raise RuntimeError("Enable BlueprintToolsets to migrate character actions")
    character_actions(bp)
    # Legacy function nodes may be unresolved until their owning graphs are replaced.
    old_dodge = bool(editor.find_graph(bp, "BeginDodge"))
    original = "" if old_dodge else read_graph(bp)
    if "`OSCharacterActionComponent.AdvanceActions`" in original:
        return
    settings = action_settings(bp, names)
    if "MoveAxes" not in names:
        add_variable(bp, "MoveAxes", editor.get_struct_type(u.Vector.static_struct()))
    for flag in ("StopArmed", "StopPendingExit"):
        if flag not in names:
            add_variable(bp, flag, editor.get_basic_type_by_name("bool"))

    if not {"MoveAxes", "StopArmed", "StopPendingExit"}.issubset(names):
        compile_asset(bp)
    stop = GROUND_STOP if "StopClips" in names else "(set `self.StopArmed` false)"
    updates = [ACTION_INPUT, FORWARD_RUN_GRAPH, ACTION_UPDATE.replace("__GROUND_STOP__", stop.strip())]
    if not old_dodge and "(event `HandleGroundStop`" not in original:
        updates.append("""(event `self.ReceiveBeginPlay`
  (`SkeletalMeshComponent.SetOverridePostProcessAnimBP` (`self.Mesh`) "/Game/Lee_FPS/Blueprints/ABP_OSStopPostProcess.ABP_OSStopPostProcess_C" true)
  (add `self.OnCharacterMovementUpdated` (`|CreateDelegate` :!event `HandleGroundStop`)))""")
    if old_dodge:
        updates.append("(event `self.OnLanded` :!delete)")
    slide_input = "(event `EnhancedInput|/Game/Lee_FPS/Input/Actions/IA_Slide`"
    if slide_input in original or (old_dodge and "SlideClips" in names and "CrouchClips" not in names):
        updates.append(slide_input + " :!delete)")
    restore = ""
    if editor.find_graph(bp, "ApplyFirstPersonView"):
        restore = "(`self.RestoreShoulderView`)"
        updates.append(next(entry for entry in VIEW_GRAPH.split("\n\n") if entry.startswith("(fn `ApplyFirstPersonView`")))
    for event in ("ReceiveControllerChanged", "ReceiveEndPlay"):
        updates.append(ACTION_CLEANUP.replace("__EVENT__", event).replace("__RESTORE_VIEW__", restore))

    # Detach old calls before removing the graphs, including calls between action functions.
    obsolete = [name for name in LEGACY_ACTION_FUNCTIONS if editor.find_graph(bp, name)]
    updates.extend("(fn `" + name + "`)" for name in obsolete)
    write_graph(bp, "\n\n".join(updates))
    for name in obsolete:
        editor.remove_function_graph(bp, name)
    if obsolete:
        compile_asset(bp)
    graph = read_graph(bp)
    required = ("AdvanceActions", "SetCrouchInput", "RequestDodge", "CanSteer", "ResetActionState")
    if not all("`OSCharacterActionComponent." + name + "`" in graph for name in required):
        raise RuntimeError("Incomplete native action wiring")
    if any("`self." + name + "`" in graph for name in legacy):
        raise RuntimeError("Legacy action state is still referenced")
    # Guard unrelated, hand-authored variables before asking UE to prune anything.
    current = members()
    if legacy and {name for name in current if "`self." + name + "`" not in graph} == legacy:
        editor.remove_unused_variables(bp)
        compile_asset(bp)
        if members() != current - legacy:
            raise RuntimeError("Unexpected removal of player variables")

    actions = character_actions(bp)
    for key, value in settings.items():
        actions.set_editor_property(key, value)
    if "SlideClips" not in names:
        movement = u.get_default_object(bp.generated_class()).get_editor_property("character_movement")
        nav = movement.get_editor_property("nav_agent_props")
        nav.set_editor_property("can_crouch", True)
        movement.set_editor_property("nav_agent_props", nav)
        movement.set_editor_property("crouched_half_height", 48.0)
    save(bp)


def configure_input(bp):
    """Keep existing editor changes when re-running the test level setup."""
    legacy_handle, legacy = component(bp, "PlayerControls")
    if legacy and not isinstance(legacy, u.OSInputComponent):
        raise RuntimeError("Unexpected PlayerControls type")
    direct_input = (not legacy and editor.find_graph(bp, "RestoreWalkingSpeed")
                    and not editor.find_graph(bp, "ApplyPlayerMapping"))
    if (direct_input and assets.does_asset_exist(CONTROLLER)
            and equipment_defaults(bp).get_editor_property("weapon_slots")):
        migrate_character_actions(bp)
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
    migrate_character_actions(bp)
    if new_forward:
        configure_forward_run(bp)
    if not editor.find_graph(bp, "ApplyFirstPersonView"):
        configure_view(bp)
    elif not editor.find_graph(bp, "RestoreViewHead"):
        upgrade_view(bp)
    configure_equipment(bp)
    return controller.generated_class()
