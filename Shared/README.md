# Shared (Single Source of Truth)

서버(`Server/`)와 언리얼 클라이언트(`Client/OutlineSquadron/`)가 공유하는 프로토콜 및 마스터 데이터 폴더입니다.

- `Protocol/`: 순수 C++20 공용 패킷 헤더(`.h`) 또는 `.proto` 정의 (언리얼 매크로 포함 금지)
- `Data/Schemas/`: 마스터 데이터 검증용 JSON Schema(`.schema.json`)
- `Data/Tables/`: LLM 생성 및 자동 검수(`Tools/validate_data.py`)를 통과한 JSON/CSV 마스터 데이터
