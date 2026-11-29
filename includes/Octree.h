// Octree.h

#ifndef _OCTREE
#define _OCTREE

#include "defs.h"
#include "ObjectClass.h"
#include "ColorClass.h"
#include "NoiseClass.h"
#include "Util.h"
#include <vector>

class OctTree;
class StarTree;
class Image;
class TNode;

//************************************************************
// OctNode class
//************************************************************
class OctNode
{
	enum {
		SPLIT=1,
		COMBINE=2
	};

protected:
	typedef struct odata {
	uint  lvl	    : 5;	   // subdivision level
	uint  slvl	    : 2;	   // subdivision level target
  	uint  tests    : 2;       // test flags
  	uint  visible  : 1;       // visibility flag
  	uint  clipped  : 1;       // visibility flag
  	uint  flags    : 2;       // class flag
 } odata;

	odata info;			// misc
	float _density;
	float _value;
	int lx,ly,lz;      // position
	OctNode **child;	// children
public:
	OctNode(uint,int,int,int);
	virtual ~OctNode();

	int  children()				{ return child?8:0;}
	uint level()				{ return info.lvl;}
	uint slevel()				{ return info.slvl+1;}
	uint order()				{ return info.lvl;}
	void set_level(uint i)		{ info.lvl=i;}
	void set_slevel(uint i)	{ info.slvl=i-1;}
	double cellsize()			{ return (double)(1<<info.lvl);}

	void set_density(double d)	{ _density=(float)d;}
	double density()			{ return _density;}
	double value();
	void setValue();

	bool isActive()				{ return !child && visible() && !clipped() && density();}

	void clr_tests()			{ info.tests=0;}
	void set_ctest()			{ BIT_ON(info.tests,COMBINE);}
	void set_stest()			{ BIT_ON(info.tests,SPLIT);}
	int ctest()					{ return info.tests & COMBINE?1:0;}
	int stest()					{ return info.tests & SPLIT?1:0;}

	void set_visible()			{ info.visible=1;}
	void clr_visible()			{ info.visible=0;}
	int visible()				{ return info.visible;}

	int clip_test();
	void set_clipped()			{ info.clipped=1;}
	void clr_clipped()			{ info.clipped=0;}
	int clipped()				{ return info.clipped;}

	void set_flags(uint d)		{ info.flags=d;}
	uint flags()				{ return info.flags;}

	OctNode *locate(Point &);
	int contains(Point &);
	void set_tests();

	void visit(void  (OctNode::*func)());
	void visit(void (*func)(OctNode*));

	Point  center();
	double size();
	virtual void split();
	virtual void combine();
	virtual void render();
	virtual void adapt();
	virtual void select();
	virtual Point randomize();
	virtual double calc_density(Point &);
	virtual Point point();

	friend class OctTree;
};

//************************************************************
// DensityNode class
//************************************************************
class DensityNode : public OctNode
{
public:
	DensityNode(uint,int,int,int);
	virtual void render();
};

//************************************************************
// OctTree class
//************************************************************
class OctTree
{
protected:

	int flags;
	OctNode *root;
	uint  levels;
	void   free();
	static Point  last_view;
	int changed_view();
public:
	Object3D   *object;
	static LinkedList<OctNode*> unsorted;
	static ValueList<OctNode*> sorted;
	static double max_value;
	static bool sort_nodes;

	int    nodes;
	int    vtype;
	int    maxnodes;
	double z1,z2;
	double units;
	double wscale;
	double gscale;
	double nscale;
	double size;
	double dispersion;
	double diffusion;
	double shape_exterior;
	double shape_interior;
	double shape_sharpness;
	double shape_solidity;
	double resolution_value;
	double resolution_scale;
	double density_value;
	double density_scale;
	double normal_ext;
	double hidden_ext;
	double smooth_ext;
	double combine_factor;
	double maxsize;
	double minsize;
	double fullsize;
	Point  origin;
	Point  selpt;   // selected point (tree-local coords)
	Point  eyept;   // eye position (tree-local) captured in the last select()

	void sortNodes();

	OctTree(double l, double s);
	~OctTree();

	void visit(void (OctNode::*f) ())	{ root->visit(f);}
	void visit(void (*f) (OctNode *))	{ root->visit(f);}
	double density()					{ return density_value*density_scale;}
	double resolution()					{ return resolution_value*resolution_scale;}
	uint level()						{ return levels;}
	virtual void make_current();
	virtual OctNode  *build(uint,int,int,int);
	virtual void scale();
    virtual int scale(double &zn, double &zf);
	virtual void normalize(Point &);
	virtual void init();
	virtual void render();
	virtual void adapt();
	virtual double adapt_scale()	{ return 1;} // > 1: coarser cells
	virtual void select();
	virtual void rebuild();
	virtual int test_clipped(Point &p);
	virtual double test_surface(Point &p);
	virtual void init_node(OctNode *);
	virtual int inside();
	virtual Point point(OctNode *);
	virtual void draw_selpt();
	virtual const char *typeName();
};

//************************************************************
// DensityTree class
//************************************************************
class DensityTree : public OctTree
{
protected:
	enum {
		COLOR_EXPR   =0x0010,
		TEXTURE_EXPR =0x0020
	};

	double rmax,cf;
	double c1,a1,a2;
public:
	double gradient;
	double inner_radius;
	double outer_radius;
	double compression;
	double twist_angle;
	double twist_radius;
	double noise_saturation;
	double noise_cutoff;
	double noise_vertical;
	double noise_amplitude;
	double center_radius;
	double center_bias;

	double color_mix;
	double color_bias;
	Color  dcols[8];
	int ncols;

	static const char *def_noise_expr;
	static const char *def_color_list;
	static const char *def_color_expr;

	DensityTree(double l, double u);
   ~DensityTree();

   	void set_color_expr(int i)		{ BIT_SET(flags,COLOR_EXPR,i);}
	void set_texture_expr(int i)	{ BIT_SET(flags,TEXTURE_EXPR,i);}
	int color_expr()				{ return (flags & COLOR_EXPR)?1:0;}
	int texture_expr()				{ return (flags & TEXTURE_EXPR)?1:0;}

	virtual OctNode *build(uint,int,int,int);
	virtual void init_node(OctNode *);

	virtual void init();
	virtual void scale();
    virtual int scale(double &zn, double &zf);
	virtual void make_current();
	virtual void render();
	virtual double test_surface(Point &p);
	virtual int inside();
	double shape_noise(Point &p);
	double point_density(Point p, double sm2, int &slevel);
};

//************************************************************
// StarTree class
//************************************************************
class StarTree : public DensityTree
{
protected:
	enum {
		RENDER_FG=0x1000,
		RENDER_BG=0x2000
	};

public:
	// night sky: views from inside the star disk (e.g. a system in an arm)
	// are drawn from a star catalog and a milky way texture computed from
	// the galaxy density around the eye (see update_sky()) instead of the
	// octree cell sprites
	double sky_exposure;  // magnitudes beyond the naked-eye limit (0=naked eye)
	double sky_stars;     // visible star density
	double sky_band;      // milky way brightness
	double mw_ampl;       // milky way clouds: light = density x (1 + mw_ampl x milkyway.expr)
	double hii_ampl;      // star nurseries: contrast of nursery.expr (more, brighter clouds)
	// outside view arms (Density tab): out of the plane, stretch of the noise
	double arm_warp;      // integral sign warp of the outer disk
	double arm_lift;      // arms above or below the plane
	double arm_stretch;   // noise stretched along the arms in them (0..1: fully unwound)
	double gap_stretch;   // and between them
	double arm_widthc;    // arm width (0.1..1; -1: from the preset and noise.cutoff, as old files)
	double arm_waves;     // lift: waves up and down along the arms
	double gap_density;   // star light between the arms (1: as the model, 0: none)
	double young_inner;   // young stars (arms, clusters, nurseries) only outside this radius (0: no limit)
	double dust_lit;      // dust lit by the core (0: none)
	double dust_spread;   // tendrils of dust.expr out of the lanes into the gaps (0: none)
	double arm_ampl;      // arm shape: Ampl of arms.expr (Structure tab)
	double arm_width_value(); // the width the model uses (as arm_widthc)

	struct SkyStar { Point p; float c[4]; float pts; float dm; int glow; }; // dm: magnitudes above the limit
	SkyStar *sky_list;    // star catalog (tree-local positions)
	int    sky_nstars;
	float  *sky_samples;  // ray march samples (see march_sky())
	short  *sky_nsteps;   // samples per ray
	unsigned int sky_tex; // milky way texture (star clouds, debug dump, fallback)
	unsigned int sky_vol; // march samples as 3D textures for the GPU ray march
	unsigned int sky_dvol;
	unsigned int sky_svol; // the web, Dust Spread, Dust Lit (skyspread: see sky_spr)
	// GPU ray march parameters (galaxy.frag), set in march/compose
	double sky_q;         // distance step ratio
	double sky_d0;        // resolved star distance (ly)
	double sky_gain;      // tone map gain
	double sky_gamma;     // tone map stretch
	bool   sky_model;     // samples from the galaxy model (sample_model())
	double sky_inw;       // 0: sky mostly dark (seen from outside the light) .. 1: light in every direction
	double sky_black;     // black level of the band (the darkest part of the sky)
	double sky_mscale;    // model emission -> sample density
	double sky_mR;        // model radius
	double sky_taus;      // dust optical depth scale (per ly)
	// GPU dust: dust.expr evaluated per pixel in galaxy.frag (SKY_DUST)
	// - sky_env: dust layer envelope per march sample (skydust green)
	// - sky_dtab: expression range per level of detail w (log2 of the
	//   highest noise frequency, dust units): lo, 1/(hi-lo), cloud scale,
	//   flat value (>=0: no variation left, uniform mean extinction)
	enum { SKY_NTAB=40 };
	float  *sky_env;
	// - sky_spr: per march sample, the dust the expression's value adds
	//   (galaxy_model.h): web amplitude, Dust Spread amplitude (units of
	//   the envelope), the lanes' wide profile Dust Spread is cut from,
	//   Dust Lit: the light scattered per unit of dust (x sky_litc)
	float  *sky_spr;
	float  sky_litc[3]; // Dust Lit color, model -> night sky units
	float  sky_dtab[SKY_NTAB*4];
	bool   sky_dtab_ok;
	static double sky_dtab0;  // w of the first entry
	static double sky_dtabd;  // w step
	void set_sky_dust_vars(unsigned int program);
	void make_dust_table(class Galaxy *g, std::vector<Point> &pts, double lo, double hi, double gfull);
	void upload_sky_volume();
	void set_sky_vars(class GLSLVarMgr &vars);
	unsigned int sky_dlist; // star display list
	Point  sky_eye;       // eye position of the last march
	enum { SKY_NPARAMS=13 };
	double sky_params[SKY_NPARAMS]; // settings used in the last compose
	bool   sky_dirty;     // galaxy changed: march again
	bool   sky_active;    // sky mode used in the last render
	bool   sky_list_dirty; // recompile the star display list
	double sky_pick_min;  // faintest pickable star (dm)

	void sky_invalidate()	{ sky_dirty=true; sky_dtab_ok=false;}
	void ensure_dust_table();
	bool update_sky(bool build=true);
	bool   sky_deferred;  // update_sky(false) needed to build (march_sky), didn't
	void march_sky();
	void compose_sky();
	void render_band();
	void render_sky_stars();
	void dump_sky(const char *path, double gain);
	unsigned char *sky_pix; // milky way texture copy (debug dump)
	Point point(OctNode *);
	// volumetric outside view (galaxy_vol.frag): a structured galaxy model
	// ray marched per pixel instead of the octree cell sprites
	enum { GV_ELLIPTICAL=0, GV_SPIRAL=1, GV_BARRED=2, GV_FLOCCULENT=3, GV_GLOBULAR=4,
	       GV_LENTICULAR=5, GV_IRREGULAR=6, GV_PECULIAR=7, GV_TYPES=8 };
	static const char *typeLabel(int t);
	struct GalaxyModel {
		int    type;
		double disk_scale, disk_height, disk_bright, disk_outer;
		double bulge_radius, bulge_flat, bulge_bright;
		double bar_length, bar_ratio, bar_bright, bar_angle;   // angle in degrees
		double arms, pitch, arm_width, arm_contrast;           // pitch in degrees
		double arm_start, flocculence, warp, rotation;         // rotation in degrees
		double dust, dust_offset, dust_thick, dust_filaments;
		double hii, hii_freq, young, hii_amount, knots;
		double arm_radius;   // radius of the arm pattern (x outer radius)
		double gain, stretch;
		double seed;         // noise offset (variations of a model)
		Color  cbulge, cdisk, carm, chii;
		Color  cdust; // glow of the dust (infrared images; alpha 0: none, dark dust)
		Color  ccluster; // clusters of young stars (knots along the arms, nebula cores)
		GalaxyModel();
	};
	GalaxyModel gv;       // model settings not taken from the shape controls
	void volume_model(GalaxyModel &g); // gv + type defaults + shape controls
	void set_volume_vars(class GLSLVarMgr &vars);
	static int vol_steps(); // ray march steps of the outside view: from the scene quality
	void render_volume();
	static bool volume_quad(double eye[3], double *ms=0); // screen quad with the rays of the current matrix (in strips: ms the time of the last one)
	double vol_ms;        // GPU time of the last render_volume() (ms): its number of strips
	double model_radius()	{ return rmax>0?rmax:0.5*outer_radius*size;} // (as set_volume_vars())
	double vol_eye[3];    // eye of the last render_volume() (galaxy coordinates)
	unsigned int vstars_list; // star catalog of the outside view (display list)
	int    vstars_n;
	double vstars_key[12]; // model settings it was made for
	void make_vol_stars(const GalaxyModel &g, double R);
	void render_vol_stars();
	double vstars_fade;   // brightness of the catalog stars (night sky near the switch: fading)
	Point *vstars_pick;   // bright stars of the catalog (tree-local): the
	int    vstars_npick;  // stars that can be picked in the outside view
	bool   vol_view();    // volumetric outside view (not inside, no night sky)
	float *sample_model(double q, double R, float **extra); // model samples for the night sky
	void draw_vol_selpt(); // selected star of the outside view
	void set_vol_stars_vars(class GLSLVarMgr &vars);

	StarTree(double l);
	double bgpt1;
	double fgpt1;
	double fgfar;
	double bg_density;
	double ptscale;
	double nova_density;
	double nova_size;
	double fg_random;
	double bg_random;

	void set_render_fg(int i) { BIT_SET(flags,RENDER_FG,i);}
	void set_render_bg(int i) { BIT_SET(flags,RENDER_BG,i);}
	int render_fg()				{ return (flags & RENDER_FG)?1:0;}
	int render_bg()				{ return (flags & RENDER_BG)?1:0;}
	void scale();
    int scale(double &zn, double &zf);
	void make_current();
	void select();
	double test_surface(Point &p);
	int inside()				{ return vtype==INSIDE;} // set in scale()
	void draw_selpt();
	const char *typeName();
};


#endif

