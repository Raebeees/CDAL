// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>

namespace bsx::preflight {

struct Result {
    bool ok = false;
    bool loaded_here = false;
    std::string error;
    HMODULE module = nullptr;
};

// Every cdal.dll symbol imported by BSX.asi (linked via /DELAYLOAD:cdal.dll on MSVC).
// Calling any of them when missing or from an incompatible cdal.dll raises a delay-load
// exception; checking them via GetProcAddress first lets BSX write bsx.log and stay idle.
inline constexpr const char* kRequiredCdalExports[] = {
    "cdal_init",
    "cdal_last_error",
    "cdal_library_version",
    "cdal_build_name",
    "cdal_build_matched",
    "cdal_build_supports",
    "cdal_require",
    "cdal_lookup",
    "cdal_address",
    "cdal_value",
    "cdal_read_original",
    "cdal_write_report",
    "cdal_hook_function",
    "cdal_hook_function_id",
    "cdal_hook_mid_id",
    "cdal_unhook",
};

inline Result check_cdal_module(HMODULE mod, const char* bsx_version) {
    Result r{};
    r.module = mod;
    if (!mod) {
        r.error = "cdal.dll was not found next to CrimsonDesert.exe; install CDAL and BSX from the same release";
        return r;
    }
    std::string ver_tag;
    using VersionFn = const char* (*)(void);
    if (auto fn = reinterpret_cast<VersionFn>(::GetProcAddress(mod, "cdal_library_version"))) {
        if (const char* v = fn()) {
            if (v[0]) ver_tag = std::string(" (found version ") + v + ")";
        }
    }
    for (const char* name : kRequiredCdalExports) {
        if (!::GetProcAddress(mod, name)) {
            r.error = std::string("cdal.dll") + ver_tag + " is incompatible with BSX " +
                      (bsx_version ? bsx_version : "") + " (missing " + name +
                      "); install CDAL and BSX from the same release";
            return r;
        }
    }
    r.ok = true;
    return r;
}

inline Result check_cdal_at_path(const std::filesystem::path& dll_path, const char* bsx_version,
                                 bool allow_already_loaded = true) {
    HMODULE mod = allow_already_loaded ? ::GetModuleHandleW(L"cdal.dll") : nullptr;
    bool loaded_here = false;
    if (!mod) {
        std::error_code ec;
        if (!std::filesystem::exists(dll_path, ec)) {
            Result r{};
            r.error = "cdal.dll was not found at \"" + dll_path.filename().string() +
                      "\" next to CrimsonDesert.exe; install CDAL and BSX from the same release";
            return r;
        }
        mod = ::LoadLibraryExW(dll_path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!mod) {
            const DWORD err = ::GetLastError();
            Result r{};
            r.error = "could not load cdal.dll (win32 error " + std::to_string(err) +
                      "); install CDAL and BSX from the same release";
            return r;
        }
        loaded_here = true;
    }
    auto r = check_cdal_module(mod, bsx_version);
    if (!r.ok && loaded_here) {
        ::FreeLibrary(mod);
        r.module = nullptr;
        loaded_here = false;
    }
    r.loaded_here = loaded_here;
    return r;
}

// Writes a standalone error line to BSX/bsx.log (rotating previous log to BSX/bsx.old.log)
// without touching cdal.dll or starting BufferedLog's background thread.
inline bool write_preflight_log(const std::filesystem::path& bsx_dir, const std::string& message) {
    std::error_code ec;
    std::filesystem::create_directories(bsx_dir, ec);
    const auto log_path = bsx_dir / L"bsx.log";
    const auto old_path = bsx_dir / L"bsx.old.log";
    if (std::filesystem::exists(log_path, ec)) {
        ::MoveFileExW(log_path.c_str(), old_path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    HANDLE h = ::CreateFileW(log_path.c_str(), GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    SYSTEMTIME st{};
    ::GetLocalTime(&st);
    char header[64];
    const int n = std::snprintf(header, sizeof header,
                                "%04u-%02u-%02u %02u:%02u:%02u.%03u error [BSX] ",
                                st.wYear, st.wMonth, st.wDay,
                                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    std::string line;
    if (n > 0) line.assign(header, static_cast<size_t>(n));
    line += message;
    line += "\n";

    DWORD written = 0;
    const BOOL ok = ::WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    ::CloseHandle(h);
    return ok && written == line.size();
}

}  // namespace bsx::preflight
#endif
