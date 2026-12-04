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
        /** @brief 자동 구동 시 Lua 시작 요청, 외부 구동 시 첫 TickFromDriver 호출까지 시작 보류 */
        void BeginPlay() override;
        /**
         * @brief 자동 구동 인스턴스에 월드 틱 전달. 외부 구동은 TickFromDriver에서만 진행
         * @param[in] DeltaTime 월드가 전달한 이번 프레임의 경과 시간(초)
         */
        void Tick(float DeltaTime) override;
        /** @brief 구동 방식과 관계없이 아직 연결된 인스턴스의 종료 요청 */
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

        /** @brief 외부 호출자가 스크립트의 시작과 틱 전달 시점을 결정하는지 조회 */
        bool IsExternallyDriven() const { return mExternallyDriven; }
        /**
         * @brief 플레이 시작 전에 월드 틱과 외부 구동 중 하나를 선택
         * @param[in] ExternallyDriven true이면 구동자가 TickFromDriver로 경과 시간 전달
         * @return 설정 반영 시 true. 플레이 시작 후 모드 변경 요청 시 false
         */
        bool SetExternallyDriven(bool ExternallyDriven);
        /**
         * @brief 첫 호출에서 인스턴스 시작을 요청하고, 이후 호출에서는 같은 인스턴스로 틱 전달
         * @param[in] DeltaTime 구동자가 계산한 이번 실행의 경과 시간(초). 호출당 한 번 전달
         * @return 월드 런타임에 틱을 전달하면 true. 외부 구동이 꺼져 있거나 플레이 시작 전이거나 인스턴스 확보 실패 시 false
         * @note true는 틱 전달 여부를 나타내며 Lua 콜백의 실행 상태와 오류 처리는 런타임 소관
         */
        bool TickFromDriver(float DeltaTime);
        /** @brief 연결된 인스턴스의 종료 요청. 외부 구동 재개 시 새 인스턴스로 시작 */
        void StopScript();

    private:
        friend class FLuaRuntime; ///< 월드 런타임이 컴포넌트의 스크립트 실행 연결을 관리할 수 있게 합니다.

    private:
        void StartScript();

        UPROPERTY(Edit, Serialize, Category = "Script", Getter = GetScriptPath, Setter = SetScriptPath)
        Core::FString mScriptPath{}; ///< 직렬화하는 Lua 스크립트의 콘텐츠 상대 경로입니다.

        UPROPERTY(Edit, Serialize, Category = "Script", Getter = IsEnabled, Setter = SetEnabled)
        bool mEnabled{true}; ///< 플레이 시작 시 Lua 스크립트를 실행할지 나타냅니다.

        UPROPERTY(Edit, Serialize, Category = "Script", Getter = IsExternallyDriven, Setter = SetExternallyDriven)
        bool mExternallyDriven{}; ///< 자동 BeginPlay·Tick을 보류하고 외부 호출을 기다리는 구동 설정

        Engine::FLuaScriptInstance* mRuntimeInstance{}; ///< 월드 런타임에서 구동하는 스크립트 인스턴스의 비소유 주소입니다.
    };

}
