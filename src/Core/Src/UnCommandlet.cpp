#include "Core.h"

IMPLEMENT_CLASS(UCommandlet, Core)
IMPLEMENT_CLASS(UHelloWorldCommandlet, Core)

// 0x00024d14
void UCommandlet::execMain(FFrame& Stack, RESULT_DECL)
{
    FString Parms;
    Stack.Step(Stack.Object, &Parms);
    P_FINISH;
    *static_cast<INT*>(Result) = Main(*Parms);
}

FNativeEntry GCommandletNatives[] =
{
    { TEXT("Main"), { static_cast<Native>(&UCommandlet::execMain) }, 0 },
    { nullptr, { nullptr }, 0 },
};
IMPLEMENT_NATIVE_TABLE(UCommandlet, GCommandletNatives)

// 0x00022fd0. faithful: on the xbox this slot holds a thunk that jumps through the same slot, so an unimplemented commandlet never returns.
INT UCommandlet::Main(const TCHAR* Parms)
{
    return Main(Parms);
}
