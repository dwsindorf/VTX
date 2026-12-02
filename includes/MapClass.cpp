#include "SceneClass.h"
#include "ViewClass.h"
#include "MapClass.h"
#include "MapLink.h"
#include "MapNode.h"
#include "AdaptOptions.h"
#include "RenderOptions.h"
#include "matrix.h"
#include "Effects.h"
#include "GLSLMgr.h"
#include "FileUtil.h"
#include "TerrainClass.h"
#include "Sprites.h"
#include "Plants.h"
static bool debug_call_lists=false;
// adapt limit cycle detection: some maps never converge but repeat the
// same sequence of node changes (e.g. period 12 with only ~25 visible
// nodes, below the vmin convergence floor). Each cycle's (size, created,
// deleted) is kept; two consecutive cycles matching the cycles P earlier
// (P=1..ADAPT_OSC_MAX) means it's oscillating: stop and treat as converged
// (otherwise need_adapt stays set and every frame re-runs max_cycles)
#define ADAPT_OSC_MAX 64
// few visible nodes (vnodes<vmin, so the normal convergence test is skipped):
// converged once vnodes has stayed the same for ADAPT_VSTABLE cycles while
// the map size stays within ADAPT_VSIZE of its range (not still growing
// toward the view, as on the first adapt of a new file). The churn is then
// all in nodes that aren't visible (it may never settle: cells around the
// visible ones flipping between hidden and normal size). Not used for a new
// file or detail change
// unconverged frames in a row before a map is accepted (Map::adapt): it
// stops on the one after these. Low: at BEST a frame can take a minute
#define ADAPT_RETRY_FRAMES 2
#define ADAPT_VSTABLE 8
#define ADAPT_VSIZE   0.15
static int osc_hist[ADAPT_OSC_MAX+2][3];
static int osc_n=0;
static int osc_period=0;
static void adapt_osc_reset(){ osc_n=0; osc_period=0;}
static bool adapt_osc(int size,int created,int deleted){
	int h=ADAPT_OSC_MAX+2;
	int *c=osc_hist[osc_n%h];
	c[0]=size; c[1]=created; c[2]=deleted;
	osc_n++;
	for(int P=1;P<=ADAPT_OSC_MAX;P++){
		if(osc_n<P+2)
			break;
		int *a=osc_hist[(osc_n-1)%h],  *b=osc_hist[(osc_n-1-P)%h];
		int *a1=osc_hist[(osc_n-2)%h], *b1=osc_hist[(osc_n-2-P)%h];
		if(a[0]==b[0] && a[1]==b[1] && a[2]==b[2]
		&& a1[0]==b1[0] && a1[1]==b1[1] && a1[2]==b1[2]){
			osc_period=P;
			return true;
		}
	}
	return false;
}

static std::vector<SurfacePoint> node_data_list;
extern double INV2PI;

static void water_test(MapNode *n);
#define DEBUG_TRIANGLES 0
//#define DEBUG_RENDER
//#define DEBUG_GETNODES
//#define PRINT_PLACEMENT_TIMING
#define DRAW_VIS (!Render.draw_nvis()&&!Raster.draw_nvis())

#define RENDERLIST(i,j,func) \
	if(render_batch(i,j,&MapNode::func,false)); \
	else if(use_call_lists && tid_lists[i]){ \
		if(callLists[i][j]==0) { \
			callLists[i][j]=glGenLists(1); \
			if(debug_call_lists) \
				cout << "new list ["<<i<<"]["<<j<<"] id:"<<callLists[i][j]<<endl;\
			glNewList(callLists[i][j], GL_COMPILE); \
			npole->func(); \
			glEndList(); \
		} \
		glCallList(callLists[i][j]); \
	} \
	else \
		npole->func();

#define RENDER_TRIANGLES(i,j) \
	if(render_batch(i,j,0,true)); \
	else if(use_call_lists && tid_lists[i]){ \
		if(callLists[i][j]==0) { \
			callLists[i][j]=glGenLists(1); \
			if(debug_call_lists) \
				cout << "new list ["<<i<<"]["<<j<<"] id:"<<callLists[i][j]<<endl;\
			glNewList(callLists[i][j], GL_COMPILE); \
			render_triangle_list(); \
			glEndList(); \
		} \
		glCallList(callLists[i][j]); \
	} \
	else \
		render_triangles();

//**************** extern API area ************************

//extern int hits,misses,visits;
int             recalced=0;
int      		tcreated = 0, tdeleted = 0, tcount=0;
int 			tscnt=0;

extern void     set_info(char *c,...);
extern void     init_tables();

Map            *TheMap = 0;
Map            *VisMap = 0;
Point 			VisPoint;
double          Rscale, Gscale, Pscale, Hscale;
double          ptable[PLVLS];
extern double 	Theta, Phi, Height,MinHt,MaxHt,Slope;
extern Point	MapPt;
extern int 		test2;

static TerrainData Td;
static int      pcreated = 0, pdeleted = 0, pcount=0;
static int      vis = 0, invis=0, pvis=0, mcycles=0;
static LPoint   lp;
static int		total_nodes=0,total_wnodes=0,total_dnodes=0,total_rpasses=0,total_tpasses=0;
static int		total_dbytes=0,total_cnodes=0,total_ndata=0,total_links=0;
static int		map_nodes=0,map_vnodes=0,map_pvnodes=0,map_nvnodes=0;
static int 		vcount;

extern int 		rcycles;

static void terrain_string(TerrainProperties *t)
{
   	TheScene->draw_string(DATA_COLOR,"%-4d %-4d %-8d",
		t->type(),
		t->textures.size,
		TheMap->idcnts[t->type()]
   		);
}
static void show_terrain_info()
{
	if(!Render.display(TRNINFO))
		return;
	TheScene->draw_string(HDR1_COLOR,"------- terrain info ---------------------------");
	TheScene->draw_string(HDR1_COLOR,"id  texs vis");
	TheScene->draw_string(HDR1_COLOR,"-----------------------------------------------");
	for(int i=0;i<Td.properties.size;i++){
		terrain_string(Td.properties[i]);
	}
}

//#define DEBUG_INFO
static void map_info(MapNode *n)
{
	total_nodes++;
	MapData *d=&n->data;
	map_nodes++;
	if(n->visible())
		map_vnodes++;
	else if(n->partvis())
		map_pvnodes++;
	else
		map_nvnodes++;

	while(d){
		if(d->water())
			total_wnodes++;
		else if(d->data2())
			total_dnodes++;
		total_ndata++;
		total_dbytes+=d->memsize();
		d=d->data2();
	}
	d=n->cdata;
	if(d){
		total_cnodes++;
		while(d){
			if(d->water())
				total_wnodes++;
			else if(d->data2())
				total_dnodes++;
			total_ndata++;
			total_dbytes+=d->memsize();
			d=d->data2();
		}
	}
}

static void init_map_specs()
{
	rcycles=0;
    total_nodes=total_wnodes=total_ndata=total_dnodes=total_dbytes=total_links=0;
	total_rpasses=total_tpasses=total_cnodes=0;
	pcreated=pdeleted=pcount=0;
	vis=invis=pvis=0;
	if(!Render.display(MAPINFO))
		return;

	TheScene->draw_string(HDR1_COLOR,"------- map info ------------------------------");
	TheScene->draw_string(HDR1_COLOR,"name    grp cycs  ids  cells  vis   pvis  nvis  %% vis");
	TheScene->draw_string(HDR1_COLOR,"-----------------------------------------------");
}

static void map_string(Map *map)
{
	char grp='X';
	if(map->object==TheScene->viewobj)
		grp='O';
	else if(map->object->offscreen())
		grp='H';
	else if(map->object->local_group())
		grp='L';
	else if(map->object->view_group())
		grp='V';
	else if(map->object->near_group())
		grp='N';
   	if(map_nodes)
   	TheScene->draw_string(DATA_COLOR,"%-8s %-3c  %-4d %-4d %-5.1f %-5.1f %-5.1f %-5.2f %-3.1f",
		map->object->name(),
		grp,
		map->cycles,
		map->tids,
   		0.001*map_nodes,
   		0.001*map_vnodes,
   		0.001*map_pvnodes,
   		0.001*map_nvnodes,
   		map_nodes?100.0*(map_vnodes+map_pvnodes)/map_nodes:0.0
   		);
}

static void show_node_specs()
{
	if(!Render.display(NODEINFO))
		return;
	TheScene->draw_string(HDR1_COLOR,"---------------- cell data ----------------");

	TheScene->draw_string(DATA_COLOR,"new   + %-7d - %-7d cycles: %-4d",
	    pcreated,pdeleted,pcount);
	if(recalced && total_nodes)
		TheScene->draw_string(DATA_COLOR,"recalc  %-7d  %% %2.1f",recalced,(100.0*recalced)/total_nodes);
	TheScene->draw_string(DATA_COLOR,"total + %-7d - %-7d cycles: %-4d",
		tcreated,tdeleted,tcount);

	TheScene->draw_string(DATA_COLOR,"cycles: polygons %-4.1f k tids %d passes %d",
		 0.001*rcycles,
		 total_tpasses,
		 total_rpasses
		 );

	TheScene->draw_string(DATA_COLOR,"nodes(k) %-4.1f (%4.1f %%c) links %-4.1f",
		0.001*total_nodes,
		100.0*total_cnodes/total_nodes,
		0.001*total_links
		);
	TheScene->draw_string(DATA_COLOR,"dnodes(k) water %-4.1f land %-4.1f (%-1.1f ave/node)",
		 0.001*total_wnodes,
		 0.001*total_dnodes,
		 (double)total_ndata/(total_nodes+total_cnodes)
		 );
	int total_mem=total_dbytes+total_nodes*sizeof(MapNode)+total_links*sizeof(MapLink);
	TheScene->draw_string(DATA_COLOR,"mbytes total:%1.2f data:%-1.2f bytes/dnode %2.1f",
		1e-6*total_mem,
		1e-6*total_dbytes,
		((double)total_dbytes)/total_ndata
		);
	TheScene->draw_string(HDR1_COLOR,"-----------------------------------------------");
	//pcreated=pdeleted=0;
}

//************************************************************
// external API functions
//************************************************************
//-------------------------------------------------------------
// void init_test_params()	reset debug parameters
//-------------------------------------------------------------
void init_test_params()
{
	//hits=misses=visits=0;
}

//-------------------------------------------------------------
// cell_size()		return cell size
//-------------------------------------------------------------
double cell_size(int i)
{
	return PI*TheMap->radius*ptable[i];
}

//************************************************************
// Map class
//************************************************************
LinkedList<Triangle*> Map::triangle_list;
std::vector<MapNode *> Map::node_list;
bool Map::use_call_lists=true;
bool Map::use_triangle_lists=true;
int Map::tesslevel=4;
int Map::maxtesslevel=5;
Map::Map(double r)
{
	static int init_flag=1;
	mesh_version=0;
	if(init_flag){
		add_initializer(init_map_specs);
		add_finisher(show_node_specs);
		init_flag=0;
	}
	TheMap=this;
	retry_frames=0;
	radius=r;
	dmin=0;
	dmax=0;
	texture=0;

	Point pt(0,0,1);
	pt=pt.rectangular(); // initialize sin lut
	object=0;

	init_tables();
	flags=0;
	npole=spole=last=0;
	size=links=vnodes=0;
	hscale=5e-4;  // translates local hts to scene dimensions
	hmax=-lim;
	hmin=lim;
	hrange=0;
	last=current=0;
	frontface=GL_FRONT;
	lighting=1;
	grid_=0;
	gmax=0.3;
	cmax=0.005;
	cmin=cmax/20;
	symmetry=1;
	tids=0;
	tid=0;
	minext=lim;
	ntexs=1;
	_conv=1;
    mcreated=mdeleted=mcount=cycles=0;
    for(int i=0;i<LISTTYPES;i++){
		tid_lists[i]=true;
		for(int j=0;j<MAXLISTS;j++){
			callLists[i][j]=0;
			batches[i][j]=0;
		}
    }
    for(int i=0;i<5;i++)
		last_view[i]=0;
	skip_left=skipped=0;
	stale=false;
    set_render_ftob(); // default ordering
}

Map::~Map()
{
    make_current();
	free();
}
//-------------------------------------------------------------
// Map::clearLists() clear call lists
//-------------------------------------------------------------
void Map::clearLists() {
	for (int i = 0; i < LISTTYPES; i++) {
		for (int j = 0; j < MAXLISTS; j++) {
			if (callLists[i][j] > 0) {
				glDeleteLists(callLists[i][j], 1);
				if(debug_call_lists)
					cout << "del list ["<<i<<"]["<<j<<"] id:"<<callLists[i][j]<<endl;
			}
			callLists[i][j] = 0;
			if(batches[i][j])
				delete batches[i][j];
			batches[i][j] = 0;
		}
	}
	set_first(true);
	//PlacementMgr::();
}

//-------------------------------------------------------------
// Map::render_batch() draw a map pass from a vertex buffer
// - records the immediate-mode calls of the pass (VtxBatch) instead of
//   compiling a call list. Cached batches are kept until clearLists
// - f: node render function or (tris) render_triangle_list
// - returns false if batches can't be used (caller renders as before)
//-------------------------------------------------------------
bool Map::render_batch(int i,int j,void (MapNode::*f)(),bool tris){
	if(!VtxBatch::enabled || VtxBatch::rec || TheScene->select_node())
		return false;
	VtxBatch *b;
	bool record=true;
	if(use_call_lists && tid_lists[i]){
		if(batches[i][j])
			record=false;
		else
			batches[i][j]=new VtxBatch;
		b=batches[i][j];
	}
	else
		b=&VtxBatch::temp();
	if(record){
		// shader pass: one vertex per MapData shared by its fans (see MapNode::Svertex)
		static bool share=getenv("VTX_NOSHARE")==0;
		bool shared=share && !tris && f==&MapNode::render && MapNode::Cstart==(MND)&MapNode::Svertex;
		b->begin_record();
		MapNode::set_shared(shared);
		if(tris)
			render_triangle_list();
		else
			(npole->*f)();
		MapNode::set_shared(false);
		b->end_record();
		b->eyeref=TheScene->eyeref()!=0;
		b->origin=TheScene->xpoint;
	}
	// a cached batch drawn after the eye moved (adapt skipped while moving):
	// its eye relative positions are offset by the eye's move since then
	Point dp;
	if(!record && b->eyeref && TheScene->eyeref())
		dp=b->origin-TheScene->xpoint;
	bool shift=dp.x!=0 || dp.y!=0 || dp.z!=0;
	if(shift){
		GLint mode;
		glGetIntegerv(GL_MATRIX_MODE,&mode);
		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glTranslated(dp.x,dp.y,dp.z);
		b->draw();
		glPopMatrix();
		glMatrixMode(mode);
	}
	else
		b->draw();
	return true;
}
//-------------------------------------------------------------
// Map::clearLists() clear call lists
//-------------------------------------------------------------
void Map::enablelists(bool b){
	for(int i=0;i<LISTTYPES;i++){
		tid_lists[i]=b;
	}
}

//-------------------------------------------------------------
// void init_tables()	make static arrays
//-------------------------------------------------------------
void Map::init_tables()
{
	extern void render_setup();
	extern void render_finish();
	static int flag=0;
	double pmax;
	const double f=1.0/sqrt(2.0);
	int i;

	if(flag)
		return;

	add_initializer(render_setup);
	add_finisher(render_finish);

	pmax=1.0;
	for(i=0;i<PLVLS;i++){
		ptable[i]=pmax;
		pmax=f*pmax;
	}
	flag=1;
}

double Map::cell_size()						{ return last?last->cell_size():1;}
void Map::visit(void  (MapNode::*f)())		{ npole->visit(f);}
void Map::visit(void (*f)(MapNode*))		{ npole->visit(f);}
void Map::visit_all(void  (MapNode::*f)())	{ npole->visit_all(f);}
void Map::visit_all(void (*f)(MapNode*))	{ npole->visit_all(f);}

//-------------------------------------------------------------
// Map::locate()	return *MapNode closest to theta & phi
//-------------------------------------------------------------
MapNode *Map::locate(double t, double p)
{
	return npole->locate(t,p);
}

//-------------------------------------------------------------
// Map::elevation()	return elevation from surface
//-------------------------------------------------------------
double hts;
void heights(MapNode *n){
	double h=n->max_height();
	if(h>hts)
		hts=h;
}
double Map::elevation(double t, double p)
{
	hts=-lim;
   
	MapNode *n=npole->locate(t,p);
	/*
	if(n->cdata)
		hts=n->cdata->max_height();
	else
		hts=n->data.max_height();
*/
	hts=n->max_height();
	n->CWcycle(heights);
	return Rscale*hts;
}

//-------------------------------------------------------------
// Map::surface_ht() height (Ht() units) of the drawn mesh at t,p
// - the cell containing t,p is drawn as a triangle fan (render_cycle()):
//   from its center vertex (cdata) if it has one, else from its corner
//   node, around its edge clockwise (with any T junction nodes along the
//   edges). This finds the fan triangle t,p is in (in theta,phi) and
//   interpolates its corner heights, so a placement put at that height is
//   on the surface as drawn, however coarse the cell is
// - returns false if the cell isn't complete (no height)
//-------------------------------------------------------------
static double dtheta(double a, double b){ // a-b, wrapped to -180..180
	double d=fmod(a-b,360.0);
	if(d>180) d-=360;
	else if(d<-180) d+=360;
	return d;
}
bool Map::surface_ht(double t, double p, double &z)
{
	if(!npole)
		return false;
	MapNode *a=npole->locate(t,p);
	if(!a || !a->rnode || !a->dnode)
		return false;

	// the cell's edge, as CWcycle()/render_cycle() walk it
	const int MAXV=64;
	MapData *v[MAXV];
	int nv=0;
	MapNode *n=a;
	v[nv++]=&a->data;
	n=a->rnode;
	while(n && n->dnode==0 && nv<MAXV-4){ v[nv++]=&n->data; n=n->rnode; }
	if(!n) return false;
	v[nv++]=&n->data;
	n=n->dnode;
	while(n && n->lnode==0 && nv<MAXV-3){ v[nv++]=&n->data; n=n->dnode; }
	if(!n) return false;
	v[nv++]=&n->data;
	n=n->lnode;
	while(n && n->unode==0 && nv<MAXV-2){ v[nv++]=&n->data; n=n->lnode; }
	if(!n) return false;
	v[nv++]=&n->data;
	n=n->unode;
	while(n && n->rnode==0 && nv<MAXV-1){ v[nv++]=&n->data; n=n->unode; }
	if(!n) return false;
	if(n!=a)
		v[nv++]=&n->data;

	// fan center and the triangles around it (theta relative to t)
	MapData *c=a->cdata?a->cdata:v[0];
	int first=a->cdata?0:1;
	double cx=dtheta(c->theta(),t), cy=c->phi()-p, cz=c->Ht();
	double best=-1e30, bz=c->Ht();
	for(int i=first;i<nv;i++){
		MapData *d1=v[i];
		MapData *d2=v[(i+1)%nv];
		if(!a->cdata && (i+1)%nv==0)
			break; // fan from v[0]: last triangle ends at v[nv-1]
		double x1=dtheta(d1->theta(),t)-cx, y1=d1->phi()-p-cy;
		double x2=dtheta(d2->theta(),t)-cx, y2=d2->phi()-p-cy;
		double det=x1*y2-x2*y1;
		if(fabs(det)<1e-30)
			continue;
		// t,p is at (-cx,-cy) from the center: barycentric weights
		double w1=((-cx)*y2-x2*(-cy))/det;
		double w2=(x1*(-cy)-(-cx)*y1)/det;
		double w0=1-w1-w2;
		double m=w0<w1?(w0<w2?w0:w2):(w1<w2?w1:w2); // >=0 inside
		if(m>best){
			best=m;
			bz=w0*cz+w1*d1->Ht()+w2*d2->Ht();
		}
		if(m>=0)
			break;
	}
	z=bz;
	return true;
}

//-------------------------------------------------------------
// Map::free()		free all allocated memory
//-------------------------------------------------------------
void Map::free()
{
	TheMap=this;

	if(npole){
		npole->free();
		delete npole;
		npole=0;
	}
	clearLists();
	triangles.free();
}

//-------------------------------------------------------------
// Map::make_current()		set global *Map to current map
//-------------------------------------------------------------
void Map::make_current()
{
	TheMap=this;
	Hscale=hscale;
	Rscale=radius*hscale; // for scaling proportional to size
	Gscale=1/Rscale;
	Pscale=DPR*atan(hscale);
}
//#define DEBUG_SET_SCENE
//-------------------------------------------------------------
// Map::set_scene()	 set near/far clipping planes, horizon etc.
//-------------------------------------------------------------
void Map::set_scene()
{
	double gndlvl=0,ht=0,horizon=0,oldlvl,oldht;
	double d,r;
	make_current();
	gndlvl=oldlvl=TheScene->gndlvl;
	oldht=TheScene->height;


	ht=TheScene->radius-(radius+gndlvl);
	if(ht<TheScene->minh) {  // prevent underground views
		ht=TheScene->minh;
	}

	TheScene->radius=radius+gndlvl+ht;
	TheScene->minr=radius+gndlvl+TheScene->minh;

	// estimate horizon distance

	r=TheScene->radius-gndlvl+50*MILES;
	d=radius;
	d=r*r-d*d;
	TheScene->elevation=TheScene->radius-radius;
	//cout << ->elevation/radius << endl;
	if(d>0.0)
		horizon=sqrt(d);

	TheScene->height=ht;
	TheScene->gndlvl=gndlvl;
	TheScene->radius=radius+gndlvl+ht;

	TheScene->znear=0.25*ht;
	TheScene->zfar=horizon;

	dmin=TheScene->znear;
	dmax=horizon;

	object->setvis(OUTSIDE);

#ifdef DEBUG_SET_SCENE
	static char tmp[256];
	sprintf(tmp,"radius %g ht %g glvl %g zn %g ft zf %g miles ratio:%g",
	    (TheScene->radius-radius)/FEET,ht/FEET,gndlvl/FEET,TheScene->znear/FEET,TheScene->zfar/MILES,TheScene->zfar/TheScene->znear);
	cout << tmp << endl;
#endif
}

//-------------------------------------------------------------
// Map::height()	return height closest to t,p
//-------------------------------------------------------------
double Map::height(double t, double p)
{
	return elevation(t,p)+radius;
}

//-------------------------------------------------------------
// Map::reset()	reset ogl mode_state
//-------------------------------------------------------------
void Map::reset()
{
	glDisable(GL_LIGHTING);
	glDisable(GL_DITHER);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);
	glDisable(GL_CULL_FACE);
	reset_texs();
	set_textures(0);
	set_lighting(0);
}

//-------------------------------------------------------------
// Map::reset()	reset ogl state
//-------------------------------------------------------------
void Map::reset_texs()
{
	GLSLMgr::clearTexs();
	ntexs=1;
}

//-------------------------------------------------------------
// Map::make()	built initial map
//-------------------------------------------------------------
void Map::make()
{
	MapNode *p,*r,*d,*c;
	last=0;
	p=makenode(last,0.0,   90.0);
	r=makenode(last,180.0, 90.0);
	d=makenode(last,0.0,  -90.0);
	c=makenode(last,180.0,-90.0);

	p->rnode=p->lnode=r;
	p->dnode=d;
	npole=p;

	r->lnode=r->rnode=p;
	r->dnode=c;

	d->rnode=d->lnode=c;
	d->unode=p;

	c->lnode=c->rnode=d;
	c->unode=r;

	p->link=new MapLink(d,c,r);

	spole=d;
	last=0;
	MaxHt=-lim;
	MinHt=lim;
	hmax=MaxHt;
	hmin=MinHt;
}

//-------------------------------------------------------------
// Map::render()	render map (all modes)
//-------------------------------------------------------------
void Map::render()
{
	reset();
	make_current();
	if(TheScene->buffers_mode()){
		if(Render.draw_zvals()||Render.draw_szvals())
			render_zvals();
		else if(Render.draw_raster() && (object==TheScene->viewobj))
			render_raster();
		else if(Render.draw_normals())
			shadow_normals();
		//set_first(false);
        
		return;
	}

	double ext=TheScene->wscale*radius/TheScene->vpoint.length();
//	if(ext<2){   // extent< 1 pixel
//		render_as_point();
//		return;
//	}

	glDisable(GL_CULL_FACE);
	if(Render.cullface() && !Render.showall()){
		glEnable(GL_CULL_FACE);
		if(Render.backface() && frontface==GL_FRONT)
			glCullFace(GL_FRONT);
		else if(Render.frontface() && frontface==GL_FRONT)
			glCullFace(GL_BACK);
		else
			glCullFace(GL_FRONT);
	}

	glFrontFace(GL_CW);
	set_textures(Render.textures());
	set_lighting(lighting && Render.lighting());
    if(Render.draw_lines())
		render_lines();
	else if(Render.draw_points())
		render_points();
	else if(Render.draw_solid())
		render_solid();
	else if(Render.draw_shaded())
		render_shaded();

	if(TheScene->test_view()||TheScene->light_view()){
	    if(TheScene->bounds==&vbounds)
	    	render_bounds();
	}
	set_first(false);
}

//-------------------------------------------------------------
// Map::render_raster()	render raster image
//     - Only called when water requires a separate pass (auximage shader)
//-------------------------------------------------------------
void Map::render_raster()
{
	glPolygonMode(GL_FRONT,GL_FILL);
	glCullFace(GL_BACK);
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	if(frontface==GL_FRONT)
		glCullFace(GL_BACK);
	else
		glCullFace(GL_FRONT);
	glShadeModel(GL_SMOOTH);
	if(Raster.render_type()!=0)
		glDisable(GL_LIGHTING);
	else
		glEnable(GL_LIGHTING);

	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);

	set_textures(0);
	set_lighting(0);
	set_colors(0);

	npole->init_render();

	if(Raster.surface==1 || !waterpass() || !Raster.show_water()|| !Render.show_water()){
#ifdef DEBUG_RENDER
		cout<< "Map::render_raster - LAND "<<object->name()<<endl;
#endif
		Raster.surface=1;
		for(tid=ID0;tid<tids;tid++){
			tp=Td.properties[tid];
			Td.tp=tp;
			if(!visid(tid))
				continue;
			RENDERLIST(RASTER_LISTS,tid,render_vertex);
		}
	}

	if (Raster.surface == 2  && waterpass() && Raster.show_water()&& Render.show_water()) {
#ifdef DEBUG_RENDER
		cout<< "Map::render_raster - WATER "<<object->name()<<endl;
#endif
		Raster.surface = 2;
		tid = 0;
		RENDERLIST(RASTER_LISTS,tid,render_vertex);
	}
	//glFlush();
}

//-------------------------------------------------------------
// Map::render_raster()	render raster image
//      - called by Effects::render_shadows()
//-------------------------------------------------------------
void Map::shadow_normals()
{
	make_current();
	//cout<<"void Map::shadow_normals()"<<endl;
	if(Raster.height_active && object==TheScene->viewobj){ // height map shadows (RasterMgr::set_hmat)
		glGetDoublev(GL_MODELVIEW_MATRIX,Raster.hmv_now);
		Raster.hx_now=TheScene->eyeref()?TheScene->xpoint:Point(0,0,0);
		Raster.hmv_valid=true;
	}

	glPolygonMode(GL_FRONT,GL_FILL);
	glCullFace(GL_BACK);
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	if(frontface==GL_FRONT)
		glCullFace(GL_BACK);
	else
		glCullFace(GL_FRONT);
	glShadeModel(GL_SMOOTH);

	if(Raster.render_type()!=0)
		glDisable(GL_LIGHTING);
	else
		glEnable(GL_LIGHTING);

	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);

	set_textures(0);
	set_lighting(0);
	set_colors(0);
	Render.pushmode(SHOW_NORMALS);
	npole->init_render();

    // note: important to draw water first so zbuffer will be set to
	//       prevent rendering shadows below water surface
	if(waterpass() && Render.show_water()){
		tid=WATER;
		Raster.surface=2;  // water pass
		Raster.setProgram(Raster.SHADOWS);
		npole->render_vertex();
    }
	for(tid=ID0;tid<tids;tid++){
	    Raster.surface=1;
		tp=Td.properties[tid];
		Td.tp=tp;
	    if(!visid(tid))
	        continue;
		Raster.setProgram(Raster.SHADOWS);
	    npole->render_vertex();
		tp->render_shadows();
	}
	Td.render_shadows();
	Render.popmode();
}

//-------------------------------------------------------------
// Map::render_zvals()	render without color to validate z buffer
//-------------------------------------------------------------
void Map::render_zvals()
{
	if(Raster.place_pass && object!=TheScene->viewobj) // placement map: the view object's placements only
		return;
	if(Raster.place_probe){ // placement map fit: the frame the placements are drawn in (no drawing)
		glGetDoublev(GL_MODELVIEW_MATRIX,Raster.pmv);
		Raster.px=TheScene->xpoint;
		Raster.place_probed=true;
		return;
	}
	make_current();
	//cout<<"void Map::render_zvals()"<<endl;
	if(Raster.height_pass && object==TheScene->viewobj) // height maps are fixed to this (RasterMgr::set_hmat)
	{
		glGetDoublev(GL_MODELVIEW_MATRIX,Raster.hmv_cur);
		Raster.hx_cur=TheScene->eyeref()?TheScene->xpoint:Point(0,0,0);
	}

	GLSLMgr::beginRender();
	//glFlush();
//#ifndef WINDOWS
//    if(!mask())
//	    glDrawBuffer(GL_NONE); // this doesn't work in windows
//#endif
	int cmask[4];
	glGetIntegerv(GL_COLOR_WRITEMASK,cmask); // get original color mask (usually all true)
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); // disable writing to color buffer
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	if(frontface==GL_FRONT)
		glCullFace(GL_BACK);
	else if(frontface==GL_BACK)
		glCullFace(GL_FRONT);
	else
		glDisable(GL_CULL_FACE);
	glPolygonMode(GL_FRONT,GL_FILL);
	glPolygonMode(GL_BACK,GL_FILL);

    if(!mask())	{
		glShadeModel(GL_FLAT);
		glDisable(GL_LIGHTING);
	}
	else
		glEnable(GL_LIGHTING);
	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);
	glDisable(GL_FOG);

	set_textures(0);
	set_lighting(0);
	set_colors(0);
	//Render.pushmode(SHOW_ZVALS);
	npole->init_render(); // sets vertex type
	texture=0;

	Raster.surface=1;
	for(tid=ID0;tid<tids;tid++){
		tp=Td.properties[tid];
		Td.tp=tp;
	    if(!visid(tid))
	       continue;
		if(Render.draw_szvals() && !Raster.height_pass){ // height map: terrain only
			if(tid==ID0)
				Td.render_zvals();
			tp->render_zvals();
		}
		if(Raster.place_pass)  // placement map: no terrain
			continue;
	    if(Render.draw_szvals())
	    	Raster.setProgram(Raster.SHADOW_ZVALS);
	    npole->render_vertex();
	}
	if(waterpass() && Render.show_water() && !Raster.height_pass && !Raster.place_pass){ // (water would cover the bottom)
		tid=WATER;
		Raster.surface=2;  // water pass
	    if(Render.draw_szvals())
	    	Raster.setProgram(Raster.SHADOW_ZVALS);
		npole->render_vertex();
    }
	glColorMask(cmask[0], cmask[1], cmask[2], cmask[3]); // restore original color mask
}

//-------------------------------------------------------------
// Map::render_select()	select render
// TODO: better method for selection
//        - current method returns point for closest node vertex hit
//        - doesn't find intersection with triangle or hit layer
//        - try: use unproject to get 3d position of screen point
//               and zbuffer(screen point)
//-------------------------------------------------------------
void Map::render_select()
{
	make_current();
	glFlush();

	reset();
	Raster.reset_idtbl();
	glDisable(GL_BLEND);
	set_textures(0);
	set_lighting(0);


	double ext=TheScene->wscale*radius/TheScene->vpoint.length();

	if(ext<4){   // small extent
		glDisable(GL_CULL_FACE);
		glPointSize(2.0f);
		Point p=npole->point();
		glBegin(GL_POINTS);
		glVertex3dv((double*)(&p));
		glEnd();
		glFlush();
		return;
	}

	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	if(frontface==GL_FRONT)
		glCullFace(GL_BACK);
	else
		glCullFace(GL_FRONT);
	glPolygonMode(GL_FRONT,GL_FILL);
	glPolygonMode(GL_BACK,GL_FILL);
	npole->init_render();

	Raster.surface=1;
	for(tid=ID0;tid<tids;tid++){
		tp=Td.properties[tid];
		Td.tp=tp;
	    if(!visid(tid))
	        continue;
	    npole->render_vertex();
	}
	if(waterpass() && Render.show_water()){
		tid=WATER;
		Raster.surface=2;  // water pass
		npole->render_vertex();
    }
	glFlush();
}

//-------------------------------------------------------------
// Map::render_as_point()	render as a single point
//-------------------------------------------------------------
void Map::render_as_point()
{
	Color c;
	Point p=TheScene->vpoint;

	double ext=TheScene->wscale*radius/p.length();

	glDisable(GL_LIGHTING);
	glDisable(GL_CULL_FACE);
	glDisable(GL_DITHER);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_FOG);
	glShadeModel(GL_FLAT);
	glEnable(GL_BLEND);
	glEnable(GL_POINT_SMOOTH);
	glDisable(GL_POINT_SPRITE);
	glTexEnvf(GL_POINT_SPRITE, GL_COORD_REPLACE, GL_FALSE);
	glBindTexture(GL_TEXTURE_2D, 0);

	//float f=(float)rampstep(0,1,sqrt(ext),2,5);
	float f=(float)rampstep(0,1,sqrt(ext),2,5);
//	glPointSize(10);
	glPointSize(f);
	c=object->color().lighten(0.6);
	glColor4d(c.red(),c.green(),c.blue(),1);

	p=npole->point();
	glFlush();
	glBegin(GL_POINTS);
	glVertex3d(p.x,p.y,p.z);
	glEnd();

}

//-------------------------------------------------------------
// Map::render_points()	render map  (points mode)
//-------------------------------------------------------------
void Map::render_points()
{
	glDisable(GL_LIGHTING);

	glPolygonMode(GL_FRONT,GL_POINT);
	glPolygonMode(GL_BACK,GL_POINT);

	glDisable(GL_BLEND);

	Render.show_points();
	if(Render.draw_refs())
	    render_refs();
	if(object->allows_selection() && Render.draw_bounds())
	    render_bounds();
	render_surface();

}

//-------------------------------------------------------------
// Map::render_lines()	render map  (lines mode)
//-------------------------------------------------------------
void Map::render_lines()
{
	glDisable(GL_LIGHTING);
	if(Render.smooth_shading())
		glShadeModel(GL_SMOOTH);
	else
		glShadeModel(GL_FLAT);

	glPolygonMode(GL_FRONT,GL_LINE);
	glPolygonMode(GL_BACK,GL_LINE);

	glDisable(GL_BLEND);

	Render.show_lines();
	if(Render.draw_refs())
	    render_refs();
	if(object->allows_selection() && Render.draw_bounds())
	    render_bounds();

	render_surface();

}

//-------------------------------------------------------------
// Map::render_solid()	render map  (surface mode)
//-------------------------------------------------------------
void Map::render_solid()
{
	if(!Render.lighting() || !lighting)
		glDisable(GL_LIGHTING);
	else
		glEnable(GL_LIGHTING);

	if(Render.smooth_shading())
		glShadeModel(GL_SMOOTH);
	else
		glShadeModel(GL_FLAT);

	glPolygonMode(GL_FRONT,GL_FILL);
	glPolygonMode(GL_BACK,GL_FILL);
	glEnable(GL_BLEND);

	Render.show_solid();
	if(object->allows_selection() && Render.draw_bounds())
	    render_bounds();

	render_surface();
}

//-------------------------------------------------------------
// Map::tessLevel set geometry (number of vertexes generated)
//-------------------------------------------------------------
int Map::tessLevel(){
	// note: for some reason tesslevel>5 can result in holes
	//  - looks like some vertexes not being produced
	//  - can depend on whether texture, color etc also present (max varying vecs exceeded?)
	tesslevel=tesslevel<1?1:tesslevel;
	tesslevel>maxtesslevel?maxtesslevel:tesslevel;
	return tesslevel;
}

//-------------------------------------------------------------
// Map::tessLevel set geometry (number of vertexes generated)
//-------------------------------------------------------------
int Map::setTessLevel(int n){
	tesslevel=n;
	tesslevel=tesslevel<1?1:tesslevel;
	tesslevel>maxtesslevel?maxtesslevel:tesslevel;
	GLSLMgr::setTessLevel(tesslevel);
	return tesslevel;
}

//-------------------------------------------------------------
// Map::setGeometryDefs #defines for geometry shaders
//-------------------------------------------------------------
bool  Map::setGeometryDefs(){
	if(hasGeometry()){
		sprintf(GLSLMgr::defString+strlen(GLSLMgr::defString),"#define NVALS %d\n",tp->noise.size);
		tp->tnpoint->snoise->initProgram();
		tp->tnpoint->initProgram();
		return true;
	}
	sprintf(GLSLMgr::defString+strlen(GLSLMgr::defString),"#define NVALS 0\n");
	return false;
}

//-------------------------------------------------------------
// Map::setGeometryPrgm set shader for render_ids
//-------------------------------------------------------------
bool  Map::setGeometryPrgm(){
	if(!hasGeometry())
		return false;
	if(tp->tnpoint){
		bool ok=tp->tnpoint->snoise->setProgram();
		if(!ok)
			return false;
		ok=tp->tnpoint->setProgram();
		if(!ok)
			return false;
	}
	//GLSLMgr::setFBORenderPass();
	return true;
}

//-------------------------------------------------------------
// Map::hasGeometry return true if terrain has geometry
//-------------------------------------------------------------
bool  Map::hasGeometry(){
	tp=Td.properties[tid];
	if(!tp)
		return false;
	bool geom=tp->has_geometry() && tp->tnpoint;
	return geom;
}

//-------------------------------------------------------------
// Map::setProgram() set shader program for ids render pass
// - only called for drawing id colors
// - only shader based vertex noise allowed
 //#define USE_SHADER_ONLY_FOR_GEOM // can use plain OGL if no pixel z noise
 #define GEOM_SHADER   // optional add extra vertices
//-------------------------------------------------------------
bool Map::setProgram(){
	if(TheScene->viewobj != object)
		return false;
	tp=Td.properties[tid];
	if(!tp){
		cout<<"Map::setProgram tp=0"<<endl;
		return false;
	}
	GLSLMgr::clrDefString();

	bool geom=tp->has_geometry() && tp->tnpoint;
#ifdef USE_SHADER_ONLY_FOR_GEOM
	if(!Render.geometry() || !tp->has_geometry() || !tp->tnpoint)
		return false;
#endif
	char defs[512]="";

	if(Render.draw_ids())
		sprintf(defs,"#define COLOR\n");
	if(Render.draw_ids() && !geom) // ids from the provoking vertex (shared vertex id pass)
		sprintf(defs+strlen(defs),"#extension GL_EXT_gpu_shader4 : enable\n#define ID_FLAT\n"); // flat varyings
#ifdef GEOM_SHADER
	if(geom){
		GLSLMgr::input_type=GL_TRIANGLES;
		GLSLMgr::output_type=GL_TRIANGLE_STRIP;
		sprintf(defs+strlen(defs),"#define NLIGHTS 0\n");
		tesslevel=tessLevel();
		int dsize=(tesslevel+1)*(tesslevel+2)/2;
		sprintf(defs+strlen(defs),"#define TESSLVL %d\n",tesslevel);
	}
#endif
	GLSLMgr::setDefString(defs);
	setGeometryDefs();

#ifdef GEOM_SHADER
	if(geom){
		GLSLMgr::loadProgram("map.gs.vert","map.frag","map_indexed.geom");
		//GLSLMgr::loadProgram("map_430.vert","map.frag");
	}
	else{
		GLSLMgr::loadProgram("map.vert","map.frag");
	}
#else
	GLSLMgr::loadProgram("map.vert","map.frag");
#endif

	GLhandleARB program=GLSLMgr::programHandle();
	if(!program)
		return false;

	GLSLMgr::setProgram();

	if(hasGeometry() && !setGeometryPrgm()){
		cout <<"Error Setting Map program"<<endl;
	}

	//GLSLMgr::setFBORenderPass();
	GLSLVarMgr vars;
	Point pv=TheScene->xpoint;
	vars.newFloatVec("pv",pv.x,pv.y,pv.z);
	vars.newIntVar("tessLevel",tesslevel);
	vars.newFloatVar("rscale",Rscale);
	vars.newFloatVar("nscale",0.75);
	vars.setProgram(program);
	vars.loadVars();
	TheScene->setProgram();
	set_resolution();
	return true;
}

//-------------------------------------------------------------
// draw_ids() id pass from a vertex buffer (one draw instead of a fan per node)
// - share: one vertex per MapData (see MapNode::IDvertex). Not with GPU
//   geometry, which uses each fan's own NOISE_DP pivot
//-------------------------------------------------------------
static void draw_ids(MapNode *npole,bool share){
	VtxBatch &b=VtxBatch::temp();
	if(!VtxBatch::enabled || TheScene->select_node() || !b.begin_record()){
		npole->render_ids();
		return;
	}
	static bool share_ok=getenv("VTX_NOSHARE")==0;
	share=share && share_ok;
	MapNode::set_id_shared(share);
	npole->render_ids();
	MapNode::set_id_shared(false);
	b.end_record();
	if(share) // flat color from a fan's first vertex: its root
		glProvokingVertex(GL_FIRST_VERTEX_CONVENTION);
	b.draw();
	if(share)
		glProvokingVertex(GL_LAST_VERTEX_CONVENTION);
}

//-------------------------------------------------------------
// Map::render_ids()	render using id psuedo-colors
// note: this call is made for each adapt pass
//-------------------------------------------------------------
void Map::render_ids(bool clear_flags)
{
	GLSLMgr::setFBOReset();
	GLSLMgr::renderToFrameBuffer=false; // divert output to RTT

	GLSLMgr::setFBOWritePass();

	if(clear_flags)
		npole->visit(&MapNode::clr_flags);
	Raster.set_idmode(1);
	int mode=Render.mode();
	Render.show_ids();
	glFlush();

	glPolygonMode(GL_FRONT,GL_FILL);
	glPolygonMode(GL_BACK,GL_FILL);
	glEnable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glDisable(GL_POLYGON_SMOOTH);

	if(frontface==GL_FRONT)
		glCullFace(GL_BACK);
	else if(frontface==GL_BACK)
		glCullFace(GL_FRONT);
	else
		glDisable(GL_CULL_FACE);
	glFrontFace(GL_CW);
	glShadeModel(GL_FLAT);

	texture=0;
	npole->init_render();

	Raster.surface=1; // terrain only
	bool geom=false; // GPU geometry writes its z into the id image alpha
	for(tid=ID0;tid<Td.properties.size;tid++){
		tp=Td.properties[tid];
		Td.tp=tp;
		bool g=setProgram() && hasGeometry();
		if(g)
			geom=true;
	    draw_ids(npole,!g);
	}

	if(S0.get_flag(WATERFLAG)){
		Raster.surface=2;
		tid=WATER;
		tp=Td.properties[tid];
		Td.tp=tp;
		bool g=setProgram() && hasGeometry();
		if(g)
			geom=true;
		draw_ids(npole,!g);
    }
    tid=0;
	Raster.read_ids(geom);
	Raster.set_idmode(0);
	Render.set_mode(mode);
	Raster.surface=1;

	GLSLMgr::endRender();

}
//-------------------------------------------------------------
// Map::render_shaded()	render map  (shaded mode)
//-------------------------------------------------------------
void Map::render_shaded()
{
	GLSLMgr::beginRender();
	glPushAttrib(GL_CURRENT_BIT);

	if(!Render.lighting() || !lighting)
		glDisable(GL_LIGHTING);
	else
		glEnable(GL_LIGHTING);

	if(Render.smooth_shading())
		glShadeModel(GL_SMOOTH);
	else
		glShadeModel(GL_FLAT);

	if(Raster.lines()){
		glPolygonMode(GL_FRONT,GL_LINE);
		glPolygonMode(GL_BACK,GL_LINE);
	}
	else{
		glPolygonMode(GL_FRONT,GL_FILL);
		glPolygonMode(GL_BACK,GL_FILL);
	}
	glDisable(GL_BLEND);

	if(object->allows_selection() && Render.draw_bounds())
	    render_bounds();
	Render.show_shaded();

	glColor4d(1,1,1,1);

	Raster.surface=1;
    Raster.set_all();
	set_textures(1);

	npole->init_render();
	Lights.setAmbient(Td.ambient);
	Lights.setDiffuse(Td.diffuse);
	
    bool viewobj_surface=(object==TheScene->viewobj && TheScene->viewtype==SURFACE);
	bool viewobj_orbital=(object==TheScene->viewobj && TheScene->viewtype!=SURFACE);
	bool show_water=waterpass() &&  Render.show_water() && (viewobj_orbital || Raster.show_water());

	if(!waterpass() || !Raster.show_water() || !Render.show_water()){
		if(viewobj_surface)
			get_surface_data();

		for(int i=0;i<tids-1;i++){
			tid=i+ID0;
			tp=Td.properties[tid];
			Td.tp=tp;

			if(!tp)
				continue;
			total_tpasses++;
			if(!visid(tid))
				continue;

			texpass=0;
			double shine=Td.shine;
			Color specular=Td.specular;
			Lights.mixSpecular(specular);

			Lights.setShininess(shine*tp->shine);
			specular.set_alpha(specular.alpha()*tp->albedo);
			Lights.mixSpecular(specular);
			if(tp->glow.alpha())
				Lights.setEmission(tp->glow);
			else
				Lights.setEmission(Td.emission);
			glColor4d(tp->color.red(),tp->color.green(),tp->color.blue(),tp->color.alpha());
 
			if(!object->setProgram())
				continue;
			texture=0;
			total_rpasses++;

			if(render_triangles()){
				RENDER_TRIANGLES(SHADER_LISTS,tid);
			}
			else {
				RENDERLIST(SHADER_LISTS,tid,render);
			}
#ifdef DEBUG_RENDER
		    cout <<"Map::render_shaded - LAND "<<object->name()<<" tid:"<<tid<<":"<<tids-1<<endl;
#endif   
		    if(viewobj_surface){
		    	render_objects(tp->Rocks);
		    	render_objects(tp->Plants); // if plants are global all layers get them
		    	render_objects(tp->Sprites);
		    }
			GLSLMgr::setTessLevel(tesslevel);
			Render.show_shaded();
			reset_texs();
		}
	}
	// for surface views the viewobj (only) uses an effects shader to render water
	if(show_water){
		tid=WATER;
		tp=Td.properties[tid];
		Td.tp=tp;
		Raster.surface=2;
		//Lights.setSpecular(1);
		if(Raster.frozen){
			Lights.setSpecular(Raster.ice_specular);
			Lights.setShininess(Raster.ice_shine);
		}
		else{
			Lights.setSpecular(Raster.water_specular);
			Lights.setShininess(Raster.water_shine);
		}

		TerrainData::tp->set_color(true);
		object->setProgram();
		texture=0;
		total_rpasses++;
		npole->init_render();
		set_colors(1);
		set_textures(0);
		if(render_triangles()){
			RENDER_TRIANGLES(SHADER_LISTS,tid);
		}
		else {
		    RENDERLIST(SHADER_LISTS,tid,render);
		}

#ifdef DEBUG_RENDER
		cout <<" Map::render_shaded - WATER "<<object->name()<<endl;
#endif
		Render.show_shaded();
		Raster.surface=1;
	}
	render_objects(Td.Rocks);
	render_objects(Td.Plants);
	render_objects(Td.Sprites);
	set_textures(0);
	Render.show_shaded();
	GLSLMgr::endRender();
	glPopAttrib();
}

//-------------------------------------------------------------
// Map::render_objects() render placements that are not just terrain modifiers
// - terrain modifiers: Craters, Rocks(2d) - not processed here
// - objects: Plants, Sprites, Rocks(3d)
//-------------------------------------------------------------
void  Map::render_objects(PlaceObjMgr &mgr){
	if(!mgr.objects() || TheScene->viewobj!=object || TheScene->viewtype==ORBITAL){
		//mgr.free();
		return;
	}
	if(TheScene->select_mode())
		return;
	
	bool moved=TheScene->moved() || TheScene->changed_detail();
	//cout<<"Map::render_objects moved="<<moved<<" shadow:"<<TheScene->shadows_mode()<<endl;
	double d0=clock();
	if(!moved){
		mgr.render();	 // create and/or render PlaceObj vertex array
#ifdef PRINT_PLACEMENT_TIMING
		double d1=clock();
		cout<<mgr.name()<<" TID:"<<Td.tp->id<<" Objects:"<<mgr.objects()<<" Placements:"<<mgr.placements()
				<<" times "
				<<" render:"<<1000*(d1-d0)/CLOCKS_PER_SEC
				<<" ms"<<endl;
#endif
		return;
	}
	MaxHt=TheMap->hmax/Rscale;
	MinHt=TheMap->hmin/Rscale;	

	int mode=CurrentScope->passmode();
	int n=node_data_list.size();
	int sid=mgr.layer();
	int type=mgr.type();
	
	CurrentScope->set_spass();
	mgr.free();
	// fresh placement state for this layer's eval pass: only the per pass
	// state is cleared (reset_pass()); placements are kept (rebuilding them
	// all cost seconds per frame with small 3D rocks, and freeing on every
	// detail change rebuilt them several times while the first view
	// built). Edits that change placements free the table (Scene::rebuild()
	// via VtxTabsMgr::invalidateObject()), and it's freed here when it gets
	// too big (it grows as the view moves over new terrain)
	const long long MAX_PLACEMENTS=4000000;
	if(PlacementMgr::entries>MAX_PLACEMENTS)
		PlacementMgr::free_htable();
	else
		PlacementMgr::reset_pass();
	double d1=clock();
	int j=0;
	for(int i=0;i<n;i++){
	   const SurfacePoint& sp = node_data_list[i];
		// filtering
	    if(type!=MCROCKS && sp.rock){
			j++;
			continue;
	    }
		if(sid > 0 && sp.layerId != sid) {
			j++;
			continue;
		}
		sp.setGlobals();
		mgr.eval(); // populate hash table with Placements (make)
	}
	double d2=clock();
	mgr.collect(); // collect placements into PlaceData data (make)

	double d3=clock();
	mgr.render();	 // create and/or render PlaceObj vertex array	
	
	CurrentScope->set_passmode(mode);

	double d4=clock();
#ifdef PRINT_PLACEMENT_TIMING
	cout<<mgr.name()<<" TID:"<<Td.tp->id<<" Objects:"<<mgr.objects()<<" Placements:"<<mgr.placements()<<" SurfacePoint processed:"<<n-j<<" rejected:"<<j
			<<" times"
			<<" reset:"<< 1000*(d1-d0)/CLOCKS_PER_SEC
			<<" eval:"<< 1000*(d2-d1)/CLOCKS_PER_SEC
			<<" collect:"<<1000*(d3-d2)/CLOCKS_PER_SEC
			<<" render:"<<1000*(d4-d3)/CLOCKS_PER_SEC
			<<" total:"<<1000*(d4-d0)/CLOCKS_PER_SEC
			<<" ms"<<endl;
#endif

}

//-------------------------------------------------------------
// Map::render_water()	render water (surface mode)
//-------------------------------------------------------------
void Map::render_water(){
	Raster.surface=2;
	total_tpasses++;

	Lights.setSpecular(Raster.water_specular);
	Lights.setShininess(Raster.water_shine);
	if(Render.water_lines()){
		glPolygonMode(GL_FRONT,GL_LINE);
		glPolygonMode(GL_BACK,GL_LINE);
	}
	npole->init_render();
	texture=0;
	set_colors(1);
	set_textures(0);

	texpass=0;
	total_rpasses++;
	npole->render();
}

//-------------------------------------------------------------
// Map::render_surface()	render map  (surface mode)
//-------------------------------------------------------------
void Map::render_surface()
{
	render_texs();
	if(Render.bumps() && visbumps())
		render_bumps();
	if(waterpass() && Render.show_water())
		render_water();
	Raster.surface=1;
}

//-------------------------------------------------------------
// Map::render_texs()	render textures and colors (surface mode)
//-------------------------------------------------------------
void Map::render_texs(){
	glColor4d(1,1,1,1);

	Raster.surface=1;
    Raster.set_all();

	npole->init_render();

    double shine=Td.shine;
	Color emission=Td.emission;

    Lights.setAmbient(Td.ambient);
	for(tid=ID0;tid<tids;tid++){
		tp=Td.properties[tid];
		Td.tp=tp;
	    if(!visid(tid))
	        continue;
		total_tpasses++;
		set_colors(1);
        texpass=0;
 		glDisable(GL_TEXTURE_1D);
		glDisable(GL_TEXTURE_2D);

		Lights.setShininess(shine*tp->shine);
		Color specular=Td.specular;
		specular.set_alpha(specular.alpha()*tp->albedo);
		Lights.mixSpecular(specular);

		Lights.mixDiffuse(Td.diffuse);
		double emission_value=tp->glow.alpha();
		if(emission_value)
			Lights.setEmission(tp->glow);
		else
			Lights.setEmission(emission);

		int stexs=tp->textures.size;
		texture=stexs?tp->textures[0]:0;

		// if first texture has alpha<1 need separate pass for color
		// otherwise object will be transparant

		int aflag=texture && texture->alpha_image() && !transparant();

        //cout<<" Map::render_texs:"<<stexs<<endl;

		if(aflag || Render.colors())
			set_textures(0);
		else
			set_textures(Render.textures());

		if(!aflag && textures() && texture && Render.textures()){
			total_rpasses++;
		    texture->begin();
			npole->render();
		}
		else{
			set_textures(0);
			total_rpasses++;
			npole->render();
		}
		set_colors(0);

		if(!Render.textures()|| !stexs)
		    continue;
		set_textures(1);
		int n=aflag?0:1;
		for(texpass=n;texpass<stexs;texpass++){
			texture=tp->textures[texpass];
			if(!texture->tex_active)
				continue;
			double scale=texture->scale;
			for(int i=0;i<(int)texture->orders;i++){
				texture->begin();
				total_rpasses++;
				npole->render();
				texture->scale*=texture->orders_delta;
			}
			texture->scale=scale;
		}
		reset_texs();
	}
}

static void collect_nodes(MapNode *n){
	if(!n->visible() && !n->partvis())
	   return;
	Map::node_list.push_back(n);

}
int Map::get_nodes(){
	node_list.clear();
    visit(collect_nodes);
    return node_list.size();
}

//-------------------------------------------------------------
// Map::()	collect all visible surface nodes
//-------------------------------------------------------------
static void collect_surface_data(MapNode *n)
{
    MapData *d = &n->data;
    if(!n->visible() && !n->partvis())
    	return;
    if(d->water() && !d->rock())
    	return;
    d = d->surface1();
	SurfacePoint sp;
	sp.worldPos = d->point();  // in eye space
	sp.theta = d->theta();
	sp.phi = d->phi();
	sp.height = d->Ht();
	sp.density = d->density();
	sp.hardness = d->hardness();
	sp.slope = n->slope();
	sp.rock=d->rock();
	
	double dist=sp.worldPos.length()/FEET; // distance from eye
			
	sp.layerId = d->type();  // Terrain layer id
	node_data_list.push_back(sp);  // Changed from .add()
    
}
int Map::get_surface_data(){
	node_data_list.clear();
	if(!Td.pids)
		return 0;
	TheMap = this;
	double d0=clock();
	npole->visit(&collect_surface_data);
	double d1=clock();
#ifdef DEBUG_GETNODES	
	std::cout  << "get_mapnodes placements:"<<Td.pids
			<< " Collected " << node_data_list.size()  
		    <<" points time:"<< 1000*(d1-d0)/CLOCKS_PER_SEC <<" ms"<<endl;
#endif
	return node_data_list.size();
}

void SurfacePoint::setGlobals() const {
	extern double Slope, Theta, Phi, Height, Density, Hardness;
	extern Point MapPt;
	extern double MaxHt, MinHt;

	MapPt = worldPos; // eye space
	Theta = theta;
	Phi = phi;
	Slope = slope;
	Height = height;
	Density = density;
	Hardness = hardness;

	Point worldPos = MapPt + TheScene->xpoint;
	double r = worldPos.length();
	Point normalizedPos = worldPos * (0.5 / r);	    
	Point noisePos = normalizedPos + Point(0.5, 0.5, 0.5);
	    
	TheNoise.set(noisePos);
}

//-------------------------------------------------------------
// Map::render_bumps()	render bumpmaps (non-shader mode)
//-------------------------------------------------------------
void Map::render_bumps(){

	Raster.surface=1;
    Raster.set_all();

	npole->init_render();

 	glDisable(GL_TEXTURE_1D);
	glDisable(GL_TEXTURE_2D);

	// apply bumpmap textures

    Raster.set_all();
	//Raster.set_draw_nvis(1);
	int rsave=Render.mode();

	Render.show_raster();
	TheScene->set_buffers_mode();

	glAccum(GL_LOAD,0.5f);

	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_TEXTURE_1D);
	glDisable(GL_BLEND);

	set_textures(1);
	set_colors(0);
	set_lighting(0);
	glColor4d(1,1,1,1);

	Raster.set_render_type(BUMPS);
	Raster.set_bumps(1);
	Raster.surface=1;
	npole->init_render();

    //Raster.set_draw_nvis(1);

	for(tid=ID0;tid<tids;tid++){
		tp=Td.properties[tid];
		Td.tp=tp;
		if(!visid(tid))
			continue;
		total_tpasses++;
		for(texpass=0;texpass<tp->textures.size;texpass++){
			texture=tp->textures[texpass];
			if(!texture->bump_active)
				continue;
			double scale=texture->scale;
			for(int i=0;i<(int)texture->orders;i++){
				texture->begin();

				// render bump texture (unshifted)

				Raster.bmppass=1;
				total_rpasses++;
				npole->render();

				glAccum(GL_ACCUM,(float)(texture->bumpamp*Raster.bump_ampl));

				// render bump texture (shifted)

				Raster.bmppass=2;
				total_rpasses++;
				npole->render();
				glAccum(GL_ACCUM,(float)(-texture->bumpamp*Raster.bump_ampl));
				texture->scale*=texture->orders_delta;
			}
			texture->scale=scale;
		}
	}
	Raster.set_bumps(0);
	glAccum(GL_RETURN,2.0f);

	Raster.bmppass=0;
	Raster.set_render_type(0);

	Render.set_mode(rsave);
	TheScene->set_render_mode();
	//Raster.set_draw_nvis(0);

	if(Render.lighting() && lighting)
		glEnable(GL_LIGHTING);

	if(Render.smooth_shading())
		glShadeModel(GL_SMOOTH);
	else
		glShadeModel(GL_FLAT);

	glEnable(GL_BLEND);
}

//-------------------------------------------------------------
// Map::render_refs()	draw meridian reference lines
//-------------------------------------------------------------
void Map::render_refs()
{
	MapNode *node;
	glDisable(GL_LIGHTING);

	node=npole->locate(0.0,0.0);

	// north longitude: theta=0 to theta=180 (blue)

	glColor3d(0,0,1);
	glLineWidth(2.0f);
	glBegin(GL_LINE_LOOP);

	while(node->unode){
		node->vertex();
		node=node->unode;
	}

	node=npole->locate(180.0,0.0);
	while(node->unode){
		node->vertex();
		node=node->unode;
	}
	glEnd();

	// north longitude: theta=0 to theta=180 (gray)

	node=npole->locate(0.0,0.0);

	glColor3d(0.5,0.5,0.5);
	glLineWidth(2.0f);
	glBegin(GL_LINE_LOOP);

	while(node->dnode){
		node->vertex();
		node=node->dnode;
	}

	node=npole->locate(180.0,0.0);
	while(node->dnode){
		node->vertex();
		node=node->dnode;
	}
	glEnd();


	// latitude: equator  theta=0 to 180 (red)
	node=npole->locate(0.0,0.0);
	glBegin(GL_LINE_LOOP);
	glColor3d(1,0,0);
	node->vertex();
	node=node->rnode;
	while(node&& node->theta() <180.0){
		node->vertex();
		node=node->rnode;
	}
	// latitude: equator  theta=180 to 0 (yellow)
	glColor3d(1,1,0);
	while(node&& node->theta() >0.0){
		node->vertex();
		node=node->rnode;
	}
	glEnd();

	node=npole->locate(0.0,0.0);
	glColor3d(1,1,1);
	glDisable(GL_POINT_SMOOTH);

	glPointSize(4.0f);
	glBegin(GL_POINTS);
	node->vertex();
	glEnd();
	glLineWidth(1.0f);
	glPointSize(1.0f);
}

//-------------------------------------------------------------
// Map::render_bounds()	draw bounds box
//-------------------------------------------------------------
void Map::render_bounds()
{
	GLboolean lflag;
	Point p,p1,p2;

	Point *box;
	if(!vbounds.valid())
	    return;

	box=rbounds.box();
	
	glGetBooleanv(GL_LIGHTING,&lflag);
	glDisable(GL_LIGHTING);

	glLineWidth(2.0f);
	glColor4d(0,0,1,1);

	// draw bottom of box

	glBegin(GL_LINE_LOOP);

	glVertex3dv((double*)(box+0));
	glVertex3dv((double*)(box+1));
	glVertex3dv((double*)(box+2));
	glVertex3dv((double*)(box+3));
	glEnd();

	// draw top of box

	glColor4d(1,0,0,1);

	glBegin(GL_LINE_LOOP);

	glVertex3dv((double*)(box+4));
	glVertex3dv((double*)(box+5));
	glVertex3dv((double*)(box+6));
	glVertex3dv((double*)(box+7));
	glEnd();

	// connect top/bottom
	glColor4d(1,0,1,1);

	glBegin(GL_LINES);
	glVertex3dv((double*)(box+0));
	glVertex3dv((double*)(box+4));
	glEnd();


	glBegin(GL_LINES);
	glVertex3dv((double*)(box+1));
	glVertex3dv((double*)(box+5));
	glEnd();

	glBegin(GL_LINES);
	glVertex3dv((double*)(box+2));
	glVertex3dv((double*)(box+6));
	glEnd();

	glBegin(GL_LINES);
	glVertex3dv((double*)(box+3));
	glVertex3dv((double*)(box+7));
	glEnd();

	//glColor4d(0,1,0,1);  // width
	glBegin(GL_LINES);
	glVertex3dv((double*)(box+4));
	glVertex3dv((double*)(box+5));
	glEnd();

	//glColor4d(0,1,1,1); // depth
	glBegin(GL_LINES);
	glVertex3dv((double*)(box+4));
	glVertex3dv((double*)(box+0));
	glEnd();

	glColor4d(0,1,1,1);
	p2=TheScene->epoint;

    p1=TheScene->vcpoint;
   // p2=TheScene->vpoint;

	glBegin(GL_LINES);
	glVertex3dv((double*)(&p1));
	glVertex3dv((double*)(&p2));
	glEnd();

	glLineWidth(1.0f);
	glPointSize(1.0f);
	if(lflag==GL_TRUE)
		glEnable(GL_LIGHTING);
}

//-------------------------------------------------------------
// Map::make_visbox()	set screen bounds to span all visible nodes
//-------------------------------------------------------------
static GLdouble vmat[16];
static GLdouble imat[16];
//-------------------------------------------------------------
static void evalbox(MapNode *n)
{
	if(n->visible()){
		Point pt=n->point();
    	Point p1=pt.mm(vmat);
    	if(p1.z<0){
			TheMap->rbounds.eval(p1);
    	}
    }
}
//-------------------------------------------------------------
void Map::make_visbox()
{
    int i;
    Point *r,*v;
	make_current();
	//vischk();

	if(!bchecked()){
		set_bchecked();

	    // local to eye

		CMmmul(TheScene->lookMatrix,TheScene->viewMatrix,vmat,4);

	    rbounds.reset();
		npole->visit(evalbox);
		
	    r=rbounds.make();

	    if(idtest && TheScene->viewobj==object){
			rbounds.zn=0.1*zn;
			rbounds.zf=1.2*zf;
	    }
	    else{
			rbounds.zn=-rbounds.bmax().z;
			rbounds.zf=-rbounds.bmin().z;
	    }

		// eye to local

	    minv(vmat,imat,4);
	    for(i=0;i<rbounds.size();i++)
		    r[i]=r[i].mm(imat);

		//vbounds.zn=0.5*rbounds.zn;
	    //cout << "rbounds zn:"<<rbounds.zn/FEET<<" zf:"<<rbounds.zf/FEET<<endl;
		//if(TheScene->viewobj==object)
		//    cout << "rbounds.zn:" << rbounds.zn/FEET << " rbounds.zf:"<< rbounds.zf/FEET << " zn:"<<zn/FEET<<" zf:"<<zf/FEET<<endl;
		vbounds.zn=rbounds.zn;
		vbounds.zf=rbounds.zf;
		
		// quick fix for zf clipped by water surface :
		// make sure zf-zn >= max water transparency depth

		double df=(vbounds.zf-rbounds.zn)*Rscale;
		if(waterpass() && df <2000*FEET){
		    double zm=vbounds.zf+(2000*FEET-df);
		    vbounds.zf=zm;
		}
		vbounds.set_valid(1);
	}

	// local to global

	r=rbounds.box();
	v=vbounds.box();
    for(i=0;i<rbounds.size();i++)
        v[i]=r[i].mm(TheScene->viewMatrix);
    
   
}

//-------------------------------------------------------------
// Map::adapt()	adapt map to change of view
//-------------------------------------------------------------

#define ADAPT_NEEDED ( object->force_adapt() \
					|| Adapt.always() \
					|| need_adapt() \
					|| TheScene->view->changed_model() \
					)

// moving: an adapt's change per frame is (created + ADAPT_DEL_WEIGHT x
// deleted nodes) / nodes / frames since the last adapt. Created nodes are
// detail the drawn mesh lacks until the next adapt (visible: the view's
// level of detail lags); deleted ones are detail it keeps too long (only
// drawing time), so they count less. alpine (NORMAL), unweighted: ~0.017
// at 1/4 the default speed, ~0.025 at the default, ~0.065 at 4x, ~0.14 at
// 16x. See View::adapt_tol for how many frames then skip
#define ADAPT_DEL_WEIGHT 0.25

// buffered auto-move: shows a frame from the frame ring if one is due
// (SceneClass.cpp). Called between the adapt stages below
extern void frame_ring_hook();

#define ADAPT_COMPLETE ( converged \
				    || size>Adapt.maxcells()*1000 \
				    || (created<5 && deleted<5 && vnodes>=vmin && mcount>2) \
				    || mcount>max_cycles \
					)

#define ADAPT_CYCLE \
			mcount++; \
			created=mcreated; \
		    deleted=mdeleted; \
			npole->visit(&MapNode::set_tests); \
			cycles++; \
			npole->adapt(); \
			created=mcreated-created; \
			deleted=mdeleted-deleted; \
			pcount++; \
			pcreated+=created; \
			pdeleted+=deleted; \
			if(!converged && (created || deleted) && adapt_osc(size,created,deleted)) { \
				converged=1; \
			} \
			if(!converged && vnodes<vmin && (created || deleted) && !newfile) { \
				if(vnodes==vstable_n) { \
					vstable_cnt++; \
					vstable_smin=size<vstable_smin?size:vstable_smin; \
					vstable_smax=size>vstable_smax?size:vstable_smax; \
				} \
				else { \
					vstable_n=vnodes; \
					vstable_cnt=0; \
					vstable_smin=vstable_smax=size; \
				} \
				if(vstable_cnt>=ADAPT_VSTABLE && vstable_smax-vstable_smin<=ADAPT_VSIZE*size) { \
					converged=1; \
				} \
			} \
			tcount++; \
			tcreated+=created; \
			tdeleted+=deleted; \
			if(created || deleted) {  \
			    clr_vchecked(); \
			    if(vnodes>=vmin) {\
					dc=(double)created/size; \
					dd=(double)deleted/size; \
					if(dc<sfact && dd<sfact) \
					    converged=1; \
				}\
			}\
			else \
				converged=1; \
			if(ADAPT_COMPLETE) \
				break;

void Map::adapt()
{
	int created=0,deleted=0,dv=0;
	int vstable_n=-1,vstable_cnt=0;   // ADAPT_VSTABLE test
	int vstable_smin=0,vstable_smax=0;
	bool newfile=TheScene->changed_file()||TheScene->changed_detail();
	double dc=0,dd=0;
	int converged=1;
	make_current();
	int max_cycles=Adapt.maxcycles();

	// moving: skip adapting some frames. In between, the last mesh is drawn
	// again from the new view point (its cached vertex buffers, moved by the
	// change in eye point - see render_batch). Only when moving is the one
	// reason to adapt. How many frames may skip (skip_left) comes from how
	// much of the mesh the last adapt changed per frame (see the end): the
	// faster the view changes in detail, the fewer skips. A skipped frame
	// sets need_adapt (stale) so a frame that stops moving always adapts.
	// While the view turns (heading, pitch, tilt, bank or view angle
	// changing) at most View::turn_skips frames in a row: a turn brings
	// terrain into view that was off screen at the last adapt (coarse and
	// lit wrong until the next). Turns used to skip none, since alternating
	// fast and slow frames made them jerky, but the frame ring
	// (View::buffered, see SceneClass.cpp) evens that out when auto-moving
	// (VTX_NOSKIPTURN: none, as before). Saving movie frames uses the same
	// settings (max_skips 0: every frame fully adapted, see Scene::set_frame)
	double view[5]={TheScene->heading,TheScene->pitch,TheScene->view_tilt,
		TheScene->view_skew,TheScene->view_angle};
	bool turning=false;
	for(int i=0;i<5;i++){
		if(view[i]!=last_view[i])
			turning=true;
		last_view[i]=view[i];
	}
	static bool skip_ok=getenv("VTX_ADAPTALL")==0;
	static bool noskip_turns=getenv("VTX_NOSKIPTURN")!=0;
	// turns skip only while auto-moving or playing a path: turning with the
	// keys alone adapts every frame (the terrain turned into view is fresh)
	bool auto_motion=TheScene->automv() || TheScene->playing();
	int turn_max=(noskip_turns || !auto_motion)?0:std::min(TheScene->turn_skips,TheScene->skip_max());
	bool skip=skip_ok && npole && VtxBatch::enabled && use_call_lists
		&& TheScene->moved() && (!turning || skipped<turn_max)
		&& !TheScene->changed_detail() && !TheScene->changed_view()
		&& !TheScene->changed_file() && !TheScene->changed_render()
		&& !TheScene->changed_time()
		&& (stale || !need_adapt()) && !Adapt.always() && !object->force_adapt()
		&& object->typeValue()!=ID_SKY
		&& skip_left>0;
	if(skip){
		skip_left--;
		skipped++;
		stale=true;
		set_need_adapt();
	}
	else{
		vbounds.set_valid(0);
		if(!TheScene->moved())
			skip_left=0;
	}
	//if(TheScene->automv())
	//	max_cycles=9;
    if(Adapt.never())
	   return;
	mcreated=mdeleted=mcount=cycles=0;
	bool first_make=false;
	if(!npole){
		first_make=true;
		make();
	}
	if(Adapt.uniform())
		set_grid(Adapt.grid_depth());
	else
		set_grid(0);

	if(!object->local_group()){
	    smax=RT2*2*PI*radius;
	    smin=smax/4;
	}
	else{
	    smax=RT2*2*PI*radius/8;
	    smin=smax/4;
	}

    int vmin=TheScene->viewobj==object?32:0;

    idtest=false;
	if(TheScene->viewobj==object && Adapt.overlap_test())
		set_idmap(1);
	else
		set_idmap(0);
	idtest=idmap();
	//double sfact=0.3*object->resolution()*TheScene->cellsize;
	double sfact=conv()*Adapt.conv()*0.5*sqrt(object->resolution()*TheScene->cellsize);
	if(TheScene->changed_file()||TheScene->changed_detail()){
		sfact*=0.5;
		max_cycles*=2;
		//cout<<"new file"<<endl;
	}
	if(!skip && (ADAPT_NEEDED
			|| TheScene->changed_render()
	        || object->typeValue()==ID_SKY
			//|| (TheScene->changed_time() && (object->typeValue()==ID_CLOUD || TheScene->viewtype==ORBITAL))
			|| (TheScene->changed_time() && (object!=TheScene->viewobj))
			)){
		clearLists();
	}
	//if(!test2)
	if(!skip && ADAPT_NEEDED) {
		mesh_version++;
		set_end_adapt(0);
		converged=0;
		Raster.set_draw_nvis(1);
		minext=lim;
		set_resolution();
		npole->visit(&MapNode::clr_flags);
		//hmax=-lim;
		//hmin=lim;

		if(TheScene->view->changed_detail())
			npole->visit_all(&MapNode::clr_ccheck);
		clr_vchecked();
		clr_bchecked();
		//Raster.surface=1;
		reset();
		adapt_osc_reset();
		while(1){
			if(!fixed_grid()){
			    int vn=vnodes;
			    if(idtest)
			    	glClear(GL_DEPTH_BUFFER_BIT);
			    vischk(idtest);
			    frame_ring_hook();   // show a buffered frame if one is due (SceneClass.cpp)
				dv=vnodes-vn;
				dv=dv<0?-dv:dv;
				npole->visit(&MapNode::sizechk);
				npole->visit(&MapNode::balance);
			}

			ADAPT_CYCLE; // squares pass
			ADAPT_CYCLE; // diamonds pass
			frame_ring_hook();

			if(Adapt.show_steps())
			    break;
		}
		if(visids()){
			idtest=true;
			clr_vchecked();
		}
		// An unconverged map asks for another frame (need_adapt, then
		// Adapt.more_cycles -> moved(), which re-runs this). Some maps never
		// converge (e.g. at BEST in a large window: more cells than the
		// cycle budget settles, without a repeating pattern for adapt_osc to
		// catch), so that became an endless Adapting/Rendering loop that
		// blocked saving an image. Allow ADAPT_RETRY_FRAMES such frames in a
		// row, then accept the map as it is; a real change (eye moved,
		// detail, render or file) starts the count again.
		if(TheScene->changed_position() || TheScene->changed_detail()
				|| TheScene->changed_render() || TheScene->changed_file())
			retry_frames=0;
		if(!converged){
			if(++retry_frames>ADAPT_RETRY_FRAMES){
				converged=1;
				cout<<"Map::adapt: not converged after "<<ADAPT_RETRY_FRAMES
					<<" frames, stopped ("<<object->name()<<")"<<endl;
			}
		}
		else
			retry_frames=0;
		if(!converged)
		    set_need_adapt();
		else
		    clr_need_adapt();
		set_end_adapt(1);
	    if(idtest)
	    	glClear(GL_DEPTH_BUFFER_BIT);

		vischk(idtest);
        if(!Adapt.edges() || !idtest)
		    npole->visit(&MapNode::pvischk);
		// TODO: read depth buffer and find zn, zf
        if(idtest && object==TheScene->viewobj){
        	find_limits();
        }
		if(object->allows_selection()||idtest){
			make_visbox();
		}
		Raster.set_draw_nvis(0);
		get_info();

		if(make_lists() || render_triangles()|| Render.avenorms())
			make_triangle_lists();
		else {
			triangles.free();
		}
		// (not between the vischk above and here: find_limits reads its depth)
		frame_ring_hook();
	}
	if(!skip && mcount>0){
		// skips for the next frames: from the share of the mesh this adapt
		// changed, per frame since the last adapt (the skipped frames' moves
		// add up in it). The mesh may lag the view by adapt_tol before it
		// is adapted again: n skips let n+1 frames of change add up, so
		// n=tol/r-1 (tol 0.15: 2 skips at r 0.05, 1 at 0.075, 0 at 0.15),
		// at most max_skips
		double r=size>0?(mcreated+ADAPT_DEL_WEIGHT*mdeleted)/size/(skipped+1):1;
		skip_left=0;
		if(TheScene->moved()){   // (turns: also limited by turn_skips, above)
			double tol=TheScene->adapt_tol;
			int smax=TheScene->skip_max();   // (0: Skip unchecked)
			double n=r>0?floor(tol/r)-1:smax;
			skip_left=(int)clamp(n,0,smax);
		}
		skipped=0;
		stale=false;
	}
	// (not for a skipped frame's need_adapt (stale): that set moved() for
	// the next frame, which skipped again and so on - the scene kept
	// "moving", and re-adapting every third frame, with the view still.
	// need_adapt alone makes the next adapt run once the view stops: the
	// settle frames after a move call adapt)
	if(need_adapt() && !stale)
		Adapt.set_more_cycles(1);
	if(TheScene->viewobj==object){
		TheScene->cycles+=mcount;
		TheScene->cycles=mcount;
		Raster.set_waterpass(waterpass() && Render.show_water());
		Raster.set_fogpass(fog());
		VisMap=this;
		VisPoint=TheScene->xpoint;
	}
	if(Render.display(MAPINFO) || Render.display(NODEINFO)){
		mcycles=mcount;
		map_nodes=map_vnodes=map_pvnodes=map_nvnodes=0;
		npole->visit(map_info);
		total_links+=links;
		if(Render.display(MAPINFO))
			map_string(this);
	}
	if(object==TheScene->viewobj && Render.display(TRNINFO)){
		show_terrain_info();
	}
	if(first_make){
		first_make=false;
	}
	//find_limits();
}

//-------------------------------------------------------------
// Map::find_limits()	get ht min and max
//-------------------------------------------------------------
void Map::find_limits(){
	TheMap=this;
	hrange=0;
	hmax=zf=-lim;
	hmin=zn=lim;
	Raster.getIDLimits(zn, zf,hmin, hmax);
	hrange=hmax-hmin;
	MinHt=hmin;
	MaxHt=hmax;

   //cout <<"Map::find_limits() minht:"<<hmin/FEET<<" maxht:"<<hmax/FEET<<" zn:"<<zn/FEET<<" zf:"<<zf/FEET<<" ft ratio:"<<zf/zn<<endl;
}
//-------------------------------------------------------------
// Map::vischk()	test all nodes for visibility
//-------------------------------------------------------------
void Map::vischk(bool idtest)
{
	if(vchecked())
		return;

	vnodes=0;
	if(idtest){
		// Sky view (reflections, see Scene::render_skyview): terrain above
		// the top of the screen is "not visible" to the normal id pass, so
		// it would be culled (nodraw) and left at hidden detail, leaving
		// holes in the sky view. Run a second id pass with the sky view
		// projection and make those nodes visible too. It goes first so the
		// id table and id image left behind (used for picking) are the
		// normal view's.
		std::vector<MapNode*> skyvis;
		bool skypass=object==TheScene->viewobj && Raster.skyview_ids
			&& S0.get_flag(WATERFLAG)
			&& Raster.skyview_wanted() && Raster.skyview_water()
			&& Raster.update_skyview();
		if(skypass){
			glClear(GL_COLOR_BUFFER_BIT);
			Raster.reset_idtbl();
			TheScene->set_sky_projection(true);
			render_ids(true);
			Raster.getVisibleIDs(skyvis);
			TheScene->set_sky_projection(false);
		}
		glClear(GL_COLOR_BUFFER_BIT);
	    Raster.reset_idtbl();
		render_ids(!skypass);
		Raster.setVisibleIDs();
		for(size_t i=0;i<skyvis.size();i++){
			if(!skyvis[i]->visible()){
				skyvis[i]->clr_masked();
				vnodes++;
			}
		}
    	if(Adapt.edges())
			npole->visit(&MapNode::pvischk);
	}
	else{
		npole->visit(&MapNode::vischk);
	}
	set_vchecked();
	clr_bchecked();
}

//-------------------------------------------------------------
// Map::makenode()	node generation factory method
//-------------------------------------------------------------
MapNode *Map::makenode(MapNode *parent, uint t, uint p)
{
	MapNode *a;
	TheMap=this;
	int lvl=parent?parent->elevel():0;
	Td.init();
	Td.p=Point(lp.theta(t),lp.phi(p),1);
	Td.c=object->color();
	Td.level=lvl;

	if(!parent){
		mdcnt=rccnt=0;
	    for(int i=0;i<MAX_NDATA;i++)
	    	mapdata[i]=0;
	}
	else if(object==TheScene->viewobj){
		parent->setSurface();
	}

	last=parent;
	a=new MapNode(parent, t, p); // no neighbors yet so can't determine slope
	Td.clr_flag(FNOREC);
	
	object->set_surface(Td); // calls Terrain eval() -> S0.p;
	a->data.init_terrain_data(Td,0); // set Ht(),phi(),theta() _point
	
	if(Td.get_flag(HIDDEN))
	    a->set_hidden(1);
	if(Adapt.recalc()&&!Td.get_flag(FNOREC))
		a->set_need_recalc(1);
	return a;
}

MapNode *Map::makenode(MapNode *parent, double t, double p)
{
	return makenode(parent,lp.ltheta(t),lp.lphi(p));
}

//-------------------------------------------------------------
// Map::point()	return rectangular point from theta,phi,height
//-------------------------------------------------------------
Point  Map::point(double t, double p, double r)
{
    if(symmetry==1)
		return Point(t,p,radius+radius*hscale*r).rectangular();
    Point pt=Point(t,p,radius+radius*hscale*r).rectangular();
    pt.y*=symmetry;
	return pt;
}

//-------------------------------------------------------------
// Map::set_resolution() adjust cell size
//-------------------------------------------------------------
void  Map::set_resolution()
{
    double d=rampstep(0,90,fabs(TheScene->view_tilt),1,0.5);
    double dp=-1;
    if(object->offscreen())
        d=4;
    else if(object->outside()){
    	Point p=TheScene->cpoint-TheScene->epoint;
    	Point v=object->point-TheScene->epoint;
    	dp=v.dot(p)/p.length()/v.length();
    	d=rampstep(0,1,fabs(dp),1,0.5);
 	}
	resolution=d*TheScene->resolution*TheScene->cellsize*object->resolution();
}


//-------------------------------------------------------------
// Map::get_info() get visibility, texture etc. info from node tree
//-------------------------------------------------------------
static int eflag=0;

static void node_info(MapNode *n)
{
	MapData *d=&n->data;

	int wflag=0;
	if(d->water()){
	    wflag=1;
	    d=d->data2();
	}

	eflag=0;
	if(!Raster.draw_nvis() && !n->partvis() && !n->visible())
	    return;

	if(wflag){
	    TheMap->set_waterpass(1);
		TheMap->idcnts[WATER]++;
	}
	int lid=d->dtype();
	TheMap->idcnts[lid]++;

	if(lid+1>TheMap->tids)
		TheMap->tids=lid+1;

	if(n->fog())
		TheMap->set_fog(1);

	if(d->textures())
		TheMap->set_vistexs(1);
	if(d->bumpmaps())
		TheMap->set_visbumps(1);
}

void  Map::get_info()
{
	int i;
	set_waterpass(0);
	set_fog(0);
	set_visbumps(0);
	set_vistexs(0);
	
	Raster.set_placed(0);

	for(i=0;i<Td.properties.size;i++){
		idcnts[i]=0;
		if(Td.properties[i]->has_placed())
			Raster.set_placed(1);			
	}
	vnodes=0;
	tids=0;
	npole->visit(node_info);
#ifdef DEBUG_INFO
	for(i=0;i<tids;i++){
	    if(idcnts[i]!=0)
	    	printf("%-8s %4d %4d\n",object->name(),i,idcnts[i]);
	}
#endif
}
//-------------------------------------------------------------
// Map::visid() return true if id is visible
//-------------------------------------------------------------
int Map::visid(int lid)
{
	return idcnts[lid]?1:0;
}

//=============================================================
// Triangle lists
// Applications
//   1. average normals
//   2. depth sorted vertexes
//=============================================================

int Map::render_triangles()  {
	return (render_lists() && TheScene->viewobj==object && Render.avenorms())?1:0;
}

#define WATER_AVES
#ifdef WATER_AVES
#define TID_START (TheMap->waterpass()?WATER:ID0)
#else
#define TID_START ID0
#endif

inline void validate_norm(MapData *nd){
	MapData *d=nd->get_surface(TheMap->tid);
	if(d)
		d->validate_normal();
}
static void validate_norms(MapNode *n){
	if(n->cdata)
		validate_norm(n->cdata);
	validate_norm(&n->data);
}
inline void invalidate_norm(MapData *nd){
	MapData *d=nd->get_surface(TheMap->tid);
	if(d)
		d->invalidate_normal();
}
int tct=0;
static void invalidate_norms(MapNode *n){
	if(n->cdata)
		invalidate_norm(n->cdata);
	invalidate_norm(&n->data);
}

//-------------------------------------------------------------
// Map::invalidate_normals() invalidate normals
//-------------------------------------------------------------
void Map::invalidate_normals(){
	set_leaf_cycle(0);
	for (tid = TID_START; tid < tids; tid++) {
		npole->visit(invalidate_norms);
	}
}

//-------------------------------------------------------------
// Map::validate_normals() validate normals
//-------------------------------------------------------------
void Map::validate_normals(){
	set_leaf_cycle(0);
	for (tid = TID_START; tid < tids; tid++) {
		npole->visit(validate_norms);
	}
}
static MapData *tpiv;
static MapNode *tnode;
static MapData *t1;
static MapData *t2;

// normals only (no list wanted): add each triangle's normal to its vertexes
// as it's found instead of making a Triangle for it (same order, same sums)
static bool tri_normals_only=false;
static void add_normals(MapData *a,MapData *b,MapData *c){
	MapNode *n=MapNode::TheNode;  // visibility as Triangle::Triangle sets it
	if(n && n->nodraw() && !n->margin() && a->X()==0 && a->Y()==0)
		return;
	Point p = a->point();
	Point norm = p.normal(b->point(), c->point());
	a->add_normal(norm);
	c->add_normal(norm);
	b->add_normal(norm);
}

static void add_triangle(MapData *nd){
	MapData *d=nd->get_surface(TheMap->tid);
	if(!d){
		return;
	}
	switch(vcount){
	case 0:
		tpiv=d;
		break;
	case 1:
		if(d==tpiv){
			return;
		}
		t1=d;
		break;
	default:
		if(d==tpiv || d==t1){
			return;
		}
		t2=t1;
		t1=d;
		if(!tpiv->hidden() && !t2->hidden() && !t1->hidden()){
			if(tri_normals_only)
				add_normals(tpiv,t2,t1);
			else
				TheMap->triangle_list.add(new Triangle(tpiv,t2,t1));
		}
		break;
	}
	vcount++;
}

static void add_triangles(MapNode *n){
	MapNode::TheNode=n;
	vcount=0;
	t1=t2=0;
	tpiv=0;
//	if(!n->visible()&& !n->partvis()){
//		return;
//	}

	n->visit_cycle(add_triangle);
}

//-------------------------------------------------------------
// Map::make_triangle_lists() set normals
//-------------------------------------------------------------
void Map::make_triangle_lists() {

	TheMap = this;
	Triangle *triangle;
#if DEBUG_TRIANGLES >0
	double d0=clock();
#endif
	if(Render.avenorms())
		invalidate_normals();

	// only averaging normals (the list isn't sorted or drawn): no list
	if(Render.avenorms() && !sort() && !make_lists() && !render_triangles()){
		triangles.free();
		// not free(): triangle_list is shared by all maps, and another map's
		// triangles (sorted, e.g. 3d clouds) may own what it still holds -
		// deleting them left that map with dangling pointers (crash drawing
		// cloud sprites, then a double delete). Nothing is added below
		triangle_list.reset();
		set_leaf_cycle(1);
		tri_normals_only=true;
		for (tid = TID_START; tid < tids; tid++)
			npole->visit_all(add_triangles);
		tri_normals_only=false;
		set_leaf_cycle(0);
		validate_normals();
		return;
	}

	set_leaf_cycle(1);
	triangles.free();
	triangle_list.reset();
	for (tid = TID_START; tid < tids; tid++) {
#if DEBUG_TRIANGLES >2
		int old_cnt=triangle_list.size;
		npole->visit_all(add_triangles);
		int new_cnt=triangle_list.size;
		cout << "Triangles added type:"<< tid << "="<<new_cnt-old_cnt<< endl;
#else
		npole->visit_all(add_triangles);
#endif
	}
	set_leaf_cycle(0);

#if DEBUG_TRIANGLES >1
	double d1=clock();
#endif
	triangle_list.ss();
	if(sort()){
	   triangles.set(triangle_list); // copy pointers to array
	   triangles.sort();
#if DEBUG_TRIANGLES >1
	   double d2=(double)clock();
	   cout << "Map::sort :"<< (double)1000.0*(d2 - d1)/CLOCKS_PER_SEC<< endl;
#endif
	}
	else if(render_triangles())
		triangles.set(triangle_list); // copy pointers to array
	if(Render.avenorms()){
#if DEBUG_TRIANGLES >1
		double d2=clock();
#endif
		triangle_list.ss();
		while ((triangle = triangle_list++)) {
			if(!triangle->visible)
				continue;
			Point c = triangle->d1->point();
			Point norm = c.normal(triangle->d2->point(), triangle->d3->point());
			triangle->d1->add_normal(norm);
			triangle->d3->add_normal(norm);
			triangle->d2->add_normal(norm);
		}
		validate_normals();
#if DEBUG_TRIANGLES >1
		double del1=(double)d1-d0;
		double del2=(double)clock()-d2;
		cout << "Map::ave_normals:"<< 1000.0*(del1+del2)/CLOCKS_PER_SEC << " ms n:"<< triangle_list.size << endl;
#endif
	}
	triangle_list.ss();
	if(!make_lists()&& !render_triangles())
		triangle_list.free();
#if DEBUG_TRIANGLES >0
	if(TheScene->viewobj==object){
	cout << "Map::triangles overhead:"<< 1000.0*(clock()-d0)/CLOCKS_PER_SEC << " ms"<< endl;
	}
#endif

}

//-------------------------------------------------------------
// Map::render_triangles() render using triangle lists
//-------------------------------------------------------------
void Map::render_triangle_list() {
	int n=triangles.size;
#if DEBUG_TRIANGLES >0
	double d0=clock();
#endif
	vbBegin(GL_TRIANGLES);
	if(render_ftob()){
		for(int i=0;i<n;i++){
			Triangle *triangle=triangles[i];
			if(triangle->type!=tid)
				continue;
			if(DRAW_VIS && !triangle->visible)
				continue;
			triangle->init();
			(npole->*MapNode::Cstart)(triangle->d1);
			(npole->*MapNode::Cstart)(triangle->d2);
			(npole->*MapNode::Cstart)(triangle->d3);
		}
	}
	else{
		for(int i=n-1;i>=0;i--){
			Triangle *triangle=triangles[i];
			if(triangle->type!=tid)
				continue;
			if(DRAW_VIS && !triangle->visible)
				continue;
			triangle->init();
			(npole->*MapNode::Cstart)(triangle->d1);
			(npole->*MapNode::Cstart)(triangle->d2);
			(npole->*MapNode::Cstart)(triangle->d3);
		}
	}
	vbEnd();
#if DEBUG_TRIANGLES >0
	cout << "Map::render_triangles:"<< (clock()-d0)/CLOCKS_PER_SEC << " ms number:"<< n<<endl;
#endif
}
//============================================================

//************************************************************
// RingMap class
//************************************************************
//-------------------------------------------------------------
// RingMap::point()	return rectangular point from theta,phi,height
//-------------------------------------------------------------
Point  RingMap::point(double t, double p, double r)
{
	return Point(t,0.0,radius+width*SIN(RPD*fabs(p))).rectangular();
}

//-------------------------------------------------------------
// RingMap::set_scene()	 set near/far clipping planes, horizon etc.
//-------------------------------------------------------------
void RingMap::set_scene()
{
	Map::set_scene();
}

