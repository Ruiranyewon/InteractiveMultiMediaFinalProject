# ForestCamp 성능 QA — 읽기 전용 기준선

기록일: 2026-12-03. 현재 UI·선택 게이지·기본 숨김 대상 경계선은 유지한다. 이 감사에서 씬, 에셋, C++ 또는 설정을 변경하지 않았다. 무료 에셋 조건을 유지하며 이번 QA에서 새 다운로드·유료 에셋 추가는 없다. 출처 감사 범위는 ../ASSET_PROVENANCE.md에 구분했다.

## 실제 렌더 측정

UE 5.4.4 Development Editor의 `-game`, macOS 15.6.1, Apple M3 Pro, 물리 메모리 18GB, 1280×720, METAL_SM5에서 수집했다. 저장 품질은 Epic(3), Lumen GI·반사 사용, VSync 꺼짐·FPS 제한 0이다. 이 실행의 로그에서 Nanite 사용은 false다. 전시 최종 기기·해상도·목표 FPS는 확정되지 않았다.

CSV 앞의 **20프레임**을 제외했다. 20초 워밍업이 아니다. BaseCamp는 100프레임 중 80프레임, Lake는 200프레임 중 180프레임의 짧은 초기 실행이며 정상 전시 전체를 대표하지 않는다.

| 씬 | 유효 프레임 / 관측 시간 | Frame ms 평균 / 중앙값 / p95 | 관측 평균 FPS¹ | GPU total 중앙값 ms | GameThread 중앙값 ms | RHI draw calls 평균 |
|---|---:|---:|---:|---:|---:|---:|
| BaseCamp | 80 / 7.30초 | 91.19 / 88.94 / 98.82 | 10.97 | 89.75 | 1.39 | 396.6 |
| Lake | 180 / 22.49초 | 124.94 / 122.19 / 138.23 | 8.00 | 122.45 | 1.72 | 457.5 |

¹ `1000 / 평균 FrameTime`으로 계산한 이 표본의 값이다. 목표 FPS 보장 또는 개선 결과가 아니다. RenderThreadTime은 GPU와의 동기화 대기를 포함할 수 있으므로 약 90~120ms를 CPU 렌더링 연산량으로 단정하지 않는다. p95는 nearest-rank, 중앙값은 일반 표본 median이다.

- **관측:** GPU 시간이 프레임 시간과 비슷하고 GameThread 중앙값은 약 1~2ms이다. 이 표본은 지속 게임 로직보다 GPU 렌더 경로가 우선 조사 대상임을 뒷받침한다. CPU/로딩성 일시적 큰 프레임도 있으며 원인은 별도 캡처가 필요하다.
- **관측:** 유효 GPU pass의 ShadowDepths 평균/중앙값은 BaseCamp 26.83/27.84ms, Lake 58.89/61.30ms. Basepass 평균은 각각 21.07ms, 18.40ms. 그림자 깊이 렌더링과 기본 메시 렌더링 비용이 크다. 특정 수종·광원·재질의 책임은 이 카테고리만으로 확정하지 않는다.
- **관측:** `Exclusive/GameThread/DebugHUD` 평균은 BaseCamp 0.044ms, Lake 0.047ms. 현재 UI 삭제·축소를 우선할 측정 근거는 없다. 이것이 전체 UI의 모든 CPU/GPU 비용을 뜻하지는 않는다.
- **관측:** RHI PrimitivesDrawn은 여러 렌더 pass를 포함한 카운터다. 씬의 고유 삼각형 수로 해석하거나 액터 수와 드로우 콜을 일대일로 대응시키지 않는다. `Ticks/*`는 횟수이며 밀리초가 아니다.

## 수집 이상과 보정

Lake 원본 `Profile(20261203_021642).csv`의 캡처 데이터 118번째 프레임에서 `GPU/Basepass=3,167,230.75ms`, `GPU/Unaccounted=-3,167,188.25ms`가 짝으로 나타났다. GPU total/프레임 시간과 물리적으로 일치하지 않아 GPU 타임스탬프 귀속 이상으로 추정한다. 실제 수백만 ms 정지로 보고하지 않는다.

원본 CSV는 수정하지 않았다. `performance_samples.json`에 이상 원값·프레임 번호·필터 정책·원본 SHA256을 남겼다. 이 프레임의 GPU 하위 pass 전체를 제외하여 Lake pass 통계는 179개로 다시 계산했다. 해당 프레임의 정상 FrameTime/GPUTime/GPU total은 보존하므로 전체 프레임 통계는 180개다. 모든 통계에 중앙값을 추가했다. GPU pass는 중첩·미귀속이 있어 값을 단순 합산해 100% 원인 분해라고 주장하지 않는다. 추가 ProfileGPU/Insights 캡처로 재확인이 필요하다.

## 개선 순서

1. **그림자를 그리는 식생의 LOD·거리·그림자 정책과 인스턴스 구성부터 검토한다.** 지금은 ShadowDepths가 큰 실제 관측이고, 대량 원본 식생이 비용에 기여한다는 것은 검증할 가설이다. 같은 메시·재질·이동성·충돌·그림자 조건의 식생을 HISM/ISM/Foliage 후보로 묶되 배치·종·크기를 보존한다. 인스턴스화만으로 GPU 삼각형 수나 ShadowDepths가 줄었다고 가정하지 않는다. 원거리 LOD와 작은 풀의 불필요한 그림자·충돌을 별도 비교하고, 나무 충돌을 일괄 해제하지 않는다.
2. **실제 광원/메시 감사와 GPU pass를 함께 본 뒤 조명 품질을 비교한다.** ShadowDepths의 특정 광원 기여도, 그림자 거리·캐스케이드·해상도를 확인한다. 다수 지역광은 그림자가 꺼져 있으므로 단순히 조명 개수만 줄이는 결정을 하지 않는다. 8시간 22→02시 시간 진행과 야간 가독성을 보존한다. 전체 조명을 끄거나 현재 물·불을 변경하는 작업은 이 감사 범위에 없다.
3. **동일 기기·카메라·해상도·품질에서 변경 전후를 반복 측정한다.** 숲 외관·시야·이동 충돌·착석·손 입력/OSC·불 색/크기·양방향 레벨 이동·낚시를 다시 확인한다. 실제 실행 플랫폼이 METAL_SM5이므로 Nanite 활성화를 곧바로 해결책으로 제시하지 않는다.
4. **CPU 내부 캐시는 그 다음이다.** HUD의 Director 타입 검색·변하지 않는 줄바꿈/GetTextSize, 동일 값 setter 호출은 현재 UI를 유지하면서 줄일 수 있는 후보다. 실제 비용은 작은 편이므로 GPU 병목보다 앞서 기능을 복잡하게 만들지 않는다.
5. **배포 용량과 장시간 검증은 별도 항목으로 관리한다.** 참조/쿠킹 감사 후 중복 텍스처와 미사용 콘텐츠를 검토한다. 디스크 용량을 RAM/VRAM으로 바꾸어 말하지 않는다. 전시 기기에서 센서 연결·반복 레벨 이동·화면 동작을 포함한 8시간 soak가 필요하다.

## 실제 씬 감사 결과

`scene_audit.json`은 PASS이며 세 맵의 SHA256이 전후 동일하다. 원본 복구 태그/부모 계층과 정확한 메시 경로·클래스를 함께 확인했다. 이름만으로 식생을 포함하지 않았다. `content_preservation.json`에서도 Content 1,714개 파일이 모두 동일하다.

| 맵 | 전체 액터 / 컴포넌트 | 확인된 원본 식생 액터 | 호환 후보 그룹¹ | 원본 식생 LOD0 삼각형 합계² | 활성 지역광 / 그림자 on |
|---|---:|---:|---:|---:|---:|
| BaseCamp | 1510 / 1843 | 458 | 9 | 23,321,364 | 24 / 0 |
| Lake | 1100 / 1712 | 171 | 4 | 19,477,010 | 21 / 0 |
| Hill Test | 41 / 65 | 0 | 0 | 0 | 3 / 0 |

¹ 그룹 키는 메시·재질 슬롯·이동성·충돌 모드/프로필·그림자 설정이다. 변환을 승인한 목록이 아니며 공유 에셋 참조·세부 렌더 옵션·재가져오기 매핑을 추가 검토해야 한다. ² 모든 확인된 원본 식생을 LOD0으로 그릴 경우의 합계로, 현재 화면 가시 삼각형·드로우 콜 측정값이 아니다. Hill의 0은 이 엄격한 복구 증거 기준에 해당하는 액터가 없다는 뜻으로, 나무가 없다는 뜻이 아니다.

- **확정:** BaseCamp 458개와 Lake 171개 식생은 모두 개별 StaticMeshActor이며, Static 이동성·QueryAndPhysics·cast_shadow=True다. 원본 메시 9종/4종은 실제 LOD가 각각 1개뿐이다. Base에는 ISM/HISM/Foliage가 없고 Lake의 ISM 1개·12인스턴스는 물고기 무리다. 식생 인스턴스화는 아직 적용되지 않았다.
- **확정:** Austrian Pine 메시 190,412삼각형, Banyan 메시 194,960삼각형이다. 두 나무종은 BaseCamp 119개에서 22,913,716삼각형, Lake 101개에서 19,418,080삼각형을 차지한다. 이는 확인된 식생 LOD0 합계의 약98.3%/99.7%다. 나머지 소형 식생은 Base339개/Lake70개다. 종류별 화면 크기·거리·실루엣을 보며 나무 LOD와 그림자 참여량을 줄이는 검토가 중요하다.
- **확정:** 활성 지역광은 Base24개/Lake21개/Hill3개 모두 그림자 off이고, 각 레벨의 FC_Night_Moon 방향광은 활성·그림자 on이다. FC_Night_Sky는 real_time_capture=True다. **추정:** 고밀도 단일 LOD 식생의 방향광 그림자 렌더링이 큰 ShadowDepths에 기여할 가능성이 높다. 광원별/식생별 비용을 분리하는 A/B 측정 전에는 원인 확정 또는 절감량을 주장하지 않는다. 이 CSV에서 하늘 캡처 자체가 주요 병목이라는 근거는 없다.
- **정적 감사 한계:** 각 맵의 DefaultMaterial 경고 2개는 FC_InteractionController의 LeftHand/RightHand다. `ForestCampInteraction.cpp:69–74`의 BeginPlay가 HandMaterial 기반 MID와 색상으로 교체하며 실제 렌더에서 cyan/pink 손이 확인됐다. 식생·물 머티리얼 누락으로 분류하지 않는다. 보이는 메시 누락은 0개다.
- **보존 확인:** 컨트롤러·착석/카메라 위치·아이템·이정표·낚싯대/찌/물고기/아이스박스 참조를 JSON에 기록했다. 물·불·인터랙션 제외 대상과 식생 후보의 교집합은 비어 있다. 별도 새 기능 회귀 검사는 275개 PASS이며, 이는 성능 향상이나 8시간 안정성 증명과 별개다.

후보 수를 예상 FPS 향상이나 드로우 콜 감소량으로 환산하지 않는다. 물·불과 그 부모/자식·공유 에셋, 인터랙션 액터 및 컨트롤러는 모든 식생 변환 대상에서 제외한다. 변환을 실행하려면 백업·트랜잭션·원본↔최적화 매핑·재가져오기 중복 방지가 필요하다.

## 코드·용량 점검의 범위

- `Plugins/ForestCampInteraction/Source/ForestCampInteraction/Private/ForestCampInteraction.cpp:128`: 매 프레임 손 2개·작은 아이템/이정표 배열을 처리한다. 전체 씬 순회는 착석 액터가 바인딩되지 않았을 때 BeginPlay fallback에 있다. 매 프레임 1,500개 액터를 검색한다고 볼 근거는 없다.
- `Private/ForestCampHUD.cpp:13,62`: 매 DrawHUD의 타입 제한 Director 검색과 텍스트 줄바꿈이 캐시 후보다. UI 보존이 조건이다.
- `Private/ForestCampFishSchool.cpp:113`: 12마리를 ISM 하나에 두고 한 번의 BatchUpdateInstancesTransforms로 갱신한다. 물고기별 액터가 아니다. 고정 크기 배열이며 충돌·그림자가 꺼져 있다.
- `Private/ForestCampNight.cpp:131`: 0.1초 간격 업데이트. 세션 시계는 monotonic wall time을 사용하고 레벨 이동 중 유지한다. 8시간 경과 계산 테스트는 실제 8시간 실행 검증을 대신하지 않는다.
- Content 디스크 합계는 감사 당시 약 1,929.8MiB(1,714파일)다. Imported BaseCamp 약318.6MiB, Lake272.1MiB, Twinmotion699.6MiB, StarterContent495.6MiB. 원본 4K 잔디 텍스처의 중복과 Snow/Automotive 패키지가 보이지만 실제 참조·로드 여부를 조사하기 전 삭제하지 않는다.

근거 파일: `source/qa/scene_audit.json`, `source/qa/content_preservation.json`, `source/qa/performance_samples.json`, `source/qa/base_profile.log`, `source/qa/lake_profile.log`, `Saved/Profiling/CSV/Profile(20261203_021323).csv`, `Saved/Profiling/CSV/Profile(20261203_021642).csv`, `Config/DefaultEngine.ini`, `Saved/Config/MacEditor/GameUserSettings.ini`. 상대 경로 중 Config/Saved/Plugins/Content는 `Unreal/ForestCamp_UE54` 기준이다.

**아직 증명하지 않은 것:** 지속 목표 FPS, 실제 전시 기기에서의 성능, 8시간 메모리·열·안정성, 물리 웹캠/Arduino 센서 장시간 연결, 실제 최적화 적용 후 향상. 이 결과는 원본 상태의 단기 측정과 읽기 전용 QA다.

메모리 측정 한계: CSV의 MemoryFreeMB는 시스템 잔여 메모리이며 프로젝트의 RAM/VRAM 점유량이 아니다. 프로세스별 최대 점유량·GPU 할당량·8시간 메모리 추이는 이번에 측정하지 않았다.
