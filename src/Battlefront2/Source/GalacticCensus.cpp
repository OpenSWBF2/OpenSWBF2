#include <windows.h>
#include <psapi.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "GalacticCensus.h"
#include "GalacticText.h"

#include "CommandLine.h"
#include "FocLua.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAla.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocDds.h"
#include "EawFL/FocFont.h"
#include "EawFL/FocInstall.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocTed.h"
#include "EawFL/FocText.h"
#include "EawFL/FocVfs.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "RedEngineFL/Util/RedLog.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H

namespace
{
const size_t kHeaderBytes = 16;
const unsigned int kTedMarkers = 1024;

size_t suEawBytes;
size_t suEawPeak;
size_t suDbBytes;
unsigned int suRefusals;

void LogSink(const char* pcFmt, const char* pcLine)
{
    RedLog::Write(RedLog::LogEaw, RedLog::Inform, pcFmt, 0, "%s", pcLine);
}

void* CountingAlloc(size_t uSize)
{
    if (uSize > SIZE_MAX - kHeaderBytes)
    {
        return 0;
    }
    char* p = (char*)malloc(uSize + kHeaderBytes);
    if (!p)
    {
        return 0;
    }
    *(size_t*)p = uSize;
    suEawBytes += uSize;
    if (suEawBytes > suEawPeak)
    {
        suEawPeak = suEawBytes;
    }
    return p + kHeaderBytes;
}

void CountingFree(void* p)
{
    char* const pBlock = (char*)p - kHeaderBytes;
    suEawBytes -= *(size_t*)pBlock;
    free(pBlock);
}

bool MountRoot(const char* pcInstall, const char* pcName)
{
    if (!FocVfs::MountUnder(pcInstall, pcName))
    {
        LOG(LogEaw, Error, "census mount %s: failed", pcName);
        return false;
    }
    const FocVfs::RootCounts* pCounts = FocVfs::Counts(FocVfs::RootCount() - 1);
    suRefusals += pCounts->uRefused;
    LOG(LogEaw, Inform, "census mount %s: archives %u skipped %u keys %u loose %u refused %u", pcName,
        pCounts->uArchives, pCounts->uSkipped, pCounts->uKeys, pCounts->uLoose, pCounts->uRefused);
    return true;
}

void LogNumbers(const char* pcWhat, const char* pcText)
{
    float afValues[8];
    const unsigned int uCount = pcText ? FocNumbers::ParseFloatList(pcText, afValues, 8) : 0;
    char acLine[256];
    int iLen = _snprintf(acLine, sizeof(acLine), "census xml %s \"%s\": %u values", pcWhat, pcText ? pcText : "", uCount);
    for (unsigned int i = 0; i < uCount && iLen > 0 && (size_t)iLen < sizeof(acLine); ++i)
    {
        iLen += _snprintf(acLine + iLen, sizeof(acLine) - iLen, " %g", afValues[i]);
    }
    acLine[sizeof(acLine) - 1] = 0;
    LOG(LogEaw, Inform, "%s", acLine);
}

void LoadXml()
{
    const size_t uBefore = suEawBytes;
    if (!FocDatabase::Load())
    {
        _exit(5);
    }
    const FocDatabase::Stats& kStats = FocDatabase::GetStats();
    suDbBytes = suEawBytes - uBefore;
    suRefusals += kStats.uRefused;
    LOG(LogEaw, Inform,
        "census xml: files %u retried %u refused %u listed missing %u objects %u variants %u missing parents %u "
        "cycles %u nodes %u strings %u db %Iu KB",
        kStats.uFiles + kStats.uRefused, kStats.uRetried, kStats.uRefused, kStats.uListedMissing, kStats.uObjects,
        kStats.uVariants, kStats.uMissingParents, kStats.uCycles, kStats.uNodes, kStats.uStrings,
        (suEawBytes - uBefore) / 1024);
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    LogNumbers("Camera_Stop_Left", FocDatabase::Get(uConstants, "Camera_Stop_Left"));
    LogNumbers("Camera_FX_Manager_Letterbox_Height",
               FocDatabase::Get(uConstants, "Camera_FX_Manager_Letterbox_Height"));
    const FocDatabase::Object uLines = FocDatabase::Find(FocDatabase::TradeRouteLines, "Default");
    const FocDatabase::Node uEnemy = FocDatabase::Sub(uLines, "Settings_For_Faction", 1);
    const FocDatabase::Node uColor = FocDatabase::NodeChild(uEnemy, "Color_Zoomed_In");
    LogNumbers("TradeRouteLine Default Enemy Color_Zoomed_In",
               uColor != FocDatabase::kNone ? FocDatabase::NodeText(uColor) : 0);
}

void LogCampaign(const char* pcLabel, const FocCampaign::Start& kStart)
{
    const char* pcHome = "-";
    unsigned int uOwned = 0;
    unsigned int uDiscovered = 0;
    unsigned int uRoutesDiscovered = 0;
    const bool* const abDiscovered = kStart.uLocal < kStart.uPlayers ? kStart.akPlayers[kStart.uLocal].abDiscovered : 0;
    for (unsigned int r = 0; abDiscovered && r < kStart.uRoutes; ++r)
    {
        uRoutesDiscovered += abDiscovered[kStart.akRoutes[r].uA] && abDiscovered[kStart.akRoutes[r].uB] ? 1 : 0;
    }
    const char* const pcFaction =
        kStart.uFaction != FocDatabase::kNone ? FocDatabase::Name(kStart.uFaction) : "-";
    if (kStart.uLocal < kStart.uPlayers)
    {
        const FocCampaign::Player& kPlayer = kStart.akPlayers[kStart.uLocal];
        if (kPlayer.iHome >= 0)
        {
            pcHome = FocDatabase::Name(kStart.akPlanets[kPlayer.iHome].uType);
        }
        for (unsigned int i = 0; i < kStart.uPlanets; ++i)
        {
            const char* const pcOwner = kStart.akPlanets[i].pcOwner;
            uOwned += (pcOwner && _stricmp(pcOwner, pcFaction) == 0) ? 1 : 0;
            uDiscovered += kPlayer.abDiscovered[i] ? 1 : 0;
        }
    }
    LOG(LogEaw, Inform,
        "%s %s: planets %u routes %u home %s faction %s players %u owned %u discovered %u routes discovered %u",
        pcLabel, FocDatabase::Name(kStart.uCampaign), kStart.uPlanets, kStart.uRoutes, pcHome, pcFaction,
        kStart.uPlayers, uOwned, uDiscovered, uRoutesDiscovered);
}

void CensusCampaigns()
{
    FocCampaign::Start* const pStart = (FocCampaign::Start*)EawAlloc(sizeof(FocCampaign::Start));
    if (!pStart)
    {
        LOG(LogEaw, Error, "census campaign: out of memory");
        _exit(5);
    }
    if (!FocCampaign::Find(gEawCampaign, gEawFaction, pStart))
    {
        _exit(5);
    }
    LogCampaign("census campaign", *pStart);
    for (unsigned int i = 0; i < pStart->uPlanets; ++i)
    {
        const FocCampaign::Planet& kPlanet = pStart->akPlanets[i];
        const bool bDiscovered =
            pStart->uLocal < pStart->uPlayers && pStart->akPlayers[pStart->uLocal].abDiscovered[i];
        LOG(LogEaw, Inform, "census campaign planet %s: pos %g %g %g owner %s%s%s", FocDatabase::Name(kPlanet.uType),
            kPlanet.afPos[0], kPlanet.afPos[1], kPlanet.afPos[2], kPlanet.pcOwner ? kPlanet.pcOwner : "-",
            kPlanet.bBackground ? " background" : "", bDiscovered ? " discovered" : "");
    }
    if (FocCampaign::FirstConquest(pStart))
    {
        LogCampaign("census first conquest", *pStart);
    }
    const unsigned int uCount = FocDatabase::Count(FocDatabase::Campaigns);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (FocCampaign::Build(FocDatabase::At(FocDatabase::Campaigns, i), pStart))
        {
            LogCampaign("campaign", *pStart);
        }
    }
    EawFree(pStart);
}

void CensusTed()
{
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    FocTed::Marker* const pMarkers = (FocTed::Marker*)EawAlloc(sizeof(FocTed::Marker) * kTedMarkers);
    const char** const ppcMaps = (const char**)EawAlloc(sizeof(const char*) * (uTypes ? uTypes : 1));
    if (!pMarkers || !ppcMaps)
    {
        LOG(LogEaw, Error, "census ted: no memory for the maps of %u types", uTypes);
        _exit(5);
    }
    unsigned int uMaps = 0;
    unsigned int uMarkers = 0;
    unsigned int uRefused = 0;
    for (unsigned int i = 0; i < uTypes; ++i)
    {
        const FocDatabase::Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        char acMap[160];
        FocNumbers::Trim(FocDatabase::Get(uType, "Land_Tactical_Map"), acMap, sizeof(acMap));
        if (!acMap[0])
        {
            continue;
        }
        bool bSeen = false;
        for (unsigned int m = 0; m < uMaps && !bSeen; ++m)
        {
            char acSeen[160];
            FocNumbers::Trim(ppcMaps[m], acSeen, sizeof(acSeen));
            bSeen = _stricmp(acSeen, acMap) == 0;
        }
        if (bSeen)
        {
            continue;
        }
        ppcMaps[uMaps++] = FocDatabase::Get(uType, "Land_Tactical_Map");
        unsigned int uCount = 0;
        unsigned int uDropped = 0;
        float afExtent[2];
        if (!FocTed::ReadMarkers(acMap, pMarkers, kTedMarkers, &uCount, afExtent, &uDropped))
        {
            ++uRefused;
            ++suRefusals;
            LOG(LogEaw, Error, "census ted %s: refused", acMap);
            continue;
        }
        uMarkers += uCount;
        LOG(LogEaw, Inform, "census ted %s: markers %u dropped %u extent %g %g", acMap, uCount, uDropped, afExtent[0],
            afExtent[1]);
    }
    LOG(LogEaw, Inform, "census ted: maps %u markers %u refused %u", uMaps, uMarkers, uRefused);
    EawFree((void*)ppcMaps);
    EawFree(pMarkers);
}

void LogText(const char* pcKey)
{
    unsigned int uLength = 0;
    const wchar_t* const pcValue = FocText::Find(pcKey, &uLength);
    char acValue[256];
    acValue[0] = 0;
    if (pcValue)
    {
        const int iBytes = WideCharToMultiByte(CP_UTF8, 0, pcValue, (int)uLength, acValue, sizeof(acValue) - 1, 0, 0);
        acValue[iBytes > 0 ? iBytes : 0] = 0;
    }
    LOG(LogEaw, Inform, "census text %s: %s%s%s", pcKey, pcValue ? "\"" : "", pcValue ? acValue : "missing",
        pcValue ? "\"" : "");
}

void CensusText()
{
    const eGAMELANGUAGE eLanguage = RedLocalizeDB::GetLanguageID();
    const unsigned int uLanguage = FocText::FromGameLanguage(eLanguage);
    LOG(LogEaw, Inform, "census language %d -> %s", (int)eLanguage, FocText::LanguageName(uLanguage));
    const size_t uBefore = suEawBytes;
    if (!FocText::Load(uLanguage))
    {
        _exit(5);
    }
    LOG(LogEaw, Inform, "census text: entries %u records %u duplicates %u language %s fallback %s db %Iu KB",
        FocText::Count(), FocText::Records(), FocText::Duplicates(), FocText::LanguageName(FocText::Language()),
        FocText::FellBack() ? "yes" : "no", (suEawBytes - uBefore) / 1024);
    LogText("TEXT_PLANET_CORUSCANT");
    const FocDatabase::Object uCoruscant = FocDatabase::Find(FocDatabase::GameObjects, "Coruscant");
    const char* const pcTextId = uCoruscant != FocDatabase::kNone ? FocDatabase::Get(uCoruscant, "Text_ID") : 0;
    if (pcTextId)
    {
        LogText(pcTextId);
    }
}

void CensusFonts(const char* pcRoot)
{
    const size_t uBefore = suEawBytes;
    if (!FocFont::Load(pcRoot))
    {
        _exit(5);
    }
    LOG(LogEaw, Inform, "census font: faces %u from %s carved %Iu KB", FocFont::Count(), FocFont::Exe(),
        (suEawBytes - uBefore) / 1024);
    FT_Library pLibrary = 0;
    const size_t uFtStart = suEawBytes;
    if (FT_New_Library(GalacticText::FreeTypeMemory(), &pLibrary) != 0)
    {
        LOG(LogEaw, Error, "census font: FT_New_Library failed");
        _exit(5);
    }
    FT_Add_Default_Modules(pLibrary);
    const size_t uLibrary = suEawBytes;
    size_t uLargest = 0;
    bool bOk = true;
    for (unsigned int i = 0; i < FocFont::Count(); ++i)
    {
        const FocFont::Face& kFace = FocFont::At(i);
        FT_Face pFace = 0;
        const FT_Error iError =
            FT_New_Memory_Face(pLibrary, kFace.pData, (FT_Long)kFace.uSize, 0, &pFace);
        if (iError != 0)
        {
            LOG(LogEaw, Error, "census font %s: FT_New_Memory_Face error %d", kFace.acName, iError);
            bOk = false;
            continue;
        }
        if (suEawBytes - uLibrary > uLargest)
        {
            uLargest = suEawBytes - uLibrary;
        }
        LOG(LogEaw, Inform,
            "census font %s: %Iu bytes at 0x%Ix%s family \"%s\" style \"%s\" units per em %u glyphs %ld",
            kFace.acName, kFace.uSize, kFace.uExeOffset, kFace.bFromVfs ? " replaced from the vfs" : "",
            pFace->family_name ? pFace->family_name : "", pFace->style_name ? pFace->style_name : "",
            (unsigned int)pFace->units_per_EM, (long)pFace->num_glyphs);
        FT_Done_Face(pFace);
    }
    LOG(LogEaw, Inform, "census font: freetype on the eaw allocator, library %Iu KB, largest open face %Iu KB",
        (uLibrary - uFtStart) / 1024, uLargest / 1024);
    FT_Done_Library(pLibrary);
    if (!bOk)
    {
        _exit(5);
    }
}

struct TextureCounts
{
    unsigned int auSource[FocDds::SourceCount];
    unsigned int uFiles;
    unsigned int uCubes;
    unsigned int uMips;
    unsigned int uOverChain;
    unsigned int uRefused;
    unsigned int uMtd;
    unsigned int uMtdRefused;
    unsigned int uMtdEntries;
    unsigned int uMtdDuplicates;
    unsigned int uMtdOutside;
};

void VisitTexture(const char* pcKey, size_t, void* pUser)
{
    TextureCounts& kCounts = *(TextureCounts*)pUser;
    ++kCounts.uFiles;
    FocDds::Image kImage;
    if (!FocDds::Load(pcKey, &kImage, 0, 0))
    {
        ++kCounts.uRefused;
        return;
    }
    ++kCounts.auSource[kImage.eSource];
    kCounts.uCubes += kImage.uFaces == 6 ? 1 : 0;
    kCounts.uMips += kImage.uLevels > 1 ? 1 : 0;
    kCounts.uOverChain += kImage.uDeclaredLevels > kImage.uLevels ? 1 : 0;
    FocDds::Free(&kImage);
}

void VisitAtlas(const char* pcKey, size_t, void* pUser)
{
    TextureCounts& kCounts = *(TextureCounts*)pUser;
    ++kCounts.uMtd;
    FocMtd::Atlas kAtlas;
    if (!FocMtd::Load(pcKey, &kAtlas))
    {
        ++kCounts.uMtdRefused;
        return;
    }
    kCounts.uMtdEntries += kAtlas.uCount;
    kCounts.uMtdDuplicates += kAtlas.uRecords - kAtlas.uCount;
    char acTexture[MAX_PATH];
    FocDds::Image kImage;
    if (!FocDds::Load(kAtlas.acTexture, &kImage, acTexture, sizeof(acTexture)))
    {
        ++kCounts.uMtdRefused;
        FocMtd::Free(&kAtlas);
        return;
    }
    unsigned int uOutside = 0;
    for (unsigned int i = 0; i < kAtlas.uCount; ++i)
    {
        const FocMtd::Entry& kEntry = kAtlas.pEntries[i];
        if ((unsigned __int64)kEntry.uX + kEntry.uWidth > kImage.uWidth ||
            (unsigned __int64)kEntry.uY + kEntry.uHeight > kImage.uHeight)
        {
            ++uOutside;
        }
    }
    kCounts.uMtdOutside += uOutside;
    LOG(LogEaw, Inform, "census texture %s: %u entries (%u records) on %s %ux%u, %u outside", pcKey, kAtlas.uCount,
        kAtlas.uRecords, acTexture, kImage.uWidth, kImage.uHeight, uOutside);
    FocDds::Free(&kImage);
    FocMtd::Free(&kAtlas);
}

void CensusTextures()
{
    TextureCounts kCounts = {};
    const char* const pcFolder = "Data\\Art\\Textures\\";
    FocVfs::ForEach(pcFolder, ".DDS", VisitTexture, &kCounts);
    FocVfs::ForEach(pcFolder, ".TGA", VisitTexture, &kCounts);
    FocVfs::ForEach(pcFolder, ".MTD", VisitAtlas, &kCounts);
    LOG(LogEaw, Inform,
        "census texture: files %u dxt1 %u dxt3 %u dxt5 %u dds rgb %u tga %u bmp %u cubes %u with mips %u "
        "over chain %u refused %u mtd %u entries %u duplicates %u outside %u refused %u",
        kCounts.uFiles, kCounts.auSource[FocDds::SourceDxt1], kCounts.auSource[FocDds::SourceDxt3],
        kCounts.auSource[FocDds::SourceDxt5], kCounts.auSource[FocDds::SourceDdsRgb],
        kCounts.auSource[FocDds::SourceTga], kCounts.auSource[FocDds::SourceBmp], kCounts.uCubes, kCounts.uMips,
        kCounts.uOverChain, kCounts.uRefused, kCounts.uMtd, kCounts.uMtdEntries, kCounts.uMtdDuplicates,
        kCounts.uMtdOutside, kCounts.uMtdRefused);
    suRefusals += kCounts.uRefused + kCounts.uMtdRefused;
    const char* const pcPointer = "Data\\Art\\Textures\\DEFAULTPOINTER_00.TGA";
    char acKey[MAX_PATH];
    FocDds::Image kImage;
    if (!FocDds::Load(pcPointer, &kImage, acKey, sizeof(acKey)))
    {
        _exit(5);
    }
    LOG(LogEaw, Inform, "census texture %s: resolves to %s, format 0x%08x %ux%u levels %u", pcPointer, acKey,
        kImage.uFormat, kImage.uWidth, kImage.uHeight, kImage.uLevels);
    FocDds::Free(&kImage);
}

struct ModelCounts
{
    unsigned int uFiles;
    unsigned int uRefused;
    unsigned int uParticles;
    unsigned int uEmitters;
    unsigned int uBones;
    unsigned int uMeshes;
    unsigned int uSubs;
    unsigned int uLights;
    unsigned int uProxies;
    unsigned int uAltMeshes;
    unsigned int uAnims;
    unsigned int uAnimRefused;
    unsigned int uTracks;
    unsigned int uBound;
    unsigned int uPartly;
    unsigned int uUnbound;
    unsigned int uNoModel;
    size_t uLargest;
};

void VisitModel(const char* pcKey, size_t uSize, void* pUser)
{
    ModelCounts& kCounts = *(ModelCounts*)pUser;
    ++kCounts.uFiles;
    FocAlo::Model kModel;
    if (!FocAlo::Load(pcKey, &kModel))
    {
        ++kCounts.uRefused;
        return;
    }
    kCounts.uLargest = uSize > kCounts.uLargest ? uSize : kCounts.uLargest;
    kCounts.uParticles += kModel.bParticle ? 1 : 0;
    kCounts.uEmitters += kModel.uEmitters;
    kCounts.uBones += kModel.uBones;
    kCounts.uMeshes += kModel.uMeshes;
    kCounts.uSubs += kModel.uSubs;
    kCounts.uLights += kModel.uLights;
    kCounts.uProxies += kModel.uProxies;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        kCounts.uAltMeshes += FocAlo::MeshAlt(kModel, i) >= 0 ? 1 : 0;
    }
    FocAlo::Free(&kModel);
}

bool ModelOfAnim(const char* pcKey, char* acModel, size_t uSize)
{
    const size_t uKey = strlen(pcKey);
    if (uKey < 4 || uKey >= uSize)
    {
        return false;
    }
    memcpy(acModel, pcKey, uKey - 4);
    size_t uEnd = uKey - 4;
    while (uEnd > 0 && acModel[uEnd - 1] >= '0' && acModel[uEnd - 1] <= '9')
    {
        --uEnd;
    }
    if (uEnd > 0 && acModel[uEnd - 1] == '_')
    {
        --uEnd;
    }
    for (;;)
    {
        size_t uCut = uEnd;
        while (uCut > 0 && acModel[uCut - 1] != '_' && acModel[uCut - 1] != '\\')
        {
            --uCut;
        }
        if (uCut == 0 || acModel[uCut - 1] != '_')
        {
            return false;
        }
        uEnd = uCut - 1;
        if (uEnd + 5 > uSize)
        {
            return false;
        }
        memcpy(acModel + uEnd, ".ALO", 5);
        if (FocVfs::Exists(acModel))
        {
            return true;
        }
    }
}

void VisitAnim(const char* pcKey, size_t, void* pUser)
{
    ModelCounts& kCounts = *(ModelCounts*)pUser;
    ++kCounts.uAnims;
    FocAla::Anim kAnim;
    if (!FocAla::Load(pcKey, &kAnim))
    {
        ++kCounts.uAnimRefused;
        return;
    }
    kCounts.uTracks += kAnim.uTracks;
    char acModel[MAX_PATH];
    FocAlo::Model kModel;
    if (!ModelOfAnim(pcKey, acModel, sizeof(acModel)) || !FocAlo::Load(acModel, &kModel))
    {
        ++kCounts.uNoModel;
        LOG(LogEaw, Inform, "census model %s: no model found by its name", pcKey);
        FocAla::Free(&kAnim);
        return;
    }
    int* const aiBones = (int*)EawAlloc((size_t)kAnim.uTracks * sizeof(int) + 1);
    const unsigned int uBound = aiBones ? FocAla::Bind(kAnim, kModel, aiBones) : 0;
    EawFree(aiBones);
    if (uBound == kAnim.uTracks)
    {
        ++kCounts.uBound;
    }
    else if (uBound > 0)
    {
        ++kCounts.uPartly;
    }
    else
    {
        ++kCounts.uUnbound;
    }
    if (uBound != kAnim.uTracks)
    {
        LOG(LogEaw, Inform, "census model %s: %u of %u tracks bind to %s (%u bones)", pcKey, uBound, kAnim.uTracks,
            acModel, kModel.uBones);
    }
    FocAlo::Free(&kModel);
    FocAla::Free(&kAnim);
}

unsigned int CensusModels()
{
    ModelCounts kCounts = {};
    FocVfs::ForEach("", ".ALO", VisitModel, &kCounts);
    FocVfs::ForEach("", ".ALA", VisitAnim, &kCounts);
    LOG(LogEaw, Inform,
        "census model: alo %u refused %u particle %u emitters %u bones %u meshes %u submeshes %u lights %u "
        "proxies %u alt meshes %u largest %Iu KB",
        kCounts.uFiles, kCounts.uRefused, kCounts.uParticles, kCounts.uEmitters, kCounts.uBones, kCounts.uMeshes,
        kCounts.uSubs, kCounts.uLights, kCounts.uProxies, kCounts.uAltMeshes, kCounts.uLargest / 1024);
    LOG(LogEaw, Inform, "census model: ala %u refused %u tracks %u bound %u partly %u unbound %u no model %u",
        kCounts.uAnims, kCounts.uAnimRefused, kCounts.uTracks, kCounts.uBound, kCounts.uPartly, kCounts.uUnbound,
        kCounts.uNoModel);
    suRefusals += kCounts.uRefused + kCounts.uAnimRefused;
    return kCounts.uFiles;
}

struct ScriptCounts
{
    char acGameData[MAX_PATH];
    char acCorruption[MAX_PATH];
    unsigned int uFiles;
    unsigned int uGameData;
    unsigned int uCorruption;
    unsigned int uSource;
    unsigned int uBytecode;
    size_t uBytes;
};

bool StartsNoCase(const char* pcText, const char* pcPrefix)
{
    return _strnicmp(pcText, pcPrefix, strlen(pcPrefix)) == 0;
}

void VisitScript(const char* pcKey, size_t uSize, void* pUser)
{
    ScriptCounts& kCounts = *(ScriptCounts*)pUser;
    ++kCounts.uFiles;
    kCounts.uBytes += uSize;
    char acWhere[MAX_PATH];
    if (FocVfs::Where(pcKey, acWhere, sizeof(acWhere)))
    {
        kCounts.uGameData += StartsNoCase(acWhere, kCounts.acGameData) ? 1 : 0;
        kCounts.uCorruption += StartsNoCase(acWhere, kCounts.acCorruption) ? 1 : 0;
    }
    size_t uRead = 0;
    unsigned char* const pData = (unsigned char*)FocVfs::Read(pcKey, &uRead);
    if (pData && uRead > 0 && pData[0] == 0x1B)
    {
        ++kCounts.uBytecode;
    }
    else if (pData)
    {
        ++kCounts.uSource;
    }
    FocVfs::Free(pData);
}

unsigned int CensusScripts(const char* pcRoot)
{
    ScriptCounts kCounts = {};
    _snprintf(kCounts.acGameData, sizeof(kCounts.acGameData) - 1, "%s\\GameData\\", pcRoot);
    _snprintf(kCounts.acCorruption, sizeof(kCounts.acCorruption) - 1, "%s\\corruption\\", pcRoot);
    FocVfs::ForEach("Data\\Scripts\\", ".LUA", VisitScript, &kCounts);
    LOG(LogEaw, Inform, "census script: files %u gamedata %u corruption %u source %u bytecode %u size %Iu KB",
        kCounts.uFiles, kCounts.uGameData, kCounts.uCorruption, kCounts.uSource, kCounts.uBytecode,
        kCounts.uBytes / 1024);
    return kCounts.uFiles;
}

struct LoadCounts
{
    unsigned int uRoot;
    unsigned int uFiles;
    unsigned int uCompiled;
    unsigned int uRefused;
    unsigned int uRun;
    unsigned int uErrors;
    unsigned int uBudget;
    unsigned int uDefs;
    unsigned int uDefsErrors;
    unsigned int uDefsBudget;
};

void VisitLoad(const char* pcKey, size_t, void* pUser)
{
    LoadCounts& kCounts = *(LoadCounts*)pUser;
    ++kCounts.uFiles;
    size_t uSize = 0;
    void* const pData = FocVfs::ReadInRoot(kCounts.uRoot, pcKey, &uSize);
    if (!pData)
    {
        ++kCounts.uErrors;
        return;
    }
    const int iInstance = FocLua::NewInstance(pcKey);
    if (!iInstance)
    {
        ++kCounts.uErrors;
        FocVfs::Free(pData);
        return;
    }
    const FocLua::Result kRun = FocLua::RunChunk(iInstance, pcKey, pData, uSize);
    FocVfs::Free(pData);
    kCounts.uRefused += kRun.bRefused ? 1 : 0;
    kCounts.uCompiled += kRun.bCompiled ? 1 : 0;
    kCounts.uRun += kRun.bCompiled && kRun.iStatus == 0 ? 1 : 0;
    kCounts.uBudget += kRun.bBudget ? 1 : 0;
    kCounts.uErrors += !kRun.bRefused && kRun.iStatus != 0 && !kRun.bBudget ? 1 : 0;
    if (kRun.bCompiled)
    {
        const FocLua::Result kDefs = FocLua::CallGlobal(iInstance, "Base_Definitions");
        if (!kDefs.bMissing)
        {
            ++kCounts.uDefs;
            kCounts.uDefsBudget += kDefs.bBudget ? 1 : 0;
            kCounts.uDefsErrors += kDefs.iStatus != 0 && !kDefs.bBudget ? 1 : 0;
        }
    }
    FocLua::CloseInstance(iInstance);
}

void CensusLoad()
{
    if (!FocLua::Open())
    {
        LOG(LogEaw, Error, "census foclua: FoC Lua unavailable: %s", FocLua::Cause());
        _exit(5);
    }
    for (unsigned int r = 0; r < FocVfs::RootCount(); ++r)
    {
        LoadCounts kCounts = {};
        kCounts.uRoot = r;
        FocVfs::ForEachInRoot(r, "Data\\Scripts\\", ".LUA", VisitLoad, &kCounts);
        const char* const pcPath = FocVfs::RootPath(r);
        const char* const pcSlash = strrchr(pcPath, '\\');
        LOG(LogEaw, Inform,
            "census foclua %s: files %u compiled %u refused %u run %u errors %u budget %u defs %u defs errors %u "
            "defs budget %u",
            pcSlash ? pcSlash + 1 : pcPath, kCounts.uFiles, kCounts.uCompiled, kCounts.uRefused, kCounts.uRun,
            kCounts.uErrors, kCounts.uBudget, kCounts.uDefs, kCounts.uDefsErrors, kCounts.uDefsBudget);
    }
    FocLua::Close();
}

const unsigned int kMaxShaders = 64;
const unsigned int kMaxScanModels = 256;

struct ShaderEntry
{
    char acName[96];
    unsigned int uModels;
    unsigned int uSubs;
    const char* pcUi;
};

struct ShaderScan
{
    ShaderEntry akShaders[kMaxShaders];
    unsigned int uShaders;
    char aacModels[kMaxScanModels][96];
    unsigned int uModels;
};

ShaderEntry* AddShader(ShaderScan& kScan, const char* pcName)
{
    for (unsigned int i = 0; i < kScan.uShaders; ++i)
    {
        if (_stricmp(kScan.akShaders[i].acName, pcName) == 0)
        {
            return &kScan.akShaders[i];
        }
    }
    if (kScan.uShaders == kMaxShaders)
    {
        LOG(LogEaw, Error, "census shaders: more than %u shaders, %s dropped", kMaxShaders, pcName);
        return 0;
    }
    ShaderEntry& kEntry = kScan.akShaders[kScan.uShaders++];
    memset(&kEntry, 0, sizeof(kEntry));
    strncpy(kEntry.acName, pcName, sizeof(kEntry.acName) - 1);
    return &kEntry;
}

void AddModel(ShaderScan& kScan, const char* pcName)
{
    if (!pcName || !pcName[0])
    {
        return;
    }
    for (unsigned int i = 0; i < kScan.uModels; ++i)
    {
        if (_stricmp(kScan.aacModels[i], pcName) == 0)
        {
            return;
        }
    }
    if (kScan.uModels == kMaxScanModels || strlen(pcName) >= sizeof(kScan.aacModels[0]))
    {
        LOG(LogEaw, Error, "census shaders: model %s dropped", pcName);
        return;
    }
    strcpy(kScan.aacModels[kScan.uModels++], pcName);
}

bool ShaderKey(const FocAlo::Text& kShader, char* acName, size_t uSize)
{
    if (!FocAlo::Copy(kShader, acName, uSize))
    {
        return false;
    }
    char* const pcDot = strrchr(acName, '.');
    if (pcDot && (_stricmp(pcDot, ".FX") == 0 || _stricmp(pcDot, ".FXO") == 0))
    {
        *pcDot = 0;
    }
    for (char* pc = acName; *pc; ++pc)
    {
        *pc = (char)toupper((unsigned char)*pc);
        *pc = *pc == '/' ? '\\' : *pc;
    }
    return true;
}

void ScanModel(ShaderScan& kScan, const char* pcName, unsigned int* puIdle, unsigned int* puIdleBound)
{
    char acKey[MAX_PATH];
    FocAlo::Model kModel;
    if (!FocAlo::Resolve(pcName, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "census shaders model %s: not loaded", pcName);
        ++suRefusals;
        return;
    }
    bool abSeen[kMaxShaders] = {};
    unsigned int uAlts = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        const int iAlt = FocAlo::MeshAlt(kModel, i);
        uAlts = (iAlt >= 0 && (unsigned int)iAlt < 32) ? (uAlts | (1u << iAlt)) : uAlts;
    }
    for (unsigned int i = 0; i < kModel.uSubs; ++i)
    {
        char acShader[96];
        if (!kModel.pSubs[i].bMaterial || !ShaderKey(kModel.pSubs[i].kShader, acShader, sizeof(acShader)))
        {
            continue;
        }
        ShaderEntry* const pEntry = AddShader(kScan, acShader);
        if (!pEntry)
        {
            continue;
        }
        ++pEntry->uSubs;
        const unsigned int uIndex = (unsigned int)(pEntry - kScan.akShaders);
        if (!abSeen[uIndex])
        {
            abSeen[uIndex] = true;
            ++pEntry->uModels;
        }
    }
    char acIdle[MAX_PATH];
    FocAla::Anim kIdle;
    unsigned int uBound = 0;
    bool bIdle = false;
    if (FocAla::Key(pcName, "IDLE", 0, acIdle, sizeof(acIdle)) && FocVfs::Exists(acIdle) && FocAla::Load(acIdle, &kIdle))
    {
        bIdle = true;
        int* const aiBones = (int*)EawAlloc((size_t)kIdle.uTracks * sizeof(int) + 1);
        uBound = aiBones ? FocAla::Bind(kIdle, kModel, aiBones) : 0;
        EawFree(aiBones);
        ++*puIdle;
        *puIdleBound += uBound == kIdle.uTracks ? 1 : 0;
        LOG(LogEaw, Inform, "census shaders model %s: idle %s frames %u tracks %u bound %u", pcName, acIdle,
            kIdle.uFrames, kIdle.uTracks, uBound);
        FocAla::Free(&kIdle);
    }
    LOG(LogEaw, Inform, "census shaders model %s: %s meshes %u submeshes %u alt mask 0x%x particle %s%s", pcName, acKey,
        kModel.uMeshes, kModel.uSubs, uAlts, kModel.bParticle ? "yes" : "no", bIdle ? "" : " no idle");
    FocAlo::Free(&kModel);
}

void AddUiShader(ShaderScan& kScan, const char* pcShader, const char* pcPiece, bool bData)
{
    if (!bData)
    {
        LOG(LogEaw, Error, "census shaders ui %s: its data entry is missing", pcPiece);
        return;
    }
    ShaderEntry* const pEntry = AddShader(kScan, pcShader);
    if (pEntry && !pEntry->pcUi)
    {
        pEntry->pcUi = pcPiece;
    }
}

bool IsNotDrawn(const char* pcShader)
{
    char acLower[96];
    strncpy(acLower, pcShader, sizeof(acLower) - 1);
    acLower[sizeof(acLower) - 1] = 0;
    _strlwr(acLower);
    return strstr(acLower, "collision") || strstr(acLower, "shadowvolume") || strstr(acLower, "lightvisualize") ||
           strstr(acLower, "meshheat");
}

void CensusShaders()
{
    static const char* const kapcPorted[] = {"PLANET",           "MESHALPHA",          "MESHADDITIVE",
                                             "MESHGLOSS",        "MESHBUMPCOLORIZE",   "MESHADDITIVEVCOLOR",
                                             "ENGINE\\PRIMADDITIVE", "ENGINE\\PRIMALPHA"};
    const unsigned int uPorted = sizeof(kapcPorted) / sizeof(kapcPorted[0]);
    ShaderScan* const pScan = (ShaderScan*)EawAlloc(sizeof(ShaderScan));
    if (!pScan)
    {
        LOG(LogEaw, Error, "census shaders: out of memory");
        _exit(5);
    }
    memset(pScan, 0, sizeof(*pScan));
    unsigned int uPlanets = 0;
    const unsigned int uObjects = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const FocDatabase::Object uObject = FocDatabase::At(FocDatabase::GameObjects, i);
        if (_stricmp(FocDatabase::Element(uObject), "Planet") != 0)
        {
            continue;
        }
        ++uPlanets;
        AddModel(*pScan, FocDatabase::Get(uObject, "Galactic_Model_Name"));
        AddModel(*pScan, FocDatabase::Get(uObject, "Destroyed_Galactic_Model_Name"));
    }
    const FocDatabase::Object uCore = FocDatabase::Find(FocDatabase::GameObjects, "Galaxy_Core_Art_Model");
    const char* const pcCoreModel = uCore != FocDatabase::kNone ? FocDatabase::Get(uCore, "Galactic_Model_Name") : 0;
    LOG(LogEaw, Inform, "census shaders: planet objects %u, Galaxy_Core_Art_Model is <%s> with model %s", uPlanets,
        uCore != FocDatabase::kNone ? FocDatabase::Element(uCore) : "missing", pcCoreModel ? pcCoreModel : "-");
    AddModel(*pScan, pcCoreModel);
    AddModel(*pScan, "w_planet_select_neutral.alo");
    unsigned int uIdle = 0;
    unsigned int uIdleBound = 0;
    for (unsigned int i = 0; i < pScan->uModels; ++i)
    {
        ScanModel(*pScan, pScan->aacModels[i], &uIdle, &uIdleBound);
    }
    unsigned int auModes[3] = {};
    const unsigned int uLines = FocDatabase::Count(FocDatabase::TradeRouteLines);
    for (unsigned int i = 0; i < uLines; ++i)
    {
        const FocDatabase::Object uLine = FocDatabase::At(FocDatabase::TradeRouteLines, i);
        const unsigned int uBlocks = FocDatabase::CountSubs(uLine, "Settings_For_Faction");
        for (unsigned int b = 0; b < uBlocks; ++b)
        {
            const FocDatabase::Node uMode =
                FocDatabase::NodeChild(FocDatabase::Sub(uLine, "Settings_For_Faction", b), "Render_Mode");
            const char* pcMode = uMode != FocDatabase::kNone ? FocDatabase::NodeText(uMode) : 0;
            pcMode = (pcMode && pcMode[0]) ? pcMode : "ADDITIVE";
            const unsigned int uKind = _stricmp(pcMode, "ADDITIVE") == 0 ? 0 : _stricmp(pcMode, "ALPHA") == 0 ? 1 : 2;
            ++auModes[uKind];
            if (uKind == 2)
            {
                LOG(LogEaw, Error, "census shaders route line %s: Render_Mode %s has no port", FocDatabase::Name(uLine),
                    pcMode);
            }
        }
    }
    LOG(LogEaw, Inform, "census shaders route lines: %u styles additive %u alpha %u other %u", uLines, auModes[0],
        auModes[1], auModes[2]);
    AddUiShader(*pScan, "ENGINE\\PRIMADDITIVE", "route lines", auModes[0] > 0);
    if (auModes[1] > 0)
    {
        AddUiShader(*pScan, "ENGINE\\PRIMALPHA", "route lines", true);
    }
    AddUiShader(*pScan, "ENGINE\\PRIMALPHA", "text", FocFont::Count() > 0);
    const bool bIcons = FocVfs::Exists("Data\\Art\\Textures\\MT_COMMANDBAR.MTD");
    AddUiShader(*pScan, "ENGINE\\PRIMALPHA", "mtd icons", bIcons);
    AddUiShader(*pScan, "ENGINE\\PRIMADDITIVE", "mtd icons", bIcons);
    const unsigned int uPointers = FocDatabase::Count(FocDatabase::MousePointers);
    LOG(LogEaw, Inform, "census shaders ui cursor: %u mouse pointers, hardware cursor, no effect", uPointers);
    unsigned int uMissing = 0;
    unsigned int uNotDrawn = 0;
    unsigned int uHave = 0;
    for (unsigned int i = 0; i < pScan->uShaders; ++i)
    {
        const ShaderEntry& kEntry = pScan->akShaders[i];
        char acFxo[MAX_PATH];
        _snprintf(acFxo, sizeof(acFxo) - 1, "Data\\Art\\Shaders\\%s.FXO", kEntry.acName);
        acFxo[sizeof(acFxo) - 1] = 0;
        bool bPorted = false;
        for (unsigned int p = 0; p < uPorted; ++p)
        {
            bPorted = bPorted || _stricmp(kapcPorted[p], kEntry.acName) == 0;
        }
        const bool bSkip = IsNotDrawn(kEntry.acName);
        const char* const pcState = bPorted ? "ported" : bSkip ? "not drawn" : "MISSING";
        uHave += bPorted ? 1 : 0;
        uNotDrawn += !bPorted && bSkip ? 1 : 0;
        uMissing += !bPorted && !bSkip ? 1 : 0;
        LOG(LogEaw, Inform, "census shader %s: models %u submeshes %u%s%s fxo %s %s", kEntry.acName, kEntry.uModels,
            kEntry.uSubs, kEntry.pcUi ? " ui " : "", kEntry.pcUi ? kEntry.pcUi : "",
            FocVfs::Exists(acFxo) ? "yes" : "no", pcState);
    }
    char acUnused[256];
    acUnused[0] = 0;
    for (unsigned int p = 0; p < uPorted; ++p)
    {
        bool bUsed = false;
        for (unsigned int i = 0; i < pScan->uShaders; ++i)
        {
            bUsed = bUsed || _stricmp(kapcPorted[p], pScan->akShaders[i].acName) == 0;
        }
        if (!bUsed)
        {
            strncat(acUnused, " ", sizeof(acUnused) - strlen(acUnused) - 1);
            strncat(acUnused, kapcPorted[p], sizeof(acUnused) - strlen(acUnused) - 1);
        }
    }
    LOG(LogEaw, Inform,
        "census shaders: models %u idle %u idle bound %u set %u ported %u not drawn %u missing %u unused ports%s",
        pScan->uModels, uIdle, uIdleBound, pScan->uShaders, uHave, uNotDrawn, uMissing, acUnused[0] ? acUnused : " none");
    EawFree(pScan);
}
}

void GalacticCensus::Init()
{
    EawSetLogSink(LogSink);
    EawSetAllocator(CountingAlloc, CountingFree);
}

void GalacticCensus::CensusStep(const char* pcName)
{
    PROCESS_MEMORY_COUNTERS kCounters = {};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &kCounters, sizeof(kCounters));
    LOG(LogEaw, Inform, "census step %s: pagefile %Iu KB peak %Iu KB eaw %Iu KB eaw peak %Iu KB", pcName,
        kCounters.PagefileUsage / 1024, kCounters.PeakPagefileUsage / 1024, suEawBytes / 1024, suEawPeak / 1024);
}

void GalacticCensus::Run(bool bHeadless)
{
    const char* const pcRoot = FocInstall::Root();
    if (!pcRoot)
    {
        LOG(LogEaw, Error, "eawgc: no FoC install found");
        _exit(3);
    }
    if (!bHeadless)
    {
        return;
    }
    LOG(LogEaw, Inform, "census campaign %s faction %s root %s", gEawCampaign, gEawFaction[0] ? gEawFaction : "-",
        pcRoot);
    CensusStep("install");
    if (!MountRoot(pcRoot, "GameData") || !MountRoot(pcRoot, "corruption"))
    {
        _exit(5);
    }
    char acWhere[MAX_PATH];
    const char* const pcSplash = "Data/Art/Textures/splash.dds";
    LOG(LogEaw, Inform, "census mount %s: %Iu bytes from %s", pcSplash, FocVfs::Size(pcSplash),
        FocVfs::Where(pcSplash, acWhere, sizeof(acWhere)) ? acWhere : "nowhere");
    const char* const pcConstants = "Data\\XML\\GameConstants.xml";
    size_t uConstants = 0;
    char* const pcText = (char*)FocVfs::Read(pcConstants, &uConstants);
    LOG(LogEaw, Inform, "census mount %s: read %Iu bytes from %s, starts %.5s", pcConstants, uConstants,
        FocVfs::Where(pcConstants, acWhere, sizeof(acWhere)) ? acWhere : "nowhere", pcText ? pcText : "");
    FocVfs::Free(pcText);
    CensusStep("mount");
    LoadXml();
    CensusStep("xml");
    CensusCampaigns();
    CensusStep("campaign");
    CensusTed();
    CensusStep("ted");
    CensusText();
    CensusStep("text");
    CensusFonts(pcRoot);
    CensusStep("font");
    CensusTextures();
    CensusStep("texture");
    const unsigned int uModels = CensusModels();
    CensusStep("model");
    const unsigned int uScripts = CensusScripts(pcRoot);
    CensusLoad();
    CensusStep("script");
    CensusShaders();
    CensusStep("shaders");
    unsigned int uArchives = 0;
    for (unsigned int i = 0; i < FocVfs::RootCount(); ++i)
    {
        uArchives += FocVfs::Counts(i)->uArchives;
    }
    const FocDatabase::Stats& kStats = FocDatabase::GetStats();
    PROCESS_MEMORY_COUNTERS kCounters = {};
    K32GetProcessMemoryInfo(GetCurrentProcess(), &kCounters, sizeof(kCounters));
    LOG(LogEaw, Inform,
        "census totals: archives %u xml %u scripts %u models %u refusals %u db %Iu KB peak %Iu KB pagefile peak %Iu KB",
        uArchives, kStats.uFiles + kStats.uRefused, uScripts, uModels, suRefusals, suDbBytes / 1024,
        suEawPeak / 1024, kCounters.PeakPagefileUsage / 1024);
    LOG(LogEaw, Inform, "census done");
    _exit(0);
}
