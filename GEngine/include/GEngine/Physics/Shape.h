#pragma once
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/quaternion_float.hpp>
#include "Bounds.h"
#include "PhysicsShapeError.h"
#include <cstdint>
#include <expected>
#include <memory>
#include <variant>



namespace GEngine
{
    struct EditorScaleGeometry;
    struct EditorScaleAccess;
	//using namespace Component;
	enum class ShapeType
	{
		Invalid = -1,
		Sphere = 0,
		Box = 1,
		Convex = 2,
        Capsule = 3
	};

    // CPU values own their inputs. Visual meshes and GPU resources are unrelated.
    struct BoxShapeDesc { Vec3f halfExtents{.5f}; Vec3f center{}; };
    struct SphereShapeDesc { float radius{1}; };
    // Local Y axis; halfLength excludes the two hemispherical end caps.
    struct CapsuleShapeDesc { float radius{1}; float halfLength{.5f}; };
    struct PreparedColliderHull;
    struct ConvexHullShapeDesc {
        std::vector<Vec3f> points;
        std::shared_ptr<const PreparedColliderHull> prepared; // Optional immutable authoring cache, never serialized.
    };
    std::expected<void,PhysicsShapeError> PrepareColliderHull(ConvexHullShapeDesc&,const Vec3f& scale);
    using CollisionShapeDesc = std::variant<BoxShapeDesc, SphereShapeDesc,
                                           CapsuleShapeDesc, ConvexHullShapeDesc>;

	class PhysicalShape
	{
	public:
		PhysicalShape() : m_MeshPoints(std::size_t(0)) {}
        // Concrete shape payloads retire through the existing polymorphic owner boundary.
        virtual ~PhysicalShape() = default;
        PhysicalShape(const PhysicalShape&) = default;
        PhysicalShape& operator=(const PhysicalShape&) = default;
        // MSVC Debug vector move construction allocates its iterator proxy inside
        // noexcept. Construct an empty vector through the fallible count overload,
        // then transfer storage with swap; no geometry or revision change occurs.
        PhysicalShape(PhysicalShape&& other)
            : m_CenterOfMass(other.m_CenterOfMass), m_MeshPoints(std::size_t(0)),
              m_ShapeType(other.m_ShapeType), m_Revision(other.m_Revision),
              m_EditorScaleSource(std::move(other.m_EditorScaleSource)), m_EditorCurrentScale(other.m_EditorCurrentScale)
        { m_MeshPoints.swap(other.m_MeshPoints); }
        PhysicalShape& operator=(PhysicalShape&&) noexcept = default;
		PhysicalShape(const std::vector<Vec3f>& MeshPoints) : m_MeshPoints(MeshPoints) {};
		virtual Mat3 InertiaTensor() const = 0;
		virtual Bounds GetBounds(const Vec3f& pos, const glm::quat& orient) const = 0;
		virtual Bounds GetBounds() const = 0;
		// A successful explicit Build replaces the unscaled source geometry.
		virtual void Build(const std::vector<Vec3f>& pts) {};
		// Rebuild at an absolute component-wise scale without replacing that source.
		virtual void HandleScaleChanged(const Vec3f& new_scale);

        // Stage a scale edit without touching this shape. The world validates the
        // resulting body geometry before committing the same concrete object's payload.
        // Legacy HandleScaleChanged remains an independent void compatibility path.
        [[nodiscard]] virtual std::expected<std::unique_ptr<PhysicalShape>, PhysicsShapeError>
        PrepareScale(const Vec3f& scale) const;
		//virtual void HandleScaleChanged(float new_scale) {};
		virtual Vec3f GetCenterOfMass() const { return m_CenterOfMass; }
		virtual Vec3f Support(const Vec3f& dir, const Vec3f& pos, const Quat& orient, const float bias) const = 0;
		// Angular velocity and unit search direction are both in model space, about the shape COM.
		virtual float FastestLinearSpeed(const Vec3f& angularVelocity, const Vec3f& dir) const { return 0.0f; }
		virtual bool IsValid() const { return m_ShapeType != ShapeType::Invalid; }

		void SetShapeType(ShapeType type) { m_ShapeType = type; }
		ShapeType GetShapeType() const { return m_ShapeType; }
		std::uint64_t GetRevision() const { return m_Revision; }


	protected:
		void MarkGeometryChanged() { ++m_Revision; m_EditorScaleSource.reset(); }

		Vec3f m_CenterOfMass{ 0.0f };
		std::vector<Vec3f> m_MeshPoints; // Owned base points, preserved across scale callbacks.
		ShapeType m_ShapeType = ShapeType::Invalid;
		std::uint64_t m_Revision{};

    private:
        friend class PhysicsSystem;
        friend struct EditorScaleAccess;
        std::shared_ptr<const EditorScaleGeometry> m_EditorScaleSource;
        Vec3f m_EditorCurrentScale{1};
        void CommitScale(PhysicalShape& prepared) noexcept;

	};

    // Box/hull scale is component-wise; Sphere retains its existing X-axis policy.
    // Capsule accepts positive uniform scale only. A rejected description publishes
    // no shape. PhysicsWorld::CreateBody adopts the returned owner only on success.
    [[nodiscard]] std::expected<std::unique_ptr<PhysicalShape>, PhysicsShapeError>
    CreateCollisionShape(const CollisionShapeDesc&, const Vec3f& scale = Vec3f{1});
}
