#include "Player.h"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyLock.h>

using namespace JPH;

namespace fps {

namespace {

/// Move inCurrent towards inTarget by at most inMaxDelta
Vec3 MoveToward(Vec3Arg inCurrent, Vec3Arg inTarget, float inMaxDelta)
{
	Vec3 delta = inTarget - inCurrent;
	float length = delta.Length();
	if (length <= inMaxDelta || length < 1.0e-6f)
		return inTarget;
	return inCurrent + delta * (inMaxDelta / length);
}

Vec3 Horizontal(Vec3Arg inV)
{
	return Vec3(inV.GetX(), 0.0f, inV.GetZ());
}

float Lerp(float inA, float inB, float inT)
{
	return inA + (inB - inA) * inT;
}

Ref<Shape> MakeCapsule(float inHeight, float inRadius)
{
	// The character position is at the feet, so shift the capsule up by half its height
	float half_cylinder = max(0.5f * inHeight - inRadius, 0.01f);
	float half_total = half_cylinder + inRadius;
	return RotatedTranslatedShapeSettings(Vec3(0, half_total, 0), Quat::sIdentity(), new CapsuleShape(half_cylinder, inRadius)).Create().Get();
}

} // namespace

Player::Player(PhysicsSystem &inSystem, TempAllocator &inAllocator, const MovementConfig &inConfig, RVec3Arg inPosition) :
	mSystem(inSystem),
	mAllocator(inAllocator),
	mConfig(inConfig)
{
	RebuildShapes();

	Ref<CharacterVirtualSettings> settings = new CharacterVirtualSettings();
	settings->mShape = mStandingShape;
	settings->mMass = 80.0f;
	settings->mMaxStrength = mConfig.pushStrength;
	settings->mMaxSlopeAngle = DegreesToRadians(mConfig.maxSlopeDeg);
	settings->mCharacterPadding = 0.02f;
	settings->mPenetrationRecoverySpeed = 1.0f;
	settings->mPredictiveContactDistance = 0.1f;
	settings->mBackFaceMode = EBackFaceMode::CollideWithBackFaces;
	// Only contacts on the lower rounded part of the capsule count as ground
	settings->mSupportingVolume = Plane(Vec3::sAxisY(), -mConfig.radius);

	mCharacter = new CharacterVirtual(settings, inPosition, Quat::sIdentity(), 0, &mSystem);
	mCharacter->SetListener(this);
}

void Player::RebuildShapes()
{
	mShapeStandHeight = mConfig.standHeight;
	mShapeCrouchHeight = min(mConfig.crouchHeight, mConfig.standHeight);
	mShapeRadius = mConfig.radius;
	mStandingShape = MakeCapsule(mShapeStandHeight, mShapeRadius);
	mCrouchingShape = MakeCapsule(mShapeCrouchHeight, mShapeRadius);
}

bool Player::TrySetShape(const Shape *inShape)
{
	// Fails when the new shape would be stuck in something, which is how a low ceiling blocks standing up
	return mCharacter->SetShape(inShape,
		1.5f * mSystem.GetPhysicsSettings().mPenetrationSlop,
		mSystem.GetDefaultBroadPhaseLayerFilter(cLayer),
		mSystem.GetDefaultLayerFilter(cLayer),
		BodyFilter(),
		ShapeFilter(),
		mAllocator);
}

void Player::ApplyConfig()
{
	mConfigDirty = false;
	mCharacter->SetMaxStrength(mConfig.pushStrength);
	mCharacter->SetMaxSlopeAngle(DegreesToRadians(mConfig.maxSlopeDeg));

	if (mShapeStandHeight != mConfig.standHeight || mShapeCrouchHeight != min(mConfig.crouchHeight, mConfig.standHeight) || mShapeRadius != mConfig.radius)
	{
		RebuildShapes();
		mCharacter->SetSupportingVolume(Plane(Vec3::sAxisY(), -mConfig.radius));
		if (mCrouched || !TrySetShape(mStandingShape))
		{
			// No room for the new standing shape, so drop to the crouched one
			mCharacter->SetShape(mCrouchingShape, FLT_MAX, mSystem.GetDefaultBroadPhaseLayerFilter(cLayer), mSystem.GetDefaultLayerFilter(cLayer), BodyFilter(), ShapeFilter(), mAllocator);
			mCrouched = true;
		}
	}
}

void Player::Teleport(RVec3Arg inPosition)
{
	if (mCrouched && TrySetShape(mStandingShape))
		mCrouched = false;
	mCharacter->SetPosition(inPosition);
	mCharacter->SetLinearVelocity(Vec3::sZero());
	mCharacter->RefreshContacts(mSystem.GetDefaultBroadPhaseLayerFilter(cLayer), mSystem.GetDefaultLayerFilter(cLayer), BodyFilter(), ShapeFilter(), mAllocator);
	mHorizontalVelocity = Vec3::sZero();
	mMeasuredVelocity = Vec3::sZero();
	mTimeSinceGround = 0.0f;
	mJumpBuffer = 0.0f;
	mLandSlowTimer = 0.0f;
	mLastAirVerticalSpeed = 0.0f;
	mLandingImpact = 0.0f;
	mBlockedTicks = 0;
	mSprinting = false;
	mWasOnGround = true;
	mJumpedSinceGround = false;
}

float Player::GetHorizontalSpeed() const
{
	return Horizontal(mMeasuredVelocity).Length();
}

float Player::GetEyeHeight() const
{
	return Lerp(mConfig.standEye, mConfig.crouchEye, mStance);
}

void Player::OnContactSolve(const CharacterVirtual *inCharacter, const BodyID &inBodyID2, const SubShapeID &inSubShapeID2, RVec3Arg inContactPosition, Vec3Arg inContactNormal, Vec3Arg inContactVelocity, const PhysicsMaterial *inContactMaterial, Vec3Arg inCharacterVelocity, Vec3 &ioNewCharacterVelocity)
{
	// Standing still on a walkable slope must not creep downhill under gravity
	if (!mAllowSliding && inContactVelocity.IsNearZero() && !inCharacter->IsSlopeTooSteep(inContactNormal))
		ioNewCharacterVelocity = Vec3::sZero();
}

void Player::OnContactAdded(const CharacterVirtual *inCharacter, const CharacterContact &inContact, CharacterContactSettings &ioSettings)
{
	// Jolt's built-in pushing applies the strength limit per contact and per solver iteration, which
	// launches light crates. Sideways pushes are handled by PushLooseBodies instead, once per step.
	// Standing on top of a loose body still presses down on it through Jolt.
	if (inContact.mMotionTypeB == EMotionType::Dynamic && abs(inContact.mContactNormal.GetY()) < 0.7f)
		ioSettings.mCanReceiveImpulses = false;
}

void Player::OnContactPersisted(const CharacterVirtual *inCharacter, const CharacterContact &inContact, CharacterContactSettings &ioSettings)
{
	OnContactAdded(inCharacter, inContact, ioSettings);
}

void Player::PushLooseBodies(Vec3Arg inWantedVelocity, float inDeltaTime)
{
	// Lean on every loose body the player is walking into, with at most pushStrength newtons each.
	// Whether the body then moves is up to physics: its mass and friction with the floor decide.
	BodyInterface &bodies = mSystem.GetBodyInterface();
	BodyID pushed[8];
	int num_pushed = 0;
	for (const CharacterContact &contact : mCharacter->GetActiveContacts())
	{
		if (!contact.mHadCollision || contact.mMotionTypeB != EMotionType::Dynamic || abs(contact.mContactNormal.GetY()) >= 0.7f)
			continue;

		bool seen = false;
		for (int i = 0; i < num_pushed; ++i)
			seen |= pushed[i] == contact.mBodyB;
		if (seen || num_pushed == 8)
			continue;

		Vec3 direction = -Horizontal(contact.mContactNormal);
		float length = direction.Length();
		if (length < 1.0e-3f)
			continue;
		direction /= length;

		float wanted_speed = inWantedVelocity.Dot(direction);
		float body_speed = bodies.GetPointVelocity(contact.mBodyB, contact.mPosition).Dot(direction);
		float missing_speed = wanted_speed - body_speed;
		float inverse_mass = 0.0f;
		{
			BodyLockRead lock(mSystem.GetBodyLockInterface(), contact.mBodyB);
			if (lock.Succeeded())
				inverse_mass = lock.GetBody().GetMotionProperties()->GetInverseMass();
		}
		if (wanted_speed <= 0.0f || missing_speed <= 0.0f || inverse_mass <= 0.0f)
			continue;

		float impulse = min(missing_speed / inverse_mass, mConfig.pushStrength * inDeltaTime);
		bodies.AddImpulse(contact.mBodyB, impulse * direction, contact.mPosition);
		pushed[num_pushed++] = contact.mBodyB;
	}
}

void Player::Tick(const PlayerInput &inInput, float inDeltaTime)
{
	if (mConfigDirty)
		ApplyConfig();

	const MovementConfig &cfg = mConfig;
	const float dt = inDeltaTime;
	const RVec3 old_position = mCharacter->GetPosition();

	// ---- Stance -------------------------------------------------------------------------------
	// The collision shape switches at once (shrinking is always safe, growing needs head room).
	// Speed and eye height blend over the stance change time.
	mStandBlocked = false;
	if (inInput.crouch && !mCrouched)
	{
		if (TrySetShape(mCrouchingShape))
			mCrouched = true;
	}
	else if (!inInput.crouch && mCrouched)
	{
		if (TrySetShape(mStandingShape))
			mCrouched = false;
		else
			mStandBlocked = true;
	}
	float stance_step = cfg.stanceTime > 0.0f? dt / cfg.stanceTime : 1.0f;
	mStance = mCrouched? min(mStance + stance_step, 1.0f) : max(mStance - stance_step, 0.0f);

	// ---- Ground -------------------------------------------------------------------------------
	mCharacter->UpdateGroundVelocity();
	const Vec3 ground_velocity = mCharacter->GetGroundVelocity();
	const Vec3 linear_velocity = mCharacter->GetLinearVelocity();
	const float vertical_speed = linear_velocity.GetY();
	const CharacterBase::EGroundState ground_state = mCharacter->GetGroundState();
	const bool moving_towards_ground = (vertical_speed - ground_velocity.GetY()) < 0.1f;
	mOnGround = ground_state == CharacterBase::EGroundState::OnGround && moving_towards_ground;

	mLandingImpact = 0.0f;
	if (mOnGround)
	{
		if (!mWasOnGround)
		{
			// Just landed: carry on relative to whatever we landed on
			mHorizontalVelocity -= Horizontal(ground_velocity);
			mLandingImpact = max(-mLastAirVerticalSpeed, 0.0f);
			if (mLandingImpact >= cfg.hardLandingSpeed)
				mLandSlowTimer = cfg.landingSlowTime;
		}
		mTimeSinceGround = 0.0f;
		mJumpedSinceGround = false;
	}
	else
		mTimeSinceGround += dt;

	// ---- Intent -------------------------------------------------------------------------------
	Vec3 move(inInput.moveX, 0.0f, inInput.moveY);
	float move_length = move.Length();
	if (move_length > 1.0f)
	{
		move /= move_length;
		move_length = 1.0f;
	}
	const bool has_input = move_length > 0.01f;

	const float sin_yaw = Sin(inInput.yaw), cos_yaw = Cos(inInput.yaw);
	const Vec3 forward(-sin_yaw, 0.0f, -cos_yaw);
	const Vec3 right(cos_yaw, 0.0f, -sin_yaw);
	const Vec3 wish = right * move.GetX() + forward * move.GetZ();

	// Sprint works forward only, drains stamina, and stops on crouch or backpedal
	const bool sprint_allowed = inInput.sprint && !mCrouched && move.GetZ() > 0.5f && !mExhausted && mStamina > 0.0f;
	if (mSprinting)
		mSprinting = sprint_allowed;
	else
		mSprinting = sprint_allowed && mOnGround;

	if (mSprinting)
	{
		mStamina -= dt / cfg.staminaDrainTime;
		if (mStamina <= 0.0f)
		{
			mStamina = 0.0f;
			mSprinting = false;
			mExhausted = true;			// must let go of sprint and catch some breath first
		}
	}
	else
	{
		mStamina = min(mStamina + dt / cfg.staminaRecoverTime, 1.0f);
		if (mStamina >= 0.25f && !inInput.sprint)
			mExhausted = false;
	}

	float max_speed;
	if (mSprinting)
		max_speed = cfg.sprintSpeed;
	else if (inInput.walk && !mCrouched)
		max_speed = min(cfg.walkSpeed, Lerp(cfg.jogSpeed, cfg.crouchSpeed, mStance));
	else
		max_speed = Lerp(cfg.jogSpeed, cfg.crouchSpeed, mStance);

	// A hard landing briefly cuts speed
	if (mLandSlowTimer > 0.0f)
	{
		float recovered = cfg.landingSlowTime > 0.0f? 1.0f - mLandSlowTimer / cfg.landingSlowTime : 1.0f;
		max_speed *= Lerp(cfg.landingSlowFactor, 1.0f, recovered);
		mLandSlowTimer -= dt;
	}

	const Vec3 target_velocity = wish * max_speed;

	// ---- Horizontal velocity: inertia on the ground, a nudge in the air ------------------------
	const float acceleration = cfg.jogSpeed / max(cfg.accelTime, 1.0e-3f);
	const float deceleration = cfg.jogSpeed / max(cfg.decelTime, 1.0e-3f);
	if (mOnGround)
	{
		bool braking = !has_input || mHorizontalVelocity.Length() > max_speed + 0.01f;
		mHorizontalVelocity = MoveToward(mHorizontalVelocity, target_velocity, (braking? deceleration : acceleration) * dt);
	}
	else if (has_input)
	{
		// Keep take-off momentum, steer a little, never gain speed from air control alone
		float speed_before = mHorizontalVelocity.Length();
		mHorizontalVelocity = MoveToward(mHorizontalVelocity, target_velocity, acceleration * cfg.airControl * dt);
		float speed_after = mHorizontalVelocity.Length();
		float speed_cap = max(speed_before, cfg.jogSpeed * cfg.airControl);
		if (speed_after > speed_cap)
			mHorizontalVelocity *= speed_cap / speed_after;
	}

	// ---- Vertical velocity and jumping ---------------------------------------------------------
	if (inInput.jump && !mPrevJump)
		mJumpBuffer = cfg.jumpBufferTime + dt;
	mPrevJump = inInput.jump;
	mJumpBuffer = max(mJumpBuffer - dt, 0.0f);

	const bool can_jump = !mCrouched && !mJumpedSinceGround && (mOnGround || (mTimeSinceGround <= cfg.coyoteTime && vertical_speed <= 0.1f));
	const bool jump_now = mJumpBuffer > 0.0f && can_jump;

	Vec3 new_velocity;
	if (mOnGround)
		new_velocity = ground_velocity;								// ride lifts and movers
	else
		new_velocity = Vec3(0.0f, vertical_speed, 0.0f);

	const Vec3 gravity(0.0f, -cfg.gravity, 0.0f);
	if (jump_now)
	{
		// Half a step of gravity on take-off makes the apex land on the configured height
		float jump_speed = sqrt(2.0f * cfg.gravity * cfg.jumpHeight);
		if (mOnGround)
			mHorizontalVelocity += Horizontal(ground_velocity);		// keep the platform's push when leaving it
		new_velocity = Vec3(0.0f, (mOnGround? ground_velocity.GetY() : 0.0f) + jump_speed + 0.5f * cfg.gravity * dt, 0.0f);
		mJumpBuffer = 0.0f;
		mJumpedSinceGround = true;
		mOnGround = false;
	}
	new_velocity += gravity * dt;

	// Input may not push the player up a slope that is too steep
	Vec3 desired_horizontal = mCharacter->CancelVelocityTowardsSteepSlopes(mHorizontalVelocity);
	new_velocity += desired_horizontal;

	mAllowSliding = !mOnGround || desired_horizontal.LengthSq() > 1.0e-4f;
	if (!mOnGround)
		mLastAirVerticalSpeed = new_velocity.GetY();

	mCharacter->SetLinearVelocity(new_velocity);

	// ---- Collide and move ----------------------------------------------------------------------
	CharacterVirtual::ExtendedUpdateSettings update_settings;
	update_settings.mStickToFloorStepDown = Vec3(0.0f, -max(cfg.stepHeight, 0.1f) - 0.1f, 0.0f);
	update_settings.mWalkStairsStepUp = Vec3(0.0f, cfg.stepHeight, 0.0f);
	mCharacter->ExtendedUpdate(dt,
		gravity,
		update_settings,
		mSystem.GetDefaultBroadPhaseLayerFilter(cLayer),
		mSystem.GetDefaultLayerFilter(cLayer),
		BodyFilter(),
		ShapeFilter(),
		mAllocator);

	PushLooseBodies(target_velocity, dt);

	// ---- Afterwards ----------------------------------------------------------------------------
	mMeasuredVelocity = Vec3(mCharacter->GetPosition() - old_position) / dt;
	const Vec3 measured_relative = Horizontal(mMeasuredVelocity - (mOnGround? ground_velocity : Vec3::sZero()));

	if (!mOnGround)
	{
		// In the air the collision result is the truth: hitting a wall costs the momentum
		mHorizontalVelocity = Horizontal(mCharacter->GetLinearVelocity());
		mBlockedTicks = 0;
	}
	else
	{
		// On the ground, running into a wall should not store up speed
		float wanted = mHorizontalVelocity.Length();
		if (wanted > 0.5f && measured_relative.Length() < 0.3f * wanted)
		{
			if (++mBlockedTicks >= 4)
			{
				mHorizontalVelocity = measured_relative;
				mBlockedTicks = 0;
			}
		}
		else
			mBlockedTicks = 0;
	}
	mWasOnGround = mOnGround;

	// State for the readout
	if (jump_now || !mCharacter->IsSupported())
		mState = MoveState::Air;
	else if (mCharacter->GetGroundState() == CharacterBase::EGroundState::OnSteepGround)
		mState = MoveState::Sliding;
	else if (mCrouched)
		mState = MoveState::Crouch;
	else if (measured_relative.Length() < 0.1f)
		mState = MoveState::Idle;
	else if (mSprinting)
		mState = MoveState::Sprint;
	else if (inInput.walk)
		mState = MoveState::Walk;
	else
		mState = MoveState::Jog;
}

} // namespace fps
