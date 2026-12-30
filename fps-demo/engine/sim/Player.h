// First person player controller built on Jolt's CharacterVirtual.
//
// Jolt handles collision: sliding along walls, stair stepping, sticking to the
// floor on descents and slope limits. This class decides the velocity the
// player wants each fixed step, from an input command and the tuning values.
// It never reads a keyboard, a clock or a renderer, so the same code runs in
// the browser, in headless tests and later in the native Windows build.
#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

#include "Config.h"

namespace fps {

/// One fixed step of player intent
struct PlayerInput
{
	float	moveX = 0.0f;		// strafe: -1 left .. +1 right
	float	moveY = 0.0f;		// -1 backward .. +1 forward
	float	yaw = 0.0f;			// view heading in radians, 0 looks down -Z, positive turns left
	bool	jump = false;
	bool	sprint = false;
	bool	crouch = false;
	bool	walk = false;		// slow walk
};

enum class MoveState : int
{
	Idle = 0,
	Walk,
	Jog,
	Sprint,
	Crouch,
	Air,
	Sliding,					// on a slope steeper than the limit
};

class Player final : public JPH::CharacterContactListener
{
public:
	static constexpr JPH::ObjectLayer cLayer = 1;	// the moving layer

							Player(JPH::PhysicsSystem &inSystem, JPH::TempAllocator &inAllocator, const MovementConfig &inConfig, JPH::RVec3Arg inPosition);

	/// Advance one fixed step. Call before PhysicsSystem::Update.
	void					Tick(const PlayerInput &inInput, float inDeltaTime);

	void					Teleport(JPH::RVec3Arg inPosition);

	/// Call after tuning values changed
	void					OnConfigChanged()						{ mConfigDirty = true; }

	// State
	JPH::RVec3				GetPosition() const						{ return mCharacter->GetPosition(); }	///< Feet position
	JPH::Vec3				GetVelocity() const						{ return mMeasuredVelocity; }			///< Actual movement over the last step
	JPH::Vec3				GetGroundNormal() const					{ return mCharacter->GetGroundNormal(); }
	float					GetHorizontalSpeed() const;
	float					GetEyeHeight() const;
	float					GetStance() const						{ return mStance; }						///< 0 standing .. 1 crouched
	float					GetStamina() const						{ return mStamina; }					///< 0 .. 1
	float					GetCapsuleHeight() const				{ return mCrouched? mConfig.crouchHeight : mConfig.standHeight; }
	bool					IsOnGround() const						{ return mOnGround; }
	bool					IsCrouched() const						{ return mCrouched; }
	bool					IsSprinting() const						{ return mSprinting; }
	bool					IsStandBlocked() const					{ return mStandBlocked; }				///< Wants to stand but a ceiling is in the way
	MoveState				GetState() const						{ return mState; }
	float					GetLandingImpact() const				{ return mLandingImpact; }				///< Downward speed of a landing in the last step, else 0
	const JPH::CharacterVirtual *GetCharacter() const				{ return mCharacter; }

	// CharacterContactListener
	void					OnContactAdded(const JPH::CharacterVirtual *inCharacter, const JPH::CharacterContact &inContact, JPH::CharacterContactSettings &ioSettings) override;
	void					OnContactPersisted(const JPH::CharacterVirtual *inCharacter, const JPH::CharacterContact &inContact, JPH::CharacterContactSettings &ioSettings) override;
	void					OnContactSolve(const JPH::CharacterVirtual *inCharacter, const JPH::BodyID &inBodyID2, const JPH::SubShapeID &inSubShapeID2, JPH::RVec3Arg inContactPosition, JPH::Vec3Arg inContactNormal, JPH::Vec3Arg inContactVelocity, const JPH::PhysicsMaterial *inContactMaterial, JPH::Vec3Arg inCharacterVelocity, JPH::Vec3 &ioNewCharacterVelocity) override;

private:
	void					RebuildShapes();
	bool					TrySetShape(const JPH::Shape *inShape);
	void					ApplyConfig();
	void					PushLooseBodies(JPH::Vec3Arg inWantedVelocity, float inDeltaTime);

	JPH::PhysicsSystem &	mSystem;
	JPH::TempAllocator &	mAllocator;
	const MovementConfig &	mConfig;

	JPH::Ref<JPH::CharacterVirtual> mCharacter;
	JPH::RefConst<JPH::Shape> mStandingShape;
	JPH::RefConst<JPH::Shape> mCrouchingShape;
	float					mShapeStandHeight = 0.0f, mShapeCrouchHeight = 0.0f, mShapeRadius = 0.0f;
	bool					mConfigDirty = false;

	// Movement state
	JPH::Vec3				mHorizontalVelocity = JPH::Vec3::sZero();	// wanted velocity relative to the ground
	JPH::Vec3				mMeasuredVelocity = JPH::Vec3::sZero();
	float					mStance = 0.0f;
	float					mStamina = 1.0f;
	float					mTimeSinceGround = 0.0f;
	float					mJumpBuffer = 0.0f;
	float					mLandSlowTimer = 0.0f;
	float					mLastAirVerticalSpeed = 0.0f;
	float					mLandingImpact = 0.0f;
	int						mBlockedTicks = 0;
	bool					mCrouched = false;
	bool					mStandBlocked = false;
	bool					mSprinting = false;
	bool					mExhausted = false;
	bool					mOnGround = false;
	bool					mWasOnGround = false;
	bool					mJumpedSinceGround = false;
	bool					mPrevJump = false;
	bool					mAllowSliding = false;
	MoveState				mState = MoveState::Idle;
};

} // namespace fps
