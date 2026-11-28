#pragma once

class AAshPlayHUD;
class AAshPlayPawn;
class UCanvas;

namespace AshUI
{
/** Draws the in-world HUD and every day/menu overlay owned by the play mode. */
void DrawGameHUD(AAshPlayHUD& HUD, UCanvas& Canvas, AAshPlayPawn& Pawn);
}
