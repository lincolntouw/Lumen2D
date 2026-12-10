-- main.luau: the entry point of your game (set as "main" in project.lumen).
-- Press F5 in Studio to play, Shift+F5 to stop. The full API is in docs/SCRIPTING_API.md.

print("Hello from Lumen2D!")

game.updated:connect(function(dt)
    -- runs every frame; dt is the time since the last frame, in seconds
end)

input.keyPressed:connect(function(key)
    -- runs when a key is pressed: key is its name ("Space", "A", "Left", ...)
end)
