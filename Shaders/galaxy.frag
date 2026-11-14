#include "utils.h"

uniform sampler2D startex;
uniform sampler2D skytex;  // milky way band (StarTree::compose_sky())
uniform sampler3D skyvol;  // ray march samples: rgb color*light, a light+density
uniform sampler3D skydust; // ray march samples: r dust (CPU), g dust layer envelope
uniform vec4 sky_p1;       // first distance (ly), step ratio, resolved distance (ly), gain
uniform vec4 sky_p2;       // dust optical depth/ly, stretch, detail, dust detail
uniform vec4 sky_p3;       // pixel angle, ray spacing angle, volume available, samples from the galaxy model (1 + how far in the eye is: 0..1)
uniform vec3 sky_eye;      // eye (ly, galaxy coords)
uniform vec4 sky_p4;       // black level
varying vec3 Dir;

#define SKY_NS 48

// ---- GPU dust: dust.expr (Galaxy::setProgram(), like NPZ for volume clouds)
// SKY_DUST  the expression (Noise(id) calls, noise_funcs.h)
// evaluated at each march sample in dust units (1000 ly) with orders
// limited by the pixel footprint, then mapped to a cloud amount with the
// range for that level of detail (StarTree::make_dust_table())
#ifdef SKY_DUST
vec4 Vertex1=vec4(0.5,0.5,0.5,0.0);
vec4 Vertex2=vec4(0.0);
vec4 Constants1=vec4(0.0);
vec3 v1;
uniform float freqmip;
#define DENSITY Constants1.z
#ifdef NOISE_DP
dvec3 dp_base=dvec3(0.5LF);
#define DP_BASE dp_base
#endif
#include "noise_funcs.h"
uniform vec3 sky_deye;   // eye (dust units +0.5), high part
uniform vec3 sky_deye2;  // low part
uniform vec4 sky_dtab[SKY_NTAB]; // lo, 1/(hi-lo), cloud scale, flat value (>=0)
uniform vec4 sky_dp;     // first w, 1/w step, dust unit (ly)
float sky_cloud(float v, vec4 e){
    if(e.w>=0.0)
        return e.w;
    float d=clamp((v-e.x)*e.y,0.0,1.0);
    d=max(d-0.5,0.0);
    return e.z*8.0*d*d;
}
// cloud amount (0..2) at distance dist (ly) along d; foot: footprint (ly)
float sky_dust(vec3 d, float dist, float foot){
    float s=1.0/sky_dp.z;
    float w=log2(0.5/(foot*s));  // highest resolved frequency (dust units)
    float t=clamp((w-sky_dp.x)*sky_dp.y,0.0,float(SKY_NTAB-1));
    int i0=int(t);
    int i1=min(i0+1,SKY_NTAB-1);
    // no variation left at this level of detail: skip the noise
    if(sky_dtab[i0].w>=0.0 && sky_dtab[i1].w>=0.0)
        return mix(sky_dtab[i0].w,sky_dtab[i1].w,t-float(i0));
    vec3 off=d*(dist*s);
#ifdef NOISE_DP
    dp_base=dvec3(sky_deye)+(dvec3(sky_deye2)+dvec3(off));
    Vertex1=vec4(vec3(dp_base),w);
#else
    Vertex1=vec4(sky_deye+(sky_deye2+off),w);
#endif
    v1=Vertex1.xyz;
    Constants1=vec4(0.0);
    float val=vec4(SKY_DUST).x;
    return mix(sky_cloud(val,sky_dtab[i0]),sky_cloud(val,sky_dtab[i1]),t-float(i0));
}
#endif

// 3D simplex noise (Ashima Arts / Stefan Gustavson, MIT license), -1..1
vec3 sn_mod289(vec3 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 sn_mod289(vec4 x){ return x-floor(x*(1.0/289.0))*289.0; }
vec4 sn_perm(vec4 x){ return sn_mod289(((x*34.0)+1.0)*x); }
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
    i=sn_mod289(i);
    vec4 p=sn_perm(sn_perm(sn_perm(i.z+vec4(0.0,i1.z,i2.z,1.0))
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
// rotation between octaves (breaks up axis alignment)
const mat3 SKY_ROT=mat3( 0.00, 0.80, 0.60,
                        -0.80, 0.36,-0.48,
                        -0.60,-0.48, 0.64);

// milky way: ray march the night sky samples (StarTree::march_sky())
// along the view direction. Same light model as StarTree::compose_sky():
// unresolved starlight (beyond the resolved distance), dust extinction
// with reddening, then an astro photo stretch and exposure. Procedural
// detail (fixed in space) adds structure below the ray spacing
vec4 milkyway(vec3 d, vec2 uv){
    float dmin=sky_p1.x, q=sky_p1.y, d0=sky_p1.z, gain=sky_p1.w;
    float taus=sky_p2.x, gamma=sky_p2.y, detail=sky_p2.z, ddetail=sky_p2.w;
    float pix=sky_p3.x, ray=sky_p3.y;
    vec3 L=vec3(0.0);
    float tau=0.0;
    float dist=dmin;
    for(int k=0;k<SKY_NS;k++){
        float dd=dist*(q-1.0);
        float dm=dist*sqrt(q);
        vec4 s=texture3D(skyvol,vec3(uv,(float(k)+0.5)/float(SKY_NS)));
        float dns=s.a;
        if(dns>0.0){
            vec2 dt=texture3D(skydust,vec3(uv,(float(k)+0.5)/float(SKY_NS))).rg;
#ifdef SKY_DUST
            float dust=dt.g>1e-3?dt.g*sky_dust(d,dm,dm*pix*2.0):0.0;
            if(sky_p3.w>0.5 && dt.g>1e-3){
                // samples from the galaxy model (as its dust: the lanes are
                // partly smooth). One cloud value stands for the whole
                // distance step, which is long far away: a single fine
                // sample left holes the light shone through, so most of it
                // is the clouds at the scale of the step
                // (easing to the fine clouds alone farther into the disk:
                // the detailed dust of the sky seen from within)
                float cs=sky_dust(d,dm,max(0.3*dd,dm*pix*2.0));
                float cf=dust/dt.g;
                float c=mix(0.65*cs+0.35*cf,cf,clamp(sky_p3.w-1.0,0.0,1.0));
                dust=dt.g*(0.15+0.85*c);
            }
#else
            float dust=dt.r;
#endif
            vec3 p=sky_eye+d*dm;
            // detail: octaves between the ray spacing and ~2 pixels
            float lam=dm*ray;          // ray spacing (ly) at this distance
            float pf=dm*pix*2.0;       // 2 pixels (ly)
            float n=0.0, a=0.5;
            float fil=0.0;
            vec3 x=p/lam;
            for(int o=0;o<4;o++){
                float w=clamp(lam/pf-1.0,0.0,1.0); // fade out below 2 pixels
                if(w<=0.0)
                    break;
                n+=w*a*snoise(x);
#ifndef SKY_DUST
                if(o<3) // dust: soft wisps and patches
                    fil+=w*a*snoise(x*0.6+19.1);
#endif
                x=SKY_ROT*x*2.03;
                lam*=0.5;
                a*=0.6;
            }
            // gentle modulation: no holes or hard edges
            float m=exp(detail*n);                       // mean ~1
            float md=exp(ddetail*3.0*fil);
            float res=dm<d0?1.0:pow(dm/d0,-2.5); // resolved fraction
            vec3 T=exp(-tau*vec3(0.6,0.8,1.0));  // dust reddens
            L+=m*dd*(1.0-res)*s.rgb*T;           // s.rgb: color*light
            tau+=taus*md*m*dust*dd;              // dust: dust*density
            if(tau>12.0) // opaque: nothing beyond shows (exp(-0.6*12)<1e-3)
                break;
        }
        dist*=q;
    }
    L=pow(L,vec3(gamma));
    vec3 c=1.0-exp(-gain*L);
    c=max(c-sky_p4.x,0.0)/(1.0-sky_p4.x); // black level
    return vec4(c,max(c.r,max(c.g,c.b)));
}

uniform float color_mix;
varying vec4 Color;
varying float distance;
varying vec4 galaxyVars;

const float ROWS=4.0;
const float COLS=4.0;

const float INVROWS=1.0/ROWS;
const float INVCOLS=1.0/COLS;

#define INDX galaxyVars.z

vec2 sprite(float index){
    vec2 l_uv=gl_PointCoord.xy;
    vec2 offset=vec2(INVCOLS,INVROWS);
  
   // apply random reflection
 
	if(galaxyVars.w<0.33)
		l_uv.x=1-l_uv.x;
	else if(galaxyVars.w>0.66)
		l_uv.y=1-l_uv.y;
 
    if(galaxyVars.x || galaxyVars.y){
		// apply sprite rotation by rotating image in sub-cell
		float cc =galaxyVars.x;
		float ss = galaxyVars.y;
		vec2 mat01 = vec2(cc, -ss);
		vec2 mat02 = vec2(ss, cc);
	    vec2 st_centered = l_uv * 2.0 - 1.0;
		vec2 st_rotated = vec2(dot(st_centered,mat01),dot(st_centered,mat02));
		l_uv = st_rotated * 0.5 + 0.5;
	}

    float x=INVCOLS*floor(index*INVROWS);   
    float y=INVROWS*floor(index*INVCOLS);
    
	// offset to sprite top-left corner in image
	l_uv=l_uv*offset;
	vec2 pt3=l_uv+vec2(x,y);
	
	return pt3;
}
// ----------- program entry -----------------
void main(void) {
float alpha;
    if(INDX<-1.5){ // milky way band (screen quad, see StarTree::render_band())
        // rows map v (-1..1) to latitude 90deg*sinh(3v)/sinh(3)
        vec3 d = normalize(Dir);
        float lon = atan(d.z, d.x);
        float lat = asin(clamp(d.y, -1.0, 1.0));
        float x = lat/1.5707963*10.0178749;  // sinh(3)
        float v = log(x+sqrt(x*x+1.0))/3.0;  // asinh(x)/3
        vec2 uv = vec2(lon/6.2831853+0.5, 0.5*(v+1.0));
        vec4 c;
        if(sky_p3.z>0.5)
            c = milkyway(d, uv);
        else
            c = texture2D(skytex, uv);
        gl_FragData[0] = c;
#ifdef INSIDE_SKY
        gl_FragData[1] = vec4(0.0,0.0,0.0,c.a);
#else
        gl_FragData[1] = vec4(0.0);
#endif
        return;
    }
	float bias =lerp(distance,7.0,9.0,-2.0,1.0);
    
    vec4 texcol;
    if(INDX<0.0){ // night sky star: round dot with a soft edge
        vec2 pc=gl_PointCoord.xy*2.0-1.0;
        float r2=dot(pc,pc);
        texcol=vec4(exp(-4.0*r2)*(1.0-smoothstep(0.8,1.0,r2)));
    }
    else{
        vec2 l_uv=sprite(INDX);
        texcol=texture2D(startex,l_uv,bias);
    }
       
	vec4 color=Color;
	alpha=texcol.a;
	color.a=alpha*Color.a;
	float f=color_mix*texcol.a*texcol.a;
	color.rgb=color.rgb*(1.0-f)+vec3(1.0)*f;
    color.a*=length(color);
	gl_FragData[0] = color;
#ifdef INSIDE_SKY
	alpha =Color.a;
	gl_FragData[1] = vec4(0.0,0.0,0.0,alpha);
#else
	gl_FragData[1] = vec4(0.0);
#endif
}
