#include "IOCPServer.h"

#include <iostream>

namespace OS::Server
{
    namespace
    {
        constexpr ULONG_PTR ShutdownKey = 1;

        bool Report(const char* operation, DWORD error)
        {
            std::cerr << "[OSServer] " << operation << " failed: " << error << '\n';
            return false;
        }

        SOCKET NewSocket()
        {
            return WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED);
        }
    }

    bool IOCPServer::Start(uint16_t port, unsigned workerCount)
    {
        if (winsockStarted_ || workerCount == 0 || workerCount > 64)
            return Report("Start", ERROR_INVALID_PARAMETER);

        WSADATA data{};
        const int result = WSAStartup(MAKEWORD(2, 2), &data);
        if (result != 0) return Report("WSAStartup", result);
        winsockStarted_ = true;
        stats_ = {};
        stopping_ = false;
        completionPort_ = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, workerCount);
        if (!completionPort_) Report("CreateIoCompletionPort", GetLastError());
        if (!completionPort_ || !OpenListener(port))
        {
            Stop();
            return false;
        }

        try
        {
            workers_.reserve(workerCount);
            for (unsigned i = 0; i < workerCount; ++i)
                workers_.emplace_back(&IOCPServer::WorkerLoop, this);
        }
        catch (const std::exception& ex)
        {
            std::cerr << "[OSServer] Worker startup failed: " << ex.what() << '\n';
            Stop();
            return false;
        }

        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return stats_.Workers == workerCount || stats_.FatalError; });
        if (!stats_.FatalError)
        {
            for (auto& slot : slots_)
                if (!PostAccept(slot)) break;
        }
        if (!stats_.FatalError) return true;
        const DWORD error = stats_.FatalError;
        lock.unlock();
        Stop();
        return Report("Accept startup", error);
    }

    bool IOCPServer::OpenListener(uint16_t port)
    {
        listener_ = NewSocket();
        if (listener_ == INVALID_SOCKET) return Report("WSASocket", WSAGetLastError());
        const BOOL exclusive = TRUE;
        if (setsockopt(listener_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE,
                       reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) == SOCKET_ERROR)
            return Report("SO_EXCLUSIVEADDRUSE", WSAGetLastError());

        sockaddr_in endpoint{};
        endpoint.sin_family = AF_INET;
        endpoint.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        endpoint.sin_port = htons(port);
        if (bind(listener_, reinterpret_cast<sockaddr*>(&endpoint), sizeof(endpoint)) == SOCKET_ERROR)
            return Report("bind", WSAGetLastError());
        if (listen(listener_, SOMAXCONN) == SOCKET_ERROR)
            return Report("listen", WSAGetLastError());
        int length = sizeof(endpoint);
        if (getsockname(listener_, reinterpret_cast<sockaddr*>(&endpoint), &length) == SOCKET_ERROR)
            return Report("getsockname", WSAGetLastError());
        port_ = ntohs(endpoint.sin_port);

        GUID guid = WSAID_ACCEPTEX;
        DWORD bytes = 0;
        if (WSAIoctl(listener_, SIO_GET_EXTENSION_FUNCTION_POINTER, &guid, sizeof(guid),
                     &acceptEx_, sizeof(acceptEx_), &bytes, nullptr, nullptr) == SOCKET_ERROR)
            return Report("WSAIoctl(AcceptEx)", WSAGetLastError());
        if (!CreateIoCompletionPort(reinterpret_cast<HANDLE>(listener_), completionPort_, 0, 0))
            return Report("Associate listener", GetLastError());
        return true;
    }

    // Called under mutex_. Both synchronous success and pending I/O produce a completion.
    bool IOCPServer::PostAccept(AcceptSlot& slot)
    {
        static_cast<OVERLAPPED&>(slot) = {};
        slot.Client = NewSocket();
        if (slot.Client == INVALID_SOCKET)
        {
            stats_.FatalError = WSAGetLastError();
            return false;
        }

        DWORD bytes = 0;
        // Zero receive length accepts clients even if they send no application data.
        if (!acceptEx_(listener_, slot.Client, slot.Addresses.data(), 0,
                       AddressBytes, AddressBytes, &bytes, &slot))
        {
            const DWORD error = WSAGetLastError();
            if (error != WSA_IO_PENDING)
            {
                closesocket(slot.Client);
                slot.Client = INVALID_SOCKET;
                stats_.FatalError = error;
                return false;
            }
        }
        ++stats_.Pending;
        return true;
    }

    void IOCPServer::WorkerLoop()
    {
        {
            std::lock_guard lock(mutex_);
            ++stats_.Workers;
            changed_.notify_all();
        }
        for (;;)
        {
            DWORD bytes = 0;
            ULONG_PTR key = 0;
            OVERLAPPED* operation = nullptr;
            const BOOL ok = GetQueuedCompletionStatus(completionPort_, &bytes, &key, &operation, 1000);
            const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
            if (operation)
            {
                CompleteAccept(*static_cast<AcceptSlot*>(operation), error);
                continue;
            }
            if (ok && key == ShutdownKey) break;
            std::unique_lock lock(mutex_);
            if (stopping_ && !stats_.Pending) break;
            if (!ok && error != WAIT_TIMEOUT)
            {
                stats_.FatalError = error;
                changed_.notify_all();
                // Even the last worker must drain outstanding accepts during Stop().
                lock.unlock();
                Sleep(10);
            }
        }
        std::lock_guard lock(mutex_);
        --stats_.Workers;
    }

    void IOCPServer::CompleteAccept(AcceptSlot& slot, DWORD error)
    {
        std::lock_guard lock(mutex_);
        --stats_.Pending;
        if (!stopping_)
        {
            if (!error && setsockopt(slot.Client, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT,
                reinterpret_cast<const char*>(&listener_), sizeof(listener_)) == SOCKET_ERROR)
                error = WSAGetLastError();
            if (error) ++stats_.Errors;
            else ++stats_.Accepted;
        }

        // W01: release immediately. W02 will transfer socket ownership to ClientSession.
        closesocket(slot.Client);
        slot.Client = INVALID_SOCKET;
        if (!stopping_ && !stats_.FatalError) PostAccept(slot);
        if (stopping_ && !stats_.Pending) changed_.notify_all();
    }

    IOCPServer::Stats IOCPServer::Snapshot() const
    {
        std::lock_guard lock(mutex_);
        return stats_;
    }

    void IOCPServer::Stop()
    {
        if (!winsockStarted_) return;
        {
            std::unique_lock lock(mutex_);
            stopping_ = true;
            if (listener_ != INVALID_SOCKET)
            {
                closesocket(listener_);
                listener_ = INVALID_SOCKET;
            }
            // Never free the OVERLAPPED buffers while cancelled accepts are queued.
            changed_.wait(lock, [&] { return stats_.Pending == 0; });
        }
        for (size_t i = 0; i < workers_.size(); ++i)
            if (!PostQueuedCompletionStatus(completionPort_, 0, ShutdownKey, nullptr))
                break; // The timed wait also observes stopping_.
        for (auto& worker : workers_) worker.join();
        workers_.clear();
        if (completionPort_) CloseHandle(completionPort_);
        completionPort_ = nullptr;
        port_ = 0;
        WSACleanup();
        winsockStarted_ = false;
    }
}
