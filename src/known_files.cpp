// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "known_files.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <bcrypt.h>

#ifndef KNOWN_SETTLED_MS
#define KNOWN_SETTLED_MS 2000 // a file changed this short a time before it was read could change again within the same tick
#endif

namespace known {
namespace fs = std::filesystem;
namespace {
constexpr int64_t kSettled = KNOWN_SETTLED_MS * 10000ll;           // Windows counts in 100 ns
constexpr int64_t kReadAll = 7 * 24 * 3600 * 10000000ll;           // so long a list is used, then everything is read again
constexpr size_t kMostRows = 200000;
constexpr char kMark[16] = "dt-known-files";
int64_t clockShift = 0;                                            // only the test moves the clock

struct Who {
    uint64_t volume = 0, file = 0;
    int64_t size = 0, written = 0, changed = 0;
    bool operator==(const Who&) const = default;
};
struct Row { Who who; uint8_t hash[32]; };
struct Head { char mark[16]; uint8_t digest[32]; uint8_t version[32]; int64_t readAll; uint64_t rows; };
static_assert(sizeof(Row) == 72 && sizeof(Head) == 96);            // no gaps: they are written as they are
constexpr size_t kDigestFrom = offsetof(Head, version);            // the digest is of everything behind it

struct File { fs::path path; Row row{}; std::string hash; bool known = false, keep = false; };
using List = std::unordered_map<uint64_t, Row>;
std::unordered_map<std::wstring, std::string> g_ready;

int64_t clockNow() {
    FILETIME t;
    GetSystemTimePreciseAsFileTime(&t);
    return (int64_t)((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) + clockShift;
}
bool digest(const void* data, size_t size, uint8_t (&out)[32]) {
    return BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data, (ULONG)size, out, sizeof out) == 0;
}
bool who(const fs::path& p, Who& w) {                              // false: this file is read at every start
    HANDLE raw = CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                             OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw == INVALID_HANDLE_VALUE) return false;
    const std::unique_ptr<void, decltype(&CloseHandle)> h(raw, &CloseHandle);
    BY_HANDLE_FILE_INFORMATION i{};
    FILE_BASIC_INFO b{};
    if (!GetFileInformationByHandle(h.get(), &i) || !GetFileInformationByHandleEx(h.get(), FileBasicInfo, &b, sizeof b) ||
        i.nNumberOfLinks != 1 || b.ChangeTime.QuadPart <= 0 ||
        (i.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    w.volume = i.dwVolumeSerialNumber;
    w.file = (uint64_t)i.nFileIndexHigh << 32 | i.nFileIndexLow;
    w.size = (int64_t)((uint64_t)i.nFileSizeHigh << 32 | i.nFileSizeLow);
    w.written = b.LastWriteTime.QuadPart;
    w.changed = b.ChangeTime.QuadPart;
    return true;
}
std::string hex(const uint8_t (&h)[32]) {
    std::string s;
    for (auto c : h) { s += "0123456789abcdef"[c >> 4]; s += "0123456789abcdef"[c & 15]; }
    return s;
}
bool unhex(const std::string& s, uint8_t (&h)[32]) {
    if (s.size() != 64) return false;
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i < 32; i++) {
        const int a = digit(s[2 * i]), b = digit(s[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        h[i] = (uint8_t)(a << 4 | b);
    }
    return true;
}

// The rows of the last start; none when anything about the list is odd. readAll: when everything was last read.
List readList(const Settings& s, int64_t now, int64_t& readAll) {
    std::error_code ec;
    const auto size = fs::file_size(s.list, ec);
    if (ec || size < sizeof(Head) || size > sizeof(Head) + kMostRows * sizeof(Row)) return {};
    std::string all((size_t)size, '\0');
    std::ifstream in(s.list, std::ios::binary);
    if (!in.read(all.data(), (std::streamsize)size)) return {};
    Head head, want{};
    std::memcpy(&head, all.data(), sizeof head);
    if (std::memcmp(head.mark, kMark, sizeof kMark) || head.rows != (size - sizeof head) / sizeof(Row) ||
        (size - sizeof head) % sizeof(Row) || !digest(all.data() + kDigestFrom, all.size() - kDigestFrom, want.digest) ||
        std::memcmp(head.digest, want.digest, sizeof want.digest) || !digest(s.version.data(), s.version.size(), want.version) ||
        std::memcmp(head.version, want.version, sizeof want.version) || head.readAll <= 0 || head.readAll > now || now - head.readAll > kReadAll) return {};
    List list;
    for (size_t i = 0; i < head.rows; i++) {
        Row row;
        std::memcpy(&row, all.data() + sizeof head + i * sizeof row, sizeof row);
        list[row.who.file] = row;
    }
    readAll = head.readAll;
    return list;
}
bool writeList(const Settings& s, const std::vector<File>& files, int64_t readAll) {
    std::string all(sizeof(Head), '\0');
    for (auto& f : files) if (f.keep) all.append((const char*)&f.row, sizeof f.row);
    Head head{};
    std::memcpy(head.mark, kMark, sizeof kMark);
    head.readAll = readAll;
    head.rows = (all.size() - sizeof head) / sizeof(Row);
    if (head.rows > kMostRows || !digest(s.version.data(), s.version.size(), head.version)) return false;
    std::memcpy(all.data(), &head, sizeof head);
    if (!digest(all.data() + kDigestFrom, all.size() - kDigestFrom, head.digest)) return false;
    std::memcpy(all.data(), &head, sizeof head);
    fs::path half = s.list;
    half += L"." + std::to_wstring(GetCurrentProcessId()) + L".half";
    std::ofstream out(half, std::ios::binary | std::ios::trunc);
    out.write(all.data(), (std::streamsize)all.size());
    out.close();
    if (out && MoveFileExW(half.c_str(), s.list.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(half.c_str());
    return false;
}

void look(File& f, const List& list, bool keep) {
    Who before;                                                    // asked for first: a change while it is read makes another one
    const bool sure = keep && who(f.path, before);
    if (sure) {
        auto it = list.find(before.file);
        if (it != list.end() && it->second.who == before) {
            f.row = it->second;
            f.hash = hex(f.row.hash);
            f.known = f.keep = true;
            return;
        }
    }
    const int64_t began = clockNow();
    f.hash = mods::Sha256File(f.path);
    if (sure && began - before.changed >= kSettled && unhex(f.hash, f.row.hash)) {
        f.row.who = before;
        f.keep = true;
    }
}
}  // namespace

void Ahead(const Settings& s, const std::vector<fs::path>& folders, mods::LogFn log) {
    const auto began = GetTickCount64();
    g_ready.clear();
    std::vector<File> files;
    for (auto& d : folders) {
        std::error_code ec, e2;
        for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(e2)) files.push_back({ it->path() });
    }
    const int64_t now = clockNow();
    int64_t readAll = now;
    const List list = s.keep ? readList(s, now, readAll) : List();
    std::atomic<size_t> next{ 0 };
    auto work = [&] {
        for (size_t i; (i = next++) < files.size();) {
            try { look(files[i], list, s.keep); }
            catch (...) { files[i].hash.clear(); files[i].keep = false; }   // the one who asks for it reads it himself
        }
    };
    {
        std::vector<std::jthread> others;                                     // each is waited for at the end of this block
        try { for (int i = 1; i < s.threads && i < (int)files.size(); i++) others.emplace_back(work); }
        catch (const std::exception&) {}                                      // fewer at once, then
        work();
    }
    size_t knew = 0, added = 0;
    for (auto& f : files) {
        knew += f.known;
        added += f.keep && !f.known;
        if (!f.hash.empty()) g_ready[f.path.wstring()] = f.hash;
    }
    const bool wrote = !added || writeList(s, files, readAll);
    if (log && !files.empty())
        log("official: %zu files checked in %llu ms (%zu known from the last start, %zu read)%s", files.size(),
            (unsigned long long)(GetTickCount64() - began), knew, files.size() - knew,
            wrote ? "" : "; the list for the next start could not be written");
}

std::string Sha256(const fs::path& file) {
    auto it = g_ready.find(file.wstring());
    if (it == g_ready.end()) return mods::Sha256File(file);
    auto hash = std::move(it->second);
    g_ready.erase(it);
    return hash;
}
}  // namespace known
