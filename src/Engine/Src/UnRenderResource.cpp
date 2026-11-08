#include "EngineClasses.h"
#include "UnRenderLevel.h"
#include "UnRenderUtil.h"

QWORD GRenderResourceCount = 0;

// 0x0003eef4. counts the resource's memory through the render device, which only some archives ask for.
void FRenderResource::Serialize(FArchive& Ar)
{
    if (Ar.GetResourceObject())
        NOT_DECOMPILED(0x0003eef4);
}

FProjectorRenderInfo::~FProjectorRenderInfo()
{
    for (INT i = 0; i < 4; i++)
        if (Queries[i])
            Queries[i]->Actor = nullptr;
    delete FrustumStream;
    FrustumStream = nullptr;
}
