#pragma once

#include "EawFL/FocDatabase.h"

namespace FocUiCard
{
enum Kind
{
    kNone,
    kBuild,
    kOverview,
    kPad,
    kFeature,
    kFleet,
    kPlanet,
    kIncome,
    kSlice,
    kDialog,
    kMap
};

struct Timing
{
    double dDelay;
    double dMinimum;
    double dFadeRate;
    double dHovered;
    double dRemaining;
    double dAlpha;
    unsigned long long uCandidate;
    unsigned long long uShown;
};

void Service(Timing& k, unsigned long long uHovered, double dElapsed, bool bAdmitted);
void Build();
void Release();
void Pointer(float fX, float fY, bool bIdle);
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
void DrawCards(unsigned int uWidth, unsigned int uHeight);
void Offer(unsigned int uKind, unsigned int uIndex, FocDatabase::Object uType);
unsigned long long Candidate();
unsigned long long Shown();
double Alpha();
double Hovered();
double Remaining();
int GateMs();
bool PlanetShown();
void Advisor(const wchar_t* pcText, unsigned int uLength, const float afTint[4], float fAlpha);
unsigned int Intelligence(unsigned int uPlanet);
}
