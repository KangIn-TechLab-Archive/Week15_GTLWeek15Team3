#ifdef _DEBUG
#include "FLuaRuntime.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include "Engine/FWorldContext.h"
#include "Engine/UWorld.h"
#include <cstdio>

namespace Engine {
struct FLuaRuntimeAccess {
    static bool Run();
    static bool HunterHUD(UWorld& World, AActor& Pawn, bool CanWire, float ColorSeconds);
};

bool RunLuaGASChecks() { return FLuaRuntimeAccess::Run(); }
bool RunLuaHunterHUDCheck(UWorld& World, AActor& Pawn, bool CanWire, float ColorSeconds) {
    return FLuaRuntimeAccess::HunterHUD(World, Pawn, CanWire, ColorSeconds);
}

// CombatHUD reads the yado gauge timer and Y availability through the same Lua usertype.
bool FLuaRuntimeAccess::HunterHUD(UWorld& World, AActor& Pawn, bool CanWire, float ColorSeconds) {
    FLuaRuntime runtime(World);
    auto lua = runtime.mLuaVM.GetState();
    lua["Pawn"] = FLuaRuntime::FActorRef{CoreUObject::MakeObjectRef(&Pawn)};
    lua["ExpectWire"] = CanWire;
    lua["ExpectColor"] = ColorSeconds;
    auto result = lua.safe_script(R"(
        local s = Pawn:GetHunterHUDState()
        assert(s and not s.Hammer)
        assert(s.CanWire == ExpectWire and s.ColorDuration == 75)
        assert(math.abs(s.ColorSeconds - ExpectColor) < 0.001)
    )", sol::script_pass_on_error);
    if (!result.valid()) {
        sol::error error = result;
        std::printf("[GAS] Lua HUD FAIL %s\n", error.what());
    }
    return result.valid();
}

bool FLuaRuntimeAccess::Run() {
    using FActorRef = FLuaRuntime::FActorRef;
#define LUA_CHECK(x) do { if (!(x)) { std::printf("[GAS] Lua FAIL line %d\n", __LINE__); return false; } } while (false)
    FWorldContext context(EWorldType::PIE);
    auto* world = context.GetWorld();
    auto spawn = [&]() -> AActor* {
        auto* actor = world->SpawnActor(AActor::StaticClass());
        if (!actor || !actor->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>())) return nullptr;
        return UAbilitySystemComponent::Find(actor)->InitAttributeSet<UCharacterBaseAttributeSet>() ? actor : nullptr;
    };
    auto* owner = spawn();
    auto* target = spawn();
    auto* hunter = world->SpawnActor(AActor::StaticClass());
    LUA_CHECK(hunter && hunter->AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>()));
    LUA_CHECK(UAbilitySystemComponent::Find(hunter)->InitAttributeSet<UHunterAttributeSet>());
    auto component = CoreUObject::NewObject<ULuaScriptComponent>();
    auto* script = component.get();
    LUA_CHECK(owner && target && owner->AddComponent(std::move(component)) && world->BeginPlay());
    FLuaRuntime runtime(*world);
    auto lua = runtime.mLuaVM.GetState();
    lua["Owner"] = FActorRef{CoreUObject::MakeObjectRef(owner)};
    lua["Target"] = FActorRef{CoreUObject::MakeObjectRef(target)};
    lua["Hunter"] = FActorRef{CoreUObject::MakeObjectRef(hunter)};
    const std::filesystem::path path = "Templates/ThirdPerson/Content/Scripts/MonsterCombat.lua";
    auto* instance = runtime.Start(*script, path);
    LUA_CHECK(instance && instance->mRunning);
    runtime.Tick(*instance, 0.01f);
    LUA_CHECK(instance->mRunning);
    auto run = [&](const char* code) {
        FLuaInstanceScope scope(instance);
        auto result = lua.safe_script(code, sol::script_pass_on_error);
        if (!result.valid()) {
            sol::error error = result;
            std::printf("[GAS] Lua FAIL %s\n", error.what());
        }
        return result.valid();
    };
    LUA_CHECK(run(R"(
        a = Owner:GetAbilitySystem()
        b = Target:GetAbilitySystem()
        hp = "UCharacterBaseAttributeSet.Health"
        assert(a:HasTag("Character.Monster") and a:GetBase(hp)==1000)
        assert(Hunter:GetAbilitySystem():GetCurrent("UHunterAttributeSet.Stamina")==100)
        local hunter = Hunter:GetAbilitySystem()
        local level = "UHunterAttributeSet.SpiritLevel"
        local stamina = "UHunterAttributeSet.Stamina"
        local hammer = "Equipment.Weapon.Hammer"
        local lastLevel, hammerCount = hunter:GetCurrent(level), hunter:GetTagCount(hammer)
        local lastStamina = hunter:GetCurrent(stamina)
        assert(hunter:HasAttribute(hp) and hunter:GetCurrent("UHunterAttributeSet.MaxStamina") == 100)
        local gauge = hunter:OnAttributeChanged(level, function(_, value) lastLevel = value end)
        local loadout = hunter:OnTagChanged(hammer, function(count) hammerCount = count end)
        local endurance = hunter:OnAttributeChanged(stamina, function(_, value) lastStamina = value end)
        assert(hunter:ApplyEffectToSelf("GE_HunterSpirit", {
            ["Data.Hunter.Spirit"]=0, ["Data.Hunter.SpiritLevel"]=2
        }))
        assert(lastLevel == 2)
        assert(hunter:ApplyEffectToSelf("GE_HunterEvadeCost"))
        assert(lastStamina == 70)
        hunter:AddLooseTag(hammer)
        assert(hammerCount == 1)
        hunter:RemoveLooseTag(hammer)
        assert(hammerCount == 0)
        gauge:Disconnect()
        loadout:Disconnect()
        endurance:Disconnect()
        assert(not pcall(function() a:HasTag("Missing.Tag") end))
        assert(not pcall(function() a:GiveAbility("GE_CharacterBase_Init") end))
        assert(not pcall(function() a:ApplyEffectToSelf("NoSuchClass") end))
        assert(not pcall(function() a:GetBase("Missing.Health") end))
        local melee = "Demo.Ability.Attack.Melee"
        assert(a:TryActivateAbilityByTag(melee)=="NotGranted")
        local h = a:GiveAbility("GA_Demo_MeleeSlash")
        assert(not a:IsAbilityActive(melee))
        local ok, cd = a:ApplyEffectToSelf("GE_Demo_SlashCooldown")
        assert(ok and cd and a:TryActivateAbilityByTag(melee)=="OnCooldown")
        a:CancelAbilitiesWithTag(melee)
        assert(a:RemoveEffect(cd) and a:RemoveAbility(h))
        calls = 0
        local sub
        sub = a:OnTagChanged("Character.Boss",function(count)
            calls = calls + count
            sub:Disconnect()
            a:RemoveLooseTag("Character.Boss")
        end)
        assert(sub:IsConnected())
        a:AddLooseTag("Character.Boss")
        assert(not sub:IsConnected())
        assert(calls==1 and a:GetTagCount("Character.Boss")==0)
        assert(not b:ApplyEffectToSelf("GE_CharacterBase_Init"))
        local ok, instant = b:ApplyEffectToSelf("GE_CharacterBase_Init",{["Data.MaxHealth"]=30})
        assert(ok and instant==nil)
        changes, deaths = 0, 0
        b:OnAttributeChanged(hp,function(old,new) changes = changes + old-new end)
        b:OnGameplayEvent("Event.Death",function(p)
            assert(p.Instigator.UUID==Owner.UUID and p.Target.UUID==Target.UUID)
            assert(p.EventMagnitude==40 and b:HasTag("State.Dead"))
            deaths=deaths+1
            a:ApplyEffectToSelf("GE_CharacterBase_DecreaseHealth",{["Data.Damage"]=5})
        end)
        assert(a:ApplyEffectToTarget(Target,"GE_CharacterBase_DecreaseHealth",{["Data.Damage"]=40}))
        assert(changes==30 and deaths==1 and a:GetCurrent(hp)==995)
        function watch()
            a:OnTagChanged("Character.Player",function() calls=calls+1 end)
        end
        watch()
    )"));
    LUA_CHECK(instance->mRunning);
    std::puts("[GAS] Lua API PASS derived attributes, tags, abilities, effects, event payload, reentry");
    {
        // HUD key glyphs follow the last meaningful device. Mouse motion and an idle pad do not switch it.
        Core::FInput input;
        input.SetFocused(true);
        input.SetGameInputEnabled(true);
        auto expect = [&](const char* device, const char* pad) {
            runtime.SetFrameInput(input);
            lua["ExpectDevice"] = device;
            lua["ExpectPad"] = pad;
            return run("assert(Input.GetLastDevice()==ExpectDevice and Input.GetPadType()==ExpectPad)");
        };
        auto pad = [&](bool connected, unsigned buttons, FVector2 move, FVector2 look, bool playStation = false) {
            input.BeginFrame();
            input.Pad = {};
            input.Pad.Connected = connected;
            input.Pad.Buttons = buttons;
            input.Pad.Move = move;
            input.Pad.Look = look;
            input.Pad.PlayStation = playStation;
            input.CommitPad();
        };
        using P = Core::FInput::FPad;
        LUA_CHECK(expect("KeyboardMouse", "None"));
        pad(true, 0, {.3f, 0.f}, {});
        LUA_CHECK(expect("KeyboardMouse", "Xbox"));
        pad(true, P::South, {}, {});
        LUA_CHECK(expect("Gamepad", "Xbox"));
        pad(true, 0, {}, {});
        input.SetMousePosition({10.f, 10.f}, true);
        input.SetKey(Core::EKey::GamepadA, true);
        LUA_CHECK(expect("Gamepad", "Xbox"));
        input.SetKey(Core::EKey::MouseLeft, true);
        LUA_CHECK(expect("KeyboardMouse", "Xbox"));
        pad(true, 0, {}, {0.f, .8f}, true);
        LUA_CHECK(expect("Gamepad", "PlayStation"));
        pad(true, 0, {}, {});
        input.SetKey(Core::EKey::W, true);
        LUA_CHECK(expect("KeyboardMouse", "Xbox"));
        pad(true, 0, {}, {});
        input.CommitPad(true);
        LUA_CHECK(expect("Gamepad", "Xbox"));
        pad(false, 0, {}, {});
        LUA_CHECK(expect("KeyboardMouse", "None"));
        std::puts("[GAS] Lua input device PASS key, mouse button, pad button, stick .5, d-pad, idle pad, disconnect");
    }
    runtime.Reload(path, runtime.mSources.at(path));
    runtime.Tick(*instance, 0.01f);
    LUA_CHECK(instance->mRunning && run(R"(
        a:AddLooseTag("Character.Player")
        assert(calls==1 and a:GetCurrent(hp)==995)
        watch()
        b:OnTagChanged("State.Dead",function() calls=calls+1 end)
    )"));
    LUA_CHECK(world->DestroyActor(CoreUObject::MakeObjectRef(target)));
    LUA_CHECK(run("assert(not pcall(function() b:GetCurrent(hp) end) and calls==1)"));
    runtime.Stop(*script, *instance);
    instance = nullptr;
    LUA_CHECK(run("a:RemoveLooseTag('Character.Player'); assert(calls==1)"));
    instance = runtime.Start(*script, path);
    LUA_CHECK(run(R"(
        a:OnTagChanged("Character.Player",function() error("expected callback failure") end)
        watch()
        a:AddLooseTag("Character.Player")
        assert(calls==1)
    )"));
    LUA_CHECK(!instance->mRunning);
    runtime.Stop(*script, *instance);
    instance = nullptr;
    world->EndPlay();
    LUA_CHECK(run("assert(not pcall(function() a:HasTag('State.Dead') end))"));
    std::puts("[GAS] Lua lifetime PASS disconnect, reload, destroy, stop, callback error, EndPlay");
    return true;
#undef LUA_CHECK
}
}
#endif
