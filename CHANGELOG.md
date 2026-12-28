# Changelog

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
