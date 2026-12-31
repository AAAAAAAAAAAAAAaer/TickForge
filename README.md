<p align="center">
  <img src="assets/tickforge.png" alt="TickForge logo" width="144" height="144">
</p>

# TickForge 2.0.0-beta.7

By flawed · Geometry Dash 2.2091 · Geode 6.1.0 · Android ARM · Windows x64 · macOS

### Test the preview

Quit Geometry Dash, back up your current TickForge packages outside the mods folder, and install `tickforge.tickforge.geode`. The same file covers Windows, Android and macOS. Restart and check for version 2.0.0-beta.7 by flawed. Use a duplicate level with a dedicated, unused group. Start with a short recording on 32-bit devices.

1. Record or import a route. Pick the correct starting position and match the recording physics.
2. Set **Spike margin** (0 to 30 editor units from the route) and **Spacing %** (10 to 300 percent of the player size between neighboring spikes). Above 95 the player may fit through the gaps.
3. Press **Buff**. One press removes the previous corridor on this route, rescans the level if it changed, places spikes, times every click, repairs, and ends with a full run with damage on. Press it again after any change.
4. **Check** scans without editing. **Recheck** retests and repairs the spikes already in the group. **Deaths** lists diagnostic markers. Editor Undo reverses edits.

**Use a copy of the level.** During recording and diagnostics TickForge inspects native hazard candidates for both players and records contact intervals. Blocks and gameplay triggers remain active. The Geode log includes each player, hazard ID, zero-based physics steps and the first pair of overlapping rectangles per interval. An imported capture must reach the last input and its tail.

**Buff** and **Recheck** limit corrections to matching corridor spikes. Older spikes are recognized by settings and group, so avoid putting hand-made lookalikes in that group. Other collisions stop correction. Choose the original group to repair an existing corridor. Previous objects get separate Undo actions. New objects stay in the Buff batch. The search minimizes distance on the 0.001-unit editor grid including unchanged axes. It checks the full route and solid bounds, including conservative boxes for slopes and rotations. A generated spike with no clear position, or one that keeps hitting the route, is removed. Hazards that belong to the level are never edited.

Corrected sections are replayed with damage enabled. A final full replay starts from the original starting state without cached skips or hazard filtering. A failed replay can trigger another diagnostic pass. Zero deaths applies only to the recorded range. Check the finish separately if play continues beyond that point.

**Turbo replays** saves the game state in the original run at the last whole editor frame, or Echo batch, before each clicked step. Each trial restores the nearest state before its changed input. Adding or removing a timing spike keeps the states. A trial that returns to exactly the original player state after its changed input has survived, and stops there. Memory is capped at 128 MB, so very long routes can share a state between clicks.

The HUD shows the click, the shift being tested and the 1F count. Player state, command history and the approach are checked for divergence. A mismatch replays that trial from the start; three mismatches turn save states off for the pass. Visual, camera and audio triggers are ignored. An unsupported trigger, animated or custom orb, breakable block or collectible ends the save states shortly before its position. Turn Turbo off for a comparison run. A resumed trial cannot replace the full verification run.

**Spider clicks.** Geometry Dash casts a narrow beam from the player to the far surface when a spider teleports, and the player snaps to the first hazard in it. TickForge keeps its spikes out of every recorded beam, and catches mistimed clicks at the edge of the strip next to it.

**1F counter** runs by default with Buff. The three input options include Route only, which runs correction and a damage-on full check without thousands of input variants. Each press must survive at its recorded time and fail one target tick early, one tick late and when omitted. Optional release checks use the two adjacent ticks. Buff tries several safe spike positions per surviving variation. It keeps the spike margin first, and goes closer only when a click has no other way to become 1F. A second pass retests only the clicks that are still open. Stopping leaves the spikes in the editor and discards the provisional report.

The results list starts with verified one-frame windows when present. Show all includes surviving tests and off-grid inputs. If there are no verified windows, the report shows all tests. Check is read-only. Recheck can move or remove matching hazards. Options opens the timing controls. F is the zero-based recorded physics step. Seconds are relative to the start of the recording. The header gives the window duration at the selected TPS. A fixed row required a successful repair during testing. Changing the level invalidates the report. **Copy CSV** copies all verified timing rows, including off-grid entries and open variations, for analysis in a spreadsheet.

**Swift x3** means three presses of one button by the same player in one physics step. The number comes from the recorded presses, excluding releases. The checker shifts the burst together, preserves event order and counts one window. Other buttons and players stay independent. The tests measure local timing. They cannot rule out every alternate route or force a difference when two timings have identical collisions.

Each new Buff batch goes on one unused editor layer, including any spikes added by timing retries. TickForge checks both layer slots on existing objects and skips layer 0, locked layers and your current layer. It leaves your selection and group settings alone. Look for the layer number in the placement message and results. If no suitable layer remains, Buff stops without adding hazards. Existing batches stay where they are.

See [the controls guide](about.md) for recording, import and verification.

## Placement and replay

The single Buff action measures a quarter-scale spike, builds an index of both players’ pre- and post-collision rectangles and places the corridor before timing checks start. New spikes keep their Hide flag off. TickForge adds a zero-duration Alpha trigger near the beginning, targeting only the dedicated spike group at 0% opacity. The spikes stay lethal and can be edited normally. The first paste includes the trigger in the same Undo action. A rebuild can reuse it. Corridors from earlier builds still work with their original Hide setting. Stopping or failing a replay leaves the corridor available for inspection and undo.

Placement uses the full recorded trajectory independently of the event list. Horizontal gaps use player width, vertical gaps use height, and diagonal gaps use the distance between the closest spike edges scaled by each player dimension. The default spacing threshold is 89%. Interpolation limits spacing overshoot between physics samples. The mod samples exposed edges at bends and size transitions, keeps teleports separate from ordinary movement and checks the final editor hitboxes against the route. The target is approximate. Safety checks can leave larger openings at crossings, teleports and turns. The ends are open. Stationary frames do not create duplicate spikes.

Timing tests can add a closer spike if a shifted input survives and the alternate route can be separated. Each addition is retried. An ineffective retry spike is removed when the same undo batch is still current. The tests check the original again at the end. The planner allows 75,000 new objects, 16,000,000 recorded steps and 16,000,000 editor frames. Target TPS ranges from 1 to 999,999 and does not override game physics.

The editor reuses the recorded frame durations and input steps. If the native time accumulator comes up exactly one step short in regular playback, the player gets one more update using the recorded final step duration. The last step must actually run. Other shortfalls, input drift and changed physics still fail verification. Turbo adjusts the work between redraws using recorded time. Turbo aims for 9–15 ms of work per redraw, with a cap of 1,024–4,096 native updates depending on proximity to an input. With Turbo off the budget is 6 ms or 24 updates. Echo paces its physics to real time and runs it outside the editor update. TickForge then repeats the same batch within that budget, so replays run as fast as the Mac or PC allows with every step length and check unchanged. Stop is checked between batches. A single expensive native update can exceed the target.

## Six-digit targets

Record or import at the intended physics rate, then use Match. At 100,000 TPS the step limit covers 160 seconds. At 999,999 TPS it covers about 16 seconds. Very long runs can consume several GB of memory. Start with a short section. A segmented tape avoids growth copies. Dense collision indexes use a hierarchy over runs of recorded rectangles and test all potentially overlapping samples.

At all target rates each replay step duration and each pre-change player rectangle must match the recording exactly. An early or late trial must land on a real step. When a target tick is at least 20 steps but not a whole number of them, such as 240 at 20,000 TPS, the last step inside the tick is used, which is slightly stricter. Presses too close to another action on the same button or to a recording boundary can be off grid. At six digits Buff stops before placing spikes when no press can be tested both ways.

The first 160 eligible alternate rectangles are retained. TickForge also samples later divergence and the largest deviation. If a variation survives, it tries different placements, checking each spawned rectangle against the whole original route. Fine candidates use a 0.001-unit position grid and require over 0.00003 units of clearance. The original must still pass afterward with every spike in place. Trim has its own scan and verification passes.

A tight press must fail one target tick early, one target tick late and when omitted. Optional release checks test the two neighbors only. These are local tests of the recorded inputs and current editor geometry. Identical paths, coordinate rounding, simultaneous clicks and gameplay changes can make some timings inseparable. Recheck after saving and reopening, especially for very small clearances.

## Import

- Echo supports ECH2 v3–6 and META in `.echo`, plus `.echo.json`.
- Silicate supports `.slc`, `.slc1`, `.slc2` and `.slc3`.
- Eclipse supports `.gdr2` and binary GDR2 files named `.gdr.json`.

Use the searchable library or browse to a file. Use one constant-rate attempt, at most 16 MiB and 400,000 inputs. Export variable-rate recordings at a constant rate before import. Pick the matching level, start position and physics options yourself. The importer does not recreate every bot-specific setting or correction. Disable other playback bots and damage overrides.

Inputs are scheduled on GD's progress counter. Allow half a second after the last input. TickForge can temporarily set Eclipse Physics Bypass to match the file and disable Eclipse noclip during tests. Changed settings are restored afterward. The observed physics rate must match the recording.

## Maintenance

Trim is available after recording and under Options on the results panel. This separate maintenance operation can undo the continuous spacing. It checks the original group, the level with matching spikes ignored, and a reduced set. It requires matching tested results before deletion and a full unfiltered damage check afterward. Older files have no ownership marker. Keep hand-placed spikes out of the group. One Undo restores a trimmed set.

## Code layout

- `core/` contains the compact recording, sparse input changes, spatial queries, timing and correction algorithms. The game-independent code is covered directly by the test suite.
- `src/` coordinates recording, placement, verification and trim. Game object access stays on the editor update thread.
- `native/` contains Geode controls, checkpoint handling and the Eclipse settings adapter. `main.cpp` registers the game hooks.
- `tests/` compiles the same session code against a simulated editor and includes failure injection and reference comparisons. `tools/` contains paired performance checks.

## Build

Set GEODE_SDK to the Geode SDK directory and run from this directory. Use Geode CLI 4.0.1 or newer. On Windows use an x64 developer shell with LLVM, Ninja and the Visual Studio C++ tools. The default Eclipse header path assumes Steam is installed in its standard location. To override it pass -DECLIPSE_HEADERS=/path/to/the/parent/of/eclipse.eclipse-menu to CMake. The source was developed against the Eclipse 1.10.2 headers.

Android builds use the [Android workflow](.github/workflows/android.yml). It compiles both ABI variants with NDK r29, verifies the Eclipse headers, runs the standalone tests under QEMU and merges the ARM libraries with Geode CLI. To build locally with the same SDK, put the Eclipse 1.10.2 headers in `deps/eclipse.eclipse-menu/` and use the NDK toolchain with `ANDROID_STL=c++_shared`. Pair `arm64-v8a` with `GEODE_TARGET_PLATFORM=Android64` and `armeabi-v7a` with `GEODE_TARGET_PLATFORM=Android32` in separate build directories.

Windows (PowerShell, adjust the path for your Steam library)

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang "-DECLIPSE_HEADERS=C:/Program Files (x86)/Steam/steamapps/common/Geometry Dash/geode/unzipped"
cmake --build build --parallel 4
```

macOS (universal by default)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The packaging target does not install automatically. To install manually on macOS, quit Geometry Dash, back up your existing package, then put `tickforge.tickforge.geode` in the game's `Contents/geode/mods` folder. Remove any older TickForge package first. The project-only mod ID uses separate settings. Your Geometry Dash levels are unaffected.

## Standalone checks

From this directory, use CMake 3.25 or later and a C++23 compiler with std::format support. These tests do not launch the game.

```sh
cmake -S . -B checks -DTICKFORGE_TESTS_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build checks --config Release --parallel 4
ctest --test-dir checks -C Release --output-on-failure
```

The import test also accepts replay paths as arguments. To compare the two versions, point the following command at the 1.9.1 source directory. It runs one warm-up and nine timed pairs for each case. Use a quiet machine.

```sh
python3 tools/compare.py /path/to/rollback/TickForge results.csv 9
```

The benchmark measures CPU-side workloads with generated routes. It checks step counts, rates, dual-player flags and clearance queries. Spike signatures are recorded separately because margin rules changed. Total route time includes capture, rate calculation, indexing, planning and validation. Standalone query time is reported separately. RSS is the process high-water mark in bytes.
