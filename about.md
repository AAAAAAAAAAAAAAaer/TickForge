# TickForge 2.0.0 beta 6
By flawed

## Supported macros
- **Echo** .echo (ECH2 v3–6 and META) and .echo.json
- **Silicate** .slc, .slc1, .slc2, .slc3
- **Eclipse** .gdr2 and binary GDR2 files named .gdr.json

Choose **Import** to search the replay folders or browse to a file. Replays require matching physics. Use a single attempt at constant TPS.

## Editor tools
Record or import a route on a copy of the level, then press **Buff**. One press runs the whole cycle: it removes the previous corridor, rescans an edited level, places spikes, times every click, repairs and finishes with a full run with damage on. **Check** only scans. **Recheck** retests the spikes already in the selected group. Use a dedicated group.

**Spike margin** controls the minimum distance from the recorded hitbox in editor units. Reset restores **0.013**. Zero requests the closest safe fit. **Spacing %** sets the gap between neighboring spikes, from 10 to 300 percent of the player size. Above 95 the player may fit through.

**Turbo replays** saves the game state at every click and starts the next test from there. Unsupported triggers end the save states at that point in the level. Verification still needs a full run from the beginning with damage enabled. Use **Deaths** to review or remove temporary markers. Stop cancels testing. Editor Undo reverses completed edits.
