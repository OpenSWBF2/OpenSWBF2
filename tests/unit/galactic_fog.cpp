#include "unit/galactic_testing.h"

#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"

using namespace GalacticTesting;

TEST_CASE_NAMED(FGalacticFogShips, "Unit::GalacticFog::A known fleet size names only the strongest ship", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() &&
           (GalacticSim::Planet(uPlanet).iOwner != (int)uEmpire || GalacticFog::Know(uPlanet, (int)uRebel).bFleetCount))
    {
        ++uPlanet;
    }
    REQUIRE(uPlanet < GalacticSim::Planets());
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticSim::ObjectAt(i).uPlanet == uPlanet)
        {
            GalacticSim::EditObject(i).bAlive = false;
        }
    }
    const unsigned int uSmall = Place(uPlanet, uEmpire, "Tartan_Patrol_Cruiser");
    const unsigned int uStrong = Place(uPlanet, uEmpire, "Acclamator_Assault_Ship");
    const unsigned int uTwin = Place(uPlanet, uEmpire, "Acclamator_Assault_Ship");
    const int iViewer = (int)uRebel;
    CHECK_FALSE(GalacticFog::ShipNamed(uStrong, iViewer));

    const unsigned int uNever = ~0u;
    const unsigned int uSpy = 0;
    REQUIRE(GalacticFog::AddSource(iViewer, uPlanet, GalacticFog::kFleetCount, uNever, uSpy, 0));
    REQUIRE(GalacticFog::Know(uPlanet, iViewer).bFleetCount);
    CHECK_FALSE(GalacticFog::ShipNamed(uSmall, iViewer));
    CHECK_FALSE(GalacticFog::ShipNamed(uStrong, iViewer));
    CHECK(GalacticFog::ShipNamed(uStrong, (int)uEmpire));

    REQUIRE(GalacticFog::AddSource(iViewer, uPlanet, GalacticFog::kStrongestShip, uNever, uSpy, 1));
    CHECK_FALSE(GalacticFog::ShipNamed(uSmall, iViewer));
    CHECK(GalacticFog::ShipNamed(uStrong, iViewer));
    CHECK(GalacticFog::ShipNamed(uTwin, iViewer));

    REQUIRE(GalacticFog::AddSource(iViewer, uPlanet, GalacticFog::kFleetContents, uNever, uSpy, 2));
    CHECK(GalacticFog::ShipNamed(uSmall, iViewer));
}
