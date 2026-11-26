#include "VtxGulliesTabs.h"
#include "VtxFunctDialog.h"
#include "Erode.h"

//########################### VtxGulliesTabs Class ########################
// Scene tree page for a Gullies object (see VtxGulliesTabs.h)

#define VALUE1 60

IMPLEMENT_CLASS(VtxGulliesTabs, wxNotebook)

BEGIN_EVENT_TABLE(VtxGulliesTabs, wxNotebook)
SET_SLIDER_EVENTS(GTABS_SCALE,  VtxGulliesTabs, Scale)
SET_SLIDER_EVENTS(GTABS_ORD,    VtxGulliesTabs, Orders)
SET_SLIDER_EVENTS(GTABS_DEPTH,  VtxGulliesTabs, Depth)
SET_SLIDER_EVENTS(GTABS_SLOPE,  VtxGulliesTabs, Slope)
SET_SLIDER_EVENTS(GTABS_BRANCH, VtxGulliesTabs, Branch)
SET_SLIDER_EVENTS(GTABS_GAIN,   VtxGulliesTabs, Gain)
SET_SLIDER_EVENTS(GTABS_LAC,    VtxGulliesTabs, Lac)
SET_SLIDER_EVENTS(GTABS_BIAS,   VtxGulliesTabs, Bias)
SET_SLIDER_EVENTS(GTABS_SHAPE,  VtxGulliesTabs, Shape)
SET_SLIDER_EVENTS(GTABS_BAL,    VtxGulliesTabs, Balance)
SET_SLIDER_EVENTS(GTABS_SPC,    VtxGulliesTabs, Spacing)
SET_SLIDER_EVENTS(GTABS_SKEW,   VtxGulliesTabs, Skew)
EVT_CHECKBOX(ID_GTABS_SCALE_CHK, VtxGulliesTabs::OnScaleEvent)
EVT_CHECKBOX(ID_GTABS_FAST_CHK, VtxGulliesTabs::OnFastEvent)
EVT_MENU(ID_GTABS_DELETE, VtxGulliesTabs::OnDelete)
EVT_MENU(ID_GTABS_ENABLE, VtxGulliesTabs::OnEnable)
EVT_UPDATE_UI(ID_GTABS_ENABLE, VtxGulliesTabs::OnUpdateEnable)
END_EVENT_TABLE()

// defaults for missing arguments (as TNgullies::eval)
static const double dflt[12]={10,4,0.03,1.5,1,0.25,2,0,1,0,0,0};

VtxGulliesTabs::VtxGulliesTabs(wxWindow* parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style, const wxString& name)
        : VtxTabsMgr(parent, id, pos, size, style, name)
{
    ScaleSlider=OrdersSlider=DepthSlider=SlopeSlider=0;
    BranchSlider=GainSlider=LacSlider=BiasSlider=ShapeSlider=BalanceSlider=SpacingSlider=SkewSlider=0;
    m_scale=m_fast=0;
    Create(parent, id, pos, size, style, name);
}

bool VtxGulliesTabs::Create(wxWindow* parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style, const wxString& name)
{
    if (!VtxTabsMgr::Create(parent, id, pos, size, style, name)) return false;
    wxNotebookPage *page = new wxPanel(this, wxID_ANY);
    AddControlsTab(page);
    AddPage(page, wxT("Gullies"), true);
    Show(false);
    return true;
}

int VtxGulliesTabs::showMenu(bool expanded)
{
    menu_action = TABS_NONE;
    wxMenu menu;
    menu.AppendCheckItem(ID_GTABS_ENABLE, wxT("Enable"));
    menu.AppendSeparator();
    menu.Append(ID_GTABS_DELETE, wxT("Delete"));
    PopupMenu(&menu);
    return menu_action;
}

void VtxGulliesTabs::updateControls()
{
    if (update_needed) getObjAttributes();
}

static ExprSliderCtrl *add_slider(wxWindow *panel, wxBoxSizer *row, int id,
        const char *label, double mn, double mx, double v, const char *tip)
{
    ExprSliderCtrl *s = new ExprSliderCtrl(panel, id, label, LABEL2, VALUE1, SLIDER2);
    s->setRange(mn, mx);
    s->setValue(v);
    s->slider->SetToolTip(tip);
    if (s->label) s->label->SetToolTip(tip);
    row->Add(s->getSizer(), 0, wxALIGN_LEFT|wxALL, 0);
    return s;
}

void VtxGulliesTabs::AddControlsTab(wxWindow *panel)
{
    wxBoxSizer *topSizer = new wxBoxSizer(wxVERTICAL);
    panel->SetSizer(topSizer);
    wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(boxSizer, 0, wxALIGN_LEFT|wxALL, 5);

    // ── Orders (named as in the noise panel) ──────────────────
    wxBoxSizer *oct_box = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Orders"));
    wxBoxSizer *row1 = new wxBoxSizer(wxHORIZONTAL);
    ScaleSlider = add_slider(panel, row1, ID_GTABS_SCALE_SLDR, "Start", 2, 20, dflt[0],
        "Size of the largest gullies: 2^Start cells across the planet\n"
        "(as noise Start: larger is smaller gullies)");
    OrdersSlider = add_slider(panel, row1, ID_GTABS_ORD_SLDR, "Levels", 0, 8, dflt[1],
        "Number of octaves of gullies (branching needs 2 or more;\n"
        "the finest fade out with distance)");
    oct_box->Add(row1, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row2 = new wxBoxSizer(wxHORIZONTAL);
    GainSlider = add_slider(panel, row2, ID_GTABS_GAIN_SLDR, "Atten", 0, 1, dflt[5],
        "Depth falloff per octave, as noise Atten: each octave is\n"
        "DelF^-Atten as deep as the one before (0: all equal)");
    LacSlider = add_slider(panel, row2, ID_GTABS_LAC_SLDR, "DelF", 1.1, 4, dflt[6],
        "Frequency step between octaves (2: each half the size)");
    oct_box->Add(row2, 0, wxALIGN_LEFT|wxALL, 0);
    boxSizer->Add(oct_box, 0, wxALIGN_LEFT|wxALL, 0);

    // ── Properties ────────────────────────────────────────────
    wxBoxSizer *gully_box = new wxStaticBoxSizer(wxVERTICAL, panel, wxT("Properties"));
    wxBoxSizer *row3 = new wxBoxSizer(wxHORIZONTAL);
    DepthSlider = add_slider(panel, row3, ID_GTABS_DEPTH_SLDR, "Depth", 0, 20, dflt[2],
        "Maximum depth of the gullies, in the units of the terrain\n"
        "they cut into (with Scale: in tenths of a gully cell across)");
    SlopeSlider = add_slider(panel, row3, ID_GTABS_SLOPE_SLDR, "Density", 0.1, 4, dflt[3],
        "Gullies per cell on steep ground; fewer on gentle slopes\n"
        "and none on flat ground");
    gully_box->Add(row3, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row4 = new wxBoxSizer(wxHORIZONTAL);
    BranchSlider = add_slider(panel, row4, ID_GTABS_BRANCH_SLDR, "Twist", 0, 4, dflt[4],
        "How much the finer gullies run down the walls of the coarser\n"
        "ones (0: all straight downhill; large: twisted)");
    BiasSlider = add_slider(panel, row4, ID_GTABS_BIAS_SLDR, "Bias", 0, 1, dflt[7],
        "Slope bias: gullies are half depth where the ground rises Bias\n"
        "gully depths across a cell, and fade out on flatter ground\n"
        "(0: no bias)");
    gully_box->Add(row4, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row5 = new wxBoxSizer(wxHORIZONTAL);
    ShapeSlider = add_slider(panel, row5, ID_GTABS_SHAPE_SLDR, "Shape", 0.2, 4, dflt[8],
        "Cross section exponent (0.2 to 4; 1 is the plain profile):\n"
        "above 1, narrow gullies between rounded ridges;\n"
        "below 1, wide gullies meeting at sharp crests");
    BalanceSlider = add_slider(panel, row5, ID_GTABS_BAL_SLDR, "Balance", 0, 1, dflt[9],
        "0: gullies only cut down, so slopes sink and leave a moat\n"
        "where they meet flat ground; 1: the ridges between gullies\n"
        "rise as much as the gullies sink, so slopes keep their height");
    gully_box->Add(row5, 0, wxALIGN_LEFT|wxALL, 0);

    wxBoxSizer *row6 = new wxBoxSizer(wxHORIZONTAL);
    SpacingSlider = add_slider(panel, row6, ID_GTABS_SPC_SLDR, "Spacing", 0, 1, dflt[10],
        "0: the same gully spacing on all slopes (gentle slopes get\n"
        "shallower gullies); 1: gentle slopes also get fewer, wider\n"
        "gullies (the first version's look)");
    SkewSlider = add_slider(panel, row6, ID_GTABS_SKEW_SLDR, "Skew", -1, 1, dflt[11],
        "Lean of the gullies, as in the first version (1: as much):\n"
        "gullies on both sides of a valley lean the same way and\n"
        "valley floors stay cut (0: straight down the slope;\n"
        "negative: lean the opposite way)");
    gully_box->Add(row6, 0, wxALIGN_LEFT|wxALL, 0);

    m_scale = new wxCheckBox(panel, ID_GTABS_SCALE_CHK, "Scale");
    m_scale->SetToolTip("Depth relative to the gully size (1: a tenth of a cell\n"
        "across), so the same Depth looks the same at any Start and\n"
        "Bias and Density don't change with Depth (as noise Scale)");
    m_fast = new wxCheckBox(panel, ID_GTABS_FAST_CHK, "Fast");
    m_fast->SetToolTip("Faster builds over craters (up to 3x): the slope that steers\n"
        "the gullies ignores the craters' noise, so they follow each\n"
        "crater's plain shape. On strongly noisy craters the gullies\n"
        "run differently (the cut terrain keeps its noise)");
    wxBoxSizer *row7 = new wxBoxSizer(wxHORIZONTAL);
    row7->Add(m_scale, 0, wxALIGN_LEFT|wxALL, 4);
    row7->Add(m_fast, 0, wxALIGN_LEFT|wxALL, 4);
    gully_box->Add(row7, 0, wxALIGN_LEFT|wxALL, 0);
    boxSizer->Add(gully_box, 0, wxALIGN_LEFT|wxALL, 0);
}

// Depth slider range: in tenths of a cell with Scale, else terrain units
void VtxGulliesTabs::setDepthRange()
{
    DepthSlider->setRange(0, m_scale->GetValue()?4:20);
    DepthSlider->setSliderFromValue();   // keeps the text (maybe an expr)
}

void VtxGulliesTabs::getObjAttributes()
{
    if (!update_needed) return;
    TNgullies *tc = object();
    m_scale->SetValue((tc->options & SCALE)!=0);
    m_fast->SetValue((tc->options & FAST)!=0);
    setDepthRange();
    TNarg &args = *((TNarg*)tc->left);
    ExprSliderCtrl *s[12]={ScaleSlider,OrdersSlider,DepthSlider,SlopeSlider,
                           BranchSlider,GainSlider,LacSlider,BiasSlider,ShapeSlider,
                           BalanceSlider,SpacingSlider,SkewSlider};
    for(int i=0;i<12;i++){
        TNode *a=args[i];
        if(a) s[i]->setValue(a); else s[i]->setValue(dflt[i]);
    }
    update_needed = false;
}

void VtxGulliesTabs::setObjAttributes()
{
    TNgullies *tnode = object();
    wxString s = "gullies(";
    // DISABLE keeps the tree's Enable state through applyExpr()
    wxString opts;
    if (!tnode->isEnabled()) opts += "DISABLE|";
    if (m_scale->GetValue()) opts += "SCALE|";
    if (m_fast->GetValue()) opts += "FAST|";
    if (!opts.IsEmpty()) s += opts.Left(opts.Length()-1) + ",";
    s += ScaleSlider->getText()   + ",";
    s += OrdersSlider->getText()  + ",";
    s += DepthSlider->getText()   + ",";
    s += SlopeSlider->getText()   + ",";
    s += BranchSlider->getText()  + ",";
    s += GainSlider->getText()    + ",";
    s += LacSlider->getText()     + ",";
    s += BiasSlider->getText()    + ",";
    s += ShapeSlider->getText()   + ",";
    s += BalanceSlider->getText() + ",";
    s += SpacingSlider->getText() + ",";
    s += SkewSlider->getText();
    s += ")";

    tnode->setExpr((char*)s.ToAscii());
    update_needed = false;
    tnode->applyExpr();
    TheView->set_changed_detail();
    TheScene->rebuild_all();
}
