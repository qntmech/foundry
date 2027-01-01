-- Builds the Tetris sample through the automation API alone: one host entity
-- carrying the game script. Every rule the game follows lives in tetris.lua;
-- this file only assembles the host.
--
-- Run it headlessly:
--     FoundryEditor.exe --project projects/test --headless --script scripts/tetris_bootstrap.lua
--
-- An automation script runs to completion before EditorApplication::Run() is
-- entered, so the host entity and its ScriptComponent exist by the time the
-- frame loop starts and OnCreate fires on the first simulated frame.

local host = CreateEntity("TetrisGame")
AddScript(host, "scripts/tetris.lua")

print(string.format("[tetris_bootstrap] attached '%s' (transform: %s)",
                    host:GetName(), host:HasTransform() and "yes" or "no"))