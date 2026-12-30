// The movement gym: one graybox test level built from boxes and ramps in code.
// Each area isolates one movement behaviour. The level is plain data so that
// any renderer (browser now, native later) can draw exactly what physics uses.
#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Math/Quat.h>

#include <string>
#include <vector>

namespace fps {

enum class BoxKind : int
{
	Static = 0,		// never moves
	Kinematic = 1,	// moves on a fixed path (lift, sideways mover)
	Dynamic = 2,	// loose object the player can push
	Decor = 3,		// drawn only, no collision (floor markings)
};

enum Area : int
{
	AreaGeneral = 0,
	AreaSprint,
	AreaStairs,
	AreaRamps,
	AreaTunnel,
	AreaGaps,
	AreaSlalom,
	AreaPlatforms,
	AreaCrates,
	AreaCount
};

struct LevelBox
{
	JPH::Vec3	pos;
	JPH::Quat	rot = JPH::Quat::sIdentity();
	JPH::Vec3	half;
	BoxKind		kind = BoxKind::Static;
	int			area = AreaGeneral;
	float		mass = 0.0f;							// Dynamic only

	// Kinematic only: pos + axis * amplitude * 0.5 * (1 - cos(2 pi t / period))
	JPH::Vec3	moveAxis = JPH::Vec3::sZero();
	float		moveDistance = 0.0f;
	float		movePeriod = 1.0f;
};

struct LevelLabel
{
	std::string	text;
	JPH::Vec3	pos;
	int			area = AreaGeneral;
	bool		title = false;							// area title (drawn larger)
	int			box = -1;								// when set, pos is an offset from this box and the label follows it
};

struct LevelSpawn
{
	std::string	name;
	JPH::Vec3	pos;
	float		yaw = 0.0f;								// 0 looks down -Z, positive turns left
};

struct Level
{
	std::vector<LevelBox>	boxes;
	std::vector<LevelLabel>	labels;
	std::vector<LevelSpawn>	spawns;						// index 0 is the start, 1..8 match the areas

	// Named box indices that tests and gameplay code refer to
	int		lift = -1;
	int		mover = -1;
	int		crate10 = -1, crate50 = -1, crate500 = -1;

	// Layout facts used by the tests
	static constexpr int	cNumFlights = 5;
	static constexpr int	cNumRamps = 5;
	static constexpr int	cStepsPerFlight = 8;
	float	flightStep[cNumFlights] = { 0.15f, 0.20f, 0.30f, 0.40f, 0.50f };
	float	flightX[cNumFlights] = {};
	float	rampDeg[cNumRamps] = { 15.0f, 30.0f, 40.0f, 50.0f, 60.0f };
	float	rampX[cNumRamps] = {};
	float	rampHeight = 3.0f;
	float	stairsStartZ = -8.0f;
	float	rampsStartZ = -8.0f;
	float	tunnelX = 9.0f, tunnelZ0 = 6.0f, tunnelZ1 = 12.0f, tunnelCeiling = 1.3f;
};

/// Build the movement gym
Level BuildGym();

} // namespace fps
