#pragma once

#include <glad/glad.h>
#include "Assets/Shaders/Shader.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace GEngine::SceneShaders
{
    // Keep exact GL types here. Several scene uniforms (including cube arrays)
    // have no equivalent in the public material-parameter type system.
    using Interface = std::map<std::pair<GLenum, std::string>, std::vector<GLint>>;

    inline std::string ResourceName(GLuint program, GLenum kind, GLuint index)
    {
        constexpr GLenum property = GL_NAME_LENGTH;
        GLint size{};
        glGetProgramResourceiv(program, kind, index, 1, &property, 1, nullptr, &size);
        if (size < 1) throw std::runtime_error("Missing program resource name");
        std::string name(size, '\0');
        GLsizei written{};
        glGetProgramResourceName(program, kind, index, size, &written, name.data());
        name.resize(written);
        return name;
    }

    inline bool HasTextureUnit(GLenum type)
    {
        // Core sampler and image type ranges, including integer, multisample
        // and array forms. Neither units nor image access are uniform locations.
        return (type >= GL_SAMPLER_1D && type <= GL_SAMPLER_2D_RECT_SHADOW) ||
               (type >= GL_SAMPLER_1D_ARRAY && type <= GL_SAMPLER_CUBE_SHADOW) ||
               (type >= GL_INT_SAMPLER_1D && type <= GL_UNSIGNED_INT_SAMPLER_BUFFER) ||
               (type >= GL_SAMPLER_CUBE_MAP_ARRAY && type <= GL_UNSIGNED_INT_SAMPLER_CUBE_MAP_ARRAY) ||
               (type >= GL_SAMPLER_2D_MULTISAMPLE && type <= GL_UNSIGNED_INT_SAMPLER_2D_MULTISAMPLE_ARRAY) ||
               (type >= GL_IMAGE_1D && type <= GL_UNSIGNED_INT_IMAGE_2D_MULTISAMPLE_ARRAY);
    }

    // Image format and readonly/writeonly are not queryable resource
    // properties. Keep the renderer's explicit declarations in the contract,
    // including the layout attached to the image rather than just its type.
    inline std::string ImageDeclaration(std::span<const Asset::OwnedShaderSource> stages, std::string name)
    {
        if (const auto bracket = name.find('['); bracket != name.npos) name.resize(bracket);
        std::string declaration;
        for (const auto& stage : stages)
        {
            std::string_view code = stage.source;
            std::string clause;
            bool found{};
            while (!code.empty())
            {
                if (code.starts_with("//") || code.starts_with('#'))
                {
                    const auto line = code.find('\n');
                    if (line == code.npos) break;
                    code.remove_prefix(line + 1);
                    continue;
                }
                if (code.starts_with("/*"))
                {
                    const auto end = code.find("*/", 2);
                    if (end == code.npos) break;
                    code.remove_prefix(end + 2);
                    continue;
                }
                const auto word = [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; };
                std::size_t length = 1;
                if (word(code[0]))
                    while (length < code.size() && word(code[length])) ++length;
                const auto token = code.substr(0, length);
                code.remove_prefix(length);
                if (token == ";" || token == "{" || token == "}")
                {
                    if (found && clause.find("uniform ") != clause.npos && clause.find("image") != clause.npos)
                        declaration += clause + ";";
                    clause.clear();
                    found = false;
                    continue;
                }
                if (std::isspace(static_cast<unsigned char>(token.front()))) continue;
                if (token == name) found = true;
                clause += token;
                clause += ' ';
            }
        }
        if (declaration.empty()) throw std::runtime_error("Expected explicit image declaration for " + name);
        return declaration;
    }

    inline Interface Inspect(GLuint program, std::span<const Asset::OwnedShaderSource> stages)
    {
        Interface result;
        const auto parameter = [&](GLenum property, unsigned count = 1) {
            auto& values = result[{property, "stage layout"}];
            values.resize(count);
            glGetProgramiv(program, property, values.data());
        };
        for (const auto& stage : stages)
        {
            if (stage.type == Asset::COMPUTE) parameter(GL_COMPUTE_WORK_GROUP_SIZE, 3);
            if (stage.type == Asset::GEOMETRY)
            {
                parameter(GL_GEOMETRY_INPUT_TYPE);
                parameter(GL_GEOMETRY_OUTPUT_TYPE);
                parameter(GL_GEOMETRY_VERTICES_OUT);
                parameter(GL_GEOMETRY_SHADER_INVOCATIONS);
            }
            if (stage.type == Asset::TESS_CONTROL) parameter(GL_TESS_CONTROL_OUTPUT_VERTICES);
            if (stage.type == Asset::TESS_EVALUATION)
            {
                parameter(GL_TESS_GEN_MODE);
                parameter(GL_TESS_GEN_SPACING);
                parameter(GL_TESS_GEN_VERTEX_ORDER);
                parameter(GL_TESS_GEN_POINT_MODE);
            }
        }
        for (GLenum kind : {GL_UNIFORM_BLOCK, GL_SHADER_STORAGE_BLOCK, GL_UNIFORM, GL_BUFFER_VARIABLE,
                            GL_PROGRAM_INPUT, GL_PROGRAM_OUTPUT})
        {
            GLint count{};
            glGetProgramInterfaceiv(program, kind, GL_ACTIVE_RESOURCES, &count);
            for (GLint i = 0; i < count; ++i)
            {
                auto name = ResourceName(program, kind, i);
                std::vector<GLint> data;
                const auto query = [&](std::initializer_list<GLenum> properties) {
                    const auto offset = data.size();
                    const auto size = GLsizei(properties.size());
                    data.resize(offset + size);
                    GLsizei written{};
                    glGetProgramResourceiv(program, kind, i, size, properties.begin(), size, &written, data.data() + offset);
                    if (written != size) throw std::runtime_error("Incomplete interface for " + name);
                };
                if (kind == GL_UNIFORM_BLOCK || kind == GL_SHADER_STORAGE_BLOCK)
                    query({GL_BUFFER_BINDING, GL_BUFFER_DATA_SIZE});
                else if (kind == GL_PROGRAM_INPUT || kind == GL_PROGRAM_OUTPUT)
                {
                    query({GL_TYPE, GL_ARRAY_SIZE, GL_LOCATION, GL_LOCATION_COMPONENT});
                    if (kind == GL_PROGRAM_OUTPUT) query({GL_LOCATION_INDEX});
                }
                else
                {
                    query({GL_TYPE, GL_ARRAY_SIZE, GL_BLOCK_INDEX, GL_OFFSET, GL_ARRAY_STRIDE, GL_MATRIX_STRIDE, GL_IS_ROW_MAJOR});
                    if (kind == GL_BUFFER_VARIABLE) query({GL_TOP_LEVEL_ARRAY_SIZE, GL_TOP_LEVEL_ARRAY_STRIDE});
                    if (data[2] >= 0)
                    {
                        // Block indices are link-local. Compare the block name instead.
                        name = ResourceName(program, kind == GL_UNIFORM ? GL_UNIFORM_BLOCK : GL_SHADER_STORAGE_BLOCK,
                                            data[2]) + "/" + name;
                        data[2] = 0;
                    }
                    else if (HasTextureUnit(data[0]))
                    {
                        // Capture declared unit assignments before first draw. Runtime
                        // material units are subsequently set by FrameSubmission.
                        const auto elements = data[1];
                        if (data[0] >= GL_IMAGE_1D && data[0] <= GL_UNSIGNED_INT_IMAGE_2D_MULTISAMPLE_ARRAY)
                        {
                            const auto declaration = ImageDeclaration(stages, name);
                            data.insert(data.end(), declaration.begin(), declaration.end());
                        }
                        for (int j = 0; j < elements; ++j)
                        {
                            auto element = name;
                            if (j) element.replace(element.rfind("[0]"), 3, "[" + std::to_string(j) + "]");
                            const GLint location = glGetUniformLocation(program, element.c_str());
                            if (location < 0) throw std::runtime_error("Missing sampler " + element);
                            GLint unit{};
                            glGetUniformiv(program, location, &unit);
                            data.push_back(unit);
                        }
                    }
                    // Post-processing and background programs use explicit
                    // locations. Never assume a replacement kept those slots.
                    if (kind == GL_UNIFORM && data[2] < 0) query({GL_LOCATION});
                }
                result.emplace(std::pair{kind, std::move(name)}, std::move(data));
            }
        }
        return result;
    }

    inline std::string Difference(const Interface& expected, const Interface& actual)
    {
        for (const auto& [key, properties] : expected)
        {
            const auto found = actual.find(key);
            if (found == actual.end()) return "Removed or inactive resource: " + key.second;
            if (found->second != properties) return "Changed type, extent, binding or layout: " + key.second;
        }
        for (const auto& [key, properties] : actual)
            if (!expected.contains(key)) return "New active resource: " + key.second;
        return {};
    }
}
