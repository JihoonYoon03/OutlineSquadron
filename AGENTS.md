# AGENTS.md — Outline Squadron AI 개발 공통 지침

이 문서는 **Outline Squadron** 프로젝트에서 모든 AI 코딩 에이전트(Codex, Claude Code, Antigravity, Cursor 등)와 팀원(윤지훈·이성노·서성호)이 반드시 따라야 하는 **단일 기준 지침서(SSOT)**입니다.

---

## 1. 프로젝트 개요 & 기술 스택

- **장르/목표**: SF 4인 협동 PVE RPG + 최대 48인(12분대) 대규모 함대전 (우주 해적 컨셉)
- **개발 기간**: 2026.12.22 ~ 2027.06.14 (6개월 / 25주 — **2배 압축 개발**: W01~W13 전체 코어 구조 완성 → W14~W21 집중 폴리싱 → W22~W25 최종 QA·시연)
- **클라이언트**: Unreal Engine 5.9 (`Blank C++`, Desktop, Starter Content OFF, Raytracing OFF) · Visual Studio 2026
- **서버**: 자체 제작 **Windows C++20 IOCP 서버** (`Server/`) — 언리얼 기본 네트워킹 미사용
- **콘텐츠 파이프라인**: LLM 기반 JSON/CSV 데이터 대량 생성 + 자동 검수(`Tools/`) · Tripo/Meshy 3D AI · GASP/Lyra/Paragon/Mixamo 애니메이션(UE5 `SK_Mannequin` 통일)
- **상세 문서 참조**:
  - 개발 방향·아키텍처: `Documents/Outline_Squadron_개발방향_기술가이드.md`
  - 25주 상세 일정: `Documents/Outline_Squadron_상세개발일정.md`
  - 클래스/모듈 지도: `Documents/ARCHITECTURE_MAP.md`

---

## 2. 절대 금지 규칙 (NEVER DO)

에이전트는 아래 항목을 **어떠한 경우에도 위반해서는 안 됩니다.**

1. **언리얼 내장 네트워크 Replication / RPC 절대 사용 금지**
   - ❌ `UPROPERTY(Replicated)`, `ReplicatedUsing`, `GetLifetimeReplicatedProps`, `UFUNCTION(Server/Client/NetMulticast)`, `AGameModeBase` 기반 언리얼 데디케이티드 서버 코드 작성 금지.
   - ✅ 모든 네트워크 송수신은 반드시 `Client/OutlineSquadron/Source/OutlineSquadron/Network/`의 `UNetworkSubsystem(UGameInstanceSubsystem)`과 `Shared/` 패킷 정의를 통해서만 수행.
2. **움직이는 우주 함선 내부에 실시간 동적 NavMesh/물리 부착 구현 금지**
   - ❌ 비행 중인 함선 액터 내부에 캐릭터를 물리 부착하거나 동적 NavMesh를 실시간 베이킹하는 방식 금지.
   - ✅ **격리 정적 공간 방식(방식 B)** 준수: 함선 내부 FPS 공간은 고정 격리 좌표(`L_ShipInterior`)에 정적 배치하고, 창문은 `SceneCapture`/미니 스카이박스 회전 연동, 조타/도킹은 좌표·카메라 전환으로 처리.
3. **무분별한 `Tick()` 사용 금지 (48인 대규모 함대전 최적화)**
   - ❌ 모든 액터/컴포넌트/위젯에서 `PrimaryActorTick.bCanEverTick = true` 기본 활성화 금지.
   - ✅ 타이머(`FTimerManager`), 이벤트 델리게이트, 중앙 매니저 일괄 업데이트, `HISM` 인스턴싱, 오브젝트 풀링 우선 사용.
4. **UE 5.9 Experimental 기능을 런타임 게임플레이 코어에 넣지 말 것**
   - `Unreal MCP`, `Unreal Canvas`, `Mass Animation` 등 Experimental 기능은 에디터 제작 보조·프로토타이핑에만 사용. 런타임 핵심 로직(함선·FPS·IOCP)은 검증된 표준 C++ API만 사용.
5. **바이너리 에셋 직접 편집 금지**
   - ❌ `.uasset`, `.umap`, `.fbx` 등 바이너리 파일을 텍스트로 수정 시도하지 말 것.
   - ✅ 에셋 대량 생성·수정이 필요하면 UE 5.9 Python Editor Script(`Tools/`)로 작성해 에디터에서 실행할 수 있게 제공.
6. **시크릿·API 키·개인 경로 하드코딩 금지**
   - ❌ OpenAI/Anthropic/Gemini API 키, DB 비밀번호, 개인 PC 절대경로를 코드에 하드코딩하지 말 것. 환경변수(`.env`) 또는 설정 파일 사용.
7. **`.uproject`의 `EngineAssociation` GUID 임의 변경 금지**
   - ❌ UE 5.9.0은 PC별 `Binary build` GUID로 연결되므로 `Client/OutlineSquadron/OutlineSquadron.uproject`의 `EngineAssociation` 값을 `"5.9"` 등으로 임의 수정하지 말 것.

---

## 3. 모노레포 폴더 구조 및 3인 담당 경계

```text
OutlineSquadron/
├── Client/OutlineSquadron/
│   └── Source/OutlineSquadron/
│       ├── Core/        # GameInstance, 공통 서브시스템, 로그 카테고리 (공통)
│       ├── Network/     # UNetworkSubsystem, 소켓/패킷 핸들러, 보간 (서성호)
│       ├── Ship/        # 함선 조립, 6DOF 비행, 모듈 부위파괴, 함재기, 최적화 (윤지훈)
│       ├── FPS/         # 캐릭터 이동/전투, 무기, 가젯, 해킹 (이성노)
│       ├── AI/          # AI 승무원, 적 함선/함내 AI, 어나운서 (이성노)
│       ├── World/       # 항성계 동적 스폰, 환경 기믹, 모행성 (윤지훈·이성노)
│       └── UI/          # UUserWidget C++ 부모 클래스, HUD, 맵/거래/제작 UI (이성노)
├── Server/              # C++20 IOCP 서버 솔루션 — 세션, 매칭, 48인 룸, AOI, DB (서성호)
├── Shared/              # 공용 패킷 정의(Protocol/) & JSON/CSV 마스터 데이터(Data/) (전원 합의)
├── Tools/               # LLM 콘텐츠 생성/검수 Python 스크립트, 48인 부하 봇 (이성노·서성호)
└── Documents/           # 기획서, 기술 가이드, 상세 일정표, ARCHITECTURE_MAP.md
```

- **경계 존중 원칙**: 작업 요청을 받으면 **요청된 기능의 담당 폴더 범위 안에서만 수정**하고, 타 팀원 담당 폴더나 `Shared/` 공용 정의를 임의로 리팩토링하지 말 것. `Shared/` 수정이 필요하면 변경 내역을 명확히 보고할 것.

---

## 4. 코딩 컨벤션 & LLM 친화적 설계 규칙

### 4.1 Unreal Engine C++ (`Client/`)
- **접두사 통일**: 프로젝트 고유 클래스는 `OS` 접두사 사용 (`AOS...`, `UOS...`, `FOS...`, `IOS...`, `EOS...`).
- **포인터 & 메모리**: UE5 표준 `TObjectPtr<T>` 멤버 포인터 사용, UObject 컨테이너는 `UPROPERTY()`로 GC 보호.
- **로그 카테고리**: `UE_LOG(LogTemp, ...)` 남발 금지 → `Core/OSLog.h`의 전용 카테고리(`LogOS`, `LogOSNet`, `LogOSShip`, `LogOSFPS`, `LogOSAI`) 사용.
- **로직은 C++ 90%, Blueprint는 껍데기만**:
  - 게임플레이 로직은 C++에 구현하고, BP에는 메시/머티리얼/VFX/사운드 에셋 연결(`UDataAsset`)만 둠.
  - UI는 C++ `UUserWidget` 부모 클래스에 `UPROPERTY(meta = (BindWidget))`로 바인딩하고, UMG는 레이아웃만 담당.
- **헤더 의존성 최소화**: 헤더(`.h`)에서는 가급적 전방 선언(`class A...;`)을 사용하고, 실제 `#include`는 `.cpp`에 작성.

### 4.2 커스텀 IOCP 서버 C++ (`Server/`)
- **순수 Modern C++20**: 언리얼 매크로/헤더(`CoreMinimal.h` 등) 절대 포함 금지.
- **비동기 스레드 안전성**: IOCP 워커 스레드에서 DB 쿼리나 파일 I/O로 블로킹 금지(별도 DB 스레드 풀 분리).
- **전투 판정 이원화**:
  - 함대함 우주 전투: 서버 권한 OBB/Sphere 수학 연산 충돌 판정.
  - 함내 FPS 전투: 클라이언트 피격 리포트 + 서버 Sanity Check(사거리·쿨타임·잔탄·생존·최대 이동속도 검증).
- **DB 일관성**: 제작·유저 간 거래·함선 건조 저장은 반드시 DB 트랜잭션 + Lock으로 아이템 복사·경합 방지.

### 4.3 UE 5.9 API 환각 방지 규칙
- UE 5.9는 최신 버전이므로, C++ API 시그니처나 헤더 경로가 불확실하거나 컴파일 에러가 발생하면 **절대 추측으로 반복 수정하지 말고 로컬 UE 5.9 엔진 소스 디렉토리(`Engine/Source/`)에서 실제 헤더를 직접 검색·확인**할 것.

---

## 5. 공용 프로토콜 & 마스터 데이터(SSOT) 작업 절차

1. **작업 시작 전**: `Documents/ARCHITECTURE_MAP.md`와 `Shared/`의 최신 패킷·데이터 정의를 먼저 읽고 기존 네이밍·ID 체계를 따를 것.
2. **새 패킷 추가 시**:
   - ① `Shared/Protocol/` 패킷 ID 및 구조체(`.proto` 또는 `.h`) 먼저 정의
   - ② `Server/` 송수신 핸들러 반영
   - ③ `Client/OutlineSquadron/Source/OutlineSquadron/Network/` (`UNetworkSubsystem` 및 Delegate) 반영
3. **LLM 콘텐츠 데이터 추가/수정 시**:
   - `Shared/Data/Schemas/`의 JSON Schema를 준수하고, `Tools/`의 자동 검수 스크립트를 통과한 데이터만 반영.
4. **구조 변경 후**: 신규 핵심 클래스·서브시스템·패킷 그룹을 추가했다면 `Documents/ARCHITECTURE_MAP.md`도 함께 업데이트.

---

## 6. 빌드 & 검증 명령어

코드를 작성·수정한 뒤에는 **반드시 아래 CLI 빌드로 0 Error를 확인**한 후 완료를 보고하세요. (에디터가 켜져 있는 상태에서 `.h` 변경 시 Live Coding 금지 → 에디터 종료 후 빌드)

- **Unreal Client C++ 빌드** *(로컬 UE 설치 경로에 맞게 조정)*:
  ```powershell
  "C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" OutlineSquadronEditor Win64 Development -Project="c:\Users\wlgns\Documents\Github\OutlineSquadron\Client\OutlineSquadron\OutlineSquadron.uproject" -WaitMutex -FromMsBuild
  ```
- **C++ IOCP Server 빌드**:
  ```powershell
  msbuild Server\OutlineSquadronServer.sln /p:Configuration=Debug /p:Platform=x64
  ```
- **UE 자동화 테스트 실행 (`Ship/` 예시)**:
  ```powershell
  "C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "c:\Users\wlgns\Documents\Github\OutlineSquadron\Client\OutlineSquadron\OutlineSquadron.uproject" -ExecCmds="Automation RunTests OutlineSquadron.Ship; Quit" -NullRHI -NoSound -Unattended -NoSplash -stdout -FullStdOutLogOutput
  ```
- **LLM 마스터 데이터 검증**:
  ```powershell
  python Tools\validate_data.py
  ```

---

## 7. 작업 단위 & Git 규칙

- **Small PR / 1기능 1커밋**: 거대한 시스템을 한 번에 생성하지 말고, *"설계/인터페이스 → 코어 구현 → 빌드 확인 → 단위 테스트"* 단위로 쪼개어 진행.
- **레벨(`.umap`) 충돌 방지**: 평소 기능 개발 및 테스트는 반드시 개인 테스트 맵(`L_Dev_Yoon`, `L_Dev_Lee`, `L_Dev_Seo`)에서 수행.
- **브랜치 전략**: `main`(마일스톤 릴리즈) ← `dev`(**매주 월요일·목요일 주 2회 통합**) ← `feat/<이니셜>-<기능>` (또는 `<이니셜>_Dev_<기능>`).
- **커밋 메시지 형식**: `feat:`, `fix:`, `refactor:`, `chore:`, `docs:`, `perf:` 접두사 + **한국어 설명** 사용.
