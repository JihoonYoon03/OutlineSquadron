# Lee_FPS 애니메이션 1차 세트

UE 5.9 콘텐츠 브라우저의 /Game/Lee_FPS에서 사용한다.

- Characters/Manny/Meshes에 SKM_Manny와 SK_Mannequin이 있다.
- Animations/Locomotion에는 Manny로 변환한 GASP 시퀀스 32개가 있다. Walk, Run, Crouch의 방향은 F, FR, RR, BR, B, BL, LL, FL 순이다. RR과 LL이 각각 오른쪽과 왼쪽 이동이다.
- Idle은 서기와 앉기, Crouch는 이동과 자세 전환, Jump는 도약과 낙하 및 착지, Sprint는 전방 질주를 포함한다.
- Animations/Combat에서 Actions는 발사와 일반 및 가산 재장전, Locomotion/Rifle은 견착과 정조준, AimOffsets는 두 자세의 조준 보정과 포즈를 제공한다.

## Test 레벨

콘텐츠 브라우저에서 Test를 열고 Play를 누르면 중앙 PlayerStart에서 Manny를 조종한다. 마우스로 시점을 돌리고 WASD로 이동한다. 양쪽 Shift 중 하나를 누르고 있으면 보행 속도 180 cm/s가 달리기 속도 450 cm/s로 바뀐다. Space로 점프한다. 기존 타일 아래의 Lee_Runway는 달리기를 위한 50 m 사각형 바닥이다.

## 플레이어 컴포넌트 편집

Test의 GameMode Override는 `Blueprints/BP_OSMovementTestGameMode`이고 Default Pawn Class는 `Blueprints/BP_OSPlayerCharacter`다. 플레이어 BP는 엔진의 Character를 직접 상속한다. 레벨에 플레이어를 따로 배치할 필요가 없다.

콘텐츠 브라우저에서 `Lee_FPS/Blueprints/BP_OSPlayerCharacter`를 열고 Components에서 항목을 선택한 뒤 Details에서 값을 변경한다. Compile과 Save로 반영한다. 카메라와 세 기능 컴포넌트는 BP에 직접 추가되어 있다. 입력 처리, 이동과 애니메이션 블렌딩 코드는 `Source/OutlineSquadron/FPS`에 있다.

`setup_test.py`는 에셋 재생성용 UE Python 스크립트다. 현재 BP와 레벨은 이미 저장되어 있어 일반적인 편집이나 플레이에는 실행할 필요가 없다.

| 컴포넌트 | Details 설정 | 기본값 |
|---|---|---|
| CameraArm | Socket Offset Y, Target Arm Length, Target Offset Z | 65, 320, 64 cm |
| PlayerControls | Yaw Sensitivity, Pitch Sensitivity | 1, -2 |
| Locomotion | Walk Speed, Run Speed | 180, 450 cm/s |
| CharacterMovement | Jump Z Velocity, Air Control, Gravity Scale | 1000 cm/s, 0.35, 1.4 |
| MovementAnimation | Idle, Walking, Running, Takeoff, Fall, Landing | GASP 리타기팅 클립 |

걷기와 달리기 배열은 앞에서 시계 방향으로 F, FR, RR, BR, B, BL, LL, FL 순서다. 이동 속도는 Locomotion에서 설정하며 CharacterMovement의 Max Walk Speed는 실행 중 갱신된다.

## 연결 시 주의점

이동 클립은 루트 모션을 유지한다. Test에서는 CharacterMovement가 이동을 담당하고 UOSAnimInstance가 루트 이동을 제외한 포즈를 블렌딩한다. 전환 시간은 FPS/OSAnimInstance.cpp의 TransitionSeconds에서 조절한다. 방향 전환은 0.15초, 걷기와 달리기 전환은 0.22초다. GASP 알림 트랙은 제거했으므로 발소리 등은 별도로 연결한다. Lyra의 피격용 물리 머티리얼은 기본 PhysicalMaterial로 변환되어 Lyra 전용 태그가 없다.

## 재생성

Outline Squadron 에디터를 닫고 이 폴더에서 PowerShell로 실행한다. UE_ROOT는 Engine 폴더의 상위 폴더, LYRA_ROOT와 GASP_ROOT는 각각 uproject 파일이 있는 폴더로 설정한다.

~~~powershell
python .\import_fps.py "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$env:LYRA_ROOT" "$env:GASP_ROOT" --check-only
~~~

--check-only는 임시 프로젝트에서 새로 변환하고 검증한 뒤 임시 결과를 정리한다. 최초 설치 때는 이 옵션을 뺀다. 같은 이름의 출력 폴더가 있으면 덮어쓰지 않는다. lyra.txt는 복사 대상 패키지 목록이고 bake.py는 커맨드릿 전용이다. 임시 프로젝트의 경로 변환 설정은 실제 게임에 적용되지 않는다.
