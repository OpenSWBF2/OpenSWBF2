#include "unit/d3dx_corpus.h"

#include <windows.h>
#include <wincrypt.h>
#include <float.h>
#include <stdio.h>
#include <string>
#include <vector>

#include "testutil.h"

namespace
{
decltype(&D3DXMatrixMultiply) pfnMatrixMultiply = 0;
decltype(&D3DXVec3TransformCoord) pfnVec3TransformCoord = 0;
decltype(&D3DXVec3TransformNormal) pfnVec3TransformNormal = 0;
decltype(&D3DXVec3Normalize) pfnVec3Normalize = 0;
decltype(&D3DXQuaternionNormalize) pfnQuaternionNormalize = 0;
decltype(&D3DXMatrixRotationQuaternion) pfnMatrixRotationQuaternion = 0;
decltype(&D3DXMatrixScaling) pfnMatrixScaling = 0;
decltype(&D3DXVec4Transform) pfnVec4Transform = 0;
decltype(&D3DXMatrixInverse) pfnMatrixInverse = 0;
decltype(&D3DXMatrixRotationX) pfnMatrixRotationX = 0;
decltype(&D3DXMatrixRotationY) pfnMatrixRotationY = 0;
decltype(&D3DXMatrixRotationZ) pfnMatrixRotationZ = 0;
decltype(&D3DXMatrixRotationAxis) pfnMatrixRotationAxis = 0;

void RefMatrixMultiply(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixMultiply(pfnMatrixMultiply, puIn, uVariant, puOut);
}

void RefVec3TransformCoord(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::Vec3Transform(pfnVec3TransformCoord, puIn, uVariant, puOut);
}

void RefVec3TransformNormal(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::Vec3Transform(pfnVec3TransformNormal, puIn, uVariant, puOut);
}

void RefVec3Normalize(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::Vec3Normalize(pfnVec3Normalize, puIn, uVariant, puOut);
}

void RefQuaternionNormalize(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::QuaternionNormalize(pfnQuaternionNormalize, puIn, uVariant, puOut);
}

void RefMatrixRotationQuaternion(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixRotationQuaternion(pfnMatrixRotationQuaternion, puIn, uVariant, puOut);
}

void RefMatrixScaling(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixScaling(pfnMatrixScaling, puIn, uVariant, puOut);
}

void RefVec4Transform(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::Vec4Transform(pfnVec4Transform, puIn, uVariant, puOut);
}

void RefMatrixInverse(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixInverse(pfnMatrixInverse, puIn, uVariant, puOut);
}

void RefMatrixRotationX(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixRotation(pfnMatrixRotationX, puIn, uVariant, puOut);
}

void RefMatrixRotationY(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixRotation(pfnMatrixRotationY, puIn, uVariant, puOut);
}

void RefMatrixRotationZ(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixRotation(pfnMatrixRotationZ, puIn, uVariant, puOut);
}

void RefMatrixRotationAxis(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3dxEval::MatrixRotationAxis(pfnMatrixRotationAxis, puIn, uVariant, puOut);
}

struct RefEntry
{
    const char* pcName;
    D3dxEvalFn pfnRef;
    FARPROC* ppfnProc;
};

const RefEntry sRefs[] = {
    {"MatrixMultiply", RefMatrixMultiply, (FARPROC*)&pfnMatrixMultiply},
    {"Vec3TransformCoord", RefVec3TransformCoord, (FARPROC*)&pfnVec3TransformCoord},
    {"Vec3TransformNormal", RefVec3TransformNormal, (FARPROC*)&pfnVec3TransformNormal},
    {"Vec3Normalize", RefVec3Normalize, (FARPROC*)&pfnVec3Normalize},
    {"QuaternionNormalize", RefQuaternionNormalize, (FARPROC*)&pfnQuaternionNormalize},
    {"MatrixRotationQuaternion", RefMatrixRotationQuaternion, (FARPROC*)&pfnMatrixRotationQuaternion},
    {"MatrixScaling", RefMatrixScaling, (FARPROC*)&pfnMatrixScaling},
    {"Vec4Transform", RefVec4Transform, (FARPROC*)&pfnVec4Transform},
    {"MatrixInverse", RefMatrixInverse, (FARPROC*)&pfnMatrixInverse},
    {"MatrixRotationX", RefMatrixRotationX, (FARPROC*)&pfnMatrixRotationX},
    {"MatrixRotationY", RefMatrixRotationY, (FARPROC*)&pfnMatrixRotationY},
    {"MatrixRotationZ", RefMatrixRotationZ, (FARPROC*)&pfnMatrixRotationZ},
    {"MatrixRotationAxis", RefMatrixRotationAxis, (FARPROC*)&pfnMatrixRotationAxis},
};

D3dxEvalFn RefFor(const char* pcName)
{
    for (size_t i = 0; i < sizeof(sRefs) / sizeof(sRefs[0]); ++i)
    {
        if (strcmp(sRefs[i].pcName, pcName) == 0)
        {
            return *sRefs[i].ppfnProc ? sRefs[i].pfnRef : 0;
        }
    }
    return 0;
}

bool FileSha256(const char* pcPath, std::string& sHex)
{
    sHex.clear();
    FILE* pFile = fopen(pcPath, "rb");
    if (!pFile)
    {
        return false;
    }
    HCRYPTPROV hProv = 0;
    HCRYPTHASH hHash = 0;
    bool bOk = CryptAcquireContextA(&hProv, 0, 0, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
               CryptCreateHash(hProv, CALG_SHA_256, 0, 0, &hHash);
    unsigned char aucBuf[65536];
    size_t uRead;
    while (bOk && (uRead = fread(aucBuf, 1, sizeof(aucBuf), pFile)) > 0)
    {
        bOk = CryptHashData(hHash, aucBuf, (DWORD)uRead, 0) != 0;
    }
    bOk = bOk && ferror(pFile) == 0;
    fclose(pFile);
    unsigned char aucDigest[32];
    DWORD uLen = sizeof(aucDigest);
    bOk = bOk && CryptGetHashParam(hHash, HP_HASHVAL, aucDigest, &uLen, 0) && uLen == sizeof(aucDigest);
    if (hHash)
    {
        CryptDestroyHash(hHash);
    }
    if (hProv)
    {
        CryptReleaseContext(hProv, 0);
    }
    if (!bOk)
    {
        return false;
    }
    char acHex[65];
    for (int i = 0; i < 32; ++i)
    {
        _snprintf(acHex + i * 2, 3, "%02x", aucDigest[i]);
    }
    acHex[64] = 0;
    sHex = acHex;
    return true;
}

std::string PinnedWin32Sha()
{
    std::string sProps;
    if (!ReadRepoText("lib\\vendor-pins.props", sProps))
    {
        return std::string();
    }
    const std::string sOpen = "<D3dxWin32Sha256>";
    const size_t uAt = sProps.find(sOpen);
    if (uAt == std::string::npos)
    {
        return std::string();
    }
    const size_t uEnd = sProps.find('<', uAt + sOpen.size());
    if (uEnd == std::string::npos)
    {
        return std::string();
    }
    return sProps.substr(uAt + sOpen.size(), uEnd - uAt - sOpen.size());
}

std::string DirOf(const std::string& sPath)
{
    const size_t uSlash = sPath.find_last_of("\\/");
    return uSlash == std::string::npos ? std::string() : sPath.substr(0, uSlash);
}

std::string LowerPath(std::string s)
{
    for (size_t i = 0; i < s.size(); ++i)
    {
        s[i] = (char)tolower((unsigned char)s[i]);
    }
    return s;
}

bool InImage(HMODULE hDll, FARPROC pfnProc)
{
    const unsigned char* pucBase = (const unsigned char*)hDll;
    const IMAGE_DOS_HEADER* pDos = (const IMAGE_DOS_HEADER*)pucBase;
    const IMAGE_NT_HEADERS* pNt = (const IMAGE_NT_HEADERS*)(pucBase + pDos->e_lfanew);
    const unsigned char* pucProc = (const unsigned char*)pfnProc;
    return pucProc >= pucBase && pucProc < pucBase + pNt->OptionalHeader.SizeOfImage;
}

bool ResolveRefs(HMODULE hDll, std::string& sWhy)
{
    for (size_t i = 0; i < sizeof(sRefs) / sizeof(sRefs[0]); ++i)
    {
        *sRefs[i].ppfnProc = 0;
    }
    for (size_t i = 0; i < sizeof(sRefs) / sizeof(sRefs[0]); ++i)
    {
        const std::string sExport = std::string("D3DX") + sRefs[i].pcName;
        const FARPROC pfnProc = GetProcAddress(hDll, sExport.c_str());
        if (!pfnProc)
        {
            sWhy = "d3dx9_43.dll has no export " + sExport;
            return false;
        }
        if (!InImage(hDll, pfnProc))
        {
            sWhy = sExport + " resolves outside the d3dx9_43.dll image";
            return false;
        }
        *sRefs[i].ppfnProc = pfnProc;
    }
    return true;
}

HMODULE hRefModule = 0;

bool OpenPinnedDll(std::string& sWhy, std::string& sDll)
{
    char acExe[MAX_PATH];
    const DWORD uExe = GetModuleFileNameA(0, acExe, sizeof(acExe));
    if (uExe == 0 || uExe >= sizeof(acExe))
    {
        sWhy = "cannot read the exe path";
        return false;
    }
    const std::string sWant = DirOf(acExe) + "\\d3dx9_43.dll";
    if (!hRefModule)
    {
        hRefModule = LoadLibraryExA(sWant.c_str(), 0, LOAD_WITH_ALTERED_SEARCH_PATH);
    }
    if (!hRefModule)
    {
        sWhy = "cannot load " + sWant;
        return false;
    }
    char acDll[MAX_PATH];
    const DWORD uDll = GetModuleFileNameA(hRefModule, acDll, sizeof(acDll));
    if (uDll == 0 || uDll >= sizeof(acDll))
    {
        sWhy = "cannot read the module path";
        return false;
    }
    sDll = acDll;
    if (LowerPath(DirOf(acDll)) != LowerPath(DirOf(acExe)))
    {
        sWhy = std::string("loaded ") + acDll + " is not next to the exe";
        return false;
    }
    const std::string sPin = PinnedWin32Sha();
    if (sPin.size() != 64)
    {
        sWhy = "no D3dxWin32Sha256 in lib\\vendor-pins.props";
        return false;
    }
    std::string sSha;
    if (!FileSha256(acDll, sSha))
    {
        sWhy = std::string("cannot hash ") + acDll;
        return false;
    }
    if (sSha != sPin)
    {
        sWhy = std::string("loaded ") + acDll + " sha256 " + sSha + " is not the pin " + sPin;
        return false;
    }
    return ResolveRefs(hRefModule, sWhy);
}

bool RefBlock(const D3dxCorpusFn& kFn, D3dxEvalFn pfnRef, unsigned int uBlock, std::vector<unsigned int>& vOut)
{
    const unsigned int uFirst = uBlock * D3DX_CORPUS_BLOCK;
    if (!pfnRef || uFirst >= D3DX_CORPUS_CASES)
    {
        return false;
    }
    std::vector<unsigned int> in((size_t)D3DX_CORPUS_BLOCK * kFn.uInWords);
    D3dxCorpusInputs(kFn, uFirst, D3DX_CORPUS_BLOCK, &in[0]);
    D3dxEvalBlock(kFn, pfnRef, uFirst, in, vOut);
    return true;
}

struct Pc24Scope
{
    unsigned int uOld;
    bool bSet;

    Pc24Scope() : uOld(0), bSet(false)
    {
        unsigned int uIgnore = 0;
        bSet = _controlfp_s(&uOld, 0, 0) == 0 && _controlfp_s(&uIgnore, _PC_24, _MCW_PC) == 0;
    }

    ~Pc24Scope()
    {
        if (bSet)
        {
            unsigned int uIgnore = 0;
            _controlfp_s(&uIgnore, uOld & _MCW_PC, _MCW_PC);
        }
    }
};

std::string sRefDll;

const unsigned int D3DX_DISPATCH_MODE_RVA = 0x1CA2BCu;

bool DispatchMode(unsigned int& uMode, std::string& sWhy)
{
    const unsigned char* pucBase = (const unsigned char*)hRefModule;
    const IMAGE_DOS_HEADER* pDos = (const IMAGE_DOS_HEADER*)pucBase;
    const IMAGE_NT_HEADERS* pNt = (const IMAGE_NT_HEADERS*)(pucBase + pDos->e_lfanew);
    if (D3DX_DISPATCH_MODE_RVA + sizeof(uMode) > pNt->OptionalHeader.SizeOfImage)
    {
        sWhy = "the d3dx dispatch mode lies outside the d3dx9_43.dll image";
        return false;
    }
    memcpy(&uMode, pucBase + D3DX_DISPATCH_MODE_RVA, sizeof(uMode));
    if (uMode > 3)
    {
        sWhy = "d3dx dispatch mode " + std::to_string(uMode) + " is not 0 to 3; 65535 means no call chose a table";
        return false;
    }
    return true;
}

bool Direct3DValue(const char* pcName, std::string& sValue, std::string& sWhy)
{
    DWORD uValue = 0;
    DWORD uSize = sizeof(uValue);
    const LONG lResult = RegGetValueA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Direct3D", pcName, RRF_RT_REG_DWORD, 0,
                                      &uValue, &uSize);
    if (lResult == ERROR_FILE_NOT_FOUND)
    {
        sValue = "absent";
        return true;
    }
    if (lResult != ERROR_SUCCESS)
    {
        sWhy = std::string("cannot read HKLM\\Software\\Microsoft\\Direct3D ") + pcName + ": error " +
               std::to_string(lResult);
        return false;
    }
    sValue = std::to_string(uValue);
    return true;
}

bool DispatchLine(std::string& sLine, std::string& sWhy)
{
    unsigned int uMode = 0;
    std::string sPsgp;
    std::string sD3dxPsgp;
    if (!DispatchMode(uMode, sWhy) || !Direct3DValue("DisablePSGP", sPsgp, sWhy) ||
        !Direct3DValue("DisableD3DXPSGP", sD3dxPsgp, sWhy))
    {
        return false;
    }
    sLine = "d3dx\tmode=" + std::to_string(uMode) + "\tDisablePSGP=" + sPsgp + "\tDisableD3DXPSGP=" + sD3dxPsgp;
    return true;
}
}

bool D3dxEvalBlockPc24(const D3dxCorpusFn& kFn, D3dxEvalFn pfnEval, unsigned int uFirst,
                       const std::vector<unsigned int>& vIn, std::vector<unsigned int>& vOut, std::string& sWhy)
{
    Pc24Scope kScope;
    unsigned int uNow = 0;
    if (!kScope.bSet || _controlfp_s(&uNow, 0, 0) != 0 || (uNow & _MCW_PC) != _PC_24)
    {
        sWhy = "the x87 precision did not switch to 24-bit";
        return false;
    }
    D3dxEvalBlock(kFn, pfnEval, uFirst, vIn, vOut);
    return true;
}

int D3dxRefWritePins(const std::string& sOutDir)
{
    std::string sWhy;
    std::string sDll;
    if (!OpenPinnedDll(sWhy, sDll))
    {
        printf("gen-corpus: d3dx reference: %s\n", sWhy.c_str());
        return 1;
    }
    const std::string sText = D3dxPinsText(RefFor);
    if (sText.empty())
    {
        printf("gen-corpus: d3dx reference missing\n");
        return 1;
    }
    std::string sCpuRows;
    std::string sDispatch;
    if (!D3dxCpuPinsText(RefFor, D3dxEvalBlockPc24, sCpuRows, sWhy) || !DispatchLine(sDispatch, sWhy))
    {
        printf("gen-corpus: d3dx cpu pins: %s\n", sWhy.c_str());
        return 1;
    }
    const std::string sCpuText = D3dxCpuLine(D3dxCpuIdentity()) + "\r\n" + sDispatch + "\r\n" + sCpuRows;
    const std::string sDir = sOutDir + "\\d3dx";
    CreateDirectoryA(sDir.c_str(), 0);
    const char* const apcNames[] = {"pins.txt", "pins-cpu.txt"};
    const std::string* const apText[] = {&sText, &sCpuText};
    for (int i = 0; i < 2; ++i)
    {
        FILE* pFile = fopen((sDir + "\\" + apcNames[i]).c_str(), "wb");
        if (!pFile)
        {
            printf("gen-corpus: cannot write %s\\%s\n", sDir.c_str(), apcNames[i]);
            return 1;
        }
        const bool bOk = fwrite(apText[i]->data(), 1, apText[i]->size(), pFile) == apText[i]->size();
        if (fclose(pFile) != 0 || !bOk)
        {
            printf("gen-corpus: cannot write %s\\%s\n", sDir.c_str(), apcNames[i]);
            return 1;
        }
    }
    printf("gen-corpus: d3dx pins written\n");
    return 0;
}

bool D3dxReferenceOpen(std::string& sWhy)
{
    std::string sReason;
    if (!OpenPinnedDll(sReason, sRefDll))
    {
        sWhy = "d3dx reference: " + sReason;
        return false;
    }
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    for (unsigned int f = 0; f < uCount; ++f)
    {
        if (!RefFor(pFns[f].pcName))
        {
            sWhy = std::string("d3dx reference: no reference for ") + pFns[f].pcName;
            return false;
        }
    }
    return true;
}

bool D3dxReferenceBlock(unsigned int uFunction, unsigned int uBlock, std::vector<unsigned int>& vOut,
                        std::string& sWhy)
{
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    if (uFunction >= uCount || !RefBlock(pFns[uFunction], RefFor(pFns[uFunction].pcName), uBlock, vOut))
    {
        sWhy = "d3dx reference: no block";
        return false;
    }
    return true;
}

bool D3dxCompareBlockPc24(unsigned int uFunction, unsigned int uBlock, std::vector<unsigned int>& vIn,
                          std::vector<unsigned int>& vRef, std::vector<unsigned int>& vPort, std::string& sWhy)
{
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    const unsigned int uFirst = uBlock * D3DX_CORPUS_BLOCK;
    const D3dxEvalFn pfnRef = uFunction < uCount ? RefFor(pFns[uFunction].pcName) : 0;
    if (!pfnRef || uFirst >= D3DX_CORPUS_CASES)
    {
        sWhy = "d3dx reference: no block";
        return false;
    }
    const D3dxCorpusFn& kFn = pFns[uFunction];
    vIn.resize((size_t)D3DX_CORPUS_BLOCK * kFn.uInWords);
    D3dxCorpusInputs(kFn, uFirst, D3DX_CORPUS_BLOCK, &vIn[0]);
    Pc24Scope kScope;
    unsigned int uNow = 0;
    if (!kScope.bSet || _controlfp_s(&uNow, 0, 0) != 0 || (uNow & _MCW_PC) != _PC_24)
    {
        sWhy = "d3dx reference: the x87 precision did not switch to 24-bit";
        return false;
    }
    D3dxEvalBlock(kFn, pfnRef, uFirst, vIn, vRef);
    D3dxEvalBlock(kFn, kFn.pfnPort, uFirst, vIn, vPort);
    return true;
}

std::string D3dxReferenceSource()
{
    return "in-process " + sRefDll;
}

void D3dxReferenceClose()
{
}

int D3dxRefWriteFile(const char* pcPath)
{
    std::string sWhy;
    std::string sDll;
    if (!OpenPinnedDll(sWhy, sDll))
    {
        printf("d3dx-ref: %s\n", sWhy.c_str());
        return 3;
    }
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    FILE* pFile = fopen(pcPath, "wb");
    if (!pFile)
    {
        printf("d3dx-ref: cannot write %s\n", pcPath);
        return 4;
    }
    const unsigned int auHead[3] = {D3DX_CORPUS_CASES, D3DX_CORPUS_BLOCK, uCount};
    bool bOk = fwrite(D3DX_REF_MAGIC, 1, sizeof(D3DX_REF_MAGIC), pFile) == sizeof(D3DX_REF_MAGIC) &&
               fwrite(auHead, sizeof(auHead), 1, pFile) == 1;
    std::vector<unsigned int> out;
    for (unsigned int f = 0; bOk && f < uCount; ++f)
    {
        const D3dxCorpusFn& kFn = pFns[f];
        const D3dxEvalFn pfnRef = RefFor(kFn.pcName);
        if (!pfnRef)
        {
            printf("d3dx-ref: no reference for %s\n", kFn.pcName);
            fclose(pFile);
            return 5;
        }
        char acName[D3DX_REF_NAME];
        memset(acName, 0, sizeof(acName));
        strncpy(acName, kFn.pcName, sizeof(acName) - 1);
        const unsigned int auFn[3] = {kFn.uInWords, kFn.uOutWords, kFn.uVariants};
        bOk = fwrite(acName, sizeof(acName), 1, pFile) == 1 && fwrite(auFn, sizeof(auFn), 1, pFile) == 1;
        for (unsigned int b = 0; bOk && b < D3DX_CORPUS_CASES / D3DX_CORPUS_BLOCK; ++b)
        {
            RefBlock(kFn, pfnRef, b, out);
            bOk = fwrite(&out[0], sizeof(unsigned int), out.size(), pFile) == out.size();
        }
    }
    bOk = fclose(pFile) == 0 && bOk;
    if (!bOk)
    {
        printf("d3dx-ref: write failed %s\n", pcPath);
        return 4;
    }
    printf("d3dx-ref: %u functions from %s\n", uCount, sDll.c_str());
    return 0;
}
