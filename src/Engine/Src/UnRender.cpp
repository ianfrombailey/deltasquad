#include "EngineClasses.h"
#include "UnRender.h"
#include "UnEngineGlobals.h"

void FLevelSceneNode::Render(FRenderInterface* RI)
{
    NOT_DECOMPILED(0x00141186);
}

// the view actor owns the actor, or it is seen only by its owner, or it needs more detail than the level draws
static UBOOL HiddenFromView(FLevelSceneNode* SceneNode, AActor* Actor, UBOOL& bOwnerChecked)
{
    bOwnerChecked = 0;
    for (AActor* A = Actor; A; A = A->Owner)
    {
        if (A == SceneNode->ViewActor)
        {
            if (Actor->bOwnerNoSee && !SceneNode->Viewport->Actor->bBehindView)
                return 1;
            bOwnerChecked = 1;
            break;
        }
    }
    if (!bOwnerChecked && Actor->bOnlyOwnerSee)
        return 1;
    if ((Actor->bHighDetail && Actor->Level->DetailMode == 0) || (Actor->bSuperHighDetail && Actor->Level->DetailMode != 2))
        return 1;
    return 0;
}

UBOOL FLevelSceneNode::FilterActor(AActor* Actor)
{
    const DWORD ShowFlags = Viewport->Actor->ShowFlags;
    // SHOW_Actors leaves only brushes when clear
    if (!(ShowFlags & 0x8) && !Actor->IsA(ABrush::StaticClass()))
        return 0;
    if (!(ShowFlags & 0x8000) && Actor->StaticMesh)
        return 0;
    if (!(ShowFlags & 0x10000000) && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
        return 0;
    if ((ShowFlags & 0x80000000) && Actor->IsA(ABlockingVolume::StaticClass()))
        return 1;
    // DT_StaticMesh and DT_Mesh with nothing to draw
    if (Actor->DrawType == 8 && !Actor->StaticMesh)
        return 0;
    if (Actor->DrawType == 2 && !Actor->Mesh)
        return 0;
    if (Actor->bCorona)
    {
        Actor->DrawType = 0;
        return 1;
    }
    UBOOL bCheckVolume = 1;
    if (ShowFlags & 0x800000)
    {
        if (!Actor->Brush)
            bCheckVolume = 0;
        else if (Actor->IsVolumeBrush())
            return 1;
    }
    if (bCheckVolume && Actor->Brush && Actor->IsVolumeBrush())
    {
        if (Viewport->bShowBlockingVolumes && Actor->IsA(ABlockingVolume::StaticClass()))
            return 1;
        if (!Viewport->bShowPhysicsVolumes)
            return 0;
        return Actor->IsA(APhysicsVolume::StaticClass());
    }
    if (Actor->bHidden || (Actor->bOnlyDrawIfAttached && !Actor->Base))
        return 0;
    UBOOL bOwnerChecked;
    if (HiddenFromView(this, Actor, bOwnerChecked))
        return 0;
    // an attachment to a skeletal mesh bone is drawn with the mesh
    if (!Actor->bCriticalAttachment && Actor->Base && Actor->AttachmentBone != NAME_None && Cast<USkeletalMesh>(Actor->Base->Mesh))
        return 0;
    return 1;
}

UBOOL FLevelSceneNode::FilterProjector(AProjector* Projector)
{
    if (!Projector)
        return 1;
    if (Projector->IsPendingKill())
        return 0;
    UBOOL bOwnerChecked;
    return !HiddenFromView(this, Projector, bOwnerChecked);
}

void UCubemapManager::Destroy()
{
    Super::Destroy();
    GCubemapManager = NULL;
}

void UCubemapManager::Reset()
{
    SetFlags(RF_Native);
    Unknown28 |= 1;
    CurrentActor = NULL;
    Unknown30 = 1.f;
    StaticEnvmaps[0] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticDiffuse"), NULL, 0x2002, NULL);
    StaticEnvmaps[1] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularMatte"), NULL, 0x2002, NULL);
    StaticEnvmaps[2] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularDull"), NULL, 0x2002, NULL);
    StaticEnvmaps[3] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularPolished"), NULL, 0x2002, NULL);
    StaticEnvmaps[4] = StaticLoadObject(UTexture::StaticClass(), NULL, TEXT("BumpTex.StaticEnvmaps.StaticSpecularShiny"), NULL, 0x2002, NULL);
}

void UCubemapManager::Release()
{
    GCubemapManager = NULL;
}

void UCubemapManager::SetActor(AActor* Actor, INT Unused)
{
    for (AActor* Top = Actor; Top; Top = Top->Owner)
    {
    }
    CurrentActor = Actor;
}

void UCubemapManager::SetView(const FVector& Location, const FRotator& Rotation)
{
    ViewLocation = Location;
    ViewRotation = Rotation;
}
