#pragma once
#include <map>
#include <string>
#include <vector>

#include "tables/tables_readers.h"

namespace Tables
{

struct TableVerdict
{
    bool bOk;
    bool bThrown;
    std::string sLine;
    std::vector<std::string> kProblems;
};

std::string VerdictText(const TableVerdict& kVerdict);

typedef std::map<std::string, std::vector<std::string> > KeyedRows;

bool ReadKeyed(const FileText& kText, const std::string& sName, const std::string& sDir, int iKeyCols, bool bOffThread,
               const std::string& sSkipRx, KeyedRows& kRows, std::string& sWhy);

TableVerdict CompareTable(const std::string& sLabel, const std::string& sName, int iKeyCols, bool bOffThread,
                          const std::string& sSkipRx, const std::string& sBaseDir, const FileText& kBase,
                          const std::string& sTablesDir, const FileText& kNew);
TableVerdict CompareTableBytes(const std::string& sLabel, const std::string& sName, const std::string& sBaseDir,
                               const FileText& kBase, const std::string& sTablesDir, const FileText& kNew);

struct CompareInput
{
    std::string sPlatform;
    std::string sBaseX86;
    std::string sBaseX64;
    std::string sTables;
    RepoTextFn fnRead;
};

std::string BaselineDirFor(const std::string& sName, const CompareInput& kIn);
std::vector<TableVerdict> CompareMode(ReaderKind eKind, const CompareInput& kIn);
TableVerdict CompareEntry(const Reader& kReader, const CompareInput& kIn);
bool ModeFailed(const std::vector<TableVerdict>& kVerdicts);

}
