# Plan: Counter-Strike 1.6 first-person mode for Zero Hour heroes

## Context
The user wants a mashup of C&C Generals Zero Hour (GeneralsX source port, macOS) and Counter-Strike 1.6.
When the player controls a hero, they can press a key and play that hero in first person, with CS 1.6 movement, weapon feel, hit model and a buy menu.
This is a transplant: CS mechanics rebuilt in GeneralsX C++, one process, no bridge.
Scope is single-player and skirmish only; multiplayer is out of scope and FPS mode is refused in network games.

Loadouts (from the user):
- Black Lotus: USP with silencer. Her hacking abilities are absent while in first person.
- Colonel Burton: M249 ("machine gun"), plus C4 because he can plant bombs.
- Jarmen Kell: AWP.
- Everyone: knife (the CS default slot 3).

Facts that shape the design:
- CS 1.6 itself is closed source and the user does not own it.
  The references are HLSDK (`pm_shared.c`, Valve SDK licence, non-commercial) and ReGameDLL_CS (reverse-engineered CS game DLL, GPLv3).
  Neither is public domain; both are fine for this private build.
  We reimplement from them and never paste their code into the repo (AGENTS.md rule 10).
- No CS assets (models, sounds, sprites) can be used, because the user does not own CS.
  All visuals and sounds come from vanilla Zero Hour assets.
  There is no first-person gun model in v1.
- Game logic runs at 30 frames per second (`Core/Libraries/Source/WWVegas/WWLib/WWCommon.h:62`).
  CS movement is frame-rate dependent, so we run 4 movement substeps of 1/120 s per logic frame and interpolate view yaw across them.
- Scale: a hero is a cylinder 12 units tall with radius 10 (`AmericaInfantry.ini:509`); a CS player is 72 units tall.
  One constant, `kCsUnitsPerWorldUnit = 6`, converts all CS distances, speeds and gravity.

## Route and ownership contract
- Logic owns the hero.
  While FPS mode is on, the hero's AI is idled and pathfinding is bypassed; a logic-side controller moves it from input messages.
- The client owns the camera, mouse look, HUD and buy-menu screen.
- Input crosses as a new network-range message, `MSG_FIRST_PERSON_INPUT`, appended before the `1900` marker in `Core/GameEngine/Include/Common/MessageStream.h`.
  It carries the button bitmask and view yaw/pitch, one per logic frame.
  Going through the command stream keeps replays working and the simulation deterministic.
- Control returns to RTS mode when the player presses the toggle again, when the hero dies or gets contained, on save/load, or when a cinematic starts.
- FPS state (ammo, kevlar, C4) is not saved in v1; it resets on load.

## Phase 0: references and oracle harness (about 0.5 day)
1. Clone into `~/wip/references/` (outside the repo, read-only):
   - `github.com/ValveSoftware/halflife` (for `pm_shared/pm_shared.c`, `pm_math.c`)
   - `github.com/s1lentq/ReGameDLL_CS` (for `regamedll/dlls/wpn_shared/wpn_usp.cpp`, `wpn_m249.cpp`, `wpn_awp.cpp`, `wpn_c4.cpp`, `wpn_knife.cpp`, `player.cpp` hit groups, kevlar and buy prices, `pm_shared.cpp` CS changes)
2. Build a small oracle harness in `~/wip/references/cs-oracle/` that compiles the original movement code with a flat-ground and box-wall trace and prints per-tick position and velocity for fixed input scripts.
   It stays outside the repo because it contains Valve and GPL code.
3. Write `docs/WORKDIR/planning/2026-10-cs-first-person-heroes.md` with this plan, the contract and the chosen numbers (the skill's MODLOG).

## Phase 1: first-person camera and mouse look (client only, about 2 days)
First slice: select Burton, press the toggle key, see through his eyes, look around with the mouse.
1. New meta command `MSG_META_TOGGLE_FIRST_PERSON` (default key `V`) in the meta block of `MessageStream.h`, plus a name in `GameMessageMetaTypeNames[]` (`Core/GameEngine/Source/GameClient/MessageStream/MetaEvent.cpp:74`), a `CASE_LABEL` in `MessageStream.cpp`, and a default binding in `generateMetaMap()`.
   Meta values sit below 1000, so replays are unaffected.
2. New `FirstPersonTranslator` at priority 15 (after Window, before MetaEvent), installed in both `GameClient.cpp` translator lists (`GeneralsMD/.../GameClient.cpp:300`, `Generals/.../GameClient.cpp:290`).
   While active it swallows mouse and movement keys, so RTS hotkeys and edge scroll never fire.
   Entry requires exactly one selected own `KINDOF_HERO` that is alive and not contained, and no network game; otherwise it shows a clear UI message.
   Reuse `iNeedAHero()` logic (`CommandXlat.cpp:970`) and `getFirstSelectedDrawable()`.
3. Relative mouse: add `Mouse::setRelativeMode(Bool)` in `Core/GameEngine/Include/GameClient/Mouse.h`, implemented in both `SDL3Mouse.cpp` copies with `SDL_SetWindowRelativeMouseMode`.
   Accumulate raw `xrel/yrel` as floats in `SDL3Mouse::translateMotionEvent` (currently truncated to Int at `SDL3Mouse.cpp:710`) and expose them through a new `Mouse::consumeRelativeMotion()`.
   Sensitivity uses the CS formula: `m_yaw = 0.022 deg * sensitivity` per count.
4. Camera in `W3DView` (`Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DView.cpp`), modelled on the slaved-bone camera (`buildCameraTransform`, 402-437):
   - New `setFirstPersonTarget(Drawable*, yaw, pitch)`; at the end of `update()` the eye goes to bone `BIP01 HEAD` via `getCurrentWorldspaceClientBonePositions` (`Drawable.cpp:838`), and the camera is set with `set3DCameraLookAt` so terrain and clip planes refresh.
   - Keep `m_isUserControlled` true and move `m_pos` with the hero, so the terrain draw region (257 cells at low pitch) and the audio listener follow.
   - Near clip plane: use 0.5 instead of `NearZ` (10) while in FPS mode.
   - FOV: apply 90 degrees horizontal through `get3DCamera()->Set_View_Plane`, because `setFieldOfView` only reaches the camera in debug builds (`W3DView.cpp:844`).
   - Skip drawing the hero's own drawable in `drawDrawable` (not `setDrawableHidden`, which logic also toggles).
   - Turn off behind-building silhouettes (`m_enableBehindBuildingMarkers`) and turn on the skybox (`m_drawSkyBox`) while in FPS mode, restoring both on exit.
5. Hide the control bar with `HideControlBar(true)` on entry and restore it on exit (`ControlBarCallback.cpp:531`).

## Phase 2: CS movement in game logic (about 1-2 weeks)
1. `GeneralsMD/Code/GameEngine/Source/GameLogic/FirstPerson/CsMovement.{h,cpp}`: pure functions with no engine dependencies, operating on a `CsMoveState` and a `CsTrace` interface.
   It ports `PM_Friction`, `PM_Accelerate`, `PM_AirAccelerate`, `PM_AirMove`, `PM_WalkMove` (step-up of 18 CS units), `PM_FlyMove` (plane clipping), `PM_Jump`, duck, the 0.7 ground-normal rule, and CS 1.6 values (`sv_accelerate 5`, `sv_airaccelerate 10`, `sv_friction 4`, `sv_stopspeed 75`, `sv_gravity 800`, jump 268 u/s, max speed per weapon).
   All math goes through `WWMath` (`Core/Libraries/Source/WWVegas/WWMath/wwmath.h`).
2. `CsTrace.cpp`: the hull trace (a cylinder of the hero's radius and height) against:
   - terrain via `TheTerrainLogic->getLayerHeight` with normals (`TerrainLogic.h:231`), including bridges;
   - impassable cells (cliffs, water, map edge) from the pathfinder (`AIPathfind.h:202-213`) treated as walls;
   - structures and vehicles, gathered with `ThePartitionManager->iterateObjectsInRange` and tested as boxes or cylinders from `GeometryInfo`; other infantry do not block.
   There is no usable logic ray or hull query today (`GeometryInfo::isIntersectedByLineSegment` treats everything as a sphere), so this is new code.
3. `FirstPersonLogic.{h,cpp}`: a logic-side controller for the one active hero.
   - `GameLogic::logicMessageDispatcher` (`Core/GameEngine/Source/GameLogic/System/GameLogicDispatch.cpp:455`) handles `MSG_FIRST_PERSON_INPUT` and `MSG_FIRST_PERSON_TOGGLE`; handlers are declared in both `GameLogic.h` files.
   - Each logic frame: idle the AI (`setLocomotorGoalNone`), run 4 substeps, then `setTransformMatrix`, `pathfinder()->updateLayer`, set the physics velocity (so the run animation speed matches, `W3DModelDraw.cpp:1972`), and set or clear `MODELCONDITION_MOVING` (precedent: `RailedTransportDockUpdate.cpp:290-306`).
   - Exits cleanly on death, containment, save/load and cinematics.

## Phase 3: weapons and hit model (about 1 week)
1. `CsWeapons.{h,cpp}`: a data table for USP-S, M249, AWP, knife and C4, with values from ReGameDLL (damage, range modifier, cycle time, clip, reserve ammo, reload time, spread function, recoil punch, max move speed, AWP zoom levels 40 and 10 degrees, USP silencer toggle).
2. Firing in logic: the ray goes from the eye along view plus spread, using `GameLogicRandomValueReal` for determinism.
   It traces terrain (a new heightfield ray march), structures and vehicles (box or cylinder), and infantry (a cylinder split into CS hit groups by height: head x4, chest x1, stomach x1.25, legs x0.75).
   Damage = CS damage x range falloff x hit-group multiplier, applied with `Object::attemptDamage` using `DAMAGE_SMALL_ARMS` (`Object.cpp:1873`), so Generals armour tables still scale damage against tanks and buildings.
   No wall penetration in v1.
3. C4 for Burton: hold fire for 3 s to plant (as in CS), creating the vanilla `TimedC4Charge` the way `SpecialAbilityUpdate::createSpecialObject` does (`SpecialAbilityUpdate.cpp:1621`), stuck to the structure under the crosshair or placed on the ground.
   The Generals countdown and explosion stay.
4. Feedback: Generals fire sounds through `AudioEventRTS` (`Core/GameEngine/Include/Common/AudioEventRTS.h`), the hero's own fire FX at the muzzle bone for other viewers, and view punch on the camera.

## Phase 4: HUD and buy menu (about 3-5 days)
1. HUD drawn in `InGameUI::postDraw` (pattern: `InGameUI.cpp:4155`): a CS-style crosshair whose gap grows with spread, health, kevlar, clip and reserve ammo, money, an AWP scope overlay, and a hit marker.
2. Buy menu on `B`: CS categories, CS prices, paid from the player's Generals cash.
   It only opens inside a buy zone, meaning within a set radius of one of the player's own Command Center or Barracks.
   Items in v1: primary and secondary ammo, kevlar, kevlar + helmet, HE grenade.
   Kevlar reduces incoming damage to the controlled hero with the CS armour formula (ratio 0.5, bonus 0.5).
3. Every buy is a logic message, so a buy is testable without the screen and works in replays.

## Out of scope for v1
Multiplayer, wall penetration, flashbang and smoke grenades, a first-person gun model, Black Lotus's laptop, saving FPS state, backporting to the Generals base game.
The base game must still compile, because shared Core files change.

## Verification
1. Headless movement oracle: a `cs_movement_tests` CMake target (no framework, plain asserts) feeds input scripts into `CsMovement` and compares against numbers recorded from the Phase 0 harness: ground acceleration curve, friction stop distance, jump arc, strafe-jump speed gain over 10 jumps, step-up, slope limit, wall slide.
   Tolerance: 0.1 CS units per tick.
2. Weapon tests in the same target: spread per state (standing, moving, airborne, ducking), cycle time and range falloff versus the ReGameDLL values.
3. Build both games: `cmake --build build/macos-vulkan --target z_generals` and the Generals target.
4. In-game, after each phase: deploy with `./scripts/build/macos/deploy-macos-zh.sh`, start a skirmish (or a ZH mission with Burton), take screenshots of the game window with `screencapture -l`, and check:
   - Phase 1: the view is at head height, mouse look works, the hero model is hidden, there is no black horizon, and the control bar is hidden and comes back on exit.
   - Phase 2: walking, jumping, strafe-jumping, blocked by buildings, step-up on slopes, the run animation plays, and pathfinding resumes after exit.
   - Phase 3: hitting a Red Guard in the head kills them faster than in the body, tanks barely take damage, C4 destroys a structure.
   - Phase 4: buying deducts Generals cash, and kevlar reduces damage.
5. Replay check: record a skirmish with FPS use, play the replay back, and confirm there is no desync message.
6. Update `docs/WORKLOG/2026-10-DIARY.md` before each commit (AGENTS.md rule 9).
