<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio：在一个窗口里移植或新建模组

> 本页为自动翻译，以[英文版](../STUDIO.md)为准；发现错误请在 CDAL Discord 的 #porting-help 中反馈。所链接的页面为英文，标明中文的除外。

CDAL Studio 是给玩家和模组作者用的桌面应用。玩家在[玩家视图](#玩家视图)中安装、更新和检查 CDAL。作者则使用[基础模式](#基础模式和高级模式)，有三个选择：用你的 AI 智能体移植模组、请维护者来移植，或登记一个已经基于 CDAL 的模组。它把 [AGENTS.md](../../../AGENTS.md)、[PORTING.md](../../agents/PORTING.md)、[登记模组](ENROLL.md)（中文）和移植扫描所做的事集中在一处完成，不需要 Python，也不需要终端。

它处于 Public Beta 阶段。它做的任何事都不会改动你的模组源码：它只读取源码，在旁边写入新文件，而且只在你按下按钮时才写。

它还有一个命令行版本 `cdal-studio`，检查项相同。AI 编程智能体和脚本可以使用它（[命令行](#命令行)）。

## 安装

1. 打开 CDAL 的[发布页](https://github.com/cdal-dev/CDAL/releases)，从最新的发布中下载 `CDAL-Studio-<version>-setup.exe`。0.7.1 及以后的发布都带有它；0.7.0 及更早的版本请按下文自己构建 Studio。
2. 运行它。它只为你的 Windows 用户安装 Studio，所以不需要管理员权限，并会把它加入开始菜单。请保留它建议的文件夹：Studio 的任何东西都不放进游戏文件夹，若放在那里，“准备”会发出警告。
3. 安装程序还没有签名，所以 Windows 可能会提示“Windows 已保护你的电脑”。点击 **更多信息**，再点击 **仍要运行**。想先检查文件，可以在 PowerShell 中运行 `Get-FileHash CDAL-Studio-<version>-setup.exe`，与该发布的 `SHA256SUMS.txt` 中对应的那一行比较。

每个下载放在哪里：

| 下载 | 放在哪里 | 是什么 |
|---|---|---|
| `CDAL-<version>.zip` | 解压到游戏的 `bin64` | `cdal.dll` 和 `CDAL` 文件夹：玩家也会安装这些 |
| `CDAL-BSX-<version>.zip` | 解压到游戏的 `bin64`，仅用于 BSX 插件和 Lua 脚本 | `BSX.asi` 和 `BSX` 文件夹 |
| `CDAL-SDK-<version>.zip` | 解压到**游戏之外**的单独文件夹，例如 `C:\CDAL-SDK`，然后在 Studio 中选择该文件夹 | 头文件、`cdal.lib`、文档和用于构建模组的工具 |
| `CDAL-Studio-<version>-setup.exe` | 运行它并保留它的文件夹 | Studio 应用 |

SDK 永远不要放进游戏文件夹：它的 `lib\cdal.dll` 会成为第二个 `cdal.dll`，它的 `bsx` 文件夹也会混进游戏的 `BSX` 文件夹。如果已经这样了，请看 [SDK 被解压到了游戏中](#sdk-被解压到了游戏中)。

同一发布的 SDK zip 中带有 Studio 的命令行 `tools\cdal-studio.exe`（[命令行](#命令行)）。它不是应用：它没有窗口，双击它会打开已安装的应用；如果没有安装，它会告诉你去哪里获取。SDK 中的 `tools\README.txt` 说明了每个工具是什么。

在 Windows 10 或 11 上自己构建 Studio：

1. 安装 [Rust](https://rustup.rs) 和 [Node.js 22](https://nodejs.org)。仓库中的 `rust-toolchain.toml` 会选定 Rust 版本。
2. 安装 [Tauri 的前置依赖](https://v2.tauri.app/start/prerequisites/)：Visual Studio 2022 C++ 构建工具。WebView2 已经是 Windows 10 和 11 的一部分。
3. 在终端中进入仓库的 `studio/app` 文件夹，运行：
   ```
   npm ci
   npm run tauri build
   ```
4. 安装程序在仓库根目录的 `target/release/bundle/` 中（`nsis/` 是安装用的 `.exe`，`msi/` 是 `.msi`）。单独的应用是 `target/release/cdal-studio-app.exe`。

开发 Studio 本身时，`npm run tauri dev` 会以实时重载的方式启动它。

在装有 Command Center 的维护者电脑上，任务 **CDAL app update** 会在每次合并到 `main` 并改动 Studio 后，重新构建并安装 Studio。

## 玩家视图

新安装的 Studio 会以此视图打开。如果你已经在 Studio 里做过模组，它会打开作者工具。用侧边栏的**模组作者工具**和**玩家视图**切换，Studio 会记住你的选择。

- **主页**通过 Steam 找到游戏，并只显示下一步要做的一件事：**安装 CDAL**、**更新**，或无需操作。如果游戏没有 ASI 加载器，它会添加官方的 Ultimate ASI Loader；你已有的加载器绝不会被改动。如果 CDAL 尚未适配你的游戏版本，会以红色提示。
- **你使用 CDAL 的模组**列出你使用 CDAL 的模组，以及[模组状态网站](https://cdal-dev.github.io/status/mods.html)上的结果。**可用**表示 CDAL 拥有该模组所需的地址，并不表示模组已在游戏内测试。
- **更多**包含版本、地址自动更新、BSX 覆盖层开关、**修复**和**卸载**。你可以只移除 BSX 和 Lua，也可以连同 CDAL 一起移除。其他模组和 ASI 加载器会保留。
- **诊断**显示你游玩时发生的情况：崩溃、卡死、运行过的模组以及被关闭的功能。**复制报告**可将其复制到 Discord。

安装、更新或卸载前，请先关闭游戏。

## 基础模式和高级模式

作者工具以**基础模式**打开。它只显示大多数作者需要的内容：

1. **主页** 有三个选择：
   - **用我的 AI 智能体移植。** 选择你的模组源码文件夹。Studio 会读取它，把每个地址与 CDAL 对应起来，并在点击 **移植** 时，在模组的副本中启动你的 AI 智能体（[下一步：移植](#下一步移植)）。
   - **请 CDAL 维护者来移植。** 打开 GitHub 上的 **Port my mod** 表单（[We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)）。
   - **登记我的模组。** 用于已经基于 CDAL 的模组：选择它的文件夹，Studio 会打开 **登记**（[5. 发布](#5-发布)）。

   它们下面的小链接可以不用 AI 移植、新建模组，或读取一个构建好的 `.asi`。你电脑上的问题，例如游戏中没有 CDAL，会显示在主页顶部，并带有 **告诉我**，它会打开“准备”。它们下面有一行说明游戏更新后会发生什么，并链接到[游戏更新时会发生什么](GAME_UPDATES.md)（中文）。把鼠标悬停在某个选择上可以看到更多细节。
2. **移植** 是去掉细节的“映射”：你的模组用到的游戏地址中有多少在 CDAL 里，每个 **已从游戏中消失** 或 **尚未收录到 CDAL** 的地址及其文件和行号，用于尚未收录的地址的 **查找并申请 ID**，以及 **下一步：移植**。
3. **检查** 只显示需要你处理的行；通过的行会折叠成一行，带有 **显示它们**。下面的 **构建** 和 **放入游戏** 会构建移植结果并复制到 `bin64`（[构建并放入游戏](#构建并放入游戏)）。
4. **登记** 从源码中的 `require()` 调用读取功能，以 `cdal::Feature` 为功能命名（移植前则从“移植”的计划中读取），显示在当前游戏版本上的状态，并提供 **复制登记码并打开 Discord**：这一行登记码会放到剪贴板，用于 #mod-status。**使用 GitHub 表单** 是另一种方式（[登记模组](ENROLL.md)，中文）。可选的 Discord 用户 ID 在 **更多选项** 下；悬停在上面可以看到如何找到你的 ID。
5. **Lua 脚本器**（在“工具”下）在基础模式下也能打开 BSX Lua 编辑器、可视化流程构造器和调优包编辑器。生成的 hook 需要获得 Changes 授权。如果 hook 不可用，请查看脚本日志。重新编译已有流程即可加入这项检查。
6. **上次游戏运行**（在“工具”下）在基础模式下也能从 `bin64` 本地查看最新或归档的 CDAL 会话、崩溃或卡死报告、已禁用功能、重复 ASI、外部挂钩与记录末尾。

**高级模式** 显示下文的所有内容：全部五个步骤、ID 浏览器、实时日志、检查器、扫描统计、带 **添加 ID** 的功能卡片、计划、按功能划分的 C++、扫描报告、**把计划保存到模组文件夹**、登记 JSON，以及在每个游戏版本上的状态。用侧边栏底部或“设置”中的 **高级模式** 打开它；Studio 会记住这个选择。两种模式的扫描方式相同。

## 五个步骤（高级模式）

窗口左侧列出五个步骤。圆点显示每一步的状态：红色表示有问题要修复，绿色表示已完成。你随时可以回到任何一步。

### 1. 准备

Studio 会检查你的电脑，不需要问你任何问题：

- **游戏。** 它通过 Steam 找到 `CrimsonDesert.exe`，并根据文件本身给出游戏版本，例如 `1.0.0.3576`，以及它读取的文件夹。这是你磁盘上的版本：如果 Steam 还没有安装游戏更新，那就是旧版本，Studio 会给出它知道的较新版本。在你的 Studio 制作之后才推出的版本，会根据游戏中的 CDAL 数据命名，`Update CDAL.cmd` 会让这些数据保持最新。如果 Steam 在多个文件夹中装有游戏，Studio 会读取第一个并全部列出；请选择你玩游戏用的那个 `bin64`。
- **CDAL。** 它检查 `cdal.dll` 是否已安装，以及 `CDAL/` 数据是否覆盖这个确切的游戏版本。它会把 `cdal.dll` 的版本与制作 Studio 时所用的 CDAL 发布进行比较：较旧的会得到警告和更新步骤（在 `bin64\CDAL` 中运行 `Update CDAL.cmd` 并回答 `Y`，或者手动把最新的 `CDAL-<version>.zip` 解压到 `bin64`，0.7.0 或更早版本的 `Update CDAL.cmd` 需要这样做），较新的会被注明。
- **ASI 加载器和 BSX。** 它们是否已安装。Studio 通过文件内的名称识别加载器，并指出使它不加载 `bin64` 中模组的设置（BSX 用于 BSX 插件和 Lua 脚本；若 BSX 没有插件或当前游戏版本缺少已验证的 BSX 钩子会发出警告）。此页面的 **BSX 设置** 可切换 `[BSX]` / `[Lua]` / `[Overlay]` INI 选项（含 `Delay` 0-3600 秒、`Gamepad` 和 `UncheckedBuild`，带提示说明；大多数更改需重启游戏生效）。
- **CDAL SDK。** 解压后的 `CDAL-SDK-<version>.zip`。新的 C++ 和 BSX 项目需要它提供头文件和 `cdal.lib`。Studio 会读取它的版本，当它比 Studio 所知的 CDAL 旧，或者比你游戏中的 `cdal.dll` 新时发出警告（后一种情况下，你构建时用到的功能无法测试）。
- **什么在哪里。** 当 `bin64` 中有 SDK 的文件、你选择的 SDK 文件夹在游戏文件夹内，或者 Studio 本身装在那里时，会发出警告。主页也会显示这些，并带有 **告诉我**。
- **Studio 的 ID 列表。** Studio 带着它构建时的 CDAL ID 列表，并且每天一次自动从 GitHub 上 CDAL 的数据发布获取最新的列表（**设置 > ID 目录 > 从 GitHub 更新** 可以立即获取）。如果 GitHub 对匿名请求限流，Studio 会说明原因，你可以用 [GitHub CLI](https://cli.github.com) 登录。如果你的 CDAL 数据覆盖了该列表不知道的游戏版本，Studio 会告诉你。选择最新的 SDK 也可以：Studio 会自动使用 SDK 中更新的列表，无需重启。
- **Python 和 GitHub CLI。** 可选。只有申请工具和地址包工具需要 Python。

失败的检查会说明问题，并有一个按钮来修复它或告诉你怎么做：选择游戏文件夹、打开 CDAL 发布页、选择 SDK 文件夹。如果 Steam 不知道这个游戏（Steam 之外的副本），请手动选择它的 `bin64` 文件夹。

在 Studio 之外修好了某个问题，比如把 CDAL 解压到了 `bin64`？切换回 Studio 窗口：它会自动重新检查。

在检查项下面，**bin64 中的 .asi 模组** 列出游戏中安装的每个模组。已经通过 CDAL 的模组显示为绿色。点击任何模组可以看到它用了什么（[只有 .asi？](#只有-asi)）。

### 2. 开始

有两个选择：

- **移植我现有的模组。** 选择包含模组源码（C、C++、Rust、C# 或 Lua）的文件夹，或者在任何一步把文件夹拖到 Studio 窗口上。Studio 会记住最近的文件夹，并在启动时重新打开上一次的文件夹。
  - 从 GitHub 或 Nexus Mods 下载的文件解压后，常常只是一个文件夹里再套一个文件夹（`My-Mod@1a2b3c4\My-Mod\src\...`）。Studio 会打开里面那层文件夹，所以路径显示为 `src\...`。
  - Studio 根据文件夹为模组命名：`Owner__My-Mod@1a2b3c4` 和 `My-Mod-main` 都会变成 `My-Mod`。在“映射”中可以修改名称。
  - 被移动或删除的最近文件夹会从列表中移除，并给出提示。
- **只有 .asi？** 见[下文](#只有-asi)。
- **新建模组。** 选择一种类型，输入名称，然后按 **创建项目**：
  - **C++ 模组（.asi）：** CMake 项目，带有进程检查、工作线程、`cdal::init()`、每个功能一个 `require()`，以及一个归你的模组所有的 hook。它链接 `cdal.lib`，不附带 `cdal.dll`。
  - **BSX 插件（C）：** 一个列出自己所用 ID 的 BSX 插件，BSX 会在加载它之前检查这些 ID（还提供使用 `BSX.Overlay.UI/1` 和 `BSX.World/1` 的 **HUD** 模板）。
  - **BSX Lua 脚本：** 一个 `script.json`、`main.lua` 和 `settings.ini`（`basic`、`panel`、`gameplay`、`tweak_pack` 或 `visual_flow` 模板）。不需要编译器。

  每个项目还带有一个 README 和一个给你的 AI 智能体用的 AGENTS.md。Studio 不会写入已经有文件的文件夹。

#### 只有 .asi？

构建好的模组无法移植：移植要改动源码，而 `.asi` 里没有源码。但 Studio 可以告诉你这个模组用了什么，并帮你找到源码。在“开始”中按 **只有 .asi？**，把 `.asi` 拖到窗口上，或者在“准备”中点击一个模组。Studio 会读取这个文件（从不运行它），并显示：

- **它是否已经在用 CDAL**（它会加载 `cdal.dll`）。如果是，就没有需要移植的内容。
- **它的字节特征码。** 很多模组把用来在游戏中搜索的特征码以文本形式或带掩码的字节形式保存在 `.asi` 里。Studio 会列出每一个，以及与它匹配的 CDAL ID 和它们在当前游戏版本上的状态。如果某个特征码对应的 ID 在当前版本上没有地址，那么它在模组中很可能也会失败，所以这个功能在这个游戏版本上很可能已经坏了。
- **它的 hook 库**（MinHook、SafetyHook、Detours……）、它是否检查 `CrimsonDesert.exe`，以及它加载的 DLL。
- **它的源码可能在哪里。** 文件中写着的 GitHub 和 Nexus Mods 链接。有 GitHub 链接时，**获取源码并移植** 会把源码下载到 `Documents\CDAL Studio\sources`，并在“映射”中打开它。再按一次会打开已经下载好的副本。

没有链接？模组的 Nexus Mods 页面常常会链接它的源码；否则请问作者。没有源码时，[ID 申请工具](../REQUEST_IDS.md)会在游戏中运行模组，记录它用到的游戏地址。为自己使用而移植别人的模组没有问题；发布移植版需要原作者的许可。

### 3. 映射（仅限移植）

Studio 会对你的源码运行移植扫描，与 `python -m cdal_tools port-scan` 相同，只需不到一秒。只是注释的行（`//`、块注释中的一行、`;` 或 `--`）不计入，所以示例特征码或你注释掉的 hook 调用不会出现；`#define` 行会计入。然后它会显示：

- **每个字节特征码**，以及字节相同的 CDAL ID 和它们在每个游戏版本上的状态。
- **硬编码地址**，即等于某个 CDAL 地址的数值。
- **hook 和补丁调用**，即通过 MinHook、SafetyHook、Detours 或 `VirtualProtect` 进行的调用，每个都附有替代它的 CDAL 做法。
- **启动检查**：`DllMain` 是否检查进程并启动线程。
- **其他程序**：模组自带或加载的 `.asi` 或 DLL，以及对游戏文件哈希或版本的检查。对每个程序，**你的模组不止一个部分** 会询问它的源码在哪里：**选择文件夹…** 把它放进副本的 `parts/` 下，让智能体在同一次工作中移植两者；**我没有** 把它记为未移植（[PORTING.md，配方 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)）。

Studio 把这些发现分组为**功能**。它会把每个 hook 调用与提供其地址的特征码关联起来（特征码在同一个函数中、在它调用的函数中，例如 `target = ScanForX(); SafetyHookMid::create(target, ...)`，或者特征码保存为 hook 所在函数使用的命名常量或 `#define`，例如头文件中的 `static const char* kApply = "48 8B ...";` 加上 hook 处的 `FindPattern(kApply)`），并把特征码放进 hook 所属的功能；其他内容按源文件分组。这种关联是文本匹配，请检查一下。你可以重命名功能、在功能之间移动 ID，或用输入提示添加 ID（回车会添加第一个匹配项）。每个功能会成为计划中的一个 `require({...})`。在你访问其他步骤时，你的卡片会保持原样；**重新扫描** 会先询问，然后才把它们重置。

**包括捆绑的库** 也会读取 `minhook/`、`safetyhook/` 和 `third_party/` 等文件夹。除非你自己的代码放在那里，否则请保持关闭。

输出标签页显示：

- **计划：** 功能表和步骤，与 PORTING.md 中相同。
- **C++：** 每个功能的 `require()` 调用，以及每个 ID 对应的 `FunctionHook`、`MidHook` 或数据读取，所有者是你的模组。
- **AI 智能体：** 给任意 AI 编程智能体的提示词。它写明你选择的 CDAL SDK 文件夹，并让智能体按照 AGENTS.md 和计划来做。
- **扫描报告：** 完整的移植扫描报告。

**把计划保存到模组文件夹** 会在那里写入 `cdal-port-plan.md`、`cdal-port-features.cpp`、`cdal-port-ids.md`（每个 ID 是什么）、`cdal-agent-prompt.txt` 和 `cdal-port-scan.md`。它不会改动别的任何东西。移植扫描（这里和 `port-scan` 中）以及“检查”会跳过文件名以 `cdal-port-` 或 `cdal-agent-` 开头的文件，因为它们虽然写着特征码，却不是模组的代码。

写成连续几行字符串字面量的特征码（先是 `"48 8B 05 "`，然后是 `"?? ?? ?? ??"`）会被当作一个特征码读取，就像编译器把它们拼接起来一样。当一个特征码的字节同时匹配一个已退役的代码 ID 和一个从同一条指令读取的当前结构体偏移时，Studio 会把这段代码视为已消失（偏移不能代表 hook 位置）。

没有 CDAL ID 的特征码列在两个框中：

- **已从游戏中消失：** 字节匹配一个已退役的 ID。当前游戏已经没有这段代码，所以模组的这一部分已经无法工作，无论是否移植。不要移植这个特征码：把这一部分改用已退役 ID 的说明中指定的内容。点击 **下一步：移植** 之后，“检查”会列出每一个并附上修复方法（见下文）。
- **尚未收录到 CDAL：** 游戏中仍有这段代码，但 CDAL 没有它的 ID。对于其他模组也可能用到的地址，请申请 ID（[REQUEST_IDS.md](../REQUEST_IDS.md)）：**查找并申请 ID** 会在 PowerShell 窗口中启动 SDK 的申请工具（`tools\request-ids.ps1`），它会在那里提问，记录你已安装的模组在游戏中用到的每个地址，并填好申请。它需要 SDK 文件夹（在“准备”或“设置”中）和 Python。只有你的模组需要的地址请放进你的地址包（[PACKS.md](../PACKS.md)）。

#### 下一步：移植

统计数字下面的框提供三种方式。**询问维护者** 会打开 **Port my mod** 表单，并填好你的模组名称。另外两种都会在你的模组旁边创建一个副本 `<folder>-cdal`（或 `-cdal-2` 等），不包含构建输出文件夹，并在副本中工作：你自己的文件夹永远不会改变。然后 Studio 会打开这个副本，所以“映射”和“检查”都会跟着它。请先选择 CDAL SDK 文件夹（在“准备”或“设置”中）：提示词会写明它，构建也需要它。

**使用 AI 智能体。** Studio 会把计划、按功能划分的 C++、提示词和扫描报告放进副本，然后在那里启动智能体。它会为在你电脑上找到的每个智能体显示一个按钮：

- **Claude Code** 和 **Codex CLI** 会在副本中、在一个标题为 **CDAL port** 的新窗口里启动，并已被要求读取提示词文件并移植模组。
- **Cursor** 和 **VS Code** 会打开副本，提示词已在你的剪贴板上：在智能体模式下把它粘贴到它们的 AI 聊天中。
- **其他 AI** 会创建副本并复制提示词，适用于任何其他能编辑文件的工具。

智能体启动后，Studio 的工作就结束了。移植在智能体的窗口中进行，可能需要一段时间：请在那里回答它的问题（如果它在 Studio 后面打开，请在任务栏上找 **CDAL port**）。Studio 会切换到“检查”，它只是在旁观察：智能体每保存一个文件，它就重新检查一次副本。智能体最后会写入 `cdal-port-handover.md`，“检查”会读取它（见下文）。智能体完成后，请构建并测试结果。

![“不使用智能体”标签页，列出 Studio 会替你设置的内容](../img/porting/studio-port-without.png)

**不使用智能体 ①（“替我设置” ②）。** Studio 会在副本中完成那些只有一个正确答案的部分：

1. 在 `DllMain` 旁边添加 `cdal_port.cpp` 和 `cdal_port.hpp`：进程检查、在第一个功能请求时调用 `cdal::init()`（在你的模组自己的线程中，绝不在 `DllMain` 中）、会记录功能为何关闭的 `cdal_port::require(feature, {ids})`、用于 hook 选项的 `cdal_port::owner()`，以及模组旁边的 `<mod>.cdal.log` 日志文件。
2. 把 `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` 设为 `DllMain` 的第一行。
3. 把 CDAL 加入构建：`cdal_port.cpp`、`CDAL_SHARED`、SDK 的 `include` 文件夹和 `cdal.lib`，加在第一个构建 DLL 的 `CMakeLists.txt` 中，以及每一个构建 DLL 的 Visual Studio 项目中。其他构建系统会得到一个待办项。

其他什么都不改，所以副本仍然能像你的模组一样构建和运行。剩下的内容在 **检查** 的 **剩余待移植** 下：每个 hook 一项，带有文件和行号、它用的特征码、替代它的 CDAL ID，以及用来替换旧调用的代码。代码会写上你自己的 detour 和保存原函数的变量，即使旧调用在 `if` 里面，或者通过 `(void*)&MyDetour` 这样的类型转换传递它们也一样。像 `MH_Initialize` 这样的初始化调用是单独的一项：hook 都迁移完之后删除它。等待 CDAL ID 的项会与你要处理的项分开列出。最后一项是把旧的 hook 库从构建中去掉，当已经没有 hook 调用、而且“检查”在构建文件中找不到 MinHook、SafetyHook 或 Detours 时，它会自动勾选。

每个 `cdal_port::require("Feature", {...})` 中的功能名称，就是“检查”计为一个功能的名称，也是 **登记** 向玩家显示的名称，所以请给每个功能起一个独立的名字（Studio 给出的代码以计划中的功能名称开头）。[把你的 .asi 模组迁移到 CDAL](PORTING_GUIDE.md#方式-a用-cdal-studio)（中文）配有截图，逐步讲解这一过程。

![已从游戏中消失：旧 hook、CDAL 的说明以及替代代码](../img/porting/studio-check-gone.png)

每个用到游戏已不再有的代码的部分，都会在 **已从游戏中消失** ① 下得到一项，附有 CDAL 对已退役 ID 的说明 ②（为什么消失、现在该用什么），以及两种修复方法之一：

- **使用替代项。** 当说明指出了当前的 ID 时，该项会写出它们并给出代码 ③：在其中第一个可 hook 的位置上的 hook（如果它是函数内部的一条指令，就是 mid hook），或者当说明让你改为读取全局变量或结构体偏移时，给出带有这些读取的 `require()`。替代项是游戏中的另一个位置，所以请阅读它的说明，按照它的寄存器和参数重写回调。
- **需要重新映射。** 当还没有任何当前 ID 覆盖这段代码时，**申请新位置** ④ 会打开 GitHub 上 CDAL 的 **Request an ID** 表单并填好内容：旧代码做了什么、模组的旧特征码以及模组名称。在那里补充你的模组做什么，然后提交。维护者会在当前游戏中找到效果相同的位置并添加 ID；在下一版 CDAL 数据中，“检查”会显示该项及其 ID 和代码。在此之前，请用 `require()` 让这个功能保持关闭，使模组的其余部分正常运行。当新的扫描不再找到旧调用和特征码时，该项会自动勾选。代码假定安装函数返回 `false` 表示“关闭”；请按你的函数的表示方式修改，并先阅读该 ID 的说明（寄存器、偏移）。

### 4. 检查

当你打开这一步时，Studio 会用 AGENTS.md 中的 “Done means” 清单检查你的源码；之后你每次保存模组文件夹中的文件，它都会自动再检查一次。移植时请把这一步开在编辑器旁边，看着红色的行变绿。**重新检查** 可以手动运行。清单如下：

- `DllMain` 只检查进程并启动线程。Studio 会读取其 CDAL 构建的函数体及它调用的函数，并逐一指出不该出现在那里的调用。
- 线程调用 `cdal::init()` 并记录 `cdal::last_error()`。
- 每个功能有一个包含其全部 ID 的 `require()`。
- 没有已退役的 ID。在你的游戏版本上没有值的 ID 会被标出。
- 没有残留任何游戏地址、RVA 或字节特征码。
- 每个游戏 hook 和补丁都通过 `cdal::hooks`（Win32 和 DirectX hook 可以保留），构建中也没有残留 MinHook、SafetyHook 或 Detours。
- 构建定义了 `CDAL_SHARED`，链接了 `cdal.lib`，并且不附带 `cdal.dll`。
- 没有留下未移植的其他程序（已验证的非 PE `.rc` 数据资源以及 Windows/图形 DLL 加载不计入），也没有留下对游戏文件哈希或版本的检查。

“检查”顶部会显示 **已完全移植** 或 **部分移植**，列出剩余事项（附带 **申请** 的待定 ID、未移植程序、地址包工作、已禁用功能）以及来自 `cdal-port-handover.md` 的非阻塞代理说明。红色行优先于“已完全移植”的交接结论。

红色的行必须在发布前修复。黄色的行值得看一看。每一行都写明它找到的文件和行号。这一步还会根据你用到的功能，算出模组页面上的 **"Requires CDAL x.y"**（例如 `func_start` / `find_in_func` 对应 `0.8`，`find_ptr` 对应 `0.9`，`read store32` 对应 `0.9.2`） 那一行，并与你游戏中的 `cdal.dll` 比较：如果你的较旧，它会在你测试之前告诉你。**复制为清单** 会以 Markdown 格式复制清单。

Lua 脚本会检查 `script.json`、同步的 `uses`/`needs_ids` 组合包（含 `"photo"`）、`locales/*.json` 词库、`game.photo.*` 调用，以及缺失或已退役的 ID。对于使用 `game.focused_player()` 或 `character_changed` 的脚本，Studio 会提示需要设置 `[Lua] SnapshotProvider=1`。

#### 构建并放入游戏

在检查项下面，**构建并放入游戏** 完成移植之后的两步：

1. **构建** 会构建模组（Release，x64）。模组根目录有 `CMakeLists.txt` 时，会用 Visual Studio 安装的 CMake（或 `PATH` 上的 CMake）构建到模组文件夹的 `build\cdal-studio` 中；否则会用 MSBuild 构建第一个 `.sln`（或 `.vcxproj`）。它需要带“Desktop development with C++”的 Visual Studio 2022 或其 Build Tools（CMake 还需要“C++ CMake tools for Windows”）。Studio 会显示它构建出的文件，或者每个错误及其文件和行号；**显示构建输出** 里有其余内容。
2. **放入游戏** 会把 `.asi` 模组复制到 `bin64\<name>.asi`，或把导出 `bsx_plugin_query` 的 BSX 插件复制到 `bin64\BSX\plugins\<name>.dll`，并先备份已有文件。操作前请先关闭游戏；不同文件名的旧版本请自行移除。
3. **打开实时日志** 会在你测试时跟踪 `CDAL\hooks.log`。

用其他方式构建的模组（脚本、其他编译器）会得到一个说明这一点的错误：请照你平常的方式构建它。

### 5. 发布

1. **登记文件**，像 `cdal enroll --source` 一样从你的源码中填写（源码还没有 `require()` 时，使用“映射”的计划）。检查名称，标记 **核心** 功能并加上你的 Nexus Mods 页面；[登记模组](ENROLL.md)（中文）说明了登记能给你带来什么。
2. **每个游戏版本上的状态。** “继续可用”、“部分功能关闭”或“失效”，计算方式与[模组状态面板](ENROLL.md#状态的含义)（中文）相同。
3. **发送**：为 Discord **复制登记码**、使用 **Enroll a mod**，或保存 `<key>.json`。文件错误（如禁用字符）会阻止保存，直到修复为止。部分移植的模组需要先勾选确认；只要有功能处于关闭状态，就会提供可直接使用的模组页面说明文本。
4. **在游戏中测试**（仅高级模式）。测试步骤，以及一个打开实时日志的按钮。
5. **游戏更新之后**（仅高级模式）。届时你和你的玩家要做什么：你什么都不用做，玩家运行 `Update CDAL.cmd`（[游戏更新时会发生什么](GAME_UPDATES.md)，中文）。

## 工具

- **ID 浏览器。** 按名称、说明中的词语或编号搜索每个 CDAL ID：“apply stat delta”会把 `StatusComponent::ApplyStatDelta` 排在第一。可以按类型、区域或“在我的游戏版本上有值”筛选。每个 ID 会显示它是什么、寄存器或参数、经过检查的原型、它在每个版本上的地址和状态，以及它的签名。复制按钮会给出 C++ 名称、C 名称、`script.json` 条目或简短的 `ids::` 名称。
- **实时日志。** 在你游戏时跟踪 `CDAL\hooks.log`：每个 hook 和补丁、它的所有者和调用链、被拒绝的项及其原因，以及没有通过 CDAL 就 hook 了同一位置的模组。**出了什么问题** 会用通俗的话解释每次拒绝，例如与另一个模组的补丁冲突，或者某个 ID 在这个版本上没有地址，并链接到 ID 浏览器中的该 ID。把鼠标悬停在某一行上也能看到同样的解释。**只看我的模组** 和 **只看问题** 用于筛选列表。如果你的模组在游戏旁边写了自己的日志，Studio 也会显示它。
  - 它只读取上次查看之后新增的行，所以长时间游戏也几乎没有开销。超过 2 MB 的日志会从最后 2 MB 开始打开。
  - 游戏重新启动时，日志会从头开始：Studio 会注意到，清空列表并记录重启次数。
  - 当你在列表底部时，列表会跟随新行。向上滚动可以阅读，**跳到最新的行** 会把你带回来。
- **Lua 脚本器。** 对于手写脚本，Studio 会检查 [API 10 技能](../BSX_ABILITIES.md)及其所需的授权。 通过 **起始模板**（无代码 **调优包**、**可视化流程**、Lua）、**可运行示例**（包括 [Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md)）、**自定义功能**（模块化功能包 + **Helper Kit**）或 **AI Assist** 创建模组，在 CodeMirror 6 中编辑 `BSX/scripts/`（所有模式均可 `Ctrl+S` 保存，含高亮、补全、悬停、诊断），浏览 **完整 API**（**实机已验**、**预览**、**已知问题**徽章，包含 `bsx.i18n`/交互事件）、**示例片段** 与 **指南**，使用 `tweaks.json` v6（**调整项** + **实时预览**）与 `flow.json`（**可视化流程**、2D HUD 画布、镜头/HUD/血迹/物理动作、实时游戏选择器 -> `main.lua`，API 9；禁止覆盖手写 `main.lua`），管理脚本（**导入 .zip**、**启用**/**禁用**、**批准**/**撤销**、**启动游戏**），**热重载**、**游戏控制台**（`[Lua] DevMode=1`）、**VS Code**、离线测试（`bsx-lua-run --mock-world`）以及 **导出 .zip**（`bin64/BSX/scripts/…`、`INSTALL.txt`、Nexus 文本）。
- **检查器。** 开启 `[Lua] DevMode=1` 后（此处可一键开启，`[Lua] SnapshotProvider=1` 默认开启，同时通过 MCP `inspect_game` / `search_items` 只读开放），可查看实时玩家与世界状态、**UI 状态**（`world_map_open`、`main_menu_open`、`menu_open`）、XYZ 坐标、附近角色（`SnapshotProvider=1`）、实时 **事件监视**、全部实时 **数据表** 的分页搜索（含 `items`、`recipes`、**Wwise 音频**、**观测音频** 等，`-> 调优` / `-> 流程`）、共享 Lua `game.hooks` 覆盖（`BSX/lua_overrides.ini`）以及 C++ `.asi` 重叠（`CDAL/hooks.log`）。
- **上次游戏运行。** 从 `bin64` 本地查看 `CDAL\session.json`、`CDAL\runs\*` 归档、崩溃/卡死/退出报告（含 `Signature:` 与疑似组件）、已禁用功能（含 `error_code`）、已挂钩组件、重复 ASI、外部挂钩、归档二进制文件，以及 `hooks.log` / `bsx.log` 末尾并复制摘要。
- **设置。** 高级模式、语言（[TRANSLATING.md](../../maintainers/TRANSLATING.md)）、游戏与 SDK 文件夹、作者名、ID 目录、主题、**界面缩放**（`75%–125%`）、**脚本字号**、**复制 MCP 配置** 和 Studio 日志。

### 键盘

| 按键 | 前往 |
|---|---|
| Ctrl+1 到 Ctrl+5 | 五个步骤（基础模式下为 Ctrl+1 到 Ctrl+3：移植、检查、登记） |
| Ctrl+K | ID 浏览器，搜索框已就绪（高级模式） |
| Ctrl+L | 实时日志（高级模式） |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | 缩小、放大或重置界面 |

Studio 会记住窗口的大小和位置。

## 出现问题时

Studio 会在出问题的界面上说明什么失败了、接下来该做什么。除此之外：

- **黑色窗口打开后立刻关闭。** 你启动的是 SDK 中的 `tools\cdal-studio.exe`。那是 Studio 的[命令行](#命令行)，不是应用。请用 `CDAL-Studio-<version>-setup.exe` 安装应用（[安装](#安装)），然后从开始菜单启动 **CDAL Studio**。从 0.7.5 起，双击 `cdal-studio.exe` 会打开已安装的应用，或者说明这一点并等待你按回车。
- **Studio 日志。** Studio 会把它做的每件事，以及每个错误及其原因，写入 `studio.log`。在 Windows 上，它位于 `%LOCALAPPDATA%\dev.cdal.studio\logs\`。**设置 > Studio 日志** 会显示它的末尾，并带有 **打开文件夹**。如果 Studio 本身崩溃，日志中会有一行 `PANIC` 说明崩溃位置。
- **报告错误。** **设置 > 生成错误报告**，然后点击 **复制报告**。报告包含 Studio 版本、游戏版本、ID 目录、准备步骤的检查结果和 Studio 日志的末尾，其中你的用户文件夹会被替换为 `%USERPROFILE%`。把它粘贴到 GitHub issue 或 Discord 服务器中。
- **"Holds more than 60000 files and folders"（包含超过 60000 个文件和文件夹）。** 你选择了一个驱动器或整个用户文件夹。请选择包含模组自身源码的文件夹。
- **没有找到特征码。** 扫描没有找到任何字节特征码、地址或 hook。请确认你选择的是源码文件夹，而不是放构建好的 `.asi` 的文件夹。如果你只有 `.asi`，[ID 申请工具](../REQUEST_IDS.md)会在游戏中运行它，找出它用到的地址。
- **“Studio 在这里遇到了错误”。** Studio 内部有东西失败了。窗口仍然可以继续使用；详情在 Studio 日志中。请生成错误报告（见上文）并发送。
- **"Studio's settings were damaged"（Studio 的设置已损坏）。** Studio 无法读取 `settings.json`，把它保存为 `settings.json.bad`，并以默认设置启动。如果找不到游戏和 SDK 文件夹，请在“准备”中重新选择。
- **点击“用我的 AI 智能体移植”之后，Studio 看起来仍然很忙。** 其实没有：智能体在它自己的 **CDAL port** 窗口中工作（[下一步：移植](#下一步移植)）。
- **Studio 显示的游戏版本比你预期的旧。** Steam 还没有安装游戏更新：等它完成，然后切换回 Studio。如果“准备”给出的文件夹不是你玩游戏用的那个，请用 **游戏文件夹…** 选择你的 `bin64`。
- **CDAL 更新后状态看起来已过期。** 按 **设置 > ID 目录 > 从 GitHub 更新**（[Studio 的 ID 列表](#1-准备)），或者用同一处的 **从文件夹加载…** 加载新的 SDK 或仓库检出中的目录。如果用这种方式加载的目录之后被移动或损坏，Studio 会在启动时告诉你，并使用它内置的目录。

你的设置在 `%APPDATA%\dev.cdal.studio\settings.json` 中。删除这个文件即可从头开始。

### SDK 被解压到了游戏中

当 `bin64` 中有 SDK 的 `include\cdal\cdal.hpp` 或 `lib\cdal.dll` 时，“准备”会警告 **游戏里的 CDAL SDK 文件**。修复方法：

1. 关闭游戏。
2. 把 `CDAL-SDK-<version>.zip` 重新解压到一个单独的文件夹，例如 `C:\CDAL-SDK`，并在 Studio 中选择它（“准备”中的 **SDK 文件夹…**，或“设置”）。
3. 从 `bin64` 中删除只有 SDK 才有的内容：文件夹 `include`、`lib`、`docs`、`python`、`db`、`tools` 和 `examples`，以及文件 `README.md`、`CHANGELOG.md`、`AGENTS.md`、`CLAUDE.md`、`CONTRIBUTING.md`、`llms.txt`、`LICENSE` 和 `THIRD_PARTY_NOTICES.md`。保留 `cdal.dll` 和 `CDAL` 文件夹，以及 `CDAL` 里面的许可证文件。
4. 如果你使用 BSX：SDK 的 `bsx` 文件夹进入了游戏的 `BSX` 文件夹。删除 `bin64\BSX` 和 `bin64\BSX.asi`，然后把 `CDAL-BSX-<version>.zip` 重新解压到 `bin64`。你自己的 BSX 插件和脚本在 `BSX\plugins` 和 `BSX\scripts` 中：请先把它们复制出来。
5. Studio 被安装到了游戏中（**游戏文件夹里的 CDAL Studio**）：运行该文件夹中的 `uninstall.exe`，然后重新运行安装程序并保留它建议的文件夹。

## 命令行

`cdal-studio` 不打开窗口也能运行同样的检查。SDK zip 中带有它，即 `tools\cdal-studio.exe`（从 0.7.1 起）。你也可以在仓库根目录用 `cargo build --release -p cdal-studio-cli` 构建它；构建结果是 `target/release/cdal-studio.exe`。

在终端中运行它：在文件资源管理器中打开 SDK 的 `tools` 文件夹，点击地址栏，输入 `cmd` 并按回车，然后输入下面的命令。双击 `cdal-studio.exe` 不会运行任何命令：它会打开已安装的 Studio 应用，或者说明去哪里获取并等待你按回车。当你从资源管理器带着命令启动它时（快捷方式，或把文件夹拖到它上面），它会在结束时等待回车，让你能看到结果。当它的输入或输出被重定向时，它从不等待，所以脚本和 AI 智能体不会被卡住。

```
cdal-studio doctor                         find the game and check CDAL, its data, the ASI loader and BSX
cdal-studio status                         玩家已安装的内容、已发布的内容，以及下一步该做什么
cdal-studio install --bsx --loader         安装或更新 CDAL、BSX 和 ASI 加载器（--bsx、--loader 可选）
cdal-studio uninstall --yes                移除 CDAL 和 BSX；保留脚本、设置、其他模组和加载器
cdal-studio uninstall --bsx-only --yes     仅移除 BSX 和 Lua；CDAL 保留
cdal-studio ids apply stat delta           search the IDs; an ID number shows that ID in full
cdal-studio scan <mod source> -o scan.md   the port scan (same report as port-scan)
cdal-studio plan <mod source> --name "My Mod" --sdk <SDK folder> -o <folder>   (--part core.asi=<its source>)
cdal-studio setup <mod source> --name "My Mod" --sdk <SDK folder>   "Set it up for me": the copy, set up, and what's left
cdal-studio todo <copy>                    what's left to port in that copy; exit 1 while items are open
cdal-studio check <mod source>             the "Done means" checks, the verdict and what's left; exit 1 on a failure
cdal-studio build <mod source> --install   build it (Release, x64) and copy the .asi into the game's bin64
cdal-studio new cpp --name "My Mod" --sdk <SDK folder>
cdal-studio enroll [--source] <mod source> --name "My Mod" --author me -o my-mod.json   (--code, --pinned-addresses, --bsx-plugin, --public-ids)
cdal-studio inspect MyMod.asi              a built mod: its patterns and their IDs, hook library, source links
cdal-studio fetch <GitHub link> --dir <folder>   download a mod's source; prints the folder to port
cdal-studio hooks --owner "My Mod"         read CDAL\hooks.log, with what to do under each refusal
cdal-studio last-run [--game <bin64>] [--run <id>]   read the latest or archived CDAL session, notes, off features and logs
cdal-studio bsx-config --set Lua.DevMode=1             read or update BSX, BSX Lua and Overlay INI switches
cdal-studio mcp [--game <bin64>] [--sdk <folder>] [--allow-deploy]   Model Context Protocol stdio server
```

在任何命令后加上 `--json` 可得到 JSON 输出，加上 `--catalog <folder>` 可使用更新的 `docs/reference/ids.json`。单个 ID 的 JSON 还会按构建给出 `why_none`。`cdal-studio help` 会列出所有选项。

各命令的作用：`doctor` 查找游戏并检查 CDAL、它的数据、ASI 加载器和 BSX；`ids` 搜索 ID，给出 ID 编号时会完整显示该 ID；`scan` 是移植扫描（与 `port-scan` 的报告相同）；`setup` 就是“替我设置”：创建副本、完成设置并列出剩余内容；`todo` 列出副本中剩余待移植的内容，仍有未完成项时以 1 退出；`check` 运行 “Done means” 检查，失败时以 1 退出；`build` 构建（Release，x64）并把 `.asi` 复制到游戏的 `bin64`；`enroll` 生成登记文件（`--code`：用于 Discord 的一行登记码）；`inspect` 读取构建好的模组：它的特征码及其 ID、hook 库和源码链接；`fetch` 下载模组源码并输出要移植的文件夹；`hooks` 读取 `CDAL\hooks.log`，并在每次拒绝下面说明该怎么做；`last-run` 读取最新或归档会话、报告、已禁用功能与记录；`bsx-config` 读取或更新 BSX、BSX Lua 与 Overlay 的 INI 开关；`mcp` 启动 Model Context Protocol 的 stdio 服务器。

## 维护者须知

- Rust 工作区位于仓库根目录（[studio/README.md](../../../studio/README.md) 列出了它的各个部分）：`studio/core`（检查逻辑，由应用和命令行共用）、`studio/cli` 和 `studio/app/src-tauri`。界面使用 `studio/app/src` 中的 Svelte 5。
- `studio/core` 在构建时会嵌入 `docs/reference/ids.json`。`python -m cdal_tools gen` 改动目录后，请重新构建 Studio。
- 移植扫描复制自 `python/cdal_tools/port_scan.py`，登记规则复制自 `python/cdal_tools/mods.py`。任一 Python 文件改动时，也要改动对应的 Rust 副本，然后运行 `cargo test --workspace` 和 `python -m pytest python/tests/test_studio_parity.py`（它会在示例上比较两种扫描，`cdal-studio` 没有构建时会跳过）。
- 提交拉取请求之前：运行 `cargo test --workspace`，并在 `studio/app` 中运行 `npm run check` 和 `npm run build`。
