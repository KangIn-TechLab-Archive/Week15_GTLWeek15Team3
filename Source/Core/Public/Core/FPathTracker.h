/**
 * @file
 * @brief 파일 상태와 감시 경로를 추적하는 유틸리티를 선언합니다.
 * @ingroup Core
 */

#pragma once

#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace Core {

    /** @brief 백그라운드에서 파일의 쓰기 시각과 크기를 비교하여 변경 경로를 모읍니다. */
    class FPathTracker {
    private:
        /** @brief 파일의 변경 여부를 판정하는 쓰기 시각과 크기입니다. */
        struct FStamp {
            std::filesystem::file_time_type mWriteTime{}; ///< 파일의 마지막 쓰기 시각입니다.
            std::uintmax_t mSize{}; ///< 파일 크기이며 단위는 바이트입니다.

            /**
             * @brief 두 스탬프의 쓰기 시각과 파일 크기를 비교합니다.
             * @param[in] Other 비교할 파일 상태입니다.
             * @return 두 값이 모두 같으면 true입니다.
             */
            bool operator==(const FStamp& Other) const;
        };

        /** @brief 감시 경로의 마지막 관찰 결과와 아직 수거하지 않은 변경을 보관합니다. */
        struct FWatch {
            std::optional<FStamp> mStamp{}; ///< 마지막에 읽은 상태입니다. 경로를 읽을 수 없으면 비어 있습니다.
            std::size_t mId{}; ///< 같은 경로의 감시 해제와 재등록을 구분하는 번호입니다.
            bool mChanged{}; ///< 폴링 중 상태가 바뀌었고 아직 수거하지 않았음을 나타냅니다.
        };

    public:
        /** @brief 파일 상태를 주기적으로 비교하는 작업 스레드를 시작합니다. */
        FPathTracker();
        /** @brief 작업 스레드에 정지를 요청하고 종료를 기다립니다. */
        ~FPathTracker();

    public:
        /**
         * @brief 파일의 현재 상태를 읽고 새 감시 대상으로 등록합니다.
         * @param[in] Path 추적할 파일 경로입니다. 이미 등록한 경로의 상태는 보존합니다.
         */
        void Track(const std::filesystem::path& Path);
        /**
         * @brief 경로의 감시 등록과 아직 수거하지 않은 변경을 제거합니다.
         * @param[in] Path 더 이상 추적하지 않을 경로입니다.
         */
        void Untrack(const std::filesystem::path& Path);
        /**
         * @brief 마지막 수거 이후 감지한 변경 경로를 수집하고 표시를 지웁니다.
         * @return 변경된 등록 경로의 목록입니다. 여러 변경이 같은 경로에 발생하면 한 번 반환합니다.
         */
        std::vector<std::filesystem::path> TakeChanges();

    private:
        /**
         * @brief 파일의 수정 시각과 크기를 읽습니다.
         * @param[in] Path 조회 대상 파일의 경로입니다.
         * @return 파일 상태입니다. 읽을 수 없으면 std::nullopt입니다.
         */
        static std::optional<FStamp> ReadStamp(const std::filesystem::path& Path);
        /**
         * @brief 일정 간격으로 등록 경로의 상태를 비교하고 감시 항목의 변경을 기록합니다.
         * @param[in] Stop 작업 스레드 종료 신호를 전달하는 토큰입니다.
         */
        void Poll(std::stop_token Stop);

    private:
        std::mutex mMutex{}; ///< 감시 테이블과 변경 플래그를 보호합니다.
        std::condition_variable_any mWake{}; ///< 다음 폴링 주기 또는 종료 신호를 기다리는 조건 변수입니다.
        std::map<std::filesystem::path, FWatch> mWatches{}; ///< 등록 경로별 최근 상태와 변경 플래그입니다.
        std::size_t mNextId{}; ///< 감시 등록의 고유 번호를 할당하기 위한 카운터입니다.
        std::jthread mWorker{}; ///< 파일 메타데이터의 변경을 감지하는 백그라운드 스레드입니다.
    };

}
