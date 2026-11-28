#include "PreRTS.h"

#include "GameClient/FirstPersonAction.h"
#include "Common/ActionManager.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/View.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

namespace
{
	WeaponSlotType getFirstPersonTriggerSlot(const Object &actor)
	{
		WeaponSlotType slot = PRIMARY_WEAPON;
		if (actor.getWeaponLock() == LOCKED_PERMANENTLY)
			actor.getCurrentWeapon(&slot);
		return slot;
	}

	// GeneralsX @feature Codex 27/11/2026 A trigger press issues one shot using the unit's normal weapon.
	Bool fireAtObject(const Object *actor, const Object *target, WeaponSlotType slot)
	{
		const Weapon *weapon = actor->getWeaponInWeaponSlot(slot);
		if (!weapon || !actor->isAbleToAttack() || actor->getRelationship(target) != ENEMIES ||
		    !weapon->isWithinAttackRange(actor, target) ||
		    !TheActionManager->canFireWeaponAtObject(actor, target, CMD_FROM_PLAYER, slot))
			return false;

		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_WEAPON_AT_OBJECT);
		msg->appendIntegerArgument(slot);
		msg->appendObjectIDArgument(target->getID());
		msg->appendIntegerArgument(1);
		return true;
	}

	Bool isFirstPersonPower(SpecialPowerType type, Bool alternate)
	{
		switch (type)
		{
			case SPECIAL_BLACKLOTUS_CAPTURE_BUILDING:
			case SPECIAL_BLACKLOTUS_DISABLE_VEHICLE_HACK:
			case SPECIAL_HACKER_DISABLE_BUILDING:
				return !alternate;
			case SPECIAL_BLACKLOTUS_STEAL_CASH_HACK:
			case SPECIAL_REMOTE_CHARGES:
			case SPECIAL_INFANTRY_CAPTURE_BUILDING:
				return alternate;
			default:
				return false;
		}
	}

	Bool hasRequirements(const CommandButton &button, const Object &actor)
	{
		const Player *player = actor.getControllingPlayer();
		const UpgradeTemplate *upgrade = button.getUpgradeTemplate();
		if ((button.getOptions() & NEED_UPGRADE) && upgrade)
		{
			if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER && !player->hasUpgradeComplete(upgrade))
				return false;
			if (upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT && !actor.hasUpgrade(upgrade))
				return false;
		}
		const SpecialPowerTemplate *power = button.getSpecialPowerTemplate();
		return !(button.getOptions() & NEED_SPECIAL_POWER_SCIENCE) || !power ||
		       power->getRequiredScience() == SCIENCE_INVALID || player->hasScience(power->getRequiredScience());
	}

	// Read the actor's active command set so faction variants and modded power templates keep their rules.
	Bool useUnitAction(const Object *actor, const Object *target, Bool alternate)
	{
		const CommandSet *commands = TheControlBar->findCommandSet(actor->getCommandSetString());
		if (!commands)
			return false;

		for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *button = commands->getCommandButton(i);
			if (!button || !hasRequirements(*button, *actor))
				continue;

			const SpecialPowerTemplate *power = button->getSpecialPowerTemplate();
			if (!target)
			{
				// A remote-charge button without a target detonates charges already planted by this unit.
				if (alternate && button->getCommandType() == GUI_COMMAND_SPECIAL_POWER && power &&
				    power->getSpecialPowerType() == SPECIAL_REMOTE_CHARGES && !(button->getOptions() & COMMAND_OPTION_NEED_TARGET) &&
				    TheActionManager->canDoSpecialPower(actor, power, CMD_FROM_PLAYER, button->getOptions()))
				{
					GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER);
					msg->appendIntegerArgument(power->getID());
					msg->appendIntegerArgument(button->getOptions());
					msg->appendObjectIDArgument(actor->getID());
					return true;
				}
				continue;
			}
			if (!(button->getOptions() & COMMAND_OPTION_NEED_OBJECT_TARGET) || !button->isValidObjectTarget(actor, target))
				continue;

			if (alternate && button->getCommandType() == GUI_COMMAND_FIRE_WEAPON &&
			    fireAtObject(actor, target, button->getWeaponSlot()))
				return true;

			if (button->getCommandType() != GUI_COMMAND_SPECIAL_POWER || !power ||
			    !isFirstPersonPower(power->getSpecialPowerType(), alternate) ||
			    !TheActionManager->canDoSpecialPowerAtObject(actor, target, CMD_FROM_PLAYER, power, button->getOptions()))
				continue;

			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_OBJECT);
			msg->appendIntegerArgument(power->getID());
			msg->appendObjectIDArgument(target->getID());
			msg->appendIntegerArgument(button->getOptions());
			msg->appendObjectIDArgument(actor->getID());
			return true;
		}
		return false;
	}
}

const Weapon *getFirstPersonHeldWeapon(const Object &actor)
{
	// A one-shot order can leave the current slot pointing at the last attack after the lock expires.
	const ModelConditionFlags &conditions = actor.getDrawable()->getModelConditionFlags();
	if (conditions.test(MODELCONDITION_USING_WEAPON_B))
		return actor.getWeaponInWeaponSlot(SECONDARY_WEAPON);
	if (conditions.test(MODELCONDITION_USING_WEAPON_C))
		return actor.getWeaponInWeaponSlot(TERTIARY_WEAPON);
	return actor.getWeaponInWeaponSlot(getFirstPersonTriggerSlot(actor));
}

void issueFirstPersonAction(ObjectID actorID, Bool alternate)
{
	if (!TheTacticalView || TheTacticalView->getFirstPersonObjectID() != actorID ||
	    !TheInGameUI || TheInGameUI->getSelectCount() != 1 || !TheControlBar || !TheActionManager || !TheMessageStream)
		return;

	const Drawable *selected = TheInGameUI->getFirstSelectedDrawable();
	const Object *actor = selected ? selected->getObject() : nullptr;
	if (!actor || actor->getID() != actorID || !actor->isLocallyControlled() ||
	    actor->isEffectivelyDead() || actor->getContainedBy() || actor->isDisabled())
		return;

	ICoord2D center;
	TheTacticalView->getOrigin(&center.x, &center.y);
	center.x += TheTacticalView->getWidth() / 2;
	center.y += TheTacticalView->getHeight() / 2;
	// Including terrain and scenery in this single nearest-hit query keeps hills and buildings solid.
	Drawable *hit = TheTacticalView->pickDrawable(&center, false, static_cast<PickType>(PICK_TYPE_TERRAIN | PICK_TYPE_ALL_DRAWABLES));
	const Object *target = hit ? hit->getObject() : nullptr;
	if (!target)
	{
		if (alternate)
			useUnitAction(actor, nullptr, true);
		return;
	}
	const ObjectShroudStatus shroud = target->getShroudedStatus(actor->getControllingPlayer()->getPlayerIndex());
	if (target == actor || hit->isDrawableEffectivelyHidden() || target->isEffectivelyDead() ||
	    (shroud != OBJECTSHROUD_CLEAR && shroud != OBJECTSHROUD_PARTIAL_CLEAR))
		return;

	if (!useUnitAction(actor, target, alternate) && !alternate)
		fireAtObject(actor, target, getFirstPersonTriggerSlot(*actor));
}
