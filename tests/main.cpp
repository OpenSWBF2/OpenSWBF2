#define DOCTEST_CONFIG_IMPLEMENT
#define DOCTEST_CONFIG_NO_WINDOWS_SEH
#include "third_party/doctest/doctest.h"

#include <windows.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "testutil.h"
#include "shader_census.h"
#include "harness/gamerun.h"
#include "harness/runner.h"
#include "RedEngineFL/Util/RedWarning.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Platform/Pc/pcMathStartup.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"

char gCurrentCase[256];

static char sLabel[256];
static CRITICAL_SECTION sWatchdogLock;

void WatchdogArm(const char* pcLabel)
{
    strncpy(sLabel, pcLabel, sizeof(sLabel) - 1);
    pcProgress::Step();
}

static DWORD WINAPI WatchdogProc(LPVOID)
{
    for (;;)
    {
        Sleep(50);
        EnterCriticalSection(&sWatchdogLock);
        if (pcProgress::StallRequested())
        {
            printf("[STALL] %s %s\n", gCurrentCase, sLabel);
            fflush(stdout);
            TerminateProcess(GetCurrentProcess(), 124);
        }
        LeaveCriticalSection(&sWatchdogLock);
    }
}

static void CrashLine(unsigned int uiCode)
{
    printf("[CRASH] %s code=0x%08X\n", gCurrentCase, uiCode);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), uiCode);
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* pInfo)
{
    CrashLine((unsigned int)pInfo->ExceptionRecord->ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void __cdecl InvalidParameterCrash(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
    CrashLine(0xE0000001);
}

static void __cdecl PureCallCrash()
{
    CrashLine(0xE0000002);
}

static void __cdecl AbortCrash(int)
{
    CrashLine(0xE0000003);
}

int main(int argc, char** argv)
{
    PcMathStartup();
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
    SetUnhandledExceptionFilter(CrashFilter);
    _set_invalid_parameter_handler(InvalidParameterCrash);
    _set_purecall_handler(PureCallCrash);
    signal(SIGABRT, AbortCrash);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--runner") == 0)
        {
            return RunnerMain(argc, argv);
        }
        if (strcmp(argv[i], "--shader-census") == 0)
        {
            return ShaderCensusMain(argc, argv);
        }
    }
    InitializeCriticalSection(&sWatchdogLock);
    pcProgress::Open();

    bool bListing = false;
    for (int i = 1; i < argc; ++i)
    {
        const char* pcArg = argv[i];
        if (strncmp(pcArg, "-tc=", 4) == 0 || strncmp(pcArg, "--test-case=", 12) == 0)
        {
            strncpy(gCurrentCase, strchr(pcArg, '=') + 1, sizeof(gCurrentCase) - 1);
        }
        else if (GameRunArg(pcArg))
        {
        }
        else if (strstr(pcArg, "list-test") || strcmp(pcArg, "-ltc") == 0 || strcmp(pcArg, "-lts") == 0
                 || strcmp(pcArg, "-c") == 0 || strcmp(pcArg, "--count") == 0)
        {
            bListing = true;
        }
    }

    doctest::Context context;
    context.setOption("abort-after", 100);
    context.applyCommandLine(argc, argv);

    if (!bListing)
    {
        RedWarning::Init();
        RedLog::gObserver = TestLogObserver;
        printf("[RUN] %s\n", gCurrentCase);
        fflush(stdout);
        pcProgress::Step();
        CreateThread(0, 0, WatchdogProc, 0, 0, 0);
    }
    int iRc = context.run();
    if (!bListing && TestStrictnessReport(gCurrentCase) != 0)
    {
        return 1;
    }
    return iRc;
}
