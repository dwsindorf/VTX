
#include "Octree.h"
#include "RenderOptions.h"
#include "SceneClass.h"
#include "ImageClass.h"
#include "TextureClass.h"
#include "TerrainClass.h"
#include "TerrainData.h"
#include "AdaptOptions.h"
#include "Effects.h"
#include "GLSLMgr.h"
#include "GLSLVars.h"
#include "TerrainClass.h"
#include <algorithm>
#include <chrono>


//**************** extern API area ************************

//#define DEBUG_RENDER

//#define DEBUG_STARS
//#define DEBUG_GALAXY   // night sky / galaxy model progress messages, sky dump (VTX_SKYDUMP)

extern double Radius,Theta,Phi,Density;
//extern int hits,visits,misses;

static OctTree *octree=0;
static MinMax mx1,mx2;
const double TWOPI=2.0*PI;

static double gdist=0;
static double sdist=0;
static double smax;

static double rnoise=0;
static double pnoise=0;
static double max_ext;
static int mcreated=0,mdeleted=0, mtotal=0;

static 	TerrainData Td;


extern const char *vstg[];

static void init_star_specs()
{
	if(!Render.display(OCTINFO))
		return;
	TheScene->draw_string(HDR1_COLOR,"------- galaxy info ---------------------------");
	TheScene->draw_string(HDR1_COLOR,"X    Y    Z    view       cells   fg    bg    s/c  rs");
	TheScene->draw_string(HDR1_COLOR,"-----------------------------------------------");
	mcreated=mdeleted=0;
	//mx1.reset();
	//mx2.reset();
}

void show_star_specs()
{
	if(!Render.display(OCTINFO))
		return;
	TheScene->draw_string(HDR1_COLOR,"----------------------------------------------");
	TheScene->draw_string(DATA_COLOR,"total %-6.1f new  + %-5.1f - %-5.1f",
	    mtotal/1000.0,mcreated/1000.0,mdeleted/1000.0);
	//mx1.print("ext");
	//mx2.print("rf");

	TheScene->draw_string(HDR1_COLOR,"----------------------------------------------");
}

//**************** static and private *********************

static Color star_colors[]={
	Color(1.0, 1.0, 1.0),
	Color(1.0, 1.0, 0.9),
	Color(1.0, 1.0, 0.8),
	Color(1.0, 1.0, 0.7),
	Color(1.0, 1.0, 0.6),
	Color(1.0, 1.0, 0.5),
	Color(1.0, 1.0, 0.4),
	Color(1.0, 1.0, 0.3),
	Color(1.0, 0.8, 0.6),
	Color(1.0, 0.7, 0.6),
	Color(1.0, 0.7, 1.0),
	Color(1.0, 0.7, 0.9),
	Color(0.4, 0.8, 1.0),
	Color(0.7, 0.7, 1.0)
};

static int ncolors=sizeof(star_colors)/sizeof(Color);

// expression pass for set_surface(): 1=density (zpass), 2=color (cpass)
static int sky_pass(Object3D *obj, int mode)
{
	ExprMgr &e=((Orbital*)obj)->exprs;
	int m=e.passmode();
	e.set_passmode(mode);
	return m;
}


//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// node classes
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//************************************************************
// OctNode class
//************************************************************
//-------------------------------------------------------------
// OctNode::OctNode()	constructor
//-------------------------------------------------------------
OctNode::OctNode(uint l, int x, int y, int z)
{
	set_level(l);
	lx=x;
	ly=y;
	lz=z;
	child=0;
	clr_visible();
	clr_clipped();
	set_density(0);
	set_flags(0);
	octree->nodes++;
	mcreated++;
	mtotal++;
	info.slvl=0;	   // subdivision level target
	info.tests=0;       // test flags
	info.visible=0;       // visibility flag
	info.clipped=0;       // visibility flag
	info.flags=0;       // class flag

}

//-------------------------------------------------------------
// OctNode::~OctNode()	destructor
//-------------------------------------------------------------
OctNode::~OctNode()
{
	for(int i=0;i<children();i++){
		if(child[i])
			delete child[i];
		child[i]=0;
	}
	FREE(child);
	octree->nodes--;
	mdeleted++;
	mtotal--;
}

//-------------------------------------------------------------
// OctNode::distance()	select nodes
//-------------------------------------------------------------
Point OctNode::point()
{
	return center()*octree->gscale;
}

//-------------------------------------------------------------
// OctNode::locate(Point &p) return smallest node containing point
//-------------------------------------------------------------
OctNode *OctNode::locate(Point &p)
{
	return this;
}

//-------------------------------------------------------------
// OctNode::calc_density(Point &p) return density
//-------------------------------------------------------------
double OctNode::calc_density(Point &p)
{
	return 1.0;
}

//-------------------------------------------------------------
// OctNode::size() return cell size in global units
//-------------------------------------------------------------
double OctNode::size()
{
	return cellsize()*octree->gscale;
}

//-------------------------------------------------------------
// OctNode::contains(Point &p) return true if node contains point
//-------------------------------------------------------------
int OctNode::contains(Point &p)
{
	double s=cellsize();
	Point  c=center();

	if(p.z>c.z+s || p.z < c.z-s)
		return 0;
	if(p.x>c.x+s || p.x < c.x-s)
		return 0;
	if(p.y>c.y+s || p.y < c.y-s)
		return 0;
	return 1;
}

//-------------------------------------------------------------
// OctNode::center() return center point
//-------------------------------------------------------------
Point OctNode::center()
{
	return Point(lx,ly,lz);
}

//-------------------------------------------------------------
// OctNode::randomize() set object point
//-------------------------------------------------------------
Point OctNode::randomize()
{
	Point p=center();
	double x=Random(p.x,p.y,p.z);
	double y=RAND(1);
	double z=RAND(2);
	return p+(Point(x,y,z)*(2.0*cellsize()));
}

void OctNode::setValue(){
	if(isActive()){
		Point p=center();
		Point mpt=p*octree->gscale;
		double d=mpt.distance(TheScene->vpoint);
		_value=d;
		OctTree::unsorted.add(this);
	}
}

//-------------------------------------------------------------
// OctNode::value() return distance to center point from eye
//-------------------------------------------------------------
double OctNode::value()
{
	return _value;
}

//-------------------------------------------------------------
// OctNode::visit()	apply OctNode::function to this and child nodes
//-------------------------------------------------------------
void OctNode::visit(void (OctNode::*func)())
{
	(this->*func)();
	for(int i=0;i<children();i++)
		if(child[i])
			child[i]->visit(func);
}

//-------------------------------------------------------------
// OctNode::visit()	apply function to this and child nodes
//-------------------------------------------------------------
void OctNode::visit(void (*func)(OctNode*))
{
	(*func)(this);
	for(int i=0;i<children();i++)
		if(child[i])
			child[i]->visit(func);
}

//-------------------------------------------------------------
// OctNode::split()	split node into 8 children
//-------------------------------------------------------------
void OctNode::split()
{
    if((octree->nodes>octree->maxnodes))
	   return;
	MALLOC(8,OctNode*, child);
	uint l=level()-1;
	uint s=1<<l;
	child[0]=octree->build(l,lx-s,ly+s,lz+s);
	child[1]=octree->build(l,lx+s,ly+s,lz+s);
	child[2]=octree->build(l,lx+s,ly-s,lz+s);
	child[3]=octree->build(l,lx-s,ly-s,lz+s);
	child[4]=octree->build(l,lx-s,ly+s,lz-s);
	child[5]=octree->build(l,lx+s,ly+s,lz-s);
	child[6]=octree->build(l,lx+s,ly-s,lz-s);
	child[7]=octree->build(l,lx-s,ly-s,lz-s);

	octree->init_node(this);

}

//-------------------------------------------------------------
// OctNode::combine()	delete all children
//-------------------------------------------------------------
void OctNode::combine()
{
	if(child)
		delete child;
	child=0;
	octree->init_node(this);
}

//-------------------------------------------------------------
// OctNode::clipped() return true if cell is clipped
//-------------------------------------------------------------
int OctNode::clip_test()
{
    Point p=center()*octree->gscale;
	p=p.mm(TheScene->viewMatrix);
	double x,y,z;
	z=p.mz(TheScene->lookMatrix);	// z (depth z projection)

	double esize=4*cellsize()*octree->gscale;

    if(-z<TheScene->znear-esize)
        return 1;

    double margin=fabs(esize/z);
	double t=(1+margin);

	y=p.my(TheScene->projMatrix)/z;
    if(y < -t || y >t)
        return 1;
    t*=TheScene->aspect;
	x=p.mx(TheScene->projMatrix)/z;
    if(x < -t|| x >t)
        return 1;
    if(-z>TheScene->zfar+esize)
        return 1;

	return 0;
}

//-------------------------------------------------------------
// OctNode::set_tests()	set flags
//-------------------------------------------------------------
void OctNode::set_tests()
{
	clr_tests();
	double s=cellsize();

	// test for minimum size

	if(!child && s>=octree->maxsize){
		set_stest();
		return;
	}

	if(Adapt.clip_test() && clip_test())
		set_clipped();
	else
		clr_clipped();


    double d=randomize().distance(TheScene->vpoint*octree->wscale);

	// test if inside cell

	//if(!child && d<=2*s && s>octree->minsize){
	if(!child && d<=s && s>octree->minsize){
		set_stest();
		return;
	}
	double ext,mxext,mnext;

	ext=1.2*TheScene->wscale*s/d;

	mxext=octree->normal_ext;
	if(!visible()||clipped())
		mxext=octree->hidden_ext*slevel();
	//else if(density()<octree->diffusion)
	//else if(density()<=0)
	//	mxext=octree->smooth_ext;
	else if(TheScene->viewtype==SURFACE)
		mxext*=2;
	mnext=mxext*octree->combine_factor;

	if((!child) && (ext>=mxext) && (s>octree->minsize) )
		set_stest();
	else if(ext < mnext && s<octree->maxsize)
		set_ctest();
}

//-------------------------------------------------------------
// OctNode::adapt()	adapt nodes
//-------------------------------------------------------------
void OctNode::adapt()
{
	int i,j;
	set_tests();

	if(stest())
		split();
	else if(ctest()){
		for(i=0,j=0;i<children();i++){
			if(child[i]){
				child[i]->adapt();
				if(child[i]->child==0 && child[i]->ctest()){
					delete child[i];
					child[i]=0;
				}
			}
			if(!child[i])
				j++;
		}
		if(j==8){
			delete child;
			child=0;
		}
	}
}

//-------------------------------------------------------------
// OctNode::render()	render nodes
//-------------------------------------------------------------
void OctNode::render()
{
}

//-------------------------------------------------------------
// OctNode::select()	select nodes
//-------------------------------------------------------------
void OctNode::select()
{
}

//************************************************************
// DensityNode class
//************************************************************
//-------------------------------------------------------------
// DensityNode::DensityNode()	constructor
//-------------------------------------------------------------
DensityNode::DensityNode(uint l, int x, int y, int z) : OctNode(l,x,y,z)
{
}

//-------------------------------------------------------------
// DensityNode::render()	render nodes
//-------------------------------------------------------------
void DensityNode::render()
{
	if(child || !visible())
		return;
}


//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
// tree classes
//++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//************************************************************
// OctTree class
//************************************************************
Point OctTree::last_view;
LinkedList<OctNode*> OctTree::unsorted;
ValueList<OctNode*> OctTree::sorted;
double OctTree::max_value=0;
bool OctTree::sort_nodes=true;
//-------------------------------------------------------------
// OctTree::OctTree()	constructor
//-------------------------------------------------------------
OctTree::OctTree(double s, double u)
{
	flags=0;
	levels=0;
	units=u;
	double t=1;
	while(t<s){
		t*=2;
		levels++;
	}

	size=s*units;
	fullsize=(double)(1<<levels);
	gscale=size/fullsize;    // converts from int to global
	nscale=1/fullsize;		 // converts from int to fraction (0..1)
	dispersion=2;
	diffusion=0.05;
	shape_exterior=0.0001;
	shape_interior=0;
	shape_sharpness=0.5;
	shape_solidity=1.0;
	resolution_value=0.15;
	resolution_scale=1;
	density_value=1;
	density_scale=1;

	nodes=0;
	maxnodes=40000000;
	maxsize=fullsize/8.0;
	minsize=1;
	//minsize=0.5;
	wscale=1.0/gscale;
	root=0;
	object=0;
	max_value=0;
	make_current();
}

//-------------------------------------------------------------
// OctTree::~OctTree()	destructor
//-------------------------------------------------------------
OctTree::~OctTree()
{
	make_current();
	delete root;
	root=0;
}

const char *OctTree::typeName() { return "";}

//-------------------------------------------------------------
// OctTree::rebuild()	rebuild nodes
//-------------------------------------------------------------
void OctTree::rebuild()
{
	make_current();
	delete root;
	root=0;
}

//-------------------------------------------------------------
// OctTree::make_current()	set current
//-------------------------------------------------------------
void OctTree::make_current()
{
	octree=this;
}

//-------------------------------------------------------------
// OctTree::init_node() virtual node builder function
//-------------------------------------------------------------
void OctTree::init_node(OctNode *octnode)
{
}

//-------------------------------------------------------------
// OctTree::adapt()	adapt grid
//-------------------------------------------------------------
void OctTree::adapt()
{
//printf("StarTree::adapt(%g)\n",TheScene->vpoint.length()/LY);
	make_current();
	scale();
	if(!root)
		root=build(levels-1,0,0,0);
	//if(!changed_view())
	//	return;
	//mcreated=mdeleted=0;

//	max_ext=object->resolution()*TheScene->resolution*TheScene->cellsize/resolution();
	max_ext=5*pow(TheScene->cellsize*object->resolution()*TheScene->resolution,0.2)/resolution();
	max_ext*=adapt_scale();
//cout << "ext1:"<< max_ext << endl;
//	max_ext=4*pow(TheScene->cellsize,0.2)*object->resolution()*TheScene->resolution/resolution();
//	max_ext=1.25*sqrt(TheScene->cellsize*object->resolution()*TheScene->resolution/resolution());
//cout << "ext2:"<< max_ext << endl;
    normal_ext=max_ext;
	hidden_ext=normal_ext*4;
	smooth_ext=normal_ext*1.5;
	//combine_factor=1.0/3;
	combine_factor=1.0/2;

 	visit(&OctNode::adapt);
}

//-------------------------------------------------------------
// OctTree::sortNodes() get distance sorted node array
//-------------------------------------------------------------
void OctTree::sortNodes(){
	if(sort_nodes){
#ifdef DEBUG_RENDER
		double start=clock();
#endif
		unsorted.reset();
		make_current();
		scale();
		visit(&OctNode::setValue);
		sorted.set(unsorted);
		sorted.sort();
#ifdef DEBUG_RENDER
		if(sorted.size>0){
			double sort_time=clock();
			cout << "sort time:"<< (sort_time - start)/CLOCKS_PER_SEC  << " nodes:"<< unsorted.size << endl;
		}
#endif
	}
}
//-------------------------------------------------------------
// OctTree::render() render grid
//-------------------------------------------------------------
void OctTree::render() {
#ifdef DEBUG_RENDER
	double start = clock();
#endif
	make_current();
	scale();
	if (sort_nodes) {
		if (sorted.size>0) {
			sorted.se();
			OctNode *node = sorted.at();
			while ((node = sorted--)) {
				node->render();
			}
#ifdef DEBUG_RENDER
		double render_time = clock();
		cout << "render time:" << (render_time - start) / CLOCKS_PER_SEC
				<< " nodes:" << sorted.size << endl;
#endif
		}
	} else
		visit(&OctNode::render);
}

//-------------------------------------------------------------
// OctTree::select()	select nodes
//-------------------------------------------------------------
void OctTree::select()
{
	make_current();
	scale();
	eyept=TheScene->vpoint;
	visit(&OctNode::select);
}

//-------------------------------------------------------------
// OctTree::init() init grid
//-------------------------------------------------------------
void OctTree::init()
{
}

//-------------------------------------------------------------
// OctTree::build() virtual node builder function
//-------------------------------------------------------------
OctNode *OctTree::build(uint l, int x, int y, int z)
{
	return new OctNode(l,x,y,z);
}

//-------------------------------------------------------------
// OctTree::scale() set znear zfar
//-------------------------------------------------------------
void OctTree::scale()
{
}

//-------------------------------------------------------------
// OctTree::inside() return true viewpoint is inside shape
//-------------------------------------------------------------
int OctTree::inside()
{
//	Point gp=TheScene->gpoint+TheScene->spoint-origin;
	Point gp=TheScene->gpoint-origin;
	if(gp.length()<=size)
		return 1;
	return 0;
}

//-------------------------------------------------------------
// OctTree::scale() 	set znear, zfar
//-------------------------------------------------------------
int  OctTree::scale(double &zn, double &zf)
{
	//Point gp=TheScene->gpoint+TheScene->spoint-origin;
	Point gp=TheScene->gpoint-origin;
	//Point gp=TheScene->gpoint-origin; // course znear zfar

	double gd=gp.length();

	if(gd<=size){
		zn=0.1*LY;
		zf=gd+2*size;
		return INSIDE;
	}
	else{
		zn=0.25*(gd-size);
		zf=gd+2*size;
		return OUTSIDE;
	}
}

//-------------------------------------------------------------
// OctTree::normalize() return center point
//-------------------------------------------------------------
void OctTree::normalize(Point &p)
{
	p=p*nscale;
}

//-------------------------------------------------------------
// OctTree::changed_view() return true if vpoint enters new octnode
//-------------------------------------------------------------
int OctTree::changed_view()
{
	Point p=TheScene->vpoint*wscale;
	p.x=floor(p.x);
	p.y=floor(p.y);
	p.z=floor(p.z);

	if(p!=last_view){
		last_view=p;
		return 1;
	}
	return 0;
}

//-------------------------------------------------------------
// OctTree::test_clipped() return true if cell is clipped
//-------------------------------------------------------------
int OctTree::test_clipped(Point &mp)
{

	Point p=mp.mm(TheScene->viewMatrix);
	double x,y,z;
	z=p.mz(TheScene->lookMatrix);	// z (depth z projection)

	if(-z >TheScene->zfar || -z< TheScene->znear )
		return 1;
	y=p.my(TheScene->projMatrix);   // screen y (0..2)
	if(y<z || y>-z)
		return 1;

	double t=z*TheScene->aspect;

	x=p.mx(TheScene->projMatrix);	// screen x (0..2)
	if(x<t || x>-t)
		return 1;

	return 0;
}

//-------------------------------------------------------------
// OctTree::test_surface() test if point is in shape
//-------------------------------------------------------------
double OctTree::test_surface(Point &p)
{
	return 1.0;
}

//-------------------------------------------------------------
// OctTree::point() return node point (eye ref)
//-------------------------------------------------------------
Point OctTree::point(OctNode *n)
{
    make_current();
    // returns the point in tree-local (galaxy) coords: the same frame
    // System::origin uses for a system that is a child of the galaxy.
    // n->point() depends on the eye position, so evaluate it from the eye
    // captured in select() (TheScene->vpoint may belong to another object)
    Point vsave=TheScene->vpoint;
    TheScene->vpoint=eyept;
    selpt=n->point();
    TheScene->vpoint=vsave;
	return selpt;
}

//-------------------------------------------------------------
// OctTree::draw_selpt() draw selection point
//-------------------------------------------------------------
void OctTree::draw_selpt()
{
}

//************************************************************
// DensityTree class
//************************************************************

const char *DensityTree::def_noise_expr="noise(NLOD,2,7,1,0.2)+0.5*noise(NLOD,14,5,0.5)\n";
const char *DensityTree::def_color_expr="DENSITY\n";
const char *DensityTree::def_color_list=
	"Colors("
		"Color(0.502,0.000,0.251),"
		"Color(0.000,0.000,1.000),"
		"Color(0.000,0.725,1.000),"
		"Color(0.502,1.000,1.000),"
		"Color(1.000,0.300,0.000),"
		"Color(1.000,0.702,0.200),"
		"Color(1.000,1.000,0.400),"
		"Color(1.000,1.000,0.902)"
	")\n";

//-------------------------------------------------------------
// DensityTree::DensityTree()	constructor
//-------------------------------------------------------------
DensityTree::DensityTree(double s, double u) : OctTree(s,u)
{

	twist_angle=1.3;
	compression=0.0;
	noise_saturation=2;
	noise_cutoff=0.4;
	noise_vertical=0.1;
	twist_radius=1.4;
	outer_radius=0.8;
	inner_radius=0.3;
	gradient=0.9;
	center_radius=0.3;
	center_bias=1;
	color_mix=0.5;
	color_bias=1.3;
}
DensityTree::~DensityTree()
{
}

//-------------------------------------------------------------
// DensityTree::inside() return true viewpoint is inside shape
//-------------------------------------------------------------
int DensityTree::inside()
{
	Point gp=TheScene->gpoint-origin;
	if(test_surface(gp)>=0)
		return 1;
	return 0;
}

//-------------------------------------------------------------
// DensityTree::scale() set zn zf etc
//-------------------------------------------------------------
void DensityTree::scale()
{
	Point gp=TheScene->vpoint;
	gdist=gp.length();
	rnoise=pnoise=0;
	sdist=test_surface(gp);

	if(sdist>=0){
		vtype=INSIDE;
	}
	else{
		vtype=OUTSIDE;
	}
	z1=sdist/size;
}

//-------------------------------------------------------------
// DensityTree::scale() 	set znear, zfar
//-------------------------------------------------------------
int  DensityTree::scale(double &zn, double &zf)
{
	return OctTree::scale(zn,zf);
}

//-------------------------------------------------------------
// DensityTree::build() virtual node builder function
//-------------------------------------------------------------
OctNode *DensityTree::build(uint l, int lx, int ly, int lz)
{
	DensityNode *node=new DensityNode(l,lx,ly,lz);
	init_node(node);
	return node;
}

//-------------------------------------------------------------
// DensityTree::init() init grid
//-------------------------------------------------------------
void DensityTree::init()
{
}

//-------------------------------------------------------------
// DensityTree::init_node() virtual node builder function
//-------------------------------------------------------------
void DensityTree::init_node(OctNode *octnode)
{
    DensityNode *node=(DensityNode*)octnode;

	// reject cells outside sphere bounds

	if((node->center()*nscale).length()>0.6) {
	    node->set_slevel(4);
		return;
	}

	// calculate density

	Point p=node->randomize()*nscale;
	int slevel=0;
	double dns=point_density(p,2*node->size(),slevel);
	if(dns<0){
		node->set_slevel(slevel);
		return;
	}
	node->set_density(dns);
	node->set_visible();
}

//-------------------------------------------------------------
// DensityTree::point_density() star density at a point
// - p is in fractional coords (global/size)
// - sm2 is the minimum exterior margin (init_node(): 2*cell size)
// - returns -1 (and sets slevel) for points well outside the shape
// - leaves rnoise and pnoise set for the point (as init_node() did)
//-------------------------------------------------------------
double DensityTree::point_density(Point p, double sm2, int &slevel)
{
	slevel=0;
    double r,dns=1,R,rn=0,sm,ds;

	Point gp=p*size;

	rnoise=noise_amplitude;
	pnoise=rnoise*noise_vertical;
    if(shape_exterior){
		ds=-test_surface(gp);
		double sm1=shape_exterior*size;
		sm=sm1>sm2?sm1:sm2;
		if(ds>sm){
			slevel=(int)(clamp(1,4,ds/sm));
			return -1;
		}
    }

	R=p.length();
	r=sqrt(p.x*p.x+p.z*p.z);
	rn=shape_noise(p);

	rnoise=rn;
	pnoise=noise_vertical*rn;

	gp=p*size;
	ds=test_surface(gp);
	if(ds>0 && shape_interior && vtype==OUTSIDE){
	    sm=shape_interior*size;
	    if(sm>0)
			dns=1-ds/sm;
	    else
	    	dns=0;
	}
	else if(ds<=0 && shape_exterior){
	    sm=-shape_exterior*size;
	    if(sm<0)
			dns=1-ds/sm;
	    else
	    	dns=0;
	}

	//dns=clamp(dns,0,1);

	if(dns>0){
		rn+=0.5;

		double nf=1;

		// reduce noise and increase density in core

		if(cf){
			double cb=cf+cf*rnoise;
			if(r<cb){
				nf=smoothstep(0.1*cb,cb,r,0,1);
				dns+=center_bias*(1-nf);
			}
		}
		double rd=noise_saturation*(rn-noise_cutoff);
		if(rd>0)
			rn=diffusion+rd;
		else
			rn=diffusion*(1+2*rd);
	    rn=clamp(rn,0,1);
		dns*=smoothstep(0,1,nf,1,rn);
	}

	if(gradient>0){  // reduce density with distance;
	    double g;
		if(center_radius)
		    g=gradient*rampstep(cf,outer_radius,R,0,-2);
		else
		    g=gradient*rampstep(0,outer_radius,R,0,-2);
	    dns*=exp(g);
	}
	if(dns<0)
	    dns=0;
	return dns;
}

//-------------------------------------------------------------
// DensityTree::shape_noise() shape noise amplitude at a point
// - p is in fractional coords (global/size); it is returned twisted
// - result is the rnoise value init_node() uses for a cell at p
//   (pnoise = noise_vertical*result)
//-------------------------------------------------------------
double DensityTree::shape_noise(Point &p)
{
	double rn=0;
	double R=p.length();
	double r=sqrt(p.x*p.x+p.z*p.z);
	if(twist_angle){
		double mr=0.5*twist_radius;
		double f=mr-r;
		if(f<0)
			f=0;
		else
			f=f*f*f;
		f=(mr-f)/mr;
		double a=TWOPI*twist_angle*f;
		double c=COS(a);
		double s=SIN(a);
		double x=p.x*c-p.z*s;
		double z=p.x*s+p.z*c;
		p.x=x;
		p.z=z;
	}
	Td.p=p;
	Td.density=0;
	object->set_surface(Td);
	if(noise_amplitude){
		rn=noise_amplitude*S0.density;
	}
	if(cf && r<1.5*cf){
		rn*=smoothstep(0,1.5*cf,r,0.1,1.0); // reduce noise in center
	}

	rn*=rampstep(0,0.5,R,1,0.05); // tapper noise with distance from center
	return rn;
}

//-------------------------------------------------------------
// DensityTree::render() render grid
//-------------------------------------------------------------
void DensityTree::render()
{
 	glDisable(GL_LIGHTING);
	glDisable(GL_CULL_FACE);
	//glDisable(GL_TEXTURE_2D);
	//glDisable(GL_TEXTURE_1D);
	glDisable(GL_FOG);
	glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
	glEnable(GL_POINT_SMOOTH);
	OctTree::render();
    glEnable(GL_DEPTH_TEST);
	glDisable(GL_POINT_SMOOTH);
	glPointSize(1.0f);
}

//-------------------------------------------------------------
// StarTree::make_current()	set active
//-------------------------------------------------------------
void DensityTree::make_current()
{
	OctTree::make_current();

    // static constants for test_surface

    smax=rmax=0.5*outer_radius*size;

	cf=0;
}

//-------------------------------------------------------------
// DensityTree::test_surface() test if point is in shape
//-------------------------------------------------------------
double DensityTree::test_surface(Point &p)
{
    rmax=0.5*outer_radius*size;
	smax=rmax;
	double sr=rmax+rnoise*rmax;
	return sr-p.length();
}

//************************************************************
// StarTree class
//************************************************************

//-------------------------------------------------------------
// StarTree::StarTree()	constructor
//-------------------------------------------------------------
StarTree::StarTree(double s) : DensityTree(s,LY)
{
	static int init_flag=1;
	if(init_flag){
#ifdef DEBUG_STARS
		Render.set_display(OCTINFO);
#endif
		add_initializer(init_star_specs);
		add_finisher(show_star_specs);
		init_flag=0;
	}
	// defaults to spiral galaxy
	fgpt1=2.5;
	bgpt1=1;
	fgfar=1000*LY;  // Near: night sky stars within about this (90%)
	twist_angle=1.7;
	compression=0.9;
	noise_saturation=1;
	noise_cutoff=0.05;
	noise_vertical=0.05;
	noise_amplitude=1;
	twist_radius=1.5;
	outer_radius=0.8;
	inner_radius=0.8;
	gradient=1;
	center_radius=0.3;
	center_bias=0;
	nova_density=0.01;
	nova_size=2.0;
	fg_random=1.0;
	bg_density=1;
    bg_random=1;

	set_render_fg(1);
	set_render_bg(1);
	ptscale=1;
	sky_exposure=0;
	sky_stars=4;  // more visible stars without a longer exposure (brighter band)
	sky_band=1;
	mw_ampl=1;
	hii_ampl=1;
	arm_warp=0;
	arm_lift=0;
	arm_stretch=0.1;
	gap_stretch=0.1;
	arm_widthc=-1;
	arm_waves=1;
	gap_density=1;
	young_inner=0;
	dust_lit=0;
	dust_spread=0;
	arm_ampl=1;
	sky_list=0;
	sky_nstars=0;
	sky_samples=0;
	sky_nsteps=0;
	sky_env=0;
	sky_spr=0;
	sky_litc[0]=sky_litc[1]=sky_litc[2]=0;
	sky_dtab_ok=false;
	sky_tex=0;
	sky_dlist=0;
	sky_pix=0;
	sky_vol=sky_dvol=sky_svol=0;
	sky_q=1;
	sky_d0=5;
	sky_gain=1;
	sky_gamma=0.5; // (SKY_GAMMA)
	sky_model=false;
	sky_inw=1;
	sky_black=0;
	sky_mscale=1;
	sky_mR=1;
	sky_taus=0;
	for(int i=0;i<SKY_NPARAMS;i++)
		sky_params[i]=-1;
	sky_dirty=true;
	sky_active=false;
	sky_list_dirty=true;
	sky_pick_min=0;
	vstars_list=0;
	vstars_n=0;
	vol_ms=0;
	vstars_pick=0;
	vstars_npick=0;
	vstars_fade=1;
	for(int i=0;i<12;i++)
		vstars_key[i]=-1;
	vol_eye[0]=vol_eye[1]=vol_eye[2]=0;
}

//-------------------------------------------------------------
// StarTree::GalaxyModel defaults: Milky Way like barred spiral
// - lengths are fractions of the galaxy radius
//-------------------------------------------------------------
StarTree::GalaxyModel::GalaxyModel()
{
	type=GV_BARRED;
	disk_scale=0.24;  disk_height=0.012; disk_bright=0.7; disk_outer=1.0;
	bulge_radius=0.09; bulge_flat=0.75;  bulge_bright=1.2;
	bar_length=0.22;   bar_ratio=0.34;   bar_bright=6.0;  bar_angle=25;
	arms=2;            pitch=15;         arm_width=0.13;  arm_contrast=3.0;
	arm_start=0.22;    flocculence=0.35; warp=0.45;       rotation=0;
	dust=20;           dust_offset=-0.17;dust_thick=1.0;  dust_filaments=0.8;
	hii=5;             hii_freq=30;      young=1.0;       hii_amount=0.6;  arm_radius=1;  knots=1;
	gain=1.6;          stretch=0.75;
	seed=0;
	// (Render tab Color widgets; alpha: brightness)
	cbulge=Color(0.95,0.78,0.56,1);
	cdisk =Color(0.62,0.70,0.90,1); // (also the haze between the arms)
	carm  =Color(0.56,0.67,0.92,1);
	chii  =Color(0.88,0.34,0.45,1);
	cdust =Color(1.00,0.55,0.25,0); // (off: dust only absorbs)
	ccluster=Color(0.78,0.84,0.96,1); // (was the arm color halfway to white)
}

static bool invert4(const double m[16], double inv[16]);
#define DUST_GLOW 0.12 // dust glow (color.dust) for brightness 1
//-------------------------------------------------------------
// StarTree::set_volume_vars() galaxy_vol.frag uniforms
//-------------------------------------------------------------
const char *StarTree::typeLabel(int t)
{
	static const char *names[GV_TYPES]={"Elliptical","Spiral","Barred Spiral","Flocculent",
		"Globular","Lenticular","Irregular","Peculiar"};
	return t>=0&&t<GV_TYPES?names[t]:"Spiral";
}

//-------------------------------------------------------------
// StarTree::volume_model() model for the outside view
// - gv: type and the settings that have no control
// - the shape controls are read here with a meaning for this model; the
//   octree and the night sky (inside views) keep using them as before
//     Core           bulge radius (bar length for barred spirals, core
//                    radius for ellipticals and globular clusters)
//     Twist angle    turns of the arms from their start to the rim (pitch)
//     Compression    vertical: disk thickness, bulge flattening, axis
//                    ratio of ellipticals; radial: bulge brightness
//     Gradient       radial: disk scale length; vertical: brightness
//     Noise          amplitude: arm irregularity; cutoff: arm width
//     Render tab     Dust: dust strength (as for the night sky);
//                    Nova %/size: star forming knots; color intensity:
//                    color saturation
//-------------------------------------------------------------
void StarTree::volume_model(GalaxyModel &g)
{
	g=gv;
	int t=g.type;
	double cr=clamp(center_radius,0,1);
	double comp=clamp(compression,0,1);
	// type defaults
	switch(t){
	case GV_FLOCCULENT:
		g.arms=5; g.flocculence=0; g.warp*=0.6; g.arm_contrast*=0.8;
		break;
	case GV_LENTICULAR:
		g.arm_contrast=0; g.young=0; g.hii=0; g.flocculence=0;
		break;
	case GV_PECULIAR:
		g.warp*=1.5;
		break;
	}
	bool spiral=t==GV_SPIRAL||t==GV_BARRED||t==GV_FLOCCULENT||t==GV_PECULIAR;
	// Core is the core radius as a fraction of the galaxy radius (as in
	// the octree): the bulge glow (~3 scale radii), the bar and the start
	// of the arms follow it
	if(t==GV_ELLIPTICAL)
		g.bulge_radius=0.06+0.3*cr;           // effective radius
	else if(t==GV_GLOBULAR)
		g.bulge_radius=0.12+0.3*cr;           // core radius
	else
		g.bulge_radius=std::max((t==GV_BARRED?0.16:0.35)*cr,0.02); // barred: a small nucleus in the bar
	g.bar_length=std::max(1.25*cr,0.08); // a long bar: the arms start at its ends
	g.arm_start=t==GV_BARRED?g.bar_length:std::max(0.8*cr,0.06);
	g.arm_radius=clamp(twist_radius/1.5,0.15,1.4);
	if(spiral){
		// Twist: the arms wind by Angle between the core and Radius
		// (1.5: the edge of the disk), where the arm pattern ends
		double turns=std::max(twist_angle,0.15);
		double span=log(std::max(g.arm_radius,1.3*g.arm_start)/g.arm_start);
		g.pitch=clamp(DPR*atan(span/(0.45*TWOPI*turns)),4,50);
		if(t==GV_BARRED) // two arms sweeping from the bar ends around the disk
			g.pitch=clamp(DPR*atan(span/(0.6*TWOPI*turns)),4,50);
		if(t==GV_FLOCCULENT)
			g.pitch=std::max(g.pitch,22.0); // short, open arm segments
	}
	if(t==GV_ELLIPTICAL||t==GV_GLOBULAR)
		g.bulge_flat=1-0.7*comp;              // axis ratio (E0..E7)
	else
		g.bulge_flat=1-0.5*comp;
	g.disk_height=0.006+0.03*(1-comp);
	if(t==GV_IRREGULAR)
		g.disk_height*=4;
	g.bulge_bright=2.2+2.5*clamp(center_bias,0,2);
	if(t==GV_ELLIPTICAL||t==GV_GLOBULAR)
		g.bulge_bright=3+3*clamp(center_bias,0,2);
	if(t==GV_LENTICULAR)
		g.disk_bright*=0.6;
	if(t==GV_BARRED) // the bar carries much of the central light
		g.bulge_bright*=0.5;
	if(t==GV_IRREGULAR)
		g.disk_bright*=1.5;
	g.disk_scale=0.45/(1+std::max(gradient,0.0));
	g.gain*=std::max(density_value,0.05);
	// Sky tab, as in the night sky: Exposure brightens everything, Milky
	// Way Bright the haze of unresolved young stars (arms, between them)
	g.gain*=pow(2.0,0.35*clamp(sky_exposure,0,10));
	g.young*=sqrt(std::max(sky_band,0.0));
	g.warp*=arm_ampl;
	// Density tab Width (0.1..1: 0.04..0.4 of the arm spacing); old files,
	// presets: from noise.cutoff, wider (+) or narrower (-: down to a fifth)
	if(arm_widthc>0)
		g.arm_width=0.4*arm_widthc;
	else if(noise_cutoff>=0)
		g.arm_width=clamp(g.arm_width+0.5*noise_cutoff,0.04,0.4);
	else
		g.arm_width=std::max(g.arm_width*(1+0.8*noise_cutoff),0.02);
	g.dust*=bg_random;
	if(t==GV_IRREGULAR)
		g.dust*=0.2;
	// Star Nurseries (star forming regions along the arms: red nebulae
	// and white clusters of young stars)
	// - Density: how many there are (the share of the places that have
	//   one), and a little larger
	// - Nebula %: how much of them is red nebula rather than white
	//   clusters (the slider is steep at the low end: old files have 1-2%)
	g.hii_amount=clamp(0.4*nova_size,0,1);
	g.hii_freq=clamp(0.8+0.15*nova_size,0.8,1.5); // (size factor)
	double neb=pow(clamp(nova_density,0,1),0.25);
	g.hii=3.0*2.6*neb;
	g.knots=1.6*(1-neb);
	if(t==GV_LENTICULAR)
		g.hii=0;
	// component colors: the alpha of each is its brightness
	Color *cols[6]={&g.cbulge,&g.cdisk,&g.carm,&g.chii,&g.cdust,&g.ccluster};
	for(int i=0;i<6;i++){
		Color &c=*cols[i];
		double a=clamp(c.alpha(),0,4);
		if(i==4) // dust glow: per unit of dust (Dust ~ gv_dust.x)
			a*=DUST_GLOW;
		c=Color(c.red()*a,c.green()*a,c.blue()*a,1);
	}
}

double StarTree::arm_width_value()
{
	GalaxyModel g;
	volume_model(g);
	return clamp(g.arm_width/0.4,0.1,1.0);
}

//-------------------------------------------------------------
// StarTree::vol_steps() samples along each pixel's ray of the outside view
// - from the scene quality (View menu Scene Quality: NORMAL at startup),
//   not a galaxy setting (old files' render.steps is ignored)
// - galaxy_vol.frag marches at most 256
//-------------------------------------------------------------
int StarTree::vol_steps()
{
	switch(TheScene->render_quality){
	case DRAFT: return 80;
	case HIGH:  return 200;
	case BEST:  return 256;
	default:    return 150;
	}
}

void StarTree::set_volume_vars(GLSLVarMgr &vars)
{
	GalaxyModel g;
	volume_model(g);
	double R=rmax>0?rmax:0.5*outer_radius*size;
	vars.newFloatVar("gv_iR",(float)(1.0/R));
	vars.newFloatVec("gv_type",(float)g.type,(float)vol_steps(),(float)g.seed,0.0f);
	vars.newFloatVec("gv_disk",(float)g.disk_scale,(float)g.disk_height,(float)g.disk_bright,(float)g.disk_outer);
	vars.newFloatVec("gv_bulge",(float)g.bulge_radius,(float)g.bulge_flat,(float)g.bulge_bright,0.0f);
	vars.newFloatVec("gv_bar",(float)g.bar_length,(float)g.bar_ratio,(float)g.bar_bright,(float)(RPD*g.bar_angle));
	vars.newFloatVec("gv_arms",(float)g.arms,(float)(RPD*g.pitch),(float)g.arm_width,(float)g.arm_contrast);
	vars.newFloatVec("gv_arms2",(float)g.arm_start,(float)g.flocculence,(float)g.warp,(float)(RPD*g.rotation));
	vars.newFloatVec("gv_dust",(float)g.dust,(float)g.dust_offset,(float)g.dust_thick,(float)g.dust_filaments);
	vars.newFloatVec("gv_hii",(float)g.hii,(float)g.hii_freq,(float)g.young,(float)g.hii_amount);
	vars.newFloatVec("gv_view",(float)g.gain,(float)g.stretch,(float)g.arm_radius,(float)g.knots);
	// dust.expr clouds: galaxy radius in dust units, pixel angle
	double hpix=TheScene->window_height>0?TheScene->window_height:500;
	vars.newFloatVec("gv_shape",(float)arm_warp,(float)arm_lift,(float)arm_stretch,(float)gap_stretch);
	vars.newFloatVec("gv_shape2",(float)arm_waves,(float)gap_density,(float)young_inner,(float)dust_lit);
	vars.newFloatVar("gv_dspread",(float)clamp(dust_spread,0.0,1.0));
	vars.newFloatVec("gv_dust2",(float)(R/(1000.0*LY)),(float)(RPD*TheScene->fov/hpix),(float)mw_ampl,(float)hii_ampl);
	vars.newFloatVec("gv_cbulge",(float)g.cbulge.red(),(float)g.cbulge.green(),(float)g.cbulge.blue());
	vars.newFloatVec("gv_cdisk",(float)g.cdisk.red(),(float)g.cdisk.green(),(float)g.cdisk.blue());
	vars.newFloatVec("gv_carm",(float)g.carm.red(),(float)g.carm.green(),(float)g.carm.blue());
	vars.newFloatVec("gv_chii",(float)g.chii.red(),(float)g.chii.green(),(float)g.chii.blue());
	vars.newFloatVec("gv_cdust",(float)g.cdust.red(),(float)g.cdust.green(),(float)g.cdust.blue());
	vars.newFloatVec("gv_ccluster",(float)g.ccluster.red(),(float)g.ccluster.green(),(float)g.ccluster.blue());
}

//-------------------------------------------------------------
// StarTree::render_volume() screen quad for galaxy_vol.frag
// - called with the volume program set (Galaxy::setVolumeProgram())
// - each corner gets its view ray in galaxy coordinates: direction
//   (texcoord 0) and origin at the eye (texcoord 1)
// - the rays come from the x, y and w rows of projection*modelview only:
//   with the large far/near ratios of galaxy views the depth row is
//   nearly the w row, and inverting the whole matrix failed (det 0) -
//   nothing was drawn in some oblique views
//   eye:       the point where x, y and w are all 0
//   direction: along both planes x-sx*w=0 and y-sy*w=0
//-------------------------------------------------------------
void StarTree::render_volume()
{
	volume_quad(vol_eye,&vol_ms);
}

//-------------------------------------------------------------
// StarTree::volume_quad() screen quad for a ray march in the coordinates
// of the current modelview matrix (also used by Nebula)
// - texcoord 0: ray direction at each corner, 1: the eye (returned)
// - drawn in horizontal strips, each a draw of its own, sized from the
//   time of the last frame (ms, in/out): a slow ray march (many steps,
//   noise everywhere) in one draw ran past the 2 s Windows allows a GPU
//   job (TDR): the driver was reset, a black screen and a crash
//   (the rays are linear across the screen: the strips give the same rays)
//-------------------------------------------------------------
#define VOL_STRIP_MS 150.0  // GPU time per strip aimed at
#define VOL_FIRST_STRIPS 64 // the first frame (its time not known): small strips to start with
#define VOL_MIN_STRIPS 16   // (a change of the settings can make it slower than the last frame)
#define VOL_MAX_STRIPS 512
bool StarTree::volume_quad(double eye[3], double *ms)
{
	static double shared_ms=0;
	double &last_ms=ms?*ms:shared_ms;
	GLdouble M[16],P[16],C[16];
	glGetDoublev(GL_MODELVIEW_MATRIX,M);
	glGetDoublev(GL_PROJECTION_MATRIX,P);
	for(int c=0;c<4;c++)
		for(int r=0;r<4;r++){
			double t=0;
			for(int n=0;n<4;n++)
				t+=P[n*4+r]*M[c*4+n];
			C[c*4+r]=t;
		}
	// rows (column major storage)
	double row[4][4];
	for(int r=0;r<4;r++)
		for(int c=0;c<4;c++)
			row[r][c]=C[c*4+r];
	// eye: solve rows 0,1,3 (xyz part) * e = -w part; rows scaled to 1
	// (their entries differ by many orders of magnitude), partial pivoting
	double A[3][4];
	int ri[3]={0,1,3};
	for(int i=0;i<3;i++){
		double s=0;
		for(int c=0;c<4;c++)
			s=std::max(s,fabs(row[ri[i]][c]));
		if(s==0)
			return false;
		for(int c=0;c<3;c++)
			A[i][c]=row[ri[i]][c]/s;
		A[i][3]=-row[ri[i]][3]/s;
	}
	for(int k=0;k<3;k++){
		int p=k;
		for(int i=k+1;i<3;i++)
			if(fabs(A[i][k])>fabs(A[p][k]))
				p=i;
		if(A[p][k]==0)
			return false;
		for(int c=0;c<4;c++)
			std::swap(A[k][c],A[p][c]);
		for(int i=0;i<3;i++){
			if(i==k)
				continue;
			double f=A[i][k]/A[k][k];
			for(int c=k;c<4;c++)
				A[i][c]-=f*A[k][c];
		}
	}
	for(int i=0;i<3;i++)
		eye[i]=A[i][3]/A[i][i];

	static const double cx[4]={-1,1,1,-1};
	static const double cy[4]={-1,-1,1,1};

	glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA); // premultiplied
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();
	glColor4d(1,1,1,1);
	double d[4][3];
	for(int i=0;i<4;i++){
		double n1[3],n2[3];
		for(int c=0;c<3;c++){
			n1[c]=row[0][c]-cx[i]*row[3][c];
			n2[c]=row[1][c]-cy[i]*row[3][c];
		}
		d[i][0]=n1[1]*n2[2]-n1[2]*n2[1];
		d[i][1]=n1[2]*n2[0]-n1[0]*n2[2];
		d[i][2]=n1[0]*n2[1]-n1[1]*n2[0];
		// forward: w grows along the ray
		if(row[3][0]*d[i][0]+row[3][1]*d[i][1]+row[3][2]*d[i][2]<0){
			d[i][0]=-d[i][0]; d[i][1]=-d[i][1]; d[i][2]=-d[i][2];
		}
	}
	// strip heights (fraction of the screen) from the time of the strips
	// drawn (glFinish after each: the time of each one, and its own GPU
	// job), growing at most 2x from one to the next (the cost changes
	// from row to row: none above the galaxy, most across its core), and
	// no more than the last frame's time allows
	typedef std::chrono::steady_clock clk;
	clk::time_point t0=clk::now();
	double fmax=last_ms>0?VOL_STRIP_MS/last_ms:1.0/VOL_FIRST_STRIPS;
	fmax=fmax<1.0/VOL_MAX_STRIPS?1.0/VOL_MAX_STRIPS:(fmax>1.0/VOL_MIN_STRIPS?1.0/VOL_MIN_STRIPS:fmax);
	double frac=fmax, y=0, worst=0;
	int nstrips=0;
	while(y<1.0){
		double s[2]={y,y+frac>0.999?1.0:y+frac}; // bottom, top of the strip (0..1)
		clk::time_point ts=clk::now();
		glBegin(GL_QUADS);
		for(int i=0;i<4;i++){
			// corners 0,1 at the bottom, 2,3 at the top: the left (0,3) and
			// right (1,2) edges of the screen at the strip's height
			double f=s[i<2?0:1];
			const double *a=d[i==0||i==3?0:1], *b=d[i==0||i==3?3:2];
			glMultiTexCoord3dARB(GL_TEXTURE0,a[0]+f*(b[0]-a[0]),a[1]+f*(b[1]-a[1]),a[2]+f*(b[2]-a[2]));
			glMultiTexCoord3dARB(GL_TEXTURE1,eye[0],eye[1],eye[2]);
			glVertex3d(cx[i],-1+2*f,0);
		}
		glEnd();
		glFinish();
		double dt=std::chrono::duration<double,std::milli>(clk::now()-ts).count();
		double h=s[1]-s[0];
		worst=dt>worst?dt:worst;
		nstrips++;
		y=s[1];
		// next: the height this one's cost per row gives the aimed time
		double fn=h*VOL_STRIP_MS/(dt>0.5?dt:0.5);
		fn=fn>2*h?2*h:fn;
		fn=fn>fmax?fmax:fn;
		frac=fn<1.0/VOL_MAX_STRIPS?1.0/VOL_MAX_STRIPS:fn;
	}
	last_ms=std::chrono::duration<double,std::milli>(clk::now()-t0).count();
	if(last_ms>1000)
		cout<<"volume: "<<(int)last_ms<<" ms "<<nstrips<<" strips (slowest "<<(int)worst<<" ms)"<<endl;
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();
	glPopAttrib();
	return true;
}

const char *StarTree::typeName()
{
	if(center_radius)
		return "Spiral";
	else
		return "Elyptical";
}

//-------------------------------------------------------------
// StarTree::scale() 	set znear, zfar
//-------------------------------------------------------------
int  StarTree::scale(double &zn, double &zf)
{
	make_current();
	rnoise=noise_amplitude;
	pnoise=rnoise*noise_vertical;

	return DensityTree::scale(zn,zf);
}

//-------------------------------------------------------------
// StarTree::scale() set znear zfar etc
//-------------------------------------------------------------
void StarTree::scale()
{
	DensityTree::scale();

	// DensityTree::scale() tests the eye against the noise-free shape, which
	// outside the core is a disk only ~a2 (a few tens of ly) thick. The star
	// cells are built with noise that thickens and warps the disk (see
	// init_node()), so systems in the arms tested as OUTSIDE (no fg stars,
	// outside-view point sizes). Test against the local noisy shape instead.
	if(object){
		Point p=TheScene->vpoint/size;
		int pass=sky_pass(object,1); // shape noise is a density (zpass) value
		double rn=shape_noise(p);
		sky_pass(object,pass);
		rnoise=rn;
		pnoise=noise_vertical*rn;
		Point tp=p*size;
		sdist=test_surface(tp);
		rnoise=pnoise=0;
		vtype=sdist>=0?INSIDE:OUTSIDE;
	}
	lastn=0;
}

//-------------------------------------------------------------
// StarTree::draw_selpt() draw selected star
//-------------------------------------------------------------
void StarTree::draw_selpt()
{
	// called from Galaxy::render_object() inside the galaxy matrix (selpt
	// is tree-local) with the night sky program (galaxy.frag) set
	glPushAttrib(GL_CURRENT_BIT|GL_POINT_BIT|GL_ENABLE_BIT|GL_DEPTH_BUFFER_BIT);
	glDisable(GL_DEPTH_TEST);
	// the round dot needs gl_PointCoord: point sprite state
	glEnable(GL_POINT_SPRITE);
	glTexEnvf(GL_POINT_SPRITE,GL_COORD_REPLACE,GL_TRUE);
	glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
	double pts=16;
	// index <0: round dot drawn by galaxy.frag itself (no sprite texture)
	if(Render.draw_shaded())
		glVertexAttrib4d(GLSLMgr::TexCoordsID, -1, 0, pts, 0.5);
  	glPointSize(pts);
	glColor4d(1,1,0,1);
	glBegin(GL_POINTS);
	glVertex3dv((double*)(&selpt));
	glEnd();
	glPopAttrib();
}

//-------------------------------------------------------------
// StarTree::vol_view() volumetric outside view
//-------------------------------------------------------------
bool StarTree::vol_view()
{
	return !sky_active;
}

//-------------------------------------------------------------
// StarTree::draw_vol_selpt() selected star of the volumetric outside view
// - called with the galaxy_stars program set (Galaxy::render_object()):
//   texcoord 0 w=2 marks it (a large yellow round star, galaxy_stars.vert)
//-------------------------------------------------------------
void StarTree::draw_vol_selpt()
{
	glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_POINT_BIT);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE,GL_ONE);
	glEnable(GL_POINT_SPRITE);
	glTexEnvf(GL_POINT_SPRITE,GL_COORD_REPLACE,GL_TRUE);
	glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
	glBegin(GL_POINTS);
	glMultiTexCoord4fARB(GL_TEXTURE0,8.0f,0.5f,1.0f,2.0f);
	glVertex3dv((double*)(&selpt));
	glEnd();
	glPopAttrib();
}

//-------------------------------------------------------------
// StarTree::select()	select nodes
//-------------------------------------------------------------
void StarTree::select()
{
	glPushAttrib(GL_CURRENT_BIT);
	make_current();
	scale();
	glDisable(GL_LIGHTING);
	glDisable(GL_CULL_FACE);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_VERTEX_PROGRAM_POINT_SIZE);
	glDisable(GL_POINT_SPRITE);

	glDisable(GL_FOG);
	glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
	glDisable(GL_POINT_SMOOTH);
  	//glPointSize(1.0f*fgscale);
	eyept=TheScene->vpoint;
	if(sky_active && sky_list){
		// night sky: pick the visible catalog stars (see point())
		for(int i=0;i<sky_nstars;i++){
			if(sky_list[i].dm<sky_pick_min)
				continue;
			int id=Raster.set_id();
			Raster.set_data((MapNode*)(sky_list+i));
			glLoadName(id);
			glBegin(GL_POINTS);
			glVertex3dv((double*)(&sky_list[i].p));
			glEnd();
		}
	}
	else{
		// volumetric outside view: only the bright stars of the catalog
		// can be picked (see point())
		for(int i=0;i<vstars_npick;i++){
			int id=Raster.set_id();
			Raster.set_data((MapNode*)(vstars_pick+i));
			glLoadName(id);
			glBegin(GL_POINTS);
			glVertex3dv((double*)(vstars_pick+i));
			glEnd();
		}
	}
    glEnable(GL_DEPTH_TEST);
	glPointSize(1.0f);
	glPopAttrib();
}

//************************************************************
// StarTree night sky (views from inside the star disk)
//************************************************************
// The sky seen from inside the disk is built from the galaxy density
// around the eye rather than from the octree cells (which are adapted
// to the view direction, so stars would change as the camera turns):
// - march_sky() samples density, color and dust along rays from the eye
//   (SKY_W x SKY_H directions, SKY_NS log spaced distances). It calls the
//   noise functions so it is only redone when the eye moves or the
//   galaxy changes
// - compose_sky() turns the samples into
//   - a milky way texture: unresolved starlight with dust extinction,
//     tone mapped like a photo (1-exp(-exposure*light))
//   - a star catalog: stars per sample volume from the density, with
//     apparent magnitudes drawn from a power law (N(<m) ~ 10^(0.5m))
//     so a few stars are very bright and most are near the limit.
//     Raising the exposure adds fainter (mostly more distant) stars
//     and keeps the existing ones (same random sequence)
//   it's cheap and is redone when the sky settings change
// Directions are in tree-local coords (y = disk normal). Texture rows
// map v (-1..1) to latitude 90deg*sinh(SKY_LA*v)/sinh(SKY_LA): ~10x more
// rows near the disk plane than near the poles (milkyway.frag inverts it)
#define SKY_W   512
#define SKY_H   160
#define SKY_NS  48
#define SKY_NV  3          // floats per sample: density, packed r,g,b,dust, milky way light
#define SKY_LA  3.0
#define SKY_MAXSTARS 1000000 // catalog stars at most (long exposures: the faintest dropped)
#define SKY_MAXPICK  20000
#define SKY_NAKED 1000.0   // visible stars (whole sky, exposure 0) per Sky tab Density (6: ~6000, the naked eye from Earth; 20: a dark sky photo)
#define SKY_DNAKED 1000.0  // ly: Near distance for which Density sets the count (90% of the naked eye stars within it)
#define SKY_U90 0.869      // 90% of the visible stars within this x the cut off distance (shape below)
#define SKY_DUST_LAYER 0.02  // dust layer half thickness (fraction of size)
#define SKY_DUST_SCALE 1000.0 // ly: dust.expr coordinate unit
#define SKY_TAU 0.006      // dust optical depth per ly at density 1 (Render "Dust" 1)
#define SKY_DMIN (0.25*LY) // first sample distance
#define SKY_D5  5.0        // ly: reference distance for the visible fraction of the stars
#define SKY_TEXUNIT 13     // texture units 13-16 (galaxy.frag skytex, skyvol, skydust, skyspread)
#define SKY_DETAIL 0.3      // GPU: density detail below the ray spacing
#define SKY_DUST_DETAIL 0.1 // GPU: dust filament detail
#define SKY_GAMMA 0.5       // milky way stretch
#define SKY_FOOT 1.5        // noise footprint (ray spacings) for anti-aliasing
#define SKY_MAXLIST 1300000 // catalog + star clouds
#define SKY_CLOUDS 25000   // star cloud stars along the band (Render "Far" density 1)
#define SKY_MSCALE 0.05   // galaxy model emission -> star density
#define SKY_RIM   1.1      // night sky inside this radius (x disk radius) in the plane
#define SKY_ABOVE 0.25     // and this far above/below it (x galaxy radius)
#define SKY_BALL  0.8      // ellipticals, clusters, irregulars: radius (x galaxy radius)
#define SKY_MARGIN 0.05    // night sky up to this far (fraction of size) outside the disk
static const double sky_alpha=0.5; // N(brighter than m) ~ 10^(sky_alpha*m)

// dust lanes: ridged (filament) noise, octaves limited to the sample
// footprint (lod: highest order). Returns 0..~2
static double sky_dust_noise(Point &pf, double lod)
{
	double sum=0, wsum=0, a=1;
	for(int o=4;o<12;o++,a*=0.6){
		double w=a*clamp(lod-o+1,0,1); // fade the last order in
		if(w<=0)
			break;
		double f=pow(2.0,o);
		double nv[4]={pf.x*f+11.3,pf.y*f+7.1,pf.z*f+3.7,0};
		double r=1-fabs(Noise::Noise3D(nv)*2);
		r=r<0?0:r;
		sum+=w*r*r*r*r;
		wsum+=a;
	}
	if(wsum<=0)
		return 0;
	sum/=wsum;
	return clamp((sum-0.3)*5,0,2); // sparse filaments
}
static double sky_lat(double v) { return 0.5*PI*sinh(SKY_LA*v)/sinh(SKY_LA);}
static double sky_v(double lat) { return asinh(lat/(0.5*PI)*sinh(SKY_LA))/SKY_LA;}
// sample storage: density + color and dust packed in 4 bytes
// v: density, r, g, b, dust, milky way light
static inline void sky_unpack(const float *s, float v[6])
{
	const unsigned char *b=(const unsigned char*)(s+1);
	v[0]=s[0];
	v[5]=s[2];
	v[1]=b[0]/255.0f; v[2]=b[1]/255.0f; v[3]=b[2]/255.0f; v[4]=b[3]/32.0f;
}
static inline void sky_pack(float *s, const float v[6])
{
	unsigned char *b=(unsigned char*)(s+1);
	s[0]=v[0];
	s[2]=v[5];
	for(int i=0;i<3;i++)
		b[i]=(unsigned char)clamp(v[i+1]*255+0.5,0,255);
	b[3]=(unsigned char)clamp(v[4]*32+0.5,0,255); // (0..8: the lanes of the galaxy model)
}
static inline unsigned int sky_hash(unsigned int a, unsigned int b)
{
	unsigned int h=a*0x9E3779B1u^(b+0x7F4A7C15u+(a<<6)+(a>>2));
	h^=h>>16; h*=0x85EBCA6Bu; h^=h>>13; h*=0xC2B2AE35u; h^=h>>16;
	return h?h:1;
}
static inline double sky_rand(unsigned int &h)
{
	h^=h<<13; h^=h>>17; h^=h<<5;
	return ((h&0xffffff)+0.5)/16777216.0; // 0..1 exclusive
}
//-------------------------------------------------------------
// StarTree::make_vol_stars() star catalog of the volumetric outside view
// - positions sampled from the smooth profiles of the model (disk, bulge,
//   ellipsoid, cluster), normalized coordinates; galaxy_stars.vert decides
//   how bright and what color each one is (arms, dust) from the model
// - kept in a display list, made again when the model changes
//-------------------------------------------------------------
void StarTree::make_vol_stars(const GalaxyModel &g, double R)
{
	int t=g.type;
	double key[12]={(double)t,g.disk_scale,g.disk_height,g.bulge_radius,g.bulge_flat,
		g.disk_outer,g.seed,R,bg_density,sky_stars,fgfar,0};
	bool same=vstars_list!=0;
	for(int i=0;i<12;i++)
		if(key[i]!=vstars_key[i])
			same=false;
	if(same)
		return;
	for(int i=0;i<12;i++)
		vstars_key[i]=key[i];
	if(!vstars_list)
		vstars_list=glGenLists(1);

	unsigned int h1=sky_hash((unsigned int)(g.seed*1000)+17,(unsigned int)t+3);
	double dens=clamp(bg_density,0,5);
	// two kinds of point stars, as in the night sky:
	// - dim: Render tab Stars Far (number), Star Size Far
	// - bright: Sky tab Stars Density and Render tab Stars Near (number),
	//   Star Size Near
	int bd=0,bb=0; // disk, bulge stars at density 1
	switch(t){
	case GV_GLOBULAR:   bb=60000; break;
	case GV_ELLIPTICAL: bb=25000; break;
	case GV_IRREGULAR:  bd=25000; break;
	case GV_LENTICULAR: bd=15000; bb=8000; break;
	default:            bd=40000; bb=3000; break;
	}
	// (Near was a factor here too, sqrt(Near/25 ly): it is the night sky's
	// star distance now; the factor of the usual 500 ly)
	double kb=0.012*clamp(sky_stars,0,20)/4*sqrt(20.0);
	int ndisk=(int)(bd*dens), nbulge=(int)(bb*dens);
	int nbdisk=(int)(bd*kb), nbbulge=(int)(bb*kb);
	double Rd=g.disk_scale, hz=g.disk_height, rout=g.disk_outer;
	double Rb=std::max(g.bulge_radius,1e-3), q=g.bulge_flat;
	if(t==GV_IRREGULAR)
		hz*=1; // (thickness already scaled in volume_model)
	delete [] vstars_pick;
	vstars_pick=new Point[nbdisk+nbbulge+1];
	vstars_npick=0;
	glNewList(vstars_list,GL_COMPILE);
	glBegin(GL_POINTS);
	vstars_n=0;
	// disk: exponential in radius (surface density r*exp(-r/Rd)), sech^2
	// vertically
	// (the bright stars have their own random sequence: they stay where
	// they are when the number of dim stars changes)
	unsigned int h2=sky_hash((unsigned int)(g.seed*1000)+29,(unsigned int)t+7);
	for(int i=0;i<ndisk+nbdisk;i++){
		bool bright=i>=ndisk;
		unsigned int &h=bright?h2:h1;
		double r=-Rd*log(sky_rand(h)*sky_rand(h));
		if(r>1.05*rout)
			continue;
		double a=TWOPI*sky_rand(h);
		double y=hz*atanh(clamp(2*sky_rand(h)-1,-0.999,0.999));
		double lum=bright?std::min(1.5*pow(sky_rand(h),-0.6),8.0):std::min(0.15*pow(sky_rand(h),-1.1),1.2);
		glMultiTexCoord4fARB(GL_TEXTURE0,(float)lum,(float)sky_rand(h),0.0f,bright?1.0f:0.0f);
		glVertex3d(r*cos(a)*R,y*R,r*sin(a)*R);
		if(bright)
			vstars_pick[vstars_npick++]=Point(r*cos(a)*R,y*R,r*sin(a)*R);
		vstars_n++;
	}
	// bulge, ellipsoid, cluster
	for(int i=0;i<nbulge+nbbulge;i++){
		bool bright=i>=nbulge;
		unsigned int &h=bright?h2:h1;
		double r;
		if(t==GV_GLOBULAR){ // Plummer: dense core, wide halo
			double u=sky_rand(h);
			r=Rb/sqrt(pow(u,-2.0/3.0)-1);
		}
		else if(t==GV_ELLIPTICAL)
			r=-0.6*Rb*log(sky_rand(h)*sky_rand(h)*sky_rand(h));
		else
			r=-0.5*Rb*log(sky_rand(h)*sky_rand(h));
		if(r>1.0)
			continue;
		double z=2*sky_rand(h)-1, a=TWOPI*sky_rand(h), s=sqrt(1-z*z);
		double lum=bright?std::min(1.5*pow(sky_rand(h),-0.6),8.0):std::min(0.15*pow(sky_rand(h),-1.1),1.2);
		glMultiTexCoord4fARB(GL_TEXTURE0,(float)lum,(float)sky_rand(h),1.0f,bright?1.0f:0.0f);
		glVertex3d(r*s*cos(a)*R,r*z*q*R,r*s*sin(a)*R);
		if(bright)
			vstars_pick[vstars_npick++]=Point(r*s*cos(a)*R,r*z*q*R,r*s*sin(a)*R);
		vstars_n++;
	}
	glEnd();
	glEndList();
}

//-------------------------------------------------------------
// StarTree::set_vol_stars_vars() galaxy_stars.vert uniforms
// - eye (normalized) of the last render_volume(); Render tab Far size:
//   star size
//-------------------------------------------------------------
void StarTree::set_vol_stars_vars(GLSLVarMgr &vars)
{
	double R=rmax>0?rmax:0.5*outer_radius*size;
	vars.newFloatVec("gv_eye",(float)(vol_eye[0]/R),(float)(vol_eye[1]/R),(float)(vol_eye[2]/R));
	// brightness, size of the dim stars (Far), of the bright stars (Near),
	// size variability
	vars.newFloatVec("gv_stars",(float)(0.6*vstars_fade),(float)bgpt1,(float)fgpt1,(float)fg_random);
	vars.newFloatVar("gv_scol",(float)color_mix); // star colors as in the night sky
}

//-------------------------------------------------------------
// StarTree::render_vol_stars() draw the star catalog (additive points)
// - called with the galaxy_stars program set (Galaxy::setVolumeProgram())
//-------------------------------------------------------------
void StarTree::render_vol_stars()
{
	GalaxyModel g;
	volume_model(g);
	double R=rmax>0?rmax:0.5*outer_radius*size;
	make_vol_stars(g,R);
	glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_POINT_BIT);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE,GL_ONE);
	glEnable(GL_POINT_SPRITE);
	glTexEnvf(GL_POINT_SPRITE,GL_COORD_REPLACE,GL_TRUE);
	glEnable(GL_VERTEX_PROGRAM_POINT_SIZE);
	glCallList(vstars_list);
	glPopAttrib();
}

// night sky log (tuning): %TEMP%/vtx-nightsky.log (the app may have no console)
#include <cstdarg>
static void sky_log(const char *fmt,...)
{
	const char *tmp=getenv("TEMP");
	std::string path=std::string(tmp?tmp:".")+"/vtx-nightsky.log";
	FILE *fp=fopen(path.c_str(),"a");
	if(!fp)
		return;
	va_list ap;
	va_start(ap,fmt);
	vfprintf(fp,fmt,ap);
	va_end(ap);
	fclose(fp);
}

//-------------------------------------------------------------
// StarTree::update_sky() update the night sky (inside view)
// - returns false if the eye is outside the region of the night sky
//-------------------------------------------------------------
bool StarTree::update_sky()
{
	// night sky from inside the disk or close above/below it
	// - with hysteresis: no flicker between the night sky and the outside
	//   view at the boundary
	bool was=sky_active;
	sky_active=false;
	if(!object)
		return false;
	double moved=TheScene->vpoint.distance(sky_eye);
	bool keep=was && sky_samples && moved<=2*LY;
	// - volumetric model, disk galaxies: the night sky only from inside
	//   the star layer of the disk (a few scale heights). Above, below and
	//   beyond the rim the volumetric view is used right up to it: it is
	//   the same picture as from farther out, so the approach is seamless
	// where the night sky starts: a flat ellipsoid around the disk of the
	// model (a sphere for ellipticals, clusters and irregulars). Wide
	// enough for systems well off the plane, and for the margin outside
	// the disk where the view is exposed like the outside view
	{
		GalaxyModel g;
		volume_model(g);
		double R=rmax>0?rmax:0.5*outer_radius*size;
		Point e=TheScene->vpoint;
		double r=sqrt(e.x*e.x+e.z*e.z)/R, y=fabs(e.y)/R;
		// (a tiny margin: the view only moves in steps, and with small steps
		// (, key) 3% (was 15%) took many steps back out)
		double k=was?1.002:1.0;
		bool disk=g.type!=GV_ELLIPTICAL && g.type!=GV_GLOBULAR && g.type!=GV_IRREGULAR;
		double a=disk?SKY_RIM*g.disk_outer:SKY_BALL, b=disk?SKY_ABOVE:SKY_BALL;
		a*=k; b*=k;
		if(!keep && r*r/(a*a)+y*y/(b*b)>1)
			return false;
	}
	bool changed=false;
	if(sky_dirty || !sky_samples || moved>2*LY){
		double tm=clock();
		sky_log("march: dirty %d samples %d moved %g ly, eye %g %g %g ly\n",(int)sky_dirty,(int)(sky_samples!=0),
			sky_samples?moved/LY:-1.0,TheScene->vpoint.x/LY,TheScene->vpoint.y/LY,TheScene->vpoint.z/LY);
		march_sky();
		sky_log("march: %g s\n",(clock()-tm)/CLOCKS_PER_SEC);
		changed=true;
	}
	if(!sky_model) // the model couldn't be sampled: the outside view
		return false;
	// sky tab and the render tab controls used by the night sky
	double p[SKY_NPARAMS]={sky_exposure,sky_stars,sky_band,fgpt1,bgpt1,fgfar,
		bg_density,bg_random,nova_density,nova_size,color_mix,fg_random,
		(double)(TheScene->viewobj==object)}; // (Bright: see compose_sky())
	for(int i=0;i<SKY_NPARAMS;i++){
		if(p[i]!=sky_params[i])
			changed=true;
		sky_params[i]=p[i];
	}
	if(changed)
		compose_sky();
	sky_active=true;
	return true;
}

//-------------------------------------------------------------
// StarTree::sample_model() samples of the galaxy model around the eye
// - the night sky (march_sky()) is built from the same model as the
//   volumetric outside view: the model lives in a shader (galaxy_model.h),
//   so it is sampled on the GPU (galaxy_sample.frag), one pass per distance
//   step into a float texture, and read back
// - returns emission r,g,b and dust (for a cloud amount of 1) for every
//   distance step and ray ([(k*rays+ray)*4]; caller deletes), 0 on failure
//-------------------------------------------------------------
float *StarTree::sample_model(double q, double R, float **extra)
{
	Galaxy *g=(Galaxy*)object;
	int W=SKY_W,H=SKY_H,nray=W*H;
	GLint fbo0=0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&fbo0);
	GLhandleARB prog0=glGetHandleARB(GL_PROGRAM_OBJECT_ARB);
	glPushAttrib(GL_ALL_ATTRIB_BITS);
	float *buf=0;
	*extra=0;
	// two targets: emission and dust; the web and Dust Spread (the dust the
	// dust expression's value adds: galaxy_sample.frag gl_FragData[1])
	GLuint tex[2]={0,0},fbo=0;
	glActiveTextureARB(GL_TEXTURE0);
	glGenTextures(2,tex);
	for(int i=0;i<2;i++){
		glBindTexture(GL_TEXTURE_2D,tex[i]);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
		glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F_ARB,W,H,0,GL_RGBA,GL_FLOAT,0);
	}
	glBindTexture(GL_TEXTURE_2D,0);
	glGenFramebuffersEXT(1,&fbo);
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,fbo);
	glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT0_EXT,GL_TEXTURE_2D,tex[0],0);
	glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT,GL_COLOR_ATTACHMENT1_EXT,GL_TEXTURE_2D,tex[1],0);
	bool ok=glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT)==GL_FRAMEBUFFER_COMPLETE_EXT;
	if(ok && g->setSampleProgram()){
		GLhandleARB prog=GLSLMgr::programHandle();
		// noise footprints (nurseries, arm shape, haze, dust patches): the
		// ray spacing, not the screen pixel (set_volume_vars()): a ray of
		// the 512 x 160 grid is ~15 screen pixels, and noise finer than that
		// came out as one knot or none per ray, blocks when interpolated
		{
			GLint loc=glGetUniformLocationARB(prog,"gv_dust2");
			if(loc>=0){
				float v[4];
				glGetUniformfvARB(prog,loc,v);
				glUniform4fARB(loc,v[0],(float)(SKY_FOOT*2*PI/W),v[2],v[3]);
			}
		}
		GLenum bufs[2]={GL_COLOR_ATTACHMENT0_EXT,GL_COLOR_ATTACHMENT1_EXT};
		glDrawBuffers(2,bufs);
		glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
		glViewport(0,0,W,H);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_ALPHA_TEST);
		glDisable(GL_SCISSOR_TEST);
		glDepthMask(GL_FALSE);
		glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
		glClampColorARB(GL_CLAMP_FRAGMENT_COLOR_ARB,GL_FALSE);
		glClampColorARB(GL_CLAMP_READ_COLOR_ARB,GL_FALSE);
		float lat[SKY_H];
		for(int j=0;j<H;j++)
			lat[j]=(float)sky_lat(-1+(j+0.5)*2.0/H);
		glUniform3fARB(glGetUniformLocationARB(prog,"gs_eye"),
			(float)(sky_eye.x/R),(float)(sky_eye.y/R),(float)(sky_eye.z/R));
		glUniform2fARB(glGetUniformLocationARB(prog,"gs_size"),(float)W,(float)H);
		glUniform1fvARB(glGetUniformLocationARB(prog,"gs_lat[0]"),H,lat);
		GLint dloc=glGetUniformLocationARB(prog,"gs_d");
		buf=new float[(size_t)nray*SKY_NS*4];
		float *buf2=new float[(size_t)nray*SKY_NS*4];
		double d=SKY_DMIN;
		for(int k=0;k<SKY_NS;k++,d*=q){
			glUniform2fARB(dloc,(float)(d/R),(float)q);
			glBegin(GL_QUADS);
			glVertex2f(-1,-1); glVertex2f(1,-1); glVertex2f(1,1); glVertex2f(-1,1);
			glEnd();
			glReadBuffer(GL_COLOR_ATTACHMENT0_EXT);
			glReadPixels(0,0,W,H,GL_RGBA,GL_FLOAT,buf+(size_t)k*nray*4);
			glReadBuffer(GL_COLOR_ATTACHMENT1_EXT);
			glReadPixels(0,0,W,H,GL_RGBA,GL_FLOAT,buf2+(size_t)k*nray*4);
		}
		*extra=buf2;
	}
	else
		cout<<"night sky: can't sample the galaxy model (no night sky)"<<endl;
	glBindFramebufferEXT(GL_FRAMEBUFFER_EXT,fbo0);
	glDeleteFramebuffersEXT(1,&fbo);
	glDeleteTextures(2,tex);
	glPopAttrib();
	glUseProgramObjectARB(prog0);
	return buf;
}

//-------------------------------------------------------------
// StarTree::march_sky() sample the galaxy along rays from the eye
//-------------------------------------------------------------
void StarTree::march_sky()
{
	double t0=clock();
	make_current();
	sky_eye=TheScene->vpoint;
	if(!sky_samples){
		sky_samples=new float[SKY_W*SKY_H*SKY_NS*SKY_NV];
		sky_nsteps=new short[SKY_W*SKY_H];
		sky_env=new float[SKY_W*SKY_H*SKY_NS];
	}
	if(!sky_spr)
		sky_spr=new float[SKY_W*SKY_H*SKY_NS*4];
	for(int i=0;i<SKY_W*SKY_H*SKY_NS*4;i++)
		sky_spr[i]=0;
	double q=pow(1.2*size/SKY_DMIN,1.0/SKY_NS);
	double rsave=rnoise, psave=pnoise;
	int psave2=sky_pass(object,1);
	double dsave=Density, Rsave=Radius;
	double tsave=Theta, psave3=Phi;
	int evals=0;
	double dust_sum=0, dust_n=0, dust_pos=0;
#ifdef DEBUG_GALAXY
	cout<<"night sky: sampling galaxy around the eye ..."<<endl;
#endif
	int nray=SKY_W*SKY_H;
	Point *dirs=new Point[nray];
	float *draw=new float[nray*SKY_NS]; // raw dust expression values
	for(int i=0;i<nray*SKY_NS;i++)
		draw[i]=0;
	for(int j=0;j<SKY_H;j++){
		double lat=sky_lat(-1+(j+0.5)*2.0/SKY_H);
		for(int i=0;i<SKY_W;i++){
			double lon=-PI+(i+0.5)*2*PI/SKY_W;
			int ray=j*SKY_W+i;
			dirs[ray]=Point(cos(lat)*cos(lon),sin(lat),cos(lat)*sin(lon));
			// samples until the ray leaves the galaxy bounds
			double d=SKY_DMIN;
			int k;
			for(k=0;k<SKY_NS;k++,d*=q)
				if(((sky_eye+dirs[ray]*(d*sqrt(q)))/size).length()>0.6)
					break;
			sky_nsteps[ray]=k;
		}
	}
	// structure from the galaxy model of the volumetric outside view, so
	// the inside and outside views show the same galaxy: stars and light
	// from its emission, the dust layer from its dust lanes
	float *msamp=0;
	double mscale=1;
	double esum=0,dsum2=0;
	double mR=rmax>0?rmax:0.5*outer_radius*size;
	float *msamp2=0; // the web and Dust Spread (see sky_spr)
	msamp=sample_model(q,mR,&msamp2);
	// model emission -> the density the star counts are made from
	mscale=SKY_MSCALE;
	sky_model=msamp!=0;
	if(!msamp){ // (reported by sample_model(): no night sky, see update_sky())
		delete [] msamp2;
		delete [] dirs;
		delete [] draw;
		sky_pass(object,psave2);
		rnoise=rsave; pnoise=psave;
		Density=dsave; Radius=Rsave;
		Theta=tsave; Phi=psave3;
		sky_dirty=false;
		return;
	}
	sky_mscale=mscale;
	sky_mR=mR;
	double mdust=mR/LY*SKY_TAU*std::max(bg_random,1e-6); // model dust -> night sky dust
	// the web and Dust Spread: amplitudes in units of the envelope (as
	// ms[3]/mdust), the wide profile as is; every ray (the model samples
	// are at full resolution)
	if(msamp2){
		for(int k=0;k<SKY_NS;k++)
			for(int ray=0;ray<nray;ray++){
				if(k>=sky_nsteps[ray])
					continue;
				const float *e=msamp2+((size_t)k*nray+ray)*4;
				float *s=sky_spr+((size_t)ray*SKY_NS+k)*4;
				s[0]=(float)clamp(e[0]/mdust,0,7.9);
				s[1]=(float)clamp(e[1]/mdust,0,7.9);
				s[2]=e[2];
				s[3]=e[3]; // (x sky_litc)
			}
		delete [] msamp2;
	}
	// thick disk: a layer of old stars several times the thickness of the
	// model's thin disk, for the stars in the sky of systems well off the
	// plane. Stars only: as light it would be a glow over the whole sky
	GalaxyModel gmod;
	volume_model(gmod);
	// Dust Lit (galaxy.frag): the model's light per unit of its dust, in
	// night sky units (light x mscale, dust x mdust)
	sky_litc[0]=(float)(gmod.cbulge.red()*mdust*mscale);
	sky_litc[1]=(float)(gmod.cbulge.green()*0.75*mdust*mscale);
	sky_litc[2]=(float)(gmod.cbulge.blue()*0.5*mdust*mscale);
	bool thick=gmod.type!=GV_ELLIPTICAL && gmod.type!=GV_GLOBULAR && gmod.type!=GV_IRREGULAR;
	double tk_h=6*gmod.disk_height, tk_a=0.6*gmod.disk_bright/(2*tk_h);
	// near samples don't need the full angular resolution (the galaxy
	// structure there spans many degrees): they are evaluated on a grid
	// that is 8,4 or 2 times coarser for distances below 0.5,1.5 or 5% of
	// the size and interpolated for the other rays
	double dc[3]={0.005*size,0.015*size,0.05*size};
	double d=SKY_DMIN;
	double dlod[SKY_NS]; // dust expression LOD per distance step
	for(int k=0;k<SKY_NS;k++,d*=q){
		int f=d<dc[0]?8:(d<dc[1]?4:(d<dc[2]?2:1));
		double dm=d*sqrt(q);
		// anti-aliasing for the dust and light noise: drop orders finer
		// than the sample footprint (~ the ray spacing at this distance)
		double foot=dm*SKY_FOOT*f*2*PI/SKY_W/size; // fraction of size
		double lod=log(0.5/foot)/log(2.0);
		dlod[k]=lod-log(size/(SKY_DUST_SCALE*LY))/log(2.0);
		TNnoise::lod_order=lod;
		for(int j=0;j<SKY_H;j+=f){
			for(int i=0;i<SKY_W;i+=f){
				int ray=j*SKY_W+i;
				float *sp=sky_samples+(ray*SKY_NS+k)*SKY_NV;
				float v[6]={0,0,0,0,0,0};
				sky_pack(sp,v);
				if(k>=sky_nsteps[ray])
					continue;
				Point p=sky_eye+dirs[ray]*dm;
				Point pf=p/size;
				const float *ms=msamp+((size_t)k*nray+ray)*4;
				// (the brightest channel: light x color is then the model's emission)
				double dns=std::max(ms[0],std::max(ms[1],ms[2]))*mscale;
				evals++;
				// dust layer: the dust lanes of the model; the dust expression
				// gives the shape of the clouds in them
				Galaxy *g=(Galaxy*)object;
				{
					double env=clamp(ms[3]/mdust,0,7.9);
					const float *sp2=sky_spr+((size_t)ray*SKY_NS+k)*4;
					if(env>1e-3 || sp2[0]>1e-3 || sp2[1]>1e-3){ // (the web and spread reach into the gaps)
						// evaluated in the color pass, like the other sky expressions
						// dust coordinates: units of SKY_DUST_SCALE ly (order 0
						// gives clouds of about that size)
						int pm=sky_pass(object,2);
						double ds2=size/(SKY_DUST_SCALE*LY);
						Point pd=pf*ds2;
						TNnoise::lod_set=true;
						TNnoise::lod_order=lod-log(ds2)/log(2.0);
						draw[ray*SKY_NS+k]=(float)(g->dust_expr?g->skyNoise(g->dust_expr,pd)
						                                       :sky_dust_noise(pd,TNnoise::lod_order));
						TNnoise::lod_order=lod;
						TNnoise::lod_set=false;
						sky_pass(object,pm);
						v[4]=(float)env; // envelope (shape applied after the march)
						sky_pack(sp,v);
					}
				}
				if(dns<=0)
					continue;
				v[0]=(float)dns;
				if(thick){
					double tr=sqrt(p.x*p.x+p.z*p.z)/mR, ty=p.y/(mR*tk_h);
					double ch=cosh(std::min(fabs(ty),30.0));
					v[0]+=(float)(mscale*tk_a*exp(-tr/gmod.disk_scale)/(ch*ch));
				}
				// color of the model's light; DENSITY, RADIUS for the light
				// expression below
				sky_pass(object,2);
				Density=Td.density=dns;
				Td.p=pf;
				Radius=p.distance(origin)/size;
				{
					double mx=std::max(ms[0],std::max(ms[1],ms[2]));
					v[1]=(float)(mx>0?ms[0]/mx:1);
					v[2]=(float)(mx>0?ms[1]/mx:1);
					v[3]=(float)(mx>0?ms[2]/mx:1);
				}
				// milky way expression, anti-aliased like the color
				TNnoise::lod_set=true;
				// milky way light (stars use the density)
				// - milkyway.expr: clumps, light=density x (1+expr); old form
				//   (with DENSITY): the light itself
				if(!g->milkyway_expr)
					v[5]=v[0];
				else{
					double e=g->skyNoise(g->milkyway_expr,pf);
					v[5]=(float)clamp(g->milkyway_density?e:dns*clamp(1+0.4*(1+mw_ampl*e),0,3),0,1e3); // (as haze_light() in galaxy_model.h: the same clouds inside and out; strong web settings dim the band but never remove it)
				}
				TNnoise::lod_set=false;
				esum+=v[5]*dm; // (the expression's own scale: see compose_sky())
				dsum2+=dns*dm;
				sky_pack(sp,v);
			}
		}
		if(f==1)
			continue;
		// bilinear interpolation between grid rays (wraps in longitude)
		int jlast=((SKY_H-1)/f)*f;
		for(int j=0;j<SKY_H;j++){
			int j0=j-j%f, j1=j0+f>jlast?j0:j0+f;
			double fy=j1==j0?0:(double)(j-j0)/f;
			for(int i=0;i<SKY_W;i++){
				if(i%f==0 && j%f==0)
					continue;
				int ray=j*SKY_W+i;
				float *sp=sky_samples+(ray*SKY_NS+k)*SKY_NV;
				float v[6]={0,0,0,0,0,0};
				if(k>=sky_nsteps[ray]){
					sky_pack(sp,v);
					continue;
				}
				int i0=i-i%f, i1=(i0+f)%SKY_W;
				double fx=(double)(i-i0)/f;
				float a[6],b[6],c[6],e[6];
				sky_unpack(sky_samples+((j0*SKY_W+i0)*SKY_NS+k)*SKY_NV,a);
				sky_unpack(sky_samples+((j0*SKY_W+i1)*SKY_NS+k)*SKY_NV,b);
				sky_unpack(sky_samples+((j1*SKY_W+i0)*SKY_NS+k)*SKY_NV,c);
				sky_unpack(sky_samples+((j1*SKY_W+i1)*SKY_NS+k)*SKY_NV,e);
				for(int n=0;n<6;n++)
					v[n]=(float)((1-fy)*((1-fx)*a[n]+fx*b[n])+fy*((1-fx)*c[n]+fx*e[n]));
				draw[ray*SKY_NS+k]=(float)(
					(1-fy)*((1-fx)*draw[(j0*SKY_W+i0)*SKY_NS+k]+fx*draw[(j0*SKY_W+i1)*SKY_NS+k])
					+fy*((1-fx)*draw[(j1*SKY_W+i0)*SKY_NS+k]+fx*draw[(j1*SKY_W+i1)*SKY_NS+k]));
				// colors were weighted by density: keep them unweighted
				if(v[0]>0){
					double w=(1-fy)*((1-fx)*a[0]+fx*b[0])+fy*((1-fx)*c[0]+fx*e[0]);
					double cr=(1-fy)*((1-fx)*a[0]*a[1]+fx*b[0]*b[1])+fy*((1-fx)*c[0]*c[1]+fx*e[0]*e[1]);
					double cg=(1-fy)*((1-fx)*a[0]*a[2]+fx*b[0]*b[2])+fy*((1-fx)*c[0]*c[2]+fx*e[0]*e[2]);
					double cb=(1-fy)*((1-fx)*a[0]*a[3]+fx*b[0]*b[3])+fy*((1-fx)*c[0]*c[3]+fx*e[0]*e[3]);
					v[1]=(float)(cr/w); v[2]=(float)(cg/w); v[3]=(float)(cb/w);
				}
				sky_pack(sp,v);
			}
		}
	}
	delete [] dirs;
	delete [] msamp;
	// the light expression (milkyway.expr) has a scale of its own (offsets,
	// amplitudes): light = density x this on average
	sky_mscale=mscale*(dsum2>0 && esum>0?esum/dsum2:1);
	sky_log("march: light scale esum %g dsum %g -> mscale %g, mR %g ly\n",esum,dsum2,sky_mscale,mR/LY);
	if(!std::isfinite(sky_mscale) || sky_mscale<=0) // (a bad light expression value)
		sky_mscale=mscale;
#ifdef DEBUG_GALAXY
	if(sky_model)
		cout<<"night sky: light expression scale "<<(dsum2>0?esum/dsum2:1)<<endl;
#endif
	TNnoise::lod_set=false;
	// dust shape: map the expression's 5..95% range (over the galaxy's
	// dust layer) to 0..1; the upper half becomes clouds (0..2)
	// - statistics over the whole galaxy's dust layer (fixed random
	//   points), not the samples (most of those are near the eye)
	// - the range is found per distance step, with the same LOD as the
	//   samples there: every noise order adds a positive mean, so the range
	//   depends on the orders used. The cloud amount is scaled to the
	//   full-order mean, so unresolved distant dust averages out
	// - the noise amplitude and offset arguments are left out of the range
	//   (TNnoise::plain): they push the dust past it, more clouds and the
	//   web between the arms (galaxy_model.h DustN). UNS, NORM and factors
	//   outside noise() don't change the result (normalized away)
	{
		const int NSTAT=3000;   // full-order statistics points
		const int NSTEP=600;    // points per distance step
		Galaxy *g=(Galaxy*)object;
		std::vector<Point> pts;
		{
			unsigned int h=sky_hash(12345,678);
			double rmx=0.5*outer_radius;
			double rs=rnoise, ps=pnoise;
			rnoise=pnoise=0;
			for(int n=0;n<20000 && (int)pts.size()<NSTAT;n++){
				Point pf((2*sky_rand(h)-1)*rmx,(2*sky_rand(h)-1)*SKY_DUST_LAYER,
				         (2*sky_rand(h)-1)*rmx);
				Point gp=pf*size;
				double ds=test_surface(gp);
				if(0.5+ds/(SKY_DUST_LAYER*size)<=0)
					continue;
				pts.push_back(pf*(size/(SKY_DUST_SCALE*LY)));
			}
			rnoise=rs; pnoise=ps;
		}
		int pm=sky_pass(object,2);
		// dust values at the points (full: all orders)
		auto dust_vals=[&](bool full, double lod, int np, std::vector<float> &vals){
			vals.clear();
			TNnoise::lod_set=!full;
			TNnoise::lod_order=lod;
			TNnoise::plain=true;
			for(int n=0;n<np && n<(int)pts.size();n++)
				vals.push_back((float)(g->dust_expr?g->skyNoise(g->dust_expr,pts[n])
				                                   :sky_dust_noise(pts[n],full?20:lod)));
			TNnoise::plain=false;
			TNnoise::lod_set=false;
		};
		auto range=[](std::vector<float> &vals, double &lo, double &hi){
			lo=0;hi=1;
			if(vals.size()>10){
				std::vector<float> s=vals;
				size_t n5=s.size()/20, n95=s.size()-1-s.size()/20;
				std::nth_element(s.begin(),s.begin()+n5,s.end());
				lo=s[n5];
				std::nth_element(s.begin(),s.begin()+n95,s.end());
				hi=s[n95];
			}
		};
		auto cloud=[](double v, double lo, double hi){
			// clouds: none below the middle of the range, up to 2 at the top
			double d=hi>lo?clamp((v-lo)/(hi-lo),0,1):0;
			d=d>0.5?d-0.5:0;
			return 8*d*d;
		};
		auto mean_cloud=[&](std::vector<float> &vals, double lo, double hi){
			double s=0;
			for(size_t n=0;n<vals.size();n++)
				s+=cloud(vals[n],lo,hi);
			return vals.size()?s/vals.size():0.0;
		};
		std::vector<float> vals;
		double lo,hi;
		dust_vals(true,0,NSTAT,vals);
		range(vals,lo,hi);
		double gfull=mean_cloud(vals,lo,hi);
		double klo[SKY_NS],khi[SKY_NS],kscale[SKY_NS];
		bool kflat[SKY_NS];
		for(int k=0;k<SKY_NS;k++){
			dust_vals(false,dlod[k],NSTEP,vals);
			range(vals,klo[k],khi[k]);
			// no variation left at this LOD: uniform mean extinction
			kflat[k]=khi[k]-klo[k]<=1e-3*(hi-lo);
			double gk=kflat[k]?0:mean_cloud(vals,klo[k],khi[k]);
			kscale[k]=gk>0?clamp(gfull/gk,0,4):1;
		}
		sky_pass(object,pm);
		make_dust_table(g,pts,lo,hi,gfull);
		for(int i=0;i<nray*SKY_NS;i++){
			float v[6];
			sky_unpack(sky_samples+i*SKY_NV,v);
			sky_env[i]=v[4];
			int k=i%SKY_NS;
			double c=kflat[k]?gfull:kscale[k]*cloud(draw[i],klo[k],khi[k]);
			if(sky_model) // as the model: its lanes are partly smooth (galaxy_model.h)
				c=0.15+0.85*c;
			v[4]=(float)(v[4]*c); // envelope * shape
			// the web and Dust Spread, as galaxy_model.h: from the
			// expression's value in its range (DustN; with its amplitude and
			// offset it goes past 1)
			{
				const float *sp2=sky_spr+(size_t)i*4;
				if(sp2[0]>0 || sp2[1]>0){
					double n=kflat[k]||khi[k]<=klo[k]?0.5:clamp((draw[i]-klo[k])/(khi[k]-klo[k]),0,4);
					auto sstep=[](double a,double b,double x){ double t=clamp((x-a)/(b-a),0,1); return t*t*(3-2*t); };
					double s=clamp(dust_spread,0,1);
					double add=sp2[0]*sstep(0.95,1.4,n);
					if(s>0)
						add+=sp2[1]*sstep(0.55,0.85,sp2[2]+2*s*(std::min(n,1.5)-0.5));
					v[4]+=(float)add;
				}
			}
			sky_pack(sky_samples+i*SKY_NV,v);
			if(v[4]>0){
				dust_sum+=v[4];
				dust_n++;
				if(v[4]>0.02) dust_pos++;
			}
		}
#ifdef DEBUG_GALAXY
		cout<<"night sky: dust expression range "<<lo<<" .. "<<hi<<" from "<<vals.size()<<" samples"<<endl;
#endif
	}
	delete [] draw;
	sky_pass(object,psave2);
	rnoise=rsave; pnoise=psave;
	Density=dsave; Radius=Rsave;
	Theta=tsave; Phi=psave3;
	sky_dirty=false;
#ifdef DEBUG_GALAXY
	if(dust_n>0)
		cout<<"night sky: dust mean "<<dust_sum/dust_n<<" nonzero "<<100*dust_pos/dust_n<<"%"<<endl;
#endif
	upload_sky_volume();
#ifdef DEBUG_GALAXY
	cout<<"night sky: "<<evals<<" samples "<<(clock()-t0)/CLOCKS_PER_SEC<<" s"<<endl;
#endif
}

//-------------------------------------------------------------
// StarTree::make_dust_table() dust.expr range per level of detail
// - for the GPU dust (galaxy.frag SKY_DUST): the shader evaluates the
//   expression with orders limited by the pixel footprint, which shifts
//   its mean (as in march_sky()), so the 0..1 mapping is looked up by w
// - pts: dust layer points (dust units), lo,hi,gfull: all-order range and
//   mean cloud amount
//-------------------------------------------------------------
double StarTree::sky_dtab0=-4.0;
double StarTree::sky_dtabd=0.5;
void StarTree::make_dust_table(Galaxy *g, std::vector<Point> &pts, double lo, double hi, double gfull)
{
	const int NP=500;
	sky_dtab_ok=false;
	if(!g->dust_expr || pts.size()<20)
		return;
	int pm=sky_pass(object,2);
	std::vector<float> vals;
	for(int t=0;t<SKY_NTAB;t++){
		double w=sky_dtab0+t*sky_dtabd;
		vals.clear();
		TNnoise::lod_set=true;
		TNnoise::lod_gpu=true;
		TNnoise::lod_order=w;
		TNnoise::plain=true; // (range without amplitude and offset)
		for(int n=0;n<NP && n<(int)pts.size();n++)
			vals.push_back((float)g->skyNoise(g->dust_expr,pts[n]));
		TNnoise::plain=false;
		TNnoise::lod_set=false;
		TNnoise::lod_gpu=false;
		std::vector<float> s=vals;
		size_t n5=s.size()/20, n95=s.size()-1-s.size()/20;
		std::nth_element(s.begin(),s.begin()+n5,s.end());
		double tlo=s[n5];
		std::nth_element(s.begin(),s.begin()+n95,s.end());
		double thi=s[n95];
		float *e=sky_dtab+4*t;
		if(thi-tlo<=1e-3*(hi-lo)){ // no variation left
			e[0]=(float)tlo; e[1]=0; e[2]=0; e[3]=(float)gfull;
			continue;
		}
		double gk=0;
		for(size_t n=0;n<vals.size();n++){
			double d=clamp((vals[n]-tlo)/(thi-tlo),0,1);
			d=d>0.5?d-0.5:0;
			gk+=8*d*d;
		}
		gk/=vals.size();
		e[0]=(float)tlo;
		e[1]=(float)(1.0/(thi-tlo));
		e[2]=(float)(gk>0?clamp(gfull/gk,0,4):1);
		e[3]=-1;
	}
	sky_pass(object,pm);
	sky_dtab_ok=true;
}

//-------------------------------------------------------------
// StarTree::ensure_dust_table() dust.expr range table without a night sky
// march (the volumetric outside view uses it too, see make_dust_table())
//-------------------------------------------------------------
void StarTree::ensure_dust_table()
{
	Galaxy *g=(Galaxy*)object;
	if(sky_dtab_ok || !g || !g->dust_expr)
		return;
	std::vector<Point> pts;
	unsigned int h=sky_hash(12345,678);
	double rmx=0.5*outer_radius;
	double rs=rnoise, ps=pnoise;
	rnoise=pnoise=0;
	for(int n=0;n<20000 && (int)pts.size()<3000;n++){
		Point pf((2*sky_rand(h)-1)*rmx,(2*sky_rand(h)-1)*SKY_DUST_LAYER,
		         (2*sky_rand(h)-1)*rmx);
		Point gp=pf*size;
		double ds=test_surface(gp);
		if(0.5+ds/(SKY_DUST_LAYER*size)<=0)
			continue;
		pts.push_back(pf*(size/(SKY_DUST_SCALE*LY)));
	}
	rnoise=rs; pnoise=ps;
	if(pts.size()<20)
		return;
	int pm=sky_pass(object,2);
	std::vector<float> vals;
	for(size_t n=0;n<pts.size();n++)
		vals.push_back((float)g->skyNoise(g->dust_expr,pts[n]));
	std::vector<float> s=vals;
	size_t n5=s.size()/20, n95=s.size()-1-s.size()/20;
	std::nth_element(s.begin(),s.begin()+n5,s.end());
	double lo=s[n5];
	std::nth_element(s.begin(),s.begin()+n95,s.end());
	double hi=s[n95];
	double gfull=0;
	for(size_t n=0;n<vals.size();n++){
		double d=hi>lo?clamp((vals[n]-lo)/(hi-lo),0,1):0;
		d=d>0.5?d-0.5:0;
		gfull+=8*d*d;
	}
	gfull/=vals.size();
	sky_pass(object,pm);
	make_dust_table(g,pts,lo,hi,gfull);
}

//-------------------------------------------------------------
// StarTree::upload_sky_volume() march samples -> 3D textures
// - skyvol (RGBA16F): color*light, light+density; skydust (RG16F): dust,
//   dust layer envelope (GPU dust: galaxy.frag evaluates dust.expr)
// - s: longitude, t: latitude row (sky_lat()), r: distance step
//   galaxy.frag ray marches them per pixel (smooth interpolation between
//   rays) and adds procedural detail below the ray spacing
//-------------------------------------------------------------
void StarTree::upload_sky_volume()
{
	int n=SKY_W*SKY_H*SKY_NS;
	float *vol=new float[n*4];
	float *dvol=new float[n*2];
	float *svol=new float[n*4]; // the web, Dust Spread, Dust Lit (sky_spr)
	for(int k=0;k<SKY_NS;k++)
		for(int j=0;j<SKY_H;j++)
			for(int i=0;i<SKY_W;i++){
				int ray=j*SKY_W+i;
				int t=(k*SKY_H+j)*SKY_W+i;
				float v[6];
				sky_unpack(sky_samples+(ray*SKY_NS+k)*SKY_NV,v);
				// premultiplied by density: interpolating toward empty
				// cells must not darken the color (dark rims)
				vol[t*4]=v[1]*v[5]; vol[t*4+1]=v[2]*v[5]; vol[t*4+2]=v[3]*v[5];
				float env=sky_env?sky_env[ray*SKY_NS+k]:0;
				const float *sp=sky_spr?sky_spr+((size_t)ray*SKY_NS+k)*4:0;
				for(int c=0;c<4;c++)
					svol[t*4+c]=sp?sp[c]:0;
				vol[t*4+3]=v[5]+v[0]+v[4]+env+svol[t*4]+svol[t*4+1]; // >0: something to march
				dvol[t*2]=v[4];
				dvol[t*2+1]=env;
			}
	// near distances are sampled on 2-8x coarser grids: those slices are
	// smoothed over about twice the grid spacing (no blocks from the
	// interpolation). The others are left as sampled: they are means over
	// their distance steps already, and blurring the thin disk and the
	// compact core spreads their light out from behind the dust lanes
	// - 3 box passes per direction (~gaussian), running sums
	{
		double q=pow(1.2*size/SKY_DMIN,1.0/SKY_NS);
		double dc[3]={0.005*size,0.015*size,0.05*size};
		int nmax=SKY_W>SKY_H?SKY_W:SKY_H;
		const int NC=10; // light rgba, dust, envelope, web, spread, wide, lit
		double *line=new double[(3*nmax+1)*NC];
		double *sum=new double[(3*nmax+1)*NC];
		double d=SKY_DMIN;
		for(int k=0;k<SKY_NS;k++,d*=q){
			int f=d<dc[0]?8:(d<dc[1]?4:(d<dc[2]?2:1));
			int r=f>1?f:1;
			int rl=r;
			for(int pass=0;pass<6;pass++){
				if(f==1)
					break;
				bool horz=pass<3;
				int nl=horz?SKY_H:SKY_W, len=horz?SKY_W:SKY_H;
				int rd=r; // dust (the coarse grids are coarse in rows too)
				int rr=rd>rl?rd:rl; // line extension: the wider window
				for(int l=0;l<nl;l++){
					// line with wrap (longitude) or clamped ends (latitude)
					int ext=len+2*rr;
					for(int e=0;e<ext;e++){
						int i=e-rr;
						if(horz)
							i=(i+len)%len;
						else
							i=i<0?0:(i>=len?len-1:i);
						int t=horz?(k*SKY_H+l)*SKY_W+i:(k*SKY_H+i)*SKY_W+l;
						for(int c=0;c<4;c++)
							line[e*NC+c]=vol[t*4+c];
						line[e*NC+4]=dvol[t*2];
						line[e*NC+5]=dvol[t*2+1];
						for(int c=0;c<4;c++)
							line[e*NC+6+c]=svol[t*4+c];
					}
					for(int c=0;c<NC;c++)
						sum[c]=0;
					for(int e=0;e<ext;e++)
						for(int c=0;c<NC;c++)
							sum[(e+1)*NC+c]=sum[e*NC+c]+line[e*NC+c];
					double w=1.0/(2*rd+1);
					// light uses the wider window (centered in the line)
					int rw=rl<=rr?rl:rr;
					double wl=1.0/(2*rw+1);
					for(int i=0;i<len;i++){
						int t=horz?(k*SKY_H+l)*SKY_W+i:(k*SKY_H+i)*SKY_W+l;
						int a=i+rr-rd, b=i+rr+rd+1; // dust window [i-rd,i+rd]
						int al=i+rr-rw, bl=i+rr+rw+1;
						for(int c=0;c<4;c++)
							vol[t*4+c]=(float)((sum[bl*NC+c]-sum[al*NC+c])*wl);
						dvol[t*2]=(float)((sum[b*NC+4]-sum[a*NC+4])*w);
						dvol[t*2+1]=(float)((sum[b*NC+5]-sum[a*NC+5])*w);
						for(int c=0;c<4;c++)
							svol[t*4+c]=(float)((sum[b*NC+6+c]-sum[a*NC+6+c])*w);
					}
				}
			}
		}
		delete [] line;
		delete [] sum;
	}
	if(!sky_vol)
		glGenTextures(1,&sky_vol);
	if(!sky_dvol)
		glGenTextures(1,&sky_dvol);
	if(!sky_svol)
		glGenTextures(1,&sky_svol);
	unsigned int ids[3]={sky_vol,sky_dvol,sky_svol};
	glActiveTextureARB(GL_TEXTURE0+SKY_TEXUNIT+1);
	for(int i=0;i<3;i++){
		glBindTexture(GL_TEXTURE_3D,ids[i]);
		glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_S,GL_REPEAT);
		glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_3D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
	}
	glBindTexture(GL_TEXTURE_3D,sky_vol);
	glTexImage3D(GL_TEXTURE_3D,0,GL_RGBA16F,SKY_W,SKY_H,SKY_NS,0,GL_RGBA,GL_FLOAT,vol);
	glBindTexture(GL_TEXTURE_3D,sky_dvol);
	glTexImage3D(GL_TEXTURE_3D,0,GL_RG16F,SKY_W,SKY_H,SKY_NS,0,GL_RG,GL_FLOAT,dvol);
	glBindTexture(GL_TEXTURE_3D,sky_svol);
	glTexImage3D(GL_TEXTURE_3D,0,GL_RGBA16F,SKY_W,SKY_H,SKY_NS,0,GL_RGBA,GL_FLOAT,svol);
	glBindTexture(GL_TEXTURE_3D,0);
	glActiveTextureARB(GL_TEXTURE0);
	delete [] vol;
	delete [] dvol;
	delete [] svol;
}

//-------------------------------------------------------------
// StarTree::set_sky_vars() galaxy.frag milky way ray march uniforms
//-------------------------------------------------------------
void StarTree::set_sky_vars(GLSLVarMgr &vars)
{
	vars.newIntVar("skytex",SKY_TEXUNIT);
	vars.newIntVar("skyvol",SKY_TEXUNIT+1);
	vars.newIntVar("skydust",SKY_TEXUNIT+2);
	vars.newIntVar("skyspread",SKY_TEXUNIT+3);
	double h=TheScene->window_height>0?TheScene->window_height:500;
	double pix=RPD*TheScene->fov/h; // pixel angle
	vars.newFloatVec("sky_p1",(float)(SKY_DMIN/LY),(float)sky_q,(float)sky_d0,(float)sky_gain);
	vars.newFloatVec("sky_p2",(float)sky_taus,(float)sky_gamma,(float)SKY_DETAIL,(float)SKY_DUST_DETAIL);
	vars.newFloatVec("sky_p3",(float)pix,(float)(2*PI/SKY_W),(float)(sky_vol?1:0),(float)(sky_model?1+sky_inw:0));
	Point e=TheScene->vpoint/LY;
	vars.newFloatVec("sky_eye",(float)e.x,(float)e.y,(float)e.z);
	vars.newFloatVec("sky_p4",(float)sky_black,(float)clamp(dust_spread,0.0,1.0),0.0f,0.0f); // black level, Dust Spread
	vars.newFloatVec("sky_litc",sky_litc[0],sky_litc[1],sky_litc[2]); // Dust Lit color
}

//-------------------------------------------------------------
// StarTree::set_sky_dust_vars() galaxy.frag GPU dust uniforms (SKY_DUST)
// - sky_deye: eye in dust units (+0.5, as Galaxy::skyNoise()), split in
//   high and low parts for the double precision noise point
//-------------------------------------------------------------
void StarTree::set_sky_dust_vars(unsigned int program)
{
	if(!program)
		return;
	Point e=TheScene->vpoint/(SKY_DUST_SCALE*LY)+0.5;
	float hx=(float)e.x, hy=(float)e.y, hz=(float)e.z;
	glUniform3fARB(glGetUniformLocationARB(program,"sky_deye"),hx,hy,hz);
	glUniform3fARB(glGetUniformLocationARB(program,"sky_deye2"),
		(float)(e.x-hx),(float)(e.y-hy),(float)(e.z-hz));
	glUniform4fvARB(glGetUniformLocationARB(program,"sky_dtab"),SKY_NTAB,sky_dtab);
	glUniform4fARB(glGetUniformLocationARB(program,"sky_dp"),(float)sky_dtab0,
		(float)(1.0/sky_dtabd),(float)SKY_DUST_SCALE,0.0f);
	GLint lf=glGetUniformLocationARB(program,"freqmip");
	if(lf>=0)
		glUniform1fARB(lf,0.0f);
}

//-------------------------------------------------------------
// StarTree::compose_sky() milky way texture and star catalog
//-------------------------------------------------------------
void StarTree::compose_sky()
{
	if(!sky_samples)
		return;
	double x=sky_exposure;
	double q=pow(1.2*size/SKY_DMIN,1.0/SKY_NS);
	double sq=sqrt(q);
	double d0=SKY_D5*pow(10,x/5)*LY; // stars nearer than ~this are resolved
	double dlon=2*PI/SKY_W;
	int nray=SKY_W*SKY_H;
	float *L=new float[nray*3];
	double *E=new double[nray*SKY_NS];  // stars at exposure 0
	double *A=new double[nray*SKY_NS];  // extinction (magnitudes)
	double ntot=0;

	// local star field: within the Render tab's "Near" distance stars use
	// at least the average density around the eye, so every direction has
	// nearby stars (the disk is thin; looking out of it would be empty)
	// - the average over a fixed radius (the reference Near distance): the
	//   count is normalized for it, not changed by Near in odd ways
	double rnear=SKY_DNAKED*LY;
	// Render tab Near distance: the sphere around the eye the visible stars
	// are in (90% of them within it at exposure 0); smaller: fewer stars,
	// only the closer ones
	double fnear=std::max(fgfar,LY);
	double nsum=0,ncnt=0;
	{
		double d=SKY_DMIN;
		for(int k=0;k<SKY_NS && d*sq<rnear;k++,d*=q){
			for(int ray=0;ray<nray;ray+=7){
				if(k>=sky_nsteps[ray])
					continue;
				float v[6];
				sky_unpack(sky_samples+(ray*SKY_NS+k)*SKY_NV,v);
				nsum+=v[0];
				ncnt++;
			}
		}
	}
	double dns_local=ncnt>0?nsum/ncnt:0;
	// at least half the typical disk density: a star system is where
	// stars are, even if it's above or below the disk
	double dtyp=0; // typical density of the stars around (reference for the count)
	{
		double dsum=0,dcnt=0;
		for(int i=0;i<nray*SKY_NS;i+=13){
			if(i%SKY_NS>=sky_nsteps[i/SKY_NS])
				continue;
			float v[6];
			sky_unpack(sky_samples+i*SKY_NV,v);
			if(v[0]>0){
				dsum+=v[0];
				dcnt++;
			}
		}
		if(dcnt>0 && dns_local<0.5*dsum/dcnt)
			dns_local=0.5*dsum/dcnt;
		dtyp=dcnt>0?dsum/dcnt:0;
	}
	// star counts: the naked eye stars (Sky tab Density x SKY_NAKED over the
	// whole sky at exposure 0) more where the stars around are denser than
	// typical (toward the core), fewer where sparser. Visible fraction of
	// the stars at distance d: (d/5 ly)^-2.5 (fainter with distance), cut
	// off past dnaked (no star is that bright): the naked eye stars are
	// mostly local, all over the sky, the band is glow; each magnitude of
	// exposure: x10^0.5 the stars, x10^0.2 the distance (the band resolves)
	// - was: no cut off, the count grew with distance (as sqrt): the stars
	//   were mostly in the band and the sky away from it was all but empty
	//   (dark with the band below the horizon), and there was no number
	//   set for them
	double dnaked=fnear/LY/SKY_U90*pow(10,x/5); // cut off (ly)
	double dref=SKY_DNAKED/SKY_U90;             // for the count (Near at the reference)
	double e0sum=0; // count at exposure 0 (before scaling; no extinction)
	double nraw=0;  // count at exposure x, with extinction (before scaling)

	// pass 1: unresolved light and expected star counts
	for(int j=0;j<SKY_H;j++){
		double v1=-1+j*2.0/SKY_H, v2=v1+2.0/SKY_H;
		double omega=dlon*(sin(sky_lat(v2))-sin(sky_lat(v1)));
		for(int i=0;i<SKY_W;i++){
			int ray=j*SKY_W+i;
			float *smp=sky_samples+ray*SKY_NS*SKY_NV;
			double lr=0,lg=0,lb=0,tau=0;
			double d=SKY_DMIN;
			for(int k=0;k<SKY_NS;k++,d*=q){
				int s=ray*SKY_NS+k;
				E[s]=0;
				A[s]=1.0857*tau;
				if(k>=sky_nsteps[ray])
					continue;
				float v[6];
				sky_unpack(smp+k*SKY_NV,v);
				double dns=v[0];
				double dm=d*sq;
				double dnse=dm<rnear && dns<dns_local?dns_local:dns; // star density
				double dly=d*(q-1)/LY;
				if(dnse<=0){ // no stars: dust only
					tau+=bg_random*SKY_TAU*v[4]*dly;
					continue;
				}
				double dmly=dm/LY;
				double res=dm<d0?1:pow(dm/d0,-2.5); // resolved fraction
				double e=v[5]*dly*(1-res); // milky way light (milkyway.expr)
				// dust reddens: blue is absorbed most
				lr+=e*v[1]*exp(-0.6*tau);
				lg+=e*v[2]*exp(-0.8*tau);
				lb+=e*v[3]*exp(-tau);
				{
					// (the density floor within the reference distance for the
					// count, within Near for the stars)
					double dnsn=dm<fnear && dns<dns_local?dns_local:dns;
					double g=omega*dmly*dmly*dly*pow(dmly/SKY_D5,-2.5);
					double c0=dmly/dref, cx=dmly/dnaked;
					e0sum+=dnse*g*exp(-c0*c0);
					E[s]=dnsn*g*pow(10,sky_alpha*x)*exp(-cx*cx); // (at exposure x)
					nraw+=E[s]*pow(10,-sky_alpha*A[s]);
				}
				tau+=bg_random*SKY_TAU*v[4]*dly; // Render tab "Dust"
			}
			L[ray*3]=lr; L[ray*3+1]=lg; L[ray*3+2]=lb;
		}
	}

	// smooth the light a little (1-2-1 in both directions): the ray
	// samples are jittered, which leaves texel to texel noise
	{
		float *T=new float[nray*3];
		for(int j=0;j<SKY_H;j++)
			for(int i=0;i<SKY_W;i++){
				int a=j*SKY_W+(i+SKY_W-1)%SKY_W, b=j*SKY_W+i, c=j*SKY_W+(i+1)%SKY_W;
				for(int n=0;n<3;n++)
					T[b*3+n]=0.25f*L[a*3+n]+0.5f*L[b*3+n]+0.25f*L[c*3+n];
			}
		for(int j=0;j<SKY_H;j++)
			for(int i=0;i<SKY_W;i++){
				int a=(j>0?j-1:j)*SKY_W+i, b=j*SKY_W+i, c=(j<SKY_H-1?j+1:j)*SKY_W+i;
				for(int n=0;n<3;n++)
					L[b*3+n]=0.25f*T[a*3+n]+0.5f*T[b*3+n]+0.25f*T[c*3+n];
			}
		delete [] T;
	}

	// tone map (stretch: a power curve as for an astro photo, then
	// 1-exp(-gain x light))
	// - seen from outside the light of the galaxy (the margin around the
	//   disk): the tone map of the volumetric outside view, the same
	//   stretch and gain for the same light, so the galaxy is as bright as
	//   from just outside
	// - inside it (the bulge, the thick disk) every direction has light,
	//   which that exposure shows as a bright fog over the whole sky: it
	//   eases to an exposure for the band's own brightest part
	// - how far inside (sky_inw 0..1): the brightness the outside exposure
	//   gives the darkest part of the sky (its 10% level)
	GalaxyModel gm;
	volume_model(gm);
	double win=1;
	{
		float *Yr=new float[nray];
		for(int i=0;i<nray;i++)
			Yr[i]=0.3f*L[i*3]+0.5f*L[i*3+1]+0.2f*L[i*3+2];
		std::nth_element(Yr,Yr+nray/10,Yr+nray);
		double gout=gm.gain/pow(sky_mscale*sky_mR/LY,gm.stretch);
		double fog=1-exp(-gout*pow((double)Yr[nray/10],gm.stretch));
		delete [] Yr;
		double t=clamp((fog-0.01)/0.11,0,1);
		win=t*t*(3-2*t);
		sky_inw=win;
	}
	sky_gamma=gm.stretch+(SKY_GAMMA-gm.stretch)*win;
	{
		int nbad=0;
		for(int i=0;i<nray*3;i++)
			if(!std::isfinite(L[i]) || L[i]<0){
				L[i]=0;
				nbad++;
			}
		if(nbad)
			sky_log("band: %d bad light values (set to 0)\n",nbad);
	}
	for(int i=0;i<nray*3;i++)
		L[i]=(float)pow((double)L[i],sky_gamma);
	float *Y=new float[nray];
	for(int i=0;i<nray;i++)
		Y[i]=0.3*L[i*3]+0.5*L[i*3+1]+0.2*L[i*3+2];
	std::nth_element(Y,Y+(int)(0.995*nray),Y+nray);
	double yref=Y[(int)(0.995*nray)];
	if(yref<=0)
		yref=1;
	// yref (the brightest part of the band) -> 50% at x=0
	double gain=sky_band*pow(10,0.4*x*SKY_GAMMA)*0.7/yref;
	{ // light here: model emission x sky_mscale x path in ly
		double gout=gm.gain/pow(sky_mscale*sky_mR/LY,sky_gamma);
		// Sky tab Bright, from a planet or a system: the band and the glow
		// of the core brighter or dimmer (Bright^0.75: 0 ~ 1/20, 0.25 ~ 1/3,
		// 1 as the outside view; a fifth at 0 left a strong core glow).
		// Views of the galaxy itself keep the outside view's exposure (the
		// same picture on both sides of the switch)
		if(TheScene->viewobj!=object)
			gout*=std::max(pow(std::max(sky_band,0.0),0.75),0.05);
		sky_log("band: outside gain %g stretch %g -> %g, inside gain %g\n",gm.gain,gm.stretch,gout,gain);
		if(std::isfinite(gout) && gout>0 && std::isfinite(gain) && gain>0)
			gain=exp(log(gout)*(1-win)+log(gain)*win);
		else if(std::isfinite(gout) && gout>0)
			gain=gout;
	}
	// black level: the darkest part of the sky (10% level) is black, as
	// in an astro photo. Inside the light of the bulge that removes the
	// even glow over the whole sky; seen from outside it is ~0 anyway
	std::nth_element(Y,Y+nray/10,Y+nray);
	sky_black=std::min(1-exp(-gain*Y[nray/10]),0.8);
	{
		double lmax=0;
		for(int i=0;i<nray*3;i++)
			lmax=std::max(lmax,(double)L[i]);
		sky_log("band: inside %g gamma %g gain %g yref %g Y10%% %g Lmax %g black %g model %d\n",
			win,sky_gamma,gain,yref,(double)Y[nray/10],lmax,sky_black,(int)sky_model);
	}
	// GPU ray march (galaxy.frag) uses the same light model
	sky_q=q;
	sky_d0=d0/LY;
	sky_gain=gain;
	sky_taus=bg_random*SKY_TAU;
	unsigned char *pix=new unsigned char[nray*4];
	for(int i=0;i<nray;i++){
		// photographic response per channel: bright regions whiten
		// rgb is premultiplied (blend ONE,ONE_MINUS_SRC_ALPHA)
		double r=1-exp(-gain*L[i*3]);
		double g=1-exp(-gain*L[i*3+1]);
		double b=1-exp(-gain*L[i*3+2]);
		double a=r>g?r:g;
		a=a>b?a:b;
		pix[i*4]=(unsigned char)(255*r+0.5);
		pix[i*4+1]=(unsigned char)(255*g+0.5);
		pix[i*4+2]=(unsigned char)(255*b+0.5);
		pix[i*4+3]=(unsigned char)(255*a+0.5);
	}
	if(!sky_tex)
		glGenTextures(1,&sky_tex);
	glBindTexture(GL_TEXTURE_2D,sky_tex);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,SKY_W,SKY_H,0,GL_RGBA,GL_UNSIGNED_BYTE,pix);
	glBindTexture(GL_TEXTURE_2D,0);
	if(!sky_pix)
		sky_pix=new unsigned char[nray*4];
	memcpy(sky_pix,pix,nray*4);
	delete [] pix;
	delete [] Y;
	delete [] L;

	// star counts: scaled to the naked eye stars
	double ratio=dtyp>0?clamp(dns_local/dtyp,0.3,10):1;
	{
		double kc=e0sum>0?SKY_NAKED*std::max(sky_stars,0.0)*ratio/e0sum:0;
		for(int i=0;i<nray*SKY_NS;i++)
			E[i]*=kc;
		ntot=nraw*kc;
	}

	// pass 2: star catalog
	// - too many stars (long exposures): drop the faintest
	double xe=x;
	if(ntot>SKY_MAXSTARS)
		xe=x-log10(ntot/SKY_MAXSTARS)/sky_alpha; // (E: at exposure x)
	int maxn=SKY_MAXSTARS+SKY_MAXSTARS/4;
	if(!sky_list)
		sky_list=new SkyStar[SKY_MAXLIST];
	sky_nstars=0;
	int hist[16]={0};
	for(int j=0;j<SKY_H && sky_nstars<maxn;j++){
		double v1=-1+j*2.0/SKY_H;
		for(int i=0;i<SKY_W && sky_nstars<maxn;i++){
			int ray=j*SKY_W+i;
			double lon1=-PI+i*dlon;
			double d=SKY_DMIN;
			for(int k=0;k<sky_nsteps[ray] && sky_nstars<maxn;k++,d*=q){
				int s=ray*SKY_NS+k;
				if(E[s]<=0)
					continue;
				double nexp=E[s]*pow(10,sky_alpha*(xe-x-A[s]));
				unsigned int h=sky_hash(ray,k);
				double t=0;
				while(sky_nstars<maxn){
					t-=log(sky_rand(h));      // next brightest star (Poisson)
					if(t>nexp)
						break;
					double dm=log10(E[s]/t)/sky_alpha-A[s]; // mag above limit
					double lon=lon1+sky_rand(h)*dlon;
					double lat=sky_lat(v1+sky_rand(h)*2.0/SKY_H);
					double r=d*(1+sky_rand(h)*(q-1));
					double cl=cos(lat);
					SkyStar &st=sky_list[sky_nstars++];
					st.p=sky_eye+Point(cl*cos(lon),sin(lat),cl*sin(lon))*r;
					// Render tab: color intensity -> saturation, star size
					// far/near -> faint/bright star size, size variability
					int ci=(int)clamp(sky_rand(h)*ncolors,0,ncolors-1);
					// color for every star, faint or bright (was mostly white:
					// small dots were whitened in galaxy.frag too)
					Color c=star_colors[ci].mix(WHITE,1-clamp(0.5+color_mix,0,1));
					// brightness: from the magnitude above the limit (dm), the
					// opacity first, then the size (below)
					// - as the light: x2.5 per magnitude, from almost invisible
					//   at the limit (the farthest, at the end of Near) to full
					//   ~2.7 magnitudes above (was 0.35 at the limit: the
					//   faintest all looked alike, at a threshold)
					double a=clamp(0.08*pow(10,0.4*dm),0.04,1);
					st.c[0]=(float)c.red();
					st.c[1]=(float)c.green();
					st.c[2]=(float)c.blue();
					st.c[3]=(float)a;
					// size: Star Size Far at the limit (2 pixels at least), Star
					// Size Near 2 magnitudes above, then x1.26 per magnitude up to
					// 6 more: the farther (fainter) a star the smaller (was almost
					// the same size for all but the brightest few)
					double s0=std::max(2.0,1.5*bgpt1);
					double s1=std::max(s0,0.9*fgpt1);
					double sz=dm<2?s0+(s1-s0)*std::max(dm,0.0)/2:s1*pow(10,0.1*std::min(dm-2,6.0));
					sz*=1+0.3*fg_random*(sky_rand(h)-0.5);
					st.pts=(float)clamp(sz,2.0,40);
					st.dm=(float)dm;
					st.glow=0;
					hist[(int)clamp(dm,0,15)]++;
				}
			}
		}
	}
	int ncat=sky_nstars;
	// Render tab nova %: that fraction of the brightest stars get the
	// glowing star sprite, scaled by nova size
	{
		double gmin=1e9;
		for(int i=15,n=0;i>=0;i--){
			n+=hist[i];
			if(n>0.01*ncat) // (1%: the Star Nurseries controls are for the outside view)
				break;
			gmin=i;
		}
		for(int i=0;i<ncat;i++)
			if(sky_list[i].dm>=gmin)
				sky_list[i].glow=1;
	}
	// star clouds: faint unresolved stars along the milky way (Render tab
	// "Far" density), distributed like the band's brightness
	{
		int ncl=(int)(SKY_CLOUDS*bg_density);
		double wsum=0;
		for(int i=0;i<nray;i++)
			wsum+=sky_pix[i*4+3];
		for(int j=0;j<SKY_H && wsum>0;j++){
			double v1=-1+j*2.0/SKY_H;
			for(int i=0;i<SKY_W;i++){
				int t=j*SKY_W+i;
				unsigned char *p=sky_pix+t*4;
				if(!p[3])
					continue;
				double nexp=ncl*p[3]/wsum;
				unsigned int h=sky_hash(t,7777);
				double tt=0;
				while(sky_nstars<SKY_MAXLIST){
					tt-=log(sky_rand(h));
					if(tt>nexp)
						break;
					double lon=-PI+(i+sky_rand(h))*dlon;
					double lat=sky_lat(v1+sky_rand(h)*2.0/SKY_H);
					double cl=cos(lat);
					SkyStar &st=sky_list[sky_nstars++];
					st.p=sky_eye+Point(cl*cos(lon),sin(lat),cl*sin(lon))*(0.3*size);
					double a=p[3]/255.0;
					for(int n=0;n<3;n++) // band color, lightened
						st.c[n]=(float)clamp(0.5+0.5*p[n]/(255.0*a),0,1);
					st.c[3]=(float)(0.15+0.35*sky_rand(h));
					st.pts=(float)clamp(1.2*bgpt1,1,4);
					st.dm=-1; // not pickable
					st.glow=0;
				}
			}
		}
	}
	// pick only the brightest stars (picking every star is slow)
	sky_pick_min=0;
	for(int i=15,n=0;i>=0;i--){
		n+=hist[i];
		if(n>SKY_MAXPICK){
			sky_pick_min=i+1;
			break;
		}
	}
	delete [] E;
	delete [] A;
	sky_list_dirty=true;
#ifdef DEBUG_GALAXY
	if(getenv("VTX_SKYDUMP"))
		dump_sky(getenv("VTX_SKYDUMP"),gain);
#endif
	// (each time the night sky is composed: the star counts for tuning, in
	// %TEMP%\vtx-nightsky.log: the app may have no console)
	{
		const char *tmp=getenv("TEMP");
		std::string path=std::string(tmp?tmp:".")+"/vtx-nightsky.log";
		FILE *fp=fopen(path.c_str(),"a");
		if(fp){
			fprintf(fp,"night sky: density %g x %g (local/typical), %d stars (expected %g) + %d in star clouds, exposure %g, inside %g; brighter than the limit by 0..6+ mag:",
				sky_stars,ratio,ncat,ntot,sky_nstars-ncat,x,sky_inw);
			for(int i=0;i<7;i++)
				fprintf(fp," %d",hist[i]);
			fprintf(fp,"\n");
			fclose(fp);
		}
	}
}

//-------------------------------------------------------------
// StarTree::dump_sky() debug: write the whole sky (milky way and
// catalog stars) as an equirectangular 24 bit BMP (env VTX_SKYDUMP)
//-------------------------------------------------------------
void StarTree::dump_sky(const char *path, double gain)
{
	const int W=1440, H=720;
	float *img=new float[W*H*3];
	for(int y=0;y<H;y++){
		double lat=(0.5-(y+0.5)/H)*PI;
		double v=sky_v(lat);
		double fr=clamp((v+1)*0.5*SKY_H-0.5,0,SKY_H-1);
		int r0=(int)fr, r1=r0+1<SKY_H?r0+1:r0;
		double wy=fr-r0;
		for(int x=0;x<W;x++){
			double fc=(x+0.5)/W*SKY_W-0.5;
			if(fc<0) fc+=SKY_W;
			int c0=(int)fc, c1=(c0+1)%SKY_W;
			double wx=fc-c0;
			float *o=img+(y*W+x)*3;
			o[0]=o[1]=o[2]=0;
			int rr[4]={r0,r0,r1,r1}, cc[4]={c0,c1,c0,c1};
			double ww[4]={(1-wy)*(1-wx),(1-wy)*wx,wy*(1-wx),wy*wx};
			for(int n=0;n<4;n++){
				unsigned char *p=sky_pix+(rr[n]*SKY_W+cc[n])*4;
				o[0]+=p[0]/255.0*ww[n]; o[1]+=p[1]/255.0*ww[n]; o[2]+=p[2]/255.0*ww[n];
			}
		}
	}
	for(int i=0;i<sky_nstars;i++){
		SkyStar &st=sky_list[i];
		Point d=st.p-sky_eye;
		double r=d.length();
		double lat=asin(d.y/r), lon=atan2(d.z,d.x);
		int cx=(int)((lon+PI)/(2*PI)*W), cy=(int)((0.5-lat/PI)*H);
		int rad=(int)(st.pts/4);
		for(int dy=-rad;dy<=rad;dy++)
			for(int dx=-rad;dx<=rad;dx++){
				int x=(cx+dx+W)%W, y=cy+dy;
				if(y<0||y>=H||dx*dx+dy*dy>rad*rad+1) continue;
				float *o=img+(y*W+x)*3;
				for(int c=0;c<3;c++)
					o[c]=o[c]*(1-st.c[3])+st.c[c]*st.c[3];
			}
	}
	{ // raw texture (debug)
		char tp[512];
		sprintf(tp,"%s.tex.bmp",path);
		FILE *tf=fopen(tp,"wb");
		int TW=SKY_W*4, TH=SKY_H*4, rb=TW*3;
		unsigned char h[54]={'B','M'};
		*(int*)(h+2)=54+rb*TH; *(int*)(h+10)=54; *(int*)(h+14)=40;
		*(int*)(h+18)=TW; *(int*)(h+22)=TH; *(short*)(h+26)=1; *(short*)(h+28)=24;
		*(int*)(h+34)=rb*TH;
		fwrite(h,1,54,tf);
		unsigned char *ln=new unsigned char[rb];
		for(int y=0;y<TH;y++){
			for(int x=0;x<TW;x++){
				unsigned char *p=sky_pix+((y/4)*SKY_W+x/4)*4;
				ln[x*3]=p[2]; ln[x*3+1]=p[1]; ln[x*3+2]=p[0];
			}
			fwrite(ln,1,rb,tf);
		}
		delete [] ln;
		fclose(tf);
	}
	FILE *fp=fopen(path,"wb");
	if(fp){
		int rowb=W*3, size=54+rowb*H;
		unsigned char h[54]={'B','M'};
		*(int*)(h+2)=size; *(int*)(h+10)=54; *(int*)(h+14)=40;
		*(int*)(h+18)=W; *(int*)(h+22)=H; *(short*)(h+26)=1; *(short*)(h+28)=24;
		*(int*)(h+34)=rowb*H;
		fwrite(h,1,54,fp);
		unsigned char *line=new unsigned char[rowb];
		for(int y=H-1;y>=0;y--){
			for(int x=0;x<W;x++){
				float *o=img+(y*W+x)*3;
				line[x*3]=(unsigned char)(255*clamp(o[2],0,1));
				line[x*3+1]=(unsigned char)(255*clamp(o[1],0,1));
				line[x*3+2]=(unsigned char)(255*clamp(o[0],0,1));
			}
			fwrite(line,1,rowb,fp);
		}
		delete [] line;
		fclose(fp);
#ifdef DEBUG_GALAXY
		cout<<"night sky: wrote "<<path<<endl;
#endif
	}
	delete [] img;
}

// 4x4 column major matrix inverse (returns false if singular)
static bool invert4(const double m[16], double inv[16])
{
	inv[0]=m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
	inv[4]=-m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
	inv[8]=m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
	inv[12]=-m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
	inv[1]=-m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
	inv[5]=m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
	inv[9]=-m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
	inv[13]=m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
	inv[2]=m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
	inv[6]=-m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
	inv[10]=m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
	inv[14]=-m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
	inv[3]=-m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
	inv[7]=m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
	inv[11]=-m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
	inv[15]=m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
	double det=m[0]*inv[0]+m[1]*inv[4]+m[2]*inv[8]+m[3]*inv[12];
	if(det==0)
		return false;
	for(int i=0;i<16;i++)
		inv[i]/=det;
	return true;
}

//-------------------------------------------------------------
// StarTree::render_band() draw the milky way texture behind the view
// - called inside the galaxy matrix (tree-local coords) with the galaxy
//   program set. Draws a screen quad whose texture coords are the view
//   directions of its corners in tree-local coords
//-------------------------------------------------------------
void StarTree::render_band()
{
	if(!sky_tex)
		return;
	// VTX loads the whole camera transform into GL_PROJECTION (modelview
	// is usually identity): invert projection*modelview and unproject
	GLdouble M[16],P[16],C[16],I[16];
	glGetDoublev(GL_MODELVIEW_MATRIX,M);
	glGetDoublev(GL_PROJECTION_MATRIX,P);
	for(int c=0;c<4;c++)
		for(int r=0;r<4;r++){
			double t=0;
			for(int n=0;n<4;n++)
				t+=P[n*4+r]*M[c*4+n];
			C[c*4+r]=t;
		}
	if(!invert4(C,I))
		return;
	static const double cx[4]={-1,1,1,-1};
	static const double cy[4]={-1,-1,1,1};

	glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE); // planets can leave culling on (the quad vanished)
	glDepthMask(GL_FALSE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA); // premultiplied
	// high texture units: lower ones can hold textures other passes bind once
	glActiveTextureARB(GL_TEXTURE0+SKY_TEXUNIT);   // galaxy.frag skytex
	glBindTexture(GL_TEXTURE_2D,sky_tex);
	glActiveTextureARB(GL_TEXTURE0+SKY_TEXUNIT+1); // skyvol
	glBindTexture(GL_TEXTURE_3D,sky_vol);
	glActiveTextureARB(GL_TEXTURE0+SKY_TEXUNIT+2); // skydust
	glBindTexture(GL_TEXTURE_3D,sky_dvol);
	glActiveTextureARB(GL_TEXTURE0+SKY_TEXUNIT+3); // skyspread
	glBindTexture(GL_TEXTURE_3D,sky_svol);
	glActiveTextureARB(GL_TEXTURE0);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();
	glColor4d(1,1,1,1);
	// write alpha like the star sprites: later passes (e.g. a planet's
	// atmosphere) treat pixels with no alpha as empty background
	glBegin(GL_QUADS);
	for(int i=0;i<4;i++){
		double q[2][3];
		for(int z=0;z<2;z++){ // unproject at two depths
			double v[4]={cx[i],cy[i],z?0.5:-1.0,1};
			double w=0;
			for(int n=0;n<4;n++)
				w+=I[n*4+3]*v[n];
			for(int r=0;r<3;r++){
				double t=0;
				for(int n=0;n<4;n++)
					t+=I[n*4+r]*v[n];
				q[z][r]=t/w;
			}
		}
		double X=q[1][0]-q[0][0], Y=q[1][1]-q[0][1], Z=q[1][2]-q[0][2];
		glTexCoord3d(X,Y,Z);
		if(GLSLMgr::TexCoordsID>=0) // index<-1.5: band (galaxy.frag)
			glVertexAttrib4d(GLSLMgr::TexCoordsID,-2,0,1,0.5);
		glVertex3d(cx[i],cy[i],0);
	}
	glEnd();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	glPopMatrix();
	glPopAttrib();
}

//-------------------------------------------------------------
// StarTree::render_sky_stars() draw the star catalog
// - called with the galaxy (sprite) program set
//-------------------------------------------------------------
void StarTree::render_sky_stars()
{
	if(!sky_list || !sky_nstars)
		return;
	glDisable(GL_LIGHTING);
	glDisable(GL_FOG);
	glEnable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	if(sky_list_dirty || !sky_dlist){
		if(!sky_dlist)
			sky_dlist=glGenLists(1);
		glNewList(sky_dlist,GL_COMPILE);
		glBegin(GL_POINTS);
		for(int i=0;i<sky_nstars;i++){
			SkyStar &st=sky_list[i];
			glColor4fv(st.c);
			if(GLSLMgr::TexCoordsID>=0){
				if(st.glow) // star sprite with glow (Render tab nova size)
					glVertexAttrib4d(GLSLMgr::TexCoordsID,0.001,0,st.pts*6,0.5);
				else        // index<0: round dot (galaxy.frag)
					glVertexAttrib4d(GLSLMgr::TexCoordsID,-1,0,st.pts,0.5);
			}
			glVertex3dv((double*)(&st.p));
		}
		glEnd();
		glEndList();
		sky_list_dirty=false;
	}
	glCallList(sky_dlist);
	glEnable(GL_DEPTH_TEST);
}

//-------------------------------------------------------------
// StarTree::point() selected point (tree-local)
// - a night sky pick is a catalog star (see select())
//-------------------------------------------------------------
Point StarTree::point(OctNode *n)
{
	SkyStar *st=(SkyStar*)n;
	if(sky_list && st>=sky_list && st<sky_list+sky_nstars){
		selpt=st->p;
		return selpt;
	}
	Point *vp=(Point*)n; // outside view: a bright star of the catalog
	if(vstars_pick && vp>=vstars_pick && vp<vstars_pick+vstars_npick){
		selpt=*vp;
		return selpt;
	}
	return OctTree::point(n);
}

//-------------------------------------------------------------
// StarTree::test_surface() test if point is in shape
//-------------------------------------------------------------
double StarTree::test_surface(Point &p)
{
	double sr=rmax+rnoise*rmax;
	double y=fabs(p.y);

	if(center_radius>0){
		double pn=pnoise*rmax;
		double r=sqrt(p.x*p.x+p.z*p.z);
		double cb=c1+cf*rnoise;
		double s;

		if(r>=sr){
			r=r-sr;
			return -sqrt(r*r+y*y);
		}
		if(r<=cb)
			s=smoothstep(0,cb,r,a1,a2)+pn;
		else
			s=smoothstep(cb,sr,r,a2,0)+pn;

	    return s-y;
	}
	else
		return sr-p.length();
}
//-------------------------------------------------------------
// StarTree::make_current()	set active
//-------------------------------------------------------------
void StarTree::make_current()
{
	DensityTree::make_current();
	cf=0;
	if(center_radius>0)
    	cf=0.5*outer_radius*center_radius;
	c1=rmax*center_radius;
	a1=c1*(1-compression);
	a2=0.1*a1;
}
