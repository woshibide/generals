// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Common/GameType.h"
#include "Common/MessageStream.h"

class MetaMapRec;
enum ControlBarStages CPP_11(: Int);

// GeneralsX @feature Codex 27/11/2026 Own local input capture and send replayable infantry commands.
class FirstPersonInput
{
public:
	Bool active() const { return m_actor != INVALID_ID; }
	Bool canToggle() const;
	void toggle();
	void leave(Bool sendRelease = true);
	void update();
	Bool consumeRawInput(const GameMessage *msg);

private:
	void sendInput();
	void handleKey(Int key, Int state, Bool down);
	ObjectID m_actor = INVALID_ID;
	Int m_buttons = 0;
	Int m_exitKey = 0;
	Real m_lastYaw = 0.0f;
	ControlBarStages m_previousStage{};
	Bool m_hadPowerShortcuts = false;
	const MetaMapRec *m_toggleMap = nullptr;
};
