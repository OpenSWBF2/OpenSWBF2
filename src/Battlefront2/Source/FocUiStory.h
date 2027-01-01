#pragma once

namespace FocUiStory
{
const unsigned int kMaxLine = 1024;

void Update(float fSeconds, bool bEnter, bool bSpace);
bool Close();
bool IsOpen();
void Release();
unsigned int Localized(const char* pcKey, const char* pcVariable, wchar_t* pcOut);
}
