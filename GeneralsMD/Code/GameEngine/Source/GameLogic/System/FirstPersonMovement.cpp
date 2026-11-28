#include "PreRTS.h"
#include "GameLogic/FirstPersonMovement.h"
#include "Common/Player.h"
#include "Common/Recorder.h"
#include "Common/Xfer.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/FirstPersonKinematics.h"

// GeneralsX @feature Codex 27/11/2026 Simulate infantry possession from recorded input.
namespace
{
namespace kinetics = FirstPersonKinematics;
constexpr Real kStepTime = 1.0f / (LOGICFRAMES_PER_SECOND * kinetics::substepsPerFrame);
constexpr Int kMantleSteps = 40;
constexpr Int kSprintCapacity = 4 * LOGICFRAMES_PER_SECOND * kinetics::substepsPerFrame;

Bool canPossess(const Object *unit, const Player *owner)
{
	return unit && owner && unit->getControllingPlayer() == owner &&
		unit->isKindOf(KINDOF_INFANTRY) && !unit->isEffectivelyDead() && !unit->isDestroyed() &&
		!unit->getContainedBy() && unit->isMobile() && unit->getAIUpdateInterface();
}

Bool inSupportedGame()
{
	// The recorder also reports occupied skirmish slots as multiplayer during playback.
	const GameMode mode = TheGameLogic->isInReplayGame() && TheRecorder ?
		TheRecorder->getGameMode() : TheGameLogic->getGameMode();
	return mode == GAME_SINGLE_PLAYER || mode == GAME_SKIRMISH;
}

Real floorHeight(const Coord3D &position, PathfindLayerEnum layer)
{
	return TheTerrainLogic->getLayerHeight(position.x, position.y, layer);
}

Bool clearCell(const Object &unit, PathfindCell *cell)
{
	if (!cell || (cell->getPosUnit() != INVALID_ID && cell->getPosUnit() != unit.getID()))
		return false;
	return TheAI->pathfinder()->validMovementPosition(false,
		unit.getAIUpdateInterface()->getLocomotorSet().getValidSurfaces(), cell);
}

// Use the current deck at crossings. Change layers only where the path grid connects them.
Bool tryStep(const Object &unit, Coord3D &position, PathfindLayerEnum &layer,
	Real dx, Real dy, Real clearance)
{
	if (dx == 0.0f && dy == 0.0f)
		return true;

	Coord3D next = {position.x + dx, position.y + dy, position.z};
	Pathfinder *pathfinder = TheAI->pathfinder();
	PathfindCell *from = pathfinder->getCell(layer, &position);
	PathfindCell *to = pathfinder->getCell(layer, &next);
	PathfindLayerEnum nextLayer = layer;
	if (from && (from->getConnectLayer() != LAYER_INVALID || (to && to->getConnectLayer() != LAYER_INVALID)))
	{
		const PathfindLayerEnum closest = TheTerrainLogic->getLayerForDestination(&next);
		if (closest != layer && (closest == LAYER_GROUND || closest == from->getConnectLayer() ||
			(to && closest == to->getConnectLayer())))
		{
			nextLayer = closest;
			to = pathfinder->getCell(nextLayer, &next);
		}
	}
	// getCell falls back to ground cells outside bridge extents.
	if (!clearCell(unit, to) || (to->getLayer() != nextLayer && nextLayer != LAYER_GROUND))
		return false;
	if (from != to && dx != 0.0f && dy != 0.0f && layer == nextLayer)
	{
		// A diagonal must not slip between obstacles touching at a cell corner.
		const Coord3D acrossX = {next.x, position.y, position.z};
		const Coord3D acrossY = {position.x, next.y, position.z};
		if (!clearCell(unit, pathfinder->getCell(layer, &acrossX)) ||
			!clearCell(unit, pathfinder->getCell(layer, &acrossY)))
			return false;
	}

	Coord3D normal;
	const Real floor = TheTerrainLogic->getLayerHeight(next.x, next.y, nextLayer, &normal);
	if (!kinetics::walkableStep(floor - position.z, normal.z, floor > floorHeight(position, layer), clearance))
		return false;
	position.x = next.x;
	position.y = next.y;
	layer = nextLayer;
	return true;
}

}

void FirstPersonMovement::xfer(Xfer *transfer)
{
	// Only the release needed by the saved native soldier is transferred.
	// Live possession stays on the recorded command stream until the queued release runs.
	XferVersion version = 1;
	transfer->xferVersion(&version, 1);
	transfer->xferObjectID(&m_unit);
	transfer->xferBool(&m_moving);
	transfer->xferBool(&m_prone);
	transfer->xferReal(&m_airHeight);
	transfer->xferReal(&m_velocity.z);
	Bool mantling = m_mantleStep != 0;
	transfer->xferBool(&mantling);
	if (mantling)
		transfer->xferCoord3D(&m_mantleStart);
	if (transfer->getXferMode() == XFER_LOAD)
		m_mantleStep = mantling ? 1 : 0;
}

void FirstPersonMovement::reset()
{
	if (m_unit != INVALID_ID)
	{
		Object *unit = TheGameLogic->findObjectByID(m_unit);
		if (unit && !unit->isDestroyed())
		{
			if (m_moving)
				unit->clearModelConditionState(MODELCONDITION_MOVING);
			if (m_prone)
				unit->clearModelConditionState(MODELCONDITION_PRONE);
			if (!unit->isEffectivelyDead() && !unit->getContainedBy())
			{
				if (m_mantleStep)
					unit->setPosition(&m_mantleStart);
				else if (m_airHeight > 0.0f)
				{
					// Hand an unfinished jump back to native physics in its per-frame units.
					if (auto *physics = unit->getPhysics())
					{
						physics->setAllowToFall(true);
						physics->scrubVelocityZ(0.0f);
						const Coord3D velocity = {0.0f, 0.0f, m_velocity.z * SECONDS_PER_LOGICFRAME_REAL};
						physics->addVelocityTo(&velocity);
						const Coord3D zeroForce = {};
						physics->applyForce(&zeroForce);
					}
					else
						unit->setPositionZ(floorHeight(*unit->getPosition(), unit->getLayer()));
				}
			}
		}
	}
	*this = FirstPersonMovement{};
}

void FirstPersonMovement::setInput(const Player *sender, ObjectID id, Int buttons, Real yaw)
{
	if (!buttons)
	{
		if (sender == m_owner && id == m_unit)
			reset();
		return;
	}
	if (!(buttons & FP_ACTIVE) || !inSupportedGame() || !(yaw >= -2 * PI && yaw <= 2 * PI))
		return;
	Object *unit = TheGameLogic->findObjectByID(id);
	if (!canPossess(unit, sender))
		return;

	if (id != m_unit)
	{
		reset();
		m_unit = id;
		m_owner = sender;
		m_sprintCharge = kSprintCapacity;
		unit->getAIUpdateInterface()->aiIdle(CMD_FROM_PLAYER);
		if (auto *physics = unit->getPhysics())
			physics->scrubVelocity2D(0.0f);
	}
	if ((buttons & FP_JUMP) && !(m_buttons & FP_JUMP))
		m_jumpPressed = true;
	m_buttons = buttons;
	m_yaw = yaw;
}

Real FirstPersonMovement::getEyeHeightScale(ObjectID id) const
{
	if (id != m_unit || id == INVALID_ID)
		return 1.0f;
	if (m_buttons & FP_PRONE)
		return 0.30f;
	return (m_buttons & FP_CROUCH) ? 0.65f : 1.0f;
}

bool FirstPersonMovement::beginMantle(const Object &unit, const Coord3D &position, Real dx, Real dy)
{
	// Probe across short cover. A valid landing cell on the same layer is required.
	const PathfindLayerEnum layer = unit.getLayer();
	const Real base = floorHeight(position, layer);
	Real highest = base;
	Bool crossedCover = false;
	for (Real distance = 1.0f; distance <= 2 * PATHFIND_CELL_SIZE_F; distance += 1.0f)
	{
		Coord3D probe = {position.x + dx * distance, position.y + dy * distance, position.z};
		PathfindCell *cell = TheAI->pathfinder()->getCell(layer, &probe);
		if (!cell || cell->getLayer() != layer ||
			(cell->getPosUnit() != INVALID_ID && cell->getPosUnit() != unit.getID()))
			return false;
		if (clearCell(unit, cell))
		{
			probe.z = floorHeight(probe, layer);
			if (probe.z > base + kinetics::mantleHeight || probe.z < base - kinetics::stepHeight)
				return false;
			if (!crossedCover)
				return false;
			m_mantleStart = position;
			m_mantleStart.z = base;
			m_mantleEnd = probe;
			m_mantleClearance = std::max(kinetics::stepHeight, highest - std::min(base, probe.z) + 1.0f);
			m_mantleStep = 1;
			m_velocity.zero();
			m_airHeight = 0.0f;
			return true;
		}
		Object *cover = TheGameLogic->findObjectByID(cell->getObstacleID());
		if (!cover || !cover->isKindOf(KINDOF_IMMOBILE))
			return false;
		const Real top = cover->getPosition()->z + cover->getGeometryInfo().getMaxHeightAbovePosition();
		if (top > base + kinetics::mantleHeight)
			return false;
		highest = std::max(highest, top);
		crossedCover = true;
	}
	return false;
}

void FirstPersonMovement::update()
{
	if (m_unit == INVALID_ID)
		return;
	Object *unit = TheGameLogic->findObjectByID(m_unit);
	if (!canPossess(unit, m_owner) || !inSupportedGame())
	{
		reset();
		return;
	}

	const Int forward = Int(bool(m_buttons & FP_FORWARD)) - Int(bool(m_buttons & FP_BACK));
	const Int left = Int(bool(m_buttons & FP_LEFT)) - Int(bool(m_buttons & FP_RIGHT));
	const Bool hasDirection = forward || left;
	const Bool aiming = (m_buttons & FP_AIM) != 0;
	const Bool prone = (m_buttons & FP_PRONE) != 0;
	const Bool crouched = (m_buttons & FP_CROUCH) != 0;
	const Real sinYaw = WWMath::SinTrig(m_yaw);
	const Real cosYaw = WWMath::CosTrig(m_yaw);
	const auto wish = kinetics::direction(forward, left, sinYaw, cosYaw);
	auto *ai = unit->getAIUpdateInterface();
	// A shot can turn the native locomotor toward its target while the player strafes.
	if ((hasDirection || m_jumpPressed) && ai->hasMovementDestination())
		ai->aiIdle(CMD_FROM_PLAYER);

	const Coord3D start = *unit->getPosition();
	Coord3D position = start;
	PathfindLayerEnum layer = unit->getLayer();
	Real floor = floorHeight(position, layer);
	position.z = floor + m_airHeight;
	if (m_jumpPressed && !prone && !crouched && !m_airHeight && !m_mantleStep)
		m_velocity.z = kinetics::jumpSpeed();

	for (Int i = 0; i < kinetics::substepsPerFrame; ++i)
	{
		if (m_mantleStep)
		{
			PathfindCell *landing = TheAI->pathfinder()->getCell(layer, &m_mantleEnd);
			if (!clearCell(*unit, landing))
			{
				position = m_mantleStart;
				floor = position.z;
				m_mantleStep = 0;
				continue;
			}
			const Real t = Real(m_mantleStep) / kMantleSteps;
			// Raise the feet before moving over cover and lower them after clearing it.
			const Real travel = std::clamp((t - 0.25f) * 2.0f, 0.0f, 1.0f);
			position.x = m_mantleStart.x + travel * (m_mantleEnd.x - m_mantleStart.x);
			position.y = m_mantleStart.y + travel * (m_mantleEnd.y - m_mantleStart.y);
			position.z = m_mantleStart.z + travel * (m_mantleEnd.z - m_mantleStart.z) +
				std::min(1.0f, 4.0f * std::min(t, 1.0f - t)) * m_mantleClearance;
			if (++m_mantleStep > kMantleSteps)
			{
				m_mantleStep = 0;
				floor = m_mantleEnd.z;
			}
			continue;
		}

		const Bool sprintHeld = (m_buttons & FP_SPRINT) && forward > 0 && !crouched && !prone && !aiming;
		const Bool sprinting = kinetics::advanceSprint(sprintHeld, kSprintCapacity, m_sprintCharge, m_sprintExhausted);
		if (hasDirection || m_airHeight == 0.0f)
		{
			const Real speed = kinetics::walkSpeed * kinetics::speedScale(prone, crouched, sprinting, aiming);
			kinetics::approachVelocity(m_velocity.x, m_velocity.y, wish, speed,
				kinetics::walkSpeed * (m_airHeight > 0.0f ? 1.2f : 10.0f) * kStepTime);
		}

		const Real dx = m_velocity.x * kStepTime, dy = m_velocity.y * kStepTime;
		const Real step = ((m_buttons & FP_JUMP) && !prone && !crouched) ? kinetics::mantleHeight : kinetics::stepHeight;
		if (!tryStep(*unit, position, layer, dx, dy, step))
		{
			if ((m_buttons & FP_JUMP) && hasDirection && !prone && !crouched &&
				beginMantle(*unit, position, wish.x, wish.y))
				continue;
			kinetics::slideAlongWall(m_velocity.x, m_velocity.y, kStepTime, [&](Real x, Real y) {
				return tryStep(*unit, position, layer, x, y, step);
			});
		}
		const Real nextFloor = floorHeight(position, layer);
		if (m_airHeight > 0.0f || m_velocity.z > 0.0f || floor - nextFloor > kinetics::stepHeight)
		{
			m_airHeight = kinetics::advanceHeight(position.z, nextFloor, m_velocity.z, kStepTime);
		}
		floor = nextFloor;
		position.z = floor + m_airHeight;
	}
	m_jumpPressed = false;

	const Bool moved = position.x != start.x || position.y != start.y;
	if (moved || m_airHeight > 0.0f || m_mantleStep || m_moving || position.z != start.z)
	{
		Matrix3D transform = *unit->getTransformMatrix();
		if (!ai->isAttacking() && !unit->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
		{
			transform.Make_Identity();
			transform.Rotate_Z(sinYaw, cosYaw);
		}
		transform.Set_Translation(Vector3(position.x, position.y, position.z));
		unit->setTransformMatrix(&transform);
		if (layer != unit->getLayer())
			TheAI->pathfinder()->updateLayer(unit, layer);
		if (moved && ai->isIdle())
			TheAI->pathfinder()->updateGoal(unit, &position, unit->getLayer());
		if (auto *physics = unit->getPhysics())
			physics->scrubVelocityZ(0.0f);
	}
	else if (ai->isIdle() && unit->getOrientation() != m_yaw)
		unit->setOrientation(m_yaw);

	if (moved)
		unit->setModelConditionState(MODELCONDITION_MOVING);
	else if (m_moving)
		unit->clearModelConditionState(MODELCONDITION_MOVING);
	if (prone)
		unit->setModelConditionState(MODELCONDITION_PRONE);
	else if (m_prone)
		unit->clearModelConditionState(MODELCONDITION_PRONE);
	m_moving = moved;
	m_prone = prone;
}
