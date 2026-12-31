# First-person arms across a campaign transition

Use a fresh, disposable Allied Assault home directory with stock packs.
The test writes screenshots, autosaves and a save named `armstest`.
Copy `viewmodel_transition.cfg` into the temporary profile's `main` directory.
Start a single-player client with `+exec viewmodel_transition.cfg`.
Keep the client offline and muted. For unattended checks use a minimized
window on a virtual display. Allow the renderer to continue drawing frames.

Inspect all four captures in the temporary screenshots directory.

1. In `arms_before`, check the M1 Garand and the arm supporting it on m1l2a.
2. In `arms_after`, confirm the same weapon and visible arm on m1l2b
   **before** any weapon input. The transition uses `gamemap` so the game
   restores the persistent inventory.
3. In `arms_pistol`, confirm a normal pistol equip with the hand visible.
4. In `arms_restored`, confirm reloading the save restores the rifle and arm.

A briefing screen or an incomplete load makes the run inconclusive.
On slower machines, increase the waits before `finishloadingscreen`.
Check the client log for the map change and successful save and load.
