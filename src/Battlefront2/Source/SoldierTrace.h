#pragma once

#include "PebbleFL/Common/PblMatrix.h"

class ProcessedInputs;

namespace SoldierTrace
{

const unsigned int kPathSize = 260;
extern char gTracePath[kPathSize];
extern char gScriptPath[kPathSize];

bool Init();
bool IsScripted();
bool TakeStart(PblMatrix& rMatrix);
void OverrideInputs(ProcessedInputs& rInputs);
void OnSubmit(ProcessedInputs& rInputs, unsigned int uTurn);
bool TakeComplete(unsigned int uHostTurns);
void UpdateSpawn();
bool OnTurn(float fDeltaTime);

}
