# Hill UI 디자인 디벨롭(수정) — 2026-12-10

## 변경 요약
1. **BASECAMP 이정표·입장 구도**: 입장 카메라를 데크에서 약 13 m 떨어진 비탈 아래로 옮기고(눈높이 지면+160 cm), 이정표를 카메라 앞 1.15 m·오른쪽 0.4 m에 다시 세웠습니다. 이정표는 화면 오른쪽 아래(4사분면)에, 데크는 왼쪽 위에 작게 보입니다. 거리 때문에 작아진 데크도 고르기 쉽도록 데크 선택 박스를 데크 전체 크기로 넓혔습니다.
2. **안내 글씨 제거 + 하이라이트**: DECK / TELESCOPE / STAIRS 글씨를 지웠습니다. 대신 손(OSC·마우스) 좌표가 고를 수 있는 대상 위에 있을 때만 그 주변에 뿌연 흰색 빛이 생기고, 잡고 있는 동안 조금 더 밝아집니다. 같은 효과가 Entry의 Base 이정표에도 적용됩니다.
3. **계단 조명**: 계단 디딤판 8곳 모서리 아래에 따뜻한 LED 띠(발광 머티리얼)를 넣고, 그림자 없는 작은 보조광 3개를 더했습니다.
4. **EXIT 우드사인**: 계단 입구 옆 데크 난간 상단에 짙은 나무 판(40×13 cm)과 흰색 EXIT 글자·밑줄을 달았습니다. 글자는 폰트 대신 발광 획으로 만들어 밤에도 또렷합니다.
5. **데크 시점·공간감**: 키 170 cm 관람객의 눈높이(데크 바닥 +158 cm)로 낮추고, 아래를 보는 각도를 −21°에서 −15°로 줄였습니다. 화각은 88°입니다. 망원경은 계단에서 약 0.5 m 더 멀리 옮겨, 계단까지 거리가 약 1.55 m에서 2.1 m가 됐습니다. Sky 카메라와 망원경 보조광도 함께 옮겼습니다.
6. **밤하늘**: POLARIS·BACK TO DECK 글씨를 지웠습니다. 밝은 별에는 천천히 길이가 변하는 십자 글린트를 넣어 반짝이게 했고, 배경색은 남색으로 맞췄습니다. 붉은 화살표 별자리는 반짝이는 붉은 별과 별가루로 다시 그렸고, 선택 영역 높이는 화면 세로의 약 11%입니다(북극성까지 거리의 약 1/5). 손을 올리면 더 밝아지고 붉은 빛이 은은하게 번집니다.

## 조정값(UE 한 곳: FC_InteractionController)
`HillHighlightColor`, `HillHighlightStrength`(0.38), `HillHighlightSpread`(1.45), `HillReturnArrowStarScale`(1.8), `HillReturnScreenRect`(.04,.08,.19,.19)

## 검증
- 플러그인 빌드: 실제 프로젝트·HostProject 모두 exit 0, 컴파일 오류 0
- NullRHI 회귀 검사: hill / core(+전시 시계) / return / lake 모두 PASS, 실패 0
- 렌더 확인(1280×720): `-ForestCampHillLayoutReview` 옵션으로 촬영한 이미지가 `Docs/Hill_UI_Develop_2026-12-10/`에 있습니다.
- 성능은 측정하지 않았습니다. 이번에 추가된 것은 그림자 없는 무버블 점광원 4개, 큐브 메시 20여 개, 하늘 HUD 삼각형 일부입니다.

## 재현과 복구
- 장면 스크립트: `Scripts/hill_ui_develop/apply_hill_ui.py`(기본은 dry-run, `FC_UI_APPLY=1`일 때 적용). 늘 `original_transforms.json`의 원래 위치에서 다시 계산하므로 여러 번 실행해도 결과가 같습니다.
- 적용 전 맵 백업: 작업 폴더 `source/hill_ui_20261210/backups/L_Hill_before_ui_develop.umap`(로컬)
- 새 에셋: `/Game/ForestCamp/Materials/Hill/M_FC_Hill_StairLED`, `M_FC_Hill_ExitLine`, `M_FC_Hill_ExitBoard`, `M_FC_Hill_ExitText`(사용 안 함, 폰트 방식 시험용)
