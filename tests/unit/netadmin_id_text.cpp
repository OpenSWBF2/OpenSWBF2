#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>
#include <string>

#include "testutil.h"
#include "Battlefront2/Source/NetAdminIdText.h"
#include "Battlefront2/Source/NetComm.h"

namespace
{

}

TEST_CASE_NAMED(FNetadminIdTextTest3, "Unit::NetadminIdText::net peer lookup covers dests and join slots only", "[EngineFilter]")
{
    for (int i = -2; i < 140; ++i)
    {
        CAPTURE(i);
        const NetSocketPeerRecord* pPeer = NetCommP::GetPeer(i);
        const bool bValid = (i >= 0 && i < MAX_DESTS) || (i >= 69 && i < 69 + 64);
        CHECK((pPeer != 0) == bValid);
        if (pPeer)
        {
            CHECK(&pPeer->mGalaxyId.value == NetCommP::GetAddr(i));
        }
    }
}
