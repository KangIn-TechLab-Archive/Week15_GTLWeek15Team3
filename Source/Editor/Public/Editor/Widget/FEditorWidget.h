/**
 * @file
 * @brief 공용 편집기 위젯의 그리기, 가시성과 입력 처리 기반을 선언합니다.
 * @ingroup Editor
 */

#pragma once
#include "Core/Types.h"
#include "Core/Math/FVector2.h"

#include <functional>
#include <memory>

namespace Editor {
    class FEditorPanel;

    /** @brief 에디터 위젯의 ID, 배치 크기, 가시성과 활성화를 관리하는 그리기 기반입니다. */
    class FEditorWidget {
        friend class Editor::FEditorPanel; ///< 패널이 자식 위젯의 부모 연결을 관리할 수 있게 합니다.

    public:
        /**
         * @brief 지정한 ID를 가진 위젯을 초기화합니다.
         * @param[in] Id 동일한 ImGui 범위에서 위젯을 구분할 이름입니다.
         */
        explicit FEditorWidget(Core::FString Id);
        /** @brief 수명 토큰을 만료시키고 부모 패널의 자식 목록에서 자신을 제거합니다. */
        virtual ~FEditorWidget();
        FEditorWidget(const Editor::FEditorWidget&) = delete; ///< 연결된 위젯 인스턴스의 복사 생성을 금지합니다.
        Editor::FEditorWidget& operator=(const Editor::FEditorWidget&) = delete; ///< 연결된 위젯 인스턴스의 복사 대입을 금지합니다.

    public:
        /**
         * @brief 보이는 위젯에 활성 상태와 툴팁을 적용하고 콘텐츠를 그립니다.
         * @param[in] DeltaTime 호출자가 전달하는 프레임 경과 시간입니다.
         */
        void Draw(float DeltaTime);
        /**
         * @brief 이번 호출에서만 지정한 배치 크기를 사용해 위젯을 그립니다.
         * @param[in] DeltaTime 호출자가 전달하는 프레임 경과 시간입니다.
         * @param[in] Size 레이아웃에서 할당한 가로·세로 크기입니다.
         */
        void Draw(float DeltaTime, const FVector2& Size);
        /**
         * @brief 현재 위젯과 표시 설정으로 원하는 배치 크기를 계산합니다.
         * @return 원하는 가로·세로 크기입니다. 기본 구현은 0을 반환합니다.
         */
        virtual FVector2 ComputeDesiredSize() const;
        /**
         * @brief 위젯이 컨테이너의 콘텐츠 영역을 사용하는지 확인합니다.
         * @return 콘텐츠 영역을 사용하는 위젯이면 true입니다. 기본 구현은 false입니다.
         */
        virtual bool UsesContentRegion() const;
        /**
         * @brief 현재 그리기 호출에 레이아웃이 부여한 크기를 조회합니다.
         * @return 위젯에 저장된 가로·세로 크기의 참조입니다.
         */
        const FVector2& GetAllocatedSize() const;
        /**
         * @brief 현재 그리기 호출에서 배치 크기를 전달받았는지 확인합니다.
         * @return 크기가 명시된 Draw 호출 중이면 true입니다.
         */
        bool HasAllocatedSize() const;

        /**
         * @brief 위젯을 구분하는 그리기 ID를 조회합니다.
         * @return 위젯이 보관하는 이름의 참조입니다.
         */
        const Core::FString& GetId() const;
        /**
         * @brief 위젯이 연결된 부모 패널을 조회합니다.
         * @return 부모 패널의 비소유 주소입니다. 연결된 패널이 없으면 nullptr입니다.
         */
        Editor::FEditorPanel* GetParent() const;
        /**
         * @brief 위젯이 그리기 대상인지 확인합니다.
         * @return 위젯의 가시성이 켜져 있으면 true입니다.
         */
        bool IsVisible() const;
        /**
         * @brief 위젯의 가시성을 바꾸고 숨김으로 전환한 경우 알림을 보냅니다.
         * @param[in] Visible 이후 그리기에 위젯을 포함할지 지정합니다.
         */
        void SetVisible(bool Visible);
        /**
         * @brief 위젯 플래그와 선택적인 콜백으로 입력 활성 상태를 계산합니다.
         * @return 활성 플래그가 켜져 있고 연결된 콜백이 허용하면 true입니다.
         */
        bool IsEnabled() const;
        /**
         * @brief 함수 속성 검사에 앞서 적용하는 위젯의 활성 플래그를 설정합니다.
         * @param[in] Enabled 입력을 허용할지 지정합니다.
         */
        void SetEnabled(bool Enabled);
        /**
         * @brief 그리기 시점에 입력 활성 상태를 계산할 함수를 교체합니다.
         * @param[in] Attribute 활성 여부를 반환하는 함수입니다. 빈 함수는 조건을 해제합니다.
         */
        void SetEnabledAttribute(std::function<bool()> Attribute);
        /**
         * @brief 포인터가 위젯 위에 있을 때 표시할 설명을 바꿉니다.
         * @param[in] ToolTip 표시할 설명입니다. 비워 두면 툴팁을 표시하지 않습니다.
         */
        void SetToolTip(Core::FString ToolTip);

        /**
         * @brief 아직 연결되지 않은 위젯을 컨테이너 식별자에 등록합니다.
         * @param[in] Owner 위젯을 부착할 컨테이너의 비소유 식별 주소입니다.
         * @return 입력 주소가 유효하고 새 연결을 기록했으면 true입니다.
         */
        bool AttachTo(const void* Owner);
        /**
         * @brief 현재 연결된 컨테이너가 요청한 경우 연결을 해제합니다.
         * @param[in] Owner 연결을 해제할 컨테이너의 식별 주소입니다.
         */
        void DetachFrom(const void* Owner);
        /**
         * @brief 위젯에 컨테이너 연결이 있는지 확인합니다.
         * @return 연결된 컨테이너 식별 주소를 보관하고 있으면 true입니다.
         */
        bool IsAttached() const;
        /**
         * @brief 위젯이 그리기 콜백 도중 파괴됐는지 검사할 토큰을 얻습니다.
         * @return 위젯에 연결된 별도 수명 토큰의 약한 참조입니다.
         */
        std::weak_ptr<void> GetLifetime();
        /** @brief 부모 또는 가시성 변경으로 숨겨졌음을 위젯 구현에 알립니다. */
        void NotifyHidden();

    private:
        /**
         * @brief 파생 위젯의 실제 콘텐츠를 그리는 진입점입니다.
         * @param[in] DeltaTime 프레임 경과 시간입니다.
         */
        virtual void DrawContent(float DeltaTime) = 0;
        /** @brief ImGui 활성화와 ID 범위를 닫은 뒤, 편집 결과를 반영하도록 호출합니다. */
        virtual void AfterDraw();
        /** @brief 위젯이 숨겨졌을 때 상호작용 상태를 정리하는 확장 지점입니다. */
        virtual void OnHidden();

    private:
        Core::FString mId{}; ///< 그리기 범위에서 위젯을 구분하는 이름입니다.
        Editor::FEditorPanel* mParent{}; ///< 위젯을 포함하는 부모 패널의 비소유 주소입니다.
        const void* mOwner{}; ///< 위젯 부착을 추적하는 컨테이너 식별 주소입니다.
        std::shared_ptr<void> mLifetime{}; ///< 위젯 소멸을 외부에서 관찰하는 수명 토큰입니다.
        std::function<bool()> mEnabledAttribute{}; ///< 프레임마다 확인할 입력 활성화 조건입니다.
        Core::FString mToolTip{}; ///< 포인터가 위젯 위에 있을 때 표시할 설명입니다.
        FVector2 mAllocatedSize{}; ///< 크기를 명시한 현재 그리기 호출의 배치 크기입니다.
        bool mHasAllocatedSize{}; ///< 현재 그리기 호출에 명시적 크기가 전달됐는지 나타냅니다.
        bool mVisible{true}; ///< 위젯을 그릴지 지정합니다.
        bool mEnabled{true}; ///< 동적 활성 조건을 평가하기 전에 적용하는 기본 활성 상태입니다.
    };
}
