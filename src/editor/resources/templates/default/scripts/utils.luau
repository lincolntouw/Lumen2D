-- utils.luau: an example module. Other scripts load it with
--   local utils = require("scripts/utils")
-- A module runs once and whatever it returns is shared by everyone who requires it.

local utils = {}

local palette = { "#ef5350", "#ab47bc", "#5c6bc0", "#26a69a", "#ffca28", "#ff7043" }

function utils.randomColor(): string
    return palette[math.random(1, #palette)]
end

function utils.clamp(value: number, low: number, high: number): number
    return math.max(low, math.min(high, value))
end

return utils
