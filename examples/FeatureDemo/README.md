# Feature Demo

A small platformer that uses every part of the Lumen2D API so far. Open this folder in
Lumen2D Studio (**File > Open Folder**) and press **F5**.

| Key | |
|---|---|
| Arrows / WASD | move |
| Space / Up / W | jump |
| Click | inspect what's under the mouse, or drop a box there |
| Q | print what's around the player |
| E | push wave: kicks everything near you away |
| I | open/close the inventory window |
| Z | zoom |
| F | fullscreen (exported game only) |
| R | respawn |
| Esc | quit (in Studio: stop) |

Collect the coins, dodge the red spinner and reach the green goal.

## Where each feature is

| Feature | Where |
|---|---|
| Scene editor, start scene | `scenes/level.scene` (set as **Start scene** in `project.lumen`) |
| `require` | `scripts/main.luau` loads the other scripts |
| Physics: `solid`, `physics`, gravity, `onGround` | platforms and crates in the scene, `scripts/player.luau` |
| `gravityScale` | the "Feather Crate" (falls slowly) |
| `mass`, `friction` | the Heavy Crate (mass 6, hard to push), the Ice Block (slides), dropped boxes (random mass) |
| `anchored` | the orange Lift in `scripts/main.luau`, which carries you up to a coin |
| Rotation, `lockRotation` | crates and the pink ball tumble; the player has `lockRotation` |
| `bounciness` | the pink Ball, and the blue Bounce Pad (above 1: launches you) |
| `Joint.hinge`, `Joint.rope` | the Seesaw, and the Wrecking Ball swinging on a rope (`scripts/main.luau`) |
| `applyImpulse`, `collided` | E pushes everything near you away; hard hits shake the camera, the ball changes colour and thuds |
| `touched` / `touchEnded` | coins (`scripts/coins.luau`), goal (`scripts/main.luau`) |
| Signals: `connect`, `once` | every event: `game.updated`, `player.touched`, `window.closed`, ... |
| `input.keyPressed`, `input.mousePressed` | the key table and clicks in `scripts/main.luau` |
| `Sound.new`, `Sound.play` | the coin pickup and the ball's bounces (`assets/*.wav`) |
| `entity:overlaps` (rotated) | the spinner in `scripts/main.luau` |
| `world.query`, `entity:overlapping` | clicking and Q in `scripts/main.luau` |
| `camera` | follow, bounds, zoom, shake, `screenToWorld` (the HUD) |
| `task` | `wait`, `spawn`, `delay`, `defer`, `cancel` in `scripts/main.luau` |
| `Color` | `fromHex`, `fromRGB`, `fromHSV`, `lerp`, `toHex` |
| `game.window` | title shows the score, F fullscreen, Esc quits |
| `Window.new` | inventory and "you win" windows (`scripts/windows.luau`) |
| Types, `const` | every script type-checks cleanly, even with `--!strict` |

`types/` and `.vscode/` are only for editing in VS Code with luau-lsp.
