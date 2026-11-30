#include "NodeData.h"
#include "Erode.h"
#include "NoiseFuncs.h"  // for Voronoi::edge()

//--------------------------------------------------------------------
// TNerode — single-pass elevation-weighted terrain incision
//--------------------------------------------------------------------
//
// ALGORITHM SUMMARY
//
// This is a single-pass, locally-computed elevation classifier rather
// than a true erosion simulation.
//
// For each terrain node as it is created by the LOD system, the child
// expression (noise, fractal, etc.) is evaluated to get the raw height
// 'base'. An erosion weight 'w' is then computed based solely on where
// 'base' falls within the elevation range defined by 'level' and 'edge':
//
//   base < level            →  w = 1.0  (full incision — valley floor)
//   level..level+edge       →  w tapers 1→0  (cliff face transition)
//   base > level+edge       →  w = 0.0  (untouched — mesa/plateau top)
//
// The final output height is:  z = base - depth * w
//
// The cliff profile is shaped by pow(w, shape) after the ramp.
// The SS option replaces the linear ramp with a smoothstep curve,
// eliminating derivative discontinuities at the ramp boundaries.
//
// WHAT IT PRODUCES
//
// The algorithm is more accurately described as differential subsidence
// than hydraulic erosion. It selectively lowers terrain below a threshold
// elevation, leaving higher ground as plateaus and creating cliff faces
// at the transition zone. This naturally produces mesa and butte landforms
// similar to arid environments such as the Colorado Plateau, where
// differential erosion of hard and soft rock layers creates flat-topped
// elevated terrain with steep sides.
//
// WHAT IT DOESN'T DO
//
// Real dendritic drainage forms because water from a large catchment area
// concentrates into progressively fewer, deeper channels following the
// steepest descent paths. That process requires either a global
// pre-computation pass over the whole terrain grid, or an iterative
// simulation with multiple passes. Neither is feasible in VTX's on-demand
// single-pass LOD architecture where each node is evaluated independently
// with only its immediate neighbours available.
//
// To approximate drainage patterns within the existing architecture, the
// most promising direction would be to modulate 'w' by a noise function
// with a dendritic spatial structure — such as Voronoi-based cell noise
// where the ridges between cells mimic watershed divides. Adding a fractal
// layer on top of erode (as an outer expression wrapper) already gets
// partway there by contributing directional streaking on the cliff faces.
//
//--------------------------------------------------------------------

//**************** extern API area ************************
extern NameList<LongSym*> NOpts;

//extern int hits,misses,visits;
static 			TerrainData Td;

//**************** static and private *********************

#define NBSED(n) mapdata[n]->sediment()
#define smallest(x,y) x<y?x:y
#define largest(x,y)  x>y?x:y

extern double   ptable[];
extern const double INV2PI;
extern double   Theta, Phi;  // per-cell geographic coords (degrees), set before eval()
const unsigned int  MAXLVLS=63;

//-------------------------------------------------------------
// cell_min()		return fractal min ht
//-------------------------------------------------------------
//static double sedmin()
//{
//	double s=smallest(NBSED(0),NBSED(1));
//	if(mdcnt==4){
//		double s2=smallest(NBSED(2),NBSED(3));
//		if(s2<s)
//			s=s2;
//	}
//	return s;
//}

//-------------------------------------------------------------
// cell_ave()		return ave sediment
//-------------------------------------------------------------
static double ave_sediment()
{
	double s1,s2,s3,s4,f1,f2;
 	static double lastz=0;
 	if(mdcnt>0){
        s1=mdctr->span(mapdata[0]);
        s2=mdctr->span(mapdata[1]);
        f1=s2/(s1+s2);
        if(mdcnt==4){
            s3=mdctr->span(mapdata[2]);
            s4=mdctr->span(mapdata[3]);
            f2=s4/(s3+s4);
            double ns0=mapdata[0]->sediment();
            double ns1=mapdata[1]->sediment();
            double ns2=mapdata[2]->sediment();
            double ns3=mapdata[3]->sediment();
            lastz=0.5*(f1*ns0+(1-f1)*ns1+f2*ns2+(1-f2)*ns3);
        }
        else
            lastz=f1*NBSED(0)+(1-f1)*NBSED(1);
 	}
	return lastz;
}

#define NBRHT(n) mapdata[n]->fractal()

double eslope()
{
    double smax=100;
    double s=0;
    CELLSLOPE(solid(),s);
    //s=smoothstep(0,smax,s);

    double slope=TheMap->hscale*s*INV2PI;

    return slope;
}

//************************************************************
// TNhardness class
//************************************************************
TNhardness::TNhardness(TNode *l, TNode *r) : TNfunc(l,r) {}
//-------------------------------------------------------------
// TNhardness::eval() evaluate the node
//-------------------------------------------------------------
void TNhardness::eval()
{
  	TNarg *arg=(TNarg*)left;
	double softness=0;
	if(arg){
	    arg->eval();
	    softness=clamp(S0.s,0,1);
		//cout<<"["<<S0.hardness<<"]";
	}
	INIT;
	if(right){
		right->eval();
	}
	Td.softness=softness;
	S0.set_hardness();
}

//-------------------------------------------------------------
// TNfunc::applyExpr() apply expr value
//-------------------------------------------------------------
void TNhardness::applyExpr()
{
    if(expr){
        DFREE(left);
        left=expr->left;
        left->setParent(this);
        expr=0;
    }
    //if(right)
    //    right->applyExpr();
}
//************************************************************
// TNerode class
//************************************************************
TNerode::TNerode(int t, TNode *l, TNode *r) : TNfunc(l,r)
{
	options=t;
	// DISABLE (parsed as an ntype option) maps onto the generic NodeIF
	// enabled flag - eval() already checks isEnabled(), this just lets
	// that state be set from parsed text. See VtxFunctDialog's "Enabled"
	// checkbox / VtxErodeFunct::getFunction().
	if(t & DISABLE)
		setEnabled(false);
}

//-------------------------------------------------------------
// TNerode::save() evaluate the node
//-------------------------------------------------------------
void TNerode::save(FILE *f)
{
	char buff[256];
	buff[0]=0;
	propertyString(buff);
	fprintf(f,"%s",buff);
	if(right){
		right->save(f);
	}
}

//-------------------------------------------------------------
// TNerode::optionString() get option string
//-------------------------------------------------------------
void TNerode::optionString(char *c)
{
    if(!options)
        return;
	int nopt=options&NOPTS;
	int i;
	for(i=0;i<NOpts.size;i++){
    	if(nopt & NOpts[i]->value){
    	    if(c[0])
   			    strcat(c,"|");
   			strcat(c,NOpts[i]->name());
   		}
	}
}

//-------------------------------------------------------------
// TNerode::propertyString() get property string
//-------------------------------------------------------------
void TNerode::propertyString(char *s)
{
	sprintf(s+strlen(s),"%s(",typeName());
	char opts[64];
	opts[0]=0;
	optionString(opts);
	if(opts[0])
	    sprintf(s+strlen(s),"%s,",opts);
	TNarg *arg=(TNarg*)left;
	while(arg){
		arg->valueString(s);
		arg=arg->next();
		if(arg)
		    strcat(s,",");
	}
	strcat(s,")");
}

//-------------------------------------------------------------
// TNfunc::applyExpr() apply expr value
//-------------------------------------------------------------
void TNerode::applyExpr()
{
    if(expr){
    	options=((TNerode*)expr)->options;
    	setEnabled(!(options&DISABLE));
        DFREE(left);
        left=expr->left;
        left->setParent(this);
        expr=0;
    }
    if(right)
        right->applyExpr();
}

//-------------------------------------------------------------
// TNerode::eval()
//-------------------------------------------------------------
// Elevation-weighted erosion with optional gradient-based drainage channels.
//
// ELEVATION WEIGHT (always active):
//   base < level              → w_elev = 1  (valley floors, full erosion)
//   level..level+edge         → w_elev tapers 1→0  (cliff face)
//   base > level+edge         → w_elev = 0  (mesa tops, untouched)
//
// DRAINAGE WEIGHT (active when nchannels > 0):
//   Uses the height gradient across neighbours to determine local flow
//   direction. The flow angle is quantized into nchannels sectors. Cells
//   near the centre of a sector lie on a channel floor (w_drain = 1).
//   Cells near a sector boundary lie on a watershed ridge (w_drain = 0).
//   This produces a radial drainage pattern whose channel density and
//   width are controlled by nchannels and drain_mix.
//
//   The gradient is computed from mapdata[] solid() values — the same
//   neighbour heights used by CELLSLOPE. With mdcnt < 4 the drainage
//   weight falls back to the elevation weight alone.
//
// Combined: incision = depth * w_elev * lerp(1, w_drain, drain_mix)
//
// args:
//   0  depth       0.3   incision depth in Z-units
//   1  level       0.0   Z threshold separating valley from mesa
//   2  edge        0.4   cliff zone width above level
//   3  shape       1.0   cliff profile exponent
//   4  nchannels   0     number of drainage sectors (0 = elevation only)
//   5  drain_mix   1.0   blend: 0=elevation only, 1=drainage modulates fully
//
// Options: SQR = square elev weight (sharper cliff top)
//          SS  = smoothstep ramp (smoother cliff transitions)
//-------------------------------------------------------------
void TNerode::eval()
{
    INIT;
    Td.set_flag(EVALUE);

    TNarg *arg = (TNarg*) left;
    double args[10];
    int n = getargs(arg, args, 10);

    double depth      = n > 0 ? args[0] : 0.3;
    double level      = n > 1 ? args[1] : 0.0;
    double edge       = n > 2 ? args[2] : 0.4;
    double shape      = n > 3 ? args[3] : 1.0;
    int    nchannels  = n > 4 ? (int)(args[4] + 0.5) : 0;
    double drain_mix  = n > 5 ? args[5] : 0.5;   // drainage amplitude (UI: "Drainage")
    double ampl       = n > 6 ? args[6] : 1.0;   // erosion amplitude  (UI: "Erosion")
    int    orders     = n > 7 ? (int)(args[7] + 0.5) : 3;
    double drain_delf = n > 8 ? args[8] : 2.0;
    double falloff    = n > 9 ? args[9] : 0.5;

    if (edge <= 0.0) edge = 0.001;

    if (!isEnabled()) {
        if (right) right->eval();
        return;
    }
    if (CurrentScope->rpass()) {
        Td.set_flag(EVALUE);
        if (right) right->eval();
        return;
    }

    double base = 0.0;
    if (right) {
        right->eval();
        base = S0.pvalid() ? S0.p.z : S0.s;
    }
    Td.rock = base;


    // ── Elevation weight ───────────────────────────────────────
    double w_elev;
    if (base >= level + edge) {
        w_elev = 0.0;
    } else if (base >= level) {
        double t = (base - level) / edge;
        if (options & SS)
            w_elev = 1.0 - (t * t * (3.0 - 2.0 * t));
        else
            w_elev = 1.0 - t;
    } else {
        w_elev = 1.0;
    }
    if (options & SQR) w_elev = w_elev * w_elev;
    if (shape != 1.0)  w_elev = pow(w_elev, shape);

    // ── Drainage weight ────────────────────────────────────────
    double w_drain = 0.0;
    if (nchannels > 0 && drain_mix > 0.0) {
        const double VMAX = 0.87;
        double t_cliff;
        if (base >= level + edge)
            t_cliff = 1.0 + (base - (level + edge)) / edge;
        else if (base >= level)
            t_cliff = (base - level) / edge;
        else
            t_cliff = -(level - base) / edge;

        // env gates drainage to the cliff transition zone in terrain mode.
        // In image mode there is no cliff spatial context, so allow drainage
        // everywhere (env = 1.0).
        double env;
        if (images.building()) {
            env = 1.0;
        } else {
            env = 0.0;
            if (t_cliff > -0.5 && t_cliff < 1.5) {
                double tc = (t_cliff + 0.5) / 2.0;
                const double lo = 0.175;
                double u = (tc <= lo)
                    ? tc / lo
                    : 1.0 - (tc - lo) / (1.0 - lo);
                u = u < 0.0 ? 0.0 : u > 1.0 ? 1.0 : u;
                env = u * u * (3.0 - 2.0 * u);
            }
        }

        double tn = Theta / 360.0;
        // In terrain mode Phi spans -90..90 so pn covers [0,0.5] — intentional
        // to match the spherical aspect ratio of the planet surface.
        // In image mode both axes span the full [0,1] tile so use equal scaling.
        double pn = images.building()
            ? (Phi + 90.0) / 180.0   // image: Phi -90..90 → 0..1
            : (Phi + 90.0) / 360.0;  // terrain: preserve spherical aspect
        double tc_w = t_cliff < 0.0 ? 0.0 : t_cliff > 1.0 ? 1.0 : t_cliff;
        double vsum = 0.0, vtotal = 0.0;
        double f = pow(2.0, (double)nchannels);
        double oct_amp = 1.0;
        for (int oct = 0; oct < orders; oct++) {
            double peak = (orders > 1) ? double(oct) / double(orders - 1) : 0.5;
            double dist = fabs(tc_w - peak);
            double hw = 1.0 - dist * 1.5;
            hw = hw < 0.0 ? 0.0 : hw;
            hw = hw * hw * (3.0 - 2.0 * hw);
            double pnt[3] = { tn * f, pn * f, double(oct) * 3.7 };
            double v;
            if (options & NEG) {
                double n = Noise::Noise3D(pnt);
                double a = fabs(n);
                const double smooth_r = 0.15;
                if (a < smooth_r) {
                    double t = a / smooth_r;
                    a = smooth_r * 0.5 * t * t * (3.0 - t);
                }
                v = 1.0 - a; v = v * v;
            } else {
                const double VMAX = 0.87;
                double d = Noise::Voronoi3D(pnt) + 0.5;
                d = d < 0.0 ? 0.0 : d;
                v = 1.0 - (d / VMAX);
            }
            v = v < 0.0 ? 0.0 : v > 1.0 ? 1.0 : v;
            vsum   += oct_amp * hw * v;
            vtotal += oct_amp * hw;
            f       *= drain_delf;
            oct_amp *= falloff;
        }
        double dc = (vtotal > 0.0) ? vsum / vtotal : 0.0;
        dc = dc * dc * (3.0 - 2.0 * dc);
        w_drain = dc * env;
    }

    // ── Combine ────────────────────────────────────────────────
    double w_combined = w_elev * (ampl + drain_mix * 0.25 * w_drain);
    double z = base - depth * w_combined;

    if (images.building()) {
        // Image mode: z is the eroded intensity. Clamp to [0,1].
        // level/edge gate by downstream intensity; drainage carves the pattern.
        double out = z < 0.0 ? 0.0 : z > 1.0 ? 1.0 : z;
        S0.s = out;
    } else if (S0.pvalid()) {
        S0.p.z = z;
        Td.sediment = -(base - z);
    } else {
        S0.s = z;
        Td.sediment = -(base - z);
    }
}

//-------------------------------------------------------------
// TNerode::buildImage()
//
// eval() already handles images.building() inline:
//   - pn uses full [0,1] Phi mapping instead of spherical aspect ratio
//   - output is clamped to [0,1] and written to S0.s
// So we just delegate to eval() here.
//-------------------------------------------------------------
void TNerode::buildImage(){
    eval();
}

//************************************************************
// TNgullies class
//   gullies(start,levels,depth,density,twist,atten,delf,bias,shape,
//           balance)expr
//   (panel names; the code below uses scale,orders,slope,branch,lac)
//
// Erosion filter: carves branching gullies into the height expr, running
// downhill and merging like a drainage network, without a simulation:
// each point is evaluated on its own, so it works with VTX's on-demand
// level of detail. Missing arguments take their defaults.
//
// Method (after the pointwise "eroded terrain noise" technique): the
// slope of expr comes from finite differences. Each octave is a set of
// jittered cells; every cell contributes stripes that run downhill (a
// cosine across the slope), blended by distance to the cell. The
// stripes' own slope feeds the next, finer octave, so small gullies run
// down the walls of larger ones (branching). Flat ground gets none. The
// cells are 3D, so there are no seams on a sphere.
//
//   start      gully size: 2^start cells across the planet (as a noise
//              start)                                          default 10
//   levels     number of octaves, faded with the level of detail      4
//   depth      maximum depth of the gullies (units of expr; with the
//              SCALE option, in tenths of the gully cell width)    0.03
//   density    gullies per cell (on gentle slopes: see spacing)     1.5
//   twist      how much finer gullies follow the coarser ones         1
//   atten      depth falloff: each octave delf^-atten as deep      0.25
//   delf       frequency ratio between octaves                        2
//   bias       slope bias: half depth where the ground rises bias
//              gully depths across a cell (with SCALE, tenths of a
//              cell width: independent of depth) (0: off)             0
//   shape      cut profile exponent (>1 rounded ridges, <1 sharp)     1
//   balance    0: only cuts down (slopes sink by ~depth/2); 1: ridges
//              rise as much as gullies sink (slopes keep their mean
//              height, no moat at their foot)                         0
//   spacing    0: the same gully spacing on all slopes (shallower on
//              gentle ones); 1: also fewer, wider gullies on gentle
//              slopes and full-strength twist (the first version)     0
//   skew       the first version's one-sided slope error: gullies
//              lean one way, valley floors stay cut (1: as then;
//              negative: the opposite lean)                           0
//
// Options (first argument, joined with |): SCALE (depth relative to the
// cell size, above), FAST (cheaper slope samples: craters' noise skipped
// there, see gullies_slope_pass), DISABLE (off).
//
// Terrain heights only (CPU); expr passes through in shader passes.
//************************************************************
TNgullies::TNgullies(int t, TNode *l, TNode *r) : TNfunc(l,r)
{
	options=t;
	if(t & DISABLE)
		setEnabled(false);
}

void TNgullies::save(FILE *f)
{
	char buff[512];
	buff[0]=0;
	propertyString(buff);
	fprintf(f,"%s",buff);
	if(right)
		right->save(f);
}

void TNgullies::propertyString(char *s)
{
	sprintf(s+strlen(s),"%s(",typeName());
	// the enabled flag (the scene tree's Enable item or the function
	// editor's checkbox) is saved as DISABLE
	char opts[64]="";
	if(!isEnabled())
		strcat(opts,"DISABLE|");
	if(options & SCALE)
		strcat(opts,"SCALE|");
	if(options & FAST)
		strcat(opts,"FAST|");
	if(opts[0]){
		opts[strlen(opts)-1]=',';    // last '|' -> ','
		strcat(s,opts);
	}
	TNarg *arg=(TNarg*)left;
	while(arg){
		arg->valueString(s);
		arg=arg->next();
		if(arg)
			strcat(s,",");
	}
	strcat(s,")");
}

void TNgullies::applyExpr()
{
	if(expr){
		options=((TNgullies*)expr)->options;
		setEnabled(!(options&DISABLE));
		DFREE(left);
		left=expr->left;
		left->setParent(this);
		expr=0;
	}
	if(right)
		right->applyExpr();
}

// Set while gullies with the FAST option evaluates its input at the 4
// slope samples. Those only steer the gullies, so costly detail can be
// skipped there: craters skip their radial and vertical noise (~70% of
// their cost: up to 3x faster builds; Crater::set_terrain). The point
// itself is always evaluated in full, so the terrain that gets cut keeps
// its detail, but the gullies follow the crater's plain shape, which
// visibly changes them on strongly noisy craters (so it's an option).
int gullies_slope_pass=0;

// Set while gullies evaluates its input at the slope samples: their
// distance from the point (on the unit sphere, as placements measure).
// Craters in cells under half of that are skipped there (PlacementMgr::
// eval), and gullies_slope_lod is set when that happened
double gullies_slope_size=0;
int    gullies_slope_lod=0;

// 3 random offsets in -0.5..0.5 for an integer cell
static void gully_jitter(int i, int j, int k, double *r)
{
	unsigned int h=(unsigned int)i*73856093u^(unsigned int)j*19349663u^(unsigned int)k*83492791u;
	for(int c=0;c<3;c++){
		h^=h>>13; h*=0x5bd1e995u; h^=h>>15;
		r[c]=(h&0xffff)/65535.0-0.5;
		h+=0x9e3779b9u;
	}
}

// cells farther than sqrt(GULLY_R2) are skipped: their weight exp(-2d^2)
// is under 0.25% there, and it is offset by that much so it reaches 0 at
// the cutoff (no seams). Skips more than half of the 27 cells, with their
// exp/sin/cos (slow in this C library: ~45 ns each). Values change by at
// most 0.03 of the -1..1 range vs. using all cells.
#define GULLY_R2 3.0

// Polynomial exp and sincos for gully_octave: the C library's take ~45 ns
// each here, these a few ns (gully_octave ~4.7x faster). Errors < 1e-5.
// exp(x) for x<=0 (here -6..0): 2^n * 2^f, f in [0,1)
static inline double gully_exp(double x)
{
	double t=x*1.4426950408889634;      // log2(e)
	double n=floor(t);
	double f=t-n;
	double p=1.0+f*(0.6931471805599453+f*(0.2402265069591007+f*(0.05550410866482158
		+f*(0.009618129107628477+f*(0.0013333558146428443+f*0.00015403530393381606)))));
	int64_t e=((int64_t)n+1023)<<52;    // 2^n as a double's exponent bits
	double s;
	memcpy(&s,&e,8);
	return p*s;
}
// sin and cos of 2*pi*t (t in turns, any value)
static inline void gully_sincos(double t, double &sn, double &cs)
{
	t-=floor(t+0.5);                    // -0.5..0.5 turns
	double sg=1.0;
	if(t>0.25){ t=0.5-t; sg=-1.0; }     // sin(pi-x)=sin x, cos(pi-x)=-cos x
	else if(t<-0.25){ t=-0.5-t; sg=-1.0; }
	double x=t*6.283185307179586, x2=x*x;   // |x|<=pi/2: Taylor series
	sn=x*(1.0+x2*(-1.0/6+x2*(1.0/120+x2*(-1.0/5040+x2*(1.0/362880)))));
	cs=sg*(1.0+x2*(-0.5+x2*(1.0/24+x2*(-1.0/720+x2*(1.0/40320+x2*(-1.0/3628800))))));
}

// one octave at cell coordinate q: the stripe value (-1..1, -1 in a
// gully) and its derivative (cell units), for the across-slope vector dir
static double gully_octave(Point q, Point dir, Point &deriv)
{
	static const double w0=exp(-2.0*GULLY_R2);
	// a cell's center moves at most 0.25 per axis (0.44 in all) from its
	// grid point: grid points beyond this can't come within the cutoff
	static const double rmax=(sqrt(GULLY_R2)+0.44)*(sqrt(GULLY_R2)+0.44);
	int ci=(int)floor(q.x+0.5), cj=(int)floor(q.y+0.5), ck=(int)floor(q.z+0.5);
	double v=0, wt=0, ds=0;
	double r[3];
	for(int i=-1;i<=1;i++){
		double px=q.x-(ci+i);
		for(int j=-1;j<=1;j++){
			double py=q.y-(cj+j);
			for(int k=-1;k<=1;k++){
				double pz=q.z-(ck+k);
				if(px*px+py*py+pz*pz>rmax)
					continue;
				gully_jitter(ci+i,cj+j,ck+k,r);
				Point pp(px-0.5*r[0],py-0.5*r[1],pz-0.5*r[2]);
				double d2=pp.dot(pp);
				if(d2>=GULLY_R2)
					continue;
				double w=gully_exp(-2.0*d2)-w0;
				double s,c;
				gully_sincos(pp.dot(dir),s,c);   // angle 2*pi*(pp.dir)
				v+=w*c;
				ds+=w*s;
				wt+=w;
			}
		}
	}
	if(wt<=0){
		deriv=Point(0,0,0);
		return 1;
	}
	deriv=dir*(-ds/wt);   // every cell's derivative is along dir
	return v/wt;
}

void TNgullies::eval()
{
	if(!right)
		return;
	if(!isEnabled() || CurrentScope->rpass() || CurrentScope->shader()
			|| CurrentScope->texture() || images.building()){
		right->eval();
		return;
	}
	double a[12]={10,4,0.03,1.5,1,0.25,2,0,1,0,0,0};  // defaults
	getargs(left,a,12);
	double scale=a[0], orders=a[1], depth=a[2], slope=a[3], branch=a[4],
		   atten=a[5], lac=a[6], bias=a[7], shape=a[8], balance=a[9],
		   spacing=clamp(a[10],0,1), skew=a[11];
	if(lac<1.01) lac=1.01;
	bool fast=(options & FAST)!=0;   // cheaper slope samples (see above)
	// amplitude of each octave relative to the one before (as TNnoise H)
	double gain=pow(lac,-atten);

	Point4D p4=TheNoise.get_point();
	Point p(p4.x,p4.y,p4.z);
	double F0=pow(2.0,scale);
	// SCALE: depth is relative to the gully cell size, so the same depth
	// looks the same at any Start: depth 1 is a tenth of the cell width.
	// The noise sphere has radius 0.5, so a cell is 2/F0 planet radii
	// across, and heights are in units of hscale radii. The slope (below)
	// is then measured against that fixed unit, not against depth, so
	// Bias and Density don't change with Depth.
	extern double Hscale;
	double sunit=0;   // height unit of the slope (0: depth)
	if((options & SCALE) && Hscale>0){
		sunit=0.1*2.0/(F0*Hscale);
		depth*=sunit;
	}

	// tangent frame on the noise sphere (center 0.5,0.5,0.5)
	Point nrm=p-Point(0.5,0.5,0.5);
	if(nrm.length()<=0)
		nrm=Point(0,0,1);
	nrm=nrm.normalize();
	Point up=fabs(nrm.z)<0.9?Point(0,0,1):Point(1,0,0);
	Point t1=up.cross(nrm).normalize();
	Point t2=nrm.cross(t1);

	// slope of expr: central differences across half a gully cell (one-
	// sided ones measure the slope h/2 away, which shifts the cut to one
	// side of narrow features such as crater walls)
	// Height-map textures (Texture(..,HMAP,..)) look up Theta, Phi rather
	// than the noise point, so those move to each sample too (else an
	// Htmap would show no slope and get no gullies). The noise point is
	// rectangular(Theta,Phi) on a 0.5 sphere: x=-cos(phi)cos(theta),
	// y=sin(phi), z=cos(phi)sin(theta); offsets are applied as differences
	// so Theta keeps its range.
	double h=0.25/F0;
	double z[4];
	Point tv[4]={t1,t2,t1*-1.0,t2*-1.0};
	double th0=Theta, ph0=Phi;
	Point c0=p-Point(0.5,0.5,0.5);
	double r0=c0.length();
	double pth=r0>0?atan2(c0.z,-c0.x)*DPR:0;
	double pph=r0>0?asin(clamp(c0.y/r0,-1,1))*DPR:0;
	// sample distance for the craters' LOD (see gullies_slope_size): the
	// noise sphere has radius 0.5. Nested in the slope samples of another
	// gullies, the larger distance applies
	double slope_size=gullies_slope_size;
	int slope_lod=gullies_slope_lod;
	gullies_slope_lod=0;
	for(int i=0;i<4;i++){
		Point q=p+tv[i]*h;
		Point4D q4(q.x,q.y,q.z,p4.w);
		Point cq=q-Point(0.5,0.5,0.5);
		double rq=cq.length();
		if(r0>0 && rq>0){
			double dth=atan2(cq.z,-cq.x)*DPR-pth;
			if(dth>180) dth-=360;
			else if(dth<-180) dth+=360;
			Theta=th0+dth;
			Phi=ph0+asin(clamp(cq.y/rq,-1,1))*DPR-pph;
		}
		TheNoise.push(q4);
		SPUSH;
		int slope_pass=gullies_slope_pass;
		if(fast)
			gullies_slope_pass=1;
		gullies_slope_size=max(slope_size,2*h);
		right->eval();
		gullies_slope_size=slope_size;
		gullies_slope_pass=slope_pass;
		z[i]=S0.pvalid()?S0.p.z:S0.s;
		SPOP;
		TheNoise.pop();
		Theta=th0;
		Phi=ph0;
	}
	// skew compares the samples with the center, so with FAST that needs
	// the same detail as them (with the craters' noise, the noise would read
	// as curvature): one more sample, at the point itself
	// So does it when the samples skipped small craters (gullies_slope_lod):
	// the point's own craters would read as curvature
	bool slope_skipped=gullies_slope_lod!=0;
	gullies_slope_lod=slope_lod||slope_skipped;
	bool zsample=(fast || slope_skipped) && skew!=0 && depth>0 && orders>0;
	double zc=0;
	if(zsample){
		SPUSH;
		int slope_pass=gullies_slope_pass;
		if(fast)
			gullies_slope_pass=1;
		gullies_slope_size=max(slope_size,2*h);
		right->eval();
		gullies_slope_size=slope_size;
		gullies_slope_pass=slope_pass;
		zc=S0.pvalid()?S0.p.z:S0.s;
		SPOP;
	}
	right->eval();   // last, so S0 and Td are those of the point itself
	double base=S0.pvalid()?S0.p.z:S0.s;
	if(!zsample)
		zc=base;
	if(depth<=0 || orders<=0)
		return;

	// slope in cell units: the rise across a cell, in units of depth
	// (with SCALE, of a tenth of a cell width: depth 1)
	Point g=(t1*(z[0]-z[2])+t2*(z[1]-z[3]))/(2*h);
	// skew: add back the error of the first version's one-sided samples
	// (1: as much). That is the curvature along t1 and t2, which keeps its
	// sign across a valley floor or crest while the slope flips: the slope
	// doesn't vanish there (no uncut strip) and gullies on both sides lean
	// the same way (twisted). Its direction follows the t1,t2 frame.
	// Where the ground is convex (crests, the tops of ravines) the slope
	// is small and the nudge took over, so gullies ran along the frame
	// rather than downhill (streaks): there each component is softly
	// capped at the slope (n|g|/(n+|g|)). Valley floors (concave) keep
	// the full nudge, which is what keeps them cut.
	if(skew!=0){
		double gl=g.length();
		double cv[2]={z[0]+z[2]-2*zc, z[1]+z[3]-2*zc};
		for(int i=0;i<2;i++){
			double n=cv[i]*(skew/h);
			if(cv[i]<0 && gl+fabs(n)>0)
				n*=gl/(gl+fabs(n));
			g=g+tv[i]*n;
		}
	}
	g=g/(F0*(sunit>0?sunit:depth));

	// octaves allowed by the level of detail (as TNnoise: frequency
	// 2^k up to Td.level/2+4), the last one faded in
	double kmax=Td.level>0?Td.level*0.5+4:1e6;
	double lstep=log(lac)/log(2.0);
	double kslope=slope>1?log(slope)/log(2.0):0;

	double sum=0, atot=0, wtot=0, amp=1, f=1;
	Point hd(0,0,0);
	for(int i=0;i<(int)ceil(orders);i++){
		double k=scale+i*lstep+kslope;
		double fade=clamp(kmax-k,0,1)*clamp(orders-i,0,1);
		if(fade<=0)
			break;
		// across the slope, slope (density) gullies per cell. Gentle
		// slopes get weaker gullies (weight w=m/(1+m)) and, with spacing,
		// fewer of them: spacing 0 keeps density everywhere (finely
		// textured), 1 scales it by w (the first version: fewer, larger
		// gullies on gentle slopes). Thinning alone made a ridge band
		// along crests, where the slope passes through zero; the weight
		// fades that out. A sign flip of the direction there doesn't
		// matter (the stripes are cosines).
		Point sv=g+hd*branch;
		double m=sv.length();
		double w=m/(1+m);
		double q=1-spacing+spacing*w;
		Point dir=m>0?sv.cross(nrm)*(slope*q/m):Point(0,0,0);
		Point d;
		double v=gully_octave(p*(F0*f),dir,d);
		sum+=fade*amp*v;
		atot+=fade*amp;
		wtot+=fade*amp*w;
		// twist: the weight w weakens it on gentle slopes; spacing 1 drops
		// that, as the first version (stronger bending down the slopes)
		hd=hd+d*(fade*amp*f*((1-spacing)*w+spacing));
		amp*=gain;
		f*=lac;
	}
	if(atot<=0)
		return;
	double wt=wtot/atot;   // gully strength 0 (flat) .. 1 (steep)
	// 1 on ridges and flat ground, -1 in the gullies: cut 0..depth
	double c=clamp(0.5*(1-sum/atot),0,1);
	// shape: >1 narrow gullies between rounded ridges, <1 wide gullies
	// meeting at sharp crests
	if(shape>0 && shape!=1)
		c=pow(c,shape);
	// balance: take off the average cut, so the ridges between gullies
	// rise as much as the gullies sink and a slope keeps its mean height
	// (without it the walls sink by about depth/2 and leave a moat where
	// they meet flat ground). The mean of c^shape for c=(1-cos)/2 is
	// gamma(shape+1/2)/(sqrt(pi)*gamma(shape+1)), 1/2 for shape 1.
	if(balance>0){
		double s=shape>0?shape:1;
		double cmean=tgamma(s+0.5)/(sqrt(PI)*tgamma(s+1));
		c-=balance*cmean;
	}
	// weak gullies on gentle slopes and at crests: with balance the cut
	// fades to 0 about the slope's mean height, so crests get no lip
	double cut=depth*c*wt;
	// slope bias: half depth where the base slope is bias (rise across a
	// cell in gully depths), fading to none on flat ground
	if(bias>0){
		double m2=g.dot(g);
		cut*=m2/(m2+bias*bias);
	}
	if(S0.pvalid())
		S0.p.z=base-cut;
	else
		S0.s=base-cut;
}
