// Erode.h

#ifndef _ERODE
#define _ERODE

#include "TerrainMgr.h"


//************************************************************
// Class TNhardness
//************************************************************
class TNhardness : public TNfunc
{
public:
	TNhardness(TNode *l, TNode *r);
	void eval();
	void applyExpr();
	int typeValue()			{ return ID_HARDNESS;}
	const char *typeName ()	{ return "hardness";}
};

//************************************************************
// Class TNerode
//************************************************************
class TNerode : public TNfunc
{
	void optionString(char *);
public:
    int options;

	TNerode(int t, TNode *l, TNode *r);
	void eval();
	int typeValue()			{ return ID_ERODE;}
	void save(FILE*);
	const char *typeName ()	{ return "erode";}
	void propertyString(char *s);
	void applyExpr();
	void buildImage();
};

//************************************************************
// Class TNgullies  gullies(start,levels,depth,density,branch,atten,
//                          delf,bias,shape,balance,spacing,skew)expr
// erosion filter: branching gullies carved into the height expr
// (see Erode.cpp)
//************************************************************
class TNgullies : public TNfunc
{
public:
	int options;
	TNgullies(int t, TNode *l, TNode *r);
	void eval();
	int typeValue()			{ return ID_GULLIES;}
	// scene tree insert position only (VtxSceneDialog::addToTree): after
	// ocean, fog, plants, rocks etc., just before the terrain's Z() points
	// and textures, so it carves only those (an ocean before it would be
	// re-evaluated and distorted)
	int typeLevel()			{ return ID_LEVEL7;}
	const char *typeName ()	{ return "gullies";}
	void save(FILE*);
	void propertyString(char *s);
	void applyExpr();
};


#endif
