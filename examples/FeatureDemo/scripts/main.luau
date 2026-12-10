-- Lumen2D Feature Demo
--
-- A tiny platformer that touches every part of the API so far:
--   scenes      the level is scenes/level.scene (the project's start scene):
--               open it in Studio to move platforms and coins around
--   physics     solid platforms, a physics player, falling crates, gravity,
--               mass (the heavy crate), friction (the ice block), anchored (the lift),
--               bounciness (ball, bounce pad), rotation (crates tumble)
--   joints      a hinged seesaw and a wrecking ball on a rope (Joint.hinge / rope)
--   forces      E pushes everything nearby away (applyImpulse), collided thuds
--   collisions  touched (coins, goal), overlaps (spinning hazard), world.query (clicks)
--   signals     entity.touched / collided, input.keyPressed / mousePressed,
--               game.updated, window.closed / resized (:connect, :once)
--   sound       Sound.new / Sound.play: coins and bounces
--   camera      follow with smoothing, bounds, zoom, shake, screen <-> world
--   task        wait, spawn, delay, defer, cancel
--   Color       fromHex, fromRGB, fromHSV, lerp, toHex
--   windows     game.window (title, fullscreen, quit) and Window.new (inventory, win screen)
--   require     the scripts next to this one
--
-- Press F5 in Studio to play. Changes to game.window (title, fullscreen) only
-- show up in the exported game (Build > Build Game), since in Studio the game
-- runs in the Viewport tab.
 
  

local util = require("scripts/util")
local Player = require("scripts/player")
local Coins = require("scripts/coins")
local Windows = require("scripts/windows")

const LEVEL_W = 2400
const LEVEL_H = 540
const TITLE = "Lumen2D Feature Demo"

-- World and window ---------------------------------------------------------

world.setGravity(0, 1400)
game.window.title = TITLE
game.window.resized:connect(function(w, h)
    print(string.format("Game window is now %.0fx%.0f", w, h))
end)

-- The player and camera ----------------------------------------------------

local player = Player.spawn(   )
camera.follow(player, { smoothing = 0.85, offsetY = -40 })
camera.setBounds(0, 0, LEVEL_W, LEVEL_H)   -- never show outside the level

-- HUD: screenSpace = true pins it to the window (x/y are window pixels), so
-- camera movement, zoom and shake don't move it.
local hud = world.spawn({ name = "HUD", x = 12, y = 12, w = 300, h = 28, color = "#99000000", z = 100, screenSpace = true })

local score, total = 0, 0
local startTime = game.time()
local won = false

local function placeHud()
    hud.text = string.format("Coins %d / %d     Time %.1f", score, total, game.time() - startTime)
end

-- Coins (coins.luau) --------------------------------------------------------

local coinSound = Sound.new("assets/coin.wav", { volume = 0.6 })

total = Coins.setup(player, function()
    score += 1
    coinSound:play()
    camera.shake(4, 0.15)
    Windows.setCoins(score)
    game.window.title = string.format("%s - %d/%d coins", TITLE, score, total)
    if score == total then
        print("All coins collected!")
    end
end)

-- Spinning hazard: entity:overlaps uses the real rotated box ----------------

local spinner = world.find("Spinner") :: Entity
local red, yellow = Color.fromHex("#ff5252"), Color.fromRGB(255, 214, 0)

local function hurt()
    warn("Ouch! Back to the start.")
    Player.respawn(player)
end
   
-- Goal: touching it opens the "you win" window ------------------------------

-- The lift: anchored, so gravity and pushes don't move it, only its own
-- velocity. It carries whatever stands on it. Bounce it between two heights.
local lift = world.find("Lift") :: Entity
const LIFT_TOP = 220
const LIFT_BOTTOM = 440
const LIFT_SPEED = 80
lift.vy = -LIFT_SPEED
local function moveLift()
    if lift.y <= LIFT_TOP then
        lift.vy = LIFT_SPEED
    elseif lift.y >= LIFT_BOTTOM then
        lift.vy = -LIFT_SPEED
    end
end

-- Joints: the seesaw turns around its middle (limited to +-12 degrees), the
-- wrecking ball hangs on a rope and gets a shove to start it swinging.
local seesaw = world.find("Seesaw") :: Entity
Joint.hinge(seesaw, nil, { x = seesaw.x + seesaw.w / 2, y = seesaw.y + seesaw.h / 2, minAngle = -12, maxAngle = 12 })

local wreckingBall = world.find("Wrecking Ball") :: Entity
Joint.rope(wreckingBall, nil, { bx = 1390, by = 0 })
wreckingBall:applyImpulse(500 * wreckingBall.mass, 0)

-- collided: hard hits shake the camera; the ball changes colour on every
-- bounce, with a thud as loud as the hit (Sound.play: fire and forget).
local ball = world.find("Ball") :: Entity
ball.collided:connect(function(_other, info)
    if info.speed > 150 then
        ball.color = Color.fromHSV(math.random(), 0.6, 1)
        Sound.play("assets/bounce.wav", { volume = math.min(1, info.speed / 900), speed = 0.9 + math.random() * 0.2 })
    end
end)
for _, e in world.all() do
    if e.physics and e.name ~= "Ball" then
        e.collided:connect(function(_other, info)
            if info.speed > 700 then
                camera.shake(math.min(8, info.speed / 150), 0.15)
            end
        end)
    end
end

-- E: a push wave. Every physics body near the player gets kicked away from it.
local function pushWave()
    local px, py = player.x + player.w / 2, player.y + player.h / 2
    for _, e in world.query(px - 200, py - 200, 400, 400) do
        if e.physics and e ~= player and not e.anchored then
            local dx, dy = e.x + e.w / 2 - px, e.y + e.h / 2 - py
            local dist = math.max(20, math.sqrt(dx * dx + dy * dy))
            local strength = 600 * e.mass * (1 - math.min(dist, 200) / 220)
            e:applyImpulse(dx / dist * strength, dy / dist * strength - 150 * e.mass)
        end
    end
    camera.shake(5, 0.2)
end

local goal = world.find("Goal") :: Entity
player.touched:connect(function(other)
    if other == goal and not won then
        won = true
        local seconds = game.time() - startTime
        print(string.format("Reached the goal in %.1f s with %d/%d coins", seconds, score, total))
        Windows.showWin(seconds, function()
            -- Closing the window starts a new run.
            won = false
            startTime = game.time()
            Player.respawn(player)
        end)
    end
end)
player.touchEnded:connect(function(other)
    if other == goal then
        print("Stepped off the goal")
    end
end)

-- The goal blinks until it's reached (task.spawn + task.wait loop).
local blink = task.spawn(function()
    while true do
        goal.color = if goal.color == "#66bb6a" then "#a5d6a7" else "#66bb6a"
        task.wait(0.4)
    end
end)

-- Some task examples -------------------------------------------------------

task.defer(function()
    print(string.format("Loaded %d entities, %d coins. typeof(player) = %s",
        #world.all(), total, typeof(player)))
end)

-- The help text disappears after a while.
task.delay(15, function()
    local help = world.find("Help")
    if help then help.visible = false end
end)

-- Stop blinking after a minute.
task.delay(60, function()
    task.cancel(blink)
    goal.color = "#66bb6a"
end)

-- Clicking: world.query at the mouse --------------------------------------

local function click()
    local mx, my = input.mousePosition()   -- already in world coordinates
    local hits = world.query(mx, my)
    local top = hits[1]
    if top and top.name == "Box" then
        top:destroy()
    elseif top and top ~= hud then
        print(string.format("Clicked %s at (%.0f, %.0f), %.0fx%.0f, colour %s",
            top.name, top.x, top.y, top.w, top.h, top.color))
    else
        -- Nothing there: drop a box with a random colour and mass (heavier =
        -- darker). Boxes are solid, so they stack and can be pushed. They
        -- disappear after 10 seconds.
        local mass = 0.5 + math.random() * 3
        local box = world.spawn({
            name = "Box",
            x = mx - 14, y = my - 14, w = 28, h = 28,
            color = Color.fromHSV(math.random(), 0.6, 1.1 - mass / 4),
            physics = true, solid = true,
            mass = mass,
        })
        task.delay(10, function()
            if box.alive then box:destroy() end
        end)
    end
end

-- Q: what's around the player? (rectangle query + overlapping)
local function scan()
    local nearby = world.query(player.x - 100, player.y - 100, player.w + 200, player.h + 200)
    print("Near the player: " .. util.names(nearby))
    print("Touching the player: " .. util.names(player:overlapping()))
    local gx, gy = world.getGravity()
    print(string.format("Gravity (%.0f, %.0f), on ground: %s, velocity (%.0f, %.0f)",
        gx, gy, tostring(player.onGround), player.vx, player.vy))
end

-- Keys and clicks: input events -------------------------------------------

local zoomed = false

-- One function per key. input.keyPressed fires once per press with the key's
-- name (holding a key down doesn't repeat it).
local keys: { [string]: () -> () } = {
    E = pushWave,
    Q = scan,
    I = Windows.toggleInventory,
    R = function() Player.respawn(player) end,
    Z = function()
        zoomed = not zoomed
        camera.setZoom(if zoomed then 1.5 else 1)
    end,
    F = function() game.window.fullscreen = not game.window.fullscreen end,
    Escape = function() game.window:close() end,   -- quits (in Studio: stops)
}
input.keyPressed:connect(function(key)
    local action = keys[key]
    if action then action() end
end)

input.mousePressed:connect(function(button)
    if button == "Left" then click() end
end)

-- The game loop -------------------------------------------------------------

game.updated:connect(function(dt)
    if not won then
        Player.control(player)
    else
        player.vx = 0
    end

    moveLift()

    -- The spinner turns and pulses between red and yellow.
    spinner.rotation += 140 * dt
    spinner.color = red:lerp(yellow, (math.sin(game.time() * 6) + 1) / 2):toHex()
    if player:overlaps(spinner) then
        hurt()
    end

    if player.y > LEVEL_H + 200 then
        Player.respawn(player)
    end

    placeHud()
end)

print("Welcome to the " .. TITLE .. "! Arrows/WASD + Space to play, Q to scan, I for the inventory.")
