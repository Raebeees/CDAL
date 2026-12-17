<!-- translated from STUDIO.md @ c9b7d434 -->
# CDAL Studio：1 つのウィンドウで MOD を移植・作成する

> このページは自動翻訳です。[英語版](../STUDIO.md)が正となります。誤りは CDAL の Discord の #porting-help でお知らせください。リンク先のページは、日本語と書かれたもの以外は英語です。

CDAL Studio はプレイヤーと MOD 作者向けのデスクトップアプリです。プレイヤーは[プレイヤー画面](#プレイヤー画面)で CDAL をインストール、更新、確認できます。作者向けには[基本モード](#基本モードと詳細モード)があり、3 つの選択肢が表示されます。自分の AI エージェントで MOD を移植する、メンテナーに移植を頼む、すでに CDAL で動いている MOD を登録する、の 3 つです。[AGENTS.md](../../../AGENTS.md)、[PORTING.md](../../agents/PORTING.md)、[ENROLL.md](ENROLL.md)（日本語）とポートスキャンがすることを、Python もターミナルも使わずに 1 か所でできます。

Studio は Public Beta です。MOD のソースを変えることはありません。ソースを読み、その横に新しいファイルを書くだけで、それもボタンを押したときだけです。

同じチェックができるコマンドライン版 `cdal-studio` もあります。AI コーディングエージェントやスクリプトから使えます（[コマンドライン](#コマンドライン)）。

## インストール

1. CDAL の [Releases](https://github.com/cdal-dev/CDAL/releases) ページを開き、最新のリリースから `CDAL-Studio-<version>-setup.exe` をダウンロードします。0.7.1 以降のリリースに含まれています。0.7.0 以前の場合は、下の手順で Studio を自分でビルドしてください。
2. それを実行します。Studio は自分の Windows ユーザーだけにインストールされるので、管理者権限は要りません。スタートメニューにも追加されます。提案されたフォルダーはそのままにしてください。Studio のものはゲームフォルダーには何も入りません。ゲームフォルダーに入っていると、セットアップが警告します。
3. インストーラーにはまだ署名がないため、Windows に「Windows によって PC が保護されました」と表示されることがあります。**詳細情報**（英語版の Windows では **More info**）をクリックし、**実行**（**Run anyway**）をクリックします。先にファイルを確かめるには、PowerShell で `Get-FileHash CDAL-Studio-<version>-setup.exe` を実行し、リリースの `SHA256SUMS.txt` にあるその行と比べます。

それぞれのダウンロードの置き場所：

| ダウンロード | 置き場所 | 中身 |
|---|---|---|
| `CDAL-<version>.zip` | ゲームの `bin64` に解凍する | `cdal.dll` と `CDAL` フォルダー。プレイヤーがインストールするものと同じです |
| `CDAL-BSX-<version>.zip` | ゲームの `bin64` に解凍する。BSX プラグインと Lua スクリプトを使うときだけ | `BSX.asi` と `BSX` フォルダー |
| `CDAL-SDK-<version>.zip` | `C:\CDAL-SDK` のような、**ゲームの外**の専用フォルダーに解凍し、Studio でそのフォルダーを選ぶ | MOD をビルドするためのヘッダー、`cdal.lib`、ドキュメント、ツール |
| `CDAL-Studio-<version>-setup.exe` | 実行し、そのフォルダーのままにする | Studio アプリ |

SDK は決してゲームフォルダーに入れません。SDK の `lib\cdal.dll` が 2 つ目の `cdal.dll` になり、SDK の `bsx` フォルダーがゲームの `BSX` フォルダーに混ざってしまうからです。入れてしまった場合は、[SDK をゲームに解凍してしまったとき](#sdk-をゲームに解凍してしまったとき)を見てください。

同じリリースの SDK zip には、Studio のコマンドライン `tools\cdal-studio.exe` が入っています（[コマンドライン](#コマンドライン)）。これはアプリではありません。ウィンドウはなく、ダブルクリックするとインストール済みのアプリを開くか、アプリがなければ入手先を案内します。SDK の `tools\README.txt` に、それぞれのツールの説明があります。

Windows 10 または 11 で Studio を自分でビルドするには：

1. [Rust](https://rustup.rs) と [Node.js 22](https://nodejs.org) をインストールします。Rust のバージョンはリポジトリの `rust-toolchain.toml` が決めます。
2. [Tauri の前提条件](https://v2.tauri.app/start/prerequisites/)、つまり Visual Studio 2022 の C++ ビルドツールをインストールします。WebView2 は Windows 10 と 11 に最初から入っています。
3. ターミナルでリポジトリの `studio/app` フォルダーに移動し、次を実行します：
   ```
   npm ci
   npm run tauri build
   ```
4. インストーラーはリポジトリのルートの `target/release/bundle/` にできます（セットアップの `.exe` は `nsis/`、`.msi` は `msi/`）。アプリ単体は `target/release/cdal-studio-app.exe` です。

Studio 自体を開発しているときは、`npm run tauri dev` でライブリロード付きで起動できます。

Command Center のあるメンテナーの PC では、**CDAL app update** というタスクが、Studio を変える `main` へのマージのたびに Studio をビルドし直してインストールします。

## プレイヤー画面

新しくインストールした Studio はこの画面で開きます。すでに Studio で MOD の作業をしたことがある場合は、作者向けツールで開きます。サイドバーの **MOD 作者向けツール**と**プレイヤー画面**で切り替えられ、Studio は選択を覚えています。

- **ホーム**は Steam からゲームを見つけ、次にすることを 1 つだけ表示します：**CDAL をインストール**、**アップデート**、または何もなし。ゲームに ASI ローダーがなければ公式の Ultimate ASI Loader を追加します。すでにあるローダーは変更しません。お使いのゲームバージョン向けの CDAL がまだ準備できていないときは、赤で表示します。
- **CDAL を使うあなたの MOD** には、CDAL を使う MOD が [MOD 状況のサイト](https://cdal-dev.github.io/status/mods.html)の結果とともに並びます。**動作**は、MOD に必要なアドレスが CDAL にあるという意味で、ゲーム内でテストしたという意味ではありません。
- **その他**には、バージョン、アドレスの自動更新、BSX オーバーレイのスイッチ、**修復**、**アンインストール**があります。BSX と Lua だけを削除することも、CDAL も削除することもできます。他の MOD と ASI ローダーは残ります。
- **診断**には、プレイ中に起きたことが表示されます：クラッシュ、フリーズ、動作した MOD、オフだった機能。**レポートをコピー**で Discord 用にコピーできます。

インストール、更新、アンインストールの前にゲームを終了してください。

## 基本モードと詳細モード

作者向けツールは**基本モード**で開きます。ほとんどの作者に必要なものだけが表示されます：

1. **ホーム**には 3 つの選択肢があります：
   - **自分の AI エージェントで移植する**。MOD のソースフォルダーを選びます。Studio はそれを読み、すべてのアドレスを CDAL と照らし合わせ、**移植**で MOD のコピーの中に AI エージェントを起動します（[次：移植する](#次移植する)）。
   - **CDAL のメンテナーに移植を頼む**。GitHub の **Port my mod** フォームを開きます（[We can port it for you](../MOD_AUTHORS.md#we-can-port-it-for-you)）。
   - **MOD を登録**。すでに CDAL で動いている MOD 向けです。そのフォルダーを選ぶと、Studio が**登録**を開きます（[5. 公開](#5-公開)）。

   その下の小さなリンクから、AI を使わずに移植する、新しい MOD を始める、ビルド済みの `.asi` を読む、ができます。ゲームに CDAL がないなど PC 上の問題は、ホームの一番上に**見せて**と一緒に表示され、それを押すとセットアップが開きます。その下の 1 行は、ゲームのアップデート後に何が起きるかを説明し、[GAME_UPDATES.md](GAME_UPDATES.md)（日本語）にリンクしています。選択肢にマウスを重ねると詳しい説明が出ます。
2. **移植**は、詳細を省いたマップです。MOD が使うゲームのアドレスのうちいくつが CDAL にあるか、**ゲームから消えた**アドレスと**まだ CDAL にない**アドレスのすべて（ファイルと行つき）、まだ CDAL にないものに使う **ID を探してリクエスト**、そして**次：移植する**が表示されます。
3. **チェック**は、対応が必要な行だけを表示します。問題のない行は 1 行にまとめられ、**表示する**で開けます。その下の**ビルド**と**ゲームに入れる**で、移植したものをビルドし、`bin64` にコピーします（[ビルドしてゲームに入れる](#ビルドしてゲームに入れる)）。
4. **登録**は、ソースの `require()` 呼び出しから機能を読み取り（名前は `cdal::Feature` から付きます。移植前なら移植の計画から読みます）、お使いのゲームビルドでの状態と、**登録コードをコピーして Discord を開く**を表示します。1 行のコードがクリップボードに入るので、#mod-status に貼り付けます。もう 1 つの方法は **GitHub のフォームを使う**です（[ENROLL.md](ENROLL.md)、日本語）。任意の Discord ユーザー ID は**その他のオプション**の中にあります。マウスを重ねると、自分の ID の調べ方が出ます。
5. **Lua スクリプター**（ツール内）は、基本モードでも BSX Lua エディター、Visual Flow ビルダー、Tweak パックエディターを開けます。生成された hook を使うには Changes の承認が必要です。hook が利用できない場合は、スクリプトのログを確認してください。既存のフローにもこの確認処理を追加するには、再コンパイルしてください。
6. **前回のゲーム実行**（ツール内）は、基本モードでも `bin64` から最新および保存された CDAL セッション、クラッシュ/ハングノート、無効な機能、重複 ASI、外部フック、ログ末尾を確認できます。

**詳細モード**では、この下に書いてあるすべてが表示されます。5 つのステップすべて、ID ブラウザー、ライブログ、インスペクター、スキャンの件数、**ID を追加**付きの機能カード、計画、機能ごとの C++、スキャンレポート、**計画を MOD のフォルダーに保存**、登録の JSON、各ゲームビルドでの状態です。サイドバーの下か設定にある**詳細モード**でオンにします。Studio はこの選択を覚えています。どちらのモードも同じようにスキャンします。

## 5 つのステップ（詳細モード）

ウィンドウの左側に 5 つのステップが並びます。点の色がそれぞれのステップの状態を示します。赤は直すものがあること、緑は完了を意味します。どのステップにもいつでも戻れます。

### 1. セットアップ

Studio は何も聞かずに PC をチェックします：

- **ゲーム**。Steam から `CrimsonDesert.exe` を見つけ、ファイルそのものからゲームビルド（たとえば `1.0.0.3576`）と、読んだフォルダーを示します。これはディスク上のビルドです。Steam がゲームのアップデートをまだインストールしていなければ古いビルドのままで、Studio は自分が知っている新しいビルドも示します。Studio が作られた後に出たビルドは、ゲーム内の CDAL データから名前が付きます。このデータは `Update CDAL.cmd` が最新に保ちます。Steam でゲームが複数のフォルダーにある場合、Studio は最初のものを読み、すべてを一覧にします。プレイに使う `bin64` を選んでください。
- **CDAL**。`cdal.dll` がインストールされていることと、`CDAL/` のデータがこのゲームビルドそのものに対応していることを確かめます。`cdal.dll` のバージョンを、Studio が作られたときの CDAL リリースと比べます。古ければ警告と更新の手順を表示します（`bin64\CDAL` の `Update CDAL.cmd` を実行して `Y` と答えるか、最新の `CDAL-<version>.zip` を手作業で `bin64` に解凍します。0.7.0 以前の `Update CDAL.cmd` では手作業が必要です）。新しければ、そのことを書き添えます。
- **ASI ローダーと BSX**。インストールされているかどうかです。ローダーはファイル内の名前で判別し、`bin64` の MOD を読み込ませない設定があればその名前を示します（BSX は BSX プラグインと Lua スクリプトで必要です。BSX にプラグインがない場合や、ゲームビルドに検証済み BSX フックがない場合は警告します）。このページの **BSX 設定** では、`[BSX]` / `[Lua]` / `[Overlay]` の INI 設定（`Delay` 0-3600 秒、`Gamepad`、`UncheckedBuild` を含む、ツールチップ付き）を切り替えられます（ほとんどの変更にはゲームの再起動が必要です）。
- **CDAL SDK**。解凍した `CDAL-SDK-<version>.zip` です。新しい C++ と BSX のプロジェクトには、ヘッダーと `cdal.lib` のために必要です。Studio はそのバージョンを読み、Studio が知っている CDAL より古いとき、またはゲームの `cdal.dll` より新しいとき（テストできない機能を使ってビルドしてしまうため）に警告します。
- **何がどこにあるか**。SDK のファイルが `bin64` にあるとき、選んだ SDK フォルダーがゲームフォルダーの中にあるとき、または Studio 自体がそこにインストールされているときに警告します。ホームにも**見せて**と一緒に表示されます。
- **Studio の ID リスト**。Studio は、ビルドされたときの CDAL の ID のリストを持っていて、1 日に 1 回、GitHub にある CDAL のデータリリースから最新のリストを自動で取得します（**設定 > ID カタログ > GitHub から更新** ですぐに取得できます）。GitHub が匿名リクエストを制限した場合は Studio が理由を表示し、[GitHub CLI](https://cli.github.com) でサインインできます。CDAL のデータがリストの知らないゲームビルドに対応している場合は、Studio がそう伝えます。最新の SDK を選ぶ方法も使えます。Studio は再起動なしで SDK の新しいリストを自動で使います。
- **Python と GitHub CLI**。任意です。Python が必要なのは、リクエストとアドレスパックのツールだけです。

失敗したチェックは問題を示し、それを直すか直し方を示すボタンがあります。ゲームフォルダーを選ぶ、CDAL の Releases ページを開く、SDK フォルダーを選ぶ、などです。Steam がゲームを知らない場合（Steam 以外のコピー）は、`bin64` フォルダーを手で選んでください。

CDAL を `bin64` に解凍するなど、Studio の外で何かを直しましたか？ Studio のウィンドウに戻ると、自動でもう一度チェックします。

チェックの下の **bin64 の .asi MOD** には、ゲームにインストールされているすべての MOD が並びます。すでに CDAL を通している MOD は緑です。MOD をクリックすると、それが何を使っているかが見られます（[.asi しかない場合は？](#asi-しかない場合は)）。

### 2. 開始

選択肢は 2 つです：

- **既存の MOD を移植する**。MOD のソースコード（C、C++、Rust、C#、Lua）のフォルダーを選ぶか、どのステップからでもフォルダーを Studio のウィンドウにドラッグします。Studio は最近使ったフォルダーを覚えていて、起動時に最後のフォルダーをもう一度開きます。
  - GitHub や Nexus からのダウンロードは、もう 1 つのフォルダーしか入っていないフォルダーに解凍されることがよくあります（`My-Mod@1a2b3c4\My-Mod\src\...`）。Studio は内側のフォルダーを開くので、パスは `src\...` と表示されます。
  - Studio はフォルダーから MOD の名前を付けます。`Owner__My-Mod@1a2b3c4` も `My-Mod-main` も `My-Mod` になります。名前はマップで変えられます。
  - 移動または削除された最近のフォルダーは、メッセージとともにリストから外されます。
- **.asi しかない場合は？** [下](#asi-しかない場合は)を見てください。
- **新しい MOD を作る**。種類を選び、名前を入力して**プロジェクトを作成**を押します：
  - **C++ MOD（.asi）**：プロセスチェック、ワーカースレッド、`cdal::init()`、機能ごとに 1 つの `require()`、そして自分の MOD が所有する hook を含む CMake プロジェクトです。`cdal.lib` をリンクし、`cdal.dll` は同梱しません。
  - **BSX プラグイン（C）**：自分の ID を一覧にした BSX プラグインです。BSX は読み込む前にそれらを確かめます（`BSX.Overlay.UI/1` と `BSX.World/1` を使う **HUD** テンプレートも選べます）。
  - **BSX Lua スクリプト**：`script.json`、`main.lua`、`settings.ini` です（`basic`、`panel`、`gameplay`、`tweak_pack` または `visual_flow` テンプレート）。コンパイラーは要りません。

  どのプロジェクトにも、README と AI エージェント向けの AGENTS.md が付きます。Studio は、すでにファイルがあるフォルダーには書き込みません。

#### .asi しかない場合は？

ビルド済みの MOD は移植できません。移植はソースコードを変えるもので、`.asi` にはソースがないからです。それでも Studio は、MOD が何を使っているかを示し、ソースへの道を案内できます。開始で **.asi しかない場合は？** を押すか、`.asi` をウィンドウにドロップするか、セットアップで MOD をクリックします。Studio はファイルを読み（実行は決してしません）、次を表示します：

- **すでに CDAL を使っているか**（`cdal.dll` を読み込むか）。使っていれば、移植するものはありません。
- **バイトパターン**。多くの MOD は、ゲームの中を探すためのパターンを `.asi` の中にテキスト、またはマスク付きのバイト列として持っています。Studio はそれぞれを、一致する CDAL の ID と、その現在のゲームビルドでの状態とともに一覧にします。現在のビルドでアドレスのない ID にしか一致しないパターンは、MOD の中でもおそらく失敗しているので、その機能はこのゲームバージョンではたぶん壊れています。
- **hook ライブラリ**（MinHook、SafetyHook、Detours など）、`CrimsonDesert.exe` をチェックしているかどうか、読み込む DLL。
- **ソースがありそうな場所**。ファイルの中に書かれた GitHub と Nexus のリンクです。GitHub のリンクがあれば、**ソースを入手して移植**でソースを `Documents\CDAL Studio\sources` にダウンロードし、マップで開きます。もう一度押すと、すでにあるコピーを開きます。

リンクがない？ MOD の Nexus ページにソースへのリンクがよくあります。なければ作者に聞いてください。ソースがなくても、[ID リクエストツール](../REQUEST_IDS.md)が MOD をゲームで動かして、MOD が使うゲームのアドレスを記録します。他人の MOD を自分用に移植するのは問題ありません。移植したものを公開するには、元の作者の許可が必要です。

### 3. マップ（移植のみ）

Studio はソースにポートスキャンをかけます。`python -m cdal_tools port-scan` と同じもので、一瞬で終わります。コメントだけの行（`//`、ブロックコメントの行、`;`、`--`）は数えないので、例として書いたパターンやコメントアウトした hook の呼び出しは出てきません。`#define` の行は数えます。そして次を表示します：

- コード内の**それぞれのバイトパターン**と、同じバイトを持つ CDAL の ID、その各ゲームビルドでの状態。
- CDAL のアドレスと同じ値の**ハードコードされたアドレス**。
- MinHook、SafetyHook、Detours、`VirtualProtect` を通した **hook とパッチの呼び出し**と、それぞれを置き換える CDAL のレシピ。
- **起動時のチェック**：`DllMain` がプロセスをチェックし、スレッドを開始しているか。
- **ほかのプログラム**：MOD が同梱する、または読み込む `.asi` や DLL と、ゲームのファイルのハッシュやバージョンのチェック。プログラムごとに、**この MOD は複数の部分からできています** がそのソースの場所を尋ねます。**フォルダーを選ぶ…** はそれをコピーの `parts/` に入れ、エージェントが 1 回の作業で両方を移植します。**持っていません** は移植されていないものとして記録します（[PORTING.md、レシピ 12](../../agents/PORTING.md#recipe-12-a-mod-that-carries-or-loads-another-program)）。

Studio は見つけたものを**機能**にまとめます。それぞれの hook の呼び出しを、そのアドレスを取得しているパターンに結び付け（同じ関数の中のパターン、`target = ScanForX(); SafetyHookMid::create(target, ...)` のように呼び出した関数の中のパターン、またはヘッダーの `static const char* kApply = "48 8B ...";` と hook の箇所の `FindPattern(kApply)` のように、名前付き定数や `#define` として置かれ hook の関数が使うパターン）、そのパターンを hook の機能に入れます。残りはソースファイルごとにまとめます。この結び付けはテキストの一致によるものなので、確かめてください。機能の名前を変えたり、ID を機能の間で動かしたり、入力補完で ID を追加したりできます（Enter で最初の候補を追加します）。それぞれの機能が、計画の中の 1 つの `require({...})` になります。他のステップを見ている間も、カードは置いたときのままです。**もう一度スキャン**は、カードを最初からやり直す前に確認します。

**同梱ライブラリも含める**をオンにすると、`minhook/`、`safetyhook/`、`third_party/` のようなフォルダーも読みます。自分のコードがそこにない限り、オフのままにしてください。

出力タブには次が表示されます：

- **計画**：PORTING.md と同じ、機能の表と手順。
- **機能ごとの C++**：機能ごとの `require()` 呼び出しと、ID ごとの `FunctionHook`、`MidHook` またはデータの読み取り。所有者は自分の MOD です。
- **AI エージェント向け**：どの AI コーディングエージェントにも使えるプロンプト。選んだ CDAL SDK フォルダーの名前を含み、AGENTS.md と計画に従うようエージェントに指示します。
- **スキャンレポート**：ポートスキャンの完全なレポート。

**計画を MOD のフォルダーに保存**は、`cdal-port-plan.md`、`cdal-port-features.cpp`、`cdal-port-ids.md`（各 ID の説明）、`cdal-agent-prompt.txt`、`cdal-port-scan.md` をそこに書きます。それ以外は何も変えません。ポートスキャン（ここでも `port-scan` でも）とチェックは、名前が `cdal-port-` または `cdal-agent-` で始まるファイルを飛ばします。これらは MOD のコードではないのに、パターンの名前を含むからです。

連続する行の複数の文字列リテラルとして書かれたパターン（`"48 8B 05 "` の次に `"?? ?? ?? ??"`）は、コンパイラーがつなげるのと同じように 1 つのパターンとして読みます。パターンのバイトが、廃止されたコードの ID と、同じ命令から読む現在の構造体オフセットの両方に一致する場合、Studio はそのコードを消えたものとして扱います（オフセットは hook の場所の代わりにならないからです）。

CDAL の ID がないパターンは、2 つの枠に分けて表示されます：

- **ゲームから消えたもの**：バイトが廃止された ID に一致します。今のゲームにはそのコードがもうないので、MOD のこの部分は、移植してもしなくても、すでに動いていません。そのパターンは移植しないでください。その部分を、廃止された ID の説明が示すものに移します。**次：移植する**の後、チェックがそれぞれを直し方とともに一覧にします（下を参照）。
- **まだ CDAL にない**：ゲームにはまだそのコードがありますが、CDAL に ID がありません。他の MOD も使えそうなアドレスは ID をリクエストします（[REQUEST_IDS.md](../REQUEST_IDS.md)）。**ID を探してリクエスト**で、SDK のリクエストツール（`tools\request-ids.ps1`）が PowerShell のウィンドウで起動します。ツールはそこで質問をし、インストールした MOD がゲームで使うすべてのアドレスを記録し、リクエストを記入します。SDK フォルダー（セットアップか設定）と Python が必要です。自分の MOD だけが必要なアドレスは、自分のアドレスパックに入れます（[PACKS.md](../PACKS.md)）。

#### 次：移植する

件数の下の枠に、3 つの方法があります。**メンテナーに頼む**は、MOD の名前を記入した **Port my mod** フォームを開きます。残りの 2 つはどちらも、MOD のコピーを隣に `<folder>-cdal`（または `-cdal-2` など）として、ビルド出力のフォルダーを除いて作り、そこで作業します。元のフォルダーは決して変わりません。その後 Studio はコピーを開くので、マップとチェックもコピーを追います。先に CDAL SDK フォルダーを選んでください（セットアップか設定）。プロンプトにその名前が入り、ビルドにも必要です。

**AI エージェントを使う**。Studio は計画、機能ごとの C++、プロンプト、スキャンレポートをコピーに入れ、そこでエージェントを起動します。PC で見つかったエージェントごとにボタンが表示されます：

- **Claude Code** と **Codex CLI** は、**CDAL port** という名前の新しいウィンドウでコピーの中で起動し、プロンプトのファイルを読んで MOD を移植するよう、すでに頼まれた状態になっています。
- **Cursor** と **VS Code** はコピーを開き、プロンプトをクリップボードに入れます。エージェントモードの AI チャットに貼り付けてください。
- **別の AI** はコピーを作ってプロンプトをコピーします。ファイルを編集できる他のどんなツールにも使えます。

Studio の役目は、エージェントが起動したところで終わりです。移植はエージェントのウィンドウで行われ、時間がかかることがあります。質問にはそのウィンドウで答えてください（Studio の後ろに開いた場合は、タスクバーで **CDAL port** を探してください）。Studio はチェックに切り替わります。チェックは見ているだけで、エージェントがファイルを保存するたびにコピーをもう一度チェックします。エージェントは最後に `cdal-port-handover.md` を書き、チェックがそれを読みます（下記）。エージェントが終わったら、結果をビルドしてテストしてください。

![エージェントを使わないタブ。Studio が代わりにセットアップするものの一覧（英語表示）](../img/porting/studio-port-without.png)

**エージェントを使わない** ①（**代わりにセットアップする** ②）。Studio は、答えが 1 つに決まる部分をコピーの中で行います：

1. `DllMain` の隣に `cdal_port.cpp` と `cdal_port.hpp` を追加します。プロセスチェック、機能が最初に求めたときの `cdal::init()`（`DllMain` からではなく、決まって MOD 自身のスレッドから）、機能がオフになった理由をログに書く `cdal_port::require(feature, {ids})`、hook のオプション用の `cdal_port::owner()`、そして MOD の隣の `<mod>.cdal.log` ファイルです。
2. `if (reason == DLL_PROCESS_ATTACH && !cdal_port::in_game_process()) return TRUE;` を `DllMain` の最初の行にします。
3. CDAL をビルドに追加します。`cdal_port.cpp`、`CDAL_SHARED`、SDK の `include` フォルダーと `cdal.lib` を、DLL をビルドする最初の `CMakeLists.txt` と、DLL をビルドするすべての Visual Studio プロジェクトに入れます。それ以外のビルドシステムには、やることの項目が 1 つ付きます。

ほかには何も変わらないので、コピーは元の MOD と同じようにビルドでき、動きます。残りは**チェック**の**移植の残り**にあります。hook ごとに 1 項目で、ファイルと行、使っているパターン、それを置き換える CDAL の ID、古い呼び出しの代わりに貼り付けるコードが付いています。コードには自分の detour と、元の関数を持っていた変数の名前が入ります。古い呼び出しが `if` の中にあったり、`(void*)&MyDetour` のようなキャストを通して渡していたりしても同じです。`MH_Initialize` のような準備の呼び出しは別の項目です。hook を移し終えたら削除してください。CDAL の ID を待っている項目は、自分の項目とは分けて表示されます。最後の項目、古い hook ライブラリをビルドから外す項目は、hook の呼び出しがなくなり、チェックがビルドファイルに MinHook、SafetyHook、Detours を見つけなくなると、自動でチェックが付きます。

それぞれの `cdal_port::require("Feature", {...})` の機能名は、チェックが 1 つの機能として数えるもので、**登録**がプレイヤーに見せるものです。なので、それぞれに別の名前を付けてください（Studio が出すコードは計画の機能名で始まります）。[.asi MOD を CDAL に移行する](PORTING_GUIDE.md#方法-acdal-studio-を使う)（日本語）で、スクリーンショット付きで流れを説明しています。

![ゲームから消えたもの：古い hook、CDAL の注記、置き換え先のコード（英語表示）](../img/porting/studio-check-gone.png)

ゲームにもうないコードを使う部分には、それぞれ**ゲームから消えたもの** ① に項目が付き、廃止された ID についての CDAL の注記 ②（なぜなくなったか、代わりに何を使うか）と、次の 2 つの直し方のどちらかが表示されます：

- **置き換え先を使う**。注記が現在の ID を挙げている場合、項目はそれを示し、コードを出します ③。hook できる最初の ID への hook（関数の中の命令ならミッド hook）か、注記がグローバルや構造体オフセットを読むよう書いている場合は、その読み取りを含む `require()` です。置き換え先はゲームの中の別の場所なので、その説明を読み、レジスターと引数に合わせてコールバックを書き直してください。
- **もう一度マップが必要**。まだどの現在の ID もそのコードをカバーしていない場合、**新しい場所をリクエスト** ④ で、GitHub の CDAL の **Request an ID** フォームを、古いコードがしていたこと、MOD の古いパターン、MOD の名前を記入した状態で開きます。そこに自分の MOD がすることを書き足して送信してください。メンテナーが今のゲームで同じ効果を持つ場所を見つけ、ID を追加します。次の CDAL データで、チェックはその ID とコードとともに項目を表示します。それまでは、MOD の残りが動くよう、`require()` でその機能をオフにしておいてください。新しくスキャンして古い呼び出しとパターンが見つからなくなると、項目に自動でチェックが付きます。コードは、インストール関数が「オフ」のときに `false` を返すと想定しています。自分の関数の返し方に合わせて変え、先に ID の説明（レジスター、オフセット）を読んでください。

### 4. チェック

このステップを開くと、Studio は AGENTS.md の「Done means」のリストをソースと照らし合わせてチェックします。MOD のフォルダーでファイルを保存するたびにも、自動でもう一度チェックします。移植している間、このステップをエディターの横に開いておき、赤い行が緑になっていくのを見てください。**もう一度チェック**で手動でも実行できます。リストは次のとおりです：

- `DllMain` はプロセスをチェックし、スレッドを開始するだけ。Studio は CDAL ビルドの本体と、そこから呼ばれる関数を読み、そこにあってはいけない呼び出しを 1 つずつ挙げます。
- スレッドが `cdal::init()` を呼び、`cdal::last_error()` をログに書く。
- それぞれの機能に、すべての ID を含む `require()` が 1 つある。
- 廃止された ID がない。ゲームビルドで値のない ID には印が付く。
- ゲームのアドレス、RVA、バイトパターンが残っていない。
- すべてのゲーム用 hook とパッチが `cdal::hooks` を通り（Win32 や DirectX の hook は残してよい）、ビルドに MinHook、SafetyHook、Detours が残っていない。
- ビルドが `CDAL_SHARED` を定義し、`cdal.lib` をリンクし、`cdal.dll` を同梱しない。
- 移植されていないほかのプログラムも（検証済みの非 PE の `.rc` データ資産や Windows・グラフィックス DLL の読み込みは対象外）、ゲームのファイルのハッシュやバージョンのチェックも残っていない。

チェックの一番上に **移植完了** か **一部移植済み** と、残りの項目（**リクエストする** 付きで値を待っている ID、未移植のプログラム、アドレスパックの作業、無効化された機能）および `cdal-port-handover.md` のブロッキングしないエージェントメモが表示されます。赤い行がある場合は「移植完了」の引き継ぎより優先されます。

赤い行は公開の前に直す必要があります。黄色い行は一度見ておく価値があります。それぞれの行には、見つかったファイルと行が書かれます。このステップは、使っている機能から MOD のページ用の **"Requires CDAL x.y"**（例: `func_start` / `find_in_func` は `0.8`、`find_ptr` は `0.9`、`read store32` は `0.9.2`） の行も割り出し、ゲームの `cdal.dll` と比べます。自分のものが古ければ、テストの前にそう伝えます。**チェックリストとしてコピー**でリストを Markdown 形式でコピーできます。

Lua スクリプトでは `script.json`、同期された `uses`/`needs_ids` バンドル（`"photo"` を含む）、`locales/*.json` カタログ、`game.photo.*` 呼び出し、および欠落または廃止された ID をチェックします。`game.focused_player()` または `character_changed` を使うスクリプトでは、Studio に必要な設定として `[Lua] SnapshotProvider=1` が表示されます。

#### ビルドしてゲームに入れる

チェックの下の**ビルドしてゲームに入れる**が、移植の後の 2 つの手順を行います：

1. **ビルド**は MOD をビルドします（Release、x64）。MOD のルートに `CMakeLists.txt` があれば、Visual Studio がインストールする CMake（または `PATH` にあるもの）で、MOD のフォルダーの `build\cdal-studio` にビルドします。なければ、最初の `.sln`（または `.vcxproj`）を MSBuild でビルドします。Visual Studio 2022 かその Build Tools と「C++ によるデスクトップ開発」（CMake には「Windows 用 C++ CMake ツール」も）が必要です。Studio はビルドしたファイルか、それぞれのエラーをファイルと行とともに表示します。残りは**ビルドの出力を表示**にあります。
2. **ゲームに入れる**は、`.asi` MOD を `bin64\<name>.asi` に、BSX プラグイン（`bsx_plugin_query` をエクスポートする DLL）を `bin64\BSX\plugins\<name>.dll` にコピーし、既存ファイルは先にバックアップします。押す前にゲームを閉じ、別ファイル名の古いビルドは自分で取り除いてください。
3. **ライブログを開く**で、テスト中に `CDAL\hooks.log` を追えます。

別の方法（スクリプト、別のコンパイラー）でビルドする MOD には、そう伝えるエラーが出ます。いつもどおりの方法でビルドしてください。

### 5. 公開

1. **登録ファイル**。`cdal enroll --source` と同じようにソースから記入されます（ソースにまだ `require()` がない間は、マップの計画から）。名前を確かめ、**中心機能**に印を付け、Nexus のページを追加します。登録すると何が得られるかは [ENROLL.md](ENROLL.md)（日本語）にあります。
2. **各ゲームビルドでの状態**。「動き続ける」「一部の機能がオフ」「壊れている」のどれかで、[MOD の状態ボード](ENROLL.md#状態の意味)（日本語）と同じ方法で割り出します。
3. **送信する**：Discord 用の**登録コードをコピー**、**Enroll a mod** を使用、または `<key>.json` を保存します。ファイル内のエラー（使用できない文字など）は修正するまで保存できません。一部移植済みの MOD は先に確認のチェックが必要で、オフの機能があるときは MOD ページ用の文章も用意されます。
4. **ゲーム内でテストする**（詳細モードのみ）。手順と、ライブログへのボタンです。
5. **ゲームのアップデート後**（詳細モードのみ）。そのとき作者とプレイヤーがすること：作者は何もなし、プレイヤーは `Update CDAL.cmd`（[GAME_UPDATES.md](GAME_UPDATES.md)、日本語）。

## ツール

- **ID ブラウザー**。すべての CDAL の ID を、名前、説明の中の言葉、番号で検索できます。「apply stat delta」で `StatusComponent::ApplyStatDelta` が最初に見つかります。種類、領域、または「自分のゲームビルドで値がある」で絞り込めます。それぞれの ID について、それが何か、レジスターや引数、確認済みのプロトタイプ、各ビルドでのアドレスと状態、シグネチャーが表示されます。コピーボタンで、C++ の名前、C の名前、`script.json` の項目、短い `ids::` の名前をコピーできます。
- **ライブログ**。プレイ中に `CDAL\hooks.log` を追います。すべての hook とパッチ、その所有者とチェーン、理由付きの拒否、そして CDAL を通さずに同じ場所を hook した MOD です。**うまくいかなかったこと**は、それぞれの拒否をわかりやすい言葉で説明し（たとえば、別の MOD のパッチとの衝突や、このビルドでアドレスのない ID）、ID ブラウザーのその ID にリンクします。行にマウスを重ねても同じ説明が出ます。**自分の MOD だけ**と**問題だけ**で一覧を絞り込めます。MOD がゲームの隣に独自のログを書く場合、Studio はそれも表示します。
  - 前回見た後に追加された行だけを読むので、長いセッションでも負担はありません。2 MB を超えるログは、最後の 2 MB から開きます。
  - ゲームがもう一度起動すると、ログは最初からになります。Studio はそれに気付き、一覧を消して、再起動を数えます。
  - 一番下にいる間、一覧は新しい行を追います。上にスクロールすれば読めて、**最新の行へ移動**で戻れます。
- **Lua スクリプター。** 手書きのスクリプトでは、Studio が [API 10 のアビリティ](../BSX_ABILITIES.md) と必要な承認を確認します。 **スターターテンプレート**（**Tweak パック（コードなし）**・**Visual Flow**・Lua）、**動作するサンプル**（[Crimson Frame](../../../bsx/lua/cookbook/crimson_frame/README.md) を含む）、**カスタム機能**（モジュールパック + **Helper Kit**）、または **AI Assist** で MOD を作成し、CodeMirror 6 で `BSX/scripts/` を編集（全モードで `Ctrl+S` 保存、強調・補完・ホバー・診断）、検証バッジ（**実機確認済**・**プレビュー**・**既知の問題**、`bsx.i18n`/インタラクションイベントを含む）付き **全 API**・**レシピ**・**ガイド**を参照、`tweaks.json` v6（**Tweaks** + **ライブプレビュー**）や `flow.json`（**Visual Flow**・2D HUD キャンバス・カメラ/HUD/出血/物理アクション・ライブピッカー -> `main.lua`、API 9、手書きの `main.lua` の上書きを拒否）を利用、スクリプト管理（**.zip をインポート**、**有効化**/**無効化**、**承認**/**取り消し**、**ゲーム起動**）、**ホットリロード**、**ゲームコンソール**（`[Lua] DevMode=1`）、**VS Code**、オフラインテスト（`bsx-lua-run --mock-world`）、**.zip エクスポート**（`bin64/BSX/scripts/…`、`INSTALL.txt`、Nexus 用テキスト）を実行できます。
- **インスペクター。** `[Lua] DevMode=1` が有効な間（ここでワンクリック有効化も可能、`[Lua] SnapshotProvider=1` は既定で有効、MCP `inspect_game` / `search_items` からも読み取り専用で利用可能）、プレイヤー・ワールド状態、**UI 状態**（`world_map_open`、`main_menu_open`、`menu_open`）、XYZ 座標、周辺アクター（`SnapshotProvider=1`）、ライブ **イベント監視**、全ライブ **テーブル** ページ検索（`items`、`recipes`、**Wwise オーディオ**、**観測オーディオ** など、`-> 調整` / `-> フロー`）、Lua 共有 `game.hooks` 優先度の上書き（`BSX/lua_overrides.ini`）、および C++ `.asi` 競合（`CDAL/hooks.log`）を確認できます。
- **前回のゲーム実行**。`CDAL\session.json`、`CDAL\runs\*` に保存された実行、クラッシュ/ハング/終了ノート（コピー可能な `Signature:` 行と容疑モジュール付き）、無効な機能（`error_code` 付き）、フックモジュール、重複 ASI、外部フック、保存バイナリ、`hooks.log` / `bsx.log` の末尾を `bin64` から読み込み、概要をコピーできます。
- **設定**。詳細モード、言語（[TRANSLATING.md](../../maintainers/TRANSLATING.md)）、ゲーム・SDK フォルダー、作者名、ID カタログ、テーマ、**表示倍率**（`75%–125%`）、**文字サイズ**、**MCP 設定をコピー**、Studio ログです。

### キーボード

| キー | 移動先 |
|---|---|
| Ctrl+1 から Ctrl+5 | 5 つのステップ（基本モードでは Ctrl+1 から Ctrl+3：移植、チェック、登録） |
| Ctrl+K | ID ブラウザー。検索ボックスに入力できる状態で開きます（詳細モード） |
| Ctrl+L | ライブログ（詳細モード） |
| `Ctrl+-` / `Ctrl+=` / `Ctrl+0` | UI を縮小、拡大、またはリセット |

Studio はウィンドウの大きさと位置を覚えています。

## うまくいかないとき

Studio は、何が失敗したか、次に何をすればよいかを、それが起きた画面で伝えます。その裏側について：

- **黒いウィンドウが開いてすぐ閉じる**。SDK の `tools\cdal-studio.exe` を起動しました。それは Studio の[コマンドライン](#コマンドライン)で、アプリではありません。`CDAL-Studio-<version>-setup.exe` からアプリをインストールし（[インストール](#インストール)）、スタートメニューから **CDAL Studio** を起動してください。0.7.5 以降では、`cdal-studio.exe` をダブルクリックするとインストール済みのアプリが開くか、このことを説明して Enter を待ちます。
- **Studio ログ**。Studio は、行ったことすべてと、すべてのエラーをその理由とともに `studio.log` に書きます。Windows では `%LOCALAPPDATA%\dev.cdal.studio\logs\` にあります。**設定 > Studio ログ**でその最後の部分が見られ、**フォルダーを開く**もあります。Studio 自体がクラッシュした場合、ログにどこで起きたかを示す `PANIC` の行があります。
- **バグを報告する**。**設定 > バグのレポートを作る**、次に**レポートをコピー**です。レポートには Studio のバージョン、ゲームビルド、カタログ、セットアップのチェック、Studio ログの最後の部分が入り、ユーザーフォルダーは `%USERPROFILE%` に置き換えられます。GitHub の issue か Discord サーバーに貼り付けてください。
- **"Holds more than 60000 files and folders"**（60000 を超えるファイルとフォルダーがある）。ドライブかユーザーフォルダー全体を選んでいます。MOD 自身のソースのフォルダーを選んでください。
- **パターンが見つからない**。スキャンでバイトパターン、アドレス、hook が 1 つも見つかりませんでした。ビルド済みの `.asi` のあるフォルダーではなく、ソースのフォルダーを選んだか確かめてください。`.asi` しかない場合は、[ID リクエストツール](../REQUEST_IDS.md)が MOD をゲームで動かして、使っているアドレスを見つけます。
- **「ここで Studio にバグが起きました」**。Studio の内部で何かが失敗しました。ウィンドウはそのまま使えます。詳細は Studio ログにあります。バグのレポートを作って（上を参照）送ってください。
- **"Studio's settings were damaged"**（Studio の設定が壊れていた）。Studio は `settings.json` を読めなかったので、それを `settings.json.bad` として残し、初期設定で起動しました。ゲームと SDK のフォルダーが見つからなければ、セットアップでもう一度選んでください。
- **「自分の AI エージェントで移植する」の後も Studio が作業中に見える**。作業中ではありません。エージェントは自分の **CDAL port** ウィンドウで作業しています（[次：移植する](#次移植する)）。
- **Studio が思ったより古いゲームビルドを表示する**。Steam がまだゲームのアップデートをインストールしていません。終わるのを待ってから Studio に戻ってください。セットアップがプレイに使っていないフォルダーを示している場合は、**ゲームのフォルダー…** で自分の `bin64` を選んでください。
- **CDAL の更新の後、状態が古く見える**。**設定 > ID カタログ > GitHub から更新** を押してください（[Studio の ID リスト](#1-セットアップ)）。新しい SDK やリポジトリのチェックアウトからは、同じ場所の **フォルダーから読み込む…** で読み込めます。こうして読み込んだカタログが後で移動されたり壊れたりした場合、Studio は起動時にそう伝え、内蔵のカタログを使います。

設定は `%APPDATA%\dev.cdal.studio\settings.json` にあります。最初からやり直すには、このファイルを削除してください。

### SDK をゲームに解凍してしまったとき

`bin64` に SDK の `include\cdal\cdal.hpp` か `lib\cdal.dll` があると、セットアップが**ゲーム内の CDAL SDK のファイル**と警告します。直し方：

1. ゲームを閉じます。
2. `CDAL-SDK-<version>.zip` を、`C:\CDAL-SDK` のような専用のフォルダーにもう一度解凍し、Studio でそれを選びます（セットアップの **SDK のフォルダー…**、または設定）。
3. SDK にしかないものを `bin64` から削除します。フォルダーの `include`、`lib`、`docs`、`python`、`db`、`tools`、`examples` と、ファイルの `README.md`、`CHANGELOG.md`、`AGENTS.md`、`CLAUDE.md`、`CONTRIBUTING.md`、`llms.txt`、`LICENSE`、`THIRD_PARTY_NOTICES.md` です。`cdal.dll` と `CDAL` フォルダー、そして `CDAL` の中のライセンスファイルは残します。
4. BSX を使っている場合：SDK の `bsx` フォルダーがゲームの `BSX` フォルダーに入ってしまっています。`bin64\BSX` と `bin64\BSX.asi` を削除し、`CDAL-BSX-<version>.zip` をもう一度 `bin64` に解凍します。自分の BSX プラグインとスクリプトは `BSX\plugins` と `BSX\scripts` にあるので、先にコピーして取り出してください。
5. Studio がゲームの中にインストールされている場合（**ゲームフォルダー内の CDAL Studio**）：そのフォルダーの `uninstall.exe` を実行し、セットアップをもう一度実行して、提案されたフォルダーのままにします。

## コマンドライン

`cdal-studio` は、ウィンドウなしで同じチェックを実行します。SDK zip に `tools\cdal-studio.exe` として入っています（0.7.1 から）。または、リポジトリのルートで `cargo build --release -p cdal-studio-cli` でビルドします。できるのは `target/release/cdal-studio.exe` です。

ターミナルから実行します。エクスプローラーで SDK の `tools` フォルダーを開き、アドレスバーをクリックして `cmd` と入力して Enter を押し、下のコマンドを入力します。`cdal-studio.exe` をダブルクリックしてもコマンドは実行されません。インストール済みの Studio アプリが開くか、入手先を説明して Enter を待ちます。エクスプローラーからコマンド付きで起動した場合（ショートカット、またはフォルダーをドロップしたとき）は、結果を読めるように最後に Enter を待ちます。入力や出力がリダイレクトされているときは決して待たないので、スクリプトや AI エージェントが止まることはありません。

```
cdal-studio doctor                         find the game and check CDAL, its data, the ASI loader and BSX
cdal-studio status                         インストール済みのもの、公開中のもの、次にすること
cdal-studio install --bsx --loader         CDAL、BSX、ASI ローダーをインストールまたは更新（--bsx と --loader は任意）
cdal-studio uninstall --yes                CDAL と BSX を削除（スクリプト、設定、ほかの MOD、ローダーは残ります）
cdal-studio uninstall --bsx-only --yes     BSX と Lua だけを削除（CDAL は残ります）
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

コマンドの意味：`doctor` はゲームを見つけ、CDAL、そのデータ、ASI ローダー、BSX をチェックします。`ids` は ID を検索し、ID の番号を渡すとその ID をすべて表示します。`scan` はポートスキャン（`port-scan` と同じレポート）です。`setup` は「代わりにセットアップする」と同じで、コピーを作ってセットアップし、残りを表示します。`todo` はそのコピーで移植が残っているものを表示し、項目が残っている間は終了コード 1 を返します。`check` は「Done means」のチェックで、失敗すると終了コード 1 を返します。`build` はビルド（Release、x64）し、`--install` で `.asi` をゲームの `bin64` にコピーします。`enroll` の `--code` は Discord 用の 1 行のコードを出します。`inspect` はビルド済みの MOD のパターンとその ID、hook ライブラリ、ソースへのリンクを表示します。`fetch` は MOD のソースをダウンロードし、移植するフォルダーを表示します。`hooks` は `CDAL\hooks.log` を読み、それぞれの拒否の下にすべきことを書きます。`last-run` は最新または保存されたセッション、ノート、無効な機能、ログを読み込みます。`bsx-config` は BSX、BSX Lua、Overlay の INI スイッチを読み取りまたは更新します。`mcp` は Model Context Protocol の stdio サーバーを起動します。

どのコマンドにも、JSON で出力する `--json` と、新しい `docs/reference/ids.json` を使う `--catalog <folder>` を付けられます。ID の JSON にはビルドごとの `why_none` も入ります。`cdal-studio help` ですべてのオプションが表示されます。

## メンテナー向け

- Rust のワークスペースはリポジトリのルートにあります（構成は [studio/README.md](../../../studio/README.md) にあります）。`studio/core`（アプリとコマンドラインが共有するチェック）、`studio/cli`、`studio/app/src-tauri` です。UI は `studio/app/src` の Svelte 5 です。
- `studio/core` はビルド時に `docs/reference/ids.json` を埋め込みます。`python -m cdal_tools gen` がカタログを変えたら、Studio をビルドし直してください。
- ポートスキャンは `python/cdal_tools/port_scan.py` を、登録のルールは `python/cdal_tools/mods.py` を写したものです。どちらかの Python ファイルが変わったら、Rust の写しも変え、`cargo test --workspace` と `python -m pytest python/tests/test_studio_parity.py` を実行してください（例で両方のスキャンを比べます。`cdal-studio` がビルドされていなければ飛ばします）。
- プルリクエストの前に：`cargo test --workspace`、そして `studio/app` で `npm run check` と `npm run build`。
