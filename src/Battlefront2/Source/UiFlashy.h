#pragma once

namespace Rml
{
class ElementDocument;
}

namespace UiFlashy
{

void Wake();
void Reset();

bool Apply(Rml::ElementDocument* const* apDocuments, const bool* abVisible, int iCount, float fScaleX,
           float fScaleY);

}
