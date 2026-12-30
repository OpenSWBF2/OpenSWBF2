#pragma once

namespace GalacticHistory
{
const unsigned int kCapacity = 100;

struct Sample
{
    unsigned int uFrame;
    float fEconomy;
    float fMilitary;
    unsigned int uPlanets;
    int iTech;
};

typedef void (*Observer)(int iPlayer, const Sample& kSample);

bool Reset();
void End();
void Service(unsigned int uFrame);
unsigned int Count(int iPlayer);
const Sample& At(int iPlayer, unsigned int u);
void SetObserver(Observer pfnObserver);
}
