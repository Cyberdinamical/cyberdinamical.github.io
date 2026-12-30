#include "Level.h"

#include <Jolt/Math/Math.h>

#include <cstdio>

using namespace JPH;

namespace fps {

namespace {

struct Builder
{
	Level &level;

	int Box(int inArea, BoxKind inKind, Vec3Arg inPos, Vec3Arg inHalf, QuatArg inRot = Quat::sIdentity(), float inMass = 0.0f)
	{
		LevelBox b;
		b.pos = inPos;
		b.rot = inRot;
		b.half = inHalf;
		b.kind = inKind;
		b.area = inArea;
		b.mass = inMass;
		level.boxes.push_back(b);
		return int(level.boxes.size()) - 1;
	}

	/// Axis aligned static block given by its extents
	int Solid(int inArea, float inX0, float inX1, float inY0, float inY1, float inZ0, float inZ1)
	{
		Vec3 mn(min(inX0, inX1), min(inY0, inY1), min(inZ0, inZ1));
		Vec3 mx(max(inX0, inX1), max(inY0, inY1), max(inZ0, inZ1));
		return Box(inArea, BoxKind::Static, 0.5f * (mn + mx), 0.5f * (mx - mn));
	}

	/// Ramp whose walking surface starts on the ground at inZ0 and rises to inHeight.
	/// inDir is -1 to rise towards -Z, +1 to rise towards +Z. Returns the Z where the top is reached.
	float Ramp(int inArea, float inXCenter, float inWidth, float inZ0, float inDir, float inAngleDeg, float inHeight)
	{
		const float thickness = 0.3f;
		float a = DegreesToRadians(inAngleDeg);
		float length = inHeight / Sin(a);
		float run = inHeight / Tan(a);

		// Rotating about X by +a lifts the -Z end, by -a lifts the +Z end
		Quat rot = Quat::sRotation(Vec3::sAxisX(), -inDir * a);
		Vec3 normal = rot * Vec3::sAxisY();
		Vec3 surface_center(inXCenter, 0.5f * inHeight, inZ0 + inDir * 0.5f * run);
		Box(inArea, BoxKind::Static, surface_center - 0.5f * thickness * normal, Vec3(0.5f * inWidth, 0.5f * thickness, 0.5f * length), rot);
		return inZ0 + inDir * run;
	}

	void Label(int inArea, const char *inText, Vec3Arg inPos, bool inTitle = false)
	{
		level.labels.push_back({ inText, inPos, inArea, inTitle });
	}

	/// Label that floats above a box and follows it
	void BoxLabel(int inBox, const char *inText)
	{
		const LevelBox &box = level.boxes[inBox];
		level.labels.push_back({ inText, Vec3(0, 1.2f * box.half.GetY() + 0.5f, 0), box.area, false, inBox });
	}

	void Spawn(const char *inName, Vec3Arg inPos, float inYaw)
	{
		level.spawns.push_back({ inName, inPos, inYaw });
	}
};

std::string Fmt(const char *inFormat, double inValue)
{
	char buffer[64];
	snprintf(buffer, sizeof(buffer), inFormat, inValue);
	return buffer;
}

} // namespace

Level BuildGym()
{
	Level level;
	Builder b { level };

	const float pi = JPH_PI;

	// Ground: top surface at y = 0
	b.Box(AreaGeneral, BoxKind::Static, Vec3(0, -0.5f, 0), Vec3(80.0f, 0.5f, 80.0f));
	b.Spawn("Start", Vec3(0, 0, 0), 0.0f);

	// 1. Sprint lane: 50 m straight with a marker every 5 m
	{
		const float z0 = -5.0f;
		for (int i = 0; i <= 10; ++i)
		{
			float z = z0 - 5.0f * float(i);
			b.Box(AreaSprint, BoxKind::Decor, Vec3(0, 0.005f, z), Vec3(2.0f, 0.005f, i == 0 || i == 10 ? 0.15f : 0.06f));
			b.Label(AreaSprint, Fmt("%.0f m", 5.0 * i).c_str(), Vec3(2.7f, 0.5f, z));
		}
		b.Box(AreaSprint, BoxKind::Decor, Vec3(-2.0f, 0.005f, z0 - 25.0f), Vec3(0.04f, 0.005f, 25.0f));
		b.Box(AreaSprint, BoxKind::Decor, Vec3(2.0f, 0.005f, z0 - 25.0f), Vec3(0.04f, 0.005f, 25.0f));
		b.Label(AreaSprint, "1  Sprint lane", Vec3(0, 3.4f, z0 - 5.0f), true);
		b.Spawn("Sprint lane", Vec3(0, 0, z0 + 2.0f), 0.0f);
	}

	// 2. Stair bank: flights with 0.15, 0.20, 0.30, 0.40 and 0.50 m steps
	{
		const float z0 = level.stairsStartZ;
		const float tread = 0.5f;
		const float half_width = 1.3f;
		for (int f = 0; f < Level::cNumFlights; ++f)
		{
			float h = level.flightStep[f];
			float x = 8.0f + 3.5f * float(f);
			level.flightX[f] = x;
			for (int s = 0; s < Level::cStepsPerFlight; ++s)
				b.Solid(AreaStairs, x - half_width, x + half_width, 0.0f, float(s + 1) * h, z0 - tread * float(s), z0 - tread * float(s + 1));
			float top = float(Level::cStepsPerFlight) * h;
			float z_end = z0 - tread * float(Level::cStepsPerFlight);
			b.Solid(AreaStairs, x - half_width, x + half_width, 0.0f, top, z_end, z_end - 3.0f);
			b.Label(AreaStairs, Fmt("%.2f m steps", h).c_str(), Vec3(x, 0.45f, z0 + 0.6f));
		}
		b.Label(AreaStairs, "2  Stair bank", Vec3(15.0f, 5.6f, z0 - 2.0f), true);
		b.Spawn("Stair bank", Vec3(15.0f, 0, z0 + 5.0f), 0.0f);
	}

	// 3. Ramp row: ramps at 15, 30, 40, 50 and 60 degrees
	{
		const float z0 = level.rampsStartZ;
		const float width = 3.0f;
		for (int r = 0; r < Level::cNumRamps; ++r)
		{
			float x = -8.0f - 4.5f * float(r);
			level.rampX[r] = x;
			float z_top = b.Ramp(AreaRamps, x, width, z0, -1.0f, level.rampDeg[r], level.rampHeight);
			b.Solid(AreaRamps, x - 0.5f * width, x + 0.5f * width, 0.0f, level.rampHeight, z_top, z_top - 3.0f);
			b.Label(AreaRamps, Fmt("%.0f deg", level.rampDeg[r]).c_str(), Vec3(x, 0.45f, z0 + 0.6f));
		}
		b.Label(AreaRamps, "3  Ramp row", Vec3(-17.0f, 5.6f, z0 - 2.0f), true);
		b.Spawn("Ramp row", Vec3(-17.0f, 0, z0 + 5.0f), 0.0f);
	}

	// 4. Low tunnel: 1.3 m ceiling, only passable crouched
	{
		const float x = level.tunnelX, z0 = level.tunnelZ0, z1 = level.tunnelZ1;
		const float inner_half = 0.8f, wall = 0.3f;
		b.Solid(AreaTunnel, x - inner_half - wall, x - inner_half, 0.0f, 2.0f, z0, z1);
		b.Solid(AreaTunnel, x + inner_half, x + inner_half + wall, 0.0f, 2.0f, z0, z1);
		b.Solid(AreaTunnel, x - inner_half - wall, x + inner_half + wall, level.tunnelCeiling, 2.0f, z0, z1);
		b.Label(AreaTunnel, "4  Low tunnel", Vec3(x, 3.3f, z0 + 0.5f), true);
		b.Label(AreaTunnel, "1.30 m ceiling", Vec3(x, 2.4f, z0));
		b.Spawn("Low tunnel", Vec3(x, 0, z0 - 3.0f), pi);
	}

	// 5. Gap line: gaps of 1, 2, 3 and 4 m, then ledges 0.5 to 3 m high
	{
		const float x = 16.0f, half_width = 1.5f, top = 1.0f;
		for (int s = 0; s < 5; ++s)
			b.Solid(AreaGaps, x - half_width, x + half_width, 0.0f, 0.2f * float(s + 1), 6.0f + 0.5f * float(s), 6.5f + 0.5f * float(s));
		float z = 8.5f;
		for (int g = 0; g <= 4; ++g)
		{
			b.Solid(AreaGaps, x - half_width, x + half_width, 0.0f, top, z, z + 4.0f);
			z += 4.0f;
			if (g < 4)
			{
				float gap = float(g + 1);
				b.Label(AreaGaps, Fmt("%.0f m gap", gap).c_str(), Vec3(x, top + 1.3f, z + 0.5f * gap));
				z += gap;
			}
		}
		b.Label(AreaGaps, "5  Gap line and ledges", Vec3(x + 4.0f, 5.0f, 13.0f), true);
		b.Spawn("Gap line", Vec3(x, 0, 3.0f), pi);

		// Ledges: walk up the ramp, then drop from 3, 2, 1 and 0.5 m
		const float lx = 24.0f;
		float z_top = b.Ramp(AreaGaps, lx, 4.0f, 6.0f, 1.0f, 30.0f, 3.0f);
		b.Solid(AreaGaps, lx - 2.0f, lx + 2.0f, 0.0f, 3.0f, z_top, z_top + 4.0f);
		const float heights[] = { 2.0f, 1.0f, 0.5f };
		b.Label(AreaGaps, "3.0 m ledge", Vec3(lx, 4.0f, z_top + 4.0f));
		for (int i = 0; i < 3; ++i)
		{
			float x0 = lx + 2.0f + 3.0f * float(i);
			b.Solid(AreaGaps, x0, x0 + 3.0f, 0.0f, heights[i], z_top, z_top + 4.0f);
			b.Label(AreaGaps, Fmt("%.1f m ledge", heights[i]).c_str(), Vec3(x0 + 1.5f, heights[i] + 1.0f, z_top + 4.0f));
		}
	}

	// 6. Slalom: tight corridor with repeated 90 degree turns
	{
		const float x0 = -40.0f, x1 = -30.0f, z0 = 6.0f, z1 = 20.0f;
		const float t = 0.15f, h = 2.5f, gap = 1.8f;
		b.Solid(AreaSlalom, x0 - t, x0 + t, 0, h, z0, z1);							// west wall
		b.Solid(AreaSlalom, x1 - t, x1 + t, 0, h, z0, z1);							// east wall
		b.Solid(AreaSlalom, x0 + gap, x1, 0, h, z0 - t, z0 + t);					// south wall, entrance in the west corner
		b.Solid(AreaSlalom, x0, x1 - gap, 0, h, z1 - t, z1 + t);					// north wall, exit in the east corner
		for (int i = 0; i < 6; ++i)
		{
			float z = z0 + 2.0f * float(i + 1);
			if (i % 2 == 0)
				b.Solid(AreaSlalom, x0, x1 - gap, 0, h, z - t, z + t);				// opening on the east side
			else
				b.Solid(AreaSlalom, x0 + gap, x1, 0, h, z - t, z + t);				// opening on the west side
		}
		b.Label(AreaSlalom, "6  Slalom", Vec3(-35.0f, 3.6f, z0), true);
		b.Spawn("Slalom", Vec3(x0 + 0.9f, 0, z0 - 3.0f), pi);
	}

	// 7. Platforms: a lift and a sideways mover
	{
		const Vec3 half(1.5f, 0.15f, 1.5f);
		level.lift = b.Box(AreaPlatforms, BoxKind::Kinematic, Vec3(-10.0f, 0.15f, 8.0f), half);
		level.boxes[level.lift].moveAxis = Vec3::sAxisY();
		level.boxes[level.lift].moveDistance = 3.7f;								// top surface travels 0.3 m to 4.0 m
		level.boxes[level.lift].movePeriod = 12.0f;
		b.Solid(AreaPlatforms, -11.5f, -8.5f, 0.0f, 4.0f, 9.55f, 12.5f);			// tower to step off onto
		b.BoxLabel(level.lift, "Lift");

		level.mover = b.Box(AreaPlatforms, BoxKind::Kinematic, Vec3(-23.0f, 0.15f, 9.0f), half);
		level.boxes[level.mover].moveAxis = Vec3::sAxisX();
		level.boxes[level.mover].moveDistance = 8.0f;
		level.boxes[level.mover].movePeriod = 12.0f;
		b.BoxLabel(level.mover, "Sideways mover");

		b.Label(AreaPlatforms, "7  Moving platforms", Vec3(-14.0f, 5.0f, 12.0f), true);
		b.Spawn("Moving platforms", Vec3(-14.0f, 0, 3.0f), pi);
	}

	// 8. Crate yard: loose crates of 10, 50 and 500 kg
	{
		level.crate10 = b.Box(AreaCrates, BoxKind::Dynamic, Vec3(-3.0f, 0.3f, 10.0f), Vec3::sReplicate(0.3f), Quat::sIdentity(), 10.0f);
		level.crate50 = b.Box(AreaCrates, BoxKind::Dynamic, Vec3(0.0f, 0.45f, 10.0f), Vec3::sReplicate(0.45f), Quat::sIdentity(), 50.0f);
		level.crate500 = b.Box(AreaCrates, BoxKind::Dynamic, Vec3(3.2f, 0.7f, 10.0f), Vec3::sReplicate(0.7f), Quat::sIdentity(), 500.0f);
		b.BoxLabel(level.crate10, "10 kg");
		b.BoxLabel(level.crate50, "50 kg");
		b.BoxLabel(level.crate500, "500 kg");
		b.Label(AreaCrates, "8  Crate yard", Vec3(0.0f, 3.6f, 11.0f), true);
		b.Spawn("Crate yard", Vec3(0.0f, 0, 5.0f), pi);
	}

	return level;
}

} // namespace fps
