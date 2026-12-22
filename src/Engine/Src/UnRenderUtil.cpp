#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnRenderUtil.h"

#include <cmath>
#include <cstring>

UBOOL GSwapRedBlue = 0;
UBOOL GPortLayoutLog = -1;
UBOOL GPortControlsOnly = 0;

FCanvasUtil::FCanvasUtil(FLOAT Width, FLOAT Height, FRenderInterface* InRI)
{
    SetupCanvas(Width, Height, InRI);
}

FCanvasUtil::FCanvasUtil(FBaseTexture* RenderTarget, FRenderInterface* InRI)
{
    SetupCanvas(static_cast<FLOAT>(RenderTarget->GetWidth()), static_cast<FLOAT>(RenderTarget->GetHeight()), InRI);
}

FCanvasUtil::~FCanvasUtil()
{
    Flush();
}

// 0x00155ee1. points the canvas at a render interface and a target size, and clears the batch state.
void FCanvasUtil::SetupCanvas(FLOAT Width, FLOAT Height, FRenderInterface* InRI)
{
    RI = InRI;
    // canvas pixels to clip space, with pixel centres on texel centres
    CanvasToScreen = FTranslationMatrix(FVector(Width * -0.5f - 0.5f, Height * -0.5f - 0.5f, 0.f))
        * FScaleMatrix(FVector(2.f / Width, -2.f / Height, 1.f));
    ScreenToCanvas = CanvasToScreen.Inverse();
    CacheId = MakeCacheId(RRT_VertexStream);
    InvIconCanvasWidth = 1.f / 800.f;
    Material = NULL;
    NumPrimitives = 0;
    InvIconCanvasHeight = 1.f / 600.f;
    bCurvedSurface = 0;
    PrimitiveType = PT_LineList;
    bCubemap = 0;
    IconZ = 1.f;
    IconColor = FColor(255, 255, 255, 255);
}

// 0x00156658
void FCanvasUtil::SetupCanvas(FBaseTexture* RenderTarget, FRenderInterface* InRI)
{
    SetupCanvas(static_cast<FLOAT>(RenderTarget->GetWidth()), static_cast<FLOAT>(RenderTarget->GetHeight()), InRI);
}

// port: a layout width at least the screen's turns re-anchoring off. the blocks come from the last presented frame
// (PortTakeSkip), not from the frame counter, which turns over partway through a frame's 2D and so would build them
// from part of it, a different part each time.
void FCanvasUtil::PortSetLayout(FLOAT LayoutW, FLOAT ScreenW)
{
    PortEndDraw();
    PortLayoutW = LayoutW < ScreenW - 0.5f ? LayoutW : 0.f;
    PortScreenW = ScreenW;
}

// port: the pieces collected so far join into blocks
void FCanvasUtil::PortBuildBlocks()
{
    const INT Num = PortPieces.Num();
    TArray<INT> Parent;
    Parent.Add(Num);
    for (INT i = 0; i < Num; i++)
        Parent[i] = i;
    const auto Root = [&](INT i)
    {
        while (Parent[i] != i)
            i = Parent[i] = Parent[Parent[i]];
        return i;
    };
    const FLOAT Touch = 2.f;
    for (INT i = 0; i < Num; i++)
        for (INT j = i + 1; j < Num; j++)
        {
            const FPortRect& A = PortPieces[i];
            const FPortRect& B = PortPieces[j];
            if (A.Layer == B.Layer && A.X1 <= B.X2 + Touch && B.X1 <= A.X2 + Touch && A.Y1 <= B.Y2 + Touch && B.Y1 <= A.Y2 + Touch)
                Parent[Root(i)] = Root(j);
            // in a menu, pieces close together on one text row (a button's icon and label, labels in a row) stay together
            else if (A.Layer == 1 && B.Layer == 1)
            {
                const FLOAT HA = A.Y2 - A.Y1;
                const FLOAT HB = B.Y2 - B.Y1;
                const FLOAT Overlap = Min(A.Y2, B.Y2) - Max(A.Y1, B.Y1);
                const FLOAT Gap = Max(B.X1 - A.X2, A.X1 - B.X2);
                // pieces of very different heights (a button beside a panel's frame) are not one row. a quarter let the
                // mission screen's start button join the picture panel's edge at the vita's scale.
                if (Overlap >= Min(HA, HB) * 0.5f && Gap <= Max(HA, HB) * 3.f && Min(HA, HB) >= Max(HA, HB) * 0.5f)
                    Parent[Root(i)] = Root(j);
                else
                {
                    // an option's arrow (a square a few percent of the screen) and the box beside it, a short step apart whatever the
                    // box's own height: without this the sound, graphics and hud menus' labels with their left arrows, boxes and
                    // right arrows were three blocks, each moved its own way on a wide screen
                    const FLOAT WA = A.X2 - A.X1;
                    const FLOAT WB = B.X2 - B.X1;
                    const UBOOL bASquare = Abs(WA - HA) <= HA * 0.1f && HA >= PortLayoutW * 0.02f && HA <= PortLayoutW * 0.05f;
                    const UBOOL bBSquare = Abs(WB - HB) <= HB * 0.1f && HB >= PortLayoutW * 0.02f && HB <= PortLayoutW * 0.05f;
                    if (((bASquare && !A.bString) || (bBSquare && !B.bString)) && !(A.bString && B.bString) && Gap >= 0.f && Gap <= PortLayoutW * 0.012f
                        && Overlap >= Min(HA, HB) * 0.3f)
                        Parent[Root(i)] = Root(j);
                }
            }
        }
    // a caption or column header just above or below a piece that spans it belongs with that piece, unless either is
    // part of a stretched block
    TArray<FLOAT> RootW;
    RootW.Add(Num);
    {
        TArray<FPortRect> Ext;
        Ext.Add(Num);
        for (INT i = 0; i < Num; i++)
            Ext[i] = {1e30f, 1e30f, -1e30f, -1e30f};
        for (INT i = 0; i < Num; i++)
        {
            FPortRect& E = Ext[Root(i)];
            E.X1 = Min(E.X1, PortPieces[i].X1);
            E.X2 = Max(E.X2, PortPieces[i].X2);
        }
        for (INT i = 0; i < Num; i++)
            RootW[i] = Ext[Root(i)].X2 - Ext[Root(i)].X1;
    }
    for (INT i = 0; i < Num; i++)
        for (INT j = i + 1; j < Num; j++)
        {
            const FPortRect& A = PortPieces[i];
            const FPortRect& B = PortPieces[j];
            if (RootW[i] >= PortLayoutW * 0.9f || RootW[j] >= PortLayoutW * 0.9f || A.Layer != B.Layer)
                continue;
            const bool bAWide = A.X2 - A.X1 >= B.X2 - B.X1;
            const FPortRect& Wide = bAWide ? A : B;
            const FPortRect& Narrow = bAWide ? B : A;
            const FLOAT Gap = Max(A.Y1 - B.Y2, B.Y1 - A.Y2);
            // a unit either way: the video options' last value is a unit wider than the one above it, and fell out of the block
            if (Narrow.X1 >= Wide.X1 - Touch && Narrow.X2 <= Wide.X2 + Touch && Gap <= Min(A.Y2 - A.Y1, B.Y2 - B.Y1))
                Parent[Root(i)] = Root(j);
        }
    // in a menu, a block that lies within the span of a stretched one joins it. the pc options menu's tabs, its done
    // button and its description panel otherwise stayed whole beside a stretched panel, each its own width.
    {
        TArray<FPortRect> Ext;
        Ext.Add(Num);
        for (INT i = 0; i < Num; i++)
            Ext[i] = {1e30f, 1e30f, -1e30f, -1e30f};
        for (INT i = 0; i < Num; i++)
        {
            FPortRect& E = Ext[Root(i)];
            E.X1 = Min(E.X1, PortPieces[i].X1);
            E.X2 = Max(E.X2, PortPieces[i].X2);
        }
        for (INT i = 0; i < Num; i++)
        {
            if (PortPieces[i].Layer != 1 || Root(i) != i || Ext[i].X2 - Ext[i].X1 < PortLayoutW * 0.9f)
                continue;
            const FPortRect Wide = Ext[i];
            for (INT j = 0; j < Num; j++)
            {
                const FPortRect& E = Ext[Root(j)];
                if (PortPieces[j].Layer == 1 && Root(j) != Root(i) && E.X2 - E.X1 < PortLayoutW * 0.9f && E.X1 >= Wide.X1 - Touch
                    && E.X2 <= Wide.X2 + Touch)
                    Parent[Root(j)] = Root(i);
            }
        }
    }
    // the last frame's sub-block each piece overlaps most. two pieces that were in different sub-blocks stay apart
    // when they come to touch, so an animated piece brushing its neighbour does not move both.
    TArray<INT> PrevSub;
    PrevSub.Add(Num);
    for (INT i = 0; i < Num; i++)
    {
        const FPortRect& P = PortPieces[i];
        PrevSub[i] = INDEX_NONE;
        FLOAT BestArea = 0.f;
        for (INT k = 0; k < PortBlocks.Num(); k++)
        {
            const FPortRect& B = PortBlocks[k];
            const FLOAT Area = (Min(P.X2, B.X2) - Max(P.X1, B.X1)) * (Min(P.Y2, B.Y2) - Max(P.Y1, B.Y1));
            if (!PortForgetSubs && PortBlockSub[k] && B.Layer == P.Layer && P.X1 < B.X2 && B.X1 < P.X2 && P.Y1 < B.Y2 && B.Y1 < P.Y2 && Area > BestArea)
            {
                PrevSub[i] = k;
                BestArea = Area;
            }
        }
    }
    PortBlocks.Empty();
    PortBlockShifts.Empty();
    PortBlockStretch.Empty();
    PortBlockSub.Empty();
    TArray<INT> BlockOf;
    BlockOf.Add(Num);
    for (INT i = 0; i < Num; i++)
        BlockOf[i] = INDEX_NONE;
    for (INT i = 0; i < Num; i++)
    {
        const INT R = Root(i);
        if (BlockOf[R] == INDEX_NONE)
        {
            BlockOf[R] = PortBlocks.Num();
            PortBlocks.AddItem(PortPieces[i]);
        }
        FPortRect& B = PortBlocks[BlockOf[R]];
        const FPortRect& P = PortPieces[i];
        B = {Min(B.X1, P.X1), Min(B.Y1, P.Y1), Max(B.X2, P.X2), Max(B.Y2, P.Y2), B.Layer};
    }
    // a menu drawn over a full screen picture keeps its blocks on the picture, as the pc's wide layout does
    const UBOOL Backdrop[2] = {PortBackdropSeen[0], PortBackdropSeen[1]};
    PortBackdropSeen[0] = PortBackdropSeen[1] = 0;
    for (INT i = 0; i < PortBlocks.Num(); i++)
    {
        const FPortRect& B = PortBlocks[i];
        const UBOOL bOnBackdrop = B.Layer == 1 && Backdrop[1];
        // over a backdrop a block keeps its place on the stretched picture: its middle moves with the stretch
        PortBlockShifts.AddItem(bOnBackdrop ? (B.X1 + B.X2) * 0.5f * (PortScreenW / PortLayoutW - 1.f) : PortThirdsShift(B.X1, B.X2));
        PortBlockStretch.AddItem(PortBlocks[i].X2 - PortBlocks[i].X1 >= PortLayoutW * 0.9f);
        PortBlockSub.AddItem(0);
    }
    // in a stretched block, the pieces off the frame that touch form sub-blocks, which keep their shape and move to
    // where the stretch puts their middle. a piece that carries on a frame piece's row stays with the frame.
    const INT NumMain = PortBlocks.Num();
    // icon art drawn at 1.2x leaves 2.4 pixel seams
    const FLOAT SubTouch = 3.f;
    // a box drawn in pieces (corners, edges, middle) that reaches the frame is all frame: a piece touching a frame piece
    // on its row or in its column carries it on. only the right side of the options menu's panel reaches the edge,
    // and its left side and middle went into sub-blocks of the labels and arrows beside them.
    TArray<UBOOL> Carried;
    Carried.Add(Num);
    for (INT i = 0; i < Num; i++)
        Carried[i] = PortBlockStretch[BlockOf[Root(i)]] && PortIsFrame(PortPieces[i]);
    const auto Carries = [&](const FPortRect& A, const FPortRect& F)
    {
        if (A.Layer != F.Layer || A.X1 > F.X2 + Touch || F.X1 > A.X2 + Touch || A.Y1 > F.Y2 + Touch || F.Y1 > A.Y2 + Touch)
            return false;
        // a string only carries on a row, as before
        return (Abs(A.Y1 - F.Y1) <= Touch && Abs(A.Y2 - F.Y2) <= Touch) || (!A.bString && Abs(A.X1 - F.X1) <= Touch && Abs(A.X2 - F.X2) <= Touch);
    };
    for (UBOOL bMore = 1; bMore;)
    {
        bMore = 0;
        for (INT i = 0; i < Num; i++)
            for (INT j = 0; j < Num && !Carried[i] && PortBlockStretch[BlockOf[Root(i)]]; j++)
                if (Carried[j] && BlockOf[Root(i)] == BlockOf[Root(j)] && Carries(PortPieces[i], PortPieces[j]))
                    Carried[i] = bMore = 1;
    }
    // a carried piece with carried pieces either side on its row is a box's middle, and stretches with the box. one
    // with a piece on one side only is the box's end, and keeps to the middle's stretched edge.
    PortStretchMids.Empty();
    for (INT i = 0; i < Num; i++)
    {
        if (!Carried[i] || PortPieces[i].bString)
            continue;
        const FPortRect& M = PortPieces[i];
        UBOOL bLeft = 0, bRight = 0;
        for (INT j = 0; j < Num; j++)
        {
            const FPortRect& S = PortPieces[j];
            if (j == i || !Carried[j] || S.bString || S.Layer != M.Layer || Abs(S.Y1 - M.Y1) > Touch || Abs(S.Y2 - M.Y2) > Touch)
                continue;
            bLeft |= Abs(S.X2 - M.X1) <= Touch;
            bRight |= Abs(S.X1 - M.X2) <= Touch;
        }
        if ((bLeft || bRight) && PortStretchMids.Num() < 1024)
        {
            FPortRect Part = M;
            Part.Part = bLeft && bRight ? 0 : (bRight ? 1 : 2);
            PortStretchMids.AddItem(Part);
        }
    }
    // a string whose nearest box is part of the frame keeps its alignment in that box as the box stretches: one near
    // the box's left keeps to its left, one near its right to its right, and the rest to its middle. the options menu's
    // labels are left aligned in the tabs and the panel, and moved by their own middles they lost their line.
    for (INT i = 0; i < Num; i++)
    {
        const FPortRect& Str = PortPieces[i];
        if (!Str.bString || !PortBlockStretch[BlockOf[Root(i)]])
            continue;
        const FLOAT CY = (Str.Y1 + Str.Y2) * 0.5f;
        INT Box = INDEX_NONE;
        for (INT j = 0; j < Num; j++)
        {
            const FPortRect& B = PortPieces[j];
            if (B.bString || B.Layer != Str.Layer || BlockOf[Root(j)] != BlockOf[Root(i)] || Str.X1 < B.X1 - SubTouch || Str.X2 > B.X2 + SubTouch
                || CY < B.Y1 || CY > B.Y2)
                continue;
            if (Box == INDEX_NONE || (B.X2 - B.X1) * (B.Y2 - B.Y1) < (PortPieces[Box].X2 - PortPieces[Box].X1) * (PortPieces[Box].Y2 - PortPieces[Box].Y1))
                Box = j;
        }
        // a string on its own, in no box and touching nothing (the options menu's title), keeps to the stretched block
        UBOOL bAlone = Box == INDEX_NONE;
        for (INT j = 0; j < Num && bAlone; j++)
        {
            const FPortRect& B = PortPieces[j];
            bAlone = j == i || B.bString || B.Layer != Str.Layer || Str.X1 > B.X2 + SubTouch || B.X1 > Str.X2 + SubTouch
                || Str.Y1 > B.Y2 + SubTouch || B.Y1 > Str.Y2 + SubTouch;
        }
        if ((!bAlone && (Box == INDEX_NONE || !Carried[Box])) || PortStretchMids.Num() >= 1024)
            continue;
        const FPortRect& B = bAlone ? PortBlocks[BlockOf[Root(i)]] : PortPieces[Box];
        const FLOAT Left = Max(Str.X1 - B.X1, 0.f);
        const FLOAT Right = Max(B.X2 - Str.X2, 0.f);
        FPortRect Part = Str;
        Part.Part = 3;
        Part.T = Left <= Right * 0.5f ? 0.f : (Right <= Left * 0.5f ? 1.f : 0.5f);
        PortStretchMids.AddItem(Part);
        Carried[i] = 1;
    }
    TArray<INT> SubParent;
    SubParent.Add(Num);
    for (INT i = 0; i < Num; i++)
        SubParent[i] = PortBlockStretch[BlockOf[Root(i)]] && !Carried[i] ? i : INDEX_NONE;
    const auto SubRoot = [&](INT i)
    {
        while (SubParent[i] != i)
            i = SubParent[i] = SubParent[SubParent[i]];
        return i;
    };
    // each set carries the last frame's sub-block of its pieces, so a new piece cannot bridge two old ones
    for (INT i = 0; i < Num; i++)
        for (INT j = i + 1; j < Num && SubParent[i] != INDEX_NONE; j++)
        {
            const FPortRect& A = PortPieces[i];
            const FPortRect& B = PortPieces[j];
            if (SubParent[j] == INDEX_NONE || BlockOf[Root(i)] != BlockOf[Root(j)] || A.X1 > B.X2 + SubTouch
                || B.X1 > A.X2 + SubTouch || A.Y1 > B.Y2 + SubTouch || B.Y1 > A.Y2 + SubTouch)
                continue;
            // a string and a sprite that only touch join when the sprite spans the string (a caption on its panel, a label on
            // its button) or when they share a row (an icon beside its label). "SIGN IN FAILED." sits between the main
            // menu's assault ship and its panel, touching both, and otherwise pulled the ship over to the panel's place.
            if (A.bString != B.bString)
            {
                const FPortRect& Str = A.bString ? A : B;
                const FPortRect& Spr = A.bString ? B : A;
                const FLOAT HS = Str.Y2 - Str.Y1;
                const FLOAT HP = Spr.Y2 - Spr.Y1;
                const FLOAT Overlap = Min(Str.Y2, Spr.Y2) - Max(Str.Y1, Spr.Y1);
                const UBOOL bSpanned = Str.X1 >= Spr.X1 - SubTouch && Str.X2 <= Spr.X2 + SubTouch;
                const UBOOL bSameRow = Overlap >= Min(HS, HP) * 0.5f;
                if (!bSpanned && !bSameRow)
                    continue;
            }
            const INT RI = SubRoot(i);
            const INT RJ = SubRoot(j);
            if (RI == RJ || (PrevSub[RI] != INDEX_NONE && PrevSub[RJ] != INDEX_NONE && PrevSub[RI] != PrevSub[RJ]))
                continue;
            SubParent[RI] = RJ;
            if (PrevSub[RJ] == INDEX_NONE)
                PrevSub[RJ] = PrevSub[RI];
        }
    TArray<INT> SubOf;
    SubOf.Add(Num);
    for (INT i = 0; i < Num; i++)
        SubOf[i] = INDEX_NONE;
    for (INT i = 0; i < Num; i++)
    {
        if (SubParent[i] == INDEX_NONE)
            continue;
        const INT R = SubRoot(i);
        if (SubOf[R] == INDEX_NONE)
        {
            SubOf[R] = PortBlocks.Num();
            PortBlocks.AddItem(PortPieces[i]);
            PortBlockShifts.AddItem(0.f);
            PortBlockStretch.AddItem(0);
            PortBlockSub.AddItem(1);
        }
        FPortRect& B = PortBlocks[SubOf[R]];
        const FPortRect& P = PortPieces[i];
        B = {Min(B.X1, P.X1), Min(B.Y1, P.Y1), Max(B.X2, P.X2), Max(B.Y2, P.Y2), B.Layer};
    }
    for (INT i = NumMain; i < PortBlocks.Num(); i++)
        PortBlockShifts[i] = (PortBlocks[i].X1 + PortBlocks[i].X2) * 0.5f * (PortScreenW / PortLayoutW - 1.f);
    // a small piece beside a much wider one on its row, not touching it (the options menus' arrows beside their value bars), goes
    // with it: by its middle it would move out by the screen's stretch on its own and the arrows would spread further from their
    // bar the wider the screen
    {
        TArray<FLOAT> Own;
        for (INT i = 0; i < PortBlockShifts.Num(); i++)
            Own.AddItem(PortBlockShifts[i]);
        for (INT i = NumMain; i < PortBlocks.Num(); i++)
        {
            const FPortRect& S = PortBlocks[i];
            const FLOAT SW = S.X2 - S.X1;
            const FLOAT SH = S.Y2 - S.Y1;
            if (S.Layer != 1 || SW <= 0.f || SW >= PortLayoutW * 0.05f)
                continue;
            INT Near = INDEX_NONE;
            FLOAT NearGap = PortLayoutW * 0.05f;
            for (INT j = NumMain; j < PortBlocks.Num(); j++)
            {
                const FPortRect& W = PortBlocks[j];
                if (j == i || W.Layer != 1 || W.X2 - W.X1 < SW * 3.f || W.Y2 - W.Y1 > SH * 3.f)
                    continue;
                const FLOAT Overlap = Min(S.Y2, W.Y2) - Max(S.Y1, W.Y1);
                if (Overlap < Min(SH, W.Y2 - W.Y1) * 0.5f)
                    continue;
                const FLOAT Gap = S.X1 >= W.X2 ? S.X1 - W.X2 : (W.X1 >= S.X2 ? W.X1 - S.X2 : -1.f);
                if (Gap >= 0.f && Gap < NearGap)
                {
                    Near = j;
                    NearGap = Gap;
                }
            }
            if (Near != INDEX_NONE)
                PortBlockShifts[i] = Own[Near];
        }
    }
    PortPieces.Empty();
}

// port: keeps a piece for the next blocks. a piece across the width stretches alone and joins nothing.
void FCanvasUtil::PortRecord(const FPortRect& Piece)
{
    PortNoteBackdrop(Piece);
    // a screen drawn without the engine ticking never starts a new frame, so stop collecting
    if (Piece.X2 - Piece.X1 < PortLayoutW * 0.9f && PortPieces.Num() < 4096)
        PortPieces.AddItem(Piece);
}

// port: a piece of a stretched block's frame: one at either edge or across the width
UBOOL FCanvasUtil::PortIsFrame(const FPortRect& Piece) const
{
    const FLOAT PieceW = Piece.X2 - Piece.X1;
    const FLOAT PieceH = Piece.Y2 - Piece.Y1;
    if (PieceW >= PortLayoutW * 0.9f)
        return 1;
    // a large round piece near an edge is art, not frame: the main menu's right planet ring ends just inside the right
    // edge and would otherwise be stretched across while the other rings keep their shape
    if (PieceW >= PortLayoutW * 0.15f && PieceH > 0.f && PieceW <= PieceH * 1.25f && PieceH <= PieceW * 1.25f)
        return 0;
    // the options menu's tabs start at 40 of 800 and its panel ends at 760 of 800, exactly on these limits, so the rounding of
    // the piece sizes at a given resolution decided whether they were frame (labels aligned) or not (labels shifted by their
    // own widths). a little room either side makes it the same at every resolution
    return Piece.X1 <= PortLayoutW * 0.055f || Piece.X2 >= PortLayoutW * 0.945f;
}

// port: the left third keeps its place against the left edge, the right third against the right, the middle is centred
FLOAT FCanvasUtil::PortThirdsShift(FLOAT X1, FLOAT X2) const
{
    const FLOAT Pad = appFloor((PortScreenW - PortLayoutW) * 0.5f);
    const FLOAT Mid = (X1 + X2) * 0.5f;
    return Mid < PortLayoutW / 3.f ? 0.f : (Mid > PortLayoutW * 2.f / 3.f ? Pad * 2.f : Pad);
}

// port: places a piece and keeps it for the present, which builds the next blocks from it
void FCanvasUtil::PortPlace(const FPortRect& Piece, UBOOL bKeepShape, FLOAT& Shift, UBOOL& bStretch)
{
    PortFind(Piece, bKeepShape, Shift, bStretch);
    PortNoteBackdrop(Piece);
    if (Piece.X2 - Piece.X1 >= PortLayoutW * 0.9f)
        return;
    if (PortPlaced.Num() < 4096)
        PortPlaced.AddItem({Piece, Shift, bStretch, bKeepShape, PortTag});
}

// port: what part of a box in pieces in the last frame's stretched block a piece is: 0 its middle, 1 its left end,
// 2 its right end, 3 a string in it (OutT says where), or INDEX_NONE
INT FCanvasUtil::PortBoxPart(const FPortRect& Piece, FLOAT* OutT) const
{
    for (INT i = 0; i < PortStretchMids.Num(); i++)
    {
        const FPortRect& M = PortStretchMids[i];
        if (M.Layer == Piece.Layer && Abs(M.X1 - Piece.X1) <= 1.f && Abs(M.X2 - Piece.X2) <= 1.f && Abs(M.Y1 - Piece.Y1) <= 1.f
            && Abs(M.Y2 - Piece.Y2) <= 1.f)
        {
            if (OutT)
                *OutT = M.T;
            return M.Part;
        }
    }
    return INDEX_NONE;
}

// port: a piece takes the placement of the smallest block holding its middle, or its own if it is new
void FCanvasUtil::PortFind(const FPortRect& Piece, UBOOL bKeepShape, FLOAT& Shift, UBOOL& bStretch, INT* OutBlock) const
{
    if (OutBlock)
        *OutBlock = INDEX_NONE;
    Shift = 0.f;
    bStretch = Piece.X2 - Piece.X1 >= PortLayoutW * 0.9f;
    if (bStretch)
        return;
    // layer 2 is the sniper scope's moving ticks and needles: they ride a circle about the centre of the 4:3 picture, so
    // each is centred with it, not placed by its own third of the screen or by the block of whatever it passes
    if (Piece.Layer == 2)
    {
        Shift = appFloor((PortScreenW - PortLayoutW) * 0.5f);
        return;
    }
    // layer 5 is the incapacitated menu (the bars, their texts and the caps): one group, which moves to where the stretch puts
    // its middle (the bars span 70 to about 360 of 800, so about 215), whatever its pieces are or touch
    if (Piece.Layer == 5)
    {
        Shift = appFloor(215.f * (PortScreenW - PortLayoutW) / 800.f);
        return;
    }
    // layer 4 is the wide helmet's visor displays (health, shield, squad, grenade, ammo and the centre texts). The wide
    // helmet's panels are stretched with the screen, so a display goes where the screen's stretch puts it, and the bars
    // that run from the screen's edge to the displays stretch with it. This is a rule of the piece alone, never of what
    // touches it: the shield swelling as it flashes, or a prompt growing over the corners, cannot move a display.
    //  - a bar low on the screen that reaches an edge (the shield's bar and its fill) stretches from the edge
    //  - a piece about the middle is centred
    //  - any other keeps its shape, and moves with the rest of its side of the screen as one: by where the stretch puts
    //    the health stack's inner edge (171 on the left, 629 on the right), which is where the shield bar's stretched end
    //    lands, so the stack joins the bar and the squad icons stay over the stack as in the 4:3 layout
    if (Piece.Layer == 4)
    {
        const FLOAT Unit = 800.f / PortLayoutW;
        const FLOAT UX1 = Piece.X1 * Unit;
        const FLOAT UX2 = Piece.X2 * Unit;
        const FLOAT UY1 = Piece.Y1 * Unit;
        if (UY1 >= 440.f && (UX1 <= 8.f || UX2 >= 792.f))
        {
            bStretch = 1;
            return;
        }
        const FLOAT UCX = (UX1 + UX2) * 0.5f;
        // above the squad and grenade displays, which start at 388 (the ring, the objective marker): keep the shape, the middle goes where the stretch puts it
        if (UY1 < 340.f && !(UCX > 340.f && UCX < 460.f))
        {
            Shift = appFloor((Piece.X1 + Piece.X2) * 0.5f * (PortScreenW / PortLayoutW - 1.f));
            return;
        }
        if (UCX > 340.f && UCX < 460.f)
            Shift = appFloor((PortScreenW - PortLayoutW) * 0.5f);
        else
            Shift = (UCX < 400.f ? 171.f : 629.f) * (PortScreenW - PortLayoutW) / 800.f;
        return;
    }
    // layer 3 is the wide helmet's visor frame: the side arcs, the lines along the top and the compass strip. Like the
    // displays, each is placed by a rule of the piece alone, so they do not depend on what they touch:
    //  - a narrow piece at a side (an arc, a tactical line) keeps its shape and goes where the stretch puts its side
    //  - a wide piece, or a thin one along the top (the top lines joining the arcs to the compass), stretches
    if (Piece.Layer == 3)
    {
        const FLOAT Unit = 800.f / PortLayoutW;
        const FLOAT UX1 = Piece.X1 * Unit;
        const FLOAT UX2 = Piece.X2 * Unit;
        const FLOAT UY1 = Piece.Y1 * Unit;
        const FLOAT UCX = (UX1 + UX2) * 0.5f;
        const FLOAT UH = (Piece.Y2 - Piece.Y1) * Unit;
        // the pickup and flashlight icons at the top corners (a hexagon with its picture inside): small, high and at a side.
        // the hexagon (at y 31) came under the stretch below and its picture (at y 40) went by the side, so they came apart;
        // both go by the side, as the arcs do
        // the same fraction of the screen's width as in 4:3, which is further in than the arcs' side rule put them
        if (UX2 - UX1 < 60.f && UY1 < 60.f && (UCX < 200.f || UCX > 600.f))
        {
            Shift = appFloor((Piece.X1 + Piece.X2) * 0.5f * (PortScreenW / PortLayoutW - 1.f));
            return;
        }
        if (UX2 - UX1 < 200.f && (UY1 >= 40.f || UH >= 100.f) && (UCX < 200.f || UCX > 600.f))
        {
            // the arcs and the tactical lines over them, whole or half drawn: by the side alone (both are about 62 units in
            // from their edge), so a piece that is growing does not change its placement with its size
            Shift = appFloor((UCX < 400.f ? 62.f : 738.f) * (PortScreenW - PortLayoutW) / 800.f);
            return;
        }
        if (UX2 - UX1 >= 200.f || UY1 < 40.f)
        {
            bStretch = 1;
            return;
        }
    }
    const FLOAT CX = (Piece.X1 + Piece.X2) * 0.5f;
    const FLOAT CY = (Piece.Y1 + Piece.Y2) * 0.5f;
    const UBOOL bFrame = PortIsFrame(Piece);
    // a block holding most of the piece comes before one holding only its middle: the options menu's panel middle has
    // its middle on an arrow
    const FLOAT PieceArea = (Piece.X2 - Piece.X1) * (Piece.Y2 - Piece.Y1);
    INT Best = INDEX_NONE;
    FLOAT BestArea = 0.f;
    UBOOL bBestHolds = 0;
    for (INT i = 0; i < PortBlocks.Num(); i++)
    {
        const FPortRect& B = PortBlocks[i];
        if (B.Layer != Piece.Layer || CX < B.X1 || CX > B.X2 || CY < B.Y1 || CY > B.Y2 || (bFrame && PortBlockSub[i]))
            continue;
        const FLOAT Area = (B.X2 - B.X1) * (B.Y2 - B.Y1);
        const FLOAT Inside = (Min(Piece.X2, B.X2) - Max(Piece.X1, B.X1)) * (Min(Piece.Y2, B.Y2) - Max(Piece.Y1, B.Y1));
        const UBOOL bHolds = PieceArea <= 0.f || Inside >= PieceArea * 0.5f;
        if (Best == INDEX_NONE || bHolds > bBestHolds || (bHolds == bBestHolds && Area < BestArea))
        {
            Best = i;
            BestArea = Area;
            bBestHolds = bHolds;
        }
    }
    if (Best == INDEX_NONE)
    {
        // a new caption takes the block it will join next frame, so it does not jump
        FLOAT BestGap = Piece.Y2 - Piece.Y1;
        for (INT i = 0; i < PortBlocks.Num(); i++)
        {
            const FPortRect& B = PortBlocks[i];
            const FLOAT Gap = Max(B.Y1 - Piece.Y2, Piece.Y1 - B.Y2);
            if (B.Layer == Piece.Layer && !PortBlockStretch[i] && Piece.X1 >= B.X1 && Piece.X2 <= B.X2 && Gap <= BestGap)
            {
                Best = i;
                BestGap = Gap;
            }
        }
        Shift = Best == INDEX_NONE ? PortThirdsShift(Piece.X1, Piece.X2) : PortBlockShifts[Best];
        if (OutBlock)
            *OutBlock = Best;
        return;
    }
    if (OutBlock)
        *OutBlock = Best;
    if (!PortBlockStretch[Best])
    {
        Shift = PortBlockShifts[Best];
        return;
    }
    // in a stretched block, wide pieces stretch and the rest move their middle to where the stretch puts it
    FLOAT T = 0.5f;
    const INT Part = PortBoxPart(Piece, &T);
    bStretch = !bKeepShape && (Piece.X2 - Piece.X1 >= PortLayoutW * 0.25f || Part == 0);
    if (bStretch)
        return;
    FLOAT Anchor = CX;
    if (bKeepShape ? Part == 3 : Part == 1 || Part == 2)
        Anchor = Part == 1 ? Piece.X2 : (Part == 2 ? Piece.X1 : Piece.X1 + (Piece.X2 - Piece.X1) * T);
    Shift = Anchor * (PortScreenW / PortLayoutW - 1.f);
}

UBOOL FCanvasUtil::PortTakeSkip()
{
    FLOAT Moved = 0.f;
    FLOAT All = 0.f;
    // a new set of menus is a new screen: its blocks do not carry the last screen's sub-blocks
    // a new screen shape too: the sub-blocks kept from the old one are in its coordinates, and pieces that parted there stayed
    // parted for good (the options menus' arrows after a trip to 32:9 and back). a few frames, as the pieces placed in the
    // first frames after the change are still the old shape's.
    if (PortScreenW != PortLastScreenW || PortLayoutW != PortLastLayoutW)
        PortForgetLeft = 4;
    PortLastScreenW = PortScreenW;
    PortLastLayoutW = PortLayoutW;
    // a new set of menus: the first frame of the new page is placed by the old page's blocks
    const UBOOL bNewMenus = PortFrameMenus != PortLastMenus;
    PortForgetSubs = bNewMenus || PortForgetLeft > 0;
    if (PortForgetLeft > 0)
        PortForgetLeft--;
    PortLastMenus = PortFrameMenus;
    PortFrameMenus = 0;
    if (PortLayoutW > 0.f && PortPlaced.Num())
    {
        // the pieces placed since the last present are the whole frame: they make the blocks the next frame places by
        PortPieces.Empty();
        for (INT i = 0; i < PortPlaced.Num(); i++)
        {
            FPortRect Piece = PortPlaced[i].Piece;
            Piece.bString = PortPlaced[i].bKeepShape;
            PortPieces.AddItem(Piece);
        }
        PortBuildBlocks();
        if (GPortLayoutLog < 0)
            GPortLayoutLog = ParseParam(appCmdLine(), TEXT("PORTLAYOUTLOG")) ? 1 : 0;
        if (GPortLayoutLog)
            PortLogGrouping();
        for (INT i = 0; i < PortPlaced.Num(); i++)
        {
            const FPortPlaced& P = PortPlaced[i];
            FLOAT Shift;
            UBOOL bStretch;
            PortFind(P.Piece, P.bKeepShape, Shift, bStretch);
            const FLOAT Area = (P.Piece.X2 - P.Piece.X1) * (P.Piece.Y2 - P.Piece.Y1);
            All += Area;
            if (bStretch != P.bStretch || (!bStretch && Abs(Shift - P.Shift) > 0.5f))
                Moved += Area;
        }
    }
    // the first frame of a new menu page is hidden when anything in it sits elsewhere than the page's own blocks put it, however
    // little: the small pieces (the options pages' arrows) would otherwise show once at the old page's places and snap on the
    // next frame. elsewhere a frame is only hidden when most of it moved.
    const UBOOL bSkip = !PortSkipped && (bNewMenus ? Moved > 0.f : Moved > All * 0.5f);
    PortSkipped = bSkip;
    PortPlaced.Empty();
    return bSkip;
}

// port: -portlayoutlog. writes the blocks and, for each piece of the frame just presented, the block it lands in
// next frame and its shift, but only when which pieces share a block has changed since the last log. a piece in a
// sub-block (sub=1) moves with the middle of everything else in that sub-block.
void FCanvasUtil::PortLogGrouping()
{
    DWORD Sig = 2166136261u;
    const auto Mix = [&](DWORD V) { Sig = (Sig ^ V) * 16777619u; };
    Mix(PortBlocks.Num());
    TArray<INT> BlockOfPlaced;
    BlockOfPlaced.Add(PortPlaced.Num());
    for (INT i = 0; i < PortPlaced.Num(); i++)
    {
        FLOAT Shift;
        UBOOL bStretch;
        PortFind(PortPlaced[i].Piece, PortPlaced[i].bKeepShape, Shift, bStretch, &BlockOfPlaced[i]);
        Mix(static_cast<DWORD>(BlockOfPlaced[i] + 1));
        Mix(PortPlaced[i].Tag ? appStrihash(PortPlaced[i].Tag) : 0);
    }
    if (Sig == PortLogSig)
        return;
    PortLogSig = Sig;
    GLog->Logf(TEXT("PortLayout: layout %.0f screen %.0f, %d blocks, %d pieces"), PortLayoutW, PortScreenW, PortBlocks.Num(), PortPlaced.Num());
    for (INT i = 0; i < PortBlocks.Num(); i++)
    {
        const FPortRect& B = PortBlocks[i];
        GLog->Logf(TEXT("PortLayout:  block %d layer %d (%.1f,%.1f)-(%.1f,%.1f) shift %.1f stretch %d sub %d"), i, B.Layer, B.X1, B.Y1, B.X2, B.Y2,
            PortBlockShifts[i], PortBlockStretch[i], PortBlockSub[i]);
    }
    for (INT i = 0; i < PortPlaced.Num(); i++)
    {
        const FPortPlaced& P = PortPlaced[i];
        GLog->Logf(TEXT("PortLayout:  piece %s layer %d (%.1f,%.1f)-(%.1f,%.1f) keepshape %d -> block %d"), P.Tag ? P.Tag : TEXT("-"), P.Piece.Layer,
            P.Piece.X1, P.Piece.Y1, P.Piece.X2, P.Piece.Y2, P.bKeepShape, BlockOfPlaced[i]);
    }
}

FLOAT FCanvasUtil::PortScreenToLayoutX(FLOAT X, FLOAT Y) const
{
    if (PortLayoutW <= 0.f)
        return X;
    const FLOAT Stretch = PortScreenW / PortLayoutW;
    INT Best = INDEX_NONE;
    FLOAT BestArea = 0.f;
    for (INT i = 0; i < PortBlocks.Num(); i++)
    {
        const FPortRect& B = PortBlocks[i];
        const FLOAT X1 = PortBlockStretch[i] ? B.X1 * Stretch : B.X1 + PortBlockShifts[i];
        const FLOAT X2 = PortBlockStretch[i] ? B.X2 * Stretch : B.X2 + PortBlockShifts[i];
        if (X < X1 || X > X2 || Y < B.Y1 || Y > B.Y2)
            continue;
        const FLOAT Area = (B.X2 - B.X1) * (B.Y2 - B.Y1);
        if (Best == INDEX_NONE || Area < BestArea)
        {
            Best = i;
            BestArea = Area;
        }
    }
    if (Best != INDEX_NONE)
        return PortBlockStretch[Best] ? X / Stretch : X - PortBlockShifts[Best];
    const FLOAT Pad = appFloor((PortScreenW - PortLayoutW) * 0.5f);
    const FLOAT Third = PortLayoutW / 3.f;
    if (X < Third + Pad * 0.5f)
        return Min(X, Third);
    if (X <= Third * 2.f + Pad * 1.5f)
        return Clamp(X - Pad, Third, Third * 2.f);
    return Max(X - Pad * 2.f, Third * 2.f);
}

// port: places the vertices of the draw since the last call, or measures and drops them
void FCanvasUtil::PortEndDraw()
{
    const INT End = Vertices.Num();
    if (PortLayoutW > 0.f && PortDrawStart < End)
    {
        const FVector& First = Vertices[PortDrawStart].Position;
        FPortRect Piece = {First.X, First.Y, First.X, First.Y, PortLayer};
        for (INT i = PortDrawStart + 1; i < End; i++)
        {
            const FVector& P = Vertices[i].Position;
            Piece = {Min(Piece.X1, P.X), Min(Piece.Y1, P.Y), Max(Piece.X2, P.X), Max(Piece.Y2, P.Y), PortLayer};
        }
        if (PortMeasuring || PortCollecting)
        {
            if (PortMeasuring)
                PortExtent = {Min(PortExtent.X1, Piece.X1), Min(PortExtent.Y1, Piece.Y1), Max(PortExtent.X2, Piece.X2), Max(PortExtent.Y2, Piece.Y2), PortLayer};
            else
                PortRecord(Piece);
            Vertices.Remove(PortDrawStart, End - PortDrawStart);
            NumPrimitives = PortDrawPrims;
        }
        else
        {
            FLOAT Shift = PortGroupShift;
            UBOOL bStretch = PortGroupStretch;
            if (!PortInGroup)
                PortPlace(Piece, PortKeepShape, Shift, bStretch);
            const FLOAT Stretch = PortScreenW / PortLayoutW;
            for (INT i = PortDrawStart; i < End; i++)
                Vertices[i].Position.X = bStretch ? Vertices[i].Position.X * Stretch : Vertices[i].Position.X + Shift;
        }
    }
    PortDrawStart = Vertices.Num();
    PortDrawPrims = NumPrimitives;
}

// 0x00158af6. draws the batched primitives.
void FCanvasUtil::Flush()
{
    PortEndDraw();
    if (NumPrimitives <= 0 || !RI)
        return;
    RI->PushState(PUSH_Default);
    RI->SetDistanceFog(0, 0.f, 0.f, FColor(0, 0, 0, 255));
    RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
    RI->SetTransform(TT_WorldToCamera, FMatrix::Identity);
    RI->SetTransform(TT_CameraToScreen, CanvasToScreen);
    if (bCurvedSurface)
    {
        // bend the vertices towards the screen centre like a curved tv
        const FLOAT ScaleX = CanvasToScreen.M[0][0];
        const FLOAT ScaleY = -CanvasToScreen.M[1][1];
        const FLOAT InvX = 1.f / ScaleX;
        const FLOAT AngleScale = ScaleX * 16383.75f;
        const FLOAT InvY = 1.f / ScaleY;
        for (INT i = 0; i < Vertices.Num(); i++)
        {
            FVector& P = Vertices[i].Position;
            const FLOAT Bend = GMath.SinTab(static_cast<INT>(P.X * AngleScale)) * 0.1f;
            const FLOAT X = P.X * ScaleX - 1.f;
            const FLOAT Y = P.Y * ScaleY - 1.f;
            P.X = (X - X * Bend + 1.f) * InvX;
            P.Y = (Y - Y * Bend + 1.f) * InvY;
        }
    }
    RI->SetUserStream(VS_FixedFunction, this);
    RI->EnableLighting(0, 1, 0, NULL, 0, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
    RI->SetMaterial(Material, NULL, NULL, NULL);
    RI->SetIndexBuffer(NULL, 0);
    RI->SetCullMode(CM_None);
    RI->DrawPrimitiveUP(NumPrimitives, GetStride(), Vertices.GetData(), PrimitiveType);
    RI->PopState(0);
    Vertices.Empty();
    NumPrimitives = 0;
    PortDrawStart = 0;
    PortDrawPrims = 0;
}

// 0x00158cf4. flushes when the primitive type or material changes.
void FCanvasUtil::BeginPrimitive(EPrimitiveType InType, UMaterial* InMaterial)
{
    // port: every draw begins here, so the previous one is complete
    PortEndDraw();
    if (PrimitiveType != InType || Material != InMaterial)
    {
        Flush();
        PrimitiveType = InType;
        Material = InMaterial;
        bCubemap = static_cast<BYTE>(CheckIfCubemap(InMaterial));
    }
}

// 0x00158d2b. texture coordinates are in texels.
void FCanvasUtil::DrawTile(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* InMaterial,
    FColor Color)
{
    const FColor C = RenderColor(Color);
    DWORD Diffuse;
    memcpy(&Diffuse, &C, sizeof(Diffuse));
    BeginPrimitive(PT_QuadList, InMaterial);
    const INT First = Vertices.Num();
    Vertices.AddZeroed(4);
    INT USize = 1, VSize = 1;
    if (InMaterial)
    {
        USize = InMaterial->MaterialUSize();
        VSize = InMaterial->MaterialVSize();
    }
    const FLOAT InvU = 1.f / static_cast<FLOAT>(USize);
    const FLOAT InvV = 1.f / static_cast<FLOAT>(VSize);
    FCanvasVertex* V = &Vertices[First];
    V[0].Position = FVector(X1, Y1, Z);
    V[0].Diffuse = Diffuse;
    V[0].U = InvU * U1;
    V[0].V = InvV * V1;
    V[1].Position = FVector(X2, Y1, Z);
    V[1].Diffuse = Diffuse;
    V[1].U = InvU * U2;
    V[1].V = InvV * V1;
    V[2].Position = FVector(X2, Y2, Z);
    V[2].Diffuse = Diffuse;
    V[2].U = InvU * U2;
    V[2].V = InvV * V2;
    V[3].Position = FVector(X1, Y2, Z);
    V[3].Diffuse = Diffuse;
    V[3].U = InvU * U1;
    V[3].V = InvV * V2;
    NumPrimitives++;
}

// whether the material is of the class, or is a modifier chain whose last material is
static UBOOL IsOrModifies(UMaterial* M, UClass* Class)
{
    if (!M)
        return 0;
    if (M->IsA(Class))
        return 1;
    if (!M->IsA(UModifier::StaticClass()))
        return 0;
    UBOOL Found = 0;
    do
    {
        M = static_cast<UModifier*>(M)->Material;
        Found = M && M->IsA(Class);
    } while (M && M->IsA(UModifier::StaticClass()));
    return Found;
}

// 0x0015669c
UBOOL FCanvasUtil::CheckIfCubemap(UMaterial* InMaterial)
{
    return IsOrModifies(InMaterial, UDynamicCubemap::StaticClass()) || IsOrModifies(InMaterial, UCubemap::StaticClass());
}

// a point turned about a unit axis through the origin. the xbox inlines the full axis-angle matrix, so the
// component along the axis is scaled by (1 - cos) + cos.
static FVector RotateAboutAxis(const FVector& P, const FVector& A, INT Angle)
{
    const FLOAT S = GMath.SinTab(Angle);
    const FLOAT C = GMath.CosTab(Angle);
    const FLOAT T = 1.f - C;
    return FVector(
        (T * A.X * A.X + C) * P.X + (T * A.X * A.Y - S * A.Z) * P.Y + (T * A.X * A.Z + S * A.Y) * P.Z,
        (T * A.X * A.Y + S * A.Z) * P.X + (T * A.Y * A.Y + C) * P.Y + (T * A.Y * A.Z - S * A.X) * P.Z,
        (T * A.X * A.Z - S * A.Y) * P.X + (T * A.Y * A.Z + S * A.X) * P.Y + (T * A.Z * A.Z + C) * P.Z);
}

// adds a quad from four canvas positions, with texture coordinates in texels
static void AddQuad(FCanvasUtil* Util, const FVector* P, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, UMaterial* InMaterial, FColor Color)
{
    const FColor C = RenderColor(Color);
    DWORD Diffuse;
    memcpy(&Diffuse, &C, sizeof(Diffuse));
    Util->BeginPrimitive(PT_QuadList, InMaterial);
    const INT First = Util->Vertices.Num();
    Util->Vertices.AddZeroed(4);
    INT USize = 1, VSize = 1;
    if (InMaterial)
    {
        USize = InMaterial->MaterialUSize();
        VSize = InMaterial->MaterialVSize();
    }
    const FLOAT InvU = 1.f / static_cast<FLOAT>(USize);
    const FLOAT InvV = 1.f / static_cast<FLOAT>(VSize);
    FCanvasVertex* V = &Util->Vertices[First];
    V[0].Position = P[0];
    V[0].Diffuse = Diffuse;
    V[0].U = InvU * U1;
    V[0].V = InvV * V1;
    V[1].Position = P[1];
    V[1].Diffuse = Diffuse;
    V[1].U = InvU * U2;
    V[1].V = InvV * V1;
    V[2].Position = P[2];
    V[2].Diffuse = Diffuse;
    V[2].U = InvU * U2;
    V[2].V = InvV * V2;
    V[3].Position = P[3];
    V[3].Diffuse = Diffuse;
    V[3].U = InvU * U1;
    V[3].V = InvV * V2;
    Util->NumPrimitives++;
}

// 0x00159046. turns the tile in the screen plane.
void FCanvasUtil::DrawRotatedTile(FLOAT Angle, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z,
    UMaterial* InMaterial, FColor Color)
{
    FLOAT Half = (Y2 - Y1) * 0.5f;
    Y1 -= Half;
    Y2 -= Half;
    const FLOAT CenterY = (Y1 + Y2) * 0.5f;
    Y1 -= CenterY;
    Y2 -= CenterY;
    Half = (X2 - X1) * 0.5f;
    X2 -= Half;
    X1 -= Half;
    const FLOAT CenterX = (X1 + X2) * 0.5f;
    X1 -= CenterX;
    X2 -= CenterX;
    const FVector Axis(0.f, 0.f, 1.f);
    const FVector Center(CenterX, CenterY, 0.f);
    const INT IntAngle = static_cast<INT>(Angle);
    const FVector P[4] = {
        RotateAboutAxis(FVector(X1, Y1, Z), Axis, IntAngle) + Center,
        RotateAboutAxis(FVector(X2, Y1, Z), Axis, IntAngle) + Center,
        RotateAboutAxis(FVector(X2, Y2, Z), Axis, IntAngle) + Center,
        RotateAboutAxis(FVector(X1, Y2, Z), Axis, IntAngle) + Center,
    };
    AddQuad(this, P, U1, V1, U2, V2, InMaterial, Color);
}

// 0x001596b7. turns the tile about the screen normal, then the horizontal axis, then the vertical axis, and drops
// the depth the turns give it.
void FCanvasUtil::DrawRotatedTile(FLOAT RotZ, FLOAT RotX, FLOAT RotY, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1,
    FLOAT U2, FLOAT V2, FLOAT Z, UMaterial* InMaterial, FColor Color)
{
    const FLOAT HalfX = (X2 - X1) * 0.5f;
    const FLOAT HalfY = (Y2 - Y1) * 0.5f;
    X2 -= HalfX;
    X1 -= HalfX;
    Y1 -= HalfY;
    Y2 -= HalfY;
    const FLOAT CenterX = (X1 + X2) * 0.5f;
    const FLOAT CenterY = (Y1 + Y2) * 0.5f;
    X1 -= CenterX;
    X2 -= CenterX;
    Y1 -= CenterY;
    Y2 -= CenterY;
    FVector P[4] = { FVector(X1, Y1, 0.f), FVector(X2, Y1, 0.f), FVector(X2, Y2, 0.f), FVector(X1, Y2, 0.f) };
    if (RotZ != 0.f)
        for (INT i = 0; i < 4; i++)
            P[i] = RotateAboutAxis(P[i], FVector(0.f, 0.f, 1.f), static_cast<INT>(RotZ));
    if (RotX != 0.f)
        for (INT i = 0; i < 4; i++)
            P[i] = RotateAboutAxis(P[i], FVector(1.f, 0.f, 0.f), static_cast<INT>(RotX));
    if (RotY != 0.f)
        for (INT i = 0; i < 4; i++)
            P[i] = RotateAboutAxis(P[i], FVector(0.f, 1.f, 0.f), static_cast<INT>(RotY));
    for (INT i = 0; i < 4; i++)
    {
        P[i].X += CenterX;
        P[i].Y += CenterY;
        P[i].Z = Z;
    }
    AddQuad(this, P, U1, V1, U2, V2, InMaterial, Color);
}

// 0x0015b585
void FCanvasUtil::DrawCubeCross(FLOAT X, FLOAT Y, FLOAT Z, FLOAT XL, FLOAT YL, UMaterial* InMaterial, FColor Color)
{
    // face column and row on the cross, and the signs of the cube direction, for each vertex of two triangles a face
    static const struct
    {
        BYTE Col, Row;
        SBYTE DX, DY, DZ;
    } Cross[36] = {
        // left
        { 0, 1, -1, 1, -1 }, { 1, 1, -1, 1, 1 }, { 0, 2, -1, -1, -1 },
        { 0, 2, -1, -1, -1 }, { 1, 1, -1, 1, 1 }, { 1, 2, -1, -1, 1 },
        // top
        { 1, 0, -1, 1, -1 }, { 2, 0, 1, 1, -1 }, { 1, 1, -1, 1, 1 },
        { 1, 1, -1, 1, 1 }, { 2, 0, 1, 1, -1 }, { 2, 1, 1, 1, 1 },
        // front
        { 1, 1, -1, 1, 1 }, { 2, 1, 1, 1, 1 }, { 1, 2, -1, -1, 1 },
        { 1, 2, -1, -1, 1 }, { 2, 1, 1, 1, 1 }, { 2, 2, 1, -1, 1 },
        // bottom
        { 1, 2, -1, -1, 1 }, { 2, 2, 1, -1, 1 }, { 1, 3, -1, -1, -1 },
        { 1, 3, -1, -1, -1 }, { 2, 2, 1, -1, 1 }, { 2, 3, 1, -1, -1 },
        // right
        { 2, 1, 1, 1, 1 }, { 3, 1, 1, 1, -1 }, { 2, 2, 1, -1, 1 },
        { 2, 2, 1, -1, 1 }, { 3, 1, 1, 1, -1 }, { 3, 2, 1, -1, -1 },
        // back
        { 3, 1, 1, 1, -1 }, { 4, 1, -1, 1, -1 }, { 3, 2, 1, -1, -1 },
        { 3, 2, 1, -1, -1 }, { 4, 1, -1, 1, -1 }, { 4, 2, -1, -1, -1 },
    };
    BeginPrimitive(PT_TriangleList, InMaterial);
    // square faces, as big as fit four across and three down
    FLOAT Size = XL * 0.25f;
    const FLOAT Third = YL * (1.f / 3.f);
    if (!(Third > Size))
        Size = Third;
    // the xbox takes rsqrt with one newton step
    const FLOAT D = appInvSqrt(3.f);
    const FColor White(255, 255, 255, 255);
    for (INT i = 0; i < 36; i++)
    {
        FCanvasCubeVertex V;
        V.Position = FVector(Size * Cross[i].Col + X, Size * Cross[i].Row + Y, Z);
        V.Direction = FVector(D * Cross[i].DX, D * Cross[i].DY, D * Cross[i].DZ);
        memcpy(&V.Diffuse, &White, sizeof(V.Diffuse));
        CubeVertices.AddItem(V);
    }
    NumPrimitives += 12;
}

// 0x00155e44
INT FCanvasUtil::GetStride()
{
    return bCubemap ? sizeof(FCanvasCubeVertex) : sizeof(FCanvasVertex);
}

// 0x001563c6
INT FCanvasUtil::GetSize()
{
    if (bCubemap)
        return CubeVertices.Num() * sizeof(FCanvasCubeVertex);
    return Vertices.Num() * sizeof(FCanvasVertex);
}

// 0x00155e57
INT FCanvasUtil::GetComponents(FVertexComponent* Components)
{
    Components[0].Type = CT_Float3;
    Components[0].Function = FVF_Position;
    if (!bCubemap)
    {
        Components[1].Type = CT_Color;
        Components[1].Function = FVF_Diffuse;
        Components[2].Type = CT_Float2;
        Components[2].Function = FVF_TexCoord0;
    }
    else
    {
        Components[1].Type = CT_Float3;
        Components[1].Function = FVF_Normal;
        Components[2].Type = CT_Color;
        Components[2].Function = FVF_Diffuse;
    }
    return 3;
}

// 0x001563f2
void FCanvasUtil::GetStreamData(void* Dest)
{
    if (!bCubemap)
        memcpy(Dest, Vertices.GetData(), Vertices.Num() * sizeof(FCanvasVertex));
    else
        memcpy(Dest, CubeVertices.GetData(), CubeVertices.Num() * sizeof(FCanvasCubeVertex));
}

// 0x00156506. the render device frees what it made for the target.
FAuxRenderTarget::~FAuxRenderTarget()
{
    UClient* Client = UTexture::__Client;
    if (Client && Client->Viewports.GetData() && Client->Viewports.GetData()[0]->RenDev && CacheId)
        Client->Viewports.GetData()[0]->RenDev->FlushResource(CacheId);
}

// 0x00156445
void FCanvasUtil::GetRawStreamData(void** Dest, INT FirstVertex)
{
    *Dest = reinterpret_cast<BYTE*>(Vertices.GetData()) + FirstVertex * sizeof(FCanvasVertex);
}

// the blend of a one texel white texture that untextured lines draw with. each caller keeps its own set.
static UFinalBlend* WhiteBlend(FSolidColorTexture& Texture, UProxyBitmapMaterial*& Proxy, UFinalBlend*& Blend)
{
    if (!Proxy)
    {
        Proxy = static_cast<UProxyBitmapMaterial*>(UObject::StaticConstructObject(UProxyBitmapMaterial::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Proxy));
        Proxy->SetTextureInterface(&Texture);
    }
    if (!Blend)
    {
        Blend = static_cast<UFinalBlend*>(UObject::StaticConstructObject(UFinalBlend::StaticClass()));
        GGlobalTempObjects->AddGlobalObject(reinterpret_cast<UObject**>(&Blend));
        Blend->Material = Proxy;
    }
    return Blend;
}

static void AddCanvasVertex(TArray<FCanvasVertex>& Vertices, FLOAT X, FLOAT Y, FLOAT Z, DWORD Diffuse, FLOAT U, FLOAT V)
{
    FCanvasVertex Vert;
    Vert.Position = FVector(X, Y, Z);
    Vert.Diffuse = Diffuse;
    Vert.U = U;
    Vert.V = V;
    Vertices.AddItem(Vert);
}

static DWORD DiffuseOf(FColor C)
{
    DWORD Diffuse;
    memcpy(&Diffuse, &C, sizeof(Diffuse));
    return Diffuse;
}

INT FLineVertexStream::GetComponents(FVertexComponent* Components)
{
    Components[0].Type = CT_Float3;
    Components[0].Function = FVF_Position;
    Components[1].Type = CT_Color;
    Components[1].Function = FVF_Diffuse;
    return 2;
}

void FLineVertexStream::GetStreamData(void* Dest)
{
    memcpy(Dest, Vertices.GetData(), Vertices.Num() * sizeof(FLineVertex));
}

FLineBatcher::FLineBatcher(FRenderInterface* InRI, UBOOL InZTest)
{
    RI = InRI;
    ZTest = InZTest;
    CacheId = MakeCacheId(RRT_VertexStream);
}

FLineBatcher::~FLineBatcher()
{
    Flush(0);
}

// 0x0015cc09. draws the lines untextured and unlit. PolyFlags is not used.
void FLineBatcher::Flush(DWORD PolyFlags)
{
    if (!Vertices.Num())
        return;
    const INT First = RI->SetDynamicStream(VS_FixedFunction, this);
    static FSolidColorTexture WhiteTexture(FColor(255, 255, 255, 255)); // 0x0049f8d4
    static UProxyBitmapMaterial* WhiteMaterial = NULL;                  // 0x0049f8d0
    static UFinalBlend* LineBlend = NULL;                               // 0x0049f8cc
    WhiteBlend(WhiteTexture, WhiteMaterial, LineBlend);
    LineBlend->ZTest = ZTest;
    RI->EnableLighting(0, 1, 0, NULL, 0, FSphere(FVector(0.f, 0.f, 0.f), 0.f), 0);
    RI->SetMaterial(LineBlend);
    RI->SetIndexBuffer(NULL, 0);
    RI->DrawPrimitive(PT_LineList, First, Vertices.Num() / 2, 0, Vertices.Num() - 1);
    Vertices.Empty(Vertices.Num());
}

// 0x00156f68
void FLineBatcher::DrawLine(const FVector& P1, const FVector& P2, FColor Color)
{
    const FColor C = RenderColor(Color);
    FLineVertex V;
    memcpy(&V.Color, &C, sizeof(V.Color));
    V.Position = P1;
    Vertices.AddItem(V);
    V.Position = P2;
    Vertices.AddItem(V);
}

// 0x00156ffc. the colour is converted for the renderer here and again by DrawLine.
void FLineBatcher::DrawBox(const FBox& Box, FColor Color)
{
    const FColor C = RenderColor(Color);
    const FVector B[2] = { Box.Min, Box.Max };
    for (INT i = 0; i < 2; i++)
    {
        for (INT j = 0; j < 2; j++)
        {
            DrawLine(FVector(B[i].X, B[j].Y, B[0].Z), FVector(B[i].X, B[j].Y, B[1].Z), C);
            DrawLine(FVector(B[0].X, B[i].Y, B[j].Z), FVector(B[1].X, B[i].Y, B[j].Z), C);
            DrawLine(FVector(B[j].X, B[0].Y, B[i].Z), FVector(B[j].X, B[1].Y, B[i].Z), C);
        }
    }
}

// 0x0015592c. about how many pixels across a 640 wide screen one world unit at P covers.
static FLOAT ProjectedScale(FRenderInterface* RI, const FVector& P)
{
    const FMatrix M = RI->GetTransform(TT_WorldToCamera) * RI->GetTransform(TT_CameraToScreen);
    const FLOAT W = ((M.M[2][3] * P.Z + M.M[1][3] * P.Y) + M.M[0][3] * P.X) + M.M[3][3];
    // the xbox takes each square root as x * rsqrt(x) with one newton step
    const FLOAT XScale = appSqrt((M.M[0][1] * M.M[0][1] + M.M[0][2] * M.M[0][2]) + M.M[0][0] * M.M[0][0]);
    const FLOAT YScale = appSqrt((M.M[1][1] * M.M[1][1] + M.M[1][2] * M.M[1][2]) + M.M[1][0] * M.M[1][0]);
    return (YScale + XScale) * 0.5f / W * 640.f;
}

// 0x00157124. a negative NumSides picks 6 to 64 sides from the circle's size on screen.
void FLineBatcher::DrawCircle(const FVector& Base, const FVector& Normal, FColor Color, FLOAT Radius, INT NumSides)
{
    FVector X(0.f - Normal.Y, Normal.X, 0.f);
    if (X.X == 0.f && X.Y == 0.f)
        X = FVector(0.f, 0.f - Normal.Z, Normal.Y);
    // the xbox normalises with rsqrt and one newton step
    const FLOAT XSizeSquared = (X.Z * X.Z + X.Y * X.Y) + X.X * X.X;
    if (XSizeSquared != 0.f)
        X = X * appInvSqrt(XSizeSquared);
    FVector Y = Normal ^ X;
    const FLOAT YSizeSquared = (Y.Z * Y.Z + Y.Y * Y.Y) + Y.X * Y.X;
    if (YSizeSquared != 0.f)
        Y = Y * appInvSqrt(YSizeSquared);
    const FColor C = RenderColor(Color);
    if (NumSides < 0)
        NumSides = Clamp(appRound(ProjectedScale(RI, Base) * Radius * 0.628f), 6, 64);
    const FLOAT AngleStep = 6.2831855f / static_cast<FLOAT>(NumSides);
    FVector Last(Base.X + X.X * Radius, Base.Y + X.Y * Radius, Base.Z + X.Z * Radius);
    for (INT i = 1; i <= NumSides; i++)
    {
        // x87 sin and cos of the angle in extended precision
        const FLOAT S = static_cast<FLOAT>(sin(static_cast<double>(i) * AngleStep));
        const FLOAT Co = static_cast<FLOAT>(cos(static_cast<double>(i) * AngleStep));
        const FVector P(Base.X + (Co * X.X + S * Y.X) * Radius, Base.Y + (X.Y * Co + Y.Y * S) * Radius,
            Base.Z + (X.Z * Co + Y.Z * S) * Radius);
        DrawLine(Last, P, C);
        Last = P;
    }
}

// 0x0015749f. a circle facing the camera.
void FLineBatcher::DrawSphere(const FVector& Base, FColor Color, FLOAT Radius, INT NumSides)
{
    const FMatrix M = RI->GetTransform(TT_WorldToCamera) * RI->GetTransform(TT_CameraToScreen);
    const FLOAT X = M.M[0][0] * Base.X + M.M[2][0] * Base.Z + M.M[1][0] * Base.Y + M.M[3][0];
    const FLOAT Y = M.M[0][1] * Base.X + M.M[2][1] * Base.Z + M.M[1][1] * Base.Y + M.M[3][1];
    const FLOAT W = M.M[0][3] * Base.X + M.M[2][3] * Base.Z + M.M[1][3] * Base.Y + M.M[3][3];
    // how the screen position changes along each world axis
    const FVector DX(M.M[0][0] * W - M.M[0][3] * X, M.M[1][0] * W - M.M[1][3] * X, M.M[2][0] * W - M.M[2][3] * X);
    const FVector DY(M.M[0][1] * W - M.M[0][3] * Y, M.M[1][1] * W - M.M[1][3] * Y, M.M[2][1] * W - M.M[2][3] * Y);
    DrawCircle(Base, DX ^ DY, Color, Radius, NumSides);
}

// 0x001579ef. Base is the tip and the rim is Height along Dir; four lines join the tip to the rim.
void FLineBatcher::DrawCone(const FVector& Base, const FVector& Dir, FColor Color, FLOAT Radius, FLOAT Height, INT NumSides)
{
    if (Radius == 0.f || Height == 0.f)
        return;
    // the xbox normalises with rsqrt and one newton step
    FVector D = Dir;
    FLOAT SizeSquared = (D.Z * D.Z + D.Y * D.Y) + D.X * D.X;
    if (SizeSquared != 0.f)
        D = D * appInvSqrt(SizeSquared);
    DrawCircle(FVector(Base.X + D.X * Height, Base.Y + D.Y * Height, Base.Z + D.Z * Height), D, Color, Radius, NumSides);
    const FColor C = RenderColor(Color);
    FVector X(0.f - D.Y, D.X, 0.f);
    if (X.X == 0.f && D.X == 0.f)
        X = FVector(0.f, 0.f - D.Z, D.Y);
    SizeSquared = (X.Z * X.Z + X.Y * X.Y) + X.X * X.X;
    if (SizeSquared != 0.f)
        X = X * appInvSqrt(SizeSquared);
    X = X * Radius;
    FVector Y = D ^ X;
    SizeSquared = (Y.Z * Y.Z + Y.Y * Y.Y) + Y.X * Y.X;
    if (SizeSquared != 0.f)
        Y = Y * appInvSqrt(SizeSquared);
    Y = Y * Radius;
    SizeSquared = (D.Z * D.Z + D.Y * D.Y) + D.X * D.X;
    if (SizeSquared != 0.f)
        D = D * appInvSqrt(SizeSquared);
    D = D * Height;
    FVector Last(Base.X + X.X, Base.Y + X.Y, Base.Z + X.Z);
    for (INT i = 0; i < 32; i++)
    {
        // x87 sin and cos in extended precision
        const double Angle = static_cast<double>(i + 1) * 0.19634955f;
        const double S = sin(Angle);
        const FLOAT Co = static_cast<FLOAT>(cos(Angle));
        const FVector P((Base.X + Co * X.X) + static_cast<FLOAT>(Y.X * S), (Base.Y + X.Y * Co) + static_cast<FLOAT>(Y.Y * S),
            (Base.Z + X.Z * Co) + static_cast<FLOAT>(Y.Z * S));
        if (i == 0 || i == 8 || i == 16 || i == 24)
            DrawLine(Base, FVector(Last.X + D.X, Last.Y + D.Y, Last.Z + D.Z), C);
        Last = P;
    }
}

// 0x00157f30. 48 units long with a 16 unit head, both times the draw scale.
void FLineBatcher::DrawDirectionalArrow(const FVector& InLocation, const FRotator& InRotation, FColor InColor, FLOAT InDrawScale)
{
    const FColor C = RenderColor(InColor);
    const FCoords Coords = GMath.UnitCoords / InRotation;
    const FLOAT HeadSize = InDrawScale * 16.f;
    const FLOAT Length = InDrawScale * 48.f;
    const FVector Tip = InLocation + Coords.XAxis * Length;
    DrawLine(Tip, InLocation, C);
    const FVector Back = InLocation + Coords.XAxis * HeadSize;
    DrawLine(Tip, Back + Coords.YAxis * HeadSize, C);
    DrawLine(Tip, Back - Coords.YAxis * HeadSize, C);
    DrawLine(Tip, Back + Coords.ZAxis * HeadSize, C);
    DrawLine(Tip, Back - Coords.ZAxis * HeadSize, C);
}

// 0x00158e91
void FCanvasUtil::DrawTile_TriHack(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2, FLOAT Z,
    UMaterial* InMaterial, FColor Color)
{
    const DWORD Diffuse = DiffuseOf(RenderColor(Color));
    BeginPrimitive(PT_TriangleList, InMaterial);
    INT USize = 1, VSize = 1;
    if (InMaterial)
    {
        USize = InMaterial->MaterialUSize();
        VSize = InMaterial->MaterialVSize();
    }
    const FLOAT InvU = 1.f / static_cast<FLOAT>(USize);
    const FLOAT InvV = 1.f / static_cast<FLOAT>(VSize);
    AddCanvasVertex(Vertices, X1, Y1, Z, Diffuse, InvU * U1, InvV * V1);
    AddCanvasVertex(Vertices, X2, Y1, Z, Diffuse, InvU * U2, InvV * V1);
    AddCanvasVertex(Vertices, X2, Y2, Z, Diffuse, InvU * U2, InvV * V2);
    NumPrimitives++;
}

// a font character's index, with an ampersand taking the next character underlined
static INT StringCharIndex(UFont* Font, const TCHAR* Text, INT i, UBOOL bUnderline, UBOOL& bNextUnderline, UBOOL& bEnd)
{
    bNextUnderline = 0;
    bEnd = 0;
    INT Index = Font->RemapChar(Text[i]);
    if (bUnderline)
        Index = Font->RemapChar('_');
    Index &= 0xff;
    if (Text[i] == '&')
    {
        const TCHAR Next = Text[i + 1];
        if (!Next)
        {
            bEnd = 1;
            return Index;
        }
        if (Next != '&')
        {
            bNextUnderline = 1;
            Index = Font->RemapChar(Next) & 0xff;
        }
    }
    return Index;
}

// 0x0015a471. returns where the text ended across, from X. with bCenter the text is centred on (X, Y). the colour is
// converted for the renderer here and again by DrawTile.
static INT DrawCanvasString(FCanvasUtil* Util, INT X, INT Y, const TCHAR* Text, UFont* Font, FColor Color, FLOAT ScaleX, FLOAT ScaleY,
    bool bCenter)
{
    FString PortText;
    Text = PortConsoleText(Text, PortText);
    INT XOffset = 0;
    INT YOffset = 0;
    UBOOL bUnderline = 0;
    if (bCenter)
    {
        INT Width = 0, Height = 0;
        for (INT i = 0; Text[i]; i++)
        {
            UBOOL bNextUnderline, bEnd;
            const INT Index = StringCharIndex(Font, Text, i, bUnderline, bNextUnderline, bEnd);
            if (bEnd)
                break;
            if (Index >= Font->Characters.Num())
                continue;
            const FFontCharacter& Char = Font->Characters[Index];
            if (Char.TextureIndex >= Font->Textures.Num() || !Font->Textures[Char.TextureIndex])
                continue;
            INT W = static_cast<INT>(static_cast<FLOAT>(Char.USize) * ScaleX);
            const INT H = static_cast<INT>(static_cast<FLOAT>(Char.VSize) * ScaleY);
            if (bUnderline && W >= 0)
                W = 0;
            Width += W;
            bUnderline = bNextUnderline;
            if (Height < H)
                Height = H;
        }
        XOffset = Width / -2;
        YOffset = Height / -2;
    }
    const FColor C = RenderColor(Color);
    bUnderline = 0;
    INT UnderlineWidth = 0;
    for (INT i = 0; Text[i]; i++)
    {
        UBOOL bNextUnderline, bEnd;
        const INT Index = StringCharIndex(Font, Text, i, bUnderline, bNextUnderline, bEnd);
        if (bEnd)
            return XOffset;
        if (Index >= Font->Characters.Num())
            continue;
        const FFontCharacter& Char = Font->Characters[Index];
        if (Char.TextureIndex >= Font->Textures.Num())
            continue;
        UTexture* Tex = Font->Textures[Char.TextureIndex];
        if (!Tex)
            continue;
        // port: the texels of a mod's HD page for this font, 1 for the game's own
        const FLOAT HdScale = PortFontTextureScale(Font, Tex);
        const INT Scaled = static_cast<INT>(static_cast<FLOAT>(Char.USize) * ScaleX);
        INT W = (bUnderline && Scaled >= UnderlineWidth) ? UnderlineWidth : Scaled;
        Util->DrawTile(static_cast<FLOAT>(X + XOffset), static_cast<FLOAT>(YOffset + Y), static_cast<FLOAT>(X + XOffset + W),
            static_cast<FLOAT>(static_cast<INT>(static_cast<FLOAT>(Char.VSize) * ScaleY) + YOffset + Y), static_cast<FLOAT>(Char.StartU) * HdScale,
            static_cast<FLOAT>(Char.StartV) * HdScale, (static_cast<FLOAT>(W) / ScaleX + static_cast<FLOAT>(Char.StartU)) * HdScale,
            static_cast<FLOAT>(Char.VSize + Char.StartV) * HdScale, 0.f, Tex, C);
        if (bUnderline)
            W = UnderlineWidth;
        bUnderline = bNextUnderline;
        if (bNextUnderline)
            UnderlineWidth = Scaled;
        else
            XOffset += W;
    }
    return XOffset;
}

INT FCanvasUtil::DrawString(INT X, INT Y, const TCHAR* Text, UFont* Font, FColor Color, FLOAT ScaleX, FLOAT ScaleY, bool bCenter)
{
    // port: the string moves as one piece when the 2D is re-anchored
    INT Result = 0;
    PortGroup([&] { Result = DrawCanvasString(this, X, Y, Text, Font, Color, ScaleX, ScaleY, bCenter); });
    return Result;
}

// 0x0015ce6d. an untextured line in canvas pixels.
void FCanvasUtil::DrawLine(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FColor Color)
{
    const DWORD Diffuse = DiffuseOf(RenderColor(Color));
    static FSolidColorTexture WhiteTexture(FColor(255, 255, 255, 255)); // 0x0049f8f4
    static UProxyBitmapMaterial* WhiteMaterial = NULL;                  // 0x0049f8f0
    static UFinalBlend* LineBlend = NULL;                               // 0x0049f8ec
    BeginPrimitive(PT_LineList, WhiteBlend(WhiteTexture, WhiteMaterial, LineBlend));
    AddCanvasVertex(Vertices, X1, Y1, 0.f, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X2, Y2, 0.f, Diffuse, 0.f, 0.f);
    NumPrimitives++;
}

// 0x0015d025. the outline of a rectangle.
void FCanvasUtil::DrawPoint(FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT Z, FColor Color)
{
    const DWORD Diffuse = DiffuseOf(RenderColor(Color));
    static FSolidColorTexture WhiteTexture(FColor(255, 255, 255, 255)); // 0x0049f914
    static UProxyBitmapMaterial* WhiteMaterial = NULL;                  // 0x0049f910
    static UFinalBlend* PointBlend = NULL;                              // 0x0049f90c
    BeginPrimitive(PT_LineList, WhiteBlend(WhiteTexture, WhiteMaterial, PointBlend));
    AddCanvasVertex(Vertices, X1, Y1, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X2, Y1, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X2, Y1, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X2, Y2, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X2, Y2, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X1, Y2, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X1, Y2, Z, Diffuse, 0.f, 0.f);
    AddCanvasVertex(Vertices, X1, Y1, Z, Diffuse, 0.f, 0.f);
    NumPrimitives += 4;
}

// two triangles for an icon, in the icon colour as it is
static void AddIconQuad(FCanvasUtil* Util, const FVector* P, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2)
{
    const DWORD Diffuse = DiffuseOf(Util->IconColor);
    AddCanvasVertex(Util->Vertices, P[0].X, P[0].Y, P[0].Z, Diffuse, U1, V1);
    AddCanvasVertex(Util->Vertices, P[1].X, P[1].Y, P[1].Z, Diffuse, U2, V1);
    AddCanvasVertex(Util->Vertices, P[2].X, P[2].Y, P[2].Z, Diffuse, U2, V2);
    AddCanvasVertex(Util->Vertices, P[0].X, P[0].Y, P[0].Z, Diffuse, U1, V1);
    AddCanvasVertex(Util->Vertices, P[2].X, P[2].Y, P[2].Z, Diffuse, U2, V2);
    AddCanvasVertex(Util->Vertices, P[3].X, P[3].Y, P[3].Z, Diffuse, U1, V2);
    Util->NumPrimitives += 2;
}

static FLOAT IconUSize(UMaterial* M)
{
    return static_cast<FLOAT>(M ? M->MaterialUSize() : 1);
}

static FLOAT IconVSize(UMaterial* M)
{
    return static_cast<FLOAT>(M ? M->MaterialVSize() : 1);
}

// 0x0015a75e
void FCanvasUtil::DrawIcon(UMaterial* InMaterial, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2)
{
    BeginPrimitive(PT_TriangleList, InMaterial);
    if (XL == 0.f)
        XL = IconUSize(InMaterial);
    if (YL == 0.f)
        YL = IconVSize(InMaterial);
    const FLOAT X1 = InvIconCanvasWidth * X;
    const FLOAT X2 = InvIconCanvasWidth * XL + X1;
    const FLOAT Y1 = InvIconCanvasHeight * Y;
    const FLOAT Y2 = InvIconCanvasHeight * YL + Y1;
    const FVector P[4] = { FVector(X1, Y1, IconZ), FVector(X2, Y1, IconZ), FVector(X2, Y2, IconZ), FVector(X1, Y2, IconZ) };
    AddIconQuad(this, P, U1, V1, U2, V2);
}

// 0x0015aa33. centred on (X, Y).
void FCanvasUtil::DrawIconCenter(UMaterial* InMaterial, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U1, FLOAT V1, FLOAT U2, FLOAT V2)
{
    BeginPrimitive(PT_TriangleList, InMaterial);
    if (XL == 0.f)
        XL = IconUSize(InMaterial);
    if (YL == 0.f)
        YL = IconVSize(InMaterial);
    const FLOAT X1 = (X - XL * 0.5f) * InvIconCanvasWidth;
    const FLOAT X2 = XL * InvIconCanvasWidth + X1;
    const FLOAT Y1 = (Y - YL * 0.5f) * InvIconCanvasHeight;
    const FLOAT Y2 = InvIconCanvasHeight * YL + Y1;
    const FVector P[4] = { FVector(X1, Y1, IconZ), FVector(X2, Y1, IconZ), FVector(X2, Y2, IconZ), FVector(X1, Y2, IconZ) };
    AddIconQuad(this, P, U1, V1, U2, V2);
}

// 0x0015ad2a. centred on (X, Y), scaled about its centre, then turned in the screen plane.
void FCanvasUtil::DrawRotatedIcon(FLOAT Angle, UMaterial* InMaterial, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U1, FLOAT V1, FLOAT U2,
    FLOAT V2, FLOAT ScaleX, FLOAT ScaleY)
{
    BeginPrimitive(PT_TriangleList, InMaterial);
    if (XL == 0.f)
        XL = IconUSize(InMaterial);
    if (YL == 0.f)
        YL = IconVSize(InMaterial);
    FLOAT X1 = InvIconCanvasWidth * X;
    FLOAT Y1 = InvIconCanvasHeight * Y;
    FLOAT Y2 = InvIconCanvasHeight * YL + Y1;
    FLOAT X2 = InvIconCanvasWidth * XL + X1;
    const FLOAT HalfY = (Y2 - Y1) * 0.5f;
    const FLOAT HalfX = (X2 - X1) * 0.5f;
    Y1 -= HalfY;
    Y2 -= HalfY;
    X1 -= HalfX;
    X2 -= HalfX;
    const FLOAT CenterY = (Y2 + Y1) * 0.5f;
    const FLOAT CenterX = (X2 + X1) * 0.5f;
    if (ScaleX != 1.f)
    {
        X1 = (X1 - CenterX) * ScaleX + CenterX;
        X2 = (X2 - CenterX) * ScaleX + CenterX;
    }
    if (ScaleY != 1.f)
    {
        Y1 = (Y1 - CenterY) * ScaleY + CenterY;
        Y2 = (Y2 - CenterY) * ScaleY + CenterY;
    }
    FVector P[4] = { FVector(X1, Y1, IconZ), FVector(X2, Y1, IconZ), FVector(X2, Y2, IconZ), FVector(X1, Y2, IconZ) };
    if (Angle != 0.f)
    {
        const FVector Axis(0.f, 0.f, 1.f);
        const FVector Center(CenterX, CenterY, 0.f);
        for (INT i = 0; i < 4; i++)
            P[i] = RotateAboutAxis(FVector(P[i].X - CenterX, P[i].Y - CenterY, IconZ), Axis, static_cast<INT>(Angle)) + Center;
    }
    AddIconQuad(this, P, U1, V1, U2, V2);
}

// 0x001568be. corners 0 to 3 are one end and 4 to 7 the other.
void FFrustumLineStream::SetCorners(const FVector* Corners)
{
    static const BYTE Lines[48] = {
        0, 1, 0, 4, 1, 4, 4, 5, 1, 2, 1, 5, 2, 5, 5, 6, 2, 3, 2, 6, 3, 6, 6, 7, 3, 0, 3, 7, 0, 7, 7, 4,
        0, 6, 1, 7, 2, 4, 3, 5, 0, 2, 1, 3, 4, 6, 5, 7,
    };
    NumVertices = 0;
    for (INT i = 0; i < 48; i++)
    {
        Vertices[NumVertices].Position = Corners[Lines[i]];
        Vertices[NumVertices].Color = 0xff0000ff;
        NumVertices++;
    }
}

// 0x0015b527
void FFrustumLineStream::Draw(const FVector* Corners)
{
    SetCorners(Corners);
    const INT First = RI->SetDynamicStream(VS_FixedFunction, this);
    RI->DrawPrimitive(PT_LineList, First, 24, 0, 47);
}
