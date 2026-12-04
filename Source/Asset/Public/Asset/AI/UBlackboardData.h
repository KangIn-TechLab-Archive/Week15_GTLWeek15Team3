#pragma once

#include "Core/FName.h"
#include "Core/Types.h"
#include "CoreUObject/UObject.h"
#include "UBlackboardData.generated.h"

namespace Asset {

    /** @brief 여러 Blackboard 인스턴스가 공유하는 키 정의입니다. */
    UCLASS()
    class UBlackboardData : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        /** @brief 비어 있거나 이미 등록된 이름이면 false를 반환합니다. */
        bool AddBoolKey(const Core::FName& Key);
        bool HasBoolKey(const Core::FName& Key) const;
        const Core::TArray<Core::FName>& GetBoolKeys() const { return mBoolKeys; }
        bool AddVectorKey(const Core::FName& Key);
        bool HasVectorKey(const Core::FName& Key) const;
        const Core::TArray<Core::FName>& GetVectorKeys() const { return mVectorKeys; }

    private:
        Core::TArray<Core::FName> mBoolKeys{};
        Core::TArray<Core::FName> mVectorKeys{};
    };

}
