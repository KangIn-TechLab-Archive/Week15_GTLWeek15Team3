#pragma once

#include "Engine/Subsystem/USubsystem.h"

#include <concepts>
#include <memory>

namespace Engine {

    class FSubsystemCollection final {
    public:
        FSubsystemCollection() = default;
        ~FSubsystemCollection();

        FSubsystemCollection(const FSubsystemCollection&) = delete;
        FSubsystemCollection& operator=(const FSubsystemCollection&) = delete;

    public:
        void Initialize(CoreUObject::UObject& Owner, const CoreUObject::UClass* BaseClass);
        void Deinitialize();

        template <typename T>
            requires std::derived_from<T, Engine::USubsystem>
        T* Get() const;

    private:
        Engine::USubsystem* Find(const CoreUObject::UClass* Class) const;

    private:
        Core::TArray<std::unique_ptr<Engine::USubsystem>> mSubsystems{};
        bool mInitialized{};
        bool mDeinitializing{};
    };

    template <typename T>
        requires std::derived_from<T, Engine::USubsystem>
    T* FSubsystemCollection::Get() const {
        static_assert(std::same_as<typename T::ReflectionOwner, T>);

        return static_cast<T*>(Find(T::StaticClass()));
    }

}
