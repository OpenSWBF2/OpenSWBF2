#ifdef OPENSWBF2_TEST

#include "pcRedBackendRecord.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <typeinfo>

#include "Battlefront2/Source/pcCrash.h"

struct RecordHandle
{
    const void* pHandle;
    unsigned int uiId;
    RedResourceType eType;
};

static const unsigned int kHandleSlots = 0x10000;
static const unsigned int kWindowEntries = 4096;
static const size_t kUntouched = 1;
static const unsigned long long kHashStart = 14695981039346656037ULL;
static const unsigned long long kHashPrime = 1099511628211ULL;

static RedBackendRecord sRecord;
static RecordHandle sakHandles[kHandleSlots];
static unsigned int suiHandleOrder;
static bool sbHandleOverflow;

static FILE* spFile;
static bool sbFileChecked;
static bool sbListing;
static bool sbFrameOpen;
static bool sbResetFailed;
static unsigned int suiFrame;
static unsigned long long sullFrameHash;

static RedBackendRecordEntry sakWindow[kWindowEntries];
static unsigned int suiWindowCount;
static bool sbWindow;
static bool sbWindowOverflow;

static char sacLine[512];
static unsigned int suiLineLength;
static const char* spcLineMethod;
static unsigned long sulLineStage;
static RedResourceType seLineType;
static long slLineResult;

static bool Recording()
{
    return spFile != 0 || sbWindow;
}

static void Put(const char* pcFormat, ...)
{
    const unsigned int uiRoom = (unsigned int)sizeof(sacLine) - suiLineLength;
    if (uiRoom <= 1)
    {
        return;
    }
    va_list args;
    va_start(args, pcFormat);
    const int iWritten = vsnprintf(sacLine + suiLineLength, uiRoom, pcFormat, args);
    va_end(args);
    if (iWritten < 0 || (unsigned int)iWritten >= uiRoom)
    {
        suiLineLength = (unsigned int)sizeof(sacLine) - 1;
    }
    else
    {
        suiLineLength += (unsigned int)iWritten;
    }
}

static void Start(const char* pcMethod)
{
    suiLineLength = 0;
    sacLine[0] = 0;
    spcLineMethod = pcMethod;
    sulLineStage = 0;
    seLineType = (RedResourceType)0;
    slLineResult = 0;
    Put("%s", pcMethod);
}

static unsigned int FirstSlot(const void* pHandle)
{
    return (unsigned int)(((size_t)pHandle >> 3) * 2654435761u) & (kHandleSlots - 1);
}

static RecordHandle* FindHandle(const void* pHandle)
{
    const unsigned int uiFirst = FirstSlot(pHandle);
    for (unsigned int i = 0; i < kHandleSlots; ++i)
    {
        RecordHandle& rSlot = sakHandles[(uiFirst + i) & (kHandleSlots - 1)];
        if (rSlot.pHandle == pHandle)
        {
            return &rSlot;
        }
        if (rSlot.pHandle == 0)
        {
            return 0;
        }
    }
    return 0;
}

static void NoteHandle(const void* pHandle, RedResourceType eType, bool bKeepType)
{
    ++suiHandleOrder;
    const unsigned int uiFirst = FirstSlot(pHandle);
    for (unsigned int i = 0; i < kHandleSlots; ++i)
    {
        RecordHandle& rSlot = sakHandles[(uiFirst + i) & (kHandleSlots - 1)];
        if (rSlot.pHandle == pHandle)
        {
            rSlot.uiId = suiHandleOrder;
            if (!bKeepType)
            {
                rSlot.eType = eType;
            }
            return;
        }
        if (rSlot.pHandle == 0)
        {
            rSlot.pHandle = pHandle;
            rSlot.uiId = suiHandleOrder;
            rSlot.eType = eType;
            return;
        }
    }
    sbHandleOverflow = true;
}

static RedResourceType TypeOf(const void* pHandle)
{
    const RecordHandle* pSlot = pHandle ? FindHandle(pHandle) : 0;
    return pSlot ? pSlot->eType : (RedResourceType)0;
}

static void ArgU(unsigned long ulValue)
{
    Put(" %lu", ulValue);
}

static void ArgI(long lValue)
{
    Put(" %ld", lValue);
}

static void ArgF(float fValue)
{
    Put(" %.9g", (double)fValue);
}

static void ArgP(const void* pData)
{
    Put(pData ? " p" : " 0");
}

static void ArgH(const void* pHandle)
{
    if (pHandle == 0)
    {
        Put(" 0");
        return;
    }
    const RecordHandle* pSlot = FindHandle(pHandle);
    if (pSlot)
    {
        Put(" h%u", pSlot->uiId);
    }
    else
    {
        Put(" h?");
    }
}

static void Result(long lResult)
{
    slLineResult = lResult;
    Put(" = 0x%08lX", (unsigned long)lResult);
}

static void ResultU(unsigned long ulResult)
{
    slLineResult = (long)ulResult;
    Put(" = %lu", ulResult);
}

static void ResultB(bool bResult)
{
    slLineResult = bResult ? 1 : 0;
    Put(" = %d", bResult ? 1 : 0);
}

static void ResultP(const void* pResult)
{
    slLineResult = pResult ? 1 : 0;
    Put(pResult ? " = p" : " = 0");
}

static void ResultV()
{
    Put(" = void");
}

static unsigned long long HashLine(unsigned long long ullHash)
{
    for (unsigned int i = 0; i < suiLineLength; ++i)
    {
        ullHash = (ullHash ^ (unsigned char)sacLine[i]) * kHashPrime;
    }
    return (ullHash ^ (unsigned char)'\n') * kHashPrime;
}

static void CloseFrame()
{
    if (!sbFrameOpen)
    {
        return;
    }
    fprintf(spFile, "frame %u %016llx%s\n", suiFrame, sullFrameHash, sbResetFailed ? " reset-failed" : "");
    fflush(spFile);
    sbFrameOpen = false;
}

static void Emit()
{
    sacLine[suiLineLength] = 0;
    if (spFile)
    {
        if (sbFrameOpen)
        {
            sullFrameHash = HashLine(sullFrameHash);
        }
        if (sbListing)
        {
            fwrite(sacLine, 1, suiLineLength, spFile);
            fputc('\n', spFile);
            fflush(spFile);
        }
    }
    if (sbWindow)
    {
        if (suiWindowCount < kWindowEntries)
        {
            RedBackendRecordEntry& rEntry = sakWindow[suiWindowCount++];
            rEntry.pcMethod = spcLineMethod;
            rEntry.ulStage = sulLineStage;
            rEntry.eTextureType = seLineType;
            rEntry.lResult = slLineResult;
            const unsigned int uiCopy =
                suiLineLength < sizeof(rEntry.acLine) - 1 ? suiLineLength : (unsigned int)sizeof(rEntry.acLine) - 1;
            memcpy(rEntry.acLine, sacLine, uiCopy);
            rEntry.acLine[uiCopy] = 0;
        }
        else
        {
            sbWindowOverflow = true;
        }
    }
}

static void OpenFile(RedBackend* pInner)
{
    if (sbFileChecked)
    {
        return;
    }
    sbFileChecked = true;
    const char* pcValue = 0;
    int iLength = 0;
    if (!pcCrash::FindCommandArg("-backendrecord", &pcValue, &iLength))
    {
        return;
    }
    spFile = fopen("backend-record.txt", "wb");
    if (!spFile)
    {
        return;
    }
    const char* pcClass = typeid(*pInner).name();
    if (strncmp(pcClass, "class ", 6) == 0)
    {
        pcClass += 6;
    }
    else if (strncmp(pcClass, "struct ", 7) == 0)
    {
        pcClass += 7;
    }
    fprintf(spFile, "backend %s\n", pcClass);
    fflush(spFile);
    sbListing = true;
}

template <typename T>
class RecordOut
{
public:

    explicit RecordOut(T** ppOut) : m_ppOut(Recording() ? ppOut : 0), m_pPrior(0), m_bSettled(false),
                                    m_bWritten(false)
    {
        if (m_ppOut)
        {
            m_pPrior = *m_ppOut;
            *m_ppOut = reinterpret_cast<T*>(kUntouched);
        }
    }

    ~RecordOut()
    {
        Settle();
    }

    void Settle()
    {
        if (!m_ppOut || m_bSettled)
        {
            return;
        }
        m_bSettled = true;
        if (*m_ppOut == reinterpret_cast<T*>(kUntouched))
        {
            *m_ppOut = m_pPrior;
        }
        else
        {
            m_bWritten = true;
        }
    }

    void Handle(RedResourceType eType, bool bKeepType)
    {
        Settle();
        if (!m_ppOut)
        {
            Put(" -");
        }
        else if (!m_bWritten)
        {
            Put(" u");
        }
        else if (*m_ppOut == 0)
        {
            Put(" w:0");
        }
        else
        {
            NoteHandle(*m_ppOut, eType, bKeepType);
            Put(" w:h%u", suiHandleOrder);
        }
    }

    void Data()
    {
        Settle();
        if (!m_ppOut)
        {
            Put(" -");
        }
        else if (!m_bWritten)
        {
            Put(" u");
        }
        else
        {
            Put(*m_ppOut ? " w" : " w:0");
        }
    }

private:

    RecordOut(const RecordOut&);
    RecordOut& operator=(const RecordOut&);

    T** m_ppOut;
    T* m_pPrior;
    bool m_bSettled;
    bool m_bWritten;
};

RedBackend& RedBackendRecord::Wrap(RedBackend& rInner)
{
    sRecord.m_pInner = &rInner;
    return sRecord;
}

void RedBackendRecord::Frame()
{
    if (!spFile)
    {
        return;
    }
    CloseFrame();
    ++suiFrame;
    if (suiFrame >= 2)
    {
        sbListing = false;
    }
    sbFrameOpen = true;
    sbResetFailed = false;
    sullFrameHash = kHashStart;
}

void RedBackendRecord::NoteResetFailed()
{
    if (sbFrameOpen)
    {
        sbResetFailed = true;
    }
}

void RedBackendRecord::Begin()
{
    if (!spFile)
    {
        memset(sakHandles, 0, sizeof(sakHandles));
        suiHandleOrder = 0;
        sbHandleOverflow = false;
    }
    suiWindowCount = 0;
    sbWindowOverflow = false;
    sbWindow = true;
}

void RedBackendRecord::End()
{
    sbWindow = false;
}

unsigned int RedBackendRecord::GetCount()
{
    return suiWindowCount;
}

const RedBackendRecordEntry& RedBackendRecord::GetEntry(unsigned int uiIndex)
{
    static const RedBackendRecordEntry skNoEntry = {"", 0, (RedResourceType)0, 0, ""};
    return uiIndex < suiWindowCount ? sakWindow[uiIndex] : skNoEntry;
}

bool RedBackendRecord::Overflowed()
{
    return sbWindowOverflow || sbHandleOverflow;
}

unsigned long RedBackendRecord::AddRef()
{
    const unsigned long ulResult = m_pInner->AddRef();
    if (Recording())
    {
        Start("AddRef");
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

unsigned long RedBackendRecord::Release()
{
    const unsigned long ulResult = m_pInner->Release();
    if (Recording())
    {
        Start("Release");
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

unsigned long RedBackendRecord::Release(RedGpuBaseTexture* pTexture)
{
    const unsigned long ulResult = m_pInner->Release(pTexture);
    if (Recording())
    {
        Start("ReleaseTexture");
        ArgH(pTexture);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::SetRenderState(unsigned long ulState, unsigned long ulValue)
{
    const long lResult = m_pInner->SetRenderState(ulState, ulValue);
    if (Recording())
    {
        Start("SetRenderState");
        ArgU(ulState);
        ArgU(ulValue);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetRenderState(unsigned long ulState, unsigned long* pulValue)
{
    const long lResult = m_pInner->GetRenderState(ulState, pulValue);
    if (Recording())
    {
        Start("GetRenderState");
        ArgU(ulState);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long ulValue)
{
    const long lResult = m_pInner->SetTextureStageState(ulStage, ulType, ulValue);
    if (Recording())
    {
        Start("SetTextureStageState");
        ArgU(ulStage);
        ArgU(ulType);
        ArgU(ulValue);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetTextureStageState(unsigned long ulStage, unsigned long ulType, unsigned long* pulValue)
{
    const long lResult = m_pInner->GetTextureStageState(ulStage, ulType, pulValue);
    if (Recording())
    {
        Start("GetTextureStageState");
        ArgU(ulStage);
        ArgU(ulType);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long ulValue)
{
    const long lResult = m_pInner->SetSamplerState(ulSampler, ulType, ulValue);
    if (Recording())
    {
        Start("SetSamplerState");
        ArgU(ulSampler);
        ArgU(ulType);
        ArgU(ulValue);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetSamplerState(unsigned long ulSampler, unsigned long ulType, unsigned long* pulValue)
{
    const long lResult = m_pInner->GetSamplerState(ulSampler, ulType, pulValue);
    if (Recording())
    {
        Start("GetSamplerState");
        ArgU(ulSampler);
        ArgU(ulType);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture)
{
    const long lResult = m_pInner->SetTexture(ulStage, pTexture);
    if (Recording())
    {
        Start("SetTexture");
        sulLineStage = ulStage;
        seLineType = TypeOf(pTexture);
        ArgU(ulStage);
        ArgH(pTexture);
        Put(" t%d", (int)seLineType);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetTexture(unsigned long ulStage, RedGpuBaseTexture** ppTexture)
{
    RecordOut<RedGpuBaseTexture> kOut(ppTexture);
    const long lResult = m_pInner->GetTexture(ulStage, ppTexture);
    kOut.Settle();
    if (Recording())
    {
        Start("GetTexture");
        ArgU(ulStage);
        Result(lResult);
        kOut.Handle((RedResourceType)0, true);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetTransform(unsigned long ulState, const RedGpuMatrix* pMatrix)
{
    const long lResult = m_pInner->SetTransform(ulState, pMatrix);
    if (Recording())
    {
        Start("SetTransform");
        ArgU(ulState);
        ArgP(pMatrix);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetMaterial(const RedGpuMaterial* pMaterial)
{
    const long lResult = m_pInner->SetMaterial(pMaterial);
    if (Recording())
    {
        Start("SetMaterial");
        ArgP(pMaterial);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetFVF(unsigned long ulFVF)
{
    const long lResult = m_pInner->SetFVF(ulFVF);
    if (Recording())
    {
        Start("SetFVF");
        ArgU(ulFVF);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetFVF(unsigned long* pulFVF)
{
    const long lResult = m_pInner->GetFVF(pulFVF);
    if (Recording())
    {
        Start("GetFVF");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetVertexShader(RedGpuVertexShader* pShader)
{
    const long lResult = m_pInner->SetVertexShader(pShader);
    if (Recording())
    {
        Start("SetVertexShader");
        ArgH(pShader);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetPixelShader(RedGpuPixelShader* pShader)
{
    const long lResult = m_pInner->SetPixelShader(pShader);
    if (Recording())
    {
        Start("SetPixelShader");
        ArgH(pShader);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetPixelShader(RedGpuPixelShader** ppShader)
{
    RecordOut<RedGpuPixelShader> kOut(ppShader);
    const long lResult = m_pInner->GetPixelShader(ppShader);
    kOut.Settle();
    if (Recording())
    {
        Start("GetPixelShader");
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetVertexDeclaration(RedGpuDecl* pDecl)
{
    const long lResult = m_pInner->SetVertexDeclaration(pDecl);
    if (Recording())
    {
        Start("SetVertexDeclaration");
        ArgH(pDecl);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetVertexShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    const long lResult = m_pInner->SetVertexShaderConstantF(uiStart, pfData, uiCount);
    if (Recording())
    {
        Start("SetVertexShaderConstantF");
        ArgU(uiStart);
        ArgP(pfData);
        ArgU(uiCount);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetPixelShaderConstantF(unsigned int uiStart, const float* pfData, unsigned int uiCount)
{
    const long lResult = m_pInner->SetPixelShaderConstantF(uiStart, pfData, uiCount);
    if (Recording())
    {
        Start("SetPixelShaderConstantF");
        ArgU(uiStart);
        ArgP(pfData);
        ArgU(uiCount);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetPixelShaderConstantF(unsigned int uiStart, float* pfData, unsigned int uiCount)
{
    const long lResult = m_pInner->GetPixelShaderConstantF(uiStart, pfData, uiCount);
    if (Recording())
    {
        Start("GetPixelShaderConstantF");
        ArgU(uiStart);
        ArgP(pfData);
        ArgU(uiCount);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pBuffer, unsigned int uiOffset,
                                       unsigned int uiStride)
{
    const long lResult = m_pInner->SetStreamSource(uiStream, pBuffer, uiOffset, uiStride);
    if (Recording())
    {
        Start("SetStreamSource");
        ArgU(uiStream);
        ArgH(pBuffer);
        ArgU(uiOffset);
        ArgU(uiStride);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetIndices(RedGpuIndexBuffer* pBuffer)
{
    const long lResult = m_pInner->SetIndices(pBuffer);
    if (Recording())
    {
        Start("SetIndices");
        ArgH(pBuffer);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetViewport(const RedGpuViewport* pViewport)
{
    const long lResult = m_pInner->SetViewport(pViewport);
    if (Recording())
    {
        Start("SetViewport");
        ArgP(pViewport);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetViewport(RedGpuViewport* pViewport)
{
    const long lResult = m_pInner->GetViewport(pViewport);
    if (Recording())
    {
        Start("GetViewport");
        ArgP(pViewport);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetRenderTarget(unsigned long ulIndex, RedGpuSurface* pSurface)
{
    const long lResult = m_pInner->SetRenderTarget(ulIndex, pSurface);
    if (Recording())
    {
        Start("SetRenderTarget");
        ArgU(ulIndex);
        ArgH(pSurface);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetRenderTarget(unsigned long ulIndex, RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->GetRenderTarget(ulIndex, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("GetRenderTarget");
        ArgU(ulIndex);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetDepthStencilSurface(RedGpuSurface* pSurface)
{
    const long lResult = m_pInner->SetDepthStencilSurface(pSurface);
    if (Recording())
    {
        Start("SetDepthStencilSurface");
        ArgH(pSurface);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetDepthStencilSurface(RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->GetDepthStencilSurface(ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("GetDepthStencilSurface");
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetBackBuffer(unsigned int uiSwapChain, unsigned int uiBackBuffer, unsigned long ulType,
                                     RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->GetBackBuffer(uiSwapChain, uiBackBuffer, ulType, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("GetBackBuffer");
        ArgU(uiSwapChain);
        ArgU(uiBackBuffer);
        ArgU(ulType);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::StretchRect(RedGpuSurface* pSource, const RedGpuRect* pSourceRect, RedGpuSurface* pDest,
                                   const RedGpuRect* pDestRect, unsigned long ulFilter)
{
    const long lResult = m_pInner->StretchRect(pSource, pSourceRect, pDest, pDestRect, ulFilter);
    if (Recording())
    {
        Start("StretchRect");
        ArgH(pSource);
        ArgP(pSourceRect);
        ArgH(pDest);
        ArgP(pDestRect);
        ArgU(ulFilter);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::ColorFill(RedGpuSurface* pSurface, const RedGpuRect* pRect, unsigned long ulColor)
{
    const long lResult = m_pInner->ColorFill(pSurface, pRect, ulColor);
    if (Recording())
    {
        Start("ColorFill");
        ArgH(pSurface);
        ArgP(pRect);
        ArgU(ulColor);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateQuery(unsigned long ulType, RedGpuQuery** ppQuery)
{
    RecordOut<RedGpuQuery> kOut(ppQuery);
    const long lResult = m_pInner->CreateQuery(ulType, ppQuery);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateQuery");
        ArgU(ulType);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Issue(RedGpuQuery* pQuery, unsigned long ulFlags)
{
    const long lResult = m_pInner->Issue(pQuery, ulFlags);
    if (Recording())
    {
        Start("Issue");
        ArgH(pQuery);
        ArgU(ulFlags);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush)
{
    const long lResult = m_pInner->GetOcclusionCount(pQuery, ruiCount, bFlush);
    if (Recording())
    {
        Start("GetOcclusionCount");
        ArgH(pQuery);
        ArgU(bFlush ? 1 : 0);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::IsEventDone(RedGpuQuery* pQuery, bool bFlush)
{
    const long lResult = m_pInner->IsEventDone(pQuery, bFlush);
    if (Recording())
    {
        Start("IsEventDone");
        ArgH(pQuery);
        ArgU(bFlush ? 1 : 0);
        Result(lResult);
        Emit();
    }
    return lResult;
}

void RedBackendRecord::SetGammaRamp(unsigned int uiSwapChain, unsigned long ulFlags, const RedGammaRamp* pRamp)
{
    m_pInner->SetGammaRamp(uiSwapChain, ulFlags, pRamp);
    if (Recording())
    {
        Start("SetGammaRamp");
        ArgU(uiSwapChain);
        ArgU(ulFlags);
        ArgP(pRamp);
        ResultV();
        Emit();
    }
}

long RedBackendRecord::DrawPrimitive(unsigned long ulType, unsigned int uiStart, unsigned int uiCount)
{
    const long lResult = m_pInner->DrawPrimitive(ulType, uiStart, uiCount);
    if (Recording())
    {
        Start("DrawPrimitive");
        ArgU(ulType);
        ArgU(uiStart);
        ArgU(uiCount);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::DrawIndexedPrimitive(unsigned long ulType, int iBaseVertex, unsigned int uiMinIndex,
                                            unsigned int uiNumVertices, unsigned int uiStartIndex,
                                            unsigned int uiPrimCount)
{
    const long lResult =
        m_pInner->DrawIndexedPrimitive(ulType, iBaseVertex, uiMinIndex, uiNumVertices, uiStartIndex, uiPrimCount);
    if (Recording())
    {
        Start("DrawIndexedPrimitive");
        ArgU(ulType);
        ArgI(iBaseVertex);
        ArgU(uiMinIndex);
        ArgU(uiNumVertices);
        ArgU(uiStartIndex);
        ArgU(uiPrimCount);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Clear(unsigned long ulFlags, unsigned long ulColor, float fZ, unsigned long ulStencil)
{
    const long lResult = m_pInner->Clear(ulFlags, ulColor, fZ, ulStencil);
    if (Recording())
    {
        Start("Clear");
        ArgU(ulFlags);
        ArgU(ulColor);
        ArgF(fZ);
        ArgU(ulStencil);
        Result(lResult);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::AddRef(RedGpuBaseTexture* pTexture)
{
    const unsigned long ulResult = m_pInner->AddRef(pTexture);
    if (Recording())
    {
        Start("AddRefTexture");
        ArgH(pTexture);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

unsigned long RedBackendRecord::Release(RedGpuSurface* pSurface)
{
    const unsigned long ulResult = m_pInner->Release(pSurface);
    if (Recording())
    {
        Start("ReleaseSurface");
        ArgH(pSurface);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::CreateTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiLevels,
                                     unsigned long ulUsage, RedFormat eFormat, RedPool ePool,
                                     RedGpuTexture** ppTexture)
{
    RecordOut<RedGpuTexture> kOut(ppTexture);
    const long lResult = m_pInner->CreateTexture(uiWidth, uiHeight, uiLevels, ulUsage, eFormat, ePool, ppTexture);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateTexture");
        ArgU(uiWidth);
        ArgU(uiHeight);
        ArgU(uiLevels);
        ArgU(ulUsage);
        ArgI(eFormat);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle(RED_RTYPE_TEXTURE, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateCubeTexture(unsigned int uiEdge, unsigned int uiLevels, unsigned long ulUsage,
                                         RedFormat eFormat, RedPool ePool, RedGpuCubeTexture** ppTexture)
{
    RecordOut<RedGpuCubeTexture> kOut(ppTexture);
    const long lResult = m_pInner->CreateCubeTexture(uiEdge, uiLevels, ulUsage, eFormat, ePool, ppTexture);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateCubeTexture");
        ArgU(uiEdge);
        ArgU(uiLevels);
        ArgU(ulUsage);
        ArgI(eFormat);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle(RED_RTYPE_CUBETEXTURE, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateVolumeTexture(unsigned int uiWidth, unsigned int uiHeight, unsigned int uiDepth,
                                           unsigned int uiLevels, unsigned long ulUsage, RedFormat eFormat,
                                           RedPool ePool, RedGpuVolumeTexture** ppTexture)
{
    RecordOut<RedGpuVolumeTexture> kOut(ppTexture);
    const long lResult =
        m_pInner->CreateVolumeTexture(uiWidth, uiHeight, uiDepth, uiLevels, ulUsage, eFormat, ePool, ppTexture);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateVolumeTexture");
        ArgU(uiWidth);
        ArgU(uiHeight);
        ArgU(uiDepth);
        ArgU(uiLevels);
        ArgU(ulUsage);
        ArgI(eFormat);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle(RED_RTYPE_VOLUMETEXTURE, false);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::GetLevelCount(RedGpuBaseTexture* pTexture)
{
    const unsigned long ulResult = m_pInner->GetLevelCount(pTexture);
    if (Recording())
    {
        Start("GetLevelCount");
        ArgH(pTexture);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

RedResourceType RedBackendRecord::GetType(RedGpuBaseTexture* pTexture)
{
    const RedResourceType eResult = m_pInner->GetType(pTexture);
    if (Recording())
    {
        Start("GetType");
        ArgH(pTexture);
        ResultU((unsigned long)eResult);
        Emit();
    }
    return eResult;
}

long RedBackendRecord::GetLevelDesc(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    const long lResult = m_pInner->GetLevelDesc(pTexture, uiLevel, pDesc);
    if (Recording())
    {
        Start("GetLevelDesc");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetLevelDesc(RedGpuCubeTexture* pTexture, unsigned int uiLevel, RedGpuSurfaceDesc* pDesc)
{
    const long lResult = m_pInner->GetLevelDesc(pTexture, uiLevel, pDesc);
    if (Recording())
    {
        Start("GetLevelDescCube");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetLevelDesc(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuVolumeDesc* pDesc)
{
    const long lResult = m_pInner->GetLevelDesc(pTexture, uiLevel, pDesc);
    if (Recording())
    {
        Start("GetLevelDescVolume");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetSurfaceLevel(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->GetSurfaceLevel(pTexture, uiLevel, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("GetSurfaceLevel");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::LockRect(RedGpuTexture* pTexture, unsigned int uiLevel, RedGpuLockedRect* pRect,
                                unsigned long ulFlags)
{
    const long lResult = m_pInner->LockRect(pTexture, uiLevel, pRect, ulFlags);
    if (Recording())
    {
        Start("LockRect");
        ArgH(pTexture);
        ArgU(uiLevel);
        ArgU(ulFlags);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::UnlockRect(RedGpuTexture* pTexture, unsigned int uiLevel)
{
    const long lResult = m_pInner->UnlockRect(pTexture, uiLevel);
    if (Recording())
    {
        Start("UnlockRect");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::LockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel,
                                RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    const long lResult = m_pInner->LockRect(pTexture, uiFace, uiLevel, pRect, ulFlags);
    if (Recording())
    {
        Start("LockRectCube");
        ArgH(pTexture);
        ArgU(uiFace);
        ArgU(uiLevel);
        ArgU(ulFlags);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::UnlockRect(RedGpuCubeTexture* pTexture, unsigned int uiFace, unsigned int uiLevel)
{
    const long lResult = m_pInner->UnlockRect(pTexture, uiFace, uiLevel);
    if (Recording())
    {
        Start("UnlockRectCube");
        ArgH(pTexture);
        ArgU(uiFace);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::LockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel, RedGpuLockedBox* pBox,
                               unsigned long ulFlags)
{
    const long lResult = m_pInner->LockBox(pTexture, uiLevel, pBox, ulFlags);
    if (Recording())
    {
        Start("LockBox");
        ArgH(pTexture);
        ArgU(uiLevel);
        ArgU(ulFlags);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::UnlockBox(RedGpuVolumeTexture* pTexture, unsigned int uiLevel)
{
    const long lResult = m_pInner->UnlockBox(pTexture, uiLevel);
    if (Recording())
    {
        Start("UnlockBox");
        ArgH(pTexture);
        ArgU(uiLevel);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateOffscreenPlainSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                                   RedPool ePool, RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->CreateOffscreenPlainSurface(uiWidth, uiHeight, eFormat, ePool, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateOffscreenPlainSurface");
        ArgU(uiWidth);
        ArgU(uiHeight);
        ArgI(eFormat);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::LockRect(RedGpuSurface* pSurface, RedGpuLockedRect* pRect, unsigned long ulFlags)
{
    const long lResult = m_pInner->LockRect(pSurface, pRect, ulFlags);
    if (Recording())
    {
        Start("LockRectSurface");
        ArgH(pSurface);
        ArgU(ulFlags);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::UnlockRect(RedGpuSurface* pSurface)
{
    const long lResult = m_pInner->UnlockRect(pSurface);
    if (Recording())
    {
        Start("UnlockRectSurface");
        ArgH(pSurface);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetDesc(RedGpuSurface* pSurface, RedGpuSurfaceDesc* pDesc)
{
    const long lResult = m_pInner->GetDesc(pSurface, pDesc);
    if (Recording())
    {
        Start("GetDesc");
        ArgH(pSurface);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CheckTextureRequirements(unsigned int* puiWidth, unsigned int* puiHeight,
                                                unsigned int* puiLevels, unsigned long ulUsage, RedFormat* peFormat,
                                                RedPool ePool)
{
    const unsigned long ulWidth = puiWidth ? *puiWidth : 0;
    const unsigned long ulHeight = puiHeight ? *puiHeight : 0;
    const unsigned long ulLevels = puiLevels ? *puiLevels : 0;
    const long lFormat = peFormat ? (long)*peFormat : 0;
    const long lResult = m_pInner->CheckTextureRequirements(puiWidth, puiHeight, puiLevels, ulUsage, peFormat, ePool);
    if (Recording())
    {
        Start("CheckTextureRequirements");
        ArgU(ulWidth);
        ArgU(ulHeight);
        ArgU(ulLevels);
        ArgU(ulUsage);
        ArgI(lFormat);
        ArgI(ePool);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::LoadSurfaceFromSurface(RedGpuSurface* pDest, RedGpuSurface* pSource)
{
    const long lResult = m_pInner->LoadSurfaceFromSurface(pDest, pSource);
    if (Recording())
    {
        Start("LoadSurfaceFromSurface");
        ArgH(pDest);
        ArgH(pSource);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateVertexBuffer(unsigned int uiLength, unsigned long ulUsage, unsigned long ulFVF,
                                          RedPool ePool, RedGpuVertexBuffer** ppBuffer)
{
    RecordOut<RedGpuVertexBuffer> kOut(ppBuffer);
    const long lResult = m_pInner->CreateVertexBuffer(uiLength, ulUsage, ulFVF, ePool, ppBuffer);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateVertexBuffer");
        ArgU(uiLength);
        ArgU(ulUsage);
        ArgU(ulFVF);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateIndexBuffer(unsigned int uiLength, unsigned long ulUsage, RedFormat eFormat,
                                         RedPool ePool, RedGpuIndexBuffer** ppBuffer)
{
    RecordOut<RedGpuIndexBuffer> kOut(ppBuffer);
    const long lResult = m_pInner->CreateIndexBuffer(uiLength, ulUsage, eFormat, ePool, ppBuffer);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateIndexBuffer");
        ArgU(uiLength);
        ArgU(ulUsage);
        ArgI(eFormat);
        ArgI(ePool);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Lock(RedGpuVertexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                            unsigned long ulFlags)
{
    RecordOut<void> kOut(ppData);
    const long lResult = m_pInner->Lock(pBuffer, uiOffset, uiSize, ppData, ulFlags);
    kOut.Settle();
    if (Recording())
    {
        Start("LockVertexBuffer");
        ArgH(pBuffer);
        ArgU(uiOffset);
        ArgU(uiSize);
        ArgU(ulFlags);
        Result(lResult);
        kOut.Data();
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Unlock(RedGpuVertexBuffer* pBuffer)
{
    const long lResult = m_pInner->Unlock(pBuffer);
    if (Recording())
    {
        Start("UnlockVertexBuffer");
        ArgH(pBuffer);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Lock(RedGpuIndexBuffer* pBuffer, unsigned int uiOffset, unsigned int uiSize, void** ppData,
                            unsigned long ulFlags)
{
    RecordOut<void> kOut(ppData);
    const long lResult = m_pInner->Lock(pBuffer, uiOffset, uiSize, ppData, ulFlags);
    kOut.Settle();
    if (Recording())
    {
        Start("LockIndexBuffer");
        ArgH(pBuffer);
        ArgU(uiOffset);
        ArgU(uiSize);
        ArgU(ulFlags);
        Result(lResult);
        kOut.Data();
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Unlock(RedGpuIndexBuffer* pBuffer)
{
    const long lResult = m_pInner->Unlock(pBuffer);
    if (Recording())
    {
        Start("UnlockIndexBuffer");
        ArgH(pBuffer);
        Result(lResult);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuVertexBuffer* pBuffer)
{
    const unsigned long ulResult = m_pInner->Release(pBuffer);
    if (Recording())
    {
        Start("ReleaseVertexBuffer");
        ArgH(pBuffer);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

unsigned long RedBackendRecord::Release(RedGpuIndexBuffer* pBuffer)
{
    const unsigned long ulResult = m_pInner->Release(pBuffer);
    if (Recording())
    {
        Start("ReleaseIndexBuffer");
        ArgH(pBuffer);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::CreateVertexDeclaration(const RedGpuVertexElement* pElements, RedGpuDecl** ppDecl)
{
    RecordOut<RedGpuDecl> kOut(ppDecl);
    const long lResult = m_pInner->CreateVertexDeclaration(pElements, ppDecl);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateVertexDeclaration");
        ArgP(pElements);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuDecl* pDecl)
{
    const unsigned long ulResult = m_pInner->Release(pDecl);
    if (Recording())
    {
        Start("ReleaseDecl");
        ArgH(pDecl);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::CreateVertexShader(const unsigned long* pulFunction, RedGpuVertexShader** ppShader)
{
    RecordOut<RedGpuVertexShader> kOut(ppShader);
    const long lResult = m_pInner->CreateVertexShader(pulFunction, ppShader);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateVertexShader");
        ArgP(pulFunction);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuVertexShader* pShader)
{
    const unsigned long ulResult = m_pInner->Release(pShader);
    if (Recording())
    {
        Start("ReleaseVertexShader");
        ArgH(pShader);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::CreatePixelShader(const unsigned long* pulFunction, RedGpuPixelShader** ppShader)
{
    RecordOut<RedGpuPixelShader> kOut(ppShader);
    const long lResult = m_pInner->CreatePixelShader(pulFunction, ppShader);
    kOut.Settle();
    if (Recording())
    {
        Start("CreatePixelShader");
        ArgP(pulFunction);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuPixelShader* pShader)
{
    const unsigned long ulResult = m_pInner->Release(pShader);
    if (Recording())
    {
        Start("ReleasePixelShader");
        ArgH(pShader);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

unsigned long RedBackendRecord::AddRef(RedGpuSurface* pSurface)
{
    const unsigned long ulResult = m_pInner->AddRef(pSurface);
    if (Recording())
    {
        Start("AddRefSurface");
        ArgH(pSurface);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::CreateDepthStencilSurface(unsigned int uiWidth, unsigned int uiHeight, RedFormat eFormat,
                                                 RedMultiSampleType eMultiSample, unsigned long ulQuality,
                                                 bool bDiscard, RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult =
        m_pInner->CreateDepthStencilSurface(uiWidth, uiHeight, eFormat, eMultiSample, ulQuality, bDiscard, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateDepthStencilSurface");
        ArgU(uiWidth);
        ArgU(uiHeight);
        ArgI(eFormat);
        ArgI(eMultiSample);
        ArgU(ulQuality);
        ArgU(bDiscard ? 1 : 0);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuQuery* pQuery)
{
    const unsigned long ulResult = m_pInner->Release(pQuery);
    if (Recording())
    {
        Start("ReleaseQuery");
        ArgH(pQuery);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

bool RedBackendRecord::Create()
{
    OpenFile(m_pInner);
    const bool bResult = m_pInner->Create();
    if (Recording())
    {
        Start("Create");
        ResultB(bResult);
        Emit();
    }
    return bResult;
}

bool RedBackendRecord::HasInterface()
{
    const bool bResult = m_pInner->HasInterface();
    if (Recording())
    {
        Start("HasInterface");
        ResultB(bResult);
        Emit();
    }
    return bResult;
}

long RedBackendRecord::CreateDevice(unsigned int uiAdapter, void* pWindow, bool bHardwareVertexProcessing,
                                    RedGpuPresentParams* pParams)
{
    const long lResult = m_pInner->CreateDevice(uiAdapter, pWindow, bHardwareVertexProcessing, pParams);
    if (Recording())
    {
        Start("CreateDevice");
        ArgU(uiAdapter);
        ArgP(pWindow);
        ArgU(bHardwareVertexProcessing ? 1 : 0);
        ArgP(pParams);
        Result(lResult);
        Emit();
    }
    return lResult;
}

bool RedBackendRecord::HasDevice()
{
    const bool bResult = m_pInner->HasDevice();
    if (Recording())
    {
        Start("HasDevice");
        ResultB(bResult);
        Emit();
    }
    return bResult;
}

void RedBackendRecord::Destroy()
{
    m_pInner->Destroy();
    if (Recording())
    {
        Start("Destroy");
        ResultV();
        Emit();
    }
    if (spFile)
    {
        CloseFrame();
        sbListing = false;
        fflush(spFile);
    }
}

unsigned int RedBackendRecord::GetAdapterCount()
{
    const unsigned int uiResult = m_pInner->GetAdapterCount();
    if (Recording())
    {
        Start("GetAdapterCount");
        ResultU(uiResult);
        Emit();
    }
    return uiResult;
}

long RedBackendRecord::GetAdapterIdentifier(unsigned int uiAdapter, RedGpuAdapterId* pId)
{
    const long lResult = m_pInner->GetAdapterIdentifier(uiAdapter, pId);
    if (Recording())
    {
        Start("GetAdapterIdentifier");
        ArgU(uiAdapter);
        Result(lResult);
        Emit();
    }
    return lResult;
}

void* RedBackendRecord::GetAdapterMonitor(unsigned int uiAdapter)
{
    void* const pResult = m_pInner->GetAdapterMonitor(uiAdapter);
    if (Recording())
    {
        Start("GetAdapterMonitor");
        ArgU(uiAdapter);
        ResultP(pResult);
        Emit();
    }
    return pResult;
}

long RedBackendRecord::GetAdapterDisplayMode(unsigned int uiAdapter, RedGpuDisplayMode* pMode)
{
    const long lResult = m_pInner->GetAdapterDisplayMode(uiAdapter, pMode);
    if (Recording())
    {
        Start("GetAdapterDisplayMode");
        ArgU(uiAdapter);
        Result(lResult);
        Emit();
    }
    return lResult;
}

unsigned int RedBackendRecord::GetAdapterModeCount(unsigned int uiAdapter, RedFormat eFormat)
{
    const unsigned int uiResult = m_pInner->GetAdapterModeCount(uiAdapter, eFormat);
    if (Recording())
    {
        Start("GetAdapterModeCount");
        ArgU(uiAdapter);
        ArgI(eFormat);
        ResultU(uiResult);
        Emit();
    }
    return uiResult;
}

long RedBackendRecord::EnumAdapterModes(unsigned int uiAdapter, RedFormat eFormat, unsigned int uiMode,
                                        RedGpuDisplayMode* pMode)
{
    const long lResult = m_pInner->EnumAdapterModes(uiAdapter, eFormat, uiMode, pMode);
    if (Recording())
    {
        Start("EnumAdapterModes");
        ArgU(uiAdapter);
        ArgI(eFormat);
        ArgU(uiMode);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetAdapterCaps(unsigned int uiAdapter, RedGpuCaps& rCaps)
{
    const long lResult = m_pInner->GetAdapterCaps(uiAdapter, rCaps);
    if (Recording())
    {
        Start("GetAdapterCaps");
        ArgU(uiAdapter);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CheckDeviceType(unsigned int uiAdapter, RedFormat eAdapterFormat,
                                       RedFormat eBackBufferFormat, bool bWindowed)
{
    const long lResult = m_pInner->CheckDeviceType(uiAdapter, eAdapterFormat, eBackBufferFormat, bWindowed);
    if (Recording())
    {
        Start("CheckDeviceType");
        ArgU(uiAdapter);
        ArgI(eAdapterFormat);
        ArgI(eBackBufferFormat);
        ArgU(bWindowed ? 1 : 0);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::IsFormatSupported(unsigned int uiAdapter, RedFormat eAdapterFormat, RedFormat eTargetFormat,
                                         RedFormat eFormat, RedFormatUse eUse)
{
    const long lResult = m_pInner->IsFormatSupported(uiAdapter, eAdapterFormat, eTargetFormat, eFormat, eUse);
    if (Recording())
    {
        Start("IsFormatSupported");
        ArgU(uiAdapter);
        ArgI(eAdapterFormat);
        ArgI(eTargetFormat);
        ArgI(eFormat);
        ArgI(eUse);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CheckMultiSampleType(unsigned int uiAdapter, RedFormat eFormat, bool bWindowed,
                                            RedMultiSampleType eType, unsigned long* pulQuality)
{
    const long lResult = m_pInner->CheckMultiSampleType(uiAdapter, eFormat, bWindowed, eType, pulQuality);
    if (Recording())
    {
        Start("CheckMultiSampleType");
        ArgU(uiAdapter);
        ArgI(eFormat);
        ArgU(bWindowed ? 1 : 0);
        ArgI(eType);
        ArgP(pulQuality);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetCaps(RedGpuCaps& rCaps)
{
    const long lResult = m_pInner->GetCaps(rCaps);
    if (Recording())
    {
        Start("GetCaps");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::TestCooperativeLevel()
{
    const long lResult = m_pInner->TestCooperativeLevel();
    if (Recording())
    {
        Start("TestCooperativeLevel");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Reset(RedGpuPresentParams* pParams)
{
    const long lResult = m_pInner->Reset(pParams);
    if (Recording())
    {
        Start("Reset");
        ArgP(pParams);
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Present()
{
    const long lResult = m_pInner->Present();
    if (Recording())
    {
        Start("Present");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::BeginScene()
{
    const long lResult = m_pInner->BeginScene();
    if (Recording())
    {
        Start("BeginScene");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::EndScene()
{
    const long lResult = m_pInner->EndScene();
    if (Recording())
    {
        Start("EndScene");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::CreateAdditionalSwapChain(RedGpuPresentParams* pParams, RedGpuSwapChain** ppChain)
{
    RecordOut<RedGpuSwapChain> kOut(ppChain);
    const long lResult = m_pInner->CreateAdditionalSwapChain(pParams, ppChain);
    kOut.Settle();
    if (Recording())
    {
        Start("CreateAdditionalSwapChain");
        ArgP(pParams);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::GetBackBuffer(RedGpuSwapChain* pChain, unsigned int uiBackBuffer, RedGpuSurface** ppSurface)
{
    RecordOut<RedGpuSurface> kOut(ppSurface);
    const long lResult = m_pInner->GetBackBuffer(pChain, uiBackBuffer, ppSurface);
    kOut.Settle();
    if (Recording())
    {
        Start("GetBackBufferChain");
        ArgH(pChain);
        ArgU(uiBackBuffer);
        Result(lResult);
        kOut.Handle((RedResourceType)0, false);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::Present(RedGpuSwapChain* pChain)
{
    const long lResult = m_pInner->Present(pChain);
    if (Recording())
    {
        Start("PresentChain");
        ArgH(pChain);
        Result(lResult);
        Emit();
    }
    return lResult;
}

unsigned long RedBackendRecord::Release(RedGpuSwapChain* pChain)
{
    const unsigned long ulResult = m_pInner->Release(pChain);
    if (Recording())
    {
        Start("ReleaseChain");
        ArgH(pChain);
        ResultU(ulResult);
        Emit();
    }
    return ulResult;
}

long RedBackendRecord::GetDisplayMode(RedGpuDisplayMode* pMode)
{
    const long lResult = m_pInner->GetDisplayMode(pMode);
    if (Recording())
    {
        Start("GetDisplayMode");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::SetCursor(RedGpuSurface* pSurface, unsigned int uiX, unsigned int uiY)
{
    const long lResult = m_pInner->SetCursor(pSurface, uiX, uiY);
    if (Recording())
    {
        Start("SetCursor");
        ArgH(pSurface);
        ArgU(uiX);
        ArgU(uiY);
        Result(lResult);
        Emit();
    }
    return lResult;
}

void RedBackendRecord::LockScreenImage(RedLockedImage& rImage)
{
    m_pInner->LockScreenImage(rImage);
    if (Recording())
    {
        Start("LockScreenImage");
        ResultV();
        Emit();
    }
}

void RedBackendRecord::UnlockScreenImage(RedLockedImage& rImage)
{
    m_pInner->UnlockScreenImage(rImage);
    if (Recording())
    {
        Start("UnlockScreenImage");
        ResultV();
        Emit();
    }
}

long RedBackendRecord::CreateSaveState()
{
    const long lResult = m_pInner->CreateSaveState();
    if (Recording())
    {
        Start("CreateSaveState");
        Result(lResult);
        Emit();
    }
    return lResult;
}

bool RedBackendRecord::HasSaveState()
{
    const bool bResult = m_pInner->HasSaveState();
    if (Recording())
    {
        Start("HasSaveState");
        ResultB(bResult);
        Emit();
    }
    return bResult;
}

long RedBackendRecord::SaveState()
{
    const long lResult = m_pInner->SaveState();
    if (Recording())
    {
        Start("SaveState");
        Result(lResult);
        Emit();
    }
    return lResult;
}

long RedBackendRecord::RestoreState()
{
    const long lResult = m_pInner->RestoreState();
    if (Recording())
    {
        Start("RestoreState");
        Result(lResult);
        Emit();
    }
    return lResult;
}

void RedBackendRecord::ReleaseSaveState()
{
    m_pInner->ReleaseSaveState();
    if (Recording())
    {
        Start("ReleaseSaveState");
        ResultV();
        Emit();
    }
}

long RedBackendRecord::DrawPrimitiveUP(unsigned long ulType, unsigned int uiCount, const void* pData,
                                       unsigned int uiStride)
{
    const long lResult = m_pInner->DrawPrimitiveUP(ulType, uiCount, pData, uiStride);
    if (Recording())
    {
        Start("DrawPrimitiveUP");
        ArgU(ulType);
        ArgU(uiCount);
        ArgP(pData);
        ArgU(uiStride);
        Result(lResult);
        Emit();
    }
    return lResult;
}

#endif
