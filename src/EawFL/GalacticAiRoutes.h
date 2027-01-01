#pragma once

namespace GalacticAiRoutes
{
const unsigned int kRefreshFrames = 90;
const float kMissingThreat = 6553500.0f;

struct Route
{
    bool bFound;
    float fThreat;
    float fPrefix;
    float fDistance;
};

bool Begin();
void End();
void Start(int iPlayer);
void Service(int iPlayer);
Route Find(int iPlayer, unsigned int uFrom, unsigned int uTo);
unsigned int Path(int iPlayer, unsigned int uFrom, unsigned int uTo, unsigned int* puOut, unsigned int uMax);
}
