// OrbitalClass.cpp
#include "SceneClass.h"
#include "RenderOptions.h"
#include "Effects.h"
#include "matrix.h"
#include "MapClass.h"
#include "MapNode.h"
#include "Octree.h"
#include "TerrainClass.h"
#include "ImageClass.h"
#include "ImageMgr.h"
#include "GLSLMgr.h"
#include "AdaptOptions.h"
#include "FileUtil.h"
#include "UniverseModel.h"
#include "Rocks.h"
#include "Plants.h"
#include <unordered_map>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <ctime>

extern	void rebuild_scene_tree();
extern	void select_tree_node(NodeIF *n);
extern void setCenterText(char *text);

extern double Theta,Phi,Radius,Sfact;

//#define GEOMETRY_TEST
#define WRITE_STAR_DATA
//#define DEBUG_RENDER
#define DEBUG_TEMP 0
//#define DEBUG_AVE_TEMP
#define DEBUG_GENERATE
//#define DEBUG_COLORS
//#define PRINT_ASTEROID_STATS
#define USE_IDTABLE
#define NOISE_DP     // double precision pixel noise point on planets (not with geometry shader)

static int debug_temp=DEBUG_TEMP;

// double precision pixel noise point (see noise_funcs.h,
// GLSLMgr::setVertexAttributes): add to the shader defines before loadProgram
// ---- analytic shadows (shader computed, no shadow map) ----
// analytic_shadows: 1 (default) rings shadow their planet with their own
// transparency (planetoid.frag RING_SHADOW: ray to the sun crosses the ring
// plane, transmittance from the ring's opacity profile) and the planet
// shadows its ring (ring.frag PLANET_SHADOW: ray/sphere, penumbra from the
// sun's size). Planets and moons shadow each other the same way (eclipses,
// lighting.frag SPHERE_SHADOWS). Rings, and planets and moons other than the
// view object, are then left out of the shadow map passes: the map only
// handles the view object's own terrain and what's near it.
// 0: the old shadow map shadows (solid ring shadows)
int analytic_shadows=1;
#define RING_SUN_ANG 0.0047       // sun angular radius (rad) for the penumbra

// the planet's ring (or 0)
static Ring *findRing(Spheroid *s){
	Node<Object3D*> *ptr=s->children.ptr;
	s->children.ss();
	Object3D *obj;
	Ring *ring=0;
	while((obj=s->children++)){
		if(obj->type()==ID_RING){
			ring=(Ring*)obj;
			break;
		}
	}
	s->children.ptr=ptr;
	return ring;
}

// ring opacity at n radii from the inner (0) to the outer (n-1) edge, as
// the ring shader draws it: the ring's band texture (its Texture, the
// terrain root) looked up at PHI=0.5+asin(f)/PI (RingMap: radius=inner+
// width*sin|phi|; the band image is mirrored about 0.5, REFLECT).
//   bands with alpha:    opacity=texamp*alpha
//   bands without alpha: the ring only looks see-through where its colors
//                        are dark (against space), so opacity=texamp*
//                        brightness (relative to the brightest band): for
//                        a thin ring, brightness ~ particle density
// Without a texture: opaque
static Texture *ringTexture(Ring *ring){
	TNode *root=ring->terrain.get_root();
	if(root && root->typeValue()==ID_TEXTURE){
		Texture *t=((TNtexture*)root)->texture;
		if(t && t->timage && t->timage->valid())
			return t;
	}
	TerrainProperties *tp=ring->map?ring->map->tp:0;
	if(tp){
		for(int i=0;i<tp->textures.size;i++){
			Texture *t=tp->textures[i];
			if(t && t->t1d() && t->timage && t->timage->valid())
				return t;
		}
	}
	return 0;
}
static bool ringProfile(Ring *ring, float *op, int n){
	Texture *tx=ringTexture(ring);
	bool use_alpha=false;
	if(!tx){
		for(int i=0;i<n;i++)
			op[i]=1.0f;
	}
	else{
		Image *im=tx->timage;
		bool rgba=(im->type()==RGBA_DATA && im->comps()==4);
		// band images are 1 x N or N x 1
		int np=im->width>im->height?im->width:im->height;
		int w0=np-1;
		double amin=1,amax=0,lmax=0;
		double *al=new double[n];
		double *lu=new double[n];
		for(int i=0;i<n;i++){
			double f=(double)i/(n-1);
			double x=0.5+asin(clamp(f,0.0,1.0))/PI;     // PHI
			double c=x*np-0.5;
			int i1=(int)floor(c);
			double w=c-i1;
			int a1=i1<0?0:(i1>w0?w0:i1);
			int a2=i1+1<0?0:(i1+1>w0?w0:i1+1);
			Color c1=im->p2c(a1),c2=im->p2c(a2);      // (p2c() returns alpha 1)
			lu[i]=c1.intensity()*(1-w)+c2.intensity()*w;
			al[i]=1.0;
			if(rgba){
				Color *cd=(Color*)im->data;
				al[i]=cd[a1].alpha()*(1-w)+cd[a2].alpha()*w;
			}
			amin=al[i]<amin?al[i]:amin;
			amax=al[i]>amax?al[i]:amax;
			lmax=lu[i]>lmax?lu[i]:lmax;
		}
		use_alpha=amax-amin>0.02;
		for(int i=0;i<n;i++){
			double o=use_alpha?al[i]:(lmax>0?lu[i]/lmax:1.0);
			op[i]=(float)clamp(tx->texamp*o,0.0,1.0);
		}
		delete [] al;
		delete [] lu;
	}
	return tx!=0;
}

// analytic sphere shadows (sphere_shadow.h): the planet and its moons,
// except 'self' (a receiver doesn't shadow itself this way)
#define MAX_SHADOW_SPHERES 8
static void setShadowSpheres(GLSLVarMgr &vars, Spheroid *planet, Object3D *self){
	float sph[MAX_SHADOW_SPHERES*4];
	int n=0;
	auto add=[&](Spheroid *s){
		if(!s || s==self || n>=MAX_SHADOW_SPHERES || !s->isEnabled())
			return;
		Point pc=s->point.mm(TheScene->invViewMatrix);
		pc=pc.mm(TheScene->viewMatrix);
		sph[4*n]=pc.x; sph[4*n+1]=pc.y; sph[4*n+2]=pc.z; sph[4*n+3]=s->size;
		n++;
	};
	add(planet);
	Node<Object3D*> *ptr=planet->children.ptr;
	planet->children.ss();
	Object3D *obj;
	while((obj=planet->children++)){
		if(obj->type()==ID_MOON)
			add((Spheroid*)obj);
	}
	planet->children.ptr=ptr;
	for(int i=n*4;i<MAX_SHADOW_SPHERES*4;i++)
		sph[i]=0;
	vars.newFloatArray((char*)"shadow_sph",sph,MAX_SHADOW_SPHERES*4);
	vars.newIntVar("shadow_nsph",n);
	vars.newFloatVar("shadow_sun",RING_SUN_ANG);
}

// ---- analytic shadows on an object and on what's placed on it
// (planet_shadows.h): rocks, plants and sprites read the shadow map, which
// has no rings or other planets and moons in it
// not limited to twilight like the map: an eclipse can happen at any time of
// day. Add the defines before GLSLMgr::setDefString(), the uniforms after
// the program is loaded.
static bool analyticShadowsOn(Spheroid *s){
	return analytic_shadows && s && (s->type()==ID_PLANET || s->type()==ID_MOON)
		&& Raster.shadows() && !TheScene->light_view() && !TheScene->test_view();
}
static Ring *shadowRing(Spheroid *s){
	Ring *ring=findRing(s);
	return (ring && ring->isEnabled())?ring:0;
}
void analyticShadowDefs(Spheroid *s, char *defs){
	if(!analyticShadowsOn(s))
		return;
	sprintf(defs+strlen(defs),"#define SPHERE_SHADOWS\n");
	if(shadowRing(s))
		sprintf(defs+strlen(defs),"#define RING_SHADOW\n#define RING_NOP %d\n",RING_NOP);
}
void analyticShadowVars(Spheroid *s, GLSLVarMgr &vars){
	if(!analyticShadowsOn(s))
		return;
	Ring *ring=shadowRing(s);
	if(ring){
		// ring plane: the planet's equator (the ring shares its tilt), pole =
		// the object y axis in eye space; radii in the same (scene) units
		Point p0=Point(0,0,0).mm(TheScene->viewMatrix);
		Point p1=Point(0,1,0).mm(TheScene->viewMatrix);
		Point pole=(p1-p0).normalize();
		Point pc=s->point.mm(TheScene->invViewMatrix);
		pc=pc.mm(TheScene->viewMatrix);
		vars.newFloatVec("ring_center",pc.x,pc.y,pc.z);
		vars.newFloatVec("ring_pole",pole.x,pole.y,pole.z);
		vars.newFloatVar("ring_r0",ring->inner_radius);
		vars.newFloatVar("ring_r1",ring->size);
		vars.newFloatVar("ring_sun",RING_SUN_ANG);
		// the profile the ring computed when it was last drawn (its band
		// texture isn't always available when the planet is drawn)
		float op[RING_NOP];
		for(int i=0;i<RING_NOP;i++)
			op[i]=ring->shadow_op_valid?ring->shadow_op[i]:1.0f;
		vars.newFloatArray((char*)"ring_op",op,RING_NOP);
	}
	// a moon: its planet and the other moons; a planet: its moons
	Spheroid *root=s->type()==ID_MOON?(Spheroid*)s->getParent():s;
	setShadowSpheres(vars,root,s);
}

static void addNoiseDP(){
#ifdef NOISE_DP
	strcat(GLSLMgr::defString,"#extension GL_ARB_gpu_shader_fp64 : enable\n");
	strcat(GLSLMgr::defString,"#extension GL_EXT_gpu_shader4 : enable\n");
	strcat(GLSLMgr::defString,"#define NOISE_DP\n");
#endif
}

extern const char *pstg[];

static void show_render_state(Object3D *obj){
#ifdef DEBUG_RENDER
	const char *side="";
	if(obj==TheScene->viewobj)
		side="viewobj";
	else if(obj->getParent() == TheScene->viewobj){
		if(obj->inside())
			side="inside";
		else if(obj->outside())
			side= "outside";
	}
	cout<<pstg[TheScene->bgpass]<<" " << obj->name() << " " << side << endl;
#endif
}

#ifndef WRITE_STAR_DATA
#include "star_data.h"
#endif

extern double Gscale,Hscale,Rscale,Temp,Tave,Tsol,Tgas,Sfact;
extern void inc_tabs();
extern void dec_tabs();
extern char tabs[];
extern void d2f(double doubleValue, float  &floatHigh, float &floatLow,double scale);
//#define DEBUG_OBJS
//#define DEBUG_BASE_OBJS

//#define DEBUG_SAVE  // show name on save

#define TDGET(name,value) if(exprs.get_local(name,Td)) tree_mgr->value=Td.s
#define TCGET(name,value) if(exprs.get_local(name,Td)) tree_mgr->value=Td.c
#define TSET(s,x) exprs.set_var(s, tree_mgr->x, tree_mgr->x != tree_defs->x)

static TerrainSym *ts=0;
static TerrainData Td;
enum {GAS=0,LIQUID=1,SOLID=2};
static int       def_ocean_state=LIQUID;
static int       def_ocean_auto=0;

static Color 	def_haze_color=WHITE;
static double  	def_haze_value=0;
static double  	def_haze_min=100*FEET;
static double  	def_haze_max=10*MILES;
static double  	def_haze_height=0.1;
static Color 	def_fog_color=WHITE;
static double  	def_fog_min=10*FEET;
static double  	def_fog_max=1000*FEET;
static double  	def_fog_vmin=0;
static double  	def_fog_vmax=1000*FEET;
static double  	def_fog_value=0;
static double  	def_fog_glow=0.2;
static double  	def_temp_factor=0.1;
static double  	def_season_factor=0.5;

static Color 	def_twilite_color=BLACK;
static double	def_scatter_mix=0.8;
static double	def_scatter_max=0.9;
static double	def_redden=1.0;
// exp(-2*(beta-beta_red)) for the 1/lambda^4 Rayleigh ratios: the sunset color
// the original hard-coded reddening produced (REDDEN_DEF in sunlight.h)
static Color	def_redden_color=Color(1.0,0.5,0.01785);
static double	def_redden_grad=1.0;
static double	def_twilite_value=1;
static double	def_twilite_max=0.2;
static double	def_twilite_min=-0.2;
static Color	def_shadow_color=Color(0,0,0,0.7);
static double	def_symmetry=1;
static double	def_hscale=0.0005;

static int gen_type=0;
static double Ampl=0;
static double Prob=0;
static double Maxs=0;
static double Noise=0;
static double Lbias=0;
static double Hbias=0;
static double Nscale=0;
static bool   Nrocks=false;

//************************************************************
// Orbital class
//************************************************************

double NodeIF::r[RANDS];
double NodeIF::s[RANDS];

LinkedList<double>Orbital::seedlist;

void Orbital::pushSeed(){
	TheNoise.rseed=rseed+TheScene->rseed;
	seedlist.push(rseed);
}
void Orbital::popSeed(){
	rseed=seedlist.pop();
	TheNoise.rseed=rseed+TheScene->rseed;
}
void Orbital::setSeed(double val){
	rseed=val;
	TheNoise.rseed=rseed+TheScene->rseed;
}
void Orbital::setDefault(){
	setSeed(0);
}

// constructors

Orbital::Orbital(double s) : ObjectNode(s)
{
	set_defaults();
}

Orbital::Orbital(Orbital *m) : ObjectNode(m)
{
	set_defaults();
	if(m)
		exprs.parent=&(m->exprs);
}

Orbital::Orbital(Orbital *m, double s) : ObjectNode(m,s)
{
	set_defaults();
	if(m)
		exprs.parent=&(m->exprs);
}

Orbital::Orbital(Orbital *m, double s, double r)
		: ObjectNode(m,s)
{
	set_defaults();
	orbit_radius=r;
	if(m)
		exprs.parent=&(m->exprs);
	set_cargs(2);
}

Orbital::~Orbital(){ }

void Orbital::set_defaults()
{
	orbit_skew=orbit_angle=orbit_phase=orbit_radius=orbit_distance=0.0,orbit_eccentricity=0;
	year=day=tilt=pitch=rot_angle=rot_phase=0.0;
	detail=1;
	set_color(WHITE);
	name_str[0]=0;
	exprs.setParent(this);
	exprs.setFlag(NODE_HIDE);
	ambient=Color(1,1,1,DEFAULT_AMBIENT);
	emission=Color(1,1,1,0);
	diffuse=Color(1,1,1,1);
	specular=Color(1,1,1,DEFAULT_SPECULAR);
	albedo=DEFAULT_ALBEDO;
	shine=DEFAULT_SHINE;
	sunset=0.2;
	shadow_intensity=1;
	rseed=0;
	Gscale=1;
}

void Orbital::set_lighting(){
    if(TheScene->render_mode()){
        Lights.defaultLighting();
        Lights.setDiffuse(1.0);
    	Lights.setEmission(emission);
    	Lights.setSpecular(specular.alpha());
    	Lights.setShininess(shine);
    }
}

void Orbital::set_wscale(){
	double wscale=0.5*TheScene->window_width*size/tan(RPD*TheScene->fov/2);
	GLSLMgr::wscale=wscale;
}

void Orbital::set_tilt() {}
void Orbital::orient() {}
void Orbital::setMatrix() {TheScene->set_matrix(this);}

void Orbital::set_rotation() {}
void Orbital::init_view() { TheScene->maxht=0;}
Bounds *Orbital::bounds(){return 0;}
TNode *Orbital::set_terrain(TNode *r)	{return 0;}
Color Orbital::color()				{ return _color;}
void Orbital::set_color(Color c)	{ _color=c;}
int Orbital::getChildren(LinkedList<NodeIF*>&l){
	int n=exprs.getChildren(l);
    n+=ObjectNode::getChildren(l);
	return n;
}
void Orbital::getDateString(char *s) {*s=0;}
void Orbital::getTempString(char *s) {*s=0;}
double Orbital::getTemperature() {return 0;}

void Orbital::free() {}
void Orbital::set_surface(TerrainData &d){}
void Orbital::set_mode(int d) {}
void Orbital::set_debug(int d) {}
TNode  *Orbital::add_expr(int t, char *s, TNode *r)
{
	TNode  *node=exprs.add_expr(s,r);
	return node;
}
TNode  *Orbital::add_image(TNode *r)
{
	TNode  *node=exprs.add_image(r);
	return node;
}
TNinode  *Orbital::get_image(char *s)
{
	return exprs.get_image(s);
}
TNinode  *Orbital::replace_image(TNinode *i, TNinode *r){
	return exprs.replace_image(i,r);
}

//-------------------------------------------------------------
// Orbital::update_image_exprs() replace the image expression "name" (e.g.
// bands("R123",...)) in every object that has it with "expr", so an edit in
// the image editor is saved with the scene. Otherwise the object's old
// expression rebuilt the image when the scene was loaded again (temporary
// 1D images are deleted at startup and regenerated from the scene).
// Returns the number of objects updated.
//-------------------------------------------------------------
static char *uie_name=0;
static char *uie_expr=0;
static int   uie_count=0;
static void update_image_expr(Object3D *obj){
	if((obj->type()&ID_ORBITAL)!=ID_ORBITAL)
		return;
	Orbital *orb=(Orbital*)obj;
	TNinode *old=orb->get_image(uie_name);
	if(!old)
		return;
	TNinode *n=(TNinode*)TheScene->parse_node(uie_expr);
	if(!n)
		return;
	orb->replace_image(old,n);
	n->init();
	delete old;
	uie_count++;
}
int Orbital::update_image_exprs(char *name, char *expr){
	if(!name || !expr || !TheScene || !TheScene->objects)
		return 0;
	uie_name=name;
	uie_expr=expr;
	uie_count=0;
	TheScene->objects->visitAll(update_image_expr);
	return uie_count;
}

TNvar *Orbital::addExprVar(const char *name,const char *expr){
	char buff[2048];
	strcpy(buff,expr);
	char *var_name;
	MALLOC(32, char, var_name);
	strcpy(var_name, name);
	TNode *val=TheScene->parse_node(buff);
	TNvar *var=(TNvar*)exprs.add_expr(var_name,val);
	if(!var)
		cout<<"parser error:"<<expr<<endl;
	return (TNvar *)var;
}

void Orbital::setOrbitFrom(Orbital *p){
	rot_angle=p->rot_angle;
	orbit_angle=p->orbit_angle;
	rot_phase=p->rot_phase;
	orbit_phase=p->orbit_phase;
	year=p->year;
	day=p->day;
	pitch=p->pitch;
	orbit_skew=p->orbit_skew;
	orbit_eccentricity=p->orbit_eccentricity;
	orbit_radius=p->orbit_radius;
	origin=p->origin;
}

//-------------------------------------------------------------
// Orbital::NodeIF methods
//-------------------------------------------------------------
const char *Orbital::typeName() {
	return name();
}
//-------------------------------------------------------------
char *Orbital::nodeName() {
	return name_str;
}
//-------------------------------------------------------------
//-------------------------------------------------------------
NodeIF *Orbital::addChild(NodeIF *c){
   if(c->typeClass()&ID_OBJECT)
   	   ObjectNode::addChild(c);
   else if(c->typeClass()==ID_TERRAIN)
	   exprs.addChild(c);
   return c;
}

//-------------------------------------------------------------
NodeIF *Orbital::addAfter(NodeIF *b,NodeIF *c){
	if(c->typeClass()&ID_OBJECT)
		ObjectNode::addAfter(b,c);
	else if(c->typeClass()==ID_TERRAIN){
		if(b->expanded() || b->isEmpty())
			b->addChild(c);
		else
			exprs.addChild(c);
	}
	return c;
}

//-------------------------------------------------------------
NodeIF *Orbital::removeChild(NodeIF *c){
	if(c->typeClass()&ID_OBJECT){
  		ObjectNode::removeChild(c);
  		if(TheScene->viewobj==c){
  		    TheScene->viewobj=(ObjectNode*)c->getParent();
  		    TheScene->selobj=TheScene->vobj=TheScene->viewobj;
  		    TheScene->focusobj=0;
  		    TheScene->change_view(ORBITAL);
  		    TheScene->views_reset();
  		}
  	}
	else if(c->typeClass()==ID_TERRAIN)
        exprs.removeChild(c);
	return c;
}
//-------------------------------------------------------------
NodeIF *Orbital::replaceChild(NodeIF *c,NodeIF *n){
	if(c->typeClass()&ID_OBJECT){
  		ObjectNode::replaceChild(c,n);
		if(TheScene->viewobj==c){
			TheScene->viewobj=(ObjectNode*)n;
			TheScene->selobj=TheScene->viewobj;
		}
  	}
   	else if(c->typeClass()==ID_TERRAIN)
        exprs.replaceChild(c,n);
	return n;
}

//-------------------------------------------------------------
// Orbital::setName() set user name
//-------------------------------------------------------------
void Orbital::setName(char *s) {
	strncpy(name_str,s,maxstr);
	exprs.set_var("name",name_str,1);
}

//-------------------------------------------------------------
// Orbital::getName() get user name
//-------------------------------------------------------------
char *Orbital::getName() {
	if(exprs.get_local("name",Td)){
		return Td.string;
	}
    return 0;
}

//-------------------------------------------------------------
// Orbital::select() select children
//-------------------------------------------------------------
void Orbital::select()
{
	visit(&Object3D::select);
}

//-------------------------------------------------------------
// Orbital::adapt() adapt children
//-------------------------------------------------------------
void Orbital::adapt()
{
	visit(&Object3D::adapt);
}

//-------------------------------------------------------------
// Orbital::render() render children
//-------------------------------------------------------------
void Orbital::render()
{
	visit(&Object3D::render);
}

//-------------------------------------------------------------
// Orbital::set_lights() set light sources
//-------------------------------------------------------------
void Orbital::set_lights()
{
	visit(&Object3D::set_lights);
}

//-------------------------------------------------------------
// Orbital::init() set common variables
//-------------------------------------------------------------
void Orbital::init()
{
	exprs.init();
	get_vars();
}

//-------------------------------------------------------------
// Orbital::get_vars() reserve interactive variables
//-------------------------------------------------------------
void Orbital::get_vars()
{
	if(exprs.get_local("name",Td))
		strncpy(name_str,Td.string,maxstr);

	VGET("tilt",tilt,0);
	VGET("pitch",pitch,0);
	VGET("skew",orbit_skew,0);
	VGET("eccentricity",orbit_eccentricity,0);
	VGET("phase",orbit_phase,0);
	VGET("rot_phase",rot_phase,0);

	VGET("day",day,0);
	VGET("year",year,0);
	VGET("resolution",detail,1);
	if(exprs.get_local("color",Td))
		set_color(Td.c);
	else
		set_color(WHITE);
	if(exprs.get_local("ambient",Td))
		ambient=Td.c;
	else
		ambient=Color(1,1,1,DEFAULT_AMBIENT);
	if(exprs.get_local("emission",Td))
		emission=Td.c;
	else
		emission=Color(1,1,1,0);
	if(exprs.get_local("diffuse",Td))
		diffuse=Td.c;
	else
		diffuse=Color(1,1,1,1);
	if(exprs.get_local("specular",Td))
		specular=Td.c;
	else{
		specular=Color(1,1,1,DEFAULT_SPECULAR);
	}
	VGET("albedo",albedo,DEFAULT_ALBEDO);
	VGET("shine",shine,DEFAULT_SHINE);
	VGET("sunset",sunset,0.2);
	VGET("rseed",rseed,0.0);
}

//-------------------------------------------------------------
// Orbital::set_vars() set common variables
//-------------------------------------------------------------
void Orbital::set_vars()
{
	exprs.set_var("name",name_str,name_str[0]!=0);

	VSET("tilt",tilt,0);
	VSET("pitch",pitch,0);
	VSET("skew",orbit_skew,0);
	VSET("eccentricity",orbit_eccentricity,0);
	VSET("phase",orbit_phase,0);
	VSET("rot_phase",rot_phase,0);
	VSET("day",day,0);
	VSET("year",year,0);
	VSET("resolution",detail,1);
	CSET("color",color(),WHITE);
	CSET("ambient",ambient,Color(1,1,1,DEFAULT_AMBIENT));
	CSET("emission",emission,Color(1,1,1,0));
	CSET("specular",specular,Color(1,1,1,DEFAULT_SPECULAR));
	CSET("diffuse",diffuse,Color(1,1,1,1));
	VSET("albedo",albedo,DEFAULT_ALBEDO);
	VSET("shine",shine,DEFAULT_SHINE);
	VSET("sunset",sunset,0.2);
	VSET("rseed",rseed,0.0);
}

//-------------------------------------------------------------
// Orbital::randomize() randomize noise seed
//-------------------------------------------------------------
bool Orbital::randomize()
{
	if(!canRandomize())
		return false;
	setRseed(getRandValue());
	cout<<typeName()<<" "<<getRseed()<<endl;

	invalidate();
	visitChildren(&Object3D::invalidate);
	return true;
 }

//-------------------------------------------------------------
// Orbital::save() 	archiving routine
//-------------------------------------------------------------
void Orbital::save(FILE *fp)
{
	switch(cargs()){
	case 0:
		fprintf(fp,"() {\n");
	    break;
	case 1:
		fprintf(fp,"(%g) {\n",size);
	    break;
	case 2:
		fprintf(fp,"(%g,%g) {\n",size,orbit_radius);
	    break;
	}
    inc_tabs();
	set_vars();
#ifdef DEBUG_SAVE
	printf("save %-12s\n",name());
	exprs.save(fp);
	printf("\n");
#else
	exprs.save(fp);
#endif
}

//-------------------------------------------------------------
// Orbital::locate() set point to global coordinates
//-------------------------------------------------------------
void Orbital::locate()
{
	visit(&Object3D::locate);
}

//-------------------------------------------------------------
// Orbital::visit() visit the objects children & apply function
//-------------------------------------------------------------
void Orbital::visit(void (Object3D::*func)())
{
	Object3D *obj;

	children.ss();
	while(obj=children++){
		TheScene->pushMatrix();
		(obj->*func)();
		TheScene->popMatrix();
	}
}

//-------------------------------------------------------------
// Orbital::visit() visit the objects children & apply function
//-------------------------------------------------------------
void Orbital::visit(void (*func)(Object3D*))
{
	Object3D *obj;
	(*func)(this);
	if(children.size){
		children.ss();
		while(obj=children++){
			TheScene->pushMatrix();
			obj->visit(func);
			TheScene->popMatrix();
		}
	}
}

//-------------------------------------------------------------
// Orbital::animate() adjust orbit and rotation with time
//-------------------------------------------------------------
void Orbital::animate()
{
	double secs=0,cycles=0;

	if(year){
		secs=24*3600*year; // earth normal days
		cycles=TheScene->ftime/secs;
		// angle around focal point (as if a circular orbit)
		orbit_angle=P360(orbit_phase+360*cycles);

		double r=orbit_radius;
		double e=orbit_eccentricity;

        double c=cos(RPD*orbit_angle);
        double b=(c+e)/(1+c*e);//converts circular angle to elliptical angle
        double x=DPR*acos(b); // angle around COM

        if(orbit_angle>180) //fixes transition direction change in cosine
        	x=360-x;

		orbit_angle=x;
		c=cos(RPD*orbit_angle); // recalculate rotation angle
		orbit_distance=r*(1-e*e)/(1-e*c);

	}
	if(day){
		secs=day*3600;
		// back off 1 cycle per year (if year==day orbital is tidal locked)
		cycles-=TheScene->ftime/secs;
		rot_angle=P360(rot_phase+360*cycles);
	}
}


//-------------------------------------------------------------
// Orbital::set_ref() move to orbital position
//-------------------------------------------------------------
void Orbital::set_ref()
{
	animate();
	if(orbit_skew)
		TheScene->rotate(orbit_skew,1.0,0.0,0.0);
	if(orbit_angle)
		TheScene->rotate(orbit_angle,0.0,1.0,0.0);
	if(orbit_radius)
		TheScene->translate(0,0,orbit_distance);
}

//-------------------------------------------------------------
// Orbital::set_view()   		set eye matrix
//-------------------------------------------------------------
void Orbital::set_view()
{
	set_ref();
	set_tilt();
	set_rotation();
}

bool Orbital::isViewobj(){
	return TheScene->viewobj == this;
}

bool Orbital::containsViewobj(){
	if(isViewobj())
		return true;
	children.ss();
	Orbital *obj;
	while(obj=children++){
		if(obj->containsViewobj())
			return true;
	}
	return false;
}

//-------------------------------------------------------------
// Scene::getInstance() return prototype or randomly selected object
//-------------------------------------------------------------
// Galaxy::setPreset() a Shape tab preset: the type and its shape settings
void Galaxy::setPreset(int gv)
{
	StarTree *t=(StarTree*)tree;
	const char *nexpr=0; // (0: the default noise)
	if(gv<0||gv>=StarTree::GV_TYPES)
		gv=StarTree::GV_SPIRAL;
	switch(gv){
	default:
	case StarTree::GV_SPIRAL:
	case StarTree::GV_BARRED:
	case StarTree::GV_FLOCCULENT:
	case StarTree::GV_PECULIAR:
	case StarTree::GV_LENTICULAR:
		t->dispersion=4;
		t->diffusion=4;
		t->compression=0.6;
		t->noise_cutoff=0.07;
		t->noise_amplitude=1;
		t->noise_vertical=0.05;
		t->twist_radius=1.5;
		t->twist_angle=1.7;
		t->center_radius=0.3;
		t->outer_radius=0.8;
		t->inner_radius=0.8;
		t->gradient=0.9;
		t->density_value=1;
		t->shape_exterior=0.0001;
		t->shape_interior=0;
		switch(gv){
		case StarTree::GV_BARRED:
			t->noise_cutoff=0.0;
			t->twist_angle=0.7;
			break;
		case StarTree::GV_LENTICULAR:
			t->center_radius=0.45;
			t->twist_angle=0.3;
			t->noise_amplitude=0.3;
			break;
		case StarTree::GV_FLOCCULENT:
			t->center_radius=0.2;
			t->twist_angle=1.2;
			break;
		case StarTree::GV_PECULIAR:
			t->noise_amplitude=1.5;
			break;
		}
		break;
	case StarTree::GV_GLOBULAR:
		t->center_bias=0;
		t->outer_radius=0.6;
		t->inner_radius=0.6;
		t->center_radius=0.0;
		t->gradient=1;
		t->compression=0.5;
		t->noise_cutoff=0.1;
		t->density_value=0.5;
		t->diffusion=3;
		t->dispersion=20;
		t->noise_amplitude=0;
		t->noise_vertical=0;
		t->shape_exterior=0.0001;
		t->shape_interior=0;
		t->twist_angle=0.0;
		t->twist_radius=1;
		nexpr="noise(NLOD,14,5,0.5)\n";
		break;
	case StarTree::GV_ELLIPTICAL:
		t->center_bias=0;
		t->outer_radius=0.9;
		t->inner_radius=0.6;
		t->center_radius=0.8;
		t->gradient=2;
		t->compression=0.4;
		t->noise_cutoff=0.1;
		t->density_value=0.5;
		t->diffusion=3;
		t->dispersion=10;
		t->noise_amplitude=0.1;
		t->noise_vertical=1;
		t->shape_exterior=0.0001;
		t->shape_interior=0;
		nexpr="noise(NLOD,14,5,0.5)\n";
		break;
	case StarTree::GV_IRREGULAR:
		t->dispersion=4;
		t->diffusion=4;
		t->compression=0.9;
		t->noise_vertical=0.05;
		t->inner_radius=0.8;
		t->center_bias=1;
		t->twist_angle=1.4;
		t->twist_radius=1.2;
		t->gradient=1.5;
		t->outer_radius=0.7;
		t->density_value=0.4;
		t->center_radius=0.0;
		t->noise_cutoff=0.1;
		t->noise_amplitude=1;
		t->shape_exterior=0.0001;
		t->shape_interior=0;
		nexpr="noise(NLOD,2,12,0.65,0.2,2,10)\n";
		break;
	}
	t->gv.type=gv;
	t->arm_widthc=-1;
	t->arm_ampl=t->noise_amplitude;
	if(nexpr)
		setNoiseFunction((char*)nexpr);
	else
		setDefaultNoise();
	applyNoiseFunction();
}

//-------------------------------------------------------------
// Galaxy::randomizeLook() Generate: a color scheme and look at random
// (after setPreset(), which sets the shape)
// - theme: one of the palettes below (-1: any), each modelled on a kind of
//   galaxy photo: visible light (Hubble), composite (JWST + Hubble),
//   infrared (Spitzer, JWST MIRI), each jittered
// - also varied: dust (strength, glow, cloud shape), star nurseries (how
//   many, red vs white, shape), milky way clouds, and for the spirals a
//   little of the shape (winding, core, irregularity, arm width)
//-------------------------------------------------------------
void Galaxy::randomizeLook(int theme)
{
	StarTree *t=(StarTree*)tree;
	StarTree::GalaxyModel &g=t->gv;
	int type=g.type;
	// core, disk, arms, nursery, dust glow: rgb, brightness
	struct Theme { double c[5][4]; double dust,hii,neb; };
	static const Theme themes[]={
		// 0 visible light: yellow core, blue-white disk, pink nebulae
		{{{0.95,0.78,0.56,1},{0.62,0.70,0.90,1},{0.56,0.67,0.92,1},{0.88,0.34,0.45,1},{1,0.55,0.25,0}},1.0,2.0,0.05},
		// 1 old, golden: warm disk, few young stars
		{{{1.00,0.74,0.42,1.1},{0.88,0.74,0.56,0.9},{0.62,0.70,1.00,0.7},{1.00,0.36,0.50,0.8},{1,0.55,0.25,0}},1.3,1.2,0.02},
		// 2 young, blue (Triangulum like): many red nebulae
		{{{0.92,0.86,0.78,0.8},{0.50,0.64,1.00,1},{0.45,0.70,1.00,1.1},{1.00,0.30,0.40,1},{1,0.55,0.25,0}},0.7,3.0,0.3},
		// 3 composite (JWST + Hubble): white core, lavender disk, violet
		//   nebulae, glowing orange dust filaments
		{{{1.00,0.94,0.90,1},{0.58,0.60,0.95,0.45},{0.72,0.66,1.00,1},{0.80,0.30,1.00,1.1},{1.00,0.58,0.30,0.6}},1.4,2.5,0.4},
		// 4 infrared (Spitzer): cyan core, teal disk, green dust, orange knots
		{{{0.60,0.95,1.00,1},{0.20,0.72,0.72,0.6},{0.25,0.85,0.65,1},{1.00,0.55,0.22,1.1},{0.35,0.95,0.45,0.5}},1.2,2.0,0.3},
		// 5 golden with a blue ring (NGC 1512 like)
		{{{1.00,0.80,0.45,1.1},{1.00,0.76,0.42,1},{0.55,0.58,1.00,1.1},{0.75,0.45,1.00,1},{1,0.55,0.25,0}},1.1,2.5,0.15},
		// 6 mid infrared (JWST MIRI): orange-red dust webs, pale core
		{{{1.00,0.88,0.65,0.9},{0.85,0.42,0.14,0.3},{1.00,0.62,0.22,0.8},{1.00,0.88,0.45,1},{1.00,0.45,0.10,1.0}},1.8,2.0,0.2},
		// 7 starburst: pink nebulae everywhere, dusty orange core
		{{{1.00,0.68,0.42,1.1},{0.62,0.56,0.76,0.9},{0.76,0.60,0.88,1},{1.00,0.30,0.55,1.3},{0.60,0.30,0.18,0.15}},1.5,3.5,0.6},
	};
	const int NT=sizeof(themes)/sizeof(Theme);
	if(theme<0||theme>=NT)
		theme=(int)(NT*Rand())%NT;
	const Theme &th=themes[theme];
	auto jit=[](double v,double d){ return clamp(v+d*(2*Rand()-1),0,1); };
	Color *cols[5]={&g.cbulge,&g.cdisk,&g.carm,&g.chii,&g.cdust};
	for(int i=0;i<5;i++){
		const double *c=th.c[i];
		double a=c[3]>0?c[3]*(0.85+0.3*Rand()):0;
		*cols[i]=Color(jit(c[0],0.06),jit(c[1],0.06),jit(c[2],0.06),a);
	}
	// clusters of young stars: the arm color, mostly white
	{
		double w=0.4+0.3*Rand();
		Color a=g.carm;
		g.ccluster=Color(jit(w+(1-w)*a.red(),0.04),jit(w+(1-w)*a.green(),0.04),
			jit(w+(1-w)*a.blue(),0.04),0.85+0.3*Rand());
	}
	// dust: strength, cloud shape (NABS: creased filaments, a web)
	t->bg_random=th.dust*(0.6+0.8*Rand());
	char buff[256];
	// - noise type: perlin (GRADIENT) or simplex, ridged (NABS: creased
	//   filaments, the web) more often when the dust glows
	//   (VORONOI is left out: in the dust its clouds come out sparse)
	bool glow=g.cdust.alpha()>0;
	bool ridged=Rand()<(glow?0.8:0.5);
	const char *dtype=Rand()<0.65?"GRADIENT":"SIMPLEX";
	// - web of dust filaments between the arms: the noise amplitude and
	//   offset (6th, 9th arguments) push it past its normal range (offset
	//   0.3: a light web, 0.6+: dense; amplitude: denser still)
	double start=0.5*(int)(2+4*Rand());
	int orders=(int)(4+3.99*Rand());
	if(Rand()<(glow?0.8:0.4))
		sprintf(buff,"noise(%s%s,%g,%d,0.5,0.5,2,%g,4,0,%g)",dtype,ridged?"|NABS":"",
			start,orders,0.1*(int)(10+5.99*Rand()),0.1*(int)(3+4.99*Rand()));
	else
		sprintf(buff,"noise(%s%s,%g,%d,0.5,0.5,2)",dtype,ridged?"|NABS":"",start,orders);
	setSkyFunction("dust.expr",buff);
	// star nurseries: how many, red nebula vs white clusters, shape (any
	// noise type, ridged, squared: compact or wispy, clumped or cellular)
	t->nova_size=clamp(th.hii*(0.6+0.8*Rand()),0,5);
	t->nova_density=clamp(th.neb*pow(2.0,2*Rand()-1),0.005,1);
	static const char *ntypes[]={"GRADIENT","GRADIENT|NABS","SIMPLEX","SIMPLEX|NABS",
		"VORONOI","GRADIENT|SQR","SIMPLEX|SQR"};
	sprintf(buff,"noise(%s,%g,%d,0.5,0.5,2)",ntypes[(int)(7*Rand())%7],
		0.5*(int)(3+3*Rand()),(int)(2+3.99*Rand()));
	setSkyFunction("nursery.expr",buff);
	t->hii_ampl=0.1*(int)(8+5*Rand());
	// milky way clouds (light = density x (1 + this)): perlin or simplex
	// - strength as a factor, not the noise amplitude (6th argument): the
	//   shader noise doesn't scale its offset by the amplitude (the CPU
	//   noise does), so an amplitude other than 1 shifts the outside view
	{
		const char *mt=Rand()<0.6?"GRADIENT":"SIMPLEX";
		double ms=0.5*(int)(3+3*Rand());
		sprintf(buff,"noise(%s,%g,5,0.5,0.5,2)",mt,ms);
		t->mw_ampl=0.1*(int)(6+8*Rand());
	}
	setSkyFunction("milkyway.expr",buff);
	// spirals: some variety of shape around the preset
	bool spiral=type==StarTree::GV_SPIRAL||type==StarTree::GV_BARRED
		||type==StarTree::GV_FLOCCULENT||type==StarTree::GV_PECULIAR;
	if(spiral){
		t->twist_angle*=0.7+0.6*Rand();
		t->center_radius=clamp(t->center_radius*(0.75+0.5*Rand()),0.1,0.6);
		t->arm_ampl=clamp(t->noise_amplitude*(0.6+1.2*Rand()),0,2);
		t->noise_cutoff=clamp(t->noise_cutoff+0.5*(Rand()-0.6),-0.6,0.25);
		// out of the plane in some (as many real ones), noise stretched
		// along the arms more in them than between them
		t->arm_warp=Rand()<0.3?(Rand()<0.5?-1:1)*0.1*(int)(1+5*Rand()):0;
		t->arm_lift=Rand()<0.3?0.1*(int)(1+6*Rand()):0;
		t->arm_waves=0.5*(int)(1+5*Rand());
		sprintf(buff,"noise(%s,%g,3,0.5,0.5,2)",Rand()<0.6?"GRADIENT":"SIMPLEX",0.5*(int)(3*Rand())-0.5);
		setSkyFunction("arms.expr",buff);
		// stretch along the arms: mostly near the default 0.1 (high values
		// smear the dust and nurseries into streaks)
		t->arm_stretch=0.05*(int)(1+4*Rand());  // 0.05..0.2
		t->gap_stretch=0.05*(int)(4*Rand());    // 0..0.15
		// light falling off from the center (spiral presets: 0.9, too flat)
		t->gradient=1.0+0.25*(int)(7*Rand());   // 1..2.5
		// star light between the arms: from dark gaps to a nearly even disk
		t->gap_density=0.1*(int)(4+12*Rand());  // 0.4..1.5
		t->compression=clamp(t->compression+0.2*(Rand()-0.5),0.3,0.9);
		t->center_bias=clamp(0.3+0.6*Rand(),0,2);
	}
}

//-------------------------------------------------------------
// galaxy templates: Generate opens a saved galaxy of the type chosen from
// Objects/Galaxy (*.spx, by galaxy.type; the spiral kinds without any: the
// spirals) and varies it (Galaxy::randomizeVariant()), as the plants do
// - the hand tuned spirals there (Spiral#.spx) each a copy of a NASA photo
// - fallback_spiral: the built-in template for when there are none (an
//   empty or missing folder), the Galaxy block of a save ("name=value;")
//-------------------------------------------------------------
static const char *fallback_spiral=
// Spiral1: tightly wound, white arms, faint dust lanes, many blue nurseries
R"(arms.stretch=0.04762; arms.waves=0.66672; arms.width=0.2; center.bias=0.786183;
	center.radius=0.1; color.arms=Color(0.88,0.88,1); color.clusters=Color(0.99,0.98,1);
	color.core=Color(1,1,1); color.disk=Color(0.5,0.25,0,0.12); color.dust=Color(1,1,1,0);
	color.nursery=Color(0.1,0,1); compression=0.527728; density=1.33332; dust.lit=0.57144;
	dust.spread=0.28572; far.density=5; far.random=4; far.size=0.5; gaps.density=2;
	gaps.stretch=0.57142; gradient=1.4; near.size=2; noise.cutoff=0.10819; nova.density=0.0635;
	nova.size=5; sky.band=3.61904; sky.stars=20; twist.radius=3; twist.rotation=1.39626;
	variability=4; young.inner=0.02;
	dust.expr=noise(SIMPLEX|NABS|NLOD,1,3.25,1,0.685,2.2,1,2,0,-0.5,1e-06);
	milkyway.expr=noise(VORONOI|NABS,2,5,0.5,0.5,2,0.955,2,0,-1.19,1e-06);
	nursery.expr=noise(GRADIENT|NABS|NLOD|NNORM,0,4,1,0.5,2.2,1,4,0,0,1e-06);
	arms.expr=noise(SIMPLEX|NABS,0,5,1,0.26,2,1,2,0,0,1e-06);)";

// the template settings Generate varies: default (a key a template lacks),
// range, jitter (JREL: a fraction of the value, JABS: plus or minus, JLOG:
// times 2 to the plus or minus) - ranges span the templates
enum { JREL, JABS, JLOG };
struct SpiralVar { const char *name; double StarTree::*field; double def,lo,hi,jit; int mode; };
static const SpiralVar spiral_vars[]={
	{"twist.rotation", &StarTree::twist_angle,    1.7,   1.0,   3.0,  0.15, JREL},
	{"twist.radius",   &StarTree::twist_radius,   1.5,   1.3,   3.5,  0.15, JREL},
	{"center.radius",  &StarTree::center_radius,  0.3,   0.06,  0.35, 0.2,  JREL},
	{"center.bias",    &StarTree::center_bias,    0,     0,     1.2,  0.15, JABS},
	{"compression",    &StarTree::compression,    0.9,   0.45,  0.75, 0.05, JABS},
	{"gradient",       &StarTree::gradient,       1,     1.2,   4.5,  0.2,  JREL},
	{"density",        &StarTree::density_value,  1,     0.5,   1.6,  0.1,  JREL},
	{"noise.cutoff",   &StarTree::noise_cutoff,   0.05, -0.5,   0.25, 0.05, JABS},
	{"noise.amplitude",&StarTree::noise_amplitude,1,     0.5,   2.5,  0.1,  JREL},
	{"arms.ampl",      &StarTree::arm_ampl,      -1,     0.5,   2.5,  0.15, JREL}, // (-1: noise.amplitude)
	{"arms.lift",      &StarTree::arm_lift,       0,     0,     1.2,  0.15, JABS},
	{"arms.warp",      &StarTree::arm_warp,       0,    -1,     1,    0.15, JABS},
	{"arms.stretch",   &StarTree::arm_stretch,    0.1,   0,     0.8,  0.08, JABS},
	{"gaps.stretch",   &StarTree::gap_stretch,    0.1,   0,     0.7,  0.08, JABS},
	{"arms.width",     &StarTree::arm_widthc,     0.3,   0.15,  0.55, 0.15, JREL}, // (none: a typical width)
	{"arms.waves",     &StarTree::arm_waves,      1,     0.5,   2.5,  0.2,  JREL},
	{"gaps.density",   &StarTree::gap_density,    1,     0.4,   2.2,  0.2,  JREL},
	{"young.inner",    &StarTree::young_inner,    0,     0,     0.8,  0.1,  JABS},
	{"dust.lit",       &StarTree::dust_lit,       0,     0,     2.5,  0.2,  JREL},
	{"dust.spread",    &StarTree::dust_spread,    0,     0,     0.85, 0.2,  JREL},
	{"far.random",     &StarTree::bg_random,      1,     1,     5,    0.15, JREL},
	{"far.density",    &StarTree::bg_density,     1,     1,     5,    0,    JREL},
	{"nova.density",   &StarTree::nova_density,   0.01,  0.0003,0.6,  1.0,  JLOG},
	{"nova.size",      &StarTree::nova_size,      2,     0.8,   5,    0.2,  JREL},
	{"nursery.ampl",   &StarTree::hii_ampl,       1,     0.8,   1.6,  0.1,  JREL},
	{"milkyway.ampl",  &StarTree::mw_ampl,        1,     0,     3,    0.25, JREL},
	{"sky.band",       &StarTree::sky_band,       1,     1,     5,    0.1,  JREL},
	{"sky.exposure",   &StarTree::sky_exposure,   0,     0,     2.5,  0.1,  JREL},
	{"sky.stars",      &StarTree::sky_stars,      4,     4,     20,   0,    JREL},
	{"near.size",      &StarTree::fgpt1,          2.5,   2,     5,    0,    JREL},
	{"variability",    &StarTree::fg_random,      1,     1,     4,    0,    JREL},
};
static const int SPIRAL_NV=sizeof(spiral_vars)/sizeof(SpiralVar);
static const char *spiral_colors[]={"color.core","color.disk","color.arms","color.nursery","color.dust","color.clusters"};
static const char *spiral_exprs[]={"arms.expr","dust.expr","milkyway.expr","nursery.expr"};

struct GalaxyTemplate {
	double v[SPIRAL_NV];
	Color c[6];
	std::string expr[4];
};

// a template's text: "name=value;" statements
static void parseGalaxyTemplate(const char *src,GalaxyTemplate &st,const char *defexpr[4])
{
	bool has[SPIRAL_NV]={false};
	for(int i=0;i<SPIRAL_NV;i++)
		st.v[i]=spiral_vars[i].def;
	for(int i=0;i<4;i++)
		st.expr[i]=defexpr[i];
	for(int i=0;i<6;i++)
		st.c[i]=Color(1,1,1,1);
	auto trim=[](std::string s){
		size_t a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
		return a==std::string::npos?std::string():s.substr(a,b-a+1);
	};
	std::string text(src);
	size_t p=text.find('{'); // (a file: after "Galaxy(size) {")
	p=p==std::string::npos?0:p+1;
	while(p<text.size()){
		size_t e=text.find(';',p);
		if(e==std::string::npos)
			e=text.size();
		std::string stmt=text.substr(p,e-p);
		p=e+1;
		size_t eq=stmt.find('=');
		if(eq==std::string::npos)
			continue;
		std::string key=trim(stmt.substr(0,eq)),val=trim(stmt.substr(eq+1));
		for(int i=0;i<SPIRAL_NV;i++)
			if(key==spiral_vars[i].name){ st.v[i]=atof(val.c_str()); has[i]=true; }
		for(int i=0;i<6;i++)
			if(key==spiral_colors[i]){
				double r=1,g=1,b=1,a=1;
				sscanf(val.c_str(),"Color(%lf,%lf,%lf,%lf",&r,&g,&b,&a);
				st.c[i]=Color(r,g,b,a);
			}
		for(int i=0;i<4;i++)
			if(key==spiral_exprs[i])
				st.expr[i]=val;
	}
	// arm shape Ampl: none, the noise amplitude (as Galaxy::get_vars())
	for(int i=0;i<SPIRAL_NV;i++)
		if(spiral_vars[i].field==&StarTree::arm_ampl&&!has[i])
			for(int j=0;j<SPIRAL_NV;j++)
				if(spiral_vars[j].field==&StarTree::noise_amplitude)
					st.v[i]=st.v[j];
}

// a noise expression with its arguments varied: spec[i] is the jitter of
// argument i after the type (plus or minus, then a fraction of it); an
// expression of more than one noise call is left as is
static std::string jitterNoise(const std::string &src,const double spec[][2],int nspec)
{
	if(src.compare(0,6,"noise(")||src.find("noise(",6)!=std::string::npos||src.empty()||src[src.size()-1]!=')')
		return src;
	size_t c=src.find(',');
	if(c==std::string::npos)
		return src;
	std::string out=src.substr(0,c);
	const char *s=src.c_str()+c;
	int i=0;
	while(*s==','){
		char *e;
		double v=strtod(s+1,&e);
		if(e==s+1)
			return src;
		if(i<nspec){
			v+=spec[i][0]*(2*Rand()-1);
			v*=1+spec[i][1]*(2*Rand()-1);
		}
		char b[32];
		snprintf(b,sizeof(b),",%.4g",v);
		out+=b;
		s=e;
		i++;
	}
	if(*s!=')')
		return src;
	return out+")";
}

//-------------------------------------------------------------
// Galaxy::applyTemplate() set the settings of a template
//-------------------------------------------------------------
void Galaxy::applyTemplate(const GalaxyTemplate &tp)
{
	StarTree *t=(StarTree*)tree;
	StarTree::GalaxyModel &g=t->gv;
	for(int i=0;i<SPIRAL_NV;i++)
		t->*(spiral_vars[i].field)=tp.v[i];
	Color *cols[6]={&g.cbulge,&g.cdisk,&g.carm,&g.chii,&g.cdust,&g.ccluster};
	for(int i=0;i<6;i++)
		*cols[i]=tp.c[i];
	for(int i=0;i<4;i++)
		setSkyFunction(spiral_exprs[i],(char*)tp.expr[i].c_str());
}

//-------------------------------------------------------------
// Galaxy::randomizeVariant() Generate: a variant of this galaxy (a saved
// one just opened, or the built-in template)
// - blended a little toward one of the partners (the other templates of
//   the type), and every setting jittered: the shape, light, dust,
//   nurseries, colors (the arm, nursery and cluster colors sometimes from
//   a partner) and the noise expressions (arms, dust, milky way, nurseries)
// - the jitter stays within the range the spiral templates span, or this
//   galaxy's own value when it is outside that (other types)
//-------------------------------------------------------------
void Galaxy::randomizeVariant(const GalaxyTemplate *partners,int np)
{
	StarTree *t=(StarTree*)tree;
	StarTree::GalaxyModel &g=t->gv;
	Color *cols[6]={&g.cbulge,&g.cdisk,&g.carm,&g.chii,&g.cdust,&g.ccluster};
	// A: this galaxy as it is
	GalaxyTemplate A;
	for(int i=0;i<SPIRAL_NV;i++){
		A.v[i]=t->*(spiral_vars[i].field);
		if(spiral_vars[i].field==&StarTree::arm_widthc&&A.v[i]<=0)
			A.v[i]=t->arm_width_value(); // (none: the width the model uses)
	}
	for(int i=0;i<6;i++)
		A.c[i]=*cols[i];
	char buff[MAXSTR];
	for(int i=0;i<4;i++)
		A.expr[i]=getSkyFunction(spiral_exprs[i],buff)?buff:"";
	auto pick=[np](){ return (int)(np*Rand())%np; };
	const GalaxyTemplate &B=np>0?partners[pick()]:A;
	double w=np>0?0.3*Rand():0; // toward B
	cout<<"Galaxy::randomizeVariant blend "<<w<<" of "<<np<<endl;
	for(int i=0;i<SPIRAL_NV;i++){
		const SpiralVar &sv=spiral_vars[i];
		double v=A.v[i]+w*(B.v[i]-A.v[i]);
		double r=2*Rand()-1;
		switch(sv.mode){
		case JREL: v*=1+sv.jit*r; break;
		case JABS: v+=sv.jit*r; break;
		case JLOG: v*=pow(2.0,sv.jit*r); break;
		}
		t->*(sv.field)=clamp(v,std::min(sv.lo,A.v[i]),std::max(sv.hi,A.v[i]));
	}
	// colors: the alpha is the brightness
	auto jit=[](double v,double d){ return clamp(v+d*(2*Rand()-1),0,1); };
	for(int i=0;i<6;i++){
		Color a=A.c[i],b=B.c[i];
		if(np>0&&(i==2||i==3||i==5)&&Rand()<0.25) // arms, nursery, clusters
			a=b=partners[pick()].c[i];
		double rgb[3]={a.red()+w*(b.red()-a.red()),a.green()+w*(b.green()-a.green()),
			a.blue()+w*(b.blue()-a.blue())};
		double al=(a.alpha()+w*(b.alpha()-a.alpha()))*(0.85+0.3*Rand());
		*cols[i]=Color(jit(rgb[0],0.05),jit(rgb[1],0.05),jit(rgb[2],0.05),clamp(al,0,4));
	}
	// noise expressions (arguments after the type: start, orders, H, L,
	// lacunarity, amplitude, ..., offset): each from A (or now and then B)
	static const double arms_j[][2]={{0.25,0},{0.4,0},{0,0},{0,0.1}};
	static const double dust_j[][2]={{0.25,0},{0.25,0},{0,0},{0,0.08},{0,0},{0,0.05},{0,0},{0,0},{0.08,0}};
	static const double mw_j[][2]  ={{0.25,0}};
	static const double neb_j[][2] ={{0.3,0},{0.4,0}};
	const double (*specs[4])[2]={arms_j,dust_j,mw_j,neb_j};
	const int nspec[4]={4,9,1,2};
	for(int i=0;i<4;i++){
		const std::string &src=Rand()<w?B.expr[i]:A.expr[i];
		if(src.empty())
			continue;
		std::string e=jitterNoise(src,specs[i],nspec[i]);
		setSkyFunction(spiral_exprs[i],(char*)e.c_str());
	}
}

// the saved galaxies (Objects/Galaxy/*.spx): path, text, type (galaxy.type;
// none: a spiral)
struct GalaxyFile { std::string path,text; int type; };
static void galaxyFiles(std::vector<GalaxyFile> &out)
{
	char dir[MAXSTR];
	TheScene->model->getObjectDirectory(TN_GALAXY,dir);
	if(!dir[0])
		return;
	LinkedList<ModelSym*> list;
	File.getFileNameList(dir,"*.spx",list);
	list.ss();
	ModelSym *is;
	while((is=list++)){
		FILE *fp=fopen(is->dir(),"rb");
		if(!fp)
			continue;
		GalaxyFile f;
		f.path=is->dir();
		char b[4096];
		size_t n;
		while((n=fread(b,1,sizeof(b),fp))>0)
			f.text.append(b,n);
		fclose(fp);
		if(f.text.find("Galaxy(")==std::string::npos)
			continue;
		size_t p=f.text.find("galaxy.type=");
		f.type=p==std::string::npos?StarTree::GV_SPIRAL:atoi(f.text.c_str()+p+12);
		out.push_back(f);
	}
	list.free();
}
// Galaxy::placeChild() put a nebula or system just added in its place:
// the nebulae first, then the systems. A nebula goes after the last
// nebula; a system after the last system, else after the last nebula
void Galaxy::placeChild(NodeIF *n)
{
	int t=n->typeValue();
	if(t!=ID_NEBULA && t!=ID_SYSTEM)
		return;
	NodeIF *p=n->getParent();
	if(p && p!=this)  // (dropped into a sibling: take it out of that)
		p->removeChild(n);
	Object3D *o=(Object3D*)n;
	children.remove(o);
	Object3D *lastneb=0,*lastsys=0,*c;
	children.ss();
	while((c=children++)){
		if(c->typeValue()==ID_NEBULA)
			lastneb=c;
		else if(c->typeValue()==ID_SYSTEM)
			lastsys=c;
	}
	Object3D *after=(t==ID_NEBULA)?lastneb:(lastsys?lastsys:lastneb);
	o->setParent(this);
	o->set_groups(groups());
	if(after)
		children.add(after,o);
	else{
		children.ss();
		children.push(o);
	}
}

// Galaxy::getInstance() Generate from the menu: a galaxy of the type chosen
// (GN_RANDOM: any), with a random seed
// - a variant of a saved galaxy of the type (Objects/Galaxy, see above); the
//   spiral kinds without any: of a spiral (barred: with its preset's
//   winding and core, as the bar follows the core), else of the built-in
//   template; the other types without any: the preset and a color theme
NodeIF *Galaxy::getInstance(NodeIF *prev,int type)
{
	int gv;
	switch(type&GN_TYPES){
	case GN_SPIRAL:     gv=StarTree::GV_SPIRAL; break;
	case GN_BARRED:     gv=StarTree::GV_BARRED; break;
	case GN_FLOCCULENT: gv=StarTree::GV_FLOCCULENT; break;
	case GN_PECULIAR:   gv=StarTree::GV_PECULIAR; break;
	case GN_LENTICULAR: gv=StarTree::GV_LENTICULAR; break;
	case GN_ELLIPTICAL: gv=StarTree::GV_ELLIPTICAL; break;
	case GN_GLOBULAR:   gv=StarTree::GV_GLOBULAR; break;
	case GN_IRREGULAR:  gv=StarTree::GV_IRREGULAR; break;
	default:            gv=(int)(StarTree::GV_TYPES*Rand())%StarTree::GV_TYPES; break;
	}
	bool spiral=gv==StarTree::GV_SPIRAL||gv==StarTree::GV_BARRED
		||gv==StarTree::GV_FLOCCULENT||gv==StarTree::GV_PECULIAR;
	std::vector<GalaxyFile> files;
	galaxyFiles(files);
	std::vector<int> use;
	for(size_t i=0;i<files.size();i++)
		if(files[i].type==gv)
			use.push_back((int)i);
	if(use.empty()&&spiral)
		for(size_t i=0;i<files.size();i++)
			if(files[i].type==StarTree::GV_SPIRAL)
				use.push_back((int)i);
	const char *defexpr[4]={def_arms_expr,def_dust_expr,def_milkyway_expr,def_nursery_expr};
	std::vector<GalaxyTemplate> partners(use.size());
	for(size_t i=0;i<use.size();i++)
		parseGalaxyTemplate(files[use[i]].text.c_str(),partners[i],defexpr);
	Galaxy *g=0;
	int srctype=StarTree::GV_SPIRAL;
	if(use.size()){
		const GalaxyFile &f=files[use[(int)(use.size()*Rand())%use.size()]];
		NodeIF *n=TheScene->open_node(TheScene,(char*)f.path.c_str());
		if(n&&n->typeValue()==ID_GALAXY){
			g=(Galaxy*)n;
			srctype=f.type;
		}
		else if(n)
			delete n;
		cout<<"Galaxy::getInstance "<<f.path<<(g?"":" - didn't open")<<endl;
	}
	if(!g){
		g=this;
		setPreset(gv);
		if(!spiral){
			cout<<"Galaxy::getInstance: no saved galaxies of the type - using the preset"<<endl;
			setRseed(Rand());
			randomizeLook();
			return this;
		}
		cout<<"Galaxy::getInstance: no saved spirals - using the built-in template"<<endl;
		GalaxyTemplate fb;
		parseGalaxyTemplate(fallback_spiral,fb,defexpr);
		applyTemplate(fb);
	}
	StarTree *t=(StarTree*)g->tree;
	g->setRseed(Rand());
	g->randomizeVariant(partners.data(),(int)partners.size());
	if(gv==StarTree::GV_BARRED&&srctype!=StarTree::GV_BARRED){
		t->twist_angle=0.7*(0.8+0.4*Rand());   // (as setPreset())
		t->center_radius=0.3*(0.85+0.3*Rand());
	}
	// night sky (the view from a planet inside it): its own settings, not
	// the template's. The templates are tuned for the outside view (bright
	// band, few novae), which from a planet gave a washed out band and few
	// visible stars; these are close to a hand tuned Milky Way sky (dark
	// sky, a moderate band, many crisp stars), varied a little
	if(gv!=StarTree::GV_ELLIPTICAL && gv!=StarTree::GV_GLOBULAR && gv!=StarTree::GV_IRREGULAR){
		t->sky_band=0.5*(0.8+0.4*Rand());
		t->sky_exposure=0;
		t->sky_stars=20;
		t->fgpt1=3;                                        // near.size
		t->fgfar=1000*LY;                                  // near.distance: night sky stars within it
		t->nova_density=0.05*pow(10.0,0.6*(Rand()-0.5));   // ~0.025..0.1
		t->nova_size=1+0.5*Rand();
		t->fg_random=2+Rand();                             // variability
		t->bg_random=2*(0.85+0.3*Rand());                  // far.random: night sky dust
	}
	t->gv.type=gv;
	g->invalidate();
	return g;
}

NodeIF *Orbital::getInstance(){
	// the model's file lists and prototypes go by tree type (TN_*), not by
	// the object id (ID_GALAXY's low bits are TN_NEBULA's value)
	TheScene->model->setType(this);
	return TheScene->getInstance(getFlag(TN_TYPES));
}

//************************************************************
// Universe class
//************************************************************
Universe::Universe(double s) : Orbital(1.0)
{
#ifdef DEBUG_OBJS
	printf("Universe\n");
#endif
	all_exclude();
	setFlag(NODE_HIDE);
	set_far();
}

//-------------------------------------------------------------
// Universe::save() archive the object and it's children
//-------------------------------------------------------------
void Universe::save(FILE *fp)
{
	fprintf(fp,"%s%s {\n",tabs,name());
    inc_tabs();
	ObjectNode::save(fp);
    dec_tabs();
	fprintf(fp,"%s}\n",tabs);
}

//-------------------------------------------------------------
NodeIF *Universe::addChild(NodeIF *c){
   	return ObjectNode::addChild(c);
}

//-------------------------------------------------------------
NodeIF *Universe::addAfter(NodeIF *b,NodeIF *c){
	//ObjectNode::addAfter(b,c);
	return ObjectNode::addChild(c);
}

NodeIF *Universe::replaceChild(NodeIF *c,NodeIF *n){
	((Orbital*)n)->setOrbitFrom((Orbital*)c);
	((Orbital*)n)->exprs.parent=&exprs;
	moveGalaxyContents(c,n);
	if(c->hasChild(TheScene->viewobj)){
		Orbital * m=(Orbital *)c;
		m->children.remove(TheScene->viewobj);
		n->addChild(TheScene->viewobj);
	}
	Orbital *m=(Orbital*)Orbital::replaceChild(c,n);
	cout<<"Universe::replaceChild"<<endl;
	return m;
}

//-------------------------------------------------------------
// Universe::moveGalaxyContents() a galaxy replaced by a galaxy (in a
// Universe, or at the top of a scene without one: Scene::replaceObject):
// the new one gets the old one's nebulae and systems, in order (each taken
// out of the old one directly, not by its removeChild(), which moves the
// view off a system it takes out). Does nothing for other objects.
//-------------------------------------------------------------
void Universe::moveGalaxyContents(NodeIF *c,NodeIF *n){
	if(c->typeValue()==ID_GALAXY && n->typeValue()==ID_GALAXY){
		Galaxy *o=(Galaxy*)c,*g=(Galaxy*)n;
		g->tilt=o->tilt; // (its orientation: the view and the systems stay put)
		// its disk radius (0.5 x radius.outer x size): the systems stay at
		// the same place in the disk (a saved template is 10000 ly)
		{
			StarTree *ot=(StarTree*)o->tree,*nt=(StarTree*)g->tree;
			if(ot&&nt&&nt->outer_radius>0){
				nt->size=ot->size*ot->outer_radius/nt->outer_radius;
				g->size=nt->size;
				g->invalidate();
			}
		}
		LinkedList<Object3D*> keep;
		Object3D *obj;
		o->children.ss();
		while((obj=o->children++))
			if(obj->typeValue()==ID_NEBULA||obj->typeValue()==ID_SYSTEM)
				keep.add(obj);
		keep.ss();
		while((obj=keep++)){
			o->children.remove(obj);
			obj->setParent(g);
			// its variables look up through the galaxy's (the old one is
			// deleted after the replace: saving then crashed)
			((Orbital*)obj)->exprs.parent=&g->exprs;
			g->placeChild(obj);
		}
		cout<<"moveGalaxyContents: moved "<<keep.size<<" nebulae and systems"<<endl;
	}
}

//************************************************************
// DensityCloud class
//************************************************************
DensityCloud::DensityCloud(double s) : Orbital(s)
{
#ifdef DEBUG_OBJS
	printf("DensityCloud\n");
#endif
	tree=0;
	noise_expr=0;
	color_expr=0;
	set_far();
	all_exclude();
	exprs.setParent(this);

}
DensityCloud::DensityCloud(Orbital *m,double s) : Orbital(m,s)
{
#ifdef DEBUG_OBJS
	printf("DensityCloud\n");
#endif
	tree=0;
	noise_expr=0;
	color_expr=0;
	all_exclude();
	set_far();
	exprs.setParent(this);
}

DensityCloud::~DensityCloud()
{
	if(tree)
		delete tree;
	tree=0;
#ifdef DEBUG_OBJS
	printf("~DensityCloud\n");
#endif
}

void DensityCloud::setMatrix(){
	TheScene->set_matrix(0);
}
//-------------------------------------------------------------
// DensityCloud::animate() adjust rotation with time
//-------------------------------------------------------------
void DensityCloud::animate()
{
	// units are 1000 years
	const double tscale=3600*360*1000;
	if(day){
		double secs=day*tscale;
		double cycles=TheScene->ftime/secs;
		rot_angle=360*(cycles-floor(cycles));
	}
}

//-------------------------------------------------------------
// DensityCloud::cells() return cells in tree
//-------------------------------------------------------------
int DensityCloud::cells()
{
	return tree?tree->nodes:0;
}

//-------------------------------------------------------------
// DensityCloud::scale() return znear zfar
//-------------------------------------------------------------
int DensityCloud::scale(double &n, double &f)
{
    int t=tree->scale(n,f);
    setvis(t);
	return t;
}

//-------------------------------------------------------------
// DensityCloud::set_ref() move to orbital position
//-------------------------------------------------------------
void DensityCloud::set_ref()
{
	if(tilt)
		TheScene->rotate(tilt,1,0,0);	// rotate about x
	if(pitch)
		TheScene->rotate(pitch,0,0,1);	// rotate about z
}

//-------------------------------------------------------------
// DensityCloud::adapt() adapt grid
//-------------------------------------------------------------
void DensityCloud::adapt()
{
 	if(included()){
		set_ref();
		TheScene->pushMatrix();
		TheScene->set_matrix(0);
		//setMatrix();
		tree->adapt();
		TheScene->popMatrix();
	}
	Orbital::adapt();
}

//-------------------------------------------------------------
// DensityCloud::render() render
//-------------------------------------------------------------
void DensityCloud::render()
{
 	if(included()){
		set_ref();
		TheScene->pushMatrix();
		TheScene->set_matrix(0);
		//setMatrix();
		render_object();
		TheScene->popMatrix();
	}
	Orbital::render();
}

//-------------------------------------------------------------
// DensityCloud::set_surface() set voxel properties
//-------------------------------------------------------------
void DensityCloud::set_surface(TerrainData &data)
{

	Point ps=data.p.spherical();

	TheNoise.theta=ps.x;
	TheNoise.phi=ps.y;
	Theta=ps.x;
	Phi=ps.y;
	Radius=ps.z;
	CurrentScope=&exprs;

	TheNoise.offset=TheNoise.scale=0.5;

	Point pr=data.p+0.5;
	TheNoise.set(pr);
	INIT;

	S0.c=data.c;
	S0.p=Point(0,0,0);
	if(exprs.zpass()){
		noise_expr->eval();
		S0.density=S0.s;
	}
	else{
		if(color_expr){
			color_expr->eval();
			S0.density=S0.s;
			S0.c=color_list->color(tree->color_bias*S0.s);
			//cout<<S0.c.alpha()<<endl;

			//S0.c=WHITE*(1-tree->color_mix)+S0.c*(tree->color_mix);
			//c=c*(1-galaxy->color_mix)+S0.c*(galaxy->color_mix);
		}
	}
	data=S0;
}

//-------------------------------------------------------------
// DensityCloud:adapt_object() adapt_object object
//-------------------------------------------------------------
void DensityCloud::adapt_object()
{
	exprs.set_zpass();
	exprs.eval();
	tree->adapt();
}

//-------------------------------------------------------------
// DensityCloud::render_object() render object
//-------------------------------------------------------------
void DensityCloud::render_object()
{
	 exprs.set_cpass();
	 tree->render();
}

//------------------------------------------------------------
// DensityCloud::set_vars() set local variables
//-------------------------------------------------------------
void DensityCloud::set_vars()
{
    Orbital::set_vars();
    exprs.set_var("origin",origin/LY,origin.length()>0);

	DensityTree *tree_defs=defaults();
	DensityTree *tree_mgr=tree;

	TSET("density",density_value);
	TSET("scatter",dispersion);
	TSET("diffusion",diffusion);
	TSET("radius",outer_radius);
	TSET("radius.outer",outer_radius);
	TSET("radius.inner",inner_radius);
	TSET("gradient",gradient);
	TSET("compression",compression);
	TSET("twist.rotation",twist_angle);
	TSET("twist.radius",twist_radius);
	TSET("noise.cutoff",noise_cutoff);
	TSET("noise.vertical",noise_vertical);
	TSET("noise.amplitude",noise_amplitude);
	TSET("center.radius",center_radius);
	TSET("center.bias",center_bias);
	TSET("shape.exterior",shape_exterior);
	TSET("shape.interior",shape_interior);
	TSET("shape.sharpness",shape_sharpness);
	TSET("shape.solidity",shape_solidity);
	TSET("color.mix",color_mix);
	TSET("color.bias",color_bias);
}

//-------------------------------------------------------------
// DensityCloud::get_vars() reserve interactive variables
//-------------------------------------------------------------
void DensityCloud::get_vars()
{
	Orbital::get_vars();
	if(exprs.get_local("origin",Td)){
		origin=(Td.p)*LY;
		tree->origin=origin;
	}
	DensityTree *tree_mgr=tree;
	TDGET("density",density_value);
	TDGET("scatter",dispersion);
	TDGET("diffusion",diffusion);
	TDGET("radius",outer_radius);
	TDGET("radius.outer",outer_radius);
	TDGET("radius.inner",inner_radius);
	TDGET("gradient",gradient);
	TDGET("compression",compression);
	TDGET("twist.rotation",twist_angle);
	TDGET("twist.radius",twist_radius);
	TDGET("noise.cutoff",noise_cutoff);
	TDGET("noise.vertical",noise_vertical);
	TDGET("noise.amplitude",noise_amplitude);
	TDGET("center.radius",center_radius);
	TDGET("center.bias",center_bias);
	TDGET("shape.exterior",shape_exterior);
	TDGET("shape.interior",shape_interior);
	TDGET("shape.sharpness",shape_sharpness);
	TDGET("shape.solidity",shape_solidity);
	TDGET("color.mix",color_mix);
	TDGET("color.bias",color_bias);

	char *var_name;
	TNode *val;
	TNvar *var;
	CurrentScope=&exprs;

	var=exprs.getVar((char*)"noise.expr");
	if(!var){
		var=addExprVar("noise.expr",tree->def_noise_expr);
		var->eval();
	}
	noise_expr=var->right;

	var=exprs.getVar((char*)"color.expr");
	if(!var){
		var=addExprVar("color.expr",tree->def_color_expr);
		var->eval();
	}
	if(var){
 		var->eval();
		color_expr=var->right;
	}

	var=exprs.getVar((char*)"color.list");
	if(!var){
        val=(TNode*)TheScene->parse_node((char*)tree->def_color_list);
		MALLOC(15,char,var_name);
		strcpy(var_name,"color.list");
		var=(TNvar*)exprs.add_expr(var_name,val);
		var->eval();
	}
	if(var){
 		var->init();
		color_list=(TNclist*)var->right;
	}
}

//------------------------------------------------------------
// DensityCloud::setDefaultNoise() set default noise
//-------------------------------------------------------------
void DensityCloud::setDefaultNoise()
{
	setNoiseFunction((char*)tree->def_noise_expr);
}

//------------------------------------------------------------
// DensityCloud::getNoiseFunction() return noise function
//-------------------------------------------------------------
int DensityCloud::getNoiseFunction(char *buff)
{
	TNvar *var=exprs.getVar((char*)"noise.expr");
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;

	buff[0]=0;
	expr->valueString(buff);
	return 1;
}

//------------------------------------------------------------
// DensityCloud::setNoiseFunction() set noise function
//-------------------------------------------------------------
void DensityCloud::setNoiseFunction(char *expr)
{
	TNvar *var=exprs.getVar((char*)"noise.expr");
	var->setExpr(expr);
}

//------------------------------------------------------------
// DensityCloud::applyNoiseFunction() set & apply noise function
//-------------------------------------------------------------
void DensityCloud::applyNoiseFunction()
{
	TNvar *var=exprs.getVar((char*)"noise.expr");
	var->applyExpr();
	noise_expr=var->right;
}

//------------------------------------------------------------
// DensityCloud::getColorFunction() return color function
//-------------------------------------------------------------
int DensityCloud::getColorFunction(char *buff)
{
	TNvar *var=exprs.getVar((char*)"color.expr");
	if(!var)
		return 0;
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;

	buff[0]=0;
	expr->valueString(buff);
	return 1;
}

//------------------------------------------------------------
// DensityCloud::setColorFunction() set noise function
//-------------------------------------------------------------
void DensityCloud::setColorFunction(char *expr)
{
	TNvar *var=exprs.getVar((char*)"color.expr");
	if(var)
		var->setExpr(expr);
}

//------------------------------------------------------------
// DensityCloud::applyColorFunction() set & apply color function
//-------------------------------------------------------------
void DensityCloud::applyColorFunction()
{
	TNvar *var=exprs.getVar((char*)"color.expr");
	if(var){
		var->applyExpr();
		color_expr=var->right;
	}
}

//------------------------------------------------------------
// DensityCloud::setColor() set color on array
//-------------------------------------------------------------
void DensityCloud::setColor(int i,Color c)
{
	color_list->set_color(i,c);
}

//------------------------------------------------------------
// DensityCloud::getColor() get color from array
//-------------------------------------------------------------
Color DensityCloud::getColor(int i)
{
	return color_list->get_color(i);
}


//-------------------------------------------------------------
// DensityCloud::save() archive the object and it's children
//-------------------------------------------------------------
void DensityCloud::save(FILE *fp)
{
	fprintf(fp,"%s%s",tabs,name());
	if(tree){
		fprintf(fp,"(%g) {\n",tree->size/tree->units);
    	inc_tabs();
		set_vars();
		exprs.save(fp);
		ObjectNode::save(fp);
    	dec_tabs();
		fprintf(fp,"%s}\n",tabs);
	}
}

// noise nodes of an expression compiled into a shader (galaxy dust and
// light, nebula gas and dust)
static Array<TNnoise*> sky_noise_nodes;
static void collect_sky_noise(TNode *n){
	if(n->typeValue()==ID_NOISE)
		sky_noise_nodes.add((TNnoise*)n);
}

//************************************************************
// Nebula class: an emission nebula in a galaxy
// - a volumetric model drawn by a ray march (Shaders/nebula.frag), from
//   any distance, outside or inside it
// - size: radius in light years; origin: position in the galaxy
//************************************************************
const char *Nebula::def_gas_expr="noise(GRADIENT,1,7,0.5,0.5,2)";
const char *Nebula::def_dust_expr="noise(GRADIENT|NABS,1.5,6,0.5,0.5,2)";
const char *Nebula::def_warp_expr="noise(GRADIENT,0,2,0.5,0.5,2)";

Nebula::Nebula(double s) : Orbital(s*LY)
{
	neb_defaults();
}

Nebula::Nebula(Orbital *m,double s) : Orbital(m,s*LY)
{
	neb_defaults();
}

Nebula::~Nebula()
{
}

void Nebula::neb_defaults()
{
	gas=1;
	dust=1;
	turbulence=0.4;
	star_scatter=1;
	star_size=1;
	saturation=1;
	nlod[0]=nlod[1]=nlod[2]=false;
	for(int i=0;i<27*NB_LODS;i++)
		cdf[i]=(float)((i%9)/8.0);
	freq=2;
	flatten=0.8;
	cavity=0.22;
	nstars=4;
	star_bright=1;
	exposure=1;
	shell=0;
	shell_rings=1;
	shell_sharp=0.5;
	pillars=0;
	pillar_size=0.5;
	asymmetry=0;
	gas_expr=dust_expr=warp_expr=0;
	gas_ok=dust_ok=warp_ok=ranges_valid=false;
	grange[0]=drange[0]=wrange[0]=0;
	grange[1]=drange[1]=wrange[1]=1;
	cgas=Color(1.0,0.25,0.35,1);
	ccore=Color(0.75,1.0,0.8,1);
	creflect=Color(0.45,0.6,1.0,1);
}

//-------------------------------------------------------------
// Nebula::set_ref() move to the position in the galaxy
//-------------------------------------------------------------
void Nebula::set_ref()
{
	if(TheScene->far_pass()){
		TheScene->translate(origin.x,origin.y,origin.z);
		if(tilt)
			TheScene->rotate(tilt,1,0,0);	// rotate about x
		if(pitch)
			TheScene->rotate(pitch,0,0,1);	// rotate about z
	}
}

void Nebula::locate()
{
	set_ref();
	TheScene->pushMatrix();
	setMatrix();
	set_point();
	TheScene->popMatrix();
	visit(&Object3D::locate);
}

void Nebula::adapt()
{
	set_ref();
	Orbital::adapt();
}

//-------------------------------------------------------------
// Nebula::render() drawn by the galaxy after its own image, in the far
// pass (Galaxy::render() calls render_object())
//-------------------------------------------------------------
void Nebula::render()
{
}

int Nebula::selection_pass()
{
	clr_selected();
	return 0;
}

int Nebula::adapt_pass()
{
	if(TheScene->far_pass())
		set_selected();
	else
		clr_selected();
	return selected();
}

int Nebula::render_pass()
{
	return adapt_pass();
}

//-------------------------------------------------------------
// Nebula::init_view() view from outside, 3 radii from the center
//-------------------------------------------------------------
void Nebula::init_view()
{
	TheScene->gndlvl=0;
	TheScene->minr=0.0;
	TheScene->maxr=100*size;
	TheScene->spoint=Point(0,0,0);
	TheScene->hstride=1;
	TheScene->zoom=1;
	if(TheScene->changed_view()){
		if(!TheScene->changed_position()){
			TheScene->gstride=TheScene->vstride=0.05*size;
			TheScene->radius=TheScene->height=2*size;
			TheScene->phi=0;
			TheScene->theta=0;
		}
		TheScene->view_tilt=0;
		TheScene->view_angle=0;
		TheScene->view_skew=0.0;
		TheScene->heading=90;
		TheScene->pitch=-90;
	}
}

//-------------------------------------------------------------
// Nebula::setProgram() nebula program and its uniforms
//-------------------------------------------------------------
bool Nebula::setProgram()
{
	char frag_shader[128]="nebula.frag";
	char vert_shader[128]="nebula.vert";
	// gas and dust noise expressions (NB_GAS, NB_DUST), as the dust of the
	// galaxy (Galaxy::setVolumeProgram())
	static char bad_expr[2*MAXSTR]="";  // expressions that didn't compile
	char defs[2*MAXSTR+256]="";
	char gexpr[MAXSTR]="", dexpr[MAXSTR]="", wexpr[MAXSTR]="";
	noise_ranges();
	sky_noise_nodes.reset();
	bool use_gas=gas_expr && gas_ok;
	if(use_gas)
		gas_expr->visit(collect_sky_noise);
	int ng=sky_noise_nodes.size;
	use_gas=ng>0;
	bool use_dust=dust_expr && dust_ok;
	if(use_dust)
		dust_expr->visit(collect_sky_noise);
	int nd=sky_noise_nodes.size;
	use_dust=nd>ng;
	bool use_warp=warp_expr && warp_ok;
	if(use_warp)
		warp_expr->visit(collect_sky_noise);
	int nn=sky_noise_nodes.size;
	use_warp=nn>nd;
	for(int i=0;i<nn;i++)
		sky_noise_nodes[i]->id=i;
	CurrentScope=&exprs;
	CurrentScope->set_shader(1);
	if(use_gas)
		gas_expr->valueString(gexpr);
	if(use_dust)
		dust_expr->valueString(dexpr);
	if(use_warp)
		warp_expr->valueString(wexpr);
	CurrentScope->set_shader(0);
	if(nn>0)
		sprintf(defs,"#define NVALS %d\n",nn);
	if(use_gas)
		sprintf(defs+strlen(defs),"#define NB_GAS %s\n",gexpr);
	if(use_dust)
		sprintf(defs+strlen(defs),"#define NB_DUST %s\n",dexpr);
	if(use_warp)
		sprintf(defs+strlen(defs),"#define NB_WARP %s\n",wexpr);
	if(nn>0 && strcmp(defs,bad_expr)==0){ // the built in noise instead
		defs[0]=0;
		sky_noise_nodes.reset();
		nn=0;
	}
	GLSLMgr::setDefString(defs);
	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program && nn>0){
		cout << "nebula: noise expression not usable in the shader: "<<gexpr<<" "<<dexpr<<" "<<wexpr<< endl;
		strcpy(bad_expr,defs);
		return setProgram();
	}
	if(!program){
		cout << "Error building nebula program "<< endl;
		return false;
	}
	GLSLVarMgr vars;
	double seed=fmod(rseed*23.71+1.3,89.0);
	int ns=(int)clamp(nstars,0,8);
	vars.newFloatVar("nb_iR",(float)(1.0/size));
	vars.newFloatVec("nb_shape",(float)gas,(float)(9*dust),(float)turbulence,(float)freq);
	vars.newFloatVec("nb_view",(float)(1.5*exposure),0.75f,90.0f,(float)seed);
	vars.newFloatVec("nb_light",(float)cavity,(float)star_bright,(float)ns,0.0f);
	// envelope axes (the longest 1): flat or a column
	double fl=clamp(flatten,0.2,4);
	double ax=fl>1?1/fl:1, ay=fl>1?1:fl;
	double asym=clamp(asymmetry,0,1);
	vars.newFloatVec("nb_axes",(float)ax,(float)ay,(float)ax,(float)asym);
	int npil=(int)clamp(pillars+0.5,0,5);
	double hpix=TheScene->window_height>0?TheScene->window_height:500;
	vars.newFloatVec("nb_shape2",(float)clamp(shell,0,1),(float)(RPD*TheScene->fov/hpix),(float)clamp(pillar_size,0,1),(float)npil);
	vars.newFloatVec("nb_nlod",nlod[0]?1.0f:0.0f,nlod[1]?1.0f:0.0f,nlod[2]?1.0f:0.0f);
	vars.newFloatVec("nb_view2",(float)clamp(star_size,0,5),(float)clamp(saturation,0,3),(float)clamp(shell_rings,1,4),(float)clamp(shell_sharp,0,1));
	Color *cols[3]={&cgas,&ccore,&creflect};
	const char *cn[3]={"nb_cgas","nb_ccore","nb_crefl"};
	for(int i=0;i<3;i++){
		double a=clamp(cols[i]->alpha(),0,4);
		vars.newFloatVec(cn[i],(float)(a*cols[i]->red()),(float)(a*cols[i]->green()),(float)(a*cols[i]->blue()));
	}
	vars.setProgram(program);
	vars.loadVars();
	if(nn>0){ // uniforms of the noise functions
		CurrentScope=&exprs;
		int pm=exprs.passmode();
		exprs.set_passmode(2);
		double nseed=TheNoise.rseed;
		TheNoise.rseed=0;  // as exprValue()
		for(int i=0;i<sky_noise_nodes.size;i++)
			sky_noise_nodes[i]->setProgram();
		TheNoise.rseed=nseed;
		exprs.set_passmode(pm);
	}
	GLSLMgr::pass=0;
	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	else
		GLSLMgr::setFBORenderPass();
	GLSLMgr::loadVars();
	GLSLMgr::setProgram();
	// the stars inside: the brightest near the center, the others around
	// it (fixed by the random seed)
	float st[32];
	unsigned int h=(unsigned int)(seed*7919.0)+12345u;
	for(int i=0;i<8;i++){
		double v[4];
		for(int k=0;k<4;k++){
			h=h*1664525u+1013904223u;
			v[k]=((h>>8)&0xffff)/65535.0;
		}
		double r=i==0?0.08*v[0]:std::min((0.12+0.38*v[0])*std::max(star_scatter,0.0),1.3);
		double z=2*v[1]-1, a=2*PI*v[2], sq=sqrt(1-z*z);
		// (lopsided: toward the thin +x side)
		st[i*4]=(float)((r*sq*cos(a)+0.45*asym)*ax);
		st[i*4+1]=(float)(r*z*ay);
		st[i*4+2]=(float)(r*sq*sin(a)*ax);
		st[i*4+3]=(float)(i==0?1.0:0.15+0.5*v[3]);
	}
	glUniform4fvARB(glGetUniformLocationARB(program,"nb_stars[0]"),8,st);
	glUniform1fvARB(glGetUniformLocationARB(program,"nb_cdf[0]"),27*NB_LODS,cdf);
	// pillars: a few columns side by side, standing on the cavity wall of
	// the brightest star and pointing at it. Their side: the thick side
	// of a lopsided nebula, else a random one; a column: its long axis
	float pl[20];
	double m[3]={-1,0,0};
	if(asym<0.05){
		h=h*1664525u+1013904223u;
		double a=2*PI*((h>>8)&0xffff)/65535.0;
		m[0]=cos(a); m[2]=sin(a);
	}
	if(fl>1.3){ m[0]*=0.3; m[2]*=0.3; m[1]=-1; }
	for(int i=0;i<5;i++){
		double v[4];
		for(int k=0;k<4;k++){
			h=h*1664525u+1013904223u;
			v[k]=((h>>8)&0xffff)/65535.0;
		}
		double d[3]={m[0]+0.9*(v[0]-0.5),m[1]+0.9*(v[1]-0.5),m[2]+0.9*(v[2]-0.5)};
		double len=sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);
		for(int k=0;k<3;k++)
			pl[i*4+k]=(float)(d[k]/len);
		pl[i*4+3]=(float)(0.3+0.35*v[3]);
	}
	glUniform4fvARB(glGetUniformLocationARB(program,"nb_pil[0]"),5,pl);
	return true;
}

//-------------------------------------------------------------
// Nebula::render_object() draw the nebula (called with the matrix of the
// galaxy set)
//-------------------------------------------------------------
void Nebula::render_object()
{
	if(!isEnabled() || !Render.draw_shaded())
		return;
	TheScene->pushMatrix();
	TheScene->translate(origin.x,origin.y,origin.z);
	if(tilt)
		TheScene->rotate(tilt,1,0,0);
	if(pitch)
		TheScene->rotate(pitch,0,0,1);
	TheScene->set_matrix(0);
	if(setProgram()){
		double eye[3];
		StarTree::volume_quad(eye);
	}
	TheScene->popMatrix();
}

//-------------------------------------------------------------
// Nebula::exprValue() value of a noise expression at p (noise coordinates)
//-------------------------------------------------------------
double Nebula::exprValue(TNode *expr, Point &p)
{
	if(!expr)
		return 0;
	Point ps=p.spherical();
	TheNoise.theta=ps.x;
	TheNoise.phi=ps.y;
	Theta=ps.x;
	Phi=ps.y;
	Radius=ps.z;
	CurrentScope=&exprs;
	TheNoise.offset=TheNoise.scale=0.5;
	Td.p=p;
	Point pr=p+0.5;
	TheNoise.set(pr);
	INIT;
	S0.p=Point(0,0,0);
	double seed=TheNoise.rseed;
	TheNoise.rseed=0;  // fixed: the shader must match
	expr->eval();
	TheNoise.rseed=seed;
	return S0.s;
}

//-------------------------------------------------------------
// Nebula::noise_ranges() value ranges of the noise expressions
// - their 5..95% range over random points is mapped to 0..1 in the
//   shader: amplitude and offset of an expression don't matter, its
//   shape does
//-------------------------------------------------------------
void Nebula::noise_ranges()
{
	if(ranges_valid)
		return;
	ranges_valid=true;
	TNode *ex[3]={gas_expr,dust_expr,warp_expr};
	double *rg[3]={grange,drange,wrange};
	bool *ok[3]={&gas_ok,&dust_ok,&warp_ok};
	int pm=exprs.passmode();
	exprs.set_passmode(2);
	for(int n=0;n<3;n++){
		*ok[n]=false;
		rg[n][0]=0; rg[n][1]=1;
		if(!ex[n])
			continue;
		// the distribution of its values (values at equal shares: the
		// shader maps a value to its rank, Shaders/nebula.frag nb_rank())
		// - for each level of detail: the shader leaves out the orders
		//   that are too fine for the view (NLOD), which changes the
		//   distribution: fewer orders, a narrower one
		// NLOD in the expression: all its orders at any distance
		sky_noise_nodes.reset();
		ex[n]->visit(collect_sky_noise);
		nlod[n]=false;
		for(int i=0;i<sky_noise_nodes.size;i++)
			if(sky_noise_nodes[i]->type & NLOD)
				nlod[n]=true;
		sky_noise_nodes.reset();
		std::vector<double> vals;
		double lo=0,hi=1;
		for(int l=0;l<NB_LODS;l++){
			vals.clear();
			unsigned int h=777u+n*131u;
			TNnoise::lod_set=!nlod[n];
			TNnoise::lod_order=1.5*l;   // (as the shader: nb_rank())
			for(int i=0;i<800;i++){
				double v[3];
				for(int k=0;k<3;k++){
					h=h*1664525u+1013904223u;
					v[k]=((h>>8)&0xffff)/65535.0;
				}
				Point p(3*v[0],3*v[1],3*v[2]);
				vals.push_back(exprValue(ex[n],p));
			}
			TNnoise::lod_set=false;
			std::sort(vals.begin(),vals.end());
			for(int k=0;k<9;k++)
				cdf[(n*NB_LODS+l)*9+k]=(float)vals[(size_t)(k*(vals.size()-1)/8)];
			lo=vals[vals.size()/20]; hi=vals[vals.size()-1-vals.size()/20];
		}
		if(hi-lo>1e-6){
			rg[n][0]=lo;
			rg[n][1]=1.0/(hi-lo);
			*ok[n]=true;
		}
	}
	exprs.set_passmode(pm);
}

int Nebula::getNoiseExpr(const char *name, char *buff)
{
	buff[0]=0;
	TNvar *var=exprs.getVar((char*)name);
	if(!var)
		return 0;
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;
	expr->valueString(buff);
	return 1;
}

void Nebula::setNoiseExpr(const char *name, char *expr)
{
	TNvar *var=exprs.getVar((char*)name);
	if(!var)
		var=addExprVar(name,expr);
	else{
		var->setExpr(expr);
		var->applyExpr();
	}
	if(var){
		var->eval();
		if(!strcmp(name,"gas.expr"))
			gas_expr=var->right;
		else if(!strcmp(name,"warp.expr"))
			warp_expr=var->right;
		else
			dust_expr=var->right;
	}
	ranges_valid=false;
}

//-------------------------------------------------------------
// Nebula::randomize_type() settings of a kind of nebula, with random
// variations (the Add menu: a different nebula each time)
//  0 emission nebula (pink gas, bright core: Orion, Lagoon)
//  1 star forming region with dust pillars (gold and blue: Eagle, Carina)
//  2 reflection nebula (blue wisps around stars: Pleiades)
//  3 shell (bubble or supernova remnant: thin filaments around a cavity)
//  4 dark clouds in front of a faint red glow
//-------------------------------------------------------------
void Nebula::randomize_type(int kind)
{
	neb_defaults();
	double r[20];
	for(int i=0;i<20;i++)
		r[i]=Rand();
	char gx[256],dx[256];
	double gs=1,go=7,ds=1.5,dord=6;  // noise start, orders
	double ga=0.5;                   // gas noise: attenuation of the orders
	const char *gopt="GRADIENT", *dopt="GRADIENT|NABS";
	flatten=0.6+0.4*r[0];
	switch(kind){
	default:
	case 0:
		gas=0.9+0.4*r[1]; dust=0.6+0.8*r[2]; turbulence=0.3+0.4*r[3]; freq=1.6+1.2*r[4];
		cavity=0.15+0.15*r[5]; nstars=3+(int)(4*r[6]); star_bright=0.8+0.6*r[7];
		pillars=r[11]<0.5?0:1+(int)(2*r[11]);
		asymmetry=0.7*r[10];
		cgas=Color(1.0,0.2+0.15*r[8],0.3+0.2*r[9],1);
		ccore=Color(0.7+0.2*r[10],1.0,0.8,1);
		creflect=Color(0.45,0.6,1.0,1);
		break;
	case 1:
		gas=1.0+0.4*r[1]; dust=1.8+1.4*r[2]; turbulence=0.15+0.3*r[3]; freq=2.2+1.4*r[4];
		cavity=0.32+0.2*r[5]; nstars=4+(int)(4*r[6]); star_bright=1.2+0.8*r[7];
		pillars=2+(int)(3*r[11]); pillar_size=0.4+0.4*r[9];
		asymmetry=0.3+0.6*r[10];
		if(r[8]<0.4)
			flatten=1.4+1.2*r[0]; // a column
		cgas=Color(1.0,0.55+0.15*r[8],0.2+0.15*r[9],1);
		ccore=Color(0.45,0.8+0.15*r[10],1.0,1);
		creflect=Color(0.5,0.7,1.0,1);
		exposure=1.2;
		ds=1; dord=7;
		break;
	case 2:
		gas=0.8+0.4*r[1]; dust=0.3+0.5*r[2]; turbulence=0.5+0.5*r[3]; freq=2.0+1.5*r[4];
		cavity=0.08+0.1*r[5]; nstars=4+(int)(4*r[6]); star_bright=2.0+1.5*r[7];
		cgas=Color(0.3+0.1*r[8],0.5+0.1*r[9],1.0,1);
		ccore=Color(0.8,0.9,1.0,1);
		creflect=Color(0.4,0.6,1.0,1);
		exposure=1.3;
		gopt="GRADIENT|NABS"; gs=1.5;
		break;
	case 3:
		// a ring or planetary nebula (Ring, Helix, Cat's Eye, Hourglass):
		// the star threw its gas out along one axis, which left a belt of
		// shells around its waist: rings seen down the axis, clear in the
		// middle. A wide range: sharp to soft, thin to dense, short to
		// tall (bipolar), in several color schemes
		{
			shell=0.6+0.4*r[11];
			shell_rings=1+(int)(3.99*r[10]);
			shell_sharp=0.3+0.7*r[9];
			gas=1.5+1.5*r[1]; dust=0.1+0.5*r[2]*r[2]; turbulence=0.35*r[3]*r[3]; freq=2.5+2.0*r[4];
			cavity=0.4+0.35*r[5]; nstars=1; star_bright=1.8+1.4*r[7];
			// most short (a ring); some tall: lobes along the axis
			flatten=r[0]<0.65?0.4+0.4*r[12]:0.9+0.8*r[12];
			asymmetry=r[13]<0.6?0:0.35*r[14];
			static const double pal[7][9]={
				// gas            core           inner edge
				{1.0,0.5,0.25,   0.0,1.0,1.0,   1.0,0.95,0.85}, // Ring: orange, cyan
				{1.0,0.25,0.2,   0.2,0.7,1.0,   0.9,1.0,0.9},   // Helix: red, blue
				{0.2,0.9,0.6,    1.0,0.4,0.5,   1.0,1.0,0.8},   // Cat's Eye: green, rose
				{0.3,0.5,1.0,    1.0,0.5,0.8,   0.9,0.95,1.0},  // blue, pink
				{1.0,0.75,0.3,   0.4,0.6,1.0,   1.0,1.0,1.0},   // gold, blue
				{0.8,0.3,1.0,    0.3,1.0,0.8,   1.0,0.9,1.0},   // violet, green
				{1.0,0.35,0.55,  1.0,0.9,0.5,   0.85,0.95,1.0}  // rose, yellow
			};
			const double *c=pal[(int)(6.99*r[8])];
			double v=0.12; // (a little off the scheme)
			cgas=Color(clamp(c[0]+v*(r[15]-0.5),0,1),clamp(c[1]+v*(r[16]-0.5),0,1),clamp(c[2]+v*(r[17]-0.5),0,1),1);
			ccore=Color(clamp(c[3]+v*(r[17]-0.5),0,1),clamp(c[4]+v*(r[15]-0.5),0,1),clamp(c[5]+v*(r[16]-0.5),0,1),1);
			creflect=Color(c[6],c[7],c[8],1);
			// (soft shells hold more gas: brighter; thin gas: fainter)
			exposure=(0.3+0.2*r[6])*(0.7+0.3*shell_sharp)*pow(3.0/gas,0.6);
			saturation=1.5+1.3*r[18];
			gopt=r[19]<0.7?"GRADIENT|NABS":"GRADIENT";
			gs=1+1.5*r[14]; go=3+(int)(4.99*r[15]); ga=0.25+0.3*r[16];
		}
		break;
	case 4:
		gas=0.6+0.3*r[1]; dust=2.5+1.5*r[2]; turbulence=0.3+0.4*r[3]; freq=1.8+1.2*r[4];
		cavity=0.2+0.15*r[5]; nstars=1+(int)(3*r[6]); star_bright=0.8+0.6*r[7];
		pillars=1+(int)(3*r[11]); pillar_size=0.5+0.4*r[9];
		asymmetry=0.6*r[10];
		cgas=Color(0.9,0.15+0.1*r[8],0.15+0.1*r[9],1);
		ccore=Color(1.0,0.75,0.6,1);
		creflect=Color(0.5,0.6,1.0,1);
		exposure=1.5;
		ds=0.5; dord=7;
		break;
	}
	sprintf(gx,"noise(%s,%g,%g,0.5,%g,2)",gopt,gs,go,ga);
	sprintf(dx,"noise(%s,%g,%g,0.5,0.5,2)",dopt,ds,dord);
	setNoiseExpr("gas.expr",gx);
	setNoiseExpr("dust.expr",dx);
	setNoiseExpr("warp.expr",(char*)def_warp_expr);
	star_scatter=0.7+0.8*r[10];
}

//-------------------------------------------------------------
// Nebula::set_vars() / get_vars() saved settings
//-------------------------------------------------------------
void Nebula::set_vars()
{
	Orbital::set_vars();
	Nebula d(1.0);
	exprs.set_var("origin",origin/LY,origin.length()>0);
	VSET("gas",gas,d.gas);
	VSET("dust",dust,d.dust);
	VSET("turbulence",turbulence,d.turbulence);
	VSET("detail",freq,d.freq);
	VSET("flatten",flatten,d.flatten);
	VSET("cavity",cavity,d.cavity);
	VSET("stars",(double)nstars,(double)d.nstars);
	VSET("stars.brightness",star_bright,d.star_bright);
	VSET("exposure",exposure,d.exposure);
	VSET("shell",shell,d.shell);
	VSET("shell.rings",shell_rings,d.shell_rings);
	VSET("shell.sharpness",shell_sharp,d.shell_sharp);
	VSET("pillars",pillars,d.pillars);
	VSET("pillars.size",pillar_size,d.pillar_size);
	VSET("stars.scatter",star_scatter,d.star_scatter);
	VSET("stars.size",star_size,d.star_size);
	VSET("saturation",saturation,d.saturation);
	VSET("asymmetry",asymmetry,d.asymmetry);
	CSET("color.gas",cgas,d.cgas);
	CSET("color.core",ccore,d.ccore);
	CSET("color.reflection",creflect,d.creflect);
}

void Nebula::get_vars()
{
	Orbital::get_vars();
	if(exprs.get_local("origin",Td))
		origin=(Td.p)*LY;
	Nebula d(1.0);
	VGET("gas",gas,d.gas);
	VGET("dust",dust,d.dust);
	VGET("turbulence",turbulence,d.turbulence);
	VGET("detail",freq,d.freq);
	VGET("flatten",flatten,d.flatten);
	VGET("cavity",cavity,d.cavity);
	double ns;
	VGET("stars",ns,(double)d.nstars);
	nstars=(int)(ns+0.5);
	VGET("stars.brightness",star_bright,d.star_bright);
	VGET("exposure",exposure,d.exposure);
	CGET("color.gas",cgas,d.cgas);
	CGET("color.core",ccore,d.ccore);
	CGET("color.reflection",creflect,d.creflect);
	VGET("shell",shell,d.shell);
	VGET("shell.rings",shell_rings,d.shell_rings);
	VGET("shell.sharpness",shell_sharp,d.shell_sharp);
	VGET("pillars",pillars,d.pillars);
	VGET("pillars.size",pillar_size,d.pillar_size);
	VGET("stars.scatter",star_scatter,d.star_scatter);
	VGET("stars.size",star_size,d.star_size);
	VGET("saturation",saturation,d.saturation);
	VGET("asymmetry",asymmetry,d.asymmetry);
	// noise expressions
	CurrentScope=&exprs;
	TNvar *var=exprs.getVar((char*)"gas.expr");
	if(!var){
		var=addExprVar("gas.expr",def_gas_expr);
		if(var)
			var->eval();
	}
	gas_expr=var?var->right:0;
	var=exprs.getVar((char*)"dust.expr");
	if(!var){
		var=addExprVar("dust.expr",def_dust_expr);
		if(var)
			var->eval();
	}
	dust_expr=var?var->right:0;
	var=exprs.getVar((char*)"warp.expr");
	if(!var){
		var=addExprVar("warp.expr",def_warp_expr);
		if(var)
			var->eval();
	}
	warp_expr=var?var->right:0;
	ranges_valid=false;
}

//-------------------------------------------------------------
// Nebula::getInstance() a new nebula made from the Add menu: this one,
// with a random seed (a different shape each time)
//-------------------------------------------------------------
NodeIF *Nebula::getInstance()
{
	setRseed(Rand());
	randomize_type((int)(5*Rand())%5);
	return this;
}

// Generate from the menu: the kind chosen (GN_RANDOM: any)
NodeIF *Nebula::getInstance(NodeIF *prev,int type)
{
	int kind;
	switch(type&GN_TYPES){
	case GN_EMISSION:   kind=0; break;
	case GN_PILLARS:    kind=1; break;
	case GN_REFLECTION: kind=2; break;
	case GN_SHELL:      kind=3; break;
	case GN_DARK:       kind=4; break;
	default:            kind=(int)(5*Rand())%5; break;
	}
	setRseed(Rand());
	randomize_type(kind);
	return this;
}

void Nebula::save(FILE *fp)
{
	fprintf(fp,"%s%s",tabs,name());
	fprintf(fp,"(%g) {\n",size/LY);
	inc_tabs();
	set_vars();
	exprs.save(fp);
	ObjectNode::save(fp);
	dec_tabs();
	fprintf(fp,"%s}\n",tabs);
}

//************************************************************
// Galaxy class
//************************************************************

GLuint Galaxy::star_image[3]={0,0,0};
StarTree Galaxy::_defaults(1000);
Galaxy::Galaxy(double s) : DensityCloud(s*LY)
{
#ifdef DEBUG_OBJS
	printf("Galaxy\n");
#endif
	tree=new StarTree(s);
	tree->object=this;
	all_exclude();
	dust_expr=milkyway_expr=nursery_expr=arms_expr=0;
	milkyway_density=false;
	hii_s=0; hii_ok=false;
}
Galaxy::Galaxy(Orbital *m,double s) : DensityCloud(m,s*LY)
{
#ifdef DEBUG_OBJS
	printf("Galaxy\n");
#endif
	tree=new StarTree(s);
	tree->object=this;
	all_exclude();
	dust_expr=milkyway_expr=0;
	milkyway_density=false;
	validate();
}
Galaxy::~Galaxy()
{
#ifdef DEBUG_OBJS
	printf("~Galaxy\n");
#endif
}

//-------------------------------------------------------------
// Galaxy::get_focus() set selection focus
//-------------------------------------------------------------
Point Galaxy::get_focus(void *obj)
{
    Point p=tree->point((OctNode*)obj);
    return p;
}

//-------------------------------------------------------------
// Galaxy::set_focus() set selection focus
//-------------------------------------------------------------
void Galaxy::set_focus(Point &p)
{
	System *system=new System(0);
	system->set_system(p);

	int stars=system->stars();
	int planets=system->planets();

    // p and the eye are both galaxy-local
    TheScene->set_istring("System dist:%g ly Stars:%d Planets:%d",p.distance(tree->eyept)/LY,stars,planets);
    delete system;
}

//-------------------------------------------------------------
// Galaxy::move_focus() move selection focus
//-------------------------------------------------------------
void Galaxy::move_focus(Point &selm)
{
	//selm.print();
	TheScene->set_changed_view();
	TheScene->views_mark();

	// selm is galaxy-local; in GLOBAL view the eye sits at spoint in the
	// galaxy frame (Galaxy::set_ref() then View::model_ref() translate)
	TheScene->spoint=selm;

	TheScene->viewtype=GLOBAL;
	TheScene->viewobj=0;
	TheScene->spoint.print();
	TheScene->set_moved();
	TheScene->set_viewobj((ObjectNode*)0);
	TheScene->views_mark();
}

//-------------------------------------------------------------
// Galaxy::selection_pass() select for select pass
//-------------------------------------------------------------
int Galaxy::selection_pass()
{
    clr_selected();

    // stars are pickable from inside or outside the galaxy (the star
    // catalogs: see StarTree::select())
    if(TheScene->far_pass()){
     	if(TheScene->containsViewobj(this))
        	set_selected();
    }
    return selected();
}

//-------------------------------------------------------------
// Galaxy::adapt_pass() select for adapt pass
//-------------------------------------------------------------
int Galaxy::adapt_pass()
{
    if(TheScene->far_pass()){
     	TheScene->set_clrpass(1);
        set_selected();
    }
    else
        clr_selected();
    return selected();
}
//-------------------------------------------------------------
// Galaxy::render_pass() select for render pass
//-------------------------------------------------------------
int Galaxy::render_pass()
{
    return adapt_pass();
}

//-------------------------------------------------------------
// Galaxy::rebuild() rebuild map
//-------------------------------------------------------------
void Galaxy::rebuild()
{
	if(invalid()){
		tree->rebuild();
		((StarTree*)tree)->sky_invalidate();
		validate();
	}
	ObjectNode::rebuild();
}

//-------------------------------------------------------------
// Galaxy::set_ref() move to orbital position
//-------------------------------------------------------------
void Galaxy::set_ref()
{
  	if(TheScene->far_pass()){
		TheScene->translate(origin.x,origin.y,origin.z);
		if(tilt)
		    TheScene->rotate(tilt,1,0,0);	// rotate about x
	    if(pitch)
		    TheScene->rotate(pitch,0,0,1);	// rotate about z
 		if(orbit_angle)
			TheScene->rotate(orbit_angle,0,1,0);	// rotate about y
    }
}

//-------------------------------------------------------------
// Galaxy::select() load names for the object and it's children
//-------------------------------------------------------------
void Galaxy::select()
{
 	if(isEnabled() && TheScene->far_pass()){
		set_ref();
		set_point();
		if(included()){
			//GLSLMgr::setFBORenderPass();
			//glUseProgramObjectARB(0);
		    //set_tilt();
		    //set_rotation();
			TheScene->pushMatrix();
		    //TheScene->set_matrix(0);
			setMatrix();
			tree->select();
		    TheScene->popMatrix();
		}
	}
	Orbital::select(); // select children
}
//-------------------------------------------------------------
// Galaxy::adapt() adapt grid
//-------------------------------------------------------------
void Galaxy::adapt()
{
	// the view of the galaxy: movement changes TheScene->radius only (the
	// distance from the center: a galaxy's radius() is 0); height follows
	// it, as for the planets (Spheroid), so the HT readout tracks the moves
	// and a save restores the view (a file's view is made from height)
	if(TheScene->viewobj==this && !TheScene->cartesion()){
		TheScene->height=TheScene->radius-TheScene->gndlvl;
		TheScene->elevation=TheScene->radius;
	}
 	if(isEnabled() && TheScene->far_pass()){
		set_ref();
		set_point();
		if(included()){
		    TheScene->pushMatrix();
			//TheScene->set_matrix(0);
		    setMatrix();
			// (no cells to adapt: the volumetric model and the night sky
			// don't use the octree)
		    TheScene->popMatrix();
		}
	}
	Orbital::adapt(); // render children
}
//-------------------------------------------------------------
// Galaxy::setStarTexture() set point sprite image texture
// generate a texture image from a bitmap file
//-------------------------------------------------------------
void Galaxy::setStarTexture(int id,char *name){
	if(star_image[id]>0)
		return;

	int height,width;

	char base[256];
	char dir[256];

  	File.getBaseDirectory(base);
 	sprintf(dir,"%s/Resources/Sprites/Stars/%s",base,name);

	Image *image = images.open(name,dir);

	if (!image)
		return;
	height = image->height;
	width = image->width;
	unsigned char *pixels = (unsigned char*) malloc(height * width);
	unsigned char* rgb = (unsigned char*) image->data;
	for (int i = 0,index=0; i < height; i++) {
		for (int j = 0; j < width; j++) {
			int k=(height-i-1)*width+j;  // mirror y !
			double a = rgb[k * 3] / 255.0;
			pixels[index]=(unsigned char) (a * 255.0);
			index++;
		}
	}
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	glGenTextures(1, &star_image[id]); // Generate a unique texture ID
	glBindTexture(GL_TEXTURE_2D, star_image[id]);
	glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, -1);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, width,
			height, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels);
	delete image;
	::free(pixels);
}

//-------------------------------------------------------------
// night sky dust in the pixel shader: dust.expr's noise nodes
//-------------------------------------------------------------

//-------------------------------------------------------------
// galaxy point stars: Render tab Star Spikes (Shaders/spikes.h)
//-------------------------------------------------------------
static void set_spike_vars(GLSLVarMgr &vars)
{
	vars.newFloatVec("spike_p",(float)clamp(TheScene->spike_amount,0.0,1.0),
		(float)std::max(TheScene->spike_length,1.0),(float)TheScene->spike_rays,
		(float)(RPD*TheScene->spike_angle));
}

//-------------------------------------------------------------
// Galaxy::setProgram() set shader program
// - When rendering to FBO GL_POINT_SPRITE_COORD_ORIGIN needs to
//   be set to GL_LOWER_LEFT (otherwise rendering is done on the cpu
//   which is much slower)
// - night sky (inside view): dust.expr is compiled into galaxy.frag
//   (SKY_DUST) like a volume cloud layer's Point Z (NPZ): noise nodes
//   become Noise(id) (noise_funcs.h) with uniforms nvars[id], evaluated
//   at each march sample with orders limited by the pixel footprint
//-------------------------------------------------------------
bool Galaxy::setProgram(){
	StarTree *stars=(StarTree *)tree;

	char frag_shader[128]="galaxy.frag";
	char vert_shader[128]="galaxy.vert";
	char defs[MAXSTR+512]="";
	sky_noise_nodes.reset();
	if(stars->sky_active && stars->sky_vol && stars->sky_dtab_ok && dust_expr){
		dust_expr->visit(collect_sky_noise);
		int nn=sky_noise_nodes.size;
		if(nn>0){
			for(int i=0;i<nn;i++)
				sky_noise_nodes[i]->id=i;
			char expr[MAXSTR]="";
			CurrentScope=&exprs;
			CurrentScope->set_shader(1);
			dust_expr->valueString(expr);
			CurrentScope->set_shader(0);
			sprintf(defs+strlen(defs),"#define NVALS %d\n#define SKY_DUST %s\n#define SKY_NTAB %d\n",
				nn,expr,(int)StarTree::SKY_NTAB);
			// double precision noise point (eye + offset): float rounding
			// made blocks in dust close to the eye
			addNoiseDP();
		}
	}
	if(stars->render_fg())
		strcpy(defs+strlen(defs),"#define FGSTARS\n");
	if(stars->inside())
		strcpy(defs+strlen(defs),"#define INSIDE\n");
	if(TheScene->inside_sky())
		strcpy(defs+strlen(defs),"#define INSIDE_SKY\n");

	GLSLMgr::setDefString(defs);
	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program){
		cout << "Error building program "<< endl;
		return false;
	}
	GLSLVarMgr vars;
	vars.newIntVar("startex",0);
	set_spike_vars(vars);
	stars->set_sky_vars(vars); // milky way ray march (inside view)
	if(sky_noise_nodes.size){
		// noise uniforms (TNnoise::setProgram evaluates the node: normal scope)
		CurrentScope=&exprs;
		int pm=exprs.passmode();
		exprs.set_passmode(2);
		double seed=TheNoise.rseed;
		TheNoise.rseed=0;  // as Galaxy::skyNoise()
		for(int i=0;i<sky_noise_nodes.size;i++)
			sky_noise_nodes[i]->setProgram();
		TheNoise.rseed=seed;
		exprs.set_passmode(pm);
		stars->set_sky_dust_vars(program);
	}

	if(stars->render_fg())
		vars.newFloatVar("pointsize",stars->fgpt1);
	else
		vars.newFloatVar("pointsize",stars->bgpt1);
	vars.newFloatVar("color_mix",2.0*stars->color_mix);
	vars.setProgram(program);
	vars.loadVars();

	GLSLMgr::pass=0;
	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	else
		GLSLMgr::setFBORenderPass();

	GLSLMgr::loadVars();
	GLSLMgr::setProgram();
	return true;
}

//-------------------------------------------------------------
// Galaxy::setSampleProgram() program that samples the galaxy model for the
// night sky (StarTree::sample_model(), galaxy_sample.frag)
// - SKY_ENV: dust for a cloud amount of 1 (the night sky adds the clouds
//   of the dust expression itself)
//-------------------------------------------------------------
bool Galaxy::setSampleProgram(){
	StarTree *stars=(StarTree *)tree;
	char frag_shader[128]="galaxy_sample.frag";
	char vert_shader[128]="galaxy_sample.vert";
	// - SKY_HII: the shape of the star nurseries from nursery.expr, as in
	//   the outside view (the night sky shows the same nurseries)
	static char bad_hii[MAXSTR]="";  // expression that didn't compile
	char defs[MAXSTR+256]="#define SKY_ENV\n";
	sky_noise_nodes.reset();
	char hexpr[MAXSTR]="";
	bool use_hii=addSkyNoise(nursery_expr,hexpr,"SKY_HII")>0 && strcmp(hexpr,bad_hii)!=0;
	if(!use_hii)
		sky_noise_nodes.reset();
	// arm shape (SKY_ARMS): the same arms as the outside view
	static char bad_arms[MAXSTR]="";
	char aexpr[MAXSTR]="";
	int na=sky_noise_nodes.size;
	bool use_arms=addSkyNoise(arms_expr,aexpr,"SKY_ARMS")>0 && strcmp(aexpr,bad_arms)!=0;
	if(!use_arms)
		while(sky_noise_nodes.size>na)
			sky_noise_nodes.size--;
	if(sky_noise_nodes.size)
		sprintf(defs+strlen(defs),"#define NVALS %d\n",sky_noise_nodes.size);
	if(use_hii)
		sprintf(defs+strlen(defs),"#define SKY_HII %s\n",hexpr);
	if(use_arms)
		sprintf(defs+strlen(defs),"#define SKY_ARMS %s\n",aexpr);
	GLSLMgr::setDefString(defs);
	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program && use_arms){
		cout << "galaxy sample: Arm shape expression not usable in the shader: "<<aexpr<< endl;
		strcpy(bad_arms,aexpr);
		return setSampleProgram();
	}
	if(!program && use_hii){
		cout << "galaxy sample: Star nurseries expression not usable in the shader: "<<hexpr<< endl;
		strcpy(bad_hii,hexpr);
		return setSampleProgram();
	}
	if(!program){
		cout << "Error building galaxy sample program "<< endl;
		return false;
	}
	GLSLVarMgr vars;
	stars->gv.seed=fmod(rseed*17.31,97.0); // as setVolumeProgram()
	stars->set_volume_vars(vars);
	vars.setProgram(program);
	vars.loadVars();
	if(sky_noise_nodes.size){
		CurrentScope=&exprs;
		int pm=exprs.passmode();
		exprs.set_passmode(2);
		double seed=TheNoise.rseed;
		TheNoise.rseed=0;  // as Galaxy::skyNoise()
		for(int i=0;i<sky_noise_nodes.size;i++)
			sky_noise_nodes[i]->setProgram();
		TheNoise.rseed=seed;
		exprs.set_passmode(pm);
		if(use_hii)
			setNurseryVars(program);
	}
	GLSLMgr::loadVars();
	GLSLMgr::setProgram();
	return true;
}

//-------------------------------------------------------------
// Galaxy::setVolumeProgram() volumetric galaxy program (outside view)
//-------------------------------------------------------------
bool Galaxy::setVolumeProgram(bool stars_pass){
	StarTree *stars=(StarTree *)tree;
	char frag_shader[128]="galaxy_vol.frag";
	char vert_shader[128]="galaxy_vol.vert";
	if(stars_pass){
		strcpy(frag_shader,"galaxy_stars.frag");
		strcpy(vert_shader,"galaxy_stars.vert");
	}
	// dust clouds from dust.expr (SKY_DUST in galaxy_model.h), as for the
	// night sky (see setProgram()); no double precision noise point: the
	// dust coordinates of an outside view are small
	// - the haze of unresolved stars is scaled by milkyway.expr (SKY_HAZE,
	//   Sky tab Light) evaluated for DENSITY 1
	static char bad_haze[MAXSTR]="";  // expression that didn't compile
	char defs[2*MAXSTR+512]="";
	char dexpr[MAXSTR]="", hexpr[MAXSTR]="";
	sky_noise_nodes.reset();
	stars->ensure_dust_table();
	bool use_dust=dust_expr && stars->sky_dtab_ok;
	if(use_dust)
		dust_expr->visit(collect_sky_noise);
	int nd=sky_noise_nodes.size;
	use_dust=nd>0;
	bool use_haze=milkyway_expr!=0;
	if(use_haze)
		milkyway_expr->visit(collect_sky_noise);
	int nn=sky_noise_nodes.size;
	if(nn==nd)
		use_haze=false; // no noise in it: nothing to add to the model
	for(int i=0;i<nn;i++)
		sky_noise_nodes[i]->id=i;
	CurrentScope=&exprs;
	CurrentScope->set_shader(1);
	if(use_dust)
		dust_expr->valueString(dexpr);
	if(use_haze)
		milkyway_expr->valueString(hexpr);
	CurrentScope->set_shader(0);
	if(use_haze && strcmp(hexpr,bad_haze)==0){
		use_haze=false;
		while(sky_noise_nodes.size>nd)
			sky_noise_nodes.size--;
		nn=nd;
	}
	// star nurseries: nursery.expr (SKY_HII), noise nodes after those
	static char bad_hii[MAXSTR]="";
	char nexpr[MAXSTR]="";
	bool use_hii=addSkyNoise(nursery_expr,nexpr,"SKY_HII")>0;
	if(use_hii && strcmp(nexpr,bad_hii)==0){
		use_hii=false;
		while(sky_noise_nodes.size>nn)
			sky_noise_nodes.size--;
	}
	// arm shape: arms.expr (SKY_ARMS), noise nodes after those
	static char bad_arms[MAXSTR]="";
	char aexpr[MAXSTR]="";
	int na=sky_noise_nodes.size;
	bool use_arms=addSkyNoise(arms_expr,aexpr,"SKY_ARMS")>0;
	if(use_arms && strcmp(aexpr,bad_arms)==0){
		use_arms=false;
		while(sky_noise_nodes.size>na)
			sky_noise_nodes.size--;
	}
	nn=sky_noise_nodes.size;
	if(nn>0)
		sprintf(defs,"#define NVALS %d\n",nn);
	if(use_dust)
		sprintf(defs+strlen(defs),"#define SKY_DUST %s\n#define SKY_NTAB %d\n",dexpr,(int)StarTree::SKY_NTAB);
	if(use_haze) // (haze_light(): the light for DENSITY 1)
		sprintf(defs+strlen(defs),milkyway_density?"#define SKY_HAZE %s\n":"#define SKY_HAZE (1.0+gv_dust2.z*(%s))\n",hexpr);
	if(use_hii)
		sprintf(defs+strlen(defs),"#define SKY_HII %s\n",nexpr);
	if(use_arms)
		sprintf(defs+strlen(defs),"#define SKY_ARMS %s\n",aexpr);
	GLSLMgr::setDefString(defs);
	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program && use_arms){
		cout << "galaxy volume: Arm shape expression not usable in the shader: "<<aexpr<< endl;
		strcpy(bad_arms,aexpr);
		return setVolumeProgram(stars_pass);
	}
	if(!program && use_hii){
		cout << "galaxy volume: Star nurseries expression not usable in the shader: "<<nexpr<< endl;
		strcpy(bad_hii,nexpr);
		return setVolumeProgram(stars_pass);
	}
	if(!program && use_haze){ // (e.g. a variable the shader doesn't have)
		cout << "galaxy volume: Light expression not usable in the shader: "<<hexpr<< endl;
		strcpy(bad_haze,hexpr);
		return setVolumeProgram(stars_pass);
	}
	if(!program){
		cout << "Error building galaxy volume program "<< endl;
		return false;
	}
	GLSLVarMgr vars;
	stars->gv.seed=fmod(rseed*17.31,97.0); // variations between galaxies
	stars->set_volume_vars(vars);
	set_spike_vars(vars);
	if(stars_pass)
		stars->set_vol_stars_vars(vars);
	vars.setProgram(program);
	vars.loadVars();
	if(sky_noise_nodes.size){
		CurrentScope=&exprs;
		int pm=exprs.passmode();
		exprs.set_passmode(2);
		double seed=TheNoise.rseed;
		TheNoise.rseed=0;  // as Galaxy::skyNoise()
		for(int i=0;i<sky_noise_nodes.size;i++)
			sky_noise_nodes[i]->setProgram();
		TheNoise.rseed=seed;
		exprs.set_passmode(pm);
		if(use_dust)
			stars->set_sky_dust_vars(program);
		if(use_hii)
			setNurseryVars(program);
	}

	GLSLMgr::pass=0;
	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	else
		GLSLMgr::setFBORenderPass();
	GLSLMgr::loadVars();
	GLSLMgr::setProgram();
	return true;
}

//-------------------------------------------------------------
// Galaxy::render() render galaxy
//-------------------------------------------------------------
void Galaxy::render()
{
	if(TheScene->far_pass() && isEnabled() && included()){
		render_object(); // also highlights the selected star
		// its nebulae, over the galaxy image (the matrix is the galaxy's)
		for(int i=0;i<children.size;i++){
			Object3D *obj=children[i];
			if(obj->type()==ID_NEBULA)
				((Nebula*)obj)->render_object();
		}
	}
	else
		Orbital::render(); // render children
}
//-------------------------------------------------------------
// Galaxy::render() render galaxy
//-------------------------------------------------------------
void Galaxy::render_object()
{
	// in a planet's sky that covers it everywhere (day): not drawn, and its
	// night sky not built (march_sky/compose_sky: seconds) - see
	// Sky::star_test(). Not tested yet (the first frame there): drawn, but
	// a night sky that needs building waits for the test (next frame)
	bool insky=Sky::in_sky();
	if(insky && Sky::stars_state==Sky::STARS_HIDDEN)
		return;
	bool defer=insky && Sky::stars_state==Sky::STARS_UNKNOWN;
	set_ref();
	set_point();
	TheScene->pushMatrix();
	//TheScene->set_matrix(0);
	setMatrix();
	StarTree *stars=(StarTree *)tree;

	// inside the star disk: night sky (milky way + star catalog, see
	// StarTree::update_sky()); outside: the volumetric model
	stars->make_current();
	stars->scale();
	bool sky=Render.draw_shaded() && stars->update_sky(!defer);
	if(stars->sky_deferred){ // (built next frame if star_test() finds it shows)
		TheScene->popMatrix();
		return;
	}

	stars->set_render_fg(stars->inside());
	stars->set_render_bg(true);
	// outside the star disk: volumetric model (galaxy_vol.frag)
	bool vol=!sky && Render.draw_shaded();
	if(vol && setVolumeProgram(false)){
		stars->render_volume();
		if(setVolumeProgram(true)) // its stars
			stars->render_vol_stars();
	}
	if(Render.draw_shaded()){
		glActiveTextureARB(GL_TEXTURE0);
		glEnable(GL_TEXTURE_2D);
		glEnable(GL_POINT_SPRITE);
		glTexEnvf(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_TRUE);
		glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
		setStarTexture(0,"galaxy-sprites");
		glBindTexture(GL_TEXTURE_2D, star_image[0]);
		setProgram();
	}
	else{
		glActiveTextureARB(GL_TEXTURE1);
		glEnable(GL_TEXTURE_2D);
		glEnable(GL_POINT_SPRITE);
		glTexEnvf(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_TRUE);
		glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);
		if(stars->inside())
			setStarTexture(1,"star0");
		else
			setStarTexture(1,"star1");
		glBindTexture(GL_TEXTURE_2D, star_image[1]);
	}
	if(sky){ // milky way band then the star catalog (galaxy program)
		stars->render_band();
		stars->render_sky_stars();
		// near the switch to the outside view: its star catalog too (the
		// bright stars of the galaxy seen from outside), fading out farther
		// in where the night sky has its own stars
		// - only for views of the galaxy itself (the switch from outside):
		//   from a planet or a system the night sky's catalog has the stars
		//   (naked eye counts, Density, Exposure); these were big stars on
		//   top of it near the rim that Density and Exposure didn't change
		if(stars->sky_model && stars->sky_inw<0.98 && TheScene->viewobj==this){
			stars->vol_eye[0]=TheScene->vpoint.x;
			stars->vol_eye[1]=TheScene->vpoint.y;
			stars->vol_eye[2]=TheScene->vpoint.z;
			stars->vstars_fade=1-stars->sky_inw;
			if(setVolumeProgram(true))
				stars->render_vol_stars();
			stars->vstars_fade=1;
			setProgram(); // (back to the night sky program: selection marker)
		}
	}
	if(TheScene->focusobj==this){ // highlight selected star (tree-local)
		if(vol && stars->vol_view() && setVolumeProgram(true))
			stars->draw_vol_selpt(); // (with the program of its stars)
		else
			tree->draw_selpt();
	}
	glActiveTextureARB(GL_TEXTURE0);
	glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);
	TheScene->popMatrix();
}

//-------------------------------------------------------------
// Galaxy::init_view()     initialize
//-------------------------------------------------------------
void Galaxy::init_view()
{
	if(TheScene->focusobj==this){
		cout<<"Galaxy::init_view"<<endl;
		addNewSystem();
		return;
	}

	TheScene->gndlvl=0;
	TheScene->minr=0.0;
	TheScene->maxr=size;
	TheScene->spoint=Point(0,0,0);

	//cout <<"stride:"<< TheScene->gstride/LY << endl;
	TheScene->hstride=1;
	TheScene->zoom=1;
	//TheScene->radius=TheScene->height=0;
	if(TheScene->changed_view()){
		if(!TheScene->changed_position()){
			if(tree->inside())
				TheScene->gstride=TheScene->vstride=0.1*LY;
			else
				TheScene->gstride=TheScene->vstride=0.1*size;

			TheScene->phi=0;
			TheScene->theta=0;
		}
		TheScene->view_tilt=0;
		TheScene->view_angle=0;
		TheScene->view_skew=0.0;
		TheScene->heading=90;
		TheScene->pitch=-90;
	}
}

//-------------------------------------------------------------
// Galaxy::addNewSystem() make a new star system
//-------------------------------------------------------------
void Galaxy::addNewSystem()
{
	int ssave=lastn;
	fixed_rands=true;
	System::galaxy_origin=TheScene->selm;

	cout<<"New System"<<endl;

	System  *system=System::newInstance();

	addChild(system);
    invalidate();

	TheScene->regroup();
    TheScene->rebuild_all();
    rebuild_scene_tree();
    select_tree_node(system);

    TheScene->focusobj=system;
    system->init_view();
    lastn=ssave;
    fixed_rands=false;
}
//------------------------------------------------------------
// night sky expressions
// - dust.expr: dust cloud shape (normalized over the galaxy, so offset
//   and scale don't matter; strength: Render tab Dust). Coordinates in
//   units of 1000 ly: start order 0 gives clouds ~1000 ly across
//   noise gives broad dust clouds and lanes
// - milkyway.expr: clumpy star clouds in the milky way light (unresolved
//   starlight): light = star density x (1 + milkyway.expr), so a noise()
//   around 0 shapes it (the galaxy density is often nearly on/off). Old
//   scenes: an expression with DENSITY is the light itself (as before);
//   DENSITY*(1+X) is read as X
// - point coordinates as in noise.expr (fraction of the galaxy size)
//------------------------------------------------------------
const char *Galaxy::def_dust_expr="noise(GRADIENT,2,6,0.5,0.5,2)";
const char *Galaxy::def_milkyway_expr="noise(GRADIENT,2,5,0.5,0.5,2)";
// - nursery.expr: shape and size of the star nurseries (red nebulae with
//   white clusters) where the Star Nurseries regions are (Render tab):
//   their upper range becomes the glowing clouds. Units of 1000 ly
//   (lower start = larger clouds); only the shape matters (normalized)
const char *Galaxy::def_nursery_expr="noise(GRADIENT,2,3,0.5,0.5,2)";
// - arms.expr: irregular arms (bends, kinks), coordinates of the galaxy
//   radius (1): large scale
const char *Galaxy::def_arms_expr="noise(GRADIENT,0,3,0.5,0.5,2)";

//------------------------------------------------------------
// Galaxy::addSkyNoise() add the noise nodes of a sky expression to
// sky_noise_nodes (ids after those already there) and make its shader
// string; returns the number of nodes it added (0: none, no noise in it)
//-------------------------------------------------------------
int Galaxy::addSkyNoise(TNode *expr, char *defstr, const char *name)
{
	defstr[0]=0;
	if(!expr)
		return 0;
	int n0=sky_noise_nodes.size;
	expr->visit(collect_sky_noise);
	int n=sky_noise_nodes.size;
	if(n==n0)
		return 0;
	for(int i=n0;i<n;i++)
		sky_noise_nodes[i]->id=i;
	CurrentScope=&exprs;
	CurrentScope->set_shader(1);
	expr->valueString(defstr);
	CurrentScope->set_shader(0);
	return n-n0;
}

//------------------------------------------------------------
// Galaxy::nurseryRange() the 5..95% range of nursery.expr over the star
// disk, s: galaxy radius in its units (1000 ly)
// - for each level of detail w=0..HII_LODS-1 (log2 of the highest noise
//   frequency the shader keeps, Vertex1.w): orders are dropped at a
//   distance as in Noise() (noise_funcs.h), which changes the range (NABS:
//   each order adds a positive mean)
//-------------------------------------------------------------
void Galaxy::nurseryRange(double s)
{
	if(hii_ok && s==hii_s)
		return;
	const int N=500;
	Point pts[N];
	unsigned int h=12345;
	auto rnd=[&](){ h=h*1664525u+1013904223u; return (h>>8)/16777216.0; };
	for(int i=0;i<N;i++){
		double x=1.6*rnd()-0.8, z=1.6*rnd()-0.8, y=0.03*(rnd()-0.5);
		pts[i]=Point(x,3*y,z)*s;
	}
	int pm=exprs.passmode();
	exprs.set_passmode(2);
	bool ls=TNnoise::lod_set, lg=TNnoise::lod_gpu;
	double lsave=TNnoise::lod_order;
	TNnoise::lod_set=true;
	TNnoise::lod_gpu=true;
	std::vector<double> v;
	v.reserve(N);
	for(int l=0;l<HII_LODS;l++){
		TNnoise::lod_order=l;
		v.clear();
		for(int i=0;i<N;i++)
			v.push_back(skyNoise(nursery_expr,pts[i]));
		std::sort(v.begin(),v.end());
		double lo=v[(int)(0.05*N)], hi=v[(int)(0.95*N)];
		hii_rng[2*l]=(float)lo;
		hii_rng[2*l+1]=(float)(1.0/std::max(hi-lo,1e-6));
	}
	TNnoise::lod_set=ls;
	TNnoise::lod_gpu=lg;
	TNnoise::lod_order=lsave;
	exprs.set_passmode(pm);
	hii_s=s;
	hii_ok=true;
}

//------------------------------------------------------------
// Galaxy::setNurseryVars() nursery.expr range uniforms (SKY_HII)
//-------------------------------------------------------------
void Galaxy::setNurseryVars(GLhandleARB program)
{
	if(!nursery_expr)
		return;
	StarTree *t=(StarTree*)tree;
	double R=t->model_radius();
	nurseryRange(R/(1000.0*LY));
	glUniform1fvARB(glGetUniformLocationARB(program,"gv_hiir[0]"),2*HII_LODS,hii_rng);
}

//------------------------------------------------------------
// Galaxy::skyNoise() evaluate a night sky expression at p
//-------------------------------------------------------------
double Galaxy::skyNoise(TNode *expr, Point &p)
{
	if(!expr)
		return 0;
	Point ps=p.spherical();
	TheNoise.theta=ps.x;
	TheNoise.phi=ps.y;
	Theta=ps.x;
	Phi=ps.y;
	Radius=ps.z;
	CurrentScope=&exprs;
	TheNoise.offset=TheNoise.scale=0.5;
	Td.p=p;  // noise reads the point from Td too (stale otherwise)
	Point pr=p+0.5;
	TheNoise.set(pr);
	INIT;
	S0.p=Point(0,0,0);
	// fixed seed: the GPU dust (Galaxy::setProgram()) must match
	double seed=TheNoise.rseed;
	TheNoise.rseed=0;
	expr->eval();
	TheNoise.rseed=seed;
	return S0.s;
}

//------------------------------------------------------------
// Galaxy::getSkyFunction() night sky expression string
//-------------------------------------------------------------
int Galaxy::getSkyFunction(const char *name, char *buff)
{
	buff[0]=0;
	TNvar *var=exprs.getVar((char*)name);
	if(!var)
		return 0;
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;
	expr->valueString(buff);
	return 1;
}

//------------------------------------------------------------
// Galaxy::setSkyFunction() set & apply a night sky expression
//-------------------------------------------------------------
void Galaxy::setSkyFunction(const char *name, char *expr)
{
	TNvar *var=exprs.getVar((char*)name);
	if(!var){
		var=addExprVar(name,expr);
	}
	else{
		var->setExpr(expr);
		var->applyExpr();
	}
	if(var){
		var->eval();
		if(!strcmp(name,"dust.expr"))
			dust_expr=var->right;
		else if(!strcmp(name,"nursery.expr")){
			nursery_expr=var->right;
			hii_ok=false;
		}
		else if(!strcmp(name,"arms.expr"))
			arms_expr=var->right;
		else
			milkywayForm(var);
	}
	((StarTree*)tree)->sky_invalidate();
}

//------------------------------------------------------------
// Galaxy::milkywayForm() milkyway.expr: the old form DENSITY*(1+X) becomes
// X (light = density x (1 + X) in the code); any other expression with
// DENSITY is kept as the light itself (milkyway_density)
//-------------------------------------------------------------
void Galaxy::milkywayForm(TNvar *var)
{
	char buff[MAXSTR];
	buff[0]=0;
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;
	if(expr)
		expr->valueString(buff);
	// (no blanks: the string as written may have them)
	char s[MAXSTR];
	int n=0;
	for(char *c=buff;*c && n<MAXSTR-1;c++)
		if(*c!=' ' && *c!='\t' && *c!='\n' && *c!='\r')
			s[n++]=*c;
	s[n]=0;
	const char *pre="DENSITY*(1+";
	int lp=strlen(pre);
	if(n>lp+1 && !strncmp(s,pre,lp) && s[n-1]==')'){
		// the inside must be one balanced expression
		int depth=0;
		bool ok=true;
		for(int i=lp;i<n-1;i++){
			if(s[i]=='(') depth++;
			else if(s[i]==')' && --depth<0){ ok=false; break; }
		}
		if(ok && depth==0){
			s[n-1]=0;
			var->setExpr(s+lp);
			var->applyExpr();
			var->eval();
		}
	}
	// K*f(...): K becomes the Ampl (Structure tab), the expression f(...)
	{
		buff[0]=0;
		expr=var->getExprNode();
		if(!expr)
			expr=var->right;
		if(expr)
			expr->valueString(buff);
		n=0;
		for(char *c=buff;*c && n<MAXSTR-1;c++)
			if(*c!=' ' && *c!='\t' && *c!='\n' && *c!='\r')
				s[n++]=*c;
		s[n]=0;
		char *end=0;
		double k=strtod(s,&end);
		if(end && end>s && *end=='*' && isalpha(end[1]) && s[n-1]==')'){
			// the rest must be one call: its first '(' closes at the end
			char *f=end+1;
			char *p=strchr(f,'(');
			int depth=0;
			bool one=p!=0;
			for(char *c=p;one && *c;c++){
				if(*c=='(') depth++;
				else if(*c==')' && --depth==0 && c[1]) one=false;
			}
			if(one && strstr(f,"DENSITY")==0){
				var->setExpr(f);
				var->applyExpr();
				var->eval();
				StarTree *t=(StarTree*)tree;
				if(t)
					t->mw_ampl*=k;
			}
		}
	}
	milkyway_expr=var->right;
	buff[0]=0;
	expr=var->getExprNode();
	if(!expr)
		expr=var->right;
	if(expr)
		expr->valueString(buff);
	milkyway_density=strstr(buff,"DENSITY")!=0;
}

//------------------------------------------------------------
// Galaxy::set_vars() set local variables
//-------------------------------------------------------------
void Galaxy::set_vars()
{
	DensityCloud::set_vars();
	StarTree *tree_mgr=(StarTree*)tree;
	StarTree *tree_defs=(StarTree*)defaults();
	// DensityCloud settings a galaxy doesn't use (density noise and
	// distribution, cell shape, color expression and palette: the Nebula
	// class does): not saved; read from files that have them
	exprs.set_var("scatter",tree_mgr->dispersion,0);
	exprs.set_var("diffusion",tree_mgr->diffusion,0);
	exprs.set_var("radius.inner",tree_mgr->inner_radius,0);
	exprs.set_var("noise.vertical",tree_mgr->noise_vertical,0);
	exprs.set_var("shape.exterior",tree_mgr->shape_exterior,0);
	exprs.set_var("shape.interior",tree_mgr->shape_interior,0);
	exprs.set_var("shape.sharpness",tree_mgr->shape_sharpness,0);
	exprs.set_var("shape.solidity",tree_mgr->shape_solidity,0);
	exprs.set_var("color.mix",tree_mgr->color_mix,0);
	exprs.set_var("color.bias",tree_mgr->color_bias,0);
	static const char *dead[]={"noise.expr","color.expr","color.list","render.steps","dust.follow",0}; // (render.steps: the scene quality now; dust.follow: removed)
	for(int i=0;dead[i];i++){
		TNvar *v=exprs.getVar((char*)dead[i]);
		if(v)
			v->set_show(0);
		TerrainSym *sym=exprs.vars.inlist((char*)dead[i]); // (its symbol decides)
		if(sym)
			sym->set_show(0);
	}
	TSET("near.size",fgpt1);
	TSET("far.size",bgpt1);
	TSET("far.density",bg_density);
	TSET("far.random",bg_random);
	TSET("far.distance",fgfar);
	TSET("nova.density",nova_density);
	TSET("nova.size",nova_size);
	TSET("variability",fg_random);
	TSET("sky.exposure",sky_exposure);
	TSET("sky.stars",sky_stars);
	TSET("sky.band",sky_band);
	TSET("milkyway.ampl",mw_ampl);
	TSET("nursery.ampl",hii_ampl);
	TSET("arms.warp",arm_warp);
	TSET("arms.lift",arm_lift);
	TSET("arms.stretch",arm_stretch);
	TSET("gaps.stretch",gap_stretch);
	TSET("arms.width",arm_widthc);
	TSET("arms.waves",arm_waves);
	TSET("gaps.density",gap_density);
	TSET("young.inner",young_inner);
	TSET("dust.lit",dust_lit);
	TSET("dust.spread",dust_spread);
	TSET("arms.ampl",arm_ampl);
	// outside view model (always saved: an old file without it gets a type
	// inferred from the shape settings, see get_vars())
	exprs.set_var("galaxy.type",(double)tree_mgr->gv.type,1);
	CSET("color.core",tree_mgr->gv.cbulge,tree_defs->gv.cbulge);
	CSET("color.disk",tree_mgr->gv.cdisk,tree_defs->gv.cdisk);
	CSET("color.arms",tree_mgr->gv.carm,tree_defs->gv.carm);
	CSET("color.nursery",tree_mgr->gv.chii,tree_defs->gv.chii);
	CSET("color.dust",tree_mgr->gv.cdust,tree_defs->gv.cdust);
	exprs.set_var("color.clusters",tree_mgr->gv.ccluster,1); // (always: older files have none)
}

//------------------------------------------------------------
// Galaxy::inferType() outside view type for a file without galaxy.type
// - from the shape settings the Default Shape presets set
//-------------------------------------------------------------
static int inferType(StarTree *t)
{
	if(t->center_radius<=0)
		return t->outer_radius<=0.65?StarTree::GV_GLOBULAR:
		      (t->noise_amplitude>=0.5?StarTree::GV_IRREGULAR:StarTree::GV_ELLIPTICAL);
	if(t->center_radius>=0.6)
		return StarTree::GV_ELLIPTICAL;
	return t->twist_angle<1.0?StarTree::GV_BARRED:StarTree::GV_SPIRAL;
}

//------------------------------------------------------------
// Galaxy::get_vars() get local variables
//-------------------------------------------------------------
void Galaxy::get_vars()
{
	DensityCloud::get_vars();
	StarTree *tree_mgr=(StarTree*)tree;
	// night sky expressions
	CurrentScope=&exprs;
	TNvar *var=exprs.getVar((char*)"dust.expr");
	if(!var)
		var=addExprVar("dust.expr",def_dust_expr);
	if(var){
		var->eval();
		dust_expr=var->right;
	}
	var=exprs.getVar((char*)"milkyway.expr");
	if(!var)
		var=addExprVar("milkyway.expr",def_milkyway_expr);
	if(var){
		var->eval();
		milkywayForm(var);
	}
	var=exprs.getVar((char*)"nursery.expr");
	if(!var)
		var=addExprVar("nursery.expr",def_nursery_expr);
	if(var){
		var->eval();
		nursery_expr=var->right;
	}
	var=exprs.getVar((char*)"arms.expr");
	if(!var)
		var=addExprVar("arms.expr",def_arms_expr);
	if(var){
		var->eval();
		arms_expr=var->right;
	}
	hii_ok=false;
	TDGET("near.size",fgpt1);
	TDGET("far.size",bgpt1);
	TDGET("far.density",bg_density);
	TDGET("far.distance",fgfar);
	TDGET("far.random",bg_random);

	TDGET("nova.density",nova_density);
	TDGET("nova.size",nova_size);
	TDGET("variability",fg_random);
	TDGET("sky.exposure",sky_exposure);
	TDGET("sky.stars",sky_stars);
	if(exprs.get_local("galaxy.type",Td))
		tree_mgr->gv.type=(int)clamp(Td.s,0,StarTree::GV_TYPES-1);
	else
		tree_mgr->gv.type=inferType(tree_mgr);
	if(exprs.get_local("color.core",Td)) tree_mgr->gv.cbulge=Td.c;
	if(exprs.get_local("color.disk",Td)) tree_mgr->gv.cdisk=Td.c;
	if(exprs.get_local("color.arms",Td)) tree_mgr->gv.carm=Td.c;
	if(exprs.get_local("color.nursery",Td)) tree_mgr->gv.chii=Td.c;
	if(exprs.get_local("color.dust",Td)) tree_mgr->gv.cdust=Td.c;
	// clusters: older files have none (the arm color halfway to white)
	if(exprs.get_local("color.clusters",Td))
		tree_mgr->gv.ccluster=Td.c;
	else{
		Color a=tree_mgr->gv.carm;
		tree_mgr->gv.ccluster=Color(0.5+0.5*a.red(),0.5+0.5*a.green(),0.5+0.5*a.blue(),1);
	}
	TDGET("sky.band",sky_band);
	TDGET("milkyway.ampl",mw_ampl);
	TDGET("nursery.ampl",hii_ampl);
	TDGET("arms.warp",arm_warp);
	TDGET("arms.lift",arm_lift);
	TDGET("arms.stretch",arm_stretch);
	TDGET("gaps.stretch",gap_stretch);
	TDGET("arms.width",arm_widthc);
	TDGET("arms.waves",arm_waves);
	TDGET("gaps.density",gap_density);
	TDGET("young.inner",young_inner);
	TDGET("dust.lit",dust_lit);
	TDGET("dust.spread",dust_spread);
	// arm shape Ampl: old files the noise amplitude (it scaled the bend)
	if(exprs.get_local("arms.ampl",Td))
		tree_mgr->arm_ampl=Td.s;
	else
		tree_mgr->arm_ampl=tree_mgr->noise_amplitude;
}

//************************************************************
// System class
//************************************************************
Point System::galaxy_origin;
bool System::building_system=false;
double System::asteroid_prob=0.2;
int    System::max_asteroids=1;
System *System::TheSystem=0;

System::System(double s) : Orbital(s)
{
#ifdef DEBUG_OBJS
	printf("System\n");
#endif
	all_exclude();
	m_planets=m_stars=0;
	TheSystem=this;
}
System::System(Orbital *m,double s) : Orbital(m,s)
{
#ifdef DEBUG_OBJS
	printf("System\n");
#endif
	all_exclude();
	m_planets=m_stars=0;
	TheSystem=this;
}

//-------------------------------------------------------------
// System::select_pass() select for scene pass
//-------------------------------------------------------------
int System::select_pass()
{
    clr_selected();
    return 0;
}

//-------------------------------------------------------------
// System::scale() set znear, zfar
//-------------------------------------------------------------

int System::scale(double&n, double&f) {
    n=1e-5;
    f=size;
	//TheScene->height=TheScene->radius;
    setvis(OFFSCREEN);
	return OFFSCREEN;
}

//-------------------------------------------------------------
// System::set_ref() move to orbital position
//-------------------------------------------------------------
void System::set_ref()
{
  	if(TheScene->far_pass()){
 	    //printf("System::set_ref()\n");
        TheScene->translate(origin.x,origin.y,origin.z);
		if(tilt)
			TheScene->rotate(tilt,1,0,0);	// rotate about x
		if(pitch)
			TheScene->rotate(pitch,0,0,1);	// rotate about z
		if(orbit_angle)
			TheScene->rotate(orbit_angle,0,1,0);	// rotate about y
	}
}

//-------------------------------------------------------------
// System::locate() set point to global coordinates
//-------------------------------------------------------------
void System::locate()
 {
 	set_ref();

 	TheScene->pushMatrix();
 	setMatrix();
 	set_point();
 	TheScene->popMatrix();
 	visit(&Object3D::locate);
 }

//-------------------------------------------------------------
// System::get_vars() reserve interactive variables
//-------------------------------------------------------------
void System::get_vars()
{

	Orbital::get_vars();
	if(exprs.get_local("origin",Td))
		origin=(Td.p)*LY;
}

//-------------------------------------------------------------
// System::set_vars() set common variables
//-------------------------------------------------------------
void System::set_vars()
{
    Orbital::set_vars();
    exprs.set_var("origin",origin/LY,origin.length()>0);
}

//-------------------------------------------------------------
// System::init_view()     initialize
//-------------------------------------------------------------
void System::init_view()
{
	get_system_stats();

	TheScene->maxr=size;
	TheScene->minr=10;
	TheScene->minh=0.01;
	TheScene->scale(0.001,size);
	TheScene->zoom=1;
	TheScene->hstride=TheScene->vstride=1;
	TheScene->gstride=0.1*LY;
	//if(TheScene->changed_file())  // exit for open
	//    return;
	TheScene->view_tilt=0;
	TheScene->view_skew=0.0;
	TheScene->gndlvl=0;
	TheScene->height=3*size;//51.120;
	//TheScene->height=30;
	//TheScene->radius=30;
	TheScene->radius=TheScene->height;
	TheScene->theta=0;
	TheScene->heading=90;
	TheScene->pitch=-90.0;
	if(m_stars==1){
		TheScene->phi=0;
		TheScene->view_angle=0;
	}
	else{
		TheScene->phi=90;
		TheScene->view_angle=-90;

	}
	cout<<"stars:"<<m_stars<<" planets:"<<m_planets<<" size:"<<size<<" ht:"<<TheScene->radius<<endl;

}

//-------------------------------------------------------------
// System::save() archive the object and it's children
//-------------------------------------------------------------
void System::save(FILE *fp)
{
	fprintf(fp,"%s%s",tabs,name());
	fprintf(fp,"(%g) {\n",size);
    inc_tabs();
	set_vars();
#ifdef DEBUG_SAVE
	printf("save %-12s\n",name());
	exprs.save(fp);
	printf("\n");
#else
	exprs.save(fp);
#endif
	ObjectNode::save(fp);

    dec_tabs();
	fprintf(fp,"%s}\n",tabs);
}

//-------------------------------------------------------------
// System::render() render the object and it's children
//-------------------------------------------------------------
void System::render()
{
	//GLSLMgr::setFBOReset();

	if(local_group()){
		set_ref();
	   	Orbital::render(); // render children
    }
}

//-------------------------------------------------------------
// System::adapt() adapt the object and it's children
//-------------------------------------------------------------
void System::adapt()
{
	set_ref();
	Orbital::adapt(); // adapt children
}

NodeIF *System::replaceChild(NodeIF *c,NodeIF *n){
	TheScene->views_reset();

	((Orbital*)n)->setOrbitFrom((Orbital*)c);
	if(c->hasChild(TheScene->viewobj)){
		Orbital * m=(Orbital *)c;
		m->children.remove(TheScene->viewobj);
		n->addChild(TheScene->viewobj);
	}
	Orbital *m=(Orbital*)Orbital::replaceChild(c,n);
	return m;
}

NodeIF *System::addChild(NodeIF *child){
	NodeIF *n=Orbital::addChild(child);
	adjustOrbits();
	return n;
}
NodeIF *System::addAfter(NodeIF *b,NodeIF *c){
	NodeIF *n=Orbital::addAfter(b,c);
	adjustOrbits();
	return n;
}

NodeIF *System::removeChild(NodeIF *child){
	NodeIF *n=Orbital::removeChild(child);
	TheScene->views_reset();
	adjustOrbits();
	return n;
}

NodeIF *System::replaceNode(NodeIF *n){
	Point p=origin;

	NodeIF *node=Orbital::replaceNode(n);
	((System*)n)->origin=p;
	if(TheScene->viewobj==n)
		TheScene->change_view(ORBITAL);
	return node;
}
//-------------------------------------------------------------
// System::randomize() generate a new random star system
//-------------------------------------------------------------
bool System::randomize(){
	Orbital::randomize();
	return true;
}

//-------------------------------------------------------------
// System::planets() return number of planets in system
//-------------------------------------------------------------
int System::planets()
{
	return m_planets;
}

//-------------------------------------------------------------
// System::planets() return number of stars in system
//-------------------------------------------------------------
int System::stars()
{
	return m_stars;
}

//-------------------------------------------------------------
// System::get_system_stats() identify system children
//-------------------------------------------------------------
void System::get_system_stats()
{
	Orbital *obj;
	children.ss();
	m_stars=0;
	m_planets=0;
	size=0;

	while(obj=(Orbital*)children++){
        if(obj->type()!=ID_STAR && obj->type()!=ID_PLANET)
        	continue;
        double r=(obj->orbit_radius)*(1+obj->orbit_eccentricity)+3*obj->size;
		if(obj->type()==ID_STAR){
			Star *star=(Star*)obj;
	        size=r>size?r:size;

			//cout<<"size:"<<star->size<<" radius:" <<star->orbit_radius<<" e:"<<star->orbit_eccentricity<<endl;
			m_stars++;
		}
		else if(obj->type()==ID_PLANET){
			m_planets++;
		}
	}
}
//-------------------------------------------------------------
// System::set_system() set system prototype
//-------------------------------------------------------------
void System::set_system(Point p)
{
	origin=p;
	double nseed=0.5+Random(p);
	setRseed(nseed);

	lastn=rseed*123457;

	double ps=pow(URAND(lastn),2);
	m_stars=1+ps*3;
	m_stars=m_stars<1?1:m_stars;
	double pp=pow(URAND(lastn++),2);
	int orbitals=4*(TheScene->generate_quality+1);
	if(m_stars==1)
		m_planets=0.9+pp*orbitals;
	else
		m_planets=0.5+pp*orbitals/2;
}

NodeIF *System::getInstance(){
	double f=1000*LY;
	System::galaxy_origin=Point(f*SRand(),0.01*f*SRand(),0.1*f*SRand());
	System *system=newInstance();
	system->setNewViewObj(true);
	return system;
}

double System::adjustOrbits(){
	if(building_system)
		return 0;
	double year=0;
	double phase=0;

	Star *star;
	Object3D *child;

	ValueList<Object3D*> sorted;

	children.ss();
	while ((child = children++)){
		if(child->type()==ID_STAR){
			sorted.add(child);
		}
	}
	int stars=sorted.size;
	if(stars==1){
		star=sorted.first();
		star->orbit_radius=0;
		star->orbit_eccentricity=0;
		star->orbit_distance=star->orbit_radius;
		star->locate();
		size=4*star->size;
		return 0;
	}
	sorted.sort();
	sorted.se();

	while ((star = sorted--)){
		star->orbit_phase=phase;
		phase+=360.0/stars;
	}
	sorted.se();
	double radius=0;
	double max_radius=0;

	if(stars>=2){ //binary
		double r,m1,m2,m;
		Star *star1=sorted--; //biggest
		Star *star2=sorted--; // smallest
		m1=star1->size;
		m2=star2->size;
		m=m1+m2;// min distance
		r=m*(10+RAND(lastn++));   // random distance between stars
		star1->orbit_radius=r*m2/m;
		star2->orbit_radius=r-star1->orbit_radius;

		double year=0.5*r*(1+0.2*URAND(lastn++));
		star1->day=0.1*year*(1+0.5*RAND(lastn++));
		star2->day=0.1*year*(1+0.5*RAND(lastn++));
		r=URAND(lastn++);
		double e=r;//*m1/m;
		//cout<<"e:"<<e<<endl;

		star1->year=year;
		star2->year=year;
		star2->orbit_eccentricity=e*m1/m;
		star1->orbit_eccentricity=e*m2/m;
		radius=star2->orbit_radius*(1+e);
		star1->orbit_distance=star1->orbit_radius;
		star2->orbit_distance=star2->orbit_radius;
		max_radius=radius>max_radius?radius:max_radius;

		star1->locate();
		star2->locate();
	}
	if(stars>2){
		while ((star = sorted--)) { // back-to-front
			star->orbit_eccentricity=0;
			radius+=10;
			star->orbit_radius=radius*(1.2+URAND(lastn++));
			star->year=star->orbit_radius*(1+0.5*URAND(lastn++));
			star->orbit_distance=star->orbit_radius;
			star->locate();
			max_radius=radius>max_radius?radius:max_radius;
		}
	}

	star=(Star*)sorted.first();
	size=star->orbit_radius+4*star->size;
	return max_radius;
}
//-------------------------------------------------------------
// System::setInstance() generate a new random star system
//-------------------------------------------------------------
System *System::newInstance(){
	setCenterText(" New System");

	System  *system=TheScene->getPrototype(0,TN_SYSTEM);

	system->origin=galaxy_origin;

	system->set_system(system->origin);
	system->children.free();

	double year=0;
	double phase=0;
	int stars=system->m_stars;
	int planets=system->m_planets;
	building_system=true;
	for(int i=0;i<stars;i++){
		Star *star=Star::newInstance();
		if(stars==1)
			star->orbit_radius=0;
		lastn++;
		system->addChild(star);
	}
	building_system=false;
	double star_radius=system->adjustOrbits();
	Planetoid::planet_orbit=1.2*star_radius;
	int asteroids=0;
	for(int i=0;i<planets;i++){
		Planet::planet_cnt=i+1;

		// Optionally replace this planet slot with an asteroid.
		// Never replace the only planet in the system.
		NodeIF::setRands();
		double pick=URAND(lastn++);
		if(planets>1 && asteroids<max_asteroids && pick<asteroid_prob){
			Asteroid *asteroid=(Asteroid*)TheScene->getPrototype(0,TN_ASTEROID);
			if(asteroid){
				asteroid->setRseed(getRandValue());
				NodeIF::setRands();
				asteroid->orbit_radius=1.3*(Planetoid::planet_orbit+20+50*r[4]);
				asteroid->orbit_distance=asteroid->orbit_radius;
				asteroid->newInstance(GN_RANDOM);
				Planetoid::planet_orbit=asteroid->orbit_radius;
				lastn++;
				system->addChild(asteroid);
				asteroids++;
				continue;
			}
		}
		Planet *planet=TheScene->getPrototype(0,ID_PLANET);
		planet->setRands();

		planet->orbit_radius=1.3*(Planetoid::planet_orbit+20+50*r[4]);
		planet->orbit_distance=planet->orbit_radius;

		planet->newInstance(GN_RANDOM);
		Planetoid::planet_orbit=planet->orbit_radius;
		lastn++;
		system->addChild(planet);
	}
    system->setProtoValid(true);
    Planetoid::planet_orbit=0;
    Render.invalidate_textures();
    images.invalidate();
	images.makeImagelist();

    return system;
}
//************************************************************
// Spheroid class
//************************************************************
Spheroid::Spheroid(Orbital *m, double s) :
	Orbital(m,s,0)
{
    hscale=def_hscale;
	terrain.parent=&exprs;   // Scope parent
	terrain.setParent(this); // NodeIF parent
	exprs.setParent(this);
#ifdef DEBUG_BASE_OBJS
	//printf("    Spheroid\n");
#endif
	symmetry=1;
	map=0;
	first=0;
}
Spheroid::Spheroid(Orbital *m, double s, double r) :
	Orbital(m,s,r)
{
    hscale=def_hscale;
	map=new Map(s);
	map->object=this;
	set_geometry();
	validate();
	terrain.parent=&exprs;   // Scope parent
	terrain.setParent(this); // NodeIF parent
	exprs.setParent(this);
#ifdef DEBUG_BASE_OBJS
	printf("Spheroid\n");
#endif
	set_clip_children();
}

Spheroid::~Spheroid()
{
	if(map)
		delete map;
	map=0;
#ifdef DEBUG_BASE_OBJS
	printf("    ~Spheroid\n");
#endif
}
TNode *Spheroid::add_expr(int t, char *s, TNode *r)
{
	if(t)
		return terrain.add_expr(s,r);  // eval for each node
	else
		return Orbital::add_expr(t, s,r);
}
int Spheroid::cells()		{ return map?map->size:0;}
int Spheroid::cycles()		{ return map?map->cycles:0;}

void Spheroid::addTerrainVar(const char *name,const char *expr){
	char buff[2048];
	strcpy(buff,expr);
	char *var_name;
	MALLOC(32, char, var_name);
	strcpy(var_name, name);
	TNode *var=TheScene->parse_node(buff);
	terrain.add_expr(var_name,var);
}

//-------------------------------------------------------------
// Spheroid::get_focus() set selection focus
//-------------------------------------------------------------
Point Spheroid::get_focus(void *v)
{
    if(v){
        int id=(int)v;
        if(Raster.valid_id(id)){
            MapNode *n=Raster.get_data(id);
            return Point(n->theta(),n->phi(),n->height());
        }
    }
    return Object3D::get_focus(v);
}
//-------------------------------------------------------------
// Spheroid::move_focus() move selection focus
//-------------------------------------------------------------
void Spheroid::move_focus(Point &selm)
{
	if(TheScene->viewobj==this){
		double dh=TheScene->elevation-selm.z;
		if(dh<10*FEET)
		    dh=10*FEET;

		Point m=selm;
		m.z+=radius();
		m=m.rectangular();
    	Point p=m.mm(TheScene->ModelMatrix.values())+point;

		double dz=p.length();
		double minht=10*FEET;

		TheScene->theta=selm.x;
		TheScene->phi=selm.y;
		TheScene->gndlvl=selm.z;
		TheScene->clr_moved();  	     // don't need new gndlvl from Map.set_scene
		TheScene->set_changed_detail();  // but still need to turn on Map.adapt

	    double ht=0;

	    // called from change_view

	    if(TheScene->changed_position()){
			if(TheScene->viewtype==ORBITAL)
			 	ht=1.5*radius();
			else{
				// Surface: end up directly above the point, at (1-approach)
				// of the distance to it, from 5 ft up to (1-approach)*1000 mi.
				// The default approach (0.99) gives 1%: 5 ft to 10 miles.
				double a=TheScene->surface_approach;
				a=a<0.1?0.1:(a>0.99?0.99:a);
				double f=1-a;
				ht=f*dz;
				if(ht<5*FEET)
					ht=5*FEET;
				if(ht>f*1000*MILES)
					ht=f*1000*MILES;

				// Tilt the view down so it shows the ground, at most straight
				// down. At the default approach (0.99) a tilt that already
				// looks further down is kept; otherwise the tilt is set
				// fresh, so a steep tilt from one jump doesn't stick:
				// - near (approach 0.99): the horizon plus 30% of the field of
				//   view, so from high up the view doesn't show only empty space
				// - far (approach 0.5 or less): the point, which is straight
				//   below, sits in the lower part of the picture
				// - in between: a blend of the two
				double R=radius()+selm.z;
				double dip=acos(R/(R+ht))/RPD;        // horizon below level (deg)
				double need=-(dip+0.3*TheScene->fov);
				double down=-(90-0.3*TheScene->fov);  // point 0.2 fov above bottom
				double s=(0.99-a)/(0.99-0.5);
				s=s<0?0:(s>1?1:s);
				if(down<need)
					need+=s*(down-need);
				double t=TheScene->view_tilt;
				if(t>180)
					t-=360;
				if(a<0.99 || t>need)
					t=need;
				if(t<-90)
					t=-90;
				TheScene->view_tilt=t;
			}
		}

 		// called from move_selected

 		else {
 			minht=rampstep(500*FEET,10*MILES,dz,5*FEET,200*FEET);
			if(dh<minht)
				ht=minht;
			else
		    	ht=dh;
		}
		TheScene->height=ht;
		TheScene->elevation=TheScene->height+TheScene->gndlvl;
		TheScene->radius=radius()+TheScene->elevation;
    	//cout<<"Spheroid::move_focus ht:"<<ht/MILES<<" r:"<<TheScene->radius/MILES<<endl;
		//map->vbounds.set_valid(0);
	}
	else{
	    TheScene->phi=5;
	    TheScene->theta=0;
		TheScene->viewobj=this;
		init_view();
		//selm=Point(theta,phi,radius);
	}
}
//-------------------------------------------------------------
// Spheroid::set_focus() set selection focus
//-------------------------------------------------------------
void Spheroid::set_focus(Point &selm)
{
     if(TheScene->viewobj !=this){
       Object3D::set_focus(selm);
       return;
    }
    Point p1,p2,v;
	double d;

	TheView->push_attributes();

	Point m=selm;
	m.z+=radius();
	m=m.rectangular();
    Point p=m.mm(TheScene->ModelMatrix.values())+point;
    v=TheScene->project(p.x,p.y,p.z);
    //v.z=0;
    d=p.length();
	const char *s1="miles";
	const char *s2="miles";
	const char *s3="miles";
    if(d>=2*MILES)
		d=d/MILES;
	else {
		d=d/FEET;
		s1="ft";
	}
    double g=selm.z-TheScene->elevation;
	if(fabs(g)>2*MILES)
		g=g/MILES;
	else{
		g=g/FEET;
		s2="ft";
	}
	double e=selm.z;
	if(fabs(e)>2*MILES)
		e=e/MILES;
	else{
		e=e/FEET;
		s3="ft";
	}

    TheScene->set_istring("dist %5.1f %s dht %5.1f %s elev %4.0f %s",
		d,s1,g,s2,e,s3);

	glLineWidth(2.0f);

	FColor fg=View::syscolor[INFO_COLOR];
	glColor3d(fg.red(),fg.green(),fg.blue());

	// crosshair in normalized device coordinates (push_attributes() set
	// identity matrices). Not unProject(x,y,z): it scales the offset from
	// the screen center by 1-z, so a distant pick (z near 1) drew a tiny
	// mark near the center instead of at the point
	if(v.z>=0 && v.z<=1){
		double sx=2.0/TheScene->viewport[2], sy=2.0/TheScene->viewport[3];
		double cx=v.x*sx-1, cy=v.y*sy-1;
		glBegin(GL_LINES);
		glVertex3d(cx,cy-8*sy,0);
		glVertex3d(cx,cy+8*sy,0);
		glVertex3d(cx-8*sx,cy,0);
		glVertex3d(cx+8*sx,cy,0);
		glEnd();
	}

	glLineWidth(1.0f);

	glFlush();
	TheView->pop_attributes();
}

//-------------------------------------------------------------
// Spheroid::scale() 	set znear, zfar
//-------------------------------------------------------------
//#define DEBUG_SCALE
int  Spheroid::scale(double &zn, double &zf)
{
	if(!isEnabled())
		return OFFSCREEN;
    int v=getvis();
    int t;

    if(map && TheScene->viewobj==this){
        if(TheScene->adapt_mode() || !map->vbounds.valid()){
		    set_scene();
		    zn=TheScene->znear;
		    zf=TheScene->zfar;
#ifdef DEBUG_SCALE
	        cout<<"adapt  zn:"<<zn/FEET<<" zf:"<<zf/MILES<<" ratio:"<<zf/zn<<endl;
#endif
		}
		else{
			zn=0.25*map->vbounds.zn;
			zf=map->vbounds.zf;
#ifdef DEBUG_SCALE
	        cout<<"render zn:"<<zn/FEET<<" zf:"<<zf/MILES<<" ratio:"<<zf/zn<<endl;
#endif
		}
		t=OUTSIDE;
    }

    else{
		t=Object3D::scale(zn,zf);
		//zn*=0.9;

		// calculate distance to sky, tangent to horizon

		if(t!=OFFSCREEN){
		    double s=TheScene->epoint.distance(point);
		    double a,b,r,h;
		    h=2*hscale;
		    r=(1-h)*size;
		    if(s>r){
			    a=sqrt(s*s-r*r);
			    b=sqrt(size*size-r*r);
			    zf=a+b;
		    }
	    }
	}
	map->dmin=zn;
	map->dmax=zf;
	if(TheScene->select_mode())
		t=v;
	setvis(t);
	return t;
}

//-------------------------------------------------------------
// Spheroid::selection_pass() select for scene pass
//-------------------------------------------------------------
int Spheroid::selection_pass()
{
    clr_selected();
    if(TheScene->viewobj==this){
        if(TheScene->select_node())
        	clear_pass(FG0);
        else
            clear_pass(BG1);
    }
    else if(!offscreen() && local_group())
        clear_pass(BG1);
    return selected();
}

//-------------------------------------------------------------
// Spheroid::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Spheroid::adapt_pass()
{
	clr_selected();

    if(!local_group() || !view_group() || offscreen())
        clear_pass(BG2);
    else
        clear_pass(BG1);
    return selected();
}

//-------------------------------------------------------------
// Spheroid::render_pass() select for scene pass
//-------------------------------------------------------------
int Spheroid::render_pass()
{
	clr_selected();

    if(!local_group() || offscreen() || !isEnabled())
		return 0;
    if(view_group())
		clear_pass(BG2);
    else
    	clear_pass(BG3);
    return selected();
}

//-------------------------------------------------------------
// Spheroid::get_vars() reserve interactive variables
//-------------------------------------------------------------
void Spheroid::get_vars()
{
    Orbital::get_vars();

	if(exprs.get_local("shadow",Td))
		shadow_color=Td.c;
	else
		shadow_color=def_shadow_color;

	if(exprs.get_local("hscale",Td)){
	    hscale=Td.s;///size;
	}
	else
		hscale=def_hscale;

	VGET("symmetry",symmetry,def_symmetry);
	if(map)
		map->symmetry=symmetry;
}

//-------------------------------------------------------------
// Spheroid::set_vars() set common variables
//-------------------------------------------------------------
void Spheroid::set_vars()
{
    Orbital::set_vars();

    CSET("shadow",shadow_color,def_shadow_color);
	VSET("symmetry",symmetry,def_symmetry);
	VSET("hscale",hscale,def_hscale);
}

//-------------------------------------------------------------
// Spheroid::set_tilt() 	set axial tilt
//-------------------------------------------------------------
void Spheroid::set_tilt()
{
	//TODO: fix set_tilt for clouds
	if(tilt){
		// tilt and freeze pole orientation
		// axis always points in same direction globally
		// but rotation axis transfers from x to z during orbit
		TheScene->rotate(tilt,cos(orbit_angle*RPD),0,sin(orbit_angle*RPD));
	}
}

//-------------------------------------------------------------
// Spheroid::set_rotation() rotate about axis (day)
//-------------------------------------------------------------
void Spheroid::set_rotation()
{
	if(rot_angle)
	    TheScene->rotate(-rot_angle,0,1,0);	// rotate ccw
}

//-------------------------------------------------------------
// Spheroid::rebuild() rebuild map
//-------------------------------------------------------------
void Spheroid::rebuild()
{
	if(map && invalid()){
		delete map;
		map=new Map(size);
		map->object=this;
		set_geometry();
		terrain.set_init_mode(1);
		exprs.eval();
		terrain.init();
		terrain.init_render();
		terrain.set_eval_mode(0);
		map->make();
	}
	ObjectNode::rebuild();
}
//-------------------------------------------------------------
// Spheroid::getChildren
//-------------------------------------------------------------
bool Spheroid::hasChildren()
{
	return true; // at least terrain
}
//-------------------------------------------------------------
// Spheroid::getChildren
//-------------------------------------------------------------
int Spheroid::getChildren(LinkedList<NodeIF*>&l)
{
	int n=exprs.getChildren(l);
	l.add(&terrain);
    n+=ObjectNode::getChildren(l);
	return n+1;
}
//-------------------------------------------------------------
// Spheroid::replaceChild
//-------------------------------------------------------------
NodeIF *Spheroid::replaceChild(NodeIF *c,NodeIF *n)
{
	if(c->typeClass()&ID_OBJECT || c->typeClass()==ID_TERRAIN){
		((Orbital*)n)->setOrbitFrom((Orbital*)c);
  		return Orbital::replaceChild(c,n);
	}
	if(c->typeValue()==ID_TNMGR)
		return terrain.replaceChild(c,n);
	return c;
}

//-------------------------------------------------------------
// Spheroid::replaceNode()  replace current instance with another
//-------------------------------------------------------------
NodeIF *Spheroid::replaceNode(NodeIF *n){
	NodeIF *newnode=NodeIF::replaceNode(n);
	if(TheScene->viewobj==n)
		TheScene->change_view(ORBITAL);
	TheScene->rebuild_all();
	return newnode;
}

//-------------------------------------------------------------
// Spheroid::locate() set point to global coordinates
//-------------------------------------------------------------
void Spheroid::locate()
 {
 	set_ref();

 	TheScene->pushMatrix();
 	setMatrix();
 	set_point();
   // cout<<name()<<" Point:"<<point<<" Origin:"<<origin<<endl;
 	TheScene->popMatrix();
 	visit(&Object3D::locate);
 }

//-------------------------------------------------------------
// Spheroid::select() load names for the object and it's children
//-------------------------------------------------------------
void Spheroid::select()
{
	set_ref();
	if(isEnabled() && map && included()){
		TheScene->pushMatrix();

		set_tilt();
		set_rotation();
		setMatrix();
		if(TheScene->select_object()){
			int id=Raster.set_id();
			Raster.set_data((MapNode*)this);
			glLoadName(id);
			map->render_zvals();  // use fastest render (nothing drawn)
		}
		else{
			terrain.init_render();
			terrain.set_eval_mode(0);
			map->render_select();  // use fastest render (nothing drawn)
		}
		TheScene->popMatrix();
	}
	Orbital::select(); // select children
}

//-------------------------------------------------------------
// Spheroid::render() render the object and it's children
//-------------------------------------------------------------
void Spheroid::render()
{
	if(!isEnabled())
		return;

	set_ref();
	if(included()){
		TheScene->pushMatrix();
		set_tilt();
		set_rotation();
		orient();
		setMatrix();
		render_object();
		TheScene->popMatrix();
	}
	Orbital::render(); // render children
}

//-------------------------------------------------------------
// Spheroid::force_adapt()   adapt needed test
//-------------------------------------------------------------
bool Spheroid::force_adapt() {
	if(TheScene->viewobj==this)
		return false;
	if(TheScene->viewobj!=getObjParent())
	    return true;
	if(!local_group())
		return true;
	return false;
}

//-------------------------------------------------------------
// Spheroid::adapt() adapt the object and it's children
//-------------------------------------------------------------
void Spheroid::adapt()
{
	set_ref();
	if(included()){
		TheScene->pushMatrix();
		set_tilt();
		orient();
		set_rotation();
		setMatrix();
		adapt_object();
		TheScene->popMatrix();
	}
	Orbital::adapt(); // adapt children
}

//-------------------------------------------------------------
// Spheroid::save()   archive the object
//-------------------------------------------------------------
void Spheroid::save(FILE *fp)
{
	fprintf(fp,"%s%s",tabs,name());
	terrain.validateTextures();
	Orbital::save(fp);
	terrain.save(fp);
	ObjectNode::save(fp);
    dec_tabs();
	fprintf(fp,"%s}\n",tabs);
}

//-------------------------------------------------------------
// Spheroid::adapt_object()   object level adapt
//-------------------------------------------------------------
void Spheroid::adapt_object()
{
	if(isEnabled() && map){
		exprs.eval();
		set_geometry();
		terrain.init();
		terrain.setAdaptMode();
		set_wscale();
		pushSeed();
		map->adapt();
		popSeed();
    }
}

//-------------------------------------------------------------
// Spheroid::render_object()   object level render
//-------------------------------------------------------------
void Spheroid::render_object()
{
	if(isEnabled() && map){
		first=1;
		terrain.init_render();
		Td.albedo=albedo;
		Td.shine=shine;
		Td.ambient=ambient;
		Td.emission=emission;
		Td.diffuse=diffuse;
		Td.specular=specular;
		map->render();
		first=0;
	}
}

//-------------------------------------------------------------
// Spheroid::map_color()   modulate render color
//-------------------------------------------------------------
void Spheroid::map_color(MapData* d,Color &c)
{
	if(!d->colors())
	     c=color();
}

//-------------------------------------------------------------
// Spheroid::set_scene()  set scene near/far clipping planes, etc.
//-------------------------------------------------------------
void Spheroid::set_scene()
{
	if(map)
		map->set_scene();
}

//-------------------------------------------------------------
// Spheroid::height(double t, double p)
//-------------------------------------------------------------
double Spheroid::height(double t, double p)
{
	double ht=map?map->elevation(t,p):0;
	return ht;
}

//-------------------------------------------------------------
// Spheroid::set_geometry()  set map geometry
//-------------------------------------------------------------
void Spheroid::set_geometry()
{
	if(!isEnabled())
		return;

	if(map){
		map->radius=size;
		map->symmetry=symmetry;
		map->hscale=hscale;
	}
	Hscale=hscale;
	Gscale=1/hscale/size;
	Rscale=size*hscale;
}

//-------------------------------------------------------------
// Spheroid::bounds()   set bounds box
//-------------------------------------------------------------
Bounds *Spheroid::bounds()
{
	if(!isEnabled())
		return 0;

	if(!map || !allows_selection())
		return 0;
	if(!map->vbounds.valid()){
		map->make_visbox();
    }
	return &map->vbounds;
}

//-------------------------------------------------------------
// Spheroid::init()     initialize
//-------------------------------------------------------------
void Spheroid::init()
{
	if(!isEnabled())
 		return;

	//Scene::timer.showTime(typeName());
	Gscale=1/hscale/size;
	exprs.init();
	get_vars();
	set_geometry();
	// causes problems for open_node?
	//Scene::timer.showTime(typeName());
	terrain.init();
	terrain.init_render();
	terrain.set_eval_mode(0);
	if(map)
		map->make();
}

//-------------------------------------------------------------
// Spheroid::max_height() 	return ht uncertainty
//-------------------------------------------------------------
double  Spheroid::max_height()
{
    if(map && map->hrange)
    	return map->hrange*hscale;
    return 0.1*hscale;
}

//-------------------------------------------------------------
// Spheroid::far_height()   set parameters for change in viewtype
//-------------------------------------------------------------
double Spheroid::far_height()
{
	Orbital *obj;
	children.ss();

	double mht=2*size;
	double ht;

	while(obj=(Orbital*)children++){
		if(obj->type()==ID_RING){
		    ht=0.9*(obj->size-size);
			mht=ht<mht?ht:mht;
		}
		else if(obj->type()==ID_MOON){
		    ht=0.9*(obj->orbit_radius-size);
			mht=ht<mht?ht:mht;
		}
		else if(!TheScene->shadows_mode() && obj->type()==ID_SKY){
		    ht=1.1*(obj->size-size);
			mht=ht<mht?ht:mht;
		}
	}
	return mht;
}

//-------------------------------------------------------------
// Spheroid::init_view()   set parameters for change in viewtype
//-------------------------------------------------------------
void Spheroid::init_view()
{
	if(!isEnabled())
		return;

	TheScene->gstride=0.1*LY;

	children.ss();

	double mht=far_height();

	TheScene->maxht=mht;
	TheScene->zoom=size;
	TheScene->minh=3*FEET;
	TheScene->maxr=2*size;
	TheScene->hstride=1;
	TheScene->vstride=0.02;

	if(TheScene->changed_file())  // exit for open
	   return;

	TheScene->gndlvl=height(TheScene->theta,TheScene->phi);

	switch(TheScene->viewtype){
	case ORBITAL:
		if(TheScene->changed_object()){
			TheScene->phi=5;
			TheScene->theta=0;
		}
		TheScene->height=2*size;
		break;

	case SURFACE:
		if(TheScene->changed_object()){
			TheScene->view_tilt=-15;
			TheScene->heading=0;
			TheScene->phi=0;
			TheScene->height=5000*FEET;
		}
	    else if(TheScene->changed_view()){
			TheScene->height=5000*FEET;
	    }
	    else if(TheScene->changed_position()){
			if(TheScene->height>200*FEET)
			    TheScene->height=200*FEET;
	    }
	    else{
			TheScene->height=100*FEET;
		}
		break;
	}
	TheScene->elevation=TheScene->height+TheScene->gndlvl;
	TheScene->radius=TheScene->elevation;
	TheScene->radius+=radius();
	//cout<<"Spheroid::init_view() r:"<<TheScene->radius/MILES<<endl;
}

//-------------------------------------------------------------
// Spheroid::set_terrain()  set terrain expr node
//-------------------------------------------------------------
TNode *Spheroid::set_terrain(TNode *root)
{
	return terrain.set_root(root);
}

//-------------------------------------------------------------
// Spheroid::inside_sky()  test if viewpoint is inside sky
//-------------------------------------------------------------
int Spheroid::inside_sky()
{
	Object3D *sky=get_sky();
	if(!sky)
		return 0;
	return sky->inside()?1:0;
}

//-------------------------------------------------------------
// Spheroid::get_sky()  test if sky is a child
//-------------------------------------------------------------
Sky *Spheroid::get_sky()
{
	Object3D *obj;

	Node<Object3D*> *ptr=children.ptr;
	children.ss();

	while(obj=children++){
		if(obj->type()==ID_SKY){
			children.ptr=ptr;
		    return (Sky*)obj;
		}
	}
	children.ptr=ptr;
	return 0;
}

//************************************************************
// Star class (stars)
//************************************************************
//--------------- static values and functions ---------------
// data from https://people.highline.edu/iglozman/classes/astronotes/hr_diagram.htm
#define TRUE_COLORS
Color Star::star_color[Star::ntypes]={
#ifdef TRUE_COLORS
		Color(1.000,0.824,0.624),  // M
		Color(1.000,0.922,0.882),  // K
		Color(1.000,0.984,0.882),  // G
		Color(1.000,1.000,1.000),  // F
		Color(0.827,0.875,1.000),  // A
		Color(0.627,0.753,1.000),  // B
		Color(0.573,0.710,1.000)}; // O
#else // exagerate colors
		Color(1.000,0.7,0.5),  // M
		Color(1.000,0.8,0.4),  // K
		Color(1.000,0.9,0.7),  // G
		Color(0.9,1.000,1.000),  // F
		Color(0.8,0.8,1.000),  // A
		Color(0.6,0.8,1.000),  // B
		Color(0.5,0.7,1.000)}; // O
#endif
enum type{
	ST_RED=0,ST_YELLOW=2,ST_WHITE=3, ST_BLUE=5
};
char Star::star_class[Star::ntypes]={'M','K','G','F','A','B','O'};
double Star::star_temp[Star::ntypes]={2000,3500,5000,6000,7500,10000,30000};//surface temperature
double Star::star_luminocity[Star::ntypes]={0.04,0.4,1.2,6,40,5e4,1e6}; //brightness vs sun
double Star::star_radius[Star::ntypes]={0.5,0.9,1.1,1.4,2,7,16}; //radius vs sun
double Star::star_frequency[Star::ntypes]={76,12,8,3,0.6,0.01,0.0001};  //% of main sequence stars

int Star::star_id=0;
int Star::num_temps=0;
int Star::expand_factor=1000;
double *Star::probability=0;
double *Star::temps=0;

//-------------------------------------------------------------
// Star::make_temps_table()  generate a random instance
//-------------------------------------------------------------
// generate a table of star temperatures based on stellar frequency and luminocity data
// The idea is that when picking a star from the background (brightest in select region)
// the star type will be a product of it's stellar frequency and relative brightness
// (e.g. close in red stars, further out blue stars)
//-------------------------------------------------------------
//#define SHOW_PROBABILITIES
void Star::make_temps_table(){
	num_temps=expand_factor;
	MALLOC(num_temps,double,temps);

	MALLOC(ntypes,double,probability);
	int index=0;
	double sum=0;
	for(int i=0;i<ntypes;i++){
		double f=star_frequency[i]*sqrt(star_luminocity[i]); // brightness falls off as 1.0/r*2
		probability[i]=f;
		sum+=f;
	}
	for(int i=0;i<ntypes;i++){
		probability[i]/=sum;
#ifdef SHOW_PROBABILITIES
		cout<<i<<" "<<probability[i]*100<<endl;
#endif
	}
	for(int i=0;i<ntypes;i++){
		int m=probability[i]*num_temps;
		double start_temp=star_temp[i];
		double end_temp=(i==(ntypes-1)?60000:star_temp[i+1]);
		double f=0;
		double delta=1.0/m;
		for(int j=0;j<m;j++){
			double t=(1-f)*start_temp+f*end_temp;
			temps[index++]=t;
			f+=delta;
		}
	}
	// note: for some reason not all table entries at the end are getting filled
	if(index<num_temps){
		double t=temps[index-1];
		while(index<num_temps){
			temps[index++]=t;
			t+=1000;
		}
	}
#ifdef SHOW_PROBABILITIES2
	for(int i=0;i<num_temps;i++){
		cout<<i<<" "<<temps[i]<<endl;
	}
#endif
}

//-------------------------------------------------------------
// void Star::star_info(..)
//-------------------------------------------------------------
// return predicted temperature and type string based on radiance color
//-------------------------------------------------------------
void Star::star_info(Color col, double *t, char *m){
	int min_index=0;
	Color c=col;
	c=col;
	c.set_alpha(1.0);
	double min_diff=10;
	//col.print();
	for(int i=0;i<ntypes;i++){
		double d=c.difference(star_color[i]);
		//cout<<" "<<star_class[i]<<" "<<d<<endl;
		if(d<min_diff){
			min_index=i;
			min_diff=d;
		}
	}
	double temp=star_temp[min_index];
	double f=0;
	if(min_index<ntypes-2){
		double temp2=star_temp[min_index+1];
		double diff2=c.difference(star_color[min_index+1]);
		f=lerp(min_diff,0,diff2,0,1);
		temp=(1-f)*star_temp[min_index]+f*star_temp[min_index+1];
	}
	*t=temp*col.alpha();
	sprintf(m,"%c%d",star_class[min_index],(int)(9*f*col.alpha()));
}

//-------------------------------------------------------------
// double Star::star_size(double temp)
//-------------------------------------------------------------
// - star size from temperature
// - approximate linear fit to data
//-------------------------------------------------------------
double Star::star_size(double temp){
	static double sun_radius=0.4327; // in 10^6 miles
	return (0.27*temp/1000)*sun_radius;
}

//-------------------------------------------------------------
// void Star::random(..) generate random star
//-------------------------------------------------------------
// - return temperature radius and color
//-------------------------------------------------------------
void Star::type(int index,double &temp, double &radius, Color &color){
   temp=temps[index];
   radius=star_size(temp);
   color=star_color[index];
   //char str[128];
   // c.toString(str);
	   //cout<<"r:"<<z<<" t:"<<temp<<" "<<str<<endl;
}
void Star::random(double &temp, double &radius, Color &color){
   double p=URAND(lastn++);
   int index=p*num_temps;
   index=index>=num_temps?num_temps-1:index;
   temp=temps[index];
   int m=0;
   Color c1=WHITE,c2=Color(0.2,0.5,1.0);
   double f=1;
   while(m<ntypes){
	   if(temp>star_temp[m])
		   m++;
	   else{
		   double t1=star_temp[m-1];
		   double t2=star_temp[m];
		   c1=star_color[m-1];
		   c2=star_color[m];
		   f=(temp-t1)/(t2-t1);
		   break;
	   }
   }
   Color c=c1.mix(c2,f);
   color=c;
   double z=Star::star_size(temp);
   radius=z*(1+0.2*RAND(lastn++));
   //char str[128];
   // c.toString(str);
   //cout<<"r:"<<z<<" t:"<<temp<<" "<<str<<endl;
}
//-------------------------------------------------------------
// TNinode *Star::image(Color tc) generate a 1D texture image from color
//-------------------------------------------------------------
TNinode *Star::image(Color tc){
	char buff[2048];

	sprintf(buff,"bands(\"S%d\",TMP|CLAMP,16",star_id);
	Color colors[5];
	colors[0]=tc.lighten(0.75);
	colors[1]=tc.lighten(0.5);
	colors[2]=tc;
	colors[3]=tc.darken(0.5);
	colors[4]=tc.darken(0.75);

	for(int i=0;i<5;i++){
		Color c=colors[i];
		strcat(buff,",");
		c.toString(buff+strlen(buff));
	}
	strcat(buff,");\n");
	//cout<<buff<<endl;
	TNinode *n=(TNinode*)TheScene->parse_node(buff);
	if(!n)
		return 0;
	n->init();
	return n;
}

//-------------------------------------------------------------
// TNtexture *Star::texture() generate a random texture
//-------------------------------------------------------------
TNtexture *Star::texture(){
 char *ntype[]={"GRADIENT","SIMPLEX","VORONOI"};
 double offset[]={0,0.5,0.5};
 int nt=(int)(3*URAND(lastn++));
 nt=nt>2?2:nt;
 char buff[256];
 char noise_expr[128];
 sprintf(noise_expr,"noise(%s|FS|NABS|SQR|UNS|TA|RO1,0.9,8.9,0.9,0.01,2.06,1,1,0,%g,1e-6)",ntype[nt],offset[nt]);
 sprintf(buff,"Texture(\"S%d\",BORDER|S|TEX,%s,0.5,2,1,0,1,2,1,0.9,0,0,0,0)",star_id,noise_expr);
 TNtexture *nc=(TNtexture*)TheScene->parse_node(buff);
 return nc;
}
//--------------- end static values and functions ---------------
Star::Star(Orbital *m, double s, double r) : Spheroid(m,s,r)
{
	year=0;
	set_color(WHITE);
	emission=Color(1.0,1.0,1.0,1.0);
	specular=Color(1.0,1.0,1.0,1.0);
	diffuse=Color(1.0,1.0,1.0,1.0);
#ifdef DEBUG_OBJS
	printf("Star\n");
#endif
	shadows_exclude();
	temperature=0;
	settle_adapts=0;
	startype[0]=0;
	if(temps==0){
		make_temps_table();
	}
}
Star::~Star()
{
#ifdef DEBUG_OBJS
	printf("~Star\n");
#endif
}

//-------------------------------------------------------------
// Star::setRadiance()  set radiance from color
//-------------------------------------------------------------
void Star::setRadiance(Color c){
	emission=c;
	star_info(emission,&temperature,startype);
	//cout<<startype<<" "<<temperature<<endl;
}
//-------------------------------------------------------------
// Star::getStarData()  return temperature and type string
//-------------------------------------------------------------
void Star::getStarData(double *d, char *m){
	setRadiance(emission);
	*d=temperature;
	strcpy(m,startype);
}

NodeIF *Star::getInstance(int type){
    Star *star=newInstance(type&GN_TYPES);
    star->randomize();
	return star;

}
//-------------------------------------------------------------
// Star::setInstance()  generate a random instance
//-------------------------------------------------------------
NodeIF *Star::getInstance(){
	lastn=Rand()*1715;
	Star *star=newInstance();
	star->setNewViewObj(true);
	images.invalidate();
	images.makeImagelist();

	return star;
}
//-------------------------------------------------------------
// Star::setInstance()  generate a random instance
//-------------------------------------------------------------
Star *Star::newInstance(){
	return newInstance(0);
}
//-------------------------------------------------------------
// Star::setInstance()  generate a random instance
//-------------------------------------------------------------
Star *Star::newInstance(int gtype){
	Star *star;

	star=(Star *)TheScene->getPrototype(0,TN_STAR|gtype);
	star_id=lastn;
	star->setRseed(URAND(lastn++));

	double t=0,r=0;
	Color c;
	double cf;
	switch(gtype){
	default:
	case GN_RANDOM:
		random(t,r,c);
	    cf=1.2+URAND(lastn++);
		c=c.intensify(cf);
		break;
	case GN_RED_STAR:
		type(ST_RED,t,r,c);
		break;
	case GN_YELLOW_STAR:
		type(ST_YELLOW,t,r,c);
		break;
	case GN_WHITE_STAR:
		type(ST_WHITE,t,r,c);
		break;
	case GN_BLUE_STAR:
		type(ST_BLUE,t,r,c);
		break;
	}
	star->temperature=t;
	star->emission=c;
	star->size=r;

    star->children.ss();

    TNinode *img=image(c);
    Render.invalidate_textures();
    star->add_image(img);
    TNode *root=star->terrain.get_root();
    TNtexture *stex=texture();
    if(stex){
    	star->terrain.set_root(stex);
    	star->terrain.init();
    }
    else
    	cout<<"error building star texture"<<endl;

	Halo *halo=star->children++;
	halo->size=1.01*r;
	halo->ht=halo->size-r;
	halo->color1=c;
	halo->color2=c;
	halo->gradient=0.8;
	halo->density=0.9;

	Corona *outer=star->children++;
	outer->size = pow(1 + r, 2);
	outer->ht = outer->size - r;
	outer->color1 = c;
	outer->color1.set_alpha(0.8);
	outer->color2 = c.mix(Color(1, 0, 0), 0.2);
	outer->setName("outer");

	outer->setProtoValid(true);

	Corona *inner=star->children++;
	inner->size=1.1*r;
	inner->ht=inner->size-r;
	inner->color1=c.lighten(0.2);
	inner->color2=c;
	inner->setProtoValid(true);
	inner->setName("inner");

	inner->setNoiseFunction("noise.expr=noise(GRADIENT|FS|NABS|NLOD|SQR|TA|RO1,0,7,1,0.16,2.17,1,1,0,1,1e-06)");
	inner->applyNoiseFunction();

    star->setProtoValid(true);
    star->setRadiance(star->emission);
    star->setName(star->startype);

    // size was changed from the prototype's value (1) above. Push the new
    // radius into the maps now (Planet/Asteroid::newInstance do the same);
    // otherwise the star and its shells render with the prototype geometry
    // until the first adapt_object() calls set_geometry().
    star->set_geometry();
    // The first adapt after a new system is generated leaves the star map
    // incomplete (galaxy stars show through until a move/rebuild re-adapts it).
    // Force a few extra map adapts at the current view to let it converge.
    star->settle_adapts=3;
    star->children.ss();
    Spheroid *shell;
    while((shell=(Spheroid*)star->children++))
    	shell->set_geometry();
    return star;
}



double Star::max_height(){
	return 1e-10;
}
//-------------------------------------------------------------
// Star::get_vars()  reserve interactive variables
//-------------------------------------------------------------
void Star::get_vars()
{
	Spheroid::get_vars();
	if(exprs.get_local("emission",Td))
		emission=Td.c;
	else
		emission=Color(1,1,1,1);
	if(exprs.get_local("specular",Td))
		specular=Td.c;
	else
		specular=Color(1,1,1,1);
	if(exprs.get_local("diffuse",Td))
		diffuse=Td.c;
	else
		diffuse=Color(1,1,1,1);
	setRadiance(emission);
	exprs.set_var("temperature",temperature);
}

//-------------------------------------------------------------
// Star::set_vars() set variables
//-------------------------------------------------------------
void Star::set_vars()
{
	Spheroid::set_vars();
    CSET("specular",specular,Color(1.0,1.0,0.9,1.0));
    CSET("diffuse",diffuse,Color(1.0,1.0,0.9,1.0));
    CSET("emission",emission,Color(1.0,1.0,0.9,1.0));
}

//-------------------------------------------------------------
// Star::set_lighting() set lighting
//-------------------------------------------------------------
void Star::set_lighting(){
    if(map)
		 map->lighting=0;
}

//-------------------------------------------------------------
// Star::set_lights() set lights
//-------------------------------------------------------------
void Star::set_lights()
{
	Point pv;

	if(!local_group())
		return;

	Light *l=Lights.newLight();

	if(!l)
		return;

	l->size=size;
	if(isEnabled())
		l->enable();
	else
		l->disable();
	set_ref();

	TheScene->pushMatrix();

	setMatrix();
	set_point();

	//cout<<"Star::set_lights:"<<TheView->xoffset.x<<endl;

	l->point=point;  // 	position of light in "eye" frame

	// OGL will set position of light from current state of ModelMatrix

	l->setPosition(Point(0,0,0));

	TheScene->popMatrix();

   // double intensity=emission.alpha();
    double intensity=temperature;
	l->setIntensity(intensity);

	l->Diffuse=diffuse;
	l->Specular=specular;
	l->color=emission;
	l->diffuse=diffuse.alpha();//*l->intensity;
	l->specular=specular.alpha();//*l->intensity;//0.2;
	if(map)
		map->lighting=0;
}

//-------------------------------------------------------------
// Star::map_color()   modulate render color
//-------------------------------------------------------------
void Star::map_color(MapData* d,Color &c)
{
	if(!d->colors()){
	     c=emission;
	     c.set_alpha(1.0);
	}
}
//-------------------------------------------------------------
// Star::setProgram() set shader program;
//-------------------------------------------------------------
bool Star::setProgram(){

	pushSeed();
	char frag_shader[128]="star.frag";
	char vert_shader[128]="star.vert";
	char defs[128]="";
	GLSLMgr::setDefString(defs);

	TerrainProperties *tp=map->tp;
	tp->initProgram();

	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	GLSLVarMgr vars;

	set_wscale();

 	tp->setProgram();

	Point p=point.mm(TheScene->invViewMatrix);
	p=p.mm(TheScene->viewMatrix);
	vars.newFloatVec("center",p.x,p.y,p.z);
	vars.newFloatVar("rseed",TheNoise.rseed);

	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	else
		GLSLMgr::setFBORenderPass();

	vars.setProgram(program);
	vars.loadVars();
	TheScene->setProgram();
	popSeed();

	return true;
}

//-------------------------------------------------------------
// Star::render() render the object and it's children
//-------------------------------------------------------------
void Star::render() {
	if (!isEnabled())
		return;

	if (included()) {
		ValueList<Object3D*> back;
		ValueList<Object3D*> front;

		Object3D *obj;
		children.ss();
		while ((obj = children++)) {
			if (obj->type() == ID_HALO)
				front.add(obj);
			else if (obj->type() == ID_CORONA) {
				Corona *corona = obj;
				if (corona->internal || (TheScene->viewobj != this))
					front.add(obj);
				else
					back.add(obj);
			}
		}
		set_ref();

		if (back.size > 0) {
			back.sort();
			back.se();
			while ((obj = back--)) {
				obj->render();
			}
		}
		TheScene->pushMatrix();
		set_tilt();
		set_rotation();
		setMatrix();
		render_object();
		TheScene->popMatrix();

		if (front.size > 0) {
			front.sort();
			front.ss();
			while ((obj = front++)) {
				obj->render();
			}
		}
	}
}

//-------------------------------------------------------------
// Star::render_object()   object level render
//-------------------------------------------------------------
void Star::render_object()
{

 	first=1;
 	pushSeed();
	show_render_state(this);
	if(TheScene->adapt_mode())
		map->render();
	else {
		Raster.init_lights(map->lighting);
		terrain.init_render();
		map->render();
	}
	popSeed();
}

//-------------------------------------------------------------
// Star::force_adapt() / adapt_object()
// settle_adapts>0 forces Map::adapt() to run (ADAPT_NEEDED) even when the
// view hasn't moved.
// (force_adapt() is evaluated more than once per Map::adapt(), so the
// counter is decremented in adapt_object(), not here.)
//-------------------------------------------------------------
bool Star::force_adapt()
{
	if(settle_adapts>0)
		return true;
	return Spheroid::force_adapt();
}
void Star::adapt_object()
{
	bool settling=settle_adapts>0;
	Spheroid::adapt_object();
	if(settling){
		settle_adapts--;
		if(settle_adapts>0)
			Adapt.set_more_cycles(1);  // keep moved() set so the next frame adapts too
	}
}

//-------------------------------------------------------------
// Star::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Star::adapt_pass()
{
	return Spheroid::adapt_pass();
}

//-------------------------------------------------------------
// Star::render_pass() select for scene pass
//-------------------------------------------------------------
int Star::render_pass()
{
	clr_selected();

    if(!local_group() || offscreen() || !isEnabled())
		return 0;
    if(TheScene->viewobj==this)
		clear_pass(FG0);
	else if(local_group())
		clear_pass(BG3);
	//else
	//	clear_pass(BG4);
    return selected();
}

//************************************************************
// Planetoid class (moons & planets)
//************************************************************
Planetoid::Planetoid(Orbital *m, double s, double r) :
	Spheroid(m,s,r)
{
	ocean=0;

	ocean_level=0;

	ocean_state=def_ocean_state;
	ocean_auto=false;
	terrain_type=GN_ROCKY;

	fog_color=def_fog_color;
	fog_glow=def_fog_glow;
	fog_value=def_fog_value;
	fog_vmax=def_fog_vmax;
	fog_vmin=def_fog_vmin;
	fog_max=def_fog_max;
	fog_min=def_fog_min;

	temperature=100;
	surface_temp=0;
	season_factor=0.5;
	heat_factor=0.5;
	temp_factor=0.1;
	last_dt=0;
	last_temp=0;
	seasonal=true;

#ifdef DEBUG_BASE_OBJS
	printf("Planetoid\n");
#endif
}
Planetoid::~Planetoid()
{
#ifdef DEBUG_BASE_OBJS
	printf("  ~Planetoid\n");
#endif
}

void Planetoid::setOcean(OceanState *s){
	char str[1024];
	str[0]=0;
	s->valueString(str);
	OceanState *state=TheScene->parse_node(str);
	if(ocean)
		delete ocean;
	ocean=state;
	ocean->setOceanExpr();
	//cout<<"setOcean:"<<ocean<<" "<<str<<endl;
}

OceanState *Planetoid::getOcean() {
	return ocean;
}


void Planetoid::setOceanExpr(char *expr){
	if(!water())
		return;
	ocean->setOceanFunction(expr);
}

void Planetoid::setOceanExpr(){
  if(water()) {
	  TNvar *var=exprs.getVar((char*)"ocean.expr");
	  if(!var)
		  getOceanExpr();
	  else{
	  	var->setExpr(ocean->getOceanExpr());
	 	var->applyExpr();
	  }
  } else
	  exprs.hide_var("ocean.expr");
}

void Planetoid::getOceanExpr(){
	TNvar *var=exprs.getVar((char*)"ocean.expr");
	if(!var){
		var=addExprVar("ocean.expr",ocean->getOceanExpr());
		var->eval();
	}
	else{
		char buff[512]={0};
		var->eval();
		var->valueString(buff);
		ocean->setOceanFunction(buff);
	}
	if(water()){
		TNwater *tnode=terrain.getChild(ID_WATER);
		if(tnode)
			tnode->getNoiseExprs(ocean);
		else
			cout<<"error getting water node"<<endl;
	}
}
#define ODEF OceanState::oceanTypes[OceanState::Types::H2O]

//-------------------------------------------------------------
// get_vars()  reserve interactive variables
//-------------------------------------------------------------
#define MDGET(name,value,u) if(exprs.get_local(name,Td)) if(water()) ocean->value=Td.s/u
#define MVGET(name,value) if(exprs.get_local(name,Td)) if(water())ocean->value=Td.s
#define MCGET(name,value) if(exprs.get_local(name,Td)) if(water())ocean->value=Td.c
#define MNGET(name,value) if(exprs.get_local(name,Td)) if(water())strncpy(ocean->value,Td.string,maxstr)

void Planetoid::get_ocean_vars()
{
	getOceanExpr();
	cout<<"get ocean vars:"<<name()<<" have water:"<<water()<<endl;

//	if(exprs.get_local("water.level",Td))
//		ocean_level=Td.s;
//	else
	if(exprs.get_local("ocean.level",Td))
		ocean_level=Td.s;
	else
		ocean_level=0;
	VGET("ocean.state",ocean_state,def_ocean_state);
	VGET("ocean.auto",ocean_auto,def_ocean_auto);

	MNGET("ocean.name",name_str);
	MVGET("ocean.rseed",rseed);

	MVGET("ocean.solid",solid->temp);
	MVGET("ocean.liquid",liquid->temp);
	MVGET("ocean.solid.trans",solid->trans_temp);
	MVGET("ocean.liquid.trans",liquid->trans_temp);

	MCGET("water.color1",liquid->color1);
	MCGET("water.color2",liquid->color2);
	MDGET("water.clarity",liquid->clarity,FEET);
	MVGET("water.mix",liquid->mix);
	MVGET("water.albedo",liquid->specular);
	MVGET("water.shine",liquid->shine);
	MVGET("water.volatility",liquid->volatility);

	MCGET("ocean.liquid.color1",liquid->color1);
	MCGET("ocean.liquid.color2",liquid->color2);
	MDGET("ocean.liquid.clarity",liquid->clarity,FEET);
	MVGET("ocean.liquid.mix",liquid->mix);
	MVGET("ocean.liquid.albedo",liquid->specular);
	MVGET("ocean.liquid.shine",liquid->shine);
	MVGET("ocean.liquid.volatility",liquid->volatility);

	MCGET("ocean.solid.color1",solid->color1);
	MCGET("ocean.solid.color2",solid->color2);
	MDGET("ocean.solid.clarity",solid->clarity,FEET);
	MVGET("ocean.solid.mix",solid->mix);
	MVGET("ocean.solid.albedo",solid->specular);
	MVGET("ocean.solid.shine",solid->shine);
	MVGET("ocean.solid.volatility",solid->volatility);

}
#define MCSET(name,value) exprs.set_var(name,ocean->value,water()&& (ODEF->value != ocean->value))
#define MVSET(name,value) exprs.set_var(name,ocean->value,water() && (ODEF->value != ocean->value))
#define MUSET(name,value,u) { ts=exprs.set_var(name,ocean->value,water() &&(ODEF->value != ocean->value)); ts->units=u;}
#define MNSET(name,value) exprs.set_var(name,ocean->value,water())

#define WCSET(name,value) exprs.set_var(name,ocean->value,0)
#define WVSET(name,value) exprs.set_var(name,ocean->value,0)
#define WUSET(name,value,u) { ts=exprs.set_var(name,ocean->value,0); ts->units=u;}

void Planetoid::set_ocean_vars(){

	setOceanExpr();

	WCSET("water.color1",liquid->color1);
	WCSET("water.color2",liquid->color2);
	WVSET("water.clarity",liquid->clarity);
	WVSET("water.mix",liquid->mix);
	WVSET("water.albedo",liquid->specular);
	WVSET("water.shine",liquid->shine);
	WVSET("water.volatility",liquid->volatility);
	WVSET("water.level",liquid->shine);
	WVSET("water.reflectivity",liquid->shine);

	VSET("ocean.state",ocean_state,def_ocean_state);
	VSET("ocean.auto",ocean_auto,def_ocean_auto);
	USET("ocean.level",ocean_level,0,"ft");

	MVSET("ocean.rseed",rseed);

	MVSET("ocean.solid",solid->temp);
	MVSET("ocean.liquid",liquid->temp);
	MVSET("ocean.solid.trans",solid->trans_temp);
	MVSET("ocean.liquid.trans",liquid->trans_temp);

	MCSET("ocean.liquid.color1",liquid->color1);
	MCSET("ocean.liquid.color2",liquid->color2);
	MVSET("ocean.liquid.mix",liquid->mix);
	MVSET("ocean.liquid.albedo",liquid->specular);
	MVSET("ocean.liquid.shine",liquid->shine);
	MVSET("ocean.liquid.volatility",liquid->volatility);
	MUSET("ocean.liquid.clarity",liquid->clarity*FEET,"ft");

    MCSET("ocean.solid.color1",solid->color1);
    MCSET("ocean.solid.color2",solid->color2);
	MUSET("ocean.solid.clarity",solid->clarity*FEET,"ft");
	MVSET("ocean.solid.mix",solid->mix);
	MVSET("ocean.solid.albedo",solid->specular);
	MVSET("ocean.solid.shine",solid->shine);
	MVSET("ocean.solid.volatility",solid->volatility);

}

void Planetoid::get_vars()
{
	Spheroid::get_vars();
	checkForOcean();
	if(ocean==0)
		setOcean(ODEF);
    if(water())
		get_ocean_vars();

	VGET("season.factor",season_factor,def_season_factor);
	VGET("temp.factor",temp_factor,def_temp_factor);
	VGET("season.enable",seasonal,true);

	VGET("fog.value",fog_value,def_fog_value);
	VGET("fog.glow",fog_glow,def_fog_glow);
	if(exprs.get_local("fog.color",Td)){
		fog_color=Td.c;
		fog_value=fog_color.alpha();
		fog_color.set_alpha(1.0);
	}
	VGET("fog.min",fog_min,def_fog_min);
	VGET("fog.max",fog_max,def_fog_max);
	VGET("fog.vmin",fog_vmin,def_fog_vmin);
	VGET("fog.vmax",fog_vmax,def_fog_vmax);
}

//-------------------------------------------------------------
// Planetoid::set_vars() set common variables
//-------------------------------------------------------------

void Planetoid::set_vars()
{
    Spheroid::set_vars();
	checkForOcean();

	set_ocean_vars();

	VSET("season.factor",season_factor,def_season_factor);
	VSET("temp.factor",temp_factor,def_temp_factor);
	VSET("season.enable",seasonal,true);

	CSET("fog.color",fog_color,def_fog_color);
	VSET("fog.value",fog_value,def_fog_value);
	VSET("fog.glow",fog_glow,def_fog_glow);

	USET("fog.min",fog_min,def_fog_min,"ft");
	USET("fog.max",fog_max,def_fog_max,"ft");
	USET("fog.vmin",fog_vmin,def_fog_vmin,"ft");
	USET("fog.vmax",fog_vmax,def_fog_vmax,"ft");

}
//-------------------------------------------------------------
// Planetoid::setProgram() set shader program;
//-------------------------------------------------------------
bool Planetoid::setProgram(){
	TerrainProperties *tp=map->tp;

	char defs[512]="";
	if(Render.lighting())
		sprintf(defs+strlen(defs),"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),Lights.size);
	else
		sprintf(defs+strlen(defs),"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),0);
    bool do_shadows=Raster.shadows() && Raster.twilight();
	// analytic_shadows: only the view object is in the shadow map (shadow_pass)
	bool map_shadows=analytic_shadows?TheScene->viewobj==this:(Raster.farview()||TheScene->viewobj==this);
	if(do_shadows && !TheScene->light_view()&& !TheScene->test_view() && map_shadows){
		sprintf(defs+strlen(defs),"#define SHADOWS\n");
	}
	if(Raster.hdr())
		sprintf(defs+strlen(defs),"#define HDR\n");
	if(TheScene->viewobj==this)
	    sprintf(defs+strlen(defs),"#define VIEWOBJ\n");
	if(Render.geometry() && tp->has_geometry())
		sprintf(defs+strlen(defs),"#define TESSLVL %d\n",Map::tessLevel());

	if(TheScene->enable_contours)
		sprintf(defs+strlen(defs),"#define CONTOURS\n");
	if(TheScene->enable_grid)
		sprintf(defs+strlen(defs),"#define GRID\n");
	// ring shadow and eclipses (analytic_shadows)
	analyticShadowDefs(this,defs);

	double twilite_min=-0.2;
	double twilite_max=0.2;
	double twilite_dph=0.1;
	float haze_zfar = 0.0;
	float haze_grad = 0.5;
	Color haze(1,1,1);
	double sky_alpha = 0.8*Raster.sky_alpha;

	Sky *sky=get_sky();
	if(sky){
		twilite_min=sky->twilite_min;
		twilite_max=sky->twilite_max;
		twilite_dph=sky->twilite_dph;
	}
	double clarity=0;
	if(water()){
		clarity=ocean->liquid->clarity;
		//if(TheScene->viewobj!=this || TheScene->viewtype !=SURFACE)
		//	clarity*=2;
	}
	GLSLMgr::setDefString(defs);

	//GLSLMgr::init3DNoiseTexture();
	tp->initProgram();
	set_wscale();
	int tl=1; // tesslevel
	if(Render.geometry() && tp->has_geometry()){
		GLSLMgr::input_type=GL_TRIANGLES;
		//GLSLMgr::output_type=GL_TRIANGLE_STRIP_ADJACENCY; // this also works without any code changes
		GLSLMgr::output_type=GL_TRIANGLE_STRIP;
		addNoiseDP();
		GLSLMgr::loadProgram("planetoid.gs.vert","planetoid.frag","planetoid_indexed.geom");
	}
	else{
		addNoiseDP();
		GLSLMgr::loadProgram("planetoid.vert","planetoid.frag");
	}
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	GLSLVarMgr vars;
	shadow_intensity=shadow_color.alpha();
	if(TheScene->inside_sky())
		shadow_intensity*=lerp(Raster.ldp,-1,0,shadow_intensity,1);
	Point p=point.mm(TheScene->invViewMatrix);
	vars.newFloatVec("object",p.x,p.y,p.z); // global
	p=p.mm(TheScene->viewMatrix);
	vars.newFloatVec("center",p.x,p.y,p.z);
	vars.newFloatVec("Diffuse",diffuse.red(),diffuse.green(),diffuse.blue(),diffuse.alpha());
	vars.newFloatVec("Shadow",shadow_color.red(),shadow_color.green(),shadow_color.blue(),shadow_intensity);
	vars.newBoolVar("lighting",Render.lighting());
	vars.newFloatVar("sky_alpha",sky_alpha);
    vars.newFloatVar("haze_zfar",haze_zfar);
    vars.newFloatVar("haze_grad",haze_grad);
	vars.newFloatVar("fog_vmin",fog_vmin);
	vars.newFloatVar("fog_vmax",fog_vmax);
	vars.newFloatVar("fog_znear",fog_min);
	vars.newFloatVar("fog_zfar",fog_max);
	vars.newFloatVar("rseed",rseed);

	double glow=TheScene->viewobj==this?1:2;
	vars.newFloatVar("glow",glow);

	vars.newFloatVar("nscale",shadow_color.alpha());

    vars.newFloatVec("Haze",haze.red(),haze.green(),haze.blue(),haze.alpha());

	vars.newFloatVar("twilite_min",twilite_min);
	vars.newFloatVar("twilite_max",twilite_max);
	vars.newFloatVar("twilite_dph",twilite_dph);
	Sky::setSunVars(vars,sky);   // sunrise/sunset reddening (sunlight.h)

	vars.newFloatVar("hdr_min",Raster.hdr_min);
	vars.newFloatVar("hdr_max",Raster.hdr_max);
	Point pv=TheScene->xpoint;
	vars.newFloatVec("pv",pv.x,pv.y,pv.z);
	if(TheScene->enable_contours){
		Color c = TheScene->contour_color;
		vars.newFloatVec("contour_color",c.red(),c.green(),c.blue(),1.0);
		vars.newFloatVar("contour_spacing",TheScene->contour_spacing);
	}
	if(TheScene->enable_grid){
		Color c = TheScene->phi_color;
		vars.newFloatVec("phi_color",c.red(),c.green(),c.blue(),1.0);
		c = TheScene->theta_color;
		vars.newFloatVec("theta_color",c.red(),c.green(),c.blue(),1.0);
		vars.newFloatVar("grid_spacing",TheScene->grid_spacing*MILES/RPD/size);
	}
	if(water()){
		Color c=ocean->liquid->color1;
		vars.newFloatVec("WaterColor1",c.red(),c.green(),c.blue(),c.alpha());
		c=ocean->liquid->color2;
		vars.newFloatVec("WaterColor2",c.red(),c.green(),c.blue(),c.alpha());
		c=ocean->solid->color1;
		vars.newFloatVec("IceColor1",c.red(),c.green(),c.blue(),c.alpha());
		c=ocean->solid->color2;
		vars.newFloatVec("IceColor2",c.red(),c.green(),c.blue(),c.alpha());

		vars.newFloatVar("ice_clarity",ocean->solid->clarity*FEET);
		vars.newFloatVar("water_clarity",clarity*FEET);

		vars.newFloatVar("water_shine",ocean->liquid->shine);
		vars.newFloatVar("ice_shine",ocean->solid->shine);
		vars.newFloatVar("water_specular",ocean->liquid->specular);
		vars.newFloatVar("ice_specular",ocean->solid->specular);
	}
	vars.newFloatVar("albedo",albedo);
	vars.newFloatVar("rscale",Rscale);
	analyticShadowVars(this,vars);

	tp->setProgram();

	if(TheScene->inside_sky()){
		if(TheScene->viewobj==this)
			GLSLMgr::setFBORenderPass();
		else
			GLSLMgr::setFBOWritePass();
	}
	else{
		//GLSLMgr::pass=0;
		if(Raster.do_shaders)
			GLSLMgr::setFBOReadWritePass();
		else
			GLSLMgr::setFBORenderPass();
	}

	vars.setProgram(program);
	vars.loadVars();
	TheScene->setProgram();

	return true;
}


void Planetoid::animate(){
	Orbital::animate();
}

//-------------------------------------------------------------
// Planetoid::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Planetoid::adapt_pass()
{
	clr_selected();

    if(!local_group() || !view_group() || offscreen()|| !isEnabled())
        clear_pass(BG4);
    else{
        if(TheScene->viewobj==this)
            clear_pass(FG0);
        else
            clear_pass(BG2);
    }
    return selected();
}

//-------------------------------------------------------------
// Planetoid::render_pass() select for scene pass
//-------------------------------------------------------------
int Planetoid::render_pass()
{
	clr_selected();

    if(!local_group() || offscreen()|| !isEnabled())
		return 0;
	if(view_group() || near_group()){
		if(TheScene->viewobj==this/* || TheScene->orbital_view()*/)
			select_pass(FG0);
		else
			clear_pass(BG2);
		}
	else
		clear_pass(BG3);
	if(selected() && map->visbumps() && Render.bumps())
	    Raster.set_bumptexs(1);

    return selected();
}

//-------------------------------------------------------------
// Planetoid::shadow_pass() select for scene pass
//-------------------------------------------------------------
int Planetoid::shadow_pass()
{
	clr_selected();

    if(!view_group())
		return 0;
	if(TheScene->viewobj==this)
		select_pass(FGS);
	else if(type()==ID_MOON || type()==ID_PLANET){
		if(analytic_shadows)  // eclipses are computed in the shaders
			return 0;
		Planetoid *parent=(Planetoid*)getParent();
		if(TheScene->viewobj==parent){
			//if(TheScene->radius>0.5*orbit_radius)
			//	select_pass(FGS);
			//else
				select_pass(BGS);
			//cout << "radius:"<<orbit_radius<<" Scene radius:"<<TheScene->radius<<endl;
		}
		else
			select_pass(BGS);
	}
	else
		select_pass(FGS);
    return selected();
}

//-------------------------------------------------------------
// Planetoid::render() render the object and it's children
//-------------------------------------------------------------
void Planetoid::render() {
	if (!isEnabled())
		return;
	LinkedList<Object3D*> inlist;
	LinkedList<Object3D*> outlist;
	LinkedList<Object3D*> shells;

	Object3D *obj;
	children.ss();

	while ((obj = children++)) {
		if(!obj->included())
			continue;
		shells.add(obj);
	}
	shells.ss();

	while ((obj = shells++)) {
		if (obj->inside() && TheScene->viewobj == this)
			inlist.add(obj);
		else
			outlist.add(obj);
	}

	ValueList<Object3D*> insiders(inlist);
	ValueList<Object3D*> outsiders(outlist);

	set_ref();

	if (included()) {
		TheScene->pushMatrix();
		set_tilt();
		set_rotation();
		setMatrix();
		render_object();
		TheScene->popMatrix();
		if (!isViewobj()){
			TheScene->set_frontside();
			//Orbital::render(); // render children
			if (outsiders.size > 0) {
				outsiders.ss();
				while ((obj = outsiders++)) { // front-to-back
					TheScene->pushMatrix();
					obj->render();
					TheScene->popMatrix();
				}
			}
			return;
		}
	}
	if (isViewobj()) {
		TheScene->set_backside();
		if (insiders.size > 0) {
			// sort objects by radius
			insiders.se();
			while ((obj = insiders--)) { // back-to-front
				TheScene->pushMatrix();
				obj->render();
				TheScene->popMatrix();
			}
		}
		TheScene->set_frontside();
		if (outsiders.size > 0) {
			outsiders.ss();
			while ((obj = outsiders++)) { // front-to-back
				TheScene->pushMatrix();
				obj->render();
				TheScene->popMatrix();
			}
		}
	} else
		Orbital::render(); // render children
}

//-------------------------------------------------------------
// Planetoid::init_render()   render setup
//-------------------------------------------------------------
void Planetoid::init_render()
{
	visit(&Object3D::init_render);

 	if(!isEnabled())
 		return;
	checkForOcean();
 	double dp=0;
	double dpmin=1,dpmax=-1;
	Raster.blend_factor=Raster.darken_factor=0;

	if(TheScene->viewobj==this){
		Point lp;
		Point vp=TheScene->vpoint;
		for(int i=0;i<Lights.numLights();i++){
			Point c=point.mm(TheScene->invViewMatrix);
			Point cv=vp-c;
			cv=cv.normalize();
		    Point l=Lights[i]->point.mm(TheScene->invViewMatrix);
		    Point cl=l-c;
		    cl=cl.normalize();
			double dpl=-cv.dot(cl);
			dpmax=dpl>dpmax?dpl:dpmax;
			dpmin=dpl<dpmin?dpl:dpmin;
		}
		if(dpmin<=0 && dpmax<=0)
			dp=dpmax;
		else
			dp=dpmin;

		Raster.set_ldp(dp);
		if(!TheScene->inside_sky()){
			Raster.haze_value=0;
			double f=rampstep(def_twilite_max,def_twilite_min,dp,0,def_twilite_value);
			Raster.blend_factor=f;
			Raster.darken_factor=def_twilite_value*f;
		}
	}

 	glDisable(GL_FOG);

 	// Sky.init_render sets Raster.sky_color and Raster.twilite_color

	//if(TheScene->viewobj==this)
  	//	Raster.sky_color=shadow_color;

	Raster.shadow_value=shadow_color.alpha();
 	Raster.shadow_color=shadow_color;
 	Raster.shadow_color.set_alpha(1);

    double clarity=0;// set water factors
 	if(water()){
		clarity=ocean->liquid->clarity;
		//if(TheScene->viewobj!=this || TheScene->viewtype !=SURFACE)
		//	clarity*=2;
		Raster.water_clarity=clarity*FEET;
		Raster.water_mix=ocean->liquid->mix;
		Raster.ice_clarity=ocean->solid->clarity*FEET;
		Raster.ice_mix=ocean->solid->mix;
 	}
	Td.clarity=clarity;
    // set fog factors

	Raster.fog_value=0;

	double df=sqrt(Raster.darken_factor);
	if(fog_value){
		Color c=fog_color;
		c=c.darken((1-fog_glow)*Raster.darken_factor);
		Raster.modulate(c);
		Raster.fog_min=fog_min;
		Raster.fog_max=fog_max;
		Raster.fog_vmin=fog_vmin;
		Raster.fog_vmax=fog_vmax;
		Raster.fog_value=fog_value;
		Raster.fog_color=c;
	}
	else
		Raster.fog_value=0;
}

//-------------------------------------------------------------
// Planetoid::adapt_object()   adapt setup
//-------------------------------------------------------------

void Planetoid::adapt_object()
{
	if(!isEnabled())
		return;

	checkForOcean();
	calcAveTemperature();
	Tave=temperature;
	Tsol=ocean->solid->temp;
	Tgas=ocean->liquid->temp;

	double p=TheScene->phi;
	Phi=TheScene->phi;
	Theta=TheScene->theta;

	debug_temp=DEBUG_TEMP;
	double t=calcLocalTemperature(false);

	surface_temp=t;  // K

    double dt=fabs(last_temp-surface_temp);
    setDateString();
	if(seasonal && water() && dt>1){
		if(debug_temp>0){
			char date[256]={0};
			getDateString(date);
			cout<<"rebuild "<<date<<" "<<t<<" "<<last_temp<<" "<<dt<<endl;
		}
		invalidate();
		TheScene->set_changed_detail();
		TheScene->rebuild();
		last_temp=surface_temp;
	}
	debug_temp=0;

	Raster.frozen=ocean_state==SOLID?true:false;
    if(water()){
		Td.clarity=ocean->liquid->clarity*FEET;
		Raster.sea_level=ocean_level;
		Raster.water_color1=ocean->liquid->color1;
		Raster.water_color2=ocean->liquid->color2;
		Raster.water_clarity=Td.clarity;

		Raster.ice_color1=ocean->solid->color1;
		Raster.ice_color2=ocean->solid->color2;
		Raster.ice_clarity=ocean->solid->clarity*FEET;
    }
    Spheroid::adapt_object();
}


//-------------------------------------------------------------
// Planetoid::render_object()   object level render
//-------------------------------------------------------------
void Planetoid::render_object()
{
	if(!isEnabled())
		return;

 	first=1;
	set_lighting();
	Raster.init_lights(1);
	show_render_state(this);
	Temp=surface_temp;

    if(TheScene->bgpass==BG4){
		map->set_mask(1);
		Color c=Raster.blend_color;
	    glColor4d(c.red(),c.green(),c.blue(),1);
		map->render_as_point();
		//map->render_zvals();
	    map->set_mask(0);
	}
	else /*if(water())*/{
		if(water()){
			Raster.sea_level=ocean_level;
			Color c= ocean->solid->color1;
			Raster.modulate(c);
			c.set_alpha(ocean->solid->color1.alpha());
			Raster.ice_color1=c;
			c=ocean->solid->color2;
			Raster.modulate(c);
			Raster.ice_color2=c;
			c=ocean->liquid->color1;
			Raster.modulate(c);
			c.set_alpha(ocean->liquid->color1.alpha());
			Raster.water_color1=c;
			c=ocean->liquid->color2;
			Raster.modulate(c);
			Raster.water_color2=c;
		}
		Spheroid::render_object();
	}

}

//-------------------------------------------------------------
// Planetoid::set_surface() set properties
//-------------------------------------------------------------
void Planetoid::set_surface(TerrainData &data)
{
	Spheroid::set_surface(data);
	if(data.type()==WATER){
		Temp=calcLocalTemperature(true);
		if(ocean_auto){
			data.ocean=oceanState();
		}
		else{
			data.ocean=ocean_state==SOLID?2:1;
		}
	}
	else{
		data.ocean=0;
	}
}

//-------------------------------------------------------------
// Planetoid::map_color()   modulate render color
//-------------------------------------------------------------
void Planetoid::map_color(MapData*d,Color &c)
{
	if(!terrain.get_root())
		c=color();

	static Point sv;
	static double a=0;
	static double wf=1;

	if(first){
		if(TheScene->viewobj==this)
			wf=rampstep(0,TheScene->maxht,TheScene->height,0.0,1);
		else
			wf=1;
 		sv=Lights[0]->point.mm(TheScene->invViewMatrix);
		sv=sv.normalize();
		a=1-Raster.sky_color.alpha();
		a=sqrt(a);
    	if(TheScene->viewobj==this)
        	Raster.shadow_darkness=1;
    	else
        	Raster.shadow_darkness=rampstep(0,1,Raster.sky_color.alpha(),1,0.7);
		first=0;
	}

	if(Raster.surface==2){ // affects orbital view only
		double g;
		double h=d->ocean();
		Color c1,c2;
        if(h>1.5){
        	c1=Raster.ice_color1;
        	c2=Raster.ice_color2;
        	g=Raster.ice_clarity;
        }
        else{
        	c1=Raster.water_color1;
        	c2=Raster.water_color2;
        	g=Raster.water_clarity;
        }
		double f=rampstep(0,g,d->depth(),0,wf);
		double alpha=c2.alpha()*(1-f)+c2.alpha()*f;
		if(TheScene->viewtype==ORBITAL && h>1.5)
			c=c2*(1-f)+c1*f;
		else{
			c=c1*(1-f)+c2*f;
	       	if(h<1){
				double df=pow(1-h,0.25);
				c=c.darken(0.2*df);
	       	}
		}
		c.set_alpha(alpha);
	}
	if(TheScene->viewobj==this)
		return;
	if(TheScene->bgpass==BG4)
		return;

 	if(TheScene->inside_sky()){
		Point p=d->mpoint();
		double dp=sv.dot(p)/p.length();
		double f=rampstep(0.2,1,dp,a,1);
		c.set_alpha(f);
	}
}

void Planetoid::set_lights(){
	if(TheScene->adapt_mode()){
		set_tod();
	}
}
void Planetoid::set_tod(){
	Point light_point=Lights[0]->point.mm(TheScene->InvModelMatrix.values());
	Point ls=light_point.spherical();
	light_theta=ls.y;
}
//-------------------------------------------------------------
// Planetoid::set_lighting()  set light attributes
//-------------------------------------------------------------
void Planetoid::set_lighting(){
    Orbital::set_lighting();
    Lights.setAttenuation(point);
    if(water()){
		Raster.water_shine=ocean->liquid->shine;
		Raster.water_specular=ocean->liquid->specular;
		Raster.ice_shine=ocean->solid->shine;
		Raster.ice_specular=ocean->solid->specular;
    }
	Lights.modDiffuse(Raster.sky_color);
	// Legacy twilight tint: adds Raster.blend_color (= the Sky's Twilite
	// color) into the lights' SPECULAR color. That's what colored the sun's
	// glint on water (auximage.frag uses gl_LightSource.specular) cyan/red
	// with the Twilite setting. When the physically based reddening is on
	// (Sky Redden > 0, sunTint()/sunCoreTint() in sunlight.h) the glint gets
	// its color from the sun's elevation instead, so leave specular as the
	// plain light color (modSpecular with a zero-alpha color adds nothing).
	Sky *sky=get_sky();
	if(sky && sky->isEnabled() && sky->redden>0)
		Lights.modSpecular(Color(0,0,0,0));
	else
		Lights.modSpecular(Raster.blend_color);
}

//-------------------------------------------------------------
// Planetoid::tilt_bias() get seasonal light variation
//-------------------------------------------------------------
double Planetoid::tilt_bias(){
	double a=orbit_angle;
	if(type()==ID_MOON)
		a=((Planetoid *)getParent())->orbit_angle;
	return season_factor*RPD*tilt*cos(RPD*(a));
}

bool Planetoid::tidalLocked(){
	double f=day/year/24;
	if(fabs(1-f)<1e-4)
		return true;
	return false;
}
void Planetoid::setTidalLocked(){
	year=day/24;
	rot_phase=0;
}

static char date[256]={0};
void Planetoid::getDateString(char *s){
	strcpy(s,date);
}
//-------------------------------------------------------------
// Planetoid::getDate() get date string
//-------------------------------------------------------------
void Planetoid::setDateString(){
	static char *months[]={"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
	double angle=orbit_angle;
	if(type()==ID_MOON)
		orbit_angle=((Planetoid *)getParent())->orbit_angle;
	angle/=360;
	double month=fmod(angle*12,12);
	double day=(angle*360-((int)month)*30)+1;
	double dt=calc_delt();
	tod=dt;
	double dd=-dt*24;
	//double dd=fabs(dt*24);
	char *locked=tidalLocked()?"L":" ";

    char *apm=fabs(dd)<12?"AM":"PM";
    int dap=fabs(dd);
    int min=60*(fabs(dd)-dap);
    dap=dap>12?dap-12:dap;

	sprintf(date,"%-3s %-2d %2d:%02d %s %s",months[(int)month],(int)day,dap,min,apm,locked);
}

//-------------------------------------------------------------
// Planetoid::getDate() get temperature string
//-------------------------------------------------------------
void Planetoid::getTempString(char *s){
	double at=temperature;//getTemperature();
	double lt=surface_temp;//getTemperature();
	int tmode=TheScene->tempmode();
	switch(tmode){
	case 0:
		sprintf(s,"%3.1f(%3.1f) K",at,lt);
		break;
	case 1:
		sprintf(s,"%3.1f(%3.1f) C",K2C(at),K2C(lt));
		break;
	case 2:
		sprintf(s,"%3.1f(%3.1f) F",K2F(at),K2F(lt));
		break;
	}

}

//-------------------------------------------------------------
// Planetoid::calcAveTemperature() calculate ave surface temperature
// -increases for: %green house gas, pressure, temp of star
// -decreases for: distance from star, albedo
//-------------------------------------------------------------
// data      mercury  venus   earth    mars     titan
//------------------------------------------------------------
// dist      36       67      93       141      886
// albedo    0.12     0.75    0.30     0.16     0.4
// pressure  0        92      1        0.01     1.4
// %ghg      0        96      1        95        5
// Tobs      176      475     15      -60      -179
// Tcalc     174      496     21      -42      -180
// delta     -2       21      6        18       -1
//-------------------------------------------------------------
void Planetoid::calcAveTemperature() {

	if(System::TheSystem==0){
		return;
	}
	Orbital *obj;

	heat_factor = 0;
	children.ss();
	Sky *sky = (Sky*) getChild(ID_SKY);
	if(sky)
		heat_factor=sky->getHeatCalacity();
	//cout<<" "<<heat_factor<<endl;
	//cout<<g<<endl;
	//g = 0.4 * pow(g, 0.25);
	char str[1024];
	str[0]=0;

	double radius=orbit_radius;
	if(typeValue()==ID_MOON)
		radius=((Orbital*)getParent())->orbit_radius;

	System::TheSystem->children.ss();
	temperature = 0;
	double Tp=0;
	double Tg=0;

	while ((obj = (Orbital*) System::TheSystem->children++)) {
		if (obj->type() == ID_STAR) {
			double d = radius-((Star*)obj)->size;//point.distance(obj->point);// - obj->size - size;
			double Ts = ((Star*) obj)->temperature;
			//cout<<"distance:"<<d<<endl;
			double f = 0.452; // constant relating star to planet temp
			double a = pow(1 - albedo, 0.25);
			Tp= Ts * f * a / sqrt(d);
			Tg = Tp * heat_factor; //Tp*pow(tg,0.25);
			temperature += Tp + Tg;
		}
	}

#ifdef DEBUG_AVE_TEMP
	double tc=temperature;
	double tf=tc*9.4/5.0+32;
	sprintf(str,"Temp:%-3.0f Tp:%-2.0f Tg:%-2.1f g:%f",temperature,Tp,Tg,heat_factor);
	//cout<<str<<endl;
#endif
	//cout<<"ocean state="<<ocean_state<<" temp:"<<temp<<" solid:"<<ocean_solid_temp<<" liquid:"<<ocean_liquid_temp<<endl;
}

//-------------------------------------------------------------
// Orbital::calcLocalTemperature() calculate temperature at surface
// if planet tilt exists adjusts latitude bias as a function of "season"
// - if ocean exists this function is called for every vertex to set water state
// - also called once per render pass to set texture latitude bias
// limitations:
// - doesn't work for moons (orbits planet not star)
// - doesn't work tidal locked planets (need theta dependence)
// another idea to try
// use light-normal dot product averaged over day to estimate temperature
// - for per vertex case need to sample at least 4 light vector values day phase (0,90,180,270)
// o scene->pushMatrix()
// o for each phase
//   - add/subtract calculated delta time to scene->time
//   - call scene->animate() and scene->setLights()
//   - calculate light/normal dp (add to sum)
//    * could use surface normal vs face normal
// o determine temperature from dp sum
//    * at equator sum should be ~0 at poles dp sum varies by season
//-------------------------------------------------------------
double Planetoid::calcLocalTemperature(bool w){
	double tave=temperature; // K
	double s,ds=0,f,df=1,dt,hf=1;
	double g=RPD*Phi;
	double t=tave;
	if(seasonal){
		g+=tilt_bias();
		if(tidalLocked()){
			dt=-COS(RPD*dlt()); // ~ time of day
			df=t*dt*day/year/24;
			hf=df*lerp(heat_factor,0,2.25,0.5,0);
			t+=hf;
		}
	}
	s=SIN(g);
	ds=tave*temp_factor*s*s;
	t-=ds; // C
	Sfact=K2C(t)/K2C(temperature)-1;

	Temp=t;
	if(w && ocean->ocean_expr){
		f=ocean->evalOceanFunction();
		double gf=t > ocean->liquid->temp?liquidToGas(t):1;
		t+=gf*f;
	}
	if(debug_temp>1){
		char date[256]={0};
		getDateString(date);
		cout<<date<<" A:"<<orbit_angle<<" Phi:"<<Phi<<" Ta:"<<K2C(tave)<<" f:"<<f<<" sf:"<<Sfact<<" Temp:"<<K2C(t)<<endl;
	}
	//cout<<"ocean_state="<<ocean_state<<endl;
	if(ocean_auto){
		if (t <= ocean->solid->temp)
			ocean_state = SOLID;
		else if (t <= ocean->liquid->temp)
			ocean_state = LIQUID;
		else
			ocean_state = GAS;
	}
	Raster.frozen=ocean_state==SOLID?true:false;
	Temp=t;
	return t;
}

void Planetoid::checkForOcean(){
	have_water=terrain.hasChild(ID_WATER);
}
bool Planetoid::water(){
	return have_water;
}
//-------------------------------------------------------------
// Planetoid::liquid() return true if not ocean_auto and state=liquid
//-------------------------------------------------------------
bool Planetoid::liquid(){
	int state=ocean_state;
	if(ocean_auto)
		return false;
	return state==LIQUID?true:false;
}
//-------------------------------------------------------------
// Planetoid::solid() return true if not ocean_auto and state=solid
//-------------------------------------------------------------
bool Planetoid::solid(){
	int state=ocean_state;
	if(ocean_auto)
		return false;
	return state==SOLID?true:false;
}
//-------------------------------------------------------------
// Planetoid::gas() return true if not ocean_auto and state=gas
//-------------------------------------------------------------
bool Planetoid::gas(){
	int state=ocean_state;
	if(ocean_auto)
		return false;
	return state==GAS?true:false;
}

//-------------------------------------------------------------
// Planetoid::solidToLiquid() return smooth transition between solid and liquid states (1..0)
//-------------------------------------------------------------
double Planetoid::oceanState(){
	double ds;
	double trans;
	if(Temp<ocean->liquid->temp){
		trans=ocean->solid->temp+ocean->solid->trans_temp;
		ds=smoothstep(ocean->solid->temp,trans,Temp,1.0,0)+1;
	}
	else{
		trans=ocean->liquid->temp+ocean->liquid->trans_temp;
		ds=smoothstep(Temp,ocean->liquid->temp,trans,1,0);
	}
	return ds;
}
//-------------------------------------------------------------
// Planetoid::solidToLiquid() return smooth transition between solid and liquid states (1..0)
//-------------------------------------------------------------
double Planetoid::solidToLiquid(double t){
	if(!ocean_auto){
		return ocean_state==SOLID?1:0;
	}
	Temp=t;//calcLocalTemperature(true);//Temp;//
	double trans=ocean->solid->temp+ocean->solid->trans_temp;
	double dt=smoothstep(ocean->solid->temp,trans,Temp,1.0,0);
	return dt;
}

//-------------------------------------------------------------
// Planetoid::liquidToGas() return smooth transition between liquid and gas states (0..1)
//-------------------------------------------------------------
double Planetoid::liquidToGas(double t){
	double f=0;
	if(!ocean_auto){
		return ocean_state==GAS?1:0;
	}
	if (Temp > ocean->liquid->temp){
		double trans=ocean->liquid->temp+ocean->liquid->trans_temp;
		//f=smoothstep(Temp,ocean->oceanGasTemp(),trans,0.0,1);
		f=(Temp-ocean->liquid->temp)/ocean->liquid->trans_temp;
	}
	return f;
}

double Planetoid::dlt(){
	if(Lights.numLights()==0)
		return 0;
	//double tl=light_point.spherical().x;
	double tv=Theta;//TheScene->theta;
	double dv=tv-light_theta;
	return dv;
}

//-------------------------------------------------------------
// Planetoid::calc_delt() determine (normalized) position of the sun.
//-------------------------------------------------------------
double Planetoid::calc_delt()
{
	//cout<<"last_dt:"<<last_dt<<endl;
	double dv=dlt();
	double wt=unwrap(last_dt,dv);
	double del=P360(wt)/360;
	last_dt=wt;
	return del;
}

//-------------------------------------------------------------
// Planetoid::calc_time() determine time-of-day (units=seconds).
//-------------------------------------------------------------
double Planetoid::calc_time(double t)
{
	double dt=calc_delt();
	double del=dt+t;
	double tm=del*day*3600;
	return tm;
}

//-------------------------------------------------------------
// Planetoid::set_time() set Scene time using TOD.
//-------------------------------------------------------------
void Planetoid::set_time(double t)
{
	double tm=calc_time(t)+TheScene->time;
	TheScene->ftime=tm;
	TheScene->set_time(tm);
}

//-------------------------------------------------------------
// Planetoid::set_view_info()
//-------------------------------------------------------------
void Planetoid::set_view_info()
{
	static char *hsyms[8]={"E","NE","N","NW","W","SW","S","SE"};
	if(TheScene->viewobj==this){
		double h=P360(TheView->heading);
		h=h<0?360+h:h;
		double indx=fmod(8*h/360+0.5,8.0);
		// heading 0 = E, 180 = W, 90 = N, 270=S
		//cout<<"heading:"<<TheView->heading<<" angle:"<<h<<" indx:"<<indx<<endl;
		TheView->set_vstring("%s",hsyms[(int)indx]);
	}
}


int Planetoid::planet_id=0;
int Planetoid::planet_cnt=0;
int Planetoid::moon_cnt=0;
int Planetoid::layer_cnt=0;
int Planetoid::num_layers=1;
int Planetoid::set_layers=0;
static bool use_2d_tmps=true;
static bool use_1d_tmps=false;

int Planetoid::tcount=0;
double Planetoid::planet_orbit=0;

static NameList<ImageSym*> icy_list;
static NameList<ImageSym*> rocky_list;
static NameList<ImageSym*> gassy_list;
static NameList<ImageSym*> metallic_list;      // 'M' prefix

static NameList<ImageSym*> hmaps_list;
static NameList<ImageSym*> image_list;
static NameList<ImageSym*> erode_list;
static NameList<ImageSym*> surface_list;
static std::vector<ImageSym*> reused_images;   // see embed_reused()

// "Reuse" modes pick a random previously generated image by name. With
// nothing to pick from (fresh install: empty Bitmaps folder) fall back to
// generating new images instead of indexing an empty list (crash).
// Name pickers and image creation must use the same test so they agree.
//
// A small collection makes new worlds look alike (with one saved map of a
// kind, every new world would get that map), so 2D reuse is phased in as the
// collection grows: with n saved images of a kind, an image is reused with
// probability n/(n+REUSE_RAMP) and generated new otherwise. The first worlds
// always get new images, half are reused once REUSE_RAMP are saved, and reuse
// approaches 100% as Bitmaps fills up (new images keep being added while
// Keep is on). The choice is a hash of the object's planet_id, the list and
// a salt set per generate (makeLists), so the two calls for one image (name
// picker and image creation) always agree.
#define REUSE_RAMP 10
static unsigned int reuse_salt=0;
static bool reuse2D(NameList<ImageSym*> &l){
	if(TheScene->use_tmps==NO_TMPS || l.size<=0)
		return false;
	unsigned int h=(unsigned int)Planetoid::planet_id*2654435761u ^ reuse_salt
		^ (unsigned int)(uintptr_t)&l;   // each kind of image decides separately
	h^=h>>16; h*=0x45d9f3bu; h^=h>>16; h*=0x45d9f3bu; h^=h>>16;
	return h%(unsigned int)(l.size+REUSE_RAMP) < (unsigned int)l.size;
}
static bool reuseAll(){  // metallic falls back to rocky
	return TheScene->use_tmps==ALL_TMPS
		&& rocky_list.size>0 && icy_list.size>0 && gassy_list.size>0;
}

void Planetoid::makeLists(){
	static unsigned int ngen=0;
	reused_images.clear();
	reuse_salt=(unsigned int)time(0)*2246822519u+(++ngen)*3266489917u;
	icy_list.free();
	rocky_list.free();
	metallic_list.free();
	gassy_list.free();
	hmaps_list.free();
	image_list.free();
	erode_list.free();
	surface_list.free();
	LinkedList<ImageSym *> list;
	//images.getImageInfo(TMP|SPX, list);
	images.getImageInfo(TMP|SPX, list);
	list.ss();
	ImageSym *is=0;
	char *name;
	while(is=list++){
		name=is->name();
		if(name[0]=='H')
			hmaps_list.add(is);
		else if(name[0]=='L')
			image_list.add(is);
		else if(name[0]=='I')
			icy_list.add(is);
		else if(name[0]=='G')
			gassy_list.add(is);
		else if(name[0]=='P')
			rocky_list.add(is);
		else if(name[0]=='M')
			metallic_list.add(is);
		else if(name[0]=='E')
			erode_list.add(is);
	}
	list.reset();
	images.getImageInfo(HTMAP, list);
	list.ss();
	while(is=list++){
		//erode_list.add(is);
		hmaps_list.add(is);
	}
	list.reset();
	images.getImageInfo(IMPORT, list);
	list.ss();
	while(is=list++){
		surface_list.add(is);
	}

	icy_list.sort();
	gassy_list.sort();
	rocky_list.sort();
	metallic_list.sort();
	hmaps_list.sort();
	image_list.sort();
	erode_list.sort();
	cout<<"Planetoid::makeLists()"
			<<" P:"<<rocky_list.size
			<<" I:"<<icy_list.size
			<<" G:"<<gassy_list.size
			<<" L:"<<image_list.size
			<<" H:"<<hmaps_list.size
			<<" E:"<<erode_list.size
			<<endl;
//	bands_list.ss();
//	int i=0;
//	while(is=image_list++){
//		cout<<i++<<" "<<is->name()<<endl;
//	}
}

//-------------------------------------------------------------
// Reused images: when "Reuse" picks a saved image, only its name goes into the
// Texture that uses it. The pickers below record each image they pick, and
// embed_reused() then adds its definition (the .spx text, ImageSym::istring)
// to the object being generated, as a newly generated image would be. Saved
// scenes and objects then contain the definition and VTX can rebuild the
// image if its file in Bitmaps is gone (TNimage::init), instead of depending
// on that file. The record is cleared by makeLists() at each generate.
//-------------------------------------------------------------
static char *picked(NameList<ImageSym*> &l, int index){
	ImageSym *is=l[index];
	reused_images.push_back(is);
	return is->name();
}
static void embed_reused(Orbital *orbital){
	for(size_t i=0;i<reused_images.size();i++){
		ImageSym *is=reused_images[i];
		if(!orbital || !is->istring || orbital->get_image(is->name()))
			continue;   // no definition (e.g. imported map) or already there
		std::vector<char> buff(is->istring,is->istring+strlen(is->istring)+1);
		TNinode *img=(TNinode*)TheScene->parse_node(buff.data());
		if(!img)
			continue;
		img->init();     // loads the existing file
		orbital->add_image(img);
	}
	reused_images.clear();
}

static char *getIcyTexName(){
	int index=NodeIF::r[5]*icy_list.size;
	char *name=picked(icy_list,index);
	//cout<<"Tex Name="<<name<<" index="<<index<<":"<<icy_list.size<<endl;
	return name;
}
static char *getGassyTexName(){
	int index=NodeIF::r[5]*gassy_list.size;
	char *name=picked(gassy_list,index);
	//cout<<"Tex Name="<<name<<" index="<<index<<":"<<gassy_list.size<<endl;
	return name;
}
static char *getRockyTexName(){
	int index=NodeIF::r[5]*rocky_list.size;
	char *name=picked(rocky_list,index);
	//cout<<"Tex Name="<<name<<" index="<<index<<":"<<rocky_list.size<<endl;
	return name;
}
static char *getMetallicTexName(){
    if(metallic_list.size==0) return getRockyTexName();
    int index=NodeIF::r[5]*metallic_list.size;
    return picked(metallic_list,index);
}
static char *getRandLayerTexName(){
	int index=NodeIF::r[6]*image_list.size;
	char *name=picked(image_list,index);
	//cout<<"LTex Name="<<name<<" index="<<index<<":"<<image_list.size<<endl;
	return name;
}

static char *getSurfaceTexName(){
	int index=NodeIF::r[8]*surface_list.size;
	char *name=surface_list[index]->name();
	cout<<"Surface T="<<name<<" index="<<index<<":"<<surface_list.size<<endl;
	return name;
}
static char *getRandHmapTexName(){
	int index=NodeIF::r[7]*hmaps_list.size;
	char *name=picked(hmaps_list,index);
	//cout<<"HTex Name="<<name<<" index="<<index<<":"<<hmaps_list.size<<endl;
	return name;
}
static char *getRandEmapTexName(){
	int index=NodeIF::r[7]*erode_list.size;
	char *name=picked(erode_list,index);
	//cout<<"HTex Name="<<name<<" index="<<index<<":"<<hmaps_list.size<<endl;
	return name;
}
Sky *Planetoid::newSky(int g){
	Sky *sky=Sky::newInstance(g);
	sky->size=1.05*size;
	sky->ht=sky->size-size;
	return sky;
}

TNplants *Planetoid::newPlants(int g){
	//Sky *sky=Sky::newInstance(g);
	//sky->size=1.05*size;
	//sky->ht=sky->size-size;
	return 0;
}
Ring *Planetoid::newRing(){
	Ring *ring=Ring::newInstance();
	ring->inner_radius=(1.2+0.3*r[4])*(size);
	ring->width=(0.8+0.3*s[5])*(size);
	ring->size=ring->inner_radius+ring->width;
	ring->set_geometry();
	return ring;
}

CloudLayer *Planetoid::newClouds(bool is3d){
	return newCloudLayer(is3d?GN_3D:GN_2D);
}
CloudLayer *Planetoid::newCloudLayer(int gtype){
	CloudLayer *clouds=CloudLayer::newTypeInstance(gtype);
	clouds->size=size+CloudLayer::defaultHeight(gtype)*MILES;
	clouds->ht=clouds->size-size;
	return clouds;
}
//************************************************************
// Planet class
//************************************************************
Planet::Planet(Orbital *m, double s, double r) : Planetoid(m,s,r)
{
#ifdef DEBUG_OBJS
	printf("Planet\n");
#endif
}
Planet::~Planet()
{
#ifdef DEBUG_OBJS
	printf("~Planet\n");
#endif
}

NodeIF *Planet::getInstance(NodeIF *prev,int type){
	planet_cnt++;
	Planet *planet=(Planet*)prev;
	setRseed(getRandValue());
	//lastn=getRandValue()*1234;
	setRands();
	setParent(prev->getParent());
	orbit_radius=planet->orbit_radius;
	newInstance(type&GN_TYPES);
	return this;
}

void Planet::newInstance(int gtype){
	//initInstance();
    double rs=2*s[4];
	cout<<"Planet::newInstance "<<TheScene->typeSymbol(gtype).c_str()<<" s:"<<rs<<endl;
	switch(gtype){
	default:
	case GN_RANDOM:
		if(rs<0)
			newInstance(GN_GASSY);
		else if(rs<0.15)
			newInstance(GN_ICY);
		else if(rs<0.3)
			newInstance(GN_OCEANIC);
		else if(rs<0.5)
			newInstance(GN_ROCKY);
		else if(rs<0.7)
			newInstance(GN_VOLCANIC);
		else
			newInstance(GN_CRATERED);
		return;
	case GN_GASSY:
		makeLists();
		planet_id=planet_cnt+lastn;
		size=0.03*(1+0.7*s[1]);
		newGasGiant(this,gtype);
		break;
	case GN_CRATERED:
	case GN_VOLCANIC:
	case GN_ICY:
	case GN_OCEANIC:
	case GN_ROCKY:
		makeLists();
		planet_id=planet_cnt+lastn;
		size=0.001*(0.4+10*r[1]);
		newRocky(this,gtype);
		break;
	}
	// random starting position in orbit and rotation (day) phase.
	// set here, after newRocky/newGasGiant, since newRocky's get_vars()
	// call would reset both to the prototype values (0)
	orbit_phase = 360*URAND(lastn++);
	rot_phase   = 360*URAND(lastn++);

	symmetry=1;
	set_geometry();
	//setProtoValid(true);
	setNewViewObj(true);
}

enum orbital_features{
	RND_TEXNAME,
	RND_HTEXNAME,
	RND_STEXNAME,
	RND_LTEXNAME,
	RND_ETEXNAME,
	RND_NOISEFUNC,
	RND_NOISEFUNC2,
	RND_NOISEFUNC3,
	RND_NOISEOPTS,
	RND_NOISEOPTS2,
	RND_SURFACE_GULLIES,
	RND_SURFACE_VOLCANOS,
	RND_SURFACE_RIDGES,
	RND_SURFACE_CRATERS,
	RND_SURFACE_PIMPLES,
	RND_SURFACE_DIMPLES,
	RND_SNOW,
	RND_FRACTAL,
	RND_FRACTAL_NOISE,
	RND_MOUNTAINS,
	RND_HRIDGES,
	RND_HCRATERS,
	RND_HROCKS,
	RND_HERODED,
	RND_HROUNDED,
	RND_HVORONI,
	RND_CANYONS,
	RND_CRATERS,
	RND_MIN,
	RND_HTWIST,
	RND_VOLCANOS,
	RND_BANDS,
	RND_HMAP_IMAGE,
	RND_EMAP_IMAGE,
	RND_HMAP_TEX,
	RND_HMAP_TWIST,
	RND_ERODE_TEX,
	RND_GLOBAL_TEX,
	RND_GLOBAL_NOISE,
	RND_TEX_NOISE,
	RND_GLOBAL_DUAL_TEX,
	RND_LOCAL_TEX,
	RND_SURFACE_BANDS,
	RND_ROCK_BANDS,
	RND_ROCK_TEX,
	RND_TEXTURE_S,
	RND_TEXTURE_A,
	RND_SURFACE_TEX,
	RND_LOCAL_IMAGE,
	RND_OCEAN_EXPR,
	RND_MAP,
	RND_LAYER,
	RND_LAYER_VAR,
	RND_CLOUDS_2D,
	RND_CLOUDS_3D,
	RND_CLOUDS_VOL,
	RND_GAS_BANDS,
	RND_SKY,
};
#define DESSERT_THEME     Color(0.9,0.8,0.7),Color(0.9,0.82,0.68),Color(0.62,0.52,0.44),Color(1,0.9,0.64)
#define DRK_BROWN_THEME   Color(0,0,0),Color(0.675,0.4,0.1),Color(1,0.875,0.275),Color(0.4,0.251,0.1)
#define LGT_BROWN_THEME   Color(0,0,0),Color(1,0.529,0),Color(1,0.863,0.635),Color(0.655,0.471,0.024)
#define GRAY_THEME        Color(0,0,0),Color(0.1,0.1,0.1),Color(0.5,0.5,0.5),Color(1,1,1)
#define BLUE_THEME        Color(0.0,0.0,0.0),Color(0.012,0.384,0.422),Color(0.769,0.937,0.976),Color(1,1,1)
#define RED_THEME         Color(0.5,0.3,0.09),Color(1,0.89,0.49),Color(0.302,0.078,0.078),Color(0.202,0.02,0.02)
#define GREEN_THEME       Color(0,0,0),Color(0.2,0.3,0.2),Color(0.5,0.7,0.6),Color(0.7,0.8,0.5)
Color Planetoid::themes[THEMES*4]={
		DESSERT_THEME,
		DRK_BROWN_THEME,
		LGT_BROWN_THEME,
		GRAY_THEME,
		BLUE_THEME,
		RED_THEME,
		GREEN_THEME
};
Color Planetoid::mix;
Color Planetoid::tc;
int Planetoid::ncolors=6;
Color Planetoid::colors[COLORS];


static bool keep_rands=false;
static double size_scale=1;

void Planetoid::initInstance(){
	setRands();
}

void Planetoid::setColors(){
//	if(terrain_type==GN_ICY){
//		setIceColors();
//		return;
//	}
	double use_theme=r[7];
	Color g1,g2;
	double bias=0;
	double f=1;
	double d1=0.3+0.2*s[6];
	double l1=0.3+0.1*s[7];
	double d2=0.3+0.3*s[8];
	double l2=0.3+0.3*s[9];
	if(gen_type!=GN_ICY && use_theme>0.95){
		int index=(int)THEMES*r[8];
		ncolors=4;
		for(int i=0;i<ncolors;i++){
			tc=themes[ncolors*index+i];
			tc.set_red(tc.red()+0.05*s[i]);
			tc.set_green(tc.green()+0.05*s[i]);
			tc.set_blue(tc.blue()+0.01*s[i+2]);
			tc=tc.darken(0.2*r[i+3]);
			tc=tc.lighten(0.2*r[i+4]);
			colors[i]=tc;
		}
		cout<<"THEME "<<index<<endl;
	}
	else{
		ncolors=6;
		mix=Color(0,0,0);
		double hue,sat,val;
        //cout<< UniverseModel::typeSymbol(terrain_type).c_str();
		switch(gen_type){
		default:
			hue=0.2+0.2*s[3];
			sat=0.3+0.2*s[4];
			val=0.8+0.3*s[5];
			break;
		case GN_OCEANIC:
			if(r[8]>=0.50){
				hue=0.2+0.1*s[3];
				mix=Color(0.0,0.0,0);
			}
			else{
				hue=0.1+0.1*r[3];
				mix=Color(0.2,0.2,0);
			}
			g1=Color(0.0,0.1,0.0);
			g2=Color(0.3,0.2,0.0);
			bias=0.1+0.8*r[6];
			sat=0.6+0.1*s[4];
			val=0.8+0.3*s[5];
			mix=Color(0.1,0.2,0);
			break;
		case GN_ICY:
			hue=0.6+0.1*s[3];
			sat=0.8+0.2*s[4];
			val=0.8+0.2*s[5];
			mix=Color(0.7,1,1);
			break;
		case GN_GASSY:
			if(r[10]>0.8){ // neptune like
				f=0.05;
				hue=0.6+0.1*s[3];
				sat=0.7+0.2*s[4];
				val=0.8+0.2*s[5];
				mix=Color(1,1,1);
			}
			else{ //jupiter like
				hue=0.1+0.2*s[3];
				sat=0.4+0.2*s[4];
				val=0.8+0.2*s[5];
				mix=Color(0.2,0.2,0);
			}
			break;
		case GN_VOLCANIC:
			hue=0.05+0.1*r[3];
			sat=0.5+0.2*s[4];
			val=0.5+0.2*s[5];
			mix=Color(0.2,0.1,0);
			break;
		case GN_CRATERED:
			hue=0.05+0.1*r[3];
			sat=0.4+0.3*s[4];
			val=0.4+0.3*s[5];
			break;
		case GN_ROCKY:
			hue=0.05+0.1*r[3];
			sat=0.6+0.3*s[4];
			val=0.4+0.3*s[5];
			break;
	    case GN_METALLIC:
	        hue=0.08+0.04*s[3];              // faint warm cast
	        sat=0.7+0.10*s[4];
	        val=0.42+0.16*s[5];
	        f=0.9;
	        break;
		}
#ifdef DEBUG_GENERATE
		cout<<TheScene->typeSymbol(gen_type).c_str()<<" H:"<<hue<<" S:"<<sat<<" V:"<<" "<<val<<endl;
#endif
		//Color tv=Color(base+0.1*r[3],0.5+0.2*r[4],0.5+0.3*r[5]);
		//Color tm =Color(base+0.2*s[3]+0.2,0.5+0.2*s[4],0.5+0.3*s[5]);
		tc=Color::HSVtoRGB(hue,sat,val);
		//tc.print();
//		tc=Color(0.5+3*r[4],0.4+2*r[5],0.6*r[5]);
//		mix=Color(0.5+2*r[7],0.5*r[8],0.2+0.3*r[9]);
		colors[0]=mix;
		colors[1]=tc.darken(f*d1);
		colors[2]=tc.lighten(f*l2);
		colors[3]=tc;
		colors[4]=tc.darken(f*d2);
		colors[5]=tc.lighten(f*l2);
		if(bias){
			//double f=0;
			double delta=2.0/6;
			for(int i=0;i<6;i++){
				if(i<3)
					colors[i]=colors[i].mix(g1,bias*(1.0-i*(delta)));
				else
					colors[i]=colors[i].mix(g2,bias*(i*(delta)));
			}
		}
	}
	for(int i=0;i<ncolors;i++){
		//cout<<" "<<r[i];
		colors[i]=colors[i].desaturate(0.2*r[i]+0.1);
	}
#ifdef DEBUG_COLORS
	char tmp[256];
	if(bias)
	cout<<"bias:"<<bias<<" ";
	for(int i=0;i<ncolors;i++){
		//cout<<" "<<r[i];
		colors[i].toString(tmp);
		cout<<tmp<<" ";
	}
	cout<<endl;
#endif
}

//-------------------------------------------------------------
// Planetoid::randFeature() return text or random feature
//-------------------------------------------------------------
#ifdef DEBUG_GENERATE
#define PRNT_FEATURE(s) cout<<"RND_"<<s<<":"<<str<<endl;
#else
#define PRNT_FEATURE(s)
#endif
std::string Planetoid::randFeature(int type) {
	int nt;
	double mx,mr,md;
	if(!keep_rands)
		setRands();
	std::string str("");
	char buff[4096];
	const char *linear=Nrocks?"|LINEAR":"";
	const char *randtex=Nrocks?"|TRIPLANAR":"|RANDOMIZE";

	switch(type){
	case RND_TEXNAME:
		str="\"";
		if(reuseAll()){
			if(gen_type==GN_ICY)
				str+=getIcyTexName();
			else if(gen_type==GN_GASSY)
				str+=getGassyTexName();
			else if(gen_type==GN_METALLIC)
				str+=getMetallicTexName();
			else
				str+=getRockyTexName();
		}
		else{
			if(gen_type==GN_ICY)
				str+="I";
			else if(gen_type==GN_GASSY)
				str+="G";
			else if(gen_type==GN_METALLIC)
				str+="M";
			else
				str+="P";
			str+=std::to_string(planet_id);
		}
		str+="\"";
		break;
	case RND_HTEXNAME:
		str="\"";
		if(reuse2D(hmaps_list)){
			str+=getRandHmapTexName();
		}
		else{
			str+="H";
			str+=std::to_string(planet_id);
		}
		str+="\"";
		break;
	case RND_ETEXNAME:
		str="\"";
		if(reuse2D(erode_list)){
			str+=getRandEmapTexName();
		}
		else{
			str+="E";
			str+=std::to_string(planet_id);
		}
		str+="\"";
		break;
	case RND_LTEXNAME:
		str="\"";
		if(reuse2D(image_list))
			str+=getRandLayerTexName();
		else{
			str+="L";
			str+=std::to_string(planet_id);
		}
		str+="\"";
		break;
	case RND_STEXNAME:
		str="\"";
		str+=getSurfaceTexName();
		str+="\"";
		break;
	case RND_NOISEFUNC:
		str=Noise::getNtype(r[5]);
		break;
	case RND_NOISEFUNC2:
		str=Noise::getNtype(r[4]);
		break;
	case RND_NOISEFUNC3:
		str=Noise::getNtype(r[3]);
		break;
	case RND_NOISEOPTS:
		str=Noise::getNopts(r[9]);
		break;
	case RND_NOISEOPTS2:
		str=Noise::getNopts(r[10]);
		break;
	case RND_SNOW:
		str="snow(";
		str+=std::to_string(-0.8+0.3*s[0]);
		str+=",0.3,0.8,-0.25,0.5,0.1)";
		break;
	case RND_FRACTAL_NOISE:
		str="20+2*noise(";
		str+=randFeature(RND_NOISEFUNC3);
		str+="|NLOD,12,12,0.5,0.5,2.2,1,4,0,0.0,1e-06)";
		break;
		//fractal(SQR|SS,18+2*noise(GRADIENT|NLOD|UNS,8,12,0.5,0.5,2.2,1,4,0,0,1e-06),8,0.019843,0.1,0.5,0.1,0,0,0.5,0)
	case RND_FRACTAL:
		str="fractal(SQR|SS,";
		//str+=std::to_string((int)(18)); //start
		str+=randFeature(RND_FRACTAL_NOISE);
		str+=",8,";
		str+=std::to_string(0.05-0.05*s[6]); // build
		str+=",0.05,0.5,";
		str+=std::to_string(0.05+0.05*s[6]);  //erode
		str+=",0,0,0.5,0)";
		break;
	case RND_OCEAN_EXPR:
		str="noise(GRADIENT|NNORM|SCALE|RO1,5,9.5,1,0.5,2,0.4,1,0,0)";
		break;
	case RND_CRATERS:
		sprintf(buff,"craters(ID%d,%d,%g,%g,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,0.8,0.6,0.05,0,0,%1.2f,%1.2f)",
//		(int)(5+0.5*s[1]), // id
		0,
		(int)(8+0.5*s[0]), // levels
		(Maxs),            // max size
		(0.3+0.5*s[3]),    // delta size
		(0.1+0.6*Prob),    // probability
		(Ampl),            // depth
		(0.3+0.3*r[6]),    // impact
		Noise*(0.9+0.3*s[7]),    // vnoise
		Noise*(0.9+0.3*s[7]),    // rnoise
		(0.2+0.1*s[9]),    // rise
		(Ampl),            // drop
		(0.5+0.2*s[11]),   // noise bias
		(0.4+0.2*s[10]));  // noise min
		str+=buff;
		PRNT_FEATURE("CRATERS")
		break;
	case RND_HERODED:
		str="noise("+randFeature(RND_NOISEFUNC3)+"|SQR|UNS,1,6.9,0,0.56,2,1,0)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		break;
	case RND_HROUNDED:
		str="noise("+randFeature(RND_NOISEFUNC3)+"|NABS|NEG|SQR|UNS,1,5,0.6,0.1)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		break;
	case RND_VOLCANOS:
		 sprintf(buff,"craters(ID%d,%d,%g,%g,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,%1.2f,0.05,0,%1.2f,%1.2f)",
		(int)(5+0.25*s[2]), // rand id
		(int)(8+0.5*s[4]), // levels
		(Maxs),            // max size
		(0.3+0.2*s[3]),    // delta size
		(0.1+0.6*Prob),    // probability
		(Ampl),            // depth
		(0.2+0.1*s[6]),    // impact
		Noise*(0.9+0.3*s[7]),    // noise
		Noise*(0.9+0.3*s[7]),    // noise
		(Ampl),            // rise
		(0.1*r[9]),        // drop
		(0.2+0.2*s[10]),   // rim
		(0.05+0.1*s[10]),  // floor
		(0.3+0.2*s[11]),   // noise bias
		(0.1+0.1*s[10]));  // noise min
		str+=buff;
		PRNT_FEATURE("VOLCANOS")
		break;
	case RND_HCRATERS:
		str="craters(ID";
		str+=std::to_string(9-layer_cnt);
		str+=",2,";
		str+=std::to_string(1+0.3*s[4]); // size
		str+=",0.5,";  // delta size
		str+=std::to_string(0.5+0.5*Prob);  // probability
		str+=",0.9,1,1,1,";
		str+=std::to_string(0.1+r[3]);  // height
		str+=",0.5,0.75,0.5,0.2)";
		break;
	case RND_SURFACE_CRATERS:
		Prob=r[12]; // probability
		Ampl=0.1+r[13]; // ampl/rise/drop
		Maxs=2e-6*(1+0.5*r[14]); // max size
		str+=randFeature(RND_CRATERS);
		break;
	case RND_SURFACE_VOLCANOS:
		Prob=r[12]; // probability
		Ampl=6+r[13]; // ampl/rise/drop
		Maxs=2e-6*(1+0.5*r[14]); // max size
		str+=randFeature(RND_VOLCANOS);
		break;
		//Point(0,noise(SIMPLEX|NABS|NEG|NLOD|RO2,0,7,1,0.5,2,0.3,0,0,0,1e-06),noise(SIMPLEX|NABS|NEG|SQR,0,4,0.32,0.33,2.08,1,-0.32,0,0,0))
	case RND_SURFACE_GULLIES:
		str="noise("+randFeature(RND_NOISEFUNC)+"|NABS|NEG|SCALE|NLOD,"+std::to_string(Nscale)+",8,0.041,0.5,2,"+std::to_string(Ampl)+",0,0,0,1e-06)";
		PRNT_FEATURE("SURFACE_GULLIES")
		break;
	case RND_SURFACE_RIDGES:
		str="noise("+randFeature(RND_NOISEFUNC)+"|NABS|SCALE|NLOD,"+std::to_string(Nscale)+",8,0.041,0.5,2,"+std::to_string(Ampl)+",0,0,0,1e-06)";
		PRNT_FEATURE("SURFACE_RIDGES")
		break;
	case RND_SURFACE_PIMPLES:
		str="noise("+randFeature(RND_NOISEFUNC)+"|NABS|NEG|SCALE|SQR|NLOD,"+std::to_string(Nscale)+",8,0.2,0.5,2,"+std::to_string(Ampl)+",-0.1,0,0,1e-06)";
		PRNT_FEATURE("SURFACE_PIMPLES")
		break;
	case RND_SURFACE_DIMPLES:
		str="noise("+randFeature(RND_NOISEFUNC)+"|NABS|SCALE|SQR|NLOD,"+std::to_string(Nscale)+",8,0.2,0.5,2,"+std::to_string(Ampl)+",-0.2,0,0,1e-06)";
		PRNT_FEATURE("SURFACE_DIMPLES")
		break;
	case RND_HRIDGES:
		str="noise("+randFeature(RND_NOISEFUNC3)+"|NABS|NEG|SQR|UNS,0,5,-0.3,0.1,2.22,1.5,1,0,-0.4)";
		break;
	case RND_HROCKS:
		str+="pow(";
		str+="noise("+randFeature(RND_NOISEFUNC3)+"|NABS|NLOD|SCALE|SQR|UNS,0,4.2,0.41,0.41,2.8,1,0.4,0,0.5)*";
		str+="noise("+randFeature(RND_NOISEFUNC)+"|SCALE|UNS,1,3.3,1,0.5,2,1,4,0,0,1e-06)";
		str+=",2)";
		break;
	case RND_HVORONI:
		str="noise(VORONOI|RO1,2,3,0.59,0.27,2.1,1,1,1,0,1e-06)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		break;
	case RND_CANYONS:
		str="noise("+randFeature(RND_NOISEFUNC3)+"|NABS|NEG|NNORM|SQR|RO1|SCALE,0.5,14.8,0.17,0.51,2.5,1,1,0,2,1e-06)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		str=std::string("min(")+str.c_str();
		str=str+",0)";
		sprintf(buff,str.c_str());
		PRNT_FEATURE("CANYONS")
		break;
	case RND_MOUNTAINS:
		str="noise("+randFeature(RND_NOISEFUNC3)+"|NABS|SQR,1.5,16,";
		str+=std::to_string(0.0+0.5*s[7]); //homogeneity
		str+=",";
		str+=std::to_string(0.3+0.1*r[7]); //atten
		str+=",";
		str+=std::to_string(2.0+0.3*r[6]); //frequency
		str+=",1,4,0,0.0,1e-06)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		sprintf(buff,str.c_str());
		PRNT_FEATURE("MOUNTAINS")
		break;
	case RND_BANDS:
		str="bands(";
		str+=randFeature(RND_TEXNAME);
		str+=",TMP|NORM|REFLECT,64,";
		str+=std::to_string(0.2*r[5]); // random
		str+=",";
		str+=std::to_string(0.7*r[6]); // mix
        buff[0]=0;
		for(int i=0;i<ncolors;i++){
			Color c=colors[i];
			strcat(buff,",");
			c.toString(buff+strlen(buff));
        }
	    str+=buff;
	    str+=");\n";
	    break;
	case RND_GAS_BANDS:
		// gas giant bands: the setColors() palette (as RND_BANDS: random
		// intensity delta, random blend toward colors[0]), laid out as many
		// alternating light (zone) and dark (belt) bands of random width,
		// instead of a smooth spline through the 5 colors
		{
			unsigned long long st=(unsigned long long)(r[0]*1.0e9)+777;
			auto rnd=[&st](){ st=st*6364136223846793005ULL+1442695040888963407ULL;
				return (double)(st>>11)*(1.0/9007199254740992.0); };
			// colors[1..ncolors-1] sorted by brightness (colors[0] is the
			// blend color)
			int idx[16];
			int nc=0;
			for(int i=1;i<ncolors && nc<16;i++)
				idx[nc++]=i;
			for(int i=0;i<nc;i++)
				for(int j=i+1;j<nc;j++)
					if(colors[idx[j]].brightness()<colors[idx[i]].brightness()){
						int t=idx[i]; idx[i]=idx[j]; idx[j]=t;
					}
			int ndark=nc/2;                  // darker half: belts
			double contrast=0.4*rnd();       // extra lighten zones / darken belts
			int nstops=12+(int)(9*rnd());
			str="bands(";
			str+=randFeature(RND_TEXNAME);
			str+=",TMP|NORM|REFLECT,64,";
			str+=std::to_string(0.2*r[5]); // random
			str+=",";
			str+=std::to_string(0.7*r[6]); // mix
			buff[0]=0;
			strcat(buff,",");
			colors[0].toString(buff+strlen(buff));   // blend color
			bool belt=rnd()<0.5;
			int n=0;
			while(n<nstops){
				int k=belt?(int)(rnd()*ndark):ndark+(int)(rnd()*(nc-ndark));
				k=k<0?0:(k>=nc?nc-1:k);
				Color c=colors[idx[k]];
				c=belt?c.darken(contrast*rnd()):c.lighten(contrast*rnd());
				int w=1+(int)(3*rnd());          // band width (stops)
				for(int j=0;j<w && n<nstops;j++,n++){
					strcat(buff,",");
					c.toString(buff+strlen(buff));
				}
				if(rnd()<0.75)                   // mostly alternate
					belt=!belt;
			}
			str+=buff;
			str+=");\n";
		}
		break;
	case RND_GLOBAL_NOISE:
		str="noise(GRADIENT|SQR,";
		str+=std::to_string(r[8]); // start
		//str+=std::to_string(7+s[8]); // orders
		str+=",7,";
		//str+=std::to_string(0.5+s[8]); // homogeneity
		str+="0.5,0.29,2.5";
		//str+=std::to_string(2.5+0.5*s[6]); // frequency
		str+=",2,4,0,0,1e-06)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		break;
	case RND_TEX_NOISE:
		keep_rands=true;
		sprintf(buff,"noise(SIMPLEX|SQR|UNS,0.0,12,%1.2f,0.5,%1.2f,%1.2f)",
		//1.0+s[7],     // start
		0.5+0.5*s[8], // homogeneity
		2.1+0.2*s[9], // frequency
		0.5+0.1*s[10]   // amplitude
		);
		str=buff;
		break;
	case RND_GLOBAL_DUAL_TEX:
		keep_rands=true;
		mr=tcount>1?-1:1;
		//Texture("P2542",A|LINEAR|NORM|S|TEX,noise(SIMPLEX|SQR|UNS,0.5,12,0.48,0.5,2.15,0.11),n1,0.5,2,1,0.08,1,2,1,0,0.05,0.005,0.22,-0.11)
		sprintf(buff,"Texture(%s,A|S|NORM|TEX|LINEAR,%s,%s%s,0.5,2,1,%g,1,2,1,0,%g,%g,%g,%g)",
		randFeature(RND_TEXNAME).c_str(), // image name
		randFeature(RND_TEX_NOISE).c_str(), // noise
		tcount>0?"-":"",
		randFeature(RND_LAYER_VAR).c_str(),	// +- n
		//pow(2,8+2*s[0]),  // start
		mr*r[7],       // offset
		mr*(Lbias+0.01*s[8]),     // phi bias
		mr*(Hbias+0.001*s[9]),        // ht bias
		0.01*(1+0.3*s[9]),  // bmp bias
		-0.05*(1+0.5*s[10]) // slope bias
		);
		str=std::string(buff);
		PRNT_FEATURE("GLOBAL_DUAL_TEX")
		keep_rands=false;
		break;
	case RND_GLOBAL_TEX:
		//keep_rands=true;
		sprintf(buff,"Texture(%s,S|BORDER|NORM|LINEAR|TEX|TBIAS,%s,0.5,2,1,0,1,2,1,0,%1.2f,%1.2f,%1.2f,%1.2f)",
		randFeature(RND_TEXNAME).c_str(), // image name
		randFeature(RND_TEX_NOISE).c_str(), // noise
		-0.3+0.2*s[8],     // phi bias
		(0.05+0.01*s[9]),   // ht bias
		0.05*(1+0.5*s[9]),  // bmp bias
		-0.05*(1+0.5*s[10]) // slope bias
		);
		str=buff;
		PRNT_FEATURE("GLOBAL_TEX")
		//keep_rands=false;
		break;
	case RND_LOCAL_IMAGE:
		//keep_rands=true;
		str="image(";
		str+=randFeature(RND_LTEXNAME);
		str+=",TMP|ACHNL|NORM|GRAY,256,256,";
		if(s[7]>0.0)
			str+=randFeature(RND_HCRATERS);
		else
			str+=randFeature(RND_HRIDGES);
		str+=",";
		str+=randFeature(RND_TEXNAME);
		str+=");\n";
		//keep_rands=false;
		break;
	case RND_LOCAL_TEX:
		//keep_rands=true;
		str="Texture(";
		str+=randFeature(RND_LTEXNAME);
		str+=",BORDER|BUMP|NORM|RANDOMIZE";
		if(Nrocks)
			str+="|LINEAR";
		str+=",4096,0.1,2,0,7,";
		str+=std::to_string(2+0.5*r[1]);    // freq
		str+=",0.4,0,0,";
		str+=std::to_string(0.1*r[2]*tcount);  // ht bias
		str+=",0,";
		str+=std::to_string(0.1*r[6]*tcount); // slope bias
		str+=")\n";
		//keep_rands=false;
		break;
	case RND_EMAP_IMAGE:
		//keep_rands=true;
		str="image(";
		str+=randFeature(RND_ETEXNAME);
		str+=",TMP|GRAY|NORM,256,256,";
		if(r[7]>0.6)
			str+=randFeature(RND_HRIDGES);
		else if(r[7]>0.1)
			str+=randFeature(RND_HERODED);
		else
			str+=randFeature(RND_HVORONI);
		str+=");\n";
		//keep_rands=false;
		break;
	case RND_HMAP_IMAGE:
		keep_rands=true;
		str="image(";
		str+=randFeature(RND_HTEXNAME);
		str+=",TMP|GRAY|NORM|HMAP,256,256,";
		if(r[7]>0.8)
			str+=randFeature(RND_HCRATERS);
		else if(r[7]>0.6)
			str+=randFeature(RND_HRIDGES);
		else if(r[7]>0.4)
			str+=randFeature(RND_HROCKS);
		else if(r[7]>0.1)
			str+=randFeature(RND_HERODED);
		else
			str+=randFeature(RND_HVORONI);
		str+=");\n";
		keep_rands=false;
		break;
	case RND_TEXTURE_S:
		str="noise(";
		str+=randFeature(RND_NOISEFUNC);
		str+=randFeature(RND_NOISEOPTS);
		str+=","+std::to_string(Nscale-2*r[8]);
		str+=",2,0.178,0.5,2,0.05)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		PRNT_FEATURE("RND_TEXTURE_S")
		break;
	case RND_TEXTURE_A:
		str="noise(";
		str+=randFeature(RND_NOISEFUNC2);
		str+=randFeature(RND_NOISEOPTS2);
		str+=","+std::to_string(Nscale-4*r[9]);
		str+=",2,1,0.5,2,1,4,0,0.5)";
		str=TNnoise::randomize(str.c_str(),0.3,0.0);
		str="1.0-"+str;
		PRNT_FEATURE("RND_TEXTURE_A")
		break;
	case RND_SURFACE_BANDS:
		keep_rands=true;
		//noise(GRADIENT,14.73,2,1,0.5,2,1,4,0,0.3,1e-06)
		sprintf(buff,"Texture(%s,NORM|S|A|TEX%s,%s,%s,%g,2,1,%g,1,2,1,0,%g,%g,%g,%g)",
		randFeature(RND_TEXNAME).c_str(), // image name
		linear,
		randFeature(RND_TEXTURE_S).c_str(), // distortion
		randFeature(RND_TEXTURE_A).c_str(), // alpha
		pow(2,Nscale),         // start
		0.5*s[6],          // offset
		0.01*s[7],         // phi bias
		0.01*s[8],         // ht bias
		0.05*(1+0.25*s[9]), // bmp bias
		0.01*(1+0.25*s[10])  // slope bias
		);
		str=buff;
		PRNT_FEATURE("SURFACE_BANDS")
		//keep_rands=false;
		break;
	case RND_ROCK_BANDS:
		//keep_rands=true;
		sprintf(buff,"Texture(%s,NORM|TEX%s,%g,2,1,%g,1,2,1,0,%g,%g,%g,%g)",
		randFeature(RND_TEXNAME).c_str(), // image name
		linear,
		Nscale,         // start
		0.5*s[6],          // offset
		0.01*s[7],         // phi bias
		0.01*s[8],         // ht bias
		0.05*(1+0.25*s[9]), // bmp bias
		0.05*(1+0.25*s[10])  // slope bias
		);
		str=buff;
		PRNT_FEATURE("ROCK_BANDS")
		//keep_rands=false;
		break;
	case RND_ROCK_TEX:
		//keep_rands=true;
		sprintf(buff,"Texture(%s,BUMP%s,%g,1,0,0,12,2,0.5,0,0,0,0,0.1)",
		randFeature(RND_ETEXNAME).c_str(), // image name
		randtex,
		Nscale
		);
		str=buff;
		PRNT_FEATURE("SURFACE_TEX")
		break;
	case RND_ERODE_TEX:
		//keep_rands=true;
		sprintf(buff,"Texture(%s,BUMP|RANDOMIZE,%g,%1.2f,0,0,%d,%1.2f,0.5,0,0,%1.2f,0,%1.2f)",
		randFeature(RND_ETEXNAME).c_str(), // image name
		pow(2,8+2*s[4]),   	// start,  // start
		0.2+0.1*s[5],    	// bump ampl
		(int)(6+2*s[7]),   	// num orders
		2.0,      	        // orders freq
		0.25*s[5]  		    // slope bias
		);
		str=buff;
		PRNT_FEATURE("EMAP_TEX")
		break;
	case RND_SURFACE_TEX:
		//keep_rands=true;
		sprintf(buff,"Texture(%s,BUMP%s,%g,1,0,0,12,2,0.5,0,0,0,0,0.1)",
		randFeature(RND_ETEXNAME).c_str(), // image name
		randtex,
		pow(2,Nscale)
		);
		str=buff;
		PRNT_FEATURE("SURFACE_TEX")
		break;
	case RND_HMAP_TEX:
		keep_rands=true;
		sprintf(buff,"Texture(%s,HMAP|LINEAR|S|RANDOMIZE,%s,%1.2f,%1.2f,0,0,%1.2f,%1.2f,%1.2f,0,%1.2f,%1.2f,0,0,0)",
		randFeature(RND_HTEXNAME).c_str(), // image name
		randFeature(RND_HMAP_TWIST).c_str(),
		pow(2,1+0.5*s[4]),  // start
		0.0,//+0.2*s[5],  // bump ampl BUMP causes shader link error
		7+2*s[6],      // orders
		2.3+0.2*s[7],  // freq
		0.5+0.1*r[8],  // orders ampl
		0.7+0.25*s[9],   // H ampl
		0.5+0.1*s[10] // offset
		);
		str=buff;
		PRNT_FEATURE("HMAP_TEX")
		keep_rands=false;
		break;
	case RND_HMAP_TWIST:
		str="noise(";
		str+=randFeature(RND_NOISEFUNC2);
		str+=randFeature(RND_NOISEOPTS);
		str+="|SCALE,0.5,12,";
		str+=std::to_string(-0.2+0.3*s[8]); // homogeneity
		str+=",";
		str+=std::to_string(0.5+0.1*s[7]); // attenuation
		str+=",";
		str+=std::to_string(2.5+0.3*s[6]); // frequency
		str+=",0.1,4,0,0)";
		break;
	case RND_MAP:
		str="map(noise(";
		str+=randFeature(RND_NOISEFUNC2);
		str+=randFeature(RND_NOISEOPTS);
		str+=",";
		str+=std::to_string(r[4]); // start
		str+=",18,";
		str+=std::to_string(0.2+r[4]); // homogeneity
		str+=",0.5,2.0),0,0,1)";
		//GRADIENT,0,14.13,1,0.5,2,1,4,0,0,1e-06
		//str="map(noise(1,5))";
		break;
	case RND_LAYER:
		// morph, width,drop,ramp
		//str="layer(MESH,0)[";
		str="layer(MESH,";
		str+=std::to_string(r[4]); // morph
		str+=",";
		str+=std::to_string(0.1+0.2*r[5]); // width (could be noise modulated)
		str+=",";
		str+=std::to_string(0.5*r[6]); // drop
		str+=",";
		str+=std::to_string(r[7]); // eamp
		str+=")[";
		break;
	case RND_LAYER_VAR:
		str="n";
		str+=std::to_string(layer_cnt);
		break;
	case RND_CLOUDS_2D:
		// Earth-like 2D clouds (alpha):
		//   0.85*clamp(gain*(large+detail+fine+zonal),0,1)
		// large : ridged low-order noise wound into cyclones (storms) and
		//         sheared by latitude (twist) - fronts, comma systems;
		//         its offset sets the cloud coverage
		// detail: mid/high-order fBm, lightly wound - texture in the masses
		// fine  : ridged high-order noise, barely wound - broken edges
		// zonal : latitude bias (ITCZ band, clear subtropics, storm tracks)
		// gain  : opacity (lower = thinner, more translucent cloud) without
		//         changing coverage
		// r[] is in [0,1), s[] in [-0.5,0.5)
		{
			char buf[2048];
			double k1   =0.3+0.1*r[11];     // storm winding, large scale
			double ssize=1.4+0.8*r[12];     // storm size
			double tw   =0.1+0.1*r[13];     // latitude shear (twist): >0.5 gives Jupiter-like bands
			double H1   =0.7+0.2*s[11];
			double L1   =2.5+0.4*s[12];
			double off1 =0.8+0.2*r[14];     // coverage
			double off2 =0.8+0.16*r[15];
			double gain =0.5+0.25*r[7];     // opacity
			double z1   =0.4*(1+0.6*s[13]); // ITCZ
			double z2   =0.4*(1+0.6*s[14]); // subtropics (clear)
			double z3   =0.25*(1+0.6*s[15]);// storm tracks
			snprintf(buf,sizeof(buf),
				"Color(1,1,1,0.85*clamp(%.3g*("
				"storms(%.3g,%.3g,twist(%.3g,noise(SIMPLEX|FS|NABS|SQR|TA,1,4,1,%.3g,%.3g,1.5,1,0,%.3g,1e-05)))"
				"+storms(%.3g,%.3g,noise(SIMPLEX|FS|TA,3,8,1,0.6,2.2,0.8,1,0,%.3g,1e-05))"
				"+storms(%.3g,%.3g,noise(SIMPLEX|FS|NABS|TA,6,6,1,0.5,2.2,0.3,1,0,0.35,1e-05))"
				"+zonal(%.3g,%.3g,%.3g)),0,1))",
				gain,
				k1,ssize,tw,H1,L1,off1,
				0.5*k1,ssize,off2,
				0.25*k1,ssize,
				z1,z2,z3);
			str=buf;
		}
		break;
	case RND_CLOUDS_3D:
		str="clouds(HT,-0.2*HT*(1-0.1*noise(GRADIENT|NABS|SQR,9,4,0.1,0.6)),1+50*HT)";
		str+="Z(0.1*noise(GRADIENT|SQR,6,10,0.2,0.5,2,1,1,0,-0.2,1e-06))+Color(1+4*HT,RED,RED,1)";
		break;
	case RND_CLOUDS_VOL:
		// volume clouds: the Z noise is the cloud shape (clouds.volume.frag),
		// varied around the default
		// Z(noise(SIMPLEX|FS|NLOD|SCALE|SQR|TA|UNS,5,8.5,0.9,0.329,2.14,0.2,...))
		// args: start, orders, bias, H, L, ampl. r[] is in [0,1), s[] in [-0.5,0.5)
		{
			char buf[512];
			// ranges centered on the defaults (r=0.5, s=0: CloudLayer::setDefault)
			double start=4.25+1.5*r[1];     // feature size (lower = bigger clouds)
			double orders=8+r[2];
			double bias=0.8+0.2*r[3];
			double H=0.329+0.06*s[7];
			double L=2.14+0.15*s[8];
			double ampl=0.125+0.15*r[6];    // thickness (CloudLayer::makeType)
			snprintf(buf,sizeof(buf),
				"Z(noise(SIMPLEX|FS|NLOD|SCALE|SQR|TA|UNS|NABS,%.3g,%.3g,%.3g,%.3g,%.3g,%.3g,1,0,0,1e-05))+Color(1,1,1,1)",
				start,orders,bias,H,L,ampl);
			str=buf;
		}
		break;
	}
	return str;
}

void Planet::newRocky(Planet *planet,int gtype){
	cout<<"new Rocky Planet"<<endl;
	Planetoid::newRocky(planet,gtype);
	planet->day=24*(4+3*s[5]);
	planet->year=planet->day*(1+3*r[3]);
	planet->tilt=50*r[8];
	planet->hscale=def_hscale*(1+0.5*s[4]);
}
void Planetoid::pushInstance(Planetoid *planet){
	gen_type=planet->terrain_type;
	nsave=lastn;
	lastn+=ncount*131;
	planet->initInstance();

	planet_id=planet_cnt+lastn;
	ncount++;
}
void Planetoid::popInstance(Planetoid *planet){
	lastn=nsave;
}


static std::string newHmapTex(Planetoid *planet){
	std::string str;
	if(!reuse2D(hmaps_list)){
		char buff[2048];
		std::string str=Planetoid::randFeature(RND_HMAP_IMAGE);
		strcpy(buff,str.c_str());
		TNinode *himg=(TNinode*)TheScene->parse_node(buff);
		himg->init();
		planet->add_image(himg);
	}
	if(planet->terrain_type==GN_ICY){
		Planetoid::r[9]*=2;
		Planetoid::r[6]*=2;
	}
	std::string tex=Planetoid::randFeature(RND_HMAP_TEX);
	embed_reused(planet);
	return tex;
}
static std::string newErodeTex(Orbital *orbital){
	std::string str;
	if(!reuse2D(erode_list)){
		char buff[2048];
		std::string str=Planetoid::randFeature(RND_EMAP_IMAGE);
		strcpy(buff,str.c_str());
		TNinode *himg=(TNinode*)TheScene->parse_node(buff);
		himg->init();
		orbital->add_image(himg);
	}
	std::string tex=Planetoid::randFeature(RND_ERODE_TEX);
	embed_reused(orbital);
	return tex;
}
static std::string newRockBands(Orbital *orbital){
	if(!reuseAll()){
		//planet->setColors();
		char buff[2048];
		std::string str = Planetoid::randFeature(RND_BANDS);
		strcpy(buff, str.c_str());
		TNinode *img = (TNinode*) TheScene->parse_node(buff);
		img->init();
		orbital->add_image(img);
	}
	std::string tex=Planetoid::randFeature(RND_ROCK_BANDS);
	embed_reused(orbital);
	return tex;
}
static std::string newRockTex(Orbital *orbital){
	std::string str;
	if(!reuse2D(erode_list)){
		char buff[2048];
		std::string str=Planetoid::randFeature(RND_EMAP_IMAGE);
		strcpy(buff,str.c_str());
		TNinode *himg=(TNinode*)TheScene->parse_node(buff);
		himg->init();
		orbital->add_image(himg);
	}
	//return Planetoid::randFeature(RND_ERODE_TEX);
	std::string tex=Planetoid::randFeature(RND_ROCK_TEX);
	embed_reused(orbital);
	return tex;
}

static std::string newSurfaceBands(Orbital *orbital){
	if(!reuseAll()){
		//planet->setColors();
		char buff[2048];
		std::string str = Planetoid::randFeature(RND_BANDS);
		strcpy(buff, str.c_str());
		TNinode *img = (TNinode*) TheScene->parse_node(buff);
		img->init();
		orbital->add_image(img);
	}
	std::string tex=Planetoid::randFeature(RND_SURFACE_BANDS);
	embed_reused(orbital);
	return tex;
}
static std::string newSurfaceTex(Orbital *orbital){
	std::string str;
	if(!reuse2D(erode_list)){
		char buff[2048];
		std::string str=Planetoid::randFeature(RND_EMAP_IMAGE);
		strcpy(buff,str.c_str());
		TNinode *himg=(TNinode*)TheScene->parse_node(buff);
		himg->init();
		orbital->add_image(himg);
	}
	//return Planetoid::randFeature(RND_ERODE_TEX);
	std::string tex=Planetoid::randFeature(RND_SURFACE_TEX);
	embed_reused(orbital);
	return tex;
}

static std::string newDualGlobalTex(Planetoid *planet){
	char buff[2048];
	Planetoid::pushInstance(planet);
	std::string str;
	if(!reuseAll()){
		str = Planetoid::randFeature(RND_BANDS);
		strcpy(buff, str.c_str());
		TNinode *img = (TNinode*) TheScene->parse_node(buff);
		img->init();
		planet->add_image(img);
	}
	str=Planetoid::randFeature(RND_GLOBAL_DUAL_TEX);
	embed_reused(planet);
	Planetoid::popInstance(planet);
	return str;
}
std::string newGlobalTex(Planetoid *planet){
	if(!reuseAll()){
		char buff[2048];
		std::string str = Planetoid::randFeature(RND_BANDS);
		strcpy(buff, str.c_str());
		TNinode *img = (TNinode*) TheScene->parse_node(buff);
		img->init();
		planet->add_image(img);
	}
	std::string tex=Planetoid::randFeature(RND_GLOBAL_TEX);
	embed_reused(planet);
	return tex;
}

static std::string newLocalTex(Planetoid *planet){
	char buff[2048];
	Planetoid::pushInstance(planet);
	std::string str;
	if(!reuseAll()){
		str = Planetoid::randFeature(RND_BANDS);
		strcpy(buff, str.c_str());
		TNinode *img = (TNinode*) TheScene->parse_node(buff);
		img->init();
		planet->add_image(img);
	}
	if(!reuse2D(image_list)){
		str=Planetoid::randFeature(RND_LOCAL_IMAGE);
		strcpy(buff,str.c_str());
		TNinode *himg=(TNinode*)TheScene->parse_node(buff);
		himg->init();
		planet->add_image(himg);
	}
    str=Planetoid::randFeature(RND_LOCAL_TEX);
    embed_reused(planet);
    Planetoid::popInstance(planet);
	return str;
}


std::string Planetoid::newOcean(Planetoid *planet){
	cout<<"new Ocean"<<endl;
	double level=s[0]*FEET;
	pushInstance(planet);

	TNwater *water=TheScene->getPrototype(0,TN_WATER);
	planet->terrain.set_root(water);
	OceanState *state=OceanState::newInstance();

	char buff[2045];
	buff[0]=0;

	water->setNoiseExprs(state);
	water->propertyString(buff);

	planet->terrain.set_root(0);
	planet->ocean_level=level;
	planet->ocean_auto=1;
	//state->setOceanFunction((char*)randFeature(RND_OCEAN_EXPR).c_str());

	popInstance(planet);

	return std::string(buff);
}


static std::string rndSurfaceNoise(double f){
	if(f>0.75)
		return Planetoid::randFeature(RND_SURFACE_RIDGES);
	else if(f>0.5)
		return Planetoid::randFeature(RND_SURFACE_GULLIES);
	else if(f>0.25)
		return Planetoid::randFeature(RND_SURFACE_DIMPLES);
	else
		return Planetoid::randFeature(RND_SURFACE_PIMPLES);
}

static std::string rndTilted(){
	double a=Ampl;
	double n=Nscale;
	std::string str="Point(";
	//Nscale=floor(n-Planetoid::r[6]);
	Ampl=a+0.25*Planetoid::s[6];
	str+=rndSurfaceNoise(Planetoid::r[10]);
	str+=",";
	//Nscale=floor(n-Planetoid::r[7]);
	Ampl=a+0.25*Planetoid::s[7];
	str+=rndSurfaceNoise(Planetoid::r[11]);
	str+=",";
	Ampl=a;
	//Nscale=n;
	str+=rndSurfaceNoise(Planetoid::r[12]);
	str+=")";
	return str;
}
std::string Planetoid::newRocks(Planetoid *planet,int m){
	pushInstance(planet);
	int gtype=m&GN_TYPES;
	if(gtype==0){  // [Random]
		int t=3*r[1]+0.25;
		if(t==0)
			gtype=GN_SMALL;
		else if(t==1)
			gtype=GN_MED;
		else
			gtype=GN_LARGE;
	}
	Nrocks=true;
	Planetoid::setColors();
	char buff[4096];
	double size=1e-6;
	int tex_1d_scale=16;
	int tex_2d_scale=20;
	Ampl=0.4;
	Prob=0.1;
	double sv=1.0;
	switch(gtype){
	case GN_LARGE:
		size=1e-5;
		Prob=0.05;
		sv=0.7;
		break;
	case GN_MED:
		size=0.5e-6;
		Prob=0.1;
		sv=0.8;
		Ampl=0.3;
		break;
	case GN_SMALL:
		size=1e-7;
		Prob=0.1;
		sv=0.8;
		Ampl=0.2;
		break;
	}
	double comp=0.1+0.1*s[7];
	double drop=0.3-0.5*comp;
	int type=m&TN_TYPES;
	const char *s=(type==TN_ROCKS?"rocks":"rocks3d");
	sprintf(buff,"%s(3,%g,%g,%g,%g,%g,%g,",s,size,sv,Prob,comp,drop,Ampl);
	std::string str=buff;
	Nscale=0;
	if(type==TN_ROCKS && r[9]>0.75)
		str+=rndTilted();
	else
		str+=rndSurfaceNoise(r[10]);
	str+=",-0.8)[";
	Nscale=pow(2,tex_1d_scale);
	str+=newRockBands(planet);
	str+="+";
	Nscale=pow(2,tex_2d_scale);
	str+=newRockTex(planet);
	str+="]";
	Nrocks=false;
	popInstance(planet);
	return str;
}
std::string Planetoid::newSurfaceDetail(Planetoid *planet){

	Prob=r[12]; // probability
	Noise=0.1;
	std::string str;
	if(r[6]>0.8)
		str+=newRocks(planet,GN_LARGE);
	if(r[7]>0.2)
		str+=newRocks(planet,GN_MED);
	if(r[8]>0.5)
		str+=newRocks(planet,GN_SMALL);

	//Nscale=pow(2,16);
	Nscale=16;
	pushInstance(planet);
	Planetoid::setColors();

	str+=newSurfaceBands(planet);
	str+="+";
	str+=newSurfaceTex(planet);
	str+="+";

	Nscale=20;

	str+="Z(";
	switch(planet->terrain_type){
	case GN_VOLCANIC:
		Ampl=1+r[13]; // ampl/rise/drop
		Maxs=1e-4*(1+0.5*r[14]); // max size
		str+=randFeature(RND_VOLCANOS);
		str+="+";
		Ampl=0.05;
		str+=rndSurfaceNoise(r[10]);
		break;
	case GN_CRATERED:
		Ampl=2+0.5*r[13]; // ampl/rise/drop
		Maxs=2e-5*(1+0.5*r[14]); // max size
		str+=randFeature(RND_CRATERS);
		str+="+";
		Ampl=0.05;
		str+=rndSurfaceNoise(r[10]);
		break;
	case GN_OCEANIC:
	case GN_ROCKY:
	case GN_ICY:
		Ampl=0.05;
		str+=rndSurfaceNoise(r[10]);
		break;
	}
	str+=")+";
	popInstance(planet);
	return str;
}

std::string Planetoid::newGlobalDetail(Planetoid *planet){
	std::string str="+Z(";
	Prob=r[12]; // probability
	Ampl=r[13]*size_scale; // ampl/rise/drop
	Maxs=r[14]*size_scale; // max size
	Noise=1;

	switch(planet->terrain_type){
	case GN_OCEANIC:
		Prob*=0.5; // probability
		Ampl*=0.5; // ampl/rise/drop
		Maxs*=0.5; // max size
		if(r[10]>0.8)
			str+=randFeature(RND_CRATERS);
		else if(r[10]>0.6)
			str+=randFeature(RND_VOLCANOS);
		break;
	case GN_ROCKY:
		Prob*=0.5; // probability
		Ampl*=0.5; // ampl/rise/drop
		Maxs*=0.5; // max size
		if(r[11]>0.8)
			str+=randFeature(RND_CRATERS);
		else if(r[10]>0.6)
			str+=randFeature(RND_VOLCANOS);
		break;
	case GN_VOLCANIC:
		keep_rands=true;
		Ampl+=0.5; // ampl/rise/drop
		Maxs+=0.5; // max size
		str+=randFeature(RND_VOLCANOS);
		break;
	case GN_CRATERED:
		keep_rands=true;
		Ampl+=0.5; // ampl/rise/drop
		Maxs+=0.2; // max size
		str+=randFeature(RND_CRATERS);
		break;
	case GN_ICY:
		if(r[11]>0.3)
			str+=randFeature(RND_CRATERS);
		break;
	}
	str+=randFeature(RND_MOUNTAINS);
	str+="+";
	str+=randFeature(RND_CANYONS);
	return str;
}
std::string Planetoid::newLayer(Planetoid *planet){
	//cout<<"new Layer "<<layer_cnt<<endl;
	std::string str;
	pushInstance(planet);
	Planetoid::setColors();
	tcount=0;
	layer_cnt++;
	Lbias=0.05;
	switch(planet->terrain_type){
	case GN_VOLCANIC:
		Hbias=0.001;
		break;
	case GN_CRATERED:
		Hbias=0.01;
		break;
	case GN_OCEANIC:
		Lbias=0.2;
		Hbias=0.05;
		break;
	case GN_ROCKY:
	case GN_ICY:
		Lbias=0.01;
		Hbias=0.01;
		break;
	}
	std::string var_name=randFeature(RND_LAYER_VAR);

	str=randFeature(RND_LAYER);
	// -- layer start
	// 1) pushinstance
	// 2) for each layer
	// 3) add layer header
	str+=newSurfaceDetail(planet);
	str+=randFeature(RND_FRACTAL);
	if(planet->terrain_type==GN_OCEANIC){ // snow adds too many textures for dual
		str+=newGlobalTex(planet);
	}
	else{
		planet->addTerrainVar(var_name.c_str(),randFeature(RND_GLOBAL_NOISE).c_str()); // need new variable
		tcount=0;
		str+=newDualGlobalTex(planet);
		str+="+";
		tcount=1;
		Planetoid::setColors();
		str+=newDualGlobalTex(planet);
	}
	for(tcount=-1;tcount<2;tcount+=2){
		str+="+";
		str+=newLocalTex(planet);
	}
	tcount=0;
	str+="+";
	str+=newErodeTex(planet);
	str+="+";
	str+=newHmapTex(planet);

	str+=newGlobalDetail(planet);

 	str+=")";
	str+="]";
	popInstance(planet);
	//cout<<"new Layer generated:"<<str.c_str()<<endl;

	return str;

}
std::string newPlant(int gtype){
	char buff[4096];
	buff[0]=0;
	std::string str;
	TNplant *plant = TheScene->makeObject(0,TN_PLANT|gtype);
	plant->valueString(buff);
	str=buff;
	cout<<buff<<endl;
	return str;

}
void Planetoid::newRocky(Planetoid *planet, int gtype){
	char surface[5000];
	char buff[10000];
	int nsave=lastn;
	std::string str;
	ncount=0;
	Sky *sky=0;
	str="";
	planet->terrain_type=gtype;
	gen_type=gtype;

	//cout<<"new rocky "<<planet_cnt<<endl;
	// decrease ht and max size of craters for larger planets
	size_scale=lerp(planet->size,0.001,0.01,1,0.5);
	//cout<<" "<<planet->size<<" "<<size_scale<<endl;

    switch(gtype){
    default:
    case GN_VOLCANIC:
    case GN_CRATERED:
    case GN_ROCKY:
    	if(r[2] > 0.7 && planet->size >= 0.001){
    		sky= planet->newSky(GN_THIN);
   			planet->addChild(sky);
    		if (sky->pressure >= 0.5) {
    			CloudLayer *clouds=planet->newClouds(false);
    			planet->addChild(clouds);
    	 		if(r[7]>0.25)
    	 			str+=newPlant(GN_GRASS);
    		}
     	}
    	break;
    case GN_ICY:
		//str+=newOcean(planet);
    	break;
    case GN_OCEANIC:
		sky= planet->newSky(GN_MED);
		planet->addChild(sky);
		CloudLayer *clouds;
		clouds = planet->newClouds(false);
		planet->addChild(clouds);
		if(r[7]>0.1)
 			str+=newPlant(GN_GRASS);
 		if(r[7]>0.5)
			str+=newPlant(GN_BUSH);
		if(r[8]>0.7)
			str+=newPlant(GN_TREE);
		str+=newOcean(planet);
		if(sky->pressure >=1){
			// second (low) cloud layer: ray-marched volume clouds (3D
			// sprite layers only when asked for in Generate/Replace)
			clouds = planet->newCloudLayer(GN_VOL);
			planet->addChild(clouds);
		}
		planet->calcAveTemperature();
		if(planet->temperature<400)
			str+=randFeature(RND_SNOW);
 		planet->shadow_color.set_alpha(0.5);
    	break;
    }
	//str+=randFeature(RND_FRACTAL);

    if(set_layers==0){  //auto
    	double rf=r[10];
    	num_layers=1+1.5*rf*TheScene->generate_quality;
		//num_layers=num_layers>max_layers?max_layers:num_layers;
		//num_layers+=1;
    }
    else
    	num_layers=set_layers;
    num_layers=std::max(1,num_layers);
    int layers=num_layers;
    //cout<<"layers="<<num_layers<<" "<<set_layers<<endl;
	str+=randFeature(RND_MAP);

	layer_cnt=0;
	for(int i=0;i<num_layers;i++)
		str+=newLayer(planet);


	strcpy(buff,str.c_str());
	cout<<"text generated length:"<<strlen(buff)<<endl;

	TNode *root=TheScene->parse_node(buff);
	if(root){
	    planet->terrain.set_root(root);
	    planet->terrain.init();
	}
	else
	    cout<<"error building planet surface"<<endl;

	if(planet->typeValue()==ID_PLANET){
		int moons=r[7]*2.1;
		int max_moons=TheScene->generate_quality;
		moons=moons>max_moons?max_moons:moons;
		moon_cnt=0;
		for(int i=0;i<moons;i++){
			((Planet *)planet)->addMoon(GN_RANDOM);
		}
	}
	char pname[64];
	sprintf(pname,"%s-l%d",TheScene->typeSymbol(planet->terrain_type).c_str(),layers);
	planet->setName(pname);
	planet_id=planet_cnt+lastn;
	planet->get_vars();

}

void Planet::addMoon(int gtype){
	Planet *moon=TheScene->getPrototype(this,ID_MOON);
	moon->setParent(this);
	double max_size=0.2*size;
	pushInstance(this);
	moon->size=max_size*(1-0.6*r[6]);
	moon->orbit_radius=size*(2+moon_cnt+5*r[5]);
	moon->orbit_distance=moon->orbit_radius;
	moon->orbit_phase=360*r[7];
	moon->tilt=60*r[8];
	moon_cnt++;
	if(gtype==GN_RANDOM){
		if(r[10]<0.2)
		 	gtype=GN_VOLCANIC;
		else if(r[10]<0.4)
			gtype=GN_CRATERED;
		else if(r[10]<0.6)
			gtype=GN_ROCKY;
		else if(r[10]<0.8)
			gtype=GN_OCEANIC;
		else
			gtype=GN_ICY;
	}
	cout<<"new Moon size:"<<(moon->size/size)<<endl;
	newRocky(moon,gtype);
	addChild(moon);
	popInstance(this);
}
void Planet::newGasGiant(Planet *planet, int gtype){
	cout<<"building new gas giant"<<endl;
	planet->setName("Gaseous");

	planet->day=100+90*r[2];
	planet->year=planet->day*(1+3*r[3]);
	planet->detail=6;
	planet->tilt=20*s[3];

	planet->terrain_type=GN_GASSY;
	gen_type=GN_GASSY;
	Planetoid::setColors();
	keep_rands=true;

	char buff[4096];
	if(!reuseAll()){
		std::string str=randFeature(RND_BANDS);
		strcpy(buff,str.c_str());

		TNinode *img=(TNinode*)TheScene->parse_node(buff);
		img->init();
		Render.invalidate_textures();
		planet->add_image(img);
	}
	// Surface: 1D band texture indexed by latitude (phi_bias*EQU), displaced by
	//   noise1  band edge curls (mini vortexes): twisted NABS noise
	//   noise2  spots: Voronoi, more toward the poles and asymmetric
	//           ((EQU+0.3*PHI)*...); its clamp flattens the spot interiors
	//   noise3  low frequency distortion
	// Values are those tuned in temp.spx, with small random changes.
	// vary(x,rv[,vv]): x*(1+vv*rv), rv=s[n] in [-1,1]
	//   vv defaults to v; set vv (>=0) to override v for one feature
	double v=0.0;                         // global random variation (0.15 = +-7.5%)
	auto vary=[&](double x,double rv,double vv=-1){
		return x*(1+(vv>=0?vv:v)*rv);
	};
	double a0=vary(0.8,s[2]);             // noise1 weight
	double tw=vary(0.3,s[3]);             // noise1 twist
	double a1=vary(0.096,s[4]);           // noise1 amplitude
	double a2=vary(0.5,s[6]);             // noise2 weight
	double sp=vary(0.3,s[7]);             // noise2 hemisphere asymmetry (*PHI)
	double f2=vary(2.0,s[8]);             // noise2 start (spot size)
	double b2=vary(0.452,s[9]);           // noise2 bias
	double n2=vary(0.1,s[10]);            // noise2 amplitude (spot depth)
	// noise2 cutoff (clamp): spot size and depth, very sensitive (its
	// normalization changes with it): -0.81 (as test4) +-0.02
	double c2=-0.80+0.02*(2*r[12]-1);
	double a3=vary(0.014,s[11]);          // noise3 amplitude

	char noise_expr[2048];
	sprintf(noise_expr,
		"%g*twist(%g,noise(GRADIENT|FS|NABS|SQR|TA|UNS|RO1,2.4,13,1,0.55,2.25,%g,1,0,0,1e-06))"
		"+%g*max((EQU+%g*PHI)*noise(VORONOI|FS|NEG|NABS|SCALE|UNS|RO1,%g,3,%g,0.5,2,%g,%g,0,0,1e-06),0)"
		"+noise(GRADIENT|FS|SQR|TA|RO1,1,2.5,1,0.5,2,%g,1,0,0,6.61114e-07)",
		a0,tw,a1,a2,sp,f2,b2,n2,c2,a3);
	double scale=vary(0.654133,s[12]);
	double ampl=vary(0.8,s[13],0.1);
	// 1D band texture clamped at its ends (BORDER), with a higher ampl and
	// an offset (as tuned in test.spx): more varied features, and it hides
	// the banding at the sides of the vortexes. Sensitive: too much ampl or
	// offset makes the surface look distorted or featureless
	double tampl=2.0*ampl;                // texture ampl (1.6)
	double tbias=0.476*(1+0.1*(2*r[14]-1)); // texture offset (+-10%)
	double orders=1;
	// latitude bias: negative adds features in the north polar region
	// (otherwise a little featureless): -0.4 +-25%
	double lbias=-0.4*(1+0.25*(2*r[15]-1));
	double levels=vary(2.20076,s[14]);
	double delf=vary(1.89531,s[15]);
	double dela=vary(1.20943,s[0]);
	double phi_bias=vary(0.4,s[1],0.75);
	// band latitude: belts(offset,power) replaces the Texture's phi_bias*EQU
	//   offset  moves the band mirror line off the equator so the bands
	//           differ north and south (0.05 = 9 deg, random sign)
	//   power   >1 broad bands near the equator, finer toward the poles
	double boff=vary(0.05,s[5]);
	if(r[11]>0.5)
		boff=-boff;
	double bpow=vary(1.5,2*r[13]-1);
	char belt_expr[128];
	double bk=phi_bias/(scale*ampl);      // noise is scaled by scale*ampl in shader
	sprintf(belt_expr,"+%g*belts(%g,%g)",bk,boff,bpow);
	strcat(noise_expr,belt_expr);
	std::string tname_str=randFeature(RND_TEXNAME);
	const char *tname=tname_str.c_str();
	embed_reused(planet);

	// args: scale, bump, ampl, offset, orders, orders delta, atten, bump damp,
	//       latitude bias
	// (latitude from belts(); belts weight bk from the unclamped ampl)
	sprintf(buff,"Texture(%s,BORDER|BUMP|S|TEX,%s,%g,-0.02,%g,%g,%g,%g,%g,%g,%g,0,0,0,0)",
		tname,noise_expr,
		scale,tampl,tbias,orders,levels,delf,dela,lbias);

	TNtexture *tex=(TNtexture*)TheScene->parse_node(buff);
	if(tex){
	    planet->terrain.set_root(tex);
	    planet->terrain.init();
	 }
	 else
	    cout<<"error building planet texture"<<endl;

	Sky *sky=planet->newSky(GN_MED);
	planet->addChild(sky);

	bool has_rings=r[6]>0.8;
	if(has_rings){
		Ring *ring=planet->newRing();
		planet->addChild(ring);
	}
	int moons=r[7]*4;
	int max_moons=TheScene->generate_quality;
	moons=moons>max_moons?max_moons:moons;

	moon_cnt=0;
	for(int i=0;i<moons;i++){
		planet->addMoon(GN_RANDOM);
	}
	Render.invalidate_textures();
	images.invalidate();
	images.makeImagelist();

}

//************************************************************
// Moon class
//************************************************************
Moon::Moon(Planet *m, double s, double r) : Planetoid(m,s,r)
{
#ifdef DEBUG_OBJS
	printf("Moon\n");
#endif
}
Moon::~Moon()
{
#ifdef DEBUG_OBJS
	printf("~Moon\n");
#endif
}

NodeIF *Moon::getInstance(NodeIF *prev,int type){
	lastn=getRandValue();//*1234;
	setRands();
	setParent(prev->getParent());
	size=0.1*((Planetoid *)prev)->size;
	size*=(1.00+0.9*s[7]);
	newInstance(type&GN_TYPES);
	return this;
}

void Moon::newInstance(int gtype){
	cout<<"Moon::newInstance "<<TheScene->typeSymbol(gtype).c_str()<<endl;
	makeLists();
	//initInstance();
	setRseed(r[0]);
	newRocky(this,gtype);
	setProtoValid(true);
	setNewViewObj(true);
}

//-------------------------------------------------------------
// Spheroid::set_tilt() 	set axial tilt
//-------------------------------------------------------------
void Moon::set_tilt()
{
	//return Spheroid::set_tilt();
	//TODO: fix set_tilt for clouds
	if(tilt){
		// tilt and freeze pole orientation
		// axis always points in same direction globally
		// but rotation axis transfers from x to z during orbit
		Planetoid *planet=(Planetoid *)getParent();
		TheScene->rotate(-tilt,cos(planet->orbit_angle*RPD),0,sin(planet->orbit_angle*RPD));
	}
}

//************************************************************
// Asteroid class
//************************************************************
static std::string newAsteroidColor(int gtype){
	char buff[256];
	Color c=Planetoid::colors[4];
	Nscale=0;
	Ampl=1.0;
	std::string str=rndSurfaceNoise(Planetoid::r[10]);
	sprintf(buff,"Color(%1.3f,%1.3f,%1.3f,%s)",c.red(),c.green(),c.blue(),str.c_str());

	return std::string(buff);
}

static std::string newAsteroidBands(Asteroid *a,int gtype){
	if(!reuseAll()){          // generate the bands image from colors[]
		char b[2048];
		std::string s=Planetoid::randFeature(RND_BANDS);
		strcpy(b,s.c_str());
		TNinode *img=(TNinode*)TheScene->parse_node(b);
		img->init();
		a->add_image(img);
	}
	std::string tname=Planetoid::randFeature(RND_TEXNAME);
	embed_reused(a);
	char buff[1024];
	sprintf(buff,"Texture(%s,A|NORM|LINEAR|TEX,0,0.5,2,1,0,1,2,1,0,%1.2f,%1.2f,%1.2f,%1.2f)\n",
		tname.c_str(),
		0.0,                                    // phi bias - meaningless on a solid body
		0.0,                 // ht bias
		0.1*(1+0.5*NodeIF::s[9]),              // bmp bias
		-0.05*(1+0.5*NodeIF::s[10]));           // slope bias
	return std::string(buff);
}

static std::string newShapeNoise(int gtype){          // -> noise.expr, drives makeField()
	char buff[512];
	switch(gtype){
	case GN_ICY:        // smoother, rounder - ice relaxes
		sprintf(buff,"noise(GRADIENT|NLOD,0,%1.0f,%1.2f,%1.2f,%1.2f,1,4)",
			13+2*NodeIF::r[1],0.6+0.2*NodeIF::s[2],0.55+0.10*NodeIF::s[3],1.8+0.3*NodeIF::s[4]);
		break;
	case GN_METALLIC:   // angular core fragments - fewer orders, harder falloff
		sprintf(buff,"noise(GRADIENT|SQR|NLOD,0,%1.0f,%1.2f,%1.2f,%1.2f,1,4)",
			13+2*NodeIF::r[1],0.3+0.2*NodeIF::s[2],0.40+0.10*NodeIF::s[3],2.4+0.4*NodeIF::s[4]);
		break;
	default:
	case GN_ROCKY:
		sprintf(buff,"noise(GRADIENT|NLOD,0,%1.0f,%1.2f,%1.2f,%1.2f,1,4)",
			13+3*NodeIF::r[1],0.4+0.2*NodeIF::s[2],0.50+0.10*NodeIF::s[3],2.0+0.4*NodeIF::s[4]);
		break;
	}
	return TNnoise::randomize(buff,0.3,0.0);
}

static std::string newDetailNoise(int gtype){         // -> vertex.expr, scaled by size*hscale
	char buff[512];
	double amp = (gtype==GN_ICY)?0.35:(gtype==GN_METALLIC)?0.5:0.7;
	sprintf(buff,"noise(SIMPLEX|SQR|UNS,0,%1.0f,%1.2f,%1.2f,%1.2f,1,4)",
		9+3*NodeIF::r[6],0.5+0.2*NodeIF::s[7],amp,2.2+0.4*NodeIF::s[8]);
	return TNnoise::randomize(buff,0.3,0.0);
}

Asteroid::Asteroid(Orbital *m, double s, double r):
		vboVertices(0),Spheroid(m,s)
{
	orbit_radius=r;
	rnoise=nullptr;
	vnoise=nullptr;
	color=nullptr;
	tree=nullptr;
	hscale=0.5;
	symmetry=1;
	detail=3;
	vboDirty=true;
	uploadedVertexCount=0;
	noiseScale=1.0;
	noiseOffset=0.0;
	maxDepth=16;
	adaptDepth=maxDepth;
	adaptDetail=detail;
	shadow_mode=false;
	shadow_start=false;
	minHeight=size;
	jumpSeed=false;
	meshBoundsZn=0;
	meshBoundsZf=0;
	meshBoundsValid=false;
	surfaceR=size;
	// Identity matrix — replaced by render_object() on the first render frame.
	memset(savedInvMVP, 0, sizeof(savedInvMVP));
	savedInvMVP[0]=savedInvMVP[5]=savedInvMVP[10]=savedInvMVP[15]=1.0;
	terrain_type=GN_ROCKY;
}
//-------------------------------------------------------------
// Asteroid::~Asteroid - destructor
//-------------------------------------------------------------
Asteroid::~Asteroid()
{
    if(tree) {
        delete tree;
        tree = nullptr;
    }
}

//-------------------------------------------------------------
// Asteroid::[get,set]{R,V]NoiseFunction - called from wx window
//-------------------------------------------------------------
//RNoise
int Asteroid::getRNoiseFunction(char *buff){
	TNvar *var=exprs.getVar((char*)"noise.expr");
	buff[0]=0;
	if(var){
		TNode *expr=var->getExprNode();
		if(!expr)
			expr=var->right;
		expr->valueString(buff);
		return 1;
	}
	else
		return 0;
}
void Asteroid::setRNoiseFunction(char *expr){
	TNvar *var=exprs.getVar((char*)"noise.expr");
	if(var)
		var->setExpr(expr);
	else
		var=addExprVar("noise.expr",expr);
	var->applyExpr();
    rnoise=var->right;
}
// VNoise
void Asteroid::setVNoiseFunction(char *expr){
	TNvar *var=exprs.getVar((char*)"vertex.expr");
	if(var)
		var->setExpr(expr);
	else
		var=addExprVar("vertex.expr",expr);
	var->applyExpr();
    vnoise=var->right;
}
int Asteroid::getVNoiseFunction(char *buff){
	buff[0]=0;
	TNvar *var=exprs.getVar((char*)"vertex.expr");
	if(var){
		TNode *expr=var->getExprNode();
		if(!expr)
			expr=var->right;
		expr->valueString(buff);
		return 1;
	}
	else
		return 0;
}
//-------------------------------------------------------------
// Asteroid::get_vars() / set_vars()
// detail ("resolution") and maxDepth ("maxdepth") are user LOD settings.
// Orbital defaults resolution to 1 (too fine for MC cells) so override
// with asteroid defaults, and persist maxdepth.
//-------------------------------------------------------------
void Asteroid::get_vars(){
	Spheroid::get_vars();
	VGET("resolution",detail,3);
	double md;
	VGET("maxdepth",md,16);
	maxDepth=(int)(md+0.5);
	if(maxDepth<1)  maxDepth=1;
	if(maxDepth>20) maxDepth=20;
}
void Asteroid::set_vars(){
	Spheroid::set_vars();
	VSET("resolution",detail,3);
	double md=maxDepth;
	VSET("maxdepth",md,16);
}
//-------------------------------------------------------------
// Asteroid::invalidate() invalidate
//-------------------------------------------------------------
void Asteroid::invalidate(){
	NodeIF::invalidate();
	texs.reset();
	terrain.getChildren((int)ID_TEXTURE,texs);
	color=terrain.getChild(ID_COLOR);
	terrain.init();
	rebuild();
}

//-------------------------------------------------------------
// Asteroid::init() set variables on open or rebuild
//-------------------------------------------------------------
void Asteroid::init(){
	Orbital::init();
	texs.reset();
	terrain.getChildren((int)ID_TEXTURE,texs);
	terrain.init();
	terrain.init_render();
	terrain.set_eval_mode(0);
	color=terrain.getChild(ID_COLOR);
	TNvar *var=exprs.getVar((char*)"noise.expr");
	if(var)
		rnoise=var->right;
	else
		setRNoiseFunction("noise(GRADIENT|NLOD,0,14,0.5,0.5,2,1,4)");

	var=exprs.getVar((char*)"vertex.expr");
	if(var)
		vnoise=var->right;
	else
		vnoise=0;

	cout<<"=== ASTEROID INIT ===" << endl;
	cout<<"size: " << size << endl;
	cout<<"textures:"<<texs.size<<endl;
	cout<<"color:"<<(color?true:false)<<endl;
	cout<<"vnoise:"<<(vnoise?true:false)<<endl;
	cout<<"rnoise:"<<(rnoise?true:false)<<endl;

	rebuildTree();

	// Restore surfaceR from saved gndlvl: surfaceR = size + gndlvl.
	// gndlvl is restored from the scene file before init() is called,
	// so this is exact regardless of noise field sampling error.
	// Only sample the field for non-file contexts (e.g. first creation).
	if(TheScene->viewtype == SURFACE){
	    double sr = size + TheScene->gndlvl;
	    if(sr > size * (1.0 + max_height()))
	        sr = size * (1.0 + max_height());  // clamp to valid range
	    surfaceR = (sr > size * 0.5) ? sr : size;
	} else {
	    surfaceR = size;
	}

}
//-------------------------------------------------------------
// Asteroid::init_view() set parameters for change in viewtype
//-------------------------------------------------------------
void Asteroid::init_view(){
	// Let Spheroid::init_view() set minh, maxht, zoom, strides etc.
	Spheroid::init_view();
	TheScene->minh=0.5*MILES;

	if(TheScene->changed_file())
		return;  // init() already set surfaceR from saved gndlvl

	if(TheScene->viewtype == SURFACE){
		// Spheroid::init_view() calls height(theta,phi) which may return a negative
		// value if the orbital camera angle points to a concave part of the surface.
		// Override: place camera at 5000ft above the nominal sphere surface.
		// scale() will call updateSurfaceR() each frame to correct surfaceR precisely.
		surfaceR            = 2*size;   // conservative — scale() corrects immediately
		TheScene->gndlvl    = 0;
		TheScene->height    = 200*MILES;
	}
	else{
		TheScene->height=size * (4.0 + 2*max_height());
	}
	//if(TheScene->changed_view())
	//	MCGenerator::maxDistance=0;
	TheScene->elevation=TheScene->height+TheScene->gndlvl;
	TheScene->radius=size+TheScene->elevation;
	//cout<<"Asteroid::init_view() gl:"<<TheScene->gndlvl/MILES<<" ht"<<TheScene->height/MILES<<endl;

}

//-------------------------------------------------------------
// Asteroid::init_render()   render setup
//-------------------------------------------------------------
void Asteroid::init_render()
{
	visit(&Object3D::init_render);

 	if(!isEnabled())
 		return;
 	double dp=0;
	double dpmin=1,dpmax=-1;
	Raster.blend_factor=Raster.darken_factor=0;

	if(TheScene->viewobj==this){
		Point lp;
		Point vp=TheScene->vpoint;
		for(int i=0;i<Lights.numLights();i++){
			Point c=point.mm(TheScene->invViewMatrix);
			Point cv=vp-c;
			cv=cv.normalize();
		    Point l=Lights[i]->point.mm(TheScene->invViewMatrix);
		    Point cl=l-c;
		    cl=cl.normalize();
			double dpl=-cv.dot(cl);
			dpmax=dpl>dpmax?dpl:dpmax;
			dpmin=dpl<dpmin?dpl:dpmin;
		}
		if(dpmin<=0 && dpmax<=0)
			dp=dpmax;
		else
			dp=dpmin;
		Raster.set_ldp(dp);
	}
}
//-------------------------------------------------------------
// Asteroid::move_focus() position camera at cursor hit point
// selm = Point(theta, phi, gndlvl) from get_focus(), matching Spheroid convention.
// gndlvl = surfaceR - size (surface deviation above nominal radius).
//-------------------------------------------------------------
void Asteroid::move_focus(Point &selm)
{
    if(!tree || !tree->root || TheScene->viewobj != this)
        return;
    // difference current-target ht
    double dh=TheScene->elevation-selm.z;
    double minht=1*MILES;
    double curht=TheScene->height;
    double ht=curht;

	Point m=selm;
	m.z+=radius();
	m=m.rectangular();
	Point p=m.mm(TheScene->ModelMatrix.values())+point;

	double dz=p.length();

	TheScene->theta=selm.x;
	TheScene->phi=selm.y;
	TheScene->gndlvl=selm.z;
	TheScene->clr_moved();  	     // don't need new gndlvl from Map.set_scene
	TheScene->set_changed_detail();  // but still need to turn on Map.adapt

	// Scene::change_view() sets changed_position() before calling us -- that is
	// the "goto" button. Scene::move_selected() explicitly CLEARS it before
	// calling us -- that is dragging the marker. Only a goto may change the
	// camera distance, and in ORBITAL it must not close in at all: that is the
	// SURFACE goto's job. Using the same standoff as init_view() also makes
	// repeated orbital gotos idempotent instead of creeping closer each press.
	if(TheScene->viewtype==ORBITAL){
		if(TheScene->changed_position())
			ht=size*(4.0 + 2*max_height());
		// else keep curht -- a marker drag must not zoom either
	}
	else if(dh>0)
		ht=0.25*dh; // surface goto: move closer

	ht=ht<minht?minht:ht;
	TheScene->height=ht;
	TheScene->elevation=TheScene->height+TheScene->gndlvl;
	TheScene->radius=size+TheScene->elevation;

	surfaceR  = size + selm.z;
	minHeight = minht;
	jumpSeed  = true;   // hold the seeded surfaceR until the mesh rebuilds here
	//cout<<"Asteroid::move_focus ht old:"<<curht/MILES<<" target:"<<selm.z/MILES<<" delta:"<<dh/MILES<<" new:"<<ht/MILES<<endl;

}
//-------------------------------------------------------------
void Asteroid::set_lighting(){
    Orbital::set_lighting();
    Lights.setAttenuation(point);

    Lights.setShininess(shine);
	Lights.mixSpecular(specular);

	Lights.mixDiffuse(diffuse);
	Lights.setAmbient(ambient);
}

//-------------------------------------------------------------
// Asteroid::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Asteroid::adapt_pass()
{
    clr_selected();
    if(TheScene->viewobj==this)
        select_pass(FG0);
    return selected();
}

//-------------------------------------------------------------
// Asteroid::render_pass() select for scene pass
//-------------------------------------------------------------
int Asteroid::render_pass()
{
	clr_selected();
    if(TheScene->viewobj==this)
        select_pass(FG0);
    return selected();
}

//-------------------------------------------------------------
// Asteroid::selection_pass() select for scene pass
//-------------------------------------------------------------
int Asteroid::selection_pass() {
	return Spheroid::selection_pass();
}

//-------------------------------------------------------------
// Asteroid::render_pass() select for shadow pass
//-------------------------------------------------------------
int Asteroid::shadow_pass(){
    clr_selected();
    if(TheScene->viewobj==this)
        select_pass(FGS);
    return selected();
}

double Asteroid::far_height() {
    return size;
}

double Asteroid::max_height() {
    return 2*hscale;  // factor in noise
}
double Asteroid::height(double t, double p)
{
    if(!tree) return 0;
    double tr = (t + 180.0) * RPD;
    double pr = p * RPD;
    double sr_est = size * (1.0 + max_height());
    Point dir(
        sr_est * cos(pr) * sin(tr),
        sr_est * sin(pr),
        sr_est * cos(pr) * cos(tr)
    );
    return sampleSurfaceR(dir) - size;  // deviation from nominal radius, same units as map->elevation
}

//-------------------------------------------------------------
// Asteroid::sampleSurfaceR()
// Sample the isosurface field along an arbitrary world-space
// direction to find the surface radius from center in that direction.
// dir should point from asteroid center toward (or past) the surface.
//-------------------------------------------------------------
double Asteroid::sampleSurfaceR(Point dir)
{
    double camLen = dir.length();
    if(!tree || camLen < 1e-10)
        return size * (1.0 + max_height() * 0.5);

    double scale2 = 2.0 * size;
    SurfaceFunction& f = tree->field;
    int seed = TheNoise.rseed;
    TheNoise.rseed = rseed;

    // Normalize to a unit direction, then scan from just outside the envelope
    // inward to center. Independent of camera distance.
    Point dirN = dir * (1.0 / camLen);
    double envelope = size * (1.0 + max_height());

    const int STEPS = 8;
    double flo = f(dirN.x*envelope/scale2, dirN.y*envelope/scale2, dirN.z*envelope/scale2);
    double tlo = 0.0, thi = envelope;
    for(int i = 1; i <= STEPS; i++){
        double t = envelope * (1.0 - (double)i/STEPS);  // scan inward from envelope to center
        Point fp(dirN.x*t/scale2, dirN.y*t/scale2, dirN.z*t/scale2);
        double fv = f(fp.x, fp.y, fp.z);
        if(fv <= 0.0 && flo > 0.0){
            tlo = envelope*(i-1.0)/STEPS;
            thi = envelope*(double)i/STEPS;
            break;
        }
        flo = fv;
    }
    for(int i = 0; i < 6; i++){
        double tm = 0.5*(tlo+thi);
        Point fp(dirN.x*tm/scale2, dirN.y*tm/scale2, dirN.z*tm/scale2);
        double fv = f(fp.x, fp.y, fp.z);
        if(fv > 0.0) tlo = tm; else thi = tm;
    }
    TheNoise.rseed = seed;
    double result=0.5*(tlo+thi);  // surface radius from center along dirN
    cout<<"sampleSurfaceR:"<<result<<endl;
    return result;
}
//-------------------------------------------------------------
// Asteroid::surfaceRByRaycast()
// Cast a ray from just outside the envelope, inward toward the
// center, along the given direction, and return the world-space
// radius of the closest triangle hit. Unlike sampleSurfaceR()
// (which scans the raw field) this hits the actual rendered mesh,
// so it includes the vnoise displacement from applyAttributes()
// and needs no field evaluation. Returns <0 on a miss.
//-------------------------------------------------------------
double Asteroid::surfaceRByRaycast(Point dir)
{
    if(!tree || !tree->root)
        return -1.0;
    double len = dir.length();
    if(len < 1e-10)
        return -1.0;

    double scale2   = 2.0 * size;
    double envelope = size * (1.0 + max_height());

    // raycast space == tri.vertices space == world / (2*size), center at origin.
    Point dirN   = dir * (1.0 / len);                 // center -> surface direction
    Point origin = dirN * (envelope * 1.05 / scale2); // just outside the envelope
    Point ray    = dirN * -1.0;                       // inward, toward center

    Point hit_local;
    double result=-1;
    if(tree->raycast(origin, ray, hit_local))
        result=hit_local.length() * scale2;           // world-space surface radius
    //cout<<"surfaceRByRaycast:"<<result/MILES<<" "<<dir<<endl;
    return result;                                       // miss

}
//-------------------------------------------------------------
// Asteroid::updateSurfaceR()
// Update surfaceR for the current camera position. Prefer a mesh
// raycast (accurate, includes vnoise); fall back to the raw-field
// scan only if the ray misses (e.g. mesh not built yet).
//-------------------------------------------------------------
void Asteroid::updateSurfaceR()
{
    Point cam_w = TheScene->spoint;

    double r = surfaceRByRaycast(cam_w);
    surfaceR = (r > 0.0) ? r : sampleSurfaceR(cam_w);
}
//-------------------------------------------------------------
// Asteroid::scale() set znear, zfar
//-------------------------------------------------------------
int Asteroid::scale(double& znear, double& zfar) {
	if(TheScene->viewobj != this || TheScene->bgpass==0) // we don't allow group participation
		return OUTSIDE;
    const double rmax = size * (1.0 + max_height());            // envelope (peaks)
    const double rmin = std::max(size * (1.0 - max_height()),   // valleys
                                 size * 0.1);

    double ht=0;
	if(TheScene->changed_file()){
		ht=TheScene->height;
		surfaceR=TheScene->gndlvl+size;
		//TheScene->radius=surfaceR+TheScene->height;
		// Freshly loaded: init() already set surfaceR from the saved gndlvl. Trust it
		// (selm is stale right after a load, and the mesh may still be coarse).
	}
	else if(jumpSeed){
		// Just jumped to a picked target; mesh not yet rebuilt here. selm.z is the
		// picked mesh radius (includes vnoise, correct frame) — hold it until
		// adapt_object() rebuilds and clears jumpSeed.
		surfaceR = size + TheScene->selm.z; // should already be set in move_focus
		ht = TheScene->radius - surfaceR;
	}
	else{
		updateSurfaceR();   // steady flight: mesh raycast below the current eye
		ht = TheScene->radius - surfaceR;
	}

	// ---- height bookkeeping (asteroid analog of Map::set_scene) ----
	// Movement updates TheScene->radius only; recompute height/elevation/gndlvl from
	// it here so the HT readout tracks movement and saves capture the right values.
	ht=std::max(ht, TheScene->minh);

	TheScene->radius    = surfaceR + ht;       // clamp out of the ground
	TheScene->gndlvl    = surfaceR - size;
	TheScene->elevation = TheScene->radius - size;
	TheScene->height    = TheScene->radius-(size+TheScene->gndlvl);

	//cout<<"radius:"<<TheScene->radius/MILES<<" gndlvl:"<<TheScene->gndlvl/MILES<<" ht:"<<TheScene->height/MILES;

	//TheScene->minr = TheScene->surface_view() ? surfaceR : rmax;

    znear=0.1*TheScene->height;
    double envelope = size * (1.0 + max_height());

    double r         = TheScene->radius;
//   double dcam = meshBoundsValid ? (TheScene->xpoint - meshBoundsCam).length() : 1e30;
//   if(meshBoundsValid && dcam < 0.25*meshBoundsZf){
//	   znear = 0.25 * std::max(meshBoundsZn - dcam, 4.0*FEET);
//	   zfar  = (meshBoundsZf + dcam) * 1.05;
//   }
   if(!TheScene->changed_view()&& MCGenerator::maxDistance>0){
 	   znear = 0.25*MCGenerator::minDistance;
 	   zfar  = 2*MCGenerator::maxDistance;
   }
   else{
	   double horizonSq = r*r - rmin*rmin;
	   zfar  = (horizonSq > 0) ? 1.1*sqrt(horizonSq) : 2.0*envelope;
	   zfar += envelope;
	   znear = std::max(0.01*TheScene->height, 4.0*FEET);
   }
   if(znear < zfar/50000.0)
	   znear = zfar/50000.0;   // safety: never collapse the range

   TheScene->minr = surfaceR + TheScene->minh;
   //cout<<" zn:"<<znear/MILES<<" zf:"<<zfar/MILES<<" ratio:"<<zfar/znear<<" minr:"<<TheScene->minr/MILES;

 	//cout<<" surfaceR:"<<surfaceR/MILES<<" ht:"<<ht/MILES<<" minr:"<<TheScene->minr/MILES<<endl;
    setvis(OUTSIDE);
    return OUTSIDE;
}

//-------------------------------------------------------------
// Asteroid::setProgram() set up shaders
//-------------------------------------------------------------
bool Asteroid::setProgram(){
    if(!Raster.do_shaders)
        return false;

    if(shadow_mode)
        return false;
    char defs[1024] = "";
    sprintf(defs, "#define NLIGHTS %d\n#define LMODE %d\n",
            Lights.size, Render.light_mode());

    if(Raster.shadows() && Raster.twilight() && !TheScene->light_view() && !TheScene->test_view())
    	sprintf(defs+strlen(defs), "#define SHADOWS\n");

    if(Raster.hdr())
        sprintf(defs+strlen(defs), "#define HDR\n");

    GLSLMgr::setDefString(defs);

    // === initProgram pass — count textures and bumps ===
    int tid = 0;
    int pid = 0;
    int nbumps = 0;
    bool cvalid = false;
    if(color && color->isEnabled())
        cvalid = true;
    nbumps = 0;
    Texture::reset();  // reset texture system state
    if(Render.textures()){
        for(int i = texs.size-1; i >= 0; i--){  // reverse like rocks
            TNtexture *tntex = (TNtexture*)texs[i];
            Texture *texture = tntex->texture;
            if(!tntex->isEnabled()) continue;
            texture->set3D();
            TerrainProperties::tid = tid;
            if(texture->bump_active && Render.bumps())
                nbumps++;
            texture->tid = tid;
            tntex->eval();
            texture->initProgram();
            tid++;
        }
    }

    // Build defs with final counts
    char texdefs[256];
    if(cvalid)
        sprintf(texdefs, "#define COLOR\n#define NTEXS %d\n#define NBUMPS %d\n",
                tid, nbumps);
    else
        sprintf(texdefs, "#define NTEXS %d\n#define NBUMPS %d\n", tid, nbumps);
    strcat(GLSLMgr::defString, texdefs);

    GLSLMgr::loadProgram("asteroid.vert", "asteroid.frag");

    GLhandleARB program = GLSLMgr::programHandle();
    if(!program){
        return false;
    }
    GLSLMgr::loadVars();
    GLSLMgr::setProgram();

    // === setProgram pass — set texture uniforms ===
    tid=0;
    if(Render.textures()){
        for(int i = texs.size-1; i >= 0; i--){
            TNtexture *tntex = (TNtexture*)texs[i];
            Texture *texture = tntex->texture;
            if(!tntex->isEnabled()) continue;
            TerrainProperties::tid = tid;
            texture->eval();
            texture->pid = pid;
            texture->setProgram();
           // set instance & active to the same value
            char str[64];
			sprintf(str, "tex2d[%d].instance", i);
			GLint loc = glGetUniformLocationARB(program, str);
			if(loc >= 0) glUniform1iARB(loc, 0);
			sprintf(str, "tex2d[%d].active", i);
			loc = glGetUniformLocationARB(program, str);
			if(loc >= 0) glUniform1iARB(loc, 0);
            pid++;
            tid++;

        }
    }

    // === Set uniforms ===
    GLSLVarMgr vars;

    vars.newFloatVec("Diffuse",
        diffuse.red(), diffuse.green(), diffuse.blue(), diffuse.alpha());
    vars.newFloatVec("Ambient",
        ambient.red(), ambient.green(), ambient.blue(), ambient.alpha());
    vars.newFloatVec("Specular",
         specular.red(), specular.green(), specular.blue(), specular.alpha());
    vars.newFloatVec("Shadow",
        shadow_color.red(), shadow_color.green(), shadow_color.blue(),
		shadow_color.alpha());
    vars.newFloatVar("hdr_min", (float)Raster.hdr_min);
    vars.newFloatVar("hdr_max", (float)Raster.hdr_max);

    float wscale = 0.5f * TheScene->window_height / tan(RPD * TheScene->fov / 2.0);

    vars.newFloatVar("wscale",           wscale);

    vars.newFloatVar("textureScale",     (float)(size));
    vars.newBoolVar("lighting",          Render.lighting());

    vars.setProgram(program);
    vars.loadVars();

    GLSLMgr::setFBOReadWritePass();

    return true;
}

//-------------------------------------------------------------
// Asteroid::rebuildTree() rebuild
//-------------------------------------------------------------
void Asteroid::rebuildTree(){
	if(tree)
		delete tree;
	calibrateNoise();
	tree = new MCObjTree();
	field = makeField();
	tree->init(Point(0, 0, 0),2*size,2.0,field,0,rseed);
	MCGenerator::resetStats();
}

//-------------------------------------------------------------
// Asteroid::adapt_object() adapt mesh
//-------------------------------------------------------------
void Asteroid::adapt_object(){
    if(!tree) {
        return;
    }

	// maxDepth and detail are the user's settings (MaxDepth choice, Grid slider)
	// and represent NORMAL quality. render_quality only offsets them -- it must
	// NOT overwrite them, or the UI values are discarded every adapt.
	// Offsets match the old hard-coded table relative to NORMAL (16 / 3.0).
	double detailScale=1.0;
	int    depthOffset=0;
	switch(TheScene->render_quality){
	case DRAFT:
		MCGenerator::csi_hole_patch_threshold=0;
		depthOffset=-2;
		detailScale=4.0/3.0;
		break;
	default:
	case NORMAL:
		MCGenerator::csi_hole_patch_threshold=4;
		depthOffset=0;
		detailScale=1.0;
		break;
	case HIGH:
		MCGenerator::csi_hole_patch_threshold=5;
		depthOffset=2;
		detailScale=2.5/3.0;
		break;
	case BEST:
		MCGenerator::csi_hole_patch_threshold=6;
		depthOffset=4;
		detailScale=2.0/3.0;
		break;
	}
	adaptDepth  = std::max(2, std::min(24, maxDepth+depthOffset));
	adaptDetail = detail*detailScale;
	if(adaptDetail < 0.25)
		adaptDetail = 0.25;

	MCGenerator::csi_margin_minPixels = adaptDetail * 1.33;

    // Asteroid uses its own MC id table (mcIdtbl), not Raster.idtbl.
    // Clear Raster.idtbl so Scene::select()'s surface_view idvalues() branch
    // doesn't find stale MapNode* pointers from a previous planet/moon adapt
    // and crash trying to call theta()/phi() on them.
    if(TheScene->viewobj == this)
        Raster.reset_idtbl();

    bool moved = TheScene->moved();
    bool changed = TheScene->changed_detail()||TheScene->changed_view();

    if(changed){
        rebuildTree();
        vboDirty = true;
    }

    if (shadow_mode && !shadow_start) {
       moved = false;
       changed = false;
    }
    if(!moved && !vboDirty)
        return;

    MCGenerator::minDistance = 0;  // reset so this adapt gets a fresh minimum
    MCGenerator::maxDistance = 0;  // reset so this adapt gets a fresh minimum

    Point xpoint = TheScene->xpoint;

    Point asteroidWorld = this->point;
    Point up,right, forward;
	up=xpoint.normalize();
	if (fabs(up.z) < 0.9)
		right = Point(up.y, -up.x, 0).normalize();
	else
		right = Point(0, up.z, -up.y).normalize();
	forward = Point(up.y * right.z - up.z * right.y,
					up.z * right.x - up.x * right.z,
					up.x * right.y - up.y * right.x);
    MCObjAdaptFlags::setDirections(asteroidWorld-xpoint,right,forward,up);

    int seed = TheNoise.rseed;
    TheNoise.rseed=rseed;

#ifdef USE_IDTABLE
    MCObjAdaptFlags flags=MCObjAdaptFlags(false,true,true,true);

    bool isInitialBuild = (tree->root && !tree->root->meshValid &&
                           tree->root->isLeaf());
    double rsum=0;
    double asum=0;
    double t0=0;
    double t1=0;
    if (isInitialBuild) {
        // Progressive loop for initial build: coarse-to-fine with ID readback gating.
        int startDepth = 2;
        int max_cycles = adaptDepth - startDepth + 1;
        for (int cycle = 0; cycle < max_cycles; cycle++) {
            int cycleDepth = startDepth + cycle;
            t0=clock();
            tree->render_ids(2.0*size, xpoint);
            rsum+=clock()-t0;
            t1=clock();
            tree->adapt(xpoint, TheScene->wscale, hscale, adaptDetail, cycleDepth, flags);
            asum+=clock()-t1;
        }

    } else {
    	t0=clock();
        tree->render_ids(2.0*size, xpoint);
        t1=clock();
        tree->adapt(xpoint, TheScene->wscale, hscale, adaptDetail, adaptDepth, flags);
        asum+=clock()-t1;
    }
   // cout<<"rsum:"<<rsum/CLOCKS_PER_SEC<<" asum:"<<asum/CLOCKS_PER_SEC<<endl;


#else
    MCObjAdaptFlags flags=MCObjAdaptFlags(false,true,true,false);
    tree->adapt(xpoint, TheScene->wscale, hscale, adaptDetail, adaptDepth, flags);
#endif
    // Refresh the id table against the FINAL adapted mesh. The render_ids calls
     // above all run BEFORE their adapt, so mcIdtbl/mcPixels otherwise lag one
     // subdivision behind and pixelLeaf() resolves stale/freed cells.
    //MCGenerator::resetStats();

    MCGenerator::maxDepth=adaptDepth;
    tree->render_ids(2.0*size, xpoint);
    tree->countCells();
    TheNoise.rseed=seed;
    minHeight=MCGenerator::minDistance;   // nearest leaf cell distance; scale() uses this directly
    jumpSeed=false;                       // mesh now rebuilt at the current position

#ifdef PRINT_ASTEROID_STATS
    MCGenerator::printStats();
    if(!changed)
    	MCGenerator::resetStats();
#endif
    vboDirty = true;
 }

//-------------------------------------------------------------
// Asteroid::render_object() render mesh
//-------------------------------------------------------------
void Asteroid::render_object(){
	static int num_shadows=0;
	extern int test7;
    if(!tree || !tree->root)
        return;

    if(vboDirty)
    	buildVBO();

    // Capture the render-frame inverse MVP for use in get_focus().
    // get_focus() runs during GL_SELECT where the matrix state is a pick
    // matrix — we need the proper perspective matrix for correct unprojection.
    if(!TheScene->buffers_mode()){
        memcpy(savedInvMVP, TheScene->InvModelViewProjMatrix.values(), 16*sizeof(GLdouble));
        memcpy(savedMVP,    TheScene->ModelViewProjMatrix.values(),    16*sizeof(GLdouble));
    }

    Hscale = hscale;
    Rscale = size * hscale;
    Gscale = 1.0 / Rscale;

    if(TheScene->buffers_mode()){
		if(Render.draw_szvals())
			render_zvals();         // Step 1: light POV depth
		else if(Render.draw_normals())
			render_shadows();       // Step 2: eye POV shadow comparison
		return;
	}
    glPushAttrib(GL_ALL_ATTRIB_BITS);

    if(MCGenerator::wireframe)
		glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

	if(Render.lighting())
		glEnable(GL_LIGHTING);
	else
		glDisable(GL_LIGHTING);

	glEnable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    //glDisable(GL_CULL_FACE);
   glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    if (Raster.do_shaders) {
    	Raster.shadow_value = shadow_color.alpha();
    	Raster.shadow_color = shadow_color;
    	Raster.shadow_color.set_alpha(1);
    	Raster.shadow_darkness = 1.0;
        glEnable(GL_BLEND);
        set_lighting();
		setProgram();
	} else {
		glDisable(GL_BLEND);
		glUseProgram(0);
	}

    drawVBO();
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glPopAttrib();
}

Bounds *Asteroid::bounds(){
	static Bounds asteroid_bounds;
    double d = TheView->epoint.distance(point);
    double mh = size * (1.0 + max_height());
    asteroid_bounds.zn = std::max(d - mh, size * 0.001);
    asteroid_bounds.zf = d + mh;
    return &asteroid_bounds;
}

//-------------------------------------------------------------
// Asteroid::select()
// Register this asteroid in the GL selection buffer so it can
// be picked by mouse click, then also handle the FG (surface)
// selection pass.  For object-level picking we just draw the
// VBO; per-surface picking is done via raycast in set_focus().
//-------------------------------------------------------------
void Asteroid::select()
{
    set_ref();
    if (!isEnabled()||!included())
    	return;

    if (vboVertices && uploadedVertexCount > 0) {
    	TheScene->pushMatrix();

		set_tilt();
		set_rotation();
		setMatrix();

        // Reset the Raster ID table so MC node IDs from render_ids() don't
        // get misinterpreted as MapNode theta/phi in Scene::select()'s
        // surface_view idvalues() path.
        Raster.reset_idtbl();

    	int id = Raster.set_id();
        Raster.set_data((MapNode*)this);
        glLoadName(id);

        // GL_SELECT is incompatible with GLSL shaders -- the selection
        // mechanism only works with the fixed-function pipeline.
        // Disable any active shader program before drawing.
        glUseProgram(0);

        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_TEXTURE_1D);
        glBindBuffer(GL_ARRAY_BUFFER, vboVertices);
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, sizeof(GLVertex),
                        (void*)offsetof(GLVertex, pos));
        glDrawArrays(GL_TRIANGLES, 0, uploadedVertexCount);
        glDisableClientState(GL_VERTEX_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glPopAttrib();
        TheScene->popMatrix();
    }
}


//-------------------------------------------------------------
// Asteroid::get_focus()
// Resolve a surface pick the way the Map/OctTree do: read back the cell
// rendered at the cursor pixel (frontmost, from render_ids' id image) and
// intersect only that cell. This avoids the whole-tree raycast grazing
// through an LOD-boundary crack to the far side of the body.
// Returns Point(theta, phi, gndlvl), gndlvl = surfaceR - size.
//-------------------------------------------------------------
Point Asteroid::get_focus(void *v)
{
    if (!tree || !tree->root)
        return Point(TheScene->theta, TheScene->phi, TheScene->gndlvl);

    // If no render frame has completed yet, savedInvMVP is identity — skip pick.
    bool validMVP = (savedInvMVP[1] != 0.0 || savedInvMVP[4] != 0.0 ||
                     savedInvMVP[2] != 0.0);
    if (!validMVP)
        return Point(TheScene->theta, TheScene->phi, TheScene->gndlvl);

    double scale = 2.0 * size;
    Point  cam_w = TheScene->xpoint;

    double sx = TheScene->selp.x;
    double sy = TheView->viewport[3] - TheScene->selp.y;

    MCObjNode *leaf = tree->pixelLeaf((int)TheScene->selp.x, (int)TheScene->selp.y);
    if (!leaf || !leaf->meshValid || leaf->mesh.empty())   // off-surface or stale id table
        return Point(TheScene->theta, TheScene->phi, TheScene->gndlvl);

	// Cells are ~1-2 px, so any vertex of the picked cell is the surface point.
	// tri.vertices are MC/local ([-0.5,0.5], surface ~0.5); * scale -> world.
	const MCTriangle& t0 = leaf->mesh[0];
	Point hit_world = (t0.vertices[0] + t0.vertices[1] + t0.vertices[2]) * (scale / 3.0);

	double sr     = hit_world.length();
	Point  sph    = hit_world.spherical();
	double theta  = sph.y - 180.0;
	double phi    = sph.x;
	double gndlvl = sr - size;
	//printf("HIT  theta=%.3f phi=%.3f gnd=%.4f  (screen %.0f,%.0f)\n",
	//	   theta, phi, gndlvl/MILES, sx, sy);
	return Point(theta, phi, gndlvl);
}

//-------------------------------------------------------------
// Asteroid::set_focus()
// Called each frame while this object is selected.  Ray-casts
// the screen-click against the MC mesh, draws a crosshair at
// the hit point, and displays straight-line distance.
//-------------------------------------------------------------
void Asteroid::set_focus(Point &selm)
{
	// selm = Point(theta, phi, gndlvl) from get_focus(), same as Spheroid.
    // Just delegate — Spheroid::set_focus reconstructs world position from
    // selm using radius() (which returns size) and ModelMatrix, draws crosshair.

    Spheroid::set_focus(selm);
}

void Asteroid::render_zvals(){
	if(Raster.shadow_vcnt==0){
		shadow_start=true;
	}

	shadow_mode=true;

    Raster.setShadowProgram("asteroid_shadows.vert", 0, 0);
    Raster.setProgram(Raster.PLACE_SHADOWS);

    glPushAttrib(GL_ALL_ATTRIB_BITS);

	int cmask[4];
	glGetIntegerv(GL_COLOR_WRITEMASK,cmask); // get original color mask (usually all true)
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); // disable writing to color buffer
	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);

    drawVBO();

	glColorMask(cmask[0], cmask[1], cmask[2], cmask[3]); // restore original color mask

	glPopAttrib();

	shadow_start=false;
	shadow_mode=false;
}

void Asteroid::render_shadows(){
	shadow_mode=true;
	Raster.setShadowProgram("asteroid_shadows.vert",0,0);
    Raster.setProgram(Raster.PLACE_SHADOWS);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);

	drawVBO();
    glPopAttrib();
	shadow_mode=false;
}

//-------------------------------------------------------------
// Asteroid::applyAttributes() set color, vertex disolacement
//-------------------------------------------------------------
void Asteroid::applyAttributes(std::vector<MCTriangle>& mesh){
    bool setVertexColor = (color && color->isEnabled());
    bool doDisplace = vnoise;
    if(!setVertexColor  && !doDisplace) return;
    double hs=Hscale;
    Hscale=0;

    for(auto& tri : mesh){
        for(int v=0; v<3; v++){
        	Point np(tri.vertices[v].x, tri.vertices[v].y, tri.vertices[v].z);
            TheNoise.set(np);
            if(doDisplace){
				SINIT;
				vnoise->eval();
				Point dir = tri.vertices[v].normalize();
				if(S0.pvalid()){
					Point delta = dir * S0.p * size*hscale;  // scale to asteroid size
					tri.vertices[v] = tri.vertices[v] - delta;
				}
				else if(S0.svalid()){
					Point delta = dir * S0.s * size*hscale;  // scale to asteroid size
					tri.vertices[v] = tri.vertices[v] - delta;
				}
			}
            if(setVertexColor){
                SINIT;
				color->eval();
				if(S0.cvalid())
					tri.colors[v] = S0.c;
				else
					tri.colors[v] = Color(1, 0.5, 0);  // fallback orange
            }
        }
    }
	Hscale=hs;

}

//-------------------------------------------------------------
// Asteroid::buildVBO() build VBO
//-------------------------------------------------------------
void Asteroid::buildVBO(){
    std::vector<MCObjNode*> leaves;
    tree->collectLeaves(leaves);

    glVertices.clear();
    Point eyeCenter = this->point - TheScene->xpoint;
    double scale = 2*size;
    Point eyeOffset = TheScene->xpoint;
    int seed = TheNoise.rseed;
    TheNoise.rseed = rseed;
    {
        SurfaceFunction& field = tree->field;

        // Quantized weld key: snap templatePos to a grid ~16x finer than the
        // deepest cell. Identical shared vertices round to the same integer key
        // and weld; genuinely distinct vertices stay distinct. Unlike a raw
        // (float) cast, this can't alias neighboring edge vertices into one
        // bucket at high maxDepth (the source of the linear miscolor streaks).
        const double wq = double(1ULL << (adaptDepth + 4));
        struct V3Key {
            long long x, y, z;
            bool operator==(const V3Key& o) const { return x==o.x && y==o.y && z==o.z; }
        };
        struct V3Hash {
            size_t operator()(const V3Key& k) const {
                return (size_t)((uint64_t)k.x*2654435761ULL
                              ^ (uint64_t)k.y*805459861ULL
                              ^ (uint64_t)k.z*3674653429ULL);
            }
        };
        auto wkey = [wq](const Point& p) -> V3Key {
            return V3Key{ (long long)llround(p.x*wq),
                          (long long)llround(p.y*wq),
                          (long long)llround(p.z*wq) };
        };

        if(MCGenerator::smooth){
            bool anyNew = true;
            for(MCObjNode* leaf : leaves)
                if(leaf->meshValid && !leaf->mesh.empty() && !leaf->smoothNormalsValid)
                    { anyNew = true; break; }

            if(anyNew){
                // Accumulate face normals at shared vertex positions across ALL leaves
                std::unordered_map<V3Key,Point,V3Hash> vertNormal;
                for(MCObjNode* leaf : leaves){
                    if(!leaf->meshValid || leaf->mesh.empty()) continue;
                    for(auto& tri : leaf->mesh)
                    for(int v=0; v<3; v++){
                        V3Key k = wkey(tri.templatePos[v]);
                        vertNormal[k] = vertNormal[k] + tri.faceNormal;
                    }
                }
                // Normalize
                for(auto& kv : vertNormal){
                    double len = kv.second.length();
                    if(len > 1e-10) kv.second = kv.second*(1.0/len);
                }
                // Store into ALL leaves (including ones that were already valid)
                for(MCObjNode* leaf : leaves){
                    if(!leaf->meshValid || leaf->mesh.empty()) continue;
                    leaf->smoothNormalsValid = true;
                    for(auto& tri : leaf->mesh)
                    for(int v=0; v<3; v++){
                        V3Key k = wkey(tri.templatePos[v]);
                        auto it = vertNormal.find(k);
                        tri.smoothNormal[v] = (it!=vertNormal.end()) ? it->second : tri.faceNormal;
                    }
                }
            }
        }

        // Apply vertex displacement (only new leaves)
        for(MCObjNode* leaf : leaves){
            if(!leaf->meshValid || leaf->mesh.empty()) continue;
            if(!leaf->attributesApplied){
                applyAttributes(leaf->mesh);
                leaf->attributesApplied = true;
            }
        }

        // Assemble VBO
        double bzn = 1e30, bzf = 0.0;        // radial extent from the (build-time) camera
        for(MCObjNode* leaf : leaves){
            if(!leaf->meshValid || leaf->mesh.empty()) continue;
            for(auto& tri : leaf->mesh){
                for(int v=0; v<3; v++){
                    GLVertex gv;
                    Point p = tri.vertices[v] * scale - eyeOffset;
                    double pd = p.length();
                    if(pd < bzn) bzn = pd;
                    if(pd > bzf) bzf = pd;
                    gv.pos[0]=(float)p.x; gv.pos[1]=(float)p.y; gv.pos[2]=(float)p.z;
                    Point vn = MCGenerator::smooth ? tri.smoothNormal[v] : tri.faceNormal;
                    gv.normal[0]=(float)-vn.x; gv.normal[1]=(float)-vn.y; gv.normal[2]=(float)-vn.z;
                    gv.templatePos[0]=(float)tri.vertices[v].x;
                    gv.templatePos[1]=(float)tri.vertices[v].y;
                    gv.templatePos[2]=(float)tri.vertices[v].z;
                    gv.templatePos[3]=(float)eyeCenter.length();
                    gv.faceNormal[0]=(float)-tri.faceNormal.x;
                    gv.faceNormal[1]=(float)-tri.faceNormal.y;
                    gv.faceNormal[2]=(float)-tri.faceNormal.z;
                    gv.faceNormal[3]=0.0f;
                    Color c = tri.colors[v];
                    gv.color[0]=(float)c.red(); gv.color[1]=(float)c.green(); gv.color[2]=(float)c.blue();
                    gv.color[3]=(float)clamp(c.alpha(),0.0,1.0);
                    glVertices.push_back(gv);
                }
            }
        }
        if(bzf > 0.0){
            meshBoundsZn    = bzn;
            meshBoundsZf    = bzf;
            meshBoundsCam   = eyeOffset;
            meshBoundsValid = true;
        }
    }
    TheNoise.rseed = seed;
    //if(meshBoundsValid)
    //cout<<"bzn:"<<meshBoundsZn/MILES<<" bzf:"<<meshBoundsZf/MILES<<endl;

    // Upload to GPU
    if(vboVertices) glDeleteBuffers(1,&vboVertices);
    if(glVertices.empty()){ vboVertices=0; uploadedVertexCount=0; return; }

    glGenBuffers(1,&vboVertices);
    glBindBuffer(GL_ARRAY_BUFFER,vboVertices);
    glBufferData(GL_ARRAY_BUFFER,
                 glVertices.size()*sizeof(GLVertex),
                 glVertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    uploadedVertexCount = glVertices.size();
    glVertices.clear();
    glVertices.shrink_to_fit();
    vboDirty = false;
}

//-------------------------------------------------------------
// Asteroid::drawVBO() render VBO
//-------------------------------------------------------------
void Asteroid::drawVBO(){
    if(!vboVertices || uploadedVertexCount==0) return;

    glBindBuffer(GL_ARRAY_BUFFER, vboVertices);

    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(GLVertex), (void*)offsetof(GLVertex, pos));
    glEnableClientState(GL_NORMAL_ARRAY);
    glNormalPointer(GL_FLOAT, sizeof(GLVertex), (void*)offsetof(GLVertex, normal));
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_FLOAT, sizeof(GLVertex), (void*)offsetof(GLVertex, color));

    // Shader attribs — skipped when no shader active (loc=-1)
    GLhandleARB program = GLSLMgr::programHandle();
    GLint locTP = glGetAttribLocation(program, "templatePosition");
    if(locTP >= 0){
        glVertexAttribPointer(locTP, 4, GL_FLOAT, GL_FALSE,
                              sizeof(GLVertex), (void*)offsetof(GLVertex, templatePos));
        glEnableVertexAttribArray(locTP);
    }
    GLint locFN = glGetAttribLocation(program, "faceNormal");
    if(locFN >= 0){
        glVertexAttribPointer(locFN, 4, GL_FLOAT, GL_FALSE,
                              sizeof(GLVertex), (void*)offsetof(GLVertex, faceNormal));
        glEnableVertexAttribArray(locFN);
    }

    glDrawArrays(GL_TRIANGLES, 0, uploadedVertexCount);

    if(locTP >= 0) glDisableVertexAttribArray(locTP);
    if(locFN >= 0) glDisableVertexAttribArray(locFN);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

//-------------------------------------------------------------
// Asteroid::calibrateNoise() calibrate iso noise
//-------------------------------------------------------------
void Asteroid::calibrateNoise(){
    if(!rnoise) return;

    int seed = TheNoise.rseed;
    TheNoise.rseed = rseed;
    noiseScale = 1.0;
    noiseOffset = 0.0;

    SurfaceFunction rawField = makeField();

    double minDev=1e10, maxDev=-1e10;
    int samples=50;
    double step = 2.0/samples;

    for(int ix=0; ix<=samples; ix++)
    for(int iy=0; iy<=samples; iy++)
    for(int iz=0; iz<=samples; iz++){
        double x = -1.0 + ix*step;
        double y = -1.0 + iy*step;
        double z = -1.0 + iz*step;

        double ex=2*x, ey=2*y, ez=2*z;
        double ellipsoidDist = sqrt(ex*ex+ey*ey+ez*ez);
        // Only sample near the surface — interior/exterior points have noise
        // that doesn't affect the isosurface and skews the calibrated range.
        if(ellipsoidDist < 0.5 || ellipsoidDist > 1.5) continue;

        double baseVal = ellipsoidDist - 1.0;
        double fieldVal = rawField(x, y, z);
        double deviation = fieldVal - baseVal;
        minDev = std::min(minDev, deviation);
        maxDev = std::max(maxDev, deviation);
    }

    double range = maxDev - minDev;
    if(range > 1e-10){
        noiseScale  = 2.0 * hscale / range;
        noiseOffset = -hscale - minDev * noiseScale;
    }
    TheNoise.rseed = seed;
//#define SHOW_CALIBRATE
#ifdef SHOW_CALIBRATE
    cout << "calibrateNoise: minDev=" << minDev << " maxDev=" << maxDev
         << " noiseScale=" << noiseScale << " noiseOffset=" << noiseOffset << endl;
#endif
}

//-------------------------------------------------------------
// Asteroid::makeField - Create scalar field from rnoise
//-------------------------------------------------------------
SurfaceFunction Asteroid::makeField() {
    double comp = 1-symmetry;
    double comp_factor = std::max((1.0 - comp), 0.2);
    bool useNoisyIsoSurface = this->hscale > 0;

    return [=](double x, double y, double z) -> double {
        double ex = 2*x;
        double ey = 2*(y/comp_factor);
        double ez = 2*(z/comp_factor);
        double ellipsoidDist = sqrt(ex*ex + ey*ey + ez*ez);
        double baseEllipsoid = ellipsoidDist - 1.0;

        if (useNoisyIsoSurface && rnoise && rnoise->isEnabled()) {
        	static int cnt=0;
        	Point np(2*x, 2*y, 2*z);  // match rock coordinate range [-1,1]
         	TheNoise.set(np);
            SINIT;
            rnoise->eval();
            double value=S0.s * noiseScale/comp_factor + noiseOffset;
            baseEllipsoid += value;
            MCGenerator::ad_field_calls++;
        }
         return baseEllipsoid;
    };
}

//-------------------------------------------------------------
// Asteroid::getInstance() called from Scene::makeObject
// - "this" is the parsed prototype (Asteroid(0.005,40){Surface{}})
// - hook point for typed generation/randomize later
//-------------------------------------------------------------
NodeIF *Asteroid::getInstance(NodeIF *prev,int type){
	setRseed(getRandValue());
	setRands();
	setParent(prev);                    // kept as you have it - see note below
	if(prev->typeValue()==ID_ASTEROID)
		orbit_radius=((Asteroid*)prev)->orbit_radius;
	newInstance(type&GN_TYPES);
	return this;
}
void Asteroid::newInstance(int gtype){
	if(gtype==GN_RANDOM){
		if(r[2]<0.65)      gtype=GN_ROCKY;
		else if(r[2]<0.90) gtype=GN_ICY;
		else               gtype=GN_METALLIC;
	}
	Planetoid::makeLists();
	Planetoid::planet_cnt++;
	Planetoid::planet_id=Planetoid::planet_cnt+lastn;

	terrain_type=gtype;
	size      = 0.0001*(1+4*r[1]);

	cout<<"Asteroid::newInstance "<<TheScene->typeSymbol(gtype).c_str()<<" s:"<<size<<endl;
	newAsteroid(this,gtype);

	// set AFTER newAsteroid(): it ends with get_vars(), which would reset
	// these to the prototype's day/year/rot_phase/tilt values
	day       = 5+40*r[3];
	year      = day*(2+8*r[4]);
	rot_phase = 360*r[5];
	tilt      = 90*r[8];
	orbit_phase = 360*URAND(lastn++);
	hscale    = 0.60+0.30*s[4];

	symmetry=0.5+0.5*r[6];
	set_geometry();
	setNewViewObj(true);
}

void Asteroid::newAsteroid(Asteroid *a,int gtype){
	a->terrain_type=gtype;
	gen_type=gtype;
	Planetoid::setColors();
	Nscale=20;
	Nrocks=true;
	std::string str;
	str+=newAsteroidColor(gtype);
	str+="+";
	str+=newAsteroidBands(a,gtype);
	str+="+";
	Nscale=pow(2,14);
	str+=newSurfaceTex(a);

	char buff[10000];
	strcpy(buff,str.c_str());
	TNode *root=TheScene->parse_node(buff);
	if(root){
		a->terrain.set_root(root);
		a->terrain.init();
	}
	else
		cout<<"error building asteroid surface"<<endl;

	std::string ns=newShapeNoise(gtype);
	a->setRNoiseFunction((char*)ns.c_str());
	if(r[8]>0.7){
		std::string vs=newDetailNoise(gtype);
		a->setVNoiseFunction((char*)vs.c_str());
	}

	char nm[64];
	sprintf(nm,"%s-Asteroid",TheScene->typeSymbol(gtype).c_str());
	a->setName(nm);

	a->get_vars();

	// init() may already have run on the parsed prototype (empty Surface{}),
	// caching color/texs from the OLD terrain and calibrating the field against
	// the default rnoise. Refresh that derived state for the new terrain so the
	// first mesh is colored correctly.
	a->texs.reset();
	a->terrain.getChildren((int)ID_TEXTURE,a->texs);
	a->terrain.init_render();
	a->terrain.set_eval_mode(0);
	a->color=a->terrain.getChild(ID_COLOR);
	if(a->tree)
		a->rebuildTree();
	a->vboDirty=true;
}
//************************************************************
// Shell class
//************************************************************
Shell::Shell(Orbital *m) : Spheroid(m,0.0,0.0)
{
#ifdef DEBUG_BASE_OBJS
	printf("Shell\n");
#endif
    if(m){
        size=m->size;
        symmetry=((Spheroid*)m)->symmetry;
    }
	set_geometry();
	select_exclude();
	shadows_exclude();
	set_cargs(0);
}
Shell::Shell(Orbital *m, double s) : Spheroid(m,s,0.0)
{
#ifdef DEBUG_BASE_OBJS
	printf("Shell\n");
#endif
	if(m){
		ht=s-m->size;
		symmetry=((Spheroid*)m)->symmetry;
	}
	set_geometry();
	select_exclude();
	shadows_exclude();
	set_cargs(1);
}
Shell::~Shell()
{
#ifdef DEBUG_BASE_OBJS
	printf("  ~Shell\n");
#endif
}

//-------------------------------------------------------------
// Shell::select() render names for the object and it's children
//-------------------------------------------------------------
void Shell::select()
{
    Orbital::select();
}

//-------------------------------------------------------------
// Shell::selection_pass() clear selection
//-------------------------------------------------------------
int Shell::selection_pass()
{
   return Orbital::selection_pass();
}

//-------------------------------------------------------------
// Shell::render_object()   object level render
//-------------------------------------------------------------
void Shell::render_object()
{
	if(Raster.auximage()) // skip surface fog/water effects
		return;

	if(TheScene->render_mode()){
	    set_lighting();
		Spheroid::render_object();
	}
}

//-------------------------------------------------------------
// Shell::adapt_object()   object level adapt
//-------------------------------------------------------------
void Shell::adapt_object()
{
	Spheroid::adapt_object();
}

//-------------------------------------------------------------
// Shell::set_geometry() set map properties
//-------------------------------------------------------------
void Shell::set_geometry()
{
	Spheroid::set_geometry();
	Object3D *parent=(Object3D*)getParent();
	if(parent){
		double dht=size-parent->size;
		if(dht!=ht){
			size=parent->size+ht;
		}
		symmetry=((Spheroid*)parent)->symmetry;
		map->symmetry=symmetry;
		map->radius=size;
	}
	map->frontface=GL_BACK;
	map->lighting=0;
	map->set_transparant(1);
}

NodeIF *Shell::replaceNode(NodeIF *n){
	NodeIF *p=getParent();
	Shell *shell=(Shell *)n;
	shell->size=size;
	shell->ht=ht;
    shell->setParent(p);
    shell->set_geometry();
	p->replaceChild(this,n);
	return n;
}
//-------------------------------------------------------------
// Shell::scale() 	set znear, zfar
//-------------------------------------------------------------
int  Shell::scale(double &zn, double &zf)
{
    int t=Object3D::scale(zn,zf);

    // calculate distance to sky, tangent to horizon
    // TODO:need to calc max_height from parent's terrain z min/max

	double s=TheScene->epoint.distance(point);
	if(parent){
		double a=0,b=0,r,h;
		h=parent->max_height();
		r=(1-h)*parent->size;
		if(s>r)
			a=sqrt(s*s-r*r);
		if(size>r)
			b=sqrt(size*size-r*r);
		zf=a+b+size;
		double zmax=s+size;
		zf=zf>zmax?zmax:zf;
	}
	//zf*=2;
	map->dmin=zn;
	map->dmax=zf;
	setvis(t);
	return t;
}
//-------------------------------------------------------------
// Shell::dpvars() calculate gradient variables
// - produces alpha gradient from horizon (a=1) to top of shell (a=0)
//-------------------------------------------------------------
void Shell::dpvars(double &dht, double &dpmin, double &dpmax){
	double r=parent->size+TheScene->gndlvl;
	double d=point.length()+1*MILES;
	double s=size; // radius of shell
	double h=s-r;
	double theta=asin(r/d);
	double l1=sqrt(d*d-r*r);
	double l2=sqrt(s*s-r*r);
	double L=l1+l2;
	double D=L*cos(theta);
	double x=D-d;   // may be negative because l2 length constrained to r
	double dp=x/s;  // cos(phi)
	double ht=TheScene->height;
	double phi=asin(h/l1);
	double cmax=cos(theta+phi); // cos @dpmax

	dht=1;

	if(TheScene->viewobj==parent)
		dht=ht/h;
    //cout<<name() <<" out:"<<l1/d<<" "<<cmax<<" in:"<<h/(h+r)<<" "<< dp<<endl;
    if(TheScene->backside()||inside()){
	//if(inside()){
	  	dpmax=dp;
	  	dpmin=h/(h+r);
	  	//cout <<name()<< " inside dpmin:"<<dpmin<<" dpmax:"<<dpmax<<endl;
	}
	else{
	  	dpmax=sqrt(d*d-s*s)/d;
	  	dpmin=l1/d;
	  	//dpmax=cmax;
	}
}


//************************************************************
// Sky class
//************************************************************
Sky::Sky(Orbital *m, double s) : Shell(m,s)
{
#ifdef DEBUG_OBJS
	printf("Sky\n");
#endif
	set_geometry();
	year=day=0;
	twilite_max=1;
	twilite_min=-0.5;
	haze_color=def_haze_color;
	density=0.05;
	detail=8;
	scatter_grad=def_scatter_max; // matches scattering.h's previous hardcoded g clamp
	redden=def_redden;
	redden_color=def_redden_color;
	redden_grad=def_redden_grad;
	haze_lit=haze_color;
}
Sky::~Sky()
{
#ifdef DEBUG_OBJS
	printf("~Sky\n");
#endif
}
//-------------------------------------------------------------
// Sky::sunTau() zenith optical depth used to redden sunlight
// (sunTint() in sunlight.h). ~0.1 for Earth (Rayleigh at 550nm),
// scales with pressure; heavier/haze-forming gases scatter a bit more
// (same 1+0.3*ghg factor scattering.h uses for its Rayleigh term).
//-------------------------------------------------------------
double Sky::sunTau() {
	return 0.1*pressure*(1+0.3*ghg_fraction);
}
//-------------------------------------------------------------
// Sky::setSunVars() sunrise/sunset reddening uniforms (sunlight.h)
// shared by the sky, terrain, cloud and water shaders so they all
// agree. No sky (or a disabled one) -> tau=redden=0 -> no reddening.
//-------------------------------------------------------------
//-------------------------------------------------------------
// Sky::setSunDiskVars() sun disk size for sky.back.frag and the cloud
// shaders: the star's angular radius as seen from the eye (first light),
// and the angular size of a pixel
//-------------------------------------------------------------
void Sky::sunDisk(double &srad, double &pix) {
	srad=0.00465;   // the sun from the earth
	if(Lights.size>0){
		Light *l=Lights[0];
		Point lp=l->point.mm(TheScene->invViewMatrix);
		double d=lp.distance(TheScene->vpoint);
		if(l->size>0 && d>l->size)
			srad=asin(l->size/d);
	}
	double vh=TheView->viewport[3]>0?TheView->viewport[3]:600;
	pix=RPD*TheScene->fov/vh;
}
void Sky::setSunDiskVars(GLSLVarMgr &vars) {
	double srad,pix;
	sunDisk(srad,pix);
	vars.newFloatVar("sun_disk",srad);
	vars.newFloatVar("sun_pix",pix);
}
void Sky::setSunVars(GLSLVarMgr &vars, Sky *sky) {
	bool on=sky && sky->isEnabled();
	Color c=on?sky->redden_color:def_redden_color;
	vars.newFloatVar("sun_tau",on?sky->sunTau():0.0);
	vars.newFloatVar("sun_redden",on?sky->redden:0.0);
	vars.newFloatVec("redden_color",c.red(),c.green(),c.blue());
	vars.newFloatVar("redden_grad",on?sky->redden_grad:def_redden_grad);
}
double Sky::getHeatCalacity() {
	double g = pow(pressure, 1.5) * ghg_fraction;
	return  0.4 * pow(g, 0.25);
}

//-------------------------------------------------------------
// Sky::randomize()  generate a random instance
//-------------------------------------------------------------
bool Sky::randomize(){
	setRseed(getRandValue());
	setRands();
	Color hsv=Color(0.5+0.3*s[2]+0.2*s[3],0.5,0.9);
	Color c=hsv.HSVtoRGB();
	set_color(c);
	twilite_color=c.darken(0.8);
	twilite_color=twilite_color.blend(Color(1,0,0),0.3);
	Color sc=haze_color;
	haze_color=haze_color.mix(c,0.5);

	invalidate();
	TheScene->set_changed_detail();
	return true;
}

NodeIF *Sky::getInstance(NodeIF *prev,int type){
	cout<<"Sky::getInstance"<<endl;
	Sky *sky=newInstance(type&GN_TYPES);
	sky->setParent(prev->getParent());
	return sky;
}

//-------------------------------------------------------------
// Sky::newInstance()  generate a random instance
//-------------------------------------------------------------
Sky *Sky::newInstance(int gtype){
	Sky *sky=TheScene->getPrototype(0,ID_SKY);
	sky->randomize();
	sky->detail=8;
	double f=pow(r[3],3);
	sky->ghg_fraction=r[4]*r[3]*r[5];
	switch(gtype){
	case GN_THIN:
		sky->pressure=lerp(f,0,1,0.01,0.5);
		sky->density=lerp(f,0,1,0.02,0.1);
		sky->haze_grad=lerp(f,0,1,0.8,1);
		sky->_color.set_alpha(lerp(f,0,1,0.7,1));
		sky->haze_color.set_alpha(lerp(f,0,1,0.1,0.5));
		break;
	case GN_MED:
		sky->pressure=lerp(f,0,1,0.5,2);
		sky->density=lerp(f,0,1,0.1,0.5);
		sky->haze_grad=lerp(f,0,1,0.5,0.2);
		sky->haze_color.set_alpha(lerp(f,0,1,0.5,0.8));
		break;
	case GN_DENSE:
		sky->pressure=lerp(f,0,1,2,10);
		sky->density=lerp(f,0,1,0.5,2);
		sky->haze_grad=lerp(f,0,1,0.1,0.01);
		break;
	}
	sky->set_vars();
	return sky;
}

//-------------------------------------------------------------
// Sky::scale() 	set znear, zfar
//-------------------------------------------------------------
int  Sky::scale(double &zn, double &zf)
{
    int t=Shell::scale(zn,zf);
    if(/*inside() && */parent && parent==TheScene->viewobj){
    	double r=parent->size+TheScene->gndlvl;
    	double d=point.length()+1*MILES;
      	double l1=1e-4;

      	if(d>r)
      		l1=sqrt(d*d-r*r);

    	haze_zfar=l1; // rough estimate of distance to horizon

    	double theta=asin(r/size);

    	twilite_dph=-cos(theta);
    	//cout<<twilite_dph<<" "<<twilite_min<<" "<<twilite_max<<endl;

    	Raster.haze_zfar=haze_zfar;
    	Raster.twilite_dph=twilite_dph;
    	Raster.twilite_max=twilite_max;
    	Raster.twilite_min=twilite_min;

    	Raster.setParams();

    	Point p=point.mm(TheScene->invViewMatrix);
    	p=p.mm(TheScene->viewMatrix);

    	Raster.center=p;

    }
	return t;
}

//-------------------------------------------------------------
// Sky::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Sky::adapt_pass()
{
    clr_selected();

	if(!local_group() || !view_group() || offscreen()|| !isEnabled())
        clear_pass(BG2);
    else
		clear_pass(FG1);

    return selected();
}

//-------------------------------------------------------------
// Sky::render_pass() select for scene pass
//-------------------------------------------------------------
int Sky::render_pass()
{
    clr_selected();

	if(!view_group() || offscreen() || !isEnabled())
	    return 0;
	if(getParent()==TheScene->viewobj){
		if(near_group()){
			if(outside())
				clear_pass(FG1);
			else{
				// hides stars in transparent bands of rings
				Orbital *parent=getParent();
				if (parent->type()==ID_MOON){
					if(parent->getParent()->hasChild(ID_RING))
						clear_pass(BG3);
				}
				clear_pass(BG1);
			}
		}
		else
			clear_pass(BG2);
	}
	else
		clear_pass(BG2);
    return selected();
}

//-------------------------------------------------------------
// Sky::get_vars()    reserve interactive variables
//-------------------------------------------------------------
void Sky::get_vars()
{

	Spheroid::get_vars();
	twilite_color=def_twilite_color;
	VGET("twilight.value",twilite_value,def_twilite_value);
	if(exprs.get_local("twilight",Td)){
		twilite_color=Td.c;
		twilite_value=twilite_color.alpha();
		//twilite_color.set_alpha(1);
	}
	VGET("twilight.min",twilite_min,def_twilite_min);
	VGET("twilight.max",twilite_max,def_twilite_max);
	VGET("resolution",detail,2);
	VGET("density",density,0.01);
	VGET("pressure",pressure,1); // earth normal 1ATM
	VGET("ghg_fraction",ghg_fraction,0.01); //  earth: mostly h2o (20%) co2 (0.03%)
	VGET("scatter_grad",scatter_grad,def_scatter_max); // scatterColor() g clamp
	VGET("redden",redden,def_redden);  // sunrise/sunset sunlight reddening
	if(exprs.get_local("redden.color",Td))
		redden_color=Td.c;
	else
		redden_color=def_redden_color;
	redden_color.set_alpha(1);
	VGET("redden.grad",redden_grad,def_redden_grad);

	VGET("haze.value",haze_value,def_haze_value);
	if(exprs.get_local("haze.color",Td)){
		haze_color=Td.c;
		//haze_value=haze_color.alpha();
		//haze_color.set_alpha(1.0);
	}
	VGET("haze.min",haze_min,def_haze_min);
	VGET("haze.max",haze_max,def_haze_max);
	VGET("haze.height",haze_height,def_haze_height);
	VGET("haze.grad",haze_grad,1.0);
	VGET("sky.grad",sky_grad,1.0);

	if(exprs.get_local("night.color",Td))
		night_color=Td.c;
	else
		night_color=Color(0,0,0,0);
	if(exprs.get_local("halo.color",Td))
		halo_color=Td.c;
	else
		halo_color=Color(1,1,1,1);
	if(exprs.get_local("scatter.color",Td))
		scatter_color=Td.c;
	else
		scatter_color=Color(1,1,1,1);
	specular=Color(1,1,1,1);
}

//-------------------------------------------------------------
// Sky::set_vars()    set common variables
//-------------------------------------------------------------
void Sky::set_vars()
{
	Spheroid::set_vars();
	CSET("night.color",night_color,Color(0,0,0,0));
	CSET("halo.color",halo_color,Color(1,1,1,1));
	CSET("scatter.color",scatter_color,Color(1,1,1,1));
	VSET("resolution",detail,2);
	VSET("density",density,0.01);
	VSET("pressure",pressure,1);
	VSET("ghg_fraction",ghg_fraction,0.01);
	VSET("scatter_grad",scatter_grad,def_scatter_max);
	VSET("redden",redden,def_redden);
	CSET("redden.color",redden_color,def_redden_color);
	VSET("redden.grad",redden_grad,def_redden_grad);
	CSET("twilight",twilite_color,def_twilite_color);
	VSET("twilight.value",twilite_value,def_twilite_value);
	VSET("twilight.min",twilite_min,def_twilite_min);
	VSET("twilight.max",twilite_max,def_twilite_max);
	CSET("haze.color",haze_color,def_haze_color);
	VSET("haze.value",haze_value,def_haze_value);
	USET("haze.min",haze_min,def_haze_min,"miles");
	USET("haze.max",haze_max,def_haze_max,"miles");
	VSET("haze.height",haze_height,def_haze_height);
	VSET("haze.grad",haze_grad,1.0);
	VSET("sky.grad",sky_grad,1.0);
}

//-------------------------------------------------------------
// Sky::set_ref()   set orientation
//-------------------------------------------------------------
void Sky::set_ref()
{
	if(parent){
		rot_angle=((Orbital*)parent)->rot_angle;
		orbit_angle=((Orbital*)parent)->orbit_angle;
		tilt=((Orbital*)parent)->tilt;
		day=((Orbital*)parent)->day;
		year=((Orbital*)parent)->year;
		//cout<<"Sky::set_ref "<<rot_angle<<endl;
	}
	//animate();
}


//-------------------------------------------------------------
// Sky::adapt_object()   object level adapt
//-------------------------------------------------------------
void Sky::adapt_object()
{
	if(!isEnabled())
		return;

	if(inside())
		map->frontface=GL_BACK;
	else
		map->frontface=GL_FRONT_AND_BACK;
		//map->frontface=GL_FRONT;
	exprs.eval();
	map->make_current();

	terrain.init();
	terrain.set_eval_mode(0);
	set_wscale();

	map->adapt();

}

//-------------------------------------------------------------
// Sky::init_render()  render setup (called only for viewobj)
//-------------------------------------------------------------
void Sky::init_render()
{
	if(parent && parent==TheScene->viewobj){

		Raster.haze_grad=haze_grad;
		Point lp=Lights[0]->point.mm(TheScene->invViewMatrix);
		lp=lp.normalize();
		Point vp=TheScene->vpoint;
		double dp=lp.dot(vp)/vp.length();
		double a=rampstep(-0.4,-0.6,dp,1,0);

		double ht=TheScene->height;
		double depth=size-parent->size;
		double dht=ht/depth;

		// shader sets Raster.sky_alpha (used to whiten moons in daytime)
		if(inside())
			Raster.sky_alpha = (1-dht)*rampstep(twilite_min-0.3,twilite_min,dp,0,1.0);
		else
			Raster.sky_alpha=0;

		// legacy ogl sky transparancy algorithm sets sky_color.alpha
		a*=smoothstep(0.2,1,dht,1.1,0);

		double f=rampstep(twilite_max,twilite_min,dp,0,twilite_value);
		Raster.blend_factor=f;
		Raster.darken_factor=twilite_value*f;

		Color c=color();
	    Raster.sky_color=c;
	    if(Render.twilite()){
	        Raster.sky_color.set_alpha(a*Raster.sky_color.alpha());
	        Raster.blend_color=twilite_color;
	        //Raster.blend_color.set_alpha(f*twilite_color.alpha());
	    }
	    else
	        Raster.sky_color.set_alpha(1);
		//if(haze_value){
		double df=sqrt(Raster.darken_factor);
		c=haze_color;
		c=c.darken(df);

		// Haze is lit by the sun: dimmer when the sun is low, full haze color
		// only when it's well up. darken_factor above only kicks in around
		// and after sunset, so on its own a dense haze stayed full-bright
		// (white) right up to the horizon crossing. Sun elevation at the
		// viewer, same geometry as Planetoid::init_render().
		double sunSin=-1;
		{
			Point pc=parent->point.mm(TheScene->invViewMatrix);
			Point up=(TheScene->vpoint-pc).normalize();
			for(int i=0;i<Lights.numLights();i++){
				Point l=(Lights[i]->point.mm(TheScene->invViewMatrix)-pc).normalize();
				double s=up.dot(l);
				sunSin=s>sunSin?s:sunSin;
			}
		}
		double lum=0.25+0.75*smoothstep(0.0,0.4,sunSin,0.0,1.0);
		c=Color(c.red()*lum,c.green()*lum,c.blue()*lum,c.alpha());
		haze_lit=c;   // sky.back.frag (HazeLit) and effects.frag (Raster.haze_color) share this
		//Raster.modulate(c);
		if(Raster.haze()){
			Raster.haze_min=haze_min;
			Raster.haze_max=haze_max;
			Raster.haze_value=haze_color.alpha();
			//Raster.haze_value=haze_value;
			Raster.haze_color=c;
			}
		//}
	}
	else{
		Raster.sky_alpha=0;
		Raster.sky_color.set_alpha(0);
		Raster.blend_color.set_alpha(0);
		Raster.blend_factor=0;
		Raster.darken_factor=0;
		Raster.haze_value=0;
	}
}

//-------------------------------------------------------------
// Sky::render_object()   lower level render
//-------------------------------------------------------------
void Sky::render_object()
{
	if(!TheScene->render_mode() || !isEnabled())
		return;
	if(Raster.auximage()) // skip surface fog/water effects
		return;
	show_render_state(this);

	glDepthMask(GL_FALSE);
	if(TheScene->backside() || inside()){
		map->frontface=GL_BACK;
		Shell::render_object();
		if(inside())
			star_test();
	}
	else if(outside()){
		map->frontface=GL_FRONT;
		Shell::render_object();
	}
	glDepthMask(GL_TRUE);
}

//-------------------------------------------------------------
// night sky visibility test (see Sky::stars_state)
// - the sky (sky.back.frag) blends itself over the background (stars) with
//   its output alpha (a: day/twilight/night, height in the atmosphere,
//   view direction, density, haze). Drawn again with no color writes, an
//   alpha test keeping a < STARS_ALPHA and an occlusion query, the samples
//   passed are the pixels a star could show in. None: the galaxy skips its
//   night sky (Galaxy::render_object()), the next frame on. Looking down
//   at the ground (no sky in view) gives none too
// - only the main view of the viewer's own sky: not the reflection (sky
//   view) or picking passes
//-------------------------------------------------------------
#define STARS_ALPHA 0.998f
int Sky::stars_state=Sky::STARS_UNKNOWN;
extern void request_extra_frame(); // (SceneClass.cpp)

void Sky::star_test(){
	Orbital *p=getParent();
	if(p!=TheScene->viewobj || View::sky_view || TheScene->select_mode()
			|| !Render.draw_shaded())
		return;
	static GLuint query=0;
	if(!query)
		glGenQueries(1,&query);
	GLboolean cm[4];
	glGetBooleanv(GL_COLOR_WRITEMASK,cm);
	glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
	glEnable(GL_ALPHA_TEST);
	glAlphaFunc(GL_LESS,STARS_ALPHA);
	glBeginQuery(GL_SAMPLES_PASSED,query);
	Shell::render_object();
	glEndQuery(GL_SAMPLES_PASSED);
	glDisable(GL_ALPHA_TEST);
	glColorMask(cm[0],cm[1],cm[2],cm[3]);
	GLuint n=0;
	glGetQueryObjectuiv(query,GL_QUERY_RESULT,&n);
	int state=n>0?STARS_VISIBLE:STARS_HIDDEN;
	if(state==STARS_VISIBLE && stars_state!=STARS_VISIBLE)
		request_extra_frame(); // draw the night sky now (it was skipped)
	stars_state=state;
}

// the viewer is inside its planet's sky (so star_test() runs)
bool Sky::in_sky(){
	ObjectNode *v=TheScene->viewobj;
	if(!v || (v->type()!=ID_PLANET && v->type()!=ID_MOON))
		return false;
	Sky *sky=((Orbital*)v)->get_sky();
	return sky && sky->isEnabled() && sky->inside();
}

//-------------------------------------------------------------
// Sky::setProgram() set shader program
//-------------------------------------------------------------
bool Sky::setProgram(){
	char defs[128]="";

	Orbital *parent=getParent();
	if(parent->type()==ID_STAR)
		sprintf(defs,"#define NLIGHTS 0\n");
	else
		sprintf(defs,"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),Lights.size);
	if(!inside() && TheScene->backside())
		sprintf(defs+strlen(defs),"#define BACK\n");
	if((TheScene->backside()||inside())&&Render.haze())
		sprintf(defs+strlen(defs),"#define HAZE\n");
	GLSLMgr::setDefString(defs);
	if(TheScene->backside()||inside()){
		if(inside()){
			GLSLMgr::pass=0;
			GLSLMgr::setFBOWritePass();
		}
		GLSLMgr::loadProgram("sky.vert","sky.back.frag");
	}
	else{
		GLSLMgr::loadProgram("sky.vert","sky.front.frag");
	}

	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	double dht,dpmin,dpmax;
	dpvars(dht,dpmin,dpmax);

	GLSLVarMgr vars;
	Color c = haze_color;
	vars.newFloatVec("Haze",c.red(),c.green(),c.blue(),c.alpha());
	// Haze color as lit for the current time of day - the SAME value
	// Sky::init_render() hands to Raster (Raster.haze_color), which the
	// terrain haze in effects.frag uses. The sky must use this too, or a
	// dense haze shows a white sky over a darker (dawn/dusk) or grayer
	// terrain fog and distant features are silhouetted against it.
	c = haze_lit;   // set in Sky::init_render()
	vars.newFloatVec("HazeLit",c.red(),c.green(),c.blue(),c.alpha());
	c = color();
	vars.newFloatVec("Sky",c.red(),c.green(),c.blue(),c.alpha());
	c = halo_color;
	vars.newFloatVec("Halo",c.red(),c.green(),c.blue(),c.alpha());
	c = twilite_color;
	vars.newFloatVec("Twilite",c.red(),c.green(),c.blue(),c.alpha());
	c = scatter_color;
	vars.newFloatVec("Scatter",c.red(),c.green(),c.blue(),c.alpha());
	c = night_color;
	vars.newFloatVec("Night",c.red(),c.green(),c.blue(),c.alpha());

	vars.newBoolVar("lighting",Render.lighting());
	Point p=point.mm(TheScene->invViewMatrix);
	p=p.mm(TheScene->viewMatrix);

	Raster.center=p;

	vars.newFloatVec("center",p.x,p.y,p.z);
	vars.newFloatVar("sky_grad",sky_grad);
	vars.newFloatVar("haze_grad",haze_grad);
	vars.newFloatVar("haze_zfar",haze_zfar);
	vars.newFloatVar("day_grad",shine);
	vars.newFloatVar("density",density);
	vars.newFloatVar("dht",dht);
	vars.newFloatVar("dpmin",dpmin);
	vars.newFloatVar("dpmax",dpmax);
	// sine of the horizon's elevation (negative: below eye level from a
	// height). sky.back.frag measures the sunrise/sunset band from it.
	// Ground level under the eye, as in dpvars: sea level (parent->size)
	// doesn't work for a lake below sea level (the eye was below it: 0)
	{
		double r=parent->size+TheScene->gndlvl;
		double d=point.length();
		double hs=d>r?-sqrt(d*d-r*r)/d:0.0;
		vars.newFloatVar("horizon_sin",hs);
	}

	vars.newFloatVar("pressure",pressure);
	vars.newFloatVar("ghg_fraction",ghg_fraction);
	vars.newFloatVar("scatter_grad",scatter_grad);
	setSunVars(vars,this);

	vars.newFloatVar("twilite_dph",twilite_dph);
	vars.newFloatVar("twilite_max",twilite_max);
	vars.newFloatVar("twilite_min",0.5*twilite_min);

	Point pv=TheScene->xpoint;
	vars.newFloatVec("pv",pv.x,pv.y,pv.z);

	setSunDiskVars(vars);   // sun disk (sky.back.frag)

	glEnable(GL_BLEND);
 	vars.setProgram(program);
	vars.loadVars();

	GLSLMgr::loadVars();
	return true;
}

//-------------------------------------------------------------
// Sky::map_color()   modulate render color
//-------------------------------------------------------------
void Sky::map_color(MapData*d,Color &c)
{
	if(Render.draw_shaded()){
		c=WHITE;
		c.set_alpha(1.0);
		return;
	}
	double dp1,dp2,f;
	Point p=d->mpoint();
	double ds=p.length();
	static Point lp;
	static Point lv;
	static Point pv;
	static Point vp;
	static double amax;
	static double dmin;
	static double dhaze;
	static double dmax=size;
	static double dht=0;
	static double depth=0;
	static double ht=0;
    static double a,b,r,s;

	if(first){

 		lp=Lights[0]->point.mm(TheScene->invViewMatrix);
		vp=TheScene->vpoint;
		lv=lp-vp;
		lv=lv.normalize();
		lp=lp.normalize();
		vp=vp.normalize();
		amax=color().alpha();
		//dmax=size;

		// calculate distance to sky, tangent to horizon

		r=parent->size;
		s=TheScene->height+r;
		a=sqrt(s*s-r*r);
		b=sqrt(size*size-r*r);
		dmax=a+b;
		ht=TheScene->height;
		depth=size-r;
		dht=ht/depth;
		first=0;
	}

	if(!terrain.get_root())
		c=color();

	if(map->frontface==GL_BACK){
		pv=(p-TheScene->vpoint);
		double dist=pv.length();

		if(TheScene->bgpass==BG1){
			// add ground haze

			//dhaze=0.9*rampstep(0,1,haze_height,dht*dmax,dmax);
			//dhaze=a+b*rampstep(0,1,haze_height,dht,1);
			dhaze=a+b*0.8*haze_height;
			f=rampstep(dhaze,dmax,dist,0,1);

			c=haze_color;
			//double a1=c.alpha();
			//c=c.blend(haze_color,f*haze_value);

			// add night transparancy

			dp1=lp.dot(p)/ds;
			double a1=rampstep(-0.4,-1,dp1,1,0.1);

			c.set_alpha(haze_value*f*a1);
		}
		else{
			// add ground sky tint

			dhaze=a+0.9*b*rampstep(0,1,haze_height,dht,1);
			f=rampstep(0,dhaze,dist,0,1);
			c=c.darken(twilite_value*0.5*(1-density)*(1-f));
			f=rampstep(dhaze,dmax,dist,0,1);
			c=c.blend(haze_color,f*haze_value);

			// increase transparency with ht

			//dmin=rampstep(0,1,dht,0,a+0.5*b);
			dmin=rampstep(0,1,dht,a,a+0.5*b);
			f=rampstep(0.2,1,dht,1,0);
			double df=rampstep(dmax,dmin,dist,1,f);

			// add twilight color

			dp1=lp.dot(p)/ds;
			dp2=lv.dot(pv)/dist;
			f=rampstep(twilite_max,twilite_min,dp1,0,twilite_value);
			f*=rampstep(twilite_min,-1,dp1,1,0);
			if(Render.twilite())
				c=c.blend(Raster.blend_color,f*rampstep(0,1,dp2,1,0));

			// decrease transparency towards star

			double dps=dp2*fabs(dp2);
			//double dps=fabs(dp2);
			double a2=rampstep(0.5,1,dps,0,1);
			//double a2=rampstep(0.7,1,dps,0,1);

			// add night transparancy

			double a1=rampstep(-0.4,-0.6,dp1,1,0);

			double alpha=a1>a2?a1:a2;
			c=c.blend(Lights[0]->color,a2);
			c.set_alpha(alpha*amax*df);
		}
	}
	else{
		dp1=vp.dot(p)/ds;
		dp2=lv.dot(p)/ds;
		//double da=rampstep(1,1.1,size/parent->size,-0.2,0.4);
		double da=rampstep(1,1.01,size/parent->size,-0.2,0.4);
		double f1=rampstep(0.8,da,dp1,1,0.0);
		double f2=rampstep(0.2,-0.3,dp2,1,0.3);
		f=rampstep(0,0.8*f2,dp1*dp1,1,density);
		//f=f2*rampstep(0.0,0.8,dp1*dp1,1,density);
		c.set_alpha(c.alpha()*f*f1*f2);
	}
}

//************************************************************
// CloudLayer class
//************************************************************
#define TOP    1
#define BOTTOM 2

#define ROT_IN_SHADER

#define CLOUD_MAX 15.1
#define CLOUD_ROWS 4

#define CLOUDS_BILLBOARDS  0
#define CLOUDS_POINTS      1
#define CLOUDS_GS_SHADER   2 // use geometry shader for 3d clouds
#define CLOUDS_NO_SHADER   3
#define CLOUDS_VOLUME      4 // ray-marched volume (clouds.volume.frag)

int clouds_mode=CLOUDS_GS_SHADER;
// 3D cloud sprites sized from each triangle's on-screen extent (see
// CloudLayer::setProgram); comment out for the original fixed-size sprites
#define SPRITES_FROM_EXTENT
//int clouds_mode=CLOUDS_POINTS;

char *CloudLayer::dflt_sprites_file="CloudSprites";
// default Shine for cloud layers (volume clouds: the forward scattering
// "silver lining" sharpness; 5, the default for other objects, made sunset
// clouds glow too much)
#define CLOUD_DFLT_SHINE 1.0
CloudLayer::CloudLayer(Orbital *m, double s) : Shell(m,s)
{
#ifdef DEBUG_OBJS
	printf("CloudLayer\n");
#endif
	map->frontface=GL_BACK;
	map->gmax=0.2;
	hscale=0;
	//hscale=5e-4;
	clouds=0;
	cmin=16;
	cmax=4;
	smax=2;
	crot=1;
	sprites_dim=4;
	sprites_file[0]=0;
	sprites_image=0;
	emission=Color(1,1,1,0.0);
	ambient=Color(1,1,1,DEFAULT_AMBIENT);
	shine=CLOUD_DFLT_SHINE;
	vol_base=1.5;
	vol_top=10;
	vol_cov=-0.6;
	vol_freq=0.3;
	vol_sigma=1;
	vol_mode=0;
	vol_hvar=2.5;      // km (see setVolumeVars)
	vol_estr=1;
	vol_steps=200;
	noise_dp=0;
	vol_pass=VOL_SKY;
	EffectsMgr::post_effects_hook=CloudLayer::postEffectsHook;
}
CloudLayer::~CloudLayer()
{
	if(vol_post==this)
		vol_post=0;
#ifdef DEBUG_OBJS
	printf("~CloudLayer\n");
#endif
	if(sprites_image>0)
		glDeleteTextures(1,&sprites_image);
}

//-------------------------------------------------------------
// CloudLayer::adapt_pass() select for scene pass
//-------------------------------------------------------------
int CloudLayer::adapt_pass()
{
    clr_selected();

	if(!local_group() || !view_group() || offscreen()|| !isEnabled())
        clear_pass(BG2);
    else if(threeD() || volume())
		clear_pass(FG1);
		//clear_pass(FG0);
    else
    	clear_pass(BG0);

    return selected();
}

//-------------------------------------------------------------
// CloudLayer::render_pass() select for scene pass
//-------------------------------------------------------------
int CloudLayer::render_pass()
{
    clr_selected();

	if(!view_group() || offscreen()|| !isEnabled())
	    return 0;
	if(volume() && getParent()==TheScene->viewobj){
		// full screen ray-march pass composited over the finished terrain
		// image: render in the last pass (FG1, after the view object's FG0)
		clear_pass(FG1);
		return selected();
	}
	if(getParent()==TheScene->viewobj){
		if(near_group()){
			if(outside())
				clear_pass(FG1);
			else
				clear_pass(BG1);
		}
		else
			clear_pass(BG2);
	}
	else
		clear_pass(BG2);

    return selected();
}

//-------------------------------------------------------------
// CloudLayer::shadow_pass() select for shadow pass
//-------------------------------------------------------------
int CloudLayer::shadow_pass()
{
	return Shell::shadow_pass();
}

//-------------------------------------------------------------
// CloudLayer::scale() 	set znear, zfar
//-------------------------------------------------------------
//#define DEBUG_CLOUDS

int CloudLayer::scale(double &zn, double &zf)
{
	int t = Shell::scale(zn, zf);
#ifdef DEBUG_CLOUDS
	cout <<"zn:"<< zn/MILES << " zf:"<< zf/MILES << " Rz:"<< zf/zn << endl;
#endif
	if(volume()){
		// Object3D::scale() tests the layer's sphere (the cloud base) on
		// screen from its center: with the eye just above the base and
		// looking level or up, the planet center is behind the view and the
		// layer was set OFFSCREEN, so the clouds weren't drawn. The volume
		// pass is a full screen ray march (rays that miss the clouds exit
		// early), so it's always drawn: INSIDE while the eye is below the
		// highest cloud top, OUTSIDE above it.
		const double KMU=1.609344/MILES;     // km per scene unit
		double top=size+(0.5*vol_top+vol_hvar)/KMU;
		double d=TheView->epoint.distance(point);
		t=(d<=top)?INSIDE:OUTSIDE;
		setvis(t);
		return t;
	}
	if (!TheScene->render_mode())
		return t;

	if (map->triangles.size > 10 && threeD() && !volume() && Render.draw_shaded()) {
		zn = map->triangles[0]->distance;
		zf = map->triangles[map->triangles.size - 1]->distance;
#ifdef DEBUG_CLOUDS
		cout << "tn:"<< zn/MILES << " tf:"<< zf/MILES << " Rt:"<< zf/zn<< endl;
#endif
		map->dmin = zn;
		map->dmax = zf;
	}
	return t;
}

//-------------------------------------------------------------
// CloudLayer::get_vars()    reserve interactive variables
//-------------------------------------------------------------
void CloudLayer::get_vars()
{
 	Spheroid::get_vars();
	VGET("shine",shine,CLOUD_DFLT_SHINE);   // clouds: own default (Orbital's is DEFAULT_SHINE)
	VGET("cmin",cmin,60);
	VGET("cmax",cmax,6);
	VGET("smax",smax,2);
	VGET("crot",crot,1);
	VGET("num_sprites",num_sprites,1);
	VGET("diffusion",diffusion,1.35);
	VGET("sprites_dim",sprites_dim,4);
	VGET("vol_mode",vol_mode,0);
	VGET("vol_base",vol_base,1.5);
	VGET("vol_top",vol_top,10);
	VGET("vol_coverage",vol_cov,-0.6);
	VGET("vol_freq",vol_freq,0.3);
	VGET("vol_sigma",vol_sigma,1);
	// Ht Var: km ("vol_htvar"). Older files saved it as a fraction of
	// Height ("vol_hvar", tops up to Height*(1+hvar))
	if(exprs.get_local("vol_htvar",Td))
		vol_hvar=fabs(Td.s);
	else if(exprs.get_local("vol_hvar",Td))
		vol_hvar=Td.s*vol_top;
	else
		vol_hvar=2.5;
	VGET("vol_erosion",vol_estr,1);
	VGET("vol_steps",vol_steps,256);
	VGET("noise_dp",noise_dp,0);
	if(exprs.get_local("ambient",Td))
		ambient=Td.c;
	else
		ambient=Color(1,1,1,DEFAULT_AMBIENT);

	if(exprs.get_local("sprites_file",Td))
		strncpy(sprites_file,Td.string,256);
	else
		strncpy(sprites_file,dflt_sprites_file,256);
}

//-------------------------------------------------------------
// CloudLayer::set_vars()    set common variables
//-------------------------------------------------------------
void CloudLayer::set_vars()
{
	Spheroid::set_vars();
	VSET("shine",shine,CLOUD_DFLT_SHINE);   // saved only if not the cloud default
	VSET("cmin",cmin,60);
	VSET("cmax",cmax,6);
	VSET("smax",smax,2);
	VSET("crot",crot,1);
	VSET("num_sprites",num_sprites,1);
	VSET("diffusion",diffusion,1.35);
	VSET("sprites_dim",sprites_dim,4);
	VSET("vol_mode",vol_mode,0);
	VSET("vol_base",vol_base,1.5);
	VSET("vol_top",vol_top,10);
	VSET("vol_coverage",vol_cov,-0.6);
	VSET("vol_freq",vol_freq,0.3);
	VSET("vol_sigma",vol_sigma,1);
	VSET("vol_htvar",vol_hvar,2.5);
	VSET("vol_erosion",vol_estr,1);
	VSET("vol_steps",vol_steps,256);
	VSET("noise_dp",noise_dp,0);
	CSET("ambient",ambient,Color(1,1,1,DEFAULT_AMBIENT));

	exprs.set_var("sprites_file",sprites_file,strcmp(sprites_file,dflt_sprites_file));
}

void CloudLayer::setSpritesFile(char *s,GLuint dim)
{
	if(strcmp(s,sprites_file)!=0 || (dim!=sprites_dim)){
		if(sprites_image>0)
			glDeleteTextures(1,&sprites_image);

		sprites_image=0;
		strcpy(sprites_file,s);
		sprites_dim=dim;
	}
}
char *CloudLayer::getSpritesFile(GLuint &dim){
	dim=sprites_dim;
	return sprites_file;
}

void CloudLayer::getSpritesDir(int dim,char*dir){
	char base[256];
	char dimdir[32];
  	File.getBaseDirectory(base);
  	switch(dim){
  	case 1: strcpy(dimdir,"1x"); break;
  	case 2: strcpy(dimdir,"4x"); break;
  	case 3: strcpy(dimdir,"9x"); break;
  	default:
  	case 4: strcpy(dimdir,"16x"); break;
  	}
 	sprintf(dir,"%s/Resources/Sprites/Clouds/%s",base,dimdir);
}

void CloudLayer::getSpritesFilePath(char *dir){
	char base[256];
	char dimdir[32];
  	File.getBaseDirectory(base);
  	switch(sprites_dim){
  	case 1: strcpy(dimdir,"1x"); break;
  	case 2: strcpy(dimdir,"4x"); break;
  	case 3: strcpy(dimdir,"9x"); break;
  	default:
  	case 4: strcpy(dimdir,"16x"); break;
  	}
 	sprintf(dir,"%s/Resources/Sprites/Clouds/%s/%s",base,dimdir,sprites_file);
}

//-------------------------------------------------------------
// CloudLayer::setSpritesTexture() set point sprite image texture
// Generates a texture image from a bitmap file or compiled data
//-------------------------------------------------------------
void CloudLayer::setSpritesTexture(){
	if(sprites_image>0)
		return;

	char dir[256];
	getSpritesFilePath(dir);

	cout<<"building cloud sprites texture :"<<dir<<" "<<sprites_dim<<endl;

	Image *image = images.open(sprites_file,dir);
	if (!image){
		cout<<"could not open image file:"<<sprites_file<<endl;
		return;
	}
	int height = image->height;
	int width = image->width;
	unsigned char *pixels = (unsigned char*) malloc(height * width);
	unsigned char* rgb = (unsigned char*) image->data;
	for (int i = 0,index=0; i < height; i++) {
		for (int j = 0; j < width; j++) {
			int k=(height-i-1)*width+j;
			double a = rgb[k * 3] / 255.0;
			pixels[index]=(unsigned char) (a * 255.0);
			index++;
		}
	}

	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	glGenTextures(1, &sprites_image); // Generate a unique texture ID
	glBindTexture(GL_TEXTURE_2D, sprites_image);
	glTexEnvf(GL_TEXTURE_FILTER_CONTROL, GL_TEXTURE_LOD_BIAS, -1);
	glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, width,
			height, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels);
}

//-------------------------------------------------------------
// CloudLayer::set_ref()   set orientation
//-------------------------------------------------------------
void CloudLayer::set_ref()
{
	animate();
}
void CloudLayer::set_tilt()
{
	//Orbital::set_tilt();
	// use planet tilt parent reference
	((Orbital*)parent)->set_tilt();
}

//-------------------------------------------------------------
// CloudLayer::animate() adjust rotation with time
//-------------------------------------------------------------
void CloudLayer::animate()
{
	double cycles=0,secs=0;
	double yr=((Spheroid*)parent)->year;
	if(yr){
		secs=24*3600*yr; // earth normal days
		cycles=TheScene->ftime/secs;
		orbit_angle=P360(orbit_phase+360*cycles);
	}
	double cd=((Spheroid*)parent)->day-day;
	if(cd){
		 // 360 degrees per 3600 sec/hr per day (hrs)
		secs=cd*3600;
		cycles-=TheScene->ftime/secs;
		rot_angle=P360(rot_phase+360*cycles);
	}
}


//-------------------------------------------------------------
// CloudLayer::render() render the object and it's children
//-------------------------------------------------------------
void CloudLayer::render()
{
	if(!isEnabled())
		return;
	if(!TheScene->render_mode())
		return;
	if(Raster.auximage()) {// skip surface fog/water effects
		return;
	}
	if(included()){
		show_render_state(this);
		map->lighting=1;
		glDepthMask(GL_FALSE);

		TheScene->pushMatrix();
		set_ref();
		set_tilt();
		set_rotation();

		setMatrix();
		if(volume() && Render.draw_shaded()){
			// clouds in front of the terrain: if an effects pass (haze, fog,
			// water) follows, those pixels are drawn after it (the hook),
			// otherwise here with the sky
			bool post=Raster.do_shaders && (Raster.do_vfog||Raster.do_haze||Raster.do_water);
			if(post)
				vol_post=this;
			drawVolume(post?VOL_SKY:VOL_ALL);
			TheScene->popMatrix();
			glDepthMask(GL_TRUE);
			return;
		}
		bool v3d=threeD()&& Render.draw_shaded();
		glActiveTexture(GL_TEXTURE0);
		glEnable(GL_TEXTURE_2D);
		glTexEnvf(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_TRUE);
    	glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);

		if(v3d ){
			Raster.surface=1;
		    Raster.set_all();
		    map->make_current();
		    switch(clouds_mode){
		    case CLOUDS_BILLBOARDS:
		    case CLOUDS_GS_SHADER:
		    	glEnable(GL_POINT_SPRITE);
				setSpritesTexture();
				break;
		    case CLOUDS_POINTS:
				setSpritesTexture();
		    	glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
				break;
		    case CLOUDS_NO_SHADER:
		    case CLOUDS_VOLUME:
		    	glDisable(GL_POINT_SPRITE);
				break;
		    }
		}
		else{
			if(threeD())
				map->frontface=GL_FRONT_AND_BACK;
			//else if(TheScene->backside() || inside())
			else if(inside())
				map->frontface=GL_BACK;
			else //if(outside())
				map->frontface=GL_FRONT;
		}
		Shell::render_object();
		map->frontface=GL_FRONT;
		TheScene->popMatrix();
		glDepthMask(GL_TRUE);
    	glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);
	}
}

//-------------------------------------------------------------
// CloudLayer::setProgram() set shader program
//-------------------------------------------------------------
bool CloudLayer::setProgram(){
	bool v3d=threeD();
	bool vol=volume();
	if(v3d && !vol && map->tid!=TOP)
		return false;
	bool texs_enabled=Render.textures();

	if(Raster.lines()){
		texs_enabled=false;
		glPolygonMode(GL_FRONT,GL_LINE);
		glPolygonMode(GL_BACK,GL_LINE);
	}
	else{
		glPolygonMode(GL_FRONT,GL_FILL);
		glPolygonMode(GL_BACK,GL_FILL);
	}

	char defs[512]="";
	sprintf(defs,"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),Lights.size);
	if(inside())
		sprintf(defs+strlen(defs),"#define BACK\n");
	// cloud shadows on the ground follow the scene's Shadows setting
	if(vol && Raster.shadows() && !TheScene->light_view() && !TheScene->test_view())
		sprintf(defs+strlen(defs),"#define VOL_GROUND_SHADOWS\n");
	if(vol && vol_pass==VOL_ALL)
		sprintf(defs+strlen(defs),"#define VOL_TERRAIN\n");
	else if(vol && vol_pass==VOL_POST)
		sprintf(defs+strlen(defs),"#define VOL_POST\n");

	// FIXME: 3d noise textures seem to be broken (7/5/12)
	//if(!v3d)
	//	sprintf(defs+strlen(defs),"#define N3D\n");

	Sky *sky=((Spheroid*)parent)->get_sky();
	Color haze(1,1,1);
	Color halo(1,1,1);
	Color twilight(0,0,0);
	Color scatter(1,1,1);

	double twilite_min=-0.2;
	double twilite_max=0.2;
	double twilite_dph=0;
	double haze_grad=1;
	double haze_zfar=0;
	double day_grad=2;

	if(sky){
		twilite_min=sky->twilite_min;
		twilite_max=sky->twilite_max;
		twilite_dph=sky->twilite_dph;
		halo=sky->halo_color;
		scatter=sky->scatter_color;
		twilight=sky->twilite_color;
		if(Render.haze() && parent == TheScene->viewobj){
			haze=sky->haze_color;
			haze_grad = sky->haze_grad;
			haze_zfar = sky->haze_zfar;
			day_grad=sky->shine;
			if(sky->inside())
				sprintf(defs+strlen(defs),"#define HAZE\n");
		}
	}

	GLSLVarMgr vars;
	GLSLMgr::setDefString(defs);
	TerrainProperties *tp=map->tp;

	TerrainData::vol_shader=vol;   // volume: all noise is shader noise
	tp->initProgram();
	if(Td.clouds && !vol)
		Td.clouds->initProgram();
	TerrainData::vol_shader=false;

	//GLSLMgr::init3DNoiseTexture();

	double gndlvl=parent->size+TheScene->gndlvl;
	float sky_ht=sky?sky->size-gndlvl:size-gndlvl;

	vars.newBoolVar("lighting",Render.lighting());
	vars.newBoolVar("textures",texs_enabled);
	vars.newFloatVar("haze_zfar",haze_zfar);
	vars.newFloatVar("haze_grad",haze_grad);
	vars.newFloatVar("day_grad",day_grad);
	vars.newFloatVec("Haze",haze.red(),haze.green(),haze.blue(),haze.alpha());
	vars.newFloatVec("Halo",halo.red(),halo.green(),halo.blue(),halo.alpha());
	vars.newFloatVec("Twilight",twilight.red(),twilight.green(),twilight.blue(),twilight.alpha());

	vars.newFloatVar("sky_ht",sky_ht);
	vars.newFloatVar("eye_ht",TheScene->height);
	vars.newFloatVar("twilite_min", -2.0f);
	vars.newFloatVar("twilite_max",  2.0f);
	vars.newFloatVar("twilite_dph",twilite_dph);
	Sky::setSunVars(vars,sky);   // sunrise/sunset reddening (sunlight.h)
	// sun elevation at the viewer (clouds.2d.frag: sun disk behind clouds),
	// as Sky::init_render()
	{
		double sunSin=-1;
		Point pc=parent->point.mm(TheScene->invViewMatrix);
		Point up=(TheScene->vpoint-pc).normalize();
		for(int i=0;i<Lights.numLights();i++){
			Point l=(Lights[i]->point.mm(TheScene->invViewMatrix)-pc).normalize();
			double s=up.dot(l);
			sunSin=s>sunSin?s:sunSin;
		}
		vars.newFloatVar("sun_sin",sunSin);
	}
	Sky::setSunDiskVars(vars);   // sun disk size (clouds.volume.frag)

	Point p=point.mm(TheScene->invViewMatrix);
	Point center=p.mm(TheScene->viewMatrix);
	vars.newFloatVec("center",center.x,center.y,center.z);
	vars.newFloatVec("Diffuse",diffuse.red(),diffuse.green(),diffuse.blue(),diffuse.alpha());
	vars.newFloatVar("ROWS",sprites_dim);
	vars.newFloatVar("INVROWS",1.0/sprites_dim);
	vars.newFloatVar("rseed",rseed);

	//UniformBool *backfacing=vars.newBoolVar("backfacing",0);
	Point cp=TheScene->vpoint;

	double dht,dpmin,dpmax;
	dpvars(dht,dpmin,dpmax);

	vars.newFloatVar("dpmin",dpmin);
	vars.newFloatVar("dpmax",dpmax);
	vars.newFloatVar("ldp",Raster.ldp);

	//cout<<"CloudLayer::setProgram "<<Raster.ldp<<endl;

	//cout <<"clouds dpmin:"<<dpmin<<" dpmax:"<<dpmax<<endl;

	// sky haze for the clouds (cloud_haze.h): the effects pass skips sky
	// pixels, which is where clouds are drawn. Strength: the sky's own haze
	// (sky.back.frag Haze.a), not the terrain's Raster.haze_hf, which is
	// attenuated by eye height/LOD - the clouds were then never fully hazed,
	// which showed at night (sunlit high clouds against a dark haze)
	{
		Color hc=Raster.haze_color;
		double ha=0.0;
		if(Raster.do_haze && sky)
			ha=sky->haze_color.alpha()*Render.haze_value();
		vars.newFloatVec("ch_color",hc.red(),hc.green(),hc.blue());
		vars.newFloatVar("ch_min",Raster.haze_min);
		vars.newFloatVar("ch_max",Raster.haze_max);
		vars.newFloatVar("ch_grad",Raster.haze_grad);
		vars.newFloatVar("ch_ampl",ha);
	}
	if(vol){
		// cloud shadows on the ground: the planet's or moon's Shadow settings
		Spheroid *ps=(Spheroid*)parent;
		Color sc=ps->shadow_color;
		vars.newFloatVec("vol_shadow",sc.red(),sc.green(),sc.blue(),ps->shadow_intensity);
	}
	set_wscale();
	if(vol){
		setVolumeVars(vars);
		if(noise_dp)       // option (Object tab "DP"): costly for the ray march
			addNoiseDP();
		GLSLMgr::loadProgram("clouds.volume.vert","clouds.volume.frag");
	}
	else if(v3d){
		switch(clouds_mode){
		case CLOUDS_BILLBOARDS:
			glBindTexture(GL_TEXTURE_2D, sprites_image);
			vars.newIntVar("sprites",0);
			GLSLMgr::loadProgram("clouds.bb.vert","clouds.3d.frag");
			break;
		case CLOUDS_POINTS:
			glBindTexture(GL_TEXTURE_2D, sprites_image);
			vars.newIntVar("sprites",0);
			GLSLMgr::loadProgram("clouds.ps.vert","clouds.ps.frag");
			break;
		case CLOUDS_GS_SHADER:
			glBindTexture(GL_TEXTURE_2D, sprites_image);
			vars.newIntVar("sprites",0);
			GLSLMgr::input_type=GL_POINTS;
			GLSLMgr::output_type=GL_TRIANGLE_STRIP;
			GLSLMgr::tesslevel=0;
			//GLSLMgr::max_output=4;  // special case
			GLSLMgr::loadProgram("clouds.gs.vert","clouds.3d.frag","clouds.geom");
			break;
		case CLOUDS_NO_SHADER:
			GLSLMgr::loadProgram("clouds.test.vert","clouds.test.frag");
			break;
		}
	}
	else{
		if(noise_dp)
			addNoiseDP();
		GLSLMgr::loadProgram("clouds.2d.vert","clouds.2d.frag");
	}

	GLhandleARB program=GLSLMgr::programHandle();

	if(!program)
		return false;

    tp->setProgram();
    if(Td.clouds)
    	Td.clouds->setProgram();

 	vars.setProgram(program);

	vars.loadVars();
	GLSLMgr::setFBOWritePass();
	TheScene->setProgram();

	double resolution= sqrt(map->resolution/16);

	if(vol){
		renderVolume();
		return false;
	}
	if(v3d){
		glEnable(GL_BLEND);
		map->frontface=GL_BACK;
		glDisable(GL_CULL_FACE);
		float pts=cmin;// max=64;
		int n=map->triangles.size;
		double ext=TheScene->wscale*size/cp.length();
		double dht=TheScene->height/size;
		double df=lerp(dht,0.0,1,0.5,0.1);
		//double dht=(TheScene->height-size)/size;
		double maxext= df*ext;
		if(map->callLists[SHADER_LISTS][1]==0){
			map->callLists[SHADER_LISTS][1]=glGenLists(1);
			glNewList(map->callLists[SHADER_LISTS][1], GL_COMPILE);
			//cout << "new list 3d clouds  ["<<SHADER_LISTS<<"]["<<1<<"] id:"<<map->callLists[SHADER_LISTS][1]<<endl;
			switch(clouds_mode){
			case CLOUDS_BILLBOARDS:
				break;
			case CLOUDS_POINTS:
				glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
				glBegin(GL_POINTS);
				break;
			case CLOUDS_GS_SHADER:
				glBegin(GL_POINTS);
				break;
			case CLOUDS_NO_SHADER:
				glBegin(GL_TRIANGLES);
				break;
			}

			int tcnt1=0;
			int tcnt2=0;
			Point ec=center;
			ec=ec.normalize();

			for(int i=0;i<n;i++){
				Triangle *triangle=map->triangles[n-i-1]; // back to front render order
				if(!triangle->visible || triangle->backfacing)
					continue;
				Point v=triangle->normal();
				if(triangle->type==BOTTOM && inside())
					p=Point(0,0,0)-p;

				FColor c=triangle->color();
				Point p=triangle->vertex();
				Point m=triangle->center();
				double ext=triangle->extent();
				double rsize=ext/TheView->viewport[3];
				double tsize=smax*ext;
				Point p1=m*10000;
				p1=p1-p1.floor();
				p1=p1*256;

				int ns=num_sprites;

				double thickness=triangle->depth();
				double angle=crot*(0.5+Random(p1.x,p1.y,p1.z));
				double y=crot>0.5?0.5+RAND(1):0.5; // random reflection
				double z=0.5+RAND(2); // random point size
				double d=triangle->density(); // sprite type
				double max=lerp(thickness,0,0.1,0.25,1); // increase detail at top-bottom surface boundary
#ifdef SPRITES_FROM_EXTENT
				// Size each sprite from its own triangle's on-screen extent
				// (ext, pixels) instead of a fixed pixel range, so a distant
				// cloud near the horizon (a few pixels across) isn't drawn with
				// sprites hundreds of pixels wide. Sprites are larger than their
				// triangle so neighbours overlap into one cloud (quad side ~=
				// pts pixels; the view-angle scatter factor is not applied to
				// the size, see ssize below). Capped at half the screen height.
				// Sprites tab: Size (cmin, default 16) sets the overlap,
				// cmin/8 x the triangle (16 -> 2.0); Range (cmax, 1-4, default
				// 4) sets the random size variation (4: 40-100%, 1: 85-100%).
				{
					double overlap=cmin/8.0;
					double var=0.15*cmax;
					pts=overlap*ext*max*(1.0-var*(1.0-z));
				}
				pts=clamp(pts,1.0,0.5*TheView->viewport[3]);
#else
				pts=lerp(z*resolution*max,0,1,cmin,cmin*(1+cmax));
#endif

				//pts=pts<tsize?tsize:pts;
				Point viewdir = p.mm(TheScene->viewMatrix);
				viewdir=viewdir.normalize();

				// for orbital view decrease size of clouds near horizon
				Point vn=v-p;                           // line from normal (unit-less) to vertex
	            Point norm =vn.normalize();
	            Point vp = TheScene->vpoint - p;        // line from eye to vertex
	            vp = vp.normalize();
	            double dpv = norm.dot(vp);              // in surface views max for side of clouds facing eye
	            if(dpv<0)
	            	continue;
	            Point dm=TheScene->vpoint - m;          // line from eye to vertex
	            m=m.normalize();                        // line from vertex to planet center
	            dm=dm.normalize();
	            double dpm=dm.dot(m);                   // in orbital view dp = 0 at horizon 1 directly below

				double mx=maxext*dpv;
				if(pts>mx)
					pts=mx;

				double ht=TheScene->height;
				double depth=ht-parent->size;
				double dht=ht/depth;                    // eye ht as fraction of planet radius

				double maxs=lerp(dht,0,2,smax,dpm);     // reduces scatter at planet horizon in orbital view
				double scatter=lerp(dpv,0,1,0.0,maxs);  //

				//c=Color(scatter/maxs,0,1-scatter/maxs);

				ht=m.length()-gndlvl;
				depth = TheScene->vpoint.distance(m);
				d=clamp(d,0,sprites_dim*sprites_dim-0.9);
				double zht=triangle->height();
				double transmission=clamp(0.5+diffusion*20*zht,0,1);

				double a=c.alpha();
				c=c*transmission; // note: Color * operator doesn't preserve alpha (sets it to 1.0)
				c=c.clamp();
				glColor4d(c.red(), c.green(), c.blue(), a*transmission);
				glNormal3dv(v.values());

				double ts=sqrt(2.0)*pts/TheView->viewport[3];  // center offset
#ifdef SPRITES_FROM_EXTENT
				// pts is already the wanted size: don't shrink it again by the
				// view-angle scatter factor (that made slanted clouds - most of
				// them seen from the ground - break into small flakes)
				double ssize=ts;
#else
				double ssize=scatter*ts;
#endif

				glVertexAttrib4d(GLSLMgr::CommonID1, ht, depth,transmission, d); // Constants1

				switch(clouds_mode){
				case CLOUDS_BILLBOARDS: // billboards
					glVertexAttrib4d(GLSLMgr::TexCoordsID,angle*2*PI-PI/4, scatter*ts,0,0);
					glBegin(GL_TRIANGLE_FAN);
					for(int i=0;i<4;i++)
						glVertex4d(p.x,p.y,p.z,(double)i);
					glEnd();
					for(int i=0;i<ns-1;i++){
						double r1=0.5+RAND(i+3);
						double r2=0.5+RAND(i+3+ns);
						double r3=0.5+RAND(i+3+2*ns);
						double ra=2*PI*(i/ns+0.2*r2);
						double rr=rsize*(1+0.3*r3);
						glVertexAttrib4d(GLSLMgr::TexCoordsID,crot*r1*2*PI-PI/4, scatter*ts,ra,scatter*rr);
						glBegin(GL_TRIANGLE_FAN); // big overhead: glBegin called for each point
						for(int j=0;j<4;j++)
							glVertex4d(p.x,p.y,p.z,(double)j);
						glEnd();
					}
					break;
				case CLOUDS_POINTS: // point-sprites (non directional)
					glVertexAttrib4d(GLSLMgr::TexCoordsID, d, angle*2*PI, pts, y);
					glVertex3dv(p.values());
					break;
				case CLOUDS_GS_SHADER: // geometry shader
					glVertexAttrib4d(GLSLMgr::TexCoordsID,angle*2*PI-PI/4, ssize,0,0);
					glVertex3d(p.x,p.y,p.z);
					for(int i=0;i<ns-1;i++){
						double r1=0.5+RAND(i+3);
						double r2=0.5+RAND(i+3+ns);
						double r3=0.5+RAND(i+3+2*ns);
						double ra=2*PI*(i/ns+r2);
						double rr=rsize*(1+0.3*r3);
						//double rr=0.5*ts*(1+r3);
						glVertexAttrib4d(GLSLMgr::TexCoordsID,crot*r1*2*PI-PI/4, ssize,ra,scatter*rr);
						glVertex3d(p.x,p.y,p.z);
					}
					break;
				case CLOUDS_NO_SHADER: // OGL triangles (no shader)
					glVertex3dv(triangle->d1->point().values());
					glVertex3dv(triangle->d2->point().values());
					glVertex3dv(triangle->d3->point().values());
					break;
				}
			}
			switch(clouds_mode){
			case CLOUDS_BILLBOARDS:
				break;
			default:
				glEnd(); // all but billboards render all primitives in single glBegin loop
				break;
			}
			glEndList();
		}
		glCallList(map->callLists[SHADER_LISTS][1]);
		return false;
	}
	else{
		glEnable(GL_BLEND);
		glEnable(GL_CULL_FACE);
		if(map->frontface==GL_BACK)
			glCullFace(GL_FRONT);
		else
			glCullFace(GL_BACK);
		return true;
	}
}

//-------------------------------------------------------------
// Volume clouds (clouds_mode CLOUDS_VOLUME)
//
// The view rays are built from the GL matrices in effect for this layer
// (GL_PROJECTION holds the lookat, GL_MODELVIEW the layer's object
// transform). With A = P*M, the eye is A^-1*(0,0,1,0) (the point that maps
// to w=0) and a screen corner's ray passes through A^-1*(x,y,1,1). Doing
// this in double precision gives the eye, the corner rays and the sun
// direction directly in the layer's object space: planet center at the
// origin, unscaled. Converted to km for the shader.
//-------------------------------------------------------------
static void vol_mmul(const double *A,const double *B,double *C){ // column major C=A*B
	for(int c=0;c<4;c++)
		for(int r=0;r<4;r++){
			double s=0;
			for(int k=0;k<4;k++)
				s+=A[k*4+r]*B[c*4+k];
			C[c*4+r]=s;
		}
}
static void vol_mvec(const double *A,const double *v,double *o){
	for(int r=0;r<4;r++)
		o[r]=A[r]*v[0]+A[4+r]*v[1]+A[8+r]*v[2]+A[12+r]*v[3];
}
static bool vol_minv(const double *m,double *inv){ // 4x4 Gauss-Jordan
	double a[4][8];
	for(int r=0;r<4;r++)
		for(int c=0;c<4;c++){
			a[r][c]=m[c*4+r];
			a[r][c+4]=(r==c)?1:0;
		}
	for(int c=0;c<4;c++){
		int piv=c;
		for(int r=c+1;r<4;r++)
			if(fabs(a[r][c])>fabs(a[piv][c]))
				piv=r;
		if(fabs(a[piv][c])<1e-300)
			return false;
		if(piv!=c)
			for(int k=0;k<8;k++){ double t=a[c][k]; a[c][k]=a[piv][k]; a[piv][k]=t; }
		double d=a[c][c];
		for(int k=0;k<8;k++)
			a[c][k]/=d;
		for(int r=0;r<4;r++){
			if(r==c) continue;
			double f=a[r][c];
			if(f!=0)
				for(int k=0;k<8;k++)
					a[r][k]-=f*a[c][k];
		}
	}
	for(int r=0;r<4;r++)
		for(int c=0;c<4;c++)
			inv[c*4+r]=a[r][c+4];
	return true;
}
//#define DEBUG_VOLUME_CLOUDS
void CloudLayer::setVolumeVars(GLSLVarMgr &vars){
	const double KM=1.609344/MILES;      // km per scene unit
	Point eye,ray[5],fwd,sun;
	GLfloat ld[4]={1,1,1,1};
	if(vol_pass==VOL_POST){
		// after the effects pass: GL matrices, lights and scene state
		// (eyeref, xpoint) have changed, so reuse the main pass's geometry
		eye=vol_geo[0];
		for(int i=0;i<4;i++)
			ray[i]=vol_geo[1+i];
		fwd=vol_geo[5];
		sun=vol_geo[6];
		for(int i=0;i<4;i++)
			ld[i]=vol_ld[i];
	}
	else{
		double M[16],P[16],A[16],Ai[16],Mi[16];
		TheScene->getMatrix(GL_MODELVIEW,M);
		TheScene->getMatrix(GL_PROJECTION,P);
		vol_mmul(P,M,A);
		if(!vol_minv(A,Ai) || !vol_minv(M,Mi))
			return;
		double v[4],e[4];
		v[0]=0;v[1]=0;v[2]=1;v[3]=0;
		vol_mvec(Ai,v,e);
		eye=Point(e[0]/e[3],e[1]/e[3],e[2]/e[3]);
		// The draw frame is eye-relative: MapData::point() returns
		// point_-TheScene->xpoint when eyeref() is set, so the planet center
		// is at -xpoint in the draw frame, not at the origin.
		Point pc(0,0,0);
		if(TheScene->eyeref())
			pc=Point(0,0,0)-TheScene->xpoint;   // planet center, draw frame
		// corner rays to the far plane, NOT normalized: points on the far
		// plane are linear across the screen, so the shader's bilinear
		// interpolation of these is exact (it normalizes per pixel). Scaled
		// by the center ray's length to keep the values near 1.
		double ndc[5][2]={{-1,-1},{1,-1},{-1,1},{1,1},{0,0}};
		for(int i=0;i<5;i++){
			double f[4];
			v[0]=ndc[i][0];v[1]=ndc[i][1];v[2]=1;v[3]=1;
			vol_mvec(Ai,v,f);
			Point fp(f[0]/f[3],f[1]/f[3],f[2]/f[3]);
			ray[i]=fp-eye;
		}
		double rl=ray[4].length();
		if(rl<=0)
			return;
		fwd=ray[4]/rl;                      // view axis (unit), layer frame
		for(int i=0;i<4;i++)
			ray[i]=ray[i]/rl;
		eye=eye-pc;                         // eye, planet-centered (after rays)
		// sun: GL light 0 position is in the modelview (eye) frame
		GLfloat lp[4]={0,0,1,0};
		glGetLightfv(GL_LIGHT0,GL_POSITION,lp);
		glGetLightfv(GL_LIGHT0,GL_DIFFUSE,ld);
		double l[4]={lp[0],lp[1],lp[2],lp[3]},lo[4];
		vol_mvec(Mi,l,lo);
		sun=(lp[3]!=0)?Point(lo[0]/lo[3],lo[1]/lo[3],lo[2]/lo[3])-pc:Point(lo[0],lo[1],lo[2]);
		sun=sun.normalize();
		// saved for the VOL_POST pass
		vol_geo[0]=eye;
		for(int i=0;i<4;i++)
			vol_geo[1+i]=ray[i];
		vol_geo[5]=fwd;
		vol_geo[6]=sun;
		for(int i=0;i<4;i++)
			vol_ld[i]=ld[i];
	}

	Sky *sky=((Spheroid*)parent)->get_sky();
	Color skyc=sky?sky->color():Color(0.45,0.75,0.9);

	double rg=parent->size*KM;
	// layer level: the layer Height (Object tab), like a 2D layer's shell:
	// the clouds are centered on it (it moves the layer up and down).
	// vol_top (Height on the Volume tab) is the cloud thickness, and
	// vol_hvar (Ht Var, km) stretches each cloud by random amounts: its
	// top up to vol_hvar higher, its base up to vol_hvar lower
	double level_km=(size-parent->size)*KM;
	if(level_km<0)
		level_km=0;
	double base_km=fmax(level_km-0.5*vol_top-vol_hvar,0.0);   // lowest cloud base (not below the ground)
	double top_km=level_km+0.5*vol_top+vol_hvar;
	eye=eye*KM;
	double ht=eye.length()-rg;
	double far_km=ht>top_km?400:60;          // km: longer rays from above the clouds

#ifdef DEBUG_VOLUME_CLOUDS
	cout<<"volume clouds: eyeref "<<TheScene->eyeref()<<" pc "<<pc.x*KM<<","<<pc.y*KM<<","<<pc.z*KM
		<<" eye ht "<<ht<<" km rg "<<rg<<" km sun "<<sun.x<<","<<sun.y<<","<<sun.z
		<<" ray00 "<<ray[0].x<<","<<ray[0].y<<","<<ray[0].z<<endl;
#endif
	vars.newFloatVec("vol_eye",eye.x,eye.y,eye.z);
	vars.newFloatVec("vol_ray00",ray[0].x,ray[0].y,ray[0].z);
	vars.newFloatVec("vol_ray10",ray[1].x,ray[1].y,ray[1].z);
	vars.newFloatVec("vol_ray01",ray[2].x,ray[2].y,ray[2].z);
	vars.newFloatVec("vol_ray11",ray[3].x,ray[3].y,ray[3].z);
	vars.newFloatVec("vol_sun",sun.x,sun.y,sun.z);
	// existing Lighting tab controls:
	//   Diffuse   sunlight color * strength
	//   Ambient   sky light color * strength (underside brightness)
	//   Darken    (diffusion) how much darker the cloud base is than the top
	//   Specular  alpha: silver lining (forward scattering) strength
	//   Shine     forward scattering sharpness
	//   Radiance  (emission) self glow
	double sunI=3.2*diffuse.alpha();
	vars.newFloatVec("vol_sun_color",sunI*ld[0]*diffuse.red(),sunI*ld[1]*diffuse.green(),sunI*ld[2]*diffuse.blue());
	vars.newFloatVec("vol_sky_color",skyc.red(),skyc.green(),skyc.blue());
	// air color for the distance fade (lit for the time of day, dark at
	// night): distant clouds fade toward this, not the scene pixel behind
	// them, which has the stars in it
	Color hazec=sky?sky->haze_lit:skyc;
	vars.newFloatVec("vol_haze_color",hazec.red(),hazec.green(),hazec.blue());
	double ambI=6.0*ambient.alpha();       // default alpha 0.15 -> 0.9
	vars.newFloatVec("vol_amb_color",ambI*ambient.red(),ambI*ambient.green(),ambI*ambient.blue());
	vars.newFloatVar("vol_amb_base",clamp(1.0-0.5*diffusion,0.0,1.0));
	double ems=emission.alpha();
	vars.newFloatVec("vol_emission",ems*emission.red(),ems*emission.green(),ems*emission.blue());
	vars.newFloatVar("vol_fwd_g",clamp(shine/(shine+3.0),0.0,0.95));
	vars.newFloatVar("vol_fwd_w",clamp(3.5*specular.alpha(),0.0,1.0));
	vars.newFloatVar("vol_rg",rg);
	vars.newFloatVar("vol_rb",rg+level_km);
	vars.newFloatVar("vol_rt",rg+top_km);
	// heights above the ground (km, from doubles) for the precise ray/shell
	// intersections in clouds.volume.frag (eye, lowest cloud base, highest top)
	vars.newFloatVec("vol_hts",ht,base_km,top_km);
	vars.newFloatVar("vol_depth",vol_top);
	vars.newFloatVar("vol_far",far_km);
	vars.newFloatVar("vol_cov",vol_cov);
	vars.newFloatVar("vol_freq",vol_freq);
	vars.newFloatVar("vol_wfreq",0.09);
	vars.newFloatVar("vol_sigma",vol_sigma);
	vars.newFloatVar("vol_efreq",8.0);
	vars.newFloatVar("vol_estr",vol_estr);
	vars.newFloatVar("vol_hvar",vol_hvar);
	vars.newFloatVar("vol_haze",80.0);
	// fewer view ray steps where it doesn't show (the cost is per step):
	// - the reflection sky view (only seen in water): 1/4
	// - while the view moves: 1/2. Full steps again when it stops (the
	//   frames after a move have moved() clear)
	// - neither while saving movie frames (the path can be recorded with them)
	int steps=(int)vol_steps;
	if(TheScene->capturing())
		;
	else if(View::sky_view)
		steps/=4;
	else if(TheScene->moved())
		steps/=2;
	vars.newIntVar("vol_steps",steps<16?16:steps);
	// noise level of detail (as GLSLMgr::setVertexAttributes Position1.w):
	// orders = log2(0.25*wscale/depth), wscale in km
	double wscale=0.5*TheScene->window_width*size/tan(RPD*TheScene->fov/2);
	vars.newFloatVar("vol_wlog",log2(0.25*wscale*KM));
	vars.newFloatVar("vol_seed",fmod(fabs(rseed)*137.0,97.0));
	vars.newFloatVar("vol_km2scene",1.0/KM);
	// terrain pixels: window depth (FBOTex2.g = gl_FragCoord.z) to eye depth
	// (scene units) as effects.frag: 1/(ws2*z+ws1); then distance along a ray
	// = depth/dot(ray,view axis)
	{
		double zn=TheScene->znear;
		double zf=TheScene->zfar;
		vars.newFloatVar("vol_ws1",1/zn);
		vars.newFloatVar("vol_ws2",(zn-zf)/zf/zn);
		vars.newFloatVec("vol_fwd",fwd.x,fwd.y,fwd.z);
	}
}
//-------------------------------------------------------------
// CloudLayer::drawVolume() full screen ray march: doesn't need (or wait
// for) visible map cells, so set up what Spheroid::render_object and
// Map::render_shaded would and call setProgram directly. The layer's
// matrix must be set (render(), postEffectsHook())
//   VOL_SKY   sky pixels only (terrain pixels: after the effects pass)
//   VOL_ALL   sky and terrain pixels
//   VOL_POST  terrain pixels, over the effects image (FBOTex3/4)
//-------------------------------------------------------------
void CloudLayer::drawVolume(int pass){
	vol_pass=pass;
	// noise seed (TNnoise::setProgram reads TheNoise.rseed): the post pass
	// must use the main pass's, not whatever object set it last
	double nseed=TheNoise.rseed;
	if(pass==VOL_POST)
		TheNoise.rseed=vol_nseed;
	else
		vol_nseed=TheNoise.rseed;
	Raster.surface=1;
	Raster.set_all();
	set_lighting();
	first=1;
	TerrainData::vol_shader=true;
	terrain.init_render();
	TerrainData::vol_shader=false;
	Td.albedo=albedo;
	Td.shine=shine;
	Td.ambient=ambient;
	Td.emission=emission;
	Td.diffuse=diffuse;
	Td.specular=specular;
	map->make_current();
	map->tid=ID0;
	map->tp=Td.properties[ID0];
	Td.tp=map->tp;
	if(map->tp)
		setProgram();
	first=0;
	glUseProgram(0);
	vol_pass=VOL_SKY;
	TheNoise.rseed=nseed;
}

//-------------------------------------------------------------
// CloudLayer::postEffectsHook() EffectsMgr hook between the effects pass
// and postproc: draw the volume clouds over the (hazed, fogged, water
// reflected) terrain. Returns true if attachments 0/1 were written.
//-------------------------------------------------------------
CloudLayer *CloudLayer::vol_post=0;
bool CloudLayer::postEffectsHook(){
	CloudLayer *c=vol_post;
	vol_post=0;
	if(!c || !c->isEnabled() || !c->volume())
		return false;
	// the effects pass (GLSLMgr::drawFrameBuffer) left identity matrices
	// in GL: the view rays and sun come from the main pass's (saved in
	// setVolumeVars), so no matrices are needed here
	glMatrixMode(GL_MODELVIEW);
	c->drawVolume(VOL_POST);
	glMatrixMode(GL_MODELVIEW);
	glDepthMask(GL_TRUE);
	glEnable(GL_DEPTH_TEST);
	return true;
}

// draw the full screen quad for clouds.volume.frag
void CloudLayer::renderVolume(){
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);
	glDisable(GL_CULL_FACE);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();
	// Drawn in strips of about 64 rows with a flush after each: one quad
	// over a big window could run for seconds on the GPU (dense clouds at
	// pano size), and Windows resets the driver when one job runs past 2 s
	// (black screen, then the driver crashes VTX). The vertex shader is
	// linear in the position, so strips give the same pixels.
	GLint vp[4];
	glGetIntegerv(GL_VIEWPORT,vp);
	int nstrips=vp[3]/64;
	if(nstrips<1)
		nstrips=1;
	for(int i=0;i<nstrips;i++){
		float y0=-1.0f+2.0f*i/nstrips;
		float y1=-1.0f+2.0f*(i+1)/nstrips;
		glBegin(GL_QUADS);
			glVertex3f(-1.0f,y0,0.0f);
			glVertex3f( 1.0f,y0,0.0f);
			glVertex3f( 1.0f,y1,0.0f);
			glVertex3f(-1.0f,y1,0.0f);
		glEnd();
		glFinish();
	}
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();
	glEnable(GL_DEPTH_TEST);
}

//-------------------------------------------------------------
// CloudLayer::threeD() return true for volume clouds
//-------------------------------------------------------------
bool CloudLayer::threeD()
{
	if(clouds/*&& clouds->threeD()*/)
		return true;
	return false;
}

//-------------------------------------------------------------
// CloudLayer::volume() return true for ray-marched volume clouds
// (vol_mode set, or all 3D layers if clouds_mode is CLOUDS_VOLUME).
// Volume clouds don't need a clouds() node: the shape comes from the
// Point Z expression and the tint from Color (a clouds() node left over
// from sprite mode is ignored)
//-------------------------------------------------------------
bool CloudLayer::volume()
{
	return vol_mode>0 || (clouds_mode==CLOUDS_VOLUME && threeD());
}

//-------------------------------------------------------------
// CloudLayer::setClouds() set clouds expression
//-------------------------------------------------------------
#define CLOUD_EXPR_STR 8192
void CloudLayer::setClouds(TNclouds *c){
	char t[CLOUD_EXPR_STR];
	t[0]=0;
	c->valueString(t);
	TNode *root=terrain.get_root();
	if(root)
		root->valueString(t);
	if(clouds){
		delete clouds;
		clouds=0;
	}
	TNclouds *nc=(TNclouds*)TheScene->parse_node(t);
	terrain.set_root(nc);    // deletes the old root
	terrain.init();
	TerrainData::add_TNclouds(nc);
	clouds = nc;
	invalidate();
}

//-------------------------------------------------------------
// find the Z(...) term in an expression string: returns its start (or
// npos) and sets len to its length including the parentheses
//-------------------------------------------------------------
static size_t findZTerm(const std::string &e,size_t &len){
	size_t p=0;
	while((p=e.find("Z(",p))!=std::string::npos){
		if(p>0 && (isalnum((unsigned char)e[p-1]) || e[p-1]=='_')){
			p+=2;
			continue;
		}
		int depth=0;
		for(size_t i=p+1;i<e.size();i++){
			if(e[i]=='(')
				depth++;
			else if(e[i]==')'){
				depth--;
				if(depth==0){
					len=i-p+1;
					return p;
				}
			}
		}
		return std::string::npos;
	}
	return std::string::npos;
}

//-------------------------------------------------------------
// CloudLayer::defaultZ() Generate's Z() term for a kind of layer, with
// every random value in the middle of its range ("" if none)
//-------------------------------------------------------------
std::string CloudLayer::defaultZ(int gtype){
	double rsave[RANDS],ssave[RANDS];
	for(int i=0;i<RANDS;i++){
		rsave[i]=r[i]; ssave[i]=s[i];
		r[i]=0.5; s[i]=0.0;
	}
	std::string e;
	if(gtype==GN_VOL)
		e=Planetoid::randFeature(RND_CLOUDS_VOL);
	else if(gtype==GN_3D)
		e=Planetoid::randFeature(RND_CLOUDS_3D);
	for(int i=0;i<RANDS;i++){
		r[i]=rsave[i]; s[i]=ssave[i];
	}
	size_t len=0;
	size_t p=findZTerm(e,len);
	if(p==std::string::npos)
		return std::string("");
	return e.substr(p,len);
}

//-------------------------------------------------------------
// CloudLayer::setTypeExpr() expression changes when the layer is switched
// to another kind (Object tab 2D/3D/Vol):
//   Vol  no clouds() wrapper; the Z() term becomes the Vol default (pixel
//        noise: the cloud shape) - added if there isn't one
//   3D   the Z() term becomes the 3D default (vertex noise: the sprite
//        stack height); the caller adds the clouds() wrapper
// Other terms (Color etc.) are kept.
//-------------------------------------------------------------
void CloudLayer::setTypeExpr(int gtype){
	if(gtype==GN_VOL && clouds)
		deleteClouds();
	TNode *root=terrain.get_root();
	if(!root)
		return;
	char t[CLOUD_EXPR_STR];
	t[0]=0;
	root->valueString(t);
	std::string e(t);
	std::string z=defaultZ(gtype);
	if(z.empty())
		return;
	size_t len=0;
	size_t p=findZTerm(e,len);
	if(p!=std::string::npos)
		e.replace(p,len,z);
	else if(e.empty())
		e=z;
	else
		e=z+"+"+e;
	TerrainData::clouds=0;
	TNode *nr=(TNode*)TheScene->parse_node((char*)e.c_str());
	if(!nr){
		cout<<"CloudLayer::setTypeExpr error parsing "<<e<<endl;
		return;
	}
	terrain.set_root(nr);    // deletes the old root
	terrain.init();
	clouds=TerrainData::clouds;
	invalidate();
}

//-------------------------------------------------------------
// CloudLayer::deleteClouds() delete clouds expression
//-------------------------------------------------------------
void CloudLayer::deleteClouds(){
	if(clouds){
		char t[512];
		t[0]=0;
		NodeIF *n=clouds->getParent();
		clouds->removeNode();
		n->valueString(t);
		//cout<<t<<endl;
		delete clouds;
	}
	clouds=0;
	TerrainData::add_TNclouds(clouds);
	invalidate();
}

//-------------------------------------------------------------
// CloudLayer::map_color()   modulate render color
//-------------------------------------------------------------
void CloudLayer::map_color(MapData*d,Color &c)
{

	if(!terrain.get_root())
		c=color();
	if(Render.draw_shaded())
		return;

	static Point lp;
	static Point lv;
	static Point vp;

	if(first){
 		lp=Lights[0]->point.mm(TheScene->invViewMatrix);
		vp=TheScene->vpoint;
		lv=lp-vp;
		lv=lv.normalize();
		lp=lp.normalize();
		vp=vp.normalize();
		first=0;
	}
	if(map->frontface==GL_BACK && Render.twilite()){
		Point p=d->mpoint();
		Point pv=(p-TheScene->vpoint);
		double ds=p.length();
		double dist=pv.length();
		double dp2=lv.dot(pv)/dist;
		double a=c.alpha();
		if(dp2>0 && a>0){
			double dp1=lp.dot(p)/ds;
			double a1=rampstep(-0.4,-0.6,dp1,1,0);
			double a2=rampstep(0.5,1,dp2,0,1);
			dp2=dp2*fabs(dp2);
			double f=rampstep(0.2,-0.2,dp1,0,1);
			c=c.blend(Raster.blend_color,f*dp2);
			//c=c.blend(Lights[0]->color,0.8*a2);
			c.set_alpha(a);
		}
	}
}
//-------------------------------------------------------------
// CloudLayer::force_adapt()   adapt needed test
//-------------------------------------------------------------
bool CloudLayer::force_adapt() {
	if(TheScene->viewobj==getObjParent() && day==0.0)
	    return false;
	return true;
}

//-------------------------------------------------------------
// CloudLayer::init() set common variables
//-------------------------------------------------------------
void CloudLayer::init()
{
	Gscale=1/hscale/size;
	exprs.init();
	get_vars();
	set_geometry();
	terrain.init();
	clouds = TerrainData::clouds;
	TerrainData::vol_shader=volume();
	terrain.init_render();
	TerrainData::vol_shader=false;
	terrain.set_eval_mode(0);
	map->make();
}

//-------------------------------------------------------------
// CloudLayer::adapt_object()   object level adapt
//-------------------------------------------------------------
void CloudLayer::adapt_object()
{
	if(!isEnabled())
		return;
	if(threeD())
		map->set_conv(0.1);

	map->make_current();
	terrain.set_init_mode(1);
	exprs.eval();
	terrain.init();
	TerrainData::vol_shader=volume();
	terrain.init_render();
	TerrainData::vol_shader=false;
	terrain.set_eval_mode(0);

	clouds = TerrainData::clouds;
	// volume clouds are ray-marched in a full screen pass: no map cells
	// (sprite shells) are needed, only the compiled expression
	if(volume())
		return;
	bool v3d=false;

	if(threeD()){
		map->frontface=GL_FRONT_AND_BACK;
		v3d=true;
	}
	else{
		if(inside())
			map->frontface=GL_BACK;
		else
			map->frontface=GL_FRONT;
	}

	terrain.setAdaptMode();
	if(v3d && Render.draw_shaded() && !volume()){
		map->set_sort(1);
		map->set_make_lists(1);
		map->enablelists(false);
	}
	else{
		map->set_sort(0);
		map->enablelists(true);
		map->set_make_lists(0);
	}

	glDepthMask(GL_FALSE);

	set_wscale();

	map->adapt();
	map->frontface=GL_FRONT;

	glDepthMask(GL_TRUE);
}

//-------------------------------------------------------------
// CloudLayer::render_object()   lower level render
//-------------------------------------------------------------
void CloudLayer::render_object()
{
	show_render_state(this);
	Shell::render_object();
}

double CloudLayer::vol_dflt_base=0.5;   // miles

//-------------------------------------------------------------
// CloudLayer::defaultHeight() random height for a new layer (miles)
//   2D (high, thin cloud shell):        20-50 miles
//   3D sprites and volume (cloud base):  5-10 miles
//-------------------------------------------------------------
double CloudLayer::defaultHeight(int gtype){
	if(gtype==GN_3D || gtype==GN_VOL)
		return 5+5*Rand();
	return 50+30*Rand();
}

//-------------------------------------------------------------
// CloudLayer::getInstance()  generate a random instance
// (scene dialog Generate: type has GN_2D, GN_3D, GN_VOL or GN_RANDOM)
// prev is the layer being replaced, or the planet when adding
//-------------------------------------------------------------
NodeIF *CloudLayer::getInstance(NodeIF *prev,int type){
	lastn=getRandValue();//*1271;
	Orbital::setRands();
	int gtype=type&GN_TYPES;
	if(gtype!=GN_2D && gtype!=GN_3D && gtype!=GN_VOL){
		double rv=Rand();
		// [Random]: 2D or volume (3D sprites only when picked explicitly)
		gtype=rv<0.4?GN_2D:GN_VOL;
	}
	CloudLayer *clouds=newTypeInstance(gtype);

	// layer height: keep a replaced layer's if it's the same kind,
	// otherwise the default for the kind
	CloudLayer *old=0;
	Orbital *planet=0;
	if(prev && prev->typeValue()==ID_CLOUDS){
		old=(CloudLayer*)prev;
		planet=(Orbital*)old->getParent();
	}
	else if(prev && (prev->typeClass()&ID_OBJECT))
		planet=(Orbital*)prev;
	if(planet){
		double psize=planet->size;
		bool same=false;
		if(old)
			same=(old->volume()==clouds->volume()) && (old->threeD()==clouds->threeD());
		if(same)
			clouds->size=old->size;
		else
			clouds->size=psize+defaultHeight(gtype)*MILES;
		clouds->ht=clouds->size-psize;
	}
	return clouds;
}

CloudLayer *CloudLayer::newInstance(bool is3d){
	return newTypeInstance(is3d?GN_3D:GN_2D);
}
//-------------------------------------------------------------
// CloudLayer::newTypeInstance()  generate a random 2D, 3D or volume layer
//-------------------------------------------------------------
CloudLayer *CloudLayer::newTypeInstance(int gtype){
	CloudLayer *clouds=TheScene->getPrototype(0,ID_CLOUDS);
	clouds->makeType(gtype);
	return clouds;
}

//-------------------------------------------------------------
// CloudLayer::makeType()  set the Generate settings and expression for a
// kind of layer (GN_2D, GN_3D, GN_VOL) from the random values r[] (in
// [0,1)) and s[] (in [-0.5,0.5)). With r=0.5 and s=0 (setDefault) every
// value is in the middle of its range; for volume clouds that's exactly
// the constructor defaults.
//-------------------------------------------------------------
void CloudLayer::makeType(int gtype){
	detail=16;
	bool is3d=(gtype==GN_3D);
	bool isvol=(gtype==GN_VOL);
	if(is3d||isvol)
		day=-(4+3*s[4]);
	else
		day=(4+3*s[5]);
	char buff[2048];
	std::string str;

	vol_mode=isvol?1:0;
	if(isvol){
		str=Planetoid::randFeature(RND_CLOUDS_VOL);
		// around the defaults (vol_* in the constructor); coverage follows
		// the Z noise amplitude (randFeature) so the sky isn't left empty
		double ampl=0.125+0.15*r[6];      // same as RND_CLOUDS_VOL
		emission=Color(1,1,1,0);
		vol_cov=-3.0*ampl*(0.8+0.4*r[9]);
		vol_top=7.5+5*r[10];
		vol_hvar=(0.15+0.2*r[11])*vol_top;   // km
		vol_freq=0.25+0.1*r[12];
		vol_estr=clamp(0.85+0.3*r[13],0.0,1.0);
		vol_sigma=0.75+0.5*r[14];
	}
	else if(is3d)
		str=Planetoid::randFeature(RND_CLOUDS_3D);
	else
		str=Planetoid::randFeature(RND_CLOUDS_2D);
	strcpy(buff,str.c_str());

	// TerrainData::clouds may point into an expression being replaced;
	// parsing the new one (terrain.init) sets it again if it has clouds()
	TerrainData::clouds=0;
	TNode *root=TheScene->parse_node(buff);
	if(root){
	    terrain.set_root(root);
	    terrain.init();
	}
	else
	    cout<<"error building cloudlayer"<<endl;
	clouds=TerrainData::clouds;   // so threeD() is right before init()
}

//-------------------------------------------------------------
// CloudLayer::replaceNode() replace this layer in the scene tree.
// Shell::replaceNode() gives the new layer this layer's height. That's
// right for the same kind of layer, but a different kind keeps its own
// height (e.g. a generated Vol layer replacing a 2D one at 30 miles)
//-------------------------------------------------------------
NodeIF *CloudLayer::replaceNode(NodeIF *n){
	if(n && n->typeValue()==ID_CLOUDS){
		CloudLayer *c=(CloudLayer*)n;
		int g=c->cloudType();
		if(g!=cloudType()){
			NodeIF *p=getParent();
			double psize=((Object3D*)p)->size;
			double h=c->ht>0?c->ht:defaultHeight(g)*MILES;
			c->ht=h;
			c->size=psize+h;
			c->setParent(p);
			c->set_geometry();
			p->replaceChild(this,n);
			return n;
		}
	}
	return Shell::replaceNode(n);
}

//-------------------------------------------------------------
// CloudLayer::cloudType() kind of layer: GN_2D, GN_3D or GN_VOL
//-------------------------------------------------------------
int CloudLayer::cloudType(){
	if(volume())
		return GN_VOL;
	return threeD()?GN_3D:GN_2D;
}

//-------------------------------------------------------------
// CloudLayer::setDefault() scene dialog "Default": the settings Generate
// makes for this kind of layer, with no randomness (every random value
// in the middle of its range, seed 0). Keeps the layer height, name and
// enabled state.
//-------------------------------------------------------------
void CloudLayer::setDefault(){
	int gtype=cloudType();

	// generic settings from a new layer (as Generate starts from)
	CloudLayer *proto=TheScene->getPrototype(0,ID_CLOUDS);
	if(proto){
		tilt=proto->tilt;
		pitch=proto->pitch;
		rot_phase=proto->rot_phase;
		year=proto->year;
		set_color(proto->color());
		ambient=proto->ambient;
		emission=proto->emission;
		diffuse=proto->diffuse;
		specular=proto->specular;
		albedo=proto->albedo;
		shine=proto->shine;
		sunset=proto->sunset;
		shadow_color=proto->shadow_color;
		symmetry=proto->symmetry;
		cmin=proto->cmin;
		cmax=proto->cmax;
		smax=proto->smax;
		crot=proto->crot;
		num_sprites=proto->num_sprites;
		diffusion=proto->diffusion;
		setSpritesFile(proto->sprites_file,proto->sprites_dim);
		vol_base=proto->vol_base;
		vol_steps=proto->vol_steps;
		delete proto;
	}

	// Generate settings and expression, every random value mid range
	double rsave[RANDS],ssave[RANDS];
	for(int i=0;i<RANDS;i++){
		rsave[i]=r[i]; ssave[i]=s[i];
		r[i]=0.5; s[i]=0.0;
	}
	makeType(gtype);
	for(int i=0;i<RANDS;i++){
		r[i]=rsave[i]; s[i]=ssave[i];
	}
	setSeed(0);
}

//************************************************************
// Corona class
//************************************************************
Corona::Corona(Orbital *m, double s) : Shell(m,s)
{
#ifdef DEBUG_OBJS
	printf("Corona\n");
#endif
	map->frontface=GL_BACK;
	map->lighting=0;
	year=day=0;
	detail=3;
	gradient=1;
	hscale=0;
	noise_expr=0;
	density_expr=0;
	rate=1e-6;
	//inner_radius=m->size;
}
Corona::~Corona()
{
#ifdef DEBUG_OBJS
	printf("~Corona\n");
#endif
}


//-------------------------------------------------------------
// Corona::get_vars() reserve interactive variables
//-------------------------------------------------------------
void Corona::get_vars()
{
	if(exprs.get_local("name",Td))
		strncpy(name_str,Td.string,maxstr);
	VGET("resolution",detail,4);
	VGET("gradient",gradient,1);
	VGET("internal",internal,0);

	if(exprs.get_local("color",Td))
	    set_color(Td.c);
	if(exprs.get_local("color2",Td))
		color2=Td.c;
	if(exprs.get_local("color1",Td))
		color1=Td.c;
	else if(parent){
		color1=parent->color();
		color1.set_alpha(0.95);
		color2=((Star*)parent)->emission;
	}
	TNvar *var=exprs.getVar((char*)"noise.expr");
	if(var){
		noise_expr=var->right;
		applyNoiseFunction();
	}
	else{
		noise_expr=0;
		char dstr[256];
		sprintf(dstr,"Density(1.0)");
	    density_expr=TheScene->parse_node(dstr);
	}
}

//-------------------------------------------------------------
// Corona::set_vars() set common variables
//-------------------------------------------------------------
void Corona::set_vars()
{
	VSET("resolution",detail,4);
	VSET("gradient",gradient,1);
	VSET("internal",internal,0);

	exprs.set_var("color1",color1);
	exprs.set_var("color2",color2);
}

//-------------------------------------------------------------
// Corona::setProgram() set shader program
//-------------------------------------------------------------
bool Corona::setProgram(){
	char frag_shader[128]="corona.frag";
	char vert_shader[128]="corona.vert";
	GLSLMgr::setDefString("");


	double dpmin,dpmax;

	double r=parent->size;
	double d=point.length();
	double s=size; // radius of shell
	double h=s-r;
	double theta=asin(r/d);
	double l1=sqrt(d*d-r*r);
	double l2=sqrt(s*s-r*r);
	double L=l1+l2;
	double D=L*cos(theta);
	double x=D-d;   // may be negative because l2 length constrained to r
	double dp=x/s;  // cos(phi)

	if(inside()){
	  	dpmax=dp;
	  	dpmin=h/(h+r);
	}
	else{
	  	//dpmax=sqrt(d*d-s*s)/d;
	  	//dpmax=l2/s;
	  	dpmax=dp;
	  	dpmin=l1/d;
	}

	TerrainProperties *tp=map->tp;

	tp->initProgram();

	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	GLSLVarMgr vars;

	FColor outer=FColor(color2);
	FColor inner=FColor(color1);

	double t=animation?rate*TheScene->time:0.0;

	vars.newFloatVar("rseed",rseed+t);

	vars.newFloatVar("dpmax",dpmax);
    vars.newFloatVar("dpmin",dpmin);
    vars.newFloatVar("gradient",gradient);
    vars.newFloatVec("outer",outer.values(),4);
    vars.newFloatVec("inner",inner.values(),4);

	Point p=point.mm(TheScene->invViewMatrix);
	p=p.mm(TheScene->viewMatrix);
	vars.newFloatVec("center",p.x,p.y,p.z);
	vars.setProgram(program);
	vars.loadVars();
	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	else
		GLSLMgr::setFBORenderPass();

	GLSLMgr::loadVars();

	tp->setProgram();
	TheScene->setProgram();

	glEnable(GL_BLEND);
	return true;
}

//-------------------------------------------------------------
// Corona::set_surface() set properties
//-------------------------------------------------------------
void Corona::set_surface(TerrainData &data)
{
	Spheroid::set_surface(data);
	 if(density_expr){
		 density_expr->right->eval();
	    if(!Td.get_flag(SNOISEFLAG))
	    	S0.density=S0.s;
	    //cout<<S0.density<<endl;
	 }
}
//-------------------------------------------------------------
// Corona::map_color()   modulate render color
//-------------------------------------------------------------
void Corona::map_color(MapData*n,Color &col)
{
	if(Render.draw_shaded())
		return;
    static double p1=0;
    static double p2=90;
    static Color  c1;
 	if(first){
 	   	c1=color1;
 	   	Point pv=point;
		double d=pv.length();
		double s=parent->size;
		double r=size;
		double ct=s/d;
		double st=sin(acos(ct));

		Point q=Point(s*st,-s*ct,0);
		Point e=Point(0,-d,0);
		Point v=q-e;
		v=v.normalize();
		double a=v.dot(v);
		double b=v.dot(e)*2;
		double c=e.dot(e)-(r*r);
		double x=0.5*(-b+sqrt(b*b-4*a*c))/a;
		Point p=e+(v*x);
		p=p.spherical();
	    p1=rampstep(r,s,d,0,-45);
		p2=1.02*p.y;
		first=0;
	}
	double f1=rampstep(p2,p1,n->phi(),1,0);
	double f2=f1*f1*f1;

	double f=gradient*f2+(1-gradient)*f1;

 	if(!terrain.get_root())
		col=color2;
 	double a=col.alpha();
    col=col.blend(c1,f);
 	col.set_alpha(a*f);
}

//------------------------------------------------------------
// Corona::getNoiseFunction() return noise function
//-------------------------------------------------------------
int Corona::getNoiseFunction(char *buff)
{
	buff[0]=0;
	TNvar *var=exprs.getVar((char*)"noise.expr");
	if(!var)
		return 0;
	TNode *expr=var->getExprNode();
	if(!expr)
		expr=var->right;

	if(!expr)
		return 0;

	expr->valueString(buff);
	return 1;
}

//------------------------------------------------------------
// Corona::setNoiseFunction() set noise function
//-------------------------------------------------------------
void Corona::setNoiseFunction(char *expr) {
	TNvar *var = exprs.getVar((char*) "noise.expr");
    if(var && strlen(expr)==0){
    	exprs.removeVar("noise.expr");
    }
    else if (!var) {
    	var=addExprVar("noise.expr",expr);
	} else
		var->setExpr(expr);
}

//------------------------------------------------------------
// Corona::applyNoiseFunction() set & apply noise function
//-------------------------------------------------------------
void Corona::applyNoiseFunction()
{
	TNvar *var=exprs.getVar((char*)"noise.expr");
	char dstr[256];
	if(var){
		var->applyExpr();
		noise_expr=var->right;
		char argstr[256];
		argstr[0]=0;
		noise_expr->valueString(argstr);
		sprintf(dstr,"Density(%s)",argstr);
		density_expr=TheScene->parse_node(dstr);
	}
	else{
		sprintf(dstr,"Density(1.0)");
		density_expr=TheScene->parse_node(dstr);
	}
}

//-------------------------------------------------------------
// Corona::render_pass() select for scene pass
//-------------------------------------------------------------
int Corona::render_pass()
{
    clr_selected();

	if(!local_group() || offscreen() || !isEnabled())
	    return 0;

	if(getParent()==TheScene->viewobj)
		clear_pass(FG0);
	else if(local_group())
		clear_pass(BG3);

    return selected();
}
//-------------------------------------------------------------
// Corona::adapt_pass() select for scene pass
//-------------------------------------------------------------
int Corona::adapt_pass()
{
	return Spheroid::adapt_pass();
}

//-------------------------------------------------------------
// Corona::getInstance() return prototype or randomly selected object
//-------------------------------------------------------------
NodeIF *Corona::getInstance(){
	return TheScene->getInstance(type());
}
//-------------------------------------------------------------
// Corona::render_object()   lower level render
//-------------------------------------------------------------
void Corona::render_object() {

	if (Raster.auximage()) // skip surface fog/water effects
		return;
	show_render_state(this);
	//if(inside())
		map->frontface=GL_BACK;
	//else
	//	map->frontface=GL_FRONT;

	glDisable(GL_DEPTH_TEST);
	first = 1;
	if(density_expr){
		terrain.set_root(density_expr);
		terrain.init();
		terrain.init_render();
	}
	else
		terrain.init_render();
	map->render();
	first = 0;
	glEnable(GL_DEPTH_TEST);
	terrain.clr_root();
	map->frontface=GL_FRONT;
	glCullFace(GL_BACK);

}

//-------------------------------------------------------------
// Corona::orient()   tilt
//-------------------------------------------------------------
void Corona::orient()
{
    double view[16];
    TheScene->getMatrix(view);

	Matrix A(view);
	Matrix B=A*TheScene->InvEyeMatrix;

	minv(B.values(),view,4);

	Point p;

	if(TheScene->eyeref())
	     p=(Point(0,0,0)-TheScene->xoffset).mm(view);
	else
	     p=TheScene->eye.mm(view);
	p=p.spherical();

	// rotate to orient axis to point to eye

    TheScene->rotate(p.x,0,1,0);	 // remove theta
	TheScene->rotate(90+p.y,0,0,1);	 // remove phi,rotate pole down

	//TheScene->set_matrix(0);
	//setMatrix();

}

void Corona::setMatrix(){
	TheScene->set_matrix(0);
}


//************************************************************
// Halo class
//************************************************************
Halo::Halo(Orbital *m, double s) : Shell(m,s)
{
#ifdef DEBUG_OBJS
	printf("Halo\n");
#endif
	if(m){
		size=m->size;
		ht=0;
	}
	density=0.1;
	gradient=0.9;
	detail=2;
	color1=WHITE;
	color2=WHITE;
	map->frontface=GL_BACK;
}
Halo::~Halo()
{
#ifdef DEBUG_OBJS
	printf("~Halo\n");
#endif
}
//-------------------------------------------------------------
// Halo::get_vars() reserve interactive variables
//-------------------------------------------------------------
void Halo::get_vars()
{
	VGET("resolution",detail,4);
	VGET("gradient",gradient,1);
	VGET("density",density,0.2);
	if(exprs.get_local("color1",Td))
		color1=Td.c;
	if(exprs.get_local("color2",Td))
		color2=Td.c;
}

//-------------------------------------------------------------
// Halo::set_vars() set common variables
//-------------------------------------------------------------
void Halo::set_vars()
{
	VSET("resolution",detail,4);
	VSET("gradient",gradient,1);
	VSET("density",density,0.2);
	exprs.set_var("color1",color1);
	exprs.set_var("color2",color2);
}
//-------------------------------------------------------------
// Halo::set_rotation()   tilt
//-------------------------------------------------------------
void Halo::orient()
{
	//Shell::set_rotation();
    double view[16];
    TheScene->getMatrix(view);

	Matrix A(view);
	Matrix B=A*TheScene->InvEyeMatrix;

	minv(B.values(),view,4);

	Point p;

	if(TheScene->eyeref())
	     p=(Point(0,0,0)-TheScene->xoffset).mm(view);
	else
	     p=TheScene->eye.mm(view);
	p=p.spherical();

	// rotate to orient axis to point to eye

    TheScene->rotate(p.x,0,1,0);	 // remove theta
	TheScene->rotate(90+p.y,0,0,1);	 // remove phi,rotate pole down

	//TheScene->set_matrix(0);
	//setMatrix();

}

bool Halo::setProgram(){

	glEnable(GL_BLEND);
	char frag_shader[128]="halo.frag";
	char vert_shader[128]="halo.vert";
	GLSLMgr::setDefString("");
	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	double dpmin,dpmax;

	double r=parent->size;
	double d=point.length();
	double s=size; // radius of shell
	double h=s-r;
	double theta=asin(r/d);
	double l1=sqrt(d*d-r*r);
	double l2=sqrt(s*s-r*r);
	double L=l1+l2;
	double D=L*cos(theta);
	double x=D-d;   // may be negative because l2 length constrained to r
	double dp=x/s;  // cos(phi)

	if(inside()){
	  	dpmax=dp;
	  	dpmin=h/(h+r);
	}
	else{
	  	dpmax=dp;
	  	dpmin=l1/d;
	}

	//TerrainProperties *tp=map->tp;

	//tp->initProgram();

	//cout<<"Halo " << dpmin << " " << dpmax << endl;
	GLSLVarMgr vars;

	FColor outer=FColor(color2);
	FColor inner=FColor(color1);

	vars.newFloatVar("dpmax",dpmax);
    vars.newFloatVar("dpmin",dpmin);
    vars.newFloatVar("gradient",gradient);
    vars.newFloatVec("outer",outer.values(),4);
    vars.newFloatVec("inner",inner.values(),4);

	Point p=point.mm(TheScene->invViewMatrix);
	p=p.mm(TheScene->viewMatrix);
	vars.newFloatVec("center",p.x,p.y,p.z);
	vars.setProgram(program);
	vars.loadVars();
	//if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOReadWritePass();
	//else
	//	GLSLMgr::setFBORenderPass();

	GLSLMgr::loadVars();
	//tp->setProgram();

	return true;
}
//-------------------------------------------------------------
// Halo::map_color()   modulate render color
//-------------------------------------------------------------
void Halo::map_color(MapData*n,Color &col)
{
	if(Render.draw_shaded())
		return;
	double f=rampstep(90,0,n->phi(),0,1);
	f=pow(f,1+gradient);
    col=color1.mix(color2,f);
    double a=f*color2.alpha()+(1-f)*color1.alpha();
   //cout<<color1.alpha()<<" "<<col.alpha()<<endl;

 	col.set_alpha(a*f);
}
//-------------------------------------------------------------
// Halo::render_object()   lower level render
//-------------------------------------------------------------
void Halo::render_object() {
	if (Raster.auximage()) // skip surface fog/water effects
		return;
	show_render_state(this);
	glDisable(GL_DEPTH_TEST);
	map->render();
	first = 0;
	glEnable(GL_DEPTH_TEST);

}
void Halo::setMatrix(){
	TheScene->set_matrix(0);
}

//-------------------------------------------------------------
// Halo::render_pass() select for scene pass
//-------------------------------------------------------------
int Halo::render_pass() {
	clr_selected();

	if (!local_group() || offscreen() || !isEnabled())
		return 0;
	if (getParent() == TheScene->viewobj)
		clear_pass(FG0);
	else
		clear_pass(BG3);
	return selected();

}

//************************************************************
// Ring class
//************************************************************
int Ring::ring_id=0;
Ring::Ring(Planet *m, double s, double r) : Shell(m,s)
{
	set_cargs(2);
	width=r;
	inner_radius=s;
	shadow_op_valid=false;
	year=0;
	day=0;
	tilt=0;
	map=new RingMap(inner_radius,width);
	size=inner_radius+width;
	set_geometry();
	validate();
	select_exclude();
	fg_include();
	detail=3;
}
Ring::~Ring()
{
#ifdef DEBUG_OBJS
	printf("~Ring\n");
#endif
}

//-------------------------------------------------------------
// Ring::select() render names for the object and it's children
//-------------------------------------------------------------
void Ring::select()
{
    Orbital::select();
}

//-------------------------------------------------------------
// Ring::render_pass() select for scene pass
//-------------------------------------------------------------
int Ring::render_pass()
{
	clr_selected();

    if(!local_group() || offscreen()|| !isEnabled())
		return 0;
	if(view_group()){
		if(TheScene->orbital_view()){
			if(getParent()==TheScene->viewobj)
				select_pass(BG1);
			else
				select_pass(BG2);
		}
		else if(near_group() && !inside())
			select_pass(FG0);
		else
			clear_pass(BG2);
	}
	else
		clear_pass(BG5);
    return selected();
}

//-------------------------------------------------------------
// Ring::shadow_pass() select for scene pass
//-------------------------------------------------------------
int Ring::shadow_pass()
{
	clr_selected();
	if(analytic_shadows)     // ring and planet shadows are computed in the shaders
		return 0;

    if(!view_group())
		return 0;
	if(near_group())
		select_pass(FGS);
	else
		select_pass(BGS);
    return selected();
}

//-------------------------------------------------------------
// Ring::set_geometry() configure map
//-------------------------------------------------------------
void Ring::set_geometry()
{
	size=inner_radius+width;
	map->radius=inner_radius;
	map->frontface=GL_FRONT;
	map->object=this;
	map->set_transparant(1);
}

//-------------------------------------------------------------
// Ring::rebuild() rebuild map
//-------------------------------------------------------------
void Ring::rebuild()
{
	if(invalid()){
		delete map;
		map=new RingMap(inner_radius,width);
		set_geometry();
		terrain.set_init_mode(1);
		exprs.eval();
		terrain.init();
		terrain.setAdaptMode();
		map->make();
		validate();
	}
	ObjectNode::rebuild();
}

void Ring::set_tilt()
{
	// use planet tilt parent reference
	((Orbital*)parent)->set_tilt();
}

//-------------------------------------------------------------
// Ring::setProgram() set shader program
//-------------------------------------------------------------
bool Ring::setProgram(){
	char frag_shader[128]="ring.frag";
	char vert_shader[128]="ring.vert";
	char defs[128]="";

	TerrainProperties *tp=map->tp;
	sprintf(defs,"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),Lights.size);
	if(analytic_shadows){
		if(Raster.shadows())
			sprintf(defs+strlen(defs),"#define SPHERE_SHADOWS\n");
	}
	else if(Raster.shadows()&&Raster.farview())
		sprintf(defs+strlen(defs),"#define SHADOWS\n");
	GLSLMgr::setDefString(defs);
	tp->initProgram();

	GLSLMgr::loadProgram(vert_shader,frag_shader);
	GLhandleARB program=GLSLMgr::programHandle();
	if(!program){
		return false;
	}
    Planetoid *parent=getParent();
    // shadow intensity on the ring: the ring's own (Lighting tab), so the
    // planet's shadow on the ring and the ring's shadow on the planet can be
    // set separately
    double alpha=shadow_color.alpha();
	GLSLVarMgr vars;
	//vars.newFloatVar("emission",emission.alpha());
	vars.newFloatVec("Emission",emission.red(),emission.green(),emission.blue(),emission.alpha());
	vars.newFloatVec("Shadow",shadow_color.red(),shadow_color.green(),shadow_color.blue(),alpha);
	vars.newFloatVec("Diffuse",diffuse.red(),diffuse.green(),diffuse.blue(),diffuse.alpha());

	double twilite_min=-0.3;
	double twilite_max=0.4;
	double twilite_dph=0;

	vars.newFloatVar("twilite_min",twilite_min);
	vars.newFloatVar("twilite_max",twilite_max);
	vars.newFloatVar("twilite_dph",twilite_dph);
	//vars.newBoolVar("lighting",Render.lighting());
	if(analytic_shadows){
		// opacity profile for the planet's ring shadow (Planetoid::setProgram)
		float op[RING_NOP];
		if(ringProfile(this,op,RING_NOP)){
			for(int i=0;i<RING_NOP;i++)
				shadow_op[i]=op[i];
			shadow_op_valid=true;
		}
		// shadows of the planet and its moons on the ring (ring.frag
		// SPHERE_SHADOWS)
		setShadowSpheres(vars,parent,0);
	}

	tp->setProgram();

	if(TheScene->inside_sky()||Raster.do_shaders)
		GLSLMgr::setFBOWritePass();
	else
		GLSLMgr::setFBORenderPass();

	vars.setProgram(program);
	vars.loadVars();
	TheScene->setProgram();

	return true;
}

//-------------------------------------------------------------
// Ring::map_color()   modulate render color
//-------------------------------------------------------------
void Ring::map_color(MapData*d,Color &c)
{
	static double a=0;
	static Point sv;
	if(!terrain.get_root())
		c=color();
	if(first){
		a=rampstep(1,0,Raster.sky_color.alpha(),0.5,1);
    	Raster.shadow_darkness=rampstep(0,1,Raster.sky_color.alpha(),1,0.5);
    	first=0;
    }
}

//-------------------------------------------------------------
// Ring::render_object() render the object
//-------------------------------------------------------------
void Ring::render_object()
{
	//if(TheScene->select_mode())
	//	return;
	if(Raster.auximage()) // skip surface fog/water effects
		return;
	first=1;
	//map->lighting=0;
	if(TheScene->render_mode()){
		show_render_state(this);
    	Orbital::set_lighting();
    	Lights.setAttenuation(point);
		Lights.modDiffuse(Raster.sky_color);
		//Raster.init_lights(0);

		Raster.init_lights(0);
		map->lighting=1;
		Color c=color();
		if(Raster.sky_color.alpha())
		    c=c.blend(Raster.sky_color,Raster.sky_color.alpha());
		if(emission.alpha())
		    c=c.blend(emission,emission.alpha());
		c.set_alpha(1);
		Lights.setEmission(c);
	}
	else{
		Raster.init_lights(0);
	    map->lighting=0;
	}
	Spheroid::render_object();
}

//-------------------------------------------------------------
// Ring::save() archive
//-------------------------------------------------------------
void Ring::save(FILE *f)
{
	orbit_radius=width;
	double s=size;
	size=s-width;
	Spheroid::save(f);
	orbit_radius=0;
	size=s;
}

//-------------------------------------------------------------
// Ring::scale() 	set znear, zfar
//-------------------------------------------------------------
int  Ring::scale(double &zn, double &zf)
{
	const double MINZN=1e-5;

	double x,y,z,w,y1,y2,x1,x2;
	double aspect=TheScene->aspect;
	double d=TheScene->epoint.distance(point);
	double rmax=1.3*size;
	double rmin=size-width;

	setvis(OFFSCREEN);

	if(d<rmin){
		zn=rmin-d;
		if(zn<MINZN)
	   		zn=MINZN;
	   	zf=rmax+d;
	   	setvis(INSIDE);
	   	return INSIDE;
	}
	if(d<rmax){
		zn=MINZN;
		if(zn<MINZN)
	   		zn=MINZN;
	   	zf=rmax+d;
	   	setvis(INSIDE);
		return INSIDE;
	}

	z=point.mz(TheScene->lookMatrix);	// screen z (before perspective)
	if(z>=0)
		return OFFSCREEN;

	w=fabs(rmax+width/tan(RPD*TheScene->fov/2)/z);
	x=point.mx(TheScene->projMatrix)/z;	// screen x (-1..1)
	x2=x+w;
	x1=x-w;
	if(x1>aspect || x2<-aspect)
		return OFFSCREEN;
	y=point.my(TheScene->projMatrix)/z;	// screen y (-1..1)
	y2=y+w; y1=y-w;
	if(y1>1 || y2<-1)
		return OFFSCREEN;

	zn=-z-rmax;
	zf=-z+rmax;
	if(zn<MINZN)
	   zn=MINZN;
	setvis(OUTSIDE);
	return OUTSIDE;
}
//-------------------------------------------------------------
// Ring::getInstance()  generate a random instance
//-------------------------------------------------------------
NodeIF *Ring::getInstance(){
	return newInstance();
}

//-------------------------------------------------------------
// Ring::getInstance(prev,type) a generated ring replacing prev: sized to
// prev's planet. (newInstance() starts from the prototype, whose radius
// and width are absolute (Ring(1.5,0.2)), while the Ring tab shows them
// in planet radii; a replace doesn't go through setPrototype(), which
// sizes an added ring, so a generated replacement came out at 1.5 and
// 0.2 planet units)
//-------------------------------------------------------------
NodeIF *Ring::getInstance(NodeIF *prev,int type){
	Ring *ring=newInstance();
	NodeIF *p=prev?prev->getParent():0;
	if(p && (p->typeClass()&ID_OBJECT))
		ring->setDefaultSize(((Object3D*)p)->size);
	return ring;
}

//-------------------------------------------------------------
// Ring::setDefaultSize() default radius and width for a new ring, about
// one planet radius each (the Ring tab's Radius and Width ~1)
//-------------------------------------------------------------
void Ring::setDefaultSize(double psize){
	inner_radius=psize*(1.0+0.2*Rand());
	width=psize*(0.8+0.4*Rand());
	set_geometry();
	invalidate();   // the map was made with the old radius and width:
	                // rebuild() makes a new one (set_geometry() can't)
}

//-------------------------------------------------------------
// Ring::setInstance()  generate a random instance
//-------------------------------------------------------------
Ring *Ring::newInstance(){
	Ring *ring;

	ring=TheScene->getPrototype(0,TN_RING);
	// the texture name "R<id>" must be new: rings with the same name share
	// one image. (ring_id was lastn, a shared global that other code resets,
	// so every generated ring got "R0" and the same texture)
	{
		char rname[32];
		ring_id=(int)(100000*getRandValue());
		for(int i=0;i<1000;i++){
			sprintf(rname,"R%d",ring_id);
			if(!images.imageInfo(rname))
				break;
			ring_id++;
		}
	}
	lastn=ring_id;   // the colors below too (lastn may be left the same)
	ring->setRseed(URAND(lastn++));

	Color tc,mix;
	const int ncolors=8;
	Color colors[ncolors];
	const int nrands=10;

	double r[nrands];
	double s[nrands];
	for(int i=0;i<nrands;i++){
		r[i]=URAND(lastn++);
		s[i]=RAND(lastn++);
	}

	tc=Color(0.5+3*r[4],0.2+2*r[5],0.8*r[5],r[2]);
    mix=Color(0.4+2*r[7],0.9*r[8],0.2+0.3*r[9],r[3]);
	colors[0]=mix;
    colors[1]=tc.lighten(0.1+0.4*r[8]);
    colors[1].set_alpha(0.1*s[6]);
	colors[2]=tc.darken(0.75+0.2*s[7]);
	colors[2].set_alpha(0.1*r[3]);
	colors[3]=tc.lighten(0.5+0.1*s[8]);
	colors[4]=tc;
	colors[4].set_alpha(0);
	colors[5]=tc.darken(0.9+0.6*s[9]);
	colors[6]=tc.lighten(0.9+0.6*s[6]);
	colors[7]=tc.darken(0.9);
	colors[7].set_alpha(0);

	char buff[2048];

	sprintf(buff,"bands(\"R%d\",TMP|NORM|REFLECT,64,%g,%g",ring_id,0.2+0.1*s[0],0.4+0.2*s[1]);

	for(int i=0;i<ncolors;i++){
		Color c=colors[i];
		strcat(buff,",");
		c.toString(buff+strlen(buff));
	}
	strcat(buff,");\n");
	TNinode *img=(TNinode*)TheScene->parse_node(buff);
	img->init();
	Render.invalidate_textures();
	ring->add_image(img);

	sprintf(buff,"Texture(\"R%d\",BLEND|DECAL|REPLACE|S|TEX,PHI,0.5,%g,1,0,1,2,1,0,0,0,0,0)",ring_id,0.1+r[0]);

	TNtexture *tex=(TNtexture*)TheScene->parse_node(buff);
	if(tex){
		ring->terrain.set_root(tex);
		ring->terrain.init();
	}
	else
		cout<<"error building ring texture"<<endl;
	ring->emission=Color(1,1,1,0.8);
	ring->shadow_color=Color(0,0,0,0.8);
	ring->detail=3;
	return ring;
}
