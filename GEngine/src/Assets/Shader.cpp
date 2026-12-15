#include "gepch.h"
#include "ShaderBackend.h"
#include <glm/gtc/type_ptr.hpp>
#include <charconv>
#include <utility>

namespace GEngine::Asset
{
    void ReportShaderError(const ShaderError& error)
    {
        Log::GetCoreLogger()->error("Shader code={} stage={} source={}: {}", static_cast<int>(error.code),
            error.shaderType ? static_cast<int>(*error.shaderType) : 0, error.source, error.log);
    }
    void ShaderStorage::RequireOwner() const noexcept
    {
        GLContextThread::RequireOwner(thread, "shader owner");
        AssetDetail::RequireInvariant(context && currentContext && context == currentContext());
    }
    void ShaderStorage::RetireStages() noexcept
    {
        for (auto stage : stages) { glDetachShader(program, stage); glDeleteShader(stage); }
        stages.clear();
    }
    ShaderStorage::~ShaderStorage()
    { if (program) { RequireOwner(); RetireStages(); glDeleteProgram(program); } }
    Shader::Shader() noexcept = default;
    Shader::~Shader() = default;
    Shader::Shader(Shader&&) noexcept = default;
    Shader& Shader::operator=(Shader&&) noexcept = default;
    void Shader::Destroy() noexcept { m_Storage.reset(); }
    bool Shader::IsLinked() const noexcept { return m_Storage && m_Storage->linked; }

    void Shader::Bind() const
    { AssetDetail::RequireInvariant(IsLinked()); m_Storage->RequireOwner(); glUseProgram(m_Storage->program); }
    void Shader::UnBind() const
    { AssetDetail::RequireInvariant(IsLinked()); m_Storage->RequireOwner(); glUseProgram(0); }
    bool Shader::HasUniform(std::string_view name) const
    { return IsLinked() && m_Storage->uniforms.contains(std::string(name)); }
    int Shader::GetUniformLocation(const char* name)
    {
        AssetDetail::RequireInvariant(IsLinked() && name);
        m_Storage->RequireOwner();
        if (const auto found = m_Storage->uniforms.find(name); found != m_Storage->uniforms.end()) return found->second;
        const auto location = glGetUniformLocation(m_Storage->program, name);
        m_Storage->uniforms.emplace(name, location);
        return location;
    }
    template<class T, class Set>
    static void Assign(ShaderStorage& owner, const char* name, GLint location, const T* data, unsigned count, Set set)
    {
        set(location, count, data);
        if (!owner.assignments || location < 0) return;
        std::string key = name;
        const auto begin = key.rfind('[');
        const auto end = key.find(']', begin);
        unsigned first{};
        if (begin != key.npos && end != key.npos)
            std::from_chars(key.data() + begin + 1, key.data() + end, first);
        else if (owner.uniforms.contains(key + "[0]")) key += "[0]";
        const auto index = key.rfind('[');
        for (unsigned i = 0; i < count; ++i)
        {
            auto element = key;
            if (index != key.npos) element.replace(index + 1, key.find(']', index) - index - 1, std::to_string(first + i));
            if (!owner.uniforms.contains(element)) break;
            (*owner.assignments)[element] = [set, value = data[i]](GLint where) { set(where, 1, &value); };
        }
    }
#define SCALAR(TYPE, FN) template<> void Shader::Set<TYPE>(const char* name, const TYPE* data, unsigned int count) \
    { Assign(*m_Storage, name, GetUniformLocation(name), data, count, \
        [](GLint where, GLsizei n, const TYPE* value) { FN(where, n, value); }); }
    SCALAR(int, glUniform1iv)
    SCALAR(unsigned int, glUniform1uiv)
    SCALAR(float, glUniform1fv)
    SCALAR(double, glUniform1dv)
#undef SCALAR
    template<> void Shader::Set<bool>(const char* name, const bool* data, unsigned int)
    { Assign(*m_Storage, name, GetUniformLocation(name), data, 1,
        [](GLint where, GLsizei, const bool* value) { glUniform1i(where, *value); }); }
#define VECTOR(TYPE, FN) template<> void Shader::Set<Math::TYPE>(const char* name, const Math::TYPE* data, unsigned int count) \
    { Assign(*m_Storage, name, GetUniformLocation(name), data, count, \
        [](GLint where, GLsizei n, const Math::TYPE* value) { FN(where, n, n ? glm::value_ptr(*value) : nullptr); }); }
    VECTOR(Vec2i, glUniform2iv) VECTOR(Vec3i, glUniform3iv) VECTOR(Vec4i, glUniform4iv)
    VECTOR(Vec2f, glUniform2fv) VECTOR(Vec3f, glUniform3fv) VECTOR(Vec4f, glUniform4fv)
    VECTOR(Quat, glUniform4fv)
#undef VECTOR
#define MATRIX(TYPE, FN) template<> void Shader::Set<Math::TYPE>(const char* name, const Math::TYPE* data, unsigned int count) \
    { Assign(*m_Storage, name, GetUniformLocation(name), data, count, \
        [](GLint where, GLsizei n, const Math::TYPE* value) { FN(where, n, false, n ? glm::value_ptr(*value) : nullptr); }); }
    MATRIX(Mat2, glUniformMatrix2fv) MATRIX(Mat3, glUniformMatrix3fv) MATRIX(Mat4, glUniformMatrix4fv)
#undef MATRIX
    void ShaderBackendAccess::BindTexture(Shader& shader, const char* uniform, GLenum target, GLuint name, GLuint unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(target, name);
        if (uniform) shader.SetUniform(uniform, static_cast<int>(unit));
    }
}
