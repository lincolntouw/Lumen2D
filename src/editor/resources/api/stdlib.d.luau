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
--- Memory used by Lua, in kilobytes.
declare function gcinfo(): number
--- An empty userdata, optionally with its own metatable.
declare function newproxy(withMetatable: boolean?): any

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
    --- Splits x into m and e with x = m * 2^e and 0.5 <= |m| < 1.
    frexp: (x: number) -> (number, number),
    --- m * 2^e.
    ldexp: (m: number, e: number) -> number,
    --- The integer and fractional parts of x.
    modf: (x: number) -> (number, number),
    --- Hyperbolic sine.
    sinh: (x: number) -> number,
    --- Hyperbolic cosine.
    cosh: (x: number) -> number,
    --- Hyperbolic tangent.
    tanh: (x: number) -> number,
    --- Whether x is NaN (not a number).
    isnan: (x: number) -> boolean,
    --- Whether x is infinite.
    isinf: (x: number) -> boolean,
    --- Whether x is neither infinite nor NaN.
    isfinite: (x: number) -> boolean,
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
    --- Packs values into a binary string using a format like "<i4f".
    pack: (fmt: string, ...any) -> string,
    --- Reads values packed with string.pack, then the next position.
    unpack: (fmt: string, s: string, pos: number?) -> ...any,
    --- The size in bytes of string.pack(fmt, ...).
    packsize: (fmt: string) -> number,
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
    --- The largest positive numeric key.
    maxn: (t: { any }) -> number,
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

--- Bitwise operations on 32-bit unsigned integers.
declare bit32: {
    --- Bitwise AND of all arguments.
    band: (...number) -> number,
    --- Bitwise OR of all arguments.
    bor: (...number) -> number,
    --- Bitwise XOR of all arguments.
    bxor: (...number) -> number,
    --- Bitwise NOT.
    bnot: (x: number) -> number,
    --- Whether the AND of all arguments is non-zero.
    btest: (...number) -> boolean,
    --- Shifts left by n bits.
    lshift: (x: number, n: number) -> number,
    --- Shifts right by n bits, filling with zeros.
    rshift: (x: number, n: number) -> number,
    --- Shifts right by n bits, keeping the sign bit.
    arshift: (x: number, n: number) -> number,
    --- Rotates left by n bits.
    lrotate: (x: number, n: number) -> number,
    --- Rotates right by n bits.
    rrotate: (x: number, n: number) -> number,
    --- Bits field..field+width-1 of x (width defaults to 1).
    extract: (x: number, field: number, width: number?) -> number,
    --- x with bits field..field+width-1 replaced by v.
    replace: (x: number, v: number, field: number, width: number?) -> number,
    --- Number of leading zero bits.
    countlz: (x: number) -> number,
    --- Number of trailing zero bits.
    countrz: (x: number) -> number,
    --- Reverses the byte order.
    byteswap: (x: number) -> number,
}

--- UTF-8 strings (characters that take more than one byte).
declare utf8: {
    --- A string from code points.
    char: (...number) -> string,
    --- The pattern that matches one UTF-8 character.
    charpattern: string,
    --- Iterates over (byte position, code point) of each character.
    codes: (s: string) -> ((string, number) -> (number, number), string, number),
    --- Code points of the characters starting between bytes i and j.
    codepoint: (s: string, i: number?, j: number?) -> ...number,
    --- Number of characters (not bytes), or nil and the position of the first invalid byte.
    len: (s: string, i: number?, j: number?) -> (number?, number?),
    --- Byte position of the n-th character.
    offset: (s: string, n: number?, i: number?) -> number?,
}

--- Fixed-size blocks of raw bytes. Offsets start at 0.
declare buffer: {
    --- A new buffer of size bytes, all zero.
    create: (size: number) -> buffer,
    --- A buffer holding the bytes of a string.
    fromstring: (s: string) -> buffer,
    --- The buffer's bytes as a string.
    tostring: (b: buffer) -> string,
    --- Size in bytes.
    len: (b: buffer) -> number,
    --- Copies count bytes (default: all) from source at sourceOffset to target at targetOffset.
    copy: (target: buffer, targetOffset: number, source: buffer, sourceOffset: number?, count: number?) -> (),
    --- Sets count bytes (default: to the end) starting at offset to value.
    fill: (b: buffer, offset: number, value: number, count: number?) -> (),
    --- Signed 8-bit integer at offset.
    readi8: (b: buffer, offset: number) -> number,
    --- Unsigned 8-bit integer at offset.
    readu8: (b: buffer, offset: number) -> number,
    --- Signed 16-bit integer at offset.
    readi16: (b: buffer, offset: number) -> number,
    --- Unsigned 16-bit integer at offset.
    readu16: (b: buffer, offset: number) -> number,
    --- Signed 32-bit integer at offset.
    readi32: (b: buffer, offset: number) -> number,
    --- Unsigned 32-bit integer at offset.
    readu32: (b: buffer, offset: number) -> number,
    --- 32-bit float at offset.
    readf32: (b: buffer, offset: number) -> number,
    --- 64-bit float at offset.
    readf64: (b: buffer, offset: number) -> number,
    --- Writes a signed 8-bit integer.
    writei8: (b: buffer, offset: number, value: number) -> (),
    --- Writes an unsigned 8-bit integer.
    writeu8: (b: buffer, offset: number, value: number) -> (),
    --- Writes a signed 16-bit integer.
    writei16: (b: buffer, offset: number, value: number) -> (),
    --- Writes an unsigned 16-bit integer.
    writeu16: (b: buffer, offset: number, value: number) -> (),
    --- Writes a signed 32-bit integer.
    writei32: (b: buffer, offset: number, value: number) -> (),
    --- Writes an unsigned 32-bit integer.
    writeu32: (b: buffer, offset: number, value: number) -> (),
    --- Writes a 32-bit float.
    writef32: (b: buffer, offset: number, value: number) -> (),
    --- Writes a 64-bit float.
    writef64: (b: buffer, offset: number, value: number) -> (),
    --- count bytes at offset, as a string.
    readstring: (b: buffer, offset: number, count: number) -> string,
    --- Writes a string (or its first count bytes) at offset.
    writestring: (b: buffer, offset: number, value: string, count: number?) -> (),
    --- count bits (up to 32) starting at bit bitOffset.
    readbits: (b: buffer, bitOffset: number, count: number) -> number,
    --- Writes the low count bits of value starting at bit bitOffset.
    writebits: (b: buffer, bitOffset: number, count: number, value: number) -> (),
}

--- A 3D vector of numbers. Supports + - * / with numbers and other vectors.
declare extern type vector with
    x: number
    y: number
    z: number
end

--- Vector maths (vector values are fast and immutable).
declare vector: {
    --- A vector from x, y (and z, default 0).
    create: (x: number, y: number, z: number?) -> vector,
    --- Length.
    magnitude: (v: vector) -> number,
    --- Same direction, length 1.
    normalize: (v: vector) -> vector,
    --- Cross product.
    cross: (a: vector, b: vector) -> vector,
    --- Dot product.
    dot: (a: vector, b: vector) -> number,
    --- Angle between a and b in radians (signed around axis, if given).
    angle: (a: vector, b: vector, axis: vector?) -> number,
    --- Each component rounded down.
    floor: (v: vector) -> vector,
    --- Each component rounded up.
    ceil: (v: vector) -> vector,
    --- Each component's absolute value.
    abs: (v: vector) -> vector,
    --- Each component's sign (-1, 0 or 1).
    sign: (v: vector) -> vector,
    --- Each component kept between min and max.
    clamp: (v: vector, min: vector, max: vector) -> vector,
    --- Component-wise maximum.
    max: (v: vector, ...vector) -> vector,
    --- Component-wise minimum.
    min: (v: vector, ...vector) -> vector,
    --- a + (b - a) * t.
    lerp: (a: vector, b: vector, t: number) -> vector,
    --- (0, 0, 0).
    zero: vector,
    --- (1, 1, 1).
    one: vector,
}

--- Debugging helpers.
declare debug: {
    --- The call stack as text (for error messages).
    traceback: (message: string?, level: number?) -> string,
    --- Information about a function or stack level. what is a string of "slnaf".
    info: (target: any, what: string) -> ...any,
}