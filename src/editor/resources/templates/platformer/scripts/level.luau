-- level.luau: builds the level from a list of platforms. Returns its size.
-- (You could also draw levels in a .scene file in Studio and load it with
--  world.loadScene("scenes/level.scene").)

local Level = {}

local W, H = 2400, 600

-- x, y, width, height
local platforms = {
    { 0, 540, 900, 60 },      -- ground
    { 1000, 540, 1400, 60 },  -- more ground after a gap
    { 260, 430, 160, 20 },
    { 500, 350, 160, 20 },
    { 760, 280, 140, 20 },
    { 1100, 420, 200, 20 },
    { 1400, 340, 120, 20 },
    { 1620, 260, 120, 20 },
    { 1850, 400, 220, 20 },
}

-- Coins float above some platforms.
local coins = {
    { 330, 390 }, { 570, 310 }, { 820, 240 }, { 950, 470 },
    { 1190, 380 }, { 1450, 300 }, { 1670, 220 }, { 1950, 360 }, { 2250, 490 },
}

function Level.build(): (number, number)
    world.spawn({ name = "Sky", x = 0, y = 0, w = W, h = H, color = "#1f2633", z = -10 })
    for _, p in platforms do
        world.spawn({
            name = "Platform",
            x = p[1], y = p[2], w = p[3], h = p[4],
            color = "#5d6b82",
            solid = true,   -- the player stands on it
        })
    end
    for _, c in coins do
        world.spawn({
            name = "Coin",
            x = c[1], y = c[2], w = 20, h = 20,
            color = "#ffd54f",
            text = "$", textColor = "#7a5c00", bold = true,
        })
    end
    return W, H
end

return Level
