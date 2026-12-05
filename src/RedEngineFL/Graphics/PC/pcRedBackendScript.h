#ifndef SWBF2_GRAPHICS_PC_PCREDBACKENDSCRIPT_H
#define SWBF2_GRAPHICS_PC_PCREDBACKENDSCRIPT_H

#include <windows.h>

enum ResetKind
{
    kResetKindNone = 0,
    kResetKindRecover,
    kResetKindFatal,
    kResetKindInitLost,
    kResetKindFlap,
    kResetKindLaterInit,
    kResetKindApplyMode,
    kResetKindApplyModeSmall,
    kResetKindApplyFail,
    kResetKindApplyPresentFail,
    kResetKindApplyAdapter,
    kResetKindApplyTargetFail,
    kResetKindGammaPass,
    kResetKindGammaFallback,
    kResetKindGammaDrawFail,
    kResetKindGammaLost,
    kResetKindShellStretch,
    kResetKindMenuApplyFail
};

struct ResetScript
{
    bool bInit;
    ResetKind eKind;
    unsigned int uiFrames;
    unsigned int uiLost;
    unsigned int uiPolls;
    unsigned int uiInits;
    DWORD dwSkewMs;
    bool bArmed;
    bool bDone;
    unsigned int uiBaseW;
    unsigned int uiBaseH;
    bool bBaseWindowed;
    bool bApplyDone;
    bool bPresentFailPending;
    bool bPresentFailed;
    bool bTargetsPending;
    unsigned int uiGammaFrames;
    bool bGammaLevelsSet;
    unsigned int uiGammaLostPolls;
};

ResetScript& GetResetScript();
bool IsGammaKind(ResetKind eKind);
void ResetScriptFrame();
void ResetScriptInit();
DWORD ResetClock();
void ResetScriptInstall();

#endif
