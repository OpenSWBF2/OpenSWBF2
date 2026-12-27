#pragma once

#include <stddef.h>

namespace FocText
{
const unsigned int kLanguageCount = 11;

const char* LanguageName(unsigned int uLanguage);
unsigned int FromGameLanguage(int iGameLanguage);

bool Load(unsigned int uLanguage);
void Unload();

unsigned int Count();
unsigned int Records();
unsigned int Duplicates();
unsigned int Language();
bool FellBack();

const wchar_t* Find(const char* pcKey, unsigned int* puLength);
}
