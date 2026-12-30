#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "GalacticCursor.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocDds.h"
#include "RedEngineFL/Graphics/PC/pcRedTextureChunk.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Util/RedLog.h"

extern bool g_bNoRender;

namespace
{

const unsigned int kMaxFrames = 100;
const unsigned int kMaxEdge = 256;
const float kTickSeconds = 0.016f;
const char* const kNormal = "POINTER_NORMAL";
const char* const kDefaultTexture = "DEFAULTPOINTER_00.TGA";
const unsigned int kDefaultDelay = 5;

struct Pointer
{
    const char* pcName;
    const char* pcTexture;
    unsigned int uHotX;
    unsigned int uHotY;
    unsigned int uDelay;
};

unsigned int suFrames;
float sfPeriod;
float sfClock;
char sacPointer[64];
bool sbLoaded;

unsigned int Field(FocDatabase::Object uPointer, const char* pcTag, unsigned int uDefault)
{
    if (!FocDatabase::Has(uPointer, pcTag))
    {
        return uDefault;
    }
    const float f = FocDatabase::GetFloat(uPointer, pcTag, (float)uDefault);
    return f >= 0.0f && f < 65536.0f ? (unsigned int)f : uDefault;
}

bool FrameName(const char* pcBase, unsigned int uFrame, char* acOut, size_t uSize)
{
    const int iLen = _snprintf(acOut, uSize, "Data\\Art\\Textures\\%s", pcBase);
    if (iLen < 0 || (size_t)iLen >= uSize)
    {
        return false;
    }
    char* const pcSlot = strstr(acOut + strlen("Data\\Art\\Textures\\"), "00");
    if (!pcSlot)
    {
        return uFrame == 0;
    }
    pcSlot[0] = (char)('0' + uFrame / 10);
    pcSlot[1] = (char)('0' + uFrame % 10);
    return true;
}

unsigned int CountFrames(const char* pcBase)
{
    unsigned int uFrames = 0;
    char acName[MAX_PATH];
    char acKey[MAX_PATH];
    while (uFrames < kMaxFrames && FrameName(pcBase, uFrames, acName, sizeof(acName)) &&
           FocDds::Resolve(acName, acKey, sizeof(acKey)))
    {
        ++uFrames;
    }
    return uFrames;
}

bool DecodeFrame(const char* pcBase, unsigned int uFrame, unsigned int* puiOut, unsigned int* puW, unsigned int* puH)
{
    char acName[MAX_PATH];
    char acKey[MAX_PATH];
    FocDds::Image kImage;
    if (!FrameName(pcBase, uFrame, acName, sizeof(acName)) || !FocDds::Load(acName, &kImage, acKey, sizeof(acKey)))
    {
        return false;
    }
    const FocDds::Level& kLevel = FocDds::At(kImage, 0, 0);
    bool bOk = kImage.uFaces == 1 && kLevel.pData && kLevel.uWidth && kLevel.uHeight && kLevel.uWidth <= kMaxEdge &&
               kLevel.uHeight <= kMaxEdge && (!*puW || (kLevel.uWidth == *puW && kLevel.uHeight == *puH));
    if (bOk && puiOut)
    {
        bOk = pcRedTextureChunk::ToArgb(kImage.uFormat, kLevel.pData, kLevel.uPitch, (unsigned char*)puiOut,
                                        kLevel.uWidth * 4, kLevel.uWidth, kLevel.uHeight);
    }
    if (bOk)
    {
        *puW = kLevel.uWidth;
        *puH = kLevel.uHeight;
    }
    else
    {
        LOG(LogEaw, Warning, "galactic cursor: frame %s is not a single %ux%u image the cursor can use", acName,
            *puW, *puH);
    }
    FocDds::Free(&kImage);
    return bOk;
}

unsigned int Build(const Pointer& kPointer)
{
    unsigned int uFrames = CountFrames(kPointer.pcTexture);
    unsigned int uW = 0;
    unsigned int uH = 0;
    if (!uFrames || !DecodeFrame(kPointer.pcTexture, 0, 0, &uW, &uH))
    {
        return 0;
    }
    unsigned int* const puiPixels = (unsigned int*)EawAlloc((size_t)uFrames * uW * uH * 4);
    if (!puiPixels)
    {
        LOG(LogEaw, Error, "galactic cursor: out of memory for %u frames of %ux%u", uFrames, uW, uH);
        return 0;
    }
    unsigned int uDecoded = 0;
    while (uDecoded < uFrames && DecodeFrame(kPointer.pcTexture, uDecoded, puiPixels + (size_t)uDecoded * uW * uH,
                                             &uW, &uH))
    {
        ++uDecoded;
    }
    const unsigned int uMade =
        uDecoded ? HwCursor::SetFrames(puiPixels, uW, uH, uDecoded, kPointer.uHotX, kPointer.uHotY) : 0;
    EawFree(puiPixels);
    if (uMade)
    {
        LOG(LogEaw, Inform, "cursor %s frames %u size %ux%u hot %u %u delay %u texture %s", kPointer.pcName, uMade, uW,
            uH, kPointer.uHotX, kPointer.uHotY, kPointer.uDelay, kPointer.pcTexture);
    }
    return uMade;
}

}

namespace
{

bool Use(const char* pcName)
{
    suFrames = 0;
    sfClock = 0.0f;
    strncpy(sacPointer, pcName, sizeof(sacPointer) - 1);
    sacPointer[sizeof(sacPointer) - 1] = 0;
    if (g_bNoRender)
    {
        LOG(LogEaw, Inform, "cursor %s skipped (norender)", pcName);
        return true;
    }
    Pointer kPointer = { pcName, kDefaultTexture, 0, 0, kDefaultDelay };
    const FocDatabase::Object uPointer = FocDatabase::Find(FocDatabase::MousePointers, pcName);
    const char* const pcTexture = uPointer != FocDatabase::kNone ? FocDatabase::Get(uPointer, "Base_Texture") : 0;
    if (pcTexture && pcTexture[0])
    {
        kPointer.pcTexture = pcTexture;
        kPointer.uHotX = Field(uPointer, "Hot_X", 0);
        kPointer.uHotY = Field(uPointer, "Hot_Y", 0);
        kPointer.uDelay = Field(uPointer, "Anim_Frame_Delay", kDefaultDelay);
        suFrames = Build(kPointer);
        if (!suFrames)
        {
            LOG(LogEaw, Warning, "galactic cursor: %s art did not load, using %s", pcName, kDefaultTexture);
        }
    }
    else
    {
        LOG(LogEaw, Warning, "galactic cursor: MousePointers has no %s, using %s", pcName, kDefaultTexture);
    }
    if (!suFrames)
    {
        const Pointer kDefault = { "DEFAULTPOINTER_00", kDefaultTexture, 0, 0, kDefaultDelay };
        kPointer = kDefault;
        suFrames = Build(kPointer);
    }
    if (!suFrames)
    {
        LOG(LogEaw, Error, "galactic cursor: no pointer art loaded, the system arrow stays");
        return false;
    }
    sfPeriod = (float)(kPointer.uDelay + 1) * kTickSeconds;
    return true;
}

}

bool GalacticCursor::Load()
{
    sbLoaded = true;
    return Use(kNormal);
}

void GalacticCursor::Set(const char* pcName)
{
    const char* const pcWanted = pcName && pcName[0] ? pcName : kNormal;
    if (sbLoaded && _stricmp(pcWanted, sacPointer) != 0)
    {
        Use(pcWanted);
    }
}

void GalacticCursor::Update(float fSeconds)
{
    if (suFrames < 2 || !(fSeconds > 0.0f))
    {
        return;
    }
    sfClock = fmodf(sfClock + fSeconds, sfPeriod * (float)suFrames);
    HwCursor::ShowFrame((unsigned int)floorf(sfClock / sfPeriod) % suFrames);
}

void GalacticCursor::Release()
{
    sbLoaded = false;
    sacPointer[0] = 0;
    HwCursor::ClearFrames();
    suFrames = 0;
}
