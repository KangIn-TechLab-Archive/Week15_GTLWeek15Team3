/**
 * @file
 * @brief 씬 편집기의 액터 변환 메뉴를 그리는 함수를 선언합니다.
 * @ingroup Editor
 */

#pragma once

namespace Editor {
    class FEditorContext;
}

/** @brief 선택 액터의 변환 잠금 메뉴를 여러 에디터 패널에서 공유합니다. */
namespace Editor::ActorTransformMenu {

    /**
     * @brief 현재 선택의 변환 잠금 상태를 표시하고 메뉴를 누르면 잠금 상태를 전환합니다.
     * @param[in,out] Context 선택과 장면 편집 권한을 제공하는 컨텍스트입니다.
     */
    void Draw(Editor::FEditorContext& Context);

}
