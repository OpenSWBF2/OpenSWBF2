#pragma once

#include <stddef.h>
#include "RedInterfaceElement.h"

class PblBox;
class RedPose;
class RedModel;
struct Red3DModelSkinCache;

// VTABLE: SWBF2 0x00773148
class Red3DModelElementLite : public RedInterfaceElement
{
public:

    Red3DModelElementLite();

    Red3DModelElementLite(const char* const pcName);

    // SYNTHETIC: SWBF2 0x00556290
    // Red3DModelElementLite::~Red3DModelElementLite

    virtual ~Red3DModelElementLite();

    void SetModel(unsigned int uiModelHash);
    void SetModel(const char* const pcModelName);

    void SetModel(const RedModel* const pModel);

    void SetBone(unsigned int uiBoneHash);

    void SetBone(const char* const pcBoneName);

    const RedModel* GetModel() const { return m_Model; }
    unsigned int GetBone() const { return m_boneHash; }
    bool IsLightningEnabled() const { return m_bLightingEnabled; }
    void EnableLighting(bool bEnable) { m_bLightingEnabled = bEnable; }
    float GetDepth() const { return m_fDepth; }

    static float GetDepthMultiplier(bool bScreenScale);
    static float GetLayoutDepthMultiplier(bool bScreenScale, float fLayoutScale);
    void SetDepth(float fDepth) { m_fDepth = fDepth; }
    float GetScreenShiftX() const { return m_fScreenShiftX; }
    void SetScreenShiftX(float fShiftX) { m_fScreenShiftX = fShiftX; }
    float GetContextShiftX() const;

    // FUNCTION: SWBF2 0x00555c40
    virtual bool IsModel() const { return true; }

    static void SetPerspectiveHack(bool bEnable);
    static bool sPerspectiveHackEnabled;
    static void SetPerspectiveLayoutScale(float fScale);
    static float sPerspectiveLayoutScale;

    bool FindModel();
    unsigned int GetRenderFlags() const;
    void LocalToWorld(PblMatrix& mMatrix) const;
    virtual void GetDrawMatrix(const PblMatrix& mContext, PblMatrix& rWorld) const;
    const PblBox* GetLocalBounds();

protected:

    void Init();

    void UpdateHotSpot(const PblMatrix& mWorld, const RedPose* pPose);

    bool AddHotSpotSkin(int iSegment, const PblMatrix& mWorld, const RedPose* pPose, float* pfBox,
                        unsigned int& ruiPoints);

    virtual void RenderUsingContext(const PblMatrix& mContext, const RedColor& color);

public:
    float m_fDepth;
    unsigned int m_uiModelHash;
    const RedModel* m_Model;
    unsigned int m_boneHash;
    bool m_bLightingEnabled : 1;
    bool m_searchForModel : 1;
    float m_fScreenShiftX;
    Red3DModelSkinCache* m_pSkinCache = 0;
};
 
 
 
 
 
