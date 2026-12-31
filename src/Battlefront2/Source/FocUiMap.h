#pragma once

#include <stdio.h>

namespace FocUiMap
{
void Build();
void Release();
bool Open(unsigned int uPlanet);
void Close();
bool IsOpen();
bool RadarAnchor(float afRect[4], float afOrigin[2]);
void Update(float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton);
void Pointer(float fX, float fY, bool bReleased);
bool Dragging();
void CancelDrag();
typedef void (*Writer)(FILE* pFile, const char* pcText);
void Dump(FILE* pFile, Writer pfnStr);
}
