/**
 * @file
 * @brief 액터에 Lua 소스와 실행 상태를 연결하는 컴포넌트를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Component/UActorComponent.h"
#include <filesystem>
#include "ULuaScriptComponent.generated.h"

namespace Engine {

    class FLuaRuntime;
    class FLuaScriptInstance;

    /** @brief 액터의 플레이 수명에 맞춰 월드 Lua 런타임에서 스크립트 인스턴스를 시작하고 종료합니다. */
    UCLASS()
    class ULuaScriptComponent final : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /** @brief 스크립트를 지정하지 않은 활성 컴포넌트를 기본 상태로 생성합니다. */
        ULuaScriptComponent();
        /** @brief Lua 스크립트 컴포넌트의 설정 상태를 소멸시킵니다. */
        ~ULuaScriptComponent() override;

    public:
        /** @brief 활성화된 Lua 경로를 해석하고 월드 런타임의 스크립트 인스턴스를 시작합니다. */
        void BeginPlay() override;
        /**
         * @brief 플레이 중에 스크립트 인스턴스의 틱을 진행합니다.
         * @param[in] DeltaTime Lua 런타임에 전달하는 프레임 경과 시간입니다.
         */
        void Tick(float DeltaTime) override;
        /** @brief 로컬 인스턴스 연결을 지운 뒤 월드 Lua 런타임에 종료를 요청합니다. */
        void EndPlay() override;

        /**
         * @brief 저장할 Lua 파일의 콘텐츠 상대 경로를 조회합니다.
         * @return 컴포넌트가 저장하는 UTF-8 경로의 참조입니다.
         */
        const Core::FString& GetScriptPath() const;
        /**
         * @brief 플레이 시작 전에 정규화된 Lua 소스 경로를 설정합니다.
         * @param[in] Path 콘텐츠 기준의 상대 .lua 경로입니다. 비우면 스크립트 할당을 해제합니다.
         * @return 경로를 수락했으면 true입니다. 절대 경로나 콘텐츠 밖을 가리키는 경로는 거부합니다.
         */
        bool SetScriptPath(const Core::FString& Path);
        /**
         * @brief 월드의 에셋 관리자를 사용해 저장된 Lua 경로를 해석합니다.
         * @return 파일시스템 경로입니다. 경로를 해석할 수 없으면 빈 경로입니다.
         */
        std::filesystem::path ResolveScriptPath() const;

        /**
         * @brief 스크립트가 플레이 시작 시 로드되도록 설정했는지 조회합니다.
         * @return 스크립트 실행이 활성화되어 있으면 true입니다.
         */
        bool IsEnabled() const;
        /**
         * @brief 플레이를 시작하기 전에 스크립트 실행 여부를 지정합니다.
         * @param[in] Enabled 플레이를 시작할 때 스크립트를 실행할지 지정합니다.
         * @return 설정을 수락했으면 true입니다. 이미 플레이를 시작했으면 false입니다.
         */
        bool SetEnabled(bool Enabled);

    private:
        friend class FLuaRuntime; ///< 월드 런타임이 컴포넌트의 스크립트 실행 연결을 관리할 수 있게 합니다.

    private:
        UPROPERTY(Edit, Serialize, Category = "Script", Getter = GetScriptPath, Setter = SetScriptPath)
        Core::FString mScriptPath{}; ///< 직렬화하는 Lua 스크립트의 콘텐츠 상대 경로입니다.

        UPROPERTY(Edit, Serialize, Category = "Script", Getter = IsEnabled, Setter = SetEnabled)
        bool mEnabled{true}; ///< 플레이 시작 시 Lua 스크립트를 실행할지 나타냅니다.

        Engine::FLuaScriptInstance* mRuntimeInstance{}; ///< 월드 런타임에서 구동하는 스크립트 인스턴스의 비소유 주소입니다.
    };

}
