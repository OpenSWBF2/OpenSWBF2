#pragma once

namespace pcRedTextureChunk
{

enum
{
    MAX_FORMATS = 10,
    MAX_NAME = 256,
    TYPE_TEXTURE = 1,
    TYPE_CUBEMAP = 2,
    TYPE_VOLUME = 3
};

const unsigned int FORMAT_UNKNOWN = 0;
const unsigned int FORMAT_R8G8B8 = 20;
const unsigned int FORMAT_A8R8G8B8 = 21;
const unsigned int FORMAT_X8R8G8B8 = 22;
const unsigned int FORMAT_R5G6B5 = 23;
const unsigned int FORMAT_X1R5G5B5 = 24;
const unsigned int FORMAT_A1R5G5B5 = 25;
const unsigned int FORMAT_A4R4G4B4 = 26;
const unsigned int FORMAT_R3G3B2 = 27;
const unsigned int FORMAT_A8 = 28;
const unsigned int FORMAT_A8R3G3B2 = 29;
const unsigned int FORMAT_X4R4G4B4 = 30;
const unsigned int FORMAT_A2B10G10R10 = 31;
const unsigned int FORMAT_A8B8G8R8 = 32;
const unsigned int FORMAT_X8B8G8R8 = 33;
const unsigned int FORMAT_G16R16 = 34;
const unsigned int FORMAT_A2R10G10B10 = 35;
const unsigned int FORMAT_A16B16G16R16 = 36;
const unsigned int FORMAT_L8 = 50;
const unsigned int FORMAT_A8L8 = 51;
const unsigned int FORMAT_A4L4 = 52;
const unsigned int FORMAT_V8U8 = 60;
const unsigned int FORMAT_L16 = 81;
const unsigned int FORMAT_DXT1 = 0x31545844u;
const unsigned int FORMAT_DXT2 = 0x32545844u;
const unsigned int FORMAT_DXT3 = 0x33545844u;
const unsigned int FORMAT_DXT4 = 0x34545844u;
const unsigned int FORMAT_DXT5 = 0x35545844u;

struct InfoT
{
    unsigned int uiFormat;
    unsigned int uiType;
    unsigned int uiWidth;
    unsigned int uiHeight;
    unsigned int uiDepth;
    unsigned int uiNumMipMaps;
};

struct LockT
{
    void* pBits;
    int iRowPitch;
    int iSlicePitch;
};

struct FuncsT
{
    bool (*pfnRead)(void* pUser, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes);
    void (*pfnName)(void* pUser, const char* pcName);
    unsigned int (*pfnChooseFormat)(void* pUser, const unsigned int* auiFormats, int iNumFormats);
    bool (*pfnCreate)(void* pUser, const InfoT& rInfo);
    bool (*pfnLock)(void* pUser, unsigned int uiFace, unsigned int uiLevel, LockT& rLock);
    void (*pfnUnlock)(void* pUser, unsigned int uiFace, unsigned int uiLevel);
    void (*pfnRelease)(void* pUser);
    void* pUser;
    unsigned int uiSkipLimit;
};

struct ResultT
{
    bool bCreated;
    InfoT info;
    unsigned int uiSizeInBytes;
};

bool IsCompressedFormat(unsigned int uiFormat);

int BytesFromFormat(unsigned int uiFormat);

bool ToArgb(unsigned int uiFormat, const unsigned char* pucSrc, unsigned int uiSrcPitch, unsigned char* pucDst,
            unsigned int uiDstPitch, unsigned int uiWidth, unsigned int uiHeight);

bool Read(unsigned int uiSize, const FuncsT& rFuncs, ResultT& rResult, const char*& rpcRefusal);

bool LocalizedName(const char* pcName, const char* pcPrefix, const char* pcLanguage, char* pcOut, unsigned int uiOut);

}
