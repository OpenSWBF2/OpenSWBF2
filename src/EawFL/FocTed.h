#pragma once

namespace FocTed
{
struct Marker
{
    unsigned int uObjectId;
    unsigned int uTypeCrc;
    float fX;
    float fY;
};

bool ReadMarkers(const char* pcMap, Marker* pOut, unsigned int uMax, unsigned int* puCount, float afExtent[2],
                 unsigned int* puDropped = 0);
}
