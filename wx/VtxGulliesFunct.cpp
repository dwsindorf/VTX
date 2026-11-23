#include "VtxGulliesFunct.h"
#include "VtxFunctDialog.h"
#include "Erode.h"

//########################### VtxGulliesFunct Class ########################
// Function Editor page for gullies(start,levels,depth,density,branch,atten,
// delf,bias,shape)expr: branching gullies carved into the expression after it
// (TNgullies, Erode.cpp)

#define VALUE1 60

IMPLEMENT_CLASS(VtxGulliesFunct, wxNotebook)

BEGIN_EVENT_TABLE(VtxGulliesFunct, wxNotebook)
SET_SLIDER_EVENTS(GFUNCT_SCALE,  VtxGulliesFunct, Scale)
SET_SLIDER_EVENTS(GFUNCT_ORD,    VtxGulliesFunct, Orders)
SET_SLIDER_EVENTS(GFUNCT_DEPTH,  VtxGulliesFunct, Depth)
SET_SLIDER_EVENTS(GFUNCT_SLOPE,  VtxGulliesFunct, Slope)
SET_SLIDER_EVENTS(GFUNCT_BRANCH, VtxGulliesFunct, Branch)
SET_SLIDER_EVENTS(GFUNCT_GAIN,   VtxGulliesFunct, Gain)
SET_SLIDER_EVENTS(GFUNCT_LAC,    VtxGulliesFunct, Lac)
SET_SLIDER_EVENTS(GFUNCT_BIAS,   VtxGulliesFunct, Bias)
SET_SLIDER_EVENTS(GFUNCT_SHAPE,  VtxGulliesFunct, Shape)
END_EVENT_TABLE()

// defaults (as TNgullies::eval)
static const double dflt[9]={10,4,0.03,1.5,1,1,2,0,1};

VtxGulliesFunct::VtxGulliesFunct(wxWindow* parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style, const wxString& name)
        : VtxFunctMgr(parent, id, pos, size, style, name)
{
    ScaleSlider=OrdersSlider=DepthSlider=SlopeSlider=0;
    BranchSlider=GainSlider=LacSlider=BiasSlider=ShapeSlider=0;
    m_enabled=true;
    Create(parent, id, pos, size, style, name);
}

bool VtxGulliesFunct::Create(wxWindow* parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style, const wxString& name)
{
    if (!VtxFunctMgr::Create(parent, id, pos, size, style, name)) return false;
    wxNotebookPage *page = new wxPanel(this, wxID_ANY);
    AddControlsTab(page);
    AddPage(page, wxT("Gullies"), true);
    Show(false);
    return true;
}

static ExprSliderCtrl *add_slider(wxWindow *panel, wxBoxSizer *row, int id,
        const char *label, double mn, double mx, double v, const char *tip)
{
    ExprSliderCtrl *s = new ExprSliderCtrl(panel, id, label, LABEL2, VALUE1, SLIDER2);
    s->setRange(mn, mx);
    s->setValue(v);
    s->slider->SetToolTip(tip);
    row->Add(s->getSizer(), 0, wxALIGN_LEFT|wxALL, 0);
    return s;
}

void VtxGulliesFunct::AddControlsTab(wxWindow *panel)
{
    wxBoxSizer *topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(boxSizer, 0, wxALIGN_LEFT|wxALL, 5);

    // ── Orders (named as in the noise panel) ──────────────────
    wxBoxSizer *oct_box = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Orders"));
    wxBoxSizer *row1 = new wxBoxSizer(wxHORIZONTAL);
    ScaleSlider = add_slider(panel, row1, ID_GFUNCT_SCALE_SLDR, "Start", 2, 20, dflt[0],
        "Size of the largest gullies: 2^Start cells across the planet\n"
        "(as noise Start: larger is smaller gullies)");
    OrdersSlider = add_slider(panel, row1, ID_GFUNCT_ORD_SLDR, "Levels", 0, 8, dflt[1],
        "Number of octaves of gullies (branching needs 2 or more;\n"
        "the finest fade out with distance)");
    oct_box->Add(row1, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row2 = new wxBoxSizer(wxHORIZONTAL);
    GainSlider = add_slider(panel, row2, ID_GFUNCT_GAIN_SLDR, "Atten", 0, 1, dflt[5],
        "Depth falloff per octave, as noise Atten: each octave is\n"
        "DelF^-Atten as deep as the one before (0: all equal)");
    LacSlider = add_slider(panel, row2, ID_GFUNCT_LAC_SLDR, "DelF", 1.1, 4, dflt[6],
        "Frequency step between octaves (2: each half the size)");
    oct_box->Add(row2, 0, wxALIGN_LEFT|wxALL, 0);
    boxSizer->Add(oct_box, 0, wxALIGN_LEFT|wxALL, 0);

    // ── Properties ────────────────────────────────────────────
    wxBoxSizer *gully_box = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Properties"));
    wxBoxSizer *row3 = new wxBoxSizer(wxHORIZONTAL);
    DepthSlider = add_slider(panel, row3, ID_GFUNCT_DEPTH_SLDR, "Depth", 0, 1, dflt[2],
        "Maximum depth of the gullies, in the units of the expression\n"
        "they cut into");
    SlopeSlider = add_slider(panel, row3, ID_GFUNCT_SLOPE_SLDR, "Density", 0.1, 4, dflt[3],
        "Gullies per cell on steep ground; fewer on gentle slopes\n"
        "and none on flat ground");
    gully_box->Add(row3, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row4 = new wxBoxSizer(wxHORIZONTAL);
    BranchSlider = add_slider(panel, row4, ID_GFUNCT_BRANCH_SLDR, "Twist", 0, 4, dflt[4],
        "How much the finer gullies run down the walls of the coarser\n"
        "ones (0: all straight downhill; large: twisted)");
    BiasSlider = add_slider(panel, row4, ID_GFUNCT_BIAS_SLDR, "Bias", 0, 1, dflt[7],
        "Slope bias: gullies are half depth where the ground rises Bias\n"
        "gully depths across a cell, and fade out on flatter ground\n"
        "(0: no bias)");
    gully_box->Add(row4, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row5 = new wxBoxSizer(wxHORIZONTAL);
    ShapeSlider = add_slider(panel, row5, ID_GFUNCT_SHAPE_SLDR, "Shape", 0.2, 4, dflt[8],
        "Cross section: >1 narrow gullies between rounded ridges,\n"
        "<1 wide gullies meeting at sharp crests (1: unchanged)");
    gully_box->Add(row5, 0, wxALIGN_LEFT|wxALL, 0);
    boxSizer->Add(gully_box, 0, wxALIGN_LEFT|wxALL, 0);
}

void VtxGulliesFunct::setFunction(wxString f)
{
    TNgullies *tc = (TNgullies*)TheScene->parse_node(f.ToAscii());
    if (!tc) return;
    m_enabled = tc->isEnabled();
    TNarg &args = *((TNarg*)tc->left);
    ExprSliderCtrl *s[9]={ScaleSlider,OrdersSlider,DepthSlider,SlopeSlider,
                          BranchSlider,GainSlider,LacSlider,BiasSlider,ShapeSlider};
    for(int i=0;i<9;i++){
        TNode *a=args[i];
        if(a) s[i]->setValue(a); else s[i]->setValue(dflt[i]);
    }
    delete tc;
}

void VtxGulliesFunct::getFunction()
{
    wxString s = "gullies(";
    if (!m_enabled) s += "DISABLE,";
    s += ScaleSlider->getText()  + ",";
    s += OrdersSlider->getText() + ",";
    s += DepthSlider->getText()  + ",";
    s += SlopeSlider->getText()  + ",";
    s += BranchSlider->getText() + ",";
    s += GainSlider->getText()   + ",";
    s += LacSlider->getText()    + ",";
    s += BiasSlider->getText()   + ",";
    s += ShapeSlider->getText();
    s += ")";
    functDialog->getFunct(s);
}
