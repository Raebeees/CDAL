// Typed calls into Studio's Rust commands (studio/app/src-tauri/src/lib.rs).
import { Channel, invoke } from "@tauri-apps/api/core";
import { open, save } from "@tauri-apps/plugin-dialog";

export type State = "ok" | "warn" | "fail" | "info";

export interface Settings {
  game?: string | null;
  sdk?: string | null;
  catalog?: string | null;
  /** When Studio last asked GitHub for a newer ID list (Unix seconds). */
  ids_checked?: number | null;
  author: string;
  recent: string[];
  theme?: string | null;
  /** Advanced mode: every step, tool and detail. Off (basic mode) by default. */
  advanced?: boolean;
  /** The window's side: "player" or "author"; unset: not chosen yet. */
  view?: "player" | "author" | null;
  /** The window's language (studio/locales); unset: the system language, else English. */
  language?: string | null;
  /** Whole-app UI zoom percentage (`75..125`). */
  ui_scale?: number | null;
  /** Script editor font size in pixels (`9..22`). */
  editor_font_size?: number | null;
  /** Output / live-log drawer height in pixels (`120..640`). */
  output_height?: number | null;
  /** Lua scripter left sidebar width in pixels (`220..640`). */
  scripter_sidebar_width?: number | null;
  /** A one-time message about the settings file (it was damaged); never saved. */
  notice?: string;
}

/** What a player has, what is out and the next thing to do (studio/core/src/status.rs). */
export interface PlayerStatus {
  local: {
    bin64: string; game_build: string | null; game_running: boolean; cdal_installed: boolean; cdal: string | null;
    data_matches: boolean; bsx: boolean; bsx_version: string | null; bsx_release: string | null; bsx_lua: boolean;
    bsx_overlay: boolean; auto_update: boolean;
    last_run: { notes: number } | null;
    /** The player's own mods that use CDAL. */
    mods: { name: string; ran: boolean; features_off: number; needs_approval: boolean; needs_bsx: boolean }[];
  } | null;
  loader: { state: "working" | "switched-off" | "opti-scaler" | "missing"; files: string[]; duplicate: boolean; can_install: boolean; detail: string; fix: string } | null;
  online: {
    data: string; newest: string | null; error: string | null;
    hub: { mods: { name: string; url: string; state: "ok" | "partly" | "broken" | "unknown" }[]; updating: boolean; ready: number; total: number } | null;
  } | null;
  next: "choose-game" | "install" | "install-loader" | "fix-loader" | "update" | "wait-for-data" | "ready";
  /** Every copy of the game Steam has, when the player has to pick one. */
  games: string[];
}
export type PlayerAction =
  | { kind: "install"; bsx: boolean }
  | { kind: "repair"; bsx: boolean }
  | { kind: "uninstall"; bsx_only: boolean; delete_user_files: boolean }
  | { kind: "auto-update"; on: boolean };
export interface PlayerStep { step: string; detail: string }
/** How the updater ended (docs/maintainers/MAINTAINING.md, "Progress lines of the updater"). */
export interface PlayerOutcome { code: number; status: string; reason: string; message: string; changed: string[]; kept: string[]; data_pending: string }

export interface Build { build: string; pe_timestamp: number; size_of_image: number; values: number }
export interface CatalogInfo {
  source: { kind: string; path?: string | null };
  count: number;
  retired: number;
  builds: Build[];
  latest?: string | null;
  areas: [string, number][];
  kinds: [string, number][];
}
export interface IdRow {
  id: number; name: string; cpp: string; kind: string; area: string; retired: boolean;
  status?: string | null; summary: string; has_prototype: boolean;
}
export interface SearchResult { total: number; rows: IdRow[]; micros: number }
export interface Filter { kind?: string | null; area?: string | null; has_value_on?: string | null; include_retired?: boolean }

export interface Check { id: string; title: string; state: State; detail: string; fix: string }
export interface Doctor {
  game?: { bin64: string; pe_timestamp: string; size_of_image: string; build?: string | null } | null;
  checks: Check[];
  installed_asi: string[];
  installed_mods?: { file: string; uses_cdal: boolean }[];
  cdal_version?: string | null;
  sdk_version?: string | null;
  cdal_known?: string;
}

/** What a built mod (.asi or .dll) uses; see studio/core/src/inspect.rs. */
export interface Inspection {
  file: string; size: number; version?: string | null; x64: boolean;
  imports: string[]; uses_cdal: boolean; hook_libraries: string[]; process_check: boolean;
  scan: ScanReport; links: string[]; pdb?: string | null; stale_patterns: number;
  verdict: string; next_steps: string[];
}

/** Compares "0.6.0"-style versions by their numbers: <0, 0 or >0; null when either isn't a version. */
export function versionCmp(a?: string | null, b?: string | null): number | null {
  const parts = (v?: string | null) => {
    const m = (v ?? "").trim().replace(/^v/i, "").match(/^\d+(\.\d+)*/);
    return m ? m[0].split(".").map(Number) : null;
  };
  const x = parts(a), y = parts(b);
  if (!x || !y) return null;
  for (let i = 0; i < Math.max(x.length, y.length); i++) {
    const d = (x[i] ?? 0) - (y[i] ?? 0);
    if (d) return d;
  }
  return 0;
}

export interface Match { id: number; name: string; cpp: string; kind: string; how: string; offset: number; ops: string[]; value?: string | null; status?: string | null; retired: boolean }
export interface PatternHit { file: string; line: number; pattern: string; matches: Match[] }
export interface HookHit { file: string; line: number; what: string; action: string; text: string }
export interface ScanReport {
  root: string; files: number; patterns: PatternHit[]; values: unknown[]; hooks: HookHit[];
  dllmain: string[]; game_check: boolean; latest_build?: string | null;
  /** Other programs the mod carries or loads, and exe-version checks. kind: file, embed, load, extract, pin, other_mod. */
  binaries?: BinaryHit[];
  /** Blocks the mod's CDAL build doesn't compile (#if 0, #ifndef KC_CDAL), which the scan didn't count. */
  left_out?: { file: string; line: number; end: number; why: string }[];
  /** Files that are exact copies of another file, read once. */
  copies?: { file: string; same_as: string }[];
}
export interface BinaryHit { file: string; line: number; kind: string; name: string; text: string }
export interface Finding {
  key: string; kind: "pattern" | "value" | "hook"; file: string; line: number; text: string;
  id?: string | null; alternatives: string[]; status: string; action: string;
  /** Retired IDs these bytes match when no live one does: code the current game no longer has. */
  retired?: string[];
  /** The function the line is in; for a hook, the keys of the patterns it gets its address from. */
  via?: string; uses?: string[];
}
export interface PlanFeature { name: string; core: boolean; ids: string[]; findings: string[] }
/** Another program the mod carries or loads, and where its source is ("" when the author has none). */
export interface Part { name: string; source: string }
export interface Plan { mod_name: string; author: string; sdk?: string; features: PlanFeature[]; parts?: Part[] }
/** One thing Studio did in the work copy (done) or left for the author. */
export interface PortStep { title: string; done: boolean; detail: string; file: string; line: number; code: string }
export interface Todo {
  group: "setup" | "hook" | "address" | "gone" | "missing" | "cleanup";
  feature: string; title: string; detail: string; file: string; line: number; text: string;
  also: string[]; ids: string[]; code: string; note: string; fix: "" | "replace" | "request"; url: string; done: boolean;
}
export interface PortSetup { folder: string; files: number; skipped?: string[]; steps: PortStep[]; todo: Todo[] }
export interface Agent { id: string; name: string; path: string; terminal: boolean }
/** What "Port it with an AI agent" did: `how` is "copy", "missing", "terminal", "editor" or "failed". */
export interface AgentStart { folder: string; files: number; skipped?: string[]; launched: boolean; how: string; agent: string; error: string }
export interface ScanResult { report: ScanReport; findings: Finding[]; features: PlanFeature[]; markdown: string; millis: number }
export interface Feature { name: string; ids: string[]; core?: boolean; at?: string | null }
export interface Mod {
  name: string; author: string; nexus?: string; discord?: string; site_pack?: boolean; pinned_addresses?: boolean; bsx_plugin?: boolean; public_ids?: boolean;
  pack?: { sites: number; signed: number } | null;
  script?: { version: string; needs_plugins: string[]; packs: string[] } | null;
  features: Feature[];
}
export interface BuildStatus { build: string; status: "ok" | "partly" | "broken"; off: { feature: string; missing: string[] }[] }
export interface Enrollment { key: string; file: string; text: string; errors: string[]; statuses: BuildStatus[]; code: string | null; mod: Mod }
export interface Rendered { markdown: string; cpp: string; agent_prompt: string; enrollment: Mod; enrollment_errors: string[] }
export interface CheckItem { id: string; title: string; state: State; detail: string; at: string[] }
/** One line of the Check page's "What's left". kind: request, pack, part, pin, agent, note or fix. */
export interface Left { text: string; kind: string; feature: string; mod_page_note?: string; url: string; at: string[] }
export interface CheckReport { flavor: string; verdict: "fully" | "partly" | "not"; left: Left[]; notes?: Left[]; items: CheckItem[]; requires_cdal: string; requires_reason: string; mod_page_line: string; ids_used: string[] }
export type Flavor = "cpp" | "bsx" | "lua";
export interface ScaffoldOptions { flavor: Flavor; name: string; author: string; parent: string; sdk?: string | null; template?: string | null; features?: string[] | null }
export interface Created { folder: string; files: string[]; next_steps: string[] }
export interface BsxSettingEntry { key: string; file: string; section: string; ini_key: string; value: string; default_value: string; present: boolean; kind: "bool" | "int" }
export interface BsxConfigReport { bin64: string; settings: BsxSettingEntry[] }
export interface InstalledScript {
  id: string; folder: string; name: string; version: string; lua_api: number; enabled: boolean;
  changes: boolean; native: boolean; approved_changes: boolean; approved_native: boolean;
  needs_approval: boolean; missing_caps?: string[]; current_sha256?: string | null;
}
export interface ConsentOutcome {
  script: InstalledScript; enabled_caps: string[]; restart_required: boolean;
}
export interface ImportOutcome {
  script_id: string; target_folder: string; files_extracted: number;
  changes: boolean; native: boolean; needs_approval: boolean;
}
export interface VscodeOutcome {
  luarc_path: string; types_dir?: string | null; launched: boolean;
}
export interface DeployOutcome {
  script_id: string; target_folder: string; files_copied: number; sha256: string;
  approved_changes: boolean; approved_native: boolean; ini_path: string;
}
export interface GalleryExample {
  id: string; name: string; summary: string; source_dir: string;
  lua_api: number; changes: boolean; native: boolean;
}
export type ExportLayout = "bin64_root" | "bsx_scripts";
export interface ExportOutcome {
  zip_path: string; script_id: string; files_packed: number; bytes: number;
  layout: string; warnings: string[]; nexus_bbcode: string; nexus_markdown: string; enroll_command: string;
}
export interface PreflightItem {
  key: string; file: string; section: string; ini_key: string;
  wanted: string; current: string; ok: boolean; reason: string;
}
export interface PreflightReport {
  items: PreflightItem[];
  missing_count: number;
}
export interface OfflineScriptSummary {
  folder: string; name: string; state: string; detail: string;
}
export interface OfflinePanelSummary {
  owner: string; title: string; widgets: number; max_widgets: number;
}
export interface OfflineTestOutcome {
  ok: boolean; exit_code: number; runner_path: string; duration_ms: number;
  scripts: OfflineScriptSummary[]; panels: OfflinePanelSummary[]; lines: string[];
}
export interface DevBridgeScript {
  folder: string; name: string; state: string; display_state: string;
  lua_api: number; errors: number; paused: boolean; last_error: string;
}
export interface DevBridgeStatus {
  connected: boolean; build: string; scripts: DevBridgeScript[]; error: string | null;
}
export interface DevBridgeReloadOutcome {
  connected: boolean; ok: boolean; reloaded: number;
  folder: string | null; state: string | null; display_state: string | null;
  last_error: string | null; approval_lines: string | null; error: string | null;
}
export interface DevBridgeEvalOutcome {
  connected: boolean; ok: boolean; output: string[]; error: string | null;
}
export interface InspectPlayerState {
  controlled_key: number;
  in_safe_zone?: boolean | null;
  in_town?: boolean | null;
  in_battle?: boolean | null;
  weapon_out?: boolean | null;
  in_cc_state?: boolean | null;
  weight_level?: number | null;
  x?: number | null; y?: number | null; z?: number | null; yaw_deg?: number | null;
}
export interface InspectCameraPose {
  x: number; y: number; z: number; fov: number; roll_deg: number;
  fwd_x: number; fwd_y: number; fwd_z: number;
}
export interface InspectInputBlockFlags {
  move_blocked: number; mode: number;
  capture_keyboard: boolean; capture_mouse: boolean; capture_camera: boolean;
}
export interface InspectUiState {
  available: boolean;
  world_map_open: boolean;
  main_menu_open: boolean;
  menu_open: boolean;
  menu_time_scale: number;
  active_control_count: number;
}
export interface InspectActor {
  key: number; controlled: boolean; distance: number; name: string;
  x?: number | null; y?: number | null; z?: number | null;
}
export interface HookConflictEntry {
  script_id: string; priority: number; effective_priority: number;
  muted: boolean; enabled: boolean; mult: number; add: number; has_override: boolean;
}
export interface HookConflictChannel {
  channel: string; base_channel: string; target: string;
  effective_value: number; winner: string; conflict: boolean; entries: HookConflictEntry[];
}
export interface HookConflictOverrideRow {
  channel: string; script_id: string; has_priority: boolean; priority: number; muted: boolean;
}
export interface HookConflictsSnapshot {
  channels: HookConflictChannel[]; overrides: HookConflictOverrideRow[];
}
export interface DevBridgeInspectOutcome {
  connected: boolean; ok: boolean; build: string;
  world_ready: boolean; snapshot_provider: boolean; server_commands: boolean;
  player_state?: InspectPlayerState | null;
  camera_pose?: InspectCameraPose | null;
  input_block_flags?: InspectInputBlockFlags | null;
  ui_state?: InspectUiState | null;
  actors: InspectActor[];
  conflicts?: HookConflictsSnapshot | null;
  scripts: DevBridgeScript[];
  error: string | null;
}
export interface ItemSearchHit {
  row: number; key: number; internal_name: string; display_name: string;
  max_stack: number; max_durability: number; dyeable: boolean; cooldown_ms?: number;
}
export interface DevBridgeItemSearchOutcome {
  connected: boolean; ok: boolean; items: ItemSearchHit[]; error: string | null;
}
export interface TableRowHit {
  row: number;
  key: number;
  internal_name: string;
  display_name: string;
  max_stack?: number | null;
  max_durability?: number | null;
  dyeable?: boolean | null;
  cooldown_ms?: number | null;
  is_farm_animal?: boolean | null;
  status_group_row?: number | null;
  apply_type?: number | null;
  use_global_timer?: boolean | null;
  min_level?: number | null;
  max_level?: number | null;
  is_blocked?: boolean | null;
  fixed_price?: boolean | null;
  store_type?: number | null;
  reduce_price_by_looted_dead_body?: boolean | null;
  reset_day?: number | null;
  reset_hour?: number | null;
  sellable_stock_count?: number | null;
  buyable_stock_count?: number | null;
  sell_percents?: number | null;
  craft_tool_group_row?: number | null;
  fail_item_row?: number | null;
  craft_tool_row?: number | null;
  required_knowledge_row?: number | null;
  item_consume_type?: number | null;
  apply_enchant_level?: boolean | null;
  fixed_material_count?: number | null;
  event_id?: number | null;
  obj_id?: number | null;
  count?: number | null;
}
export interface DevBridgeTableSearchOutcome {
  connected: boolean; ok: boolean; table: string; rows: TableRowHit[]; next_cursor: number | null; error: string | null;
}
export interface DevBridgeTweaksPreviewOutcome {
  connected: boolean; ok: boolean; applied: number; error: string | null;
}
export interface DevBridgeTweaksRevertOutcome {
  connected: boolean; ok: boolean; reverted: boolean; error: string | null;
}
export interface DevBridgeHooksOverrideOutcome {
  connected: boolean; ok: boolean; conflicts?: HookConflictsSnapshot | null; error: string | null;
}
export interface DevBridgeApproveOutcome {
  connected: boolean; ok: boolean; folder: string; restart_required: boolean; error: string | null;
}
export interface EventSpyEntry {
  seq: number; ts_ms: number; name: string; summary: string; subscribers: number;
}
export interface DevBridgeEventSpyOutcome {
  connected: boolean; ok: boolean; dev_mode: boolean; latest_seq: number;
  events: EventSpyEntry[]; error: string | null;
}
export interface AsiHookOverlap {
  site: string; id?: number | null; kind: string; owners: string[]; detail: string; advice?: string | null;
}
export interface AsiHookOverlapsReport {
  path: string; exists: boolean; overlaps: AsiHookOverlap[]; error: string | null;
}
export interface HookEntry { time: string; kind: string; text: string; owner?: string | null; at?: string | null; chain: string[]; advice?: string | null; id?: number | null }
export interface HooksChunk { path: string; exists: boolean; entries?: HookEntry[]; end?: number; head?: number; restarted?: boolean; skipped?: number }
export interface RunSummary {
  id: string; current: boolean; started: string; updated: string; pid?: number | null;
  build: string; build_matched: boolean; cdal: string; state: string; ended: string;
  failed: boolean; hooks: number; refused: number; features_off: number; notes_count: number;
}
export interface SessionModule { file: string; owners: string[]; hooks: number; refused: number }
export interface SessionFeature { module: string; owner: string; feature: string; state: string; reason: string; error_code?: string | null }
export interface DuplicateModule { file: string; locations: string[] }
export interface RunBinary {
  file: string; role: string; found: boolean; size?: number | null; version?: string | null;
  sha256?: string | null; modified?: string | null; changed_since_run: boolean;
}
export interface NoteSummary {
  file: string; path: string; kind: string; headline: string; signature?: string | null;
  crash_context?: string | null; suspects: string[]; recovered?: string | null; text: string;
}
export interface RunDetail {
  id: string; folder: string; current: boolean; cdal: string; c_api?: number | null; hooks_api?: number | null;
  build: string; build_matched: boolean; pid?: number | null; started: string; updated: string;
  state: string; ended: string; failed: boolean; hooks: number; refused: number;
  longest_window_stall_s: number; longest_frame_stall_s: number;
  modules: SessionModule[]; foreign_hooks: string[]; features: SessionFeature[];
  duplicates: DuplicateModule[]; notes: NoteSummary[]; notes_missing: string[];
  binaries: RunBinary[]; hooks_tail: HookEntry[]; has_bsx_log: boolean; bsx_tail: string[];
}
export interface LastRunReport {
  bin64: string; cdal_dir: string; exists: boolean; disabled_switches: string[];
  init_failures: string[]; runs: RunSummary[]; selected?: RunDetail | null; parse_warning?: string | null;
}

export const inTauri = typeof window !== "undefined" && "__TAURI_INTERNALS__" in window;

// Commands the Rust side doesn't log itself; their failures are logged from here.
const LOG_HERE = new Set(["open_folder", "open_url", "catalog_search", "catalog_names", "catalog_get", "enroll_render", "path_join", "path_exists", "path_kind", "source_root", "source_stamp"]);

export function logEvent(level: "info" | "warn" | "error", message: string): void {
  if (inTauri) invoke("log_event", { level, message }).catch(() => {});
}

/** A build of the port: what ran, what it made, and its errors. */
export type BuildResult = { ok: boolean; tool: string; commands: string[]; outputs: string[]; errors: string[]; log: string[] };
/** A built mod copied into the game, and where the file that was there went. */
export type Installed = { path: string; backup: string | null };

async function call<T>(cmd: string, args?: Record<string, unknown>): Promise<T> {
  try {
    return await invoke<T>(cmd, args);
  } catch (e) {
    const msg = typeof e === "string" ? e : e instanceof Error ? e.message : JSON.stringify(e);
    if (LOG_HERE.has(cmd)) logEvent("error", `${cmd}: ${msg}`);
    throw new Error(msg);
  }
}

export const api = {
  playerStatus: (game: string | null, fresh: boolean) => call<PlayerStatus>("player_status", { game, fresh }),
  playerRun: (game: string, action: PlayerAction, step: (s: PlayerStep) => void) => {
    const onStep = new Channel<PlayerStep>();
    onStep.onmessage = step;
    return call<PlayerOutcome>("player_run", { game, action, onStep });
  },
  playerLoader: (game: string) => call<unknown>("player_loader", { game }),
  settingsGet: () => call<Settings>("settings_get"),
  settingsSet: (settings: Settings) => call<void>("settings_set", { settings }),
  catalogInfo: () => call<CatalogInfo>("catalog_info"),
  catalogLoad: (path: string | null) => call<CatalogInfo>("catalog_load", { path }),
  catalogUpdate: () => call<{ info: CatalogInfo; path: string; tag: string; downloaded: boolean; adopted: boolean }>("catalog_update"),
  search: (query: string, filter: Filter, limit = 200) => call<SearchResult>("catalog_search", { query, filter, limit }),
  getId: (id: number) => call<any>("catalog_get", { id }),
  names: (names: string[]) => call<(IdRow | null)[]>("catalog_names", { names }),
  doctor: (game: string | null, sdk: string | null) => call<Doctor>("run_doctor", { game, sdk }),
  findGames: () => call<string[]>("find_games"),
  scan: (folder: string, all = false) => call<ScanResult>("run_scan", { folder, all }),
  renderPlan: (plan: Plan) => call<Rendered>("render_plan", { plan }),
  writeText: (path: string, text: string) => call<string>("write_text", { path, text }),
  join: (base: string, name: string) => call<string>("path_join", { base, name }),
  inspectBinary: (path: string) => call<Inspection>("inspect_binary", { path }),
  fetchSource: (url: string) => call<string>("fetch_source", { url }),
  exists: (path: string) => call<boolean>("path_exists", { path }),
  pathKind: (path: string) => call<"dir" | "file" | "none">("path_kind", { path }),
  sourceRoot: (path: string) => call<string>("source_root", { path }),
  check: (folder: string) => call<CheckReport>("run_check", { folder }),
  scaffoldPreview: (options: ScaffoldOptions) => call<[string, string][]>("scaffold_preview", { options }),
  scaffoldCreate: (options: ScaffoldOptions) => call<Created>("scaffold_create", { options }),
  bsxConfigGet: (game: string | null) => call<BsxConfigReport>("bsx_config_get", { game }),
  bsxConfigSet: (game: string | null, updates: [string, string][]) => call<BsxConfigReport>("bsx_config_set", { game, updates }),
  scripterListScripts: (game: string | null) => call<InstalledScript[]>("scripter_list_scripts", { game }),
  scripterListFiles: (root: string) => call<string[]>("scripter_list_files", { root }),
  scripterReadFile: (root: string, rel: string) => call<string>("scripter_read_file", { root, rel }),
  scripterWriteFile: (root: string, rel: string, content: string) => call<void>("scripter_write_file", { root, rel, content }),
  scripterDeployApprove: (source: string, game: string | null, scriptId?: string | null) =>
    call<DeployOutcome>("scripter_deploy_approve", { source, game, scriptId: scriptId ?? null }),
  scripterListExamples: (sdk: string | null) => call<GalleryExample[]>("scripter_list_examples", { sdk }),
  scripterCloneExample: (sdk: string | null, exampleId: string, parent: string, name: string, author: string) =>
    call<Created>("scripter_clone_example", { sdk, exampleId, parent, name, author }),
  scripterExportZip: (source: string, outZip: string, layout: ExportLayout = "bin64_root") =>
    call<ExportOutcome>("scripter_export_zip", { source, outZip, layout }),
  scripterApproveWithCaps: (game: string | null, scriptId: string) =>
    call<ConsentOutcome>("scripter_approve_with_caps", { game, scriptId }),
  scripterPreflight: (source: string, game: string | null) =>
    call<PreflightReport>("scripter_preflight", { source, game }),
  scripterTestOffline: (source: string, sdk: string | null) =>
    call<OfflineTestOutcome>("scripter_test_offline", { source, sdk }),
  scripterSetEnabled: (game: string | null, scriptId: string, enabled: boolean) =>
    call<InstalledScript>("scripter_set_enabled", { game, scriptId, enabled }),
  scripterSetApproval: (game: string | null, scriptId: string, approved: boolean) =>
    call<InstalledScript>("scripter_set_approval", { game, scriptId, approved }),
  scripterImportZip: (zipPath: string, game: string | null) =>
    call<ImportOutcome>("scripter_import_zip", { zipPath, game }),
  scripterOpenVscode: (source: string, sdk: string | null) =>
    call<VscodeOutcome>("scripter_open_vscode", { source, sdk }),
  devBridgeStatus: () => call<DevBridgeStatus>("dev_bridge_status"),
  devBridgeReload: (folder: string | null) => call<DevBridgeReloadOutcome>("dev_bridge_reload", { folder }),
  devBridgeEval: (code: string) => call<DevBridgeEvalOutcome>("dev_bridge_eval", { code }),
  devBridgeInspect: () => call<DevBridgeInspectOutcome>("dev_bridge_inspect"),
  devBridgeItemSearch: (query: string, limit?: number) =>
    call<DevBridgeItemSearchOutcome>("dev_bridge_item_search", { query, limit: limit ?? null }),
  devBridgeTableSearch: (table: string, query: string, limit?: number, cursor?: number) =>
    call<DevBridgeTableSearchOutcome>("dev_bridge_table_search", {
      table, query, limit: limit ?? null, cursor: cursor ?? null,
    }),
  devBridgeTweaksPreview: (tweaksJson: string) =>
    call<DevBridgeTweaksPreviewOutcome>("dev_bridge_tweaks_preview", { tweaksJson }),
  devBridgeTweaksRevert: () => call<DevBridgeTweaksRevertOutcome>("dev_bridge_tweaks_revert"),
  devBridgeHooksOverride: (args: {
    channel?: string | null; scriptId?: string | null; priority?: number | null; muted?: boolean | null; clear: boolean;
  }) =>
    call<DevBridgeHooksOverrideOutcome>("dev_bridge_hooks_override", {
      channel: args.channel ?? null,
      scriptId: args.scriptId ?? null,
      priority: args.priority ?? null,
      muted: args.muted ?? null,
      clear: args.clear,
    }),
  devBridgeApproveScript: (folder: string, capsMask: number) =>
    call<DevBridgeApproveOutcome>("dev_bridge_approve_script", { folder, capsMask }),
  devBridgeEventSpy: (sinceSeq?: number, limit?: number, filter?: string) =>
    call<DevBridgeEventSpyOutcome>("dev_bridge_event_spy", {
      sinceSeq: sinceSeq ?? null,
      limit: limit ?? null,
      filter: filter ?? null,
    }),
  launchGame: () => call<void>("launch_game"),
  asiHookOverlaps: (bin64: string) => call<AsiHookOverlapsReport>("asi_hook_overlaps", { bin64 }),
  enrollFromSource: (folder: string, name: string, author: string) => call<Enrollment>("enroll_from_source", { folder, name, author }),
  enrollRender: (mod: Mod) => call<Enrollment>("enroll_render", { mod }),
  hooksRead: (bin64: string, from: number, head: number) => call<HooksChunk>("hooks_read", { bin64, from, head }),
  lastRunRead: (bin64: string, run?: string | null) => call<LastRunReport>("last_run_read", { bin64, run: run ?? null }),
  sourceStamp: (folder: string) => call<string>("source_stamp", { folder }),
  tail: (path: string, max = 200) => call<string[]>("tail_file", { path, max }),
  portSetup: (folder: string, plan: Plan) => call<PortSetup>("port_setup", { folder, plan }),
  portTodos: (folder: string) => call<Todo[]>("port_todos", { folder }),
  portAgents: () => call<Agent[]>("port_agents"),
  portWithAgent: (folder: string, plan: Plan, agent: string) => call<AgentStart>("port_with_agent", { folder, plan, agent }),
  scripterInstallKit: (folder: string) => call<string>("scripter_install_kit", { folder }),
  scripterAgentPrompt: (folder: string, goal?: string | null) => call<string>("scripter_agent_prompt", { folder, goal: goal ?? "" }),
  scripterWithAgent: (folder: string, goal: string, agent: string) => call<AgentStart>("scripter_with_agent", { folder, goal, agent }),
  buildMod: (folder: string) => call<BuildResult>("build_mod", { folder }),
  installMod: (output: string, bin64: string) => call<Installed>("install_mod", { output, bin64 }),
  startRequestTool: (sdk: string) => call<void>("start_request_tool", { sdk }),
  openFolder: (path: string) => call<void>("open_folder", { path }),
  openUrl: (url: string) => call<void>("open_url", { url }),
  logTail: (max = 200) => call<{ path: string; lines: string[]; errors: number }>("log_tail", { max }),
  diagnostics: () => call<string>("diagnostics"),
};

export async function pickFolder(title: string, defaultPath?: string | null): Promise<string | null> {
  const r = await open({ directory: true, multiple: false, title, defaultPath: defaultPath ?? undefined });
  return typeof r === "string" ? r : null;
}

export async function pickFile(title: string, extensions: string[], defaultPath?: string | null): Promise<string | null> {
  const r = await open({ directory: false, multiple: false, title, defaultPath: defaultPath ?? undefined, filters: [{ name: "Mod", extensions }] });
  return typeof r === "string" ? r : null;
}

export async function saveZipFile(title: string, defaultName: string): Promise<string | null> {
  const r = await save({
    title,
    defaultPath: defaultName,
    filters: [{ name: "ZIP archive", extensions: ["zip"] }],
  });
  return typeof r === "string" ? r : null;
}

export async function pickSave(title: string, defaultPath: string, ext: string): Promise<string | null> {
  return (await save({ title, defaultPath, filters: [{ name: ext.toUpperCase(), extensions: [ext] }] })) ?? null;
}

export async function copy(text: string): Promise<void> {
  await navigator.clipboard.writeText(text);
}
