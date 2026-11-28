#pragma once

#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "Lib/Coord3D.h"

class Object;
class Player;

// GeneralsX @feature Codex 27/11/2026 Record held movement controls in the command stream.
enum FirstPersonButton
{
	FP_ACTIVE  = 1 << 0,
	FP_FORWARD = 1 << 1,
	FP_BACK    = 1 << 2,
	FP_LEFT    = 1 << 3,
	FP_RIGHT   = 1 << 4,
	FP_SPRINT  = 1 << 5,
	FP_JUMP    = 1 << 6,
	FP_CROUCH  = 1 << 7,
	FP_PRONE   = 1 << 8,
	FP_AIM     = 1 << 9
};

class FirstPersonMovement : public Snapshot
{
public:
	void setInput(const Player *sender, ObjectID id, Int buttons, Real yaw);
	void update();
	void reset();
	bool controls(ObjectID id) const { return id != INVALID_ID && id == m_unit; }
	bool needsSavedHandoff() const { return m_unit != INVALID_ID && (m_moving || m_prone || m_airHeight > 0.0f || m_mantleStep); }
	Real getEyeHeightScale(ObjectID id) const;

private:
	void xfer(Xfer *transfer) override;
	void crc(Xfer *transfer) override { xfer(transfer); }
	void loadPostProcess() override { reset(); }
	bool beginMantle(const Object &unit, const Coord3D &position, Real dx, Real dy);

	ObjectID m_unit = INVALID_ID;
	const Player *m_owner = nullptr;
	Int m_buttons = 0;
	Real m_yaw = 0.0f;
	Coord3D m_velocity{};
	Real m_airHeight = 0.0f;
	Int m_sprintCharge = 0;
	bool m_sprintExhausted = false;
	Bool m_jumpPressed = false;
	Bool m_moving = false;
	Bool m_prone = false;
	Int m_mantleStep = 0;
	Coord3D m_mantleStart{};
	Coord3D m_mantleEnd{};
	Real m_mantleClearance = 0.0f;
};
