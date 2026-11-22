
#include "VtxGalaxyTabs.h"
#include "RenderOptions.h"
#include "VtxSceneDialog.h"
#include <wx/event.h>
#include <wx/colordlg.h>
#undef LABEL2
#define LABEL2   55
#define LABEL1   70
#define VALUE1   50
#define PLABEL   0
#define PVALUE   50
#define PSLIDER  70

#define LINE_HEIGHT 30
#define LINE_WIDTH TABS_WIDTH-TABS_BORDER
#define BOX_WIDTH TABS_WIDTH

#define BTNWIDTH 75
#define BTNSIZE wxSize(BTNWIDTH,30)
//########################### VtxGalaxyTabs Class ########################

// define all resource ids here
enum {
	// (from 2000: ids from 110 on are the main frame's menu ids; a
	// control with one of those got its update events, e.g. disabled
	// with Redo)
	OBJ_VIEWOBJ = 2000,
	OBJ_DELETE,
	//OBJ_SAVE,
	ID_NAME_TEXT,
	ID_TYPE_TEXT,
    ID_RADIUS_SLDR,
    ID_RADIUS_TEXT,
    ID_ORIGIN_X_SLDR,
    ID_ORIGIN_X_TEXT,
    ID_ORIGIN_Y_SLDR,
    ID_ORIGIN_Y_TEXT,
    ID_ORIGIN_Z_SLDR,
    ID_ORIGIN_Z_TEXT,
    ID_ROTATION_X_SLDR,
    ID_ROTATION_X_TEXT,
    ID_ROTATION_Y_SLDR,
    ID_ROTATION_Y_TEXT,
    ID_ROTATION_Z_SLDR,
    ID_ROTATION_Z_TEXT,
    ID_VIEW_THETA_SLDR,
    ID_VIEW_THETA_TEXT,
    ID_VIEW_PHI_SLDR,
    ID_VIEW_PHI_TEXT,
    ID_VIEW_RADIUS_SLDR,
    ID_VIEW_RADIUS_TEXT,
    ID_EYE_ANGLE_SLDR,
    ID_EYE_ANGLE_TEXT,
    ID_EYE_TILT_SLDR,
    ID_EYE_TILT_TEXT,
    ID_EYE_SKEW_SLDR,
    ID_EYE_SKEW_TEXT,
    ID_CENTER_RADIUS_SLDR,
    ID_CENTER_RADIUS_TEXT,
    ID_OUTER_RADIUS_SLDR,
    ID_OUTER_RADIUS_TEXT,
    ID_TWIST_RADIUS_SLDR,
    ID_TWIST_RADIUS_TEXT,
    ID_TWIST_ANGLE_SLDR,
    ID_TWIST_ANGLE_TEXT,
    ID_SHAPE_INT_SLDR,
    ID_SHAPE_INT_TEXT,
    ID_SHAPE_EXT_SLDR,
    ID_SHAPE_EXT_TEXT,
    ID_COMPRESSION_SLDR,
    ID_COMPRESSION_TEXT,
    ID_CTR_BIAS_SLDR,
    ID_CTR_BIAS_TEXT,
    ID_OVERHEAD,
    ID_OBLIQUE,
    ID_CORE,
    ID_RIM,
    ID_EDGEON,
    ID_SPIRAL,
    ID_BARRED,
    ID_GLOBULAR,
    ID_ELYPTICAL,
    ID_IRREGULAR,
    ID_LENTICULAR,
    ID_FLOCCULENT,
    ID_PECULIAR,
    ID_VOLUME,
    ID_DENSITY_SLDR,
    ID_DENSITY_TEXT,
    ID_GRADIENT_SLDR,
    ID_GRADIENT_TEXT,
    ID_DIFFUSION_SLDR,
    ID_DIFFUSION_TEXT,
    ID_SCATTER_SLDR,
    ID_SCATTER_TEXT,
    ID_AMPLITUDE_SLDR,
    ID_AMPLITUDE_TEXT,
    ID_VERTICAL_SLDR,
    ID_VERTICAL_TEXT,
    ID_SATURATION_SLDR,
    ID_SATURATION_TEXT,
    ID_CUTOFF_SLDR,
    ID_CUTOFF_TEXT,
    ID_ARM_WIDTH_SLDR,
    ID_ARM_WIDTH_TEXT,
    ID_ARM_WAVES_SLDR,
    ID_ARM_WAVES_TEXT,
    ID_ARM_AMPL_SLDR,
    ID_ARM_AMPL_TEXT,
    ID_ARMS_EXPR,
    ID_ARM_WARP_SLDR,
    ID_ARM_WARP_TEXT,
    ID_ARM_LIFT_SLDR,
    ID_ARM_LIFT_TEXT,
    ID_ARM_STRETCH_SLDR,
    ID_ARM_STRETCH_TEXT,
    ID_GAP_STRETCH_SLDR,
    ID_GAP_DENSITY_SLDR,
    ID_GAP_STRETCH_TEXT,
    ID_GAP_DENSITY_TEXT,
    ID_YOUNG_INNER_SLDR,
    ID_YOUNG_INNER_TEXT,
    ID_DUST_LIT_SLDR,
    ID_DUST_LIT_TEXT,
    ID_DUST_SPREAD_SLDR,
    ID_DUST_SPREAD_TEXT,
    ID_DEFAULT,
    ID_NOISE_EXPR,
    ID_NEAR_SIZE_SLDR,
    ID_NEAR_SIZE_TEXT,
    ID_NEAR_MAX_SLDR,
    ID_NEAR_MAX_TEXT,
    ID_FAR_SIZE_SLDR,
    ID_FAR_SIZE_TEXT,
    ID_FAR_DENSITY_SLDR,
    ID_FAR_DENSITY_TEXT,
    ID_FAR_RANDOM_SLDR,
    ID_FAR_RANDOM_TEXT,
    ID_NEAR_RANDOM_SLDR,
    ID_NEAR_RANDOM_TEXT,
    ID_NOVA_SIZE_SLDR,
    ID_NOVA_SIZE_TEXT,
    ID_NOVA_DENSITY_SLDR,
    ID_NOVA_DENSITY_TEXT,
    ID_CCORE_SLDR,
    ID_CCORE_TEXT,
    ID_CCORE_COLOR,
    ID_CDISK_SLDR,
    ID_CDISK_TEXT,
    ID_CDISK_COLOR,
    ID_CARMS_SLDR,
    ID_CARMS_TEXT,
    ID_CARMS_COLOR,
    ID_CNURSERY_SLDR,
    ID_CNURSERY_TEXT,
    ID_CNURSERY_COLOR,
    ID_CDUST_SLDR,
    ID_CDUST_TEXT,
    ID_CDUST_COLOR,
    ID_CCLUSTER_SLDR,
    ID_CCLUSTER_TEXT,
    ID_CCLUSTER_COLOR,
    ID_COLOR_EXPR,
    ID_DUST_EXPR,
    ID_MILKYWAY_EXPR,
    ID_MW_AMPL_SLDR,
    ID_MW_AMPL_TEXT,
    ID_HII_AMPL_SLDR,
    ID_HII_AMPL_TEXT,
    ID_NURSERY_EXPR,
    ID_COLORS,
    ID_SKY_EXPOSURE_SLDR,
    ID_SKY_EXPOSURE_TEXT,
    ID_SKY_STARS_SLDR,
    ID_SKY_STARS_TEXT,
    ID_SKY_BAND_SLDR,
    ID_SKY_BAND_TEXT,
};


IMPLEMENT_CLASS(VtxGalaxyTabs, wxNotebook )

BEGIN_EVENT_TABLE(VtxGalaxyTabs, wxNotebook)

EVT_TEXT_ENTER(ID_NAME_TEXT,VtxGalaxyTabs::OnNameText)

EVT_TEXT_ENTER(ID_NOISE_EXPR,VtxGalaxyTabs::OnChangedDensityExpr)
EVT_TEXT_ENTER(ID_COLOR_EXPR,VtxGalaxyTabs::OnChangedColorExpr)
EVT_TEXT_ENTER(ID_DUST_EXPR,VtxGalaxyTabs::OnChangedSkyExpr)
EVT_TEXT_ENTER(ID_MILKYWAY_EXPR,VtxGalaxyTabs::OnChangedSkyExpr)
EVT_TEXT_ENTER(ID_NURSERY_EXPR,VtxGalaxyTabs::OnChangedSkyExpr)
EVT_TEXT_ENTER(ID_ARMS_EXPR,VtxGalaxyTabs::OnChangedSkyExpr)


SET_SLIDER_EVENTS(NEAR_SIZE,VtxGalaxyTabs,NearSize)
SET_SLIDER_EVENTS(NEAR_MAX,VtxGalaxyTabs,NearMax)
SET_SLIDER_EVENTS(FAR_SIZE,VtxGalaxyTabs,FarSize)
SET_SLIDER_EVENTS(NEAR_RANDOM,VtxGalaxyTabs,NearRandom)
SET_COLOR_EVENTS(CCORE,VtxGalaxyTabs,CCore)
SET_COLOR_EVENTS(CDISK,VtxGalaxyTabs,CDisk)
SET_COLOR_EVENTS(CARMS,VtxGalaxyTabs,CArms)
SET_COLOR_EVENTS(CNURSERY,VtxGalaxyTabs,CNursery)
SET_COLOR_EVENTS(CDUST,VtxGalaxyTabs,CDust)
SET_COLOR_EVENTS(CCLUSTER,VtxGalaxyTabs,CCluster)
SET_SLIDER_EVENTS(NOVA_SIZE,VtxGalaxyTabs,NovaSize)
SET_SLIDER_EVENTS(NOVA_DENSITY,VtxGalaxyTabs,NovaDensity)
SET_SLIDER_EVENTS(FAR_DENSITY,VtxGalaxyTabs,FarDensity)
SET_SLIDER_EVENTS(FAR_RANDOM,VtxGalaxyTabs,FarRandom)
SET_SLIDER_EVENTS(SKY_EXPOSURE,VtxGalaxyTabs,SkyExposure)
SET_SLIDER_EVENTS(SKY_STARS,VtxGalaxyTabs,SkyStars)
SET_SLIDER_EVENTS(SKY_BAND,VtxGalaxyTabs,SkyBand)
SET_SLIDER_EVENTS(MW_AMPL,VtxGalaxyTabs,MilkyWayAmpl)
SET_SLIDER_EVENTS(HII_AMPL,VtxGalaxyTabs,NurseryAmpl)


SET_SLIDER_EVENTS(DENSITY,VtxGalaxyTabs,Density)
SET_SLIDER_EVENTS(GRADIENT,VtxGalaxyTabs,Gradient)
SET_SLIDER_EVENTS(ARM_WIDTH,VtxGalaxyTabs,ArmWidth)
SET_SLIDER_EVENTS(ARM_WAVES,VtxGalaxyTabs,ArmWaves)
SET_SLIDER_EVENTS(ARM_AMPL,VtxGalaxyTabs,ArmAmpl)
SET_SLIDER_EVENTS(ARM_WARP,VtxGalaxyTabs,ArmWarp)
SET_SLIDER_EVENTS(ARM_LIFT,VtxGalaxyTabs,ArmLift)
SET_SLIDER_EVENTS(ARM_STRETCH,VtxGalaxyTabs,ArmStretch)
SET_SLIDER_EVENTS(GAP_STRETCH,VtxGalaxyTabs,GapStretch)
SET_SLIDER_EVENTS(GAP_DENSITY,VtxGalaxyTabs,GapDensity)
SET_SLIDER_EVENTS(YOUNG_INNER,VtxGalaxyTabs,YoungInner)
SET_SLIDER_EVENTS(DUST_LIT,VtxGalaxyTabs,DustLit)
SET_SLIDER_EVENTS(DUST_SPREAD,VtxGalaxyTabs,DustSpread)

SET_SLIDER_EVENTS(CENTER_RADIUS,VtxGalaxyTabs,CenterRadius)
SET_SLIDER_EVENTS(OUTER_RADIUS,VtxGalaxyTabs,OuterRadius)
SET_SLIDER_EVENTS(TWIST_RADIUS,VtxGalaxyTabs,TwistRadius)
SET_SLIDER_EVENTS(TWIST_ANGLE,VtxGalaxyTabs,TwistAngle)
SET_SLIDER_EVENTS(COMPRESSION,VtxGalaxyTabs,Compression)
SET_SLIDER_EVENTS(CTR_BIAS,VtxGalaxyTabs,CtrBias)

EVT_BUTTON(ID_SPIRAL,VtxGalaxyTabs::OnSpiral)
EVT_BUTTON(ID_BARRED,VtxGalaxyTabs::OnBarred)
EVT_BUTTON(ID_GLOBULAR,VtxGalaxyTabs::OnGlobular)
EVT_BUTTON(ID_ELYPTICAL,VtxGalaxyTabs::OnElyptical)
EVT_BUTTON(ID_IRREGULAR,VtxGalaxyTabs::OnIrregular)
EVT_BUTTON(ID_LENTICULAR,VtxGalaxyTabs::OnLenticular)
EVT_BUTTON(ID_FLOCCULENT,VtxGalaxyTabs::OnFlocculent)
EVT_BUTTON(ID_PECULIAR,VtxGalaxyTabs::OnPeculiar)

EVT_BUTTON(ID_OVERHEAD,VtxGalaxyTabs::OnOverheadView)
EVT_BUTTON(ID_OBLIQUE,VtxGalaxyTabs::OnObliqueView)
EVT_BUTTON(ID_CORE,VtxGalaxyTabs::OnCoreView)
EVT_BUTTON(ID_RIM,VtxGalaxyTabs::OnRimView)
EVT_BUTTON(ID_EDGEON,VtxGalaxyTabs::OnEdgeView)

SET_SLIDER_EVENTS(VIEW_THETA,VtxGalaxyTabs,ViewTheta)
SET_SLIDER_EVENTS(VIEW_PHI,VtxGalaxyTabs,ViewPhi)
SET_SLIDER_EVENTS(VIEW_RADIUS,VtxGalaxyTabs,ViewRadius)
SET_SLIDER_EVENTS(EYE_ANGLE,VtxGalaxyTabs,EyeAngle)
SET_SLIDER_EVENTS(EYE_TILT,VtxGalaxyTabs,EyeTilt)
SET_SLIDER_EVENTS(EYE_SKEW,VtxGalaxyTabs,EyeSkew)

SET_SLIDER_EVENTS(RADIUS,VtxGalaxyTabs,Size)

SET_SLIDER_EVENTS(ORIGIN_X,VtxGalaxyTabs,OriginX)
SET_SLIDER_EVENTS(ORIGIN_Y,VtxGalaxyTabs,OriginY)
SET_SLIDER_EVENTS(ORIGIN_Z,VtxGalaxyTabs,OriginZ)

SET_SLIDER_EVENTS(ROTATION_X,VtxGalaxyTabs,RotationX)
SET_SLIDER_EVENTS(ROTATION_Y,VtxGalaxyTabs,RotationY)
SET_SLIDER_EVENTS(ROTATION_Z,VtxGalaxyTabs,RotationZ)

EVT_MENU(TABS_ENABLE,VtxGalaxyTabs::OnEnable)
EVT_UPDATE_UI(TABS_ENABLE,VtxGalaxyTabs::OnUpdateEnable)

EVT_MENU(OBJ_VIEWOBJ,VtxGalaxyTabs::OnViewObj)
EVT_UPDATE_UI(OBJ_VIEWOBJ,VtxGalaxyTabs::OnUpdateViewObj)

EVT_MENU(OBJ_DELETE,VtxGalaxyTabs::OnDelete)

EVT_MENU_RANGE(TABS_ADD,TABS_ADD+TABS_MAX_IDS,VtxGalaxyTabs::OnAddItem)
EVT_COMMAND_RANGE(ID_COLORS, ID_COLORS+NUM_COLORS,wxEVT_COMMAND_BUTTON_CLICKED,VtxGalaxyTabs::OnColorButton)

SET_FILE_EVENTS(VtxGalaxyTabs)

END_EVENT_TABLE()

VtxGalaxyTabs::VtxGalaxyTabs(wxWindow* parent,
		wxWindowID id,
		const wxPoint& pos,
		const wxSize& size ,
		long style,
		const wxString& name)
		: VtxTabsMgr(parent, id, pos, size,  style,name)
{
	Create(parent, id, pos,size, style, name);
}

bool VtxGalaxyTabs::Create(wxWindow* parent,
	wxWindowID id,
	const wxPoint& pos,
	const wxSize& size ,
	long style,
	const wxString& name)
{
    if (!VtxTabsMgr::Create(parent, id, pos, size,  style,name))
        return false;

	wxNotebookPage *page=new wxPanel(this,wxID_ANY);
    AddPropertiesTab(page);
    AddPage(page,wxT("Object"),true);

    page=new wxPanel(this,wxID_ANY);
    AddViewTab(page);
    AddPage(page,wxT("View"),false);

    page=new wxPanel(this,wxID_ANY);
    AddShapeTab(page);
    AddPage(page,wxT("Shape"),false);

    page=new wxPanel(this,wxID_ANY);
    AddDensityTab(page);
    AddPage(page,wxT("Density"),false);

    page=new wxPanel(this,wxID_ANY);
    AddStarsTab(page);
    AddPage(page,wxT("Stars"),false);

    page=new wxPanel(this,wxID_ANY);
    AddSkyTab(page);
    AddPage(page,wxT("Structure"),false);

    page=new wxPanel(this,wxID_ANY);
    AddLightingTab(page);
    AddPage(page,wxT("Lighting"),false);

    return true;
}

int VtxGalaxyTabs::showMenu(bool expanded){
	menu_action=TABS_NONE;
	wxMenu menu;
	menu.AppendCheckItem(OBJ_VIEWOBJ,wxT("Set View"));
	menu.AppendCheckItem(TABS_ENABLE,wxT("Show"));

	menu.AppendSeparator();
	menu.Append(OBJ_DELETE,wxT("Delete"));

	wxMenu *addmenu=getAddMenu(object());

	if(addmenu){
		menu.AppendSeparator();
		menu.AppendSubMenu(addmenu,"Add");
	}
	sceneDialog->AddFileMenu(menu,object_node->node);

	PopupMenu(&menu);
	return menu_action;
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddStarsTab() Add stars controls tab
//-------------------------------------------------------------
void VtxGalaxyTabs::AddStarsTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

	wxBoxSizer* star_size = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Star Size"));

	NearSizeSlider=new SliderCtrl(panel,ID_NEAR_SIZE_SLDR,"Near",LABEL2, VALUE2,SLIDER2);
	NearSizeSlider->setRange(0,5);
	NearSizeSlider->slider->SetToolTip("Near star size\nSize of the bright point stars (outside view and night sky)");

	star_size->Add(NearSizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	FarSizeSlider=new SliderCtrl(panel,ID_FAR_SIZE_SLDR,"Far",LABEL2, VALUE2,SLIDER2);
	FarSizeSlider->setRange(0,5);
	FarSizeSlider->slider->SetToolTip("Far star size\nSize of the dim point stars (outside view and night sky); 0: none outside");

	star_size->Add(FarSizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	star_size->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(star_size, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* nova_stars = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Star Nurseries"));

	NovaSizeSlider=new SliderCtrl(panel,ID_NOVA_SIZE_SLDR,"Density",LABEL2, VALUE2,SLIDER2);
	NovaSizeSlider->setRange(0,5);
	NovaSizeSlider->slider->SetToolTip("Density of the star forming regions along the arms\n(red nebulae and white clusters of young stars; 0: none)");

	nova_stars->Add(NovaSizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	NovaDensitySlider=new SliderCtrl(panel,ID_NOVA_DENSITY_SLDR,"Nebula %",LABEL2, VALUE2,SLIDER2);
	NovaDensitySlider->setRange(0,1,0,100);
	NovaDensitySlider->slider->SetToolTip("Nebula %: how much of the star forming regions is red nebula\nrather than white star clusters (0: all white, 100: all red)");

	nova_stars->Add(NovaDensitySlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	nova_stars->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(nova_stars, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* stars = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Stars"));

	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);

	NearMaxSlider=new SliderCtrl(panel,ID_NEAR_MAX_SLDR,"Near",LABEL2, VALUE2,SLIDER2);
	NearMaxSlider->setRange(10,3000);
	NearMaxSlider->slider->SetToolTip("Near distance (ly): night sky\nThe visible stars are within about this distance of the eye\n(90% of them at Exposure 0; Exposure reaches farther).\nDensity sets their number for 1000 ly; smaller: fewer stars,\nonly the closer ones; larger: more, farther out along the Milky Way");
	hline->Add(NearMaxSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	// random variation of the sizes (a spread around the Star Size Near/Far)
	NearRandomSlider=new SliderCtrl(panel,ID_NEAR_RANDOM_SLDR,"Vary",LABEL2, VALUE2,SLIDER2);
	NearRandomSlider->setRange(0,4);
	NearRandomSlider->slider->SetToolTip("Random variation of the point star sizes around\nStar Size Near and Far (0: all the same size)");
	hline->Add(NearRandomSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);


	stars->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);

	FarDensitySlider=new SliderCtrl(panel,ID_FAR_DENSITY_SLDR,"Far",LABEL2, VALUE2,SLIDER2);
	FarDensitySlider->setRange(1,5);
	FarDensitySlider->slider->SetToolTip("Far density\nNumber of dim point stars\n(night sky: unresolved star cloud points along the Milky Way)");
	hline->Add(FarDensitySlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	SkyStarsSlider=new SliderCtrl(panel,ID_SKY_STARS_SLDR,"Density",LABEL2, VALUE2,SLIDER2);
	SkyStarsSlider->setRange(0,50);
	SkyStarsSlider->slider->SetToolTip("Star density\nNight sky: visible stars over the whole sky, x1000 at Exposure 0\n(6: ~6000, the naked eye from Earth; 20: a dark sky photo;\nmore toward the core, fewer outside);\neach magnitude of Exposure ~3x more, farther out in the Milky Way\nOutside view: bright stars of the galaxy (up to 20)");
	hline->Add(SkyStarsSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);


	stars->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	stars->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(stars, 0, wxALIGN_LEFT|wxALL,0);

}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddLightingTab() exposure, component colors and dust lighting
//-------------------------------------------------------------
void VtxGalaxyTabs::AddLightingTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

	// exposure (outside view and night sky)
	wxBoxSizer* camera = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Exposure (magnitudes beyond naked eye)"));
	wxBoxSizer *hline=camera;
	SkyExposureSlider=new SliderCtrl(panel,ID_SKY_EXPOSURE_SLDR,"Exposure",LABEL2, VALUE2,SLIDER2);
	SkyExposureSlider->setRange(0,10);
	SkyExposureSlider->slider->SetToolTip("Camera exposure in magnitudes beyond the naked eye limit (0)\nNight sky: longer exposures show fainter stars and brighten the Milky Way\nOutside view: brightens the whole galaxy");
	hline->Add(SkyExposureSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	SkyBandSlider=new SliderCtrl(panel,ID_SKY_BAND_SLDR,"Bright",LABEL2S, VALUE2,SLIDER2);
	SkyBandSlider->setRange(0,4);
	SkyBandSlider->slider->SetToolTip("Brightness of the light from unresolved stars\nNight sky: the Milky Way band\nOutside view: the blue haze in and between the arms");
	hline->Add(SkyBandSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	camera->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(camera, 0, wxALIGN_LEFT|wxALL,0);

	// colors of the model components (outside view), each with its own
	// brightness (the slider)
	wxBoxSizer* color = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Color (brightness, color)"));
	// (Star Nurseries: Clusters are the white star clusters, Nebula the
	// glowing clouds; Stars tab Nebula % sets how much of each)
	const char *cnames[6]={"Core","Disk","Arms","Clusters","Nebula","Dust"};
	const char *ctips[6]={
		"Core: bulge and bar (old yellow stars); slider: brightness",
		"Disk: old stars of the disk; slider: brightness",
		"Arms: young blue stars (haze in and between the arms); slider: brightness",
		"Clusters: knots of young stars along the arms and in the nebula cores; slider: brightness",
		"Nebula: glowing clouds of the star nurseries (Nebula % > 0); slider: brightness",
		"Dust: glow of the dust lanes and filaments, as in infrared images\n(0: none, the dust only darkens); slider: brightness"};
	ColorSlider **csl[6]={&CCoreSlider,&CDiskSlider,&CArmsSlider,&CClusterSlider,&CNurserySlider,&CDustSlider};
	int cids[6]={ID_CCORE_SLDR,ID_CDISK_SLDR,ID_CARMS_SLDR,ID_CCLUSTER_SLDR,ID_CNURSERY_SLDR,ID_CDUST_SLDR};
	for(int i=0;i<6;i++){
		if(i%2==0)
			hline = new wxBoxSizer(wxHORIZONTAL);
		ColorSlider *cs=new ColorSlider(panel,cids[i],cnames[i],LABEL2,VALUE2,SLIDER2-30,30);
		cs->setRange(0,1);
		*csl[i]=cs;
		hline->Add(cs->getSizer(),0,wxALIGN_LEFT|wxALL,0);
		if(i%2==1){
			hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
			color->Add(hline, 0, wxALIGN_LEFT|wxALL,0);
		}
	}
	(void)ctips;
	boxSizer->Add(color, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* dustbox = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Dust"));
	wxBoxSizer* dust2 = new wxBoxSizer(wxHORIZONTAL);
	DustLitSlider=new SliderCtrl(panel,ID_DUST_LIT_SLDR,"Lit",LABEL2,VALUE2,SLIDER2);
	DustLitSlider->setRange(0.0,4);
	DustLitSlider->setValue(0.0);
	DustLitSlider->slider->SetToolTip("Dust lit by the core: brighter (reddened) near it and on the\n"
		"side of the clouds facing it (0: none, the dust only darkens)");
	dust2->Add(DustLitSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	DustSpreadSlider=new SliderCtrl(panel,ID_DUST_SPREAD_SLDR,"Spread",LABEL2S,VALUE2,SLIDER2);
	DustSpreadSlider->setRange(0.0,1.0);
	DustSpreadSlider->setValue(0.0);
	DustSpreadSlider->slider->SetToolTip("Tendrils of the dust noise (Structure tab Dust) reaching out of\n"
		"the lanes into the gaps: the noise added to the lanes, not only inside them\n"
		"(a NABS noise: its ridges become the filaments); 0: none");
	dust2->Add(DustSpreadSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	dust2->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	dustbox->Add(dust2,0,wxALIGN_LEFT|wxALL,0);
	boxSizer->Add(dustbox, 0, wxALIGN_LEFT|wxALL,0);
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddSkyTab() night sky controls
// - used for views from inside the star disk (e.g. a system in a
//   spiral arm); the Stars tab controls the view from outside
//-------------------------------------------------------------
void VtxGalaxyTabs::AddSkyTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

	// one line per block: amplitude slider and noise expression (as the
	// nebula Structure tab)
#ifndef EXPR_W
#define EXPR_W (LINE_WIDTH-LABEL2-VALUE2-SLIDER2-70)
#endif
	// arm shape: irregular arms (outside view and night sky)
	wxBoxSizer* arms = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Arm shape"));
	ArmAmplSlider=new SliderCtrl(panel,ID_ARM_AMPL_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	ArmAmplSlider->setRange(0,2);
	ArmAmplSlider->slider->SetToolTip("Irregular arms: how much the noise bends them, and how\n"
		"lopsided the disk is (0: perfect spirals)");
	arms->Add(ArmAmplSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	ArmsExpr=new ExprTextCtrl(panel,ID_ARMS_EXPR,"Noise",40,EXPR_W);
	ArmsExpr->text->SetToolTip("Bends and kinks of the spiral arms (press Enter): a noise() around 0\n"
		"shifts the arms along the disk (coordinates of the galaxy radius: 1;\n"
		"start 0: a few large bends, more orders: smaller kinks)");
	arms->Add(ArmsExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	arms->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(arms, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* band = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Milky Way clouds"));
	MilkyWayAmplSlider=new SliderCtrl(panel,ID_MW_AMPL_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	MilkyWayAmplSlider->setRange(0,3);
	MilkyWayAmplSlider->slider->SetToolTip("Milky way clouds: how clumpy the light of the unresolved stars is\n"
		"light = star density x (1 + Ampl x noise); 0: smooth");
	band->Add(MilkyWayAmplSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	MilkyWayExpr=new ExprTextCtrl(panel,ID_MILKYWAY_EXPR,"Noise",40,EXPR_W);
	MilkyWayExpr->text->SetToolTip("Clumpy star clouds in the light of the unresolved stars (press Enter)\n"
		"light = galaxy star density x (1 + Ampl x this): a noise() around 0\n"
		"(an expression with DENSITY: the light itself, as in old scenes)\n"
		"night sky: in the Milky Way band\n"
		"outside view: perturbs the haze in and between the arms\n"
		"(coordinates as the dust: units of 1000 ly; lower start = larger clouds)");
	band->Add(MilkyWayExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	band->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(band, 0, wxALIGN_LEFT|wxALL,0);

	// star nurseries: their shape and size (where and how many: Stars tab
	// Star Nurseries)
	wxBoxSizer* hii = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Star nurseries"));
	NurseryAmplSlider=new SliderCtrl(panel,ID_HII_AMPL_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	NurseryAmplSlider->setRange(0,3);
	NurseryAmplSlider->slider->SetToolTip("Star nurseries: contrast of the noise (more and brighter clouds;\n"
		"0: none). Where they are and how many: Stars tab Star Nurseries");
	hii->Add(NurseryAmplSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	NurseryExpr=new ExprTextCtrl(panel,ID_NURSERY_EXPR,"Noise",40,EXPR_W);
	NurseryExpr->text->SetToolTip("Shape and size of the star nurseries (press Enter): the glowing\n"
		"clouds and star clusters along the arms (units of 1000 ly, flattened\n"
		"toward the disk). The upper part of its range becomes the clouds;\n"
		"only the shape matters: the value range is normalized, so the\n"
		"amplitude and offset in it have no effect (use Ampl).\n"
		"Lower start = larger clouds; more orders = ragged edges.");
	hii->Add(NurseryExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hii->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(hii, 0, wxALIGN_LEFT|wxALL,0);

	// dust: strength (Ampl) and shape
	wxBoxSizer* dust = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Dust"));
	FarRandomSlider=new SliderCtrl(panel,ID_FAR_RANDOM_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	FarRandomSlider->setRange(0.0,4);
	FarRandomSlider->slider->SetToolTip("Dust strength (dark lanes, reddening, star dimming)");
	dust->Add(FarRandomSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	DustExpr=new ExprTextCtrl(panel,ID_DUST_EXPR,"Noise",40,EXPR_W);
	DustExpr->text->SetToolTip("Dust cloud shape near the disk mid plane (units of 1000 ly; press Enter)\n"
		"Its normal range (without the noise amplitude and offset) is\n"
		"normalized: the upper half becomes dust clouds.\n"
		"The noise amplitude and offset (6th, 9th arguments) push it past\n"
		"that range: more dust, and a web of dust filaments between the arms\n"
		"(ridged noise, NABS, gives the finest web), e.g.\n"
		"noise(GRADIENT|NABS,2,6,0.5,0.5,2,1,4,0,0.5)\n"
		"Lower start = larger clouds (start 2, L 2: ~250 ly)");
	dust->Add(DustExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	dust->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(dust, 0, wxALIGN_LEFT|wxALL,0);


	boxSizer->Add(new wxStaticText(panel,wxID_ANY,
		wxT("Used inside the galaxy. The Stars tab also sets star sizes,\n"
		    "glowing stars (nova), the local star field (near), star clouds\n"
		    "along the Milky Way (far), star density and star color.")),
		0,wxALIGN_LEFT|wxALL,5);
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddDensityTab() Add density controls tab
//-------------------------------------------------------------
void VtxGalaxyTabs::AddDensityTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(boxSizer, 0, wxALIGN_LEFT|wxALL, 5);

	wxBoxSizer* gradient = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Gradient"));

	//wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);

	DensitySlider=new SliderCtrl(panel,ID_DENSITY_SLDR,"Vertical",LABEL1, VALUE2,SLIDER2);
	DensitySlider->setRange(0,2,0,1);
	DensitySlider->setValue(0.1);

	gradient->Add(DensitySlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	GradientSlider=new SliderCtrl(panel,ID_GRADIENT_SLDR,"Radial",LABEL2, VALUE2,SLIDER2);
	GradientSlider->setRange(0,2,0,1);
	GradientSlider->setValue(1);
	gradient->Add(GradientSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	//gradient->SetMinSize(wxSize(BOX_WIDTH,LINE_HEIGHT));
	boxSizer->Add(gradient, 0, wxALIGN_LEFT|wxALL,0);


	//hline = new wxBoxSizer(wxHORIZONTAL);




	//density->Add(hline, 0, wxALIGN_LEFT|wxALL,0);


	// spiral arms (outside view; Width and Distort are also the noise
	// cutoff and amplitude of the night sky star density)
	wxBoxSizer* random = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Arms"));

	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);

	ArmWidthSlider=new SliderCtrl(panel,ID_ARM_WIDTH_SLDR,"Width",LABEL1, VALUE2,SLIDER2);
	ArmWidthSlider->setRange(0.1,1);
	ArmWidthSlider->setValue(0.33);
	ArmWidthSlider->slider->SetToolTip("Arm width (0.1: thin, 1: the arms fill the disk)");
	hline->Add(ArmWidthSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	ArmWarpSlider=new SliderCtrl(panel,ID_ARM_WARP_SLDR,"Warp",LABEL2S, VALUE2,SLIDER2);
	ArmWarpSlider->setRange(-1,1);
	ArmWarpSlider->setValue(0.0);
	ArmWarpSlider->slider->SetToolTip("Warped disk: the outer disk bends up on one side and down\n"
		"on the other (an integral sign seen edge on; 0: flat, - the other way)");
	hline->Add(ArmWarpSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	random->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);
	ArmLiftSlider=new SliderCtrl(panel,ID_ARM_LIFT_SLDR,"Lift",LABEL1, VALUE2,SLIDER2);
	ArmLiftSlider->setRange(0,1);
	ArmLiftSlider->setValue(0.0);
	ArmLiftSlider->slider->SetToolTip("Outer arms out of the plane: they rise above or sink below it,\n"
		"undulating along their length (0: all in one plane)");
	hline->Add(ArmLiftSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	ArmWavesSlider=new SliderCtrl(panel,ID_ARM_WAVES_SLDR,"Waves",LABEL2S, VALUE2,SLIDER2);
	ArmWavesSlider->setRange(0,6);
	ArmWavesSlider->setValue(1.0);
	ArmWavesSlider->slider->SetToolTip("Lift: how often the arms go up and down along their length\n"
		"(0: each arm at one height; more: shorter waves)");
	hline->Add(ArmWavesSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	random->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);
	ArmStretchSlider=new SliderCtrl(panel,ID_ARM_STRETCH_SLDR,"Stretch",LABEL1, VALUE2,SLIDER2);
	ArmStretchSlider->setRange(0,1);
	ArmStretchSlider->setValue(0.1);
	ArmStretchSlider->slider->SetToolTip("Noise (dust, Milky Way clouds) stretched along the arms, in the arms\n"
		"(0: round features, 1: very long streaks following the arms; 0.1: default)");
	hline->Add(ArmStretchSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	GapStretchSlider=new SliderCtrl(panel,ID_GAP_STRETCH_SLDR,"Gaps",LABEL2S, VALUE2,SLIDER2);
	GapStretchSlider->setRange(0,1);
	GapStretchSlider->setValue(0.1);
	GapStretchSlider->slider->SetToolTip("Noise stretched along the arms, between the arms\n"
		"(the dust web, the haze; 0.1: default)");
	hline->Add(GapStretchSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	random->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);
	GapDensitySlider=new SliderCtrl(panel,ID_GAP_DENSITY_SLDR,"Between",LABEL1, VALUE2,SLIDER2);
	GapDensitySlider->setRange(0,2);
	GapDensitySlider->setValue(1.0);
	GapDensitySlider->slider->SetToolTip("Star light between the arms\n"
		"(0: dark gaps, only the arms; 1: default; 2: a brighter, more even disk)");
	hline->Add(GapDensitySlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	YoungInnerSlider=new SliderCtrl(panel,ID_YOUNG_INNER_SLDR,"Young",LABEL2S, VALUE2,SLIDER2);
	YoungInnerSlider->setRange(0,0.8);
	YoungInnerSlider->setValue(0.0);
	YoungInnerSlider->slider->SetToolTip("Young stars (arms, clusters, nurseries, bright stars) only outside\n"
		"this radius (fraction of the galaxy radius): a smooth older disk inside (0: no limit)");
	hline->Add(YoungInnerSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	random->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	boxSizer->Add(random,0,wxALIGN_LEFT|wxALL,0);
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddShapeTab() Add shape controls tab
//-------------------------------------------------------------
void VtxGalaxyTabs::AddShapeTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

	// presets: the galaxy type and its shape settings
	wxBoxSizer* dflt_shapes = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Default Shape"));
	struct { int id; const char *label; const char *tip; } btns[8]={
		{ID_SPIRAL,"Spiral","Spiral: round bulge, two grand design arms"},
		{ID_BARRED,"Barred","Barred spiral: central bar, arms start at its ends (Milky Way)"},
		{ID_FLOCCULENT,"Flocculent","Flocculent spiral: many short, patchy arm segments"},
		{ID_PECULIAR,"Peculiar","Peculiar: tidally distorted spiral with a starburst core"},
		{ID_LENTICULAR,"Lenticular","Lenticular: disk and bulge without arms, faint dust ring"},
		{ID_ELYPTICAL,"Elyptical","Elliptical: smooth ellipsoid (Compression sets the flattening)"},
		{ID_GLOBULAR,"Globular","Globular cluster: dense spherical swarm of old stars"},
		{ID_IRREGULAR,"Irregular","Irregular: lumpy, asymmetric, many star forming regions"}};
	for(int row=0;row<2;row++){
		wxBoxSizer *bl=new wxBoxSizer(wxHORIZONTAL);
		for(int i=0;i<4;i++){
			wxButton *b=new wxButton(panel,btns[row*4+i].id,btns[row*4+i].label,wxDefaultPosition,BTNSIZE);
			b->SetToolTip(btns[row*4+i].tip);
			bl->Add(b,0,wxALIGN_LEFT|wxALL,0);
		}
		dflt_shapes->Add(bl,0,wxALIGN_LEFT|wxALL,0);
	}
	wxBoxSizer *tl=new wxBoxSizer(wxHORIZONTAL);
	TypeLabel=new wxStaticText(panel,wxID_ANY,"Outside view: Barred Spiral",wxDefaultPosition,wxSize(220,-1));
	tl->Add(TypeLabel,0,wxALIGN_LEFT|wxALL,3);
	dflt_shapes->Add(tl,0,wxALIGN_LEFT|wxALL,0);
	dflt_shapes->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(dflt_shapes, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* radius = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Radius"));

	CenterRadiusSlider=new SliderCtrl(panel,ID_CENTER_RADIUS_SLDR,"Core",LABEL2, VALUE2,SLIDER2);
	CenterRadiusSlider->setRange(0,1);
	CenterRadiusSlider->setValue(0.1);

	radius->Add(CenterRadiusSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	OuterRadiusSlider=new SliderCtrl(panel,ID_OUTER_RADIUS_SLDR,"Rim",LABEL2S, VALUE2,SLIDER2);
	OuterRadiusSlider->setRange(0,1);
	OuterRadiusSlider->setValue(1);
	radius->Add(OuterRadiusSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	radius->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(radius, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* twist = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Twist"));

	TwistRadiusSlider=new SliderCtrl(panel,ID_TWIST_RADIUS_SLDR,"Radius",LABEL2, VALUE2,SLIDER2);
	TwistRadiusSlider->setRange(0,2.0);
	TwistRadiusSlider->setValue(1.0);
	TwistRadiusSlider->slider->SetToolTip("Twist radius: where the spiral arm pattern ends (1.5: the edge\nof the disk); the arms wind by Angle between the core and this radius");

	twist->Add(TwistRadiusSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	TwistAngleSlider=new SliderCtrl(panel,ID_TWIST_ANGLE_SLDR,"Angle",LABEL2S, VALUE2,SLIDER2);
	TwistAngleSlider->setRange(0,720);
	TwistAngleSlider->setValue(20.0);
	TwistAngleSlider->slider->SetToolTip("Twist angle: how far the arms wind around the galaxy\n(more: more turns, tighter arms)");
	twist->Add(TwistAngleSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	twist->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(twist, 0, wxALIGN_LEFT|wxALL,0);






	wxBoxSizer* compression = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Compression"));

	CompressionSlider=new SliderCtrl(panel,ID_COMPRESSION_SLDR,"Vertical",LABEL2, VALUE2,SLIDER2);
	CompressionSlider->setRange(0,1.0);
	CompressionSlider->setValue(1.0);

	compression->Add(CompressionSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	CtrBiasSlider=new SliderCtrl(panel,ID_CTR_BIAS_SLDR,"Radial",LABEL2S, VALUE2,SLIDER2);
	CtrBiasSlider->setRange(0,1);
	CtrBiasSlider->setValue(0.0);
	compression->Add(CtrBiasSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	compression->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(compression, 0, wxALIGN_LEFT|wxALL,0);
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddViewTab() Add view controls tab
//-------------------------------------------------------------
void VtxGalaxyTabs::AddViewTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	wxBoxSizer* set_view = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Set View"));

	m_core=new wxButton(panel,ID_CORE,"Core",wxDefaultPosition,BTNSIZE);
	m_rim=new wxButton(panel,ID_RIM,"Rim",wxDefaultPosition,BTNSIZE);
	m_overhead=new wxButton(panel,ID_OVERHEAD,"Top",wxDefaultPosition,BTNSIZE);
	m_edgeon=new wxButton(panel,ID_EDGEON,"Edge",wxDefaultPosition,BTNSIZE);
	m_oblique=new wxButton(panel,ID_OBLIQUE,"Oblique",wxDefaultPosition,BTNSIZE);
	set_view->Add(m_core,0,wxALIGN_LEFT|wxALL,0);
	set_view->Add(m_rim,0,wxALIGN_LEFT|wxALL,0);
	set_view->Add(m_overhead,0,wxALIGN_LEFT|wxALL,0);
	set_view->Add(m_edgeon,0,wxALIGN_LEFT|wxALL,0);
	set_view->Add(m_oblique,0,wxALIGN_LEFT|wxALL,0);
	set_view->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(set_view, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* view = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Position   Radius-Theta-Phi"));
	ViewRadiusSlider = new SliderCtrl(panel,ID_VIEW_RADIUS_SLDR,"R",PLABEL,PVALUE,PSLIDER);
	ViewRadiusSlider->setRange(0,1e5);
	ViewThetaSlider = new SliderCtrl(panel,ID_VIEW_THETA_SLDR,"T",PLABEL,PVALUE,PSLIDER);
	ViewThetaSlider->setRange(0,360);
	ViewPhiSlider = new SliderCtrl(panel,ID_VIEW_PHI_SLDR,"P",PLABEL,PVALUE,PSLIDER);
	ViewPhiSlider->setRange(0,360);
	view->Add(ViewRadiusSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->Add(ViewThetaSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->Add(ViewPhiSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(view, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* eye = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Rotation   X-Y-Z"));
	EyeAngleSlider = new SliderCtrl(panel,ID_EYE_ANGLE_SLDR,"X",PLABEL,PVALUE,PSLIDER);
	EyeAngleSlider->setRange(0,360);
	EyeTiltSlider = new SliderCtrl(panel,ID_EYE_TILT_SLDR,"Y",PLABEL,PVALUE,PSLIDER);
	EyeTiltSlider->setRange(0,360);
	EyeSkewSlider = new SliderCtrl(panel,ID_EYE_SKEW_SLDR,"Z",PLABEL,PVALUE,PSLIDER);
	EyeSkewSlider->setRange(0,360);
	eye->Add(EyeAngleSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	eye->Add(EyeTiltSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	eye->Add(EyeSkewSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	eye->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));

	boxSizer->Add(eye, 0, wxALIGN_LEFT|wxALL,0);


	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
}

//-------------------------------------------------------------
// VtxGalaxyTabs::AddPropertiesTab() Add properties controls tab
//-------------------------------------------------------------
void VtxGalaxyTabs::AddPropertiesTab(wxWindow *panel){

    // A top-level sizer

    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    // A second box sizer to give more space around the controls

    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);
	object_name=new TextCtrl(panel,ID_NAME_TEXT,"Name",LABEL2,VALUE1+SLIDER2);
	hline->Add(object_name->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->AddSpacer(5);

	temp_state=new StaticTextCtrl(panel,ID_TYPE_TEXT,"Type",LABEL2S,VALUE1+SLIDER2);
	hline->Add(temp_state->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	hline->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);

	SizeSlider=new SliderCtrl(panel,ID_RADIUS_SLDR,"Size(ly)",LABEL2, VALUE1,SLIDER2);
	SizeSlider->setRange(100,100000);
	SizeSlider->setValue(10000);
	hline->Add(SizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->AddSpacer(5);

	// (outside view detail, the samples along each ray: View menu Scene
	// Quality, StarTree::vol_steps())

	hline->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* origin = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Origin"));
	OriginXSlider = new SliderCtrl(panel,ID_ORIGIN_X_SLDR,"X",PLABEL,PVALUE,PSLIDER);
	OriginXSlider->setRange(-1e5,1e5);
	OriginYSlider = new SliderCtrl(panel,ID_ORIGIN_Y_SLDR,"Y",PLABEL,PVALUE,PSLIDER);
	OriginYSlider->setRange(-1e5,1e5);
	OriginZSlider = new SliderCtrl(panel,ID_ORIGIN_Z_SLDR,"Z",PLABEL,PVALUE,PSLIDER);
	OriginZSlider->setRange(-1e5,1e5);
	origin->Add(OriginXSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	origin->Add(OriginYSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	origin->Add(OriginZSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	boxSizer->Add(origin, 0, wxALIGN_LEFT|wxALL,0);

	origin->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));

	wxBoxSizer* rotation = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Rotation"));
	RotationXSlider = new SliderCtrl(panel,ID_ROTATION_X_SLDR,"X",PLABEL,PVALUE,PSLIDER);
	RotationXSlider->setRange(0,360);
	RotationYSlider = new SliderCtrl(panel,ID_ROTATION_Y_SLDR,"Y",PLABEL,PVALUE,PSLIDER);
	RotationYSlider->setRange(0,360);
	RotationZSlider = new SliderCtrl(panel,ID_ROTATION_Z_SLDR,"Z",PLABEL,PVALUE,PSLIDER);
	RotationZSlider->setRange(0,360);
	rotation->Add(RotationXSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	rotation->Add(RotationYSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	rotation->Add(RotationZSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	rotation->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));

	boxSizer->Add(rotation, 0, wxALIGN_LEFT|wxALL,0);

	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);

}

void VtxGalaxyTabs::updateControls(){
	if(update_needed)
		getObjAttributes();

}

void VtxGalaxyTabs::OnViewObj(wxCommandEvent& event){
	if(!is_viewobj()){
		TheScene->set_viewobj(object());
		TheScene->selobj=object();
		set_view(ORBITAL,0,30,size);
		//TheScene->change_view(ORBITAL);
		menu_action=TABS_VIEWOBJ;
	}
}
void VtxGalaxyTabs::OnUpdateViewObj(wxUpdateUIEvent& event){
	event.Check(is_viewobj());
}

void VtxGalaxyTabs::invalidateRender(){
	Galaxy *galaxy=(Galaxy*)object();
	StarTree *tree=(StarTree*)galaxy->tree;

	TheScene->theta=ViewThetaSlider->getValue();
	TheScene->phi=ViewPhiSlider->getValue();
	TheScene->view_angle=EyeAngleSlider->getValue();
	TheScene->view_skew=EyeSkewSlider->getValue();
	TheScene->view_tilt=EyeTiltSlider->getValue();

	tree->fgpt1=NearSizeSlider->getValue();
	tree->fgfar=NearMaxSlider->getValue()*LY;
	tree->bgpt1=FarSizeSlider->getValue();
	tree->fg_random=NearRandomSlider->getValue();
	tree->nova_size=NovaSizeSlider->getValue();
	tree->nova_density=NovaDensitySlider->getValue();
	tree->bg_density=FarDensitySlider->getValue();
	tree->bg_random=FarRandomSlider->getValue();
	tree->sky_exposure=SkyExposureSlider->getValue();
	tree->sky_stars=SkyStarsSlider->getValue();
	tree->sky_band=SkyBandSlider->getValue();
	// (the night sky samples use the amplitudes: march it again)
	{
		double mwa=MilkyWayAmplSlider->getValue(), hia=NurseryAmplSlider->getValue();
		double aw=ArmWarpSlider->getValue(), al=ArmLiftSlider->getValue();
		double as=ArmStretchSlider->getValue(), gs=GapStretchSlider->getValue();
		double wv=ArmWavesSlider->getValue(), aa=ArmAmplSlider->getValue();
		double wd=ArmWidthSlider->getValue(), gd=GapDensitySlider->getValue();
		double yi=YoungInnerSlider->getValue(), dl=DustLitSlider->getValue(); double dsp=DustSpreadSlider->getValue();
		// (width: the model's value until the slider moves)
		if(tree->arm_widthc<=0 && fabs(wd-tree->arm_width_value())<0.006)
			wd=tree->arm_widthc;
		if(mwa!=tree->mw_ampl || hia!=tree->hii_ampl || aw!=tree->arm_warp
		   || al!=tree->arm_lift || as!=tree->arm_stretch || gs!=tree->gap_stretch
		   || wv!=tree->arm_waves || aa!=tree->arm_ampl || wd!=tree->arm_widthc
		   || gd!=tree->gap_density || yi!=tree->young_inner || dl!=tree->dust_lit
		   || dsp!=tree->dust_spread){
			tree->gap_density=gd;
			tree->young_inner=yi;
			tree->dust_lit=dl;
			tree->dust_spread=dsp;
			tree->arm_waves=wv;
			tree->arm_ampl=aa;
			tree->arm_widthc=wd;
			tree->mw_ampl=mwa;
			tree->hii_ampl=hia;
			tree->arm_warp=aw;
			tree->arm_lift=al;
			tree->arm_stretch=as;
			tree->gap_stretch=gs;
			tree->sky_invalidate();
		}
	}


}
void VtxGalaxyTabs::setObjAttributes()
{
	Galaxy *galaxy=(Galaxy*)object();
	StarTree *tree=(StarTree*)galaxy->tree;

	galaxy->origin.x=OriginXSlider->getValue()*LY;
	galaxy->origin.y=OriginYSlider->getValue()*LY;
	galaxy->origin.z=OriginZSlider->getValue()*LY;
	tree->origin=galaxy->origin;
	galaxy->tilt=RotationXSlider->getValue();
	galaxy->orbit_angle=RotationYSlider->getValue();
	galaxy->pitch=RotationZSlider->getValue();

	tree->size=SizeSlider->getValue()*LY;
	galaxy->size=tree->size;
	galaxy->setName((char*)object_name->GetValue().ToAscii());

	TheScene->phi=ViewPhiSlider->getValue();
	TheScene->theta=ViewThetaSlider->getValue();
	TheScene->radius=ViewRadiusSlider->getValue()*LY;
	TheScene->height=TheScene->radius;
	TheScene->view_angle=EyeAngleSlider->getValue();
	TheScene->view_tilt=EyeTiltSlider->getValue();
	TheScene->view_skew=EyeSkewSlider->getValue();

	tree->outer_radius=OuterRadiusSlider->getValue();
	tree->center_radius=CenterRadiusSlider->getValue();
	tree->compression=CompressionSlider->getValue();
	tree->twist_angle=TwistAngleSlider->getValue()*RPD;
	tree->twist_radius=TwistRadiusSlider->getValue();
	tree->center_bias=CtrBiasSlider->getValue();

	tree->density_value=DensitySlider->getValue();
	tree->gradient=GradientSlider->getValue();

	tree->bg_density=FarDensitySlider->getValue();
	tree->bg_random=FarRandomSlider->getValue();
	tree->sky_exposure=SkyExposureSlider->getValue();
	tree->sky_stars=SkyStarsSlider->getValue();
	tree->sky_band=SkyBandSlider->getValue();
	// (the night sky samples use the amplitudes: march it again)
	{
		double mwa=MilkyWayAmplSlider->getValue(), hia=NurseryAmplSlider->getValue();
		double aw=ArmWarpSlider->getValue(), al=ArmLiftSlider->getValue();
		double as=ArmStretchSlider->getValue(), gs=GapStretchSlider->getValue();
		double wv=ArmWavesSlider->getValue(), aa=ArmAmplSlider->getValue();
		double wd=ArmWidthSlider->getValue(), gd=GapDensitySlider->getValue();
		double yi=YoungInnerSlider->getValue(), dl=DustLitSlider->getValue(); double dsp=DustSpreadSlider->getValue();
		// (width: the model's value until the slider moves)
		if(tree->arm_widthc<=0 && fabs(wd-tree->arm_width_value())<0.006)
			wd=tree->arm_widthc;
		if(mwa!=tree->mw_ampl || hia!=tree->hii_ampl || aw!=tree->arm_warp
		   || al!=tree->arm_lift || as!=tree->arm_stretch || gs!=tree->gap_stretch
		   || wv!=tree->arm_waves || aa!=tree->arm_ampl || wd!=tree->arm_widthc
		   || gd!=tree->gap_density || yi!=tree->young_inner || dl!=tree->dust_lit
		   || dsp!=tree->dust_spread){
			tree->gap_density=gd;
			tree->young_inner=yi;
			tree->dust_lit=dl;
			tree->dust_spread=dsp;
			tree->arm_waves=wv;
			tree->arm_ampl=aa;
			tree->arm_widthc=wd;
			tree->mw_ampl=mwa;
			tree->hii_ampl=hia;
			tree->arm_warp=aw;
			tree->arm_lift=al;
			tree->arm_stretch=as;
			tree->gap_stretch=gs;
			tree->sky_invalidate();
		}
	}

	galaxy->applyNoiseFunction();

	invalidate_object();
}

void VtxGalaxyTabs::getObjAttributes()
{
	if(!update_needed)
		return;
	Galaxy *galaxy=object();
	StarTree *tree=(StarTree*)galaxy->tree;
	size=tree->size;

	updateSlider(SizeSlider,galaxy->size/LY);

	object_name->SetValue(object_node->node->nodeName());
	temp_state->SetValue((char*)tree->typeName());

	updateSlider(OriginXSlider,galaxy->origin.x/LY);
	updateSlider(OriginYSlider,galaxy->origin.y/LY);
	updateSlider(OriginZSlider,galaxy->origin.z/LY);
	updateSlider(RotationXSlider,galaxy->tilt);
	updateSlider(RotationYSlider,galaxy->orbit_angle);
	updateSlider(RotationZSlider,galaxy->pitch);

	updateSlider(ViewRadiusSlider,TheScene->radius/LY);
	updateSlider(ViewThetaSlider,TheScene->theta);
	updateSlider(ViewPhiSlider,TheScene->phi);
	updateSlider(EyeAngleSlider,TheScene->view_angle);
	updateSlider(EyeTiltSlider,TheScene->view_tilt);
	updateSlider(EyeSkewSlider,TheScene->view_skew);

	TypeLabel->SetLabel(wxString("Outside view: ")+StarTree::typeLabel(tree->gv.type));
	updateSlider(CenterRadiusSlider,tree->center_radius);
	updateSlider(OuterRadiusSlider,tree->outer_radius);
	updateSlider(TwistRadiusSlider,tree->twist_radius);
	updateSlider(TwistAngleSlider,tree->twist_angle*DPR);
	updateSlider(CompressionSlider,tree->compression);
	updateSlider(CtrBiasSlider,tree->center_bias);

	updateSlider(DensitySlider,tree->density_value);
	updateSlider(GradientSlider,tree->gradient);
	updateSlider(ArmWidthSlider,tree->arm_widthc>0?tree->arm_widthc:tree->arm_width_value());
	updateSlider(ArmWavesSlider,tree->arm_waves);
	updateSlider(ArmAmplSlider,tree->arm_ampl);
	updateSlider(ArmWarpSlider,tree->arm_warp);
	updateSlider(ArmLiftSlider,tree->arm_lift);
	updateSlider(ArmStretchSlider,tree->arm_stretch);
	updateSlider(GapStretchSlider,tree->gap_stretch);
	updateSlider(GapDensitySlider,tree->gap_density);
	updateSlider(YoungInnerSlider,tree->young_inner);
	updateSlider(DustLitSlider,tree->dust_lit);
	updateSlider(DustSpreadSlider,tree->dust_spread);

	char buff[256];
	galaxy->getNoiseFunction(buff);

	updateSlider(NearSizeSlider,tree->fgpt1);
	updateSlider(NearMaxSlider,tree->fgfar/LY);
	updateSlider(FarSizeSlider,tree->bgpt1);
	updateSlider(FarDensitySlider,tree->bg_density);
	updateSlider(FarRandomSlider,tree->bg_random);
	updateSlider(SkyExposureSlider,tree->sky_exposure);
	updateSlider(SkyStarsSlider,tree->sky_stars);
	updateSlider(SkyBandSlider,tree->sky_band);
	updateSlider(MilkyWayAmplSlider,tree->mw_ampl);
	updateSlider(NurseryAmplSlider,tree->hii_ampl);

	updateSlider(NearRandomSlider,tree->fg_random);
	updateSlider(NovaSizeSlider,tree->nova_size);
	updateSlider(NovaDensitySlider,tree->nova_density);

	galaxy->getSkyFunction("dust.expr",buff);
	DustExpr->SetValue(buff);
	galaxy->getSkyFunction("milkyway.expr",buff);
	MilkyWayExpr->SetValue(buff);
	galaxy->getSkyFunction("nursery.expr",buff);
	NurseryExpr->SetValue(buff);
	galaxy->getSkyFunction("arms.expr",buff);
	ArmsExpr->SetValue(buff);

	updateColor(CCoreSlider,tree->gv.cbulge);
	updateColor(CDiskSlider,tree->gv.cdisk);
	updateColor(CArmsSlider,tree->gv.carm);
	updateColor(CNurserySlider,tree->gv.chii);
	updateColor(CDustSlider,tree->gv.cdust);
	updateColor(CClusterSlider,tree->gv.ccluster);

	update_needed=false;

}
//-------------------------------------------------------------
// VtxGalaxyTabs::OnColorButton() set galaxy spline color
//-------------------------------------------------------------
void VtxGalaxyTabs::OnColorButton(wxCommandEvent& event){
	int i=event.GetId()-ID_COLORS;
	//cout << "Color:"<<i<< endl;
	Galaxy *galaxy=(Galaxy*)object();
	Color c=galaxy->getColor(i);
	wxColor wc(c.rb(),c.gb(),c.bb(),c.ab());
	wxColourData data;
	//data.SetChooseAlpha(true);
	data.SetColour(wc);
	wxColourDialog dlg(this,&data);

    if (dlg.ShowModal() == wxID_OK){
	    wxColourData retData = dlg.GetColourData();
	    wxColour col = retData.GetColour();
	    colors[i]->SetBackgroundColour(col);
	    //colors[i]->Refresh();
	    Color c;
		c.set_rb(col.Red());
		c.set_gb(col.Green());
		c.set_bb(col.Blue());
		c.set_ab(col.Alpha());

		galaxy->setColor(i,c);
		((StarTree*)galaxy->tree)->sky_invalidate(); // (the night sky's star colors)
		TheView->set_changed_render();
	}
}

//-------------------------------------------------------------
// VtxGalaxyTabs::set_view() set view point
//-------------------------------------------------------------
void VtxGalaxyTabs::set_view(int type, double t, double p, double r)
{
	Galaxy *galaxy=(Galaxy*)object();

	TheScene->viewtype=ORBITAL;
	TheScene->set_changed_view();
	galaxy->init_view();
	TheScene->theta=t;
	TheScene->phi=p;
	TheScene->height=TheScene->radius=r;
	TheScene->selobj=TheScene->focusobj=0;
	TheScene->set_viewobj(galaxy);
	TheScene->views_mark();
	TheScene->clr_automv();
	if(type==ORBITAL)
		TheScene->gstride=TheScene->vstride=0.1001*size;
	else
		TheScene->gstride=TheScene->vstride=0.1*LY;
	TheScene->minr=0.0;
	TheScene->view->speed=TheScene->gstride;
	TheScene->rebuild_all();
	update_needed=true;
	getObjAttributes();
}

void VtxGalaxyTabs::OnOverheadView(wxCommandEvent& event){
	set_view(ORBITAL,0,90,0.9*size);
}
void VtxGalaxyTabs::OnObliqueView(wxCommandEvent& event){
	set_view(ORBITAL,0,30,size);
}
void VtxGalaxyTabs::OnCoreView(wxCommandEvent& event){
	set_view(GLOBAL,0,0,0);
}
void VtxGalaxyTabs::OnRimView(wxCommandEvent& event){
	set_view(GLOBAL,0,0,0.3*size);
}
void VtxGalaxyTabs::OnEdgeView(wxCommandEvent& event){
	set_view(ORBITAL,0,0,size);
}


// the Shape tab presets (also used by Add/Replace > Generate): Galaxy::setPreset()
void VtxGalaxyTabs::setPreset(int gv)
{
	((Galaxy*)object())->setPreset(gv);
	invalidate_object();
	getObjAttributes();
}

void VtxGalaxyTabs::OnIrregular(wxCommandEvent& event)
{
	setPreset(StarTree::GV_IRREGULAR);
}
void VtxGalaxyTabs::OnSpiral(wxCommandEvent& event)
{
	setPreset(StarTree::GV_SPIRAL);
}
void VtxGalaxyTabs::OnBarred(wxCommandEvent& event)
{
	setPreset(StarTree::GV_BARRED);
}
void VtxGalaxyTabs::OnGlobular(wxCommandEvent& event)
{
	setPreset(StarTree::GV_GLOBULAR);
}
void VtxGalaxyTabs::OnElyptical(wxCommandEvent& event)
{
	setPreset(StarTree::GV_ELLIPTICAL);
}
void VtxGalaxyTabs::OnLenticular(wxCommandEvent& event)
{
	setPreset(StarTree::GV_LENTICULAR);
}
void VtxGalaxyTabs::OnFlocculent(wxCommandEvent& event)
{
	setPreset(StarTree::GV_FLOCCULENT);
}
void VtxGalaxyTabs::OnPeculiar(wxCommandEvent& event)
{
	setPreset(StarTree::GV_PECULIAR);
}

void VtxGalaxyTabs::OnChangedDensityExpr(wxCommandEvent& event){
	setObjAttributes();
}
void VtxGalaxyTabs::OnChangedSkyExpr(wxCommandEvent& event){
	Galaxy *galaxy=(Galaxy*)object();
	if(event.GetId()==ID_DUST_EXPR)
		galaxy->setSkyFunction("dust.expr",(char*)DustExpr->GetValue().ToAscii());
	else if(event.GetId()==ID_NURSERY_EXPR)
		galaxy->setSkyFunction("nursery.expr",(char*)NurseryExpr->GetValue().ToAscii());
	else if(event.GetId()==ID_ARMS_EXPR)
		galaxy->setSkyFunction("arms.expr",(char*)ArmsExpr->GetValue().ToAscii());
	else
		galaxy->setSkyFunction("milkyway.expr",(char*)MilkyWayExpr->GetValue().ToAscii());
	TheView->set_changed_detail();
	update_needed=true; // (a factor K*noise() moves into the Ampl)
	getObjAttributes();
}
void VtxGalaxyTabs::OnChangedColorExpr(wxCommandEvent& event){
	Galaxy *galaxy=(Galaxy*)object();
	galaxy->setColorFunction((char*)ColorExpr->GetValue().ToAscii());
	galaxy->applyColorFunction();
	TheView->set_changed_detail();

}

