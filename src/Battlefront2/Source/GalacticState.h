#pragma once

#include "GameState.h"

namespace GameState
{

const unsigned int kGalacticStateHash = 0x40438E59;

class GalacticState : public State
{
public:
    virtual ~GalacticState() {}
    virtual void Enter();
    virtual void Update(float, float);
    virtual void Exit();
};

void GalacticCleanup();
bool EnterGalacticFromShell();

}
