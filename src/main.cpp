#include <print>

#include "HAL_OS.hpp"

int main()
{
    using namespace std;
    using namespace HAL;

    UdpSocket net;
    net.Bind(IpAddr(0, 0, 0, 0, 12345));

    println("UDP Socket bound to 0.0.0.0:12345");

    return 0;
}