// Headless movement checks. They run the same simulation as the demo without a
// window and verify the numbers from the movement plan.
#include "../sim/Sim.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>

using namespace JPH;
using namespace fps;

namespace {

int sFailures = 0;
int sChecks = 0;

void Check(bool inCondition, const char *inFormat, ...)
{
	char message[256];
	va_list args;
	va_start(args, inFormat);
	vsnprintf(message, sizeof(message), inFormat, args);
	va_end(args);
	++sChecks;
	if (!inCondition)
		++sFailures;
	printf("  [%s] %s\n", inCondition? "pass" : "FAIL", message);
}

constexpr float cDt = Sim::cTimeStep;
constexpr float cFacingNegZ = 0.0f;
constexpr float cFacingPosZ = JPH_PI;

PlayerInput Forward(float inYaw)
{
	PlayerInput input;
	input.moveY = 1.0f;
	input.yaw = inYaw;
	return input;
}

/// Step for a number of seconds, optionally calling a function after every step
void Run(Sim &ioSim, const PlayerInput &inInput, float inSeconds, const std::function<void()> &inAfterStep = nullptr)
{
	int steps = int(std::lround(inSeconds / cDt));
	for (int i = 0; i < steps; ++i)
	{
		ioSim.Step(inInput);
		if (inAfterStep)
			inAfterStep();
	}
}

void Settle(Sim &ioSim, float inYaw = 0.0f)
{
	PlayerInput idle;
	idle.yaw = inYaw;
	Run(ioSim, idle, 0.5f);
}

Vec3 Pos(const Sim &inSim)
{
	return Vec3(inSim.GetPlayer().GetPosition());
}

void TestSpeeds()
{
	printf("Top speeds on the sprint lane\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();

	struct Mode { const char *name; float expected; bool sprint, crouch, walk; };
	const Mode modes[] = {
		{ "jog", cfg.jogSpeed, false, false, false },
		{ "sprint", cfg.sprintSpeed, true, false, false },
		{ "crouch walk", cfg.crouchSpeed, false, true, false },
		{ "slow walk", cfg.walkSpeed, false, false, true },
	};
	for (const Mode &mode : modes)
	{
		sim.TeleportToSpawn(AreaSprint);
		Settle(sim);
		PlayerInput input = Forward(cFacingNegZ);
		input.sprint = mode.sprint;
		input.crouch = mode.crouch;
		input.walk = mode.walk;
		Run(sim, input, 3.0f);
		float speed = sim.GetPlayer().GetHorizontalSpeed();
		Check(std::fabs(speed - mode.expected) <= 0.02f * mode.expected, "%s speed %.3f m/s, expected %.2f within 2%%", mode.name, speed, mode.expected);
		Settle(sim);
		Settle(sim);
	}
}

void TestAcceleration()
{
	printf("Inertia\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();
	sim.TeleportToSpawn(AreaSprint);
	Settle(sim);

	float time = 0.0f, reached = -1.0f;
	Run(sim, Forward(cFacingNegZ), 1.0f, [&] {
		time += cDt;
		if (reached < 0.0f && sim.GetPlayer().GetHorizontalSpeed() >= 0.99f * cfg.jogSpeed)
			reached = time;
	});
	Check(std::fabs(reached - cfg.accelTime) <= 2.5f * cDt, "reached jog speed after %.3f s, expected %.2f s", reached, cfg.accelTime);

	time = 0.0f;
	float stopped = -1.0f;
	Vec3 start = Pos(sim);
	PlayerInput idle;
	Run(sim, idle, 1.0f, [&] {
		time += cDt;
		if (stopped < 0.0f && sim.GetPlayer().GetHorizontalSpeed() <= 0.02f)
			stopped = time;
	});
	Check(std::fabs(stopped - cfg.decelTime) <= 2.5f * cDt, "stopped from jog after %.3f s, expected %.2f s", stopped, cfg.decelTime);
	float distance = (Pos(sim) - start).Length();
	Check(distance > 0.2f && distance < 0.6f, "stopping distance from jog %.2f m", distance);
}

void TestJump()
{
	printf("Jump\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();
	sim.TeleportToSpawn(AreaSprint);
	Settle(sim);

	float ground = Pos(sim).GetY(), apex = ground;
	PlayerInput jump;
	jump.jump = true;
	Run(sim, jump, 1.5f, [&] { apex = max(apex, Pos(sim).GetY()); });
	Check(std::fabs((apex - ground) - cfg.jumpHeight) <= 0.02f, "jump apex %.3f m, expected %.2f m within 2 cm", apex - ground, cfg.jumpHeight);
	Check(sim.GetPlayer().IsOnGround() && std::fabs(Pos(sim).GetY() - ground) < 0.01f, "lands back on the ground and holding jump does not bounce");

	// Momentum is kept in the air without input
	sim.TeleportToSpawn(AreaSprint);
	Settle(sim);
	PlayerInput run = Forward(cFacingNegZ);
	run.sprint = true;
	Run(sim, run, 2.0f);
	float takeoff_speed = sim.GetPlayer().GetHorizontalSpeed();
	PlayerInput run_jump = run;
	run_jump.jump = true;
	sim.Step(run_jump);
	PlayerInput idle;
	Run(sim, idle, 0.3f);
	float air_speed = sim.GetPlayer().GetHorizontalSpeed();
	Check(!sim.GetPlayer().IsOnGround() && std::fabs(air_speed - takeoff_speed) < 0.05f, "keeps take-off momentum in the air: %.2f m/s after leaving at %.2f m/s", air_speed, takeoff_speed);

	// Air control can only nudge
	PlayerInput back;
	back.moveY = -1.0f;
	Run(sim, back, 0.2f);
	float nudged = sim.GetPlayer().GetHorizontalSpeed();
	Check(nudged < air_speed && nudged > air_speed - 1.0f, "air control only nudges: %.2f m/s after 0.2 s of opposite input", nudged);
}

void TestStairs()
{
	printf("Stairs\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();
	const Level &level = sim.GetLevel();
	for (int f = 0; f < Level::cNumFlights; ++f)
	{
		float step = level.flightStep[f];
		float top = step * float(Level::cStepsPerFlight);
		sim.Teleport(RVec3(level.flightX[f], 0.0f, level.stairsStartZ + 2.0f));
		Settle(sim);
		// Walk until the middle of the landing behind the flight, or give up after 8 s
		float landing_z = level.stairsStartZ - 0.5f * float(Level::cStepsPerFlight) - 1.5f;
		for (int i = 0; i < 480 && Pos(sim).GetZ() > landing_z; ++i)
			sim.Step(Forward(cFacingNegZ));
		float height = Pos(sim).GetY();
		if (step <= cfg.stepHeight + 1.0e-4f)
			Check(std::fabs(height - top) < 0.02f, "climbs the %.2f m steps (reached %.2f of %.2f m)", step, height, top);
		else
			Check(height < 0.05f, "cannot climb the %.2f m steps (stayed at %.2f m)", step, height);
	}
}

void TestRamps()
{
	printf("Ramps\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();
	const Level &level = sim.GetLevel();
	for (int r = 0; r < Level::cNumRamps; ++r)
	{
		float angle = level.rampDeg[r];
		sim.Teleport(RVec3(level.rampX[r], 0.0f, level.rampsStartZ + 2.0f));
		Settle(sim);
		PlayerInput input = Forward(cFacingNegZ);
		input.sprint = true;				// a run-up must not help either
		// Run until the middle of the platform behind the ramp, or give up after 8 s
		float platform_z = level.rampsStartZ - level.rampHeight / Tan(DegreesToRadians(angle)) - 1.5f;
		float highest = 0.0f;
		for (int i = 0; i < 480 && Pos(sim).GetZ() > platform_z; ++i)
		{
			sim.Step(input);
			highest = max(highest, Pos(sim).GetY());
		}
		float height = Pos(sim).GetY();
		if (angle <= cfg.maxSlopeDeg)
			Check(std::fabs(height - level.rampHeight) < 0.03f, "walks up the %.0f degree ramp (reached %.2f m)", angle, height);
		else
			Check(highest < 0.6f * level.rampHeight && height < 0.5f, "cannot climb the %.0f degree ramp (highest %.2f m, ends at %.2f m)", angle, highest, height);
	}

	// Standing still on a walkable slope does not creep
	sim.Teleport(RVec3(level.rampX[2], 0.0f, level.rampsStartZ + 2.0f));
	Settle(sim);
	Run(sim, Forward(cFacingNegZ), 1.5f);
	PlayerInput idle;
	Run(sim, idle, 0.5f);
	Vec3 rest = Pos(sim);
	Run(sim, idle, 3.0f);
	Check(rest.GetY() > 0.3f && (Pos(sim) - rest).Length() < 0.01f, "stands still on the 40 degree ramp without sliding (moved %.3f m)", (Pos(sim) - rest).Length());
}

void TestTunnel()
{
	printf("Crouch and the low tunnel\n");
	Sim sim;
	const Level &level = sim.GetLevel();
	const float mid = 0.5f * (level.tunnelZ0 + level.tunnelZ1);

	// Standing: blocked at the entrance
	sim.TeleportToSpawn(AreaTunnel);
	Settle(sim, cFacingPosZ);
	Run(sim, Forward(cFacingPosZ), 3.0f);
	Check(Pos(sim).GetZ() < level.tunnelZ0, "cannot enter the tunnel standing (stopped at z = %.2f, entrance at %.2f)", Pos(sim).GetZ(), level.tunnelZ0);

	// Crouched: walk in to the middle
	sim.TeleportToSpawn(AreaTunnel);
	Settle(sim, cFacingPosZ);
	PlayerInput crouch_walk = Forward(cFacingPosZ);
	crouch_walk.crouch = true;
	for (int i = 0; i < 1200 && Pos(sim).GetZ() < mid; ++i)
		sim.Step(crouch_walk);
	Check(Pos(sim).GetZ() >= mid, "enters the tunnel crouched");

	// Let go of crouch inside: must stay down
	PlayerInput idle;
	idle.yaw = cFacingPosZ;
	Run(sim, idle, 1.0f);
	Check(sim.GetPlayer().IsCrouched() && sim.GetPlayer().IsStandBlocked(), "cannot stand up inside the tunnel");
	Check(std::fabs(sim.GetPlayer().GetEyeHeight() - sim.GetConfig().crouchEye) < 1.0e-3f, "eye stays at crouch height %.2f m", sim.GetPlayer().GetEyeHeight());

	// Walk out without holding crouch: stands up once clear
	for (int i = 0; i < 1200 && Pos(sim).GetZ() < level.tunnelZ1 + 1.0f; ++i)
		sim.Step(Forward(cFacingPosZ));
	Run(sim, idle, 0.5f);
	Check(!sim.GetPlayer().IsCrouched() && sim.GetPlayer().GetStance() == 0.0f, "stands up after leaving the tunnel");
}

void TestStamina()
{
	printf("Sprint stamina\n");
	Sim sim;
	const MovementConfig &cfg = sim.GetConfig();
	sim.TeleportToSpawn(AreaSprint);
	Settle(sim);

	PlayerInput sprint = Forward(cFacingNegZ);
	sprint.sprint = true;
	float time = 0.0f, ended = -1.0f;
	Run(sim, sprint, cfg.staminaDrainTime + 2.0f, [&] {
		time += cDt;
		if (ended < 0.0f && time > 1.0f && !sim.GetPlayer().IsSprinting())
			ended = time;
	});
	Check(std::fabs(ended - cfg.staminaDrainTime) < 0.1f, "sprint ends when stamina runs out after %.2f s, expected %.1f s", ended, cfg.staminaDrainTime);
	Check(std::fabs(sim.GetPlayer().GetHorizontalSpeed() - cfg.jogSpeed) < 0.02f * cfg.jogSpeed, "falls back to jog speed (%.2f m/s) while the key is still held", sim.GetPlayer().GetHorizontalSpeed());

	PlayerInput idle;
	Run(sim, idle, cfg.staminaRecoverTime + 0.1f);
	Check(sim.GetPlayer().GetStamina() >= 0.999f, "stamina recovers fully in %.1f s", cfg.staminaRecoverTime);

	// Sprint needs forward movement
	PlayerInput back;
	back.moveY = -1.0f;
	back.sprint = true;
	Run(sim, back, 1.0f);
	Check(!sim.GetPlayer().IsSprinting() && sim.GetPlayer().GetHorizontalSpeed() < cfg.jogSpeed * 1.02f, "cannot sprint backwards");
}

void TestPlatforms()
{
	printf("Moving platforms\n");
	Sim sim;
	const Level &level = sim.GetLevel();
	PlayerInput idle;

	for (int which = 0; which < 2; ++which)
	{
		int box = which == 0? level.mover : level.lift;
		const char *name = which == 0? "sideways mover" : "lift";
		RVec3 platform;
		Quat rotation;
		sim.GetBoxTransform(box, platform, rotation);
		sim.Teleport(platform + RVec3(0.3f, level.boxes[box].half.GetY() + 0.02f, -0.2f));
		Run(sim, idle, 0.5f);
		sim.GetBoxTransform(box, platform, rotation);
		Vec3 offset = Pos(sim) - Vec3(platform);
		Vec3 start = Pos(sim);

		float worst = 0.0f;
		Run(sim, idle, 12.0f, [&] {
			sim.GetBoxTransform(box, platform, rotation);
			worst = max(worst, (Pos(sim) - Vec3(platform) - offset).Length());
		});
		float travelled = 0.0f;
		Run(sim, idle, 6.0f, [&] { travelled = max(travelled, (Pos(sim) - start).Length()); });
		Check(worst < 0.05f && travelled > 2.0f, "rides the %s without input: drifted %.3f m while it carried the player %.1f m", name, worst, travelled);
	}
}

void TestCrates()
{
	printf("Pushing crates\n");
	Sim sim;
	const Level &level = sim.GetLevel();
	struct Crate { int box; bool movable; };
	const Crate crates[] = { { level.crate10, true }, { level.crate50, true }, { level.crate500, false } };
	float walked[3] = {};
	int index = 0;
	for (const Crate &crate : crates)
	{
		const LevelBox &box = level.boxes[crate.box];
		sim.Teleport(RVec3(box.pos.GetX(), 0.0f, box.pos.GetZ() - box.half.GetZ() - 1.5f));
		Settle(sim, cFacingPosZ);
		Run(sim, Forward(cFacingPosZ), 3.0f);
		RVec3 position;
		Quat rotation;
		sim.GetBoxTransform(crate.box, position, rotation);
		float moved = (Vec3(position) - box.pos).Length();
		walked[index++] = Pos(sim).GetZ() - (box.pos.GetZ() - box.half.GetZ() - 1.5f);
		if (crate.movable)
			Check(moved > 0.5f, "pushes the %.0f kg crate (moved %.2f m in 3 s)", box.mass, moved);
		else
			Check(moved < 0.02f, "cannot shove the %.0f kg crate (moved %.3f m)", box.mass, moved);
	}
	Check(walked[1] < walked[0] - 1.0f && walked[2] < 1.5f, "heavier crates hold the player back: walked %.1f m behind 10 kg, %.1f m behind 50 kg, %.1f m against 500 kg", walked[0], walked[1], walked[2]);
}

void TestDeterminism()
{
	printf("Replay\n");
	Vec3 results[2];
	for (int run = 0; run < 2; ++run)
	{
		Sim sim;
		sim.TeleportToSpawn(AreaCrates);
		uint32 seed = 12345;
		PlayerInput input;
		input.yaw = cFacingPosZ;
		for (int tick = 0; tick < 60 * 40; ++tick)
		{
			if (tick % 20 == 0)
			{
				seed = seed * 1664525u + 1013904223u;
				uint32 r = seed >> 8;
				input.moveX = float(int(r % 3)) - 1.0f;
				input.moveY = float(int((r >> 2) % 3)) - 1.0f;
				input.jump = ((r >> 4) % 4) == 0;
				input.sprint = ((r >> 6) % 2) == 0;
				input.crouch = ((r >> 7) % 5) == 0;
				input.yaw += (float(int((r >> 10) % 200)) - 100.0f) * 0.01f;
			}
			sim.Step(input);
		}
		results[run] = Pos(sim);
	}
	bool same = memcmp(&results[0], &results[1], 3 * sizeof(float)) == 0;
	Check(same, "a 40 s recorded run ends at exactly the same position twice (%.4f, %.4f, %.4f)", results[0].GetX(), results[0].GetY(), results[0].GetZ());
}

} // namespace

int main()
{
	TestSpeeds();
	TestAcceleration();
	TestJump();
	TestStairs();
	TestRamps();
	TestTunnel();
	TestStamina();
	TestPlatforms();
	TestCrates();
	TestDeterminism();

	printf("\n%d of %d checks passed\n", sChecks - sFailures, sChecks);
	return sFailures == 0? 0 : 1;
}
