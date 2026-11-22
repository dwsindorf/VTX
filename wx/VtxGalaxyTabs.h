#ifndef GALAXY_TABS_H_
#define GALAXY_TABS_H_


#include "VtxTabsMgr.h"
#include "SceneClass.h"
#include "OrbitalClass.h"
#include "Octree.h"


class VtxGalaxyTabs : public VtxTabsMgr
{
	DECLARE_CLASS(VtxGalaxyTabs)
protected:
	enum consts{
		NUM_COLORS=8
	};
	void AddPropertiesTab(wxWindow *panel);
	void AddViewTab(wxWindow *panel);
	void AddShapeTab(wxWindow *panel);
	void AddDensityTab(wxWindow *panel);
	void AddStarsTab(wxWindow *panel);
	void AddSkyTab(wxWindow *panel);
	void AddLightingTab(wxWindow *panel);

	// properties tab controls

	SliderCtrl *SizeSlider;
	SliderCtrl *OriginXSlider;
	SliderCtrl *OriginYSlider;
	SliderCtrl *OriginZSlider;
	SliderCtrl *RotationXSlider;
	SliderCtrl *RotationYSlider;
	SliderCtrl *RotationZSlider;

	// shape tab controls

	SliderCtrl *ViewThetaSlider;
	SliderCtrl *ViewPhiSlider;
	SliderCtrl *ViewRadiusSlider;
	SliderCtrl *EyeAngleSlider;
	SliderCtrl *EyeTiltSlider;
	SliderCtrl *EyeSkewSlider;

	wxButton	*m_overhead;
	wxButton	*m_oblique;
	wxButton	*m_core;
	wxButton	*m_rim;
	wxButton	*m_edgeon;

	// shape tab controls

	SliderCtrl *CenterRadiusSlider;
	SliderCtrl *OuterRadiusSlider;
	SliderCtrl *TwistRadiusSlider;
	SliderCtrl *TwistAngleSlider;
	SliderCtrl *CompressionSlider;
	SliderCtrl *CtrBiasSlider;

	wxButton	*m_spiral;
	wxButton	*m_irregular;
	wxButton	*m_barred;
	wxButton	*m_globular;
	wxButton	*m_elyptical;

	// density tab controls

	SliderCtrl *GradientSlider;
	SliderCtrl *ArmWidthSlider;
	SliderCtrl *ArmWavesSlider;
	SliderCtrl *ArmAmplSlider;
	SliderCtrl *ArmWarpSlider;
	SliderCtrl *ArmLiftSlider;
	SliderCtrl *ArmStretchSlider;
	SliderCtrl *GapStretchSlider;
	SliderCtrl *GapDensitySlider;
	SliderCtrl *YoungInnerSlider;
	SliderCtrl *DustLitSlider;
	SliderCtrl *DustSpreadSlider;
	SliderCtrl *DensitySlider;


	// stars tab controls

	SliderCtrl	*NearSizeSlider;
	SliderCtrl	*NearMaxSlider;
	SliderCtrl	*FarSizeSlider;
	SliderCtrl	*NearRandomSlider;
	SliderCtrl	*NovaSizeSlider;
	SliderCtrl	*NovaDensitySlider;
	SliderCtrl	*FarDensitySlider;
	SliderCtrl	*FarRandomSlider;
	SliderCtrl	*MilkyWayAmplSlider;
	SliderCtrl	*NurseryAmplSlider;
	SliderCtrl	*SkyExposureSlider;
	SliderCtrl	*SkyStarsSlider;
	SliderCtrl	*SkyBandSlider;

	ExprTextCtrl *ColorExpr;
	ExprTextCtrl *DustExpr;
	wxStaticText *TypeLabel;
	ExprTextCtrl *MilkyWayExpr;
	ExprTextCtrl *NurseryExpr;
	ExprTextCtrl *ArmsExpr;

	wxButton *colors[NUM_COLORS];

	// colors of the model components (brightness: the slider)
	ColorSlider *CCoreSlider;
	ColorSlider *CDiskSlider;
	ColorSlider *CArmsSlider;
	ColorSlider *CNurserySlider;
	ColorSlider *CDustSlider;
	ColorSlider *CClusterSlider;

	void set_view(int t,double x,double y,double z);
	Point viewpoint;
	double size;

	Galaxy *object() 		{ return ((Galaxy*)(object_node->node));}
	void invalidate_object(){
        object()->invalidate();
        TheView->set_changed_detail();
        TheScene->rebuild();
    	update_needed=true;
	}
	void invalidateRender();

public:
	VtxGalaxyTabs(wxWindow* parent,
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

	~VtxGalaxyTabs(){
		delete SizeSlider;
		delete OriginXSlider;
		delete OriginYSlider;
		delete OriginZSlider;
		delete RotationXSlider;
		delete RotationYSlider;
		delete RotationZSlider;
		delete ViewThetaSlider;
		delete ViewPhiSlider;
		delete ViewRadiusSlider;
		delete EyeAngleSlider;
		delete EyeTiltSlider;
		delete EyeSkewSlider;
		delete CenterRadiusSlider;
		delete OuterRadiusSlider;
		delete TwistRadiusSlider;
		delete TwistAngleSlider;
		delete CompressionSlider;
		delete CtrBiasSlider;
		delete GradientSlider;
		delete ArmWidthSlider;
		delete ArmWavesSlider;
		delete ArmAmplSlider;
		delete ArmWarpSlider;
		delete ArmLiftSlider;
		delete ArmStretchSlider;
		delete GapStretchSlider;
		delete GapDensitySlider;
		delete YoungInnerSlider;
		delete DustLitSlider;
		delete DustSpreadSlider;
		delete DensitySlider;
		delete NearSizeSlider;
		delete NearMaxSlider;
		delete FarSizeSlider;
		delete NearRandomSlider;
		delete NovaSizeSlider;
		delete NovaDensitySlider;
		delete SkyExposureSlider;
		delete SkyStarsSlider;
		delete SkyBandSlider;
		delete MilkyWayAmplSlider;
		delete NurseryAmplSlider;
		delete CCoreSlider;
		delete CDiskSlider;
		delete CArmsSlider;
		delete CNurserySlider;
		delete CDustSlider;
		delete CClusterSlider;
		delete temp_state;
	}

	int showMenu(bool);
	void updateControls();

	void getObjAttributes();
	void setObjAttributes();

	DEFINE_SLIDER_RENDER_EVENTS(ViewTheta)
	DEFINE_SLIDER_RENDER_EVENTS(ViewPhi)
	DEFINE_SLIDER_RENDER_EVENTS(EyeAngle)
	DEFINE_SLIDER_RENDER_EVENTS(EyeTilt)
	DEFINE_SLIDER_RENDER_EVENTS(EyeSkew)
	DEFINE_SLIDER_EVENTS(ViewRadius)

	DEFINE_SLIDER_EVENTS(Size)
	DEFINE_SLIDER_EVENTS(RotationX)
	DEFINE_SLIDER_EVENTS(RotationY)
	DEFINE_SLIDER_EVENTS(RotationZ)
	DEFINE_SLIDER_EVENTS(OriginX)
	DEFINE_SLIDER_EVENTS(OriginY)
	DEFINE_SLIDER_EVENTS(OriginZ)

	DEFINE_SLIDER_EVENTS(CenterRadius)
	DEFINE_SLIDER_EVENTS(OuterRadius)
	DEFINE_SLIDER_EVENTS(TwistRadius)
	DEFINE_SLIDER_EVENTS(TwistAngle)
	DEFINE_SLIDER_EVENTS(Compression)
	DEFINE_SLIDER_EVENTS(CtrBias)

	DEFINE_SLIDER_EVENTS(Gradient)
	DEFINE_SLIDER_RENDER_EVENTS(ArmWidth)
	DEFINE_SLIDER_RENDER_EVENTS(ArmWaves)
	DEFINE_SLIDER_RENDER_EVENTS(ArmAmpl)
	DEFINE_SLIDER_RENDER_EVENTS(ArmWarp)
	DEFINE_SLIDER_RENDER_EVENTS(ArmLift)
	DEFINE_SLIDER_RENDER_EVENTS(ArmStretch)
	DEFINE_SLIDER_RENDER_EVENTS(GapStretch)
	DEFINE_SLIDER_RENDER_EVENTS(GapDensity)
	DEFINE_SLIDER_RENDER_EVENTS(YoungInner)
	DEFINE_SLIDER_RENDER_EVENTS(DustLit)
	DEFINE_SLIDER_RENDER_EVENTS(DustSpread)
	DEFINE_SLIDER_EVENTS(Density)

	DEFINE_SLIDER_RENDER_EVENTS(NearSize)
	DEFINE_SLIDER_RENDER_EVENTS(NearMax)
	DEFINE_SLIDER_RENDER_EVENTS(FarSize)
	DEFINE_SLIDER_RENDER_EVENTS(FarDensity)
	DEFINE_SLIDER_RENDER_EVENTS(FarRandom)
	DEFINE_SLIDER_RENDER_EVENTS(MilkyWayAmpl)
	DEFINE_SLIDER_RENDER_EVENTS(NurseryAmpl)

	DEFINE_SLIDER_RENDER_EVENTS(NearRandom)
#define DEFINE_GALAXY_COLOR_EVENTS(NAME,VAR) \
    void OnEnd##NAME##Slider(wxScrollEvent& event){ \
		OnColorSlider( NAME##Slider, ((StarTree*)object()->tree)->gv.VAR); \
		changing=false; \
		((StarTree*)object()->tree)->sky_invalidate(); /* night sky colors: sample again */ \
		invalidateRender(); \
		TheView->set_changed_render(); \
	} \
    void On##NAME##Slider(wxScrollEvent& event){ \
		if(TheScene->motion()) changing=true; \
		NAME##Slider->setValueFromSlider(); \
	} \
    void On##NAME##Text (wxCommandEvent& event){ \
		OnColorText( NAME##Slider, ((StarTree*)object()->tree)->gv.VAR); \
		((StarTree*)object()->tree)->sky_invalidate(); /* night sky colors: sample again */ \
		invalidateRender(); \
		TheView->set_changed_render(); \
	} \
    void On##NAME##Color(wxColourPickerEvent& WXUNUSED(event)){ \
		OnColorValue(NAME##Slider, ((StarTree*)object()->tree)->gv.VAR); \
		((StarTree*)object()->tree)->sky_invalidate(); /* night sky colors: sample again */ \
		invalidateRender(); \
		TheView->set_changed_render(); \
	}
	DEFINE_GALAXY_COLOR_EVENTS(CCore,cbulge)
	DEFINE_GALAXY_COLOR_EVENTS(CDisk,cdisk)
	DEFINE_GALAXY_COLOR_EVENTS(CArms,carm)
	DEFINE_GALAXY_COLOR_EVENTS(CNursery,chii)
	DEFINE_GALAXY_COLOR_EVENTS(CDust,cdust)
	DEFINE_GALAXY_COLOR_EVENTS(CCluster,ccluster)
	DEFINE_SLIDER_RENDER_EVENTS(NovaSize)
	DEFINE_SLIDER_RENDER_EVENTS(NovaDensity)
	DEFINE_SLIDER_RENDER_EVENTS(SkyExposure)
	DEFINE_SLIDER_RENDER_EVENTS(SkyStars)
	DEFINE_SLIDER_RENDER_EVENTS(SkyBand)

	void OnOverheadView(wxCommandEvent& event);
	void OnObliqueView(wxCommandEvent& event);
	void OnCoreView(wxCommandEvent& event);
	void OnRimView(wxCommandEvent& event);
	void OnEdgeView(wxCommandEvent& event);
    void OnViewObj(wxCommandEvent& event);

	void OnSpiral(wxCommandEvent& event);
    void setPreset(int gv);
	void OnIrregular(wxCommandEvent& event);
	void OnBarred(wxCommandEvent& event);
	void OnGlobular(wxCommandEvent& event);
	void OnElyptical(wxCommandEvent& event);
	void OnLenticular(wxCommandEvent& event);
	void OnFlocculent(wxCommandEvent& event);
	void OnPeculiar(wxCommandEvent& event);

    void OnColorButton(wxCommandEvent& event);

    void OnChangedDensityExpr(wxCommandEvent& event);
    void OnChangedColorExpr(wxCommandEvent& event);
    void OnChangedSkyExpr(wxCommandEvent& event);

    void OnUpdateViewObj(wxUpdateUIEvent& event);

	DECLARE_EVENT_TABLE()
};

#endif /*GALAXY_TABS_H_*/
