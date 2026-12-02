#pragma once
#include <string>
#include <vector>

#include "tables/tables_build.h"
#include "tables/tables_readers.h"

namespace Tables
{

struct MemDiffResult
{
    int iExit;
    std::vector<std::string> kLines;
};

MemDiffResult MemDiff(const std::vector<CaseLog>& kA, const std::vector<CaseLog>& kB);

}
