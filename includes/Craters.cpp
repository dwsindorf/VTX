#include "Craters.h"
#include <string>
#include "SceneClass.h"
#include "RenderOptions.h"
#include "TerrainClass.h"
#include "Util.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

//#define TEST

static 	TerrainData Td;
extern double Hscale,Height,Radius;
double Impact=0;

class CraterData {
public:
    double v;
    double f;
    double h;
    double b;
    double r;
    double d;
    double value()   { return v;}
};
static CraterData   cdata[256];
static ValueList<CraterData*> clist(cdata,256);
static int          ccnt;
static double  cmax;
static double  cmin;
static double  cval;
static double  dval;
static double  aht;
static double  bht;

#ifdef TEST_CRATERS
static double thresh=1.0;
#else
static double thresh=1.5;
#endif

//static const char *def_rnoise_expr="noise(GRADIENT,0,12,0.5,0.4,1.9873215)\n";

static const char *def_rnoise_expr="noise(GRADIENT|RO1,0,18,0.5,0.5,2)\n";
static const char *def_vnoise_expr="noise(GRADIENT|SQR|NEG|RO1,1,12,0.4,0.5,1.9873215)\n";
//************************************************************
// classes Crater, CraterMgr
//************************************************************
//************************************************************
// CraterMgr class
//************************************************************
//  PlacementMgr args
//
//	arg[0]  levels   		scale levels
//	arg[1]  maxsize			size of largest craters
//	arg[2]  mult			size multiplier per level
//	arg[3]  density			density of dexpr
//
//  CraterMgr args
//
//	arg[4]  ampl		    amplitude factor
//	arg[5]  impact		    impact factor
//	arg[6]  rnoise		    radial noise component
//	arg[7]  vnoise	        vertical noise component
//	arg[8]  rise			rise factor
//	arg[9]  drop			drop factor
//	arg[10] rim			    rim radius
//	arg[11] flr			    floor radius
//	arg[12] ctr				center radius
//	arg[13] offset			height bias
//	arg[14] noise_bias		noise taper
//	arg[15] noise_bias_min	noise bias
//	arg[16] smooth			profile rounding 0..1 (optional, default 0;
//	                        see crater_step)
//	arg[17] rnoise expr		radial noise function (optional, default
//	                        def_rnoise_expr); arg[6] then scales it
//	arg[18] vnoise expr		vertical noise function (optional, default
//	                        def_vnoise_expr); arg[7] then scales it
//
//  Files from before the smooth argument have the noise functions in
//  arg[16], arg[17]: a function (not a number) in arg[16] is read that way.
//  The SMOOTH option (an earlier form) is smooth 0.5.
//
//  Older files may give a noise function in arg[6] or arg[7] instead of a
//  number; that still works (the function is used with a scale of 1).
//-------------------------------------------------------------
TNode *CraterMgr::default_rnoise=0;
TNode *CraterMgr::default_vnoise=0;

//-------------------------------------------------------------
// CraterMgr::defaultRNoiseExpr(), defaultVNoiseExpr() default noise
// functions as text (for the crater editor's Default buttons)
//-------------------------------------------------------------
static const char *trimmed(const char *s, std::string &buf){
	if(buf.empty()){
		buf=s;
		while(!buf.empty() && (buf.back()=='\n' || buf.back()=='\r' || buf.back()==' '))
			buf.pop_back();
	}
	return buf.c_str();
}
const char *CraterMgr::defaultRNoiseExpr(){
	static std::string buf;
	return trimmed(def_rnoise_expr,buf);
}
const char *CraterMgr::defaultVNoiseExpr(){
	static std::string buf;
	return trimmed(def_vnoise_expr,buf);
}

CraterMgr::CraterMgr(int i) : PlacementMgr(i)
{
	MSK_SET(type,PLACETYPE,CRATERS);
	rim=0.8;
	flr=0.6;
	ctr=0.2;
	drop=1.0;
	rise=0.5;
	impact=0.8;
	offset=0;
	noise_bias=0.5;
	noise_bias_min=0.0;
	smooth=0;
	ampl=1;
 	noise_vertical=1;
  	noise_radial=1;
  	rnoise=vnoise=0;
#ifdef TEST_CRATERS
    set_testColor(true);
#endif

}
CraterMgr::~CraterMgr()
{
  	if(finalizer()){
#ifdef DEBUG_PMEM
  		printf("CraterMgr::free()\n");
#endif
        DFREE(default_rnoise);
        DFREE(default_vnoise);
	}
}

//-------------------------------------------------------------
// CraterMgr::init()	initialize global objects
//-------------------------------------------------------------
void CraterMgr::init()
{
	if(default_rnoise==0){
#ifdef DEBUG_PMEM
  		printf("CraterMgr::init()\n");
#endif
		default_rnoise=(TNode*)TheScene->parse_node((char*)def_rnoise_expr);
		default_vnoise=(TNode*)TheScene->parse_node((char*)def_vnoise_expr);
	}
	PlacementMgr::init();
}

//-------------------------------------------------------------
// CraterMgr::reset() reset for eval pass
//-------------------------------------------------------------
void CraterMgr::reset()
{
	if(first()){
		ccnt=0;
    	cval=0;
   		cmax=0;
   		cmin=10;
   		dval=0;
   	}
}

//-------------------------------------------------------------
// CraterMgr::eval()	evaluate terrain
//-------------------------------------------------------------
// Crater impact model:
//   -  as each TNcraters object is evaluated in the terrain stack a call
//      to it's CraterMgr object is made.
//   -  each call to CraterMgr may result in several calls to
//      Crater::set_terrain as craters from multiple passes and neighbors
//      are evaluated.
//   -  each time a Crater::set_terrain call is made a CraterData
//      object (cdata[ccnt++]) is initialized with crater ht, impact
//      and base data and a unique identifier value (hid).
//   -  at the end of the terrain stack eval pass the list of ccnt
//      CraterData objects is sorted using the (arbitrary) crater
//      identifier (hid) as the sort index.
//   -  the sorted list represents the crater bombardment order
//      with the latest event stored as the first item in the list.
//   -  the list is evaluated for all ccnt objects. As each object
//      is processed the CraterMgr's height value (aht) is increased by the
//      Crater's height value, damped by the current value of the
//      CraterMgr's impact value (cval). After each Crater is processed
//      the Crater's impact value is added to cval.
//   -  In the crater base calculation, craters are evaluated in reverse
//      order (first=earliest). The base value is modified using a combined
//      lowest (zbuffer) and additive calculation. At the highest impact
//      value only the zbuffer term is used.
//
//  NOTES:
//    -  It is necessary to first capture the list of impact events and
//       then sort using an order-independent identifier because even
//       though the same craters may be encountered at a given surface
//       local the order in which the craters are evaluated via
//       set_terrain may vary arbitrarily from point to point.
//
//-------------------------------------------------------------
void CraterMgr::eval()
{
 	int i;
	PlacementMgr::eval();
	cmin=size<cmin?size:cmin;
	cmax=maxsize>cmax?maxsize:cmax;
	aht=bht=0;

	if(!first()||!ccnt)
	    return;

	for(i=0;i<ccnt;i++){
	    clist.base[i]=cdata+i;
	}
	clist.size=ccnt;
	clist.sort();

	
	for(i=0;i<ccnt;i++){
	    double f=clist.base[i]->f;
	    double r=clist.base[i]->r;
	    double a=rampstep(0,(1-0.5*impact)*r,cval,1,1-impact);
	    double h=clist.base[i]->h*a;
	    double b=clist.base[ccnt-i-1]->b;
		cval+=f;
		//dval=clist.base[i]->d>dval?clist.base[i]->d:dval;
		dval=clist.base[i]->d;

		if(options & MAXA)
		    aht=h>aht?h:aht;
		else
			aht+=h;
		if(options & MAXB)
			bht=b<bht?b:bht;
		else{
			a=b*impact;
			bht=a<bht?a:bht;
			bht+=(1-impact)*b;
		}
	}
 }

//-------------------------------------------------------------
// CraterMgr::make() factory method to make Placement
//-------------------------------------------------------------
Placement *CraterMgr::make(Point4DL &p, int n)
{
    return new Crater(*this,p,n);
}

//************************************************************
// class Crater
//************************************************************
Crater::Crater(PlacementMgr&m, Point4DL&p,int n) : Placement(m,p,n)
{
}

//-------------------------------------------------------------
// crater profile step from mn at x=a (the foot of a wall) to mx at x=b:
// a cubic (Hermite) whose slopes at the foot and the crest are m0 and m1
// times the linear ramp's. smooth (0..1) sets them: the foot rounds first
// (m0=1-2*smooth, flat by 0.5), the crest more slowly (m1=1-smooth):
//   0    linear ramp (slope breaks at the floor, rim crest, outer edge)
//   0.5  feet blend in, crest keeps half its slope (radial noise still
//        roughens it: with zero slope there, moving r barely changes h)
//   1    smoothstep: no slope breaks at all, crest rounded flat
//-------------------------------------------------------------
static inline double crater_step(double smooth, double a, double b, double x, double mn, double mx)
{
	if(smooth<=0)
		return rampstep(a,b,x,mn,mx);
	double s=smooth<1?smooth:1;
	double m0=1-2*s, m1=1-s;
	if(m0<0) m0=0;
	double t=b!=a?clamp((x-a)/(b-a),0,1):1;
	double t2=t*t, t3=t2*t;
	return mn+(mx-mn)*((3*t2-2*t3)+m0*(t3-2*t2+t)+m1*(t3-t2));
}

//-------------------------------------------------------------
// Crater::set_terrain()	impact terrain
//-------------------------------------------------------------
bool Crater::set_terrain(PlacementMgr &pmgr)
{
	double d,rr=0,vn=0,f,c=0,r;
	double drop,rise,scale,b,h,a=0;
	double max=1.0;

	if(radius==0)
		return false;

	d=pmgr.mpt.distance(center);
	d=d/radius;
	if(d>thresh)
		return false;
	CraterMgr &mgr=(CraterMgr&)pmgr;
	
	if(pmgr.testColor())
		Placement::set_terrain(pmgr);

	scale=100*mgr.ampl*radius;
	//scale=0.05*mgr.ampl*radius/Hscale;
	rise=scale*mgr.rise;
	drop=-scale*mgr.drop;

	r=d;
	double phid=0.5*PERM(hid);	  // 0-16k
	double fr=0.25*lerp(d,thresh*mgr.noise_bias_min,thresh,mgr.noise_bias,1);
	// the slope samples of gullies(FAST,...) skip both noises: the gullies
	// then follow the crater's plain shape (gullies_slope_pass, Erode.cpp)
	extern int gullies_slope_pass;
	bool do_radial=mgr.noise_radial>0 && !gullies_slope_pass;
	if(do_radial){
		SPUSH;
		Point4D np=(mgr.mpt-center)*((d+0.25)/radius);
		np=np+phid;
		TheNoise.push(np);
		CurrentScope->revaluate();
		mgr.rnoise->eval();
		TheNoise.pop();
		rr=fr*mgr.noise_radial*S0.s;
		SPOP;
		r=d-rr;
		if(!mgr.noise_vertical)
			CurrentScope->revaluate();
	}
	if(mgr.noise_vertical>0 && !gullies_slope_pass){
		SPUSH;
		Point4D np;
		np=np+phid;
		if(mgr.offset_valid())
		    np=(mgr.mpt-mgr.offset)*(1/radius);
		else
		    np=(mgr.mpt)*(1/radius);
		np=np+1/radius;
		if(TheNoise.noise3D())
		    np.w=0;

		TheNoise.push(np);
		if(!do_radial)
			CurrentScope->revaluate();
		mgr.vnoise->eval();
		vn=fr*mgr.noise_vertical*S0.s;
		TheNoise.pop();
		SPOP;
		CurrentScope->revaluate();
	}
	double sm=mgr.smooth;
	if(sm<=0 && (mgr.options & CSMOOTH))
		sm=0.5;
	b=drop;
	h=0;
	f=radius;
	if(mgr.ctr>0){
		a=rampstep(0.01,0.001,radius,1,0);
    	c=0.125*mgr.noise_radial;
    }
	if(a>0 && r<=mgr.ctr-c)			// center peak
		h=crater_step(sm,mgr.ctr-c,-c,r,0,-a*drop);
	if(r<=mgr.flr)					// crater floor
		h=0;
	else if(r<mgr.rim){				// rim (inside)
		f=smoothstep(max,mgr.flr,r,0,radius);
	    h=crater_step(sm,mgr.flr,mgr.rim,r,0,rise);
	    b=crater_step(sm,mgr.flr,mgr.rim,r,drop,0);
	}
	else {							// rim (outside)
	    h=crater_step(sm,max,mgr.rim,r,0,rise);
	    b=0;
		f=smoothstep(max,mgr.flr,r,0,radius);
	}

	h=h*(1+vn)-0.25*b*vn;

 	cdata[ccnt].v=hid;
 	cdata[ccnt].h=h;
 	cdata[ccnt].f=f;
  	cdata[ccnt].b=b;
  	cdata[ccnt].d=d;
  	cdata[ccnt].r=radius;
  	if(ccnt<255)
  	    ccnt++;
  	return true;
}

//************************************************************
// TNcraters class
//************************************************************
TNcraters::TNcraters(int t, TNode *l, TNode *r) : TNplacements(t|CRATERS,l,r,0)
{
    mgr=new CraterMgr(type);
	// OFF (parsed as the ptype option, e.g. "craters(OFF,...)") maps onto
	// the generic NodeIF enabled flag - eval() below already short-circuits
	// via isEnabled(), this just lets that state be set from parsed text.
	// See VtxFunctDialog's "Enabled" checkbox / VtxCratersFunct::getFunction().
	if(type&OFF)
		setEnabled(false);
	TNarg &args=*((TNarg *)left);
	TNode *arg=args[3];
	if(arg && (arg->typeValue() != ID_CONST))
		mgr->dexpr=arg;
}

TNcraters::~TNcraters()
{
	if(mgr)
		delete(CraterMgr*)mgr;
	mgr=0;
}

//-------------------------------------------------------------
// TNcraters::valueString()	set value string
//-------------------------------------------------------------
void TNcraters::valueString(char *s)
{
	if(CurrentScope->tokens() && token[0]){
		setStart(s);
        strcat(s,token);
		setEnd(s);
		if(right)
			right->valueString(s);
	}
	else
		TNbase::valueString(s);
}
//-------------------------------------------------------------
// TNcraters::addToken() add to token list
//-------------------------------------------------------------
void TNcraters::addToken(LinkedList<TNode*>&l)
{
	l.add(this);
	if(right){
		right->addToken(l);
	}
}

//-------------------------------------------------------------
// TNcraters::init() initialize the node
//-------------------------------------------------------------
void TNcraters::init()
{
	CraterMgr *cmgr=(CraterMgr*)mgr;
	cmgr->init();
	if(!Td.get_flag(CFIRST)){
#ifdef DEBUG_CRATERS
		printf("TNcraters::init() first\n");
#endif
		cmgr->set_first(1);
		if(join(right))
		    Td.set_flag(CFIRST);
	}
	else {
	    if(joined(this)){
#ifdef DEBUG_CRATERS
			printf("TNcraters::init() joined \n");
#endif
			if(!join(right))
	    	    Td.clr_flag(CFIRST);
		}
		else
	    	Td.clr_flag(CFIRST);
	}
	TNplacements::init();
}

//-------------------------------------------------------------
// TNcraters::join() join child craters
//-------------------------------------------------------------
int TNcraters::join(TNode *n)
{
    if(!n || n->typeValue() !=ID_CRATERS || type & MXHT)
         return 0;
	TNcraters* child=(TNcraters*)n;
	CraterMgr *cmgr=(CraterMgr*)(child->mgr);
    cmgr->set_joined(1);
    return 1;
}

//-------------------------------------------------------------
// TNcraters::join() join child craters
//-------------------------------------------------------------
int TNcraters::joined(TNode *n)
{
    if(!n || n->typeValue() != ID_CRATERS)
        return 0;
	TNcraters* child=(TNcraters*)n;
	CraterMgr *cmgr=(CraterMgr*)(child->mgr);
    return cmgr->joined();
}

//-------------------------------------------------------------
// TNcraters::next() join child craters
//-------------------------------------------------------------
TNode *TNcraters::next()
{
    if(!right || right->typeValue() != ID_CRATERS || !joined(right))
        return right;
	TNcraters* child=(TNcraters*)right;
    return child->next();
}

//-------------------------------------------------------------
// TNcraters::applyExpr() apply expr value
//-------------------------------------------------------------
void TNcraters::applyExpr()
{
    if(expr){
		TNcraters* ctrs=(TNcraters*)expr;
        DFREE(left);
        left=ctrs->left;
        left->setParent(this);
		delete mgr;
		type=ctrs->type;
		// keep the NodeIF enabled flag in sync with the freshly parsed OFF
		// bit (mirrors the constructor - see VtxFunctDialog's "Enabled"
		// checkbox / VtxCratersFunct::getFunction()).
		setEnabled(!(type&OFF));
		mgr=ctrs->mgr;
		ctrs->left=0;
		ctrs->mgr=0;
		eval();
		delete ctrs;
        expr=0;
    }
    if(base)
        base->applyExpr();
}

//-------------------------------------------------------------
// TNcraters::setHashcode() set placement hash id
//
// The id selects the hash buckets, and through hid the crater jitter,
// radius and noise offsets, so it must be identical in every pass that
// evaluates this terrain, or nodes adapted later get different craters than
// their neighbours (spikes and level drops). init_render() runs both with
// the object's seed pushed (adapt) and without it (Spheroid::rebuild/init/
// render_object/select), so the id can't be derived from TheNoise.rseed there.
// Use the owning object's seed instead (the same value pushSeed() sets),
// falling back to TheNoise.rseed when there is no owning object (images).
//-------------------------------------------------------------
void TNcraters::setHashcode()
{
	double seed=TheNoise.rseed;
	ExprMgr *scope=dynamic_cast<ExprMgr*>(CurrentScope);
	NodeIF *obj=scope?scope->getParent():0;
	if(obj && !images.building())
		seed=obj->getRseed()+TheScene->rseed;
	double hashcode=(mgr->levels+1/mgr->maxsize+1/mgr->mult);
	mgr->id=(int)hashcode+mgr->type+mgr->instance+(int)(hashcode*seed);
}

//-------------------------------------------------------------
// TNcraters::eval() evaluate the node
//-------------------------------------------------------------
void TNcraters::eval()
{	
	if(!isEnabled()){
		if(right)
			right->eval();
		return;
	}
	if(CurrentScope->rpass()){
		setHashcode();
		if(right)
			right->eval();
		return;
	}

	TNarg &args=*((TNarg *)left);
	double arg[16];
	CraterMgr *cmgr=(CraterMgr*)mgr;

	cmgr->init();

	// arg 16: smooth (a number), then the noise functions; older files
	// have the noise functions from arg 16 on
	int nfirst=17;
	TNode *argexpr=args[16];
	cmgr->smooth=0;
	if(argexpr && argexpr->typeValue()!=ID_CONST)
		nfirst=16;
	else if(argexpr){
		argexpr->eval();
		cmgr->smooth=S0.s;
	}

    argexpr=args[4];   // ampl expr
    if(argexpr){
    	argexpr->eval();
    	cmgr->ampl=S0.s;
    }
    argexpr=args[5];   // impact expr
    if(argexpr){
    	argexpr->eval();
    	cmgr->impact=S0.s;
    }
	if(cmgr->rnoise==0){
		cmgr->rnoise=cmgr->default_rnoise;
    	argexpr=args[6];          // rnoise expr
	    if(argexpr){
	    	if(argexpr->typeValue() == ID_CONST){
		    	argexpr->eval();
		     	cmgr->noise_radial=S0.s;
		 	}
			else
		     	cmgr->rnoise=argexpr;
		}
		argexpr=args[nfirst];     // radial noise function
		if(argexpr && argexpr->typeValue() != ID_CONST)
			cmgr->rnoise=argexpr;
	}
	if(cmgr->vnoise==0){
    	argexpr=args[7];          // vnoise expr
		cmgr->vnoise=cmgr->default_vnoise;
		if(argexpr){
	     	if(argexpr->typeValue() == ID_CONST){
		     	argexpr->eval();
		     	cmgr->noise_vertical=S0.s;
		 	}
		 	else
		     	cmgr->vnoise=argexpr;
		}
		argexpr=args[nfirst+1];   // vertical noise function
		if(argexpr && argexpr->typeValue() != ID_CONST)
			cmgr->vnoise=argexpr;
	}
	TNplacements::eval();  // evaluate common arguments
	if(images.building())
		setHashcode();  // stable id for deterministic placement in image mode
	TNarg *a=args.index(8);

	if(a){                // geometry exprs
		int n=getargs(a,arg,8);
		if(n>0) cmgr->rise=arg[0];        // rise factor
		if(n>1) cmgr->drop=arg[1];        // drop factor
		if(n>2){
			cmgr->rim=arg[2]; 			  // rim radius
			cmgr->flr=0.6*cmgr->rim;
			cmgr->ctr=cmgr->flr-0.2;
		}
		if(n>3){
			cmgr->flr=arg[3]; 	   	 	  // floor radius
			cmgr->ctr=cmgr->flr-0.2;
		}
		if(n>4)
			cmgr->ctr=arg[4];             // center peak radius
		if(n>5)
			cmgr->offset=arg[5];          // ht bias
		if(n>6)
			cmgr->noise_bias=arg[6];      // noise bias
		if(n>7)
			cmgr->noise_bias_min=arg[7];  // noise bias min
	}
	cmgr->reset();

    int rbase=0;
	if(joined(right)){
	    rbase=1;
	    right->eval();
	}
	
	cmgr->eval();
	if(joined(this))
	    return;

 	double impact=smoothstep(0,cmin,cval,1,1-cmgr->impact);

 	Impact=cval/cmax;
#ifdef DEBUG_CRATERS
 	char buff[515];
	static int maxcnt=0;
	if(ccnt>maxcnt){
	    maxcnt=ccnt;
	    sprintf(buff,"maxcnt %d  cmax %g cmin %g\n",maxcnt,cmax,cmin);
	    cout<<buff<<endl;
	}
#endif
	double hb=0;
	if(base){
		base->eval();
		if(S0.pvalid())
			hb=S0.p.z;
		else if(S0.svalid())
			hb=S0.s;
	}
    hb+=cmgr->offset;

    INIT;
    double ht=0;
    TNode *n=next();

    double h1=aht;
    double h2=bht;

	if(n){
		n->eval();
		if(S0.pvalid())
			ht=S0.p.z;
		else
			ht=S0.s;
	}
    ht-=hb;
	if(type & MXHT)
    	ht=h1>ht?h1:ht;
    else
 	    ht=h1+ht*impact;
    ht+=h2+hb;
    if(type & CNORM || images.building()){
       double ampl=0.025*cmax;
       ht=(ht+ampl*cmgr->drop)/(ampl*cmgr->rise+ampl*cmgr->drop);
    }
	if(S0.pvalid()){
		S0.p.z=ht;
		S0.set_pvalid();
	}
	else{
		S0.s=ht;
		S0.set_svalid();
	}
	S0.clr_constant();
	Radius=lerp(dval,0,1,0,1);
	if(cmgr->testColor())
		cmgr->setTests();
}
