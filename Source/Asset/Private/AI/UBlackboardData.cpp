#include "Asset/AI/UBlackboardData.h"

#include <algorithm>

namespace Asset {

    bool UBlackboardData::AddBoolKey(const Core::FName& Key) {
        if (Key.IsNone() || HasBoolKey(Key) || HasVectorKey(Key)) {
            return false;
        }

        mBoolKeys.push_back(Key);
        return true;
    }

    bool UBlackboardData::HasBoolKey(const Core::FName& Key) const {
        return std::find(mBoolKeys.begin(), mBoolKeys.end(), Key) != mBoolKeys.end();
    }

    bool UBlackboardData::AddVectorKey(const Core::FName& Key) {
        if (Key.IsNone() || HasBoolKey(Key) || HasVectorKey(Key)) {
            return false;
        }

        mVectorKeys.push_back(Key);
        return true;
    }

    bool UBlackboardData::HasVectorKey(const Core::FName& Key) const {
        return std::find(mVectorKeys.begin(), mVectorKeys.end(), Key) != mVectorKeys.end();
    }

}
