#pragma once

#include <stddef.h>
#include "FLEffect.h"
#include "PebbleFL/Common/PblVector.h"
#include "RedEngineFL/Graphics/RedColor.h"

class pcRedShader;

// VTABLE: SWBF2 0x007a3d58
class LightsaberTrailEffect : public FLEffect
{
public:

    LightsaberTrailEffect()
        : FLEffect(0xFBAB1AF0u /* "LightsaberTrail" */, RENDERABLE_POSTWORLD)
    {
        m_pShader = 0;
    }

    void RenderLightsaberTrail(const class LightsaberTrail* pTrail, unsigned int uiFlags) const;

    // SYNTHETIC: SWBF2 0x00573d30
    // LightsaberTrailEffect::`scalar deleting destructor'
    virtual void Render(unsigned int value) const;
    virtual void Init();
    virtual void Cleanup();
    virtual void ReadConfig(PblConfig& config);
    virtual FLEffectClass* BuildClass(PblConfig& config) const;

    static void Create();

    static void Destroy();

    static LightsaberTrailEffect* s_pInstance;

    pcRedShader* m_pShader;
    float m_fLIGHTSABER_TRAIL_PERSIST_TIME;
    float m_fLIGHTSABER_TRAIL_FADE_TIME;
    float m_fLIGHTSABER_TRAIL_FADE_DISTANCE;
    float m_fLIGHTSABER_TRAIL_CORE_MAX_TIME;
    float m_fLIGHTSABER_TRAIL_CORE_MAX_DISTANCE;
    float m_fLIGHTSABER_TRAIL_CORE_WIDTH;
    float m_fLIGHTSABER_TRAIL_MAX_TIME_PER_STEP;
    float m_fLIGHTSABER_TRAIL_MAX_DISTANCE_PER_STEP;

private:

    void _PlatformInit();

    void _PlatformCleanup();
};
 
 
 
 
 // VTABLE: SWBF2 0x007b156c
class LightsaberTrailClass : public FLEffectClass
{
public:

    LightsaberTrailClass();
    // SYNTHETIC: SWBF2 0x00687ce0
    // LightsaberTrailClass::~LightsaberTrailClass
    // SYNTHETIC: SWBF2 0x00687d50
    // LightsaberTrailClass::`scalar deleting destructor'
    virtual ~LightsaberTrailClass() {}
    virtual FLEffectObject* BuildEffect();

    PblVector3 m_vOffsetPos;
    PblVector3 m_vOffsetDir;
    float m_fLength;
    float m_fWidth;
    RedColor m_colorTrail;
    RedColor m_colorHead;
};
 
 

// VTABLE: SWBF2 0x007a3d20 Thread
// VTABLE: SWBF2 0x007a3d18 PblHandled
class LightsaberTrail : public FLEffectObject
{
public:
    enum { MAX_SAMPLES_PER_TRAIL = 8 };

    LightsaberTrail(const LightsaberTrailClass* pClass);
    // SYNTHETIC: SWBF2 0x00573df0
    // LightsaberTrail::`scalar deleting destructor'
    // SYNTHETIC: SWBF2 0x0057552c
    // ??_ELightsaberTrail@@WBI@AEPAXI@Z
    virtual ~LightsaberTrail()
    {
        m_bEffectActive = false;
    }
    // FUNCTION: SWBF2 0x00573da0
    virtual bool IsEffectActive() const {return m_bEffectActive;}
    // FUNCTION: SWBF2 0x00573db0
    virtual void ActivateEffect() {m_bEffectActive = true;}
    // FUNCTION: SWBF2 0x00573dc0
    virtual void DeactivateEffect() {m_bEffectActive = false;}
protected:
    virtual void UpdatedWorldMatrix();
    virtual void AddToRenderList();
    virtual void RemoveFromRenderList();

public:

    void Render(unsigned int uiFlags) const
    {
        if (m_uiNumSamples)
        {
            LightsaberTrailEffect* pEffect = LightsaberTrailEffect::s_pInstance;
            s_uiSamplePrev = 0;
            s_uiSample = 0;
            pEffect->RenderLightsaberTrail(this, uiFlags);
        }
    }
    bool IsTrailOn() const { return m_bTrailWasOn; }
    void SetTrailOn(bool bTrailOn) { m_bTrailOn = bTrailOn; }
    unsigned int GetNumSamples() const { return m_uiNumSamples; }
    float GetTime(unsigned int iSample) const { return m_afTime[(m_uiSampleNext - m_uiNumSamples + iSample) & 7]; }
    const PblVector3& GetPos(unsigned int iSample) const { return m_avPos[(m_uiSampleNext - m_uiNumSamples + iSample) & 7]; }
    const PblVector3& GetDir(unsigned int iSample) const { return m_avDir[(m_uiSampleNext - m_uiNumSamples + iSample) & 7]; }
    float GetDist(unsigned int iSample) const { return m_afDist[(m_uiSampleNext - m_uiNumSamples + iSample) & 7]; }
    float GetTimer() const { return m_fTimer; }

    float GetLastTime() const;

    unsigned int GetTotalNumSteps(float fMaxTimeStep, float fMaxDistanceStep, unsigned char* pSteps,
                         float* pTotalDistance) const;
    PblBox GetBoundingBox(float fLength) const;
    void _SetSample(float fTime) const;
    PblVector3 GetInterpolatedPos(float fTime) const;
    PblVector3 GetInterpolatedDir(float fTime) const;

protected:

    void _AddSample(float fTime, const PblVector3& vPos, const PblVector3& vDir, bool bHead);
    void _Update(float fDeltaTime, const PblVector3& vPos, const PblVector3& vDir,
                 const PblVector3& vPosPrev, const PblVector3& vDirPrev, bool bTrailOn);

public:
    LightsaberTrailClass* m_pClass;
    PblVector3 m_vPosPrev;
    PblVector3 m_vDirPrev;
    unsigned char m_bTrailOn : 1;
    unsigned char m_bTrailWasOn : 1;
    unsigned char m_bEffectActive : 1;
    unsigned char m_bTrailFull : 1;
    unsigned char z_uiReserved : 4;
    unsigned char m_uiNumSamples;
    unsigned char m_uiSampleNext;
    unsigned char m_uiSampleFirst;
    float m_fTimer;
    float m_afTime[MAX_SAMPLES_PER_TRAIL];
    PblVector3 m_avPos[MAX_SAMPLES_PER_TRAIL];
    PblVector3 m_avVel[MAX_SAMPLES_PER_TRAIL];
    PblVector3 m_avDir[MAX_SAMPLES_PER_TRAIL];
    PblVector3 m_avOmg[MAX_SAMPLES_PER_TRAIL];
    float m_afDist[MAX_SAMPLES_PER_TRAIL];
    PblVector3 m_vVelPrevSaved;
    PblVector3 m_vOmgPrevSaved;
public:
    static unsigned char s_uiSample;
    static unsigned char s_uiSamplePrev;
    static float s_fDeltaTimeInv;
};
 
 
 
 
 
 
inline LightsaberTrailClass::LightsaberTrailClass()
{
}
