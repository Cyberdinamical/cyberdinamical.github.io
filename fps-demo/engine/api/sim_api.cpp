// Flat C interface to the simulation. The browser calls these functions on the
// WebAssembly build; a native front end can call the same ones or use fps::Sim
// directly.
#include "../sim/Sim.h"

#include <memory>
#include <vector>

#ifdef __EMSCRIPTEN__
	#include <emscripten/emscripten.h>
	#define FPS_API extern "C" EMSCRIPTEN_KEEPALIVE
#else
	#define FPS_API extern "C"
#endif

using namespace JPH;
using namespace fps;

namespace {

std::unique_ptr<Sim> sSim;
MovementConfig sConfig;					// survives a reset so tuning is kept
std::vector<float> sBoxDesc;
std::vector<float> sBoxTransforms;
float sPlayerState[24];
float sScratch[4];

enum Buttons : int
{
	ButtonJump = 1,
	ButtonSprint = 2,
	ButtonCrouch = 4,
	ButtonWalk = 8,
};

void Put(float *outDest, Vec3Arg inV)
{
	outDest[0] = inV.GetX();
	outDest[1] = inV.GetY();
	outDest[2] = inV.GetZ();
}

} // namespace

/// Create the world, or recreate it from scratch. Tuning values are kept.
FPS_API void sim_reset()
{
	sSim.reset();
	sSim = std::make_unique<Sim>();
	sSim->GetConfig() = sConfig;
	sSim->OnConfigChanged();
}

FPS_API float sim_time_step()
{
	return Sim::cTimeStep;
}

/// Advance one fixed step with this input command
FPS_API void sim_step(float inMoveX, float inMoveY, float inYaw, int inButtons)
{
	PlayerInput input;
	input.moveX = inMoveX;
	input.moveY = inMoveY;
	input.yaw = inYaw;
	input.jump = (inButtons & ButtonJump) != 0;
	input.sprint = (inButtons & ButtonSprint) != 0;
	input.crouch = (inButtons & ButtonCrouch) != 0;
	input.walk = (inButtons & ButtonWalk) != 0;
	sSim->Step(input);
}

/// 24 floats: position xyz, velocity xyz, eye height, stance, stamina, on ground, state, horizontal speed,
/// ground normal xyz, landing impact, crouched, sprinting, stand blocked, tick, capsule height, radius
FPS_API const float *sim_player_state()
{
	const Player &player = sSim->GetPlayer();
	float *s = sPlayerState;
	Put(s + 0, Vec3(player.GetPosition()));
	Put(s + 3, player.GetVelocity());
	s[6] = player.GetEyeHeight();
	s[7] = player.GetStance();
	s[8] = player.GetStamina();
	s[9] = player.IsOnGround()? 1.0f : 0.0f;
	s[10] = float(int(player.GetState()));
	s[11] = player.GetHorizontalSpeed();
	Put(s + 12, player.IsOnGround()? player.GetGroundNormal() : Vec3::sZero());
	s[15] = player.GetLandingImpact();
	s[16] = player.IsCrouched()? 1.0f : 0.0f;
	s[17] = player.IsSprinting()? 1.0f : 0.0f;
	s[18] = player.IsStandBlocked()? 1.0f : 0.0f;
	s[19] = float(sSim->GetTick());
	s[20] = player.GetCapsuleHeight();
	s[21] = sSim->GetConfig().radius;
	return s;
}

FPS_API void sim_teleport_to_spawn(int inIndex)
{
	sSim->TeleportToSpawn(inIndex);
}

// ---- Level ------------------------------------------------------------------------------------

FPS_API int sim_box_count()
{
	return int(sSim->GetLevel().boxes.size());
}

/// 6 floats per box: kind, area, half extents xyz, mass
FPS_API const float *sim_box_desc()
{
	const Level &level = sSim->GetLevel();
	sBoxDesc.resize(level.boxes.size() * 6);
	for (size_t i = 0; i < level.boxes.size(); ++i)
	{
		const LevelBox &box = level.boxes[i];
		float *d = &sBoxDesc[i * 6];
		d[0] = float(int(box.kind));
		d[1] = float(box.area);
		Put(d + 2, box.half);
		d[5] = box.mass;
	}
	return sBoxDesc.data();
}

/// 7 floats per box: position xyz, rotation quaternion xyzw
FPS_API const float *sim_box_transforms()
{
	const Level &level = sSim->GetLevel();
	sBoxTransforms.resize(level.boxes.size() * 7);
	for (size_t i = 0; i < level.boxes.size(); ++i)
	{
		RVec3 position;
		Quat rotation;
		sSim->GetBoxTransform(int(i), position, rotation);
		float *t = &sBoxTransforms[i * 7];
		Put(t, Vec3(position));
		t[3] = rotation.GetX();
		t[4] = rotation.GetY();
		t[5] = rotation.GetZ();
		t[6] = rotation.GetW();
	}
	return sBoxTransforms.data();
}

FPS_API int sim_label_count()						{ return int(sSim->GetLevel().labels.size()); }
FPS_API const char *sim_label_text(int inIndex)		{ return sSim->GetLevel().labels[inIndex].text.c_str(); }
FPS_API int sim_label_is_title(int inIndex)			{ return sSim->GetLevel().labels[inIndex].title? 1 : 0; }
FPS_API int sim_label_box(int inIndex)				{ return sSim->GetLevel().labels[inIndex].box; }
FPS_API int sim_label_area(int inIndex)				{ return sSim->GetLevel().labels[inIndex].area; }
FPS_API const float *sim_label_pos(int inIndex)		{ Put(sScratch, sSim->GetLevel().labels[inIndex].pos); return sScratch; }

FPS_API int sim_spawn_count()						{ return int(sSim->GetLevel().spawns.size()); }
FPS_API const char *sim_spawn_name(int inIndex)		{ return sSim->GetLevel().spawns[inIndex].name.c_str(); }
FPS_API float sim_spawn_yaw(int inIndex)			{ return sSim->GetLevel().spawns[inIndex].yaw; }

// ---- Tuning -----------------------------------------------------------------------------------

FPS_API int sim_param_count()						{ int n; GetParams(n); return n; }
FPS_API const char *sim_param_name(int inIndex)		{ int n; return GetParams(n)[inIndex].name; }
FPS_API const char *sim_param_label(int inIndex)	{ int n; return GetParams(n)[inIndex].label; }
FPS_API const char *sim_param_unit(int inIndex)		{ int n; return GetParams(n)[inIndex].unit; }
FPS_API float sim_param_default(int inIndex)		{ int n; return GetParams(n)[inIndex].def; }
FPS_API float sim_param_min(int inIndex)			{ int n; return GetParams(n)[inIndex].min; }
FPS_API float sim_param_max(int inIndex)			{ int n; return GetParams(n)[inIndex].max; }
FPS_API float sim_param_get(int inIndex)			{ int n; return sConfig.*(GetParams(n)[inIndex].member); }

FPS_API void sim_param_set(int inIndex, float inValue)
{
	int n;
	const ParamInfo &param = GetParams(n)[inIndex];
	sConfig.*(param.member) = min(max(inValue, param.min), param.max);
	if (sSim != nullptr)
	{
		sSim->GetConfig() = sConfig;
		sSim->OnConfigChanged();
	}
}
