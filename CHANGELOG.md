# Changelog

## 2.0.0-beta.7

- Hide newly generated spikes during play with a zero-opacity Alpha trigger at the beginning of the level. The spikes stay editable with Hide turned off.
- Keep the trigger in the original paste Undo, reuse it on rebuild, and reject groups containing unrelated objects or conflicting Alpha triggers.
- Continue to recognize older corridors that use the Hide flag.
- Save opacity separately for Turbo checkpoints. Levels with Alpha and other saved trigger effects replay from the start.

## 2.0.0-beta.6

- Keep going when a mistimed click crushes the player into a block. Geometry Dash ended the playtest and Buff took that for the Stop button.
- Repeat a replay that goes wrong, then leave only that check untested. Buff stops after 12 failed replays in a row.
- Keep save states on levels with D, J, S, H and F blocks and Options triggers. They ended at the first one.
- Log which object ends the save states.

## 2.0.0-beta.5

- Use save states with Echo. Its batches never matched the recorded editor frames, so every trial played from the start of the level.
- Run Echo replays as fast as the computer allows instead of in real time. Step lengths, hitboxes and damage are still checked on every step.
- Log how many save states are ready and which value differed when one is rejected.

## 2.0.0-beta.4

- Run the whole cycle with one press of Buff from any state: clear the previous corridor, rescan an edited level, place, time, repair and verify.
- Fix spider clicks. Keep generated spikes out of the teleport beam, which snapped the original player onto them, and add spikes that catch mistimed teleports.
- Test 240 TPS timing on physics rates that do not divide evenly, such as 20,000 TPS. These clicks were reported as off grid.
- Keep every save state when a timing spike is added or removed. Stop a trial once it matches the original again. Retest only open clicks.
- Keep save states on levels with unsupported triggers, up to the first such trigger. Ignore camera, shader and audio triggers.
- Move or remove generated spikes that hit the route instead of ending without a result. Never edit the level's own hazards.
- Try more timing spike positions for each click.
- Add Spacing % to the editor menu, from 10 to 300.
- Detect physics that a TPS bypass runs after the editor update, wherever the recording stopped. Ignore extra physics steps after a complete run. Both ended good runs with "Extra physics steps at the end".

## 2.0.0-beta.2

- Pace fixed-rate editor recordings by observed physics steps. Yield when an editor update has only processed part of its recorded work.
- Display recorded and target TPS separately and identify the exact failed verification check.

## 2.0.0-beta.1

- Add Echo and Silicate alongside Eclipse in the replay library. Show supported file types in Geode and the editor.
- Add Spike margin with a Reset button for the 0.013 default. Spike spacing controls neighboring spikes separately.
- Reuse safe editor checkpoints for Buff timing trials. Report restored trials, skipped steps and full replay fallbacks.
- Make Check read-only and let Recheck correct matching corridor spikes in the selected group. Require a full run with damage enabled for verification.
- Add removable death markers and a contact list for both players.
- Package the TickForge logo and credit flawed.

## 1.9.1

- Prevent timing results when a completed physics step has no primary-player collision sample.
- Stop dispatch immediately if native input injection fails or encounters damage.
- Keep the single/dual-player status accurate when trimming a recording tail.
- Detect changes to temporary Eclipse physics settings between trials.
- Add a **Copy CSV** action to the verified results panel, exporting every timing row with explicit outcomes, including off-grid and surviving variations.
- Clarify empty timing results and report pagination.
- Add regression coverage for missing collision samples, temporary physics changes, dual-player tape trimming, and stale report export.
- Store the complete, buildable source in the repository instead of relying exclusively on an archive.
- Use project-only author branding and mod identifiers throughout the source and package.

The maintenance release preserves corridor geometry and the timing-test workflow. Project-only branding uses a new mod ID; users upgrading from an older package should remove that copy first and reconfigure their settings as needed. Earlier versions remain available in Git history.
