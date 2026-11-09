#include <cmath>
#include "EngineClasses.h"
#include "UnEngineGlobals.h"
#include "UnRender.h"

namespace
{
    void NormalizeInPlace(FVector& V)
    {
        const FLOAT Size2 = V.X * V.X + V.Y * V.Y + V.Z * V.Z;
        if (Size2 != 0.f)
        {
            const FLOAT Scale = 1.f / sqrtf(Size2);
            V.X *= Scale;
            V.Y *= Scale;
            V.Z *= Scale;
        }
    }
}

// 0x000b126b. the Xbox also walks the actor's owner chain here, with no effect.
UObject* UCubemapManager::GetEnvmap(INT Pass, UShader* Shader, FMatrix** Transform, BYTE* bHasTransform)
{
    const INT Sharpness = Shader->SpecularSharpness;
    const UBOOL bDiffusePass = Pass == 0 || Pass == 3;
    const UBOOL bSpecularPass = Pass == 1 || Pass == 4;

    AActor* Actor = CurrentActor;
    const UBOOL bNoLitActor = !Actor || Actor->bDeleteMe || !Actor->ActorRenderData;
    const UBOOL bSkipTransform = bNoLitActor && (bDiffusePass || (bSpecularPass && Sharpness <= 3));

    if (!bSkipTransform && *Transform)
    {
        if (!Actor || (Pass != 0 && Pass != 1))
            *Transform = nullptr;
        else
        {
            if (!Actor->ActorRenderData)
                Actor->ActorRenderData = new FActorRenderData(Actor);
            if (Actor->ActorRenderData->Revision != Actor->RenderRevision)
                Actor->UpdateRenderData();

            const FLOAT* Light = &Actor->ActorRenderData->Unknown0EC[3];
            FVector Dir(Light[0], Light[1], Light[2]);
            NormalizeInPlace(Dir);

            FVector Side = (Dir.Y >= 0.9999f || Dir.Y <= -0.9999f)
                ? FVector(Dir.Y, -Dir.X, 0.f)
                : FVector(Dir.Z, 0.f, -Dir.X);
            NormalizeInPlace(Side);

            FVector Up(Side.Z * Dir.Y - Side.Y * Dir.Z, Side.X * Dir.Z - Dir.X * Side.Z, Dir.X * Side.Y - Side.X * Dir.Y);
            NormalizeInPlace(Up);

            FMatrix& M = **Transform;
            M.M[0][0] = Side.X; M.M[0][1] = Up.X; M.M[0][2] = Dir.X; M.M[0][3] = 0.f;
            M.M[1][0] = Side.Y; M.M[1][1] = Up.Y; M.M[1][2] = Dir.Y; M.M[1][3] = 0.f;
            M.M[2][0] = Side.Z; M.M[2][1] = Up.Z; M.M[2][2] = Dir.Z; M.M[2][3] = 0.f;
            M.M[3][0] = 0.f; M.M[3][1] = 0.f; M.M[3][2] = 0.f; M.M[3][3] = 1.f;
            *bHasTransform = 1;
        }
    }

    if (bDiffusePass)
        return StaticEnvmaps[0];
    if (bSpecularPass && Sharpness <= 3)
        return StaticEnvmaps[1 + Sharpness];
    return nullptr;
}
