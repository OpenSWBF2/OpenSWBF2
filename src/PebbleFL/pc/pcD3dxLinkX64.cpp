#include "PebbleFL/pc/pcD3dxMath.h"

#include "PebbleFL/pc/pcD3dxPort.h"

extern "C"
{
D3DXMATRIX* WINAPI D3DXMatrixRotationQuaternion(D3DXMATRIX* pOut, CONST D3DXQUATERNION* pQ)
{
    return PcD3dx::MatrixRotationQuaternion(pOut, pQ);
}
}
