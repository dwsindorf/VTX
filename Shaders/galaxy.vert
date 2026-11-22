#include "utils.h"
#include "spikes.h"
attribute vec4 TextureAttributes;

varying vec4 Color;

varying float distance;
varying vec4 galaxyVars;
varying vec3 Dir;  // milky way band: view direction (galaxy coords)

void main(void) {
	gl_Position = ftransform();
	Color=gl_Color;
	vec4 position = gl_ModelViewProjectionMatrix * gl_Vertex;
	distance=0.2e-4*sqrt(length(position));
	gl_PointSize = TextureAttributes.x<-1.5?TextureAttributes.z:spike_size(TextureAttributes.z); // (not the band quad)
	float angle=TextureAttributes.y;
	float cc = cos(angle);
	float ss = sin(angle);
	galaxyVars.x=cc;
	galaxyVars.y=ss;
	galaxyVars.z=TextureAttributes.x;
	galaxyVars.w=TextureAttributes.w;
	Dir=gl_MultiTexCoord0.xyz;
		
}
