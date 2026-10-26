#include <cfloat>
#include <cmath>

#include "Core.h"
#include "Karma.h"

namespace
{
    const void* DictKey(INT Key)
    {
        return reinterpret_cast<const void*>(static_cast<PTRINT>(Key));
    }

    // 0x001a8050
    void MdtBSJointAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001a8050);
    }

    // 0x001a8c30
    void MdtHingeAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001a8c30);
    }

    // 0x001ac5d0
    void MdtSkeletalAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001ac5d0);
    }

    // 0x001abbd0
    void MdtFixedPathAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001abbd0);
    }

    // 0x001ad970
    void MdtAngular3AddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001ad970);
    }

    // 0x001af280
    void MdtConeLimitAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001af280);
    }

    // 0x001aff60
    void MdtRPROJointAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001aff60);
    }

    // 0x001a8330
    void MdtContactAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001a8330);
    }

    // 0x001a8b60
    void MdtContactGroupAddRows(void* Unknown1, MdtConstraint* Constraint, void* Unknown2)
    {
        NOT_DECOMPILED(0x001a8b60);
    }

    // 0x00165fe0. bodies only change while the constraint is disabled.
    void MdtConstraintSetBodiesDefault(MdtConstraint* Constraint, MdtBody* Body1, MdtBody* Body2)
    {
        if (Constraint->Flags & 1)
            return;
        Constraint->Body[0] = Body1;
        Constraint->Body[1] = Body2;
    }

    // 0x001657e0. a world axis becomes both frames' primary axis, with any two axes at right angles to it.
    void MdtConstraintSetAxisDefault(MdtConstraint* Constraint, FLOAT X, FLOAT Y, FLOAT Z)
    {
        FLOAT Axis[3] = { X, Y, Z };
        if (fabsf(Z * Z + Y * Y + X * X - 1.f) >= 0.001f)
            MeVector3Normalize(Axis);
        FLOAT Orthogonal[3];
        FLOAT Third[3];
        MeVector3PlaneSpace(Axis, Orthogonal, Third);
        for (INT i = 0; i < 2; i++)
        {
            MdtConvertVector(nullptr, Axis, Constraint->Body[i], Constraint->Frame[i].Primary);
            MdtConvertVector(nullptr, Orthogonal, Constraint->Body[i], Constraint->Frame[i].Orthogonal);
            MdtConvertVector(nullptr, Third, Constraint->Body[i], Constraint->Frame[i].Third);
        }
    }

    // 0x00165640. a constraint from the world's pool, not yet reset.
    MdtConstraint* MdtConstraintCreate(MdtWorld* World)
    {
        MdtConstraint* Constraint = static_cast<MdtConstraint*>(MePools.GetStruct(&World->ConstraintPool));
        if (!Constraint)
            return nullptr;
        Constraint->World = World;
        Constraint->Body[1] = nullptr;
        Constraint->Body[0] = nullptr;
        Constraint->AddRows = nullptr;
        Constraint->MaxRows = 0;
        Constraint->Flags = 0;
        Constraint->Key = 0;
        return Constraint;
    }

    // normalizes P and O when they are off unit length and fills in the third axis
    void MakeAxes(FLOAT* P, FLOAT* O, FLOAT* Third)
    {
        if (fabsf(P[2] * P[2] + P[1] * P[1] + P[0] * P[0] - 1.f) >= 0.001f)
            MeVector3Normalize(P);
        if (fabsf(O[2] * O[2] + O[1] * O[1] + O[0] * O[0] - 1.f) >= 0.001f)
            MeVector3Normalize(O);
        Third[0] = P[1] * O[2] - P[2] * O[1];
        Third[1] = P[2] * O[0] - P[0] * O[2];
        Third[2] = P[0] * O[1] - P[1] * O[0];
    }
}

// 0x00165680. both frames become the identity at the body's center.
void MdtConstraintReset(MdtConstraint* Constraint)
{
    Constraint->UnknownB8 = -1;
    Constraint->UnknownB4 = -1;
    Constraint->Flags = 0;
    Constraint->UserData = nullptr;
    for (INT i = 0; i < 4; i++)
    {
        Constraint->Force[0][i] = 0.f;
        Constraint->Force[1][i] = 0.f;
        Constraint->Unknown88[i] = 0.f;
        Constraint->Unknown98[i] = 0.f;
    }
    for (INT i = 0; i < 3; i++)
    {
        Constraint->Unknown13C[i] = 0.f;
        Constraint->Unknown148[i] = 0.f;
    }
    for (INT i = 0; i < 2; i++)
    {
        for (INT j = 0; j < 4; j++)
        {
            Constraint->Frame[i].Primary[j] = j == 0 ? 1.f : 0.f;
            Constraint->Frame[i].Orthogonal[j] = j == 1 ? 1.f : 0.f;
            Constraint->Frame[i].Third[j] = j == 2 ? 1.f : 0.f;
            Constraint->Frame[i].Pos[j] = j == 3 ? 1.f : 0.f;
        }
    }
    MeDictNodeInit(&Constraint->WorldNode, const_cast<void*>(DictKey(Constraint->Key)));
    Constraint->WorldNode.Data = Constraint;
    for (INT i = 0; i < 2; i++)
    {
        MeDictNodeInit(&Constraint->BodyNode[i], const_cast<void*>(DictKey(Constraint->Key)));
        Constraint->BodyNode[i].Data = Constraint;
    }
}

// 0x00166000. needs at least one body.
void MdtConstraintEnable(MdtConstraint* Constraint)
{
    if ((Constraint->Flags & 1) || (!Constraint->Body[0] && !Constraint->Body[1]))
        return;
    MdtWorld* World = Constraint->World;
    Constraint->Flags |= 1;
    MeDictInsert(&World->EnabledConstraints, &Constraint->WorldNode, DictKey(Constraint->Key));
    World->EnabledConstraintCount++;
    for (INT i = 0; i < 2; i++)
    {
        if (Constraint->Body[i])
            MeDictInsert(&Constraint->Body[i]->Constraints, &Constraint->BodyNode[i], DictKey(Constraint->Key));
    }
}

// 0x00166080
void MdtConstraintDisable(MdtConstraint* Constraint)
{
    if (!(Constraint->Flags & 1))
        return;
    MdtWorld* World = Constraint->World;
    Constraint->Flags &= ~1;
    MeDictDelete(&World->EnabledConstraints, &Constraint->WorldNode);
    World->EnabledConstraintCount--;
    for (INT i = 0; i < 2; i++)
    {
        if (Constraint->Body[i])
            MeDictDelete(&Constraint->Body[i]->Constraints, &Constraint->BodyNode[i]);
    }
}

// 0x001658f0
UBOOL MdtConstraintIsEnabled(MdtConstraint* Constraint)
{
    return Constraint->Flags & 1;
}

// 0x001660f0
void MdtConstraintDestroy(MdtConstraint* Constraint)
{
    if (Constraint->Flags & 1)
        MdtConstraintDisable(Constraint);
    MdtWorld* World = Constraint->World;
    if (Constraint->Type == 5 && World->ContactGroupDestroyCB)
        World->ContactGroupDestroyCB(reinterpret_cast<MdtContactGroup*>(Constraint));
    Constraint->Type = -1;
    MePools.PutStruct(&World->ConstraintPool, Constraint);
}

// 0x00165b60
void MdtConstraintSetBodies(MdtConstraint* Constraint, MdtBody* Body1, MdtBody* Body2)
{
    Constraint->SetBodies(Constraint, Body1, Body2);
}

// 0x00165970
MdtBody* MdtConstraintGetBody(MdtConstraint* Constraint, INT Index)
{
    return Constraint->Body[Index];
}

// 0x00165a10. body 1's frame position in the world.
void MdtConstraintGetPosition(MdtConstraint* Constraint, FLOAT* Position)
{
    MdtConvertPositionVector(Constraint->Body[1], Constraint->Frame[1].Pos, nullptr, Position);
}

// 0x00165990
void MdtConstraintGetForce(MdtConstraint* Constraint, INT Index, FLOAT* Force)
{
    Force[0] = Constraint->Force[Index][0];
    Force[1] = Constraint->Force[Index][1];
    Force[2] = Constraint->Force[Index][2];
}

// 0x00165bf0. a position in the body's frame, made relative to its center of mass.
void MdtConstraintBodySetPositionRel(MdtConstraint* Constraint, INT Index, FLOAT X, FLOAT Y, FLOAT Z)
{
    MdtBody* Body = Constraint->Body[Index];
    FLOAT* Pos = Constraint->Frame[Index].Pos;
    Pos[0] = X;
    Pos[1] = Y;
    Pos[2] = Z;
    if (Body && Body->HasComOffset)
    {
        Pos[0] = X - Body->ComOffset[0];
        Pos[1] = Y - Body->ComOffset[1];
        Pos[2] = Z - Body->ComOffset[2];
    }
}

// 0x00165b80. a world position.
void MdtConstraintBodySetPosition(MdtConstraint* Constraint, INT Index, FLOAT X, FLOAT Y, FLOAT Z)
{
    const FLOAT Pos[3] = { X, Y, Z };
    MdtConvertPositionVector(nullptr, Pos, Constraint->Body[Index], Constraint->Frame[Index].Pos);
}

// 0x00165e00. axes in the body's frame.
void MdtConstraintBodySetAxesRel(MdtConstraint* Constraint, INT Index, FLOAT PX, FLOAT PY, FLOAT PZ, FLOAT OX, FLOAT OY, FLOAT OZ)
{
    FLOAT P[3] = { PX, PY, PZ };
    FLOAT O[3] = { OX, OY, OZ };
    FLOAT Third[3];
    MakeAxes(P, O, Third);
    for (INT i = 0; i < 3; i++)
    {
        Constraint->Frame[Index].Primary[i] = P[i];
        Constraint->Frame[Index].Orthogonal[i] = O[i];
        Constraint->Frame[Index].Third[i] = Third[i];
    }
}

// 0x00165c70. world axes.
void MdtConstraintBodySetAxes(MdtConstraint* Constraint, INT Index, FLOAT PX, FLOAT PY, FLOAT PZ, FLOAT OX, FLOAT OY, FLOAT OZ)
{
    FLOAT P[3] = { PX, PY, PZ };
    FLOAT O[3] = { OX, OY, OZ };
    FLOAT Third[3];
    MakeAxes(P, O, Third);
    MdtBody* Body = Constraint->Body[Index];
    MdtConvertVector(nullptr, P, Body, Constraint->Frame[Index].Primary);
    MdtConvertVector(nullptr, O, Body, Constraint->Frame[Index].Orthogonal);
    MdtConvertVector(nullptr, Third, Body, Constraint->Frame[Index].Third);
}

// ---------------------------------------------------------------------------------------------- limits

// 0x00184c90. both ends rigid and at zero.
void MdtLimitReset(MdtLimit* Limit)
{
    Limit->Unknown10 = 0;
    Limit->DesiredVelocity = 0.f;
    Limit->MaxForce = 0.f;
    Limit->Unknown24 = 0;
    Limit->Unknown14 = 0;
    Limit->Unknown20 = 0;
    Limit->Unknown28 = 0;
    Limit->Motorized = 0;
    Limit->Unknown1C = 0;
    Limit->Limited = 0;
    Limit->Active = 0;
    Limit->Unknown8 = 0;
    Limit->UnknownC = 0;
    Limit->Unknown2C = FLT_MAX;
    Limit->Lower.Stop = 0.f;
    Limit->Lower.Restitution = 1.f;
    Limit->Lower.Stiffness = FLT_MAX;
    Limit->Lower.Damping = 0.f;
    Limit->Upper.Stop = 0.f;
    Limit->Upper.Restitution = 1.f;
    Limit->Upper.Stiffness = FLT_MAX;
    Limit->Upper.Damping = 0.f;
}

// 0x00184d00
MdtSingleLimit* MdtLimitGetLowerLimit(MdtLimit* Limit)
{
    return &Limit->Lower;
}

// 0x00184d10
MdtSingleLimit* MdtLimitGetUpperLimit(MdtLimit* Limit)
{
    return &Limit->Upper;
}

// 0x00184d30
void MdtLimitSetLimited(MdtLimit* Limit, UBOOL Limited)
{
    Limit->Limited = Limited;
    Limit->Active = Limited || Limit->Motorized || Limit->Unknown1C;
}

// 0x00184de0
void MdtLimitSetLimitedForceMotor(MdtLimit* Limit, FLOAT DesiredVelocity, FLOAT MaxForce)
{
    Limit->DesiredVelocity = DesiredVelocity;
    Limit->Motorized = MaxForce != 0.f;
    Limit->Unknown1C = 0;
    Limit->MaxForce = MaxForce < 0.f ? -MaxForce : MaxForce;
}

// 0x00184da0
void MdtLimitActivateMotor(MdtLimit* Limit, UBOOL Motorized)
{
    Limit->Motorized = Motorized;
    if (Motorized)
        Limit->Unknown1C = 0;
    Limit->Active = Motorized || Limit->Limited || Limit->Unknown1C;
}

// 0x00184c20
void MdtSingleLimitSetStop(MdtSingleLimit* Limit, FLOAT Stop)
{
    Limit->Stop = Stop;
}

// 0x00184c10
FLOAT MdtSingleLimitGetStop(MdtSingleLimit* Limit)
{
    return Limit->Stop;
}

// 0x00184c30
void MdtSingleLimitSetStiffness(MdtSingleLimit* Limit, FLOAT Stiffness)
{
    Limit->Stiffness = Stiffness >= 0.f ? Stiffness : -Stiffness;
}

// 0x00184c60
void MdtSingleLimitSetDamping(MdtSingleLimit* Limit, FLOAT Damping)
{
    Limit->Damping = Damping >= 0.f ? Damping : -Damping;
}

// ---------------------------------------------------------------------------------------------- joint types

// 0x00184590
MdtBSJoint* MdtBSJointCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 0;
    Constraint->AddRows = MdtBSJointAddRows;
    Constraint->MaxRows = 3;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    if (MdtConstraintIsEnabled(Constraint))
        MdtConstraintDisable(Constraint);
    MdtConstraintReset(Constraint);
    return reinterpret_cast<MdtBSJoint*>(Constraint);
}

// 0x00184ba0
MdtHinge* MdtHingeCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 1;
    Constraint->AddRows = MdtHingeAddRows;
    Constraint->MaxRows = 6;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    if (MdtConstraintIsEnabled(Constraint))
        MdtConstraintDisable(Constraint);
    MdtHinge* Hinge = reinterpret_cast<MdtHinge*>(Constraint);
    MdtLimitReset(&Hinge->Limit);
    MdtConstraintReset(Constraint);
    return Hinge;
}

namespace
{
    // 0x00184aa0. an eighth of a turn each way with no give.
    void MdtSkeletalReset(MdtSkeletal* Joint)
    {
        if (MdtConstraintIsEnabled(&Joint->Base))
            MdtConstraintDisable(&Joint->Base);
        const FLOAT CosHalfAngle = static_cast<FLOAT>(cos(0.39269909262657166));
        Joint->TwistType = 2;
        Joint->ConeType = 2;
        Joint->Unknown160 = 0;
        Joint->TwistStiffness = FLT_MAX;
        Joint->ConeStiffness = FLT_MAX;
        Joint->TwistDamping = FLT_MAX;
        Joint->ConeDamping = FLT_MAX;
        Joint->CosTwistHalfAngle = CosHalfAngle;
        Joint->CosConeHalfAngleX = CosHalfAngle;
        Joint->CosConeHalfAngleY = CosHalfAngle;
        MdtConstraintReset(&Joint->Base);
    }
}

// 0x00184b20
MdtSkeletal* MdtSkeletalCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 9;
    Constraint->AddRows = MdtSkeletalAddRows;
    Constraint->MaxRows = 5;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtSkeletal* Joint = reinterpret_cast<MdtSkeletal*>(Constraint);
    MdtSkeletalReset(Joint);
    return Joint;
}

// 0x00184570
MdtBSJoint* MdtConstraintDCastBSJoint(MdtConstraint* Constraint)
{
    return Constraint->Type == 0 ? reinterpret_cast<MdtBSJoint*>(Constraint) : nullptr;
}

// 0x00184b70
MdtHinge* MdtConstraintDCastHinge(MdtConstraint* Constraint)
{
    return Constraint->Type == 1 ? reinterpret_cast<MdtHinge*>(Constraint) : nullptr;
}

// 0x00184940
MdtSkeletal* MdtConstraintDCastSkeletal(MdtConstraint* Constraint)
{
    return Constraint->Type == 9 ? reinterpret_cast<MdtSkeletal*>(Constraint) : nullptr;
}

// 0x00188330. name guessed: the constraint if it is a contact (type 4).
MdtConstraint* MdtConstraintDCastContact(MdtConstraint* Constraint)
{
    return Constraint->Type == 4 ? Constraint : nullptr;
}

// 0x00184610. name guessed: the constraint if it is a contact group (type 5).
MdtConstraint* MdtConstraintDCastContactGroup(MdtConstraint* Constraint)
{
    return Constraint->Type == 5 ? Constraint : nullptr;
}

// 0x00184b90
MdtLimit* MdtHingeGetLimit(MdtHinge* Hinge)
{
    return &Hinge->Limit;
}

// 0x001849a0
void MdtSkeletalSetConeType(MdtSkeletal* Joint, INT Type)
{
    Joint->ConeType = Type;
}

// 0x00184a40
void MdtSkeletalSetTwistType(MdtSkeletal* Joint, INT Type)
{
    Joint->TwistType = Type;
}

// 0x00184960
FLOAT MdtSkeletalGetConeHalfAngleX(MdtSkeletal* Joint)
{
    return acosf(Joint->CosConeHalfAngleX) * 2.f;
}

// 0x00184980
FLOAT MdtSkeletalGetConeHalfAngleY(MdtSkeletal* Joint)
{
    return acosf(Joint->CosConeHalfAngleY) * 2.f;
}

// 0x001849c0. angles are full angles; the joint keeps the cosine of half.
void MdtSkeletalSetConeHalfAngleX(MdtSkeletal* Joint, FLOAT Angle)
{
    Joint->CosConeHalfAngleX = cosf(Angle * 0.5f);
}

// 0x001849e0
void MdtSkeletalSetConeHalfAngleY(MdtSkeletal* Joint, FLOAT Angle)
{
    Joint->CosConeHalfAngleY = cosf(Angle * 0.5f);
}

// 0x00184a60
void MdtSkeletalSetTwistHalfAngle(MdtSkeletal* Joint, FLOAT Angle)
{
    Joint->CosTwistHalfAngle = cosf(Angle * 0.5f);
}

// 0x00184a00
void MdtSkeletalSetConeStiffness(MdtSkeletal* Joint, FLOAT Stiffness)
{
    Joint->ConeStiffness = Stiffness;
}

// 0x00184a20
void MdtSkeletalSetConeDamping(MdtSkeletal* Joint, FLOAT Damping)
{
    Joint->ConeDamping = Damping;
}

// 0x00188560, the same code as MdtContactSetPenetration
void MdtSkeletalSetTwistStiffness(MdtSkeletal* Joint, FLOAT Stiffness)
{
    Joint->TwistStiffness = Stiffness;
}

// 0x00184a80
void MdtSkeletalSetTwistDamping(MdtSkeletal* Joint, FLOAT Damping)
{
    Joint->TwistDamping = Damping;
}

namespace
{
    // 0x0018e520
    void MdtFixedPathReset(MdtFixedPath* Joint)
    {
        if (MdtConstraintIsEnabled(&Joint->Base))
            MdtConstraintDisable(&Joint->Base);
        for (INT i = 0; i < 3; i++)
        {
            Joint->Unknown160[i] = 0.f;
            Joint->Unknown160[3 + i] = 0.f;
            Joint->Velocity[0][i] = 0.f;
            Joint->Velocity[1][i] = 0.f;
        }
        MdtConstraintReset(&Joint->Base);
    }
}

// 0x0018e560
MdtFixedPath* MdtFixedPathCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 6;
    Constraint->AddRows = MdtFixedPathAddRows;
    Constraint->MaxRows = 3;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtFixedPath* Joint = reinterpret_cast<MdtFixedPath*>(Constraint);
    MdtFixedPathReset(Joint);
    return Joint;
}

namespace
{
    // 0x0018d740. the default, then the primary axis is the first body's x axis.
    void MdtAngular3SetBodies(MdtConstraint* Constraint, MdtBody* Body1, MdtBody* Body2)
    {
        MdtConstraintSetBodiesDefault(Constraint, Body1, Body2);
        FLOAT TM[16];
        MdtBodyGetTransform(Body1, TM);
        // 0x00165c60 calls the constraint's SetAxis; the xbox passes null for a constraint of another type
        Constraint->SetAxis(Constraint, TM[0], TM[1], TM[2]);
    }

    // 0x0018d800
    void MdtAngular3Reset(MdtAngular3* Joint)
    {
        if (MdtConstraintIsEnabled(&Joint->Base))
            MdtConstraintDisable(&Joint->Base);
        Joint->Base.UnknownB8 = 0;
        Joint->Base.UnknownB4 = 0;
        Joint->bRotationEnabled = 0;
        Joint->Stiffness = FLT_MAX;
        Joint->Damping = FLT_MAX;
        MdtConstraintReset(&Joint->Base);
    }

    // 0x00185350
    void MdtConeLimitReset(MdtConeLimit* Joint)
    {
        if (MdtConstraintIsEnabled(&Joint->Base))
            MdtConstraintDisable(&Joint->Base);
        Joint->Unknown160 = 3.14159265f;
        Joint->Unknown164 = -1.f;
        Joint->Unknown168 = FLT_MAX;
        Joint->Unknown16C = FLT_MAX;
        MdtConstraintReset(&Joint->Base);
    }

    // 0x00197c70
    void MdtRPROJointReset(MdtRPROJoint* Joint)
    {
        if (MdtConstraintIsEnabled(&Joint->Base))
            MdtConstraintDisable(&Joint->Base);
        Joint->Unknown1A4[0] = 1.f;
        Joint->Unknown174[0] = 1.f;
        Joint->Unknown160[0] = 1.f;
        Joint->Unknown184 = 0.f;
        Joint->Unknown170 = 0.f;
        for (INT i = 0; i < 3; i++)
        {
            Joint->Unknown1A4[1 + i] = 0.f;
            Joint->Unknown1B4[i] = 0.f;
            Joint->Unknown174[1 + i] = 0.f;
            Joint->Unknown160[1 + i] = 0.f;
            Joint->Unknown188[i] = 0.f;
            Joint->Unknown198[i] = 0.f;
        }
        for (INT i = 0; i < 6; i++)
            Joint->Unknown1C0[i] = FLT_MAX;
        MdtConstraintReset(&Joint->Base);
    }
}

// 0x0018d850
MdtAngular3* MdtAngular3Create(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 12;
    Constraint->AddRows = MdtAngular3AddRows;
    Constraint->MaxRows = 3;
    Constraint->SetBodies = MdtAngular3SetBodies;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtAngular3* Joint = reinterpret_cast<MdtAngular3*>(Constraint);
    MdtAngular3Reset(Joint);
    return Joint;
}

// 0x0018d7a0
void MdtAngular3EnableRotation(MdtAngular3* Joint, UBOOL bEnable)
{
    Joint->bRotationEnabled = bEnable;
}

// 0x00184660, the shared "+0x160" getter
UBOOL MdtAngular3RotationIsEnabled(MdtAngular3* Joint)
{
    return Joint->bRotationEnabled;
}

// 0x0018d7c0
void MdtAngular3SetStiffness(MdtAngular3* Joint, FLOAT Stiffness)
{
    Joint->Stiffness = Stiffness;
}

// 0x0018d7e0
void MdtAngular3SetDamping(MdtAngular3* Joint, FLOAT Damping)
{
    Joint->Damping = Damping;
}

// 0x001853a0
MdtConeLimit* MdtConeLimitCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 15;
    Constraint->AddRows = MdtConeLimitAddRows;
    Constraint->MaxRows = 1;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtConeLimit* Joint = reinterpret_cast<MdtConeLimit*>(Constraint);
    MdtConeLimitReset(Joint);
    return Joint;
}

// 0x00197d00
MdtRPROJoint* MdtRPROJointCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    Constraint->Type = 7;
    Constraint->AddRows = MdtRPROJointAddRows;
    Constraint->MaxRows = 6;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtRPROJoint* Joint = reinterpret_cast<MdtRPROJoint*>(Constraint);
    MdtRPROJointReset(Joint);
    return Joint;
}

// 0x0018e4d0
MdtFixedPath* MdtConstraintDCastFixedPath(MdtConstraint* Constraint)
{
    return Constraint->Type == 6 ? reinterpret_cast<MdtFixedPath*>(Constraint) : nullptr;
}

// 0x0018e4f0
void MdtFixedPathSetVelocity(MdtFixedPath* Joint, INT Index, FLOAT X, FLOAT Y, FLOAT Z)
{
    FLOAT* Velocity = Joint->Velocity[Index ? 1 : 0];
    Velocity[0] = X;
    Velocity[1] = Y;
    Velocity[2] = Z;
}

// ---------------------------------------------------------------------------------------------- contacts

// 0x00165fc0. the key only changes while the constraint is disabled.
void MdtConstraintSetSortKey(MdtConstraint* Constraint, INT Key)
{
    if (!(Constraint->Flags & 1))
        Constraint->Key = Key;
}

namespace
{
    // 0x00188620
    void MdtContactReset(MdtContact* Contact)
    {
        if (MdtConstraintIsEnabled(&Contact->Base))
            MdtConstraintDisable(&Contact->Base);
        Contact->Penetration = 0.f;
        for (INT i = 0; i < 3; i++)
        {
            Contact->Position[i] = 0.f;
            Contact->Normal[i] = 0.f;
            Contact->Direction[i] = 0.f;
            Contact->Velocity[i] = 0.f;
        }
        Contact->Direction[0] = 1.f;
        Contact->Normal[1] = 1.f;
        Contact->Next = nullptr;
        Contact->Prev = nullptr;
        Contact->Group = nullptr;
        Contact->Unknown1E8 = FLT_MAX;
        MdtContactParamsReset(&Contact->Params);
        MdtConstraintReset(&Contact->Base);
    }

    // 0x00184680. adds the contact to the end of the group's list.
    void MdtContactGroupAppendContact(MdtContactGroup* Group, MdtContact* Contact)
    {
        if (!Group->First)
        {
            Group->Last = Contact;
            Group->First = Contact;
            Contact->Prev = nullptr;
            Contact->Next = nullptr;
        }
        else
        {
            Contact->Prev = Group->Last;
            Group->Last->Next = Contact;
            Group->Last = Contact;
        }
        Contact->Group = Group;
        Group->Count++;
    }

    // 0x001846f0
    void MdtContactGroupRemoveContact(MdtContactGroup* Group, MdtContact* Contact)
    {
        if (Group->First == Contact)
            Group->First = Contact->Next;
        else
            Contact->Prev->Next = Contact->Next;
        if (Group->Last == Contact)
            Group->Last = Contact->Prev;
        else
            Contact->Next->Prev = Contact->Prev;
        Contact->Prev = nullptr;
        Contact->Next = nullptr;
        Contact->Group = nullptr;
        Group->Count--;
    }
}

// 0x001886a0
MdtContact* MdtContactCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    MdtContact* Contact = reinterpret_cast<MdtContact*>(Constraint);
    Constraint->Type = 4;
    Constraint->AddRows = MdtContactAddRows;
    Constraint->MaxRows = 3;
    Contact->Next = nullptr;
    Contact->Prev = nullptr;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    MdtContactReset(Contact);
    return Contact;
}

// 0x00188350, shared with MdtBodyGetPosition
void MdtContactGetPosition(MdtContact* Contact, FLOAT* Position)
{
    Position[0] = Contact->Position[0];
    Position[1] = Contact->Position[1];
    Position[2] = Contact->Position[2];
}

// 0x00188380
void MdtContactGetNormal(MdtContact* Contact, FLOAT* Normal)
{
    Normal[0] = Contact->Normal[0];
    Normal[1] = Contact->Normal[1];
    Normal[2] = Contact->Normal[2];
}

// 0x001883b0
FLOAT MdtContactGetPenetration(MdtContact* Contact)
{
    return Contact->Penetration;
}

// 0x001883f0
MdtContactParams* MdtContactGetParams(MdtContact* Contact)
{
    return &Contact->Params;
}

// 0x001885a0
void MdtContactSetVelocity(MdtContact* Contact, FLOAT X, FLOAT Y, FLOAT Z)
{
    Contact->Velocity[0] = X;
    Contact->Velocity[2] = Z;
    Contact->Velocity[1] = Y;
    if (Contact->Velocity[2] * Contact->Velocity[2] + Contact->Velocity[1] * Contact->Velocity[1]
        + Contact->Velocity[0] * Contact->Velocity[0] > 1e-12f)
        Contact->Params.Options |= 0x100;
    else
        Contact->Params.Options &= ~0x100;
}

// 0x00188530
void MdtContactSetNormal(MdtContact* Contact, FLOAT X, FLOAT Y, FLOAT Z)
{
    Contact->Normal[0] = X;
    Contact->Normal[1] = Y;
    Contact->Normal[2] = Z;
}

// 0x00188500
void MdtContactSetPosition(MdtContact* Contact, FLOAT X, FLOAT Y, FLOAT Z)
{
    Contact->Position[0] = X;
    Contact->Position[1] = Y;
    Contact->Position[2] = Z;
}

// 0x00188560
void MdtContactSetPenetration(MdtContact* Contact, FLOAT Penetration)
{
    Contact->Penetration = Penetration;
}

// 0x00188580
void MdtContactSetParams(MdtContact* Contact, const MdtContactParams* Params)
{
    Contact->Params = *Params;
}

// 0x00188400
MdtContact* MdtContactGetNext(MdtContact* Contact)
{
    return Contact->Next;
}

// 0x00184830. destroys every contact.
void MdtContactGroupReset(MdtContactGroup* Group)
{
    if (MdtConstraintIsEnabled(&Group->Base))
        MdtConstraintDisable(&Group->Base);
    for (MdtContact* Contact = Group->First; Contact;)
    {
        if (MdtConstraintIsEnabled(&Contact->Base))
            MdtConstraintDisable(&Contact->Base);
        MdtContact* Next = MdtContactGetNext(Contact);
        MdtConstraintDestroy(&Contact->Base);
        Contact = Next;
    }
    MdtConstraintReset(&Group->Base);
    Group->First = nullptr;
    Group->Last = nullptr;
    Group->Count = 0;
    Group->Swapped = 0;
    Group->Unknown170 = 0;
    Group->Pair = nullptr;
}

// 0x001848d0
MdtContactGroup* MdtContactGroupCreate(MdtWorld* World)
{
    MdtConstraint* Constraint = MdtConstraintCreate(World);
    if (!Constraint)
        return nullptr;
    MdtContactGroup* Group = reinterpret_cast<MdtContactGroup*>(Constraint);
    Constraint->Type = 5;
    Constraint->AddRows = MdtContactGroupAddRows;
    Constraint->MaxRows = 0;
    Constraint->SetBodies = MdtConstraintSetBodiesDefault;
    Constraint->SetAxis = MdtConstraintSetAxisDefault;
    Group->First = nullptr;
    Group->Last = nullptr;
    MdtContactGroupReset(Group);
    return Group;
}

// 0x00184660
INT MdtContactGroupGetCount(MdtContactGroup* Group)
{
    return Group->Count;
}

// 0x00184630
MdtContact* MdtContactGroupGetFirstContact(MdtContactGroup* Group)
{
    return Group->First;
}

// 0x00184670
MdtContact* MdtContactGroupGetNextContact(MdtContactGroup* Group, MdtContact* Contact)
{
    return Contact->Next;
}

// 0x00184650. name guessed.
UBOOL MdtContactGroupIsSwapped(MdtContactGroup* Group)
{
    return Group->Swapped;
}

// 0x001845f0. name guessed.
void MdtContactGroupSetPair(MdtContactGroup* Group, McdModelPair* Pair)
{
    Group->Pair = Pair;
}

// 0x00184780. a new contact between the group's bodies at the end of its list.
MdtContact* MdtContactGroupCreateContact(MdtContactGroup* Group)
{
    MdtContact* Contact = MdtContactCreate(Group->Base.World);
    if (Contact)
    {
        MdtContactGroupAppendContact(Group, Contact);
        MdtConstraintSetBodies(&Contact->Base, Group->Base.Body[0], Group->Base.Body[1]);
    }
    return Contact;
}

// 0x001847c0
void MdtContactGroupDestroyContact(MdtContactGroup* Group, MdtContact* Contact)
{
    MdtContactGroupRemoveContact(Group, Contact);
    MdtConstraintDestroy(&Contact->Base);
}
