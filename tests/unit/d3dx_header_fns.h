struct D3dxHeaderFn
{
    const char* pcName;
    unsigned int uInWords;
    unsigned int uOutWords;
    unsigned int uVariants;
    void (*pfnEval)(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut);
};

namespace
{
float WordFloat(unsigned int uWord)
{
    float f;
    memcpy(&f, &uWord, sizeof(f));
    return f;
}

unsigned int FloatWord(float f)
{
    unsigned int uWord;
    memcpy(&uWord, &f, sizeof(uWord));
    return uWord;
}

void LoadVec3(const unsigned int* puIn, D3DXVECTOR3& v)
{
    memcpy(&v, puIn, 3 * sizeof(unsigned int));
}

void StoreWords(const void* pSrc, unsigned int uWords, unsigned int* puOut)
{
    memcpy(puOut, pSrc, uWords * sizeof(unsigned int));
}

void Vec3Default(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    unsigned int auBuf[3];
    memcpy(auBuf, puIn, sizeof(auBuf));
    ::new (auBuf) D3DXVECTOR3();
    StoreWords(auBuf, 3, puOut);
}

void Vec3Ctor(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR3 v(WordFloat(puIn[0]), WordFloat(puIn[1]), WordFloat(puIn[2]));
    StoreWords(&v, 3, puOut);
}

void Vec3Minus(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    D3DXVECTOR3 r = a - b;
    StoreWords(&r, 3, puOut);
}

void Vec3PlusAssign(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    a += uVariant == 0 ? b : a;
    StoreWords(&a, 3, puOut);
}

void Vec3MinusAssign(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    a -= uVariant == 0 ? b : a;
    StoreWords(&a, 3, puOut);
}

void Vec4Default(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    unsigned int auBuf[4];
    memcpy(auBuf, puIn, sizeof(auBuf));
    ::new (auBuf) D3DXVECTOR4();
    StoreWords(auBuf, 4, puOut);
}

void Vec4Ctor(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR4 v(WordFloat(puIn[0]), WordFloat(puIn[1]), WordFloat(puIn[2]), WordFloat(puIn[3]));
    StoreWords(&v, 4, puOut);
}

void Vec4FloatPtr(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR4 v(WordFloat(puIn[0]), WordFloat(puIn[1]), WordFloat(puIn[2]), WordFloat(puIn[3]));
    FLOAT* pf = v;
    puOut[0] = (unsigned int)((char*)pf - (char*)&v);
    for (unsigned int i = 0; i < 4; ++i)
    {
        puOut[1 + i] = FloatWord(pf[i]);
    }
}

void Vec4Equal(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR4 a(WordFloat(puIn[0]), WordFloat(puIn[1]), WordFloat(puIn[2]), WordFloat(puIn[3]));
    const unsigned int* puB = uVariant == 0 ? puIn + 4 : puIn;
    D3DXVECTOR4 b(WordFloat(puB[0]), WordFloat(puB[1]), WordFloat(puB[2]), WordFloat(puB[3]));
    if (uVariant == 2)
    {
        b.w = WordFloat(puIn[7]);
    }
    puOut[0] = (unsigned int)(a == b);
}

void MatrixDefault(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    unsigned int auBuf[16];
    memcpy(auBuf, puIn, sizeof(auBuf));
    if (uVariant == 0)
    {
        ::new (auBuf) D3DXMATRIX();
    }
    else
    {
        ::new (auBuf) _D3DXMATRIXA16();
    }
    StoreWords(auBuf, 16, puOut);
}

void MatrixCtor(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    float af[16];
    for (unsigned int i = 0; i < 16; ++i)
    {
        af[i] = WordFloat(puIn[i]);
    }
    if (uVariant == 0)
    {
        D3DXMATRIX m(af[0], af[1], af[2], af[3], af[4], af[5], af[6], af[7], af[8], af[9], af[10], af[11], af[12],
                     af[13], af[14], af[15]);
        StoreWords(&m, 16, puOut);
    }
    else
    {
        D3DXMATRIXA16 m(af[0], af[1], af[2], af[3], af[4], af[5], af[6], af[7], af[8], af[9], af[10], af[11], af[12],
                        af[13], af[14], af[15]);
        StoreWords(&m, 16, puOut);
    }
}

void MatrixIdentity(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXMATRIX m;
    memcpy(&m, puIn, sizeof(m));
    D3DXMATRIX* pRet = D3DXMatrixIdentity(&m);
    StoreWords(&m, 16, puOut);
    puOut[16] = (unsigned int)(pRet == &m);
}

void QuaternionDefault(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    unsigned int auBuf[4];
    memcpy(auBuf, puIn, sizeof(auBuf));
    ::new (auBuf) D3DXQUATERNION();
    StoreWords(auBuf, 4, puOut);
}

typedef D3DXVECTOR3* (*Vec3BinaryFn)(D3DXVECTOR3*, const D3DXVECTOR3*, const D3DXVECTOR3*);

void Vec3Binary(Vec3BinaryFn pfn, const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    D3DXVECTOR3 o;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    LoadVec3(puIn + 6, o);
    D3DXVECTOR3* pOut = uVariant == 0 ? &o : (uVariant == 1 ? &a : &b);
    D3DXVECTOR3* pRet = pfn(pOut, &a, &b);
    StoreWords(pOut, 3, puOut);
    puOut[3] = (unsigned int)(pRet == pOut);
}

D3DXVECTOR3* CallAdd(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    return D3DXVec3Add(pOut, pV1, pV2);
}

D3DXVECTOR3* CallSubtract(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    return D3DXVec3Subtract(pOut, pV1, pV2);
}

D3DXVECTOR3* CallCross(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    return D3DXVec3Cross(pOut, pV1, pV2);
}

void Vec3AddEval(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    Vec3Binary(CallAdd, puIn, uVariant, puOut);
}

void Vec3SubtractEval(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    Vec3Binary(CallSubtract, puIn, uVariant, puOut);
}

void Vec3CrossEval(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    Vec3Binary(CallCross, puIn, uVariant, puOut);
}

void Vec3DotEval(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    puOut[0] = FloatWord(D3DXVec3Dot(&a, &b));
}

void Vec3LengthEval(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    LoadVec3(puIn, a);
    puOut[0] = FloatWord(D3DXVec3Length(&a));
}

void Vec3LengthSqEval(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    LoadVec3(puIn, a);
    puOut[0] = FloatWord(D3DXVec3LengthSq(&a));
}

void Vec3LerpEval(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 b;
    D3DXVECTOR3 o;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, b);
    LoadVec3(puIn + 6, o);
    D3DXVECTOR3* pOut = uVariant == 0 ? &o : (uVariant == 1 ? &a : &b);
    D3DXVECTOR3* pRet = D3DXVec3Lerp(pOut, &a, &b, WordFloat(puIn[9]));
    StoreWords(pOut, 3, puOut);
    puOut[3] = (unsigned int)(pRet == pOut);
}

void Vec3ScaleEval(const unsigned int* puIn, unsigned int uVariant, unsigned int* puOut)
{
    D3DXVECTOR3 a;
    D3DXVECTOR3 o;
    LoadVec3(puIn, a);
    LoadVec3(puIn + 3, o);
    D3DXVECTOR3* pOut = uVariant == 0 ? &o : &a;
    D3DXVECTOR3* pRet = D3DXVec3Scale(pOut, &a, WordFloat(puIn[6]));
    StoreWords(pOut, 3, puOut);
    puOut[3] = (unsigned int)(pRet == pOut);
}

void MatrixA16New(const unsigned int* puIn, unsigned int, unsigned int* puOut)
{
    const unsigned int uCount = 1 + puIn[0] % 7;
    D3DXMATRIXA16* pm = new D3DXMATRIXA16[uCount];
    const unsigned char uOffset = ((const unsigned char*)pm)[-1];
    puOut[0] = (unsigned int)((UINT_PTR)pm & 15);
    puOut[1] = (unsigned int)(uOffset >= 1 && uOffset <= 16);
    memset(pm, 0xA5, uCount * sizeof(D3DXMATRIXA16));
    delete[] pm;
}

const D3dxHeaderFn kFns[] = {
    {"Vec3Default", 3, 3, 1, Vec3Default},
    {"Vec3Ctor", 3, 3, 1, Vec3Ctor},
    {"Vec3Minus", 6, 3, 1, Vec3Minus},
    {"Vec3PlusAssign", 6, 3, 2, Vec3PlusAssign},
    {"Vec3MinusAssign", 6, 3, 2, Vec3MinusAssign},
    {"Vec4Default", 4, 4, 1, Vec4Default},
    {"Vec4Ctor", 4, 4, 1, Vec4Ctor},
    {"Vec4FloatPtr", 4, 5, 1, Vec4FloatPtr},
    {"Vec4Equal", 8, 1, 3, Vec4Equal},
    {"MatrixDefault", 16, 16, 2, MatrixDefault},
    {"MatrixCtor", 16, 16, 2, MatrixCtor},
    {"MatrixIdentity", 16, 17, 1, MatrixIdentity},
    {"QuaternionDefault", 4, 4, 1, QuaternionDefault},
    {"Vec3Add", 9, 4, 3, Vec3AddEval},
    {"Vec3Subtract", 9, 4, 3, Vec3SubtractEval},
    {"Vec3Cross", 9, 4, 3, Vec3CrossEval},
    {"Vec3Dot", 6, 1, 1, Vec3DotEval},
    {"Vec3Length", 3, 1, 1, Vec3LengthEval},
    {"Vec3LengthSq", 3, 1, 1, Vec3LengthSqEval},
    {"Vec3Lerp", 10, 4, 3, Vec3LerpEval},
    {"Vec3Scale", 7, 4, 2, Vec3ScaleEval},
    {"MatrixA16New", 1, 2, 1, MatrixA16New},
};

struct HoldMatrixA16
{
    char c;
    D3DXMATRIXA16 mat;
};
}

const D3dxHeaderFn* D3DX_HEADER_FNS(unsigned int& uCount)
{
    uCount = sizeof(kFns) / sizeof(kFns[0]);
    return kFns;
}

#define D3DX_HEADER_VEC3(T) sizeof(T), __alignof(T), offsetof(T, x), offsetof(T, y), offsetof(T, z)
#define D3DX_HEADER_VEC4(T) D3DX_HEADER_VEC3(T), offsetof(T, w)
#define D3DX_HEADER_MATRIX(T)                                                                                          \
    sizeof(T), __alignof(T), offsetof(T, _11), offsetof(T, _12), offsetof(T, _13), offsetof(T, _14), offsetof(T, _21), \
        offsetof(T, _22), offsetof(T, _23), offsetof(T, _24), offsetof(T, _31), offsetof(T, _32), offsetof(T, _33),    \
        offsetof(T, _34), offsetof(T, _41), offsetof(T, _42), offsetof(T, _43), offsetof(T, _44), offsetof(T, m),      \
        sizeof(((T*)0)->m)

unsigned int D3DX_HEADER_LAYOUT(unsigned int* puOut, unsigned int uMax)
{
    const unsigned int auLayout[] = {
        D3DX_HEADER_VEC3(D3DXVECTOR3),     D3DX_HEADER_VEC4(D3DXVECTOR4),
        D3DX_HEADER_VEC4(D3DXQUATERNION),  D3DX_HEADER_MATRIX(D3DXMATRIX),
        D3DX_HEADER_MATRIX(_D3DXMATRIXA16), D3DX_HEADER_MATRIX(D3DXMATRIXA16),
        sizeof(HoldMatrixA16),             __alignof(HoldMatrixA16),
        offsetof(HoldMatrixA16, mat),      sizeof(D3DXMATRIXA16[3]),
    };
    const unsigned int uCount = sizeof(auLayout) / sizeof(auLayout[0]);
    for (unsigned int i = 0; i < uCount && i < uMax; ++i)
    {
        puOut[i] = auLayout[i];
    }
    return uCount;
}
