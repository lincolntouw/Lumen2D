// Random library: seeded random number generators. The same seed gives the
// same numbers on every computer and every run (xoshiro256**, seeded with
// splitmix64), so levels, loot and maps can be generated from a seed.
//
//   local rng = Random.new(42)          -- or Random.new("level-3"), or Random.new() for a random seed
//   rng:integer(1, 6)                   -- 1..6, both included
//   rng:number()  rng:number(5, 10)     -- 0 <= n < 1, or 5 <= n < 10
//   rng:chance(0.25)                    -- true a quarter of the time
//   rng:pick({ "a", "b", "c" })         -- one of them
//   rng:shuffle(list)                   -- in place (also returns it)
//   rng:unitVector()                    -- x, y: a random direction
//   rng:clone()                         -- a copy that continues the same sequence
//   rng.seed                            -- the seed it started with

#include "core/api/ApiCommon.h"

#include <QRandomGenerator>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace lumen::api {
namespace {

constexpr const char* RandomMeta = "Lumen.Random";

struct Rng
{
    uint64_t s[4];
    double seed;           // as given (a number), or the hash of a string seed
};

uint64_t splitmix(uint64_t& x)
{
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

uint64_t next(Rng& r)
{
    uint64_t* s = r.s;
    const uint64_t result = rotl(s[1] * 5, 7) * 9;
    const uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return result;
}

void seedRng(Rng& r, double seed)
{
    r.seed = seed;
    // Whole numbers seed exactly; fractions use their bits.
    uint64_t x;
    if (seed == std::floor(seed) && std::abs(seed) < 9.0e15) {
        x = uint64_t(int64_t(seed));
    } else {
        std::memcpy(&x, &seed, sizeof x);
    }
    for (uint64_t& v : r.s)
        v = splitmix(x);
}

double nextDouble(Rng& r) { return double(next(r) >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)

// 0..range-1 without bias (Lemire's method).
uint64_t below(Rng& r, uint64_t range)
{
    if (range == 0)
        return next(r);   // the full 2^64
    uint64_t x = next(r);
    // Portable 64x64->128 multiply (MSVC has no __uint128_t).
    auto mulhi = [](uint64_t a, uint64_t b, uint64_t* lo) {
        const uint64_t aLo = a & 0xffffffff, aHi = a >> 32, bLo = b & 0xffffffff, bHi = b >> 32;
        const uint64_t p0 = aLo * bLo, p1 = aLo * bHi, p2 = aHi * bLo, p3 = aHi * bHi;
        const uint64_t mid = (p0 >> 32) + (p1 & 0xffffffff) + (p2 & 0xffffffff);
        *lo = (mid << 32) | (p0 & 0xffffffff);
        return p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
    };
    uint64_t lo;
    uint64_t hi = mulhi(x, range, &lo);
    if (lo < range) {
        const uint64_t threshold = (0 - range) % range;
        while (lo < threshold) {
            x = next(r);
            hi = mulhi(x, range, &lo);
        }
    }
    return hi;
}

Rng* checkRng(lua_State* L, int idx) { return static_cast<Rng*>(luaL_checkudata(L, idx, RandomMeta)); }

Rng* pushRng(lua_State* L)
{
    auto* r = static_cast<Rng*>(lua_newuserdata(L, sizeof(Rng)));
    luaL_getmetatable(L, RandomMeta);
    lua_setmetatable(L, -2);
    return r;
}

// FNV-1a: a string seed gives the same number everywhere.
double hashSeed(const char* s, size_t len)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= uint8_t(s[i]);
        h *= 1099511628211ULL;
    }
    return double(h >> 11);   // fits a double exactly
}

// Random.new(seed?)
int randomNew(lua_State* L)
{
    double seed;
    if (lua_isnoneornil(L, 1)) {
        seed = double(QRandomGenerator::global()->generate64() >> 11);
    } else if (lua_type(L, 1) == LUA_TSTRING) {
        size_t len = 0;
        const char* s = lua_tolstring(L, 1, &len);
        seed = hashSeed(s, len);
    } else {
        seed = luaL_checknumber(L, 1);
        if (!std::isfinite(seed))
            luaL_error(L, "Random.new: the seed must be a finite number or a string");
    }
    seedRng(*pushRng(L), seed);
    return 1;
}

// rng:integer(min, max): both included
int rngInteger(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    const double minD = luaL_checknumber(L, 2), maxD = luaL_checknumber(L, 3);
    if (minD != std::floor(minD) || maxD != std::floor(maxD))
        luaL_error(L, "integer(min, max) takes whole numbers");
    if (minD > maxD)
        luaL_error(L, "integer(min, max): min (%g) is bigger than max (%g)", minD, maxD);
    if (std::abs(minD) > 9.0e15 || std::abs(maxD) > 9.0e15)
        luaL_error(L, "integer(min, max): too big");
    const int64_t lo = int64_t(minD), hi = int64_t(maxD);
    lua_pushnumber(L, double(lo + int64_t(below(r, uint64_t(hi - lo) + 1))));
    return 1;
}

// rng:number(min?, max?): min <= n < max (0..1 by default)
int rngNumber(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    const double lo = luaL_optnumber(L, 2, 0), hi = luaL_optnumber(L, 3, lua_isnoneornil(L, 2) ? 1 : 0);
    if (lua_isnoneornil(L, 3) && !lua_isnoneornil(L, 2))
        luaL_error(L, "number(min, max) needs both, or neither (0 to 1)");
    lua_pushnumber(L, lo + (hi - lo) * nextDouble(r));
    return 1;
}

// rng:chance(p): true with probability p (0..1)
int rngChance(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    lua_pushboolean(L, nextDouble(r) < luaL_checknumber(L, 2));
    return 1;
}

// rng:pick(list): a random element (nil for an empty list)
int rngPick(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    const int n = lua_objlen(L, 2);
    if (n == 0) {
        lua_pushnil(L);
        return 1;
    }
    lua_rawgeti(L, 2, int(below(r, uint64_t(n))) + 1);
    return 1;
}

// rng:shuffle(list): Fisher-Yates, in place; returns the list
int rngShuffle(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    const int n = lua_objlen(L, 2);
    for (int i = n; i > 1; --i) {
        const int j = int(below(r, uint64_t(i))) + 1;
        lua_rawgeti(L, 2, i);
        lua_rawgeti(L, 2, j);
        lua_rawseti(L, 2, i);
        lua_rawseti(L, 2, j);
    }
    lua_pushvalue(L, 2);
    return 1;
}

// rng:unitVector() -> x, y
int rngUnitVector(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    const double a = nextDouble(r) * 2 * 3.14159265358979323846;
    lua_pushnumber(L, std::cos(a));
    lua_pushnumber(L, std::sin(a));
    return 2;
}

int rngClone(lua_State* L)
{
    const Rng copy = *checkRng(L, 1);
    *pushRng(L) = copy;
    return 1;
}

int rngIndex(lua_State* L)
{
    Rng& r = *checkRng(L, 1);
    const char* key = luaL_checkstring(L, 2);
    auto is = [key](const char* k) { return std::strcmp(key, k) == 0; };
    if (is("seed"))            lua_pushnumber(L, r.seed);
    else if (is("integer"))    lua_pushcfunction(L, rngInteger, "integer");
    else if (is("number"))     lua_pushcfunction(L, rngNumber, "number");
    else if (is("chance"))     lua_pushcfunction(L, rngChance, "chance");
    else if (is("pick"))       lua_pushcfunction(L, rngPick, "pick");
    else if (is("shuffle"))    lua_pushcfunction(L, rngShuffle, "shuffle");
    else if (is("unitVector")) lua_pushcfunction(L, rngUnitVector, "unitVector");
    else if (is("clone"))      lua_pushcfunction(L, rngClone, "clone");
    else                       luaL_error(L, "Random has no member '%s'", key);
    return 1;
}

int rngNewIndex(lua_State* L)
{
    luaL_error(L, "Random.%s can't be set (make a new one with Random.new(seed))", luaL_checkstring(L, 2));
    return 0;
}

int rngToString(lua_State* L)
{
    lua_pushfstring(L, "Random(seed %s)", qPrintable(QString::number(checkRng(L, 1)->seed, 'g', 17)));
    return 1;
}

} // namespace

void registerRandom(lua_State* L)
{
    luaL_newmetatable(L, RandomMeta);
    lua_pushcfunction(L, rngIndex, "__index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, rngNewIndex, "__newindex");
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, rngToString, "__tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushstring(L, "Random");
    lua_setfield(L, -2, "__type");
    lua_pop(L, 1);

    static const luaL_Reg lib[] = {
        {"new", randomNew},
        {nullptr, nullptr},
    };
    luaL_register(L, "Random", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api
