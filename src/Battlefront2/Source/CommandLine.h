#pragma once

#include <stddef.h>


 

void ParseCommandLine(char const* pcAppName, char const* pcCmdLine);

void ParseCommandLine(int iArgc, char** const apcArgv);

bool FindCommandLineArg(char const* pcLine, char const* pcName, char const** ppcVal, int* piLen);

bool FindNextCommandLineArg(char const* pcLine, char const* pcName, int* piPos, char const** ppcVal, int* piLen,
                            bool bKeepSwitch = false);

int CommandLineRepeatCount(char const* pcVal, int iLen);


bool NoVictoryActive();

bool TestOnlyArgIgnored(int i, char const** ppcName);

bool FixedFunctionArgIgnored();

bool SaveTestNameOk(char const* pcName);

extern char gGamespyAutoName[32];
extern char gGamespyAutoConnectAddr[64];
extern char gGamespyAutoPassStr[128];
extern char gGamespyAutoEmail[64];
extern char gGamespyAutoPPass[32];
extern unsigned int gGamespyAutoPass;
extern bool gBootLagger;
extern bool gShowLoadSpam;
extern bool gLogFinalScore;
extern bool pcCliWindowed;
extern bool gExitOnGameOver;
extern bool gNoVictory;
extern int gDigestTrace;
extern int gDigestDetail;
extern char gLayoutDumpPath[260];
extern char gLayoutDumpScreen[64];
extern int gLayoutDumpTurn;
extern char gUiDumpDir[260];
extern char gUiDumpList[1024];
extern char gUiDumpState[260];
extern bool gUiDumpShow;
extern bool gUiDumpFrame;
extern bool gUiDumpHidden;
extern unsigned int gUiDumpUpdates;
extern char* gUiDumpStateBuf;
extern unsigned int gUiDumpStateSize;
bool UiDumpNameOk(const char* pcName, size_t uLen);
bool UiDumpItemOk(const char* pcItem, size_t uLen, size_t* puBase, unsigned int* puRepeat);
extern int gSaveTestMode;
extern int gSaveTestType;
extern char gSaveTestName[16];
extern char gMovieTestFile[32];
extern unsigned int gMovieTestSegment;
extern int gMovieTestFrames;
extern int gMovieLoops;
extern bool gMovieLocal;
extern int gMovieSkip;
extern int gMovieFault;
extern bool gAutoTestRequested;
extern char gAutoTestFilter[512];
const int kMovieFaultTexture = 1;
const int kMovieFaultSurface = 2;
const int kMovieFaultHold = 3;
extern int gSoakTurns;
extern char gEawCampaign[128];
extern char gEawFaction[64];
extern int gEawSpeed;
extern bool gMissionOnCommandLine;
extern bool gFactoryLog;
extern bool gNoFocusPause;
extern bool gAllowUploads;
extern bool gSeedSet;
extern unsigned int gSeed;
extern int gBootLaggerPing;

namespace PlayerPrefs
{
extern int gDefaultDifficulty;
}
namespace PlayerPrefs
{
extern int gDefaultTeamNum;
}
