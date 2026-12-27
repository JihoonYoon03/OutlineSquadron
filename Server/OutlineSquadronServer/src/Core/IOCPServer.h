#pragma once

#include <winsock2.h>
#include <mswsock.h>
#include <windows.h>

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace OS::Server
{
    // Start and Stop belong to the owner thread. Only workers dequeue completions.
    class IOCPServer final
    {
    public:
        struct Stats
        {
            unsigned Workers{};
            unsigned Pending{};
            uint64_t Accepted{};
            uint64_t Errors{};
            DWORD FatalError{};
        };

        IOCPServer() = default;
        ~IOCPServer() { Stop(); }
        IOCPServer(const IOCPServer&) = delete;
        IOCPServer& operator=(const IOCPServer&) = delete;

        [[nodiscard]] bool Start(uint16_t port, unsigned workerCount);
        void Stop();
        [[nodiscard]] uint16_t Port() const { return port_; }
        [[nodiscard]] Stats Snapshot() const;

    private:
        static constexpr DWORD AddressBytes = sizeof(sockaddr_in) + 16;
        struct AcceptSlot : OVERLAPPED
        {
            SOCKET Client = INVALID_SOCKET;
            std::array<char, 2 * AddressBytes> Addresses{};
        };

        bool OpenListener(uint16_t port);
        bool PostAccept(AcceptSlot& slot);
        void WorkerLoop();
        void CompleteAccept(AcceptSlot& slot, DWORD error);

        bool winsockStarted_ = false;
        HANDLE completionPort_ = nullptr;
        SOCKET listener_ = INVALID_SOCKET;
        LPFN_ACCEPTEX acceptEx_ = nullptr;
        uint16_t port_ = 0;
        std::vector<std::thread> workers_;

        // Slot addresses must remain stable until cancellation completions drain.
        std::array<AcceptSlot, 8> slots_{};
        mutable std::mutex mutex_;
        std::condition_variable changed_;
        bool stopping_ = false;
        Stats stats_{};
    };
}
