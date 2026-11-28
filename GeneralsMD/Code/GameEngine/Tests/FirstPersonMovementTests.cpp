#include "GameLogic/FirstPersonKinematics.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace fp = FirstPersonKinematics;

namespace
{
void check(bool passed, const char *name)
{
	if (!passed)
	{
		std::fprintf(stderr, "First-person movement failed: %s\n", name);
		std::exit(EXIT_FAILURE);
	}
}

bool near(float actual, float expected)
{
	return std::fabs(actual - expected) <= 0.001f;
}
}

int main()
{
	const float dt = 1.0f / (30 * fp::substepsPerFrame);
	const auto forward = fp::direction(1, 0, 0, 1);
	const auto left = fp::direction(0, 1, 0, 1);
	const auto back = fp::direction(-1, 0, 0, 1);
	const auto right = fp::direction(0, -1, 0, 1);
	const auto rotated = fp::direction(1, 0, 1, 0);
	const auto diagonal = fp::direction(1, 1, 0, 1);
	check(forward.x == 1 && forward.y == 0 && back.x == -1 && back.y == 0, "forward and back");
	check(left.y == 1 && left.x == 0 && right.y == -1 && right.x == 0, "strafe");
	check(rotated.x == 0 && rotated.y == 1, "forward follows camera yaw");
	check(near(diagonal.x * diagonal.x + diagonal.y * diagonal.y, 1), "normalized diagonal");
	float vx = 0, vy = 0;
	for (int i = 0; i < 30; ++i)
		fp::approachVelocity(vx, vy, diagonal, fp::walkSpeed, fp::walkSpeed * 10 * dt);
	check(near(vx, vy) && near(vx * vx + vy * vy, fp::walkSpeed * fp::walkSpeed), "diagonal speed cap");
	for (int i = 0; i < 30; ++i)
		fp::approachVelocity(vx, vy, {0, 0}, fp::walkSpeed, fp::walkSpeed * 10 * dt);
	check(vx == 0 && vy == 0, "stopping friction");

	const int capacity = 4 * 30 * fp::substepsPerFrame;
	int charge = capacity;
	bool exhausted = false;
	for (int i = 0; i < capacity; ++i)
		check(fp::advanceSprint(true, capacity, charge, exhausted), "four-second sprint");
	check(charge == 0 && !fp::advanceSprint(true, capacity, charge, exhausted), "sprint exhaustion");
	for (int i = 0; i < capacity / 4; ++i)
		check(!fp::advanceSprint(false, capacity, charge, exhausted), "sprint recovery");
	check(fp::advanceSprint(true, capacity, charge, exhausted), "sprint resumes");
	check(fp::speedScale(false, false, true, false) == 1.5f, "sprint pace");
	check(fp::speedScale(false, true, false, false) == 0.55f, "crouch pace");
	check(fp::speedScale(true, false, false, false) == 0.15f, "prone pace");
	check(fp::speedScale(false, false, false, true) < 1.0f, "aimed pace");

	float z = 0, apex = 0, vz = fp::jumpSpeed();
	for (int i = 0; i < 120; ++i)
	{
		z = fp::advanceHeight(z, 0, vz, dt);
		apex = std::max(z, apex);
	}
	// A sampled parabola can miss its apex by at most g * dt^2 / 8.
	check(std::fabs(apex - 39.0f / 6.0f) <= fp::gravity * dt * dt / 8.0f + 0.00001f &&
		z == 0 && vz == 0, "jump apex and landing");
	check(fp::walkableStep(3, 1, true, fp::stepHeight), "walking step");
	check(!fp::walkableStep(3.1f, 1, true, fp::stepHeight), "high ledge blocks walking");
	check(!fp::walkableStep(1, 0.4f, true, fp::stepHeight), "steep uphill blocks walking");
	check(fp::walkableStep(8, 1, true, fp::mantleHeight), "low mantle ledge");
	check(!fp::walkableStep(10, 1, true, fp::mantleHeight), "high wall blocks mantling");
	vx = vy = fp::walkSpeed;
	float x = 0, y = 0;
	fp::slideAlongWall(vx, vy, dt, [&](float dx, float dy) {
		if (x + dx > 0)
			return false;
		x += dx;
		y += dy;
		return true;
	});
	check(x == 0 && vx == 0 && near(y, fp::walkSpeed * dt) && vy == fp::walkSpeed, "wall slide");
	std::puts("First-person movement checks passed");
}
