#pragma once

#include "FocUi.h"

namespace FocUiHeroBar
{
struct Entry
{
    FocDatabase::Object uType;
    unsigned int uPlanet;
    bool bScheduled;
    int iStart;
    int iDue;
    float fCompletion;
    int iRank;
    unsigned int uSlot;
};

void Build(FocUi::Handler pfnPress);
void Release();
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
void Hover(int iWidget);
bool Shown();
unsigned int Variant();
unsigned int Slots();
unsigned int Entries();
const Entry& EntryAt(unsigned int uEntry);
int PressPlanet(int iWidget, bool* pbScheduled, FocDatabase::Object* puType);
}
