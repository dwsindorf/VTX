// ########## begin galaxy_sample.vert #########################
// full target quad (see galaxy_sample.frag)
void main(void) {
    gl_Position = vec4(gl_Vertex.xy,0.0,1.0);
}
