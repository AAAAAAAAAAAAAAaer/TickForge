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

This maintenance release preserves the existing mod ID, saved settings, corridor geometry, and timing-test workflow. The previous version's source archive is retained in the repository for rollback.
