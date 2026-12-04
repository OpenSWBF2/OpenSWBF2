#include "PblSha256.h"

#include <string.h>

namespace
{

const unsigned int kauiRound[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

unsigned int RotateRight(unsigned int uiValue, unsigned int uiBits)
{
    return (uiValue >> uiBits) | (uiValue << (32 - uiBits));
}

void Block(unsigned int* auiState, const unsigned char* pucBlock)
{
    unsigned int auiWord[64];
    for (unsigned int i = 0; i < 16; ++i)
    {
        auiWord[i] = ((unsigned int)pucBlock[i * 4] << 24) | ((unsigned int)pucBlock[i * 4 + 1] << 16) |
                     ((unsigned int)pucBlock[i * 4 + 2] << 8) | (unsigned int)pucBlock[i * 4 + 3];
    }
    for (unsigned int i = 16; i < 64; ++i)
    {
        const unsigned int uiS0 =
            RotateRight(auiWord[i - 15], 7) ^ RotateRight(auiWord[i - 15], 18) ^ (auiWord[i - 15] >> 3);
        const unsigned int uiS1 =
            RotateRight(auiWord[i - 2], 17) ^ RotateRight(auiWord[i - 2], 19) ^ (auiWord[i - 2] >> 10);
        auiWord[i] = auiWord[i - 16] + uiS0 + auiWord[i - 7] + uiS1;
    }

    unsigned int a = auiState[0];
    unsigned int b = auiState[1];
    unsigned int c = auiState[2];
    unsigned int d = auiState[3];
    unsigned int e = auiState[4];
    unsigned int f = auiState[5];
    unsigned int g = auiState[6];
    unsigned int h = auiState[7];
    for (unsigned int i = 0; i < 64; ++i)
    {
        const unsigned int uiS1 = RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
        const unsigned int uiChoose = (e & f) ^ (~e & g);
        const unsigned int uiTemp1 = h + uiS1 + uiChoose + kauiRound[i] + auiWord[i];
        const unsigned int uiS0 = RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
        const unsigned int uiMajority = (a & b) ^ (a & c) ^ (b & c);
        const unsigned int uiTemp2 = uiS0 + uiMajority;
        h = g;
        g = f;
        f = e;
        e = d + uiTemp1;
        d = c;
        c = b;
        b = a;
        a = uiTemp1 + uiTemp2;
    }
    auiState[0] += a;
    auiState[1] += b;
    auiState[2] += c;
    auiState[3] += d;
    auiState[4] += e;
    auiState[5] += f;
    auiState[6] += g;
    auiState[7] += h;
}

}

void PblSha256(const void* pData, size_t uiSize, unsigned char* pucHash)
{
    unsigned int auiState[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
    const unsigned char* pucData = (const unsigned char*)pData;
    size_t uiLeft = uiSize;
    while (uiLeft >= 64)
    {
        Block(auiState, pucData);
        pucData += 64;
        uiLeft -= 64;
    }

    unsigned char aucFinal[128];
    memset(aucFinal, 0, sizeof(aucFinal));
    if (uiLeft)
    {
        memcpy(aucFinal, pucData, uiLeft);
    }
    aucFinal[uiLeft] = 0x80;
    const size_t uiTail = (uiLeft < 56) ? 64 : 128;
    const unsigned long long uiBits = (unsigned long long)uiSize * 8;
    for (unsigned int i = 0; i < 8; ++i)
    {
        aucFinal[uiTail - 1 - i] = (unsigned char)(uiBits >> (i * 8));
    }
    Block(auiState, aucFinal);
    if (uiTail == 128)
    {
        Block(auiState, aucFinal + 64);
    }

    for (unsigned int i = 0; i < 8; ++i)
    {
        pucHash[i * 4] = (unsigned char)(auiState[i] >> 24);
        pucHash[i * 4 + 1] = (unsigned char)(auiState[i] >> 16);
        pucHash[i * 4 + 2] = (unsigned char)(auiState[i] >> 8);
        pucHash[i * 4 + 3] = (unsigned char)auiState[i];
    }
}
