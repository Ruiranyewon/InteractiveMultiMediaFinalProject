# Hill UE 통합·검증 — 2026-12-09

이 문서는 초기 통합 당시의 검사·측정 기록입니다. 이후 하늘 구성·복귀 UI·렌더 최적화 변경은 [Hill 하늘 수정 기록](HILL_SKY_REVISION_2026-12-09.md)을 참고하세요. 아래 당시 수치는 새 하늘 버전의 측정치로 대체하지 않습니다.

최적화와 기존 체험 보존을 우선하여 로컬 프로젝트에 반영했다. 12/1·12/2 회의의 Hill Entry → Deck → Sky 관측 흐름과 이전 Base/Lake 선택 규칙을 기준으로 했다. 무료 기존 콘텐츠와 직접 제작한 추가물만 사용했다.

## 완료한 체험

- Base에서 의자에 앉은 뒤 Hill 이정표를 선택하면 실제 `/Game/Maps/L_Hill`로 이동한다. 임시 `L_Hill_Test`는 삭제하지 않았다.
- Hill Entry에서는 데크 또는 Base 복귀 이정표를 선택한다. Deck에서는 망원경 또는 계단, Sky에서는 고정된 붉은 복귀 화살표만 선택한다. Sky → Deck 복귀는 이전 위치·방향·화각을 복원한다.
- 마우스 왼쪽 버튼 또는 OSC 손 오므림을 같은 손으로 약 0.9초 유지한다. 전환 후 손 펼침, 추적 소실, 두 손 교체, 입력 모드 전환에 대한 오선택 방지를 적용했다.
- Base의 착석 후 장작·가루·이정표 동작과 Lake 낚시·방생·보관 흐름을 유지한다. `SaveFireState()`의 `if(bBaseCamp)` 방어 조건을 보존한다.
- 공통 전시 시계는 실제 28,800초 동안 22:00→익일 02:00으로 흐르고 끝에서 멈춘다. 레벨 이동·하늘 관측으로 초기화하지 않는다.
- 여름대삼각 샘플과 방문자 별자리 JSON 수신·검증·중복 방지·보관·복구·하늘 표시를 구현했다. 최대 32작품 보관, 최근 4작품 표시이며 별마다 액터·광원·콜리전을 만들지 않는다.
- OSC 분리 메시지의 추적 상실 잠금과 비정상 숫자(NaN/무한대), 잘못된 자료형 처리도 보완했다. 실제 로컬 UDP로 혼합 float/int/bool 입력을 검증했다.
- 기존 OSC 점검 UI·손 표시·선택 게이지는 유지하며 지정 박스는 표시하지 않는다.

조작 순서와 OSC 연결 형식은 [플레이 안내](HILL_PLAYTEST_KO.md), 별자리 데이터 형식은 [별자리 인계](HILL_CONSTELLATION_HANDOFF.md)를 따른다.

## 장면과 원본 식생 복구

공식 Optimized Datasmith는 `Datasmith/Hill_20261209/Hill.udatasmith`에 저장했다. 26메시·39메시 액터·3광원·2카메라·1Landscape를 UE로 가져왔다. 최신 TM이 출력한 부모 머티리얼 폴더로 기존 UE 5.4 콘텐츠를 덮어쓰지 않았다.

공식 내보내기에서 빠진 TM 기본 식생은 기존 원본 버퍼에서 복구했다. 최종 `/Game/Environment/Optimized_Vegetation/Hill/`에 7종×4LOD 메시, 원본 텍스처·재질 파라미터를 UE 5.4 부모 재질에 연결한 머티리얼, Sassafras 나무 1개와 9개 scatter의 417,726개 풀·꽃 인스턴스를 저장했다. 풀·꽃은 9개 Foliage/HISM 그룹으로 통합했다. 중복 액터를 대량 생성하지 않으며 작은 식생의 충돌·그림자를 끄고 60~120m 거리 컬링을 적용했다. 나무의 기존 충돌·그림자는 보존했다.

원본의 메시 554,517개 wedge를 대조했고, UE의 모든 LOD 삼각형·재질 슬롯과 나무 변환을 확인했다. 풀·꽃 배치 252개 표본은 위치 오차 0cm, 최대 회전 오차 약 0.00000483도였다. 이는 전체 417,726개 변환의 전수 검사를 뜻하지 않는다. 전체 인스턴스 수는 일치한다. TM의 계절·나이 조절과 바람 셰이더 동작까지 동일하게 이전되었다고 검증한 것은 아니다. 원본 scatter 기록의 flag 의미는 공식 export로 독립 대조할 수 없어, 유효한 원본 기록을 누락 없이 유지했다.

지형은 원본 4096² 높이를 재표본화하지 않고 각 변에 120샘플을 이어 4336²로 구성했다. 기본 수입 설정의 4,225개 대신 **289개 Landscape 컴포넌트**로 관리한다. Landscape 높이·원점·스케일을 보존했고, 실제 충돌 높이 378개 표본의 최대 오차는 약 0.0522cm였다.

UE Datasmith 가져오기에서 지형의 paint 레이어가 빠져 검게 보이는 문제도 수정했다. 원본 Layer0 전체 255, Layer1~3 전체 0을 확인한 뒤 새 `Environment/Hill/Terrain/LI_Layer0`만 연결해 복원했다. 패딩된 전체 **18,800,896개 높이의 전후 MD5가 동일**하고 네 paint 레이어를 전수 검증했다. 원래 Landscape 머티리얼과 Imported 에셋은 바꾸지 않았다. 저장 후 다시 열어 289개 컴포넌트의 paint와 378개 충돌 표본, 재실행 무변경(ALREADY_CORRECT)을 확인했다.

## 실제 검증 결과

| 검사 | 결과와 범위 |
|---|---|
| macOS UE 5.4 HostProject 플러그인 빌드 | 성공, 컴파일 오류 0 |
| 실제 ForestCamp_UE54 프로젝트 빌드 | 성공, 컴파일 오류 0 |
| Hill 전체 흐름·OSC·복귀 | 92개 통과, NullRHI 및 최종 렌더 실행, 마지막 맵 Base |
| Base 모닥불·선택 | 78개 통과 |
| 공통 전시 시계 | 16개 통과, 3개 레벨, 설정 28,800초 |
| Lake 낚시·방생·보관 | 87개 통과, 보관 3·방생 1 |
| Base↔Lake 복귀·불 상태 | 86개 통과, 최종 Base / Fuel 3 / Violet |
| 별자리 단독 검사 | 50개 통과; Hill 검사에 포함되는 부분이 있어 합산하지 않음 |
| 저장된 지형·식생 | 앞 절의 전수 데이터·개수 및 명시된 표본 검사 통과 |
| 최종 화면 | 재질 준비가 끝난 Entry/Deck/Sky를 확인하고 이미지 저장 |
| 플러그인 사본 | portable source와 HostProject 소스 동일, 빌드 산출물 갱신 |

Core/Lake/return의 전체 기능 검사는 마지막 런타임 입력 수정 후 실행했다. 이후에는 에디터 전용 지형 복구 도구와 지면 paint만 변경했고 Hill 렌더 왕복을 다시 검증했다. NullRHI 결과는 화면 성능 측정으로 취급하지 않는다. 자동 검사에서는 별자리 파일을 일반 방문자 저장 위치와 분리한다.

최종 이미지는 [Entry](Hill_Review/HillReview_01_Entry.png), [Deck](Hill_Review/HillReview_02_Deck.png), [Sky](Hill_Review/HillReview_03_Sky.png)다. 입구에서 Base 글씨와 데크를 함께 볼 수 있고, Deck에서 망원경 경통·선택 대상과 계단을 식별할 수 있다. 삼각대 다리 하단 일부는 조작 패널 또는 화면 끝에 가려진다. 밤 배경의 어두움은 유지하며 조작 대상에 보조 조명을 사용했다.

## 동일 시점의 짧은 성능 표본

최종 paint 복구와 재질 준비 후 Apple M3 Pro / macOS 15.6.1 / UE 5.4.4 MacEditor, 1280×720의 동일 Hill Entry 고정 화면을 비교했다. 각 300프레임 중 초기 60프레임을 제외한 240프레임이다. 사용 중인 동일 품질 설정은 CSV 분석 JSON에 기록했다.

| 측정 | 식생 LOD0 강제 | 자동 LOD(현재 설정) |
|---|---:|---:|
| 평균 FPS | 34.79 | 35.55 |
| 평균 프레임 시간 | 28.74ms | 28.13ms |
| 평균 Game Thread | 1.00ms | 1.03ms |
| 평균 Render Thread | 28.74ms | 28.13ms |
| 평균 RHI Thread | 4.03ms | 4.15ms |
| 평균 GPU | 28.24ms | 27.65ms |
| 평균 RHI Draw Calls | 471.15 | 503.15 |
| 평균 프로세스 상주 메모리 | 1,292.60MiB | 1,428.67MiB |

자동 LOD의 프레임 시간 p95는 29.07ms였다. 관측 구간은 약 6.8~6.9초로 짧아 두 실행의 작은 차이를 확정적인 FPS 개선으로 해석하지 않는다. 자동 LOD는 dither 전환 등으로 draw call이 증가할 수 있으며 이번 입구 표본에서 감소를 확인하지 못했다. 개별 식생을 9개 HISM으로 묶고 지형 컴포넌트를 줄인 구조적 개선과, 실제 목표 FPS 달성은 구분한다. 추가 성능 작업은 GPU·렌더 비용을 우선 측정할 필요가 있다.

이 결과는 전체 Base/Lake의 성능 개선, 전시 PC의 성능, 8시간 안정성 또는 VRAM 사용량 검증이 아니다. 메모리는 이 Mac 프로세스의 RSS이며 공유 메모리 환경의 전용 VRAM 수치가 아니다. 지면 paint 복구 전 측정은 `qa/performance_prepaint/`에 분리했으며 이 표에 혼합하지 않았다.

근거: `source/hill_20261209/qa/performance/native_lod0.csv`, `native_auto.csv`와 대응 분석 JSON·로그. UE가 측정 중 부가 통계 열을 추가한 CSV는 최종 헤더가 기존 헤더의 확장인지 검증하고 새 열의 초기 누락값을 결측으로 처리했다. 주요 프레임·RHI·메모리 열은 240개 모두 유효하다.

## 보호 범위와 복구

기존 맵·Imported 파일 1,043개를 SHA-256로 대조했다. 의도한 Base 맵의 Hill 목적지 변경 1개를 제외한 1,042개는 동일하다. 식생 조립 시 기존 73개 액터와 보호 파일 1,792개의 보존 검사도 통과했다. 지면 paint 복구 시에는 `L_Hill.umap`과 새 Terrain 폴더 외 모든 Content 파일에 변경·추가가 없었다. 물·불·Lake 원본 에셋을 식생 작업 대상으로 포함하지 않았다.

모든 작업 기록은 프로젝트 상위 `source/hill_20261209/`에 있다. 최초 백업은 `backups/ue_integration_start_20261209/`, 식생 조립 백업은 `AssemblyBackups/`, 최종 paint 전 맵은 `backups/layer0_repair_144040/L_Hill.umap`에 보관했다. 복구가 필요하면 UE를 종료하고 해당 시점의 맵과 함께 생성된 관련 에셋을 한 세트로 검토한다. 실수로 전체 Imported 폴더를 삭제하지 않는다.

Datasmith 재가져오기는 새 Hill 카메라·대상 연결과 식생 결과에 영향을 줄 수 있으므로 자동으로 완료 처리하지 않는다. `setup_hill_gameplay.py`, `assemble_hill_native_ue54.py`, `repair_hill_terrain_layer0.py`의 dry-run 및 저장 후 검사를 다시 수행한다. 사용자 수정을 발견하면 중단하도록 범위를 제한했다.

## 구현 파일과 재현

주요 구현은 `Plugins/ForestCampInteraction/Source/ForestCampInteraction/` 안에 있다.

| 파일 | 역할 |
|---|---|
| `Public/ForestCampInteraction.h`, `Private/ForestCampHill.cpp` | Hill 상태·시점·선택 대상·전환·입력 잠금 |
| `Private/ForestCampInteraction.cpp` | 기존 입력·레벨 전환과 Hill 연결, 추적 잠금·자료형·유한 숫자 검사 |
| `Private/ForestCampHUD.cpp` | Hill 상태별 안내·별자리·복귀 화살표·선택 진행률 |
| `Public/ForestCampConstellations.h`, `Private/ForestCampConstellations.cpp` | 방문자 작품 검증·저장·복구·수신 |
| `Private/ForestCampHillTest.cpp`, `ForestCampConstellationTest.cpp`, `ForestCampSelfTest.cpp` | 새 흐름·센서 모사·기존 기능 회귀 검사 |
| `Private/ForestCampHillTerrainEditor.cpp`, `ForestCampInteraction.Build.cs` | 명시적으로 호출할 때만 동작하는 Editor 전용 지형 paint 복구 |

원본 메시·식생 조립은 UE Python API와 Datasmith를 사용했다. 작업 전 dry-run, 진행률·취소, 트랜잭션, 백업·보호 파일 비교를 적용했다. 취소 후 저장하지 않도록 최종 검증 직전 취소 검사도 포함한다.

작업공간 루트에서 재현하는 명령:

```sh
python3 source/hill_20261209/build_hill_plugin.py
python3 source/hill_20261209/run_hill_qa.py hill core lake return
python3 source/hill_20261209/run_hill_qa.py hill --render
python3 source/hill_20261209/profile_hill_entry.py
```

빌드 스크립트는 이 Mac의 Xcode 26 인식을 위해 SDK 상한을 빌드 중에만 조절하고 원래 파일을 복원한다. UE 5.4의 공식 Xcode 26 지원을 보증하는 조치가 아니다. 다른 팀원 환경에서는 설치된 UE·Xcode 버전으로 별도 확인한다. 긴 작업공간 경로로 인한 Datasmith cook 경고가 있으므로 팀원은 짧은 경로에 복제하는 편이 좋으며, 배포용 패키징 빌드는 이번 검사에 포함하지 않았다.

## 남아 있는 외부 연결

- 실제 QR 사이트·휴대폰 제출 → TouchDesigner → UE의 전체 서비스 연결. 이번 구현은 UE 수신·검증·표시·보관까지다.
- 실제 웹캠 양손 추적과 Arduino 센서의 현장 보정·연결 안정성.
- 목표 전시 PC의 요구 FPS, 장시간 메모리·발열 및 8시간 연속 운영.

기능 테스트 통과를 위 항목의 완료나 목표 FPS 보장으로 표현하지 않는다. 새 구현은 로컬 프로젝트와 소스/빌드 사본에 저장했으며 이번 Hill 작업은 GitHub에 push하지 않았다.
