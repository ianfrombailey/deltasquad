#pragma once

// port: winsock on Windows, shaped like the posix calls the net code already makes. This header is plain C++ and does
// not include windows.h or winsock2.h (they clash with the engine's BYTE, INT, DWORD and friends); the real winsock
// calls are in Src/WinSock.cpp behind PortSock.h. Values are winsock's, because that is what the game expects:
// GetLastError in script returns the WSAE number.
//
// UnSocket.h includes this. WinCompat/ holds headers named like the posix ones (sys/socket.h and so on) that include this,
// so the net code's own #include lines work unchanged.
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/time.h>   // timeval. the same two longs as winsock's

#include "PortSock.h"

typedef int      SOCKET;
typedef int      socklen_t;
typedef uint32_t in_addr_t;
typedef uint16_t in_port_t;

typedef PortInAddr    in_addr;
typedef PortSockAddr  sockaddr;
typedef PortSockAddrIn sockaddr_in;
typedef PortFdSet     fd_set;

// ---------------------------------------------------------------------------------------------------- constants
#define AF_INET        2
#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define IPPROTO_TCP    6
#define IPPROTO_UDP    17
#define SOL_SOCKET     0xffff
#define SO_REUSEADDR   0x0004
#define SO_BROADCAST   0x0020
#define SO_LINGER      0x0080
#define SO_SNDBUF      0x1001
#define SO_RCVBUF      0x1002
#define MSG_PEEK       0x0002
#define SHUT_RD        0
#define SHUT_WR        1
#define SHUT_RDWR      2
#define FIONREAD       0x4004667F
#define FIONBIO        0x8004667E
#define INADDR_ANY     0x00000000u
#define INADDR_NONE    0xffffffffu
#define FD_SETSIZE     PORTSOCK_FD_SETSIZE

// The socket error numbers. The C library's errno.h also has names like these, with other values (its EWOULDBLOCK is 140,
// winsock's 10035), so they are replaced here. Only the net code sees this header.
#undef EINTR
#undef EBADF
#undef EACCES
#undef EFAULT
#undef EINVAL
#undef EMFILE
#undef EAGAIN
#undef EWOULDBLOCK
#undef EINPROGRESS
#undef EALREADY
#undef ENOTSOCK
#undef EDESTADDRREQ
#undef EMSGSIZE
#undef EPROTOTYPE
#undef ENOPROTOOPT
#undef EPROTONOSUPPORT
#undef ESOCKTNOSUPPORT
#undef EOPNOTSUPP
#undef EPFNOSUPPORT
#undef EAFNOSUPPORT
#undef EADDRINUSE
#undef EADDRNOTAVAIL
#undef ENETDOWN
#undef ENETUNREACH
#undef ENETRESET
#undef ECONNABORTED
#undef ECONNRESET
#undef ENOBUFS
#undef EISCONN
#undef ENOTCONN
#undef ESHUTDOWN
#undef ETOOMANYREFS
#undef ETIMEDOUT
#undef ECONNREFUSED
#undef ELOOP
#undef ENAMETOOLONG
#undef EHOSTDOWN
#undef EHOSTUNREACH
#undef ENOTEMPTY
#undef EPROCLIM
#undef EUSERS
#undef EDQUOT
#undef ESTALE
#undef EREMOTE
#define EINTR           10004
#define EBADF           10009
#define EACCES          10013
#define EFAULT          10014
#define EINVAL          10022
#define EMFILE          10024
#define EWOULDBLOCK     10035
#define EAGAIN          10035
#define EINPROGRESS     10036
#define EALREADY        10037
#define ENOTSOCK        10038
#define EDESTADDRREQ    10039
#define EMSGSIZE        10040
#define EPROTOTYPE      10041
#define ENOPROTOOPT     10042
#define EPROTONOSUPPORT 10043
#define ESOCKTNOSUPPORT 10044
#define EOPNOTSUPP      10045
#define EPFNOSUPPORT    10046
#define EAFNOSUPPORT    10047
#define EADDRINUSE      10048
#define EADDRNOTAVAIL   10049
#define ENETDOWN        10050
#define ENETUNREACH     10051
#define ENETRESET       10052
#define ECONNABORTED    10053
#define ECONNRESET      10054
#define ENOBUFS         10055
#define EISCONN         10056
#define ENOTCONN        10057
#define ESHUTDOWN       10058
#define ETOOMANYREFS    10059
#define ETIMEDOUT       10060
#define ECONNREFUSED    10061
#define ELOOP           10062
#define ENAMETOOLONG    10063
#define EHOSTDOWN       10064
#define EHOSTUNREACH    10065
#define ENOTEMPTY       10066
#define EPROCLIM        10067
#define EUSERS          10068
#define EDQUOT          10069
#define ESTALE          10070
#define EREMOTE         10071

// ------------------------------------------------------------------------------------------------ byte order
// every Windows target (x64, arm64) is little endian
inline uint16_t htons(uint16_t Value) { return static_cast<uint16_t>((Value << 8) | (Value >> 8)); }
inline uint16_t ntohs(uint16_t Value) { return htons(Value); }
inline uint32_t htonl(uint32_t Value)
{
    return (Value << 24) | ((Value & 0x0000ff00u) << 8) | ((Value & 0x00ff0000u) >> 8) | (Value >> 24);
}
inline uint32_t ntohl(uint32_t Value) { return htonl(Value); }

// --------------------------------------------------------------------------------------------------- fd_set
// winsock's FD_ZERO, FD_SET and FD_ISSET, on the same layout. winsock ignores the first argument of select.
inline void PortFdZero(fd_set* Set) { Set->fd_count = 0; }
inline void PortFdAdd(fd_set* Set, SOCKET Socket)
{
    const uintptr_t Value = static_cast<uintptr_t>(static_cast<intptr_t>(Socket));
    for (unsigned int i = 0; i < Set->fd_count; i++)
        if (Set->fd_array[i] == Value)
            return;
    if (Set->fd_count < PORTSOCK_FD_SETSIZE)
        Set->fd_array[Set->fd_count++] = Value;
}
inline int PortFdIsSet(const fd_set* Set, SOCKET Socket)
{
    const uintptr_t Value = static_cast<uintptr_t>(static_cast<intptr_t>(Socket));
    for (unsigned int i = 0; i < Set->fd_count; i++)
        if (Set->fd_array[i] == Value)
            return 1;
    return 0;
}
#define FD_ZERO(Set)       PortFdZero(Set)
#define FD_SET(Fd, Set)    PortFdAdd((Set), (Fd))
#define FD_ISSET(Fd, Set)  PortFdIsSet((Set), (Fd))

// ----------------------------------------------------------------------------------------------------- calls
// Inline, in C++ linkage, so they cannot meet ws2_32's own bind, send and so on at link time.
inline SOCKET socket(int Family, int Type, int Protocol) { return PortSock_Socket(Family, Type, Protocol); }
inline int closesocket(SOCKET Socket) { return PortSock_Close(Socket); }
inline int bind(SOCKET Socket, const sockaddr* Addr, socklen_t Size) { return PortSock_Bind(Socket, Addr, Size); }
inline int connect(SOCKET Socket, const sockaddr* Addr, socklen_t Size) { return PortSock_Connect(Socket, Addr, Size); }
inline int listen(SOCKET Socket, int Backlog) { return PortSock_Listen(Socket, Backlog); }
inline SOCKET accept(SOCKET Socket, sockaddr* Addr, socklen_t* Size) { return PortSock_Accept(Socket, Addr, Size); }
inline int send(SOCKET Socket, const void* Data, int Count, int Flags) { return PortSock_Send(Socket, Data, Count, Flags); }
inline int sendto(SOCKET Socket, const void* Data, int Count, int Flags, const sockaddr* To, socklen_t ToSize)
{
    return PortSock_SendTo(Socket, Data, Count, Flags, To, ToSize);
}
inline int recv(SOCKET Socket, void* Data, int Count, int Flags) { return PortSock_Recv(Socket, Data, Count, Flags); }
inline int recvfrom(SOCKET Socket, void* Data, int Count, int Flags, sockaddr* From, socklen_t* FromSize)
{
    return PortSock_RecvFrom(Socket, Data, Count, Flags, From, FromSize);
}
inline int shutdown(SOCKET Socket, int How) { return PortSock_Shutdown(Socket, How); }
inline int setsockopt(SOCKET Socket, int Level, int Name, const void* Value, socklen_t Size)
{
    return PortSock_SetSockOpt(Socket, Level, Name, Value, Size);
}
inline int getsockopt(SOCKET Socket, int Level, int Name, void* Value, socklen_t* Size)
{
    return PortSock_GetSockOpt(Socket, Level, Name, Value, Size);
}
inline int getsockname(SOCKET Socket, sockaddr* Addr, socklen_t* Size) { return PortSock_GetSockName(Socket, Addr, Size); }
inline int select(int, fd_set* Read, fd_set* Write, fd_set* Except, timeval* Timeout)
{
    return PortSock_Select(Read, Write, Except, Timeout);
}
inline int ioctlsocket(SOCKET Socket, long Command, void* Arg) { return PortSock_IoctlSocket(Socket, Command, Arg); }
inline in_addr_t inet_addr(const char* Text) { return PortSock_InetAddr(Text); }
