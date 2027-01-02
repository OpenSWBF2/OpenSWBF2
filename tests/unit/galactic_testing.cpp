#include "unit/galactic_testing.h"

#include <process.h>
#include <string.h>

#include <filesystem>
#include <fstream>

#include "EawFL/FocInstall.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticTech.h"

namespace
{
FocCampaign::Start skStart;
bool sbMounted;
bool sbLoaded;
std::filesystem::path skOverlay;

void MountRetail()
{
    const char* const pcRoot = FocInstall::Root();
    SKIP_IF(pcRoot == 0, "no FoC install found");
    if (!sbMounted)
    {
        REQUIRE(FocVfs::MountUnder(pcRoot, "GameData"));
        REQUIRE(FocVfs::MountUnder(pcRoot, "corruption"));
        sbMounted = true;
    }
}

void Unload()
{
    if (sbLoaded)
    {
        FocDatabase::Unload();
        sbLoaded = false;
    }
    if (sbMounted)
    {
        FocVfs::Unmount();
        sbMounted = false;
    }
}

void Load()
{
    MountRetail();
    if (sbLoaded)
    {
        return;
    }
    if (!skOverlay.empty())
    {
        REQUIRE(FocVfs::Mount(skOverlay.string().c_str()));
    }
    REQUIRE(FocDatabase::Load());
    sbLoaded = true;
}

void WriteFile(const std::filesystem::path& kPath, const std::string& sText)
{
    std::ofstream kFile(kPath, std::ios::binary);
    kFile << sText;
    kFile.close();
    REQUIRE(kFile.good());
}

void Send(unsigned int uKind, unsigned int uSubject, unsigned int uTarget, int iValue, int iSender)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uKind;
    kCommand.aiArg[0] = (int)uSubject;
    kCommand.aiArg[1] = (int)uTarget;
    kCommand.aiArg[2] = iValue;
    kCommand.aiArg[3] = iSender;
    REQUIRE(GalacticSim::Push(kCommand));
    GalacticTesting::Step();
}
}

GalacticTesting::Overlay::Overlay()
{
    REQUIRE(skOverlay.empty());
    Unload();
    MountRetail();
    skOverlay = std::filesystem::temp_directory_path() / ("owb2_foc_overlay_" + std::to_string(_getpid()));
    std::filesystem::create_directories(skOverlay / "Data" / "XML");
    WriteFile(skOverlay / "Data" / "megafiles.xml", "<Mega_Files/>");
}

GalacticTesting::Overlay::~Overlay()
{
    Unload();
    std::error_code kError;
    std::filesystem::remove_all(skOverlay, kError);
    skOverlay.clear();
}

std::string GalacticTesting::Overlay::Retail(const char* pcFile) const
{
    size_t uSize = 0;
    char* const pcText = (char*)FocVfs::Read((std::string("DATA\\XML\\") + pcFile).c_str(), &uSize);
    CAPTURE(pcFile);
    REQUIRE(pcText);
    const std::string sText(pcText, uSize);
    FocVfs::Free(pcText);
    return sText;
}

void GalacticTesting::Overlay::NoAttacks()
{
    for (const char* pcPlan : { "ConquerOpponentPlan", "ConquerPiratePlan", "ContrastToReconnect", "CrushPlan",
                       "LiftBlockadePlan", "RaidPlan", "UnrestrictedGrabSpace", "UnrestrictedGrabLand" })
    {
        Write((std::string(pcPlan) + ".lua").c_str(),
              "require('pgevents')\nfunction Definitions() Category = 'Hack_Super_Weapon'\n"
              "TaskForce = { { 'MainForce', 'Fighter = 1' } } end\nfunction MainForce_Thread() end\n",
              "Scripts\\AI");
    }
}

void GalacticTesting::Overlay::Strengthen(const char* pcFile, const char* pcAbility, const char* pcCategories)
{
    std::string sText = Retail(pcFile);
    const std::string sName = std::string("Name=\"") + pcAbility + "\">";
    const size_t uName = sText.find(sName);
    REQUIRE(uName != std::string::npos);
    sText.insert(uName + sName.size(), std::string("<Unit_Strength_Category>") + pcCategories +
                                           "</Unit_Strength_Category><Unit_Strength_Factor>2.0</Unit_Strength_Factor>");
    Write(pcFile, sText);
}

void GalacticTesting::Overlay::Write(const char* pcFile, const std::string& sText, const char* pcFolder)
{
    const std::filesystem::path kFolder = skOverlay / "Data" / pcFolder;
    std::filesystem::create_directories(kFolder);
    WriteFile(kFolder / pcFile, sText);
}

GalacticTesting::Difficulty::Difficulty(int iLevel)
{
    FocCampaign::SetDifficulty(iLevel);
}

GalacticTesting::Difficulty::~Difficulty()
{
    FocCampaign::SetDifficulty(2);
}

GalacticTesting::Conquest::Conquest(const char* pcCampaign, bool bStories)
{
    Load();
    REQUIRE(FocCampaign::Find(pcCampaign, 0, &skStart));
    if (!bStories)
    {
        skStart.uStories = 0;
    }
}

GalacticTesting::Conquest::~Conquest()
{
    GalacticSim::End();
    GalacticAutoResolve::EndContrast();
}

void GalacticTesting::Conquest::Story(const char* pcFaction, const char* pcFile)
{
    unsigned int uPlayer = 0;
    while (uPlayer < skStart.uPlayers && _stricmp(FocDatabase::Name(skStart.akPlayers[uPlayer].uFaction), pcFaction) != 0)
    {
        ++uPlayer;
    }
    REQUIRE(uPlayer < skStart.uPlayers);
    REQUIRE(skStart.uStories < FocCampaign::kMaxStories);
    FocCampaign::Story& kStory = skStart.akStories[skStart.uStories++];
    kStory.uPlayer = uPlayer;
    strcpy_s(kStory.acFile, pcFile);
}

void GalacticTesting::Conquest::Discover(const char* pcFaction, const char* pcPlanet)
{
    unsigned int uPlayer = 0;
    while (uPlayer < skStart.uPlayers && _stricmp(FocDatabase::Name(skStart.akPlayers[uPlayer].uFaction), pcFaction) != 0)
    {
        ++uPlayer;
    }
    unsigned int uPlanet = 0;
    while (uPlanet < skStart.uPlanets && _stricmp(FocDatabase::Name(skStart.akPlanets[uPlanet].uType), pcPlanet) != 0)
    {
        ++uPlanet;
    }
    CAPTURE(pcPlanet);
    REQUIRE(uPlayer < skStart.uPlayers);
    REQUIRE(uPlanet < skStart.uPlanets);
    skStart.akPlayers[uPlayer].abDiscovered[uPlanet] = true;
}

void GalacticTesting::Conquest::Begin(unsigned int uSeed)
{
    REQUIRE(GalacticSim::Begin(&skStart, uSeed, GalacticClock::kDefaultSpeed, false));
}

unsigned int GalacticTesting::PlanetOf(const char* pcName)
{
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() && _stricmp(GalacticSim::PlanetName(uPlanet), pcName) != 0)
    {
        ++uPlanet;
    }
    CAPTURE(pcName);
    REQUIRE(uPlanet < GalacticSim::Planets());
    return uPlanet;
}

unsigned int GalacticTesting::PlayerOf(const char* pcFaction)
{
    unsigned int uPlayer = 0;
    while (uPlayer < GalacticSim::Players() && _stricmp(GalacticSim::PlayerName((int)uPlayer), pcFaction) != 0)
    {
        ++uPlayer;
    }
    CAPTURE(pcFaction);
    REQUIRE(uPlayer < GalacticSim::Players());
    return uPlayer;
}

FocDatabase::Object GalacticTesting::TypeOf(const char* pcName)
{
    const FocDatabase::Object uType = FocDatabase::Find(FocDatabase::GameObjects, pcName);
    CAPTURE(pcName);
    REQUIRE(uType != FocDatabase::kNone);
    return uType;
}

unsigned int GalacticTesting::Place(unsigned int uPlanet, unsigned int uPlayer, const char* pcType)
{
    const int iObject = GalacticProduction::PlaceObject(uPlanet, (int)uPlayer, TypeOf(pcType));
    CAPTURE(pcType);
    REQUIRE(iObject >= 0);
    return (unsigned int)iObject;
}

void GalacticTesting::Step(unsigned int uFrames)
{
    const long long iPeriod = (long long)GalacticClock::PeriodMs() * 1000;
    for (unsigned int i = 0; i < uFrames; ++i)
    {
        REQUIRE(GalacticSim::Update(iPeriod));
    }
}

void GalacticTesting::StepCycle()
{
    const unsigned int uCycle = GalacticEconomy::Cycle();
    while (GalacticEconomy::Cycle() == uCycle)
    {
        Step();
    }
}

unsigned int GalacticTesting::Detach(unsigned int uObject)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const bool bLanded = GalacticFleets::FleetOf(uObject) < 0;
    if (bLanded || GalacticFleets::At(kObject.uFleet).uMembers > 1)
    {
        unsigned int uSlot = 0;
        while (uSlot < GalacticFleets::kSlots && GalacticFleets::SlotTaken(kObject.iOwner, kObject.uPlanet, uSlot))
        {
            ++uSlot;
        }
        REQUIRE(uSlot < GalacticFleets::kSlots);
        REQUIRE((bLanded ? GalacticFleets::Embark(kObject.iOwner, uObject, -1, uSlot)
                         : GalacticFleets::Transfer(kObject.iOwner, uObject, -1, uSlot)));
    }
    REQUIRE(GalacticFleets::At(kObject.uFleet).uMembers == 1);
    return kObject.uFleet;
}

void GalacticTesting::Move(unsigned int uFleet, unsigned int uPlanet)
{
    const int iOwner = GalacticFleets::At(uFleet).iOwner;
    if (GalacticSim::Player((unsigned int)iOwner).bHuman)
    {
        Send(GalacticSim::kCmdMove, uFleet, uPlanet, -1, iOwner);
        return;
    }
    REQUIRE(GalacticFleets::Move(iOwner, uFleet, uPlanet, -1));
    Step();
}

void GalacticTesting::Corrupt(unsigned int uPlanet, int iType)
{
    REQUIRE(GalacticCorruption::BeginCorruption(uPlanet, iType, 0.0f));
    Step();
    REQUIRE(GalacticCorruption::Current(uPlanet) == iType);
}

void GalacticTesting::Order(unsigned int uActor, unsigned int uPlanet, unsigned int uCode)
{
    const int iOwner = GalacticSim::ObjectAt(uActor).iOwner;
    if (GalacticSim::Player((unsigned int)iOwner).bHuman)
    {
        Send(GalacticSim::kCmdAbilityPrepare, uActor, uPlanet, (int)uCode, iOwner);
        return;
    }
    GalacticSim::Command kCommand = {};
    kCommand.uKind = GalacticSim::kCmdAbilityPrepare;
    kCommand.aiArg[0] = (int)uActor;
    kCommand.aiArg[1] = (int)uPlanet;
    kCommand.aiArg[2] = (int)uCode;
    kCommand.aiArg[3] = iOwner;
    GalacticAbilities::Prepare(kCommand);
    Step();
}

unsigned int GalacticTesting::OfferOf(unsigned int uActor)
{
    const int iPlayer = GalacticSim::ObjectAt(uActor).iOwner;
    unsigned int uOffer = 0;
    const auto fnTake = [&](const auto* pOffer) {
        if (pOffer && pOffer->uActor == uActor)
        {
            CHECK(uOffer == 0);
            uOffer = pOffer->uSerial;
        }
    };
    fnTake(GalacticCorruption::OfferOf(iPlayer));
    fnTake(GalacticCovert::OfferOf(iPlayer));
    fnTake(GalacticCovert::NeutralizeOfferOf(iPlayer));
    fnTake(GalacticCovert::HackOfferOf(iPlayer));
    fnTake(GalacticMarket::OfferOf(iPlayer));
    fnTake(GalacticTech::OfferOf(iPlayer));
    return uOffer;
}

void GalacticTesting::Answer(unsigned int uCommand, unsigned int uActor, unsigned int uOffer, unsigned int uChoice)
{
    Send(uCommand, uActor, uOffer, (int)uChoice, GalacticSim::ObjectAt(uActor).iOwner);
}

void GalacticTesting::Choose(unsigned int uActor, unsigned int uChoice)
{
    const unsigned int uOffer = OfferOf(uActor);
    REQUIRE(uOffer);
    Answer(GalacticSim::kCmdAbilityExecute, uActor, uOffer, uChoice);
}

void GalacticTesting::AnswerStory(unsigned int uOffer, bool bAccept, int iSender)
{
    Send(GalacticSim::kCmdStoryOffer, uOffer, bAccept ? 1 : 0, 0, iSender);
}

void GalacticTesting::Command(unsigned int uKind, unsigned int uSerial, int iSender)
{
    Send(uKind, uSerial, 0, 0, iSender);
}

void GalacticTesting::SetCredits(unsigned int uPlayer, float fCredits)
{
    REQUIRE(fCredits < GalacticEconomy::Cap((int)uPlayer));
    GalacticSim::EditPlayer(uPlayer).fCredits = fCredits;
}

float GalacticTesting::Credits(unsigned int uPlayer)
{
    return GalacticSim::Player(uPlayer).fCredits;
}
