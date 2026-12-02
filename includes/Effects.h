// Effects

#ifndef _EFFECTS_H
#define _EFFECTS_H

#include "Raster.h"
class SurfacePoint;

#define WATER_UNKNOWN 0xffffffff

class EffectsMgr : public RasterMgr
{
	GLuint shadowMapFBO;
	GLuint depthTextureId;
	GLuint jitterTextureId;
	GLuint shadow_map_height;
	GLuint shadow_map_width;
	GLuint heightMapFBO;     // height map shadows: HLEVELS nested square maps
	GLuint heightTextureId;  // stacked in y (level 0 = coarsest, at the bottom)
	int    hmap_size;        // texels per level (square)
	bool   height_valid[HLEVELS]; // the level holds a map
	Point  height_eye[HLEVELS];   // eye over the planet when the level was drawn
	double height_R;              // level 0 half width
	void   initHeightMap();
	GLuint placeMapFBO;      // height mode placement shadows: PLEVELS square
	GLuint placeTextureId;   // light view maps stacked in y (level 0 = nearest)
	int    pmap_size;        // texels per level (square)
	void   initPlaceMap();
public:
	static const double HSCALE;  // size ratio of the nested height maps (HLEVELS)
    // called between the effects pass and postproc (EffectsMgr::apply):
    // reads the effects output (FBOTex3/FBOTex4), writes attachments 0/1;
    // returns true if it wrote them (postproc then reads FBOTex1/FBOTex2).
    // Set by CloudLayer (volume clouds drawn over the terrain).
    static bool (*post_effects_hook)();
    static bool post_onepass;
    static char *shadow_vert;
    static char *shadow_geom;
    static char *shadow_defs;
	void enableShadowMap(bool b);
    static void setShadowProgram(const char*vert,const char*geom, char *defs){
    	shadow_vert=vert;
     	shadow_geom=geom;
     	shadow_defs=defs;
   }
	GLuint shadow_map_ratio;

	// sky view reflections (see Scene::render_skyview)
	int    skyview_enable;   // allow the extra sky view render
	int    skyview_ids;      // 1: extra id pass so terrain in the sky view is adapted
	                         //    like visible terrain (sharper, costs adapt time)
	                         // 0: draw it at the coarse hidden level (default)
	double skyview_margin;   // extra coverage above the flat-water mirror view (degrees)
	double skyview_max;      // max sky view vertical fov (degrees)
	bool   skyview_valid;    // sky view rendered for this frame
	int    skyview_minpix;   // min visible water pixels (last frame) to use the sky view
	GLuint water_query;      // occlusion query: water pixels drawn by the auximage pass
	bool   water_query_pending;
	GLuint water_pixels;     // result of the last completed water query (WATER_UNKNOWN: none yet)
	bool   skyview_water(bool wait=false); // enough water was visible in the last frame
	bool   skyview_wanted(); // reflections need tracing & view is compatible
	bool   update_skyview(); // compute View::sky_* for the current view, true if needed
	void create_jitter_lookup(int size, int samples_u, int samples_v);
	void initShadowTexture();
	EffectsMgr();
	~EffectsMgr();
	void render();
	void apply();

	void init_render();

	void setProgram(int);
	void renderBgShadows();
	void applyBgShadows();
	void renderFgShadows();
	
	void applyShadows();
	void init_shadows();
 	void render_shadows();
 	void render_height_map(int w, int h);
 	bool render_place_map(int w, int h);
 	void setShadowProj(bool b);
 	bool shadowProj() { return shadow_proj;}
};
extern EffectsMgr Raster;
#endif

