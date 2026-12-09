#include "SoldierTrace.h"

#include <math.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CameraManager.h"
#include "Character.h"
#include "CommandLine.h"
#include "Controllable.h"
#include "Entity.h"
#include "EntitySoldier.h"
#include "FLJoystick.h"
#include "GameLoop.h"
#include "NetGame.h"
#include "NetSetup.h"
#include "PlayerProfile.h"
#include "SpawnManager.h"
#include "Battlefront2/Platform/Pc/pcSpawnDisplay.h"
#include "PebbleFL/Common/PblCrtTrig.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

const unsigned int kMaxRows = 4096;
const unsigned int kMaxFileBytes = 1u << 20;
const unsigned int kMaxButtons = 0x3FFFFFFFu;
const double kMaxSeconds = 600.0;
const double kMaxCoordinate = 1.0e6;
const char* const kScriptHeader = "seconds,in_strafe,in_move,in_turn,in_pitch,in_buttons";
const char* const kTraceHeader =
    "step,time,dt,pos_x,pos_y,pos_z,vel_x,vel_y,vel_z,yaw,pitch,pitch_offset,state,state_timer,grounded,in_strafe,"
    "in_move,in_turn,in_pitch,in_buttons,cam_x,cam_y,cam_z,cam_fwd_x,cam_fwd_y,cam_fwd_z,cam_up_x,cam_up_y,cam_up_z,"
    "cam_tan_half_w,cam_tan_half_h,cam_zoom,cam_fov_slider,cam_aspect";

struct ScriptRow
{
    float afAxes[4];
    unsigned int uButtons;
    unsigned int uSteps;
};

struct TurnCursor
{
    unsigned int uTurn;
    unsigned int uRow;
    unsigned int uRowStep;
    unsigned int uStep;
};

const unsigned int kTurnRing = netLocalTurnSlots;

ScriptRow saRows[kMaxRows];
unsigned int suRowCount;
unsigned int suCursorRow;
unsigned int suCursorStep;
unsigned int suTotalSteps;
unsigned int suStep;
TurnCursor saTurnCursor[kTurnRing];
unsigned int suNextTurn;
unsigned int suLastTurn;
bool sbCompleteTaken;
bool sbHasStart;
bool sbStartTaken;
float sfStart[4];
FILE* spTrace;
bool sbInited;
bool sbDone;
bool sbApplied;
bool sbSpawnRequested;
int siSpawnSelectCount;
bool sbSeenSoldier;
float sfTime;

[[noreturn]] void Fail(const char* pcMessage, unsigned int uLine)
{
    if (uLine)
    {
        LOG(LogCore, Error, "soldier trace: %s (line %u)", pcMessage, uLine);
    }
    else
    {
        LOG(LogCore, Error, "soldier trace: %s", pcMessage);
    }
    _exit(2);
}

Character* LocalCharacter()
{
    return Character::FindPlayer(NetGame::IsEnabled() ? NetGame::GetLocalIndex(0) : PlayerPrefs::FindByViewport(0));
}

void RequestSpawn()
{
    if (sbSpawnRequested)
    {
        return;
    }
    Character* pCharacter = LocalCharacter();
    if (!pCharacter || pCharacter->GetUnit())
    {
        return;
    }
    sbSpawnRequested = true;
    const int iTeam = pCharacter->GetTeamNumber() > 0 ? pCharacter->GetTeamNumber() : 1;
    CommandPost* pPost = SpawnManager::Instance()->GetRandomSpawnPoint(iTeam);
    pCharacter->SelectSpawn(iTeam, 0, pPost);
    pCharacter->SetSpawnReady(true);
}

bool ParseNumber(const char* pcText, size_t uLength, double& rdValue)
{
    char acBuffer[64];
    while (uLength && (*pcText == ' ' || *pcText == '\t'))
    {
        ++pcText;
        --uLength;
    }
    while (uLength && (pcText[uLength - 1] == ' ' || pcText[uLength - 1] == '\t'))
    {
        --uLength;
    }
    if (uLength == 0 || uLength >= sizeof(acBuffer))
    {
        return false;
    }
    memcpy(acBuffer, pcText, uLength);
    acBuffer[uLength] = 0;
    char* pcEnd = 0;
    rdValue = strtod(acBuffer, &pcEnd);
    return pcEnd == acBuffer + uLength && _finite(rdValue);
}

unsigned int SplitFields(const char* pcLine, size_t uLength, const char** apcFields, size_t* auLengths,
                         unsigned int uMax)
{
    unsigned int uCount = 0;
    size_t uStart = 0;
    for (size_t i = 0; i <= uLength; ++i)
    {
        if (i == uLength || pcLine[i] == ',')
        {
            if (uCount < uMax)
            {
                apcFields[uCount] = pcLine + uStart;
                auLengths[uCount] = i - uStart;
            }
            ++uCount;
            uStart = i + 1;
        }
    }
    return uCount;
}

void ParseScript(const char* pcPath, double dStepRate)
{
    FILE* pFile = fopen(pcPath, "rb");
    if (!pFile)
    {
        Fail("cannot open the input script", 0);
    }
    char* pcBuffer = (char*)malloc(kMaxFileBytes + 1);
    if (!pcBuffer)
    {
        fclose(pFile);
        Fail("out of memory reading the input script", 0);
    }
    const size_t uBytes = fread(pcBuffer, 1, kMaxFileBytes + 1, pFile);
    fclose(pFile);
    if (uBytes > kMaxFileBytes)
    {
        free(pcBuffer);
        Fail("the input script is larger than 1 MiB", 0);
    }
    pcBuffer[uBytes] = 0;

    bool bHeaderSeen = false;
    bool bFirstContent = true;
    unsigned int uLineNumber = 0;
    size_t uPos = 0;
    while (uPos < uBytes)
    {
        size_t uEnd = uPos;
        while (uEnd < uBytes && pcBuffer[uEnd] != '\n')
        {
            ++uEnd;
        }
        const char* pcLine = pcBuffer + uPos;
        size_t uLength = uEnd - uPos;
        uPos = uEnd + 1;
        ++uLineNumber;
        if (uLength && pcLine[uLength - 1] == '\r')
        {
            --uLength;
        }
        if (uLength == 0)
        {
            continue;
        }
        if (memchr(pcLine, 0, uLength))
        {
            free(pcBuffer);
            Fail("the input script holds a NUL byte", uLineNumber);
        }

        const char* apcFields[8];
        size_t auLengths[8];
        if (pcLine[0] == '#')
        {
            if (!bFirstContent || uLength < 7 || memcmp(pcLine, "#start,", 7) != 0)
            {
                free(pcBuffer);
                Fail("unknown or misplaced directive", uLineNumber);
            }
            if (SplitFields(pcLine, uLength, apcFields, auLengths, 8) != 5)
            {
                free(pcBuffer);
                Fail("#start needs 4 values: x, y, z, yaw", uLineNumber);
            }
            for (unsigned int i = 0; i < 4; ++i)
            {
                double dValue;
                if (!ParseNumber(apcFields[i + 1], auLengths[i + 1], dValue) || fabs(dValue) > kMaxCoordinate)
                {
                    free(pcBuffer);
                    Fail("a #start value is not a finite number in range", uLineNumber);
                }
                sfStart[i] = (float)dValue;
            }
            if (NetGame::IsEnabled())
            {
                free(pcBuffer);
                Fail("#start does not run in a network game", uLineNumber);
            }
            sbHasStart = true;
            bFirstContent = false;
            continue;
        }
        bFirstContent = false;
        if (!bHeaderSeen)
        {
            if (uLength != strlen(kScriptHeader) || memcmp(pcLine, kScriptHeader, uLength) != 0)
            {
                free(pcBuffer);
                Fail("the header row is not the expected column list", uLineNumber);
            }
            bHeaderSeen = true;
            continue;
        }
        if (SplitFields(pcLine, uLength, apcFields, auLengths, 8) != 6)
        {
            free(pcBuffer);
            Fail("a row needs exactly 6 fields", uLineNumber);
        }
        double adValues[6];
        for (unsigned int i = 0; i < 6; ++i)
        {
            if (!ParseNumber(apcFields[i], auLengths[i], adValues[i]))
            {
                free(pcBuffer);
                Fail("a field is not a finite number", uLineNumber);
            }
        }
        if (!(adValues[0] > 0.0 && adValues[0] <= kMaxSeconds))
        {
            free(pcBuffer);
            Fail("seconds must be above 0 and at most 600", uLineNumber);
        }
        if (adValues[5] < 0.0 || adValues[5] > (double)kMaxButtons || adValues[5] != floor(adValues[5]))
        {
            free(pcBuffer);
            Fail("in_buttons must be an integer bit mask below 2^30", uLineNumber);
        }
        if (suRowCount >= kMaxRows)
        {
            free(pcBuffer);
            Fail("the input script has more than 4096 rows", uLineNumber);
        }
        const double dSteps = floor(adValues[0] * dStepRate + 0.5);
        if (dSteps < 1.0)
        {
            free(pcBuffer);
            Fail("a row is shorter than one step", uLineNumber);
        }
        ScriptRow& rRow = saRows[suRowCount++];
        for (unsigned int i = 0; i < 4; ++i)
        {
            rRow.afAxes[i] = (float)adValues[i + 1];
        }
        rRow.uButtons = (unsigned int)adValues[5];
        rRow.uSteps = (unsigned int)dSteps;
        suTotalSteps += rRow.uSteps;
    }
    free(pcBuffer);
    if (!bHeaderSeen || suRowCount == 0)
    {
        Fail("the input script has no header or no rows", 0);
    }
}

EntitySoldier* FindSoldier()
{
    Character* pCharacter = LocalCharacter();
    if (!pCharacter)
    {
        return 0;
    }
    Controllable* pUnit = pCharacter->GetUnit();
    if (!pUnit)
    {
        return 0;
    }
    Entity* pEntity = pUnit->GetEntity();
    if (!pEntity || !pEntity->IsRtti(EntitySoldier::rttiHashEntitySoldier))
    {
        return 0;
    }
    return (EntitySoldier*)pEntity;
}

unsigned int ButtonMask(const EntitySoldier& rSoldier)
{
    unsigned int uMask = 0;
    uMask |= rSoldier.mControlFire[0].IsDown() ? 0x1u : 0u;
    uMask |= rSoldier.mControlSprint.IsDown() ? 0x4u : 0u;
    uMask |= rSoldier.mControlJump.IsDown() ? 0x8u : 0u;
    uMask |= rSoldier.mControlCrouch.IsDown() ? 0x10u : 0u;
    uMask |= rSoldier.mControlSpecialMove.IsDown() ? 0x20000000u : 0u;
    return uMask;
}

void WriteRow(const EntitySoldier& rSoldier, float fDeltaTime)
{
    const PblMatrix& rMatrix = rSoldier.GetMatrix();
    const PblVector3& vPos = rMatrix.GetTranslation();
    const PblVector3& vFront = rMatrix.GetZAxis();
    const PblVector3& vVel = rSoldier.GetVelocity();
    const float fYaw = PblCrtAtan2F(vFront.x, vFront.z);

    PblVector3 vCamPos(0.0f, 0.0f, 0.0f);
    PblVector3 vCamFwd(0.0f, 0.0f, 0.0f);
    PblVector3 vCamUp(0.0f, 0.0f, 0.0f);
    float fTanW = 0.0f;
    float fTanH = 0.0f;
    float fZoom = 0.0f;
    float fAspect = 0.0f;
    CameraManager* pCameras = CameraManager::Instance();
    RedCamera* pCamera = pCameras ? pCameras->GetCamera(0) : 0;
    if (pCamera)
    {
        const PblMatrix& rCam = pCamera->GetMatrix();
        vCamPos = rCam.GetTranslation();
        vCamFwd = PblVector3(0.0f, 0.0f, 0.0f) - rCam.GetZAxis();
        vCamUp = rCam.GetYAxis();
        fTanW = pCamera->_fTanHalfFOVWidth;
        fTanH = pCamera->_fTanHalfFOVHeight;
        fZoom = pCamera->GetZoom();
        fAspect = pCamera->_fUnzoomedTanHalfFOVWidth != 0.0f
                      ? pCamera->_fUnzoomedTanHalfFOVHeight / pCamera->_fUnzoomedTanHalfFOVWidth
                      : 0.0f;
    }

    fprintf(spTrace,
            "%u,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%u,%.9g,%u,%.9g,%.9g,%.9g,%.9g,%u,%.9g,%.9g,"
            "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%u,%.9g\n",
            suStep, sfTime, fDeltaTime, vPos.x, vPos.y, vPos.z, vVel.x, vVel.y, vVel.z, fYaw, rSoldier.mPitchValue,
            rSoldier.mPitchOffset, (unsigned int)rSoldier.mState, rSoldier.mStateTimer,
            (rSoldier.mFlags & EntitySoldier::flags_isGrounded) != 0 ? 1u : 0u, rSoldier.mControlStrafe,
            rSoldier.mControlMove, rSoldier.mControlTurn, rSoldier.mControlPitch, ButtonMask(rSoldier), vCamPos.x,
            vCamPos.y, vCamPos.z, vCamFwd.x, vCamFwd.y, vCamFwd.z, vCamUp.x, vCamUp.y, vCamUp.z, fTanW, fTanH, fZoom,
            DisplayCfg::gDisplay.uiFov, fAspect);
    fflush(spTrace);
}

}

bool SoldierTrace::Init()
{
    if (!gTracePath[0] && !gScriptPath[0])
    {
        return true;
    }
    const bool bNet = NetGame::IsEnabled();
    if (bNet && gTracePath[0])
    {
        Fail("-soldiertrace does not run in a network game", 0);
    }
    if (gScriptPath[0])
    {
        suRowCount = 0;
        suTotalSteps = 0;
        suCursorRow = 0;
        suCursorStep = 0;
        suStep = 0;
        suNextTurn = 0;
        suLastTurn = 0;
        sbCompleteTaken = false;
        for (unsigned int i = 0; i < kTurnRing; ++i)
        {
            saTurnCursor[i].uTurn = 0xFFFFFFFFu;
        }
        sbDone = false;
        sbApplied = false;
        sbSpawnRequested = false;
        sbHasStart = false;
        sbStartTaken = false;
        sbSeenSoldier = false;
        sfTime = 0.0f;
        if (bNet)
        {
            if (netTurnsPerSecond <= 0)
            {
                Fail("-inputscript found no network turn rate", 0);
            }
            ParseScript(gScriptPath, (double)netTurnsPerSecond);
        }
        else
        {
            if (!(g_fFixedRate > 0.0f))
            {
                Fail("-inputscript needs -fixedrate", 0);
            }
            ParseScript(gScriptPath, (double)g_fFixedRate);
        }
    }
    if (gTracePath[0] && !spTrace)
    {
        spTrace = fopen(gTracePath, sbInited ? "ab" : "wb");
        if (!spTrace)
        {
            Fail("cannot open the trace file for writing", 0);
        }
#ifdef OPENSWBF2_TEST
        const char* pcBuild = "Test";
#elif defined(_DEBUG)
        const char* pcBuild = "Debug";
#else
        const char* pcBuild = "Release";
#endif
        fprintf(spTrace, "#meta,%s,%s,%.9g\n%s\n", pcBuild, sizeof(void*) == 8 ? "win64" : "win32", g_fFixedRate,
                kTraceHeader);
        fflush(spTrace);
    }
    sbInited = true;
    return true;
}

bool SoldierTrace::IsScripted()
{
    return gScriptPath[0] != 0;
}

bool SoldierTrace::TakeStart(PblMatrix& rMatrix)
{
    if (!sbInited || !sbHasStart || sbStartTaken)
    {
        return false;
    }
    sbStartTaken = true;
    const PblVector3 vDirection(PblCrtSinF(sfStart[3]), 0.0f, PblCrtCosF(sfStart[3]));
    rMatrix = NormalMatrix(vDirection, PblVector3(0.0f, 1.0f, 0.0f), PblVector3(sfStart[0], sfStart[1], sfStart[2]));
    return true;
}

void SoldierTrace::OverrideInputs(ProcessedInputs& rInputs)
{
    rInputs.Clear();
    sbApplied = false;
    if (!sbInited || sbDone)
    {
        return;
    }
    if (!FindSoldier())
    {
        if (!NetGame::IsEnabled())
        {
            RequestSpawn();
        }
        return;
    }
    const ScriptRow& rRow = saRows[suCursorRow];
    for (unsigned int i = 0; i < 4; ++i)
    {
        rInputs.mFloatInputs[i] = rRow.afAxes[i];
    }
    rInputs.bits.mBoolInputs = rRow.uButtons;
    sbApplied = true;
}

void SoldierTrace::OnSubmit(ProcessedInputs& rInputs, unsigned int uTurn)
{
    if (sbInited)
    {
        if (uTurn < suNextTurn)
        {
            if (suNextTurn - uTurn > kTurnRing && suStep > 0)
            {
                Fail("the client turn number went back by more turns than the input script keeps", 0);
            }
            for (unsigned int u = uTurn; u < suNextTurn; ++u)
            {
                const TurnCursor& rKept = saTurnCursor[u % kTurnRing];
                if (rKept.uTurn == u)
                {
                    suCursorRow = rKept.uRow;
                    suCursorStep = rKept.uRowStep;
                    suStep = rKept.uStep;
                    break;
                }
            }
        }
        TurnCursor& rCursor = saTurnCursor[uTurn % kTurnRing];
        rCursor.uTurn = uTurn;
        rCursor.uRow = suCursorRow;
        rCursor.uRowStep = suCursorStep;
        rCursor.uStep = suStep;
        suNextTurn = uTurn + 1;
        sbDone = suStep >= suTotalSteps;
    }
    OverrideInputs(rInputs);
    if (!sbApplied)
    {
        return;
    }
    sbApplied = false;
    sbSpawnRequested = false;
    ++suStep;
    if (++suCursorStep >= saRows[suCursorRow].uSteps)
    {
        suCursorStep = 0;
        ++suCursorRow;
    }
    if (suStep >= suTotalSteps)
    {
        sbDone = true;
        suLastTurn = uTurn;
    }
}

bool SoldierTrace::TakeComplete(unsigned int uHostTurns)
{
    if (!sbInited || !sbDone || sbCompleteTaken || suLastTurn >= uHostTurns)
    {
        return false;
    }
    sbCompleteTaken = true;
    return true;
}

void SoldierTrace::UpdateSpawn()
{
    if (!sbInited || sbDone || GameLoop::IsGameOver())
    {
        return;
    }
    Character* pCharacter = LocalCharacter();
    if (!pCharacter || pCharacter->GetUnit())
    {
        return;
    }
    if (sbSpawnRequested && NetGame::GetSpawnSelectCount(0) == siSpawnSelectCount)
    {
        return;
    }
    SpawnDisplay* pDisplay = SpawnDisplay::Instance(0);
    if (!pDisplay || NetGame::IsSpawnSelectPending(0))
    {
        return;
    }
    if (pDisplay->IsSelectingTeam())
    {
        pDisplay->AcceptSide(3);
        pDisplay->mMode = SpawnDisplay::eSPAWNDISPLAY;
        return;
    }
    if (pDisplay->IsWaitingForTeam())
    {
        return;
    }
    const int iTeam = NetGame::GetStartTeam(pCharacter->GetPlayerId());
    NetGame::SelectSpawn(0, iTeam, 0, 0);
    pCharacter->SelectSpawn(iTeam, 0, 0);
    sbSpawnRequested = true;
    siSpawnSelectCount = NetGame::GetSpawnSelectCount(0);
}

bool SoldierTrace::OnTurn(float fDeltaTime)
{
    if (!sbInited || sbDone)
    {
        return false;
    }
    const EntitySoldier* pSoldier = FindSoldier();
    if (!pSoldier && sbSeenSoldier && gScriptPath[0])
    {
        Fail("the player soldier was lost", 0);
    }
    if (!pSoldier || (gScriptPath[0] && !sbApplied))
    {
        sbApplied = false;
        return false;
    }
    sbSeenSoldier = true;
    sfTime += fDeltaTime;
    if (spTrace)
    {
        WriteRow(*pSoldier, fDeltaTime);
    }
    ++suStep;
    sbApplied = false;
    if (!gScriptPath[0])
    {
        return false;
    }
    if (++suCursorStep >= saRows[suCursorRow].uSteps)
    {
        suCursorStep = 0;
        ++suCursorRow;
    }
    if (suStep < suTotalSteps)
    {
        return false;
    }
    sbDone = true;
    if (spTrace)
    {
        fclose(spTrace);
        spTrace = 0;
    }
    return true;
}
