-- util.luau: small helpers shared by the other scripts (loaded with require).

local util = {}

-- (Key presses: input.keyPressed:connect(fn), or input.wasKeyPressed(key)
-- inside game.updated. See scripts/main.luau.)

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
