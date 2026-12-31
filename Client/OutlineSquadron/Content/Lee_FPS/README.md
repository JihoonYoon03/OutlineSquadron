# Lee_FPS 캐릭터와 애니메이션

UE 5.9 콘텐츠 브라우저의 /Game/Lee_FPS에서 사용한다.

- Characters/Manny/Meshes에 SKM_Manny와 SK_Mannequin이 있다.
- Animations/Locomotion에는 기본 이동 33개, Stop 폴더의 정지 32개, Dodge 폴더의 회피 8개가 있다. 캐릭터는 이 중 7개를 사용한다. Crouch 폴더에는 원본 외에 이동·자세 전환·회전용 클립 17개가 있고, Slide 폴더에는 웅크리기 복귀 2개를 포함해 슬라이딩 동작 8개가 있다. RR과 LL이 각각 오른쪽과 왼쪽 이동이다.
- Idle은 서기와 앉기, Crouch는 이동과 자세 전환, Jump는 도약과 낙하 및 착지, Sprint는 전방 질주를 포함한다.
- Animations/Combat에서 Actions는 발사와 일반 및 가산 재장전, Locomotion/Rifle은 견착과 정조준, AimOffsets는 두 자세의 조준 보정과 포즈를 제공한다.

## Test 레벨

콘텐츠 브라우저에서 Test를 열고 Play를 누르면 중앙 PlayerStart에서 Manny를 조종한다. 마우스로 시점을 돌리고 WASD로 이동한다. 키보드 상단의 1을 한 번 누르면 불펍 소총을 꺼내고 다시 누르면 넣는다. 마우스 오른쪽 버튼을 누르고 있으면 1인칭으로 전환하고 놓으면 오른쪽 숄더뷰로 돌아온다. 보행 속도는 180 cm/s다. Shift를 누른 채 정면(W)으로 달리면 600 cm/s, 대각선·좌우·후방으로 달리면 450 cm/s다. 이동 키를 유지하며 Shift를 짧게 눌렀다 떼면 회피한다. C를 누르고 있으면 웅크린다. W와 Shift로 정면을 향해 0.8초 이상 달린 뒤 C를 누르면 정면으로 슬라이딩한다. 그 상태로 C를 유지하면 웅크린 자세로 복귀한다. Space로 점프한다. 기존 타일 아래의 Lee_Runway는 달리기를 위한 50 m 사각형 바닥이다.

### 캐릭터 부모 클래스

[BP_OSPlayerCharacter](Blueprints/BP_OSPlayerCharacter.uasset)는 `ACharacter`를 상속한 [AOSSoldierCharacter](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSSoldierCharacter.h)를 부모로 사용한다. 이 변경을 처음 받은 경우 에디터를 닫고 `OutlineSquadronEditor`를 Development Editor / Win64로 빌드한 뒤 프로젝트를 연다.

- [PostInitializeComponents](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSSoldierCharacter.cpp)에서 BP에 있는 `Locomotion`과 `MovementAnimation`을 찾아 참조한다. 초기화 이후 C++에서 `GetLocomotionComponent()`와 `GetMovementAnimationComponent()`로 접근한다. 해당 컴포넌트가 없는 파생 캐릭터에서는 `nullptr`을 반환한다.
- 메시, 카메라, 이동 설정과 입력 이벤트는 BP에서 관리한다. `CharacterActions`와 `Equipment`는 `AOSSoldierCharacter`가 기본 컴포넌트로 생성한다. 캐릭터와 이동의 언리얼 기본 복제는 꺼져 있다.

### 이동과 특수 행동 상태

`AOSSoldierCharacter`의 기본 컴포넌트 [CharacterActions](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterActionComponent.h)가 [이동 상태, 자세와 행동](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterTypes.h)을 관리한다. BP에서 `CharacterActions`를 통해 다음 값을 읽을 수 있다.

| 값 | 의미 |
| --- | --- |
| `MovementState` | 정지, 걷기, 달리기, 정면 질주, 공중, 지상 특수 행동을 구분한다. 점프 회피로 공중에 뜨면 이동은 `Airborne`이고 행동은 `Dodge`다. |
| `Stance` | 서기와 웅크리기를 구분한다. 슬라이딩 중 캡슐을 낮추는 동안에는 서기 상태를 유지한다. |
| `PendingAction` / `ActiveAction` | 다음 이동 갱신에서 판정할 요청과 현재 실행 중인 행동을 구분한다. 회피와 슬라이딩 중 하나만 실행한다. |
| `SprintTime` | 슬라이딩 조건을 만족하는 정면 질주 시간을 초 단위로 누적한다. |

캐릭터 BP가 Enhanced Input에서 받은 회피와 C 키 입력을 `RequestDodge`와 `SetCrouchInput`으로 전달한다. 이동 방향은 동작 중에도 갱신하고 `CanSteer`가 허용하는 구간에만 일반 이동을 적용한다.

`HandleGroundStop`은 기존 이동 갱신 이벤트에서 [AdvanceActions](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterActionComponent.cpp)를 한 번 호출한다. `CharacterActions`가 동작을 처리하는 동안 BP의 정지 몽타주는 대기한다. C++에서 동작별 이동, 자세, 애니메이션과 카메라 높이를 관리하고 1인칭 시점은 `GetActionCameraDrop`을 읽는다. 컨트롤러가 바뀌거나 플레이가 끝나면 `ResetActionState`가 진행 중인 동작을 취소하고 임시로 바꾼 설정을 복구한다.

[setup_input.py](setup_input.py)는 회피·슬라이딩·웅크리기 입력과 이동 갱신 이벤트를 연결한다. 기존 BP에서 이관한 클립과 수치는 `CharacterActions`에 저장한다. 이미 전환한 BP에서는 동작 설정을 다시 쓰지 않는다.

## Enhanced Input

Test의 GameMode Override는 `Blueprints/BP_OSMovementTestGameMode`다. 이 게임 모드에서 Player Controller Class는 `BP_OSPlayerController`, Default Pawn Class는 `BP_OSPlayerCharacter`로 지정했다. 레벨에 플레이어를 따로 배치할 필요가 없다.

키와 마우스 감도는 `Input/IMC_Player`의 Default Key Mappings에서 편집한다. 입력 액션은 `Input/Actions`에 있다.

| 블루프린트 | 역할 |
|---|---|
| BP_OSPlayerController | 로컬 플레이어의 Enhanced Input 서브시스템에 캐릭터용 매핑을 등록하고 해제한다. |
| BP_OSPlayerCharacter | Event Graph에서 이동, 시점 회전과 1인칭 전환, 소총 장착·해제, 점프, 달리기, 회피, 웅크리기와 슬라이딩 입력을 직접 처리한다. |

| 액션 | 기본 키 | 처리 방식 |
|---|---|---|
| IA_Move | W, A, S, D | X는 좌우, Y는 전후다. 같은 축의 반대 키는 서로 상쇄된다. |
| IA_Look | Mouse XY 2D-Axis | Modifiers → Scalar의 X가 좌우 배율(1), Y가 상하 배율(-2)이다. Y의 부호로 상하 반전을 조절한다. |
| IA_ToggleRifle | 1 (One) | Started에서 Equipment의 `ToggleWeapon(0)`을 한 번 호출한다. 계속 누르고 있어도 반복되지 않는다. |
| IA_FirstPerson | Right Mouse Button | 누르는 동안 1인칭을 유지한다. 버튼을 놓거나 입력이 취소되면 숄더뷰로 돌아온다. |
| IA_Jump | Space Bar | 누르면 Jump, 놓거나 취소하면 Stop Jumping을 호출한다. |
| IA_Run | Left Shift, Right Shift | 누르면 직전 걷기 속도를 저장하고, 놓거나 취소하면 저장한 값으로 복귀한다. |
| IA_Dodge | Left Shift, Right Shift | 이동 키를 유지하고 Shift를 0.2초 안에 떼면 Tap이 발동해 해당 방향으로 회피한다. |
| IA_Crouch | C | 누르는 동안 웅크린다. 정면 달리기 조건을 충족한 상태에서 새로 누르면 슬라이딩한다. |

캐릭터용 매핑은 `BP_OSPlayerController → Class Defaults → Player Input → Mapping Context`에서 지정한다. 기본값은 `IMC_Player`다. 컨트롤러는 BeginPlay와 OnPossessedPawnChanged에서 `RefreshPlayerMapping`을 호출한다. 이전에 등록한 매핑만 제거하고, 현재 조종 대상이 Character이면 지정한 매핑을 우선순위 0으로 등록한다. EndPlay에서도 해당 매핑만 해제한다.

캐릭터는 Shift나 Space 입력이 끝나거나 취소될 때 걷기 속도를 복원하거나 점프 입력을 해제한다. 컨트롤러가 바뀌거나 플레이가 끝날 때 이동과 점프, 회피, 웅크리기, 슬라이딩 상태를 초기화한다.

## 플레이어 설정

콘텐츠 브라우저에서 `Lee_FPS/Blueprints/BP_OSPlayerCharacter`를 열고 Components 또는 Class Defaults에서 값을 변경한다. Compile과 Save로 반영한다.

| 위치 | Details 설정 | 기본값 |
|---|---|---|
| Class Defaults → First Person | View Blend Seconds, Eye Forward, Eye Lift | 0.18초, 22 cm, 8 cm |
| CameraArm | Socket Offset Y, Target Arm Length, Target Offset Z | 65, 320, 64 cm |
| Locomotion | Walk Speed | 180 cm/s |
| Class Defaults → Player Input | Forward Run Speed, Run Speed | 정면 600 cm/s, 나머지 7방향 450 cm/s |
| CharacterActions → Crouch | Crouch Speed | 160 cm/s |
| CharacterActions → Slide | Slide Run Seconds, Slide Speed, Slide Braking | 0.8초, 720 cm/s, 540 cm/s² |
| CharacterActions → Dodge | Roll Distance, Side Hop Distance, Back Hop Distance | 437.5, 312.5, 275 cm |
| CharacterActions | Dodge Clips, Slide Clips, Crouch Clips, Hop Recovery Idle | 회피 7개, 슬라이딩 6개, 웅크리기 20개, 착지 후 대기 1개 |
| CharacterMovement | Jump Z Velocity, Air Control, Gravity Scale | 1000 cm/s, 0.35, 1.4 |
| CharacterMovement | Use Separate Braking Friction, Braking Friction, Braking Deceleration Walking | 켬, 0, 1420 cm/s² |
| MovementAnimation | Idle, Walking, Running, Takeoff, Fall, Landing | GASP 리타기팅 클립 |

걷기와 달리기 배열은 앞에서 시계 방향으로 F, FR, RR, BR, B, BL, LL, FL 순서다. 정면 달리기에는 기존 정면 클립의 재생 시간을 약 2.17초로 조정한 `M_OS_Run_Fast_F`를 사용한다. Shift를 유지한 채 방향을 바꾸면 `RefreshRunSpeed`가 정면 입력에만 Forward Run Speed를 적용하고 다른 방향에는 Run Speed를 적용한다. Locomotion의 Run Speed는 기존 C++ 애니메이션의 걷기·달리기 구분에 쓰인다.

## 1인칭 시점

`IA_FirstPerson`이 시작되면 현재 CameraArm 위치·길이·소켓 오프셋을 저장한다. `BlendPlayerView`는 시점을 전환하거나 1인칭을 유지하는 동안만 `OnCharacterMovementUpdated`에 연결된다. 전환 도중 버튼을 다시 누르거나 놓으면 현재 위치에서 반대 방향으로 이어진다. 조종 대상이 바뀌거나 플레이가 끝나면 `RestoreShoulderView`가 즉시 원래 설정을 복원한다.

`ApplyFirstPersonView`는 정면을 볼 때 카메라를 캐릭터 중심에서 앞쪽 22 cm, 서 있을 때 바닥에서 약 168 cm 높이에 둔다. 고개 애니메이션에 시점이 흔들리지 않도록 캡슐과 시선 방향을 기준으로 계산한다. 웅크리기·슬라이딩의 높이 보정과 스프링 암 충돌 검사를 유지한다. 마우스 감도와 시야각은 두 시점에서 동일하다.

아래로 30도 이상 내려다보면 카메라와 캐릭터 중심 사이의 수평 거리가 점차 줄어들어 수직으로 내려다볼 때 Eye Forward의 75%인 16.5 cm가 된다. 몸통과 다리는 현재 애니메이션 자세 그대로 보인다. Manny의 머리와 다리는 `M_HeadLegs`를 공유하므로 `HideBoneByName`으로 `head` 뼈만 숨긴다. `PBO_None`을 사용해 물리 바디는 유지한다. `RestoreViewHead`는 이번 전환에서 숨긴 머리만 다시 보이게 한다.

## 8방향 회피

이동 방향을 유지한 채 왼쪽 또는 오른쪽 Shift를 짧게 누른다. Shift를 0.2초 이상 유지하면 놓을 때 회피하지 않는다. 방향 입력이 없으면 회피하지 않는다. 회피를 시작할 때 방향을 고정한다. 마우스로 시점을 돌려도 회피 경로는 유지된다. 회피 중에도 이동 키를 계속 읽는다. 점프와 추가 회피는 동작 종료 후 다시 받는다.

| 이동 키 | 동작 | 평지 목표 거리 | 동작 시간 |
|---|---|---|---|
| W, W+A, W+D | 정면 또는 전방 대각선 구르기 | 437.5 cm | 0.875초 |
| A, D | 좌우로 낮게 뛰기 | 312.5 cm | 0.625초 |
| S | 양발로 뒤로 뛰기 (`M_OS_Hop_B`) | 275 cm | 0.625초 |
| S+A | 오른발로 밀고 왼발부터 착지 (`M_OS_Hop_BL`) | 275 cm | 0.625초 |
| S+D | 왼발로 밀고 오른발부터 착지 (`M_OS_Hop_BR`) | 275 cm | 0.625초 |

[BeginDodge](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterActionComponent_Dodge.cpp)는 이동 입력을 45도 단위로 나누고, 대각선에도 같은 길이의 방향 벡터를 사용한다. `DodgeClips`는 구르기 왼발·오른발, 좌우 대시, 직후방·좌후방·우후방 점프 순서다. 기존 `MM_Dash_Backward`는 보관하고 캐릭터의 회피 목록에서 제외했다. 좌우·후방 회피는 대각선을 포함해 캐릭터 정면을 바라본다. 머리와 두 목뼈의 회전을 대기 자세에 맞췄다. 전방 대각선 구르기는 몸을 접는 동안만 메시를 돌리고 일어날 때 정면을 바라본다.

`CharacterActions`에서 회피를 정지 동작보다 먼저 처리하고 `ABP_OSStopPostProcess`의 DefaultSlot에서 동작을 블렌딩한다. 구르기는 지상 속도와 임시 감속값을 사용한다. 점프 회피는 0.125초 후 `LaunchCharacter`로 도약한다. 기본 중력 배율 1.4에서 높이 약 10 cm를 유지하기 위해 회피 중에는 중력을 원래 값의 64%로 낮추고 수직 속도를 134.4 cm/s로 설정한다. 착지하거나 회피 이동이 끝나면 기존 중력 배율을 복원한다. 표의 목표 거리는 회피 자체의 이동량이며 지형, 충돌, 이어지는 이동 입력에 따라 실제 거리는 달라진다.

회피를 시작할 때 이동 속도를 초기화하지 않는다. 점프 회피는 도약 직전까지 이동을 허용하며, 착지하면 현재 WASD 방향과 Shift 상태에 맞춰 걷기 또는 달리기로 이어진다. 구르기는 마지막 0.1초부터 이동할 수 있다. 이동 키를 누르고 있으면 대기 자세를 건너뛰고 회피 종료 시 수평 속도를 유지한다.

## 웅크리기

지상에서 C를 누르고 있으면 웅크리고, 놓으면 일어선다. 천장이 낮아 캡슐을 펼 수 없으면 낮은 자세를 유지하다가 공간이 생기면 일어선다. 웅크린 동안에는 점프와 Shift 회피를 시작하지 않는다.

- 이동 키를 놓으면 마지막으로 향하던 방향으로 웅크려 대기한다.
- W, A, D와 앞 대각선은 정면을 보며 이동한다. S는 180도, S+A와 S+D는 각각 왼쪽과 오른쪽으로 135도 돌아서 전진한다. 메시만 회전하므로 카메라와 이동 입력 기준은 유지된다.
- [AdvanceCrouch](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterActionComponent_Crouch.cpp)가 자세를 갱신하고 `StartCrouchTurn`이 회전 각도와 발 위치에 맞춰 동작을 고른다. `PlayCrouchPose`는 `Crouch Clips`의 대기·이동 6개, 진입·해제 2개, 회전 10개, 슬라이딩 복귀 2개를 DefaultSlot에서 0.12초 동안 블렌딩한다.

## 슬라이딩

지상에서 W와 Shift를 유지해 정면으로 0.8초 이상 달린 뒤 C를 누른다. 좌우 입력이 없고 실제 수평 속도가 210 cm/s를 넘으며 진행 방향이 캐릭터 정면에서 22.5도 이내일 때만 시간을 누적한다. 대각선·측면·후방으로 전환하거나 달리기를 멈추면 누적 시간이 초기화된다. 조건을 채우기 전에 C를 누르면 웅크린다. 누른 채로 시간이 지나도 슬라이딩이 시작되지 않는다.

`CharacterActions`가 정면 질주 시간을 `SlideRunSeconds`와 비교해 슬라이딩 시작을 결정한다. [AdvanceSlide](../../Source/OutlineSquadron/FPS/Lee_FPS/Character/OSCharacterActionComponent_Slide.cpp)는 동작의 진행 시간과 C 키 입력, 캡슐이 일어설 공간을 확인해 종료 자세를 결정한다. 시작할 때 캐릭터가 바라보는 정면으로 미끄러지며 감속한다. 발 높이에 따라 왼발 또는 오른발 진입 동작을 고르고, 캡슐 반높이를 96 cm에서 48 cm로 낮춘다. 카메라가 갑자기 움직이지 않도록 CameraArm의 Target Offset을 보정한다.

일반적으로 약 0.7초에 복귀 동작을 선택한다. C를 유지하면 일어서지 않고 웅크린 대기 또는 이동으로 이어진다. 그 전에 C를 놓으면 현재 입력에 따라 서기·걷기·달리기로 복귀한다. 서서 복귀하는 전체 동작은 약 1.2초다. 천장이 낮으면 캡슐을 펼 수 있을 때까지 웅크린다. 공중에 뜨거나 조종 대상이 바뀌면 슬라이딩을 해제한다.

## 8방향 정지

`BP_OSPlayerCharacter`의 `HandleGroundStop`은 지상 이동 입력이 끝날 때 감속 직전의 수평 속도와 방향을 사용한다. 80 cm/s 이하는 짧은 입력으로 간주해 정지 클립을 생략한다. 210 cm/s를 초과하면 달리기 정지를 선택한다. 같은 방향의 두 동작 중 현재 양발의 상대 위치에 가까운 동작을 재생한다.

- Class Defaults의 Stopping 배열은 걷기 16개, 달리기 16개 순서다. 각 방향에서 Lfoot, Rfoot 순으로 두 칸을 사용한다. StopClips, StopStarts, StopFeet, StopExits의 같은 인덱스가 한 동작에 해당한다.
- StopStarts는 원본 루트 궤적에서 걷기 10.5 cm, 달리기 67 cm가 남은 시점이다. StopFeet는 그때 메시 공간의 왼발 위치에서 오른발 위치를 뺀 벡터다. StopExits는 클립 끝에서 역산한 블렌딩 시작 시간이다.
- `ABP_OSStopPostProcess`의 DefaultSlot에서 0.09초에 걸쳐 정지 포즈를 섞고 0.18초에 걸쳐 대기로 돌아온다. 이동을 재개하거나 공중에 뜨면 0.10초에 걸쳐 정지 동작을 해제한다. 정지 클립의 루트를 고정하고 CharacterMovement에서 감속과 실제 이동을 처리한다.

## 연결 시 주의점

걷기와 달리기 반복 클립은 루트 모션을 유지한다. Test에서는 CharacterMovement가 이동을 담당하고 UOSAnimInstance가 루트 이동을 제외한 포즈를 블렌딩한다. 전환 시간은 FPS/OSAnimInstance.cpp의 TransitionSeconds에서 조절한다. 방향 전환은 0.15초, 걷기와 달리기 전환은 0.22초다. GASP 알림 트랙은 제거했으므로 발소리 등은 별도로 연결한다. Lyra의 피격용 물리 머티리얼은 기본 PhysicalMaterial로 변환되어 Lyra 전용 태그가 없다.

## 무기 장착과 불펍 소총 휴대

캐릭터는 비무장으로 시작한다. 1키로 소총을 꺼내거나 넣는 데 기본 0.55초가 걸리며 전환 도중 다시 누르면 그 시점에서 동작을 되돌린다. 총을 넣은 뒤에는 메시를 숨기고 다음 장착 때 같은 액터를 사용한다. 우클릭은 기존 1인칭 전환만 담당한다. 조준·견착·사격·재장전 입력은 연결하지 않았다.

- [BP_OSBullpupRifle](Weapons/Bullpup/BP_OSBullpupRifle.uasset)은 `AOSWeaponBase`를 상속한다. `SKEL_assault_rifle_bullpup`은 길이 약 69.7 cm이며 모델의 +Y가 총구 방향이다. 총은 Manny의 `WeaponSocket`에 장착한다. 이 소총의 `GripOffset`은 단위 변환이므로 소켓을 조정하면 그만큼 총이 이동한다.
- [UOSEquipmentComponent](../../Source/OutlineSquadron/FPS/Lee_FPS/OSEquipmentComponent.h)는 손에 든 무기를 하나만 관리한다. `BP_OSPlayerCharacter → Equipment → Weapon Slots → 0 → Weapon Data`에 [DA_OSBullpupRifle](Weapons/Bullpup/DA_OSBullpupRifle.uasset)을 지정했다. 슬롯 인덱스는 0부터 시작한다.
- `Equipment → Action Poses`는 캐릭터의 정지·회피·슬라이딩·웅크리기 클립 65개에 대응하는 상체 자세를 지정한다. 현재 무기 데이터 에셋의 `Carry Clips`에서 해당 자세를 찾고 누락 시 Idle을 사용한다.
- [EquipWeapon](../../Source/OutlineSquadron/FPS/Lee_FPS/OSEquipmentComponent.cpp)은 지정한 슬롯의 무기를 꺼내고 `UnequipWeapon`은 현재 무기를 넣는다. `ToggleWeapon`은 같은 슬롯의 장착·해제를 전환한다. 다른 슬롯을 선택하면 기존 무기를 넣은 뒤 다음 무기를 꺼낸다. 추가 슬롯은 BP에서 입력 액션을 연결해 사용한다.
- `GetCurrentWeapon`은 꺼내거나 넣는 도중에도 손에 붙은 무기를 반환한다. `GetEquipmentState`로 비무장, 장착 중, 장착 완료, 해제 중을 구분한다. `ActiveSlot`은 손에 든 무기의 슬롯이고 `RequestedSlot`은 다음에 사용할 슬롯이다. 슬롯이 없으면 -1이다.
- 무기 액터는 처음 꺼낼 때 생성한다. 같은 슬롯을 다시 사용해도 탄약과 발사 대기시간을 유지한다. 장착·해제 중에만 이동 갱신 이벤트를 구독한다. 컨트롤러가 바뀌면 즉시 무기를 넣고 캐릭터가 종료되면 보관 중인 무기 액터를 정리한다.
- [OSRifleAnimInstance](../../Source/OutlineSquadron/FPS/Lee_FPS/OSRifleAnimInstance.cpp)는 `ABP_OSStopPostProcess`의 기존 그래프와 DefaultSlot을 먼저 평가한 뒤 양쪽 쇄골부터 손가락까지 휴대 동작을 적용한다. 방향 전환과 하체 움직임은 기존 이동 클립을 유지한다. 정지·회피·웅크리기·슬라이딩은 현재 재생 중인 클립을 기준으로 선택하고 각 휴대 동작을 0.14초 동안 섞는다.
- [bake_rifle.py](bake_rifle.py)는 Lyra의 원본 동작과 소켓을 추가한 Manny·불펍 메시가 준비된 별도 에디터 프로젝트에서 사용한다. `WeaponSocket`과 `LeftHandSocket`에서 양손 위치를 읽고 팔 길이에 맞춰 팔꿈치 각도를 계산해 [Carry](Animations/Combat/Carry)에 13개 클립을 저장한다. 기존 클립은 건너뛴다. 실행 중에는 원본 프로젝트가 필요 없다.
- 소총과 캐릭터 BP에서 새 C++ 클래스를 참조한다. 처음 적용할 때 에디터를 닫은 상태에서 `OutlineSquadronEditor`를 빌드한 뒤 프로젝트를 연다.

### 소켓 조정

스켈레탈 메시 에디터의 스켈레톤 트리에서 해당 메시 소켓을 선택해 상대 위치와 회전을 수정한다. 네 소켓 모두 메시 에셋에 저장한다. [setup_input.py](setup_input.py)는 없는 소켓만 생성하고 기존 소켓의 변환은 유지한다.

| 메시 | 부모 본 | 소켓 | 조정 대상 |
|---|---|---|---|
| [SKM_Manny](Characters/Manny/Meshes/SKM_Manny.uasset) | `hand_r` | `WeaponSocket` | 오른손에 들린 총 전체의 위치와 회전 |
| [불펍 소총](Weapons/Bullpup/mesh/SKEL_assault_rifle_bullpup.uasset) | `root` | `LeftHandSocket` | 앞손잡이를 쥘 때 왼쪽 손목의 위치와 회전 |
| 불펍 소총 | `root` | `MuzzleSocket` | 총구 중심. 메시 좌표 (0, 32.75, 7.37) cm |
| 불펍 소총 | `root` | `ADSSocket` | 가늠자 중앙. 메시 좌표 (0, -6, 15.85) cm |

소총의 루트 본에는 회전이 있어 메시 좌표와 소켓 편집기의 상대 좌표가 다르다. 총구와 조준 소켓의 로컬 +X는 총열 방향이다. `ADSSocket`은 이후 조준 정렬에 사용할 기준점이다.

`OSRifleAnimInstance`는 현재 무기 데이터의 클립으로 블렌딩을 마친 오른손 자세에서 왼손 목표를 계산한다. 장착 진행률 50~70% 구간에 왼팔 Two Bone IK를 서서히 적용하고 해제할 때 역순으로 푼다. 손이 닿지 않는 거리에서는 팔 길이까지만 뻗는다. 왼손 소켓이나 필요한 팔 본이 없으면 기존 휴대 동작을 유지한다.

### 무기 데이터 편집

[UOSWeaponDataAsset](../../Source/OutlineSquadron/FPS/Lee_FPS/OSWeaponDataAsset.h)은 무기 하나의 설정을 담는 `UPrimaryDataAsset`이다. 불펍을 조정할 때는 콘텐츠 브라우저에서 `Lee_FPS/Weapons/Bullpup/DA_OSBullpupRifle`을 연다.

| 항목 | 불펍 설정 |
|---|---|
| Weapon Class, Mesh | `BP_OSBullpupRifle`, `SKEL_assault_rifle_bullpup` |
| Spec → Weapon Id | `wpn_crew_rifle` |
| Spec → Magazine Size, Starting Reserve | 탄창 30발, 시작 예비탄 90발 |
| Spec → Fire Rate RPM, Reload Seconds | 분당 600발, 2.2초 |
| Spec → Damage, Range Cm | 피해량 20, 사거리 15,000 cm |
| Hand Socket, Left Hand Socket, Muzzle Socket | `WeaponSocket`, `LeftHandSocket`, `MuzzleSocket` |
| Draw Seconds, Carry Clips | 0.55초, 상체 클립 13개 |

새 무기는 데이터 에셋을 복제해 고유한 `Spec → Weapon Id`를 부여하고 메시, 클립과 수치를 변경한 뒤 장비 슬롯에 연결한다. 같은 동작을 사용하는 무기는 기존 Weapon Class를 공유할 수 있다. `IsUsable`은 장착 전에 클래스, 메시, 필수 설정과 투사체 방식의 Projectile Class를 확인한다.

무기 BP의 기본 메시 칸은 비워 둔다. `SpawnFromData`가 무기 생성 시 데이터와 메시를 지정한 뒤 블루프린트 구성 스크립트와 BeginPlay를 실행한다. 외형은 데이터 에셋의 Mesh에서 연결된 스켈레탈 메시를 열어 확인한다. [setup_input.py](setup_input.py)는 불펍 에셋을 처음 만들 때만 기본값을 설정한다.

## W02 무기 베이스

[AOSWeaponBase](../../Source/OutlineSquadron/FPS/Lee_FPS/OSWeaponBase.h)는 캐릭터에 장착하는 로컬 무기 액터다. [FOSWeaponSpec](../../Source/OutlineSquadron/FPS/Lee_FPS/OSWeaponTypes.h)에 발사 방식과 수치를 지정한다. Test 캐릭터의 Equipment 첫 슬롯이 이 클래스를 상속한 불펍 소총을 사용한다.

| 용도 | 호출 또는 설정 |
|---|---|
| 장착 | `Equipment`가 `AOSWeaponBase::SpawnFromData`로 무기 액터를 생성한 뒤 `Equip(Character)`를 호출한다. Manny의 `WeaponSocket`을 기본으로 사용하며 무기별 추가 보정은 `GripOffset`으로 지정한다. |
| 외형 | 데이터 에셋의 `Mesh`에 스켈레탈 메시를 지정한다. 총구는 메시의 `MuzzleSocket` 소켓을 사용하며, 소켓이 없으면 메시 로컬 좌표의 `MuzzleOffset`을 사용한다. |
| 사격 | 캐릭터의 Enhanced Input에서 누를 때 `StartFire`, 놓거나 취소할 때 `StopFire`를 한 번씩 호출한다. `WeaponData → Spec → Automatic`이 켜져 있으면 무기가 발사 간격을 관리한다. |
| 재장전 | `StartReload`가 성공하면 연사를 중단한다. 완료 시 탄창에 부족한 만큼만 예비탄에서 옮긴다. `CancelReload`는 탄약을 그대로 둔다. |
| 해제 | `Unequip`은 사격과 재장전을 취소하고 무기를 분리해 숨긴다. 같은 액터를 다시 장착하면 잔탄과 쿨타임이 유지된다. 캐릭터 파괴 후에도 무기를 재사용하려면 미리 해제한다. |

기본 수치는 `wpn_crew_rifle` 초안의 물리 피해 20, 600 RPM, 탄창 30발, 사거리 150 m, 재장전 2.2초다. 예비탄은 90발, 반동은 위로 0.7도와 좌우 최대 0.15도로 설정했다. 무기마다 클래스 기본값을 조정할 수 있다.

- 히트스캔은 현재 카메라 중앙으로 조준점을 정하고 총구부터 `Visibility` 채널로 추적한다. `PelletsPerShot`과 `SpreadHalfAngleDegrees`로 산탄 수와 분산을 지정한다. 탄약 소모와 반동은 발사 한 번에 한 번씩 적용한다.
- 투사체는 `ProjectileClass`에 쿼리 충돌이 가능한 비물리 루트와 `ProjectileMovementComponent`가 필요하다. 속도와 사거리로 최대 비행 시간을 정하고 기존 수명이 더 짧으면 유지한다. 충돌 후 처리와 폭발은 투사체가 담당한다.
- `OnWeaponFired`는 발사 위치, 방향, 각 산탄의 추적 결과 또는 생성한 투사체를 전달한다. `OnWeaponStateChanged`에서 장착 상태와 `MagazineAmmo`, `ReserveAmmo`, `bReloading`을 읽을 수 있다. 명중 결과는 로컬 기록이며 대상의 HP를 변경하지 않는다.

## 재생성

`setup_test.py`는 `setup_input.py`로 컨트롤러의 매핑 관리와 캐릭터의 입력 이벤트를 구성하고 Test 전용 게임 모드에 연결한다. 최초 생성에는 UE 에디터의 BlueprintToolsets 플러그인을 사용한다. 캐릭터를 처음 생성할 때 부모로 `AOSSoldierCharacter`를 지정한다. 기존 `ACharacter` 직계 BP는 같은 에셋에서 부모를 전환하며, 이미 `AOSSoldierCharacter`를 상속하면 전환을 건너뛴다. 다른 커스텀 부모가 설정된 BP는 보호한다. 일반 플레이에는 스크립트 실행이 필요 없다.

`import_fps.py`와 `bake.py`는 GASP의 FootOut 슬라이딩에서 진입 2개, 유지 1개, 복귀 5개를 추출하고 루트 이동을 제거한다. 웅크리기 이동과 자세 전환은 기존 Manny용 클립을 가공하고, 회전과 슬라이딩의 웅크리기 복귀는 GASP에서 리타기팅한다. `bake_in_place`에서 루트 이동과 회전을 제거해 이동 컴포넌트와 메시 회전이 동작에 중복 적용되지 않도록 한다. GASP 착지 시퀀스를 Manny에 리타기팅한 뒤 1.0~2.1초의 구르기 구간을 추출한다. Lyra 대시 3개는 발의 지면 여유만큼 골반과 IK 루트의 상승량을 줄인다. 후방 회피 3개는 GASP의 후방 및 양쪽 측면 점프에서 도약과 착지를 디딤발에 맞춰 합성한다. 30 fps로 만든 1초 클립을 1.6배속으로 재생한다. 각 클립은 6프레임에 도약하고 21프레임에 착지하며, 실제 위치 이동은 CharacterMovement가 담당한다.

Outline Squadron 에디터를 닫고 이 폴더에서 PowerShell로 실행한다. UE_ROOT는 Engine 폴더의 상위 폴더, LYRA_ROOT와 GASP_ROOT는 각각 uproject 파일이 있는 폴더로 설정한다.

~~~powershell
python .\import_fps.py "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$env:LYRA_ROOT" "$env:GASP_ROOT" --check-only
~~~

--check-only는 임시 프로젝트에서 새로 변환하고 검증한 뒤 임시 결과를 정리한다. 최초 설치 때는 이 옵션을 뺀다. 같은 이름의 출력 폴더가 있으면 덮어쓰지 않는다. lyra.txt는 복사 대상 패키지 목록이고 bake.py는 커맨드릿 전용이다. 임시 프로젝트의 경로 변환 설정은 실제 게임에 적용되지 않는다.
