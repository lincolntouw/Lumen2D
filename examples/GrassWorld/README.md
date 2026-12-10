# Grass World

An endless top-down meadow made from a seed: shades of green grass, tufts and flowers, trees you
walk behind, and a player who slides around the trunks. Open this folder in Lumen2D Studio
(**File > Open Folder**) and press **F5**.

| Key | |
|---|---|
| WASD / arrows | walk |
| Shift | run |
| R | a new world (a random seed) |

What it shows (all in `scripts/main.luau`, about 200 lines):

- **Infinite, seeded generation.** The ground is made in chunks of 8 x 8 tiles around the camera
  and destroyed when far away. Each chunk has its own `Random.new("seed:x:y")`, so it always
  comes out the same; the shades come from `math.noise`.
- **Hitboxes.** Trees are `solid` with a hitbox at the bottom of the trunk; the player's hitbox is
  its feet.
- **A kinematic character.** `player:move(dx, dy)` slides along trunks; no physics bodies needed.
- **Y-sort** (project setting): lower things are drawn in front, so you walk behind the leaves.
- **A walking spritesheet.** `assets/player_walk.png` is 4 x 3 frames (walk cycle x down / up /
  right); `player:playAnimation({ from = 5, to = 8, fps = 8 })` plays a row, `flipX` makes
  right into left.
- **`canQuery = false`** on the grass and decorations: they're only there to look at, so
  queries, touches and raycasts skip them.
- **Signals and sound.** `game.updated:connect(...)` runs the game loop, `input.keyPressed`
  makes a new world on R, and `Sound.play("assets/step.wav", ...)` plays a footstep whenever a
  foot lands in the walk cycle (a slightly different pitch each time).

The pictures in `assets/` are tiny pixel art drawn at 3x, with the project's **Antialiasing**
off for crisp pixels. `step.wav` is a short burst of filtered noise.
