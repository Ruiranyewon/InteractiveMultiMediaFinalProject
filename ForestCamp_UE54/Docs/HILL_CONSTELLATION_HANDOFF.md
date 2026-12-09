# Hill 별자리 데이터 인계 · 2026-12-09

Hill 하늘 관측 화면에 기본 샘플과 수신한 방문자 별자리를 표시하는 UE 측 구현입니다. 새 웹사이트·손으로 그리는 편집기·우편함은 포함하지 않습니다. 실제 QR 사이트, TouchDesigner 전달 코드, 전시 네트워크가 제공되지 않았으므로 **휴대폰 제출부터 UE 표시까지의 실제 연동 완료를 의미하지 않습니다.**

## 화면과 공통 시간

- `Sky` 상태에서만 별을 표시합니다. Entry/Deck/Base/Lake에는 표시하지 않습니다.
- `sample.summer_triangle`은 여름대삼각을 참고한 자작 3점·3선 샘플입니다. 천문 좌표·특정 날짜/지역의 실제 하늘 재현이 아닙니다.
- 샘플 1개와 **최근 수신한 방문자 작품 최대 4개**를 표시합니다. 나머지는 삭제하지 않고 보관합니다.
- 고정 seed `20261209`로 배경 별 후보 **600개**를 한 번 생성합니다. 화면 밖과 복귀 영역 주변의 별은 그리지 않으므로 실제 표시 수는 해상도·회전각에 따라 달라집니다. 크기와 밝기를 달리한 둥근 별점이며 약한 반짝임은 밝기에만 적용합니다.
- **배경 별·기본 샘플·표시 중인 방문자 작품 전체**가 기존 전시 시계에 따라 북극성 주위를 같은 각도로 회전합니다. 가상 1시간당 15°이며, 22:00→익일 02:00/실제 8시간 동안 총 60°입니다. Hill 입장·관측 전환은 시계를 시작하거나 초기화하지 않습니다.
- 방문자 작품은 정사각형 기준 영역에 배치한 뒤 픽셀 공간에서 회전하여 형태와 선 길이를 유지합니다. **북극성(POLARIS)과 왼쪽 위 붉은 6개 별의 `BACK TO DECK` 화살표는 화면에 고정**됩니다. 복귀 영역과 겹치는 별·연결선은 표시하지 않습니다.
- Canvas 삼각형을 모아 점·선을 표시합니다. 별별 Actor, 광원, 콜리전, 별도 Tick은 만들지 않습니다. 표시 작품은 샘플 1개+방문자 최대 4개이며 실제 GPU 성능·목표 FPS는 별도 측정 대상입니다.
- Sky 배경은 불투명하게 전체 화면을 덮습니다. 기본 설정에서는 Sky 동안 가려진 3D 월드 렌더링을 생략하고 복귀 시 이전 렌더 상태를 복원합니다. 월드·전시 시계를 일시 정지하거나 원본 메시를 지우는 방식은 아닙니다. 옵션과 검증 상태는 [하늘 수정 기록](HILL_SKY_REVISION_2026-12-09.md)을 참고합니다.

## 수신 규격

기존 Director의 OSC 수신기에 다음 메시지를 보냅니다.

| 항목 | 값 |
|---|---|
| OSC 주소 | `/forestcamp/constellation` |
| 인자 | JSON 문자열 1개, OSC string 자료형 |
| 기본 수신 | 기존 `OSCListenAddress` / `OSCPort` 사용, 기본 `127.0.0.1:9000` |
| 활성화 | `bReceiveConstellationsOSC`; 손 마우스/OSC 모드와 독립 |
| 처리 API | `UFCHillConstellations::ReceiveConstellationJson(Json, Reason)` |

Base/Lake/Hill 중 어느 레벨에서 받아도 같은 GameInstance 저장소에 보관합니다. 레벨 로딩 중 UDP 패킷 전달을 보장하는 전송 큐나 원격 ACK는 구현하지 않았습니다. 송신 측 재시도에는 **같은 작품 ID**를 사용하면 중복 생성을 방지할 수 있습니다. 실제 수신 확인 프로토콜은 사이트 담당자와 추가 연결해야 합니다.

```json
{
  "schemaVersion": 1,
  "id": "visitor-001",
  "points": [[0.1, 0.2], [0.45, 0.1], [0.8, 0.7], [0.2, 0.9]],
  "edges": [[0, 1], [1, 2], [2, 3]],
  "color": [0.6, 0.8, 1.0, 1.0],
  "createdAt": "2026-12-09T12:00:00Z"
}
```

- `schemaVersion`: 숫자 `1`.
- `id`: 영문 대소문자·숫자·`.`·`_`·`-`, 1~64자. 대소문자를 구분합니다. `sample.` 접두사는 시스템 샘플용으로 예약합니다. 사용자 이름이나 이메일 대신 임의 작품 ID를 사용합니다.
- `points`: 2~32개의 `[x,y]`. 각 좌표는 유한한 숫자이며 0~1입니다. 왼쪽 위가 `[0,0]`, 오른쪽 아래가 `[1,1]`입니다. UE 월드 좌표나 화면 픽셀 좌표를 보내지 않습니다.
- `edges`: 1~48개의 `[시작점인덱스,끝점인덱스]`. 0부터 세며 존재하는 점을 가리켜야 합니다. 자기 자신 연결, 중복·역순 중복, 소수 인덱스는 거부합니다.
- `color`: `[r,g,b]` 또는 `[r,g,b,a]`, 각 0~1. RGB만 보내면 alpha=1이고, alpha는 최소 0.25입니다.
- `createdAt`: `Z`로 끝나는 유효한 UTC ISO-8601 시각. 전시 시간 제어에는 사용하지 않습니다.
- JSON 최대 16 KiB. 위에 정의한 필드 외의 값은 거부합니다. NaN/무한값, 범위 초과, 잘못된 자료형은 보정해 사용하지 않고 거부합니다.

**방문 로그·방명록은 이 schema의 범위 밖입니다.** 별자리 JSON에 방문자 이름·연락처·메모를 임의로 붙이지 않습니다. 방문 로그의 수집·저장·UE 표현은 민지님 사이트의 실제 형식을 받은 뒤 별도 규격으로 연결해야 합니다. 우편함 인터랙션을 이 규격에 포함했다고 간주하지 않습니다.

## 중복·저장·한도

| 결과 | 의미 |
|---|---|
| `Accepted` | 검증과 로컬 저장 성공 후 메모리에 추가 |
| `Duplicate` | 이미 존재하는 ID. 최초 작품을 유지하며 새 내용으로 덮어쓰지 않음 |
| `Rejected` | 형식·범위·한도 위반. 기존 작품 그대로 유지 |
| `PersistenceFailed` | 파일 저장 불가. 새 작품을 접수 완료로 처리하지 않음 |

방문자 작품은 최대 **32개**를 저장합니다. 한도에 도달하면 새 ID를 거부하며 오래된 작품을 자동 삭제하지 않습니다. 같은 ID 재시도는 한도가 찼어도 `Duplicate`입니다. 수정된 새 작품은 새 ID가 필요합니다.

파일은 UE `FPlatformProcess::UserSettingsDir()` 아래 `ForestCamp/Constellations/constellations_v1.json`에 저장합니다. ID나 송신 JSON으로 파일 경로를 지정할 수 없습니다. 파일별 상한은 512 KiB이며, 본 파일·직전 정상 버전 `.bak`·작성 중 `.pending` 세 이름만 사용합니다. 새 작품 수신 때만 저장을 시도하며 레벨 이동·매 프레임에는 쓰지 않습니다. 새 파일과 백업을 검증한 뒤 본 파일을 교체하고, 실패하면 이전 내용을 즉시 복원합니다. 복원 쓰기까지 실패해도 검증된 백업은 남습니다.

앱 시작 시 본 파일이 없거나 유효하지 않으면 정상 `.bak`에서 직전 버전을 복원합니다. 본 파일과 백업이 모두 유효하지 않으면 두 파일을 건드리지 않고 추가 저장을 막습니다. 백업 복원은 최신 손상 버전의 모든 작품까지 보장하지 않습니다. 전시 기록을 비워야 한다면 앱을 종료한 상태에서 본 파일·백업·pending을 함께 별도 보관한 뒤 새 세션을 시작합니다. 실행 중 파일을 지우거나 여러 전시 프로세스로 같은 저장 파일을 동시에 사용하지 않습니다.

## 개발·검증 연결

```cpp
auto* Store = GetGameInstance()->GetSubsystem<UFCHillConstellations>();
FString Reason;
EFCConstellationResult Result = Store->ReceiveConstellationJson(Json, Reason);
```

`GetConstellations()`의 index 0은 항상 샘플(`bSample=true`)입니다. 나머지는 수신 순서이며 `.Id`가 작품 식별자입니다. `GetUserCount()`는 샘플을 제외합니다. HUD는 Sky에서 `DrawHillConstellationSky(HUD, Canvas, Store, Clock->GetVirtualHour(), PolarisNormalized, FixedReturnRect)`를 호출합니다. `GetHillSkyRotationRadians()`와 `ProjectHillSkyPoint()`가 공통 회전각·픽셀 투영을 제공합니다. JSON의 원본 `points`를 프레임마다 수정하거나 저장하지 않습니다.

`RunForestCampConstellationSelfTests()`는 별도 임시 저장소에서 JSON 검증, 경계값, 중복, 저장·복원, 손상 파일 보존, 디스크 실패, 32작품 한도를 검사합니다. `ForestCampHillTest`가 이 함수를 호출하고, 실제 UDP 수신·레벨 왕복 보존은 Hill 통합 검사에서 확인합니다. 결과는 `Saved/ForestCamp/constellation_selftest.json`입니다.

`-ForestCampHillTest`와 `-ForestCampConstellationTest`에서는 실제 전시 기록 대신 `Saved/ForestCamp/ConstellationAutomation/`의 별도 GUID 파일을 사용합니다. `-ForestCampConstellationTest`를 `-game` 실행에 지정하면 Base 등 기존 레벨에서도 독립 검사를 자동 실행하고 성공 시 종료코드 0, 실패 시 1로 종료합니다. 이 독립 실행 플래그는 다른 장시간 통합 검사와 함께 지정하지 않습니다.

관련 파일: `Public/ForestCampConstellations.h`, `Private/ForestCampConstellations.cpp`, `Private/ForestCampConstellationTest.cpp`. `ForestCampInteraction.Build.cs`에는 엔진 기본 `Json` 모듈만 추가합니다. 추가 유료 플러그인·외부 에셋·사이트는 사용하지 않습니다.
