#include "Core/IOCPServer.h"
#include "PacketHeader.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <iostream>
#include <string_view>

namespace
{
    std::atomic_bool stopRequested{false};

    BOOL WINAPI OnControl(DWORD event)
    {
        if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
        stopRequested.store(true);
        return TRUE;
    }

    template<class T>
    bool Parse(std::string_view text, T& value)
    {
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end;
    }
}

int main(int argc, char** argv)
{
    uint16_t port = 7777;
    unsigned workers = std::clamp(std::thread::hardware_concurrency(), 2u, 8u);
    unsigned runMs = 0;
    for (int i = 1; i < argc; i += 2)
    {
        const std::string_view option(argv[i]);
        if (i + 1 < argc)
        {
            if (option == "--port" && Parse(argv[i + 1], port)) continue;
            if (option == "--workers" && Parse(argv[i + 1], workers) && workers && workers <= 64) continue;
            if (option == "--run-ms" && Parse(argv[i + 1], runMs)) continue;
        }
        std::cerr << "Usage: OutlineSquadronServer [--port 0..65535] [--workers 1..64] [--run-ms N]\n";
        return 2;
    }

    if (!SetConsoleCtrlHandler(OnControl, TRUE))
    {
        std::cerr << "SetConsoleCtrlHandler failed: " << GetLastError() << '\n';
        return 1;
    }
    OS::Server::IOCPServer server;
    if (!server.Start(port, workers)) return 1;
    auto stats = server.Snapshot();
    std::cout << "[OSServer] Listening 127.0.0.1:" << server.Port()
              << " workers=" << stats.Workers << " pending=" << stats.Pending
              << " protocol=v" << OS::Protocol::kProtocolVersion
              << " (accept and close only, Ctrl+C to stop)" << std::endl;

    const auto start = GetTickCount64();
    while (!stopRequested.load() && !stats.FatalError && (!runMs || GetTickCount64() - start < runMs))
    {
        Sleep(100);
        const auto previous = stats;
        stats = server.Snapshot();
        if (stats.Accepted != previous.Accepted || stats.Errors != previous.Errors)
            std::cout << "[OSServer] Accepted=" << stats.Accepted << " errors=" << stats.Errors
                      << " pending=" << stats.Pending << std::endl;
    }
    server.Stop();
    stats = server.Snapshot();
    std::cout << "[OSServer] Stopped workers=" << stats.Workers << " pending=" << stats.Pending
              << " accepted=" << stats.Accepted << " errors=" << stats.Errors
              << " fatal=" << stats.FatalError << std::endl;
    return stats.FatalError ? 1 : 0;
}
