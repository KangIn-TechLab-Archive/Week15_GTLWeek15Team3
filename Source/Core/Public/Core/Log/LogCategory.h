/**
 * @file
 * @brief 로그 범주 및 상세도 설정을 표현하는 타입과 매크로를 선언합니다.
 * @ingroup Core
 */

#pragma once

#include "Core/Types.h"

#include <atomic>
#include <string_view>

namespace Core {
    /** @brief 로그 출력 임계값과 각 메시지의 상세도 수준을 정의합니다. */
    namespace ELogVerbosity {
        /** @brief 작은 값이 더 높은 심각도를 나타내는 로그 수준입니다. */
        enum Type : Uint8 {
            NoLogging, ///< 범주의 일반 로그 출력을 비활성화합니다.
            Fatal, ///< 실행을 계속할 수 없는 오류입니다.
            Error, ///< 작업을 실패하게 만든 오류입니다.
            Warning, ///< 처리 중 발견한 경고입니다.
            Display, ///< 사용자에게 표시할 일반 상태입니다.
            Log, ///< 기본 진단 로그 수준입니다.
            Verbose, ///< 자세한 진단 정보를 출력하는 수준입니다.
            VeryVerbose, ///< 가장 자세한 진단 정보를 출력하는 수준입니다.
            All = VeryVerbose ///< 모든 상세도 수준을 허용합니다.
        };
    }

    /** @brief 로그 범주 이름과 컴파일 및 실행 시 출력 상세도를 보관합니다. */
    class FLogCategoryBase {
    public:
        /**
         * @brief 로그 범주 이름과 출력 임계값을 초기화합니다.
         * @param[in] Name 메시지에 포함할 범주 이름입니다.
         * @param[in] DefaultVerbosity 초기 실행 시 출력 임계값입니다.
         * @param[in] MaximumVerbosity 이 범주에서 지원하는 최대 상세도입니다.
         */
        FLogCategoryBase(std::string_view Name, Core::ELogVerbosity::Type DefaultVerbosity, Core::ELogVerbosity::Type MaximumVerbosity);

    public:
        /**
         * @brief 메시지에 출력할 범주 이름을 조회합니다.
         * @return 범주가 소유하는 이름의 문자열 뷰입니다.
         */
        std::string_view GetName() const;
        /**
         * @brief 현재 런타임 출력 임계값을 조회합니다.
         * @return 원자적으로 읽은 메시지 상세도 한계입니다.
         */
        Core::ELogVerbosity::Type GetVerbosity() const;
        /**
         * @brief 런타임 출력 임계값을 변경합니다.
         * @param[in] Verbosity 요청할 임계값입니다. 범주의 최대 상세도를 넘으면 제한합니다.
         */
        void SetVerbosity(Core::ELogVerbosity::Type Verbosity);
        /**
         * @brief 현재 임계값으로 메시지를 걸러야 하는지 검사합니다.
         * @param[in] Verbosity 기록하려는 메시지의 상세도입니다.
         * @return 해당 메시지를 생략해야 하면 true입니다.
         */
        bool IsSuppressed(Core::ELogVerbosity::Type Verbosity) const;

    private:
        Core::FString mName{}; ///< 로그 레코드에 사용할 범주 이름입니다.
        Core::ELogVerbosity::Type mMaximumVerbosity{}; ///< 범주에서 사용할 수 있는 최대 상세도입니다.
        std::atomic<Core::ELogVerbosity::Type> mVerbosity{}; ///< 스레드 간에 읽고 쓸 수 있는 런타임 상세도 임계값입니다.
    };

    /**
     * @brief 초기 상세도와 최대 상세도를 템플릿 인수로 고정한 로그 범주입니다.
     * @tparam DefaultVerbosity 범주의 초기 런타임 임계값입니다.
     * @tparam MaximumVerbosity 범주의 컴파일 및 런타임 최대 상세도입니다.
     */
    template <Core::ELogVerbosity::Type DefaultVerbosity, Core::ELogVerbosity::Type MaximumVerbosity>
    class FLogCategory : public Core::FLogCategoryBase {
    public:
        /**
         * @brief 지정한 이름과 타입의 상세도 설정으로 범주를 생성합니다.
         * @param[in] Name 로그에 표시할 범주 이름입니다.
         */
        explicit FLogCategory(std::string_view Name);

    public:
        static constexpr Core::ELogVerbosity::Type CompileTimeVerbosity{MaximumVerbosity}; ///< 컴파일 시 로그 호출을 제거하는 상세도 상한입니다.
    };

    template <Core::ELogVerbosity::Type DefaultVerbosity, Core::ELogVerbosity::Type MaximumVerbosity>
    FLogCategory<DefaultVerbosity, MaximumVerbosity>::FLogCategory(std::string_view Name)
        : Core::FLogCategoryBase{Name, DefaultVerbosity, MaximumVerbosity} {
    }
}

/**
 * @brief 다른 번역 단위에서 정의할 로그 범주를 미리 선언합니다.
 * @param CategoryName 선언할 범주 변수 이름입니다.
 * @param DefaultVerbosity 초기 런타임 임계값입니다.
 * @param CompileTimeVerbosity 컴파일에 포함할 최대 상세도입니다.
 */
#define DECLARE_LOG_CATEGORY_EXTERN(CategoryName, DefaultVerbosity, CompileTimeVerbosity) extern ::Core::FLogCategory<::Core::ELogVerbosity::DefaultVerbosity, ::Core::ELogVerbosity::CompileTimeVerbosity> CategoryName
/**
 * @brief 공개 선언과 같은 타입을 사용하는 범주 변수를 정의합니다.
 * @param CategoryName 정의할 범주 변수 이름입니다.
 */
#define DEFINE_LOG_CATEGORY(CategoryName) decltype(CategoryName) CategoryName{#CategoryName}
/**
 * @brief 현재 번역 단위에서만 사용하는 로그 범주를 정의합니다.
 * @param CategoryName 정의할 범주 변수 이름입니다.
 * @param DefaultVerbosity 초기 런타임 임계값입니다.
 * @param CompileTimeVerbosity 컴파일에 포함할 최대 상세도입니다.
 */
#define DEFINE_LOG_CATEGORY_STATIC(CategoryName, DefaultVerbosity, CompileTimeVerbosity) static ::Core::FLogCategory<::Core::ELogVerbosity::DefaultVerbosity, ::Core::ELogVerbosity::CompileTimeVerbosity> CategoryName{#CategoryName}
