#include "pcRedTextureChunk.h"

#include <string.h>

#include "PebbleFL/Common/PblChunk.h"

namespace pcRedTextureChunk
{

namespace
{

enum
{
    MAX_FACES = 6
};

const unsigned int MAX_CHUNK_BYTES = 0x7FFFFFFFu;
const unsigned int NO_LEVEL = 0xFFFFFFFFu;

struct ChunkT
{
    unsigned int uiId;
    unsigned int uiData;
    unsigned int uiNext;
    unsigned int uiEnd;
};

struct LevelT
{
    unsigned int uiRowBytes;
    unsigned int uiRows;
    unsigned int uiSlices;
    unsigned long long ullBytes;
    unsigned long long ullMungeBytes;
};

struct WalkT
{
    const FuncsT* pFuncs;
    ResultT* pResult;
    const char* pcRefusal;
    unsigned int uiSkip;
    unsigned int uiFaces;
    unsigned int auiLevelsRead[MAX_FACES];
};

bool Refuse(WalkT& rWalk, const char* pcRefusal)
{
    rWalk.pcRefusal = pcRefusal;
    return false;
}

unsigned int Align(unsigned int uiOffset)
{
    return (uiOffset + 3) & ~3u;
}

bool IsDone(const ChunkT& rChunk)
{
    return Align(rChunk.uiNext) >= rChunk.uiEnd;
}

unsigned int Size(const ChunkT& rChunk)
{
    return rChunk.uiEnd - rChunk.uiData;
}

bool ReadBytes(WalkT& rWalk, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes)
{
    if (!rWalk.pFuncs->pfnRead(rWalk.pFuncs->pUser, uiOffset, pBuffer, uiBytes))
    {
        return Refuse(rWalk, "read past the end of the file");
    }
    return true;
}

bool Read32(WalkT& rWalk, unsigned int uiOffset, unsigned int& ruiValue)
{
    unsigned char aucBytes[4] = { 0, 0, 0, 0 };
    if (!ReadBytes(rWalk, uiOffset, aucBytes, 4))
    {
        return false;
    }
    ruiValue = (unsigned int)aucBytes[0] | ((unsigned int)aucBytes[1] << 8) | ((unsigned int)aucBytes[2] << 16) |
               ((unsigned int)aucBytes[3] << 24);
    return true;
}

bool NextChild(WalkT& rWalk, ChunkT& rParent, ChunkT& rChild)
{
    const unsigned int uiHeader = Align(rParent.uiNext);
    if (rParent.uiEnd - uiHeader < 8)
    {
        return Refuse(rWalk, "chunk past its parent");
    }
    unsigned int uiSize = 0;
    if (!Read32(rWalk, uiHeader, rChild.uiId) || !Read32(rWalk, uiHeader + 4, uiSize))
    {
        return false;
    }
    if (uiSize > rParent.uiEnd - uiHeader - 8)
    {
        return Refuse(rWalk, "chunk past its parent");
    }
    rChild.uiData = uiHeader + 8;
    rChild.uiNext = rChild.uiData;
    rChild.uiEnd = rChild.uiData + uiSize;
    rParent.uiNext = rChild.uiEnd;
    return true;
}

unsigned int LevelExtent(unsigned int uiExtent, unsigned int uiLevel)
{
    const unsigned int uiShifted = uiLevel < 32 ? uiExtent >> uiLevel : 0;
    return uiShifted ? uiShifted : 1;
}

unsigned int LevelsOf(unsigned int uiExtent)
{
    unsigned int uiLevels = 1;
    while (uiExtent > 1)
    {
        uiExtent >>= 1;
        ++uiLevels;
    }
    return uiLevels;
}

LevelT LevelOf(const InfoT& rInfo, unsigned int uiLevel)
{
    const unsigned int uiWidth = LevelExtent(rInfo.uiWidth, uiLevel);
    const unsigned int uiHeight =
        rInfo.uiType == TYPE_CUBEMAP ? uiWidth : LevelExtent(rInfo.uiHeight, uiLevel);
    LevelT level;
    level.uiSlices = rInfo.uiType == TYPE_VOLUME ? LevelExtent(rInfo.uiDepth, uiLevel) : 1;
    if (IsCompressedFormat(rInfo.uiFormat))
    {
        level.uiRowBytes = ((uiWidth + 3) / 4) * (rInfo.uiFormat == FORMAT_DXT1 ? 8 : 16);
        level.uiRows = (uiHeight + 3) / 4;
    }
    else
    {
        level.uiRowBytes = (unsigned int)BytesFromFormat(rInfo.uiFormat) * uiWidth;
        level.uiRows = uiHeight;
    }
    level.ullBytes = (unsigned long long)level.uiRowBytes * level.uiRows * level.uiSlices;
    level.ullMungeBytes = level.ullBytes;
    if (IsCompressedFormat(rInfo.uiFormat))
    {
        const unsigned long long ullBlocks = (unsigned long long)uiWidth * uiHeight / 16;
        level.ullMungeBytes = (ullBlocks ? ullBlocks : 1) * (rInfo.uiFormat == FORMAT_DXT1 ? 8 : 16) * level.uiSlices;
    }
    return level;
}

bool ReadBody(WalkT& rWalk, const ChunkT& rBody, unsigned int uiFace, unsigned int uiLevel, unsigned int uiBytes)
{
    const FuncsT& rFuncs = *rWalk.pFuncs;
    const LevelT level = LevelOf(rWalk.pResult->info, uiLevel);
    if (Size(rBody) != uiBytes)
    {
        return Refuse(rWalk, "BODY size");
    }

    LockT lock;
    lock.pBits = 0;
    lock.iRowPitch = 0;
    lock.iSlicePitch = 0;
    if (!rFuncs.pfnLock(rFuncs.pUser, uiFace, uiLevel, lock) || !lock.pBits)
    {
        return Refuse(rWalk, "lock failed");
    }

    const unsigned int uiSliceBytes = level.uiRowBytes * level.uiRows;
    bool bRead = true;
    if (lock.iRowPitch < 0 || (unsigned int)lock.iRowPitch < level.uiRowBytes ||
        (level.uiSlices > 1 && (lock.iSlicePitch < 0 || (unsigned int)lock.iSlicePitch < uiSliceBytes)))
    {
        bRead = Refuse(rWalk, "lock pitch");
    }
    else if ((unsigned int)lock.iRowPitch == level.uiRowBytes &&
             (level.uiSlices == 1 || (unsigned int)lock.iSlicePitch == uiSliceBytes))
    {
        bRead = ReadBytes(rWalk, rBody.uiData, lock.pBits, uiBytes);
    }
    else
    {
        unsigned int uiOffset = rBody.uiData;
        unsigned int uiLeft = uiBytes;
        char* pSlice = (char*)lock.pBits;
        for (unsigned int z = 0; z < level.uiSlices && bRead; z++)
        {
            char* pRow = pSlice;
            for (unsigned int y = 0; y < level.uiRows && bRead; y++)
            {
                const unsigned int uiRow = uiLeft < level.uiRowBytes ? uiLeft : level.uiRowBytes;
                bRead = uiRow == 0 || ReadBytes(rWalk, uiOffset, pRow, uiRow);
                uiOffset += uiRow;
                uiLeft -= uiRow;
                pRow += lock.iRowPitch;
            }
            pSlice += lock.iSlicePitch;
        }
    }

    rFuncs.pfnUnlock(rFuncs.pUser, uiFace, uiLevel);
    if (bRead)
    {
        rWalk.pResult->uiSizeInBytes += uiBytes;
    }
    return bRead;
}

bool ReadLevel(WalkT& rWalk, ChunkT& rLevel, unsigned int uiFace)
{
    unsigned int uiLevel = NO_LEVEL;
    bool bInfo = false;
    bool bBody = false;
    unsigned int uiLevelBytes = 0;
    while (!IsDone(rLevel))
    {
        ChunkT child;
        if (!NextChild(rWalk, rLevel, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('I', 'N', 'F', 'O'):
        {
            if (bInfo)
            {
                return Refuse(rWalk, "second level INFO");
            }
            bInfo = true;
            if (Size(child) < 8)
            {
                return Refuse(rWalk, "INFO size");
            }
            unsigned int uiFileLevel = 0;
            unsigned int uiBytes = 0;
            if (!Read32(rWalk, child.uiData, uiFileLevel) || !Read32(rWalk, child.uiData + 4, uiBytes))
            {
                return false;
            }
            if (uiFileLevel < rWalk.uiSkip)
            {
                return true;
            }
            if (uiFileLevel - rWalk.uiSkip >= rWalk.pResult->info.uiNumMipMaps)
            {
                return Refuse(rWalk, "level index");
            }
            uiLevel = uiFileLevel - rWalk.uiSkip;
            if (rWalk.auiLevelsRead[uiFace] & (1u << uiLevel))
            {
                return Refuse(rWalk, "level twice");
            }
            const LevelT level = LevelOf(rWalk.pResult->info, uiLevel);
            if ((unsigned long long)uiBytes != level.ullBytes && (unsigned long long)uiBytes != level.ullMungeBytes)
            {
                return Refuse(rWalk, "BODY size");
            }
            uiLevelBytes = uiBytes;
            break;
        }

        case CHUNK_ID('B', 'O', 'D', 'Y'):
            if (uiLevel == NO_LEVEL)
            {
                return Refuse(rWalk, "BODY before level INFO");
            }
            if (bBody)
            {
                return Refuse(rWalk, "second BODY");
            }
            bBody = true;
            if (!ReadBody(rWalk, child, uiFace, uiLevel, uiLevelBytes))
            {
                return false;
            }
            rWalk.auiLevelsRead[uiFace] |= 1u << uiLevel;
            break;
        }
    }
    return true;
}

bool ReadFormat(WalkT& rWalk, ChunkT& rFormat, unsigned int uiFormat)
{
    const FuncsT& rFuncs = *rWalk.pFuncs;
    InfoT& rInfo = rWalk.pResult->info;
    bool bInfo = false;
    unsigned int uiFace = 0;
    while (!IsDone(rFormat))
    {
        ChunkT child;
        if (!NextChild(rWalk, rFormat, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('I', 'N', 'F', 'O'):
        {
            if (Size(child) < 16)
            {
                return Refuse(rWalk, "INFO size");
            }
            unsigned char aucInfo[16];
            if (!ReadBytes(rWalk, child.uiData, aucInfo, sizeof(aucInfo)))
            {
                return false;
            }
            const unsigned int uiFileFormat = (unsigned int)aucInfo[0] | ((unsigned int)aucInfo[1] << 8) |
                                              ((unsigned int)aucInfo[2] << 16) | ((unsigned int)aucInfo[3] << 24);
            if (uiFileFormat != uiFormat)
            {
                return true;
            }
            if (rWalk.pResult->bCreated)
            {
                return Refuse(rWalk, "second INFO");
            }
            if (!IsCompressedFormat(uiFileFormat) && BytesFromFormat(uiFileFormat) == 0)
            {
                return Refuse(rWalk, "format");
            }

            const unsigned int uiWidth = (unsigned int)aucInfo[4] | ((unsigned int)aucInfo[5] << 8);
            const unsigned int uiHeight = (unsigned int)aucInfo[6] | ((unsigned int)aucInfo[7] << 8);
            const unsigned int uiDepth = (unsigned int)aucInfo[8] | ((unsigned int)aucInfo[9] << 8);
            const unsigned int uiNumMipMaps = (unsigned int)aucInfo[10] | ((unsigned int)aucInfo[11] << 8);
            const unsigned int uiType = aucInfo[12];
            const unsigned int uiBias = aucInfo[13];
            if (uiType != TYPE_TEXTURE && uiType != TYPE_CUBEMAP && uiType != TYPE_VOLUME)
            {
                return Refuse(rWalk, "type");
            }
            if (uiWidth == 0 || uiHeight == 0 || uiDepth == 0)
            {
                return Refuse(rWalk, "size");
            }
            unsigned int uiLargest = uiWidth;
            if (uiType != TYPE_CUBEMAP && uiHeight > uiLargest)
            {
                uiLargest = uiHeight;
            }
            if (uiType == TYPE_VOLUME && uiDepth > uiLargest)
            {
                uiLargest = uiDepth;
            }
            if (uiNumMipMaps == 0 || uiNumMipMaps > LevelsOf(uiLargest))
            {
                return Refuse(rWalk, "mip count");
            }

            unsigned int uiSkip = 0;
            if (uiNumMipMaps != 1 && rFuncs.uiSkipLimit != 0)
            {
                unsigned long long ullSize = (unsigned long long)uiWidth * uiDepth * uiHeight;
                if (uiFileFormat == FORMAT_DXT1)
                {
                    ullSize >>= 1;
                }
                else if (!IsCompressedFormat(uiFileFormat))
                {
                    ullSize *= (unsigned long long)BytesFromFormat(uiFileFormat);
                }

                for (ullSize >>= (uiBias & 31); ullSize > rFuncs.uiSkipLimit; ullSize >>= 2)
                {
                    uiSkip++;
                }
            }
            if (uiSkip > uiNumMipMaps - 1)
            {
                uiSkip = uiNumMipMaps - 1;
            }
            rWalk.uiSkip = uiSkip;
            rWalk.uiFaces = uiType == TYPE_CUBEMAP ? MAX_FACES : 1;

            rInfo.uiFormat = uiFileFormat;
            rInfo.uiType = uiType;
            rInfo.uiWidth = LevelExtent(uiWidth, uiSkip);
            rInfo.uiHeight = LevelExtent(uiHeight, uiSkip);
            rInfo.uiDepth = LevelExtent(uiDepth, uiSkip);
            rInfo.uiNumMipMaps = uiNumMipMaps - uiSkip;

            rWalk.pResult->bCreated = true;
            if (!rFuncs.pfnCreate(rFuncs.pUser, rInfo))
            {
                return Refuse(rWalk, "create failed");
            }
            bInfo = true;
            break;
        }

        case CHUNK_ID('F', 'A', 'C', 'E'):
            if (!bInfo)
            {
                return Refuse(rWalk, "FACE before INFO");
            }
            if (uiFace >= rWalk.uiFaces)
            {
                return Refuse(rWalk, "face index");
            }
            while (!IsDone(child))
            {
                ChunkT level;
                if (!NextChild(rWalk, child, level))
                {
                    return false;
                }
                if (level.uiId == CHUNK_ID('L', 'V', 'L', '_') && !ReadLevel(rWalk, level, uiFace))
                {
                    return false;
                }
            }
            ++uiFace;
            break;
        }
    }
    return true;
}

bool ReadRoot(WalkT& rWalk, unsigned int uiSize)
{
    const FuncsT& rFuncs = *rWalk.pFuncs;
    if (uiSize > MAX_CHUNK_BYTES)
    {
        return Refuse(rWalk, "chunk size");
    }

    unsigned int uiFormat = FORMAT_UNKNOWN;
    ChunkT root;
    root.uiId = 0;
    root.uiData = 0;
    root.uiNext = 0;
    root.uiEnd = uiSize;
    while (!IsDone(root))
    {
        ChunkT child;
        if (!NextChild(rWalk, root, child))
        {
            return false;
        }
        switch (child.uiId)
        {
        case CHUNK_ID('N', 'A', 'M', 'E'):
        {
            char acName[MAX_NAME];
            memset(acName, 0, sizeof(acName));
            const unsigned int uiBytes = Size(child) < MAX_NAME - 1 ? Size(child) : MAX_NAME - 1;
            if (!ReadBytes(rWalk, child.uiData, acName, uiBytes))
            {
                return false;
            }
            rFuncs.pfnName(rFuncs.pUser, acName);
            break;
        }

        case CHUNK_ID('I', 'N', 'F', 'O'):
        {
            unsigned int auiFormats[MAX_FORMATS];
            unsigned int uiNumFormats = 0;
            if (Size(child) < 4)
            {
                return Refuse(rWalk, "INFO size");
            }
            if (!Read32(rWalk, child.uiData, uiNumFormats))
            {
                return false;
            }
            if (uiNumFormats > MAX_FORMATS)
            {
                return Refuse(rWalk, "format count");
            }
            if (uiNumFormats > (Size(child) - 4) / 4)
            {
                return Refuse(rWalk, "INFO size");
            }
            for (unsigned int i = 0; i < uiNumFormats; i++)
            {
                if (!Read32(rWalk, child.uiData + 4 + i * 4, auiFormats[i]))
                {
                    return false;
                }
            }
            uiFormat = rFuncs.pfnChooseFormat(rFuncs.pUser, auiFormats, (int)uiNumFormats);
            break;
        }

        case CHUNK_ID('F', 'M', 'T', '_'):
            if (!ReadFormat(rWalk, child, uiFormat))
            {
                return false;
            }
            break;
        }
    }
    return true;
}

unsigned int Load(const unsigned char* pucIn, unsigned int uiBytes)
{
    unsigned int uiValue = 0;
    for (unsigned int i = 0; i < uiBytes; i++)
    {
        uiValue |= (unsigned int)pucIn[i] << (i * 8);
    }
    return uiValue;
}

unsigned int Unorm(unsigned int uiValue, unsigned int uiMax)
{
    return (uiValue * 510 + uiMax) / (uiMax * 2);
}

unsigned int Argb(unsigned int uiA, unsigned int uiR, unsigned int uiG, unsigned int uiB)
{
    return (uiA << 24) | (uiR << 16) | (uiG << 8) | uiB;
}

unsigned int Signed(unsigned int uiValue)
{
    const int iValue = (int)(signed char)uiValue;
    return Unorm((unsigned int)((iValue < -127 ? -127 : iValue) + 127), 254);
}

unsigned int PixelToArgb(unsigned int uiFormat, const unsigned char* pucIn)
{
    const unsigned int uiValue = Load(pucIn, (unsigned int)BytesFromFormat(uiFormat));
    switch (uiFormat)
    {
    case FORMAT_A8R8G8B8:
        return uiValue;
    case FORMAT_X8R8G8B8:
    case FORMAT_R8G8B8:
        return uiValue | 0xFF000000u;
    case FORMAT_A8B8G8R8:
        return Argb(pucIn[3], pucIn[0], pucIn[1], pucIn[2]);
    case FORMAT_X8B8G8R8:
        return Argb(0xFF, pucIn[0], pucIn[1], pucIn[2]);
    case FORMAT_R5G6B5:
        return Argb(0xFF, Unorm((uiValue >> 11) & 31, 31), Unorm((uiValue >> 5) & 63, 63), Unorm(uiValue & 31, 31));
    case FORMAT_X1R5G5B5:
    case FORMAT_A1R5G5B5:
        return Argb(uiFormat == FORMAT_A1R5G5B5 ? (uiValue >> 15) * 0xFF : 0xFF, Unorm((uiValue >> 10) & 31, 31),
                    Unorm((uiValue >> 5) & 31, 31), Unorm(uiValue & 31, 31));
    case FORMAT_X4R4G4B4:
    case FORMAT_A4R4G4B4:
        return Argb(uiFormat == FORMAT_A4R4G4B4 ? Unorm(uiValue >> 12, 15) : 0xFF, Unorm((uiValue >> 8) & 15, 15),
                    Unorm((uiValue >> 4) & 15, 15), Unorm(uiValue & 15, 15));
    case FORMAT_R3G3B2:
    case FORMAT_A8R3G3B2:
        return Argb(uiFormat == FORMAT_A8R3G3B2 ? uiValue >> 8 : 0xFF, Unorm((uiValue >> 5) & 7, 7),
                    Unorm((uiValue >> 2) & 7, 7), Unorm(uiValue & 3, 3));
    case FORMAT_A8:
        return Argb(uiValue, 0, 0, 0);
    case FORMAT_A2B10G10R10:
        return Argb(Unorm(uiValue >> 30, 3), Unorm(uiValue & 1023, 1023), Unorm((uiValue >> 10) & 1023, 1023),
                    Unorm((uiValue >> 20) & 1023, 1023));
    case FORMAT_A2R10G10B10:
        return Argb(Unorm(uiValue >> 30, 3), Unorm((uiValue >> 20) & 1023, 1023), Unorm((uiValue >> 10) & 1023, 1023),
                    Unorm(uiValue & 1023, 1023));
    case FORMAT_G16R16:
        return Argb(0xFF, Unorm(uiValue & 0xFFFF, 0xFFFF), Unorm(uiValue >> 16, 0xFFFF), 0xFF);
    case FORMAT_A16B16G16R16:
        return Argb(Unorm(Load(pucIn + 6, 2), 0xFFFF), Unorm(Load(pucIn, 2), 0xFFFF), Unorm(Load(pucIn + 2, 2), 0xFFFF),
                    Unorm(Load(pucIn + 4, 2), 0xFFFF));
    case FORMAT_L8:
        return Argb(0xFF, uiValue, uiValue, uiValue);
    case FORMAT_A8L8:
        return Argb(uiValue >> 8, uiValue & 0xFF, uiValue & 0xFF, uiValue & 0xFF);
    case FORMAT_A4L4:
    {
        const unsigned int uiL = Unorm(uiValue & 15, 15);
        return Argb(Unorm(uiValue >> 4, 15), uiL, uiL, uiL);
    }
    case FORMAT_L16:
    {
        const unsigned int uiL = Unorm(uiValue, 0xFFFF);
        return Argb(0xFF, uiL, uiL, uiL);
    }
    case FORMAT_V8U8:
        return Argb(0xFF, Signed(uiValue & 0xFF), Signed(uiValue >> 8), 0xFF);
    default:
        return 0;
    }
}

void BlockToArgb(unsigned int uiFormat, const unsigned char* pucIn, unsigned int auiOut[16])
{
    unsigned int auiAlpha[16];
    unsigned int auiSteps[16];
    const unsigned char* pucColor = pucIn + 8;
    const unsigned long long ullAlpha =
        (unsigned long long)Load(pucIn + 2, 4) | ((unsigned long long)Load(pucIn + 6, 2) << 32);
    for (unsigned int i = 0; i < 16; i++)
    {
        auiSteps[i] = 1;
        if (uiFormat == FORMAT_DXT2 || uiFormat == FORMAT_DXT3)
        {
            auiAlpha[i] = ((pucIn[i / 2] >> ((i & 1) * 4)) & 15) * 17;
        }
        else if (uiFormat == FORMAT_DXT4 || uiFormat == FORMAT_DXT5)
        {
            const unsigned int uiCode = (unsigned int)(ullAlpha >> (i * 3)) & 7;
            const unsigned int uiSteps = pucIn[0] > pucIn[1] ? 7 : 5;
            if (uiCode < 2)
            {
                auiAlpha[i] = pucIn[uiCode];
            }
            else if (uiSteps == 5 && uiCode > 5)
            {
                auiAlpha[i] = uiCode == 6 ? 0 : 0xFF;
            }
            else
            {
                auiAlpha[i] = (uiSteps + 1 - uiCode) * pucIn[0] + (uiCode - 1) * pucIn[1];
                auiSteps[i] = uiSteps;
            }
        }
        else
        {
            auiAlpha[i] = 0xFF;
            pucColor = pucIn;
        }
    }

    const unsigned int uiColor0 = Load(pucColor, 2);
    const unsigned int uiColor1 = Load(pucColor + 2, 2);
    const bool bFour = uiFormat != FORMAT_DXT1 || uiColor0 > uiColor1;
    const bool bPremultiplied = uiFormat == FORMAT_DXT2 || uiFormat == FORMAT_DXT4;
    const unsigned int uiIndices = Load(pucColor + 4, 4);
    static const unsigned int kauiShift[3] = { 11, 5, 0 };
    static const unsigned int kauiMax[3] = { 31, 63, 31 };
    for (unsigned int i = 0; i < 16; i++)
    {
        const unsigned int uiCode = (uiIndices >> (i * 2)) & 3;
        if (!bFour && uiCode == 3)
        {
            auiOut[i] = 0;
            continue;
        }
        const unsigned int uiWeight0 = uiCode == 0 ? 1 : (uiCode == 1 ? 0 : (bFour ? 4 - uiCode : 1));
        const unsigned int uiWeight1 = uiCode == 0 ? 0 : (uiCode == 1 ? 1 : (bFour ? uiCode - 1 : 1));
        const unsigned int uiParts = uiWeight0 + uiWeight1;
        const unsigned int uiA = auiAlpha[i];
        const unsigned int uiAlphaSteps = auiSteps[i];
        unsigned int uiArgb = ((uiA * 2 + uiAlphaSteps) / (uiAlphaSteps * 2)) << 24;
        for (unsigned int c = 0; c < 3; c++)
        {
            const unsigned int uiMax = kauiMax[c];
            const unsigned int uiSum = uiWeight0 * ((uiColor0 >> kauiShift[c]) & uiMax) +
                                       uiWeight1 * ((uiColor1 >> kauiShift[c]) & uiMax);
            const unsigned int uiScale = uiParts * uiMax;
            unsigned int uiValue;
            if (!bPremultiplied)
            {
                uiValue = (uiSum * 510 + uiScale) / (uiScale * 2);
            }
            else if (uiA == 0)
            {
                uiValue = 0;
            }
            else
            {
                uiValue = (uiSum * 65025 * uiAlphaSteps * 2 + uiScale * uiA) / (uiScale * uiA * 2);
                uiValue = uiValue > 0xFF ? 0xFF : uiValue;
            }
            uiArgb |= uiValue << (16 - c * 8);
        }
        auiOut[i] = uiArgb;
    }
}

void Store(unsigned char* pucOut, unsigned int uiArgb)
{
    pucOut[0] = (unsigned char)uiArgb;
    pucOut[1] = (unsigned char)(uiArgb >> 8);
    pucOut[2] = (unsigned char)(uiArgb >> 16);
    pucOut[3] = (unsigned char)(uiArgb >> 24);
}

}

bool ToArgb(unsigned int uiFormat, const unsigned char* pucSrc, unsigned int uiSrcPitch, unsigned char* pucDst,
            unsigned int uiDstPitch, unsigned int uiWidth, unsigned int uiHeight)
{
    if (IsCompressedFormat(uiFormat))
    {
        const unsigned int uiBlockBytes = uiFormat == FORMAT_DXT1 ? 8 : 16;
        for (unsigned int by = 0; by < uiHeight; by += 4)
        {
            const unsigned char* pucBlock = pucSrc + (size_t)(by / 4) * uiSrcPitch;
            for (unsigned int bx = 0; bx < uiWidth; bx += 4)
            {
                unsigned int auiTexels[16];
                BlockToArgb(uiFormat, pucBlock + (size_t)(bx / 4) * uiBlockBytes, auiTexels);
                for (unsigned int y = by; y < by + 4 && y < uiHeight; y++)
                {
                    for (unsigned int x = bx; x < bx + 4 && x < uiWidth; x++)
                    {
                        Store(pucDst + (size_t)y * uiDstPitch + (size_t)x * 4, auiTexels[(y - by) * 4 + (x - bx)]);
                    }
                }
            }
        }
        return true;
    }

    const unsigned int uiBytes = (unsigned int)BytesFromFormat(uiFormat);
    if (uiBytes == 0)
    {
        return false;
    }
    for (unsigned int y = 0; y < uiHeight; y++)
    {
        const unsigned char* pucIn = pucSrc + (size_t)y * uiSrcPitch;
        unsigned char* pucOut = pucDst + (size_t)y * uiDstPitch;
        for (unsigned int x = 0; x < uiWidth; x++)
        {
            Store(pucOut + (size_t)x * 4, PixelToArgb(uiFormat, pucIn + (size_t)x * uiBytes));
        }
    }
    return true;
}

bool IsCompressedFormat(unsigned int uiFormat)
{
    return uiFormat == FORMAT_DXT1 || uiFormat == FORMAT_DXT2 || uiFormat == FORMAT_DXT3 ||
           uiFormat == FORMAT_DXT4 || uiFormat == FORMAT_DXT5;
}

int BytesFromFormat(unsigned int uiFormat)
{
    switch (uiFormat)
    {
    case FORMAT_A16B16G16R16:
        return 8;

    case FORMAT_A8R8G8B8:
    case FORMAT_X8R8G8B8:
    case FORMAT_A2B10G10R10:
    case FORMAT_A8B8G8R8:
    case FORMAT_X8B8G8R8:
    case FORMAT_G16R16:
    case FORMAT_A2R10G10B10:
        return 4;

    case FORMAT_R8G8B8:
        return 3;

    case FORMAT_R5G6B5:
    case FORMAT_X1R5G5B5:
    case FORMAT_A1R5G5B5:
    case FORMAT_A4R4G4B4:
    case FORMAT_A8R3G3B2:
    case FORMAT_X4R4G4B4:
    case FORMAT_A8L8:
    case FORMAT_L16:
    case FORMAT_V8U8:
        return 2;

    case FORMAT_R3G3B2:
    case FORMAT_A8:
    case FORMAT_L8:
    case FORMAT_A4L4:
        return 1;

    default:
        return 0;
    }
}

bool Read(unsigned int uiSize, const FuncsT& rFuncs, ResultT& rResult, const char*& rpcRefusal)
{
    memset(&rResult, 0, sizeof(rResult));

    WalkT walk;
    memset(&walk, 0, sizeof(walk));
    walk.pFuncs = &rFuncs;
    walk.pResult = &rResult;

    const bool bRead = ReadRoot(walk, uiSize);
    if (!bRead && rResult.bCreated)
    {
        rFuncs.pfnRelease(rFuncs.pUser);
        rResult.bCreated = false;
    }
    rpcRefusal = walk.pcRefusal;
    return bRead;
}

bool LocalizedName(const char* pcName, const char* pcPrefix, const char* pcLanguage, char* pcOut, unsigned int uiOut)
{
    const char* pcKept = pcName;
    bool bKept = true;
    const size_t uiPrefix = strlen(pcPrefix);
    if (_strnicmp(pcName, pcPrefix, uiPrefix) == 0)
    {
        const char* pcRest = pcName + uiPrefix;
        const size_t uiLanguage = strlen(pcLanguage);
        bKept = _strnicmp(pcRest, pcLanguage, uiLanguage) == 0 && pcRest[uiLanguage] != 0;
        if (bKept)
        {
            pcKept = pcRest + uiLanguage + 1;
        }
    }
    size_t uiLength = strlen(pcKept);
    if (uiLength >= uiOut)
    {
        uiLength = uiOut - 1;
    }
    memcpy(pcOut, pcKept, uiLength);
    pcOut[uiLength] = 0;
    return bKept;
}

}
