#pragma once

// port: the line between the engine and winsock on Windows. winsock2.h pulls in windows.h, whose names (BYTE, INT, DWORD,
// ERROR, ...) clash with the engine's, so only WinSock.cpp includes it, and it does not include Core.h. This header is
// the whole of what the two sides share: plain C types, no engine names, no windows names.
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// byte for byte what winsock's in_addr, sockaddr and sockaddr_in are on Windows. WinSock.cpp checks the sizes and offsets.
struct PortInAddr
{
    uint32_t s_addr;            // network byte order
};

struct PortSockAddr
{
    uint16_t sa_family;
    char     sa_data[14];
};

struct PortSockAddrIn
{
    int16_t        sin_family;
    uint16_t       sin_port;    // network byte order
    struct PortInAddr sin_addr;
    char           sin_zero[8];
};

// winsock's fd_set: a count and an array of SOCKET, which is pointer sized. 64 entries, winsock's default FD_SETSIZE.
#define PORTSOCK_FD_SETSIZE 64
struct PortFdSet
{
    unsigned int fd_count;
    uintptr_t    fd_array[PORTSOCK_FD_SETSIZE];
};

// Sockets are plain ints here (-1 when invalid), as on the posix hosts. Windows socket handles are kernel handles, which
// only use the low 32 bits, so nothing is lost.

// WSAStartup, once. 1 when the stack is up.
int PortSock_Startup(void);
// WSAGetLastError: the raw WSAE number, which is what the game's script GetLastError returned on the Xbox.
int PortSock_LastError(void);

int PortSock_Socket(int Family, int Type, int Protocol);
int PortSock_Close(int Socket);
int PortSock_Bind(int Socket, const void* Addr, int Size);
int PortSock_Connect(int Socket, const void* Addr, int Size);
int PortSock_Listen(int Socket, int Backlog);
int PortSock_Accept(int Socket, void* Addr, int* Size);
int PortSock_Send(int Socket, const void* Data, int Count, int Flags);
int PortSock_SendTo(int Socket, const void* Data, int Count, int Flags, const void* To, int ToSize);
int PortSock_Recv(int Socket, void* Data, int Count, int Flags);
int PortSock_RecvFrom(int Socket, void* Data, int Count, int Flags, void* From, int* FromSize);
int PortSock_Shutdown(int Socket, int How);
int PortSock_SetSockOpt(int Socket, int Level, int Name, const void* Value, int Size);
int PortSock_GetSockOpt(int Socket, int Level, int Name, void* Value, int* Size);
int PortSock_GetSockName(int Socket, void* Addr, int* Size);
// Set and Clear are the three sets select takes; any may be null. Timeout is a timeval, or null to wait.
int PortSock_Select(struct PortFdSet* Read, struct PortFdSet* Write, struct PortFdSet* Except, const void* Timeout);
int PortSock_IoctlSocket(int Socket, long Command, void* Arg);
// "a.b.c.d" to a network order address; 0xffffffff when it is not one, as inet_addr does.
uint32_t PortSock_InetAddr(const char* Text);
// the first up, non loopback ipv4 address of this machine, network order. 0 when there is none.
uint32_t PortSock_LocalIPv4(void);

#ifdef __cplusplus
}
#endif
