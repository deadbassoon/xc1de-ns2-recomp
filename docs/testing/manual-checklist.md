# Manual checklist

Checks no tier can automate yet, each with the issue that added it and why it cannot be automated. Run the relevant
ones when a change touches the area; the dev panel's verify queue shows an issue's own steps. Remove an entry when an
automated check replaces it.

| Area | Check | Why manual | Added by |
|---|---|---|---|
| ui | Menus and the battle HUD move smoothly at 120 fps (no 30 Hz stepping); A/B with the dev panel pin on `[xc1de] ui_lerp` | perception; the cadence tool (`uicap.py`) needs a screen capture | 0013 |
| gfx | Each "beyond console" graphics switch visibly changes the picture and Apply works live | visual judgement; golden images arrive with 0007 | 0012 |
| input | F4 and ZL+R3 open nothing (no empty destination picker); ZL+R3 reaches the game | the picker is an overlay window with no state probe | 0025 |
