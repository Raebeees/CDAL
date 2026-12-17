<!-- translated from QUICKSTART.md#players @ d2f43f82 -->
# 快速入门：玩家

> 本页为自动翻译，以[英文版](../QUICKSTART.md#players)为准；发现错误请在 CDAL Discord 的 #help 中反馈。这里只翻译了玩家部分；插件作者部分为[英文](../QUICKSTART.md#plugin-authors)。

CDAL 是 Crimson Desert 模组的共享地址库。模组需要用到的 `CrimsonDesert.exe` 中的每个位置都有一个固定编号，即它的 **ID**；模组请求 ID，就能得到当前运行的游戏版本中的地址。

## 开始之前

你需要：

1. 游戏 `bin64` 文件夹中的 **Ultimate ASI Loader**（它的 `winmm.dll`），也就是大多数 `.asi` 模组要求的加载器。`.asi` 文件是 DLL 形式的模组，由这个加载器随游戏启动。
2. **一个使用 CDAL 的模组。** CDAL 本身什么都不做。

## 安装 CDAL

1. 从[发布页](https://github.com/cdal-dev/CDAL/releases)（或 Nexus Mods）下载 `CDAL-<version>.zip`。
2. 把它解压到包含 `CrimsonDesert.exe` 的文件夹。在 Steam 上是 `steamapps/common/Crimson Desert/bin64`。你会在可执行文件旁边得到 `cdal.dll` 和一个 `CDAL/` 文件夹。
3. 就这样。使用 CDAL 的模组会自己找到它，不使用它的模组不受影响。

手动安装 CDAL，所有模组只需装一次。绝不要安装模组压缩包里附带的第二个 `cdal.dll`；每个游戏文件夹只能有一个。

要确认它在工作，请用一个通过 CDAL hook 的模组启动游戏（**hook** 会把游戏函数重定向到模组的代码）。`bin64\CDAL\hooks.log` 会列出通过 CDAL 放置的每个 hook、它属于哪个模组，以及在同一地址上发现的其他 hook。

要移除 CDAL 和 BSX，请关闭游戏，打开 `bin64`，在地址栏输入 `powershell` 并按回车，然后运行 `& '.\CDAL\Update CDAL.cmd' -UninstallCdal`。需要它们的模组之后将无法加载。ASI 加载器、其他模组以及你的 BSX 脚本和设置都会保留；加上 `-DeleteUserFiles` 可一并删除这些脚本和设置。若只想移除 BSX 并保留 CDAL，请改用 `-UninstallBsx`。[CDAL Studio](STUDIO.md#玩家视图) 用按钮即可完成这两种操作。不要手动删除这些文件夹：其他模组可能在里面存有文件。

## 游戏更新之后

简单来说：运行一个工具，基于 CDAL 的模组不需要更新。[游戏更新时会发生什么](GAME_UPDATES.md)解释了玩家和模组作者各自要做什么。

使用 CDAL 的模组会继续运行，在新地址发布之前，最多只有个别功能关闭。获取新地址的方法：

1. 关闭游戏。
2. 双击 `bin64\CDAL` 中的 `Update CDAL.cmd`。如果 Windows 提示“Windows 已保护你的电脑”，点击 **更多信息**，再点击 **仍要运行**。
3. 它会找到游戏，下载你的游戏版本对应的 CDAL 数据（[发布页](https://github.com/cdal-dev/CDAL/releases)上的 `CDAL-data-<build>.zip`），检查后放入 `bin64\CDAL`。它不会改动其他任何东西。
4. 如果有更新的 CDAL 版本，它会询问 `Install CDAL v<version> now?`。输入 `Y` 并按回车即可安装，直接按回车则跳过。

每当某个模组页面要求更新的 CDAL 数据时，都可以再运行一次：模组获得新 ID 时，同一个压缩包会刷新。

### 安装更新的 CDAL 版本

`Update CDAL.cmd` 会把你的 `cdal.dll` 版本与最新版本比较（完全没有 `cdal.dll` 时，它会提议安装最新版本）。如果你的已是最新，它会显示 `CDAL v<version> is installed, the newest release.`。如果你的 BSX 不是该版本附带的，它会提议更新。当你对更新的版本回答 `Y` 时，它会：

1. 下载该版本的 `CDAL-<version>.zip`，如果你装了 BSX 还会下载 `CDAL-BSX-<version>.zip`（`cdal.dll` 和 `BSX.asi` 必须来自同一版本），并对照 GitHub 上的 SHA-256 检查两者；
2. 把旧的 `cdal.dll`、`BSX.asi`、`BSX.Lua.dll` 和 `BSX.Overlay.dll` 复制到 `bin64\CDAL\backup\<old version>`，这样你可以把它们复制回来以恢复；
3. 安装新文件。它会保留你的 `BSX\bsx.ini`、`BSX\plugins\BSX.Overlay.dll.ini`，以及这个工具安装的 CDAL 数据（至少和该版本自带的一样新）。

只有当某个模组页面要求时，才需要更新的版本，例如“Requires CDAL 0.7”。跳过也没关系。自动更新从不安装新版本：只会弹出通知告诉你有新版本。

CDAL 0.7.0 或更早版本附带的 `Update CDAL.cmd` 无法安装新版本：它只会告诉你有新版本。要从 0.7.0 升级，请手动安装一次该版本（把它的 `CDAL-<version>.zip`，以及装了 BSX 时的 `CDAL-BSX-<version>.zip`，解压到 `bin64`，替换旧文件）。之后 `Update CDAL.cmd` 会自行询问并安装新版本。

### 还没有你的游戏版本的数据时

游戏更新后，`Update CDAL.cmd` 会查看 [Hub](https://cdal-dev.github.io/status/) 上的发布状态。

| 它显示 | 含义 |
|---|---|
| "CDAL data is being checked ..." | CDAL 正在检查新数据。 |
| "CDAL data is being published ..." | 正在发布 ZIP 文件和目录。 |
| "CDAL download verification failed ..." | 下载验证失败，请稍后重试。 |
| "CDAL download status unknown ..." | 无法确认发布状态，请稍后重试。 |

部分功能可能会暂时关闭，模组仍可继续运行。Discord 的 `#updates` 频道会提供 GitHub 发布页面的链接。如果 `Update CDAL.cmd` 无法验证下载的文件，请稍后重试。

### 自动更新

不想自己运行 `Update CDAL.cmd`，就开启一次自动更新：

1. 双击 `bin64\CDAL` 中的 `Keep CDAL updated.cmd`。它不需要管理员权限。
2. 之后，只要你登录着 Windows，CDAL 每两小时会检查一次你的游戏版本是否有新数据并安装。游戏运行时它从不更新，也从不修改 `cdal.dll`。
3. 安装了新数据时你会收到 Windows 通知；某个游戏版本还没有数据时也会通知一次。它不承诺数据何时发布。它的日志是 `bin64\CDAL\auto-update.log`。
4. 要关闭它，再次双击 `Keep CDAL updated.cmd` 并输入 `Y`。或者在 Windows 任务计划程序中删除任务 **CDAL data update**。

## BSX（Public Alpha）

BSX（`0.7.2`，Public Alpha）是基于 CDAL 的插件加载器和 Lua 脚本运行时。只有当某个模组或脚本要求时才安装。（`BSX.Overlay.dll` 为实验性功能，默认关闭。）

1. 打开你的 `cdal.dll` 所属的**同一个版本**，从中下载 `CDAL-BSX-<version>.zip`。`<version>` 必须与你的 `CDAL-<version>.zip` 一致。
2. 解压到 `bin64`。你会得到 `BSX.asi` 和一个 `BSX/` 文件夹（内含 `BSX.Overlay.dll`，默认在 `BSX/plugins/BSX.Overlay.dll.ini` 中关闭）。
3. 按各模组页面的说明，把 BSX 插件放进 `BSX/plugins`，把 BSX Lua 脚本放进 `BSX/scripts`。
4. 启动一次游戏，打开 `bin64\BSX\bsx.log`。它会显示 BSX 的启动，以及它加载或关闭的每个插件及原因。

`cdal.dll` 和 `BSX.asi` 要来自同一版本。更新的 `BSX.asi` 需要对应的 `cdal.dll`：如果 `cdal.dll` 较旧，Windows 会拒绝加载 `BSX.asi` 及其插件，BSX 也不会写任何日志。完全没有 `bsx.log` 说明 BSX 没有加载：先检查 ASI 加载器，再确认两个文件来自同一版本。详见 [BSX 指南](../../../bsx/README.md#installing)和 [BSX Lua 指南](../../../bsx/lua/README.md)。

## 出问题了？

双击 `bin64\CDAL` 中的 `Collect report.cmd`。它会打包所需的日志，并打开已填好大部分内容的错误报告表单。步骤见 [REPORTING.md](../REPORTING.md)。

如果游戏在 CDAL 处于活动状态时崩溃，CDAL 会在 `bin64\CDAL` 中留下一份崩溃记录，名为 `crash-<date>-<time>-<number>.txt`。它会写出游戏在哪里崩溃、哪些模组位于崩溃的代码路径上，并列出每个 hook 和补丁，用 `<<` 标出可能的嫌疑者。它只能指出嫌疑者，不能证明是谁导致了崩溃。报告工具会包含它。CDAL 保留最新的 5 份记录。要停止生成，在 `bin64\CDAL` 中创建一个名为 `crash-notes.off` 的空文件。

## 如果杀毒软件报 CDAL

`cdal.dll` 和 `BSX.asi` 会加载进游戏并在内存中修改它的代码，所有 hook 类模组都是如此。有些杀毒软件会报所有这样做的文件，所以针对它们的警告通常是误报。信任之前先检查文件：

1. 在文件资源管理器中打开 `bin64`，在地址栏输入 `powershell` 并按回车。
2. 运行 `Get-FileHash cdal.dll`（或 `Get-FileHash BSX.asi`）。
3. 在[发布页](https://github.com/cdal-dev/CDAL/releases)打开你安装的版本。它的说明末尾有一份 **SHA-256** 列表（也在那里的 `SHA256SUMS.txt` 中）。把 PowerShell 输出的 `Hash` 与该文件那一行比对。大小写无关。
4. **一致：** 这个文件就是 CDAL 发布的文件。恢复它，并只允许这一个文件：在 Windows 安全中心的 **病毒和威胁防护** > **保护历史记录** 中打开该条目，选择 **操作** > **还原**。其他杀毒软件的隔离区也有同样的功能。不要关闭杀毒软件，也不要排除整个游戏文件夹。
5. **不一致：** 删除该文件，只从发布页重新下载 CDAL。

无论哪种情况，都请告诉我们是哪款杀毒软件报了哪个文件（错误报告表单或 Discord），以便作为误报反馈给该厂商。Microsoft 在 [microsoft.com/wdsi/filesubmission](https://www.microsoft.com/wdsi/filesubmission) 接收此类报告。
