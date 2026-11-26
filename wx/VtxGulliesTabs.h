#ifndef VTX_GULLIES_TABS_H_
#define VTX_GULLIES_TABS_H_

#include "VtxTabsMgr.h"
#include "VtxControls.h"
#include "Erode.h"

// Scene tree page for a Gullies object: gullies(...) at the head of a
// surface's terrain chain, carving everything after it (as Fractal and
// Erode do), height-map textures included. Same controls as the
// Function Editor page (VtxGulliesFunct).
enum {
    ID_GTABS_DELETE, ID_GTABS_ENABLE,
    ID_GTABS_SCALE_SLDR,  ID_GTABS_SCALE_TEXT,
    ID_GTABS_ORD_SLDR,    ID_GTABS_ORD_TEXT,
    ID_GTABS_DEPTH_SLDR,  ID_GTABS_DEPTH_TEXT,
    ID_GTABS_SLOPE_SLDR,  ID_GTABS_SLOPE_TEXT,
    ID_GTABS_BRANCH_SLDR, ID_GTABS_BRANCH_TEXT,
    ID_GTABS_GAIN_SLDR,   ID_GTABS_GAIN_TEXT,
    ID_GTABS_LAC_SLDR,    ID_GTABS_LAC_TEXT,
    ID_GTABS_BIAS_SLDR,   ID_GTABS_BIAS_TEXT,
    ID_GTABS_SHAPE_SLDR,  ID_GTABS_SHAPE_TEXT,
    ID_GTABS_BAL_SLDR,    ID_GTABS_BAL_TEXT,
    ID_GTABS_SPC_SLDR,    ID_GTABS_SPC_TEXT,
    ID_GTABS_SKEW_SLDR,   ID_GTABS_SKEW_TEXT,
    ID_GTABS_SCALE_CHK,
    ID_GTABS_FAST_CHK,
};

class VtxGulliesTabs : public VtxTabsMgr
{
    DECLARE_CLASS(VtxGulliesTabs)

    void AddControlsTab(wxWindow *panel);
    void setDepthRange();

    wxCheckBox *m_scale;   // SCALE option: depth relative to cell size
    wxCheckBox *m_fast;    // FAST option: cheaper slope samples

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

    VtxGulliesTabs(wxWindow* parent, wxWindowID id,
        const wxPoint& pos  = wxDefaultPosition,
        const wxSize&  size = wxDefaultSize,
        long style = 0,
        const wxString& name = wxNotebookNameStr);

    bool Create(wxWindow* parent, wxWindowID id,
        const wxPoint& pos  = wxDefaultPosition,
        const wxSize&  size = wxDefaultSize,
        long style = 0,
        const wxString& name = wxNotebookNameStr);

    TNgullies *object() { return (TNgullies*)object_node->node; }

    int  showMenu(bool expanded) override;
    void updateControls() override;
    void getObjAttributes() override;
    void setObjAttributes() override;

    void OnScaleEvent(wxCommandEvent&) { setDepthRange(); setObjAttributes(); }
    void OnFastEvent(wxCommandEvent&) { setObjAttributes(); }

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
