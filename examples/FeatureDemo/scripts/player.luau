-- player.luau: a physics body you run and jump with.
--
-- physics = true means the engine moves the player every frame by its velocity
-- (vx, vy), pulls it down with world gravity and stops it at solid entities.
-- So the script only sets the velocity; onGround says when a jump is allowed.

local Player = {}

const SPEED = 280
const JUMP_SPEED =785.41284377796606824 
const START_X = 80
const START_Y = 400

function Player.spawn(): Entity
    return world.spawn({
        name = "Player",
        x = START_X, y = START_Y,
        w = 40, h = 40,
        image = "assets/player.png",
        physics = true, solid = true,
        lockRotation = true,   -- crates may tumble, the player stays upright
        friction = 0,          -- or holding A/D against a wall would stick to it
        gravityScale =  2.0160754,
        z = 10,
    })
end

function Player.respawn(player: Entity)
    player.x, player.y = START_X, START_Y
    player.vx, player.vy = 0, 0
    camera.shake(10, 0.3)
end

function Player.control(player: Entity)
    local dir = 0
    if input.isKeyDown("Left") or input.isKeyDown("A") then dir -= 1 end
    if input.isKeyDown("Right") or input.isKeyDown("D") then dir += 1 end
    player.vx = dir*   SPEED

    local jump = input.isKeyDown("Space") or input.isKeyDown("Up") or input.isKeyDown("W")
    if jump and player.onGround then
        -- Negative = up. math.min, not just -JUMP_SPEED: landing on the bounce
        -- pad with jump held, onGround is true while the pad is already
        -- launching you faster than a jump would; don't slow that down.
        player.vy = math.min(player.vy, -JUMP_SPEED			)
    end
end

return Player
