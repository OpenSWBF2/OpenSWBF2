#pragma once

#include <stddef.h>

namespace FocNumbers
{
bool IsSpace(char ch);
bool ParseNumber(const char* pcText, double* pdOut);
bool ParseFloat(const char* pcText, float* pfOut);
unsigned int ParseFloatList(const char* pcText, float* afOut, unsigned int uMax);
bool IsPlaceholder(const char* pcText);
bool ParseBool(const char* pcText, bool bDefault);
bool ParseInt(const char* pcText, int* piOut);
const char* NextToken(const char* pcText, const char* pcSeparators, char* acOut, size_t uSize);
void Trim(const char* pcIn, char* acOut, size_t uSize);
}
