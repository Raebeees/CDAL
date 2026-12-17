import json
import re
import subprocess
from datetime import datetime, timezone
from html.parser import HTMLParser
from pathlib import Path

import pytest

from cdal_tools import cli, i18n, mods, site, site_hub, sourcedb
from test_tools import _enroll_db


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data), encoding="utf-8")


@pytest.fixture
def site_db(tmp_path):
    root = _enroll_db(tmp_path)
    save(root / "mods" / "enrolled.json", {
        "name": "Enrolled", "author": "Author", "nexus": "https://www.nexusmods.com/crimsondesert/mods/1",
        "features": [{"name": "Main", "core": True, "ids": ["Test::Direct"]},
                     {"name": "Extra", "ids": ["Test::Second"]}]})
    for mid, name, ids, extra in (
        (1, "Enrolled", ["Test::Direct"], {}),
        (2, "Scanned", ["Test::Direct", "Test::Second", "Test::sGlobal"], {}),
        (3, "No IDs", [], {}),
        (4, "Old", ["Test::Direct"], {"outdated": {"build": "2.0", "why": "Not updated"}}),
    ):
        save(root / "compat" / f"{mid}-mod.json", {
            "nexus_id": mid, "name": name, "author": "Author", "nexus": f"https://www.nexusmods.com/crimsondesert/mods/{mid}",
            "scan_build": "2.0", "pattern_counts": {"total": 4, "not_found": 0},
            "ids": [{"name": n, "kind": "function"} for n in ids],
            "addresses": {"total": 4, "with_id": len(ids)}, "in_game": [], **extra})
    db = sourcedb.load(root)
    path = root.parent / "docs" / "reference" / "mods.json"
    path.parent.mkdir(parents=True)
    path.write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")
    return db


def rows(db):
    return {m["name"]: m for m in site.build_data(db)["mods"]}


def test_newest_two_builds_use_database_order(site_db):
    site_db.builds.append(sourcedb.Build("0.9", 0, 1, {}, {}))
    data = site.build_data(site_db)
    assert [b["build"] for b in data["builds"]] == ["2.0", "1.0"]


def test_version_labels_follow_latest_published_build(site_db):
    site_db.builds[1].meta["resolved_at"] = "2026-11-13"
    html = site.render(site.build_data(site_db))
    assert 'Latest game version: <strong>2.0</strong>' in html
    assert 'Latest CDAL data: <strong>2.0</strong>' in html
    assert 'Data updated: <time datetime="2026-11-13"' in html
    assert 'Works on 2.0</th>' in html and 'Previous CDAL data' not in html and '(1.0)</th>' not in html
    assert 'CDAL update in progress' not in html
    assert 'Last lab test' not in html
    path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(path.read_text())
    catalog["mods"][0]["builds"]["3.0"] = catalog["mods"][0]["builds"]["2.0"]
    save(path, catalog)
    site_db.builds.append(sourcedb.Build("3.0", 3, 1, {}, {"resolved_at": "2026-11-14"}))
    html = site.render(site.build_data(site_db))
    assert 'Latest game version: <strong>3.0</strong>' in html
    assert 'Works on 3.0</th>' in html and '2.0</th>' not in html
    assert 'Data updated: <time datetime="2026-11-14"' in html


def test_data_updated_follows_the_last_change_to_the_build_data(site_db):
    site_db.builds[1].meta["resolved_at"] = "2026-11-13"
    data = site.build_data(site_db, dates={"2.0": "2026-11-14", "1.0": "2026-11-01"})
    assert data["builds"][0] == {"build": "2.0", "date": "2026-11-14"}
    assert data["patch"]["date"] == "2026-11-14"
    assert 'Data updated: <time datetime="2026-11-14"' in site.render(data)
    # An older commit date never moves the date before the day patch day resolved the build.
    assert site.build_data(site_db, dates={"2.0": "2026-11-10"})["builds"][0]["date"] == "2026-11-13"
    assert site.build_data(site_db, dates={})["builds"][0]["date"] == "2026-11-13"


def test_data_dates_reads_git_and_skips_folders_without_history(tmp_path):
    import subprocess
    db_dir = tmp_path / "db"
    (db_dir / "builds").mkdir(parents=True)
    assert site.data_dates(sourcedb.SourceDB(db_dir, [], [sourcedb.Build("2.0", 2, 1, {}, {})], {})) == {}
    env = {"GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@example.invalid", "GIT_COMMITTER_NAME": "t",
           "GIT_COMMITTER_EMAIL": "t@example.invalid", "GIT_COMMITTER_DATE": "2026-11-14T23:30:00+00:00",
           "GIT_AUTHOR_DATE": "2026-11-14T23:30:00+00:00", "PATH": __import__("os").environ["PATH"]}
    (db_dir / "builds" / "2.0.json").write_text("{}\n")
    for cmd in (["init", "-q"], ["add", "."], ["commit", "-q", "-m", "data"]):
        subprocess.run(["git", "-C", str(tmp_path), *cmd], check=True, env=env)
    db = sourcedb.SourceDB(db_dir, [], [sourcedb.Build("2.0", 2, 1, {}, {}), sourcedb.Build("3.0", 3, 1, {}, {})], {})
    assert site.data_dates(db) == {"2.0": "2026-11-14"}


def test_pending_game_version_does_not_grant_compatibility_and_clears_after_merge(site_db):
    published = site.build_data(site_db)
    pending = site.build_data(site_db, latest_game_version="3.0")
    assert pending["latest_game"] == {"version": "3.0", "cdal_update_pending": True, "patch_day": None, "repairs_in_progress": False}
    assert pending["builds"] == published["builds"]
    assert pending["mods"] == published["mods"] and pending["summary"] == published["summary"]
    html = site.render(pending)
    assert 'Latest game version: <strong>3.0</strong>' in html
    assert 'CDAL update in progress' in html and 'Compatibility for 3.0 is still being checked' in html
    assert 'Works on 2.0</th>' in html and 'Works on 3.0' not in html
    path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(path.read_text())
    catalog["mods"][0]["builds"]["3.0"] = catalog["mods"][0]["builds"]["2.0"]
    save(path, catalog)
    site_db.builds.append(sourcedb.Build("3.0", 3, 1, {}, {}))
    for announced in ("2.0", "3.0"):
        data = site.build_data(site_db, latest_game_version=announced)
        assert data["latest_game"] == {"version": "3.0", "cdal_update_pending": False, "patch_day": None, "repairs_in_progress": False}
        assert 'CDAL update in progress' not in site.render(data)


def patch_pull(version, *, state="open", repository="cdal-dev/CDAL-dev", base="main"):
    return {"state": state, "title": "private title", "body": "private body", "html_url": "private URL",
            "head": {"ref": "build/" + version, "repo": {"full_name": repository}},
            "base": {"ref": base, "repo": {"full_name": "cdal-dev/CDAL-dev"}}}


def test_latest_patch_version_uses_numeric_internal_patch_branches_only():
    pulls = [patch_pull("1.0.0.999"), patch_pull("1.0.0.1000", state="closed"),
             patch_pull("1.0.0.9999", repository="outside/fork"),
             patch_pull("1.0.0.9998", base="other"), patch_pull("1.0.0.9997/private"),
             patch_pull("private-name"), patch_pull("1.0.0.9996", state="unknown")]
    removed = patch_pull("1.0.0.9995")
    removed["head"]["repo"] = None
    pulls.append(removed)
    assert site.latest_patch_version(pulls, "cdal-dev/CDAL-dev") == "1.0.0.1000"
    assert site.latest_patch_version(pulls[2:], "cdal-dev/CDAL-dev") is None


def test_patch_day_status_projects_only_a_numeric_version_and_a_known_state():
    doc = {"cdal_patch_status": 1, "exe": "1.0.0.3732", "steam_build_id": "26776744", "state": "running",
           "detail": "private detail C:\\Users\\someone", "at": "2026-11-19T05:10:00Z"}
    assert site.patch_day_status(doc) == {"version": "1.0.0.3732", "state": "running", "repairs_open": False}
    for bad in ({**doc, "cdal_patch_status": 2}, {**doc, "state": "private"}, {**doc, "exe": "1.0.0.3732/private"},
                {**doc, "exe": "3.0"}, {**doc, "exe": 3}, [doc], None, "text"):
        assert site.patch_day_status(bad) is None


def test_patch_day_names_the_game_version_before_its_pull_request(site_db):
    published = site.build_data(site_db)
    for state in site.PATCH_DAY_STATES:
        data = site.build_data(site_db, patch_day={"version": "3.0", "state": state})
        assert data["latest_game"] == {"version": "3.0", "cdal_update_pending": True, "patch_day": state, "repairs_in_progress": False}
        assert data["mods"] == published["mods"] and data["builds"] == published["builds"]
        html = site.render(data)
        assert 'Latest game version: <strong>3.0</strong>' in html and 'CDAL update in progress' in html
        assert site._Text("en")("patch_day_" + state) in html
        assert "private" not in site.data_json(data)
    # A pull request for a newer version wins; the status, for another version, shows no state.
    newer = site.build_data(site_db, latest_game_version="4.0", patch_day={"version": "3.0", "state": "running"})
    assert newer["latest_game"] == {"version": "4.0", "cdal_update_pending": True, "patch_day": None, "repairs_in_progress": False}
    # A status for a version CDAL already has data for changes nothing.
    old = site.build_data(site_db, patch_day={"version": "2.0", "state": "failed"})
    assert old["latest_game"] == published["latest_game"]
    assert 'CDAL update in progress' not in site.render(old)


def test_hub_pending_notice_shows_in_progress_when_patch_day_failed():
    for delivery_state in (None, "checking", "unknown", "failed"):
        game = {"version": "1.0.0.3840", "cdal_update_pending": True, "patch_day": "failed"}
        if delivery_state is not None:
            game["delivery"] = delivery_state
        html = site_hub._pending_notice(game)
        assert "CDAL update in progress for game version <strong>1.0.0.3840</strong>." in html
        assert "Updating Now" in html
        assert "notice warn" in html
        assert "stopped with an error" not in html
        assert "manual review" not in html
        assert "Update Failed" not in html
        assert "Download status unknown" not in html
        assert "Download verification failed" not in html
        assert "Data under review" not in html
    running = site_hub._pending_notice({"version": "1.0.0.3840", "cdal_update_pending": True,
                                        "patch_day": "running", "delivery": "checking"})
    assert "Updating Now" in running and "Data under review" not in running


def test_latest_game_version_cli_validates_before_writing(site_db, tmp_path, capsys):
    folder = tmp_path / "site"
    args = ["--db", str(site_db.root), "site", "-o", str(folder), "--latest-game-version"]
    assert cli.main([*args, "3.0"]) == 0
    data = json.loads((folder / "status.json").read_text())
    assert data["latest_game"] == {"version": "3.0", "cdal_update_pending": True, "patch_day": None, "repairs_in_progress": False}
    before = (folder / "index.html").read_bytes()
    assert cli.main([*args, "<script>bad</script>"]) == 1
    assert "numeric version components" in capsys.readouterr().err
    assert (folder / "index.html").read_bytes() == before
    # --patch-day needs a four-part version, as patch day's status file has.
    assert cli.main([*args, "3.0", "--patch-day", "running"]) == 1
    assert "four-part" in capsys.readouterr().err
    assert cli.main(["--db", str(site_db.root), "site", "-o", str(folder), "--patch-day", "running"]) == 1
    assert "--patch-day needs --latest-game-version" in capsys.readouterr().err
    assert (folder / "index.html").read_bytes() == before


def test_enrolled_status_is_catalog_status(site_db):
    path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(path.read_text())
    # A deliberately authoritative catalog result, different from a fresh calculation.
    catalog["mods"][0]["builds"]["2.0"]["status"] = "broken"
    catalog["mods"][0]["builds"]["2.0"]["ids"] = {"found": 1, "total": 2, "lost": ["Test::Second"]}
    save(path, catalog)
    m = rows(site_db)["Enrolled"]
    for build, expected in catalog["mods"][0]["builds"].items():
        actual = m["builds"][build]
        assert actual["status"] == expected["status"]
        assert actual["ids"] == {"found": 1 if build == "2.0" else 2, "total": 2}
        assert actual["features"] == {"available": 2 - len(expected["off"]), "total": 2}
    assert len(site.build_data(site_db)["mods"]) == 4  # Scan and enrollment appear once.
    # The hover names the status before the feature count, as a scanned mod's does.
    html = site.render(site.build_data(site_db))
    assert 'title="Likely broken. CDAL has every ID for ' in html and " of the mod’s 2 features on this game version." in html


def test_watchlist_identity_survives_rename_and_enrollment(site_db):
    class WatchlistMarkup(HTMLParser):
        def __init__(self, html):
            super().__init__()
            self.ids, self.buttons = [], []
            self.feed(html)

        def handle_starttag(self, tag, attrs):
            attrs = dict(attrs)
            if tag == "tr" and "data-watch-id" in attrs:
                self.ids.append(attrs["data-watch-id"])
            if tag == "button" and attrs.get("class") == "track":
                self.buttons.append(attrs)

    before = WatchlistMarkup(site.render(site.build_data(site_db)))
    assert set(before.ids) == {"nexus:1", "nexus:2", "nexus:3", "nexus:4"}
    assert len(before.buttons) == 4 and all("hidden" in b for b in before.buttons)
    assert all(b["aria-pressed"] == "false" and b["aria-label"].startswith("Track ") for b in before.buttons)
    path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(path.read_text())
    catalog["mods"][0].update(name="Renamed enrollment", key="new-enrollment-key",
                              nexus="https://www.nexusmods.com/games/crimsondesert/mods/1/?tab=files")
    save(path, catalog)
    renamed = WatchlistMarkup(site.render(site.build_data(site_db)))
    assert len(renamed.ids) == len(before.ids) and set(renamed.ids) == set(before.ids)
    save(site_db.root / "compat-opt-out.json", {"mods": [{"nexus_id": 1}]})
    assert "nexus:1" not in WatchlistMarkup(site.render(site.build_data(site_db))).ids
    save(site_db.root / "compat-opt-out.json", {"mods": []})
    # A saved selection remains the same when an enrolled row becomes a scan-only row.
    catalog["mods"] = []
    save(path, catalog)
    scan_only = WatchlistMarkup(site.render(site.build_data(site_db)))
    assert len(scan_only.ids) == len(before.ids) and set(scan_only.ids) == set(before.ids)


def test_scanned_missing_one_id(site_db):
    m = rows(site_db)["Scanned"]
    assert m["builds"]["2.0"] == {"status": "partly", "check": "scanned",
                                  "pattern_counts": {"total": 4, "not_found": 0},
                                 "ids": {"found": 2, "total": 3}}
    assert m["builds"]["1.0"]["status"] == "unchecked"
    site_db.builds[1].values.clear()
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["status"] == "broken"


def test_outdated_for_fixed_addresses_names_the_version(site_db):
    """PF-052: a mod with fixed addresses for an older game version gets a hover that names that version."""
    path = site_db.root / "compat" / "4-mod.json"
    record = json.loads(path.read_text(encoding="utf-8"))
    record["outdated"] = {"build": "2.0", "why": "it uses fixed addresses for game version 1.0: 3 of them are places "
                                                 "whose address changed since", "fixed": "1.0"}
    save(path, record)
    data = site.build_data(site_db)
    old = next(m for m in data["mods"] if m["name"] == "Old")["builds"]["2.0"]
    assert (old["status"], old["outdated"], old["outdated_for"]) == ("outdated", "fixed", "1.0")
    assert "uses fixed addresses for game version 1.0" in site.render(data)


def test_no_ids_and_outdated(site_db):
    ms = rows(site_db)
    assert ms["No IDs"]["builds"]["2.0"]["status"] == "none"
    assert ms["Old"]["builds"]["2.0"]["status"] == "outdated"
    assert ms["Old"]["builds"]["1.0"]["status"] == "unchecked"


@pytest.mark.parametrize("counts,scan_build,build,expected", [
    ({"total": 30, "not_found": 26}, "2.0", "2.0", "broken"),
    ({"total": 26, "not_found": 3}, "2.0", "2.0", "partly"),
    ({"total": 30, "not_found": 15}, "2.0", "2.0", "partly"),
    ({"total": 30, "not_found": 0}, "2.0", "2.0", "ok"),
    ({"total": 30, "not_found": 26}, "1.0", "2.0", "unchecked"),
    ({"total": 30, "not_found": 0}, "2.0", "1.0", "unchecked"),
    ({"total": 30, "not_found": 0}, None, "2.0", "unchecked"),
    ({"total": 0, "not_found": 0}, "2.0", "2.0", "nopatterns"),  # scanned, nothing to check
    ({"total": 0, "not_found": 0}, "1.0", "2.0", "unchecked"),  # another build's scan says nothing here
    (None, "2.0", "2.0", "unchecked"),
    ({"total": 30}, "2.0", "2.0", "unchecked"),
    ({"total": True, "not_found": 0}, "2.0", "2.0", "unchecked"),
    ({"total": 30, "not_found": -1}, "2.0", "2.0", "unchecked"),
    ({"total": 30, "not_found": 31}, "2.0", "2.0", "unchecked"),
])
def test_scanned_verdict_needs_complete_current_pattern_counts(counts, scan_build, build, expected):
    assert site.scanned_status(4, 0, counts, scan_build, build)[0] == expected


def test_no_byte_patterns_is_its_own_mark_and_filter(site_db):
    assert site.scanned_status(0, 0, {"total": 0, "not_found": 0}, "2.0", "2.0") == ("nopatterns", "no_patterns")
    assert site.scanned_status(0, 0, {"total": 4, "not_found": 0}, "2.0", "2.0") == ("none", "none")
    for mid in (2, 3):
        path = site_db.root / "compat" / f"{mid}-mod.json"
        save(path, {**json.loads(path.read_text()), "pattern_counts": {"total": 0, "not_found": 0},
                    "addresses": {"total": 0 if mid == 2 else 3, "with_id": 0 if mid == 2 else 3}})
    data = site.build_data(site_db)
    assert data["summary"]["scanned"]["nopatterns"] == 2 and data["summary"]["scanned"]["unchecked"] == 0
    html = site.render(data)
    for mid in (2, 3):  # with and without matched CDAL IDs
        start = html.rindex('<tr ', 0, html.index(f'data-watch-id="nexus:{mid}"'))
        row = html[start:html.index('</tr>', start)]
        assert 'data-status="nopatterns"' in row
        # No pattern read from its files; with places the lab saw it use, the tooltip says so (most of them do).
        expected = ("Unknown: CDAL found no byte patterns in the mod’s files, so there is nothing to check"
                    if mid == 2 else "Unknown: CDAL couldn’t read any byte patterns from the mod’s files, so it can’t "
                    "check them against this game version. In the mod lab it used 3 places in the game’s code")
        assert f'<span class="mark nopatterns" title="{expected}' in row
    assert '<option value="nopatterns">Unknown: no byte patterns</option>' in html
    assert '<strong>Unknown: no byte patterns</strong>' in html.split('Understanding the results', 1)[1]
    assert "<span>Unknown: no byte patterns</span></dt><dd>2</dd>" in html and "nopatterns: 4" in site.SCRIPT
    # Without a lab run the hover says so; after a run that saw no place in the game's code it says that instead.
    assert "It hasn’t run in the mod lab yet, so whether it uses the game’s code isn’t known." in html
    # Never run and no game address found: coverage says so instead of "No game addresses".
    unrun = html[html.rindex('<tr ', 0, html.index('data-watch-id="nexus:2"')):]
    unrun = unrun[:unrun.index('</tr>')]
    assert 'data-coverage="unrun"' in unrun and 'data-use="unknown"' in unrun
    assert '<span class="cov-text">Not run yet</span>' in unrun and '>Not known yet</span>' in unrun
    # A run on an older build that saw no place in the game's code: the hover says that, the coverage is "nothing".
    path = site_db.root / "compat" / "2-mod.json"
    run = {"build": "1.0", "date": "2026-11-20", "result": "kept running: 30 s in the world (save loaded)",
           "cdal": "0.7.8 abc", "reached": "world", "ids": [], "other_hooks": 0, "counts": True}
    save(path, {**json.loads(path.read_text()), "in_game": [run]})
    data = site.build_data(site_db)
    html = site.render(data)
    assert "The mod lab saw it use no place in the game’s code" in html
    assert "It hasn’t run in the mod lab yet, so whether" not in html
    assert "_lab_any" not in site.data_json(data)  # only for the hovers
    # Works on comes from CDAL's data, never from whether a start went well: a newest-build run that recorded no
    # place keeps "no byte patterns"; one whose every place is at a CDAL ID with an address on 2.0 is "Likely works".
    save(path, {**json.loads(path.read_text()), "in_game": [{**run, "build": "2.0"}]})
    data = site.build_data(site_db)
    assert data["summary"]["scanned"]["nopatterns"] == 2 and "ran" not in data["summary"]["scanned"]
    for hooks, other, status in ((["Test::Direct"], 1, "nopatterns"), (["Test::Gone"], 0, "nopatterns"),
                                 (["Test::Direct", "Test::Direct"], 0, "ok")):
        save(path, {**json.loads(path.read_text()), "in_game": [{**run, "build": "2.0", "ids": hooks,
                                                                 "other_hooks": other, "result": "crashed: x"}]})
        st = rows(site_db)["Scanned"]["builds"]["2.0"]
        assert st["status"] == status, (hooks, other, st)
    assert (st["check"], st["places"]) == ("same_places", 1)
    html = site.render(site.build_data(site_db))
    start = html.rindex('<tr ', 0, html.index('data-watch-id="nexus:2"'))
    row = html[start:html.index('</tr>', start)]
    assert ('<span class="mark ok" title="Likely works: it has no byte patterns to check, but the one place in the game '
            'it was seen using on 2.0 has a CDAL ID with an address on 2.0') in row
    assert '<span class="lab">' not in html and 'value="ran"' not in html and "ran:" not in site.SCRIPT


def test_status_page_texts_follow_the_data(site_db):
    """Every number and example on the page comes from the data or one named constant, never from the text."""
    path = site_db.root / "compat" / "4-mod.json"
    record = json.loads(path.read_text())
    record["outdated"] = {"build": "2.0", "why": 'in game it said "Mod: unsupported game version"'}
    runs = [{"build": "2.0", "date": "2026-11-20", "result": f"kept running: {s} s in the world (save loaded)",
             "group": list(range(n)), "cdal": "0.7.8 abc", "reached": "world", "ids": [], "other_hooks": 0,
             "counts": True} for s, n in ((45, 12), (45, 3), (20, 2))]
    record["in_game"] = runs
    save(path, record)
    data = site.build_data(site_db)
    assert "lab_facts" not in data
    assert {m["name"]: m for m in data["mods"]}["Old"]["builds"]["2.0"]["outdated"] == "said"
    html = site.render(data)
    assert "the mod said so itself in the mod lab" in html and "it said so itself in game" not in html
    assert f"up to {site.AGE_RECENT_DAYS} days" in html and f"over {site.AGE_AGING_DAYS} days" in html
    assert f"const AGE_RECENT_DAYS = {site.AGE_RECENT_DAYS}, AGE_AGING_DAYS = {site.AGE_AGING_DAYS};" in html
    # The other mods' legend line counts the mods CDAL can read byte patterns for.
    p = data["pattern_mods"]
    assert f"({p['with']} of these {p['total']} mods)" in html
    # The Game builds tab's search example is a real ID with an address on the newest build; "Show the N newest"
    # and the patch-notes footnote follow the build list.
    page = site.render_builds(data)
    ex = site._search_example(data["game_builds"])
    assert ex and f'e.g. {ex["name"]}, {ex["id"]}, {ex["address"]}' in page
    assert f'"fewer_builds": "Show the {site.SHOWN_BUILDS} newest"' in page
    assert ("Matched by date with the game’s patch notes. From now on" in page) == any(
        b["game_version_from"] == "patch notes date" for b in data["game_builds"]["builds"])
    # No count, build, address or ID is typed into an English page text: those come in through placeholders.
    en = i18n.texts(i18n.read(site.LOCALES / "en.json"))
    allowed = re.compile(r"^(date_(within|over)_\d+|.*_one|mark_partly_id|in_game_with_one|cov_missing_id|gb_col_sha)$")
    typed = {k: v for k, v in en.items()
             if not allowed.match(k) and re.search(r"\d", i18n.PLACEHOLDER.sub("", v).replace("SHA-256", ""))}
    assert typed == {}, f"numbers typed into page texts, use a placeholder filled from the data: {typed}"


def test_trinity_regression_counts_reach_html_and_json(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(ids=[{"name": "Test::Direct", "kind": "function"}],
                  pattern_counts={"total": 30, "not_found": 26})
    save(path, record)
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["builds"]["2.0"]["ids"]["found"] == 1
    assert scanned["builds"]["2.0"]["status"] == "broken"
    assert scanned["builds"]["1.0"]["status"] == "unchecked"
    html = site.render(data)
    assert '4 of the 30 places in the game’s code that the mod looks for are still found' in html
    assert 'have not been fully checked against this game version' not in html  # 1.0 has no column on the page
    assert 'value="unchecked"' in html
    assert 'Checked from the mod’s files, not by playing.' in html
    record.pop("pattern_counts")
    save(path, record)
    data = site.build_data(site_db)
    assert data["summary"]["scanned"]["unchecked"] == 1
    html = site.render(data)
    assert 'Unknown: the check of the mod’s files did not count the places it looks for' in html and 'role="img" aria-label="Unknown:' in html


def test_each_column_uses_its_own_saved_pattern_scan(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(ids=[{"name": "Test::Direct", "kind": "function"}],
                  pattern_counts={"total": 30, "not_found": 26},
                  pattern_history={"1.0": {"total": 30, "not_found": 0, "private": "never-public"}})
    save(path, record)
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["builds"]["2.0"]["status"] == "broken"
    assert scanned["builds"]["1.0"]["status"] == "ok"
    assert scanned["builds"]["1.0"]["pattern_counts"] == {"total": 30, "not_found": 0}
    html = site.render(data)
    # Only the newest build has a column in render(); data["mods"] keeps both builds, and data_json omits scanned mods.
    assert "30 of the 30 places" not in html and "4 of the 30 places" in html
    assert scanned["builds"]["1.0"]["status"] == "ok"
    assert [m["name"] for m in json.loads(site.data_json(data))["mods"]] == ["Enrolled"]
    assert "never-public" not in json.dumps(data)
    record.pop("pattern_counts")
    record["pattern_history"]["1.0"]["not_found"] = 7
    save(path, record)
    scanned = rows(site_db)["Scanned"]
    assert scanned["builds"]["2.0"]["status"] == "unchecked"
    assert scanned["builds"]["1.0"]["status"] == "partly"


def test_default_list_can_reveal_mods_without_ids_and_shows_no_lab_history(site_db):
    data = site.build_data(site_db)
    enrolled = next(m for m in data["mods"] if m["group"] == "enrolled")
    enrolled["tested"] = {"build": "1.0", "outcome": "problem", "result": "old failure"}
    enrolled["builds"][data["builds"][0]["build"]]["status"] = "ok"
    html = site.render(data)
    assert '<input type="checkbox" id="include-no-ids">' in html
    assert 'main:not(:has(#include-no-ids:checked)) tr[data-opt-in=true] { display:none; }' in html
    row = html.split('data-watch-id="nexus:3"', 1)[1].split('</tr>', 1)[0]
    # Without CDAL IDs, CDAL can still help (a site pack, IDs to request): only "No game code" is behind the box.
    assert 'data-opt-in="false"' in row
    assert 'colspan="8"' in row and 'Last lab test' not in html
    row = html.split('<tr data-group="enrolled"', 1)[1].split('</tr>', 1)[0]
    assert 'data-problem="false"' in row and 'old failure' not in row


def test_compact_rows_show_main_file_age_without_expandable_details(site_db):
    dates = {"nexus_updated": "2026-11-01T12:00:00Z", "newest_main_file_upload": "2026-10-01T00:00:00Z",
             "newest_code_upload": "2026-11-02T00:00:00Z",
             "nexus_checked": "2026-11-02T00:00:00Z"}
    for mid in (1, 2, 3):
        path = site_db.root / "compat" / f"{mid}-mod.json"
        save(path, {**json.loads(path.read_text()), **dates})
    data = site.build_data(site_db)
    by_name = {m["name"]: m for m in data["mods"]}
    for name in ("Enrolled", "Scanned", "No IDs"):
        assert {k: by_name[name][k] for k in dates} == dates
    assert by_name["No IDs"]["builds"]["2.0"]["status"] == "none"
    html = site.render(data)
    for mid in (1, 2, 3):
        row = html.split(f'data-watch-id="nexus:{mid}"', 1)[1].split('</tr>', 1)[0]
        assert 'Nexus page updated' not in row and 'Nexus files checked' not in row
        assert '<time datetime="2026-10-01T00:00:00Z"' in row
        assert '<span class="age" hidden></span><span class="exact-date">2026-10-01</span>' in row
        assert row.index('class="mod-name"') < row.index('class="mark') < row.index('<time') < row.index('class="mod-author"') < row.index('class="track"')
    body = html.split('<tbody id="mods">', 1)[1].split('</tbody>', 1)[0]
    assert '<details' not in body and '<summary' not in body and 'class="panel"' not in html
    assert 'Nexus page updated:' not in html and 'Nexus files checked:' not in html
    assert 'Previous CDAL data' not in html
    heading = html.split('<thead>', 1)[1].split('</thead>', 1)[0]
    assert '>CDAL IDs</th>' not in heading and 'Last lab test' not in heading
    assert (heading.index('Mod</th>') < heading.index('>Built on CDAL</th>') < heading.index('>CDAL ID coverage</th>')
            < heading.index('>Can use CDAL for</th>') < heading.index('>Works on 2.0</th>')
            < heading.index('>Mod last updated</th>') < heading.index('>Author</th>') < heading.index('Track</th>'))
    unknown = html.split('data-watch-id="nexus:4"', 1)[1].split('</tr>', 1)[0]
    assert "Mod last updated</span>Not recorded" in unknown  # Older records need no migration.
    assert site.data_json(data) == site.data_json(site.build_data(site_db))
    assert len(site.SCRIPT.strip().splitlines()) < 220  # 220 since tap-to-read tooltips for phones


def test_every_column_has_a_filter_and_the_data_columns_sort(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    save(path, {**json.loads(path.read_text()), "author": 'B "quoted" <author>',
                "newest_main_file_upload": "2026-10-01T00:00:00Z"})
    data = site.build_data(site_db)
    html = site.render(data)

    class Markup(HTMLParser):
        def __init__(self):
            super().__init__()
            self.heads, self.rows, self.fields, self.authors, self.search = [], {}, {}, [], None

        def handle_starttag(self, tag, attrs):
            attrs = dict(attrs)
            if tag == "th":
                self.heads.append(attrs.get("data-sort"))
            elif tag == "tr" and "data-watch-id" in attrs:
                self.rows[attrs["data-watch-id"]] = attrs
            elif tag in ("input", "select") and attrs.get("id", "").startswith("f-"):
                self.fields[attrs["id"]] = (tag, attrs)
            elif tag == "option" and self.fields.get("f-author") and "f-updated" in self.fields:
                self.authors.append(attrs["value"])
            elif tag == "search":
                self.search = attrs

    markup = Markup()
    markup.feed(html)
    # Mod, both builds, last update and author sort; Track has no sort. The script adds the header buttons.
    assert markup.heads == ["name", "enrolled", "coverage", "use", "latest", "updated", "author", None]
    assert '<th scope="col" data-sort="name" title="The mod’s name, linked to its Nexus Mods page.">Mod</th>' in html and "col-sort" not in html.split("<style>")[0]
    assert markup.search["id"] == "column-filters" and "hidden" in markup.search
    assert {k: v[0] for k, v in markup.fields.items()} == {
        "f-name": "input", "f-enrolled": "select", "f-coverage": "select", "f-use": "select", "f-latest": "select",
        "f-updated": "select",
        "f-author": "input", "f-from": "input", "f-to": "input"}
    assert markup.fields["f-from"][1]["type"] == markup.fields["f-to"][1]["type"] == "date"
    for fid in markup.fields:
        assert f'<label for="{fid}">' in html  # Every filter has a visible label.
    assert sorted(markup.authors, key=str.casefold) == markup.authors
    assert set(markup.authors) == {m["author"] for m in data["mods"]} and len(markup.authors) == 2
    for value in ("within-7", "within-30", "over-30", "none", "range"):
        assert f'<option value="{value}">' in html
    for value in ("yes", "no", "ok", "partly", "broken", "warnings", "unchecked", "none", "outdated",
                  "full", "some", "nothing", "everything", "ids_pack", "pack", "hooks"):
        assert f'<option value="{value}">' in html
    scanned = markup.rows["nexus:2"]
    assert scanned["data-author"] == 'B "quoted" <author>' and scanned["data-name"] == "Scanned"
    assert scanned["data-updated"] == "2026-10-01T00:00:00Z" and markup.rows["nexus:4"]["data-updated"] == ""
    assert all(r["data-status"] in site.STATUSES and "data-previous" not in r for r in markup.rows.values())
    assert all(r["data-coverage"] in site.COVERAGE and r["data-use"] in site.USES for r in markup.rows.values())
    assert 'B &quot;quoted&quot; &lt;author&gt;' in html and '<author>' not in html
    for word in ("aria-sort", "moveBefore", "Intl.Collator", "clear-filters", "fCoverage", "key === 'coverage'", "fUse"):
        assert word in site.SCRIPT
    assert "innerHTML" not in site.SCRIPT and "fetch(" not in site.SCRIPT


def test_invalid_nexus_dates_are_not_exported_or_rendered(site_db):
    path = site_db.root / "compat" / "3-mod.json"
    save(path, {**json.loads(path.read_text()), "nexus_updated": '<script>date attack</script>',
                "newest_code_upload": "1970-01-01T00:00:00Z", "newest_main_file_upload": "1970-01-01T00:00:00Z",
                "nexus_checked": "2026-02-30"})
    data = site.build_data(site_db)
    m = next(m for m in data["mods"] if m["name"] == "No IDs")
    assert m["nexus_updated"] == m["newest_code_upload"] == m["newest_main_file_upload"] == m["nexus_checked"] == ""
    assert "date attack" not in site.data_json(data) + site.render(data)
    assert "1970-01-01" not in site.render(data)


def test_opt_outs_cover_status_rows_and_source_prose(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record["in_game"] = [{"build": "2.0", "date": "2026-11-13", "result": "Enrolled ran", "group": [1, 2]}]
    save(path, record)
    save(site_db.root / "compat-opt-out.json", {"mods": [{"nexus_id": 1}], "authors": []})
    data = site.build_data(site_db)
    assert "Enrolled" not in site.data_json(data)
    save(site_db.root / "compat-opt-out.json", {"mods": [], "authors": [{"name": " AUTHOR "}]})
    assert site.build_data(site_db)["mods"] == []


@pytest.mark.parametrize("exclusion", [{"authors": [" AUTHOR "]}, {"mods": [1]}])
def test_status_exclusions_preserve_records_and_remove_all_public_references(site_db, tmp_path, exclusion):
    for mid in (2, 3, 4):
        path = site_db.root / "compat" / f"{mid}-mod.json"
        record = json.loads(path.read_text())
        # A different displayed author stays included, even with the excluded name as uploader.
        record.update(author="Other Author", uploader="Author")
        if mid == 2:
            record["in_game"] = [{"build": "2.0", "date": "2026-11-13", "result": "Enrolled ran",
                                  "group": [1, 2]}]
        save(path, record)
    before = site.build_data(site_db)
    original = {p: p.read_bytes() for p in (site_db.root / "compat").glob("*.json")}
    save(site_db.root / "status-exclusions.json", exclusion)
    save(site_db.root / "compat-opt-out.json", {"mods": [{"nexus_id": 3}]})
    folder = tmp_path / "site"
    site.write(site_db, folder)
    data = json.loads((folder / "status.json").read_text())
    assert data["mods"] == []
    assert sum(data["summary"]["enrolled"].values()) == 0
    for name in ("index.html", "mods.html", "status.json"):
        public = (folder / name).read_text(encoding="utf-8")
        assert "Enrolled ran" not in public
        assert "Scanned" not in public and "Old" not in public
        for mid in (1, 3):
            assert f'mods/{mid}"' not in public and f"compat/{mid}-mod.md" not in public
    assert original == {p: p.read_bytes() for p in original}


def test_mods_nexus_no_longer_shows_leave_the_status_page(site_db, tmp_path):
    before_enrolled = {m["name"] for m in site.build_data(site_db)["mods"] if m["group"] == "enrolled"}
    path = next((site_db.root / "compat").glob("1-*.json"))
    record = json.loads(path.read_text())
    assert record["name"] in before_enrolled
    save(path, {**record, "nexus_status": "hidden"})
    folder = tmp_path / "site"
    site.write(site_db, folder)
    data = json.loads((folder / "status.json").read_text())
    assert {m["name"] for m in data["mods"]} == before_enrolled - {record["name"]}
    for name in ("index.html", "mods.html", "status.json"):
        text = (folder / name).read_text(encoding="utf-8")
        assert 'mods/1"' not in text
        assert "Scanned" not in text and "Old" not in text
    assert json.loads(path.read_text())["nexus_status"] == "hidden"  # the record itself stays


@pytest.mark.parametrize("exclusion", [
    {"authors": ["SomeAuthor", " SOMEAUTHOR "]}, {"mods": [9001, 9001]},
    {"authors": [""]}, {"authors": "SomeAuthor"}, {"mods": [True]}, {"mods": ["9001"]},
])
def test_status_exclusions_reject_invalid_or_duplicate_entries(site_db, exclusion):
    save(site_db.root / "status-exclusions.json", exclusion)
    with pytest.raises(ValueError, match="status-exclusions.json"):
        site.build_data(site_db)


def test_deterministic_data(site_db):
    assert site.data_json(site.build_data(site_db)).encode() == site.data_json(site.build_data(site_db)).encode()


def test_public_files_contain_only_basic_status_fields(site_db, tmp_path):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record["in_game"] = [
        {"build": "1.0", "date": "2026-11-11", "result": "private-lab-result", "reached": "world", "counts": True},
        {"build": "2.0", "date": "2026-11-12", "result": "private-module.asi at 0x12345678",
         "counts": False, "notes": "private-note", "crash_note": "private-crash", "cdal": "private-hash"}]
    record["outdated"] = {"build": "2.0", "why": "private-outdated-reason"}
    save(path, record)
    catalog_path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(catalog_path.read_text())
    catalog["mods"][0]["features"][0]["name"] = "PrivateFeatureName"
    save(catalog_path, catalog)
    original = path.read_bytes()
    folder = tmp_path / "site"
    site.write(site_db, folder)
    data = json.loads((folder / "status.json").read_text())
    row_fields = {"key", "group", "name", "author", "nexus", "builds", "supported",
                  "nexus_updated", "newest_main_file_upload", "newest_code_upload", "nexus_checked", "coverage", "lab",
                  "site_pack"}
    assert [r["name"] for r in data["mods"]] == ["Enrolled"]
    for row in data["mods"]:
        assert row["group"] == "enrolled"
        assert set(row) == row_fields
        assert row["supported"] == {"verdict": "unchecked"}
        assert row["lab"] == {"verdict": "untested"}
        assert set(row["coverage"]) <= {"level", "use", "have", "total", "missing", "features"}
        for build in row["builds"].values():
            # mod_update, replaced, adapted (a count, never ID names), bsx_unchecked, and pinned_addresses only where applicable.
            assert {"status", "ids", "features"} <= set(build) <= {
                "status", "ids", "features", "mod_update", "replaced", "adapted", "bsx_unchecked", "pinned_addresses"}
            assert isinstance(build.get("replaced", 0), int)
            assert isinstance(build.get("adapted", 0), int)
            assert set(build["ids"]) == {"found", "total"}
            assert set(build["features"]) == {"available", "total"}
    for name in ("index.html", "mods.html", "status.json"):
        public = (folder / name).read_text(encoding="utf-8")
        assert all(value not in public for value in (
            "Scanned", "Test::Direct", "Test::Second", "Test::sGlobal", "PrivateFeatureName",
            "private-lab-result", "private-module.asi", "0x12345678", "private-note",
            "private-crash", "private-hash", "private-outdated-reason", "reference/compat/"))
    mods_html = (folder / "mods.html").read_text(encoding="utf-8")
    tbody = mods_html.split('<tbody id="mods-tbody">', 1)[1].split('</tbody>', 1)[0]
    assert '<details' not in tbody and '<summary' not in tbody and 'class="panel"' not in mods_html
    assert "Other mods hooking the same functions" not in mods_html and "Last five lab runs" not in mods_html
    assert path.read_bytes() == original


def test_zero_offset_is_found(site_db):
    s = site_db.by_name()["Test::sGlobal"]
    site_db.builds[1].values[s.id].value = 0
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["ids"]["found"] == 2


def test_html_escapes_untrusted_strings_and_rejects_links(site_db, tmp_path):
    catalog_path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(catalog_path.read_text())
    catalog["mods"][0].update(
        name="<script>alert(1)</script>",
        author='a" onmouseover="alert(2)',
        nexus="https://www.nexusmods.com.evil.example/mods/1",
    )
    save(catalog_path, catalog)
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(name="<script>alert(1)</script>", author='a" onmouseover="alert(2)',
                  nexus="https://www.nexusmods.com.evil.example/mods/2")
    record["in_game"] = [{"result": "<img src=x onerror=alert(3)>", "counts": True}]
    save(path, record)
    folder = tmp_path / "site"
    site.write(site_db, folder)
    for page_name in ("index.html", "mods.html"):
        hub_html = (folder / page_name).read_text(encoding="utf-8")
        assert "&lt;script&gt;alert(1)&lt;/script&gt;" in hub_html
        assert "<script>alert" not in hub_html and "<img src=x" not in hub_html
        assert "a&quot; onmouseover=&quot;alert(2)" in hub_html
        assert "evil.example" not in hub_html
    html = site.render(site.build_data(site_db))
    assert "&lt;script&gt;alert(1)&lt;/script&gt;" in html
    assert "<script>alert" not in html and "<img src=x" not in html
    assert 'a&quot; onmouseover=&quot;alert(2)' in html
    assert "evil.example" not in html
    assert len(site.SCRIPT.splitlines()) < 220
    assert 'id="filters" hidden' in html and html.count('class="mod-row"') == 4
    assert all(emoji not in html for emoji in ("✅", "⚠", "❌", "⏸"))
    assert '<svg viewBox="0 0 20 20"' in html


@pytest.mark.parametrize("url", ["javascript:alert(1)", "http://www.nexusmods.com/", "//www.nexusmods.com/",
                                      "https://www.nexusmods.com@evil.example/", "https://www.nexusmods.com:443/",
                                      "https://www.nexusmods.com/\nattack"])
def test_nexus_link_allowlist(url):
    assert site._nexus(url) == ""


def _files(folder):
    return {p.relative_to(folder).as_posix(): p.read_bytes() for p in folder.rglob("*") if p.is_file()}


def test_output_is_exactly_the_language_files_and_deterministic(site_db, tmp_path):
    a, b = tmp_path / "a", tmp_path / "b"
    site.write(site_db, a)
    site.write(site_db, b)
    expected = {
        "index.html", "docs.html", "lua-api.html", "report-api.html", "examples.html", "game-builds.html", "mods.html",
        "requests.html", "site.css", "common.js", "docs.js", "game-builds.js", "lua-api.js", "examples.js",
        "requests.js", "status.json", "delivery.json", ".nojekyll",
    }
    assert site.output_files() == expected and set(_files(a)) == expected
    assert _files(a) == _files(b)
    before = _files(a)
    site.write(site_db, a)
    assert before == _files(a)
    # Regenerating over a legacy output folder cleans up removed files and locale directories.
    (a / "research-references.html").write_text("legacy", encoding="utf-8")
    (a / "fr").mkdir()
    (a / "fr" / "index.html").write_text("legacy", encoding="utf-8")
    site.write(site_db, a)
    assert set(_files(a)) == expected and not (a / "fr").exists()


def test_research_references_link_and_credit_do_not_reenroll_excluded_authors(site_db, tmp_path):
    mod = site_db.root / "compat" / "2-mod.json"
    record = json.loads(mod.read_text())
    record["author"] = "13Somenumbers"
    save(mod, record)
    save(site_db.root / "status-exclusions.json", {"authors": ["13Somenumbers"]})
    folder = tmp_path / "site"
    site.write(site_db, folder)
    assert not (folder / "research-references.html").exists()
    for name in ("index.html", "mods.html", "status.json"):
        text = (folder / name).read_text(encoding="utf-8")
        assert "13Somenumbers" not in text
        assert "research-references.html" not in text
    assert site.credit_data(site_db)["references"]


def test_opt_out_is_absent_from_both_files(site_db, tmp_path):
    save(site_db.root / "compat-opt-out.json", {"mods": [{"nexus_id": 1}], "authors": []})
    site.write(site_db, tmp_path / "site")
    for name in ("index.html", "status.json"):
        # The group label remains; the mod-specific page/link must not.
        text = (tmp_path / "site" / name).read_text(encoding="utf-8")
        assert "mods/1\"" not in text and "compat/1-mod.md" not in text
    save(site_db.root / "compat-opt-out.json", {"mods": [], "authors": [{"name": "Author"}]})
    site.write(site_db, tmp_path / "site")
    assert json.loads((tmp_path / "site" / "status.json").read_text())["mods"] == []
    assert '<details>' not in (tmp_path / "site" / "index.html").read_text(encoding="utf-8")


def test_uploader_opt_out_removes_matching_enrollment(site_db):
    path = site_db.root / "compat" / "1-mod.json"
    record = json.loads(path.read_text())
    record["uploader"] = "HiddenUploader"
    save(path, record)
    save(site_db.root / "compat-opt-out.json", {"authors": [{"name": "hiddenuploader"}]})
    assert "Enrolled" not in rows(site_db)
    assert "compat/1-mod.md" not in site.render(site.build_data(site_db))


def test_missing_enrolled_build_requires_regeneration(site_db):
    site_db.builds.append(sourcedb.Build("3.0", 3, 1, {}, {}))
    with pytest.raises(ValueError, match="run cdal gen first"):
        site.build_data(site_db)



def test_output_refuses_unrelated_files(site_db, tmp_path):
    folder = tmp_path / "site"
    folder.mkdir()
    (folder / "keep.txt").write_text("keep")
    with pytest.raises(ValueError, match="site output must"):
        site.write(site_db, folder)
    assert (folder / "keep.txt").read_text() == "keep"


def test_site_command(site_db, tmp_path, capsys):
    folder = tmp_path / "cli-site"
    assert cli.main(["--db", str(site_db.root), "site", "-o", str(folder)]) == 0
    out = capsys.readouterr().out
    assert "index.html" in out and "mods.html" in out and "examples.html" in out
    assert {p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()} == site.output_files()
    (folder / "keep.txt").write_text("keep")
    assert cli.main(["--db", str(site_db.root), "site", "-o", str(folder)]) == 1
    assert "site output must" in capsys.readouterr().err


def workflow_script(step="Check and publish the generated files"):
    workflow = Path(__file__).resolve().parents[2] / ".github" / "workflows" / "site.yml"
    if not workflow.is_file():   # left out of the clean repository (cdal_tools.publish.EXCLUDE)
        pytest.skip("site.yml is only in the work repository")
    text = workflow.read_text(encoding="utf-8")
    section = text.split(f"      - name: {step}\n", 1)[1].split("\n      - ", 1)[0]
    script = section.split("        shell: python\n        run: |\n", 1)[1]
    return text, "\n".join(line[10:] for line in script.splitlines())


def test_workflow_guards_and_python_syntax():
    text, script = workflow_script()
    assert "runs-on: [self-hosted, cdal, host]" in text and "ubuntu-latest" not in text
    assert "if: vars.STATUS_REPO != ''" in text
    assert "branches: [main]" in text and "workflow_dispatch:" in text
    assert "pull_request_target:" in text and "pull-requests: read" in text
    assert "github.event.pull_request.head.repo.full_name == github.repository" in text
    assert "startsWith(github.event.pull_request.head.ref, 'build/')" in text
    assert "ref: main" in text and "persist-credentials: false" in text
    assert "cron:" not in text and "NEXUS_API_KEY" not in text and "refresh_nexus_dates" not in text
    compile(script, "site.yml", "exec")
    compile(workflow_script("Build the static site")[1], "site.yml build", "exec")


def test_workflow_build_reads_all_pages_and_projects_only_version(site_db, monkeypatch):
    import io
    import urllib.error
    import urllib.request

    monkeypatch.setenv("GITHUB_REPOSITORY", "cdal-dev/CDAL-dev")
    monkeypatch.setenv("GH_TOKEN", "private-workflow-token")
    monkeypatch.setenv("PUBLIC_REPO", "cdal-dev/CDAL")
    monkeypatch.setenv("GITHUB_WORKSPACE", str(site_db.root.parent))
    pages = [[patch_pull("2.0.0.0")] * 100, [patch_pull("3.0.0.0", state="closed")]]
    requested = []
    # Patch day's status: an HTTP status code to fail with, or the file.
    status = {"value": 404}

    def read_page(request, *, timeout):
        assert request.get_header("Authorization") == "Bearer private-workflow-token"
        assert timeout == 30
        if "contents/delivery.json?ref=data-delivery" in request.full_url:
            raise urllib.error.HTTPError(request.full_url, 404, "absent", {}, None)
        if "patch-day-status" in request.full_url:
            assert request.full_url.endswith("/repos/cdal-dev/CDAL-dev/contents/patch-day.json?ref=patch-day-status")
            if isinstance(status["value"], int):
                raise urllib.error.HTTPError(request.full_url, status["value"], "status", {}, None)
            return io.BytesIO(status["value"])
        requested.append(request.full_url)
        return io.BytesIO(json.dumps(pages[len(requested) - 1]).encode())

    monkeypatch.setattr(urllib.request, "urlopen", read_page)
    exec(compile(workflow_script("Build the static site")[1], "site.yml build", "exec"), {})
    assert len(requested) == 2 and requested[0].endswith("page=1") and requested[1].endswith("page=2")
    folder = site_db.root.parent / "build" / "site"
    public = (folder / "status.json").read_text(encoding="utf-8")
    assert json.loads(public)["latest_game"] == {"version": "3.0.0.0", "cdal_update_pending": True, "patch_day": None, "repairs_in_progress": False, "delivery": "unknown"}
    assert [m["name"] for m in json.loads(public)["mods"]] == ["Enrolled"]
    assert "private" not in public and "cdal-dev/CDAL-dev" not in public
    # Patch day's status names a newer version before its pull request: only the version and state go public.
    status["value"] = json.dumps({"cdal_patch_status": 1, "exe": "3.0.0.1", "steam_build_id": "26776744",
                                  "state": "running", "detail": "private detail", "at": "2026-11-19T05:10:00Z"}).encode()
    requested.clear()
    exec(compile(workflow_script("Build the static site")[1], "site.yml build", "exec"), {})
    public = (folder / "status.json").read_text(encoding="utf-8")
    assert json.loads(public)["latest_game"] == {"version": "3.0.0.1", "cdal_update_pending": True, "patch_day": "running", "repairs_in_progress": False, "delivery": "checking"}
    assert "private" not in public and "26776744" not in public and "2026-11-19T05" not in public
    # An unreadable status is ignored.
    status["value"] = b"not json \xff"
    requested.clear()
    exec(compile(workflow_script("Build the static site")[1], "site.yml build", "exec"), {})
    assert json.loads((folder / "status.json").read_text(encoding="utf-8"))["latest_game"]["version"] == "3.0.0.0"
    before = (folder / "index.html").read_bytes()
    # Any other failure to read it stops publication, so the page never falls back to an older version.
    status["value"] = 500
    requested.clear()
    with pytest.raises(urllib.error.HTTPError):
        exec(compile(workflow_script("Build the static site")[1], "site.yml build", "exec"), {})
    assert (folder / "index.html").read_bytes() == before
    status["value"] = 404
    requested.clear()
    pages[:] = [{"message": "unavailable"}]
    with pytest.raises(SystemExit, match="nothing published"):
        exec(compile(workflow_script("Build the static site")[1], "site.yml build", "exec"), {})
    assert (folder / "index.html").read_bytes() == before


def test_nexus_refresh_uses_current_main_file_and_only_changes_dates(site_db):
    from cdal_tools import nexus
    data = site.build_data(site_db)
    before = json.loads(site.data_json(data))
    now = datetime(2026, 11, 13, 12, tzinfo=timezone.utc)
    class Client:
        def get(self, path, **kwargs):
            if path.endswith('/files.json'):
                return {"files": [{"category_name": "MAIN", "uploaded_timestamp": 1794435329},
                                  {"category_name": "OPTIONAL", "uploaded_timestamp": 1894435329}]}
            return {"updated_time": "2026-11-12T12:00:00Z", "description": "private field"}
    assert site.refresh_nexus_dates(data, Client(), now=now) == {"refreshed": 4, "cached": 0, "unavailable": 0}
    fields = {"newest_main_file_upload", "nexus_updated", "nexus_checked"}
    for old, row in zip(before["mods"], data["mods"]):
        assert ({k: v for k, v in row.items() if k not in fields and not k.startswith("_")}
                == {k: v for k, v in old.items() if k not in fields})
        assert row["newest_main_file_upload"] == "2026-11-11T22:15:29Z"
        assert row["nexus_updated"] == "2026-11-12T12:00:00Z" and row["nexus_checked"] == "2026-11-13T12:00:00Z"
    assert "private field" not in site.data_json(data)
    fresh = site.build_data(site_db)
    class Fail:
        def get(self, *args, **kwargs):
            raise nexus.NexusError("unavailable network")
    assert site.refresh_nexus_dates(fresh, Fail(), data, now=now)["cached"] == 4
    with pytest.raises(nexus.NexusError, match="unavailable network"):
        site.refresh_nexus_dates(fresh, Fail(), data, force=True, now=now)
    assert fresh["mods"][0]["nexus_checked"] == "2026-11-13T12:00:00Z"


def test_nexus_refresh_does_not_mark_unavailable_or_failed_requests_as_fresh(site_db):
    from cdal_tools import nexus
    data = site.build_data(site_db)
    data["mods"][0].update(newest_main_file_upload="2026-11-01", nexus_checked="2026-11-02")
    class Missing:
        def get(self, *args, **kwargs):
            raise nexus.NexusError("403 Mod not available: 1")
    assert site.refresh_nexus_dates(data, Missing(), force=True)["unavailable"] == 4
    class Moderated:
        def get(self, *args, **kwargs):
            raise nexus.NexusError("/v1/games/crimsondesert/mods/4093/files.json: HTTP 403 File currently not "
                                   "available. Camp Happens Enhanced (Mod ID: 4093) is under moderation")
    assert site.refresh_nexus_dates(data, Moderated(), force=True)["unavailable"] == 4
    assert data["mods"][0]["newest_main_file_upload"] == ""
    assert data["mods"][0]["nexus_checked"] == "2026-11-02"


def test_workflow_publish_change_noop_and_privacy(site_db, tmp_path, monkeypatch, capsys):
    """Execute the workflow's actual Python against a local bare Git repo; never contact GitHub."""
    from cdal_tools import publish

    def git(*args):
        p = subprocess.run(["git", *map(str, args)], capture_output=True, text=True, check=True)
        return p.stdout.strip()

    workspace = tmp_path / "workspace"
    workspace.mkdir()
    remote = tmp_path / "remote.git"
    git("init", "--bare", "--initial-branch=main", remote)
    site.write(site_db, workspace / "build" / "site")
    monkeypatch.setenv("GITHUB_WORKSPACE", str(workspace))
    monkeypatch.setenv("STATUS_REPO", "cdal-dev/status")
    monkeypatch.setenv("STATUS_REPO_TOKEN", "local-test-token")
    monkeypatch.setenv("PRIVATE_WORDS", "test-private-canary")
    monkeypatch.setattr(publish, "remote_url", lambda target: str(remote))
    _, script = workflow_script()
    exec(compile(script, "site.yml", "exec"), {})
    first = git("--git-dir", remote, "rev-parse", "main")
    assert set(git("--git-dir", remote, "ls-tree", "-r", "--name-only", "main").splitlines()) == site.output_files()
    assert git("--git-dir", remote, "log", "-1", "--format=%an <%ae>%n%s") == (
        "Ratty123 <11791151+Ratty123@users.noreply.github.com>\nStatus for 2.0")
    exec(compile(script, "site.yml", "exec"), {})
    assert git("--git-dir", remote, "rev-parse", "main") == first
    assert "Site unchanged; no commit or push" in capsys.readouterr().out
    page = workspace / "build" / "site" / "index.html"
    page.write_text(page.read_text(encoding="utf-8") + "\nchanged", encoding="utf-8")
    exec(compile(script, "site.yml", "exec"), {})
    second = git("--git-dir", remote, "rev-parse", "main")
    assert second != first
    # Every public file, translations included, passes the same privacy guard before publication.
    for name in sorted(site.output_files() - {".nojekyll", "status.json", "index.html"}):
        path = workspace / "build" / "site" / name
        kept = path.read_text(encoding="utf-8")
        path.write_text("TEST-PRIVATE-CANARY", encoding="utf-8")
        with pytest.raises(SystemExit, match="privacy check failed"):
            exec(compile(script, "site.yml", "exec"), {})
        path.write_text(kept, encoding="utf-8")
    (workspace / "build" / "site" / "stray.html").write_text("x", encoding="utf-8")
    with pytest.raises(SystemExit, match="Unexpected site output"):
        exec(compile(script, "site.yml", "exec"), {})
    (workspace / "build" / "site" / "stray.html").unlink()
    assert git("--git-dir", remote, "rev-parse", "main") == second
    assert not list((workspace / "build").glob("status-publish-*"))
    monkeypatch.setenv("PRIVATE_WORDS", "")
    with pytest.raises(SystemExit, match="non-empty PRIVATE_WORDS"):
        exec(compile(script, "site.yml", "exec"), {})


def test_patch_report_at_the_top_says_what_the_latest_update_did(site_db):
    second = next(s.id for s in site_db.symbols if s.name == "Test::Second")
    new = next(b for b in site_db.builds if b.build == "2.0")
    new.meta.update({"game_version": "2.05.00", "resolved_at": "2026-11-13",
                     "unavailable": {str(second): "changed-meaning"}})
    data = site.build_data(site_db)
    assert data["patch"]["build"] == "2.0" and data["patch"]["previous"] == "1.0"
    assert data["patch"]["ids"]["lost"] == 1 and data["patch"]["lost_why"]["changed_meaning"] == 1
    html = site.render(data)
    top = html[:html.index("<table")]
    # The report is one click away, in a closed <details> above the table.
    report = top.split('<details class="about">', 1)[1].split('</details>', 1)[0]
    assert "<summary>Latest game update and what a scan means</summary>" in report
    top = report
    assert "Latest game update: 2.05.00 (exe 2.0)" in top
    # Three cards of label-and-count rows, then what the numbers mean; each number appears once.
    assert top.count('<section class="about-card">') == 3
    for heading in ("CDAL IDs", "Works on this version", "CDAL ID coverage", "What these numbers mean"):
        assert f"<h3>{heading}</h3>" in top
    assert "<h4>Lost since exe 1.0</h4>" in top
    assert "<span>Changed meaning (mods need new IDs)</span></dt><dd>1</dd>" in top
    assert "<h4>Built on CDAL</h4>" in top and "<h4>Other mods</h4>" in top
    assert "<h4>Can use CDAL for</h4>" in top and "Mod lab" not in top
    for label in ("All IDs", "Some IDs", "No IDs yet", "Not checked yet", "Everything", "IDs + own site pack",
                  "Own site pack", "Hook manager, crash notes", "Likely works",
                  "Some parts may be broken", "Likely broken", "Unknown: no byte patterns", "Not updated"):
        assert f"<span>{label}</span></dt><dd>" in top
    assert "Enrolled:" not in top and "Scanned:" not in top and "Enrolled mods" not in top
    assert "static prediction" in top and "Update CDAL.cmd" in top
    pending = site.render(site.build_data(site_db, latest_game_version="3.0"))
    assert "Game 3.0 is out and CDAL is being updated for it." in pending


def test_references_show_credit_totals_and_records_mods(site_db, tmp_path):
    sym = site_db.root / "symbols" / "credit.json"
    save(sym, {"symbols": [
        {"id": 900, "name": "Credit::Ours", "kind": "function", "found_by": "cdal"},
        {"id": 901, "name": "Credit::Checked", "kind": "function",
         "signatures": [{"pattern": "48 8B C4", "ops": [], "source": "Some Checked Mod (byte pattern, cdal request on 2.0)"}]},
    ]})
    db = sourcedb.load(site_db.root)
    sourcedb.write_lock(db)
    db = sourcedb.load(site_db.root)
    credits_data = site.credit_data(db)
    assert credits_data["summary"]["cdal"] == 1
    assert any(c["title"] == "Some Checked Mod" for c in credits_data["references"])
    folder = tmp_path / "site"
    site.write(db, folder)
    assert not (folder / "research-references.html").exists()
    status = json.loads((folder / "status.json").read_text(encoding="utf-8"))
    assert "credits" not in status and "Credit::" not in json.dumps(status)
    # An ID a game update removed leaves credit_data's exist count on that build (#527).
    newest = max((site_db.root / "builds").glob("*.json"))
    doc = json.loads(newest.read_text())
    save(newest, {**doc, "unavailable": {**doc.get("unavailable", {}), "900": "removed"}})
    credits_after = site.credit_data(sourcedb.load(site_db.root))["summary"]
    assert credits_after["gone"] == 1 and credits_after["exist"] == credits_data["summary"]["exist"] - 1


def test_group_buttons_match_the_uses_cdal_column_and_explain_themselves(site_db):
    data = site.build_data(site_db)
    for lang in site.LANGUAGES:
        html, T = site.render(data, lang), site._Text(lang)
        for value, word in (("all", "all"), ("enrolled", "enrolled"), ("scanned", "scanned"), ("mine", "my_mods")):
            assert (f'<button type="button" data-filter="group" value="{value}" title="{T("group_tip_" + value)}"'
                    in html), (lang, value)
            assert f'value="{value}" title="{T("group_tip_" + value)}" aria-pressed' in html
            assert f'>{T(word)}</button>' in html
        assert T("enrolled") == T("col_enrolled")  # the button and the column use the same words
        # The quick status buttons keep their short names and have no tooltip.
        for value in ("problems", "unchecked", "outdated"):
            assert f'<button type="button" data-filter="status" value="{value}" aria-pressed' in html
    html = site.render(data)
    assert '>Built on CDAL</button>' in html and '>Other mods</button>' in html
    assert '>Enrolled</button>' not in html and '>Scanned</button>' not in html


def test_filter_controls_and_header_text_line_up_in_every_language():
    """A label that wraps in de, es or fr must not push its control below the others: labels sit at the top of each
    filter and every control, all the same height, at its bottom; header text sits at the bottom of its cell."""
    css = site.CSS
    assert ".column-filters { display:grid;" in css and "align-items:stretch;" in css.split(".column-filters {", 1)[1]
    assert ".column-filters>div { padding:0 6px 0 12px; min-width:0; display:flex; flex-direction:column; }" in css
    assert (".column-filters>div:not(.date-range)>input,.column-filters>div:not(.date-range)>select,.filter-actions button {\n"
            "  margin-top:auto; height:2.25rem; }") in css
    assert "vertical-align:bottom;" in css.split("\nth {", 1)[1].split("}", 1)[0]
    assert "align-items:flex-end;" in css.split(".col-sort {", 1)[1].split("}", 1)[0]
    phone = css.split("@media (max-width:699px)", 1)[1]
    assert "height:auto; min-height:40px;" in phone  # 16-pixel controls on phones keep their room
    assert "flex-direction:row;" in css.split(".column-filters>.date-range {", 1)[1].split("}", 1)[0]


def test_enrolled_column_marks_enrolled_mods_before_the_build_columns(site_db):
    html = site.render(site.build_data(site_db))
    heading = html.split('<thead>', 1)[1].split('</thead>', 1)[0]
    assert heading.index('Mod</th>') < heading.index('>Built on CDAL</th>') < heading.index('>Works on 2.0</th>')
    for group, status, label, word in (("enrolled", "ok", "Built on CDAL (enrolled)", "yes"),
                                       ("scanned", "none", "Not built on CDAL", "no")):
        row = html.split(f'<tr data-group="{group}"', 1)[1].split('</tr>', 1)[0]
        cell = row.split('>Built on CDAL</span>', 1)[1]
        # The mark and a visible Yes or No: the dash alone was easy to miss.
        assert cell.startswith(f'<span class="built {word}"><span class="mark {status}" title="{label}" role="img" '
                               f'aria-label="{label}">')
        assert cell.split('</svg></span>', 1)[1].startswith(f'{word.capitalize()}</span>')
        assert row.index('class="mod-name"') < row.index(f'class="mark {status}"') < row.index('Works on 2.0')
    legend = html.split('Understanding the results', 1)[1]
    assert '<strong>Built on CDAL (enrolled)</strong>' in legend and '<strong>Not built on CDAL</strong>' in legend
    for word in ("fEnrolled", "key === 'enrolled'"):
        assert word in site.SCRIPT


class _WordsAboveTable(HTMLParser):
    """The words a visitor reads before the table: not scripts or styles, not the column-filter panel (behind its
    toggle), and of a closed <details> only its summary."""
    VOID = {"meta", "input", "br", "img", "link", "hr", "source", "col", "wbr"}

    def __init__(self):
        super().__init__()
        self.stack, self.words, self.done = [], [], False

    def handle_starttag(self, tag, attrs):
        self.done = self.done or tag == "table"
        if tag in self.VOID:
            return
        a = dict(attrs)
        self.stack.append((tag, tag in ("script", "style", "title") or a.get("id") == "column-filters"
                           or (tag == "details" and "open" not in a)))

    def handle_endtag(self, tag):
        while self.stack and self.stack.pop()[0] != tag:
            pass

    def handle_data(self, data):
        if self.done:
            return
        for i, (tag, hidden) in enumerate(self.stack):
            if hidden and not (tag == "details" and any(t == "summary" for t, _ in self.stack[i + 1:])):
                return
        self.words += data.split()


def test_at_most_120_words_above_the_table_and_details_start_closed(site_db):
    site_db.builds[1].meta["game_version"] = "2.05.00"
    for pending, state in ((None, None), ("3.0", None), ("3.0", "finished")):
        patch_day = {"version": pending, "state": state} if state else None
        html = site.render(site.build_data(site_db, latest_game_version=pending, patch_day=patch_day))
        words = _WordsAboveTable()
        words.feed(html)
        assert len(words.words) <= 125, " ".join(words.words)  # 120 + BSX Lua API tab
        assert '<details open' not in html
        assert html.count('<details') == 2  # the patch report and what a scan means; the legend under the table
        top = html[:html.index("<table")]
        assert 'Latest game version:' in top and 'IDs with addresses: 10 of 16' in top
        assert 'Mod authors: questions, enrollment and opt-outs are on <a' in top
        legend = html[html.index("</table>"):]
        assert '<details class="legend"><summary>Understanding the results</summary>' in legend


# ---------------------------------------------------------------- Supported by CDAL

def run(build="2.0", date="2026-11-17", started="2026-11-17T10:00:00", result="kept running: 30 s in the world (save loaded)",
        **extra):
    return {"build": build, "date": date, "started": started, "reached": "world", "result": result,
            "cdal": "0.7.6 e31226fff666", "group": [2, 7, 8], "with": "Private Mod A, Private Mod B",
            "notes": "private-note C:\\Users\\someone\\mods", "counts": True, **extra}


@pytest.mark.parametrize("runs,expected", [
    ([], "untested"),
    ([run()], "ran"),
    ([run(build="1.0")], "untested"),  # older builds never count
    ([run(counts=False)], "untested"),  # a comparison run doesn't decide
    ([run(cdal="")], "untested"),  # no CDAL version recorded
    ([run(notes="without cdal.dll")], "untested"),  # cdal.dll set aside
    ([run(result="crashed: 0xc0000005 in private.asi")], "problem"),
    ([run(result="Hung: the game stopped")], "problem"),  # Test-Failed matches case-insensitively
    # A failure of the lab itself says nothing about the mod: an older run on the build decides, or none does.
    ([run(), run(date="2026-11-18", result="the run failed: Cannot find C:\\lab\\x")], "ran"),
    ([run(result="crashed: x"), run(date="2026-11-18", result="The run failed: Steam didn't start")], "problem"),
    ([run(result="the run failed: Cannot find C:\\lab\\x")], "untested"),
    ([run(result="the lab failed: FastLoad not loaded")], "untested"),
    ([run(result="the game stopped responding in the world")], "problem"),
    ([run(result="the collector wrote nothing")], "problem"),
    ([run(result="never reached the world")], "problem"),
    ([run(result="closed by: private.asi")], "problem"),
    ([run(result="the game closed by itself")], "problem"),
    ([run(froze=True)], "problem"),
    ([run(reached="menu", result="kept running: 30 s in the main menu")], "problem"),  # menu only
    ([{k: v for k, v in run().items() if k != "counts"}], "ran"),  # a missing counts counts
    # The newest counted run on the newest build decides: by date, then start time, whatever the list order.
    ([run(date="2026-11-18", result="crashed: x"), run()], "problem"),
    ([run(result="crashed: x"), run(date="2026-11-18")], "ran"),
    ([run(started="2026-11-17T11:00:00"), run(result="crashed: x", started="2026-11-17T09:00:00")], "ran"),
    ([run(), run(date="2026-11-18", result="crashed: x", counts=False)], "ran"),
    ([run(), run(build="1.0", date="2026-11-18", result="crashed: x")], "ran"),
    ([run(build="1.0"), run(build="?", date="2026-11-18")], "untested"),
])
def test_lab_verdict_is_the_newest_counted_run_on_the_newest_build(runs, expected):
    assert site.in_game_summary(runs, "2.0", 2)["verdict"] == expected


def test_lab_summary_fields_and_company():
    assert site.in_game_summary(None, "2.0") == {"verdict": "untested"}
    assert site.in_game_summary([run()], "2.0", 2) == {
        "verdict": "ran", "cdal": "0.7.6", "build": "2.0", "date": "2026-11-17", "alone": False, "others": 2}
    alone = site.in_game_summary([run(group=[2], **{"with": "Crimson FastLoad (installed, cfdf17ec0ab6)"})], "2.0", 2)
    assert alone["alone"] is True and alone["others"] == 0
    no_group = {k: v for k, v in run().items() if k != "group"}
    assert site.in_game_summary([no_group], "2.0", 2)["others"] is None
    assert site.in_game_summary([{**no_group, "with": ""}], "2.0", 2)["alone"] is True


def lab_data(site_db, runs_by_mod, addresses=None):
    for mid, runs in runs_by_mod.items():
        path = site_db.root / "compat" / f"{mid}-mod.json"
        extra = {"addresses": addresses[mid]} if addresses and mid in addresses else {}
        save(path, {**json.loads(path.read_text()), "in_game": runs, **extra})
    return site.build_data(site_db)


RAN = site.in_game_summary([run()], "2.0", 2)
PROBLEM = site.in_game_summary([run(result="crashed: x")], "2.0", 2)


@pytest.mark.parametrize("lab,addresses,ids,expected", [
    (RAN, {"total": 9, "with_id": 9}, {"found": 3, "total": 3}, "supported"),
    (RAN, {"total": 9, "with_id": 7}, {"found": 3, "total": 3}, "partly"),  # some address has no ID
    (RAN, {"total": 9, "with_id": 9}, {"found": 2, "total": 3}, "partly"),  # some ID has no address on the build
    (RAN, {"total": 9, "with_id": 0}, {"found": 0, "total": 0}, "unsupported"),  # no address has an ID yet
    (RAN, {"total": 9, "with_id": 0}, {"found": 1, "total": 2}, "unsupported"),  # 0 of N, whatever the IDs say
    (RAN, {"total": 1, "with_id": 0}, {"found": 0, "total": 0}, "unsupported"),
    (RAN, {"total": 9, "with_id": 1}, {"found": 0, "total": 0}, "partly"),  # one address of nine is enough for partly
    (RAN, {"total": 9, "with_id": 9}, {"found": 0, "total": 0}, "partly"),  # nothing to match the IDs to
    (RAN, {"total": 0, "with_id": 0}, {"found": 0, "total": 0}, "runs"),  # uses no game address CDAL could provide
    (RAN, None, None, "runs"),  # a record without counts
    (RAN, {"total": 3, "with_id": 5}, {"found": 3, "total": 3}, "runs"),  # broken counts are no coverage
    (PROBLEM, {"total": 9, "with_id": 9}, {"found": 3, "total": 3}, "problem"),  # full coverage doesn't help
    (PROBLEM, {"total": 9, "with_id": 0}, {"found": 0, "total": 0}, "problem"),
    ({"verdict": "untested"}, {"total": 9, "with_id": 0}, {"found": 0, "total": 0}, "unchecked"),
    ({"verdict": "untested"}, {"total": 9, "with_id": 9}, {"found": 3, "total": 3}, "unchecked"),
    ({"verdict": "untested"}, {"total": 0, "with_id": 0}, None, "unchecked"),
])
def test_supported_verdicts(lab, addresses, ids, expected):
    assert site.supported_summary(lab, addresses, ids)["verdict"] == expected


def test_supported_summary_fields():
    assert site.supported_summary({"verdict": "untested"}, {"total": 1, "with_id": 1}, None) == {"verdict": "unchecked"}
    tested = {"cdal": "0.7.6", "build": "2.0", "date": "2026-11-17", "alone": False, "others": 2}
    assert site.supported_summary(PROBLEM, {"total": 9, "with_id": 9}, {"found": 3, "total": 3}) == {
        "verdict": "problem", **tested}
    assert site.supported_summary(RAN, {"total": 9, "with_id": 7}, {"found": 2, "total": 3}) == {
        "verdict": "partly", **tested, "addresses": {"total": 9, "with_id": 7}, "ids": {"total": 3, "found": 2}}


def test_coverage_use_and_lab_columns_tooltips_status_json_and_counts(site_db, tmp_path):
    before = site.build_data(site_db)
    data = lab_data(site_db, {1: [run(group=[1], result="crashed: private.asi at 0x7ff612345678")], 2: [run()],
                              3: [run()], 4: [run(group=[4])]},
                    {1: {"total": 2, "with_id": 2}, 2: {"total": 9, "with_id": 7}, 3: {"total": 0, "with_id": 0},
                     4: {"total": 1, "with_id": 1}})
    by_name = {m["name"]: m for m in data["mods"]}
    # Old: its one ID has an address on 2.0; Scanned: 7 of 9 addresses, 2 of 3 IDs; Enrolled: 1 of 2 features.
    assert {n: (m["coverage"]["level"], m["coverage"]["use"]) for n, m in by_name.items()} == {
        "Enrolled": ("some", "ids_pack"), "Scanned": ("some", "ids_pack"), "No IDs": ("nothing", "unknown"),
        "Old": ("full", "everything")}
    assert {n: m["lab"]["verdict"] for n, m in by_name.items()} == {
        "Enrolled": "problem", "Scanned": "ran", "No IDs": "ran", "Old": "ran"}
    # How a start went never moves Works on: these runs recorded no places, so every status stays.
    assert data["summary"] == before["summary"]
    assert [m["builds"] for m in data["mods"]] == [m["builds"] for m in before["mods"]]
    folder = tmp_path / "site"
    site.write_data(data, folder)
    status_text = (folder / "status.json").read_text(encoding="utf-8")
    status = {m["name"]: m for m in json.loads(status_text)["mods"]}
    tested = {"cdal": "0.7.6", "build": "2.0", "date": "2026-11-17", "alone": True}
    assert set(status) == {"Enrolled"}
    assert status["Enrolled"]["lab"] == {"verdict": "problem", **tested}
    assert status["Enrolled"]["supported"] == {"verdict": "problem", **tested}
    assert "in_game" not in json.dumps(status) and "others" not in json.dumps(status)
    html = site.render(data)
    for public in (html, status_text, (folder / "index.html").read_text(encoding="utf-8"),
                   (folder / "mods.html").read_text(encoding="utf-8")):
        for private in ("Private Mod", "private-note", "someone", "e31226fff666", "private.asi", "0x7ff6",
                        "crashed:", "kept running:", "save loaded"):
            assert private not in public, private

    def row(mid):
        return html.split(f'data-watch-id="nexus:{mid}"', 1)[1].split('</tr>', 1)[0]

    could = "It isn’t built on CDAL: this shows what CDAL could give it, not what it uses today."
    r = row(2)
    assert 'data-coverage="some"' in r and 'data-use="ids_pack"' in r
    assert ('<span class="cov some" title="CDAL has IDs for 7 of the 9 game addresses this mod uses. 1 of its CDAL '
            f'IDs has no address on 2.0 yet. {could}">') in r
    assert '<span style="width:78%"></span>' in r and '<span class="cov-text">7 of 9</span>' in r
    # The ID without an address shows under the count, not only in the tooltip (no hover on phones).
    assert '<span class="cov-text">7 of 9</span><span class="cov-missing">1 ID not in CDAL’s data yet</span>' in r
    assert '<span class="column-label" title="How many of the game addresses' in r  # tap the label on phones
    assert '>IDs + own site pack</span>' in r
    r = row(4)
    assert '<span class="cov-all">All IDs</span>' in r and '>Everything</span>' in r
    r = row(3)
    assert '<span class="cov-text">Not checked yet</span>' in r and '>Not known yet</span>' in r
    r = row(1)
    assert '<span class="lab">' not in html  # no lab mark after any name
    assert could not in r  # built on CDAL: what it gets today
    # The build warning (data-problem) still comes from the build status alone.
    old_row = site.render(before).split('data-watch-id="nexus:1"', 1)[1].split('</tr>', 1)[0]
    assert r.split('data-problem="', 1)[1][:4] == old_row.split('data-problem="', 1)[1][:4]
    legend = html.split('Understanding the results', 1)[1]
    for words in ("<dt>All IDs</dt>", "<dt>Not checked yet</dt>", "<dt>Uses game data</dt>", "<dt>IDs + own site pack</dt>",
                  "finds addresses another way", could):
        assert words in legend, words
    about = html.split('<details class="about">', 1)[1].split('</details>', 1)[0]
    assert "<h3>CDAL ID coverage</h3>" in about and "Mod lab" not in about and "Ran in game" not in html
    assert "Supported by CDAL" not in html


def test_no_lab_run_on_the_newest_build_shows_no_lab_mark(site_db):
    data = lab_data(site_db, {1: [run(build="1.0")], 2: [run(counts=False)]},
                    {1: {"total": 2, "with_id": 2}, 2: {"total": 9, "with_id": 9}})
    html = site.render(data)
    for mid in (1, 2):
        assert '<span class="lab">' not in html.split(f'data-watch-id="nexus:{mid}"', 1)[1].split('</tr>', 1)[0]


def test_new_columns_filter_and_sort_in_every_language(site_db):
    data = lab_data(site_db, {2: [run()]})
    for lang in site.LANGUAGES:
        html = site.render(data, lang)
        heading = html.split('<thead>', 1)[1].split('</thead>', 1)[0]
        T = site._Text(lang)
        assert (heading.index(f'data-sort="enrolled" title="{T("th_enrolled")}">{T("col_enrolled")}')
                < heading.index(f'data-sort="coverage" title="{T("th_coverage")}">{T("col_coverage")}')
                < heading.index(f'data-sort="use" title="{T("th_use")}">{T("col_use")}')
                < heading.index('data-sort="latest"'))
        assert html.count('<th scope="col"') == 8 and heading.count(' title="') == 8
        assert '<dl class="column-key">' in html and f'<dd>{T("th_check")}</dd>' in html
        assert f'<label for="f-coverage">{T("f_coverage")}</label>' in html
        assert f'<label for="f-use">{T("f_use")}</label>' in html
        for level in site.COVERAGE:
            assert f'<option value="{level}">{T("cov_opt_" + level)}</option>' in html
        for use in site.USES:
            assert f'<option value="{use}">{T("use_" + use)}</option>' in html
    assert "const uses = { everything: 0, ids_pack: 1, pack: 2, hooks: 3, unknown: 4 };" in site.SCRIPT
    assert "key === 'coverage' ? y.cov - x.cov" in site.SCRIPT


@pytest.mark.parametrize("runs,addresses,level,opt_in", [
    ([], {"total": 4, "with_id": 0}, "none", False),  # no IDs yet: CDAL can still help, so it shows
    ([run(build="1.0")], {"total": 4, "with_id": 0}, "none", False),
    ([run()], {"total": 4, "with_id": 0}, "none", False),
    ([run()], {"total": 0, "with_id": 0}, "nothing", False),  # not checked yet: stays in sight until a review
    ([run(result="crashed: x")], {"total": 0, "with_id": 0}, "nothing", False),
    ([run(ids=["Test::Direct"], other_hooks=0)], {"total": 1, "with_id": 1}, "full", False),  # Likely works by data
])
def test_only_mods_without_game_code_are_behind_the_checkbox(site_db, runs, addresses, level, opt_in):
    data = lab_data(site_db, {3: runs}, {3: addresses})
    html = site.render(data)
    row = html.split('data-watch-id="nexus:3"', 1)[1].split('</tr>', 1)[0]
    assert f'data-coverage="{level}"' in row and f'data-opt-in="{str(opt_in).lower()}"' in row
    # The checkbox and its count cover only mods a review says use no game code or data (none here; see
    # test_code_review_splits_no_game_addresses).
    assert f'Show mods without game code ({int(opt_in)})' in html
    assert html.count('data-opt-in="true"') == int(opt_in)
    assert "row.dataset.optIn !== 'true'" in site.SCRIPT and "hasIds" not in site.SCRIPT


@pytest.mark.parametrize("with_text,name,expected", [
    ("Private Mod A, Crimson FastLoad (installed, 437b00ff534e)", "Crimson FastLoad", True),
    ("crimson fastload (the maintainer's build, cfdf17ec0ab6)", "Crimson FastLoad", True),  # ignores case
    ("Crimson FastLoad", "Crimson FastLoad", True),
    ("Crimson FastLoad Plus (installed, 1)", "Crimson FastLoad", False),  # a whole item, not a prefix
    ("Old Times, Bold", "Old", False),
    ("Some Mode (a, b), Old", "Old", True),
    ("", "Old", False), ("Old", "", False), (None, "Old", False),
])
def test_a_mod_named_in_a_runs_with_list(with_text, name, expected):
    assert site._named_in(with_text, name) is expected


def companion(**extra):
    """A run of mod 2's batch that also loaded mod "Old" (4) as a companion, like Crimson FastLoad."""
    return run(**{"with": "Private Mod A, Old (installed, 437b00ff534e)", **extra})


def test_older_builds_show_only_how_many_ids_have_an_address(site_db):
    """IDs found later were not looked up on older builds, so only the newest builds' counts stand against a total."""
    data = site.build_data(site_db)
    builds = data["game_builds"]["builds"]
    assert len(builds) == site.OF_TOTAL_BUILDS and "were not looked up on them" not in site.render_builds(data)
    builds.append({**builds[-1], "build": "0.9", "ids": {"found": 7, "total": 16, "gone": 1, "held": 0}})
    page = site.render_builds(data)
    assert "were not looked up on them" in page
    for b in builds:
        cell = page.split(f"<code>{b['build']}</code>", 1)[1].split("</tr>", 1)[0].rsplit('<td class="num">', 1)[1]
        assert cell.startswith(str(b["ids"]["found"]))
        assert (f"/ {b['ids']['total']}" in cell) is (b["build"] != "0.9"), (b["build"], cell)


def test_a_companion_run_gives_no_places(site_db):
    """PF-060: the places in a run belong to the run's own mod, not to a mod its `with` names."""
    path = site_db.root / "compat" / "4-mod.json"
    record = {k: v for k, v in json.loads(path.read_text()).items() if k != "outdated"}
    save(path, {**record, "ids": [], "pattern_counts": {"total": 0, "not_found": 0}})
    for owner, check in ((2, "no_patterns"), (4, "same_places")):  # as a companion, and as its own run
        data = lab_data(site_db, {2: [], 4: [], owner: [companion(ids=["Test::Direct"], other_hooks=0)]},
                        {4: {"total": 0, "with_id": 0}})
        row = {m["name"]: m for m in data["mods"]}["Old"]["builds"]["2.0"]
        assert (row["check"] == "same_places") is (check == "same_places"), (owner, row)


def test_a_mod_loaded_in_every_start_counts_as_tested(site_db):
    data = lab_data(site_db, {2: [companion()], 4: []}, {4: {"total": 1, "with_id": 1}})
    old = {m["name"]: m for m in data["mods"]}["Old"]["supported"]
    # Old is in no group, but named in the run's `with`: tested, with every member of the group as company.
    assert old == {"verdict": "supported", "cdal": "0.7.6", "build": "2.0", "date": "2026-11-17", "alone": False,
                   "others": 3, "addresses": {"total": 1, "with_id": 1}, "ids": {"total": 1, "found": 1}}
    html = site.render(data)
    row = html.split('data-watch-id="nexus:4"', 1)[1].split('</tr>', 1)[0]
    assert '<span class="lab">' not in row  # no lab mark after the name
    for private in ("Private Mod A", "437b00ff534e", "installed"):
        assert private not in row and private not in site.data_json(data)
    # A one-mod run that records no group still had that mod in it: the companion wasn't alone.
    lone = {k: v for k, v in companion(**{"with": "Old (installed, 437b00ff534e)"}).items() if k != "group"}
    data = lab_data(site_db, {2: [lone], 4: []})
    assert {m["name"]: m for m in data["mods"]}["Old"]["supported"]["others"] == 1
    # The newest run that names it decides, own or as a companion.
    data = lab_data(site_db, {2: [companion(date="2026-11-18", result="crashed: x")], 4: [run(group=[4])]})
    assert {m["name"]: m for m in data["mods"]}["Old"]["supported"]["verdict"] == "problem"
    # Older builds, lab failures and runs no copy counts don't count for a companion either.
    for r in (companion(build="1.0"), companion(result="the lab failed: FastLoad not loaded"), companion(counts=False)):
        data = lab_data(site_db, {2: [r], 4: []})
        assert {m["name"]: m for m in data["mods"]}["Old"]["supported"] == {"verdict": "unchecked"}


def test_a_group_member_never_counts_as_a_companion(site_db):
    # Mod 4's copy of a crash names Scanned (2) in `with`, but Scanned is a member and its own copy doesn't count.
    crash = dict(result="crashed: x", group=[2, 4])
    data = lab_data(site_db, {4: [run(**crash, **{"with": "Scanned"})], 2: [run(**crash, counts=False)]})
    assert {m["name"]: m for m in data["mods"]}["Scanned"]["supported"] == {"verdict": "unchecked"}


def test_enrolled_mods_coverage_counts_their_features(site_db):
    path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(path.read_text())
    data = lab_data(site_db, {2: [run(**{"with": "Enrolled"})]}, {1: {"total": 9, "with_id": 0}})
    enrolled = data["mods"][0]["coverage"]
    # 2.0 lost Test::Second, so one of its two features misses an ID; its addresses don't count.
    assert enrolled == {"level": "some", "use": "ids_pack", "have": 1, "total": 2, "missing": 0, "features": True}
    row = site.render(data).split('<tr data-group="enrolled"', 1)[1].split('</tr>', 1)[0]
    assert '<span class="cov some" title="1 of its 2 features have all their CDAL IDs on 2.0.">' in row
    assert '<span class="lab">' not in row
    catalog["mods"][0]["builds"]["2.0"].update(status="ok", off=[])
    save(path, catalog)
    data = site.build_data(site_db)
    assert data["mods"][0]["coverage"]["level"] == "full" and data["mods"][0]["coverage"]["use"] == "everything"
    assert '<span class="cov-all">All IDs</span>' in site.render(data).split('<tr data-group="enrolled"', 1)[1]


def test_mods_a_game_update_broke_say_whether_cdal_has_what_they_lost(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(pattern_counts={"total": 4, "not_found": 1},
                  lost_patterns={"build": "2.0", "unknown": 0, "patterns": [{"last": "1.0", "ids": ["Test::Direct"]}]})
    save(path, record)
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["update"] == {"verdict": "fixable", "lost": 1, "fixable": 1, "no_address": 0, "no_id": 0, "misplaced": 0}
    assert data["patch"]["rescue"] == {"fixable": 1, "needs_ids": 0, "other": 0}
    html = site.render(data)
    assert 'data-rescue="fixable"' in html and '>CDAL could fix</span>' in html
    assert 'value="rescue-fixable"' in html and "<h4>Broken by game updates</h4>" in html
    assert "1 of its byte patterns stopped finding" in html
    assert json.loads(site.data_json(data))["patch"]["rescue"]["fixable"] == 1
    # Test::Second has no address on 2.0, and the third place has no CDAL ID at all.
    record["lost_patterns"]["patterns"] += [{"last": "1.0", "ids": ["Test::Second"]}, {"last": "1.0", "ids": []}]
    save(path, record)
    scanned = rows(site_db)["Scanned"]
    assert scanned["update"] == {"verdict": "needs_ids", "lost": 3, "fixable": 1, "no_address": 1, "no_id": 1, "misplaced": 0}
    html = site.render(site.build_data(site_db))
    assert ("For 1 of them, CDAL has an address on this version. For 1 of them, CDAL has an ID but no address on "
            "this version yet. For 1 of them, CDAL has no ID yet.") in html
    record["lost_patterns"]["build"] = "1.0"  # A comparison for another build says nothing about this one.
    save(path, record)
    assert "update" not in rows(site_db)["Scanned"]


def test_a_pattern_that_now_finds_another_place_than_its_cdal_id_counts_as_cdal_could_fix(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    moved = {"pattern": 1, "last": "1.0", "ids": ["Test::Direct"]}
    record.update(pattern_counts={"total": 4, "not_found": 0},
                  misplaced_patterns={"build": "2.0", "patterns": [moved]})
    save(path, record)
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["update"] == {"verdict": "fixable", "lost": 0, "fixable": 0, "no_address": 0, "no_id": 0,
                                 "misplaced": 1}
    assert data["patch"]["rescue"] == {"fixable": 1, "needs_ids": 0, "other": 0}
    html = site.render(data)
    chip = html.split('<span class="rescue fixable" title="', 1)[1].split('"', 1)[0]
    assert chip == ("After a game update, 1 of the places it looks for in the game’s code now matches a different "
                    "spot, so it may misbehave until its author updates it. Mods that ask CDAL for their addresses "
                    "aren’t affected. Checked from the mod’s files, not by playing.")
    # The player's tooltip and status.json name no IDs, functions or addresses.
    assert not any(x in chip for x in ("Test::", "0x", "Direct"))
    assert "Test::Direct" not in json.dumps(scanned)
    # With a lost pattern CDAL has no ID for, Needs new IDs still wins; the tooltip counts both.
    record["lost_patterns"] = {"build": "2.0", "unknown": 0, "patterns": [{"last": "1.0", "ids": []}]}
    save(path, record)
    data = site.build_data(site_db)
    assert rows(site_db)["Scanned"]["update"] == {"verdict": "needs_ids", "lost": 1, "fixable": 0, "no_address": 0,
                                                  "no_id": 1, "misplaced": 1}
    assert "For 1 of them, CDAL has no ID yet. After a game update, 1 of the places" in site.render(data)
    del record["lost_patterns"]
    # An ID with no address on the newest build can't say where the pattern should be: not CDAL could fix.
    record["misplaced_patterns"]["patterns"][0]["ids"] = ["Test::Second"]
    save(path, record)
    assert "update" not in rows(site_db)["Scanned"]
    # A record written for another build than the newest published one counts for nothing.
    record["misplaced_patterns"] = {"build": "1.0", "patterns": [moved]}
    save(path, record)
    assert "update" not in rows(site_db)["Scanned"]


def test_every_site_locale_has_the_misplaced_pattern_tooltip():
    folder = Path(site.__file__).parent / "site_locales"
    assert not i18n.problems(folder)
    for lang in i18n.languages(folder):
        texts = i18n.texts(i18n.read(folder / f"{lang}.json"))
        assert texts["rescue_tip_misplaced_one"] and "{n}" in texts["rescue_tip_misplaced"], lang
        assert not any(x in texts[k] for k in ("rescue_tip_misplaced_one", "rescue_tip_misplaced")
                       for x in ("0x", "::")), lang


def test_a_mod_that_broke_in_game_with_every_pattern_found_has_another_cause(site_db):
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    run = {"date": "2026-11-01", "started": "2026-11-01T10:00:00", "cdal": "0.7.6", "group": [2], "counts": True}
    record["in_game"] = [run | {"build": "1.0", "reached": "world", "result": "kept running: 30 s in the world"},
                         run | {"build": "2.0", "date": "2026-11-02", "result": "crashed: in the game"}]
    save(path, record)
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["update"] == {"verdict": "other", "patterns": True, "before": "1.0"}
    assert data["patch"]["rescue"]["other"] == 1
    html = site.render(data)
    assert 'data-rescue="other"' in html and "the cause is something CDAL IDs don’t cover" in html
    record["pattern_counts"]["not_found"] = 1  # A miss with no older scan to compare: the cause is unknown.
    save(path, record)
    assert "update" not in rows(site_db)["Scanned"]
    record["in_game"][0]["result"] = "crashed: before"  # It never ran: not broken by the update.
    record["pattern_counts"]["not_found"] = 0
    save(path, record)
    assert "update" not in rows(site_db)["Scanned"]


def test_coverage_counts_addresses_whose_id_changed_meaning_and_has_a_successor_apart(site_db):
    """An address whose ID changed meaning on the newest build, while the ID that took over has an address there,
    doesn't wait for a CDAL update: CDAL can give the mod the new ID, so it counts as covered, with a line that says
    the mod has to switch."""
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text(encoding="utf-8"))
    newest = next(b for b in site_db.builds if b.build == "2.0")
    by_name = {s.name: s for s in site_db.symbols}
    names = ("Test::Direct", "Test::Second", "Test::sGlobal")
    missing = next(n for n in names if by_name[n].id not in newest.values)
    kept = [n for n in names if n != missing]
    record["addresses"] = {"total": 5, "with_id": 4, "groups": [
        {"ids": [missing], "n": 2}, {"ids": [kept[0]], "n": 1}, {"ids": [kept[1]], "n": 1}]}
    save(path, record)
    # Changed meaning without a named successor: still waiting.
    newest.meta["unavailable"] = {str(by_name[missing].id): "changed-meaning"}
    cov = rows(site_db)["Scanned"]["coverage"]
    assert (cov["have"], cov["waiting"], "changed" in cov) == (2, 2, False)
    # Its description names the ID that took over, which has an address: no longer waiting.
    new = by_name[kept[0]]
    by_name[missing].description += f" From 2.0 on, use {new.name} ({new.id})."
    data = site.build_data(site_db)
    cov = next(m for m in data["mods"] if m["name"] == "Scanned")["coverage"]
    # CDAL can give those two through the new ID, so they count as covered; the note says the mod has to switch.
    assert cov == {"level": "some", "use": "ids_pack", "have": 4, "total": 5, "missing": 1, "waiting": 0,
                   "changed": 2}
    row = site.render(data).split('data-watch-id="nexus:2"', 1)[1].split('</tr>', 1)[0]
    assert '<span class="cov-missing">2 moved to a new CDAL ID</span>' in row
    assert "waiting for a CDAL update</span>" not in row
    assert "2 of them are places the game changed in this version" in row
    # A name that doesn't match the number is not a successor.
    by_name[missing].description = by_name[missing].description.replace(new.name, "Test::Other")
    assert "changed" not in rows(site_db)["Scanned"]["coverage"]


def test_tooltips_open_on_tap_for_phones_without_injecting_html():
    """Phones have no hover: a tap on anything in a row with a title shows that title, as text only."""
    assert "event.target.closest('[title]')" in site.SCRIPT and "pop.textContent = target.title" in site.SCRIPT
    assert "innerHTML" not in site.SCRIPT and ".tip-pop" in site.CSS


def test_coverage_counts_what_cdal_can_give_on_the_build_when_the_record_has_address_groups(site_db):
    """With addresses.groups, the count is the addresses whose IDs have an address on the newest build, and a line
    says how many more wait for a CDAL update. Without groups (older records) it stays addresses with an ID."""
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text(encoding="utf-8"))
    before = rows(site_db)["Scanned"]["coverage"]
    assert before == {"level": "some", "use": "ids_pack", "have": 3, "total": 4, "missing": 1}
    newest = next(b for b in site_db.builds if b.build == "2.0")
    by_name = {s.name: s for s in site_db.symbols}
    missing = next(n for n in ("Test::Direct", "Test::Second", "Test::sGlobal") if by_name[n].id not in newest.values)
    kept = [n for n in ("Test::Direct", "Test::Second", "Test::sGlobal") if n != missing]
    # Two addresses wait on the missing ID; one address has the missing and a kept ID, so it counts as ready.
    record["addresses"] = {"total": 5, "with_id": 4, "groups": [
        {"ids": [missing], "n": 2}, {"ids": [kept[0]], "n": 1}, {"ids": sorted([kept[1], missing]), "n": 1}]}
    save(path, record)
    data = site.build_data(site_db)
    cov = next(m for m in data["mods"] if m["name"] == "Scanned")["coverage"]
    assert cov == {"level": "some", "use": "ids_pack", "have": 2, "total": 5, "missing": 1, "waiting": 2}
    html = site.render(data)
    row = html.split('data-watch-id="nexus:2"', 1)[1].split('</tr>', 1)[0]
    assert ('<span class="cov-text">2 of 5</span><span class="cov-missing">2 waiting for a CDAL update</span>'
            in row)
    assert 'title="On 2.0, CDAL can give 2 of the 5 game addresses this mod uses. 2 more have a CDAL ID' in row
    # Every address ready: All IDs and Everything, with no line.
    record["addresses"] = {"total": 1, "with_id": 1, "groups": [{"ids": [kept[0]], "n": 1}]}
    save(path, record)
    cov = rows(site_db)["Scanned"]["coverage"]
    assert (cov["level"], cov["use"], cov["have"], cov["waiting"]) == ("full", "everything", 1, 0)
    # Groups that don't add up to with_id are ignored, and validate refuses them.
    record["addresses"] = {"total": 4, "with_id": 3, "groups": [{"ids": [kept[0]], "n": 1}]}
    save(path, record)
    assert "waiting" not in rows(site_db)["Scanned"]["coverage"]
    from cdal_tools import compat
    assert any("addresses.groups" in e for e in compat.validate(site_db))


def test_excluded_authors_are_left_out_and_never_named(site_db, tmp_path):
    """Authors excluded by request ("scrub") never get a row, and no page or status.json names them."""
    mod = site_db.root / "compat" / "2-mod.json"
    record = json.loads(mod.read_text())
    record["author"] = "GoneAuthor"
    save(mod, record)
    save(site_db.root / "compat-opt-out.json",
         {"cdal_compat_opt_out": 1, "mods": [], "authors": [{"name": "GoneAuthor", "asked": "2026-11-19", "scrub": True},
                                                            {"name": "OnlyPagesAuthor", "asked": "2026-11-19"}]})
    folder = tmp_path / "site"
    data = site.write(site_db, folder)
    assert "excluded_authors" not in data
    assert all(m.get("author") != "GoneAuthor" for m in data["mods"])
    for f in folder.rglob("*"):
        if f.is_file() and f.suffix in {".html", ".json", ".js"}:
            text = f.read_text(encoding="utf-8")
            assert "GoneAuthor" not in text and "OnlyPagesAuthor" not in text, f.name
            assert "excluded-authors" not in text and "Excluded Authors" not in text, f.name


def test_game_builds_tab_lists_every_build_and_every_id_address(site_db, tmp_path):
    """The Game builds tab: one row per build, newest first, and every live ID's address on each build in the
    shared game-builds.js; status.json keeps only the per-build summaries."""
    data = site.build_data(site_db)
    gb = data["game_builds"]
    live = sorted(s.id for s in site_db.symbols if not s.retired)
    assert [i[0] for i in gb["ids"]] == live
    assert [b["build"] for b in gb["builds"]] == [b.build for b in sorted(site_db.builds, key=lambda b: -b.pe_timestamp)]
    for b in gb["builds"]:
        src = next(x for x in site_db.builds if x.build == b["build"])
        ads = sourcedb.adapters_of(src)
        assert len(b["values"]) == len(live)
        for (sid, _, _), (value, status) in zip(gb["ids"], b["values"]):
            if sid in src.values:
                assert int(value, 16) == src.values[sid].value and status in ("found", "verified")
            elif sid in ads:
                assert value is None and status == "adapted"
            else:
                assert value is None and status in sourcedb.MISSING_REASONS
    summary = json.loads(site.data_json(data))["game_builds"]
    assert [b["build"] for b in summary] == [b["build"] for b in gb["builds"]]
    assert all("values" not in b for b in summary)
    out = tmp_path / "site"
    site.write_data(data, out)
    js = (out / "game-builds.js").read_text(encoding="utf-8")
    assert js.startswith("window.CDAL_GAME_BUILDS=") and "</" not in js
    page = (out / "game-builds.html").read_text(encoding="utf-8")
    index = (out / "index.html").read_text(encoding="utf-8")
    assert '<nav class="tabs"' in page and '<nav class="tabs"' in index
    assert 'src="game-builds.js?v=' in page
    assert 'href="site.css?v=' in index and 'src="common.js?v=' in index
    assert 'href="game-builds.html"' in index and 'href="index.html"' in page and 'href="mods.html"' in index
    older = max(0, len(gb["builds"]) - 5)
    assert page.count('class="extra-build"') == older and ('id="toggle-builds"' in page) == bool(older)
    assert 'id="id-search"' in page and 'id="export-csv"' in page and 'id="export-json"' in page
    for html in (page, index):
        assert "research-references.html" not in html


def test_lua_api_page_and_js(site_db, tmp_path):
    """The BSX Lua API tab renders searchable documentation from bsx.lua."""
    out = tmp_path / "site"
    site.write(site_db, out)
    js = (out / "lua-api.js").read_text(encoding="utf-8")
    assert js.startswith("window.CDAL_LUA_API=") and "</" not in js
    assert "\u2014" not in js
    for sym in ("bsx.draw.text", "game.camera.world_to_screen", "game.hooks.add",
                "game.tweaks.set_item", "bsx.ui.mcm", "zone_changed", '"aliases"'):
        assert sym in js
    types_src = (Path(__file__).resolve().parents[2] / "bsx" / "lua" / "types" / "bsx.lua").read_text(encoding="utf-8")
    if "function game.vfx.sockets(" in types_src:
        assert "game.vfx.sockets" in js
    page = (out / "lua-api.html").read_text(encoding="utf-8")
    index = (out / "index.html").read_text(encoding="utf-8")
    assert '<nav class="tabs"' in page and 'src="lua-api.js?v=' in page
    assert 'href="lua-api.html"' in index
    assert 'id="api-search"' in page and 'id="ns-list"' in page and 'data-akind="functions"' in page
    assert "game.vfx" in page and "research-references.html" not in page


def test_hub_pages_examples_copy_and_no_em_dashes(site_db, tmp_path):
    """Every Hub page and JS file avoids draft/promotional wording, em-dashes, and third-party scanned mods."""
    out = tmp_path / "site"
    site.write(site_db, out, latest_game_version="3.0")
    banned = ("Local Preview", "Everything You Can Build", "Zero-Code", "CURATED",
              "Step-by-step copy-ready", "100% Author Opt-In", "\u2014", "&" "mdash;")
    for name in ("index.html", "docs.html", "lua-api.html", "report-api.html", "examples.html", "game-builds.html",
                 "mods.html", "requests.html", "site.css", "common.js", "docs.js", "lua-api.js", "requests.js",
                 "status.json"):
        text = (out / name).read_text(encoding="utf-8")
        for phrase in banned:
            assert phrase not in text, f"{phrase!r} found in {name}"
    docs_js = (out / "docs.js").read_text(encoding="utf-8")
    assert docs_js.startswith("window.CDAL_DOCS=") and "</" not in docs_js
    ex_js = (out / "examples.js").read_text(encoding="utf-8")
    for phrase in ("Local Preview", "Everything You Can Build", "CURATED", "Step-by-step copy-ready", "\u2014", "&" "mdash;"):
        assert phrase not in ex_js, f"{phrase!r} found in examples.js"
    assert ex_js.startswith("window.CDAL_EXAMPLES=") and "</" not in ex_js
    assert "recipe_spellcraft_enchants" in ex_js and "recipe_resume_anywhere" in ex_js
    index_html = (out / "index.html").read_text(encoding="utf-8")
    mods_html = (out / "mods.html").read_text(encoding="utf-8")
    assert 'id="pending-update"' in index_html and "3.0" in index_html
    assert "examples.html#recipe_spellcraft_enchants" in index_html
    assert "Scanned" not in index_html and "Scanned" not in mods_html


def test_mods_page_explains_enrollment_prerequisites(site_db, tmp_path):
    """mods.html names CDAL Studio / CDAL SDK / Python prerequisites, links submission forms, and uses valid CLI flags."""
    out = tmp_path / "site"
    site.write(site_db, out)
    mods_html = (out / "mods.html").read_text(encoding="utf-8")
    for expected in (
        "CDAL Studio",
        "CDAL-SDK-&lt;version&gt;.zip",
        "Python 3.10+",
        "tools\\cdal-studio.exe enroll",
        'id="enroll-mod"',
        'href="#enroll-mod"',
        'id="mods-search"',
        'id="mods-tbody"',
        'id="mods-more"',
        site_hub.RELEASES_URL,
        site_hub.ENROLL_FORM_URL,
        site_hub.ENROLL_GUIDE_URL,
        site.DISCORD_URL,
    ):
        assert expected in mods_html, f"{expected!r} missing from mods.html"
    assert "cdal-studio enroll --source" not in mods_html


def test_code_review_splits_no_game_addresses(site_db):
    """PF-053: a mod with no game address found shows what reading its code showed (db/compat-code-reviews.json):
    "Uses game code" (not seen yet), "Uses game data" or "No game code" (the only rows behind the checkbox), with how
    in the hover; a newer file upload drops the review."""
    from cdal_tools import compat
    path = site_db.root / "compat" / "2-mod.json"
    save(path, {**json.loads(path.read_text()), "pattern_counts": {"total": 0, "not_found": 0},
                "addresses": {"total": 0, "with_id": 0}, "newest_code_upload": "2026-11-10T08:00:00Z"})
    review = {"nexus_id": 2, "mod": "Scanned", "file_uploaded": "2026-11-10T08:00:00Z", "uses_game_code": True,
              "how": "fixed", "checked": "2026-11-22", "evidence": "Its hook setup adds fixed offsets to the exe base."}
    reviews = site_db.root / compat.CODE_REVIEWS
    save(reviews, {"reviews": [review]})
    assert compat._validate_code_reviews(site_db) == []
    cov = rows(site_db)["Scanned"]["coverage"]
    assert (cov["level"], cov["use"], cov["how"], cov["checked"]) == ("unseen", "unknown", "fixed", "2026-11-22")
    html = site.render(site.build_data(site_db))
    row = html[html.rindex('<tr ', 0, html.index('data-watch-id="nexus:2"')):]
    row = row[:row.index('</tr>')]
    assert 'data-coverage="unseen"' in row and '<span class="cov-text">Uses game code</span>' in row
    assert ("reading its code on 2026-11-22 showed that it uses the game’s code: its file holds fixed game "
            "addresses for one game version.") in row
    assert '<option value="unseen">Uses game code, not seen yet</option>' in html
    save(reviews, {"reviews": [{**review, "uses_game_code": False, "how": "system_only"}]})
    cov = rows(site_db)["Scanned"]["coverage"]
    assert (cov["level"], cov["use"]) == ("nocode", "hooks")
    page = next(v for v in compat.generated(site_db, site_db.root.parent / "docs").values()
                if v.startswith("# Scanned"))
    assert "showed that it doesn't use the game's code: it hooks only Windows, DirectX or input functions." in page
    # No game code: Likely works, and only that row is behind Show mods without game code.
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert scanned["builds"]["2.0"]["status"] == "ok" and scanned["builds"]["2.0"]["check"] == "no_code"
    html = site.render(data)
    row = html[html.rindex('<tr ', 0, html.index('data-watch-id="nexus:2"')):]
    assert 'data-opt-in="true"' in row[:row.index('</tr>')] and html.count('data-opt-in="true"') == 1
    assert 'Show mods without game code (1)' in html
    # Game values in memory: their place can move in an update, so it shows, as Uses game data, Works on unknown.
    save(reviews, {"reviews": [{**review, "uses_game_code": False, "how": "memory_data"}]})
    data = site.build_data(site_db)
    scanned = next(m for m in data["mods"] if m["name"] == "Scanned")
    assert (scanned["coverage"]["level"], scanned["coverage"]["use"]) == ("data", "unknown")
    assert scanned["builds"]["2.0"]["status"] == "nopatterns"
    html = site.render(data)
    row = html[html.rindex('<tr ', 0, html.index('data-watch-id="nexus:2"')):]
    row = row[:row.index('</tr>')]
    assert 'data-opt-in="false"' in row and '<span class="cov-text">Uses game data</span>' in row
    assert "it uses the game’s data, not its code." in row
    page = next(v for v in compat.generated(site_db, site_db.root.parent / "docs").values()
                if v.startswith("# Scanned"))
    assert "Where those values sit can change in a game update." in page
    # A newer upload: the review no longer describes the file, so the page goes back to what the data says.
    save(path, {**json.loads(path.read_text()), "newest_code_upload": "2026-11-21T08:00:00Z"})
    assert rows(site_db)["Scanned"]["coverage"]["level"] == "unrun"
    # A found address wins over a review.
    save(path, {**json.loads(path.read_text()), "newest_code_upload": "2026-11-10T08:00:00Z",
                "addresses": {"total": 2, "with_id": 0}})
    assert rows(site_db)["Scanned"]["coverage"]["level"] == "none"
    bad = [{**review, "how": "magic"}, {**review, "uses_game_code": False},
           {**review, "nexus_id": 3, "evidence": "Calls exe base plus 0x1A2B3C."},
           {**review, "nexus_id": 4, "file_uploaded": "last week", "checked": "2026/11/22"}]
    save(reviews, {"reviews": bad})
    errors = compat._validate_code_reviews(site_db)
    assert any("how must be one of" in e for e in errors)
    assert any("has another review" in e for e in errors)
    assert any('how "fixed" is for uses_game_code true' in e for e in errors)
    assert any("must not hold an address" in e for e in errors)
    assert any("file_uploaded must be" in e for e in errors) and any("checked must be" in e for e in errors)


def test_mod_that_searches_for_places_cdal_has_is_likely_works(site_db):
    """A mod with no byte pattern to check whose every place has a CDAL ID with an address on the build, but that
    wasn't seen using them there, is Likely works only when a review says it finds its places itself."""
    from cdal_tools import compat
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(pattern_counts={"total": 0, "not_found": 0}, newest_code_upload="2026-11-10T08:00:00Z",
                  addresses={"total": 1, "with_id": 1, "groups": [{"ids": ["Test::Direct"], "n": 1}]})
    record.pop("in_game", None)
    save(path, record)
    reviews = site_db.root / compat.CODE_REVIEWS
    review = {"nexus_id": 2, "mod": "Scanned", "file_uploaded": "2026-11-10T08:00:00Z", "uses_game_code": True,
              "how": "runtime", "checked": "2026-11-22", "evidence": "It builds its search patterns while running."}
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["status"] == "nopatterns"  # no review: unknown
    save(reviews, {"reviews": [review]})
    st = rows(site_db)["Scanned"]["builds"]["2.0"]
    assert (st["status"], st["check"], st["places"]) == ("ok", "searches", 1)
    html = site.render(site.build_data(site_db))
    assert "the one place in the game it uses has a CDAL ID with an address on 2.0" in html
    # Fixed addresses point at the old places after an update: stays unknown.
    save(reviews, {"reviews": [{**review, "how": "fixed"}]})
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["status"] == "nopatterns"
    # A place whose ID has no address on the build: stays unknown.
    save(reviews, {"reviews": [review]})
    save(path, {**record, "addresses": {"total": 2, "with_id": 2,
                                        "groups": [{"ids": ["Test::Direct"], "n": 1}, {"ids": ["Test::Missing"], "n": 1}]}})
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["status"] == "nopatterns"


def test_reviewed_places_decide_works_on(site_db, tmp_path):
    """compat.places_on: the counts two readings of a mod's code agreed on, on the builds they name; a mod that
    refuses other builds is not updated there. Its private addresses are matched on their own build only (PF-056)."""
    from types import SimpleNamespace as NS
    from cdal_tools import compat
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(pattern_counts={"total": 0, "not_found": 0}, newest_code_upload="2026-11-10T08:00:00Z",
                  addresses={"total": 0, "with_id": 0, "groups": []})
    record.pop("in_game", None)
    save(path, record)
    review = {"nexus_id": 2, "mod": "Scanned", "file_uploaded": "2026-11-10T08:00:00Z", "uses_game_code": True,
              "how": "fixed", "checked": "2026-11-23", "evidence": "It compares the exe's timestamp."}

    def said(builds, only=False):
        review["places"] = {"builds": builds, "only": only}
        save(site_db.root / compat.CODE_REVIEWS, {"reviews": [review]})
        return rows(site_db)["Scanned"]["builds"]["2.0"], [e for e in compat.validate(site_db) if "places" in e]

    st, errors = said({"2.0": {"found": 3, "missing": 0}})
    assert (st["status"], st["check"], st["places"]) == ("ok", "reviewed", 3) and not errors
    assert "all 3 of them are there" in site.render(site.build_data(site_db))
    assert said({"2.0": {"found": 1, "missing": 2}})[0]["status"] == "partly"
    st, _ = said({"2.0": {"found": 0, "missing": 2}})
    assert (st["status"], st["outdated"]) == ("outdated", "places")
    st, _ = said({"1.0": {"found": 2, "missing": 0}}, only=True)
    assert (st["status"], st["outdated"], st["outdated_for"]) == ("outdated", "only", "1.0")
    assert "the newest being 1.0" in site.render(site.build_data(site_db))
    assert said({"1.0": {"found": 2, "missing": 0}})[0]["check"] != "reviewed"  # not followed on 2.0: no answer
    # A reading that followed the places wins over the inference that a searching mod finds them again.
    review["how"] = "patterns"
    save(path, {**record, "addresses": {"total": 1, "with_id": 1, "groups": [{"ids": ["Test::Direct"], "n": 1}]}})
    assert said({"1.0": {"found": 1, "missing": 0}})[0]["check"] == "searches"
    assert said({"2.0": {"found": 1, "missing": 2}})[0]["status"] == "partly"
    # ... and over a pattern scan that found none of its patterns, on the build it was followed on (PF-062).
    save(path, {**record, "scan_build": "2.0", "pattern_counts": {"total": 2, "not_found": 2}})
    assert said({"1.0": {"found": 2, "missing": 0}})[0]["check"] != "reviewed"
    st, _ = said({"2.0": {"found": 2, "missing": 0}})
    assert (st["status"], st["check"], st["places"]) == ("ok", "reviewed", 2) and "outdated" not in st
    save(path, {**record, "scan_build": "2.0", "pattern_counts": {"total": 2, "not_found": 1}})
    assert said({"2.0": {"found": 2, "missing": 0}})[0]["check"] != "reviewed"
    save(path, {**record, "scan_build": "2.0", "pattern_counts": {"total": 3, "not_found": 2}})
    assert said({"2.0": {"found": 2, "missing": 0}})[0]["check"] == "reviewed"
    # ... and over a scan without complete counts.
    save(path, {k: v for k, v in record.items() if k != "pattern_counts"} | {"scan_build": "2.0"})
    assert said({"1.0": {"found": 2, "missing": 0}})[0]["status"] == "unchecked"
    assert said({"2.0": {"found": 2, "missing": 0}})[0]["status"] == "ok"
    save(path, record)
    review["how"] = "fixed"
    assert said({"2.0": {"found": 0, "missing": 0}})[1] and said({"9.9": {"found": 1, "missing": 0}})[1]
    # The addresses: those of the newest build the review lists, for the same file only.
    folder = tmp_path / "reviews" / "places"
    folder.mkdir(parents=True)
    db = NS(builds=[NS(build="1.0"), NS(build="2.0")])
    review["places"] = {"builds": {"1.0": {"found": 1, "missing": 0}, "2.0": {"found": 1, "missing": 0}}, "only": False}
    save(folder / "2.json", {"file_uploaded": review["file_uploaded"], "builds": {"1.0": ["0x10"], "2.0": ["0x20"]}})
    got = compat.reviewed_sites(tmp_path, 2, review, db)
    assert [(s["rva"], s["build"]) for s in got] == [("0x20", "2.0")]
    assert compat.reviewed_sites(tmp_path, 2, {**review, "file_uploaded": "2026-11-11T08:00:00Z"}, db) == []
    sym = [NS(id=1, name="T::Old", kind="function", retired=False), NS(id=2, name="T::New", kind="function", retired=False)]
    val = lambda i, x: {i: NS(value=x)}  # noqa: E731
    real = NS(root=None, symbols=sym, builds=[NS(build="1.0", values=val(1, 0x10)), NS(build="2.0", values=val(2, 0x10))])
    doc = {"nexus_id": 2, "scan": {"build": "2.0"}, "sites": [{"rva": "0x10", "build": "1.0", "ids": []}]}
    assert [h["name"] for h in compat.refresh_ids(doc, real)["sites"][0]["ids"]] == ["T::Old"]


def test_a_number_the_decompiler_scaled_is_no_place_of_the_mod():
    """compat.scaled_rvas (PF-067): the mod's file holds 0x2EB3680; a reading of base + 0xBACDA0 on an int pointer
    is not a place, and a number the file holds, or one it holds in no form, is left alone."""
    from cdal_tools import compat
    blob = bytes(4) + (0x2EB3680).to_bytes(4, "little") + (0x40123450).to_bytes(4, "little") + bytes(4)
    assert compat.scaled_rvas(blob, [0xBACDA0]) == {0xBACDA0: 0x2EB3680}
    assert compat.scaled_rvas(blob, [0x2EB3680, 0x123450, 0x5B26F70]) == {}


def test_pinned_fixed_addresses_count_only_when_they_cluster_on_one_version(site_db):
    """compat.pinned_sites: a reviewed fixed-address mod's 32-bit numbers count as its places only when they are
    version-specific CDAL addresses that cluster on one build; chance matches spread over builds don't."""
    from types import SimpleNamespace as NS
    from cdal_tools import compat
    sym = [NS(id=i, name=f"T::F{i}", kind="function", retired=False) for i in range(1, 9)]
    v = lambda x: NS(value=x)  # noqa: E731
    old = NS(build="1.0", values={i: v(0x1000 + 0x10 * i) for i in range(1, 9)})
    new = NS(build="2.0", values={i: v(0x9000 + 0x10 * i) for i in range(1, 9)})
    db = NS(symbols=sym, builds=[old, new])
    four = lambda xs: b"".join(x.to_bytes(4, "little") for x in xs)  # noqa: E731
    five = [0x1010, 0x1020, 0x1030, 0x1040, 0x1050]
    got = compat.pinned_sites(b"\x01" + four(five), db)  # unaligned too
    assert got["build"] == "1.0" and [s["ids"][0]["name"] for s in got["sites"]] == [f"T::F{i}" for i in range(1, 6)]
    assert compat.pinned_sites(four(five[:4]), db) is None  # too few: 4 is what chance gave ordinary DLLs
    assert compat.pinned_sites(four(five + [0x9010, 0x9020]), db) is None  # two versions: a table
    assert compat.pinned_sites(four(five) + bytes(500_001), db) is None  # too few for its size
    # A place that is the same on both builds says nothing about the version.
    same = NS(build="2.0", values={**new.values, 1: v(0x1010), 2: v(0x1020), 3: v(0x1030)})
    assert compat.pinned_sites(four(five), NS(symbols=sym, builds=[old, same])) is None
    # A random file the size of a DLL never pins against CDAL's real data.
    import random
    from cdal_tools import sourcedb
    real = sourcedb.load(Path(__file__).resolve().parents[2] / "db")
    for seed in range(3):
        assert compat.pinned_sites(random.Random(seed).randbytes(500_000), real) is None
    # On the site: pinned to the shown build is Likely works; pinned to an older one stays unknown.
    path = site_db.root / "compat" / "2-mod.json"
    record = json.loads(path.read_text())
    record.update(pattern_counts={"total": 0, "not_found": 0}, newest_code_upload="2026-11-10T08:00:00Z",
                  addresses={"total": 1, "with_id": 1, "groups": [{"ids": ["Test::Direct"], "n": 1}]},
                  pinned={"build": "2.0", "places": 1})
    record.pop("in_game", None)
    save(path, record)
    save(site_db.root / compat.CODE_REVIEWS, {"reviews": [{
        "nexus_id": 2, "mod": "Scanned", "file_uploaded": "2026-11-10T08:00:00Z", "uses_game_code": True,
        "how": "fixed", "checked": "2026-11-22", "evidence": "Its hook setup adds fixed offsets to the exe base."}]})
    st = rows(site_db)["Scanned"]["builds"]["2.0"]
    assert (st["status"], st["check"], st["places"]) == ("ok", "pinned", 1)
    assert "its file holds a fixed address for 2.0, and it is the address of a CDAL ID on 2.0" in site.render(
        site.build_data(site_db))
    assert not any("'pinned'" in e for e in compat.validate(site_db))
    save(path, {**record, "pinned": {"build": "1.0", "places": 1}})
    assert rows(site_db)["Scanned"]["builds"]["2.0"]["status"] == "nopatterns"
    save(path, {**record, "pinned": {"build": "9.9", "places": 0}})
    assert any("'pinned' must be" in e for e in compat.validate(site_db))


# --- Patch Day v2.1: Wave 1 live, Wave 2 repairs still in progress --------------------------------------------

def repair_pull(build, *, state="open", repository="cdal-dev/CDAL-dev", base="main", ref=None):
    return {"state": state, "number": 556, "title": "private title", "html_url": "private URL",
            "head": {"ref": ref or "repair/" + build, "repo": {"full_name": repository}},
            "base": {"ref": base, "repo": {"full_name": "cdal-dev/CDAL-dev"}}}


def test_repair_in_progress_is_a_plain_boolean_for_the_published_build_only():
    repo = "cdal-dev/CDAL-dev"
    assert site.repair_in_progress([repair_pull("1.0.0.3840")], repo, "1.0.0.3840") is True
    for pull in (repair_pull("1.0.0.3840", state="closed"), repair_pull("1.0.0.3732"),
                 repair_pull("1.0.0.3840", repository="outside/fork"), repair_pull("1.0.0.3840", base="other"),
                 repair_pull("1.0.0.3840", ref="build/1.0.0.3840"), repair_pull("1.0.0.3840", ref="repair/1.0.0.3840/x")):
        assert site.repair_in_progress([pull], repo, "1.0.0.3840") is False, pull
    removed = repair_pull("1.0.0.3840")
    removed["head"]["repo"] = None
    assert site.repair_in_progress([removed], repo, "1.0.0.3840") is False
    assert site.repair_in_progress([repair_pull("x")], repo, "x") is False  # never a non-numeric build


def test_patch_day_status_projects_repairs_open_as_a_boolean_only():
    doc = {"cdal_patch_status": 1, "exe": "1.0.0.3840", "state": "finished", "detail": "private detail",
           "repairs_open": True, "quarantined": 1344, "tier0": 117, "tier1": 600}
    assert site.patch_day_status(doc) == {"version": "1.0.0.3840", "state": "finished", "repairs_open": True}
    assert site.patch_day_status({**doc, "repairs_open": "yes"})["repairs_open"] is False


def test_wave1_progress_projects_strictly_filters_enrolled_and_renders_on_hub(site_db, tmp_path):
    doc = {
        "cdal_patch_status": 1, "exe": "3.0.0.0", "state": "failed",
        "detail": "private error C:\\secret\\path",
        "progress": {
            "stage": "analyzed", "resolved": 5098, "total": 5207, "quarantined": 109,
            "error": "private must drop",
            "mods": {
                "enrolled": "partly",
                "scanned": "broken",           # third-party scanned mod: must be filtered out
                "unlisted-private": "broken",  # unknown key: must be filtered out
                "BAD KEY": "ok",               # invalid key: must be dropped
                "other-bad": "invalid-state",  # invalid status: must be dropped
            },
        },
    }
    projected = site.patch_day_status(doc)
    assert projected == {
        "version": "3.0.0.0", "state": "failed", "repairs_open": False,
        "progress": {
            "stage": "analyzed", "resolved": 5098, "total": 5207, "quarantined": 109,
            "mods": {"enrolled": "partly", "scanned": "broken", "unlisted-private": "broken"},
        },
    }
    # Invalid progress payloads are silently dropped while keeping version/state.
    for bad in ({"stage": "error", "resolved": 1, "total": 2, "quarantined": 0},
                {"stage": "initial", "resolved": True, "total": 2, "quarantined": 0},
                {"stage": "initial", "resolved": -1, "total": 2, "quarantined": 0}):
        assert "progress" not in site.patch_day_status({**doc, "progress": bad})
    out = tmp_path / "hub"
    data = site.write(site_db, out, patch_day=projected)
    assert data["latest_game"]["progress"] == {
        "stage": "analyzed", "resolved": 5098, "total": 5207, "quarantined": 109,
        "mods": {"enrolled": "partly"},
    }
    for name in ("index.html", "mods.html"):
        html = (out / name).read_text(encoding="utf-8")
        assert "Updating Now" in html
        assert "5,098" in html and "5,207" in html
        assert "109" in html and "quarantined and being repaired" in html
        assert "<strong>0</strong> working &middot; <strong>1</strong> partial &middot; <strong>0</strong> broken" in html
        assert "mod-chip" not in html and "progress-mods" not in html
        assert "private" not in html and "unlisted-private" not in html and "Download status unknown" not in html
        assert "\u2014" not in html
    assert "See enrolled mods preview" in (out / "index.html").read_text(encoding="utf-8")
    mods_html = (out / "mods.html").read_text(encoding="utf-8")
    assert "Preview 3.0.0.0" in mods_html and "Partial" in mods_html and "See enrolled mods preview" not in mods_html
    # Initial-stage scan wording renders cleanly before quarantine counts exist.
    init_html = site_hub._pending_notice({
        "version": "3.0.0.0", "cdal_update_pending": True, "patch_day": "running",
        "progress": {"stage": "initial", "resolved": 5166, "total": 5207, "quarantined": 0, "mods": {"enrolled": "ok"}},
    })
    assert "Initial Wave 1 scan" in init_html and "5,166" in init_html and "41" in init_html and "<strong>1</strong> working" in init_html


def _quarantine(db, sid="5", reason="no signature matches on this build"):
    b = next(x for x in db.builds if x.build == "2.0")
    b.meta["quarantined"] = {sid: reason}
    return b


def test_the_repairs_banner_shows_after_wave_1_and_clears_when_repairs_are_done(site_db, monkeypatch):
    clean = site.build_data(site_db)
    assert clean["latest_game"]["repairs_in_progress"] is False
    assert clean["patch"]["repairs_open"] is False and clean["patch"]["under_review"] == 0
    html = site.render(clean)
    assert "repairs still in progress" not in html and "repairs-in-progress" not in site_hub._pending_notice(
        clean["latest_game"], clean["patch"])
    # an ID still under review on the published build
    _quarantine(site_db)
    data = site.build_data(site_db)
    assert data["latest_game"]["repairs_in_progress"] is True and data["latest_game"]["cdal_update_pending"] is False
    assert data["patch"]["under_review"] == 1
    assert data["patch"]["tier0_under_review"] == 1 and data["patch"]["background_under_review"] == 0
    html = site.render(data)
    assert "Initial data for 2.0 is live, repairs still in progress" in html
    assert "IDs are ready (run Update CDAL.cmd to install them). 1 IDs that BSX and enrolled mods use are still being checked" in html
    hub = site_hub._pending_notice(data["latest_game"], data["patch"])
    assert 'id="repairs-in-progress"' in hub and "1 IDs that BSX and enrolled mods use are still being checked" in hub
    assert "\u2014" not in html and "\u2014" not in hub
    # a changed-meaning or held reason is decided, not under review
    for reason in ("changed meaning on 2.0: the adapter is gone", "held until BSX reads the entry size"):
        _quarantine(site_db, reason=reason)
        done = site.build_data(site_db)
        assert done["patch"]["under_review"] == 0 and done["latest_game"]["repairs_in_progress"] is False
    # no ID left to check, but the repair pull request is open: the fallback text, without "0 IDs"
    data = site.build_data(site_db, repairs_open=True)
    assert data["latest_game"]["repairs_in_progress"] is True and data["patch"]["repairs_open"] is True
    html = site.render(data)
    assert "Follow-up repairs are still rolling out" in html and "0 IDs" not in html
    assert "0 IDs" not in site_hub._pending_notice(data["latest_game"], data["patch"])
    # stale patch-day repairs_open does not keep the banner up once under_review == 0 and no repair PR is open
    stale = site.build_data(site_db, patch_day={"version": "2.0", "state": "finished", "repairs_open": True})
    assert stale["latest_game"]["repairs_in_progress"] is False and stale["patch"]["repairs_open"] is False
    # patch day's status for the published build sets repairs_open while quarantined IDs remain under review
    from cdal_tools import repair

    _quarantine(site_db)
    monkeypatch.setattr(repair, "tier0_names", lambda db: set())
    data = site.build_data(site_db, patch_day={"version": "2.0", "state": "finished", "repairs_open": True})
    assert data["latest_game"]["repairs_in_progress"] is True and data["patch"]["repairs_open"] is True
    data = site.build_data(site_db, patch_day={"version": "1.0", "state": "finished", "repairs_open": True})
    assert data["latest_game"]["repairs_in_progress"] is False and data["patch"]["repairs_open"] is False
    assert "private" not in site.data_json(site.build_data(site_db, repairs_open=True))


def test_the_banner_follows_tier_0_and_an_open_repair_pull_request_not_the_background_count(site_db, monkeypatch):
    from cdal_tools import repair

    _quarantine(site_db)
    # Tier 0 under review: banner on, with the Tier 0 count; the patch carries both integers and no names.
    data = site.build_data(site_db)
    assert data["patch"]["tier0_under_review"] == 1 and data["patch"]["background_under_review"] == 0
    assert data["latest_game"]["repairs_in_progress"] is True
    assert "Second" not in site.data_json(data)
    # Only background IDs under review and no repair pull request: the banner is hidden, the counts stay exact.
    monkeypatch.setattr(repair, "tier0_names", lambda db: set())
    data = site.build_data(site_db)
    assert data["patch"]["under_review"] == 1
    assert data["patch"]["tier0_under_review"] == 0 and data["patch"]["background_under_review"] == 1
    assert data["latest_game"]["repairs_in_progress"] is False
    html = site.render(data)
    assert "repairs still in progress" not in html and "repairs-note" not in html
    assert "repairs-in-progress" not in site_hub._pending_notice(data["latest_game"], data["patch"])
    assert "Quarantined (under review)" in html and ">1<" in html.replace(" ", "")
    # An open repair pull request with Tier 0 done: banner on, without a count.
    data = site.build_data(site_db, repairs_open=True)
    assert data["latest_game"]["repairs_in_progress"] is True and data["patch"]["tier0_under_review"] == 0
    html = site.render(data)
    assert "Follow-up repairs are still rolling out" in html and "0 IDs" not in html
    assert data["patch"]["background_under_review"] == 1
    # A pending update still wins over both.
    data = site.build_data(site_db, latest_game_version="3.0", repairs_open=True)
    assert data["latest_game"]["repairs_in_progress"] is False


def test_background_ids_under_review_get_a_quiet_line_not_the_banner(site_db, monkeypatch):
    from cdal_tools import repair

    clean = site.build_data(site_db)
    assert "background-note" not in site.render(clean)
    assert "background-repairs" not in site_hub._pending_notice(clean["latest_game"], clean["patch"])
    _quarantine(site_db)
    monkeypatch.setattr(repair, "tier0_names", lambda db: set())
    data = site.build_data(site_db)
    assert data["latest_game"]["repairs_in_progress"] is False and data["patch"]["background_under_review"] == 1
    html = site.render(data)
    assert "repairs-note" not in html
    assert '<p class="muted background-note">1 more IDs are still being checked in the background.' in html
    hub = site_hub._pending_notice(data["latest_game"], data["patch"])
    assert 'id="background-repairs"' in hub and "repairs-in-progress" not in hub and "badge" not in hub
    assert "1 more IDs are still being checked in the background" in hub and "\u2014" not in html + hub
    for lang in site.LANGUAGES:
        assert "background-note" in site.render(data, lang), lang
    # with the banner on (an open repair pull request), the quiet line still gives the background count
    data = site.build_data(site_db, repairs_open=True)
    hub = site_hub._pending_notice(data["latest_game"], data["patch"])
    assert 'id="repairs-in-progress"' in hub and 'id="background-repairs"' in hub
    assert "repairs-note" in site.render(data) and "background-note" in site.render(data)
    # a pending update shows only its own banner
    data = site.build_data(site_db, latest_game_version="3.0")
    assert "background-note" not in site.render(data)
    assert "background-repairs" not in site_hub._pending_notice(data["latest_game"], data["patch"])


def test_a_pending_update_keeps_its_banner_and_hides_the_repairs_one(site_db):
    _quarantine(site_db)
    data = site.build_data(site_db, latest_game_version="3.0", repairs_open=True)
    assert data["latest_game"]["cdal_update_pending"] is True and data["latest_game"]["repairs_in_progress"] is False
    html = site.render(data)
    assert "CDAL update in progress" in html and "repairs still in progress" not in html
    hub = site_hub._pending_notice(data["latest_game"], data["patch"])
    assert "Update Pending" in hub and "repairs-in-progress" not in hub


def test_the_repairs_banner_renders_in_every_language(site_db):
    _quarantine(site_db)
    data = site.build_data(site_db)
    for lang in site.LANGUAGES:
        html = site.render(data, lang)
        assert "repairs-note" in html and "Update CDAL.cmd" in html, lang


def test_site_workflow_runs_for_repair_branches_and_passes_repairs_open():
    text = (Path(__file__).resolve().parents[2] / ".github" / "workflows" / "site.yml").read_text(encoding="utf-8")
    assert "startsWith(github.event.pull_request.head.ref, 'repair/')" in text
    assert "repairs_open=site.repair_in_progress(pulls, repository, published)" in text


def test_found_of_total_says_what_is_gone_or_held_and_how_many_are_cataloged(site_db):
    clean = site.build_data(site_db)
    assert "ids-breakdown" not in site.render(clean)
    hub, _ = site_hub.build_site_files(clean, {}, [], root=Path(__file__).resolve().parents[2])
    assert 'id="ids-breakdown"' not in hub["index.html"]
    b = next(x for x in site_db.builds if x.build == "2.0")
    live = sum(1 for s in site_db.symbols if not s.retired)
    gone = [str(s.id) for s in site_db.symbols if not s.retired and s.id not in b.values][:1]
    assert gone, "the fixture needs an ID without a value on 2.0"
    b.meta["unavailable"] = {gone[0]: "changed-meaning"}
    data = site.build_data(site_db)
    ids = data["patch"]["ids"]
    assert ids["gone"] == 1 and ids["held"] == 0 and ids["total"] + ids["gone"] == live
    version = data["patch"]["game_version"] or data["patch"]["build"]
    want = f"1 replaced or removed on {version} ({live:,} cataloged across all builds)"
    html = site.render(data)
    assert f'<br><span class="ids-breakdown">{want}</span>' in html
    hub, _ = site_hub.build_site_files(data, {}, [], root=Path(__file__).resolve().parents[2])
    index = hub["index.html"]
    assert f'<div class="kpi-sub" id="ids-breakdown">{want}</div>' in index
    # the catalog-wide counts name every live ID, the KPI value stays the build's found of total
    assert f"Browse {live:,} IDs" in index and f'/ {ids["total"]:,} IDs</span>' in index
    assert "\u2014" not in html + index
    for lang in site.LANGUAGES:
        assert "ids-breakdown" in site.render(data, lang), lang
    # The combined count includes a hold for a shared address as well as a BSX hold.
    held = next(s.id for s in site_db.symbols if not s.retired and s.id not in b.values and str(s.id) != gone[0])
    b.meta["quarantined"] = {str(held): "held: shared address"}
    bsx = site_db.by_name()["Test::Direct"].id
    del b.values[bsx]
    b.meta["bsx_held"] = [bsx]
    data = site.build_data(site_db)
    assert data["patch"]["ids"]["held"] == 2
    assert "1 replaced or removed · 2 held on" in site.render(data)
    hub, _ = site_hub.build_site_files(data, {}, [], root=Path(__file__).resolve().parents[2])
    assert "1 replaced or removed &middot; 2 held on" in hub["index.html"]


def test_docs_page_and_js(site_db, tmp_path):
    """The Docs tab renders curated public Markdown guides, search UI, Overview links, and GitHub links."""
    out = tmp_path / "site"
    site.write(site_db, out)
    docs_html = (out / "docs.html").read_text(encoding="utf-8")
    index_html = (out / "index.html").read_text(encoding="utf-8")
    builds_html = (out / "game-builds.html").read_text(encoding="utf-8")
    assert '<nav class="tabs"' in docs_html and 'src="docs.js?v=' in docs_html
    assert 'href="site.css?v=' in docs_html and 'src="common.js?v=' in docs_html
    for elem_id in ('id="docs-search"', 'id="docs-nav"', 'id="docs-article"', 'id="docs-toc"', 'id="docs-missing-notice"'):
        assert elem_id in docs_html
    assert "history.replaceState" in docs_html
    assert 'href="docs.html"' in index_html
    assert 'href="docs.html#quickstart"' in index_html
    assert 'href="docs.html#bsx-integration"' in index_html
    assert 'href="docs.html#game-updates/what-to-expect-on-patch-day"' in builds_html
    assert 'href="docs.html#contributing/helping-on-patch-day"' in builds_html
    assert site_hub.REPO_URL in index_html and site_hub.REPO_URL in docs_html
    assert site_hub.RELEASES_URL in index_html

    js = (out / "docs.js").read_text(encoding="utf-8")
    assert js.startswith("window.CDAL_DOCS=") and "</" not in js
    docs = json.loads(js[len("window.CDAL_DOCS="):-2])
    by_id = {d["id"]: d for d in docs}
    assert {d["group"] for d in docs} == {"Players", "Mod Authors", "BSX & BSX Lua", "Reference & Agents"}
    for slug in ("quickstart", "porting-guide", "studio", "bsx-integration", "lua-first-mod", "lua-guide",
                 "bsx-guide", "bsx-events", "bsx-cosave", "api-reference", "id-finding", "contributing", "agents"):
        assert slug in by_id
        assert by_id[slug]["html"] and isinstance(by_id[slug]["toc"], list)
        assert by_id[slug]["read_min"] >= 1
    assert "bsx-status" not in by_id and "lua-coverage" not in by_id
    assert "add_library(MyMod SHARED MyMod.cpp)" in by_id["quickstart"]["html"]
    assert "npm ci" in by_id["studio"]["html"]
    assert "[Fight Tally] Fight Tally" in by_id["bsx-first-plugin"]["html"]
    for d in docs:
        plain = re.sub(r"<pre\b[^>]*>[\s\S]*?</pre>", "", d["html"])
        plain = re.sub(r"<code\b[^>]*>[\s\S]*?</code>", "", plain)
        assert not re.search(r"\*\*[^*\n]{2,60}\*\*", plain), f"unparsed bold in {d['id']}"
        for p_inner in re.findall(r"<p(?:\s+[^>]*)?>([\s\S]*?)</p>", d["html"]):
            p_len = len(re.sub(r"<[^>]+>", "", p_inner))
            assert p_len < 3000, f"unsplit mega-paragraph ({p_len} chars) in {d['id']}"
    assert len(by_id["quickstart"]["translations"]) == 6


def test_report_api_page_and_lua_api_links(site_db, tmp_path):
    """Per-API issue reporter renders on report-api.html and is linked from Lua API cards and Overview."""
    out = tmp_path / "site"
    site.write(site_db, out)
    report_html = (out / "report-api.html").read_text(encoding="utf-8")
    lua_html = (out / "lua-api.html").read_text(encoding="utf-8")
    index_html = (out / "index.html").read_text(encoding="utf-8")
    assert '<nav class="tabs"' in report_html
    assert 'src="lua-api.js?v=' in report_html
    assert 'src="common.js?v=' in report_html
    assert site_hub.API_ISSUE_FORM_URL in report_html
    assert "\u2014" not in report_html and "&" "mdash;" not in report_html
    for elem_id in ('id="rep-kind"', 'id="rep-symbol"', 'id="rep-gh"', 'id="rep-copy"', 'id="rep-ctx"'):
        assert elem_id in report_html
    assert "report-api.html" in lua_html
    assert "report-api.html?kind=" in lua_html
    assert "report-api.html" in index_html


def test_docs_internal_links_and_anchors_resolve(site_db, tmp_path):
    """Every internal cross-doc or section link inside docs.js resolves to a bundled doc and heading ID."""
    out = tmp_path / "site"
    site.write(site_db, out)
    js = (out / "docs.js").read_text(encoding="utf-8")
    docs = json.loads(js[len("window.CDAL_DOCS="):-2])
    by_id = {d["id"]: d for d in docs}
    ids_in_doc = {d["id"]: set(re.findall(r'\bid="([^"]+)"', d["html"])) for d in docs}
    checked = 0
    for d in docs:
        assert "\x00T" not in d["html"], f"unrestored token in {d['id']}"
        for target in re.findall(r'href="#([^"]+)"', d["html"]):
            checked += 1
            if "/" in target:
                slug, anchor = target.split("/", 1)
                assert slug in by_id, f"{d['id']} links to missing doc {target!r}"
                assert anchor in ids_in_doc[slug], f"{d['id']} links to missing anchor {target!r}"
            else:
                assert target in by_id, f"{d['id']} links to missing doc {target!r}"
    assert checked > 100


def test_docs_markdown_renderer_safety_and_formatting():
    """site_docs.render_markdown escapes unsafe HTML/URLs and formats tables, lists, callouts, and code."""
    from cdal_tools import site_docs

    root = Path(__file__).resolve().parents[2]
    long_para = " ".join([
        "First sentence explains `bsx.log(\"CDAL/hooks.log\")` cleanly.",
        "Second sentence mentions `bin64/cdal.dll` and `[Lua] ServerCommands=1`.",
        "Third sentence shows `0x1234` with `cdal-studio check .`.",
        "Fourth sentence adds more explanation so the paragraph exceeds the split threshold cleanly.",
        "Fifth sentence keeps reading comfortable across multiple blocks without splitting mid-sentence.",
        "Sixth sentence completes the long section check.",
    ])
    md = (
        "# Title <date>\n\n"
        '<a id="custom-anchor"></a>\n\n'
        "Raw <script>alert(1)</script> and `snake_case_name` and plain_snake_case "
        "and **Double-click `Collect report.cmd`**.\n\n"
        "**Warning:** Always check `bin64/cdal.dll`, `cdal.hpp`, and `0x10`.\n\n"
        f"{long_para}\n\n"
        "[bad](javascript:alert(1)) [ok](GAME_UPDATES.md#after-a-game-update) "
        "[dir](../../bsx/examples/fight_tally)\n\n"
        "![Diagram](img/porting/studio-home.png)\n\n"
        "> [!NOTE]\n"
        "> Helpful note with **bold**.\n\n"
        "| Col A | Col B |\n"
        "|---|---:|\n"
        "| `a \\| b` | 42 |\n\n"
        "- [ ] First task\n"
        "  - Nested bullet\n"
        "- [x] Done task\n\n"
        "1. Build with CMake:\n"
        "   ```\n"
        "   add_library(MyMod SHARED MyMod.cpp)\n"
        "   ```\n\n"
        "```\n"
        "bin64/\n"
        "  cdal.dll    Runtime\n"
        "```\n\n"
        "```\n"
        "python -m cdal_tools site\n"
        "```\n\n"
        "```lua\nlocal x = 1\n```\n"
    )
    res = site_docs.render_markdown(md, slug="quickstart", rel_path="docs/guides/QUICKSTART.md", root=root)
    html = res["html"]
    assert "<script>alert" not in html and "&lt;script&gt;" in html
    assert "&lt;date&gt;" in html
    assert "javascript:alert" not in html
    assert '<span id="custom-anchor" class="doc-anchor"></span>' in html
    assert "<em>case</em>" not in html and "plain_snake_case" in html
    assert '<strong>Double-click <code class="ic-cmd">Collect report.cmd</code></strong>' in html
    assert '<p class="doc-p-warn"><strong>Warning:</strong>' in html
    assert '<code class="ic-path">bin64/cdal.dll</code>' in html
    assert '<code class="ic-path">cdal.hpp</code>' in html
    assert '<code class="ic-cmd">cdal-studio check .</code>' in html
    assert '<code class="ic-api">bsx.log(&quot;CDAL/hooks.log&quot;)</code>' in html
    assert '<code class="ic-ini">[Lua] ServerCommands=1</code>' in html
    assert '<code class="ic-num">0x1234</code>' in html
    assert "Sixth sentence completes the long section check.</p>" in html
    assert html.count("First sentence explains") == 1 and "Second sentence mentions" in html
    assert "add_library(MyMod SHARED MyMod.cpp)" in html
    assert 'data-lang="cmake"' in html
    assert 'data-lang="tree"' in html
    assert 'data-lang="cli"' in html
    assert 'href="#game-updates/after-a-game-update"' in html
    assert f'href="{site_docs.REPO_TREE_BASE}bsx/examples/fight_tally"' in html
    assert f'src="{site_docs.REPO_RAW_BASE}docs/guides/img/porting/studio-home.png"' in html
    assert 'class="doc-callout doc-callout-note"' in html
    assert 'style="text-align:right"' in html and "<code>a | b</code>" in html
    assert 'type="checkbox" disabled' in html and 'checked' in html
    assert '<ul><li class="task-item">' in html and '<ul><li>Nested bullet</li></ul>' in html
    assert 'data-lang="lua"' in html and 'class="doc-copy-btn"' in html


def test_game_builds_tracker_and_opt_in_public_mods(site_db, tmp_path):
    """game-builds.html ships the local ID tracker and exports public_mods to game-builds.js only for public_ids: true."""
    # Default enrolled mod has no public_ids opt-in: public_mods must be empty.
    data_default = site.build_data(site_db)
    assert data_default["game_builds"]["public_mods"] == []

    catalog_path = site_db.root.parent / "docs" / "reference" / "mods.json"
    catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
    catalog["mods"][0]["public_ids"] = True
    # Also add an opted-in mod with an unsafe nexus URL and an excluded author mod.
    catalog["mods"].append({
        "key": "extra-public",
        "name": "Extra Public",
        "author": "GoneAuthor",
        "nexus": "https://evil.example/mods/99",
        "public_ids": True,
        "features": [{"name": "SecretFeatureName", "core": True, "ids": ["Test::Second"]}],
        "builds": catalog["mods"][0]["builds"],
    })
    catalog["mods"].append({
        "key": "safe-public",
        "name": "Safe Public",
        "author": "Helper",
        "nexus": "https://evil.example/mods/100",
        "public_ids": True,
        "features": [{"name": "HiddenFeatureName", "core": True, "ids": ["Test::Second", "Test::Direct"]}],
        "builds": catalog["mods"][0]["builds"],
    })
    save(catalog_path, catalog)
    save(site_db.root / "status-exclusions.json", {"authors": ["GoneAuthor"]})

    data = site.build_data(site_db)
    pub = data["game_builds"]["public_mods"]
    assert [p["key"] for p in pub] == ["enrolled", "safe-public"]
    by_name = site_db.by_name()
    assert pub[0] == {
        "key": "enrolled",
        "name": "Enrolled",
        "author": "Author",
        "nexus": "https://www.nexusmods.com/crimsondesert/mods/1",
        "ids": sorted([by_name["Test::Direct"].id, by_name["Test::Second"].id]),
    }
    assert pub[1]["nexus"] == ""  # unsafe URL stripped
    assert pub[1]["ids"] == sorted([by_name["Test::Direct"].id, by_name["Test::Second"].id])

    out = tmp_path / "site"
    site.write_data(data, out)

    # status.json, index.html, and mods.html never receive public_mods or feature names.
    status_doc = json.loads((out / "status.json").read_text(encoding="utf-8"))
    assert all("public_mods" not in b for b in status_doc["game_builds"])
    for fname in ("status.json", "index.html", "mods.html"):
        txt = (out / fname).read_text(encoding="utf-8")
        assert "public_mods" not in txt and "HiddenFeatureName" not in txt and "GoneAuthor" not in txt

    gb_js = (out / "game-builds.js").read_text(encoding="utf-8")
    assert '"public_mods":' in gb_js and "HiddenFeatureName" not in gb_js and "GoneAuthor" not in gb_js
    assert "Safe Public" in gb_js and "evil.example" not in gb_js

    gb_html = (out / "game-builds.html").read_text(encoding="utf-8")
    for expected in (
        'id="id-tracker-panel"',
        'id="shared-watch-banner"',
        'id="id-tracked-only"',
        'id="id-mod-filter"',
        'id="id-show-public"',
        'cdal-id-tracker-v1',
        'CDAL-ENROLL-1:',
        '#watch=',
    ):
        assert expected in gb_html
    assert "\u2014" not in gb_html and ("&" "mdash;") not in gb_html


def test_game_builds_adapted_and_replacement_links(site_db, tmp_path):
    """Adapted IDs report status 'adapted' (not 'not-found'), changed-meaning IDs expose replacement links in
    game-builds.js and game-builds.html, and status.json strips values, adapters, and replacements."""
    b2_path = site_db.root / "builds" / "2.0.json"
    b2_doc = json.loads(b2_path.read_text(encoding="utf-8"))
    b2_doc["adapters"] = {
        "5": {
            "target": 3,
            "kind": "insert_arg",
            "params": {"old_arity": 2, "pos": 1, "value": 0},
            "checked": False,
            "reason": "gained out arg",
        }
    }
    b2_doc["quarantined"] = {"6": "changed meaning on 2.0: Use Test::Direct (4)"}
    b2_path.write_text(json.dumps(b2_doc), encoding="utf-8")

    db = sourcedb.load(site_db.root)
    data = site.build_data(db)
    b2_gb = data["game_builds"]["builds"][0]
    assert b2_gb["build"] == "2.0"

    by_id_idx = {row[0]: idx for idx, row in enumerate(data["game_builds"]["ids"])}
    assert b2_gb["values"][by_id_idx[5]] == [None, "adapted"]
    assert b2_gb["values"][by_id_idx[6]] == [None, "changed-meaning"]
    assert b2_gb["adapters"]["5"] == {
        "target": 3,
        "name": "Test::Direct_ViaCall",
        "kind": "insert_arg",
        "reason": "gained out arg",
    }
    assert b2_gb["replacements"]["6"] == {
        "target": 4,
        "name": "Test::Direct",
        "available": True,
    }

    status_doc = json.loads(site.data_json(data))
    for b in status_doc["game_builds"]:
        assert "values" not in b and "adapters" not in b and "replacements" not in b
    status_txt = json.dumps(status_doc)
    assert "Test::Direct_ViaCall" not in status_txt and "Test::Direct" not in status_txt

    out = tmp_path / "site"
    site.write_data(data, out)
    gb_js = (out / "game-builds.js").read_text(encoding="utf-8")
    assert '"adapters":{"5":' in gb_js and '"replacements":{"6":' in gb_js
    gb_html = (out / "game-builds.html").read_text(encoding="utf-8")
    for expected in ("jump-id-btn", "drawer-rel-box", "Contract adapter", "Replacement ID"):
        assert expected in gb_html
    assert "\u2014" not in gb_html and ("&" "mdash;") not in gb_html



def test_enrolled_mod_that_needs_a_mod_update_says_so(site_db, tmp_path):
    """Test::Second changed meaning on 2.0 and Test::Direct_ViaCall took over: the Hub says the mod needs its
    author's update, not a CDAL update, without naming the IDs; a mod with a site pack says the status skips it."""
    b2 = site_db.root / "builds" / "2.0.json"
    doc = json.loads(b2.read_text(encoding="utf-8"))
    doc["quarantined"] = {"5": "changed meaning on 2.0: Use Test::Direct_ViaCall (3)"}
    b2.write_text(json.dumps(doc))
    record = json.loads((site_db.root / "mods" / "enrolled.json").read_text(encoding="utf-8"))
    record.update(site_pack=True, pack={"sites": 6, "signed": 6})
    save(site_db.root / "mods" / "enrolled.json", record)
    db = sourcedb.load(site_db.root)
    (db.root.parent / "docs" / "reference" / "mods.json").write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")
    row = rows(db)["Enrolled"]
    assert row["builds"]["2.0"]["mod_update"] is True and row["builds"]["2.0"]["replaced"] == 1
    assert "mod_update" not in row["builds"]["1.0"]
    assert row["site_pack"] == {"sites": 6, "signed": 6}
    folder = tmp_path / "site"
    site.write(db, folder)
    for name in ("index.html", "mods.html"):
        page = (folder / name).read_text(encoding="utf-8")
        assert "Needs a mod update" in page and "A CDAL update alone does not fix it" in page
        assert "Also uses 6 addresses from its own site pack" in page
        assert "Test::Second" not in page and "Test::Direct_ViaCall" not in page and "\u2014" not in page


def test_enrolled_bsx_script_awaits_bsx_check_on_unchecked_build(site_db, tmp_path):
    """An enrolled BSX Lua script on a build without bsx_checked says Awaiting BSX check rather than Requirements met,
    and Overview / Game Builds show whether BSX was checked in game on each build."""
    b1_path = site_db.root / "builds" / "1.0.json"
    b1 = json.loads(b1_path.read_text(encoding="utf-8"))
    b1["bsx_checked"] = "synthetic checked build"
    b1_path.write_text(json.dumps(b1), encoding="utf-8")
    mod_path = site_db.root / "mods" / "enrolled.json"
    record = json.loads(mod_path.read_text(encoding="utf-8"))
    record["script"] = {"version": "1.0.0", "needs_plugins": [], "packs": []}
    save(mod_path, record)
    db = sourcedb.load(site_db.root)
    (db.root.parent / "docs" / "reference" / "mods.json").write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")
    folder = tmp_path / "site"
    site.write(db, folder)
    exported = json.loads((folder / "status.json").read_text(encoding="utf-8"))
    row = next(m for m in exported["mods"] if m["name"] == "Enrolled")
    assert row["builds"]["2.0"]["bsx_unchecked"] is True
    assert "bsx_unchecked" not in row["builds"]["1.0"]
    gb = {b["build"]: b for b in exported["game_builds"]}
    assert gb["2.0"]["bsx_checked"] is False and gb["1.0"]["bsx_checked"] is True
    index_html = (folder / "index.html").read_text(encoding="utf-8")
    mods_html = (folder / "mods.html").read_text(encoding="utf-8")
    gb_html = (folder / "game-builds.html").read_text(encoding="utf-8")
    assert "BSX awaiting check" in index_html
    assert "Awaiting BSX check" in index_html and "Requirements met on 2.0" not in index_html
    assert "Awaiting BSX check" in mods_html and "Requirements met" in mods_html
    assert "Checked" in gb_html and "Awaiting check" in gb_html
    assert "\u2014" not in gb_html


def test_feature_requests_page_lists_platform_and_ratrider_mods_and_wires_api(site_db, tmp_path):
    """requests.html and requests.js include CDAL, BSX, and non-excluded enrolled Ratrider mods and link cleanly from mods.html."""
    save(site_db.root / "mods" / "rat-one.json", {
        "name": "Crimson Frame",
        "author": "Ratrider",
        "nexus": "https://www.nexusmods.com/crimsondesert/mods/4879",
        "features": [{"name": "Main", "core": True, "ids": ["Test::Direct"]}],
    })
    save(site_db.root / "mods" / "rat-excluded.json", {
        "name": "Hidden Mod",
        "author": "ratrider",
        "nexus": "https://www.nexusmods.com/crimsondesert/mods/9999",
        "features": [{"name": "Main", "core": True, "ids": ["Test::Direct"]}],
    })
    save(site_db.root / "status-exclusions.json", {"mods": [9999]})
    db = sourcedb.load(site_db.root)
    (db.root.parent / "docs" / "reference" / "mods.json").write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")

    out = tmp_path / "site"
    site.write(db, out)
    req_html = (out / "requests.html").read_text(encoding="utf-8")
    req_js = (out / "requests.js").read_text(encoding="utf-8")
    mods_html = (out / "mods.html").read_text(encoding="utf-8")

    assert "Feature Requests" in req_html
    assert "CDAL, BSX, and Ratrider" in req_html
    assert "https://challenges.cloudflare.com/turnstile/v0/api.js?render=explicit" in req_html
    assert "\u2014" not in req_html and "\u2014" not in req_js
    assert req_js.startswith("window.CDAL_REQUESTS_CONFIG=")

    cfg_line = req_js.splitlines()[0].removeprefix("window.CDAL_REQUESTS_CONFIG=").rstrip(";")
    assert "</" not in cfg_line
    cfg = json.loads(cfg_line)
    assert cfg["apiUrl"] == site_hub.FEATURE_REQUESTS_API_URL
    assert cfg["turnstileSitekey"] == site_hub.FEATURE_REQUESTS_TURNSTILE_SITEKEY
    assert [m["key"] for m in cfg["mods"]] == ["cdal", "bsx", "rat-one"]
    assert [m["name"] for m in cfg["mods"]] == ["CDAL", "BSX", "Crimson Frame"]
    assert [m["kind"] for m in cfg["mods"]] == ["platform", "platform", "mod"]
    assert cfg["mods"][0]["url"] == site_hub.REPO_URL
    assert cfg["mods"][1]["url"] == f"{site_hub.REPO_URL}/tree/main/bsx"
    assert cfg["mods"][2]["nexus"] == "https://www.nexusmods.com/crimsondesert/mods/4879"

    assert 'href="requests.html?mod=rat-one"' in mods_html
    assert "requests.html?mod=enrolled" not in mods_html
    assert "rat-excluded" not in mods_html


def test_pinned_addresses_hybrid_mod_shows_amber_badge_and_note(site_db, tmp_path):
    """PF-166: hybrid enrolled mods with pinned_addresses export the flag to status.json and show an amber
    CDAL IDs met (hybrid) badge plus caveat note on Overview and Enrolled Mods instead of plain green."""
    mod_path = site_db.root / "mods" / "enrolled.json"
    record = json.loads(mod_path.read_text(encoding="utf-8"))
    record["pinned_addresses"] = True
    record["features"] = [record["features"][0]]
    save(mod_path, record)
    db = sourcedb.load(site_db.root)
    (db.root.parent / "docs" / "reference" / "mods.json").write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")

    out = tmp_path / "site"
    site.write(db, out)
    exported = json.loads((out / "status.json").read_text(encoding="utf-8"))
    row = next(m for m in exported["mods"] if m["name"] == "Enrolled")
    assert row["pinned_addresses"] is True
    assert row["builds"]["2.0"]["status"] == "ok"
    assert row["builds"]["2.0"]["pinned_addresses"] is True

    index_html = (out / "index.html").read_text(encoding="utf-8")
    mods_html = (out / "mods.html").read_text(encoding="utf-8")
    assert "CDAL IDs met (hybrid)" in index_html
    assert "Requirements met on 2.0" not in index_html
    assert "CDAL IDs met (hybrid)" in mods_html
    assert "Hybrid mod: also keeps private build-pinned addresses" in index_html
    assert "Hybrid mod: also keeps private build-pinned addresses" in mods_html
    assert "\u2014" not in index_html and "\u2014" not in mods_html
