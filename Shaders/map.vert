#include "utils.h"
#include "common.h"
#ifdef ID_FLAT
flat varying vec4 IdColor;
#endif

#if NVALS >0
attribute vec4 Position1;
#include "noise_funcs.h"
#endif

void main(void) {

#if NVALS >0
    Vertex1=Position1;
    g=0;
#ifdef NPZ
    vec4 p=gl_Vertex;
    CALC_ZNOISE(NPZ);
    gl_Position=gl_ModelViewProjectionMatrix * p;
#endif
#else
    gl_Position=ftransform();
#endif
#ifdef COLOR
	Color=gl_Color;
	Color.a=g;
#endif
#ifdef ID_FLAT
	IdColor=gl_Color; // the id: one per triangle, from its provoking vertex
#endif

}
