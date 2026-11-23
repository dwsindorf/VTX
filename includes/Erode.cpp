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
//   gullies(start,levels,depth,density,twist,atten,delf,bias,shape)expr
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
//   depth      maximum depth of the gullies (units of expr)        0.03
//   density    gullies per cell on steep ground (fewer on gentle
//              slopes, none on flat ground)                         1.5
//   twist      how much finer gullies follow the coarser ones         1
//   atten      depth falloff: each octave delf^-atten as deep         1
//   delf       frequency ratio between octaves                        2
//   bias       slope bias: half depth where the ground rises bias
//              gully depths across a cell (0: off)                    0
//   shape      cut profile exponent (>1 rounded ridges, <1 sharp)     1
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
	if(options & DISABLE)
		strcat(s,"DISABLE,");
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

// one octave at cell coordinate q: the stripe value (-1..1, -1 in a
// gully) and its derivative (cell units), for the across-slope vector dir
static double gully_octave(Point q, Point dir, Point &deriv)
{
	int ci=(int)floor(q.x+0.5), cj=(int)floor(q.y+0.5), ck=(int)floor(q.z+0.5);
	double v=0, wt=0;
	Point dv(0,0,0);
	double r[3];
	for(int i=-1;i<=1;i++)
		for(int j=-1;j<=1;j++)
			for(int k=-1;k<=1;k++){
				gully_jitter(ci+i,cj+j,ck+k,r);
				Point pp(q.x-(ci+i+0.5*r[0]),q.y-(cj+j+0.5*r[1]),q.z-(ck+k+0.5*r[2]));
				double w=exp(-2.0*pp.dot(pp));
				double m=2*PI*pp.dot(dir);
				v+=w*cos(m);
				dv=dv-dir*(w*sin(m));
				wt+=w;
			}
	if(wt<=0){
		deriv=Point(0,0,0);
		return 1;
	}
	deriv=dv/wt;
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
	double a[9]={10,4,0.03,1.5,1,1,2,0,1};  // defaults
	getargs(left,a,9);
	double scale=a[0], orders=a[1], depth=a[2], slope=a[3], branch=a[4],
		   atten=a[5], lac=a[6], bias=a[7], shape=a[8];
	if(lac<1.01) lac=1.01;
	// amplitude of each octave relative to the one before (as TNnoise H)
	double gain=pow(lac,-atten);

	Point4D p4=TheNoise.get_point();
	Point p(p4.x,p4.y,p4.z);
	double F0=pow(2.0,scale);

	// tangent frame on the noise sphere (center 0.5,0.5,0.5)
	Point nrm=p-Point(0.5,0.5,0.5);
	if(nrm.length()<=0)
		nrm=Point(0,0,1);
	nrm=nrm.normalize();
	Point up=fabs(nrm.z)<0.9?Point(0,0,1):Point(1,0,0);
	Point t1=up.cross(nrm).normalize();
	Point t2=nrm.cross(t1);

	// slope of expr: forward differences half a gully cell apart
	double h=0.5/F0;
	double z[2];
	Point tv[2]={t1,t2};
	for(int i=0;i<2;i++){
		Point q=p+tv[i]*h;
		Point4D q4(q.x,q.y,q.z,p4.w);
		TheNoise.push(q4);
		SPUSH;
		right->eval();
		z[i]=S0.pvalid()?S0.p.z:S0.s;
		SPOP;
		TheNoise.pop();
	}
	right->eval();   // last, so S0 and Td are those of the point itself
	double base=S0.pvalid()?S0.p.z:S0.s;
	if(depth<=0 || orders<=0)
		return;

	// slope in cell units: the rise across a cell, in units of depth
	Point g=(t1*(z[0]-base)+t2*(z[1]-base))/h;
	g=g/(F0*depth);

	// octaves allowed by the level of detail (as TNnoise: frequency
	// 2^k up to Td.level/2+4), the last one faded in
	double kmax=Td.level>0?Td.level*0.5+4:1e6;
	double lstep=log(lac)/log(2.0);
	double kslope=slope>1?log(slope)/log(2.0):0;

	double sum=0, atot=0, amp=1, f=1;
	Point hd(0,0,0);
	for(int i=0;i<(int)ceil(orders);i++){
		double k=scale+i*lstep+kslope;
		double fade=clamp(kmax-k,0,1)*clamp(orders-i,0,1);
		if(fade<=0)
			break;
		// across the slope, m/(1+m) x slope gullies per cell: none on
		// flat ground, up to slope on steep ground (so steep terrain
		// doesn't make them finer than the cells)
		Point sv=g+hd*branch;
		double m=sv.length();
		Point dir=sv.cross(nrm)*(slope/(1+m));
		Point d;
		double v=gully_octave(p*(F0*f),dir,d);
		sum+=fade*amp*v;
		atot+=fade*amp;
		hd=hd+d*(fade*amp*f);
		amp*=gain;
		f*=lac;
	}
	if(atot<=0)
		return;
	// 1 on ridges and flat ground, -1 in the gullies: cut 0..depth
	double c=clamp(0.5*(1-sum/atot),0,1);
	// shape: >1 narrow gullies between rounded ridges, <1 wide gullies
	// meeting at sharp crests
	if(shape>0 && shape!=1)
		c=pow(c,shape);
	double cut=depth*c;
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
