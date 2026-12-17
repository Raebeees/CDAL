<!-- translated from ENROLL.md @ 23f3a30e -->
# 登记模组：它在每次游戏更新后的状态

> 本页为自动翻译，以[英文版](../ENROLL.md)为准；发现错误请在 CDAL Discord 的 #porting-help 中反馈。

登记会告诉 CDAL 你的模组的每个功能需要哪些 ID。之后每次游戏更新，CDAL 都会判断你的模组是继续可用、失去部分功能还是失效，并显示在 CDAL Discord 服务器的 #mod-status、[CDAL & BSX Hub](https://cdal-dev.github.io/status/) 和 [mods.md](../../reference/mods.md) 中。登记不会改变模组的运行方式；游戏更新后，基于 CDAL 的模组也不需要你做任何事（[游戏更新时会发生什么](GAME_UPDATES.md)）。

## 登记你的模组

1. 在 CDAL Studio 中打开你的移植版本，点击 **登记**。Studio 会把源码中的每个 `require()` 调用读作一个功能。
2. 检查模组名称和你的名字，与玩家所知的一致。给每个功能起一个玩家认得的名字（“伤害减半”，而不是 `InstallHalfDamage`），并为没有它模组就没有意义的功能勾选 **核心**。
3. 点击 **复制登记码并打开 Discord**。在 #mod-status 中点击 **Enroll my mod**，粘贴登记码并发送。不需要 GitHub 账号、Python 或用户 ID：如果你希望模组状态变化时收到消息，机器人会自动填入你的 Discord ID。

管理员会转交，模组加入后你会收到通知。Studio 中的 **使用 GitHub 表单** 链接是另一种方式。

**不用 Studio** 时，在 SDK 文件夹中运行下面的命令，并把输出粘贴到同一个 Discord 表单中：

```
tools\cdal-studio.exe enroll <your mod's source> --name "My Mod" --author myname --code
```

当某个功能开始使用别的 ID 时，请重新登记。文件的每个字段、Python 命令、BSX Lua 脚本以及可选的 Discord 提及，都在[登记参考](../../reference/ENROLLMENT.md)（英文）中。

## 状态的含义

| | 状态 | 含义 |
|---|---|---|
| ✅ | 继续可用 | 每个功能都已开启。 |
| ⚠️ | 部分可用 | 部分功能已关闭，模组的其余部分正常。 |
| ❌ | 失效 | 某个 **核心** 功能已关闭，或超过一半的功能已关闭。 |
| ⏳ | 等待 BSX 检查 | CDAL ID 已解析，正等待该版本完成游戏内 `bsx_checked` 确认的 BSX 插件或 BSX Lua 脚本。 |
| ❔ | 无结果 | CDAL 还没有该游戏版本的数据。 |

状态只统计 CDAL ID，依据的是 CDAL 自己对游戏的检查。你自己[地址包](../PACKS.md)中的地址、被修改的游戏数据文件和结构体布局，需要你在游戏更新后自行检查。
