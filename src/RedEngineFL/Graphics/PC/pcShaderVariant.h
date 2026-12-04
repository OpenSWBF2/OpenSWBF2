#pragma once

#include <string.h>

namespace pcShaderVariant
{

enum
{
    TYPE_NONE = 0,
    TYPE_2D = 1,
    TYPE_CUBE = 2,
    TYPE_VOLUME = 3,
    NUM_STAGES = 4,
    STAGE_BITS = 2,
    STAGE_MASK = 3,
    MAX_VARIANTS = 16,
    INVALID_TYPES = 0xFFFFFFFF
};

inline unsigned int StageType(unsigned int uiTypes, unsigned int uiStage)
{
    return (uiTypes >> (uiStage * STAGE_BITS)) & STAGE_MASK;
}

inline unsigned int WithStage(unsigned int uiTypes, unsigned int uiStage, unsigned int uiType)
{
    const unsigned int uiShift = uiStage * STAGE_BITS;
    return (uiTypes & ~((unsigned int)STAGE_MASK << uiShift)) | ((uiType & STAGE_MASK) << uiShift);
}

inline const char* TypeName(unsigned int uiType)
{
    static const char* const kapcNames[] = { "-", "2d", "cube", "volume" };
    return kapcNames[uiType & STAGE_MASK];
}

inline unsigned int ParseTypes(const char* pcTypes)
{
    unsigned int uiTypes = 0;
    for (unsigned int uiStage = 0; uiStage < NUM_STAGES; ++uiStage)
    {
        const char* pcEnd = strchr(pcTypes, ',');
        const size_t uiLength = pcEnd ? (size_t)(pcEnd - pcTypes) : strlen(pcTypes);
        if ((pcEnd != 0) != (uiStage + 1 < NUM_STAGES))
        {
            return INVALID_TYPES;
        }
        unsigned int uiType = 0;
        while (uiType <= TYPE_VOLUME &&
               (strlen(TypeName(uiType)) != uiLength || strncmp(TypeName(uiType), pcTypes, uiLength) != 0))
        {
            ++uiType;
        }
        if (uiType > TYPE_VOLUME)
        {
            return INVALID_TYPES;
        }
        uiTypes = WithStage(uiTypes, uiStage, uiType);
        pcTypes += uiLength + (pcEnd ? 1 : 0);
    }
    return uiTypes;
}

inline unsigned int ReadSamplerTypes(const unsigned char* pBytes, unsigned int uiSize)
{
    const unsigned int kuiEnd = 0x0000FFFF;
    const unsigned int kuiComment = 0xFFFE;
    const unsigned int kuiDeclaration = 31;
    const unsigned int kuiSamplerRegister = 10;
    const unsigned int kuiCount = uiSize / 4;
    unsigned int uiVersion = 0;
    if (kuiCount == 0)
    {
        return 0;
    }
    memcpy(&uiVersion, pBytes, 4);
    if ((uiVersion >> 16) != 0xFFFF || ((uiVersion >> 8) & 0xFF) < 2)
    {
        return 0;
    }
    unsigned int uiTypes = 0;
    unsigned int i = 1;
    while (i < kuiCount)
    {
        unsigned int uiToken = 0;
        memcpy(&uiToken, pBytes + i * 4, 4);
        if (uiToken == kuiEnd)
        {
            break;
        }
        ++i;
        const unsigned int uiLength =
            (uiToken & 0xFFFF) == kuiComment ? (uiToken >> 16) & 0x7FFF : (uiToken >> 24) & 0xF;
        if (uiLength > kuiCount - i)
        {
            break;
        }
        if ((uiToken & 0xFFFF) == kuiDeclaration && uiLength == 2)
        {
            unsigned int uiUsage = 0;
            unsigned int uiRegister = 0;
            memcpy(&uiUsage, pBytes + i * 4, 4);
            memcpy(&uiRegister, pBytes + (i + 1) * 4, 4);
            const unsigned int uiRegisterType = ((uiRegister >> 28) & 7) | ((uiRegister >> 8) & 0x18);
            const unsigned int uiNumber = uiRegister & 0x7FF;
            const unsigned int uiTextureType = (uiUsage >> 27) & 0xF;
            if (uiRegisterType == kuiSamplerRegister && uiNumber < NUM_STAGES && uiTextureType >= 2 &&
                uiTextureType <= 4)
            {
                uiTypes = WithStage(uiTypes, uiNumber, uiTextureType - 1);
            }
        }
        i += uiLength;
    }
    return uiTypes;
}

inline int FirstMismatch(unsigned int uiBoundTypes, unsigned int uiSignature)
{
    for (unsigned int uiStage = 0; uiStage < NUM_STAGES; ++uiStage)
    {
        const unsigned int uiBound = StageType(uiBoundTypes, uiStage);
        const unsigned int uiDeclared = StageType(uiSignature, uiStage);
        if (uiBound != TYPE_NONE && uiDeclared != TYPE_NONE && uiBound != uiDeclared)
        {
            return (int)uiStage;
        }
    }
    return -1;
}

inline bool Matches(unsigned int uiBoundTypes, unsigned int uiSignature)
{
    return FirstMismatch(uiBoundTypes, uiSignature) < 0;
}

inline int Select(unsigned int uiBoundTypes, const unsigned int* pSignatures, unsigned int uiCount,
                  unsigned int uiStride = sizeof(unsigned int))
{
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        unsigned int uiSignature = 0;
        memcpy(&uiSignature, (const unsigned char*)pSignatures + i * uiStride, sizeof(uiSignature));
        if (Matches(uiBoundTypes, uiSignature))
        {
            return (int)i;
        }
    }
    return -1;
}

}
