-- Copyright (c) 2026 Chest-Software (REKISX)
-- SPDX-License-Identifier: LicenseRef-MITNC-1.0
-- Mallet server bridge installed per published map.
-- Only load the exact local script approved when publishing.
local expected = "__MAP__"
local source = debug.getinfo(1, "S").source:gsub("\\", "/")
local root = source:match("^@(.+)/[^/]+/[^/]+/[^/]+/[^/]+$")
local function read(path)
    local f = io.open(path, "rb")
    if not f then return nil end
    local data = f:read(2097153)
    f:close()
    return data
end
hook.add("LevelInit", "Mallet." .. expected, function(name, _, _, _, restoring, background)
    if restoring or background or name ~= expected or not root then return end
    local path = root .. "/maps/" .. expected .. ".lua"
    local text = read(path)
    if not text or #text > 2097152 or text:byte(1) == 27 or
        text ~= read(root .. "/lua/mallet/" .. expected .. ".approved") then
        print("[Mallet] Missing or changed script. Publish again: " .. expected)
        return
    end
    local run, err = loadstring(text, "@" .. path)
    if not run then print("[Mallet] " .. tostring(err)) return end
    local ok, reason = pcall(run)
    if not ok then print("[Mallet] " .. tostring(reason)) end
end)
