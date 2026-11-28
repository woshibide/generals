// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "GameClient/FirstPersonInput.h"

#include "Common/GameEngine.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/FirstPersonAction.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/FirstPersonMovement.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

namespace
{
Bool canControlView()
{
	return TheGameLogic && !TheGameLogic->isInReplayGame() &&
	       (TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInSkirmishGame()) &&
	       TheTacticalView && !TheTacticalView->isDoingScriptedCamera() &&
	       TheInGameUI && TheInGameUI->getInputEnabled() && TheMouse && TheControlBar &&
	       TheShell && !TheShell->isShellActive() && TheWindowManager && !TheWindowManager->hasModalWindow() &&
	       !TheGameEngine->isTimeFrozen() && !TheGameEngine->isGameHalted();
}

Object *selectedInfantry()
{
	if (TheInGameUI->getSelectCount() != 1)
		return nullptr;
	Drawable *selected = TheInGameUI->getFirstSelectedDrawable();
	Object *actor = selected ? selected->getObject() : nullptr;
	if (!actor || !actor->isLocallyControlled() || !actor->isKindOf(KINDOF_INFANTRY) ||
	    actor->isKindOf(KINDOF_IMMOBILE) || !actor->getAIUpdateInterface() ||
	    actor->isEffectivelyDead() || actor->isDestroyed() || actor->isDisabled() || actor->getContainedBy())
		return nullptr;
	return actor;
}

// GeneralsX @feature Codex 28/11/2026 Refresh the sight when the held weapon changes during a right click.
View::FirstPersonAim getWeaponAim(const Object &actor)
{
	const Weapon *weapon = getFirstPersonHeldWeapon(actor);
	if (!weapon)
		return View::AIM_HIP;
	const DamageType damage = weapon->getDamageType();
	return (damage == DAMAGE_SNIPER || damage == DAMAGE_KILLPILOT) ? View::AIM_SCOPE : View::AIM_SIGHTS;
}
}

Bool FirstPersonInput::canToggle() const
{
	return active() || (canControlView() && !TheInGameUI->isSelecting() &&
	       !TheInGameUI->getGUICommand() && !TheInGameUI->isPlacementAnchored() &&
	       selectedInfantry());
}

void FirstPersonInput::toggle()
{
	if (active())
	{
		leave();
		return;
	}
	if (!canToggle() || !TheMouse->setRelativeMode(true))
		return;
	Object *actor = selectedInfantry();
	if (!TheTacticalView->beginFirstPerson(actor->getID()))
	{
		TheMouse->setRelativeMode(false);
		return;
	}
	m_actor = actor->getID();
	TheLookAtTranslator->releaseCameraControls();
	m_buttons = FP_ACTIVE;
	for (m_toggleMap = TheMetaMap->getFirstMetaMapRec(); m_toggleMap; m_toggleMap = m_toggleMap->m_next)
		if (m_toggleMap->m_meta == GameMessage::MSG_META_TOGGLE_FIRST_PERSON)
			break;
	m_previousStage = TheControlBar->getControlBarStage();
	m_hadPowerShortcuts = TheControlBar->areSpecialPowerShortcutsVisible();
	TheControlBar->hideSpecialPowerShortcut();
	TheControlBar->switchControlBarStage(CONTROL_BAR_STAGE_HIDDEN);
	TheControlBar->setFullViewportHeight();
	TheInGameUI->setCameraTrackingDrawable(false);
	sendInput();
	TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:FirstPersonControls",
	    L"WASD move  |  Shift sprint  |  Space jump  |  C crouch  |  Z prone"));
	TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:FirstPersonActions",
	    L"Left click shoot or interact  |  Right click aim or hack  |  F alternate action  |  Esc exit"));
}

void FirstPersonInput::leave(Bool sendRelease)
{
	if (!active())
		return;
	m_buttons = 0;
	if (sendRelease)
		sendInput();
	m_actor = INVALID_ID;
	m_toggleMap = nullptr;
	TheMouse->setRelativeMode(false);
	TheTacticalView->endFirstPerson();
	TheControlBar->switchControlBarStage(m_previousStage);
	if (m_hadPowerShortcuts)
		TheControlBar->showSpecialPowerShortcut();
}

void FirstPersonInput::sendInput()
{
	m_lastYaw = TheTacticalView->getFirstPersonYaw();
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_FIRST_PERSON_INPUT);
	msg->appendObjectIDArgument(m_actor);
	msg->appendIntegerArgument(m_buttons);
	msg->appendRealArgument(m_lastYaw);
}

void FirstPersonInput::update()
{
	if (!active())
		return;
	Object *selected = canControlView() ? selectedInfantry() : nullptr;
	if (!selected || selected->getID() != m_actor || !TheMouse->isRelativeMode() || !TheTacticalView->isFirstPerson())
	{
		leave();
		return;
	}
	if (m_buttons & FP_AIM)
	{
		const View::FirstPersonAim aim = getWeaponAim(*selected);
		TheTacticalView->setFirstPersonAim(aim);
		if (aim == View::AIM_HIP)
		{
			m_buttons &= ~FP_AIM;
			sendInput();
		}
	}
	const Coord2D delta = TheMouse->consumeRelativeMotion();
	const Real radiansPerCount = 0.0025f * TheTacticalView->getFirstPersonFov() / DEG_TO_RADF(65.0f);
	TheTacticalView->turnFirstPerson(-delta.x * radiansPerCount, -delta.y * radiansPerCount);
	if (m_lastYaw != TheTacticalView->getFirstPersonYaw())
		sendInput();
}

void FirstPersonInput::handleKey(Int key, Int state, Bool down)
{
	if (state & KEY_STATE_AUTOREPEAT)
		return;
	const Int modifiers = ((state & KEY_STATE_SHIFT) ? SHIFT : 0) |
	                      ((state & KEY_STATE_CONTROL) ? CTRL : 0) |
	                      ((state & KEY_STATE_ALT) ? ALT : 0);
	if ((key == KEY_ESC && down) || (m_toggleMap && key == m_toggleMap->m_key &&
	    modifiers == m_toggleMap->m_modState && m_toggleMap->m_transition == (down ? DOWN : UP)))
	{
		leave();
		m_exitKey = down ? key : KEY_NONE;
		return;
	}

	const Int previous = m_buttons;
	Int held = 0;
	switch (key)
	{
	case KEY_W: held = FP_FORWARD; break;
	case KEY_S: held = FP_BACK; break;
	case KEY_A: held = FP_LEFT; break;
	case KEY_D: held = FP_RIGHT; break;
	case KEY_SPACE: held = FP_JUMP; break;
	case KEY_LSHIFT:
	case KEY_RSHIFT:
		if (state & KEY_STATE_SHIFT) m_buttons |= FP_SPRINT;
		else m_buttons &= ~FP_SPRINT;
		break;
	case KEY_C:
		if (down) m_buttons = (m_buttons & ~FP_PRONE) ^ FP_CROUCH;
		break;
	case KEY_Z:
	case KEY_LCTRL:
	case KEY_RCTRL:
		if (down) m_buttons = (m_buttons & ~FP_CROUCH) ^ FP_PRONE;
		break;
	case KEY_F:
		if (down) issueFirstPersonAction(m_actor, true);
		break;
	default: break;
	}
	if (down) m_buttons |= held;
	else m_buttons &= ~held;
	if (m_buttons != previous)
		sendInput();
}

Bool FirstPersonInput::consumeRawInput(const GameMessage *msg)
{
	const GameMessage::Type type = msg->getType();
	if (type == GameMessage::MSG_RAW_KEY_DOWN || type == GameMessage::MSG_RAW_KEY_UP)
	{
		const Int key = msg->getArgument(0)->integer;
		const Int state = msg->getArgument(1)->integer;
		// An exit press owns its repeat and release even after the RTS windows are visible.
		if (m_exitKey != KEY_NONE && key == m_exitKey)
		{
			if (state & KEY_STATE_AUTOREPEAT)
				return true;
			m_exitKey = KEY_NONE;
			if (type == GameMessage::MSG_RAW_KEY_UP)
				return true;
		}
		if (!active())
			return false;
		if (key == KEY_F12) return false; // Keep the game's screenshot binding.
		handleKey(key, state, type == GameMessage::MSG_RAW_KEY_DOWN);
		return true;
	}
	if (!active() || type <= GameMessage::MSG_RAW_MOUSE_BEGIN || type >= GameMessage::MSG_RAW_MOUSE_END)
		return false;
	if (type == GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN || type == GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK)
		issueFirstPersonAction(m_actor, false);
	if (type == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN || type == GameMessage::MSG_RAW_MOUSE_RIGHT_DOUBLE_CLICK)
	{
		const Object *actor = selectedInfantry();
		const View::FirstPersonAim aim = actor ? getWeaponAim(*actor) : View::AIM_HIP;
		if (aim != View::AIM_HIP)
		{
			TheTacticalView->setFirstPersonAim(aim);
			m_buttons |= FP_AIM;
			sendInput();
		}
		else
			issueFirstPersonAction(m_actor, true);
	}
	if (type == GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP && (m_buttons & FP_AIM))
	{
		TheTacticalView->setFirstPersonAim(View::AIM_HIP);
		m_buttons &= ~FP_AIM;
		sendInput();
	}
	return true;
}
