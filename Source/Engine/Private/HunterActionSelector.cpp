#include "Engine/HunterInput.h"
#include "AbilitySystem/HunterMoveRules.h"
#include <cmath>

namespace Engine {
using namespace HunterRules;
using A = ECombatAction;

int FHunterActionSelector::Evade(bool Hammer, float YawDegrees, FVector Direction) {
    const float Yaw = YawDegrees * .0174532925f;
    const float X = Direction.x*std::cos(Yaw) + Direction.y*std::sin(Yaw);
    const float Y = Direction.y*std::cos(Yaw) - Direction.x*std::sin(Yaw);
    return (Hammer?Bank:0)+(std::abs(X)>=std::abs(Y) ? (X>=0 ? 10:13) : (Y>0 ? 12:11));
}

int FHunterActionSelector::SwordCombo(int M,A Button) {
    if (M==151 || M==152) return Button==A::Primary ? 154 : 0;
    const bool Basic=M>=101 && M<=105;
    const bool Spirit=M>=106 && M<=109;
    if (!Basic && !Spirit && M!=154) return 0;
    if (Button==A::Special) return 151;
    if (Button==A::Weapon) {
        if (M==103 || M==154) return 107;
        if (Basic) return 106;
        if (M>=106 && M<=108) return M+1;
    }
    if (Button==A::Fade && M!=103 && M!=109) return 103;
    if (Button==A::Secondary && (M==101 || M==102 || M==105)) return 104;
    if (Button==A::Primary) {
        if (M==101 || M==105) return 102;
        if (M==102) return 104;
        if (M==104) return 105;
    }
    return 0;
}

int FHunterActionSelector::Resolve(const FHunterSelection& C,A Button) {
    if (C.Hammer) return HammerNext(C,Button);
    if (C.Move == 152) return Button == A::Primary ? 154 : Button == A::Weapon ? 155 : 0;
    const auto* Info = Attack(C.Move);
    switch (Button) {
    case A::Counter: return Info && C.Move != 147 && C.Move != 109 ? 147 : 0;
    case A::Special: return Info ? 151 : 0;
    case A::Secondary: return 104;
    case A::Kick: return 128;
    case A::Fade: return 103;
    case A::Primary:
        if (C.Move == 101 || C.Move == 105) return 102;
        if (C.Move == 102) return 104;
        if (C.Move == 104) return 105;
        return 101;
    case A::Weapon:
        if (C.Move==128) return 136;
        if (C.Move == 147 && C.Countered && C.Landed) return 109; // Roundslash loadout
        if (C.Move == 155 && C.Countered) return 108;
        if (C.Move >= 106 && C.Move <= 108) return C.Move+1;
        return 106;
    default: return 0;
    }
}
int FHunterActionSelector::HammerNext(const FHunterSelection& C,A Button) {
    if (Button==A::Weapon) return Charging;
    if (Button==A::Secondary)
        return C.Landed && C.Move>=1134 && C.Move<1140 ? C.Move+2 : 1134;
    if (Button!=A::Primary) return 0;
    if (C.Move==1110 || C.Move==1111) return C.Turns<1?1113:C.Turns<3?1114:1115;
    if (C.Move==1106) return 1107;
    if (C.Move==1104) return 1105;
    return C.NextBasic;
}

}
