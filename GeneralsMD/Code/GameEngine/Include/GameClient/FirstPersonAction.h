#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Object;
class Weapon;

// GeneralsX @feature Codex 28/11/2026 Follow the active weapon animation and the player's selected mode.
const Weapon *getFirstPersonHeldWeapon(const Object &actor);

// GeneralsX @feature Codex 27/11/2026 Resolve a first-person click against the current view.
void issueFirstPersonAction(ObjectID actorID, Bool alternate);
