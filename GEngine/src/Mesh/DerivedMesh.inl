// Included beside NormalizeImportedMesh. The cache boundary is after source
// translation, before tangent generation. Nodes, materials, bindings, instance
// transforms and authoring metadata always come from the current importer.
namespace
{
    using LocalDerivedData::Digest;

    struct MeshDigest
    {
        BCRYPT_HASH_HANDLE hash{};
        bool valid = BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
        ~MeshDigest() { if (hash) BCryptDestroyHash(hash); }

        void Bytes(std::span<const std::byte> bytes)
        {
            if (bytes.empty()) return;
            valid = valid && bytes.size() <= ULONG_MAX && BCryptHashData(hash,
                reinterpret_cast<PUCHAR>(const_cast<std::byte*>(bytes.data())), ULONG(bytes.size()), 0) >= 0;
        }
        void Value(const auto& value) { Bytes(std::as_bytes(std::span(&value, 1))); }
        void Range(auto range)
        {
            auto bytes = std::as_bytes(std::span(range));
            Value(uint64_t(bytes.size()));
            Bytes(bytes);
        }
        bool Finish(Digest& out)
        {
            return valid && BCryptFinishHash(hash, out.data(), ULONG(out.size()), 0) >= 0;
        }
    };

    struct DerivedMesh
    {
        const MeshImportControl& control;
        std::span<std::byte> vertices, indices;
        Digest key{};
        std::filesystem::path file;

        bool Signature(Digest& result) const
        {
            MeshDigest digest;
            digest.Range(key);
            digest.Range(vertices);
            digest.Range(indices);
            return digest.Finish(result);
        }

        bool Read(std::span<const MeshImportPart> parts, uint32_t slots, const MeshImportOptions& options) try
        {
            static_assert(sizeof(Vertex) == 14 * sizeof(float));
            auto* request = control.derived;
            // File operations and eviction cost more than normalizing tiny primitives.
            if (!request || request->directory.empty() || vertices.size() + indices.size() < (128u << 10)) return false;
            MeshDigest digest;
            digest.Range(std::string_view("GEngine/normalized-static-f32x14-u32/v1"));
            // The output contains native floats. Do not mix normalization
            // builds with different compiler or floating point configurations.
#if defined(_MSC_FULL_VER)
            digest.Value(_MSC_FULL_VER);
#endif
#if defined(_DEBUG)
            digest.Range(std::string_view("debug"));
#endif
#if defined(_M_FP_FAST)
            digest.Range(std::string_view("fp:fast"));
#endif
            digest.Value(slots);
            digest.Value(options.handedness);
            digest.Value(options.winding);
            digest.Value(options.normals);
            digest.Value(options.uvs);
            digest.Value(options.tangents);
            digest.Value(options.flipV);
            digest.Value(options.retainDegenerateWithTangentFrame);
            for (const auto& part : parts)
            {
                if (control.Stopped()) return false;
                if (part.preserveSplitFrame) digest.Range(std::string_view("split-frame-v1"));
                digest.Value(part.materialSlot);
                digest.Range(part.transform);
                digest.Range(part.positions);
                digest.Range(part.normals);
                digest.Range(part.uvs);
                digest.Range(part.tangents);
                digest.Range(part.bitangents);
                digest.Range(part.indices);
            }
            if (!digest.Finish(key)) return false;
            ++request->requests;
            file = request->directory / (LocalDerivedData::Hex(key) + ".gdm");
            if (!LocalDerivedData::Ordinary(request->directory) || !LocalDerivedData::Ordinary(file)) return false;
            // Read into the same bounded arrays as the producer. No counts,
            // layout, pointer or range is ever supplied by the file.
            std::ifstream input(file, std::ios::binary);
            Digest saved{}, actual{};
            if (!input.read(reinterpret_cast<char*>(saved.data()), saved.size()) ||
                !input.read(reinterpret_cast<char*>(vertices.data()), vertices.size()) ||
                !input.read(reinterpret_cast<char*>(indices.data()), indices.size()) ||
                input.peek() != EOF || input.bad() || !Signature(actual) || actual != saved) return false;
            ++request->hits;
            std::error_code ec;
            std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), ec);
            return true;
        }
        catch (...) { return false; }

        void Store() const try
        {
            if (file.empty() || control.Stopped()) return;
            Digest signature{};
            if (!Signature(signature)) return;
            LocalDerivedData::WriterLock lock(L"Local\\GEngine.DerivedMeshes.v1");
            if (!lock.Acquire(control)) return;
            const auto& directory = control.derived->directory;
            std::filesystem::create_directories(directory);
            if (!LocalDerivedData::Ordinary(directory)) return;
            const auto temp = directory / "write-v1.tmp";
            if (std::filesystem::exists(temp) &&
                (!LocalDerivedData::Ordinary(temp) || !std::filesystem::remove(temp))) return;
            if (!LocalDerivedData::ReserveDisk(directory, signature.size() + vertices.size() + indices.size(),
                L".gdm", 512ull << 20, 1024, 2ull << 30)) return;
            LocalDerivedData::Temporary cleanup{temp};
            std::ofstream output(temp, std::ios::binary | std::ios::trunc);
            output.write(reinterpret_cast<const char*>(signature.data()), signature.size());
            output.write(reinterpret_cast<const char*>(vertices.data()), vertices.size());
            output.write(reinterpret_cast<const char*>(indices.data()), indices.size());
            output.close();
            if (output && !control.Stopped() && cleanup.Install(file)) ++control.derived->writes;
        }
        catch (...) { /* Optional storage cannot fail the import. */ }
    };
}
