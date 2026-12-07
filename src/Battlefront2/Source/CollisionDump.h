#pragma once

#include "PebbleFL/Common/PblMatrix.h"
#include "PebbleFL/Common/PblVector.h"

class CollisionPrimitive;

namespace CollisionDump
{

const unsigned int kPathSize = 260;
extern char gScanPath[kPathSize];
extern char gDumpPath[kPathSize];
extern float gDumpRect[4];

class Visitor
{
public:
    virtual ~Visitor() {}
    virtual void Triangle(const PblVector3& vA, const PblVector3& vB, const PblVector3& vC, bool bTerrain) = 0;
    virtual void Primitive(const PblMatrix& rMatrix, const CollisionPrimitive& rPrimitive) = 0;
};

struct WalkStats
{
    unsigned int uObjects;
    unsigned int uMeshBodies;
    unsigned int uPrimitiveBodies;
    unsigned int uLeaves;
    unsigned int uMalformedLeaves;
};

void Walk(const PblVector3& vMin, const PblVector3& vMax, Visitor& rVisitor, WalkStats& rStats);
bool OnTurn();

}
