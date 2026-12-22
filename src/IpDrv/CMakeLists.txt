add_library(IpDrv STATIC
    Src/IpDrvClasses.cpp
    Src/IpDrvNativeStubs.cpp
    Src/InternetLink.cpp
    Src/UnInternetLink.cpp
    Src/UnMasterServer.cpp
    Src/TcpNetDriver.cpp
    Src/UnSocket.cpp
    Src/HTTPDownload.cpp
    Src/UnCommandlets.cpp
)
target_include_directories(IpDrv PUBLIC Inc)
target_link_libraries(IpDrv PUBLIC Engine)

if(WIN32)
    # winsock. the real calls live in their own library, because winsock2.h brings in windows.h, whose names clash with
    # the engine's. the engine side (Inc/UnSocketWin.h) sees only PortSock.h. WinCompat/ holds headers named like the posix
    # ones (sys/socket.h, arpa/inet.h, ...) that the net code includes; they only forward to UnSocketWin.h.
    add_library(IpDrvWinSock STATIC Src/WinSock.cpp)
    target_include_directories(IpDrvWinSock PRIVATE Inc)
    target_link_libraries(IpDrvWinSock PUBLIC ws2_32 iphlpapi)
    target_include_directories(IpDrv PRIVATE WinCompat)
    target_link_libraries(IpDrv PUBLIC IpDrvWinSock)
endif()
