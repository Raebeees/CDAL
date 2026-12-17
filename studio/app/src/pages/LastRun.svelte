<script lang="ts">
  import Icon from "../lib/Icon.svelte";
  import StateIcon from "../lib/StateIcon.svelte";
  import CopyButton from "../lib/CopyButton.svelte";
  import { api, pickFolder, type LastRunReport, type NoteSummary, type RunDetail } from "../lib/api";
  import { store } from "../lib/store.svelte";
  import { t, tn } from "../lib/i18n.svelte";

  type SectionTab = "overview" | "modules" | "logs";

  let report = $state<LastRunReport | null>(null);
  let selectedRunId = $state<string>("");
  let busy = $state(false);
  let error = $state("");
  let section = $state<SectionTab>("overview");
  let onlyOffFeatures = $state(false);
  let expandedNotes = $state<Record<string, boolean>>({});
  let logTab = $state<"hooks" | "bsx">("hooks");
  let loadedFor = $state<string | null>(null);

  const run = $derived(report?.selected ?? null);
  const offFeatures = $derived(run ? run.features.filter((f) => f.state !== "on") : []);
  const shownFeatures = $derived(
    run ? (onlyOffFeatures ? offFeatures : run.features) : [],
  );

  const summaryText = $derived.by(() => {
    if (!report || !run) return "";
    const lines: string[] = [
      `Run: ${run.current ? "current" : run.id} (${run.state}${run.ended ? `, ${run.ended}` : ""})`,
      `Game build: ${run.build || "unknown"} (matched: ${run.build_matched ? "yes" : "no"})`,
      `CDAL: ${run.cdal || "unknown"} (C API ${run.c_api ?? "?"}, Hooks API ${run.hooks_api ?? "?"})`,
      `Hooks: ${run.hooks}, Refused: ${run.refused}, Window stall: ${run.longest_window_stall_s}s, Frame stall: ${run.longest_frame_stall_s}s`,
    ];
    if (report.disabled_switches.length > 0) {
      lines.push(`Disabled switches: ${report.disabled_switches.join(", ")}`);
    }
    if (run.notes.length > 0) {
      lines.push(`Notes (${run.notes.length}):`);
      for (const n of run.notes) {
        lines.push(`  - [${n.kind}] ${n.file}: ${n.headline}`);
        if (n.signature) lines.push(`    Signature: ${n.signature}`);
        if (n.crash_context) lines.push(`    Context: ${n.crash_context}`);
        if (n.suspects.length > 0) lines.push(`    Suspects: ${n.suspects.join(", ")}`);
      }
    }
    if (offFeatures.length > 0) {
      lines.push(`Features off (${offFeatures.length}):`);
      for (const f of offFeatures) {
        const code = f.error_code ? ` [${f.error_code}]` : "";
        lines.push(`  - ${f.module} / ${f.feature || "(require)"}${code}: ${f.reason}`);
      }
    }
    if (run.duplicates.length > 0) {
      lines.push(`Duplicate ASIs: ${run.duplicates.map((d) => d.file).join(", ")}`);
    }
    if (run.foreign_hooks.length > 0) {
      lines.push(`Foreign hooks: ${run.foreign_hooks.join(", ")}`);
    }
    return lines.join("\n");
  });

  async function load(runId?: string) {
    if (!store.game) {
      report = null;
      return;
    }
    busy = true;
    error = "";
    try {
      const target = runId === undefined ? (selectedRunId || null) : (runId || null);
      const data = await api.lastRunRead(store.game, target);
      report = data;
      selectedRunId = data.selected?.id ?? "";
    } catch (e) {
      error = String(e);
    } finally {
      busy = false;
    }
  }

  $effect(() => {
    const g = store.game;
    if (g !== loadedFor) {
      loadedFor = g;
      selectedRunId = "";
      if (g) void load("");
      else report = null;
    }
  });

  async function pickGameFolder() {
    const f = await pickFolder(t("Choose your game's bin64 folder"), store.game ?? undefined);
    if (!f) return;
    store.settings.game = f;
    await store.saveSettings();
    await store.runDoctor();
    selectedRunId = "";
    await load("");
  }

  // The player's mods in this run, from what they told CDAL. CDAL and BSX themselves aren't mods.
  const ran = $derived.by(() => {
    const mods = new Map<string, { name: string; on: number; off: RunDetail["features"] }>();
    const own = (n: string) => !n || /^(cdal|bsx)(\.|$)/i.test(n);
    const get = (n: string) => mods.get(n.toLowerCase()) ?? mods.set(n.toLowerCase(), { name: n, on: 0, off: [] }).get(n.toLowerCase())!;
    for (const m of run?.modules ?? []) for (const o of m.owners) if (!own(o)) get(o);
    for (const f of run?.features ?? []) if (!own(f.owner)) { const m = get(f.owner); if (f.state === "on") m.on++; else m.off.push(f); }
    return [...mods.values()].sort((a, b) => b.off.length - a.off.length || a.name.localeCompare(b.name));
  });
  const when = (s: string) => { const d = new Date(s); return s && !isNaN(d.getTime()) ? d.toLocaleString() : s; };
  const crashed = $derived(!!run && (run.state === "crashed" || run.notes.some((n) => n.kind === "crash")));
  const froze = $derived(!!run && !crashed && (run.state === "hung" || run.notes.some((n) => n.kind === "hang")));

  function runPillClass(r: RunDetail | { failed: boolean; state: string }): string {
    if (r.failed) return "fail";
    if (r.state === "running") return "ok";
    return "plain";
  }

  function notePillClass(n: NoteSummary): string {
    if (n.recovered) return "warn";
    if (n.kind === "crash" || n.kind === "hang") return "fail";
    return "warn";
  }

  function toggleNote(file: string) {
    expandedNotes = { ...expandedNotes, [file]: !expandedNotes[file] };
  }

  function formatSize(bytes?: number | null): string {
    if (bytes === undefined || bytes === null) return "-";
    if (bytes < 1024) return `${bytes} B`;
    if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
    return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
  }
</script>

{#snippet details(run: RunDetail)}
          <div class="card">
            <div class="row wrap">
              <span class="pill {runPillClass(run)}">
                {run.failed ? t("Failed") : run.state === "running" ? t("Running") : t("Ended")}
              </span>
              {#if run.ended}
                <span class="kind">{run.ended}</span>
              {/if}
              <span class="pill {run.build_matched ? 'ok' : 'warn'}">
                {run.build || t("Unknown build")}
              </span>
              <span class="muted">
                {run.build_matched ? t("Supported build") : t("Unmatched build")}
              </span>
              <span class="grow"></span>
              {#if run.folder}
                <button class="small" onclick={() => api.openFolder(run.folder)}>
                  <Icon name="folder" size={14} /> {t("Open run folder")}
                </button>
              {/if}
            </div>

            <div class="row wrap meta-row">
              <span>{t("CDAL")} <strong class="mono">{run.cdal || "-"}</strong></span>
              {#if run.pid !== undefined && run.pid !== null}
                <span>PID <strong class="mono">{run.pid}</strong></span>
              {/if}
              <span>{t("Started")}: <strong class="mono">{run.started || "-"}</strong></span>
              <span>{t("Updated")}: <strong class="mono">{run.updated || "-"}</strong></span>
            </div>

            <div class="stats">
              <div class="stat">
                <div class="v">{run.hooks}</div>
                <div class="k">{t("Hooks")}</div>
              </div>
              <div class="stat">
                <div class="v">{run.refused}</div>
                <div class="k">{t("Refused")}</div>
              </div>
              <div class="stat">
                <div class="v">{offFeatures.length}</div>
                <div class="k">{t("Features off")}</div>
              </div>
              <div class="stat">
                <div class="v">{run.notes.length}</div>
                <div class="k">{t("Notes")}</div>
              </div>
              <div class="stat">
                <div class="v">{run.longest_window_stall_s}s</div>
                <div class="k">{t("Window stall")}</div>
              </div>
              <div class="stat">
                <div class="v">{run.longest_frame_stall_s}s</div>
                <div class="k">{t("Frame stall")}</div>
              </div>
            </div>
          </div>

          <div class="tabs">
            <button
              class="tab"
              class:on={section === "overview"}
              onclick={() => (section = "overview")}
            >
              {t("Overview")}
            </button>
            <button
              class="tab"
              class:on={section === "modules"}
              onclick={() => (section = "modules")}
            >
              {t("Modules and binaries")}
            </button>
            <button
              class="tab"
              class:on={section === "logs"}
              onclick={() => (section = "logs")}
            >
              {t("Logs")}
            </button>
          </div>

          {#if section === "overview"}
            {#if run.duplicates.length > 0 || run.foreign_hooks.length > 0}
              <div class="card stack">
                {#if run.duplicates.length > 0}
                  <div>
                    <div class="section-title">{t("Duplicate ASIs")}</div>
                    {#each run.duplicates as dup}
                      <div class="row wrap">
                        <span class="pill fail mono">{dup.file}</span>
                        <span class="muted mono">{dup.locations.join(", ")}</span>
                      </div>
                    {/each}
                  </div>
                {/if}
                {#if run.foreign_hooks.length > 0}
                  <div>
                    <div class="section-title">{t("Foreign hooks")}</div>
                    <div class="row wrap">
                      {#each run.foreign_hooks as fh}
                        <span class="pill warn mono">{fh}</span>
                      {/each}
                    </div>
                  </div>
                {/if}
              </div>
            {/if}

            <div class="card">
              <div class="row wrap">
                <div class="section-title">{tn("{n} notes", run.notes.length)}</div>
                <span class="grow"></span>
                {#if run.notes_missing.length > 0}
                  <span class="muted">{t("Missing")}: {run.notes_missing.join(", ")}</span>
                {/if}
              </div>

              {#if run.notes.length === 0}
                <p class="muted">{t("No crash, hang, or exit notes in this session.")}</p>
              {:else}
                <div class="stack">
                  {#each run.notes as note}
                    <div class="note-box">
                      <div class="row wrap">
                        <span class="pill {notePillClass(note)}">{note.kind}</span>
                        <strong class="mono">{note.file}</strong>
                        {#if note.recovered}
                          <span class="pill ok">{note.recovered}</span>
                        {/if}
                        <span class="grow"></span>
                        <CopyButton text={note.text} label={t("Copy note")} small={true} />
                        <button class="small" onclick={() => toggleNote(note.file)}>
                          {expandedNotes[note.file] ? t("Hide note") : t("Read note")}
                        </button>
                      </div>
                      {#if note.headline}
                        <p class="note-headline">{note.headline}</p>
                      {/if}
                      {#if note.signature}
                        <div class="row wrap">
                          <span class="muted">{t("Signature")}:</span>
                          <code class="mono">{note.signature}</code>
                          <CopyButton text={note.signature} label={t("Copy")} small={true} />
                        </div>
                      {/if}
                      {#if note.crash_context}
                        <div class="muted">
                          {t("Context")}: <code class="mono">{note.crash_context}</code>
                        </div>
                      {/if}
                      {#if note.suspects.length > 0}
                        <div class="row wrap">
                          <span class="muted">{t("Suspects")}:</span>
                          {#each note.suspects as s}
                            <span class="kind mono">{s}</span>
                          {/each}
                        </div>
                      {/if}
                      {#if expandedNotes[note.file]}
                        <pre class="mono logbox">{note.text}</pre>
                      {/if}
                    </div>
                  {/each}
                </div>
              {/if}
            </div>

            <div class="card">
              <div class="row wrap">
                <div class="section-title">
                  {tn("{n} features", run.features.length)}
                </div>
                <span class="grow"></span>
                {#if offFeatures.length > 0}
                  <label class="row">
                    <input type="checkbox" bind:checked={onlyOffFeatures} />
                    <span>{t("Only off")} ({offFeatures.length})</span>
                  </label>
                {/if}
              </div>

              {#if shownFeatures.length === 0}
                <p class="muted">{t("No feature reports recorded in this session.")}</p>
              {:else}
                <div class="tbl-wrap">
                  <table>
                    <thead>
                      <tr>
                        <th>{t("Module")}</th>
                        <th>{t("Owner")}</th>
                        <th>{t("Feature")}</th>
                        <th>{t("State")}</th>
                        <th>{t("Error")}</th>
                        <th>{t("Reason")}</th>
                      </tr>
                    </thead>
                    <tbody>
                      {#each shownFeatures as f}
                        <tr>
                          <td class="mono">{f.module}</td>
                          <td>{f.owner || "-"}</td>
                          <td>{f.feature || t("(require)")}</td>
                          <td>
                            <span class="pill {f.state === 'on' ? 'ok' : 'fail'}">{f.state}</span>
                          </td>
                          <td>
                            {#if f.error_code}
                              <span class="kind mono">{f.error_code}</span>
                            {:else}
                              <span class="muted">-</span>
                            {/if}
                          </td>
                          <td>{f.reason || "-"}</td>
                        </tr>
                      {/each}
                    </tbody>
                  </table>
                </div>
              {/if}
            </div>
          {:else if section === "modules"}
            <div class="card">
              <div class="section-title">{tn("{n} modules", run.modules.length)}</div>
              {#if run.modules.length === 0}
                <p class="muted">{t("No hooked modules recorded in this session.")}</p>
              {:else}
                <div class="tbl-wrap">
                  <table>
                    <thead>
                      <tr>
                        <th>{t("Module")}</th>
                        <th>{t("Owners")}</th>
                        <th>{t("Hooks")}</th>
                        <th>{t("Refused")}</th>
                      </tr>
                    </thead>
                    <tbody>
                      {#each run.modules as m}
                        <tr>
                          <td class="mono">{m.file}</td>
                          <td>{m.owners.join(", ") || "-"}</td>
                          <td>{m.hooks}</td>
                          <td>{m.refused}</td>
                        </tr>
                      {/each}
                    </tbody>
                  </table>
                </div>
              {/if}
            </div>

            <div class="card">
              <div class="section-title">{tn("{n} binaries", run.binaries.length)}</div>
              {#if run.binaries.length === 0}
                <p class="muted">{t("No archived binary manifest in this session.")}</p>
              {:else}
                <div class="tbl-wrap">
                  <table>
                    <thead>
                      <tr>
                        <th>{t("File")}</th>
                        <th>{t("Role")}</th>
                        <th>{t("Status")}</th>
                        <th>{t("Version")}</th>
                        <th>{t("Size")}</th>
                        <th>{t("SHA-256")}</th>
                      </tr>
                    </thead>
                    <tbody>
                      {#each run.binaries as b}
                        <tr>
                          <td class="mono">{b.file}</td>
                          <td>{b.role || "-"}</td>
                          <td>
                            {#if !b.found}
                              <span class="pill warn">{t("Missing")}</span>
                            {:else if b.changed_since_run}
                              <span class="pill warn">{t("Changed")}</span>
                            {:else}
                              <span class="pill ok">{t("Matched")}</span>
                            {/if}
                          </td>
                          <td class="mono">{b.version || "-"}</td>
                          <td>{formatSize(b.size)}</td>
                          <td class="mono">{b.sha256 ? b.sha256.slice(0, 12) : "-"}</td>
                        </tr>
                      {/each}
                    </tbody>
                  </table>
                </div>
              {/if}
            </div>
          {:else}
            <div class="card">
              <div class="row wrap">
                <div class="tabs">
                  <button
                    class="tab"
                    class:on={logTab === "hooks"}
                    onclick={() => (logTab = "hooks")}
                  >
                    hooks.log ({run.hooks_tail.length})
                  </button>
                  <button
                    class="tab"
                    class:on={logTab === "bsx"}
                    onclick={() => (logTab = "bsx")}
                  >
                    bsx.log ({run.bsx_tail.length})
                  </button>
                </div>
                <span class="grow"></span>
                {#if run.current && !store.playerView}
                  <button class="link" onclick={() => (store.page = "log")}>
                    {t("Open live log")}
                  </button>
                {/if}
              </div>

              {#if logTab === "hooks"}
                {#if run.hooks_tail.length === 0}
                  <p class="muted">{t("No hooks.log lines captured for this run.")}</p>
                {:else}
                  <div class="stack log-lines">
                    {#each run.hooks_tail as entry}
                      <div class="log-line">
                        <span class="kind">{entry.kind}</span>
                        <span class="mono">{entry.text}</span>
                        {#if entry.advice}
                          <div class="muted">{entry.advice}</div>
                        {/if}
                        {#if entry.id !== undefined && entry.id !== null}
                          <button class="link" onclick={() => entry.id && store.showId(entry.id)}>
                            {t("Inspect ID {id}", { id: entry.id })}
                          </button>
                        {/if}
                      </div>
                    {/each}
                  </div>
                {/if}
              {:else}
                {#if !run.has_bsx_log}
                  <p class="muted">{t("No bsx.log captured for this run.")}</p>
                {:else if run.bsx_tail.length === 0}
                  <p class="muted">{t("bsx.log is empty.")}</p>
                {:else}
                  <pre class="mono logbox">{run.bsx_tail.join("\n")}</pre>
                {/if}
              {/if}
            </div>
          {/if}
{/snippet}

<svelte:window onfocus={() => { if (store.playerView && store.game && !busy) void load(); }} />

<div class="page wide">
  <div class="page-head">
    <h1>{t("Last game run")}</h1>
    <p class="lead">
      {#if store.playerView}{t("What happened when you played: crashes, freezes and mod features that were off.")}{:else}{t("Inspect the latest CDAL session, crash or hang notes, off features, duplicate ASIs, and logs from your game folder.")}{/if}
    </p>
  </div>

  {#if !store.game}
    <div class="card empty">
      <p>{t("No game folder set yet. Pick your game's bin64 folder to inspect its last CDAL session.")}</p>
      <button class="primary" onclick={pickGameFolder}>
        <Icon name="folder" size={14} /> {t("Choose game folder")}
      </button>
    </div>
  {:else}
    <div class={store.playerView ? "card section" : "card"}>
      <div class="row wrap">
        {#if report && report.runs.length > 0}
          <label class="row">
            <span class="muted">{store.playerView ? t("Played") : t("Run")}:</span>
            <select
              bind:value={selectedRunId}
              onchange={() => load(selectedRunId)}
              disabled={busy}
            >
              {#each report.runs as item}
                <option value={item.id}>
                  {#if store.playerView}{when(item.started) || item.id}{:else}{item.current ? t("Current session") : item.id} ({item.ended || item.state}){/if}
                </option>
              {/each}
            </select>
          </label>
        {/if}

        {#if !store.playerView}
        <button class="small" onclick={() => load()} disabled={busy}>
          <Icon name="refresh" size={14} /> {busy ? t("Loading...") : t("Refresh")}
        </button>

        {#if report?.cdal_dir}
          <button class="small" onclick={() => report && api.openFolder(report.cdal_dir)}>
            <Icon name="folder" size={14} /> {t("Open CDAL folder")}
          </button>
        {/if}

        <button class="small" onclick={pickGameFolder}>
          <Icon name="folder" size={14} /> {t("Change game folder")}
        </button>
        {/if}

        <span class="grow"></span>

        {#if summaryText}
          <CopyButton text={summaryText} label={store.playerView ? t("Copy report") : t("Copy summary")} />
        {/if}
      </div>
    </div>

    {#if error}
      <div class="card">
        <span class="pill fail">{error}</span>
      </div>
    {/if}

    {#if report}
      {#if !report.exists}
        <div class="card empty">
          <p>{store.playerView ? t("Nothing to show yet. Install CDAL, play once, then look here.") : t("No CDAL folder found in this game directory yet. Launch the game once with CDAL installed.")}</p>
        </div>
      {:else}
        {#if report.disabled_switches.length > 0}
          <div class="card">
            <div class="row wrap">
              <span class="pill warn">{t("Diagnostic switches active")}</span>
              {#each report.disabled_switches as sw}
                <span class="kind mono">{sw}</span>
              {/each}
            </div>
          </div>
        {/if}

        {#if report.parse_warning}
          <div class="card">
            <span class="pill warn">{report.parse_warning}</span>
          </div>
        {/if}

        {#if report.init_failures.length > 0}
          <div class="card">
            <div class="section-title">{t("Early init failures")}</div>
            <pre class="mono logbox">{report.init_failures.join("\n")}</pre>
          </div>
        {/if}

        {#if !run}
          <div class="card empty">
            <p>{store.playerView ? t("Nothing to show yet. Play the game once, then look here.") : t("No game sessions recorded yet.")}</p>
          </div>
        {:else}
          {#if store.playerView}
            <div class="card section">
              <h2>{crashed ? t("The game crashed") : froze ? t("The game froze") : run.failed ? t("The game didn't close normally") : offFeatures.length ? tn("{n} mod features were off", offFeatures.length) : t("No problems found")}</h2>
              {#if crashed || froze || run.failed}
                <p class="muted">{t("CDAL wrote down what it saw. To get help, click Copy report and paste it on Discord.")}</p>
              {/if}
              <p class="muted">{t("Game version {build}, CDAL {cdal}", { build: run.build || "?", cdal: run.cdal || "?" })}</p>
            </div>
            <div class="card section">
              <h2>{t("Mods that ran")}</h2>
              {#if ran.length}
                {#if offFeatures.length}<p class="muted">{t("CDAL or the mod turned some features off. The rest of the mod can still run.")}</p>{/if}
                <div class="ran">
                  {#each ran as m (m.name)}
                    <div class="item">
                      <StateIcon state={m.off.length ? "warn" : "ok"} />
                      <div class="grow"><strong>{m.name}</strong>{#each m.off as f}<div class="muted">{f.feature || "-"}{f.reason ? `: ${f.reason}` : ""}</div>{/each}</div>
                      <span>{m.off.length ? tn("{n} features off", m.off.length) : t("No problems")}</span>
                    </div>
                  {/each}
                </div>
              {:else}
                <p class="muted">{t("No mod used CDAL in this run.")}</p>
              {/if}
            </div>
            <details class="card section">
              <summary>{t("Technical details")} <span class="muted">{t("For a mod's author or whoever is helping you")}</span></summary>
              <div class="stack tech">{@render details(run)}</div>
            </details>
          {:else}
            {@render details(run)}
          {/if}
        {/if}
      {/if}
    {/if}
  {/if}
</div>

<style>
  .tech { margin-top: 12px; }
  .ran .item { display: flex; gap: 10px; align-items: flex-start; padding: 8px 2px; border-top: 1px solid var(--line); }
  .ran .item:first-child { border-top: 0; }
  .meta-row {
    gap: 16px;
    margin: 10px 0 12px;
    font-size: 13px;
  }
  .note-box {
    border: 1px solid var(--border);
    border-radius: 8px;
    padding: 10px 12px;
    display: flex;
    flex-direction: column;
    gap: 6px;
  }
  .note-headline {
    margin: 2px 0;
    font-weight: 500;
  }
  .logbox {
    max-height: 280px;
    overflow: auto;
    padding: 10px;
    border-radius: 6px;
    background: var(--bg-2);
    font-size: 12px;
    white-space: pre-wrap;
    word-break: break-word;
  }
  .log-lines {
    margin-top: 8px;
    gap: 6px;
  }
  .log-line {
    padding: 6px 8px;
    border-radius: 6px;
    background: var(--bg-2);
    font-size: 12px;
  }
</style>
