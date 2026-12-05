#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>
#include <string>

#include "testutil.h"
#include "Battlefront2/Source/VoiceChatNode.h"
#include "Battlefront2/Source/VoiceChatUtil.h"

namespace
{

void BuildHeader(unsigned char* pBitmap, bool bRelay, unsigned int uiSender, unsigned int uiReceiver)
{
    const unsigned int uiLog2 = 6;
    memset(pBitmap, 0, 9);
    VoiceChat::SetBits(pBitmap, bRelay ? 1 : 0, 0, 1);
    VoiceChat::SetBits(pBitmap, uiSender, 12, uiLog2);
    if (!bRelay)
    {
        VoiceChat::SetBits(pBitmap, uiReceiver, 12 + uiLog2, uiLog2);
    }
}

}

TEST_CASE_NAMED(FVoiceChatHeaderTest1, "Unit::VoiceChatHeader::voice chat header rejects out of range node ids", "[EngineFilter]")
{
    const unsigned int uiNodes = 0x32;
    const unsigned int uiLog2 = 6;
    unsigned char acBitmap[9];

    BuildHeader(acBitmap, true, 63, 0);
    CHECK_FALSE(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));
    BuildHeader(acBitmap, true, 50, 0);
    CHECK_FALSE(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));
    BuildHeader(acBitmap, true, 49, 0);
    CHECK(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));

    BuildHeader(acBitmap, false, 63, 1);
    CHECK_FALSE(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));
    BuildHeader(acBitmap, false, 1, 63);
    CHECK_FALSE(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));
    BuildHeader(acBitmap, false, 1, 50);
    CHECK_FALSE(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));
    BuildHeader(acBitmap, false, 0, 49);
    CHECK(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2));

    for (unsigned int uiSender = 0; uiSender < 64; ++uiSender)
    {
        BuildHeader(acBitmap, true, uiSender, 0);
        CHECK(VoiceChat::Node::Header::HasValidNodes(acBitmap, uiNodes, uiLog2) == (uiSender < uiNodes));
    }
}

TEST_CASE_NAMED(FVoiceChatHeaderTest4, "Unit::VoiceChatHeader::voice chat header bitmap holds a relay header", "[EngineFilter]")
{
    const unsigned int uiNodes = 0x32;
    const unsigned int uiNodesLog2 = 6;
    CHECK(VoiceChat::Node::Header::GetMaxBytes(uiNodes, uiNodesLog2) == 9);
    CHECK(VoiceChat::Node::Header::GetMaxBytes(uiNodes, uiNodesLog2) * 8 >= 12 + uiNodesLog2 + uiNodes);
}

TEST_CASE_NAMED(FVoiceChatHeaderTest5, "Unit::VoiceChatHeader::voice chat header bitmap holds every header format", "[EngineFilter]")
{
    for (unsigned int uiNodes = 1; uiNodes < 256; ++uiNodes)
    {
        for (unsigned int uiNodesLog2 = 1; uiNodesLog2 <= 8; ++uiNodesLog2)
        {
            const unsigned int uiBits = VoiceChat::Node::Header::GetMaxBytes(uiNodes, uiNodesLog2) * 8;
            CHECK(uiBits >= 12 + uiNodesLog2 + uiNodes);
            CHECK(uiBits >= 12 + 2 * uiNodesLog2);
        }
    }
}
