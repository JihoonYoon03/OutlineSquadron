# CLAUDE.md — Outline Squadron

이 프로젝트의 모든 아키텍처·코딩 컨벤션·금지 규칙·빌드 명령어는 루트의 **`AGENTS.md`**를 단일 기준(SSOT)으로 따릅니다.

> **필수**: 모든 작업을 시작하기 전에 먼저 `AGENTS.md`와 `Documents/ARCHITECTURE_MAP.md`를 읽으세요.

## 핵심 리마인더 (항상 준수)
1. **UE 기본 Replication / RPC 절대 금지** — 모든 멀티플레이 통신은 자체 C++ IOCP 서버(`Server/`) + `UNetworkSubsystem` + `Shared/` 패킷 정의만 사용합니다.
2. **함선 내부 FPS는 격리 정적 공간(방식 B: `L_ShipInterior`)** — 움직이는 함선 위 동적 NavMesh/물리 부착 구현 금지.
3. **로직은 C++ 90% 이상 (`OS` 접두사)** — Blueprint는 에셋 연결(`UDataAsset`)과 UMG 레이아웃(`BindWidget`) 껍데기만 사용합니다.
4. **UE 5.9 API 환각 금지** — 컴파일 에러나 시그니처가 불확실하면 추측하지 말고 로컬 UE 5.9 `Engine/Source/` 헤더를 직접 확인하세요.
5. **빌드 검증 필수** — 코드 수정 후 반드시 `AGENTS.md`의 CLI 빌드 명령어로 0 Error를 확인한 뒤 완료 보고하세요.
6. **담당 폴더 경계 준수** — 요청된 작업 범위를 벗어난 타 팀원 영역이나 `Shared/` 공용 정의를 임의로 변경하지 마세요.
