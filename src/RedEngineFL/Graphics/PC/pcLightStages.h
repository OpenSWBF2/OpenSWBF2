#pragma once

#include "pcShaderVariant.h"

namespace pcLightStages
{

inline unsigned int FirstUnusedStage(unsigned int uiLights, unsigned int uiMaxLights)
{
    return uiLights < uiMaxLights ? uiLights + 1 : uiMaxLights + 1;
}

inline unsigned int PerPixelStage0Type(bool bBumpMap)
{
    return bBumpMap ? pcShaderVariant::TYPE_2D : pcShaderVariant::TYPE_CUBE;
}

inline unsigned int PerPixelLightType(bool bOmni)
{
    return bOmni ? pcShaderVariant::TYPE_VOLUME : pcShaderVariant::TYPE_CUBE;
}

template <class BatchT>
inline void PerPixelPass0(BatchT& rBatch, int iDirectional, int iOmni, int iMaxLights)
{
    int iLight = 0;
    int iNumPasses = 0;
    for (int i = 0; i < iDirectional + iOmni; ++i)
    {
        const bool bOmni = i >= iDirectional;
        if (!rBatch.AddLight(bOmni, bOmni ? i - iDirectional : i, iLight))
        {
            continue;
        }
        iLight++;
        rBatch.BindLight(iLight, bOmni);
        if (iLight >= iMaxLights)
        {
            rBatch.Flush(iMaxLights);
            iLight = 0;
            iNumPasses++;
        }
    }
    rBatch.EndLights();
    if (iLight > 0 || iNumPasses == 0)
    {
        rBatch.PadColors(iLight, iMaxLights);
        for (unsigned int uiStage = FirstUnusedStage(iLight, iMaxLights); uiStage <= (unsigned int)iMaxLights;
             ++uiStage)
        {
            rBatch.BindUnused(uiStage);
        }
        rBatch.Draw(iMaxLights);
    }
}

inline unsigned int PerPixelPass1Types(unsigned int uiBound, bool bBumpMap, bool bVolume, unsigned int uiProjectedType)
{
    uiBound = pcShaderVariant::WithStage(uiBound, 0, PerPixelStage0Type(bBumpMap));
    uiBound = pcShaderVariant::WithStage(uiBound, 1, PerPixelLightType(bVolume));
    return pcShaderVariant::WithStage(uiBound, 2, uiProjectedType);
}

}
