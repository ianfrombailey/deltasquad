#include "XGameClasses.h"

// the listing code was compiled out of the xbox: each commandlet reads a token, passes it to an empty call and exits.
static INT RunEmptyDump(const TCHAR* Parms)
{
    FString Token;
    ParseToken(Parms, Token, 0);
    GIsRequestingExit = 1;
    return 0;
}

INT UDumpWeaponListCommandlet::Main(const TCHAR* Parms) { return RunEmptyDump(Parms); }
INT UDumpGameListCommandlet::Main(const TCHAR* Parms) { return RunEmptyDump(Parms); }
INT UDumpMutatorListCommandlet::Main(const TCHAR* Parms) { return RunEmptyDump(Parms); }

// 0x000a941c. the only one of the four that reads two tokens.
INT UDumpMapListCommandlet::Main(const TCHAR* Parms)
{
    FString First, Second;
    ParseToken(Parms, First, 0);
    ParseToken(Parms, Second, 0);
    GIsRequestingExit = 1;
    return 0;
}
