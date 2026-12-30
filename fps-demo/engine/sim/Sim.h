// The simulation: a Jolt physics world holding the movement gym and one player.
// It advances in fixed 60 Hz steps from input commands and has no knowledge of
// windows, rendering or real time.
#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>

#include "Config.h"
#include "Level.h"
#include "Player.h"

#include <memory>
#include <vector>

namespace fps {

class Sim
{
public:
	static constexpr float	cTimeStep = 1.0f / 60.0f;

							Sim();
							~Sim();

	/// Advance one fixed step
	void					Step(const PlayerInput &inInput);

	/// Move the player to a spawn point of the level (0 = start, 1..8 = areas)
	void					TeleportToSpawn(int inIndex);
	void					Teleport(JPH::RVec3Arg inPosition);

	MovementConfig &		GetConfig()								{ return mConfig; }
	void					OnConfigChanged()						{ mPlayer->OnConfigChanged(); }

	const Level &			GetLevel() const						{ return mLevel; }
	const Player &			GetPlayer() const						{ return *mPlayer; }
	int						GetTick() const							{ return mTick; }

	/// Current transform of a level box (moving platforms and crates change over time)
	void					GetBoxTransform(int inIndex, JPH::RVec3 &outPosition, JPH::Quat &outRotation) const;

private:
	JPH::Vec3				KinematicPosition(const LevelBox &inBox, float inTime) const;

	MovementConfig			mConfig;
	Level					mLevel;

	std::unique_ptr<JPH::TempAllocatorImpl> mTempAllocator;
	std::unique_ptr<JPH::JobSystemSingleThreaded> mJobSystem;
	std::unique_ptr<JPH::ObjectLayerPairFilterTable> mObjectLayerPairFilter;
	std::unique_ptr<JPH::BroadPhaseLayerInterfaceTable> mBroadPhaseLayerInterface;
	std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> mObjectVsBroadPhaseLayerFilter;
	std::unique_ptr<JPH::PhysicsSystem> mPhysicsSystem;
	std::unique_ptr<Player>	mPlayer;

	std::vector<JPH::BodyID> mBodyIDs;				// one per level box, invalid for decor
	int						mTick = 0;
};

} // namespace fps
