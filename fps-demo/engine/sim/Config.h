// Movement tuning values.
//
// Every value lives in one table so that the C++ struct, the browser tuning
// panel and the tests can never drift apart. The defaults are the plan's
// "in between Call of Duty and a military sim" starting points.
#pragma once

// X(field, default, min, max, unit, label)
#define FPS_MOVEMENT_PARAMS(X) \
	X(walkSpeed,        1.5f,  0.5f,  4.0f,  "m/s",  "Slow walk speed") \
	X(jogSpeed,         3.8f,  1.0f,  8.0f,  "m/s",  "Jog speed (default)") \
	X(sprintSpeed,      6.0f,  2.0f, 12.0f,  "m/s",  "Sprint speed") \
	X(crouchSpeed,      1.8f,  0.5f,  4.0f,  "m/s",  "Crouch walk speed") \
	X(accelTime,        0.25f, 0.02f, 1.5f,  "s",    "Time to reach jog speed") \
	X(decelTime,        0.20f, 0.02f, 1.5f,  "s",    "Time to stop from jog") \
	X(jumpHeight,       0.50f, 0.1f,  2.0f,  "m",    "Jump height") \
	X(gravity,          9.81f, 1.0f, 30.0f,  "m/s2", "Gravity") \
	X(airControl,       0.20f, 0.0f,  1.0f,  "x",    "Air control (share of ground acceleration)") \
	X(stanceTime,       0.30f, 0.05f, 1.0f,  "s",    "Stance change time") \
	X(stepHeight,       0.40f, 0.0f,  1.0f,  "m",    "Maximum step height") \
	X(maxSlopeDeg,     45.0f, 10.0f, 80.0f,  "deg",  "Maximum walkable slope") \
	X(staminaDrainTime, 8.0f,  1.0f, 60.0f,  "s",    "Sprint stamina: time to drain") \
	X(staminaRecoverTime, 5.0f, 0.5f, 60.0f, "s",    "Sprint stamina: time to recover") \
	X(coyoteTime,       0.10f, 0.0f,  0.5f,  "s",    "Grace window after leaving a ledge") \
	X(jumpBufferTime,   0.10f, 0.0f,  0.5f,  "s",    "Early jump press window") \
	X(hardLandingSpeed, 4.5f,  1.0f, 20.0f,  "m/s",  "Hard landing: impact speed") \
	X(landingSlowFactor, 0.5f, 0.1f,  1.0f,  "x",    "Hard landing: speed multiplier") \
	X(landingSlowTime,  0.35f, 0.0f,  2.0f,  "s",    "Hard landing: recovery time") \
	X(pushStrength,   400.0f,  0.0f, 5000.0f, "N",   "Maximum push force on loose objects") \
	X(standHeight,      1.80f, 1.2f,  2.2f,  "m",    "Standing height") \
	X(crouchHeight,     1.20f, 0.7f,  1.6f,  "m",    "Crouched height") \
	X(radius,           0.30f, 0.15f, 0.5f,  "m",    "Body radius") \
	X(standEye,         1.65f, 1.0f,  2.1f,  "m",    "Eye height, standing") \
	X(crouchEye,        1.05f, 0.5f,  1.5f,  "m",    "Eye height, crouched")

namespace fps {

struct MovementConfig
{
#define X(field, def, mn, mx, unit, label) float field = def;
	FPS_MOVEMENT_PARAMS(X)
#undef X
};

struct ParamInfo
{
	const char *name;
	const char *label;
	const char *unit;
	float def, min, max;
	float MovementConfig::*member;
};

inline const ParamInfo *GetParams(int &outCount)
{
	static const ParamInfo sParams[] = {
#define X(field, def, mn, mx, unit, label) { #field, label, unit, def, mn, mx, &MovementConfig::field },
		FPS_MOVEMENT_PARAMS(X)
#undef X
	};
	outCount = int(sizeof(sParams) / sizeof(sParams[0]));
	return sParams;
}

} // namespace fps
