#pragma once
#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "Engine/AbilitySystem/GA_Yado.h"
#include <algorithm>
#include <cmath>

namespace Engine::HunterRules {
    bool CanTarget(AActor& Actor);
    const CoreUObject::UClass* SkillFor(int Motion);
    extern FNativeGameplayTag Yado;
    extern FNativeGameplayTag Busy;
    extern FNativeGameplayTag Graji;
    extern FNativeGameplayTag SpiritRegen;
    extern FNativeGameplayTag ParryOpen;
    extern FNativeGameplayTag Empowered;
    extern FNativeGameplayTag EvadeOpen;
    extern FNativeGameplayTag HeadStrike;
    extern FNativeGameplayTag Buildup;
    extern FNativeGameplayTag StunEligible;
    extern FNativeGameplayTag WireCooldown;
    extern FNativeGameplayTag WireSuperArmor;
    extern FNativeGameplayTag GrajiSuperArmor;
    using A = ECombatAction;
    // Offset keeps plw_Hammer_100_NNN distinct from plw_LongSword_100_NNN.
    inline constexpr int Bank=1000, Charging=1116;
    inline constexpr float Entry[]{1.40f, 1.25f, 1.05f, .80f};
    inline constexpr float BufferSeconds = .35f, LevelSeconds = 75.f;
    inline constexpr float WireCooldownSeconds = 12.f;
    inline constexpr float ForesightFrames = 34, IaiFrames = 22, EvadeFrames = 20;
    inline constexpr float Epsilon = .00001f;

    // Team tuning, in source frames at 60 Hz. Separate spans are separate strikes.
    struct FSpan { int Begin{}, End{}; float Damage{}; };
    struct FMove { int Id, Link, Recover; float Cost; FSpan Hits[3]; };
    // 해머 W 차징 방출(1106·1108·1109·1110과 이어지는 회전 1111·1112)은 기본값의 2배
    inline constexpr FMove Moves[]{
        {1101,68,95,0,{{34,65,18}}}, {1102,67,99,0,{{35,64,20}}},
        {1103,55,89,0,{{17,51,34}}}, {1104,50,78,0,{{16,46,16}}},
        {1105,43,70,0,{{12,41,18}}}, {1106,35,65,0,{{8,32,44}}},
        {1107,35,63,0,{{6,32,18}}}, {1108,42,79,0,{{11,38,64}}},
        {1109,91,130,0,{{11,32,24},{58,89,96}}},
        {1110,69,96,0,{{43,79,28}}}, {1111,5,32,0,{{2,31,24}}},
        {1112,62,100,0,{{10,47,30}}}, {1113,45,75,0,{{4,41,22}}},
        {1114,45,79,0,{{11,42,28}}}, {1115,55,85,0,{{15,52,45}}},
        {1134,89,116,0,{{59,87,18}}}, {1136,43,77,0,{{17,41,22}}},
        {1138,44,78,0,{{13,42,28}}}, {1140,129,160,0,{{15,34,12},{38,57,12},{89,123,50}}},
        {101,70,112,0,{{49,69,13}}}, {102,66,102,0,{{45,65,12}}},
        {103,48,86,0,{{23,44,12}}},
        {128,22,35,0,{{6,30,6}}},
        {104,33,78,0,{{14,32,8}}}, {105,32,78,0,{{12,31,10}}},
        {106,65,104,15,{{44,64,16}}}, {107,48,88,15,{{22,47,18}}},
        {108,101,145,15,{{11,26,7},{31,48,7},{77,100,13}}},
        {109,75,130,15,{{22,49,26}}},
        {147,86,132,0,{{62,85,18}}},
        {154,46,99,0,{{8,22,9},{29,45,13}}},
        {155,58,125,0,{{18,42,16}}}
    };
    inline const FMove* Attack(int Motion) {
        for (auto& Info : Moves) if (Info.Id == Motion) return &Info;
        return nullptr;
    }
    inline constexpr float AttackEndHold = .03f;
    inline bool HoldsEnd(int M) {
        // Kick/plunge and continuous spin are phases of a single skill.
        return M==138 || (Attack(M) && M!=128 && M!=1110 && M!=1111);
    }
    inline float Cost(int Motion) {
        auto* Info = Attack(Motion);
        return Info ? Info->Cost : 0.f;
    }
    // The first spirit slash of a chain (106, or 107 straight from 103/154) is free.
    inline float SpiritCost(int Motion, int From) {
        return Motion==106 || (Motion==107 && From!=106) ? 0.f : Cost(Motion);
    }
    inline bool Dodge(int Motion) { return Motion%Bank >= 10 && Motion%Bank <= 13; }
    // 해머 판정 박스: 머리 박스의 가장 긴 반지름으로 감싼 정육면체를 2배로 키워 모든 해머 공격에 같게 적용
    inline constexpr float HammerBoxScale = 2.f;
    inline FVector HammerBoxExtent(const FVector& Head) {
        const float Half = std::max({std::abs(Head.x), std::abs(Head.y), std::abs(Head.z)}) * HammerBoxScale;
        return {Half, Half, Half};
    }
    inline bool Counter(int Motion) { return Motion == 147 || Motion == 155; }
    // 실제 망치가 가장 낮게 내려오는 W 연출 프레임. 기존 타격 판정 구간과 독립
    inline int HammerGroundShockFrame(int Motion) {
        switch (Motion) {
        case 1106: return 25;
        case 1108: return 11;
        case 1109: return 74;
        case 1110: return 59;
        default: return 0;
        }
    }

    inline bool HammerChargeRelease(int Motion) {
        return HammerGroundShockFrame(Motion) != 0;
    }

}
