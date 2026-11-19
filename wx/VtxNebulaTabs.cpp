
#include "VtxNebulaTabs.h"
#include "RenderOptions.h"
#include "VtxSceneDialog.h"

//########################### VtxNebulaTabs Class ########################

#define PLABEL   0
#define PVALUE   50
#define PSLIDER  70
#define LINE_HEIGHT 30
#define LINE_WIDTH TABS_WIDTH-TABS_BORDER

// define all resource ids here
enum {
	OBJ_VIEWOBJ,
	OBJ_DELETE,
	ID_NAME_TEXT,
	ID_SIZE_SLDR,
	ID_SIZE_TEXT,
	ID_ORIGIN_X_SLDR,
	ID_ORIGIN_X_TEXT,
	ID_ORIGIN_Y_SLDR,
	ID_ORIGIN_Y_TEXT,
	ID_ORIGIN_Z_SLDR,
	ID_ORIGIN_Z_TEXT,
	ID_GAS_SLDR,
	ID_GAS_TEXT,
	ID_DUST_SLDR,
	ID_DUST_TEXT,
	ID_TURBULENCE_SLDR,
	ID_TURBULENCE_TEXT,
	ID_FLATTEN_SLDR,
	ID_FLATTEN_TEXT,
	ID_STARS_SLDR,
	ID_STARS_TEXT,
	ID_STAR_BRIGHT_SLDR,
	ID_STAR_BRIGHT_TEXT,
	ID_CAVITY_SLDR,
	ID_CAVITY_TEXT,
	ID_EXPOSURE_SLDR,
	ID_EXPOSURE_TEXT,
	ID_SEED_SLDR,
	ID_SEED_TEXT,
	ID_SEED_RANDOM,
	ID_SHELL_SLDR,
	ID_SHELL_TEXT,
	ID_RINGS_SLDR,
	ID_RINGS_TEXT,
	ID_PILLARS_SLDR,
	ID_PILLARS_TEXT,
	ID_PILLAR_SIZE_SLDR,
	ID_PILLAR_SIZE_TEXT,
	ID_ASYMMETRY_SLDR,
	ID_ASYMMETRY_TEXT,
	ID_VIEW_RADIUS_SLDR,
	ID_VIEW_RADIUS_TEXT,
	ID_VIEW_THETA_SLDR,
	ID_VIEW_THETA_TEXT,
	ID_VIEW_PHI_SLDR,
	ID_VIEW_PHI_TEXT,
	ID_GAS_EXPR,
	ID_DUST_EXPR,
	ID_WARP_EXPR,
	ID_SCATTER_SLDR,
	ID_SCATTER_TEXT,
	ID_STAR_SIZE_SLDR,
	ID_STAR_SIZE_TEXT,
	ID_SATURATION_SLDR,
	ID_SATURATION_TEXT,
	ID_PRESET,       // + kind (5)
	ID_PRESET_LAST=ID_PRESET+4,
	ID_VIEWBTN,      // + view (6)
	ID_VIEWBTN_LAST=ID_VIEWBTN+5,
	ID_OPPOSITE,
	ID_CGAS_SLDR,
	ID_CGAS_TEXT,
	ID_CGAS_COLOR,
	ID_CCORE_SLDR,
	ID_CCORE_TEXT,
	ID_CCORE_COLOR,
	ID_CREFL_SLDR,
	ID_CREFL_TEXT,
	ID_CREFL_COLOR,
};

IMPLEMENT_CLASS(VtxNebulaTabs, wxNotebook )

BEGIN_EVENT_TABLE(VtxNebulaTabs, wxNotebook)

EVT_TEXT_ENTER(ID_NAME_TEXT,VtxNebulaTabs::OnNameText)

SET_SLIDER_EVENTS(SIZE,VtxNebulaTabs,Size)
SET_SLIDER_EVENTS(ORIGIN_X,VtxNebulaTabs,OriginX)
SET_SLIDER_EVENTS(ORIGIN_Y,VtxNebulaTabs,OriginY)
SET_SLIDER_EVENTS(ORIGIN_Z,VtxNebulaTabs,OriginZ)
SET_SLIDER_EVENTS(GAS,VtxNebulaTabs,Gas)
SET_SLIDER_EVENTS(DUST,VtxNebulaTabs,Dust)
SET_SLIDER_EVENTS(TURBULENCE,VtxNebulaTabs,Turbulence)
SET_SLIDER_EVENTS(FLATTEN,VtxNebulaTabs,Flatten)
SET_SLIDER_EVENTS(STARS,VtxNebulaTabs,Stars)
SET_SLIDER_EVENTS(STAR_BRIGHT,VtxNebulaTabs,StarBright)
SET_SLIDER_EVENTS(CAVITY,VtxNebulaTabs,Cavity)
SET_SLIDER_EVENTS(EXPOSURE,VtxNebulaTabs,Exposure)
SET_SLIDER_EVENTS(SEED,VtxNebulaTabs,Seed)
EVT_BUTTON(ID_SEED_RANDOM,VtxNebulaTabs::OnRandomSeed)
SET_SLIDER_EVENTS(SHELL,VtxNebulaTabs,Shell)
SET_SLIDER_EVENTS(RINGS,VtxNebulaTabs,Rings)
SET_SLIDER_EVENTS(PILLARS,VtxNebulaTabs,Pillars)
SET_SLIDER_EVENTS(PILLAR_SIZE,VtxNebulaTabs,PillarSize)
SET_SLIDER_EVENTS(ASYMMETRY,VtxNebulaTabs,Asymmetry)
SET_SLIDER_EVENTS(VIEW_RADIUS,VtxNebulaTabs,ViewRadius)
SET_SLIDER_EVENTS(VIEW_THETA,VtxNebulaTabs,ViewTheta)
SET_SLIDER_EVENTS(VIEW_PHI,VtxNebulaTabs,ViewPhi)
EVT_TEXT_ENTER(ID_GAS_EXPR,VtxNebulaTabs::OnChangedExpr)
EVT_TEXT_ENTER(ID_DUST_EXPR,VtxNebulaTabs::OnChangedExpr)
EVT_TEXT_ENTER(ID_WARP_EXPR,VtxNebulaTabs::OnChangedExpr)
SET_SLIDER_EVENTS(SCATTER,VtxNebulaTabs,Scatter)
SET_SLIDER_EVENTS(STAR_SIZE,VtxNebulaTabs,StarSize)
SET_SLIDER_EVENTS(SATURATION,VtxNebulaTabs,Saturation)
EVT_COMMAND_RANGE(ID_PRESET,ID_PRESET_LAST,wxEVT_COMMAND_BUTTON_CLICKED,VtxNebulaTabs::OnPreset)
EVT_COMMAND_RANGE(ID_VIEWBTN,ID_VIEWBTN_LAST,wxEVT_COMMAND_BUTTON_CLICKED,VtxNebulaTabs::OnViewButton)
SET_COLOR_EVENTS(CGAS,VtxNebulaTabs,CGas)
SET_COLOR_EVENTS(CCORE,VtxNebulaTabs,CCore)
SET_COLOR_EVENTS(CREFL,VtxNebulaTabs,CRefl)

EVT_MENU(TABS_ENABLE,VtxNebulaTabs::OnEnable)
EVT_UPDATE_UI(TABS_ENABLE,VtxNebulaTabs::OnUpdateEnable)

EVT_MENU(OBJ_VIEWOBJ,VtxNebulaTabs::OnViewObj)
EVT_UPDATE_UI(OBJ_VIEWOBJ,VtxNebulaTabs::OnUpdateViewObj)
EVT_MENU(OBJ_DELETE,VtxNebulaTabs::OnDelete)

SET_FILE_EVENTS(VtxNebulaTabs)

END_EVENT_TABLE()

VtxNebulaTabs::VtxNebulaTabs(wxWindow* parent,
		wxWindowID id,
		const wxPoint& pos,
		const wxSize& size ,
		long style,
		const wxString& name)
		: VtxTabsMgr(parent, id, pos, size,  style,name)
{
	Create(parent, id, pos,size, style, name);
}

bool VtxNebulaTabs::Create(wxWindow* parent,
	wxWindowID id,
	const wxPoint& pos,
	const wxSize& size ,
	long style,
	const wxString& name)
{
    if (!VtxTabsMgr::Create(parent, id, pos, size,  style,name))
        return false;

	wxNotebookPage *page=new wxPanel(this,wxID_ANY);
    AddObjectTab(page);
    AddPage(page,wxT("Object"),true);

    page=new wxPanel(this,wxID_ANY);
    AddCloudsTab(page);
    AddPage(page,wxT("Structure"),false);

    page=new wxPanel(this,wxID_ANY);
    AddRenderTab(page);
    AddPage(page,wxT("Render"),false);

    page=new wxPanel(this,wxID_ANY);
    AddViewTab(page);
    AddPage(page,wxT("View"),false);

    return true;
}

//-------------------------------------------------------------
// VtxNebulaTabs::setObjAttributes() controls -> nebula
// - the nebula is drawn by a shader from these settings: a redraw is
//   enough
//-------------------------------------------------------------
void VtxNebulaTabs::setObjAttributes()
{
	Nebula *n=object();
	n->size=SizeSlider->getValue()*LY;
	n->origin.x=OriginXSlider->getValue()*LY;
	n->origin.y=OriginYSlider->getValue()*LY;
	n->origin.z=OriginZSlider->getValue()*LY;
	n->gas=GasSlider->getValue();
	n->dust=DustSlider->getValue();
	n->turbulence=TurbulenceSlider->getValue();
	n->flatten=FlattenSlider->getValue();
	n->nstars=(int)(StarsSlider->getValue()+0.5);
	n->star_bright=StarBrightSlider->getValue();
	n->cavity=CavitySlider->getValue();
	n->exposure=ExposureSlider->getValue();
	// Shells Number: 0 a cloud, else that many concentric shells
	{
		int nr=(int)(RingsSlider->getValue()+0.5);
		if(nr<=0)
			n->shell=0;
		else{
			if(n->shell<=0.01)
				n->shell=1;
			n->shell_rings=nr;
		}
		n->shell_sharp=ShellSlider->getValue();
	}
	n->star_scatter=ScatterSlider->getValue();
	n->star_size=StarSizeSlider->getValue();
	n->saturation=SaturationSlider->getValue();
	n->pillars=(int)(PillarsSlider->getValue()+0.5);
	n->pillar_size=PillarSizeSlider->getValue();
	n->asymmetry=AsymmetrySlider->getValue();
	n->setRseed(SeedSlider->getValue());
	TheView->set_changed_render();
}

void VtxNebulaTabs::getObjAttributes()
{
	if(!update_needed)
		return;
	Nebula *n=object();
	updateSlider(SizeSlider,n->size/LY);
	updateSlider(OriginXSlider,n->origin.x/LY);
	updateSlider(OriginYSlider,n->origin.y/LY);
	updateSlider(OriginZSlider,n->origin.z/LY);
	updateSlider(GasSlider,n->gas);
	updateSlider(DustSlider,n->dust);
	updateSlider(TurbulenceSlider,n->turbulence);
	updateSlider(FlattenSlider,n->flatten);
	updateSlider(StarsSlider,n->nstars);
	updateSlider(StarBrightSlider,n->star_bright);
	updateSlider(CavitySlider,n->cavity);
	updateSlider(ExposureSlider,n->exposure);
	updateSlider(SeedSlider,n->getRseed());
	updateSlider(ShellSlider,n->shell_sharp);
	updateSlider(RingsSlider,n->shell>0.01?n->shell_rings:0);
	updateSlider(PillarsSlider,n->pillars);
	updateSlider(PillarSizeSlider,n->pillar_size);
	updateSlider(AsymmetrySlider,n->asymmetry);
	char buff[2048];
	n->getNoiseExpr("gas.expr",buff);
	GasExpr->SetValue(buff);
	n->getNoiseExpr("dust.expr",buff);
	DustExpr->SetValue(buff);
	n->getNoiseExpr("warp.expr",buff);
	WarpExpr->SetValue(buff);
	updateSlider(ScatterSlider,n->star_scatter);
	updateSlider(StarSizeSlider,n->star_size);
	updateSlider(SaturationSlider,n->saturation);
	if(is_viewobj()){
		updateSlider(ViewRadiusSlider,TheScene->radius/n->size);
		updateSlider(ViewThetaSlider,TheScene->theta);
		updateSlider(ViewPhiSlider,TheScene->phi);
	}
	updateColor(CGasSlider,n->cgas);
	updateColor(CCoreSlider,n->ccore);
	updateColor(CReflSlider,n->creflect);
	update_needed=false;
}

int VtxNebulaTabs::showMenu(bool expanded){
	menu_action=TABS_NONE;
	wxMenu menu;
	menu.AppendCheckItem(OBJ_VIEWOBJ,wxT("Set View"));
	menu.AppendCheckItem(TABS_ENABLE,wxT("Show"));
	menu.AppendSeparator();
	menu.Append(OBJ_DELETE,wxT("Delete"));
	sceneDialog->AddFileMenu(menu,object_node->node);
	PopupMenu(&menu);
	return menu_action;
}

static wxBoxSizer *row2(wxWindow *panel, wxBoxSizer *box, SliderCtrl *a, SliderCtrl *b)
{
	wxBoxSizer *hline=new wxBoxSizer(wxHORIZONTAL);
	hline->Add(a->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	if(b)
		hline->Add(b->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	box->Add(hline,0,wxALIGN_LEFT|wxALL,0);
	return hline;
}

//-------------------------------------------------------------
// VtxNebulaTabs::AddObjectTab() name, size, position, shape
//-------------------------------------------------------------
void VtxNebulaTabs::AddObjectTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);
	object_name=new TextCtrl(panel,ID_NAME_TEXT,"Name",LABEL2,VALUE2+SLIDER2);
	hline->Add(object_name->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	SizeSlider=new SliderCtrl(panel,ID_SIZE_SLDR,"Radius",LABEL2,VALUE2,SLIDER2);
	SizeSlider->setRange(5,1000);
	SizeSlider->slider->SetToolTip("Radius of the nebula (light years)");
	hline->Add(SizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	boxSizer->Add(hline, 0, wxALIGN_LEFT|wxALL,0);

	// kinds of nebula: settings of that kind with random variations
	wxBoxSizer* kinds = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("New random nebula of a kind"));
	const char *knames[5]={"Emission","Pillars","Reflection","Shell","Dark"};
	const char *ktips[5]={
		"Emission nebula: glowing pink gas with a bright core (Orion, Lagoon)",
		"Star forming region: gold gas, blue core, dark dust pillars (Eagle, Carina)",
		"Reflection nebula: blue wisps lit by stars (Pleiades)",
		"Shell: thin filaments around a cavity (a bubble or a supernova remnant)",
		"Dark clouds in front of a faint red glow"};
	for(int i=0;i<5;i++){
		wxButton *b=new wxButton(panel,ID_PRESET+i,knames[i],wxDefaultPosition,wxSize(76,26));
		b->SetToolTip(ktips[i]);
		kinds->Add(b,0,wxALIGN_LEFT|wxALL,0);
	}
	kinds->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(kinds, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* origin = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Position in the galaxy (ly)"));
	OriginXSlider = new SliderCtrl(panel,ID_ORIGIN_X_SLDR,"X",PLABEL,PVALUE,PSLIDER);
	OriginXSlider->setRange(-5e4,5e4);
	OriginYSlider = new SliderCtrl(panel,ID_ORIGIN_Y_SLDR,"Y",PLABEL,PVALUE,PSLIDER);
	OriginYSlider->setRange(-5e3,5e3);
	OriginYSlider->slider->SetToolTip("Height above the plane of the galaxy");
	OriginZSlider = new SliderCtrl(panel,ID_ORIGIN_Z_SLDR,"Z",PLABEL,PVALUE,PSLIDER);
	OriginZSlider->setRange(-5e4,5e4);
	origin->Add(OriginXSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	origin->Add(OriginYSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	origin->Add(OriginZSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	origin->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(origin, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* shape = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Shape"));
	FlattenSlider=new SliderCtrl(panel,ID_FLATTEN_SLDR,"Height",LABEL2,VALUE2,SLIDER2);
	FlattenSlider->setRange(0.2,4);
	FlattenSlider->slider->SetToolTip("Height relative to the width: below 1 flat, 1 round,\nabove 1 a column");
	AsymmetrySlider=new SliderCtrl(panel,ID_ASYMMETRY_SLDR,"Lopsided",LABEL2,VALUE2,SLIDER2);
	AsymmetrySlider->setRange(0,1);
	AsymmetrySlider->slider->SetToolTip("Lopsided: the stars sit toward one side, where the gas is thin:\n"
		"their cavity breaks out there (an open bay with a lit wall)\ninstead of a closed cloud");
	row2(panel,shape,FlattenSlider,AsymmetrySlider);
	SeedSlider=new SliderCtrl(panel,ID_SEED_SLDR,"Seed",LABEL2,VALUE2,SLIDER2);
	SeedSlider->setRange(0,1);
	SeedSlider->slider->SetToolTip("Random seed: a different nebula with the same settings");
	{
		wxBoxSizer *hl=row2(panel,shape,SeedSlider,0);
		wxButton *rb=new wxButton(panel,ID_SEED_RANDOM,"Random",wxDefaultPosition,wxSize(76,26));
		rb->SetToolTip("A new random seed: a different nebula with the same settings");
		hl->Add(rb,0,wxALIGN_CENTER_VERTICAL|wxALL,0);
	}
	shape->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(shape, 0, wxALIGN_LEFT|wxALL,0);

    topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
}

//-------------------------------------------------------------
// VtxNebulaTabs::AddCloudsTab() gas and dust (amounts, noise), cavities
//-------------------------------------------------------------
void VtxNebulaTabs::AddCloudsTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);

	// one line per block: amplitude slider and noise expression
#define EXPR_W (LINE_WIDTH-LABEL2-VALUE2-SLIDER2-70)
	wxBoxSizer* warp = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Distortion"));
	TurbulenceSlider=new SliderCtrl(panel,ID_TURBULENCE_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	TurbulenceSlider->setRange(0,2);
	TurbulenceSlider->slider->SetToolTip("Distortion: how far the clouds are bent out of shape by the\n"
		"distortion noise, and how lobed the outline is.\n"
		"0: none; about 0.3: natural; above 1: twisted");
	warp->Add(TurbulenceSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	WarpExpr=new ExprTextCtrl(panel,ID_WARP_EXPR,"Noise",40,EXPR_W);
	WarpExpr->text->SetToolTip("Distortion noise (press Enter to apply): the gas and dust noise are\n"
		"looked up at places shifted by this noise, by the amount of Ampl.\n"
		"Low start (0..1): broad bends; higher: small kinks.\n"
		"Only its shape matters: the range is normalized, so the amplitude\n"
		"in the expression has no effect (use Ampl)");
	warp->Add(WarpExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	warp->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(warp, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* gas = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Gas"));
	GasSlider=new SliderCtrl(panel,ID_GAS_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	GasSlider->setRange(0,3);
	GasSlider->slider->SetToolTip("Gas density: how much gas there is");
	gas->Add(GasSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	GasExpr=new ExprTextCtrl(panel,ID_GAS_EXPR,"Noise",40,EXPR_W);
	GasExpr->text->SetToolTip("Gas noise: where the gas clouds are (press Enter to apply)\n"
		"Only the shape matters: the value range is normalized, so\n"
		"amplitude and offset have no effect (use Ampl).\n"
		"Start: size of the clouds (lower = larger); orders: detail;\n"
		"NABS gives ridges and filaments; NLOD: all orders at any distance");
	gas->Add(GasExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	gas->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(gas, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* dust = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Dust"));
	DustSlider=new SliderCtrl(panel,ID_DUST_SLDR,"Ampl",LABEL2,VALUE2,SLIDER2);
	DustSlider->setRange(0,4);
	DustSlider->slider->SetToolTip("Dust: how opaque the gas is and how much dark cloud there is");
	dust->Add(DustSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	DustExpr=new ExprTextCtrl(panel,ID_DUST_EXPR,"Noise",40,EXPR_W);
	DustExpr->text->SetToolTip("Dust noise: where the dark dust clouds are (press Enter to apply)\n"
		"The upper part of its range becomes dust");
	dust->Add(DustExpr->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	dust->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(dust, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* shells = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Shells"));
	RingsSlider=new SliderCtrl(panel,ID_RINGS_SLDR,"Number",LABEL2,VALUE2,SLIDER2);
	RingsSlider->setRange(0,4);
	RingsSlider->slider->SetToolTip("Number of concentric shells (0: none, a solid cloud): open\n"
		"cylinders of thin gas around the vertical axis, seen from the Top\n"
		"as rings, clear in the middle (planetary nebula, bubble)");
	ShellSlider=new SliderCtrl(panel,ID_SHELL_SLDR,"Sharpness",LABEL2+10,VALUE2,SLIDER2);
	ShellSlider->setRange(0,1);
	ShellSlider->slider->SetToolTip("Sharpness of the inner edge of each shell (its color: Render tab\nReflect) and how fast it fades outward");
	shells->Add(RingsSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	shells->Add(ShellSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	shells->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(shells, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* pillars = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Pillars"));
	PillarsSlider=new SliderCtrl(panel,ID_PILLARS_SLDR,"Number",LABEL2,VALUE2,SLIDER2);
	PillarsSlider->setRange(0,5);
	PillarsSlider->slider->SetToolTip("Number of dust pillars (0..5): thick columns standing side by\n"
		"side on the cavity wall of the brightest star, pointing at it\n"
		"(they need a cavity: Render tab Cavity)");
	PillarSizeSlider=new SliderCtrl(panel,ID_PILLAR_SIZE_SLDR,"Thickness",LABEL2+10,VALUE2,SLIDER2);
	PillarSizeSlider->setRange(0,1);
	PillarSizeSlider->slider->SetToolTip("Thickness of the pillars");
	pillars->Add(PillarsSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	pillars->Add(PillarSizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	pillars->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(pillars, 0, wxALIGN_LEFT|wxALL,0);

    topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
}

//-------------------------------------------------------------
// VtxNebulaTabs::AddRenderTab() stars, exposure, colors
//-------------------------------------------------------------
void VtxNebulaTabs::AddRenderTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer* stars = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Stars inside"));
	StarsSlider=new SliderCtrl(panel,ID_STARS_SLDR,"Number",LABEL2,VALUE2,SLIDER2);
	StarsSlider->setRange(0,8);
	StarsSlider->slider->SetToolTip("Number of bright stars inside the nebula (0..8): they light\nthe gas around them and clear a cavity");
	StarBrightSlider=new SliderCtrl(panel,ID_STAR_BRIGHT_SLDR,"Bright",LABEL2,VALUE2,SLIDER2);
	StarBrightSlider->setRange(0,4);
	StarBrightSlider->slider->SetToolTip("Brightness of the stars: how far their light reaches into the gas");
	row2(panel,stars,StarsSlider,StarBrightSlider);
	CavitySlider=new SliderCtrl(panel,ID_CAVITY_SLDR,"Cavity",LABEL2,VALUE2,SLIDER2);
	CavitySlider->setRange(0,1.0);
	CavitySlider->slider->SetToolTip("Radius of the cavity cleared around each star (fraction of the nebula radius)");
	ExposureSlider=new SliderCtrl(panel,ID_EXPOSURE_SLDR,"Exposure",LABEL2,VALUE2,SLIDER2);
	ExposureSlider->setRange(0,4);
	ExposureSlider->slider->SetToolTip("Exposure: overall brightness of the nebula");
	ScatterSlider=new SliderCtrl(panel,ID_SCATTER_SLDR,"Scatter",LABEL2,VALUE2,SLIDER2);
	ScatterSlider->setRange(0,3);
	ScatterSlider->slider->SetToolTip("Scatter: how far the stars are from the brightest one\n"
		"(0: a tight cluster, 1: default, more: spread through the nebula)");
	row2(panel,stars,CavitySlider,ScatterSlider);
	StarSizeSlider=new SliderCtrl(panel,ID_STAR_SIZE_SLDR,"Size",LABEL2,VALUE2,SLIDER2);
	StarSizeSlider->setRange(0,3);
	StarSizeSlider->slider->SetToolTip("Size of the star images (their glare); 0: none.\nDoesn't change the light they give the gas (Bright)");
	row2(panel,stars,StarSizeSlider,0);
	stars->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(stars, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* color = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Exposure and color (brightness, color)"));
	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);
	CGasSlider=new ColorSlider(panel,ID_CGAS_SLDR,"Gas",LABEL2,VALUE2,SLIDER2-30,30);
	CCoreSlider=new ColorSlider(panel,ID_CCORE_SLDR,"Core",LABEL2,VALUE2,SLIDER2-30,30);
	hline->Add(CGasSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->Add(CCoreSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	color->Add(hline, 0, wxALIGN_LEFT|wxALL,0);
	hline = new wxBoxSizer(wxHORIZONTAL);
	CReflSlider=new ColorSlider(panel,ID_CREFL_SLDR,"Reflect",LABEL2,VALUE2,SLIDER2-30,30);
	hline->Add(CReflSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->Add(ExposureSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH-TABS_BORDER,LINE_HEIGHT));
	color->Add(hline, 0, wxALIGN_LEFT|wxALL,0);
	SaturationSlider=new SliderCtrl(panel,ID_SATURATION_SLDR,"Saturation",LABEL2,VALUE2,SLIDER2);
	SaturationSlider->setRange(0,3);
	SaturationSlider->slider->SetToolTip("Color saturation: 1 as computed, more: stronger colors and\ncolor gradients, 0: gray");
	row2(panel,color,SaturationSlider,0);
	boxSizer->Add(color, 0, wxALIGN_LEFT|wxALL,0);

    topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
}

void VtxNebulaTabs::updateControls(){
	object_name->SetValue(object_node->node->nodeName());
	update_needed=true;
	getObjAttributes();
}

//-------------------------------------------------------------
// VtxNebulaTabs::AddViewTab() views of the nebula
//-------------------------------------------------------------
void VtxNebulaTabs::AddViewTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer* set_view = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Set View"));
	const char *vnames[6]={"Front","Side","Top","Oblique","Near","Inside"};
	const char *vtips[6]={
		"From the front, 2 radii from the center",
		"From the side (a quarter turn from Front), 2 radii from the center",
		"From above, 2 radii from the center",
		"From 45 degrees above, 2 radii from the center",
		"At the edge of the clouds (0.8 radii)",
		"Inside the nebula (0.2 radii from the center)"};
	for(int i=0;i<6;i++){
		wxButton *b=new wxButton(panel,ID_VIEWBTN+i,vnames[i],wxDefaultPosition,wxSize(60,30));
		b->SetToolTip(vtips[i]);
		set_view->Add(b,0,wxALIGN_LEFT|wxALL,0);
	}
	OppositeCheck=new wxCheckBox(panel,ID_OPPOSITE,"Opposite");
	OppositeCheck->SetToolTip("The view buttons look from the other side: Front from the back,\n"
		"Side from the other side, Top from below, Oblique from the other\n"
		"side, Near and Inside from the opposite direction");
	set_view->AddSpacer(4);
	set_view->Add(OppositeCheck,0,wxALIGN_CENTER_VERTICAL|wxALL,0);
	set_view->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(set_view, 0, wxALIGN_LEFT|wxALL,0);

	wxBoxSizer* view = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Position   Radius (x nebula radius) - Theta - Phi"));
	ViewRadiusSlider = new SliderCtrl(panel,ID_VIEW_RADIUS_SLDR,"R",PLABEL,PVALUE,PSLIDER);
	ViewRadiusSlider->setRange(0,10);
	ViewThetaSlider = new SliderCtrl(panel,ID_VIEW_THETA_SLDR,"T",PLABEL,PVALUE,PSLIDER);
	ViewThetaSlider->setRange(0,360);
	ViewPhiSlider = new SliderCtrl(panel,ID_VIEW_PHI_SLDR,"P",PLABEL,PVALUE,PSLIDER);
	ViewPhiSlider->setRange(-90,90);
	view->Add(ViewRadiusSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->Add(ViewThetaSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->Add(ViewPhiSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	view->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT));
	boxSizer->Add(view, 0, wxALIGN_LEFT|wxALL,0);

	topSizer->Add(boxSizer, 0, wxALIGN_CENTER_HORIZONTAL|wxALL, 5);
}

//-------------------------------------------------------------
// VtxNebulaTabs::set_view() view the nebula from r radii away
//-------------------------------------------------------------
void VtxNebulaTabs::set_view(double theta, double phi, double r)
{
	Nebula *n=object();
	TheScene->viewtype=ORBITAL;
	TheScene->set_changed_view();
	TheScene->selobj=TheScene->focusobj=0;
	TheScene->set_viewobj(n);
	n->init_view();
	TheScene->theta=theta;
	TheScene->phi=phi;
	TheScene->height=TheScene->radius=r*n->size;
	TheScene->gstride=TheScene->vstride=0.05*n->size;
	TheScene->views_mark();
	TheScene->clr_automv();
	TheScene->view->speed=TheScene->gstride;
	TheScene->rebuild_all();
	update_needed=true;
	getObjAttributes();
}

//-------------------------------------------------------------
// VtxNebulaTabs::view_from_sliders() move the eye (View tab sliders)
//-------------------------------------------------------------
void VtxNebulaTabs::view_from_sliders()
{
	Nebula *n=object();
	if(!is_viewobj()){
		set_view(ViewThetaSlider->getValue(),ViewPhiSlider->getValue(),ViewRadiusSlider->getValue());
		return;
	}
	TheScene->theta=ViewThetaSlider->getValue();
	TheScene->phi=ViewPhiSlider->getValue();
	TheScene->height=TheScene->radius=ViewRadiusSlider->getValue()*n->size;
	TheScene->set_moved();
	TheView->set_changed_render();
}

void VtxNebulaTabs::OnViewButton(wxCommandEvent& event){
	// Opposite: from the other side (Top: from below)
	bool opp=OppositeCheck->GetValue();
	double t=opp?180:0;
	switch(event.GetId()-ID_VIEWBTN){
	default:
	case 0: set_view(t,0,2); break;
	case 1: set_view(90+t,0,2); break;
	case 2: set_view(0,opp?-89:89,2); break;
	case 3: set_view(t,45,2); break;
	case 4: set_view(t,20,0.8); break;
	case 5: set_view(t,20,0.2); break;
	}
}

//-------------------------------------------------------------
// VtxNebulaTabs::OnPreset() a new random nebula of a kind
//-------------------------------------------------------------
void VtxNebulaTabs::OnRandomSeed(wxCommandEvent& event){
	Nebula *n=object();
	n->setRseed(Rand());
	update_needed=true;
	getObjAttributes();
	TheView->set_changed_render();
}

void VtxNebulaTabs::OnPreset(wxCommandEvent& event){
	Nebula *n=object();
	n->setRseed(Rand());
	n->randomize_type(event.GetId()-ID_PRESET);
	update_needed=true;
	getObjAttributes();
	TheView->set_changed_render();
}

void VtxNebulaTabs::OnChangedExpr(wxCommandEvent& event){
	Nebula *n=object();
	if(event.GetId()==ID_GAS_EXPR)
		n->setNoiseExpr("gas.expr",(char*)GasExpr->GetValue().ToAscii());
	else if(event.GetId()==ID_WARP_EXPR)
		n->setNoiseExpr("warp.expr",(char*)WarpExpr->GetValue().ToAscii());
	else
		n->setNoiseExpr("dust.expr",(char*)DustExpr->GetValue().ToAscii());
	TheView->set_changed_render();
}

void VtxNebulaTabs::OnViewObj(wxCommandEvent& event){
	set_view(0,0,2);
	menu_action=TABS_VIEWOBJ;
}

void VtxNebulaTabs::OnUpdateViewObj(wxUpdateUIEvent& event){
	event.Check(is_viewobj());
}
