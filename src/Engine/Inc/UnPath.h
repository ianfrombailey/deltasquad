#pragma once

#include "EngineClasses.h"

// builds the level's paths; GPathBuilder at 0x0047e770 on the xbox. only the members decompiled code uses are here.
struct FPathStats
{
    // vtable 0x003d9d8c, 0x000f3752
    virtual void Dump(FOutputDevice& Ar);

    INT GetAnchorCalls = 0;     // 0x10 in FPathBuilder
    INT InCurrentAnchor = 0;
    INT InCurrentLink = 0;
    INT InLinkFromAnchor = 0;
    INT AnchorSearches = 0;
    INT AnchorSearchHits = 0;
    INT AnchorFailures = 0;
    INT DeepestPath = 0;
    INT PeakOpenSize = 0;
    INT PeakExplored = 0;

    void NoteOpenSize(INT Size) { if (PeakOpenSize < Size) PeakOpenSize = Size; }
    void NoteFound(INT Explored, INT Depth)
    {
        if (PeakExplored < Explored)
            PeakExplored = Explored;
        if (DeepestPath < Depth)
            DeepestPath = Depth;
    }
};

class FPathBuilder
{
public:
    // 0x000f3838. name invented for the colors.
    FPathBuilder();

    FPathStats Stats;       // 0x0c
    AScout* Scout;          // 0x40
    ULevel* Level;          // 0x44
    // 0x4d. name taken from the pc's BuildOnTheFly(); while set, an actor whose nav point count changed rebuilds them
    BYTE    bBuildOnTheFly;
    BYTE    Unknown4C;      // 0x4c. while set, a new or moved node does not relink itself.
    BYTE    Unknown4E;      // 0x4e. node radii are adjusted as they are linked.

    // 0x000f3f33. finds or spawns the scout, with an AI controller, ready to test where paths can go.
    AScout* getScout();
};

extern FPathBuilder GPathBuilder;

// nav points in order of distance, up to 32. CT's name.
class FSortedPathList
{
public:
    ANavigationPoint* Path[32];
    INT Dist[32];
    INT numPoints;

    FSortedPathList() : numPoints(0) {}
    // 0x00143287
    void addPath(ANavigationPoint* Node, INT NewDist);
    // 0x00142f45. the nearest point the pawn can walk to from where it stands.
    ANavigationPoint* findStartAnchor(APawn* Searcher);
    // 0x001430c2. the nearest point with a clear line to Dest.
    ANavigationPoint* findBestEnd(APawn* Searcher, const FVector& Dest);
};

// the open list of a path search, a binary heap on cost so far plus estimate. the nodes keep the search's state.
struct FPathHeap
{
    ANavigationPoint* Goal = nullptr;
    TArray<ANavigationPoint*> Nodes;
    // 0x0047e770
    static INT Session;

    // 0x000f380e
    static UBOOL Less(const ANavigationPoint* A, const ANavigationPoint* B)
    {
        return B->FutureCost + B->cost < A->FutureCost + A->cost;
    }
    // 0x000f3d18, on the first Count nodes
    void SiftUp(INT Count)
    {
        if (Count <= 1)
            return;
        INT Hole = Count - 1;
        INT Parent = (Count - 2) / 2;
        ANavigationPoint* Node = Nodes[Hole];
        while (Less(Nodes[Parent], Node))
        {
            Nodes[Hole] = Nodes[Parent];
            Hole = Parent;
            if (Hole == 0)
                break;
            Parent = (Parent - 1) / 2;
        }
        Nodes[Hole] = Node;
    }
    // 0x000f432e
    void Start(ANavigationPoint* NewGoal)
    {
        Nodes.Empty(Nodes.Num());
        Goal = NewGoal;
        Session++;
    }
    // 0x000f4380
    void Push(ANavigationPoint* Node)
    {
        Nodes.AddItem(Node);
        SiftUp(Nodes.Num());
    }
    // 0x000f4227. the node's cost dropped, so it moves up from where it is.
    void Update(ANavigationPoint* Node)
    {
        for (INT i = 0; i < Nodes.Num(); i++)
            if (Nodes[i] == Node)
            {
                SiftUp(i + 1);
                return;
            }
    }
    // 0x000f4346, with the heap pop 0x000f41e7 and 0x000f3cab
    ANavigationPoint* Pop()
    {
        ANavigationPoint* Top = Nodes[0];
        const INT Count = Nodes.Num();
        if (Count > 1)
        {
            ANavigationPoint* Last = Nodes[Count - 1];
            const INT Rest = Count - 1;
            Nodes[Count - 1] = Top;
            INT Hole = 0;
            INT Child = 2;
            while (Child <= Rest)
            {
                if (Child == Rest || Less(Nodes[Child], Nodes[Child - 1]))
                    Child--;
                if (!Less(Last, Nodes[Child]))
                    break;
                Nodes[Hole] = Nodes[Child];
                Hole = Child;
                Child = Child * 2 + 2;
            }
            Nodes[Hole] = Last;
        }
        Nodes.Remove(Count - 1);
        return Top;
    }
    // 0x000f4ae9. reached over the link Spec, null for the first node.
    void Add(ANavigationPoint* Node, UReachSpec* Spec)
    {
        if (Node->PathSession == Session)
        {
            const INT NewCost = Spec->Start->cost + Node->ExtraCost + Spec->Distance;
            if (NewCost < Node->cost)
            {
                Node->cost = NewCost;
                Node->prevLink = Spec;
                if (Node->bOpen)
                    Update(Node);
                else
                    Push(Node);
            }
            return;
        }
        Node->PathSession = Session;
        const FLOAT ToGoal = (Node->Location - Goal->Location).Size();
        Node->bOpen = 1;
        Node->FutureCost = static_cast<INT>(static_cast<FLOAT>(Goal->ExtraCost) + ToGoal);
        Node->prevLink = Spec;
        Node->cost = Spec ? Spec->Start->cost + Node->ExtraCost + Spec->Distance : 0;
        Push(Node);
    }
};
