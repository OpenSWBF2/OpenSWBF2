#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CollisionDump.h"

#include <float.h>
#include <math.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include <algorithm>
#include <unordered_set>
#include <vector>

#include "CollisionBody.h"
#include "CollisionManager.h"
#include "CollisionMesh.h"
#include "CollisionModel.h"
#include "CollisionObject.h"
#include "CollisionObjectType.h"
#include "CollisionPrimitive.h"
#include "GameLoop.h"
#include "TreeGrid.h"
#include "RedEngineFL/Application/RedTerrain.h"
#include "RedEngineFL/Util/RedLog.h"

using CollisionDump::Visitor;

namespace
{

const int kMaxTreeDepth = 256;
const unsigned int kMaxLeafVerts = 100;
const float kTileSize = 32.0f;
const float kCellSize = 0.5f;
const float kRampMinDeg = 10.0f;
const float kRampMaxDeg = 40.0f;
const float kWalkableDeg = 45.0f;
const float kFlatDeg = 10.0f;
const float kLedgeDrop = 1.0f;
const int kLedgeReach = 4;
const float kStepMin = 0.2f;
const float kStepMax = 0.6f;
const float kBlockEpsilon = 0.001f;
const unsigned int kMaxRasterCells = 80u * 1000u * 1000u;
const float kStartBack = 5.0f;
const float kRadToDeg = 57.29577951308232f;

bool sbDone;

struct CollectData : TreeGridCallbackData
{
    std::vector<const CollisionObject*>* pList;
    std::unordered_set<const void*>* pSeen;
};

bool CollectCallback(const TreeGridObject* pObject, TreeGridCallbackData* pData, float&)
{
    if (pObject && (pObject->GetObjectData(0) & COLL_STATIC))
    {
        CollectData* pCollect = static_cast<CollectData*>(pData);
        if (pCollect->pSeen->insert(pObject).second)
        {
            pCollect->pList->push_back(static_cast<const CollisionObject*>(pObject));
        }
    }
    return true;
}

bool Overlaps(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, const PblVector3& vMin,
              const PblVector3& vMax)
{
    const float fMinX = std::min(vA.x, std::min(vB.x, vC.x));
    const float fMaxX = std::max(vA.x, std::max(vB.x, vC.x));
    const float fMinZ = std::min(vA.z, std::min(vB.z, vC.z));
    const float fMaxZ = std::max(vA.z, std::max(vB.z, vC.z));
    return fMaxX >= vMin.x && fMinX <= vMax.x && fMaxZ >= vMin.z && fMinZ <= vMax.z;
}

struct MeshWalk
{
    const CollisionMesh* pMesh;
    const PblMatrix* pMatrix;
    Visitor* pVisitor;
    CollisionDump::WalkStats* pStats;
    PblVector3 vMin;
    PblVector3 vMax;
};

void WalkNode(const CollisionTreeNode* pNode, int iDepth, MeshWalk& rWalk)
{
    if (!pNode || iDepth > kMaxTreeDepth)
    {
        ++rWalk.pStats->uMalformedLeaves;
        return;
    }
    if (!pNode->isleaf)
    {
        WalkNode(pNode + 1, iDepth + 1, rWalk);
        WalkNode(pNode->GetGChild(), iDepth + 1, rWalk);
        return;
    }
    ++rWalk.pStats->uLeaves;
    const unsigned int uNumVerts = pNode->numVerts;
    const unsigned short* pIndices = static_cast<const CollisionTreeLeaf*>(pNode)->GetIndexPointer();
    if (uNumVerts < 3 || uNumVerts > kMaxLeafVerts || !pIndices)
    {
        ++rWalk.pStats->uMalformedLeaves;
        return;
    }
    PblVector3 avWorld[kMaxLeafVerts];
    for (unsigned int i = 0; i < uNumVerts; ++i)
    {
        if (pIndices[i] >= rWalk.pMesh->mPoslCount)
        {
            ++rWalk.pStats->uMalformedLeaves;
            return;
        }
        avWorld[i] = rWalk.pMatrix->ApplyTransform(rWalk.pMesh->mPoslList[pIndices[i]]);
    }
    for (unsigned int i = 1; i + 1 < uNumVerts; ++i)
    {
        if (Overlaps(avWorld[0], avWorld[i], avWorld[i + 1], rWalk.vMin, rWalk.vMax))
        {
            rWalk.pVisitor->Triangle(avWorld[0], avWorld[i], avWorld[i + 1], false);
        }
    }
}

void EmitTerrainTriangle(const PblVector3& vA, PblVector3 vB, PblVector3 vC, Visitor& rVisitor)
{
    const PblVector3 vN = CrossProduct(vB - vA, vC - vA);
    if (vN.y < 0.0f)
    {
        const PblVector3 vT = vB;
        vB = vC;
        vC = vT;
    }
    rVisitor.Triangle(vA, vB, vC, true);
}

void WalkTerrain(const PblVector3& vMin, const PblVector3& vMax, Visitor& rVisitor)
{
    if (!RedTerrain::_bEnable)
    {
        return;
    }
    const int iLast = RedTerrain::_iPointsPerDimension - 2;
    const float fPerMeter = RedTerrain::_fPointsPerMeter;
    int iX0 = (int)floorf((vMin.x + RedTerrain::_fTerrainCenterX) * fPerMeter);
    int iX1 = (int)floorf((vMax.x + RedTerrain::_fTerrainCenterX) * fPerMeter);
    int iZ0 = (int)floorf((vMin.z + RedTerrain::_fTerrainCenterZ) * fPerMeter);
    int iZ1 = (int)floorf((vMax.z + RedTerrain::_fTerrainCenterZ) * fPerMeter);
    iX0 = std::max(iX0, 0);
    iZ0 = std::max(iZ0, 0);
    iX1 = std::min(iX1, iLast);
    iZ1 = std::min(iZ1, iLast);
    for (int iZ = iZ0; iZ <= iZ1; ++iZ)
    {
        for (int iX = iX0; iX <= iX1; ++iX)
        {
            const float fX0 = RedTerrain::_CalcWorldPosX(iX);
            const float fX1 = RedTerrain::_CalcWorldPosX(iX + 1);
            const float fZ0 = RedTerrain::_CalcWorldPosZ(iZ);
            const float fZ1 = RedTerrain::_CalcWorldPosZ(iZ + 1);
            const PblVector3 v00(fX0, RedTerrain::GetHeight(iX, iZ), fZ0);
            const PblVector3 v10(fX1, RedTerrain::GetHeight(iX + 1, iZ), fZ0);
            const PblVector3 v01(fX0, RedTerrain::GetHeight(iX, iZ + 1), fZ1);
            const PblVector3 v11(fX1, RedTerrain::GetHeight(iX + 1, iZ + 1), fZ1);
            const PblVector3 vCenter((fX0 + fX1) * 0.5f, (v00.y + v10.y + v01.y + v11.y) * 0.25f, (fZ0 + fZ1) * 0.5f);
            if (RedTerrain::PointInHole(vCenter))
            {
                continue;
            }
            if (iZ & 1)
            {
                EmitTerrainTriangle(v00, v10, v01, rVisitor);
                EmitTerrainTriangle(v11, v01, v10, rVisitor);
            }
            else
            {
                EmitTerrainTriangle(v00, v01, v11, rVisitor);
                EmitTerrainTriangle(v00, v11, v10, rVisitor);
            }
        }
    }
}

void WalkObjects(const PblVector3& vMin, const PblVector3& vMax, Visitor& rVisitor, CollisionDump::WalkStats& rStats)
{
    TreeGrid* pGrid = CollisionManager::GetTreeGrid();
    if (!pGrid)
    {
        LOG(LogCore, Error, "collision scan: no collision tree grid");
        return;
    }
    std::vector<const CollisionObject*> apObjects;
    CollectData data;
    data.mData[0] = COLL_STATIC;
    std::unordered_set<const void*> seen;
    data.pList = &apObjects;
    data.pSeen = &seen;
    pGrid->CallbackOnRect(vMin, vMax, CollectCallback, &data);
    rStats.uObjects = (unsigned int)apObjects.size();

    for (size_t i = 0; i < apObjects.size(); ++i)
    {
        const CollisionObject* pObject = apObjects[i];
        const CollisionModel* pModel = pObject->GetCollisionModel();
        if (!pModel)
        {
            continue;
        }
        const int iBodies = std::min(pModel->mNumBodies, 64);
        for (int iBody = 0; iBody < iBodies; ++iBody)
        {
            CollisionBody* pBody = pModel->mBody[iBody];
            if (!pBody)
            {
                continue;
            }
            const PblMatrix mWorld = pBody->GetWorldMatrix(pObject->GetMatrix(), pObject->GetPose());
            if (pBody->bIsMesh)
            {
                const CollisionMesh* pMesh = static_cast<CollisionBodyMesh*>(pBody)->mMesh;
                if (!pMesh || !pMesh->mRoot || !pMesh->mPoslList)
                {
                    ++rStats.uMalformedLeaves;
                    continue;
                }
                ++rStats.uMeshBodies;
                MeshWalk walk;
                walk.pMesh = pMesh;
                walk.pMatrix = &mWorld;
                walk.pVisitor = &rVisitor;
                walk.pStats = &rStats;
                walk.vMin = vMin;
                walk.vMax = vMax;
                WalkNode(pMesh->mRoot, 0, walk);
            }
            else
            {
                ++rStats.uPrimitiveBodies;
                rVisitor.Primitive(mWorld, static_cast<CollisionBodyPrimitive*>(pBody)->mPrimitive);
            }
        }
    }
}

template <class T>
class BigArray
{
public:
    BigArray() : mpData(0), mCount(0) {}
    ~BigArray()
    {
        if (mpData)
        {
            VirtualFree(mpData, 0, MEM_RELEASE);
        }
    }
    bool Alloc(size_t uCount, T fill)
    {
        mpData = static_cast<T*>(VirtualAlloc(0, uCount * sizeof(T), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!mpData)
        {
            return false;
        }
        mCount = uCount;
        for (size_t i = 0; i < uCount; ++i)
        {
            mpData[i] = fill;
        }
        return true;
    }
    T& operator[](size_t i) { return mpData[i]; }
    const T& operator[](size_t i) const { return mpData[i]; }

private:
    T* mpData;
    size_t mCount;
};

struct Tile
{
    unsigned int uTris;
    float fMaxSlope;
    float fRamp;
    unsigned int uLedges;
    float fMaxLedge;
    unsigned int uSteps;
    float fMaxStep;
    float fFlat;
    float fFlatHeight;
    unsigned int uNonBox;
    unsigned int uBox;
    float fBestRamp;
    PblVector3 vRampPos;
    float fRampSlope;
    float fRampDirX;
    float fRampDirZ;
    bool bLedge;
    PblVector3 vLedgePos;
    int iLedgeReach;
    PblVector3 vLedgeLow;
    bool bStep;
    PblVector3 vStepPos;
};

class Scanner : public Visitor
{
public:
    Scanner() : miUp(0), miDown(0) {}

    bool Setup(const PblVector3& vMin, const PblVector3& vMax);
    virtual void Triangle(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, bool bTerrain);
    virtual void Primitive(const PblMatrix& rMatrix, const CollisionPrimitive& rPrimitive);
    void Finish();
    bool Write(const char* pcPath, const char* pcMap) const;
    float GroundAt(float fX, float fZ) const;

    PblVector3 mvMin;
    PblVector3 mvMax;
    unsigned int miUp;
    unsigned int miDown;

private:
    int TileIndex(float fX, float fZ) const;
    void Rasterize(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, unsigned char ucSlope);
    void Block(float fMinX, float fMaxX, float fMinZ, float fMaxZ, float fMaxY);
    bool Flat(int iX, int iZ) const;
    void FinishTile(int iTile);
    void FinishFlat();

    int mTilesX;
    int mTilesZ;
    int mCellsX;
    int mCellsZ;
    std::vector<Tile> mTiles;
    BigArray<float> mTop;
    BigArray<unsigned char> mSlope;
    BigArray<float> mBlock;
};

bool Scanner::Setup(const PblVector3& vMin, const PblVector3& vMax)
{
    mvMin = vMin;
    mvMax = vMax;
    mTilesX = std::max(1, (int)ceilf((vMax.x - vMin.x) / kTileSize));
    mTilesZ = std::max(1, (int)ceilf((vMax.z - vMin.z) / kTileSize));
    mCellsX = mTilesX * (int)(kTileSize / kCellSize);
    mCellsZ = mTilesZ * (int)(kTileSize / kCellSize);
    if ((unsigned long long)mCellsX * (unsigned long long)mCellsZ > kMaxRasterCells)
    {
        LOG(LogCore, Error, "collision scan: the map needs %d x %d raster cells, over the %u cell cap", mCellsX,
            mCellsZ, kMaxRasterCells);
        return false;
    }
    Tile zero;
    memset(&zero, 0, sizeof(zero));
    mTiles.assign((size_t)mTilesX * (size_t)mTilesZ, zero);
    const size_t uCells = (size_t)mCellsX * (size_t)mCellsZ;
    if (!mTop.Alloc(uCells, -FLT_MAX) || !mSlope.Alloc(uCells, 255))
    {
        LOG(LogCore, Error, "collision scan: raster allocation failed");
        return false;
    }
    if (RedTerrain::_bEnable)
    {
        const size_t uTerrain = (size_t)(RedTerrain::_iPointsPerDimension - 1) * (size_t)(RedTerrain::_iPointsPerDimension - 1);
        if (!mBlock.Alloc(uTerrain, -FLT_MAX))
        {
            LOG(LogCore, Error, "collision scan: terrain block allocation failed");
            return false;
        }
    }
    return true;
}

int Scanner::TileIndex(float fX, float fZ) const
{
    const int iX = std::min(std::max((int)floorf((fX - mvMin.x) / kTileSize), 0), mTilesX - 1);
    const int iZ = std::min(std::max((int)floorf((fZ - mvMin.z) / kTileSize), 0), mTilesZ - 1);
    return iZ * mTilesX + iX;
}

void Scanner::Rasterize(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, unsigned char ucSlope)
{
    const float fMinX = std::min(vA.x, std::min(vB.x, vC.x));
    const float fMaxX = std::max(vA.x, std::max(vB.x, vC.x));
    const float fMinZ = std::min(vA.z, std::min(vB.z, vC.z));
    const float fMaxZ = std::max(vA.z, std::max(vB.z, vC.z));
    const int iX0 = std::max((int)floorf((fMinX - mvMin.x) / kCellSize - 0.5f), 0);
    const int iX1 = std::min((int)ceilf((fMaxX - mvMin.x) / kCellSize - 0.5f), mCellsX - 1);
    const int iZ0 = std::max((int)floorf((fMinZ - mvMin.z) / kCellSize - 0.5f), 0);
    const int iZ1 = std::min((int)ceilf((fMaxZ - mvMin.z) / kCellSize - 0.5f), mCellsZ - 1);
    const float fDet = (vB.z - vC.z) * (vA.x - vC.x) + (vC.x - vB.x) * (vA.z - vC.z);
    if (fabsf(fDet) < 1e-12f)
    {
        return;
    }
    for (int iZ = iZ0; iZ <= iZ1; ++iZ)
    {
        const float fZ = mvMin.z + ((float)iZ + 0.5f) * kCellSize;
        for (int iX = iX0; iX <= iX1; ++iX)
        {
            const float fX = mvMin.x + ((float)iX + 0.5f) * kCellSize;
            const float fL0 = ((vB.z - vC.z) * (fX - vC.x) + (vC.x - vB.x) * (fZ - vC.z)) / fDet;
            const float fL1 = ((vC.z - vA.z) * (fX - vC.x) + (vA.x - vC.x) * (fZ - vC.z)) / fDet;
            const float fL2 = 1.0f - fL0 - fL1;
            const float fEps = -1e-4f;
            if (fL0 < fEps || fL1 < fEps || fL2 < fEps)
            {
                continue;
            }
            const float fY = fL0 * vA.y + fL1 * vB.y + fL2 * vC.y;
            const size_t uCell = (size_t)iZ * (size_t)mCellsX + (size_t)iX;
            if (fY > mTop[uCell])
            {
                mTop[uCell] = fY;
                mSlope[uCell] = ucSlope;
            }
        }
    }
}

void Scanner::Block(float fMinX, float fMaxX, float fMinZ, float fMaxZ, float fMaxY)
{
    if (!RedTerrain::_bEnable)
    {
        return;
    }
    const int iLast = RedTerrain::_iPointsPerDimension - 2;
    const float fPerMeter = RedTerrain::_fPointsPerMeter;
    const int iX0 = std::max((int)floorf((fMinX + RedTerrain::_fTerrainCenterX) * fPerMeter), 0);
    const int iX1 = std::min((int)floorf((fMaxX + RedTerrain::_fTerrainCenterX) * fPerMeter), iLast);
    const int iZ0 = std::max((int)floorf((fMinZ + RedTerrain::_fTerrainCenterZ) * fPerMeter), 0);
    const int iZ1 = std::min((int)floorf((fMaxZ + RedTerrain::_fTerrainCenterZ) * fPerMeter), iLast);
    for (int iZ = iZ0; iZ <= iZ1; ++iZ)
    {
        for (int iX = iX0; iX <= iX1; ++iX)
        {
            float& rBlock = mBlock[(size_t)iZ * (size_t)(iLast + 1) + (size_t)iX];
            rBlock = std::max(rBlock, fMaxY);
        }
    }
}

void Scanner::Triangle(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, bool bTerrain)
{
    const PblVector3 vN = CrossProduct(vB - vA, vC - vA);
    const float fLen = sqrtf(vN.x * vN.x + vN.y * vN.y + vN.z * vN.z);
    if (!(fLen > 1e-9f))
    {
        return;
    }
    const float fArea = 0.5f * fLen;
    const float fNY = vN.y / fLen;
    Tile& rTile = mTiles[(size_t)TileIndex((vA.x + vB.x + vC.x) / 3.0f, (vA.z + vB.z + vC.z) / 3.0f)];
    ++rTile.uTris;
    const float fAbsSlope = acosf(std::min(1.0f, fabsf(fNY))) * kRadToDeg;
    rTile.fMaxSlope = std::max(rTile.fMaxSlope, fAbsSlope);
    if (!bTerrain && fNY > 0.95f)
    {
        ++miUp;
    }
    else if (!bTerrain && fNY < -0.95f)
    {
        ++miDown;
    }
    if (fNY > 0.0f)
    {
        const float fSlope = acosf(std::min(1.0f, fNY)) * kRadToDeg;
        if (fSlope >= kRampMinDeg && fSlope <= kRampMaxDeg)
        {
            rTile.fRamp += fArea;
            if (fArea > rTile.fBestRamp)
            {
                const float fHoriz = sqrtf(vN.x * vN.x + vN.z * vN.z);
                rTile.fBestRamp = fArea;
                rTile.vRampPos = (vA + vB + vC) * (1.0f / 3.0f);
                rTile.fRampSlope = fSlope;
                rTile.fRampDirX = fHoriz > 0.0f ? vN.x / fHoriz : 0.0f;
                rTile.fRampDirZ = fHoriz > 0.0f ? vN.z / fHoriz : 0.0f;
            }
        }
        if (fSlope <= kWalkableDeg)
        {
            Rasterize(vA, vB, vC, (unsigned char)(fSlope + 0.5f));
        }
    }
    if (!bTerrain)
    {
        Block(std::min(vA.x, std::min(vB.x, vC.x)), std::max(vA.x, std::max(vB.x, vC.x)),
              std::min(vA.z, std::min(vB.z, vC.z)), std::max(vA.z, std::max(vB.z, vC.z)),
              std::max(vA.y, std::max(vB.y, vC.y)));
    }
}

void Scanner::Primitive(const PblMatrix& rMatrix, const CollisionPrimitive& rPrimitive)
{
    const PblVector3& vPos = rMatrix.GetTranslation();
    Tile& rTile = mTiles[(size_t)TileIndex(vPos.x, vPos.z)];
    if (rPrimitive.mType == CollisionPrimitive::BOX)
    {
        ++rTile.uBox;
    }
    else
    {
        ++rTile.uNonBox;
    }
    const PblBox box = rPrimitive.GetWorldspaceAABB(rMatrix);
    Block(box.GetMin().x, box.GetMax().x, box.GetMin().z, box.GetMax().z, box.GetMax().y);
}

float Scanner::GroundAt(float fX, float fZ) const
{
    const int iX = (int)floorf((fX - mvMin.x) / kCellSize);
    const int iZ = (int)floorf((fZ - mvMin.z) / kCellSize);
    if (iX < 0 || iZ < 0 || iX >= mCellsX || iZ >= mCellsZ)
    {
        return -FLT_MAX;
    }
    return mTop[(size_t)iZ * (size_t)mCellsX + (size_t)iX];
}

bool Scanner::Flat(int iX, int iZ) const
{
    if (iX < 0 || iZ < 0 || iX >= mCellsX || iZ >= mCellsZ)
    {
        return false;
    }
    const size_t uCell = (size_t)iZ * (size_t)mCellsX + (size_t)iX;
    return mSlope[uCell] != 255 && (float)mSlope[uCell] < kFlatDeg;
}

void Scanner::FinishTile(int iTile)
{
    Tile& rTile = mTiles[(size_t)iTile];
    const int iPer = (int)(kTileSize / kCellSize);
    const int iCX = (iTile % mTilesX) * iPer;
    const int iCZ = (iTile / mTilesX) * iPer;
    std::vector<unsigned char> acLedge((size_t)iPer * (size_t)iPer, 0);
    std::vector<unsigned char> acStep((size_t)iPer * (size_t)iPer, 0);
    for (int iZ = 0; iZ < iPer; ++iZ)
    {
        for (int iX = 0; iX < iPer; ++iX)
        {
            const int iGX = iCX + iX;
            const int iGZ = iCZ + iZ;
            if (!Flat(iGX, iGZ))
            {
                continue;
            }
            const float fH = mTop[(size_t)iGZ * (size_t)mCellsX + (size_t)iGX];
            const size_t uLocal = (size_t)iZ * (size_t)iPer + (size_t)iX;
            static const int aiDX[4] = { 1, -1, 0, 0 };
            static const int aiDZ[4] = { 0, 0, 1, -1 };
            float fBestDrop = 0.0f;
            int iBestReach = 0;
            PblVector3 vBestLow(0.0f, 0.0f, 0.0f);
            for (int iDir = 0; iDir < 4; ++iDir)
            {
                for (int iK = 1; iK <= kLedgeReach; ++iK)
                {
                    const int iNX = iGX + aiDX[iDir] * iK;
                    const int iNZ = iGZ + aiDZ[iDir] * iK;
                    if (iNX < 0 || iNZ < 0 || iNX >= mCellsX || iNZ >= mCellsZ)
                    {
                        break;
                    }
                    const float fN = mTop[(size_t)iNZ * (size_t)mCellsX + (size_t)iNX];
                    if (fN == -FLT_MAX)
                    {
                        continue;
                    }
                    if (fH - fN >= kLedgeDrop)
                    {
                        if (fH - fN > fBestDrop)
                        {
                            fBestDrop = fH - fN;
                            iBestReach = iK;
                            vBestLow = PblVector3(mvMin.x + ((float)iNX + 0.5f) * kCellSize, fN,
                                                  mvMin.z + ((float)iNZ + 0.5f) * kCellSize);
                        }
                        break;
                    }
                }
                const int iNX = iGX + aiDX[iDir];
                const int iNZ = iGZ + aiDZ[iDir];
                if (Flat(iNX, iNZ))
                {
                    const float fD = fabsf(fH - mTop[(size_t)iNZ * (size_t)mCellsX + (size_t)iNX]);
                    if (fD >= kStepMin && fD <= kStepMax)
                    {
                        acStep[uLocal] = 1;
                        rTile.fMaxStep = std::max(rTile.fMaxStep, fD);
                        if (!rTile.bStep)
                        {
                            rTile.bStep = true;
                            rTile.vStepPos = PblVector3(mvMin.x + ((float)iGX + 0.5f) * kCellSize, fH,
                                                        mvMin.z + ((float)iGZ + 0.5f) * kCellSize);
                        }
                    }
                }
            }
            if (fBestDrop > 0.0f)
            {
                acLedge[uLocal] = 1;
                rTile.fMaxLedge = std::max(rTile.fMaxLedge, fBestDrop);
                if (!rTile.bLedge || iBestReach < rTile.iLedgeReach)
                {
                    rTile.bLedge = true;
                    rTile.iLedgeReach = iBestReach;
                    rTile.vLedgeLow = vBestLow;
                    rTile.vLedgePos = PblVector3(mvMin.x + ((float)iGX + 0.5f) * kCellSize, fH,
                                                 mvMin.z + ((float)iGZ + 0.5f) * kCellSize);
                }
            }
        }
    }
    for (int iPass = 0; iPass < 2; ++iPass)
    {
        std::vector<unsigned char>& rMask = iPass == 0 ? acLedge : acStep;
        unsigned int uComponents = 0;
        std::vector<int> aiStack;
        for (int iStart = 0; iStart < iPer * iPer; ++iStart)
        {
            if (rMask[(size_t)iStart] != 1)
            {
                continue;
            }
            ++uComponents;
            rMask[(size_t)iStart] = 2;
            aiStack.push_back(iStart);
            while (!aiStack.empty())
            {
                const int iCur = aiStack.back();
                aiStack.pop_back();
                const int iX = iCur % iPer;
                const int iZ = iCur / iPer;
                for (int iDZ = -1; iDZ <= 1; ++iDZ)
                {
                    for (int iDX = -1; iDX <= 1; ++iDX)
                    {
                        const int iNX = iX + iDX;
                        const int iNZ = iZ + iDZ;
                        if (iNX < 0 || iNZ < 0 || iNX >= iPer || iNZ >= iPer)
                        {
                            continue;
                        }
                        const size_t uN = (size_t)iNZ * (size_t)iPer + (size_t)iNX;
                        if (rMask[uN] == 1)
                        {
                            rMask[uN] = 2;
                            aiStack.push_back((int)uN);
                        }
                    }
                }
            }
        }
        if (iPass == 0)
        {
            rTile.uLedges = uComponents;
        }
        else
        {
            rTile.uSteps = uComponents;
        }
    }
}

void Scanner::FinishFlat()
{
    if (!RedTerrain::_bEnable)
    {
        return;
    }
    const int iCells = RedTerrain::_iPointsPerDimension - 1;
    const float fCellArea = RedTerrain::_fMetersPerPoint * RedTerrain::_fMetersPerPoint;
    std::vector<float> afMin(mTiles.size(), FLT_MAX);
    for (int iZ = 0; iZ < iCells; ++iZ)
    {
        for (int iX = 0; iX < iCells; ++iX)
        {
            const float fCX = (RedTerrain::_CalcWorldPosX(iX) + RedTerrain::_CalcWorldPosX(iX + 1)) * 0.5f;
            const float fCZ = (RedTerrain::_CalcWorldPosZ(iZ) + RedTerrain::_CalcWorldPosZ(iZ + 1)) * 0.5f;
            if (fCX < mvMin.x || fCX > mvMax.x || fCZ < mvMin.z || fCZ > mvMax.z)
            {
                continue;
            }
            float& rMin = afMin[(size_t)TileIndex(fCX, fCZ)];
            rMin = std::min(rMin, std::min(std::min(RedTerrain::GetHeight(iX, iZ), RedTerrain::GetHeight(iX + 1, iZ)),
                                           std::min(RedTerrain::GetHeight(iX, iZ + 1),
                                                    RedTerrain::GetHeight(iX + 1, iZ + 1))));
        }
    }
    for (int iZ = 0; iZ < iCells; ++iZ)
    {
        for (int iX = 0; iX < iCells; ++iX)
        {
            const float fCX = (RedTerrain::_CalcWorldPosX(iX) + RedTerrain::_CalcWorldPosX(iX + 1)) * 0.5f;
            const float fCZ = (RedTerrain::_CalcWorldPosZ(iZ) + RedTerrain::_CalcWorldPosZ(iZ + 1)) * 0.5f;
            if (fCX < mvMin.x || fCX > mvMax.x || fCZ < mvMin.z || fCZ > mvMax.z)
            {
                continue;
            }
            const int iTile = TileIndex(fCX, fCZ);
            const float fMin = afMin[(size_t)iTile];
            if (RedTerrain::GetHeight(iX, iZ) != fMin || RedTerrain::GetHeight(iX + 1, iZ) != fMin ||
                RedTerrain::GetHeight(iX, iZ + 1) != fMin || RedTerrain::GetHeight(iX + 1, iZ + 1) != fMin)
            {
                continue;
            }
            if (mBlock[(size_t)iZ * (size_t)iCells + (size_t)iX] > fMin + kBlockEpsilon)
            {
                continue;
            }
            if (RedTerrain::PointInHole(PblVector3(fCX, fMin, fCZ)))
            {
                continue;
            }
            mTiles[(size_t)iTile].fFlat += fCellArea;
            mTiles[(size_t)iTile].fFlatHeight = fMin;
        }
    }
}

void Scanner::Finish()
{
    for (int i = 0; i < (int)mTiles.size(); ++i)
    {
        if (mTiles[(size_t)i].uTris || mTiles[(size_t)i].uBox || mTiles[(size_t)i].uNonBox)
        {
            FinishTile(i);
        }
    }
    FinishFlat();
}

bool Scanner::Write(const char* pcPath, const char* pcMap) const
{
    FILE* pFile = fopen(pcPath, "wb");
    if (!pFile)
    {
        return false;
    }
    fprintf(pFile, "map,x0,z0,x1,z1,tri_count,max_slope_deg,ramp_area_m2_10_to_40_deg,ledge_count_drop_ge_1m,"
                   "max_ledge_drop_m,step_count_0p2_to_0p6m,max_step_m,flat_area_m2_zero_variance,"
                   "nonbox_primitive_count,box_primitive_count\n");
    for (int i = 0; i < (int)mTiles.size(); ++i)
    {
        const Tile& rTile = mTiles[(size_t)i];
        if (!rTile.uTris && !rTile.uBox && !rTile.uNonBox)
        {
            continue;
        }
        const float fX0 = mvMin.x + (float)(i % mTilesX) * kTileSize;
        const float fZ0 = mvMin.z + (float)(i / mTilesX) * kTileSize;
        fprintf(pFile, "%s,%.9g,%.9g,%.9g,%.9g,%u,%.4f,%.4f,%u,%.4f,%u,%.4f,%.4f,%u,%u\n", pcMap, fX0, fZ0,
                fX0 + kTileSize, fZ0 + kTileSize, rTile.uTris, rTile.fMaxSlope, rTile.fRamp, rTile.uLedges,
                rTile.fMaxLedge, rTile.uSteps, rTile.fMaxStep, rTile.fFlat, rTile.uNonBox, rTile.uBox);
        if (rTile.fFlat >= 900.0f)
        {
            LOG(LogCore, Inform, "scan flat tile %.9g %.9g height %.9g area %.4f", fX0, fZ0, rTile.fFlatHeight,
                rTile.fFlat);
        }
        if (rTile.fRamp >= 4.0f || rTile.bLedge || rTile.bStep)
        {
            const float fStartX = rTile.vRampPos.x + rTile.fRampDirX * kStartBack;
            const float fStartZ = rTile.vRampPos.z + rTile.fRampDirZ * kStartBack;
            const float fYaw = atan2f(-rTile.fRampDirX, -rTile.fRampDirZ);
            LOG(LogCore, Inform,
                "scan tile %.9g %.9g ramp=(%.4f %.4f %.4f %.4f deg %.3f dir %.4f %.4f) ledge=(%d: %.4f %.4f %.4f reach "
                "%d low %.4f %.4f %.4f) step=(%d: %.4f %.4f %.4f) start=(%.4f %.4f %.4f yaw %.6f)",
                fX0, fZ0, rTile.fBestRamp, rTile.vRampPos.x, rTile.vRampPos.y, rTile.vRampPos.z, rTile.fRampSlope,
                rTile.fRampDirX, rTile.fRampDirZ, rTile.bLedge ? 1 : 0, rTile.vLedgePos.x, rTile.vLedgePos.y,
                rTile.vLedgePos.z, rTile.iLedgeReach, rTile.vLedgeLow.x, rTile.vLedgeLow.y, rTile.vLedgeLow.z, rTile.bStep ? 1 : 0, rTile.vStepPos.x, rTile.vStepPos.y,
                rTile.vStepPos.z, fStartX, GroundAt(fStartX, fStartZ), fStartZ, fYaw);
        }
    }
    fclose(pFile);
    return true;
}

struct DumpTri
{
    PblVector3 vA;
    PblVector3 vB;
    PblVector3 vC;
    int iSource;
};

struct DumpBad
{
    unsigned int uName;
    int iType;
    PblVector3 vPos;
};

class Exporter : public Visitor
{
public:
    Exporter(float fX0, float fZ0, float fX1, float fZ1) : mfX0(fX0), mfZ0(fZ0), mfX1(fX1), mfZ1(fZ1) {}

    virtual void Triangle(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, bool bTerrain)
    {
        if (!Overlap(std::min(vA.x, std::min(vB.x, vC.x)), std::max(vA.x, std::max(vB.x, vC.x)),
                     std::min(vA.z, std::min(vB.z, vC.z)), std::max(vA.z, std::max(vB.z, vC.z))))
        {
            return;
        }
        Add(vA, vB, vC, bTerrain ? 0 : 1);
    }

    virtual void Primitive(const PblMatrix& rMatrix, const CollisionPrimitive& rPrimitive)
    {
        const PblBox box = rPrimitive.GetWorldspaceAABB(rMatrix);
        if (!Overlap(box.GetMin().x, box.GetMax().x, box.GetMin().z, box.GetMax().z))
        {
            return;
        }
        if (rPrimitive.mType != CollisionPrimitive::BOX)
        {
            DumpBad bad;
            bad.uName = rPrimitive.mName;
            bad.iType = (int)rPrimitive.mType;
            bad.vPos = rMatrix.GetTranslation();
            mBad.push_back(bad);
            return;
        }
        const PblVector3 vC = rMatrix.GetTranslation();
        const PblVector3 vX = rMatrix.ApplyRotation(PblVector3(rPrimitive.mWidth, 0.0f, 0.0f));
        const PblVector3 vY = rMatrix.ApplyRotation(PblVector3(0.0f, rPrimitive.mHeight, 0.0f));
        const PblVector3 vZ = rMatrix.ApplyRotation(PblVector3(0.0f, 0.0f, rPrimitive.mDepth));
        PblVector3 avCorner[8];
        for (int i = 0; i < 8; ++i)
        {
            avCorner[i] = vC + vX * ((i & 4) ? -1.0f : 1.0f) + vY * ((i & 2) ? -1.0f : 1.0f) +
                          vZ * ((i & 1) ? -1.0f : 1.0f);
        }
        static const int aaiFace[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 },
                                           { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };
        for (int iFace = 0; iFace < 6; ++iFace)
        {
            const PblVector3& vP0 = avCorner[aaiFace[iFace][0]];
            const PblVector3& vP1 = avCorner[aaiFace[iFace][1]];
            const PblVector3& vP2 = avCorner[aaiFace[iFace][2]];
            const PblVector3& vP3 = avCorner[aaiFace[iFace][3]];
            const PblVector3 vFaceCenter = (vP0 + vP1 + vP2 + vP3) * 0.25f;
            const PblVector3 vN = CrossProduct(vP1 - vP0, vP2 - vP0);
            const PblVector3 vOut = vFaceCenter - vC;
            if (vN.x * vOut.x + vN.y * vOut.y + vN.z * vOut.z >= 0.0f)
            {
                Add(vP0, vP1, vP2, 2);
                Add(vP0, vP2, vP3, 2);
            }
            else
            {
                Add(vP0, vP2, vP1, 2);
                Add(vP0, vP3, vP2, 2);
            }
        }
    }

    bool Write(const char* pcPath, const char* pcMap) const
    {
        FILE* pFile = fopen(pcPath, "wb");
        if (!pFile)
        {
            return false;
        }
        fprintf(pFile, "#dump,%s,%.9g,%.9g,%.9g,%.9g,%u\n", pcMap, mfX0, mfZ0, mfX1, mfZ1, (unsigned int)mTris.size());
        fprintf(pFile, "ax,ay,az,bx,by,bz,cx,cy,cz,source\n");
        static const char* const apcSource[3] = { "terrain", "mesh", "box" };
        for (size_t i = 0; i < mTris.size(); ++i)
        {
            const DumpTri& rTri = mTris[i];
            fprintf(pFile, "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%s\n", rTri.vA.x, rTri.vA.y, rTri.vA.z,
                    rTri.vB.x, rTri.vB.y, rTri.vB.z, rTri.vC.x, rTri.vC.y, rTri.vC.z, apcSource[rTri.iSource]);
        }
        return fclose(pFile) == 0;
    }

    std::vector<DumpTri> mTris;
    std::vector<DumpBad> mBad;
    float mfX0;
    float mfZ0;
    float mfX1;
    float mfZ1;

private:
    bool Overlap(float fMinX, float fMaxX, float fMinZ, float fMaxZ) const
    {
        return fMaxX > mfX0 && fMinX < mfX1 && fMaxZ > mfZ0 && fMinZ < mfZ1;
    }

    void Add(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, int iSource)
    {
        DumpTri tri;
        tri.vA = vA;
        tri.vB = vB;
        tri.vC = vC;
        tri.iSource = iSource;
        mTris.push_back(tri);
    }
};

}

namespace CollisionDump
{

void Walk(const PblVector3& vMin, const PblVector3& vMax, Visitor& rVisitor, WalkStats& rStats)
{
    memset(&rStats, 0, sizeof(rStats));
    WalkTerrain(vMin, vMax, rVisitor);
    WalkObjects(vMin, vMax, rVisitor, rStats);
}

void RunDump()
{
    const PblVector3 vMin(gDumpRect[0], -1.0e5f, gDumpRect[1]);
    const PblVector3 vMax(gDumpRect[2], 1.0e5f, gDumpRect[3]);
    Exporter* pExporter = new Exporter(gDumpRect[0], gDumpRect[1], gDumpRect[2], gDumpRect[3]);
    WalkStats stats;
    Walk(vMin, vMax, *pExporter, stats);
    if (!pExporter->mBad.empty())
    {
        for (size_t i = 0; i < pExporter->mBad.size(); ++i)
        {
            const DumpBad& rBad = pExporter->mBad[i];
            LOG(LogCore, Error, "collision dump: primitive 0x%08x of type %d at %.4f %.4f %.4f is not a box", rBad.uName,
                rBad.iType, rBad.vPos.x, rBad.vPos.y, rBad.vPos.z);
        }
        LOG(LogCore, Error, "collision dump: %u non-box primitives in the rectangle, nothing written",
            (unsigned int)pExporter->mBad.size());
        _exit(3);
    }
    if (stats.uMalformedLeaves)
    {
        LOG(LogCore, Error, "collision dump: %u malformed mesh leaves, nothing written", stats.uMalformedLeaves);
        _exit(3);
    }
    if (!pExporter->Write(gDumpPath, GameLoop::GetNextMission()))
    {
        LOG(LogCore, Error, "collision dump: cannot write %s", gDumpPath);
        _exit(3);
    }
    LOG(LogCore, Inform, "collision dump: objects=%u mesh_bodies=%u primitive_bodies=%u triangles=%u", stats.uObjects,
        stats.uMeshBodies, stats.uPrimitiveBodies, (unsigned int)pExporter->mTris.size());
    delete pExporter;
}

bool OnTurn()
{
    if (sbDone || (!gScanPath[0] && !gDumpPath[0]))
    {
        return false;
    }
    sbDone = true;

    if (gDumpPath[0])
    {
        RunDump();
        if (!gScanPath[0])
        {
            return true;
        }
    }

    PblVector3 vMin;
    PblVector3 vMax;
    if (RedTerrain::_bEnable)
    {
        const PblBox box = RedTerrain::GetBoundingBox();
        vMin = box.GetMin();
        vMax = box.GetMax();
    }
    else
    {
        LOG(LogCore, Error, "collision scan: the map has no terrain");
        return true;
    }
    vMin.y = -1.0e5f;
    vMax.y = 1.0e5f;

    Scanner* pScanner = new Scanner();
    if (!pScanner->Setup(vMin, vMax))
    {
        delete pScanner;
        return true;
    }
    WalkStats stats;
    Walk(vMin, vMax, *pScanner, stats);
    pScanner->Finish();
    LOG(LogCore, Inform,
        "collision scan: objects=%u mesh_bodies=%u primitive_bodies=%u leaves=%u malformed_leaves=%u "
        "object_tris_up=%u object_tris_down=%u terrain_points=%d meters_per_point=%.4f",
        stats.uObjects, stats.uMeshBodies, stats.uPrimitiveBodies, stats.uLeaves, stats.uMalformedLeaves,
        pScanner->miUp, pScanner->miDown, RedTerrain::_iPointsPerDimension, RedTerrain::_fMetersPerPoint);
    if (!pScanner->Write(gScanPath, GameLoop::GetNextMission()))
    {
        LOG(LogCore, Error, "collision scan: cannot write %s", gScanPath);
    }
    delete pScanner;
    return true;
}

}
