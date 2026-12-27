# Shared (Single Source of Truth)

서버(`Server/`)와 언리얼 클라이언트(`Client/OutlineSquadron/`)가 공유하는 프로토콜 및 마스터 데이터 폴더입니다.

- `Protocol/`: 순수 C++20 공용 패킷 헤더와 커스텀 바이너리 직렬화 (언리얼 매크로 포함 금지)
- `Data/Schemas/`: 마스터 데이터 검증용 JSON Schema(`.schema.json`)
- `Data/Tables/`: LLM 생성 및 자동 검수(`Tools/validate_data.py`)를 통과한 JSON/CSV 마스터 데이터

## 한 프레임 쓰기와 읽기

```cpp
#include "PacketWriter.h"
#include "PacketReader.h"

bool CheckPing()
{
    using namespace OS::Protocol;
    std::array<uint8_t, 8> Storage{};
    PacketWriter Writer(Storage, EPacketId::C2S_Ping);
    if (!Writer.Write(uint32_t{42})) return false;
    const auto Frame = Writer.Finish();
    if (Frame.empty()) return false;

    PacketReader Reader(Frame, EPacketId::C2S_Ping);
    uint32_t Nonce{};
    return Reader.Read(Nonce) && Reader.Finish() && Nonce == 42;
}
```

- Writer는 외부 버퍼를 빌린다. 빈 결과는 실패다. Finish는 한 번만 호출하고 IOCP 송신 완료까지 원본 저장소를 재사용하지 않는다. 쓰기 입력과 출력 버퍼는 겹치지 않게 한다.
- 수신 큐에서 `InspectFrame(Bytes, Direction::ClientToServer, Header)`를 호출한다. 클라이언트는 ServerToClient를 쓴다. Incomplete는 대기, Invalid는 연결 종료, Ready는 첫 Header.Size 바이트만 해당 핸들러로 전달한다. 처리 후 그만큼 소비하고 반복한다.
- Reader는 정확히 한 프레임을 받는다. 임시 객체에 읽고 모든 호출과 Finish가 성공한 뒤에만 반영한다. ReadBytes의 결과는 수신 메모리를 가리키므로 비동기 큐로 넘기기 전에 복사한다.
- Write/Read는 고정 폭 값과 배열, optional, 벡터, Quat에 사용한다. 사용자 구조체는 `bool WriteTo(PacketWriter&) const`와 `bool ReadFrom(PacketReader&)`에서 필드 순서를 정의한다. 문자열과 바이트열에는 바이트 상한, 리스트에는 개수 상한을 넘긴다. ReadList의 마지막 인자는 원소 하나의 최소 전송 크기다. 예를 들어 배치 목록은 `Reader.ReadList(Placements, 512, 20)`으로 읽는다.
- ID별 허용 길이와 방향은 PacketCodec.h의 GetLayout에 있다. 등록과 본문 명세가 모두 있는 11종만 허용한다. 새 ID는 양쪽 정의와 테스트를 함께 갱신한다. 필드 순서와 의미, 세션 권한 검증은 각 메시지 핸들러가 담당한다.
