#include "EawFL/FocXml.h"

#include "EawFL/EawCore.h"

#include "pugixml.hpp"

#include <string.h>

namespace
{
const unsigned int kParseFlags = pugi::parse_eol | pugi::parse_ws_pcdata;

bool IsXmlSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool LowerStarts(const char* p, const char* pcEnd, const char* pcWord)
{
    for (; *pcWord; ++p, ++pcWord)
    {
        if (p >= pcEnd || (char)((*p >= 'A' && *p <= 'Z') ? *p - 'A' + 'a' : *p) != *pcWord)
        {
            return false;
        }
    }
    return true;
}

const char* Find(const char* p, const char* pcEnd, const char* pcWord)
{
    const size_t uLen = strlen(pcWord);
    for (; p + uLen <= pcEnd; ++p)
    {
        if (memcmp(p, pcWord, uLen) == 0)
        {
            return p;
        }
    }
    return 0;
}

bool Utf8Declaration(const char* p, const char* pcEnd)
{
    if (!LowerStarts(p, pcEnd, "<?xml"))
    {
        return true;
    }
    for (const char* q = p; q + 8 <= pcEnd; ++q)
    {
        if (LowerStarts(q, pcEnd, "encoding"))
        {
            q += 8;
            while (q < pcEnd && *q != '=')
            {
                ++q;
            }
            while (q < pcEnd && *q != '"' && *q != '\'')
            {
                ++q;
            }
            if (q >= pcEnd)
            {
                return false;
            }
            const char cQuote = *q++;
            const char* const pcValue = q;
            while (q < pcEnd && *q != cQuote)
            {
                ++q;
            }
            return q < pcEnd && q - pcValue == 5 && LowerStarts(pcValue, q, "utf-8");
        }
    }
    return true;
}

bool NumericRoot(const char* pcData, size_t uSize, size_t* puOpen, size_t* puClose, char* acName, size_t uNameSize)
{
    const char* const pcEnd = pcData + uSize;
    const char* p = pcData;
    if (uSize >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
    {
        p += 3;
    }
    for (;;)
    {
        while (p < pcEnd && IsXmlSpace(*p))
        {
            ++p;
        }
        if (p + 2 <= pcEnd && p[0] == '<' && p[1] == '?')
        {
            const char* const pcClose = Find(p + 2, pcEnd, "?>");
            if (!pcClose || !Utf8Declaration(p, pcClose + 2))
            {
                return false;
            }
            p = pcClose + 2;
        }
        else if (p + 4 <= pcEnd && memcmp(p, "<!--", 4) == 0)
        {
            const char* const pcClose = Find(p + 4, pcEnd, "-->");
            if (!pcClose)
            {
                return false;
            }
            p = pcClose + 3;
        }
        else
        {
            break;
        }
    }
    if (p + 2 >= pcEnd || p[0] != '<' || p[1] < '0' || p[1] > '9')
    {
        return false;
    }
    const char* const pcName = p + 1;
    const char* q = pcName;
    while (q < pcEnd && ((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') ||
                         *q == '_' || *q == '-' || *q == '.' || *q == ':'))
    {
        ++q;
    }
    const size_t uName = (size_t)(q - pcName);
    if (q >= pcEnd || uName + 4 > uNameSize || (!IsXmlSpace(*q) && *q != '>' && *q != '/'))
    {
        return false;
    }
    char acClosing[260];
    acClosing[0] = '<';
    acClosing[1] = '/';
    memcpy(acClosing + 2, pcName, uName);
    acClosing[uName + 2] = '>';
    acClosing[uName + 3] = 0;
    const size_t uClosing = uName + 3;
    const char* pcLast = 0;
    for (const char* r = q; (r = Find(r, pcEnd, acClosing)) != 0; ++r)
    {
        pcLast = r;
    }
    if (!pcLast)
    {
        return false;
    }
    for (const char* r = pcLast + uClosing; r < pcEnd; ++r)
    {
        if (!IsXmlSpace(*r))
        {
            return false;
        }
    }
    memcpy(acName, pcName, uName);
    acName[uName] = 0;
    *puOpen = (size_t)(pcName - pcData);
    *puClose = (size_t)(pcLast - pcData) + 2;
    return true;
}
}

FocXml::Result FocXml::Parse(const char* pcKey, char* pcData, size_t uSize, pugi::xml_document& kDoc)
{
    const pugi::xml_parse_result kFirst = kDoc.load_buffer(pcData, uSize, kParseFlags, pugi::encoding_auto);
    if (kFirst)
    {
        return Loaded;
    }
    size_t uStart = 0;
    if (uSize >= 3 && (unsigned char)pcData[0] == 0xEF && (unsigned char)pcData[1] == 0xBB &&
        (unsigned char)pcData[2] == 0xBF)
    {
        uStart = 3;
    }
    while (uStart < uSize && IsXmlSpace(pcData[uStart]))
    {
        ++uStart;
    }
    if (uStart + 1 < uSize && pcData[uStart] == '<' && pcData[uStart + 1] == '?')
    {
        size_t uEnd = uStart + 2;
        while (uEnd < uSize && pcData[uEnd] != '>')
        {
            ++uEnd;
        }
        char* const pcCopy = uEnd < uSize ? (char*)EawAlloc(uSize) : 0;
        if (pcCopy)
        {
            memcpy(pcCopy, pcData, uSize);
            for (size_t i = uStart; i <= uEnd; ++i)
            {
                if (pcCopy[i] != '\r' && pcCopy[i] != '\n')
                {
                    pcCopy[i] = ' ';
                }
            }
            kDoc.reset();
            const pugi::xml_parse_result kRetry = kDoc.load_buffer(pcCopy, uSize, kParseFlags, pugi::encoding_auto);
            EawFree(pcCopy);
            if (kRetry)
            {
                EawLog("xml: %s retried without its first declaration (%s)", pcKey, kFirst.description());
                return Retried;
            }
        }
    }
    size_t uOpen = 0;
    size_t uClose = 0;
    char acName[256];
    if ((kFirst.status == pugi::status_bad_start_element || kFirst.status == pugi::status_unrecognized_tag) &&
        NumericRoot(pcData, uSize, &uOpen, &uClose, acName, sizeof(acName)))
    {
        const char cOpen = pcData[uOpen];
        const char cClose = pcData[uClose];
        pcData[uOpen] = '_';
        pcData[uClose] = '_';
        kDoc.reset();
        const pugi::xml_parse_result kNumeric = kDoc.load_buffer(pcData, uSize, kParseFlags, pugi::encoding_utf8);
        pcData[uOpen] = cOpen;
        pcData[uClose] = cClose;
        if (kNumeric && kDoc.document_element().set_name(acName))
        {
            EawLog("xml: %s read with the numeric root name %s", pcKey, acName);
            return Retried;
        }
    }
    kDoc.reset();
    EawLog("xml: %s refused: %s at offset %Iu", pcKey, kFirst.description(), (size_t)kFirst.offset);
    return Refused;
}
