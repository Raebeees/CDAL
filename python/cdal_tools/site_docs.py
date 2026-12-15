"""Markdown documentation collector and safe HTML renderer for the CDAL & BSX Hub."""

from __future__ import annotations

import re
from html import escape, unescape
from pathlib import Path

REPO_URL = "https://github.com/cdal-dev/CDAL"
REPO_BLOB_BASE = "https://github.com/cdal-dev/CDAL/blob/main/"
REPO_TREE_BASE = "https://github.com/cdal-dev/CDAL/tree/main/"
REPO_RAW_BASE = "https://raw.githubusercontent.com/cdal-dev/CDAL/main/"

TRANSLATED_LANGS: tuple[tuple[str, str], ...] = (
    ("fr", "Français"),
    ("de", "Deutsch"),
    ("es", "Español"),
    ("zh-CN", "简体中文"),
    ("ja", "日本語"),
    ("ko", "한국어"),
)

TRANSLATED_FILES: frozenset[str] = frozenset({
    "docs/guides/QUICKSTART.md",
    "docs/guides/GAME_UPDATES.md",
    "docs/guides/PORTING_GUIDE.md",
    "docs/guides/ENROLL.md",
    "docs/guides/STUDIO.md",
})

# (slug, group, short_title, repo_rel_path, summary)
DOC_SPECS: tuple[tuple[str, str, str, str, str], ...] = (
    # Players
    ("quickstart", "Players", "Quickstart & Install", "docs/guides/QUICKSTART.md",
     "Install CDAL, verify load, and build a first plugin."),
    ("game-updates", "Players", "After a Game Update", "docs/guides/GAME_UPDATES.md",
     "Run Update CDAL.cmd and check build status."),
    ("reporting", "Players", "Report a Problem", "docs/guides/REPORTING.md",
     "Collect logs and file a bug report."),
    # Mod Authors
    ("porting-guide", "Mod Authors", "Porting an .asi Mod", "docs/guides/PORTING_GUIDE.md",
     "Migrate a mod from hardcoded patterns to CDAL."),
    ("mod-authors", "Mod Authors", "Using CDAL in a Plugin", "docs/guides/MOD_AUTHORS.md",
     "Rules, shared hooks, shipping, and Nexus requirements."),
    ("studio", "Mod Authors", "CDAL Studio", "docs/guides/STUDIO.md",
     "Desktop workbench and CLI for porting, Lua, and live inspection."),
    ("interop", "Mod Authors", "Interop & Load Order", "docs/guides/INTEROP.md",
     "Lua exports, hook overrides, BSX services, and chains."),
    ("packs", "Mod Authors", "Site Packs", "docs/guides/PACKS.md",
     "Keep mod-specific addresses working across game updates."),
    ("request-ids", "Mod Authors", "Requesting IDs", "docs/guides/REQUEST_IDS.md",
     "Find missing addresses and request shared CDAL IDs."),
    ("enroll", "Mod Authors", "Enrolling a Mod", "docs/guides/ENROLL.md",
     "Register features for automatic patch-day tracking."),
    # BSX & BSX Lua
    ("bsx-integration", "BSX & BSX Lua", "Integrating with BSX & Lua", "docs/guides/BSX_INTEGRATION.md",
     "Choose a mod layer, use BSX services, and respect C++/Lua boundaries."),
    ("lua-first-mod", "BSX & BSX Lua", "Your First Lua Mod", "bsx/lua/FIRST_MOD.md",
     "Write, test offline, and run a sandboxed Lua mod."),
    ("lua-guide", "BSX & BSX Lua", "BSX Lua Guide", "bsx/lua/README.md",
     "Tiers, manifests, tweaks.json packs, UI, audio, and runtime."),
    ("lua-abilities", "BSX & BSX Lua", "Lua Action Timing and Visual Abilities", "docs/guides/BSX_ABILITIES.md",
     "Observe action layers, select targets and control visual abilities with experimental Lua API 10."),
    ("lua-game-reads", "BSX & BSX Lua", "Lua Game Reads", "bsx/lua/GAME_READS.md",
     "Read-only player, inventory, equipment, and world snapshots."),
    ("lua-hook-rules", "BSX & BSX Lua", "Lua Hook Rules", "bsx/lua/HOOK_RULES.md",
     "Native-tier cdal.rule mid hooks and memory safety."),
    ("lua-policies", "BSX & BSX Lua", "Lua Policies", "bsx/lua/POLICIES.md",
     "Host-owned typed gameplay and weather policies."),
    ("bsx-guide", "BSX & BSX Lua", "BSX Plugin Loader", "bsx/README.md",
     "BlackSpace Extender architecture, API helpers, and diagnostics."),
    ("bsx-first-plugin", "BSX & BSX Lua", "Your First BSX Plugin", "bsx/FIRST_PLUGIN.md",
     "Build and test a native C/C++ BSX plugin from the SDK."),
    ("bsx-events", "BSX & BSX Lua", "BSX Events Reference", "bsx/EVENTS.md",
     "Lifecycle, save, equip, stat, key, and combat events."),
    ("bsx-cosave", "BSX & BSX Lua", "BSX CoSave", "bsx/COSAVE.md",
     "Per-save-slot persistent storage for plugins and scripts."),
    ("bsx-overlay", "BSX & BSX Lua", "BSX Overlay", "bsx/overlay/README.md",
     "Opt-in F10 ImGui workspace, console, and DX12/ReShade notes."),
    # Reference & Agents
    ("api-reference", "Reference & Agents", "C / C++ API Reference", "docs/agents/API.md",
     "CDAL lookup, hooks, site pack, and BSX C/C++ signatures."),
    ("porting-recipes", "Reference & Agents", "Porting Recipes", "docs/agents/PORTING.md",
     "Before/after code recipes for hooks, patches, and globals."),
    ("id-finding", "Reference & Agents", "Finding IDs in Game Code", "docs/agents/ID_FINDING.md",
     "Repair broken IDs and find new ones from game binaries only."),
    ("contributing", "Reference & Agents", "Contributing & Patch Day", "CONTRIBUTING.md",
     "Fork PR workflow, helping resolve IDs on Patch Day, and rules."),
    ("agents", "Reference & Agents", "AI Coding Agents", "AGENTS.md",
     "Rules, porting workflow, and checklist for coding agents."),
    ("format", "Reference & Agents", "File & Database Formats", "docs/reference/FORMAT.md",
     "Symbol JSON, .cdal binary format, site packs, and dumps."),
    ("enrollment-ref", "Reference & Agents", "Enrollment Format", "docs/reference/ENROLLMENT.md",
     "db/mods schema, CLI enrollment codes, and BSX Lua scripts."),
)

PATH_TO_SLUG: dict[str, str] = {rel: slug for slug, _, _, rel, _ in DOC_SPECS}

_LANG_MAP = {
    "c": "cpp",
    "cpp": "cpp",
    "c++": "cpp",
    "h": "cpp",
    "hpp": "cpp",
    "cmake": "cmake",
    "lua": "lua",
    "json": "json",
    "jsonc": "json",
    "ini": "ini",
    "powershell": "cli",
    "pwsh": "cli",
    "ps1": "cli",
    "bash": "cli",
    "sh": "cli",
    "cmd": "cli",
    "cli": "cli",
    "log": "log",
    "tree": "tree",
    "sig": "sig",
}

_PILL_LABELS = {
    "cpp": "C++",
    "cmake": "CMAKE",
    "cli": "CLI",
    "lua": "LUA",
    "json": "JSON",
    "ini": "INI",
    "tree": "FILES",
    "log": "LOG",
    "sig": "SIG",
    "txt": "TEXT",
}

_CMD_INLINE_RE = re.compile(
    r"^(?:python3?|cdal(?:-studio)?|bsx-(?:lua-run|doctor|approve)|cmake|ctest|cargo|npm|git|cl|"
    r"Get-FileHash|(?:Update CDAL|Keep CDAL updated|Collect report|Approve BSX scripts)\.cmd)(?=\s|$)"
    r"|^--[a-z0-9-]+(?:\s|$)"
    r"|^-D[A-Z0-9_]+(?:=|$)"
)
_INI_INLINE_RE = re.compile(
    r"^\[[A-Za-z0-9_. -]+\](?:\s+[A-Za-z0-9_.-]+=\S*)?$"
    r"|^[A-Z][A-Za-z0-9_]+=(?:0|1|true|false|\d+)$"
)
_API_INLINE_RE = re.compile(
    r"^(?:bsx|game|cdal|mem|config|pack|panel|rule|handle)[.:][A-Za-z0-9_.:(){}\[\], *\"'-]+$"
    r"|^[A-Za-z_][A-Za-z0-9_]*::[A-Za-z0-9_:*~]+(?:\([^)]*\))?$"
    r"|^(?:cdal|bsx)_[a-z0-9_]+(?:\([^)]*\))?$"
    r"|^[a-zA-Z_][A-Za-z0-9_.:]*\([^)\n]*\)$"
)
_NUM_INLINE_RE = re.compile(
    r"^[+-]?0x[0-9a-fA-F]+(?:\.\.[+-]?0x[0-9a-fA-F]+)?$"
    r"|^(?:r(?:ax|bx|cx|dx|si|di|bp|sp|8|9|10|11|12|13|14|15)[dwb]?|"
    r"e(?:ax|bx|cx|dx|si|di|bp|sp)|xmm(?:1[0-5]|[0-9])(?:\.f(?:32|64)(?:\[[^\]]+\])?)?)$"
)
_EXT_PATH_RE = re.compile(
    r"\.(?:exe|dll|asi|ini|json|lua|cpp|hpp|h|c|log|cdal|zip|cmd|ps1|md|txt|pdb|effect|lib)$",
    re.IGNORECASE,
)

_ATX_RE = re.compile(r"^[ ]{0,3}(#{1,6})[ \t]+(.+?)(?:[ \t]+#+[ \t]*)?$")
_HR_RE = re.compile(r"^[ ]{0,3}(?:(\*[ \t]*){3,}|(-[ \t]*){3,}|(_[ \t]*){3,})$")
_FENCE_RE = re.compile(r"^([ ]{0,3})(`{3,}|~{3,})([^\n]*)$")
_UL_RE = re.compile(r"^([ ]*)([-*+])[ \t]+(.*)$")
_OL_RE = re.compile(r"^([ ]*)(\d+)[.)][ \t]+(.*)$")
_ANCHOR_TAG_RE = re.compile(r'<a\s+(?:id|name)="([A-Za-z0-9._-]+)"\s*>\s*</a>', re.IGNORECASE)
_STANDALONE_ANCHOR_RE = re.compile(r'^[ ]{0,3}<a\s+(?:id|name)="([A-Za-z0-9._-]+)"\s*>\s*</a>[ \t]*$', re.IGNORECASE)
_TABLE_SEP_RE = re.compile(r"^\|?(?:[ \t]*:?-{1,}:?[ \t]*\|)+[ \t]*:?-{1,}:?[ \t]*\|?$|^[ \t]*:?-{3,}:?[ \t]*\|[ \t]*:?-{1,}:?[ \t]*$")
_CALLOUT_RE = re.compile(r"^\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION)\][ \t]*(.*)$", re.IGNORECASE)
_TASK_RE = re.compile(r"^\[([ xX])\][ \t]+(.*)$")
_BARE_URL_RE = re.compile(r"(?<![\"'=])(https?://[^\s<>\[\]()\x00]+(?:\([^\s<>\[\]()\x00]*\)[^\s<>\[\]()\x00]*)*)")
_STANDALONE_IMG_RE = re.compile(r"^[ ]{0,3}!\[([^\]]*)\]\(([^)\s]+)(?:\s+\"([^\"]*)\")?\)[ \t]*$")

_CALLOUT_LABELS = {
    "note": "Note",
    "tip": "Tip",
    "important": "Important",
    "warning": "Warning",
    "caution": "Caution",
}


def gfm_slug(text: str) -> str:
    """Return GitHub-Flavored Markdown anchor slug (preserving underscores)."""
    s = re.sub(r"`([^`]*)`", r"\1", text)
    s = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", s)
    s = re.sub(r"[*~]", "", s)
    s = s.strip().lower()
    out: list[str] = []
    for ch in s:
        if ch.isalnum() or ch in ("-", "_"):
            out.append(ch)
        elif ch == " ":
            out.append("-")
    return "".join(out) or "section"


def _infer_lang(code: str, info: str) -> str:
    raw = (info or "").strip().split()[0].lower() if (info or "").strip() else ""
    explicit = _LANG_MAP.get(raw)
    if explicit:
        return explicit
    if raw and raw not in ("text", "txt", "plaintext"):
        return "txt"
    lines = [ln for ln in code.splitlines() if ln.strip()]
    if not lines:
        return "txt"
    first = lines[0].strip()
    if re.search(r"\b(?:add_library|target_link_libraries|target_compile_features|cmake_minimum_required|find_package)\s*\(", code):
        return "cmake"
    if any(re.match(r"^\[[^\]\n]+\]\s*$", ln.strip()) for ln in lines) and any(
        re.match(r"^[A-Za-z0-9_.-]+\s*=", ln.strip()) for ln in lines
    ):
        return "ini"
    if first.startswith(("{", "[")) and '":' in code:
        return "json"
    if any(x in code for x in ("#include ", "std::", "cdal::", "bsx_plugin_")):
        return "cpp"
    if len(lines) >= 2 and first.endswith("/") and lines[1].startswith(("  ", "\t", "├", "└", "│")):
        return "tree"
    cli_prefixes = (
        "python ", "python3 ", "cdal ", "cdal-studio ", "bsx-lua-run ", "cmake ", "ctest ",
        "cargo ", "npm ", "git ", "cd ", "cl ", "set ", "$env:", "powershell",
        "Get-FileHash ", "Update CDAL.cmd", "tools\\", "./",
    )
    for ln in lines:
        s = ln.strip()
        if s.startswith("#") or s.startswith("REM "):
            continue
        if s.startswith(cli_prefixes):
            return "cli"
        break
    if re.search(r"\b(?:local\s+\w+|bsx\.\w+|game\.\w+\()", code):
        return "lua"
    if any(re.match(r"^(?:\[[A-Za-z0-9_ .:-]+\]\s+|(?:info|warn|error|debug)\s+\[)", ln.strip()) for ln in lines):
        return "log"
    return "txt"


def _inline_code_html(raw: str) -> str:
    """Wrap inline code span with a semantic class for subtle syntax coloring."""
    s = raw.strip()
    is_path = (
        " " not in s
        and not s.startswith(("http://", "https://"))
        and not any(ch in s for ch in "()\"'")
        and (("/" in s or "\\" in s) or bool(_EXT_PATH_RE.search(s)))
    )
    cls = ""
    if _CMD_INLINE_RE.match(s):
        cls = "ic-cmd"
    elif _INI_INLINE_RE.match(s):
        cls = "ic-ini"
    elif is_path:
        cls = "ic-path"
    elif _API_INLINE_RE.match(s):
        cls = "ic-api"
    elif _NUM_INLINE_RE.match(s):
        cls = "ic-num"
    if cls:
        return f'<code class="{cls}">{escape(raw)}</code>'
    return f"<code>{escape(raw)}</code>"


def _safe_url(url: str) -> bool:
    u = url.strip()
    if not u:
        return False
    if u.startswith("#"):
        return True
    m = re.match(r"^([a-zA-Z][a-zA-Z0-9+.-]*):", u)
    if m:
        return m.group(1).lower() in ("http", "https", "mailto")
    return True


def _resolve_target(
    target: str,
    *,
    slug: str,
    rel_path: str,
    root: Path,
    path_to_slug: dict[str, str],
    is_image: bool = False,
) -> tuple[str, bool, bool]:
    """Resolve a Markdown link or image target.

    Returns (href_or_src, is_internal_doc_link, is_allowed).
    """
    t = target.strip()
    if not _safe_url(t):
        return "", False, False
    if t.startswith("#"):
        anchor = t[1:]
        return f"#{slug}/{anchor}" if anchor else f"#{slug}", True, True
    if re.match(r"^(?:https?|mailto):", t, re.IGNORECASE):
        return t, False, True

    path_part, _, anchor = t.partition("#")
    if not path_part:
        return f"#{slug}", True, True

    doc_dir = (root / rel_path).parent
    try:
        resolved = (doc_dir / path_part).resolve()
        rel = resolved.relative_to(root.resolve()).as_posix()
    except (OSError, ValueError):
        return REPO_BLOB_BASE + path_part.lstrip("./") + (f"#{anchor}" if anchor else ""), False, True

    if is_image:
        return REPO_RAW_BASE + rel, False, True

    if rel in path_to_slug:
        target_slug = path_to_slug[rel]
        href = f"#{target_slug}/{anchor}" if anchor else f"#{target_slug}"
        return href, True, True

    if resolved.is_dir():
        return REPO_TREE_BASE + rel, False, True

    return REPO_BLOB_BASE + rel + (f"#{anchor}" if anchor else ""), False, True


def _parse_md_link_at(text: str, pos: int) -> tuple[bool, str, str, str, int] | None:
    """Parse `[label](target "title")` or `![alt](target "title")` starting at `pos`."""
    is_img = text.startswith("![", pos)
    if not is_img and text[pos:pos + 1] != "[":
        return None
    i = pos + (2 if is_img else 1)
    depth = 1
    n = len(text)
    while i < n and depth > 0:
        ch = text[i]
        if ch == "\\" and i + 1 < n:
            i += 2
            continue
        if ch == "[":
            depth += 1
        elif ch == "]":
            depth -= 1
            if depth == 0:
                break
        i += 1
    if depth != 0 or i + 1 >= n or text[i + 1] != "(":
        return None
    label = text[pos + (2 if is_img else 1):i]
    j = i + 2
    pdepth = 1
    in_quote = ""
    while j < n and pdepth > 0:
        ch = text[j]
        if ch == "\\" and j + 1 < n:
            j += 2
            continue
        if in_quote:
            if ch == in_quote:
                in_quote = ""
        else:
            if ch in ('"', "'"):
                in_quote = ch
            elif ch == "(":
                pdepth += 1
            elif ch == ")":
                pdepth -= 1
                if pdepth == 0:
                    break
        j += 1
    if pdepth != 0:
        return None
    raw_dest = text[i + 2:j].strip()
    title = ""
    tm = re.match(r'^(\S+)(?:\s+["\']([^"\']*)["\'])?$', raw_dest)
    url = tm.group(1) if tm else raw_dest
    if tm and tm.group(2):
        title = tm.group(2)
    if url.startswith("<") and url.endswith(">"):
        url = url[1:-1]
    return is_img, label, url, title, j + 1


def _render_inline(
    text: str,
    *,
    slug: str,
    rel_path: str,
    root: Path,
    path_to_slug: dict[str, str],
) -> str:
    """Render inline Markdown safely into HTML."""
    tokens: list[str] = []

    def stash(html_chunk: str) -> str:
        idx = len(tokens)
        tokens.append(html_chunk)
        return f"\x00T{idx}\x00"

    # 1. Protect explicit inline anchors (<a id="..."></a>)
    work = _ANCHOR_TAG_RE.sub(
        lambda m: stash(f'<span id="{escape(m.group(1), quote=True)}" class="doc-anchor"></span>'),
        text,
    )

    # 2. Protect inline code spans (double then single backticks)
    work = re.sub(r"``([^\n]+?)``", lambda m: stash(_inline_code_html(m.group(1).strip())), work)
    work = re.sub(r"`([^`\n]+?)`", lambda m: stash(_inline_code_html(m.group(1))), work)

    # 3. Parse links and images before HTML-escaping delimiters, escaping non-link text in chunks
    out: list[str] = []
    pos = 0
    n = len(work)
    while pos < n:
        idx_bracket = work.find("[", pos)
        idx_bang = work.find("![", pos)
        candidates = [c for c in (idx_bracket, idx_bang) if c != -1]
        if not candidates:
            out.append(escape(work[pos:], quote=False))
            break
        nxt = min(candidates)
        if nxt > pos and work[nxt - 1] == "!" and nxt == idx_bracket:
            nxt -= 1
        out.append(escape(work[pos:nxt], quote=False))
        parsed = _parse_md_link_at(work, nxt)
        if parsed is None:
            out.append(escape(work[nxt], quote=False))
            pos = nxt + 1
            continue
        is_img, label, raw_url, title, end_pos = parsed
        resolved_url, is_internal, allowed = _resolve_target(
            unescape(raw_url),
            slug=slug,
            rel_path=rel_path,
            root=root,
            path_to_slug=path_to_slug,
            is_image=is_img,
        )
        if is_img:
            alt_text = escape(re.sub(r"\x00T\d+\x00", "", label), quote=True)
            if allowed and resolved_url:
                t_attr = f' title="{escape(title, quote=True)}"' if title else ""
                out.append(stash(f'<img class="doc-img" src="{escape(resolved_url, quote=True)}" alt="{alt_text}" loading="lazy"{t_attr}>'))
            else:
                out.append(alt_text)
        else:
            rendered_label = _render_inline_emphasis_and_urls(
                escape(label, quote=False), tokens
            )
            if allowed and resolved_url:
                t_attr = f' title="{escape(title, quote=True)}"' if title else ""
                if is_internal:
                    out.append(stash(f'<a class="doc-int-link" href="{escape(resolved_url, quote=True)}"{t_attr}>{rendered_label}</a>'))
                else:
                    out.append(stash(f'<a href="{escape(resolved_url, quote=True)}" target="_blank" rel="noopener"{t_attr}>{rendered_label}</a>'))
            else:
                out.append(rendered_label)
        pos = end_pos

    joined = "".join(out)
    joined = _render_inline_emphasis_and_urls(joined, tokens)

    # Restore tokens recursively in case a link label contained a code token
    for _ in range(4):
        if "\x00T" not in joined:
            break
        joined = re.sub(r"\x00T(\d+)\x00", lambda m: tokens[int(m.group(1))], joined)
    return joined


def _render_inline_emphasis_and_urls(escaped_text: str, tokens: list[str]) -> str:
    """Apply emphasis, strikethrough, and bare-URL auto-linking across sentinel tokens."""
    # Sentinel tokens (\x00T0\x00) contain no markdown punctuation, so regexes can wrap them cleanly.
    s = re.sub(r"\\([\\`*_{}\[\]()#+\-.!|])", r"\1", escaped_text)

    def _url_sub(m: re.Match[str]) -> str:
        url = m.group(1)
        trimmed = ""
        while url and url[-1] in ".,;:!?":
            trimmed = url[-1] + trimmed
            url = url[:-1]
        idx = len(tokens)
        tokens.append(f'<a href="{escape(unescape(url), quote=True)}" target="_blank" rel="noopener">{url}</a>')
        return f"\x00T{idx}\x00{trimmed}"

    s = _BARE_URL_RE.sub(_url_sub, s)
    s = re.sub(r"\*\*\*([^\n*]+?)\*\*\*", r"<strong><em>\1</em></strong>", s)
    s = re.sub(r"\*\*([^\n*]+?)\*\*", r"<strong>\1</strong>", s)
    s = re.sub(r"~~([^\n~]+?)~~", r"<del>\1</del>", s)
    s = re.sub(r"(?<!\*)\*([^\n*]+?)\*(?!\*)", r"<em>\1</em>", s)
    s = re.sub(r"(?<![A-Za-z0-9_])_([^_\n]+?)_(?![A-Za-z0-9_])", r"<em>\1</em>", s)
    return s


def _split_table_row(line: str) -> list[str]:
    """Split a Markdown table row on unescaped `|` outside backtick spans."""
    s = line.strip()
    if s.startswith("|"):
        s = s[1:]
    if s.endswith("|") and not s.endswith("\\|"):
        s = s[:-1]
    cells: list[str] = []
    buf: list[str] = []
    in_code = False
    i = 0
    while i < len(s):
        ch = s[i]
        if ch == "\\" and i + 1 < len(s) and s[i + 1] == "|":
            buf.append("|")
            i += 2
            continue
        if ch == "`":
            in_code = not in_code
            buf.append(ch)
            i += 1
            continue
        if ch == "|" and not in_code:
            cells.append("".join(buf).strip())
            buf.clear()
            i += 1
            continue
        buf.append(ch)
        i += 1
    cells.append("".join(buf).strip())
    return cells


def _parse_alignments(sep_line: str, ncols: int) -> list[str]:
    raw_cells = _split_table_row(sep_line)
    aligns: list[str] = []
    for i in range(ncols):
        cell = raw_cells[i].strip() if i < len(raw_cells) else "---"
        left = cell.startswith(":")
        right = cell.endswith(":")
        if left and right:
            aligns.append("center")
        elif right:
            aligns.append("right")
        else:
            aligns.append("")
    return aligns


def _is_table_start(lines: list[str], idx: int) -> bool:
    if idx + 1 >= len(lines):
        return False
    hdr = lines[idx].strip()
    sep = lines[idx + 1].strip()
    if "|" not in hdr or "|" not in sep:
        return False
    return bool(_TABLE_SEP_RE.match(sep))


def _render_code_box(code: str, lang: str) -> str:
    norm = _infer_lang(code, lang)
    pill = escape(_PILL_LABELS.get(norm, norm.upper()))
    return (
        f'<div class="code-box" data-lang="{escape(norm, quote=True)}">'
        f'<div class="code-top"><div class="code-top-left"><span class="lang-pill">{pill}</span></div>'
        '<button type="button" class="doc-copy-btn">Copy</button></div>'
        f'<pre data-lang="{escape(norm, quote=True)}">{escape(code)}</pre>'
        '</div>'
    )


_ABBREV_RE = re.compile(r"(?:^|[\s(])(?:e\.g|i\.e|vs|etc|approx|fig|no|vol|dr)\.$", re.IGNORECASE)


def _split_long_paragraph(raw: str, *, threshold: int = 460, target: int = 380) -> list[str]:
    """Break long prose paragraphs at safe top-level sentence boundaries for easier scanning."""
    if len(raw) <= threshold:
        return [raw]

    sentences: list[str] = []
    start = 0
    in_code = False
    bracket_depth = 0
    paren_depth = 0
    bold_open = False
    i = 0
    n = len(raw)

    while i < n:
        ch = raw[i]
        if ch == "\\" and i + 1 < n:
            i += 2
            continue
        if ch == "`":
            in_code = not in_code
            i += 1
            continue
        if in_code:
            i += 1
            continue
        if raw.startswith("**", i):
            bold_open = not bold_open
            i += 2
            continue
        if ch == "[":
            bracket_depth += 1
        elif ch == "]" and bracket_depth > 0:
            bracket_depth -= 1
        elif ch == "(":
            paren_depth += 1
        elif ch == ")" and paren_depth > 0:
            paren_depth -= 1
        elif (
            ch in ".!?"
            and bracket_depth == 0
            and paren_depth == 0
            and not bold_open
            and i + 2 < n
            and raw[i + 1] == " "
        ):
            tail = raw[i + 2:]
            # Next sentence must start cleanly with capital letter, quote, inline code, or bold lead-in.
            if re.match(r"^(?:[A-Z\"']|`|\*\*[A-Za-z])", tail) and not _ABBREV_RE.search(raw[start:i + 1]):
                sentences.append(raw[start:i + 1].strip())
                start = i + 2
                i += 2
                continue
        i += 1

    rest = raw[start:].strip()
    if rest:
        sentences.append(rest)
    if len(sentences) <= 1:
        return [raw]

    chunks: list[str] = []
    cur: list[str] = []
    cur_len = 0
    for s in sentences:
        if cur and cur_len >= 160 and cur_len + 1 + len(s) > target:
            chunks.append(" ".join(cur))
            cur = [s]
            cur_len = len(s)
        else:
            cur.append(s)
            cur_len += (1 if cur_len else 0) + len(s)
    if cur:
        tail_chunk = " ".join(cur)
        if chunks and len(tail_chunk) < 110:
            chunks[-1] = chunks[-1] + " " + tail_chunk
        else:
            chunks.append(tail_chunk)
    return chunks


def _paragraph_class(raw: str) -> str:
    low = raw.lstrip()
    if low.startswith(("**Warning:", "**Important:", "**Native: safety promises off.", "**True means queued, not applied.")):
        return ' class="doc-p-warn"'
    if low.startswith("**Tip:"):
        return ' class="doc-p-tip"'
    if low.startswith(("**Note:", "**Short version:")):
        return ' class="doc-p-note"'
    return ""


def _list_match(line: str) -> tuple[int, str, str] | None:
    expanded = line.replace("\t", "    ")
    m = _UL_RE.match(expanded)
    if m:
        return len(m.group(1)), "ul", m.group(3)
    m = _OL_RE.match(expanded)
    if m:
        return len(m.group(1)), "ol", m.group(3)
    return None


def _is_block_boundary(lines: list[str], idx: int) -> bool:
    line = lines[idx]
    if not line.strip():
        return True
    if _FENCE_RE.match(line) or _ATX_RE.match(line) or _HR_RE.match(line) or _STANDALONE_ANCHOR_RE.match(line):
        return True
    if line.lstrip(" ").startswith(">"):
        return True
    if _list_match(line) is not None:
        return True
    if _is_table_start(lines, idx):
        return True
    if _STANDALONE_IMG_RE.match(line):
        return True
    return False


def _render_blocks(
    lines: list[str],
    *,
    slug: str,
    rel_path: str,
    root: Path,
    path_to_slug: dict[str, str],
    seen_ids: dict[str, int],
    toc: list[dict] | None,
    h1_holder: list[str],
) -> str:
    """Render a list of Markdown lines to HTML blocks."""
    out: list[str] = []
    i = 0
    n = len(lines)

    def inline(s: str) -> str:
        return _render_inline(s, slug=slug, rel_path=rel_path, root=root, path_to_slug=path_to_slug)

    def unique_id(raw_text: str) -> str:
        base = gfm_slug(raw_text)
        count = seen_ids.get(base, 0)
        seen_ids[base] = count + 1
        return base if count == 0 else f"{base}-{count}"

    while i < n:
        line = lines[i]
        stripped = line.strip()

        if not stripped:
            i += 1
            continue

        # Standalone anchor (<a id="..."></a>)
        am = _STANDALONE_ANCHOR_RE.match(line)
        if am:
            out.append(f'<span id="{escape(am.group(1), quote=True)}" class="doc-anchor"></span>')
            i += 1
            continue

        # Fenced code block
        fm = _FENCE_RE.match(line)
        if fm:
            fence_str = fm.group(2)
            fence_char = fence_str[0]
            fence_len = len(fence_str)
            lang = fm.group(3).strip()
            code_lines: list[str] = []
            i += 1
            close_rx = re.compile(rf"^[ ]{{0,3}}{re.escape(fence_char)}{{{fence_len},}}[ \t]*$")
            while i < n and not close_rx.match(lines[i]):
                code_lines.append(lines[i])
                i += 1
            if i < n:
                i += 1
            out.append(_render_code_box("\n".join(code_lines), lang))
            continue

        # ATX Heading
        hm = _ATX_RE.match(line)
        if hm:
            level = len(hm.group(1))
            raw_title = hm.group(2).strip()
            hid = unique_id(raw_title)
            rendered = inline(raw_title)
            plain_title = unescape(re.sub(r"<[^>]+>", "", rendered)).strip()
            if level == 1 and not h1_holder:
                h1_holder.append(plain_title)
            if toc is not None and level in (2, 3):
                toc.append({"level": level, "id": hid, "text": plain_title})
            anchor_html = (
                f' <a class="h-anchor doc-int-link" href="#{escape(slug, quote=True)}/{escape(hid, quote=True)}" aria-label="Link to section">#</a>'
                if level >= 2
                else ""
            )
            out.append(f'<h{level} id="{escape(hid, quote=True)}">{rendered}{anchor_html}</h{level}>')
            i += 1
            continue

        # Horizontal rule
        if _HR_RE.match(line):
            out.append("<hr>")
            i += 1
            continue

        # Blockquote / GitHub Callout
        if line.lstrip(" ").startswith(">"):
            q_lines: list[str] = []
            while i < n and lines[i].lstrip(" ").startswith(">"):
                ql = lines[i].lstrip(" ")[1:]
                if ql.startswith(" "):
                    ql = ql[1:]
                q_lines.append(ql)
                i += 1
            callout_match = _CALLOUT_RE.match(q_lines[0].strip()) if q_lines else None
            if callout_match:
                kind = callout_match.group(1).lower()
                rest_first = callout_match.group(2).strip()
                inner_lines = ([rest_first] if rest_first else []) + q_lines[1:]
                inner_html = _render_blocks(
                    inner_lines,
                    slug=slug,
                    rel_path=rel_path,
                    root=root,
                    path_to_slug=path_to_slug,
                    seen_ids=seen_ids,
                    toc=None,
                    h1_holder=h1_holder,
                )
                label = _CALLOUT_LABELS.get(kind, kind.title())
                out.append(
                    f'<div class="doc-callout doc-callout-{kind}">'
                    f'<div class="doc-callout-title">{escape(label)}</div>'
                    f'{inner_html}</div>'
                )
            else:
                inner_html = _render_blocks(
                    q_lines,
                    slug=slug,
                    rel_path=rel_path,
                    root=root,
                    path_to_slug=path_to_slug,
                    seen_ids=seen_ids,
                    toc=None,
                    h1_holder=h1_holder,
                )
                out.append(f"<blockquote>{inner_html}</blockquote>")
            continue

        # GFM Table
        if _is_table_start(lines, i):
            headers = _split_table_row(lines[i])
            aligns = _parse_alignments(lines[i + 1], len(headers))
            i += 2
            body_rows: list[list[str]] = []
            while i < n and lines[i].strip() and "|" in lines[i] and not _FENCE_RE.match(lines[i]):
                body_rows.append(_split_table_row(lines[i]))
                i += 1
            styles = [f' style="text-align:{a}"' if a else "" for a in aligns]
            ths = "".join(f"<th{styles[c]}>{inline(h)}</th>" for c, h in enumerate(headers))
            trs: list[str] = []
            for row in body_rows:
                tds = []
                for c in range(len(headers)):
                    cell = row[c] if c < len(row) else ""
                    tds.append(f"<td{styles[c]}>{inline(cell)}</td>")
                trs.append(f"<tr>{''.join(tds)}</tr>")
            out.append(
                '<div class="tbl-wrap"><table>'
                f"<thead><tr>{ths}</tr></thead>"
                f"<tbody>{''.join(trs)}</tbody>"
                "</table></div>"
            )
            continue

        # Nested Lists (ul / ol / task items / indented code blocks)
        lm = _list_match(line)
        if lm is not None:
            list_html, i = _parse_list(
                lines,
                i,
                base_indent=lm[0],
                list_type=lm[1],
                slug=slug,
                rel_path=rel_path,
                root=root,
                path_to_slug=path_to_slug,
                seen_ids=seen_ids,
                h1_holder=h1_holder,
            )
            out.append(list_html)
            continue

        # Standalone image line -> crisp figure
        im = _STANDALONE_IMG_RE.match(line)
        if im:
            alt_raw, url_raw, title_raw = im.group(1), im.group(2), im.group(3) or ""
            src, _, allowed = _resolve_target(
                url_raw, slug=slug, rel_path=rel_path, root=root, path_to_slug=path_to_slug, is_image=True
            )
            if allowed and src:
                cap = f"<figcaption>{escape(alt_raw)}</figcaption>" if alt_raw else ""
                t_attr = f' title="{escape(title_raw, quote=True)}"' if title_raw else ""
                out.append(
                    f'<figure class="doc-fig"><img src="{escape(src, quote=True)}" '
                    f'alt="{escape(alt_raw, quote=True)}" loading="lazy"{t_attr}>{cap}</figure>'
                )
                i += 1
                continue

        # Setext heading (plain single line followed by === or ---)
        if i + 1 < n and re.match(r"^[ ]{0,3}(=+|-+)[ \t]*$", lines[i + 1]) and not _is_block_boundary(lines, i):
            marker = lines[i + 1].strip()[0]
            level = 1 if marker == "=" else 2
            raw_title = stripped
            hid = unique_id(raw_title)
            rendered = inline(raw_title)
            plain_title = unescape(re.sub(r"<[^>]+>", "", rendered)).strip()
            if level == 1 and not h1_holder:
                h1_holder.append(plain_title)
            if toc is not None and level == 2:
                toc.append({"level": 2, "id": hid, "text": plain_title})
            anchor_html = (
                f' <a class="h-anchor doc-int-link" href="#{escape(slug, quote=True)}/{escape(hid, quote=True)}" aria-label="Link to section">#</a>'
                if level == 2
                else ""
            )
            out.append(f'<h{level} id="{escape(hid, quote=True)}">{rendered}{anchor_html}</h{level}>')
            i += 2
            continue

        # Paragraph
        p_lines = [stripped]
        i += 1
        while i < n and not _is_block_boundary(lines, i):
            if i + 1 < n and re.match(r"^[ ]{0,3}(=+|-+)[ \t]*$", lines[i + 1]):
                break
            p_lines.append(lines[i].strip())
            i += 1
        raw_para = " ".join(p_lines)
        for chunk in _split_long_paragraph(raw_para):
            p_cls = _paragraph_class(chunk)
            out.append(f"<p{p_cls}>{inline(chunk)}</p>")

    return "\n".join(out)


def _parse_list(
    lines: list[str],
    start: int,
    *,
    base_indent: int,
    list_type: str,
    slug: str,
    rel_path: str,
    root: Path,
    path_to_slug: dict[str, str],
    seen_ids: dict[str, int],
    h1_holder: list[str],
) -> tuple[str, int]:
    """Parse a Markdown list and nested sub-lists / indented code blocks."""
    items_html: list[str] = []
    i = start
    n = len(lines)

    while i < n:
        line = lines[i]
        if not line.strip():
            # Look ahead: if next non-empty line is another item at this level or indented continuation, keep going
            j = i + 1
            while j < n and not lines[j].strip():
                j += 1
            if j >= n:
                i = j
                break
            nxt_lm = _list_match(lines[j])
            if nxt_lm and nxt_lm[0] == base_indent and nxt_lm[1] == list_type:
                i = j
                continue
            exp_j = lines[j].replace("\t", "    ")
            if len(exp_j) - len(exp_j.lstrip(" ")) > base_indent:
                i = j
                continue
            break

        lm = _list_match(line)
        if not lm or lm[0] != base_indent or lm[1] != list_type:
            break

        item_chunks: list[str] = []
        first_text = lm[2].strip()
        is_task = False
        tm = _TASK_RE.match(first_text)
        if tm:
            is_task = True
            checked = " checked" if tm.group(1).lower() == "x" else ""
            first_text = tm.group(2).strip()
            checkbox = f'<input type="checkbox" disabled{checked}> '
        else:
            checkbox = ""

        para_lines: list[str] = [first_text] if first_text else []
        i += 1

        def flush_para() -> None:
            if para_lines:
                txt = _render_inline(
                    " ".join(para_lines),
                    slug=slug,
                    rel_path=rel_path,
                    root=root,
                    path_to_slug=path_to_slug,
                )
                if not item_chunks and checkbox:
                    item_chunks.append(f"{checkbox}{txt}")
                else:
                    item_chunks.append(txt)
                para_lines.clear()

        while i < n:
            cur = lines[i]
            if not cur.strip():
                j = i + 1
                while j < n and not lines[j].strip():
                    j += 1
                if j >= n:
                    i = j
                    break
                exp_j = lines[j].replace("\t", "    ")
                indent_j = len(exp_j) - len(exp_j.lstrip(" "))
                nxt_lm = _list_match(lines[j])
                if nxt_lm and nxt_lm[0] <= base_indent:
                    i = j
                    break
                if indent_j <= base_indent:
                    i = j
                    break
                flush_para()
                i = j
                continue

            sub_lm = _list_match(cur)
            if sub_lm:
                if sub_lm[0] > base_indent:
                    flush_para()
                    sub_html, i = _parse_list(
                        lines,
                        i,
                        base_indent=sub_lm[0],
                        list_type=sub_lm[1],
                        slug=slug,
                        rel_path=rel_path,
                        root=root,
                        path_to_slug=path_to_slug,
                        seen_ids=seen_ids,
                        h1_holder=h1_holder,
                    )
                    item_chunks.append(sub_html)
                    continue
                break

            exp = cur.replace("\t", "    ")
            cur_indent = len(exp) - len(exp.lstrip(" "))
            if cur_indent <= base_indent:
                break

            dedented = exp.lstrip(" ")
            fm = _FENCE_RE.match(dedented)
            if fm:
                flush_para()
                fence_indent = cur_indent
                fence_str = fm.group(2)
                fence_char = fence_str[0]
                fence_len = len(fence_str)
                lang = fm.group(3).strip()
                code_lines: list[str] = []
                i += 1
                close_rx = re.compile(rf"^{re.escape(fence_char)}{{{fence_len},}}$")
                while i < n:
                    cexp = lines[i].replace("\t", "    ")
                    if close_rx.match(cexp.strip()):
                        i += 1
                        break
                    if not cexp.strip():
                        code_lines.append("")
                    elif len(cexp) >= fence_indent and cexp[:fence_indent].strip() == "":
                        code_lines.append(cexp[fence_indent:])
                    else:
                        code_lines.append(cexp.lstrip(" "))
                    i += 1
                item_chunks.append(_render_code_box("\n".join(code_lines), lang))
                continue

            if dedented.lstrip(" ").startswith(">"):
                flush_para()
                q_lines: list[str] = []
                while i < n and lines[i].replace("\t", "    ").lstrip(" ").startswith(">"):
                    ql = lines[i].replace("\t", "    ").lstrip(" ")[1:]
                    if ql.startswith(" "):
                        ql = ql[1:]
                    q_lines.append(ql)
                    i += 1
                item_chunks.append(
                    "<blockquote>"
                    + _render_blocks(
                        q_lines,
                        slug=slug,
                        rel_path=rel_path,
                        root=root,
                        path_to_slug=path_to_slug,
                        seen_ids=seen_ids,
                        toc=None,
                        h1_holder=h1_holder,
                    )
                    + "</blockquote>"
                )
                continue

            para_lines.append(cur.strip())
            i += 1

        flush_para()
        if not item_chunks and checkbox:
            item_chunks.append(checkbox.strip())
        cls_attr = ' class="task-item"' if is_task else ""
        # Wrap plain text fragments cleanly when block children exist inside <li>
        if any(c.startswith(("<ul", "<ol", "<div", "<blockquote")) for c in item_chunks):
            wrapped = []
            for c in item_chunks:
                wrapped.append(c if c.startswith(("<ul", "<ol", "<div", "<blockquote")) else f"<p>{c}</p>")
            body = "".join(wrapped)
        else:
            body = "".join(item_chunks)
        items_html.append(f"<li{cls_attr}>{body}</li>")

    return f"<{list_type}>{''.join(items_html)}</{list_type}>", i


def render_markdown(
    text: str,
    *,
    slug: str,
    rel_path: str,
    root: Path,
    path_to_slug: dict[str, str] | None = None,
) -> dict:
    """Render one Markdown document into Hub-ready HTML and TOC entries."""
    normalized = text.replace("\r\n", "\n").replace("\r", "\n")
    lines = normalized.split("\n")
    seen_ids: dict[str, int] = {}
    toc: list[dict] = []
    h1_holder: list[str] = []
    mapping = PATH_TO_SLUG if path_to_slug is None else path_to_slug

    html_body = _render_blocks(
        lines,
        slug=slug,
        rel_path=rel_path,
        root=root,
        path_to_slug=mapping,
        seen_ids=seen_ids,
        toc=toc,
        h1_holder=h1_holder,
    )
    return {
        "heading": h1_holder[0] if h1_holder else "",
        "toc": toc,
        "html": html_body,
    }


def _translations_for(root: Path, rel_path: str) -> list[dict]:
    if rel_path not in TRANSLATED_FILES:
        return []
    fname = Path(rel_path).name
    out: list[dict] = []
    for code, label in TRANSLATED_LANGS:
        t_rel = f"docs/guides/{code}/{fname}"
        if (root / t_rel).is_file():
            out.append({"code": code, "label": label, "url": REPO_BLOB_BASE + t_rel})
    return out


def collect_docs(root: Path) -> list[dict]:
    """Collect and render all public CDAL & BSX guides from `root`."""
    docs: list[dict] = []
    for slug, group, title, rel_path, summary in DOC_SPECS:
        src = root / rel_path
        if not src.is_file():
            continue
        raw = src.read_text(encoding="utf-8", errors="replace")
        rendered = render_markdown(raw, slug=slug, rel_path=rel_path, root=root, path_to_slug=PATH_TO_SLUG)
        word_count = len(re.sub(r"<[^>]+>", " ", rendered["html"]).split())
        docs.append({
            "id": slug,
            "group": group,
            "title": title,
            "heading": rendered["heading"] or title,
            "path": rel_path,
            "summary": summary,
            "github_url": REPO_BLOB_BASE + rel_path,
            "translations": _translations_for(root, rel_path),
            "toc": rendered["toc"],
            "read_min": max(1, round(word_count / 220)),
            "html": rendered["html"],
        })
    return docs
