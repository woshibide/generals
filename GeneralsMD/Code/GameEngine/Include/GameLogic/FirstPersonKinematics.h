#pragma once

#include <algorithm>
#include "WWMath/wwmath.h"

// GeneralsX @feature Codex 27/11/2026 Share deterministic movement rules with headless tests.
namespace FirstPersonKinematics
{
constexpr int substepsPerFrame = 4;
constexpr float walkSpeed = 190.0f / 6.0f;
constexpr float gravity = 800.0f / 6.0f;
constexpr float jumpHeight = 39.0f / 6.0f;
constexpr float stepHeight = 3.0f;
constexpr float mantleHeight = 9.0f;

struct Direction { float x, y; };

inline Direction direction(int forward, int left, float sinYaw, float cosYaw)
{
	const float scale = forward && left ? WWMATH_OOSQRT2 : 1.0f;
	return {(forward * cosYaw - left * sinYaw) * scale, (forward * sinYaw + left * cosYaw) * scale};
}

inline float speedScale(bool prone, bool crouched, bool sprinting, bool aiming)
{
	const float stance = prone ? 0.15f : crouched ? 0.55f : 1.0f;
	return aiming ? stance * 0.5f : sprinting ? 1.5f : stance;
}

inline bool advanceSprint(bool requested, int capacity, int &charge, bool &exhausted)
{
	if (requested && !exhausted && charge > 0)
	{
		exhausted = --charge == 0;
		return true;
	}
	if (!requested)
	{
		charge = std::min(capacity, charge + 1);
		if (charge >= capacity / 4)
			exhausted = false;
	}
	return false;
}

inline void approachVelocity(float &vx, float &vy, Direction wish, float speed, float acceleration)
{
	const float dx = wish.x * speed - vx, dy = wish.y * speed - vy;
	const float distance = WWMath::SqrtfOrigin(dx * dx + dy * dy);
	const float scale = distance > acceleration ? acceleration / distance : 1.0f;
	vx += dx * scale;
	vy += dy * scale;
}

inline float jumpSpeed()
{
	return WWMath::SqrtfOrigin(2.0f * gravity * jumpHeight);
}

inline float advanceHeight(float feet, float floor, float &vz, float dt)
{
	feet += (vz - 0.5f * gravity * dt) * dt;
	vz -= gravity * dt;
	if (feet <= floor)
	{
		vz = 0.0f;
		return 0.0f;
	}
	return feet - floor;
}

inline bool walkableStep(float rise, float normalZ, bool uphill, float clearance)
{
	return rise <= clearance && (!uphill || normalZ >= 0.65f);
}

template <typename TryMove>
void slideAlongWall(float &vx, float &vy, float dt, TryMove tryMove)
{
	if (!tryMove(vx * dt, 0.0f))
		vx = 0.0f;
	if (!tryMove(0.0f, vy * dt))
		vy = 0.0f;
}
}
