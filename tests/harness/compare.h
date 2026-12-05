#pragma once
#include <string>
#include <vector>

std::vector<std::string> MarkerLines(const std::string& sLog, const char* pcMarker);
std::string LastMarkerLine(const std::string& sLog, const char* pcMarker);
bool FindTableRow(const std::string& sTable, const char* pcSection, const std::string& sName, std::string& sRow);
bool CompareDigestRow(const std::string& sLog, const std::string& sRow, std::string& sWhy);
bool HasDigestTrace(const std::string& sLog, unsigned int uTurn);
bool CheckHeapHeadroom(const std::string& sLog, std::string& sWhy);
bool HasArgWord(const std::string& sArgs, const std::string& sArg);

bool CheckMissionClass(const std::string& sClass, unsigned int uTurns, unsigned int uSoakTurns, unsigned int uCap,
                       std::string& sWhy);
bool StandardTurnsOk(unsigned int uTurns, unsigned int uSoak, unsigned int uCap, std::string& sWhy);
bool ProgressCovers(bool bHasProgress, unsigned int uTurns, unsigned int uMissionTurns, unsigned int uSimTurns,
                    std::string& sWhy);
bool CheckHeapCaps(const std::string& sLog, const std::string& sCaps, std::string& sWhy);
