<p align="center">
  <img src="assets/tickforge.png" alt="TickForge logo" width="144" height="144">
</p>

# TickForge 1.9.1

Geometry Dash 2.2091 · Geode 6.1.0 · Android ARM · Windows x64 · macOS

### Android preview

1. Download **tickforge.tickforge.geode** from the [Android release](https://github.com/AAAAAAAAAAAAAAaer/TickForge/releases/tag/v1.9.1-android.1). One package covers ARM64 and ARMv7. Leave it intact.
2. Back up any older TickForge package outside your Geode mods folder. Install the new package through Geode, restart the game and check that TickForge is enabled.
3. Open a duplicate level, tap **Buff** and record a short route. Stop, choose **Match** and try **Recheck** before editing. Start with short recordings, especially on 32-bit devices. Long runs at high TPS can use several GB of memory.

The Android build uses standalone tests under ARM emulation. In-game touch controls and live playback still need device testing. For a bug report, include your device, Android version, Geometry Dash and Geode versions, TPS and a short reproduction.

### Windows preview

1. Open the [Windows x64 preview](https://github.com/AAAAAAAAAAAAAAaer/TickForge/releases/tag/v1.9.1-win64.1) and download **tickforge.tickforge.geode** under Assets. Leave the package intact. The original v1.9.1 download is for Mac.
2. Close Geometry Dash. In Steam, open Geometry Dash → Manage → Browse local files. Back up any previous TickForge package outside `geode/mods` and place the new file there.
3. Launch the game and check the Geode mod list. Use a duplicate level to record a short route, stop and run Recheck. Test Eclipse import separately with a known replay.

Windows gameplay still needs in-game verification. If you report an issue, include the release tag or workflow run number, OS, GD and Geode versions, TPS and first failing frame.

**Use a copy of the level.** During recording and diagnostics TickForge inspects native hazard candidates for both players and records contact intervals. Blocks and gameplay triggers remain active. The Geode log includes each player, hazard ID, zero-based physics steps and the first pair of overlapping rectangles per interval. An imported capture must reach the last input and its tail.

**Buff** can correct existing hand-placed hazards and nearby buried TickForge spikes. It recognizes older corridor spikes by their settings. Choose the original group to repair an existing corridor. Previous objects get separate Undo actions. New objects stay in the Buff batch. The search minimizes distance on the 0.001-unit editor grid including unchanged axes. It checks the full route and solid bounds, including conservative boxes for slopes and rotations. Exhausting a search or hitting inconsistent object state stops the check without claiming success. Only a proven lack of clear positions permits collision repair to remove a hazard.

Corrected sections are replayed with damage enabled. A final full replay starts from the original starting state without cached skips or hazard filtering. A failed replay can trigger another diagnostic pass. Zero deaths applies only to the recorded range. Check the finish separately if play continues beyond that point.

**Faster timing tests** are automatic with Turbo enabled. Each pass replays the original route from the start and caches up to 768 complete editor frame boundaries. Early, late, skipped and repair trials reuse the closest available checkpoint at least two physics ticks before the first changed input. The final original replay still starts at the beginning.

Checkpoint reuse targets static single-player layouts. Dual, platformer, unsupported triggers, moving geometry and some interactive objects require full replays. The HUD shows Resume F followed by the next simulated step on a successful restore. The checker compares the approach hitboxes and the player state at the changed input. If they diverge, it drops the cache and reruns the trial from the beginning. The Geode log reports reused physics steps and fallback counts. Surviving variations still run through the recorded end.

**Automatic repair cleanup** runs during the final replay. Buff tests the route with nearby superseded corridor spikes switched off. It removes them from the level and the same Undo action only when their replacements preserve local spacing and previously blocked timings. The results show the removal count. Stop cancels pending cleanup. This cleanup is separate from collision correction.

**1F counter** runs by default with Buff. The three input options include Route only, which runs correction and a damage-on full check without thousands of input variants. Each press must survive at its recorded time and fail one target tick early, one tick late and when omitted. Optional release checks use the two adjacent ticks. Buff tries up to three safe spike positions per surviving variation. After a retained edit the counter restarts for a final pass on the finished layout. Stopping leaves the spikes in the editor and discards the provisional report.

The results list starts with verified one-frame windows when present. Show all includes surviving tests and off-grid inputs. If there are no verified windows, the report shows all tests. Recheck verifies the existing geometry without adding or moving spikes. Options opens the timing controls. F is the zero-based recorded physics step. Seconds are relative to the start of the recording. The header gives the window duration at the selected TPS. A fixed row required a successful repair during testing. Changing the level invalidates the report. **Copy CSV** copies all verified timing rows, including off-grid entries and open variations, for analysis in a spreadsheet.

**Swift x3** means three presses of one button by the same player in one physics step. The number comes from the recorded presses, excluding releases. The checker shifts the burst together, preserves event order and counts one window. Other buttons and players stay independent. The tests measure local timing. They cannot rule out every alternate route or force a difference when two timings have identical collisions.

Each new Buff batch goes on one unused editor layer, including any spikes added by timing retries. TickForge checks both layer slots on existing objects and skips layer 0, locked layers and your current layer. It leaves your selection and group settings alone. Look for the layer number in the placement message and results. If no suitable layer remains, Buff stops without adding hazards. Existing batches stay where they are.

See [the controls guide](about.md) for recording, import and verification.

## Placement and replay

The single Buff action measures a hidden quarter-scale spike, builds an index of both players’ pre- and post-collision rectangles and places the corridor before timing checks start. Stopping or failing a replay leaves the corridor available for inspection and undo.

Placement uses the full recorded trajectory independently of the event list. Horizontal gaps use player width, vertical gaps use height, and diagonal gaps use the distance between the closest spike edges scaled by each player dimension. The spacing threshold is 0.89. Interpolation limits spacing overshoot between physics samples. The mod samples exposed edges at bends and size transitions, resets across large jumps and checks the final editor hitboxes against the route. The target is approximate. Safety checks can leave larger openings at crossings, teleports and turns. The ends are open. Stationary frames do not create duplicate spikes.

Timing tests can add a closer spike if a shifted input survives and the alternate route can be separated. Each addition is retried. An ineffective retry spike is removed when the same undo batch is still current. The tests check the original again at the end. The planner allows 75,000 new objects, 16,000,000 recorded steps and 16,000,000 editor frames. Target TPS ranges from 1 to 999,999 and does not override game physics.

The editor reuses the recorded frame durations and input steps. If the native time accumulator comes up exactly one step short in regular playback, the player gets one more update using the recorded final step duration. The last step must actually run. Other shortfalls, input drift and changed physics still fail verification. Turbo adjusts the work between redraws using recorded time. A repeated lead-in gets up to 80 ms or 4,096 frames per batch. From 40 ms before the first affected tick through 80 ms after the last of the old and shifted ticks, the budget returns to 36 ms or 1,024 frames. Elsewhere the budget is 60 ms or 2,048 frames, with 36 ms or 1,024 frames within 40 ms of an input. Limits are checked between complete native frames. Turning Turbo off restores 6 ms or 24 frames. Long batches can delay Stop by up to a batch plus the current native update.

## Six-digit targets

Record or import at the intended physics rate, then use Match. At 100,000 TPS the step limit covers 160 seconds. At 999,999 TPS it covers about 16 seconds. Very long runs can consume several GB of memory. Start with a short section. A segmented tape avoids growth copies. Dense collision indexes use a hierarchy over runs of recorded rectangles and test all potentially overlapping samples.

At all target rates each replay step duration and each pre-change player rectangle must match the recording exactly. An early or late trial must land on a real boundary within 0.00002% of one target tick. Presses too close to another action on the same button or to a recording boundary can be off grid. At six digits Buff stops before placing spikes when no press can be tested both ways.

The first 160 eligible alternate rectangles are retained. TickForge also samples later divergence and the largest deviation. If a variation survives, it tries up to three different placements, checking each spawned rectangle against the whole original route. Fine candidates use a 0.001-unit position grid and require over 0.00003 units of clearance. If an extra spike remains, a final pass repeats all timing trials with further placement disabled. The original must still pass. Trim has its own scan and verification passes.

A tight press must fail one target tick early, one target tick late and when omitted. Optional release checks test the two neighbors only. These are local tests of the recorded inputs and current editor geometry. Identical paths, coordinate rounding, simultaneous clicks and gameplay changes can make some timings inseparable. Recheck after saving and reopening, especially for very small clearances.

## Eclipse

The searchable picker lists local Eclipse replays with .gdr2 and .gdr.json names. It reads standard binary EclipseBot GDR2, including separate player streams. Empty files, legacy text formats, unsupported extensions, recorded deaths and invalid frame deltas are rejected. Only regular files up to 16 MiB with at most 400,000 inputs are supported. The importer schedules inputs on the same progress counter as the installed Eclipse bot. It records the resulting physics step for each input. Let the importer run for half a second after the last input. The macro is read-only. Imports temporarily set Eclipse Physics Bypass to the file rate for capture and replay. A mismatched observed rate rejects the recording. Eclipse noclip is temporarily disabled during testing. These settings are restored after use. Turn off other bots and damage overrides.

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

The packaging target does not install automatically. To install manually on macOS, quit Geometry Dash, back up your existing package, then put `tickforge.tickforge.geode` in the game's `Contents/geode/mods` folder. Remove any older TickForge package first; the project-only mod ID uses separate settings. Your Geometry Dash levels are unaffected.

## Standalone checks

From this directory, use CMake 3.25 or later and a C++23 compiler with std::format support. These tests do not launch the game.

```sh
cmake -S . -B checks -DTICKFORGE_TESTS_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build checks --config Release --parallel 4
ctest --test-dir checks -C Release --output-on-failure
```

The import test also accepts replay paths as arguments. To compare the two versions, unpack the rollback archive and point the following command at its old source directory. It runs one warm-up and nine timed pairs for each case. Use a quiet machine.

```sh
python3 tools/compare.py /path/to/rollback/TickForge results.csv 9
```

The benchmark measures CPU-side workloads with generated routes. It checks matching spike coordinate signatures, clearance queries and event results. Total route time includes capture, rate calculation, indexing, planning and validation. Standalone query time is reported separately. RSS is the process high-water mark in bytes.
