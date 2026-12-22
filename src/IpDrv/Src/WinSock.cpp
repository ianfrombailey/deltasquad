// port: the winsock side of the net code on Windows. This is the only file that includes winsock2.h, and it must not
// include Core.h or any engine header: windows.h defines BYTE, INT, DWORD, ERROR and more that the engine uses for other
// things. The engine side is Inc/UnSocketWin.h; the two meet in Inc/PortSock.h, which has plain C types only.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdlib.h>
#include <stddef.h>

// winsock2.h defines s_addr as a macro (S_un.S_addr), which would rewrite PortInAddr's member of that name. this file reads
// the address as S_un.S_addr itself, so the macro is not needed.
#ifdef s_addr
#undef s_addr
#endif

#include "PortSock.h"

// the engine's copies of winsock's structs must be the same bytes, since they are passed across as they are
static_assert(sizeof(PortInAddr) == sizeof(in_addr), "in_addr");
static_assert(sizeof(PortSockAddr) == sizeof(sockaddr), "sockaddr");
static_assert(sizeof(PortSockAddrIn) == sizeof(sockaddr_in), "sockaddr_in");
static_assert(offsetof(PortSockAddrIn, sin_family) == offsetof(sockaddr_in, sin_family), "sin_family");
static_assert(offsetof(PortSockAddrIn, sin_port) == offsetof(sockaddr_in, sin_port), "sin_port");
static_assert(offsetof(PortSockAddrIn, sin_addr) == offsetof(sockaddr_in, sin_addr), "sin_addr");
static_assert(sizeof(PortFdSet) == sizeof(fd_set), "fd_set");
static_assert(offsetof(PortFdSet, fd_array) == offsetof(fd_set, fd_array), "fd_array");
static_assert(FD_SETSIZE == PORTSOCK_FD_SETSIZE, "FD_SETSIZE");
static_assert(sizeof(timeval) == 8, "timeval");

static SOCKET ToWin(int Socket)
{
    // -1 becomes INVALID_SOCKET, and any handle keeps its value
    return static_cast<SOCKET>(static_cast<INT_PTR>(Socket));
}

static int FromWin(SOCKET Socket)
{
    return Socket == INVALID_SOCKET ? -1 : static_cast<int>(Socket);
}

extern "C" {

int PortSock_Startup(void)
{
    static int State = 0;      // 0 not tried, 1 up, -1 failed
    if (State == 0)
    {
        WSADATA Data;
        State = WSAStartup(MAKEWORD(2, 2), &Data) == 0 ? 1 : -1;
    }
    return State == 1;
}

int PortSock_LastError(void)
{
    return WSAGetLastError();
}

int PortSock_Socket(int Family, int Type, int Protocol)
{
    return FromWin(socket(Family, Type, Protocol));
}

int PortSock_Close(int Socket)
{
    return closesocket(ToWin(Socket));
}

int PortSock_Bind(int Socket, const void* Addr, int Size)
{
    return bind(ToWin(Socket), static_cast<const sockaddr*>(Addr), Size);
}

int PortSock_Connect(int Socket, const void* Addr, int Size)
{
    return connect(ToWin(Socket), static_cast<const sockaddr*>(Addr), Size);
}

int PortSock_Listen(int Socket, int Backlog)
{
    return listen(ToWin(Socket), Backlog);
}

int PortSock_Accept(int Socket, void* Addr, int* Size)
{
    return FromWin(accept(ToWin(Socket), static_cast<sockaddr*>(Addr), Size));
}

int PortSock_Send(int Socket, const void* Data, int Count, int Flags)
{
    return send(ToWin(Socket), static_cast<const char*>(Data), Count, Flags);
}

int PortSock_SendTo(int Socket, const void* Data, int Count, int Flags, const void* To, int ToSize)
{
    return sendto(ToWin(Socket), static_cast<const char*>(Data), Count, Flags, static_cast<const sockaddr*>(To), ToSize);
}

int PortSock_Recv(int Socket, void* Data, int Count, int Flags)
{
    return recv(ToWin(Socket), static_cast<char*>(Data), Count, Flags);
}

int PortSock_RecvFrom(int Socket, void* Data, int Count, int Flags, void* From, int* FromSize)
{
    return recvfrom(ToWin(Socket), static_cast<char*>(Data), Count, Flags, static_cast<sockaddr*>(From), FromSize);
}

int PortSock_Shutdown(int Socket, int How)
{
    return shutdown(ToWin(Socket), How);
}

int PortSock_SetSockOpt(int Socket, int Level, int Name, const void* Value, int Size)
{
    return setsockopt(ToWin(Socket), Level, Name, static_cast<const char*>(Value), Size);
}

int PortSock_GetSockOpt(int Socket, int Level, int Name, void* Value, int* Size)
{
    return getsockopt(ToWin(Socket), Level, Name, static_cast<char*>(Value), Size);
}

int PortSock_GetSockName(int Socket, void* Addr, int* Size)
{
    return getsockname(ToWin(Socket), static_cast<sockaddr*>(Addr), Size);
}

int PortSock_Select(PortFdSet* Read, PortFdSet* Write, PortFdSet* Except, const void* Timeout)
{
    // winsock ignores the first argument
    return select(0, reinterpret_cast<fd_set*>(Read), reinterpret_cast<fd_set*>(Write), reinterpret_cast<fd_set*>(Except),
                  static_cast<const timeval*>(Timeout));
}

int PortSock_IoctlSocket(int Socket, long Command, void* Arg)
{
    return ioctlsocket(ToWin(Socket), Command, static_cast<u_long*>(Arg));
}

uint32_t PortSock_InetAddr(const char* Text)
{
    return inet_addr(Text);
}

uint32_t PortSock_LocalIPv4(void)
{
    if (!PortSock_Startup())
        return 0;
    const ULONG Flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG Size = 16 * 1024;
    IP_ADAPTER_ADDRESSES* List = nullptr;
    ULONG Result = ERROR_BUFFER_OVERFLOW;
    for (int Try = 0; Try < 3 && Result == ERROR_BUFFER_OVERFLOW; Try++)
    {
        free(List);
        List = static_cast<IP_ADAPTER_ADDRESSES*>(malloc(Size));
        if (!List)
            return 0;
        Result = GetAdaptersAddresses(AF_INET, Flags, nullptr, List, &Size);
    }
    uint32_t Found = 0;
    if (Result == NO_ERROR)
    {
        // the first address of an adapter that is up and not the loopback. a 169.254 self assigned one is a last resort.
        uint32_t SelfAssigned = 0;
        for (IP_ADAPTER_ADDRESSES* Adapter = List; Adapter && !Found; Adapter = Adapter->Next)
        {
            if (Adapter->OperStatus != IfOperStatusUp || Adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
                continue;
            for (IP_ADAPTER_UNICAST_ADDRESS* Unicast = Adapter->FirstUnicastAddress; Unicast && !Found; Unicast = Unicast->Next)
            {
                if (!Unicast->Address.lpSockaddr || Unicast->Address.lpSockaddr->sa_family != AF_INET)
                    continue;
                const uint32_t Addr = reinterpret_cast<const sockaddr_in*>(Unicast->Address.lpSockaddr)->sin_addr.S_un.S_addr;
                if ((Addr & 0xffffu) == 0xfea9u)   // 169.254.x.x in network order on a little endian machine
                {
                    if (!SelfAssigned)
                        SelfAssigned = Addr;
                }
                else
                    Found = Addr;
            }
        }
        if (!Found)
            Found = SelfAssigned;
    }
    free(List);
    return Found;
}

} // extern "C"
