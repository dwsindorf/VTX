//  OrbitalClass.h

#ifndef _ID_ORBITALCLASS
#define _ID_ORBITALCLASS

#include "LightClass.h"
#include "ObjectClass.h"
#include "TerrainMgr.h"
#include "States.h"

class ExprMgr;
class GLSLVarMgr;
class TNode;
class StarTree;
class DensityTree;
class Map;
class MapData;
class TNinode;
class TNode;
class TNtexture;
class TNclist;
class TNclouds;
class Sky;
class Ring;
class CloudLayer;
class TNrocks;
class TNplants;
class Triangle;

enum orbital_codes{
	ID_SPHEROID 	= ID_ORBITAL|0x0100,
	ID_PLANETOID   	= ID_ORBITAL|0x0300,
	ID_SHELL    	= ID_ORBITAL|0x0500,
	ID_UNIVERSE  	= ID_ORBITAL|0x0003,
	ID_GALAXY  		= ID_ORBITAL|0x0004,
	ID_NEBULA  		= ID_ORBITAL|0x0005,
	ID_SYSTEM  		= ID_ORBITAL|0x0006,
	ID_ASTEROID  	= ID_ORBITAL|0x0307,
	ID_STAR     	= ID_LEVEL1|ID_ORBITAL|0x0107,
	ID_CORONA  		= ID_LEVEL1|ID_ORBITAL|0x0508,
	ID_FLARES  		= ID_LEVEL1|ID_ORBITAL|0x0509,
	ID_HALO  		= ID_LEVEL1|ID_ORBITAL|0x050a,
	ID_PLANET   	= ID_LEVEL2|ID_ORBITAL|0x0309,
	ID_CLOUDS  		= ID_LEVEL2|ID_ORBITAL|0x050c,
	ID_SKY      	= ID_LEVEL2|ID_ORBITAL|0x050b,
	ID_RING	 		= ID_LEVEL4|ID_ORBITAL|0x000e,
	ID_MOON     	= ID_LEVEL5|ID_ORBITAL|0x030a,
};



//************************************************************
// Orbital base class
//************************************************************
class Orbital : public ObjectNode
{
protected:
	enum {
		maxstr=64
	};
	void set_defaults();
	void set_wscale();
	Color      _color;
    char name_str[maxstr];
    static LinkedList<double>seedlist;
	double rseed;

public:
	ExprMgr exprs;
	double rot_angle;
	double orbit_angle;    // time dependent rotation angle
	double orbit_distance; // time dependent rotation radius
	double rot_phase;
	double orbit_phase;
	double year;
	double day;
	double tilt;
	double pitch;
	double orbit_skew;
	double orbit_radius;
	double orbit_eccentricity;
	double detail;
	Color  emission;
	Color  ambient;
	Color  diffuse;
	Color  specular;
	double albedo;
	double shine;
	double sunset;
	double shadow_intensity;

	void pushSeed();
	void popSeed();
	void setSeed(double);
	
	Point  origin;

	Orbital(double s);
	Orbital(Orbital *m);
	Orbital(Orbital *m, double s);
	Orbital(Orbital *m, double s, double r);
	virtual ~Orbital();
	
	virtual void setName(char *c);
	virtual char *getName();
	virtual void getDateString(char *);
	virtual void getTempString(char *);
	virtual double getTemperature();
    virtual bool randomize();
    virtual bool canRandomize() { return true;}
    virtual void setDefault();

	virtual void locate();
	virtual void set_tilt();
	virtual void orient();
	virtual void setMatrix();

	virtual void set_rotation();
	virtual void set_ref();
	virtual void adapt();
    virtual void render();
    virtual void select();
    virtual void set_lights();
    virtual void set_lighting();
	virtual void init_view();
	virtual void set_view();
	virtual void init();
	virtual void animate();
	virtual void save(FILE*);
	virtual Bounds *bounds();
	virtual int type()		{ return ID_ORBITAL;}
	virtual TNode *add_expr(int t, char *s, TNode *r);
	virtual TNode    *add_image(TNode *r);
	virtual TNinode  *get_image(char *r);
	virtual TNinode  *replace_image(TNinode *i, TNinode *r);
	static int update_image_exprs(char *name, char *expr); // replace image "name" in all objects
	virtual TNode *set_terrain(TNode *n);
	virtual void set_surface(TerrainData&);
	virtual void set_debug(int d);
	virtual void set_mode(int);
	virtual void set_color(Color);
	virtual Color color();
	virtual void free();
	virtual void visit(void  (Object3D::*func)());
	virtual void visit(void  (*f)(Object3D*));
	virtual void get_vars();
	virtual void set_vars();
	virtual int inside_sky() { return 0;}
	virtual Sky *get_sky() { return 0;}
	double resolution()	{ return detail;}
    void setOrbitFrom(Orbital *prev);
    virtual bool containsViewobj();
    virtual bool isViewobj();
	virtual void setRseed(double s) {rseed=s;}
	virtual double getRseed() {return rseed;}
	TNvar *addExprVar(const char *,const char *);

	// NodeIF methods

	virtual const char *typeName();
	virtual char *nodeName();
	int nodeClass()	{ return ID_ORBITAL;}
	virtual int getChildren(LinkedList<NodeIF*>&l);
	virtual NodeIF *addChild(NodeIF *);
	virtual NodeIF *addAfter(NodeIF *,NodeIF *);
	virtual NodeIF *removeChild(NodeIF *);
	virtual NodeIF *replaceChild(NodeIF *c,NodeIF *n);
	virtual NodeIF *getInstance();
};


//************************************************************
// Universe class
//************************************************************
class Universe : public Orbital
{
public:
	Universe(double s);
	const char *name()				{ return "Universe";}
	int  type()						{ return ID_UNIVERSE;}
	int scale(double&n, double&f)   { return OFFSCREEN;}
	NodeIF *addChild(NodeIF *);
	NodeIF *addAfter(NodeIF *,NodeIF *);
	NodeIF *replaceChild(NodeIF *c,NodeIF *n);
	static void moveGalaxyContents(NodeIF *c,NodeIF *n);

	void save(FILE *);
};



//************************************************************
// DensityCloud class
//************************************************************
class DensityCloud : public Orbital
{
protected:
	virtual void set_ref();
	virtual void animate();
public:
	TNode *noise_expr;
	TNode *color_expr;
	TNclist *color_list;
	TNtexture *texture;

	DensityTree *tree;
	DensityCloud(Orbital *m, double s);
	DensityCloud(double s);
	virtual ~DensityCloud();
	virtual DensityTree *defaults() { return 0;}
	virtual void setMatrix();
	virtual void render();
	virtual void adapt();
	virtual void save(FILE *);
	virtual void set_vars();
	virtual void get_vars();
	virtual void render_object();
	virtual void adapt_object();
	virtual int scale(double&, double&);
	virtual double radius()			{ return 0;}
	virtual void setDefaultNoise();
	virtual int getNoiseFunction(char *c);
	virtual void setNoiseFunction(char *c);
	virtual void applyNoiseFunction();
	virtual int getColorFunction(char *c);
	virtual void setColorFunction(char *c);
	virtual void applyColorFunction();
	virtual void setColor(int i,Color c);
	virtual Color getColor(int i);

	void set_surface(TerrainData &d);

	int cells();
};

//************************************************************
// Nebula class
//************************************************************
class Nebula : public Orbital
{
public:
	// model (Shaders/nebula.frag); lengths are fractions of the radius
	double gas;          // gas density
	double dust;         // dust amount
	double turbulence;   // how much the clouds are drawn out into filaments
	double freq;       // noise frequency (features across the radius)
	double flatten;      // height/width (<1 flat, >1 a column)
	double asymmetry;    // 0 symmetric .. 1 lopsided: the stars toward one side, their cavity open
	double cavity;       // radius of the cavities around the stars
	int    nstars;       // stars inside (0..8)
	double star_bright;  // their brightness
	double exposure;     // gain of the tone map
	double shell;        // 0: a cloud .. 1: a hollow shell (bubble, remnant)
	double shell_rings;  // number of concentric shells (1..4)
	double shell_sharp;  // sharpness of their inner edge (0..1)
	double pillars;      // dust pillars in the cavity of the brightest star: number (0..5)
	double pillar_size;  // their thickness (0..1)
	// editable noise (gas.expr, dust.expr): where the gas and the dust
	// clouds are; compiled into the shader. Only the shape matters: the
	// value range is normalized (measured by noise_ranges())
	static const char *def_gas_expr;
	static const char *def_dust_expr;
	static const char *def_warp_expr; // warp.expr: the noise that bends the clouds (turbulence)
	TNode *gas_expr;
	TNode *dust_expr;
	TNode *warp_expr;
	double grange[2], drange[2], wrange[2]; // low value, 1/(high-low)
	bool   gas_ok, dust_ok, warp_ok, ranges_valid;
	double star_scatter; // how far apart the stars are (1: default)
	double star_size;    // size of the star images (1: default)
	double saturation;   // color saturation (1: as computed)
	bool   nlod[3];      // expressions with NLOD: all orders at any distance
	enum { NB_LODS=8 };  // levels of detail the noise is calibrated for
	float  cdf[27*NB_LODS]; // value distributions of the expressions per level (noise_ranges())
	double exprValue(TNode *expr, Point &p);
	void noise_ranges();
	int  getNoiseExpr(const char *name, char *buff);
	void setNoiseExpr(const char *name, char *expr);
	void randomize_type(int kind);
	Color  cgas, ccore, creflect; // alpha: brightness

	Nebula(Orbital *m, double s);
	Nebula(double s);
	~Nebula();
	void neb_defaults();
	const char *name()				{ return "Nebula";}
	int  type()						{ return ID_NEBULA;}
	void set_ref();
	void locate();
	void adapt();
	void render();
	void render_object();
	bool setProgram();
	void init_view();
	int selection_pass();
	int adapt_pass();
	int render_pass();
	void set_vars();
	void get_vars();
	void save(FILE *);
	NodeIF *getInstance();
	NodeIF *getInstance(NodeIF *prev,int type); // Generate: of the GN_* kind
};

//************************************************************
// Galaxy class
//************************************************************
struct GalaxyTemplate; // (OrbitalClass.cpp: settings of a saved galaxy)
class Galaxy : public DensityCloud
{
protected:
    static StarTree _defaults;
	static GLuint star_image[3];
	void setStarTexture(int id,char *name);
public:
	Galaxy(Orbital *m, double s);
	Galaxy(double s);
	~Galaxy();
	const char *name()				{ return "Galaxy";}
	int  type()						{ return ID_GALAXY;}
	DensityTree *defaults() 		{ return (DensityTree*)&_defaults;}
	void set_ref();
	void init_view();
	void render();
	void render_object();

	void adapt();
	void rebuild();
    void select();
	int selection_pass();
	int render_pass();
	int adapt_pass();
	void set_focus(Point &p);
	void move_focus(Point &p);
	Point get_focus(void *);
	bool setProgram();
	bool setVolumeProgram(bool stars_pass);
	bool setSampleProgram();
	// night sky expressions (dust.expr, milkyway.expr): evaluated by
	// StarTree::march_sky() at the sample points
	static const char *def_dust_expr;
	static const char *def_milkyway_expr;
	static const char *def_nursery_expr;
	static const char *def_arms_expr;
	TNode *arms_expr;      // shape of the arms (Structure tab Arm shape)
	TNode *dust_expr;
	TNode *milkyway_expr;
	bool milkyway_density; // old form: milkyway.expr has DENSITY (it is the light)
	void milkywayForm(TNvar *var);
	void randomizeLook(int theme=-1);
	void applyTemplate(const GalaxyTemplate &tp);   // Generate: the built-in template
	void randomizeVariant(const GalaxyTemplate *partners,int np); // Generate: vary a template
	TNode *nursery_expr;   // shape of the star nurseries (Sky tab)
	enum { HII_LODS=10 };
	float hii_rng[2*HII_LODS]; // its range per level of detail (nurseryRange())
	double hii_s;              // for this scale
	bool hii_ok;
	void nurseryRange(double s);
	void setNurseryVars(GLhandleARB program);
	int addSkyNoise(TNode *expr, char *defstr, const char *name);
	double skyNoise(TNode *expr, Point &p);
	int getSkyFunction(const char *name, char *buff);
	void setSkyFunction(const char *name, char *expr);
	void set_vars();
	void get_vars();
	void addNewSystem();
	void setPreset(int gv);      // a Shape tab preset (StarTree::GV_*)
	void placeChild(NodeIF *n);  // a new nebula or system: in order
	NodeIF *getInstance(NodeIF *prev,int type); // Generate: of the GN_* kind
};


//************************************************************
// System class
//************************************************************
class System : public Orbital
{
private:
    void get_system_stats();
public:
 	int m_planets;
	int m_stars;
   void set_system(Point p);
    static Point galaxy_origin;
    static bool building_system;
    static double asteroid_prob;   // per-slot chance a random planet slot becomes an asteroid
    static int    max_asteroids;   // cap on asteroids per generated system (0 disables)
    static System *TheSystem;

	System(Orbital *m, double s);
	System(double s);
	int  type()				{ return ID_SYSTEM;}
	const char *name()		{ return "System";}
	double radius()			{ return 0;}
	void save(FILE *);
	void set_vars();
	void get_vars();
	void init_view();
	void render();
	void adapt();
	void set_ref();
	void locate();
	int scale(double&n, double&f);
	int select_pass();
	int stars();
    int planets();
	NodeIF *replaceChild(NodeIF *c,NodeIF *n);
	NodeIF *replaceNode(NodeIF *n);
	static System *newInstance();
	NodeIF *getInstance();
	bool randomize();
	double adjustOrbits();
	NodeIF *addChild(NodeIF *);
	NodeIF *addAfter(NodeIF *,NodeIF *);
	NodeIF *removeChild(NodeIF *);
};

//************************************************************
// Spheroid class
//************************************************************
class Spheroid : public Orbital
{
protected:
	int 	   first;
public:
	Color 	   shadow_color;
	double     symmetry;
	double     hscale;
	Map        *map;
	TerrainMgr terrain; // exprs evaluated for each map node

	Spheroid(Orbital *m, double s, double r);
	Spheroid(Orbital *m, double s);

	~Spheroid();

	virtual bool force_adapt();
 	virtual void set_tilt();
	virtual void set_rotation();
    virtual void render();
    virtual void render_object();
    virtual void select();
	virtual void save(FILE *);

	virtual void locate();
	virtual void init();
	virtual void init_view();
	virtual void adapt();
    virtual void adapt_object();
	virtual Bounds *bounds();
	virtual int  type()		{ return ID_SPHEROID;}
	virtual void set_scene();
    virtual void map_color(MapData*, Color&);
	virtual void rebuild();
	virtual void set_geometry();
	virtual void set_vars();
	virtual void get_vars();
	virtual int adapt_pass();
	virtual int render_pass();
	virtual int selection_pass();
	virtual int scale(double&n, double&f);
	virtual double height(double t, double p);
	virtual void set_focus(Point &p);
	virtual void move_focus(Point &p);
	virtual Point get_focus(void *);
	virtual int inside_sky();
	virtual Sky *get_sky();

	virtual double far_height();
	virtual double max_height();
	virtual NodeIF *replaceChild(NodeIF *c,NodeIF *n);
	NodeIF *replaceNode(NodeIF *n);

	TNode *add_expr(int t, char *c, TNode *r);
	TNode *set_terrain(TNode *n);
	void set_surface(TerrainData &d) 	{ terrain.set_surface(d);}
	void set_debug(int d)				{ terrain.set_debug(d);}
	int cells();
	int cycles();
	bool hasChildren();
	int getChildren(LinkedList<NodeIF*>&l);
	Map *getMap()                       { return map;}
	
	void addTerrainVar(const char *,const char *);

};
//************************************************************
// Asteroid class
//************************************************************
class Asteroid : public Spheroid {
private:
	struct GLVertex {
	    float pos[3];
	    float normal[3]; 
	    float templatePos[4];
	    float faceNormal[4];
	    float color[4];
	};
	SurfaceFunction makeField();  // Create field from rnoise expression
	void rebuildTree();
	void applyAttributes(std::vector<MCTriangle>& mesh);
	double raycastHeight();       // ray from camera toward center, returns ht above surface
	void   updateSurfaceR();      // find actual surface radius below the camera
	double sampleSurfaceR(Point dir);   // raw-field zero crossing (misses vnoise)
	double surfaceRByRaycast(Point dir);// mesh raycast (closest triangle; includes vnoise)
	std::vector<GLVertex> glVertices;  // staging buffer
	GLuint vboVertices;
	int    uploadedVertexCount;
	bool   vboDirty;
	double meshBoundsZn;     // nearest VBO vertex distance from camera (radial, world)
	double meshBoundsZf;     // farthest VBO vertex distance from camera (radial, world)
	Point  meshBoundsCam;    // camera position when meshBounds* were captured
	bool   meshBoundsValid;  // true once buildVBO() has emitted geometry
	double surfaceR;    // actual surface radius below camera (mesh raycast)
	double noiseScale;
	double noiseOffset;
	void buildVBO();
	void drawVBO();
	void deleteVBO();
	void calibrateNoise();
	GLdouble savedMVP[16];    // MVP matrix captured at render time for set_focus()
	GLdouble savedInvMVP[16]; // inverse MVP for unproject in set_focus()


public:
	LinkedList<NodeIF *> texs;
	TNode   *vnoise;
	TNode   *rnoise;
	TNode   *color;
	MCObjTree *tree; 
	SurfaceFunction field;
	int    maxDepth;     // user setting (UI "MaxDepth", saved as "maxdepth") -- NORMAL-quality base
	int    adaptDepth;   // effective max depth for the current render_quality (set in adapt_object)
	double adaptDetail;  // effective min cell pixels for the current render_quality
	bool shadow_mode;
	bool shadow_start;
	double minHeight;
	bool   jumpSeed;   // true from move_focus() until adapt_object() rebuilds at the new spot
	int  terrain_type;
	Asteroid(Orbital *m, double s, double r);
	~Asteroid();
	const char *name()			{ return "Asteroid";}
	int  type()					{ return ID_ASTEROID;}
	void init();
	void init_view();
	void adapt_object();
	void render_object();
	bool setProgram();
	int scale(double& znear, double& zfar);
	double far_height();
	double max_height();
	double height(double t, double p);
	int render_pass();
	int adapt_pass();
	int selection_pass();
	int getRNoiseFunction(char *c);
	void setRNoiseFunction(char *c);
	int getVNoiseFunction(char *c);
	void setVNoiseFunction(char *c);
	void invalidate();
	void set_lighting();
	bool supports_shadows() { return true; }
	int  shadow_pass();
	void render_zvals();
	void render_shadows();
	Bounds *bounds();
	Point get_focus(void *v);
	void  set_focus(Point &p);
	void  move_focus(Point &p);
	void  select();
	void init_render();
	NodeIF *getInstance(NodeIF *prev,int type);
	void newInstance(int gtype);
	static void newAsteroid(Asteroid *,int gtype);
	void set_vars();
	void get_vars();
};
//************************************************************
// Star class
//************************************************************
class Star : public Spheroid
{
public:
	static const int ntypes=7;
	static Color star_color[ntypes];
	static double star_temp[ntypes];
	static char star_class[ntypes];
	static double star_frequency[ntypes];
	static double star_luminocity[ntypes];
	static double star_radius[ntypes];
    static int star_id;
	
	static double *probability;
	static double *temps;
	static int num_temps;
	static int expand_factor;

	static void star_info(Color c, double *t, char *m);
	static double star_size(double t);
	double max_height();
	static void make_temps_table();
	double temperature;
	char startype[3];
	int  settle_adapts;   // force this many extra map adapts after creation

	Star(Orbital *m, double s, double r);
	~Star();

	void map_color(MapData*, Color&);
	void set_lights();
	const char *name()			{ return "Star";}
	int  type()					{ return ID_STAR;}
	void set_vars();
	void get_vars();
	void set_lighting();
	void render_object();
	bool setProgram();
	int render_pass();
	int adapt_pass();
	bool force_adapt();
	void adapt_object();
    void render();
    void setRadiance(Color c);
    void getStarData(double *d, char *m);
    NodeIF *getInstance();
    NodeIF *getInstance(int type);
    NodeIF *getInstance(NodeIF *prev,int m) {return getInstance(m);}
    static Star *newInstance();
    static Star *newInstance(int);
    static void random(double &temp, double &r, Color &color);
    static void type(int i,double &temp, double &r, Color &color);
    static TNinode *image(Color color);
    static TNtexture *texture();
};

//************************************************************
// Shell class
//************************************************************
class Shell : public Spheroid
{
public:
	Shell(Orbital *m);
	Shell(Orbital *m, double s);
	~Shell();
	const char *name()			{ return "Shell";}
	int  type()					{ return ID_SHELL;}
	double ht;
	//virtual void init();
    virtual void render_object();
    virtual void adapt_object();
	virtual void set_geometry();
	virtual int scale(double&n, double&f);
    virtual void select();
	virtual int selection_pass();
	virtual void dpvars(double &dht, double &dpmin, double &dpmax);
	virtual double max_height() { return 0;}
	bool isLeaf()						{ return true;}
	NodeIF *replaceNode(NodeIF *n);
};

//************************************************************
// Sky class
//************************************************************
class Sky : public Shell
{
public:
	// can stars show through the sky (from inside it)? Set by star_test()
	// each frame the sky is drawn from inside (the viewobj's); the galaxy
	// night sky (seconds to build) is skipped while it can't be seen
	enum { STARS_UNKNOWN, STARS_VISIBLE, STARS_HIDDEN };
	static int stars_state;
	void star_test();
	static bool in_sky();       // the viewer is inside its planet's (enabled) sky
	Color 	   twilite_color;
	Color 	   halo_color;
	Color 	   night_color;
	Color 	   scatter_color;
	double     twilite_value;
	double     twilite_max;
	double     twilite_min;
	double     twilite_dph;
	double     sky_grad;
	double     density;
	Color 	   haze_color;
	double     haze_value;
	double     haze_min;
	double     haze_max;
	double     haze_grad;
	double     haze_height;
	double     haze_zfar;
	double     pressure;
	double     ghg_fraction;
	double     scatter_grad;
	double     redden;       // sunrise/sunset reddening strength (0=off, 1=physical)
	Color      redden_color; // color sunlight turns at the horizon (sunlight.h redden_color)
	double     redden_grad;  // redden "Sharpen": 1=physical, >1 tighter to horizon/low sun
	Color      haze_lit;     // haze color lit for time of day (sky + terrain haze)
	double     sunTau();     // zenith optical depth for sunTint() (sunlight.h)
	// sets sun_tau, sun_redden, redden_color, redden_grad for any shader that
	// includes sunlight.h; sky may be null or disabled (-> reddening off)
	static void setSunVars(GLSLVarMgr &vars, Sky *sky);
	static void setSunDiskVars(GLSLVarMgr &vars); // sun_disk, sun_pix (sun disk size)
	static void sunDisk(double &srad, double &pix);  // sun angular radius, pixel size (radians)

	Sky(Orbital *m, double s);
	~Sky();
	const char *name()			{ return "Sky";}
	int  type()					{ return ID_SKY;}
	void init_render();
	void map_color(MapData*,Color&);
	void render_object();
	void adapt_object();
	double   getHeatCalacity();
	
	bool randomize();

	void set_vars();
	void get_vars();
	void set_ref();
	int render_pass();
	int adapt_pass();
	bool setProgram();
	int scale(double&n, double&f);
	bool adapt_needed() { return false;}
	NodeIF *getInstance(NodeIF *prev,int m);
	static Sky *newInstance(int g);
	static Sky *newInstance() {return newInstance(0);}

};


//************************************************************
// Halo class
//************************************************************
class Halo : public Shell
{
public:
	Color 	   color1;
	Color 	   color2;
	double     gradient;
	double     density;
	Halo(Orbital *m, double s);
	~Halo();
	const char *name()			{ return "Halo";}
	int  type()					{ return ID_HALO;}
	void set_vars();
	void get_vars();
	void render_object();
	void orient();
	void setMatrix();
	void map_color(MapData*n,Color &col);
	int render_pass();
	bool setProgram();
};
//************************************************************
// Corona class
//************************************************************
class Corona : public Shell
{
public:
	double     gradient;
	TNode *noise_expr;
	TNdensity *density_expr;
	Color      color1;
	Color      color2;
	bool       animation;
	bool       internal;
	double     rate;
	Corona(Orbital *m, double s);
	~Corona();
	const char *name()			{ return "Corona";}
	int  type()					{ return ID_CORONA;}
	void map_color(MapData*,Color&);
	void set_vars();
	void get_vars();
	void render_object();
	void orient();
	void setMatrix();
	int render_pass();
	int adapt_pass();
	bool setProgram();
	int getNoiseFunction(char *c);
	void setNoiseFunction(char *c);
	void applyNoiseFunction();
	bool adapt_needed() { return false;}
	void set_surface(TerrainData &d);
	virtual NodeIF *getInstance();
};

//************************************************************
// CloudLayer class
//************************************************************
class CloudLayer : public Shell
{
protected:
	GLuint sprites_image;
	char sprites_file[256];
	GLuint sprites_dim;
	TNclouds *clouds;

public:
	static char *dflt_sprites_file;
	double     cmin;
	double     cmax;
	double     smax;
	double     crot;
	double     num_sprites;
	double     diffusion;
	bool   	   animation;
	double     rate;
	// ray-marched volume clouds (clouds_mode CLOUDS_VOLUME, clouds.volume.frag)
	double     vol_base;    // cloud base above ground (km), only if the layer size isn't set
	double     vol_top;     // cloud layer depth (km) above the base (layer Height)
	double     vol_cov;     // coverage bias (-0.5..0.5)
	double     vol_freq;    // shape noise frequency (1/km)
	double     vol_sigma;   // extinction (1/km)
	double     vol_mode;    // 1: this 3D layer is drawn as ray-marched volume clouds
	double     vol_hvar;    // cloud top height variation (0..1)
	double     vol_estr;    // erosion (edge detail) strength (0..1)
	double     vol_steps;   // view ray march steps (quality)
	double     noise_dp;    // 1: double precision noise point (2D, Vol; slower)
	CloudLayer(Orbital *m, double s);
	~CloudLayer();
	const char *name()			{ return "Clouds";}
	int  type()					{ return ID_CLOUDS;}
	void map_color(MapData*,Color&);
	void render();
	void render_object();
	void adapt_object();
	void set_vars();
	void get_vars();
	void set_ref();
	void set_tilt();

	int render_pass();
	int shadow_pass();
	int adapt_pass();
	void animate();
	bool setProgram();
	int scale(double&n, double&f);
	bool threeD();
	bool volume();
	TNclouds *getClouds() { return clouds;}
	void setClouds(TNclouds *c);
	void deleteClouds();
	void setTypeExpr(int gtype);    // expression changes when switching 2D/3D/Vol
	static std::string defaultZ(int gtype); // Generate's Z() term, mid range
	void init();
	bool force_adapt();
	void setSpritesTexture();
	char *getSpritesFile()       { return sprites_file;}
	void setSpritesFile(char *s) { strcpy(sprites_file,s);}
	void setSpritesDim(GLuint d) { sprites_dim=d;}
	GLuint getSpritesDim()       { return sprites_dim;}
	void setSpritesFile(char *s,GLuint dim);
	char *getSpritesFile(GLuint &dim);
	void getSpritesFilePath(char *);
	void getSpritesDir(int dim,char *);
	void setVolumeVars(GLSLVarMgr &vars);
	void renderVolume();
    NodeIF *getInstance(NodeIF *prev,int type);

	static double vol_dflt_base;   // volume cloud base height if the layer size isn't set (miles)
	static double defaultHeight(int gtype); // random layer height for a new layer (miles)
	static CloudLayer *newInstance(bool is3d);
	static CloudLayer *newTypeInstance(int gtype);
	void makeType(int gtype);      // Generate settings + expression for a kind
	int  cloudType();              // GN_2D, GN_3D or GN_VOL
	void setDefault();             // Generate settings with no randomness
	NodeIF *replaceNode(NodeIF *n);

	// volume clouds over the terrain: with an effects pass (haze, fog,
	// water) they're drawn after it (drawVolume(VOL_POST) from the
	// EffectsMgr hook), so the terrain's haze/water isn't applied to them
	enum { VOL_SKY=0, VOL_ALL=1, VOL_POST=2 };
	int vol_pass;                   // pass being drawn (clouds.volume.frag defines)
	Point  vol_geo[7];              // main pass eye, corner rays, view axis, sun and
	double vol_nseed;               // noise seed (TheNoise.rseed), reused by VOL_POST
	float  vol_ld[4];               // sun color, reused by VOL_POST (GL and scene
	                                // state are changed by the effects pass)
	static CloudLayer *vol_post;    // layer to draw over the terrain after the effects pass
	static bool postEffectsHook();
	void drawVolume(int pass);

};

//************************************************************
// Planet class
//************************************************************
class Planetoid : public Spheroid
{
protected:

public:
	
	static std::string randFeature(int type);
 
    OceanState *ocean;
	enum {GAS=0,LIQUID=1,SOLID=2};

	int        terrain_type;
	double 	   ocean_level;
	int        ocean_state;
	bool       ocean_auto;
	bool       seasonal;
	bool       have_water;

	Color 	   fog_color;
	double     fog_min;
	double     fog_max;
	double     fog_vmin;
	double     fog_vmax;
	double     fog_value;
	double     fog_glow;
	double     temperature;
	double 	   surface_temp;
	double 	   season_factor;
	double     heat_factor;
	double 	   temp_factor;
	double 	   last_dt;
	double 	   last_temp;
	double     light_theta;
	double     tod;

	static int planet_id;
	static int moon_cnt;
	static int planet_cnt;
	static int layer_cnt;
	static int num_layers;
	static int set_layers;

	static int tcount;

	static double planet_orbit;
	
    static const int THEMES = 7;
	static Color themes[THEMES * 4];
	static const int COLORS = 6;
	static Color colors[COLORS];
	static Color mix;
	static int ncolors;
	static Color tc;

	void 	   init_render();
	Planetoid(Orbital *m, double s, double r);
	~Planetoid();
	const char *name()			{ return "Planetoid";}
	virtual int  type()			{ return ID_PLANET;}
	virtual void setDateString();
	virtual void getDateString(char *);
	virtual void getTempString(char *);
    virtual void setOcean(OceanState *s);
    virtual OceanState *getOcean();
	virtual void set_lighting();
	virtual void set_lights();
	virtual void set_tod();
    virtual void map_color(MapData*,Color&);
	virtual void set_vars();
	virtual void get_vars();
	virtual void set_ocean_vars();
	virtual void get_ocean_vars();
	virtual void render();
	virtual int adapt_pass();
	virtual int render_pass();
	virtual int shadow_pass();
    virtual void adapt_object();
    virtual void render_object();
	virtual bool setProgram();
	virtual double calc_delt();
	virtual double dlt();
	virtual double calc_time(double t);
	virtual void set_time(double t);
	virtual void calcAveTemperature();
	virtual double calcLocalTemperature(bool w);
	virtual double tilt_bias();
	virtual void animate();
	virtual bool liquid();
	virtual bool solid();
	virtual bool gas();
	virtual bool water();
	virtual void getOceanExpr();
	virtual void setOceanExpr();
	virtual void setOceanExpr(char *);
	virtual void checkForOcean();
	virtual bool tidalLocked();
	virtual void setTidalLocked();
	virtual double solidToLiquid(double t);
	virtual double oceanState();
	virtual double liquidToGas(double t);
    virtual void set_view_info();
	virtual void set_surface(TerrainData&);
	static void newRocky(Planetoid *, int gtype);
	static void newRocky(Planetoid *) { newRocky(0);}
	static std::string newRocks(Planetoid *,int);
	static std::string newLayer(Planetoid *);
	static std::string newOcean(Planetoid *);
	static std::string newSurfaceDetail(Planetoid *);
	static std::string newGlobalDetail(Planetoid *);
    static void pushInstance(Planetoid *);
    static void popInstance(Planetoid *);
    static void makeLists();
	static void setColors();
	void initInstance();
	virtual Sky *newSky(int g);
	virtual Sky *newSky() {return newSky(0);}
	virtual Ring *newRing();
	virtual CloudLayer *newClouds(bool is3d);
	CloudLayer *newCloudLayer(int gtype);   // GN_2D, GN_3D or GN_VOL
	virtual TNplants *newPlants(int g);
};

//************************************************************
// Planet class
//************************************************************
class Planet : public Planetoid
{
public:
	Planet(Orbital *m, double s, double r);
	~Planet();

	const char *name()			{ return "Planet";}
	int  type()					{ return ID_PLANET;}
    NodeIF *getInstance(NodeIF *prev,int m);
    void newInstance(int g);
	static void newGasGiant(Planet *,int gtype);
	static void gasGiantClassic(Planet *);   // classic surface
	static void gasGiantBanded(Planet *);    // banded (zones/belts, ovals)
	static void newGasGiant(Planet *) {newGasGiant(0);};
	static void newRocky(Planet *,int gtype);
	static void newRocky(Planet *) {newRocky(0);};
	void addMoon(int gtype);
};

//************************************************************
// Moon class
//************************************************************
class Moon : public Planetoid
{
public:
	Moon(Planet *m, double s, double r);
	~Moon();

	const char *name()			{ return "Moon";}
	int  type()					{ return ID_MOON;}
	void newInstance();
	void set_tilt();
	void newInstance(int gtype);
    NodeIF *getInstance(NodeIF *prev,int m);

};

//************************************************************
// Ring class
//************************************************************
#define RING_NOP 128              // ring opacity profile samples (lighting.frag ring shadow)
class Ring : public Shell
{
public:
	static int ring_id;
	double width;
	double inner_radius;
	float  shadow_op[RING_NOP];  // opacity profile (inner..outer edge) for the planet's
	bool   shadow_op_valid;      // ring shadow, set when the ring is drawn (analytic_shadows)
	Ring(Planet *m, double s, double r);
	~Ring();

	void set_tilt();
	const char *name()			{ return "Ring";}
	int  type()					{ return ID_RING;}
    void render_object();
	void save(FILE *);
	int scale(double&n, double&f);
    void map_color(MapData*,Color&);
	void rebuild();
	void set_geometry();
	int render_pass();
	int shadow_pass();
    void select();
	bool setProgram();
    NodeIF *getInstance();
    NodeIF *getInstance(NodeIF *prev,int type);
    static Ring *newInstance();
    void setDefaultSize(double psize);
};

// analytic shadows (ring, eclipses), planet_shadows.h: defines before
// GLSLMgr::setDefString(), uniforms after the program is loaded
void analyticShadowDefs(Spheroid *s, char *defs);
void analyticShadowVars(Spheroid *s, GLSLVarMgr &vars);

#endif
