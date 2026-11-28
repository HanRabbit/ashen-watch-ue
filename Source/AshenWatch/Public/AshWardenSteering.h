#pragma once
#include "CoreMinimal.h"

// Fixed-step travel intent, before collision. The camera and interaction ray never follow the feet.
struct FAshWardenSteering
{
    double Heading=0, PreviousHeading=0, Target=0, AngularSpeed=0, Speed=0, TravelYaw=0;

    void Reset(double Yaw)
    {
        Heading=PreviousHeading=Target=TravelYaw=Yaw;
        AngularSpeed=Speed=0.;
    }

    void Step(double Aim, double Forward, double Right, bool Sprint, double Dt, double& OutF, double& OutR)
    {
        PreviousHeading=Heading;
        const double Strength=FMath::Min(1.,FMath::Sqrt(Forward*Forward+Right*Right));
        const bool Moving=Strength>.01;
        Target=Moving ? FMath::UnwindRadians(Aim+FMath::Atan2(Right,Forward)) : Heading;
        const double Err=FMath::FindDeltaAngleRadians(Heading,Target);
        if (!Moving || FMath::Abs(Err)<.00005)
        {
            AngularSpeed=0.;
            Heading=Target;
        }
        else
        {
            // Pick up a fresh input on THIS tick (including a mid-pivot counter-steer).
            // The pickup is an angular velocity, not a yaw offset. Ease out before meeting the mark.
            const double Decel=FMath::DegreesToRadians(9000.);
            // Feather the last few degrees of a 45-degree tap instead of hitting a hard stop.
            const double Arrival=FMath::DegreesToRadians(40.)+16.*FMath::Abs(Err);
            const double Limit=FMath::Min3(FMath::DegreesToRadians(570.),Arrival,FMath::Sqrt(2.*Decel*FMath::Abs(Err)));
            const double Along=FMath::Max(0.,AngularSpeed*FMath::Sign(Err));
            const double Rate=FMath::Min(Limit,FMath::Max(Along,FMath::DegreesToRadians(180.))+FMath::DegreesToRadians(6900.)*Dt);
            const double Turn=FMath::Min(FMath::Abs(Err),Dt*Rate);
            Heading=FMath::UnwindRadians(Heading+FMath::Sign(Err)*Turn);
            AngularSpeed=Turn>=FMath::Abs(Err) ? 0. : Rate*FMath::Sign(Err);
        }

        // Don't hold a direction key hostage to an animation. Steer the actual velocity
        // toward the input from the first tick; brake the old component quickly. A large
        // reversal starts with a small weight-transfer step, not a full-speed backwards run.
        const double Max=Sprint ? 3.1 : 1.8;
        const double Rem=FMath::Abs(FMath::FindDeltaAngleRadians(Heading,Target));
        const double Align=1.-FMath::SmoothStep(FMath::DegreesToRadians(28.),FMath::DegreesToRadians(150.),Rem);
        const double Desired=Moving ? Strength*FMath::Lerp(.16,Max,Align) : 0.;
        const FVector2D Dir(FMath::Cos(Target),FMath::Sin(Target));
        const FVector2D Current(Speed*FMath::Cos(TravelYaw),Speed*FMath::Sin(TravelYaw));
        const double Along=FVector2D::DotProduct(Current,Dir);
        const FVector2D Side=Current-Along*Dir;
        const double SideSpeed=Side.Size();
        const double Rate=(Along<0. || Desired<Along || !Moving) ? 34. : 16.;
        const double NewAlong=Along+FMath::Clamp(Desired-Along,-Rate*Dt,Rate*Dt);
        const FVector2D Velocity=NewAlong*Dir + Side*(SideSpeed>SMALL_NUMBER ? FMath::Max(0.,1.-34.*Dt/SideSpeed) : 0.);
        Speed=FMath::Min(Velocity.Size(),Max);
        if (Speed>SMALL_NUMBER) TravelYaw=FMath::Atan2(Velocity.Y,Velocity.X);
        OutF=Speed/Max*FMath::Cos(TravelYaw-Aim);
        OutR=Speed/Max*FMath::Sin(TravelYaw-Aim);
    }

    double Interpolated(double Alpha) const { return PreviousHeading+FMath::FindDeltaAngleRadians(PreviousHeading,Heading)*Alpha; }
};
