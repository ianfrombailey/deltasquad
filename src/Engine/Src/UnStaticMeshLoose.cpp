#include "EngineClasses.h"
#include "UnPushBuffer.h"

#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// ---------------------------------------------------------------------------------------------- port: loose static meshes of mods
// a mod holds StaticMeshes\<Package>\<Group>.<Name>.glb (or <Name>.glb for a mesh with no group). when the static mesh
// Package.Group.Name loads, its geometry is replaced by the file's: positions, normals, the first UV sets and vertex colours. what
// stays as the package has it: the materials (the mesh's slots), the collision, the lighting flags and so on, so a mesh can be
// swapped for a more detailed one that behaves the same. the file's material N is the mesh's material slot N. units are the
// game's units (one unit in the file is one unit in the game); the file's axes are the usual glTF ones (Y up, front towards +Z).
//
// the packages store a mesh's indices and section fields as 16 bits, so a mesh from a package holds 65535 vertices at most. a loose
// mesh over that (or with more than 65535 indices) is kept with 32-bit indices in memory instead (FRawIndexBuffer::WideIndices and
// the 32-bit section fields). such a mesh is drawn on its own, outside the static mesh batches, takes no projectors and has no
// compiled push buffer. a mesh that fits keeps the 16-bit path exactly as a package mesh has it.
// which mod's file is used follows the loose textures: the first mod in -MODS= that has one, if that mod is at or above the mod the
// mesh's package came from.

namespace
{
    // ------------------------------------------------------------------------------------------ a small JSON reader
    struct FJson
    {
        enum EKind { KNull, KBool, KNumber, KString, KArray, KObject } Kind = KNull;
        double Number = 0.0;
        bool Bool = false;
        std::string String;
        std::vector<FJson> Items;
        std::vector<std::pair<std::string, FJson>> Members;

        const FJson* Find(const char* Key) const
        {
            for (const auto& Member : Members)
            {
                if (Member.first == Key)
                    return &Member.second;
            }
            return nullptr;
        }
        double Num(const char* Key, double Default = 0.0) const
        {
            const FJson* Value = Find(Key);
            return Value && Value->Kind == KNumber ? Value->Number : Default;
        }
        int Int(const char* Key, int Default = -1) const { return static_cast<int>(Num(Key, Default)); }
    };

    struct FJsonReader
    {
        const char* At;
        const char* End;
        bool Failed = false;

        void Skip()
        {
            while (At < End && (*At == ' ' || *At == '\t' || *At == '\r' || *At == '\n'))
                At++;
        }
        bool Take(char Ch)
        {
            Skip();
            if (At < End && *At == Ch)
            {
                At++;
                return true;
            }
            return false;
        }
        std::string ReadString()
        {
            std::string Out;
            if (!Take('"'))
            {
                Failed = true;
                return Out;
            }
            while (At < End && *At != '"')
            {
                if (*At == '\\' && At + 1 < End)
                {
                    At++;
                    switch (*At)
                    {
                    case 'n': Out += '\n'; break;
                    case 't': Out += '\t'; break;
                    case 'r': Out += '\r'; break;
                    case 'b': Out += '\b'; break;
                    case 'f': Out += '\f'; break;
                    case 'u':
                    {
                        // names and uris only: the code point is kept when it is plain ASCII
                        unsigned Code = 0;
                        for (int i = 1; i <= 4 && At + i < End; i++)
                        {
                            const char C = At[i];
                            Code = Code * 16 + static_cast<unsigned>(C >= 'a' ? C - 'a' + 10 : C >= 'A' ? C - 'A' + 10 : C - '0');
                        }
                        Out += Code < 128 ? static_cast<char>(Code) : '?';
                        At += 4;
                        break;
                    }
                    default: Out += *At; break;
                    }
                    At++;
                }
                else
                {
                    Out += *At++;
                }
            }
            if (At < End)
                At++;
            else
                Failed = true;
            return Out;
        }
        FJson Read(int Depth = 0)
        {
            FJson Value;
            Skip();
            if (At >= End || Depth > 64)
            {
                Failed = true;
                return Value;
            }
            if (*At == '{')
            {
                At++;
                Value.Kind = FJson::KObject;
                if (!Take('}'))
                {
                    do
                    {
                        Skip();
                        std::string Key = ReadString();
                        if (!Take(':'))
                            Failed = true;
                        Value.Members.emplace_back(std::move(Key), Read(Depth + 1));
                    } while (!Failed && Take(','));
                    if (!Take('}'))
                        Failed = true;
                }
            }
            else if (*At == '[')
            {
                At++;
                Value.Kind = FJson::KArray;
                if (!Take(']'))
                {
                    do
                    {
                        Value.Items.push_back(Read(Depth + 1));
                    } while (!Failed && Take(','));
                    if (!Take(']'))
                        Failed = true;
                }
            }
            else if (*At == '"')
            {
                Value.Kind = FJson::KString;
                Value.String = ReadString();
            }
            else if (End - At >= 4 && !strncmp(At, "true", 4))
            {
                Value.Kind = FJson::KBool;
                Value.Bool = true;
                At += 4;
            }
            else if (End - At >= 5 && !strncmp(At, "false", 5))
            {
                Value.Kind = FJson::KBool;
                At += 5;
            }
            else if (End - At >= 4 && !strncmp(At, "null", 4))
            {
                At += 4;
            }
            else
            {
                char* Stop = nullptr;
                Value.Kind = FJson::KNumber;
                Value.Number = strtod(At, &Stop);
                if (Stop == At)
                    Failed = true;
                else
                    At = Stop;
            }
            return Value;
        }
    };

    // ------------------------------------------------------------------------------------------ the glb file
    struct FGlb
    {
        FJson Root;
        std::vector<unsigned char> Bin;
    };

    bool ReadFileBytes(const std::string& Path, std::vector<unsigned char>& Bytes)
    {
        FArchive* Reader = GFileManager->CreateFileReader(Path.c_str(), 0, GLogDetail);
        if (!Reader)
            return false;
        const INT Size = Reader->TotalSize();
        Bytes.resize(static_cast<size_t>(Size > 0 ? Size : 0));
        if (Size > 0)
            Reader->Serialize(Bytes.data(), Size);
        const UBOOL Ok = Reader->Close();
        delete Reader;
        return Ok != 0;
    }

    bool ReadGlb(const std::string& Path, FGlb& Out, std::string& Why)
    {
        std::vector<unsigned char> File;
        if (!ReadFileBytes(Path, File))
        {
            Why = "the file could not be read";
            return false;
        }
        const auto Word = [&](size_t At) {
            return static_cast<unsigned>(File[At]) | (static_cast<unsigned>(File[At + 1]) << 8) | (static_cast<unsigned>(File[At + 2]) << 16)
                | (static_cast<unsigned>(File[At + 3]) << 24);
        };
        if (File.size() < 20 || Word(0) != 0x46546C67u)
        {
            Why = "it is not a .glb file (no glTF header)";
            return false;
        }
        if (Word(4) != 2)
        {
            Why = "only glTF 2.0 is read";
            return false;
        }
        size_t At = 12;
        bool HaveJson = false;
        while (At + 8 <= File.size())
        {
            const size_t Length = Word(At);
            const unsigned Type = Word(At + 4);
            At += 8;
            if (At + Length > File.size())
            {
                Why = "the file is cut short";
                return false;
            }
            if (Type == 0x4E4F534Au && !HaveJson)
            {
                FJsonReader Reader;
                Reader.At = reinterpret_cast<const char*>(File.data() + At);
                Reader.End = Reader.At + Length;
                Out.Root = Reader.Read();
                if (Reader.Failed || Out.Root.Kind != FJson::KObject)
                {
                    Why = "the JSON part could not be read";
                    return false;
                }
                HaveJson = true;
            }
            else if (Type == 0x004E4942u && Out.Bin.empty())
            {
                Out.Bin.assign(File.begin() + At, File.begin() + At + Length);
            }
            At += (Length + 3) & ~static_cast<size_t>(3);
        }
        if (!HaveJson)
        {
            Why = "no JSON part";
            return false;
        }
        return true;
    }

    // ------------------------------------------------------------------------------------------ accessors
    // the values of an accessor as floats (Count x Components), or indices when Integer. false if it cannot be read.
    bool ReadAccessor(const FGlb& Glb, int Index, int& Components, std::vector<double>& Values, std::string& Why)
    {
        const FJson* Accessors = Glb.Root.Find("accessors");
        const FJson* Views = Glb.Root.Find("bufferViews");
        if (!Accessors || !Views || Index < 0 || Index >= static_cast<int>(Accessors->Items.size()))
        {
            Why = "a bad accessor";
            return false;
        }
        const FJson& Accessor = Accessors->Items[Index];
        if (Accessor.Find("sparse"))
        {
            Why = "sparse accessors are not read";
            return false;
        }
        const int ViewIndex = Accessor.Int("bufferView");
        if (ViewIndex < 0 || ViewIndex >= static_cast<int>(Views->Items.size()))
        {
            Why = "an accessor without a buffer view";
            return false;
        }
        const FJson& View = Views->Items[ViewIndex];
        if (View.Int("buffer", 0) != 0)
        {
            Why = "only the file's own binary buffer is read";
            return false;
        }
        const std::string Type = Accessor.Find("type") ? Accessor.Find("type")->String : "";
        Components = Type == "SCALAR" ? 1 : Type == "VEC2" ? 2 : Type == "VEC3" ? 3 : Type == "VEC4" ? 4 : 0;
        if (!Components)
        {
            Why = "an accessor type that is not read (" + Type + ")";
            return false;
        }
        const int ComponentType = Accessor.Int("componentType");
        int ComponentSize = 0;
        switch (ComponentType)
        {
        case 5120: case 5121: ComponentSize = 1; break;
        case 5122: case 5123: ComponentSize = 2; break;
        case 5125: case 5126: ComponentSize = 4; break;
        default: Why = "an unknown component type"; return false;
        }
        const bool Normalized = Accessor.Find("normalized") && Accessor.Find("normalized")->Bool;
        const size_t Count = static_cast<size_t>(Accessor.Int("count", 0));
        const size_t Stride = View.Int("byteStride", 0) > 0 ? static_cast<size_t>(View.Int("byteStride")) : static_cast<size_t>(ComponentSize * Components);
        const size_t Start = static_cast<size_t>(View.Int("byteOffset", 0)) + static_cast<size_t>(Accessor.Int("byteOffset", 0));
        if (Count && (Start + Stride * (Count - 1) + static_cast<size_t>(ComponentSize * Components) > Glb.Bin.size()))
        {
            Why = "an accessor reaches past the binary buffer";
            return false;
        }
        Values.resize(Count * static_cast<size_t>(Components));
        for (size_t i = 0; i < Count; i++)
        {
            const unsigned char* Element = Glb.Bin.data() + Start + i * Stride;
            for (int c = 0; c < Components; c++)
            {
                const unsigned char* P = Element + c * ComponentSize;
                double V = 0.0;
                switch (ComponentType)
                {
                case 5120: V = static_cast<signed char>(*P); if (Normalized) V = V / 127.0 < -1.0 ? -1.0 : V / 127.0; break;
                case 5121: V = *P; if (Normalized) V /= 255.0; break;
                case 5122: { short S; memcpy(&S, P, 2); V = S; if (Normalized) V = V / 32767.0 < -1.0 ? -1.0 : V / 32767.0; break; }
                case 5123: { unsigned short S; memcpy(&S, P, 2); V = S; if (Normalized) V /= 65535.0; break; }
                case 5125: { unsigned U; memcpy(&U, P, 4); V = U; break; }
                case 5126: { float F; memcpy(&F, P, 4); V = F; break; }
                }
                Values[i * static_cast<size_t>(Components) + static_cast<size_t>(c)] = V;
            }
        }
        return true;
    }

    // ------------------------------------------------------------------------------------------ transforms
    struct FMat4
    {
        double M[16]; // column major, as glTF has it: M[column * 4 + row]
        static FMat4 Identity()
        {
            FMat4 R;
            for (int i = 0; i < 16; i++)
                R.M[i] = (i % 5 == 0) ? 1.0 : 0.0;
            return R;
        }
        FMat4 operator*(const FMat4& B) const
        {
            FMat4 R;
            for (int c = 0; c < 4; c++)
                for (int r = 0; r < 4; r++)
                {
                    double Sum = 0.0;
                    for (int k = 0; k < 4; k++)
                        Sum += M[k * 4 + r] * B.M[c * 4 + k];
                    R.M[c * 4 + r] = Sum;
                }
            return R;
        }
    };

    FMat4 NodeMatrix(const FJson& Node)
    {
        FMat4 R = FMat4::Identity();
        if (const FJson* Matrix = Node.Find("matrix"))
        {
            if (Matrix->Items.size() == 16)
            {
                for (int i = 0; i < 16; i++)
                    R.M[i] = Matrix->Items[static_cast<size_t>(i)].Number;
            }
            return R;
        }
        double T[3] = {0, 0, 0}, S[3] = {1, 1, 1}, Q[4] = {0, 0, 0, 1};
        if (const FJson* V = Node.Find("translation"))
            for (size_t i = 0; i < 3 && i < V->Items.size(); i++)
                T[i] = V->Items[i].Number;
        if (const FJson* V = Node.Find("scale"))
            for (size_t i = 0; i < 3 && i < V->Items.size(); i++)
                S[i] = V->Items[i].Number;
        if (const FJson* V = Node.Find("rotation"))
            for (size_t i = 0; i < 4 && i < V->Items.size(); i++)
                Q[i] = V->Items[i].Number;
        const double Len = std::sqrt(Q[0] * Q[0] + Q[1] * Q[1] + Q[2] * Q[2] + Q[3] * Q[3]);
        if (Len > 0.0)
            for (double& Part : Q)
                Part /= Len;
        const double X = Q[0], Y = Q[1], Z = Q[2], W = Q[3];
        // rotation matrix, then scaled by columns, then the translation
        const double Rot[9] = {
            1 - 2 * (Y * Y + Z * Z), 2 * (X * Y + Z * W), 2 * (X * Z - Y * W),
            2 * (X * Y - Z * W), 1 - 2 * (X * X + Z * Z), 2 * (Y * Z + X * W),
            2 * (X * Z + Y * W), 2 * (Y * Z - X * W), 1 - 2 * (X * X + Y * Y),
        };
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++)
                R.M[c * 4 + r] = Rot[c * 3 + r] * S[c];
        R.M[12] = T[0];
        R.M[13] = T[1];
        R.M[14] = T[2];
        return R;
    }

    // ------------------------------------------------------------------------------------------ the mesh built from the file
    struct FBuiltVertex
    {
        FVector Position;
        FVector Normal;
        float UV[2][2];
        FColor Color;
        // a skinned mesh: up to eight joints (indices into the skin's joint list) and their weights
        unsigned short Joint[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        float Weight[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        int NumJoints = 0;
    };

    struct FBuiltMesh
    {
        std::vector<FBuiltVertex> Vertices;
        // by material slot: the triangles as indices into Vertices
        std::map<int, std::vector<unsigned>> Triangles;
        bool HasColor = false;
        bool HasUV1 = false;
        // the skin the file's skinned meshes use (only one is read), and the one the node being collected has
        int Skin = -1;
        int CurrentSkin = -1;
    };

    // glTF's axes to the game's: forward +Z to +X, up +Y to +Z, left +X to -Y. a mirror, so a triangle that is counter clockwise in the
    // file is clockwise in the game, which is how the game faces its front.
    FVector ToGame(double X, double Y, double Z)
    {
        return FVector(static_cast<FLOAT>(Z), static_cast<FLOAT>(-X), static_cast<FLOAT>(Y));
    }

    // the skeletal diagnostics also go to meshmod.log next to the game, as the game's own log only goes to the console
    void MeshModFile(const char* Format, ...)
    {
        char Text[1024];
        va_list Args;
        va_start(Args, Format);
        vsnprintf(Text, sizeof(Text), Format, Args);
        va_end(Args);
        if (FILE* File = fopen("meshmod.log", "ab"))
        {
            fprintf(File, "%s\n", Text);
            fclose(File);
        }
    }

    // a quarter turn about the up axis, k times
    FVector YawTurn(FVector P, int K)
    {
        for (int i = 0; i < (K & 3); i++)
            P = FVector(-P.Y, P.X, P.Z);
        return P;
    }

    bool CollectMesh(const FGlb& Glb, const FJson& Mesh, const FMat4& World, INT SlotCount, bool FlipWinding, FBuiltMesh& Out, std::string& Why)
    {
        const FJson* Primitives = Mesh.Find("primitives");
        if (!Primitives)
            return true;
        // the normal matrix: the inverse transpose of the upper 3x3, by cofactors
        const double* M = World.M;
        const double A[3][3] = {{M[0], M[4], M[8]}, {M[1], M[5], M[9]}, {M[2], M[6], M[10]}};
        double Cof[3][3];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
            {
                const int r1 = (r + 1) % 3, r2 = (r + 2) % 3, c1 = (c + 1) % 3, c2 = (c + 2) % 3;
                Cof[r][c] = A[r1][c1] * A[r2][c2] - A[r1][c2] * A[r2][c1];
            }
        const double Det = A[0][0] * Cof[0][0] + A[0][1] * Cof[0][1] + A[0][2] * Cof[0][2];
        // a mirrored node turns its triangles inside out
        const bool Mirrored = Det < 0.0;

        for (const FJson& Primitive : Primitives->Items)
        {
            const int Mode = Primitive.Int("mode", 4);
            if (Mode != 4 && Mode != 5 && Mode != 6)
                continue; // points and lines are not geometry here
            const FJson* Attributes = Primitive.Find("attributes");
            if (!Attributes)
                continue;
            int Components = 0;
            std::vector<double> Position, Normal, Uv0, Uv1, Color, Indices;
            if (Attributes->Int("POSITION") < 0 || !ReadAccessor(Glb, Attributes->Int("POSITION"), Components, Position, Why) || Components != 3)
            {
                if (Why.empty())
                    Why = "a primitive without positions";
                return false;
            }
            const size_t Count = Position.size() / 3;
            bool HaveNormal = false, HaveUv0 = false, HaveUv1 = false, HaveColor = false;
            int ColorComponents = 4;
            if (Attributes->Int("NORMAL") >= 0)
            {
                int C = 0;
                HaveNormal = ReadAccessor(Glb, Attributes->Int("NORMAL"), C, Normal, Why) && C == 3 && Normal.size() == Position.size();
            }
            if (Attributes->Int("TEXCOORD_0") >= 0)
            {
                int C = 0;
                HaveUv0 = ReadAccessor(Glb, Attributes->Int("TEXCOORD_0"), C, Uv0, Why) && C == 2 && Uv0.size() == Count * 2;
            }
            if (Attributes->Int("TEXCOORD_1") >= 0)
            {
                int C = 0;
                HaveUv1 = ReadAccessor(Glb, Attributes->Int("TEXCOORD_1"), C, Uv1, Why) && C == 2 && Uv1.size() == Count * 2;
            }
            if (Attributes->Int("COLOR_0") >= 0)
            {
                int C = 0;
                HaveColor = ReadAccessor(Glb, Attributes->Int("COLOR_0"), C, Color, Why) && (C == 3 || C == 4) && Color.size() == Count * static_cast<size_t>(C);
                ColorComponents = C;
            }
            Why.clear();

            // the joints and weights of a skinned node, in sets of four
            std::vector<double> Joints[2], Weights[2];
            bool HaveSkin[2] = {false, false};
            if (Out.CurrentSkin >= 0)
            {
                for (int Set = 0; Set < 2; Set++)
                {
                    const std::string JointKey = "JOINTS_" + std::to_string(Set), WeightKey = "WEIGHTS_" + std::to_string(Set);
                    if (Attributes->Int(JointKey.c_str()) < 0 || Attributes->Int(WeightKey.c_str()) < 0)
                        continue;
                    int CJ = 0, CW = 0;
                    HaveSkin[Set] = ReadAccessor(Glb, Attributes->Int(JointKey.c_str()), CJ, Joints[Set], Why) && CJ == 4 && Joints[Set].size() == Count * 4 &&
                        ReadAccessor(Glb, Attributes->Int(WeightKey.c_str()), CW, Weights[Set], Why) && CW == 4 && Weights[Set].size() == Count * 4;
                }
                Why.clear();
            }

            std::vector<unsigned> Order;
            if (Primitive.Int("indices") >= 0)
            {
                int C = 0;
                if (!ReadAccessor(Glb, Primitive.Int("indices"), C, Indices, Why) || C != 1)
                {
                    if (Why.empty())
                        Why = "bad indices";
                    return false;
                }
                Order.reserve(Indices.size());
                for (double Index : Indices)
                {
                    if (Index < 0 || static_cast<size_t>(Index) >= Count)
                    {
                        Why = "an index past the vertices";
                        return false;
                    }
                    Order.push_back(static_cast<unsigned>(Index));
                }
            }
            else
            {
                Order.resize(Count);
                for (size_t i = 0; i < Count; i++)
                    Order[i] = static_cast<unsigned>(i);
            }

            // the triangle list, from a strip or a fan when it is one
            std::vector<unsigned> List;
            if (Mode == 4)
            {
                List.assign(Order.begin(), Order.begin() + static_cast<long>(Order.size() / 3 * 3));
            }
            else if (Mode == 5)
            {
                for (size_t i = 2; i < Order.size(); i++)
                {
                    if (i & 1)
                        List.insert(List.end(), {Order[i - 1], Order[i - 2], Order[i]});
                    else
                        List.insert(List.end(), {Order[i - 2], Order[i - 1], Order[i]});
                }
            }
            else
            {
                for (size_t i = 2; i < Order.size(); i++)
                    List.insert(List.end(), {Order[0], Order[i - 1], Order[i]});
            }

            int Slot = Primitive.Int("material", 0);
            if (Slot < 0)
                Slot = 0;
            if (Slot >= SlotCount)
                Slot = SlotCount - 1;

            // the vertices of this primitive follow the earlier ones, so each material's vertices are mostly together
            const unsigned Base = static_cast<unsigned>(Out.Vertices.size());
            Out.Vertices.resize(Out.Vertices.size() + Count);
            for (size_t i = 0; i < Count; i++)
            {
                FBuiltVertex& V = Out.Vertices[Base + i];
                const double X = Position[i * 3], Y = Position[i * 3 + 1], Z = Position[i * 3 + 2];
                V.Position = ToGame(M[0] * X + M[4] * Y + M[8] * Z + M[12], M[1] * X + M[5] * Y + M[9] * Z + M[13], M[2] * X + M[6] * Y + M[10] * Z + M[14]);
                if (HaveNormal)
                {
                    const double NX = Normal[i * 3], NY = Normal[i * 3 + 1], NZ = Normal[i * 3 + 2];
                    const double Sign = Mirrored ? -1.0 : 1.0;
                    V.Normal = ToGame(Sign * (Cof[0][0] * NX + Cof[0][1] * NY + Cof[0][2] * NZ), Sign * (Cof[1][0] * NX + Cof[1][1] * NY + Cof[1][2] * NZ),
                        Sign * (Cof[2][0] * NX + Cof[2][1] * NY + Cof[2][2] * NZ)).SafeNormal();
                }
                else
                {
                    V.Normal = FVector(0.f, 0.f, 0.f);
                }
                V.UV[0][0] = HaveUv0 ? static_cast<float>(Uv0[i * 2]) : 0.f;
                V.UV[0][1] = HaveUv0 ? static_cast<float>(Uv0[i * 2 + 1]) : 0.f;
                V.UV[1][0] = HaveUv1 ? static_cast<float>(Uv1[i * 2]) : V.UV[0][0];
                V.UV[1][1] = HaveUv1 ? static_cast<float>(Uv1[i * 2 + 1]) : V.UV[0][1];
                for (int Set = 0; Set < 2; Set++)
                {
                    if (!HaveSkin[Set])
                        continue;
                    for (int k = 0; k < 4; k++)
                    {
                        const float W = static_cast<float>(Weights[Set][i * 4 + static_cast<size_t>(k)]);
                        if (W <= 0.f)
                            continue;
                        V.Joint[V.NumJoints] = static_cast<unsigned short>(Joints[Set][i * 4 + static_cast<size_t>(k)]);
                        V.Weight[V.NumJoints] = W;
                        V.NumJoints++;
                    }
                }
                if (HaveColor)
                {
                    const auto Byte = [](double C) { return static_cast<BYTE>(C <= 0.0 ? 0 : C >= 1.0 ? 255 : static_cast<int>(C * 255.0 + 0.5)); };
                    V.Color = FColor(Byte(Color[i * static_cast<size_t>(ColorComponents)]), Byte(Color[i * static_cast<size_t>(ColorComponents) + 1]),
                        Byte(Color[i * static_cast<size_t>(ColorComponents) + 2]), ColorComponents == 4 ? Byte(Color[i * 4 + 3]) : 255);
                }
                else
                {
                    V.Color = FColor(255, 255, 255, 255);
                }
            }
            Out.HasColor = Out.HasColor || HaveColor;
            Out.HasUV1 = Out.HasUV1 || HaveUv1;

            std::vector<unsigned>& Target = Out.Triangles[Slot];
            for (size_t t = 0; t + 2 < List.size(); t += 3)
            {
                const unsigned I0 = Base + List[t], I1 = Base + List[t + 1], I2 = Base + List[t + 2];
                // a node's mirror turns the triangle over, and so does the flip option; both together cancel
                if (Mirrored != FlipWinding)
                {
                    Target.push_back(I0);
                    Target.push_back(I2);
                    Target.push_back(I1);
                }
                else
                {
                    Target.push_back(I0);
                    Target.push_back(I1);
                    Target.push_back(I2);
                }
            }
            if (!HaveNormal)
            {
                // flat normals from the faces this primitive adds, smoothed over shared vertices
                for (size_t t = 0; t + 2 < List.size(); t += 3)
                {
                    FBuiltVertex& V0 = Out.Vertices[Base + List[t]];
                    FBuiltVertex& V1 = Out.Vertices[Base + List[t + 1]];
                    FBuiltVertex& V2 = Out.Vertices[Base + List[t + 2]];
                    FVector Face = (V2.Position - V0.Position) ^ (V1.Position - V0.Position);
                    if (Mirrored != FlipWinding)
                        Face = -Face;
                    V0.Normal = V0.Normal + Face;
                    V1.Normal = V1.Normal + Face;
                    V2.Normal = V2.Normal + Face;
                }
                for (size_t i = 0; i < Count; i++)
                    Out.Vertices[Base + i].Normal = Out.Vertices[Base + i].Normal.SafeNormal();
            }
        }
        return true;
    }

    bool CollectNode(const FGlb& Glb, int NodeIndex, const FMat4& Parent, INT SlotCount, bool FlipWinding, FBuiltMesh& Out, std::string& Why, int Depth)
    {
        const FJson* Nodes = Glb.Root.Find("nodes");
        if (!Nodes || NodeIndex < 0 || NodeIndex >= static_cast<int>(Nodes->Items.size()) || Depth > 64)
            return true;
        const FJson& Node = Nodes->Items[static_cast<size_t>(NodeIndex)];
        // glTF: a skinned mesh's own transform is ignored, its vertices are in the space the joints' inverse bind matrices start from
        const int SkinIndex = Node.Int("skin", -1);
        if (SkinIndex >= 0 && Node.Int("mesh") >= 0)
        {
            if (Out.Skin >= 0 && Out.Skin != SkinIndex)
            {
                Why = "the file uses more than one skin";
                return false;
            }
            Out.Skin = SkinIndex;
        }
        Out.CurrentSkin = SkinIndex >= 0 && Node.Int("mesh") >= 0 ? SkinIndex : -1;
        const FMat4 World = Out.CurrentSkin >= 0 ? FMat4::Identity() : Parent * NodeMatrix(Node);
        const int MeshIndex = Node.Int("mesh");
        const FJson* Meshes = Glb.Root.Find("meshes");
        if (MeshIndex >= 0 && Meshes && MeshIndex < static_cast<int>(Meshes->Items.size()))
        {
            if (!CollectMesh(Glb, Meshes->Items[static_cast<size_t>(MeshIndex)], World, SlotCount, FlipWinding, Out, Why))
                return false;
        }
        Out.CurrentSkin = -1;
        if (const FJson* Children = Node.Find("children"))
        {
            for (const FJson& Child : Children->Items)
            {
                if (!CollectNode(Glb, static_cast<int>(Child.Number), World, SlotCount, FlipWinding, Out, Why, Depth + 1))
                    return false;
            }
        }
        return true;
    }

    // ------------------------------------------------------------------------------------------ which file
    std::vector<std::string> GModNames;
    bool GModsRead = false;
    // per mod, the lower case package folders it holds under StaticMeshes
    std::vector<std::set<std::string>> GModPackages;
    // the same for SkeletalMeshes
    std::vector<std::set<std::string>> GModSkelPackages;

    std::string LowerText(std::string Text)
    {
        for (char& C : Text)
            C = static_cast<char>(tolower(static_cast<unsigned char>(C)));
        return Text;
    }

    void ReadMods()
    {
        GModsRead = true;
        std::string Rest = GActiveMods;
        while (!Rest.empty())
        {
            const size_t Cut = Rest.find(';');
            const std::string Name = Cut == std::string::npos ? Rest : Rest.substr(0, Cut);
            Rest = Cut == std::string::npos ? std::string() : Rest.substr(Cut + 1);
            if (!Name.empty())
                GModNames.push_back(Name);
        }
        INT Folders = 0;
        for (const std::string& Mod : GModNames)
        {
            GModSkelPackages.emplace_back();
            {
                const std::string SkelBase = std::string(appBaseDir()) + "..\\Mods\\" + Mod + "\\SkeletalMeshes\\";
                const TArray<FString> SkelPackages = GFileManager->FindFiles(*FString::Printf(TEXT("%s*"), SkelBase.c_str()), 0, 1);
                for (INT i = 0; i < SkelPackages.Num(); i++)
                {
                    GModSkelPackages.back().insert(LowerText(*SkelPackages[i]));
                    Folders++;
                }
            }
            GModPackages.emplace_back();
            const std::string Base = std::string(appBaseDir()) + "..\\Mods\\" + Mod + "\\StaticMeshes\\";
            const TArray<FString> Packages = GFileManager->FindFiles(*FString::Printf(TEXT("%s*"), Base.c_str()), 0, 1);
            for (INT i = 0; i < Packages.Num(); i++)
            {
                GModPackages.back().insert(LowerText(*Packages[i]));
                Folders++;
            }
        }
        GLog->Logf(TEXT("MeshMod: %d package folders of loose static meshes in %d mods"), Folders, static_cast<INT>(GModNames.size()));
    }

    INT PackageModIndex(const std::string& Filename)
    {
        std::string Path = "\\" + LowerText(Filename);
        for (char& C : Path)
        {
            if (C == '/')
                C = '\\';
        }
        const size_t At = Path.rfind("\\mods\\");
        if (At != std::string::npos)
        {
            const size_t Start = At + 6;
            const size_t End = Path.find('\\', Start);
            const std::string Name = Path.substr(Start, End == std::string::npos ? std::string::npos : End - Start);
            for (size_t i = 0; i < GModNames.size(); i++)
            {
                if (LowerText(GModNames[i]) == Name)
                    return static_cast<INT>(i);
            }
        }
        return static_cast<INT>(GModNames.size());
    }

    std::unordered_map<const UStaticMesh*, bool> GDone;
}

// the mesh's geometry from a mod's file. called while the mesh is loading, before its index buffer is compiled.
void PortApplyLooseStaticMesh(UStaticMesh* Mesh)
{
    if (!GModsRead)
        ReadMods();
    if (GModNames.empty() || !GDone.emplace(Mesh, true).second)
        return;

    // Package.Group.Name: the package is the folder, the rest is the file's name
    const std::string Path = Mesh->GetPathName();
    const size_t Dot = Path.find('.');
    if (Dot == std::string::npos || Dot + 1 >= Path.size())
        return;
    const std::string Package = Path.substr(0, Dot);
    const std::string FileName = Path.substr(Dot + 1) + ".glb";
    const std::string PackageKey = LowerText(Package);

    const ULinkerLoad* Linker = Mesh->GetLinker();
    const INT PackageMod = Linker ? PackageModIndex(*Linker->Filename) : static_cast<INT>(GModNames.size());

    std::string File;
    for (size_t m = 0; m < GModNames.size(); m++)
    {
        if (GModPackages[m].find(PackageKey) == GModPackages[m].end())
            continue;
        const std::string Candidate = std::string(appBaseDir()) + "..\\Mods\\" + GModNames[m] + "\\StaticMeshes\\" + Package + "\\" + FileName;
        if (GFileManager->FileSize(Candidate.c_str()) <= 0)
            continue;
        if (static_cast<INT>(m) > PackageMod)
        {
            GLog->Logf(TEXT("MeshMod: %s from mod %s is not used: the mesh's package comes from mod %s, which has priority"), Mesh->GetPathName(),
                GModNames[m].c_str(), GModNames[static_cast<size_t>(PackageMod)].c_str());
            return;
        }
        File = Candidate;
        break;
    }
    if (File.empty())
        return;

    const auto Left = [&](const std::string& Why) {
        GLog->Logf(TEXT("MeshMod: %s is left out: %s"), File.c_str(), Why.c_str());
    };

    const INT SlotCount = Mesh->Materials.Num();
    if (SlotCount <= 0)
    {
        Left("the mesh has no material slots");
        return;
    }
    FGlb Glb;
    std::string Why;
    if (!ReadGlb(File, Glb, Why))
    {
        Left(Why);
        return;
    }

    // the scene's root nodes, or every node nobody is the child of
    const FJson* Nodes = Glb.Root.Find("nodes");
    if (!Nodes || Nodes->Items.empty())
    {
        Left("no nodes");
        return;
    }
    std::vector<int> Roots;
    const FJson* Scenes = Glb.Root.Find("scenes");
    const int SceneIndex = Glb.Root.Int("scene", 0);
    if (Scenes && SceneIndex >= 0 && SceneIndex < static_cast<int>(Scenes->Items.size()))
    {
        if (const FJson* SceneNodes = Scenes->Items[static_cast<size_t>(SceneIndex)].Find("nodes"))
        {
            for (const FJson& Root : SceneNodes->Items)
                Roots.push_back(static_cast<int>(Root.Number));
        }
    }
    if (Roots.empty())
    {
        std::vector<bool> IsChild(Nodes->Items.size(), false);
        for (const FJson& Node : Nodes->Items)
        {
            if (const FJson* Children = Node.Find("children"))
            {
                for (const FJson& Child : Children->Items)
                {
                    if (Child.Number >= 0 && static_cast<size_t>(Child.Number) < IsChild.size())
                        IsChild[static_cast<size_t>(Child.Number)] = true;
                }
            }
        }
        for (size_t i = 0; i < IsChild.size(); i++)
        {
            if (!IsChild[i])
                Roots.push_back(static_cast<int>(i));
        }
    }

    // for a file that comes out inside out in the game
    static const bool FlipWinding = getenv("DELTASQUAD_GLB_FLIP") && getenv("DELTASQUAD_GLB_FLIP")[0] == '1';
    FBuiltMesh Built;
    for (int Root : Roots)
    {
        if (!CollectNode(Glb, Root, FMat4::Identity(), SlotCount, FlipWinding, Built, Why, 0))
        {
            Left(Why);
            return;
        }
    }
    if (Built.Vertices.empty() || Built.Triangles.empty())
    {
        Left("no triangles");
        return;
    }
    // each material's triangles get a run of vertices of their own (one used by two materials is there once for each). a section is drawn from the
    // span of vertices it uses, and the static mesh batches copy that span for every section: with the vertices in the file's order a section's span
    // is most of the mesh, so a few meshes in a batch pushed its 16-bit indices past the end and the geometry came out torn
    {
        std::vector<FBuiltVertex> Remapped;
        Remapped.reserve(Built.Vertices.size());
        std::vector<unsigned> Map(Built.Vertices.size());
        for (auto& Entry : Built.Triangles)
        {
            std::fill(Map.begin(), Map.end(), 0xffffffffu);
            for (unsigned& Index : Entry.second)
            {
                if (Index >= Built.Vertices.size())
                    Index = 0;
                unsigned& Placed = Map[Index];
                if (Placed == 0xffffffffu)
                {
                    Placed = static_cast<unsigned>(Remapped.size());
                    Remapped.push_back(Built.Vertices[Index]);
                }
                Index = Placed;
            }
        }
        Built.Vertices.swap(Remapped);
    }
    // wide when the 16-bit fields could not hold it
    bool bWide = Built.Vertices.size() > 65535;
    {
        size_t Total = 0;
        for (const auto& Entry : Built.Triangles)
        {
            Total += Entry.second.size();
            if (Entry.second.size() / 3 > 65535)
                bWide = true;
        }
        if (Total > 65535)
            bWide = true;
    }
    if (Built.Vertices.size() > 0x7fffffffu / sizeof(FStaticMeshVertex))
    {
        Left("too many vertices");
        return;
    }

    // the sections, one a material slot, and the index buffer in the same order
    std::vector<DWORD> Indices;
    std::vector<FStaticMeshSection> Sections(static_cast<size_t>(SlotCount));
    // a vertex used by two materials has to be where both ranges can reach it, so each section's range is the span of what it uses
    for (INT s = 0; s < SlotCount; s++)
    {
        FStaticMeshSection& Section = Sections[static_cast<size_t>(s)];
        const auto Found = Built.Triangles.find(s);
        if (Found == Built.Triangles.end() || Found->second.empty())
        {
            Section.FirstIndex = 0;
            Section.MinVertexIndex = 0;
            Section.MaxVertexIndex = 0;
            Section.NumTriangles = 0;
            Section.NumPrimitives = 0;
            continue;
        }
        const std::vector<unsigned>& Triangles = Found->second;
        unsigned Lowest = 0xffffffffu, Highest = 0;
        for (unsigned Index : Triangles)
        {
            Lowest = Index < Lowest ? Index : Lowest;
            Highest = Index > Highest ? Index : Highest;
        }
        Section.IsStrip = 0;
        Section.FirstIndex = static_cast<DWORD>(Indices.size());
        Section.MinVertexIndex = Lowest;
        Section.MaxVertexIndex = Highest;
        Section.NumTriangles = static_cast<DWORD>(Triangles.size() / 3);
        Section.NumPrimitives = static_cast<DWORD>(Triangles.size() / 3);
        for (unsigned Index : Triangles)
            Indices.push_back(Index);
    }

    // what the mesh had, for the streams it keeps
    const bool HadColors = Mesh->ColorStream.Colors.Num() > 0;
    const bool HadAlpha = Mesh->AlphaStream.Colors.Num() > 0;
    const bool HadTangents = Mesh->TangentStream.Tangents.Num() > 0;
    const INT UVCount = Mesh->UVStreams.Num() > 0 ? Mesh->UVStreams.Num() : 1;

    // tangents from the first UV set, summed over each vertex's triangles
    std::vector<FVector> Tangents, Binormals;
    if (HadTangents)
    {
        Tangents.assign(Built.Vertices.size(), FVector(0.f, 0.f, 0.f));
        Binormals.assign(Built.Vertices.size(), FVector(0.f, 0.f, 0.f));
        for (size_t t = 0; t + 2 < Indices.size(); t += 3)
        {
            const FBuiltVertex& A = Built.Vertices[Indices[t]];
            const FBuiltVertex& B = Built.Vertices[Indices[t + 1]];
            const FBuiltVertex& C = Built.Vertices[Indices[t + 2]];
            const FVector E1 = B.Position - A.Position, E2 = C.Position - A.Position;
            const float U1 = B.UV[0][0] - A.UV[0][0], V1 = B.UV[0][1] - A.UV[0][1];
            const float U2 = C.UV[0][0] - A.UV[0][0], V2 = C.UV[0][1] - A.UV[0][1];
            const float Det = U1 * V2 - U2 * V1;
            if (fabsf(Det) < 1e-12f)
                continue;
            const float Inv = 1.f / Det;
            const FVector Tangent = (E1 * V2 - E2 * V1) * Inv;
            const FVector Binormal = (E2 * U1 - E1 * U2) * Inv;
            for (INT k = 0; k < 3; k++)
            {
                Tangents[Indices[t + static_cast<size_t>(k)]] = Tangents[Indices[t + static_cast<size_t>(k)]] + Tangent;
                Binormals[Indices[t + static_cast<size_t>(k)]] = Binormals[Indices[t + static_cast<size_t>(k)]] + Binormal;
            }
        }
    }

    // replace the geometry. the old compiled index data is dropped here, PostLoad compiles the new
    for (INT i = 0; i < Mesh->Sections.Num(); i++)
    {
        delete static_cast<FCompiledPushBuffer*>(Mesh->Sections[i].Unknown14);
        Mesh->Sections[i].Unknown14 = nullptr;
    }
    Mesh->Sections.Empty();
    for (const FStaticMeshSection& Section : Sections)
        Mesh->Sections.AddItem(Section);

    const INT Count = static_cast<INT>(Built.Vertices.size());
    Mesh->VertexStream.Vertices.Empty();
    Mesh->VertexStream.Vertices.Add(Count);
    for (INT i = 0; i < UVCount; i++)
    {
        if (i >= Mesh->UVStreams.Num())
            Mesh->UVStreams.AddZeroed(1);
        Mesh->UVStreams[i].UVs.Empty();
        Mesh->UVStreams[i].UVs.Add(Count);
        Mesh->UVStreams[i].CoordinateIndex = i;
        Mesh->UVStreams[i].Revision++;
    }
    Mesh->ColorStream.Colors.Empty();
    Mesh->AlphaStream.Colors.Empty();
    Mesh->TangentStream.Tangents.Empty();
    if (HadColors)
        Mesh->ColorStream.Colors.Add(Count);
    if (HadAlpha)
        Mesh->AlphaStream.Colors.Add(Count);
    if (HadTangents)
        Mesh->TangentStream.Tangents.Add(Count);

    TArray<FVector> Points;
    Points.Add(Count);
    for (INT i = 0; i < Count; i++)
    {
        const FBuiltVertex& V = Built.Vertices[static_cast<size_t>(i)];
        Points[i] = V.Position;
        Mesh->VertexStream.Vertices[i].Position = V.Position;
        Mesh->VertexStream.Vertices[i].Normal = FPackedNormal(V.Normal.X, V.Normal.Y, V.Normal.Z);
        for (INT s = 0; s < UVCount; s++)
        {
            // the second set from TEXCOORD_1 when the file has one (a lightmap's), the first otherwise
            const int From = s == 0 || !Built.HasUV1 ? 0 : 1;
            Mesh->UVStreams[s].UVs[i].U = V.UV[From][0];
            Mesh->UVStreams[s].UVs[i].V = V.UV[From][1];
        }
        if (HadColors)
            Mesh->ColorStream.Colors[i] = V.Color;
        if (HadAlpha)
            Mesh->AlphaStream.Colors[i] = V.Color;
        if (HadTangents)
        {
            const FVector N = V.Normal;
            // the tangent made square to the normal, the binormal from the two, flipped to the sum's side
            FVector T = Tangents[static_cast<size_t>(i)];
            T = (T - N * (N | T)).SafeNormal();
            if (T.SizeSquared() < 1e-8f)
            {
                FVector Any = fabsf(N.Z) < 0.9f ? FVector(0.f, 0.f, 1.f) : FVector(1.f, 0.f, 0.f);
                T = (Any ^ N).SafeNormal();
            }
            FVector B = (N ^ T).SafeNormal();
            if ((B | Binormals[static_cast<size_t>(i)]) < 0.f)
                B = -B;
            Mesh->TangentStream.Tangents[i].Tangent = FPackedNormal(T.X, T.Y, T.Z);
            Mesh->TangentStream.Tangents[i].Binormal = FPackedNormal(B.X, B.Y, B.Z);
        }
    }
    Mesh->VertexStream.Revision++;
    Mesh->ColorStream.Revision++;
    Mesh->AlphaStream.Revision++;
    Mesh->TangentStream.Revision++;

    Mesh->IndexBuffer.Indices.Empty();
    Mesh->IndexBuffer.WideIndices.Empty();
    if (bWide)
    {
        Mesh->IndexBuffer.WideIndices.Add(static_cast<INT>(Indices.size()));
        for (size_t i = 0; i < Indices.size(); i++)
            Mesh->IndexBuffer.WideIndices[static_cast<INT>(i)] = Indices[i];
    }
    else
    {
        for (DWORD Index : Indices)
            Mesh->IndexBuffer.Indices.AddItem(static_cast<_WORD>(Index));
    }
    Mesh->IndexBuffer.Revision++;
    // the wireframe view of the editor is of no use here
    Mesh->WireframeIndexBuffer.Indices.Empty();

    Mesh->BoundingBox = FBox(&Points[0], Count);
    Mesh->BoundingSphere = FSphere(&Points[0], Count);

    GLog->Logf(TEXT("MeshMod: %s from %s (%d vertices, %d triangles%s; the collision is the mesh's own)"), Mesh->GetPathName(), File.c_str(), Count,
        static_cast<INT>(Indices.size() / 3), bWide ? TEXT(", 32-bit indices") : TEXT(""));
}


// ---------------------------------------------------------------------------------------------------------- skeletal meshes
// a mod holds SkeletalMeshes\<Package>\<Group>.<Name>.glb. when the skeletal mesh loads, the file's skin replaces its raw data: the points,
// the wedges (a point with a uv), the faces and the bone influences. what stays: the skeleton, every animation, the materials (the
// mesh's material slots; the file's material N is slot N), the karma shapes and the mesh's scale and origin. the file's joints are matched
// to the game's bones by name; a joint with no bone gives its weight to the nearest parent that has one, and to the root bone if none
// does. the vertices are used as they are in the file, so the model has to be posed in the game's reference pose (as a model made from the
// game's own mesh is), in the same axes and units as a static mesh (see above). the rest of the engine's limits apply: a skeletal mesh
// has no limit on its wedges and faces beyond memory (past 65535 wedges the mesh is held with 32-bit indices), with at most 255 material slots. only the first lod model is built, so the mesh is drawn
// at full detail at any distance.

namespace
{
    std::unordered_map<const USkeletalMesh*, bool> GSkelDone;

    // the scene's root nodes, or every node nobody is the child of
    void FindRoots(const FGlb& Glb, std::vector<int>& Roots)
    {
        const FJson* Nodes = Glb.Root.Find("nodes");
        if (!Nodes)
            return;
        const FJson* Scenes = Glb.Root.Find("scenes");
        const int SceneIndex = Glb.Root.Int("scene", 0);
        if (Scenes && SceneIndex >= 0 && SceneIndex < static_cast<int>(Scenes->Items.size()))
        {
            if (const FJson* SceneNodes = Scenes->Items[static_cast<size_t>(SceneIndex)].Find("nodes"))
            {
                for (const FJson& Root : SceneNodes->Items)
                    Roots.push_back(static_cast<int>(Root.Number));
            }
        }
        if (!Roots.empty())
            return;
        std::vector<bool> IsChild(Nodes->Items.size(), false);
        for (const FJson& Node : Nodes->Items)
        {
            if (const FJson* Children = Node.Find("children"))
            {
                for (const FJson& Child : Children->Items)
                {
                    if (Child.Number >= 0 && static_cast<size_t>(Child.Number) < IsChild.size())
                        IsChild[static_cast<size_t>(Child.Number)] = true;
                }
            }
        }
        for (size_t i = 0; i < IsChild.size(); i++)
        {
            if (!IsChild[i])
                Roots.push_back(static_cast<int>(i));
        }
    }

    unsigned FloatBits(float Value)
    {
        unsigned Bits;
        memcpy(&Bits, &Value, sizeof(Bits));
        return Bits;
    }
}

namespace
{
    // one level of detail made from a file
    struct FSkelLodData
    {
        std::vector<FVector> Points;
        std::vector<std::vector<std::pair<int, float>>> PointBones;
        std::vector<FMeshWedge> Wedges;
        std::vector<FSkelMeshFace> Faces;
        INT Matched = 0;
        INT JointCount = 0;
        INT Unmatched = 0;
        std::string Report; // what the pose check found, for the log
    };

    // reads a skinned glb into points, wedges, faces and bone weights for this mesh. false with Why set when the file cannot be used.
    bool BuildSkelLod(USkeletalMesh* Mesh, const std::string& File, INT SlotCount, FSkelLodData& Out, std::string& Why)
    {
        FGlb Glb;
        if (!ReadGlb(File, Glb, Why))
            return false;
        const FJson* Nodes = Glb.Root.Find("nodes");
        if (!Nodes || Nodes->Items.empty())
        {
            Why = "no nodes";
            return false;
        }
        std::vector<int> Roots;
        FindRoots(Glb, Roots);

        static const bool FlipWinding = getenv("DELTASQUAD_GLB_FLIP") && getenv("DELTASQUAD_GLB_FLIP")[0] == '1';
        FBuiltMesh Built;
        for (int Root : Roots)
        {
            if (!CollectNode(Glb, Root, FMat4::Identity(), SlotCount, FlipWinding, Built, Why, 0))
                return false;
        }
        if (Built.Vertices.empty() || Built.Triangles.empty())
        {
            Why = "no triangles";
            return false;
        }
        const FJson* Skins = Glb.Root.Find("skins");
        if (Built.Skin < 0 || !Skins || Built.Skin >= static_cast<int>(Skins->Items.size()))
        {
            Why = "the file has no skinned mesh (a mesh with a skin, joints and weights)";
            return false;
        }
        const FJson* JointList = Skins->Items[static_cast<size_t>(Built.Skin)].Find("joints");
        if (!JointList || JointList->Items.empty())
        {
            Why = "the skin has no joints";
            return false;
        }

        // each node's parent, and which joint of the skin a node is
        std::vector<int> Parent(Nodes->Items.size(), -1);
        for (size_t n = 0; n < Nodes->Items.size(); n++)
        {
            if (const FJson* Children = Nodes->Items[n].Find("children"))
            {
                for (const FJson& Child : Children->Items)
                {
                    if (Child.Number >= 0 && static_cast<size_t>(Child.Number) < Parent.size())
                        Parent[static_cast<size_t>(Child.Number)] = static_cast<int>(n);
                }
            }
        }
        std::vector<int> JointOfNode(Nodes->Items.size(), -1);
        for (size_t j = 0; j < JointList->Items.size(); j++)
        {
            const int Node = static_cast<int>(JointList->Items[j].Number);
            if (Node >= 0 && static_cast<size_t>(Node) < JointOfNode.size())
                JointOfNode[static_cast<size_t>(Node)] = static_cast<int>(j);
        }

        // the game's bones by name, then the bone each joint drives
        std::map<std::string, int> BoneByName;
        for (INT b = 0; b < Mesh->RefSkeleton.Num(); b++)
            BoneByName.emplace(LowerText(*Mesh->RefSkeleton[b].Name), b);
        std::vector<int> BoneOfJoint(JointList->Items.size(), -1);
        for (size_t j = 0; j < JointList->Items.size(); j++)
        {
            const int Node = static_cast<int>(JointList->Items[j].Number);
            if (Node < 0 || static_cast<size_t>(Node) >= Nodes->Items.size())
                continue;
            const FJson* Name = Nodes->Items[static_cast<size_t>(Node)].Find("name");
            if (!Name)
                continue;
            const auto Found = BoneByName.find(LowerText(Name->String));
            if (Found != BoneByName.end())
            {
                BoneOfJoint[j] = Found->second;
                Out.Matched++;
            }
        }
        Out.JointCount = static_cast<INT>(JointList->Items.size());
        if (Out.Matched == 0)
        {
            Why = "none of the skin's joints is named like a bone of the mesh; the joints have to use the game's bone names";
            return false;
        }
        // a joint with no bone: the nearest parent joint that has one
        for (size_t j = 0; j < JointList->Items.size(); j++)
        {
            if (BoneOfJoint[j] >= 0)
                continue;
            Out.Unmatched++;
            int Node = static_cast<int>(JointList->Items[j].Number);
            int Bone = 0;
            for (int Depth = 0; Node >= 0 && Depth < 256; Depth++)
            {
                Node = Node < static_cast<int>(Parent.size()) ? Parent[static_cast<size_t>(Node)] : -1;
                const int Joint = Node >= 0 ? JointOfNode[static_cast<size_t>(Node)] : -1;
                if (Joint >= 0 && BoneOfJoint[static_cast<size_t>(Joint)] >= 0)
                {
                    Bone = BoneOfJoint[static_cast<size_t>(Joint)];
                    break;
                }
            }
            BoneOfJoint[j] = Bone;
        }

        int Yaw = 0;
        // pose check: where the file's joints sit against the game's bones, both in the space the points are in
        {
            const FVector PScale(Mesh->Scale.X == 0.f ? 1.f : Mesh->Scale.X, Mesh->Scale.Y == 0.f ? 1.f : Mesh->Scale.Y, Mesh->Scale.Z == 0.f ? 1.f : Mesh->Scale.Z);
            const bool PRotated = !Mesh->RotOrigin.IsZero();
            const FMatrix PUnrotate = PRotated ? FRotationTranslationMatrix(Mesh->RotOrigin, FVector(0.f, 0.f, 0.f)).Inverse() : FMatrix();
            std::vector<FMatrix> RefBases(static_cast<size_t>(Mesh->RefSkeleton.Num()));
            for (INT b = 0; b < Mesh->RefSkeleton.Num(); b++)
            {
                const FMeshBone& Bone = Mesh->RefSkeleton[b];
                RefBases[static_cast<size_t>(b)] = FQuatRotationTranslationMatrix(Bone.Orientation, Bone.Position);
                if (b > 0 && Bone.ParentIndex >= 0 && Bone.ParentIndex < b)
                    RefBases[static_cast<size_t>(b)] = RefBases[static_cast<size_t>(b)] * RefBases[static_cast<size_t>(Bone.ParentIndex)];
            }
            // the joints' game-space positions, then the best quarter turn about up (a psk import leaves a character facing another way)
            std::vector<std::pair<int, FVector>> JointPos;
            std::vector<std::string> JointName;
            for (size_t j = 0; j < JointList->Items.size(); j++)
            {
                const int Bone = BoneOfJoint[j];
                const int Node = static_cast<int>(JointList->Items[j].Number);
                if (Bone < 0 || Node < 0 || static_cast<size_t>(Node) >= Nodes->Items.size())
                    continue;
                std::vector<int> Chain;
                for (int N = Node; N >= 0 && Chain.size() < 256; N = Parent[static_cast<size_t>(N)])
                    Chain.push_back(N);
                FMat4 World = FMat4::Identity();
                for (size_t c = Chain.size(); c-- > 0;)
                    World = World * NodeMatrix(Nodes->Items[static_cast<size_t>(Chain[c])]);
                JointPos.emplace_back(Bone, ToGame(World.M[12], World.M[13], World.M[14]));
                const FJson* N = Nodes->Items[static_cast<size_t>(Node)].Find("name");
                JointName.push_back(N ? N->String : "?");
            }
            double Means[4], Worsts[4];
            std::string WorstNames[4];
            for (int K = 0; K < 4; K++)
            {
                double Sum = 0.0;
                Worsts[K] = 0.0;
                for (size_t i = 0; i < JointPos.size(); i++)
                {
                    FVector P = YawTurn(JointPos[i].second, K);
                    if (PRotated)
                        P = PUnrotate.TransformFVector(P);
                    P = P + Mesh->Origin;
                    P = FVector(P.X / PScale.X, P.Y / PScale.Y, P.Z / PScale.Z);
                    const FMatrix& Ref = RefBases[static_cast<size_t>(JointPos[i].first)];
                    const double D = sqrt(static_cast<double>((P.X - Ref.M[3][0]) * (P.X - Ref.M[3][0]) + (P.Y - Ref.M[3][1]) * (P.Y - Ref.M[3][1]) + (P.Z - Ref.M[3][2]) * (P.Z - Ref.M[3][2])));
                    Sum += D;
                    if (D > Worsts[K])
                    {
                        Worsts[K] = D;
                        WorstNames[K] = JointName[i];
                    }
                }
                Means[K] = JointPos.empty() ? 0.0 : Sum / static_cast<double>(JointPos.size());
            }
            int Best = 0;
            for (int K = 1; K < 4; K++)
                if (Means[K] < Means[Best])
                    Best = K;
            if (Means[Best] < Means[0] * 0.5)
                Yaw = Best;
            char Buffer[320];
            snprintf(Buffer, sizeof(Buffer), "joints sit %.2f units from the game's bones on average, the worst is %s at %.2f; turned %d quarter turn(s) about up to fit (unturned: %.2f)",
                Means[Yaw], WorstNames[Yaw].c_str(), Worsts[Yaw], Yaw, Means[0]);
            Out.Report = Buffer;
            std::string Names;
            int Listed = 0;
            for (size_t j = 0; j < JointList->Items.size() && Listed < 12; j++)
            {
                const int Node = static_cast<int>(JointList->Items[j].Number);
                const FJson* N = Node >= 0 && static_cast<size_t>(Node) < Nodes->Items.size() ? Nodes->Items[static_cast<size_t>(Node)].Find("name") : nullptr;
                if (N && BoneByName.find(LowerText(N->String)) == BoneByName.end())
                {
                    Names += (Listed ? ", " : "") + N->String;
                    Listed++;
                }
            }
            if (Listed)
                Out.Report += "; joints with no bone of that name: " + Names;
        }

        // the mesh's own scale, origin and rotation sit between the points and the actor, so the file's units come out as the game's
        FVector Scale = Mesh->Scale;
        if (Scale.X == 0.f) Scale.X = 1.f;
        if (Scale.Y == 0.f) Scale.Y = 1.f;
        if (Scale.Z == 0.f) Scale.Z = 1.f;
        const bool bRotated = !Mesh->RotOrigin.IsZero();
        const FMatrix Unrotate = bRotated ? FRotationTranslationMatrix(Mesh->RotOrigin, FVector(0.f, 0.f, 0.f)).Inverse() : FMatrix();

        // points: one for each position with the same bones and weights; wedges: one for each point and uv
        std::vector<unsigned> WedgeOfVertex(Built.Vertices.size());
        std::map<std::vector<unsigned>, unsigned> PointIndex;
        std::map<std::vector<unsigned>, unsigned> WedgeIndex;
        for (size_t v = 0; v < Built.Vertices.size(); v++)
        {
            const FBuiltVertex& V = Built.Vertices[v];
            // the bones this vertex has, the heaviest four, together 1
            std::vector<std::pair<int, float>> Bones;
            for (int k = 0; k < V.NumJoints; k++)
            {
                const int Bone = V.Joint[k] < BoneOfJoint.size() ? BoneOfJoint[V.Joint[k]] : 0;
                bool Added = false;
                for (auto& Existing : Bones)
                {
                    if (Existing.first == Bone)
                    {
                        Existing.second += V.Weight[k];
                        Added = true;
                    }
                }
                if (!Added)
                    Bones.emplace_back(Bone, V.Weight[k]);
            }
            std::sort(Bones.begin(), Bones.end(), [](const std::pair<int, float>& A, const std::pair<int, float>& B) {
                return A.second != B.second ? A.second > B.second : A.first < B.first;
            });
            // the packed skin data holds 3 influences at most, and a fourth would be cut off after the weights were made to total 1, which pulls
            // the vertex toward the mesh's origin
            if (Bones.size() > 3)
                Bones.resize(3);
            float Total = 0.f;
            for (const auto& Entry : Bones)
                Total += Entry.second;
            if (Bones.empty() || Total <= 0.f)
            {
                Bones.assign(1, std::make_pair(0, 1.f));
                Total = 1.f;
            }
            for (auto& Entry : Bones)
                Entry.second /= Total;
            // the packed weights are bytes, so the weights are made of 255ths that total exactly 255. one under 3/255 would be dropped as too light
            // when the model is trimmed, so it is given to the heaviest instead
            {
                int Steps[3] = {0, 0, 0};
                float Rest[3] = {0.f, 0.f, 0.f};
                int Used = 0;
                for (size_t b = 0; b < Bones.size(); b++)
                {
                    const float Exact = Bones[b].second * 255.f;
                    Steps[b] = static_cast<int>(Exact);
                    Rest[b] = Exact - static_cast<float>(Steps[b]);
                    Used += Steps[b];
                }
                for (; Used < 255; Used++)
                {
                    size_t Best = 0;
                    for (size_t b = 1; b < Bones.size(); b++)
                        if (Rest[b] > Rest[Best])
                            Best = b;
                    Steps[Best]++;
                    Rest[Best] = -1.f;
                    if (Rest[Best] < 0.f)
                    {
                        bool Any = false;
                        for (size_t b = 0; b < Bones.size(); b++)
                            Any = Any || Rest[b] >= 0.f;
                        if (!Any)
                            for (size_t b = 0; b < Bones.size(); b++)
                                Rest[b] = 0.f;
                    }
                }
                for (size_t b = Bones.size(); b-- > 1;)
                {
                    if (Steps[b] < 3)
                    {
                        Steps[0] += Steps[b];
                        Bones.erase(Bones.begin() + static_cast<long>(b));
                        for (size_t c = b; c < 2; c++)
                            Steps[c] = Steps[c + 1];
                    }
                }
                for (size_t b = 0; b < Bones.size(); b++)
                    Bones[b].second = static_cast<float>(Steps[b]) / 255.f;
            }

            FVector Position = YawTurn(V.Position, Yaw);
            if (bRotated)
                Position = Unrotate.TransformFVector(Position);
            Position = Position + Mesh->Origin;
            Position = FVector(Position.X / Scale.X, Position.Y / Scale.Y, Position.Z / Scale.Z);

            std::vector<unsigned> PointKey = {FloatBits(Position.X), FloatBits(Position.Y), FloatBits(Position.Z)};
            for (const auto& Entry : Bones)
            {
                PointKey.push_back(static_cast<unsigned>(Entry.first));
                PointKey.push_back(static_cast<unsigned>(Entry.second * 65535.f + 0.5f));
            }
            unsigned Point;
            const auto FoundPoint = PointIndex.find(PointKey);
            if (FoundPoint == PointIndex.end())
            {
                Point = static_cast<unsigned>(Out.Points.size());
                PointIndex.emplace(PointKey, Point);
                Out.Points.push_back(Position);
                Out.PointBones.push_back(Bones);
            }
            else
            {
                Point = FoundPoint->second;
            }
            const std::vector<unsigned> WedgeKey = {Point, FloatBits(V.UV[0][0]), FloatBits(V.UV[0][1])};
            const auto FoundWedge = WedgeIndex.find(WedgeKey);
            if (FoundWedge == WedgeIndex.end())
            {
                WedgeOfVertex[v] = static_cast<unsigned>(Out.Wedges.size());
                WedgeIndex.emplace(WedgeKey, WedgeOfVertex[v]);
                FMeshWedge Wedge;
                Wedge.VertexIndex = static_cast<DWORD>(Point);
                Wedge.U = V.UV[0][0];
                Wedge.V = V.UV[0][1];
                Out.Wedges.push_back(Wedge);
            }
            else
            {
                WedgeOfVertex[v] = FoundWedge->second;
            }
        }
        // the wedges and points are held as 32 bits here and in the packed skin data, so the limit is only a sanity one on memory
        if (Out.Points.size() > 4000000 || Out.Wedges.size() > 4000000)
        {
            Why = "it has " + std::to_string(Out.Points.size()) + " points and " + std::to_string(Out.Wedges.size()) +
                " wedges (a vertex with its own uv); a skeletal mesh may have 4000000 of each at most";
            return false;
        }

        // the faces by material slot, so a slot's faces are together. the number of faces is not limited
        for (const auto& Entry : Built.Triangles)
        {
            for (size_t t = 0; t + 2 < Entry.second.size(); t += 3)
            {
                const unsigned A = WedgeOfVertex[Entry.second[t]], B = WedgeOfVertex[Entry.second[t + 1]], C = WedgeOfVertex[Entry.second[t + 2]];
                if (A == B || B == C || A == C)
                    continue;
                FSkelMeshFace Face;
                Face.Wedges[0] = static_cast<DWORD>(A);
                Face.Wedges[1] = static_cast<DWORD>(B);
                Face.Wedges[2] = static_cast<DWORD>(C);
                Face.MaterialIndex = static_cast<BYTE>(Entry.first);
                Face.Unknown7 = 0;
                Face.SmoothingGroups = 1;
                Out.Faces.push_back(Face);
            }
        }
        if (Out.Faces.empty())
        {
            Why = "no usable triangles";
            return false;
        }
        return true;
    }

    // the screen sizes the lod models start at, as the engine's own are (the first four) and carried on
    const FLOAT GLodScreenSize[9] = {1.f, 0.5f, 0.3f, 0.17f, 0.1f, 0.06f, 0.035f, 0.02f, 0.01f};
}

void PortApplyLooseSkeletalMesh(USkeletalMesh* Mesh)
{
    if (!GModsRead)
        ReadMods();
    if (GModNames.empty() || !GSkelDone.emplace(Mesh, true).second)
        return;

    const std::string Path = Mesh->GetPathName();
    const size_t Dot = Path.find('.');
    if (Dot == std::string::npos || Dot + 1 >= Path.size())
        return;
    const std::string Package = Path.substr(0, Dot);
    const std::string BaseName = Path.substr(Dot + 1);
    const std::string FileName = BaseName + ".glb";
    const std::string PackageKey = LowerText(Package);

    const ULinkerLoad* Linker = Mesh->GetLinker();
    const INT PackageMod = Linker ? PackageModIndex(*Linker->Filename) : static_cast<INT>(GModNames.size());

    std::string File, Folder;
    for (size_t m = 0; m < GModNames.size(); m++)
    {
        if (m >= GModSkelPackages.size() || GModSkelPackages[m].find(PackageKey) == GModSkelPackages[m].end())
            continue;
        const std::string Dir = std::string(appBaseDir()) + "..\\Mods\\" + GModNames[m] + "\\SkeletalMeshes\\" + Package + "\\";
        const std::string Candidate = Dir + FileName;
        if (GFileManager->FileSize(Candidate.c_str()) <= 0)
            continue;
        if (static_cast<INT>(m) > PackageMod)
        {
            GLog->Logf(TEXT("MeshMod: %s from mod %s is not used: the mesh's package comes from mod %s, which has priority"), Mesh->GetPathName(),
                GModNames[m].c_str(), GModNames[static_cast<size_t>(PackageMod)].c_str());
            return;
        }
        File = Candidate;
        Folder = Dir;
        break;
    }
    if (File.empty())
        return;

    const auto Left = [&](const std::string& Path2, const std::string& Why) {
        GLog->Logf(TEXT("MeshMod: %s is left out: %s"), Path2.c_str(), Why.c_str());
    };

    const INT SlotCount = Mesh->MeshMaterials.Num();
    if (SlotCount <= 0 || SlotCount > 255)
    {
        Left(File, "the mesh has no material slots, or more than 255");
        return;
    }
    if (Mesh->RefSkeleton.Num() <= 0)
    {
        Left(File, "the mesh has no skeleton");
        return;
    }
    std::string Why;
    FSkelLodData Lod0;
    if (!BuildSkelLod(Mesh, File, SlotCount, Lod0, Why))
    {
        Left(File, Why);
        return;
    }

    {
        // the mesh as the game has it against the file's, for a look at orientation and size
        Mesh->Points.Load();
        FVector OldMin(1e30f, 1e30f, 1e30f), OldMax(-1e30f, -1e30f, -1e30f), NewMin = OldMin, NewMax = OldMax;
        for (INT i = 0; i < Mesh->Points.Num(); i++)
        {
            const FVector& P = Mesh->Points[i];
            OldMin = FVector(Min(OldMin.X, P.X), Min(OldMin.Y, P.Y), Min(OldMin.Z, P.Z));
            OldMax = FVector(Max(OldMax.X, P.X), Max(OldMax.Y, P.Y), Max(OldMax.Z, P.Z));
        }
        for (const FVector& P : Lod0.Points)
        {
            NewMin = FVector(Min(NewMin.X, P.X), Min(NewMin.Y, P.Y), Min(NewMin.Z, P.Z));
            NewMax = FVector(Max(NewMax.X, P.X), Max(NewMax.Y, P.Y), Max(NewMax.Z, P.Z));
        }
        GLog->Logf(TEXT("MeshMod: %s pose check: %s"), Mesh->GetPathName(), Lod0.Report.c_str());
        MeshModFile("MeshMod: %s pose check: %s", Mesh->GetPathName(), Lod0.Report.c_str());
        MeshModFile("MeshMod: %s points box, game's own (%.1f %.1f %.1f)-(%.1f %.1f %.1f), file's (%.1f %.1f %.1f)-(%.1f %.1f %.1f); scale %.3f %.3f %.3f, origin %.1f %.1f %.1f",
            Mesh->GetPathName(), OldMin.X, OldMin.Y, OldMin.Z, OldMax.X, OldMax.Y, OldMax.Z, NewMin.X, NewMin.Y, NewMin.Z, NewMax.X, NewMax.Y, NewMax.Z,
            Mesh->Scale.X, Mesh->Scale.Y, Mesh->Scale.Z, Mesh->Origin.X, Mesh->Origin.Y, Mesh->Origin.Z);
        GLog->Logf(TEXT("MeshMod: %s points box, game's own (%.1f %.1f %.1f)-(%.1f %.1f %.1f), file's (%.1f %.1f %.1f)-(%.1f %.1f %.1f); scale %.3f %.3f %.3f, origin %.1f %.1f %.1f"),
            Mesh->GetPathName(), OldMin.X, OldMin.Y, OldMin.Z, OldMax.X, OldMax.Y, OldMax.Z, NewMin.X, NewMin.Y, NewMin.Z, NewMax.X, NewMax.Y, NewMax.Z,
            Mesh->Scale.X, Mesh->Scale.Y, Mesh->Scale.Z, Mesh->Origin.X, Mesh->Origin.Y, Mesh->Origin.Z);
    }

    // replace the raw data, and the lod models built from it. the first lod model is made from it as the engine does
    Mesh->Points.Load();
    Mesh->RawWedges.Load();
    Mesh->RawFaces.Load();
    Mesh->RawInfluences.Load();
    Mesh->Unknown18C.Load();
    Mesh->Unknown1A0.Load();
    Mesh->Points.Empty();
    Mesh->RawWedges.Empty();
    Mesh->RawFaces.Empty();
    Mesh->RawInfluences.Empty();
    Mesh->Unknown18C.Empty();
    Mesh->Unknown1A0.Empty();
    for (const FVector& Point : Lod0.Points)
        Mesh->Points.AddItem(Point);
    for (const FMeshWedge& Wedge : Lod0.Wedges)
        Mesh->RawWedges.AddItem(Wedge);
    for (const FSkelMeshFace& Face : Lod0.Faces)
        Mesh->RawFaces.AddItem(Face);
    for (size_t p = 0; p < Lod0.PointBones.size(); p++)
    {
        for (const auto& Entry : Lod0.PointBones[p])
        {
            FVertInfluence Influence;
            Influence.Weight = Entry.second;
            Influence.PointIndex = static_cast<DWORD>(p);
            Influence.BoneIndex = static_cast<_WORD>(Entry.first);
            Mesh->RawInfluences.AddItem(Influence);
        }
    }
    Mesh->LODModels.Empty();
    Mesh->Unknown1C4 = 0;
    Mesh->GenerateLodModel(0, 1.f, 1.f, 3, 0);

    GLog->Logf(TEXT("MeshMod: %s from %s (%d points, %d wedges, %d faces; %d of %d joints matched a bone by name, %d went to a parent bone)"),
        Mesh->GetPathName(), File.c_str(), static_cast<INT>(Lod0.Points.size()), static_cast<INT>(Lod0.Wedges.size()), static_cast<INT>(Lod0.Faces.size()),
        Lod0.Matched, Lod0.JointCount, Lod0.Unmatched);

    // the further lod models, from <Name>.LOD1.glb, <Name>.LOD2.glb and so on, up to the engine's nine; the first missing one ends them
    for (INT Level = 1; Level < 9; Level++)
    {
        const std::string LodFile = Folder + BaseName + ".LOD" + std::to_string(Level) + ".glb";
        if (GFileManager->FileSize(LodFile.c_str()) <= 0)
            break;
        FSkelLodData Data;
        if (!BuildSkelLod(Mesh, LodFile, SlotCount, Data, Why))
        {
            Left(LodFile, Why);
            break;
        }
        while (Mesh->LODModels.Num() <= Level)
            new (&Mesh->LODModels[Mesh->LODModels.AddZeroed(1)]) FStaticLODModel();
        FStaticLODModel& Model = Mesh->LODModels[Level];
        Model.ClearRenderData();
        Model.UnknownC8 = GLodScreenSize[Level];
        Model.Faces.AddZeroed(static_cast<INT>(Data.Faces.size()));
        for (size_t f = 0; f < Data.Faces.size(); f++)
        {
            Model.Faces[static_cast<INT>(f)].MaterialIndex = Data.Faces[f].MaterialIndex;
            for (INT Corner = 0; Corner < 3; Corner++)
                Model.Faces[static_cast<INT>(f)].Wedges[Corner] = Data.Faces[f].Wedges[Corner];
        }
        Model.Wedges.AddZeroed(static_cast<INT>(Data.Wedges.size()));
        for (size_t w = 0; w < Data.Wedges.size(); w++)
            Model.Wedges[static_cast<INT>(w)] = Data.Wedges[w];
        Model.Points.AddZeroed(static_cast<INT>(Data.Points.size()));
        for (size_t p = 0; p < Data.Points.size(); p++)
            Model.Points[static_cast<INT>(p)] = Data.Points[p];
        for (size_t p = 0; p < Data.PointBones.size(); p++)
        {
            for (const auto& Entry : Data.PointBones[p])
            {
                FVertInfluence Influence;
                Influence.Weight = Entry.second;
                Influence.PointIndex = static_cast<DWORD>(p);
                Influence.BoneIndex = static_cast<_WORD>(Entry.first);
                Model.Influences.AddItem(Influence);
            }
        }
        Model.UnknownCC = 0.02f;
        Model.UnknownD4 = Level == 1 ? 2 : 1;
        Model.TrimUnused();
        Model.BuildSkinData(Mesh);
        GLog->Logf(TEXT("MeshMod: %s lod %d from %s (%d points, %d wedges, %d faces)"), Mesh->GetPathName(), Level, LodFile.c_str(),
            static_cast<INT>(Data.Points.size()), static_cast<INT>(Data.Wedges.size()), static_cast<INT>(Data.Faces.size()));
    }
}
