#pragma once

#include "FocUi.h"

namespace FocUiRadar
{
enum Art
{
    kArtIcon,
    kArtSelected,
    kArtOver
};

enum Animation
{
    kAnimNone,
    kAnimMove,
    kAnimAttack
};

struct Blip
{
    unsigned int uPlanet;
    int iWidget;
    float afLocal[2];
    float afGui[2];
    bool bKnown;
    float afRgb[3];
    float fAlpha;
    unsigned int uArt;
    int iFlash;
};

struct View
{
    bool bLoaded;
    bool bVisible;
    bool bAimed;
    float afCentre[2];
    unsigned int uAnimation;
    float fTime;
    float fSpeed;
};

void Build(FocUi::Handler pfnPress);
void Release();
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
void Pointer(float fX, float fY);
bool Covers(float fX, float fY);
int PickPlanet(float fX, float fY);
bool Locate(float fX, float fY, int* piPlanet, float afWorld[2]);
void Positioned(const float afWorld[2]);
void Play(unsigned int uAnimation, float fSpeed);
bool OnMap();
unsigned int Positions();
const float* LastPosition();
const View& GetView();
const char* AnimationName(unsigned int uAnimation);
unsigned int Blips();
const Blip& BlipAt(unsigned int uBlip);
float ScanSeconds();
bool ScanOffset(float afOut[2], float afRate[2]);
}
