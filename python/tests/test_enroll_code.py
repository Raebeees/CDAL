"""The enrollment code (`enroll --code`, `--from-code`) and issue intake (`enroll --from-issue`).

The code is what an author pastes into the Discord "Enroll my mod" form. The issue body it arrives in is untrusted
input: it is parsed as data only, size-capped, and every problem comes back in plain words.
"""
import json

from cdal_tools import cli, mods, sourcedb
from test_tools import _enroll_db


def _write_mod(root, capsys):
    assert cli.main(["--db", str(root), "enroll", "--name", "Two Features", "--author", "someone",
                     "--nexus", "https://www.nexusmods.com/crimsondesert/mods/7",
                     "--feature", "Main=Test::Direct,Test::sGlobal", "--feature", "Extra=Test::Second",
                     "--core", "Main"]) == 0
    capsys.readouterr()
    return (root / "mods" / "two-features.json").read_text(encoding="utf-8")


def test_code_is_one_line_with_numbers_and_reads_back_to_the_same_file(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    original = _write_mod(root, capsys)
    assert cli.main(["--db", str(root), "enroll", "--key", "two-features", "--code"]) == 0
    code = capsys.readouterr().out.strip()
    assert code.startswith(mods.CODE_PREFIX) and "\n" not in code and len(code) <= mods.CODE_LIMIT
    doc = json.loads(code[len(mods.CODE_PREFIX):])
    assert list(doc)[:3] == ["key", "name", "author"] and doc["key"] == "two-features"
    db = sourcedb.load(root)
    ids = {s.name: s.id for s in db.symbols}
    assert doc["features"][0] == {"name": "Main", "core": True, "ids": [ids["Test::Direct"], ids["Test::sGlobal"]]}
    (root / "mods" / "two-features.json").unlink()
    # Pasted with text around it, as it arrives from Discord.
    assert cli.main(["--db", str(root), "enroll", "--from-code", f"Here it is:\n{code}\nthanks"]) == 0
    assert (root / "mods" / "two-features.json").read_text(encoding="utf-8") == original
    assert (tmp_path / "docs" / "reference" / "mods.json").is_file()


def test_bad_codes_give_plain_errors_and_write_nothing(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    db = sourcedb.load(root)
    cases = {
        "no code here": "no enrollment code found",
        mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","features":[{"name":"F","ids":[1': "cut off",
        mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","features":[{"name":"F","ids":[999999]}]}':
            "there is no CDAL ID 999999",
        mods.CODE_PREFIX + '{"key":"x","name":"X*","author":"a","features":[{"name":"F","ids":["Test::Direct"]}]}':
            "name has leading or trailing spaces, or one of",
        mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","owner":1,"features":[]}': "unknown field owner",
        mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","features":"F"}': "features must be a list",
        mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","features":[{"name":"F","ids":[true]}]}':
            "ids must be a list of CDAL ID names or numbers",
    }
    for text, words in cases.items():
        mod, errors = mods.from_code(db, text)
        assert any(words in e for e in errors), (text, errors)
    assert mods.from_code(db, "x" * (mods.INPUT_LIMIT + 1))[1] == [f"the text is longer than {mods.INPUT_LIMIT} characters"]
    report = tmp_path / "report.json"
    assert cli.main(["--db", str(root), "enroll", "--from-code", "nothing", "--report", str(report)]) == 1
    assert "Nothing was written." in capsys.readouterr().err
    doc = json.loads(report.read_text(encoding="utf-8"))
    assert doc["ok"] is False and doc["errors"] and not list((root / "mods").glob("*.json"))


def test_issue_from_discord_or_github_form(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    _write_mod(root, capsys)
    assert cli.main(["--db", str(root), "enroll", "--key", "two-features", "--code"]) == 0
    code = capsys.readouterr().out.strip()
    pretty = (root / "mods" / "two-features.json").read_text(encoding="utf-8")
    (root / "mods" / "two-features.json").unlink()
    discord_body = ("Sent from the CDAL Discord by a member.\n\n### Nexus Mods page\n\n"
                    "https://www.nexusmods.com/crimsondesert/mods/7\n\n### Enrollment code\n\n"
                    f"```\n{code}\n```\n\n### Discord user ID\n\n123456789012345678\n")
    github_body = (f"### Your mod's file\n\n```json\n{pretty}```\n\n### Nexus Mods page (if it has one)\n\n_No response_\n\n"
                   "### Your Discord user ID (optional)\n\n123456789012345678\n")
    for body in (discord_body, github_body):
        issue = tmp_path / "issue.md"
        issue.write_text(body, encoding="utf-8")
        report = tmp_path / "report.json"
        assert cli.main(["--db", str(root), "enroll", "--from-issue", str(issue), "--report", str(report)]) == 0
        written = json.loads((root / "mods" / "two-features.json").read_text(encoding="utf-8"))
        assert written["discord"] == "123456789012345678"
        assert written["nexus"] == "https://www.nexusmods.com/crimsondesert/mods/7"
        doc = json.loads(report.read_text(encoding="utf-8"))
        assert doc["ok"] and doc["key"] == "two-features"
        assert [s["build"] for s in doc["statuses"]] == ["1.0", "2.0"] and doc["statuses"][1]["status"] == "partly"
        (root / "mods" / "two-features.json").unlink()
    capsys.readouterr()
    # Shell text in an issue is only ever data: it becomes a name error, never a command.
    bad = tmp_path / "bad.md"
    bad.write_text('### Your mod\'s file\n\n{"name": "`rm -rf /`", "author": "a", "features": '
                   '[{"name": "F", "ids": ["Test::Direct"]}]}\n', encoding="utf-8")
    report = tmp_path / "bad.json"
    assert cli.main(["--db", str(root), "enroll", "--from-issue", str(bad), "--report", str(report)]) == 1
    doc = json.loads(report.read_text(encoding="utf-8"))
    assert doc["key"] == "rm-rf" and any("name has" in e for e in doc["errors"])


def test_a_code_too_long_for_discord_is_refused(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    feats = [arg for i in range(80) for arg in ("--feature", f"Feature number {i:02} with a long name=Test::Direct")]
    assert cli.main(["--db", str(root), "enroll", "--name", "Big", "--author", "a", *feats]) == 0
    capsys.readouterr()
    doc = json.loads((root / "mods" / "big.json").read_text(encoding="utf-8"))
    db = sourcedb.load(root)
    assert len(mods.to_code(db, mods.from_doc("big", doc))) > mods.CODE_LIMIT
    assert cli.main(["--db", str(root), "enroll", "--key", "big", "--code"]) == 1
    assert "more than the 4000 the Discord form takes" in capsys.readouterr().err


def test_public_ids_opt_in_round_trip_and_validation(tmp_path, capsys):
    root = _enroll_db(tmp_path)
    assert cli.main(["--db", str(root), "enroll", "--name", "Public IDs Mod", "--author", "someone",
                     "--feature", "Main=Test::Direct", "--public-ids"]) == 0
    capsys.readouterr()
    written = json.loads((root / "mods" / "public-ids-mod.json").read_text(encoding="utf-8"))
    assert written["public_ids"] is True

    assert cli.main(["--db", str(root), "enroll", "--key", "public-ids-mod", "--code"]) == 0
    code = capsys.readouterr().out.strip()
    assert '"public_ids":true' in code

    (root / "mods" / "public-ids-mod.json").unlink()
    assert cli.main(["--db", str(root), "enroll", "--from-code", code]) == 0
    reloaded = json.loads((root / "mods" / "public-ids-mod.json").read_text(encoding="utf-8"))
    assert reloaded["public_ids"] is True

    # --no-public-ids clears it and omits the field.
    assert cli.main(["--db", str(root), "enroll", "--key", "public-ids-mod", "--no-public-ids"]) == 0
    capsys.readouterr()
    cleared = json.loads((root / "mods" / "public-ids-mod.json").read_text(encoding="utf-8"))
    assert "public_ids" not in cleared

    # Non-boolean public_ids is rejected in plain words.
    db = sourcedb.load(root)
    _, errors = mods.from_code(db, mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","public_ids":"yes","features":[{"name":"F","ids":["Test::Direct"]}]}')
    assert any("public_ids must be true or false" in e for e in errors)

    # GitHub issue form checkbox sets public_ids when checked, leaves it absent when unchecked.
    for checked, expected in (("[x]", True), ("[ ]", False)):
        (root / "mods" / "public-ids-mod.json").unlink()
        issue = tmp_path / "issue-pub.md"
        issue.write_text(
            "### Your mod's file\n\n"
            '```json\n{"name":"Public IDs Mod","author":"someone","features":[{"name":"Main","ids":["Test::Direct"]}]}\n```\n\n'
            f"### Public ID Explorer (optional)\n\n- {checked} Show this mod's name next to its declared CDAL IDs\n",
            encoding="utf-8",
        )
        assert cli.main(["--db", str(root), "enroll", "--from-issue", str(issue)]) == 0
        capsys.readouterr()
        out_doc = json.loads((root / "mods" / "public-ids-mod.json").read_text(encoding="utf-8"))
        assert ("public_ids" in out_doc) is expected
        assert out_doc.get("public_ids", False) is expected


def test_pinned_addresses_round_trip_source_detection_and_coverage(tmp_path, capsys):
    """PF-166: hybrid mods carrying build-pinned tables get pinned_addresses via --source or --pinned-addresses,
    never read 100% in Coverage, and carry pinned_addresses through codes and mods.json."""
    root = _enroll_db(tmp_path)
    # Give build 2.0 a realistic 32-bit PE timestamp so source pin-table detection exercises it.
    b2_path = root / "builds" / "2.0.json"
    b2 = json.loads(b2_path.read_text(encoding="utf-8"))
    b2["pe_timestamp"] = "0x6B22B315"
    b2_path.write_text(json.dumps(b2, indent=2) + "\n", encoding="utf-8")

    src = tmp_path / "hybrid-src"
    src.mkdir()
    (src / "main.cpp").write_text(
        "#include <cdal/cdal.hpp>\n"
        "// Main\n"
        "bool init() { return cdal::require({cdal::ids::Test::Direct}); }\n",
        encoding="utf-8",
    )
    (src / "next_pins.hpp").write_text(
        "struct Pin { unsigned ts; unsigned rva; };\n"
        "static constexpr Pin kPins[] = { { 0x6B22B315u, 0x123456u } };\n",
        encoding="utf-8",
    )

    assert cli.main(["--db", str(root), "enroll", "--name", "Hybrid Mod", "--author", "someone",
                     "--source", str(src)]) == 0
    capsys.readouterr()
    written = json.loads((root / "mods" / "hybrid-mod.json").read_text(encoding="utf-8"))
    assert written["pinned_addresses"] is True

    # Generated mods.md marks hybrid mod with pin icon and '?' instead of '100%' in Coverage.
    md = (tmp_path / "docs" / "reference" / "mods.md").read_text(encoding="utf-8")
    assert "| Hybrid Mod 📌 | someone | 1 | ✅ 📌 | ✅ 📌 |" in md
    assert "| Hybrid Mod 📌 | 1 | – | – | – | ? |" in md
    assert "100%" not in md

    # mods.json records pinned_addresses on both the mod and each build status.
    mj = json.loads((tmp_path / "docs" / "reference" / "mods.json").read_text(encoding="utf-8"))
    entry = mj["mods"][0]
    assert entry["pinned_addresses"] is True
    assert entry["builds"]["2.0"]["status"] == "ok"
    assert entry["builds"]["2.0"]["pinned_addresses"] is True

    # Code round-trip keeps pinned_addresses; --no-pinned-addresses clears it.
    assert cli.main(["--db", str(root), "enroll", "--key", "hybrid-mod", "--code"]) == 0
    code = capsys.readouterr().out.strip()
    assert '"pinned_addresses":true' in code
    (root / "mods" / "hybrid-mod.json").unlink()
    assert cli.main(["--db", str(root), "enroll", "--from-code", code]) == 0
    reloaded = json.loads((root / "mods" / "hybrid-mod.json").read_text(encoding="utf-8"))
    assert reloaded["pinned_addresses"] is True

    assert cli.main(["--db", str(root), "enroll", "--key", "hybrid-mod", "--no-pinned-addresses"]) == 0
    capsys.readouterr()
    cleared = json.loads((root / "mods" / "hybrid-mod.json").read_text(encoding="utf-8"))
    assert "pinned_addresses" not in cleared

    # Non-boolean pinned_addresses is rejected cleanly.
    db = sourcedb.load(root)
    _, errors = mods.from_code(db, mods.CODE_PREFIX + '{"key":"x","name":"X","author":"a","pinned_addresses":"yes","features":[{"name":"F","ids":["Test::Direct"]}]}')
    assert any("pinned_addresses must be true or false" in e for e in errors)

    # Inactive #ifndef USE_CDAL / #if 0 pins do not trigger pinned_addresses on a clean CDAL build.
    dual = tmp_path / "dual-src"
    dual.mkdir()
    (dual / "main.cpp").write_text(
        "#include <cdal/cdal.hpp>\n"
        "// Main\n"
        "bool init() { return cdal::require({cdal::ids::Test::Direct}); }\n"
        "#ifndef USE_CDAL\n"
        "static constexpr unsigned kOldTs = 0x6B22B315u;\n"
        "#endif\n",
        encoding="utf-8",
    )
    assert mods.has_pinned_addresses(db, dual) is False
