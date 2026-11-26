#ifndef GULLIES_FUNCT_H_
#define GULLIES_FUNCT_H_

#include "VtxFunctMgr.h"
#include "VtxControls.h"
#include "Erode.h"

// Function Editor page for gullies(start,levels,depth,density,branch,atten,
// delf,bias,shape,balance,spacing,skew)expr (TNgullies, Erode.h)
enum {
    ID_GFUNCT_SCALE_SLDR,  ID_GFUNCT_SCALE_TEXT,
    ID_GFUNCT_ORD_SLDR,    ID_GFUNCT_ORD_TEXT,
    ID_GFUNCT_DEPTH_SLDR,  ID_GFUNCT_DEPTH_TEXT,
    ID_GFUNCT_SLOPE_SLDR,  ID_GFUNCT_SLOPE_TEXT,
    ID_GFUNCT_BRANCH_SLDR, ID_GFUNCT_BRANCH_TEXT,
    ID_GFUNCT_GAIN_SLDR,   ID_GFUNCT_GAIN_TEXT,
    ID_GFUNCT_LAC_SLDR,    ID_GFUNCT_LAC_TEXT,
    ID_GFUNCT_BIAS_SLDR,   ID_GFUNCT_BIAS_TEXT,
    ID_GFUNCT_SHAPE_SLDR,  ID_GFUNCT_SHAPE_TEXT,
    ID_GFUNCT_BAL_SLDR,    ID_GFUNCT_BAL_TEXT,
    ID_GFUNCT_SPC_SLDR,    ID_GFUNCT_SPC_TEXT,
    ID_GFUNCT_SKEW_SLDR,   ID_GFUNCT_SKEW_TEXT,
    ID_GFUNCT_SCALE_CHK,
    ID_GFUNCT_FAST_CHK,
};

class VtxGulliesFunct : public VtxFunctMgr
{
    DECLARE_CLASS(VtxGulliesFunct)

    void AddControlsTab(wxWindow *panel);

    bool m_enabled;   // the dialog's "Enabled" checkbox (DISABLE option)
    wxCheckBox *m_scale;   // SCALE option: depth relative to cell size
    wxCheckBox *m_fast;    // FAST option: cheaper slope samples

    void setDepthRange();
    void OnScaleEvent(wxCommandEvent& event){ setDepthRange(); getFunction();}
    void OnFastEvent(wxCommandEvent& event){ getFunction();}

public:
    ExprSliderCtrl *ScaleSlider;
    ExprSliderCtrl *OrdersSlider;
    ExprSliderCtrl *DepthSlider;
    ExprSliderCtrl *SlopeSlider;
    ExprSliderCtrl *BranchSlider;
    ExprSliderCtrl *GainSlider;
    ExprSliderCtrl *LacSlider;
    ExprSliderCtrl *BiasSlider;
    ExprSliderCtrl *ShapeSlider;
    ExprSliderCtrl *BalanceSlider;
    ExprSliderCtrl *SpacingSlider;
    ExprSliderCtrl *SkewSlider;

    VtxGulliesFunct(wxWindow* parent, wxWindowID id,
        const wxPoint& pos  = wxDefaultPosition,
        const wxSize&  size = wxDefaultSize,
        long style = 0,
        const wxString& name = wxNotebookNameStr);

    bool Create(wxWindow* parent, wxWindowID id,
        const wxPoint& pos  = wxDefaultPosition,
        const wxSize&  size = wxDefaultSize,
        long style = 0,
        const wxString& name = wxNotebookNameStr);

    void setFunction(wxString f) override;
    void getFunction() override;

    bool isEnabled() override { return m_enabled;}
    void setEnabled(bool b) override { m_enabled=b;}

    DEFINE_SLIDER_EVENTS(Scale)
    DEFINE_SLIDER_EVENTS(Orders)
    DEFINE_SLIDER_EVENTS(Depth)
    DEFINE_SLIDER_EVENTS(Slope)
    DEFINE_SLIDER_EVENTS(Branch)
    DEFINE_SLIDER_EVENTS(Gain)
    DEFINE_SLIDER_EVENTS(Lac)
    DEFINE_SLIDER_EVENTS(Bias)
    DEFINE_SLIDER_EVENTS(Shape)
    DEFINE_SLIDER_EVENTS(Balance)
    DEFINE_SLIDER_EVENTS(Spacing)
    DEFINE_SLIDER_EVENTS(Skew)

    DECLARE_EVENT_TABLE()
};

#endif
