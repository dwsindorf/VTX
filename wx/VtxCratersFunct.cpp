#include "VtxCratersFunct.h"
#include "VtxFunctDialog.h"
#include "Craters.h"
#include "TerrainClass.h"

//########################### VtxCratersFunct Class ########################
//#define LINE_WIDTH TABS_WIDTH-TABS_BORDER
//#define LINE_HEIGHT 30

#define BOX_WIDTH TABS_WIDTH-TABS_BORDER
#define LINE_WIDTH BOX_WIDTH-TABS_BORDER
#define LINE_HEIGHT 30

#define VALUE1 50
#define LABEL1 50
#undef LABEL2
#define LABEL2 55

// define all resource ids here
enum {
	OBJ_DELETE,
	OBJ_SAVE,

    ID_SCALE_SLDR,
    ID_SCALE_TEXT,
    ID_SCALE_MULT,
    ID_ORDERS,
    ID_DELTA_SIZE_SLDR,
    ID_DELTA_SIZE_TEXT,
    ID_DENSITY_SLDR,
    ID_DENSITY_TEXT,
    ID_SEED,
    ID_IMPACT_SLDR,
    ID_IMPACT_TEXT,
    ID_AMPL_SLDR,
    ID_AMPL_TEXT,
    ID_RISE_SLDR,
    ID_RISE_TEXT,
    ID_DROP_SLDR,
    ID_DROP_TEXT,
    ID_RIM_SLDR,
    ID_RIM_TEXT,
    ID_FLOOR_SLDR,
    ID_FLOOR_TEXT,
    ID_CNTR_SLDR,
    ID_CNTR_TEXT,
    ID_BIAS_SLDR,
    ID_BIAS_TEXT,
    ID_VNOISE_SLDR,
    ID_VNOISE_TEXT,
    ID_RNOISE_SLDR,
    ID_RNOISE_TEXT,
    ID_NOISE_BIAS_SLDR,
    ID_NOISE_BIAS_TEXT,
    ID_NOISE_BIAS_MIN_SLDR,
    ID_NOISE_BIAS_MIN_TEXT,
    ID_RNOISE_EDIT,
    ID_RNOISE_DEFAULT,
    ID_VNOISE_EDIT,
    ID_VNOISE_DEFAULT,
    ID_SMOOTH_SLDR,
    ID_SMOOTH_TEXT,
};

IMPLEMENT_CLASS(VtxCratersFunct, wxNotebook )

BEGIN_EVENT_TABLE(VtxCratersFunct, wxNotebook)

SET_SLIDER_EVENTS(SCALE,VtxCratersFunct,Scale)
SET_SLIDER_EVENTS(DELTA_SIZE,VtxCratersFunct,DeltaSize)
SET_SLIDER_EVENTS(DENSITY,VtxCratersFunct,Density)
SET_SLIDER_EVENTS(IMPACT,VtxCratersFunct,Impact)
SET_SLIDER_EVENTS(AMPL,VtxCratersFunct,Ampl)
SET_SLIDER_EVENTS(RISE,VtxCratersFunct,Rise)
SET_SLIDER_EVENTS(DROP,VtxCratersFunct,Drop)
SET_SLIDER_EVENTS(RIM,VtxCratersFunct,Rim)
SET_SLIDER_EVENTS(FLOOR,VtxCratersFunct,Floor)
SET_SLIDER_EVENTS(CNTR,VtxCratersFunct,Center)
SET_SLIDER_EVENTS(RNOISE,VtxCratersFunct,RNoise)
SET_SLIDER_EVENTS(VNOISE,VtxCratersFunct,VNoise)
SET_SLIDER_EVENTS(BIAS,VtxCratersFunct,Offset)
SET_SLIDER_EVENTS(NOISE_BIAS,VtxCratersFunct,NoiseBias)
SET_SLIDER_EVENTS(NOISE_BIAS_MIN,VtxCratersFunct,NoiseBiasMin)

EVT_CHOICE(ID_SCALE_MULT, VtxCratersFunct::OnChangeEvent)
EVT_CHOICE(ID_SEED, VtxCratersFunct::OnChangeEvent)
EVT_CHOICE(ID_ORDERS, VtxCratersFunct::OnChangeEvent)
SET_SLIDER_EVENTS(SMOOTH,VtxCratersFunct,Smooth)
EVT_BUTTON(ID_RNOISE_EDIT, VtxCratersFunct::OnEditRNoise)
EVT_BUTTON(ID_VNOISE_EDIT, VtxCratersFunct::OnEditVNoise)
EVT_BUTTON(ID_RNOISE_DEFAULT, VtxCratersFunct::OnDefaultRNoise)
EVT_BUTTON(ID_VNOISE_DEFAULT, VtxCratersFunct::OnDefaultVNoise)

END_EVENT_TABLE()

VtxCratersFunct::VtxCratersFunct(wxWindow* parent,
		wxWindowID id,
		const wxPoint& pos,
		const wxSize& size ,
		long style,
		const wxString& name)
		: VtxFunctMgr(parent, id, pos, size,  style,name)
{
	m_enabled=true;
	m_rnoise_expr=CraterMgr::defaultRNoiseExpr();
	m_vnoise_expr=CraterMgr::defaultVNoiseExpr();
	m_rnoise_edit=m_rnoise_default=m_vnoise_edit=m_vnoise_default=0;
	Create(parent, id, pos,size, style, name);
}

bool VtxCratersFunct::Create(wxWindow* parent,
	wxWindowID id,
	const wxPoint& pos,
	const wxSize& size ,
	long style,
	const wxString& name)
{
    if (!VtxFunctMgr::Create(parent, id, pos, size,  style,name))
        return false;

	wxNotebookPage *page=new wxPanel(this,wxID_ANY);

	AddCratersTab(page);
    AddPage(page,wxT("Craters"),true);
    page=new wxPanel(this,wxID_ANY);
    AddShapeTab(page);
    AddPage(page,wxT("Shape"),false);
    Show(false);

    return true;
}

// tooltip on a slider control's label and slider
static void set_tip(Slider *s, const char *tip)
{
	s->slider->SetToolTip(tip);
	if(s->label)
		s->label->SetToolTip(tip);
}

void VtxCratersFunct::AddCratersTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer* boxSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(boxSizer, 0, wxALIGN_LEFT|wxALL, 5);

    wxStaticBoxSizer* distro = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Distribution"));

	// levels

    distro->Add(new wxStaticText(panel,-1,"Levels",wxDefaultPosition,wxSize(LABEL2,-1)), 0, wxALIGN_LEFT|wxALL, 4);

	wxString orders[]={"1","2","3","4","5","6","7","8","9","10","11","12","13","14","15"};
	m_orders=new wxChoice(panel, ID_ORDERS, wxDefaultPosition,wxSize(50,-1),15, orders);
	m_orders->SetSelection(0);

	distro->Add(m_orders, 0, wxALIGN_LEFT|wxALL, 3);

	distro->AddSpacer(10);

	// density

	DensitySlider=new ExprSliderCtrl(panel,ID_DENSITY_SLDR,"Density",LABEL2,VALUE1,SLIDER2);
	DensitySlider->setRange(0.0,1.0);
	DensitySlider->setValue(1.0);
	distro->Add(DensitySlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);


	wxString seed[]={"ID0","ID1","ID2","ID3","ID4","ID5","ID6","ID7","ID8","ID9"};
	m_seed=new wxChoice(panel, ID_SEED, wxDefaultPosition,wxSize(60,-1),10, seed);
	m_seed->SetSelection(0);

	distro->Add(m_seed, 0, wxALIGN_LEFT|wxALL, 3);
	distro->SetMinSize(wxSize(BOX_WIDTH,LINE_HEIGHT+TABS_BORDER));

	boxSizer->Add(distro,0,wxALIGN_LEFT|wxALL,0);

    wxBoxSizer *size = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Max-Delta Size"));

    // size
	ScaleSlider=new SliderCtrl(panel,ID_SCALE_SLDR,"",0, VALUE1,SLIDER2);
	ScaleSlider->setRange(0.1,0.9999);
	ScaleSlider->setValue(1.0);

	size->Add(ScaleSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	wxString exps[]={"100","10","1","0.1","0.01","10-3","10-4","10-5","10-6"};
	m_scale_exp=new wxChoice(panel, ID_SCALE_MULT, wxDefaultPosition,wxSize(60,-1),9, exps);
	m_scale_exp->SetSelection(4);
	size->Add(new wxStaticText(panel,-1,"X"), 0, wxALIGN_LEFT|wxALL, 4);
	size->Add(m_scale_exp, 0, wxALIGN_LEFT|wxALL, 3);

	size->AddSpacer(5);

	DeltaSizeSlider=new ExprSliderCtrl(panel,ID_DELTA_SIZE_SLDR,"",0,VALUE1,SLIDER2);
	DeltaSizeSlider->setRange(0.0,1.0);
	DeltaSizeSlider->setValue(0.5);
	size->Add(DeltaSizeSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	size->SetMinSize(wxSize(BOX_WIDTH,LINE_HEIGHT+TABS_BORDER));
	boxSizer->Add(size,0,wxALIGN_LEFT|wxALL,0);


    wxStaticBoxSizer* ampl = new wxStaticBoxSizer(wxHORIZONTAL,panel,wxT("Amplitude"));


	AmplSlider=new ExprSliderCtrl(panel,ID_AMPL_SLDR,"Depth",LABEL2, VALUE1,SLIDER2);
	AmplSlider->setRange(0.0,1.0);
	ampl->Add(AmplSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	ImpactSlider=new ExprSliderCtrl(panel,ID_IMPACT_SLDR,"Impact",LABEL1, VALUE1,SLIDER2);
	ImpactSlider->setRange(0,1.0);
	ImpactSlider->setValue(0.0);

	ampl->Add(ImpactSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);

	ampl->SetMinSize(wxSize(BOX_WIDTH,LINE_HEIGHT+TABS_BORDER));

	boxSizer->Add(ampl,0,wxALIGN_LEFT|wxALL,0);

    wxStaticBoxSizer* shape = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Noise"));
    
    wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);

	VNoiseSlider=new ExprSliderCtrl(panel,ID_VNOISE_SLDR,"Vertical",LABEL2, VALUE1,SLIDER2);
	VNoiseSlider->setRange(0,1.0);
	hline->Add(VNoiseSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	RNoiseSlider=new ExprSliderCtrl(panel,ID_RNOISE_SLDR,"Radial",LABEL1, VALUE1,SLIDER2);
	RNoiseSlider->setRange(0,1.0);
	hline->Add(RNoiseSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	shape->Add(hline,0,wxALIGN_LEFT|wxALL,0);
	
	hline = new wxBoxSizer(wxHORIZONTAL);
	
	NoiseBiasSlider=new ExprSliderCtrl(panel,ID_NOISE_BIAS_SLDR,"Taper",LABEL2, VALUE1,SLIDER2);
	NoiseBiasSlider->setRange(0,1.0);
	hline->Add(NoiseBiasSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	NoiseBiasMinSlider=new ExprSliderCtrl(panel,ID_NOISE_BIAS_MIN_SLDR,"Bias",LABEL1, VALUE1,SLIDER2);
	hline->Add(NoiseBiasMinSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);
	NoiseBiasMinSlider->setRange(0,0.9);

	shape->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	// noise functions: Edit opens the noise in the noise editor window,
	// Default puts back the built-in function
	hline = new wxBoxSizer(wxHORIZONTAL);
	const char *names[]={"Vertical","Radial"};
	int edit_ids[]={ID_VNOISE_EDIT,ID_RNOISE_EDIT};
	int dflt_ids[]={ID_VNOISE_DEFAULT,ID_RNOISE_DEFAULT};
	for(int i=0;i<2;i++){
		if(i)
			hline->AddSpacer(10);
		wxButton *e=new wxButton(panel,edit_ids[i],wxString(names[i])+" noise..",wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);
		hline->Add(e,0,wxALIGN_LEFT|wxALL,2);
		wxButton *d=new wxButton(panel,dflt_ids[i],"Default",wxDefaultPosition,wxDefaultSize,wxBU_EXACTFIT);
		d->SetToolTip(wxString("Set the ")+names[i]+" noise function back to the default");
		hline->Add(d,0,wxALIGN_LEFT|wxALL,2);
		if(i==0){
			m_vnoise_edit=e;
			m_vnoise_default=d;
		}
		else{
			m_rnoise_edit=e;
			m_rnoise_default=d;
		}
	}
	shape->Add(hline,0,wxALIGN_LEFT|wxALL,0);
	showNoise();

	m_orders->SetToolTip("Number of crater size levels: each level adds smaller\n"
		"craters, Delta times the size of the level before");
	set_tip(DensitySlider,"Fraction of cells that get a crater (0..1); can be an\n"
		"expression to vary crater cover across the planet");
	m_seed->SetToolTip("Random seed: a different ID gives a different set of\n"
		"crater positions and sizes");
	ScaleSlider->slider->SetToolTip("Size of the largest craters (times the factor on the\n"
		"right), relative to the planet radius: a crater's radius is at\n"
		"most half this");
	m_scale_exp->SetToolTip("Size factor for the largest craters");
	set_tip(DeltaSizeSlider,"Size ratio from one level to the next\n"
		"(0.5: each level's craters are half the size)");
	set_tip(AmplSlider,"Overall height scale of the craters: Rise and Drop\n"
		"(Shape tab) are multiplied by this and by each crater's size");
	set_tip(ImpactSlider,"How much newer craters wipe out older ones where they\n"
		"overlap (0: crater shapes just add; 1: a new crater replaces\n"
		"the terrain under it)");
	set_tip(VNoiseSlider,"Amount of vertical noise: roughens crater heights\n"
		"(walls and rim)");
	set_tip(RNoiseSlider,"Amount of radial noise: makes crater outlines and rims\n"
		"irregular instead of circular");
	set_tip(NoiseBiasSlider,"Taper: noise strength toward the crater center, relative\n"
		"to its outer edge (1: the same everywhere; 0: none in the middle)");
	set_tip(NoiseBiasMinSlider,"Bias: how far out (as a fraction of the crater's reach)\n"
		"the noise stays at the Taper level before rising to full\n"
		"strength at the edge");

	shape->SetMinSize(wxSize(BOX_WIDTH,LINE_HEIGHT+TABS_BORDER));
	boxSizer->Add(shape,0,wxALIGN_LEFT|wxALL,0);
}

void VtxCratersFunct::AddShapeTab(wxWindow *panel){
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);

    wxBoxSizer* boxSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(boxSizer, 0, wxALIGN_LEFT|wxALL, 5);

    wxStaticBoxSizer* geometry = new wxStaticBoxSizer(wxVERTICAL,panel,wxT("Geometry"));

    wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);

	RiseSlider=new ExprSliderCtrl(panel,ID_RISE_SLDR,"Rise",LABEL1, VALUE1,SLIDER2);
	RiseSlider->setRange(0.0,10.0);
	hline->Add(RiseSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	DropSlider=new ExprSliderCtrl(panel,ID_DROP_SLDR,"Drop",LABEL1, VALUE1,SLIDER2);
	DropSlider->setRange(0,10.0);
	DropSlider->setValue(0.0);

	hline->Add(DropSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT+TABS_BORDER));

	geometry->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);

	RimSlider=new ExprSliderCtrl(panel,ID_RIM_SLDR,"Rim",LABEL1, VALUE1,SLIDER2);
	RimSlider->setRange(0.0,1.0);
	hline->Add(RimSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	FloorSlider=new ExprSliderCtrl(panel,ID_FLOOR_SLDR,"Floor",LABEL1, VALUE1,SLIDER2);
	FloorSlider->setRange(0,1.0);
	FloorSlider->setValue(0.0);

	hline->Add(FloorSlider->getSizer(),0,wxALIGN_LEFT|wxALL,0);
	hline->SetMinSize(wxSize(LINE_WIDTH,LINE_HEIGHT+TABS_BORDER));

	geometry->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);

	CenterSlider=new ExprSliderCtrl(panel,ID_CNTR_SLDR,"Center",LABEL1, VALUE1,SLIDER2);
	CenterSlider->setRange(0.0,1.0);
	hline->Add(CenterSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	OffsetSlider=new ExprSliderCtrl(panel,ID_BIAS_SLDR,"Offset",LABEL1, VALUE1,SLIDER2);
	OffsetSlider->setRange(-1,1);
	hline->Add(OffsetSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	geometry->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	hline = new wxBoxSizer(wxHORIZONTAL);

	SmoothSlider=new ExprSliderCtrl(panel,ID_SMOOTH_SLDR,"Smooth",LABEL1, VALUE1,SLIDER2);
	SmoothSlider->setRange(0,1);
	SmoothSlider->setValue(0.0);
	hline->Add(SmoothSlider->getSizer(), 0, wxALIGN_LEFT|wxALL,0);

	geometry->Add(hline,0,wxALIGN_LEFT|wxALL,0);

	boxSizer->Add(geometry,0,wxALIGN_LEFT|wxALL,0);

	// radii are fractions of the crater radius; heights scale with Depth
	// (Craters tab) and the crater's size
	set_tip(RiseSlider,"Height of the rim above the surrounding ground\n"
		"(times Depth and the crater's size)");
	set_tip(DropSlider,"Depth of the crater floor below the surrounding ground\n"
		"(times Depth and the crater's size); also sets the central\n"
		"peak's height");
	set_tip(RimSlider,"Radius of the rim crest, as a fraction of the crater radius:\n"
		"the inner wall runs from Floor to here, the outer slope from\n"
		"here to the crater's edge");
	set_tip(FloorSlider,"Radius of the flat floor, as a fraction of the crater radius\n"
		"(must be less than Rim)");
	set_tip(CenterSlider,"Radius of the central peak, as a fraction of the crater\n"
		"radius (0: none). Only larger craters get one");
	set_tip(OffsetSlider,"Reference level for Impact: where craters overlap, the\n"
		"terrain under the newer one is pulled toward the base\n"
		"height plus Offset");
	set_tip(SmoothSlider,"Rounds the crater profile: 0 straight walls; 0.5 the floor\n"
		"and outer edges blend in, the rim crest stays partly sharp;\n"
		"1 no slope breaks at all (radial noise fades on the crest)");
}
void VtxCratersFunct::setFunction(wxString f){
	TNcraters *tc=(TNcraters*)TheScene->parse_node((char*)f.ToAscii());
	if(!tc)
		return;

	// a different (or reloaded) crater: the noise window no longer edits ours
	if(noiseDialog)
		noiseDialog->release(this);

	CraterMgr *mgr=(CraterMgr*)tc->mgr;

	// TNcraters' constructor/applyExpr() already fold the parsed "OFF"
	// ptype option into the generic NodeIF enabled flag - just read it
	// back here to drive the "Enabled" checkbox.
	m_enabled=tc->isEnabled();

	// Extract seed from the expression string directly.
	// Selection 0 = no explicit seed ("--"), selection N = IDN.
	// tc->get_id() can't be trusted here because the TNplacements constructor
	// may auto-assign a place_gid when no IDx is present.
	int id = 0;
	{
		const char *p = strstr(f.ToAscii(), "(");
		if(p){ p++; while(*p==' ') p++;
			if(strncmp(p,"ID",2)==0 && isdigit((unsigned char)p[2]))
				id = atoi(p+2);
		}
	}
	m_seed->SetSelection(id);
	TNarg &args=*((TNarg *)tc->left);
	TNode *a=args[0];

	int levels=mgr->levels;

	if(a){
		a->eval();
		levels=(int)S0.s;
	}
	m_orders->SetSelection(levels-1);
	a=args[1];
	double maxsize=mgr->maxsize;
	if(a){
		a->eval();
		maxsize=S0.s;
	}
	double v=maxsize;
	int i=0;
	double mul=10.0;
	while(v<mul){
		mul/=10;
		i++;
	}
	mul*=10;
	double fm=fmod(v,mul)/mul;
	m_scale_exp->SetSelection(i);
	ScaleSlider->setValue(fm);

	a=args[2];
	if(a)
		DeltaSizeSlider->setValue(a);
	else
		DeltaSizeSlider->setValue(mgr->mult);
	a=args[3];
	if(a)
		DensitySlider->setValue(a);
	else
		DensitySlider->setValue(mgr->density);
	a=args[4];
	if(a)
		AmplSlider->setValue(a);
	else
		AmplSlider->setValue(mgr->ampl);
	a=args[5];
	if(a)
		ImpactSlider->setValue(a);
	else
		ImpactSlider->setValue(mgr->impact);

	// noise: args 6, 7 scale the functions in args 16, 17 (or the defaults).
	// An older file may have a function in arg 6 or 7 itself: treat it as
	// the noise function, with a scale of 1.
	m_rnoise_expr=CraterMgr::defaultRNoiseExpr();
	m_vnoise_expr=CraterMgr::defaultVNoiseExpr();
	a=args[6];
	if(a && a->typeValue()!=ID_CONST){
		m_rnoise_expr=noiseText(a);
		RNoiseSlider->setValue(1.0);
	}
	else if(a)
		RNoiseSlider->setValue(a);
	else
		RNoiseSlider->setValue(1.0);

	a=args[7];
	if(a && a->typeValue()!=ID_CONST){
		m_vnoise_expr=noiseText(a);
		VNoiseSlider->setValue(1.0);
	}
	else if(a)
		VNoiseSlider->setValue(a);
	else
		VNoiseSlider->setValue(1.0);
	// arg 16: smooth, then the noise functions (older files: the noise
	// functions from arg 16 on; the SMOOTH option is smooth 0.5)
	int nfirst=17;
	a=args[16];
	if(a && a->typeValue()!=ID_CONST)
		nfirst=16;
	else if(a)
		SmoothSlider->setValue(a);
	else
		SmoothSlider->setValue((mgr->options & CSMOOTH)?0.5:0.0);
	a=args[nfirst];
	if(a && a->typeValue()!=ID_CONST)
		m_rnoise_expr=noiseText(a);
	a=args[nfirst+1];
	if(a && a->typeValue()!=ID_CONST)
		m_vnoise_expr=noiseText(a);
	showNoise();

	a=args[8];
	if(a)
		RiseSlider->setValue(a);
	else
		RiseSlider->setValue(mgr->rise);
	a=args[9];
	if(a)
		DropSlider->setValue(a);
	else
		DropSlider->setValue(mgr->drop);
	a=args[10];
	if(a)
		RimSlider->setValue(a);
	else
		RimSlider->setValue(mgr->rim);
	a=args[11];
	if(a)
		FloorSlider->setValue(a);
	else
		FloorSlider->setValue(mgr->flr);
	a=args[12];
	if(a)
		CenterSlider->setValue(a);
	else
		CenterSlider->setValue(mgr->ctr);
	a=args[13];
	if(a)
		OffsetSlider->setValue(a);
	else
		OffsetSlider->setValue(mgr->offset);
	a=args[14];
	if(a)
		NoiseBiasSlider->setValue(a);
	else
		NoiseBiasSlider->setValue(mgr->noise_bias);
	a=args[15];
	if(a)
		NoiseBiasMinSlider->setValue(a);
	else
		NoiseBiasMinSlider->setValue(mgr->noise_bias_min);

	delete tc;


}

void VtxCratersFunct::getFunction(){
	char buff[256];
	wxString s="craters(";
	int pid=m_seed->GetSelection();
	// ptype grammar: PTYPE | ID | ptype '|' PTYPE - so a seed ID and the
	// "OFF" flag (see Placements.h) can combine as "ID3|OFF". Only emit
	// this ptype prefix at all when there's a seed and/or we're disabled;
	// otherwise fall back to the original ptype-less production.
	wxString opts;
	if(pid>0){
		sprintf(buff,"ID%d",pid);
		opts+=wxString(buff);
	}
	if(!m_enabled)
		opts+=wxString(opts.IsEmpty()?"":"|")+"OFF";
	if(!opts.IsEmpty())
		s+=opts+",";
	int orders = m_orders->GetSelection();
	sprintf(buff,"%d",orders+1);
	s+=wxString(buff)+",";

	double f=ScaleSlider->getValue();
	int multiplier=-m_scale_exp->GetSelection()+2;
	double m=pow(10.0,multiplier);

	sprintf(buff,"%g",f*m);
	wxString str(buff);

	s+=str+",";

	s+=DeltaSizeSlider->getText()+",";
	s+=DensitySlider->getText()+",";
	s+=AmplSlider->getText()+",";
	s+=ImpactSlider->getText()+",";
	str=RNoiseSlider->getText();
	if(!str.IsEmpty() && !str.IsSameAs("1.0"))
		s+=str;
	else
		s+="1.0";
	s+=",";
	str=VNoiseSlider->getText();
	if(!str.IsEmpty() && !str.IsSameAs("1.0"))
		s+=str;
	else
		s+="1.0";

	s+=",";
	s+=RiseSlider->getText()+",";
	s+=DropSlider->getText()+",";
	s+=RimSlider->getText()+",";
	s+=FloorSlider->getText()+",";
	s+=CenterSlider->getText()+",";
	s+=OffsetSlider->getText()+",";
	s+=NoiseBiasSlider->getText()+",";
	s+=NoiseBiasMinSlider->getText();

	// smooth (arg 16, always a number so it can't be read as a noise
	// function), then the noise functions, each only when needed
	bool nexpr=m_rnoise_expr!=CraterMgr::defaultRNoiseExpr() || m_vnoise_expr!=CraterMgr::defaultVNoiseExpr();
	double sm=SmoothSlider->getValue();
	if(sm>0 || nexpr){
		sprintf(buff,"%g",sm);
		s+=","+wxString(buff);
	}
	if(nexpr)
		s+=","+m_rnoise_expr+","+m_vnoise_expr;

	s+=")";
	//cout << s << endl;

	functDialog->getFunct(s);
	PlacementMgr::free_htable();
}

//-------------------------------------------------------------
// VtxCratersFunct::noiseText() expression text of an argument
//-------------------------------------------------------------
wxString VtxCratersFunct::noiseText(TNode *n){
	char buff[4096]="";
	n->valueString(buff);
	return wxString(buff);
}

//-------------------------------------------------------------
// VtxCratersFunct::showNoise() Default buttons are active only for a
// changed function; Edit buttons show the current function as a tooltip
//-------------------------------------------------------------
void VtxCratersFunct::showNoise(){
	if(!m_rnoise_edit)
		return;
	bool rdef=m_rnoise_expr==CraterMgr::defaultRNoiseExpr();
	bool vdef=m_vnoise_expr==CraterMgr::defaultVNoiseExpr();
	m_rnoise_default->Enable(!rdef);
	m_vnoise_default->Enable(!vdef);
	m_rnoise_edit->SetToolTip("Edit the radial noise function"+wxString(rdef?" (default)":"")+":\n"+m_rnoise_expr);
	m_vnoise_edit->SetToolTip("Edit the vertical noise function"+wxString(vdef?" (default)":"")+":\n"+m_vnoise_expr);
}

//-------------------------------------------------------------
// VtxCratersFunct::editNoise() open a noise function in the noise editor
// window; its changes come back through setNestedFunction()
//-------------------------------------------------------------
void VtxCratersFunct::editNoise(int which){
	wxString title=which?"Crater radial noise":"Crater vertical noise";
	wxString &expr=which?m_rnoise_expr:m_vnoise_expr;
	if(!noiseDialog || !noiseDialog->editFor(this,which,title,expr))
		wxMessageBox("This noise function can't be opened in the noise editor:\n\n"+expr,
			title,wxOK|wxICON_WARNING,this);
}

//-------------------------------------------------------------
// VtxCratersFunct::setNestedFunction() a change from the noise editor
//-------------------------------------------------------------
void VtxCratersFunct::setNestedFunction(int which, wxString value){
	if(which)
		m_rnoise_expr=value;
	else
		m_vnoise_expr=value;
	showNoise();
	getFunction();
}

//-------------------------------------------------------------
// VtxCratersFunct::defaultNoise() put back a built-in noise function
//-------------------------------------------------------------
void VtxCratersFunct::defaultNoise(int which){
	wxString &expr=which?m_rnoise_expr:m_vnoise_expr;
	wxString dflt=which?CraterMgr::defaultRNoiseExpr():CraterMgr::defaultVNoiseExpr();
	if(expr==dflt)
		return;
	if(noiseDialog)
		noiseDialog->release(this);   // it would show the old function
	expr=dflt;
	showNoise();
	getFunction();
}
