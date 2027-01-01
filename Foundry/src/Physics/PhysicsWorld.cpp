#include <Foundry/Physics/PhysicsWorld.h>

#include <Foundry/Core/Log.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/Scene.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Jolt.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/EActivation.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <cstdarg>
#include <cstdio>
#include <memory>
#include <thread>

namespace Foundry
{
	namespace
	{
		constexpr uint32_t c_NumBodies = 10240;
		constexpr uint32_t c_NumBodyMutexes = 0; // Autodetect.
		constexpr uint32_t c_MaxBodyPairs = 65536;
		constexpr uint32_t c_MaxContactConstraints = 20480;
		// Jolt keeps every live job handle of a double-buffered step pair in one
		// barrier wait, so the pool must cover the library's full design point -
		// JPH::cMaxPhysicsJobs / cMaxPhysicsBarriers (PhysicsSettings.h), the same
		// values SamplesApp passes. 32 left ~31 usable slots against ~38 live
		// handles per Update, and AllocateJob then spun forever logging asserts.
		constexpr int c_MaxPhysicsJobs = 2048;
		constexpr int c_MaxPhysicsBarriers = 8;
		constexpr int c_CollisionSteps = 1;

		// Jolt surfaces its diagnostics through two overridable global function
		// pointers instead of calling the application directly. Its defaults are
		// silent dummies: AssertFailed returns true purely to trigger
		// __debugbreak(), which - with no debugger attached - terminates the
		// process with exit code 3 before Catch2 can report anything, and Trace
		// asserts "Please override Trace". Route both into Foundry's log so a
		// failed JPH_ASSERT names its expression, file and line.
		void JoltTrace(const char* inFormat, ...)
		{
			char buffer[512];
			va_list args;
			va_start(args, inFormat);
			vsnprintf(buffer, sizeof(buffer), inFormat, args);
			va_end(args);
			FZ_LOG_TRACE("{}", buffer);
		}

#ifdef JPH_ENABLE_ASSERTS
		bool JoltAssertFailed(const char* inExpression, const char* inMessage, const char* inFile, JPH::uint inLine)
		{
			if (inMessage != nullptr)
				FZ_LOG_ERROR("Jolt assert '{}' failed at {}:{} - {}", inExpression, inFile, inLine, inMessage);
			else
				FZ_LOG_ERROR("Jolt assert '{}' failed at {}:{}", inExpression, inFile, inLine);
			// Returning false skips JPH_ASSERT's __debugbreak(), so the test
			// continues and Catch2 can report the failed REQUIRE normally.
			return false;
		}
#endif
	} // namespace

	struct PhysicsWorld::Impl
	{
		JPH::PhysicsSystem PhysicsSystem;
		JPH::TempAllocatorImpl TempAllocator{32 * 1024 * 1024};
		std::unique_ptr<JPH::JobSystem> JobSystem;

		JPH::BroadPhaseLayerInterfaceTable BroadPhaseLayerInterface{2, 1};
		JPH::ObjectLayerPairFilterTable LayerPairFilter{2};
		// Constructed in the ctor body after EnableCollision - this table bakes
		// ShouldCollide() at construction time, so it must see the configured
		// pair filter, not the all-zero default. See the ctor.
		std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> ObjectVsBroadPhaseLayerFilter;

		Impl()
		{
			LayerPairFilter.EnableCollision(PhysicsWorld::c_NonMovingLayer, PhysicsWorld::c_MovingLayer);
			LayerPairFilter.EnableCollision(PhysicsWorld::c_MovingLayer, PhysicsWorld::c_MovingLayer);
			LayerPairFilter.EnableCollision(PhysicsWorld::c_NonMovingLayer, PhysicsWorld::c_NonMovingLayer);

			// ObjectVsBroadPhaseLayerFilterTable bakes ShouldCollide() into its
			// bit table at construction time (ObjectVsBroadPhaseLayerFilterTable.h),
			// so it must be built AFTER the EnableCollision calls above. Built
			// earlier - from the all-zero default pair filter - it rejected every
			// broadphase pair and silently disabled all contact generation, and a
			// dynamic body fell straight through the static ground.
			ObjectVsBroadPhaseLayerFilter =
			    std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(BroadPhaseLayerInterface, 1, LayerPairFilter, 2);

			const unsigned int hardwareThreads = std::thread::hardware_concurrency();
			const unsigned int jobThreads = hardwareThreads > 1 ? hardwareThreads - 1 : 1;
			JobSystem = std::make_unique<JPH::JobSystemThreadPool>(c_MaxPhysicsJobs, c_MaxPhysicsBarriers, jobThreads);

			PhysicsSystem.Init(c_NumBodies, c_NumBodyMutexes, c_MaxBodyPairs, c_MaxContactConstraints, BroadPhaseLayerInterface,
			                   *ObjectVsBroadPhaseLayerFilter, LayerPairFilter);
			PhysicsSystem.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));
		}
	};

	PhysicsWorld::PhysicsWorld()
	{
		// Jolt routes every allocation - TempAllocatorImpl's upfront block and
		// operator new on its objects alike - through JPH::Allocate, a global
		// function pointer that stays null until the default allocator is
		// registered. Constructing Impl without this segfaults, which took down
		// every test that builds a Scene. Registration is idempotent, so repeated
		// Scene construction is safe.
		JPH::RegisterDefaultAllocator();

		// Jolt fills its shape registry and collision dispatch table from
		// RegisterTypes(), which is the only caller of CollisionDispatch::sInit().
		// Left out, every sCollideShape[subtype][subtype] entry stays null and
		// the first body-vs-body collision jumps to address 0 - which is what
		// took down the landing test on its first contact frame while every
		// free-fall case passed. RegisterTypes() asserts that a Factory exists,
		// so the two are set up together. Both are process-wide singletons and
		// a test run builds a Scene per case, hence the guard.
		[[maybe_unused]] static const bool s_JoltTypesRegistered = []
		{
			JPH::Factory::sInstance = new JPH::Factory();
			JPH::RegisterTypes();
			return true;
		}();

		// Install the log-backed Trace/AssertFailed hooks before Impl so any
		// assertion raised during PhysicsSystem::Init is captured too.
		JPH::Trace = JoltTrace;
#ifdef JPH_ENABLE_ASSERTS
		JPH::AssertFailed = JoltAssertFailed;
#endif

		m_Impl = std::make_unique<Impl>();
	}

	PhysicsWorld::~PhysicsWorld() = default;

	void PhysicsWorld::Update(const Timestep& timestep, Scene& scene)
	{
		const JPH::EPhysicsUpdateError error =
		    m_Impl->PhysicsSystem.Update(timestep.m_Time, c_CollisionSteps, &m_Impl->TempAllocator, m_Impl->JobSystem.get());
		if (error != JPH::EPhysicsUpdateError::None)
			FZ_LOG_WARN("Physics update reported error {}", static_cast<uint32_t>(error));

		auto& registry = scene.GetRegistry();
		auto view = registry.view<RigidBodyComponent>();
		for (auto entity : view)
			view.get<RigidBodyComponent>(entity).SyncToTransform();
	}

	JPH::BodyInterface& PhysicsWorld::GetBodyInterface()
	{
		return m_Impl->PhysicsSystem.GetBodyInterface();
	}

	void PhysicsWorld::SetGravity(const glm::vec3& gravity)
	{
		m_Impl->PhysicsSystem.SetGravity(JPH::Vec3(gravity.x, gravity.y, gravity.z));
	}

	uint32_t PhysicsWorld::GetNumBodies() const
	{
		return m_Impl->PhysicsSystem.GetNumBodies();
	}
} // namespace Foundry