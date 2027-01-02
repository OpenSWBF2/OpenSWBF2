#pragma once

#include <string>

#include "third_party/doctest/doctest.h"
#include "harness/tags.h"
#include "testutil.h"

#include "EawFL/FocCampaign.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticSim.h"

namespace GalacticTesting
{
class Overlay
{
public:
    Overlay();
    ~Overlay();
    std::string Retail(const char* pcFile) const;
    void Write(const char* pcFile, const std::string& sText, const char* pcFolder = "XML");
    void NoAttacks();
    void Strengthen(const char* pcFile, const char* pcAbility, const char* pcCategories);
};

class Conquest
{
public:
    explicit Conquest(const char* pcCampaign, bool bStories = false);
    ~Conquest();
    void Discover(const char* pcFaction, const char* pcPlanet);
    void Story(const char* pcFaction, const char* pcFile);
    void Begin(unsigned int uSeed = 7);
};

class Difficulty
{
public:
    explicit Difficulty(int iLevel);
    ~Difficulty();
};

unsigned int PlanetOf(const char* pcName);
unsigned int PlayerOf(const char* pcFaction);
FocDatabase::Object TypeOf(const char* pcName);
unsigned int Place(unsigned int uPlanet, unsigned int uPlayer, const char* pcType);
void Step(unsigned int uFrames = 1);
void StepCycle();
unsigned int Detach(unsigned int uObject);
void Move(unsigned int uFleet, unsigned int uPlanet);
void Corrupt(unsigned int uPlanet, int iType);
void Order(unsigned int uActor, unsigned int uPlanet, unsigned int uCode);
unsigned int OfferOf(unsigned int uActor);
void Answer(unsigned int uCommand, unsigned int uActor, unsigned int uOffer, unsigned int uChoice);
void Choose(unsigned int uActor, unsigned int uChoice);
void AnswerStory(unsigned int uOffer, bool bAccept, int iSender);
void Command(unsigned int uKind, unsigned int uSerial, int iSender);
void SetCredits(unsigned int uPlayer, float fCredits);
float Credits(unsigned int uPlayer);
}
