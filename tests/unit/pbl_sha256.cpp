#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>
#include <vector>

#include "gate/gate_keys.h"
#include "PebbleFL/Common/PblSha256.h"

namespace
{

std::string Hex(const void* pData, size_t uiSize)
{
    unsigned char aucHash[PBL_SHA256_BYTES];
    PblSha256(pData, uiSize, aucHash);
    static const char kacDigits[] = "0123456789abcdef";
    std::string sHex;
    for (unsigned int i = 0; i < PBL_SHA256_BYTES; ++i)
    {
        sHex += kacDigits[aucHash[i] >> 4];
        sHex += kacDigits[aucHash[i] & 15];
    }
    return sHex;
}

}

TEST_CASE_NAMED(FSha256Test1, "Unit::Sha256::FIPS 180-4 vectors", "[SmokeFilter]")
{
    CHECK(Hex("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(Hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char* pcLong = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(Hex(pcLong, 56) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST_CASE_NAMED(FSha256Test2, "Unit::Sha256::matches the gate hash", "[SmokeFilter]")
{
    std::vector<unsigned char> kBytes(4096);
    for (size_t i = 0; i < kBytes.size(); ++i)
    {
        kBytes[i] = (unsigned char)(i * 131 + (i >> 8) * 7 + 3);
    }
    for (size_t uiSize = 0; uiSize <= kBytes.size(); uiSize += (uiSize < 200 ? 1 : 487))
    {
        CHECK(Hex(&kBytes[0], uiSize) == Gate::LowerText(Gate::Sha256Hex(&kBytes[0], uiSize)));
    }
    CHECK(Hex(&kBytes[0], kBytes.size()) == Gate::LowerText(Gate::Sha256Hex(&kBytes[0], kBytes.size())));
}
