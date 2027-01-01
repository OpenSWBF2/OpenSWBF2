#pragma once

#include "EawFL/FocCampaign.h"

namespace GalacticParticles
{
bool Begin(const FocCampaign::Start& kStart);
void End();
void Update(float fGameSeconds, bool bPaused);
void Draw(unsigned int uLayer);
unsigned int Live();
}
