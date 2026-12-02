#pragma once

#include "Core/Math/FVector2.h"

#include <optional>
#include <span>

namespace Engine {
    class FLandscapeBrush;
    class FLandscapeHeightEdit;

    class FLandscapeSculptTool {
    protected:
        explicit FLandscapeSculptTool(float Strength);

    public:
        virtual ~FLandscapeSculptTool() = default;

    public:
        float GetStrength() const;
        void SetStrength(float Strength);

        virtual void BeginStroke(float Height);
        virtual void EndStroke();
        virtual bool SupportsInversion() const;
        virtual void Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool Lower) const = 0;

    private:
        float mStrength{};
    };

    class FLandscapeRaiseLowerTool final : public Engine::FLandscapeSculptTool {
    public:
        FLandscapeRaiseLowerTool();

    public:
        bool SupportsInversion() const override;
        void Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool Lower) const override;
    };

    class FLandscapeSmoothTool final : public Engine::FLandscapeSculptTool {
    public:
        FLandscapeSmoothTool();

    public:
        void Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool Lower) const override;
    };

    class FLandscapeFlattenTool final : public Engine::FLandscapeSculptTool {
    public:
        FLandscapeFlattenTool();

    public:
        void BeginStroke(float Height) override;
        void EndStroke() override;
        void Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool Lower) const override;

    private:
        std::optional<float> mTargetHeight{};
    };
}
