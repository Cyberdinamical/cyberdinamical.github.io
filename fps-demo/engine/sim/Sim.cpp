#include "Sim.h"

#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

using namespace JPH;

namespace fps {

namespace {

constexpr ObjectLayer cLayerNonMoving = 0;
constexpr ObjectLayer cLayerMoving = 1;
constexpr uint cNumObjectLayers = 2;
constexpr uint cNumBroadPhaseLayers = 2;

int sJoltUsers = 0;

void AcquireJolt()
{
	if (sJoltUsers++ == 0)
	{
		RegisterDefaultAllocator();
		Factory::sInstance = new Factory();
		RegisterTypes();
	}
}

void ReleaseJolt()
{
	if (--sJoltUsers == 0)
	{
		UnregisterTypes();
		delete Factory::sInstance;
		Factory::sInstance = nullptr;
	}
}

} // namespace

Sim::Sim()
{
	AcquireJolt();

	mTempAllocator = std::make_unique<TempAllocatorImpl>(8 * 1024 * 1024);
	// One thread on purpose: it is plenty for this world and keeps every run identical
	mJobSystem = std::make_unique<JobSystemSingleThreaded>(cMaxPhysicsJobs);

	mObjectLayerPairFilter = std::make_unique<ObjectLayerPairFilterTable>(cNumObjectLayers);
	mObjectLayerPairFilter->EnableCollision(cLayerNonMoving, cLayerMoving);
	mObjectLayerPairFilter->EnableCollision(cLayerMoving, cLayerMoving);

	mBroadPhaseLayerInterface = std::make_unique<BroadPhaseLayerInterfaceTable>(cNumObjectLayers, cNumBroadPhaseLayers);
	mBroadPhaseLayerInterface->MapObjectToBroadPhaseLayer(cLayerNonMoving, BroadPhaseLayer(0));
	mBroadPhaseLayerInterface->MapObjectToBroadPhaseLayer(cLayerMoving, BroadPhaseLayer(1));

	mObjectVsBroadPhaseLayerFilter = std::make_unique<ObjectVsBroadPhaseLayerFilterTable>(*mBroadPhaseLayerInterface, cNumBroadPhaseLayers, *mObjectLayerPairFilter, cNumObjectLayers);

	mPhysicsSystem = std::make_unique<PhysicsSystem>();
	mPhysicsSystem->Init(1024, 0, 4096, 2048, *mBroadPhaseLayerInterface, *mObjectVsBroadPhaseLayerFilter, *mObjectLayerPairFilter);
	mPhysicsSystem->SetGravity(Vec3(0.0f, -mConfig.gravity, 0.0f));

	// Build the level
	mLevel = BuildGym();
	BodyInterface &bodies = mPhysicsSystem->GetBodyInterface();
	mBodyIDs.resize(mLevel.boxes.size());
	for (size_t i = 0; i < mLevel.boxes.size(); ++i)
	{
		const LevelBox &box = mLevel.boxes[i];
		if (box.kind == BoxKind::Decor)
			continue;

		EMotionType motion_type = EMotionType::Static;
		ObjectLayer layer = cLayerNonMoving;
		if (box.kind == BoxKind::Kinematic)
		{
			motion_type = EMotionType::Kinematic;
			layer = cLayerMoving;
		}
		else if (box.kind == BoxKind::Dynamic)
		{
			motion_type = EMotionType::Dynamic;
			layer = cLayerMoving;
		}

		BodyCreationSettings settings(new BoxShape(box.half, min(0.02f, 0.5f * box.half.ReduceMin())), RVec3(box.pos), box.rot, motion_type, layer);
		settings.mFriction = 0.5f;
		if (box.kind == BoxKind::Dynamic)
		{
			settings.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
			settings.mMassPropertiesOverride.mMass = box.mass;
		}
		mBodyIDs[i] = bodies.CreateAndAddBody(settings, box.kind == BoxKind::Static? EActivation::DontActivate : EActivation::Activate);
	}
	mPhysicsSystem->OptimizeBroadPhase();

	mPlayer = std::make_unique<Player>(*mPhysicsSystem, *mTempAllocator, mConfig, RVec3(mLevel.spawns[0].pos));
}

Sim::~Sim()
{
	mPlayer.reset();
	BodyInterface &bodies = mPhysicsSystem->GetBodyInterface();
	for (const BodyID &id : mBodyIDs)
		if (!id.IsInvalid())
		{
			bodies.RemoveBody(id);
			bodies.DestroyBody(id);
		}
	mPhysicsSystem.reset();
	mJobSystem.reset();
	mTempAllocator.reset();
	ReleaseJolt();
}

Vec3 Sim::KinematicPosition(const LevelBox &inBox, float inTime) const
{
	float phase = 0.5f * (1.0f - Cos(2.0f * JPH_PI * inTime / inBox.movePeriod));
	return inBox.pos + inBox.moveAxis * (inBox.moveDistance * phase);
}

void Sim::Step(const PlayerInput &inInput)
{
	++mTick;
	const float time = float(mTick) * cTimeStep;

	mPhysicsSystem->SetGravity(Vec3(0.0f, -mConfig.gravity, 0.0f));

	// Platforms follow fixed paths
	BodyInterface &bodies = mPhysicsSystem->GetBodyInterface();
	for (size_t i = 0; i < mLevel.boxes.size(); ++i)
	{
		const LevelBox &box = mLevel.boxes[i];
		if (box.kind == BoxKind::Kinematic)
			bodies.MoveKinematic(mBodyIDs[i], RVec3(KinematicPosition(box, time)), box.rot, cTimeStep);
	}

	mPlayer->Tick(inInput, cTimeStep);
	mPhysicsSystem->Update(cTimeStep, 1, mTempAllocator.get(), mJobSystem.get());

	// Fell out of the world
	if (mPlayer->GetPosition().GetY() < -30.0f)
		TeleportToSpawn(0);
}

void Sim::TeleportToSpawn(int inIndex)
{
	if (inIndex < 0 || inIndex >= int(mLevel.spawns.size()))
		inIndex = 0;
	Teleport(RVec3(mLevel.spawns[inIndex].pos));
}

void Sim::Teleport(RVec3Arg inPosition)
{
	mPlayer->Teleport(inPosition);
}

void Sim::GetBoxTransform(int inIndex, RVec3 &outPosition, Quat &outRotation) const
{
	const LevelBox &box = mLevel.boxes[inIndex];
	if (box.kind == BoxKind::Kinematic || box.kind == BoxKind::Dynamic)
		mPhysicsSystem->GetBodyInterface().GetPositionAndRotation(mBodyIDs[inIndex], outPosition, outRotation);
	else
	{
		outPosition = RVec3(box.pos);
		outRotation = box.rot;
	}
}

} // namespace fps
