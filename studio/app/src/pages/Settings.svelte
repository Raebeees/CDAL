<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import CopyButton from "../lib/CopyButton.svelte";
  import { api, pickFolder } from "../lib/api";
  import { store } from "../lib/store.svelte";
  import { LANGUAGES, LANGUAGE_NAMES, language, setLanguage, t, tn } from "../lib/i18n.svelte";

  let log = $state<{ path: string; lines: string[]; errors: number } | null>(null);
  let diag = $state("");
  let busy = $state(false);
  const mcpConfig = $derived.by(() => {
    const args = ["mcp"];
    if (store.settings.sdk) args.push("--sdk", store.settings.sdk);
    if (store.game) args.push("--game", store.game);
    return JSON.stringify(
      { mcpServers: { "cdal-studio": { command: "cdal-studio", args } } },
      null,
      2,
    );
  });

  async function refreshLog() {
    try { log = await api.logTail(150); } catch (e) { store.toast(String(e), "error"); }
  }
  void refreshLog();

  async function setPath(key: "game" | "sdk", title: string) {
    const f = await pickFolder(title, store.settings[key]);
    if (!f) return;
    store.settings[key] = f;
    await store.saveSettings();
    await store.runDoctor();
  }
  async function loadCatalog() {
    const f = await pickFolder(t("Choose a CDAL repository or SDK folder (it has docs/reference/ids.json)"));
    if (!f) return;
    try {
      store.catalog = await api.catalogLoad(f);
      store.settings.catalog = f;
      await store.saveSettings();
      store.toast(t("Catalog loaded: {n} IDs, newest build {build}", { n: store.catalog.count, build: store.catalog.latest ?? "" }));
    } catch (e) { store.toast(String(e), "error"); }
  }
  let updatingIds = $state(false);
  async function updateIds() {
    updatingIds = true;
    try { await store.updateIds(); } finally { updatingIds = false; }
  }
  async function builtIn() {
    store.catalog = await api.catalogLoad(null);
    store.settings.catalog = null;
    await store.saveSettings();
    store.toast(t("Using the catalog built into Studio"));
  }
  async function makeDiag() {
    busy = true;
    try { diag = await api.diagnostics(); } catch (e) { store.toast(String(e), "error"); } finally { busy = false; }
  }
  // "" follows the system language.
  async function chooseLanguage(code: string) {
    store.settings.language = code || null;
    setLanguage(store.settings.language);
    await store.saveSettings();
    // Set-up checks and Check come from the core, in the language it had when they ran: run both again
    // (Check runs when its page is next shown).
    store.checkFor = null;
    await store.runDoctor();
  }
</script>

<div class="page">
  <div class="page-head"><h1>{t("Settings")}</h1></div>

  <div class="card section">
    <h2>{t("Language")}</h2>
    <select value={store.settings.language ?? ""} onchange={(e) => chooseLanguage((e.currentTarget as HTMLSelectElement).value)} style="max-width:320px">
      <option value="">{t("Like Windows ({language})", { language: LANGUAGE_NAMES[language()] ?? language() })}</option>
      {#each LANGUAGES as code}<option value={code}>{LANGUAGE_NAMES[code] ?? code}</option>{/each}
    </select>
    <p class="muted">{t("Studio's screens are translated automatically; English is the reference. Report a mistake in #porting-help on the CDAL Discord. Files Studio writes into your mod stay in English.")}</p>
  </div>

  {#if !store.playerView}
  <div class="card section">
    <h2>{t("Mode")}</h2>
    <label class="row" style="color:var(--text)"><input type="checkbox" style="width:auto" checked={store.advanced} onchange={(e) => store.setAdvanced((e.currentTarget as HTMLInputElement).checked)} />{t("Advanced mode")}</label>
    <p class="muted">{t("Off (basic mode): Home with three plain choices, Lua Scripter, then Port, Check and Enroll. On: every step (Set up, Start, Map, Check, Ship), Inspector, ID browser, Live log, the full scan with feature cards, plan details, and every game build's status. The same switch is at the bottom of the sidebar.")}</p>
  </div>
  {/if}

  <div class="card section">
    <h2>{t("Folders")}</h2>
    <div class="kv"><span class="muted">{t("Game (bin64)")}</span><span class="mono grow">{store.settings.game ?? (store.doctor?.game ? t("found through Steam: {folder}", { folder: store.doctor.game.bin64 }) : t("found through Steam"))}</span>
      <button class="small" onclick={() => setPath("game", t("Choose the game's bin64 folder"))}>{t("Change…")}</button>
      {#if store.settings.game}<button class="small ghost" onclick={async () => { store.settings.game = null; await store.saveSettings(); await store.runDoctor(); }}>{t("Use Steam")}</button>{/if}</div>
    {#if !store.playerView}
    <div class="kv"><span class="muted">{t("CDAL SDK")}</span><span class="mono grow">{store.settings.sdk ?? t("not chosen")}</span>
      <button class="small" onclick={() => setPath("sdk", t("Choose the unzipped CDAL SDK folder"))}>{t("Change…")}</button></div>
    <label>{t("Your name or handle (new projects and enrollments)")}<input bind:value={store.settings.author} onchange={() => store.saveSettings()} /></label>
    {/if}
  </div>

  {#if !store.playerView}
  <div class="card section">
    <h2>{t("ID catalog")}</h2>
    <p class="muted">{t("{n} IDs ({retired} retired), builds {builds}. Source: {source}.", { n: store.catalog?.count ?? 0, retired: store.catalog?.retired ?? 0, builds: store.catalog?.builds.map((b) => b.build).join(", ") ?? "", source: store.catalog?.source.kind === "embedded" ? t("built into this Studio") : store.catalog?.source.path ?? "" })}</p>
    <p class="muted">{t("Studio gets the newest list from CDAL's data releases on GitHub by itself, once a day. You can also load one from a new SDK or a repository checkout.")}</p>
    <div class="row wrap"><button class="primary" disabled={updatingIds} onclick={updateIds}>{#if updatingIds}<span class="spin"></span>{:else}<Icon name="refresh" size={16} />{/if}{t("Update from GitHub")}</button>
      <button onclick={loadCatalog}><Icon name="folder" size={16} />{t("Load from a folder…")}</button>
      {#if store.catalog?.source.kind !== "embedded"}<button class="ghost" onclick={builtIn}>{t("Use the built-in catalog")}</button>{/if}</div>
  </div>
  {/if}

  <div class="card section">
    <h2>{t("Appearance")}</h2>
    <div class="seg">
      {#each [["", t("Like Windows")], ["light", t("Light")], ["dark", t("Dark")]] as [v, l]}
        <button class:on={(store.settings.theme ?? "") === v} onclick={async () => { store.settings.theme = v || null; store.applyTheme(); await store.saveSettings(); }}>{l}</button>
      {/each}
    </div>
    <div class="kv">
      <span class="muted">{t("App size")}</span>
      <div class="seg">
        {#each [75, 85, 90, 100, 110, 125] as pct}
          <button class:on={store.uiScale === pct} onclick={() => store.setUiScale(pct)}>{pct}%</button>
        {/each}
      </div>
    </div>
    {#if !store.playerView}
    <div class="kv">
      <span class="muted">{t("Script font size")}</span>
      <div class="row">
        <button class="small" disabled={store.editorFontSize <= 9} onclick={() => store.setEditorFontSize(store.editorFontSize - 1)}>-</button>
        <span class="mono" style="min-width:42px;text-align:center">{store.editorFontSize}px</span>
        <button class="small" disabled={store.editorFontSize >= 22} onclick={() => store.setEditorFontSize(store.editorFontSize + 1)}>+</button>
      </div>
    </div>
    {/if}
  </div>

  {#if !store.playerView}
  <div class="card section">
    <div class="section-title">
      <h2 class="grow">{t("MCP server")}</h2>
      <CopyButton text={mcpConfig} label={t("Copy MCP config")} small={false} />
    </div>
    <p class="muted">{t("Paste into Cursor or Claude Desktop to use CDAL IDs, checks and offline runs as MCP tools.")}</p>
    <pre class="log">{mcpConfig}</pre>
  </div>
  {/if}

  <div class="card section">
    <div class="section-title">
      <h2 class="grow">{t("Studio log")} {#if log?.errors}<span class="pill fail">{tn("{n} errors recently", log.errors)}</span>{/if}</h2>
      <button class="small" onclick={refreshLog}><Icon name="refresh" size={14} />{t("Refresh")}</button>
      <button class="small" onclick={() => log && api.openFolder(log.path)}><Icon name="folder" size={14} />{t("Open folder")}</button>
    </div>
    <p class="muted">{t("Everything Studio did and every error, with the reason.")} <span class="mono">{log?.path}</span></p>
    <pre class="log">{log?.lines.join("\n") || t("Empty.")}</pre>
    <div class="row wrap">
      <button class="primary" onclick={makeDiag} disabled={busy}>{#if busy}<span class="spin"></span>{/if}{t("Make a report for a bug")}</button>
      {#if diag}<CopyButton text={diag} label={t("Copy report")} small={false} />{/if}
      <span class="muted">{t("Versions, set-up checks and the log, with your user folder hidden. Paste it into the CDAL issue or Discord.")}</span>
    </div>
    {#if diag}<pre class="log">{diag}</pre>{/if}
  </div>
</div>

<style>
  .kv { display: flex; flex-wrap: wrap; gap: 12px; align-items: center; min-width: 0; }
  .kv > span:first-child { width: 120px; flex: none; }
  .kv > .mono.grow { min-width: 0; overflow-wrap: anywhere; }
  .log { max-height: 280px; font-size: 11.5px; }
</style>
