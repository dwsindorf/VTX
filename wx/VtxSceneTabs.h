#ifndef SCENETABS_H_
#define SCENETABS_H_


#include "VtxTabsMgr.h"
#include "SceneClass.h"
#include "RenderOptions.h"
#include "AdaptOptions.h"
#include "Effects.h"

class VtxSceneTabs : public VtxTabsMgr
{
	DECLARE_CLASS(VtxSceneTabs)
protected:
	void AddAdaptTab(wxWindow *panel);
	void AddDisplayTab(wxWindow *panel);
	void AddFilterTab(wxWindow *panel);
	void AddRenderTab(wxWindow *panel);
	void AddOptionsTab(wxWindow *panel);

	Scene *object() 		{ return ((Scene*)(object_node->node));}

	wxChoice *m_time_scale;
	wxChoice *m_rate_scale;

	SliderCtrl *ColorMipSlider;
	SliderCtrl *BumpMipSlider;
	SliderCtrl *TexMipSlider;
	SliderCtrl *FreqMipSlider;

	SliderCtrl *TimeSlider;
	SliderCtrl *RateSlider;
	SliderCtrl *FOVSlider;
	SliderCtrl *ApproachSlider;
	SliderCtrl *HSpeedSlider;
	SliderCtrl *VSpeedSlider;
	wxChoice *m_hspeed_scale;
	wxChoice *m_vspeed_scale;
	bool speed_drag; // a Motion slider is being dragged
	wxStaticText *m_hrate;      // speed a horizontal step gives now (read only)
	wxStaticText *m_vrate;      // .. a vertical step
	SliderCtrl *AdaptLagSlider; // View::adapt_tol (in %)
	wxChoice *m_max_skips;      // View::max_skips
	SliderCtrl *BankSlider;     // View::bank
	wxCheckBox *m_bank_on;      // View::bank_on
	wxChoice *m_turn_skips;     // View::turn_skips
	SliderCtrl *LODSlider;
	SliderCtrl *GeomSlider;

	wxRadioBox *drawmode;
	wxRadioBox *lightmode;
	wxRadioBox *filtermode;
	wxRadioBox *mergemode;


	wxRadioBox *tempmode;
	
	wxChoice *render_quality;
	wxChoice *generate_quality;
	wxChoice *set_layers;
	wxChoice *keep_tmps;
	wxChoice *use_tmps;
	wxChoice *shadow_views;

	wxCheckBox *m_forward_time;

	wxCheckBox *m_ave_check;
	wxCheckBox *m_aa_check;
	wxCheckBox *m_show_check;
	wxCheckBox *m_hdr;
	wxCheckBox *m_big;
	wxCheckBox *m_aniso;

	wxCheckBox *m_shadows;
	wxCheckBox *m_water;
	wxCheckBox *m_grid;
	wxCheckBox *m_contours;
	wxCheckBox *m_autogrid;
	wxCheckBox *m_cascades;

	wxCheckBox *m_occlusion;
	wxCheckBox *m_clip;
	wxCheckBox *m_backface;
	wxCheckBox *m_curvature;

	SliderCtrl *ColorAmpSlider;
	SliderCtrl *NormalAmpSlider;
	SliderCtrl *HDRMinSlider;
	SliderCtrl *HDRMaxSlider;
	SliderCtrl *ShadowBlurSlider;
	SliderCtrl *ShadowFovSlider;
	SliderCtrl *ShadowDovSlider;
	SliderCtrl *SpikeAmountSlider;
	SliderCtrl *SpikeLengthSlider;
	SliderCtrl *SpikeAngleSlider;
	wxChoice   *spike_rays;

	SliderCtrl *GridSpacingSlider;
	SliderCtrl *ContourSpacingSlider;
	wxColourPickerCtrl *m_contour_color;
	wxColourPickerCtrl *m_phi_color;
	wxColourPickerCtrl *m_theta_color;
	wxColourPickerCtrl *m_text_color;

	wxChoice   *m_tesslevel;


public:
	VtxSceneTabs(wxWindow* parent,
			wxWindowID id,
			const wxPoint& pos = wxDefaultPosition,
			const wxSize& size = wxDefaultSize,
			long style = 0,
			const wxString& name = wxNotebookNameStr);

	~VtxSceneTabs(){
		delete ColorMipSlider;
		delete BumpMipSlider;
		delete TexMipSlider;
		delete FreqMipSlider;
		delete TimeSlider;
		delete RateSlider;
		delete FOVSlider;
		delete ApproachSlider;
		delete HSpeedSlider;
		delete VSpeedSlider;
		delete AdaptLagSlider;
		delete BankSlider;
		delete LODSlider;
		delete ColorAmpSlider;
		delete NormalAmpSlider;
		delete HDRMinSlider;
		delete HDRMaxSlider;
		delete ShadowBlurSlider;
		delete ShadowFovSlider;
		delete ShadowDovSlider;
		delete SpikeAmountSlider;
		delete SpikeLengthSlider;
		delete SpikeAngleSlider;
		delete GridSpacingSlider;
		delete ContourSpacingSlider;

	}
	bool Create(wxWindow* parent,
				wxWindowID id,
				const wxPoint& pos = wxDefaultPosition,
				const wxSize& size = wxDefaultSize,
				long style = 0,
				const wxString& name = wxNotebookNameStr);

	int showMenu(bool);

	void updateControls();
	void updateSpeed();
	void OnHSpeedSlider(wxScrollEvent& event);
	void OnHSpeedText(wxCommandEvent& event);
	void OnVSpeedSlider(wxScrollEvent& event);
	void OnVSpeedText(wxCommandEvent& event);
	void OnHSpeedScale(wxCommandEvent& event);
	void OnVSpeedScale(wxCommandEvent& event);
	void OnSpeedReset(wxCommandEvent& event);
	void OnUpdateSpeed(wxUpdateUIEvent& event);
	void OnAdaptLagSlider(wxScrollEvent& event);
	void OnAdaptLagText(wxCommandEvent& event);
	void OnMaxSkips(wxCommandEvent& event);
	void OnBankSlider(wxScrollEvent& event);
	void OnBankText(wxCommandEvent& event);
	void OnBankOn(wxCommandEvent& event);
	void OnTurnSkips(wxCommandEvent& event);
	void setTime();
	void getTime();
	void setRate();
	void getRate();
	void OnTesslevel(wxCommandEvent& event);
    void OnDrawMode(wxCommandEvent& event);
    void OnUpdateDrawMode(wxUpdateUIEvent& event);

    void OnLightMode(wxCommandEvent& event);
    void OnUpdateLightMode(wxUpdateUIEvent& event);

    void OnRenderQualitySelect(wxCommandEvent& event);
    void OnUpdateRenderQuality(wxUpdateUIEvent& event);
 
    void OnGenerateQualitySelect(wxCommandEvent& event);
    void OnUpdateGenerateQuality(wxUpdateUIEvent& event);

    void OnShadowViewsSelect(wxCommandEvent& event);
    void OnSpikeRaysSelect(wxCommandEvent& event);

    void OnSetLayersSelect(wxCommandEvent& event);
    void OnUpdateSetLayers(wxUpdateUIEvent& event);

    void OnTempMode(wxCommandEvent& event);

    void OnEndTimeSlider(wxScrollEvent& event);
    void OnTimeSlider(wxScrollEvent& event);
    void OnTimeText(wxCommandEvent& event);

    void OnEndRateSlider(wxScrollEvent& event){
    	setRate();
     	//OnSliderValue(RateSlider, TheScene->delt);
    }
    void OnRateSlider(wxScrollEvent& event){
    	RateSlider->setValueFromSlider();
    	//setRate();
    	TheScene->set_changed_render();
    }
    void OnRateText(wxCommandEvent& event){
    	setRate();
     	//OnSliderText(RateSlider, TheScene->delt);
    }

    void OnEndFOVSlider(wxScrollEvent& event){
     	OnSliderValue(FOVSlider, TheScene->fov);
     	TheScene->rebuild_all();
    }
    void OnFOVSlider(wxScrollEvent& event){
    	FOVSlider->setValueFromSlider();
    }
    void OnFOVText(wxCommandEvent& event){
     	OnSliderText(FOVSlider, TheScene->fov);
     	TheScene->rebuild_all();
    }
    // Surface approach, shown in percent
    void OnEndApproachSlider(wxScrollEvent& event){
    	ApproachSlider->setValueFromSlider();
    	TheScene->surface_approach=ApproachSlider->getValue()/100;
    }
    void OnApproachSlider(wxScrollEvent& event){
    	ApproachSlider->setValueFromSlider();
    }
    void OnApproachText(wxCommandEvent& event){
    	ApproachSlider->setValueFromText();
    	TheScene->surface_approach=ApproachSlider->getValue()/100;
    }

    void OnEndLODSlider(wxScrollEvent& event){
     	OnSliderValue(LODSlider, TheScene->cellsize);
     	TheScene->rebuild_all();
     	changing=false;

    }
    void OnLODSlider(wxScrollEvent& event){
     	changing=true;
    	LODSlider->setValueFromSlider();
    }
    void OnLODText(wxCommandEvent& event){
     	OnSliderText(LODSlider, TheScene->cellsize);
     	TheScene->rebuild_all();
     	changing = false;
     	LODSlider->slider->SetFocus();  // move focus away from text box
    }
    void OnLODTextEdit(wxCommandEvent& event){
        changing = true;  // prevent OnUpdateLOD overwriting while typing
    }
    void OnUpdateLOD(wxUpdateUIEvent& event);

    void OnUpdateTime(wxUpdateUIEvent& event);
    void OnTimeScale(wxCommandEvent& event);
    void OnRateScale(wxCommandEvent& event);

    void OnAnimate(wxCommandEvent& event){
     	if(TheScene->autotm())
     		TheScene->clr_autotm();
     	else
     		TheScene->set_autotm();
     	TheScene->set_changed_render();
    }
    void OnUpdateContourSpacing(wxUpdateUIEvent& event);

    void OnUpdateAnimate(wxUpdateUIEvent& event) {
    	event.Check(TheScene->autotm());
    }
    void OnUpdateAAEnable(wxUpdateUIEvent& event) {
    	event.Check(Render.dealias());
    }
    void OnUpdateAveEnable(wxUpdateUIEvent& event) {
    	event.Check(Render.avenorms());
    }
    void OnUpdateShowMask(wxUpdateUIEvent& event) {
    	event.Check(Raster.filter_show());
    }
    void OnUpdateCascades(wxUpdateUIEvent& event) {
    	event.Check(Raster.cascades());
    }
    void OnUpdateWater(wxUpdateUIEvent& event) {
    	event.Check(Render.show_water());
    }
    void OnUpdateHDR(wxUpdateUIEvent& event) {
    	event.Check(Raster.hdr());
    }
    void OnUpdateShadows(wxUpdateUIEvent& event) {
    	event.Check(Raster.shadows());
    }
    void OnUpdateAniso(wxUpdateUIEvent& event) {
    	event.Check(Raster.filter_aniso());
    }
    void OnAAEnable(wxCommandEvent& event);
    void OnAveEnable(wxCommandEvent& event);

    void OnBigEnable(wxCommandEvent& event);

    void OnColorAmpSlider(wxScrollEvent& event){
    	OnSliderValue(ColorAmpSlider, Raster.filter_color_ampl);
    }
    void OnColorAmpText(wxCommandEvent& event){
    	OnSliderText(ColorAmpSlider, Raster.filter_color_ampl);
    }
    void OnNormalAmpSlider(wxScrollEvent& event){
    	if(TheScene->motion()) changing=true;
    	OnSliderValue(NormalAmpSlider, Raster.filter_normal_ampl);
    }
    void OnNormalAmpText(wxCommandEvent& event){
    	OnSliderText(NormalAmpSlider, Raster.filter_normal_ampl);
    }
    void OnShowMask(wxCommandEvent& event){
        if(Raster.filter_show())
            Raster.set_filter_show(0);
        else
            Raster.set_filter_show(1);
     	TheScene->set_changed_render();
    }
    void OnShowWater(wxCommandEvent& event){
    	Render.set_water_show(!Render.show_water());
       	TheScene->set_changed_render();
    }

    void OnKeepTmps(wxCommandEvent& event){
    	TheScene->keep_tmps=event.GetSelection();
    }
    void OnUseTmps(wxCommandEvent& event){
     	TheScene->use_tmps=event.GetSelection();
     }
    void OnClearTmps(wxCommandEvent& event){
    	if(wxMessageBox("Delete the generated images in Bitmaps that the current scene doesn't use?\n\n"
    			"Images that saved scenes or objects need are kept. Saved scenes that contain an "
    			"image's definition rebuild it when they are opened.\n\nThis can't be undone.",
    			"Clear generated images",wxYES_NO|wxNO_DEFAULT|wxICON_QUESTION,this)!=wxYES)
    		return;
    	int kept=0;
    	int n;
    	{
    		wxBusyCursor wait;
    		n=TheScene->clear_tmpfiles(&kept);
    	}
    	wxMessageBox(wxString::Format("Deleted %d generated images.\nKept %d that are still needed.",n,kept),
    			"Clear generated images",wxOK|wxICON_INFORMATION,this);
    }
    void OnForwardTime(wxCommandEvent& event){
    	TheScene->time_direction=event.IsChecked()?1:-1;
    }
    void OnUpdateTimeDirection(wxUpdateUIEvent& event) {
     	event.Check(TheScene->time_direction==1);
     }

    void OnShowGrid(wxCommandEvent& event){
    	TheScene->enable_grid=event.IsChecked();
       	TheScene->set_changed_render();
    }
    void OnShowContours(wxCommandEvent& event){
     	TheScene->enable_contours=event.IsChecked();
        TheScene->set_changed_render();
    }

    void OnAutogrid(wxCommandEvent& event){
      	TheScene->set_autogrid(event.IsChecked());
        TheScene->set_changed_render();
    }

    void OnCascades(wxCommandEvent& event){
    	Raster.set_cascades(event.IsChecked());
        TheScene->set_changed_render();
    }

    void OnHDR(wxCommandEvent& event){
        Raster.set_hdr(event.IsChecked());
     	TheScene->set_changed_render();
    }
    void OnShadows(wxCommandEvent& event){
        Raster.set_shadows(event.IsChecked());
     	TheScene->set_changed_render();
    }
    void OnWater(wxCommandEvent& event){
        Render.set_water_show(event.IsChecked());
      	TheScene->set_changed_render();
    }
    void OnAniso(wxCommandEvent& event){
        Raster.set_filter_aniso(event.IsChecked());
        if(event.IsChecked())
        	cout << "Anisotopic filtering enabled"<<endl;
        else
        	cout << "Anisotopic filtering disabled"<<endl;
    	Render.invalidate_textures();
        TheScene->set_changed_detail();
    }
    void OnOcclusion(wxCommandEvent& event){
        Adapt.set_overlap_test(event.IsChecked());
        TheScene->rebuild_all();
    }
    void OnUpdateOcclusion(wxUpdateUIEvent& event) {
    	event.Check(Adapt.overlap_test());
    }

    void OnBackfacing(wxCommandEvent& event){
        Adapt.set_back_test(event.IsChecked());
        TheScene->rebuild_all();
    }
    void OnCurvature(wxCommandEvent& event){
        Adapt.set_curve_test(event.IsChecked());
        TheScene->rebuild_all();
    }
    void OnClipped(wxCommandEvent& event){
        Adapt.set_clip_test(event.IsChecked());
        TheScene->rebuild_all();
    }

    void OnPhiColor(wxColourPickerEvent& WXUNUSED(event)){
    	wxColor col=m_phi_color->GetColour();
    	TheScene->phi_color.set(col.Red(),col.Green(),col.Blue());
    	TheScene->set_changed_render();
    }
    void OnThetaColor(wxColourPickerEvent& WXUNUSED(event)){
    	wxColor col=m_theta_color->GetColour();
    	TheScene->theta_color.set(col.Red(),col.Green(),col.Blue());
    	TheScene->set_changed_render();
    }
    void OnTextColor(wxColourPickerEvent& WXUNUSED(event)){
     	wxColor col=m_text_color->GetColour();
     	Color c;
     	c.set(col.Red(),col.Green(),col.Blue());
     	TheScene->text_color=c;
     	TheScene->syscolor[INFO_COLOR]=c;
     	TheScene->set_changed_render();
     }
   void OnContourColor(wxColourPickerEvent& WXUNUSED(event)){
     	wxColor col=m_contour_color->GetColour();
     	TheScene->contour_color.set(col.Red(),col.Green(),col.Blue());
     	TheScene->set_changed_render();
     }
    void OnAutoGrid(wxCommandEvent& event){
    	TheScene->set_autogrid(event.IsChecked());
    	TheScene->set_changed_render();
    }
    void OnMergeMode(wxCommandEvent& event);
    void OnUpdateMergeMode(wxUpdateUIEvent& event);
    void setObjAttributes();

   // DEFINE_SLIDER_VAR_EVENTS(ShadowRes,Raster.(double)shadow_views)
    DEFINE_SLIDER_VAR_EVENTS(ShadowBlur,Raster.shadow_blur)
    DEFINE_SLIDER_VAR_EVENTS(HDRMax,Raster.hdr_max_base)
    DEFINE_SLIDER_VAR_EVENTS(HDRMin,Raster.hdr_min_base)
    DEFINE_SLIDER_VAR_EVENTS(ShadowFov,Raster.shadow_fov)
    DEFINE_SLIDER_VAR_EVENTS(ShadowDov,Raster.shadow_dov)

// Star Spikes: scene variables (saved with the scene), drawn again
#define DEFINE_SPIKE_SLIDER_EVENTS(NAME,VAR) \
    void OnEnd##NAME##Slider(wxScrollEvent& event){ \
		OnSliderValue( NAME##Slider, VAR); \
		changing=false; \
		TheScene->set_spikes(); \
		TheScene->set_changed_render(); \
	} \
    void On##NAME##Slider(wxScrollEvent& event){ \
		if(TheScene->motion()) changing=true; \
		NAME##Slider->setValueFromSlider(); \
	} \
    void On##NAME##Text (wxCommandEvent& event){ \
		OnSliderText( NAME##Slider, VAR); \
		TheScene->set_spikes(); \
		TheScene->set_changed_render(); \
	}
    DEFINE_SPIKE_SLIDER_EVENTS(SpikeAmount,TheScene->spike_amount)
    DEFINE_SPIKE_SLIDER_EVENTS(SpikeLength,TheScene->spike_length)
    DEFINE_SPIKE_SLIDER_EVENTS(SpikeAngle,TheScene->spike_angle)

    DEFINE_SLIDER_VAR_EVENTS(GridSpacing,TheScene->grid_spacing)
    DEFINE_SLIDER_VAR_EVENTS(ContourSpacing,TheScene->contour_spacing)

	DEFINE_SLIDER_EVENTS(ColorMip)
	DEFINE_SLIDER_EVENTS(TexMip)
	DEFINE_SLIDER_EVENTS(BumpMip)
	DEFINE_SLIDER_EVENTS(FreqMip)

	DECLARE_EVENT_TABLE()
};


#endif /*SCENETABS_H_*/
