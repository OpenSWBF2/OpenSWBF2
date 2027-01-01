#pragma once

#include "EawFL/FocDatabase.h"

namespace GalacticMarket
{
const unsigned int kMaxItems = 64;

struct Item
{
    FocDatabase::Node uNode;
    const char* pcName;
    FocDatabase::Object uFaction;
    int iTech;
    float fCost;
    float fUncommon;
    int iTutorialTech;
    float fTutorialCost;
};

struct OfferRow
{
    unsigned int uItem;
    float fPrice;
    bool bOwned;
    bool bUncommon;
};

struct Offer
{
    bool bOpen;
    unsigned int uSerial;
    unsigned int uFrame;
    unsigned int uActor;
    unsigned int uActorSerial;
    FocDatabase::Object uActorType;
    unsigned int uPlanet;
    float fAbsence;
    OfferRow akRows[kMaxItems];
    unsigned int uRows;
};

bool Begin();
void End();
const char* Spot(unsigned int uActor, unsigned int uPlanet);
bool Prepare(int iSender, unsigned int uActor, unsigned int uPlanet);
bool Buy(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice);
const Offer* OfferOf(int iPlayer);
void CloseOffer(int iPlayer);
unsigned int Items();
const Item& ItemAt(unsigned int uItem);
bool Owned(int iPlayer, unsigned int uItem);
}
