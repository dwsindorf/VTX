#ifndef NEBULA_TABS_H_
#define NEBULA_TABS_H_

#include "VtxTabsMgr.h"
#include "SceneClass.h"

// properties of a Nebula (volumetric emission nebula in a galaxy)
class VtxNebulaTabs : public VtxTabsMgr
{
	DECLARE_CLASS(VtxNebulaTabs)
protected:
	void AddObjectTab(wxWindow *panel);
	void AddCloudsTab(wxWindow *panel);
	void AddRenderTab(wxWindow *panel);
	void AddViewTab(wxWindow *panel);

	SliderCtrl *SizeSlider;
	SliderCtrl *OriginXSlider;
	SliderCtrl *OriginYSlider;
	SliderCtrl *OriginZSlider;
	SliderCtrl *GasSlider;
	SliderCtrl *DustSlider;
	SliderCtrl *TurbulenceSlider;
	SliderCtrl *FlattenSlider;
	SliderCtrl *StarsSlider;
	SliderCtrl *StarBrightSlider;
	SliderCtrl *CavitySlider;
	SliderCtrl *ExposureSlider;
	SliderCtrl *SeedSlider;
	SliderCtrl *ShellSlider;
	SliderCtrl *RingsSlider;
	SliderCtrl *PillarsSlider;
	SliderCtrl *PillarSizeSlider;
	SliderCtrl *AsymmetrySlider;
	SliderCtrl *ViewRadiusSlider;
	SliderCtrl *ViewThetaSlider;
	SliderCtrl *ViewPhiSlider;
	wxCheckBox *OppositeCheck;
	ExprTextCtrl *GasExpr;
	ExprTextCtrl *DustExpr;
	ExprTextCtrl *WarpExpr;
	SliderCtrl *ScatterSlider;
	SliderCtrl *StarSizeSlider;
	SliderCtrl *SaturationSlider;
	ColorSlider *CGasSlider;
	ColorSlider *CCoreSlider;
	ColorSlider *CReflSlider;

	Nebula *object() 		{ return ((Nebula*)(object_node->node));}
	void set_view(double theta, double phi, double r);
	void view_from_sliders();

public:
	VtxNebulaTabs(wxWindow* parent,
			wxWindowID id,
			const wxPoint& pos = wxDefaultPosition,
			const wxSize& size = wxDefaultSize,
			long style = 0,
			const wxString& name = wxNotebookNameStr);
	~VtxNebulaTabs(){
		delete SizeSlider;
		delete OriginXSlider;
		delete OriginYSlider;
		delete OriginZSlider;
		delete GasSlider;
		delete DustSlider;
		delete TurbulenceSlider;
		delete FlattenSlider;
		delete StarsSlider;
		delete StarBrightSlider;
		delete CavitySlider;
		delete ExposureSlider;
		delete SeedSlider;
		delete ShellSlider;
		delete RingsSlider;
		delete PillarsSlider;
		delete PillarSizeSlider;
		delete AsymmetrySlider;
		delete ViewRadiusSlider;
		delete ViewThetaSlider;
		delete ViewPhiSlider;
		delete GasExpr;
		delete DustExpr;
		delete WarpExpr;
		delete ScatterSlider;
		delete StarSizeSlider;
		delete SaturationSlider;
		delete CGasSlider;
		delete CCoreSlider;
		delete CReflSlider;
	}
	bool Create(wxWindow* parent,
				wxWindowID id,
				const wxPoint& pos = wxDefaultPosition,
				const wxSize& size = wxDefaultSize,
				long style = 0,
				const wxString& name = wxNotebookNameStr);

	int showMenu(bool);
	void updateControls();
	void getObjAttributes();
	void setObjAttributes();

	void OnViewObj(wxCommandEvent& event);
	void OnUpdateViewObj(wxUpdateUIEvent& event);

	DEFINE_SLIDER_EVENTS(Size)
	DEFINE_SLIDER_EVENTS(OriginX)
	DEFINE_SLIDER_EVENTS(OriginY)
	DEFINE_SLIDER_EVENTS(OriginZ)
	DEFINE_SLIDER_EVENTS(Gas)
	DEFINE_SLIDER_EVENTS(Dust)
	DEFINE_SLIDER_EVENTS(Turbulence)
	DEFINE_SLIDER_EVENTS(Flatten)
	DEFINE_SLIDER_EVENTS(Stars)
	DEFINE_SLIDER_EVENTS(StarBright)
	DEFINE_SLIDER_EVENTS(Cavity)
	DEFINE_SLIDER_EVENTS(Exposure)
	DEFINE_SLIDER_EVENTS(Seed)
	DEFINE_SLIDER_EVENTS(Shell)
	DEFINE_SLIDER_EVENTS(Rings)
	DEFINE_SLIDER_EVENTS(Pillars)
	DEFINE_SLIDER_EVENTS(Scatter)
	DEFINE_SLIDER_EVENTS(StarSize)
	DEFINE_SLIDER_EVENTS(Saturation)
	DEFINE_SLIDER_EVENTS(PillarSize)
	DEFINE_SLIDER_EVENTS(Asymmetry)

#define DEFINE_NEBULA_VIEW_EVENTS(NAME) \
    void OnEnd##NAME##Slider(wxScrollEvent& event){ \
		NAME##Slider->setValueFromSlider(); \
		view_from_sliders(); \
	} \
    void On##NAME##Slider(wxScrollEvent& event){ \
		NAME##Slider->setValueFromSlider(); \
		view_from_sliders(); \
	} \
    void On##NAME##Text (wxCommandEvent& event){ \
		NAME##Slider->setValueFromText(); \
		view_from_sliders(); \
	}
	DEFINE_NEBULA_VIEW_EVENTS(ViewRadius)
	DEFINE_NEBULA_VIEW_EVENTS(ViewTheta)
	DEFINE_NEBULA_VIEW_EVENTS(ViewPhi)

	void OnChangedExpr(wxCommandEvent& event);
	void OnPreset(wxCommandEvent& event);
	void OnRandomSeed(wxCommandEvent& event);
	void OnViewButton(wxCommandEvent& event);

#define DEFINE_NEBULA_COLOR_EVENTS(NAME,VAR) \
    void OnEnd##NAME##Slider(wxScrollEvent& event){ \
		OnColorSlider( NAME##Slider, object()->VAR); \
		TheView->set_changed_render(); \
	} \
    void On##NAME##Slider(wxScrollEvent& event){ \
		NAME##Slider->setValueFromSlider(); \
	} \
    void On##NAME##Text (wxCommandEvent& event){ \
		OnColorText( NAME##Slider, object()->VAR); \
		TheView->set_changed_render(); \
	} \
    void On##NAME##Color(wxColourPickerEvent& WXUNUSED(event)){ \
		OnColorValue(NAME##Slider, object()->VAR); \
		TheView->set_changed_render(); \
	}
	DEFINE_NEBULA_COLOR_EVENTS(CGas,cgas)
	DEFINE_NEBULA_COLOR_EVENTS(CCore,ccore)
	DEFINE_NEBULA_COLOR_EVENTS(CRefl,creflect)

	DECLARE_EVENT_TABLE()
};

#endif /*NEBULA_TABS_H_*/
