

varying vec4 Color;
#ifdef ID_FLAT
flat varying vec4 IdColor; // id (rgb) not interpolated: from the provoking vertex
#endif
//varying vec4 Data;

// ########## main section #########################
void main(void) {
#ifdef ID_FLAT
	gl_FragData[0] = vec4(IdColor.rgb,Color.a);
#else
	gl_FragData[0] = Color;
#endif
	//gl_FragData[1] = Data;
}
