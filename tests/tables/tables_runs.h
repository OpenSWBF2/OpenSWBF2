#pragma once
#include <string>
#include <vector>

#include "tables/tables_build.h"
#include "tables/tables_readers.h"

namespace Tables
{

FileText ReadDataFile(const std::string& sPath);
std::vector<std::string> ListDataFolder(const std::string& sDir);
std::vector<CaseLog> RunCases(const std::string& sSmokeDir);

}
