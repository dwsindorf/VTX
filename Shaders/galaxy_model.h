// ########## begin galaxy_model.h #########################
// Structured galaxy model shared by the volumetric outside view
// (galaxy_vol.frag) and its stars (galaxy_stars.vert): see galaxy_vol.frag
// for the components. galaxy(p) returns the emission at p (normalized
// galaxy coordinates); it also sets Dust (dust density) and Arms (0..1,
// how much p is in a spiral arm / star forming region).

uniform float gv_iR;   // 1/galaxy radius (scene units)
uniform vec4 gv_type;  // type (0 elliptical, 1 spiral, 2 barred, 3 flocculent, 4 globular), steps, seed, 0
uniform vec4 gv_disk;  // scale length, scale height, brightness, outer radius
uniform vec4 gv_bulge; // radius, flattening (y/x), brightness, 0
uniform vec4 gv_bar;   // half length, axis ratio, brightness, angle (rad)
uniform vec4 gv_arms;  // arms, pitch (rad), width (fraction of arm spacing), contrast
uniform vec4 gv_arms2; // start radius, flocculence, warp, rotation (rad)
uniform vec4 gv_dust;  // strength, lane offset (fraction of arm spacing), thickness (x scale height), filaments
uniform vec4 gv_hii;   // brightness of the red nebulae, size of the star forming regions (1: default), young star brightness, their density (0..1: share of the places that have one)
uniform vec4 gv_view;  // gain, stretch (gamma), radius of the arm pattern (x outer radius), brightness of the white star clusters
uniform vec3 gv_cbulge;
uniform vec3 gv_cdisk;
uniform vec3 gv_carm;
uniform vec4 gv_dust2;   // galaxy radius in dust units, pixel angle, milky way clouds ampl, nurseries ampl (Structure tab)
uniform vec3 gv_chii;    // nebulae (glowing clouds of the star nurseries)
uniform vec3 gv_ccluster; // clusters of young stars (knots along the arms, nebula cores)
uniform vec3 gv_cdust;  // dust glow (infrared images): light per unit of dust
uniform vec4 gv_shape;  // Density tab Arms: disk warp (-1..1), arm lift, stretch in the arms, stretch between them
uniform vec4 gv_shape2; // Density tab Arms: lift waves (along the arms), star light between the arms,
                        // young stars inner radius; Lighting tab: dust lit by the core
uniform float gv_dspread; // Lighting tab Dust Spread: tendrils of dust.expr out of the lanes (0: none)

#ifndef PI
#define PI    3.14159265
#endif
#define TWOPI 6.28318531

// 3D simplex noise (Ashima Arts / Stefan Gustavson, MIT license), -1..1
vec3 gv_mod289(vec3 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 gv_mod289(vec4 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 gv_perm(vec4 x){ return gv_mod289(((x*34.0)+1.0)*x); }
float snoise(vec3 v){
    const vec2 C=vec2(1.0/6.0,1.0/3.0);
    const vec4 D=vec4(0.0,0.5,1.0,2.0);
    vec3 i=floor(v+dot(v,C.yyy));
    vec3 x0=v-i+dot(i,C.xxx);
    vec3 g=step(x0.yzx,x0.xyz);
    vec3 l=1.0-g;
    vec3 i1=min(g.xyz,l.zxy);
    vec3 i2=max(g.xyz,l.zxy);
    vec3 x1=x0-i1+C.xxx;
    vec3 x2=x0-i2+C.yyy;
    vec3 x3=x0-D.yyy;
    i=gv_mod289(i);
    vec4 p=gv_perm(gv_perm(gv_perm(i.z+vec4(0.0,i1.z,i2.z,1.0))
            +i.y+vec4(0.0,i1.y,i2.y,1.0))+i.x+vec4(0.0,i1.x,i2.x,1.0));
    float n_=0.142857142857;
    vec3 ns=n_*D.wyz-D.xzx;
    vec4 j=p-49.0*floor(p*ns.z*ns.z);
    vec4 x_=floor(j*ns.z);
    vec4 y_=floor(j-7.0*x_);
    vec4 x=x_*ns.x+ns.yyyy;
    vec4 y=y_*ns.x+ns.yyyy;
    vec4 h=1.0-abs(x)-abs(y);
    vec4 b0=vec4(x.xy,y.xy);
    vec4 b1=vec4(x.zw,y.zw);
    vec4 s0=floor(b0)*2.0+1.0;
    vec4 s1=floor(b1)*2.0+1.0;
    vec4 sh=-step(h,vec4(0.0));
    vec4 a0=b0.xzyw+s0.xzyw*sh.xxyy;
    vec4 a1=b1.xzyw+s1.xzyw*sh.zzww;
    vec3 p0=vec3(a0.xy,h.x);
    vec3 p1=vec3(a0.zw,h.y);
    vec3 p2=vec3(a1.xy,h.z);
    vec3 p3=vec3(a1.zw,h.w);
    vec4 norm=inversesqrt(vec4(dot(p0,p0),dot(p1,p1),dot(p2,p2),dot(p3,p3)));
    p0*=norm.x; p1*=norm.y; p2*=norm.z; p3*=norm.w;
    vec4 m=max(0.6-vec4(dot(x0,x0),dot(x1,x1),dot(x2,x2),dot(x3,x3)),0.0);
    m=m*m;
    return 42.0*dot(m*m,vec4(dot(p0,x0),dot(p1,x1),dot(p2,x2),dot(p3,x3)));
}
float fbm3(vec3 p){
    return 0.5*snoise(p)+0.25*snoise(p*2.03+3.1)+0.125*snoise(p*4.11+7.7);
}
float fbm2(vec3 p){ // smoother: two octaves
    return 0.6*snoise(p)+0.3*snoise(p*2.03+3.1);
}
float sech2(float x){
    float e=exp(-2.0*abs(x));
    return 4.0*e/((1.0+e)*(1.0+e));
}
// arm profile 0..1 at spiral phase a (arm centers at multiples of 2pi/m)
float arm_profile(float a, float m, float w){
    float u=fract(a*m/TWOPI+0.5)-0.5; // -0.5..0.5 of the arm spacing
    return exp(-(u*u)/(w*w));
}
// asymmetric arm: sharp on the inside (width win, toward the center: the
// side of the dust lane), fading slowly on the outside (wout)
float arm_profile2(float a, float m, float win, float wout){
    float u=fract(a*m/TWOPI+0.5)-0.5;
    float w=u>0.0?win:wout;
    return exp(-(u*u)/(w*w));
}

// ---- dust clouds from the galaxy's dust.expr (SKY_DUST, as the night sky
// in galaxy.frag): Noise(id) calls of noise_funcs.h, orders limited by the
// pixel footprint at the sample (EyeDist), mapped to a cloud amount with
// the range for that level of detail (StarTree::make_dust_table()) ----
float EyeDist=1.0;   // distance of the sample from the eye (normalized)
float StepLen=0.0;   // length of the path the sample stands for (normalized; 0: a point)
#if defined(SKY_DUST) || defined(SKY_HAZE) || defined(SKY_HII) || defined(SKY_ARMS)
#include "utils.h"
vec4 Vertex1=vec4(0.5,0.5,0.5,0.0);
vec4 Vertex2=vec4(0.0);
vec4 Constants1=vec4(0.0);
vec3 v1;
uniform float freqmip;
#define DENSITY Constants1.z
#include "noise_funcs.h"
#endif
#ifdef SKY_HAZE
// light of the unresolved stars from the galaxy's milkyway.expr (Sky tab
// Clouds, as the night sky): the light for DENSITY 1 (1+expr; Galaxy::
// setVolumeProgram()) scales the haze in and
// between the arms; coordinates and level of detail as the dust
float haze_light(vec3 p){
    float s=gv_dust2.x;
    float foot=max(EyeDist*gv_dust2.y*2.0*s,1e-6);
    Vertex1=vec4(p*s+0.5,log2(0.5/foot));
    v1=Vertex1.xyz;
    Constants1=vec4(0.0,0.0,1.0,0.0);
    return clamp(1.0+0.4*vec4(SKY_HAZE).x,0.0,3.0); // (the noise in it: around 0)
}
#endif
#ifdef SKY_HII
// shape of the star nurseries from the galaxy's nursery.expr (Sky tab Star
// nurseries): coordinates and level of detail as the dust (units of
// 1000 ly); its 5..95% range (Galaxy::nurseryRange()) mapped to -0.8..0.8,
// as the built in knot noise it replaces. The range is found
// for each level of detail (orders dropped at a distance change it)
#define HII_LODS 10
uniform float gv_hiir[2*HII_LODS]; // per level w=0..9: value at 5%, 1/(95% - 5%)
float hii_noise(vec3 p){
    float s=gv_dust2.x;
    // (half a pixel: the nurseries are small bright knots; at 2 pixels,
    // as the dust, small ones vanished in a distant view)
    float foot=max(EyeDist*gv_dust2.y*0.5*s,1e-6);
    Vertex1=vec4(p*s+0.5,log2(0.5/foot));
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
    float v=vec4(SKY_HII).x;
    float t=clamp(Vertex1.w,0.0,float(HII_LODS-1));
    int i0=int(t), i1=min(i0+1,HII_LODS-1);
    float lo=mix(gv_hiir[2*i0],gv_hiir[2*i1],t-float(i0));
    float sc=mix(gv_hiir[2*i0+1],gv_hiir[2*i1+1],t-float(i0));
    return gv_dust2.w*(-0.8+1.6*(v-lo)*sc); // (Ampl: contrast, more and brighter clouds)
}
#endif
#ifdef SKY_ARMS
// shape of the arms from the galaxy's arms.expr (Structure tab Arm shape):
// the noise bends the arms (a phase shift), in coordinates of the galaxy
// radius (1). 3D, with y the height above the (warped) disk: the large
// orders are near the same through the thin disk (the arms bend as a
// whole), the fine ones (scale ~ the disk thickness) change with height.
// In 2D (the same at all heights) every fine bend became a thin wall
// through the whole disk: vertical streaks in views from above. Orders
// limited by the footprint of the sample, as the dust (no aliasing from
// long steps far away)
float arms_noise(vec3 p){
    vec2 o=gv_type.z*vec2(0.173,0.291); // (a different shape per galaxy)
    float foot=max(EyeDist*gv_dust2.y*2.0,1e-6); // 2 pixels (galaxy radius units)
    foot=max(foot,0.3*StepLen);
    Vertex1=vec4(p.x+0.5+o.x,p.y+0.5,p.z+0.5+o.y,log2(0.5/foot));
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
    return clamp(vec4(SKY_ARMS).x,-3.0,3.0);
}
#endif
#ifdef SKY_DUST
uniform vec4 sky_dtab[SKY_NTAB]; // lo, 1/(hi-lo), cloud scale, flat value (>=0)
uniform vec4 sky_dp;     // first w, 1/w step, dust unit (ly)
float sky_cloud(float v, vec4 e){
    if(e.w>=0.0)
        return e.w;
    float d=clamp((v-e.x)*e.y,0.0,1.0);
    d=max(d-0.5,0.0);
    return e.z*8.0*d*d;
}
// cloud amount (0..2, mean ~ the table's flat value) at p (normalized)
// - DustN: the expression's value in its 5..95% range (0..1; 0.5 where
//   the table has a flat value). The range is found without the noise
//   amplitude and offset arguments: with them the value goes past 1, and
//   that becomes the web, dust filaments across the disk
float DustN=0.5;
float dust_cloud(vec3 p){
    DustN=0.5;
    float s=gv_dust2.x;
    float foot=max(EyeDist*gv_dust2.y*2.0*s,1e-6); // 2 pixels (dust units)
    // a sample that stands for a long stretch of the ray (grazing views
    // from close by): clouds at the scale of the step, not one fine
    // sample of them (grainy from pixel to pixel)
    foot=max(foot,0.3*StepLen*s);
    float w=log2(0.5/foot);
    float t=clamp((w-sky_dp.x)*sky_dp.y,0.0,float(SKY_NTAB-1));
    int i0=int(t);
    int i1=min(i0+1,SKY_NTAB-1);
    if(sky_dtab[i0].w>=0.0 && sky_dtab[i1].w>=0.0)
        return mix(sky_dtab[i0].w,sky_dtab[i1].w,t-float(i0));
    Vertex1=vec4(p*s+0.5,w);
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
    float val=vec4(SKY_DUST).x;
    float n0=sky_dtab[i0].w>=0.0?0.5:clamp((val-sky_dtab[i0].x)*sky_dtab[i0].y,0.0,4.0);
    float n1=sky_dtab[i1].w>=0.0?0.5:clamp((val-sky_dtab[i1].x)*sky_dtab[i1].y,0.0,4.0);
    DustN=mix(n0,n1,t-float(i0));
    return mix(sky_cloud(val,sky_dtab[i0]),sky_cloud(val,sky_dtab[i1]),t-float(i0));
}
#endif

// regions in the disk plane: soft blobs at random places (cells of 1/freq),
// radius rad (in cells): they grow and shrink in place with rad, where
// scaled noise would slide away from the center
vec2 gv_hash2(vec2 p){
    p=vec2(dot(p,vec2(127.1,311.7)),dot(p,vec2(269.5,183.3)));
    return fract(sin(p)*43758.5453);
}
float blobs(vec2 x, float freq, float rad, float s, float occ){
    x=x*freq+s;
    vec2 g=floor(x), f=fract(x);
    float m=0.0;
    for(int j=-1;j<=1;j++)
    for(int i=-1;i<=1;i++){
        vec2 o=vec2(float(i),float(j));
        vec2 h=gv_hash2(g+o);
        float e=fract(h.x*17.31+h.y*5.73);
        if(e<occ){ // (uneven: not every cell has one)
            vec2 d=o+0.15+0.7*h-f;
            float rr=rad*(0.6+0.8*fract(e*7.3+h.y));
            m=max(m,exp(-dot(d,d)/(rr*rr)));
        }
    }
    return m;
}

// noise in spiral coordinates: features stretched along the arms (log
// radius lr) and fine across them (phase, taken on a circle: no seam where
// the angle wraps). along: features per unit of log radius; across:
// features per turn of phase (m*k: k per arm spacing)
float spiral_noise(float lr, float phase, float along, float across, float s){
    float c=across/TWOPI;
    return fbm2(vec3(lr*along,cos(phase)*c,sin(phase)*c)+s);
}

// galaxy at p: rgb emission; dust density in Dust, arm factor in Arms
float Dust;
#ifdef SKY_ENV
// night sky samples (galaxy_sample.frag): the dust the dust expression's
// value adds per unit of it (galaxy.frag applies them): the web, Dust
// Spread, and the lanes' wide profile that Dust Spread is cut from
float EnvWeb=0.0, EnvSpread=0.0, EnvWide=0.0;
// Dust Lit: the light the dust scatters per unit of it (galaxy.frag adds
// it with its clouds: lit clumps, as the outside view)
float EnvLit=0.0;
#endif
float Arms;
bool  DustOnly=false; // only Dust wanted (galaxy_stars.vert: the dust toward the eye): no young disk light
int   T;     // type (gv_type.x)

// point for the detail noise, stretched along the arms by S (Density tab
// Stretch, Gaps): unwinding the spiral (S 0..0.5) turns movement along an arm
// into a short radial one; then (0.5..1) the radius is squeezed toward the
// middle of the disk as well
vec3 stretch_point(float S, float r, float theta, float lr, float pitch, float y){
    float t=theta-min(2.0*S,1.0)*0.95/tan(pitch)*lr;
    float c=1.0-1.6*max(S-0.5,0.0);
    float rs=c*r+(1.0-c)*0.5*gv_disk.w;
    return vec3(rs*cos(t),y,rs*sin(t));
}

// out of the plane (Density tab Arms): the outer disk bends up on one side
// and down on the other (an integral sign warp: Warp), and the arms rise
// above or sink below the plane, undulating along their length (Lift);
// smooth, from the plain spiral, so the point stars can follow it
float warp_y(vec2 xz){
    if(gv_shape.x==0.0 && gv_shape.y<=0.0)
        return 0.0;
    float rout=gv_disk.w;
    float r=length(xz);
    float s=clamp((r/rout-0.25)/0.75,0.0,1.0);
    if(s<=0.0)
        return 0.0;
    float seed=gv_type.z;
    float theta=atan(xz.y,xz.x);
    float r0=max(gv_arms2.x,0.02);
    float lr=log(max(r,0.2*r0)/r0);
    float phase=theta-lr/tan(gv_arms.y)-(T==2?gv_bar.w:gv_arms2.w);
    float a=seed*1.3+0.7;
    // (Warp signed: which side bends up; Lift: Waves up and down along
    // each arm per e-fold of radius)
    return rout*s*(0.3*gv_shape.x*s*sin(theta-a)+0.3*gv_shape.y*cos(phase+gv_shape2.x*lr+seed*2.1));
}

// bounds of the model (normalized): a slab around disks, a box around
// ellipsoids; false if the ray misses
// (the bulge glow reaches well beyond its radius: clipping it left a flat
// top in edge-on views)
bool gv_bounds(vec3 o, vec3 d, out float tnear, out float tfar){
    float H;
    if(T==0 || T==4 || T==6)
        H=1.0;
    else if(T==7)
        H=max(0.5,max(10.0*gv_disk.y,8.0*gv_bulge.x*gv_bulge.y));
    else
        H=max(10.0*gv_disk.y,8.0*gv_bulge.x*gv_bulge.y);
    if(T!=0 && T!=4 && T!=6) // (warped disk, lifted arms)
        H+=gv_disk.w*(0.3*abs(gv_shape.x)+0.3*max(gv_shape.y,0.0));
    float B=T==7?1.6:1.1; // peculiar: the distortion pulls the disk out
    vec3 bmin=vec3(-B,-H,-B), bmax=vec3(B,H,B);
    vec3 inv=1.0/d;
    vec3 t0=(bmin-o)*inv, t1=(bmax-o)*inv;
    vec3 tn=min(t0,t1), tf=max(t0,t1);
    tnear=max(max(tn.x,tn.y),max(tn.z,0.0));
    tfar=min(tf.x,min(tf.y,tf.z));
    return tfar>tnear;
}

// ellipticals (0) and globular clusters (4)
vec3 ellipsoid(vec3 p){
    float seed=gv_type.z;
    float q=gv_bulge.y;
    float Re=max(gv_bulge.x,1e-3);
    float s=length(vec3(p.x,p.y/q,p.z))/Re;
    float rho;
    float edge=1.0-smoothstep(0.55,1.0,length(p)); // fades out inside the bounds
    if(T==0) // de Vaucouleurs-like, soft center
        rho=exp(-3.0*pow(s+0.02,0.5))/(s+0.08)*edge;
    else{    // King-like: flat core, steep edge at the rim
        rho=pow(1.0+s*s,-1.5)*edge;
        // resolved stars: sparse bright points
        float g=snoise(p*260.0+seed);
        rho*=0.55+6.0*pow(max(g,0.0),6.0);
    }
    if(T==0 && gv_dust.x>0.0){ // a few dust filaments near the center
        float f=fbm3(p*5.0+seed*1.3);
        float ridge=clamp(1.0-4.0*abs(f),0.0,1.0);
        Dust=0.05*gv_dust.x*ridge*ridge*exp(-length(p)/(0.6*Re))/Re;
    }
    Arms=0.0;
    return gv_bulge.z*rho*gv_cbulge/Re;
}

// irregular (6): lumpy thick disk, clumps of young stars and HII regions
vec3 irregular(vec3 p){
    float seed=gv_type.z;
    float Rd=gv_disk.x, hz=gv_disk.y;
    float r=length(p.xz);
    float lump=fbm3(p*vec3(1.6,2.0,1.6)+seed);
    float shape=exp(-length(vec3(p.x,p.y*0.6,p.z))/Rd)*smoothstep(-0.4,0.3,lump+0.2);
    shape*=1.0-smoothstep(0.5,1.0,length(p)); // fades out inside the bounds
    shape*=sech2(p.y/hz)/(2.0*hz);
    vec3 L=0.5*gv_disk.z*shape*gv_cdisk;
    float clump=max(fbm3(p*4.0+seed*2.3)+0.15,0.0);
    float young=shape*clump*clump*10.0;
    L+=gv_hii.z*gv_arms.w*young*gv_carm;
#ifdef SKY_HII
    float k=max(hii_noise(p),0.0);
#else
    float k=max(snoise(p*12.0+seed*3.7),0.0);
#endif
    L+=gv_hii.x*pow(k,4.0)*8.0*shape*(0.2+clump)*gv_chii;
    Arms=clamp(clump*2.0,0.0,1.0)*smoothstep(0.0,0.3,lump+0.2);
    if(gv_dust.x>0.0){
        float f=fbm3(p*6.0+seed*5.3);
        Dust=0.5*gv_dust.x*shape*clamp(1.0-3.0*abs(f),0.0,1.0);
    }
    return L;
}

// bulge and bar of the disk galaxies (p: the point, pc: before the
// peculiar distortion, hz: disk scale height)
vec3 bulge_bar(vec3 p, vec3 pc, float hz){
    vec3 L=vec3(0.0);
    // ---- bulge ----
    float Rb=max(gv_bulge.x,1e-3);
    vec3 pb=T==7?pc:p;  // peculiar: the bulge stays put, the disk is pulled
    if(T!=2 && T!=5){   // slightly elliptical core
        float c=cos(gv_bar.w), s=sin(gv_bar.w);
        pb.xz=vec2((c*pb.x+s*pb.z)*0.8,(-s*pb.x+c*pb.z)*1.25);
    }
    float sb=length(vec3(pb.x,pb.y/gv_bulge.y,pb.z))/Rb;
    float bul=exp(-3.0*pow(sb+0.02,0.5))/(sb+0.1)/Rb;
    // soft glow around the core (flatter than the bulge: no wide halo
    // above the disk in edge-on views)
    float sg=length(vec3(pb.x,pb.y/(0.4*gv_bulge.y),pb.z))/Rb;
    bul+=(T==2?0.35:1.0)*(0.08*exp(-sg/1.5)+1.5*exp(-sb/0.5)+0.3*exp(-sb))/Rb*(1.0-smoothstep(0.4,0.9,length(pb)));
    vec3 cb=T==7?mix(gv_cbulge,gv_carm,0.6):gv_cbulge; // peculiar: starburst core
    L+=gv_bulge.z*bul*cb;

    // ---- bar ----
    if(T==2 && gv_bar.z>0.0){
        float c=cos(gv_bar.w), s=sin(gv_bar.w);
        vec2 bp=vec2(c*p.x+s*p.z,-s*p.x+c*p.z);
        float bl=max(gv_bar.x,1e-3);
        float sbar=length(vec3(bp.x/bl,bp.y/(bl*gv_bar.y),p.y/(2.0*hz+0.2*bl*gv_bar.y)));
        float bar=exp(-2.0*sbar*sbar)*(1.0-smoothstep(0.8,1.7,sbar))*0.6/(bl*gv_bar.y);
        // wider faint glow around it
        float sb2=length(vec3(bp.x/(1.15*bl),bp.y/(1.4*bl*gv_bar.y),p.y/(2.0*hz+0.2*bl*gv_bar.y)));
        bar+=exp(-1.6*sb2*sb2)*(1.0-smoothstep(0.8,1.5,sb2))*0.07/(bl*gv_bar.y); // soft elliptical glow
        L+=gv_bar.z*bar*gv_cbulge;
    }
    return L;
}

// disk galaxies: spiral (1), barred (2), flocculent (3), lenticular (5),
// peculiar (7)
vec3 disk_galaxy(vec3 p){
    float seed=gv_type.z;
    vec3 L=vec3(0.0);
    vec3 pc=p;
    if(T==7){ // tidal distortion (smooth): lopsided pull, extra winding of
              // the outer disk, bent (warped) disk
        float rr=length(p.xz);
        float a=seed*2.3;
        vec2 pull=vec2(cos(a),sin(a));
        float th=atan(p.z,p.x);
        float wind=0.5*rr*rr;
        float c=cos(wind), s=sin(wind);
        p.xz=vec2(c*p.x-s*p.z,s*p.x+c*p.z);
        p.xz-=0.14*pull*rr*rr;
        p.y-=0.08*rr*rr*sin(th-a);
    }
    float r=length(p.xz);
    float Rd=gv_disk.x, hz=gv_disk.y;
    float Rb=max(gv_bulge.x,1e-3); // (lenticular dust rings, as bulge_bar())
    float rout=gv_disk.w;
    float taper=1.0-smoothstep(0.6*rout,1.1*rout,r);
    float y=p.y-warp_y(p.xz); // (height above the warped disk)
    // nothing but the bulge (and bar) beyond the rim (taper 0) or far above
    // or below the thickest layer of the disk (sech^2 < 1e-5 of its peak:
    // stars, dust): most of the samples of oblique views, none of the noise
    if(r>1.1*rout || abs(y)>6.5*hz*max(1.0,gv_dust.x>0.0?gv_dust.z:0.0)){
        Arms=0.0;
        return bulge_bar(p,pc,hz);
    }
    float theta=atan(p.z,p.x);

    // ---- spiral phase ----
    float m=gv_arms.x;
    float pitch=gv_arms.y;
    float r0=max(gv_arms2.x,0.02);
    float lr=log(max(r,0.2*r0)/r0);
    float phase=theta-lr/tan(pitch)-(T==2?gv_bar.w:gv_arms2.w); // barred: arms leave the ends of the bar
    vec3 q=vec3(p.x,0.0,p.z)*0.9+seed;
    // built-in structure of the unresolved light (streaks, spurs, ragged
    // arm edges, clumps, star clouds) scales with the Structure tab Milky
    // Way clouds Ampl (1: as designed, 0: smooth); the arm warp is the
    // Density tab Noise amplitude
    float sk=clamp(gv_dust2.z,0.0,1.5);
    // Structure tab Arm shape (Ampl x preset in gv_arms2.z): irregular
    // arms (fixed in the disk): bends, kinks and an uneven pitch along each
    // arm from the arms.expr noise, and a lopsided disk (the arms more
    // open on one side)
    float dw=(T==2?0.5*smoothstep(1.0,2.0,r/r0):1.0)*gv_arms2.z;
#ifdef SKY_ARMS
    float bend=0.6*dw*arms_noise(vec3(p.x,y,p.z));
#else
    float bend=0.5*dw*fbm2(q);
    bend+=0.9*dw*snoise(vec3(lr*1.6,0.7*cos(theta),0.7*sin(theta))+seed*3.1);
#endif
    phase+=bend;
    phase+=0.5*min(dw,0.8)*lr*cos(theta-seed*1.9);
    // ragged arm edges: the arms diffuse unevenly into the gaps
    if(T!=3 && T!=5)
        phase+=sk*0.11*TWOPI/m*fbm3(vec3(p.x,0.0,p.z)*7.0+seed*2.7);
    // arm width: a fraction of the arm spacing, which shrinks toward the
    // center: wider (in phase) there, so the arms keep more of their width
    float w=gv_arms.z;
    if(T!=3)
        w=min(w*clamp(pow(0.5/max(r,0.05),0.7),0.8,2.2),0.3);
    float arms=0.0;   // arm haze (wide, asymmetric)
    float crest=0.0;  // bright ridge of the arm
    float edge=0.0;   // inner edge of the arm: star forming regions
    // points for the detail noise (clouds, HII): partly unwound, so the
    // features are stretched along the arms (Density tab Stretch: in the
    // arms, ps, and between them; 0..0.5: unwound up to fully, where
    // they run 1/sin(pitch) times longer than across, 0.5..1: and squeezed
    // radially, up to 5 times more)
    float tb=0.07*snoise(vec3(p.x,0.0,p.z)*5.0+seed*4.7); // (and bent: wisps, not cells)
    vec3 ps=stretch_point(gv_shape.z,r,theta+tb,lr,pitch,y);
    float sec=T==2?0.0:0.55;       // strength of the secondary arms (barred: two arms only)
    // where the arm stretch applies (a little wider than the arms)
    float am=T==5?1.0:max(arm_profile(phase,m,1.6*w),sec*arm_profile(phase+PI/m,m,1.3*w));
    // dust and haze: one sample, stretched from the gaps' amount to the
    // arms' (was a sample of each, blended: twice the noise)
    float sm=mix(gv_shape.w,gv_shape.z,am);
    vec3 pm=abs(gv_shape.z-gv_shape.w)>1e-3 && T!=5?stretch_point(sm,r,theta+tb,lr,pitch,y):ps;
    // star nurseries and clusters: stretched with the arms (none at the
    // default 0.1), and more tied to the stretched dust clouds
    float sn=max(gv_shape.z-0.1,0.0);
    vec3 pn=stretch_point(sn,r,theta,lr,pitch,y);
    float sd=clamp(2.0*sn,0.0,1.0);
    float sec2=T==2?0.0:0.85;      // and of their dust lanes, star forming regions
    float doff=0.12*gv_dust.y*TWOPI/m; // phase offset of the dust lane (near the center of the arm, with the star nurseries)
    float rin=T==2?gv_bar.x:r0;    // arms and dust start outside the core
    // structure between the arms: fine streaks stretched along them
    float feat=sk*(spiral_noise(lr,phase,7.0,m*7.0,seed*7.7)+0.5*spiral_noise(lr,phase,16.0,m*16.0,seed*8.3));
    float streak=smoothstep(-0.1,0.7,feat);
    // spurs: short arm fragments at a larger pitch angle, branching off the
    // arms into the gaps
    float spurs=0.0;
    if(T!=3 && T!=5){
        float sp=theta-lr/tan(min(2.2*pitch,1.1))+0.4*fbm2(q*2.0+3.3);
        spurs=arm_profile(sp,m*3.0,0.16)*smoothstep(-0.1,0.5,spiral_noise(lr,phase,2.5,m*2.0,seed*4.3));
        spurs*=smoothstep(0.6*rin,1.6*rin,r)*(T==2?0.4:1.0)*min(sk,1.0);
    }
#ifdef SKY_ENV
    float dc=1.0;     // (model samples for the night sky: it adds the clouds)
#else
    float dc=0.5;     // dust clouds (stretched a little along the arms: ps)
#endif
    float wc=0.0;     // dust expression value in its range (DustN): >1 the web
    float dlit=0.25;  // the dust's side toward the core (1: facing it)
#ifdef SKY_DUST
    if(T!=5 && (gv_dust.x>0.0 || gv_hii.x>0.0)){
        dc=dust_cloud(pm);
        wc=DustN;
        // Lighting tab Dust Lit: which side of the clouds faces the core
        // (a second sample a little closer to it: denser outward, lit)
        if(gv_shape2.w>0.0 && dc>0.02){
            float ri=max(r-0.012,0.01);
            float dci=dust_cloud(stretch_point(sm,ri,theta+tb,log(max(ri,0.2*r0)/r0),pitch,y));
            dlit=clamp(0.25+4.0*(dc-dci),0.0,1.0);
        }
        // in patches and feathers along the arms, not an even network
        float patch=spiral_noise(lr,phase,4.5,m*3.0,seed*5.9)+0.5*spiral_noise(lr,phase,10.0,m*8.0,seed*2.9);
        dc*=1.7*smoothstep(-0.35,0.6,patch);
    }
#endif
#ifdef SKY_ENV
    // night sky samples: the patches of the clouds too (smooth, at the
    // scale of the arms: the samples resolve them), the night sky's clouds
    // (galaxy.frag) take the place of dust_cloud()
    if(T!=5 && gv_dust.x>0.0){
        float patch=spiral_noise(lr,phase,4.5,m*3.0,seed*5.9)+0.5*spiral_noise(lr,phase,10.0,m*8.0,seed*2.9);
        dc=1.7*smoothstep(-0.35,0.6,patch);
    }
#endif
    if(T==3){ // flocculent: many short arm segments
        // noise along the arms (log radius) and across them (phase, as
        // a circle: no seam where the angle wraps)
        float a=arm_profile(phase,m,w*1.3);
        float c=m/TWOPI;
        float seg=snoise(vec3(lr*2.2,cos(phase)*c,sin(phase)*c)+seed*1.7);
        arms=a*smoothstep(-0.2,0.35,seg);
        arms*=smoothstep(0.7*r0,1.2*r0,r);
        crest=arms;
        edge=arms;
    }
    else if(T!=5){
        float win=1.1*w, wout=min(2.1*w,0.36);
        if(T==2){ win*=0.5; wout*=0.5; } // narrower, well defined arms
        arms=max(arm_profile2(phase,m,win,wout),sec*arm_profile2(phase+PI/m,m,0.8*win,0.8*wout));
        crest=max(arm_profile(phase,m,0.45*w),sec*arm_profile(phase+PI/m,m,0.35*w));
        edge=max(arm_profile(phase+0.8*doff,m,0.5*w),sec2*arm_profile(phase+PI/m+0.8*doff,m,0.45*w));
        float floc=gv_arms2.y;
        if(floc>0.0){ // brighter and fainter stretches along the arms
            float along=phase*m*0.6;
            float seg=fbm2(vec3(cos(along)*2.0,lr*5.0,sin(along)*2.0)+seed*1.7);
            float f=smoothstep(-0.3,0.4,seg);
            arms=mix(arms,arms*(0.4+0.6*f),floc);
            crest=mix(crest,crest*f,floc);
            edge=mix(edge,edge*f,floc);
        }
        // soft star clouds (stretched along the arms)
        arms*=clamp(0.9+0.3*sk*fbm2(ps*vec3(9.0,4.0,9.0)+seed*3.9),0.0,1.2);
        // (barred: brightest where they leave the bar, fainter along their length)
        float fade=T==2?smoothstep(0.8*rin,1.05*rin,r)*mix(1.0,0.5,smoothstep(0.2,1.1,lr)):smoothstep(0.6*rin,1.6*rin,r);
        arms*=fade;
        crest*=fade;
        edge*=fade;
    }

    // the arm pattern ends at the Twist radius: a smooth disk beyond it
    float ra=gv_view.z*rout;
    float af=T==5?1.0:1.0-smoothstep(0.8*ra,1.1*ra,r);
    arms*=af;
    crest*=af;
    edge*=af;
    spurs*=af;
    // Density tab Young: no young stars inside this radius (arms, their
    // haze, clusters, nurseries, the bright catalog stars): a smooth older
    // disk inside, the young stars pushed out to the outer arms
    float yin=gv_shape2.z>0.0?smoothstep(0.7*gv_shape2.z,1.3*gv_shape2.z,r):1.0;
    arms*=yin;
    crest*=yin;
    edge*=yin;
    spurs*=yin;

    // ---- old disk ----
    float zd=sech2(y/hz)/(2.0*hz);
    float gap=T==2?0.2:1.0;  // barred: darker between the bar and the arms, between the arms
    float old=exp(-r/Rd)*zd*taper*(T==2?0.55*mix(0.3,1.0,smoothstep(0.8*rin,1.2*rin,r)):1.0)*(T==5?1.0:(0.24+0.1*streak+0.06*spurs)*(1.0-0.6*arms)); // (the arms: the arm color)
    // Density tab Between: star light between the arms (1: as above)
    float gd=T==5?1.0:mix(gv_shape2.y,1.0,clamp(arms,0.0,1.0));
    L+=gv_disk.z*old*gd*gv_cdisk;

    // ---- young disk + HII ----
    if(gv_hii.z>0.0 && !DustOnly){
        float hy=0.5*hz;
        float zy=sech2(y/hy)/(2.0*hy);
        float ybase=exp(-r/(1.9*Rd))*zy*taper;
        // haze of unresolved stars:
        // - between the arms (and their faint outer wings, spurs): the
        //   disk color
        // - the arms and their ridge: the arm color
        float hgap=(gap*(0.55+0.35*streak)*smoothstep(0.6*rin,1.6*rin,r)+0.45*spurs)*(1.0-0.75*arms)*gv_shape2.y; // (inside Young: all of the haze, the disk color)
        float harm=0.55*arms+0.2*crest;
        float haze=hgap+harm;
        float young=ybase*haze;
        if(young>1e-4){ // star clouds: stretched along the arms
            float clump=sk*spiral_noise(lr,phase,5.0,m*6.0,seed*2.1);
            young*=clamp(0.8+0.5*clump,0.0,1.4);
#ifdef SKY_HAZE
            young*=haze_light(pm);
#endif
        }
        L+=gv_hii.z*gv_arms.w*young*(hgap*gv_cdisk+harm*gv_carm)/max(haze,1e-5);
        if(ybase*crest>1e-3){
            // bright blue-white knots along the ridge of the arms: clusters
            // of young stars, in uneven groups (most in barred galaxies)
            float fc=36.0;
            vec3 cp=vec3(pn.x,y*3.0,pn.z)*fc+seed*9.1;
            float kc=snoise(cp)+0.5*snoise(cp*2.3+4.7);
            float cg=1.4*blobs(pn.xz,11.0,0.42*gv_hii.y,seed*1.9,gv_hii.w);
            float cl=smoothstep(0.35,1.0,kc);
            L+=min(gv_dust2.w,1.5)*gv_view.w*gv_hii.z*gv_arms.w*ybase*crest*cl*cl*cg*(T==2?40.0:14.0)*gv_ccluster;
        }
        if(gv_hii.x>0.0 && ybase*edge>1e-3){
            // HII regions (star nurseries): glowing red clouds with
            // white clusters of young stars, in uneven groups where the
            // dust clouds of the lane meet the arm
            float f=T==2?29.0:19.0; // barred: small knots along the thin arms
#ifdef SKY_HII
            float k=hii_noise(vec3(pn.x,y*3.0,pn.z)); // (flat: thin like the young disk)
#else
            vec3 hp=vec3(pn.x,y*3.0,pn.z)*f+seed*3.3;
            float k=snoise(hp)+0.5*snoise(hp*2.6+5.1)+0.25*snoise(hp*6.1+9.3);
#endif
            float grp=1.8*blobs(pn.xz,8.0,0.55*gv_hii.y,seed*6.1,gv_hii.w);
            grp*=mix(0.3,0.1,sd)+(0.9+0.6*sd)*min(dc,1.6);
            float glow=smoothstep(0.22,0.98,k);
            float core=smoothstep(0.75,1.2,k);
            float knot=(34.0*glow*glow+80.0*core)*grp*(T==2?0.6:1.0);
            L+=gv_hii.x*knot*exp(-r/(2.2*Rd))*0.6*zy*taper*edge*mix(gv_chii,gv_ccluster,0.85*core);
        }
    }

    L+=bulge_bar(p,pc,hz);

    // ---- dust: along the inner edge of the arms (lenticular: a ring) ----
    if(gv_dust.x>0.0){
        float hd=gv_dust.z*hz;
        float zdu=sech2(y/hd)/(2.0*hd);
        float lane;
        float envweb=0.0,envspr=0.0,envwide=0.0; // (SKY_ENV: see below)
        if(T==5){ // faint rings
            float rr=(r-2.5*Rb)/(0.5*Rb);
            float rr2=(r-4.0*Rb)/(0.6*Rb);
            lane=0.5*exp(-rr*rr)+0.25*exp(-rr2*rr2);
        }
        else{
            float pd=phase; // (the lanes' phase)
#if defined(SKY_DUST) || defined(SKY_ENV)
            // clouds of the dust expression (fine, like real photos and
            // the night sky), more of them along the inner edge of the arms
            // (stretched a little along them: ps)
            float ln=max(arm_profile(pd+doff,m,0.45*w),sec2*arm_profile(pd+PI/m+doff,m,0.4*w));
            // wisps inside of the lane (toward the next arm in)
            float wisp=arm_profile2(pd+doff,m,0.7*w,0.9*w); // (in and beside the arm)
            // (all of it from the clouds: a floor, ln*0.15, was a smooth
            // band along every lane that the dust expression didn't shape)
            lane=ln*dc*1.8+(T==2?0.2:0.3)*wisp*dc+0.02*dc;
            // dark streaks between the arms (between the bright ones)
            lane+=0.1*smoothstep(0.1,0.7,-feat)*(0.4+0.6*dc)*(1.0-arms);
            // web: where the dust expression's amplitude and offset push it
            // past its range, dust filaments across the whole disk
            lane+=0.5*smoothstep(0.95,1.4,wc)*(1.0-0.5*arms);
#ifdef SKY_ENV
            // night sky samples: the web and Dust Spread depend on the dust
            // expression's value, which galaxy.frag has per pixel: their
            // amplitudes and the lanes' wide profile go to it (EnvWeb etc.)
            envweb=0.5*(1.0-0.5*arms);
            if(gv_dspread>0.0){
                float s=gv_dspread;
                float wl=(0.45+2.5*s)*w;
                envwide=max(arm_profile(pd+doff,m,wl),sec2*arm_profile(pd+PI/m+doff,m,0.9*wl));
                envspr=1.6*min(3.0*s,1.0)*(1.0-0.7*ln);
            }
#endif
#ifdef SKY_DUST
            // Lighting tab Dust Spread: tendrils of the dust expression
            // reaching out of the lanes into the gaps. The expression's value
            // is added to a wide profile of the lanes and the sum cut at a
            // level: dust where the lanes or the noise are high (the ridges
            // of a NABS noise: filaments running out of the lanes), not only
            // inside the lanes (the clouds above: noise x lane). Its value
            // before the patches (wc): not tied to the arms
            if(gv_dspread>0.0){
                float s=gv_dspread;
                float wl=(0.45+2.5*s)*w;
                float wide=max(arm_profile(pd+doff,m,wl),sec2*arm_profile(pd+PI/m+doff,m,0.9*wl));
                float v=wide+2.0*s*(clamp(wc,0.0,1.5)-0.5);
                float td=smoothstep(0.55,0.85,v);
                lane+=1.6*min(3.0*s,1.0)*td*(1.0-0.7*ln);
            }
#endif
#else
            // narrow lanes along the inner edge of the arms, broken into
            // long segments (noise stretched along the arms)
            lane=arm_profile(pd+doff,m,0.4*w);
            float seg=spiral_noise(lr,pd,6.0,m*10.0,seed*5.1);
            lane*=mix(1.0,smoothstep(-0.3,0.25,seg)*1.3,gv_dust.w);
            // feathers: thin spurs crossing the gaps between the arms at a
            // larger pitch angle
            float ps=theta-lr/tan(min(2.5*pitch,1.2))+0.3*gv_arms2.z*fbm2(q);
            float spur=arm_profile(ps,m*4.0,0.08);
            spur*=smoothstep(0.0,0.45,spiral_noise(lr,phase,3.0,m*3.0,seed*4.3));
            lane+=0.6*spur*(1.0-arms)*gv_dust.w;
#endif
        }
        // none in the core
        float inner=T==5?smoothstep(0.4*Rb,2.0*Rb,r):smoothstep(0.7*rin,1.7*rin,r);
        float base=T==5?0.0:0.03;
        lane*=af;
        Dust=gv_dust.x*exp(-r/(2.8*Rd))*zdu*taper*inner*(base+lane);
#ifdef SKY_ENV
        {
            float fm=gv_dust.x*exp(-r/(2.8*Rd))*zdu*taper*inner*af; // (lane*=af)
            EnvWeb=fm*envweb;
            EnvSpread=fm*envspr;
            EnvWide=envwide;
        }
#endif
        // Lighting tab Dust Lit: the dust scatters the light of the core
        // (falling off with distance from it), reddened, most on the side
        // facing it
        if(gv_shape2.w>0.0){
            float Rb2=max(gv_bulge.x,0.02);
            float ic=gv_bulge.z*Rb2/(r*r+Rb2*Rb2);
#ifdef SKY_ENV
            // (the clouds' lit side: dlit up to 1 there, ~0.4 on average)
            EnvLit=gv_shape2.w*0.05*0.4*ic;
#else
            L+=gv_shape2.w*0.05*Dust*dlit*ic*gv_cbulge*vec3(1.0,0.75,0.5);
#endif
        }
    }
    Arms=arms;
    return L;
}

vec3 galaxy(vec3 p){
    Dust=0.0;
    Arms=0.0;
#ifdef SKY_ENV
    EnvWeb=EnvSpread=EnvWide=EnvLit=0.0;
#endif
    vec3 L;
    if(T==0 || T==4)
        L=ellipsoid(p);
    else if(T==6)
        L=irregular(p);
    else
        L=disk_galaxy(p);
    return L+gv_cdust*Dust; // (dust glow: Render tab Dust color)
}

