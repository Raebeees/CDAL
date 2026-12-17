// App-wide state, shared by every page (Svelte 5 runes).
import { setLanguage, t } from "./i18n.svelte";
import { api, logEvent, type CatalogInfo, type CheckReport, type Doctor, type Finding, type Inspection, type Plan, type PlayerAction, type PlayerOutcome, type PlayerStatus, type PlayerStep, type ScanResult, type Settings } from "./api";

export type Page = "player" | "home" | "setup" | "start" | "scripter" | "inspector" | "map" | "check" | "ship" | "ids" | "log" | "lastrun" | "settings";

export interface PendingFlowSeed {
  kind: "give_item" | "teleport" | "event_trigger";
  label: string;
  itemRow?: number;
  x?: number;
  y?: number;
  z?: number;
  yaw_deg?: number;
  eventName?: string;
  eventSummary?: string;
}

export interface PendingTweakItemSeed {
  row: number;
  internal_name: string;
  display_name: string;
  max_stack: number;
  max_durability: number;
}

/** A feature card on the Map page: its findings, plus IDs added by hand. */
export interface UiFeature { name: string; core: boolean; findings: string[]; extra: string[] }

const folderName = (f: string) => f.split(/[\\/]/).filter(Boolean).pop() ?? "";

/** A mod name from its folder: "Owner__My-Mod@1a2b3c4", "My-Mod-main", "My Mod 1.2.6 - Source-cdal" become "My-Mod" / "My Mod". */
export function nameFromFolder(f: string): string {
  const raw = folderName(f);
  // Strip Studio work-copy suffix, GitHub archive suffixes, "- Source" / "- src", and trailing dotted version numbers.
  let n = raw
    .replace(/-cdal(?:-\d+)?$/i, "")
    .replace(/@[0-9a-f]{6,40}$/i, "")
    .replace(/-(main|master|HEAD|[0-9a-f]{40})$/i, "");
  for (let i = 0; i < 2; i++) {
    n = n
      .replace(/(?:\s*-\s*|\s+|_)(?:source|src)$/i, "")
      .replace(/(?:\s*-\s*|\s+|_)v?\d+\.\d+(?:\.\d+)*$/i, "");
  }
  if (n.includes("__")) n = n.split("__").pop() ?? n;
  return n.trim() || raw;
}

/** Where the maintainer's "Port my mod" and "Enroll a mod" forms are. */
export const PORT_FORM = "https://github.com/cdal-dev/CDAL/issues/new?template=port-my-mod.yml";
export const ENROLL_FORM = "https://github.com/cdal-dev/CDAL/issues/new?template=enroll-mod.yml";
export const UPDATES_DOC = "https://github.com/cdal-dev/CDAL/blob/main/docs/guides/GAME_UPDATES.md";
/** The CDAL Discord server, where #mod-status has the "Enroll my mod" form. */
export const DISCORD_INVITE = "https://discord.gg/Ucyp39ayUX";

/** The Hub: which mods work on the newest game version. */
export const HUB = "https://cdal-dev.github.io/status/mods.html";

/** The pages the player's side has. */
export const PLAYER_PAGES: Page[] = ["player", "lastrun", "settings"];
/** The pages basic mode shows in the sidebar. Advanced mode shows every page. */
export const BASIC_PAGES: Page[] = ["home", "map", "check", "ship", "lastrun"];

class Store {
  page = $state<Page>("home");
  /** The player's page: the last status, whether one is being read, and the step of a running change. */
  player = $state<PlayerStatus | null>(null);
  playerChecking = $state(false);
  playerBusy = $state<PlayerStep | null>(null);
  /** "More" on the player's page: stays as the player left it, also after visiting another page. */
  playerMore = $state(false);
  private playerAt = 0;
  /** Which way to port that Map's "Next: port it" opens on (Home's choice picks it). */
  portHow = $state<"ai" | "studio" | "ask">("ai");
  settings = $state<Settings>({ author: "", recent: [] });
  catalog = $state<CatalogInfo | null>(null);
  doctor = $state<Doctor | null>(null);
  doctorBusy = $state(false);
  private doctorAt = 0;

  /** The mod being worked on: its source folder and name. */
  project = $state<string | null>(null);
  modName = $state("");
  /** What Map's "Next: port it" just did, shown once at the top of Check. */
  portNote = $state<string | null>(null);
  /** The AI agent Studio started in its own "CDAL port" window, while Check follows the copy it works in. */
  agentWindow = $state<string | null>(null);
  scan = $state<ScanResult | null>(null);
  plan = $state<Plan | null>(null);
  /** The Map page's cards and findings, kept while the author visits other pages. */
  mapFeatures = $state<UiFeature[]>([]);
  mapFindings = $state<Finding[]>([]);
  /** For each other program the mod carries or loads (by file name): its source folder, or "" for none. */
  mapParts = $state<Record<string, string>>({});
  /** The last Check, for the sidebar and for coming back to the page. */
  check = $state<CheckReport | null>(null);
  checkFor = $state<string | null>(null);

  /** The Nexus page and Discord ID typed on Ship, kept between visits. */
  shipLinks = $state({ project: "", nexus: "", discord: "" });
  /** The last built mod (.asi) looked at, shown on Start. */
  inspection = $state<Inspection | null>(null);
  inspectBusy = $state(false);
  fetchBusy = $state(false);

  /** The ID browser's search, kept between visits. */
  idsQuery = $state("");
  /** An ID to show when the ID browser opens. */
  focusId = $state<number | null>(null);
  /** Set when Studio couldn't start properly; shown as a banner with what to do. */
  fatal = $state<string | null>(null);
  pendingFlowSeed = $state<PendingFlowSeed | null>(null);
  pendingTweakItemSeed = $state<PendingTweakItemSeed | null>(null);
  toasts = $state<{ id: number; text: string; kind: "ok" | "error" }[]>([]);

  /** Advanced mode shows every step, tool and detail; basic mode (the default) only the plain path. */
  get advanced(): boolean {
    return !!this.settings.advanced;
  }

  /** The player's side of the window. A first start opens on it; someone who has opened a mod before stays with the mod tools. */
  get playerView(): boolean {
    return this.settings.view ? this.settings.view === "player" : !this.settings.recent.length && !this.settings.advanced;
  }

  async setPlayerView(on: boolean) {
    this.settings.view = on ? "player" : "author";
    this.page = on ? "player" : "home";
    await this.saveSettings();
  }

  /** Reads the player's status again. `fresh` also asks the Hub and GitHub again instead of using an answer from the last minutes. */
  async refreshPlayer(fresh = false) {
    if (this.playerChecking || this.playerBusy) return;
    this.playerChecking = true;
    this.playerAt = Date.now();
    try {
      this.player = await api.playerStatus(this.settings.game ?? null, fresh);
    } catch (e) {
      this.toast(String(e), "error");
    } finally {
      this.playerChecking = false;
    }
  }

  async useGame(folder: string) {
    this.settings.game = folder;
    await this.saveSettings();
    await this.refreshPlayer();
    void this.runDoctor();
  }

  /** Installs, updates, repairs or removes. Null when it gave no result, after saying why. */
  async runPlayer(action: PlayerAction): Promise<PlayerOutcome | null> {
    const game = this.player?.local?.bin64;
    if (!game || this.playerBusy) return null;
    this.playerBusy = { step: "", detail: "" };
    try {
      return await api.playerRun(game, action, (s) => { if (this.playerBusy) this.playerBusy = s; });
    } catch (e) {
      this.toast(e instanceof Error ? e.message : String(e), "error");
      return null;
    } finally {
      this.playerBusy = null;
      await this.refreshPlayer();
      void this.runDoctor();
    }
  }

  async addLoader() {
    const game = this.player?.local?.bin64;
    if (!game || this.playerBusy) return;
    this.playerBusy = { step: "loader", detail: "" };
    try {
      await api.playerLoader(game);
      this.toast(t("The ASI loader is in your game."));
    } catch (e) {
      this.toast(e instanceof Error ? e.message : String(e), "error");
    } finally {
      this.playerBusy = null;
      await this.refreshPlayer();
      void this.runDoctor();
    }
  }

  async launchGame() {
    try {
      await api.launchGame();
      this.toast(t("Launching Crimson Desert via Steam…"));
    } catch (e) {
      this.toast(String(e), "error");
    }
  }

  async setAdvanced(on: boolean) {
    this.settings.advanced = on;
    await this.saveSettings();
    logEvent("info", `advanced mode ${on ? "on" : "off"}`);
    // A page basic mode doesn't list goes back to Home, so the sidebar always shows where you are.
    if (!on && !BASIC_PAGES.includes(this.page) && this.page !== "settings") this.page = "home";
  }

  get game(): string | null {
    return this.doctor?.game?.bin64 ?? this.settings.game ?? null;
  }

  get uiScale(): number {
    const raw = this.settings.ui_scale ?? 100;
    return Math.max(75, Math.min(125, Math.round(raw)));
  }

  get editorFontSize(): number {
    const raw = this.settings.editor_font_size ?? 12;
    return Math.max(9, Math.min(22, Math.round(raw)));
  }

  get outputHeight(): number {
    const raw = this.settings.output_height ?? 220;
    return Math.max(120, Math.min(640, Math.round(raw)));
  }

  get scripterSidebarWidth(): number {
    const raw = this.settings.scripter_sidebar_width ?? 290;
    return Math.max(220, Math.min(640, Math.round(raw)));
  }

  async init() {
    try {
      const s = await api.settingsGet();
      const { notice, ...rest } = s;
      this.settings = { ...rest, author: rest.author ?? "", recent: rest.recent ?? [] };
      if (notice) this.toast(notice, "error");
    } catch (e) {
      this.toast(t("Couldn't read Studio's settings, so it starts fresh: {error}", { error: String(e) }), "error");
    }
    if (this.playerView) this.page = "player";
    setLanguage(this.settings.language);
    this.applyTheme();
    this.applyDisplay();
    try {
      this.catalog = await api.catalogInfo();
    } catch (e) {
      this.fatal = t("Studio couldn't read its ID catalog: {error}", { error: String(e) });
      logEvent("error", this.fatal);
      return;
    }
    // Pick up where the author left off: the last mod opens again (quietly skipped if it's gone).
    const last = this.settings.recent[0];
    if (last) await this.openProject(last, undefined, true);
    await this.runDoctor();
    void this.updateIds(true);
    // Basic mode always opens on Home, which shows set-up problems at the top. Advanced mode keeps the
    // old order: Set up on a first start or when something is missing, otherwise Start.
    if (this.playerView) {
      if (!PLAYER_PAGES.includes(this.page)) this.page = "player";
    } else if (!this.advanced) this.page = "home";
    else this.page = this.settings.recent.length && !this.doctor?.checks.some((c) => c.state === "fail") ? "start" : "setup";
  }

  async saveSettings() {
    try {
      await api.settingsSet($state.snapshot(this.settings));
    } catch (e) {
      this.toast(String(e), "error");
    }
  }

  applyTheme() {
    const t = this.settings.theme;
    if (t === "light" || t === "dark") document.documentElement.dataset.theme = t;
    else delete document.documentElement.dataset.theme;
  }

  applyDisplay() {
    document.documentElement.style.zoom = `${this.uiScale}%`;
    document.documentElement.style.setProperty("--editor-font-size", `${this.editorFontSize}px`);
  }

  async setUiScale(pct: number) {
    const next = Math.max(75, Math.min(125, Math.round(pct)));
    this.settings.ui_scale = next === 100 ? null : next;
    this.applyDisplay();
    await this.saveSettings();
  }

  async setEditorFontSize(px: number) {
    const next = Math.max(9, Math.min(22, Math.round(px)));
    this.settings.editor_font_size = next === 12 ? null : next;
    this.applyDisplay();
    await this.saveSettings();
  }

  async setOutputHeight(px: number) {
    const next = Math.max(120, Math.min(640, Math.round(px)));
    this.settings.output_height = next === 220 ? null : next;
    await this.saveSettings();
  }

  async setScripterSidebarWidth(px: number) {
    const next = Math.max(220, Math.min(640, Math.round(px)));
    this.settings.scripter_sidebar_width = next === 290 ? null : next;
    await this.saveSettings();
  }

  async runDoctor() {
    if (this.doctorBusy) return;
    this.doctorBusy = true;
    this.doctorAt = Date.now();
    try {
      this.doctor = await api.doctor(this.settings.game ?? null, this.settings.sdk ?? null);
      // The check may have switched to the SDK's newer ID list.
      this.catalog = await api.catalogInfo();
    } catch (e) {
      this.toast(String(e), "error");
    } finally {
      this.doctorBusy = false;
    }
  }

  /** Gets the newest ID list from CDAL's data releases on GitHub. `daily`: at most once a day, quietly
   *  (a failure only goes to the log, and only a new list is mentioned). */
  async updateIds(daily = false): Promise<boolean> {
    const now = Math.floor(Date.now() / 1000);
    if (daily && now - (this.settings.ids_checked ?? 0) < 86_400) return false;
    try {
      const r = await api.catalogUpdate();
      this.settings.ids_checked = now;
      if (r.adopted) {
        this.catalog = r.info;
        this.settings.catalog = r.path;
      }
      await this.saveSettings();
      if (r.adopted && (r.downloaded || !daily)) {
        this.toast(t("Studio's ID list is up to date: {n} IDs, newest game build {build}.", { n: r.info.count, build: r.info.latest ?? "" }));
        if (r.downloaded) void this.runDoctor();
      } else if (!daily) {
        this.toast(t("Studio already has a newer ID list than CDAL's newest data release (from your SDK or a folder you loaded)."));
      }
      return r.adopted;
    } catch (e) {
      if (daily) logEvent("warn", `ID list update: ${String(e)}`);
      else this.toast(String(e), "error");
      return false;
    }
  }

  /** Checks the set-up again when the author comes back to Studio (they may have installed something),
   *  at most every 15 seconds. */
  refreshOnReturn() {
    if (this.playerView && Date.now() - this.playerAt > 5_000) void this.refreshPlayer();
    if (Date.now() - this.doctorAt > 15_000) void this.runDoctor();
  }

  /** Opens a mod's folder. A folder that's gone is taken out of Recent, with a message. */
  async openProject(folder: string, name?: string, quiet = false): Promise<boolean> {
    let kind = "none";
    try {
      kind = await api.pathKind(folder);
    } catch {
      /* treated as missing */
    }
    if (kind !== "dir") {
      if (quiet) return false;
      this.settings.recent = this.settings.recent.filter((r) => r !== folder);
      await this.saveSettings();
      this.toast(kind === "file" ? t("{folder} is a file. Choose the folder with the mod's source.", { folder }) : t("{folder} isn't there any more (moved or deleted?). It's been taken out of Recent.", { folder }), "error");
      return false;
    }
    // A download that unzipped into a folder holding just one more folder: open the inner one.
    try {
      const inner = await api.sourceRoot(folder);
      if (inner && inner !== folder) {
        logEvent("info", `${folder} only holds ${inner}; opening that`);
        this.settings.recent = this.settings.recent.filter((r) => r !== folder);
        folder = inner;
      }
    } catch {
      /* keep the folder as chosen */
    }
    const same = folder === this.project;
    if (!same) {
      this.scan = null;
      this.plan = null;
      this.mapFeatures = [];
      this.mapFindings = [];
      this.mapParts = {};
      this.check = null;
      this.checkFor = null;
      this.agentWindow = null;
    }
    this.project = folder;
    this.modName = name ?? (same && this.modName ? this.modName : nameFromFolder(folder));
    this.settings.recent = [folder, ...this.settings.recent.filter((r) => r !== folder)].slice(0, 8);
    await this.saveSettings();
    logEvent("info", `opened ${folder}`);
    return true;
  }

  /** Opens a mod to port and goes to Map, where the scan starts by itself. */
  async port(folder: string) {
    if (await this.openProject(folder)) this.page = "map";
  }

  /** Reads a built mod (.asi or .dll) and shows what it uses on Start. */
  async inspect(path: string) {
    this.page = "start";
    this.inspectBusy = true;
    try {
      this.inspection = await api.inspectBinary(path);
    } catch (e) {
      this.toast(String(e), "error");
    } finally {
      this.inspectBusy = false;
    }
  }

  /** Downloads a mod's source from GitHub and opens it on Map. */
  async fetchAndPort(url: string) {
    if (this.fetchBusy) return;
    this.fetchBusy = true;
    try {
      const folder = await api.fetchSource(url);
      this.toast(t("Downloaded the source to {folder}", { folder }));
      await this.port(folder);
    } catch (e) {
      this.toast(String(e), "error");
    } finally {
      this.fetchBusy = false;
    }
  }

  showId(id: number) {
    this.focusId = id;
    this.page = "ids";
  }

  toast(text: string, kind: "ok" | "error" = "ok") {
    text = text.replace(/^Error: /, "");
    if (kind === "error") logEvent("warn", `shown to the user: ${text}`);
    // The same message twice in a row (a repeated click) shows once.
    if (this.toasts.some((t) => t.text === text)) return;
    const id = Date.now() + Math.random();
    this.toasts = [...this.toasts.slice(-3), { id, text, kind }];
    // Long messages stay longer: about the time it takes to read them, up to 25 seconds.
    const read = Math.min(25_000, 2_000 + text.length * 45);
    setTimeout(() => this.dismiss(id), Math.max(kind === "error" ? 9000 : 3500, read));
  }

  dismiss(id: number) {
    this.toasts = this.toasts.filter((t) => t.id !== id);
  }
}

export const store = new Store();
