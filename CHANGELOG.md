# Changelog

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
