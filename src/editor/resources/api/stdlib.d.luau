-- Luau built-ins, for Lumen2D Studio's autocomplete and hover docs only.
-- (luau-lsp already knows these, so this file is NOT copied into projects.)
-- Same syntax as lumen.d.luau. Not exhaustive: add entries as you need them.

--- Writes its arguments to Output, separated by tabs.
declare function print(...: any): ()
--- Runs a module once and returns its result. Path is relative to the project folder; the extension is optional.
declare function require(path: string): any
--- Raises an error with this message. level 1 (default) points at the caller.
declare function error(message: any, level: number?): never
--- Errors with message if value is false or nil; otherwise returns value.
declare function assert(value: any, message: string?): any
--- Calls fn(...) and catches errors. Returns true + results, or false + the error.
declare function pcall(fn: (...any) -> ...any, ...any): (boolean, ...any)
--- Like pcall, but calls handler(err) on error.
declare function xpcall(fn: (...any) -> ...any, handler: (err: any) -> any, ...any): (boolean, ...any)
--- The basic type name: "nil", "number", "string", "boolean", "table", "function", "thread", "userdata", "buffer", "vector".
declare function type(value: any): string
--- Like type(), but also knows engine types: typeof(entity) == "Entity".
declare function typeof(value: any): string
--- Converts a value to a string.
declare function tostring(value: any): string
--- Converts a string to a number, or nil if it isn't one.
declare function tonumber(value: any, base: number?): number?
--- Iterates over every key/value pair of a table.
declare function pairs(t: { [any]: any }): (any, any)
--- Iterates over t[1], t[2], ... until a nil.
declare function ipairs(t: { any }): (number, any)
--- Returns the arguments after index n, or the count when n is "#".
declare function select(n: number | string, ...any): ...any
--- The next key/value after key in t.
declare function next(t: { [any]: any }, key: any?): (any, any)
--- Sets a table's metatable.
declare function setmetatable(t: { [any]: any }, mt: { [any]: any }?): { [any]: any }
--- Gets a value's metatable.
declare function getmetatable(value: any): { [any]: any }?
--- t[k] without metamethods.
declare function rawget(t: { [any]: any }, k: any): any
--- t[k] = v without metamethods.
declare function rawset(t: { [any]: any }, k: any, v: any): { [any]: any }
--- a == b without metamethods.
declare function rawequal(a: any, b: any): boolean
--- #t without metamethods.
declare function rawlen(t: { [any]: any } | string): number
--- Returns t[i], ..., t[j].
declare function unpack(t: { any }, i: number?, j: number?): ...any

--- Maths functions and constants.
declare math: {
    --- Absolute value.
    abs: (x: number) -> number,
    --- Smallest integer >= x.
    ceil: (x: number) -> number,
    --- Largest integer <= x.
    floor: (x: number) -> number,
    --- Rounds to the nearest integer (halves away from zero).
    round: (x: number) -> number,
    --- Keeps x between min and max.
    clamp: (x: number, min: number, max: number) -> number,
    --- The largest argument.
    max: (x: number, ...number) -> number,
    --- The smallest argument.
    min: (x: number, ...number) -> number,
    --- -1, 0 or 1.
    sign: (x: number) -> number,
    --- Square root.
    sqrt: (x: number) -> number,
    --- x to the power y (same as x ^ y).
    pow: (x: number, y: number) -> number,
    --- Remainder of x / y, rounded towards zero.
    fmod: (x: number, y: number) -> number,
    --- Linear interpolation: a + (b - a) * t.
    lerp: (a: number, b: number, t: number) -> number,
    --- Remaps x from the range [inMin, inMax] to [outMin, outMax].
    map: (x: number, inMin: number, inMax: number, outMin: number, outMax: number) -> number,
    --- Sine (radians).
    sin: (x: number) -> number,
    --- Cosine (radians).
    cos: (x: number) -> number,
    --- Tangent (radians).
    tan: (x: number) -> number,
    --- Arc sine, in radians.
    asin: (x: number) -> number,
    --- Arc cosine, in radians.
    acos: (x: number) -> number,
    --- Arc tangent. With two arguments, the angle of the vector (x, y) in radians.
    atan2: (y: number, x: number) -> number,
    --- Arc tangent, in radians.
    atan: (x: number) -> number,
    --- Radians to degrees.
    deg: (x: number) -> number,
    --- Degrees to radians.
    rad: (x: number) -> number,
    --- e^x.
    exp: (x: number) -> number,
    --- Logarithm (natural, or in the given base).
    log: (x: number, base: number?) -> number,
    --- Base-10 logarithm.
    log10: (x: number) -> number,
    --- No arguments: 0 <= n < 1. One: 1..m. Two: m..n (integers).
    random: (m: number?, n: number?) -> number,
    --- Seeds math.random.
    randomseed: (seed: number) -> (),
    --- Perlin noise in roughly [-1, 1].
    noise: (x: number, y: number?, z: number?) -> number,
    --- 3.14159...
    pi: number,
    --- Infinity.
    huge: number,
}

--- String functions. Also callable as methods: s:upper().
declare string: {
    --- Formats values into a string, like C's printf: string.format("%.2f", x).
    format: (fmt: string, ...any) -> string,
    --- Length in bytes.
    len: (s: string) -> number,
    --- Lowercase copy.
    lower: (s: string) -> string,
    --- Uppercase copy.
    upper: (s: string) -> string,
    --- Substring from i to j (inclusive, negative counts from the end).
    sub: (s: string, i: number, j: number?) -> string,
    --- s repeated n times, optionally with a separator.
    rep: (s: string, n: number, sep: string?) -> string,
    --- Reversed copy.
    reverse: (s: string) -> string,
    --- Splits s at each separator (default ",").
    split: (s: string, separator: string?) -> { string },
    --- Finds a pattern; returns start and end indices, or nil.
    find: (s: string, pattern: string, init: number?, plain: boolean?) -> (number?, number?),
    --- Returns the captures of the first match of pattern, or nil.
    match: (s: string, pattern: string, init: number?) -> ...string?,
    --- Iterates over every match of pattern.
    gmatch: (s: string, pattern: string) -> () -> ...string,
    --- Replaces matches of pattern. Returns the new string and the number of replacements.
    gsub: (s: string, pattern: string, repl: string | { [string]: string } | (...string) -> string, n: number?) -> (string, number),
    --- Byte values of characters i..j.
    byte: (s: string, i: number?, j: number?) -> ...number,
    --- String from byte values.
    char: (...number) -> string,
}

--- Table (array and dictionary) functions.
declare table: {
    --- Adds value at the end, or at position pos.
    insert: (t: { any }, value: any) -> (),
    --- Removes and returns t[pos] (default: the last item).
    remove: (t: { any }, pos: number?) -> any,
    --- Sorts in place, optionally with comp(a, b) -> a comes first.
    sort: (t: { any }, comp: ((a: any, b: any) -> boolean)?) -> (),
    --- Joins items into a string.
    concat: (t: { any }, sep: string?, i: number?, j: number?) -> string,
    --- The index of value in t, or nil.
    find: (t: { any }, value: any, init: number?) -> number?,
    --- A shallow copy.
    clone: (t: { [any]: any }) -> { [any]: any },
    --- Removes every key.
    clear: (t: { [any]: any }) -> (),
    --- An array of n copies of value.
    create: (n: number, value: any?) -> { any },
    --- Makes t read-only.
    freeze: (t: { [any]: any }) -> { [any]: any },
    --- Whether t is read-only.
    isfrozen: (t: { [any]: any }) -> boolean,
    --- Packs the arguments into a table with field n.
    pack: (...any) -> { [any]: any },
    --- Returns t[i], ..., t[j].
    unpack: (t: { any }, i: number?, j: number?) -> ...any,
    --- Copies a1[f..e] into a2 (default a1) starting at t.
    move: (a1: { any }, f: number, e: number, t: number, a2: { any }?) -> { any },
}

--- Coroutines. For waiting in game code, task.wait is usually easier.
declare coroutine: {
    --- Creates a coroutine from a function.
    create: (fn: (...any) -> ...any) -> thread,
    --- Starts or continues a coroutine.
    resume: (co: thread, ...any) -> (boolean, ...any),
    --- Suspends the running coroutine.
    yield: (...any) -> ...any,
    --- "running", "suspended", "normal" or "dead".
    status: (co: thread) -> string,
    --- A function that resumes a new coroutine each time it's called.
    wrap: (fn: (...any) -> ...any) -> (...any) -> ...any,
    --- The running coroutine.
    running: () -> thread,
    --- Whether the running code may yield.
    isyieldable: () -> boolean,
    --- Closes a suspended coroutine.
    close: (co: thread) -> (boolean, any),
}

--- Time functions.
declare os: {
    --- High-precision seconds, for measuring durations.
    clock: () -> number,
    --- Seconds since 1970 (Unix time).
    time: (t: { [string]: any }?) -> number,
    --- Formats a time as a string or table.
    date: (format: string?, time: number?) -> any,
    --- t2 - t1 in seconds.
    difftime: (t2: number, t1: number?) -> number,
}
