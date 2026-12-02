#include "Effects.h"
#include "RenderOptions.h"
#include "AdaptOptions.h"
#include "matrix.h"
#include "MapNode.h"
#include "MapClass.h"
#include "KeyIF.h"
#include "matrix.h"
#include "GLSLMgr.h"
#include "GLSLVars.h"
#include "defs.h"
#include "Plants.h"
#include "Rocks.h"

extern int test3,test5,test7;

EffectsMgr Raster;	// one and only global object
bool (*EffectsMgr::post_effects_hook)()=0;
bool EffectsMgr::post_onepass=false;

#define	JITTER_SIZE 16
#define SMAPTEXID   1
#define JMAPTEXID   2
#define PMAPTEXID   3   // height mode: the placements' light view map (PlaceMap)
//#define DEBUG_EFFECTS

static const char *pgmnames[]={"RENDER","EFFECTS","POSTPROC","SHADOW_ZVALS","SHADOWS","SHADOWS_FINISH","PLACE_ZVALS","PLACE_SHADOWS"};
// Effects supported (using shaders)
//  1. haze (horizontal)
//  2. vfog (vertical)
//     TODO: support shader density distribution functions
//  3. water (reflection, transparency)
//     sky view: extra render above the top of the screen for reflections
//     (Scene::render_skyview, update_skyview, effects.frag traceSky)
//  4. anti-aliasing
//  5. shadows
//     TODO: multiple objects (background shadows)
//     TODO: optimize blur (in current scheme shadow edge width is view dependent)
//     TODO: figure out why "proj" mode results are so view dependent
//  6. HDR (new)
//     TODO: develop a better tone mapping algorithm
// Algorithms
// I. haze,fog, water effects
//  1. Scene objects rendered in three passes
//  2. Render pass (all objects): (output=RTT)
//     writes gl_FragData[0] = image
//     writes gl_FragData[1] = FBO data (r=illumination)
//     shader generated from Object::setProgram
//     CallList from MapNode::SVertex data
//  3. Raster-render pass (viewobj only): (output=RTT)
//     gl_FragData[0] = FBOTex1   pass-thru image data from Render pass
//     gl_FragData[1] = raster data
//     shader from Effects.cpp::setProgram (auximage.vert,auximage.frag)
//     CallList generated from EffectsMgr::Vertex data
//     in auximage.frag gl_FragCoord.z saved in gl_FragData[2].r
//  4. Raster-apply passes: (output=Frame Buffer)
//     FBOTex1   contains image
//     FBOTex2   contains raster helper data
//     Effects.cpp::setProgram loads effects.vert,effects.frag
//     depth data in FBOTex3.a converted to distance
//     Haze color alpha blended with FBOTex1 (image) using distance
//  Notes:
//  1. In (2-4) gl_FragData[1].b = tid acts as a fg/bg flag
//     - In (2) Object shaders need to write out gl_FragData[1].b=0
//  2. In (2) for sky semi-transparency illumination for outside
//     objects (moons,stars etc) encoded in gl_FragData[1].r
//     - in sky shader background objects get alpha ~ illumination
//     - at sky shader end (and cloud shader) gl_FragData[1].r reset to zero.
//  3. disabling GL_BLEND in (3) and (4) frees up .a component in FBOTex1
//     - in (3) illumination is calculated in v.s. and saved in gl_FragData[1].a
//  4. passing depth in as an attribute results in insufficient precision unless
//     RTT buffers given a data size of 32 bits (which causes older graphics cards
//     to run glacially slow)
//     - could not figure out how to create a texture from GLSLMgr::dbo_rect
//     - but capturing depth buffer in (2) and converting z to distance in (3)
//       resulted in similar result to using 32 bit RTT buffers (not sure why).
// II. anti-aliasing, HDR
//  1. image processing
//     - uses RTT texture generated in I above as input
// III. shadows

char *EffectsMgr::shadow_vert=0;
char *EffectsMgr::shadow_geom=0;
char *EffectsMgr::shadow_defs=0;
const double EffectsMgr::HSCALE=4.0;

EffectsMgr::EffectsMgr(){
	shadowMapFBO=0;
	depthTextureId=0;
	jitterTextureId=0;
	shadow_map_ratio=4;
	shadow_map_height=0;
	shadow_map_width=0;
	shadow_proj=false;
	heightMapFBO=0;
	heightTextureId=0;
	hmap_size=0;
	placeMapFBO=0;
	placeTextureId=0;
	pmap_size=0;
	for(int k=0;k<HLEVELS;k++)
		height_valid[k]=false;
	height_R=0;
	skyview_enable=1;
	skyview_ids=0;   // 0: sky view uses the coarse hidden-level terrain (cheap)
	skyview_margin=8;
	skyview_max=120;
	skyview_valid=false;
	skyview_minpix=64;
	water_query=0;
	water_query_pending=false;
	water_pixels=WATER_UNKNOWN;
}
EffectsMgr::~EffectsMgr(){
	if(shadowMapFBO>0)
		glDeleteFramebuffers(1, &shadowMapFBO);
	if(depthTextureId>0)
		glDeleteTextures(1,&depthTextureId);
	if(jitterTextureId>0)
		glDeleteTextures(1,&jitterTextureId);
	if(heightMapFBO>0)
		glDeleteFramebuffers(1, &heightMapFBO);
	if(heightTextureId>0)
		glDeleteTextures(1,&heightTextureId);
	if(water_query>0)
		glDeleteQueries(1,&water_query);
}

//-------------------------------------------------------------
// EffectsMgr::skyview_wanted() true if traced reflections could use the
// extended sky view (a render of the scene rotated up past the top of the
// normal frustum - see Scene::render_skyview and effects.frag)
//-------------------------------------------------------------
bool EffectsMgr::skyview_wanted()
{
	if(!skyview_enable || !Render.draw_shaded() || !reflections() || !Render.raytrace())
		return false;
	if(!TheScene->viewobj || !TheScene->spherical())
		return false;
	if(TheScene->light_view() || TheScene->test_view())
		return false;
	return true;
}

//-------------------------------------------------------------
// EffectsMgr::skyview_water() true if the last water (auximage) pass drew
// at least skyview_minpix water/ice pixels.
// The count comes from an occlusion query around render_auximage() in
// apply(), read back here (one frame late, never stalls: if the result
// isn't ready yet the previous count is kept). The water pass runs only
// while the view object has visible water nodes (do_water), so when no
// water is in view the count drops to 0 and the sky view render and its
// id pass are skipped. When water comes back into view it starts again
// one frame later.
// Until the water pass has produced a count (first frame water is in view,
// e.g. the first view of a scene) the water is assumed to be visible, so
// the sky view isn't missing from that frame - which may be the only one
// rendered until the view changes.
//-------------------------------------------------------------
bool EffectsMgr::skyview_water(bool wait)
{
	if(water_query_pending && water_query>0){
		GLuint avail=wait?1:0;   // wait: GL_QUERY_RESULT blocks until ready
		if(!wait)
			glGetQueryObjectuiv(water_query,GL_QUERY_RESULT_AVAILABLE,&avail);
		if(avail){
			glGetQueryObjectuiv(water_query,GL_QUERY_RESULT,&water_pixels);
			water_query_pending=false;
		}
	}
	// no count yet (first frame with water in view): assume it's visible
	if(water_pixels==WATER_UNKNOWN)
		return true;
	return water_pixels>=(GLuint)skyview_minpix;
}

//-------------------------------------------------------------
// EffectsMgr::update_skyview() set the sky view lens and tilt (View::sky_*)
//
// For flat water the reflected rays are the normal view's rays mirrored in
// the horizon plane, so the sky view only has to span from the top edge of
// the normal view up to the highest mirrored ray of any pixel below the
// horizon (+ skyview_margin for wave/shore normals). That is nothing when
// looking up and up to 2x the downward pitch when looking down.
// The sky view shares the eye and is rotated about the camera x axis only,
// so its bottom edge plane coincides with the top edge plane of the
// normal view and a ray leaving the top of the screen enters it directly.
// returns false if no part of the reflections can leave the normal view
//-------------------------------------------------------------
bool EffectsMgr::update_skyview()
{
	View::sky_view=false;
	double f=RPD*TheScene->fov;
	double ty=tan(0.5*f);
	double tx=ty*TheScene->aspect;

	// local "up" in camera space (see View::model_ref, spherical case):
	// camera elevation = pitch+view_tilt, rolled by view_skew
	double t=RPD*(TheScene->pitch+TheScene->view_tilt);
	double s=RPD*TheScene->view_skew;
	Point up(-sin(s)*cos(t), cos(s)*cos(t), -sin(t));

	const int N=12;
	static Point Rs[(N+1)*(N+1)];
	int nr=0;
	double phimax=-1e9;
	for(int i=0;i<=N;i++){
		for(int j=0;j<=N;j++){
			double x=2.0*i/N-1;
			double y=2.0*j/N-1;
			Point V(x*tx,y*ty,-1);
			V=V.normalize();
			double e=V.dot(up);
			if(e>-1e-3)          // above the horizon: can't be (lower) water
				continue;
			Point R=V-up*(2*e);  // mirrored in the horizon plane
			double phi=atan2(R.y,-R.z);
			phimax=phi>phimax?phi:phimax;
			Rs[nr++]=R;
		}
	}
	if(nr==0)
		return false;

	double lo=0.5*f;                       // top edge of the normal view
	double hi=phimax+RPD*skyview_margin;
	if(hi<=lo+RPD*1.0)
		return false;
	double vmax=RPD*skyview_max;
	if(hi-lo>vmax)
		hi=lo+vmax;
	double ov=2.0*f/(TheScene->viewport[3]>0?TheScene->viewport[3]:512); // ~2 pixel overlap
	double v=hi-lo+ov;
	double a=lo-ov+0.5*v;                  // tilt of the sky view center

	// horizontal coverage: the reflected rays in range and the top edge of the normal view
	double ca=cos(a),sa=sin(a);
	double txa=0;
	Point C[2]={Point(-tx,ty,-1),Point(tx,ty,-1)};
	for(int k=0;k<nr+2;k++){
		Point R=k<nr?Rs[k]:C[k-nr];
		double phi=atan2(R.y,-R.z);
		if(k<nr && (phi<lo-ov || phi>hi))
			continue;
		double qx=R.x;
		double qz=-sa*R.y+ca*R.z;
		if(-qz<0.05)
			continue;
		double w=fabs(qx)/(-qz);
		txa=w>txa?w:txa;
	}
	double txmax=tan(RPD*70.0);
	txa=txa*1.05;
	txa=txa<tx?tx:txa;
	txa=txa>txmax?txmax:txa;

	View::sky_tilt=a/RPD;
	View::sky_fy=1.0/tan(0.5*v);
	View::sky_fx=1.0/txa;
	return true;
}

//-------------------------------------------------------------
// EffectsMgr::init_render()	collect enables for raster scans
//-------------------------------------------------------------
void EffectsMgr::init_render()
{
	bool old_mode=do_shaders;
	RasterMgr::init_render();
	do_shaders=do_vfog||do_haze||do_water||do_edges||do_hdr;
	if(!Render.draw_shaded())
		do_shaders=false;
	if(TheScene->light_view()|| TheScene->test_view()){
		do_shaders=true;
		do_shadows=do_water=do_haze=do_fog=false;
	}

	if(old_mode !=do_shaders){
	   TheScene->set_changed_render();
	   cout<<"EffectsMgr::init_render set_changed_render"<<endl;
	   Raster.shadow_count=0;
	}
}

//-------------------------------------------------------------
// EffectsMgr::render()	create effects image
//-------------------------------------------------------------
void EffectsMgr::render() {
	//setView();
	if (!Render.draw_shaded()){  //  if using shaders all done in apply call
		RasterMgr::render();
	}
	else {
		GLSLMgr::setFBOReset();
		GLSLMgr::setFBOWritePass();     // bind FBO for render_objects() gl_FragData writes
		GLSLMgr::renderToFrameBuffer=false; // divert output to RTT
	}
}

//-------------------------------------------------------------
// EffectsMgr::setApplyProgram()	apply raster effects to image
//-------------------------------------------------------------
void EffectsMgr::setProgram(int type){
	
	GLint    vport[4];
	TheScene->getViewport(vport);
	GLSLVarMgr vars;
	bool effects=do_vfog||do_haze||do_water;
	Color c;
	Point p;
	double zn=TheScene->znear;
	double zf=TheScene->zfar;
	double ws1=1/zn;
	double ws2=(zn-zf)/zf/zn;
	double af=rampstep(0,TheScene->maxht,TheScene->height,1,0);
	double wht=(TheScene->elevation-sea_level)/FEET;
	GLSLMgr::clrDefString();

#ifdef DEBUG_EFFECTS
	   cout << "loading program:"<<pgmnames[type]<<endl;
#endif
	char defs[512]="";
	switch(type){
	case PLACE_ZVALS:
	case SHADOW_ZVALS:
		if(type==PLACE_ZVALS){
			if(shadow_defs)
				sprintf(GLSLMgr::defString+strlen(GLSLMgr::defString),(const char*)shadow_defs);
			GLSLMgr::loadProgram(shadow_vert,(char*)"shadows_zvals.frag",shadow_geom);
		}
		else if(TheMap && TheMap->hasGeometry()){
			sprintf(GLSLMgr::defString+strlen(GLSLMgr::defString),"#define TESSLVL %d\n",Map::tessLevel());
			TheMap->setGeometryDefs();
		    GLSLMgr::loadProgram("shadows.gs.vert","shadows_zvals.frag","shadows_zvals.geom");
		    TheMap->setGeometryPrgm();
	    }
		else
		    GLSLMgr::loadProgram("shadows_zvals.vert","shadows_zvals.frag");
		vars.newBoolVar("lighting",false);
		break;
	case PLACE_SHADOWS:
	case SHADOWS:
		if(place_pass || zpre_pass)   // depth only: placements from the light (render_place_map), or the eye pass prepass
			sprintf(defs+strlen(defs),"#define PLACE_ZPASS\n");
		else if(height_active){
			sprintf(defs+strlen(defs),"#define HEIGHT_MARCH\n#define HLEVELS %d\n",(int)HLEVELS);
			if(place_active)
				sprintf(defs+strlen(defs),"#define PLACE_MAP\n#define PLEVELS %d\n",(int)PLEVELS);
		}
		if(height_active){
			// march quality from the shadow views (1-8, default 4): step cap
			// 0.5/q level 0 texels, levels up to 4q texels a step, 160q steps
			int q=shadow_views<1?1:shadow_views;
			sprintf(defs+strlen(defs),"#define HM_MAXSTEP %g\n#define HM_LEVELSTEP %g\n#define HM_STEPS %d\n",
				0.5/q,4.0*q,160*q);
		}
		if(shadow_proj)
			sprintf(defs+strlen(defs),"#define USING_PROJ\n");
		if(debug_shadows() && shadow_test>0)
			sprintf(defs+strlen(defs),"#define SHADOW_TEST\n");
		if (TheScene->viewtype==ORBITAL)
			sprintf(defs+strlen(defs),"#define ORBITAL\n");
		GLSLMgr::setDefString(defs);
		if(type==PLACE_SHADOWS){
			GLSLMgr::loadProgram(shadow_vert,"shadows.frag",shadow_geom);
		}
		else if(TheMap && TheMap->hasGeometry()){
			sprintf(GLSLMgr::defString+strlen(GLSLMgr::defString),"#define TESSLVL %d\n",Map::tessLevel());
			TheMap->setGeometryDefs();
			GLSLMgr::loadProgram("shadows.gs.vert","shadows.frag","shadows.geom");
		    TheMap->setGeometryPrgm();
	    }
		else
		    GLSLMgr::loadProgram("shadows.vert","shadows.frag");
		if (useCascades || shadow_vcnt >= shadow_vsteps-1) {
		    vars.newFloatVar("vleft", 0.0f);
		    vars.newFloatVar("vright", 1e30f);
		} else {
		    vars.newFloatVar("vleft",(float)shadow_vleft);
		    vars.newFloatVar("vright",(float)shadow_vright);
		}
		vars.newFloatArray("smat",smat,16);
		vars.newIntVar("ShadowMap",SMAPTEXID);
		vars.newIntVar("JitterMap",JMAPTEXID);
		if(height_active && place_active && !place_pass && !zpre_pass){
			static const char *pnames[]={"pmats[0]","pmats[1]","pmats[2]","pmats[3]","pmats[4]",
				"pmats[5]","pmats[6]","pmats[7]"};
			vars.newIntVar("PlaceMap",PMAPTEXID);
			for(int k=0;k<PLEVELS;k++)
				vars.newFloatArray((char*)pnames[k],pmat[k],16);
			float ps[PLEVELS+1];
			for(int k=0;k<=PLEVELS;k++)
				ps[k]=(float)psplit[k];
			vars.newFloatArray("psplits",ps,PLEVELS+1);
			vars.newFloatVar("psize",(float)psize);
		}
		vars.newFloatVar("shadowmap_ratio",shadow_map_ratio);
		vars.newFloatVar("xmax",GLSLMgr::width*shadow_map_ratio);
		vars.newFloatVar("ymax",GLSLMgr::height*shadow_map_ratio);
		vars.newFloatVar("ws1",ws1);
		vars.newFloatVar("ws2",ws2);

		vars.newFloatVar("shadow_intensity",shadow_intensity);
		vars.newIntVar("light_index",light_index());
		vars.newBoolVar("lighting",true);

		if(shadow_proj)
			vars.newFloatVar("fwidth",shadow_blur*0.1);
		else
			vars.newFloatVar("fwidth",shadow_blur);
		p=TheScene->viewobj->point.mm(TheScene->invViewMatrix);
		p=p.mm(TheScene->viewMatrix);
		Raster.center=p;
		p=light()->point;
		vars.newFloatVec("Light",p.x,p.y,p.z);
		vars.newIntVar("view",shadow_vcnt);
		vars.newIntVar("views",shadow_vsteps);
		vars.newIntVar("shadow_test",shadow_test);
		if(height_active){
			static const char *hnames[]={"hmats[0]","hmats[1]","hmats[2]","hmats[3]","hmats[4]",
				"hmats[5]","hmats[6]","hmats[7]"};
			set_hmat();
			for(int k=0;k<HLEVELS;k++)
				vars.newFloatArray((char*)hnames[k],hmat[k],16);
			vars.newFloatArray("htexels",htexels,HLEVELS);
			vars.newFloatArray("hdepths",hdepths,HLEVELS);
			vars.newFloatVar("hsize",(float)hsize);
			// penumbra: the light's angular diameter D (the sun's disk), scaled
			// by the shadow blur (0.2: as is). shadows.frag: lit fraction =
			// 0.5+hsoft*clearance/distance, hsoft=1/D (the penumbra straddles
			// the geometric edge, widening with the distance from the caster)
			double D=0.0093;  // (the sun from the earth, if the light has no size)
			Point lp=light()->point;
			if(light()->size>0 && lp.length()>0)
				D=2*light()->size/lp.length();
			D*=shadow_blur/0.2;
			if(D<1e-6) D=1e-6;     // (blur 0: hard edges)
			vars.newFloatVar("hsoft",(float)(1.0/D));
		}
		break;

	case SHADOWS_FINISH:
		GLSLMgr::setDefString(defs);
		GLSLMgr::loadProgram("shadows_finish.vert","shadows_finish.frag");
		break;


	case RENDERPGM:  // auximage.frag - water effects
		if(Render.lighting())
			sprintf(defs,"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),Lights.size);
		else
			sprintf(defs,"#define LMODE %d\n#define NLIGHTS %d\n",Render.light_mode(),0);

		if(shadows())
			sprintf(defs+strlen(defs),"#define SHADOWS\n");
		if(TheScene->inside_sky())
			sprintf(defs+strlen(defs),"#define SKY\n");
		else{
			twilite_min=-1;
			twilite_max=1;
			twilite_dph=0;
		}
		c=sky_color;
        
		vars.newFloatVec("WaterSky",c.red(),c.green(),c.blue(),c.alpha());
		// traced reflections replace the constant sky-color reflection
		if(reflections() && Render.raytrace())
			sprintf(defs+strlen(defs),"#define RAYTRACE\n");
		{   // sunrise/sunset tint for the sun's glint (sunlight.h)
			Sky *sky=TheScene->viewobj?((Orbital*)TheScene->viewobj)->get_sky():0;
			Sky::setSunVars(vars,sky);
		}
		//if(do_water)
		//	sprintf(defs+strlen(defs),"#define WATER\n");
		GLSLMgr::setDefString(defs);
		GLSLMgr::loadProgram("auximage.vert","auximage.frag");
       
		vars.newFloatVec("WaterColor1",water_color1.red(),water_color1.green(),water_color1.blue(),water_color1.alpha());
		vars.newFloatVec("WaterColor2",water_color2.red(),water_color2.green(),water_color2.blue(),water_color2.alpha());
		vars.newFloatVec("IceColor1",ice_color1.red(),ice_color1.green(),ice_color1.blue(),ice_color1.alpha());
		vars.newFloatVec("IceColor2",ice_color2.red(),ice_color2.green(),ice_color2.blue(),ice_color2.alpha());

		vars.newFloatVar("ice_clarity",ice_clarity);
		vars.newFloatVar("water_clarity",water_clarity);

		vars.newFloatVar("water_reflection",water_color1.alpha());
		vars.newFloatVar("ice_reflection",ice_color1.alpha());

		vars.newFloatVar("water_saturation",water_color2.alpha()*water_modulation());
		vars.newFloatVar("ice_saturation",ice_color2.alpha()*water_modulation());

		vars.newFloatVar("water_mix",water_mix*af);
		vars.newFloatVar("ice_mix",ice_mix*af);

		vars.newFloatVar("water_dpr",water_dpr*water_color1.alpha());
		vars.newFloatVar("ice_dpr",water_dpr*ice_color1.alpha());
		
		vars.newFloatVar("dpm",water_dpm);
		// water tab Shine/Albedo for the sun glint (auximage.frag)
		vars.newFloatVar("water_shine",water_shine);
		vars.newFloatVar("ice_shine",ice_shine);
		vars.newFloatVar("water_albedo",water_specular);
		vars.newFloatVar("ice_albedo",ice_specular);
      
		vars.newFloatVar("twilite_min",twilite_min);
		vars.newFloatVar("twilite_max",twilite_max);
		vars.newFloatVar("twilite_dph",twilite_dph);
		vars.newFloatVec("Shadow",shadow_color.red(),shadow_color.green(),shadow_color.blue(),shadow_value);
		break;

	case EFFECTSPGM:
		if(do_haze)
			sprintf(defs+strlen(defs),"#define HAZE\n");
		if(do_vfog)
			sprintf(defs+strlen(defs),"#define FOG\n");
		if(do_water){
			sprintf(defs+strlen(defs),"#define WATER\n");
			if(reflections()){
				sprintf(defs+strlen(defs),"#define REFLECT\n");
				if(Render.raytrace()){
					sprintf(defs+strlen(defs),"#define RAYTRACE\n");
					if(skyview_valid)
						sprintf(defs+strlen(defs),"#define SKYVIEW\n");
				}
			}
		}
		if(shadows()){
			if(shadow_test>0 && debug_shadows())
				sprintf(defs+strlen(defs),"#define SHADOW_TEST\n");
			else
				sprintf(defs+strlen(defs),"#define SHADOWS\n");
		}
		GLSLMgr::setDefString(defs);
		GLSLMgr::loadProgram("effects.vert","effects.frag");
		vars.newIntVar("shadow_test",shadow_test);
		c = haze_color;
		//c.print();
		vars.newFloatVec("Haze",c.red(),c.green(),c.blue(),c.alpha());
		vars.newFloatVar("haze_grad",haze_grad);
		vars.newFloatVar("haze_zfar",haze_zfar);	// kept for the shader's now-unused uniform decl; not read by the HAZE block anymore
		vars.newFloatVar("haze_min",haze_min);
		vars.newFloatVar("haze_max",haze_max);
		vars.newFloatVar("haze_ampl",haze_hf);
		c=fog_color;
		vars.newFloatVec("Fog",c.red(),c.green(),c.blue(),c.alpha());
		vars.newFloatVar("fog_ampl",fog_vf);

		vars.newFloatVar("ice_reflection",ice_color1.alpha());
		vars.newFloatVar("water_reflection",water_color1.alpha());

		vars.newFloatVar("water_dpr",water_dpr*water_color1.alpha());
		vars.newFloatVar("ice_dpr",water_dpr*ice_color1.alpha());

		vars.newFloatVec("Shadow",shadow_color.red(),shadow_color.green(),shadow_color.blue(),shadow_value);
		{
			// screen-space reflections: camera lens of the normal view and
			// the sky view (see update_skyview, effects.frag traceSky)
			double fy=1.0/tan(0.5*RPD*TheScene->fov);
			vars.newFloatVec("main_lens",fy/TheScene->aspect,fy,0,0);
			double a=RPD*View::sky_tilt;
			vars.newFloatVec("sky_lens",cos(a),sin(a),View::sky_fx,View::sky_fy);
		}
		break;

	case POSTPROCPGM:
	    float texCoordOffsets[5*5*2];
	    for(int i = 0; i< 5; i++){
	    	for(int j = 0; j< 5; j++){
	    		int idx=(((i*5)+j)*2)+0;
	            texCoordOffsets[idx] = -2.0 + j;
	            texCoordOffsets[idx+1] = -2.0 + i;
	    	}
	    }
		if(do_hdr)
			sprintf(defs+strlen(defs),"#define HDR\n");
    	if(Raster.filter_show())
    		sprintf(defs+strlen(defs),"#define SHOW\n");
		if(do_edges){
			sprintf(defs+strlen(defs),"#define EDGES\n");
			if(filter_big())
				sprintf(defs+strlen(defs),"#define BIG_KERNEL\n");
//			switch(filter_type()){
//			case FILTER_TYPE1:
//				sprintf(defs+strlen(defs),"#define FILTER1\n");
//				break;
//			case FILTER_TYPE2:
//				sprintf(defs+strlen(defs),"#define FILTER2\n");
//				break;
//			default:
//				sprintf(defs+strlen(defs),"#define FILTER3\n");
//				break;
//			}
		}
		if(!effects || post_onepass)
			sprintf(defs+strlen(defs),"#define ONEPASS\n");
		GLSLMgr::setDefString(defs);
		GLSLMgr::loadProgram("postproc.vert","postproc.frag");
		GLhandleARB program=GLSLMgr::programHandle();
		int uniformLoc = glGetUniformLocationARB(program, "tc_offset" );
		if( uniformLoc > -1 )
			glUniform2fvARB( uniformLoc, 25, texCoordOffsets );
		else
			printf("tc_offset not in program");
		vars.newFloatVar("color_ampl",filter_color_ampl);
		vars.newFloatVar("normal_ampl",filter_normal_ampl);
		vars.newFloatVar("hdr_min",hdr_min);
		vars.newFloatVar("hdr_max",hdr_max);
		// global exposure (postproc.frag). Uses the HDR Min/Max sliders
		// (hdr_*_base) directly - the time-of-day deltas in set_ldp() were
		// a manual stand-in for the adaptation the shader now does itself.
		//   Min (0-30, default 7): how much dark scenes may be brightened
		//   Max (0-10, default 3): how much bright scenes may be darkened
		//   defaults: emax ~2.05x, emin ~0.87x - so a normal daylight frame
		//   (log-average ~0.5) is left alone, dusk/dawn are lifted, and a
		//   white-out (dense noon haze) is only dimmed slightly
		vars.newFloatVar("hdr_key",0.5);
		vars.newFloatVar("hdr_emax",1.0+0.15*hdr_min_base);
		vars.newFloatVar("hdr_emin",1.0/(1.0+0.05*hdr_max_base));
		break;
	}
	vars.newFloatVar("fog_znear",fog_min);
	vars.newFloatVar("fog_zfar",fog_max);
	vars.newFloatVar("fog_vmin",fog_vmin);
	vars.newFloatVar("fog_vmax",fog_vmax);
	vars.newFloatVar("ws1",ws1);
	vars.newFloatVar("ws2",ws2);
	vars.newFloatVar("dh",1.0/vport[2]);
	vars.newFloatVar("dv",1.0/vport[3]);
	vars.newFloatVar("zf",TheScene->zfar);
	vars.newFloatVar("zn",TheScene->znear);
	vars.newFloatVar("feet",FEET);
	vars.newFloatVar("fov",TheScene->fov*RPD);
	p=TheScene->xpoint;
	vars.newFloatVec("pv",p.x,p.y,p.z);

	// Render Program variables

	vars.newFloatVec("center",center.x,center.y,center.z);
	GLhandleARB program=GLSLMgr::programHandle();

	if(!program){
		cout << "could not load program"<<endl;
		return;
	}
	if(GLSLMgr::CommonID1 >= 0)
		GLSLMgr::CommonID1=glGetAttribLocation(program,"CommonAttributes1"); // Constants1

 	vars.setProgram(program);
	vars.loadVars();
	GLSLMgr::loadVars();
	GLSLMgr::setProgram();
	TheScene->setProgram();
}

//-------------------------------------------------------------
// EffectsMgr::apply()	apply effects image
//-------------------------------------------------------------
void EffectsMgr::apply(){
	
	if (Render.draw_shaded()&& do_shaders){
		set_render_type(SHADERS);
		GLSLMgr::beginRender();
	    // pass 1 : load auximage shaders. write depth etc. to FBO2
		GLSLMgr::pass=0;
		TheScene->set_frontside();
		//glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		//glClear(GL_DEPTH_BUFFER_BIT); // note: color buffer has scene image
		//glDisable(GL_BLEND);
		surface=1;
		if(do_water){
			set_show_water(1);
			surface=2;
			glDisable(GL_BLEND);
			//set_all();
			setProgram(RENDERPGM);

			// screen-space reflections: auximage.frag also writes the reflection
			// ray to gl_FragData[2] -> attachment 3 (FBOTex4), which is free
			// until the effects pass overwrites it
			bool ssr=reflections() && Render.raytrace();
			GLint oldfbo=0;
			if(ssr){
				glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&oldfbo);
				glBindFramebuffer(GL_FRAMEBUFFER_EXT,GLSLMgr::fbo_rect);
				// gl_FragData[3] -> attachment 4 (FBOTex5): reflected ray direction + eye depth
				GLenum mrtw[] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT, GL_COLOR_ATTACHMENT3_EXT, GL_COLOR_ATTACHMENT4_EXT};
				glDrawBuffers(4,mrtw);
				glBindFramebuffer(GL_FRAMEBUFFER_EXT,oldfbo);
			}
			// count the visible water pixels (EffectsMgr::skyview_water)
			if(ssr){
				if(water_query==0)
					glGenQueries(1,&water_query);
				glBeginQuery(GL_SAMPLES_PASSED,water_query);
			}
			else{
				water_pixels=WATER_UNKNOWN;
				water_query_pending=false;
			}
			render_auximage(); // render land surface note: calls glDisable(GL_BLEND)
			if(ssr){
				glEndQuery(GL_SAMPLES_PASSED);
				water_query_pending=true;
			}
			glFlush();
			if(ssr){
				glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT,&oldfbo);
				glBindFramebuffer(GL_FRAMEBUFFER_EXT,GLSLMgr::fbo_rect);
				GLenum mrt0[] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT};
				glDrawBuffers(2,mrt0);
				glBindFramebuffer(GL_FRAMEBUFFER_EXT,oldfbo);
			}
			Color ambient=((Planetoid*)TheScene->viewobj)->ambient;
			Color diffuse=((Planetoid*)TheScene->viewobj)->diffuse;
			Lights.setAmbient(ambient);
			Lights.setDiffuse(diffuse);
			glColor4d(1,0,0,1);
			set_show_water(0);
			surface=1;
		}
		else{ // no water pass: no water in view
			water_pixels=WATER_UNKNOWN;
			water_query_pending=false;
		}

	    // following passes use full screen render (2 triangles)

		surface=1;
		bool effects=do_vfog||do_haze||do_water;

		GLSLMgr::renderToFrameBuffer=true;// for read pass set output to FB
		if(effects /*&& (do_edges||do_hdr)*/){
			// sometimes get artifacts when reading and writing to same draw buffers in two-pass render
			// - need to "pong-pong" between buffer objects
			// - write to buffers 3&4 in effects pass (maps to FBOTex3 & FBOTex4)
			// - in postproc pass read image and flags from FBOTex3 & FBOTex4 and write out image to buffer 0
			set_effects(true);
			GLSLMgr::setFBOWritePass();
		    GLenum mrt1[] = {GL_COLOR_ATTACHMENT2_EXT, GL_COLOR_ATTACHMENT3_EXT};
			glDrawBuffers(2,mrt1);
			setProgram(EFFECTSPGM);
			GLSLMgr::drawFrameBuffer();
		    GLenum mrt2[] = {GL_COLOR_ATTACHMENT0_EXT, GL_COLOR_ATTACHMENT1_EXT}; // restores default case
			glDrawBuffers(2,mrt2);
			// post effects pass (volume clouds over the terrain): reads the
			// effects image (FBOTex3/4), writes attachments 0/1
			post_onepass=false;
			if(post_effects_hook){
				GLSLMgr::setFBOWritePass();
				post_onepass=post_effects_hook();
				glDrawBuffers(2,mrt2);
			}
			GLSLMgr::setFBOReadPass();
			setProgram(POSTPROCPGM);
			GLSLMgr::drawFrameBuffer();
			post_onepass=false;
		}
		else if(shadows()&&shadow_test&&debug_shadows()){
			GLSLMgr::setFBOReadPass();
			setProgram(EFFECTSPGM);
			GLSLMgr::drawFrameBuffer();
		}
		else if(do_edges||do_hdr){
			GLSLMgr::setFBOReadPass();
			setProgram(POSTPROCPGM);
			GLSLMgr::drawFrameBuffer();
		}
		GLSLMgr::endRender();
		set_render_type(0);
		glEnable(GL_BLEND);
	}
	else if(!Render.draw_shaded()){ // uses old non-shader code
		RasterMgr::apply(); //
	}
}

//-------------------------------------------------------------
// EffectsMgr::render_shadows() render scene with shadows
//-------------------------------------------------------------
void EffectsMgr::render_shadows(){
	GLenum mrt1[] = {GL_COLOR_ATTACHMENT0_EXT,GL_COLOR_ATTACHMENT1_EXT};
	GLenum mrt2[] = {GL_COLOR_ATTACHMENT2_EXT,GL_COLOR_ATTACHMENT3_EXT};

	if(!Render.draw_shaded()){
		glViewport(0,0,GLSLMgr::width,GLSLMgr::height);
		RasterMgr::render_shadows();
		return;
	}

	if(shadow_map_width!=GLSLMgr::width || shadow_map_height!=GLSLMgr::height){
		shadow_map_width=GLSLMgr::width;
		shadow_map_height=GLSLMgr::height;
		initShadowTexture();
	}
	int shadowMapWidth = shadow_map_width * shadow_map_ratio;
	int shadowMapHeight = shadow_map_height * shadow_map_ratio;
	double nscale;
	int cnt=0,i,start,end,j;

	if(jitterTextureId==0)
		create_jitter_lookup(JITTER_SIZE, 8, 8);	// 8 'estimation' samples, 64 total samples

	glViewport(0,0,shadowMapWidth,shadowMapHeight);
	//set_shadows_mode(1);

	init_shadows();  // set "vport" in Raster.cpp to light depth size

	height_active=shouldUseHeightShadows();

	nscale=all_lights()?1.0/Lights.size:1;

	end=Lights.size;
	start=0;

	if(last_light())
		start=end-1;
	else if(first_light())
		end=start+1;

	// multi-light loop

	int shadow_lights=end-start;
	double shad_scale=shadow_value*shadow_darkness;

	bool tmp=Map::use_call_lists;
	Map::use_call_lists=false;
	glUseProgramObjectARB(0); //Using the fixed pipeline to render to the depth buffer

	GLSLMgr::clrBuffers();

	GLSLMgr::setFBOWritePass();
	glDrawBuffers(1,mrt2);
	GLSLMgr::clrBuffers();
	glDrawBuffers(1,mrt1);
	GLSLMgr::clrBuffers();

	if(height_active){
		// height map shadows: the terrain once from above (any light),
		// then per light one eye pass that marches toward the light
		render_height_map(shadowMapWidth,shadowMapHeight);
		for(i=start;i<end;i++){
			set_light(i);
			if(!light()->isEnabled())
				continue;
			shadow_intensity=Lights.intensityFraction(light(),TheScene->shadowobj->point);
			shadow_vcnt=0;
			shadow_vsteps=1;

			// plants and rocks: their own light view map (sets smat)
			place_active=render_place_map(shadowMapWidth,shadowMapHeight);

			glViewport(0,0,GLSLMgr::width,GLSLMgr::height);
			Render.set_front();
			TheScene->project();
			GLSLMgr::setFBOWritePass();
			glActiveTextureARB(GL_TEXTURE0+SMAPTEXID);  // ShadowMap = the height maps
			glBindTexture(GL_TEXTURE_RECTANGLE_ARB,heightTextureId);
			glActiveTextureARB(GL_TEXTURE0+PMAPTEXID);  // PlaceMap = the placements' map
			glBindTexture(GL_TEXTURE_RECTANGLE_ARB,place_active?placeTextureId:0);
			glActiveTextureARB(GL_TEXTURE0);
			glDrawBuffers(1,mrt1);
			// depth prepass: the march is costly and plants overdraw a lot
			// (layers of leaves), so lay down the depth first with depth only
			// programs (PLACE_ZPASS for placements). The eye pass then shades
			// only the visible fragments (early depth test: the height mode
			// shadows.frag has no discard). Pushed back a little so the same
			// surface passes again (the zvals and eye programs may round depth
			// differently). Only with placements: terrain alone hardly
			// overdraws, and the extra pass costs more than it saves
			GLint dfunc=GL_LESS;
			glGetIntegerv(GL_DEPTH_FUNC,&dfunc);
			if(place_active){
				int vc=shadow_vcnt;
				shadow_vcnt=1;              // (not a first cascade: no plant VBO rebuild)
				zpre_pass=true;
				glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
				glPolygonOffset(1.0f,4.0f);
				glEnable(GL_POLYGON_OFFSET_FILL);
				TheScene->shadows_zvals();
				glDisable(GL_POLYGON_OFFSET_FILL);
				glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
				zpre_pass=false;
				shadow_vcnt=vc;
				glDepthFunc(GL_LEQUAL);
			}
			TheScene->shadows_normals();   // shadows.frag HEIGHT_MARCH -> FBOTex1
			glDepthFunc(dfunc);

			glDrawBuffers(1,mrt2);         // FBOTex1->FBOTex3
			enableShadowMap(false);
			setProgram(SHADOWS_FINISH);
			GLSLMgr::drawFrameBuffer();
			next_view();
			cnt++;
			if(!all_lights())
				break;
		}
		// put the shadow map back on its unit: the cascades' ShadowMap reads
		// the rectangle binding (enableShadowMap only sets the 2D one)
		glActiveTextureARB(GL_TEXTURE0+SMAPTEXID);
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,depthTextureId);
		glActiveTextureARB(GL_TEXTURE0+PMAPTEXID);
		glBindTexture(GL_TEXTURE_RECTANGLE_ARB,0);
		glActiveTextureARB(GL_TEXTURE0);
		place_active=false;
		end=start; // skip the cascades
	}

	for(i=start;i<end;i++){
		set_light(i);
		if(!light()->isEnabled())
			continue;
		shadow_intensity=Lights.intensityFraction(light(),TheScene->shadowobj->point);
		//shadow_intensity*=lerp(ldp,-0.5,-1,1,0.5);
		//cout << shadow_intensity << endl;
		init_view();
		j=0;
		glEnable(GL_DEPTH_TEST);

		while(more_views()){
			//GLSLMgr::setFBOWritePass();
			// set light POV
			// 1. render depth from light pov (using shadow map FBO)

			glBindFramebuffer(GL_FRAMEBUFFER_EXT,shadowMapFBO); //Rendering offscreen

			glUseProgramObjectARB(0); //Using the fixed pipeline to render to the depth buffer
			glViewport(0,0,shadowMapWidth,shadowMapHeight);

			//enableShadowMap(false);
			Render.set_back();
			GLSLMgr::clrDepthBuffer();

			set_light_view();

		    glPolygonOffset(4.0f, 2.0f); // increased from 2,1 reduced artifacts
			glEnable(GL_POLYGON_OFFSET_FILL);

			TheScene->shadows_zvals();

			glDisable(GL_POLYGON_OFFSET_FILL);

			// 2. render depth from eye (using shadows shader)
			//    shadow->FBOTex1
			glViewport(0,0,GLSLMgr::width,GLSLMgr::height);

			Render.set_front();
			TheScene->project();

			GLSLMgr::setFBOWritePass();

			enableShadowMap(true);

			glDrawBuffers(1,mrt1);

			TheScene->shadows_normals();

			// 3. copy shadow view intensity to accumulation buffer
			//    FBOTex1->FBOTex3

			glDrawBuffers(1,mrt2);

			enableShadowMap(false);
			setProgram(SHADOWS_FINISH);
			GLSLMgr::drawFrameBuffer();
        
			next_view();

			j++;
			cnt++;
		}
		if(!all_lights())
			break;
	}
	//shadow_vcnt=0;
	glDrawBuffers(2,mrt1);
	set_render_type(0);
	glUseProgramObjectARB(0);
	//glEnable(GL_BLEND);

	GLSLMgr::clrBuffers();
	Map::use_call_lists=tmp;
	GLSLMgr::setTessLevel(Map::tessLevel());
	//set_shadows_mode(0);

	// use shadow intensity data from FBO3 in later passes
}

//-------------------------------------------------------------
// EffectsMgr::initHeightMap() depth texture + FBO for the height maps
//-------------------------------------------------------------
void EffectsMgr::initHeightMap()
{
	GLint maxrect=0;
	glGetIntegerv(GL_MAX_RECTANGLE_TEXTURE_SIZE_ARB,&maxrect);
	hmap_size=2048;
	while(hmap_size*HLEVELS>maxrect && hmap_size>256)
		hmap_size/=2;

	glActiveTextureARB(GL_TEXTURE0+SMAPTEXID);
	glGenTextures(1, &heightTextureId);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB, heightTextureId);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_COMPARE_MODE, GL_NONE);
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_DEPTH_COMPONENT24, hmap_size, hmap_size*HLEVELS, 0,
		GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0);

	glGenFramebuffers(1, &heightMapFBO);
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, heightMapFBO);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT,GL_TEXTURE_RECTANGLE_ARB, heightTextureId, 0);
	if(glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT)
		printf("height map FBO incomplete\n");
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	glActiveTextureARB(GL_TEXTURE0);
}

//-------------------------------------------------------------
// EffectsMgr::render_height_map() terrain depth from straight above
//
// Orthographic views looking down the local vertical at the eye. Their
// depth is a height field in the eye's tangent frame: curvature is in it
// (far terrain is deeper) and rays toward the light are straight lines in
// it, so shadows.frag (HEIGHT_MARCH) can march a pixel toward the light
// through it like a volume. Terrain only (Map::render_zvals skips
// placements and water while height_pass is set).
//
// HLEVELS nested maps centered on the eye, stacked in y: level 0 covers
// the visible terrain (half width R = farthest visible node), each next
// level is HSCALE x smaller (and finer). All levels share the depth range
// and orientation, so a point's level-k texel is its level-0 texel scaled
// about the map center (hmat is level 0's).
//
// Doesn't depend on the light, so it could be kept between frames
// (TODO: re-render a level only after the eye moves a fraction of it).
//-------------------------------------------------------------
void EffectsMgr::render_height_map(int w, int h)
{
	if(!heightMapFBO)
		initHeightMap();
	int S=hmap_size;

	Point sp=TheScene->shadowobj->point;  // planet center (eye at 0,0,0)
	Point up=(Point(0,0,0)-sp).normalize();
	double prad=sp.length();

	double R=visibleRange()*1.02;
	double rmin=1000*FEET;
	if(R<rmin) R=rmin;
	double rmax=0.25*prad;
	if(R>rmax) R=rmax;

	double ztop=0.5*R+2*TheScene->height;   // highest terrain the map can hold
	double zdown=R*R/(2*prad)+0.5*R;        // curvature drop + deepest terrain
	double zn=0.0;
	double zf=ztop+zdown;

	Point fwd=TheScene->cpoint-TheScene->epoint;  // map "up" = view heading
	fwd=fwd-up*fwd.dot(up);
	if(fwd.length()<1e-6){  // looking straight down
		fwd=Point(1,0,0);
		fwd=fwd-up*fwd.dot(up);
		if(fwd.length()<1e-6){
			fwd=Point(0,0,1);
			fwd=fwd-up*fwd.dot(up);
		}
	}
	fwd=fwd.normalize();

	Point e=up*ztop;
	Point c=Point(0,0,0);

	// Draw only the levels that need it. The maps don't depend on the light
	// or the view direction, and they're fixed to the terrain (set_hmat),
	// so a level is kept until:
	// - the eye has moved a quarter of its half width over the planet
	//   (theta, phi, radius: a surface view's eye frame turns with the eye)
	//   or in the eye frame (sp)
	// - for level 0: the visible range is outside what it covers (the range
	//   wobbles a little from frame to frame, so it's drawn 5% larger)
	// - the terrain mesh changed with the view still (refinement after a
	//   move). While moving, adapts refine the mesh every few frames and the
	//   old maps are close enough
	static Point last_sp;
	static unsigned int last_mesh=0;
	extern Map *VisMap;
	unsigned int mesh=VisMap?VisMap->mesh_version:0;
	bool remesh=last_mesh!=mesh && !TheScene->moved();
	last_mesh=mesh;
	Point eye=Point(TheScene->theta,TheScene->phi,TheScene->radius).rectangular();
	static double fmove[HLEVELS]={0};  // eye frame moves since each level was drawn
	double dsp=(sp-last_sp).length();
	last_sp=sp;
	for(int k=0;k<HLEVELS;k++)
		fmove[k]+=dsp;

	bool redraw0=!height_valid[0] || remesh || R>height_R || R<0.8*height_R;
	if(redraw0){
		R*=1.05;
		if(R>rmax) R=rmax;
		height_R=R;
	}
	ztop=0.5*height_R+2*TheScene->height;   // depth range for all levels
	zdown=height_R*height_R/(2*prad)+0.5*height_R;
	zf=ztop+zdown;
	e=up*ztop;

	bool redraw[HLEVELS];
	int nredraw=0;
	double r=height_R;
	for(int k=0;k<HLEVELS;k++){
		double move=(eye-height_eye[k]).length()+fmove[k];
		redraw[k]=(k==0 && redraw0) || !height_valid[k] || remesh || move>0.25*r;
		if(redraw[k])
			nredraw++;
		r/=HSCALE;
	}
	if(!nredraw)
		return;

	glBindFramebuffer(GL_FRAMEBUFFER_EXT,heightMapFBO);
	glUseProgramObjectARB(0);
	Render.set_back();
	glEnable(GL_SCISSOR_TEST);

	r=height_R;
	for(int k=0;k<HLEVELS;k++,r/=HSCALE){
		if(!redraw[k])
			continue;
		glViewport(0,k*S,S,S);
		glScissor(0,k*S,S,S);
		GLSLMgr::clrDepthBuffer();
		TheScene->orthoview(r, zn, zf, e, c, fwd);
		GLdouble hproj[16];
		GLdouble hvp[16]={0.5*S,0,0,0, 0,0.5*S,0,0, 0,0,0.5,0, 0.5*S,0.5*S,0.5,1};
		TheScene->getMatrix(GL_PROJECTION, hproj);
		CMmmul(hvp, hproj, hmat_draw[k], 4);
		for(int i=0;i<16;i++)  // (no terrain drawn: identity)
			hmv_cur[i]=(i%5==0)?1:0;
		hx_cur=Point(0,0,0);
		height_pass=true;
		TheScene->shadows_zvals();
		height_pass=false;
		for(int i=0;i<16;i++)
			hmv_draw[k][i]=hmv_cur[i];
		hx_draw[k]=hx_cur;
		htexels[k]=2*r/S;
		hdepths[k]=zf-zn;
		height_eye[k]=eye;
		fmove[k]=0;
		height_valid[k]=true;
	}
	glDisable(GL_SCISSOR_TEST);
	hsize=S;
}

//-------------------------------------------------------------
// EffectsMgr::initPlaceMap() depth texture + FBO for the placement maps
//-------------------------------------------------------------
void EffectsMgr::initPlaceMap()
{
	GLint maxrect=0;
	glGetIntegerv(GL_MAX_RECTANGLE_TEXTURE_SIZE_ARB,&maxrect);
	pmap_size=2048;
	while(pmap_size*PLEVELS>maxrect && pmap_size>256)
		pmap_size/=2;

	glActiveTextureARB(GL_TEXTURE0+PMAPTEXID);
	glGenTextures(1, &placeTextureId);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB, placeTextureId);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_COMPARE_MODE, GL_NONE);
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_DEPTH_COMPONENT24, pmap_size, pmap_size*PLEVELS, 0,
		GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 0);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB, 0);

	glGenFramebuffers(1, &placeMapFBO);
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, placeMapFBO);
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);
	glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT,GL_TEXTURE_RECTANGLE_ARB, placeTextureId, 0);
	if(glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT)
		printf("placement map FBO incomplete\n");
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	glActiveTextureARB(GL_TEXTURE0);
}

//-------------------------------------------------------------
// EffectsMgr::render_place_map() plants and rocks for height mode
//
// They have holes, gaps and overhangs a height map can't hold, so they get
// light view depth maps of their own, as shadow cascades but placements
// only: PLEVELS maps stacked in y, level k for the pixels at eye distances
// psplit[k]..psplit[k+1] (log spaced out to the farthest placement), so the
// near ones are fine (a bush) and the far ones coarse. Orthographic from the
// light's direction (the sun is far). shadows.frag (PLACE_MAP) picks a
// pixel's level by its eye distance and takes the darker of it and the
// height march.
// Fitted to the casters, not the view: only placements at least minpts
// pixels on screen count (smaller ones' shadows can't be seen), and a level
// covers only where its frustum slice meets their footprints seen from the
// light (a shadow falls where its caster is in the light's view), so the
// texels go where there are shadows. Its depth runs from the casters down
// to the slice's farthest point (the ground they shadow). Outside it, or
// where nothing was drawn, shadows.frag counts the pixel lit.
// returns false if there's nothing to draw (no placements)
//-------------------------------------------------------------
bool EffectsMgr::render_place_map(int w, int h)
{
	const double minpts=2.0;   // smaller on screen (pixels): no shadow worth drawing
	std::vector<PlaceCaster> cs;
	PlantObjMgr::getCasters(cs,minpts);
	Rock3DObjMgr::getCasters(cs,minpts);
	if(cs.empty())
		return false;
	double dp=0;
	for(size_t i=0;i<cs.size();i++){
		double d=cs[i].dist+cs[i].r+(cs[i].b-cs[i].a).length();
		if(d>dp)
			dp=d;
	}
	if(dp<=0)
		return false;
	if(!placeMapFBO)
		initPlaceMap();
	int S=pmap_size;


	// splits: level 0 from the eye to its height above the ground (3 to
	// 20 ft: near the ground the plants right in front need fine texels,
	// thin blades' shadows break up otherwise), the rest log spaced
	dp*=1.05;
	double s1=TheScene->height;
	if(s1<3*FEET)
		s1=3*FEET;
	if(s1>20*FEET)
		s1=20*FEET;
	if(s1>0.5*dp)
		s1=0.5*dp;
	psplit[0]=0;
	for(int k=1;k<=PLEVELS;k++)
		psplit[k]=s1*pow(dp/s1,(double)(k-1)/(PLEVELS-1));

	Point cv=(TheScene->cpoint-TheScene->epoint).normalize();
	double tv=tan(RPD*TheScene->fov/2);
	double th=tv*TheScene->aspect;
	double tr=sqrt(th*th+tv*tv);       // corner slope (any roll)
	Point l=light()->point;
	Point n=TheScene->npoint.normalize();
	// a square around the view axis that holds the frustum at any roll
	Point vr=cv.cross(n);
	if(vr.length()<1e-6)
		vr=cv.cross(Point(1,0,0));
	vr=vr.normalize();
	Point vu=vr.cross(cv).normalize();

	glBindFramebuffer(GL_FRAMEBUFFER_EXT,placeMapFBO);
	glUseProgramObjectARB(0);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_SCISSOR_TEST);
	Render.set_back();

	// the frame the placements are drawn in (and the eye pass reads):
	// pmv*(vertex-px), as the view object sets it up (Map::render_zvals)
	place_probed=false;
	place_probe=place_pass=true;
	TheScene->shadows_zvals();
	place_probe=place_pass=false;
	if(!place_probed){
		glDisable(GL_SCISSOR_TEST);
		return false;
	}
	double mvs=sqrt(pmv[0]*pmv[0]+pmv[1]*pmv[1]+pmv[2]*pmv[2]);
	for(size_t i=0;i<cs.size();i++){
		Point *pp[2]={&cs[i].a,&cs[i].b};
		for(int j=0;j<2;j++){
			Point q=*pp[j]-px;
			pp[j]->x=pmv[0]*q.x+pmv[4]*q.y+pmv[8]*q.z+pmv[12];
			pp[j]->y=pmv[1]*q.x+pmv[5]*q.y+pmv[9]*q.z+pmv[13];
			pp[j]->z=pmv[2]*q.x+pmv[6]*q.y+pmv[10]*q.z+pmv[14];
		}
		cs[i].r*=mvs;
	}

	glPolygonOffset(4.0f, 2.0f);   // (as the cascades)
	glEnable(GL_POLYGON_OFFSET_FILL);
	int drawn=0;
	for(int k=0;k<PLEVELS;k++){
		double a=psplit[k];
		double b=psplit[k+1]*1.15;             // overlap into the next level
		Point c=cv*(0.5*(a+b));
		Point ld=(l-c).normalize();
		Point f=ld*-1.0;                       // light view direction
		Point up=n;
		if(fabs(up.dot(ld))>0.95)
			up=cv;
		Point sx=f.cross(up).normalize();      // the light view's axes (View::lookat)
		Point sy=sx.cross(f).normalize();

		// receivers: the frustum between view depths a/sqrt(1+tr^2) (eye
		// distance a at the corners) and b
		double rx0=1e30,rx1=-1e30,ry0=1e30,ry1=-1e30,rd1=-1e30;
		double zs[2]={a/sqrt(1+tr*tr),b};
		for(int iz=0;iz<2;iz++)
			for(int i=0;i<4;i++){
				double z=zs[iz];
				Point p=cv*z+vr*(((i&1)?1:-1)*tr*z)+vu*(((i&2)?1:-1)*tr*z)-c;
				double x=sx.dot(p),y=sy.dot(p),d=f.dot(p);
				rx0=x<rx0?x:rx0; rx1=x>rx1?x:rx1;
				ry0=y<ry0?y:ry0; ry1=y>ry1?y:ry1;
				rd1=d>rd1?d:rd1;
			}
		// casters whose footprint meets that: union of their footprints in it
		double cx0=1e30,cx1=-1e30,cy0=1e30,cy1=-1e30,cd0=1e30,cd1=-1e30;
		int nc=0;
		for(size_t i=0;i<cs.size();i++){
			PlaceCaster &pc=cs[i];
			Point pa=pc.a-c,pb=pc.b-c;
			double xa=sx.dot(pa),xb=sx.dot(pb);
			double ya=sy.dot(pa),yb=sy.dot(pb);
			double x0=(xa<xb?xa:xb)-pc.r,x1=(xa>xb?xa:xb)+pc.r;
			double y0=(ya<yb?ya:yb)-pc.r,y1=(ya>yb?ya:yb)+pc.r;
			if(x1<rx0 || x0>rx1 || y1<ry0 || y0>ry1)
				continue;
			double da=f.dot(pa),db=f.dot(pb);
			double d0=(da<db?da:db)-pc.r,d1=(da>db?da:db)+pc.r;
			cx0=x0<cx0?x0:cx0; cx1=x1>cx1?x1:cx1;
			cy0=y0<cy0?y0:cy0; cy1=y1>cy1?y1:cy1;
			cd0=d0<cd0?d0:cd0; cd1=d1>cd1?d1:cd1;
			nc++;
		}
		double x0,x1,y0,y1,zn,zf;
		if(nc){
			x0=cx0>rx0?cx0:rx0; x1=cx1<rx1?cx1:rx1;
			y0=cy0>ry0?cy0:ry0; y1=cy1<ry1?cy1:ry1;
			double mx=2.0*(x1-x0)/S,my=2.0*(y1-y0)/S;   // 2 texels of room
			x0-=mx; x1+=mx; y0-=my; y1+=my;
			zn=cd0;
			zf=rd1>cd1?rd1:cd1;
			double md=0.01*(zf-zn)+FEET;
			zn-=md; zf+=md;
		}
		else{    // nothing to draw: an empty level (all lit)
			x0=rx0; x1=rx1; y0=ry0; y1=ry1;
			zn=-1; zf=rd1+1;
		}
		glViewport(0,k*S,S,S);
		glScissor(0,k*S,S,S);
		GLSLMgr::clrDepthBuffer();
		Point ct=c+f;
		TheScene->orthobox(x0,x1,y0,y1,zn,zf,c,ct,up);
		GLdouble proj[16];
		GLdouble vp[16]={0.5*S,0,0,0, 0,0.5*S,0,0, 0,0,0.5,0, 0.5*S,0.5*S+k*S,0.5,1};
		TheScene->getMatrix(GL_PROJECTION, proj);
		CMmmul(vp, proj, pmat[k], 4);
		if(!nc){                     // empty: every point off the map (shadows.frag skips it)
			for(int i=0;i<16;i++)
				pmat[k][i]=0;
			pmat[k][12]=-10;
			pmat[k][15]=1;
		}
		if(nc){
			shadow_vcnt=drawn++;     // plants rebuild their geometry (moved) only on the first view
			place_pass=true;
			TheScene->shadows_zvals();
			place_pass=false;
		}
	}
	shadow_vcnt=0;
	glDisable(GL_POLYGON_OFFSET_FILL);
	glDisable(GL_SCISSOR_TEST);
	psize=S;
	return true;
}

//-------------------------------------------------------------
// RasterMgr::vertex() render image vertex
// 			  called from MapNode::Rvertex
//-------------------------------------------------------------
void EffectsMgr::renderBgShadows(){
	if(!Render.draw_shaded()){
		RasterMgr::renderBgShadows();
		return;
	}
	//renderFgShadows();

}
void EffectsMgr::applyBgShadows(){
	if(!Render.draw_shaded()){
		RasterMgr::applyBgShadows();
		return;
	}
}
//-------------------------------------------------------------
// EffectsMgr::init_shadows() initialize shadow pass
//-------------------------------------------------------------
void EffectsMgr::init_shadows(){
	RasterMgr::init_shadows();
}

void EffectsMgr::applyShadows(){
	if(!Render.draw_shaded()){
		RasterMgr::applyShadows();
		return;
	}
}

//-------------------------------------------------------------
// EffectsMgr::renderFgShadows() generate shadow map
//-------------------------------------------------------------
void EffectsMgr::renderFgShadows(){
	if(!Render.draw_shaded()){
		glViewport(0,0,GLSLMgr::width,GLSLMgr::height);
		RasterMgr::renderFgShadows();
	}
	else
		render_shadows();
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

}

void EffectsMgr::setShadowProj(bool b){
	shadow_proj=b;
	initShadowTexture();
}
//-------------------------------------------------------------
// EffectsMgr::initShadowFBO() create an FBO to store a shadow map
//-------------------------------------------------------------
void EffectsMgr::initShadowTexture()
{
	if(shadowMapFBO>0)
		glDeleteFramebuffers(1, &shadowMapFBO);
	if(depthTextureId>0)
		glDeleteTextures(1,&depthTextureId);

	int shadowMapWidth = shadow_map_width * shadow_map_ratio;
	int shadowMapHeight = shadow_map_height * shadow_map_ratio;

	GLenum FBOstatus;
	glActiveTextureARB(GL_TEXTURE0+SMAPTEXID);
	glGenTextures(1, &depthTextureId);
	glBindTexture(GL_TEXTURE_RECTANGLE_ARB, depthTextureId);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameterf(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	if(shadow_proj){
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_R_TO_TEXTURE);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
		glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_DEPTH_TEXTURE_MODE, GL_INTENSITY);
	}
	glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_DEPTH_COMPONENT, shadowMapWidth, shadowMapHeight, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_BYTE, 0);

	// create a framebuffer object
	glGenFramebuffers(1, &shadowMapFBO);
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, shadowMapFBO);

	// Instruct openGL that we won't bind a color texture with the currently binded FBO
	glDrawBuffer(GL_NONE);
	glReadBuffer(GL_NONE);

	// attach the texture to FBO depth attachment point
	glFramebufferTexture2D(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT,GL_TEXTURE_RECTANGLE_ARB, depthTextureId, 0);

	// check FBO status
	FBOstatus = glCheckFramebufferStatus(GL_FRAMEBUFFER_EXT);
	if(FBOstatus != GL_FRAMEBUFFER_COMPLETE_EXT)
		printf("GL_FRAMEBUFFER_COMPLETE_EXT failed, CANNOT use FBO\n");

	// switch back to window-system-provided framebuffer
	glBindFramebuffer(GL_FRAMEBUFFER_EXT, 0);
	glActiveTextureARB(GL_TEXTURE0); // Switch active texture unit back to 0 again
}
//-------------------------------------------------------------
// EffectsMgr::setShadowMap() set
//-------------------------------------------------------------
void EffectsMgr::enableShadowMap(bool b)
{
	glActiveTextureARB(GL_TEXTURE0+SMAPTEXID);
	if(b)
		glBindTexture(GL_TEXTURE_2D,depthTextureId);
	else{
		glBindTexture(GL_TEXTURE_2D,0);
		glActiveTextureARB(GL_TEXTURE0);
	}
}
// Create 3D texture for per-pixel jittered offset lookup
void EffectsMgr::create_jitter_lookup(int size, int samples_u, int samples_v)
{
	if(jitterTextureId>0)
		glDeleteTextures(1,&jitterTextureId);
    glGenTextures(1, &jitterTextureId); // Generate a unique texture ID
    glActiveTexture(GL_TEXTURE0+JMAPTEXID); // Activate a different texture unit
    glBindTexture(GL_TEXTURE_3D, jitterTextureId); // Bind the texture

	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);

	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

	signed char * data = new signed char[size * size * samples_u * samples_v * 4 / 2];

	for (int i = 0; i<size; i++) {
		for (int j = 0; j<size; j++) {
			float rot_offset = ((float)rand() / RAND_MAX - 1) * 2 * 3.1415926f;
			for (int k = 0; k<samples_u*samples_v/2; k++) {

				int x, y;
				float v[4];

				x = k % (samples_u / 2);
				y = (samples_v - 1) - k / (samples_u / 2);

				// generate points on a regular samples_u x samples_v rectangular grid
				v[0] = (float)(x * 2 + 0.5f) / samples_u;
				v[1] = (float)(y + 0.5f) / samples_v;
				v[2] = (float)(x * 2 + 1 + 0.5f) / samples_u;
				v[3] = v[1];

				// jitter position
				v[0] += ((float)rand() * 2 / RAND_MAX - 1) * (0.5f / samples_u);
				v[1] += ((float)rand() * 2 / RAND_MAX - 1) * (0.5f / samples_v);
				v[2] += ((float)rand() * 2 / RAND_MAX - 1) * (0.5f / samples_u);
				v[3] += ((float)rand() * 2 / RAND_MAX - 1) * (0.5f / samples_v);

				// warp to disk
				float d[4];
				d[0] = sqrtf(v[1]) * COS(2 * 3.1415926f * v[0]);
				d[1] = sqrtf(v[1]) * SIN(2 * 3.1415926f * v[0]);
				d[2] = sqrtf(v[3]) * COS(2 * 3.1415926f * v[2]);
				d[3] = sqrtf(v[3]) * SIN(2 * 3.1415926f * v[2]);

				data[(k * size * size + j * size + i) * 4 + 0] = (signed char)(d[0] * 127);
				data[(k * size * size + j * size + i) * 4 + 1] = (signed char)(d[1] * 127);
				data[(k * size * size + j * size + i) * 4 + 2] = (signed char)(d[2] * 127);
				data[(k * size * size + j * size + i) * 4 + 3] = (signed char)(d[3] * 127);
			}
		}
	}

	glTexImage3D(GL_TEXTURE_3D, 0, GL_SIGNED_RGBA_NV, size, size, samples_u * samples_v / 2, 0, GL_RGBA, GL_BYTE, data);

	delete [] data;

}
