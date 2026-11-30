/**
 * @file
 * @brief 로그 기록 진입점과 로그 범주를 사용하는 매크로를 선언합니다.
 * @ingroup Core
 */

#pragma once

#include "Core/Log/LogCategory.h"

#include <format>
#include <source_location>
#include <type_traits>

/** @brief 필터링을 통과한 로그 메시지를 출력 장치로 전달합니다. */
namespace Core::Log {
    /**
     * @brief 출력 상세도에 따라 메시지를 기록하고 치명 오류를 처리합니다.
     * @param[in] Category 로그를 분류할 범주입니다.
     * @param[in] Verbosity 메시지 상세도입니다.
     * @param[in] Location 호출 위치입니다.
     * @param[in] Message 이미 서식을 적용한 메시지입니다.
     */
    void Write(const Core::FLogCategoryBase& Category, Core::ELogVerbosity::Type Verbosity, const std::source_location& Location, Core::FString Message);
}

DECLARE_LOG_CATEGORY_EXTERN(LogTemp, Log, All); ///< 다른 로그 범주를 지정하지 않은 임시 진단에 사용합니다.

/**
 * @brief 컴파일 및 런타임 상세도 검사 후 서식 있는 로그 메시지를 기록합니다.
 * @param CategoryName 로그 범주 변수입니다.
 * @param Verbosity 메시지 상세도 열거값의 이름입니다.
 * @param Format std::format에서 사용하는 서식 문자열입니다.
 * @param ... 서식에 사용할 인수입니다.
 */
#define MACAW_LOG(CategoryName, Verbosity, Format, ...) \
    do { \
        static_assert(::Core::ELogVerbosity::Verbosity >= ::Core::ELogVerbosity::Fatal && ::Core::ELogVerbosity::Verbosity <= ::Core::ELogVerbosity::VeryVerbose); \
        if constexpr (::Core::ELogVerbosity::Verbosity == ::Core::ELogVerbosity::Fatal || ::Core::ELogVerbosity::Verbosity <= ::std::remove_cvref_t<decltype(CategoryName)>::CompileTimeVerbosity) { \
            if (!(CategoryName).IsSuppressed(::Core::ELogVerbosity::Verbosity)) { \
                ::Core::Log::Write((CategoryName), ::Core::ELogVerbosity::Verbosity, ::std::source_location::current(), ::std::format((Format) __VA_OPT__(,) __VA_ARGS__)); \
            } \
        } \
    } while (false)

/**
 * @brief MACAW_LOG와 같은 인수를 받는 로그 호출 별칭입니다.
 * @param CategoryName 로그 범주 변수입니다.
 * @param Verbosity 메시지 상세도 열거값의 이름입니다.
 * @param Format 로그 서식 문자열입니다.
 * @param ... 서식에 사용할 인수입니다.
 */
#define UE_LOG(CategoryName, Verbosity, Format, ...) MACAW_LOG(CategoryName, Verbosity, Format __VA_OPT__(,) __VA_ARGS__)
