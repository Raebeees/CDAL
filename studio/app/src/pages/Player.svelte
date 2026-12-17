<script lang="ts">
  // The player's page: what is installed, what is out, and one button for the next thing to do. The core decides
  // what that is (studio/core/src/status.rs) and does the work (installer.rs, loader.rs).
  import { onMount } from "svelte";
  import Icon from "../lib/Icon.svelte";
  import StateIcon from "../lib/StateIcon.svelte";
  import { api, pickFolder, type PlayerAction, type State } from "../lib/api";
  import { store, DISCORD_INVITE, HUB } from "../lib/store.svelte";
  import { t, tn } from "../lib/i18n.svelte";

  const s = $derived(store.player);
  const local = $derived(s?.local ?? null);
  const online = $derived(s?.online ?? null);
  const loader = $derived(s?.loader ?? null);
  const busy = $derived(store.playerBusy);
  const blocked = $derived(!!busy || !!local?.game_running);

  let addBsx = $state(false);
  let keepCurrent = $state(true);
  let removing = $state(false);
  let deleteMine = $state(false);
  let onlyBsx = $state(false);
  let kept = $state<string[]>([]);

  onMount(() => void store.refreshPlayer());

  async function chooseGame() {
    const f = await pickFolder(t("Choose the game's bin64 folder (it has CrimsonDesert.exe)"), local?.bin64 ?? store.settings.game);
    if (f) await store.useGame(f);
  }

  async function run(action: PlayerAction, done: string) {
    kept = [];
    const o = await store.runPlayer(action);
    if (!o) return false;
    if (o.code === 0) {
      kept = o.kept;
      const none = t("Everything was already up to date.");
      store.toast(o.status === "up-to-date" ? none : o.data_pending ? t("Done. CDAL's data for your game version isn't out yet.") : done);
      return true;
    }
    const data = o.reason.startsWith("data-");
    store.toast(
      o.reason === "game-running" ? t("Close the game first, then try again.")
        : o.reason === "bad-download" ? t("A downloaded file was damaged, so Studio didn't use it. Try again.")
          : data ? t("CDAL's data for your game version isn't out yet. Nothing was changed.")
            : o.message || o.reason || o.status,
      "error",
    );
    return false;
  }

  // Opens More once when the loader needs a look; the details are there.
  const loaderTrouble = $derived(s?.next === "fix-loader");
  $effect(() => { if (loaderTrouble) store.playerMore = true; });

  async function install() {
    const needsLoader = !!loader?.can_install;
    if (await run({ kind: "install", bsx: addBsx }, t("CDAL is installed."))) {
      if (needsLoader) await store.addLoader();
      if (keepCurrent && !local?.auto_update) await run({ kind: "auto-update", on: true }, t("Automatic address updates are on."));
    }
    addBsx = false;
  }
  async function uninstall() {
    const bsx_only = onlyBsx && !!local?.bsx;
    const done = bsx_only ? t("BSX and Lua are removed. CDAL is still there.")
      : deleteMine ? t("CDAL and BSX are removed.") : t("CDAL and BSX are removed. Your scripts and settings are still there.");
    if (await run({ kind: "uninstall", bsx_only, delete_user_files: deleteMine }, done)) {
      removing = false;
      deleteMine = false;
      onlyBsx = false;
    }
  }
  async function setOverlay(on: boolean) {
    if (!local) return;
    try {
      await api.bsxConfigSet(local.bin64, [["Overlay.Enabled", on ? "1" : "0"]]);
    } catch (e) {
      store.toast(String(e), "error");
    }
    await store.refreshPlayer();
  }

  // The card at the top: one sentence, one line of detail, one button.
  type Main = { state: State; title: string; text: string; button?: string; icon?: string; run?: () => unknown; free?: boolean };
  const main = $derived.by((): Main => {
    switch (s?.next) {
      case "install":
        return { state: "info", title: t("Your game needs CDAL first"), text: t("Some mods need CDAL to run. It helps them keep working when the game updates. Studio downloads it and puts it in your game folder."), button: t("Install CDAL"), icon: "ship", run: install };
      case "install-loader":
        return { state: "warn", title: t("Your game has no ASI loader"), text: t("Without one, the game doesn't load CDAL or other .asi mods. Studio can add the official Ultimate ASI Loader (winmm.dll)."), button: t("Add the ASI loader"), icon: "plus", run: () => store.addLoader() };
      case "fix-loader":
        return { state: "warn", title: t("Your ASI loader needs a look"), text: `${loader?.detail ?? ""} ${loader?.fix ?? ""}`.trim(), button: t("Open the game folder"), icon: "folder", run: () => local && api.openFolder(local.bin64).catch((e) => store.toast(String(e), "error")), free: true };
      case "update":
        return { state: "warn", title: t("An update is ready"), text: t("Studio updates CDAL, its data for your game version, and BSX if you have it."), button: t("Update"), icon: "refresh", run: () => run({ kind: "install", bsx: false }, t("CDAL is up to date.")) };
      case "wait-for-data":
        return { state: "fail", title: t("Not ready: CDAL is still being updated"), text: t("The game just updated, so your mods may not work yet. Nothing is wrong with your PC. Check again later."), button: t("Check again"), icon: "refresh", run: () => store.refreshPlayer(true), free: true };
      case "ready":
        return look
          ? { state: "warn", title: tn("CDAL is ready, but {n} of your mods need a look", look), text: t("The list below shows which ones and why.") }
          : { state: "ok", title: crashed ? t("CDAL is ready") : t("You're all set"), text: t("CDAL matches your game version. Start the game as you always do.") };
      default:
        return { state: "warn", title: t("Where is Crimson Desert?"), text: s?.games.length ? t("Steam has the game in more than one folder. Choose the one you play from.") : t("Studio didn't find the game through Steam. Choose its bin64 folder, the one with CrimsonDesert.exe."), button: t("Choose game folder…"), icon: "folder", run: chooseGame, free: true };
    }
  });

  const dataOnline = $derived.by((): string => {
    switch (online?.data) {
      case "available": return t("Ready to install");
      case "checking": return t("Being checked after the game update");
      case "publishing": return t("Coming out now");
      case "failed": return t("The CDAL team is fixing it");
      case "unlisted": return t("Not out yet");
      default: return t("Couldn't check");
    }
  });

  // The mods on CDAL's website, with its own words. Problems come first.
  let allMods = $state(false);
  type Mod = { name: string; url: string; state: "ok" | "partly" | "broken" | "unknown" };
  const hub = $derived(online?.hub ?? null);
  const ORDER = { broken: 0, partly: 1, unknown: 2, ok: 3 };
  const listed = $derived([...((hub?.mods ?? []) as Mod[])].sort((a, b) => ORDER[a.state] - ORDER[b.state] || a.name.localeCompare(b.name)));
  const count = (state: string) => listed.filter((m) => m.state === state).length;
  const counts = $derived([
    tn("{n} working", count("ok")),
    count("partly") ? tn("{n} partial", count("partly")) : "",
    count("broken") ? tn("{n} broken", count("broken")) : "",
  ].filter(Boolean).join(" · "));
  const word = (state: Mod["state"]) => state === "ok" ? t("Working") : state === "partly" ? t("Partial") : state === "broken" ? t("Broken") : t("Not checked yet");
  const icon = (state: Mod["state"]): State => state === "ok" ? "ok" : state === "broken" ? "fail" : state === "partly" ? "warn" : "info";

  // The player's own mods: the website's result when it has one, and what the last game run showed.
  type Mine = { name: string; url: string; icon: State; text: string; hint?: string; look: boolean; more?: boolean };
  const plain = (n: string) => n.toLowerCase().replace(/[^\p{L}\p{N}]/gu, "");
  const mine = $derived((local?.mods ?? []).map((m): Mine => {
    const h = listed.find((x) => plain(x.name) === plain(m.name));
    const base = { name: m.name, url: h?.url ?? "" };
    if (m.needs_bsx) return { ...base, icon: "warn", text: t("Needs BSX and Lua"), hint: t("They aren't installed. You can add them under More."), look: true };
    if (m.needs_approval) return { ...base, icon: "warn", text: t("Needs your approval"), hint: t("This script wants to change the game. Run Approve BSX scripts.cmd in bin64\\BSX, or use the BSX Overlay in the game."), look: true };
    if (h && (h.state === "broken" || h.state === "partly")) return { ...base, icon: icon(h.state), text: word(h.state), look: true };
    if (m.features_off) return { ...base, icon: "warn", text: tn("{n} features were off last time", m.features_off), look: true, more: true };
    if (h?.state === "ok") return { ...base, icon: "ok", text: word("ok"), look: false };
    return m.ran ? { ...base, icon: "ok", text: t("Ran last time you played"), look: false } : { ...base, icon: "info", text: t("Not played on this game version yet"), look: false };
  }).sort((a, b) => Number(b.look) - Number(a.look)));
  const look = $derived(s?.next === "ready" ? mine.filter((m) => m.look).length : 0);
  const crashed = $derived(s?.next === "ready" && !!local?.last_run?.notes);

  async function checkNow() {
    await store.refreshPlayer(true);
    if (!store.player?.online || store.player.online.error) store.toast(t("Couldn't check for updates. Are you online?"), "error");
    else if (store.player.next === "ready") store.toast(t("You have the newest version."));
  }

  type Row = { state: State; name: string; value: string; add?: boolean };
  const rows = $derived.by((): Row[] => {
    if (!local || !loader) return [];
    const bsx = [local.bsx_version ?? t("Installed"), local.bsx_lua ? t("with Lua") : ""].filter(Boolean).join(" ");
    const old = s?.next === "update" && local.data_matches;
    const newer = online?.newest && local.cdal && online.newest !== local.cdal && s?.next === "update";
    return [
      { state: "ok", name: t("Game version"), value: local.game_build ?? t("Unknown") },
      { state: !local.cdal_installed ? "info" : old ? "warn" : "ok", name: "CDAL", value: !local.cdal_installed ? t("Not installed") : newer ? t("{have} ({new} is out)", { have: local.cdal ?? "", new: online?.newest ?? "" }) : local.cdal ?? t("Installed") },
      { state: local.data_matches ? "ok" : local.cdal_installed ? "warn" : "info", name: t("CDAL's addresses"), value: local.data_matches ? t("Match your game version") : dataOnline },
      { state: loader.state === "working" && !loader.duplicate ? "ok" : "warn", name: t("ASI loader"), value: loader.state === "working" ? loader.files.join(", ") : loader.state === "opti-scaler" ? "OptiScaler" : loader.state === "switched-off" ? t("Switched off") : t("Not installed") },
      { state: local.bsx ? "ok" : "info", name: t("BSX and Lua"), value: local.bsx ? bsx : t("Not installed (optional)"), add: !local.bsx && local.cdal_installed },
    ];
  });

  const step = $derived.by((): string => {
    if (!busy) return "";
    switch (busy.step) {
      case "loader": return t("Adding the ASI loader…");
      case "check": return t("Checking your game version…");
      case "download": return busy.detail ? t("Downloading {file}…", { file: busy.detail }) : t("Downloading…");
      case "install": return t("Installing…");
      case "remove": return t("Removing…");
      default: return t("Starting…");
    }
  });
</script>

<div class="page player">
  <div class="page-head"><h1>{s?.next === "ready" ? t("Your game") : t("Get your game ready for mods")}</h1></div>

  {#if !s}
    <div class="card section row"><span class="spin"></span><span class="muted">{t("Checking your game…")}</span></div>
  {:else}
    <div class="card section main" class:badbox={main.state === "fail"} aria-live="polite">
      <div class="row top">
        <StateIcon state={main.state} />
        <div class="grow">
          <h2 class:bad={main.state === "fail"}>{main.title}</h2>
          {#if main.text}<p class="muted">{main.text}</p>{/if}
        </div>
      </div>

      {#if crashed}
        <div class="list"><div class="item"><StateIcon state="warn" /><span class="grow">{t("The game crashed or froze last time")}</span><button onclick={() => (store.page = "lastrun")}>{t("See what happened")}</button></div></div>
      {/if}

      {#if s.games.length}
        <div class="stack">
          {#each s.games as g}<button class="mono folder" onclick={() => store.useGame(g)}><Icon name="folder" size={14} />{g}</button>{/each}
        </div>
      {/if}

      {#if s.next === "install"}
        <label class="tick"><input type="checkbox" bind:checked={addBsx} disabled={!!busy} /><span>{t("My mod's page says it needs BSX or Lua")} <span class="muted">{t("Studio then installs BSX and Lua too. Not sure? Leave this off; you can add them later.")}</span></span></label>
        {#if !local?.auto_update}<label class="tick"><input type="checkbox" bind:checked={keepCurrent} disabled={!!busy} /><span>{t("Keep CDAL working after game updates")} <span class="muted">{t("Windows gets CDAL's new addresses by itself, never while you play. You can turn this off later.")}</span></span></label>{/if}
        {#if loader?.can_install}<p class="muted small">{t("Your game has no ASI loader, so Studio also adds the official Ultimate ASI Loader (winmm.dll).")}</p>
        {:else if loader?.state === "working"}<p class="muted small">{t("You already have an ASI loader ({file}), so Studio leaves it as it is.", { file: loader.files.join(", ") })}</p>{/if}
      {/if}

      {#if local?.game_running && main.button && !main.free}<p class="note"><Icon name="info" size={14} />{t("The game is running. Close it to install, update or uninstall.")}</p>{/if}

      <div class="row wrap">
        {#if main.button}<button class="primary" disabled={!!busy || (!!local?.game_running && !main.free)} onclick={() => main.run?.()}>
          {#if busy}<span class="spin"></span>{:else if main.icon}<Icon name={main.icon} size={16} />{/if}{main.button}
        </button>{/if}
        {#if busy}<span class="muted">{step}</span>
        {:else if s.next === "ready" || s.next === "fix-loader"}
          <button class="again" disabled={store.playerChecking} onclick={checkNow}>{#if store.playerChecking}<span class="spin"></span>{/if}{s.next === "ready" ? t("Check for updates") : t("Check again")}</button>
        {/if}
      </div>
    </div>

    {#if local}
      {#if local.cdal_installed && (mine.length || listed.length)}
        <div class="card section">
          <div class="section-title">
            <h2 class="grow">{t("Your mods on CDAL")}</h2>
            <button class="small" onclick={() => api.openUrl(HUB)}><Icon name="external" size={14} />{t("Mod status website")}</button>
          </div>
          {#if hub?.updating}
            <p class="note"><Icon name="refresh" size={14} />{t("CDAL is still being updated for game version {build}: {ready} of {total} addresses are ready. Results can still change.", { build: local.game_build ?? "", ready: hub.ready.toLocaleString(), total: hub.total.toLocaleString() })}</p>
          {/if}
          {#if mine.length}
            <div class="list">
              {#each mine as m (m.name)}
                <div class="item"><StateIcon state={m.icon} />
                  <span class="grow">{#if m.url}<button class="link" onclick={() => api.openUrl(m.url)}>{m.name}</button>{:else}{m.name}{/if}{#if m.hint}<span class="muted small hint">{m.hint}</span>{/if}</span>
                  <span class="val">{m.text}</span>{#if m.more}<button class="small" onclick={() => (store.page = "lastrun")}>{t("See what happened")}</button>{/if}</div>
              {/each}
            </div>
          {:else}
            <p class="muted">{t("None yet. Install a mod that uses CDAL, and it shows up here.")}</p>
          {/if}
          {#if listed.length}
            <div class="row wrap">
              <button class="small" onclick={() => (allMods = !allMods)}>{allMods ? t("Hide the full list") : t("Show all mods on CDAL ({n})", { n: listed.length })}</button>
              {#if allMods}<span class="grow">{counts}</span>{/if}
            </div>
          {/if}
          {#if allMods && listed.length}
            <div class="list">
              {#each listed as m (m.name)}
                <div class="item"><StateIcon state={icon(m.state)} /><span class="grow">{#if m.url}<button class="link" onclick={() => api.openUrl(m.url)}>{m.name}</button>{:else}{m.name}{/if}</span><span class="val">{word(m.state)}</span></div>
              {/each}
            </div>
            <p class="muted small">{t("Working means CDAL has the addresses the mod needs on your game version. It isn't a test in the game.")}</p>
          {/if}
        </div>
      {/if}

      <details class="card" bind:open={store.playerMore}>
        <summary>{t("More")}<span class="muted small">{t("Versions, options, repair and uninstall")}</span></summary>
        <div class="section">
        <h3>{t("On your PC")}</h3>
        <div class="list">
          {#each rows as r}<div class="item"><StateIcon state={r.state} /><span class="grow">{r.name}</span><span class="val" class:mono={/\d|\.dll/.test(r.value)}>{r.value}</span>{#if r.add}<button class="small" disabled={blocked} onclick={() => run({ kind: "install", bsx: true }, t("BSX and Lua are installed."))}>{t("Install")}</button>{/if}</div>{/each}
        </div>
        <div class="row wrap small"><span class="muted grow mono path">{local.bin64}</span><button class="link" onclick={chooseGame}>{t("Change…")}</button></div>
        {#if online?.error}<p class="muted small">{online.error}</p>{/if}
        </div>
      {#if local.cdal_installed}
        <div class="section">
          <h3>{t("Options")}</h3>
          <label class="tick"><input type="checkbox" checked={local.auto_update} disabled={!!busy}
            onchange={(e) => { const on = e.currentTarget.checked; void run({ kind: "auto-update", on }, on ? t("Automatic address updates are on.") : t("Automatic address updates are off.")); }} />
            <span>{t("Keep CDAL working after game updates")} <span class="muted">{t("Windows gets CDAL's new addresses by itself, never while you play. When a new version of CDAL itself is out, click Update here.")}</span></span></label>
          {#if local.bsx}
            <label class="tick"><input type="checkbox" checked={local.bsx_overlay} disabled={blocked} onchange={(e) => void setOverlay(e.currentTarget.checked)} />
              <span>{t("BSX Overlay")} <span class="muted">{t("An in-game window for mods that use it. It opens with F10, unless you changed the key.")}</span></span></label>
          {/if}
          <div class="row wrap">
            <button disabled={blocked} title={t("Downloads the data again and puts back missing or changed CDAL and BSX files. Your scripts and settings stay.")} onclick={() => run({ kind: "repair", bsx: false }, t("CDAL is repaired."))}><Icon name="setup" size={16} />{t("Repair")}</button>
            {#if !removing}<button class="danger" disabled={blocked} onclick={() => (removing = true)}><Icon name="trash" size={16} />{t("Uninstall…")}</button>{/if}
          </div>
          {#if removing}
            <div class="confirm">
              <strong>{t("Are you sure?")}</strong>
              {#if local.bsx}
                <label class="tick"><input type="radio" name="remove" value={true} bind:group={onlyBsx} disabled={!!busy} /><span>{t("Only BSX and Lua")} <span class="muted">{t("Mods that need BSX or Lua stop working. CDAL and its other mods keep working.")}</span></span></label>
                <label class="tick"><input type="radio" name="remove" value={false} bind:group={onlyBsx} disabled={!!busy} /><span>{t("CDAL, BSX and Lua")} <span class="muted">{t("Mods that need any of them stop working.")}</span></span></label>
                <p class="muted">{t("Other mods and the ASI loader stay.")}</p>
              {:else}
                <p class="muted">{t("This removes CDAL from your game. Mods that need it stop working. Other mods and the ASI loader stay.")}</p>
              {/if}
              <label class="tick"><input type="checkbox" bind:checked={deleteMine} disabled={!!busy} /><span>{t("Also delete my BSX scripts and settings")} <span class="muted">{t("This can't be undone.")}</span></span></label>
              <div class="row wrap">
                <button class="danger" disabled={blocked} onclick={uninstall}>{#if busy}<span class="spin"></span>{/if}{t("Yes, uninstall")}</button>
                <button disabled={!!busy} onclick={() => { removing = false; deleteMine = false; onlyBsx = false; }}>{t("No, keep everything")}</button>
              </div>
            </div>
          {/if}
        </div>
      {/if}
      </details>

    {/if}
    {#if local}<p class="muted small row wrap">{t("A mod still doesn't work? Look for an update on its own page, or")} <button class="link" onclick={() => api.openUrl(DISCORD_INVITE)}>{t("ask on Discord")}</button></p>{/if}
    {#if kept.length}<p class="muted small">{t("Still in the game folder: {files}", { files: kept.join(", ") })}</p>{/if}
  {/if}
</div>

<style>
  .player { max-width: 760px; }
  .main { padding: 18px 20px; gap: 14px; }
  .main h2 { font-size: 17px; margin-bottom: 4px; }
  .top { align-items: flex-start; gap: 12px; }
  .top > :global(.si) { margin-top: 3px; }
  .main .primary { padding: 7px 18px; font-size: 13.5px; }
  .tick { display: flex; align-items: flex-start; gap: 10px; color: var(--text); font-size: 13.5px; cursor: pointer; }
  .tick input { margin-top: 3px; }
  .tick .muted { display: block; font-size: 12.5px; }
  .note { display: flex; align-items: center; gap: 8px; }
  .folder { justify-content: flex-start; overflow-wrap: anywhere; text-align: left; }
  .list { display: grid; }
  .item { display: flex; align-items: center; gap: 12px; padding: 8px 2px; border-top: 1px solid var(--line); }
  .item:first-child { border-top: none; }
  .val { text-align: right; overflow-wrap: anywhere; min-width: 0; }
  .hint { display: block; }
  .bad { color: var(--fail); }
  .badbox { border-color: var(--fail); }
  .badbox .top > :global(.si) { transform: scale(1.35); }
  .path { overflow-wrap: anywhere; }
  .confirm { border-left: 2px solid var(--fail); padding: 4px 0 4px 14px; display: grid; gap: 10px; }
  .small { font-size: 12px; }
  .main .again { padding: 7px 14px; }
  summary { padding: 12px 16px; cursor: pointer; font-weight: 600; }
  summary .muted { font-weight: 400; margin-left: 10px; }
  details .section { border-top: 1px solid var(--line); }
</style>
