-- windows.luau: extra windows made with Window.new.
--
-- Windows are empty for now (widgets come later), but their title, size,
-- position, colour, opacity, ... can all be set. They close when the game stops.

local Windows = {}

local inventory: Window? = nil
local coinCount = 0

local function inventoryTitle(): string
    return string.format("Inventory - %d coin%s", coinCount, if coinCount == 1 then "" else "s")
end

function Windows.setCoins(count: number)
    coinCount = count
    if inventory and inventory.isOpen then
        inventory.title = inventoryTitle()
    end
end

-- I: open the inventory, or close it if it's open.
function Windows.toggleInventory()
    if inventory and inventory.isOpen then
        inventory:close()
        return
    end

    local w = Window.new({
        title = inventoryTitle(),
        width = 320, height = 180,
        alwaysOnTop = true,
        opacity = 0.95,
        background = Color.fromHex("#2b3245"),
    })
    w:center()
    w.resized:connect(function(width, height)
        print(string.format("Inventory resized to %.0fx%.0f", width, height))
    end)
    w.closed:connect(function()
        print("Inventory closed")
    end)

    inventory = w
end

-- The "you win" window. Calls onClosed() when the player closes it.
function Windows.showWin(seconds: number, onClosed: () -> ())
    local w = Window.new({
        title = string.format("You win! %.1f seconds", seconds),
        width = 360, height = 120,
        resizable = false,
        background = Color.fromRGB(46, 125, 50),
    })
    w:center()
    w:focus()
    w.closed:once(onClosed)
end

return Windows
