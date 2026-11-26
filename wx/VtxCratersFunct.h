#ifndef CRATERS_FUNCT_H_
#define CRATERS_FUNCT_H_

#include "VtxFunctMgr.h"
#include "VtxExprEdit.h"

class VtxCratersFunct : public VtxFunctMgr
{
	DECLARE_CLASS(VtxCratersFunct)
protected:
	void AddCratersTab(wxWindow *panel);
	void AddShapeTab(wxWindow *panel);
	SliderCtrl *ScaleSlider;
	ExprSliderCtrl *DeltaSizeSlider;
	ExprSliderCtrl *DensitySlider;
	ExprSliderCtrl *ImpactSlider;
	ExprSliderCtrl *AmplSlider;
	ExprSliderCtrl *DropSlider;
	ExprSliderCtrl *RiseSlider;
	ExprSliderCtrl *RimSlider;
	ExprSliderCtrl *FloorSlider;
	ExprSliderCtrl *CenterSlider;
	ExprSliderCtrl *OffsetSlider;

	ExprSliderCtrl *VNoiseSlider;
	ExprSliderCtrl *RNoiseSlider;
	ExprSliderCtrl *NoiseBiasSlider;
	ExprSliderCtrl *NoiseBiasMinSlider;
	
	// radial and vertical noise functions (craters args 16, 17)
	wxString m_rnoise_expr;
	wxString m_vnoise_expr;
	wxButton *m_rnoise_edit, *m_rnoise_default;
	wxButton *m_vnoise_edit, *m_vnoise_default;
	void showNoise();
	void editNoise(int which);
	void defaultNoise(int which);
	static wxString noiseText(TNode *n);

	wxChoice *m_scale_exp;
	wxChoice *m_orders;
	wxChoice *m_seed;
	ExprSliderCtrl *SmoothSlider;   // profile rounding (arg 16, Shape tab)

	// backs the shared "Enabled" checkbox in VtxFunctDialog (see
	// isEnabled()/setEnabled() below); reflects/drives TNcraters' NodeIF
	// enabled flag via the parsed "OFF" ptype option.
	bool m_enabled;

public:
	VtxCratersFunct(wxWindow* parent,
			wxWindowID id,
			const wxPoint& pos = wxDefaultPosition,
			const wxSize& size = wxDefaultSize,
			long style = 0,
			const wxString& name = wxNotebookNameStr);

	bool Create(wxWindow* parent,
				wxWindowID id,
				const wxPoint& pos = wxDefaultPosition,
				const wxSize& size = wxDefaultSize,
				long style = 0,
				const wxString& name = wxNotebookNameStr);

	~VtxCratersFunct(){
		delete ScaleSlider;
		delete DeltaSizeSlider;
		delete DensitySlider;
		delete ImpactSlider;
		delete AmplSlider;
		delete DropSlider;
		delete RiseSlider;
		delete RimSlider;
		delete FloorSlider;
		delete CenterSlider;
		delete VNoiseSlider;
		delete RNoiseSlider;
		delete NoiseBiasSlider;
		delete NoiseBiasMinSlider;
		delete SmoothSlider;
	}
	DEFINE_SLIDER_EVENTS(Scale)
	DEFINE_SLIDER_EVENTS(Density)
	DEFINE_SLIDER_EVENTS(DeltaSize)
	DEFINE_SLIDER_EVENTS(Impact)
	DEFINE_SLIDER_EVENTS(Ampl)
	DEFINE_SLIDER_EVENTS(Drop)
	DEFINE_SLIDER_EVENTS(Rise)
	DEFINE_SLIDER_EVENTS(Rim)
	DEFINE_SLIDER_EVENTS(Floor)
	DEFINE_SLIDER_EVENTS(Center)
	DEFINE_SLIDER_EVENTS(RNoise)
	DEFINE_SLIDER_EVENTS(VNoise)
	DEFINE_SLIDER_EVENTS(Offset)
	DEFINE_SLIDER_EVENTS(NoiseBias)
	DEFINE_SLIDER_EVENTS(NoiseBiasMin)
	DEFINE_SLIDER_EVENTS(Smooth)

    void OnChangeEvent(wxCommandEvent& event){
    	getFunction();
    }
    void OnEditRNoise(wxCommandEvent& event){ editNoise(1);}
    void OnEditVNoise(wxCommandEvent& event){ editNoise(0);}
    void OnDefaultRNoise(wxCommandEvent& event){ defaultNoise(1);}
    void OnDefaultVNoise(wxCommandEvent& event){ defaultNoise(0);}
	void setNestedFunction(int which, wxString value);

	void setFunction(wxString);
	void getFunction();

	bool isEnabled(){ return m_enabled;}
	void setEnabled(bool b){ m_enabled=b;}

	DECLARE_EVENT_TABLE()
};


#endif /*CRATERS_FUNCT_H_*/
