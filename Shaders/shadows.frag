#include "utils.h"

#define JITTER
//#define JITTER_TEST
//#define LDRTEST
//#define _NORMALS_

#define SAMPLES_COUNT 64
#define SAMPLES_COUNT_DIV2 32.0
#define INV_SAMPLES_COUNT (1.0f/SAMPLES_COUNT);

uniform sampler2DRect FBOTex1;
uniform sampler2DRect FBOTex2;
uniform sampler2DRect FBOTex3;
uniform vec3 center;
uniform vec3 Light;

varying vec4 EyeDirection;
varying vec4 Normal;

#ifdef USING_PROJ
uniform sampler2DRectShadow ShadowMap;
#else
uniform sampler2DRect ShadowMap;
#endif

uniform sampler3D JitterMap;

varying vec4 ShadowCoord;
uniform float shadowmap_ratio;
uniform float fwidth;
uniform int view;
uniform int views;
uniform int shadow_test;
uniform float xmax,ymax;
uniform float vleft,vright;
uniform float ws1,ws2;
uniform float shadow_intensity;
uniform int light_index;

uniform float rscale;

#ifdef HEIGHT_MARCH
// Height map shadows (EffectsMgr::render_height_map): ShadowMap holds the
// terrain's depth seen from straight above the eye (orthographic, so depth
// is linear in height). March from the pixel toward the light; the ray is
// blocked where it passes below the terrain. Soft edges from the closest
// approach, as for the light's disk (angular diameter D=1/hsoft): seen from
// the pixel, a caster's top at clearance c below the ray to the disk's
// center, distance t, covers the disk up to c/t below its center, so
// lit = min(0.5+hsoft*c/t): the penumbra straddles the geometric edge and
// widens with the distance from the caster (sharp where a shadow meets
// its caster, soft at a long shadow's tail).
// The maps are nested (EffectsMgr::render_height_map): level 0 covers the
// visible terrain, each next level smaller and finer, stacked in y. A level
// is redrawn only after the eye moves a part of it, so each has its own
// transform (hmats). Each sample reads the finest level that holds it.
// Steps grow with distance (HM_GROWTH) up to HM_MAXSTEP. Where a step is
// long next to a caster, whether a sample lands on its side or just beside
// it varies from pixel to pixel, so with a low sun (long shadows) the
// shadow's sides came out saw-toothed: the step cap is small (a quarter of
// a level 0 texel), and samples read finer levels than the step alone
// would need (HM_LEVELSTEP), so a caster keeps its shape.
// HM_STEPS     samples along the ray (the cap limits its reach)
// HM_GROWTH    step size growth per sample (first step one texel of the
//              pixel's level)
// HM_MAXSTEP   largest step, in level 0 texels
// HM_LEVELSTEP a sample reads the finest level holding it whose texels are
//              at least step/HM_LEVELSTEP (like a mip level)
// HM_JITTER    random offset per pixel within every step (fraction of the
//              step): turns what aliasing is left into noise. 0: sharp
//              edges, which the small steps now allow
#ifndef HM_STEPS
#define HM_STEPS 640
#endif
#ifndef HM_GROWTH
#define HM_GROWTH 1.06
#endif
#ifndef HM_MAXSTEP
#define HM_MAXSTEP 0.125
#endif
#ifndef HM_LEVELSTEP
#define HM_LEVELSTEP 16.0
#endif
#ifndef HM_JITTER
#define HM_JITTER 0.0
#endif
// HM_BIASFADE  self shadowing bias fades as HM_BIASFADE*first step/distance
#ifndef HM_BIASFADE
#define HM_BIASFADE 4.0
#endif
// HM_SHARP     penumbra scale: angle = 1/(HM_SHARP*hsoft) (1: the light's size)
#ifndef HM_SHARP
#define HM_SHARP 1.0
#endif
#define HM_EDGE 2.0     // texels kept off a level's edge
uniform mat4  hmats[HLEVELS];   // eye space -> level texels (xy), depth 0..1 (z)
uniform float htexels[HLEVELS]; // world size of a texel
uniform float hdepths[HLEVELS]; // world depth range
uniform float hsize;    // texels per level (square)
uniform float hsoft;    // 1/the light's angular diameter (radians)

// height map depth at texel point p (stack coords)
float hmDepth(vec2 p){
#ifdef HM_BILINEAR   // filtered here (a depth texture's GL_LINEAR may not be)
	vec2 f=p-0.5;
	vec2 i=floor(f);
	vec2 w=f-i;
	vec2 c=i+0.5;
	float a=texture2DRect(ShadowMap,c).r;
	float b=texture2DRect(ShadowMap,c+vec2(1.0,0.0)).r;
	float e=texture2DRect(ShadowMap,c+vec2(0.0,1.0)).r;
	float g=texture2DRect(ShadowMap,c+vec2(1.0,1.0)).r;
	return mix(mix(a,b,w.x),mix(e,g,w.x),w.y);
#else
	return texture2DRect(ShadowMap,p).r;
#endif
}

vec3 hp0[HLEVELS];      // the pixel in each level
vec3 hpd[HLEVELS];      // the ray direction in each level (per world unit)

// finest level holding the ray point at t with texels of at least
// dt/HM_LEVELSTEP (or the coarsest holding it); -1: none holds it
int heightLevel(float t, float dt){
	int found=-1;
	for(int k=HLEVELS-1;k>=0;k--){
		vec2 q=hp0[k].xy+hpd[k].xy*t;
		if(q.x>HM_EDGE && q.y>HM_EDGE && q.x<hsize-HM_EDGE && q.y<hsize-HM_EDGE){
			found=k;
			if(htexels[k]*HM_LEVELSTEP>=dt)
				return k;
		}
	}
	return found;
}

// lit fraction for the ray point at t (step dt): 0.5+hsoft*clearance/t
// (any size: clamped by the caller); HM_OUT if the point is outside the
// maps or above their top
#define HM_OUT 1e30
float heightSample(float t, float dt, float bias){
	int k=heightLevel(t,dt);
	if(k<0)
		return HM_OUT;
	vec3 q=hp0[k]+hpd[k]*t;
	if(q.z<0.0)
		return HM_OUT;
	float d=hmDepth(q.xy+vec2(0.0,float(k)*hsize));
	float clear=(d-q.z)*hdepths[k]+bias;   // ray height above the terrain
	return 0.5+HM_SHARP*hsoft*clear/t;
}

float heightMarch(vec3 P, vec3 L){
	for(int k=0;k<HLEVELS;k++){
		hp0[k]=(hmats[k]*vec4(P,1.0)).xyz;
		hpd[k]=(hmats[k]*vec4(L,0.0)).xyz;
	}
	int k=heightLevel(0.0,0.0);
	if(k<0)
		return 1.0;                        // outside the maps: lit
	float dt=htexels[k];
	float bias=1.5*htexels[k];             // slope across a texel at the pixel (self shadowing)
	float dt0=dt;
	float maxdt=HM_MAXSTEP*htexels[0];     // (level 0 is the coarsest: no level for longer steps)
	float jit=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453);
	jit*=HM_JITTER;
	float t=2.0*dt;
	float lit=1.0;
	for(int i=0;i<HM_STEPS;i++){
		float ts=t+jit*dt;                 // the pixel's own point in each step (HM_JITTER)
		// the bias is for the pixel's own surface (a texel's slope): faded
		// out along the ray, or casters less than it above the ray (a rock's
		// top for a far shadow's tail) were missed
		float s=heightSample(ts,dt,bias*min(1.0,HM_BIASFADE*dt0/ts));
		if(s>=HM_OUT)
			break;                         // left the maps or above their top
		lit=min(lit,s);
		if(lit<=0.0)
			break;
		t+=dt;
		dt=min(dt*HM_GROWTH,maxdt);
	}
	return clamp(lit,0.0,1.0);
}
#endif

#ifdef USING_PROJ
#define LOOKUP(OFFSET) shadow2DRectProj(ShadowMap, ShadowCoord + vec4((OFFSET)/shadowmap_ratio, 0, 0)).w;
#else
#define LOOKUP(OFFSET) texture2DRect(ShadowMap,sc.st+(OFFSET)).z < sc.z? 0.0 : 1.0;
#endif

#ifdef PLACE_MAP
// plants and rocks in height mode (EffectsMgr::render_place_map): light
// view depth maps of the placements only, as cascades (holes, gaps and
// overhangs that a height map can't hold). PLEVELS square maps stacked in
// y, level k for eye distances psplits[k]..psplits[k+1] (pmats: eye space
// to its texels and depth). Soft edges as the cascades' jittered samples:
// 8 first, 64 more only where those disagree (an edge)
uniform sampler2DRect PlaceMap;
uniform mat4  pmats[PLEVELS];
uniform float psplits[PLEVELS+1];
uniform float psize;
#define PLOOKUP(OFFSET) (texture2DRect(PlaceMap,clamp(sc.xy+(OFFSET),lo,hi)).r < sc.z? 0.0 : 1.0)
#ifndef PM_BLUR
#define PM_BLUR 4.0     // jitter radius scale (the cascades' fwidth*views at 4 views)
#endif
#define PM_BAND 0.15    // blend band past each split (the maps' overlap)

// texels per eye space unit in level k (the light view's x scale)
float pmTexels(int k){
	mat4 m=pmats[k];
	return length(vec3(m[0][0],m[1][0],m[2][0]));
}

// level k's lit fraction, jitter radius rw in eye space units
float placeLevel(int k, vec3 P, float rw){
	vec4 sc=pmats[k]*vec4(P,1.0);
	sc/=sc.w;
	vec2 lo=vec2(0.5,float(k)*psize+0.5);  // (samples stay in the level)
	vec2 hi=vec2(psize-0.5,float(k+1)*psize-0.5);
	if(sc.x<lo.x || sc.x>hi.x || sc.y<lo.y || sc.y>hi.y || sc.z>=1.0)
		return -1.0;                       // outside the map (or an empty level): no casters
	float blur=rw*pmTexels(k);
	if(fwidth>0.0)
		blur=max(blur,max(0.5,0.5*fwidth*PM_BLUR));  // (thin blades' shadows break up below that)
	vec3 jcoord=vec3(gl_FragCoord.xy,0.0);
	float s=0.0;
	for(int i=0;i<4;i++){
		vec4 o=texture3D(JitterMap,jcoord)*blur;
		jcoord.z+=1.0/SAMPLES_COUNT_DIV2;
		s+=PLOOKUP(o.xy);
		s+=PLOOKUP(o.zw);
	}
	if(s<0.5 || s>7.5)
		return s/8.0;
	for(int i=0;i<32;i++){
		vec4 o=texture3D(JitterMap,jcoord)*blur;
		jcoord.z+=1.0/SAMPLES_COUNT_DIV2;
		s+=PLOOKUP(o.xy);
		s+=PLOOKUP(o.zw);
	}
	return s/72.0;
}

// the level by eye distance. The jitter radius is a ground size that grows
// with distance: each level's far end keeps its fwidth*PM_BLUR texels, and
// in between it runs linearly from the previous level's, so it doesn't jump
// at a split (level 0, nearest the eye, or after an empty level keeps its
// far end's throughout). Just past a split the previous level (its map
// reaches 15% further) fades into this one, where both have the point
float placeLit(vec3 P){
	float zv=length(P);
	if(zv>psplits[PLEVELS])
		return 1.0;                        // beyond the farthest placement
	int k=PLEVELS-1;
	for(int i=PLEVELS-1;i>=0;i--)
		if(zv<psplits[i+1])
			k=i;
	float a=psplits[k];
	float b=psplits[k+1];
	float F=fwidth*PM_BLUR;
	float rb=F/pmTexels(k);
	float tp=k>0?pmTexels(k-1):0.0;
	float ra=tp>0.0?F/tp:rb;
	float rw=mix(ra,rb,clamp((zv-a)/(b-a),0.0,1.0));
	float lit=placeLevel(k,P,rw);
	if(tp>0.0 && zv<a*(1.0+PM_BAND)){
		float t=smoothstep(0.0,1.0,(zv/a-1.0)/PM_BAND);
		float prev=t<1.0?placeLevel(k-1,P,rw):-1.0;
		if(prev>=0.0)
			lit=lit<0.0?prev:mix(prev,lit,t);
	}
	return lit<0.0?1.0:lit;
}
#endif

void main(void) {
#ifdef PLACE_ZPASS
	gl_FragData[0]=vec4(1.0);   // (depth only)
	return;
#endif
#ifdef SHADOW_TEST
	if(shadow_test==4){
	    vec4 scd = ShadowCoord/ShadowCoord.w;
	    float stored = texture2DRect(ShadowMap, scd.st).z;
	    float gap = (scd.z - stored) * 1e6;        // microscale
	    gl_FragData[0] = vec4(gap>0.0?gap:0.0, gap<0.0?-gap:0.0, 0.0, 1.0);
	    return; // R = positive gap (should shadow), G = negative (won't)
	}
	if(shadow_test==3){
        float d=gl_FragCoord.z;
        gl_FragData[0]=vec4(pow(d,2),0,0,1);
        return;
    }
#endif
 	float shadow = 0.0;
	float x,y;
	int i,j;
    float flag1=0.0;
    float flag2=1.0;   
    float blur=fwidth*views;
    // reset "already processed" flag on last view for next light
    float fview=(view+1.0)/views;
	if(fview>0.99)
		fview=0.0;
    
    vec4 lastview=texture2DRect(FBOTex3, gl_FragCoord.xy); // shadow accumulator
    if(lastview.z>0.1){ // if already processed return last view result
    	gl_FragData[0]=vec4(lastview.rg,fview,1);
    	return;
    }
#ifdef HEIGHT_MARCH
    {
	    vec3 P=-EyeDirection.xyz;
	    vec3 L=normalize(Light-P);
	    float lit=heightMarch(P,L);
#ifdef PLACE_MAP
	    if(lit>0.0)
	    	lit=min(lit,placeLit(P));
#endif
	    shadow=lit*shadow_intensity+lastview.r;
	    gl_FragData[0]=vec4(shadow,0,fview,1);
	    return;
    }
#else // cascades (compiled out for height maps: no discard, so early depth tests can cull hidden fragments)
    vec4 sc = ShadowCoord/ShadowCoord.w ; // transform pixel to light view
    // discard if transformed pixel is offscreen in light view
    if(sc.x>xmax || sc.x<0.0)
    	discard;
    if(sc.y>ymax || sc.y<0.0)
    	discard;

   float zv = length(EyeDirection.xyz);   // eye distance, projection-independent
   if (zv < vleft || zv > vright)
    discard;

	vec3 light   = normalize(Light+EyeDirection.xyz);
#ifdef LDRTEST
	vec3 radius  = -normalize(EyeDirection.xyz+center);
	float LdotR  = dot(light,radius); // for horizon band calculation
	if(LdotR<-0.2)
		shadow=0.0;
	else if(LdotR>0.7)
		shadow=1.0;
	else{
#endif
	    flag2=0;
#ifdef _NORMALS_
		vec3 normal  = normalize(Normal.xyz);
		float LdotN  = dot(light,normal);
#endif
#ifdef JITTER
	    vec3 jcoord=vec3(gl_FragCoord.xy,0.0);
#ifdef JITTER_TEST
		for(i=0;i<4;i++){
			vec4 offset=texture3D(JitterMap,jcoord)*blur;
			jcoord.z+=1.0/SAMPLES_COUNT_DIV2;
			shadow += LOOKUP(offset.xy);
			shadow += LOOKUP(offset.zw);
		}
	    shadow/=8;
	    if(abs((shadow-1.0)*shadow) >= 0.1){
	        flag1=1;
	        shadow /= 8.0;
		    for(i=0;i<SAMPLES_COUNT-4;i++){
				vec4 offset=texture3D(JitterMap,jcoord)*blur;
				jcoord.z+=1.0/SAMPLES_COUNT_DIV2;
				shadow += LOOKUP(offset.xy);
				shadow += LOOKUP(offset.zw);
			}
			shadow /= SAMPLES_COUNT;
		}
#else
	   for(i=0;i<SAMPLES_COUNT;i++){
			vec4 offset=texture3D(JitterMap,jcoord)*blur;
			jcoord.z+=1.0/SAMPLES_COUNT_DIV2;
			shadow += LOOKUP(offset.xy);
			shadow += LOOKUP(offset.zw);
		}
		shadow /= SAMPLES_COUNT;
#endif // JITTER_TEST   
#else  // NOT JITTER
		float size=8;
		int limit=(size-1)*blur/2.0;
		for (i = 0 ; i <size ; i++){
		    y=-limit+i*blur;
			for (j = 0 ; j <size ; j++){
			    x=-limit+j*blur;		
				shadow += LOOKUP(vec2(x,y));
			}
		}
		size-=1;
		shadow /= size*size ;
#endif
#ifdef _NORMALS_
		float dp=lerp(LdotN,-0.3,0,0.0,1);
		shadow*=dp;
#endif
		shadow=clamp(shadow,0.0,1.0);
#ifdef LDRTEST
	}
#endif
	shadow*=shadow_intensity; // normalize all lights intensity 
	shadow+=lastview.r;
	//shadow=clamp(shadow,0.0,1.0);
#ifdef SHADOW_TEST
    if(shadow_test==1)
    	gl_FragData[0]=vec4(shadow,fview,fview,1);
    else if(shadow_test==2)
    	gl_FragData[0]=vec4(shadow,flag1,fview,1);
    else
#endif
	   gl_FragData[0]=vec4(shadow,0,fview,1);
#endif // HEIGHT_MARCH
}

