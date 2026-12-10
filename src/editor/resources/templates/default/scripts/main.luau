-- main.luau: the entry point of your game (set as "main" in project.lumen).
-- Press F5 in the editor to play, Shift+F5 to stop.
-- The full API is described in docs/SCRIPTING_API.md.

local utils = require("scripts/utils")

print("Hello from Lumen2D!")

-- The level: a big floor so you can see the world scroll when the camera follows.
local LEVEL_W, LEVEL_H = 2000, 1200
world.spawn({ name = "Level", x = 0, y = 0, w = LEVEL_W, h = LEVEL_H, color = "#262c38", z = -10 })

-- The player: a box you move with the arrow keys or WASD.
local player = world.spawn({
    name = "Player",
    x = 100, y = 100,
    w = 40, h = 40,
    color = "#4fc3f7",
    text = "You",
    z = 10,
})

-- Some decoration that bobs and spins.
local spinners = {}
for i = 1, 6 do
    table.insert(spinners, world.spawn({
        name = "Spinner" .. i,
        x = 120 * i, y = 320,
        w = 30, h = 30,
        color = utils.randomColor(),
    }))
end

-- Optional: make the camera follow the player (the world then scrolls around it).
-- camera.follow(player, { smoothing = 0.85 })
-- camera.setBounds(0, 0, LEVEL_W, LEVEL_H)   -- don't scroll past the level edges

local SPEED = 260

-- Events are Signals: connect a function and it runs every time the event
-- fires. connect returns a Connection; call :disconnect() on it to stop.
input.keyPressed:connect(function(key)
    if key == "Space" then
        player.color = utils.randomColor()   -- Space: a new colour
    end
end)

-- game.updated fires every frame; dt is the seconds since the last one.
game.updated:connect(function(dt)
    local dx, dy = 0, 0
    if input.isKeyDown("Left") or input.isKeyDown("A") then dx -= 1 end
    if input.isKeyDown("Right") or input.isKeyDown("D") then dx += 1 end
    if input.isKeyDown("Up") or input.isKeyDown("W") then dy -= 1 end
    if input.isKeyDown("Down") or input.isKeyDown("S") then dy += 1 end

    -- Keep the player inside the level when the camera follows it, else on screen.
    local maxW, maxH = LEVEL_W, LEVEL_H
    if not camera.target() then
        maxW, maxH = game.screenSize()
    end
    player.x = utils.clamp(player.x + dx * SPEED * dt, 0, maxW - player.w)
    player.y = utils.clamp(player.y + dy * SPEED * dt, 0, maxH - player.h)

    for i, spinner in spinners do
        spinner.rotation += (60 + i * 30) * dt
        spinner.y = 320 + math.sin(game.time() * 2 + i) * 40
    end
end)
