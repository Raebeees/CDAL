// CDAL - Crimson Desert Address Library
//
// Header-only C++17 core. Maps stable numeric IDs to addresses and values in
// the running game, so plugins stop carrying their own signatures.
//
//   #include <cdal/cdal.hpp>
//   #include <cdal/ids.hpp>
//
//   if (!cdal::init()) log(cdal::last_error());
//   auto world = cdal::ptr<WorldSystem**>(cdal::ids::WorldSystem::sInstance);
//
// Lookup order for every ID:
//   1. the database built for this exact executable (stored value), else
//   2. the entry's signatures, scanned lazily in the live module, else
//   3. unavailable (address() returns 0, require() reports it).
//
// Define CDAL_SHARED before including to route the global functions through
// the shared runtime (cdal.dll, see cdal.h) instead of a private copy.
//
// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define CDAL_VERSION_MAJOR 0
#define CDAL_VERSION_MINOR 9
#define CDAL_VERSION_PATCH 2
#define CDAL_VERSION_STRING "0.9.2"

namespace cdal {

inline constexpr std::uint16_t kFormatVersion = 1;
inline constexpr std::size_t kHeaderSize = 64;
inline constexpr std::size_t kEntrySize = 24;
inline constexpr std::size_t kSignatureSize = 16;
inline constexpr std::size_t kAdapterHeaderSize = 16;
inline constexpr std::size_t kAdapterRecordSize = 32;

// Function: a function entry point.   Code: an instruction inside a function (a hook site).
// Data: a global variable.            VTable: a virtual function table.
// Offset: a plain value such as a struct member offset, read out of an instruction.
enum class Kind : std::uint8_t { Unknown = 0, Function = 1, Data = 2, VTable = 3, Offset = 4, Code = 5 };

// Missing:  no stored value for this build.
// Resolved: value produced by the signature pipeline for this exact build.
// Verified: Resolved, and checked by hand.
// Scanned:  resolved at runtime from a signature (no database for this build).
// Adapted:  served by a contract adapter in cdal.dll targeting another ID on this build.
enum class Status : std::uint8_t { Missing = 0, Resolved = 1, Verified = 2, Scanned = 3, Adapted = 4 };

enum class AdapterKind : std::uint8_t {
    None = 0,
    InsertArg = 1,
    MoveArg = 2,
    DropArg = 3,
    ReturnPtrToValue = 4,
    RegAlias = 5,
    ReturnAddressMap = 6
};

enum AdapterFlags : std::uint8_t {
    kAdapterFlagChecked = 1u << 0,
    kAdapterFlagReturnsOutPtr = 1u << 1,
    kAdapterFlagSourceConst = 1u << 2,
    kAdapterFlagScalarToOutPtr = 1u << 3
};

enum FileFlags : std::uint16_t {
    kFlagHasValues = 1u << 0,  // values were resolved against the exe named by the fingerprint
    kFlagRuntime = 1u << 1,    // produced from an in-game report, not the CI pipeline
    kFlagCheckedIds = 1u << 2, // CHKD trailer present
    kFlagBsxChecked = 1u << 3, // BSX was checked in game on this build (build file `bsx_checked`)
    kFlagHasAdapters = 1u << 4 // ADPT chunk present between Signatures and Strings
};

inline const char* to_string(Kind k) {
    switch (k) {
    case Kind::Function: return "function";
    case Kind::Data: return "data";
    case Kind::VTable: return "vtable";
    case Kind::Offset: return "offset";
    case Kind::Code: return "code";
    default: return "unknown";
    }
}

inline const char* to_string(Status s) {
    switch (s) {
    case Status::Resolved: return "resolved";
    case Status::Verified: return "verified";
    case Status::Scanned: return "scanned";
    case Status::Adapted: return "adapted";
    default: return "missing";
    }
}

inline bool is_address(Kind k) {
    return k == Kind::Function || k == Kind::Code || k == Kind::Data || k == Kind::VTable;
}

namespace detail {

template <class T>
T load(const std::uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

inline bool parse_int(std::string_view s, std::int64_t& out) {
    if (s.empty()) return false;
    bool neg = false;
    if (s[0] == '-' || s[0] == '+') {
        neg = s[0] == '-';
        s.remove_prefix(1);
    }
    int base = 10;
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s.remove_prefix(2);
    }
    if (s.empty()) return false;
    std::uint64_t v = 0;
    for (char c : s) {
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        if (v > (UINT64_MAX >> 4)) return false;
        v = v * static_cast<std::uint64_t>(base) + static_cast<std::uint64_t>(d);
    }
    if (v > static_cast<std::uint64_t>(INT64_MAX)) return false;
    out = neg ? -static_cast<std::int64_t>(v) : static_cast<std::int64_t>(v);
    return true;
}

inline std::vector<std::string_view> split(std::string_view s, char sep) {
    std::vector<std::string_view> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == sep) {
            out.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

inline std::vector<std::string_view> words(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
        std::size_t j = i;
        while (j < s.size() && !(s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) ++j;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

inline std::string hex(std::uint64_t v) {
    char buf[24];
    std::snprintf(buf, sizeof buf, "0x%llX", static_cast<unsigned long long>(v));
    return buf;
}

inline void set_err(std::string* err, std::string msg) {
    if (err) *err = std::move(msg);
}

// 64-bit FNV-1a: names a database's exact bytes in scan-cache file names and checks cache lines.
inline std::uint64_t fnv1a64(const void* data, std::size_t n) {
    std::uint64_t h = 1469598103934665603ull;
    const auto* p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

// UTF-8 <-> path, valid in C++17 and in C++20 (where u8string() returns std::u8string).
inline std::string path_utf8(const std::filesystem::path& p) {
#if defined(__cpp_char8_t)
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
#else
    return p.u8string();
#endif
}

inline std::filesystem::path path_from_utf8(std::string_view s) {
#if defined(__cpp_char8_t)
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
#else
    return std::filesystem::u8path(s.begin(), s.end());
#endif
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Pattern: "48 8B 05 ?? ?? ?? ?? 48 85 C0". "?" and "??" are full-byte wildcards.
// ---------------------------------------------------------------------------
class Pattern {
public:
    static std::optional<Pattern> parse(std::string_view text, std::string* err = nullptr) {
        Pattern p;
        for (auto tok : detail::words(text)) {
            if (tok == "?" || tok == "??") {
                p.bytes_.push_back(0);
                p.mask_.push_back(0);
                continue;
            }
            std::int64_t v = 0;
            if (tok.size() != 2 || !detail::parse_int(std::string("0x") + std::string(tok), v)) {
                detail::set_err(err, "bad pattern token '" + std::string(tok) + "'");
                return std::nullopt;
            }
            p.bytes_.push_back(static_cast<std::uint8_t>(v));
            p.mask_.push_back(1);
        }
        if (p.bytes_.empty()) {
            detail::set_err(err, "empty pattern");
            return std::nullopt;
        }
        if (std::find(p.mask_.begin(), p.mask_.end(), 1) == p.mask_.end()) {
            detail::set_err(err, "pattern has no fixed bytes");
            return std::nullopt;
        }
        p.anchor_ = p.pick_anchor();
        return p;
    }

    // The pattern of an expect or find_in_func op's bytes (-1 for any). Needs at least one fixed byte.
    static Pattern from_tokens(const std::vector<std::int16_t>& tokens) {
        Pattern p;
        for (const auto t : tokens) {
            p.bytes_.push_back(t < 0 ? 0 : static_cast<std::uint8_t>(t));
            p.mask_.push_back(t < 0 ? 0 : 1);
        }
        p.anchor_ = p.pick_anchor();
        return p;
    }

    std::size_t size() const { return bytes_.size(); }

    bool matches(const std::uint8_t* at) const {
        for (std::size_t i = 0; i < bytes_.size(); ++i)
            if (mask_[i] && at[i] != bytes_[i]) return false;
        return true;
    }

    bool fixed(std::size_t i) const { return mask_[i] != 0; }
    std::uint8_t byte(std::size_t i) const { return bytes_[i]; }

    std::size_t fixed_from(std::size_t from) const {
        return from >= mask_.size() ? 0 : static_cast<std::size_t>(std::count(mask_.begin() + from, mask_.end(), 1));
    }

    // The tokens from `from` on as a pattern of their own. Needs fixed_from(from) > 0.
    Pattern tail(std::size_t from) const {
        Pattern p;
        p.bytes_.assign(bytes_.begin() + static_cast<std::ptrdiff_t>(from), bytes_.end());
        p.mask_.assign(mask_.begin() + static_cast<std::ptrdiff_t>(from), mask_.end());
        p.anchor_ = p.pick_anchor();
        return p;
    }

    // Calls f(offset relative to data) for every match, overlapping ones included, until f returns false.
    template <class F>
    void for_each_match(const std::uint8_t* data, std::size_t len, F&& f) const {
        const std::size_t n = bytes_.size();
        if (len < n) return;
        const std::uint8_t a = bytes_[anchor_];
        const std::size_t last_anchor = (len - n) + anchor_;
        std::size_t pos = anchor_;
        while (pos <= last_anchor) {
            const void* hit = std::memchr(data + pos, a, last_anchor - pos + 1);
            if (!hit) break;
            const std::size_t ap = static_cast<std::size_t>(static_cast<const std::uint8_t*>(hit) - data);
            const std::size_t start = ap - anchor_;
            if (matches(data + start) && !f(start)) return;
            pos = ap + 1;
        }
    }

    // Appends match offsets (relative to data) to out, stopping once out holds max_total.
    void find(const std::uint8_t* data, std::size_t len, std::vector<std::size_t>& out,
              std::size_t max_total, std::size_t offset_bias = 0) const {
        if (out.size() >= max_total) return;
        for_each_match(data, len, [&](std::size_t start) {
            out.push_back(start + offset_bias);
            return out.size() < max_total;
        });
    }

    std::string str() const {
        std::string s;
        char buf[4];
        for (std::size_t i = 0; i < bytes_.size(); ++i) {
            if (i) s += ' ';
            if (!mask_[i]) {
                s += "??";
            } else {
                std::snprintf(buf, sizeof buf, "%02X", bytes_[i]);
                s += buf;
            }
        }
        return s;
    }

private:
    // Anchor the memchr on the fixed byte least likely to be common in x64 code.
    std::size_t pick_anchor() const {
        auto score = [](std::uint8_t b) {
            switch (b) {
            case 0x00: case 0xCC: case 0xFF: case 0x48: case 0x8B: case 0x89: case 0x4C:
            case 0x0F: case 0xE8: case 0x24: case 0x44: case 0x8D: case 0xC3: case 0x90:
                return 0;
            default:
                return 1;
            }
        };
        std::size_t best = 0;
        int best_score = -1;
        for (std::size_t i = 0; i < bytes_.size(); ++i) {
            if (!mask_[i]) continue;
            int s = score(bytes_[i]);
            if (s > best_score) {
                best = i;
                best_score = s;
                if (s == 1) break;
            }
        }
        return best;
    }

    std::vector<std::uint8_t> bytes_;
    std::vector<std::uint8_t> mask_;
    std::size_t anchor_ = 0;
};

// ---------------------------------------------------------------------------
// Recipe: what to do with a match. Ops separated by ';'.
//   add N            cursor += N
//   rip D L          cursor = cursor + L + int32 at (cursor + D)   (RIP-relative operand)
//   call             same as "rip 1 5" (E8/E9 rel32)
//   read T N         value = T at (cursor + N); T in u8 u16 u32 u64 i8 i16 i32 i64. Must be last.
//   read store32 N   nonnegative displacement of mov [rsi/rdi + disp], eax at cursor + N, including implicit zero.
//   ptr N            cursor = the 64-bit pointer at (cursor + N), as an RVA (a vtable slot, or an entry of
//                    a table of function pointers)
//   expect P         fail unless the bytes at the cursor match pattern P (?? = any byte); cursor unchanged
//   func_start       cursor = the start of the function holding it: the exception directory (.pdata) entry that
//                    contains the cursor, followed through UNW_FLAG_CHAININFO to the primary function (at most
//                    8 hops). Fails if no entry contains the cursor or the unwind information is unreadable.
//   find_in_func P   cursor = the one match of pattern P inside the function holding the cursor (its primary
//                    range and every chained part, 512 KB at most). Fails on no match or more than one.
//   find_ptr         cursor = the one 8-aligned 64-bit pointer in the data sections pointing to the cursor.
// Without a read, the result is the cursor as an RVA.
// ---------------------------------------------------------------------------
struct Op {
    enum class Type : std::uint8_t { Add, Rip, Read, Ptr, Expect, ReadXor32, ReadSub32, FuncStart, FindInFunc, FindPtr,
                                     ReadStore32 };
    Type type = Type::Add;
    std::int64_t a = 0;
    std::int64_t b = 0;
    std::uint8_t width = 0;
    bool is_signed = false;
    std::vector<std::int16_t> expect;  // Expect, FindInFunc: the bytes, -1 for any
};

class Recipe {
public:
    static std::optional<Recipe> parse(std::string_view text, std::string* err = nullptr) {
        Recipe r;
        for (auto part : detail::split(text, ';')) {
            auto w = detail::words(part);
            if (w.empty()) continue;
            if (r.produces_value()) {
                detail::set_err(err, "'read' must be the last op");
                return std::nullopt;
            }
            Op op;
            if (w[0] == "add" && w.size() == 2 && detail::parse_int(w[1], op.a)) {
                op.type = Op::Type::Add;
            } else if (w[0] == "rip" && w.size() == 3 && detail::parse_int(w[1], op.a) &&
                       detail::parse_int(w[2], op.b)) {
                op.type = Op::Type::Rip;
            } else if (w[0] == "call" && w.size() == 1) {
                op.type = Op::Type::Rip;
                op.a = 1;
                op.b = 5;
            } else if (w[0] == "read" && w.size() == 3 && w[1] == "xor32" && detail::parse_int(w[2], op.a)) {
                op.type = Op::Type::ReadXor32;
                op.width = 11;
            } else if (w[0] == "read" && w.size() == 3 && w[1] == "sub32" && detail::parse_int(w[2], op.a)) {
                op.type = Op::Type::ReadSub32;
                op.width = 12;
            } else if (w[0] == "read" && w.size() == 3 && w[1] == "store32" && detail::parse_int(w[2], op.a)) {
                op.type = Op::Type::ReadStore32;
                op.width = 6;  // Maximum instruction length for the hooked-byte check.
            } else if (w[0] == "read" && w.size() == 3 && parse_type(w[1], op) &&
                       detail::parse_int(w[2], op.a)) {
                op.type = Op::Type::Read;
            } else if (w[0] == "ptr" && w.size() == 2 && detail::parse_int(w[1], op.a)) {
                op.type = Op::Type::Ptr;
                op.width = 8;
            } else if (w[0] == "expect" && w.size() >= 2 && w.size() <= 256 && parse_expect(w, op)) {
                op.type = Op::Type::Expect;
                op.width = static_cast<std::uint8_t>(op.expect.size());
            } else if (w[0] == "func_start" && w.size() == 1) {
                op.type = Op::Type::FuncStart;
            } else if (w[0] == "find_in_func" && w.size() >= 2 && w.size() <= 256 && parse_expect(w, op)) {
                op.type = Op::Type::FindInFunc;
                op.width = static_cast<std::uint8_t>(op.expect.size());
            } else if (w[0] == "find_ptr" && w.size() == 1) {
                op.type = Op::Type::FindPtr;
            } else {
                detail::set_err(err, "bad recipe op '" + std::string(part) + "'");
                return std::nullopt;
            }
            r.ops_.push_back(op);
        }
        return r;
    }

    const std::vector<Op>& ops() const { return ops_; }
    bool produces_value() const { return !ops_.empty() &&
        (ops_.back().type == Op::Type::Read || ops_.back().type == Op::Type::ReadXor32 ||
         ops_.back().type == Op::Type::ReadSub32 || ops_.back().type == Op::Type::ReadStore32); }

private:
    static bool parse_expect(const std::vector<std::string_view>& w, Op& op) {
        bool fixed = false;
        for (std::size_t i = 1; i < w.size(); ++i) {
            const auto t = w[i];
            if (t == "?" || t == "??") {
                op.expect.push_back(-1);
                continue;
            }
            std::int64_t v = 0;
            if (t.size() != 2 || !std::isxdigit(static_cast<unsigned char>(t[0])) ||
                !std::isxdigit(static_cast<unsigned char>(t[1])) || !detail::parse_int("0x" + std::string(t), v))
                return false;
            op.expect.push_back(static_cast<std::int16_t>(v));
            fixed = true;
        }
        return fixed;
    }

    static bool parse_type(std::string_view t, Op& op) {
        if (t.size() < 2 || (t[0] != 'u' && t[0] != 'i')) return false;
        op.is_signed = t[0] == 'i';
        auto bits = t.substr(1);
        if (bits == "8") op.width = 1;
        else if (bits == "16") op.width = 2;
        else if (bits == "32") op.width = 4;
        else if (bits == "64") op.width = 8;
        else return false;
        return true;
    }

    std::vector<Op> ops_;
};

// ---------------------------------------------------------------------------
// Image: a PE32+ module in loaded (mapped) layout. RVA == offset from base.
// ---------------------------------------------------------------------------
struct Section {
    std::string name;
    std::uint32_t rva = 0;
    std::uint32_t size = 0;
    std::uint32_t characteristics = 0;
    bool executable() const { return (characteristics & 0x20000000u) || (characteristics & 0x20u); }
};

class Image {
public:
    // size_limit caps reads to a buffer smaller than SizeOfImage (0 = trust the header).
    static std::optional<Image> from_mapped(const std::uint8_t* base, std::size_t size_limit = 0,
                                            std::string* err = nullptr) {
        auto fail = [&](const char* m) {
            detail::set_err(err, m);
            return std::nullopt;
        };
        if (!base) return fail("null module base");
        if (size_limit && size_limit < 0x40) return fail("image too small");
        if (base[0] != 'M' || base[1] != 'Z') return fail("missing MZ header");
        const auto lfanew = detail::load<std::uint32_t>(base + 0x3C);
        if (size_limit && std::uint64_t{lfanew} + 24 + 0xF0 > size_limit) return fail("truncated PE header");
        const std::uint8_t* pe = base + lfanew;
        if (std::memcmp(pe, "PE\0\0", 4) != 0) return fail("missing PE signature");
        const auto nsec = detail::load<std::uint16_t>(pe + 6);
        const auto opt_size = detail::load<std::uint16_t>(pe + 20);
        const std::uint8_t* opt = pe + 24;
        if (detail::load<std::uint16_t>(opt) != 0x20B) return fail("not a PE32+ (x64) image");

        Image img;
        img.base_ = base;
        img.timestamp_ = detail::load<std::uint32_t>(pe + 8);
        img.header_base_ = detail::load<std::uint64_t>(opt + 24);
        img.size_of_image_ = detail::load<std::uint32_t>(opt + 56);
        img.size_ = img.size_of_image_;
        if (size_limit && size_limit < img.size_) img.size_ = size_limit;

        const std::uint8_t* sh = opt + opt_size;
        if (static_cast<std::size_t>(sh - base) + static_cast<std::size_t>(nsec) * 40 > img.size_)
            return fail("section table out of bounds");
        for (std::uint16_t i = 0; i < nsec; ++i, sh += 40) {
            Section s;
            char name[9] = {};
            std::memcpy(name, sh, 8);
            s.name = name;
            const auto vsize = detail::load<std::uint32_t>(sh + 8);
            const auto rawsize = detail::load<std::uint32_t>(sh + 16);
            s.rva = detail::load<std::uint32_t>(sh + 12);
            s.size = vsize ? vsize : rawsize;
            s.characteristics = detail::load<std::uint32_t>(sh + 36);
            if (s.rva >= img.size_) continue;
            if (static_cast<std::uint64_t>(s.rva) + s.size > img.size_)
                s.size = static_cast<std::uint32_t>(img.size_ - s.rva);
            img.sections_.push_back(std::move(s));
        }
        // Exception directory (.pdata): where the functions are, for misplaced-value checks.
        if (opt_size >= 112 + 4 * 8 && detail::load<std::uint32_t>(opt + 108) > 3) {
            const auto rva = detail::load<std::uint32_t>(opt + 112 + 3 * 8);
            const auto size = detail::load<std::uint32_t>(opt + 112 + 3 * 8 + 4);
            if (rva && size >= 12 && img.contains(rva, size)) {
                img.pdata_rva_ = rva;
                img.pdata_count_ = size / 12;
            }
        }
        return img;
    }

#ifdef _WIN32
    static std::optional<Image> main_module(std::string* err = nullptr) {
        return from_mapped(reinterpret_cast<const std::uint8_t*>(::GetModuleHandleW(nullptr)), 0, err);
    }
#endif

    const std::uint8_t* base() const { return base_; }
    std::size_t size() const { return size_; }
    std::uint32_t timestamp() const { return timestamp_; }
    std::uint32_t size_of_image() const { return size_of_image_; }
    // OptionalHeader.ImageBase. A loaded module and a cdal-dump hold the address it was loaded at.
    std::uint64_t header_base() const { return header_base_; }
    const std::vector<Section>& sections() const { return sections_; }
    bool contains(std::uint64_t rva, std::size_t n) const { return rva <= size_ && n <= size_ - rva; }

    // The section holding rva, or nullptr.
    const Section* section_at(std::uint64_t rva) const {
        for (const auto& s : sections_)
            if (rva >= s.rva && rva < static_cast<std::uint64_t>(s.rva) + s.size) return &s;
        return nullptr;
    }

    // True if rva is inside a function range of the exception directory; *begin gets its start.
    // False when the image has no readable exception directory.
    bool in_function(std::uint64_t rva, std::uint32_t* begin = nullptr) const;

    // The exception directory (.pdata): its RVA and number of 12-byte entries (0 when there is none).
    std::uint32_t pdata_rva() const { return pdata_rva_; }
    std::size_t pdata_count() const { return pdata_count_; }

private:
    const std::uint8_t* base_ = nullptr;
    std::size_t size_ = 0;
    std::uint32_t timestamp_ = 0;
    std::uint32_t size_of_image_ = 0;
    std::uint64_t header_base_ = 0;
    std::vector<Section> sections_;
    std::uint32_t pdata_rva_ = 0;
    std::size_t pdata_count_ = 0;
};

struct Resolution {
    bool ok = false;
    bool is_value = false;  // true: value is a plain value (read op); false: value is an RVA
    bool hooked = false;    // matched past a hook jump that another mod wrote over the pattern's start
    std::uint64_t value = 0;
    std::size_t matches = 0;
    std::string error;
};

namespace detail {

// Hooked starts. Inline hooks (MinHook, SafetyHook, Detours, ...) replace a function's first
// instructions with a jump and leave the rest alone. The bytes they took end on an instruction
// boundary at most kMaxInsn - 1 bytes past the jump, padded with NOP or INT3 or left as they were.
constexpr std::size_t kMaxInsn = 15;
constexpr std::size_t kHookedTailFixed = 10;  // fixed bytes the pattern needs past that window
constexpr std::size_t kHookJumps[] = {2, 5, 6, 12, 14};
constexpr std::size_t kHotPatch = 5;  // MinHook's hot patch also writes a jmp rel32 just before the start

// Length of the hook jump at p, 0 if there is none. `before` and `after` bound what is readable around p.
inline std::size_t hook_jump(const std::uint8_t* p, std::size_t before, std::size_t after) {
    if (after >= 14 && p[0] == 0xFF && p[1] == 0x25 && load<std::uint32_t>(p + 2) == 0) return 14;  // jmp [rip+0]; dq target
    if (after >= 6 && p[0] == 0xFF && p[1] == 0x25) return 6;  // jmp [rip+disp32]
    if (after >= 12 && p[0] == 0x48 && p[1] == 0xB8 && p[10] == 0xFF && p[11] == 0xE0) return 12;  // mov rax, imm64; jmp rax
    if (after >= 5 && p[0] == 0xE9) return 5;  // jmp rel32
    if (after >= 2 && before >= kHotPatch && p[0] == 0xEB && p[1] == 0xF9 && p[-5] == 0xE9) return 2;  // hot patch
    return 0;
}

// Appends offsets where pat matches once a hook jump at its start is allowed for: the jump, then
// up to kMaxInsn - 1 bytes that are the pattern's own, NOP or INT3, then the rest of the pattern exactly.
inline void find_hooked(const Pattern& pat, const std::uint8_t* data, std::size_t len, std::vector<std::size_t>& out,
                        std::size_t max_total, std::size_t offset_bias) {
    const std::size_t n = pat.size();
    std::size_t longest = 0;  // longest jump that still leaves enough of the pattern to match exactly
    for (std::size_t j : kHookJumps)
        if (n > j + kMaxInsn - 1 && pat.fixed_from(j + kMaxInsn - 1) >= kHookedTailFixed) longest = j;
    if (!longest || out.size() >= max_total || len <= longest + kMaxInsn - 1) return;
    const std::size_t from = longest + kMaxInsn - 1;
    pat.tail(from).for_each_match(data + from, len - from, [&](std::size_t s) {
        const std::size_t j = hook_jump(data + s, s, len - s);
        if (!j || j > longest) return true;
        for (std::size_t i = j; i < from; ++i) {
            const std::uint8_t b = data[s + i];
            const bool own = !pat.fixed(i) || b == pat.byte(i);
            if (i < j + kMaxInsn - 1 ? !(own || b == 0x90 || b == 0xCC) : !own) return true;
        }
        out.push_back(s + offset_bias);
        return out.size() < max_total;
    });
}

// True if the recipe reads (rip or read) bytes that the hook jump at a hooked match may have overwritten.
inline bool recipe_reads_hooked(const Recipe& recipe, const Image& img, std::uint64_t at) {
    const std::size_t j = hook_jump(img.base() + at, static_cast<std::size_t>(at), img.size() - static_cast<std::size_t>(at));
    const std::int64_t lo = j == 2 ? -static_cast<std::int64_t>(kHotPatch) : 0;
    const std::int64_t hi = static_cast<std::int64_t>(j + kMaxInsn - 1);
    std::int64_t off = 0;
    bool unknown = false;  // after func_start the cursor may be the hooked start itself, at an unknown offset
    for (const auto& op : recipe.ops()) {
        if (op.type == Op::Type::FindInFunc) return true;  // it reads the whole function, the hooked bytes too
        if (op.type == Op::Type::FuncStart) {
            unknown = true;
            continue;
        }
        if (unknown) return true;
        if (op.type == Op::Type::FindPtr) return false;  // scans data sections, not the hooked bytes at the cursor
        if (op.type == Op::Type::Add) {
            off += op.a;
            continue;
        }
        const std::int64_t first = off + op.a;
        const std::int64_t width = op.type == Op::Type::Rip ? 4 : op.width;
        if (op.type == Op::Type::Expect) {
            if (first < hi && first + width > lo) return true;
            continue;  // it doesn't move the cursor
        }
        return first < hi && first + width > lo;  // later ops follow the pointer out of the pattern
    }
    return false;
}

// Calls fn(offset, length) for each run of readable bytes in [p, p + n). In a live
// process this skips reserved, guard and no-access pages, so a scan never faults.
template <class Fn>
inline void for_each_readable(const std::uint8_t* p, std::size_t n, Fn&& fn) {
#ifdef _WIN32
    constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    std::size_t done = 0, run = 0;
    bool in_run = false;
    while (done < n) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!::VirtualQuery(p + done, &mbi, sizeof mbi)) break;
        const auto* end = static_cast<const std::uint8_t*>(mbi.BaseAddress) + mbi.RegionSize;
        const std::size_t len = std::min<std::size_t>(n - done, static_cast<std::size_t>(end - (p + done)));
        const bool ok = mbi.State == MEM_COMMIT && (mbi.Protect & kReadable) && !(mbi.Protect & PAGE_GUARD);
        if (ok && !in_run) {
            run = done;
            in_run = true;
        } else if (!ok && in_run) {
            fn(run, done - run);
            in_run = false;
        }
        done += len;
    }
    if (in_run) fn(run, done - run);
#else
    (void)p;
    fn(std::size_t(0), n);
#endif
}

inline bool readable(const std::uint8_t* p, std::size_t n) {
    bool all = false;
    for_each_readable(p, n, [&](std::size_t off, std::size_t len) { all = all || (off == 0 && len == n); });
    return all;
}

// readable(p, n) for bytes next to `known`, a byte just read: true at once when they share its 4 KB page (access
// is per page). VirtualQuery on a large mapped buffer costs about a millisecond, so the RTTI scans ask it only
// for bytes on another page.
inline bool readable_near(const std::uint8_t* known, const std::uint8_t* p, std::size_t n) {
    const auto page = [](const std::uint8_t* a) { return reinterpret_cast<std::uintptr_t>(a) >> 12; };
    return (n && page(p) == page(known) && page(p + n - 1) == page(known)) || readable(p, n);
}
}  // namespace detail

// The entries are sorted by start address (the PE format requires it).
inline bool Image::in_function(std::uint64_t rva, std::uint32_t* begin) const {
    if (!pdata_count_ || !detail::readable(base_ + pdata_rva_, pdata_count_ * 12)) return false;
    const std::uint8_t* t = base_ + pdata_rva_;
    std::size_t lo = 0, hi = pdata_count_;  // first entry that starts after rva
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        if (detail::load<std::uint32_t>(t + mid * 12) <= rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return false;
    const auto b = detail::load<std::uint32_t>(t + (lo - 1) * 12);
    const auto e = detail::load<std::uint32_t>(t + (lo - 1) * 12 + 4);
    if (rva >= e) return false;
    if (begin) *begin = b;
    return true;
}

namespace detail {
constexpr std::uint32_t kScnCntCode = 0x20u;
constexpr std::uint32_t kScnMemExecute = 0x20000000u;

// The characteristic a section needs to be scanned for code signatures: IMAGE_SCN_MEM_EXECUTE when any
// section has it, else IMAGE_SCN_CNT_CODE when any has that, else 0 (every section is scanned). Only
// MEM_EXECUTE marks code the CPU runs; a section that merely says it holds code (.rsrc or .reloc in some
// protected builds) is not scanned when an executable one exists. Mirrors pe.py Image.scan_ranges.
inline std::uint32_t scan_mask(const Image& img) {
    bool exec = false, code = false;
    for (const auto& s : img.sections()) {
        exec = exec || (s.characteristics & kScnMemExecute);
        code = code || (s.characteristics & kScnCntCode);
    }
    return exec ? kScnMemExecute : code ? kScnCntCode : 0u;
}
inline bool scanned(const Section& s, std::uint32_t mask) { return !mask || (s.characteristics & mask); }

// Why a scanned value can't be right whatever the build, or "" (as `cdal resolve` refuses them):
// a function or code site outside the scanned sections, or a global or vtable inside a function.
inline std::string misplaced(const Image& img, Kind kind, std::uint64_t value) {
    if (kind == Kind::Function || kind == Kind::Code) {
        const Section* s = img.section_at(value);
        if (!img.sections().empty() && !(s && scanned(*s, scan_mask(img))))
            return "lands outside the code sections (" + (s ? s->name : std::string("no section")) + ")";
    } else if (kind == Kind::Data || kind == Kind::VTable) {
        std::uint32_t begin = 0;
        if (img.in_function(value, &begin))
            return std::string("a ") + (kind == Kind::Data ? "data" : "vtable") +
                   " ID that lands in code, inside the function at " + hex(begin);
    }
    return {};
}
}  // namespace detail

// Bytes the hook manager in cdal.dll changed in the game's code or data, with the game's own bytes
// that were there. cdal.dll hands these to the scanner (Library::set_hooked_bytes), so CDAL's own
// hooks and patches never hide a signature from it.
struct HookedBytes {
    std::uintptr_t address = 0;          // absolute address in the live module
    std::vector<std::uint8_t> original;  // the game's bytes there
};
using HookedBytesSource = std::function<std::shared_ptr<const std::vector<HookedBytes>>()>;

namespace detail {
// One HookedBytes range, as an RVA in the image being scanned.
struct Overlay {
    std::uint64_t rva = 0;
    const std::uint8_t* bytes = nullptr;
    std::size_t size = 0;
};

// Copies n image bytes at rva into out, with the overlays' bytes put back. False if unreadable.
inline bool read_original(const Image& img, const std::vector<Overlay>* ov, std::uint64_t at, std::size_t n,
                          std::uint8_t* out) {
    if (!img.contains(at, n) || !readable(img.base() + at, n)) return false;
    std::memcpy(out, img.base() + at, n);
    if (ov) {
        for (const auto& o : *ov) {
            const std::uint64_t lo = (std::max)(o.rva, at), hi = (std::min)(o.rva + o.size, at + n);
            if (lo < hi) std::memcpy(out + (lo - at), o.bytes + (lo - o.rva), static_cast<std::size_t>(hi - lo));
        }
    }
    return true;
}

template <class Find, class Done>
inline void for_each_scan_range(const Image& img, Find&& find, Done&& done);

// Matches of pat that cover an overlay, found in a copy of the code around each one with the game's
// bytes put back, merged into hits: sorted, each once, capped at want. hits are the matches in memory
// (the first `want` of them), so the merged list is the first `want` matches of the game's own code.
inline void add_overlay_hits(const Image& img, const Pattern& pat, const std::vector<Overlay>& ov, std::size_t want,
                             std::vector<std::size_t>& hits) {
    const std::size_t n = pat.size();
    const std::uint32_t mask = scan_mask(img);
    const auto covered = [&](std::size_t h) {
        for (const auto& o : ov)
            if (h < o.rva + o.size && h + n > o.rva) return true;
        return false;
    };
    // A patch may have filled the live scan's limit with a match that never existed. In that case
    // refill from the unmodified ranges before merging restored hits, even for prefetched patterns.
    const bool capped = hits.size() == want;
    hits.erase(std::remove_if(hits.begin(), hits.end(), covered), hits.end());
    if (capped && hits.size() < want) {
        hits.clear();
        for_each_scan_range(
            img,
            [&](const std::uint8_t* d, std::size_t len, std::size_t bias) {
                if (hits.size() >= want) return;
                pat.for_each_match(d, len, [&](std::size_t pos) {
                    if (!covered(bias + pos)) hits.push_back(bias + pos);
                    return hits.size() < want;
                });
            },
            [&] { return hits.size() >= want; });
    }
    std::vector<std::size_t> extra;
    for (const auto& o : ov) {
        std::uint64_t lo_bound = 0, hi_bound = img.size();
        if (!img.sections().empty()) {  // only what for_each_scan_range scans
            const auto sec = std::find_if(img.sections().begin(), img.sections().end(), [&](const Section& s) {
                return o.rva >= s.rva && o.rva < static_cast<std::uint64_t>(s.rva) + s.size;
            });
            if (sec == img.sections().end() || !scanned(*sec, mask)) continue;
            lo_bound = sec->rva;
            hi_bound = static_cast<std::uint64_t>(sec->rva) + sec->size;
        }
        const std::uint64_t lo = (std::max)(lo_bound, o.rva >= n - 1 ? o.rva - (n - 1) : 0);
        const std::uint64_t hi = (std::min)(hi_bound, o.rva + o.size + n - 1);
        if (hi <= lo || hi - lo < n) continue;
        std::vector<std::uint8_t> buf(static_cast<std::size_t>(hi - lo));
        if (!read_original(img, &ov, lo, buf.size(), buf.data())) continue;
        std::vector<std::size_t> found;
        pat.find(buf.data(), buf.size(), found, buf.size(), static_cast<std::size_t>(lo));
        for (const std::size_t h : found)
            if (h < o.rva + o.size && h + n > o.rva) extra.push_back(h);
    }
    if (!extra.empty()) hits.insert(hits.end(), extra.begin(), extra.end());
    std::sort(hits.begin(), hits.end());
    hits.erase(std::unique(hits.begin(), hits.end()), hits.end());
    if (hits.size() > want) hits.resize(want);
}

// func_start and find_in_func: functions as the exception directory (.pdata) lists them. Mirrors pattern.py.
constexpr std::size_t kChainHops = 8;                  // UNW_FLAG_CHAININFO links followed, as request.Functions
constexpr std::uint64_t kFindInFuncMax = 512 * 1024;  // bytes find_in_func scans in one function at most

struct RuntimeFunction {
    std::uint32_t begin = 0, end = 0, unwind = 0;
};

// The readable runs of an image, so many small reads can be checked without a VirtualQuery each.
class ReadableRuns {
public:
    explicit ReadableRuns(const Image& img) {
        for_each_readable(img.base(), img.size(), [&](std::size_t off, std::size_t len) {
            runs_.emplace_back(off, off + len);
        });
    }
    bool has(std::uint64_t rva, std::size_t n) const {
        auto it = std::upper_bound(runs_.begin(), runs_.end(), rva,
                                   [](std::uint64_t v, const std::pair<std::uint64_t, std::uint64_t>& r) {
                                       return v < r.first;
                                   });
        if (it == runs_.begin()) return false;
        --it;
        return rva < it->second && n <= it->second - rva;
    }

private:
    std::vector<std::pair<std::uint64_t, std::uint64_t>> runs_;
};

// The .pdata entry whose range holds rva (the entries are sorted by start, as the PE format requires).
inline bool pdata_entry(const Image& img, const ReadableRuns& runs, std::uint64_t rva, RuntimeFunction& out) {
    const std::size_t count = img.pdata_count();
    if (!count || !runs.has(img.pdata_rva(), count * 12)) return false;
    const std::uint8_t* t = img.base() + img.pdata_rva();
    std::size_t lo = 0, hi = count;  // first entry that starts after rva
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        if (load<std::uint32_t>(t + mid * 12) <= rva) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return false;
    const std::uint8_t* e = t + (lo - 1) * 12;
    out = {load<std::uint32_t>(e), load<std::uint32_t>(e + 4), load<std::uint32_t>(e + 8)};
    return rva < out.end;
}

// Follows indirect (bit-0) RUNTIME_FUNCTION entries and UNW_FLAG_CHAININFO from f to the primary
// function it belongs to (f itself when not chained), at most kChainHops links.
inline bool chain_primary(const Image& img, const ReadableRuns& runs, RuntimeFunction f, RuntimeFunction& out) {
    for (std::size_t hop = 0;; ++hop) {
        if (f.unwind & 1u) {
            if (hop == kChainHops) return false;
            const std::uint64_t rf_at = f.unwind & ~std::uint64_t{1};
            if (!img.contains(rf_at, 12) || !runs.has(rf_at, 12)) return false;
            const std::uint8_t* c = img.base() + rf_at;
            f = {load<std::uint32_t>(c), load<std::uint32_t>(c + 4), load<std::uint32_t>(c + 8)};
            continue;
        }
        const std::uint64_t u = f.unwind;
        if (!img.contains(u, 4) || !runs.has(u, 4)) return false;
        const std::uint8_t* info = img.base() + u;
        if (!((info[0] >> 3) & 4)) {
            out = f;
            return true;
        }
        if (hop == kChainHops) return false;
        const std::uint64_t at = u + 4 + 2 * ((static_cast<std::uint64_t>(info[2]) + 1) & ~std::uint64_t{1});
        if (!img.contains(at, 12) || !runs.has(at, 12)) return false;
        const std::uint8_t* c = img.base() + at;
        f = {load<std::uint32_t>(c), load<std::uint32_t>(c + 4), load<std::uint32_t>(c + 8)};
    }
}

// func_start: the start of the primary function holding cur. "" on success, else why not.
inline std::string func_start(const Image& img, std::uint64_t cur, std::uint64_t& out) {
    const ReadableRuns runs(img);
    RuntimeFunction f, p;
    if (!pdata_entry(img, runs, cur, f)) return "func_start: no function in the exception directory holds the cursor";
    if (!chain_primary(img, runs, f, p)) return "func_start: the function's unwind information is unreadable";
    out = p.begin;
    return {};
}

// find_in_func: the one match of pat inside the function holding cur (its primary range, then each chained part
// in .pdata order), bytes read with ov's bytes put back. "" on success, else why not.
inline std::string find_in_func(const Image& img, const std::vector<Overlay>* ov, const Pattern& pat,
                                std::uint64_t cur, std::uint64_t& out) {
    const ReadableRuns runs(img);
    RuntimeFunction f, p, own;
    if (!pdata_entry(img, runs, cur, f))
        return "find_in_func: no function in the exception directory holds the cursor";
    if (!chain_primary(img, runs, f, p)) return "find_in_func: the function's unwind information is unreadable";
    if (!pdata_entry(img, runs, p.begin, own) || own.begin != p.begin)
        return "find_in_func: the function's start is not in the exception directory";
    std::vector<std::pair<std::uint64_t, std::uint64_t>> parts{{own.begin, own.end}};
    const std::uint8_t* t = img.base() + img.pdata_rva();
    for (std::size_t i = 0; i < img.pdata_count(); ++i) {
        const RuntimeFunction e{load<std::uint32_t>(t + i * 12), load<std::uint32_t>(t + i * 12 + 4),
                                load<std::uint32_t>(t + i * 12 + 8)};
        if (e.begin == own.begin || e.end <= e.begin) continue;
        if (!(e.unwind & 1u)) {
            const std::uint64_t u = e.unwind;
            if (!img.contains(u, 4) || !runs.has(u, 4) || !((img.base()[u] >> 3) & 4)) continue;
        }
        RuntimeFunction q;
        if (chain_primary(img, runs, e, q) && q.begin == own.begin) parts.emplace_back(e.begin, e.end);
    }
    std::uint64_t total = 0;
    for (const auto& r : parts) {
        if (r.second <= r.first || !img.contains(r.first, static_cast<std::size_t>(r.second - r.first)))
            return "find_in_func: the function lies outside the image";
        total += r.second - r.first;
    }
    if (total > kFindInFuncMax) return "find_in_func: the function is larger than 512 KB";
    std::vector<std::size_t> hits;
    std::vector<std::uint8_t> buf;
    for (const auto& r : parts) {
        buf.resize(static_cast<std::size_t>(r.second - r.first));
        if (!read_original(img, ov, r.first, buf.size(), buf.data())) return "find_in_func: the function is unreadable";
        pat.find(buf.data(), buf.size(), hits, 2, static_cast<std::size_t>(r.first));
        if (hits.size() >= 2) return "find_in_func: the pattern is not unique in the function";
    }
    if (hits.empty()) return "find_in_func: the pattern is not in the function";
    out = hits[0];
    return {};
}
}  // namespace detail

// Scans the sections scan_mask() picks: executable ones (IMAGE_SCN_MEM_EXECUTE), else ones marked as code,
// else all.
// index < 0 requires exactly one match; otherwise the index-th match is used.
// With index < 0 and no match at all, it looks again for the pattern behind another mod's hook
// jump at its start (see "Scanning rules" in docs/reference/FORMAT.md).
namespace detail {
// Calls find(data, length, rva of data) for each readable run of the sections that are scanned, in
// order, until done() is true.
template <class Find, class Done>
inline void for_each_scan_range(const Image& img, Find&& find, Done&& done) {
    const std::uint32_t mask = scan_mask(img);
    auto region = [&](std::size_t rva, std::size_t size) {
        for_each_readable(img.base() + rva, size, [&](std::size_t off, std::size_t len) {
            find(img.base() + rva + off, len, rva + off);
        });
    };
    for (const auto& s : img.sections()) {
        if (!scanned(s, mask)) continue;
        region(s.rva, s.size);
        if (done()) break;
    }
    if (img.sections().empty()) region(0, img.size());
}

inline std::string find_ptr(const Image& img, std::uint64_t cur, std::uint64_t& out);

inline Resolution apply_recipe(const Image& img, const std::vector<std::size_t>& hits, bool hooked,
                               const Recipe& recipe, std::int32_t index, const std::vector<Overlay>* ov = nullptr);

inline Resolution resolve_with_overlays(const Image& img, const Pattern& pat, const Recipe& recipe,
                                        std::int32_t index, bool allow_hooked, const std::vector<Overlay>* ov) {
    const std::size_t want = index < 0 ? 2 : static_cast<std::size_t>(index) + 1;
    std::vector<std::size_t> hits;
    detail::for_each_scan_range(
        img, [&](const std::uint8_t* d, std::size_t n, std::size_t bias) { pat.find(d, n, hits, want, bias); },
        [&] { return hits.size() >= want; });
    if (ov && !ov->empty()) detail::add_overlay_hits(img, pat, *ov, want, hits);
    bool hooked = false;
    if (hits.empty() && index < 0 && allow_hooked) {
        detail::for_each_scan_range(
            img,
            [&](const std::uint8_t* d, std::size_t n, std::size_t bias) {
                detail::find_hooked(pat, d, n, hits, want, bias);
            },
            [&] { return hits.size() >= want; });
        hooked = !hits.empty();
    }
    return detail::apply_recipe(img, hits, hooked, recipe, index, ov);
}
}  // namespace detail

// allow_hooked false skips the search past a hook jump: a clean image (the exe on disk, a dump without
// mods) has no such jumps, so a match there could only be the wrong place.
inline Resolution resolve(const Image& img, const Pattern& pat, const Recipe& recipe, std::int32_t index = -1,
                          bool allow_hooked = true) {
    return detail::resolve_with_overlays(img, pat, recipe, index, allow_hooked, nullptr);
}

namespace detail {
// The rest of resolve(), from the matches of the pattern (the first index+1, or 2 for index < 0).
// Bytes it reads come from memory with ov's bytes put back.
inline Resolution apply_recipe(const Image& img, const std::vector<std::size_t>& hits, bool hooked,
                               const Recipe& recipe, std::int32_t index, const std::vector<Overlay>* ov) {
    Resolution r;
    r.hooked = hooked;
    r.matches = hits.size();
    if (hits.empty()) {
        r.error = "pattern not found";
        return r;
    }
    if (r.hooked && hits.size() == 1 && detail::recipe_reads_hooked(recipe, img, hits[0])) {
        r.error = "pattern start is hooked by another mod and the recipe reads the hooked bytes";
        return r;
    }
    if (index < 0 && hits.size() > 1) {
        r.error = "pattern is not unique";
        return r;
    }
    if (index >= 0 && hits.size() <= static_cast<std::size_t>(index)) {
        r.error = "pattern matched fewer than index+1 times";
        return r;
    }
    std::uint64_t cur = hits[index < 0 ? 0 : static_cast<std::size_t>(index)];
    for (const auto& op : recipe.ops()) {
        switch (op.type) {
        case Op::Type::Add:
            cur = cur + static_cast<std::uint64_t>(op.a);
            break;
        case Op::Type::Rip: {
            const std::uint64_t at = cur + static_cast<std::uint64_t>(op.a);
            std::uint8_t raw[4];
            if (!detail::read_original(img, ov, at, 4, raw)) {
                r.error = "rip operand out of image";
                return r;
            }
            const auto disp = detail::load<std::int32_t>(raw);
            cur = cur + static_cast<std::uint64_t>(op.b) + static_cast<std::uint64_t>(static_cast<std::int64_t>(disp));
            break;
        }
        case Op::Type::Expect: {
            std::uint8_t raw[256];
            bool same = detail::read_original(img, ov, cur, op.expect.size(), raw);
            for (std::size_t i = 0; same && i < op.expect.size(); ++i)
                same = op.expect[i] < 0 || raw[i] == static_cast<std::uint8_t>(op.expect[i]);
            if (!same) {
                r.error = "expect: the bytes there differ";
                return r;
            }
            break;
        }
        case Op::Type::FuncStart: {
            auto why = detail::func_start(img, cur, cur);
            if (!why.empty()) {
                r.error = std::move(why);
                return r;
            }
            break;
        }
        case Op::Type::FindInFunc: {
            auto why = detail::find_in_func(img, ov, Pattern::from_tokens(op.expect), cur, cur);
            if (!why.empty()) {
                r.error = std::move(why);
                return r;
            }
            break;
        }
        case Op::Type::FindPtr: {
            auto why = detail::find_ptr(img, cur, cur);
            if (!why.empty()) {
                r.error = std::move(why);
                return r;
            }
            break;
        }
        case Op::Type::Ptr: {
            const std::uint64_t at = cur + static_cast<std::uint64_t>(op.a);
            std::uint8_t raw[8];
            if (!detail::read_original(img, ov, at, 8, raw)) {
                r.error = "ptr operand out of image";
                return r;
            }
            // A loaded module holds the pointer relocated to the module; a dump or a file read into memory
            // holds it at the header's ImageBase.
            const auto v = detail::load<std::uint64_t>(raw);
            const auto loaded = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(img.base()));
            if (v >= loaded && v - loaded < img.size()) cur = v - loaded;
            else if (v >= img.header_base() && v - img.header_base() < img.size()) cur = v - img.header_base();
            else {
                r.error = "ptr points outside the image";
                return r;
            }
            break;
        }
        case Op::Type::ReadXor32: {
            const auto at = static_cast<std::uint64_t>(static_cast<std::int64_t>(cur) + op.a);
            std::uint8_t bytes[11], operand[4];
            if (!detail::read_original(img, ov, at, sizeof bytes, bytes)) {
                r.error = "read out of image"; return r;
            }
            if (bytes[0] != 0xB9 || bytes[5] != 0x33 || bytes[6] != 0x0D) {
                r.error = "read xor32: expected mov ecx, imm32; xor ecx, [rip+disp32]"; return r;
            }
            const auto target = at + 11 + static_cast<std::uint64_t>(detail::load<std::int32_t>(bytes + 7));
            if (!detail::read_original(img, ov, target, sizeof operand, operand)) {
                r.error = "read xor32 operand out of image"; return r;
            }
            r.ok = r.is_value = true;
            r.value = detail::load<std::uint32_t>(bytes + 1) ^ detail::load<std::uint32_t>(operand);
            return r;
        }
        case Op::Type::ReadSub32: {
            const auto at = static_cast<std::uint64_t>(static_cast<std::int64_t>(cur) + op.a);
            std::uint8_t bytes[12], operand[4];
            if (!detail::read_original(img, ov, at, sizeof bytes, bytes)) {
                r.error = "read out of image"; return r;
            }
            if (bytes[0] != 0x8B || bytes[1] != 0x0D || bytes[6] != 0x81 || bytes[7] != 0xE9) {
                r.error = "read sub32: expected mov ecx, [rip+disp32]; sub ecx, imm32"; return r;
            }
            const auto target = at + 6 + static_cast<std::uint64_t>(detail::load<std::int32_t>(bytes + 2));
            if (!detail::read_original(img, ov, target, sizeof operand, operand)) {
                r.error = "read sub32 operand out of image"; return r;
            }
            r.ok = r.is_value = true;
            r.value = static_cast<std::uint32_t>(detail::load<std::uint32_t>(operand) - detail::load<std::uint32_t>(bytes + 8));
            return r;
        }
        case Op::Type::ReadStore32: {
            const auto at = cur + static_cast<std::uint64_t>(op.a);
            std::uint8_t bytes[6];
            if (!detail::read_original(img, ov, at, 2, bytes)) {
                r.error = "read out of image"; return r;
            }
            // ModR/M: reg = EAX, r/m = RSI or RDI. Only memory modes 00, 01 and 10.
            const auto mode = bytes[1] >> 6;
            if (bytes[0] != 0x89 || (bytes[1] & 0x3E) != 0x06 || mode == 3) {
                r.error = "read store32: expected mov [rsi/rdi + disp], eax"; return r;
            }
            const std::size_t n = mode == 0 ? 0 : mode == 1 ? 1 : 4;
            if (n && !detail::read_original(img, ov, at + 2, n, bytes + 2)) {
                r.error = "read out of image"; return r;
            }
            const auto disp = n == 0 ? 0 : n == 1 ? detail::load<std::int8_t>(bytes + 2)
                                                  : detail::load<std::int32_t>(bytes + 2);
            if (disp < 0) {
                r.error = "read store32: negative displacement"; return r;
            }
            r.ok = r.is_value = true;
            r.value = static_cast<std::uint64_t>(disp);
            return r;
        }
        case Op::Type::Read: {
            const std::uint64_t at = static_cast<std::uint64_t>(static_cast<std::int64_t>(cur) + op.a);
            std::uint8_t p[8];
            if (!detail::read_original(img, ov, at, op.width, p)) {
                r.error = "read out of image";
                return r;
            }
            std::uint64_t v = 0;
            switch (op.width) {
            case 1: v = op.is_signed ? static_cast<std::uint64_t>(static_cast<std::int64_t>(detail::load<std::int8_t>(p))) : detail::load<std::uint8_t>(p); break;
            case 2: v = op.is_signed ? static_cast<std::uint64_t>(static_cast<std::int64_t>(detail::load<std::int16_t>(p))) : detail::load<std::uint16_t>(p); break;
            case 4: v = op.is_signed ? static_cast<std::uint64_t>(static_cast<std::int64_t>(detail::load<std::int32_t>(p))) : detail::load<std::uint32_t>(p); break;
            default: v = detail::load<std::uint64_t>(p); break;
            }
            r.ok = true;
            r.is_value = true;
            r.value = v;
            return r;
        }
        }
    }
    if (cur >= img.size()) {
        r.error = "result outside image";
        return r;
    }
    r.ok = true;
    r.value = cur;
    return r;
}

// Many patterns in one pass over the scanned sections. Each pattern is filed under four consecutive
// fixed bytes of its own, so a position in the image costs one table probe however many patterns
// there are, instead of one pass per pattern. Matches come out in the same order, capped at the same
// count, as Pattern::find would give them.
class MultiScan {
public:
    // False when the pattern has no four consecutive fixed bytes: scan that one on its own.
    bool add(const Pattern& pat, std::size_t want) {
        std::size_t best = pat.size();
        int best_score = -1;
        for (std::size_t i = 0; i + 4 <= pat.size(); ++i) {
            if (!pat.fixed(i) || !pat.fixed(i + 1) || !pat.fixed(i + 2) || !pat.fixed(i + 3)) continue;
            int score = 0;
            for (std::size_t k = i; k < i + 4; ++k) score += common(pat.byte(k)) ? 0 : 1;
            if (score > best_score) {
                best = i;
                best_score = score;
            }
        }
        if (best == pat.size()) return false;
        Item it;
        it.pat = &pat;
        it.off = best;
        it.key = static_cast<std::uint32_t>(pat.byte(best)) | static_cast<std::uint32_t>(pat.byte(best + 1)) << 8 |
                 static_cast<std::uint32_t>(pat.byte(best + 2)) << 16 |
                 static_cast<std::uint32_t>(pat.byte(best + 3)) << 24;
        it.want = want;
        items_.push_back(std::move(it));
        return true;
    }

    std::size_t size() const { return items_.size(); }
    const std::vector<std::size_t>& hits(std::size_t i) const { return items_[i].hits; }

    void run(const Image& img) {
        if (items_.empty()) return;
        std::vector<std::uint32_t> first(kBuckets + 1, 0);
        for (const auto& it : items_) ++first[bucket(it.key) + 1];
        for (std::size_t b = 0; b < kBuckets; ++b) first[b + 1] += first[b];
        std::vector<std::uint32_t> order(items_.size());
        std::vector<std::uint32_t> fill(first.begin(), first.end() - 1);
        for (std::size_t i = 0; i < items_.size(); ++i) order[fill[bucket(items_[i].key)]++] = static_cast<std::uint32_t>(i);
        std::size_t open = items_.size();
        for_each_scan_range(
            img,
            [&](const std::uint8_t* d, std::size_t n, std::size_t bias) {
                for (std::size_t pos = 0; open && pos + 4 <= n; ++pos) {
                    std::uint32_t v;
                    std::memcpy(&v, d + pos, 4);
                    const std::size_t b = bucket(v);
                    for (std::uint32_t k = first[b]; k < first[b + 1]; ++k) {
                        Item& it = items_[order[k]];
                        if (it.key != v || it.hits.size() >= it.want || pos < it.off) continue;
                        const std::size_t start = pos - it.off;
                        if (start + it.pat->size() > n || !it.pat->matches(d + start)) continue;
                        it.hits.push_back(start + bias);
                        if (it.hits.size() == it.want) --open;
                    }
                }
            },
            [&] { return open == 0; });
    }

private:
    static constexpr std::size_t kBuckets = std::size_t(1) << 16;
    static std::size_t bucket(std::uint32_t v) { return (v * 2654435761u) >> 16; }
    static bool common(std::uint8_t b) {
        switch (b) {
        case 0x00: case 0xCC: case 0xFF: case 0x48: case 0x8B: case 0x89: case 0x4C:
        case 0x0F: case 0xE8: case 0x24: case 0x44: case 0x8D: case 0xC3: case 0x90:
            return true;
        default:
            return false;
        }
    }
    struct Item {
        const Pattern* pat = nullptr;
        std::size_t off = 0;
        std::uint32_t key = 0;
        std::size_t want = 0;
        std::vector<std::size_t> hits;
    };
    std::vector<Item> items_;
};
}  // namespace detail

// RTTI signatures ("rtti .?AVName@ns@@") find a class's primary vtable through MSVC x64 RTTI instead of
// code bytes: the TypeDescriptor holding the decorated name, the CompleteObjectLocator for offset 0
// that points to it, and the vtable whose slot -1 points to that locator. See docs/reference/FORMAT.md.
namespace detail {
constexpr std::string_view kRtti = "rtti ";
inline bool is_rtti(std::string_view text) { return text.substr(0, kRtti.size()) == kRtti; }

// RTTI lives in data: the sections that are not scanned for code (see scan_mask), or every section when all
// of them are. Calls fn(rva, size) for each. Mirrors pe.py Image.data_ranges.
template <class Fn>
inline void for_each_data_section(const Image& img, Fn&& fn) {
    const std::uint32_t mask = scan_mask(img);
    bool any = false;
    for (const auto& s : img.sections())
        if (mask && !scanned(s, mask)) {
            fn(static_cast<std::size_t>(s.rva), static_cast<std::size_t>(s.size));
            any = true;
        }
    if (!any)
        for (const auto& s : img.sections()) fn(static_cast<std::size_t>(s.rva), static_cast<std::size_t>(s.size));
    if (img.sections().empty()) fn(std::size_t(0), img.size());
}

// Calls fn(rva, word) for each aligned T in the readable data sections (for_each_data_section).
template <class T, class Fn>
inline void for_each_word(const Image& img, Fn&& fn) {
    for_each_data_section(img, [&](std::size_t rva, std::size_t size) {
        for_each_readable(img.base() + rva, size, [&](std::size_t off, std::size_t len) {
            const std::size_t start = rva + off, end = start + len;
            for (std::size_t at = (start + sizeof(T) - 1) / sizeof(T) * sizeof(T); at + sizeof(T) <= end; at += sizeof(T))
                fn(at, load<T>(img.base() + at));
        });
    });
}

// find_ptr: the one 8-aligned 64-bit pointer in readable data sections that points to cur
// (relocated to img.base(), or at img.header_base() for disk/dump images). Mirrors pattern.py.
inline std::string find_ptr(const Image& img, std::uint64_t cur, std::uint64_t& out) {
    if (!img.contains(cur, 1)) return "find_ptr: no pointer to the cursor in data sections";
    const auto loaded = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(img.base()));
    const std::uint64_t target_loaded = loaded + cur;
    const std::uint64_t target_header = img.header_base() + cur;
    const bool check_header = img.header_base() != 0 && img.header_base() != loaded;
    std::uint64_t found = 0;
    std::size_t hits = 0;
    for_each_word<std::uint64_t>(img, [&](std::size_t at, std::uint64_t w) {
        if (w == target_loaded || (check_header && w == target_header)) {
            if (hits == 0) {
                found = at;
                hits = 1;
            } else if (at != found) {
                ++hits;
            }
        }
    });
    if (hits == 0) return "find_ptr: no pointer to the cursor in data sections";
    if (hits > 1) return "find_ptr: pointer to the cursor is not unique in data sections";
    out = found;
    return {};
}
}  // namespace detail

inline Resolution resolve_rtti(const Image& img, std::string_view name) {
    Resolution r;
    std::string key(name);
    key.push_back('\0');
    if (key.size() < 8) {
        r.error = "RTTI type name not found";
        return r;
    }
    // The TypeDescriptor's name is 8-aligned, 16 bytes into the descriptor.
    const auto head = detail::load<std::uint64_t>(reinterpret_cast<const std::uint8_t*>(key.data()));
    std::vector<std::uint32_t> descriptors, locators;
    detail::for_each_word<std::uint64_t>(img, [&](std::size_t at, std::uint64_t w) {
        if (w == head && at >= 16 && img.contains(at, key.size()) &&
            detail::readable_near(img.base() + at, img.base() + at, key.size()) &&
            std::memcmp(img.base() + at + 8, key.data() + 8, key.size() - 8) == 0)
            descriptors.push_back(static_cast<std::uint32_t>(at - 16));
    });
    if (descriptors.empty()) {
        r.error = "RTTI type name not found";
        return r;
    }
    // A CompleteObjectLocator: signature 1, offset 0, TypeDescriptor RVA at +12 and its own RVA at +20.
    detail::for_each_word<std::uint32_t>(img, [&](std::size_t at, std::uint32_t w) {
        if (at < 12 || std::find(descriptors.begin(), descriptors.end(), w) == descriptors.end()) return;
        const std::size_t col = at - 12;
        if (!img.contains(col, 24) || !detail::readable_near(img.base() + at, img.base() + col, 24)) return;
        const std::uint8_t* p = img.base() + col;
        if (detail::load<std::uint32_t>(p) == 1 && detail::load<std::uint32_t>(p + 4) == 0 &&
            detail::load<std::uint32_t>(p + 20) == col)
            locators.push_back(static_cast<std::uint32_t>(col));
    });
    if (locators.empty()) {
        r.error = "RTTI complete object locator not found";
        return r;
    }
    // Slot -1 holds the locator's address. A loaded module holds it relocated to the module; a dump or a file
    // read into memory holds it at the header's ImageBase.
    std::vector<std::uint64_t> metas;
    const auto loaded = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(img.base()));
    for (const std::uint32_t col : locators) {
        metas.push_back(loaded + col);
        if (img.header_base() != loaded) metas.push_back(img.header_base() + col);
    }
    std::vector<std::uint64_t> vtables;
    detail::for_each_word<std::uint64_t>(img, [&](std::size_t at, std::uint64_t w) {
        if (at + 8 < img.size() && std::find(metas.begin(), metas.end(), w) != metas.end()) vtables.push_back(at + 8);
    });
    std::sort(vtables.begin(), vtables.end());
    vtables.erase(std::unique(vtables.begin(), vtables.end()), vtables.end());
    r.matches = vtables.size();
    if (vtables.empty()) r.error = "RTTI vtable not found";
    else if (vtables.size() > 1) r.error = "RTTI vtable is not unique";
    else {
        r.ok = true;
        r.value = vtables[0];
    }
    return r;
}

// String signatures ("str <text>" for a UTF-8 string, "wstr <text>" for UTF-16LE) find the one
// `lea r64, [rip+disp32]` in the game's code that loads the address of that NUL-terminated string; the
// recipe runs from the start of that lea. Mirrors python/cdal_tools/pattern.py. See docs/reference/FORMAT.md.
namespace detail {
constexpr std::string_view kStr = "str ";
constexpr std::string_view kWstr = "wstr ";
constexpr std::size_t kStrMax = 1024;
inline bool is_str(std::string_view text) {
    return text.substr(0, kStr.size()) == kStr || text.substr(0, kWstr.size()) == kWstr;
}

// The bytes a str/wstr signature looks for (the string and its terminator) and their alignment, or an error.
inline bool string_key(std::string_view text, std::string& key, std::size_t& align, std::string& err) {
    const bool wide = text.substr(0, kWstr.size()) == kWstr;
    const std::string_view s = text.substr(wide ? kWstr.size() : kStr.size());
    auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; };
    if (s.empty() || space(s.front()) || space(s.back())) {
        err = "a str signature needs the exact string after 'str ' or 'wstr ', without spaces at either end";
        return false;
    }
    if (s.find('\0') != std::string_view::npos) {
        err = "a str signature's string can't contain a NUL";
        return false;
    }
    key.clear();
    if (!wide) {
        key.assign(s.begin(), s.end());
        align = 1;
    } else {
        // UTF-8 to UTF-16LE.
        for (std::size_t i = 0; i < s.size();) {
            const auto c = static_cast<unsigned char>(s[i]);
            std::uint32_t cp = 0;
            std::size_t n = 0;
            if (c < 0x80) cp = c, n = 1;
            else if ((c & 0xE0) == 0xC0) cp = c & 0x1F, n = 2;
            else if ((c & 0xF0) == 0xE0) cp = c & 0x0F, n = 3;
            else if ((c & 0xF8) == 0xF0) cp = c & 0x07, n = 4;
            if (n == 0 || i + n > s.size()) {
                err = "a wstr signature's string is not valid UTF-8";
                return false;
            }
            for (std::size_t k = 1; k < n; ++k) {
                const auto cc = static_cast<unsigned char>(s[i + k]);
                if ((cc & 0xC0) != 0x80) {
                    err = "a wstr signature's string is not valid UTF-8";
                    return false;
                }
                cp = (cp << 6) | (cc & 0x3F);
            }
            if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
                (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
                err = "a wstr signature's string is not valid UTF-8";
                return false;
            }
            i += n;
            auto unit = [&](std::uint32_t u) {
                key.push_back(static_cast<char>(u & 0xFF));
                key.push_back(static_cast<char>(u >> 8));
            };
            if (cp >= 0x10000) {
                cp -= 0x10000;
                unit(0xD800 + (cp >> 10));
                unit(0xDC00 + (cp & 0x3FF));
            } else {
                unit(cp);
            }
        }
        align = 2;
    }
    if (key.size() > kStrMax) {
        err = "a str signature's string is at most 1024 bytes";
        return false;
    }
    key.append(align, '\0');
    return true;
}
}  // namespace detail

// The leas that load a str/wstr signature's string, in address order; r.ok when there is at least one.
inline Resolution find_string_leas(const Image& img, std::string_view text, std::vector<std::size_t>& leas,
                                   const std::vector<detail::Overlay>* ov = nullptr) {
    Resolution r;
    leas.clear();
    std::string key, err;
    std::size_t align = 1;
    if (!detail::string_key(text, key, align, err)) {
        r.error = err;
        return r;
    }
    // Where the whole string sits: its terminated bytes, preceded by a terminator (not the tail of another).
    std::vector<std::size_t> where;
    auto region = [&](std::size_t rva, std::size_t size) {
        detail::for_each_readable(img.base() + rva, size, [&](std::size_t off, std::size_t len) {
            const std::uint8_t* d = img.base() + rva + off;
            const auto* k = reinterpret_cast<const std::uint8_t*>(key.data());
            const std::uint8_t* end = d + len;
            for (const std::uint8_t* p = d; (p = std::search(p, end, k, k + key.size())) != end; ++p) {
                const std::size_t at = static_cast<std::size_t>(p - img.base());
                if (at % align) continue;
                bool whole = at < align || static_cast<std::size_t>(p - d) < align;
                if (!whole) {
                    whole = true;
                    for (std::size_t i = 1; i <= align; ++i) whole = whole && p[-static_cast<std::ptrdiff_t>(i)] == 0;
                }
                if (whole) where.push_back(at);
            }
        });
    };
    for (const auto& s : img.sections()) region(s.rva, s.size);
    if (img.sections().empty()) region(0, img.size());
    std::sort(where.begin(), where.end());
    where.erase(std::unique(where.begin(), where.end()), where.end());
    if (where.empty()) {
        r.error = "string not found";
        return r;
    }
    if (where.size() > 1) {
        r.matches = where.size();
        r.error = "string is not unique";
        return r;
    }
    const std::int64_t target = static_cast<std::int64_t>(where[0]);
    // lea r64, [rip+disp32]: REX.W (48 or 4C), 8D, ModRM with mod 00 and r/m 101, disp32; 7 bytes.
    detail::for_each_scan_range(
        img,
        [&](const std::uint8_t* d, std::size_t n, std::size_t bias) {
            for (std::size_t i = 0; i + 7 <= n; ++i) {
                if ((d[i] != 0x48 && d[i] != 0x4C) || d[i + 1] != 0x8D || (d[i + 2] & 0xC7) != 0x05) continue;
                const auto disp = detail::load<std::int32_t>(d + i + 3);
                if (static_cast<std::int64_t>(bias + i) + 7 + disp == target) leas.push_back(bias + i);
            }
        },
        [] { return false; });
    if (ov && !ov->empty()) {
        const std::uint32_t mask = detail::scan_mask(img);
        leas.erase(std::remove_if(leas.begin(), leas.end(),
                                  [&](std::size_t pos) {
                                      for (const auto& o : *ov)
                                          if (pos < o.rva + o.size && pos + 7 > o.rva) return true;
                                      return false;
                                  }),
                   leas.end());
        for (const auto& o : *ov) {
            std::uint64_t lo_bound = 0, hi_bound = img.size();
            if (!img.sections().empty()) {
                const auto sec = std::find_if(img.sections().begin(), img.sections().end(), [&](const Section& s) {
                    return o.rva >= s.rva && o.rva < static_cast<std::uint64_t>(s.rva) + s.size;
                });
                if (sec == img.sections().end() || !detail::scanned(*sec, mask)) continue;
                lo_bound = sec->rva;
                hi_bound = static_cast<std::uint64_t>(sec->rva) + sec->size;
            }
            const std::uint64_t lo = (std::max)(lo_bound, o.rva >= 6 ? o.rva - 6 : 0);
            const std::uint64_t hi = (std::min)(hi_bound, o.rva + o.size + 6);
            if (hi <= lo || hi - lo < 7) continue;
            std::vector<std::uint8_t> buf(static_cast<std::size_t>(hi - lo));
            if (!detail::read_original(img, ov, lo, buf.size(), buf.data())) continue;
            for (std::size_t i = 0; i + 7 <= buf.size(); ++i) {
                const std::size_t pos = static_cast<std::size_t>(lo) + i;
                if (pos >= o.rva + o.size || pos + 7 <= o.rva) continue;
                if ((buf[i] != 0x48 && buf[i] != 0x4C) || buf[i + 1] != 0x8D || (buf[i + 2] & 0xC7) != 0x05) continue;
                const auto disp = detail::load<std::int32_t>(buf.data() + i + 3);
                if (static_cast<std::int64_t>(pos) + 7 + disp == target) leas.push_back(pos);
            }
        }
    }
    std::sort(leas.begin(), leas.end());
    leas.erase(std::unique(leas.begin(), leas.end()), leas.end());
    r.matches = leas.size();
    if (leas.empty()) r.error = "no lea loads the string";
    else r.ok = true;
    return r;
}

namespace detail {
// resolve_rtti for many names at once: three passes over the data sections in all (type names, then complete
// object locators, then vtables), however many names there are, instead of three for each. Gives exactly what
// resolve_rtti gives for each name.
inline std::vector<Resolution> resolve_rtti_batch(const Image& img, const std::vector<std::string>& names) {
    const std::size_t n = names.size();
    std::vector<Resolution> out(n);
    std::vector<std::string> keys(n);
    std::vector<std::vector<std::uint32_t>> descriptors(n), locators(n);
    std::vector<std::vector<std::uint64_t>> vtables(n);
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_head;
    for (std::size_t i = 0; i < n; ++i) {
        keys[i] = names[i];
        keys[i].push_back('\0');
        if (keys[i].size() < 8) continue;
        by_head[load<std::uint64_t>(reinterpret_cast<const std::uint8_t*>(keys[i].data()))].push_back(i);
    }
    if (!by_head.empty())
        for_each_word<std::uint64_t>(img, [&](std::size_t at, std::uint64_t w) {
            const auto it = by_head.find(w);
            if (it == by_head.end() || at < 16) return;
            for (const std::size_t i : it->second) {
                const auto& key = keys[i];
                if (img.contains(at, key.size()) && readable_near(img.base() + at, img.base() + at, key.size()) &&
                    std::memcmp(img.base() + at + 8, key.data() + 8, key.size() - 8) == 0)
                    descriptors[i].push_back(static_cast<std::uint32_t>(at - 16));
            }
        });
    std::unordered_map<std::uint32_t, std::vector<std::size_t>> by_descriptor;
    for (std::size_t i = 0; i < n; ++i)
        for (const std::uint32_t td : descriptors[i]) by_descriptor[td].push_back(i);
    if (!by_descriptor.empty())
        for_each_word<std::uint32_t>(img, [&](std::size_t at, std::uint32_t w) {
            if (at < 12) return;
            const auto it = by_descriptor.find(w);
            if (it == by_descriptor.end()) return;
            const std::size_t col = at - 12;
            if (!img.contains(col, 24) || !readable_near(img.base() + at, img.base() + col, 24)) return;
            const std::uint8_t* p = img.base() + col;
            if (load<std::uint32_t>(p) != 1 || load<std::uint32_t>(p + 4) != 0 || load<std::uint32_t>(p + 20) != col)
                return;
            for (const std::size_t i : it->second) locators[i].push_back(static_cast<std::uint32_t>(col));
        });
    const auto loaded = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(img.base()));
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_meta;
    for (std::size_t i = 0; i < n; ++i)
        for (const std::uint32_t col : locators[i]) {
            by_meta[loaded + col].push_back(i);
            if (img.header_base() != loaded) by_meta[img.header_base() + col].push_back(i);
        }
    if (!by_meta.empty())
        for_each_word<std::uint64_t>(img, [&](std::size_t at, std::uint64_t w) {
            if (at + 8 >= img.size()) return;
            const auto it = by_meta.find(w);
            if (it == by_meta.end()) return;
            for (const std::size_t i : it->second) vtables[i].push_back(at + 8);
        });
    for (std::size_t i = 0; i < n; ++i) {
        Resolution& r = out[i];
        auto& vt = vtables[i];
        std::sort(vt.begin(), vt.end());
        vt.erase(std::unique(vt.begin(), vt.end()), vt.end());
        if (descriptors[i].empty()) {
            r.error = "RTTI type name not found";
        } else if (locators[i].empty()) {
            r.error = "RTTI complete object locator not found";
        } else {
            r.matches = vt.size();
            if (vt.empty()) r.error = "RTTI vtable not found";
            else if (vt.size() > 1) r.error = "RTTI vtable is not unique";
            else {
                r.ok = true;
                r.value = vt[0];
            }
        }
    }
    return out;
}

// find_string_leas for many str/wstr signatures at once: one pass over the sections for all the strings and one
// over the code for every lea that loads one of them, instead of both for each. Gives exactly what
// find_string_leas gives for each text, in results[i] and leas[i].
inline void find_string_leas_batch(const Image& img, const std::vector<std::string>& texts,
                                   std::vector<Resolution>& results, std::vector<std::vector<std::size_t>>& leas,
                                   const std::vector<Overlay>* ov = nullptr) {
    const std::size_t n = texts.size();
    results.assign(n, Resolution{});
    leas.assign(n, {});
    std::vector<std::string> keys(n);
    std::vector<std::size_t> aligns(n, 1);
    std::vector<std::vector<std::size_t>> where(n);
    std::vector<bool> usable(n, false);
    // Every key is at least 2 bytes (a character and its terminator): file them by their first two.
    std::vector<std::vector<std::uint32_t>> by_prefix(std::size_t(1) << 16);
    bool any = false;
    for (std::size_t i = 0; i < n; ++i) {
        std::string err;
        if (!string_key(texts[i], keys[i], aligns[i], err)) {
            results[i].error = err;
            continue;
        }
        usable[i] = true;
        any = true;
        by_prefix[load<std::uint16_t>(reinterpret_cast<const std::uint8_t*>(keys[i].data()))].push_back(
            static_cast<std::uint32_t>(i));
    }
    auto region = [&](std::size_t rva, std::size_t size) {
        for_each_readable(img.base() + rva, size, [&](std::size_t off, std::size_t len) {
            const std::uint8_t* d = img.base() + rva + off;
            for (std::size_t pos = 0; pos + 2 <= len; ++pos) {
                const auto& cands = by_prefix[load<std::uint16_t>(d + pos)];
                if (cands.empty()) continue;
                const std::uint8_t* p = d + pos;
                const std::size_t at = static_cast<std::size_t>(p - img.base());
                for (const std::uint32_t i : cands) {
                    const auto& key = keys[i];
                    const std::size_t align = aligns[i];
                    if (pos + key.size() > len || at % align || std::memcmp(p, key.data(), key.size()) != 0) continue;
                    bool whole = at < align || pos < align;
                    if (!whole) {
                        whole = true;
                        for (std::size_t k = 1; k <= align; ++k) whole = whole && p[-static_cast<std::ptrdiff_t>(k)] == 0;
                    }
                    if (whole) where[i].push_back(at);
                }
            }
        });
    };
    if (any) {
        for (const auto& s : img.sections()) region(s.rva, s.size);
        if (img.sections().empty()) region(0, img.size());
    }
    std::unordered_map<std::int64_t, std::vector<std::size_t>> by_target;
    for (std::size_t i = 0; i < n; ++i) {
        if (!usable[i]) continue;
        auto& w = where[i];
        std::sort(w.begin(), w.end());
        w.erase(std::unique(w.begin(), w.end()), w.end());
        if (w.empty()) {
            results[i].error = "string not found";
        } else if (w.size() > 1) {
            results[i].matches = w.size();
            results[i].error = "string is not unique";
        } else {
            by_target[static_cast<std::int64_t>(w[0])].push_back(i);
        }
    }
    if (!by_target.empty()) {
        for_each_scan_range(
            img,
            [&](const std::uint8_t* d, std::size_t len, std::size_t bias) {
                for (std::size_t k = 0; k + 7 <= len; ++k) {
                    if ((d[k] != 0x48 && d[k] != 0x4C) || d[k + 1] != 0x8D || (d[k + 2] & 0xC7) != 0x05) continue;
                    const auto disp = load<std::int32_t>(d + k + 3);
                    const auto it = by_target.find(static_cast<std::int64_t>(bias + k) + 7 + disp);
                    if (it == by_target.end()) continue;
                    for (const std::size_t i : it->second) leas[i].push_back(bias + k);
                }
            },
            [] { return false; });
        if (ov && !ov->empty()) {
            const std::uint32_t mask = scan_mask(img);
            for (const auto& t : by_target) {
                for (const std::size_t i : t.second) {
                    leas[i].erase(std::remove_if(leas[i].begin(), leas[i].end(),
                                                 [&](std::size_t pos) {
                                                     for (const auto& o : *ov)
                                                         if (pos < o.rva + o.size && pos + 7 > o.rva) return true;
                                                     return false;
                                                 }),
                                  leas[i].end());
                }
            }
            for (const auto& o : *ov) {
                std::uint64_t lo_bound = 0, hi_bound = img.size();
                if (!img.sections().empty()) {
                    const auto sec = std::find_if(img.sections().begin(), img.sections().end(), [&](const Section& s) {
                        return o.rva >= s.rva && o.rva < static_cast<std::uint64_t>(s.rva) + s.size;
                    });
                    if (sec == img.sections().end() || !scanned(*sec, mask)) continue;
                    lo_bound = sec->rva;
                    hi_bound = static_cast<std::uint64_t>(sec->rva) + sec->size;
                }
                const std::uint64_t lo = (std::max)(lo_bound, o.rva >= 6 ? o.rva - 6 : 0);
                const std::uint64_t hi = (std::min)(hi_bound, o.rva + o.size + 6);
                if (hi <= lo || hi - lo < 7) continue;
                std::vector<std::uint8_t> buf(static_cast<std::size_t>(hi - lo));
                if (!read_original(img, ov, lo, buf.size(), buf.data())) continue;
                for (std::size_t k = 0; k + 7 <= buf.size(); ++k) {
                    const std::size_t pos = static_cast<std::size_t>(lo) + k;
                    if (pos >= o.rva + o.size || pos + 7 <= o.rva) continue;
                    if ((buf[k] != 0x48 && buf[k] != 0x4C) || buf[k + 1] != 0x8D || (buf[k + 2] & 0xC7) != 0x05) continue;
                    const auto disp = load<std::int32_t>(buf.data() + k + 3);
                    const auto it = by_target.find(static_cast<std::int64_t>(pos) + 7 + disp);
                    if (it == by_target.end()) continue;
                    for (const std::size_t i : it->second) leas[i].push_back(pos);
                }
            }
        }
    }
    for (const auto& t : by_target)
        for (const std::size_t i : t.second) {
            std::sort(leas[i].begin(), leas[i].end());
            leas[i].erase(std::unique(leas[i].begin(), leas[i].end()), leas[i].end());
            results[i].matches = leas[i].size();
            if (leas[i].empty()) results[i].error = "no lea loads the string";
            else results[i].ok = true;
        }
}
}  // namespace detail

// Class names. A decorated RTTI name is ".?AV" (class) or ".?AU" (struct), the name and its
// namespaces innermost first, separated by '@', then "@@": ".?AVFixture@test@@" is test::Fixture.
inline bool is_rtti_name(std::string_view t) {
    if (t.size() < 7 || t.size() > 254 || t.substr(0, 3) != ".?A" || (t[3] != 'U' && t[3] != 'V') ||
        t.substr(t.size() - 2) != "@@")
        return false;
    return std::all_of(t.begin(), t.end(), [](char c) { return c >= 0x21 && c <= 0x7E; });
}

namespace detail {
// The part of MSVC's name mangling that RTTI type names use: names, namespaces, templates and their
// arguments (types, pointers, references, integers). Mirrors python/cdal_tools/rtti.py. Digits 0-9
// refer back to the first ten names of the current scope; each template's arguments are their own
// scope, which starts with the template's name. ok is cleared on anything it doesn't handle.
struct Demangler {
    explicit Demangler(std::string_view text) : s(text) {}

    std::string_view s;
    std::size_t i = 0;
    bool ok = true;
    int depth = 0;
    std::vector<std::string> names;

    static constexpr int kMaxDepth = 64;
    struct DepthGuard {
        Demangler& d;
        bool active;
        explicit DepthGuard(Demangler& dem) : d(dem), active(dem.depth < kMaxDepth) {
            if (active) ++d.depth;
            else d.ok = false;
        }
        ~DepthGuard() { if (active) --d.depth; }
    };

    char peek() const { return i < s.size() ? s[i] : '\0'; }
    char take() {
        if (i >= s.size()) {
            ok = false;
            return '\0';
        }
        return s[i++];
    }
    bool eat(std::string_view t) {
        if (s.substr(i, t.size()) != t) return false;
        i += t.size();
        return true;
    }
    std::string fail() {
        ok = false;
        i = s.size();
        return {};
    }
    const std::string& remember(std::string name) {
        auto it = std::find(names.begin(), names.end(), name);
        if (it != names.end()) return *it;
        if (names.size() < 10) {
            names.push_back(std::move(name));
            return names.back();
        }
        spare = std::move(name);
        return spare;
    }
    std::string spare;

    static bool is_ascii_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
    static bool is_ascii_alnum(char c) { return is_ascii_alpha(c) || (c >= '0' && c <= '9'); }

    std::string simple() {
        const std::size_t end = s.find('@', i);
        if (end == std::string_view::npos || end == i) return fail();
        const std::string_view n = s.substr(i, end - i);
        if (!(is_ascii_alpha(n[0]) || n[0] == '_' || n[0] == '$' || n[0] == '<')) return fail();
        for (char c : n)
            if (!(is_ascii_alnum(c) || c == '_' || c == '$' || c == '<' || c == '>'))
                return fail();
        i = end + 1;
        return std::string(n);
    }
    std::string fragment() {
        DepthGuard dg(*this);
        if (!ok) return {};
        const char c = peek();
        if (c >= '0' && c <= '9') {
            ++i;
            const std::size_t k = static_cast<std::size_t>(c - '0');
            return k < names.size() ? names[k] : fail();
        }
        if (eat("?$")) return remember(templ());
        if (eat("?A")) {
            const std::size_t end = s.find('@', i);
            if (end == std::string_view::npos) return fail();
            i = end + 1;
            return "`anonymous namespace'";
        }
        if (c == '?') return fail();  // function-local scope and other special names
        return remember(simple());
    }
    std::string qualified() {
        DepthGuard dg(*this);
        if (!ok) return {};
        std::vector<std::string> parts{fragment()};
        while (ok && !eat("@")) parts.push_back(fragment());
        std::string out;
        for (auto it = parts.rbegin(); it != parts.rend(); ++it) out += (out.empty() ? "" : "::") + *it;
        return out;
    }
    std::string templ() {
        DepthGuard dg(*this);
        if (!ok) return {};
        std::vector<std::string> outer;
        outer.swap(names);
        std::string out = remember(simple()) + "<";
        bool first = true;
        while (ok && !eat("@")) {
            if (eat("$$V") || eat("$$Z")) continue;  // empty parameter pack, pack separator
            out += (first ? "" : ",") + argument();
            first = false;
        }
        names.swap(outer);
        return out + ">";
    }
    std::string number() {
        const bool neg = eat("?");
        char c = take();
        std::uint64_t v = 0;
        if (c >= '0' && c <= '9') {
            v = static_cast<std::uint64_t>(c - '0' + 1);
        } else {
            for (int n = 0; ok && c != '@'; c = take(), ++n) {
                if (c < 'A' || c > 'P' || n >= 16) return fail();
                v = (v << 4) | static_cast<std::uint64_t>(c - 'A');
            }
        }
        return (neg && v != 0 ? "-" : "") + std::to_string(v);
    }
    std::string argument() { return eat("$0") ? number() : type(); }
    std::string cv() {
        switch (take()) {
            case 'A': return "";
            case 'B': return "const ";
            case 'C': return "volatile ";
            case 'D': return "const volatile ";
            default: return fail();
        }
    }
    std::string indirect(const char* sym) {
        eat("E");  // __ptr64
        if (peek() == '6') return fail();  // function pointer
        std::string q = cv();
        return ok ? q + type() + sym : std::string();
    }
    std::string type() {
        DepthGuard dg(*this);
        if (!ok) return {};
        const char c = take();
        switch (c) {
            case 'C': return "signed char";
            case 'D': return "char";
            case 'E': return "unsigned char";
            case 'F': return "short";
            case 'G': return "unsigned short";
            case 'H': return "int";
            case 'I': return "unsigned int";
            case 'J': return "long";
            case 'K': return "unsigned long";
            case 'M': return "float";
            case 'N': return "double";
            case 'O': return "long double";
            case 'X': return "void";
            case '_':
                switch (take()) {
                    case 'N': return "bool";
                    case 'J': return "__int64";
                    case 'K': return "unsigned __int64";
                    case 'W': return "wchar_t";
                    case 'S': return "char16_t";
                    case 'U': return "char32_t";
                    case 'Q': return "char8_t";
                    default: return fail();
                }
            case 'V':
            case 'U':
            case 'T': return qualified();
            case 'W': take(); return qualified();  // enum, with its size
            case 'P': return indirect("*");
            case 'Q': return indirect("* const");
            case 'R': return indirect("* volatile");
            case 'S': return indirect("* const volatile");
            case 'A': return indirect("&");
            case '$':
                if (eat("$Q")) return indirect("&&");
                if (eat("$C")) {
                    std::string q = cv();
                    return ok ? q + type() : std::string();
                }
                if (eat("$T")) return "std::nullptr_t";
                return fail();
            default: return fail();
        }
    }
};
}  // namespace detail

// ".?AVFixture@test@@" -> "test::Fixture", ".?AV?$Box@H@ns@@" -> "ns::Box<int>". Names it can't
// read, such as function-local types, come back unchanged.
inline std::string demangle_rtti(std::string_view type) {
    if (type.size() < 6 || (type.substr(0, 4) != ".?AV" && type.substr(0, 4) != ".?AU") || type.back() != '@')
        return std::string(type);
    detail::Demangler d(type.substr(4));
    std::string name = d.qualified();
    return d.ok && d.i == d.s.size() ? name : std::string(type);
}

// The decorated names a class written as "ns::Foo" can have: the class form, then the struct form.
// A decorated name comes back as the only candidate; a name that can't be decorated gives none.
inline std::vector<std::string> decorate_rtti(std::string_view name) {
    if (is_rtti_name(name)) return {std::string(name)};
    std::vector<std::string_view> parts;
    for (std::size_t start = 0;;) {
        const std::size_t sep = name.find("::", start);
        parts.push_back(name.substr(start, sep == std::string_view::npos ? sep : sep - start));
        if (sep == std::string_view::npos) break;
        start = sep + 2;
    }
    auto word = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    std::string body;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        if (it->empty() || std::isdigit(static_cast<unsigned char>((*it)[0])) || !std::all_of(it->begin(), it->end(), word))
            return {};
        body.append(it->data(), it->size()).push_back('@');
    }
    return {".?AV" + body + "@", ".?AU" + body + "@"};
}

// Decorated RTTI name of the most-derived class of `object`, read through its vtable: slot -1
// points to the CompleteObjectLocator, which points to the TypeDescriptor. Returns nullptr unless
// the object's vtable, locator and name all lie in `img`. The name points into the image.
inline const char* rtti_class_name(const Image& img, const void* object) {
    const std::uint8_t* base = img.base();
    const auto loaded = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(base));
    const auto* obj = static_cast<const std::uint8_t*>(object);
    if (!base || !obj || !detail::readable(obj, 8)) return nullptr;
    const std::uint64_t vptr = detail::load<std::uint64_t>(obj);
    if (vptr < loaded + 8 || !img.contains(vptr - loaded - 8, 8)) return nullptr;
    const std::uint64_t vt = vptr - loaded;
    if (!detail::readable(base + vt - 8, 8)) return nullptr;
    // A loaded module holds the locator's address relocated; a dump holds it at the header's ImageBase.
    const std::uint64_t meta = detail::load<std::uint64_t>(base + vt - 8);
    std::uint64_t col;
    if (meta >= loaded && img.contains(meta - loaded, 24)) col = meta - loaded;
    else if (meta >= img.header_base() && img.contains(meta - img.header_base(), 24)) col = meta - img.header_base();
    else return nullptr;
    const std::uint8_t* p = base + col;
    if (!detail::readable(p, 24) || detail::load<std::uint32_t>(p) != 1 || detail::load<std::uint32_t>(p + 20) != col)
        return nullptr;
    const std::uint64_t at = static_cast<std::uint64_t>(detail::load<std::uint32_t>(p + 12)) + 16;
    if (!img.contains(at, 8)) return nullptr;
    // Any decorated type name: function-local types end in "@Z@" or "XZ@", and templates can be long.
    // Check readability across pages rather than demanding 4097 contiguous mapped bytes.
    const std::size_t room = std::min<std::size_t>(4097, img.size() - static_cast<std::size_t>(at));
    const char* name = reinterpret_cast<const char*>(base + at);
    std::size_t safe_len = 0;
    while (safe_len < room) {
        const std::size_t page_rem = 4096 - (static_cast<std::size_t>(at + safe_len) & 4095);
        const std::size_t step = (std::min)(page_rem, room - safe_len);
        if (!detail::readable(base + at + safe_len, step)) break;
        if (const auto* z = static_cast<const char*>(std::memchr(name + safe_len, 0, step))) {
            const std::size_t tlen = static_cast<std::size_t>(z - name);
            const std::string_view t(name, tlen);
            if (t.size() < 6 || t.substr(0, 3) != ".?A" || (t[3] != 'U' && t[3] != 'V') ||
                !std::all_of(t.begin(), t.end(), [](char c) { return c >= 0x21 && c <= 0x7E; }))
                return nullptr;
            return name;
        }
        safe_len += step;
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Database: one compiled .cdal file (see docs/reference/FORMAT.md).
// ---------------------------------------------------------------------------
struct Header {
    std::uint16_t format = 0;
    std::uint16_t flags = 0;
    std::uint32_t pe_timestamp = 0;
    std::uint32_t size_of_image = 0;
    std::uint32_t entry_count = 0;
    std::uint32_t entries_offset = 0;
    std::uint32_t sig_count = 0;
    std::uint32_t sigs_offset = 0;
    std::uint32_t strings_offset = 0;
    std::uint32_t strings_size = 0;
    std::string build;

    bool has_values() const { return (flags & kFlagHasValues) != 0; }

    static std::optional<Header> parse(const std::uint8_t* p, std::size_t n, std::string* err = nullptr) {
        if (n < kHeaderSize || std::memcmp(p, "CDAL", 4) != 0) {
            detail::set_err(err, "not a CDAL database");
            return std::nullopt;
        }
        Header h;
        h.format = detail::load<std::uint16_t>(p + 4);
        if (h.format != kFormatVersion) {
            detail::set_err(err, "unsupported CDAL format " + std::to_string(h.format));
            return std::nullopt;
        }
        h.flags = detail::load<std::uint16_t>(p + 6);
        h.pe_timestamp = detail::load<std::uint32_t>(p + 8);
        h.size_of_image = detail::load<std::uint32_t>(p + 12);
        h.entry_count = detail::load<std::uint32_t>(p + 16);
        h.entries_offset = detail::load<std::uint32_t>(p + 20);
        h.sig_count = detail::load<std::uint32_t>(p + 24);
        h.sigs_offset = detail::load<std::uint32_t>(p + 28);
        h.strings_offset = detail::load<std::uint32_t>(p + 32);
        h.strings_size = detail::load<std::uint32_t>(p + 36);
        char build[25] = {};
        std::memcpy(build, p + 40, 24);
        h.build = build;
        return h;
    }
};

struct SignatureRef {
    std::string_view pattern;
    std::string_view recipe;
    std::int32_t index = -1;
};

namespace detail {
// A slot insertion can shift every find_ptr result by the same amount, even
// the old slot zero. Only consider signatures that actually matched the same
// address. See sourcedb.vtable_scan_error and PF-168.
struct VtableEvidence {
    bool slot = false;
    bool direct = false;

    void add(const SignatureRef& sig) {
        const auto recipe = Recipe::parse(sig.recipe);
        if (!recipe) return;
        const auto& ops = recipe->ops();
        if (std::any_of(ops.begin(), ops.end(), [](const Op& op) { return op.type == Op::Type::FindPtr; })) {
            slot = true;
        } else if (sig.index < 0) {
            const auto last = std::find_if(ops.rbegin(), ops.rend(),
                                           [](const Op& op) { return op.type != Op::Type::Expect; });
            if ((is_rtti(sig.pattern) && ops.empty()) || (last != ops.rend() && last->type == Op::Type::Rip))
                direct = true;
        }
    }

    const char* error() const {
        return slot && !direct ? "vtable find_ptr needs an agreeing RTTI or direct RIP reference" : nullptr;
    }
};
}  // namespace detail

struct EntryView {
    std::uint32_t id = 0;
    Kind kind = Kind::Unknown;
    Status status = Status::Missing;
    std::uint16_t sig_count = 0;
    std::uint32_t first_sig = 0;
    std::string_view name;
    std::uint64_t value = 0;
};

struct AdapterRecord {
    std::uint32_t id = 0;
    std::uint32_t target_id = 0;
    AdapterKind kind = AdapterKind::None;
    std::uint8_t flags = 0;
    std::uint8_t old_arity = 0;
    std::uint8_t param_a = 0;
    std::uint8_t param_b = 0;
    std::uint8_t payload[16]{};

    bool checked() const { return (flags & kAdapterFlagChecked) != 0; }
    bool returns_out_ptr() const { return (flags & kAdapterFlagReturnsOutPtr) != 0; }
    bool source_is_const() const { return (flags & kAdapterFlagSourceConst) != 0; }
    bool scalar_to_out_ptr() const { return (flags & kAdapterFlagScalarToOutPtr) != 0; }
    std::uint64_t imm64() const { return detail::load<std::uint64_t>(payload); }
};

class Database {
public:
    Database() = default;
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    Database(Database&&) noexcept = default;
    Database& operator=(Database&&) noexcept = default;

    static std::optional<std::vector<std::uint8_t>> read_file(const std::filesystem::path& path,
                                                              std::size_t max_bytes, std::string* err) {
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            detail::set_err(err, "cannot open " + detail::path_utf8(path));
            return std::nullopt;
        }
        std::vector<std::uint8_t> bytes;
        char buf[4096];
        while (bytes.size() < max_bytes) {
            const std::size_t want = (std::min)(sizeof buf, max_bytes - bytes.size());
            f.read(buf, static_cast<std::streamsize>(want));
            const auto got = f.gcount();
            if (got <= 0) break;
            bytes.insert(bytes.end(), buf, buf + got);
        }
        if (bytes.size() == max_bytes && f.peek() != std::char_traits<char>::eof()) {
            if (max_bytes > kHeaderSize) {
                detail::set_err(err, "file too large: " + detail::path_utf8(path));
                return std::nullopt;
            }
        }
        return bytes;
    }

    static std::optional<Header> peek(const std::filesystem::path& path, std::string* err = nullptr) {
        auto bytes = read_file(path, kHeaderSize, err);
        if (!bytes) return std::nullopt;
        return Header::parse(bytes->data(), bytes->size(), err);
    }

    static std::optional<Database> load(const std::filesystem::path& path, std::string* err = nullptr) {
        auto bytes = read_file(path, std::size_t(256) << 20, err);
        if (!bytes) return std::nullopt;
        return from_bytes(std::move(*bytes), err);
    }

    static std::optional<Database> from_bytes(std::vector<std::uint8_t> bytes, std::string* err = nullptr) {
        auto h = Header::parse(bytes.data(), bytes.size(), err);
        if (!h) return std::nullopt;
        auto fail = [&](const char* m) {
            detail::set_err(err, std::string("corrupt CDAL database: ") + m);
            return std::nullopt;
        };
        const std::uint64_t n = bytes.size();
        if (h->entries_offset + std::uint64_t(h->entry_count) * kEntrySize > n) return fail("entries");
        if (h->sigs_offset + std::uint64_t(h->sig_count) * kSignatureSize > n) return fail("signatures");
        if (std::uint64_t(h->strings_offset) + h->strings_size > n) return fail("strings");
        const std::uint64_t sigs_end = std::uint64_t(h->sigs_offset) + std::uint64_t(h->sig_count) * kSignatureSize;
        if ((h->flags & kFlagHasAdapters) && (!(h->flags & kFlagHasValues) || sigs_end + kAdapterHeaderSize > h->strings_offset))
            return fail("adapter chunk");

        Database db;
        db.header_ = *h;
        db.bytes_ = std::move(bytes);
        const std::uint8_t* d = db.bytes_.data();
        const char* strings = reinterpret_cast<const char*>(d + h->strings_offset);
        auto str = [&](std::uint32_t off, std::string_view& out) {
            if (off >= h->strings_size) return false;
            const void* end = std::memchr(strings + off, 0, h->strings_size - off);
            if (!end) return false;
            out = std::string_view(strings + off, static_cast<const char*>(end) - (strings + off));
            return true;
        };

        db.entries_.reserve(h->entry_count);
        for (std::uint32_t i = 0; i < h->entry_count; ++i) {
            const std::uint8_t* e = d + h->entries_offset + std::size_t(i) * kEntrySize;
            EntryView v;
            v.id = detail::load<std::uint32_t>(e);
            if (v.id == 0) return fail("entry id 0");
            v.kind = static_cast<Kind>(e[4]);
            v.status = static_cast<Status>(e[5]);
            v.sig_count = detail::load<std::uint16_t>(e + 6);
            const auto name_off = detail::load<std::uint32_t>(e + 8);
            v.first_sig = detail::load<std::uint32_t>(e + 12);
            v.value = detail::load<std::uint64_t>(e + 16);
            if (!str(name_off, v.name)) return fail("entry name");
            if (std::uint64_t(v.first_sig) + v.sig_count > h->sig_count) return fail("entry signature range");
            if (!db.entries_.empty() && db.entries_.back().id >= v.id) return fail("entries not sorted");
            db.entries_.push_back(v);
        }
        db.sigs_.reserve(h->sig_count);
        for (std::uint32_t i = 0; i < h->sig_count; ++i) {
            const std::uint8_t* s = d + h->sigs_offset + std::size_t(i) * kSignatureSize;
            SignatureRef r;
            if (!str(detail::load<std::uint32_t>(s), r.pattern)) return fail("signature pattern");
            if (!str(detail::load<std::uint32_t>(s + 4), r.recipe)) return fail("signature recipe");
            r.index = detail::load<std::int32_t>(s + 8);
            db.sigs_.push_back(r);
        }
        for (std::size_t i = 0; i < db.entries_.size(); ++i) db.by_name_.emplace(db.entries_[i].name, i);
        if (h->flags & kFlagHasAdapters) {
            const std::uint8_t* a = d + sigs_end;
            if (std::memcmp(a, "ADPT", 4) || detail::load<std::uint32_t>(a + 4) != 1 ||
                detail::load<std::uint32_t>(a + 12) != 0)
                return fail("adapter chunk");
            const auto acount = detail::load<std::uint32_t>(a + 8);
            if (acount > h->entry_count ||
                sigs_end + kAdapterHeaderSize + std::uint64_t(acount) * kAdapterRecordSize != h->strings_offset)
                return fail("adapter count");
            auto valid_pairs = [](std::uint8_t count, const std::uint8_t* pay) {
                std::uint64_t olds = 0, news = 0;
                for (std::uint8_t j = 0; j < count; ++j) {
                    const std::uint8_t o = pay[2 * j];
                    const std::uint8_t nw = pay[2 * j + 1];
                    if (o > 32 || nw > 32 || (o < 16) != (nw < 16) || (o == 32) != (nw == 32)) return false;
                    const std::uint64_t om = std::uint64_t{1} << o;
                    const std::uint64_t nm = std::uint64_t{1} << nw;
                    if ((olds & om) || (news & nm)) return false;
                    olds |= om;
                    news |= nm;
                }
                for (std::size_t j = static_cast<std::size_t>(count) * 2; j < 16; ++j)
                    if (pay[j] != 0) return false;
                return true;
            };
            db.adapters_.reserve(acount);
            for (std::uint32_t i = 0; i < acount; ++i) {
                const std::uint8_t* r = a + kAdapterHeaderSize + std::size_t(i) * kAdapterRecordSize;
                AdapterRecord ad;
                ad.id = detail::load<std::uint32_t>(r);
                ad.target_id = detail::load<std::uint32_t>(r + 4);
                const std::uint8_t raw_kind = r[8];
                if (raw_kind < 1 || raw_kind > 6) return fail("adapter kind");
                ad.kind = static_cast<AdapterKind>(raw_kind);
                ad.flags = r[9];
                ad.old_arity = r[10];
                ad.param_a = r[11];
                ad.param_b = r[12];
                if (r[13] || r[14] || r[15]) return fail("adapter reserved bytes");
                std::memcpy(ad.payload, r + 16, 16);
                if (ad.id == 0 || ad.target_id == 0 || ad.id == ad.target_id ||
                    (!db.adapters_.empty() && ad.id <= db.adapters_.back().id))
                    return fail("adapter id");
                const auto* old_e = db.find(ad.id);
                const auto* tgt_e = db.find(ad.target_id);
                if (!old_e || !tgt_e || old_e->status != Status::Missing || old_e->sig_count != 0 ||
                    (tgt_e->status != Status::Resolved && tgt_e->status != Status::Verified))
                    return fail("adapter entry");
                const Kind want = raw_kind <= 4 ? Kind::Function : Kind::Code;
                if (old_e->kind != want || tgt_e->kind != want) return fail("adapter entry kind");
                switch (ad.kind) {
                case AdapterKind::InsertArg: {
                    if ((ad.flags & ~(kAdapterFlagChecked | kAdapterFlagReturnsOutPtr | kAdapterFlagSourceConst)) ||
                        ad.old_arity > 8 || ad.param_a > ad.old_arity || ad.param_a >= 8 ||
                        (ad.param_b != 1 && ad.param_b != 2 && ad.param_b != 4 && ad.param_b != 8) ||
                        (ad.source_is_const() && ad.returns_out_ptr()))
                        return fail("insert_arg adapter");
                    for (std::size_t j = 8; j < 16; ++j)
                        if (ad.payload[j] != 0) return fail("insert_arg payload");
                    break;
                }
                case AdapterKind::MoveArg: {
                    if ((ad.flags & ~kAdapterFlagChecked) || ad.old_arity < 1 || ad.old_arity > 8 ||
                        ad.param_a != 0 || ad.param_b != 0)
                        return fail("move_arg adapter");
                    std::uint8_t seen = 0;
                    for (std::uint8_t j = 0; j < ad.old_arity; ++j) {
                        if (ad.payload[j] >= ad.old_arity) return fail("move_arg perm");
                        const std::uint8_t bit = static_cast<std::uint8_t>(1u << ad.payload[j]);
                        if (seen & bit) return fail("move_arg perm");
                        seen |= bit;
                    }
                    for (std::size_t j = ad.old_arity; j < 16; ++j)
                        if (ad.payload[j] != 0) return fail("move_arg payload");
                    break;
                }
                case AdapterKind::DropArg: {
                    if ((ad.flags & ~kAdapterFlagChecked) || ad.old_arity < 1 || ad.old_arity > 8 ||
                        ad.param_a >= ad.old_arity || ad.param_b != 0)
                        return fail("drop_arg adapter");
                    for (std::size_t j = 8; j < 16; ++j)
                        if (ad.payload[j] != 0) return fail("drop_arg payload");
                    break;
                }
                case AdapterKind::ReturnPtrToValue: {
                    if ((ad.flags & ~(kAdapterFlagChecked | kAdapterFlagScalarToOutPtr)) || ad.old_arity > 8 ||
                        ad.param_a >= 4 ||
                        (ad.param_b != 1 && ad.param_b != 2 && ad.param_b != 4 && ad.param_b != 8))
                        return fail("return_ptr_to_value adapter");
                    if (ad.scalar_to_out_ptr()) {
                        if (ad.old_arity < 1 || ad.param_a >= ad.old_arity) return fail("return_ptr_to_value pos");
                    } else if (ad.param_a > ad.old_arity) {
                        return fail("return_ptr_to_value pos");
                    }
                    for (std::size_t j = 0; j < 16; ++j)
                        if (ad.payload[j] != 0) return fail("return_ptr_to_value payload");
                    break;
                }
                case AdapterKind::RegAlias: {
                    if ((ad.flags & ~kAdapterFlagChecked) || ad.old_arity != 0 || ad.param_a < 1 ||
                        ad.param_a > 8 || ad.param_b != 0 || !valid_pairs(ad.param_a, ad.payload))
                        return fail("reg_alias adapter");
                    break;
                }
                case AdapterKind::ReturnAddressMap: {
                    if ((ad.flags & ~kAdapterFlagChecked) || ad.old_arity != 0 || ad.param_a < 1 ||
                        ad.param_a > 15 || ad.param_b > 8 || !valid_pairs(ad.param_b, ad.payload))
                        return fail("return_address_map adapter");
                    break;
                }
                default: return fail("adapter kind");
                }
                db.adapters_.push_back(ad);
            }
        }
        if (h->flags & kFlagCheckedIds) {
            const auto at = std::uint64_t(h->strings_offset) + h->strings_size;
            if (!(h->flags & 1) || at + 12 > n || std::memcmp(d + at, "CHKD", 4) ||
                detail::load<std::uint32_t>(d + at + 4) != 1) return fail("checked-ID trailer");
            const auto count = detail::load<std::uint32_t>(d + at + 8);
            if (count > h->entry_count || at + 12 + std::uint64_t(count) * 4 != n)
                return fail("checked-ID count");
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto id = detail::load<std::uint32_t>(d + at + 12 + std::uint64_t(i) * 4);
                const auto* e = db.find(id);
                if (!e || (e->status != Status::Resolved && e->status != Status::Verified) ||
                    (!db.checked_ids_.empty() && id <= db.checked_ids_.back())) return fail("checked ID");
                db.checked_ids_.push_back(id);
            }
        }
        for (const auto& ad : db.adapters_) {
            if (db.find_adapter(ad.target_id) != nullptr) return fail("chained adapter");
            if (ad.checked() && !db.checked(ad.target_id)) return fail("checked adapter");
        }
        return db;
    }

    const Header& header() const { return header_; }
    const std::string& build() const { return header_.build; }
    std::size_t size() const { return entries_.size(); }
    const EntryView& at(std::size_t i) const { return entries_[i]; }
    const std::vector<EntryView>& entries() const { return entries_; }
    bool checked(std::uint32_t id) const {
        return std::binary_search(checked_ids_.begin(), checked_ids_.end(), id);
    }
    const std::vector<AdapterRecord>& adapters() const { return adapters_; }
    const AdapterRecord* find_adapter(std::uint32_t id) const {
        auto it = std::lower_bound(adapters_.begin(), adapters_.end(), id,
                                   [](const AdapterRecord& a, std::uint32_t v) { return a.id < v; });
        if (it == adapters_.end() || it->id != id) return nullptr;
        return &*it;
    }

    std::optional<std::size_t> index_of(std::uint32_t id) const {
        auto it = std::lower_bound(entries_.begin(), entries_.end(), id,
                                   [](const EntryView& e, std::uint32_t v) { return e.id < v; });
        if (it == entries_.end() || it->id != id) return std::nullopt;
        return static_cast<std::size_t>(it - entries_.begin());
    }

    std::optional<std::size_t> index_of(std::string_view name) const {
        auto it = by_name_.find(name);
        if (it == by_name_.end()) return std::nullopt;
        return it->second;
    }

    const EntryView* find(std::uint32_t id) const {
        auto i = index_of(id);
        return i ? &entries_[*i] : nullptr;
    }

    std::vector<SignatureRef> signatures(const EntryView& e) const {
        return std::vector<SignatureRef>(sigs_.begin() + e.first_sig, sigs_.begin() + e.first_sig + e.sig_count);
    }

    // A hash of the file's exact bytes: any change to an entry, signature or value changes it.
    std::uint64_t content_hash() const { return detail::fnv1a64(bytes_.data(), bytes_.size()); }

private:
    Header header_;
    std::vector<std::uint8_t> bytes_;
    std::vector<EntryView> entries_;
    std::vector<SignatureRef> sigs_;
    std::vector<AdapterRecord> adapters_;
    std::vector<std::uint32_t> checked_ids_;
    std::unordered_map<std::string_view, std::size_t> by_name_;
};

// ---------------------------------------------------------------------------
// Library: a database bound to a live module. Thread-safe after init().
// ---------------------------------------------------------------------------
struct Options {
    // Folder holding *.cdal files. Default: "CDAL" next to the game executable.
    std::filesystem::path directory;
    // Module to resolve against. Default: the process executable (Windows only).
    const std::uint8_t* module_base = nullptr;
    std::size_t module_size = 0;
    // Scan signatures when the database has no stored value for this build.
    bool allow_scan = true;
    // A database compiled into the mod: the bytes of a .cdal file, which must outlive init().
    // It is used when the folder has no database for this exact build, and the embedded one
    // is for this build or newer than the folder's newest. The folder may then be missing.
    const std::uint8_t* embedded_data = nullptr;
    std::size_t embedded_size = 0;
    // A site pack: a mod's own list of game addresses, built with `cdal pack` (docs/guides/PACKS.md). The folder
    // defaults to "CDAL/packs/<pack>" next to the game executable, and on a game build the pack has no
    // file for, init() scans all of its signatures in one pass. 1-32 characters of a-z, 0-9, _ and -.
    std::string pack;
    // Remember what scanning found, in "cache/scan-<pe timestamp>-<size of image>-<database hash>.txt"
    // inside the database folder, and use it on the next start with the same game executable and the
    // same database, so a game build without stored values is scanned once, not on every start. A new
    // database (an update to CDAL or the pack) starts a new file and deletes the old one for that
    // executable. Deleting the cache folder makes CDAL scan again. Only used when the folder exists.
    // cdal.dll turns it on for the game itself (no module_base); off by default here.
    bool scan_cache = false;
    // When a byte pattern has no match, look for it again behind another mod's hook jump on its first bytes
    // (find_hooked). False skips that search completely: for a clean image (the exe on disk, a dump of the game
    // without mods), where such a match could only be the wrong place. cdal-resolve sets it to false.
    bool allow_hooked = true;
};

// A pack name: 1-32 characters of a-z, 0-9, _ and -, starting with a letter or digit.
inline bool valid_pack_name(std::string_view name) {
    if (name.empty() || name.size() > 32) return false;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (i > 0 && (c == '_' || c == '-'));
        if (!ok) return false;
    }
    return true;
}

struct Record {
    std::uint32_t id = 0;
    std::string name;
    Kind kind = Kind::Unknown;
    Status status = Status::Missing;
    bool ok = false;
    std::uint64_t value = 0;  // RVA for address kinds, the value for Kind::Offset
    std::size_t matches = 0;
    bool hooked = false;  // found by scanning past another mod's hook on the function's first bytes
    std::string error;
};

class Library {
public:
    bool init(const Options& opt = {}) {
        std::lock_guard<std::mutex> lock(mutex_);
        ready_ = false;
        slots_.clear();
        vtables_.clear();
        found_.clear();
        rtti_.clear();
        str_.clear();
        db_.reset();
        cache_path_.clear();
        cache_header_.clear();
        cache_header_ok_ = false;
        cached_ = 0;
        options_ = opt;
        if (!opt.pack.empty() && !valid_pack_name(opt.pack))
            return fail("bad pack name '" + opt.pack + "': use 1-32 characters of a-z, 0-9, _ and -");

        std::string err;
        std::optional<Image> img;
        if (opt.module_base) {
            img = Image::from_mapped(opt.module_base, opt.module_size, &err);
        } else {
#ifdef _WIN32
            img = Image::main_module(&err);
#else
            err = "Options::module_base is required on this platform";
#endif
        }
        if (!img) return fail("module: " + err);
        image_ = std::move(*img);

        std::filesystem::path dir = opt.directory;
        if (dir.empty()) {
#ifdef _WIN32
            wchar_t buf[MAX_PATH * 4];
            const DWORD n = ::GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
            if (n == 0 || n >= std::size(buf)) return fail("cannot locate game executable");
            dir = std::filesystem::path(std::wstring(buf, n)).parent_path() / L"CDAL";
            if (!opt.pack.empty()) dir = dir / L"packs" / std::filesystem::path(opt.pack);
#else
            return fail("Options::directory is required on this platform");
#endif
        }

        std::optional<Header> embedded;
        if (opt.embedded_data && opt.embedded_size) {
            embedded = Header::parse(opt.embedded_data, opt.embedded_size, &err);
            if (!embedded) return fail("embedded database: " + err);
        }

        std::error_code ec;
        std::filesystem::path exact, newest;
        std::uint16_t exact_flags = 0;
        std::uint32_t newest_ts = 0;
        bool have_newest = false;
        auto better_exact = [](std::uint16_t a, const std::filesystem::path& ap, std::uint16_t b,
                               const std::filesystem::path& bp) {
            const bool a_rt = (a & kFlagRuntime) != 0;
            const bool b_rt = (b & kFlagRuntime) != 0;
            if (a_rt != b_rt) return !a_rt;
            const bool a_chk = (a & (4u | kFlagBsxChecked)) != 0;
            const bool b_chk = (b & (4u | kFlagBsxChecked)) != 0;
            if (a_chk != b_chk) return a_chk;
            return ap.filename().wstring() < bp.filename().wstring();
        };
        for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator();
             it.increment(ec)) {
            if (it->path().extension() != ".cdal") continue;
            auto h = Database::peek(it->path());
            if (!h) continue;
            if (h->has_values() && h->pe_timestamp == image_.timestamp() &&
                h->size_of_image == image_.size_of_image()) {
                if (exact.empty() || better_exact(h->flags, it->path(), exact_flags, exact)) {
                    exact = it->path();
                    exact_flags = h->flags;
                }
            }
            if (!have_newest || h->pe_timestamp > newest_ts ||
                (h->pe_timestamp == newest_ts && it->path().filename().wstring() < newest.filename().wstring())) {
                newest = it->path();
                newest_ts = h->pe_timestamp;
                have_newest = true;
            }
        }
        if (ec && !embedded) return fail("cannot read " + detail::path_utf8(dir) + ": " + ec.message());
        const bool embedded_exact = embedded && embedded->has_values() &&
                                    embedded->pe_timestamp == image_.timestamp() &&
                                    embedded->size_of_image == image_.size_of_image();
        const bool use_embedded =
            exact.empty() && embedded && (embedded_exact || !have_newest || embedded->pe_timestamp > newest_ts);
        exact_ = use_embedded ? embedded_exact : !exact.empty();
        const auto& pick = exact.empty() ? newest : exact;
        if (!use_embedded && pick.empty()) return fail("no .cdal database in " + detail::path_utf8(dir));
        directory_ = dir;
        source_ = use_embedded ? std::string("embedded") : detail::path_utf8(pick);
        auto db = use_embedded ? Database::from_bytes(std::vector<std::uint8_t>(opt.embedded_data,
                                                                                opt.embedded_data + opt.embedded_size),
                                                      &err)
                               : Database::load(pick, &err);
        if (!db) return fail(use_embedded ? "embedded database: " + err : err);
        db_ = std::move(*db);
        slots_.assign(db_->size(), Slot{});
        ready_ = true;
        error_.clear();
        if (opt.scan_cache && opt.allow_scan) load_cache();
        if (!opt.pack.empty() && opt.allow_scan) prefetch_locked();
        return true;
    }

    // Scans, in one pass over the module, the signatures of every entry that has no stored value for
    // this build, so the lookups after it don't each scan. Lookups do this lazily one entry at a time
    // otherwise, which is fine for a few entries and slow for hundreds. Returns the number of patterns
    // scanned. init() calls it for a pack; resolve_all() always does.
    std::size_t prefetch() {
        std::lock_guard<std::mutex> lock(mutex_);
        return prefetch_locked();
    }

    bool ready() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return ready_;
    }
    // True when the loaded database was built for this exact executable.
    bool exact_match() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return exact_;
    }
    // Stored data only: never scans, and a zero-valued offset remains available.
    bool build_supports(std::uint32_t id, bool require_checked = false) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!exact_ || !db_) return false;
        const auto* e = db_->find(id);
        return e && (e->status == Status::Resolved || e->status == Status::Verified) &&
            (!is_address(e->kind) || e->value < image_.size_of_image()) &&
            (!require_checked || db_->checked(id));
    }
    // Resolved/verified address entries known without scanning (exact database plus cached lookups).
    template <class F>
    void for_each_known_address(F&& fn) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return;
        if (exact_) {
            for (const auto& e : db_->entries()) {
                if ((e.status == Status::Resolved || e.status == Status::Verified) &&
                    is_address(e.kind) && e.value > 0 && e.value < image_.size_of_image()) {
                    fn(e.id, e.kind, e.value, e.name);
                }
            }
            return;
        }
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (!slots_[i].done) continue;
            const auto& r = slots_[i].rec;
            if (r.ok && is_address(r.kind) && r.value > 0 && r.value < image_.size_of_image()) {
                fn(r.id, r.kind, r.value, std::string_view(r.name));
            }
        }
    }
    std::string build() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return db_ ? db_->build() : std::string();
    }
    // The exact database's header flags (kFlag*), 0 when no database matches this executable.
    std::uint16_t build_flags() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return exact_ && db_ ? db_->header().flags : 0;
    }
    const Database* database() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return db_ ? &*db_ : nullptr;
    }
    const Image& image() const { return image_; }
    // Folder searched for databases.
    const std::filesystem::path& directory() const { return directory_; }
    // The scan-cache file for this executable and database (Options::scan_cache), or empty when off.
    const std::filesystem::path& cache_file() const { return cache_path_; }
    // How many entries init() took from the scan cache instead of scanning.
    std::size_t cached() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return cached_;
    }

    // cdal.dll only: where the scanner gets the game's own bytes from under CDAL's hooks and
    // patches, so a hook or patch placed through CDAL never hides a signature that covers it.
    void set_hooked_bytes(HookedBytesSource src) {
        std::lock_guard<std::mutex> lock(mutex_);
        hooked_ = std::move(src);
    }
    // The database in use: its path, or "embedded".
    const std::string& source() const { return source_; }
    std::string last_error() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return error_;
    }

    std::optional<std::uint32_t> id_of(std::string_view name) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!db_) return std::nullopt;
        auto i = db_->index_of(name);
        if (!i) return std::nullopt;
        return db_->at(*i).id;
    }

    Record lookup(std::uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        Record r;
        r.id = id;
        if (!db_) {
            r.error = "CDAL not initialized";
            return r;
        }
        auto i = db_->index_of(id);
        if (!i) {
            r.error = "unknown id " + std::to_string(id);
            return r;
        }
        return record_locked(*i);
    }

    // RVA for address kinds.
    std::optional<std::uint64_t> rva(std::uint32_t id) {
        auto r = lookup(id);
        if (!r.ok || !is_address(r.kind)) return std::nullopt;
        return r.value;
    }

    // Absolute address in the live module, or 0.
    std::uintptr_t address(std::uint32_t id) {
        auto r = rva(id);
        return r ? reinterpret_cast<std::uintptr_t>(image_.base()) + static_cast<std::uintptr_t>(*r) : 0;
    }

    std::uintptr_t address(std::string_view name) {
        auto id = id_of(name);
        return id ? address(*id) : 0;
    }

    // Value for Kind::Offset entries (struct offsets, constants).
    std::optional<std::uint64_t> value(std::uint32_t id) {
        auto r = lookup(id);
        if (!r.ok || r.kind != Kind::Offset) return std::nullopt;
        return r.value;
    }

    // Resolves every id; on failure lists the missing ones in *missing.
    bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
        return require(ids.begin(), ids.end(), missing);
    }

    template <class It>
    bool require(It first, It last, std::string* missing = nullptr) {
        bool ok = true;
        std::string out;
        for (; first != last; ++first) {
            auto r = lookup(*first);
            if (r.ok) continue;
            ok = false;
            if (!out.empty()) out += "; ";
            out += (r.name.empty() ? std::to_string(r.id) : r.name) + ": " + r.error;
        }
        if (missing) *missing = out;
        return ok;
    }

    // Each signature of an entry resolved on its own, in the database's order, the way `cdal resolve` records
    // them: a stored value is not used, the entry's kind is not checked and the signatures are not compared with
    // each other (the caller decides). It uses and fills the same caches as lookups: call prefetch() first for
    // many entries. Empty when the id is unknown or no database is loaded.
    std::vector<Resolution> resolve_signatures(std::uint32_t id) {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Resolution> out;
        if (!db_) return out;
        const auto i = db_->index_of(id);
        if (!i) return out;
        for (const auto& s : db_->signatures(db_->at(*i))) out.push_back(signature_locked(s));
        return out;
    }

    std::vector<Record> resolve_all() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<Record> out;
        if (!db_) return out;
        prefetch_locked();
        for (std::size_t i = 0; i < db_->size(); ++i) out.push_back(record_locked(i));
        return out;
    }

    // Primary vtable of a class, found through its RTTI by decorated (".?AVFoo@ns@@") or plain
    // ("ns::Foo") name, for classes without an id. 0 when the class has no RTTI in the module or
    // its offset-0 vtable is not unique. Each name is scanned once (well under a second on the
    // game) and remembered.
    std::uintptr_t find_vtable(std::string_view type) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!ready_) return 0;
        auto it = vtables_.find(std::string(type));
        if (it == vtables_.end()) {
            std::uint64_t rva = 0;
            for (const auto& name : decorate_rtti(type)) {
                const auto res = resolve_rtti(image_, name);
                if (res.ok) {
                    rva = res.value;
                    break;
                }
            }
            it = vtables_.emplace(std::string(type), rva).first;
        }
        return it->second ? reinterpret_cast<std::uintptr_t>(image_.base()) + static_cast<std::uintptr_t>(it->second)
                          : 0;
    }

    // Decorated RTTI name of an object's most-derived class (see rtti_class_name), or nullptr.
    const char* class_name(const void* object) const {
        return ready_ ? rtti_class_name(image_, object) : nullptr;
    }

    // Writes a JSON report of every entry, the input to `cdal import-report`.
    bool write_report(const std::filesystem::path& path) {
        auto recs = resolve_all();
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << "{\n  \"cdal_report\": 1,\n  \"library\": \"" CDAL_VERSION_STRING "\",\n"
          << "  \"pe_timestamp\": \"" << detail::hex(image_.timestamp()) << "\",\n"
          << "  \"size_of_image\": \"" << detail::hex(image_.size_of_image()) << "\",\n"
          << "  \"database_build\": \"" << build() << "\",\n"
          << "  \"exact_match\": " << (exact_ ? "true" : "false") << ",\n  \"entries\": [";
        for (std::size_t i = 0; i < recs.size(); ++i) {
            const auto& r = recs[i];
            f << (i ? ",\n" : "\n") << "    {\"id\": " << r.id << ", \"name\": \"" << json_escape(r.name)
              << "\", \"kind\": \"" << to_string(r.kind) << "\", \"ok\": " << (r.ok ? "true" : "false");
            if (r.ok) {
                f << ", \"status\": \"" << to_string(r.status) << "\", \"" << (is_address(r.kind) ? "rva" : "value")
                  << "\": \"" << detail::hex(r.value) << "\"";
            } else {
                f << ", \"error\": \"" << json_escape(r.error) << "\"";
            }
            f << ", \"matches\": " << r.matches << (r.hooked ? ", \"hooked\": true}" : "}");
        }
        f << "\n  ]\n}\n";
        return static_cast<bool>(f);
    }

private:
    struct Slot {
        bool done = false;
        Record rec;
    };

    // prefetch(), with mutex_ held. Byte patterns go through one MultiScan pass; rtti and str signatures through
    // their batch passes (resolve_rtti_batch, find_string_leas_batch). What the lookups after it get is exactly
    // what they would have found one by one.
    std::size_t prefetch_locked() {
        if (!ready_ || !options_.allow_scan) return 0;
        std::vector<std::pair<std::string, Pattern>> pats;
        std::unordered_map<std::string_view, std::size_t> want;
        std::vector<std::string> rtti_names, str_texts;
        std::unordered_map<std::string_view, bool> seen;
        for (std::size_t i = 0; i < db_->size(); ++i) {
            const EntryView& e = db_->at(i);
            if (slots_[i].done || (exact_ && e.status != Status::Missing)) continue;
            for (const auto& sig : db_->signatures(e)) {
                if (detail::is_rtti(sig.pattern)) {
                    std::string name(sig.pattern.substr(detail::kRtti.size()));
                    if (!rtti_.count(name) && seen.emplace(sig.pattern, true).second) rtti_names.push_back(std::move(name));
                    continue;
                }
                if (detail::is_str(sig.pattern)) {
                    std::string text(sig.pattern);
                    if (!str_.count(text) && seen.emplace(sig.pattern, true).second) str_texts.push_back(std::move(text));
                    continue;
                }
                if (found_.count(std::string(sig.pattern))) continue;
                const std::size_t w = sig.index < 0 ? 2 : static_cast<std::size_t>(sig.index) + 1;
                auto it = want.find(sig.pattern);
                if (it != want.end()) {
                    it->second = (std::max)(it->second, w);
                    continue;
                }
                auto pat = Pattern::parse(sig.pattern);
                if (!pat) continue;
                want.emplace(sig.pattern, w);
                pats.emplace_back(std::string(sig.pattern), std::move(*pat));
            }
        }
        if (!rtti_names.empty()) {
            auto res = detail::resolve_rtti_batch(image_, rtti_names);
            for (std::size_t k = 0; k < rtti_names.size(); ++k) rtti_.emplace(rtti_names[k], std::move(res[k]));
        }
        if (!str_texts.empty()) {
            std::vector<Resolution> res;
            std::vector<std::vector<std::size_t>> leas;
            std::shared_ptr<const std::vector<HookedBytes>> keep;
            const auto ov = overlays(keep);
            detail::find_string_leas_batch(image_, str_texts, res, leas, ov.empty() ? nullptr : &ov);
            for (std::size_t k = 0; k < str_texts.size(); ++k)
                str_.emplace(str_texts[k], std::make_pair(std::move(res[k]), std::move(leas[k])));
        }
        if (pats.empty()) return rtti_names.size() + str_texts.size();
        detail::MultiScan scan;
        std::vector<std::size_t> batched;
        for (std::size_t i = 0; i < pats.size(); ++i)
            if (scan.add(pats[i].second, want[pats[i].first])) batched.push_back(i);
        scan.run(image_);
        for (std::size_t k = 0; k < batched.size(); ++k) {
            const auto& name = pats[batched[k]].first;
            found_[name] = Found{scan.hits(k), want[name]};
        }
        return batched.size() + rtti_names.size() + str_texts.size();
    }

    // A pattern's matches in scan order, up to `want` of them (fewer means that's all there are).
    struct Found {
        std::vector<std::size_t> hits;
        std::size_t want = 0;
    };

    // resolve(), with each pattern's matches remembered: entries often share a pattern (a pack's sites
    // inside one function share that function's), and prefetch() fills this for many at once.
    Resolution scan(const std::string& text, const Pattern& pat, const Recipe& recipe, std::int32_t index) {
        const std::size_t want = index < 0 ? 2 : static_cast<std::size_t>(index) + 1;
        auto it = found_.find(text);
        if (it == found_.end() || (it->second.want < want && it->second.hits.size() >= it->second.want)) {
            Found f;
            f.want = want;
            detail::for_each_scan_range(
                image_,
                [&](const std::uint8_t* d, std::size_t n, std::size_t bias) { pat.find(d, n, f.hits, want, bias); },
                [&] { return f.hits.size() >= want; });
            it = found_.insert_or_assign(text, std::move(f)).first;
        }
        std::vector<std::size_t> hits(it->second.hits.begin(),
                                      it->second.hits.begin() + static_cast<std::ptrdiff_t>(
                                                                    (std::min)(want, it->second.hits.size())));
        std::shared_ptr<const std::vector<HookedBytes>> keep;
        const auto ov = overlays(keep);
        if (!ov.empty()) detail::add_overlay_hits(image_, pat, ov, want, hits);
        if (hits.empty() && index < 0 && options_.allow_hooked)
            return detail::resolve_with_overlays(image_, pat, recipe, index, true, ov.empty() ? nullptr : &ov);
        return detail::apply_recipe(image_, hits, false, recipe, index, ov.empty() ? nullptr : &ov);
    }

    // One signature on its own (resolve_signatures), with mutex_ held.
    Resolution signature_locked(const SignatureRef& s) {
        Resolution res;
        std::string perr;
        if (detail::is_rtti(s.pattern)) {
            auto rec = Recipe::parse(s.recipe, &perr);
            if (!rec) {
                res.error = perr;
                return res;
            }
            const std::string name(s.pattern.substr(detail::kRtti.size()));
            auto it = rtti_.find(name);
            if (it == rtti_.end()) it = rtti_.emplace(name, resolve_rtti(image_, name)).first;
            res = it->second;
            if (res.ok && !rec->ops().empty()) {
                std::shared_ptr<const std::vector<HookedBytes>> keep;
                const auto ov = overlays(keep);
                res = detail::apply_recipe(image_, {static_cast<std::size_t>(res.value)}, false, *rec, -1,
                                           ov.empty() ? nullptr : &ov);
            }
            return res;
        }
        if (detail::is_str(s.pattern)) {
            auto rec = Recipe::parse(s.recipe, &perr);
            if (!rec) {
                res.error = perr;
                return res;
            }
            const std::string text(s.pattern);
            auto it = str_.find(text);
            if (it == str_.end()) {
                std::vector<std::size_t> leas;
                std::shared_ptr<const std::vector<HookedBytes>> keep;
                const auto ov = overlays(keep);
                Resolution found = find_string_leas(image_, text, leas, ov.empty() ? nullptr : &ov);
                it = str_.emplace(text, std::make_pair(found, std::move(leas))).first;
            }
            const auto& leas = it->second.second;
            res = it->second.first;
            if (res.ok && s.index < 0 && leas.size() > 1) {
                res.ok = false;
                res.error = "the string is loaded by more than one lea";
            } else if (res.ok && s.index >= 0 && leas.size() <= static_cast<std::size_t>(s.index)) {
                res.ok = false;
                res.error = "the string is loaded by fewer than index+1 leas";
            } else if (res.ok) {
                std::shared_ptr<const std::vector<HookedBytes>> keep;
                const auto ov = overlays(keep);
                res = detail::apply_recipe(image_, {leas[s.index < 0 ? 0 : static_cast<std::size_t>(s.index)]}, false,
                                           *rec, -1, ov.empty() ? nullptr : &ov);
                res.matches = leas.size();
            }
            return res;
        }
        auto pat = Pattern::parse(s.pattern, &perr);
        auto rec = pat ? Recipe::parse(s.recipe, &perr) : std::nullopt;
        if (!pat || !rec) {
            res.error = perr;
            return res;
        }
        return scan(std::string(s.pattern), *pat, *rec, s.index);
    }

    // The bytes CDAL's hook manager replaced inside this image, as RVAs. `keep` holds them while used.
    std::vector<detail::Overlay> overlays(std::shared_ptr<const std::vector<HookedBytes>>& keep) const {
        std::vector<detail::Overlay> out;
        if (!hooked_ || !(keep = hooked_())) return out;
        const auto base = reinterpret_cast<std::uintptr_t>(image_.base());
        for (const auto& h : *keep) {
            if (h.address < base || h.original.empty() || h.address - base > image_.size() ||
                h.original.size() > image_.size() - (h.address - base))
                continue;
            out.push_back({static_cast<std::uint64_t>(h.address - base), h.original.data(), h.original.size()});
        }
        return out;
    }

    bool fail(std::string msg) {
        error_ = std::move(msg);
        return false;
    }

    static std::string json_escape(std::string_view s) {
        std::string o;
        for (char c : s) {
            if (c == '"' || c == '\\') {
                o += '\\';
                o += c;
            } else if (static_cast<unsigned char>(c) < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            } else {
                o += c;
            }
        }
        return o;
    }

    Record record(std::size_t i) {
        std::lock_guard<std::mutex> lock(mutex_);
        return record_locked(i);
    }

    Record record_locked(std::size_t i) {
        Slot& slot = slots_[i];
        if (slot.done) return slot.rec;
        const EntryView& e = db_->at(i);
        Record r;
        r.id = e.id;
        r.name = std::string(e.name);
        r.kind = e.kind;
        if (exact_ && (e.status == Status::Resolved || e.status == Status::Verified) &&
            is_address(e.kind) && e.value >= image_.size_of_image()) {
            r.error = "the database's value " + detail::hex(e.value) + " is outside the game's image";
        } else if (exact_ && (e.status == Status::Resolved || e.status == Status::Verified)) {
            r.ok = true;
            r.status = e.status;
            r.value = e.value;
        } else if (exact_ && e.status != Status::Missing) {
            r.error = "unsupported database status for this build";
        } else if (exact_ && db_->find_adapter(e.id) != nullptr) {
            r.error = "requires cdal.dll for contract adapter";
        } else if (!options_.allow_scan) {
            r.error = "no value for this game build";
        } else if (e.sig_count == 0) {
            r.error = "no value for this game build and no signature";
        } else {
            r.error = "no signature matched";
            detail::VtableEvidence evidence;
            for (const auto& s : db_->signatures(e)) {
                Resolution res;
                if (detail::is_rtti(s.pattern)) {
                    // A vtable itself, or (with a recipe that starts with ptr) a function in one of its slots.
                    std::string perr;
                    auto rec = Recipe::parse(s.recipe, &perr);
                    const bool vt = e.kind == Kind::VTable;
                    if (!rec || s.index >= 0 || vt != rec->ops().empty() ||
                        (!vt && rec->ops().front().type != Op::Type::Ptr)) {
                        if (!r.ok)
                            r.error = rec ? "an rtti signature needs kind vtable and no recipe, or a recipe that "
                                            "starts with ptr; and no index"
                                          : perr;
                        continue;
                    }
                    const std::string name(s.pattern.substr(detail::kRtti.size()));
                    auto it = rtti_.find(name);
                    if (it == rtti_.end()) it = rtti_.emplace(name, resolve_rtti(image_, name)).first;
                    res = it->second;
                    if (res.ok && !vt) {
                        std::shared_ptr<const std::vector<HookedBytes>> keep;
                        const auto ov = overlays(keep);
                        res = detail::apply_recipe(image_, {static_cast<std::size_t>(res.value)}, false, *rec, -1,
                                                   ov.empty() ? nullptr : &ov);
                    }
                } else if (detail::is_str(s.pattern)) {
                    // The lea that loads a string; the recipe runs from it.
                    std::string perr;
                    auto rec = Recipe::parse(s.recipe, &perr);
                    if (!rec) {
                        if (!r.ok) r.error = perr;
                        continue;
                    }
                    const std::string text(s.pattern);
                    auto it = str_.find(text);
                    if (it == str_.end()) {
                        std::vector<std::size_t> leas;
                        std::shared_ptr<const std::vector<HookedBytes>> keep;
                        const auto ov = overlays(keep);
                        Resolution found = find_string_leas(image_, text, leas, ov.empty() ? nullptr : &ov);
                        it = str_.emplace(text, std::make_pair(found, std::move(leas))).first;
                    }
                    const auto& leas = it->second.second;
                    res = it->second.first;
                    if (res.ok && s.index < 0 && leas.size() > 1) {
                        res.ok = false;
                        res.error = "the string is loaded by more than one lea";
                    } else if (res.ok && s.index >= 0 && leas.size() <= static_cast<std::size_t>(s.index)) {
                        res.ok = false;
                        res.error = "the string is loaded by fewer than index+1 leas";
                    } else if (res.ok) {
                        std::shared_ptr<const std::vector<HookedBytes>> keep;
                        const auto ov = overlays(keep);
                        res = detail::apply_recipe(image_, {leas[s.index < 0 ? 0 : static_cast<std::size_t>(s.index)]},
                                                   false, *rec, -1, ov.empty() ? nullptr : &ov);
                        res.matches = leas.size();
                    }
                } else {
                    std::string perr;
                    auto pat = Pattern::parse(s.pattern, &perr);
                    auto rec = pat ? Recipe::parse(s.recipe, &perr) : std::nullopt;
                    if (!pat || !rec) {
                        if (!r.ok) r.error = perr;
                        continue;
                    }
                    res = scan(std::string(s.pattern), *pat, *rec, s.index);
                }
                if (res.ok && !res.is_value) {
                    auto why = detail::misplaced(image_, e.kind, res.value);
                    if (!why.empty()) {
                        res.ok = false;
                        res.error = std::move(why);
                    }
                }
                if (res.ok && res.is_value == (e.kind == Kind::Offset)) {
                    // Every signature is tried: two that find different places mean at least one is wrong,
                    // so the entry gets no value rather than whichever came first (as `cdal resolve` does).
                    if (r.ok && r.value != res.value) {
                        r.ok = false;
                        r.error = "signatures disagree: " + detail::hex(r.value) + ", " + detail::hex(res.value);
                        break;
                    }
                    if (e.kind == Kind::VTable) evidence.add(s);
                    if (!r.ok) {
                        r.ok = true;
                        r.status = Status::Scanned;
                        r.value = res.value;
                        r.matches = res.matches;
                        r.hooked = res.hooked;
                        r.error.clear();
                    }
                    continue;
                }
                if (!r.ok) {
                    r.matches = res.matches;
                    r.hooked = res.hooked;
                    r.error = res.ok ? "recipe result does not fit entry kind" : res.error;
                }
            }
            if (r.ok && evidence.error()) {
                r.ok = false;
                r.status = Status::Missing;
                r.value = 0;
                r.error = evidence.error();
            }
            remember(r);
        }
        slot.done = true;
        slot.rec = r;
        return r;
    }

    // Scan cache (Options::scan_cache). Each line is "<crc> <id> <kind> ok <value> <matches> <hooked>" or
    // "<crc> <id> <kind> fail <error>", where crc is the low 32 bits of the FNV-1a of the rest of the line.
    static constexpr const char* kCacheSuffix =
        " (remembered from an earlier start on this game executable; delete the cache folder to scan again)";

    static std::string cache_crc(std::string_view body) {
        char b[16];
        std::snprintf(b, sizeof b, "%08X", static_cast<unsigned>(detail::fnv1a64(body.data(), body.size())));
        return b;
    }

    // init(), with mutex_ held: takes the remembered results for entries that would be scanned.
    void load_cache() {
        std::error_code ec;
        if (!std::filesystem::is_directory(directory_, ec)) return;
        char prefix[40], name[80];
        std::snprintf(prefix, sizeof prefix, "scan-%08X-%08X-", static_cast<unsigned>(image_.timestamp()),
                      static_cast<unsigned>(image_.size_of_image()));
        const auto hash = db_->content_hash();
        std::snprintf(name, sizeof name, "%s%016llX.txt", prefix, static_cast<unsigned long long>(hash));
        const auto dir = directory_ / "cache";
        cache_path_ = dir / name;
        // Version 1 could remember a false unique match after filtering a patch from a capped scan.
        // Version 2 could accept a vtable from shifted slot pointers alone.
        cache_header_ = "cdal-scan-cache 3 " + detail::hex(image_.timestamp()) + " " +
                        detail::hex(image_.size_of_image()) + " " + detail::hex(hash);
        // Files for this executable and an older database: their results may be stale.
        for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator();
             it.increment(ec)) {
            const auto file = detail::path_utf8(it->path().filename());
            if (file != name && file.rfind(prefix, 0) == 0 && file.size() > 4 &&
                file.compare(file.size() - 4, 4, ".txt") == 0) {
                std::error_code rm;
                std::filesystem::remove(it->path(), rm);
            }
        }
        std::ifstream f(cache_path_, std::ios::binary);
        std::string line;
        if (!f || !std::getline(f, line) || line != cache_header_) return;
        cache_header_ok_ = true;
        while (std::getline(f, line)) {
            const auto sp = line.find(' ');
            if (sp != 8 || cache_crc(std::string_view(line).substr(9)) != line.substr(0, 8)) continue;
            const std::string body = line.substr(9);
            char* end = nullptr;
            const unsigned long long id = std::strtoull(body.c_str(), &end, 10);
            if (end == body.c_str() || *end != ' ') continue;
            const char* p = end + 1;
            const unsigned long kind = std::strtoul(p, &end, 10);
            if (end == p || *end != ' ') continue;
            p = end + 1;
            const auto i = id <= 0xFFFFFFFFull ? db_->index_of(static_cast<std::uint32_t>(id)) : std::nullopt;
            if (!i) continue;
            const EntryView& e = db_->at(*i);
            if (static_cast<unsigned long>(e.kind) != kind || (exact_ && e.status != Status::Missing) ||
                e.sig_count == 0)
                continue;
            Record r;
            r.id = e.id;
            r.name = std::string(e.name);
            r.kind = e.kind;
            if (std::strncmp(p, "ok ", 3) == 0) {
                p += 3;
                const unsigned long long value = std::strtoull(p, &end, 16);
                if (end == p || *end != ' ') continue;
                p = end + 1;
                const unsigned long long matches = std::strtoull(p, &end, 10);
                if (end == p || *end != ' ' || (end[1] != '0' && end[1] != '1') || end[2] != 0) continue;
                // The same checks a fresh scan gets: a value that can't be right for its kind is not used.
                if (is_address(e.kind) &&
                    (value >= image_.size_of_image() || !detail::misplaced(image_, e.kind, value).empty()))
                    continue;
                r.ok = true;
                r.status = Status::Scanned;
                r.value = value;
                r.matches = static_cast<std::size_t>(matches);
                r.hooked = end[1] == '1';
            } else if (std::strncmp(p, "fail ", 5) == 0) {
                r.error = std::string(p + 5) + kCacheSuffix;
            } else {
                continue;
            }
            Slot& slot = slots_[*i];
            if (!slot.done) ++cached_;
            slot.done = true;
            slot.rec = std::move(r);
        }
    }

    // record_locked(), with mutex_ held: appends a scan result to the cache file.
    // Transient hook interference failures are not persisted so future runs can retry cleanly.
    void remember(const Record& r) {
        if (cache_path_.empty()) return;
        if (!r.ok && (r.hooked || r.error.find("hook") != std::string::npos)) return;
        std::string body = std::to_string(r.id) + " " + std::to_string(static_cast<unsigned>(r.kind));
        if (r.ok) {
            body += " ok " + detail::hex(r.value) + " " + std::to_string(r.matches) + (r.hooked ? " 1" : " 0");
        } else {
            std::string err = r.error;
            std::replace(err.begin(), err.end(), '\n', ' ');
            std::replace(err.begin(), err.end(), '\r', ' ');
            body += " fail " + err;
        }
        std::error_code ec;
        if (!cache_header_ok_) std::filesystem::create_directories(cache_path_.parent_path(), ec);
        std::ofstream f(cache_path_, std::ios::binary | (cache_header_ok_ ? std::ios::app : std::ios::trunc));
        if (!f) return;
        if (!cache_header_ok_) f << cache_header_ << '\n';
        f << cache_crc(body) << ' ' << body << '\n';
        f.flush();
        if (f) cache_header_ok_ = true;
    }

    mutable std::mutex mutex_;
    Options options_;
    Image image_;
    std::filesystem::path directory_;
    std::string source_;
    std::optional<Database> db_;
    std::vector<Slot> slots_;
    std::unordered_map<std::string, std::uint64_t> vtables_;  // find_vtable results, 0 = not found
    std::unordered_map<std::string, Found> found_;            // pattern text -> its matches
    std::unordered_map<std::string, Resolution> rtti_;        // rtti name -> its vtable
    std::unordered_map<std::string, std::pair<Resolution, std::vector<std::size_t>>> str_;  // str text -> its leas
    HookedBytesSource hooked_;                                // cdal.dll: bytes its hooks and patches replaced
    std::filesystem::path cache_path_;                        // scan-cache file, empty when off
    std::string cache_header_;                                // its first line for this exe and database
    bool cache_header_ok_ = false;                            // the file starts with cache_header_
    std::size_t cached_ = 0;                                  // entries init() took from it
    std::string error_ = "CDAL not initialized";
    bool ready_ = false;
    bool exact_ = false;
};

// ---------------------------------------------------------------------------
// Global convenience API
// ---------------------------------------------------------------------------
}  // namespace cdal

#ifdef CDAL_SHARED
#include "cdal.h"
#endif

namespace cdal {

#ifndef CDAL_SHARED
inline Library& instance() {
    static Library lib;
    return lib;
}
inline bool init(const Options& opt = {}) { return instance().init(opt); }
inline std::uintptr_t address(std::uint32_t id) { return instance().address(id); }
inline std::uintptr_t address(std::string_view name) { return instance().address(name); }
inline std::optional<std::uint64_t> value(std::uint32_t id) { return instance().value(id); }
inline bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
    return instance().require(ids, missing);
}
inline std::string last_error() { return instance().last_error(); }
inline std::string build() { return instance().build(); }
inline std::uintptr_t find_vtable(std::string_view type) { return instance().find_vtable(type); }
inline const char* class_name(const void* object) { return instance().class_name(object); }
#else
inline bool init(const Options& opt = {}) {
    cdal_init_options o{};
    o.struct_size = sizeof(o);
    std::string dir = detail::path_utf8(opt.directory);
    o.directory_utf8 = dir.empty() ? nullptr : dir.c_str();
    o.module_base = opt.module_base;
    o.module_size = opt.module_size;
    o.allow_scan = opt.allow_scan ? 1 : 0;
    o.embedded_data = opt.embedded_data;
    o.embedded_size = opt.embedded_size;
    return cdal_init_ex(&o) == CDAL_OK;
}
inline std::uintptr_t address(std::uint32_t id) { return cdal_address(id); }
inline std::uintptr_t address(std::string_view name) { return cdal_address_by_name(std::string(name).c_str()); }
inline std::optional<std::uint64_t> value(std::uint32_t id) {
    std::uint64_t v = 0;
    if (cdal_value(id, &v) != CDAL_OK) return std::nullopt;
    return v;
}
inline bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
    char buf[2048] = {};
    const bool ok = cdal_require(ids.begin(), static_cast<std::uint32_t>(ids.size()), buf, sizeof buf) == CDAL_OK;
    if (missing) *missing = buf;
    return ok;
}
inline std::string last_error() { return cdal_last_error(); }
inline std::string build() { return cdal_build_name(); }
// These two need cdal.dll 0.3 or later (cdal_api_version() >= 3).
inline std::uintptr_t find_vtable(std::string_view type) { return cdal_vtable_by_type(std::string(type).c_str()); }
inline const char* class_name(const void* object) { return cdal_class_name(object); }
#endif

namespace detail {
// cdal_feature_report from cdal.h (API version 6, extended in API 9), here too so the header-only build has it.
struct FeatureReport {
    std::uint32_t struct_size;
    const char* owner;
    const char* feature;
    std::uint32_t state;
    const char* reason;
    const std::uint32_t* ids;
    std::uint32_t id_count;
    std::uint32_t error_code;
};
using ReportFeatureFn = int (*)(const FeatureReport*);

// cdal_report_feature in a loaded module, or null: an older cdal.dll, or none loaded. Found at run
// time, never imported, so a mod that reports features still loads on any cdal.dll.
inline ReportFeatureFn find_report_feature(const wchar_t* module = L"cdal.dll") {
#ifdef _WIN32
    const HMODULE m = ::GetModuleHandleW(module);
    if (!m) return nullptr;
    return reinterpret_cast<ReportFeatureFn>(reinterpret_cast<void (*)()>(::GetProcAddress(m, "cdal_report_feature")));
#else
    (void)module;
    return nullptr;
#endif
}
}  // namespace detail

// Structured feature error codes matching cdal_feature_error in cdal.h (API version 9).
enum class FeatureError : std::uint32_t {
    None = 0,
    MissingId = 1,
    HookConflict = 2,
    HookFailed = 3,
    Unsupported = 4,
    Disabled = 5,
    Fault = 6,
    Dependency = 7,
    Other = 8,
};

inline const char* to_string(FeatureError e) {
    switch (e) {
    case FeatureError::MissingId: return "missing_id";
    case FeatureError::HookConflict: return "hook_conflict";
    case FeatureError::HookFailed: return "hook_failed";
    case FeatureError::Unsupported: return "unsupported";
    case FeatureError::Disabled: return "disabled";
    case FeatureError::Fault: return "fault";
    case FeatureError::Dependency: return "dependency";
    case FeatureError::Other: return "other";
    default: return "";
    }
}

// One feature of a mod: its require() and its state, which a cdal.dll with C API 6 or later writes
// to CDAL/hooks.log, CDAL/session.json and crash notes. With an older cdal.dll it reports nothing and
// works as before, so using it never raises the CDAL version a mod needs.
//
//   static cdal::Feature travel{"Crimson FastLoad", "Fast travel loading"};
//   if (!travel.require({ids::Travel::QueueCall1, ids::Travel::QueueCall2})) return;  // off, with the missing IDs
//   if (!hook.create(...)) travel.off(err);                                            // a later failure (rule 7)
//
// Name the feature as the mod's enrollment does (db/mods/<key>.json).
class Feature {
public:
    Feature(std::string owner, std::string name) : owner_(std::move(owner)), name_(std::move(name)) {}

    // cdal::require() for the feature's IDs; reports it on, or off with what is missing.
    bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
        ids_.assign(ids.begin(), ids.end());
        std::string m;
        const bool ok = ::cdal::require(ids, &m);
        if (missing) *missing = m;
        on_ = ok;
        error_code_ = ok ? FeatureError::None : FeatureError::MissingId;
        reason_ = ok ? std::string() : "missing on " + ::cdal::build() + ": " + m;
        report();
        return ok;
    }
    // The feature stopped working after its require(): a hook that failed, a check that didn't pass.
    void off(std::string_view reason, FeatureError code = FeatureError::None) {
        on_ = false;
        error_code_ = code;
        reason_ = std::string(reason);
        report();
    }
    void on() {
        on_ = true;
        error_code_ = FeatureError::None;
        reason_.clear();
        report();
    }

    bool is_on() const { return on_; }
    FeatureError error_code() const { return error_code_; }
    const std::string& reason() const { return reason_; }
    const std::string& owner() const { return owner_; }
    const std::string& name() const { return name_; }

private:
    void report() const {
        const auto fn = detail::find_report_feature();
        if (!fn) return;
        detail::FeatureReport r{};
        r.struct_size = sizeof r;
        r.owner = owner_.c_str();
        r.feature = name_.c_str();
        r.state = on_ ? 1u : 2u;  // CDAL_FEATURE_ON, CDAL_FEATURE_OFF
        r.reason = reason_.c_str();
        r.ids = ids_.empty() ? nullptr : ids_.data();
        r.id_count = static_cast<std::uint32_t>(ids_.size());
        r.error_code = on_ ? 0u : static_cast<std::uint32_t>(error_code_);
        fn(&r);
    }

    std::string owner_;
    std::string name_;
    std::vector<std::uint32_t> ids_;
    bool on_ = false;
    FeatureError error_code_ = FeatureError::None;
    std::string reason_;
};

#ifdef CDAL_SHARED
static_assert(sizeof(detail::FeatureReport) == sizeof(cdal_feature_report), "detail::FeatureReport mirrors cdal.h");
static_assert(offsetof(detail::FeatureReport, id_count) == offsetof(cdal_feature_report, id_count),
              "detail::FeatureReport mirrors cdal.h");
static_assert(offsetof(detail::FeatureReport, error_code) == offsetof(cdal_feature_report, error_code),
              "detail::FeatureReport mirrors cdal.h");
#endif

// Typed address: cdal::ptr<void (*)(Actor*)>(id), cdal::ptr<WorldSystem**>(id).
template <class T>
T ptr(std::uint32_t id) {
    return reinterpret_cast<T>(address(id));
}

// Lazily resolved typed address, in the style of CommonLibSSE's REL::Relocation.
template <class T>
class Relocation {
public:
    constexpr explicit Relocation(std::uint32_t id, std::ptrdiff_t offset = 0) : id_(id), offset_(offset) {}

    std::uintptr_t address() const {
        const auto a = ::cdal::address(id_);
        return a ? a + static_cast<std::uintptr_t>(offset_) : 0;
    }
    T get() const { return reinterpret_cast<T>(address()); }
    explicit operator bool() const { return address() != 0; }
    std::uint32_t id() const { return id_; }

    template <class... Args>
    decltype(auto) operator()(Args&&... args) const {
        return get()(std::forward<Args>(args)...);
    }

private:
    std::uint32_t id_;
    std::ptrdiff_t offset_;
};

// A site pack: a mod's own list of game addresses with ids of its own, in CDAL/packs/<name>/, built with
// `cdal pack` (docs/guides/PACKS.md). Any number can be open next to CDAL's database.
//
//   static cdal::Pack pack;
//   if (!pack.open("my-mod")) log(pack.last_error());
//   if (pack.status(pack_ids::Player::Update_hook) == cdal::Status::Verified)  // code unchanged
//       patch(pack.address(pack_ids::Player::Update_hook));
//
// status() is Verified when the site's function has the same code as on the build the pack was made
// on, Resolved when it was found and no code check was asked for, Scanned when it was found on a build
// the pack has no file for (nothing checked its code), and Missing when it is unavailable.
#ifndef CDAL_SHARED
class Pack {
public:
    bool open(std::string_view name, Options opt = {}) {
        opt.pack = std::string(name);
        return lib_.init(opt);
    }
    bool ready() const { return lib_.ready(); }
    bool exact_match() const { return lib_.exact_match(); }
    std::string build() const { return lib_.build(); }
    std::uintptr_t address(std::uint32_t id) { return lib_.address(id); }
    std::uintptr_t address(std::string_view name) { return lib_.address(name); }
    Status status(std::uint32_t id) {
        const auto r = lib_.lookup(id);
        return r.ok ? r.status : Status::Missing;
    }
    bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
        return lib_.require(ids, missing);
    }
    std::string last_error() const { return lib_.last_error(); }
    bool write_report(const std::filesystem::path& path) { return lib_.write_report(path); }
    Library& library() { return lib_; }

private:
    Library lib_;
};
#else
// Needs cdal.dll 0.4 or later (cdal_api_version() >= 4).
class Pack {
public:
    Pack() = default;
    Pack(const Pack&) = delete;
    Pack& operator=(const Pack&) = delete;
    ~Pack() { cdal_pack_close(pack_); }

    bool open(std::string_view name, const Options& opt = {}) {
        cdal_pack_close(pack_);
        pack_ = nullptr;
        cdal_init_options o{};
        o.struct_size = sizeof(o);
        std::string dir = detail::path_utf8(opt.directory);
        o.directory_utf8 = dir.empty() ? nullptr : dir.c_str();
        o.module_base = opt.module_base;
        o.module_size = opt.module_size;
        o.allow_scan = opt.allow_scan ? 1 : 0;
        o.embedded_data = opt.embedded_data;
        o.embedded_size = opt.embedded_size;
        const bool ok = cdal_pack_open(std::string(name).c_str(), &o, &pack_) == CDAL_OK;
        if (!ok) error_ = cdal_last_error();
        return ok;
    }
    bool ready() const { return pack_ != nullptr; }
    bool exact_match() const { return cdal_pack_build_matched(pack_) != 0; }
    std::string build() const { return cdal_pack_build_name(pack_); }
    std::uintptr_t address(std::uint32_t id) { return cdal_pack_address(pack_, id); }
    std::uintptr_t address(std::string_view name) {
        const auto id = cdal_pack_id_by_name(pack_, std::string(name).c_str());
        return id ? address(id) : 0;
    }
    Status status(std::uint32_t id) {
        cdal_entry_info info{};
        info.struct_size = sizeof(info);
        return cdal_pack_lookup(pack_, id, &info) == CDAL_OK ? static_cast<Status>(info.status) : Status::Missing;
    }
    bool require(std::initializer_list<std::uint32_t> ids, std::string* missing = nullptr) {
        char buf[2048] = {};
        const bool ok =
            cdal_pack_require(pack_, ids.begin(), static_cast<std::uint32_t>(ids.size()), buf, sizeof buf) == CDAL_OK;
        if (missing) *missing = buf;
        return ok;
    }
    std::string last_error() const { return pack_ ? std::string(cdal_last_error()) : error_; }
    bool write_report(const std::filesystem::path& path) {
        return cdal_pack_write_report(pack_, detail::path_utf8(path).c_str()) == CDAL_OK;
    }

private:
    cdal_pack* pack_ = nullptr;
    std::string error_ = "pack not opened";
};
#endif

namespace detail {
inline const char*& crash_context_slot() noexcept {
    thread_local const char* current = nullptr;
    return current;
}
}  // namespace detail

// Thread-local crash context breadcrumb (C API 8; resolves via GetProcAddress when available,
// so using it never requires a newer cdal.dll at load time).
inline void set_crash_context(const char* context) noexcept {
    detail::crash_context_slot() = context;
#if defined(CDAL_SHARED) && defined(_WIN32)
    using SetCtxFn = void (*)(const char*);
    static std::atomic<SetCtxFn> cached{nullptr};
    SetCtxFn fn = cached.load(std::memory_order_acquire);
    if (!fn) {
        if (const HMODULE m = ::GetModuleHandleW(L"cdal.dll")) {
            fn = reinterpret_cast<SetCtxFn>(reinterpret_cast<void (*)()>(::GetProcAddress(m, "cdal_set_crash_context")));
            if (fn) cached.store(fn, std::memory_order_release);
        }
    }
    if (fn) fn(context);
#else
    (void)context;
#endif
}

class ScopedCrashContext {
public:
    explicit ScopedCrashContext(const char* context) noexcept : prev_(detail::crash_context_slot()) {
        set_crash_context(context);
    }
    ~ScopedCrashContext() { set_crash_context(prev_); }
    ScopedCrashContext(const ScopedCrashContext&) = delete;
    ScopedCrashContext& operator=(const ScopedCrashContext&) = delete;

private:
    const char* prev_ = nullptr;
};

}  // namespace cdal
