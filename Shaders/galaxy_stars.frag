// ########## begin galaxy_stars.frag #########################
// round, soft star point (additive)
varying vec4 SColor;

#include "spikes.h"

void main(void) {
	// (the star's own dot in the middle of a point enlarged for its rays)
	vec2 pc=spike_core(gl_PointCoord.xy)*2.0-1.0;
	float r2=dot(pc,pc);
	float a=exp(-3.0*r2)*(1.0-smoothstep(0.7,1.0,r2));
	a=max(a,spike_rays(gl_PointCoord.xy));
	vec3 c=SColor.rgb*a;
	gl_FragData[0]=vec4(c,max(c.r,max(c.g,c.b)));
	gl_FragData[1]=vec4(0.0);
}
