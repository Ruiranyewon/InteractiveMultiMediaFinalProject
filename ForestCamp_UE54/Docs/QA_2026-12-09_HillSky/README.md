# Hill Sky QA 증거 — 2026-12-09

이 폴더는 **별도 OSC 브랜치 통합 전 canonical Hill 하늘 수정본**의 검사 결과 사본입니다. 이후 OSC 통합본의 통과 증거로 사용하지 않습니다. 설명과 수치 해석은 [하늘 수정 기록](../HILL_SKY_REVISION_2026-12-09.md)을 따릅니다.

- `hill_selftest.json`: 실제 렌더 실행 Hill 139개 검사, 실패 0. `last_execution_summary.json`이 해당 실행의 rendered·exit_code를 기록합니다.
- `interaction_selftest.json`, `night_clock_selftest.json`, `lake_fishing_selftest.json`, `return_selftest.json`: 각각 78·16·87·86개 검사, 실패 0.
- `review_*__review.json`: 1280×720·1280×800·640×480의 4장 촬영, 시계·좌표·렌더 복원 기록입니다.
- `performance__*_metrics.json`: 각각 300프레임 중 첫 60을 제외한 240프레임의 짧은 측정입니다. `performance__keep_world.json`, `performance__suppressed.json`은 런타임 완료 보고서입니다.
- `content_integrity.json`: 콘텐츠 1,865파일 중 `L_Hill.umap`만 변경, 추가·삭제·보호 대상 변경 없음.
- `final_build_verification.json`: 두 빌드 target 성공, SDK 복원, 작업 사본 차이 없음.
- `evidence_manifest.json`: 복사한 각 원본의 task 상대 경로와 SHA-256입니다.

원본은 프로젝트 상위 작업 폴더의 `source/hill_sky_20261209/`에 있습니다. 공유 사본의 개인 절대 경로는 `<PROJECT_ROOT>`로 치환했습니다. 원시 로그·명령행은 포함하지 않았고, 성능 JSON의 `observed_mean_fps`는 매우 짧은 uncapped 구간을 실제 표시 FPS로 오해하지 않도록 사본에서 제외했습니다. 나머지 검사 결과와 측정값은 그대로입니다. 따라서 공유 JSON 자체의 SHA는 원본 SHA와 같지 않을 수 있습니다.

실제 웹캠·Arduino·QR 서비스 전체 연결과 실제 8시간 운영은 이 자동 검사로 검증하지 않았습니다. 빠른 시계 미리보기와 정상 전시 8시간 설정을 구분합니다.
