#ifdef OPENSWBF2_TEST

#include "AutomationTest.h"
#include "pcCrash.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBootAddrSpaceTest, "Boot.AddrSpace", EAutomationTestFlags::ProductFilter)

bool FBootAddrSpaceTest::RunTest(char const* pcParameters)
{
    char const* pcFault = pcCrash::HogLayoutFault();
    if (pcFault)
    {
        AddError("%s", pcFault);
    }
    return TestEqual("parameters", pcParameters, "");
}

#endif
