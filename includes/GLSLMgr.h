#ifndef GLSLMGR_H_
#define GLSLMGR_H_

#include "GLSupport.h"
#include <GLSLProgram.h>
#include <PointClass.h>
#include <ListClass.h>

#define NUMFBOTEXS 5   // 0:image 1:params 2:shadows 3:SSR ray end 4:SSR ray dir/depth
#define NUMAUXTEXS 2   // sky view FBO: 0:image 1:params (sampled as FBOTex6/FBOTex7)
#define NUMDRAWBUFS 2
class GLSLMgr {
	static void makeTexDefsFile();
	static void initPermTexture();
	static void initPerlinTexture();
	static void initGradTexture();
	static void initShadowTexture();
	static bool compile(){
		return program->compile();
	}

	static bool link(){
		return program->link();
	}

	static bool linked(){
		return program->linked;
	}

	static bool compiled(){
		return program->compiled;
	}

	static bool errors(){
		return program->errors;
	}
public:
	static int width,height;
	static GLSLProgram *program;
	static GLSLVarMgr vars;
	static int input_type;
	static int output_type;
	static int max_output;
	static int tesslevel;

	static double gls_version;
	GLSLMgr();
	~GLSLMgr();

	static void init3DNoiseTexture();

	static void showShaderLog(char *hdr, GLhandleARB);
	static int checkForErrors();
	static char defString[4096];
	static char verString[256];
	static char extString1[256];
	static char extString2[256];
	static bool show_warnings;
	static bool using3DNoiseTexture;
	static bool renderToFrameBuffer;


	static void beginRender();
	static void endRender();
	static void clearTexs();
	static void setTessLevel(int n);

	static UniformBool fboRead;
	static UniformBool fboWrite;
	static int unused_tex_units;

	static char shader_dir[256]; // relative path to shader files
	static GLuint		   fbotexs[NUMFBOTEXS];  // FBO textures
	static GLuint		   fbo_rect; // FBO texture used as a color array
	static GLuint		   dbo_rect; // FBO texture used as a data array

	// sky view (reflection) FBO: same size and layout as attachments 0,1 of fbo_rect
	static GLuint		   fbo_aux;
	static GLuint		   dbo_aux;
	static GLuint		   auxtexs[NUMAUXTEXS];
	static int             aux_width,aux_height;
	static bool            aux_pass;     // true while rendering into fbo_aux
	static GLuint          save_fbo_rect;
	static void initAuxFrameBuffer();
	static void freeAuxFrameBuffer();
	static void beginAuxPass();
	static void endAuxPass();

	static NameList<GLSLProgram*> shaders;
	static double wscale;
	static double pscale;
	static GLuint noise3DTextureID;
	static GLuint permTextureID;
	static GLuint PerlinTextureID;
	static GLuint gradTextureID;
	static GLint TexCoordsID;
	static GLint CommonID1;
	static GLint CommonID2;
	static GLint CommonID3;
	static GLint FogAttribID;  // "FogAttributes": per-vertex fog HT1/HT2/density (plants - Constants1 is fully packed there)
	static GLint ColorID;
	static GLint attributes3ID;
	static GLint attributes4ID;
	static GLint position1ID;
	static GLint position2ID;
	static GLint position3ID;   // NOISE_DP: fan pivot (flat)
	static GLint modelViewProjMat;

	static int pass;
	static void initGL(int w, int h);
	static void reloadShaders();

	static void loadVars();
	static void drawFrameBuffer();
	static void setVertexAttributes(Point pp, double depth, Point *pivot=0);
	static bool loadProgram(char *vshader,char *fshader);
	static bool loadProgram(char *vshader,char *fshader,char *gshader);
	static bool buildProgram(char *vshader,char *fshader,char *gshader);
	static bool setShaderDir(char *rpath);
	static GLhandleARB programHandle(){
		return program->program;
	}
	static void setDefString(char *);
	static void clrDefString();
	static void setVerString(char *);
	static void setProgram();
	static void clrDepthBuffer();
	static void clrColorBuffer();
	static void clrBuffers();

	static void clrBuffers(int i);

	static void clrFBOColorBuffer(int i);
	static void clrFBODepthBuffers();
	static void setFBOReset();
	static void setFBOFullReset();  // clears all 4 attachments — use at scene open
	static void setFBORenderPass();
	static void setFBOWritePass();
	static void setFBOReadPass();
	static void setFBOReadWritePass();

	static void initFrameBuffer();

	static void setFunction(int id, float *data);

	static void printVersion() {
		const char
				* slVer = (const char *) glGetString (GL_SHADING_LANGUAGE_VERSION_ARB );
		printf("GLSL Version: %s\n", slVer);
	}

	static int maxVertexUniformComponents() {
		int maxVertexUniformComponents;
		glGetIntegerv (GL_MAX_VERTEX_UNIFORM_COMPONENTS_ARB,
				&maxVertexUniformComponents );
		return maxVertexUniformComponents;
	}

	static int maxVertexAttribs() {
		int maxVertexAttribs;
		glGetIntegerv (GL_MAX_VERTEX_ATTRIBS_ARB, &maxVertexAttribs );
		return maxVertexAttribs;
	}

	static int maxFragmentTextureUnits() {
		int maxFragmentTextureUnits;
		glGetIntegerv (GL_MAX_TEXTURE_IMAGE_UNITS_ARB, &maxFragmentTextureUnits );
		return maxFragmentTextureUnits;
	}

	static int maxFragmentProgramTextureUnits() {
		return unused_tex_units; // top indexes reserved
	}

	static int maxVertexTextureUnits() {
		int maxVertexTextureUnits;
		glGetIntegerv (GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS_ARB,
				&maxVertexTextureUnits );
		return maxVertexTextureUnits;
	}

	static int maxCombinedTextureUnits() {
		int maxCombinedTextureUnits;
		glGetIntegerv (GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS_ARB,
				&maxCombinedTextureUnits );
		return maxCombinedTextureUnits;
	}

	static int maxVaryingFloats() {
		int maxVaryingFloats;
		glGetIntegerv (GL_MAX_VARYING_FLOATS_ARB, &maxVaryingFloats );
		return maxVaryingFloats;
	}

	static int maxFragmentUniformComponents() {
		int maxFragmentUniformComponents;
		glGetIntegerv (GL_MAX_FRAGMENT_UNIFORM_COMPONENTS_ARB,
				&maxFragmentUniformComponents );
		return maxFragmentUniformComponents;
	}

	static int maxTextureCoords() {
		int maxTextureCoords;
		glGetIntegerv (GL_MAX_TEXTURE_COORDS_ARB, &maxTextureCoords );
		return maxTextureCoords;
	}

};

//************************************************************
// VtxBatch: records the immediate-mode vertex stream of a map traversal
// (glBegin..glEnd with glVertex, glNormal, glColor, glVertexAttrib and
// glMultiTexCoord) into a vertex buffer and draws it with one
// glDrawElements (fans -> triangles). Replaces display lists for the map.
// The vb* calls below go to GL directly when nothing is recording.
//************************************************************
class VtxBatch {
public:
	enum {MAXATTRS=16,MAXTEX=8};
	static VtxBatch *rec;    // recording target (0: calls go to GL)
	static bool enabled;     // use batches instead of display lists
	static bool debug;
	static VtxBatch &temp();  // for passes drawn once (not cached)

	VtxBatch();
	~VtxBatch();
	void free();
	bool begin_record();     // false if another batch is recording
	void end_record();       // uploads to the GPU
	void draw();
	int  vertices()  { return nverts;}
	int  triangles() { return nindices/3;}
	Point origin;            // eye point the positions are relative to (eyeref)
	bool  eyeref;            // positions recorded eye relative

	// recorder (called through the vb* functions)
	void begin(GLenum m);
	void end();
	void vertex(double x,double y,double z);
	void repeat(int i);      // reuse vertex i (index from vertices() before it was added)
	void set(int slot,float a,float b,float c,float d);

	static int attr_slot(int i) { return 2+i;}
	static int tex_slot(int unit) { return 2+MAXATTRS+unit;}
	enum {NSLOTS=2+MAXATTRS+MAXTEX}; // 0:normal 1:color then attrs, texture units
protected:
	GLuint vbo,ibo;
	int nverts,nindices;
	bool used[NSLOTS];
	size_t offset[NSLOTS+1];  // last: vertex positions
	float last[NSLOTS][4];    // state after the batch (as a display list leaves it)
	GLenum mode;
};

inline void vbBegin(GLenum m)  { if(VtxBatch::rec) VtxBatch::rec->begin(m); else glBegin(m);}
inline void vbEnd()            { if(VtxBatch::rec) VtxBatch::rec->end(); else glEnd();}
inline void vbVertex3dv(const double *p) {
	if(VtxBatch::rec) VtxBatch::rec->vertex(p[0],p[1],p[2]); else glVertex3dv(p);
}
inline void vbNormal3dv(const double *p) {
	if(VtxBatch::rec) VtxBatch::rec->set(0,(float)p[0],(float)p[1],(float)p[2],0); else glNormal3dv(p);
}
inline void vbColor4d(double r,double g,double b,double a) {
	if(VtxBatch::rec) VtxBatch::rec->set(1,(float)r,(float)g,(float)b,(float)a); else glColor4d(r,g,b,a);
}
inline void vbColor3d(double r,double g,double b) { vbColor4d(r,g,b,1.0);}
inline void vbColor4ub(GLubyte r,GLubyte g,GLubyte b,GLubyte a) {
	if(VtxBatch::rec) VtxBatch::rec->set(1,r/255.0f,g/255.0f,b/255.0f,a/255.0f); else glColor4ub(r,g,b,a);
}
inline void vbVertexAttrib4d(GLuint i,double x,double y,double z,double w) {
	if(VtxBatch::rec) VtxBatch::rec->set(VtxBatch::attr_slot(i),(float)x,(float)y,(float)z,(float)w);
	else glVertexAttrib4d(i,x,y,z,w);
}
inline void vbVertexAttrib4f(GLuint i,float x,float y,float z,float w) {
	if(VtxBatch::rec) VtxBatch::rec->set(VtxBatch::attr_slot(i),x,y,z,w); else glVertexAttrib4f(i,x,y,z,w);
}
inline void vbMultiTexCoord4d(GLenum t,double s,double r,double p,double q) {
	if(VtxBatch::rec) VtxBatch::rec->set(VtxBatch::tex_slot(t-GL_TEXTURE0),(float)s,(float)r,(float)p,(float)q);
	else glMultiTexCoord4d(t,s,r,p,q);
}
#endif /*GLSLMGR_H_*/
