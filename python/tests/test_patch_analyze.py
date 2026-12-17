"""Patch Day v2, PR 2: per-class vtable slot alignment, resilient signatures, the anchor-first suggest passes,
`apply_safe_repairs` (game_code index shifting) and `cdal patch-analyze` (auto-revert, quarantine, tiers)."""

import json
from types import SimpleNamespace

import pytest

from cdal_tools import audit, match, repair, sourcedb, suggest


# --- vtable slot alignment ----------------------------------------------------------------------------------

def _programs(monkeypatch, old_slots, new_slots, bodies, strings=None):
    """Two stand-in Programs whose vtable slots hold the given functions, each function's masked code from
    `bodies`."""
    strings = strings or {}
    mk = lambda: SimpleNamespace(strings={f: frozenset(s) for f, s in strings.items()}, callees={},
                                 slot_bodies={}, starts=[])
    old, new = mk(), mk()
    old.tag, new.tag = "old", "new"
    va, vb = SimpleNamespace(slots=len(old_slots)), SimpleNamespace(slots=len(new_slots))
    monkeypatch.setattr(match, "_slot_targets", lambda p, vt: old_slots if vt is va else new_slots)
    monkeypatch.setattr(match, "_slot_body", lambda md, p, f: bodies[f])
    return old, new, va, vb


LONG = tuple(f"add eax, {k}" for k in range(18))  # the rest of a function body that stayed the same


def test_a_grown_vtable_follows_moved_slots(monkeypatch):
    code = lambda *xs: tuple(xs)
    bodies = {
        1: code("push rbx", "mov eax, 1", "pop rbx", "ret"),
        2: code("mov rax, qword ptr [rcx + 0x10]", "test rax, rax", "je x", "ret"),
        3: code("mov al, byte ptr [rdi + 0x28d]", *LONG, "ret"),
        4: code("sub rsp, 0x28", "call x", "add rsp, 0x28", "ret"),
        # new build: the same code, a new slot before 3, and 3's field moved
        11: code("push rbx", "mov eax, 1", "pop rbx", "ret"),
        12: code("mov rax, qword ptr [rcx + 0x10]", "test rax, rax", "je x", "ret"),
        20: code("xor eax, eax", "ret"),
        13: code("mov al, byte ptr [rdi + 0x295]", *LONG, "ret"),
        14: code("sub rsp, 0x28", "call x", "add rsp, 0x28", "ret"),
    }
    old, new, va, vb = _programs(monkeypatch, [1, 2, 3, 4], [11, 12, 20, 13, 14], bodies)
    got = {s.old: s for s in match.align_vtable_slots(old, new, va, vb, md=None)}
    assert {k: v.new for k, v in got.items()} == {0: 0, 1: 1, 2: 3, 3: 4}
    assert got[0].how == got[3].how == "same code" and got[0].margin == 1.0
    assert got[2].how == "aligned" and got[2].confident and got[2].score < 1.0


def test_identical_stubs_in_a_grown_vtable_are_not_anchors(monkeypatch):
    stub = ("mov al, 1", "ret")
    bodies = {1: stub, 2: ("lea rax, [rip]", "ret", "nop", "nop"), 11: stub, 12: stub,
              13: ("lea rax, [rip]", "ret", "nop", "nop")}
    old, new, va, vb = _programs(monkeypatch, [1, 2], [11, 12, 13], bodies)
    got = {s.old: s for s in match.align_vtable_slots(old, new, va, vb, md=None)}
    assert got[1].new == 2 and got[1].how == "same code"
    # slot 0 could be either stub on the new build: aligned, but not sure enough to anchor anything
    assert 0 not in got or not got[0].confident


def test_a_vtable_of_the_same_size_keeps_its_slots(monkeypatch):
    old, new, va, vb = _programs(monkeypatch, [1, 2], [11, 12], {1: ("a",), 2: ("b",), 11: ("x",), 12: ("y",)})
    got = match.align_vtable_slots(old, new, va, vb, md=None)
    assert [(s.old, s.new, s.how) for s in got] == [(0, 0, "same size"), (1, 1, "same size")]


def test_increasing_keeps_the_slot_order():
    assert match._increasing([(0, 0), (1, 5), (2, 2), (3, 3), (4, 1)]) == [(0, 0), (2, 2), (3, 3)]


# --- resilient signatures -----------------------------------------------------------------------------------

def _insn(code: bytes):
    pytest.importorskip("capstone")
    from cdal_tools.request import _disassembler
    return next(_disassembler().disasm(code, 0x1000))


@pytest.mark.parametrize("code, ranges", [
    (bytes.fromhex("7405"), [(1, 1)]),                    # je short: its distance moves
    (bytes.fromhex("eb10"), [(1, 1)]),                    # jmp short
    (bytes.fromhex("4883ec28"), [(3, 1)]),                # sub rsp, 0x28: the frame size
    (bytes.fromhex("4881c400010000"), [(3, 4)]),          # add rsp, 0x100
    (bytes.fromhex("488b442430"), [(4, 1)]),              # mov rax, [rsp+0x30]
    (bytes.fromhex("488b45f8"), [(3, 1)]),                # mov rax, [rbp-8]
    (bytes.fromhex("8b4110"), []),                        # mov eax, [rcx+0x10]: a field stays fixed (PF-005)
])
def test_wild_ranges(code, ranges):
    from cdal_tools.request import _wild_ranges
    assert _wild_ranges(_insn(code)) == ranges


def test_struct_displacements_only_in_the_fallback():
    from cdal_tools.request import _insn_tokens, _wild_ranges
    insn = _insn(bytes.fromhex("8b8190020000"))  # mov eax, [rcx+0x290]
    assert _wild_ranges(insn, wild_struct_disp=True) == [(2, 4)]
    # masked bodies keep their meaning: no short jumps or stack offsets taken out by default
    assert _insn_tokens(_insn(bytes.fromhex("7405"))) == [0x74, 0x05]
    assert _insn_tokens(_insn(bytes.fromhex("7405")), wild_rel8=True) == [0x74, None]


# --- apply_safe_repairs -------------------------------------------------------------------------------------

def _db(tmp_path, symbols, builds=()):
    root = tmp_path / "db"
    (root / "symbols").mkdir(parents=True)
    (root / "builds").mkdir()
    # the database's own layout: a game_code record on one line, which an edit of another symbol keeps
    text = "{\n  \"symbols\": [\n" + ",\n".join(repair._symbol_text(s, "    ") for s in symbols) + "\n  ]\n}\n"
    (root / "symbols" / "t.json").write_text(text, encoding="utf-8")
    for b in builds:
        (root / "builds" / f"{b['build']}.json").write_text(json.dumps(b), encoding="utf-8")
    lock = {"ids": {str(s["id"]): {"name": s["name"], "kind": s["kind"]} for s in symbols}}
    (root / "ids.lock.json").write_text(json.dumps(lock), encoding="utf-8")
    return root


GC = {"signature": 1, "how": "the call from the string user", "checked_builds": ["b0"], "agreed_runs": 2,
      "tools": ["rea"]}
SYMS = [
    {"id": 1, "name": "T::A", "kind": "function", "signatures": [
        {"pattern": "40 53 48 83 EC 20", "ops": [], "source": "a mod"},
        {"pattern": "str hello", "ops": ["add 0x10"], "source": "CDAL"}], "game_code": GC},
    {"id": 2, "name": "T::B", "kind": "function", "signatures": [{"pattern": "55 48 8B EC", "ops": []}]},
]


def _sug(sid, **kw):
    s = suggest.Suggestion(sid, f"T::{'AB'[sid - 1]}", "function", 0x100, kw.pop("status", "matched"))
    for k, v in kw.items():
        setattr(s, k, v)
    return s


def test_safe_takes_only_strong_evidence():
    ok = dict(value=0x200, pattern="48 8B C4")
    assert repair.safe(_sug(1, status="same-code", **ok)) == "same code"
    assert repair.safe(_sug(1, confidence="high", how="match", similar=0.95, size_ratio=0.9, **ok)) == "high confidence"
    # sure of the place, but the function changed too much (the 1.0.0.3840 manual repair's test)
    assert repair.safe(_sug(1, confidence="high", how="match", similar=0.7, size_ratio=0.9, **ok)) is None
    assert repair.safe(_sug(1, confidence="high", how="match", similar=0.95, size_ratio=0.5, **ok)) is None
    assert repair.safe(_sug(1, confidence="medium", how="str", exact_body=True, **ok)) == "exact body"
    assert repair.safe(_sug(1, confidence="medium", how="rtti", protector_same=True, **ok)) == "protector rewrite"
    assert repair.safe(_sug(1, confidence="medium", how="match", exact_body=True, **ok)) is None  # a twin's body
    assert repair.safe(_sug(1, confidence="low", how="match", **ok)) is None
    assert repair.safe(_sug(1, confidence="high", how="match", collision="ID 7 has it", exact_body=True, **ok)) is None
    assert repair.safe(_sug(1, status="code-changed", **ok)) is None
    assert repair.safe(_sug(1, confidence="high", how="match", value=0x200)) is None  # no signature written


def test_auto_repair_does_not_certify_an_offset_pinned_by_the_search_pattern():
    def candidate(pat, ops):
        return _sug(1, kind="offset", status="same-code", pattern=pat, value=12, ops=ops)

    assert repair.safe(candidate("48 8D 57 0C", ["read u8 3"])) is None
    assert repair.safe(candidate("90 48 8D 57 0C", ["add 1", "expect 48 8D 57 ??", "read u8 3"])) is None
    assert repair.safe(candidate("48 8D 57 ??", ["expect 48 8D 57 0C", "read u8 3"])) is None
    extra = candidate("48 8D 57 ??", ["read u8 3"])
    extra.func_pattern = "str Loader"
    extra.func_ops = ["func_start", "find_in_func 48 8D 57 0C 48 8B 03", "read u8 3"]
    assert repair.safe(extra) is None
    assert repair.pins_offset("str Field", ["add -4", "expect 48 8D 57 0C", "read u8 3"])
    assert repair.pins_offset("48 8D 57 0C", ["call", "find_in_func 90 48 8D 57 0C", "add 1", "read u8 3"])
    assert repair.safe(candidate("48 8D 57 ??", ["read u8 3"])) == "same code"
    assert not repair.pins_offset("48 8D 57 0C", ["rip 3 7", "read u8 3"])
    assert not repair.pins_offset("str Field", ["add -4", "expect 48 8D 57 ??", "read u8 3"])
    assert not repair.pins_offset("B9 ?? ?? 00 00", ["read u32 1"])


def test_apply_shifts_the_game_code_index(tmp_path):
    root = _db(tmp_path, SYMS)
    before = (root / "symbols" / "t.json").read_text(encoding="utf-8")
    db = sourcedb.load(root)
    items = [_sug(1, status="same-code", value=0x200, pattern="48 8B C4 48 89 58 08", ops=[]),
             _sug(2, confidence="low", how="match", value=0x300, pattern="55 48 8B EC 48")]
    edits, originals = repair.apply_safe_repairs(db, items, "b1", new_img=None)
    assert [e.id for e in edits] == [1] and originals == {"t.json": before}
    doc = json.loads((root / "symbols" / "t.json").read_text(encoding="utf-8"))
    a, b = doc["symbols"]
    assert a["signatures"][0] == {"pattern": "48 8B C4 48 89 58 08", "ops": [], "source": "cdal auto-repair, b1"}
    assert a["signatures"][1:] == SYMS[0]["signatures"]
    # still the str signature, and nothing else in the record changed (no runs or tools made up)
    assert a["game_code"] == {**GC, "signature": 2}
    assert a["signatures"][a["game_code"]["signature"]]["pattern"] == "str hello"
    assert b == SYMS[1]
    # the other symbol's lines are as they were, and the record stays on one line
    after = (root / "symbols" / "t.json").read_text(encoding="utf-8")
    assert repair._symbol_text(SYMS[1], "    ") in after and '"game_code": {"signature": 2,' in after
    assert sourcedb.load(root).by_id()[1].signatures[0].source == "cdal auto-repair, b1"
    # reverting is writing the originals again without the edit
    repair.write_edits(root, originals, [], "b1")
    assert (root / "symbols" / "t.json").read_text(encoding="utf-8") == before


def test_replace_symbol_preserves_neighbors_with_unindented_open_brace():
    # Regression (PF-163): an opening `{` at column 0 before `"id": 2,` used to skip past it to symbol 1's `    {`
    # and silently delete symbol 1.
    text = (
        '{\n  "symbols": [\n'
        + repair._symbol_text(SYMS[0], "    ") + ",\n"
        + "{\n" + "\n".join(repair._symbol_text(SYMS[1], "    ").split("\n")[1:]) + "\n"
        + "  ]\n}\n"
    )
    edited = {**SYMS[1], "signatures": [{"pattern": "CC CC CC", "ops": []}]}
    out = repair._replace_symbol(text, 2, edited)
    doc = json.loads(out)
    assert [s["id"] for s in doc["symbols"]] == [1, 2]
    assert doc["symbols"][0] == SYMS[0]
    assert doc["symbols"][1] == edited
    # Even when a closing brace also has unusual indentation, the fallback never drops neighboring symbols.
    weird = text.replace("    }\n  ]", "}\n  ]")
    doc2 = json.loads(repair._replace_symbol(weird, 2, edited))
    assert doc2["symbols"] == [SYMS[0], edited]


# --- cdal patch-analyze: revert on any finding, quarantine, tiers ------------------------------------------

def _analysis_db(tmp_path):
    syms = [{"id": i, "name": f"T::F{i}", "kind": "function",
             "signatures": [{"pattern": "40 53 48 83 EC 20", "ops": []}]} for i in (1, 2, 3, 4)]
    old = {"build": "b0", "pe_timestamp": "0x1", "size_of_image": "0x10000",
           "values": {str(i): {"value": hex(0x1000 * i), "status": "resolved"} for i in (1, 2, 3, 4)}}
    root = _db(tmp_path, syms, [old])
    return root


def _fake_run(monkeypatch, root, second_findings, incomplete_at=None, *, apply_safe=True):
    """analyze() with resolve, audit and suggest stood in for: IDs 2, 3 and 4 broke, 1 still resolves."""
    calls = {"audits": 0}
    resolved = {1: 0x1100}

    def resolve_all(db, img, ids=None, allow_hooked=True, funcs=None, **_):
        return dict(resolved), {2: "no match", 3: "no match", 4: "no match"}, {"ids": {}}

    def resolve_symbol(sym, img, funcs, allow_hooked=True):
        return {2: 0x2200, 3: 0x3300}.get(sym.id), "", []

    def fake_audit(db, values, img, prev, prev_img, **kw):
        calls["audits"] += 1
        r = audit.AuditResult(prev.build, True)
        if calls["audits"] == incomplete_at:
            r.incomplete.append("stale signature results")
        if calls["audits"] == 2:
            r.findings = [audit.Finding(sid, f"T::F{sid}", "function", 0x1000 * sid, values[sid], [why])
                          for sid, why in second_findings.items() if sid in values]
        return r

    def fake_suggest(db, old, old_img, new_img, build, ids, **kw):
        out = []
        for sid in ids:
            s = suggest.Suggestion(sid, f"T::F{sid}", "function", 0x1000 * sid, "matched")
            s.value, s.pattern, s.how = 0x1100 * sid, f"48 8B C{sid} 48 89 58 08", "match"
            s.confidence = "high" if sid in (2, 3) else "medium"
            s.similar, s.size_ratio = 0.95, 1.0
            out.append(s)
        return out

    monkeypatch.setattr(repair, "resolve_all", resolve_all)
    monkeypatch.setattr(repair, "resolve_symbol", resolve_symbol)
    monkeypatch.setattr(audit, "audit", fake_audit)
    monkeypatch.setattr(suggest, "suggest", fake_suggest)
    monkeypatch.setattr(repair, "bsx_names", lambda db: {"T::F4"})
    monkeypatch.setattr(repair, "mod_counts", lambda db: {"T::F3": 5, "T::F2": 9})
    shared = SimpleNamespace(new_codemap=None, md=None)
    img = SimpleNamespace(timestamp=0x2, size_of_image=0x10000)
    old_img = SimpleNamespace(timestamp=0x1, size_of_image=0x10000)
    return repair.analyze(root, img, old_img, "b1", apply_safe=apply_safe, quarantine=True, log=lambda s: None,
                          shared=shared)


@pytest.mark.parametrize("stage", [1, 2])
def test_incomplete_audit_leaves_no_repairs_or_build(tmp_path, monkeypatch, stage):
    root = _analysis_db(tmp_path)
    original = (root / "symbols" / "t.json").read_text(encoding="utf-8")
    with pytest.raises(SystemExit, match="stale signature results"):
        _fake_run(monkeypatch, root, {}, incomplete_at=stage)
    assert (root / "symbols" / "t.json").read_text(encoding="utf-8") == original
    assert not (root / "builds" / "b1.json").exists()


def test_analysis_distinguishes_skipped_audit_from_reuse(tmp_path, monkeypatch):
    analysis = _fake_run(monkeypatch, _analysis_db(tmp_path), {}, apply_safe=False)
    assert not analysis.audit_reused
    assert analysis.to_json()["timings"][-1] == {"phase": "second_audit", "status": "skipped", "seconds": 0.0}


def test_patch_analyze_reverts_a_repair_the_audit_flags(tmp_path, monkeypatch):
    root = _analysis_db(tmp_path)
    before = (root / "symbols" / "t.json").read_text(encoding="utf-8")
    a = _fake_run(monkeypatch, root, {3: "now lands inside a function"})
    assert [e.id for e in a.applied] == [2]
    assert set(a.reverted) == {3} and "now lands inside a function" in a.reverted[3]
    by_id = sourcedb.load(root).by_id()
    assert by_id[2].signatures[0].source == "cdal auto-repair, b1"
    assert by_id[3].signatures[0].source is None or "auto-repair" not in by_id[3].signatures[0].source
    assert json.loads((root / "symbols" / "t.json").read_text())["symbols"][2] == json.loads(before)["symbols"][2]
    b1 = json.loads((root / "builds" / "b1.json").read_text())
    assert set(b1["values"]) == {"1", "2"}
    # 3 reverted, 4 still broken (only a medium suggestion): both quarantined, with why
    assert set(b1["quarantined"]) == {"3", "4"} and b1["quarantined"]["3"].startswith("auto-repair reverted")


def test_the_repair_queue_is_tiered(tmp_path, monkeypatch):
    root = _analysis_db(tmp_path)
    a = _fake_run(monkeypatch, root, {2: "a doubt", 3: "another"})
    # 4 is BSX's (tier 0); 2 and 3 are used by Nexus mods, most mods first (tier 1)
    assert [(q["id"], q["tier"]) for q in a.queue] == [(4, 0), (2, 1), (3, 1)]
    assert a.queue[0]["users"] == ["BSX"] and a.queue[1]["nexus_mods"] == 9
    assert a.queue[0]["suggestion"]["confidence"] == "medium"


def test_tiers_from_the_local_database(tmp_path):
    root = _db(tmp_path, [{"id": i, "name": n, "kind": "function", "signatures": []}
                          for i, n in ((1, "Foo::Bar"), (2, "Baz::Qux"), (3, "Lone::One"), (4, "Mod::Used"))])
    (tmp_path / "bsx").mkdir()
    (tmp_path / "bsx" / "x.cpp").write_text("auto a = cdal::ids::Foo::Bar; int b = CDAL_ID_Baz_Qux;\n")
    (root / "compat").mkdir()
    for k in range(3):
        (root / "compat" / f"{k}-m.json").write_text(json.dumps({"nexus_id": k, "name": f"m{k}",
                                                                  "ids": [{"name": "Mod::Used"}]}))
    db = sourcedb.load(root)
    assert {"Foo::Bar", "Baz::Qux"} <= repair.bsx_names(db)
    assert repair.mod_counts(db) == {"Mod::Used": 3}
    q = repair.queue(db, {3: {"why": []}, 4: {"why": []}, 1: {"why": []}})
    assert [(x["id"], x["tier"]) for x in q] == [(1, 0), (4, 1), (3, 2)]


def test_a_lone_slot_signature_with_an_expect_is_checked():
    from cdal_tools.sourcedb import Signature
    bare = Signature("rtti .?AVA@pa@@", ["ptr 0x78"])
    checked = Signature("rtti .?AVA@pa@@", ["ptr 0x78", "expect 48 89 5C 24 ?? 57 48 83 EC ?? 8B F9 33 C0"])
    assert not audit._guarded(bare) and audit._guarded(checked)
    assert audit._slot_signature(checked) == ".?AVA@pa@@"  # still a slot signature, but one that checks the code


def test_many_targets_index_both_builds_and_always_drop_the_indexes(monkeypatch):
    """1.0.0.3840 had 1,428 targets: unindexed, writing and checking their signatures took most of an hour."""
    calls = []
    monkeypatch.setattr(repair, "_analyze", lambda *a: (_ for _ in ()).throw(RuntimeError("boom")))
    monkeypatch.setattr(repair, "unindex_images", lambda *imgs: calls.append(("drop", len(imgs))))
    with pytest.raises(RuntimeError):
        repair.analyze(None, SimpleNamespace(), SimpleNamespace(), "b")
    assert calls == [("drop", 2)]


def test_index_images_indexes_code_and_rtti(monkeypatch):
    from cdal_tools import byteindex, pattern

    if byteindex.np is None:
        pytest.skip("numpy")
    seen = []
    monkeypatch.setattr(byteindex, "use", lambda img: seen.append(("code", img.tag)))
    monkeypatch.setattr(pattern, "use_rtti_index", lambda img: seen.append(("rtti", img.tag)))
    a, b = SimpleNamespace(tag="new"), SimpleNamespace(tag="old")
    assert repair.index_images(a, b, log=lambda s: None)
    assert seen == [("code", "new"), ("rtti", "new"), ("code", "old"), ("rtti", "old")]
    a.rtti_index = b.rtti_index = object()
    repair.unindex_images(a, b)
    assert not hasattr(a, "rtti_index") and not hasattr(b, "rtti_index") and byteindex._active == []


def test_patch_analyze_carries_what_the_previous_build_records_as_unavailable(tmp_path, monkeypatch):
    # b0 records 5 as removed and 6 as changed meaning (a maintainer's quarantine label); neither resolves on b1
    syms = [{"id": i, "name": f"T::F{i}", "kind": "function",
             "signatures": [{"pattern": "40 53 48 83 EC 20", "ops": []}]} for i in range(1, 7)]
    old = {"build": "b0", "pe_timestamp": "0x1", "size_of_image": "0x10000",
           "values": {str(i): {"value": hex(0x1000 * i), "status": "resolved"} for i in (1, 2, 3, 4)},
           "unavailable": {"5": "removed"}, "quarantined": {"6": "changed meaning on b0: takes a fourth argument"}}
    root = _db(tmp_path, syms, [old])
    a = _fake_run(monkeypatch, root, {})
    b1 = json.loads((root / "builds" / "b1.json").read_text())
    assert b1["unavailable"] == {"5": "removed", "6": "changed-meaning"}
    assert not {"5", "6"} & set(b1.get("quarantined", {}))
    assert a.carried == {5: "removed", 6: "changed-meaning"}
    assert a.to_json()["carried_unavailable"] == {"5": "removed", "6": "changed-meaning"}
    assert "2 still unavailable as on b0" in repair.markdown(a)
    assert sourcedb.withheld(next(b for b in sourcedb.load(root).builds if b.build == "b1")) >= {5, 6}


def test_tier0_puts_enrolled_core_and_enrolled_mods_before_bsx_only(tmp_path):
    syms = [
        {"id": 10, "name": "Bsx::Low", "kind": "function", "signatures": []},
        {"id": 200, "name": "Mod::Extra", "kind": "function", "signatures": []},
        {"id": 300, "name": "Mod::Shared", "kind": "function", "signatures": []},
        {"id": 400, "name": "Mod::Core", "kind": "function", "signatures": []},
        {"id": 500, "name": "Bsx::High", "kind": "function", "signatures": []},
    ]
    root = _db(tmp_path, syms)
    (tmp_path / "bsx").mkdir()
    (tmp_path / "bsx" / "x.cpp").write_text(
        "auto a = cdal::ids::Bsx::Low; auto b = cdal::ids::Bsx::High; auto c = cdal::ids::Mod::Shared;\n",
        encoding="utf-8",
    )
    (root / "mods").mkdir()
    (root / "mods" / "a.json").write_text(json.dumps({
        "name": "Alpha Mod", "author": "a", "features": [
            {"name": "Main", "core": True, "ids": ["Mod::Core"]},
            {"name": "Shared", "ids": ["Mod::Shared"]},
        ]}), encoding="utf-8")
    (root / "mods" / "b.json").write_text(json.dumps({
        "name": "Beta Mod", "author": "b", "features": [
            {"name": "Extra", "ids": ["Mod::Extra", "Mod::Shared"]},
        ]}), encoding="utf-8")
    db = sourcedb.load(root)
    q = repair.queue(db, {sid: {"why": ["broken"]} for sid in (10, 200, 300, 400, 500)})
    # Tier 0 order: core enrolled (400), non-core shared by 2 enrolled mods (300), 1 enrolled mod (200), BSX-only (10, 500)
    assert [(x["id"], x["tier"]) for x in q] == [(400, 0), (300, 0), (200, 0), (10, 0), (500, 0)]
    assert q[0]["enrolled_core"] is True and q[0]["users"] == ["enrolled: Alpha Mod"]
    assert q[1]["users"] == ["enrolled: Alpha Mod", "enrolled: Beta Mod", "BSX"]
    assert "enrolled_mods" not in q[3] and "enrolled_core" not in q[3] and q[3]["users"] == ["BSX"]


def test_patch_analyze_orders_enrolled_targets_first_and_logs_them(tmp_path, monkeypatch):
    syms = [{"id": i, "name": f"T::F{i}", "kind": "function",
             "signatures": [{"pattern": "40 53 48 83 EC 20", "ops": []}]} for i in (1, 2, 3, 4)]
    old = {"build": "b0", "pe_timestamp": "0x1", "size_of_image": "0x10000",
           "values": {str(i): {"value": hex(0x1000 * i), "status": "resolved"} for i in (1, 2, 3, 4)}}
    root = _db(tmp_path, syms, [old])
    (root / "mods").mkdir()
    (root / "mods" / "m.json").write_text(json.dumps({
        "name": "My Mod", "author": "a", "features": [{"name": "Core", "core": True, "ids": ["T::F4"]}]
    }), encoding="utf-8")
    seen_targets = []
    logs = []
    monkeypatch.setattr(repair, "resolve_all", lambda db, img, **kw: ({1: 0x1100}, {2: "no match", 3: "no match", 4: "no match"}, {"ids": {}}))
    monkeypatch.setattr(repair, "resolve_symbol", lambda sym, img, funcs, allow_hooked=True: (None, "no match", []))
    monkeypatch.setattr(audit, "audit", lambda *a, **kw: audit.AuditResult("b0", True))

    def fake_suggest(db, old_b, old_img, new_img, build, ids, **kw):
        seen_targets.extend(ids)
        return [suggest.Suggestion(sid, f"T::F{sid}", "function", 0x1000 * sid, "not-found") for sid in ids]

    monkeypatch.setattr(suggest, "suggest", fake_suggest)
    monkeypatch.setattr(repair, "bsx_names", lambda db: {"T::F2"})
    monkeypatch.setattr(repair, "mod_counts", lambda db: {"T::F3": 5})
    shared = SimpleNamespace(new_codemap=None, md=None)
    img = SimpleNamespace(timestamp=0x2, size_of_image=0x10000)
    old_img = SimpleNamespace(timestamp=0x1, size_of_image=0x10000)
    a = repair.analyze(root, img, old_img, "b1", apply_safe=True, quarantine=True, log=logs.append, shared=shared)
    assert seen_targets[0] == 4
    assert any("enrolled-mod IDs broken or flagged (1, prioritized first): 4 T::F4 [core]" in m for m in logs)
    md = repair.markdown(a)
    assert "Tier 0 lists enrolled-mod IDs first (1, core features first), before BSX-only IDs (1)." in md


def test_patch_analyze_markdown_lists_contract_adapters():
    a = repair.Analysis(
        previous="b0", build="b1", resolved=10,
        adapters={39: {"target": 6322, "kind": "insert_arg"}},
        dropped_adapters={43: "adapter target 6323 needs review on b1"},
    )
    md = repair.markdown(a)
    assert "- 1 contract adapters carried forward, 1 dropped to quarantined" in md
    assert "### Dropped contract adapters" in md
    assert "- **43**: adapter target 6323 needs review on b1" in md



@pytest.mark.parametrize("change", ["none", "incomplete", "inputs", "membership", "symbols", "proof", "image", "partial"])
def test_deferred_suggestions_keep_quarantine_and_reuse_only_identical_audits(tmp_path, monkeypatch, change):
    root = _analysis_db(tmp_path)
    (root / "mods").mkdir()
    (root / "mods" / "test.json").write_text(json.dumps({
        "name": "Mod", "author": "A", "features": [{"name": "A", "core": True, "ids": ["T::F2"]}]}))
    images = [SimpleNamespace(timestamp=i, size_of_image=0x10000, data=b"image", sections=[]) for i in (2, 1)]
    seen = []
    bsx = {"T::F3"}
    recipes = {str(s.id): {"recipes": audit.signature_digest(s)} for s in sourcedb.load(root).symbols}
    prev = {"ids": recipes.copy()}
    if change == "partial":
        del prev["ids"]["1"]
    monkeypatch.setattr(repair, "bsx_names", lambda db: bsx)
    monkeypatch.setattr(repair, "mod_counts", lambda db: {})
    monkeypatch.setattr(repair, "resolve_all", lambda *a, **k: ({1: 0x1100}, {}, {"ids": recipes}))

    def fake_audit(db, values, *args, **kw):
        seen.append(("audit", list(values)))
        result = audit.AuditResult("b0", True, checked=len(values), layout_checked=True, matched=True)
        result.signature_coverage = {"lost_backup": [], "lost_proof": None if change == "proof" else []}
        if change == "incomplete":
            result.incomplete = ["missing evidence"]
        return result

    def fake_suggest(db, old, old_img, new_img, build, targets, **kw):
        seen.append(("suggest", targets))
        if change == "inputs":
            prev["ids"]["1"]["mutated"] = True
        if change == "image":
            new_img.data = b"changed"
        if change == "membership":
            bsx.add("T::F4")
        if change == "symbols":
            path = root / "symbols" / "t.json"
            doc = json.loads(path.read_text())
            doc["symbols"][0]["description"] = "changed"
            path.write_text(json.dumps(doc))
        return []

    monkeypatch.setattr(audit, "audit", fake_audit)
    monkeypatch.setattr(suggest, "suggest", fake_suggest)

    def call():
        return repair.analyze(root, *images, "b1", apply_safe=True, quarantine=True, defer_suggestions=True,
                              prev_match_meta=prev, shared=SimpleNamespace(new_codemap=None), log=lambda _: None)

    if change == "incomplete":
        with pytest.raises(SystemExit, match="missing evidence"):
            call()
        assert seen == [("audit", [1])]
        return
    a = call()
    assert seen[:2] == [("audit", [1]), ("suggest", [2, 3])]
    assert a.audit_reused == (change == "none")
    timings = a.to_json()["timings"]
    assert [t["phase"] for t in timings] == ["first_audit", "suggestions", "second_audit"]
    assert [t["status"] for t in timings] == ["ran", "ran", "reused" if a.audit_reused else "ran"]
    assert all(t["seconds"] >= 0 for t in timings)
    if a.audit_reused:
        assert timings[-1]["seconds"] == 0
    assert (a.second_audit is None) == a.audit_reused
    assert len(seen) == (2 if a.audit_reused else 3)
    assert a.deferred == [4] and set(a.quarantined) == {2, 3, 4}
    assert [row["id"] for row in a.queue if row.get("suggestion_deferred")] == [4]
    assert set(a.values) == {1}


def test_deferred_address_still_vetoes_a_colliding_tier_zero_repair(tmp_path, monkeypatch):
    db = sourcedb.load(_analysis_db(tmp_path))
    img = SimpleNamespace(timestamp=1, size_of_image=0x10000)
    signed = []

    def place_all(db, old_img, new_img, items, shared):
        for s in items:
            s.value = 0x1234
            s.confidence = "high"
        return [(s, s.value, "") for s in items]

    monkeypatch.setattr(suggest, "_by_strings", place_all)
    for name in ("_by_sibling_strings", "_by_slots", "_by_functions"):
        monkeypatch.setattr(suggest, name, lambda *args: [])
    monkeypatch.setattr(suggest, "_write_signatures",
                        lambda b, i, placed, *args: signed.extend(s.id for s, _, _ in placed))
    monkeypatch.setattr(suggest, "_func_signatures", lambda *args: None)
    monkeypatch.setattr(suggest, "_body_checks", lambda *args: None)
    results = suggest.suggest(db, db.builds[0], img, img, "b1", [2], shared=object(), collision_ids=(4,))
    assert signed == [2] and len(results) == 1
    assert "ID 4" in results[0].collision and results[0].confidence == "low"
