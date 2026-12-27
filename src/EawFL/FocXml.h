#pragma once

#include <stddef.h>

namespace pugi
{
class xml_document;
}

namespace FocXml
{
enum Result
{
    Loaded,
    Retried,
    Refused
};

Result Parse(const char* pcKey, char* pcData, size_t uSize, pugi::xml_document& kDoc);
}
