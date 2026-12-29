# Lee_FPS 캐릭터와 애니메이션

UE 5.9 콘텐츠 브라우저의 /Game/Lee_FPS에서 사용한다.

- Characters/Manny/Meshes에 SKM_Manny와 SK_Mannequin이 있다.
- Animations/Locomotion에는 Manny로 변환한 GASP 시퀀스 64개가 있다. 기존 이동 동작 32개와 Stop 폴더의 걷기·달리기 정지 동작 32개로 구성된다. RR과 LL이 각각 오른쪽과 왼쪽 이동이다.
- Idle은 서기와 앉기, Crouch는 이동과 자세 전환, Jump는 도약과 낙하 및 착지, Sprint는 전방 질주를 포함한다.
- Animations/Combat에서 Actions는 발사와 일반 및 가산 재장전, Locomotion/Rifle은 견착과 정조준, AimOffsets는 두 자세의 조준 보정과 포즈를 제공한다.

## Test 레벨

콘텐츠 브라우저에서 Test를 열고 Play를 누르면 중앙 PlayerStart에서 Manny를 조종한다. 마우스로 시점을 돌리고 WASD로 이동한다. 양쪽 Shift 중 하나를 누르고 있으면 보행 속도 180 cm/s가 달리기 속도 450 cm/s로 바뀐다. Space로 점프한다. 기존 타일 아래의 Lee_Runway는 달리기를 위한 50 m 사각형 바닥이다.

## Enhanced Input

Test의 GameMode Override는 `Blueprints/BP_OSMovementTestGameMode`다. 이 게임 모드에서 Player Controller Class는 `BP_OSPlayerController`, Default Pawn Class는 `BP_OSPlayerCharacter`로 지정했다. 레벨에 플레이어를 따로 배치할 필요가 없다.

키와 마우스 감도는 `Input/IMC_Player`의 Default Key Mappings에서 편집한다. 입력 액션은 `Input/Actions`에 있다.

| 블루프린트 | 역할 |
|---|---|
| BP_OSPlayerController | 로컬 플레이어의 Enhanced Input 서브시스템에 캐릭터용 매핑을 등록하고 해제한다. |
| BP_OSPlayerCharacter | Event Graph에서 아래 네 가지 입력 액션을 직접 받아 이동, 시점 회전, 점프와 달리기를 처리한다. |

| 액션 | 기본 키 | 처리 방식 |
|---|---|---|
| IA_Move | W, A, S, D | X는 좌우, Y는 전후다. 같은 축의 반대 키는 서로 상쇄된다. |
| IA_Look | Mouse XY 2D-Axis | Modifiers → Scalar의 X가 좌우 배율(1), Y가 상하 배율(-2)이다. Y의 부호로 상하 반전을 조절한다. |
| IA_Jump | Space Bar | 누르면 Jump, 놓거나 취소하면 Stop Jumping을 호출한다. |
| IA_Run | Left Shift, Right Shift | 누르면 직전 걷기 속도를 저장하고, 놓거나 취소하면 저장한 값으로 복귀한다. |

캐릭터용 매핑은 `BP_OSPlayerController → Class Defaults → Player Input → Mapping Context`에서 지정한다. 기본값은 `IMC_Player`다. 컨트롤러는 BeginPlay와 OnPossessedPawnChanged에서 `RefreshPlayerMapping`을 호출한다. 이전에 등록한 매핑만 제거하고, 현재 조종 대상이 Character이면 지정한 매핑을 우선순위 0으로 등록한다. EndPlay에서도 해당 매핑만 해제한다.

캐릭터는 Shift나 Space 입력이 끝나거나 취소될 때 걷기 속도를 복원하거나 점프 입력을 해제한다. 컨트롤러가 바뀌거나 플레이가 끝날 때 두 상태를 모두 초기화한다.

## 플레이어 설정

콘텐츠 브라우저에서 `Lee_FPS/Blueprints/BP_OSPlayerCharacter`를 열고 Components 또는 Class Defaults에서 값을 변경한다. Compile과 Save로 반영한다.

| 위치 | Details 설정 | 기본값 |
|---|---|---|
| CameraArm | Socket Offset Y, Target Arm Length, Target Offset Z | 65, 320, 64 cm |
| Locomotion | Walk Speed | 180 cm/s |
| Class Defaults → Player Input | Run Speed | 450 cm/s |
| CharacterMovement | Jump Z Velocity, Air Control, Gravity Scale | 1000 cm/s, 0.35, 1.4 |
| CharacterMovement | Use Separate Braking Friction, Braking Friction, Braking Deceleration Walking | 켬, 0, 1420 cm/s² |
| MovementAnimation | Idle, Walking, Running, Takeoff, Fall, Landing | GASP 리타기팅 클립 |

걷기와 달리기 배열은 앞에서 시계 방향으로 F, FR, RR, BR, B, BL, LL, FL 순서다. Shift로 적용하는 속도는 BP의 Run Speed에서 바꾼다. Locomotion의 Run Speed는 기존 C++ 애니메이션의 걷기·달리기 구분에 쓰인다.

## 8방향 정지

`BP_OSPlayerCharacter`의 `HandleGroundStop`은 지상 이동 입력이 끝날 때 감속 직전의 수평 속도와 방향을 사용한다. 80 cm/s 이하는 짧은 입력으로 간주해 정지 클립을 생략한다. 210 cm/s를 초과하면 달리기 정지를 선택한다. 같은 방향의 두 동작 중 현재 양발의 상대 위치에 가까운 동작을 재생한다.

- Class Defaults의 Stopping 배열은 걷기 16개, 달리기 16개 순서다. 각 방향에서 Lfoot, Rfoot 순으로 두 칸을 사용한다. StopClips, StopStarts, StopFeet, StopExits의 같은 인덱스가 한 동작에 해당한다.
- StopStarts는 원본 루트 궤적에서 걷기 10.5 cm, 달리기 67 cm가 남은 시점이다. StopFeet는 그때 메시 공간의 왼발 위치에서 오른발 위치를 뺀 벡터다. StopExits는 클립 끝에서 역산한 블렌딩 시작 시간이다.
- `ABP_OSStopPostProcess`의 DefaultSlot에서 0.09초에 걸쳐 정지 포즈를 섞고 0.18초에 걸쳐 대기로 돌아온다. 이동을 재개하거나 공중에 뜨면 0.10초에 걸쳐 정지 동작을 해제한다. 정지 클립의 루트를 고정하고 CharacterMovement에서 감속과 실제 이동을 처리한다.

## 연결 시 주의점

걷기와 달리기 반복 클립은 루트 모션을 유지한다. Test에서는 CharacterMovement가 이동을 담당하고 UOSAnimInstance가 루트 이동을 제외한 포즈를 블렌딩한다. 전환 시간은 FPS/OSAnimInstance.cpp의 TransitionSeconds에서 조절한다. 방향 전환은 0.15초, 걷기와 달리기 전환은 0.22초다. GASP 알림 트랙은 제거했으므로 발소리 등은 별도로 연결한다. Lyra의 피격용 물리 머티리얼은 기본 PhysicalMaterial로 변환되어 Lyra 전용 태그가 없다.

## 재생성

`setup_test.py`는 `setup_input.py`로 컨트롤러의 매핑 관리와 캐릭터의 입력 이벤트를 구성하고 Test 전용 게임 모드에 연결한다. 최초 생성에는 UE 에디터의 BlueprintToolsets 플러그인을 사용한다. 이미 연결된 BP는 다시 작성하지 않는다. 일반 플레이에는 스크립트 실행이 필요 없다.

Outline Squadron 에디터를 닫고 이 폴더에서 PowerShell로 실행한다. UE_ROOT는 Engine 폴더의 상위 폴더, LYRA_ROOT와 GASP_ROOT는 각각 uproject 파일이 있는 폴더로 설정한다.

~~~powershell
python .\import_fps.py "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$env:LYRA_ROOT" "$env:GASP_ROOT" --check-only
~~~

--check-only는 임시 프로젝트에서 새로 변환하고 검증한 뒤 임시 결과를 정리한다. 최초 설치 때는 이 옵션을 뺀다. 같은 이름의 출력 폴더가 있으면 덮어쓰지 않는다. lyra.txt는 복사 대상 패키지 목록이고 bake.py는 커맨드릿 전용이다. 임시 프로젝트의 경로 변환 설정은 실제 게임에 적용되지 않는다.
