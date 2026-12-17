// cdal-resolve: resolves every signature of a CDAL database against a game executable on disk (or a cdal-dump
// image), natively and in one process. `cdal resolve` and `cdal patch-analyze` run it when it is built and read
// its JSON; their Python scanner is the fallback (--python-only). Builds on Windows (MSVC) and Linux (GCC,
// Clang): it uses only the header-only cdal.hpp.
//
//   cdal-resolve <exe-or-cddump> <cdal-signatures.cdal> -o <out.json> [--allow-hooked] [--progress-file <file>]
//
// The image is mapped like python/cdal_tools/pe.py map_image (a truncated section is refused). cdal::Library
// scans it with prefetch() (one pass for all byte patterns, batch passes for rtti and str signatures) and,
// unless --allow-hooked, Options::allow_hooked = false: the exe on disk has no other mod's hooks, so a match
// behind one could only be the wrong place. Every signature's own result is written, and each ID's value when
// all hits agree and any vtable slot has direct support. Python also checks placement (a value in the wrong kind of
// place) exactly as for its Python scan.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include <cdal/cdal.hpp>

#include "pe_file.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point t) {
    return std::chrono::duration<double>(Clock::now() - t).count();
}

std::string esc(std::string_view s) {
    std::string o;
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
            o += b;
        } else {
            o += c;
        }
    }
    return o;
}

std::size_t peak_rss_mb() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (::GetProcessMemoryInfo(::GetCurrentProcess(), &pmc, sizeof pmc)) return pmc.PeakWorkingSetSize >> 20;
    return 0;
#else
    rusage ru{};
    if (::getrusage(RUSAGE_SELF, &ru) == 0) return static_cast<std::size_t>(ru.ru_maxrss) >> 10;  // KiB on Linux
    return 0;
#endif
}

// The status file `cdal resolve --progress-file` keeps (same fields as python/cdal_tools/scan.py Progress),
// replaced whole about once a second so a reader never sees half of it.
struct Progress {
    std::filesystem::path file;
    std::string image;
    Clock::time_point start = Clock::now(), last{};
    std::string phase = "starting";
    std::size_t done = 0, total = 0, ok = 0;
    std::vector<std::string> failures, recent;

    void set_phase(const std::string& p) {
        phase = p;
        std::fprintf(stderr, "  ...   %s\n", p.c_str());
        write(true);
    }
    void note(std::uint32_t id, std::string_view name, bool good, const std::string& detail) {
        ok += good;
        std::string item = "{\"id\": " + std::to_string(id) + ", \"name\": \"" + esc(name) +
                           "\", \"ok\": " + (good ? "true" : "false") + ", \"detail\": \"" + esc(detail) + "\"}";
        if (!good) failures.push_back(item);
        recent.push_back(std::move(item));
        if (recent.size() > 30) recent.erase(recent.begin());
    }
    void write(bool force = false) {
        if (file.empty()) return;
        const auto now = Clock::now();
        if (!force && now - last < std::chrono::seconds(1)) return;
        last = now;
        std::ostringstream o;
        o << "{\"image\": \"" << esc(image) << "\", \"phase\": \"" << phase << "\", \"done\": " << done
          << ", \"total\": " << total << ", \"ok\": " << ok << ", \"failed\": " << failures.size()
          << ", \"elapsed_s\": " << static_cast<long long>(seconds_since(start) + 0.5) << ", \"left_s\": null"
          << ", \"failures\": [";
        for (std::size_t i = 0; i < failures.size(); ++i) o << (i ? ", " : "") << failures[i];
        o << "], \"recent\": [";
        for (std::size_t i = 0; i < recent.size(); ++i) o << (i ? ", " : "") << recent[i];
        o << "], \"updated\": " << static_cast<long long>(std::time(nullptr)) << "}";
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        auto tmp = file;
        tmp += ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f) return;
            f << o.str();
        }
        std::filesystem::rename(tmp, file, ec);  // a reader holding it open: the next write catches up
    }
};

void usage() {
    std::fprintf(stderr,
                 "usage: cdal-resolve <exe-or-cddump> <cdal-signatures.cdal> -o <out.json> [--allow-hooked]\n"
                 "                    [--progress-file <file>]\n"
                 "Resolves every signature of the database against the image and writes the results as JSON.\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string image_path, db_path, out_path, progress_path;
    bool allow_hooked = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if ((a == "-o" || a == "--out") && i + 1 < argc) out_path = argv[++i];
        else if (a == "--progress-file" && i + 1 < argc) progress_path = argv[++i];
        else if (a == "--allow-hooked") allow_hooked = true;
        else if (a == "-h" || a == "--help") {
            usage();
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            usage();
            return 2;
        } else if (image_path.empty()) image_path = a;
        else if (db_path.empty()) db_path = a;
        else {
            usage();
            return 2;
        }
    }
    if (image_path.empty() || db_path.empty() || out_path.empty()) {
        usage();
        return 2;
    }
    const auto t0 = Clock::now();
    Progress progress;
    progress.file = progress_path;
    progress.image = image_path;

    progress.set_phase("loading the image");
    std::vector<std::uint8_t> mem, dbbytes;
    std::string err;
    if (!cdal_pe::load_image(image_path, mem, err)) {
        std::fprintf(stderr, "error: %s: %s\n", image_path.c_str(), err.c_str());
        return 1;
    }
    if (!cdal_pe::read_file(db_path, dbbytes, err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    const double t_load = seconds_since(t0);

    // The database comes only from the given file: Options::directory names a folder that does not exist, so no
    // other .cdal (one with stored values for this build) is picked instead of it.
    cdal::Options opt;
    opt.module_base = mem.data();
    opt.module_size = mem.size();
    opt.embedded_data = dbbytes.data();
    opt.embedded_size = dbbytes.size();
    opt.directory = std::filesystem::path(out_path).string() + ".no-database-folder";
    opt.allow_scan = true;
    opt.allow_hooked = allow_hooked;
    cdal::Library lib;
    if (!lib.init(opt)) {
        std::fprintf(stderr, "error: %s\n", lib.last_error().c_str());
        return 1;
    }
    if (lib.source() != "embedded") {
        std::fprintf(stderr, "error: a database other than %s was loaded (%s)\n", db_path.c_str(), lib.source().c_str());
        return 1;
    }
    const auto& entries = lib.database()->entries();
    progress.total = entries.size();

    progress.set_phase("scanning every signature in batch passes");
    const auto t1 = Clock::now();
    const std::size_t batched = lib.prefetch();
    const double t_prefetch = seconds_since(t1);

    progress.set_phase("resolving");
    const auto t2 = Clock::now();
    std::ostringstream ids;
    std::size_t resolved = 0, failed = 0, n = 0;
    for (const auto& e : entries) {
        const auto results = lib.resolve_signatures(e.id);
        std::vector<std::size_t> matched;
        std::set<std::uint64_t> values;
        for (std::size_t k = 0; k < results.size(); ++k)
            if (results[k].ok) {
                matched.push_back(k);
                values.insert(results[k].value);
            }
        bool ok = !matched.empty() && values.size() == 1;
        std::string why;
        if (ok && e.kind == cdal::Kind::VTable) {
            cdal::detail::VtableEvidence evidence;
            const auto sigs = lib.database()->signatures(e);
            for (const auto k : matched) evidence.add(sigs[k]);
            if (const auto error = evidence.error()) {
                ok = false;
                why = error;
            }
        }
        if (results.empty()) {
            why = "no signatures";
        } else if (values.size() > 1) {
            why = "signatures disagree: ";
            for (std::size_t k = 0; k < matched.size(); ++k)
                why += (k ? ", " : "") + cdal::detail::hex(results[matched[k]].value);
        } else if (matched.empty()) {
            for (std::size_t k = 0; k < results.size(); ++k)
                why += (k ? "; " : "") + std::string("sig ") + std::to_string(k) + ": " + results[k].error + " (" +
                       std::to_string(results[k].matches) + " matches)";
        }
        if (!results.empty()) {
            ok ? ++resolved : ++failed;
            progress.note(e.id, e.name, ok, ok ? cdal::detail::hex(results[matched[0]].value) : why);
        }
        ids << (n++ ? ",\n" : "\n") << "  {\"id\": " << e.id << ", \"name\": \"" << esc(e.name) << "\", \"kind\": \""
            << cdal::to_string(e.kind) << "\", \"ok\": " << (ok ? "true" : "false");
        if (ok) ids << ", \"value\": \"" << cdal::detail::hex(results[matched[0]].value) << "\"";
        else ids << ", \"error\": \"" << esc(why) << "\"";
        ids << ", \"matched\": [";
        for (std::size_t k = 0; k < matched.size(); ++k) ids << (k ? ", " : "") << matched[k];
        ids << "], \"signatures\": [";
        for (std::size_t k = 0; k < results.size(); ++k) {
            const auto& r = results[k];
            ids << (k ? ", " : "") << "{\"ok\": " << (r.ok ? "true" : "false");
            if (r.ok) ids << ", \"value\": \"" << cdal::detail::hex(r.value) << "\", \"is_value\": " << (r.is_value ? "true" : "false");
            else ids << ", \"error\": \"" << esc(r.error) << "\"";
            ids << ", \"matches\": " << r.matches << ", \"hooked\": " << (r.hooked ? "true" : "false") << "}";
        }
        ids << "]}";
        progress.done = n;
        progress.write();
    }
    const double t_resolve = seconds_since(t2);
    progress.phase = "done";
    progress.write(true);

    const auto& img = lib.image();
    std::ofstream f(out_path, std::ios::binary | std::ios::trunc);
    if (!f) {
        std::fprintf(stderr, "error: cannot write %s\n", out_path.c_str());
        return 1;
    }
    f << "{\"cdal_resolve\": 1, \"library\": \"" CDAL_VERSION_STRING "\", \"image\": \"" << esc(image_path)
      << "\", \"database\": \"" << esc(db_path) << "\", \"pe_timestamp\": \"" << cdal::detail::hex(img.timestamp())
      << "\", \"size_of_image\": \"" << cdal::detail::hex(img.size_of_image()) << "\", \"allow_hooked\": "
      << (allow_hooked ? "true" : "false") << ", \"resolved\": " << resolved << ", \"failed\": " << failed
      << ", \"batched\": " << batched << ",\n \"seconds\": {\"load\": " << t_load << ", \"prefetch\": " << t_prefetch
      << ", \"resolve\": " << t_resolve << ", \"total\": " << seconds_since(t0) << "}, \"peak_rss_mb\": "
      << peak_rss_mb() << ",\n \"ids\": [" << ids.str() << "\n]}\n";
    f.close();
    if (!f) {
        std::fprintf(stderr, "error: cannot write %s\n", out_path.c_str());
        return 1;
    }
    std::fprintf(stderr, "cdal-resolve: %zu resolved, %zu failed; load %.1f s, batch scan %.1f s, resolve %.1f s, "
                         "peak %zu MB; wrote %s\n",
                 resolved, failed, t_load, t_prefetch, t_resolve, peak_rss_mb(), out_path.c_str());
    return 0;
}
