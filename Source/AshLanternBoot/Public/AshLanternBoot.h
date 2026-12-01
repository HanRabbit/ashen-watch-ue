#pragma once

class UGameViewportClient;
namespace AshLanternBoot
{
// Called once, after the first playable HUD has actually submitted its title frame.
ASHLANTERNBOOT_API void RevealTitle(UGameViewportClient* Viewport);
} // namespace AshLanternBoot
