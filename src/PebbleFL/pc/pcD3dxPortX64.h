#pragma once

#include "PebbleFL/pc/pcD3dxMath.h"

namespace PcD3dx
{
D3DXMATRIX* MatrixRotationQuaternion(D3DXMATRIX* pOut, const D3DXQUATERNION* pQ);
}
