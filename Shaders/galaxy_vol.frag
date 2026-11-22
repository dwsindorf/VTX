// ########## begin galaxy_vol.frag #########################
// Volumetric galaxy (StarTree::render_volume()): each pixel's view ray is
// marched through a structured galaxy model, accumulating starlight and
// dust extinction front to back.
//
// Galaxy coordinates normalized to the galaxy radius (1); the disk lies
// in the x-z plane, y is up.
//
// Components (spiral types):
//   old disk    exponential in radius, sech^2 vertically; slightly brighter
//               in the arms
//   young disk  thinner, concentrated in the arms (blue-white), with HII
//               knots (pink)
//   bulge       flattened, steep core (yellow-white)
//   bar         elongated (barred spirals), arms start at its ends
//   dust        thin layer along the inner (concave) edge of the arms,
//               filamentary; reddens what's behind it
// Arms are logarithmic spirals, warped by noise; flocculence breaks them
// into short segments along the spiral direction.
// Ellipticals and globular clusters: smooth ellipsoid / King-like sphere.
//
// Densities are normalized so the face-on surface brightness of each
// component doesn't depend on its thickness.

varying vec3 Dir;
varying vec3 Org;

#include "galaxy_model.h"

#define VOL_SUB 4        // sub-samples of a step with dense dust
#define VOL_REFINE 0.05  // optical depth of a step above which it's sub-sampled

void main(void) {
    vec3 d=normalize(Dir);
    vec3 o=Org*gv_iR;
    T=int(gv_type.x+0.5);
    float tnear,tfar;
    if(!gv_bounds(o,d,tnear,tfar)){
        gl_FragData[0]=vec4(0.0);
        gl_FragData[1]=vec4(0.0);
        return;
    }
    int N=int(gv_type.y);
    float span=tfar-tnear;
    // eye inside the model: steps growing with distance (quadratic), fine
    // where the view is close; else even steps
    bool inside=tnear<=0.0;
    float ds=span/float(N);
    // jitter the start: no banding from the regular steps
    // - white noise: interleaved gradient noise has a diagonal structure
    //   that showed as fine hatching in contrasty dust (eye in the model)
    float jit=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453);
    float t=tnear+jit*ds;
    vec3 L=vec3(0.0);
    vec3 tau=vec3(0.0);
    const vec3 ext=vec3(0.65,0.8,1.0); // dust reddens: blue absorbed most
    for(int i=0;i<256;i++){
        if(i>=N)
            break;
        if(inside){
            float ua=float(i)/float(N), ub=float(i+1)/float(N), um=(float(i)+jit)/float(N);
            t=span*um*um;
            ds=span*(ub*ub-ua*ua);
        }
        vec3 p=o+d*t;
        EyeDist=t;
        StepLen=ds;
        vec3 e=galaxy(p);
        vec3 Tr=exp(-tau*ext);
        if(Dust*ds>VOL_REFINE){
            // dense dust in this step: one sample at a random place in it
            // decided per pixel whether the step was dark (speckle, at any
            // step count): VOL_SUB even sub-samples across the step (same
            // jitter within each), the light of each dimmed by the dust
            // before it
            float t0=t-jit*ds; // start of the step (inside: ~, steps grow slowly)
            float dss=ds/float(VOL_SUB);
            StepLen=dss;
            for(int j=0;j<VOL_SUB;j++){
                float tj=t0+(float(j)+jit)*dss;
                EyeDist=tj;
                vec3 ej=galaxy(o+d*tj);
                Tr=exp(-tau*ext);
                L+=ej*Tr*dss;
                tau+=Dust*dss;
            }
            Tr=exp(-tau*ext);
        }
        else{
            L+=e*Tr*ds;
            tau+=Dust*ds;
        }
        if(Tr.r<0.003)
            break;
        t+=ds;
    }
    // astro photo stretch and exposure
    L=pow(max(L,vec3(0.0)),vec3(gv_view.y));
    vec3 c=1.0-exp(-gv_view.x*L);
    float a=max(c.r,max(c.g,c.b));
    gl_FragData[0]=vec4(c,a); // premultiplied
    gl_FragData[1]=vec4(0.0);
}
