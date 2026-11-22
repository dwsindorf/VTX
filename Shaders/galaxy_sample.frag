// ########## begin galaxy_sample.frag #########################
// Samples of the galaxy model (galaxy_model.h) around the eye for the night
// sky (StarTree::sample_model()): the inside view is built from the same
// model as the volumetric outside view, so both show the same galaxy.
// One pass per distance step: pixel (i,j) is the sky direction of ray i,j
// (longitude, latitude: StarTree::march_sky()); output: emission (rgb),
// dust density for a cloud amount of 1 (a)
// - the distance steps are far apart at large distances (log spaced):
//   the mean over the step, so a compact bright core or a thin dust lane
//   between two sample distances isn't missed
uniform vec3  gs_eye;        // eye (normalized galaxy coordinates)
uniform vec2  gs_d;          // start of the distance step (normalized), step ratio
uniform vec2  gs_size;       // rays in longitude, latitude
uniform float gs_lat[160];   // latitude of each row (SKY_H)

#include "galaxy_model.h"

#define GS_SUB 12

void main(void) {
    T=int(gv_type.x+0.5);
    float lon=-PI+gl_FragCoord.x*TWOPI/gs_size.x;
    float lat=gs_lat[int(gl_FragCoord.y)];
    vec3 dir=vec3(cos(lat)*cos(lon),sin(lat),cos(lat)*sin(lon));
    vec4 sum=vec4(0.0);
    vec3 sum2=vec3(0.0); // web, Dust Spread amplitudes, wide profile (x spread)
    float lsum=0.0, dsum=0.0; // Dust Lit per unit dust (dust weighted)
    float wsum=0.0;
    for(int i=0;i<GS_SUB;i++){
        // equal ratios along the step: weights ~ the length each stands for
        float t=gs_d.x*pow(gs_d.y,(float(i)+0.5)/float(GS_SUB));
        EyeDist=t;
        vec3 L=galaxy(gs_eye+dir*t);
        sum+=t*vec4(L,Dust);
        sum2+=t*vec3(EnvWeb,EnvSpread,EnvWide*EnvSpread);
        lsum+=t*Dust*EnvLit;
        dsum+=t*Dust;
        wsum+=t;
    }
    gl_FragData[0]=sum/wsum;
    // second target: the dust that the dust expression's value adds (the
    // web, Dust Spread: galaxy.frag), the wide profile where there's spread,
    // the light the dust scatters per unit of it (Dust Lit)
    gl_FragData[1]=vec4(sum2.x/wsum,sum2.y/wsum,sum2.y>0.0?sum2.z/sum2.y:0.0,dsum>0.0?lsum/dsum:0.0);
}
