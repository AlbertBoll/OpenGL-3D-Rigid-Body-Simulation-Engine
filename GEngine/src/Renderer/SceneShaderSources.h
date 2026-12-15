#pragma once

#include "Core/RuntimeAssets.h"
#include "Core/Utf8Path.h"
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GEngine::SceneShaders
{
    namespace fs = std::filesystem;
    inline constexpr auto SkyVertex = "skybox_environment.vert";
    inline constexpr auto SkyFragment = "skybox_environment.frag";
    inline constexpr auto Surface = "pbr_cascade_shadow.frag";
    inline constexpr auto Helper = "basic.frag";
    inline constexpr auto Point = "point_light_sphere_visual.frag";

    struct Stage
    {
        std::string text, error, fingerprint;
        std::vector<std::string> files;

        bool operator==(const Stage&) const = default;
        std::string FileMap() const
        {
            std::string result;
            for (size_t i = 0; i < files.size(); ++i)
                result += std::format("  {} = {}\n", i, files[i]);
            return result;
        }
    };

    // Keep a single immutable read of each file across all roots in a scan.
    // Compare bytes, including for atomic replacements with preserved timestamps.
    struct Sources
    {
        static constexpr size_t MaxBytes = 512 * 1024;
        fs::path directory;
        std::map<std::string, Stage> stages;
        std::map<std::string, std::string> files;

        static std::string Read(const fs::path& root, const std::string& name)
        {
            auto path = PathFromUtf8(name);
            if (path.has_root_path() || name.find(':') != std::string::npos)
                throw std::runtime_error("Use a relative shader path: " + name);
            const auto full = fs::canonical(root / path);
            const auto relative = full.lexically_relative(root);
            if (relative.empty() || *relative.begin() == ".." || !fs::is_regular_file(full))
                throw std::runtime_error("Expected a file inside Shaders: " + name);
            std::ifstream in(full, std::ios::binary | std::ios::ate);
            const auto bytes = static_cast<std::streamoff>(in.tellg());
            if (bytes < 0 || bytes > MaxBytes)
                throw std::runtime_error("Cannot open shader or exceeds 512 KiB: " + name);
            std::string text(static_cast<size_t>(bytes), '\0');
            if (!in.seekg(0).read(text.data(), bytes) || in.peek() != EOF || text.find('\0') != std::string::npos)
                throw std::runtime_error("Unreadable, changing or binary shader: " + name);
            return text;
        }

        bool MatchesDisk() const try
        {
            for (const auto& [name, text] : files)
                if (Read(directory, name) != text) return false;
            return true;
        }
        catch (const std::runtime_error&) { return false; }

        void Load(const std::string& name)
        {
            auto& stage = stages[name];
            std::set<std::string> stack;
            try
            {
                Expand(name, stage, stack);
                if (!stage.text.starts_with("#version ") || stage.text.find('\n') == std::string::npos)
                    throw std::runtime_error("Expected a #version line at the start of " + name);
            }
            catch (const std::exception& e)
            {
                stage.error = name + ": " + e.what();
            }
        }

    private:
        // This is a textual include pass. Leave macros and conditional expressions
        // to GLSL, and ignore apparent directives inside comments.
        static std::string Directive(std::string_view line, bool& comment)
        {
            std::string result;
            while (!line.empty())
            {
                if (comment)
                {
                    const auto end = line.find("*/");
                    if (end == line.npos) break;
                    line.remove_prefix(end + 2);
                    comment = false;
                }
                else
                {
                    const auto pos = line.find('/');
                    const auto part = line.substr(0, pos);
                    if (!part.empty() && (result.size() || part.find_first_not_of(" \t\r") != part.npos))
                        result += part;
                    if (pos == line.npos || line.substr(pos).starts_with("//")) break;
                    comment = line.substr(pos).starts_with("/*");
                    result += comment ? ' ' : '/';
                    line.remove_prefix(pos + (comment ? 2 : 1));
                }
            }
            return result;
        }

        void Expand(const std::string& name, Stage& stage, std::set<std::string>& stack)
        {
            if (stack.size() >= 16 || !stack.insert(name).second)
                throw std::runtime_error("Cyclic or too deeply nested include: " + name);
            if (stage.files.size() >= 64)
                throw std::runtime_error("More than 64 source segments in " + name);
            const auto id = stage.files.size();
            stage.files.push_back(name);
            if (!files.contains(name)) files.emplace(name, Read(directory, name));
            std::string_view rest = files.at(name);
            if (rest.starts_with("\xef\xbb\xbf")) rest.remove_prefix(3);
            if (rest.find("include") == rest.npos)
                stage.text += rest;
            else
            {
                bool comment = false;
                size_t number = 0;
                while (!rest.empty())
                {
                    ++number;
                    const auto newline = rest.find('\n');
                    const auto line = rest.substr(0, newline);
                    rest.remove_prefix(newline == rest.npos ? rest.size() : newline + 1);
                    const auto code = Directive(line, comment);
                    std::string_view token(code);
                    const auto trim = [&] { token.remove_prefix((std::min)(token.size(), token.find_first_not_of(" \t\r"))); };
                    trim();
                    if (token.starts_with('#'))
                    {
                        token.remove_prefix(1);
                        trim();
                        if (token.starts_with("include"))
                        {
                            token.remove_prefix(7);
                            trim();
                            const auto end = token.find('"', 1);
                            if (!token.starts_with('"') || end == token.npos || end < 2 ||
                                token.find_first_not_of(" \t\r", end + 1) != token.npos || comment)
                                throw std::runtime_error(std::format("{}:{}: expected #include \"file.glsl\"", name, number));
                            const auto path = (PathFromUtf8(name).parent_path() / PathFromUtf8(token.substr(1, end - 1))).lexically_normal();
                            const auto next = path.generic_u8string();
                            stage.text += std::format("#line 1 {}\n", stage.files.size());
                            Expand(std::string(next.begin(), next.end()), stage, stack);
                            stage.text += std::format("\n#line {} {}\n", number + 1, id);
                            continue;
                        }
                    }
                    stage.text += line;
                    if (newline != line.npos) stage.text += '\n';
                }
            }
            if (stage.text.size() > MaxBytes)
                throw std::runtime_error("Expanded shader exceeds 512 KiB: " + name);
            stack.erase(name);
        }
    };
}
