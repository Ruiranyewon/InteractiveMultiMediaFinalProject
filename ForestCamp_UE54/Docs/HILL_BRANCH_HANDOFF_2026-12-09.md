# Hill 브랜치 인계 — OSC 통합본 · 2026-12-09

`Hill` 브랜치는 OSC 변경이 병합된 `origin/main`의 `257383b1ca05be52a7b77f9610e6faac49643f9b`를 기준으로 Hill 체험을 통합한 버전입니다. 저장소는 `Ruiranyewon/InteractiveMultiMediaFinalProject`, UE 프로젝트는 저장소 안의 `ForestCamp_UE54/`입니다. 이 문서는 **OSC 통합 후** 빌드·기능 검사 결과를 기록합니다.

## 통합한 내용과 보존한 부분

- 원격 OSC 소스와 Hill 소스를 3-way로 병합했습니다. HUD 충돌 1곳에서 이전 십자 손 커서를 제거하고, 원격 OSC의 원형 손 커서를 모든 HUD 위에 마지막으로 그리는 방식을 유지했습니다.
- 원격 OSC의 화면 기준 물건 집기·불에 놓기·고정 잡기 거리·손 입력 보정을 유지하면서 Hill의 Entry → Deck → Sky, 별자리 수신·보관·회전과 공통 전시 시간을 연결했습니다. 소스 보존 대조 29항목을 통과했습니다.
- 원격 Base 레벨의 **1,510개 액터와 배치를 유지**했습니다. 변경은 Hill 이정표의 목적지를 `L_Hill_Test`에서 `L_Hill`로 연결하고 표시를 `Hill`로 설정한 것입니다.
- 현재 체험 레벨은 `L_BaseCamp`, `L_Lake`, `L_Hill`입니다. 기존 `L_Hill_Test` 파일은 유지하지만 정식 Hill 이동의 목적지는 아닙니다.
- 기존 Imported BaseCamp/Lake 에셋, `L_Lake`, Config, TouchDesigner 파일, 저장소 루트 `README.md`·`nature.tm`은 변경하지 않았습니다. 원격의 F2/F3 입력 바인딩과 `.toe/.tox` LFS 규칙도 유지합니다.
- 검토 시 변경 대상 UE 바이너리 **152개 / 301,095,451바이트(약 287.15MiB)**를 Git LFS로 확인했습니다. 포인터와 로컬 LFS 객체의 크기·SHA-256이 일치했습니다. 이 수치는 전체 저장소 크기가 아닙니다.

## 팀원이 가져오는 순서

Git LFS와 UE 5.4.4를 준비합니다. 처음 받는 경우:

```sh
git lfs install
git clone --branch Hill https://github.com/Ruiranyewon/InteractiveMultiMediaFinalProject.git
cd InteractiveMultiMediaFinalProject
git lfs pull
cd ForestCamp_UE54
python3 Scripts/setup_local_config.py
```

이미 저장소를 받은 경우에는 UE를 닫고 기존 작업을 저장한 뒤 **저장소 루트**에서 실행합니다.

```sh
git status --short
git fetch origin refs/heads/Hill:refs/remotes/origin/Hill
git switch Hill
git pull --ff-only origin Hill
git lfs pull origin Hill
cd ForestCamp_UE54
python3 Scripts/setup_local_config.py
```

로컬 `Hill`이 없으면 `git switch Hill`은 `origin/Hill`을 추적하는 브랜치를 만듭니다. 다른 원격에도 같은 브랜치가 있어 자동 선택되지 않을 때는 `git switch --track origin/Hill`을 사용합니다. 로컬 변경이나 분기된 커밋 때문에 전환·fast-forward가 거부되면 기존 작업을 보존하고 차이를 먼저 확인합니다. 강제 초기화 명령은 이 절차에 포함하지 않습니다.

`setup_local_config.py`는 기존 로컬 설정을 덮어쓰지 않습니다. Windows Python Launcher에서는 `py -3 Scripts/setup_local_config.py`를 사용할 수 있습니다. C++ 플러그인은 해당 컴퓨터에서 빌드해야 하며, 명령과 개발 도구 조건은 [UE 5.4 플러그인 빌드 안내](GITHUB_PUSH_GUIDE.md#5-팀원의-clone-및-플러그인-빌드)를 따릅니다. 그 문서의 초기 `main`·`L_Hill_Test` 설명 대신 이번 인계의 브랜치·레벨은 위의 **Hill / L_Hill**을 기준으로 합니다.

빌드 후 `ForestCamp_UE54.uproject`를 엽니다. 새 컴퓨터의 클린 클론, Windows 실행, Shipping 패키징은 이번 Mac 통합 빌드와 별도의 검증 대상입니다.

## 처음 확인할 체험 흐름

1. `L_BaseCamp`에서 플레이하고 원형 손 커서와 현재 손 입력 상태를 확인합니다.
2. 의자에 손 커서를 놓고 같은 손으로 약 0.9초간 잡아 앉습니다. 전환이 끝나면 손을 펼칩니다.
3. 장작과 색 가루를 사용하고, Hill 이정표로 이동합니다.
4. Entry에서 데크 → Deck에서 망원경 → Sky를 선택합니다.
5. Sky 왼쪽 위의 붉은 별 6개 `BACK TO DECK`을 잡아 Deck으로 복귀합니다. 계단 → Entry → Base 이정표로 돌아옵니다.
6. Base의 불 색·장작 상태를 확인하고 Lake 이동·낚시도 확인합니다.

마우스는 Tab으로 손 전환, 이동으로 X/Y, 휠로 깊이, 왼쪽 버튼으로 잡기/펼침을 대신합니다. F2는 손 OSC, F3는 Lake 자이로 OSC입니다. 마우스·OSC 전환, 추적 상실·회복, 카메라 전환 뒤에는 손을 펼친 다음 새 선택을 시작합니다. 자세한 절차는 [Hill 플레이 안내](HILL_PLAYTEST_KO.md), 별자리 JSON은 [별자리 데이터 인계](HILL_CONSTELLATION_HANDOFF.md)를 참고하세요.

정상 전시는 실제 8시간 동안 가상 22:00→익일 02:00, 하늘 전체 60° 회전입니다. `-ForestCampNightPreview=24`는 24초로 빠르게 확인하는 옵션이며 정상 전시 설정과 구분합니다. 북극성과 복귀 화살표는 화면에 고정됩니다.

## OSC 통합 후 검사 결과

| 검사 | 결과 |
|---|---|
| Host 플러그인 빌드 | exit 0, compile_errors 0, 39.65초 |
| 실제 UE 프로젝트 빌드 | exit 0, compile_errors 0, 29.59초 |
| Hill 흐름·손 입력·Sky 복귀 | 139개 PASS. 실제 렌더 실행도 PASS |
| Base 핵심 인터랙션 | 80개 PASS |
| 공통 전시 시계 | 16개 PASS |
| Lake 낚시 | 87개 PASS |
| Base/Lake 왕복·상태 보존 | 86개 PASS |
| 별자리 JSON·보관·복원 | 50개 PASS |
| 1280×800 시간별 Sky 촬영 | 4장 저장, 북극성·복귀 좌표 고정, 종료 후 월드 렌더 복원 PASS |
| 작업용 코드 사본 | portable 소스·Host 소스 동기화 확인 |

기능 검사는 suite별 한 번씩 합산하면 **458항목, 실패 0**입니다. Hill의 렌더 재실행을 추가 검사 수로 중복 합산하지 않았습니다. 실제 웹캠·Arduino 센서·QR 사이트를 연결한 현장 검사나 8시간 연속 운영을 이 결과로 대신하지 않습니다.

## 최종 이미지·성능 기록

OSC 원형 커서를 포함한 최종 이미지 보관 위치는 `Docs/Hill_Sky_OSC_Review/SkyReview_0.png`, `SkyReview_3.png`입니다. 이전 [하늘 수정 기록](HILL_SKY_REVISION_2026-12-09.md)의 이미지·성능 수치는 **OSC 통합 전** 증거이므로 이번 버전의 결과와 혼합하지 않습니다.

같은 Mac, 1280×720, 동일 Sky 시점·품질에서 보이지 않는 3D 월드를 계속 그리는 경우와 생략하는 경우를 비교했습니다. 두 실행의 `t.MaxFPS=0`, `r.VSync=0`, `r.ScreenPercentage=0`(자동), 거리·식생·그림자 품질 `3`, 비활성 창 idle 설정 `0`이 동일함을 로그에서 확인했습니다.

| 평균 관측값 | 3D 렌더 유지 | Sky에서 생략 |
|---|---:|---:|
| 프레임 시간 | 17.700ms | 8.329ms |
| GPU 시간 | 17.242ms | 0.557ms |
| 드로우콜 / 프레임 | 166.15 | 16.00 |
| 프로세스 상주 메모리 | 1,934.1MiB | 2,161.9MiB |

렌더 작업은 줄었으며, 이번 짧은 실행에서는 프로세스 상주 메모리가 감소하지 않았습니다. 각 실행은 300프레임 중 첫 60을 제외한 240프레임이며 실제 분석 구간은 약 4.248초·1.999초입니다. 화면에 가려진 숲·지형은 그대로 보존되며 Sky를 나가면 렌더링을 복원합니다.

[통합 검사와 성능 근거](QA_2026-12-09_Hill_OSC_Merged/README.md) · [초기 하늘 화면](Hill_Sky_OSC_Review/SkyReview_0.png) · [시간 경과 후 화면](Hill_Sky_OSC_Review/SkyReview_3.png)

300프레임에서 초기 60을 제외하는 짧은 측정은 전시 디스플레이의 실제 FPS나 장기 성능을 보장하지 않습니다. 프레임 시간 역수를 실제 표시 FPS로 제시하지 않으며, 프로세스 메모리·GPU 시간·드로우콜을 구분합니다. 목표 기기의 실제 8시간 연속 실행·발열·메모리·센서 연결 안정성은 미검증입니다.
