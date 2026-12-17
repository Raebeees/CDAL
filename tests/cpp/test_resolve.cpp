// cdal-resolve against the Python scanner (`cdal resolve --python-only`) on the synthetic image: every ID's
// result line and the --match-meta data must be the same, with and without the search past hook jumps.
//
//   cdal_resolve_tests <cdal-resolve> <fixture dir> <python> <source dir>
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); ++failures; } } while (0)

static std::string q(const fs::path& p) { return "\"" + p.string() + "\""; }

static int run(std::string cmd) {
#ifdef _WIN32
    cmd = "\"" + cmd + "\"";  // cmd.exe strips one pair of outer quotes
#endif
    std::fprintf(stderr, "> %s\n", cmd.c_str());
    std::fflush(stderr);
    const int rc = std::system(cmd.c_str());
#ifndef _WIN32
    return WIFEXITED(rc) ? WEXITSTATUS(rc) : 1;
#else
    return rc;
#endif
}

static std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// The result lines of `cdal resolve`: one per ID ("  ok ...", "  FAIL ..."), the count and the warnings.
static std::vector<std::string> results(const fs::path& p) {
    std::vector<std::string> out;
    std::istringstream in(slurp(p));
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("  ok ", 0) == 0 || line.rfind("  FAIL ", 0) == 0 || line.rfind("  WARN ", 0) == 0 ||
            (!line.empty() && line[0] >= '0' && line[0] <= '9' && line.find(" resolved, ") != std::string::npos))
            out.push_back(line);
    }
    return out;
}

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: cdal_resolve_tests <cdal-resolve> <fixture dir> <python> <source dir>\n");
        return 2;
    }
    const fs::path exe = fs::absolute(argv[1]), fixture = fs::absolute(argv[2]), src = fs::absolute(argv[4]);
    const std::string py = q(argv[3]);
    const fs::path image = fixture / "fixture.exe";
    const fs::path work = fixture / "resolve-test";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work);
    const std::string pythonpath = (src / "python").string();
#ifdef _WIN32
    _putenv_s("PYTHONPATH", pythonpath.c_str());
    _putenv_s("CDAL_PYTHON_ONLY", "");
#else
    setenv("PYTHONPATH", pythonpath.c_str(), 1);
    unsetenv("CDAL_PYTHON_ONLY");
#endif
    const fs::path db = work / "db";
    CHECK(run(py + " -c \"import sys; from cdal_tools import fixture; fixture.write_source_db(sys.argv[1])\" " + q(db)) == 0);

    // cdal-resolve on its own: the signatures file the fixture writes, its JSON, and a bad image refused.
    const fs::path direct = work / "direct.json";
    CHECK(run(q(exe) + " " + q(image) + " " + q(fixture / "scan" / "cdal-signatures.cdal") + " -o " + q(direct) +
              " --progress-file " + q(work / "progress.json")) == 0);
    const std::string doc = slurp(direct);
    CHECK(doc.find("\"cdal_resolve\": 1") != std::string::npos);
    CHECK(doc.find("\"allow_hooked\": false") != std::string::npos);
    CHECK(doc.find("\"name\": \"Test::Direct\", \"kind\": \"function\", \"ok\": true, \"value\": \"0x1300\"") !=
          std::string::npos);
    CHECK(doc.find("\"name\": \"Test::Missing\", \"kind\": \"function\", \"ok\": false") != std::string::npos);
    const fs::path safety = work / "safety.json";
    CHECK(run(q(exe) + " " + q(image) + " " + q(fixture / "checks/scan/cdal-signatures.cdal") +
              " -o " + q(safety)) == 0);
    const auto safety_doc = slurp(safety);
    CHECK(safety_doc.find("\"Check::SlotsOnly\", \"kind\": \"vtable\", \"ok\": false, \"error\": "
                          "\"vtable find_ptr needs an agreeing RTTI or direct RIP reference\"") != std::string::npos);
    CHECK(safety_doc.find("\"Check::WithRTTI\", \"kind\": \"vtable\", \"ok\": true") != std::string::npos);
    CHECK(slurp(work / "progress.json").find("\"phase\": \"done\"") != std::string::npos);
    {
        std::ofstream bad(work / "truncated.exe", std::ios::binary);
        const std::string whole = slurp(image);
        bad.write(whole.data(), static_cast<std::streamsize>(whole.size() / 2));
    }
    CHECK(run(q(exe) + " " + q(work / "truncated.exe") + " " + q(fixture / "scan" / "cdal-signatures.cdal") + " -o " +
              q(work / "bad.json")) != 0);

    // `cdal resolve` with cdal-resolve and with --python-only: the same lines and the same match data.
    for (const bool hooked : {false, true}) {
        const std::string tag = hooked ? "hooked" : "clean";
        const std::string base = py + " -m cdal_tools --db " + q(db) + " resolve " + q(image) + (hooked ? "" : " --no-hooked");
        const fs::path nat = work / (tag + "-native.txt"), pyo = work / (tag + "-python.txt");
        const fs::path nat_meta = work / (tag + "-native-meta.json"), py_meta = work / (tag + "-python-meta.json");
        run(base + " --native-resolver " + q(exe) + " --match-meta " + q(nat_meta) + " > " + q(nat) + " 2>&1");
        run(base + " --python-only --match-meta " + q(py_meta) + " > " + q(pyo) + " 2>&1");
        const std::string nat_text = slurp(nat), py_text = slurp(pyo);
        CHECK(nat_text.find("resolving with ") != std::string::npos);    // it did run cdal-resolve
        CHECK(py_text.find("resolving with ") == std::string::npos);     // and this one did not
        CHECK(nat_text.find("warning:") == std::string::npos);
        const auto a = results(nat), b = results(pyo);
        CHECK(!a.empty());
        CHECK(a == b);
        if (a != b) {
            for (const auto& l : a) std::fprintf(stderr, "native: %s\n", l.c_str());
            for (const auto& l : b) std::fprintf(stderr, "python: %s\n", l.c_str());
        }
        CHECK(!slurp(nat_meta).empty());
        CHECK(slurp(nat_meta) == slurp(py_meta));
    }
    std::printf("resolve: %d failures (cdal-resolve against cdal resolve --python-only on the synthetic image)\n",
                failures);
    return failures ? 1 : 0;
}
