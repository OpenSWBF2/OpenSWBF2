#include "PebbleFL/pc/pcD3dxMath.h"
#include "Red3DModelElementLite.h"

#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedSegment.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Graphics/RedPose.h"
#include "RedEngineFL/Graphics/RedSegment.h"
#include "RedEngineFL/Graphics/RedSkeleton.h"
#include "RedInterfaceScreen.h"

extern float gRedInterfaceTranslateZ;


// FUNCTION: SWBF2 0x006d6c90
Red3DModelElementLite::Red3DModelElementLite()
{
    Init();
}

// FUNCTION: SWBF2 0x006d6d60
void Red3DModelElementLite::Init()
{
    m_uiModelHash = 0;
    m_Model = 0;
    m_fDepth = 0.01f;
    m_searchForModel = false;
    m_bLightingEnabled = true;
    m_boneHash = 0;
    m_fScreenShiftX = 0.0f;
}

// FUNCTION: SWBF2 0x006d6fc0
void Red3DModelElementLite::SetModel(unsigned int uiModelHash)
{
    m_uiModelHash = uiModelHash;
    m_Model = RedModel::_HashTable.Find(uiModelHash);
    m_searchForModel = m_uiModelHash && !m_Model;
}

// FUNCTION: SWBF2 0x006d7010
void Red3DModelElementLite::SetModel(const char* const pcModelName)
{
    SetModel(PblHash(pcModelName));
}

// GLOBAL: SWBF2 0x009982cc
bool Red3DModelElementLite::sPerspectiveHackEnabled;

// FUNCTION: SWBF2 0x006d7060
void Red3DModelElementLite::SetPerspectiveHack(bool bEnable)
{
    sPerspectiveHackEnabled = bEnable;
}

float Red3DModelElementLite::sPerspectiveLayoutScale = 1.0f;

void Red3DModelElementLite::SetPerspectiveLayoutScale(float fScale)
{
    sPerspectiveLayoutScale = fScale;
}

float Red3DModelElementLite::GetLayoutDepthMultiplier(bool bScreenScale, float fLayoutScale)
{
    return GetDepthMultiplier(bScreenScale) * (bScreenScale ? fLayoutScale : 1.0f);
}

// FUNCTION: SWBF2 0x006d6d20
float Red3DModelElementLite::GetDepthMultiplier(bool bScreenScale)
{
    if (bScreenScale)
    {
        return gRedInterfaceTranslateZ;
    }
    return 1.0f;
}

// FUNCTION: SWBF2 0x006d6e40
void Red3DModelElementLite::RenderUsingContext(const PblMatrix& mContext,
                                               const RedColor& color)
{
    if (!FindModel())
    {
        UpdateHotSpot(mContext, 0);
        return;
    }

    unsigned int uiFlags = GetRenderFlags();

    RedPose pose;
    pose.Clear();
    pose.BindToSkeleton(0);

    PblMatrix mWorld;
    GetDrawMatrix(mContext, mWorld);
    m_Model->SetupPose(pose);
    UpdateHotSpot(mWorld, &pose);
    RedRenderer::SetClipShiftX(m_fScreenShiftX);
    m_Model->Render(&mWorld, &pose, color, uiFlags, 0);
    RedRenderer::SetClipShiftX(0.0f);
}

struct Red3DModelSkinCache
{
    const RedModel* pModel;
    unsigned int uiName;
    unsigned int uiSegments;
    unsigned int* puiStart;
    unsigned int* puiCount;
    PblVector3* pvPos;
    unsigned char* pucBone;
};

static void FreeSkinCache(Red3DModelSkinCache*& rpCache)
{
    if (rpCache)
    {
        delete[] rpCache->puiStart;
        delete[] rpCache->puiCount;
        delete[] rpCache->pvPos;
        delete[] rpCache->pucBone;
        delete rpCache;
        rpCache = 0;
    }
}

static Red3DModelSkinCache* BuildSkinCache(const RedModel* pModel)
{
    const unsigned int uiSegments = pModel->_iNumSegments > 0 ? (unsigned int)pModel->_iNumSegments : 0;
    Red3DModelSkinCache* pCache = new Red3DModelSkinCache;
    pCache->pModel = pModel;
    pCache->uiName = pModel->GetName();
    pCache->uiSegments = uiSegments;
    pCache->puiStart = new unsigned int[uiSegments + 1];
    pCache->puiCount = new unsigned int[uiSegments + 1];
    unsigned int uiTotal = 0;
    for (unsigned int i = 0; i < uiSegments; ++i)
    {
        const RedSegment* pSegment = pModel->_apSegments[i];
        const pcShaderSegment* pShader =
            pSegment->m_uiNumBones ? dynamic_cast<const pcShaderSegment*>(pSegment) : 0;
        pCache->puiStart[i] = uiTotal;
        pCache->puiCount[i] = pShader ? pShader->GetNumVertices() : 0;
        uiTotal += pCache->puiCount[i];
    }
    pCache->pvPos = uiTotal ? new PblVector3[uiTotal] : 0;
    pCache->pucBone = uiTotal ? new unsigned char[uiTotal] : 0;
    for (unsigned int i = 0; i < uiSegments; ++i)
    {
        const pcShaderSegment* pShader = static_cast<const pcShaderSegment*>(pModel->_apSegments[i]);
        if (pCache->puiCount[i] && !pShader->ReadSkinVertices(pCache->pvPos + pCache->puiStart[i],
                                                              pCache->pucBone + pCache->puiStart[i]))
        {
            pCache->puiCount[i] = 0;
        }
    }
    return pCache;
}

static bool AddHotSpotWorldPoint(const PblVector3& vWorld, float fShift, float* pfBox, unsigned int& ruiPoints)
{
    float fX, fY;
    if (!RedInterfaceScreen::ProjectWorldPoint(RedRenderer::m_mSceneViewProjection, vWorld, fShift, fX, fY))
    {
        return false;
    }
    const bool bFirst = ruiPoints == 0;
    pfBox[0] = !bFirst && pfBox[0] < fX ? pfBox[0] : fX;
    pfBox[1] = !bFirst && pfBox[1] < fY ? pfBox[1] : fY;
    pfBox[2] = !bFirst && pfBox[2] > fX ? pfBox[2] : fX;
    pfBox[3] = !bFirst && pfBox[3] > fY ? pfBox[3] : fY;
    ++ruiPoints;
    return true;
}

static bool AddHotSpotBox(const PblBox& rBox, const PblMatrix& mWorld, float fShift, float* pfBox,
                          unsigned int& ruiPoints)
{
    for (unsigned int i = 0; i < 8; ++i)
    {
        const PblVector3 vCorner((i & 1) ? rBox._vMax.x : rBox._vMin.x,
                                 (i & 2) ? rBox._vMax.y : rBox._vMin.y,
                                 (i & 4) ? rBox._vMax.z : rBox._vMin.z);
        if (!AddHotSpotWorldPoint(mWorld.ApplyTransform(vCorner), fShift, pfBox, ruiPoints))
        {
            return false;
        }
    }
    return true;
}

Red3DModelElementLite::~Red3DModelElementLite()
{
    FreeSkinCache(m_pSkinCache);
}

bool Red3DModelElementLite::AddHotSpotSkin(int iSegment, const PblMatrix& mWorld, const RedPose* pPose,
                                           float* pfBox, unsigned int& ruiPoints)
{
    static PblMatrix s_aBones[256];
    const RedSegment* pSegment = m_Model->_apSegments[iSegment];
    const RedSkeleton* pSkeleton = m_Model->GetSkeleton();
    const unsigned int uiBones = pSegment->m_uiNumBones < 256 ? pSegment->m_uiNumBones : 256;
    if (pPose && m_Model->_bHardSkin)
    {
        pPose->GetHardSkinMatrices(s_aBones, pSegment->m_puiBoneIndexMap, uiBones);
    }
    else if (pPose)
    {
        pPose->GetSkinMatrices(s_aBones, pSegment->m_puiBoneIndexMap, uiBones);
    }
    else
    {
        pSkeleton->GetSkinMatrices(s_aBones, pSegment->m_puiBoneIndexMap, uiBones);
    }
    for (unsigned int i = 0; i < 256; ++i)
    {
        s_aBones[i] = i < uiBones ? s_aBones[i] * mWorld : mWorld;
    }

    const pcSoftwareSkinnedShaderSegment* pSoft = dynamic_cast<const pcSoftwareSkinnedShaderSegment*>(pSegment);
    if (pSoft)
    {
        PblVector3 vWorld;
        for (unsigned int i = 0; pSoft->GetSkinnedPosition(i, s_aBones, vWorld); ++i)
        {
            if (!AddHotSpotWorldPoint(vWorld, m_fScreenShiftX, pfBox, ruiPoints))
            {
                return false;
            }
        }
        return true;
    }

    if (!m_pSkinCache || m_pSkinCache->pModel != m_Model || m_pSkinCache->uiName != m_Model->GetName() ||
        m_pSkinCache->uiSegments != (m_Model->_iNumSegments > 0 ? (unsigned int)m_Model->_iNumSegments : 0))
    {
        FreeSkinCache(m_pSkinCache);
        m_pSkinCache = BuildSkinCache(m_Model);
    }
    const unsigned int uiStart = m_pSkinCache->puiStart[iSegment];
    const unsigned int uiEnd = uiStart + m_pSkinCache->puiCount[iSegment];
    for (unsigned int i = uiStart; i < uiEnd; ++i)
    {
        const unsigned char ucBone = m_pSkinCache->pucBone[i];
        if (ucBone < uiBones &&
            !AddHotSpotWorldPoint(s_aBones[ucBone].ApplyTransform(m_pSkinCache->pvPos[i]), m_fScreenShiftX,
                                  pfBox, ruiPoints))
        {
            return false;
        }
    }
    return true;
}

void Red3DModelElementLite::UpdateHotSpot(const PblMatrix& mWorld, const RedPose* pPose)
{
    if (!m_pHotSpot)
    {
        return;
    }

    float afBox[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    unsigned int uiPoints = 0;
    bool bInFront = m_Model != 0;
    const RedSkeleton* pSkeleton = bInFront ? m_Model->GetSkeleton() : 0;
    if (pPose && pSkeleton)
    {
        pPose->BindToSkeleton(pSkeleton);
    }
    for (int i = 0; bInFront && i < m_Model->_iNumSegments; ++i)
    {
        const RedSegment* pSegment = m_Model->_apSegments[i];
        if (pSegment->m_uiNumBones && pSkeleton)
        {
            bInFront = AddHotSpotSkin(i, mWorld, pPose, afBox, uiPoints);
        }
        else if (pPose && pSkeleton)
        {
            const unsigned char ucBone = (unsigned char)pSegment->m_uiBoneIndex;
            PblMatrix mBone;
            pPose->GetHardSkinMatrices(&mBone, &ucBone, 1);
            bInFront = AddHotSpotBox(pSegment->mBox, mBone * mWorld, m_fScreenShiftX, afBox, uiPoints);
        }
        else
        {
            bInFront = AddHotSpotBox(pSegment->mBox, mWorld, m_fScreenShiftX, afBox, uiPoints);
        }
    }
    if (bInFront && afBox[2] > afBox[0] && afBox[3] > afBox[1])
    {
        m_pHotSpot->SetScreenBox(afBox);
    }
    else
    {
        m_pHotSpot->ClearContext();
    }
}

// FUNCTION: SWBF2 0x006d6f90
void Red3DModelElementLite::SetBone(unsigned int uiBoneHash)
{
    m_boneHash = uiBoneHash;
}

// FUNCTION: SWBF2 0x006d6fa0
void Red3DModelElementLite::SetBone(char const* const pcBoneName)
{
    SetBone(PblTEMPHash(pcBoneName));
}

// FUNCTION: SWBF2 0x006d7030
void Red3DModelElementLite::SetModel(const RedModel* const pModel)
{
    m_Model = pModel;
    m_uiModelHash = pModel ? pModel->GetName() : 0;
    m_searchForModel = false;
}

// FUNCTION: SWBF2 0x006d6c60
Red3DModelElementLite::Red3DModelElementLite(const char* const pcName)
    : RedInterfaceElement(pcName)
{
    Init();
}

// FUNCTION: SWBF2 0x006d6ce0
bool Red3DModelElementLite::FindModel()
{
    if (m_searchForModel)
    {
        m_Model = RedModel::_HashTable.Find(m_uiModelHash);
        m_searchForModel = false;
    }
    return m_Model != 0;
}

// FUNCTION: SWBF2 0x006d6d40
unsigned int Red3DModelElementLite::GetRenderFlags() const
{
    unsigned int uFlags = 0x4000280;
    if (!m_bLightingEnabled)
    {
        uFlags = 0x4000290;
    }
    return uFlags;
}

void Red3DModelElementLite::GetDrawMatrix(const PblMatrix& mContext, PblMatrix& rWorld) const
{
    rWorld = mContext;
    PblMatrix mBone;
    if (m_boneHash && m_Model->GetBoneMatrix(m_boneHash, mBone))
    {
        rWorld *= mBone;
    }
    LocalToWorld(rWorld);
}

const PblBox* Red3DModelElementLite::GetLocalBounds()
{
    return FindModel() ? &m_Model->_BoundingBox : 0;
}

float Red3DModelElementLite::GetContextShiftX() const
{
    return m_fScreenShiftX * 0.5f * (float)RedInterfaceScreen::GetScreenWidth() *
           GetDepthMultiplier(sPerspectiveHackEnabled);
}

// FUNCTION: SWBF2 0x006d6d90
void Red3DModelElementLite::LocalToWorld(PblMatrix& mMatrix) const
{
    mMatrix[1] = mMatrix[1] * -1.0f;
    mMatrix.m[1][3] = 0.0f;

    const float fScale =
        GetLayoutDepthMultiplier(sPerspectiveHackEnabled, sPerspectiveLayoutScale) * m_fDepth;
    if (m_fScreenShiftX != 0.0f)
    {
        mMatrix.m[3][0] -= GetContextShiftX();
    }
    mMatrix.SetTranslation(fScale * mMatrix.GetTranslation());
}
