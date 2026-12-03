/**
 * @file
 * @brief Lua 소스를 검증하고 컴파일하는 진입점을 선언합니다.
 * @ingroup Script
 */

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

struct lua_State;

/** @brief Lua 소스 검증과 런타임 실행을 지원합니다. */
namespace Script {
    /** @brief 독립 Lua 상태를 재사용하여 에디터의 Lua 소스 문법을 확인합니다. */
    class FLuaCompiler {
    public:
        /** @brief 첫 문법 검사 전까지 Lua 상태가 없는 컴파일러를 생성합니다. */
        FLuaCompiler() = default;
        /** @brief 컴파일러가 생성한 Lua 상태를 닫습니다. */
        ~FLuaCompiler();
        FLuaCompiler(const Script::FLuaCompiler&) = delete; ///< Lua 상태의 단독 소유권을 보호하기 위해 복사 생성을 금지합니다.
        Script::FLuaCompiler& operator=(const Script::FLuaCompiler&) = delete; ///< Lua 상태의 단독 소유권을 보호하기 위해 복사 대입을 금지합니다.

    public:
        /**
         * @brief 메모리의 Lua 텍스트를 실행하지 않고 구문 검사합니다.
         * @param[in] Path 오류 메시지에 파일 이름으로 표시할 경로입니다.
         * @param[in] Source 검사할 Lua 소스 내용입니다.
         * @param[out] Error 실패 시 진단을 받습니다. 성공하면 지웁니다.
         * @return Lua 텍스트를 컴파일할 수 있으면 true입니다.
         */
        bool CheckSyntax(const std::filesystem::path& Path, std::string_view Source, std::string& Error);

    private:
        lua_State* mState{}; ///< 첫 검사에서 생성하고 컴파일러가 소유하는 Lua 상태입니다.
    };
}
