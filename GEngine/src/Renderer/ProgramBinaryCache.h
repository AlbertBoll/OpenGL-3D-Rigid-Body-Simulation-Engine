#pragma once

#include "SceneShaderInterface.h"
#include "../Assets/ShaderBackend.h"
#include <array>
#include <bcrypt.h>
#include <filesystem>
#include <format>
#include <fstream>

namespace GEngine::SceneShaders
{
    using Digest = std::array<unsigned char, 32>;
    inline Digest Sha256(std::string_view text)
    {
        Digest digest{};
        if (text.size() > ULONG_MAX || BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
            reinterpret_cast<PUCHAR>(const_cast<char*>(text.data())), static_cast<ULONG>(text.size()),
            digest.data(), static_cast<ULONG>(digest.size())) < 0)
            throw std::runtime_error("Shader SHA-256 unavailable");
        return digest;
    }

    inline std::string Hex(const Digest& digest)
    {
        constexpr char alphabet[] = "0123456789abcdef";
        std::string result;
        result.reserve(64);
        for (const auto byte : digest)
        {
            result += alphabet[byte >> 4];
            result += alphabet[byte & 15];
        }
        return result;
    }

    inline void Field(std::string& dst, std::string_view value)
    {
        dst += std::to_string(value.size());
        dst += ':';
        dst += value;
    }

    inline Digest LayoutHash(const Interface& layout)
    {
        std::string exact;
        for (const auto& [key, values] : layout)
        {
            Field(exact, std::to_string(key.first));
            Field(exact, key.second);
            Field(exact, {reinterpret_cast<const char*>(values.data()), values.size() * sizeof(GLint)});
        }
        return Sha256(exact);
    }

    struct Binary
    {
        static constexpr unsigned MaxBytes = 8u << 20;
        GLuint format{};
        Digest layout{};
        std::vector<std::byte> bytes;
    };

    struct Driver
    {
        std::vector<GLint> formats;
        Digest identity{};

        static Driver Current()
        {
            Driver result;
            std::string exact;
            for (GLenum label : {GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION})
            {
                const auto* value = glGetString(label);
                if (!value) throw std::runtime_error("Cannot identify shader driver");
                Field(exact, reinterpret_cast<const char*>(value));
            }
            for (GLenum key : {GL_CONTEXT_PROFILE_MASK, GL_CONTEXT_FLAGS})
            {
                GLint value{};
                glGetIntegerv(key, &value);
                Field(exact, std::to_string(value));
            }
            GLint count{};
            glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &count);
            if (count > 0 && count <= 64 && glGetProgramBinary && glProgramBinary)
            {
                result.formats.resize(count);
                glGetIntegerv(GL_PROGRAM_BINARY_FORMATS, result.formats.data());
                std::ranges::sort(result.formats);
                for (auto format : result.formats) Field(exact, std::to_string(format));
            }
            result.identity = Sha256(exact);
            return result;
        }
        bool Supports(GLuint format) const { return std::ranges::binary_search(formats, GLint(format)); }
    };

    inline Binary Extract(const Asset::Shader& shader, const Interface& layout)
    {
        Binary out;
        const auto name = Asset::ShaderBackendAccess::Program(shader);
        GLint size{};
        glGetProgramiv(name, GL_PROGRAM_BINARY_LENGTH, &size);
        if (size < 1 || unsigned(size) > Binary::MaxBytes) return out;
        out.bytes.resize(size);
        GLsizei written{};
        glGetProgramBinary(name, size, &written, &out.format, out.bytes.data());
        if (written < 1 || written > size) return {};
        out.bytes.resize(written);
        out.layout = LayoutHash(layout);
        return out;
    }

    // Private per-user cache. The filename is not trusted. Bind the entire
    // payload, format, linked layout and exact request to the stored digest.
    class ProgramBinaryCache
    {
        struct Header
        {
            Digest key, layout, checksum;
            std::uint32_t format{}, length{};
        };
        static_assert(sizeof(Header) == 104);
        static constexpr size_t MaxEntries = 256;
        static constexpr std::uintmax_t Limit = 128u << 20;
        std::filesystem::path directory;

        static Digest Checksum(const Digest& key, const Binary& binary)
        {
            std::string bytes = Hex(key) + Hex(binary.layout);
            Field(bytes, std::to_string(binary.format));
            Field(bytes, {reinterpret_cast<const char*>(binary.bytes.data()), binary.bytes.size()});
            return Sha256(bytes);
        }
        std::filesystem::path Path(const Digest& key) const { return directory / (Hex(key) + ".gegl"); }

        bool Reserve(const std::filesystem::path& target, size_t bytes) const
        {
            namespace fs = std::filesystem;
            std::vector<std::pair<fs::file_time_type, fs::path>> files;
            std::uintmax_t total = bytes;
            for (const auto& entry : fs::directory_iterator(directory))
            {
                const auto& file = entry.path();
                if (file.extension() != ".gegl" || file == target || entry.is_symlink() || !entry.is_regular_file()) continue;
                const auto name = file.stem().native();
                if (name.size() != 64 || name.find_first_not_of(L"0123456789abcdef") != name.npos) continue;
                total += entry.file_size();
                files.emplace_back(entry.last_write_time(), file);
            }
            std::ranges::sort(files);
            size_t left = files.size();
            for (const auto& [stamp, path] : files)
            {
                if (total <= Limit && left < MaxEntries) break;
                const auto size = fs::file_size(path);
                if (!fs::remove(path)) return false;
                total -= size;
                --left;
            }
            return total <= Limit && left < MaxEntries;
        }

    public:
        Driver driver;
        explicit ProgramBinaryCache(const std::filesystem::path& root)
            : directory(root / "v1"), driver(Driver::Current()) {}

        Digest Key(const Asset::ShaderVariantSource& program, std::string_view dependencies) const
        {
            std::string bytes = "GEngine/GL-binary/1/generator/2/interface/3;";
            Field(bytes, Hex(driver.identity));
            Field(bytes, dependencies);
            Field(bytes, std::to_string(program.key.value));
            Field(bytes, program.identity);
            // Custom material identity is authored, before the packed adapter.
            for (const auto& stage : program.stages)
            {
                Field(bytes, std::to_string(int(stage.type)));
                Field(bytes, stage.source);
            }
            return Sha256(bytes);
        }

        std::optional<Binary> Read(const Digest& key) const noexcept try
        {
            if (driver.formats.empty()) return {};
            const auto path = Path(key);
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            if (!input) return {};
            const auto size = static_cast<std::streamoff>(input.tellg());
            Header header{};
            if (!input.seekg(0).read(reinterpret_cast<char*>(&header), sizeof(header)) ||
                key != header.key || !driver.Supports(header.format) || !header.length ||
                header.length > Binary::MaxBytes || size != std::streamoff(sizeof(header) + header.length)) return {};
            Binary binary{header.format, header.layout};
            binary.bytes.resize(header.length);
            if (!input.read(reinterpret_cast<char*>(binary.bytes.data()), header.length) ||
                Checksum(key, binary) != header.checksum) return {};
            return binary;
        }
        catch (...) { return {}; }

        bool Write(const Digest& key, const Binary& binary) const noexcept try
        {
            namespace fs = std::filesystem;
            if (binary.bytes.empty() || binary.bytes.size() > Binary::MaxBytes || !driver.Supports(binary.format)) return false;
            fs::create_directories(directory);
            struct Writer
            {
                HANDLE file;
                ~Writer() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
            } lock{CreateFileW((directory / L"writer.lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, 0, nullptr)};
            if (lock.file == INVALID_HANDLE_VALUE) return false;
            const auto path = Path(key);
            const auto pending = directory / L"program.pending";
            Header header{key, binary.layout, Checksum(key, binary), binary.format, std::uint32_t(binary.bytes.size())};
            if (!Reserve(path, sizeof(header) + header.length)) return false;
            // The lock serializes writers. CREATE_NEW never follows an existing
            // temporary link, and a partial file is never a lookup candidate.
            DeleteFileW(pending.c_str());
            DWORD count{};
            Writer stream{CreateFileW(pending.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr)};
            if (stream.file == INVALID_HANDLE_VALUE) return false;
            const bool ok = WriteFile(stream.file, &header, sizeof(header), &count, nullptr) && count == sizeof(header) &&
                WriteFile(stream.file, binary.bytes.data(), header.length, &count, nullptr) && count == header.length;
            CloseHandle(std::exchange(stream.file, INVALID_HANDLE_VALUE));
            if (ok && MoveFileExW(pending.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
            DeleteFileW(pending.c_str());
            return false;
        }
        catch (...) { return false; }
    };
}
