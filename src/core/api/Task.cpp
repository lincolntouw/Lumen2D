// task library: the coroutine scheduler's script side. The scheduling itself
// (waiting list, resuming, errors) is in LuauRuntime::schedule / runScheduler.

#include "core/api/ApiCommon.h"

namespace lumen::api {
namespace {

// task.wait(seconds = 0) -> number   (seconds actually waited)
int taskWait(lua_State* L)
{
    if (!lua_isyieldable(L))
        luaL_error(L, "task.wait can't be used here (not inside a script, task or onUpdate handler)");
    const double seconds = luaL_optnumber(L, 1, 0.0);
    lua_pushthread(L);
    runtime(L)->schedule(L, -1, seconds, true, 0);
    lua_pop(L, 1);
    return lua_yield(L, 0);
}

// Stack: [ ... fnOrThread, args... ] starting at `fnIdx`. Replaces the
// function/thread and args with a thread ready to resume, left at `fnIdx`.
// Returns the number of args waiting on that thread's stack.
int prepareThread(lua_State* L, int fnIdx, lua_State** out)
{
    const int nargs = lua_gettop(L) - fnIdx;
    if (lua_isthread(L, fnIdx)) {
        lua_State* co = lua_tothread(L, fnIdx);
        if (lua_costatus(L, co) != LUA_COSUS)
            luaL_error(L, "cannot resume a thread that is running or finished");
        runtime(L)->cancel(co);   // spawning a waiting thread wakes it now
        lua_xmove(L, co, nargs);
        *out = co;
        return nargs;
    }
    luaL_checktype(L, fnIdx, LUA_TFUNCTION);
    lua_State* co = lua_newthread(L);
    lua_insert(L, fnIdx);              // [ ... co, fn, args... ]
    lua_xmove(L, co, nargs + 1);       // fn + args move to the new thread
    *out = co;
    return nargs;
}

// task.spawn(fn | thread, ...) -> thread   (runs now, until it first waits)
int taskSpawn(lua_State* L)
{
    lua_State* co = nullptr;
    const int nargs = prepareThread(L, 1, &co);
    lua_settop(L, 1);
    runtime(L)->resumeThread(co, nargs);
    return 1;
}

// task.delay(seconds, fn | thread, ...) -> thread
int taskDelay(lua_State* L)
{
    const double seconds = luaL_checknumber(L, 1);
    lua_State* co = nullptr;
    const int nargs = prepareThread(L, 2, &co);
    lua_settop(L, 2);
    runtime(L)->schedule(L, 2, seconds, false, nargs);
    return 1;
}

// task.defer(fn | thread, ...) -> thread   (runs at the end of this frame)
int taskDefer(lua_State* L)
{
    lua_State* co = nullptr;
    const int nargs = prepareThread(L, 1, &co);
    lua_settop(L, 1);
    runtime(L)->schedule(L, 1, 0.0, false, nargs);
    return 1;
}

// task.cancel(thread)
int taskCancel(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTHREAD);
    runtime(L)->cancel(lua_tothread(L, 1));
    return 0;
}

} // namespace

void registerTask(lua_State* L)
{
    static const luaL_Reg lib[] = {
        {"wait", taskWait},
        {"spawn", taskSpawn},
        {"delay", taskDelay},
        {"defer", taskDefer},
        {"cancel", taskCancel},
        {nullptr, nullptr},
    };
    luaL_register(L, "task", lib);
    lua_pop(L, 1);
}

} // namespace lumen::api