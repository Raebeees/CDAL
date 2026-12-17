"""Static HTML/CSS/JS renderer for the unified 7-tab CDAL, BSX & BSX Lua hub."""

from __future__ import annotations

import collections
import hashlib
import json
import re
from html import escape
from pathlib import Path

def _asset_v(text: str) -> str:
    """Short deterministic content hash used to bust stale browser-cached CSS/JS."""
    return hashlib.sha256(text.encode("utf-8")).hexdigest()[:10]


def _asset_url(name: str, versions: dict[str, str] | None = None) -> str:
    v = (versions or {}).get(name, "")
    return f"{name}?v={v}" if v else name

_FALLBACK_MARK = (
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32" width="32" height="32" aria-hidden="true">'
    '<rect width="32" height="32" rx="6" fill="currentColor" opacity="0.12"/>'
    '<path d="M9 10h14v3H12v6h11v3H9z" fill="#D7263D"/></svg>'
)

PAGES = (
    ("index.html", "Overview"),
    ("docs.html", "Docs"),
    ("lua-api.html", "Lua API"),
    ("examples.html", "Examples & Cookbook"),
    ("game-builds.html", "Game Builds & IDs"),
    ("mods.html", "Enrolled Mods"),
    ("requests.html", "Feature Requests"),
)

REPO_URL = "https://github.com/cdal-dev/CDAL"
RELEASES_URL = "https://github.com/cdal-dev/CDAL/releases"
ENROLL_GUIDE_URL = "https://github.com/cdal-dev/CDAL/blob/main/docs/guides/ENROLL.md"
ENROLL_FORM_URL = "https://github.com/cdal-dev/CDAL/issues/new?template=enroll-mod.yml"
API_ISSUE_FORM_URL = "https://github.com/cdal-dev/CDAL/issues/new?template=lua-api-issue.yml"
FEATURE_REQUESTS_AUTHOR = "Ratrider"
FEATURE_REQUESTS_API_URL = "https://cdal-feature-requests.cdmw-workbench.workers.dev"
FEATURE_REQUESTS_TURNSTILE_SITEKEY = "0x4AAAAAAGszJqzMydnNy2IX"
FEATURE_REQUESTS_PLATFORM_TARGETS: tuple[dict[str, str], ...] = (
    {
        "key": "cdal",
        "name": "CDAL",
        "nexus": "",
        "url": REPO_URL,
        "url_label": "GitHub",
        "kind": "platform",
    },
    {
        "key": "bsx",
        "name": "BSX",
        "nexus": "",
        "url": f"{REPO_URL}/tree/main/bsx",
        "url_label": "GitHub",
        "kind": "platform",
    },
)

CSS = """\
/* CDAL design tokens, matched to studio/app/src/app.css */
:root {
  --bg: #FFFFFF;
  --side: #F6F7F8;
  --surface: #F3F4F6;
  --sel: #ECEEF1;
  --line: #E3E5E9;
  --line2: #D5D8DE;
  --text: #0D1015;
  --muted: #5F6672;
  --faint: #8A919C;
  --accent: #D7263D;
  --on-accent: #FFFFFF;
  --ok: #1F7A3D;
  --ok-bg: rgba(31, 122, 61, 0.08);
  --warn: #9A6700;
  --warn-bg: rgba(154, 103, 0, 0.09);
  --fail: #C42B1C;
  --fail-bg: rgba(196, 43, 28, 0.09);
  --syn-kw: #AF1B3F;
  --syn-type: #0B5CAD;
  --syn-fn: #6F42C1;
  --syn-str: #166534;
  --syn-num: #B45309;
  --syn-cmt: #6E7781;
  --syn-prop: #0550AE;
  --syn-key: #0550AE;
  --syn-sec: #AF1B3F;
  --syn-op: #57606A;
  --syn-flag: #953800;
  --syn-punc: #6E7781;
  --radius: 4px;
  --radius-sm: 3px;
  --font: system-ui, "Segoe UI", "Yu Gothic UI", "Meiryo", "Malgun Gothic", "Microsoft YaHei UI", sans-serif;
  --mono: Consolas, "Cascadia Mono", ui-monospace, monospace;
  color-scheme: light;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    --bg: #0D1015;
    --side: #11151B;
    --surface: #171B22;
    --sel: #1C2129;
    --line: #232831;
    --line2: #2F3540;
    --text: #E8EAED;
    --muted: #A0A7B2;
    --faint: #6B727D;
    --accent: #F04B60;
    --on-accent: #FFFFFF;
    --ok: #6CC08A;
    --ok-bg: rgba(108, 192, 138, 0.12);
    --warn: #D9A92B;
    --warn-bg: rgba(217, 169, 43, 0.12);
    --fail: #F07A6A;
    --fail-bg: rgba(240, 122, 106, 0.12);
    --syn-kw: #F4707E;
    --syn-type: #79C0FF;
    --syn-fn: #D2A8FF;
    --syn-str: #7EE787;
    --syn-num: #FFA657;
    --syn-cmt: #8B949E;
    --syn-prop: #79C0FF;
    --syn-key: #79C0FF;
    --syn-sec: #FF7B72;
    --syn-op: #A0A7B2;
    --syn-flag: #F2CC60;
    --syn-punc: #8B949E;
    color-scheme: dark;
  }
}
:root[data-theme="dark"] {
  --bg: #0D1015;
  --side: #11151B;
  --surface: #171B22;
  --sel: #1C2129;
  --line: #232831;
  --line2: #2F3540;
  --text: #E8EAED;
  --muted: #A0A7B2;
  --faint: #6B727D;
  --accent: #F04B60;
  --on-accent: #FFFFFF;
  --ok: #6CC08A;
  --ok-bg: rgba(108, 192, 138, 0.12);
  --warn: #D9A92B;
  --warn-bg: rgba(217, 169, 43, 0.12);
  --fail: #F07A6A;
  --fail-bg: rgba(240, 122, 106, 0.12);
  --syn-kw: #F4707E;
  --syn-type: #79C0FF;
  --syn-fn: #D2A8FF;
  --syn-str: #7EE787;
  --syn-num: #FFA657;
  --syn-cmt: #8B949E;
  --syn-prop: #79C0FF;
  --syn-key: #79C0FF;
  --syn-sec: #FF7B72;
  --syn-op: #A0A7B2;
  --syn-flag: #F2CC60;
  --syn-punc: #8B949E;
  color-scheme: dark;
}

* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; background: var(--bg); color: var(--text); font: 14px/1.55 var(--font); -webkit-font-smoothing: antialiased; }
a { color: var(--text); text-decoration: underline; text-decoration-color: var(--line2); text-underline-offset: 2px; }
a:hover { text-decoration-color: var(--accent); color: var(--accent); }
:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
code, pre, .mono { font-family: var(--mono); }
code { font-size: 12.5px; background: var(--surface); border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 1.5px 5px; }
pre { margin: 0; background: var(--surface); border: 1px solid var(--line); border-radius: var(--radius); padding: 14px 16px; font-size: 12.5px; line-height: 1.58; overflow-x: auto; color: var(--text); }
.num { font-variant-numeric: tabular-nums; }

.shell { max-width: 1420px; margin: 0 auto; padding: 22px 28px 56px; }

/* Header & Navigation */
.topbar { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 14px; padding-bottom: 14px; }
.brand { display: flex; align-items: center; gap: 12px; text-decoration: none; color: var(--text); }
.brand:hover { color: var(--text); }
.brand-mark { width: 34px; height: 34px; flex: 0 0 34px; display: inline-flex; }
.brand-mark svg { width: 34px; height: 34px; display: block; }
.mark-dark { display: none; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) .mark-light { display: none; }
  :root:not([data-theme="light"]) .mark-dark { display: inline-flex; }
}
:root[data-theme="dark"] .mark-light { display: none; }
:root[data-theme="dark"] .mark-dark { display: inline-flex; }
:root[data-theme="light"] .mark-light { display: inline-flex; }
:root[data-theme="light"] .mark-dark { display: none; }

.brand-title { font-size: 17px; font-weight: 600; letter-spacing: -0.015em; margin: 0; line-height: 1.2; }
.brand-sub { font-size: 12.5px; color: var(--muted); margin: 2px 0 0; }

.top-actions { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
.pill-stat { font-size: 12px; color: var(--muted); background: var(--surface); border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 4px 9px; white-space: nowrap; }
.pill-stat b { color: var(--text); font-weight: 600; }

.tabs { display: flex; align-items: center; flex-wrap: wrap; gap: 2px; border-bottom: 1px solid var(--line); margin-bottom: 18px; }
.tabs a { text-decoration: none; color: var(--muted); padding: 9px 13px; font-size: 13.5px; font-weight: 500; border-bottom: 2px solid transparent; margin-bottom: -1px; }
.tabs a:hover { color: var(--text); }
.tabs a[aria-current="page"] { color: var(--text); font-weight: 600; border-bottom-color: var(--accent); }
.tabs .spacer { flex: 1; }
.tabs .ext-link { font-size: 12.5px; color: var(--muted); padding: 7px 10px; }
.tabs .ext-link .heart { color: var(--accent); margin-right: 4px; }

/* Buttons & Inputs */
button, input, select { font: inherit; color: inherit; }
button, .btn {
  display: inline-flex; align-items: center; gap: 6px;
  border: 1px solid var(--line2); border-radius: var(--radius);
  background: var(--bg); color: var(--text);
  padding: 6px 11px; font-size: 13px; font-weight: 500;
  cursor: pointer; text-decoration: none;
}
button:hover, .btn:hover { background: var(--sel); border-color: var(--line2); color: var(--text); }
button.primary, .btn.primary { background: var(--accent); border-color: var(--accent); color: var(--on-accent); }
button.primary:hover, .btn.primary:hover { opacity: 0.92; color: var(--on-accent); }
button.tab-pill { background: var(--surface); border-color: var(--line); color: var(--muted); padding: 5px 10px; font-size: 12.5px; }
button.tab-pill[aria-pressed="true"] { background: var(--bg); color: var(--text); border-color: var(--line2); box-shadow: inset 0 -2px var(--accent); font-weight: 600; }

input[type="search"], input[type="text"], select {
  border: 1px solid var(--line2); border-radius: var(--radius);
  background: var(--bg); color: var(--text); padding: 6px 10px; font-size: 13px;
}
input[type="search"]:focus, input[type="text"]:focus, select:focus { border-color: var(--accent); outline: none; }

/* Cards, Grids, Callouts */
.notice {
  display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px;
  border-left: 3px solid var(--accent); background: var(--surface);
  border-top: 1px solid var(--line); border-right: 1px solid var(--line); border-bottom: 1px solid var(--line);
  border-radius: 0 var(--radius) var(--radius) 0;
  padding: 10px 14px; margin-bottom: 18px; font-size: 13px;
}
.notice.warn { border-left-color: var(--warn); background: var(--warn-bg); }
.notice.fail { border-left-color: var(--fail); background: var(--fail-bg); }
.notice .muted { color: var(--muted); }
.notice.notice-stack { flex-direction: column; align-items: stretch; gap: 6px; }
.notice-head { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; }
.progress-stats { display: flex; flex-wrap: wrap; gap: 12px; font-size: 13px; }

.grid-4 { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 14px; margin-bottom: 22px; }
.grid-3 { display: grid; grid-template-columns: repeat(3, minmax(0, 1fr)); gap: 14px; margin-bottom: 22px; }
.grid-2 { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 14px; margin-bottom: 22px; }
@media (max-width: 980px) { .grid-4 { grid-template-columns: repeat(2, minmax(0, 1fr)); } .grid-3 { grid-template-columns: 1fr; } }
@media (max-width: 680px) { .grid-4, .grid-2 { grid-template-columns: 1fr; } .shell { padding: 14px 14px 36px; } }

.card { background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); padding: 16px 18px; min-width: 0; }
.card-side { background: var(--side); border: 1px solid var(--line); border-radius: var(--radius); padding: 16px 18px; min-width: 0; }
.card h2, .card h3 { margin: 0 0 6px; font-size: 14.5px; font-weight: 600; }
.kpi-label { font-size: 11.5px; text-transform: uppercase; letter-spacing: 0.04em; color: var(--muted); margin-bottom: 4px; }
.kpi-val { font-size: 20px; font-weight: 600; letter-spacing: -0.02em; font-variant-numeric: tabular-nums; }
.kpi-sub { font-size: 12px; color: var(--muted); margin-top: 3px; }

.section-head { display: flex; flex-wrap: wrap; align-items: baseline; justify-content: space-between; gap: 10px; margin: 22px 0 10px; }
.section-head h2 { margin: 0; font-size: 16px; font-weight: 600; letter-spacing: -0.01em; }
.section-head .sub { font-size: 12.5px; color: var(--muted); }

/* Badges */
.badge {
  display: inline-flex; align-items: center; gap: 4px;
  font-size: 11.5px; font-weight: 500; padding: 2px 7px;
  border-radius: var(--radius-sm); border: 1px solid var(--line);
  background: var(--surface); color: var(--muted); white-space: nowrap;
}
.badge.ok { color: var(--ok); background: var(--ok-bg); border-color: color-mix(in srgb, var(--ok) 30%, var(--line)); }
.badge.warn { color: var(--warn); background: var(--warn-bg); border-color: color-mix(in srgb, var(--warn) 32%, var(--line)); }
.badge.fail { color: var(--fail); background: var(--fail-bg); border-color: color-mix(in srgb, var(--fail) 32%, var(--line)); }
.badge.accent { color: var(--accent); background: color-mix(in srgb, var(--accent) 9%, transparent); border-color: color-mix(in srgb, var(--accent) 32%, var(--line)); }
.ref-tag { font-size: 12px; color: var(--muted); text-decoration: underline dotted var(--line2); }

/* Tables */
.tbl-wrap { overflow-x: auto; border: 1px solid var(--line); border-radius: var(--radius); background: var(--bg); margin-bottom: 16px; }
table { width: 100%; border-collapse: collapse; font-size: 13.5px; }
th, td { text-align: left; padding: 9px 13px; border-bottom: 1px solid var(--line); vertical-align: top; line-height: 1.5; }
th { background: var(--side); color: var(--muted); font-size: 11.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.03em; white-space: nowrap; }
tr:last-child td { border-bottom: none; }
tbody tr:hover td { background: var(--side); }
.mods-table th, .mods-table td { padding: 6px 10px; font-size: 13px; }
.mods-row-hidden { display: none; }

/* Controls toolbar */
.toolbar { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; margin-bottom: 12px; }
.toolbar .grow { flex: 1 1 220px; min-width: 180px; }
.pill-row { display: flex; flex-wrap: wrap; gap: 5px; }

/* Code header block & Syntax Highlighting */
.code-box { margin-top: 10px; border: 1px solid var(--line); border-radius: var(--radius); overflow: hidden; background: var(--surface); }
.code-box pre { border: none; border-radius: 0; margin: 0; }
.code-top { display: flex; align-items: center; justify-content: space-between; gap: 8px; padding: 6px 10px; background: var(--side); border-bottom: 1px solid var(--line); font-size: 12px; color: var(--muted); }
.code-top-left { display: flex; align-items: center; gap: 8px; min-width: 0; }
.lang-pill { font-family: var(--mono); font-size: 10.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.04em; padding: 1px 6px; border-radius: var(--radius-sm); border: 1px solid var(--line2); background: var(--bg); color: var(--muted); }
.mini-code { margin-top: 8px; padding: 8px 10px; font-size: 12px; line-height: 1.45; }

.tok-kw { color: var(--syn-kw); font-weight: 500; }
.tok-type { color: var(--syn-type); }
.tok-fn { color: var(--syn-fn); }
.tok-str { color: var(--syn-str); }
.tok-num { color: var(--syn-num); }
.tok-cmt { color: var(--syn-cmt); font-style: italic; }
.tok-prop { color: var(--syn-prop); }
.tok-key { color: var(--syn-key); font-weight: 500; }
.tok-sec { color: var(--syn-sec); font-weight: 600; }
.tok-op { color: var(--syn-op); }
.tok-flag { color: var(--syn-flag); }
.tok-punc { color: var(--syn-punc); }

/* Kind chips */
.kind-strip { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 14px; }
.kind-chip { display: inline-flex; align-items: center; gap: 6px; padding: 5px 10px; border: 1px solid var(--line); border-radius: var(--radius); background: var(--surface); font-size: 12.5px; cursor: pointer; }
.kind-chip[aria-pressed="true"] { background: var(--bg); border-color: var(--accent); font-weight: 600; }
.kind-chip b { font-variant-numeric: tabular-nums; }

/* Structured Two-Pane API Explorer */
.api-layout { display: grid; grid-template-columns: 260px minmax(0, 1fr); gap: 18px; align-items: start; }
@media (max-width: 900px) { .api-layout { grid-template-columns: 1fr; } }
.ns-side { position: sticky; top: 14px; background: var(--side); border: 1px solid var(--line); border-radius: var(--radius); padding: 10px 8px; max-height: calc(100vh - 32px); overflow-y: auto; }
.ns-title { font-size: 11px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.05em; color: var(--faint); padding: 2px 8px 8px; }
.ns-group-title { font-size: 10.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.05em; color: var(--faint); padding: 10px 8px 4px; margin-top: 4px; border-top: 1px solid var(--line); }
.ns-btn { width: 100%; display: flex; align-items: center; justify-content: space-between; gap: 6px; border: none; border-radius: var(--radius-sm); background: transparent; padding: 5px 8px; font-size: 12px; font-family: var(--mono); text-align: left; color: var(--muted); cursor: pointer; }
.ns-btn:hover { background: var(--sel); color: var(--text); }
.ns-btn[aria-current="true"] { background: var(--bg); color: var(--text); font-weight: 600; box-shadow: inset 3px 0 var(--accent); border: 1px solid var(--line); }
.ns-btn .cnt { font-size: 11px; color: var(--faint); font-variant-numeric: tabular-nums; flex-shrink: 0; }

.api-card { background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); margin-bottom: 12px; overflow: hidden; }
.api-card-head { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 8px; padding: 10px 14px; background: var(--side); border-bottom: 1px solid var(--line); }
.api-card-body { padding: 12px 14px; }
.api-sig { font-family: var(--mono); font-size: 13px; font-weight: 600; color: var(--text); word-break: break-word; }
.api-badges { display: flex; flex-wrap: wrap; align-items: center; gap: 5px; }
.api-doc { margin: 0 0 10px; color: var(--text); font-size: 13.5px; line-height: 1.5; }
.api-meta { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin-bottom: 10px; font-size: 12px; color: var(--muted); }
.api-caveat { margin: 0 0 10px; padding: 7px 10px; border-left: 3px solid var(--warn); background: var(--warn-bg); font-size: 12.5px; color: var(--text); border-radius: 0 var(--radius-sm) var(--radius-sm) 0; }

.param-tbl { width: 100%; table-layout: fixed; border-collapse: collapse; margin: 0 0 10px; border: 1px solid var(--line); border-radius: var(--radius-sm); font-size: 12.5px; }
.param-tbl th { background: var(--surface); color: var(--muted); font-size: 11px; text-transform: uppercase; letter-spacing: 0.04em; padding: 5px 10px; border-bottom: 1px solid var(--line); }
.param-tbl th:nth-child(1), .param-tbl td:nth-child(1) { width: 22%; }
.param-tbl th:nth-child(2), .param-tbl td:nth-child(2) { width: 24%; }
.param-tbl th:nth-child(3), .param-tbl td:nth-child(3) { width: 54%; }
.param-tbl td { padding: 6px 10px; border-bottom: 1px solid var(--line); vertical-align: top; }
.param-tbl tr:last-child td { border-bottom: none; }
.param-tbl .p-name { font-family: var(--mono); font-weight: 600; color: var(--text); white-space: normal; overflow-wrap: anywhere; }
.param-tbl .p-ret { font-family: var(--mono); font-weight: 600; color: var(--ok); white-space: normal; overflow-wrap: anywhere; }
.param-tbl .p-type { font-family: var(--mono); font-size: 12px; white-space: normal; overflow-wrap: anywhere; }
.param-tbl .p-doc { color: var(--muted); }
.api-code-tabs { display: flex; align-items: center; gap: 4px; }
.api-code-tabs button { padding: 2px 7px; font-size: 11px; border-radius: var(--radius-sm); }
.api-report-link { font-size: 11px; font-weight: 500; color: var(--muted); text-decoration: none; border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 1.5px 7px; background: var(--bg); white-space: nowrap; }
.api-report-link:hover { color: var(--accent); border-color: var(--accent); text-decoration: none; }

/* Per-API issue reporter */
.report-grid { display: grid; grid-template-columns: minmax(0, 1.35fr) minmax(260px, 0.85fr); gap: 18px; align-items: start; }
@media (max-width: 860px) { .report-grid { grid-template-columns: 1fr; } }
.report-form { display: grid; gap: 12px; }
.report-row-2 { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 10px; }
@media (max-width: 640px) { .report-row-2 { grid-template-columns: 1fr; } }
.report-field { display: flex; flex-direction: column; gap: 4px; font-size: 12.5px; color: var(--muted); }
.report-field label { font-weight: 500; color: var(--text); }
.report-field input, .report-field select, .report-field textarea { border: 1px solid var(--line2); border-radius: var(--radius); background: var(--bg); color: var(--text); padding: 6px 10px; font-size: 13px; width: 100%; }
.report-field textarea { min-height: 92px; font-family: inherit; line-height: 1.5; resize: vertical; }
.report-field textarea.mono { font-family: var(--mono); font-size: 12px; }
.report-field input:focus, .report-field select:focus, .report-field textarea:focus { border-color: var(--accent); outline: none; }
.report-actions { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; margin-top: 4px; }
.report-ctx { display: grid; gap: 10px; }
.report-ctx .api-doc { margin: 0; }

/* Examples split cookbook */
.ex-layout { display: grid; grid-template-columns: 310px minmax(0, 1fr); gap: 16px; align-items: start; }
@media (max-width: 920px) { .ex-layout { grid-template-columns: 1fr; } }
.ex-list { position: sticky; top: 14px; background: var(--side); border: 1px solid var(--line); border-radius: var(--radius); padding: 8px; max-height: calc(100vh - 36px); overflow-y: auto; display: grid; gap: 4px; }
.ex-cat-hdr { font-size: 10.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.05em; color: var(--faint); padding: 8px 6px 3px; margin-top: 4px; border-top: 1px solid var(--line); }
.ex-cat-hdr:first-child { border-top: none; margin-top: 0; padding-top: 3px; }
.ex-item { width: 100%; display: block; text-align: left; border: 1px solid transparent; border-radius: var(--radius-sm); background: transparent; padding: 7px 9px; }
.ex-item:hover { background: var(--sel); }
.ex-item[aria-current="true"] { background: var(--bg); border-color: var(--line2); box-shadow: inset 3px 0 var(--accent); }
.ex-item-title { font-size: 13px; font-weight: 600; color: var(--text); display: flex; align-items: center; justify-content: space-between; gap: 6px; }
.ex-item-meta { font-size: 11.5px; color: var(--muted); margin-top: 2px; font-family: var(--mono); }
.ex-viewer { background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); padding: 16px; min-width: 0; }
.ex-files { display: flex; flex-wrap: wrap; gap: 5px; margin: 12px 0 8px; }
.clickable-row { cursor: pointer; }
.id-drawer td { background: var(--side); padding: 12px 14px; }

/* Personal ID Tracker & Mod Tags */
.notice[hidden], [hidden] { display: none !important; }
.share-banner { border-left-color: var(--ok); background: var(--ok-bg); }
.tracker-card { margin-bottom: 16px; background: var(--side); padding: 14px 16px; }
.tracker-head { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; }
.tracker-title-wrap { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; }
.tracker-title-wrap h3 { margin: 0; font-size: 14.5px; font-weight: 600; }
.tracker-stats { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; }
.tracker-stat-btn { padding: 2px 7px; font-size: 11.5px; border-radius: var(--radius-sm); }
.tracker-actions { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; }
.tracker-actions button { padding: 5px 10px; font-size: 12.5px; }
.tracker-mods-bar { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; margin-top: 10px; padding-top: 10px; border-top: 1px solid var(--line); }
.tracker-mod-input { display: inline-flex; align-items: center; gap: 5px; }
.tracker-mod-input input[type="text"] { width: 170px; padding: 4px 8px; font-size: 12.5px; }
.tracker-mod-input button { padding: 4px 9px; font-size: 12px; }
.tracker-attach-lbl { display: inline-flex; align-items: center; gap: 5px; font-size: 12px; color: var(--muted); }
.tracker-attach-lbl select { padding: 4px 7px; font-size: 12px; }
.tracker-chips { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; flex: 1 1 auto; }
.mod-chip { display: inline-flex; align-items: center; gap: 6px; padding: 3px 8px; border: 1px solid var(--line2); border-radius: var(--radius-sm); background: var(--bg); font-size: 12px; cursor: pointer; }
.mod-chip[aria-pressed="true"] { border-color: var(--accent); box-shadow: inset 0 -2px var(--accent); font-weight: 600; }
.mod-dot { width: 8px; height: 8px; border-radius: 50%; display: inline-block; flex-shrink: 0; background: var(--faint); }
.mod-dot.ok { background: var(--ok); }
.mod-dot.warn { background: var(--warn); }
.mod-dot.fail { background: var(--fail); }
.mod-chip-del { border: none; background: transparent; padding: 0 2px; font-size: 13px; line-height: 1; color: var(--faint); cursor: pointer; }
.mod-chip-del:hover { color: var(--fail); background: transparent; }
.tracker-drawer { margin-top: 12px; padding-top: 12px; border-top: 1px solid var(--line); }
.tracker-form-grid { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 10px; margin-bottom: 10px; }
.tracker-field { display: flex; flex-direction: column; gap: 4px; font-size: 12px; color: var(--muted); }
.tracker-field input[type="text"], .tracker-field select { width: 100%; }
.tracker-textarea { width: 100%; min-height: 92px; padding: 8px 10px; font: 12px/1.45 var(--mono); border: 1px solid var(--line2); border-radius: var(--radius); background: var(--bg); color: var(--text); resize: vertical; }
.tracker-textarea:focus { border-color: var(--accent); outline: none; }
.tracker-msg { font-size: 12.5px; color: var(--muted); margin-top: 6px; }
.tracker-errors { margin: 8px 0; padding: 8px 10px; border-left: 3px solid var(--fail); background: var(--fail-bg); border-radius: 0 var(--radius-sm) var(--radius-sm) 0; font-size: 12.5px; }
.tracker-errors ul { margin: 4px 0 0; padding-left: 18px; }
.track-col { width: 42px; text-align: center; padding-left: 8px; padding-right: 6px; }
.track-btn { border: 1px solid transparent; background: transparent; padding: 2px 6px; font-size: 15px; line-height: 1; color: var(--faint); border-radius: var(--radius-sm); }
.track-btn:hover { background: var(--sel); color: var(--text); border-color: var(--line); }
.track-btn[aria-pressed="true"] { color: var(--accent); }
.id-tags { display: flex; flex-wrap: wrap; gap: 4px; margin-top: 5px; }
.id-tag-local, .id-tag-pub { display: inline-flex; align-items: center; gap: 4px; font-size: 11px; padding: 1px 6px; border-radius: var(--radius-sm); border: 1px solid var(--line2); background: var(--surface); color: var(--text); cursor: pointer; }
.id-tag-local { border-color: color-mix(in srgb, var(--accent) 35%, var(--line)); background: color-mix(in srgb, var(--accent) 8%, var(--bg)); }
.id-tag-pub { border-color: color-mix(in srgb, var(--syn-type) 35%, var(--line)); background: color-mix(in srgb, var(--syn-type) 8%, var(--bg)); }
.id-tag-local:hover, .id-tag-pub:hover { border-color: var(--accent); }
.drawer-track-bar { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; padding: 10px 12px; margin-bottom: 10px; background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); }
.drawer-pub-list { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin-bottom: 10px; font-size: 12px; color: var(--muted); }
.drawer-rel-box { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin-bottom: 10px; padding: 8px 10px; border: 1px solid var(--line); border-radius: var(--radius-sm); background: var(--bg); font-size: 12px; color: var(--muted); }
.drawer-rel-box.adapted { border-color: color-mix(in srgb, var(--accent) 35%, var(--line)); }
.drawer-rel-box.replaced { border-color: color-mix(in srgb, var(--warn) 38%, var(--line)); }
.jump-id-btn { display: inline-flex; align-items: center; gap: 4px; padding: 2px 7px; border-radius: 999px; border: 1px solid color-mix(in srgb, var(--accent) 40%, var(--line)); background: color-mix(in srgb, var(--accent) 10%, transparent); color: var(--accent); font-size: 11.5px; cursor: pointer; font-family: inherit; }
.jump-id-btn:hover { background: color-mix(in srgb, var(--accent) 18%, transparent); }
.build-hist-strip { display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 10px; }
.build-hist-pill { display: inline-flex; align-items: center; gap: 5px; padding: 3px 8px; border: 1px solid var(--line); border-radius: var(--radius-sm); background: var(--bg); font-size: 11.5px; }
@media (max-width: 680px) { .tracker-form-grid { grid-template-columns: 1fr; } }

/* Quickstart */
.qs-body { display: none; }
.qs-body.active { display: block; }

/* Overview Documentation directory */
.doc-dir-list { list-style: none; margin: 10px 0 0; padding: 0; display: grid; gap: 7px; }
.doc-dir-list a { font-size: 13px; color: var(--muted); text-decoration: none; display: inline-flex; align-items: center; gap: 5px; }
.doc-dir-list a:hover { color: var(--accent); text-decoration: underline; }

/* Docs Reader */
.docs-layout { display: grid; grid-template-columns: 260px minmax(0, 1fr) 220px; gap: 28px; align-items: start; }
.docs-side { position: sticky; top: 14px; background: var(--side); border: 1px solid var(--line); border-radius: var(--radius); padding: 12px 10px; max-height: calc(100vh - 28px); overflow-y: auto; }
.docs-search-wrap { padding: 0 2px 8px; }
.docs-search-wrap input[type="search"] { width: 100%; font-size: 12.5px; padding: 6px 9px; }
.docs-mobile-toggle { display: none; width: 100%; justify-content: space-between; margin-top: 8px; font-size: 12.5px; padding: 5px 9px; }
.docs-group { font-size: 10.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.05em; color: var(--faint); padding: 12px 10px 5px; margin-top: 4px; border-top: 1px solid var(--line); }
.docs-group:first-child { border-top: none; margin-top: 0; padding-top: 4px; }
.docs-nav-btn { width: 100%; display: block; border: 1px solid transparent; border-radius: var(--radius-sm); background: transparent; padding: 6px 10px; margin: 1px 0; font-size: 12.5px; font-weight: 400; line-height: 1.4; text-align: left; color: var(--muted); cursor: pointer; }
.docs-nav-btn:hover { background: var(--sel); color: var(--text); }
.docs-nav-btn[aria-current="true"] { background: var(--bg); color: var(--text); font-weight: 600; border-color: var(--line); box-shadow: inset 3px 0 var(--accent); }
.docs-results { display: grid; gap: 6px; padding-top: 4px; }
.docs-hit { width: 100%; display: block; text-align: left; border: 1px solid var(--line); border-radius: var(--radius-sm); background: var(--bg); padding: 8px 10px; cursor: pointer; }
.docs-hit:hover { border-color: var(--line2); background: var(--sel); }
.docs-hit-group { font-size: 10.5px; text-transform: uppercase; letter-spacing: 0.04em; color: var(--faint); }
.docs-hit-title { font-size: 12.5px; font-weight: 600; color: var(--text); margin-top: 1px; }
.docs-hit-snip { font-size: 11.5px; color: var(--muted); margin-top: 3px; line-height: 1.45; overflow: hidden; display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical; }
.docs-hit-secs { display: flex; flex-wrap: wrap; gap: 4px; margin-top: 6px; }
.docs-hit-sec { font-size: 11px; color: var(--accent); background: var(--surface); border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 1px 6px; text-decoration: none; }
.docs-hit-sec:hover { border-color: var(--accent); }
.docs-results mark { background: color-mix(in srgb, var(--accent) 20%, transparent); color: var(--text); padding: 0 2px; border-radius: 2px; }

.docs-article { background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); padding: 30px 38px; min-width: 0; }
.docs-meta { display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; padding-bottom: 12px; margin-bottom: 18px; border-bottom: 1px solid var(--line); font-size: 12px; color: var(--muted); }
.docs-meta-left { display: flex; flex-wrap: wrap; align-items: center; gap: 8px; }
.docs-langs { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin: -8px 0 18px; font-size: 12px; color: var(--muted); }
.docs-langs a { color: var(--muted); text-decoration: none; border: 1px solid var(--line); border-radius: var(--radius-sm); padding: 2px 7px; background: var(--side); }
.docs-langs a:hover { color: var(--text); border-color: var(--line2); }

.docs-toc-inline { display: none; margin: 0 0 20px; padding: 10px 14px; background: var(--side); border: 1px solid var(--line); border-radius: var(--radius); }
.docs-toc-inline summary { cursor: pointer; font-size: 12.5px; font-weight: 600; color: var(--muted); }
.docs-toc-inline ul { list-style: none; margin: 8px 0 0; padding: 0; display: grid; gap: 5px; }
.docs-toc-inline a { font-size: 12.5px; color: var(--muted); text-decoration: none; }
.docs-toc-inline a:hover { color: var(--accent); }

.docs-toc { position: sticky; top: 14px; max-height: calc(100vh - 28px); overflow-y: auto; padding: 4px 0 4px 14px; border-left: 1px solid var(--line); }
.docs-toc-title { font-size: 11px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.05em; color: var(--faint); margin: 0 0 8px; }
.docs-toc ul { list-style: none; margin: 0; padding: 0; display: grid; gap: 5px; }
.docs-toc a { display: block; font-size: 12px; line-height: 1.42; color: var(--muted); text-decoration: none; padding: 2px 0; }
.docs-toc a:hover { color: var(--text); }
.docs-toc a.toc-l3 { padding-left: 11px; font-size: 11.5px; }
.docs-toc a.active { color: var(--accent); font-weight: 600; }
.docs-toc-top { margin-top: 10px; padding-top: 8px; border-top: 1px solid var(--line); font-size: 11.5px; color: var(--faint); }

.md-prose { font-size: 14.5px; line-height: 1.72; color: var(--text); overflow-wrap: break-word; }
.md-prose > p, .md-prose > ul, .md-prose > ol, .md-prose > blockquote, .md-prose > .doc-callout { max-width: 78ch; }
.md-prose > :first-child { margin-top: 0; }
.md-prose h1 { font-size: 26px; font-weight: 650; letter-spacing: -0.02em; line-height: 1.25; margin: 0 0 18px; padding-bottom: 12px; border-bottom: 1px solid var(--line); }
.md-prose h2 { font-size: 19px; font-weight: 600; letter-spacing: -0.015em; line-height: 1.3; margin: 36px 0 14px; padding-bottom: 7px; border-bottom: 1px solid var(--line); scroll-margin-top: 18px; }
.md-prose h3 { font-size: 15.5px; font-weight: 600; line-height: 1.35; margin: 26px 0 10px; scroll-margin-top: 18px; }
.md-prose h4, .md-prose h5, .md-prose h6 { font-size: 14px; font-weight: 600; margin: 20px 0 8px; padding-left: 10px; border-left: 2px solid var(--line2); scroll-margin-top: 18px; }
.md-prose .doc-anchor { display: block; height: 0; scroll-margin-top: 18px; }
.md-prose .h-anchor { opacity: 0; margin-left: 6px; font-weight: 400; color: var(--faint); text-decoration: none; }
.md-prose h2:hover .h-anchor, .md-prose h3:hover .h-anchor, .md-prose h4:hover .h-anchor, .md-prose .h-anchor:focus { opacity: 1; color: var(--accent); }
.md-prose p { margin: 0 0 14px; }
.md-prose ul, .md-prose ol { margin: 0 0 16px; padding-left: 26px; }
.md-prose li { margin: 8px 0; line-height: 1.68; padding-left: 2px; }
.md-prose li > p { margin: 0 0 8px; }
.md-prose li > p:last-child { margin-bottom: 0; }
.md-prose li > ul, .md-prose li > ol { margin: 8px 0 6px; }
.md-prose li > .code-box { margin: 10px 0 12px; }
.md-prose ol > li::marker { color: var(--accent); font-weight: 600; }
.md-prose ul > li::marker { color: var(--faint); }
.md-prose li.task-item { list-style: none; margin-left: -20px; }
.md-prose li.task-item input[type="checkbox"] { margin: 0 7px 0 0; accent-color: var(--accent); vertical-align: middle; }
.md-prose hr { border: none; border-top: 1px solid var(--line); margin: 26px 0; }
.md-prose blockquote { margin: 14px 0 16px; padding: 8px 16px; border-left: 3px solid var(--line2); background: var(--side); color: var(--muted); border-radius: 0 var(--radius-sm) var(--radius-sm) 0; }
.md-prose blockquote > :last-child { margin-bottom: 0; }
.md-prose .doc-callout, .md-prose p.doc-p-note, .md-prose p.doc-p-tip, .md-prose p.doc-p-warn {
  margin: 14px 0 16px; padding: 10px 15px; border-left: 3px solid var(--accent);
  background: var(--surface); border-radius: 0 var(--radius-sm) var(--radius-sm) 0;
}
.md-prose .doc-callout > :last-child { margin-bottom: 0; }
.md-prose .doc-callout-title { font-size: 11.5px; font-weight: 600; text-transform: uppercase; letter-spacing: 0.04em; margin-bottom: 4px; color: var(--text); }
.md-prose .doc-callout-note, .md-prose p.doc-p-note { border-left-color: var(--syn-type); background: color-mix(in srgb, var(--syn-type) 7%, var(--surface)); }
.md-prose .doc-callout-tip, .md-prose p.doc-p-tip { border-left-color: var(--ok); background: var(--ok-bg); }
.md-prose .doc-callout-warning, .md-prose .doc-callout-important, .md-prose p.doc-p-warn { border-left-color: var(--warn); background: var(--warn-bg); }
.md-prose .doc-callout-caution { border-left-color: var(--fail); background: var(--fail-bg); }

.md-prose code { font-size: 12.5px; padding: 1.5px 6px; }
.md-prose code.ic-cmd { color: var(--syn-flag); background: color-mix(in srgb, var(--syn-flag) 9%, var(--surface)); border-color: color-mix(in srgb, var(--syn-flag) 24%, var(--line)); }
.md-prose code.ic-api { color: var(--syn-fn); background: color-mix(in srgb, var(--syn-fn) 8%, var(--surface)); border-color: color-mix(in srgb, var(--syn-fn) 22%, var(--line)); }
.md-prose code.ic-path { color: var(--syn-type); background: color-mix(in srgb, var(--syn-type) 8%, var(--surface)); border-color: color-mix(in srgb, var(--syn-type) 22%, var(--line)); }
.md-prose code.ic-ini { color: var(--syn-str); background: color-mix(in srgb, var(--syn-str) 8%, var(--surface)); border-color: color-mix(in srgb, var(--syn-str) 22%, var(--line)); }
.md-prose code.ic-num { color: var(--syn-num); background: color-mix(in srgb, var(--syn-num) 8%, var(--surface)); border-color: color-mix(in srgb, var(--syn-num) 22%, var(--line)); }

.md-prose .code-box { margin: 14px 0 18px; }
.code-box[data-lang="cli"] .lang-pill { color: var(--syn-flag); border-color: color-mix(in srgb, var(--syn-flag) 30%, var(--line2)); }
.code-box[data-lang="lua"] .lang-pill { color: var(--syn-fn); border-color: color-mix(in srgb, var(--syn-fn) 30%, var(--line2)); }
.code-box[data-lang="cpp"] .lang-pill, .code-box[data-lang="cmake"] .lang-pill { color: var(--syn-type); border-color: color-mix(in srgb, var(--syn-type) 30%, var(--line2)); }
.code-box[data-lang="json"] .lang-pill, .code-box[data-lang="ini"] .lang-pill { color: var(--syn-str); border-color: color-mix(in srgb, var(--syn-str) 30%, var(--line2)); }

.md-prose .tbl-wrap { margin: 16px 0 22px; overflow-x: auto; }
.md-prose table { width: 100%; border-collapse: collapse; font-size: 13.5px; }
.md-prose th { padding: 10px 14px; white-space: nowrap; }
.md-prose td { padding: 10px 14px; line-height: 1.58; min-width: 90px; overflow-wrap: break-word; }
.md-prose td:first-child { min-width: 130px; }
.md-prose tbody tr:nth-child(even) td { background: color-mix(in srgb, var(--side) 55%, transparent); }
.md-prose tbody tr:hover td { background: var(--sel); }
.md-prose .doc-fig { margin: 16px 0 20px; }
.md-prose .doc-fig img, .md-prose .doc-img { max-width: 100%; height: auto; border: 1px solid var(--line); border-radius: var(--radius); display: block; }
.md-prose .doc-fig figcaption { font-size: 12px; color: var(--muted); margin-top: 7px; }

.docs-pager { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 12px; margin-top: 30px; padding-top: 18px; border-top: 1px solid var(--line); }
.docs-pager-btn { display: block; border: 1px solid var(--line); border-radius: var(--radius); padding: 11px 14px; text-decoration: none; background: var(--side); }
.docs-pager-btn:hover { border-color: var(--line2); background: var(--sel); }
.docs-pager-btn.next { text-align: right; }
.docs-pager-lbl { font-size: 11px; text-transform: uppercase; letter-spacing: 0.04em; color: var(--faint); }
.docs-pager-name { font-size: 13px; font-weight: 600; color: var(--text); margin-top: 2px; }

@media (max-width: 1200px) {
  .docs-layout { grid-template-columns: 244px minmax(0, 1fr); gap: 22px; }
  .docs-toc { display: none; }
  .docs-toc-inline { display: block; }
}
@media (max-width: 920px) {
  .docs-layout { grid-template-columns: 1fr; gap: 14px; }
  .docs-side { position: static; max-height: none; }
  .docs-mobile-toggle { display: inline-flex; }
  .docs-nav-list { display: none; margin-top: 8px; }
  .docs-nav-list.is-open { display: block; }
  .docs-article { padding: 20px 18px; }
  .docs-pager { grid-template-columns: 1fr; }
}

/* Feature Requests */
.fr-stack { display: grid; gap: 12px; }
.fr-chips { display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 12px; }
.fr-card { display: flex; align-items: flex-start; gap: 14px; background: var(--bg); border: 1px solid var(--line); border-radius: var(--radius); padding: 14px 16px; }
.fr-vote-btn {
  flex: 0 0 58px; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px;
  padding: 8px 6px; border: 1px solid var(--line2); border-radius: var(--radius); background: var(--side); color: var(--text);
  cursor: pointer; font-variant-numeric: tabular-nums;
}
.fr-vote-btn:hover:not(:disabled) { background: var(--sel); border-color: var(--accent); }
.fr-vote-btn[aria-pressed="true"] {
  background: color-mix(in srgb, var(--accent) 12%, var(--bg));
  border-color: color-mix(in srgb, var(--accent) 45%, var(--line));
  color: var(--accent);
}
.fr-vote-btn:disabled { opacity: 0.68; cursor: not-allowed; }
.fr-vote-arrow { font-size: 11px; line-height: 1; }
.fr-vote-cnt { font-size: 15px; font-weight: 600; line-height: 1.2; }
.fr-vote-lbl { font-size: 11px; opacity: 0.85; line-height: 1.1; }
.fr-card-body { flex: 1 1 auto; min-width: 0; }
.fr-card-meta { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin-bottom: 6px; }
.fr-mod-pill {
  display: inline-flex; align-items: center; font-size: 11.5px; font-weight: 500;
  padding: 2px 7px; border-radius: var(--radius-sm); border: 1px solid var(--line);
  background: var(--side); color: var(--text); cursor: pointer;
}
.fr-mod-pill:hover { border-color: var(--accent); color: var(--accent); }
.fr-nexus-link { margin-left: auto; font-size: 12px; color: var(--muted); }
.fr-title { margin: 0 0 4px; font-size: 15px; font-weight: 600; line-height: 1.35; overflow-wrap: anywhere; }
.fr-desc { margin: 0; font-size: 13.5px; color: var(--muted); line-height: 1.52; white-space: pre-wrap; overflow-wrap: anywhere; }
.fr-byline { margin-top: 8px; font-size: 12px; color: var(--muted); display: flex; flex-wrap: wrap; gap: 6px; align-items: center; }
.fr-note-box {
  margin-top: 10px; padding: 8px 11px; border-radius: var(--radius-sm);
  border: 1px solid var(--line); background: var(--side); font-size: 12.5px; color: var(--text);
}
.fr-admin-bar {
  margin-top: 12px; padding-top: 10px; border-top: 1px solid var(--line);
  display: flex; flex-wrap: wrap; align-items: center; gap: 8px;
}
.fr-admin-bar input[type="text"] { flex: 1 1 200px; min-width: 180px; }
.fr-btn-ok { background: var(--ok); border-color: var(--ok); color: #FFFFFF; }
.fr-btn-ok:hover { opacity: 0.92; background: var(--ok); border-color: var(--ok); color: #FFFFFF; }
.fr-btn-danger { border-color: color-mix(in srgb, var(--fail) 45%, var(--line)); color: var(--fail); }
.fr-btn-danger:hover { background: var(--fail-bg); border-color: var(--fail); color: var(--fail); }
.fr-foot-bar { margin-top: 16px; display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; font-size: 12px; color: var(--muted); }
.fr-modal-backdrop {
  position: fixed; inset: 0; z-index: 60; background: rgba(0, 0, 0, 0.56);
  display: flex; align-items: center; justify-content: center; padding: 14px;
}
.fr-modal-backdrop[hidden] { display: none !important; }
.fr-modal {
  width: 100%; max-width: 540px; max-height: 92vh; overflow-y: auto;
  background: var(--bg); border: 1px solid var(--line2); border-radius: var(--radius);
  box-shadow: 0 18px 42px rgba(0, 0, 0, 0.35);
}
.fr-modal-head {
  display: flex; align-items: flex-start; justify-content: space-between; gap: 10px;
  padding: 13px 16px; background: var(--side); border-bottom: 1px solid var(--line);
}
.fr-modal-head h2 { margin: 0; font-size: 15px; font-weight: 600; }
.fr-modal-body { padding: 16px; display: grid; gap: 12px; }
.fr-field-head { display: flex; align-items: center; justify-content: space-between; gap: 8px; }
.fr-count { font-size: 11.5px; color: var(--muted); font-variant-numeric: tabular-nums; }
.fr-turnstile-wrap { padding: 10px 12px; border: 1px solid var(--line); border-radius: var(--radius); background: var(--side); min-height: 70px; }
.fr-toast {
  position: fixed; bottom: 16px; right: 16px; z-index: 70; max-width: 380px;
  padding: 10px 14px; border-radius: var(--radius); border: 1px solid var(--line2);
  background: var(--bg); color: var(--text); font-size: 12.5px;
  box-shadow: 0 8px 24px rgba(0, 0, 0, 0.25);
}
@media (max-width: 640px) {
  .fr-card { flex-direction: column; gap: 10px; padding: 12px; }
  .fr-vote-btn { flex: none; width: 100%; flex-direction: row; justify-content: center; gap: 8px; padding: 6px 10px; }
  .fr-nexus-link { margin-left: 0; }
}

/* Footer */
.footer { margin-top: 32px; padding-top: 14px; border-top: 1px solid var(--line); display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 10px; font-size: 12.5px; color: var(--muted); }
.footer-links { display: flex; flex-wrap: wrap; gap: 14px; align-items: center; }
"""


COMMON_JS = """\
(function () {
  var KEY = "cdal-hub-theme";
  var root = document.documentElement;
  try {
    var saved = localStorage.getItem(KEY);
    if (saved === "light" || saved === "dark") root.setAttribute("data-theme", saved);
  } catch (_) {}

  function escHtml(s) {
    return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
  }

  function wrap(cls, text) {
    return '<span class="tok-' + cls + '">' + escHtml(text) + '</span>';
  }

  var KW_LUA = /^(?:local|function|end|if|then|else|elseif|for|in|while|do|repeat|until|return|break|and|or|not|true|false|nil)$/;
  var NS_LUA = /^(?:bsx|game|cdal|rule|pack|config|mem|json|handle|math|string|table)$/;
  var KW_CPP = /^(?:auto|break|case|class|const|constexpr|continue|default|delete|do|else|enum|explicit|extern|false|for|if|inline|namespace|new|noexcept|nullptr|operator|override|private|protected|public|return|sizeof|static|static_assert|struct|switch|template|this|true|typedef|typename|using|virtual|volatile|while)$/;
  var TY_CPP = /^(?:void|bool|char|short|int|long|float|double|unsigned|signed|uint8_t|uint16_t|uint32_t|uint64_t|int8_t|int16_t|int32_t|int64_t|size_t|uintptr_t|std|cdal|bsx|HWND|HMODULE|DWORD|BOOL|HANDLE)$/;
  var TY_SIG = /^(?:string|integer|number|boolean|table|any|nil|lightuserdata|fun)$/;
  var KW_CMAKE = /^(?:add_library|target_link_libraries|target_compile_features|target_include_directories|set|find_package|cmake_minimum_required|project|if|endif|SHARED|PRIVATE|PUBLIC|INTERFACE|cxx_std_17|cxx_std_23)$/;
  var CMD_CLI = /^(?:python|python3|cdal|cdal-studio|bsx-lua-run|cmake|ctest|cargo|npm|git|cd|cl|set|mkdir|copy|powershell|Get-FileHash|Update)$/;

  var RULES = {
    lua: /(--\\[\\[[\\s\\S]*?\\]\\]|--[^\\n]*)|("(?:\\\\.|[^"\\\\])*"|'(?:\\\\.|[^'\\\\])*')|\\b(0x[0-9a-fA-F]+|\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?)\\b|([.:])([A-Za-z_][A-Za-z0-9_]*)(?=\\s*\\()|([.:])([A-Za-z_][A-Za-z0-9_]*)|\\b([A-Za-z_][A-Za-z0-9_]*)\\b(\\s*\\()?|==|~=|<=|>=|\\.\\.\\.?|[=+\\-*/%<>#]/g,
    cpp: /(\\/\\/[^\\n]*|\\/\\*[\\s\\S]*?\\*\\/)|(^\\s*#[A-Za-z_][A-Za-z0-9_]*)|("(?:\\\\.|[^"\\\\])*"|'(?:\\\\.|[^'\\\\])*'|<[^\\s>\\n]+\\.[A-Za-z0-9_+]+>)|\\b(0x[0-9a-fA-F]+[uUlL]*|\\d+(?:\\.\\d+)?[fFuUlL]*)\\b|\\b([A-Za-z_][A-Za-z0-9_]*)\\b(\\s*\\()?|::|->|&&|\\|\\||==|!=|<=|>=|[=+\\-*/%<>!&|^~]/gm,
    cmake: /(#[^\\n]*)|("(?:\\\\.|[^"\\\\])*")|(\\${[^}]+})|\\b([A-Za-z_][A-Za-z0-9_]*)\\b(\\s*\\()?/g,
    json: /("(?:\\\\.|[^"\\\\])*")(\\s*:)|("(?:\\\\.|[^"\\\\])*")|\\b(true|false|null)\\b|(-?\\b\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?\\b)|([{}\\[\\]:,])/g,
    ini: /^([ \\t]*[;#][^\\n]*)|^(\\[[^\\]\\n]+\\])|^([ \\t]*[A-Za-z0-9_.\\-/\\\\]+)(?=[ \\t]*=)|("(?:\\\\.|[^"\\\\])*")|\\b(true|false|on|off|0x[0-9a-fA-F]+|\\d+(?:\\.\\d+)?)\\b|(=)/gm,
    cli: /(#[^\\n]*)|("(?:\\\\.|[^"\\\\])*"|'(?:\\\\.|[^'\\\\])*')|(\\$(?:env:)?[A-Za-z_][A-Za-z0-9_:]*)|((?:^|\\s)--?[A-Za-z0-9_-]+)|\\b([A-Za-z0-9_.-]+)(?=[ \\t]|$)|([;|>&])/gm,
    log: /(\\[[^\\]\\n]+\\])|\\b(0x[0-9a-fA-F]+)\\b|\\b(PASS|ready|ok|on|loaded)\\b|\\b(FAIL|off|error|warning|refused|unavailable)\\b/g,
    sig: /("(?:\\\\.|[^"\\\\])*"|'(?:\\\\.|[^'\\\\])*')|([.:])([A-Za-z_][A-Za-z0-9_]*)(?=\\s*\\()|([.:])([A-Za-z_][A-Za-z0-9_]*)|\\b(Bsx[A-Za-z0-9_]*|[A-Za-z_][A-Za-z0-9_]*)\\b(\\s*\\()?|->|\\||\\?/g
  };

  function highlightTree(src) {
    return src.split("\\n").map(function (ln) {
      var m = /^([ \\t]*)(.*?)(?:([ \\t]{2,})(.+))?$/.exec(ln);
      if (!m) return escHtml(ln);
      var ind = escHtml(m[1] || ""), item = m[2] || "", gap = escHtml(m[3] || ""), desc = m[4] || "";
      var cls = /\\/$/.test(item) ? "type" : "prop";
      return ind + wrap(cls, item) + (desc ? gap + wrap("cmt", desc) : "");
    }).join("\\n");
  }

  window.cdalHighlight = function (code, lang) {
    var src = String(code == null ? "" : code);
    var key = (lang || "txt").toLowerCase();
    if (key === "c" || key === "h" || key === "hpp") key = "cpp";
    if (key === "sh" || key === "bash" || key === "pwsh" || key === "powershell") key = "cli";
    if (key === "tree") return highlightTree(src);
    var rx = RULES[key];
    if (!rx) return escHtml(src);
    rx.lastIndex = 0;
    var out = [], pos = 0, m;
    while ((m = rx.exec(src)) !== null) {
      if (m[0].length === 0) { rx.lastIndex++; continue; }
      if (m.index > pos) out.push(escHtml(src.slice(pos, m.index)));
      pos = rx.lastIndex;

      if (key === "lua") {
        if (m[1]) out.push(wrap("cmt", m[1]));
        else if (m[2]) out.push(wrap("str", m[2]));
        else if (m[3]) out.push(wrap("num", m[3]));
        else if (m[4]) out.push(wrap("punc", m[4]) + wrap("fn", m[5]));
        else if (m[6]) out.push(wrap("punc", m[6]) + wrap("prop", m[7]));
        else if (m[8]) {
          var id = m[8], paren = m[9] || "";
          if (KW_LUA.test(id)) out.push(wrap("kw", id) + escHtml(paren));
          else if (paren) out.push(wrap("fn", id) + escHtml(paren));
          else if (NS_LUA.test(id)) out.push(wrap("type", id));
          else out.push(escHtml(id));
        } else out.push(wrap("op", m[0]));
      } else if (key === "cpp") {
        if (m[1]) out.push(wrap("cmt", m[1]));
        else if (m[2]) out.push(wrap("kw", m[2]));
        else if (m[3]) out.push(wrap("str", m[3]));
        else if (m[4]) out.push(wrap("num", m[4]));
        else if (m[5]) {
          var cid = m[5], cparen = m[6] || "";
          if (KW_CPP.test(cid)) out.push(wrap("kw", cid) + escHtml(cparen));
          else if (TY_CPP.test(cid)) out.push(wrap("type", cid) + escHtml(cparen));
          else if (cparen) out.push(wrap("fn", cid) + escHtml(cparen));
          else if (/^[A-Z][A-Za-z0-9_]*$/.test(cid)) out.push(wrap("type", cid));
          else out.push(escHtml(cid));
        } else out.push(wrap("op", m[0]));
      } else if (key === "json") {
        if (m[1]) out.push(wrap("key", m[1]) + wrap("punc", m[2]));
        else if (m[3]) out.push(wrap("str", m[3]));
        else if (m[4]) out.push(wrap("kw", m[4]));
        else if (m[5]) out.push(wrap("num", m[5]));
        else out.push(wrap("punc", m[0]));
      } else if (key === "ini") {
        if (m[1]) out.push(wrap("cmt", m[1]));
        else if (m[2]) out.push(wrap("sec", m[2]));
        else if (m[3]) out.push(wrap("key", m[3]));
        else if (m[4]) out.push(wrap("str", m[4]));
        else if (m[5]) out.push(/^[0-9]/.test(m[5]) ? wrap("num", m[5]) : wrap("kw", m[5]));
        else out.push(wrap("op", m[0]));
      } else if (key === "cli") {
        if (m[1]) out.push(wrap("cmt", m[1]));
        else if (m[2]) out.push(wrap("str", m[2]));
        else if (m[3]) out.push(wrap("prop", m[3]));
        else if (m[4]) {
          var lead = m[4].match(/^\\s*/)[0];
          out.push(escHtml(lead) + wrap("flag", m[4].slice(lead.length)));
        } else if (m[5]) {
          out.push(CMD_CLI.test(m[5]) ? wrap("fn", m[5]) : escHtml(m[5]));
        } else out.push(wrap("op", m[0]));
      } else if (key === "cmake") {
        if (m[1]) out.push(wrap("cmt", m[1]));
        else if (m[2]) out.push(wrap("str", m[2]));
        else if (m[3]) out.push(wrap("prop", m[3]));
        else if (m[4]) {
          var cmk = m[4], cmp = m[5] || "";
          if (KW_CMAKE.test(cmk)) out.push(wrap(cmp ? "fn" : "kw", cmk) + escHtml(cmp));
          else if (cmp) out.push(wrap("fn", cmk) + escHtml(cmp));
          else out.push(escHtml(cmk));
        }
      } else if (key === "log") {
        if (m[1]) out.push(wrap("fn", m[1]));
        else if (m[2]) out.push(wrap("num", m[2]));
        else if (m[3]) out.push(wrap("str", m[3]));
        else if (m[4]) out.push(wrap("kw", m[4]));
      } else if (key === "sig") {
        if (m[1]) out.push(wrap("str", m[1]));
        else if (m[2]) out.push(wrap("punc", m[2]) + wrap("fn", m[3]));
        else if (m[4]) out.push(wrap("punc", m[4]) + wrap("prop", m[5]));
        else if (m[6]) {
          var sid = m[6], sp = m[7] || "";
          if (sp) out.push(wrap("fn", sid) + escHtml(sp));
          else if (/^Bsx/.test(sid) || TY_SIG.test(sid) || NS_LUA.test(sid)) out.push(wrap("type", sid));
          else out.push(escHtml(sid));
        } else out.push(wrap("op", m[0]));
      }
    }
    if (pos < src.length) out.push(escHtml(src.slice(pos)));
    return out.join("");
  };

  window.cdalHighlightAll = function (scope) {
    (scope || document).querySelectorAll("pre[data-lang], code[data-lang]").forEach(function (el) {
      if (el.getAttribute("data-hl") === "1") return;
      el.setAttribute("data-hl", "1");
      el.innerHTML = window.cdalHighlight(el.textContent, el.getAttribute("data-lang"));
    });
  };

  window.cdalCopyText = function (btn, text) {
    var done = function () {
      var prev = btn.textContent;
      btn.textContent = "Copied";
      setTimeout(function () { btn.textContent = prev; }, 1200);
    };
    if (navigator.clipboard && navigator.clipboard.writeText) {
      navigator.clipboard.writeText(text).then(done, function () {});
    } else {
      var ta = document.createElement("textarea");
      ta.value = text;
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      try { document.execCommand("copy"); done(); } catch (_) {}
      document.body.removeChild(ta);
    }
  };

  window.addEventListener("DOMContentLoaded", function () {
    window.cdalHighlightAll(document);
    var themeBtn = document.getElementById("theme-toggle");
    var syncLabel = function () {
      if (!themeBtn) return;
      var cur = root.getAttribute("data-theme");
      if (!cur) {
        cur = window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
      }
      themeBtn.textContent = cur === "dark" ? "Theme: Dark" : "Theme: Light";
    };
    syncLabel();
    if (themeBtn) {
      themeBtn.addEventListener("click", function () {
        var cur = root.getAttribute("data-theme");
        if (!cur) {
          cur = window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
        }
        var next = cur === "dark" ? "light" : "dark";
        root.setAttribute("data-theme", next);
        try { localStorage.setItem(KEY, next); } catch (_) {}
        syncLabel();
      });
    }
  });
})();
"""


_MDASH_RE = re.compile("(?: \u2014 |\u2014|&" "mdash;|&#" "8212;|&#x" "2014;)", re.IGNORECASE)


def strip_em_dash(value):
    """Replace em-dashes and HTML em-dash entities in strings recursively."""
    if isinstance(value, str):
        if "\u2014" not in value and "&" not in value.lower():
            return value
        return _MDASH_RE.sub(lambda m: ": " if m.group(0) == " \u2014 " else "-", value)
    if isinstance(value, list):
        return [strip_em_dash(item) for item in value]
    if isinstance(value, dict):
        return {k: strip_em_dash(val) for k, val in value.items()}
    return value


def _read_versions(root: Path) -> tuple[str, str]:
    cdal_ver, bsx_ver = "0.9.2", "0.7.2"
    cmake = root / "CMakeLists.txt"
    if cmake.is_file():
        m = re.search(r"project\s*\(\s*CDAL\s+VERSION\s+([0-9]+(?:\.[0-9]+)+)", cmake.read_text(encoding="utf-8"))
        if m:
            cdal_ver = m.group(1)
    loader = root / "bsx" / "src" / "loader.hpp"
    if loader.is_file():
        m = re.search(r'#define\s+BSX_VERSION_STRING\s+"([^"]+)"', loader.read_text(encoding="utf-8"))
        if m:
            bsx_ver = m.group(1)
    return cdal_ver, bsx_ver


def _read_marks(root: Path) -> tuple[str, str]:
    assets = root / "studio" / "app" / "src" / "assets"
    light = assets / "mark.svg"
    dark = assets / "mark-dark.svg"
    return (
        light.read_text(encoding="utf-8").strip() if light.is_file() else _FALLBACK_MARK,
        dark.read_text(encoding="utf-8").strip() if dark.is_file() else _FALLBACK_MARK,
    )


def _mod_counts(m: dict, newest_build_id: str) -> tuple[int, int]:
    """Return (feature_count, unique_or_declared_id_count) from either site row or raw catalog shape."""
    bstat = (m.get("builds") or {}).get(newest_build_id) or {}
    feat_total = (bstat.get("features") or {}).get("total")
    id_total = (bstat.get("ids") or {}).get("total")
    if feat_total is None:
        feat_total = len(m.get("features", []))
    if id_total is None:
        id_total = len({i for f in m.get("features", []) for i in f.get("ids", [])})
    return int(feat_total), int(id_total)


def _shell_page(
    active: str,
    title: str,
    subtitle: str,
    stats: dict,
    body_html: str,
    *,
    marks: tuple[str, str],
    discord_url: str,
    support_url: str,
    asset_versions: dict[str, str] | None = None,
    extra_scripts: list[str] | None = None,
) -> str:
    nav_links = []
    for href, label in PAGES:
        aria = ' aria-current="page"' if href == active else ""
        nav_links.append(f'<a href="{href}"{aria}>{escape(label)}</a>')
    nav_html = (
        "".join(nav_links)
        + '<span class="spacer"></span>'
        + f'<a class="ext-link" href="{REPO_URL}" target="_blank" rel="noopener">GitHub</a>'
        + f'<a class="ext-link" href="{escape(support_url)}" target="_blank" rel="noopener">'
        + '<span class="heart">&#9829;</span>Support on Ko-fi</a>'
    )

    scripts_html = f'<script src="{escape(_asset_url("common.js", asset_versions))}"></script>'
    if extra_scripts:
        scripts_html += "".join(f"\n{s}" for s in extra_scripts)

    mark_light, mark_dark = marks
    build_pill = (
        f'Game <b>{escape(stats["game_version"])}</b> (<code>{escape(stats["newest_build"])}</code>)'
        if stats["newest_build"]
        else "No builds yet"
    )
    updated_note = (
        f' &middot; Data updated <time datetime="{escape(stats["patch_date"])}">{escape(stats["patch_date"])}</time>'
        if stats["patch_date"]
        else ""
    )

    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="robots" content="noindex,nofollow">
<title>{escape(title)} - CDAL &amp; BSX Hub</title>
<link rel="stylesheet" href="{escape(_asset_url("site.css", asset_versions))}">
</head>
<body>
<div class="shell">
  <header class="topbar">
    <a class="brand" href="index.html">
      <span class="brand-mark mark-light">{mark_light}</span>
      <span class="brand-mark mark-dark">{mark_dark}</span>
      <span>
        <div class="brand-title">CDAL &middot; BSX &middot; BSX Lua</div>
        <div class="brand-sub">{escape(subtitle)}</div>
      </span>
    </a>
    <div class="top-actions">
      <span class="pill-stat num">{build_pill}</span>
      <span class="pill-stat num">CDAL IDs <b>{stats["found_ids"]:,} / {stats["total_ids"]:,}</b></span>
      <span class="pill-stat num">Lua API <b>{stats["lua_funcs"]}</b> fn &middot; <b>{stats["lua_events"]}</b> ev</span>
      <button type="button" id="theme-toggle">Theme</button>
    </div>
  </header>

  <nav class="tabs" aria-label="Primary navigation">
    {nav_html}
  </nav>

  <main>
    {body_html}
  </main>

  <footer class="footer">
    <div>CDAL {escape(stats["cdal_ver"])} &middot; BSX {escape(stats["bsx_ver"])} &middot; Crimson Desert Address Library &amp; Script Extender{updated_note}</div>
    <div class="footer-links">
      <a href="docs.html">Docs</a>
      <a href="{REPO_URL}" target="_blank" rel="noopener">GitHub</a>
      <a href="{RELEASES_URL}" target="_blank" rel="noopener">Releases</a>
      <a href="{escape(discord_url)}" target="_blank" rel="noopener">Discord</a>
      <a href="mods.html">Enroll a mod</a>
    </div>
  </footer>
</div>
{scripts_html}
</body>
</html>
"""


def _repairs_notice(latest_game: dict | None, patch: dict | None) -> str:
    """While the newest build's first data is live and its repairs are not done (latest_game.repairs_in_progress):
    how many IDs are ready and how many are still being checked. The texts are the status page's English ones
    (site_locales/en.json: repairs_title, repairs_body, repairs_body_open)."""
    if not latest_game or latest_game.get("cdal_update_pending") or not latest_game.get("repairs_in_progress") \
            or not patch:
        return ""
    from . import i18n

    texts = i18n.load(Path(__file__).resolve().parent / "site_locales", i18n.SOURCE)
    ids, n = patch["ids"], int(patch.get("tier0_under_review") or 0)
    num = lambda x: f"{int(x):,}"  # noqa: E731
    title = i18n.fill(escape(texts["repairs_title"]), version=f'<strong>{escape(patch["build"])}</strong>')
    body = (i18n.fill(escape(texts["repairs_body"]), found=num(ids["found"]), total=num(ids["total"]), under_review=num(n))
            if n else i18n.fill(escape(texts["repairs_body_open"]), found=num(ids["found"]), total=num(ids["total"])))
    return (f'\n  <div class="notice warn" id="repairs-in-progress"><div><div>{title}</div>'
            f'<div class="muted">{body}</div></div><span class="badge warn">Repairs in Progress</span></div>')


def _background_notice(latest_game: dict | None, patch: dict | None) -> str:
    """A quiet notice while IDs outside Tier 0 are still under review on the newest build
    (patch.background_under_review): no badge and no warning colour, since no mod that depends on them is listed.
    The text is the status page's English one (site_locales/en.json: background_note)."""
    if not latest_game or latest_game.get("cdal_update_pending") or not patch:
        return ""
    n = int(patch.get("background_under_review") or 0)
    if n <= 0:
        return ""
    from . import i18n

    texts = i18n.load(Path(__file__).resolve().parent / "site_locales", i18n.SOURCE)
    body = i18n.fill(escape(texts["background_note"]), n=f"{n:,}")
    return f'\n  <div class="notice" id="background-repairs"><div class="muted">{body}</div></div>'


def _ids_breakdown(stats: dict) -> str:
    """The KPI card's line under found / total shows how many IDs the game replaced or removed, how many
    are deliberately held, and how many CDAL catalogs across all builds. The text
    is the status page's English one (site_locales/en.json: ids_breakdown, ids_part_gone, ids_part_held)."""
    ids = stats.get("newest_ids") or {}
    if not ids.get("gone") and not ids.get("held"):
        return ""
    from . import i18n

    texts = i18n.load(Path(__file__).resolve().parent / "site_locales", i18n.SOURCE)
    parts = [i18n.fill(escape(texts[key]), n=f"{int(ids[k]):,}")
             for k, key in (("gone", "ids_part_gone"), ("held", "ids_part_held")) if ids.get(k)]
    body = i18n.fill(escape(texts["ids_breakdown"]), parts=" &middot; ".join(parts),
                     version=escape(stats["game_version"] or stats["newest_build"]),
                     cataloged=f'{stats["cataloged_ids"]:,}')
    return f'\n      <div class="kpi-sub" id="ids-breakdown">{body}</div>'


_PREVIEW_MOD_META = {
    "broken": (0, "fail", "Broken"),
    "partly": (1, "warn", "Partial"),
    "ok": (2, "ok", "Working"),
}


def _progress_details(
    ver: str,
    progress: dict | None,
    enrolled: list[dict] | None = None,
    *,
    link_mods: bool = True,
) -> str:
    """Render compact Wave 1 ID progress and enrolled-mod count summary (per-mod preview lives in mods.html)."""
    if not isinstance(progress, dict) or progress.get("stage") not in ("initial", "analyzed"):
        return ""
    stage = progress["stage"]
    resolved = int(progress.get("resolved") or 0)
    total = int(progress.get("total") or 0)
    quarantined = int(progress.get("quarantined") or 0)
    if stage == "analyzed":
        stats_parts = [f"<span><strong>{resolved:,}</strong> / {total:,} IDs resolved</span>"]
        if quarantined > 0:
            stats_parts.append(f"<span><strong>{quarantined:,}</strong> quarantined and being repaired</span>")
        else:
            stats_parts.append("<span><strong>0</strong> quarantined</span>")
    else:
        remaining = max(0, total - resolved)
        stats_parts = [f"<span>Initial Wave 1 scan: <strong>{resolved:,}</strong> / {total:,} IDs resolved</span>"]
        if remaining > 0:
            stats_parts.append(f"<span><strong>{remaining:,}</strong> not yet resolved (audit &amp; repairs running)</span>")
    out = [f'<div class="progress-stats" id="wave1-progress">{" &middot; ".join(stats_parts)}</div>']
    mod_states = progress.get("mods")
    if isinstance(mod_states, dict) and mod_states:
        allowed = ({m["key"] for m in enrolled if isinstance(m, dict) and m.get("key")}
                   if enrolled is not None else None)
        counts = {"ok": 0, "partly": 0, "broken": 0}
        for key, st in mod_states.items():
            if st in counts and (allowed is None or key in allowed):
                counts[st] += 1
        if sum(counts.values()) > 0:
            link = ' &middot; <a href="mods.html">See enrolled mods preview &rarr;</a>' if link_mods else ""
            out.append(
                f'<div class="kpi-sub" id="wave1-mods">'
                f'Enrolled mods on <strong>{ver}</strong> (preliminary): '
                f'<strong>{counts["ok"]}</strong> working &middot; '
                f'<strong>{counts["partly"]}</strong> partial &middot; '
                f'<strong>{counts["broken"]}</strong> broken{link}'
                f'</div>'
            )
    return "".join(out)


def _pending_notice(
    latest_game: dict | None,
    patch: dict | None = None,
    enrolled: list[dict] | None = None,
    *,
    link_mods: bool = True,
) -> str:
    if latest_game and not latest_game.get("cdal_update_pending") and latest_game.get("repairs_in_progress"):
        return _repairs_notice(latest_game, patch) + _background_notice(latest_game, patch)
    if not latest_game or not latest_game.get("cdal_update_pending"):
        return _background_notice(latest_game, patch)
    ver = escape(latest_game.get("version") or "")
    pd = latest_game.get("patch_day")
    details = _progress_details(ver, latest_game.get("progress"), enrolled, link_mods=link_mods)
    if pd in ("running", "failed"):
        cls = "notice warn"
        badge = '<span class="badge warn">Updating Now</span>'
        msg = f"CDAL update in progress for game version <strong>{ver}</strong>."
        if details:
            return (f'\n  <div class="{cls} notice-stack" id="pending-update">'
                    f'<div class="notice-head"><div>{msg}</div>{badge}</div>{details}</div>')
        return f'\n  <div class="{cls}" id="pending-update"><div>{msg}</div>{badge}</div>'
    if pd == "finished":
        cls = "notice warn"
        badge = '<span class="badge warn">Ready to Merge</span>'
        msg = f"CDAL update for game version <strong>{ver}</strong> completed checks and is awaiting merge."
        if details:
            return (f'\n  <div class="{cls} notice-stack" id="pending-update">'
                    f'<div class="notice-head"><div>{msg}</div>{badge}</div>{details}</div>')
        return f'\n  <div class="{cls}" id="pending-update"><div>{msg}</div>{badge}</div>'
    delivery = latest_game.get("delivery")
    if delivery in ("unknown", "publishing", "failed", "checking"):
        message = {"unknown": "Download status unknown", "failed": "Download verification failed",
                   "publishing": "Checking both downloads", "checking": "Data under review"}[delivery]
        return (f'\n  <div class="notice warn" id="pending-update"><div>Game version <strong>{ver}</strong>. '
                f'{message}. Try Update CDAL.cmd again later.</div></div>')
    cls = "notice warn"
    badge = '<span class="badge warn">Update Pending</span>'
    msg = f"Newer game version detected: <strong>{ver}</strong>. CDAL data update pending."
    return f'\n  <div class="{cls}" id="pending-update"><div>{msg}</div>{badge}</div>'


def _mod_build_label(bstat: dict, st: str, *, has_site_pack: bool = False) -> tuple[str, str, str]:
    """(tone, label, hover) of an enrolled mod's status badge on one build. A mod whose missing IDs all have new IDs
    (mod_update) says it needs a mod update and names them, so nobody takes a CDAL update as its fix."""
    if bstat.get("mod_update"):
        n = bstat.get("replaced")
        ids = f"{n} CDAL ID{'s' if n != 1 else ''}" if isinstance(n, int) and n > 0 else "CDAL IDs"
        return ("fail", "Needs a mod update",
                f"The game changed what the code behind {ids} this mod needs does. CDAL has new IDs for them, "
                "and the mod's author has to switch to them. A CDAL update alone does not fix it.")
    if bstat.get("bsx_unchecked") and st in ("ok", "partly"):
        hover = (
            "All declared CDAL IDs have addresses, but BSX keeps its game events off on this build "
            "until an in-game check sets bsx_checked."
            if st == "ok"
            else "Some declared features are off, and BSX keeps its game events off on this build "
                 "until an in-game check sets bsx_checked."
        )
        return ("warn", "Awaiting BSX check", hover)
    if bstat.get("pinned_addresses") and st == "ok":
        hover = (
            "All declared CDAL IDs have addresses, but this hybrid mod also keeps private build-pinned "
            "addresses outside CDAL and site packs. Unported features switch off after a game update "
            "until the mod updates."
        )
        if (ad := bstat.get("adapted")):
            ids = f"{ad} CDAL ID{'s' if ad != 1 else ''}" if isinstance(ad, int) and ad > 0 else "CDAL IDs"
            hover += f" Works via CDAL contract adapter for {ids}; requires an updated cdal.dll."
        return ("warn", "CDAL IDs met (hybrid)", hover)
    if st == "ok" and has_site_pack:
        return (
            "warn",
            "IDs met (pack unchecked)",
            "All declared CDAL IDs have addresses, but this mod also uses addresses from its own site pack, "
            "which CDAL does not verify after a game update.",
        )
    tone = "ok" if st == "ok" else ("warn" if st == "partly" else "fail")
    label = "Requirements met" if st == "ok" else ("Some requirements off" if st == "partly" else ("Broken" if st == "broken" else st))
    hover = ""
    if st == "ok" and (ad := bstat.get("adapted")):
        ids = f"{ad} CDAL ID{'s' if ad != 1 else ''}" if isinstance(ad, int) and ad > 0 else "CDAL IDs"
        hover = f"Works via CDAL contract adapter for {ids}; requires an updated cdal.dll."
    return tone, label, hover


def _site_pack_note(m: dict) -> str:
    """A line for an enrolled mod that also uses its own site pack: the status counts only CDAL IDs."""
    pack = m.get("site_pack")
    if not isinstance(pack, dict):
        return ""
    n = pack.get("sites")
    what = f"{int(n)} addresses from its own site pack" if isinstance(n, int) else "addresses from its own site pack"
    return (f'<div class="kpi-sub">Also uses {what}. The status counts only CDAL IDs; '
            f'the author checks the pack after a game update.</div>')


def _pinned_addresses_note(m: dict) -> str:
    """A line for a hybrid enrolled mod that also keeps private build-pinned addresses outside CDAL and site packs."""
    if not m.get("pinned_addresses"):
        return ""
    return ('<div class="kpi-sub">Hybrid mod: also keeps private build-pinned addresses outside CDAL and site packs. '
            'Only declared CDAL IDs are checked here; unported features switch off after a game update until the mod updates.</div>')


def _build_overview(
    stats: dict,
    enrolled: list[dict],
    builds: list[dict],
    latest_game: dict | None,
    patch: dict | None = None,
    **shell_kw,
) -> str:
    newest = builds[0] if builds else None
    newest_id = newest["build"] if newest else ""
    newest_added = (newest.get("added") or stats["patch_date"] or "-") if newest else "-"
    newest_bsx_badge = ""
    if newest:
        if newest.get("bsx_checked"):
            newest_bsx_badge = (
                ' <span class="badge ok" title="BSX was checked in game on this build; '
                'game events turn on automatically">BSX checked</span>'
            )
        else:
            newest_bsx_badge = (
                ' <span class="badge warn" title="BSX has not been checked in game on this build yet; '
                'game events stay off by default unless [BSX] UncheckedBuild=1 is set for testing">'
                'BSX awaiting check</span>'
            )
    kc = stats["kind_counts"]

    mod_cards = []
    for m in enrolled[:6]:
        bstat = (m.get("builds") or {}).get(newest_id, {})
        st = bstat.get("status", "unknown")
        tone, label, hover = _mod_build_label(bstat, st, has_site_pack=bool(m.get("site_pack")))
        feat_cnt, id_cnt = _mod_counts(m, newest_id)
        build_tag = f'{escape(label)} on {escape(newest_id)}' if newest_id else escape(label)
        title = f' title="{escape(hover, quote=True)}"' if hover else ""
        nexus = m.get("nexus") or ""
        name_html = (
            f'<a href="{escape(nexus)}" target="_blank" rel="noopener"><strong>{escape(m.get("name", m["key"]))}</strong></a>'
            if nexus
            else f'<strong>{escape(m.get("name", m["key"]))}</strong>'
        )
        mod_cards.append(f"""
        <div class="card">
          <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:6px">
            {name_html}
            <span class="badge {tone}"{title}>{build_tag}</span>
          </div>
          <div class="kpi-sub">By {escape(m.get("author", ""))} &middot; {feat_cnt} features &middot; {id_cnt} CDAL IDs &middot; Opt-in enrolled</div>{_site_pack_note(m)}{_pinned_addresses_note(m)}
        </div>""")
    if not mod_cards:
        mod_cards.append(
            '<div class="card"><strong>No mods enrolled yet</strong>'
            '<div class="kpi-sub">Authors can enroll mods with CDAL Studio or the CDAL SDK CLI. '
            '<a href="mods.html">See enrollment steps &rarr;</a></div></div>'
        )

    pending_html = _pending_notice(latest_game, patch, enrolled)

    body = f"""{pending_html}
  <section class="grid-4" aria-label="Ecosystem metrics">
    <div class="card">
      <div class="kpi-label">Latest Recorded Build</div>
      <div class="kpi-val">{escape(stats["game_version"] or "-")}</div>
      <div class="kpi-sub">Exe <code>{escape(newest_id or "-")}</code> &middot; Added {escape(newest_added)}{newest_bsx_badge}</div>
    </div>
    <div class="card">
      <div class="kpi-label">CDAL Engine Database</div>
      <div class="kpi-val">{stats["found_ids"]:,} <span style="font-size:13px;color:var(--muted);font-weight:400">/ {stats["total_ids"]:,} IDs</span></div>
      <div class="kpi-sub">{kc["function"]:,} fn &middot; {kc["code"]:,} hooks &middot; {kc["offset"]:,} offsets &middot; {kc["data"]:,} data &middot; {kc["vtable"]:,} vtables</div>{_ids_breakdown(stats)}
    </div>
    <div class="card">
      <div class="kpi-label">BSX Lua API (1-8)</div>
      <div class="kpi-val">{stats["lua_funcs"]} <span style="font-size:13px;color:var(--muted);font-weight:400">functions</span></div>
      <div class="kpi-sub">{stats["lua_events"]} events &middot; {stats["lua_classes"]} types &middot; {stats["lua_cat_count"]} namespaces &middot; <a href="lua-api.html">API docs &rarr;</a></div>
    </div>
    <div class="card">
      <div class="kpi-label">Cookbook &amp; Examples</div>
      <div class="kpi-val">{stats["recipe_count"] + stats["lua_example_count"] + stats["native_example_count"]} <span style="font-size:13px;color:var(--muted);font-weight:400">entries</span></div>
      <div class="kpi-sub">{stats["recipe_count"]} Cookbook recipes + {stats["lua_example_count"]} Lua + {stats["native_example_count"]} C/C++ &middot; <a href="examples.html">Browse source &rarr;</a></div>
    </div>
  </section>

  <section class="grid-3" aria-label="Platform pillars">
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>1. CDAL (Core Foundation)</h3>
        <span class="badge ok">v{escape(stats["cdal_ver"])} &middot; Public Beta</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Permanent numeric IDs for {stats["cataloged_ids"]:,} targets across {stats["ns_count"]:,} BlackSpace namespaces in <code>CrimsonDesert.exe</code> plus a shared hook chain manager (<code>cdal::hooks</code>).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn primary" href="game-builds.html">Browse {stats["cataloged_ids"]:,} IDs</a>
        <a class="btn" href="docs.html#quickstart">Quickstart</a>
        <a class="btn" href="mods.html">Enroll a Mod</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>2. BSX &amp; BSX Lua (Script Extender)</h3>
        <span class="badge accent">v{escape(stats["bsx_ver"])} &middot; Public Alpha</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Event dispatcher, per-slot <code>CoSave</code>, tiered Lua runtime (<code>Safe</code> / <code>Changes</code> / <code>Native</code>), <code>tweaks.json</code> packs, and Experimental default-off F10 ImGui overlay (<code>BSX.Lua.UI/5</code>).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn primary" href="lua-api.html">Lua API Reference</a>
        <a class="btn" href="docs.html#bsx-integration">Integrating with BSX</a>
        <a class="btn" href="docs.html#lua-first-mod">First Lua Mod</a>
        <a class="btn" href="#tiers">INI Gates &amp; Tiers</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>3. CDAL Studio &amp; Cookbook</h3>
        <span class="badge">Public Beta &middot; Desktop + CLI</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Integrated workbench for C++ ASI porting and BSX Lua authoring: offline runner (<code>bsx-lua-run</code>), Flow Builder, Tweak Pack editor, Live Game Inspector, and {stats["recipe_count"] + stats["lua_example_count"] + stats["native_example_count"]} recipes &amp; examples.</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn primary" href="examples.html">Open Cookbook</a>
        <a class="btn" href="docs.html#studio">Studio Guide</a>
        <a class="btn" href="game-builds.html">Build Fingerprints</a>
      </div>
    </div>
  </section>

  <div class="section-head">
    <h2>Documentation</h2>
    <span class="sub"><a href="docs.html">Browse all {stats["doc_count"]} guides &rarr;</a></span>
  </div>
  <section class="grid-4" aria-label="Documentation by reader">
    <div class="card">
      <h3>Players</h3>
      <ul class="doc-dir-list">
        <li><a href="docs.html#quickstart">Quickstart &amp; Install</a></li>
        <li><a href="docs.html#game-updates">After a Game Update</a></li>
        <li><a href="docs.html#reporting">Report a Problem</a> &middot; <a href="report-api.html">API Issue</a></li>
      </ul>
    </div>
    <div class="card">
      <h3>Mod Authors</h3>
      <ul class="doc-dir-list">
        <li><a href="docs.html#porting-guide">Porting an .asi Mod</a></li>
        <li><a href="docs.html#mod-authors">Using CDAL in a Plugin</a></li>
        <li><a href="docs.html#studio">CDAL Studio</a></li>
        <li><a href="docs.html#packs">Site Packs</a> &middot; <a href="docs.html#enroll">Enroll</a></li>
      </ul>
    </div>
    <div class="card">
      <h3>BSX &amp; BSX Lua</h3>
      <ul class="doc-dir-list">
        <li><a href="docs.html#bsx-integration">Integrating with BSX &amp; Lua</a></li>
        <li><a href="docs.html#lua-first-mod">Your First Lua Mod</a> &middot; <a href="docs.html#lua-guide">Lua Guide</a></li>
        <li><a href="docs.html#bsx-guide">BSX Loader</a> &middot; <a href="docs.html#bsx-events">Game Events</a></li>
        <li><a href="docs.html#bsx-overlay">BSX Overlay (F10)</a> &middot; <a href="docs.html#bsx-cosave">Co-Save</a></li>
      </ul>
    </div>
    <div class="card">
      <h3>Reference &amp; Agents</h3>
      <ul class="doc-dir-list">
        <li><a href="docs.html#api-reference">C / C++ API Reference</a></li>
        <li><a href="docs.html#porting-recipes">Porting Recipes</a> &middot; <a href="docs.html#id-finding">ID Finding</a></li>
        <li><a href="docs.html#contributing">Contributing &amp; Patch Day</a></li>
        <li><a href="docs.html#agents">AI Coding Agents</a> &middot; <a href="docs.html#format">Formats</a></li>
      </ul>
    </div>
  </section>

  <div class="section-head">
    <h2>Explore by Subsystem</h2>
    <span class="sub">Selected entry points across Lua namespaces, declarative tweak packs, and native C/C++ interfaces</span>
  </div>
  <section class="grid-3" aria-label="Subsystems and entry points">
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>Data-Only Tweak Packs</h3>
        <span class="badge ok">tweaks.json</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Edit stack sizes, item prices, craft tools, recipes, stores, and buff multipliers declaratively in JSON (no Lua required; reverted on unload).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="lua-api.html#game.tweaks">game.tweaks API</a>
        <a class="btn" href="examples.html#zero_code_balance_pack">Balance Pack Example</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>ImGui Overlays, HUDs &amp; Audio</h3>
        <span class="badge accent">BSX.Lua.UI/5</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Themed ImGui panels (<code>set_theme</code>), live search lists, sliders, pinned HUD overlays, DX12 draw calls, WAV chimes (<code>bsx.audio</code>), easings (<code>bsx.tween</code>), and <code>CoSave</code>.</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="lua-api.html#bsx.ui.panel">bsx.ui.panel API</a>
        <a class="btn" href="examples.html#hud_overlay">HUD Overlay Example</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>World, Weather, Camera &amp; VFX</h3>
        <span class="badge warn">VFX Experimental Test</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Free Cam, FOV/DOF overrides, Free Fly, sprint &amp; jump multipliers, time-of-day freeze/scale, volumetric-cloud weather presets &amp; sliders, and Experimental Test native <code>.effect</code> VFX sockets (<code>game.vfx.sockets()</code>).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="lua-api.html#game.vfx">game.vfx API</a>
        <a class="btn" href="lua-api.html#game.camera">Camera &amp; Movement API</a>
        <a class="btn" href="examples.html#recipe_spellcraft_enchants">VFX Cookbook Recipe</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>Items, Inventory, Stats &amp; Hooks</h3>
        <span class="badge">{stats["lua_cat_count"]} Namespaces</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Bilingual item catalog search (<code>game.items.search</code>), category trees, inventory grants, player stat deltas, and composable priority hooks (<code>game.hooks</code>).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="lua-api.html#game.items">game.items API</a>
        <a class="btn" href="examples.html#player_toolkit">Player Toolkit Example</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>Appearance, Quests, Pets &amp; World Sim</h3>
        <span class="badge">Lua API 6-8</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Inspect character definitions, outfits &amp; dyes, skills, active quests, merchants, factions, fishing tables, pets, mounts, minigames, and interaction prompts.</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="lua-api.html#game.appearance">Appearance &amp; World APIs</a>
        <a class="btn" href="examples.html#api7_showcase">API 7 Showcase</a>
        <a class="btn" href="examples.html#combat_overhaul_kit">Combat Overhaul (API 8)</a>
        <a class="btn" href="examples.html#recipe_godmode_sandbox">God Mode &amp; Sandbox</a>
      </div>
    </div>

    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:6px">
        <h3>Native C++ ASIs &amp; BSX C Plugins</h3>
        <span class="badge">C / C++23</span>
      </div>
      <p style="margin:0 0 10px;color:var(--muted)">Full native plugins linking <code>cdal.lib</code> with conflict-free <code>FunctionHook</code>/<code>MidHook</code>/<code>Patch</code> chains or subscribing to BSX's C ABI dispatcher (<code>bsx.h</code>).</p>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <a class="btn" href="game-builds.html">CDAL ID Explorer</a>
        <a class="btn" href="examples.html#shared_hooks">Shared Hooks C++</a>
      </div>
    </div>
  </section>

  <div class="section-head">
    <h2>Quickstart by Role</h2>
    <span class="sub">Minimal starter snippets across CLI, JSON, INI, Lua, and C++</span>
  </div>
  <div class="card">
    <div class="pill-row" role="tablist" style="margin-bottom:12px">
      <button type="button" class="tab-pill" data-qs="players" aria-pressed="true">For Players</button>
      <button type="button" class="tab-pill" data-qs="pack" aria-pressed="false">Data-Only Tweak Pack</button>
      <button type="button" class="tab-pill" data-qs="lua" aria-pressed="false">Lua Mod + Overlay</button>
      <button type="button" class="tab-pill" data-qs="cpp" aria-pressed="false">C++ ASI Mod</button>
      <button type="button" class="tab-pill" data-qs="patch" aria-pressed="false">After a Game Patch</button>
    </div>

    <div class="qs-body active" id="qs-players">
      <p style="margin:0 0 8px"><strong>Install CDAL once</strong> for all CDAL-based <code>.asi</code> mods. Add <strong>BSX</strong> when using Lua scripts or BSX plugins, and flip only the INI gates you want under <code>Crimson Desert\\bin64\\</code>.</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">CLI</span><span>Update CDAL addresses after a Steam patch</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-player-cli').textContent)">Copy</button></div>
        <pre id="snip-player-cli" data-lang="cli">Crimson Desert\\bin64\\CDAL\\Update CDAL.cmd</pre>
      </div>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">INI</span><span>Optional player settings for BSX Overlay &amp; Server Commands</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-player-ini').textContent)">Copy</button></div>
        <pre id="snip-player-ini" data-lang="ini">; BSX\\plugins\\BSX.Overlay.dll.ini (Experimental, off by default)
[Overlay]
Enabled=1 ; Press F10 in game for mod panels

; BSX\\plugins\\BSX.Lua.dll.ini
[Lua]
SnapshotProvider=1 ; Read-only actor/player snapshots (default on)
ServerCommands=1   ; Unlock gameplay/world mutations for approved mods</pre>
      </div>
    </div>

    <div class="qs-body" id="qs-pack">
      <p style="margin:0 0 8px">Place a <code>script.json</code> and <code>tweaks.json</code> in your mod folder to adjust stack limits, stamina cost, or parry windows without writing Lua.</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">JSON</span><span>Data-only balance preset in tweaks.json (schema_version 2)</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-pack').textContent)">Copy</button></div>
        <pre id="snip-pack" data-lang="json">{{
  "schema_version": 2,
  "items": {{
    "1980": {{ "max_stack": 999 }}
  }},
  "gameplay": {{
    "stamina_cost_scale": 0.65,
    "gather_multiplier": 2
  }},
  "hooks": [
    {{ "channel": "on_parry_window", "mult": 1.35, "add": 0.0, "priority": 0, "enabled": true }}
  ]
}}</pre>
      </div>
    </div>

    <div class="qs-body" id="qs-lua">
      <p style="margin:0 0 8px">Create themed ImGui panels with item catalog search, audio/tween helpers, and automatic cleanup on reload.</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">Lua</span><span>Searchable themed UI + bilingual item search (Lua API 4+ / UI 5)</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-lua').textContent)">Copy</button></div>
        <pre id="snip-lua" data-lang="lua">-- My Item Browser (BSX Lua API 4+)
local panel = bsx.ui.panel("My Item Browser")
panel:set_theme({{ accent = "#D7263D", child_bg = "#141318" }})

local rows = game.items.search("sword", 50, 0)
local labels = {{}}
for _, item in ipairs(rows) do
  labels[#labels + 1] = string.format("%d: %s", item.id, item.name)
end
panel:listbox("Matches", labels, function(idx, label)
  bsx.log("Selected: " .. label)
end)</pre>
      </div>
    </div>

    <div class="qs-body" id="qs-cpp">
      <p style="margin:0 0 8px">Declare a <code>cdal::Feature</code>, resolve permanent IDs with <code>require()</code>, and install hooks through <code>cdal::hooks</code> so mods never clobber each other.</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">C++</span><span>Feature guard + shared hook chain (cdal::hooks)</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-cpp').textContent)">Copy</button></div>
        <pre id="snip-cpp" data-lang="cpp">#include &lt;cdal/cdal.hpp&gt;
#include &lt;cdal/hooks.hpp&gt;
#include &lt;cdal/ids.hpp&gt;

using UpdateFn = void (*)(void*);
static cdal::hooks::FunctionHook&lt;UpdateFn&gt; g_hook;
static cdal::Feature feat{{"My Mod", "Core hook"}};

void on_update(void* self) {{ g_hook.original()(self); }}

void init() {{
    std::string missing, err;
    if (!feat.require({{cdal::ids::Game::Update}}, &amp;missing)) return;
    if (!g_hook.install(cdal::ids::Game::Update, &amp;on_update, {{"My Mod", 0}}, &amp;err)) feat.off(err);
}}</pre>
      </div>
    </div>

    <div class="qs-body" id="qs-patch">
      <p style="margin:0 0 8px">When Steam updates <code>CrimsonDesert.exe</code>, CDAL Studio and <code>cdal_tools</code> validate every enrolled feature and build signature automatically.</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">CLI</span><span>Validate build coverage and enrolled mod readiness</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-patch').textContent)">Copy</button></div>
        <pre id="snip-patch" data-lang="cli">cdal-studio check .
python -B -m cdal_tools validate --check-generated</pre>
      </div>
    </div>
  </div>

  <div class="section-head" id="tiers">
    <h2>Lua Security Tiers &amp; INI Switches</h2>
    <span class="sub">Scripts run read-only by default; mutations and hooks require explicit opt-in</span>
  </div>
  <div class="tbl-wrap">
    <table>
      <thead><tr><th>Tier / Setting</th><th>Where</th><th>Default</th><th>What it enables</th></tr></thead>
      <tbody>
        <tr><td><span class="badge ok">Safe</span></td><td><code>script.json</code> (default)</td><td>Enabled on load</td><td>Read-only game snapshots, HUDs/panels (<code>bsx.ui</code>), corner toasts, draw primitives, bus</td></tr>
        <tr><td><span class="badge warn">Changes</span></td><td><code>BSX.Lua.dll.ini</code></td><td>Manual approve (SHA-256)</td><td>Typed mutations (inventory/stats/weather/gameplay/tweaks) guarded by declared IDs &amp; FRAME checks</td></tr>
        <tr><td><span class="badge fail">Native</span></td><td><code>BSX.Lua.dll.ini</code></td><td>Off (SHA-256)</td><td>Full trust: <code>cdal.rule</code> mid-hooks, <code>cdal.patch</code>, raw memory &amp; FFI (interpreted only)</td></tr>
        <tr><td><code>[Lua] SnapshotProvider=1</code></td><td><code>BSX.Lua.dll.ini</code></td><td><code>0</code></td><td>Thread-safe actor list, nearby actors, cutscene flags, WeatherController state</td></tr>
        <tr><td><code>[Lua] ServerCommands=1</code></td><td><code>BSX.Lua.dll.ini</code></td><td><code>0</code></td><td>Allows approved Changes scripts to modify stats, weather, inventory, equipment &amp; gameplay rates</td></tr>
        <tr><td><code>[Overlay] Enabled=1</code></td><td><code>BSX.Overlay.dll.ini</code></td><td><code>0</code></td><td>Enables opt-in F10 ImGui workspace (DX12 or ReShade) &amp; <code>BSX.Lua.UI/5</code> panels</td></tr>
        <tr><td><code>[BSX] UncheckedBuild=1</code></td><td><code>bsx.ini</code></td><td><code>0</code></td><td>Runs BSX hooks on builds not yet marked <code>bsx_checked</code></td></tr>
      </tbody>
    </table>
  </div>
  <div class="code-box">
    <div class="code-top"><div class="code-top-left"><span class="lang-pill">INI</span><span>Sample BSX.Lua.dll.ini and bsx.ini configuration for mod authors &amp; testing</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-bsx-ini').textContent)">Copy</button></div>
    <pre id="snip-bsx-ini" data-lang="ini">; BSX\\plugins\\BSX.Lua.dll.ini
[Lua]
DevMode=1
SnapshotProvider=1
ServerCommands=1
TimeBudgetMs=50

; BSX\\bsx.ini
[BSX]
CoSave=1
WorldReady=1
CombatEvents=1</pre>
  </div>

  <div class="section-head">
    <h2>Opt-In Enrolled Mods</h2>
    <span class="sub">{f'Showing 6 of {len(enrolled)} &middot; <a href="mods.html">Browse all &amp; enroll a mod &rarr;</a>' if len(enrolled) > 6 else '<a href="mods.html">See enrollment requirements &rarr;</a>'}</span>
  </div>
  <div class="grid-2">{''.join(mod_cards)}</div>
"""
    inline = """<script>
(function () {
  var btns = document.querySelectorAll("[data-qs]");
  btns.forEach(function (b) {
    b.addEventListener("click", function () {
      var id = b.getAttribute("data-qs");
      btns.forEach(function (o) { o.setAttribute("aria-pressed", o === b ? "true" : "false"); });
      document.querySelectorAll(".qs-body").forEach(function (p) {
        p.classList.toggle("active", p.id === "qs-" + id);
      });
    });
  });
})();
</script>"""
    return _shell_page(
        "index.html",
        "Overview",
        "Crimson Desert Address Library & Script Extender",
        stats,
        body,
        extra_scripts=[inline],
        **shell_kw,
    )


def _build_examples(examples: list[dict], stats: dict, **shell_kw) -> str:
    n_total = len(examples)
    n_recipes = sum(1 for e in examples if e.get("featured"))
    n_safe = sum(1 for e in examples if e["tier"] in ("safe", "data_only"))
    n_data = sum(1 for e in examples if e["tier"] == "data_only")
    n_changes = sum(1 for e in examples if e["tier"] == "changes")
    n_native = sum(1 for e in examples if e["kind"] == "native_cpp")

    cats = []
    seen_cats: set[str] = set()
    for e in examples:
        c = e.get("category", "Other")
        if c not in seen_cats:
            seen_cats.add(c)
            cats.append(c)
    cat_opts = "".join(f'<option value="{escape(c)}">{escape(c)}</option>' for c in cats)

    body = f"""
  <div class="notice">
    <div><strong>Cookbook &amp; Examples:</strong> <strong>{n_recipes} Cookbook recipes</strong> and <strong>{n_total - n_recipes} repository examples</strong>. Searchable source across Lua, <code>tweaks.json</code>, INI, C, and C++23.</div>
    <span class="badge accent">{n_total} Total Entries</span>
  </div>

  <section class="grid-4">
    <div class="card"><div class="kpi-label">Cookbook Recipes</div><div class="kpi-val">{n_recipes}</div><div class="kpi-sub">Multi-file starter scripts to adapt</div></div>
    <div class="card"><div class="kpi-label">Safe &amp; Data-Only Lua</div><div class="kpi-val" style="color:var(--ok)">{n_safe}</div><div class="kpi-sub">{n_data} data-only <code>tweaks.json</code> packs</div></div>
    <div class="card"><div class="kpi-label">Changes-Tier Lua</div><div class="kpi-val" style="color:var(--warn)">{n_changes}</div><div class="kpi-sub">World, camera, toolkit &amp; studio mods</div></div>
    <div class="card"><div class="kpi-label">Native C / C++ Plugins</div><div class="kpi-val">{n_native}</div><div class="kpi-sub">CDAL ASIs &amp; BSX ABI plugins</div></div>
  </section>

  <div class="toolbar">
    <input type="search" id="ex-search" class="grow" placeholder="Search recipes &amp; examples by name, topic, API call, or code (e.g. mcm, items.search, Hook)...">
    <select id="ex-cat" aria-label="Category">
      <option value="">All categories ({len(cats)})</option>
      {cat_opts}
    </select>
    <div class="pill-row">
      <button type="button" class="tab-pill" data-exf="all" aria-pressed="true">All ({n_total})</button>
      <button type="button" class="tab-pill" data-exf="recipes" aria-pressed="false">Recipes ({n_recipes})</button>
      <button type="button" class="tab-pill" data-exf="safe" aria-pressed="false">Safe Lua</button>
      <button type="button" class="tab-pill" data-exf="changes" aria-pressed="false">Changes Lua</button>
      <button type="button" class="tab-pill" data-exf="data_only" aria-pressed="false">Data-Only</button>
      <button type="button" class="tab-pill" data-exf="native" aria-pressed="false">C / C++</button>
    </div>
  </div>

  <div class="ex-layout">
    <aside class="ex-list" id="ex-list" aria-label="Examples list"></aside>
    <section class="ex-viewer" id="ex-viewer" aria-live="polite"></section>
  </div>
"""
    js = f'<script src="{escape(_asset_url("examples.js", shell_kw.get("asset_versions")))}"></script>\n' + """<script>
(function () {
  var LIST = window.CDAL_EXAMPLES || [];
  var listEl = document.getElementById("ex-list");
  var viewEl = document.getElementById("ex-viewer");
  var searchEl = document.getElementById("ex-search");
  var catEl = document.getElementById("ex-cat");
  var filter = "all", activeId = "", activeFileIdx = 0;

  function esc(s) {
    return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
  }

  function tierBadge(e) {
    if (e.tier === "safe") return '<span class="badge ok">Safe Lua</span>';
    if (e.tier === "data_only") return '<span class="badge ok">Data-Only</span>';
    if (e.tier === "changes") return '<span class="badge warn">Changes</span>';
    return '<span class="badge accent">C / C++</span>';
  }

  function filtered() {
    var q = (searchEl.value || "").trim().toLowerCase();
    var cat = catEl.value;
    return LIST.filter(function (e) {
      if (cat && e.category !== cat) return false;
      if (filter === "recipes" && !e.featured) return false;
      if (filter === "safe" && e.tier !== "safe") return false;
      if (filter === "changes" && e.tier !== "changes") return false;
      if (filter === "data_only" && e.tier !== "data_only") return false;
      if (filter === "native" && e.kind !== "native_cpp") return false;
      if (!q) return true;
      return e.id.toLowerCase().indexOf(q) !== -1 ||
             e.title.toLowerCase().indexOf(q) !== -1 ||
             e.category.toLowerCase().indexOf(q) !== -1 ||
             e.description.toLowerCase().indexOf(q) !== -1 ||
             (e.uses || []).join(" ").toLowerCase().indexOf(q) !== -1 ||
             e.files.some(function (f) { return f.code.toLowerCase().indexOf(q) !== -1; });
    });
  }

  function renderViewer(item) {
    if (!item) {
      viewEl.innerHTML = '<div style="color:var(--muted)">No recipe or example matches your filter.</div>';
      return;
    }
    if (activeFileIdx >= item.files.length) activeFileIdx = 0;
    var f = item.files[activeFileIdx] || { name: "(empty)", lang: "txt", code: "" };
    var usesHtml = (item.uses || []).map(function (u) { return '<span class="badge">uses: <code>' + esc(u) + '</code></span>'; }).join(" ");
    var apiBadge = item.lua_api ? '<span class="badge">Lua API ' + item.lua_api + '</span>' : '<span class="badge">Native ABI</span>';
    var recBadge = item.featured ? '<span class="badge accent">Cookbook Recipe</span>' : '';
    var fTabs = item.files.map(function (file, i) {
      return '<button type="button" class="tab-pill ex-ftab" data-fidx="' + i + '" aria-pressed="' +
        (i === activeFileIdx ? "true" : "false") + '">' + esc(file.name) + '</button>';
    }).join("");
    var hlCode = window.cdalHighlight(f.code, f.lang);

    viewEl.innerHTML =
      '<div style="display:flex;justify-content:space-between;align-items:flex-start;gap:10px;flex-wrap:wrap">' +
        '<div><h2 style="margin:0 0 3px">' + esc(item.title) + '</h2>' +
        '<div style="font-size:12px;color:var(--muted)">' + esc(item.category) + ' &middot; <code>' + esc(item.path) + '</code></div></div>' +
        '<div style="display:flex;gap:5px;flex-wrap:wrap">' + recBadge + tierBadge(item) + apiBadge + '</div>' +
      '</div>' +
      '<p style="margin:10px 0 8px;color:var(--muted)">' + esc(item.description) + '</p>' +
      (usesHtml ? '<div style="display:flex;gap:5px;flex-wrap:wrap;margin-bottom:8px">' + usesHtml + '</div>' : '') +
      '<div class="ex-files">' + fTabs + '</div>' +
      '<div class="code-box">' +
        '<div class="code-top"><div class="code-top-left"><span class="lang-pill">' + esc(f.lang.toUpperCase()) + '</span><span>' + esc(f.name) + '</span></div>' +
        '<button type="button" id="ex-copy">Copy File</button></div>' +
        '<pre>' + hlCode + '</pre>' +
      '</div>';

    viewEl.querySelectorAll(".ex-ftab").forEach(function (b) {
      b.addEventListener("click", function () {
        activeFileIdx = Number(b.getAttribute("data-fidx")) || 0;
        renderViewer(item);
      });
    });
    var copyBtn = document.getElementById("ex-copy");
    if (copyBtn) copyBtn.addEventListener("click", function () { window.cdalCopyText(copyBtn, f.code); });
  }

  function render() {
    var rows = filtered();
    var current = null;
    for (var i = 0; i < rows.length; i++) if (rows[i].id === activeId) { current = rows[i]; break; }
    if (!current && rows.length) { current = rows[0]; activeId = current.id; activeFileIdx = 0; }

    var html = [];
    var lastCat = null;
    rows.forEach(function (e) {
      if (e.category !== lastCat) {
        lastCat = e.category;
        html.push('<div class="ex-cat-hdr">' + esc(lastCat) + '</div>');
      }
      var sub = (e.lua_api ? "API " + e.lua_api : "Native") + " &middot; " + e.files.length + " file" + (e.files.length === 1 ? "" : "s");
      html.push('<button type="button" class="ex-item" data-eid="' + esc(e.id) + '" aria-current="' +
        (current && current.id === e.id ? "true" : "false") + '">' +
        '<div class="ex-item-title"><span>' + esc(e.title) + '</span>' + tierBadge(e) + '</div>' +
        '<div class="ex-item-meta">' + sub + ' &middot; ' + esc(e.id) + '</div></button>');
    });
    listEl.innerHTML = html.join("") || '<div style="padding:10px;color:var(--muted);font-size:12.5px">No matches</div>';
    listEl.querySelectorAll(".ex-item").forEach(function (btn) {
      btn.addEventListener("click", function () {
        activeId = btn.getAttribute("data-eid");
        activeFileIdx = 0;
        if (history.replaceState) history.replaceState(null, "", "#" + activeId);
        render();
      });
    });
    renderViewer(current);
  }

  function applyHash() {
    var h = (window.location.hash || "").replace(/^#/, "");
    if (!h) return;
    for (var i = 0; i < LIST.length; i++) {
      if (LIST[i].id === h) { activeId = h; activeFileIdx = 0; break; }
    }
  }

  document.querySelectorAll("[data-exf]").forEach(function (b) {
    b.addEventListener("click", function () {
      filter = b.getAttribute("data-exf");
      document.querySelectorAll("[data-exf]").forEach(function (o) { o.setAttribute("aria-pressed", o === b ? "true" : "false"); });
      render();
    });
  });
  catEl.addEventListener("change", render);
  searchEl.addEventListener("input", render);
  window.addEventListener("hashchange", function () { applyHash(); render(); });

  applyHash();
  if (!activeId && LIST.length) activeId = LIST[0].id;
  render();
})();
</script>"""
    return _shell_page(
        "examples.html",
        "Examples & Cookbook",
        "Runnable recipes and repository examples across BSX Lua, tweaks.json, and C/C++",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _build_game_builds(builds: list[dict], stats: dict, **shell_kw) -> str:
    kc = stats["kind_counts"]
    rows_html = []
    for idx, b in enumerate(builds):
        extra_cls = ' class="extra-build"' if idx >= 5 else ""
        gv = b.get("game_version") or "Unknown"
        if b.get("game_version_from") == "patch notes date":
            gv += "*"
        sha = b.get("exe_sha256") or ""
        sha_cell = (
            f'<code title="{escape(sha)}">{escape(sha[:12])}...</code>'
            if sha
            else '<span style="color:var(--faint)">Not recorded</span>'
        )
        bsx_cell = (
            '<span class="badge ok" title="BSX was checked in game on this build; '
            'game events turn on automatically">Checked</span>'
            if b.get("bsx_checked")
            else '<span class="badge warn" title="BSX has not been checked in game on this build yet; '
                 'game events stay off by default unless [BSX] UncheckedBuild=1 is set for testing">'
                 'Awaiting check</span>'
        )
        rows_html.append(f"""<tr{extra_cls}>
          <td><strong>{escape(gv)}</strong></td>
          <td><code>{escape(b["build"])}</code></td>
          <td class="num">{escape(b.get("steam_build_id") or "-")}</td>
          <td>{escape(b.get("added") or "-")}</td>
          <td><code>{escape(b["pe_timestamp"])}</code> / <code>{escape(b["size_of_image"])}</code></td>
          <td>{sha_cell}</td>
          <td class="num"><strong>{b["ids"]["found"]:,}</strong> / {b["ids"]["total"]:,}</td>
          <td>{bsx_cell}</td>
        </tr>""")

    show_btn = f'<button type="button" id="toggle-builds">Show all {len(builds)} builds</button>' if len(builds) > 5 else ""
    opts = "".join(
        f'<option value="{escape(b["build"])}">{escape(b.get("game_version") or b["build"])} ({escape(b["build"])})</option>'
        for b in builds
    )
    tbody_rows = "".join(rows_html) or '<tr><td colspan="8" style="color:var(--muted)">No builds recorded yet.</td></tr>'

    discord_url = shell_kw.get("discord_url", "https://discord.gg/Ucyp39ayUX")
    cfg_json = json.dumps({"discordUrl": discord_url, "enrollFormUrl": ENROLL_FORM_URL}).replace("<", "\\u003c")

    body = f"""
  <div class="section-head" style="margin-top:0">
    <h2>Known Game Builds</h2>
    <span class="sub"><code>cdal.dll</code> detects the running exe fingerprint and loads the matching build automatically</span>
  </div>
  <div class="tbl-wrap">
    <table>
      <thead>
        <tr>
          <th>Game Version</th><th>Exe Build</th><th>Steam Build</th><th>Added</th><th>PE Timestamp / Size</th><th>Exe SHA-256</th><th>CDAL IDs</th><th>BSX</th>
        </tr>
      </thead>
      <tbody id="builds-tbody">{tbody_rows}</tbody>
    </table>
  </div>
  <div class="toolbar">
    {show_btn}
    <span style="font-size:12px;color:var(--muted)">* Version matched by Steam patch date when not read directly from game files.</span>
  </div>

  <div class="notice">
    <div><strong>Staged Patch Day updates:</strong> Broken IDs stay quarantined (<code>none</code>) rather than guessed when a patch alters layouts or protected code. Remaining IDs land in follow-up updates as they are verified (<a href="docs.html#game-updates/what-to-expect-on-patch-day">what to expect on Patch Day</a> &middot; <a href="docs.html#contributing/helping-on-patch-day">help resolve IDs via PR</a>).</div>
    <span class="badge">Patch Day</span>
  </div>

  <div class="section-head">
    <h2>CDAL ID Explorer &middot; {stats["cataloged_ids"]:,} Symbols Across {stats["ns_count"]:,} Namespaces</h2>
    <span class="sub num" id="id-count-status">Loading IDs...</span>
  </div>

  <div class="notice share-banner" id="shared-watch-banner" hidden>
    <div id="shared-watch-info"></div>
    <div style="display:flex;gap:6px;flex-wrap:wrap">
      <button type="button" class="primary" id="shared-watch-save">Save to My Tracked IDs</button>
      <button type="button" id="shared-watch-copy">Copy share link</button>
      <button type="button" id="shared-watch-close">Close shared view</button>
    </div>
  </div>

  <section class="card tracker-card" id="id-tracker-panel" aria-label="My Tracked IDs">
    <div class="tracker-head">
      <div class="tracker-title-wrap">
        <h3>My Tracked IDs</h3>
        <span class="badge num" id="tracker-count">0 tracked</span>
        <div class="tracker-stats" id="tracker-health"></div>
      </div>
      <div class="tracker-actions">
        <button type="button" class="tab-pill" id="id-tracked-only" aria-pressed="false">Tracked only</button>
        <button type="button" id="tracker-import-toggle" aria-expanded="false">Import / Backup</button>
        <button type="button" id="tracker-share-btn">Share link</button>
        <button type="button" id="tracker-publish-toggle" aria-expanded="false">Publish / Enroll</button>
        <button type="button" id="tracker-clear-btn">Clear</button>
      </div>
    </div>
    <div class="tracker-msg" id="tracker-storage-note" hidden>Browser storage is unavailable; your tracked IDs apply to this tab only and will not persist after reload.</div>
    <div class="tracker-mods-bar">
      <div class="tracker-mod-input">
        <input type="text" id="tracker-new-mod" maxlength="60" placeholder="Local mod name...">
        <button type="button" id="tracker-add-mod">Add mod label</button>
      </div>
      <label class="tracker-attach-lbl">Auto-attach on track:
        <select id="tracker-attach-mod"><option value="">(none)</option></select>
      </label>
      <div class="tracker-chips" id="tracker-mod-chips"></div>
    </div>

    <div class="tracker-drawer" id="tracker-import-drawer" hidden>
      <div class="tracker-form-grid">
        <label class="tracker-field">Paste IDs, C++ <code>require({{...}})</code>, <code>script.json</code>, <code>CDAL-ENROLL-1:...</code>, or backup JSON
          <textarea class="tracker-textarea" id="tracker-import-text" placeholder="WorldSystem::sInstance&#10;Game::Update&#10;269"></textarea>
        </label>
        <div>
          <label class="tracker-field" style="margin-bottom:10px">Attach imported IDs to local mod label (optional)
            <input type="text" id="tracker-import-mod" maxlength="60" placeholder="e.g. My Combat Mod">
          </label>
          <div style="display:flex;gap:8px;flex-wrap:wrap">
            <button type="button" class="primary" id="tracker-import-btn">Import IDs</button>
            <button type="button" id="tracker-export-backup">Export Backup JSON</button>
          </div>
          <div class="tracker-msg" id="tracker-import-msg"></div>
        </div>
      </div>
    </div>

    <div class="tracker-drawer" id="tracker-publish-drawer" hidden>
      <p style="margin:0 0 10px;font-size:12.5px;color:var(--muted)">Tracked IDs and local mod labels stay private in your browser until you share a <code>#watch=</code> link or submit an opt-in enrollment with <code>public_ids: true</code>. Once accepted, visitors who tick <strong>Show public mod tags</strong> see your mod next to its declared IDs.</p>
      <div class="tracker-form-grid">
        <label class="tracker-field">Source IDs to publish
          <select id="pub-source"></select>
        </label>
        <label class="tracker-field">Feature name (shown on status board)
          <input type="text" id="pub-feature" maxlength="60" value="Tracked IDs">
        </label>
        <label class="tracker-field">Mod name (as players know it)
          <input type="text" id="pub-name" maxlength="60" placeholder="My Mod">
        </label>
        <label class="tracker-field">Author (Nexus handle)
          <input type="text" id="pub-author" maxlength="40" placeholder="yourname">
        </label>
        <label class="tracker-field">Nexus Mods page (optional)
          <input type="text" id="pub-nexus" placeholder="https://www.nexusmods.com/crimsondesert/mods/1234">
        </label>
        <label style="display:inline-flex;align-items:center;gap:6px;font-size:12.5px;align-self:end;padding-bottom:6px">
          <input type="checkbox" id="pub-optin" checked> Show this mod on the public ID Explorer (<code>public_ids: true</code>)
        </label>
      </div>
      <div class="tracker-errors" id="pub-errors" hidden></div>
      <div class="grid-2" style="margin-bottom:0">
        <div class="code-box" style="margin-top:0">
          <div class="code-top">
            <div class="code-top-left"><span class="lang-pill">CODE</span><span>Discord <code>#mod-status</code></span></div>
            <div style="display:flex;gap:6px;align-items:center">
              <button type="button" id="pub-copy-code">Copy code</button>
              <a class="btn" id="pub-discord-link" href="{escape(discord_url)}" target="_blank" rel="noopener">Discord</a>
            </div>
          </div>
          <pre id="pub-code" style="white-space:pre-wrap;word-break:break-all"></pre>
        </div>
        <div class="code-box" style="margin-top:0">
          <div class="code-top">
            <div class="code-top-left"><span class="lang-pill">JSON</span><span>GitHub Enroll Form</span></div>
            <div style="display:flex;gap:6px;align-items:center">
              <button type="button" id="pub-copy-json">Copy JSON</button>
              <a class="btn" id="pub-github-link" href="{ENROLL_FORM_URL}" target="_blank" rel="noopener">GitHub Form</a>
            </div>
          </div>
          <pre id="pub-json"></pre>
        </div>
      </div>
    </div>
  </section>

  <div class="kind-strip" aria-label="Filter by ID kind">
    <button type="button" class="kind-chip" data-kindchip="" aria-pressed="true">All Kinds <b>{stats["cataloged_ids"]:,}</b></button>
    <button type="button" class="kind-chip" data-kindchip="function" aria-pressed="false">Functions <b>{kc["function"]:,}</b></button>
    <button type="button" class="kind-chip" data-kindchip="code" aria-pressed="false">Code Hooks <b>{kc["code"]:,}</b></button>
    <button type="button" class="kind-chip" data-kindchip="offset" aria-pressed="false">Struct Offsets <b>{kc["offset"]:,}</b></button>
    <button type="button" class="kind-chip" data-kindchip="data" aria-pressed="false">Globals / Data <b>{kc["data"]:,}</b></button>
    <button type="button" class="kind-chip" data-kindchip="vtable" aria-pressed="false">RTTI Vtables <b>{kc["vtable"]:,}</b></button>
  </div>
  <div class="toolbar">
    <input type="search" id="id-search" class="grow" placeholder="Search ID name, number (e.g. 269), or hex address (0x...). Click any row for C++/Lua snippets">
    <select id="id-build">{opts}</select>
    <select id="id-kind">
      <option value="">All kinds</option>
      <option value="function">function</option>
      <option value="code">code</option>
      <option value="data">data</option>
      <option value="vtable">vtable</option>
      <option value="offset">offset</option>
    </select>
    <select id="id-mod-filter" aria-label="Filter by mod"><option value="">All mods</option></select>
    <label style="display:inline-flex;align-items:center;gap:5px;font-size:12.5px;color:var(--muted)">
      <input type="checkbox" id="id-missing-only"> Missing / none only
    </label>
    <label style="display:inline-flex;align-items:center;gap:5px;font-size:12.5px;color:var(--muted)" title="Show mod names from enrolled mods that opted in (public_ids: true)">
      <input type="checkbox" id="id-show-public"> Show public mod tags <span class="num" id="id-public-count"></span>
    </label>
    <button type="button" id="export-csv">Export CSV</button>
    <button type="button" id="export-json">Export JSON</button>
  </div>

  <div class="tbl-wrap">
    <table>
      <thead>
        <tr><th class="track-col" title="Track ID locally in this browser">Track</th><th>ID</th><th>Name</th><th>Kind</th><th>Address / Offset</th><th>Status</th></tr>
      </thead>
      <tbody id="ids-tbody"></tbody>
    </table>
  </div>
  <div class="toolbar">
    <button type="button" id="show-more-ids" style="display:none">Show more (+500)</button>
  </div>
  <style>.extra-build.hidden-row {{ display: none; }}</style>
"""
    js = (
        f'<script src="{escape(_asset_url("game-builds.js", shell_kw.get("asset_versions")))}"></script>\n'
        f'<script>window.CDAL_EXPLORER_CFG={cfg_json};</script>\n'
    ) + """<script>
(function () {
  var data = window.CDAL_GAME_BUILDS || window.GAME_BUILDS || { ids: [], builds: [], public_mods: [] };
  var cfg = window.CDAL_EXPLORER_CFG || {};
  var STORAGE_KEY = "cdal-id-tracker-v1";

  var extraRows = document.querySelectorAll(".extra-build");
  extraRows.forEach(function (r) { r.classList.add("hidden-row"); });
  var tbtn = document.getElementById("toggle-builds");
  if (tbtn) {
    var shown = false;
    tbtn.addEventListener("click", function () {
      shown = !shown;
      extraRows.forEach(function (r) { r.classList.toggle("hidden-row", !shown); });
      tbtn.textContent = shown ? "Show newest 5 builds" : "Show all " + data.builds.length + " builds";
    });
  }

  var qEl = document.getElementById("id-search");
  var bEl = document.getElementById("id-build");
  var kEl = document.getElementById("id-kind");
  var mEl = document.getElementById("id-missing-only");
  var modEl = document.getElementById("id-mod-filter");
  var pubToggleEl = document.getElementById("id-show-public");
  var pubCountEl = document.getElementById("id-public-count");
  var tbody = document.getElementById("ids-tbody");
  var statusEl = document.getElementById("id-count-status");
  var moreBtn = document.getElementById("show-more-ids");
  var chips = document.querySelectorAll("[data-kindchip]");

  var trackedOnlyBtn = document.getElementById("id-tracked-only");
  var trackerCountEl = document.getElementById("tracker-count");
  var trackerHealthEl = document.getElementById("tracker-health");
  var storageNoteEl = document.getElementById("tracker-storage-note");
  var newModEl = document.getElementById("tracker-new-mod");
  var addModBtn = document.getElementById("tracker-add-mod");
  var attachModEl = document.getElementById("tracker-attach-mod");
  var modChipsEl = document.getElementById("tracker-mod-chips");

  var importToggleBtn = document.getElementById("tracker-import-toggle");
  var importDrawerEl = document.getElementById("tracker-import-drawer");
  var importTextEl = document.getElementById("tracker-import-text");
  var importModEl = document.getElementById("tracker-import-mod");
  var importBtn = document.getElementById("tracker-import-btn");
  var exportBackupBtn = document.getElementById("tracker-export-backup");
  var importMsgEl = document.getElementById("tracker-import-msg");

  var shareBtn = document.getElementById("tracker-share-btn");
  var clearBtn = document.getElementById("tracker-clear-btn");
  var shareBannerEl = document.getElementById("shared-watch-banner");
  var shareInfoEl = document.getElementById("shared-watch-info");
  var shareSaveBtn = document.getElementById("shared-watch-save");
  var shareCopyBtn = document.getElementById("shared-watch-copy");
  var shareCloseBtn = document.getElementById("shared-watch-close");

  var pubToggleBtn = document.getElementById("tracker-publish-toggle");
  var pubDrawerEl = document.getElementById("tracker-publish-drawer");
  var pubSourceEl = document.getElementById("pub-source");
  var pubFeatureEl = document.getElementById("pub-feature");
  var pubNameEl = document.getElementById("pub-name");
  var pubAuthorEl = document.getElementById("pub-author");
  var pubNexusEl = document.getElementById("pub-nexus");
  var pubOptinEl = document.getElementById("pub-optin");
  var pubErrorsEl = document.getElementById("pub-errors");
  var pubCodeEl = document.getElementById("pub-code");
  var pubJsonEl = document.getElementById("pub-json");
  var pubCopyCodeBtn = document.getElementById("pub-copy-code");
  var pubCopyJsonBtn = document.getElementById("pub-copy-json");
  var pubGithubLink = document.getElementById("pub-github-link");
  var pubDiscordLink = document.getElementById("pub-discord-link");

  if (cfg.discordUrl && pubDiscordLink) pubDiscordLink.href = cfg.discordUrl;

  var limit = 200;
  var expandedId = null;
  var trackedOnly = false;
  var storageOk = true;
  var sharedWatch = null;

  var idIndexByNum = {};
  var idIndexByName = {};
  var idIndexByLower = {};
  for (var idx = 0; idx < data.ids.length; idx++) {
    var rowMeta = data.ids[idx];
    idIndexByNum[rowMeta[0]] = idx;
    idIndexByName[rowMeta[1]] = idx;
    idIndexByLower[rowMeta[1].toLowerCase()] = idx;
  }

  var publicMods = Array.isArray(data.public_mods) ? data.public_mods : [];
  var publicModByKey = {};
  var publicModsById = {};
  for (var pm = 0; pm < publicMods.length; pm++) {
    var pmod = publicMods[pm];
    if (!pmod || !pmod.key) continue;
    var pSet = {};
    var pIds = Array.isArray(pmod.ids) ? pmod.ids : [];
    for (var pi = 0; pi < pIds.length; pi++) {
      var idNum = Number(pIds[pi]);
      pSet[idNum] = true;
      if (!publicModsById[idNum]) publicModsById[idNum] = [];
      publicModsById[idNum].push(pmod);
    }
    publicModByKey[pmod.key] = { mod: pmod, idSet: pSet };
  }
  if (pubCountEl) pubCountEl.textContent = "(" + publicMods.length + " opted-in)";

  function esc(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#x27;");
  }

  function safeNexusUrl(url) {
    var u = String(url || "").trim();
    return /^https:\\/\\/www\\.nexusmods\\.com\\/[^\\s<>"']+$/i.test(u) ? u : "";
  }

  function cleanLabel(s) {
    return String(s == null ? "" : s).trim().replace(/\\s+/g, " ").slice(0, 60);
  }

  function normalizeState(raw) {
    var out = { v: 1, items: {}, mods: [], showPublic: false };
    if (!raw || typeof raw !== "object") return out;
    out.showPublic = raw.showPublic === true;
    var seenMods = {};
    if (Array.isArray(raw.mods)) {
      for (var i = 0; i < raw.mods.length && out.mods.length < 100; i++) {
        var m = cleanLabel(raw.mods[i]);
        if (m && !seenMods[m]) { seenMods[m] = true; out.mods.push(m); }
      }
    }
    if (raw.items && typeof raw.items === "object") {
      Object.keys(raw.items).forEach(function (k) {
        var name = cleanLabel(k);
        if (!name) return;
        var entry = raw.items[k];
        var mods = [];
        var mSeen = {};
        var rawMods = entry && Array.isArray(entry.mods) ? entry.mods : [];
        for (var j = 0; j < rawMods.length && mods.length < 50; j++) {
          var mn = cleanLabel(rawMods[j]);
          if (mn && !mSeen[mn]) {
            mSeen[mn] = true;
            mods.push(mn);
            if (!seenMods[mn] && out.mods.length < 100) { seenMods[mn] = true; out.mods.push(mn); }
          }
        }
        out.items[name] = { mods: mods };
      });
    }
    return out;
  }

  function loadState() {
    try {
      var raw = localStorage.getItem(STORAGE_KEY);
      storageOk = true;
      return raw ? normalizeState(JSON.parse(raw)) : normalizeState(null);
    } catch (_) {
      storageOk = false;
      return normalizeState(null);
    }
  }

  var state = loadState();
  if (!storageOk && storageNoteEl) storageNoteEl.hidden = false;
  if (pubToggleEl) pubToggleEl.checked = Boolean(state.showPublic);

  function saveState() {
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(state));
      storageOk = true;
    } catch (_) {
      storageOk = false;
    }
    if (storageNoteEl) storageNoteEl.hidden = storageOk;
  }

  function encodeB64Url(str) {
    var bin = "";
    if (typeof TextEncoder !== "undefined") {
      var bytes = new TextEncoder().encode(str);
      for (var i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]);
    } else {
      bin = unescape(encodeURIComponent(str));
    }
    return btoa(bin).replace(/\\+/g, "-").replace(/\\//g, "_").replace(/=+$/, "");
  }

  function decodeB64Url(b64) {
    var norm = b64.replace(/-/g, "+").replace(/_/g, "/");
    while (norm.length % 4) norm += "=";
    var bin = atob(norm);
    if (typeof TextDecoder !== "undefined") {
      var bytes = new Uint8Array(bin.length);
      for (var i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
      return new TextDecoder().decode(bytes);
    }
    return decodeURIComponent(escape(bin));
  }

  function resolveIdToken(tok) {
    if (typeof tok === "number" && isFinite(tok)) {
      var idxN = idIndexByNum[tok];
      return idxN !== undefined ? data.ids[idxN][1] : null;
    }
    var s = String(tok == null ? "" : tok).trim();
    if (!s) return null;
    if (/^\\d+$/.test(s)) {
      var idxD = idIndexByNum[Number(s)];
      return idxD !== undefined ? data.ids[idxD][1] : null;
    }
    var idxE = idIndexByName[s];
    if (idxE !== undefined) return data.ids[idxE][1];
    var idxL = idIndexByLower[s.toLowerCase()];
    return idxL !== undefined ? data.ids[idxL][1] : null;
  }

  function parseWatchHash() {
    var h = window.location.hash || "";
    if (h.indexOf("#watch=") !== 0) return null;
    var payload = h.slice(7);
    if (!payload || payload.length > 12000) return null;
    try {
      var obj = JSON.parse(decodeB64Url(payload));
      if (!obj || typeof obj !== "object") return null;
      var names = [];
      var nameSet = {};
      var tags = {};
      function addName(nm, modLabel) {
        if (!nm) return;
        if (!nameSet[nm]) {
          if (names.length >= 1000) return;
          nameSet[nm] = true;
          names.push(nm);
        }
        if (modLabel) {
          if (!tags[nm]) tags[nm] = [];
          if (tags[nm].indexOf(modLabel) === -1) tags[nm].push(modLabel);
        }
      }
      var singleMod = cleanLabel(obj.m || "");
      if (Array.isArray(obj.ids)) {
        for (var i = 0; i < obj.ids.length && names.length < 1000; i++) {
          var r = resolveIdToken(obj.ids[i]);
          if (r) addName(r, singleMod);
        }
      }
      if (obj.tags && typeof obj.tags === "object") {
        var modKeys = Object.keys(obj.tags).slice(0, 50);
        for (var k = 0; k < modKeys.length; k++) {
          var lbl = cleanLabel(modKeys[k]);
          var arr = obj.tags[modKeys[k]];
          if (!lbl || !Array.isArray(arr)) continue;
          for (var j = 0; j < arr.length && names.length < 1000; j++) {
            var rn = resolveIdToken(arr[j]);
            if (rn) addName(rn, lbl);
          }
        }
      }
      if (!names.length) return null;
      return {
        label: singleMod || "Shared watchlist",
        names: names,
        nameSet: nameSet,
        tags: tags
      };
    } catch (_) {
      return null;
    }
  }

  function activeBuildIndex() {
    var bv = bEl.value;
    for (var i = 0; i < data.builds.length; i++) if (data.builds[i].build === bv) return i;
    return 0;
  }

  function activeBuild() {
    return data.builds[activeBuildIndex()] || { build: "", values: [] };
  }

  function previousBuild() {
    var i = activeBuildIndex();
    return i + 1 < data.builds.length ? data.builds[i + 1] : null;
  }

  function summarizeNames(names, build, prevBuild) {
    var vals = build ? (build.values || []) : [];
    var prevVals = prevBuild ? (prevBuild.values || []) : null;
    var s = { total: names.length, resolved: 0, adapted: 0, quarantined: 0, changed: 0, missing: 0, unknown: 0, lostVsPrev: 0, recoveredVsPrev: 0 };
    for (var i = 0; i < names.length; i++) {
      var idx = idIndexByName[names[i]];
      if (idx === undefined) { s.unknown++; continue; }
      var v = vals[idx] || [null, "not-found"];
      var curOk = v[0] !== null || v[1] === "adapted";
      var prevOk = prevVals && prevVals[idx] && (prevVals[idx][0] !== null || prevVals[idx][1] === "adapted");
      if (v[0] !== null) {
        s.resolved++;
      } else if (v[1] === "adapted") {
        s.adapted++;
      } else {
        if (v[1] === "quarantined") s.quarantined++;
        else if (v[1] === "changed-meaning") s.changed++;
        else s.missing++;
      }
      if (curOk && prevVals && !prevOk) s.recoveredVsPrev++;
      if (!curOk && prevOk) s.lostVsPrev++;
    }
    return s;
  }

  function isTracked(name) {
    return Object.prototype.hasOwnProperty.call(state.items, name);
  }

  function ensureLocalMod(modName) {
    var lbl = cleanLabel(modName);
    if (!lbl) return "";
    if (state.mods.indexOf(lbl) === -1 && state.mods.length < 100) state.mods.push(lbl);
    return lbl;
  }

  function toggleTrack(name) {
    if (isTracked(name)) {
      delete state.items[name];
    } else {
      var mods = [];
      var attach = attachModEl ? cleanLabel(attachModEl.value) : "";
      if (attach) {
        ensureLocalMod(attach);
        mods.push(attach);
      }
      state.items[name] = { mods: mods };
    }
    saveState();
  }

  function toggleIdMod(name, modName) {
    var lbl = ensureLocalMod(modName);
    if (!lbl) return;
    if (!isTracked(name)) state.items[name] = { mods: [lbl] };
    else {
      var arr = state.items[name].mods;
      var pos = arr.indexOf(lbl);
      if (pos === -1) arr.push(lbl);
      else arr.splice(pos, 1);
    }
    saveState();
  }

  function removeLocalMod(modName) {
    state.mods = state.mods.filter(function (m) { return m !== modName; });
    Object.keys(state.items).forEach(function (nm) {
      state.items[nm].mods = state.items[nm].mods.filter(function (m) { return m !== modName; });
    });
    if (modEl.value === "local:" + modName) modEl.value = "";
    saveState();
  }

  function idsForLocalMod(modName) {
    var out = [];
    Object.keys(state.items).forEach(function (nm) {
      if (state.items[nm].mods.indexOf(modName) !== -1) out.push(nm);
    });
    return out;
  }

  function renderTrackerPanel() {
    var trackedNames = Object.keys(state.items);
    var build = activeBuild();
    var prev = previousBuild();
    var st = summarizeNames(trackedNames, build, prev);

    trackerCountEl.textContent = st.total + " tracked";
    var pills = [];
    if (st.total > 0) {
      pills.push('<span class="badge ok">' + st.resolved + ' resolved</span>');
      if (st.adapted) pills.push('<span class="badge accent">' + st.adapted + ' adapted</span>');
      if (st.quarantined) pills.push('<button type="button" class="badge warn tracker-stat-btn" data-jump-miss="1">' + st.quarantined + ' quarantined</button>');
      if (st.changed) pills.push('<button type="button" class="badge fail tracker-stat-btn" data-jump-miss="1">' + st.changed + ' changed meaning</button>');
      if (st.missing) pills.push('<button type="button" class="badge warn tracker-stat-btn" data-jump-miss="1">' + st.missing + ' missing</button>');
      if (st.unknown) pills.push('<span class="badge">' + st.unknown + ' retired/unknown</span>');
      if (st.lostVsPrev) pills.push('<button type="button" class="badge fail tracker-stat-btn" data-jump-miss="1">-' + st.lostVsPrev + ' vs ' + esc(prev.build) + '</button>');
      if (st.recoveredVsPrev) pills.push('<span class="badge ok">+' + st.recoveredVsPrev + ' vs ' + esc(prev.build) + '</span>');
    } else {
      pills.push('<span style="font-size:12px;color:var(--muted)">Star any ID row below or import a list to track it across patches.</span>');
    }
    trackerHealthEl.innerHTML = pills.join("");
    trackerHealthEl.querySelectorAll("[data-jump-miss]").forEach(function (btn) {
      btn.addEventListener("click", function () {
        trackedOnly = true;
        trackedOnlyBtn.setAttribute("aria-pressed", "true");
        mEl.checked = true;
        render(true);
      });
    });

    if (trackedOnlyBtn) trackedOnlyBtn.setAttribute("aria-pressed", trackedOnly ? "true" : "false");

    var prevAttach = attachModEl.value;
    var attachOpts = ['<option value="">(none)</option>'];
    state.mods.forEach(function (m) {
      attachOpts.push('<option value="' + esc(m) + '">' + esc(m) + '</option>');
    });
    attachModEl.innerHTML = attachOpts.join("");
    if (state.mods.indexOf(prevAttach) !== -1) attachModEl.value = prevAttach;

    var prevModFilter = modEl.value;
    var modOpts = ['<option value="">All mods</option>'];
    if (sharedWatch) {
      modOpts.push('<option value="__shared__">Shared link: ' + esc(sharedWatch.label) + ' (' + sharedWatch.names.length + ')</option>');
    }
    if (state.mods.length) {
      modOpts.push('<optgroup label="My local mods">');
      state.mods.forEach(function (m) {
        var cnt = idsForLocalMod(m).length;
        modOpts.push('<option value="local:' + esc(m) + '">' + esc(m) + ' (' + cnt + ')</option>');
      });
      modOpts.push('</optgroup>');
    }
    if (pubToggleEl && pubToggleEl.checked && publicMods.length) {
      modOpts.push('<optgroup label="Public opted-in mods">');
      publicMods.forEach(function (pm) {
        modOpts.push('<option value="pub:' + esc(pm.key) + '">' + esc(pm.name) + ' (' + (pm.ids ? pm.ids.length : 0) + ')</option>');
      });
      modOpts.push('</optgroup>');
    }
    modEl.innerHTML = modOpts.join("");
    if ([].slice.call(modEl.options).some(function (o) { return o.value === prevModFilter; })) {
      modEl.value = prevModFilter;
    } else if (sharedWatch && prevModFilter === "__shared__") {
      modEl.value = "__shared__";
    } else {
      modEl.value = "";
    }

    if (!state.mods.length) {
      modChipsEl.innerHTML = '<span style="font-size:12px;color:var(--faint)">No local mod labels yet.</span>';
    } else {
      modChipsEl.innerHTML = state.mods.map(function (m) {
        var ids = idsForLocalMod(m);
        var ms = summarizeNames(ids, build, null);
        var avail = ms.resolved + ms.adapted;
        var dotCls = !ids.length ? "" : (ms.changed > 0 || (avail === 0 && ms.total > 0) ? "fail" : (avail === ms.total ? "ok" : "warn"));
        var pressed = modEl.value === "local:" + m ? "true" : "false";
        var tip = avail + ' / ' + ms.total + ' available on ' + (build.build || 'build') + (ms.adapted ? ' (' + ms.adapted + ' adapted)' : '');
        return '<span class="mod-chip" role="button" tabindex="0" data-modchip="' + esc(m) + '" aria-pressed="' + pressed + '" title="' +
          esc(tip) + '">' +
          '<span class="mod-dot ' + dotCls + '"></span>' +
          '<span>' + esc(m) + '</span>' +
          '<span class="num" style="color:var(--muted)">' + avail + '/' + ms.total + '</span>' +
          '<button type="button" class="mod-chip-del" data-delmod="' + esc(m) + '" title="Remove local mod label" aria-label="Remove ' + esc(m) + '">&times;</button>' +
        '</span>';
      }).join("");
      modChipsEl.querySelectorAll("[data-modchip]").forEach(function (chip) {
        function toggleModFilter(ev) {
          if (ev.target && ev.target.closest && ev.target.closest("[data-delmod]")) return;
          var mn = chip.getAttribute("data-modchip");
          var targetVal = "local:" + mn;
          modEl.value = modEl.value === targetVal ? "" : targetVal;
          refreshAll(true);
        }
        chip.addEventListener("click", toggleModFilter);
        chip.addEventListener("keydown", function (ev) {
          if (ev.key === "Enter" || ev.key === " ") { ev.preventDefault(); toggleModFilter(ev); }
        });
      });
      modChipsEl.querySelectorAll("[data-delmod]").forEach(function (delBtn) {
        delBtn.addEventListener("click", function (ev) {
          ev.stopPropagation();
          removeLocalMod(delBtn.getAttribute("data-delmod"));
          refreshAll();
        });
      });
    }

    if (sharedWatch && shareBannerEl && shareInfoEl) {
      var sws = summarizeNames(sharedWatch.names, build, prev);
      shareInfoEl.innerHTML = '<strong>Shared watchlist: ' + esc(sharedWatch.label) + '</strong> &middot; ' +
        '<span class="num">' + (sws.resolved + sws.adapted) + ' / ' + sws.total + '</span> available on <code>' + esc(build.build) + '</code>' +
        (sws.adapted ? ' &middot; ' + sws.adapted + ' adapted' : '') +
        (sws.quarantined ? ' &middot; ' + sws.quarantined + ' quarantined' : '') +
        (sws.changed ? ' &middot; ' + sws.changed + ' changed meaning' : '') +
        (sws.missing ? ' &middot; ' + sws.missing + ' missing' : '');
      shareBannerEl.hidden = false;
    } else if (shareBannerEl) {
      shareBannerEl.hidden = true;
    }

    if (!pubDrawerEl.hidden) renderPublishPreview();
  }

  function syncPublishSources(preferActiveMod) {
    var prev = pubSourceEl.value;
    var opts = ['<option value="__all__">All tracked IDs (' + Object.keys(state.items).length + ')</option>'];
    state.mods.forEach(function (m) {
      opts.push('<option value="local:' + esc(m) + '">Local mod: ' + esc(m) + ' (' + idsForLocalMod(m).length + ')</option>');
    });
    pubSourceEl.innerHTML = opts.join("");
    if (preferActiveMod && modEl.value.indexOf("local:") === 0 &&
        [].slice.call(pubSourceEl.options).some(function (o) { return o.value === modEl.value; })) {
      pubSourceEl.value = modEl.value;
    } else if (prev && [].slice.call(pubSourceEl.options).some(function (o) { return o.value === prev; })) {
      pubSourceEl.value = prev;
    } else if (modEl.value.indexOf("local:") === 0) {
      pubSourceEl.value = modEl.value;
    }
  }

  function slugify(name) {
    return String(name || "").toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 40).replace(/^-+|-+$/g, "");
  }

  function buildEnrollment() {
    var srcVal = pubSourceEl.value || "__all__";
    var names = srcVal.indexOf("local:") === 0 ? idsForLocalMod(srcVal.slice(6)) : Object.keys(state.items);
    var resolvedNames = [];
    var resolvedNums = [];
    var seen = {};
    for (var i = 0; i < names.length; i++) {
      var idx = idIndexByName[names[i]];
      if (idx === undefined) continue;
      var meta = data.ids[idx];
      if (seen[meta[1]]) continue;
      seen[meta[1]] = true;
      resolvedNames.push(meta[1]);
      resolvedNums.push(meta[0]);
    }
    var name = (pubNameEl.value || "").trim();
    var author = (pubAuthorEl.value || "").trim();
    var nexus = (pubNexusEl.value || "").trim();
    var feat = (pubFeatureEl.value || "").trim() || "Tracked IDs";
    var optIn = Boolean(pubOptinEl.checked);
    var forbidden = /[*_`~|\\[\\]<>@#\\\\\\n\\r\\t]/;
    var errors = [];
    var key = slugify(name);

    function checkText(lbl, val, maxLen) {
      if (!val) errors.push(lbl + " is empty");
      else if (val.length > maxLen) errors.push(lbl + " is longer than " + maxLen + " characters");
      else if (forbidden.test(val)) errors.push(lbl + " contains forbidden Markdown characters (* _ ` ~ | [ ] < > @ # \\\\)");
    }
    checkText("Mod name", name, 60);
    if (name && !/^[a-z0-9][a-z0-9-]{0,39}$/.test(key)) errors.push("Mod name must produce a valid key (a-z, 0-9, -)");
    checkText("Author", author, 40);
    checkText("Feature name", feat, 60);
    if (nexus && !/^https:\\/\\/www\\.nexusmods\\.com\\/crimsondesert\\/mods\\/\\d+$/.test(nexus)) {
      errors.push("Nexus URL must look like https://www.nexusmods.com/crimsondesert/mods/1234");
    }
    if (!resolvedNames.length) errors.push("Select or track at least one live CDAL ID first");

    var docPretty = { name: name || "My Mod", author: author || "author" };
    if (nexus) docPretty.nexus = nexus;
    if (optIn) docPretty.public_ids = true;
    docPretty.features = [{ name: feat, core: true, ids: resolvedNames }];

    var docCode = { key: key || "my-mod", name: name || "My Mod", author: author || "author" };
    if (nexus) docCode.nexus = nexus;
    if (optIn) docCode.public_ids = true;
    docCode.features = [{ name: feat, core: true, ids: resolvedNums }];

    var codeStr = "CDAL-ENROLL-1:" + JSON.stringify(docCode);
    var jsonStr = JSON.stringify(docPretty, null, 2);
    var tooLong = codeStr.length > 4000;
    if (tooLong) errors.push("Enrollment code is " + codeStr.length + " chars (Discord max is 4,000); use the JSON + GitHub Form instead.");
    return { errors: errors, code: tooLong ? "" : codeStr, json: jsonStr, name: name, nexus: nexus };
  }

  function renderPublishPreview() {
    syncPublishSources();
    var res = buildEnrollment();
    if (res.errors.length) {
      pubErrorsEl.hidden = false;
      pubErrorsEl.innerHTML = "<strong>Fix before submitting:</strong><ul>" + res.errors.map(function (e) { return "<li>" + esc(e) + "</li>"; }).join("") + "</ul>";
    } else {
      pubErrorsEl.hidden = true;
      pubErrorsEl.innerHTML = "";
    }
    pubCodeEl.textContent = res.code || "(Too long for Discord; copy JSON for GitHub Form)";
    pubJsonEl.textContent = res.json;
    pubCopyCodeBtn.disabled = !res.code || res.errors.length > 0;
    pubCopyJsonBtn.disabled = res.errors.length > 0;
    var baseForm = cfg.enrollFormUrl || "https://github.com/cdal-dev/CDAL/issues/new?template=enroll-mod.yml";
    var url = baseForm +
      (res.name ? "&title=" + encodeURIComponent("Enroll: " + res.name) : "") +
      (res.nexus ? "&nexus=" + encodeURIComponent(res.nexus) : "") +
      "&file=" + encodeURIComponent(res.code || res.json);
    if (url.length > 6000) {
      url = baseForm + (res.name ? "&title=" + encodeURIComponent("Enroll: " + res.name) : "") +
        (res.nexus ? "&nexus=" + encodeURIComponent(res.nexus) : "");
    }
    pubGithubLink.href = url;
  }

  function parseImportText(raw) {
    var text = String(raw || "").trim();
    var matched = [];
    var seen = {};
    var unknown = [];
    var inferredMod = "";
    var importedTagMap = null;

    function addMatched(nm, modLbl) {
      if (!nm) return false;
      if (!seen[nm]) { seen[nm] = true; matched.push(nm); }
      if (modLbl) {
        if (!importedTagMap) importedTagMap = {};
        if (!importedTagMap[nm]) importedTagMap[nm] = [];
        if (importedTagMap[nm].indexOf(modLbl) === -1) importedTagMap[nm].push(modLbl);
      }
      return true;
    }

    function fromDocObj(obj) {
      if (!obj || typeof obj !== "object") return false;
      if (obj.cdal_tracker && obj.items && typeof obj.items === "object") {
        Object.keys(obj.items).forEach(function (k) {
          var rn = resolveIdToken(k);
          var mods = obj.items[k] && Array.isArray(obj.items[k].mods) ? obj.items[k].mods : [];
          if (rn) {
            addMatched(rn, "");
            mods.forEach(function (m) { addMatched(rn, cleanLabel(m)); });
          } else {
            unknown.push(k);
          }
        });
        return true;
      }
      if (typeof obj.name === "string" && obj.name.trim()) inferredMod = cleanLabel(obj.name);
      if (Array.isArray(obj.needs_ids)) {
        obj.needs_ids.forEach(function (x) {
          var rn = resolveIdToken(x);
          if (rn) addMatched(rn, ""); else unknown.push(String(x));
        });
        return true;
      }
      if (Array.isArray(obj.features)) {
        obj.features.forEach(function (f) {
          if (f && Array.isArray(f.ids)) {
            f.ids.forEach(function (x) {
              var rn = resolveIdToken(x);
              if (rn) addMatched(rn, ""); else unknown.push(String(x));
            });
          }
        });
        return true;
      }
      if (Array.isArray(obj.ids)) {
        obj.ids.forEach(function (x) {
          var tok = x && typeof x === "object" ? (x.name || x.id) : x;
          var rn = resolveIdToken(tok);
          if (rn) addMatched(rn, ""); else if (tok != null) unknown.push(String(tok));
        });
        return true;
      }
      if (Array.isArray(obj)) {
        obj.forEach(function (x) {
          var rn = resolveIdToken(x);
          if (rn) addMatched(rn, ""); else unknown.push(String(x));
        });
        return true;
      }
      return false;
    }

    var parsedJson = false;
    var codeAt = text.indexOf("CDAL-ENROLL-1:");
    if (codeAt >= 0) {
      try {
        parsedJson = fromDocObj(JSON.parse(text.slice(codeAt + 14).trim()));
      } catch (_) {}
    } else if (text.charAt(0) === "{" || text.charAt(0) === "[") {
      try {
        parsedJson = fromDocObj(JSON.parse(text));
      } catch (_) {}
    }

    if (!parsedJson) {
      var cppRe = /cdal::ids::([A-Za-z_]\\w*(?:::[A-Za-z_]\\w*)*)/g;
      var m;
      while ((m = cppRe.exec(text)) !== null) {
        var r = resolveIdToken(m[1]);
        if (r) addMatched(r, ""); else unknown.push(m[1]);
      }
      var parts = text.split(/[\\s,;{}()\\[\\]"']+/);
      for (var i = 0; i < parts.length; i++) {
        var tok = parts[i].trim();
        if (!tok) continue;
        if (tok.indexOf("cdal::ids::") === 0) tok = tok.slice(11);
        var rn = resolveIdToken(tok);
        if (rn) addMatched(rn, "");
        else if (/^\\d+$/.test(tok) || tok.indexOf("::") !== -1) unknown.push(tok);
      }
    }

    return { matched: matched, unknown: unknown, inferredMod: inferredMod, tagMap: importedTagMap };
  }

  function syncChips() {
    var kv = kEl.value;
    chips.forEach(function (c) { c.setAttribute("aria-pressed", c.getAttribute("data-kindchip") === kv ? "true" : "false"); });
  }

  function filteredRows() {
    var build = activeBuild();
    var vals = build.values || [];
    var q = (qEl.value || "").trim().toLowerCase();
    var qHex = q.indexOf("0x") === 0 ? q.slice(2) : q;
    var kind = kEl.value;
    var miss = mEl.checked;
    var modVal = modEl.value;
    var pubSpec = modVal.indexOf("pub:") === 0 ? publicModByKey[modVal.slice(4)] : null;
    var localModName = modVal.indexOf("local:") === 0 ? modVal.slice(6) : "";
    var out = [];
    for (var i = 0; i < data.ids.length; i++) {
      var idInfo = data.ids[i];
      var idNum = idInfo[0], idName = idInfo[1], idKind = idInfo[2];
      var v = vals[i] || [null, "not-found"];
      var addr = v[0], st = v[1];
      if (kind && idKind !== kind) continue;
      if (miss && (addr !== null || st === "adapted")) continue;
      if (trackedOnly && !isTracked(idName)) continue;
      if (modVal === "__shared__") {
        if (!sharedWatch || !sharedWatch.nameSet[idName]) continue;
      } else if (localModName) {
        if (!isTracked(idName) || state.items[idName].mods.indexOf(localModName) === -1) continue;
      } else if (pubSpec) {
        if (!pubSpec.idSet[idNum]) continue;
      }
      if (q) {
        var hit = String(idNum) === q ||
                  idName.toLowerCase().indexOf(q) !== -1 ||
                  (addr && addr.toLowerCase() === qHex);
        if (!hit) continue;
      }
      out.push([idNum, idName, idKind, addr, st, i]);
    }
    return { build: build, rows: out };
  }

  function makeSnippets(r) {
    var idNum = r[0], name = r[1], kind = r[2];
    var cppSym = "cdal::ids::" + name;
    var cpp;
    if (kind === "offset") {
      cpp = 'static cdal::Feature feat{"My Mod", "Feature"};\\n' +
            'if (!feat.require({' + cppSym + '})) return;\\n' +
            'auto off = *cdal::value(' + cppSym + ');';
    } else if (kind === "function") {
      cpp = 'static cdal::hooks::FunctionHook<FnType> g_hook;\\n' +
            'static cdal::Feature feat{"My Mod", "Feature"};\\n' +
            'std::string err;\\n' +
            'if (!feat.require({' + cppSym + '})) return;\\n' +
            'if (!g_hook.install(' + cppSym + ', &my_detour, {"My Mod", 0}, &err)) feat.off(err);';
    } else if (kind === "code") {
      cpp = 'static cdal::hooks::MidHook g_mid;\\n' +
            'static cdal::Feature feat{"My Mod", "Feature"};\\n' +
            'std::string err;\\n' +
            'if (!feat.require({' + cppSym + '})) return;\\n' +
            'g_mid = cdal::hooks::MidHook::create(' + cppSym + ', [](cdal_context& ctx) {}, {"My Mod", 0}, &err);\\n' +
            'if (!g_mid) feat.off(err);';
    } else {
      cpp = 'static cdal::Feature feat{"My Mod", "Feature"};\\n' +
            'if (!feat.require({' + cppSym + '})) return;\\n' +
            'uintptr_t addr = cdal::address(' + cppSym + '); // ID ' + idNum;
    }
    var lua = kind === "offset"
      ? 'local off = cdal.value("' + name + '")\\nbsx.log(string.format("%s = 0x%X", "' + name + '", off or 0))'
      : 'local addr, reason = cdal.address("' + name + '")\\nif not addr then bsx.log("Unavailable: " .. tostring(reason)) end';
    return { cpp: cpp, lua: lua };
  }

  function renderDrawer(r, rowIndex, build) {
    var idNum = r[0], name = r[1], curStatus = r[4], dataIdx = r[5];
    var curBuild = build || activeBuild();
    var adp = curBuild.adapters ? curBuild.adapters[String(idNum)] : null;
    var rep = curBuild.replacements ? curBuild.replacements[String(idNum)] : null;
    var tracked = isTracked(name);
    var localTags = tracked ? state.items[name].mods : [];
    var showPub = Boolean(pubToggleEl && pubToggleEl.checked);
    var pubList = showPub ? (publicModsById[idNum] || []) : [];

    var modToggles = state.mods.map(function (m) {
      var on = localTags.indexOf(m) !== -1;
      return '<button type="button" class="tab-pill drawer-mod-toggle" data-idname="' + esc(name) + '" data-mod="' + esc(m) + '" aria-pressed="' + (on ? "true" : "false") + '">' + esc(m) + '</button>';
    }).join("");

    var pubHtml = "";
    if (pubList.length) {
      pubHtml = '<div class="drawer-pub-list"><span>Publicly declared by:</span>' + pubList.map(function (pm) {
        var safeUrl = safeNexusUrl(pm.nexus);
        var label = esc(pm.name) + (pm.author ? ' <span style="color:var(--faint)">by ' + esc(pm.author) + '</span>' : '');
        return safeUrl
          ? '<a class="badge" href="' + esc(safeUrl) + '" target="_blank" rel="noopener">' + label + '</a>'
          : '<span class="badge">' + label + '</span>';
      }).join("") + '</div>';
    }

    var relHtml = "";
    if (adp) {
      relHtml = '<div class="drawer-rel-box adapted">' +
        '<strong>Contract adapter' + (adp.kind ? ' (<code>' + esc(adp.kind) + '</code>)' : '') + ':</strong>' +
        '<span>Redirects on <code>' + esc(curBuild.build) + '</code> to</span>' +
        '<button type="button" class="jump-id-btn" data-jump-id="' + adp.target + '"><code>' + esc(adp.name) + '</code> (ID ' + adp.target + ')</button>' +
        '<span>' + (adp.reason ? esc(adp.reason) + ' ' : '') + '(handled automatically by an updated <code>cdal.dll</code>).</span>' +
      '</div>';
    } else if (rep) {
      relHtml = '<div class="drawer-rel-box replaced">' +
        '<strong>Replacement ID:</strong>' +
        '<button type="button" class="jump-id-btn" data-jump-id="' + rep.target + '"><code>' + esc(rep.name) + '</code> (ID ' + rep.target + ')</button>' +
        '<span>(' + (rep.available ? 'available on ' : 'also unavailable on ') + esc(curBuild.build) + '; new contracts use a new ID and name).</span>' +
      '</div>';
    } else if (curStatus === "changed-meaning") {
      relHtml = '<div class="drawer-rel-box replaced">' +
        '<strong>Changed meaning:</strong>' +
        '<span>The game changed what this place does on <code>' + esc(curBuild.build) + '</code>, and no replacement ID is linked yet. New contracts always get a new ID number and a different name.</span>' +
      '</div>';
    }

    var histHtml = data.builds.slice(0, 5).map(function (b) {
      var bv = (b.values && b.values[dataIdx]) ? b.values[dataIdx] : [null, "not-found"];
      var cls = bv[0] !== null ? "ok" : (bv[1] === "adapted" ? "accent" : (bv[1] === "changed-meaning" ? "fail" : "warn"));
      var stText = bv[0] !== null ? ("0x" + bv[0]) : bv[1];
      return '<span class="build-hist-pill"><strong>' + esc(b.game_version || b.build) + '</strong><code>' + esc(b.build) + '</code><span class="badge ' + cls + '">' + esc(stText) + '</span></span>';
    }).join("");

    var snips = makeSnippets(r);
    return "<tr class='id-drawer'><td colspan='6'>" +
      "<div class='drawer-track-bar'>" +
        "<button type='button' class='tab-pill drawer-track-btn' data-idname='" + esc(name) + "' aria-pressed='" + (tracked ? "true" : "false") + "'>" + (tracked ? "&#9733; Tracked" : "&#9734; Track ID") + "</button>" +
        modToggles +
        "<form class='tracker-mod-input drawer-new-mod-form' data-idname='" + esc(name) + "' style='margin-left:auto'>" +
          "<input type='text' class='drawer-new-mod-input' maxlength='60' placeholder='Attach new mod label...'>" +
          "<button type='submit'>+ Tag</button>" +
        "</form>" +
      "</div>" +
      pubHtml +
      relHtml +
      "<div class='build-hist-strip'>" + histHtml + "</div>" +
      "<div class='grid-2' style='margin-bottom:0'>" +
        "<div class='code-box' style='margin-top:0'><div class='code-top'><div class='code-top-left'><span class='lang-pill'>C++</span><span>Feature guard &amp; hook</span></div><button type='button' class='cp-snip' data-lang='cpp' data-idx='" + rowIndex + "'>Copy</button></div><pre>" + window.cdalHighlight(snips.cpp, "cpp") + "</pre></div>" +
        "<div class='code-box' style='margin-top:0'><div class='code-top'><div class='code-top-left'><span class='lang-pill'>Lua</span><span>Runtime lookup</span></div><button type='button' class='cp-snip' data-lang='lua' data-idx='" + rowIndex + "'>Copy</button></div><pre>" + window.cdalHighlight(snips.lua, "lua") + "</pre></div>" +
      "</div></td></tr>";
  }

  function render(resetLimit) {
    if (resetLimit) limit = 200;
    var res = filteredRows();
    var rows = res.rows;
    var show = rows.slice(0, limit);
    var showPub = Boolean(pubToggleEl && pubToggleEl.checked);
    var buildAdapters = res.build.adapters || {};
    var buildReps = res.build.replacements || {};
    var html = [];
    for (var i = 0; i < show.length; i++) {
      var r = show[i];
      var idNum = r[0], idName = r[1], idKind = r[2], addr = r[3], st = r[4];
      var tracked = isTracked(idName);
      var localMods = tracked ? state.items[idName].mods : [];
      var pubList = showPub ? (publicModsById[idNum] || []) : [];

      var tagsHtml = "";
      if (localMods.length || pubList.length) {
        tagsHtml = '<div class="id-tags">' +
          localMods.map(function (m) {
            return '<button type="button" class="id-tag-local" data-filter-local="' + esc(m) + '" title="Filter by local mod">' + esc(m) + '</button>';
          }).join("") +
          pubList.map(function (pm) {
            return '<button type="button" class="id-tag-pub" data-filter-pub="' + esc(pm.key) + '" title="Public mod by ' + esc(pm.author || "author") + '">' + esc(pm.name) + '</button>';
          }).join("") +
        '</div>';
      }

      var badgeCls = st === "verified" || st === "found" ? "ok" : (st === "adapted" ? "accent" : (st === "changed-meaning" ? "fail" : "warn"));
      var adp = buildAdapters[String(idNum)];
      var rep = buildReps[String(idNum)];
      var addrCell;
      if (addr !== null) {
        addrCell = "<code>0x" + esc(addr) + "</code>";
      } else if (st === "adapted" && adp) {
        addrCell = "<button type='button' class='jump-id-btn' data-jump-id='" + adp.target + "' title='Jump to adapter target " + esc(adp.name) + "'>via ID " + adp.target + "</button>";
      } else if (st === "changed-meaning" && rep) {
        addrCell = "<span style='color:var(--faint)'>none</span> <button type='button' class='jump-id-btn' data-jump-id='" + rep.target + "' title='Jump to replacement " + esc(rep.name) + "'>use ID " + rep.target + "</button>";
      } else {
        addrCell = '<span style="color:var(--faint)">none</span>';
      }
      html.push(
        "<tr class='clickable-row' data-idrow='" + idNum + "'>" +
          "<td class='track-col'><button type='button' class='track-btn' data-track='" + esc(idName) + "' aria-pressed='" + (tracked ? "true" : "false") + "' aria-label='" + (tracked ? "Untrack " : "Track ") + esc(idName) + "' title='" + (tracked ? "Untrack ID" : "Track ID locally") + "'>" + (tracked ? "&#9733;" : "&#9734;") + "</button></td>" +
          "<td class='num'>" + idNum + "</td>" +
          "<td><code>" + esc(idName) + "</code>" + tagsHtml + "</td>" +
          "<td>" + esc(idKind) + "</td>" +
          "<td>" + addrCell + "</td>" +
          "<td><span class='badge " + badgeCls + "'>" + esc(st === "quarantined" ? "quarantined (under review)" : st) + "</span></td>" +
        "</tr>"
      );
      if (expandedId === idNum) html.push(renderDrawer(r, i, res.build));
    }
    tbody.innerHTML = html.join("") || "<tr><td colspan='6' style='color:var(--muted)'>No matching IDs.</td></tr>";

    tbody.querySelectorAll("[data-idrow]").forEach(function (tr) {
      tr.addEventListener("click", function () {
        var idn = Number(tr.getAttribute("data-idrow"));
        expandedId = expandedId === idn ? null : idn;
        render(false);
      });
    });
    tbody.querySelectorAll("[data-track]").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        toggleTrack(btn.getAttribute("data-track"));
        refreshAll(false);
      });
    });
    tbody.querySelectorAll("[data-filter-local]").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        modEl.value = "local:" + btn.getAttribute("data-filter-local");
        refreshAll(true);
      });
    });
    tbody.querySelectorAll("[data-filter-pub]").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        modEl.value = "pub:" + btn.getAttribute("data-filter-pub");
        refreshAll(true);
      });
    });
    tbody.querySelectorAll(".drawer-track-btn").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        toggleTrack(btn.getAttribute("data-idname"));
        refreshAll(false);
      });
    });
    tbody.querySelectorAll(".drawer-mod-toggle").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        toggleIdMod(btn.getAttribute("data-idname"), btn.getAttribute("data-mod"));
        refreshAll(false);
      });
    });
    tbody.querySelectorAll(".drawer-new-mod-form").forEach(function (form) {
      form.addEventListener("submit", function (ev) {
        ev.preventDefault();
        ev.stopPropagation();
        var inp = form.querySelector(".drawer-new-mod-input");
        var lbl = cleanLabel(inp ? inp.value : "");
        if (!lbl) return;
        toggleIdMod(form.getAttribute("data-idname"), lbl);
        refreshAll(false);
      });
      form.addEventListener("click", function (ev) { ev.stopPropagation(); });
    });
    tbody.querySelectorAll(".cp-snip").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        var r = show[Number(btn.getAttribute("data-idx"))];
        if (!r) return;
        var snips = makeSnippets(r);
        window.cdalCopyText(btn, btn.getAttribute("data-lang") === "cpp" ? snips.cpp : snips.lua);
      });
    });
    tbody.querySelectorAll("[data-jump-id]").forEach(function (btn) {
      btn.addEventListener("click", function (ev) {
        ev.stopPropagation();
        var tid = Number(btn.getAttribute("data-jump-id"));
        if (!tid) return;
        qEl.value = String(tid);
        kEl.value = "";
        syncChips();
        mEl.checked = false;
        trackedOnly = false;
        modEl.value = "";
        expandedId = tid;
        refreshAll(true);
        var targetRow = tbody.querySelector("[data-idrow='" + tid + "']");
        if (targetRow && targetRow.scrollIntoView) targetRow.scrollIntoView({ block: "center" });
      });
    });
    statusEl.textContent = "Showing " + show.length.toLocaleString() + " of " + rows.length.toLocaleString() +
      " matching IDs" + (res.build.build ? " on " + res.build.build : "") + " (click any row for code)";
    moreBtn.style.display = rows.length > limit ? "" : "none";
  }

  function refreshAll(resetLimit) {
    renderTrackerPanel();
    render(resetLimit);
  }

  function addNewLocalMod() {
    var lbl = cleanLabel(newModEl.value);
    if (!lbl) return;
    ensureLocalMod(lbl);
    if (attachModEl) attachModEl.value = lbl;
    newModEl.value = "";
    saveState();
    refreshAll(false);
    if (attachModEl) attachModEl.value = lbl;
  }

  if (addModBtn) addModBtn.addEventListener("click", addNewLocalMod);
  if (newModEl) newModEl.addEventListener("keydown", function (ev) {
    if (ev.key === "Enter") { ev.preventDefault(); addNewLocalMod(); }
  });

  if (trackedOnlyBtn) {
    trackedOnlyBtn.addEventListener("click", function () {
      trackedOnly = !trackedOnly;
      refreshAll(true);
    });
  }

  if (importToggleBtn) {
    importToggleBtn.addEventListener("click", function () {
      var open = importDrawerEl.hidden;
      importDrawerEl.hidden = !open;
      importToggleBtn.setAttribute("aria-expanded", open ? "true" : "false");
    });
  }

  function prefillPubName() {
    var srcVal = pubSourceEl ? pubSourceEl.value : "";
    if (pubNameEl && !pubNameEl.value.trim() && srcVal.indexOf("local:") === 0) {
      pubNameEl.value = srcVal.slice(6);
    }
  }

  if (pubToggleBtn) {
    pubToggleBtn.addEventListener("click", function () {
      var open = pubDrawerEl.hidden;
      pubDrawerEl.hidden = !open;
      pubToggleBtn.setAttribute("aria-expanded", open ? "true" : "false");
      if (open) {
        syncPublishSources(true);
        prefillPubName();
        renderPublishPreview();
      }
    });
  }

  if (importBtn) {
    importBtn.addEventListener("click", function () {
      var parsed = parseImportText(importTextEl.value);
      if (!parsed.matched.length) {
        importMsgEl.textContent = "No matching live CDAL IDs found in the pasted text.";
        return;
      }
      var targetMod = cleanLabel(importModEl.value) || parsed.inferredMod;
      if (targetMod) ensureLocalMod(targetMod);
      var added = 0;
      parsed.matched.forEach(function (nm) {
        if (!isTracked(nm)) { state.items[nm] = { mods: [] }; added++; }
        if (targetMod && state.items[nm].mods.indexOf(targetMod) === -1) state.items[nm].mods.push(targetMod);
        if (parsed.tagMap && parsed.tagMap[nm]) {
          parsed.tagMap[nm].forEach(function (lbl) {
            ensureLocalMod(lbl);
            if (state.items[nm].mods.indexOf(lbl) === -1) state.items[nm].mods.push(lbl);
          });
        }
      });
      saveState();
      var note = "Imported " + parsed.matched.length + " IDs (" + added + " newly tracked).";
      if (parsed.unknown.length) note += " Ignored " + parsed.unknown.length + " unrecognized entries.";
      importMsgEl.textContent = note;
      refreshAll(true);
    });
  }

  function currentSharePayload() {
    var modVal = modEl.value;
    var payload;
    if (modVal.indexOf("local:") === 0) {
      var m = modVal.slice(6);
      var ids = [];
      idsForLocalMod(m).forEach(function (nm) {
        var idx = idIndexByName[nm];
        if (idx !== undefined) ids.push(data.ids[idx][0]);
      });
      payload = { v: 1, m: m, ids: ids };
    } else {
      var allNames = Object.keys(state.items);
      var idsAll = [];
      var tags = {};
      allNames.forEach(function (nm) {
        var idx = idIndexByName[nm];
        if (idx === undefined) return;
        var num = data.ids[idx][0];
        idsAll.push(num);
        state.items[nm].mods.forEach(function (m) {
          if (!tags[m]) tags[m] = [];
          tags[m].push(num);
        });
      });
      payload = { v: 1, ids: idsAll };
      if (Object.keys(tags).length) payload.tags = tags;
    }
    return payload;
  }

  if (shareBtn) {
    shareBtn.addEventListener("click", function () {
      var payload = currentSharePayload();
      if (!payload.ids.length) {
        shareBtn.textContent = "Track live IDs first";
        setTimeout(function () { shareBtn.textContent = "Share link"; }, 1400);
        return;
      }
      var base = window.location.href.split("#")[0];
      var url = base + "#watch=" + encodeB64Url(JSON.stringify(payload));
      window.cdalCopyText(shareBtn, url);
    });
  }

  var clearArmed = false;
  var clearTimer = null;
  if (clearBtn) {
    clearBtn.addEventListener("click", function () {
      if (!Object.keys(state.items).length && !state.mods.length) return;
      if (!clearArmed) {
        clearArmed = true;
        clearBtn.textContent = "Confirm clear?";
        if (clearTimer) clearTimeout(clearTimer);
        clearTimer = setTimeout(function () {
          clearArmed = false;
          clearBtn.textContent = "Clear";
        }, 3000);
        return;
      }
      clearArmed = false;
      if (clearTimer) clearTimeout(clearTimer);
      clearBtn.textContent = "Clear";
      state.items = {};
      state.mods = [];
      trackedOnly = false;
      if (modEl.value.indexOf("local:") === 0) modEl.value = "";
      saveState();
      refreshAll(true);
    });
  }

  if (shareSaveBtn) {
    shareSaveBtn.addEventListener("click", function () {
      if (!sharedWatch) return;
      sharedWatch.names.forEach(function (nm) {
        if (!isTracked(nm)) state.items[nm] = { mods: [] };
        var lbls = sharedWatch.tags[nm] || [];
        lbls.forEach(function (lbl) {
          ensureLocalMod(lbl);
          if (state.items[nm].mods.indexOf(lbl) === -1) state.items[nm].mods.push(lbl);
        });
      });
      saveState();
      sharedWatch = null;
      if (modEl.value === "__shared__") modEl.value = "";
      if (history.replaceState) history.replaceState(null, "", window.location.pathname + window.location.search);
      else window.location.hash = "";
      refreshAll(true);
    });
  }

  if (shareCopyBtn) {
    shareCopyBtn.addEventListener("click", function () {
      window.cdalCopyText(shareCopyBtn, window.location.href);
    });
  }

  if (shareCloseBtn) {
    shareCloseBtn.addEventListener("click", function () {
      sharedWatch = null;
      if (modEl.value === "__shared__") modEl.value = "";
      if (history.replaceState) history.replaceState(null, "", window.location.pathname + window.location.search);
      else window.location.hash = "";
      refreshAll(true);
    });
  }

  if (pubSourceEl) {
    pubSourceEl.addEventListener("change", function () {
      prefillPubName();
      renderPublishPreview();
    });
  }
  [pubFeatureEl, pubNameEl, pubAuthorEl, pubNexusEl, pubOptinEl].forEach(function (el) {
    if (!el) return;
    el.addEventListener("input", renderPublishPreview);
    el.addEventListener("change", renderPublishPreview);
  });
  if (pubCopyCodeBtn) pubCopyCodeBtn.addEventListener("click", function () {
    var res = buildEnrollment();
    if (res.code) window.cdalCopyText(pubCopyCodeBtn, res.code);
  });
  if (pubCopyJsonBtn) pubCopyJsonBtn.addEventListener("click", function () {
    var res = buildEnrollment();
    window.cdalCopyText(pubCopyJsonBtn, res.json);
  });

  chips.forEach(function (c) {
    c.addEventListener("click", function () {
      kEl.value = c.getAttribute("data-kindchip");
      syncChips();
      render(true);
    });
  });
  qEl.addEventListener("input", function () { render(true); });
  bEl.addEventListener("change", function () { refreshAll(true); });
  kEl.addEventListener("change", function () { syncChips(); render(true); });
  mEl.addEventListener("change", function () { render(true); });
  modEl.addEventListener("change", function () { refreshAll(true); });
  if (pubToggleEl) {
    pubToggleEl.addEventListener("change", function () {
      state.showPublic = Boolean(pubToggleEl.checked);
      if (!state.showPublic && modEl.value.indexOf("pub:") === 0) modEl.value = "";
      saveState();
      refreshAll(true);
    });
  }
  moreBtn.addEventListener("click", function () { limit += 500; render(false); });

  function download(name, mime, text) {
    var blob = new Blob([text], { type: mime });
    var a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = name;
    document.body.appendChild(a);
    a.click();
    setTimeout(function () { URL.revokeObjectURL(a.href); document.body.removeChild(a); }, 500);
  }

  if (exportBackupBtn) {
    exportBackupBtn.addEventListener("click", function () {
      var backup = { cdal_tracker: 1, exported_at: new Date().toISOString(), mods: state.mods, items: state.items };
      download("cdal-tracked-ids.json", "application/json", JSON.stringify(backup, null, 2));
    });
  }

  document.getElementById("export-csv").addEventListener("click", function () {
    var res = filteredRows();
    var lines = ["id,name,kind,address,status"];
    for (var i = 0; i < res.rows.length; i++) {
      var r = res.rows[i];
      lines.push([r[0], '"' + r[1].replace(/"/g, '""') + '"', r[2], r[3] ? "0x" + r[3] : "", r[4]].join(","));
    }
    download("cdal-ids-" + (res.build.build || "empty") + ".csv", "text/csv;charset=utf-8", lines.join("\\n"));
  });

  document.getElementById("export-json").addEventListener("click", function () {
    var res = filteredRows();
    var buildAdapters = res.build.adapters || {};
    var buildReps = res.build.replacements || {};
    var payload = {
      build: res.build.build,
      game_version: res.build.game_version,
      pe_timestamp: res.build.pe_timestamp,
      size_of_image: res.build.size_of_image,
      exe_sha256: res.build.exe_sha256,
      ids: res.rows.map(function (r) {
        var obj = { id: r[0], name: r[1], kind: r[2], address: r[3] ? "0x" + r[3] : null, status: r[4] };
        var adp = buildAdapters[String(r[0])];
        var rep = buildReps[String(r[0])];
        if (adp) obj.adapted_to = { id: adp.target, name: adp.name, kind: adp.kind };
        if (rep) obj.replaced_by = { id: rep.target, name: rep.name, available: rep.available };
        return obj;
      })
    };
    download("cdal-ids-" + (res.build.build || "empty") + ".json", "application/json", JSON.stringify(payload, null, 2));
  });

  function applyWatchHash() {
    sharedWatch = parseWatchHash();
    renderTrackerPanel();
    if (sharedWatch) modEl.value = "__shared__";
    render(true);
  }

  window.addEventListener("hashchange", applyWatchHash);
  window.addEventListener("storage", function (ev) {
    if (ev.key === STORAGE_KEY) {
      state = loadState();
      if (pubToggleEl) pubToggleEl.checked = Boolean(state.showPublic);
      refreshAll(false);
    }
  });

  applyWatchHash();
})();
</script>"""
    return _shell_page(
        "game-builds.html",
        "Game Builds & CDAL IDs",
        "Build fingerprints & resolved CDAL symbol addresses",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _build_lua_api(api: dict, stats: dict, **shell_kw) -> str:
    counts = api.get("counts") or {}
    fn_cnt = counts.get("functions", len(api.get("functions") or []))
    ev_cnt = counts.get("events", len(api.get("events") or []))
    cls_cnt = counts.get("classes", len(api.get("classes") or []))
    alias_cnt = len(api.get("aliases") or {})

    body = f"""
  <div class="notice">
    <div><strong>BSX Lua Reference:</strong> Parsed live from <code>bsx/lua/types/bsx.lua</code>: structured namespaces, parameter tables, call examples, manifest permissions, and documented limitations.</div>
    <div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap">
      <span class="badge num">{fn_cnt} functions &middot; {ev_cnt} events &middot; {cls_cnt} classes</span>
      <a class="btn" href="report-api.html" style="font-size:12px;padding:4px 10px">Report API issue</a>
    </div>
  </div>

  <div class="toolbar">
    <div class="pill-row">
      <button type="button" class="tab-pill" data-akind="functions" aria-pressed="true">Functions ({fn_cnt})</button>
      <button type="button" class="tab-pill" data-akind="events" aria-pressed="false">Events ({ev_cnt})</button>
      <button type="button" class="tab-pill" data-akind="classes" aria-pressed="false">Classes ({cls_cnt})</button>
      <button type="button" class="tab-pill" data-akind="aliases" aria-pressed="false">Aliases ({alias_cnt})</button>
    </div>
    <input type="search" id="api-search" class="grow" placeholder="Search functions, events, classes, params (e.g. listbox, items.search, vfx, hit)...">
  </div>

  <div class="toolbar" id="api-fn-filters">
    <div class="pill-row">
      <button type="button" class="tab-pill" data-atier="" aria-pressed="true">All tiers</button>
      <button type="button" class="tab-pill" data-atier="safe" aria-pressed="false">Safe</button>
      <button type="button" class="tab-pill" data-atier="changes" aria-pressed="false">Changes</button>
      <button type="button" class="tab-pill" data-atier="native" aria-pressed="false">Native</button>
    </div>
    <select id="api-minver" aria-label="Lua API version">
      <option value="0">All Lua API versions</option>
      <option value="3">Lua API 1-3</option>
      <option value="5">Lua API 4-5</option>
      <option value="7">Lua API 6-7</option>
      <option value="8">Lua API 8</option>
    </select>
    <span class="num" id="api-showing" style="font-size:12px;color:var(--muted);margin-left:auto"></span>
  </div>

  <div class="api-layout">
    <aside class="ns-side" aria-label="API Browser">
      <div class="ns-title" id="ns-side-title">Namespaces</div>
      <div id="ns-list"></div>
    </aside>
    <section id="api-results"></section>
  </div>
"""
    js = f'<script src="{escape(_asset_url("lua-api.js", shell_kw.get("asset_versions")))}"></script>\n' + """<script>
(function () {
  var API = window.CDAL_LUA_API || window.BSX_LUA_API || { counts: {}, categories: [], functions: [], events: [], classes: [], aliases: {} };
  API.functions = API.functions || [];
  API.events = API.events || [];
  API.classes = API.classes || [];
  API.aliases = API.aliases || {};
  var kind = "functions", tier = "", ns = "", evGroup = "", clsGroup = "", minVer = 0, pageCap = 80;
  var nsList = document.getElementById("ns-list");
  var nsTitle = document.getElementById("ns-side-title");
  var resEl = document.getElementById("api-results");
  var searchEl = document.getElementById("api-search");
  var showingEl = document.getElementById("api-showing");
  var fnFilters = document.getElementById("api-fn-filters");
  var verEl = document.getElementById("api-minver");

  var classMap = {};
  API.classes.forEach(function (c) { classMap[c.name] = c; });

  var NS_GROUPS = [
    { label: "Core & Lifecycle", list: ["bsx", "bsx.memory", "bsx.system", "bsx.fs", "bsx.save", "bsx.bus", "bsx.mods", "config", "json", "handle", "cdal"] },
    { label: "UI, Overlay & Media", list: ["bsx.ui", "bsx.ui.panel", "bsx.draw", "bsx.audio", "bsx.tween", "game.ui", "game.input", "game.audio", "game.render"] },
    { label: "Player, Items & Combat", list: ["game", "game.items", "game.categories", "game.inventory", "game.equipment", "game.stats", "game.characters", "game.skills", "game.buffs", "game.combat", "game.gameplay", "game.hooks", "game.tweaks", "game.request"] },
    { label: "World, Camera, VFX & Movement", list: ["game.world", "game.weather", "game.camera", "game.movement", "game.actors", "game.appearance", "game.vfx", "vfx_handle"] },
    { label: "World Systems (API 6-8)", list: ["game.quests", "game.stores", "game.craft_tools", "game.recipes", "game.factions", "game.fishing", "game.pets", "game.mounts", "game.minigames", "game.interaction"] },
    { label: "Low-Level / Native", list: ["mem", "pack", "rule", "game_hook"] }
  ];
  var nsOrder = {};
  var orderIdx = 0;
  NS_GROUPS.forEach(function (g) { g.list.forEach(function (n) { nsOrder[n] = orderIdx++; }); });

  var orderedFunctions = API.functions.slice().sort(function (a, b) {
    var oa = nsOrder.hasOwnProperty(a.category) ? nsOrder[a.category] : 999;
    var ob = nsOrder.hasOwnProperty(b.category) ? nsOrder[b.category] : 999;
    if (oa !== ob) return oa - ob;
    return a.name.localeCompare(b.name);
  });

  var EV_GROUPS = {
    "Lifecycle & Saves": { plugins_loaded:1, title_screen:1, frame:1, save_load:1, save_load_after:1, save_loaded:1, load_request:1, load_request_after:1, world_ready:1, movie:1, movie_after:1 },
    "Combat & Stats": { hit:1, death:1, revive:1, battle_state:1, battle_state_after:1, stat_change:1, combat_damage:1, attack_hit:1, kill:1, just_action:1, groggy_changed:1, buff_applied:1, buff_removed:1 },
    "Inventory & Equipment": { equip:1, equip_after:1, equip_applied:1, unequip:1, unequip_after:1, unequip_applied:1, weapon_swap:1, weapon_swap_after:1, weapon_draw:1, quick_slot_use:1, quick_slot_use_after:1, loot_pickup:1 },
    "World, Input & Systems": { key:1, gamepad:1, zone_changed:1, weather_changed:1, fishing_result:1, skill_learned:1, skill_reset:1, pet_summoned:1, quest_dialogue:1, journal_unlocked:1, minigame_record:1, boss_rush_event:1, interaction_request:1, interaction_received:1, interaction_result:1 }
  };
  function eventDomain(name) {
    for (var k in EV_GROUPS) if (EV_GROUPS[k][name]) return k;
    return "World, Input & Systems";
  }

  function classDomain(name) {
    if (/Event$/.test(name)) return "Event Payloads";
    if (/^Bsx(Ui|Draw|Audio|Tween|Handle|Panel)/.test(name) || /Theme|Panel/.test(name)) return "UI, Draw & Media";
    if (/Item|Inventory|Equip|Stat|Actor|Player|Category|Character|Skill|Buff|Tweak|Rule|Mod|Fs|Save|Config|Bus|Json|Memory/.test(name)) return "Player, Items & Core";
    return "World, Camera & Systems";
  }

  function esc(s) {
    return String(s || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
  }

  function tierBadge(t) {
    if (t === "safe") return '<span class="badge ok">Safe</span>';
    if (t === "changes") return '<span class="badge warn">Changes</span>';
    return '<span class="badge fail">Native</span>';
  }

  var nsCounts = {};
  API.functions.forEach(function (f) { nsCounts[f.category] = (nsCounts[f.category] || 0) + 1; });

  function sampleArg(p) {
    var n = (p.name || "").replace(/\\?$/, "");
    var t = (p.type || "").toLowerCase();
    if (t.indexOf("fun(") !== -1) return "function(...) end";
    if (t.indexOf("boolean") !== -1) return "true";
    if (t.indexOf("integer") !== -1 || t.indexOf("number") !== -1) return "1";
    if (t.indexOf("[]") !== -1) return '{ "item_1" }';
    if (t.indexOf("table") !== -1 || t.indexOf("{") !== -1) return "{ }";
    if (t.indexOf("string") !== -1) return '"' + (n || "value") + '"';
    return n || "arg";
  }

  function makeFnSnippet(f) {
    var args = (f.params || []).filter(function (p) { return (p.name || "").slice(-1) !== "?"; }).map(sampleArg);
    var call = f.name + "(" + args.join(", ") + ")";
    var hasRet = f.returns && f.returns.length;
    if (!hasRet) return call;
    var r0 = f.returns[0].name || "res";
    var lhs = f.returns.length > 1 ? "local " + r0 + ", err" : "local " + r0;
    return lhs + " = " + call;
  }

  function makeManifestSnippet(f) {
    var req = f.requires || {};
    var obj = { name: "My Mod", lua_api: req.minApi || 1 };
    if (req.changes) obj.changes = true;
    if (req.native) obj.native = true;
    if (req.uses && req.uses.length) obj.uses = req.uses;
    return JSON.stringify(obj, null, 2);
  }

  function renderParamTable(params, returns, isFields) {
    if ((!params || !params.length) && (!returns || !returns.length)) return "";
    var headCol = isFields ? "Field" : "Parameter / Return";
    var rows = [];
    (params || []).forEach(function (p) {
      rows.push("<tr><td class='p-name'>" + esc(p.name) + "</td><td class='p-type'>" +
        window.cdalHighlight(p.type || "any", "sig") + "</td><td class='p-doc'>" + esc(p.doc || "") + "</td></tr>");
    });
    (returns || []).forEach(function (r) {
      rows.push("<tr><td class='p-ret'>&rarr; " + esc(r.name || "return") + "</td><td class='p-type'>" +
        window.cdalHighlight(r.type || "any", "sig") + "</td><td class='p-doc'>" + esc(r.doc || "") + "</td></tr>");
    });
    return "<table class='param-tbl'><thead><tr><th>" + headCol + "</th><th>Type</th><th>Description</th></tr></thead><tbody>" +
      rows.join("") + "</tbody></table>";
  }

  function renderSidebar() {
    if (kind === "aliases") {
      nsList.parentElement.style.display = "none";
      document.querySelector(".api-layout").style.gridTemplateColumns = "1fr";
      return;
    }
    nsList.parentElement.style.display = "";
    document.querySelector(".api-layout").style.gridTemplateColumns = "";

    var html = [];
    if (kind === "functions") {
      nsTitle.textContent = "Function Namespaces (" + Object.keys(nsCounts).length + ")";
      html.push('<button type="button" class="ns-btn" data-ns="" aria-current="' + (ns === "" ? "true" : "false") +
        '"><span>All namespaces</span><span class="cnt">' + API.functions.length + '</span></button>');
      var seen = {};
      NS_GROUPS.forEach(function (g) {
        var btns = [];
        g.list.forEach(function (n) {
          if (!nsCounts[n]) return;
          seen[n] = true;
          btns.push('<button type="button" class="ns-btn" data-ns="' + esc(n) + '" aria-current="' +
            (ns === n ? "true" : "false") + '"><span>' + esc(n) + '</span><span class="cnt">' + nsCounts[n] + '</span></button>');
        });
        if (btns.length) html.push('<div class="ns-group-title">' + esc(g.label) + '</div>' + btns.join(""));
      });
      var extras = Object.keys(nsCounts).filter(function (n) { return !seen[n]; }).sort();
      if (extras.length) {
        html.push('<div class="ns-group-title">Other</div>' + extras.map(function (n) {
          return '<button type="button" class="ns-btn" data-ns="' + esc(n) + '" aria-current="' +
            (ns === n ? "true" : "false") + '"><span>' + esc(n) + '</span><span class="cnt">' + nsCounts[n] + '</span></button>';
        }).join(""));
      }
      nsList.innerHTML = html.join("");
      nsList.querySelectorAll("[data-ns]").forEach(function (b) {
        b.addEventListener("click", function () {
          ns = b.getAttribute("data-ns");
          pageCap = 80;
          if (history.replaceState) history.replaceState(null, "", ns ? "#" + ns : "lua-api.html");
          renderSidebar();
          render();
        });
      });
    } else if (kind === "events") {
      nsTitle.textContent = "Event Groups";
      var eCounts = {};
      API.events.forEach(function (e) { var d = eventDomain(e.name); eCounts[d] = (eCounts[d] || 0) + 1; });
      html.push('<button type="button" class="ns-btn" data-evg="" aria-current="' + (evGroup === "" ? "true" : "false") +
        '"><span>All events</span><span class="cnt">' + API.events.length + '</span></button>');
      Object.keys(EV_GROUPS).forEach(function (g) {
        html.push('<button type="button" class="ns-btn" data-evg="' + esc(g) + '" aria-current="' +
          (evGroup === g ? "true" : "false") + '"><span>' + esc(g) + '</span><span class="cnt">' + (eCounts[g] || 0) + '</span></button>');
      });
      nsList.innerHTML = html.join("");
      nsList.querySelectorAll("[data-evg]").forEach(function (b) {
        b.addEventListener("click", function () { evGroup = b.getAttribute("data-evg"); pageCap = 80; renderSidebar(); render(); });
      });
    } else {
      nsTitle.textContent = "Type Groups";
      var cCounts = {};
      API.classes.forEach(function (c) { var d = classDomain(c.name); cCounts[d] = (cCounts[d] || 0) + 1; });
      html.push('<button type="button" class="ns-btn" data-clsg="" aria-current="' + (clsGroup === "" ? "true" : "false") +
        '"><span>All classes</span><span class="cnt">' + API.classes.length + '</span></button>');
      ["Event Payloads", "UI, Draw & Media", "Player, Items & Core", "World, Camera & Systems"].forEach(function (g) {
        html.push('<button type="button" class="ns-btn" data-clsg="' + esc(g) + '" aria-current="' +
          (clsGroup === g ? "true" : "false") + '"><span>' + esc(g) + '</span><span class="cnt">' + (cCounts[g] || 0) + '</span></button>');
      });
      nsList.innerHTML = html.join("");
      nsList.querySelectorAll("[data-clsg]").forEach(function (b) {
        b.addEventListener("click", function () { clsGroup = b.getAttribute("data-clsg"); pageCap = 80; renderSidebar(); render(); });
      });
    }
  }

  function matchesVersion(minApi) {
    if (!minVer) return true;
    var v = minApi || 1;
    if (minVer === 3) return v <= 3;
    if (minVer === 5) return v >= 4 && v <= 5;
    if (minVer === 7) return v >= 6 && v <= 7;
    if (minVer === 8) return v >= 8;
    return true;
  }

  function render() {
    var q = (searchEl.value || "").trim().toLowerCase();
    fnFilters.style.display = kind === "functions" ? "" : "none";

    var items = [];
    if (kind === "functions") {
      items = orderedFunctions.filter(function (f) {
        if (ns && f.category !== ns) return false;
        if (tier && f.tier !== tier) return false;
        if (!matchesVersion(f.requires && f.requires.minApi)) return false;
        if (!q) return true;
        return f.name.toLowerCase().indexOf(q) !== -1 ||
               f.signature.toLowerCase().indexOf(q) !== -1 ||
               (f.doc || "").toLowerCase().indexOf(q) !== -1;
      });
    } else if (kind === "events") {
      items = API.events.filter(function (e) {
        if (evGroup && eventDomain(e.name) !== evGroup) return false;
        return !q || e.name.toLowerCase().indexOf(q) !== -1 || (e.doc || "").toLowerCase().indexOf(q) !== -1 || (e.payload || "").toLowerCase().indexOf(q) !== -1;
      });
    } else if (kind === "classes") {
      items = API.classes.filter(function (c) {
        if (clsGroup && classDomain(c.name) !== clsGroup) return false;
        return !q || c.name.toLowerCase().indexOf(q) !== -1 || (c.doc || "").toLowerCase().indexOf(q) !== -1;
      });
    } else {
      items = Object.keys(API.aliases).sort().map(function (k) { return { name: k, def: API.aliases[k] }; }).filter(function (a) {
        return !q || a.name.toLowerCase().indexOf(q) !== -1 || a.def.toLowerCase().indexOf(q) !== -1;
      });
    }

    var shown = items.slice(0, pageCap);
    showingEl.textContent = "Showing " + shown.length + " / " + items.length;
    var html = [];

    if (!shown.length) {
      resEl.innerHTML = '<div class="card" style="color:var(--muted)">No matching API entries for the current filters.</div>';
      return;
    }

    if (kind === "functions") {
      shown.forEach(function (f, i) {
        var req = f.requires || {};
        var minA = req.minApi || 1;
        var reqs = ['<span class="badge">' + esc(f.category) + '</span>', '<span class="badge">Lua API ' + minA + '+</span>'];
        if (req.uses && req.uses.length) reqs.push('<span class="badge">uses: <code>' + esc(req.uses.join(", ")) + '</code></span>');
        if (req.ini && req.ini.length) reqs.push('<span class="badge">INI: <code>' + esc(req.ini.join(", ")) + '</code></span>');

        var tblHtml = renderParamTable(f.params, f.returns, false);
        var snip = makeFnSnippet(f);
        var hasManifest = Boolean(req.changes || req.native || (req.uses && req.uses.length));
        var manSwitch = hasManifest
          ? '<div class="api-code-tabs">' +
              '<button type="button" class="tab-pill fn-ctab" data-fidx="' + i + '" data-mode="lua" aria-pressed="true">Lua</button>' +
              '<button type="button" class="tab-pill fn-ctab" data-fidx="' + i + '" data-mode="json" aria-pressed="false">script.json</button>' +
            '</div>'
          : '';
        var codeBox = '<div class="code-box" style="margin-top:0">' +
          '<div class="code-top"><div class="code-top-left"><span class="lang-pill" id="fn-pill-' + i + '">LUA</span><span>Example snippet</span></div>' +
          '<div style="display:flex;align-items:center;gap:6px">' + manSwitch +
          '<button type="button" class="copy-fn" data-fidx="' + i + '" style="padding:2px 8px;font-size:11.5px">Copy</button></div></div>' +
          '<pre id="fn-pre-' + i + '">' + window.cdalHighlight(snip, "lua") + '</pre></div>';

        var noteText = f.status_note || f.statusNote;
        var isLimitation = f.status === "known_issue" && noteText;
        var cavHtml = isLimitation ? '<div class="api-caveat"><strong>Known limitation:</strong> ' + esc(noteText) + '</div>' : '';
        var noteBadge = isLimitation ? '<span class="badge warn">Note</span>' : '';
        var rHref = 'report-api.html?kind=function&symbol=' + encodeURIComponent(f.name);

        html.push('<article class="api-card">' +
          '<div class="api-card-head"><span class="api-sig">' + window.cdalHighlight(f.signature, "sig") + '</span>' +
          '<div class="api-badges">' + tierBadge(f.tier) + noteBadge + '<a class="api-report-link" href="' + esc(rHref) + '">Report issue</a></div></div>' +
          '<div class="api-card-body">' +
            '<p class="api-doc">' + esc(f.doc) + '</p>' + cavHtml +
            '<div class="api-meta">' + reqs.join("") + '</div>' +
            tblHtml + codeBox +
          '</div></article>');
      });
    } else if (kind === "events") {
      shown.forEach(function (e, i) {
        var noteText = e.statusNote || e.status_note;
        var isLimitation = e.status === "known_issue" && noteText;
        var cav = isLimitation ? '<div class="api-caveat"><strong>Known limitation:</strong> ' + esc(noteText) + '</div>' : '';
        var noteBadge = isLimitation ? '<span class="badge warn">Note</span>' : '';
        var cls = classMap[e.payload];
        var fHtml = cls && cls.fields && cls.fields.length ? renderParamTable(cls.fields, null, true) : "";
        var evCode = 'bsx.on("' + e.name + '", function(e)\\n  -- payload: ' + e.payload + '\\nend)';
        var rHref = 'report-api.html?kind=event&symbol=' + encodeURIComponent(e.name);
        html.push('<article class="api-card">' +
          '<div class="api-card-head"><span class="api-sig">' + window.cdalHighlight('bsx.on("' + e.name + '", handler)', "lua") + '</span>' +
          '<div class="api-badges"><span class="badge">' + esc(eventDomain(e.name)) + '</span><span class="badge">' + window.cdalHighlight(e.payload, "sig") + '</span>' + noteBadge + '<a class="api-report-link" href="' + esc(rHref) + '">Report issue</a></div></div>' +
          '<div class="api-card-body">' +
            '<p class="api-doc">' + esc(e.doc) + '</p>' + cav + fHtml +
            '<div class="code-box" style="margin-top:0"><div class="code-top"><div class="code-top-left"><span class="lang-pill">LUA</span><span>Event listener</span></div>' +
            '<button type="button" class="copy-ev" data-eidx="' + i + '" style="padding:2px 8px;font-size:11.5px">Copy</button></div>' +
            '<pre>' + window.cdalHighlight(evCode, "lua") + '</pre></div>' +
          '</div></article>');
      });
    } else if (kind === "classes") {
      shown.forEach(function (c) {
        var fLen = c.fields ? c.fields.length : 0;
        var fTbl = fLen ? renderParamTable(c.fields, null, true) : '<div style="font-size:12.5px;color:var(--muted)">No copied fields.</div>';
        var rHref = 'report-api.html?kind=class&symbol=' + encodeURIComponent(c.name);
        html.push('<article class="api-card">' +
          '<div class="api-card-head"><span class="api-sig">' + window.cdalHighlight(c.name, "sig") + '</span>' +
          '<div class="api-badges"><span class="badge">' + esc(classDomain(c.name)) + '</span><span class="badge">' + fLen + (fLen === 1 ? ' field' : ' fields') + '</span><a class="api-report-link" href="' + esc(rHref) + '">Report issue</a></div></div>' +
          '<div class="api-card-body">' + (c.doc ? '<p class="api-doc">' + esc(c.doc) + '</p>' : '') + fTbl + '</div></article>');
      });
    } else {
      shown.forEach(function (a) {
        var rHref = 'report-api.html?kind=alias&symbol=' + encodeURIComponent(a.name);
        html.push('<article class="api-card">' +
          '<div class="api-card-head"><span class="api-sig">' + window.cdalHighlight(a.name, "sig") + '</span>' +
          '<div class="api-badges"><a class="api-report-link" href="' + esc(rHref) + '">Report issue</a></div></div>' +
          '<div class="api-card-body"><pre class="mini-code" style="margin-top:0">' + window.cdalHighlight(a.def, "sig") + '</pre></div></article>');
      });
    }

    if (items.length > pageCap) {
      html.push('<button type="button" id="api-more">Show more (' + (items.length - pageCap) + ' remaining)</button>');
    }
    resEl.innerHTML = html.join("");

    resEl.querySelectorAll(".fn-ctab").forEach(function (btn) {
      btn.addEventListener("click", function () {
        var i = Number(btn.getAttribute("data-fidx"));
        var mode = btn.getAttribute("data-mode");
        var f = shown[i];
        if (!f) return;
        resEl.querySelectorAll('.fn-ctab[data-fidx="' + i + '"]').forEach(function (o) {
          o.setAttribute("aria-pressed", o === btn ? "true" : "false");
        });
        document.getElementById("fn-pill-" + i).textContent = mode === "json" ? "JSON" : "LUA";
        document.getElementById("fn-pre-" + i).innerHTML = window.cdalHighlight(
          mode === "json" ? makeManifestSnippet(f) : makeFnSnippet(f), mode
        );
      });
    });
    resEl.querySelectorAll(".copy-fn").forEach(function (btn) {
      btn.addEventListener("click", function () {
        var i = Number(btn.getAttribute("data-fidx"));
        var f = shown[i];
        var pre = document.getElementById("fn-pre-" + i);
        if (f && pre) window.cdalCopyText(btn, pre.textContent);
      });
    });
    resEl.querySelectorAll(".copy-ev").forEach(function (btn) {
      btn.addEventListener("click", function () {
        var e = shown[Number(btn.getAttribute("data-eidx"))];
        if (e) window.cdalCopyText(btn, 'bsx.on("' + e.name + '", function(e)\\nend)');
      });
    });
    var mb = document.getElementById("api-more");
    if (mb) mb.addEventListener("click", function () { pageCap += 100; render(); });
  }

  function applyHash() {
    var h = decodeURIComponent((window.location.hash || "").replace(/^#/, ""));
    if (!h) return;
    if (h === "events" || h === "classes" || h === "aliases") {
      kind = h;
      document.querySelectorAll("[data-akind]").forEach(function (o) { o.setAttribute("aria-pressed", o.getAttribute("data-akind") === kind ? "true" : "false"); });
    } else if (nsCounts[h]) {
      kind = "functions";
      ns = h;
      document.querySelectorAll("[data-akind]").forEach(function (o) { o.setAttribute("aria-pressed", o.getAttribute("data-akind") === "functions" ? "true" : "false"); });
    }
    renderSidebar();
  }

  document.querySelectorAll("[data-akind]").forEach(function (b) {
    b.addEventListener("click", function () {
      kind = b.getAttribute("data-akind");
      pageCap = 80;
      document.querySelectorAll("[data-akind]").forEach(function (o) { o.setAttribute("aria-pressed", o === b ? "true" : "false"); });
      renderSidebar();
      render();
    });
  });
  document.querySelectorAll("[data-atier]").forEach(function (b) {
    b.addEventListener("click", function () {
      tier = b.getAttribute("data-atier");
      pageCap = 80;
      document.querySelectorAll("[data-atier]").forEach(function (o) { o.setAttribute("aria-pressed", o === b ? "true" : "false"); });
      render();
    });
  });
  searchEl.addEventListener("input", function () { pageCap = 80; render(); });
  verEl.addEventListener("change", function () { minVer = Number(verEl.value) || 0; pageCap = 80; render(); });
  window.addEventListener("hashchange", function () { applyHash(); render(); });

  applyHash();
  renderSidebar();
  render();
})();
</script>"""
    return _shell_page(
        "lua-api.html",
        "BSX Lua API",
        "Searchable BSX Lua functions, events, payload structs & manifest permissions",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _build_mods(
    enrolled: list[dict],
    builds: list[dict],
    stats: dict,
    latest_game: dict | None = None,
    patch: dict | None = None,
    **shell_kw,
) -> str:
    newest = builds[0] if builds else None
    prev = builds[1] if len(builds) > 1 else newest
    newest_id = newest["build"] if newest else ""
    prev_id = prev["build"] if prev else ""
    preview_ver = ""
    preview_mods: dict[str, str] = {}
    if (latest_game and latest_game.get("cdal_update_pending")
            and isinstance(latest_game.get("progress"), dict)
            and isinstance(latest_game["progress"].get("mods"), dict)
            and latest_game["progress"]["mods"]):
        preview_ver = str(latest_game.get("version") or "")
        preview_mods = dict(latest_game["progress"]["mods"])

    def fmt_st(bstat: dict, has_site_pack: bool = False) -> str:
        st = bstat.get("status", "unchecked")
        cls, lbl, hover = _mod_build_label(bstat, st, has_site_pack=has_site_pack)
        if st == "partly" and not bstat.get("mod_update") and not bstat.get("bsx_unchecked"):
            lbl = "Some features off"
        title = f' title="{escape(hover, quote=True)}"' if hover else ""
        return f'<span class="badge {cls}"{title}>{escape(lbl)}</span>'

    def fmt_preview(key: str) -> str:
        st = preview_mods.get(key)
        if st not in _PREVIEW_MOD_META:
            return '<span class="badge">Pending</span>'
        _, tone, lbl = _PREVIEW_MOD_META[st]
        hover = f"Preliminary Wave 1 check on {preview_ver} while repairs and verification are in progress."
        return f'<span class="badge {tone}" title="{escape(hover, quote=True)}">{lbl}</span>'

    rows = []
    for idx, m in enumerate(enrolled):
        mod_name = str(m.get("name") or m["key"])
        author = str(m.get("author") or "")
        nexus = m.get("nexus") or ""
        mod_link = f'<a href="{escape(nexus)}" target="_blank" rel="noopener">{escape(mod_name)}</a>' if nexus else escape(mod_name)
        req_link = (
            f' <a class="api-report-link" href="requests.html?mod={escape(str(m["key"]), quote=True)}">Requests</a>'
            if author.strip().casefold() == FEATURE_REQUESTS_AUTHOR.casefold()
            else ""
        )
        feat_cnt, id_cnt = _mod_counts(m, newest_id)
        b1 = (m.get("builds") or {}).get(newest_id, {}) if newest_id else {}
        b0 = (m.get("builds") or {}).get(prev_id, {}) if prev_id else {}
        search_q = f"{mod_name} {author}".lower()
        hidden_cls = ' class="mods-row-hidden"' if idx >= 10 else ""
        preview_td = f"\n          <td>{fmt_preview(str(m['key']))}</td>" if preview_mods else ""
        rows.append(f"""<tr{hidden_cls} data-q="{escape(search_q, quote=True)}">
          <td><strong>{mod_link}</strong>{req_link}{_site_pack_note(m)}{_pinned_addresses_note(m)}</td>
          <td>{escape(author)}</td>
          <td class="num">{feat_cnt} features</td>
          <td class="num">{id_cnt} IDs</td>{preview_td}
          <td>{fmt_st(b1, bool(m.get("site_pack")))}</td>
          <td>{fmt_st(b0, bool(m.get("site_pack")))}</td>
        </tr>""")
    colspan = 7 if preview_mods else 6
    tbody_rows = "".join(rows) or f'<tr><td colspan="{colspan}" style="color:var(--muted)">No mods enrolled yet.</td></tr>'

    col_preview = f'<th>Preview {escape(preview_ver)}</th>' if preview_mods else ""
    col_new = f'On {escape(newest_id)}' if newest_id else "Current Build"
    col_prev = f'On {escape(prev_id)}' if prev_id else "Previous Build"
    discord_url = shell_kw.get("discord_url", "https://discord.gg/Ucyp39ayUX")
    pager_hidden = "" if len(enrolled) > 10 else " hidden"
    pending_html = _pending_notice(latest_game, patch, enrolled, link_mods=False)

    body = f"""{pending_html}
  <div class="notice">
    <div><strong>Opt-in Enrolled Directory:</strong> Only mods enrolled by their authors appear here, using declared CDAL IDs rather than heuristic third-party scans. Bundled BSX Lua examples are in <a href="examples.html">Examples &amp; Cookbook</a>.</div>
    <div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap">
      <span class="badge ok">Author Opt-In</span>
      <a class="btn primary" href="#enroll-mod" style="font-size:12px;padding:4px 10px">Enroll a Mod &darr;</a>
    </div>
  </div>

  <div class="toolbar">
    <input type="search" id="mods-search" class="grow" placeholder="Filter enrolled mods by name or author..." aria-label="Filter enrolled mods">
    <span class="num" id="mods-count" style="font-size:12px;color:var(--muted)">{len(enrolled)} enrolled</span>
  </div>

  <div class="tbl-wrap">
    <table class="mods-table">
      <thead>
        <tr><th>Mod</th><th>Author</th><th>Declared Features</th><th>IDs</th>{col_preview}<th>{col_new}</th><th>{col_prev}</th></tr>
      </thead>
      <tbody id="mods-tbody">{tbody_rows}</tbody>
    </table>
  </div>

  <div class="toolbar" id="mods-pager"{pager_hidden}>
    <button type="button" id="mods-more">Show more</button>
    <button type="button" id="mods-all">Show all ({len(enrolled)})</button>
  </div>

  <div class="section-head" id="enroll-mod">
    <h2>Enroll Your CDAL or BSX Mod</h2>
    <span class="sub">Declared IDs get automatic compatibility tracking on every future game patch</span>
  </div>
  <div class="card card-side" style="margin-bottom:12px">
    <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:6px">
      <h3>Recommended: CDAL Studio Desktop App</h3>
      <span class="badge ok">No CLI or Python needed</span>
    </div>
    <p style="margin:0 0 10px;color:var(--muted)">Enrolling requires either the <strong>CDAL Studio</strong> desktop app (<code>CDAL-Studio-&lt;version&gt;-setup.exe</code>) or the <strong>CDAL SDK</strong> (<code>CDAL-SDK-&lt;version&gt;.zip</code>, which bundles <code>tools\\cdal-studio.exe</code> and <code>python\\cdal_tools</code>) from GitHub Releases. In CDAL Studio, open your C++ mod or BSX script folder, click <strong>Enroll</strong>, then click <strong>Copy the enrollment code and open Discord</strong> and paste it into <strong>Enroll my mod</strong> in <code>#mod-status</code> (or submit via the GitHub form).</p>
    <div style="display:flex;gap:8px;flex-wrap:wrap">
      <a class="btn primary" href="{RELEASES_URL}" target="_blank" rel="noopener">Download Studio &amp; SDK</a>
      <a class="btn" href="{escape(discord_url)}" target="_blank" rel="noopener">Open Discord (#mod-status)</a>
      <a class="btn" href="{ENROLL_FORM_URL}" target="_blank" rel="noopener">GitHub Enroll Form</a>
      <a class="btn" href="{ENROLL_GUIDE_URL}" target="_blank" rel="noopener">Enrollment Guide</a>
    </div>
  </div>
  <div class="grid-2">
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:6px">
        <h3>C++ ASI Mods (CDAL SDK CLI)</h3>
        <span class="badge warn">Requires CDAL SDK</span>
      </div>
      <p style="margin:0 0 8px;color:var(--muted)"><code>tools\\cdal-studio.exe</code> is included inside <code>CDAL-SDK-&lt;version&gt;.zip</code> (unzipped outside the game folder) and is not on <code>PATH</code> by default. Run it from the unzipped SDK folder to scan <code>cdal::Feature</code> / <code>require()</code> declarations:</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">CLI</span><span>CDAL SDK CLI enrollment</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-enroll-cpp').textContent)">Copy</button></div>
        <pre id="snip-enroll-cpp" data-lang="cli">tools\\cdal-studio.exe enroll &lt;your-mod-source&gt; --name "My Mod" --author yourname --code</pre>
      </div>
      <div class="kpi-sub" style="margin-top:8px">Paste the printed <code>CDAL-ENROLL-1:...</code> code into <strong>Enroll my mod</strong> in <code>#mod-status</code> on Discord (drop <code>--code</code> to print JSON for the GitHub form). Also works for BSX Lua script folders (<code>tools\\cdal-studio.exe enroll &lt;bsx-script-folder&gt; --code</code>).</div>
    </div>
    <div class="card">
      <div style="display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:6px">
        <h3>BSX Lua Scripts (Python CLI)</h3>
        <span class="badge warn">Requires Python 3.10+ &amp; CDAL SDK</span>
      </div>
      <p style="margin:0 0 8px;color:var(--muted)">Run from the unzipped <code>CDAL-SDK-&lt;version&gt;.zip</code> (or cloned CDAL repo) root with <code>PYTHONPATH=python</code>; reads declared <code>uses</code> capabilities and <code>needs_ids</code> from <code>script.json</code> (also supports C++ sources):</p>
      <div class="code-box">
        <div class="code-top"><div class="code-top-left"><span class="lang-pill">CLI</span><span>Python cdal_tools enrollment</span></div><button type="button" onclick="cdalCopyText(this, document.getElementById('snip-enroll-lua').textContent)">Copy</button></div>
        <pre id="snip-enroll-lua" data-lang="cli">$env:PYTHONPATH = "python"
python -m cdal_tools enroll --source &lt;bsx-script-folder&gt; --code</pre>
      </div>
      <div class="kpi-sub" style="margin-top:8px">In Command Prompt, use <code>set PYTHONPATH=python</code> instead. Paste the printed code into <strong>Enroll my mod</strong> in <code>#mod-status</code> on Discord, or use <code>--print</code> for the GitHub form.</div>
    </div>
  </div>
"""
    js = """<script>
(function () {
  var PAGE_SIZE = 10;
  var limit = PAGE_SIZE;
  var searchEl = document.getElementById("mods-search");
  var tbodyEl = document.getElementById("mods-tbody");
  var countEl = document.getElementById("mods-count");
  var pagerEl = document.getElementById("mods-pager");
  var moreBtn = document.getElementById("mods-more");
  var allBtn = document.getElementById("mods-all");
  if (!tbodyEl) return;

  var rows = Array.prototype.slice.call(tbodyEl.querySelectorAll("tr[data-q]"));
  var total = rows.length;
  var emptyRow = null;

  function render() {
    var raw = (searchEl && searchEl.value || "").trim().toLowerCase();
    var terms = raw ? raw.split(/\\s+/).filter(Boolean) : [];
    var matched = 0;
    var shown = 0;
    rows.forEach(function (tr) {
      var hay = tr.getAttribute("data-q") || "";
      var ok = terms.every(function (t) { return hay.indexOf(t) !== -1; });
      if (!ok) {
        tr.classList.add("mods-row-hidden");
        return;
      }
      matched++;
      if (shown < limit) {
        tr.classList.remove("mods-row-hidden");
        shown++;
      } else {
        tr.classList.add("mods-row-hidden");
      }
    });
    if (emptyRow) { emptyRow.remove(); emptyRow = null; }
    if (total > 0 && matched === 0) {
      emptyRow = document.createElement("tr");
      emptyRow.id = "mods-empty";
      emptyRow.innerHTML = '<td colspan="6" style="color:var(--muted)">No matching enrolled mods.</td>';
      tbodyEl.appendChild(emptyRow);
    }
    if (countEl) {
      countEl.textContent = (shown < matched || terms.length)
        ? ("Showing " + shown + " of " + matched + " matched (" + total + " enrolled)")
        : (total + " enrolled");
    }
    if (pagerEl) {
      pagerEl.hidden = !(shown < matched);
      if (moreBtn) moreBtn.textContent = "Show more (+" + Math.min(20, matched - shown) + ")";
      if (allBtn) allBtn.textContent = "Show all (" + matched + ")";
    }
  }

  if (searchEl) searchEl.addEventListener("input", function () { limit = PAGE_SIZE; render(); });
  if (moreBtn) moreBtn.addEventListener("click", function () { limit += 20; render(); });
  if (allBtn) allBtn.addEventListener("click", function () { limit = Math.max(total, limit); render(); });
  render();
})();
</script>"""
    return _shell_page(
        "mods.html",
        "Enrolled Mods",
        "Opt-in compatibility ledger for mods built on CDAL & BSX",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _build_docs(docs: list[dict], stats: dict, **shell_kw) -> str:
    body = f"""
  <div class="notice" id="docs-missing-notice" hidden></div>
  <div class="docs-layout">
    <aside class="docs-side" aria-label="Documentation navigation">
      <div class="docs-search-wrap">
        <input type="search" id="docs-search" placeholder="Search docs... (/)" aria-label="Search documentation">
        <button type="button" class="docs-mobile-toggle" id="docs-nav-toggle" aria-expanded="false">
          <span>Guides</span>
          <span id="docs-nav-toggle-label">Show</span>
        </button>
      </div>
      <div class="docs-results" id="docs-results" hidden></div>
      <nav class="docs-nav-list" id="docs-nav"></nav>
    </aside>

    <section class="docs-article" id="docs-article" aria-live="polite">
      <noscript>
        <p>JavaScript is required to browse guides inline. Read them directly in the <a href="{REPO_URL}/tree/main/docs" target="_blank" rel="noopener">CDAL repository on GitHub</a>.</p>
      </noscript>
    </section>

    <aside class="docs-toc" id="docs-toc" aria-label="On this page"></aside>
  </div>
"""
    js = f'<script src="{escape(_asset_url("docs.js", shell_kw.get("asset_versions")))}"></script>\n' + """<script>
(function () {
  var DOCS = window.CDAL_DOCS || [];
  var byId = {};
  DOCS.forEach(function (d) { byId[d.id] = d; });

  var navEl = document.getElementById("docs-nav");
  var resEl = document.getElementById("docs-results");
  var searchEl = document.getElementById("docs-search");
  var articleEl = document.getElementById("docs-article");
  var tocEl = document.getElementById("docs-toc");
  var missingEl = document.getElementById("docs-missing-notice");
  var toggleBtn = document.getElementById("docs-nav-toggle");
  var toggleLbl = document.getElementById("docs-nav-toggle-label");
  var activeId = "";
  var navBuilt = false;

  function clearMissingNotice() {
    if (missingEl) {
      missingEl.hidden = true;
      missingEl.innerHTML = "";
    }
  }

  function esc(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;");
  }

  function highlightTerms(text, terms) {
    var safe = esc(text);
    if (!terms.length) return safe;
    var parts = terms.map(function (t) { return esc(t).replace(/[.*+?^${}()|[\\]\\\\]/g, "\\\\$&"); }).filter(Boolean);
    if (!parts.length) return safe;
    return safe.replace(new RegExp("(" + parts.join("|") + ")", "gi"), "<mark>$1</mark>");
  }

  function makeSnippet(text, terms) {
    var src = String(text || "");
    if (!src) return "";
    var low = src.toLowerCase();
    var hit = -1;
    for (var i = 0; i < terms.length; i++) {
      var idx = low.indexOf(terms[i]);
      if (idx !== -1 && (hit === -1 || idx < hit)) hit = idx;
    }
    var start = hit > 48 ? hit - 48 : 0;
    var end = Math.min(src.length, start + 150);
    var slice = (start > 0 ? "..." : "") + src.slice(start, end).trim() + (end < src.length ? "..." : "");
    return highlightTerms(slice, terms);
  }

  function buildNav() {
    if (navBuilt) return;
    navBuilt = true;
    var html = [];
    var lastGroup = null;
    DOCS.forEach(function (d) {
      if (d.group !== lastGroup) {
        lastGroup = d.group;
        html.push('<div class="docs-group">' + esc(lastGroup) + "</div>");
      }
      html.push(
        '<button type="button" class="docs-nav-btn" data-doc="' + esc(d.id) + '" aria-current="false">' +
          esc(d.title) +
        "</button>"
      );
    });
    navEl.innerHTML = html.join("");
    navEl.querySelectorAll(".docs-nav-btn").forEach(function (btn) {
      btn.addEventListener("click", function () {
        var id = btn.getAttribute("data-doc");
        navigate(id, "", true, "top");
        setMobileNav(false);
      });
    });
  }

  function setMobileNav(open) {
    navEl.classList.toggle("is-open", open);
    if (toggleBtn) toggleBtn.setAttribute("aria-expanded", open ? "true" : "false");
    if (toggleLbl) toggleLbl.textContent = open ? "Hide" : "Show";
  }

  if (toggleBtn) {
    toggleBtn.addEventListener("click", function () {
      setMobileNav(!navEl.classList.contains("is-open"));
    });
  }

  function updateTocActive() {
    if (!tocEl) return;
    var headings = articleEl.querySelectorAll(".md-prose h2[id], .md-prose h3[id]");
    var current = "";
    for (var i = 0; i < headings.length; i++) {
      if (headings[i].getBoundingClientRect().top <= 100) current = headings[i].id;
    }
    if (!current && headings.length) current = headings[0].id;
    tocEl.querySelectorAll("a[data-tid]").forEach(function (a) {
      a.classList.toggle("active", a.getAttribute("data-tid") === current);
    });
  }

  var scrollTick = false;
  window.addEventListener("scroll", function () {
    if (scrollTick) return;
    scrollTick = true;
    window.requestAnimationFrame(function () {
      scrollTick = false;
      updateTocActive();
    });
  }, { passive: true });

  function scrollToAnchor(anchor, scrollMode) {
    if (anchor) {
      var target = document.getElementById(anchor);
      if (target && articleEl.contains(target)) {
        target.scrollIntoView({ block: "start" });
        updateTocActive();
        return;
      }
    }
    if (scrollMode === "top") window.scrollTo(0, 0);
    updateTocActive();
  }

  function renderDoc(doc, anchor, scrollMode) {
    if (!doc) {
      articleEl.innerHTML = '<div style="color:var(--muted)">No guides bundled.</div>';
      tocEl.innerHTML = "";
      return;
    }
    buildNav();
    if (activeId !== doc.id) {
      activeId = doc.id;
      navEl.querySelectorAll(".docs-nav-btn").forEach(function (b) {
        b.setAttribute("aria-current", b.getAttribute("data-doc") === doc.id ? "true" : "false");
      });

      var idx = DOCS.indexOf(doc);
      var prevDoc = idx > 0 ? DOCS[idx - 1] : null;
      var nextDoc = idx >= 0 && idx + 1 < DOCS.length ? DOCS[idx + 1] : null;

      var langsHtml = "";
      if (doc.translations && doc.translations.length) {
        langsHtml = '<div class="docs-langs"><span>Languages:</span>' +
          doc.translations.map(function (t) {
            return '<a href="' + esc(t.url) + '" target="_blank" rel="noopener">' + esc(t.label) + "</a>";
          }).join("") + "</div>";
      }

      var tocItems = (doc.toc || []).map(function (t) {
        var cls = t.level >= 3 ? "toc-l3 doc-int-link" : "doc-int-link";
        return '<li><a class="' + cls + '" data-tid="' + esc(t.id) + '" href="#' + esc(doc.id + "/" + t.id) + '">' + esc(t.text) + "</a></li>";
      }).join("");

      var inlineToc = doc.toc && doc.toc.length > 1
        ? '<details class="docs-toc-inline"><summary>On this page (' + doc.toc.length + ')</summary><ul>' + tocItems + "</ul></details>"
        : "";

      var pagerHtml = '<div class="docs-pager">' +
        (prevDoc
          ? '<a class="docs-pager-btn doc-int-link" href="#' + esc(prevDoc.id) + '"><div class="docs-pager-lbl">&larr; Previous</div><div class="docs-pager-name">' + esc(prevDoc.title) + "</div></a>"
          : "<div></div>") +
        (nextDoc
          ? '<a class="docs-pager-btn next doc-int-link" href="#' + esc(nextDoc.id) + '"><div class="docs-pager-lbl">Next &rarr;</div><div class="docs-pager-name">' + esc(nextDoc.title) + "</div></a>"
          : "<div></div>") +
        "</div>";

      var metaExtra = (doc.toc && doc.toc.length ? " &middot; " + doc.toc.length + " sections" : "") +
        (doc.read_min && doc.read_min > 1 ? " &middot; ~" + doc.read_min + " min read" : "");

      articleEl.innerHTML =
        '<div class="docs-meta">' +
          '<div class="docs-meta-left"><span class="badge">' + esc(doc.group) + "</span><code>" + esc(doc.path) + "</code><span>" + metaExtra + "</span></div>" +
          '<a href="' + esc(doc.github_url) + '" target="_blank" rel="noopener">View on GitHub &rarr;</a>' +
        "</div>" +
        langsHtml +
        inlineToc +
        '<article class="md-prose">' + doc.html + "</article>" +
        pagerHtml;

      if (tocItems) {
        tocEl.innerHTML = '<div class="docs-toc-title">On this page</div><ul>' + tocItems + '</ul><div class="docs-toc-top"><a href="#" id="docs-back-top">Back to top &uarr;</a></div>';
        var topLink = document.getElementById("docs-back-top");
        if (topLink) topLink.addEventListener("click", function (ev) { ev.preventDefault(); window.scrollTo({ top: 0, behavior: "smooth" }); });
      } else {
        tocEl.innerHTML = '<div class="docs-toc-title">On this page</div><div style="font-size:12px;color:var(--faint)">Single section</div>';
      }

      if (window.cdalHighlightAll) window.cdalHighlightAll(articleEl);
    }

    scrollToAnchor(anchor, scrollMode);
  }

  function navigate(slug, anchor, push, scrollMode) {
    if (push) clearMissingNotice();
    var doc = byId[slug] || DOCS[0];
    if (!doc) { renderDoc(null, "", "none"); return; }
    var targetHash = "#" + doc.id + (anchor ? "/" + anchor : "");
    if (push && window.location.hash !== targetHash) {
      if (history.pushState) history.pushState(null, "", targetHash);
      else window.location.hash = targetHash;
    }
    renderDoc(doc, anchor, scrollMode || (anchor ? "anchor" : "top"));
  }

  function applyHash(scrollMode) {
    var raw = (window.location.hash || "").replace(/^#/, "");
    if (!raw) { navigate(DOCS[0] ? DOCS[0].id : "", "", false, "none"); return; }
    var slash = raw.indexOf("/");
    var slug = slash === -1 ? raw : raw.slice(0, slash);
    var anchor = slash === -1 ? "" : raw.slice(slash + 1);
    if (!byId[slug]) {
      var first = DOCS[0];
      if (first && missingEl) {
        missingEl.innerHTML =
          '<div><strong>Page not in public docs:</strong> <code>#' + esc(raw) + '</code> is not published here (internal status, QA, and development logs stay in the private work repository). Showing <strong>' + esc(first.title) + '</strong> instead.</div>' +
          '<button type="button" id="docs-missing-close">Dismiss</button>';
        missingEl.hidden = false;
        var closeBtn = document.getElementById("docs-missing-close");
        if (closeBtn) closeBtn.addEventListener("click", clearMissingNotice);
      }
      if (first && history.replaceState) history.replaceState(null, "", "#" + first.id);
      navigate(first ? first.id : "", "", false, "none");
      return;
    }
    navigate(slug, anchor, false, scrollMode || (anchor ? "anchor" : "top"));
  }

  function docSearchText(d) {
    if (d._search == null) {
      d._search = String(d.html || "")
        .replace(/<div class="code-top">[\\s\\S]*?<\\/button><\\/div>/g, " ")
        .replace(/<[^>]+>/g, " ")
        .replace(/&amp;/g, "&").replace(/&lt;/g, "<").replace(/&gt;/g, ">")
        .replace(/&quot;/g, '"').replace(/&#x27;/g, "'")
        .replace(/\\s+/g, " ").trim();
    }
    return d._search;
  }

  function renderSearch() {
    var raw = (searchEl.value || "").trim();
    if (!raw) {
      resEl.hidden = true;
      resEl.innerHTML = "";
      navEl.hidden = false;
      return;
    }
    var terms = raw.toLowerCase().split(/\\s+/).filter(Boolean);
    var hits = [];
    DOCS.forEach(function (d, order) {
      var titleL = d.title.toLowerCase();
      var sumL = (d.summary || "").toLowerCase();
      var bodyText = docSearchText(d);
      var hay = (d.title + " " + (d.summary || "") + " " + d.group + " " + d.path + " " + bodyText).toLowerCase();
      for (var i = 0; i < terms.length; i++) {
        if (hay.indexOf(terms[i]) === -1) return;
      }
      var score = 1;
      var matchedTocs = [];
      for (var t = 0; t < terms.length; t++) {
        if (titleL.indexOf(terms[t]) !== -1) score += 10;
        if (sumL.indexOf(terms[t]) !== -1) score += 3;
      }
      (d.toc || []).forEach(function (entry) {
        var tl = entry.text.toLowerCase();
        var ok = terms.every(function (term) { return tl.indexOf(term) !== -1; });
        if (ok && matchedTocs.length < 3) matchedTocs.push(entry);
      });
      if (matchedTocs.length) score += 5;
      hits.push({ doc: d, score: score, order: order, tocs: matchedTocs, body: bodyText });
    });

    hits.sort(function (a, b) { return b.score - a.score || a.order - b.order; });
    var top = hits.slice(0, 15);
    navEl.hidden = true;
    resEl.hidden = false;

    if (!top.length) {
      resEl.innerHTML = '<div style="padding:8px;color:var(--muted);font-size:12.5px">No matching guides.</div>';
      return;
    }
    resEl.innerHTML = top.map(function (h) {
      var secLinks = h.tocs.map(function (t) {
        return '<a class="docs-hit-sec doc-int-link" href="#' + esc(h.doc.id + "/" + t.id) + '">' + highlightTerms(t.text, terms) + "</a>";
      }).join("");
      return '<div class="docs-hit" role="button" tabindex="0" data-hit="' + esc(h.doc.id) + '">' +
        '<div class="docs-hit-group">' + esc(h.doc.group) + "</div>" +
        '<div class="docs-hit-title">' + highlightTerms(h.doc.title, terms) + "</div>" +
        '<div class="docs-hit-snip">' + makeSnippet(h.body || h.doc.summary, terms) + "</div>" +
        (secLinks ? '<div class="docs-hit-secs">' + secLinks + "</div>" : "") +
      "</div>";
    }).join("");
  }

  document.addEventListener("click", function (e) {
    var copyBtn = e.target.closest ? e.target.closest(".doc-copy-btn") : null;
    if (copyBtn && articleEl.contains(copyBtn)) {
      var box = copyBtn.closest(".code-box");
      var pre = box ? box.querySelector("pre") : null;
      if (pre && window.cdalCopyText) window.cdalCopyText(copyBtn, pre.textContent);
      return;
    }
    var intLink = e.target.closest ? e.target.closest("a.doc-int-link") : null;
    if (intLink) {
      var href = intLink.getAttribute("href") || "";
      if (href.charAt(0) === "#") {
        e.preventDefault();
        var raw = href.slice(1);
        var slash = raw.indexOf("/");
        var slug = slash === -1 ? raw : raw.slice(0, slash);
        var anchor = slash === -1 ? "" : raw.slice(slash + 1);
        navigate(slug, anchor, true, anchor ? "anchor" : "top");
        setMobileNav(false);
        return;
      }
    }
    var hitEl = e.target.closest ? e.target.closest(".docs-hit") : null;
    if (hitEl && resEl.contains(hitEl)) {
      var id = hitEl.getAttribute("data-hit");
      if (id) { navigate(id, "", true, "top"); setMobileNav(false); }
    }
  });

  resEl.addEventListener("keydown", function (e) {
    if (e.key === "Enter") {
      var hitEl = e.target.closest ? e.target.closest(".docs-hit") : null;
      if (hitEl) {
        var id = hitEl.getAttribute("data-hit");
        if (id) { e.preventDefault(); navigate(id, "", true, "top"); }
      }
    }
  });

  searchEl.addEventListener("input", renderSearch);
  searchEl.addEventListener("keydown", function (e) {
    if (e.key === "Escape") {
      searchEl.value = "";
      renderSearch();
      searchEl.blur();
    } else if (e.key === "Enter") {
      var first = resEl.querySelector(".docs-hit");
      if (first) {
        e.preventDefault();
        navigate(first.getAttribute("data-hit"), "", true, "top");
      }
    }
  });

  document.addEventListener("keydown", function (e) {
    if (e.key === "/" && !e.ctrlKey && !e.metaKey && !e.altKey) {
      var tag = (document.activeElement && document.activeElement.tagName || "").toLowerCase();
      if (tag !== "input" && tag !== "textarea" && tag !== "select") {
        e.preventDefault();
        searchEl.focus();
      }
    }
  });

  window.addEventListener("hashchange", function () { applyHash("anchor"); });
  applyHash("none");
})();
</script>"""
    return _shell_page(
        "docs.html",
        "Docs",
        "Guides, porting recipes, BSX documentation, and format references",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _build_report_api(api: dict, stats: dict, **shell_kw) -> str:
    game_default = (
        f'{stats["game_version"]} ({stats["newest_build"]})'
        if stats.get("newest_build")
        else ""
    )
    cdal_default = f'CDAL {stats["cdal_ver"]} / BSX {stats["bsx_ver"]}'
    body = f"""
  <div class="notice">
    <div><strong>Report an API, Event, Class, or Alias Issue:</strong> Choose a BSX Lua symbol to open a pre-filled GitHub issue or copy a structured summary for Discord. For crashes or hook conflicts, run <code>Collect report.cmd</code> too (<a href="docs.html#reporting">Reporting guide</a>).</div>
    <a class="btn" href="lua-api.html" style="font-size:12px;padding:4px 10px">Back to Lua API</a>
  </div>

  <div class="report-grid">
    <section class="card report-form" aria-label="API issue details">
      <div class="report-row-2">
        <div class="report-field">
          <label for="rep-kind">API kind</label>
          <select id="rep-kind">
            <option value="function">Function</option>
            <option value="event">Event</option>
            <option value="class">Class / Payload</option>
            <option value="alias">Alias</option>
          </select>
        </div>
        <div class="report-field">
          <label for="rep-symbol">Symbol or event name</label>
          <input type="text" id="rep-symbol" list="rep-symbols" placeholder="e.g. game.vfx.spawn or weapon_draw">
          <datalist id="rep-symbols"></datalist>
        </div>
      </div>

      <div class="report-row-2">
        <div class="report-field">
          <label for="rep-game">Game version</label>
          <input type="text" id="rep-game" value="{escape(game_default)}" placeholder="e.g. 2.06.00 (1.0.0.3850)">
        </div>
        <div class="report-field">
          <label for="rep-cdal">CDAL / BSX release</label>
          <input type="text" id="rep-cdal" value="{escape(cdal_default)}" placeholder="e.g. CDAL 0.9.2 / BSX 0.7.2">
        </div>
      </div>

      <div class="report-field">
        <label for="rep-what">What happened</label>
        <textarea id="rep-what" placeholder="What you expected, what happened instead, and any error or status line from BSX/bsx.log..."></textarea>
      </div>

      <div class="report-field">
        <label for="rep-repro">Minimal script snippet &amp; steps (optional)</label>
        <textarea id="rep-repro" class="mono" placeholder="Minimal Lua snippet, manifest tier/uses, and steps to reproduce..."></textarea>
      </div>

      <div class="report-actions">
        <a class="btn primary" id="rep-gh" href="{API_ISSUE_FORM_URL}" target="_blank" rel="noopener">Open GitHub Issue</a>
        <button type="button" id="rep-copy">Copy for Discord</button>
        <a class="btn" id="rep-back" href="lua-api.html">View in Lua API</a>
      </div>
    </section>

    <aside class="card-side report-ctx" id="rep-ctx" aria-label="Selected symbol reference">
      <div class="kpi-label">Selected symbol</div>
      <div class="muted" style="font-size:13px">Pick an API kind and symbol name on the left, or click <strong>Report issue</strong> on any card in the <a href="lua-api.html">Lua API</a> tab.</div>
    </aside>
  </div>
"""
    js = f'<script src="{escape(_asset_url("lua-api.js", shell_kw.get("asset_versions")))}"></script>\n' + f"""<script>
(function () {{
  var FORM_BASE = {json.dumps(API_ISSUE_FORM_URL)};
  var API = window.CDAL_LUA_API || window.BSX_LUA_API || {{ functions: [], events: [], classes: [], aliases: {{}} }};
  var fns = API.functions || [];
  var evs = API.events || [];
  var clss = API.classes || [];
  var als = Object.keys(API.aliases || {{}}).sort().map(function (k) {{ return {{ name: k, def: API.aliases[k] }}; }});

  var KIND_LABEL = {{ function: "Function", event: "Event", class: "Class / Payload", alias: "Alias" }};
  var KIND_HASH = {{ function: "", event: "#events", class: "#classes", alias: "#aliases" }};

  var kindEl = document.getElementById("rep-kind");
  var symEl = document.getElementById("rep-symbol");
  var listEl = document.getElementById("rep-symbols");
  var gameEl = document.getElementById("rep-game");
  var cdalEl = document.getElementById("rep-cdal");
  var whatEl = document.getElementById("rep-what");
  var reproEl = document.getElementById("rep-repro");
  var ghEl = document.getElementById("rep-gh");
  var copyEl = document.getElementById("rep-copy");
  var backEl = document.getElementById("rep-back");
  var ctxEl = document.getElementById("rep-ctx");

  function esc(s) {{ return String(s == null ? "" : s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;"); }}

  function normKind(raw) {{
    var s = String(raw || "").toLowerCase();
    if (s === "events" || s === "event") return "event";
    if (s === "classes" || s === "class") return "class";
    if (s === "aliases" || s === "alias") return "alias";
    return "function";
  }}

  function itemsFor(k) {{
    if (k === "event") return evs;
    if (k === "class") return clss;
    if (k === "alias") return als;
    return fns;
  }}

  function populateDatalist() {{
    var list = itemsFor(kindEl.value);
    listEl.innerHTML = list.map(function (item) {{
      return '<option value="' + esc(item.name) + '"></option>';
    }}).join("");
  }}

  function findSymbol(k, name) {{
    var target = String(name || "").trim();
    if (!target) return null;
    var list = itemsFor(k);
    for (var i = 0; i < list.length; i++) {{
      if (list[i].name === target) return list[i];
    }}
    return null;
  }}

  function renderContext() {{
    var k = kindEl.value;
    var name = symEl.value.trim();
    var item = findSymbol(k, name);
    var hash = KIND_HASH[k] || "";
    if (!hash && item && item.category) hash = "#" + encodeURIComponent(item.category);
    backEl.href = "lua-api.html" + hash;

    if (!item) {{
      ctxEl.innerHTML = '<div class="kpi-label">Selected symbol</div>' +
        (name ? '<div><code>' + esc(name) + '</code> was not matched in the current <code>' + esc(KIND_LABEL[k]) + '</code> list. You can still submit the issue below.</div>'
              : '<div class="muted" style="font-size:13px">Pick an API kind and symbol name on the left, or click <strong>Report issue</strong> on any card in the <a href="lua-api.html">Lua API</a> tab.</div>');
      return;
    }}

    var meta = ['<span class="badge">' + esc(KIND_LABEL[k]) + '</span>'];
    if (item.tier) meta.push('<span class="badge">' + esc(item.tier) + '</span>');
    if (item.minApi || item.min_api) meta.push('<span class="badge">lua_api ' + esc(item.minApi || item.min_api) + '+</span>');
    if (item.payload) meta.push('<span class="badge">' + esc(item.payload) + '</span>');

    var sig = item.signature || item.name;
    var note = item.statusNote || item.status_note;
    var cav = (item.status === "known_issue" && note)
      ? '<div class="api-caveat" style="margin:0"><strong>Known limitation:</strong> ' + esc(note) + '</div>' : "";
    var extra = item.def
      ? '<pre class="mini-code" style="margin:0">' + window.cdalHighlight(item.def, "sig") + '</pre>'
      : (item.doc ? '<p class="api-doc">' + esc(item.doc) + '</p>' : "");
    ctxEl.innerHTML =
      '<div class="kpi-label">Selected ' + esc(KIND_LABEL[k]) + '</div>' +
      '<div class="api-sig">' + window.cdalHighlight(sig, "sig") + '</div>' +
      '<div class="api-badges">' + meta.join("") + '</div>' +
      extra + cav;
  }}

  function buildLinks() {{
    var k = kindEl.value;
    var kLabel = KIND_LABEL[k] || "Function";
    var sym = symEl.value.trim();
    var game = gameEl.value.trim();
    var cdal = cdalEl.value.trim();
    var what = whatEl.value.trim();
    var repro = reproEl.value.trim();
    var title = "API issue: " + (sym ? sym : kLabel);

    var params = [
      "title=" + encodeURIComponent(title.slice(0, 120)),
      "kind=" + encodeURIComponent(kLabel),
      "symbol=" + encodeURIComponent(sym),
      "game=" + encodeURIComponent(game),
      "cdal=" + encodeURIComponent(cdal),
      "what=" + encodeURIComponent(what.slice(0, 2400)),
      "repro=" + encodeURIComponent(repro.slice(0, 2400))
    ];
    ghEl.href = FORM_BASE + "&" + params.join("&");
  }}

  function buildDiscordText() {{
    var kLabel = KIND_LABEL[kindEl.value] || "Function";
    var lines = [
      "**API issue:** `" + (symEl.value.trim() || "<symbol>") + "` (" + kLabel + ")",
      "**Game:** " + (gameEl.value.trim() || "<unknown>") + " | **CDAL / BSX:** " + (cdalEl.value.trim() || "<unknown>")
    ];
    if (whatEl.value.trim()) lines.push("**What happened:** " + whatEl.value.trim());
    if (reproEl.value.trim()) lines.push("**Snippet / steps:**\\n```lua\\n" + reproEl.value.trim() + "\\n```");
    return lines.join("\\n");
  }}

  function refresh() {{
    renderContext();
    buildLinks();
  }}

  var q = new URLSearchParams(window.location.search || "");
  if (q.has("kind")) kindEl.value = normKind(q.get("kind"));
  if (q.has("symbol")) symEl.value = q.get("symbol") || "";

  kindEl.addEventListener("change", function () {{ populateDatalist(); refresh(); }});
  [symEl, gameEl, cdalEl, whatEl, reproEl].forEach(function (el) {{
    el.addEventListener("input", refresh);
  }});
  copyEl.addEventListener("click", function () {{
    window.cdalCopyText(copyEl, buildDiscordText());
  }});

  populateDatalist();
  refresh();
}})();
</script>"""
    return _shell_page(
        "",
        "Report API Issue",
        "Report an issue with a specific BSX Lua function, event, class, or alias",
        stats,
        body,
        extra_scripts=[js],
        **shell_kw,
    )


def _feature_request_mods(enrolled: list[dict]) -> list[dict]:
    """Return built-in CDAL/BSX targets plus non-excluded enrolled mods by FEATURE_REQUESTS_AUTHOR."""
    platforms = [dict(item) for item in FEATURE_REQUESTS_PLATFORM_TARGETS]
    seen_keys = {item["key"] for item in platforms}
    target = FEATURE_REQUESTS_AUTHOR.casefold()
    items = []
    for m in enrolled:
        if str(m.get("author") or "").strip().casefold() != target:
            continue
        key = str(m.get("key") or "").strip()
        if not key or key in seen_keys:
            continue
        seen_keys.add(key)
        items.append({
            "key": key,
            "name": str(m.get("name") or key),
            "nexus": str(m.get("nexus") or ""),
            "url": "",
            "url_label": "",
            "kind": "mod",
        })
    items.sort(key=lambda item: (item["name"].casefold(), item["key"]))
    return platforms + items


def _build_requests_js(request_mods: list[dict]) -> str:
    """Build deterministic requests.js embedding CDAL, BSX, Ratrider's enrolled mods, and Worker config."""
    config = {
        "apiUrl": FEATURE_REQUESTS_API_URL,
        "author": FEATURE_REQUESTS_AUTHOR,
        "mods": request_mods,
        "turnstileSitekey": FEATURE_REQUESTS_TURNSTILE_SITEKEY,
    }
    config_json = json.dumps(
        config,
        ensure_ascii=False,
        separators=(",", ":"),
        sort_keys=True,
    ).replace("<", "\\u003c")

    script = """(function () {
  "use strict";

  var CFG = window.CDAL_REQUESTS_CONFIG || { apiUrl: "", author: "Ratrider", mods: [], turnstileSitekey: "" };
  var MODS = Array.isArray(CFG.mods) ? CFG.mods : [];
  var MOD_MAP = {};
  MODS.forEach(function (m) { MOD_MAP[m.key] = m; });

  var SESSION_KEY = "cdal-fr-admin-token-session";
  var LOCAL_KEY = "cdal-fr-admin-token-local";

  var appEl = document.getElementById("fr-app");
  if (!appEl) return;

  var q = new URLSearchParams(window.location.search || "");
  var initialMod = q.get("mod") || "";
  if (!MOD_MAP[initialMod]) initialMod = "all";

  var state = {
    modFilter: initialMod,
    statusFilter: "all",
    sortBy: "votes",
    search: "",
    loading: true,
    loadError: "",
    requests: [],
    votedIds: {},
    banner: "",
    adminMode: q.has("admin"),
    adminToken: readStoredToken(),
    adminTab: "pending",
    adminLoading: false,
    adminError: "",
    adminRequests: [],
    adminCounts: { pending: 0, accepted: 0, planned: 0, shipped: 0, declined: 0 },
    modalOpen: false,
    submitting: false,
    submitError: "",
    turnstileToken: "",
    turnstileWidgetId: null
  };

  function readStoredToken() {
    try {
      var s = sessionStorage.getItem(SESSION_KEY);
      if (s) return s;
      var l = localStorage.getItem(LOCAL_KEY);
      return l || "";
    } catch (_) {
      return "";
    }
  }

  function saveStoredToken(token, remember) {
    try {
      sessionStorage.removeItem(SESSION_KEY);
      localStorage.removeItem(LOCAL_KEY);
      if (!token) return;
      if (remember) localStorage.setItem(LOCAL_KEY, token);
      else sessionStorage.setItem(SESSION_KEY, token);
    } catch (_) {}
  }

  function esc(s) {
    return String(s == null ? "" : s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function activeTheme() {
    var root = document.documentElement;
    var t = root.getAttribute("data-theme");
    if (t === "light" || t === "dark") return t;
    if (window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches) return "dark";
    return "light";
  }

  function modInfo(key) {
    return MOD_MAP[key] || { key: key, name: key, nexus: "" };
  }

  function formatRelative(iso) {
    if (!iso) return "";
    var t = Date.parse(iso);
    if (!Number.isFinite(t)) return iso;
    var diff = Math.max(0, Math.floor((Date.now() - t) / 1000));
    if (diff < 60) return "just now";
    if (diff < 3600) return Math.floor(diff / 60) + "m ago";
    if (diff < 86400) return Math.floor(diff / 3600) + "h ago";
    var days = Math.floor(diff / 86400);
    if (days < 30) return days + "d ago";
    return String(iso).slice(0, 10);
  }

  function statusBadge(status) {
    if (status === "accepted") return '<span class="badge ok">Open for Voting</span>';
    if (status === "planned") return '<span class="badge warn">Planned</span>';
    if (status === "shipped") return '<span class="badge">Shipped</span>';
    if (status === "pending") return '<span class="badge accent">Pending Review</span>';
    return '<span class="badge fail">Declined</span>';
  }

  var toastEl = null;
  var toastTimer = null;
  function showToast(msg) {
    if (!toastEl) {
      toastEl = document.createElement("div");
      toastEl.className = "fr-toast";
      toastEl.setAttribute("role", "status");
      toastEl.hidden = true;
      document.body.appendChild(toastEl);
    }
    toastEl.textContent = msg;
    toastEl.hidden = false;
    if (toastTimer) clearTimeout(toastTimer);
    toastTimer = setTimeout(function () { toastEl.hidden = true; }, 3800);
  }

  function apiFetch(path, opts) {
    var o = opts || {};
    var headers = Object.assign({}, o.headers || {});
    if (o.body !== undefined && !headers["Content-Type"]) {
      headers["Content-Type"] = "application/json";
    }
    return fetch(CFG.apiUrl + path, {
      method: o.method || "GET",
      headers: headers,
      body: o.body !== undefined ? JSON.stringify(o.body) : undefined
    }).then(function (resp) {
      return resp.text().then(function (raw) {
        var data = null;
        try { data = raw ? JSON.parse(raw) : {}; } catch (_) { data = { error: raw }; }
        if (!resp.ok) {
          var err = new Error((data && data.error) || ("HTTP " + resp.status));
          err.status = resp.status;
          throw err;
        }
        return data || {};
      });
    });
  }

  function loadPublic() {
    state.loading = true;
    state.loadError = "";
    render();
    return apiFetch("/api/requests")
      .then(function (data) {
        state.requests = Array.isArray(data.requests) ? data.requests : [];
        var voted = {};
        (data.voted_ids || []).forEach(function (id) { voted[id] = true; });
        state.votedIds = voted;
        state.loading = false;
        render();
      })
      .catch(function (err) {
        state.loading = false;
        state.loadError = (window.location.protocol === "file:")
          ? "Feature requests require the live site (file:// cannot send requests to the Worker API)."
          : ("Could not load feature requests: " + (err.message || "network error"));
        render();
      });
  }

  function loadAdmin() {
    if (!state.adminToken) return Promise.resolve();
    state.adminLoading = true;
    state.adminError = "";
    render();
    return apiFetch("/api/admin/requests", {
      headers: { Authorization: "Bearer " + state.adminToken }
    })
      .then(function (data) {
        state.adminRequests = Array.isArray(data.requests) ? data.requests : [];
        state.adminCounts = data.counts || { pending: 0, accepted: 0, planned: 0, shipped: 0, declined: 0 };
        state.adminLoading = false;
        render();
      })
      .catch(function (err) {
        state.adminLoading = false;
        if (err && err.status === 401) {
          state.adminToken = "";
          saveStoredToken("", false);
          state.adminError = "Invalid or expired maintainer token.";
        } else {
          state.adminError = "Could not load moderation queue: " + (err.message || "error");
        }
        render();
      });
  }

  function filteredPublic() {
    var terms = state.search.trim().toLowerCase().split(/\\s+/).filter(Boolean);
    var list = state.requests.filter(function (r) {
      if (state.modFilter !== "all" && r.mod_key !== state.modFilter) return false;
      if (state.statusFilter !== "all" && r.status !== state.statusFilter) return false;
      if (terms.length) {
        var mod = modInfo(r.mod_key);
        var hay = (r.title + " " + r.description + " " + r.requester + " " + mod.name).toLowerCase();
        for (var i = 0; i < terms.length; i++) {
          if (hay.indexOf(terms[i]) === -1) return false;
        }
      }
      return true;
    });
    list.sort(function (a, b) {
      if (state.sortBy === "newest") {
        return String(b.created_at || "").localeCompare(String(a.created_at || ""));
      }
      var va = Number(a.vote_count || 0), vb = Number(b.vote_count || 0);
      if (vb !== va) return vb - va;
      return String(b.created_at || "").localeCompare(String(a.created_at || ""));
    });
    return list;
  }

  function renderPublicCard(r, isAdmin) {
    var mod = modInfo(r.mod_key);
    var voted = !!state.votedIds[r.id];
    var shipped = r.status === "shipped";
    var linkUrl = mod.nexus || mod.url || "";
    var linkLabel = mod.nexus ? "Nexus page" : (mod.url_label || "Project page");
    var nexusHtml = linkUrl
      ? '<a class="fr-nexus-link" href="' + esc(linkUrl) + '" target="_blank" rel="noopener">' + esc(linkLabel) + '</a>'
      : "";
    var noteHtml = r.maintainer_note
      ? '<div class="fr-note-box"><strong>' + esc(CFG.author) + ' note:</strong> ' + esc(r.maintainer_note) + '</div>'
      : "";
    var adminControls = isAdmin
      ? '<div class="fr-admin-bar">' +
          '<select data-admin-status="' + esc(r.id) + '" aria-label="Change status">' +
            '<option value="accepted"' + (r.status === "accepted" ? " selected" : "") + '>Open for Voting</option>' +
            '<option value="planned"' + (r.status === "planned" ? " selected" : "") + '>Planned</option>' +
            '<option value="shipped"' + (r.status === "shipped" ? " selected" : "") + '>Shipped</option>' +
            '<option value="declined">Decline (Hide)</option>' +
          '</select>' +
          '<input type="text" data-note-input="' + esc(r.id) + '" value="' + esc(r.maintainer_note) + '" maxlength="500" placeholder="Optional maintainer note...">' +
          '<button type="button" data-save-note="' + esc(r.id) + '">Save Note</button>' +
          '<button type="button" class="fr-btn-danger" data-delete-id="' + esc(r.id) + '">Delete</button>' +
        '</div>'
      : "";

    return (
      '<article class="fr-card">' +
        '<button type="button" class="fr-vote-btn" data-vote-id="' + esc(r.id) + '" aria-pressed="' + (voted ? "true" : "false") + '"' + (shipped ? ' disabled title="Voting is closed for shipped requests"' : "") + '>' +
          '<span class="fr-vote-arrow">&#9650;</span>' +
          '<span class="fr-vote-cnt">' + esc(r.vote_count) + '</span>' +
          '<span class="fr-vote-lbl">' + (shipped ? "Done" : (voted ? "Voted" : "Vote")) + '</span>' +
        '</button>' +
        '<div class="fr-card-body">' +
          '<div class="fr-card-meta">' +
            '<button type="button" class="fr-mod-pill" data-mod-chip="' + esc(mod.key) + '">' + esc(mod.name) + '</button>' +
            statusBadge(r.status) +
            nexusHtml +
          '</div>' +
          '<h3 class="fr-title">' + esc(r.title) + '</h3>' +
          '<p class="fr-desc">' + esc(r.description) + '</p>' +
          '<div class="fr-byline">' +
            '<span>Requested by <strong>' + esc(r.requester || "Anonymous Player") + '</strong></span>' +
            '<span>&middot;</span>' +
            '<time datetime="' + esc(r.created_at) + '" title="' + esc(r.created_at) + '">' + esc(formatRelative(r.created_at)) + '</time>' +
          '</div>' +
          noteHtml +
          adminControls +
        '</div>' +
      '</article>'
    );
  }

  function renderAdminSection() {
    if (!state.adminMode) return "";
    if (!state.adminToken) {
      return (
        '<section class="card card-side" style="margin-bottom:16px" aria-label="Maintainer sign in">' +
          '<div class="section-head" style="margin-top:0"><h2>Maintainer Sign-In</h2><span class="sub">Moderate pending submissions and update statuses</span></div>' +
          (state.adminError ? '<div class="notice fail" style="margin-bottom:12px"><div>' + esc(state.adminError) + '</div></div>' : "") +
          '<form id="fr-admin-login-form" class="toolbar" style="margin-bottom:6px">' +
            '<input type="password" id="fr-admin-token-input" class="grow" placeholder="Paste maintainer admin token..." required autocomplete="off">' +
            '<label style="display:inline-flex;align-items:center;gap:6px;font-size:12.5px;color:var(--muted);cursor:pointer">' +
              '<input type="checkbox" id="fr-admin-remember"> Remember in this browser' +
            '</label>' +
            '<button type="submit" class="btn primary">Sign in</button>' +
            '<button type="button" id="fr-admin-close">Close</button>' +
          '</form>' +
        '</section>'
      );
    }

    var counts = state.adminCounts || {};
    var tabs = [
      { id: "pending", label: "Pending Queue (" + (counts.pending || 0) + ")" },
      { id: "public", label: "Public Board (" + ((counts.accepted || 0) + (counts.planned || 0) + (counts.shipped || 0)) + ")" },
      { id: "declined", label: "Declined (" + (counts.declined || 0) + ")" }
    ];
    var tabHtml = tabs.map(function (t) {
      return '<button type="button" class="tab-pill" data-admin-tab="' + t.id + '" aria-pressed="' + (state.adminTab === t.id ? "true" : "false") + '">' + esc(t.label) + '</button>';
    }).join("");

    var bodyHtml = "";
    if (state.adminLoading) {
      bodyHtml = '<div class="card" style="color:var(--muted)">Loading moderation queue...</div>';
    } else if (state.adminError) {
      bodyHtml = '<div class="notice fail"><div>' + esc(state.adminError) + '</div></div>';
    } else if (state.adminTab === "pending") {
      var pending = state.adminRequests.filter(function (r) { return r.status === "pending"; });
      bodyHtml = pending.length
        ? '<div class="fr-stack">' + pending.map(function (r) {
            var mod = modInfo(r.mod_key);
            return (
              '<article class="card">' +
                '<div class="fr-card-meta">' +
                  '<span class="badge">' + esc(mod.name) + '</span>' +
                  statusBadge(r.status) +
                  '<span style="margin-left:auto;font-size:12px;color:var(--muted)">' + esc(r.requester || "Anonymous Player") + ' &middot; ' + esc(formatRelative(r.created_at)) + '</span>' +
                '</div>' +
                '<h3 class="fr-title">' + esc(r.title) + '</h3>' +
                '<p class="fr-desc">' + esc(r.description) + '</p>' +
                '<div class="fr-admin-bar">' +
                  '<input type="text" data-note-input="' + esc(r.id) + '" value="' + esc(r.maintainer_note) + '" maxlength="500" placeholder="Optional public note (or reason if declining)...">' +
                  '<button type="button" class="fr-btn-ok" data-accept-id="' + esc(r.id) + '" data-target-status="accepted">Accept for Voting</button>' +
                  '<button type="button" data-accept-id="' + esc(r.id) + '" data-target-status="planned">Accept as Planned</button>' +
                  '<button type="button" class="fr-btn-danger" data-decline-id="' + esc(r.id) + '">Decline</button>' +
                  '<button type="button" class="fr-btn-danger" data-delete-id="' + esc(r.id) + '">Delete</button>' +
                '</div>' +
              '</article>'
            );
          }).join("") + '</div>'
        : '<div class="card" style="color:var(--muted)">Pending queue is clear.</div>';
    } else if (state.adminTab === "declined") {
      var declined = state.adminRequests.filter(function (r) { return r.status === "declined"; });
      bodyHtml = declined.length
        ? '<div class="fr-stack">' + declined.map(function (r) {
            var mod = modInfo(r.mod_key);
            return (
              '<article class="card">' +
                '<div class="fr-card-meta">' +
                  '<span class="badge">' + esc(mod.name) + '</span>' +
                  statusBadge(r.status) +
                  '<span style="margin-left:auto;font-size:12px;color:var(--muted)">' + esc(r.requester || "Anonymous Player") + ' &middot; ' + esc(formatRelative(r.created_at)) + '</span>' +
                '</div>' +
                '<h3 class="fr-title">' + esc(r.title) + '</h3>' +
                '<p class="fr-desc">' + esc(r.description) + '</p>' +
                (r.maintainer_note ? '<div class="fr-note-box"><strong>Note:</strong> ' + esc(r.maintainer_note) + '</div>' : "") +
                '<div class="fr-admin-bar">' +
                  '<button type="button" data-reopen-id="' + esc(r.id) + '">Reopen for Voting</button>' +
                  '<button type="button" class="fr-btn-danger" data-delete-id="' + esc(r.id) + '">Delete</button>' +
                '</div>' +
              '</article>'
            );
          }).join("") + '</div>'
        : '<div class="card" style="color:var(--muted)">No declined requests.</div>';
    } else {
      var pubAdmin = state.adminRequests.filter(function (r) {
        return r.status === "accepted" || r.status === "planned" || r.status === "shipped";
      });
      bodyHtml = pubAdmin.length
        ? '<div class="fr-stack">' + pubAdmin.map(function (r) { return renderPublicCard(r, true); }).join("") + '</div>'
        : '<div class="card" style="color:var(--muted)">No public requests yet.</div>';
    }

    return (
      '<section class="card card-side" style="margin-bottom:18px" aria-label="Maintainer moderation">' +
        '<div class="toolbar" style="justify-content:space-between">' +
          '<div class="pill-row">' + tabHtml + '</div>' +
          '<div style="display:flex;gap:6px;flex-wrap:wrap">' +
            '<button type="button" id="fr-admin-refresh">Refresh</button>' +
            '<button type="button" id="fr-admin-logout">Sign out</button>' +
          '</div>' +
        '</div>' +
        bodyHtml +
      '</section>'
    );
  }

  function render() {
    var countsByMod = {};
    state.requests.forEach(function (r) {
      countsByMod[r.mod_key] = (countsByMod[r.mod_key] || 0) + 1;
    });

    var chips = [
      '<button type="button" class="kind-chip" data-mod-chip="all" aria-pressed="' + (state.modFilter === "all" ? "true" : "false") + '">All <b>(' + state.requests.length + ')</b></button>'
    ];
    MODS.forEach(function (m) {
      chips.push(
        '<button type="button" class="kind-chip" data-mod-chip="' + esc(m.key) + '" aria-pressed="' + (state.modFilter === m.key ? "true" : "false") + '">' +
          esc(m.name) + ' <b>(' + (countsByMod[m.key] || 0) + ')</b>' +
        '</button>'
      );
    });

    var submitDisabled = MODS.length === 0 ? " disabled" : "";
    var bannerHtml = state.banner
      ? '<div class="notice" style="border-left-color:var(--ok);background:var(--ok-bg)"><div>' + esc(state.banner) + '</div><button type="button" id="fr-banner-dismiss">Dismiss</button></div>'
      : "";

    var boardHtml = "";
    if (state.loading) {
      boardHtml = '<div class="card" style="color:var(--muted)">Loading feature requests...</div>';
    } else if (state.loadError) {
      boardHtml = '<div class="notice warn"><div>' + esc(state.loadError) + '</div><button type="button" id="fr-retry-btn">Retry</button></div>';
    } else {
      var list = filteredPublic();
      boardHtml = list.length
        ? '<div class="fr-stack">' + list.map(function (r) { return renderPublicCard(r, false); }).join("") + '</div>'
        : '<div class="card" style="color:var(--muted)">No accepted requests match the current filters yet.</div>';
    }

    var footerAdminLabel = state.adminMode ? "Hide Maintainer Panel" : "Maintainer";
    var platformNames = MODS.filter(function (m) { return m.kind === "platform"; }).map(function (m) { return m.name; });
    var enrolledCount = MODS.length - platformNames.length;
    var modWord = enrolledCount === 1 ? "mod" : "mods";
    var trackingLabel = platformNames.length
      ? ("Tracking " + esc(platformNames.join(" / ")) + " &amp; " + enrolledCount + " enrolled " + modWord + " by " + esc(CFG.author))
      : ("Tracking " + enrolledCount + " enrolled " + modWord + " by " + esc(CFG.author));

    appEl.innerHTML =
      bannerHtml +
      '<div class="notice">' +
        '<div><strong>Moderation Gate:</strong> New submissions go to ' + esc(CFG.author) + '\\'s private queue first. Once accepted, requests appear here for community voting.</div>' +
        '<button type="button" class="btn primary" id="fr-open-submit"' + submitDisabled + '>+ Submit Feature Request</button>' +
      '</div>' +
      renderAdminSection() +
      '<div class="fr-chips">' + chips.join("") + '</div>' +
      '<div class="toolbar">' +
        '<input type="search" id="fr-search" class="grow" value="' + esc(state.search) + '" placeholder="Filter requests by title, description, or project..." aria-label="Filter feature requests">' +
        '<select id="fr-status-filter" aria-label="Filter by status">' +
          '<option value="all"' + (state.statusFilter === "all" ? " selected" : "") + '>All Public Statuses</option>' +
          '<option value="accepted"' + (state.statusFilter === "accepted" ? " selected" : "") + '>Open for Voting</option>' +
          '<option value="planned"' + (state.statusFilter === "planned" ? " selected" : "") + '>Planned</option>' +
          '<option value="shipped"' + (state.statusFilter === "shipped" ? " selected" : "") + '>Shipped</option>' +
        '</select>' +
        '<select id="fr-sort" aria-label="Sort requests">' +
          '<option value="votes"' + (state.sortBy === "votes" ? " selected" : "") + '>Sort: Most Voted</option>' +
          '<option value="newest"' + (state.sortBy === "newest" ? " selected" : "") + '>Sort: Newest</option>' +
        '</select>' +
      '</div>' +
      boardHtml +
      '<div class="fr-foot-bar">' +
        '<span>' + trackingLabel + ' &middot; Powered by Cloudflare Workers &amp; D1</span>' +
        '<button type="button" id="fr-admin-toggle">' + footerAdminLabel + '</button>' +
      '</div>';
  }

  var modalEl = document.getElementById("fr-modal");
  var modalFormEl = document.getElementById("fr-submit-form");
  var modSelEl = document.getElementById("fr-mod");
  var titleEl = document.getElementById("fr-title");
  var descEl = document.getElementById("fr-desc");
  var authorEl = document.getElementById("fr-author");
  var titleCountEl = document.getElementById("fr-title-count");
  var descCountEl = document.getElementById("fr-desc-count");
  var submitErrEl = document.getElementById("fr-submit-err");
  var submitBtnEl = document.getElementById("fr-submit-btn");
  var turnstileBoxEl = document.getElementById("fr-turnstile-box");

  function showSubmitError(msg) {
    if (!submitErrEl) return;
    if (!msg) {
      submitErrEl.hidden = true;
      submitErrEl.textContent = "";
    } else {
      submitErrEl.textContent = msg;
      submitErrEl.hidden = false;
    }
  }

  function mountTurnstile(attempts) {
    if (!turnstileBoxEl || !state.modalOpen) return;
    if (!window.turnstile || typeof window.turnstile.render !== "function") {
      if (attempts < 25) {
        setTimeout(function () { mountTurnstile(attempts + 1); }, 200);
      } else {
        turnstileBoxEl.innerHTML = '<span style="font-size:12px;color:var(--warn)">Turnstile widget could not load. Check content blockers and reopen this form.</span>';
      }
      return;
    }
    if (state.turnstileWidgetId !== null) {
      try { window.turnstile.remove(state.turnstileWidgetId); } catch (_) {}
      state.turnstileWidgetId = null;
    }
    turnstileBoxEl.innerHTML = "";
    state.turnstileToken = "";
    state.turnstileWidgetId = window.turnstile.render(turnstileBoxEl, {
      sitekey: CFG.turnstileSitekey,
      action: "submit_feature_request",
      theme: activeTheme(),
      callback: function (tok) {
        state.turnstileToken = tok || "";
        showSubmitError("");
      },
      "expired-callback": function () {
        state.turnstileToken = "";
      },
      "error-callback": function () {
        state.turnstileToken = "";
        showSubmitError("Turnstile verification failed. Please try the check again.");
      }
    });
  }

  function openModal() {
    if (!modalEl || !MODS.length) return;
    var platItems = MODS.filter(function (m) { return m.kind === "platform"; });
    var modItems = MODS.filter(function (m) { return m.kind !== "platform"; });
    if (platItems.length && modItems.length) {
      modSelEl.innerHTML =
        '<optgroup label="Platform">' +
          platItems.map(function (m) { return '<option value="' + esc(m.key) + '">' + esc(m.name) + '</option>'; }).join("") +
        '</optgroup>' +
        '<optgroup label="' + esc(CFG.author) + "'s Mods" + '">' +
          modItems.map(function (m) { return '<option value="' + esc(m.key) + '">' + esc(m.name) + '</option>'; }).join("") +
        '</optgroup>';
    } else {
      modSelEl.innerHTML = MODS.map(function (m) {
        return '<option value="' + esc(m.key) + '">' + esc(m.name) + '</option>';
      }).join("");
    }
    if (state.modFilter !== "all" && MOD_MAP[state.modFilter]) {
      modSelEl.value = state.modFilter;
    }
    titleEl.value = "";
    descEl.value = "";
    authorEl.value = "";
    titleCountEl.textContent = "0 / 120";
    descCountEl.textContent = "0 / 1000";
    showSubmitError("");
    state.modalOpen = true;
    modalEl.hidden = false;
    mountTurnstile(0);
    titleEl.focus();
  }

  function closeModal() {
    if (!modalEl) return;
    state.modalOpen = false;
    modalEl.hidden = true;
    state.turnstileToken = "";
  }

  function readNote(id) {
    var input = appEl.querySelector('[data-note-input="' + id + '"]');
    return input ? input.value.trim() : undefined;
  }

  function adminPatch(id, payload, okMsg) {
    return apiFetch("/api/admin/requests/" + encodeURIComponent(id), {
      method: "PATCH",
      headers: { Authorization: "Bearer " + state.adminToken },
      body: payload
    })
      .then(function () {
        showToast(okMsg);
        return Promise.all([loadAdmin(), loadPublic()]);
      })
      .catch(function (err) {
        showToast("Action failed: " + (err.message || "error"));
      });
  }

  appEl.addEventListener("click", function (e) {
    var t = e.target;
    if (!t) return;

    if (t.closest("#fr-open-submit")) { openModal(); return; }
    if (t.closest("#fr-banner-dismiss")) { state.banner = ""; render(); return; }
    if (t.closest("#fr-retry-btn")) { loadPublic(); return; }

    if (t.closest("#fr-admin-toggle")) {
      state.adminMode = !state.adminMode;
      render();
      if (state.adminMode && state.adminToken) loadAdmin();
      return;
    }
    if (t.closest("#fr-admin-close")) {
      state.adminMode = false;
      render();
      return;
    }
    if (t.closest("#fr-admin-refresh")) {
      loadAdmin();
      loadPublic();
      return;
    }
    if (t.closest("#fr-admin-logout")) {
      state.adminToken = "";
      state.adminRequests = [];
      saveStoredToken("", false);
      render();
      return;
    }

    var chip = t.closest("[data-mod-chip]");
    if (chip) {
      state.modFilter = chip.getAttribute("data-mod-chip") || "all";
      render();
      return;
    }

    var aTab = t.closest("[data-admin-tab]");
    if (aTab) {
      state.adminTab = aTab.getAttribute("data-admin-tab") || "pending";
      render();
      return;
    }

    var voteBtn = t.closest("[data-vote-id]");
    if (voteBtn) {
      var id = voteBtn.getAttribute("data-vote-id");
      if (!id || voteBtn.disabled) return;
      voteBtn.disabled = true;
      apiFetch("/api/requests/" + encodeURIComponent(id) + "/vote", { method: "POST" })
        .then(function (res) {
          var nextCnt = Number(res.vote_count || 0);
          state.requests.forEach(function (r) {
            if (r.id === id) r.vote_count = nextCnt;
          });
          state.adminRequests.forEach(function (r) {
            if (r.id === id) r.vote_count = nextCnt;
          });
          if (res.voted) state.votedIds[id] = true;
          else delete state.votedIds[id];
          render();
        })
        .catch(function (err) {
          voteBtn.disabled = false;
          showToast("Vote failed: " + (err.message || "error"));
        });
      return;
    }

    var acceptBtn = t.closest("[data-accept-id]");
    if (acceptBtn) {
      var aid = acceptBtn.getAttribute("data-accept-id");
      var nextSt = acceptBtn.getAttribute("data-target-status") || "accepted";
      var noteVal = readNote(aid);
      var body = { status: nextSt };
      if (noteVal !== undefined) body.maintainer_note = noteVal;
      adminPatch(aid, body, nextSt === "planned" ? "Accepted as Planned." : "Accepted for public voting.");
      return;
    }

    var decBtn = t.closest("[data-decline-id]");
    if (decBtn) {
      var did = decBtn.getAttribute("data-decline-id");
      var dNote = readNote(did);
      var dBody = { status: "declined" };
      if (dNote !== undefined) dBody.maintainer_note = dNote;
      adminPatch(did, dBody, "Request declined.");
      return;
    }

    var reopenBtn = t.closest("[data-reopen-id]");
    if (reopenBtn) {
      var rid = reopenBtn.getAttribute("data-reopen-id");
      adminPatch(rid, { status: "accepted" }, "Reopened for voting.");
      return;
    }

    var saveNoteBtn = t.closest("[data-save-note]");
    if (saveNoteBtn) {
      var nid = saveNoteBtn.getAttribute("data-save-note");
      var nVal = readNote(nid) || "";
      adminPatch(nid, { maintainer_note: nVal }, "Saved maintainer note.");
      return;
    }

    var delBtn = t.closest("[data-delete-id]");
    if (delBtn) {
      var delId = delBtn.getAttribute("data-delete-id");
      if (!window.confirm("Permanently delete this request and its votes?")) return;
      apiFetch("/api/admin/requests/" + encodeURIComponent(delId), {
        method: "DELETE",
        headers: { Authorization: "Bearer " + state.adminToken }
      })
        .then(function () {
          showToast("Request deleted.");
          return Promise.all([loadAdmin(), loadPublic()]);
        })
        .catch(function (err) {
          showToast("Delete failed: " + (err.message || "error"));
        });
    }
  });

  appEl.addEventListener("submit", function (e) {
    if (!e.target || e.target.id !== "fr-admin-login-form") return;
    e.preventDefault();
    var tokInput = document.getElementById("fr-admin-token-input");
    var remInput = document.getElementById("fr-admin-remember");
    var token = tokInput ? tokInput.value.trim() : "";
    if (!token) return;
    state.adminToken = token;
    saveStoredToken(token, !!(remInput && remInput.checked));
    loadAdmin();
  });

  appEl.addEventListener("input", function (e) {
    if (e.target && e.target.id === "fr-search") {
      var pos = e.target.selectionStart;
      state.search = e.target.value;
      render();
      var el = document.getElementById("fr-search");
      if (el) {
        el.focus();
        if (typeof pos === "number") el.setSelectionRange(pos, pos);
      }
    }
  });

  appEl.addEventListener("change", function (e) {
    var t = e.target;
    if (!t) return;
    if (t.id === "fr-status-filter") { state.statusFilter = t.value; render(); return; }
    if (t.id === "fr-sort") { state.sortBy = t.value; render(); return; }
    var stId = t.getAttribute("data-admin-status");
    if (stId) {
      var note = readNote(stId);
      var payload = { status: t.value };
      if (note !== undefined) payload.maintainer_note = note;
      adminPatch(stId, payload, "Updated status.");
    }
  });

  if (modalEl) {
    document.getElementById("fr-modal-close").addEventListener("click", closeModal);
    document.getElementById("fr-modal-cancel").addEventListener("click", closeModal);
    modalEl.addEventListener("click", function (e) {
      if (e.target === modalEl) closeModal();
    });
    document.addEventListener("keydown", function (e) {
      if (e.key === "Escape" && state.modalOpen) closeModal();
    });
    titleEl.addEventListener("input", function () {
      titleCountEl.textContent = titleEl.value.length + " / 120";
    });
    descEl.addEventListener("input", function () {
      descCountEl.textContent = descEl.value.length + " / 1000";
    });
    modalFormEl.addEventListener("submit", function (e) {
      e.preventDefault();
      if (state.submitting) return;
      var modKey = modSelEl.value;
      var title = titleEl.value.trim();
      var description = descEl.value.trim();
      var requester = authorEl.value.trim();

      if (title.length < 5 || title.length > 120) {
        showSubmitError("Short title must be between 5 and 120 characters.");
        return;
      }
      if (description.length < 10 || description.length > 1000) {
        showSubmitError("Details must be between 10 and 1000 characters.");
        return;
      }
      if (!state.turnstileToken) {
        showSubmitError("Complete the Cloudflare Turnstile verification check before submitting.");
        return;
      }

      state.submitting = true;
      submitBtnEl.disabled = true;
      showSubmitError("");

      apiFetch("/api/requests", {
        method: "POST",
        body: {
          mod_key: modKey,
          title: title,
          description: description,
          requester: requester,
          turnstile_token: state.turnstileToken
        }
      })
        .then(function () {
          state.submitting = false;
          submitBtnEl.disabled = false;
          if (window.turnstile && state.turnstileWidgetId !== null) {
            try { window.turnstile.reset(state.turnstileWidgetId); } catch (_) {}
          }
          closeModal();
          state.banner = "Request received! It is now in " + CFG.author + "'s private pending queue and stays hidden until accepted.";
          render();
          if (state.adminMode && state.adminToken) loadAdmin();
        })
        .catch(function (err) {
          state.submitting = false;
          submitBtnEl.disabled = false;
          state.turnstileToken = "";
          if (window.turnstile && state.turnstileWidgetId !== null) {
            try { window.turnstile.reset(state.turnstileWidgetId); } catch (_) {}
          }
          showSubmitError(err.message || "Could not submit request.");
        });
    });
  }

  loadPublic();
  if (state.adminMode && state.adminToken) {
    loadAdmin();
  }
})();
"""
    return f"window.CDAL_REQUESTS_CONFIG={config_json};\n{script}"


def _build_requests(stats: dict, **shell_kw) -> str:
    body = f"""
  <noscript><div class="notice warn"><div>JavaScript is required to load, submit, and vote on feature requests.</div></div></noscript>
  <div id="fr-app"></div>

  <div class="fr-modal-backdrop" id="fr-modal" role="dialog" aria-modal="true" aria-labelledby="fr-modal-title" hidden>
    <div class="fr-modal">
      <div class="fr-modal-head">
        <div>
          <h2 id="fr-modal-title">Submit Feature Request</h2>
          <div class="kpi-sub" style="margin-top:2px">Sent to {escape(FEATURE_REQUESTS_AUTHOR)}'s private moderation queue before appearing publicly.</div>
        </div>
        <button type="button" id="fr-modal-close" aria-label="Close modal">Close</button>
      </div>
      <form id="fr-submit-form" class="fr-modal-body">
        <div class="report-field">
          <label for="fr-mod">Project / Mod</label>
          <select id="fr-mod" required></select>
        </div>
        <div class="report-field">
          <div class="fr-field-head">
            <label for="fr-title">Short title</label>
            <span class="fr-count" id="fr-title-count">0 / 120</span>
          </div>
          <input type="text" id="fr-title" maxlength="120" minlength="5" required placeholder="e.g. Save and load multi-light studio presets as JSON">
        </div>
        <div class="report-field">
          <div class="fr-field-head">
            <label for="fr-desc">Details &amp; use case</label>
            <span class="fr-count" id="fr-desc-count">0 / 1000</span>
          </div>
          <textarea id="fr-desc" maxlength="1000" minlength="10" required placeholder="Describe how the feature should work and why it helps..."></textarea>
        </div>
        <div class="report-field">
          <label for="fr-author">Nexus or Discord name (optional)</label>
          <input type="text" id="fr-author" maxlength="48" placeholder="Leave blank to post as Anonymous Player">
        </div>
        <div class="fr-turnstile-wrap">
          <div id="fr-turnstile-box"></div>
        </div>
        <div class="notice fail" id="fr-submit-err" style="margin-bottom:0" hidden></div>
        <div class="report-actions" style="justify-content:flex-end">
          <button type="button" id="fr-modal-cancel">Cancel</button>
          <button type="submit" class="btn primary" id="fr-submit-btn">Submit Request</button>
        </div>
      </form>
    </div>
  </div>
"""
    scripts = [
        '<script src="https://challenges.cloudflare.com/turnstile/v0/api.js?render=explicit" async defer></script>',
        f'<script src="{escape(_asset_url("requests.js", shell_kw.get("asset_versions")))}"></script>',
    ]
    return _shell_page(
        "requests.html",
        "Feature Requests",
        f"Feature requests and community voting for CDAL, BSX, and {FEATURE_REQUESTS_AUTHOR}'s mods",
        stats,
        body,
        extra_scripts=scripts,
        **shell_kw,
    )


def build_site_files(
    data: dict,
    lua_api: dict,
    examples: list[dict],
    *,
    root: Path,
    docs: list[dict] | None = None,
    discord_url: str = "https://discord.gg/Ucyp39ayUX",
    support_url: str = "https://ko-fi.com/ratrider",
    asset_versions: dict[str, str] | None = None,
) -> tuple[dict[str, str], dict]:
    """Build the Hub static files (HTML/CSS/JS + docs.js + examples.js) and summary counts."""
    clean_api = strip_em_dash(dict(lua_api))
    clean_api.setdefault("aliases", {})
    clean_api.setdefault("counts", {"functions": 0, "events": 0, "classes": 0, "properties": 0})
    clean_api.setdefault("categories", [])
    clean_api.setdefault("functions", [])
    clean_api.setdefault("events", [])
    clean_api.setdefault("classes", [])

    clean_examples = strip_em_dash(examples)
    clean_docs = strip_em_dash(docs or [])
    gb = data.get("game_builds") or {"ids": [], "builds": []}
    builds = gb.get("builds") or []
    newest = builds[0] if builds else None
    enrolled = [m for m in data.get("mods", []) if m.get("group") == "enrolled"]

    ids_list = gb.get("ids") or []
    kind_counts = collections.Counter(row[2] for row in ids_list if len(row) >= 3)
    ns_count = len({row[1].split("::", 1)[0] for row in ids_list if len(row) >= 2 and row[1]})

    cdal_ver, bsx_ver = _read_versions(root)
    marks = _read_marks(root)
    patch_date = (data.get("patch") or {}).get("date") or (newest.get("added") if newest else "") or ""

    stats = {
        "cdal_ver": cdal_ver,
        "bsx_ver": bsx_ver,
        "newest_build": newest["build"] if newest else "",
        "game_version": ((newest.get("game_version") or newest["build"]) if newest else ""),
        "patch_date": patch_date,
        "found_ids": newest["ids"]["found"] if newest else 0,
        "total_ids": newest["ids"]["total"] if newest else len(ids_list),
        # Every live ID, whatever build has it; the newest build's total leaves out its gone and held ones.
        "cataloged_ids": len(ids_list),
        "newest_ids": dict(newest["ids"]) if newest else {},
        "kind_counts": {k: kind_counts.get(k, 0) for k in ("function", "code", "offset", "data", "vtable")},
        "ns_count": ns_count,
        "lua_funcs": clean_api["counts"].get("functions", len(clean_api["functions"])),
        "lua_events": clean_api["counts"].get("events", len(clean_api["events"])),
        "lua_classes": clean_api["counts"].get("classes", len(clean_api["classes"])),
        "lua_cat_count": len(clean_api.get("categories") or []),
        "recipe_count": sum(1 for e in clean_examples if e.get("featured")),
        "lua_example_count": sum(1 for e in clean_examples if not e.get("featured") and e.get("kind") != "native_cpp"),
        "native_example_count": sum(1 for e in clean_examples if not e.get("featured") and e.get("kind") == "native_cpp"),
        "doc_count": len(clean_docs),
    }

    examples_body = json.dumps(clean_examples, ensure_ascii=False, separators=(",", ":"), sort_keys=True).replace("<", "\\u003c")
    docs_body = json.dumps(clean_docs, ensure_ascii=False, separators=(",", ":"), sort_keys=True).replace("<", "\\u003c")
    docs_js_text = f"window.CDAL_DOCS={docs_body};\n"
    examples_js_text = f"window.CDAL_EXAMPLES={examples_body};\n"
    request_mods = _feature_request_mods(enrolled)
    requests_js_text = _build_requests_js(request_mods)
    versions = dict(asset_versions or {})
    versions.setdefault("site.css", _asset_v(CSS))
    versions.setdefault("common.js", _asset_v(COMMON_JS))
    versions.setdefault("docs.js", _asset_v(docs_js_text))
    versions.setdefault("examples.js", _asset_v(examples_js_text))
    versions.setdefault("requests.js", _asset_v(requests_js_text))
    shell_kw = {
        "marks": marks,
        "discord_url": discord_url,
        "support_url": support_url,
        "asset_versions": versions,
    }

    files = {
        "site.css": CSS,
        "common.js": COMMON_JS,
        "docs.js": docs_js_text,
        "examples.js": examples_js_text,
        "requests.js": requests_js_text,
        "index.html": _build_overview(stats, enrolled, builds, data.get("latest_game"), data.get("patch"),
                                      **shell_kw),
        "docs.html": _build_docs(clean_docs, stats, **shell_kw),
        "lua-api.html": _build_lua_api(clean_api, stats, **shell_kw),
        "report-api.html": _build_report_api(clean_api, stats, **shell_kw),
        "examples.html": _build_examples(clean_examples, stats, **shell_kw),
        "game-builds.html": _build_game_builds(builds, stats, **shell_kw),
        "mods.html": _build_mods(enrolled, builds, stats, data.get("latest_game"), data.get("patch"), **shell_kw),
        "requests.html": _build_requests(stats, **shell_kw),
    }
    return files, stats
