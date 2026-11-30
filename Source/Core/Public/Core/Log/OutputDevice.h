/**
 * @file
 * @brief 로그 메시지를 받는 출력 장치의 인터페이스를 선언합니다.
 * @ingroup Core
 */

#pragma once

#include "Core/Log/LogCategory.h"

namespace Core {
    /** @brief 필터를 통과해 로그 출력 장치로 전달되는 메시지와 메타데이터입니다. */
    struct FLogRecord {
        Core::FString mCategory{}; ///< 메시지를 생성한 로그 범주 이름입니다.
        Core::ELogVerbosity::Type mVerbosity{}; ///< 이 메시지의 상세도 수준입니다.
        Core::FString mMessage{}; ///< 표시할 UTF-8 메시지 본문입니다.

        /**
         * @brief 범주, 상세도 이름과 메시지를 한 줄로 조립합니다.
         * @return 줄바꿈을 붙이지 않은 로그 문자열입니다.
         */
        Core::FString ToString() const;
    };

    /** @brief 로그 레코드를 받아 대상별 형식으로 출력하는 인터페이스입니다. */
    class FOutputDevice {
    public:
        /** @brief 파생 로그 수신기를 안전하게 소멸시킵니다. */
        virtual ~FOutputDevice();

    public:
        /**
         * @brief 로그 레코드 하나를 출력 대상으로 전달합니다.
         * @param[in] Record 기록할 메시지와 상세도입니다.
         */
        virtual void Serialize(const Core::FLogRecord& Record) = 0;
    };
}
