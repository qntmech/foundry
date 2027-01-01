-- Attached to ScriptedEntity in test_scene.fscene.json.
--
-- ScriptComponent resolves OnCreate / OnUpdate / OnDestroy as globals after
-- running this file, calls OnCreate once, OnUpdate every frame and OnDestroy
-- when the entity goes away. Bobbing the transform here proves the per-frame
-- Lua path runs with a real timestep.

local elapsed = 0.0
local origin = { 4.0, 1.0, 4.0 }

function OnCreate(entity)
	elapsed = 0.0

	local position = entity:GetPosition()
	origin = { position.x, position.y, position.z }

	print(string.format("[scripted_demo] OnCreate '%s' at (%.2f %.2f %.2f)",
	                    entity:GetName(), origin[1], origin[2], origin[3]))
end

function OnUpdate(dt, entity)
	if not entity:IsValid() then
		return
	end

	local previous = elapsed
	elapsed = elapsed + dt

	entity:SetPosition(origin[1], origin[2] + math.sin(elapsed * 2.0) * 0.5, origin[3])

	-- Once a simulated second, not once a frame: enough to see it ticking.
	if math.floor(elapsed) ~= math.floor(previous) then
		print(string.format("[scripted_demo] OnUpdate t=%.1fs dt=%.4f", elapsed, dt))
	end
end

function OnDestroy(entity)
	print(string.format("[scripted_demo] OnDestroy '%s'", entity:GetName()))
end
