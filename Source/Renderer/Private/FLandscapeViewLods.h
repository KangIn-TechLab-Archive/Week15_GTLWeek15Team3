#pragma once

#include "Core/FRevision.h"
#include "Core/GuidHash.h"
#include "Core/Types.h"

namespace Renderer {

    struct FLandscapeTileLod {
        float mInteriorLod{};
        Uint32 mBaseQuads{};
        Uint32 mMaxLod{};
        Core::TStaticArray<float, 4> mEdgeLods{}; // -X, +X, -Y, +Y

        Index_t GetMeshLod() const {
            // 실수 LOD는 0 이상이므로 정수 변환으로 메시 인덱스를 구합니다.
            return static_cast<Index_t>(mInteriorLod);
        }

        // 정수 LOD가 같아도 내부나 에지의 모핑이 바뀌면 그림자 깊이가 달라집니다.
        bool operator==(const FLandscapeTileLod&) const = default;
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
