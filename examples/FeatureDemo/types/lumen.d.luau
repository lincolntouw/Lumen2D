--!nocheck
-- Lumen2D API type definitions.
--
-- This file is the single source of truth for the scripting API's types:
--   * Lumen2D Studio reads it for autocomplete, signatures and hover docs.
--   * New projects get a copy in types/lumen.d.luau, so editors that use
--     luau-lsp (e.g. VS Code) also understand the API.
--
-- Syntax: Luau definition files ("declare extern type X with ... end" for
-- classes). "---" lines document the next item. Studio's type checker loads
-- this file too, so a mistake here shows up as missing API types.
-- When you change a binding in src/core/api/, update this file and
-- docs/SCRIPTING_API.md.

--- Properties you can pass to world.spawn. All are optional.
type EntityProps = {
    --- Name used by world.find. Default "Entity".
    name: string?,
    --- Left edge, in pixels.
    x: number?,
    --- Top edge, in pixels (y grows down).
    y: number?,
    --- Width in pixels. Default 32.
    w: number?,
    --- Height in pixels. Default 32.
    h: number?,
    --- Degrees, clockwise, around the centre.
    rotation: number?,
    --- "#rrggbb", "#aarrggbb", a colour name like "red", or a Color.
    color: (string | Color)?,
    --- Image path relative to the project, e.g. "assets/hero.png".
    image: string?,
    --- Label drawn in the box.
    text: string?,
    --- "" = default font, a font name ("Georgia") or a font file in the project ("assets/pixel.ttf").
    font: string?,
    --- Text size in pixels. Default 14.
    textSize: number?,
    --- Text colour: "#rrggbb", "#aarrggbb", a colour name or a Color. Default white.
    textColor: (string | Color)?,
    --- Bold text. Default false.
    bold: boolean?,
    --- Italic text. Default false.
    italic: boolean?,
    --- Underlined text. Default false.
    underline: boolean?,
    --- Make the text as big as fits the box (ignores textSize). Default false.
    textScaled: boolean?,
    --- Break long lines at the box's width. Default true.
    textWrap: boolean?,
    --- Enum.XAlignment.Left, Center or Right (or its name as a string). Default Center.
    textXAlign: (EnumItem | string)?,
    --- Enum.YAlignment.Top, Center or Bottom (or its name as a string). Default Center.
    textYAlign: (EnumItem | string)?,
    --- Hidden entities are not drawn. Default true.
    visible: boolean?,
    --- Fixed to the screen (HUD, score counters): x/y are window pixels and the camera, zoom and shake don't move it. Not part of physics. Default false.
    screenSpace: boolean?,
    --- Draw order: higher is drawn on top. Default 0.
    z: number?,
    --- Physics bodies can't move through it (walls, floors). Default false.
    solid: boolean?,
    --- Moved by the engine: velocity, gravity, stops at solids. Default false.
    physics: boolean?,
    --- Horizontal velocity in pixels per second (physics bodies).
    vx: number?,
    --- Vertical velocity in pixels per second (physics bodies).
    vy: number?,
    --- Multiplies world gravity for this body. Default 1.
    gravityScale: number?,
    --- Not moved by gravity or pushes, only by its own vx/vy (moving platforms). Default false.
    anchored: boolean?,
    --- The entity it belongs to (for grouping; positions stay in world space).
    parent: Entity?,
    --- Only holds children: not drawn, no physics, skipped by world.query. Default false.
    folder: boolean?,
    --- "Entity", "Folder" or "Sensor" (sets folder / sensor). Default "Entity".
    className: string?,
    --- Labels for finding it again: { "enemy", "flying" }. See world.findTagged and entity:hasTag.
    tags: { string }?,
    --- Heavier bodies push lighter ones further. Must be > 0. Default 1.
    mass: number?,
    --- How quickly it stops sliding on the ground: 0 = ice, 1 = normal. Default 1.
    friction: number?,
    --- 0 = thud, 0.8 = bouncy ball, 1 = bounces back as high. Default 0.
    bounciness: number?,
    --- Spin in degrees per second, clockwise. Default 0.
    angularVelocity: number?,
    --- Physics never rotates it (use it for players). Default false.
    lockRotation: boolean?,
    --- Enum.Shape.Box, Circle or Polygon (or "circle" etc.): the outline used for drawing and physics. A circle fits the smaller side of the box. Default Box.
    shape: (EnumItem | string)?,
    --- Polygon corners as fractions of the box, e.g. { {0.5, 0}, {1, 1}, {0, 1} } for a triangle. 3 to 8 points; the shape is their convex hull.
    points: { { number } }?,
    --- Solid only from above: things jump up through it and land on it (turns with rotation). Default false.
    oneWay: boolean?,
    --- Detects (onTouch, world.query) but never blocks anything: triggers, pickups, zones. Default false.
    sensor: boolean?,
    --- The player can select and copy the text with the mouse. Default false.
    textSelectable: boolean?,
}

--- What world.raycast hit.
type RaycastHit = {
    --- The entity hit.
    entity: Entity,
    --- Where the ray hit, in world pixels.
    x: number,
    --- Where the ray hit, in world pixels.
    y: number,
    --- The surface direction at the hit (unit vector), e.g. (0, -1) on top of a floor.
    normalX: number,
    --- The surface direction at the hit (unit vector).
    normalY: number,
    --- Pixels from the ray's start.
    distance: number,
    --- 0 at the start of the ray, 1 at its end.
    fraction: number,
}

--- Options for world.raycast and world.raycastAll.
type RaycastOptions = {
    --- An entity (or a list) the ray passes through, e.g. the one casting it.
    ignore: (Entity | { Entity })?,
    --- Also hit sensor entities. Default false.
    sensors: boolean?,
}

--- Properties for window:add. Each kind uses the ones that make sense for it.
type WidgetProps = {
    x: number?,
    y: number?,
    --- Width in pixels (default: what fits the content).
    w: number?,
    --- Height in pixels (default: what fits the content).
    h: number?,
    visible: boolean?,
    enabled: boolean?,
    --- Label / Button / CheckBox / TextBox text; ProgressBar format ("%p%" = percent).
    text: string?,
    --- TextBox: grey hint shown while empty.
    placeholder: string?,
    --- TextBox: hide what's typed.
    password: boolean?,
    --- TextBox: most characters allowed.
    maxLength: number?,
    --- CheckBox: ticked.
    checked: boolean?,
    --- Slider / ProgressBar value (whole numbers, clamped to min..max).
    value: number?,
    min: number?,
    max: number?,
    --- Dropdown / List choices.
    items: { string }?,
    --- Dropdown / List: the chosen item, from 1 (0 = none).
    selected: number?,
    --- Text size in pixels.
    fontSize: number?,
    --- Text colour.
    textColor: (string | Color)?,
    --- Label: Enum.XAlignment item or name.
    align: (EnumItem | string)?,
    --- Shown when the mouse rests on it.
    tooltip: string?,
}

--- Where a collision happened and how hard. See entity:onCollide.
type CollisionInfo = {
    --- How fast the two approached, in pixels per second.
    speed: number,
    --- Direction pointing away from the other entity (unit vector).
    normalX: number,
    --- Direction pointing away from the other entity (unit vector).
    normalY: number,
    --- Contact point in world coordinates.
    x: number,
    --- Contact point in world coordinates.
    y: number,
}

--- Options for world.burst and entity:burst. All are optional (world.burst needs x and y).
type BurstOptions = {
    --- Where, in world coordinates (window pixels if screenSpace). entity:burst: its centre.
    x: number?,
    --- Where, in world coordinates (window pixels if screenSpace). entity:burst: its centre.
    y: number?,
    --- How many particles. Default 20.
    count: number?,
    --- A colour, or a list to pick from at random: { "#ffd54f", "#ff7043" }. Default gold.
    color: (string | Color | { string | Color })?,
    --- The colour they turn into over their life. Default: they keep their colour.
    endColor: (string | Color)?,
    --- Pixels per second (each gets 40% to 100% of it). Default 180.
    speed: number?,
    --- Direction in degrees, clockwise from right: 0 = right, 90 = down, -90 = up. Default -90.
    angle: number?,
    --- How wide a cone around angle, in degrees: 360 = every way, 30 = a narrow jet. Default 360.
    spread: number?,
    --- Seconds each lives (60% to 100% of it). Default 0.6.
    life: number?,
    --- Size in pixels at the start. Default 6.
    size: number?,
    --- Size in pixels at the end. Default 0 (they shrink away).
    endSize: number?,
    --- Times the world gravity: 0 = float, 1 = fall like bodies. Default 1.
    gravity: number?,
    --- Air resistance: 0 = none, 3 = slows down fast. Default 0.
    drag: number?,
    --- "circle" (default) or "square" (spinning confetti).
    shape: string?,
    --- Fade out over their life. Default true.
    fade: boolean?,
    --- In window pixels, over the HUD. Default false (entity:burst: the entity's own).
    screenSpace: boolean?,
}

--- Options for Joint.chain. All are optional (except bx/by without a second entity).
type ChainOptions = {
    --- Where the chain starts on the first entity (world coordinates). Default: its centre.
    ax: number?,
    --- Where the chain starts on the first entity (world coordinates). Default: its centre.
    ay: number?,
    --- Where it ends on the second entity, or the fixed point if there is none.
    bx: number?,
    --- Where it ends on the second entity, or the fixed point if there is none.
    by: number?,
    --- How many links (1 to 200). Default: one per 20 pixels.
    links: number?,
    --- Link thickness in pixels. Default 6.
    thickness: number?,
    --- Link colour. Default grey.
    color: (string | Color)?,
    --- Mass of each link. Default 0.2.
    mass: number?,
    --- Links pass through everything (not solid). Default false: the chain drapes over things.
    ghost: boolean?,
    --- Can neighbouring links (and the ends) collide with each other? Default false.
    collide: boolean?,
}

--- What Joint.chain made.
type Chain = {
    --- The link entities, from the first entity to the second (each tagged "chain").
    links: { Entity },
    --- The hinges: links + 1 of them, the first joins the first entity to links[1].
    joints: { Joint },
}

--- Options for Joint.weld. All are optional.
type WeldOptions = {
    --- The weld point in world coordinates. Default: the first entity's centre.
    x: number?,
    --- The weld point in world coordinates. Default: the first entity's centre.
    y: number?,
    --- Can the two welded entities still collide with each other? Default false.
    collide: boolean?,
}

--- Options for Joint.spring. All are optional (except bx/by without a second entity).
type SpringOptions = {
    --- Where it attaches to the first entity (world coordinates). Default: its centre.
    ax: number?,
    --- Where it attaches to the first entity (world coordinates). Default: its centre.
    ay: number?,
    --- Where it attaches to the second entity, or the fixed point if there is none.
    bx: number?,
    --- Where it attaches to the second entity, or the fixed point if there is none.
    by: number?,
    --- Its relaxed length: it pulls (or pushes) back to it. Default: the distance now.
    length: number?,
    --- Oscillations per second: 1 = soft and floaty, 8 = stiff. Default 4.
    stiffness: number?,
    --- 0 = keeps bouncing, 1 = no bounce. Default 0.3.
    damping: number?,
    --- Can the two connected entities still collide with each other? Default false.
    collide: boolean?,
}

--- Options for Joint.hinge. All are optional.
type HingeOptions = {
    --- The pivot (or weld point) in world coordinates. Default: the first entity's centre.
    x: number?,
    --- The pivot (or weld point) in world coordinates. Default: the first entity's centre.
    y: number?,
    --- Turns the hinge by itself, in degrees per second (clockwise).
    motorSpeed: number?,
    --- How strong the motor is. Default: unstoppable.
    maxTorque: number?,
    --- Limit the swing: lowest angle in degrees from the start.
    minAngle: number?,
    --- Limit the swing: highest angle in degrees from the start.
    maxAngle: number?,
    --- Can the two connected entities still collide with each other? Default false.
    collide: boolean?,
}

--- Options for Joint.rope. All are optional (except bx/by without a second entity).
type RopeOptions = {
    --- Where it attaches to the first entity (world coordinates). Default: its centre.
    ax: number?,
    --- Where it attaches to the first entity (world coordinates). Default: its centre.
    ay: number?,
    --- Where it attaches to the second entity, or the fixed point if there is none.
    bx: number?,
    --- Where it attaches to the second entity, or the fixed point if there is none.
    by: number?,
    --- Rope: the longest it gets. Spring: its relaxed length. Default: the distance now.
    length: number?,
    --- Spring: oscillations per second. Default 4.
    stiffness: number?,
    --- Spring: 0 = keeps bouncing, 1 = no bounce. Default 0.3.
    damping: number?,
    --- Can the two connected entities still collide with each other? Default false.
    collide: boolean?,
}

--- Options for Window.new. All are optional.
type WindowProps = {
    --- Title bar text. Default "Window".
    title: string?,
    --- Inner width in pixels. Default 400.
    width: number?,
    --- Inner height in pixels. Default 300.
    height: number?,
    --- Position of the window on the screen.
    x: number?,
    --- Position of the window on the screen.
    y: number?,
    --- Can the user resize it? Default true.
    resizable: boolean?,
    --- Shown right away? Default true.
    visible: boolean?,
    --- Stays above other windows. Default false.
    alwaysOnTop: boolean?,
    --- Covers the whole screen. Default false.
    fullscreen: boolean?,
    --- 0.05 (almost invisible) .. 1 (opaque). Default 1.
    opacity: number?,
    --- Fill colour. Default "#1e1e24".
    background: (string | Color)?,
}

--- Options for camera.follow.
type FollowOptions = {
    --- 0 = locked on, 0.8 = smooth, up to 0.999.
    smoothing: number?,
    --- Shift the view horizontally from the target's centre.
    offsetX: number?,
    --- Shift the view vertically from the target's centre.
    offsetY: number?,
}

--- An immutable colour. Make one with Color.fromRGB / fromHSV / fromHex / new.
declare extern type Color with
    --- Red, 0..1.
    r: number
    --- Green, 0..1.
    g: number
    --- Blue, 0..1.
    b: number
    --- Alpha (opacity), 0..1.
    a: number
    --- "#rrggbb" (or "#aarrggbb" if not fully opaque). Assign it to entity.color.
    function toHex(self): string
    --- Red, green and blue as integers 0..255.
    function toRGB(self): (number, number, number)
    --- Hue, saturation and value, each 0..1.
    function toHSV(self): (number, number, number)
    --- The colour t of the way (0..1) from this one to other.
    function lerp(self, other: Color, t: number): Color
end

--- A list of named choices, like Enum.XAlignment.
declare extern type Enum with
    --- Every item of this enum, in Value order.
    function GetEnumItems(self): { EnumItem }
end

--- One choice of an enum, like Enum.XAlignment.Left. Compare items with ==.
declare extern type EnumItem with
    --- The item's name, e.g. "Left".
    Name: string
    --- The item's number, starting at 0.
    Value: number
    --- The enum it belongs to, e.g. Enum.XAlignment. (Typed any so it can be compared with ==.)
    EnumType: any
end

--- Horizontal alignment: Left, Center or Right.
declare extern type XAlignment extends Enum with
    Left: EnumItem
    Center: EnumItem
    Right: EnumItem
end

--- Vertical alignment: Top, Center or Bottom.
declare extern type YAlignment extends Enum with
    Top: EnumItem
    Center: EnumItem
    Bottom: EnumItem
end

--- An entity's outline: Box, Circle or Polygon.
declare extern type ShapeEnum extends Enum with
    Box: EnumItem
    Circle: EnumItem
    Polygon: EnumItem
end

--- Kinds of widget for window:add.
declare extern type WidgetEnum extends Enum with
    Label: EnumItem
    Button: EnumItem
    TextBox: EnumItem
    CheckBox: EnumItem
    Slider: EnumItem
    ProgressBar: EnumItem
    Dropdown: EnumItem
    List: EnumItem
end

--- Something in the game world: a coloured box, an image or a label.
declare extern type Entity with
    --- Name used by world.find.
    name: string
    --- Left edge, in pixels.
    x: number
    --- Top edge, in pixels (y grows down).
    y: number
    --- Width in pixels.
    w: number
    --- Height in pixels.
    h: number
    --- Degrees, clockwise, around the centre.
    rotation: number
    --- "#rrggbb", "#aarrggbb" or a colour name like "red".
    color: string
    --- Image path relative to the project. Drawn instead of the colour.
    image: string
    --- Label drawn in the box.
    text: string
    --- "" = default font, a font name ("Georgia") or a font file in the project ("assets/pixel.ttf"). Missing fonts fall back to the default.
    font: string
    --- Text size in pixels (zooms with the camera).
    textSize: number
    --- Text colour, "#rrggbb" or "#aarrggbb" when read; set it to a colour name or a Color too.
    textColor: string
    --- Bold text.
    bold: boolean
    --- Italic text.
    italic: boolean
    --- Underlined text.
    underline: boolean
    --- Make the text as big as fits the box (ignores textSize).
    textScaled: boolean
    --- Break long lines at the box's width.
    textWrap: boolean
    --- Horizontal text alignment: an Enum.XAlignment item. You can also assign "left" etc.
    textXAlign: EnumItem
    --- Vertical text alignment: an Enum.YAlignment item. You can also assign "top" etc.
    textYAlign: EnumItem
    --- Hidden entities are not drawn.
    visible: boolean
    --- Fixed to the screen (HUD): x/y are window pixels; the camera doesn't move it.
    screenSpace: boolean
    --- Draw order: higher is drawn on top.
    z: number
    --- Physics bodies can't move through it: use it for walls, floors and platforms. Two physics bodies push each other if either is solid.
    solid: boolean
    --- The engine moves it every frame by its velocity (vx, vy) and world gravity, and stops it at solid entities.
    physics: boolean
    --- Horizontal velocity in pixels per second (used when physics is on).
    vx: number
    --- Vertical velocity in pixels per second, positive = down (used when physics is on).
    vy: number
    --- Multiplies world gravity for this body: 0 = floats, 2 = falls twice as fast.
    gravityScale: number
    --- Never moved by gravity or by being pushed; moves only by its own vx/vy and carries what stands on it. Use it (with solid) for moving platforms.
    anchored: boolean
    --- How heavy a physics body is (default 1, must be > 0). Bodies push each other in proportion: mass 5 barely moves for a mass 1 pusher.
    mass: number
    --- How quickly a physics body stops sliding: 0 = ice (keeps sliding), 1 = normal, 2 = sticky.
    friction: number
    --- 0 = lands with a thud, 0.8 = bouncy ball, 1 = bounces back as high as it fell.
    bounciness: number
    --- Spin in degrees per second, clockwise. Physics updates it (crates tumble); set it to spin something.
    angularVelocity: number
    --- Physics never rotates it: use it for players and anything that should stay upright. Give players friction = 0 too, so they don't stick to walls.
    lockRotation: boolean
    --- The outline for drawing and physics: an Enum.Shape item. You can also assign "circle" etc.
    shape: EnumItem
    --- Polygon corners as fractions of the box: { {0.5, 0}, {1, 1}, {0, 1} }. 3 to 8 points (convex hull). Assign nil for none.
    points: { { number } }
    --- Solid only from above (one-way platform): bodies jump up through it and land on top.
    oneWay: boolean
    --- Detects overlaps (onTouch, world.query) but never blocks or pushes anything.
    sensor: boolean
    --- The player can drag to select its text, double-click a word, and Ctrl+C to copy.
    textSelectable: boolean
    --- true while this physics body stands on something solid (read-only).
    onGround: boolean
    --- The entity it belongs to, or nil. Set it to group entities (positions stay in world space). Can't be one of its own descendants.
    parent: Entity?
    --- A folder only holds children: it isn't drawn, has no physics and world.query skips it.
    folder: boolean
    --- "Entity", "Folder" or "Sensor" (read-only; pick it in world.spawn).
    className: string
    --- Its tags, e.g. { "enemy", "flying" }. Assign a new list to replace them all (a copy: changing the table you got back does nothing).
    tags: { string }
    --- Unique id (read-only).
    id: number
    --- false once the entity has been destroyed (read-only).
    alive: boolean
    --- Removes the entity, and all its children, from the world.
    function destroy(self): ()
    --- Its direct children, in spawn order.
    function getChildren(self): { Entity }
    --- Its children, their children, and so on.
    function getDescendants(self): { Entity }
    --- First child with this name; recursive = true searches all descendants.
    function findChild(self, name: string, recursive: boolean?): Entity?
    --- true if this entity's box overlaps the other's (rotation included).
    function overlaps(self, other: Entity): boolean
    --- Every entity overlapping this one, topmost first.
    function overlapping(self): { Entity }
    --- Calls callback(other) when another entity starts touching or overlapping this one.
    function onTouch(self, callback: (other: Entity) -> ()): ()
    --- Calls callback(other) when an entity stops touching this one (not when it was destroyed).
    function onTouchEnd(self, callback: (other: Entity) -> ()): ()
    --- Calls callback(other, info) when a physics collision hits this entity, with the impact speed and direction. Light touches are skipped (use onTouch for those).
    function onCollide(self, callback: (other: Entity, info: CollisionInfo) -> ()): ()
    --- Sensors only: calls callback(other) when a body (a solid, physics or anchored entity) starts overlapping it. Box2D reports it, so it's much cheaper than onTouch: use it for pickups, checkpoints and trigger zones.
    function onSensorEnter(self, callback: (other: Entity) -> ()): ()
    --- Sensors only: calls callback(other) when a body stops overlapping it (not when it was destroyed).
    function onSensorExit(self, callback: (other: Entity) -> ()): ()
    --- Adds a tag (does nothing if it already has it).
    function addTag(self, tag: string): ()
    --- Removes a tag (does nothing if it doesn't have it).
    function removeTag(self, tag: string): ()
    --- true if it has this tag.
    function hasTag(self, tag: string): boolean
    --- Particles from its centre (in window pixels for screenSpace entities). Returns how many were made. See world.burst.
    function burst(self, options: BurstOptions?): number
    --- Pushes a physics body for this frame: call it every frame for a steady push (wind, thrusters). Force = mass x acceleration (pixels/s^2). Optional point (x, y) in world coordinates, off-centre spins it.
    function applyForce(self, fx: number, fy: number, x: number?, y: number?): ()
    --- An instant kick: velocity changes by impulse / mass, e.g. applyImpulse(0, -400 * e.mass) to launch it up at 400 px/s. Optional point (x, y) spins it.
    function applyImpulse(self, ix: number, iy: number, x: number?, y: number?): ()
    --- Twists a physics body for this frame (clockwise if positive). Needs big numbers: it grows with mass and size squared. Setting angularVelocity is often easier.
    function applyTorque(self, torque: number): ()
end

--- A connection between two entities made with Joint.hinge / rope / spring / weld (or one link of Joint.chain). The Live Explorer lists them under Joints.
declare extern type Joint with
    --- "hinge", "rope", "spring" or "weld" (read-only).
    kind: string
    --- false once destroyed, or when one of its entities was destroyed (read-only).
    alive: boolean
    --- Hinge: how far it has turned from the start, -180..180 degrees (read-only).
    angle: number
    --- Hinge: motor speed in degrees per second (clockwise). Setting it turns the motor on.
    motorSpeed: number
    --- Rope: the longest it gets. Spring: its relaxed length.
    length: number
    --- Removes the joint; the entities stay.
    function destroy(self): ()
end

--- A window on the screen. game.window is the game's own window; Window.new() makes more.
declare extern type Window with
    --- Title bar text.
    title: string
    --- Inner width in pixels.
    width: number
    --- Inner height in pixels.
    height: number
    --- Position on the screen.
    x: number
    --- Position on the screen.
    y: number
    --- Can the user resize it?
    resizable: boolean
    --- Is it shown?
    visible: boolean
    --- Stays above other windows.
    alwaysOnTop: boolean
    --- game.window only: smooth edges and text (true) or crisp pixels for pixel art (false). Starts as the project setting.
    antialiasing: boolean
    --- Covers the whole screen.
    fullscreen: boolean
    --- 0.05 (almost invisible) .. 1 (opaque).
    opacity: number
    --- Fill colour. For game.window this is the world background.
    background: Color
    --- false once the window has been closed (read-only).
    isOpen: boolean
    --- true for game.window (read-only).
    isMain: boolean
    --- Shows the window.
    function show(self): ()
    --- Hides the window (it stays open).
    function hide(self): ()
    --- Closes the window. game.window:close() quits the game.
    function close(self): ()
    --- Moves the window to the middle of the screen.
    function center(self): ()
    --- Brings the window to the front.
    function focus(self): ()
    --- Calls callback() when the window is closed.
    function onClose(self, callback: () -> ()): ()
    --- Calls callback(width, height) when the window is resized.
    function onResize(self, callback: (width: number, height: number) -> ()): ()
    --- Adds a Qt widget: window:add(Enum.Widget.Button, { text = "OK", x = 10, y = 10 }) or window:add("Slider", {...}). On game.window it sits on top of the game.
    function add(self, kind: EnumItem | string, props: WidgetProps?): Widget
end

--- A button, text box, slider... inside a window (see window:add). Set its properties to change it.
declare extern type Widget with
    --- Which kind it is: an Enum.Widget item (read-only).
    kind: EnumItem
    --- false once it has been destroyed or its window closed (read-only). Anything else errors then.
    alive: boolean
    x: number
    y: number
    w: number
    h: number
    visible: boolean
    enabled: boolean
    --- Label / Button / CheckBox / TextBox text; ProgressBar format.
    text: string
    --- TextBox hint shown while empty.
    placeholder: string
    --- TextBox: hide what's typed.
    password: boolean
    --- CheckBox: ticked.
    checked: boolean
    --- Slider / ProgressBar value.
    value: number
    min: number
    max: number
    --- Dropdown / List choices.
    items: { string }
    --- Dropdown / List: chosen item from 1 (0 = none).
    selected: number
    --- Dropdown / List: the chosen item's text (read-only).
    selectedText: string
    fontSize: number
    tooltip: string
    --- Button: calls callback() when clicked.
    function onClick(self, callback: () -> ()): ()
    --- Calls callback(value) when the player changes it: TextBox (text), CheckBox (checked), Slider (value), Dropdown / List (index, text). Not called when a script sets it.
    function onChanged(self, callback: (...any) -> ()): ()
    --- TextBox: calls callback(text) when Enter is pressed.
    function onSubmit(self, callback: (text: string) -> ()): ()
    --- Gives it the keyboard.
    function focus(self): ()
    --- Removes it.
    function destroy(self): ()
end

--- Entities, camera and background.
declare world: {
    --- Creates an entity. All properties are optional.
    spawn: (props: EntityProps?) -> Entity,
    --- The first entity with this name, or nil.
    find: (name: string) -> Entity?,
    --- Every entity, in spawn order.
    all: () -> { Entity },
    --- Removes an entity and its children (same as entity:destroy()).
    destroy: (entity: Entity) -> (),
    --- Removes all entities and resets the camera and zoom.
    clear: () -> (),
    --- Spawns every entity of a .scene file made in the editor. Returns them.
    loadScene: (path: string) -> { Entity },
    --- Moves the camera: (x, y) is the world point at the top-left of the screen. Stops camera.follow.
    setCamera: (x: number, y: number) -> (),
    --- The camera position.
    getCamera: () -> (number, number),
    --- 1 = normal, 2 = everything twice as big.
    setZoom: (zoom: number) -> (),
    --- Background colour: "#202830", "black" or a Color.
    setBackground: (color: string | Color) -> (),
    --- Entities in the rectangle (x, y, w, h), or at the point (x, y) if w and h are left out. Topmost first.
    query: (x: number, y: number, w: number?, h: number?) -> { Entity },
    --- Gravity for physics bodies in pixels/s^2, e.g. world.setGravity(0, 900) for a platformer. Default (0, 0).
    setGravity: (x: number, y: number) -> (),
    --- The current gravity.
    getGravity: () -> (number, number),
    --- The first physics body (solid, physics or anchored entity) on the line from (fromX, fromY) to (toX, toY), or nil. Sensors are skipped unless options.sensors; one-way platforms only stop rays from above.
    raycast: (fromX: number, fromY: number, toX: number, toY: number, options: RaycastOptions?) -> RaycastHit?,
    --- Every body on the line, nearest first.
    raycastAll: (fromX: number, fromY: number, toX: number, toY: number, options: RaycastOptions?) -> { RaycastHit },
    --- Physics and anchored bodies whose top goes below y are destroyed (with their children): clean-up for things that fell out of the level. nil turns it off. Starts at the project's "Destroy fallen entities" setting.
    setFallenHeight: (y: number?) -> (),
    --- The current fallen-destroy height, or nil when it's off.
    getFallenHeight: () -> number?,
    --- Every entity with this tag, in spawn order.
    findTagged: (tag: string) -> { Entity },
    --- The first entity with this tag, or nil.
    findFirstTagged: (tag: string) -> Entity?,
    --- A burst of particles at (x, y): coins, hits, sparks, confetti. They aren't entities (no physics, nothing to clean up), so thousands are cheap. Returns how many were made.
    burst: (options: BurstOptions) -> number,
}

--- Keyboard and mouse.
declare input: {
    --- true while the key is held. Names: "A".."Z", "0".."9", "Space", "Left", "Right", "Up", "Down", "Shift", "Ctrl", "Return", "Escape", "F1".."F12".
    isKeyDown: (key: string) -> boolean,
    --- true while the left mouse button is held.
    isMouseDown: () -> boolean,
    --- Mouse position in world coordinates.
    mousePosition: () -> (number, number),
    --- Mouse position in window pixels: compare with screenSpace entities (HUD buttons).
    mouseScreenPosition: () -> (number, number),
}

--- The game loop and screen.
declare game: {
    --- Calls callback(dt) every frame. dt is the seconds since the last frame (at most 0.1).
    onUpdate: (callback: (dt: number) -> ()) -> (),
    --- Seconds since the game started (stops while paused).
    time: () -> number,
    --- Size of the game view in pixels.
    screenSize: () -> (number, number),
    --- Saves value under key, kept between plays (JSON file per game). Saves nil, booleans, numbers, strings, Colors and tables of these. game.save(key, nil) removes it.
    save: (key: string, value: any) -> (),
    --- The value saved with game.save under key, or default (nil if not given).
    load: (key: string, default: any?) -> any,
    --- The game's own window: title, size, fullscreen, ... (changes apply in the exported game).
    window: Window,
}

--- Physics joints: connect two entities, or an entity and a fixed point (pass nil as b). Both need physics, solid or anchored.
declare Joint: {
    --- Pins them together at one point so they can turn around it: doors, wheels, pendulums, seesaws. Options: x, y (pivot), motorSpeed, maxTorque, minAngle, maxAngle.
    hinge: (a: Entity, b: Entity?, options: HingeOptions?) -> Joint,
    --- Keeps them at most `length` apart, slack when closer: hanging lamps, chains, grappling hooks. Without b, give the fixed point as bx, by.
    rope: (a: Entity, b: Entity?, options: RopeOptions?) -> Joint,
    --- Pulls them back to `length` apart, bouncing: suspension, trampolines, wobbly things. Options: stiffness, damping.
    spring: (a: Entity, b: Entity?, options: SpringOptions?) -> Joint,
    --- Glues them together as they are now. Without b, fixes it in place.
    weld: (a: Entity, b: Entity?, options: WeldOptions?) -> Joint,
    --- A swinging chain of hinged links from a to b (or to the fixed point bx, by): chandeliers, bridges, flails. Destroying links breaks it. Options: links, thickness, color, mass.
    chain: (a: Entity, b: Entity?, options: ChainOptions?) -> Chain,
}

--- Extra windows.
declare Window: {
    --- Opens a new, empty window. All options are optional.
    new: (props: WindowProps?) -> Window,
}

--- Optional camera helper: follow a target, bounds and screen shake.
declare camera: {
    --- Keeps the entity centred, so the world scrolls around it.
    follow: (target: Entity, options: FollowOptions?) -> (),
    --- Stops following and leaves the camera where it is.
    unfollow: () -> (),
    --- The entity being followed, or nil.
    target: () -> Entity?,
    --- Same as world.setCamera. Stops following.
    setPosition: (x: number, y: number) -> (),
    --- Same as world.getCamera.
    getPosition: () -> (number, number),
    --- 1 = normal.
    setZoom: (zoom: number) -> (),
    --- The current zoom.
    getZoom: () -> number,
    --- Never show anything outside this rectangle, e.g. the level size.
    setBounds: (x: number, y: number, w: number, h: number) -> (),
    --- Removes the bounds.
    clearBounds: () -> (),
    --- Screen shake that fades out. Defaults: 8 pixels, 0.3 seconds.
    shake: (intensity: number?, duration: number?) -> (),
    --- Converts screen pixels to world coordinates.
    screenToWorld: (x: number, y: number) -> (number, number),
    --- Converts world coordinates to screen pixels.
    worldToScreen: (x: number, y: number) -> (number, number),
}

--- Coroutine scheduler: wait, run things later or in parallel.
declare task: {
    --- Pauses this script/task for the given seconds of game time (default: until next frame). Returns the time actually waited.
    wait: (seconds: number?) -> number,
    --- Runs a function (or resumes a thread) right away, until it first waits. Returns its thread.
    spawn: (fn: ((...any) -> ...any) | thread, ...any) -> thread,
    --- Runs a function after the given seconds. Returns its thread (see task.cancel).
    delay: (seconds: number, fn: ((...any) -> ...any) | thread, ...any) -> thread,
    --- Runs a function at the end of this frame.
    defer: (fn: ((...any) -> ...any) | thread, ...any) -> thread,
    --- Stops a thread from task.delay/defer/spawn from running again.
    cancel: (thread: thread) -> (),
}

--- Colour constructors.
declare Color: {
    --- A colour from red, green, blue (and alpha) between 0 and 1.
    new: (r: number, g: number, b: number, a: number?) -> Color,
    --- A colour from red, green, blue (and alpha) between 0 and 255.
    fromRGB: (r: number, g: number, b: number, a: number?) -> Color,
    --- A colour from hue, saturation, value (and alpha) between 0 and 1. Hue wraps around.
    fromHSV: (h: number, s: number, v: number, a: number?) -> Color,
    --- A colour from "#rgb", "#rrggbb", "#aarrggbb" or a name like "red".
    fromHex: (hex: string) -> Color,
}

--- Named choices for properties like entity.textXAlign.
declare Enum: {
    --- Left, Center, Right.
    XAlignment: XAlignment,
    --- Top, Center, Bottom.
    YAlignment: YAlignment,
    --- Box, Circle, Polygon (entity.shape).
    Shape: ShapeEnum,
    --- Label, Button, TextBox, CheckBox, Slider, ProgressBar, Dropdown, List (window:add).
    Widget: WidgetEnum,
    --- Every enum.
    GetEnums: (self: any) -> { Enum },
}

--- Writes a warning (orange) to Output.
declare function warn(...: any): ()
