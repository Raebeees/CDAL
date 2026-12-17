"""`cdal diff-query`: both builds of a patch loaded once, answering questions in milliseconds.

Repairing IDs after a patch means asking the same few things of two 330 MB images many times: what is at this
RVA on both builds, where did this vtable's slots go, who calls this, where is this string, does this candidate
signature find the right place on both. Each `cdal disasm` or `cdal resolve` loads the image and its indexes
again. `diff-query` loads both images, their .pdata, RTTI, strings, capstone and the function matching
(match.Shared, as `cdal patch-analyze` builds it) once, then serves newline-delimited JSON requests on stdin
(one response line on stdout each) and, with --port, on 127.0.0.1 too.

Requests are objects with a `cmd` and an optional `id` (echoed back); a response is
{"id": ..., "ok": true, "result": ..., "ms": ...} or {"id": ..., "ok": false, "error": "..."}. Addresses are
RVAs, as numbers or "0x..." strings. Commands:

  disasm-pair  {"old": RVA, "new": RVA, "count": 24}, or {"sym": ID}: both builds' instructions (the new RVA
               from the new build's value, else the function matching)
  vtable-evidence  {"sym": ID, "new": RVA} or {"old": RVA, "new": RVA}: inspect nearby table starts
  vtable-diff  {"class": ".?AVName@pa@@"} or a demangled name: each vtable's slots on both builds, aligned
  xrefs-both   {"old": RVA, "new": RVA} or {"sym": ID}: what calls, jumps to, reads or points at it, on both
  strings-both {"text": "...", "limit": 50}: the strings containing it, with the code that uses them, on both
  test-sig     {"pattern": "48 8B ?? ...", "ops": "add 3; rip", "index": null}: the signature resolved on
               both builds (value, matches, error)
  info         the two builds and what is loaded
  quit         ends the daemon
"""

from __future__ import annotations

import json
import socketserver
import sys
import threading
import time
from pathlib import Path


def _rva(v) -> int:
    if isinstance(v, int):
        return v
    if isinstance(v, str):
        return int(v, 0)
    raise ValueError(f"not an RVA: {v!r}")


def _hex(v: int | None) -> str | None:
    return None if v is None else f"0x{v:X}"


class Session:
    """The two builds and everything the commands need, loaded once."""

    def __init__(self, old_img, new_img, old_build: str | None = None, new_build: str | None = None, db=None,
                 shared=None, log=None):
        self.old_img, self.new_img = old_img, new_img
        self.old_build, self.new_build = old_build, new_build
        self.db = db
        self._vtable_indexes = None
        say = log or (lambda s: None)
        t0 = time.monotonic()
        if shared is None:
            from . import match

            shared = match.Shared.build(old_img, new_img, log=say)
        self.shared = shared
        self.old_prog, self.new_prog = shared.old_prog, shared.new_prog
        say("reading RTTI of both builds")
        from . import gamestrings, rtti

        self.old_classes = self.old_prog.classes = self.old_prog.classes or rtti.dump(old_img)
        self.new_classes = self.new_prog.classes = self.new_prog.classes or rtti.dump(new_img)
        say("reading the strings both builds' code uses")
        self.old_strings = gamestrings.scan(old_img)
        self.new_strings = gamestrings.scan(new_img)
        self.values: dict[str, dict[int, int]] = {}
        if db is not None:
            for b in db.builds:
                if b.build in (old_build, new_build):
                    self.values[b.build] = {sid: v.value for sid, v in b.values.items()}
        self.load_s = time.monotonic() - t0
        say(f"loaded in {self.load_s:.0f} s")

    # -- helpers

    def _img(self, side: str):
        return self.old_img if side == "old" else self.new_img

    def _value(self, side: str, sid: int) -> int | None:
        return self.values.get(self.old_build if side == "old" else self.new_build, {}).get(sid)

    def map_old(self, rva: int) -> int | None:
        """Where the function matching puts an old build's function (or a place inside one) on the new build."""
        p = self.old_prog.containing(rva)
        if p is None:
            return None
        pair = self.shared.matching.pairs.get(p)
        return None if pair is None else pair.new + (rva - p)

    def _pair(self, req: dict) -> tuple[int | None, int | None]:
        if "sym" in req:
            sid = int(req["sym"])
            old, new = self._value("old", sid), self._value("new", sid)
            if old is None and new is None:
                raise ValueError(f"ID {sid} has no value on {self.old_build} or {self.new_build}")
        else:
            old = _rva(req["old"]) if req.get("old") is not None else None
            new = _rva(req["new"]) if req.get("new") is not None else None
        if old is None and new is None:
            raise ValueError("give `old`, `new` or `sym`")
        if new is None:
            new = self.map_old(old)
        return old, new

    # -- commands

    def cmd_info(self, req: dict) -> dict:
        return {"old_build": self.old_build, "new_build": self.new_build,
                "old_fingerprint": f"0x{self.old_img.timestamp:08X}/0x{self.old_img.size_of_image:X}",
                "new_fingerprint": f"0x{self.new_img.timestamp:08X}/0x{self.new_img.size_of_image:X}",
                "matched_functions": len(self.shared.matching.pairs), "classes": [len(self.old_classes),
                                                                                  len(self.new_classes)],
                "strings": [len(self.old_strings), len(self.new_strings)], "load_s": round(self.load_s, 1),
                "commands": sorted(n[4:].replace("_", "-") for n in dir(self) if n.startswith("cmd_"))}

    def cmd_disasm_pair(self, req: dict) -> dict:
        from . import disasm

        count = int(req.get("count", 24))
        old, new = self._pair(req)
        out = {}
        for side, rva in (("old", old), ("new", new)):
            if rva is None:
                out[side] = None
                continue
            img = self._img(side)
            lines = disasm.disassemble(img, rva, count)
            out[side] = {"rva": _hex(rva), "function": _hex((self.old_prog if side == "old" else self.new_prog)
                                                           .containing(rva)),
                         "lines": [{"rva": _hex(l.rva), "bytes": l.raw.hex(" "), "text": l.text, "note": l.note}
                                   for l in lines]}
        return out

    def _class(self, classes, name: str):
        for c in classes:
            if c.type == name or c.name == name:
                return c
        return None

    def cmd_vtable_evidence(self, req: dict) -> dict:
        from . import vtable_evidence as vt

        # Do not use _pair: the proposed address must come from the caller.
        new = _rva(req["new"])
        if "sym" in req:
            sid = int(req["sym"])
            sym = self.db.by_id().get(sid) if self.db else None
            old = self._value("old", sid)
            if not sym or sym.kind != "vtable" or old is None:
                raise ValueError(f"ID {sid} has no old vtable value")
        else:
            old = _rva(req["old"])
        if self._vtable_indexes is None:
            self._vtable_indexes = (vt.Index(self.shared.md, self.shared.old_codemap),
                                    vt.Index(self.shared.md, self.shared.new_codemap))
        return vt.compare(*self._vtable_indexes, self.shared.matching, old, new)

    def cmd_vtable_diff(self, req: dict) -> dict:
        from . import match

        name = req["class"]
        a, b = self._class(self.old_classes, name), self._class(self.new_classes, name)
        if a is None or b is None:
            raise ValueError(f"class {name} not found on " + ("either build" if a is None and b is None else
                                                              self.old_build if a is None else self.new_build))
        maps = match.vtable_slot_map(self.old_prog, self.new_prog, a.type, self.shared.md)
        out = []
        for k, (va, vb) in enumerate(zip(a.vtables, b.vtables)):
            m = maps[k] if k < len(maps) else {}
            out.append({"offset": va.offset, "old": {"rva": _hex(va.rva), "slots": va.slots},
                        "new": {"rva": _hex(vb.rva), "slots": vb.slots},
                        "slots": [{"old": s.old, "new": s.new, "old_func": _hex(s.old_func),
                                   "new_func": _hex(s.new_func), "how": s.how, "score": round(s.score, 3),
                                   "margin": round(s.margin, 3)} for _, s in sorted(m.items())]})
        return {"class": a.name, "type": a.type, "vtables": out}

    def cmd_xrefs_both(self, req: dict) -> dict:
        from . import disasm

        old, new = self._pair(req)
        limit = int(req.get("limit", 200))
        return {side: None if rva is None else {"rva": _hex(rva),
                                                "text": disasm.xrefs(self._img(side), rva, limit=limit)}
                for side, rva in (("old", old), ("new", new))}

    def cmd_strings_both(self, req: dict) -> dict:
        from . import gamestrings

        terms = [req["text"]] if isinstance(req.get("text"), str) else list(req.get("text") or [])
        limit = int(req.get("limit", 50))
        out = {}
        for side, strings, prog in (("old", self.old_strings, self.old_prog), ("new", self.new_strings, self.new_prog)):
            hits = gamestrings.search(strings, terms)
            out[side] = [{"rva": _hex(s.rva), "encoding": s.encoding, "text": s.text[:200],
                          "refs": [{"at": _hex(r), "function": _hex(prog.containing(r))} for r in s.refs[:20]]}
                         for s in hits[:limit]]
            out[side + "_total"] = len(hits)
        return out

    def cmd_test_sig(self, req: dict) -> dict:
        from .pattern import parse_ops, resolve_signature

        ops = parse_ops(req.get("ops") or "")
        index = req.get("index")
        out = {}
        for side in ("old", "new"):
            t0 = time.perf_counter()
            r = resolve_signature(self._img(side), req["pattern"], ops, index,
                                  allow_hooked=not req.get("no_hooked", True))
            out[side] = {"ok": r.ok, "value": _hex(r.value) if r.ok else None, "matches": r.matches,
                         "error": None if r.ok else r.error, "ms": round((time.perf_counter() - t0) * 1000, 1)}
        if "sym" in req:
            sid = int(req["sym"])
            for side in ("old", "new"):
                want = self._value(side, sid)
                out[side]["stored"] = _hex(want)
                out[side]["agrees"] = None if want is None or not out[side]["ok"] else int(out[side]["value"], 0) == want
        return out

    # -- dispatch

    def handle(self, req: dict) -> dict:
        rid = req.get("id")
        name = str(req.get("cmd", "")).replace("-", "_")
        fn = getattr(self, "cmd_" + name, None)
        if fn is None:
            return {"id": rid, "ok": False, "error": f"unknown command {req.get('cmd')!r}"}
        t0 = time.perf_counter()
        try:
            res = fn(req)
        except (KeyError, ValueError, TypeError) as e:
            return {"id": rid, "ok": False, "error": f"{type(e).__name__}: {e}"}
        return {"id": rid, "ok": True, "result": res, "ms": round((time.perf_counter() - t0) * 1000, 1)}

    def handle_line(self, line: str) -> tuple[str | None, bool]:
        """One request line -> (response line, keep going). Blank lines are ignored."""
        line = line.strip()
        if not line:
            return None, True
        try:
            req = json.loads(line)
            if not isinstance(req, dict):
                raise ValueError("a request is a JSON object")
        except ValueError as e:
            return json.dumps({"id": None, "ok": False, "error": f"bad request: {e}"}), True
        if req.get("cmd") == "quit":
            return json.dumps({"id": req.get("id"), "ok": True, "result": "bye"}), False
        return json.dumps(self.handle(req), ensure_ascii=False), True


def serve_stream(session: Session, inp, out, lock: threading.Lock | None = None) -> None:
    lock = lock or threading.Lock()
    for line in inp:
        with lock:  # the indexes are shared: one request at a time
            resp, more = session.handle_line(line)
        if resp is not None:
            out.write(resp + "\n")
            out.flush()
        if not more:
            return


def serve_tcp(session: Session, port: int, lock: threading.Lock) -> socketserver.ThreadingTCPServer:
    """The same protocol on 127.0.0.1:<port>, one connection per client, in a background thread."""
    class Handler(socketserver.StreamRequestHandler):
        def handle(self):
            inp = (l.decode("utf-8", "replace") for l in self.rfile)

            class W:
                def __init__(s, w):
                    s.w = w

                def write(s, text):
                    s.w.write(text.encode("utf-8"))

                def flush(s):
                    s.w.flush()
            try:
                serve_stream(session, inp, W(self.wfile), lock)
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                return

    srv = socketserver.ThreadingTCPServer(("127.0.0.1", port), Handler)
    srv.daemon_threads = True
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv


def command(args) -> int:
    from . import pe, sourcedb

    log = lambda s: print(f"[diff-query] {s}", file=sys.stderr, flush=True)
    db = sourcedb.load(args.db) if args.db and Path(args.db).exists() else None
    log(f"loading {args.old_image} and {args.new_image}")
    s = Session(pe.load_image(args.old_image), pe.load_image(args.new_image), args.old_build, args.new_build, db,
                log=log)
    lock = threading.Lock()
    if args.port:
        srv = serve_tcp(s, args.port, lock)
        log(f"listening on 127.0.0.1:{srv.server_address[1]}")
    log("ready: one JSON request per line on stdin ({\"cmd\": \"info\"}; {\"cmd\": \"quit\"} ends it)")
    serve_stream(s, sys.stdin, sys.stdout, lock)
    return 0


def add_parser(sub) -> None:
    p = sub.add_parser("diff-query", help="load two builds once and answer disasm, vtable, xref, string and "
                                          "signature questions as JSON lines (docs/maintainers/MAINTAINING.md)")
    p.add_argument("old_image", help="the previous build's exe or cdal-dump")
    p.add_argument("new_image", help="the new build's exe or cdal-dump")
    p.add_argument("--old-build", help="the previous build's name, for ID values (`sym`)")
    p.add_argument("--new-build", help="the new build's name, for ID values (`sym`)")
    p.add_argument("--port", type=int, default=0, help="also serve on 127.0.0.1:PORT")
    p.set_defaults(fn=command)
