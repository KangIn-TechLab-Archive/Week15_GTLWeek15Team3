-- C++: attach an ASC, initialize a CharacterBase set and grant an attack
-- with the registered Tag below. The C++ Ability owns hit tests and damage.
local attack = "Ability.Attack.Monster.Melee"
local asc, death
local stopped = false
local delay = 0

function Tick(dt)
    if stopped then return end
    -- Wait until all components have completed BeginPlay.
    if not asc then
        asc = Actor:GetAbilitySystem()
        if asc:HasTag("State.Dead") then
            stopped = true
            return
        end
        death = asc:OnGameplayEvent("Event.Death", function(payload)
            stopped = true
        end)
        if not asc:HasTag("Character.Monster") then
            asc:AddLooseTag("Character.Monster")
        end
        -- Hot reload must not refill a living monster's health.
        if asc:GetBase("UCharacterBaseAttributeSet.MaxHealth") == 0 then
            local ok = asc:ApplyEffectToSelf("GE_CharacterBase_Init", { ["Data.MaxHealth"] = 1000 })
            assert(ok, "Monster initialization failed")
        end
    end
    delay = delay - dt
    if stopped or delay > 0 then return end
    delay = 0.2
    local player = World.GetPlayerPawn()
    if not player or not player:IsValid() then return end
    local offset = player:GetActorLocation() - Actor:GetActorLocation()
    if offset:Length() > 1.5 then return end
    local target = player:GetAbilitySystem()
    if not target:HasTag("Character.Player") or target:HasTag("State.Dead") then return end
    if not asc:IsAbilityActive(attack) then
        local result = asc:TryActivateAbilityByTag(attack)
        assert(result ~= "NotGranted", "Grant the monster attack in C++ first")
    end
end

function EndPlay()
    if death then death:Disconnect() end
end
