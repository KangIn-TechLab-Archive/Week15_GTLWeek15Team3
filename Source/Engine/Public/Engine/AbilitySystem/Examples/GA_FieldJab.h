#pragma once

#include "Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h"
#include "GA_FieldJab.generated.h"

namespace Engine {
    // 정식 무기 연결 전 필드에서 망령의 피격·사망과 포탈 해금을 플레이로 확인하기 위한 단일 대상 기본 공격
    // F 입력 태그와 공격 수명 주기는 데모 베기에서 상속. 이 클래스의 책임은 잽 클립 선택, 비용 정책, 한 대상에 대한 타격 판정
    UCLASS()
    class GA_FieldJab : public GA_Demo_MeleeSlash {
        GENERATED_BODY()
    public:
        GA_FieldJab();

    protected:
        void ApplyMeleeHit() override;
    };
}
