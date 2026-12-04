#include "Asset/AI/UBlackboardData.h"

#include <algorithm>

namespace Asset {

    bool UBlackboardData::AddBoolKey(const Core::FName& Key) {
        if (Key.IsNone() || HasBoolKey(Key)) {
            return false;
        }

        mBoolKeys.push_back(Key);
        return true;
    }

    bool UBlackboardData::HasBoolKey(const Core::FName& Key) const {
        return std::find(mBoolKeys.begin(), mBoolKeys.end(), Key) != mBoolKeys.end();
    }

}
