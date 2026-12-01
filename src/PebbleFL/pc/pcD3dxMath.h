#pragma once

#include <d3d9.h>
#include <limits.h>
#include <math.h>

#define D3DX_FILTER_NONE (1 << 0)

struct D3DXVECTOR3 : public D3DVECTOR
{
public:
    D3DXVECTOR3() {}
    D3DXVECTOR3(FLOAT fX, FLOAT fY, FLOAT fZ);

    D3DXVECTOR3& operator+=(const D3DXVECTOR3& vOther);
    D3DXVECTOR3& operator-=(const D3DXVECTOR3& vOther);

    D3DXVECTOR3 operator-(const D3DXVECTOR3& vOther) const;
};

struct D3DXVECTOR4
{
public:
    D3DXVECTOR4() {}
    D3DXVECTOR4(FLOAT fX, FLOAT fY, FLOAT fZ, FLOAT fW);

    operator FLOAT*();

    BOOL operator==(const D3DXVECTOR4& vOther) const;

public:
    FLOAT x, y, z, w;
};

struct D3DXMATRIX : public D3DMATRIX
{
public:
    D3DXMATRIX() {}
    D3DXMATRIX(FLOAT f11, FLOAT f12, FLOAT f13, FLOAT f14,
               FLOAT f21, FLOAT f22, FLOAT f23, FLOAT f24,
               FLOAT f31, FLOAT f32, FLOAT f33, FLOAT f34,
               FLOAT f41, FLOAT f42, FLOAT f43, FLOAT f44);
};

struct _D3DXMATRIXA16 : public D3DXMATRIX
{
    _D3DXMATRIXA16() {}
    _D3DXMATRIXA16(FLOAT f11, FLOAT f12, FLOAT f13, FLOAT f14,
                   FLOAT f21, FLOAT f22, FLOAT f23, FLOAT f24,
                   FLOAT f31, FLOAT f32, FLOAT f33, FLOAT f34,
                   FLOAT f41, FLOAT f42, FLOAT f43, FLOAT f44);

    void* operator new(size_t uSize) = delete;
    void* operator new[](size_t uSize);

    void operator delete(void* pMem) = delete;

    void operator delete[](void* pMem);
};

typedef __declspec(align(16)) _D3DXMATRIXA16 D3DXMATRIXA16;

struct D3DXQUATERNION
{
public:
    D3DXQUATERNION() {}

    FLOAT x, y, z, w;
};

__forceinline D3DXVECTOR3::D3DXVECTOR3(FLOAT fX, FLOAT fY, FLOAT fZ)
{
    x = fX;
    y = fY;
    z = fZ;
}

__forceinline D3DXVECTOR3& D3DXVECTOR3::operator+=(const D3DXVECTOR3& vOther)
{
    x += vOther.x;
    y += vOther.y;
    z += vOther.z;
    return *this;
}

__forceinline D3DXVECTOR3& D3DXVECTOR3::operator-=(const D3DXVECTOR3& vOther)
{
    x -= vOther.x;
    y -= vOther.y;
    z -= vOther.z;
    return *this;
}

__forceinline D3DXVECTOR3 D3DXVECTOR3::operator-(const D3DXVECTOR3& vOther) const
{
    return D3DXVECTOR3(x - vOther.x, y - vOther.y, z - vOther.z);
}

__forceinline D3DXVECTOR4::D3DXVECTOR4(FLOAT fX, FLOAT fY, FLOAT fZ, FLOAT fW)
{
    x = fX;
    y = fY;
    z = fZ;
    w = fW;
}

__forceinline D3DXVECTOR4::operator FLOAT*()
{
    return (FLOAT*)&x;
}

__forceinline BOOL D3DXVECTOR4::operator==(const D3DXVECTOR4& vOther) const
{
    return x == vOther.x && y == vOther.y && z == vOther.z && w == vOther.w;
}

__forceinline D3DXMATRIX::D3DXMATRIX(FLOAT f11, FLOAT f12, FLOAT f13, FLOAT f14,
                                     FLOAT f21, FLOAT f22, FLOAT f23, FLOAT f24,
                                     FLOAT f31, FLOAT f32, FLOAT f33, FLOAT f34,
                                     FLOAT f41, FLOAT f42, FLOAT f43, FLOAT f44)
{
    _11 = f11; _12 = f12; _13 = f13; _14 = f14;
    _21 = f21; _22 = f22; _23 = f23; _24 = f24;
    _31 = f31; _32 = f32; _33 = f33; _34 = f34;
    _41 = f41; _42 = f42; _43 = f43; _44 = f44;
}

__forceinline _D3DXMATRIXA16::_D3DXMATRIXA16(FLOAT f11, FLOAT f12, FLOAT f13, FLOAT f14,
                                             FLOAT f21, FLOAT f22, FLOAT f23, FLOAT f24,
                                             FLOAT f31, FLOAT f32, FLOAT f33, FLOAT f34,
                                             FLOAT f41, FLOAT f42, FLOAT f43, FLOAT f44)
    : D3DXMATRIX(f11, f12, f13, f14,
                 f21, f22, f23, f24,
                 f31, f32, f33, f34,
                 f41, f42, f43, f44)
{
}

__forceinline void* _D3DXMATRIXA16::operator new[](size_t uSize)
{
    if (uSize > (SIZE_MAX - 16))
    {
        return NULL;
    }
    LPBYTE pBytes = ::new BYTE[uSize + 16];
    if (pBytes)
    {
        BYTE uOffset = (BYTE)(16 - ((UINT_PTR)pBytes & 15));
        pBytes += uOffset;
        pBytes[-1] = uOffset;
    }
    return pBytes;
}

__forceinline void _D3DXMATRIXA16::operator delete[](void* pMem)
{
    if (pMem)
    {
        BYTE* pBytes = static_cast<BYTE*>(pMem);
        pBytes -= pBytes[-1];
        ::delete[] pBytes;
    }
}

__forceinline FLOAT D3DXVec3Length(const D3DXVECTOR3* pV)
{
    return sqrtf(pV->x * pV->x + pV->y * pV->y + pV->z * pV->z);
}

__forceinline FLOAT D3DXVec3LengthSq(const D3DXVECTOR3* pV)
{
    return pV->x * pV->x + pV->y * pV->y + pV->z * pV->z;
}

__forceinline FLOAT D3DXVec3Dot(const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    return pV1->x * pV2->x + pV1->y * pV2->y + pV1->z * pV2->z;
}

__forceinline D3DXVECTOR3* D3DXVec3Cross(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    D3DXVECTOR3 vCross;
    vCross.x = pV1->y * pV2->z - pV1->z * pV2->y;
    vCross.y = pV1->z * pV2->x - pV1->x * pV2->z;
    vCross.z = pV1->x * pV2->y - pV1->y * pV2->x;
    *pOut = vCross;
    return pOut;
}

__forceinline D3DXVECTOR3* D3DXVec3Add(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    pOut->x = pV1->x + pV2->x;
    pOut->y = pV1->y + pV2->y;
    pOut->z = pV1->z + pV2->z;
    return pOut;
}

__forceinline D3DXVECTOR3* D3DXVec3Subtract(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2)
{
    pOut->x = pV1->x - pV2->x;
    pOut->y = pV1->y - pV2->y;
    pOut->z = pV1->z - pV2->z;
    return pOut;
}

__forceinline D3DXVECTOR3* D3DXVec3Scale(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV, FLOAT fScale)
{
    pOut->x = pV->x * fScale;
    pOut->y = pV->y * fScale;
    pOut->z = pV->z * fScale;
    return pOut;
}

__forceinline D3DXVECTOR3* D3DXVec3Lerp(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV1, const D3DXVECTOR3* pV2, FLOAT fT)
{
    pOut->x = pV1->x + fT * (pV2->x - pV1->x);
    pOut->y = pV1->y + fT * (pV2->y - pV1->y);
    pOut->z = pV1->z + fT * (pV2->z - pV1->z);
    return pOut;
}

__forceinline D3DXMATRIX* D3DXMatrixIdentity(D3DXMATRIX* pOut)
{
    pOut->m[0][1] = pOut->m[0][2] = pOut->m[0][3] =
    pOut->m[1][0] = pOut->m[1][2] = pOut->m[1][3] =
    pOut->m[2][0] = pOut->m[2][1] = pOut->m[2][3] =
    pOut->m[3][0] = pOut->m[3][1] = pOut->m[3][2] = 0.0f;

    pOut->m[0][0] = pOut->m[1][1] = pOut->m[2][2] = pOut->m[3][3] = 1.0f;
    return pOut;
}

extern "C"
{
D3DXVECTOR3* WINAPI D3DXVec3Normalize(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV);
D3DXVECTOR3* WINAPI D3DXVec3TransformCoord(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV, const D3DXMATRIX* pM);
D3DXVECTOR3* WINAPI D3DXVec3TransformNormal(D3DXVECTOR3* pOut, const D3DXVECTOR3* pV, const D3DXMATRIX* pM);
D3DXVECTOR4* WINAPI D3DXVec4Transform(D3DXVECTOR4* pOut, const D3DXVECTOR4* pV, const D3DXMATRIX* pM);
D3DXMATRIX* WINAPI D3DXMatrixMultiply(D3DXMATRIX* pOut, const D3DXMATRIX* pM1, const D3DXMATRIX* pM2);
D3DXMATRIX* WINAPI D3DXMatrixInverse(D3DXMATRIX* pOut, FLOAT* pDeterminant, const D3DXMATRIX* pM);
D3DXMATRIX* WINAPI D3DXMatrixScaling(D3DXMATRIX* pOut, FLOAT fSx, FLOAT fSy, FLOAT fSz);
D3DXMATRIX* WINAPI D3DXMatrixRotationX(D3DXMATRIX* pOut, FLOAT fAngle);
D3DXMATRIX* WINAPI D3DXMatrixRotationY(D3DXMATRIX* pOut, FLOAT fAngle);
D3DXMATRIX* WINAPI D3DXMatrixRotationZ(D3DXMATRIX* pOut, FLOAT fAngle);
D3DXMATRIX* WINAPI D3DXMatrixRotationAxis(D3DXMATRIX* pOut, const D3DXVECTOR3* pV, FLOAT fAngle);
D3DXMATRIX* WINAPI D3DXMatrixRotationQuaternion(D3DXMATRIX* pOut, const D3DXQUATERNION* pQ);
D3DXQUATERNION* WINAPI D3DXQuaternionNormalize(D3DXQUATERNION* pOut, const D3DXQUATERNION* pQ);

HRESULT WINAPI D3DXCheckTextureRequirements(LPDIRECT3DDEVICE9 pDevice, UINT* pWidth, UINT* pHeight,
                                            UINT* pNumMipLevels, DWORD uUsage, D3DFORMAT* pFormat, D3DPOOL ePool);
HRESULT WINAPI D3DXLoadSurfaceFromSurface(LPDIRECT3DSURFACE9 pDestSurface, const PALETTEENTRY* pDestPalette,
                                          const RECT* pDestRect, LPDIRECT3DSURFACE9 pSrcSurface,
                                          const PALETTEENTRY* pSrcPalette, const RECT* pSrcRect, DWORD uFilter,
                                          D3DCOLOR uColorKey);
}
