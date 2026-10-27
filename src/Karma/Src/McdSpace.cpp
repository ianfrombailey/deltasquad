#include "Core.h"
#include "Karma.h"

// the sweep and prune space. the game never makes one; these are the parts the binary keeps.

namespace
{
    void McdSpaceUnlink(McdSpaceLink* Link)
    {
        Link->Next->Prev = Link->Prev;
        Link->Prev->Next = Link->Next;
        Link->Prev = Link;
        Link->Next = Link;
    }

    INT McdPairHashIndex(McdSpacePairHash* Hash, INT Key)
    {
        return ((Key >> 16) ^ (Key & 0xffff)) & (Hash->Size - 1);
    }

    // where the state of the pair of slots Low < High is, as a nibble index
    INT McdSpacePairIndex(McdSpace* Space, INT Low, INT High)
    {
        return High - ((Low + 2) * (Low + 1) >> 1) + Space->MaxModels * Low;
    }

    BYTE McdSpaceGetPairState(McdSpace* Space, INT Index)
    {
        return (Space->PairStates[Index >> 1] >> ((Index & 1) << 2)) & 0xf;
    }

    void McdSpaceClearPairState(McdSpace* Space, INT Index)
    {
        BYTE& State = Space->PairStates[Index >> 1];
        State &= static_cast<BYTE>(0xf0 >> ((Index & 1) << 2));
    }

    // 0x001d2ab0. takes the node with the key out of its bucket's chain and returns it.
    McdSpacePairNode* McdPairHashRemove(McdSpacePairHash* Hash, INT Key)
    {
        for (McdSpacePairNode** Slot = &Hash->Buckets[McdPairHashIndex(Hash, Key)]; *Slot; Slot = &(*Slot)->HashNext)
        {
            if ((*Slot)->Key == Key)
            {
                McdSpacePairNode* Node = *Slot;
                *Slot = Node->HashNext;
                return Node;
            }
        }
        return nullptr;
    }

    // 0x001d2af0. fills the container from the hash: goodbyes from the front, the rest from the back, then sorts the
    // back so the hellos come before the staying pairs. false once the hash has been walked to the end.
    UBOOL McdPairManagerGetPairs(McdSpacePairManager* Manager, McdSpacePairIterator* It, McdModelPairContainer* Pairs)
    {
        Pairs->GoodbyeFirst = 0;
        Pairs->GoodbyeEnd = 0;
        Pairs->HelloFirst = Pairs->Size;
        Pairs->StayingEnd = Pairs->Size;
        McdSpacePairNode* Node = nullptr;
        for (INT Count = 0; Count < Pairs->Size; Count++)
        {
            McdSpacePairHash* Hash = Manager->Hash;
            Node = It->Node;
            if (!Node)
            {
                It->Bucket++;
                while (It->Bucket < Hash->Size && !Hash->Buckets[It->Bucket])
                    It->Bucket++;
                if (It->Bucket == Hash->Size)
                {
                    Node = nullptr;
                    break;
                }
                Node = Hash->Buckets[It->Bucket];
            }
            It->Node = Node->HashNext;
            if (Node->Pair->State == 3)
                Pairs->Array[Pairs->GoodbyeEnd++] = Node->Pair;
            else
                Pairs->Array[--Pairs->HelloFirst] = Node->Pair;
        }
        INT End = Pairs->Size;
        for (INT i = Pairs->HelloFirst; i < End; i++)
        {
            if (Pairs->Array[i]->State != 2)
                continue;
            while (i < End)
            {
                End--;
                if (Pairs->Array[End]->State == 1)
                    break;
            }
            McdModelPair* Pair = Pairs->Array[End];
            Pairs->Array[End] = Pairs->Array[i];
            Pairs->Array[i] = Pair;
        }
        Pairs->HelloEnd = End;
        return Node != nullptr;
    }

    // 0x001d2c00. a pair that just said hello is dropped at once; a staying pair goes on the goodbye list. false for
    // a pair already saying goodbye.
    UBOOL McdPairManagerRemove(McdSpacePairManager* Manager, McdModel* Model1, McdModel* Model2)
    {
        const INT Index1 = Model1->SpaceIndex;
        const INT Index2 = Model2->SpaceIndex;
        const INT Key = Index1 < Index2 ? Index1 << 16 | Index2 : Index2 << 16 | Index1;
        McdSpacePairHash* Hash = Manager->Hash;
        McdSpacePairNode* Node = Hash->Buckets[McdPairHashIndex(Hash, Key)];
        if (!Node)
            return 1;
        while (Node->Key != Key)
        {
            Node = Node->HashNext;
            if (!Node)
                return 1;
        }
        if (Node->Pair->State == 1)
        {
            McdPairHashRemove(Hash, Key);
            Node->Link.Next->Prev = Node->Link.Prev;
            Node->Link.Prev->Next = Node->Link.Next;
            MePools.PutStruct(Manager->PairPool, Node->Pair);
            MePools.PutStruct(Manager->NodePool, Node);
            return 1;
        }
        if (Node->Pair->State != 2)
            return 0;
        McdSpaceLink* Head = &Manager->Goodbyes.Link;
        Node->Link.Next = Head->Next;
        Node->Link.Prev = Head;
        Head->Next->Prev = &Node->Link;
        Node->Link.Prev->Next = &Node->Link;
        Node->Pair->State = 3;
        return 1;
    }

    // 0x001d2d00. the goodbyes are freed and the hellos become staying pairs.
    void McdPairManagerFlush(McdSpacePairManager* Manager)
    {
        McdSpaceLink* Goodbyes = &Manager->Goodbyes.Link;
        for (McdSpaceLink* Link = Goodbyes->Next; Link != Goodbyes;)
        {
            McdSpacePairNode* Node = reinterpret_cast<McdSpacePairNode*>(Link);
            Link = Link->Next;
            McdPairHashRemove(Manager->Hash, Node->Key);
            MePools.PutStruct(Manager->PairPool, Node->Pair);
            MePools.PutStruct(Manager->NodePool, Node);
        }
        Goodbyes->Next = Goodbyes;
        Goodbyes->Prev = Goodbyes;
        McdSpaceLink* Hellos = &Manager->Hellos.Link;
        for (McdSpaceLink* Link = Hellos->Next; Link != Hellos; Link = Link->Next)
            reinterpret_cast<McdSpacePairNode*>(Link)->Pair->State = 2;
        Hellos->Next = Hellos;
        Hellos->Prev = Hellos;
    }

    McdSpaceEntry* McdSweepSpaceGetEntry(McdSpace* Space, INT Index)
    {
        if (Index < 0 || Index >= Space->MaxModels)
            return nullptr;
        McdSpaceEntry* Entry = &Space->Entries[Index];
        return Entry->Index == Index ? Entry : nullptr;
    }

    // 0x001d2db0. a slot is never paired with itself.
    UBOOL McdSweepSpacePairIsEnabled(McdSpace* Space, INT Index1, INT Index2)
    {
        if (Index1 == Index2)
            return 0;
        const INT Index = McdSpacePairIndex(Space, Min(Index1, Index2), Max(Index1, Index2));
        return !(McdSpaceGetPairState(Space, Index) >> 2 & 1);
    }

    // 0x001d2e30. the goodbyes are freed and the slots removed since the last call can be used again.
    UBOOL McdSweepSpaceBeginChanges(McdSpace* Space)
    {
        McdPairManagerFlush(Space->Pairs);
        while (--Space->RemovedCount >= 0)
            Space->FreeSlots[Space->FreeCount++] = Space->RemovedSlots[Space->RemovedCount];
        Space->RemovedCount = 0;
        Space->ChangesOpen = 1;
        return 1;
    }

    // 0x001d2e80
    UBOOL McdSweepSpaceEndChanges(McdSpace* Space)
    {
        Space->ChangesOpen = 0;
        return 1;
    }

    // 0x001d2e90. an active slot is on the active list.
    UBOOL McdSweepSpaceSetActive(McdSpace* Space, INT Index, BYTE Active)
    {
        McdSpaceEntry* Entry = McdSweepSpaceGetEntry(Space, Index);
        if (!Entry)
            return 0;
        if (Active == Entry->Active)
            return 1;
        if (Active)
        {
            Entry->Active = 1;
            McdSpaceLink* Head = &Space->ActiveList;
            Entry->Link.Prev = Head;
            Entry->Link.Next = Head->Next;
            Head->Next = &Entry->Link;
            Entry->Link.Next->Prev = &Entry->Link;
        }
        else
        {
            Entry->Active = 0;
            McdSpaceUnlink(&Entry->Link);
        }
        return 1;
    }

    // 0x001d2f10. takes the slot's ends off the axes, ends its pairs and frees the slot at the next BeginChanges.
    // true even for a bad index.
    UBOOL McdSweepSpaceRemove(McdSpace* Space, INT Index)
    {
        McdSpaceEntry* Entry = McdSweepSpaceGetEntry(Space, Index);
        if (!Entry)
            return 1;
        if (Entry->Active)
        {
            Entry->Active = 0;
            McdSpaceUnlink(&Entry->Link);
        }
        for (INT Axis = 0; Axis < 3; Axis++)
        {
            McdSpaceUnlink(&Entry->Ends[Axis][0].Link);
            McdSpaceUnlink(&Entry->Ends[Axis][1].Link);
        }
        for (INT i = 0; i < Index; i++)
        {
            const INT Pair = McdSpacePairIndex(Space, i, Index);
            if (McdSpaceGetPairState(Space, Pair) == Space->PairedState)
                McdPairManagerRemove(Space->Pairs, Space->Entries[i].Model, Entry->Model);
            McdSpaceClearPairState(Space, Pair);
        }
        for (INT i = Index + 1; i < Space->MaxModels; i++)
        {
            const INT Pair = McdSpacePairIndex(Space, Index, i);
            if (McdSpaceGetPairState(Space, Pair) == Space->PairedState)
                McdPairManagerRemove(Space->Pairs, Entry->Model, Space->Entries[i].Model);
            McdSpaceClearPairState(Space, Pair);
        }
        // never set here, it was cleared above
        if (Entry->Active)
        {
            Entry->Link.Next->Prev = Entry->Link.Prev;
            Entry->Link.Prev->Next = Entry->Link.Next;
            Entry->Link.Prev = &Entry->Link;
            Entry->Link.Next = &Entry->Link;
        }
        Space->RemovedSlots[Space->RemovedCount++] = Entry->Index;
        Entry->Index = -1;
        Entry->Model = nullptr;
        return 1;
    }

    // 0x001d2e20
    UBOOL McdSweepSpaceGetPairs(McdSpace* Space, McdSpacePairIterator* It, McdModelPairContainer* Pairs)
    {
        return McdPairManagerGetPairs(Space->Pairs, It, Pairs);
    }
}

// 0x001b1680. the space stops moving the model's box.
UBOOL McdSpaceFreezeModel(McdModel* Model)
{
    return McdSweepSpaceSetActive(Model->Space, Model->SpaceIndex, 0);
}

// 0x001b16a0
UBOOL McdSpaceUnfreezeModel(McdModel* Model)
{
    return McdSweepSpaceSetActive(Model->Space, Model->SpaceIndex, 1);
}

// 0x001b16c0
void McdSpacePairIteratorBegin(McdSpace* Space, McdSpacePairIterator* It)
{
    It->Bucket = -1;
    It->Node = nullptr;
}

// 0x001b16e0, a jump to 0x001d2e20. true when the container filled before the last pair.
UBOOL McdSpaceGetPairs(McdSpace* Space, McdSpacePairIterator* It, McdModelPairContainer* Pairs)
{
    return McdSweepSpaceGetPairs(Space, It, Pairs);
}

// 0x001b16f0
UBOOL McdSpaceRemoveModel(McdModel* Model)
{
    if (!Model->Space || !McdSweepSpaceRemove(Model->Space, Model->SpaceIndex))
        return 0;
    Model->Space = nullptr;
    Model->SpaceIndex = -1;
    return 1;
}

// 0x001b1730
UBOOL McdSpacePairIsEnabled(McdModel* Model1, McdModel* Model2)
{
    return McdSweepSpacePairIsEnabled(Model1->Space, Model1->SpaceIndex, Model2->SpaceIndex);
}

// 0x001b1750
UBOOL McdSpaceBeginChanges(McdSpace* Space)
{
    return McdSweepSpaceBeginChanges(Space);
}

// 0x001b1760
UBOOL McdSpaceEndChanges(McdSpace* Space)
{
    return McdSweepSpaceEndChanges(Space);
}
