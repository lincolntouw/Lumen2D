-- util.luau: small helpers shared by the other scripts (loaded with require).

local util = {}

-- input.isKeyDown tells you a key is held; these tell you it was *just* pressed.
-- Call them every frame (they remember last frame's state).
local wasDown: { [string]: boolean } = {}

function util.pressed(key: string): boolean
    local down = input.isKeyDown(key)
    local before = wasDown[key] == true
    wasDown[key] = down
    return down and not before
end

local mouseWasDown = false

function util.clicked(): boolean
    local down = input.isMouseDown()
    local before = mouseWasDown
    mouseWasDown = down
    return down and not before
end

function util.clamp(value: number, lo: number, hi: number): number
    return math.max(lo, math.min(hi, value))
end

-- "Coin, Platform, Floor" from a list of entities.
function util.names(list: { Entity }): string
    local parts = {}
    for _, e in list do
        table.insert(parts, e.name)
    end
    return if #parts > 0 then table.concat(parts, ", ") else "(nothing)"
end

return util
