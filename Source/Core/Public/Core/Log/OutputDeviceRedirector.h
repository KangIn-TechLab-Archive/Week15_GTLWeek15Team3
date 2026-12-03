/**
 * @file
 * @brief 로그를 등록된 출력 장치에 전달하는 리디렉터를 선언합니다.
 * @ingroup Core
 */

#pragma once

#include "Core/Log/OutputDevice.h"

#include <deque>
#include <mutex>

namespace Core {
    /** @brief 수신기를 관리하고 로그를 전달하며 최근 레코드를 다시 읽을 수 있게 합니다. */
    class FOutputDeviceRedirector : public Core::FOutputDevice {
    public:
        /** @brief 기본 Windows 디버그 장치와 런타임 파일 출력을 등록합니다. */
        FOutputDeviceRedirector();
        /** @brief 보관한 로그와 출력 장치 참조를 해제합니다. */
        ~FOutputDeviceRedirector() override;

    public:
        /**
         * @brief 프로세스 공용 로그 리디렉터를 조회합니다.
         * @return 정적 수명을 가진 리디렉터의 비소유 주소입니다.
         */
        static Core::FOutputDeviceRedirector* Get();

        /**
         * @brief 유효한 출력 장치를 중복 없이 등록합니다.
         * @param[in] Device 등록할 출력 장치의 공유 포인터입니다.
         */
        void AddOutputDevice(const std::shared_ptr<Core::FOutputDevice>& Device);
        /**
         * @brief 등록 목록에서 지정한 장치를 제거합니다.
         * @param[in] Device 등록을 해제할 출력 장치입니다.
         */
        void RemoveOutputDevice(const std::shared_ptr<Core::FOutputDevice>& Device);
        /**
         * @brief 메시지를 최근 기록에 넣고 등록 장치의 스냅샷에 전달합니다.
         * @param[in] Record 기록하고 전달할 로그 레코드입니다.
         */
        void Serialize(const Core::FLogRecord& Record) override;
        /**
         * @brief 지정한 순서 번호 이후에 수신했고 아직 보관 중인 로그를 복사합니다.
         * @param[in,out] Sequence 마지막으로 읽은 순서 번호입니다. 새 기록을 읽으면 현재 순서 번호로 바뀝니다.
         * @return 최근 기록에 남아 있는 새 로그입니다.
         */
        Core::TArray<Core::FLogRecord> ReadBacklog(Uint64& Sequence) const;

    private:
        mutable std::mutex mMutex{}; ///< 출력 장치, 백로그와 순서 번호를 보호합니다.
        Core::TArray<std::shared_ptr<Core::FOutputDevice>> mOutputDevices{}; ///< 현재 등록된 장치들의 공유 소유권입니다.
        std::deque<Core::FLogRecord> mBacklog{}; ///< 다시 읽을 수 있도록 제한된 개수만 보관하는 최근 로그입니다.
        Uint64 mSequence{}; ///< 수신한 레코드마다 증가하는 백로그 읽기 위치입니다.
    };
}

/** @brief 프로세스 공용 로그 리디렉터에 접근합니다. */
#define GLog (::Core::FOutputDeviceRedirector::Get())
