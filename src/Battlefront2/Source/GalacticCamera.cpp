#include <math.h>
#include <string.h>

#include "GalacticCamera.h"

#include "EawFL/FocDatabase.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

const float kPi = 3.14159265358979f;
const float kMaxScrollSeconds = 1.0f;
const float kScrollForwardFactor = 1.2f;
const float kScrollStop = 0.1f;

struct Constants
{
    float fPlane;
    float fPitch;
    float fPullback;
    float fZoomPitch;
    float fZoomPullback;
    float afZoomOffset[3];
    float fZoomTime;
    float fMinSpeed;
    float fMaxSpeed;
    float fEdge;
    float fOffscreen;
    float fAcceleration;
    float fDeceleration;
};

Constants skConst;
float safTarget[3];
float sfPitch;
float sfPullback;
float safEye[3];
float safScroll[3];
float safVelocity[2];
float safBoundMin[2];
float safBoundMax[2];
bool sbBounds;
bool sbClamped;
GalacticCamera::State seState;
bool sbAdvanced;
int siFocus = -1;
float safFocus[3];
float sfRadius;
float sfAlpha;
float sfFlight;

void Cross(const float afA[3], const float afB[3], float afOut[3])
{
    afOut[0] = afA[1] * afB[2] - afA[2] * afB[1];
    afOut[1] = afA[2] * afB[0] - afA[0] * afB[2];
    afOut[2] = afA[0] * afB[1] - afA[1] * afB[0];
}

float Dot(const float afA[3], const float afB[3])
{
    return afA[0] * afB[0] + afA[1] * afB[1] + afA[2] * afB[2];
}

bool Constant(const char* pcTag, float* pfOut, unsigned int uCount)
{
    if (FocDatabase::GetFloatList(FocDatabase::TheConstants(), pcTag, pfOut, uCount) == uCount)
    {
        return true;
    }
    LOG(LogEaw, Error, "galactic camera: GameConstants has no %s", pcTag);
    return false;
}

float Clamp(float f, float fLo, float fHi)
{
    return f < fLo ? fLo : f > fHi ? fHi : f;
}

float Basis(float afSide[3], float afUp[3], float afForward[3])
{
    for (int c = 0; c < 3; ++c)
    {
        afForward[c] = safTarget[c] - safEye[c];
    }
    GalacticMath::Normalize(afForward);
    const float afWorldUp[3] = { 0.0f, 0.0f, 1.0f };
    Cross(afForward, afWorldUp, afSide);
    GalacticMath::Normalize(afSide);
    Cross(afSide, afForward, afUp);
    return 1.0f / tanf(atanf(0.5f) * 0.5f);
}

float DirectionSpeed(float fPenetration, bool bFullscreen)
{
    if (!(fPenetration > 0.0f))
    {
        return 0.0f;
    }
    const float fLow = skConst.fMinSpeed;
    const float fHigh = skConst.fMaxSpeed;
    if (bFullscreen)
    {
        return fLow + (fHigh - fLow) / 2.0f;
    }
    const float fOff = skConst.fOffscreen > 1e-6f ? skConst.fOffscreen : 1e-6f;
    return fLow + (fHigh - fLow) * (fPenetration < fOff ? fPenetration : fOff) / fOff;
}

float Penetration(bool bKey, float fBeyond, bool bFeeds)
{
    return bKey ? skConst.fOffscreen : bFeeds ? Clamp(fBeyond, 0.0f, skConst.fOffscreen) : 0.0f;
}

void ScrollStep(float fSeconds, const GalacticCamera::Scroll& kScroll, float afOut[2])
{
    const float fOff = skConst.fOffscreen;
    const float fEdge = skConst.fEdge;
    const bool bX = kScroll.bFeeds && kScroll.fX >= -fOff && kScroll.fX <= kScroll.fWidth + fOff;
    const bool bY = kScroll.bFeeds && kScroll.fY >= -fOff && kScroll.fY <= kScroll.fHeight + fOff;
    const float fLeft = DirectionSpeed(Penetration(kScroll.iKeyRight < 0, fEdge - kScroll.fX, bX), kScroll.bFullscreen);
    const float fRight = DirectionSpeed(
        Penetration(kScroll.iKeyRight > 0, kScroll.fX - (kScroll.fWidth - 1.0f - fEdge), bX), kScroll.bFullscreen);
    const float fUp = DirectionSpeed(Penetration(kScroll.iKeyForward > 0, fEdge - kScroll.fY, bY), kScroll.bFullscreen);
    const float fDown = DirectionSpeed(
        Penetration(kScroll.iKeyForward < 0, kScroll.fY - (kScroll.fHeight - 1.0f - fEdge), bY), kScroll.bFullscreen);
    const float fDelta = Clamp(fSeconds, 0.0f, kMaxScrollSeconds);
    const float afWant[2] = { (fRight - fLeft) * fDelta, (fUp - fDown) * kScrollForwardFactor * fDelta };
    if (afWant[0] == 0.0f && afWant[1] == 0.0f)
    {
        const float fDecel = skConst.fDeceleration > 1.0f ? skConst.fDeceleration : 1.0f;
        safVelocity[0] /= fDecel;
        safVelocity[1] /= fDecel;
        if (fabsf(safVelocity[0]) < kScrollStop && fabsf(safVelocity[1]) < kScrollStop)
        {
            safVelocity[0] = safVelocity[1] = 0.0f;
        }
    }
    else
    {
        for (int c = 0; c < 2; ++c)
        {
            safVelocity[c] += afWant[c] * skConst.fAcceleration;
            safVelocity[c] = Clamp(safVelocity[c], afWant[c] < 0.0f ? afWant[c] : 0.0f,
                                   afWant[c] > 0.0f ? afWant[c] : 0.0f);
        }
    }
    afOut[0] = safVelocity[0];
    afOut[1] = safVelocity[1];
}

void Pan(const float afBy[2])
{
    if (seState != GalacticCamera::StateOverview || (afBy[0] == 0.0f && afBy[1] == 0.0f))
    {
        return;
    }
    const float afWant[2] = { safScroll[0] + afBy[0], safScroll[1] + afBy[1] };
    bool bClamped = false;
    for (int c = 0; c < 2; ++c)
    {
        safScroll[c] = afWant[c];
        if (sbBounds)
        {
            safScroll[c] = Clamp(afWant[c], safBoundMin[c], safBoundMax[c]);
            bClamped = bClamped || safScroll[c] != afWant[c];
        }
    }
    safScroll[2] = skConst.fPlane;
    if (bClamped != sbClamped)
    {
        sbClamped = bClamped;
        if (bClamped)
        {
            LOG(LogEaw, Inform, "galactic camera clamp: scroll %.1f %.1f held at bounds", safScroll[0], safScroll[1]);
        }
    }
}

void Pose()
{
    float fBlend = GalacticCamera::Blend();
    const float afFocus[3] = { safFocus[0] + sfRadius * skConst.afZoomOffset[0],
                               safFocus[1] + sfRadius * skConst.afZoomOffset[1],
                               safFocus[2] + sfRadius * skConst.afZoomOffset[2] };
    float afTarget[3];
    for (int c = 0; c < 3; ++c)
    {
        afTarget[c] = safScroll[c] + (afFocus[c] - safScroll[c]) * fBlend;
    }
    const float fPitch = skConst.fPitch + (skConst.fZoomPitch - skConst.fPitch) * fBlend;
    const float fPull = skConst.fPullback + (sfRadius * skConst.fZoomPullback - skConst.fPullback) * fBlend;
    GalacticCamera::SetView(afTarget, fPitch, fPull);
}

}

bool GalacticCamera::Start(const FocCampaign::Start& kStart, unsigned int uWidth, unsigned int uHeight)
{
    Constants k;
    memset(&k, 0, sizeof(k));
    if (!Constant("Galactic_Scroll_Plane", &k.fPlane, 1) || !Constant("GMC_InitialPitchAngleDegrees", &k.fPitch, 1) ||
        !Constant("GMC_InitialPullbackDistance", &k.fPullback, 1) ||
        !Constant("GMC_ZoomedPitchAngleDegrees", &k.fZoomPitch, 1) ||
        !Constant("GMC_ZoomedPullbackPlanetRadiusFraction", &k.fZoomPullback, 1) ||
        !Constant("GMC_ZoomedPositionOffsetPlanetRadiusFractions", k.afZoomOffset, 3) ||
        !Constant("GMC_ZoomTime", &k.fZoomTime, 1) || !Constant("Strategic_Min_Scroll_Speed", &k.fMinSpeed, 1) ||
        !Constant("Strategic_Max_Scroll_Speed", &k.fMaxSpeed, 1) ||
        !Constant("Strategic_Edge_Scroll_Region", &k.fEdge, 1) ||
        !Constant("Strategic_Offscreen_Scroll_Region", &k.fOffscreen, 1) ||
        !Constant("Scroll_Acceleration_Factor", &k.fAcceleration, 1) ||
        !Constant("Scroll_Deceleration_Factor", &k.fDeceleration, 1))
    {
        return false;
    }
    skConst = k;
    float afTarget[3] = { 0.0f, 0.0f, k.fPlane };
    const int iHome = kStart.uLocal < kStart.uPlayers ? kStart.akPlayers[kStart.uLocal].iHome : -1;
    const char* pcHome = "none";
    if (iHome >= 0 && (unsigned int)iHome < kStart.uPlanets)
    {
        afTarget[0] = kStart.akPlanets[iHome].afPos[0];
        afTarget[1] = kStart.akPlanets[iHome].afPos[1];
        pcHome = FocDatabase::Name(kStart.akPlanets[iHome].uType);
    }
    memcpy(safScroll, afTarget, sizeof(safScroll));
    safVelocity[0] = safVelocity[1] = 0.0f;
    sbBounds = false;
    sbClamped = false;
    seState = StateOverview;
    sbAdvanced = false;
    siFocus = -1;
    sfRadius = 0.0f;
    sfAlpha = 0.0f;
    sfFlight = 0.0f;
    memset(safFocus, 0, sizeof(safFocus));
    Pose();
    const float fAspect = uHeight ? (float)uWidth / (float)uHeight : 0.0f;
    LOG(LogEaw, Inform, "galactic camera start: target %s pos %.3f %.3f %.3f pitch %.3f pull %.3f aspect %.4f", pcHome,
        afTarget[0], afTarget[1], afTarget[2], k.fPitch, k.fPullback, fAspect);
    LOG(LogEaw, Inform,
        "galactic camera zoom: pitch %.3f pull %.3f x radius offset %.3f %.3f %.3f time %.3f; scroll speed %.1f..%.1f "
        "edge %.1f offscreen %.1f acceleration %.3f deceleration %.3f",
        k.fZoomPitch, k.fZoomPullback, k.afZoomOffset[0], k.afZoomOffset[1], k.afZoomOffset[2], k.fZoomTime,
        k.fMinSpeed, k.fMaxSpeed, k.fEdge, k.fOffscreen, k.fAcceleration, k.fDeceleration);
    return true;
}

void GalacticCamera::SetBounds(const float afMin[2], const float afMax[2])
{
    for (int c = 0; c < 2; ++c)
    {
        const float fPad = 0.15f * (afMax[c] - afMin[c]) * 0.5f;
        safBoundMin[c] = afMin[c] - fPad;
        safBoundMax[c] = afMax[c] + fPad;
    }
    sbBounds = true;
    LOG(LogEaw, Inform, "galactic camera bounds: x %.1f..%.1f y %.1f..%.1f", safBoundMin[0], safBoundMax[0],
        safBoundMin[1], safBoundMax[1]);
}

void GalacticCamera::Update(float fSeconds, const Scroll& kScroll)
{
    if (seState == StateInward || seState == StateOutward)
    {
        sfFlight += fSeconds > 0.0f ? fSeconds : 0.0f;
        sfAlpha = skConst.fZoomTime > 0.0f ? Clamp(sfFlight / skConst.fZoomTime, 0.0f, 1.0f) : 1.0f;
        if (sfAlpha >= 1.0f)
        {
            seState = seState == StateInward ? StateFocused : StateOverview;
            if (seState == StateOverview)
            {
                siFocus = -1;
            }
            LOG(LogEaw, Inform, "galactic camera %s", seState == StateFocused ? "focused" : "overview");
        }
    }
    float afBy[2];
    ScrollStep(fSeconds, kScroll, afBy);
    Pan(afBy);
    Pose();
}

bool GalacticCamera::ZoomIn(int iPlanet, const float afPos[3], float fRadius)
{
    if (seState == StateFocused && iPlanet == siFocus)
    {
        if (sbAdvanced)
        {
            return false;
        }
        sbAdvanced = true;
        return true;
    }
    if (seState != StateOverview || !(fRadius > 0.0f))
    {
        return false;
    }
    siFocus = iPlanet;
    memcpy(safFocus, afPos, sizeof(safFocus));
    sfRadius = fRadius;
    seState = StateInward;
    sfAlpha = 0.0f;
    sfFlight = 0.0f;
    return true;
}

bool GalacticCamera::ZoomOut()
{
    if (seState == StateFocused && sbAdvanced)
    {
        sbAdvanced = false;
        return true;
    }
    sbAdvanced = false;
    if (seState != StateInward && seState != StateFocused)
    {
        seState = StateOverview;
        return false;
    }
    seState = StateOutward;
    sfAlpha = 0.0f;
    sfFlight = 0.0f;
    return true;
}

bool GalacticCamera::Refocus(int iPlanet, const float afPos[3], float fRadius)
{
    if ((seState != StateFocused && seState != StateInward) || !(fRadius > 0.0f))
    {
        return false;
    }
    sbAdvanced = sbAdvanced && iPlanet == siFocus;
    siFocus = iPlanet;
    memcpy(safFocus, afPos, sizeof(safFocus));
    sfRadius = fRadius;
    seState = StateFocused;
    sfAlpha = 1.0f;
    return true;
}

void GalacticCamera::Position(int iPlanet, const float afPos[3], float fRadius)
{
    if (seState == StateOverview || seState == StateOutward)
    {
        PositionAt(afPos);
    }
    else
    {
        Refocus(iPlanet, afPos, fRadius);
    }
}

void GalacticCamera::PositionAt(const float afPos[2])
{
    safScroll[0] = afPos[0];
    safScroll[1] = afPos[1];
    safScroll[2] = skConst.fPlane;
    safVelocity[0] = safVelocity[1] = 0.0f;
    Pose();
}

bool GalacticCamera::ForwardPoint(float afOut[2])
{
    const float afDir[3] = { safTarget[0] - safEye[0], safTarget[1] - safEye[1], safTarget[2] - safEye[2] };
    if (fabsf(afDir[2]) < 1e-8f)
    {
        return false;
    }
    const float t = -safEye[2] / afDir[2];
    afOut[0] = safEye[0] + afDir[0] * t;
    afOut[1] = safEye[1] + afDir[1] * t;
    return true;
}

GalacticCamera::State GalacticCamera::GetState()
{
    return seState;
}

bool GalacticCamera::Advanced()
{
    return seState == StateFocused && sbAdvanced;
}

int GalacticCamera::Focus()
{
    return seState == StateOverview ? -1 : siFocus;
}

float GalacticCamera::Blend()
{
    if (seState == StateFocused)
    {
        return 1.0f;
    }
    if (seState == StateOverview)
    {
        return 0.0f;
    }
    const float fSmooth = sfAlpha * sfAlpha * (3.0f - 2.0f * sfAlpha);
    return seState == StateOutward ? 1.0f - fSmooth : fSmooth;
}

float GalacticCamera::LightBlend()
{
    return seState == StateFocused  ? 1.0f
           : seState == StateInward  ? sfAlpha
           : seState == StateOutward ? 1.0f - sfAlpha
                                     : 0.0f;
}

void GalacticCamera::Ray(float fX, float fY, unsigned int uWidth, unsigned int uHeight, float afOrigin[3],
                         float afDir[3])
{
    float afSide[3];
    float afUp[3];
    float afForward[3];
    const float fScaleX = Basis(afSide, afUp, afForward);
    const float fAspect = uHeight ? (float)uWidth / (float)uHeight : 4.0f / 3.0f;
    const float fNx = uWidth ? 2.0f * fX / (float)uWidth - 1.0f : 0.0f;
    const float fNy = uHeight ? 1.0f - 2.0f * fY / (float)uHeight : 0.0f;
    for (int c = 0; c < 3; ++c)
    {
        afOrigin[c] = safEye[c];
        afDir[c] = afForward[c] + afSide[c] * (fNx / fScaleX) + afUp[c] * (fNy / (fScaleX * fAspect));
    }
    GalacticMath::Normalize(afDir);
}

void GalacticCamera::SetView(const float afTarget[3], float fPitchDegrees, float fPullback)
{
    memcpy(safTarget, afTarget, sizeof(safTarget));
    sfPitch = fPitchDegrees;
    sfPullback = fPullback;
    const float fAngle = -fPitchDegrees * kPi / 180.0f;
    safEye[0] = afTarget[0];
    safEye[1] = afTarget[1] - cosf(fAngle) * fPullback;
    safEye[2] = afTarget[2] + sinf(fAngle) * fPullback;
}

void GalacticCamera::GetPose(float afTarget[3], float* pfPitchDegrees, float* pfPullback)
{
    memcpy(afTarget, safTarget, sizeof(safTarget));
    *pfPitchDegrees = sfPitch;
    *pfPullback = sfPullback;
}

void GalacticCamera::Eye(float afOut[3])
{
    memcpy(afOut, safEye, sizeof(safEye));
}

void GalacticCamera::ViewProjection(unsigned int uWidth, unsigned int uHeight, float fNear, float fFar,
                                    GalacticMath::Matrix* pOut)
{
    float afSide[3];
    float afRealUp[3];
    float afForward[3];
    const float fScaleX = Basis(afSide, afRealUp, afForward);

    GalacticMath::Matrix kView;
    GalacticMath::Identity(&kView);
    for (int c = 0; c < 3; ++c)
    {
        kView.m[c] = afSide[c];
        kView.m[4 + c] = afRealUp[c];
        kView.m[8 + c] = -afForward[c];
    }
    kView.m[3] = -Dot(afSide, safEye);
    kView.m[7] = -Dot(afRealUp, safEye);
    kView.m[11] = Dot(afForward, safEye);

    const float fAspect = uHeight ? (float)uWidth / (float)uHeight : 4.0f / 3.0f;
    GalacticMath::Matrix kProjection;
    memset(&kProjection, 0, sizeof(kProjection));
    kProjection.m[0] = fScaleX;
    kProjection.m[5] = fScaleX * fAspect;
    kProjection.m[10] = fFar / (fNear - fFar);
    kProjection.m[11] = fNear * fFar / (fNear - fFar);
    kProjection.m[14] = -1.0f;
    GalacticMath::Multiply(kProjection, kView, pOut);
}
