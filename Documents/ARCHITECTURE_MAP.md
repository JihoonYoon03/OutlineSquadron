# ARCHITECTURE_MAP.md — Outline Squadron 시스템 · 클래스 · 프로토콜 지도

> **목적**: 모든 팀원과 AI 에이전트가 새 세션을 시작할 때 코드 전체를 헤매지 않고 시스템 경계·클래스 이름·패킷 대역·레벨 구성을 즉시 파악할 수 있도록 유지하는 **살아있는 문서**입니다.
> **업데이트 규칙**: 새로운 핵심 클래스, 서브시스템, 패킷 그룹, 레벨을 추가/변경할 때 반드시 이 문서의 상태(`[계획]` → `[구현됨]`)와 경로를 함께 갱신하세요.

---

## 1. 시스템 전체 아키텍처

```text
[Unreal Engine 5.9 Client (C++ 90% + BP 10%)]
   ├── Core / UI / Ship / FPS / AI / World
   └── UNetworkSubsystem (UGameInstanceSubsystem)
           │  TCP/UDP Custom Binary + ByteBuffer (Shared/Protocol/)
           ▼
[Custom C++20 IOCP Server (Server/)]
   ├── Session / Auth / Matchmaking (4인 분대, 48인 12분대)
   ├── BattleRoom (20~30Hz 틱, 함대함 OBB 충돌, 함내 FPS 하이브리드 검증, AOI)
   └── Async DB Worker Pool (IDatabase 추상화: 초기 SQLite/인메모리 → 3개월차 RDBMS/SQLite WAL 확정)
```

---

## 2. 클라이언트 핵심 C++ 클래스 계획 (`Client/OutlineSquadron/Source/OutlineSquadron/`)

### 2.1 Core (`Core/` — 공통)
- `[계획]` `UOSGameInstance` — 전역 상태(계정/세션 정보, 현재 로드아웃/선택 함선, 레벨 전환 관리)
- `[구현됨]` `OSLog.h / .cpp` — 전용 로그 카테고리 (`LogOS`, `LogOSNet`, `LogOSShip`, `LogOSFPS`, `LogOSAI`)
- `[계획]` `UOSMasterDataSubsystem` — `Shared/Data/` JSON/CSV 마스터 데이터 로드 및 캐싱

### 2.2 Network (`Network/` — 서성호)
- `[계획]` `UNetworkSubsystem` (`UGameInstanceSubsystem`) — IOCP 서버 소켓 연결, 비동기 Recv/Send 스레드, `TQueue`로 게임 스레드 디스패치, `SendXXX()` / `OnRecvXXX` 델리게이트 제공
- `[계획]` `UOSInterpolationComponent` — 원격 함선/플레이어/AI 위치·회전 보간 및 Dead Reckoning

### 2.3 Ship (`Ship/` — 윤지훈)
- `[구현됨]` `OSShipTypes.h` — 함선 모듈 카테고리·제조사·규모 Enum 및 `FOSModulePlacement`, `FOSShipBlueprintData`, `FOSShipStats` 구조체
- `[구현됨]` `UOSModuleDataAsset` — 함선 모듈 정적 스펙/비균일 그리드 크기(`GridSize`)/추진 방향/메시·오프셋(`MeshVisualOffset`/`Scale`)/파괴 메시 DataAsset
- `[구현됨]` `AOSModuleActor` — 개별 함선 모듈 (카테고리별 그레이박스 색상, 독립 HP, 부위별 파괴/수리, `OnModuleDestroyed` 델리게이트)
- `[구현됨]` `AOSShipBuilder` — 3D 그리드 스냅 조립기 (겹침·인접성·멀티셀 면 스냅, 격납고 `Y=0` 대칭 미러, 전체 이동·외접 중심 정렬, 100단계 Undo/Redo 히스토리, 전력·질량·6방향 추진력 실시간 계산, JSON 직렬화/역직렬화)
- `[구현됨]` `AOSShipBuilderPawn` / `AOSShipBuilderPlayerController` / `AOSShipBuilderHUD` / `AOSShipBuilderGameMode` — 자유비행 3D 조립기(WASD+마우스, Space/C 상하강, 휠 회전, 휠클릭 모듈 스포이드, `Q` 홀드 2단계 원형 퀵슬롯, `M` 미러, 화살표 이동, `.` 중앙 정렬, `Ctrl+Z/X` 홀드 연속 실행취소/복구, `Del` 삭제 확인창, `E` 인벤토리 훅, GUI 연동용 `OSSaveShip`/`OSLoadShip`)
- `[구현됨]` `OSShipBuilderTest.cpp` — UE Automation 자동화 단위 테스트 5종 (`OutlineSquadron.Ship.*`)
- `[계획]` `AOSSpaceShip` — 6DOF 우주 비행 함선 액터 (모듈 결합, 규모 판정, 충각, 강습 도킹)
- `[계획]` `IOSShipStationInterface` — 함내 상호작용 콘솔 인터페이스 (조타석·포탑·전탐·수리·함재기)
- `[계획]` `AOSFighterPawn` — 원격 조종 함재기 (연료 상한·발진·복귀)
- `[계획]` `AOSShipWindowRig` — 격리 정적 공간(`L_ShipInterior`) 창문용 스카이박스/`SceneCapture` 회전 연동

### 2.4 FPS (`FPS/` — 이성노)
- `[부분 구현]` `/Game/Lee_FPS/Blueprints/BP_OSPlayerCharacter` — 엔진의 `ACharacter`를 직접 상속한다. Manny, CameraArm, Camera, 이동 클립 20개와 아래 세 컴포넌트를 BP에서 구성한다. 원격 플레이어와 전투는 미구현이다.
  - `UOSInputComponent` (PlayerControls) — 로컬 조종 시작·종료에 맞춰 Enhanced Input과 마우스 입력을 연결·해제한다.
  - `UOSLocomotionComponent` (Locomotion) — 걷기·달리기 속도를 관리하고 ACharacter와 CharacterMovement에 이동 및 점프를 전달한다.
  - `UOSAnimationComponent` (MovementAnimation) — 이동 이벤트에서 8방향 걷기·달리기, 대기, 도약, 낙하, 착지 클립을 선택한다.
- `[구현됨]` `/Game/Lee_FPS/Blueprints/BP_OSMovementTestGameMode` — 엔진의 `AGameModeBase`를 직접 상속한다. `/Game/Lee_FPS/Test`의 GameMode Override에 지정되며 Default Pawn Class는 `BP_OSPlayerCharacter`다.
- `[부분 구현]` `UOSAnimInstance` — `FPS/OSAnimInstance.cpp`의 `FOSMovementProxy`가 대기·걷기·달리기·점프·착지 포즈를 블렌딩한다. 이동 방향과 보행 속도가 바뀔 때 이전 주기의 진행 비율을 이어받는다. 무기 IK는 미구현이다.
- `[계획]` `AOSWeaponBase` — 무기 베이스 (화약/에너지 히트스캔·투사체, 반동, 재장전)
- `[계획]` `AOSGadgetBase` — 수류탄(화염/EMP), 배치형 실드
- `[계획]` `UOSHackingComponent` — 함내 콘솔/도어 해킹 상호작용

### 2.5 AI (`AI/` — 이성노)
- `[계획]` `UOSCrewAIComponent` / `AOSCrewAIController` — 빈 함선 역할(조타·포격·수리) 자동 대행 AI 승무원
- `[계획]` `AOSEnemyFPSAIController` — 적 함내 방어군 FPS AI (`Behavior Tree` / `StateTree` + `AIPerception`)
- `[계획]` `AOSEnemyShipAIController` — 적 함선 우주 전투 AI (접근·선회·사격·도주)
- `[계획]` `UOSAnnouncerSubsystem` — 전투/파손/증원 어나운스 알림 시스템

### 2.6 World & UI (`World/`, `UI/` — 윤지훈·이성노)
- `[계획]` `AOSSpaceSectorSpawner` — 서버 항성계 시드 기반 행성·소행성(HISM)·성운·우주정거장·환경 기믹 동적 스폰
- `[계획]` `UOSHUDWidget`, `UOSGalaxyMapWidget`, `UOSCraftWidget`, `UOSTradeWidget`, `UOSLobbyWidget` — `BindWidget` 기반 C++ UI 부모 클래스

---

## 3. 서버 핵심 모듈 계획 (`Server/` — 서성호)

- `[구현됨]` [Core/IOCPServer](../Server/OutlineSquadronServer/src/Core/IOCPServer.cpp) — Completion Port, 워커 스레드 풀, 로컬 `AcceptEx` 접속 대기 및 종료 처리. W01은 수락 후 소켓을 닫으며 세션 풀과 송수신은 후속 작업이다.
- `[계획]` `Session/ClientSession` — 패킷 프레이밍, 직렬화/역직렬화, 하트비트, 상태 머신(`Connected → Lobby → InMatch`)
- `[계획]` `Match/MatchManager` — 4인 분대 매칭, 48인(12분대) 대규모 함대전 매칭 및 함대 배정
- `[계획]` `Room/BattleRoom` — 20~30Hz 게임 틱, 우주 존/함내 존 멀티 존 필터링, AOI(`SpatialGrid`), 업데이트 주기 차등화
- `[계획]` `Combat/SpaceCollision` — 서버 권한 OBB/Sphere 바운딩 볼륨 함대함 충돌 & 모듈 HP 판정
- `[계획]` `Combat/FPSValidator` — 함내 FPS 하이브리드 검증(사거리·쿨타임·잔탄·생존·이동속도 Sanity Check)
- `[계획]` `DB/AsyncDBPool` — 비동기 DB 작업 큐 (계정, 함선 설계도, 인벤토리, 팩션 평판, 거래 Lock 트랜잭션)

---

## 4. 공용 패킷 ID 대역 예약 (`Shared/Protocol/`)

전체 개발 기간의 공통 규칙은 [커스텀 바이너리 직렬화 규격](패킷_직렬화_규격.md), W01~W04의 26종 설계안은 [1차 패킷 명세서](1차_패킷_명세서.md)를 참조한다. 등록된 ID는 [PacketHeader.h](../Shared/Protocol/PacketHeader.h)를 기준으로 한다.

- `[구현됨]` [PacketCodec.h](../Shared/Protocol/PacketCodec.h)의 InspectFrame은 수신 방향과 ID별 길이를 검증한다. [PacketWriter](../Shared/Protocol/PacketWriter.h)와 [PacketReader](../Shared/Protocol/PacketReader.h)는 서버와 UE가 함께 쓰는 C++20 직렬화 계층이다. [사용법](../Shared/README.md)를 참고한다.

| ID 대역 | 카테고리 | 주요 패킷 예시 |
| :--- | :--- | :--- |
| `1000 ~ 1099` | 인증 · 세션 | `C2S_Login`, `S2C_LoginResult`, `C2S_Ping`, `S2C_Pong` |
| `1100 ~ 1199` | 로비 · 분대 · 매칭 | `C2S_SquadCreate`, `C2S_MatchRequest`, `S2C_RoomAssigned` |
| `1200 ~ 1299` | 함선 건조 · 로드아웃 | `C2S_ShipSaveBlueprint`, `S2C_ShipBlueprintSync`, `C2S_LoadoutEquip` |
| `2000 ~ 2199` | 우주 함선 전투 · 동기화 | `C2S_ShipInput`, `S2C_ShipStateSnapshot`, `C2S_ShipFire`, `S2C_ModuleDamaged`, `S2C_DockingStart` |
| `2200 ~ 2399` | 함내 FPS · 스테이션 · AI | `C2S_PlayerMove`, `C2S_FPSHitReport`, `S2C_DamageConfirmed`, `C2S_StationInteract`, `S2C_AIStateSync` |
| `3000 ~ 3199` | 미션 · 팩션 · 제작 · 거래 | `C2S_CraftRequest`, `C2S_TradeBuy`, `S2C_ReputationChanged`, `S2C_MissionResult` |
| `4000 ~ 4099` | 월드 · 항성계 · 48인 함대전 | `S2C_SectorSeed`, `C2S_WarpRequest`, `S2C_FleetBattleStatus` |

---

## 5. 레벨(`.umap`) 소유권 지도 (`Client/OutlineSquadron/Content/Maps/`)

| 레벨 | 용도 | 주 담당 |
| :--- | :--- | :--- |
| `L_Login` | 로그인 및 서버 접속 | 서성호 + 이성노 |
| `L_HangarLobby` | 개인 거점 (Sublevel: `SL_ShipBuilder` / `SL_CraftUI`) | 윤지훈 + 이성노 |
| `L_SpaceMission` | 단일 베이스 우주 전장 (시드 기반 동적 스폰) | 윤지훈 + 이성노 |
| `L_ShipInterior` | 함선 내부 격리 정적 FPS 공간 (방식 B, NavMesh 베이킹) | 이성노 + 윤지훈 |
| `L_FleetBattle` | 최대 48인(12분대) 대규모 함대전 전용 레벨 | 윤지훈 + 서성호 |
| `L_Homeworld` | 팩션 모행성 반오픈월드 (상업·행정·군사 3구역 `Level Instance`) | 이성노 |
| `L_Dev_Yoon` (`Yoon_Ship/Maps/Dev/`) / `Lee_FPS/Test` / `L_Dev_Seo` | 개인 단위 테스트 샌드박스 맵 | 각자 독립 소유 |

---

## 6. 자동화 & 검증 도구 (`Tools/`)

- `[계획]` `Tools/generate_content.py` — LLM API로 팩션/미션/1~5티어 장비·모듈 JSON 생성
- `[구현됨]` `Tools/setup_yoon_ship_assets.py` — UE 5.9 Python 스크립트 (`Shared/Data/Tables/ship_modules.json` → `Yoon_Ship` DataAsset 생성 & `L_Dev_Yoon` 자동 세팅)
- `[구현됨]` `Tools/validate_data.py` — `Shared/Data/Schemas/` 기반 JSON 스키마·밸런스 상한·중복 ID 자동 검수
- `[계획]` `Tools/ue_import_datatables.py` — UE 5.9 Python Editor Script로 검수 완료 CSV/JSON 일괄 임포트
- `[계획]` `Tools/dummy_bot_48/` — 48인 대규모 함대전 부하 검증용 더미 클라이언트 봇
