#include "PebbleFL/pc/pcD3dxPortX64.h"

#include "PebbleFL/pc/pcD3dxX87.h"

namespace
{
float X87NaN(float fA, float fB, float fResult)
{
    if (!IsNaN(fA) || !IsNaN(fB))
    {
        return fResult;
    }
    const unsigned int uA = FloatBits(fA) | 0x00400000u;
    const unsigned int uB = FloatBits(fB) | 0x00400000u;
    const unsigned int uSigA = uA & 0x007FFFFFu;
    const unsigned int uSigB = uB & 0x007FFFFFu;
    if (uSigA != uSigB)
    {
        return BitsFloat(uSigA > uSigB ? uA : uB);
    }
    return BitsFloat(uA < uB ? uA : uB);
}

float X87Mul(float fA, float fB)
{
    return X87NaN(fA, fB, fA * fB);
}

float X87Add(float fA, float fB)
{
    return X87NaN(fA, fB, fA + fB);
}

float X87Sub(float fA, float fB)
{
    return X87NaN(fA, fB, fA - fB);
}

float X87OneMinusMinus(float fA, float fB)
{
    return X87NaN(fA, fB, (float)((1.0 - (double)fA) - (double)fB));
}
}

namespace PcD3dx
{
D3DXMATRIX* MatrixRotationQuaternion(D3DXMATRIX* pOut, const D3DXQUATERNION* pQ)
{
    const float fX = Quiet(pQ->x);
    const float fY = Quiet(pQ->y);
    const float fZ = Quiet(pQ->z);
    const float fW = Quiet(pQ->w);
    const float fX2 = fX + fX;
    const float fY2 = fY + fY;
    const float fZ2 = fZ + fZ;
    const float fWX = X87Mul(fW, fX2);
    const float fWY = X87Mul(fW, fY2);
    const float fWZ = X87Mul(fW, fZ2);
    const float fXX = X87Mul(fX2, fX);
    const float fXY = X87Mul(fX, fY2);
    const float fXZ = X87Mul(fX, fZ2);
    const float fYY = X87Mul(fY2, fY);
    const float fYZ = X87Mul(fY, fZ2);
    const float fZZ = X87Mul(fZ2, fZ);

    pOut->_11 = X87OneMinusMinus(fYY, fZZ);
    pOut->_12 = X87Add(fXY, fWZ);
    pOut->_13 = X87Sub(fXZ, fWY);
    pOut->_14 = 0.0f;
    pOut->_21 = X87Sub(fXY, fWZ);
    pOut->_22 = X87OneMinusMinus(fXX, fZZ);
    pOut->_23 = X87Add(fYZ, fWX);
    pOut->_24 = 0.0f;
    pOut->_31 = X87Add(fWY, fXZ);
    pOut->_32 = X87Sub(fYZ, fWX);
    pOut->_33 = X87OneMinusMinus(fXX, fYY);
    pOut->_34 = 0.0f;
    pOut->_41 = 0.0f;
    pOut->_42 = 0.0f;
    pOut->_43 = 0.0f;
    pOut->_44 = 1.0f;
    return pOut;
}
}
