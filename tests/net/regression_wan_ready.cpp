#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string>

#include "nettest.h"
#include "testutil.h"

extern bool gGalaxyInitializedStub;

namespace
{
struct WanReadyFixture
{
    ConnectType eType;
    bool bGalaxy;

    WanReadyFixture() : eType(NetComm::GetConnectType()), bGalaxy(gGalaxyInitializedStub)
    {
    }

    ~WanReadyFixture()
    {
        NetComm::SetConnectType(eType);
        gGalaxyInitializedStub = bGalaxy;
    }
};
}

TEST_CASE_NAMED(FRegressionWanReadyTest1, "Net::RegressionWanReady::an online session is not ready without an initialized Galaxy", "[EngineFilter]")
{
    WanReadyFixture f;
    NetComm::SetConnectType(CT_WAN);
    gGalaxyInitializedStub = false;
    CHECK_FALSE(NetComm::IsWanReady());
    gGalaxyInitializedStub = true;
    CHECK(NetComm::IsWanReady());
}

TEST_CASE_NAMED(FRegressionWanReadyTest2, "Net::RegressionWanReady::a LAN session is ready without Galaxy", "[EngineFilter]")
{
    WanReadyFixture f;
    gGalaxyInitializedStub = false;
    NetComm::SetConnectType(CT_LAN);
    CHECK(NetComm::IsWanReady());
    NetComm::SetConnectType(CT_LINK);
    CHECK(NetComm::IsWanReady());
}
