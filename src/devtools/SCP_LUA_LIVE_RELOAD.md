# Live Lua reload

Build the updated client and server once. After that, no launch option, console
command, map change, or game restart is needed to pick up supported local Lua
edits while a map is running. Save the loose file under the game directory
used by that client or server (not a different source tree or a VPK). Each Lua
VM watches its own files. This feature does not send files over the network.

## Files and behavior

- New and changed `.lua` files are discovered directly inside `lua/game/shared`,
  `lua/autorun`, and the matching `lua/game/client` / `lua/game/server` and
  `lua/autorun/client` / `lua/autorun/server` directories. The same layout is
  watched under `gamemodes/<active mode>/content/lua`. Other files can be
  tracked as dependencies if the watched entry loads them with `include()`.
- For a loaded gamemode, `gamemode/init.lua` (server) or `cl_init.lua` (client)
  and its includes (often `shared.lua`) can update callbacks in place. Map
  initialization is not replayed; running state and tables are kept.
- For an already registered local SWEP, its selected `init.lua`, `cl_init.lua`
  or `shared.lua` entry and its includes can update Lua methods in the
  definition and existing instances of that class, including equipped weapons.
  Native ammo/prediction and Lua instance state are not reset. Factory registration,
  model/precaching changes, brand-new classes, and propagating a base-weapon edit
  to already spawned derived classes aren't handled mid-map.
- Cached/downloaded Lua, packed files, Lua GameUI, entity factories and arbitrary
  already-loaded `require()` modules aren't hot-reloaded. Deleting a script
  doesn't unload it. If a save fails, the last good hooks and methods remain.
  Engine effects (for example spawning something) can't be rolled back, so use
  top-level Lua for declarations and registrations, not one-off game actions.

## Quick check in game

On a test map, create `lua/autorun/server/live_reload_check.lua` containing
`print("server live reload v1")`. The server console should print it on save.
Change `v1` to `v2` and save again without leaving the map. Do the same under
`lua/autorun/client` with a different message and check the client console.
A reload is normally visible after a short save debounce (about a second).
The log prefix is `[Lua reload/server]` or `[Lua reload/client]`.
