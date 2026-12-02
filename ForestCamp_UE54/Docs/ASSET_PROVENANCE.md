# ForestCamp 에셋 출처 기록

2026-12-03, 기존 `ASSET_CREDITS.txt`와 제작·가져오기 스크립트에서 확인한 기록입니다. 새 에셋을 구매하거나 내려받지 않았습니다. 아래 CC-BY·CC0 표기는 기존 크레딧의 기록이며, 각 판매 페이지의 현재 라이선스나 프로젝트 내 모든 `.uasset`의 출처를 전수 재검증한 결과는 아닙니다.

## 외부 무료 에셋 — 기존 크레딧 보존

| 에셋 / 제작자 | 기록된 라이선스 및 출처 | 프로젝트 변경 기록 |
|---|---|---|
| Camping Tent — Rosbergen Designs | CC-BY · [Fab](https://www.fab.com/listings/37589a8c-3c10-4347-a5ce-44d1cd45ff59) | 원점·크기 정리, 단색 재질 및 사용자 Blender 편집, 내부 매트 보완 |
| Bonfire — ToxaGrom | CC-BY · [Fab](https://www.fab.com/listings/79447f90-3372-46d7-a81c-663d2cda755d) | 원점·스케일·배치 조정 |
| Camp Props — a9908244 | CC-BY · [Fab](https://www.fab.com/listings/f50b00b0-99ce-46d0-abff-f452e65f3e1a) | 테이블·상자 사용 및 배치 |
| Forest Ground 04 — Rob Tuytel, Rico Cilliers | CC0 · [Poly Haven](https://polyhaven.com/a/forest_ground_04) | 지형에 PBR 텍스처 적용 |
| Weathered Planks — Dimitrios Savva, Dario Barresi | CC0 · [Poly Haven](https://polyhaven.com/a/weathered_planks) | 데크·시설·이정표 목재 등에 재사용 |
| Rock Moss Set 01 — Kless Gyzen | CC0 · [Poly Haven](https://polyhaven.com/a/rock_moss_set_01) | 개별 바위 크기·배치 조정 |
| Grass 007 — ambientCG | CC0 · [ambientCG](https://ambientcg.com/view?id=Grass007) | 지형에 Color/NormalGL/Roughness 적용 |
| Dry Branches Medium 01 — Rico Cilliers | CC0 · [Poly Haven](https://polyhaven.com/a/dry_branches_medium_01) | 상호작용 장작 3개, 최종 기록은 variant C(#03)·길이 44 cm, 잡기 피벗 정렬 |

기존 기록은 Fab의 [Creative Commons 라이선스 안내](https://creativecommons.org/licenses/#licenses-40), [Poly Haven 라이선스](https://polyhaven.com/license), [ambientCG 라이선스](https://docs.ambientcg.com/license/)를 참조합니다. CC-BY 에셋의 제작자·원본 링크·변경 기록을 유지합니다.

이전 Pine — RefVR Studio([Fab](https://www.fab.com/listings/0b3be1a7-340b-4466-8260-c92078ef0835), 기록상 CC-BY)은 revision 4에서 은퇴했고, Leafy Grass — Charlotte Baglioni([Poly Haven](https://polyhaven.com/a/leafy_grass))는 비교용 다운로드만 했다고 기록되어 있습니다. 현재 씬 사용 에셋으로 새로 간주하지 않습니다.

## Twinmotion·Unreal 기본 콘텐츠

기존 크레딧의 “Native Twinmotion Trees 미포함” 문구는 옛 GLB revision 5에 관한 설명입니다. 이후 식생 복구 manifest와 `package_recovered_vegetation.py`에는 **원래 Twinmotion 식생**의 메시·재질·배치를 BaseCamp/Lake Datasmith에 포함한 기록이 있습니다.

확인된 식생 이름은 Banyan 계열 `FicusBenghalensis`, Austrian Pine 계열 `PinusNigra`, Clovers 01/02, Dandelion, Field Scabious, Lawn, Tall Grass 01/02, Weed 02, Yarrows입니다. 출처 증거는 상위 작업 폴더의 `assets/native_twinmotion_export/native_vegetation_manifest.json`, `source/package_recovered_vegetation.py`, `source/validate_recovered_vegetation_ue54.py`입니다. 위치 표식 생성 스크립트는 가이드용이며 최종 나무 모델의 창작 출처가 아닙니다.

프로젝트의 `Content/Twinmotion/`, `Content/StarterContent/`, First Person 템플릿 콘텐츠는 Epic/Twinmotion/Unreal 유래 콘텐츠로 관리합니다. CC0 또는 프로젝트 독자 저작물로 재분류하지 않습니다. 개별 라이브러리 항목의 취득 당시 라이선스와 원본 공유 가능 범위는 이 파일 감사에서 전수 확인하지 않았습니다. 각 항목에 적용되는 조건이 우선하며, 비공개 저장소도 원본 공유 규정을 따라야 합니다. [Epic 콘텐츠 약관](https://www.unrealengine.com/eula/content), [Unreal Engine 약관](https://www.unrealengine.com/eula/unreal)

## 이 프로젝트에서 제작한 부분

- 지형, 길, 부두, 난간·울타리, 전구 장식, 벤치 및 일부 해안 형상: `source/build_scene.py` 등 기존 제작 기록.
- 주방·세면대·수로·장작 랙·분리수거함: `source/camp_facilities.py`. 일부 목재 재질은 위 CC0 Weathered Planks 재사용.
- 의자 연결 프레임·가루 통·집기용 장작 배치·낚싯대와 부속·이정표: `source/build_interaction_assets.py`와 후속 편집 기록. 기존 외부 에셋을 재사용한 부분은 위 크레딧 유지.
- **붕어를 참고한 민물고기와 찌**: `Blender/Lake_Fishing/prepare_assets.py`와 `asset_manifest.json`은 외부 모델·텍스처 없이 자체 형상과 절차적 텍스처로 제작했다고 명시합니다. 에셋은 `SM_Freshwater_CrucianCarp`, `SM_Fishing_Bobber`이며, 과학적 종 식별 모델이 아닌 미술적 근사입니다. `source/setup_lake_fishing.py`에서 UE 가져오기와 12마리 물고기 무리 배치를 확인했습니다.
- 손·낚싯대 OSC, 모닥불 반응, 착석, 레벨 이동, 야간 전시 시간 및 물고기 무리 동작: 이 저장소 `Plugins/ForestCampInteraction/Source/`의 프로젝트 C++ 코드.

위 제작 스크립트의 상당수와 원본 Blender 파일은 UE 프로젝트 밖에 있어 이 저장소에는 포함되지 않습니다. 이 문서는 출처 기록을 전달하며 원본 재제작 환경 전체를 제공하는 문서는 아닙니다.
