// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "cosave_io.hpp"
#include <bsx/bsx.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace bsx::cosave {
namespace fs = std::filesystem;
namespace {
constexpr std::uint64_t file_limit = 128u * 1024u * 1024u;
constexpr const char* filenames[]{"lobby.save", "save.save"}; // sorted, framed
void check(bool ok, const char* why) { if (!ok) throw std::runtime_error(why); }
struct Hash {
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE hash{};
    Hash() {
        check(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0, "SHA-256 provider");
        if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) < 0) {
            BCryptCloseAlgorithmProvider(algorithm, 0); throw std::runtime_error("SHA-256 state");
        }
    }
    ~Hash() { BCryptDestroyHash(hash); BCryptCloseAlgorithmProvider(algorithm, 0); }
    void add(const void* bytes, std::size_t size) {
        check(size <= UINT32_MAX && BCryptHashData(hash, (PUCHAR)bytes, static_cast<ULONG>(size), 0) >= 0, "SHA-256 update");
    }
    void number(std::uint64_t value) {
        std::uint8_t bytes[8];
        for (unsigned i = 0; i < 8; ++i) bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
        add(bytes, sizeof bytes);
    }
    void text(const std::string& value) { number(value.size()); add(value.data(), value.size()); }
    Digest finish() { Digest d{}; check(BCryptFinishHash(hash, d.data(), 32, 0) >= 0, "SHA-256 finish"); return d; }
};
bool wine_runtime() {
    static const bool value = [] {
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        return ntdll && GetProcAddress(ntdll, "wine_get_version") != nullptr;
    }();
    return value;
}
bool wine_host_mount_ancestor(HANDLE h, const BY_HANDLE_FILE_INFORMATION& i) {
    if (!wine_runtime() || !(i.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    FILE_ATTRIBUTE_TAG_INFO tag{};
    return GetFileInformationByHandleEx(h, FileAttributeTagInfo, &tag, sizeof(tag)) &&
           (tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
           tag.ReparseTag == IO_REPARSE_TAG_MOUNT_POINT;
}
void check_path_component(const fs::path& part, bool allow_missing, bool allow_wine_mount_ancestor) {
    const auto attr = GetFileAttributesW(part.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        const DWORD err = GetLastError();
        if (allow_missing && (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)) return;
        throw std::runtime_error("co-save path inaccessible");
    }
    HANDLE h = CreateFileW(part.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (allow_missing && (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)) return;
        throw std::runtime_error("co-save path inaccessible");
    }
    BY_HANDLE_FILE_INFORMATION info{};
    const bool got_info = GetFileInformationByHandle(h, &info) != 0;
    const bool allowed_mount = got_info && allow_wine_mount_ancestor &&
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
        wine_host_mount_ancestor(h, info);
    CloseHandle(h);
    check(got_info, "co-save path inaccessible");
    const bool reparse = ((info.dwFileAttributes | attr) & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    check(!reparse || allowed_mount, "co-save reparse path refused");
}
void safe_path(const fs::path& path, const fs::path& strict_from) {
    // Refuse junctions/symlinks along the complete path, including BSX/cosave itself.
    // Under Wine/Proton only, Wine's drive root and Linux host mount points
    // (IO_REPARSE_TAG_MOUNT_POINT) strictly above strict_from are accepted.
    const fs::path abs = fs::absolute(path);
    const fs::path strict_abs = fs::absolute(strict_from);
    std::vector<fs::path> components, strict_components;
    for (const auto& c : abs.relative_path()) {
        if (c.empty() || c == L".") continue;
        components.push_back(c);
    }
    for (const auto& c : strict_abs.relative_path()) {
        if (c.empty() || c == L".") continue;
        strict_components.push_back(c);
    }
    bool under_strict = (abs.root_path() == strict_abs.root_path()) &&
                        (components.size() >= strict_components.size());
    for (std::size_t i = 0; under_strict && i < strict_components.size(); ++i) {
        if (components[i] != strict_components[i]) under_strict = false;
    }
    const std::size_t strict_depth = under_strict ? strict_components.size() : 0;
    fs::path part = abs.root_path();
    if (!part.empty()) {
        check_path_component(part, false, strict_depth > 0);
    }
    for (std::size_t i = 0; i < components.size(); ++i) {
        part /= components[i];
        check_path_component(part, true, i + 1 < strict_depth);
    }
}
bool safe_name(const std::string& name) {
    return !name.empty() && name.size() <= 180 && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}
Bytes envelope(const Target& t, const std::string& owner, const Digest& fp, const Bytes& blob) {
    check(blob.size() <= BSX_COSAVE_MAX_BYTES, "co-save blob limit");
    const std::string identity = t.key() + "/" + owner;
    Bytes out{'B','S','X','C','S','0','0','1'};
    out.insert(out.end(), fp.begin(), fp.end());
    const auto u32 = [&](std::uint32_t n) { for (unsigned i=0;i<4;++i) out.push_back(static_cast<std::uint8_t>(n >> (i*8))); };
    u32(static_cast<std::uint32_t>(identity.size())); u32(static_cast<std::uint32_t>(blob.size()));
    out.insert(out.end(), identity.begin(), identity.end());
    out.insert(out.end(), blob.begin(), blob.end());
    const auto sum = digest(out); out.insert(out.end(), sum.begin(), sum.end());
    return out;
}
Loaded decode(const fs::path& file, const fs::path& strict_root, const Target& t, const std::string& owner, const Digest& fp) {
    safe_path(file, strict_root);
    std::error_code ec;
    const auto length = fs::file_size(file, ec);
    if (ec) return {BSX_COSAVE_MISSING, {}};
    if (length < 80 || length > BSX_COSAVE_MAX_BYTES + 512) return {BSX_COSAVE_MISMATCH, {}};
    std::ifstream input(file, std::ios::binary);
    Bytes bytes(static_cast<std::size_t>(length));
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || input.peek() != EOF)
        return {BSX_COSAVE_MISMATCH, {}};
    Digest stored{}; std::copy(bytes.end()-32, bytes.end(), stored.begin()); bytes.resize(bytes.size()-32);
    if (digest(bytes) != stored || std::memcmp(bytes.data(), "BSXCS001", 8) ||
        !std::equal(fp.begin(), fp.end(), bytes.begin()+8)) return {BSX_COSAVE_MISMATCH, {}};
    const auto u32 = [&](unsigned offset) {
        std::uint32_t n=0; for(unsigned i=0;i<4;++i) n |= std::uint32_t(bytes[offset+i]) << (8*i); return n;
    };
    const auto names = u32(40), size = u32(44);
    const auto identity = t.key() + "/" + owner;
    if (names != identity.size() || size > BSX_COSAVE_MAX_BYTES || 48ull+names+size != bytes.size() ||
        std::memcmp(bytes.data()+48, identity.data(), names)) return {BSX_COSAVE_MISMATCH, {}};
    return {BSX_COSAVE_PRESENT, Bytes(bytes.begin()+48+names, bytes.end())};
}
}
bool valid_slot(std::uint32_t n) { return n <= 3 || (n >= 100 && n <= 108) || (n >= 200 && n <= 207); }
bool target_from_path(const fs::path& path, Target& out) {
    if (!path.is_absolute() || path != path.lexically_normal()) return false;
    const auto name = path.filename().u8string(), account = path.parent_path().filename().u8string();
    if (path.parent_path().parent_path().filename() != L"save" || account.empty() || account.size() > 20 ||
        !std::all_of(account.begin(), account.end(), [](auto c) { return c >= '0' && c <= '9'; })) return false;
    if (name.size() < 5 || name.substr(0,4) != "slot") return false;
    std::uint32_t slot=0;
    for (std::size_t i=4;i<name.size();++i) {
        if(name[i]<'0'||name[i]>'9'||slot>1000) return false;
        slot = slot*10 + name[i]-'0';
    }
    if (!valid_slot(slot) || name != "slot"+std::to_string(slot)) return false;
    out = {account, slot, path}; return true;
}
std::shared_ptr<Pair> Pair::open(const Target& t) {
    auto result = std::shared_ptr<Pair>(new Pair);
    safe_path(t.directory, t.directory);
    for (unsigned i=0;i<2;++i) {
        const auto path = t.directory / filenames[i]; safe_path(path, t.directory);
        auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        check(handle != INVALID_HANDLE_VALUE, "native save pair unavailable or busy");
        result->files_[i] = handle;
        BY_HANDLE_FILE_INFORMATION info{};
        check(GetFileInformationByHandle(handle, &info) && !(info.dwFileAttributes &
            (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) && !info.nFileSizeHigh &&
            info.nFileSizeLow >= 128 && info.nFileSizeLow <= file_limit, "native save file bounds/type");
        result->identities_[i]={info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow,
            info.nFileSizeLow,info.ftLastWriteTime.dwHighDateTime,info.ftLastWriteTime.dwLowDateTime};
    }
    check(result->stable(t), "native save pair changed while opening");
    return result;
}
Pair::~Pair() { for (auto h : files_) if(h) CloseHandle(h); }
bool Pair::stable(const Target& t) const {
    for(unsigned i=0;i<2;++i) {
        const auto& id=identities_[i];
        const auto matches=[&](HANDLE h) {
            BY_HANDLE_FILE_INFORMATION info{};
            return GetFileInformationByHandle(h,&info) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) &&
                info.dwVolumeSerialNumber==id.volume && info.nFileIndexHigh==id.high && info.nFileIndexLow==id.low &&
                !info.nFileSizeHigh && info.nFileSizeLow==id.size && info.ftLastWriteTime.dwHighDateTime==id.time_high &&
                info.ftLastWriteTime.dwLowDateTime==id.time_low;
        };
        if(!matches(files_[i])) return false;
        const auto path=t.directory/filenames[i];
        const auto current=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(current==INVALID_HANDLE_VALUE) return false;
        const bool ok=matches(current);CloseHandle(current);if(!ok) return false;
    }
    return true;
}
Digest Pair::fingerprint(const Target& t) {
    check(stable(t), "native save pair replaced before fingerprint");
    Hash hash; hash.text("BSX.CoSave/native-pair/1"); hash.text(t.account); hash.number(t.slot);
    std::array<std::uint8_t, 65536> buffer{};
    for (unsigned i=0;i<2;++i) {
        LARGE_INTEGER length{}, zero{};
        check(GetFileSizeEx(files_[i], &length) && length.QuadPart >= 128 &&
            length.QuadPart <= static_cast<LONGLONG>(file_limit) && SetFilePointerEx(files_[i], zero, nullptr, FILE_BEGIN), "native save size/seek");
        hash.text(filenames[i]); hash.number(length.QuadPart);
        std::uint64_t left=length.QuadPart;
        bool first=true;
        while(left) {
            DWORD read=0, count=static_cast<DWORD>((std::min<std::uint64_t>)(left, buffer.size()));
            check(ReadFile(files_[i], buffer.data(), count, &read, nullptr) && read==count, "native save short read");
            if(first) {
                check(!std::memcmp(buffer.data(), "SAVE", 4) && buffer[6]==128 && buffer[7]==0, "native save header");
                first=false;
            }
            hash.add(buffer.data(), read); left-=read;
        }
    }
    check(stable(t), "native save pair changed during fingerprint");
    return hash.finish();
}
Digest digest(const Bytes& bytes) { Hash hash; hash.add(bytes.data(),bytes.size()); return hash.finish(); }
fs::path Store::directory(const Target& t, bool create) {
    check(!t.account.empty() && t.account.size() <= 20 && std::all_of(t.account.begin(),t.account.end(),
        [](char c) { return c>='0'&&c<='9'; }) && valid_slot(t.slot), "co-save target refused");
    const auto dir = root_ / t.account / ("slot" + std::to_string(t.slot));
    safe_path(dir, root_);
    if (create) fs::create_directories(dir);
    safe_path(dir, root_); return dir;
}
fs::path Store::write_temp(const Target& t, const std::string& owner, const Digest& fp, const Bytes& blob) {
    check(safe_name(owner), "co-save owner refused");
    const auto path = directory(t,true) / (owner+".bin.tmp"); safe_path(path, root_);
    const auto bytes=envelope(t,owner,fp,blob);
    HANDLE h=CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    check(h!=INVALID_HANDLE_VALUE, "co-save temporary open");
    DWORD count=0;
    const bool ok=WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&count,nullptr) && count==bytes.size() && FlushFileBuffers(h);
    const bool closed=CloseHandle(h)!=0;
    check(ok && closed, "co-save write/flush/close failed"); return path;
}
void Store::commit(const fs::path& temporary) {
    auto final=temporary; final.replace_extension(); // owner.bin.tmp -> owner.bin
    const auto backup=fs::path(final.wstring()+L".prev");
    safe_path(temporary, root_); safe_path(final, root_); safe_path(backup, root_);
    if (fs::exists(final)) {
        check(ReplaceFileW(final.c_str(),temporary.c_str(),backup.c_str(),0,nullptr,nullptr)!=0, "co-save replace failed; previous generation retained");
    } else check(MoveFileExW(temporary.c_str(),final.c_str(),MOVEFILE_WRITE_THROUGH)!=0, "co-save publish failed");
}
Loaded Store::load(const Target& t, const std::string& owner, const Digest& fp) {
    check(safe_name(owner), "co-save owner refused");
    const auto file=directory(t,false)/(owner+".bin");
    auto result=decode(file,root_,t,owner,fp);
    if(result.status==BSX_COSAVE_PRESENT) return result;
    auto previous=decode(fs::path(file.wstring()+L".prev"),root_,t,owner,fp);
    if(previous.status==BSX_COSAVE_PRESENT) return previous;
    return {static_cast<std::uint32_t>(result.status==BSX_COSAVE_MISMATCH || previous.status==BSX_COSAVE_MISMATCH ? BSX_COSAVE_MISMATCH : BSX_COSAVE_MISSING),{}};
}
void Store::erase(const Target& t) {
    const auto dir=directory(t,false);
    if(!fs::exists(dir)) return;
    // Flat owner files only. Never traverse a child directory/reparse point.
    for(const auto& file:fs::directory_iterator(dir)) {
        safe_path(file.path(), root_); check(file.is_regular_file(), "co-save deletion refused unexpected directory");
    }
    for(const auto& file:fs::directory_iterator(dir)) fs::remove(file.path());
    fs::remove(dir);
}
}
