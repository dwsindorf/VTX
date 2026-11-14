// ########## begin galaxy_vol.vert #########################
// screen quad for the volumetric galaxy (StarTree::render_volume()):
// per corner ray direction and origin (near plane) in galaxy coordinates
varying vec3 Dir;
varying vec3 Org;

void main(void) {
	gl_Position = ftransform();
	Dir = gl_MultiTexCoord0.xyz;
	Org = gl_MultiTexCoord1.xyz;
}
