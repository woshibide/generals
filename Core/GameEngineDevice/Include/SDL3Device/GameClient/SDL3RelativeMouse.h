/*
**  Command & Conquer Generals Zero Hour(tm)
**  SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <SDL3/SDL.h>
#include "Lib/BaseType.h"

// GeneralsX @feature Codex 27/11/2026 Share first-person mouse capture across SDL game clients.
class SDL3RelativeMouse
{
public:
	Bool isEnabled() const { return m_window != nullptr; }

	Bool setEnabled(SDL_Window *window, Bool enabled)
	{
		if (enabled == isEnabled())
			return true;

		if (enabled)
		{
			if (!window || SDL_GetKeyboardFocus() != window)
				return false;
			SDL_GetMouseState(&m_cursorPosition.x, &m_cursorPosition.y);
			if (!SDL_SetWindowRelativeMouseMode(window, true))
				return false;
			m_window = window;
		}
		else
		{
			// Restore the RTS pointer before SDL flushes synthetic motion on mode change.
			// Losing focus must never warp the cursor over another window.
			if (SDL_GetKeyboardFocus() == m_window)
				SDL_WarpMouseInWindow(m_window, m_cursorPosition.x, m_cursorPosition.y);
			if (!SDL_SetWindowRelativeMouseMode(m_window, false))
				return false;
			m_window = nullptr;
		}
		m_motion.zero();
		return true;
	}

	// Collect before the bounded RTS event queue. Fast mice can generate hundreds of events per frame.
	Bool collectMotion(const SDL_MouseMotionEvent &event)
	{
		if (!m_window)
			return false;
		if (event.windowID == SDL_GetWindowID(m_window))
		{
			m_motion.x += event.xrel;
			m_motion.y += event.yrel;
		}
		return true;
	}

	Coord2D consumeMotion()
	{
		const Coord2D motion = m_motion;
		m_motion.zero();
		return motion;
	}

private:
	SDL_Window *m_window = nullptr;
	Coord2D m_cursorPosition = {};
	Coord2D m_motion = {};
};
