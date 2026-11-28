# Plan: Modern Warfare 2 first-person mode for Zero Hour heroes

## Context
The user wants a second mashup plan next to the parked CS 1.6 one (`PLAN-cs-first-person-heroes.md`): C&C Generals Zero Hour (GeneralsX, macOS) x Call of Duty: Modern Warfare 2 (2009, IW4 engine).
When the player controls a hero, a key switches to first person with MW2 movement, gunplay, health model and killstreaks.
It is a transplant: MW2 mechanics rebuilt in GeneralsX C++, one process, no bridge.
Scope is single-player and skirmish only; first person is refused in network games.
On approval this plan is saved as `PLAN-mw2-first-person-heroes.md` in the repo root, and the CS plan stays untouched.

Loadouts (from the user):
- Black Lotus: no gun (she cannot shoot in vanilla Generals). Her slot is the MW2 Predator Missile laptop, plus a heartbeat sensor on the HUD. Knife melee only.
- Colonel Burton: M240 plus C4 (MW2 remote-detonated C4, because he can plant bombs).
- Jarmen Kell: Intervention.
- Everyone: MW2 knife melee (lunge).
- Economy: MW2 killstreaks replace the CS buy menu. No perks in v1.

## Sources (public only, no Ghidra)
The user asked to rely on public sources rather than decompiling MW2.
- Quake III Arena GPL source (`github.com/id-Software/Quake-III-Arena`, `code/game/bg_pmove.c`): IW4 movement descends from it, so it is the base for friction, acceleration, step and slide.
- IW4L (`github.com/vladtrc/iw4L`): open-source Rust MW2 runtime with implemented movement and combat. Read its design notes and movement code for IW4-specific behaviour (sprint, mantle, ADS move scale).
- IW4x client source (iw4x GitHub organisation): dvar names and defaults.
- Public weapon stat tables (community MW2 weapon data, e.g. Denkirson's tables and the CoD wiki) for damage, range, fire rate, ADS time, reload, hip spread, move speed.
- Every number lands in a table in `docs/WORKDIR/planning/2026-10-mw2-first-person-heroes.md` with its source URL.
- Licences are checked in Phase 0 and written into that doc; Quake 3 is GPLv2. We reimplement and never paste reference code into the repo (AGENTS.md rule 10). No MW2 assets are used; all visuals and sounds are vanilla Zero Hour.

## Shared groundwork with the CS plan
Both plans need the same camera, input and logic-controller layer.
Build it once as a neutral `FirstPerson` module with a rule-set interface (`FirstPersonRules`), so CS and MW2 become two rule sets on one framework.
This plan only implements the MW2 rule set; the CS rule set can be added later without touching the framework.

## Route and ownership contract
- Logic owns the hero; while first person is on, its AI is idled and pathfinding bypassed.
- The client owns the camera, mouse look, HUD and the Predator missile view.
- Input crosses as a new network-range message `MSG_FIRST_PERSON_INPUT` (buttons, yaw, pitch), appended before the `1900` marker in `Core/GameEngine/Include/Common/MessageStream.h`, so replays stay deterministic.
- Control returns to RTS mode on toggle, death, containment, save/load or a cinematic. While a Predator missile flies, control returns to the hero when it hits or after its fuel time.
- First-person state (ammo, killstreak count, regen timer) is not saved in v1.

## Numbers
- Logic runs at 30 fps. IW4 runs server frames at 20 Hz but pmove per usercmd; we run 4 movement substeps of 1/120 s per logic frame, as in the CS plan.
- Scale: IW4 units are inches, a standing player is about 70 units; a hero is 12 world units tall. One constant `kIwUnitsPerWorldUnit = 6`.
- Movement dvars to confirm in Phase 0: `g_speed` 190, `g_gravity` 800, `jump_height` 39, `player_sprintSpeedScale` 1.5, `player_sprintTime` 4 s, crouch and prone speed scales, weapon `moveSpeedScale` (LMG and sniper slower), ADS move scale.
- Health: 100, regeneration after a delay with no damage (exact delay and rate from IW4x dvars). Red screen-edge damage overlay.

## Phase 0: references (about 0.5 day)
1. Clone Quake 3, IW4L and the IW4x client into `~/wip/references/` (outside the repo, read-only).
2. Fill the numbers doc: movement dvars, the four weapons, knife lunge range, C4, Predator missile (speed, boost, fuel time, blast radius), heartbeat sensor (range, cone, refresh), killstreak thresholds.
3. Build an oracle harness in `~/wip/references/mw2-oracle/` from Quake 3 `bg_pmove.c` plus the IW4 deltas, printing per-tick position and velocity for scripted inputs.

## Phase 1: framework, camera and mouse look (client, about 2 days)
Same as CS plan Phase 1, built as the neutral `FirstPerson` module:
1. `MSG_META_TOGGLE_FIRST_PERSON` on `V` (`MetaEvent.cpp` names and `generateMetaMap`).
2. `FirstPersonTranslator` at priority 15 in both `GameClient.cpp` translator lists; entry needs exactly one own, alive, uncontained `KINDOF_HERO` and no network game.
3. `Mouse::setRelativeMode` and float relative-motion accumulation in both `SDL3Mouse.cpp` copies.
4. `W3DView` eye on bone `BIP01 HEAD` via `getCurrentWorldspaceClientBonePositions`, near clip 0.5, FOV 65 (MW2 default `cg_fov`) applied through `get3DCamera()->Set_View_Plane`, own drawable skipped, skybox on, behind-building markers off, control bar hidden.
5. ADS zoom changes FOV per weapon; Intervention ADS uses a scope overlay.

## Phase 2: MW2 movement in logic (about 1-2 weeks)
1. `GameLogic/FirstPerson/IwMovement.{h,cpp}`: pure functions on `WWMath`, ported in spirit from Quake 3 pmove with IW4 changes: ground friction and acceleration, air control, jump by height, sprint (forward only, timed, breaks ADS and firing), crouch, prone, mantle over low obstacles, step-up, slope limit, weapon and ADS move scale.
2. `FirstPersonTrace.cpp` (shared with CS): terrain via `getLayerHeight`, impassable pathfinder cells as walls, structures and vehicles as boxes or cylinders via `ThePartitionManager->iterateObjectsInRange`.
3. `FirstPersonLogic`: handlers in `GameLogicDispatch.cpp`; each frame idles the AI, runs substeps, then `setTransformMatrix`, `updateLayer`, physics velocity for animation, `MODELCONDITION_MOVING` (precedent `RailedTransportDockUpdate.cpp:290-306`). Prone and crouch map to the closest vanilla infantry model conditions.

## Phase 3: weapons, damage and health (about 1 week)
1. `IwWeapons` table: M240, Intervention, knife, C4, laptop. Hip spread, ADS spread, view kick per shot, fire rate, damage with min/max range falloff, hit-location multipliers (head, neck, torso, limbs), reload and ADS times.
2. Hitscan from the eye with `GameLogicRandomValueReal` spread; trace terrain, structures, vehicles and infantry cylinders split into hit locations. Damage through `Object::attemptDamage` with `DAMAGE_SMALL_ARMS`, so Generals armour still protects tanks and buildings. Light bullet penetration through thin cover is out of v1.
3. Knife: melee with lunge (snap toward a target within range), one-hit kill on infantry.
4. Burton's C4: throw a charge that sticks to the first surface; second press detonates. Spawn a vanilla `TimedC4Charge`-style object but detonate on command instead of a timer.
5. Health model for the controlled hero: damage goes through Generals as usual, plus MW2 regeneration after the no-damage delay while in first person.
6. Feedback: vanilla ZH fire sounds via `AudioEventRTS`, muzzle FX for other viewers, view kick, hit marker.

## Phase 4: Lotus's laptop and heartbeat sensor (about 4-6 days)
1. Laptop (slot 1): pressing fire opens the Predator missile. A logic missile object (vanilla ZH missile model) spawns high above the hero and falls; steer with mouse yaw and pitch through `MSG_FIRST_PERSON_INPUT`, boost on fire, explode on impact with an MW2 blast radius. The camera rides the missile with a black-and-white overlay and target boxes. The hero stands still and is vulnerable meanwhile, as in MW2.
2. Cooldown: Lotus's laptop missile uses a fixed cooldown (number from the Phase 0 doc) because she cannot earn kills with a gun.
3. Heartbeat sensor: HUD panel showing enemy units within range in a forward cone, refreshed on a pulse, read from client-visible positions. Rendering only, no logic effect.
4. Her vanilla hacks stay out of v1, as agreed in the CS plan; the laptop slot can host them later.

## Phase 5: killstreaks (about 1 week)
Kills made in first person count; the streak resets when the hero dies or leaves first person. Each reward is a logic message, so replays and tests work without the screen.
1. 3 kills, UAV: reveal enemy units on the radar and minimap for 30 s, reusing the vanilla Spy Satellite reveal.
2. 4 kills, Care Package: a vanilla supply-drop crate lands at a marked spot; picking it up refills ammo or grants a random streak.
3. 5 kills, Predator Missile: the same missile as Lotus's laptop (shared code).
4. 7 kills, Harrier Strike: a vanilla ZH airstrike object list at a marked spot (e.g. the A-10 strike OCL).
5. HUD shows the streak count and the reward on `4`.

## Out of scope for v1
Multiplayer, perks, attachments beyond the fixed loadouts, bullet penetration, grenades and flash/stun, last stand, prone diving, killstreaks above 7, Lotus's vanilla hacks, gun viewmodels (no MW2 assets), saving first-person state, Generals backport. The base game must still compile, because shared Core files change.

## Verification
1. `fp_movement_tests` CMake target with plain asserts against the Phase 0 oracle: acceleration curve, stop distance, jump apex 39 units, sprint duration and speed, crouch and prone speed, step-up, slope limit, wall slide. Tolerance 0.1 IW units per tick.
2. Weapon tests: shots to kill at short and long range per weapon, head multiplier, fire-rate cadence, ADS spread versus hip spread.
3. Build both games: `cmake --build build/macos-vulkan --target z_generals` and the Generals target.
4. In-game after each phase via `./scripts/build/macos/deploy-macos-zh.sh`, skirmish, `screencapture -l` screenshots:
   - Phase 1: head-height view, mouse look, own model hidden, no black horizon, control bar returns on exit.
   - Phase 2: walk, sprint runs out after 4 s, jump, crouch, prone, mantle, blocked by buildings, pathfinding resumes after exit.
   - Phase 3: Intervention one-shot to the torso on a Red Guard, M240 barely scratches a tank, C4 throw and detonate destroys a structure, health regenerates.
   - Phase 4: Lotus missile steers, boosts and kills, heartbeat shows enemies in front only.
   - Phase 5: 3, 4, 5 and 7 kills unlock the rewards, death resets the streak.
5. Replay check: record a skirmish with first-person use, play it back, no desync message.
6. Update `docs/WORKLOG/2026-10-DIARY.md` before each commit.
