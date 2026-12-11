/*
 * ======================================================================================
 * File: HAL_OS.hpp
 * Edition: 0.5.3
 * Date: 2026-07-03
 * Description:
 * Hardware Abstraction Layer for OS (Windows/Linux x86/ARM). Linux implementation is not yet available.
 * Provides synchronous, blocking I/O for Serial and UDP, high-precision timing,
 * and thread synchronization events.
 * * Design Philosophy:
 * - Minimalist & High Performance.
 * - Zero Header Pollution (No Windows.h/Socket headers exposed).
 * - Strict Host Byte Order interface.
 * - No Exceptions (Returns bool status).
 * ======================================================================================
 */

#include "HAL_OS.hpp"

#ifdef _WIN32
// ===================================================================================
// Windows Implementation
// ===================================================================================
#include <chrono>
#include <cstdlib>
#include <stdexcept>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#ifdef _WIN32
#pragma comment(lib, "Ws2_32.lib")
#endif

// ================================================= 时间工具 (Time Utils)
void HAL::SleepMs(int milliseconds)
{
    Sleep(static_cast<DWORD>(milliseconds));
}

double HAL::TimeNowSec()
{
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now().time_since_epoch()).count();
}

double HAL::TimeNow()
{
    return TimeNowSec();
}

// ================================================= 事件同步类 (Event / Signal)

struct HAL::Event::Impl
{
    HANDLE hEvent = nullptr;
    bool isAvailable = false;
};

HAL::Event::Event(EventMode mode, bool initialState)
{
    m_pImpl = std::make_unique<Impl>(); // 分配 PIMPL 内存

    const BOOL manualReset = (mode == EventMode::ManualReset) ? TRUE : FALSE;
    const BOOL initial = initialState ? TRUE : FALSE;

    m_pImpl->hEvent = CreateEventW(nullptr, manualReset, initial, nullptr);
    m_pImpl->isAvailable = m_pImpl->hEvent != nullptr;

    if (m_pImpl->hEvent == nullptr)
    {
        // 创建失败，清理资源
        m_pImpl->hEvent = nullptr;
        m_pImpl->isAvailable = false;

        throw std::runtime_error("Failed to create event");
    }
}

HAL::Event::~Event()
{
    if (m_pImpl->isAvailable)
    {
        CloseHandle(m_pImpl->hEvent);
        m_pImpl->hEvent = nullptr;
        m_pImpl->isAvailable = false;
    }
}

void HAL::Event::Set()
{
    if (m_pImpl->isAvailable)
    {
        SetEvent(m_pImpl->hEvent);
    }
}

void HAL::Event::Reset()
{
    if (m_pImpl->isAvailable)
    {
        ResetEvent(m_pImpl->hEvent);
    }
}

bool HAL::Event::Wait()
{
    if (!m_pImpl->isAvailable)
    {
        return false;
    }

    return WaitForSingleObject(m_pImpl->hEvent, INFINITE) == WAIT_OBJECT_0;
}

bool HAL::Event::WaitFor(int timeoutMs)
{
    if (!m_pImpl->isAvailable)
    {
        return false;
    }

    // 超时为 0 时立即检查状态，自动复位事件仍由系统消费信号
    const DWORD timeout = (timeoutMs < 0) ? INFINITE : static_cast<DWORD>(timeoutMs);
    const DWORD waitResult = WaitForSingleObject(m_pImpl->hEvent, timeout);
    return waitResult == WAIT_OBJECT_0;
}

// ================================================= 串口通信类 (Serial Port)
struct HAL::Serial::Impl
{
    HANDLE handle = INVALID_HANDLE_VALUE;
    bool isOpen = false;
};

HAL::Serial::Serial()
{
    m_pImpl = std::make_unique<Impl>();
}

// 析构时确保资源释放
HAL::Serial::~Serial()
{
    Close();
}

bool HAL::Serial::Open(const std::string &portName, int baudRate, int readTimeoutMs, int writeTimeoutMs)
{
    // 确保Pimpl内存正确初始化
    if (!m_pImpl)
    {
        return false;
    }

    // 如果已经打开，先关闭重新打开
    if (m_pImpl->isOpen)
    {
        Close();
    }

    // Windows 访问串口需使用 "\\.\\COMx" 格式
    const std::string fullName = "\\\\.\\" + portName;
    m_pImpl->handle = CreateFileA(fullName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0,
                                  // 创建失败直接返回
                                  nullptr);

    if (m_pImpl->handle == INVALID_HANDLE_VALUE)
    {
        return false;
        // 设置收发缓冲区大小
    }

    if (!SetupComm(m_pImpl->handle, 1024, 1024))
    {
        Close();
        return false;
        // 配置串口超时
    }

    COMMTIMEOUTS timeouts = {};

    // 读超时为 0 时，真正非阻塞读取（Windows API 确保真正非阻塞立即返回）
    if (readTimeoutMs == 0)
    {
        timeouts.ReadIntervalTimeout = MAXDWORD;
        timeouts.ReadTotalTimeoutMultiplier = 0;
        timeouts.ReadTotalTimeoutConstant = 0;
    }
    // 负数表示无限等待
    else if (readTimeoutMs < 0)
    {
        timeouts.ReadIntervalTimeout = 0;
        timeouts.ReadTotalTimeoutMultiplier = 0;
        timeouts.ReadTotalTimeoutConstant = 0;
    }
    // 阻塞读取，使用固定超时
    else
    {
        timeouts.ReadIntervalTimeout = 0;
        timeouts.ReadTotalTimeoutMultiplier = 0;
        timeouts.ReadTotalTimeoutConstant = static_cast<DWORD>(readTimeoutMs);
    }

    // 写超时使用固定值
    timeouts.WriteTotalTimeoutMultiplier = 0;
    // 无限等待写入完成
    if (writeTimeoutMs < 0)
    {
        timeouts.WriteTotalTimeoutConstant = 0;
    }
    else
    {
        timeouts.WriteTotalTimeoutConstant = static_cast<DWORD>(writeTimeoutMs);
    }

    if (!SetCommTimeouts(m_pImpl->handle, &timeouts))
    {
        Close();
        return false;
    }

    // 获取当前串口参数
    DCB dcb = {};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(m_pImpl->handle, &dcb))
    {
        Close();
        return false;
    }

    // 强制 8N1 配置
    dcb.BaudRate = baudRate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    // 关闭所有流控
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;

    // 应用串口参数
    if (!SetCommState(m_pImpl->handle, &dcb))
    {
        Close();
        return false;
    }

    // 清空收发缓冲区，保证干净起步
    PurgeComm(m_pImpl->handle, PURGE_TXCLEAR | PURGE_RXCLEAR);
    m_pImpl->isOpen = true;
    return true;
}

bool HAL::Serial::Write(const uint8_t *data, uint32_t length, uint32_t *bytesWritten)
{
    if (!m_pImpl->isOpen)
        return false;

    DWORD written = 0;
    const BOOL ok = WriteFile(m_pImpl->handle, data, static_cast<DWORD>(length), &written, nullptr);

    if (bytesWritten)
        *bytesWritten = static_cast<uint32_t>(written);

    return ok == TRUE;
}

bool HAL::Serial::Read(uint8_t *buffer, uint32_t length, uint32_t *bytesRead)
{
    if (!m_pImpl->isOpen)
        return false;

    DWORD readCount = 0;
    const BOOL ok = ReadFile(m_pImpl->handle, buffer, static_cast<DWORD>(length), &readCount, nullptr);

    if (bytesRead)
        *bytesRead = static_cast<uint32_t>(readCount);

    return ok == TRUE;
}

bool HAL::Serial::Clear()
{
    if (!m_pImpl->isOpen)
        return false;

    return PurgeComm(m_pImpl->handle, PURGE_TXCLEAR | PURGE_RXCLEAR) == TRUE;
}

bool HAL::Serial::Close()
{
    // 允许重复关闭

    if (!m_pImpl)
        return false;

    if (m_pImpl->handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle(m_pImpl->handle);
        m_pImpl->handle = INVALID_HANDLE_VALUE;
    }

    m_pImpl->isOpen = false;
    return true;
}

// ================================================= UDP Socket 实现

HAL::UdpAddr HAL::IpAddr(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t port)
{
    HAL::UdpAddr addr;
    addr.ip = (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(c) << 8) |
              static_cast<uint32_t>(d);
    addr.port = port;
    return addr;
}

bool HAL::String2Ip(const std::string &ipStr, uint32_t &ipOutUi32)
{
    // 空字符串直接失败
    if (ipStr.empty())
        return false;

    // 将字符串转换为网络序 IP
    IN_ADDR addr = {};
    if (InetPtonA(AF_INET, ipStr.c_str(), &addr) != 1)
        return false;

    // 转换为主机序
    ipOutUi32 = ntohl(addr.s_addr);
    return true;
}

bool HAL::Ip2String(uint32_t ipUi32, std::string &ipStrOut)
{
    // 主机序转网络序
    IN_ADDR addr = {};
    addr.s_addr = htonl(ipUi32);

    // 转换为字符串
    char buffer[INET_ADDRSTRLEN] = {};
    if (InetNtopA(AF_INET, &addr, buffer, static_cast<DWORD>(sizeof(buffer))) == nullptr)
    {
        return false;
    }

    ipStrOut = buffer;
    return true;
}

struct HAL::UdpSocket::Impl
{
    SOCKET socketHandle = INVALID_SOCKET;
};

HAL::UdpSocket::UdpSocket()
{
    m_pImpl = std::make_unique<Impl>();
}

HAL::UdpSocket::~UdpSocket()
{
    Close();
}

namespace
{
    sockaddr_in ToSockAddr(const HAL::UdpAddr &address)
    {
        sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(address.port);
        addr.sin_addr.s_addr = htonl(address.ip);
        return addr;
    }

    bool EnsureWsaInitialized()
    {
        static const bool initialized = []() {
            WSADATA wsaData{};
            if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
                return false;

            std::atexit([]() { WSACleanup(); });
            return true;
        }();
        return initialized;
    }
} // namespace

bool HAL::UdpSocket::Bind(const UdpAddr &bindAddress, int recvTimeoutMs)
{
    if (!EnsureWsaInitialized())
        return false;

    Close();
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET)
        return false;

    // 新建套接字默认阻塞且无限等待，只有非阻塞或有限超时需要额外配置
    if (recvTimeoutMs == 0)
    {
        u_long nonBlocking = 1;
        if (ioctlsocket(sock, FIONBIO, &nonBlocking) == SOCKET_ERROR)
        {
            closesocket(sock);
            return false;
        }
    }
    else if (recvTimeoutMs > 0)
    {
        const DWORD timeout = static_cast<DWORD>(recvTimeoutMs);
        if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeout), sizeof(timeout)) ==
            SOCKET_ERROR)
        {
            closesocket(sock);
            return false;
        }
    }

    // 尝试使用 64 KiB 收发缓冲区，设置失败时沿用系统默认值
    const int bufferSize = 65536;
    setsockopt(sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&bufferSize), sizeof(bufferSize));
    setsockopt(sock, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&bufferSize), sizeof(bufferSize));

    const sockaddr_in addr = ToSockAddr(bindAddress);
    if (bind(sock, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        closesocket(sock);
        return false;
    }

    m_pImpl->socketHandle = sock;
    return true;
}

bool HAL::UdpSocket::Bind(const std::string &bindAddressStr, uint16_t localPort, int recvTimeoutMs)
{
    // 将字符串 IP 转为主机序
    uint32_t ipHost = 0;
    if (!String2Ip(bindAddressStr, ipHost))
    {
        return false;
    }

    UdpAddr addr = {ipHost, localPort};
    return Bind(addr, recvTimeoutMs);
}

bool HAL::UdpSocket::Recv(uint8_t *recvBuffer, uint32_t bufferSize, uint32_t *bytesReceived, UdpAddr &source)
{
    if (!bytesReceived)
        return false;

    *bytesReceived = 0;
    if (m_pImpl->socketHandle == INVALID_SOCKET || !recvBuffer)
        return false;

    // 接收数据并获取来源地址
    sockaddr_in from = {};
    int fromLen = sizeof(from);
    const int received = recvfrom(m_pImpl->socketHandle, reinterpret_cast<char *>(recvBuffer),
                                  static_cast<int>(bufferSize), 0, reinterpret_cast<sockaddr *>(&from), &fromLen);

    if (received == SOCKET_ERROR)
        return false;

    *bytesReceived = static_cast<uint32_t>(received);
    source.ip = ntohl(from.sin_addr.s_addr);
    source.port = ntohs(from.sin_port);
    return true;
}

bool HAL::UdpSocket::Send(const UdpAddr &target, const uint8_t *data, uint32_t length)
{
    if (m_pImpl->socketHandle == INVALID_SOCKET || !data)
        return false;

    const sockaddr_in addr = ToSockAddr(target);
    // 发送数据（同步）
    const int sent = sendto(m_pImpl->socketHandle, reinterpret_cast<const char *>(data), static_cast<int>(length), 0,
                            reinterpret_cast<const sockaddr *>(&addr), sizeof(addr));

    return sent != SOCKET_ERROR;
}

void HAL::UdpSocket::Close()
{
    if (m_pImpl->socketHandle != INVALID_SOCKET)
    {
        closesocket(m_pImpl->socketHandle);
        m_pImpl->socketHandle = INVALID_SOCKET;
    }
}

#endif

#ifdef __linux__
// ===================================================================================
// Linux Implementation
// ===================================================================================

// //TODO Implement Linux versions

#endif