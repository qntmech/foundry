-- Foundry all-features boot script.
--
-- Runs once when the project opens (project.json -> settings.startScript).
-- Its job is to drive the whole Lua surface against a live scene: entity
-- creation, the transform accessors, rigid bodies, forces and audio sources.
-- Everything is logged, so a headless CI run proves the scripting API works
-- without anybody watching a window.

local function log(message)
	print("[test_scene] " .. message)
end

-- ---------------------------------------------------------------- entity ---
local probe = CreateEntity("LuaProbe")
log(string.format("CreateEntity -> name '%s', valid %s, HasTransform %s, HasRigidBody %s",
                  probe:GetName(), tostring(probe:IsValid()), tostring(probe:HasTransform()),
                  tostring(probe:HasRigidBody())))

probe:SetName("LuaProbeRenamed")
log("SetName -> " .. probe:GetName())

-- -------------------------------------------------------------- transform ---
probe:SetPosition(1.0, 2.0, 3.0)
probe:SetRotation(0.0, 0.0, 0.0, 1.0)
probe:SetScale(2.0, 2.0, 2.0)

local position = probe:GetPosition()
local rotation = probe:GetRotation()
local scale = probe:GetScale()
log(string.format("transform readback pos(%.2f %.2f %.2f) quat(%.2f %.2f %.2f %.2f) scale(%.2f %.2f %.2f)",
                  position.x, position.y, position.z,
                  rotation.x, rotation.y, rotation.z, rotation.w,
                  scale.x, scale.y, scale.z))

-- -------------------------------------------------------------- rigidbody ---
probe:AddRigidBody("Sphere", 0.5, 0.0, 0.0)
log("AddRigidBody -> HasRigidBody " .. tostring(probe:HasRigidBody()))

probe:SetMass(3.0)
probe:SetVelocity(0.0, 5.0, 0.0)
probe:ApplyImpulse(1.0, 0.0, 0.0)
probe:ApplyForce(0.0, 9.81, 0.0)

local velocity = probe:GetVelocity()
log(string.format("after impulse velocity(%.2f %.2f %.2f)", velocity.x, velocity.y, velocity.z))

probe:SetKinematic(true)
probe:SetKinematic(false)
probe:SetStatic(false)
log("SetKinematic / SetStatic round-tripped")

-- ------------------------------------------------------------------ audio ---
probe:AddAudioSource("../../assets/audio/test_tone.wav")
log("AddAudioSource -> HasAudioSource " .. tostring(probe:HasAudioSource()))
probe:SetSoundVolume(0.4)
probe:SetSoundPitch(1.0)
probe:SetSoundLooping(true)
probe:PlaySound()
log(string.format("playing %s, length %.3fs", tostring(probe:IsSoundPlaying()), probe:GetSoundLength()))
probe:StopSound()
log("PlaySound / StopSound done")

-- --------------------------------------------------------------- destroy ---
DestroyEntity(probe)
log("DestroyEntity -> valid " .. tostring(probe:IsValid()))

-- Left in the scene so the physics step has something to simulate.
local floater = CreateEntity("LuaFloater")
floater:SetPosition(-3.0, 6.0, -3.0)
floater:AddRigidBody("Capsule", 0.4, 0.6, 0.0)
floater:SetMass(1.5)
log("created LuaFloater with a capsule body")

log("boot script complete")
