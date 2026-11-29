#include "Engine/Subsystem/FSubsystemCollection.h"
#include "Core/Base/ErrorHandler.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"

#include <algorithm>

namespace Engine {

    FSubsystemCollection::~FSubsystemCollection() {
        Deinitialize();
    }

    void FSubsystemCollection::Initialize(CoreUObject::UObject& Owner, const CoreUObject::UClass* BaseClass) {
        if (mInitialized || mDeinitializing) {
            return;
        }

        mInitialized = true;

        for (const CoreUObject::UClass* Class : CoreUObject::FReflectionRegistry::GetDerivedClasses(BaseClass)) {
            if (!Class->CanCreate()) {
                continue;
            }

            auto Object{Class->CreateInstance()};
            auto* Subsystem{CoreUObject::Cast<Engine::USubsystem>(Object.get())};

            if (Subsystem == nullptr || !Subsystem->SetOuter(&Owner)) {
                Core::ErrorHandler::Fatal("Subsystem", "Subsystem creation failed: " + Class->GetName());
            }

            mSubsystems.push_back(std::unique_ptr<Engine::USubsystem>{static_cast<Engine::USubsystem*>(Object.release())});
        }

        for (const auto& Subsystem : mSubsystems) {
            Subsystem->Initialize();
        }
    }

    void FSubsystemCollection::Deinitialize() {
        if (!mInitialized || mDeinitializing) {
            return;
        }

        mDeinitializing = true;

        while (!mSubsystems.empty()) {
            mSubsystems.back()->Deinitialize();
            mSubsystems.pop_back();
        }

        mDeinitializing = false;
        mInitialized = false;
    }

    Engine::USubsystem* FSubsystemCollection::Find(const CoreUObject::UClass* Class) const {
        const auto Found{std::ranges::find_if(mSubsystems, [Class](const auto& Subsystem) {
            return Subsystem->GetClass() == Class;
        })};

        return Found != mSubsystems.end() ? Found->get() : nullptr;
    }

}
