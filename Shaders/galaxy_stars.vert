// ########## begin galaxy_stars.vert #########################
// Individual stars of the volumetric outside view (StarTree::render_vol_stars()):
// positions are sampled on the CPU from the smooth profiles (disk, bulge,
// ellipsoid, cluster); here the shared model (galaxy_model.h) decides how
// each one looks:
//  - disk stars are bright in the arms and star forming regions (young
//    stars), faint between them
//  - color: the local light color (blue in the arms, yellow in the bulge)
//  - dimmed and reddened by the dust between the star and the eye
// texcoord 0: luminosity, tint (0..1), component (0 disk, 1 bulge/halo),
//             bright star (1) or dim (0); 2: the selected star (a large
//             yellow star)
uniform vec3 gv_eye;    // eye (normalized galaxy coordinates)
uniform vec4 gv_stars;  // brightness, size of dim stars, size of bright stars, size variability
uniform float gv_scol;  // color mix (color.mix, as in the night sky): 0.7+ full color
varying vec4 SColor;

#include "galaxy_model.h"
#include "spikes.h"

void main(void) {
	T=int(gv_type.x+0.5);
	vec3 p=gl_Vertex.xyz*gv_iR;
	// (Density tab Warp, Lift: the stars follow the disk out of its plane)
	float wy=(T==0||T==4||T==6)?0.0:warp_y(p.xz);
	p.y+=wy;
	gl_Position=gl_ModelViewProjectionMatrix*vec4(gl_Vertex.xyz+vec3(0.0,wy/gv_iR,0.0),gl_Vertex.w);
	vec3 e=galaxy(p);
	float lum=gl_MultiTexCoord0.x;
	float tint=gl_MultiTexCoord0.y;
	float comp=gl_MultiTexCoord0.z;
	float vis=comp>0.5?0.6:1.0;
	if(comp<0.5 && T!=0 && T!=4 && T!=5)
		vis=0.1+2.2*Arms;           // young stars in the arms
	// Density tab Young: no resolved stars inside its radius (disk or
	// bulge): the smooth light of the older disk and the core only
	if(gv_shape2.z>0.0 && T!=0 && T!=4 && T!=6){
		float rr=length(p.xz);
		vis*=smoothstep(0.7*gv_shape2.z,1.3*gv_shape2.z,rr);
	}
	// star type color: a random pick from the night sky palette (star_colors[]
	// in Octree.cpp), tinted by the color of the local light (bluer in the
	// arms, yellower in the bulge), toward white by Color mix as inside
	float mx=max(e.r,max(e.g,e.b));
	vec3 cl=mx>0.0?e/mx:vec3(1.0);
	vec3 pal[14]=vec3[14](
		vec3(1.0,1.0,1.0),vec3(1.0,1.0,0.9),vec3(1.0,1.0,0.8),vec3(1.0,1.0,0.7),
		vec3(1.0,1.0,0.6),vec3(1.0,1.0,0.5),vec3(1.0,1.0,0.4),vec3(1.0,1.0,0.3),
		vec3(1.0,0.8,0.6),vec3(1.0,0.7,0.6),vec3(1.0,0.7,1.0),vec3(1.0,0.7,0.9),
		vec3(0.4,0.8,1.0),vec3(0.7,0.7,1.0));
	int ci=int(clamp(fract(tint*7.31+0.137)*14.0,0.0,13.0));
	vec3 c=pal[ci]*mix(vec3(1.0),cl,0.5);
	c/=max(c.r,max(c.g,c.b));
	c=mix(c,vec3(1.0),1.0-clamp(0.3+gv_scol,0.0,1.0));
	// stars are added over the bright disk light, which whitens them: more
	// saturation (below gray channels can be negative: on a float buffer
	// they take a little of the background's other colors)
	c=mix(vec3(dot(c,vec3(0.3333))),c,2.2);
	// dust between the star and the eye (a few samples inside the bounds)
	vec3 d=gv_eye-p;
	float len=length(d);
	d/=len;
	float tn,tf,tau=0.0;
	if(gv_dust.x>0.0 && gv_bounds(p,d,tn,tf)){
		tf=min(tf,len);
		const int NS=10;
		DustOnly=true;
		float ds=(tf-tn)/float(NS);
		for(int i=0;i<NS;i++){
			EyeDist=len-(tn+(float(i)+0.5)*ds);
			galaxy(p+d*(tn+(float(i)+0.5)*ds));
			tau+=Dust*ds;
		}
	}
	vec3 att=exp(-tau*vec3(0.65,0.8,1.0));
	float b=gv_stars.x*lum*vis;
	float kind=gl_MultiTexCoord0.w;
	float base=kind>0.5?0.6*gv_stars.z:gv_stars.y;
	// bright stars: smaller with distance from the eye (dim ones a little)
	float near=clamp(1.6/max(len,0.05),0.3,2.5);
	base*=kind>0.5?near:sqrt(near);
	float sz=base*(0.8+0.6*sqrt(min(b,2.0)))*(1.0+0.6*gv_stars.w*(tint-0.5));
	gl_PointSize=spike_size(clamp(sz,1.0,9.0));
	// brightness above 1 shows as size (above): clipping would whiten the color
	SColor=vec4(c*att*clamp(b,0.0,1.0)*step(0.01,base),1.0); // size 0: none
	if(kind>1.5){ // the selected star
		gl_PointSize=clamp(3.0*max(sz,3.0),12.0,24.0);
		Spike=vec3(1.0,0.5*gl_PointSize,0.0); // (no rays)
		SColor=vec4(1.5,1.3,0.1,1.0);
	}
}
