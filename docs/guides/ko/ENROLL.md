<!-- translated from ENROLL.md @ 23f3a30e -->
# 모드 등록하기: 게임 업데이트마다의 상태

> 이 페이지는 자동 번역이에요. [영어 원문](../ENROLL.md)이 기준이에요. 오류는 CDAL Discord의 #porting-help에 알려 주세요.

등록하면 모드의 각 기능이 어떤 ID를 필요로 하는지 CDAL에 알려 줘요. 그러면 게임이 업데이트될 때마다 CDAL이 모드가 계속 동작하는지, 일부 기능을 잃는지, 고장 나는지를 판단해 CDAL Discord 서버의 #mod-status, [CDAL & BSX Hub](https://cdal-dev.github.io/status/), [mods.md](../../reference/mods.md)에 표시해요. 등록해도 모드의 동작은 바뀌지 않아요. 또한 게임 업데이트 후 CDAL 모드에 대해 당신이 할 일은 없어요([게임이 업데이트되면 무슨 일이 일어나나요](GAME_UPDATES.md)).

## 모드 등록하기

1. CDAL Studio에서 포팅한 모드를 열고 **등록**을 클릭하세요. Studio는 소스의 각 `require()` 호출을 하나의 기능으로 읽어요.
2. 모드 이름과 당신의 이름이 플레이어가 아는 이름인지 확인하세요. 각 기능에는 플레이어가 알아볼 수 있는 이름을 붙이고(`InstallHalfDamage`가 아니라 "피해 절반"), 그 기능이 없으면 모드가 의미 없는 기능에는 **핵심**에 체크하세요.
3. **등록 코드 복사하고 Discord 열기**를 클릭하세요. #mod-status에서 **Enroll my mod**를 클릭하고 코드를 붙여 넣은 뒤 보내세요. GitHub 계정도, Python도, 사용자 ID도 필요 없어요. 모드의 상태가 바뀔 때 메시지를 받고 싶다면 봇이 당신의 Discord ID를 넣어 줘요.

스태프가 전달하고, 모드가 추가되면 알려 드려요. Studio의 **GitHub 양식 사용** 링크가 또 다른 방법이에요.

**Studio 없이**는 SDK 폴더에서 다음을 실행하고, 출력을 같은 Discord 양식에 붙여 넣으세요:

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

기능이 다른 ID를 쓰기 시작하면 다시 등록하세요. 파일의 각 항목, Python 명령, BSX Lua 스크립트, 선택적인 Discord 멘션은 [등록 레퍼런스](../../reference/ENROLLMENT.md)(영어)에 있어요.

## 상태의 의미

| | 상태 | 의미 |
|---|---|---|
| ✅ | 계속 동작함 | 모든 기능이 켜져 있어요. |
| ⚠️ | 일부 | 일부 기능이 꺼져 있어요. 모드의 나머지는 동작해요. |
| ❌ | 고장 | **핵심** 기능이 꺼져 있거나, 절반이 넘는 기능이 꺼져 있어요. |
| ⏳ | BSX 확인 대기 | CDAL ID는 찾았지만, 해당 빌드의 게임 내 `bsx_checked` 승인을 기다리는 BSX 플러그인 또는 BSX Lua 스크립트예요. |
| ❔ | 결과 없음 | 그 게임 빌드의 CDAL 데이터가 아직 없어요. |

상태가 세는 것은 CDAL이 직접 게임을 검사해 얻은 CDAL ID뿐이에요. 당신의 [주소 팩](../PACKS.md)에 있는 주소, 수정한 게임 데이터 파일, 구조체 레이아웃은 게임 업데이트 후 직접 확인하세요.
