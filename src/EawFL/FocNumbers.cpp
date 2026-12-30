#include "EawFL/FocNumbers.h"

#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace
{
const size_t kMaxNumberChars = 127;

bool IsDigit(char ch)
{
    return ch >= '0' && ch <= '9';
}

bool IsSeparator(char ch, const char* pcSeparators)
{
    if (ch == 0)
    {
        return false;
    }
    if (FocNumbers::IsSpace(ch) && strchr(pcSeparators, ' '))
    {
        return true;
    }
    return strchr(pcSeparators, ch) != 0;
}
}

bool FocNumbers::IsSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
}

bool FocNumbers::ParseNumber(const char* pcText, double* pdOut)
{
    if (!pcText)
    {
        return false;
    }
    const char* p = pcText;
    while (IsSpace(*p))
    {
        ++p;
    }
    const char* const pcStart = p;
    if (*p == '+' || *p == '-')
    {
        ++p;
    }
    if (strncmp(p, "Infinity", 8) == 0)
    {
        *pdOut = (*pcStart == '-') ? -HUGE_VAL : HUGE_VAL;
        return true;
    }
    size_t uDigits = 0;
    while (IsDigit(*p))
    {
        ++p;
        ++uDigits;
    }
    if (*p == '.')
    {
        ++p;
        while (IsDigit(*p))
        {
            ++p;
            ++uDigits;
        }
    }
    if (!uDigits)
    {
        return false;
    }
    if (*p == 'e' || *p == 'E')
    {
        const char* q = p + 1;
        if (*q == '+' || *q == '-')
        {
            ++q;
        }
        if (IsDigit(*q))
        {
            while (IsDigit(*q))
            {
                ++q;
            }
            p = q;
        }
    }
    const size_t uLen = (size_t)(p - pcStart);
    if (uLen > kMaxNumberChars)
    {
        return false;
    }
    char acNumber[kMaxNumberChars + 1];
    memcpy(acNumber, pcStart, uLen);
    acNumber[uLen] = 0;
    static const _locale_t skNumeric = _create_locale(LC_NUMERIC, "C");
    *pdOut = skNumeric ? _strtod_l(acNumber, 0, skNumeric) : strtod(acNumber, 0);
    return true;
}

bool FocNumbers::ParseFloat(const char* pcText, float* pfOut)
{
    double dValue = 0.0;
    if (!ParseNumber(pcText, &dValue))
    {
        return false;
    }
    *pfOut = (float)dValue;
    return true;
}

unsigned int FocNumbers::ParseFloatList(const char* pcText, float* afOut, unsigned int uMax)
{
    unsigned int uCount = 0;
    char acToken[kMaxNumberChars + 1];
    const char* p = pcText;
    while (uCount < uMax && (p = NextToken(p, " ,", acToken, sizeof(acToken))) != 0)
    {
        float fValue = 0.0f;
        afOut[uCount++] = ParseFloat(acToken, &fValue) ? fValue : (float)NAN;
    }
    return uCount;
}

bool FocNumbers::IsPlaceholder(const char* pcText)
{
    if (!pcText)
    {
        return true;
    }
    while (IsSpace(*pcText))
    {
        ++pcText;
    }
    size_t uLen = strlen(pcText);
    while (uLen && IsSpace(pcText[uLen - 1]))
    {
        --uLen;
    }
    return uLen == 0 || (uLen == 3 && strncmp(pcText, "TBD", 3) == 0);
}

bool FocNumbers::ParseBool(const char* pcText, bool bDefault)
{
    if (IsPlaceholder(pcText))
    {
        return bDefault;
    }
    while (IsSpace(*pcText))
    {
        ++pcText;
    }
    const char ch = pcText[0];
    return (ch == '1' && (pcText[1] == 0 || IsSpace(pcText[1]))) || ch == 'Y' || ch == 'y' || ch == 'T' || ch == 't';
}

bool FocNumbers::ParseInt(const char* pcText, int* piOut)
{
    if (IsPlaceholder(pcText))
    {
        return false;
    }
    const char* p = pcText;
    while (IsSpace(*p))
    {
        ++p;
    }
    bool bNegative = false;
    if (*p == '+' || *p == '-')
    {
        bNegative = *p == '-';
        ++p;
    }
    long long llMagnitude = 0;
    while (IsDigit(*p))
    {
        llMagnitude = llMagnitude * 10 + (*p++ - '0');
        if (llMagnitude > (1LL << 31))
        {
            llMagnitude = 1LL << 31;
        }
    }
    long long llValue = bNegative ? -llMagnitude : llMagnitude;
    llValue = llValue < -2147483647LL - 1 ? -2147483647LL - 1 : (llValue > 2147483647LL ? 2147483647LL : llValue);
    *piOut = (int)llValue;
    return true;
}

void FocNumbers::Trim(const char* pcIn, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    if (!pcIn)
    {
        return;
    }
    while (*pcIn && IsSpace(*pcIn))
    {
        ++pcIn;
    }
    size_t uLen = strlen(pcIn);
    while (uLen && IsSpace(pcIn[uLen - 1]))
    {
        --uLen;
    }
    if (uLen >= uSize)
    {
        uLen = uSize - 1;
    }
    memcpy(acOut, pcIn, uLen);
    acOut[uLen] = 0;
}

const char* FocNumbers::NextToken(const char* pcText, const char* pcSeparators, char* acOut, size_t uSize)
{
    if (!pcText || !uSize)
    {
        return 0;
    }
    const char* p = pcText;
    while (IsSeparator(*p, pcSeparators))
    {
        ++p;
    }
    if (!*p)
    {
        return 0;
    }
    size_t uLen = 0;
    bool bFits = true;
    while (*p && !IsSeparator(*p, pcSeparators))
    {
        if (uLen + 1 < uSize)
        {
            acOut[uLen++] = *p;
        }
        else
        {
            bFits = false;
        }
        ++p;
    }
    acOut[bFits ? uLen : 0] = 0;
    return p;
}
