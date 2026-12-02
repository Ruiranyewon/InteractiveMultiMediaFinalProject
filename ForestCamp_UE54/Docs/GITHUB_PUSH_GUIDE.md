# ForestCamp UE 5.4 — 비공개 GitHub 협업 안내

공유 대상은 기존 **`Ruiranyewon/InteractiveMultiMediaFinalProject` 저장소의 `main` 브랜치**입니다. 저장소를 Private으로 운영하며 UE 프로젝트는 그 안의 **`ForestCamp_UE54/` 하위 폴더**에 둡니다. 기존 두 커밋과 루트 `README.md`·`nature.tm`을 보존하고, 기존 이력 뒤에 UE 프로젝트를 추가합니다. 이 문서는 실행 절차이며 실제 업로드 완료 여부는 작업 결과로 확인합니다.

```text
InteractiveMultiMediaFinalProject/   ← Git 저장소 루트
├── README.md                       ← 기존 파일 보존
├── nature.tm                       ← 기존 파일 보존
└── ForestCamp_UE54/                 ← UE 프로젝트 루트
    ├── README.md
    ├── ForestCamp_UE54.uproject
    ├── .gitignore
    ├── .gitattributes
    ├── Config/
    ├── Content/
    ├── Plugins/
    ├── Docs/
    └── Scripts/
```

새 저장소 초기화, 원격 주소 재등록, force push, 기존 이력 재작성은 하지 않습니다. 기존 저장소를 clone한 작업 폴더에 UE 프로젝트를 추가합니다. 로컬 상위 작업 폴더의 Twinmotion·Blender·Datasmith 원본과 백업 전체를 복사하지 않습니다.

## 1. 공유 범위와 현재 준비 상태

| 포함 | 제외 / 별도 보관 |
|---|---|
| `.uproject`, `Content/` 전체, 안전한 `Config/` 템플릿 | 로컬 `Config/DefaultEngine.ini` |
| `Plugins/ForestCampInteraction/Source/` 및 `.uplugin` | 모든 `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` |
| `Docs/`, `Scripts/`, 프로젝트 작업 규칙 | `Revisions/`, IDE 개인 설정, 로컬 인증 파일 |
| `.uasset`·`.umap`은 Git LFS | 엔진 설치본, 외부 HostProject, 이전 빌드 복제본 |

위 표의 경로는 모두 `ForestCamp_UE54/` 기준입니다. UE 하위 폴더의 `.gitignore`·`.gitattributes`는 해당 폴더 안에 적용되며 기존 루트 `nature.tm`의 추적 방식이나 이력을 바꾸지 않습니다.

2026-12-03 감사 시 UE 프로젝트의 생성물을 제외한 후보는 약 **1.885 GiB / 1,761개 파일**이었습니다. `.uasset` 1,708개, `.umap` 3개가 대부분이며, 가장 큰 단일 에셋은 약 76.68 MiB였습니다. 이후 최적화나 문서 추가에 따라 수치는 달라질 수 있습니다. 기존 저장소의 `nature.tm` 및 이전 이력 용량은 이 수치에 포함하지 않습니다.

UE에서 실행하는 데 필요한 가져온 에셋은 `ForestCamp_UE54/Content/`에 있습니다. 로컬 원본 Twinmotion/Blender/Datasmith 작업 폴더는 이번 UE 추가 범위 밖입니다. 기존 루트 `nature.tm`은 그대로 보존하며, 현재 UE 작업의 최종 원본과 같은 파일이라고 가정하지 않습니다. 원본 재가져오기까지 함께 할 팀원에게는 해당 원본 전달 및 경로 지정이 필요합니다. 과거 보고서에 적힌 작성자 컴퓨터의 절대경로는 팀원의 실행 경로로 사용하지 않습니다.

## 2. 로컬 설정과 공유 설정

`Config/DefaultEngine.ini`에는 기존 Android File Server 인증 설정이 있어 **정확히 이 파일만 Git에서 제외**합니다. 실제 작업 설정은 변경하지 않았습니다.

- 공유 파일: `Config/DefaultEngine.template.ini`
- 로컬 실행 파일: `Config/DefaultEngine.ini`
- 생성 도구: `Scripts/setup_local_config.py`

템플릿에는 인증 토큰이 없고 Android File Server의 `bEnablePlugin`과 `bAllowNetworkConnection`만 `False`로 변경했습니다. 시작 레벨, 게임 모드, 렌더 설정은 보존합니다. Android File Server는 Android 기기 파일 전송용이며 손·낚싯대의 OSC 플러그인 설정과 별개입니다.

**처음 clone한 팀원은 UE를 열기 전에** 저장소 안의 `ForestCamp_UE54/` 폴더에서 실행합니다.

```sh
python3 Scripts/setup_local_config.py
```

Windows Python Launcher에서는 `py -3 Scripts/setup_local_config.py`를 사용할 수 있습니다. 기존 로컬 파일이 있으면 도구는 읽거나 덮어쓰지 않습니다. 설정을 팀에 공유할 때는 안전한 템플릿을 검토해 수정합니다. 기존 팀원의 로컬 파일은 자동 갱신되지 않으므로 필요한 설정만 직접 반영합니다. **로컬 `DefaultEngine.ini`를 `git add -f`로 강제 추가하지 않습니다.**

## 3. 무료 용량과 에셋 사용 조건

GitHub Free의 현재 Git LFS 포함량은 저장 공간 **10 GiB**, 다운로드 대역폭 **10 GiB**이며, 단일 LFS 파일 한도는 **2 GB**입니다. 초기 약 1.9 GiB는 다른 저장소의 사용량이 없다면 포함량 안에 들어갑니다. 전체 clone 5회면 약 9.4 GiB의 다운로드를 사용할 수 있으므로 팀원 수와 기존 사용량을 먼저 확인합니다. 변경된 바이너리는 새 버전 전체가 저장 용량에 추가됩니다. 무료 범위를 유지하려면 소유자 계정의 LFS 예산을 **$0**으로 두고 사용량을 확인합니다. 한도 초과 시 LFS 사용이 차단될 수 있습니다. [GitHub LFS 요금·포함량](https://docs.github.com/en/billing/concepts/product-billing/git-lfs), [파일별 한도](https://docs.github.com/en/repositories/working-with-files/managing-large-files/about-git-large-file-storage)

일반 Git은 50 MiB 초과 파일에 경고하고 100 MiB 초과를 차단합니다. `.gitattributes`는 크기와 관계없이 모든 `.uasset`·`.umap`을 LFS로 관리하도록 준비했습니다. [GitHub 대용량 파일 제한](https://docs.github.com/en/repositories/working-with-files/managing-large-files/about-large-files-on-github)

저장소는 **Private**으로 유지하고 실제 프로젝트 협업자에게만 권한을 부여합니다. 무료 에셋도 원본 재배포가 무제한 허용되는 것은 아닙니다. Twinmotion·Epic 콘텐츠에는 각 콘텐츠의 이용 조건이 적용되며, Epic Content License Agreement의 원본 공유 범위는 제한되어 있습니다. 비공개 설정만으로 모든 수신자에게 원본 공유 권한이 생기지는 않습니다. 각 협업자가 적용 라이선스에 따라 접근 가능한지 확인합니다. [Epic 콘텐츠 약관 §4–5](https://www.unrealengine.com/eula/content)

확인 가능한 기존 크레딧과 최신 식생·물고기 생성 기록은 [ASSET_PROVENANCE.md](ASSET_PROVENANCE.md)에 정리했습니다. 이 기록은 각 `.uasset`의 라이선스를 전수 판정한 결과는 아닙니다. 전체 저장소에 일괄 MIT 등 별도 라이선스를 부여하지 않습니다.

## 4. 소유자의 첫 업로드 순서

아래는 기존 저장소에 UE 프로젝트를 처음 추가하는 절차입니다. 인증 토큰을 URL이나 명령문에 넣지 않습니다.

1. [Git LFS 설치 안내](https://docs.github.com/en/repositories/working-with-files/managing-large-files/installing-git-large-file-storage)에 따라 Git LFS를 설치하고 `git lfs version`으로 확인합니다.
2. 기존 `Ruiranyewon/InteractiveMultiMediaFinalProject`의 공개 범위가 **Private**인지 확인합니다. LFS 잔여 용량과 $0 예산도 확인합니다.
3. UE 에디터를 저장하고 닫습니다. 별도의 작업 위치에서 기존 `main`을 clone합니다. 이미 올바른 clone이 있다면 그 폴더를 사용합니다.

```sh
git clone --branch main git@github.com:Ruiranyewon/InteractiveMultiMediaFinalProject.git
cd InteractiveMultiMediaFinalProject
git lfs install --local
git lfs pull
git status --short
```

4. 원본 UE 프로젝트에서 위 공유 범위의 파일을 clone 안의 `ForestCamp_UE54/`에 복사합니다. 숨김 파일 `.gitignore`·`.gitattributes`·`.cursor/rules/`도 포함합니다. 생성물과 로컬 `Config/DefaultEngine.ini`는 복사하지 않습니다. 기존 루트 `README.md`·`nature.tm`을 덮어쓰지 않습니다. UE의 README는 `ForestCamp_UE54/README.md`로 둡니다.
5. **Git 저장소 루트**에서 아래를 확인합니다.

```sh
git check-ignore ForestCamp_UE54/Config/DefaultEngine.ini
git check-attr filter -- ForestCamp_UE54/Content/Maps/L_BaseCamp.umap
```

첫 검사는 `ForestCamp_UE54/Config/DefaultEngine.ini`, 두 번째는 `filter: lfs`를 출력해야 합니다. 그런 다음 공유 범위를 명시하여 준비합니다. 아래 목록은 기존 루트 파일이나 과거 프로젝트 로그·완료 보고서를 추가하지 않습니다.

```sh
git add -- ForestCamp_UE54/.gitignore ForestCamp_UE54/.gitattributes \
  ForestCamp_UE54/README.md ForestCamp_UE54/ForestCamp_UE54.uproject \
  ForestCamp_UE54/Config ForestCamp_UE54/Content ForestCamp_UE54/Plugins \
  ForestCamp_UE54/Docs ForestCamp_UE54/Scripts ForestCamp_UE54/AGENTS.md \
  ForestCamp_UE54/.cursor/rules
```

위 목록에는 상시 최적화 규칙인 `.cursor/rules/`도 포함됩니다. 다음 검사에서 로컬 `DefaultEngine.ini`와 생성물 경로가 stage되어 있지 않은지 확인합니다.

```sh
git status --short
git diff --cached --stat
git ls-files ForestCamp_UE54/Config/DefaultEngine.ini
git diff --cached --name-only -- README.md nature.tm
git lfs ls-files
git lfs fsck
```

로컬 `DefaultEngine.ini`의 `git ls-files` 결과와 루트 `README.md`·`nature.tm`의 staged 변경 목록은 모두 비어 있어야 합니다. 전체 staged diff에는 민감 값이 있을 수 있으므로 검사를 통과하기 전에 로그나 채팅으로 복사하지 않습니다. 안전 템플릿·에셋 크레딧·QA 결과를 검토한 뒤 기존 이력에 새 커밋을 더하고 push합니다.

```sh
git commit -m "Add ForestCamp UE 5.4 project"
git push origin main
```

`origin`은 clone할 때 설정된 기존 저장소를 그대로 사용합니다. 원격에 새 커밋이 생겨 push가 거부되면 먼저 그 변경을 받아 통합하고 다시 검사합니다. force push로 덮어쓰지 않습니다. SSH 설정이 없다면 clone에 `https://github.com/Ruiranyewon/InteractiveMultiMediaFinalProject.git`을 사용하고 별도 로그인 절차를 따릅니다. 저장소 공개 전환 및 Public fork는 이 전달 범위에 포함되지 않습니다.

## 5. 팀원의 clone 및 플러그인 빌드

팀원은 Git LFS, UE **5.4.4**, C++ 빌드 도구를 먼저 설치합니다. 바이너리 에셋을 일반 ZIP만으로 받으면 LFS 포인터만 포함될 수 있으므로 Git clone을 기본으로 합니다.

```sh
git lfs install
git clone --branch main git@github.com:Ruiranyewon/InteractiveMultiMediaFinalProject.git
cd InteractiveMultiMediaFinalProject
git lfs pull
cd ForestCamp_UE54
python3 Scripts/setup_local_config.py
```

현재 프로젝트는 루트 `Source/`가 없는 Blueprint 프로젝트이지만 `ForestCampInteraction`은 **C++ 런타임 플러그인**입니다. 작성자의 Mac 바이너리는 저장하지 않으므로 팀원 플랫폼에서 빌드해야 합니다. 엔진 내장 `OSC`, `EnhancedInput`, `DatasmithImporter`, `PythonScriptPlugin`, `EditorScriptingUtilities`를 사용합니다. 별도 유료 플러그인은 필요하지 않습니다. 소스 플러그인 구조와 UBT 관계는 [UE 5.4 플러그인 문서](https://dev.epicgames.com/documentation/en-us/unreal-engine/plugins-in-unreal-engine?application_version=5.4)를 참고합니다.

아래는 설치된 UE의 `RunUAT BuildPlugin`으로 임시 HostProject를 자동 생성하여 **에디터용 플러그인**을 빌드하는 절차입니다. 기존 작성자 외부 HostProject는 필요하지 않습니다. **이 절차의 새 컴퓨터·클린 클론 검증은 아직 수행하지 않았습니다.** 기존 성공 기록은 작성자의 Mac arm64 에디터 빌드이며 Windows 실행·패키징 검증과 다릅니다.

Mac Apple Silicon 예시 — **UE 프로젝트 폴더 `InteractiveMultiMediaFinalProject/ForestCamp_UE54/`**에서 실행하고 엔진 설치 경로를 맞춥니다.

```sh
FC_PROJECT="$(pwd)"
FC_ENGINE="/Users/Shared/Epic Games/UE_5.4"
FC_PLUGIN_BUILD="$(mktemp -d "${TMPDIR:-/tmp}/ForestCampPlugin.XXXXXX")"
"$FC_ENGINE/Engine/Build/BatchFiles/RunUAT.sh" BuildPlugin \
  -Plugin="$FC_PROJECT/Plugins/ForestCampInteraction/ForestCampInteraction.uplugin" \
  -Package="$FC_PLUGIN_BUILD" -NoTargetPlatforms -Architecture_Mac=arm64
```

명령이 성공한 경우에만 생성 바이너리를 로컬 플러그인으로 복사합니다.

```sh
mkdir -p Plugins/ForestCampInteraction/Binaries
cp -R "$FC_PLUGIN_BUILD/Binaries/." Plugins/ForestCampInteraction/Binaries/
```

Windows PowerShell 예시 — 같은 **UE 프로젝트 폴더**에서 실행합니다. Python 설치에 따라 위 설정 생성 명령은 `py -3`로 실행합니다.

```powershell
$FCProject = (Get-Location).Path
$FCEngine = 'C:\Program Files\Epic Games\UE_5.4'
$FCPluginBuild = Join-Path $env:TEMP ('ForestCampPlugin-' + [guid]::NewGuid())
& "$FCEngine\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin `
  "-Plugin=$FCProject\Plugins\ForestCampInteraction\ForestCampInteraction.uplugin" `
  "-Package=$FCPluginBuild" -NoTargetPlatforms
if ($LASTEXITCODE -ne 0) { throw 'Plugin build failed; inspect the build log.' }
New-Item -ItemType Directory -Force 'Plugins\ForestCampInteraction\Binaries' | Out-Null
Copy-Item "$FCPluginBuild\Binaries\*" 'Plugins\ForestCampInteraction\Binaries' -Recurse -Force
```

`BuildPlugin`은 지정한 `-Package` 폴더 내용을 정리하므로 위와 같이 **새 임시 폴더**만 사용합니다. 프로젝트·원본 플러그인·다른 작업 폴더를 출력 위치로 지정하지 않습니다. `-NoTargetPlatforms`는 에디터 빌드용이며 전시 실행 파일 패키징 완료를 의미하지 않습니다. 소스를 수정한 뒤에도 플러그인을 다시 빌드합니다.

UE 5.4의 Windows 공식 조합은 VS 2022 17.4 이상(17.8 권장)입니다. Mac은 UE 5.4 호환 Xcode/SDK 조합을 사용합니다. 최신 Xcode가 오래된 UE 5.4에서 자동으로 지원되는 것은 아닙니다. 작성자의 과거 빌드에는 최신 Apple SDK 범위에 대한 임시 우회가 있었으며 이를 팀원용 자동 설치 단계로 복제하지 않습니다. SDK 검사가 실패하면 호환 개발 도구를 선택하고 빌드 로그를 확인합니다. [Windows 개발 환경](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?application_version=5.4), [Mac 개발 환경](https://dev.epicgames.com/documentation/en-us/unreal-engine/macos-development-requirements-for-unreal-engine?application_version=5.4)

빌드 후 `ForestCamp_UE54.uproject`를 UE 5.4.4로 엽니다. 기본 레벨은 `L_BaseCamp`이며 `L_Lake`·`L_Hill_Test`는 별도 레벨입니다. 모듈 누락 경고가 나면 플러그인을 끄고 저장하지 말고 빌드 결과와 엔진 버전을 먼저 확인합니다.

## 6. 함께 작업할 때

- `.umap`·`.uasset`은 텍스트처럼 자동 병합되지 않습니다. 같은 레벨/블루프린트를 동시에 수정하지 않도록 담당을 나눕니다.
- 작업 전에 pull, 변경 후 에디터 저장, staged 파일 확인, 커밋 순으로 진행합니다. 생성물과 로컬 설정은 커밋하지 않습니다.
- 공유 설정 변경은 템플릿에도 반영합니다. 개인 OSC 네트워크 주소나 장치 설정은 공유 전에 검토합니다.
- 기존 BaseCamp/Lake 인터랙션 및 야간 시간 테스트 통과와 실제 기기 성능은 별개입니다. 목표 FPS·8시간 연속 실행·실물 웹캠/아두이노 연결·클린 클론 빌드는 각각 검증 결과를 기록합니다.
- 원본 에셋 라이선스/크레딧, 실제 Git LFS 업로드, 새 컴퓨터 빌드 검증이 끝나기 전에는 전달 완료로 표시하지 않습니다.
