#pragma once

namespace FocUiLog
{
enum Page
{
    kLog,
    kHistory,
    kTech,
    kSummary
};

void Build();
void Release();
void Open(Page ePage);
void Close();
bool IsOpen();
Page Current();
void Update(float fSeconds);
int Dialog();
void ShowTree(bool bSpace);
void ShowSummary(unsigned int uCategory);
void BuildPages();
const char* PageDialog(Page ePage, bool bSpace, unsigned int uCategory);
bool CombinedTree();
void ReleasePages();
void FillHistory(int iDialog);
void FillTech(int iDialog, bool bSpace);
void FillSummary(int iDialog, unsigned int uCategory);
void UpdatePages(unsigned int uFrame);
bool OpenPlanetInfo(unsigned int uPlanet);
void ClosePlanetInfo();
bool PlanetInfoOpen();
int AdvisorAlpha();
double AdvisorDelay();
unsigned int AdvisorPending();
const wchar_t* AdvisorText();
unsigned int Archived();
const wchar_t* ArchiveDate(unsigned int u);
const wchar_t* ArchiveText(unsigned int u);
unsigned int ArchiveRgba(unsigned int u);
}
