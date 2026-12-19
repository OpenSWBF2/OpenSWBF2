#pragma once

namespace Rml
{
class Context;
class Element;
class ElementDocument;
class ElementInstancer;
}

class RedInterfaceElement;

namespace UiHud
{

enum PartKind
{
    PART_QUAD,
    PART_TEXT,
    PART_ICON
};

struct UiHudPart
{
    RedInterfaceElement* pElement;
    Rml::Element* pRml;
    const char* pcFont;
    unsigned int uiPass;
    unsigned int uiLine;
    unsigned int uiTexture;
    int iKind;
    bool bShadow;
    bool bAdditive;
    bool bMesh;
    unsigned char aucColor[4];
    unsigned char aucVertex[4];
    float afRect[4];
    float afUv[4];
};

class UiHudVisitor
{
public:
    virtual void Part(const UiHudPart& kPart) = 0;
};

void Frame();
void Clear();
void Release();
void Sync(unsigned int uiPass, Rml::ElementDocument* pDocument);
void RenderDisplayGroup(Rml::Context& rContext);
void RedrawSkipped(unsigned int uiPass);
void ForgetElements();
bool Visit(UiHudVisitor& rVisitor);
Rml::ElementInstancer* NewQuadInstancer();

}
