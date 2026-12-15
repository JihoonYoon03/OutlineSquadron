#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>

#include <iostream>
#include <thread>

#include "PacketHeader.h"

int main()
{
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        std::cerr << "[OSServer] WSAStartup failed.\n";
        return 1;
    }

    HANDLE iocpHandle = CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 0);
    if (iocpHandle == nullptr)
    {
        std::cerr << "[OSServer] CreateIoCompletionPort failed: " << GetLastError() << "\n";
        WSACleanup();
        return 1;
    }

    const unsigned int hwThreads = std::thread::hardware_concurrency();
    std::cout << "[OSServer] Outline Squadron IOCP Server Skeleton Ready\n"
              << "  - Protocol Version : v" << OS::Protocol::kProtocolVersion << "\n"
              << "  - PacketHeader Size: " << sizeof(OS::Protocol::PacketHeader) << " bytes\n"
              << "  - Hardware Threads : " << hwThreads << "\n";

    CloseHandle(iocpHandle);
    WSACleanup();
    return 0;
}
