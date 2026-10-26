#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Core.h"
#include "Karma.h"

namespace
{
    // an internal collision error: what to do (0 fatal, 1 warning, 2 info) and how often to say so (names invented)
    struct McdErrorEntry
    {
        SWORD       Code;
        SWORD       Action;
        SWORD       Count;
        const char* Message;
    };

    // 0x004327e0. the counts are never lowered.
    McdErrorEntry McdErrors[] = {
        { 0, 0, 5, "" },
        { 1, 0, 5, "" },
        { 2, 0, 5, "Your evaluation version of the Collision library has timed out.\nPlease contact MathEngine for a full development version.\n" },
        { 3, 0, 5, "Function called with null pointer as argument " },
        { 4, 0, 5, "object not of correct derived type: expecting object of type " },
        { 5, 0, 5, "Allocation failed for object of type: " },
        { 6, 0, 5, "Assertion failed: " },
        { 7, 1, 5, "Invalid use of McdModelSetTransform(),: This McdModel's transform is automatically updated from a MdtBody transform " },
        { 8, 0, 5, "Invalid McdModelID." },
        { 9, 0, 5, "Invalid McdSpaceID." },
        { 10, 0, 5, "Invalid McdGeometryID." },
        { 11, 0, 5, "Invalid McdSpacePairID." },
        { 12, 0, 5, "Invalid McdModelPair pointer." },
        { 13, 0, 5, "Invalid McdIntersectResult pointer." },
        { 14, 0, 5, "McdModelPair contains null model pointer(s),." },
        { 15, 0, 5, "Invalid McdDtBridgeID." },
        { 16, 0, 5, "Invalid McdRwWorldID." },
        { 17, 0, 5, "Invalid McdRwBSPID." },
        { 18, 0, 5, "Expected non null transform pointer." },
        { 19, 0, 5, "SpaceUpdate called on unbuilt space.  Invoke SpaceBuild()," },
        { 20, 0, 5, "Attempt to SetBody(), without Initializing dynamics bridge (BridgeInit(),)," },
        { 21, 0, 5, "Failed to register new geometry type. Ensure sufficient number of geometries in McdInit()." },
        { 22, 0, 5, "Invalid Intersect Result. Output contact array pointer must exist." },
        { 23, 0, 5, "Invalid Intersect Request (%s),." },
        { 24, 0, 5, "Out of memory for McdModelPairs in McdSpace. Resizing not implemented. Please use a larger number or pairs in McdAxisSortCreate." },
        { 25, 1, 5, "Ran out of memory for PairData objects." },
        { 26, 1, 5, "Ran out of contact in pool, a larger buffer can be set using the function McdIntersectSetContactBufferSize(size), " },
        { 27, 1, 5, "No memory for adding more triangles - McdTriangleMeshAddTriangle()," },
        { 28, 1, 5, "Degenerate triangle, ignored - by McdTriangleMeshAddTriangle()," },
        { 29, 0, 5, "TriangleMesh is not built - the function McdTriangleMeshBuild(mesh), shoud be called." },
        { 30, 1, 5, "No intersection function available for this pair combination. Pair will be ignored. This could also be due to an invalid Request for the given pair: " },
        { 31, 1, 5, "Invalid Request " },
        { 32, 1, 5, "Attempt to register an interaction involving an unregistered geometry type. Interaction ignored. Pair combination was " },
        { 33, 1, 5, "Attempt to find an interaction involving an unregistered geometry type. Empty interaction will be used for debug version, but release version will produce undefined behaviour." },
        { 34, 1, 5, "Unimplemented case in McdSafeTime in " },
        { 35, 1, 5, "Attempt to register an interaction involving an invalid geometry type. Failure to register geometry type before registering interactions?" },
        { 36, 1, 5, "Attempt to use a state-modification function while McdSpaceIsChanging() is false. Call McdSpaceBeginChanges() first. Function name: " },
        { 37, 1, 5, "Attempt to use a state-query function while McdSpaceIsChanging() is true. Call McdSpaceEndChanges() first. Function name: " },
        { 38, 0, 5, "No error" },
    };

    // 0x001b3400. reports error Code from Table, ending at code 38.
    void McdError(const McdErrorEntry* Table, INT Code, const char* Detail, const char* Function, const char* File, INT Line)
    {
        const McdErrorEntry* Entry = Table;
        while (Entry->Code != 0x26 && Entry->Code != Code)
            Entry++;
        char Text[0x200] = {};
        const char* Message = Code > 0 && Code < 0x26 ? Entry->Message : "Undefined Internal Error";
        if (Entry->Count <= 0)
            return;
        snprintf(Text, sizeof(Text), "Mcd function %s (in file %s at line %d): %s%s", Function, File, Line, Message, Detail);
        if (Entry->Count == 1)
            strncat(Text, "[This message will not be repeated again!]\n", sizeof(Text) - strlen(Text) - 1);
        switch (Entry->Action)
        {
        case 0:
            MeFatalError(0, "%s", Text);
            abort();
        case 1:
            MeWarning(0, "%s", Text);
            break;
        case 2:
            MeInfo(0, "%s", Text);
            break;
        }
    }
}

// 0x001b33f0
const char* McdGetVersion()
{
    return "1.2.1 (build 631)";
}

// 0x0018ca50
McdFramework* McdInit(INT GeometryTypeMaxCount, INT ModelCount, INT Unknown3, FLOAT Scale)
{
    McdFramework* Framework = static_cast<McdFramework*>(MeMemory.Create(sizeof(McdFramework)));
    Framework->Hooks = nullptr;
    Framework->Version = McdGetVersion();
    // nine built-in types come first
    Framework->GeometryTypeCount = GeometryTypeMaxCount + 9;
    Framework->RegisteredTypes = 0;
    Framework->Types = static_cast<McdGeometryType*>(MeMemory.Create(Framework->GeometryTypeCount * sizeof(McdGeometryType)));
    memset(Framework->Types, 0, Framework->GeometryTypeCount * sizeof(McdGeometryType));
    MePools.Init(&Framework->ModelPool, ModelCount, sizeof(McdModel), 0);
    MePools.Init(&Framework->InstancePool, Unknown3, sizeof(McdGeometryInstance), 0);
    const INT InteractionCount = Framework->GeometryTypeCount * Framework->GeometryTypeCount;
    Framework->Interactions = static_cast<McdInteraction*>(MeMemory.Create(InteractionCount * sizeof(McdInteraction)));
    memset(Framework->Interactions, 0, InteractionCount * sizeof(McdInteraction));
    Framework->PairHello = nullptr;
    Framework->ConvexCachePool.PoolType = 0;
    Framework->Unknown84 = static_cast<INT*>(MeMemory.Create(2 * sizeof(INT)));
    Framework->Unknown84[0] = 4;
    Framework->Unknown84[1] = 0;
    Framework->DefaultPadding = Scale * 0.005f;
    Framework->DefaultRequest = Framework->Unknown84;
    Framework->Geometries = nullptr;
    Framework->Models = nullptr;
    Framework->ModelCount = 0;
    Framework->GeometryCount = 0;
    Framework->Scale = Scale;
    return Framework;
}

// 0x0018cb60. runs each hook, then frees the pools and tables.
void McdTerm(McdFramework* Framework)
{
    for (McdFrameworkHook* Hook = Framework->Hooks; Hook; Hook = Hook->Next)
        reinterpret_cast<void (*)(McdFramework*)>(Hook->Fn)(Framework);
    if (Framework->ConvexCachePool.PoolType)
        MePools.Destroy(&Framework->ConvexCachePool);
    Framework->GeometryTypeCount = 0;
    MePools.Destroy(&Framework->ModelPool);
    MePools.Destroy(&Framework->InstancePool);
    MeMemory.Destroy(Framework->Unknown84);
    MeMemory.Destroy(Framework->Types);
    MeMemory.Destroy(Framework->Interactions);
    // only the first hook is freed
    if (Framework->Hooks)
        MeMemory.Destroy(Framework->Hooks);
    MeMemory.Destroy(Framework);
}

// 0x0018cc50
void McdGeometryRegisterType(McdFramework* Framework, SWORD TypeId, const char* Name, void (*Destroy)(void*),
    void (*GetAABB)(void*, void*, void*), void (*GetBSphere)(void*, void*, void*), void (*MaximumPoint)(void*, void*, void*),
    SWORD (*GetMassProperties)(void*, void*, void*, void*), void (*DebugDraw)(void*, void*, void*))
{
    if (Framework->GeometryTypeCount <= TypeId)
        McdError(McdErrors, 0x15, " in McdGeometryRegisterType.", "McdGeometryRegisterType", "McdFrame.cpp", 399);
    McdGeometryType& Type = Framework->Types[TypeId];
    Type.Registered = 1;
    Type.Destroy = Destroy;
    Type.GetAABB = GetAABB;
    Type.GetBSphere = GetBSphere;
    Type.MaximumPoint = MaximumPoint;
    Type.GetMassProperties = GetMassProperties;
    Type.DebugDraw = DebugDraw;
    Type.Name = Name;
    Framework->RegisteredTypes++;
}

// 0x0018cdc0
void McdFrameworkSetLineSegIntersect(McdFramework* Framework, INT TypeId,
    INT (*Fn)(McdModel* Model, const FLOAT* P0, const FLOAT* P1, McdLineSegResult* Result))
{
    Framework->Types[TypeId].LineSegIntersect = Fn;
}

// 0x0018ccf0. the reversed pair gets the same entry marked as swapped.
void McdFrameworkSetInteraction(McdFramework* Framework, INT TypeA, INT TypeB, const McdInteraction* Interaction)
{
    McdInteraction& Entry = Framework->Interactions[Framework->GeometryTypeCount * TypeB + TypeA];
    Entry = *Interaction;
    Entry.Swapped = 0;
    if (TypeA != TypeB)
    {
        McdInteraction& Reversed = Framework->Interactions[Framework->GeometryTypeCount * TypeA + TypeB];
        Reversed = *Interaction;
        Reversed.Swapped = 1;
    }
}

// 0x0018cbf0
void McdFrameworkAddHook(McdFramework* Framework, void (*Fn)())
{
    McdFrameworkHook* Hook = static_cast<McdFrameworkHook*>(MeMemory.Create(sizeof(McdFrameworkHook)));
    Hook->Fn = Fn;
    Hook->Next = Framework->Hooks;
    Framework->Hooks = Hook;
}

// 0x0018cc40
INT* McdFrameworkGetDefaultRequestPtr(McdFramework* Framework)
{
    return Framework->DefaultRequest;
}

// 0x0018cc10
const char* McdFrameworkGetTypeName(McdFramework* Framework, INT TypeId)
{
    if (TypeId < 0 || TypeId >= Framework->GeometryTypeCount || !Framework->Types[TypeId].Registered)
        return "UnregisteredGeometryType";
    return Framework->Types[TypeId].Name;
}

// 0x0018cd80
UBOOL McdFrameworkGetInteractionWarned(McdFramework* Framework, INT TypeA, INT TypeB)
{
    return Framework->Interactions[Framework->GeometryTypeCount * TypeB + TypeA].Warned;
}

// 0x0018cda0
void McdFrameworkSetInteractionWarned(McdFramework* Framework, INT TypeA, INT TypeB, UBOOL Warned)
{
    Framework->Interactions[Framework->GeometryTypeCount * TypeB + TypeA].Warned = Warned;
}
