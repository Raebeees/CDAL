<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio: 창 하나에서 모드 포팅하거나 시작하기

> 이 페이지는 자동 번역이에요. [영어 원문](../STUDIO.md)이 기준이에요. 오류는 CDAL Discord의 #porting-help에 알려 주세요. 링크된 페이지는 한국어라고 적힌 것 외에는 영어예요.

CDAL Studio는 플레이어와 모드 작성자용 데스크톱 앱이에요. 플레이어는 [플레이어 화면](#플레이어-화면)에서 CDAL을 설치하고 업데이트하고 확인해요. 작성자용으로는 [기본 모드](#기본-모드와-고급-모드)가 있고, 선택지가 세 개 있어요: 내 AI 에이전트로 모드 포팅하기, 관리자에게 포팅 요청하기, 이미 CDAL 위에 있는 모드 등록하기. [AGENTS.md](../../../AGENTS.md), [PORTING.md](../../agents/PORTING.md), [모드 등록하기](ENROLL.md)(한국어)와 포트 스캔이 하는 일을 Python이나 터미널 없이 한곳에서 해요.

Public Beta 버전이에요. Studio는 모드 소스를 바꾸지 않아요: 소스를 읽고, 버튼을 눌렀을 때만 그 옆에 새 파일을 써요.

같은 검사를 하는 명령줄 버전 `cdal-studio`도 있어요. AI 코딩 에이전트와 스크립트가 쓸 수 있어요([명령줄](#명령줄)).

## 설치

1. CDAL [릴리스](https://github.com/cdal-dev/CDAL/releases) 페이지를 열고 가장 새 릴리스에서 `CDAL-Studio-<version>-setup.exe`를 내려받으세요. 0.7.1 이후 릴리스에 들어 있어요. 0.7.0 이전에서는 아래처럼 Studio를 직접 빌드하세요.
2. 실행하세요. Studio를 내 Windows 사용자에게만 설치하므로 관리자 권한이 필요 없고, 시작 메뉴에 추가돼요. 제안하는 폴더를 그대로 두세요: Studio의 어떤 것도 게임 폴더에 들어가지 않고, 들어가 있으면 준비 단계에서 경고해요.
3. 설치 프로그램은 아직 서명되지 않아서 Windows가 "Windows의 PC 보호"를 띄울 수 있어요. **추가 정보**를 클릭한 다음 **실행**을 클릭하세요(영어 Windows에서는 **More info**, **Run anyway**). 파일을 먼저 확인하려면 PowerShell에서 `Get-FileHash CDAL-Studio-<version>-setup.exe`의 결과를 릴리스의 `SHA256SUMS.txt`에 있는 해당 줄과 비교하세요.

각 다운로드가 들어가는 곳:

| 다운로드 | 위치 | 내용 |
|---|---|---|
| `CDAL-<version>.zip` | 게임의 `bin64`에 압축 해제 | `cdal.dll`과 `CDAL` 폴더: 플레이어도 설치하는 것 |
| `CDAL-BSX-<version>.zip` | 게임의 `bin64`에 압축 해제, BSX 플러그인과 Lua 스크립트에만 필요 | `BSX.asi`와 `BSX` 폴더 |
| `CDAL-SDK-<version>.zip` | `C:\CDAL-SDK`처럼 **게임 밖**의 별도 폴더에 압축 해제한 뒤, Studio에서 그 폴더를 고르기 | 모드 빌드용 헤더, `cdal.lib`, 문서, 도구 |
| `CDAL-Studio-<version>-setup.exe` | 실행하고 폴더는 그대로 두기 | Studio 앱 |

SDK는 절대 게임 폴더에 넣지 않아요: SDK의 `lib\cdal.dll`이 두 번째 `cdal.dll`이 되고, SDK의 `bsx` 폴더가 게임의 `BSX` 폴더와 섞여요. 이미 그렇게 됐다면 [SDK를 게임 안에 압축 해제했을 때](#sdk를-게임-안에-압축-해제했을-때)를 보세요.

같은 릴리스의 SDK zip에는 Studio의 명령줄인 `tools\cdal-studio.exe`가 들어 있어요([명령줄](#명령줄)). 앱이 아니에요: 창이 없고, 더블클릭하면 설치된 앱을 열거나, 앱이 없으면 어디서 받는지 알려 줘요. SDK의 `tools\README.txt`에 각 도구가 무엇인지 적혀 있어요.

Windows 10 또는 11에서 Studio를 직접 빌드하려면:

1. [Rust](https://rustup.rs)와 [Node.js 22](https://nodejs.org)를 설치하세요. Rust 버전은 저장소의 `rust-toolchain.toml`이 정해요.
2. [Tauri 사전 요구 사항](https://v2.tauri.app/start/prerequisites/)을 설치하세요: Visual Studio 2022 C++ 빌드 도구예요. WebView2는 Windows 10과 11에 이미 들어 있어요.
3. 터미널에서 저장소의 `studio/app` 폴더로 가서 실행하세요:
   ```
   npm ci
   npm run tauri build
   ```
4. 설치 프로그램은 저장소 루트의 `target/release/bundle/`에 있어요(setup `.exe`는 `nsis/`, `.msi`는 `msi/`). 앱 단독 파일은 `target/release/cdal-studio-app.exe`예요.

Studio 자체를 작업할 때는 `npm run tauri dev`가 실시간 새로 고침으로 실행해요.

Command Center가 있는 관리자 PC에서는 **CDAL app update** 작업이 Studio를 바꾸는 `main` 병합마다 Studio를 다시 빌드하고 설치해요.

## 플레이어 화면

새로 설치한 Studio는 이 화면으로 열려요. Studio에서 이미 모드 작업을 했다면 작성자 도구로 열려요. 사이드바의 **모드 제작자 도구**와 **플레이어 화면**으로 서로 바꿀 수 있고, Studio가 선택을 기억해요.

- **홈**은 Steam에서 게임을 찾고 다음에 할 일 하나만 보여 줘요: **CDAL 설치**, **업데이트**, 또는 할 일 없음. 게임에 ASI 로더가 없으면 공식 Ultimate ASI Loader를 추가해요. 이미 있는 로더는 절대 바꾸지 않아요. 사용 중인 게임 버전에 CDAL이 아직 준비되지 않았으면 빨간색으로 알려 줘요.
- **CDAL을 쓰는 내 모드**에는 CDAL을 쓰는 내 모드가 [모드 상태 웹사이트](https://cdal-dev.github.io/status/mods.html)의 결과와 함께 나와요. **작동**은 모드에 필요한 주소가 CDAL에 있다는 뜻이지, 게임 안에서 시험했다는 뜻이 아니에요.
- **더 보기**에는 버전, 주소 자동 업데이트, BSX 오버레이 스위치, **복구**, **제거**가 있어요. BSX와 Lua만 제거하거나 CDAL까지 제거할 수 있어요. 다른 모드와 ASI 로더는 그대로 있어요.
- **진단**은 플레이할 때 있었던 일을 보여 줘요: 비정상 종료, 멈춤, 실행된 모드, 꺼져 있던 기능. **보고서 복사**로 Discord용으로 복사해요.

설치, 업데이트, 제거하기 전에 게임을 닫으세요.

## 기본 모드와 고급 모드

작성자 도구는 **기본 모드**로 열려요. 대부분의 작성자에게 필요한 것만 보여 줘요:

1. **홈**에는 선택지가 세 개 있어요:
   - **내 AI 에이전트로 포팅.** 모드 소스 폴더를 고르세요. Studio가 소스를 읽고 모든 주소를 CDAL에 맞춰 본 뒤, **포팅**에서 모드 복사본 안에 AI 에이전트를 시작해요([다음: 포팅하기](#다음-포팅하기)).
   - **CDAL 관리자에게 포팅 요청.** GitHub에서 **Port my mod** 양식을 열어요([We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)).
   - **내 모드 등록.** 이미 CDAL 위에 있는 모드용이에요: 폴더를 고르면 Studio가 **등록**을 열어요([5. 배포](#5-배포)).

   그 아래의 작은 링크로 AI 없이 포팅하거나, 새 모드를 시작하거나, 빌드된 `.asi`를 읽을 수 있어요. 게임에 CDAL이 없는 것 같은 내 PC의 문제는 홈 맨 위에 **보여 주세요**와 함께 나오고, 누르면 준비가 열려요. 그 아래 한 줄은 게임 업데이트 후 무슨 일이 생기는지 알려 주고, [게임이 업데이트되면](GAME_UPDATES.md)(한국어) 링크가 있어요. 선택지 위에 마우스를 올리면 자세한 설명이 나와요.
2. **포팅**은 세부 정보를 뺀 매핑이에요: 모드가 쓰는 게임 주소 중 몇 개가 CDAL에 있는지, **게임에서 사라짐** 또는 **아직 CDAL에 없음**인 주소 전부와 그 파일과 줄, 아직 CDAL에 없는 주소를 위한 **ID 찾고 요청하기**, 그리고 **다음: 포팅하기**가 있어요.
3. **검사**는 내가 손봐야 할 줄만 보여 줘요. 통과한 줄은 **보기**가 달린 한 줄로 접혀요. 그 아래의 **빌드**와 **게임에 넣기**가 포팅한 모드를 빌드해서 `bin64`에 복사해요([빌드해서 게임에 넣기](#빌드해서-게임에-넣기)).
4. **등록**은 소스의 `require()` 호출에서 기능을 읽고(`cdal::Feature`가 있으면 그 이름으로, 포팅 전이면 포팅의 계획에서), 내 게임 빌드에서의 상태와 **등록 코드 복사하고 Discord 열기**를 보여 줘요: 한 줄짜리 코드가 클립보드에 들어가고 #mod-status에 붙여 넣으면 돼요. 다른 방법은 **GitHub 양식 사용**이에요([모드 등록하기](ENROLL.md), 한국어). 선택 사항인 Discord 사용자 ID는 **옵션 더 보기** 아래에 있어요. 마우스를 올리면 내 ID를 찾는 방법이 나와요.
5. **Lua 스크립터**(도구 아래)는 기본 모드에서도 BSX Lua 편집기, Visual Flow 빌더, 트윅 팩 편집기를 엽니다. 생성된 hook을 사용하려면 Changes 승인이 필요해요. hook을 사용할 수 없으면 스크립트 로그를 확인하세요. 기존 흐름에도 이 검사를 적용하려면 다시 컴파일하세요.
6. **마지막 게임 실행**(도구 아래)은 기본 모드로도 `bin64` 폴더로 최신 또는 보관한 CDAL 세션, 크래시/응답 중단 노트, 꺼진 기능, 중복 ASI, 외부 훅, 로그 끝부분을 로컬로 확인합니다.

**고급 모드**에서는 아래의 모든 것이 보여요: 다섯 단계 전부, ID 브라우저, 실시간 로그, 인스펙터, 스캔 개수, **ID 추가**가 있는 기능 카드, 계획, 기능별 C++, 스캔 보고서, **계획을 모드 폴더에 저장**, 등록 JSON, 모든 게임 빌드에서의 상태. 사이드바 아래나 설정의 **고급 모드**로 켜세요. Studio가 선택을 기억해요. 두 모드는 똑같이 스캔해요.

## 다섯 단계 (고급 모드)

창 왼쪽에 다섯 단계가 있어요. 점이 각 단계의 상태를 보여 줘요: 빨간색은 고칠 것이 있다는 뜻이고, 초록색은 끝났다는 뜻이에요. 언제든 아무 단계로 돌아갈 수 있어요.

### 1. 준비

Studio는 아무것도 묻지 않고 컴퓨터를 검사해요:

- **게임.** Steam으로 `CrimsonDesert.exe`를 찾고, 파일 자체에서 게임 빌드(예: `1.0.0.3576`)와 읽은 폴더를 알려 줘요. 이건 디스크에 있는 빌드예요: Steam이 게임 업데이트를 아직 설치하지 않았다면 이전 빌드이고, Studio는 자기가 아는 더 새 빌드를 알려 줘요. 내 Studio가 만들어진 뒤에 나온 빌드는 게임 안의 CDAL 데이터로 이름을 알려 줘요. 그 데이터는 `Update CDAL.cmd`가 최신으로 유지해요. Steam에서 게임이 여러 폴더에 있으면 Studio는 첫 번째를 읽고 전부 보여 줘요. 실제로 플레이하는 `bin64`를 고르세요.
- **CDAL.** `cdal.dll`이 설치되어 있고 `CDAL/` 데이터가 이 게임 빌드를 정확히 다루는지 검사해요. `cdal.dll` 버전을 Studio가 만들어질 때의 CDAL 릴리스와 비교해요: 더 오래됐으면 경고와 업데이트 방법을 보여 주고(`bin64\CDAL`에서 `Update CDAL.cmd`를 실행하고 `Y`로 답하거나, 최신 `CDAL-<version>.zip`을 직접 `bin64`에 압축 해제하세요. 0.7.0 이전의 `Update CDAL.cmd`라면 직접 해야 해요), 더 새로우면 그렇다고 적어 줘요.
- **ASI 로더와 BSX.** 설치되어 있는지 확인해요. 로더는 파일 안의 이름으로 알아보고, `bin64`의 모드를 로드하지 못하게 하는 설정이 있으면 알려 줘요(BSX는 BSX 플러그인과 Lua 스크립트에 필요하며, BSX 플러그인이 없거나 게임 빌드에 검증된 BSX 훅이 없으면 경고해요). 이 페이지의 **BSX 설정**에서 `[BSX]` / `[Lua]` / `[Overlay]` INI 옵션(`Delay` 0-3600초, `Gamepad`, `UncheckedBuild` 포함, 툴팁 제공)을 바꿀 수 있으며, 대부분은 게임 재시작이 필요해요.
- **CDAL SDK.** 압축을 푼 `CDAL-SDK-<version>.zip`이에요. 새 C++ 프로젝트와 BSX 프로젝트는 헤더와 `cdal.lib` 때문에 SDK가 필요해요. Studio는 SDK 버전을 읽고, Studio가 아는 CDAL보다 오래됐거나 게임의 `cdal.dll`보다 새로우면 경고해요(새로우면 테스트할 수 없는 기능에 맞춰 빌드하게 돼요).
- **어디에 무엇이 있는지.** SDK의 파일이 `bin64`에 있거나, 고른 SDK 폴더가 게임 폴더 안에 있거나, Studio 자체가 거기 설치되어 있으면 경고해요. 홈에도 **보여 주세요**와 함께 나와요.
- **Studio의 ID 목록.** Studio는 빌드될 때의 CDAL ID 목록을 갖고 있고, 하루에 한 번 GitHub에 있는 CDAL 데이터 릴리스에서 최신 목록을 알아서 받아 와요(**설정 > ID 카탈로그 > GitHub에서 업데이트**를 누르면 바로 받아 와요). GitHub가 익명 요청을 제한하면 Studio가 이유를 알려 주며, [GitHub CLI](https://cli.github.com)로 로그인할 수 있어요. CDAL 데이터가 그 목록이 모르는 게임 빌드를 다루면 Studio가 그렇게 알려 줘요. 최신 SDK를 골라도 돼요: Studio가 다시 시작하지 않아도 SDK의 더 새 목록을 알아서 써요.
- **Python과 GitHub CLI.** 선택 사항이에요. 요청 도구와 주소 팩 도구만 Python이 필요해요.

실패한 검사는 문제를 알려 주고, 고치거나 방법을 보여 주는 버튼이 있어요: 게임 폴더 고르기, CDAL 릴리스 페이지 열기, SDK 폴더 고르기. Steam이 게임을 모르면(Steam 밖의 사본) `bin64` 폴더를 직접 고르세요.

CDAL을 `bin64`에 압축 해제하는 것처럼 Studio 밖에서 무언가를 고쳤나요? Studio 창으로 돌아오면 알아서 다시 검사해요.

검사 아래의 **bin64의 .asi 모드**에는 게임에 설치된 모든 모드가 나와요. 이미 CDAL을 거치는 모드는 초록색이에요. 모드를 클릭하면 무엇을 쓰는지 볼 수 있어요([.asi만 있나요?](#asi만-있나요)).

### 2. 시작

선택지가 두 개 있어요:

- **기존 모드 포팅.** 모드 소스 코드(C, C++, Rust, C#, Lua)가 있는 폴더를 고르거나, 어느 단계에서든 폴더를 Studio 창에 끌어다 놓으세요. Studio는 최근 폴더를 기억하고, 시작할 때 마지막 폴더를 다시 열어요.
  - GitHub나 Nexus Mods에서 받은 파일은 압축을 풀면 폴더 하나만 든 폴더가 되는 경우가 많아요(`My-Mod@1a2b3c4\My-Mod\src\...`). Studio는 안쪽 폴더를 열어서 경로가 `src\...`로 보여요.
  - Studio는 폴더 이름으로 모드 이름을 정해요: `Owner__My-Mod@1a2b3c4`와 `My-Mod-main`은 `My-Mod`가 돼요. 이름은 매핑에서 바꾸세요.
  - 옮겨졌거나 지워진 최근 폴더는 메시지와 함께 목록에서 빠져요.
- **.asi만 있나요?** [아래](#asi만-있나요)를 보세요.
- **새 모드 만들기.** 종류를 고르고 이름을 입력한 뒤 **프로젝트 만들기**를 누르세요:
  - **C++ 모드 (.asi):** 프로세스 검사, 작업 스레드, `cdal::init()`, 기능마다 `require()` 하나, 내 모드가 소유한 hook이 있는 CMake 프로젝트예요. `cdal.lib`를 링크하고 `cdal.dll`은 함께 배포하지 않아요.
  - **BSX 플러그인 (C):** 자기 ID를 나열하는 BSX 플러그인이에요. 그래서 BSX가 불러오기 전에 ID를 검사해요(`BSX.Overlay.UI/1`과 `BSX.World/1`을 쓰는 **HUD** 템플릿도 있어요).
  - **BSX Lua 스크립트:** `script.json`, `main.lua`, `settings.ini`예요(`basic`, `panel`, `gameplay`, `tweak_pack` 또는 `visual_flow` 템플릿). 컴파일러가 필요 없어요.

  각 프로젝트에는 README와 AI 에이전트용 AGENTS.md도 있어요. Studio는 이미 파일이 있는 폴더에는 쓰지 않아요.

#### .asi만 있나요?

빌드된 모드는 포팅할 수 없어요: 포팅은 소스 코드를 바꾸는 일인데, `.asi`에는 소스가 없어요. 하지만 Studio는 모드가 무엇을 쓰는지 알려 주고 소스까지 안내해 줄 수 있어요. 시작에서 **.asi만 있나요?**를 누르거나, `.asi`를 창에 끌어다 놓거나, 준비에서 모드를 클릭하세요. Studio는 파일을 읽기만 하고(실행하지 않아요) 다음을 보여 줘요:

- **이미 CDAL을 쓰는지**(`cdal.dll`을 불러오는지). 그렇다면 포팅할 게 없어요.
- **바이트 패턴.** 많은 모드는 게임에서 찾는 패턴을 `.asi` 안에 텍스트나 마스크가 붙은 바이트로 갖고 있어요. Studio는 각 패턴과 일치하는 CDAL ID, 지금 게임 빌드에서의 상태를 보여 줘요. ID에 지금 빌드의 주소가 없는 패턴은 모드에서도 실패할 가능성이 커요. 그러면 그 기능은 이 게임 버전에서 아마 고장 나 있어요.
- **hook 라이브러리**(MinHook, SafetyHook, Detours...), `CrimsonDesert.exe`를 확인하는지, 불러오는 DLL.
- **소스가 있을 만한 곳.** 파일 안에 적힌 GitHub와 Nexus Mods 링크예요. GitHub 링크가 있으면 **소스 받아서 포팅하기**가 소스를 `Documents\CDAL Studio\sources`에 내려받아 매핑에서 열어요. 다시 누르면 이미 있는 사본을 열어요.

링크가 없나요? 모드의 Nexus Mods 페이지에 소스 링크가 있는 경우가 많아요. 없으면 작성자에게 물어보세요. 소스가 없으면 [ID 요청 도구](../REQUEST_IDS.md)가 게임에서 모드를 실행해 모드가 쓰는 게임 주소를 기록해요. 남의 모드를 내가 쓰려고 포팅하는 건 괜찮아요. 포팅한 것을 공개하려면 원래 작성자의 허락이 필요해요.

### 3. 매핑 (포팅할 때만)

Studio는 소스에 포트 스캔을 실행해요. `python -m cdal_tools port-scan`과 같고, 1초도 걸리지 않아요. 주석만 있는 줄(`//`, 블록 주석 줄, `;`, `--`)은 세지 않아서, 예시 패턴이나 주석 처리한 hook 호출은 나오지 않아요. `#define` 줄은 세요. 그다음 이런 것을 보여 줘요:

- 코드에 있는 **각 바이트 패턴**과, 같은 바이트를 가진 CDAL ID, 모든 게임 빌드에서의 상태.
- CDAL 주소와 같은 **하드코딩된 주소**.
- MinHook, SafetyHook, Detours, `VirtualProtect`를 통한 **hook과 패치 호출**, 그리고 각각을 대신할 CDAL 레시피.
- **시작 검사**: `DllMain`이 프로세스를 확인하고 스레드를 시작하는지.
- **다른 프로그램**: 모드가 함께 가져오거나 불러오는 `.asi`나 DLL, 그리고 게임 파일의 해시나 버전 검사. 프로그램마다 **모드가 여러 부분으로 되어 있어요**가 그 소스가 어디 있는지 물어요: **폴더 선택…**은 그것을 복사본의 `parts/`에 넣어 에이전트가 한 번의 작업으로 둘 다 포팅하게 하고, **없어요**는 포팅되지 않은 것으로 기록해요([PORTING.md, 레시피 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)).

Studio는 찾은 것을 **기능**으로 묶어요. 각 hook 호출을 주소를 가져오는 패턴과 연결하고(같은 함수 안의 패턴, `target = ScanForX(); SafetyHookMid::create(target, ...)`처럼 그 함수가 호출하는 함수 안의 패턴, 또는 헤더의 `static const char* kApply = "48 8B ...";`와 hook 위치의 `FindPattern(kApply)`처럼 hook의 함수가 쓰는 이름 있는 상수나 `#define`으로 둔 패턴), 그 패턴을 hook의 기능에 넣어요. 나머지는 소스 파일별로 묶여요. 연결은 텍스트 일치일 뿐이니 확인하세요. 기능 이름을 바꾸거나, ID를 기능 사이에서 옮기거나, 자동 완성으로 ID를 추가하세요(Enter는 첫 번째 결과를 추가해요). 각 기능은 계획에서 `require({...})` 하나가 돼요. 다른 단계에 다녀와도 카드는 그대로 남아요. **다시 스캔**은 카드를 처음부터 다시 만들기 전에 물어봐요.

**함께 들어 있는 라이브러리 포함**은 `minhook/`, `safetyhook/`, `third_party/` 같은 폴더도 읽어요. 내 코드가 거기 있는 게 아니라면 꺼 두세요.

출력 탭에는 다음이 나와요:

- **계획:** PORTING.md처럼 기능 표와 단계.
- **C++:** 기능마다 `require()` 호출과, ID마다 `FunctionHook`, `MidHook` 또는 데이터 읽기. 소유자는 내 모드예요.
- **AI 에이전트:** 어떤 AI 코딩 에이전트에든 쓸 수 있는 프롬프트예요. 고른 CDAL SDK 폴더를 알려 주고, 에이전트에게 AGENTS.md와 계획을 따르라고 해요.
- **스캔 보고서:** 포트 스캔 보고서 전체.

**계획을 모드 폴더에 저장**은 거기에 `cdal-port-plan.md`, `cdal-port-features.cpp`, `cdal-port-ids.md`(각 ID가 무엇인지), `cdal-agent-prompt.txt`, `cdal-port-scan.md`를 써요. 다른 것은 바꾸지 않아요. 포트 스캔(여기와 `port-scan` 모두)과 검사는 이름이 `cdal-port-`나 `cdal-agent-`로 시작하는 파일을 건너뛰어요. 그 파일들은 패턴 이름을 담고 있지만 모드 코드가 아니니까요.

연속된 줄의 여러 문자열 리터럴로 쓴 패턴(`"48 8B 05 "` 다음 `"?? ?? ?? ??"`)은 컴파일러가 합치는 것처럼 패턴 하나로 읽어요. 패턴의 바이트가 은퇴한 코드 ID와, 같은 명령어에서 읽는 지금의 구조체 오프셋 둘 다와 일치하면, Studio는 그 코드를 사라진 것으로 봐요(오프셋은 hook 위치가 될 수 없어요).

CDAL ID가 없는 패턴은 두 상자에 나와요:

- **게임에서 사라짐:** 바이트가 은퇴한 ID와 일치해요. 지금 게임에는 그 코드가 더 이상 없어서, 모드의 이 부분은 포팅하든 안 하든 이미 동작하지 않아요. 패턴을 포팅하지 마세요: 그 부분을 은퇴한 ID의 설명이 가리키는 곳으로 옮기세요. **다음: 포팅하기** 후에 검사가 각각을 고치는 방법과 함께 보여 줘요(아래).
- **아직 CDAL에 없음:** 게임에는 아직 그 코드가 있지만 CDAL에 ID가 없어요. 다른 모드도 쓸 수 있는 주소라면 ID를 요청하세요([REQUEST_IDS.md](../REQUEST_IDS.md)): **ID 찾고 요청하기**가 SDK의 요청 도구(`tools\request-ids.ps1`)를 PowerShell 창에서 시작해요. 도구가 질문을 하고, 설치된 모드가 게임에서 쓰는 모든 주소를 기록하고, 요청서를 채워요. SDK 폴더(준비 또는 설정)와 Python이 필요해요. 내 모드만 필요한 주소는 내 주소 팩에 넣으세요([PACKS.md](../PACKS.md)).

#### 다음: 포팅하기

개수 아래 상자에 세 가지 방법이 있어요. **관리자에게 요청**은 모드 이름이 채워진 **Port my mod** 양식을 열어요. 나머지 두 방법은 모두 모드 옆에 복사본 `<folder>-cdal`(또는 `-cdal-2` 등)을 빌드 출력 폴더 없이 만들고 거기서 작업해요: 원래 폴더는 절대 바뀌지 않아요. 그다음 Studio가 복사본을 열어서 매핑과 검사가 복사본을 따라가요. 먼저 CDAL SDK 폴더를 고르세요(준비 또는 설정): 프롬프트에 그 폴더가 적히고, 빌드에도 필요해요.

**AI 에이전트와 함께.** Studio는 계획, 기능별 C++, 프롬프트, 스캔 보고서를 복사본에 넣고 거기서 에이전트를 시작해요. PC에서 찾은 에이전트마다 버튼이 나와요:

- **Claude Code**와 **Codex CLI**는 복사본 안에서 **CDAL port**라는 제목의 새 창으로 시작하고, 프롬프트 파일을 읽고 모드를 포팅하라는 요청을 이미 받은 상태예요.
- **Cursor**와 **VS Code**는 프롬프트를 클립보드에 넣은 채 복사본을 열어요: 에이전트 모드의 AI 채팅에 붙여 넣으세요.
- **다른 AI**는 복사본을 만들고 프롬프트를 복사해요. 파일을 편집할 수 있는 다른 도구에 쓰세요.

Studio가 할 일은 에이전트가 시작되면 끝나요. 포팅은 에이전트의 창에서 진행되고, 시간이 좀 걸릴 수 있어요: 질문에는 그 창에서 답하세요(Studio 뒤에 열렸다면 작업 표시줄에서 **CDAL port**를 찾으세요). Studio는 검사로 넘어가는데, 검사는 지켜보기만 해요: 에이전트가 파일을 저장할 때마다 복사본을 다시 검사해요. 에이전트는 마지막에 `cdal-port-handover.md`를 쓰고, 검사가 그것을 읽어요(아래). 에이전트가 끝나면 결과를 빌드하고 테스트하세요.

![Studio가 대신 설정해 주는 것을 보여 주는 에이전트 없이 탭](../img/porting/studio-port-without.png)

**에이전트 없이 ①(대신 설정해 주세요 ②).** Studio는 정답이 하나뿐인 부분을 복사본 안에서 해요:

1. `DllMain` 옆에 `cdal_port.cpp`와 `cdal_port.hpp`를 추가해요: 프로세스 검사, 기능이 처음 요청할 때의 `cdal::init()`(`DllMain`이 아니라 모드 자체의 스레드에서), 기능이 꺼진 이유를 로그에 남기는 `cdal_port::require(feature, {ids})`, hook 옵션용 `cdal_port::owner()`, 모드 옆의 `<mod>.cdal.log` 파일.
2. `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;`를 `DllMain`의 첫 줄로 만들어요.
3. 빌드에 CDAL을 추가해요: DLL을 빌드하는 첫 번째 `CMakeLists.txt`와, DLL을 빌드하는 모든 Visual Studio 프로젝트에 `cdal_port.cpp`, `CDAL_SHARED`, SDK의 `include` 폴더, `cdal.lib`를 넣어요. 다른 빌드 시스템이면 할 일 항목이 생겨요.

다른 것은 바뀌지 않아서, 복사본은 여전히 내 모드처럼 빌드되고 실행돼요. 남은 일은 **검사**의 **포팅 남음** 아래에 있어요: hook마다 항목 하나씩, 파일과 줄, 쓰는 패턴, 그것을 대신할 CDAL ID, 옛 호출 자리에 붙여 넣을 코드가 나와요. 코드에는 내 detour 이름과 원본을 담던 변수 이름이 들어가요. 옛 호출이 `if` 안에 있거나 `(void*)&MyDetour` 같은 캐스트로 넘겨도 마찬가지예요. `MH_Initialize` 같은 설정 호출은 별도 항목이에요: hook을 다 옮긴 뒤 지우세요. CDAL ID를 기다리는 항목은 내 항목과 따로 나와요. 마지막 항목인 옛 hook 라이브러리를 빌드에서 빼기는 hook 호출이 하나도 남지 않고 검사가 빌드 파일에서 MinHook, SafetyHook, Detours를 찾지 못하면 알아서 체크돼요.

각 `cdal_port::require("Feature", {...})`의 기능 이름은 검사가 기능 하나로 세는 단위이자 **등록**이 플레이어에게 보여 주는 이름이에요. 그러니 기능마다 고유한 이름을 붙이세요(Studio가 주는 코드는 계획의 기능 이름으로 시작해요). [.asi 모드를 CDAL로 옮기기](PORTING_GUIDE.md#방법-a-cdal-studio로)(한국어)에서 스크린샷과 함께 이 과정을 따라가요.

![게임에서 사라짐: 옛 hook, CDAL의 메모, 대체 코드](../img/porting/studio-check-gone.png)

게임에 더 이상 없는 코드를 쓰는 부분마다 **게임에서 사라짐** ① 아래에 항목이 생겨요. 은퇴한 ID에 대한 CDAL의 메모 ②(왜 사라졌는지, 지금은 무엇을 쓰는지)와 두 가지 해결 방법 중 하나가 함께 나와요:

- **대체할 것 쓰기.** 메모가 지금의 ID를 가리키면, 항목이 그 ID를 알려 주고 코드 ③을 줘요: hook할 수 있는 첫 번째 ID에 거는 hook(함수 안의 명령어라면 mid hook), 또는 메모가 전역 변수나 구조체 오프셋을 읽으라고 하면 읽기가 들어간 `require()`예요. 대체할 곳은 게임의 다른 위치이므로, 설명을 읽고 그 레지스터와 인수에 맞게 콜백을 다시 쓰세요.
- **다시 매핑해야 해요.** 그 코드를 다루는 지금의 ID가 아직 없으면, **새 위치 요청** ④이 GitHub에서 CDAL의 **ID 요청** 양식을 채워서 열어요: 옛 코드가 하던 일, 모드의 옛 패턴, 모드 이름이 들어가요. 거기에 모드가 하는 일을 덧붙여 제출하세요. 관리자가 지금 게임에서 같은 효과를 내는 위치를 찾아 ID를 추가해요. 다음 CDAL 데이터가 나오면 검사가 그 ID와 코드로 항목을 보여 줘요. 그때까지는 모드의 나머지가 동작하도록 그 기능을 `require()`로 꺼 두세요. 새로 스캔했을 때 옛 호출과 패턴이 더 이상 없으면 항목이 알아서 체크돼요. 코드는 설치 함수가 "꺼짐"일 때 `false`를 반환한다고 가정해요. 내 함수가 다르게 알린다면 거기에 맞게 바꾸고, 먼저 ID의 설명(레지스터, 오프셋)을 읽으세요.

### 4. 검사

이 단계를 열면, 그리고 모드 폴더에서 파일을 저장할 때마다 Studio가 AGENTS.md의 "Done means" 목록을 소스와 대조해 검사해요. 포팅하는 동안 편집기 옆에 이 단계를 열어 두고 빨간 줄이 초록색으로 바뀌는 걸 지켜보세요. **다시 검사**는 직접 실행해요. 목록:

- `DllMain`은 프로세스를 확인하고 스레드를 시작하기만 해요. Studio는 CDAL 빌드의 본문과 거기서 부르는 함수를 읽고, 거기 있으면 안 되는 호출을 하나하나 알려 줘요.
- 스레드가 `cdal::init()`을 호출하고 `cdal::last_error()`를 로그에 남겨요.
- 기능마다 모든 ID가 들어간 `require()`가 하나 있어요.
- 은퇴한 ID가 없어요. 내 게임 빌드에서 값이 없는 ID는 표시돼요.
- 게임 주소, RVA, 바이트 패턴이 남아 있지 않아요.
- 모든 게임 hook과 패치가 `cdal::hooks`를 거치고(Win32 및 DirectX hook은 그대로 둘 수 있어요), 빌드에 MinHook, SafetyHook, Detours가 남아 있지 않아요.
- 빌드가 `CDAL_SHARED`를 정의하고, `cdal.lib`를 링크하고, `cdal.dll`을 함께 배포하지 않아요.
- 포팅되지 않은 다른 프로그램도(확인된 비 PE `.rc` 데이터 자산과 Windows/그래픽 DLL 로드는 제외), 게임 파일의 해시나 버전 검사도 남아 있지 않아요.

검사 맨 위에는 **포팅 완료** 또는 **일부 포팅됨**과 남은 항목(**요청하기**로 값을 기다리는 ID, 미포팅 프로그램, 주소 팩 작업, 비활성화된 기능), 그리고 차단하지 않는 `cdal-port-handover.md` 에이전트 메모가 표시돼요. 빨간 줄이 있으면 "포팅 완료" 인계보다 우선해요.

빨간 줄은 공개하기 전에 고쳐야 해요. 노란 줄은 한번 볼 만해요. 각 줄은 찾은 파일과 줄을 알려 줘요. 이 단계는 내가 쓰는 기능으로 모드 페이지용 **"Requires CDAL x.y"** (예: `func_start` / `find_in_func`는 `0.8`, `find_ptr`는 `0.9`, `read store32`는 `0.9.2`) 줄도 계산하고, 게임의 `cdal.dll`과 비교해요: 내 것이 더 오래됐으면 테스트하기 전에 알려 줘요. **체크리스트로 복사**를 누르면 목록을 Markdown으로 복사할 수 있어요.

Lua 스크립트는 `script.json`, 동기화된 `uses`/`needs_ids` 번들(`"photo"` 포함), `locales/*.json` 카탈로그, `game.photo.*` 호출, 누락되었거나 은퇴한 ID를 검사해요. `game.focused_player()` 또는 `character_changed`를 사용하는 스크립트에는 Studio가 필수 설정으로 `[Lua] SnapshotProvider=1`을 표시합니다.

#### 빌드해서 게임에 넣기

검사 아래의 **빌드해서 게임에 넣기**가 포팅 후의 두 단계를 해요:

1. **빌드**는 모드를 빌드해요(Release, x64). 모드 루트에 `CMakeLists.txt`가 있으면 Visual Studio가 설치한 CMake(또는 `PATH`에 있는 CMake)로 모드 폴더의 `build\cdal-studio`에 빌드해요. 없으면 첫 번째 `.sln`(또는 `.vcxproj`)을 MSBuild로 빌드해요. "Desktop development with C++"(CMake라면 "C++ CMake tools for Windows"도)가 있는 Visual Studio 2022나 그 Build Tools가 필요해요. Studio는 빌드한 파일을 보여 주거나, 오류마다 파일과 줄을 보여 줘요. 나머지는 **빌드 출력 보기**에 있어요.
2. **게임에 넣기**는 `.asi` 모드를 `bin64\<name>.asi`로, BSX 플러그인(`bsx_plugin_query`를 내보내는 DLL)을 `bin64\BSX\plugins\<name>.dll`로 복사하며 기존 파일은 먼저 백업해요. 누르기 전에 게임을 닫고, 파일 이름이 다른 예전 빌드는 직접 빼세요.
3. **실시간 로그 열기**는 테스트하는 동안 `CDAL\hooks.log`를 따라가요.

다른 방식(스크립트, 다른 컴파일러)으로 빌드하는 모드는 그렇다고 알리는 오류가 나와요: 평소처럼 빌드하세요.

### 5. 배포

1. **등록 파일.** `cdal enroll --source`처럼 소스에서 채워요(소스에 아직 `require()`가 없으면 매핑의 계획에서). 이름을 확인하고, **핵심** 기능을 표시하고, Nexus Mods 페이지를 추가하세요. 등록하면 무엇을 얻는지는 [모드 등록하기](ENROLL.md)(한국어)에 있어요.
2. **모든 게임 빌드에서의 상태.** "계속 동작", "일부 기능 꺼짐", "고장"이에요. [모드 상태 보드](ENROLL.md#상태의-의미)와 같은 방식으로 계산해요.
3. **보내기**: Discord용 **등록 코드 복사**, **Enroll a mod** 사용, 또는 `<key>.json` 저장. 파일 오류(금지된 문자 등)는 고칠 때까지 저장을 막아요. 일부 포팅된 모드는 먼저 확인 체크가 필요하며, 꺼진 기능이 있을 때는 모드 페이지용 문구가 제공돼요.
4. **게임에서 테스트**(고급 모드만). 단계와 실시간 로그로 가는 버튼이 있어요.
5. **게임 업데이트 후**(고급 모드만). 그때 나와 플레이어가 할 일이에요: 나는 할 일 없음, 플레이어는 `Update CDAL.cmd`([게임이 업데이트되면](GAME_UPDATES.md), 한국어).

## 도구

- **ID 브라우저.** 모든 CDAL ID를 이름, 설명 속 단어, 번호로 검색해요: "apply stat delta"는 `StatusComponent::ApplyStatDelta`를 맨 먼저 찾아요. 종류, 영역, "내 게임 빌드에서 값이 있음"으로 거를 수 있어요. 각 ID에는 무엇인지, 레지스터나 인수, 검사된 프로토타입, 모든 빌드에서의 주소와 상태, 시그니처가 나와요. 복사 버튼으로 C++ 이름, C 이름, `script.json` 항목, 짧은 `ids::` 이름을 복사할 수 있어요.
- **실시간 로그.** 플레이하는 동안 `CDAL\hooks.log`를 따라가요: 모든 hook과 패치, 그 소유자와 체인, 이유가 붙은 거부, CDAL 없이 같은 곳을 hook한 모드. **잘못된 것**은 각 거부를 쉬운 말로 설명하고(예: 다른 모드의 패치와 충돌, 이 빌드에서 주소가 없는 ID), ID 브라우저의 해당 ID로 연결해요. 줄 위에 마우스를 올려도 같은 설명이 나와요. **내 모드만**과 **문제만**으로 목록을 거를 수 있어요. 내 모드가 게임 옆에 자기 로그를 쓰면 Studio가 그것도 보여 줘요.
  - 마지막으로 본 뒤에 추가된 줄만 읽어서, 긴 세션에도 부담이 없어요. 2 MB가 넘는 로그는 마지막 2 MB부터 열어요.
  - 게임이 다시 시작되면 로그도 처음부터 시작돼요: Studio가 알아채고 목록을 비운 뒤 재시작 횟수를 세요.
  - 맨 아래에 있는 동안에는 목록이 새 줄을 따라가요. 읽으려면 위로 스크롤하고, **최신 줄로 이동**으로 돌아오세요.
- **Lua 스크립터.** 직접 작성한 스크립트에서는 Studio가 [API 10 능력](../BSX_ABILITIES.md)과 필요한 승인 조건을 확인합니다. **시작 템플릿**(코드 없는 **트윅 팩**, **Visual Flow**, Lua), **실행 예제**([Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md) 포함), **사용자 지정 기능**(모듈 팩 + **Helper Kit**) 또는 **AI Assist**로 모드를 만들고, CodeMirror 6에서 `BSX/scripts/`를 편집하며(모든 모드에서 `Ctrl+S` 저장, 강조, 자동 완성, 호버, 진단), 검증 배지(**인게임 확인**, **미리 보기**, **알려진 문제**, `bsx.i18n`/상호작용 이벤트 포함)가 붙은 **전체 API**·**레시피**·**가이드**를 보고, `tweaks.json` v6(**트윅** + **실시간 미리보기**)나 `flow.json`(**Visual Flow**, 2D HUD 캔버스, 카메라/HUD/출혈/물리 액션, 실시간 선택기 -> `main.lua`, API 9; 직접 작성한 `main.lua`는 덮어쓰지 않음)을 사용하며, 스크립트 관리(**.zip 가져오기**, **활성화**/**비활성화**, **승인**/**취소**, **게임 실행**), **핫 리로드**, **게임 콘솔**(`[Lua] DevMode=1`), **VS Code**, 오프라인 테스트(`bsx-lua-run --mock-world`), **.zip 내보내기**(`bin64/BSX/scripts/…`, `INSTALL.txt`, Nexus 문구)를 지원합니다.
- **인스펙터.** `[Lua] DevMode=1`이 활성화된 상태에서(여기서 원클릭 활성화 가능, `[Lua] SnapshotProvider=1`은 기본 활성화이며 MCP `inspect_game` / `search_items`로도 읽기 전용 제공) 실시간 플레이어/월드 상태, **UI 상태**(`world_map_open`, `main_menu_open`, `menu_open`), XYZ 좌표, 주변 액터(`SnapshotProvider=1`), 실시간 **이벤트 감시**, 모든 실시간 **테이블** 페이지 검색(`items`, `recipes`, **Wwise 오디오**, **관찰된 오디오** 등, `-> 트윅` / `-> 플로우`), 공유 `game.hooks` 재정의(`BSX/lua_overrides.ini`), C++ `.asi` 중첩(`CDAL/hooks.log`)을 확인합니다.
- **마지막 게임 실행.** `CDAL\session.json`, `CDAL\runs\*` 보관 기록, 크래시/응답 중단/종료 노트(복사 가능한 `Signature:` 줄과 의심 목록 포함), 꺼진 기능(`error_code` 배지 포함), 훅 모듈, 중복 ASI, 외부 훅, 보관 바이너리, `hooks.log` / `bsx.log` 끝부분을 `bin64` 폴더로 로컬로 읽고 일반 텍스트 요약을 복사합니다.
- **설정.** 고급 모드, 언어([TRANSLATING.md](../../maintainers/TRANSLATING.md)), 게임 및 SDK 폴더, 작성자 이름, ID 카탈로그, 테마, **앱 크기**(`75%–125%`), **스크립트 글꼴 크기**, **MCP 설정 복사**, Studio 로그가 있어요.

### 키보드

| 키 | 이동하는 곳 |
|---|---|
| Ctrl+1 ~ Ctrl+5 | 다섯 단계(기본 모드에서는 Ctrl+1 ~ Ctrl+3: 포팅, 검사, 등록) |
| Ctrl+K | 검색창이 준비된 ID 브라우저(고급 모드) |
| Ctrl+L | 실시간 로그(고급 모드) |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | UI 축소, 확대 또는 초기화 |

Studio는 창의 크기와 위치를 기억해요.

## 문제가 생겼을 때

Studio는 문제가 생긴 화면에서 무엇이 실패했고 다음에 무엇을 할지 알려 줘요. 그 뒤에 있는 것:

- **검은 창이 열렸다가 바로 닫혀요.** SDK의 `tools\cdal-studio.exe`를 실행했어요. 그건 Studio의 [명령줄](#명령줄)이지 앱이 아니에요. `CDAL-Studio-<version>-setup.exe`로 앱을 설치하고([설치](#설치)) 시작 메뉴에서 **CDAL Studio**를 실행하세요. 0.7.5부터는 `cdal-studio.exe`를 더블클릭하면 설치된 앱을 열거나, 이 내용을 설명하고 Enter를 기다려요.
- **Studio 로그.** Studio는 하는 일 전부와 모든 오류를 이유와 함께 `studio.log`에 써요. Windows에서는 `%LOCALAPPDATA%\dev.cdal.studio\logs\`에 있어요. **설정 > Studio 로그**가 끝부분을 보여 주고 **폴더 열기**가 있어요. Studio 자체가 충돌하면 로그에 위치를 알려 주는 `PANIC` 줄이 있어요.
- **버그 신고.** **설정 > 버그 보고서 만들기**를 누른 다음 **보고서 복사**를 누르세요. 보고서에는 Studio 버전, 게임 빌드, 카탈로그, 준비 검사 결과, Studio 로그 끝부분이 들어 있고, 내 사용자 폴더는 `%USERPROFILE%`로 바뀌어 있어요. GitHub 이슈나 Discord 서버에 붙여 넣으세요.
- **"파일과 폴더가 60000개가 넘어요".** 드라이브나 사용자 폴더 전체를 골랐어요. 모드 자체의 소스가 있는 폴더를 고르세요.
- **패턴을 찾지 못했어요.** 스캔에서 바이트 패턴, 주소, hook을 찾지 못했어요. 빌드된 `.asi`가 있는 폴더가 아니라 소스 폴더를 골랐는지 확인하세요. `.asi`만 있다면 [ID 요청 도구](../REQUEST_IDS.md)가 게임에서 실행해 쓰는 주소를 찾아요.
- **"여기서 Studio에 버그가 생겼어요".** Studio 안에서 무언가 실패했어요. 창은 계속 동작하고, 자세한 내용은 Studio 로그에 있어요. 버그 보고서를 만들어(위) 보내 주세요.
- **"Studio 설정이 손상됐어요".** Studio가 `settings.json`을 읽지 못해서 `settings.json.bad`로 남겨 두고 기본값으로 시작했어요. 게임 폴더와 SDK 폴더를 찾지 못하면 준비에서 다시 고르세요.
- **"내 AI 에이전트로 포팅" 후에도 Studio가 바빠 보여요.** 바쁘지 않아요: 에이전트는 자기 **CDAL port** 창에서 일해요([다음: 포팅하기](#다음-포팅하기)).
- **예상보다 오래된 게임 빌드가 보여요.** Steam이 아직 게임 업데이트를 설치하지 않았어요: 끝날 때까지 기다린 뒤 Studio로 돌아오세요. 준비에 플레이하지 않는 폴더가 나오면 **게임 폴더…**로 내 `bin64`를 고르세요.
- **CDAL 업데이트 후 상태가 오래돼 보여요.** **설정 > ID 카탈로그 > GitHub에서 업데이트**를 누르세요([Studio의 ID 목록](#1-준비)). 새 SDK나 저장소 체크아웃에서는 같은 곳의 **폴더에서 불러오기…**로 불러오세요. 이렇게 불러온 카탈로그가 나중에 옮겨지거나 손상되면, Studio가 시작할 때 그렇게 알리고 내장 카탈로그를 써요.

설정은 `%APPDATA%\dev.cdal.studio\settings.json`에 있어요. 처음부터 다시 하려면 그 파일을 지우세요.

### SDK를 게임 안에 압축 해제했을 때

`bin64`에 SDK의 `include\cdal\cdal.hpp`나 `lib\cdal.dll`이 있으면 준비가 **게임 안의 CDAL SDK 파일**을 경고해요. 고치려면:

1. 게임을 닫으세요.
2. `CDAL-SDK-<version>.zip`을 `C:\CDAL-SDK` 같은 별도 폴더에 다시 압축 해제하고, Studio에서 그 폴더를 고르세요(준비의 **SDK 폴더…** 또는 설정).
3. SDK에만 있는 것을 `bin64`에서 지우세요: 폴더 `include`, `lib`, `docs`, `python`, `db`, `tools`, `examples`, 그리고 파일 `README.md`, `CHANGELOG.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `llms.txt`, `LICENSE`, `THIRD_PARTY_NOTICES.md`. `cdal.dll`과 `CDAL` 폴더, 그리고 `CDAL` 안의 라이선스 파일은 남겨 두세요.
4. BSX를 쓴다면: SDK의 `bsx` 폴더가 게임의 `BSX` 폴더에 들어갔어요. `bin64\BSX`와 `bin64\BSX.asi`를 지운 다음, `CDAL-BSX-<version>.zip`을 다시 `bin64`에 압축 해제하세요. 내 BSX 플러그인과 스크립트는 `BSX\plugins`와 `BSX\scripts`에 있어요: 먼저 밖으로 복사해 두세요.
5. Studio가 게임 안에 설치됐다면(**게임 폴더 안의 CDAL Studio**): 그 폴더의 `uninstall.exe`를 실행한 다음, 설치 프로그램을 다시 실행하고 제안하는 폴더를 그대로 두세요.

## 명령줄

`cdal-studio`는 창 없이 같은 검사를 실행해요. SDK zip에 `tools\cdal-studio.exe`로 들어 있어요(0.7.1부터). 또는 저장소 루트에서 `cargo build --release -p cdal-studio-cli`로 빌드하세요. 결과는 `target/release/cdal-studio.exe`예요.

터미널에서 실행하세요: 파일 탐색기에서 SDK의 `tools` 폴더를 열고, 주소 표시줄을 클릭해 `cmd`를 입력하고 Enter를 누른 다음, 아래 명령을 입력하세요. `cdal-studio.exe`를 더블클릭하면 명령이 실행되지 않아요: 설치된 Studio 앱을 열거나, 어디서 받는지 설명하고 Enter를 기다려요. 탐색기에서 명령과 함께 시작하면(바로 가기, 또는 폴더를 끌어다 놓기) 결과를 읽을 수 있게 끝에서 Enter를 기다려요. 입력이나 출력이 리디렉션되면 절대 기다리지 않아서, 스크립트와 AI 에이전트가 멈추지 않아요.

```
cdal-studio doctor                         게임을 찾고 CDAL, 그 데이터, ASI 로더, BSX를 검사
cdal-studio status                         설치된 것, 나온 것, 다음에 할 일
cdal-studio install --bsx --loader         CDAL, BSX, ASI 로더를 설치하거나 업데이트(--bsx, --loader는 선택)
cdal-studio uninstall --yes                CDAL과 BSX 제거(스크립트, 설정, 다른 모드, 로더는 유지)
cdal-studio uninstall --bsx-only --yes     BSX와 Lua만 제거(CDAL은 유지)
cdal-studio ids apply stat delta           ID 검색. ID 번호를 넣으면 그 ID 전체를 보여 줌
cdal-studio scan <mod source> -o scan.md   포트 스캔 (port-scan과 같은 보고서)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   "대신 설정해 주세요": 복사본, 설정, 남은 일
cdal-studio todo <copy>                    그 복사본에서 포팅할 남은 일. 항목이 남아 있으면 exit 1
cdal-studio check <mod source>             "Done means" 검사, 판정과 남은 것. 실패하면 exit 1
cdal-studio build <mod source> --install   빌드(Release, x64)하고 .asi를 게임의 bin64에 복사
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              빌드된 모드: 패턴과 그 ID, hook 라이브러리, 소스 링크
cdal-studio fetch <GitHub link> --dir <folder>   모드 소스를 내려받고 포팅할 폴더를 출력
cdal-studio hooks --owner "My Mod"         CDAL\hooks.log를 읽고 거부마다 할 일을 보여 줌
cdal-studio last-run [--game <bin64>] [--run <id>]   최신 또는 보관한 CDAL 세션, 노트, 꺼진 기능, 로그 읽기
cdal-studio bsx-config --set Lua.DevMode=1             BSX, BSX Lua, Overlay INI 스위치 읽기 또는 업데이트
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   Model Context Protocol stdio 서버
```

아무 명령에나 `--json`을 붙이면 JSON으로 출력하고, `--catalog <folder>`를 붙이면 더 새 `docs/reference/ids.json`을 써요. ID의 JSON에는 빌드별 `why_none`도 들어 있어요. `cdal-studio help`가 모든 옵션을 나열해요.

## 관리자용

- Rust 작업 공간은 저장소 루트에 있어요([studio/README.md](../../../studio/README.md)에 구성 요소가 나와 있어요): `studio/core`(앱과 명령줄이 함께 쓰는 검사), `studio/cli`, `studio/app/src-tauri`. UI는 `studio/app/src`의 Svelte 5예요.
- `studio/core`는 빌드될 때 `docs/reference/ids.json`을 포함해요. `python -m cdal_tools gen`이 카탈로그를 바꾸면 Studio를 다시 빌드하세요.
- 포트 스캔은 `python/cdal_tools/port_scan.py`를, 등록 규칙은 `python/cdal_tools/mods.py`를 옮겨 온 것이에요. 두 Python 파일 중 하나가 바뀌면 Rust 쪽도 바꾸고, `cargo test --workspace`와 `python -m pytest python/tests/test_studio_parity.py`를 실행하세요(예제에서 두 스캔을 비교하고, `cdal-studio`가 빌드되지 않았으면 건너뛰어요).
- 풀 리퀘스트 전에: `cargo test --workspace`, 그리고 `studio/app`에서 `npm run check`와 `npm run build`.
