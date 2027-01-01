-- Prefab automation bindings, exercised against the shipped asset tree.
--
--   FoundryEditor --project projects/test --script scripts/prefab_probe.lua --headless
--
-- The editor has no frame bound, so this exits via the timeout rather than on
-- its own; the lines below are the assertion. Output uses print/string.format
-- because ScriptBindings opens only base, math, string and table -- a Foundry
-- script has no io library.

local names = GetPrefabNames()

local listed = 0
for index, name in ipairs(names) do
	listed = index
	print(string.format("[prefab]   [%d] %s", index, tostring(name)))
end
print(string.format("[prefab] GetPrefabNames listed %d prefab(s)", listed))

local entity = InstantiatePrefab("Cube", 4.0, 0.5, 0.0)
local valid = entity ~= nil and entity:IsValid()
print("[prefab] InstantiatePrefab('Cube', 4, 0.5, 0) valid? " .. tostring(valid))

if valid then
	print("[prefab]   name = " .. tostring(entity:GetName()))
	print("[prefab]   HasTransform = " .. tostring(entity:HasTransform()))

	-- GetPosition's shape is read through pcall on purpose: a binding mismatch
	-- here should not hide the result above.
	local ok, position = pcall(function()
		return entity:GetPosition()
	end)

	if ok and position ~= nil then
		print(string.format("[prefab]   position = %s, %s, %s", tostring(position.x), tostring(position.y), tostring(position.z)))
	else
		print("[prefab]   position unreadable")
	end
else
	print("[prefab]   FAILED to place the shipped Cube prefab")
end

-- A missing prefab has to come back invalid rather than throw, so a typo in a
-- script is visible instead of fatal.
local missing = InstantiatePrefab("NoSuchPrefab", 0.0, 0.0, 0.0)
print("[prefab] unknown prefab valid? " .. tostring(missing ~= nil and missing:IsValid()))

print("[prefab] probe complete")