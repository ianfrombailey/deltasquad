#include "EngineClasses.h"

// ---------------------------------------------------------------------------------------------- serializers

// 0x00062166
static FArchive& operator<<(FArchive& Ar, FDecoInfo& D)
{
    return Ar << D.Location << D.Rotation << D.Scale << D.TempScale << D.Color << D.Distance;
}

// 0x0006952e
static FArchive& operator<<(FArchive& Ar, FDecoSectorInfo& D)
{
    return Ar << D.DecoInfo << D.Location << D.Radius;
}

// 0x00069cde
static FArchive& operator<<(FArchive& Ar, FDecorationLayerData& D)
{
    return Ar << D.Sectors;
}

// 0x00062142
static FArchive& operator<<(FArchive& Ar, FNormalPair& N)
{
    return Ar << N.Normal1 << N.Normal2;
}

// ---------------------------------------------------------------------------------------------- terrain sector

// 0x0006b6b9
void UTerrainSector::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    if (Ar.Ver() < 94)
    {
        FBox OldBox;
        INT  Unused[4];
        Ar << OldBox;
        Ar.Serialize(Unused, sizeof(Unused));
    }
    Ar << Info << Unknown58 << Unknown5C << Unknown60 << Unknown64;
    if (Ar.Ver() < 117)
    {
        // the eight corners of the old box
        BoundingBox = FBox();
        for (INT i = 0; i < 8; i++)
        {
            FVector Corner;
            Ar << Corner;
            BoundingBox += Corner;
        }
    }
    else
    {
        Ar << BoundingBox;
    }
    Ar << Unknown30;
    if (Ar.Ver() < 89)
    {
        UObject* OldObject = nullptr;
        Ar << OldObject;
    }
    if (Ar.Ver() < 117)
    {
        FRawColorStream OldColors;
        Ar << OldColors;
    }
    // the rest is rebuilt after loading and only counted
    if (Ar.IsLoading())
        Unknown80 = INDEX_NONE;
    if (!Ar.IsLoading() && !Ar.IsSaving())
    {
        Ar << Unknown88 << UnknownA0 << UnknownA4 << UnknownA8 << UnknownAC;
        Ar << Projectors << Unknown28 << Unknown80;
    }
}

// 0x0006b831. drops the entries whose object didn't load.
void UTerrainSector::PostLoad()
{
    Super::PostLoad();
    for (INT i = 0; i < Unknown30.Num(); )
    {
        if (Unknown30[i].Unknown0)
            i++;
        else
            Unknown30.Remove(i);
    }
}

// ---------------------------------------------------------------------------------------------- terrain info

// 0x000701eb
void ATerrainInfo::Serialize(FArchive& Ar)
{
    Super::Serialize(Ar);
    Ar << Sectors << Vertices << SectorsX << SectorsY << FaceNormals;
    if (Ar.Ver() < 83)
    {
        TArray<FQuat> OldQuats;
        Ar << OldQuats;
    }
    Ar.Serialize(ToWorld, sizeof(ToWorld));
    Ar.Serialize(ToHeightmap, sizeof(ToHeightmap));
    if (Ar.Ver() < 76)
        Ar << OldHeightmap;
    Ar << HeightmapX << HeightmapY;
    if (Ar.Ver() > 74 && Ar.Ver() < 82)
    {
        // sixteen old layer records
        for (INT i = 0; i < 16; i++)
        {
            INT     Unused;
            FString UnusedString;
            for (INT j = 0; j < 7; j++)
                Ar << Unused;
            Ar << UnusedString;
        }
    }
    if (Ar.IsLoading())
        OldTerrainMap = TerrainMap;
    if (Ar.Ver() == 86 || Ar.Ver() == 87)
        Ar << QuadVisibilityBitmap;
    if (Ar.Ver() < 115)
    {
        for (INT i = 0; i < DecoLayers.Num(); i++)
        {
            DecoLayers[i].LitDirectional = 0;
            DecoLayers[i].DisregardTerrainLighting = 0;
        }
    }
    if (Ar.Ver() < 119)
    {
        for (INT i = 0; i < DecoLayers.Num(); i++)
            DecoLayers[i].RandomYaw = 0;
    }
    if (Ar.Ver() >= 117)
        Ar << VertexColors;
    if (!Ar.IsSaving() && !Ar.IsLoading())
    {
        Ar << SelectedVertices << DecoLayerData << ShowGrid << OldTerrainMap << Projectors << Primitive;
        Ar << VertexStreams << PaintedColor << RenderCombinations << CollapsedLayers;
    }
}

// ---------------------------------------------------------------------------------------------- collision

UBOOL ATerrainInfo::GetQuadVisibilityBitmap(INT X, INT Y)
{
    const INT Index = Y * HeightmapX + X;
    return (QuadVisibilityBitmap[Index >> 5] & (1 << (Index & 31))) != 0;
}

UBOOL ATerrainInfo::GetEdgeTurnBitmap(INT X, INT Y)
{
    const INT Index = Y * HeightmapX + X;
    return (EdgeTurnBitmap[Index >> 5] & (1 << (Index & 31))) != 0;
}

UMaterial* ATerrainInfo::GetQuadDomMaterialBitmap(INT X, INT Y)
{
    if (QuadDomMaterialBitmap.Num() <= 0)
        return nullptr;
    return QuadDomMaterialBitmap[Y * HeightmapX + X];
}

FTerrainVertex* ATerrainInfo::GetVertexFromStreamData(INT X, INT Y)
{
    UTerrainSector* Sector = Sectors[(Y / TerrainSectorSize) * SectorsX + X / TerrainSectorSize];
    const INT Index = (Y - Sector->Unknown64) * (Sector->Unknown58 + 1) + Sector->Unknown84 - Sector->Unknown60 + X;
    return &VertexStreams[Sector->Unknown80].Vertices[Index];
}

// one triangle of a quad for LineCheckWithQuad (inlined twice on the xbox). the plane goes
// through PlanePoint.
static UBOOL LineCheckTriangle(ATerrainInfo* Terrain, INT X, INT Y, const FVector& A, const FVector& B, const FVector& C,
    const FVector& PlanePoint, FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags)
{
    const FLOAT  Sign = Terrain->Inverted ? -1.f : 1.f;
    const FVector Normal = (Terrain->Inverted ? (C - A) ^ (B - A) : (B - A) ^ (C - A)).SafeNormal();
    const FVector Dir = End - Start;
    if ((Dir | Normal) >= -0.0001f)
        return 0;

    const FLOAT   T = ((PlanePoint | Normal) - (End | Normal)) / ((Start - End) | Normal);
    const FVector Hit = End + (Start - End) * T;
    if (Result.Actor && (Hit - Start).SizeSquared() >= (Result.Location - Start).SizeSquared())
        return 0;
    const FLOAT OneOverLengthSquared = 1.f / Dir.SizeSquared();
    const FLOAT Time = ((Hit - Start) | Dir) * OneOverLengthSquared;
    if (Time < 0.f || Time > 1.f)
        return 0;

    // inside all three edges, with Extent.X of slack scaled by each edge's length
    const FVector SideNormal = Normal * Sign;
    const FVector EdgeAB = (B - A) ^ SideNormal;
    if ((Hit | EdgeAB) - (A | EdgeAB) > Extent.X)
        return 0;
    const FVector EdgeBC = (C - B) ^ SideNormal;
    if ((Hit | EdgeBC) - (B | EdgeBC) > Extent.X)
        return 0;
    const FVector EdgeCA = (A - C) ^ SideNormal;
    if ((Hit | EdgeCA) - (C | EdgeCA) > Extent.X)
        return 0;

    Result.Location = Hit;
    Result.Normal = Normal;
    Result.Time = ((Result.Location - Start) | Dir) * OneOverLengthSquared;
    // pull back half a unit along the line
    Result.Time = Clamp(Result.Time - 0.5f * appInvSqrt(Dir.SizeSquared()), 0.f, 1.f);
    Result.Location = Start + Dir * Result.Time;
    Result.Material = (TraceFlags & 0x1000) ? Terrain->GetQuadDomMaterialBitmap(X, Y) : nullptr;
    Result.Actor = Terrain;
    if (Terrain->Owner)
    {
        const FCoords Coords = Terrain->Owner->ToWorld();
        const FVector N = Result.Normal;
        Result.Normal = FVector(N | Coords.XAxis, N | Coords.YAxis, N | Coords.ZAxis);
    }
    return 1;
}

UBOOL ATerrainInfo::LineCheckWithQuad(INT X, INT Y, FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bHiddenQuads)
{
    if (bDeleteMe)
        return 0;
    if (!bHiddenQuads && !GetQuadVisibilityBitmap(X, Y))
        return 0;

    const UBOOL bTurned = GetEdgeTurnBitmap(X, Y);
    // corners (X, Y), (X + 1, Y), (X + 1, Y + 1), (X, Y + 1)
    FVector V[4];
    if (Vertices.Num() <= 0)
    {
        V[0] = GetVertexFromStreamData(X, Y)->Position;
        V[1] = GetVertexFromStreamData(X + 1, Y)->Position;
        V[2] = GetVertexFromStreamData(X + 1, Y + 1)->Position;
        V[3] = GetVertexFromStreamData(X, Y + 1)->Position;
    }
    else
    {
        V[0] = Vertices[Y * HeightmapX + X];
        V[1] = Vertices[Y * HeightmapX + X + 1];
        V[2] = Vertices[(Y + 1) * HeightmapX + X + 1];
        V[3] = Vertices[(Y + 1) * HeightmapX + X];
    }
    // the extent's height raises the surface (lowers it when inverted)
    const FLOAT Lift = Extent.Z * (Inverted ? -1.f : 1.f);
    for (INT i = 0; i < 4; i++)
        V[i].Z += Lift;

    // (0, 1, 2) and (0, 2, 3), or (0, 1, 3) and (3, 1, 2) when the diagonal is turned. the second triangle wins when closer.
    UBOOL bHit = 0;
    if (LineCheckTriangle(this, X, Y, V[0], V[1], bTurned ? V[3] : V[2], V[0], Result, End, Start, Extent, TraceFlags))
        bHit = 1;
    if (bTurned ? LineCheckTriangle(this, X, Y, V[3], V[1], V[2], V[2], Result, End, Start, Extent, TraceFlags)
                : LineCheckTriangle(this, X, Y, V[0], V[2], V[3], V[2], Result, End, Start, Extent, TraceFlags))
        bHit = 1;
    return bHit;
}

// whether the line from Start along Direction crosses Box, with 0.1 units of slack on the hit point (inlined on the xbox)
static UBOOL LineBoxAxis(FLOAT Min, FLOAT Max, FLOAT Start, FLOAT Direction, FLOAT OneOverDirection, FLOAT& Time, UBOOL& bStartIsOutside)
{
    if (Start < Min)
    {
        if (Direction <= 0.f)
            return 0;
        Time = (Min - Start) * OneOverDirection;
        bStartIsOutside = 1;
    }
    else if (Start > Max)
    {
        if (Direction >= 0.f)
            return 0;
        Time = (Max - Start) * OneOverDirection;
        bStartIsOutside = 1;
    }
    else
    {
        Time = 0.f;
    }
    return 1;
}

static UBOOL LineBoxIntersection(const FBox& Box, const FVector& Start, const FVector& Direction, const FVector& OneOverDirection)
{
    FVector Time;
    UBOOL   bStartIsOutside = 0;
    if (!LineBoxAxis(Box.Min.X, Box.Max.X, Start.X, Direction.X, OneOverDirection.X, Time.X, bStartIsOutside)
        || !LineBoxAxis(Box.Min.Y, Box.Max.Y, Start.Y, Direction.Y, OneOverDirection.Y, Time.Y, bStartIsOutside)
        || !LineBoxAxis(Box.Min.Z, Box.Max.Z, Start.Z, Direction.Z, OneOverDirection.Z, Time.Z, bStartIsOutside))
        return 0;
    if (!bStartIsOutside)
        return 1;
    const FLOAT MaxTime = Max(Time.X, Max(Time.Y, Time.Z));
    if (MaxTime < 0.f || MaxTime > 1.f)
        return 0;
    const FVector Hit = Start + Direction * MaxTime;
    return Hit.X > Box.Min.X - 0.1f && Hit.X < Box.Max.X + 0.1f && Hit.Y > Box.Min.Y - 0.1f && Hit.Y < Box.Max.Y + 0.1f
        && Hit.Z > Box.Min.Z - 0.1f && Hit.Z < Box.Max.Z + 0.1f;
}

UBOOL ATerrainInfo::LineCheck(FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bHiddenQuads)
{
    const FVector HEnd = WorldToHeightmap(End);
    const FVector HStart = WorldToHeightmap(Start);
    const FLOAT   ExtentX = Abs(Extent | ToHeightmap[1]);
    const FVector HDir = (HEnd - HStart).SafeNormal();

    FMemMark Mark(GMem);
    // zero extent lines skip whole sectors whose box they miss: 0 untested, 1 missed, 2 crossed
    BYTE*   SectorHits = nullptr;
    FVector Dir, OneOverDir;
    if (Extent.IsZero())
    {
        SectorHits = GMem.PushBytes(SectorsX * SectorsY, 16);
        memset(SectorHits, 0, SectorsX * SectorsY);
        Dir = End - Start;
        OneOverDir = FVector(1.f / Dir.X, 1.f / Dir.Y, 1.f / Dir.Z);
    }
    auto CheckQuad = [&](INT X, INT Y) -> UBOOL
    {
        if (SectorHits)
        {
            const INT Index = (Y / TerrainSectorSize) * SectorsX + X / TerrainSectorSize;
            if (!SectorHits[Index])
                SectorHits[Index] = LineBoxIntersection(Sectors[Index]->BoundingBox, Start, Dir, OneOverDir) ? 2 : 1;
            if (SectorHits[Index] == 1)
                return 0;
        }
        return LineCheckWithQuad(X, Y, Result, End, Start, Extent, TraceFlags, bHiddenQuads);
    };

    // the line in the heightmap's plane, lengthened by the extent at both ends
    const FLOAT StartX = HStart.X - HDir.X * ExtentX;
    const FLOAT EndX = HEnd.X + HDir.X * ExtentX;
    const FLOAT StartY = HStart.Y - HDir.Y * ExtentX;
    const FLOAT EndY = HEnd.Y + HDir.Y * ExtentX;
    const INT   MaxX = HeightmapX - 2;
    const INT   MaxY = HeightmapY - 2;
    UBOOL       bHit = 0;
    if ((StartX < 0.f && EndX < 0.f) || (StartY < 0.f && EndY < 0.f) || ((FLOAT)MaxX < StartX && (FLOAT)MaxX < EndX)
        || ((FLOAT)MaxY < StartY && (FLOAT)MaxY < EndY))
    {
        Mark.Pop();
        return 1;
    }

    Result.Actor = nullptr;
    const INT X0 = Clamp((INT)StartX, 0, MaxX);
    const INT X1 = Clamp((INT)EndX, 0, MaxX);
    if (X0 != X1)
    {
        // step along X, testing each column's quads the line (widened by the extent) passes over. stops once past
        // the first hit by more than the extent.
        const FLOAT Slope = (EndY - StartY) / (EndX - StartX);
        const FLOAT Offset = EndY - Slope * EndX;
        const INT   Step = X0 <= X1 ? 1 : -1;
        INT         HitX = 0;
        for (INT X = X0; Step * X <= Step * X1; X += Step)
        {
            FLOAT YA = (FLOAT)X * Slope + Offset;
            FLOAT YB = (FLOAT)(X + 1) * Slope + Offset;
            if (YB < YA)
                Exchange(YA, YB);
            const INT YMin = Clamp((INT)(YA - ExtentX), 0, MaxY);
            const INT YMax = Clamp((INT)(YB + ExtentX), 0, MaxY);
            for (INT Y = YMin; Y <= YMax; Y++)
            {
                if (CheckQuad(X, Y))
                {
                    if (!bHit)
                        HitX = X;
                    bHit = 1;
                }
            }
            if (bHit && ExtentX < (FLOAT)Abs(HitX - X))
                break;
        }
    }
    else
    {
        const INT Y0 = Clamp((INT)StartY, 0, MaxY);
        const INT Y1 = Clamp((INT)EndY, 0, MaxY);
        if (Y0 != Y1)
        {
            // the same along Y
            const FLOAT Slope = (EndX - StartX) / (EndY - StartY);
            const FLOAT Offset = EndX - Slope * EndY;
            const INT   Step = Y0 <= Y1 ? 1 : -1;
            INT         HitY = 0;
            for (INT Y = Y0; Step * Y <= Step * Y1; Y += Step)
            {
                FLOAT XA = (FLOAT)Y * Slope + Offset;
                FLOAT XB = (FLOAT)(Y + 1) * Slope + Offset;
                if (XB < XA)
                    Exchange(XA, XB);
                const INT XMin = Clamp((INT)(XA - ExtentX), 0, MaxX);
                const INT XMax = Clamp((INT)(XB + ExtentX), 0, MaxX);
                for (INT X = XMin; X <= XMax; X++)
                {
                    if (CheckQuad(X, Y))
                    {
                        if (!bHit)
                            HitY = Y;
                        bHit = 1;
                    }
                }
                if (bHit && ExtentX < (FLOAT)Abs(HitY - Y))
                    break;
            }
        }
        else
        {
            bHit = CheckQuad(X0, Y0);
        }
    }
    Mark.Pop();
    return !bHit;
}

UBOOL ATerrainInfo::PointCheck(FCheckResult& Result, const FVector& Location, const FVector& Extent, UBOOL bHiddenQuads)
{
    const UBOOL bMissed = LineCheck(Result, FVector(Location.X, Location.Y, Location.Z - Extent.Z),
        FVector(Location.X, Location.Y, Location.Z + Extent.Z), FVector(Extent.X, Extent.Y, 0.f), 0, bHiddenQuads);
    if (!bMissed)
        Result.Location.Z += Extent.Z;
    return bMissed;
}
