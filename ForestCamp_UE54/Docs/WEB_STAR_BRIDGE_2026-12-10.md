# 웹 별 → Hill 밤하늘 연동 (2026-12-10, 브랜치 `Hill-interaction`)

QR로 접속한 campealing 웹(`campealing/`, Next.js + Supabase)에서 관객이 만든 별을 Hill의 망원경 → 밤하늘(Sky) 화면에 띄운다. 별을 손으로 0.9초 잡고 있으면 그 별의 이름과 메모가 45초 동안 보였다가 사라진다.

## 1. 연결 방식 (브리지)

```text
관객 휴대폰 ──QR──▶ campealing 웹 ──insert──▶ Supabase `stars`
                                                  │
UE (모든 레벨의 Director가 같은 설정 전달) ──GET 5초마다──▶ 웹 /api/stars
```

- UE가 웹의 `GET /api/stars`를 직접 주기적으로 읽는다(UE `HTTP` 모듈). TouchDesigner 중계나 Supabase 키가 UE에 필요 없다.
- 응답 배열은 **전체 스냅샷**이다. DB에서 지운 별은 다음 폴링에서 하늘에서도 사라진다. 응답 실패/오류/깨진 JSON은 이미 보이는 별을 지우지 않는다.
- 마지막 정상 응답은 `UserSettingsDir/ForestCamp/VisitorStars/visitor_stars_cache_v1.json`에 저장돼, 시작 시 인터넷이 잠깐 끊겨도 직전 별을 보여 준다(자동 테스트 실행 중에는 읽지도 쓰지도 않음).
- 선택 사항: TouchDesigner 등에서 OSC `/forestcamp/star`(포트 9000, string 인자 1개)로 같은 형식의 JSON(별 1개 또는 배열)을 보내면 추가/수정된다. 기존 별자리 `/forestcamp/constellation`은 그대로다.

## 2. 데이터 계약 (`GET /api/stars` 응답 배열의 원소)

| 필드 | 형식 | UE 처리 |
|---|---|---|
| `id` | string (Supabase UUID), 1~64자 `[A-Za-z0-9._-]` | 중복 방지 키. 숫자 id도 허용 |
| `star_name` | string | 앞뒤 공백·제어문자 제거, 40자 제한. 비어 있으면 그 별만 건너뜀 |
| `message` | string 또는 null | 메모. 200자 제한(웹은 50자). null이면 이름만 표시 |
| `x`, `y` | number 0~100 (웹 캔버스 %) | (50,50)=캔버스 중앙 → **북극성**. 범위 밖이면 그 별만 건너뜀 |
| `color` | `#RRGGBB` (또는 `#RGB`) | sRGB → UE 선형 색. 잘못되면 아이스 블루 `#B9D9FF` |
| `size` | number (웹 슬라이더 3~9) | 별 크기 (3 → 작게, 9 → 북극성보다 약간 크게) |
| `created_at` | string | 정렬은 웹 응답 순서(오름차순)를 따름. 최신 별이 우선 표시 |

웹 변경: `campealing/app/api/stars/route.ts`가 이제 `message`도 select하고 `Cache-Control: no-store`를 붙인다. (웹 페이지는 이미 `message` 컬럼에 저장하고 있었다.)

## 3. 하늘 배치 규칙

- 오프셋 = ((x−50)/50 × `VisitorStarWebAspect`, (y−50)/50) × `VisitorStarSkyRadius` × 화면 짧은 변.
  웹 위쪽이 화면 위쪽, 웹 오른쪽이 화면 오른쪽이다.
- 회전: 기존 하늘과 **같은 전시 시계·같은 북극성**으로 회전한다(`GetHillSkyRotationRadians`, 22:00=0°, 1시간당 15°). 자동 테스트가 기존 `ProjectHillSkyPoint`와 좌표가 일치함을 검사한다.
- 좌상단 **붉은 복귀 별자리는 고정**이며, 그 영역에 들어간 방문자 별은 그리지도 선택하지도 않는다(복귀 선택이 항상 우선).
- 화면에는 최신 `MaxVisibleVisitorStars`(기본 120)개만 그린다. 저장은 최대 500개.

## 4. 선택과 글 표시

- 기존 Hill 선택 규칙 그대로: 손 조준 → 별 주변 은은한 빛(별 색) → 같은 손으로 0.9초(`HillHoldSeconds`) 오므림 유지 → 게이지 → 실행.
- 실행하면 별 옆에 카드(이름=별 색, 메모=흰색, 하단에 남은 시간 선)가 **45초**(`VisitorStarMessageSeconds`) 보인 뒤 사라진다. 처음 0.5초 페이드인, 마지막 1.5초 페이드아웃.
- 다른 별을 고르면 카드가 바뀌고, 같은 별을 다시 고르면 45초가 다시 시작된다.
- 선택 직후에는 다른 전환과 같이 **손을 한 번 펴야** 다음 선택이 된다. 홀드 중 손을 펴면 취소된다.
- Sky를 떠나면(붉은 화살표, E, R, 레벨 이동) 카드는 즉시 사라진다. 별 자체는 GameInstance에 남는다(다음 관람객 초기화와 무관).
- 마우스(LMB)와 웹캠 OSC 손 입력이 같은 경로를 쓴다.

## 5. 운영자 조정값 (L_Hill 등 Director → Details → `Hill|VisitorStars`)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bPollVisitorStars` | true | 웹 폴링 켜기 |
| `VisitorStarFeedUrl` | `https://campealing-gucz.vercel.app/api/stars` | Vercel 배포 사이트 기준(QR 사이트와 같은 Supabase 데이터). 로컬 웹(`npm run dev`, `.env.local` 필요)을 쓰면 `http://127.0.0.1:3000/api/stars`로 바꾸거나 `-ForestCampStarFeed=<url>`로 실행 |
| `VisitorStarPollSeconds` | 5 | 폴링 주기(초) |
| `VisitorStarSkyRadius` | 0.42 | 북극성→웹 캔버스 위/아래 끝 거리(화면 짧은 변 비율) |
| `VisitorStarWebAspect` | 1.15 | 웹 캔버스 가로/세로 비(휴대폰 기준) |
| `VisitorStarSizeScale` | 1.0 | 방문자 별 전체 크기 배율 |
| `VisitorStarPickRadius` | 0.035 | 손 선택 반경(화면 짧은 변 비율) |
| `VisitorStarMessageSeconds` | 45 | 글 표시 시간 |
| `MaxVisibleVisitorStars` | 120 | 동시에 그리는 최대 수 |

명령줄 `-ForestCampStarFeed=<url>`은 맵 값을 덮어쓰고, `-ForestCampStarFeed=off`는 폴링을 끈다. Sky 화면 운영자 패널 아래 줄에 `WEB STARS n | 시각 OK/HTTP 오류/offline` 상태가 표시된다.

## 6. 검증 (2026-12-10, macOS, UE 5.4, 1280×720)

- 빌드: `source/hill_ui_20261210/build_plugin.py actual` 오류 0.
- 새 자동 테스트 `-ForestCampVisitorStarTest`(L_Hill): 32개 PASS (NullRHI와 렌더 둘 다). 결과 사본: `Web_Star_Bridge_2026-12-10/visitor_star_selftest.json`.
  실행: `python3 source/hill_ui_20261210/run_hill_qa.py visitor [--render]`
- 회귀: hill 139, interaction 80, night clock 16, constellation 50, return 86, lake 87 checks 모두 PASS.
- 실제 HTTP: 로컬 테스트 서버(`/api/stars` 샘플 2개)에 `-ForestCampStarFeed`로 연결해 5초 간격 GET과 하늘 표시 확인(`HttpFeed_Sky.png`). 카드 화면: `VisitorStars_02_Message.png`(한글 이름·메모 렌더 확인).

### 아직 확인하지 않은 것
- 실제 campealing 웹(로컬 `npm run dev` 또는 Vercel)과 실제 Supabase 데이터로의 연결. `message` 컬럼이 DB에 있다는 것은 웹 코드의 insert에서 추론한 것이다.
- 웹 앱 빌드(`npm run build`)는 이 PC에 node_modules가 없어 실행하지 않았다. 바뀐 것은 route의 select 필드와 헤더뿐이다.
- 실제 웹캠 OSC 손으로 별 선택, 전시 해상도/프로젝터에서 별 크기·카드 가독성, 패키징(Shipping) 빌드에서의 HTTP(특히 macOS의 http:// 허용)와 한글 폰트, 성능(별 100개 이상) 측정.
