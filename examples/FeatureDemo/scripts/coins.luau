-- coins.luau: every "Coin" from the scene bobs and spins; touching one collects it.

local Coins = {}

type Coin = { entity: Entity, baseY: number }

-- Sets up the coins and calls onCollect() for each one picked up.
-- Returns how many coins there are.
function Coins.setup(player: Entity, onCollect: () -> ()): number
    local coins: { Coin } = {}
    for _, e in world.all() do
        if e.name == "Coin" then
            table.insert(coins, { entity = e, baseY = e.y })
        end
    end

    -- player.touched fires once when another entity starts touching the player.
    player.touched:connect(function(other)
        if other.name == "Coin" then
            other:destroy()
            onCollect()
        end
    end)

    game.updated:connect(function(dt)
        for i, coin in coins do
            local e = coin.entity
            if e.alive then
                e.y = coin.baseY + math.sin(game.time() * 3 + i) * 4
                e.rotation += 90 * dt   -- overlap tests use the rotated box
            end
        end
    end)

    return #coins
end

return Coins
