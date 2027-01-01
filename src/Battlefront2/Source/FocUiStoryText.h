#pragma once

namespace FocUiStoryText
{
void Build();
void Release();
void Update(float fSeconds);
void DrawLines(unsigned int uWidth, unsigned int uHeight);
void DrawObjectives(unsigned int uWidth, unsigned int uHeight);
unsigned int Rows();
const wchar_t* RowText(unsigned int uRow);
unsigned int RowLetters(unsigned int uRow);
unsigned int ObjectiveRows();
}
