#pragma once

#include "GalacticMaterial.h"
#include "EawFL/FocCampaign.h"

namespace GalacticCamera
{
const float kNear = 10.0f;
const float kFar = 10000.0f;
const float kLayerFar = 100000.0f;

enum State
{
    StateOverview,
    StateInward,
    StateFocused,
    StateOutward
};

struct Scroll
{
    float fX;
    float fY;
    float fWidth;
    float fHeight;
    bool bFeeds;
    bool bFullscreen;
    int iKeyRight;
    int iKeyForward;
};

bool Start(const FocCampaign::Start& kStart, unsigned int uWidth, unsigned int uHeight);
void SetBounds(const float afMin[2], const float afMax[2]);
void Update(float fSeconds, const Scroll& kScroll);
bool ZoomIn(int iPlanet, const float afPos[3], float fRadius);
bool ZoomOut();
bool Refocus(int iPlanet, const float afPos[3], float fRadius);
void Position(int iPlanet, const float afPos[3], float fRadius);
void PositionAt(const float afPos[2]);
bool ForwardPoint(float afOut[2]);
bool Advanced();
State GetState();
int Focus();
float Blend();
float LightBlend();
void Ray(float fX, float fY, unsigned int uWidth, unsigned int uHeight, float afOrigin[3], float afDir[3]);

void SetView(const float afTarget[3], float fPitchDegrees, float fPullback);
void GetPose(float afTarget[3], float* pfPitchDegrees, float* pfPullback);
void Eye(float afOut[3]);
void ViewProjection(unsigned int uWidth, unsigned int uHeight, float fNear, float fFar, GalacticMath::Matrix* pOut);
}
