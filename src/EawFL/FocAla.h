#pragma once

#include "EawFL/FocAlo.h"

#include <stddef.h>

namespace FocAla
{
struct Track
{
    FocAlo::Text kName;
    unsigned int uIndex;
    float afOffset[3];
    float afScale[3];
    const unsigned char* pTrans;
    unsigned int uTransStride;
    int iTransAt;
    const unsigned char* pRot;
    unsigned int uRotStride;
    int iRotAt;
    bool bDefRot;
    short asDefRot[4];
    const unsigned char* pVis;
    unsigned int uVisBytes;
};

struct Anim
{
    void* pFile;
    size_t uSize;
    unsigned int uFrames;
    float fFps;
    float fDuration;
    Track* pTracks;
    unsigned int uTracks;
};

bool Key(const char* pcModel, const char* pcKind, unsigned int uNumber, char* acKey, size_t uSize);
bool Load(const char* pcKey, Anim* pAnim);
bool Parse(void* pFile, size_t uSize, const char* pcName, Anim* pAnim);
void Free(Anim* pAnim);
unsigned int Bind(const Anim& kAnim, const FocAlo::Model& kModel, int* aiBones);
}
