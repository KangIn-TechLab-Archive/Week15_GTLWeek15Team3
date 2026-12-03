/**
 * @file
 * @brief Lua 가상 머신, 콜백 타입과 스크립트 실행 객체를 선언합니다.
 * @ingroup Script
 */

#pragma once

#include "Core/Types.h"

#include <lua.hpp>
#include <sol/sol.hpp>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string_view>
#include <utility>

namespace Script {
    /** @brief 실행 환경이 보관하는 엔진 이벤트별 Lua 콜백 슬롯입니다. */
    enum class ELuaCallback : std::size_t {
        BeginPlay, ///< 플레이 시작 콜백입니다.
        Tick, ///< 프레임 갱신 콜백입니다.
        EndPlay, ///< 플레이 종료 콜백입니다.
        Overlap, ///< 겹침 시작 콜백입니다.
        EndOverlap, ///< 겹침 종료 콜백입니다.
        Hit, ///< 물리 적중 콜백입니다.
        AnimNotify,
        Count ///< 콜백 배열의 슬롯 수입니다.
    };

    /** @brief 스크립트 인스턴스의 Lua 환경, 이벤트 콜백과 코루틴 상태를 보관합니다. */
    class FLuaExecution {
    public:
        using FErrorHandler = std::function<void(const char*, std::string_view)>; ///< 호출 단계와 Lua 오류 메시지를 받아 보고하는 콜백입니다.

    public:
        /**
         * @brief 지정한 이벤트 콜백이 있으면 보호 호출로 실행합니다.
         * @tparam Args Lua 콜백으로 전달할 C++ 인수 타입입니다.
         * @param[in] Callback 실행 환경에서 조회할 콜백 슬롯입니다.
         * @param[in] Arguments Lua 콜백에 전달할 인수입니다.
         * @return 콜백이 없거나 호출에 성공했으면 true입니다.
         */
        template <typename... Args>
        bool Invoke(Script::ELuaCallback Callback, Args&&... Arguments) const;

        /**
         * @brief 스크립트 환경의 코루틴 대기 시간을 진행하고 준비된 작업을 재개합니다.
         * @param[in] DeltaTime 이번 프레임에 경과한 시간입니다.
         * @return 작업 진행 함수가 없거나 호출에 성공했으면 true입니다.
         */
        bool AdvanceTasks(float DeltaTime) const;

    private:
        friend class FLuaVM; ///< 가상 머신이 실행 환경, 코루틴과 이벤트 콜백을 연결할 수 있게 합니다.

        /**
         * @brief 오류 보고에 사용할 콜백 이름을 조회합니다.
         * @param[in] Callback 유효한 이벤트 콜백 슬롯입니다.
         * @return 해당 슬롯의 Lua 함수 이름입니다.
         */
        static const char* GetCallbackName(Script::ELuaCallback Callback);
        /**
         * @brief 보호 호출이 실패하면 단계 이름과 오류 메시지를 등록된 처리기에 전달합니다.
         * @param[in] Stage 오류에 붙일 실행 단계 이름입니다.
         * @param[in] Result Lua 보호 호출이 반환한 결과입니다.
         * @return Lua 호출이 성공했으면 true입니다.
         */
        bool FinishCall(const char* Stage, const sol::protected_function_result& Result) const;

    private:
        sol::environment mEnvironment{}; ///< 이 스크립트 인스턴스의 전역 환경 테이블입니다.
        sol::table mTasks{}; ///< 인스턴스의 코루틴 작업을 보관하는 테이블입니다.
        sol::protected_function mAdvanceTasks{}; ///< 프레임마다 인스턴스의 코루틴 작업을 진행하는 Lua 함수입니다.
        Core::TStaticArray<sol::protected_function, static_cast<std::size_t>(Script::ELuaCallback::Count)> mCallbacks{}; ///< 엔진 이벤트 슬롯별로 캡처한 Lua 함수입니다.
        Script::FLuaExecution::FErrorHandler mErrorHandler{}; ///< 스크립트 오류를 호출자에게 전달하는 함수입니다.
    };

    /** @brief Lua 상태와 공용 부트스트랩을 소유하며 스크립트별 실행 환경을 구성합니다. */
    class FLuaVM {
    public:
        using FBindEnvironment = std::function<void(sol::environment&)>; ///< 새 Lua 환경에 인스턴스별 엔진 바인딩을 추가하는 콜백입니다.

    public:
        /** @brief 기본 라이브러리를 열고 코루틴 및 콜백 캡처용 부트스트랩을 실행합니다. */
        FLuaVM();

    public:
        /**
         * @brief 바인딩에 사용할 Lua 상태를 조회합니다.
         * @return 가상 머신이 소유한 Lua 상태의 비소유 뷰입니다.
         */
        sol::state_view GetState();

        /**
         * @brief Lua 텍스트 파일을 읽고 실행을 미룬 채 컴파일합니다.
         * @param[in] Path 읽을 스크립트 경로입니다.
         * @param[in] ErrorHandler 파일 읽기 또는 컴파일 실패를 보고할 콜백입니다.
         * @return 컴파일된 보호 함수입니다. 로드에 실패하면 빈 함수입니다.
         */
        sol::protected_function LoadChunk(const std::filesystem::path& Path, const Script::FLuaExecution::FErrorHandler& ErrorHandler);
        /**
         * @brief 스크립트 전용 환경과 코루틴을 만들고 최상위 코드를 실행한 뒤 이벤트 함수를 캡처합니다.
         * @param[in] Chunk 로드한 Lua 청크입니다.
         * @param[in] BindEnvironment 인스턴스별 바인딩을 추가할 콜백입니다.
         * @param[in] ErrorHandler 실행 중 오류를 보고할 콜백입니다.
         * @param[out] Execution 새 실행 환경과 콜백을 기록할 객체입니다.
         * @return 환경과 이벤트 콜백 준비를 완료했으면 true입니다.
         */
        bool CreateExecution(const sol::protected_function& Chunk, const Script::FLuaVM::FBindEnvironment& BindEnvironment, Script::FLuaExecution::FErrorHandler ErrorHandler, Script::FLuaExecution& Execution);

    private:
        sol::state mState{}; ///< 가상 머신이 소유하는 Lua 상태입니다.
        sol::protected_function mMakeTasks{}; ///< 인스턴스별 코루틴 작업 테이블을 만드는 부트스트랩 함수입니다.
        sol::protected_function mCaptureCallbacks{}; ///< 환경에서 엔진 이벤트로 호출할 함수를 찾는 부트스트랩 함수입니다.
    };

    template <typename... Args>
    bool Script::FLuaExecution::Invoke(Script::ELuaCallback Callback, Args&&... Arguments) const {
        const auto& Function{mCallbacks[static_cast<std::size_t>(Callback)]};

        return !Function.valid() || FinishCall(GetCallbackName(Callback), Function(std::forward<Args>(Arguments)...));
    }
}
