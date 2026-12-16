#pragma once

#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <span>
#include <string>
#include <vector>
#pragma comment(lib, "bcrypt.lib")

// Common local file policy for disposable worker products. The individual
// producers own their schemas, admission checks and versioned key inputs.
namespace GEngine::LocalDerivedData
{
    namespace fs = std::filesystem;
    using Digest = std::array<unsigned char, 32>;

    inline std::string Hex(const Digest& bytes)
    {
        static constexpr char alphabet[] = "0123456789abcdef";
        std::string s;
        s.reserve(64);
        for (auto b : bytes) { s += alphabet[b >> 4]; s += alphabet[b & 15]; }
        return s;
    }

    inline bool Ordinary(const fs::path& path)
    {
        const auto a = GetFileAttributesW(path.c_str());
        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
    }

    struct WriterLock
    {
        HANDLE handle{};
        bool owned{};
        explicit WriterLock(const wchar_t* name) : handle(CreateMutexW(nullptr, FALSE, name)) {}
        WriterLock(const WriterLock&) = delete;
        // A busy cache can lose an optional fill, never a publication.
        bool Acquire(const auto& request)
        {
            if (!handle || request.Stopped()) return false;
            const auto result = WaitForSingleObject(handle, 250);
            owned = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
            return owned && !request.Stopped();
        }
        ~WriterLock()
        {
            if (owned) ReleaseMutex(handle);
            if (handle) CloseHandle(handle);
        }
    };

    struct Temporary
    {
        fs::path path;
        ~Temporary()
        {
            if (path.empty()) return;
            std::error_code ec;
            fs::remove(path, ec);
        }
        bool Install(const fs::path& destination)
        {
            if (!MoveFileExW(path.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
            path.clear(); // Never unlink the next writer's temporary file.
            return true;
        }
    };

    // Called under the producer's writer lock. Never traverse subdirectories,
    // evict open recovery pins or count undeleted files as reclaimed space.
    inline bool ReserveDisk(const fs::path& root, uint64_t worst, std::wstring_view suffix,
                            uint64_t limit, size_t maxEntries, uint64_t reserve)
    {
        struct Entry { fs::path path; fs::file_time_type time; uint64_t bytes; };
        std::vector<Entry> entries;
        uint64_t used{};
        if (worst > limit) return false;
        for (const auto& item : fs::directory_iterator(root))
        {
            const auto name = item.path().filename().wstring();
            if (name.size() != 64 + suffix.size() || !name.ends_with(suffix) ||
                name.find_first_not_of(L"0123456789abcdef") != 64 ||
                !Ordinary(item.path()) || !item.is_regular_file()) continue;
            const auto bytes = item.file_size();
            if (bytes > UINT64_MAX - used) return false;
            entries.push_back({item.path(), item.last_write_time(), bytes});
            used += bytes;
        }
        size_t count = entries.size();
        auto available = fs::space(root).available;
        const auto fits = [&] { return used <= limit - worst && count < maxEntries && available >= reserve + worst; };
        if (fits()) return true;
        std::ranges::sort(entries, {}, &Entry::time);
        for (const auto& e : entries)
        {
            std::error_code ec;
            if (fs::remove(e.path, ec))
            {
                used -= e.bytes;
                --count;
                if (available < reserve + worst) available = fs::space(root).available;
                if (fits()) return true;
            }
        }
        return false;
    }
}
