#include "EngineClasses.h"

// 0x000eb8b9. a walking player pawn ranks by predicted distance to the actor it was sent to.
FLOAT APawn::GetNetPriority(FVector& ViewPos, FVector& ViewDir, AActor* Sent, FLOAT Time, FLOAT Lag)
{
    if (Controller && Controller->bIsPlayer && Sent && Physics == 1 && !Sent->bNetOwner && Sent->bHidden == bHidden)
    {
        const FLOAT HalfLag = Lag * 0.5f;
        const FLOAT SentTime = HalfLag + Time;
        const FVector Delta(
            Sent->Location.X + Sent->Velocity.X * SentTime - (Velocity.X * HalfLag + Location.X),
            Sent->Location.Y + Sent->Velocity.Y * SentTime - (Velocity.Y * HalfLag + Location.Y),
            Sent->Location.Z + Sent->Velocity.Z * SentTime - (Velocity.Z * HalfLag + Location.Z));
        FLOAT Distance = Delta.Z * Delta.Z + Delta.Y * Delta.Y + Delta.X * Delta.X;
        if (ViewDir.Z * (Location.Z - ViewPos.Z) + ViewDir.Y * (Location.Y - ViewPos.Y) + ViewDir.X * (Location.X - ViewPos.X) < 0.f)
            Distance *= 0.2f;
        Time = (Distance / GroundSpeed) * 2.f + Time * 0.5f;
    }
    return Time * NetPriority;
}
