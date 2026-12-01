#include "AshPlayMode.h"

#include "AshPlayPawn.h"
#include "AshUI.h"
#include "AshLanternBoot.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "GameFramework/PlayerController.h"

AAshPlayMode::AAshPlayMode()
{
    DefaultPawnClass = AAshPlayPawn::StaticClass();
    HUDClass = AAshPlayHUD::StaticClass();
}

int32 AAshPlayHUD::PickMenuRow(float X, float Y) const
{
    const APlayerController* PC = GetOwningPlayerController();
    const AAshPlayPawn* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
    if (!Pawn || !Pawn->MenuOpen())
    {
        return INDEX_NONE;
    }

    for (int32 Row = MenuHitRows.Num() - 1; Row >= 0; --Row)
    {
        const FAshHUDMenuHitRow& Hit = MenuHitRows[Row];
        if (X >= Hit.X && X < Hit.X + Hit.Width && Y >= Hit.Y && Y < Hit.Y + Hit.Height)
        {
            return Hit.Index;
        }
    }
    return INDEX_NONE;
}

void AAshPlayHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC = GetOwningPlayerController();
    auto* Pawn = PC ? Cast<AAshPlayPawn>(PC->GetPawn()) : nullptr;
    if (!Canvas || !Pawn)
    {
        return;
    }
    AshUI::DrawGameHUD(*this, *Canvas, *Pawn);
    if (!bSubmittedBootFrame && GetWorld()->GetGameViewport())
    {
        bSubmittedBootFrame = true;
        AshLanternBoot::RevealTitle(GetWorld()->GetGameViewport());
    }
}
