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

#pragma once

#include <string>
#include <cstdint>
#include <memory>

namespace HAL
{
    // ==================================================================================
    // 时间工具 (Time Utils)
    // ==================================================================================

    /**
     * @brief 获取高精度单调时间戳
     * @return 单调时钟读数 (秒)，用于计算时间差，不受系统时间调整影响
     */
    double TimeNowSec();

    // 兼容旧接口，新代码推荐使用 TimeNowSec()
    double TimeNow();

    /**
     * @brief 线程睡眠指定毫秒数
     * @param milliseconds 睡眠时间 (毫秒)
     */
    void SleepMs(int milliseconds);

    // ==================================================================================
    // 事件同步类 (Event / Signal)
    // ==================================================================================
    enum class EventMode
    {
        ManualReset, // 手动重置：Set() 后保持 Signal 状态，直到显式调用 Reset()
        AutoReset    // 自动重置：唤醒一个等待线程后，自动切回 Non-Signal 状态
    };

    class Event
    {
      public:
        /**
         * @brief 创建同步事件
         * @param mode 复位模式 (ManualReset / AutoReset)
         * @param initialState 初始状态 (true: 有信号, false: 无信号)
         */
        Event(EventMode mode = EventMode::ManualReset, bool initialState = false);
        ~Event();

        /**
         * @brief 触发事件 (Set Event / Signal)
         * @note 唤醒正在等待的线程
         */
        void Set();

        /**
         * @brief 重置事件 (Reset Event / Unsignal)
         * @note 设置为无信号状态
         */
        void Reset();

        /**
         * @brief 等待事件 (无限等待)
         * @return true: 等待成功 (收到信号); false: 错误
         */
        bool Wait();

        /**
         * @brief 等待事件 (带超时)
         * @param timeoutMs 超时时间(ms)，0 表示立即检查信号状态，负数表示无限等待
         * @return true: 等待成功 (收到信号); false: 超时或错误
         */
        bool WaitFor(int timeoutMs);

      private:
        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };

    // ==================================================================================
    // 串口通信类 (Serial Port)
    // ==================================================================================

    class Serial
    {
      public:
        Serial();
        // 析构函数必须在实现文件中定义，以支持 std::unique_ptr 的 PIMPL 模式
        ~Serial();

        /**
         * @brief 打开并初始化串口, 使用8N1格式
         * @param portName 串口名称 (e.g., Windows: "COM3", Linux: "/dev/ttyUSB0")
         * @param baudRate 波特率 (e.g., 9600, 115200)
         * @param readTimeoutMs 读取超时时间(ms)。-1 表示无限等待
         * @param writeTimeoutMs 写入超时时间(ms)。-1 表示无限等待
         * @return true: 打开成功; false: 打开失败
         */
        bool Open(const std::string &portName, int baudRate = 115200, int readTimeoutMs = 1, int writeTimeoutMs = 1);

        /**
         * @brief 向串口写入数据 (同步阻塞)
         * @param data 指向待发送数据的缓冲区 (数据只读，不会被修改)
         * @param length 待发送数据的字节长度
         * @param bytesWritten [out] 实际写入的字节数
         * @return true: 写入过程无底层错误; false: 写入失败或发生硬件错误
         */
        bool Write(const uint8_t *data, uint32_t length, uint32_t *bytesWritten = nullptr);

        /**
         * @brief 从串口读取数据 (同步阻塞)
         * @param buffer 接收数据的缓冲区指针
         * @param length 缓冲区的大小 (期望读取的最大字节数)
         * @param bytesRead [out] 实际读取到的字节数
         * @return true: 读取成功 (注意：读取字节数可能小于 length或者为 0); false: 底层错误
         * @note 若超时，返回 false，且 *bytesRead (若非空) 可能为 0
         */
        bool Read(uint8_t *buffer, uint32_t length, uint32_t *bytesRead = nullptr);

        /**
         * @brief 清空串口底层的接收和发送缓冲区
         * @return true: 清空成功; false: 失败
         */
        bool Clear();

        /**
         * @brief 关闭串口释放资源
         * @return true: 关闭成功; false: 失败
         */
        bool Close();

      private:
        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };

    // ==================================================================================
    // UDP 套接字通信类 (UDP Socket)
    // ==================================================================================

    /**
     * @brief UDP 地址 (IPv4 和端口)
     * @note ！！！重要！！！
     * 接口层所有数据均使用 **主机字节序 (Host Byte Order)**。
     * 底层实现负责转换为网络字节序 (Network Byte Order)。
     * 请直接赋值，如 ip = 0xC0A80001 (192.168.0.1), port = 8080。
     */
    struct UdpAddr
    {
        uint32_t ip;   // Host Byte Order
        uint16_t port; // Host Byte Order
    };

    /**
     * @brief 创建一个 UdpAddr 结构体
     * @note 使用样例：UdpAddr addr = HAL::IpAddr(192, 168, 1, 100, 8080);
     * @return UdpAddr 结构体
     */
    UdpAddr IpAddr(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t port);

    /**
     * @brief 将字符串形式的 IP 地址转换为 32 位整型
     * @param ipStr IP 字符串，例如 "192.168.0.1"
     * @param ipOutUi32 [out] 转换后的主机字节序 uint32_t IP 地址
     * @return true: 转换成功; false: 格式错误或转换失败
     */
    bool String2Ip(const std::string &ipStr, uint32_t &ipOutUi32);

    /**
     * @brief 将 32 位整型 IP 地址转换为字符串
     * @param ipUi32 主机字节序的 uint32_t IP 地址
     * @param ipStrOut [out] 转换后的字符串，例如 "192.168.0.1"
     * @return true: 转换成功; false: 转换失败
     */
    bool Ip2String(uint32_t ipUi32, std::string &ipStrOut);

    class UdpSocket
    {
      public:
        UdpSocket();
        ~UdpSocket();

        /**
         * @brief 绑定本地端口 (结构体重载版本)
         * @param bindAddress 本地 IP 和端口信息 (Host Byte Order)
         * @param recvTimeoutMs 接收超时时间(ms)。-1 表示无限等待，0 表示非阻塞
         */
        bool Bind(const UdpAddr &bindAddress, int recvTimeoutMs = -1);

        /**
         * @brief 绑定本地端口 (作为服务端或接收端时调用)
         * @param bindAddressStr 本地 IP 地址字符串 (e.g., "0.0.0.0" 或 "192.168.1.5")
         * @param localPort 本地端口号 (Host Byte Order)
         * @param recvTimeoutMs 接收超时时间(ms)。-1 表示无限等待，0 表示非阻塞
         * @return true: 绑定成功; false: 端口被占用或失败
         */
        bool Bind(const std::string &bindAddressStr, uint16_t localPort, int recvTimeoutMs = -1);

        /**
         * @brief 接收 UDP 数据 (同步阻塞)
         * @param recvBuffer 接收缓冲区
         * @param bufferSize 缓冲区最大容量
         * @param bytesReceived [out] 实际接收到的字节数
         * @param source [out] 发送方的 IP 和端口信息 (Host Byte Order)
         * @return true: 成功收到数据; false: 超时或 Socket 错误
         */
        bool Recv(uint8_t *recvBuffer, uint32_t bufferSize, uint32_t *bytesReceived, UdpAddr &source);

        /**
         * @brief 发送 UDP 数据 (同步阻塞)
         * @param target 目标 IP 和端口 (Host Byte Order)
         * @param data 待发送数据指针 (只读)
         * @param length 数据长度
         * @return true: 发送成功 (数据已写入系统缓冲区); false: 发送失败
         */
        bool Send(const UdpAddr &target, const uint8_t *data, uint32_t length);

        /**
         * @brief 关闭 Socket 释放资源
         */
        void Close();

      private:
        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };

} // namespace HAL