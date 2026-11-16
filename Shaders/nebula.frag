// ########## begin nebula.frag #########################
// Volumetric emission nebula (Nebula::render_object()): a ray march through
// a model in normalized coordinates (radius 1):
//  - gas: billows and filaments (domain warped noise) in a soft envelope
//  - stars inside it: they light the gas around them (emission where it is
//    ionized: the gas color, toward the core color where the light is
//    strong; scattered light: the reflection color) and blow a cavity
//  - dust: dark clouds and lanes that absorb and redden the light behind
//  - astro photo stretch and exposure
varying vec3 Dir;
varying vec3 Org;

uniform float nb_iR;       // 1/radius (scene units)
uniform vec4 nb_shape;     // gas density, dust, turbulence, detail (noise frequency)
uniform vec4 nb_view;      // gain, stretch, steps, seed
uniform vec4 nb_light;     // cavity radius, star brightness, stars, 0
uniform vec4 nb_axes;      // axis lengths x,y,z of the envelope (the longest 1), asymmetry
uniform vec4 nb_pil[5];    // pillars: direction from the brightest star, tip distance (x cavity radius)
uniform vec4 nb_stars[8];  // position (normalized), luminosity
uniform vec4 nb_view2;     // star size, color saturation, shells (rings), their sharpness (0..1)
// value distributions of the noise expressions (gas, dust, warp): 9 values
// each, at equal shares of the values (0, 1/8 .. 1)
uniform vec3 nb_nlod;       // gas, dust, warp noise: 1 with NLOD (all orders at any distance)
uniform float nb_cdf[216];  // 3 expressions x 8 levels of detail x 9 values
uniform vec3 nb_cgas;
uniform vec3 nb_ccore;
uniform vec3 nb_crefl;

// 3D simplex noise (Ashima Arts / Stefan Gustavson, MIT license), -1..1
vec3 nb_mod289(vec3 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 nb_mod289(vec4 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 nb_perm(vec4 x){ return nb_mod289(((x*34.0)+1.0)*x); }
float nb_snoise(vec3 v){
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
    i=nb_mod289(i);
    vec4 p=nb_perm(nb_perm(nb_perm(i.z+vec4(0.0,i1.z,i2.z,1.0))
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
#define NB_FIT 0.62   // size of the model in the bounds (nb_gas())
float StepLen=0.0; // length of the ray the sample stands for (normalized)
float EyeDist=1.0; // distance of the sample from the eye (normalized)
uniform vec4 nb_shape2;    // shell (0 cloud .. 1 hollow shell), pixel angle, pillar thickness (0..1), pillars

// fractal noise of p*f (f: features per unit), n octaves
// - octaves finer than the samples along the ray (StepLen) or than two
//   pixels fade out: they can't be resolved and show as grain
float nb_fbm(vec3 p, float f, vec3 off, int n){
    float lim=max(2.5*StepLen,EyeDist*nb_shape2.y*3.0)/NB_FIT; // (model units)
    float a=0.5, sum=0.0;
    vec3 x=p*f+off;
    for(int i=0;i<5;i++){
        if(i>=n)
            break;
        float k=clamp(1.0/(f*lim)-0.5,0.0,1.0); // wavelength 1/f
        if(k<=0.0)
            break;
        sum+=a*k*nb_snoise(x);
        x=x*2.03+3.1;
        f*=2.03;
        a*=0.5;
    }
    return sum;
}

float Dust;   // dust density at the last nebula() point
// ---- editable noise (NB_GAS, NB_DUST: the gas.expr and dust.expr of the
// nebula, Nebula::setProgram()): Noise(id) calls of noise_funcs.h, orders
// limited by the pixel footprint at the sample ----
#if defined(NB_GAS) || defined(NB_DUST) || defined(NB_WARP)
#include "utils.h"
vec4 Vertex1=vec4(0.5,0.5,0.5,0.0);
vec4 Vertex2=vec4(0.0);
vec4 Constants1=vec4(0.0);
vec3 v1;
uniform float freqmip;
#define DENSITY Constants1.z
#include "noise_funcs.h"
// noise value -> its rank among the values of the expression (0..1)
// - whatever the expression, its ranks are spread evenly: the same share
//   of the nebula gets each level, so changing its orders, amplitude or
//   offset changes the shapes, not the amount or the brightness
float nb_rank1(float v, int b){
    if(v<=nb_cdf[b])
        return 0.0;
    for(int i=1;i<9;i++){
        float hi=nb_cdf[b+i];
        if(v<hi){
            float lo=nb_cdf[b+i-1];
            return (float(i-1)+(v-lo)/max(hi-lo,1e-9))/8.0;
        }
    }
    return 1.0;
}
// e: expression (0 gas, 1 dust, 2 warp); the distribution for the level of
// detail of the last noise point (Vertex1.w: levels 1.5 apart)
float nb_rank(float v, int e){
    float t=clamp(Vertex1.w/1.5,0.0,7.0);
    int l0=int(t);
    int l1=l0<7?l0+1:7;
    return mix(nb_rank1(v,(e*8+l0)*9),nb_rank1(v,(e*8+l1)*9),t-float(l0));
}
// noise point for q (normalized, warped): two noise units to the radius
// at detail 2
void nb_noise_point(vec3 q, float off, float nlod){
    float s=nb_shape.w;
    // (2 pixels, or the sample spacing along the ray: noise units)
    float foot=max(max(EyeDist*nb_shape2.y*2.0,0.12*StepLen)*s/NB_FIT,1e-6);
    Vertex1=vec4(q*s+0.5+off,nlod>0.5?30.0:log2(0.5/foot));
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
}
// noise point of the warp: one noise unit to the radius of the model
void nb_warp_point(vec3 p, float off){
    float foot=max(max(EyeDist*nb_shape2.y*2.0,0.35*StepLen)/NB_FIT,1e-6);
    Vertex1=vec4(p+0.5+off,nb_nlod.z>0.5?30.0:log2(0.5/foot));
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
}
#endif

// ---- the model ----
// Clouds of gas with the dust in them: dense gas is opaque. They are seen
// by the light of the stars that reaches them: the faces toward a star
// glow, what lies behind dense gas is in shadow. Around the stars the gas
// is cleared: a cavity with a dense wall, and pillars left standing in it.

// values of the last nb_gas() point
vec3  G_q;      // warped point
vec3  G_w;      // warp noise
float G_env;    // gas envelope
float G_envd;   // dust envelope (reaches farther out)
float G_edge;   // fade at the bounds
float G_flux0;  // light of the brightest star (unshadowed)
float G_flux;   // light of the other stars
float G_white;  // shell: 1 at the inner edge of a ring .. 0 outward
float G_env0;   // envelope without the shell
float G_cav;    // 0 in the cavities .. 1 outside (pillars count as outside)

// gas density at p (normalized). full: with the filaments (the samples of
// the view); else the clouds alone (the samples toward a star: shadows)
float nb_gas(vec3 p, bool full){
    float seed=nb_view.w;
    float turb=nb_shape.z;
    float f=nb_shape.w;
    // domain warp: billows drawn out into sheets and filaments
    // the model is NB_FIT of the bounds across: room for its lobes, a
    // lopsided or a tall shape (it filled the bounds and was cut to a ball)
    float edge=1.0-smoothstep(0.8,0.99,length(p));
    p*=1.0/NB_FIT;
#ifdef NB_WARP
    // the warp noise of the nebula (warp.expr), at three places: x,y,z
    vec3 w;
    nb_warp_point(p,0.31*seed);
    w.x=vec4(NB_WARP).x;
    nb_warp_point(p,0.31*seed+13.7);
    w.y=vec4(NB_WARP).x;
    nb_warp_point(p,0.31*seed+27.1);
    w.z=vec4(NB_WARP).x;
    w=vec3(nb_rank(w.x,2),nb_rank(w.y,2),nb_rank(w.z,2))*2.0-1.0;
#else
    vec3 w=vec3(nb_snoise(p*0.9+seed),nb_snoise(p*0.9+seed+13.7),nb_snoise(p*0.9+seed+27.1));
#endif
    vec3 q=p+0.3*turb*w;
    // irregular outline: lobes and bays
    float r=length(q/nb_axes.xyz)*(1.0+0.5*turb*nb_snoise(p*1.4+seed*2.9));
    // lopsided: thin on the +x side, where the stars are (their cavity
    // breaks out there: an open bay)
    r*=1.0+0.55*nb_axes.w*q.x/max(length(q),1e-3);
    float env=1.0-smoothstep(0.2,0.95,r);
    float envd=1.0-smoothstep(0.45,1.0,r);
    envd*=edge;
    G_q=q; G_w=w; G_envd=envd; G_edge=edge;
    G_env=0.0; G_flux0=0.0; G_flux=0.0; G_cav=1.0; G_white=0.0; G_env0=0.0;
    if(envd<=0.0)
        return 0.0;
    // shell: the gas in a thin layer around a cavity (bubble, remnant)
    G_env0=env*edge;
    float sh=nb_shape2.x;
    if(sh>0.0){
        // one or more concentric shells, each a little out of round; the
        // inner ones are closer to the star: brighter, toward the core color
        // concentric cylinders around the vertical (y) axis, open at both
        // ends: seen down the axis, rings with a clear view through the
        // middle; from the side, a band. Their radius: the distance from
        // the axis; their length: the Height of the nebula
        float rc=length(q.xz)/nb_axes.x*r/max(length(q/nb_axes.xyz),1e-4);
        // the star threw most of its gas out along the axis: what is left is
        // a dense belt around its waist, and thin lobes that open out along
        // the axis (a tall shell: an hourglass from the side)
        float hh=0.5*nb_axes.y;
        float ya=abs(q.y)/hh;
        float tall=smoothstep(0.7,1.4,nb_axes.y);
        float rw=rc/(1.0+tall*ya*ya);
        // rings: each starts at a sharp inner edge, where it is brightest
        // and whitish, and fades outward into the gas color; clear inside
        // the innermost one
        int nr=int(clamp(nb_view2.z,1.0,4.0)+0.5);
        float sp=nr>1?0.46/float(nr):0.38;   // spacing
        float shl=0.0, wh=0.0;
        for(int k=0;k<4;k++){
            if(k>=nr)
                break;
            float rk=0.3+sp*float(k);
            float rr=rw*(1.0+0.07*nb_snoise(p*1.5+seed*1.3+7.3*float(k))); // a little out of round
            float x=(rr-rk)/sp;
            float ew=mix(0.4,0.03,nb_view2.w), dk=mix(1.3,5.0,nb_view2.w); // inner edge, fade outward
            float pk=smoothstep(-ew,0.0,x)*exp(-dk*max(x,0.0));
            if(pk>shl){
                shl=pk;
                wh=smoothstep(-ew,0.0,x)*exp(-2.0*dk*max(x,0.0));
            }
        }
        G_white=wh*sh;
        shl*=1.0-smoothstep(mix(0.6,0.75,tall),1.0,ya);
        shl*=mix(1.0,0.4,tall*smoothstep(0.1,0.7,ya)); // (thin lobes)
        env=mix(env,1.8*min(shl,1.2)*(1.0-smoothstep(0.8,0.98,rc)),sh);
    }
    env*=edge;
    G_env=env;
    // stars: light and cavities
    float cav=1.0;
    int ns=int(nb_light.z+0.5);
    for(int i=0;i<8;i++){
        if(i>=ns)
            break;
        vec3 d=q-nb_stars[i].xyz;
        float d2=dot(d,d);
        float lum=nb_stars[i].w;
        float fl=lum/(d2+0.01);
        if(i==0)
            G_flux0=fl;
        else
            G_flux+=fl;
        float rc=nb_light.x*(0.5+0.5*lum);
        cav*=smoothstep(0.55*rc,rc,sqrt(d2)+0.25*rc*w.x);
    }
    // pillars: a few thick columns of dense gas left standing in the cavity
    // of the brightest star, on its wall, pointing at the star
    float pil=0.0;
    int np=int(nb_shape2.w+0.5);
    if(np>0 && ns>0){
        float pam=nb_shape2.z;
        float rc0=max(nb_light.x,0.05);
        vec3 dv=q-nb_stars[0].xyz;
        float lump=full?nb_fbm(q,1.75/rc0,vec3(seed*4.1),3):0.0; // lumpy outline
        for(int k=0;k<5;k++){
            if(k>=np)
                break;
            vec3 u=nb_pil[k].xyz;
            float tipd=rc0*nb_pil[k].w;
            float based=1.3*rc0;                       // in the cavity wall
            float al=dot(dv,u);                        // distance from the star along the pillar
            float dist=length(dv-al*u);                // and from its axis
            float t=(al-tipd)/(based-tipd);            // 0 at the tip .. 1 at the wall
            float wd=rc0*mix(0.08,0.24,clamp(t,0.0,1.4))*(0.5+pam);
            wd*=0.45+0.55*smoothstep(-0.03,0.3,t);     // rounded tip
            dist+=0.9*wd*lump;
            pil=max(pil,(1.0-smoothstep(0.7*wd,wd,dist))*smoothstep(-0.06,0.03,t));
        }
    }
    G_cav=max(cav,pil);
    // clouds
#ifdef NB_GAS
    nb_noise_point(q,0.37*seed,nb_nlod.x);
    float big=1.5*nb_rank(vec4(NB_GAS).x,0);
#else
    float big=clamp(0.55+0.9*nb_fbm(q,f,vec3(seed*1.7),4),0.0,1.5);
#endif
    big=mix(big,1.0,0.2*nb_shape2.x); // (shell: more even rings)
    float gas=1.1*big*big;
    if(full){ // sheets and filaments
        float n2=nb_fbm(q,f*1.7,seed*3.1+0.5*w,4);
        float ridge=clamp(1.0-2.2*abs(n2),0.0,1.0);
        gas+=(1.0-0.3*nb_shape2.x)*ridge*ridge*big;
    }
    // the cavity is clear; its wall is dense (the gas swept out of it)
    float wall=4.0*cav*(1.0-cav);
    gas*=env*cav*cav*(1.0+1.5*wall);
    // pillars: dense whatever the clouds are there
    gas=max(gas,5.0*pil*edge*(0.5+0.6*big));
    return gas*nb_shape.x;
}

// emission at p (normalized); the extinction there in Dust
vec3 nebula(vec3 p){
    Dust=0.0;
    float gas=nb_gas(p,true);
    float envd=G_envd;
    if(envd<=0.0)
        return vec3(0.0);
    vec3 q=G_q, w=G_w;
    float edge=G_edge, env=G_env, cav=G_cav;
    float white=G_white, env0=G_env0;
    float flux0=G_flux0*nb_light.y, flux=G_flux*nb_light.y;
    float seed=nb_view.w;
    float f=nb_shape.w;
    // dust clouds of their own, besides the dust in the gas
#ifdef NB_DUST
    nb_noise_point(q+0.2*w,0.53*seed+7.1,nb_nlod.y);
    float dc=smoothstep(0.55,0.9,nb_rank(vec4(NB_DUST).x,1));
#else
    float dn=nb_fbm(q,f*1.5,seed*5.3+0.4*w,3);
    float dc=smoothstep(0.08,0.45,dn);
#endif
    float thin=mix(1.0,0.12,nb_shape2.x); // (a shell is thin gas: translucent)
    Dust=nb_shape.y*(0.22*thin*gas+0.5*envd*dc*cav);
    // light of the brightest star that reaches p: through the gas between
    float Ts=1.0;
    int ns=int(nb_light.z+0.5);
    if(ns>0 && (gas>0.02 || Dust>0.02)){
        vec3 sv=nb_stars[0].xyz-q;
        float len=length(sv);
        float sl=StepLen, ed=EyeDist;
        const int NSH=4;
        StepLen=NB_FIT*len/float(NSH);
        float tau=0.0;
        for(int i=0;i<NSH;i++)
            tau+=nb_gas(p+NB_FIT*sv*((float(i)+0.6)/float(NSH)),false);
        Ts=exp(-0.22*thin*nb_shape.y*tau*len/float(NSH));
        StepLen=sl; EyeDist=ed;
    }
    // the gas glows where it is lit: toward the core color where the light
    // is strong, deeper in color where it is faint; a little light from
    // everywhere, so the shadows aren't black
    float lit=(flux0+0.35*flux)*Ts+0.03; // (the other stars: about the same shadows)
    float hot=smoothstep(5.0,35.0,(flux0+0.35*flux)*Ts);
    vec3 cg=mix(nb_cgas*nb_cgas,nb_cgas,smoothstep(0.3,5.0,lit));
    // (shell: the inner edge of each ring whitish and brighter)
    vec3 cl=mix(mix(cg,nb_ccore,hot),nb_crefl,white); // (the Reflect color)
    vec3 L=gas*lit*cl*0.6*(1.0+2.5*white);
    // star light scattered by the dust
    L+=Dust*min((flux0+0.35*flux)*Ts,50.0)*nb_crefl*0.03;
    // the thin hot gas left in the cavity
    // (shell: fainter, the view through the middle stays clear)
    L+=(1.0-cav)*env0*min(flux0,12.0)*nb_ccore*0.03*(1.0-0.75*nb_shape2.x);
    // (per unit of the bounds: the model is NB_FIT of them across)
    Dust/=NB_FIT;
    return L/NB_FIT;
}

void main(void) {
    vec3 d=normalize(Dir);
    vec3 o=Org*nb_iR;
    // bounding sphere
    float b=dot(o,d);
    float c=dot(o,o)-1.0;
    float h=b*b-c;
    if(h<=0.0){
        gl_FragData[0]=vec4(0.0);
        gl_FragData[1]=vec4(0.0);
        return;
    }
    h=sqrt(h);
    float tnear=max(-b-h,0.0), tfar=-b+h;
    if(tfar<=tnear){
        gl_FragData[0]=vec4(0.0);
        gl_FragData[1]=vec4(0.0);
        return;
    }
    int N=int(nb_view.z);
    float span=tfar-tnear;
    float ds=span/float(N);
    // jitter of the samples (interleaved gradient noise: an even pattern,
    // no clumps of grain)
    float jit=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(0.06711056,0.00583715))));
    // eye inside: samples close together near the eye, farther apart
    // with distance
    bool inside=tnear<=0.0;
    float t=tnear+jit*ds;
    vec3 L=vec3(0.0);
    vec3 tau=vec3(0.0);
    const vec3 ext=vec3(0.6,0.8,1.0); // dust reddens: blue absorbed most
    // the stars themselves: transmission up to each one
    int ns=int(nb_light.z+0.5);
    vec3 Ts[8];
    float ts[8];
    for(int i=0;i<8;i++){
        Ts[i]=vec3(0.0);
        ts[i]=dot(NB_FIT*nb_stars[i].xyz-o,d);
    }
    for(int i=0;i<160;i++){
        if(i>=N)
            break;
        if(inside){
            float ua=float(i)/float(N), ub=float(i+1)/float(N), um=(float(i)+jit)/float(N);
            t=span*um*um;
            ds=span*(ub*ub-ua*ua);
        }
        EyeDist=t;
        StepLen=ds;
        vec3 e=nebula(o+d*t);
        vec3 Tr=exp(-tau*ext);
        L+=e*Tr*ds;
        for(int k=0;k<8;k++)
            if(k<ns && ts[k]>t)
                Ts[k]=Tr;
        tau+=vec3(Dust*ds);
        if(Tr.r<0.003)
            break;
        t+=ds;
    }
    for(int k=0;k<8;k++){
        if(k>=ns || ts[k]<=tnear)
            continue;
        vec3 sp=NB_FIT*nb_stars[k].xyz-o;
        float ss=max(nb_view2.x*nb_view2.x,1e-3); // (size^2)
        float b2=max(dot(sp,sp)-ts[k]*ts[k],0.0);
        L+=Ts[k]*nb_stars[k].w*min(nb_light.y,1.5)*vec3(0.85,0.92,1.0)*(1.2e-4*ss/(b2+2e-5*ss)+4e-4*ss/(b2+4e-4*ss)*(1.0-smoothstep(0.0,0.006*ss,b2)));
    }
    // astro photo stretch and exposure
    L=pow(max(L,vec3(0.0)),vec3(nb_view.y));
    vec3 col=1.0-exp(-nb_view.x*L);
    // color saturation (around the brightness)
    float lum=dot(col,vec3(0.3,0.5,0.2));
    col=clamp(mix(vec3(lum),col,nb_view2.y),0.0,1.0);
    // premultiplied: the glow adds, the dust hides what is behind
    float a=max(max(col.r,max(col.g,col.b)),1.0-exp(-0.8*tau.b));
    gl_FragData[0]=vec4(col,a);
    gl_FragData[1]=vec4(0.0);
}
