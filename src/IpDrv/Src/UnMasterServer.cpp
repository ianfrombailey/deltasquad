#include <string.h>

#include "UnInternetLink.h"

// ---------------------------------------------------------------------------------------------- script delegates

// 0x0022dbdf
void AMasterServerClient::eventGetMasterServer(FString& Host, INT& Port)
{
    static FName NAME_GetMasterServer(TEXT("GetMasterServer"), FNAME_Intrinsic);
    struct
    {
        FString Host;
        INT Port;
    } Parms;
    Parms.Host = Host;
    Parms.Port = Port;
    ProcessEvent(FindFunctionChecked(NAME_GetMasterServer), &Parms);
    Host = Parms.Host;
    Port = Parms.Port;
}

// 0x0022d9a2
void AMasterServerClient::delegateOnQueryFinished(BYTE Result, INT Info)
{
    static FName NAME_OnQueryFinished(TEXT("OnQueryFinished"), FNAME_Intrinsic);
    struct
    {
        BYTE Result;
        INT Info;
    } Parms;
    Parms.Result = Result;
    Parms.Info = Info;
    ProcessDelegate(NAME_OnQueryFinished, &__OnQueryFinished__Delegate, &Parms);
}

// 0x0022ecd7
void AMasterServerClient::delegateOnReceivedMOTDData(BYTE Type, const FString& Data)
{
    static FName NAME_OnReceivedMOTDData(TEXT("OnReceivedMOTDData"), FNAME_Intrinsic);
    struct
    {
        BYTE Type;
        FString Data;
    } Parms;
    Parms.Type = Type;
    Parms.Data = Data;
    ProcessDelegate(NAME_OnReceivedMOTDData, &__OnReceivedMOTDData__Delegate, &Parms);
}

// 0x0022f148
void AMasterServerClient::delegateOnReceivedServer(FServerResponseLine& Server)
{
    static FName NAME_OnReceivedServer(TEXT("OnReceivedServer"), FNAME_Intrinsic);
    ProcessDelegate(NAME_OnReceivedServer, &__OnReceivedServer__Delegate, &Server);
}

// ---------------------------------------------------------------------------------------------- query serialization

// 0x0022ebb9
static FArchive& operator<<(FArchive& Ar, FQueryData& Data)
{
    Ar << Data.Key;
    Ar << Data.Value;
    Ar.Serialize(&Data.QueryType, 1);
    return Ar;
}

static FArchive& operator<<(FArchive& Ar, FKeyValuePair& Pair)
{
    Ar << Pair.Key;
    Ar << Pair.Value;
    return Ar;
}

// 0x0022f0de
static FArchive& operator<<(FArchive& Ar, FPlayerResponseLine& Line)
{
    Ar.Serialize(&Line.PlayerNum, 4);
    Ar.Serialize(&Line.PlayerID, 4);
    Ar << Line.PlayerName;
    Ar.Serialize(&Line.Ping, 4);
    Ar.Serialize(&Line.Score, 4);
    Ar.Serialize(&Line.StatsID, 4);
    Ar << Line.PlayerInfo;
    return Ar;
}

// 0x0022ee4d
static FArchive& operator<<(FArchive& Ar, FServerResponseLine& Line)
{
    Ar.Serialize(&Line.ServerID, 4);
    Ar << Line.IP;
    Ar.Serialize(&Line.Port, 4);
    Ar.Serialize(&Line.QueryPort, 4);
    Ar << Line.ServerName;
    Ar << Line.MapName;
    Ar << Line.GameType;
    Ar.Serialize(&Line.CurrentPlayers, 4);
    Ar.Serialize(&Line.MaxPlayers, 4);
    Ar.Serialize(&Line.Ping, 4);
    Ar << Line.ServerInfo;
    Ar << Line.PlayerInfo;
    return Ar;
}

// ---------------------------------------------------------------------------------------------- client link

// 0x0022ed4c. writes the autopatch url list out to a file.
static void WriteAutoPatchFile(const TArray<FString>& Urls)
{
    FString Text;
    for (INT i = 0; i < Urls.Num(); i++)
        Text = Text + Urls[i] + TEXT("\n");
    GFileManager->Delete(TEXT("AutoPatch.txt"), 0, 1);
    appSaveStringToFile(Text, TEXT("AutoPatch.txt"));
}

// the link a master server query runs on. vtable 0x003f9dc0.
class FMasterServerClientLink : public FTcpLink
{
public:
    INT Phase;                     // 0x4c, 0 challenge 1 approval 2 result header 3 results
    AMasterServerClient* Owner;    // 0x50
    INT ResultCount;               // 0x54
    INT ResultsReceived;           // 0x58
    BYTE bCompressed;              // 0x5c
    BYTE QueryMode;                // 0x5d, 0 server list, 1 motd
    FString Host;                  // 0x60
    INT MasterPort;                // 0x68

    // 0x0022d900
    FMasterServerClientLink(AMasterServerClient* InOwner)
        : Phase(0)
        , Owner(InOwner)
        , ResultCount(-1)
        , ResultsReceived(0)
    {
        SetLinkMode(TCPMODE_Framed);
    }

    // 0x0022dd16
    void StartQuery(BYTE Mode);

    void OnResolved(FIpAddr Addr) override;
    void OnResolveFailed() override;
    void OnConnectionSucceeded() override;
    void OnConnectionFailed() override;
    void OnClosed() override;
    void OnDataReceived() override;
};

void FMasterServerClientLink::StartQuery(BYTE Mode)
{
    QueryMode = Mode;
    Owner->eventGetMasterServer(Host, MasterPort);
    Resolve(*Host);
}

// 0x0022daca
void FMasterServerClientLink::OnResolved(FIpAddr Addr)
{
    GLog->Logf(TEXT("Resolved %s -> %s"), *Host, *IpAddrString(Addr, 0));
    Addr.Port = MasterPort;
    Connect(Addr);
}

// 0x0022da78
void FMasterServerClientLink::OnResolveFailed()
{
    GLog->Logf(TEXT("Failed to resolve '%s'"), *Host);
    Owner->CurrentMasterServer++;
    Owner->SaveConfig(CPF_Config);
    Owner->delegateOnQueryFinished(1, 0);
}

// 0x0022d936
void FMasterServerClientLink::OnConnectionSucceeded()
{
    GLog->Logf(TEXT("Connection established."));
}

// 0x0022d965
void FMasterServerClientLink::OnConnectionFailed()
{
    GLog->Logf(TEXT("Connection failed!!"));
    Owner->CurrentMasterServer++;
    Owner->SaveConfig(CPF_Config);
    Owner->delegateOnQueryFinished(1, 0);
}

// 0x0022d9f6
void FMasterServerClientLink::OnClosed()
{
    GLog->Logf(TEXT("Connection closed!!"));
    if (ResultCount >= 0 && ResultsReceived != ResultCount)
        Owner->delegateOnQueryFinished(2, 0);
}

// 0x0022e13b
void FMasterServerClientLink::OnDataReceived()
{
    while (DataAvailable())
    {
        FArchive& FromMaster = *Reader;
        FArchive& ToMaster = *Writer;

        if (Phase == 0)
        {
            FString Challenge;
            FromMaster << Challenge;
            // 0x0007d441 is an empty hash. 0x0007d454 (response from Challenge) is not written, so it is sent empty.
            FString CDKeyHash;
            FString CDKeyResponse;
            FString ClientType(TEXT("CLIENT"));
            INT Version = ENGINE_VERSION;
            BYTE Platform = 0;
            FString Language(UObject::GetLanguage());
            ToMaster << CDKeyHash;
            ToMaster << CDKeyResponse;
            ToMaster << ClientType;
            ToMaster.Serialize(&Version, 4);
            ToMaster.Serialize(&Platform, 1);
            ToMaster << Language;
            ToMaster.Flush();
            Phase = 1;
        }
        else if (Phase == 1)
        {
            FString Reply;
            FromMaster << Reply;
            if (Reply == TEXT("APPROVED"))
            {
                ToMaster.Serialize(&QueryMode, 1);
                if (QueryMode == 0)
                    ToMaster << Owner->Query;
                ToMaster.Flush();
                Phase = 2;
            }
            else if (Reply == TEXT("UPGRADE"))
            {
                INT Version = 0;
                FromMaster.Serialize(&Version, 4);
                TArray<FString> Urls;
                FromMaster << Urls;
                FString Motd;
                FromMaster << Motd;
                WriteAutoPatchFile(Urls);
                Owner->delegateOnReceivedMOTDData(1, FString::Printf(TEXT("%d"), Version));
                Owner->delegateOnReceivedMOTDData(0, Motd);
                Owner->delegateOnQueryFinished(4, Version);
            }
            else if (Reply == TEXT("MSLIST"))
            {
                TArray<FString> Addresses;
                TArray<INT> Ports;
                FromMaster << Addresses;
                FromMaster << Ports;
                for (INT i = 0; i < 5; i++)
                {
                    Owner->MasterServerAddress[i] = i < Addresses.Num() ? Addresses[i] : FString();
                    Owner->MasterServerPort[i] = i < Ports.Num() ? Ports[i] : 0;
                }
                Owner->CurrentMasterServer = 0;
                Owner->SaveConfig(CPF_Config);
                Owner->delegateOnQueryFinished(1, 0);
            }
            else
            {
                const UBOOL bDenied = Reply == TEXT("DENIED");
                if (!bDenied)
                {
                    Owner->CurrentMasterServer++;
                    Owner->SaveConfig(CPF_Config);
                }
                Owner->delegateOnQueryFinished(!bDenied, 0);
            }
        }
        else if (Phase == 2)
        {
            if (QueryMode == 0)
            {
                FromMaster.Serialize(&ResultCount, 4);
                FromMaster.Serialize(&bCompressed, 1);
                Owner->ResultCount = ResultCount;
                if (ResultCount >= 1)
                {
                    Phase = 3;
                    continue;
                }
                Owner->delegateOnQueryFinished(3, 0);
                Close(0);
            }
            else if (QueryMode == 1)
            {
                FString Motd;
                INT Version = 0;
                FromMaster << Motd;
                FromMaster.Serialize(&Version, 4);
                Owner->delegateOnReceivedMOTDData(0, Motd);
                if (Version != 0)
                {
                    TArray<FString> Urls;
                    FromMaster << Urls;
                    WriteAutoPatchFile(Urls);
                    Owner->delegateOnReceivedMOTDData(2, FString::Printf(TEXT("%d"), Version));
                }
                Owner->delegateOnQueryFinished(3, 0);
                Close(0);
            }
        }
        else if (Phase == 3)
        {
            if (ResultsReceived < ResultCount)
            {
                ResultsReceived++;
                FServerResponseLine Line;
                memset(static_cast<void*>(&Line), 0, sizeof(Line));
                if (!bCompressed)
                {
                    FromMaster << Line;
                }
                else
                {
                    INT Ip = 0;
                    _WORD Port = 0;
                    _WORD QueryPort = 0;
                    FromMaster.Serialize(&Ip, 4);
                    FromMaster.Serialize(&Port, 2);
                    FromMaster.Serialize(&QueryPort, 2);
                    if (FromMaster.IsError())
                    {
                        Close(0);
                        return;
                    }
                    FromMaster << Line.ServerName;
                    if (Line.ServerName.Len() == 25)
                        Line.ServerName = Line.ServerName + TEXT("....");
                    if (FromMaster.IsError())
                    {
                        Close(0);
                        return;
                    }
                    FromMaster << Line.MapName;
                    if (FromMaster.IsError())
                    {
                        Close(0);
                        return;
                    }
                    FString GameKey;
                    FromMaster << GameKey;
                    BYTE Current = 0;
                    BYTE Max = 0;
                    FromMaster.Serialize(&Current, 1);
                    FromMaster.Serialize(&Max, 1);

                    const INT Dash = Line.MapName.InStr(TEXT("-"));
                    const UBOOL bPrefixed = Dash == 2 || Dash == 3;
                    if (GameKey == TEXT("0"))
                    {
                        Line.GameType = TEXT("xDeathMatch");
                        if (!bPrefixed)
                            Line.MapName = FString(TEXT("DM-")) + Line.MapName;
                    }
                    else if (GameKey == TEXT("1"))
                    {
                        Line.GameType = TEXT("xCTFGame");
                        if (!bPrefixed)
                            Line.MapName = FString(TEXT("CTF-")) + Line.MapName;
                    }
                    else if (GameKey == TEXT("2"))
                    {
                        Line.GameType = TEXT("xBombingRun");
                        if (!bPrefixed)
                            Line.MapName = FString(TEXT("BR-")) + Line.MapName;
                    }
                    else if (GameKey == TEXT("3"))
                    {
                        Line.GameType = TEXT("xTeamGame");
                        if (!bPrefixed)
                            Line.MapName = FString(TEXT("DM-")) + Line.MapName;
                    }
                    else if (GameKey == TEXT("4"))
                    {
                        Line.GameType = TEXT("xDoubleDom");
                        if (!bPrefixed)
                            Line.MapName = FString(TEXT("DOM-")) + Line.MapName;
                    }

                    FIpAddr Addr;
                    Addr.Addr = htonl(Ip);
                    Addr.Port = 0;
                    Line.IP = IpAddrString(Addr, 0);
                    Line.Port = Port;
                    Line.QueryPort = QueryPort;
                    Line.CurrentPlayers = Current;
                    Line.MaxPlayers = Max;
                }
                Owner->delegateOnReceivedServer(Line);
            }
            if (ResultsReceived == ResultCount)
            {
                Owner->delegateOnQueryFinished(3, 0);
                Close(0);
            }
        }
    }
}
