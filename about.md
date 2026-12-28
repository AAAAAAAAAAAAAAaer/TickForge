# TickForge 1.9.1

**Work on a copy.** Buff can move or remove existing hazards, including hand-placed objects. Choose a dedicated group. Select a previous TickForge group to repair its corridor.

1. Open the matching level and Start Pos. Disable other playback bots and external noclip.
2. Open **Buff**. Choose **Record** and press Stop at the end of the route, or use **Import macro** for an Eclipse GDR2 replay. Let the import finish.
3. Use **Match** to set the timing interval to the recorded physics rate. Select **Presses**, **Presses + releases** or **Route only**. Choose **Buff** to apply edits.
4. Wait for **0 deaths**. This requires a full replay with damage on and covers the recorded range only. **Recheck** tests the current geometry without editing it. Use **Options** to change the timing test.

A **1F** press must fail early, late and skipped. Releases need both adjacent timings to fail. **Swift** groups repeated presses on the same button and step. **Show all** lists surviving variations and off-grid inputs. **Copy CSV** exports every timing row, not just the current page.

**Turbo** resumes supported trials from checkpoints. Dynamic layouts can require full replays. **Recording trail** controls the hitbox preview. Eclipse physics and noclip changes are temporary.

Stop keeps completed edits. Existing hazard corrections can require separate Undo actions. **Trim** tests matching spikes before removal and can open gaps. Undo restores a trimmed set. Capture again after changing the level.
