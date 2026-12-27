#include "EawFL/FocXml.h"

#include "EawFL/EawCore.h"

#include "pugixml.hpp"

namespace
{
const unsigned int kParseFlags = pugi::parse_eol | pugi::parse_ws_pcdata;

bool IsXmlSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}
}

FocXml::Result FocXml::Parse(const char* pcKey, char* pcData, size_t uSize, pugi::xml_document& kDoc)
{
    const pugi::xml_parse_result kFirst = kDoc.load_buffer(pcData, uSize, kParseFlags, pugi::encoding_utf8);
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
        if (uEnd < uSize)
        {
            for (size_t i = uStart; i <= uEnd; ++i)
            {
                if (pcData[i] != '\r' && pcData[i] != '\n')
                {
                    pcData[i] = ' ';
                }
            }
            kDoc.reset();
            if (kDoc.load_buffer_inplace(pcData, uSize, kParseFlags, pugi::encoding_utf8))
            {
                EawLog("xml: %s retried without its first declaration (%s)", pcKey, kFirst.description());
                return Retried;
            }
        }
    }
    kDoc.reset();
    EawLog("xml: %s refused: %s at offset %Iu", pcKey, kFirst.description(), (size_t)kFirst.offset);
    return Refused;
}
