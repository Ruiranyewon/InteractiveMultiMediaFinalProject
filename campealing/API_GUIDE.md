# COMPEALING - Star API Guide

## 1. API 주소

Production:
https://campealing-gucz.vercel.app/api/stars

## 2. 요청 방식

- Method: GET
- Response: JSON
- 인증: 별도 인증 없음

## 3. 데이터 구조

각 별은 다음 정보를 포함한다.

| 필드 | 타입 | 설명 |
|---|---|---|
| id | string | 별 고유 ID |
| star_name | string | 별 이름 |
| x | number | 가로 위치 (0~100) |
| y | number | 세로 위치 (0~100) |
| color | string | 별 색상 (HEX) |
| size | number | 별 크기 |
| message | string \| null | 별에게 남기는 한마디 (최대 50자) |
| created_at | string | 생성 시간 |

## 4. 응답 예시

[
  {
    "id": "example-id",
    "star_name": "모닥",
    "x": 35.18,
    "y": 78.90,
    "color": "#D6C5FF",
    "size": 4,
    "message": "오늘 밤의 작은 빛",
    "created_at": "2026-12-04T06:33:08.505151+00:00"
  }
]

## 5. Unreal Engine 연동 방향

1. API 주소에 GET 요청을 보낸다.
2. JSON 응답을 받아온다.
3. 각 별의 데이터를 읽는다.
4. x, y 좌표를 가상 밤하늘 공간에 맞게 변환한다.
5. color와 size를 반영해 별을 생성한다.

## 6. 주의사항

- x, y는 0~100 범위의 상대 좌표다.
- 실제 언리얼 공간 좌표로 변환하는 과정이 필요하다.
- API는 현재 등록된 별 데이터를 읽기 전용으로 제공한다.
- 별 데이터가 추가되면 API 응답에도 반영된다.
- Unreal Hill은 이 주소를 5초마다 읽어 Sky 화면에 별을 띄운다. 연동 규칙: `ForestCamp_UE54/Docs/WEB_STAR_BRIDGE_2026-12-10.md`.
