#pragma once

#include "Core/FRevision.h"
#include "Core/GuidHash.h"
#include "Core/Types.h"

namespace Renderer {

    struct FLandscapeTileLod {
        float mInteriorLod{};

        Index_t GetMeshLod() const {
            // 실수 LOD는 0 이상이므로 정수 변환으로 메시 인덱스를 구합니다.
            return static_cast<Index_t>(mInteriorLod);
        }
    };

    struct FLandscapeViewLods {
        Core::TMap<Core::FGuid, FLandscapeTileLod, Core::FGuidHash> mByComponent{};
        Core::FRevision mShadowRevision{};

        const FLandscapeTileLod* Find(const Core::FGuid& ComponentId) const {
            const auto Entry{mByComponent.find(ComponentId)};
            return Entry != mByComponent.end() ? &Entry->second : nullptr;
        }
    };

}
