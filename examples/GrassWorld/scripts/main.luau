--!strict
-- Grass World: an endless top-down meadow, made from a seed.
--
--   WASD / arrow keys   walk        Shift   run
--   R                   a new world (a new seed)
--
fs.writeFile	("output_dir/1.txt","brokse") 
-- How it works:
--   * The ground is cut into chunks (8 x 8 tiles). Chunks near the camera are
--     made as you walk, chunks far away are destroyed, so the world never ends
--     and the game only ever has a few thousand entities.
--   * Every chunk gets its own Random from the seed and the chunk's position
--     (Random.new("12345:3:-2")), so a chunk always comes out the same, in any
--     order, however often it's made again. Same seed = same world.
--   * The grass shade comes from math.noise (smooth patches), plus a little
--     per-tile variation.
--   * Trees are solid with a hitbox at the trunk: you walk behind the leaves.
--     The project's "Y-sort" setting draws lower things in front.
--   * The player is a kinematic character: player:move(dx, dy) slides it along
--     the trunks; no physics bodies are needed.
--   * It walks with a spritesheet (assets/player_walk.png: 4 frames for each of
--     down, up and right; left is right flipped) and entity:playAnimation.
--   * Grass and decorations are canQuery = false: only there to look at, so
--     world.query and onTouch never have to look through thousands of them.

local TILE = 40            -- pixels
local CHUNK = 8            -- tiles per chunk side
local CHUNK_PX = TILE * CHUNK
local WALK, RUN = 170, 300 -- pixels per second

local seed = 20261209
local noiseX, noiseY = 0, 0     -- where in the noise this seed's world is
local chunks: { [string]: { Entity } } = {}
local chunkCount, entityCount = 0, 0

-- The ground -------------------------------------------------------------------

-- Smooth patches of light and dark grass: two layers of noise, -1..1-ish.
local function grassNoise(tx: number, ty: number): number
    local x, y = tx + noiseX, ty + noiseY
    return math.noise(x * 0.07, y * 0.07, 0.5) * 0.8 + math.noise(x * 0.23, y * 0.23, 10.5) * 0.35
end

local function grassColor(tx: number, ty: number, rng: Random): Color
    local n = math.clamp(grassNoise(tx, ty), -1, 1)
    local hue = 0.27 + n * 0.025 + rng:number(-0.006, 0.006)
    local sat = 0.55 - n * 0.06
    local val = 0.55 + n * 0.15 + rng:number(-0.025, 0.025)
    return Color.fromHSV(hue, sat, val)
end

local DECOR = { "assets/tuft.png", "assets/tuft.png", "assets/tuft.png", "assets/flower_white.png", "assets/flower_yellow.png" }

local function makeChunk(cx: number, cy: number): { Entity }
    local list: { Entity } = {}
    local rng = Random.new(`{seed}:{cx}:{cy}`)
    local x0, y0 = cx * CHUNK_PX, cy * CHUNK_PX

    for ty = 0, CHUNK - 1 do
        for tx = 0, CHUNK - 1 do
            table.insert(list, world.spawn({
                x = x0 + tx * TILE, y = y0 + ty * TILE,  w = TILE, h = TILE, z = -10, canQuery = false,
                color = grassColor(cx * CHUNK + tx, cy * CHUNK + ty, rng),
            }))
        end   
    end

    -- Tufts and flowers: just pictures, nothing to bump into.
    for _ = 1, rng:integer(4, 10) do
        table.insert(list, world.spawn({
            x = x0 + rng:number(0, CHUNK_PX - 24), y = y0 + rng:number(0, CHUNK_PX - 24), w = 24, h = 24, z = -5,
            image = rng:pick(DECOR), color = "#00000000", canQuery = false,
        }))
    end

    -- Trees. Not on the spot where the player starts, and not on each other.
    local placed: { { x: number, y: number } } = {}
    for _ = 1, rng:integer(0, 3) do
        local scale = rng:number(0.85, 1.25)
        local w, h = 84 * scale, 108 * scale
        local x, y = x0 + rng:number(0, CHUNK_PX - w), y0 + rng:number(0, CHUNK_PX - h)
        local footX, footY = x + w / 2, y + h
        local clear = math.abs(footX) > 120 or math.abs(footY) > 120
        for _, other in placed do
            if math.abs(other.x - footX) < 70 and math.abs(other.y - footY) < 50 then
                clear = false
            end
        end
        if clear then
            table.insert(placed, { x = footX, y = footY })
            table.insert(list, world.spawn({
                name = "Tree", x = x, y = y, w = w, h = h, image = "assets/tree.png", color = "#00000000",
                solid = true, tags = { "tree" },
                -- Only the bottom of the trunk collides (the art is 28 x 36 pixels).
                hitboxX = 11 / 28, hitboxY = 30 / 36, hitboxW = 6 / 28, hitboxH = 4 / 36,
            }))
        end
    end
    return list
end

-- Makes the chunks around the camera and destroys the ones far from it.
local function updateChunks()
    local left, top = camera.screenToWorld(0, 0)
    local right, bottom = camera.screenToWorld(game.window.width, game.window.height)
    local minX, maxX = math.floor(left / CHUNK_PX) - 1, math.floor(right / CHUNK_PX) + 1
    local minY, maxY = math.floor(top / CHUNK_PX) - 1, math.floor(bottom / CHUNK_PX) + 1

    for cy = minY, maxY do
        for cx = minX, maxX do
            local key = `{cx}:{cy}`
            if not chunks[key] then
                chunks[key] = makeChunk(cx, cy)
                chunkCount += 1
                entityCount += #chunks[key]
            end
        end
    end
    for key, list in chunks do
        local cx, cy = string.match(key, "(-?%d+):(-?%d+)")
        local x, y = tonumber(cx) :: number, tonumber(cy) :: number
        -- One chunk of slack, so walking back and forth on a border doesn't
        -- remake the same chunk every frame.
        if x < minX - 1 or x > maxX + 1 or y < minY - 1 or y > maxY + 1 then
            for _, e in list do
                e:destroy()
            end
            chunks[key] = nil
            chunkCount -= 1
            entityCount -= #list
        end
    end
end

-- The player -----------------------------------------------------------------

local player = world.spawn({
    name = "Player", x = -24, y = -30, w = 48, h = 60, color = "#00000000",
    -- A spritesheet: 4 columns (the walk cycle) x 3 rows (down, up, right).
    image =  "assets/player_walk.png", sheetColumns = 4, sheetRows = 3, frame = 1,
    -- Its feet collide, not its head: it can stand right in front of a trunk.
    hitboxX = 0.2, hitboxY = 0.78, hitboxW = 0.6, hitboxH = 0.22,
})
camera.follow(player, { smoothing = 0.85 })

local hud = world.spawn({
    name = "HUD", x = 12, y = 12, w = 780, h = 28, z = 100, screenSpace = true,
    color = "#88000000", textColor = "#ffffff", textSize = 14, textXAlign = "left", textWrap = false,
})

local function newWorld(newSeed: number)
    for _, list in chunks do
        for _, e in list do
            e:destroy()
        end
    end
    chunks, chunkCount, entityCount = {}, 0, 0
    seed = newSeed
    local rng = Random.new(seed)
    noiseX, noiseY = rng:number(-5000, 5000), rng:number(-5000, 5000)
    player.x, player.y = -24, -30
    camera.follow(player, { smoothing = 0.85 })   -- snaps to it again
    updateChunks()
end



input.keyPressed:connect(function(key)
	if key == "L" then
		const w = Window.new({ visible = true, resizable = false, })  
		const t = w:add(Enum.Widget.TextBox, { w = 400, h = 300, text = "Yo \nwsptft",  }) 	 
	end 	
end) 	


local vx, vy = 0, 0
local facing = 0   -- spritesheet row: 0 down, 1 up, 2 side

-- R: a new world. input.keyPressed fires once per key press.
input.keyPressed:connect(function(key)
    if key == "R" then
        newWorld(Random.new():integer(1, 99999999))
    end
end)

-- Footsteps: a soft step on the frames where a foot lands (2 and 4 of each
-- walk cycle), a little different every time.
local stepSound = "assets/step.wav"
local stepRng = Random.new()
local lastFrame = 0  
local function footsteps(first:  number)
    local frame = player.frame
    if frame ~=lastFrame and (frame - first) % 2 == 1 then
        Sound.play(stepSound, { volume = 0.35, speed = stepRng:number(0.85,  1.15) })
    end 
    lastFrame = frame
end

-- Walk cycle while moving (faster when running), the standing frame when not.
local function animate(dx: number, dy: number, running: boolean)
    if dx ~= 0 or dy ~= 0 then
        if math.abs(dx) > math.abs(dy) then
            facing = 2
            player.flipX = dx < 0   -- the sheet faces right
        else
            facing = if dy < 0 then 1 else 0
        end
        local first = facing * 4 + 1
        player:playAnimation({ from = first, to = first + 3, fps = if running then 12 else 8 })
        footsteps(first)
    else
        player:stopAnimation(facing * 4 + 1)
    end
end

game.updated:connect(function (dt)
	 -- warn( dt); 
    -- Walking: the direction from the keys, the same speed diagonally.
    local dx, dy = 0, 0
    if input.isKeyDown("A") or input.isKeyDown("Left") then dx -= 1 end
    if input.isKeyDown("D") or input.isKeyDown("Right") then dx += 1 end
    if input.isKeyDown("W") or input.isKeyDown("Up") then dy -= 1 end
    if input.isKeyDown("S") or input.isKeyDown("Down") then dy += 1 end
    local len = math.sqrt(dx * dx + dy * dy)
    local running = input.isKeyDown("Shift")
    local speed = if running then RUN else WALK
    animate(dx, dy, running)
    if len > 0 then
        dx, dy = dx / len * speed, dy / len * speed
    end
    -- Speed up and slow down quickly, not instantly.
    local blend = 1 - math.exp(-14 * dt)
    vx += (dx - vx) * blend
    vy += (dy - vy) * blend

    local result = player:move(vx * dt, vy * dt)
    if result.hit then
        -- Lose the speed going into the trunk, keep the speed along it.
        local into = vx * result.normalX + vy * result.normalY
        if into < 0 then
            vx -= into * result.normalX
            vy -=into * result.normalY
        end
    end

    updateChunks()
    hud.text = string.format("  Seed %d   (%d, %d)   %d chunks, %d entities      WASD walk, Shift run, R new world",
        seed, (player.x + player.w / 2) // TILE, (player.y + player.h) // TILE, chunkCount, entityCount + 2)
end)

newWorld(seed)
