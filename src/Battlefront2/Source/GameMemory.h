#pragma once

namespace GameMemory
{

const unsigned int kArenaSize = sizeof(void*) == 8 ? 0x54E2160 : 0x4000000;
const unsigned int kApplicationHeapSize = sizeof(void*) == 8 ? 0x1560010 : 0xF40000;
const unsigned int kGamespyHeapSize = 0x200000;
const unsigned int kLuaHeapSize = sizeof(void*) == 8 ? 0x1570000 : 0x1000000;
const unsigned int kLuaGcReserve = 0x40000;
const unsigned int kArtistHeapSize = 0x2000;
const unsigned int kTempLoadBlockSize = 0x200000;
const unsigned int kTempLoadHeapSize = 0x1FFF00;
const unsigned int kHeapAlignment = 0x10;
const unsigned int kLuaHeapAlignment = 4;
const unsigned int kHeapStartAlignment = 0x40;

void InitApplicationMemory(char* pStart, char* pEnd);

void BuildHeaps(bool bMission);

void BuildGalacticHeaps();

void ReleaseTempHeap();

bool CreateFocLuaHeap();

void DestroyFocLuaHeap(bool bReport);

extern int ApplicationHeap;
extern int GamespyHeap;
extern int RunTimeHeap;
extern int TempLoadHeap;
extern int LuaHeap;
extern int ArtistHeap;
extern int TEMP_GamespyHeap;
extern int EawDataHeap;
extern int FocLuaHeap;
}
