// ########## begin spikes.h #########################
// Diffraction spikes (Scene dialog Render tab Star Spikes): bright point
// stars get thin rays, as the support vanes and the aperture of a telescope
// (or the eye) make them. An artistic effect, the same for every star in
// the scene: brighter (bigger) stars get longer, stronger rays, dim ones
// none.
// - vertex shader: spike_size() enlarges the point to make room for the
//   rays and sets Spike
// - fragment shader: spike_core() is the point coordinate for the star's
//   own (unenlarged) dot or sprite, spike_rays() the rays
uniform vec4 spike_p; // amount (0: none), length (x the star's size), rays (4, 6, 8), angle (radians)
varying vec3 Spike;   // enlargement (1: none), radius of the point (pixels), amount for this star

const float SPIKE_PI=3.14159265; // (PI: defined, differently, by other headers)

// vertex: the point size with room for the rays of a star of size sz (pixels)
float spike_size(float sz){
	Spike=vec3(1.0,0.5*sz,0.0);
	if(spike_p.x<=0.0 || spike_p.y<=1.0)
		return sz;
	// none below 2.5 pixels, full from 8 (the brightest stars)
	float w=smoothstep(2.5,8.0,sz);
	if(w<=0.0)
		return sz;
	float sc=1.0+(spike_p.y-1.0)*w;    // longer for brighter stars
	float ps=min(sz*sc,255.0);
	Spike=vec3(ps/sz,0.5*ps,spike_p.x*w);
	return ps;
}

// fragment: the point coordinate (0..1) of the star itself in the
// enlarged point (outside 0..1: beyond the star's own dot)
vec2 spike_core(vec2 pc){
	return (pc-0.5)*Spike.x+0.5;
}

// fragment: the rays at point coordinate pc (0..1): 0..1
float spike_rays(vec2 pc){
	if(Spike.z<=0.0)
		return 0.0;
	vec2 p=pc*2.0-1.0;             // -1..1 over the enlarged point
	int n=int(spike_p.z+0.5);
	int nl=n>=8?4:(n>=6?3:2);      // lines through the center
	float s=0.0;
	for(int i=0;i<4;i++){
		if(i>=nl)
			break;
		float a=spike_p.w+SPIKE_PI*float(i)/float(nl);
		vec2 u=vec2(cos(a),sin(a));
		float al=abs(dot(p,u));                  // along the ray (0..1)
		float ac=abs(dot(p,vec2(-u.y,u.x)))*Spike.y; // across it (pixels)
		// thin (about a pixel), fading out toward the end, brightest
		// near the star
		float t=max(1.0-al,0.0);
		float r=exp(-ac*ac*1.8)*t*t*(0.4+0.6*t*t);
		// 8 rays: the diagonal ones fainter (a 4 vane spider + its mount)
		if(n>=8 && (i==1 || i==3))
			r*=0.45;
		s+=r;
	}
	return clamp(Spike.z*s,0.0,1.0);
}
