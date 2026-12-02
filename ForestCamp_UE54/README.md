# ForestCamp — UE 5.4

봄~여름 숲의 야간 캠핑·낚시 체험 프로젝트입니다. `L_BaseCamp`, `L_Lake`, `L_Hill_Test`를 독립 레벨로 사용합니다. 런타임 코드는 `Plugins/ForestCampInteraction/Source/ForestCampInteraction/`에 있습니다.

공유 위치는 비공개 저장소 `Ruiranyewon/InteractiveMultiMediaFinalProject`의 `main` 브랜치 안 **`ForestCamp_UE54/` 하위 폴더**입니다. 저장소 루트의 기존 `README.md`·`nature.tm`과 이전 이력은 보존합니다. 이 README와 아래 상대경로는 UE 프로젝트 폴더 기준입니다.

**최적화가 항상 우선입니다.** 필수 인터랙션·원본 에셋·현재 OSC 점검 UI를 보존하며, 같은 조건의 측정 결과로 변경을 판단합니다. 현재 기능 검사 통과와 전시 성능·8시간 안정성 검증은 별개입니다.

- [최신 QA 결과](Docs/QA_2026-12-03.md)
- [비공개 GitHub·Git LFS 업로드 및 팀원 설치 안내](Docs/GITHUB_PUSH_GUIDE.md)
- [마우스·자이로·OSC 인계 안내](Docs/LAKE_INPUT_HANDOFF.txt)
- [에셋 출처 기록](Docs/ASSET_PROVENANCE.md)
- [상시 최적화 원칙](.cursor/rules/optimization-first.mdc)

## 팀원이 처음 여는 순서

1. Git LFS를 준비하고 기존 저장소의 `main`을 clone한 뒤 `git lfs pull`을 실행합니다.
2. `InteractiveMultiMediaFinalProject/ForestCamp_UE54/`로 이동해 `python3 Scripts/setup_local_config.py`를 실행합니다. 기존 로컬 설정은 덮어쓰지 않습니다.
3. UE 5.4.4와 호환되는 개발 도구로 C++ 플러그인을 빌드합니다. 상세 명령은 GitHub 안내에 있습니다.
4. `ForestCamp_UE54.uproject`를 엽니다. 기본 레벨은 `L_BaseCamp`입니다.

작성자 Mac의 생성 바이너리와 캐시는 저장소에 포함하지 않습니다. 새 컴퓨터의 클린 클론 빌드, Windows 실행 및 Shipping 패키징은 아직 검증하지 않았습니다. 원본 Twinmotion·Blender·외부 Datasmith 작업 폴더는 이번 UE 추가 범위 밖이므로 원본 재가져오기 작업에는 별도 전달이 필요합니다. 기존 저장소의 `nature.tm`은 그대로 보존합니다.

## 현재 조작

- 마우스 이동: 선택한 손 X/Y, 휠: 깊이, Tab: 손 전환, 왼쪽 버튼 유지/해제: 오므림/펼침.
- 의자를 0.9초 유지 선택하면 착석합니다. 시점 전환 뒤 한 번 손을 펴야 다음 선택이 가능합니다.
- Base의 장작·가루·이정표는 착석 후 사용합니다. Lake 입장 화면에서는 서서 Base 이정표를 선택할 수 있습니다.
- Lake 낚싯대는 방향키로 Pitch/Roll, Z/X로 Yaw를 조절합니다. E는 일어나기, F2/F3는 손/자이로 OSC 전환입니다.
- 운영 UI는 유지하고 대상 경계선은 기본 숨김입니다. `Show Interaction Debug`는 점검할 때만 켭니다.

OSC 인계에는 매 메시지에 `x, y, depth, closed, tracked`를 모두 담는 묶음 형식을 사용합니다. 분리 `/position`·`/grip`·`/tracked` 형식의 알려진 추적 상태 문제는 QA 문서에 기록했습니다.

새 유료 에셋·플러그인을 추가하지 않습니다. 기존 콘텐츠의 출처와 이용 조건을 유지하고 저장소는 프로젝트 협업용 비공개로 운영합니다.
