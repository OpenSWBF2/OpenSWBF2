#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "harness/gamerun.h"
#include "game/game_cases.h"
#include "game/standard_case.h"
#include "testutil.h"

namespace
{

const char* const kRecordFile = "backend-record.txt";

std::vector<std::string> SplitLines(const std::string& sText)
{
    std::vector<std::string> kLines;
    size_t uStart = 0;
    while (uStart < sText.size())
    {
        size_t uEnd = sText.find('\n', uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sText.size();
        }
        std::string sLine = sText.substr(uStart, uEnd - uStart);
        if (!sLine.empty() && sLine[sLine.size() - 1] == '\r')
        {
            sLine.erase(sLine.size() - 1);
        }
        kLines.push_back(sLine);
        uStart = uEnd + 1;
    }
    return kLines;
}

bool StartsWith(const std::string& sText, const char* pcPrefix)
{
    return sText.compare(0, strlen(pcPrefix), pcPrefix) == 0;
}

struct RecordCase
{
    std::string sName;
    std::string sGroup;
    std::string sKind;
    bool bBackoff;
};

std::vector<std::string> Words(const std::string& sLine)
{
    std::vector<std::string> kWords;
    size_t uAt = 0;
    while (uAt < sLine.size())
    {
        const size_t uStart = sLine.find_first_not_of(" \t", uAt);
        if (uStart == std::string::npos)
        {
            break;
        }
        size_t uEnd = sLine.find_first_of(" \t", uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sLine.size();
        }
        kWords.push_back(sLine.substr(uStart, uEnd - uStart));
        uAt = uEnd;
    }
    return kWords;
}

bool ReadCases(std::vector<RecordCase>& kCases, std::string& sError)
{
    std::string sText;
    if (!ReadRepoText("tests\\game\\backend_record_cases.txt", sText))
    {
        sError = "cannot read tests\\game\\backend_record_cases.txt";
        return false;
    }
    const std::vector<std::string> kLines = SplitLines(sText);
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        const std::vector<std::string> kWords = Words(kLines[i]);
        if (kWords.empty())
        {
            continue;
        }
        if (kWords.size() < 3 || kWords.size() > 4 || (kWords[2] != "unscripted" && kWords[2] != "scripted") ||
            (kWords.size() == 4 && kWords[3] != "backoff"))
        {
            sError = "backend_record_cases.txt line " + std::to_string(i + 1) +
                     " is not '<case> <group> <kind> [backoff]'";
            return false;
        }
        RecordCase kCase = {kWords[0], kWords[1], kWords[2], kWords.size() == 4};
        kCases.push_back(kCase);
    }
    return true;
}

bool RequestValue(const std::string& sRequest, const char* pcKey, std::string& sValue)
{
    const std::string sKey = std::string(pcKey) + ":";
    size_t uStart = 0;
    while (uStart < sRequest.size())
    {
        size_t uEnd = sRequest.find(',', uStart);
        if (uEnd == std::string::npos)
        {
            uEnd = sRequest.size();
        }
        const std::string sItem = sRequest.substr(uStart, uEnd - uStart);
        if (sItem.compare(0, sKey.size(), sKey) == 0)
        {
            sValue = sItem.substr(sKey.size());
            return true;
        }
        uStart = uEnd + 1;
    }
    return false;
}

bool RecordCaseNames(std::vector<std::string>& kParams, std::string& sError)
{
    std::vector<RecordCase> kCases;
    if (!ReadCases(kCases, sError))
    {
        return false;
    }
    std::string sKind;
    const bool bKind = RequestValue(RunnerParam(), "kind", sKind);
    if (bKind && sKind != "unscripted" && sKind != "scripted")
    {
        sError = "kind: must be unscripted or scripted";
        return false;
    }
    for (size_t i = 0; i < kCases.size(); ++i)
    {
        if (!bKind || kCases[i].sKind == sKind)
        {
            kParams.push_back(kCases[i].sName);
        }
    }
    return true;
}

bool ReadText(const std::string& sPath, std::string& sText)
{
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile)
    {
        return false;
    }
    char acBuf[4096];
    size_t uRead;
    while ((uRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
    {
        sText.append(acBuf, uRead);
    }
    fclose(pFile);
    return true;
}

bool MakeFolders(const std::string& sDir)
{
    for (size_t i = 1; i <= sDir.size(); ++i)
    {
        if (i == sDir.size() || sDir[i] == '\\' || sDir[i] == '/')
        {
            CreateDirectoryA(sDir.substr(0, i).c_str(), 0);
        }
    }
    const DWORD uAttr = GetFileAttributesA(sDir.c_str());
    return uAttr != INVALID_FILE_ATTRIBUTES && (uAttr & FILE_ATTRIBUTE_DIRECTORY);
}

bool WriteText(const std::string& sPath, const std::string& sText)
{
    FILE* pFile = fopen(sPath.c_str(), "wb");
    if (!pFile)
    {
        return false;
    }
    const bool bWritten = fwrite(sText.data(), 1, sText.size(), pFile) == sText.size();
    return fclose(pFile) == 0 && bWritten;
}

std::string FullFolder(const std::string& sDir)
{
    char acFull[MAX_PATH];
    const DWORD uLength = GetFullPathNameA(sDir.c_str(), MAX_PATH, acFull, 0);
    std::string sFull = uLength > 0 && uLength < MAX_PATH ? std::string(acFull, uLength) : sDir;
    for (size_t i = 0; i < sFull.size(); ++i)
    {
        if (sFull[i] == '/')
        {
            sFull[i] = '\\';
        }
    }
    while (sFull.size() > 3 && sFull[sFull.size() - 1] == '\\')
    {
        sFull.erase(sFull.size() - 1);
    }
    return sFull;
}

bool SameFolder(const std::string& sA, const std::string& sB)
{
    return _stricmp(FullFolder(sA).c_str(), FullFolder(sB).c_str()) == 0;
}

bool IsFrameLine(const std::string& sLine)
{
    return StartsWith(sLine, "frame ");
}

bool IsResetFailedFrame(const std::string& sLine)
{
    const std::string sMark = " reset-failed";
    return IsFrameLine(sLine) && sLine.size() > sMark.size() &&
           sLine.compare(sLine.size() - sMark.size(), sMark.size(), sMark) == 0;
}

size_t FirstResetFailed(const std::vector<std::string>& kLines)
{
    for (size_t i = 1; i < kLines.size(); ++i)
    {
        if (IsResetFailedFrame(kLines[i]))
        {
            return i;
        }
    }
    return 0;
}

std::vector<std::string> NormalTail(const std::vector<std::string>& kLines, size_t uFrom)
{
    std::vector<std::string> kTail;
    for (size_t i = uFrom; i < kLines.size(); ++i)
    {
        std::string sLine = kLines[i];
        if (IsFrameLine(sLine))
        {
            const size_t uNumberEnd = sLine.find(' ', 6);
            sLine = "frame" + (uNumberEnd == std::string::npos ? std::string() : sLine.substr(uNumberEnd));
            if (!kTail.empty() && kTail.back() == sLine)
            {
                continue;
            }
        }
        kTail.push_back(sLine);
    }
    return kTail;
}

bool SameLines(const std::vector<std::string>& kRecord, size_t uRecordFrom, size_t uRecordTo,
               const std::vector<std::string>& kReference, size_t uReferenceFrom, size_t uReferenceTo,
               const char* pcPart, std::string& sWhy)
{
    size_t uRecord = uRecordFrom;
    size_t uReference = uReferenceFrom;
    for (; uRecord < uRecordTo && uReference < uReferenceTo; ++uRecord, ++uReference)
    {
        if (kRecord[uRecord] != kReference[uReference])
        {
            sWhy = std::string(pcPart) + ": first difference at record line " + std::to_string(uRecord + 1) +
                   ", reference line " + std::to_string(uReference + 1) + ": record '" + kRecord[uRecord] +
                   "', reference '" + kReference[uReference] + "'";
            return false;
        }
    }
    if (uRecord != uRecordTo || uReference != uReferenceTo)
    {
        sWhy = std::string(pcPart) + ": the record has " + std::to_string(uRecordTo - uRecordFrom) +
               " lines and the reference " + std::to_string(uReferenceTo - uReferenceFrom) +
               "; they agree up to record line " + std::to_string(uRecord) + ", then " +
               (uRecord < uRecordTo ? "the record continues with '" + kRecord[uRecord] + "'"
                                    : "the reference continues with '" + kReference[uReference] + "'");
        return false;
    }
    return true;
}

size_t CountFrames(const std::vector<std::string>& kLines, bool bResetFailedOnly)
{
    size_t uCount = 0;
    for (size_t i = 1; i < kLines.size(); ++i)
    {
        if (bResetFailedOnly ? IsResetFailedFrame(kLines[i]) : IsFrameLine(kLines[i]))
        {
            ++uCount;
        }
    }
    return uCount;
}

bool SameCount(const std::vector<std::string>& kRecord, const std::vector<std::string>& kReference,
               bool bResetFailedOnly, std::string& sWhy)
{
    const size_t uRecord = CountFrames(kRecord, bResetFailedOnly);
    const size_t uReference = CountFrames(kReference, bResetFailedOnly);
    if (uRecord != uReference)
    {
        const char* pcWhat = bResetFailedOnly ? " reset-failed frame lines" : " frame lines";
        sWhy = "prefix case: the record has " + std::to_string(uRecord) + pcWhat + " and the reference " +
               std::to_string(uReference);
        return false;
    }
    return true;
}

bool CompareRecord(const std::vector<std::string>& kRecord, const std::vector<std::string>& kReference,
                   bool bPrefix, std::string& sWhy)
{
    if (kReference.empty() || !StartsWith(kReference[0], "backend "))
    {
        sWhy = "the reference is not a backend record: its first line is not a backend header";
        return false;
    }
    if (!bPrefix)
    {
        return SameLines(kRecord, 1, kRecord.size(), kReference, 1, kReference.size(), "whole record", sWhy);
    }
    const size_t uRecordCut = FirstResetFailed(kRecord);
    const size_t uReferenceCut = FirstResetFailed(kReference);
    if (uRecordCut == 0 || uReferenceCut == 0)
    {
        sWhy = std::string("prefix case: ") + (uRecordCut == 0 ? "the record" : "the reference") +
               " has no frame line marked reset-failed";
        return false;
    }
    if (!SameCount(kRecord, kReference, false, sWhy) || !SameCount(kRecord, kReference, true, sWhy))
    {
        return false;
    }
    if (!SameLines(kRecord, 1, uRecordCut + 1, kReference, 1, uReferenceCut + 1, "prefix", sWhy))
    {
        return false;
    }
    const std::vector<std::string> kRecordTail = NormalTail(kRecord, uRecordCut + 1);
    const std::vector<std::string> kReferenceTail = NormalTail(kReference, uReferenceCut + 1);
    return SameLines(kRecordTail, 0, kRecordTail.size(), kReferenceTail, 0, kReferenceTail.size(),
                     "normalised tail (line numbers count from the tail)", sWhy);
}

}

COMPLEX_TEST_CASE_NAMED(FBackendRecordTest2, "Game::BackendRecord", "[ProductFilter][Standard][OnRequest]",
                        RecordCaseNames)
{
    if (!GameRun::HasInGameTests())
    {
        HarnessError("the backend recorder is in Test and Asan builds only");
    }
    std::string sWriteDir;
    std::string sCompareDir;
    const bool bWrite = RequestValue(GameRun::Request(), "write", sWriteDir);
    const bool bCompare = RequestValue(GameRun::Request(), "compare", sCompareDir);
    if (bWrite && bCompare && SameFolder(sWriteDir, sCompareDir))
    {
        HarnessError("write: and compare: name the same folder, so the write would replace the reference");
    }
    std::vector<RecordCase> kCases;
    std::string sError;
    if (!ReadCases(kCases, sError))
    {
        HarnessError(sError.c_str());
    }
    const std::string sCase = GameRun::Param();
    const RecordCase* pCase = 0;
    for (size_t i = 0; i < kCases.size() && !pCase; ++i)
    {
        pCase = kCases[i].sName == sCase ? &kCases[i] : 0;
    }
    if (!pCase)
    {
        HarnessError(("backend_record_cases.txt has no case '" + sCase + "'").c_str());
    }
    GameRun kRun(("record-" + sCase).c_str());
    if (pCase->sGroup == "standard")
    {
        GeoStandardSetup(kRun);
    }
    else if (pCase->sGroup == "sm3floor")
    {
        Sm3FloorSetup(kRun);
    }
    else if (pCase->sGroup == "crash")
    {
        CrashCaseSetup(kRun, sCase.c_str());
    }
    else
    {
        HarnessError(("backend record case " + sCase + " names the unknown group " + pCase->sGroup).c_str());
    }
    kRun.AddArg("-backendrecord");
    kRun.KeepWorkerFile(kRecordFile);
    kRun.Start();
    kRun.Wait();
    const std::string sRecord = ReadRunFile(kRun, kRecordFile);
    const std::vector<std::string> kRecord = SplitLines(sRecord);
    REQUIRE_MESSAGE((!kRecord.empty() && StartsWith(kRecord[0], "backend ")),
                    sCase << ": the run wrote no record with a backend header");
    if (bCompare)
    {
        std::string sReference;
        REQUIRE_MESSAGE(ReadText(sCompareDir + "\\" + sCase + ".txt", sReference),
                        "cannot read " << sCompareDir << "\\" << sCase << ".txt");
        std::string sWhy;
        CHECK_MESSAGE(CompareRecord(kRecord, SplitLines(sReference), pCase->bBackoff, sWhy), sCase << ": " << sWhy);
    }
    if (bWrite)
    {
        REQUIRE_MESSAGE(kRun.Result().Passed, sCase << ": the run failed, so no record is written");
        REQUIRE_MESSAGE(MakeFolders(sWriteDir), "cannot create " << sWriteDir);
        CHECK_MESSAGE(WriteText(sWriteDir + "\\" + sCase + ".txt", sRecord),
                      "cannot write " << sWriteDir << "\\" << sCase << ".txt");
    }
}

TEST_CASE_NAMED(FBackendRecordTest1, "Game::Standard::backend-record-sanity", "[ProductFilter][Standard]")
{
    const char* const pcName = "backend-record-sanity";
    GameRun kRun(pcName);
    kRun.AddArg(StandardArgs(pcName, std::string("geo1c_con ") + StandardTail(false) + " -soakturns 1 -backendrecord"));
    kRun.KeepWorkerFile(kRecordFile);
    AddStandardTests(kRun);
    kRun.Start();
    kRun.Wait();
    CheckStandardRun(kRun, pcName, 1);
    const std::vector<std::string> kLines = SplitLines(ReadRunFile(kRun, kRecordFile));
    REQUIRE_MESSAGE(!kLines.empty(), "the run wrote no " << kRecordFile);
    CHECK_MESSAGE(StartsWith(kLines[0], "backend "), "the first line is not the backend header: " << kLines[0]);
    bool bClear = false;
    bool bPresent = false;
    for (size_t i = 1; i < kLines.size(); ++i)
    {
        bClear = bClear || (StartsWith(kLines[i], "Clear 7 ") && kLines[i].find(" 1 0 = 0x") != std::string::npos);
        bPresent = bPresent || StartsWith(kLines[i], "Present = 0x");
    }
    CHECK_MESSAGE(bClear, "no Clear line with the BeginFrame arguments and a return code");
    CHECK_MESSAGE(bPresent, "no Present line with a return code");
}

TEST_CASE_NAMED(FBackendRecordTest3, "Unit::BackendRecord::a back-off case compares its frame and reset-failed counts",
                "[EngineFilter]")
{
    const std::vector<std::string> kReference = {"backend RedBackendD3D9", "Clear 7 0 1 0 = 0x00000000",
                                                 "frame 1 aaaa", "frame 2 bbbb reset-failed", "frame 3 cccc",
                                                 "frame 4 cccc", "frame 5 eeee reset-failed", "frame 6 ffff",
                                                 "frame 7 ffff", "frame 8 ffff"};
    std::string sWhy;
    const std::vector<std::string> kShifted = {"backend RedBackendNull", "Clear 7 0 1 0 = 0x00000000",
                                               "frame 1 aaaa", "frame 2 bbbb reset-failed", "frame 3 cccc",
                                               "frame 4 eeee reset-failed", "frame 5 ffff", "frame 6 ffff",
                                               "frame 7 ffff", "frame 8 ffff"};
    CHECK_MESSAGE(CompareRecord(kShifted, kReference, true, sWhy), sWhy);

    const std::vector<std::string> kShort = {"backend RedBackendNull", "Clear 7 0 1 0 = 0x00000000",
                                             "frame 1 aaaa", "frame 2 bbbb reset-failed", "frame 3 cccc",
                                             "frame 4 eeee reset-failed", "frame 5 ffff"};
    sWhy.clear();
    CHECK(!CompareRecord(kShort, kReference, true, sWhy));
    CHECK(sWhy.find("frame") != std::string::npos);

    const std::vector<std::string> kMoreResets = {"backend RedBackendNull", "Clear 7 0 1 0 = 0x00000000",
                                                  "frame 1 aaaa", "frame 2 bbbb reset-failed", "frame 3 cccc",
                                                  "frame 4 eeee reset-failed", "frame 5 eeee reset-failed",
                                                  "frame 6 ffff", "frame 7 ffff", "frame 8 ffff"};
    sWhy.clear();
    CHECK(!CompareRecord(kMoreResets, kReference, true, sWhy));
    CHECK(sWhy.find("reset-failed") != std::string::npos);
}

TEST_CASE_NAMED(FBackendRecordTest4, "Unit::BackendRecord::a reference that is not a backend record fails the compare",
                "[EngineFilter]")
{
    const std::vector<std::string> kRecord = {"backend RedBackendNull", "Present = 0x00000000"};
    const std::vector<std::string> kReference = {"Clear 7 0 1 0 = 0x00000000", "Present = 0x00000000"};
    std::string sWhy;
    CHECK(!CompareRecord(kRecord, kReference, false, sWhy));
    CHECK(sWhy.find("not a backend record") != std::string::npos);
    sWhy.clear();
    CHECK(!CompareRecord(kRecord, kReference, true, sWhy));
    CHECK(sWhy.find("not a backend record") != std::string::npos);
}

TEST_CASE_NAMED(FBackendRecordTest5, "Unit::BackendRecord::an empty reference fails the compare without reading past it",
                "[EngineFilter]")
{
    const std::vector<std::string> kRecord = {"backend RedBackendNull"};
    const std::vector<std::string> kReference;
    std::string sWhy;
    CHECK(!CompareRecord(kRecord, kReference, false, sWhy));
    CHECK(sWhy.find("not a backend record") != std::string::npos);
}
