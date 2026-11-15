// ########## begin nebula.vert #########################
// screen quad for the volumetric nebula (StarTree::volume_quad()): per
// corner ray direction and the eye in nebula coordinates
varying vec3 Dir;
varying vec3 Org;

void main(void) {
	gl_Position = ftransform();
	Dir = gl_MultiTexCoord0.xyz;
	Org = gl_MultiTexCoord1.xyz;
}
