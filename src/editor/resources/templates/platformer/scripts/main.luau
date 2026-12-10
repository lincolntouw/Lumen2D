-- main.luau: a small platformer. Run and jump to collect every coin.
--   Arrows / A D: run    Space / Up / W: jump    R: back to the start
--   M: sound on / off
-- Press F5 in Studio to play. The full API is in docs/SCRIPTING_API.md.

local Level = require("scripts/level")

const SPEED = 280
const JUMP_SPEED = 620
const START_X, START_Y = 80, 380

world.setGravity(0, 1400)

local LEVEL_W, LEVEL_H = Level.build()

-- The player: a physics body. The engine moves it by its velocity (vx, vy),
-- pulls it down with gravity and stops it at solid entities.
local player = world.spawn({
    name = "Player",
    x = START_X, y = START_Y, w = 32, h = 40,
    color = "#4fc3f7",
    physics = true, solid = true,
    lockRotation = true,   -- stays upright
    friction = 0,          -- doesn't stick to walls
    z = 10,
})

camera.follow(player, { smoothing = 0.85, offsetY = -40 })
camera.setBounds(0, 0, LEVEL_W, LEVEL_H)

-- HUD: screenSpace pins it to the window, so the camera doesn't move it.
local hud = world.spawn({
    name = "Coin counter",
    x = 12, y = 12, w = 180, h = 30,
    color = "#99000000", textColor = "#ffd54f", bold = true, textSize = 16,
    screenSpace = true, z = 100,
})

local coins, total = 0, 0
for _, e in world.all() do
    if e.name == "Coin" then total += 1 end
end

local function updateHud()
    hud.text = string.format("Coins  %d / %d", coins, total)
end
updateHud()

-- Sounds: load them once, play them as often as you like.
local jumpSound = Sound.new("assets/jump.wav", { volume = 0.5 })
local coinSound = Sound.new("assets/coin.wav", { volume = 0.6 })

-- player.touched is a Signal: it fires with the entity the player touched.
player.touched:connect(function(other)
    if other.name == "Coin" then
        other:destroy()
        coins += 1
        updateHud()
        coinSound.speed = 1 + coins * 0.05   -- a little higher for every coin
        coinSound:play()
        camera.shake(3, 0.12)
        if coins == total then
            hud.text = "All coins!"
            print("You collected every coin!")
        end
    end
end)

local function backToStart()
    player.x, player.y = START_X, START_Y
    player.vx, player.vy = 0, 0
end

-- One-off key presses are events: input.keyPressed fires with the key's name.
input.keyPressed:connect(function(key)
    if key == "R" then
        backToStart()
    elseif key == "M" then
        Sound.setMasterVolume(Sound.getMasterVolume() > 0 and 0 or 1)
    end
end)

game.updated:connect(function(dt)
    local dir = 0
    if input.isKeyDown("Left") or input.isKeyDown("A") then dir -= 1 end
    if input.isKeyDown("Right") or input.isKeyDown("D") then dir += 1 end
    player.vx = dir * SPEED

    local jump = input.isKeyDown("Space") or input.isKeyDown("Up") or input.isKeyDown("W")
    if jump and player.onGround then
        player.vy = -JUMP_SPEED   -- negative is up
        jumpSound:play()
    end

    -- Fell off the level: back to the start.
    if player.y > LEVEL_H + 200 then
        backToStart()
    end

    -- Coins bob up and down.
    for _, e in world.all() do
        if e.name == "Coin" then
            e.rotation += 120 * dt
        end
    end
end)
