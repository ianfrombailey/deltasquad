#include "Core.h"
#include "Karma.h"

namespace
{
    // 0x0007d4db (name invented)
    MstBridgeBuffers* MstBridgeBuffersCreate(McdFramework* Framework)
    {
        MstBridgeBuffers* Buffers = static_cast<MstBridgeBuffers*>(MeMemory.Create(sizeof(MstBridgeBuffers)));
        Buffers->Framework = Framework;
        Buffers->TypeCount = Framework->GeometryTypeCount;
        Buffers->TMs = static_cast<FLOAT*>(MeMemory.CreateAligned(1000 * 16 * static_cast<INT>(sizeof(FLOAT)), 0x10));
        Buffers->TMSlots = static_cast<FLOAT***>(MeMemory.Create(1000 * static_cast<INT>(sizeof(FLOAT**))));
        Buffers->MaxTMs = 1000;
        Buffers->Buckets = static_cast<McdBatchItem**>(MeMemory.Create(Buffers->TypeCount * Buffers->TypeCount * static_cast<INT>(sizeof(McdBatchItem*))));
        Buffers->Items = static_cast<McdBatchItem*>(MeMemory.Create(0x100 * static_cast<INT>(sizeof(McdBatchItem))));
        Buffers->MaxItems = 0x100;
        Buffers->Pairs = static_cast<McdBatchPair*>(MeMemory.Create(1000 * static_cast<INT>(sizeof(McdBatchPair))));
        Buffers->MaxPairs = 1000;
        Buffers->ContactBuffers = static_cast<MstBridgeBuffer*>(MeMemory.Create(17 * sizeof(MstBridgeBuffer)));
        Buffers->ContactBufferCount = 17;
        for (INT i = 0; i < 17; i++)
        {
            Buffers->ContactBuffers[i].Contacts = static_cast<McdContact*>(MeMemory.Create(0x100 * static_cast<INT>(sizeof(McdContact))));
            Buffers->ContactBuffers[i].Max = 0x100;
        }
        return Buffers;
    }

    // 0x00189020
    void MstBridgeBuffersDestroy(MstBridgeBuffers* Buffers)
    {
        MeMemory.Destroy(Buffers->Buckets);
        MeMemory.DestroyAligned(Buffers->TMs);
        MeMemory.Destroy(Buffers->TMSlots);
        MeMemory.Destroy(Buffers->Items);
        MeMemory.Destroy(Buffers->Pairs);
        for (INT i = 0; i < 17; i++)
            MeMemory.Destroy(Buffers->ContactBuffers[i].Contacts);
        MeMemory.Destroy(Buffers->ContactBuffers);
        MeMemory.Destroy(Buffers);
    }

    // a pair of materials in either order picks one entry of the triangle
    MstMaterialPair* MstBridgeGetPair(MstBridge* Bridge, DWORD Material1, DWORD Material2)
    {
        const DWORD Max = static_cast<DWORD>(Bridge->MaxMaterials);
        if (Material1 > Max || Material2 > Max)
            return nullptr;
        const DWORD Low = Material1 < Material2 ? Material1 : Material2;
        const DWORD High = Material1 < Material2 ? Material2 : Material1;
        return &Bridge->Pairs[High - static_cast<INT>((Low + 1) * Low) / 2 + Max * Low];
    }
}

// 0x0018d3f0
void MstBridgeDestroy(MstBridge* Bridge)
{
    McdModelPairContainerDestroy(Bridge->ModelPairs);
    MstBridgeBuffersDestroy(Bridge->Buffers);
    MeMemory.Destroy(Bridge->Unknown14);
    MeMemory.Destroy(Bridge->Pairs);
    MeMemory.Destroy(Bridge);
}

// 0x0007f262
MstBridge* MstBridgeCreate(McdFramework* Framework, INT MaxMaterials)
{
    MstBridge* Bridge = static_cast<MstBridge*>(MeMemory.Create(sizeof(MstBridge)));
    if (!Bridge)
    {
        MeWarning(0, "MstBridgeCreate: Could not allocate memory for bridge.");
        return nullptr;
    }
    INT PairCount = (MaxMaterials + 1) * MaxMaterials / 2;
    Bridge->MaxMaterials = MaxMaterials;
    Bridge->Pairs = static_cast<MstMaterialPair*>(MeMemory.Create(PairCount * static_cast<INT>(sizeof(MstMaterialPair))));
    for (MstMaterialPair* Pair = Bridge->Pairs; PairCount; PairCount--, Pair++)
    {
        MdtContactParamsReset(&Pair->Params);
        Pair->IntersectCB = nullptr;
        Pair->PerPairCB = nullptr;
        Pair->PerContactCB = nullptr;
    }
    Bridge->MaterialCount = 1;
    Bridge->ModelPairs = McdModelPairContainerCreate(50);
    Bridge->Buffers = MstBridgeBuffersCreate(Framework);
    Bridge->Unknown18 = 50;
    Bridge->Unknown14 = MeMemory.Create(2000);
    return Bridge;
}

// 0x0018d700
void MstBridgeSetModelPairBufferSize(MstBridge* Bridge, INT Max)
{
    McdModelPairContainerDestroy(Bridge->ModelPairs);
    Bridge->ModelPairs = McdModelPairContainerCreate(Max);
}

// 0x0018d490
MdtContactParams* MstBridgeGetContactParams(MstBridge* Bridge, DWORD Material1, DWORD Material2)
{
    MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2);
    return Pair ? &Pair->Params : nullptr;
}

// 0x0018d6a0
void MstBridgeSetPerContactCB(MstBridge* Bridge, DWORD Material1, DWORD Material2, MstPerContactCB Fn)
{
    if (MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2))
        Pair->PerContactCB = Fn;
}

// 0x0018d640
void MstBridgeSetPerPairCB(MstBridge* Bridge, DWORD Material1, DWORD Material2, MstPerPairCB Fn)
{
    if (MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2))
        Pair->PerPairCB = Fn;
}

// 0x0018d560
MstPerContactCB MstBridgeGetPerContactCB(MstBridge* Bridge, DWORD Material1, DWORD Material2)
{
    MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2);
    return Pair ? Pair->PerContactCB : nullptr;
}

// 0x0018d4f0
MstPerPairCB MstBridgeGetPerPairCB(MstBridge* Bridge, DWORD Material1, DWORD Material2)
{
    MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2);
    return Pair ? Pair->PerPairCB : nullptr;
}

// 0x0018d5d0
MstIntersectCB MstBridgeGetIntersectCB(MstBridge* Bridge, DWORD Material1, DWORD Material2)
{
    MstMaterialPair* Pair = MstBridgeGetPair(Bridge, Material1, Material2);
    return Pair ? Pair->IntersectCB : nullptr;
}

// 0x0007dec1. name invented. the group for the pair's contacts, between the bodies its models follow, or null when
// neither has a body. a model without a body goes second.
MdtContactGroup* MstContactGroupCreate(MdtWorld* World, McdModelPair* Pair)
{
    const INT Key1 = static_cast<SWORD>(McdModelGetSortKey(Pair->Model1));
    const INT Key2 = static_cast<SWORD>(McdModelGetSortKey(Pair->Model2));
    MdtBody* Body1 = McdModelGetBody(Pair->Model1);
    MdtBody* Body2 = McdModelGetBody(Pair->Model2);
    if (!Body1 && !Body2)
        return nullptr;
    if (Body1 == Body2)
    {
        MeFatalError(0, "Attempt to create contact group between two collision models with the same dynamics body. You "
            "should disable collisions between such models in theMcdSpace.");
        return nullptr;
    }
    MdtContactGroup* Group = MdtContactGroupCreate(World);
    if (!Group)
    {
        MeFatalError(0, "Constraint pool too small during Mcd->Mdt ContactGroup creation.");
        return nullptr;
    }
    if (Body1)
    {
        MdtConstraintSetBodies(&Group->Base, Body1, Body2);
        MdtConstraintSetSortKey(&Group->Base, -(Key1 * 0x8000 + Key2));
        Group->Swapped = 0;
    }
    else
    {
        MdtConstraintSetBodies(&Group->Base, Body2, nullptr);
        MdtConstraintSetSortKey(&Group->Base, -(Key2 * 0x8000 + Key1));
        Group->Swapped = 1;
    }
    MdtContactGroupSetPair(Group, Pair);
    Pair->ContactGroup = Group;
    return Group;
}

// 0x0007de35. name invented. copies a collision contact into a dynamics contact; Swapped turns the normal around.
void MstSetContact(MdtContact* DynamicContact, const McdContact* Contact, const MdtContactParams* Params, UBOOL Swapped)
{
    if (Swapped)
        MdtContactSetNormal(DynamicContact, 0.f - Contact->Normal[0], 0.f - Contact->Normal[1], 0.f - Contact->Normal[2]);
    else
        MdtContactSetNormal(DynamicContact, Contact->Normal[0], Contact->Normal[1], Contact->Normal[2]);
    MdtContactSetPosition(DynamicContact, Contact->Position[0], Contact->Position[1], Contact->Position[2]);
    MdtContactSetPenetration(DynamicContact, 0.f - Contact->Separation);
    MdtContactSetParams(DynamicContact, Params);
}

// 0x001b3500. ends the pairs that stopped touching (their contact groups go too) and starts the new ones. the space,
// world and bridge are not used.
void MstHandleTransitions(McdModelPairContainer* Pairs, McdSpace* Space, MdtWorld* World, MstBridge* Bridge)
{
    for (INT i = 0; i < Pairs->GoodbyeEnd; i++)
    {
        if (MdtContactGroup* Group = Pairs->Array[i]->ContactGroup)
        {
            MdtContactGroupReset(Group);
            MdtContactGroupDestroy(Group);
            Pairs->Array[i]->ContactGroup = nullptr;
        }
    }
    McdGoodbyeEach(Pairs);
    for (INT i = Pairs->HelloFirst; i < Pairs->HelloEnd; i++)
    {
        McdModelPair* Pair = Pairs->Array[i];
        const SWORD Key1 = static_cast<SWORD>(McdModelGetSortKey(Pair->Model1));
        const SWORD Key2 = static_cast<SWORD>(McdModelGetSortKey(Pair->Model2));
        if (static_cast<BYTE>(McdModelGetGeometry(Pair->Model1)->TypeId) == static_cast<BYTE>(McdModelGetGeometry(Pair->Model2)->TypeId)
            && Key2 < Key1)
        {
            McdModel* Model = Pair->Model1;
            Pair->Model1 = Pair->Model2;
            Pair->Model2 = Model;
        }
        McdHello(Pair);
    }
}

// 0x0018d430. takes the space's pairs a container at a time until it has them all.
void MstBridgeUpdateContacts(MstBridge* Bridge, McdSpace* Space, MdtWorld* World)
{
    McdSpaceEndChanges(Space);
    McdSpacePairIterator It;
    McdSpacePairIteratorBegin(Space, &It);
    UBOOL More;
    do
    {
        McdModelPairContainerReset(Bridge->ModelPairs);
        More = McdSpaceGetPairs(Space, &It, Bridge->ModelPairs);
        MstHandleTransitions(Bridge->ModelPairs, Space, World, Bridge);
    }
    while (More);
    McdSpaceBeginChanges(Space);
}
