// This test executable must never listen on external network interfaces.
#include <arpa/inet.h>
#include <cerrno>
#include <sys/socket.h>
#include <cstring>
extern "C" int __real_bind(int, const sockaddr*, socklen_t);
extern "C" int __wrap_bind(int sock, const sockaddr* addr, socklen_t n) {
    if (!addr || n!=sizeof(sockaddr_in) || addr->sa_family!=AF_INET) {errno=EAFNOSUPPORT;return -1;}
    sockaddr_in local{};
    std::memcpy(&local,addr,n);
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return __real_bind(sock,reinterpret_cast<const sockaddr*>(&local),n);
}
