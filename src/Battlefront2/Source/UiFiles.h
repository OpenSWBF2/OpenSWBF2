#pragma once

#include <RmlUi/Core/FileInterface.h>
#include <RmlUi/Core/SystemInterface.h>

namespace UiFiles
{

extern const wchar_t kSystemFontName[];

bool ResolveRoot();
bool RefreshOverlay();
int RootCount();
bool RootPath(int iRoot, const char* pcName, wchar_t* pcOut, size_t uiChars);
int FindPath(const char* pcName, wchar_t* pcOut, size_t uiChars);
const char* ReadSystemFont(Rml::Vector<Rml::byte>& kOut);

class FileInterface : public Rml::FileInterface
{
public:
    FileInterface();
    void ExpectDocument(bool bDocument);
    Rml::FileHandle Open(const Rml::String& kPath) override;
    void Close(Rml::FileHandle hFile) override;
    size_t Read(void* pBuffer, size_t uiSize, Rml::FileHandle hFile) override;
    bool Seek(Rml::FileHandle hFile, long iOffset, int iOrigin) override;
    size_t Tell(Rml::FileHandle hFile) override;
    size_t Length(Rml::FileHandle hFile) override;

private:
    bool mbDocument;
};

class SystemInterface : public Rml::SystemInterface
{
public:
    SystemInterface();
    double GetElapsedTime() override;
    bool LogMessage(Rml::Log::Type eType, const Rml::String& kMessage) override;
    void JoinPath(Rml::String& kTranslated, const Rml::String& kDocumentPath, const Rml::String& kPath) override;
    void SetMouseCursor(const Rml::String& kCursor) override;
    void SetClipboardText(const Rml::String& kText) override;
    void GetClipboardText(Rml::String& kText) override;
    int Problems() const;

private:
    long long mStart;
    long long mFrequency;
    int miProblems;
};

}
