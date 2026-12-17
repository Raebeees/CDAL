<!-- translated from QUICKSTART.md#players @ d2f43f82 -->
# 빠른 시작: 플레이어

> 이 페이지는 자동 번역이에요. [영어 원문](../QUICKSTART.md#players)이 기준이에요. 오류는 CDAL Discord의 #help에 알려 주세요. 번역된 것은 플레이어용 부분뿐이며, 플러그인 작성자용 부분은 [영어](../QUICKSTART.md#plugin-authors)예요.

CDAL은 Crimson Desert 모드를 위한 공유 주소 라이브러리예요. 모드가 필요로 하는 `CrimsonDesert.exe` 안의 각 위치에는 고정된 번호인 **ID**가 있어요. 모드가 ID를 요청하면 실행 중인 게임 버전의 주소를 받아요.

## 시작하기 전에

필요한 것:

1. 게임의 `bin64` 폴더에 있는 **Ultimate ASI Loader**(그 `winmm.dll`). 대부분의 `.asi` 모드가 요구하는 로더예요. `.asi` 파일은 DLL 형태의 모드이며, 이 로더가 게임과 함께 실행해요.
2. **CDAL을 쓰는 모드.** CDAL만으로는 아무것도 하지 않아요.

## CDAL 설치하기

1. [릴리스](https://github.com/cdal-dev/CDAL/releases)(또는 Nexus Mods)에서 `CDAL-<version>.zip`을 내려받으세요.
2. `CrimsonDesert.exe`가 있는 폴더에 압축을 푸세요. Steam이라면 `steamapps/common/Crimson Desert/bin64`예요. 실행 파일 옆에 `cdal.dll`과 `CDAL/` 폴더가 생겨요.
3. 끝이에요. CDAL을 쓰는 모드는 스스로 CDAL을 찾고, 쓰지 않는 모드에는 영향이 없어요.

CDAL은 모든 모드를 위해 직접 한 번만 설치하세요. 모드 zip에 들어 있는 두 번째 `cdal.dll`은 절대 설치하지 마세요. 게임 폴더마다 하나뿐이어야 해요.

동작하는지 확인하려면 CDAL을 통해 hook하는 모드를 넣고 게임을 시작하세요(**hook**은 게임 함수를 모드의 코드로 돌려요). `bin64\CDAL\hooks.log`에 CDAL을 통해 설치된 모든 hook, 그 소유자 모드, 같은 주소에서 발견된 다른 hook이 기록돼요.

CDAL과 BSX를 제거하려면 게임을 닫고 `bin64`을 연 다음, 주소 표시줄에 `powershell`을 입력하고 Enter를 누른 뒤 `& '.\CDAL\Update CDAL.cmd' -UninstallCdal`을 실행하세요. 이들이 필요한 모드는 더 이상 로드되지 않아요. ASI 로더, 다른 모드, 당신의 BSX 스크립트와 설정은 그대로 남아요. 스크립트와 설정도 삭제하려면 `-DeleteUserFiles`를 붙이세요. BSX만 제거하고 CDAL은 남기려면 대신 `-UninstallBsx`를 쓰세요. [CDAL Studio](STUDIO.md#플레이어-화면)에서는 둘 다 버튼으로 할 수 있어요. 폴더를 직접 삭제하지 마세요. 다른 모드의 파일이 들어 있을 수 있어요.

## 게임 업데이트 후

한마디로, 도구 하나만 실행하면 되고 CDAL을 쓰는 모드는 업데이트할 필요가 없어요. [게임이 업데이트되면 무슨 일이 일어나나요](GAME_UPDATES.md)에서 플레이어와 모드 작성자가 각각 할 일을 설명해요.

CDAL을 쓰는 모드는 계속 동작하며, 새 주소가 나올 때까지 꺼지는 것은 기껏해야 개별 기능뿐이에요. 새 주소를 받으려면:

1. 게임을 닫으세요.
2. `bin64\CDAL`의 `Update CDAL.cmd`를 더블클릭하세요. Windows가 "Windows의 PC 보호"를 표시하면 **추가 정보**를 클릭한 다음 **실행**을 클릭하세요.
3. 게임을 찾아 게임 버전에 맞는 CDAL 데이터([릴리스](https://github.com/cdal-dev/CDAL/releases) 페이지의 `CDAL-data-<build>.zip`)를 내려받고, 확인한 뒤 `bin64\CDAL`에 넣어요. 다른 것은 바꾸지 않아요.
4. 새 CDAL 릴리스가 나와 있으면 `Install CDAL v<version> now?`라고 물어요. 설치하려면 `Y`를 입력하고 Enter를, 건너뛰려면 Enter만 누르세요.

모드 페이지에서 새 CDAL 데이터를 요구할 때마다 다시 실행하세요. 모드가 새 ID를 얻으면 같은 zip이 업데이트돼요.

### 새 CDAL 릴리스 설치하기

`Update CDAL.cmd`는 당신의 `cdal.dll` 버전을 최신 릴리스와 비교해요(`cdal.dll`이 아예 없으면 최신 릴리스 설치를 제안해요). 최신이면 `CDAL v<version> is installed, the newest release.`라고 표시해요. BSX가 그 릴리스의 것이 아니면 업데이트를 제안해요. 새 릴리스에 `Y`라고 답하면 다음을 해요:

1. 그 릴리스의 `CDAL-<version>.zip`과, BSX가 있다면 `CDAL-BSX-<version>.zip`도(`cdal.dll`과 `BSX.asi`는 같은 릴리스여야 해요) 내려받고, 둘 다 GitHub의 SHA-256과 대조해요.
2. 기존 `cdal.dll`, `BSX.asi`, `BSX.Lua.dll`, `BSX.Overlay.dll`을 `bin64\CDAL\backup\<old version>`에 복사해요. 다시 복사해 넣으면 되돌릴 수 있어요.
3. 새 파일을 설치해요. 당신의 `BSX\bsx.ini`, `BSX\plugins\BSX.Overlay.dll.ini`와, 이 도구가 설치한 CDAL 데이터(적어도 릴리스에 포함된 것만큼 새로운 것)는 그대로 둬요.

새 릴리스는 모드 페이지에서 요구할 때(예: "Requires CDAL 0.7")만 필요해요. 건너뛰어도 괜찮아요. 자동 업데이트는 릴리스를 절대 설치하지 않고, 나왔다는 사실만 알려요.

CDAL 0.7.0 이하에 들어 있던 `Update CDAL.cmd`는 릴리스를 설치할 수 없고 나왔다는 사실만 알려 줘요. 0.7.0에서 새 릴리스로 가려면 그 릴리스를 한 번만 직접 설치하세요(`CDAL-<version>.zip`과, BSX가 있다면 `CDAL-BSX-<version>.zip`을 `bin64`에 풀어 기존 파일을 바꿔요). 그 뒤로는 `Update CDAL.cmd`가 릴리스에 대해 묻고 스스로 설치해요.

### 게임 버전의 데이터가 아직 없을 때

패치가 적용되면 `Update CDAL.cmd`가 [Hub](https://cdal-dev.github.io/status/)에서 게시 상태를 확인해요.

| 표시 | 의미 |
|---|---|
| "CDAL data is being checked ..." | CDAL이 새 데이터를 확인하고 있어요. |
| "CDAL data is being published ..." | ZIP 파일과 카탈로그를 게시하고 있어요. |
| "CDAL download verification failed ..." | 다운로드 검증에 실패했어요. 나중에 다시 시도하세요. |
| "CDAL download status unknown ..." | 게시 상태를 확인할 수 없어요. 나중에 다시 시도하세요. |

일부 기능이 꺼져도 모드는 계속 동작할 수 있어요. Discord의 `#updates`에 GitHub 릴리스 링크가 올라와요. `Update CDAL.cmd`에서 다운로드를 검증할 수 없다면 나중에 다시 시도하세요.

### 자동 업데이트

`Update CDAL.cmd`를 직접 실행하지 않아도 되도록 자동 업데이트를 한 번 켜세요:

1. `bin64\CDAL`의 `Keep CDAL updated.cmd`를 더블클릭하세요. 관리자 권한은 필요 없어요.
2. 그 뒤로 Windows에 로그인되어 있는 동안 2시간마다 CDAL이 게임 버전의 새 데이터를 확인하고 설치해요. 게임이 실행 중일 때는 업데이트하지 않으며, `cdal.dll`을 바꾸지도 않아요.
3. 새 데이터를 설치했을 때, 그리고 게임 버전마다 아직 데이터가 없을 때 한 번씩 Windows 알림을 받아요. 데이터가 언제 나올지는 약속하지 않아요. 로그는 `bin64\CDAL\auto-update.log`예요.
4. 끄려면 `Keep CDAL updated.cmd`를 다시 더블클릭하고 `Y`를 입력하세요. 또는 Windows 작업 스케줄러에서 **CDAL data update** 작업을 삭제하세요.

## BSX (Public Alpha)

BSX(`0.7.2`, Public Alpha)는 CDAL 위에서 동작하는 플러그인 로더이자 Lua 스크립트 실행기예요. 모드나 스크립트가 요구할 때만 설치하세요. (`BSX.Overlay.dll`은 실험적 기능이며 기본값은 꺼져 있어요.)

1. `cdal.dll`을 받은 것과 **같은 릴리스**를 열고, 거기서 `CDAL-BSX-<version>.zip`을 내려받으세요. `<version>`은 `CDAL-<version>.zip`과 같아야 해요.
2. `bin64`에 압축을 푸세요. `BSX.asi`와 `BSX/` 폴더가 생겨요(`BSX.Overlay.dll`이 포함되어 있으며 `BSX/plugins/BSX.Overlay.dll.ini`에서 기본값은 꺼져 있어요).
3. 각 모드 페이지의 안내에 따라 BSX 플러그인은 `BSX/plugins`에, BSX Lua 스크립트는 `BSX/scripts`에 넣으세요.
4. 게임을 한 번 실행하고 `bin64\BSX\bsx.log`를 여세요. BSX의 시작과, 로드했거나 끈 각 플러그인이 이유와 함께 표시돼요.

`cdal.dll`과 `BSX.asi`는 같은 릴리스의 것을 설치하세요. 새 `BSX.asi`에는 그에 맞는 `cdal.dll`이 필요해요. `cdal.dll`이 오래되면 Windows가 `BSX.asi`와 그 플러그인을 로드하지 않으며, BSX는 아무것도 기록하지 않아요. `bsx.log`가 아예 없다면 BSX가 로드되지 않은 거예요. 먼저 ASI 로더를, 다음으로 두 파일이 같은 릴리스인지 확인하세요. 자세한 내용은 [BSX 가이드](../../../bsx/README.md#installing)와 [BSX Lua 가이드](../../../bsx/lua/README.md)를 참고하세요.

## 문제가 있나요?

`bin64\CDAL`의 `Collect report.cmd`를 더블클릭하세요. 필요한 로그를 zip으로 묶고, 거의 다 채워진 버그 보고 양식을 열어요. 방법은 [REPORTING.md](../REPORTING.md)에 있어요.

게임 안에서 CDAL이 활성화된 동안 게임이 충돌하면, CDAL은 `bin64\CDAL`에 `crash-<date>-<time>-<number>.txt`라는 충돌 메모를 남겨요. 게임이 어디서 충돌했는지, 충돌한 코드 경로에 어떤 모드가 있었는지가 적히고, 모든 hook과 패치가 나열되며 의심되는 것에 `<<`가 붙어요. 의심되는 것을 가리킬 수는 있지만 원인을 증명하지는 못해요. 보고 도구가 이 메모를 포함해요. CDAL은 최근 5개를 보관해요. 만들지 않게 하려면 `bin64\CDAL`에 `crash-notes.off`라는 빈 파일을 만드세요.

## 백신 프로그램이 CDAL을 검출하면

`cdal.dll`과 `BSX.asi`는 hook하는 모든 모드와 마찬가지로 게임에 로드되어 메모리의 코드를 바꿔요. 그런 파일을 일괄적으로 검출하는 백신 프로그램도 있어서, 이 파일들에 대한 경고는 대개 오탐이에요. 신뢰하기 전에 파일을 확인하세요:

1. 파일 탐색기에서 `bin64`를 열고, 주소 표시줄에 `powershell`을 입력한 뒤 Enter를 누르세요.
2. `Get-FileHash cdal.dll`(또는 `Get-FileHash BSX.asi`)을 실행하세요.
3. [릴리스](https://github.com/cdal-dev/CDAL/releases) 페이지에서 설치한 릴리스를 여세요. 릴리스 노트 끝에 **SHA-256** 목록이 있어요(거기 있는 `SHA256SUMS.txt`에도 있어요). PowerShell이 보여 준 `Hash`를 그 파일의 줄과 비교하세요. 대소문자는 구분하지 않아요.
4. **일치하면:** CDAL이 게시한 파일이에요. 복원하고 그 파일만 허용하세요. Windows 보안의 **바이러스 및 위협 방지** > **보호 기록**에서 항목을 열고 **작업** > **복원**이에요. 다른 백신 프로그램도 격리 메뉴에 같은 기능이 있어요. 백신 프로그램을 끄거나 게임 폴더 전체를 제외하지 마세요.
5. **일치하지 않으면:** 파일을 삭제하고, 릴리스 페이지에서만 CDAL을 다시 내려받으세요.

어느 경우든 어떤 백신 프로그램이 어떤 파일을 검출했는지 알려 주세요(버그 보고 양식이나 Discord). 그 제조사에 오탐으로 보고할 수 있어요. Microsoft는 [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission)에서 이런 보고를 받아요.
