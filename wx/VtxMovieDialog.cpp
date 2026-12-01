/*
 * VtxMovieDialog.cpp
 *
 *  Created on: Oct 7, 2020
 *      Author: dean
 */

#include "VtxMovieDialog.h"
#include "FileUtil.h"

#include "SceneClass.h"
#include "FrameClass.h"
#include "VtxScene.h"
#include <wx/filename.h>
#include <wx/process.h>

// define all resource ids here
enum {
	ID_OK,
	ID_CLEAR,
	ID_REWIND,

	ID_RECORD_PATH,
	ID_LOAD_PATH,
	ID_PLAY_PATH,
	ID_SAVE_PATH,

	ID_RECORD_MOVIE,
	ID_SAVE_MOVIE,
	ID_TEST_MOVIE,
	ID_PLAY_MOVIE,
	ID_INTER_FRAMES,
	ID_MOVIE_FPS,
	ID_AUTOSTART,

	ID_TEST_CHECK,
};

// video frame rates offered (Scene::movie_fps)
static const int movie_fps_list[]={10,12,15,20,24,25,30,48,50,60};
#define NMOVIE_FPS ((int)(sizeof(movie_fps_list)/sizeof(movie_fps_list[0])))

#define BTNSIZE wxSize(60,30)

//########################### VtxImageDialog Class Methods #############################
IMPLEMENT_CLASS(VtxMovieDialog, wxFrame)

void VtxMovieDialog::Stop(){
	TheScene->record_armed=false;
	TheScene->movie_stop();
	TheScene->view->clr_automv();
	TheScene->view->clr_autotm();

}
void VtxMovieDialog::OnClear(wxCommandEvent &event) {
	// back to the start of the recorded path (if there is one, else stay
	// put). Not views_rewind(): that goes to the first view in the scene's
	// view history (e.g. the first view saved in the scene file), which can
	// be somewhere else entirely. Then set minr for the new position (as
	// each adapt does) and recompute the steps from it
	Scene *s=TheScene;
	s->movie_clip();
	s->movie->free();
	s->delete_frames();
	if(s->viewobj)
		s->viewobj->set_scene();
	s->auto_stride();
}

//TheScene->movie_open();
// Record path. With Autostart, if not auto-moving yet: arm it (recording
// starts with auto-move: Scene::render) and give the main window the keys,
// so the motion can be started and steered there. Pressed again: stop (or
// disarm)
void VtxMovieDialog::OnRecordPath(wxCommandEvent &event) {
	bool recording=TheScene->recording();
	if(recording || TheScene->record_armed)
		Stop();
	else if(m_autostart->GetValue() && !TheScene->automv()){
		TheScene->record_armed=true;
		wxWindow *top=wxGetTopLevelParent(vtxScene);
		if(top)
			top->Raise();
		vtxScene->SetFocus();
	}
	else
		TheScene->movie_record();
}

void VtxMovieDialog::OnPlayPath(wxCommandEvent &event) {
	if(!TheScene->playing()){
		TheScene->movie_rewind();
		TheScene->set_intrp(0);
		TheScene->movie_play();
	}
	else{
		Stop();
	}
}

void VtxMovieDialog::OnRecordMovie(wxCommandEvent &event) {
	bool recording=TheScene->jsave();
	if(!recording)
		TheScene->record_movie_from_path();
	else
		Stop();
}

void VtxMovieDialog::OnTestMovie(wxCommandEvent &event) {
	TheScene->movie_play_video();
}

void VtxMovieDialog::OnUpdateRecordPath(wxUpdateUIEvent &event) {
	bool recording=TheScene->recording()||TheScene->record_armed;
	if(recording)
		m_record_path->SetBackgroundColour(m_pressed_color);
	else
		m_record_path->SetBackgroundColour(m_button_color);
	event.Check(recording);
}

void VtxMovieDialog::OnUpdateRecordMovie(wxUpdateUIEvent &event) {
	bool recording=TheScene->jsave();
	if(recording)
		m_record_movie->SetBackgroundColour(m_pressed_color);
	else
		m_record_movie->SetBackgroundColour(m_button_color);
	m_record_movie->Enable(TheScene->has_movie_path());
}

void VtxMovieDialog::OnUpdatePlayPath(wxUpdateUIEvent &event) {
	bool playing=TheScene->playing();
	if(playing)
		m_play_path->SetBackgroundColour(m_pressed_color);
	else
		m_play_path->SetBackgroundColour(m_button_color);

	m_play_path->Enable(TheScene->has_movie_path());
}

void VtxMovieDialog::OnRewind(wxCommandEvent &event) {
	TheScene->movie_rewind();
}

void VtxMovieDialog::OnInterFrames(wxCommandEvent &event) {
	TheScene->inter_frames=m_inter_frames->GetSelection()+1;
}
void VtxMovieDialog::OnMovieFps(wxCommandEvent &event) {
	int i=m_movie_fps->GetSelection();
	if(i>=0 && i<NMOVIE_FPS)
		TheScene->movie_fps=movie_fps_list[i];
}
// show the scene's values (they're reset with a new scene)
void VtxMovieDialog::OnUpdateMovieRates(wxUpdateUIEvent &event) {
	if(!TheScene)
		return;
	int f=TheScene->inter_frames;
	if(f>=1 && f<=10 && m_inter_frames->GetSelection()!=f-1)
		m_inter_frames->SetSelection(f-1);
	for(int i=0;i<NMOVIE_FPS;i++){
		if(movie_fps_list[i]==TheScene->movie_fps && m_movie_fps->GetSelection()!=i)
			m_movie_fps->SetSelection(i);
	}
}

void VtxMovieDialog::OnUpdateTestMovie(wxUpdateUIEvent &event) {
	m_test_movie->Enable(TheScene->has_movie_frames());
}

void VtxMovieDialog::OnUpdateSaveMovie(wxUpdateUIEvent &event) {
	m_save_movie->Enable(TheScene->has_movie_frames());
}

void VtxMovieDialog::OnUpdateSavePath(wxUpdateUIEvent &event) {
	m_save_path->Enable(TheScene->has_movie_path());
}

void VtxMovieDialog::OnUpdateRewind(wxUpdateUIEvent &event) {
	m_rewind->Enable(TheScene->has_movie_path());
}


BEGIN_EVENT_TABLE( VtxMovieDialog, wxFrame )

EVT_CLOSE(VtxMovieDialog::OnClose)

EVT_BUTTON(wxID_OK, VtxMovieDialog::OnOk)
EVT_BUTTON(ID_CLEAR, VtxMovieDialog::OnClear)
EVT_BUTTON(ID_RECORD_PATH, VtxMovieDialog::OnRecordPath)
EVT_BUTTON(ID_REWIND, VtxMovieDialog::OnRewind)

EVT_BUTTON(ID_PLAY_PATH, VtxMovieDialog::OnPlayPath)
EVT_BUTTON(ID_SAVE_PATH, VtxMovieDialog::OnSavePath)
EVT_BUTTON(ID_LOAD_PATH, VtxMovieDialog::OnLoadPath)

EVT_BUTTON(ID_RECORD_MOVIE, VtxMovieDialog::OnRecordMovie)
EVT_BUTTON(ID_SAVE_MOVIE, VtxMovieDialog::OnSaveMovie)
EVT_BUTTON(ID_TEST_MOVIE, VtxMovieDialog::OnTestMovie)
EVT_BUTTON(ID_PLAY_MOVIE, VtxMovieDialog::OnPlayMovie)

EVT_UPDATE_UI(ID_RECORD_PATH,  VtxMovieDialog::OnUpdateRecordPath)
EVT_UPDATE_UI(ID_RECORD_MOVIE,  VtxMovieDialog::OnUpdateRecordMovie)
EVT_UPDATE_UI(ID_TEST_MOVIE,  VtxMovieDialog::OnUpdateTestMovie)
EVT_CHOICE(ID_INTER_FRAMES, VtxMovieDialog::OnInterFrames)
EVT_CHOICE(ID_MOVIE_FPS, VtxMovieDialog::OnMovieFps)
EVT_UPDATE_UI(ID_INTER_FRAMES, VtxMovieDialog::OnUpdateMovieRates)
EVT_UPDATE_UI(ID_SAVE_MOVIE,  VtxMovieDialog::OnUpdateSaveMovie)
EVT_UPDATE_UI(ID_REWIND,  VtxMovieDialog::OnUpdateRewind)
EVT_UPDATE_UI(ID_PLAY_PATH,  VtxMovieDialog::OnUpdatePlayPath)
EVT_UPDATE_UI(ID_SAVE_PATH,  VtxMovieDialog::OnUpdateSavePath)


END_EVENT_TABLE()

VtxMovieDialog::VtxMovieDialog(wxWindow *parent, wxWindowID id,
		const wxString &caption, const wxPoint &pos, const wxSize &size,
		long style) {
	Create(parent, id, caption, pos, wxSize(DLG_WIDTH, DLG_HEIGHT), style);
}

void VtxMovieDialog::OnClose(wxCloseEvent &event) {
	event.Veto(true);
	Show(false);
}

bool VtxMovieDialog::Create(wxWindow *parent, wxWindowID id,
		const wxString &title, const wxPoint &pos, const wxSize &size,
		long style) {

	if (!wxFrame::Create(parent, id, wxT("Movie Editor"), pos, size,
			wxDEFAULT_FRAME_STYLE & ~(wxRESIZE_BORDER | wxMAXIMIZE_BOX)))
		return false;

	char moviedir[MAXSTR];
	TheScene->make_movie_dir(moviedir);
	// full paths with Windows separators (FileUtil and the file dialogs)
	m_last_path=wxString(moviedir)+File.separator+"movie.spx";
	m_last_movie=wxString(moviedir)+File.separator+"movie.mp4";

	m_last_ext=FILE_MP4;

	wxBoxSizer *topSizer = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer *boxSizer = new wxBoxSizer(wxVERTICAL);
	topSizer->Add(boxSizer, 0, wxALIGN_LEFT | wxALL, 2);

	wxStaticBoxSizer *path = new wxStaticBoxSizer(wxHORIZONTAL, this,
			wxT("Path"));
	wxStaticBoxSizer *movie = new wxStaticBoxSizer(wxHORIZONTAL, this,
			wxT("Movie"));

	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);
	m_clear = new wxButton(this, ID_CLEAR, "Clear", wxDefaultPosition,
			BTNSIZE);
	m_load_path = new wxButton(this, ID_LOAD_PATH, "Load", wxDefaultPosition,
			BTNSIZE);

	m_record_path = new wxButton(this, ID_RECORD_PATH, "Record", wxDefaultPosition,
			BTNSIZE);
	m_rewind = new wxButton(this, ID_REWIND, "Rewind", wxDefaultPosition, BTNSIZE);
	m_play_path = new wxButton(this, ID_PLAY_PATH, "Play", wxDefaultPosition,
			BTNSIZE);
	m_save_path = new wxButton(this, ID_SAVE_PATH, "Save", wxDefaultPosition,
			BTNSIZE);

	hline->Add(m_clear, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_load_path, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_record_path, 0, wxALIGN_LEFT | wxALL, 0);

	hline->Add(m_rewind, 0, wxALIGN_LEFT | wxALL, 0);

	hline->Add(m_play_path, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_save_path, 0, wxALIGN_LEFT | wxALL, 0);

	// Record waits for the motion (auto-move) to start (Scene::record_armed)
	m_autostart = new wxCheckBox(this, ID_AUTOSTART, "Autostart");
	m_autostart->SetToolTip("Record: start recording when the motion (auto-move) "
		"starts, not at once. Record then gives the keys back to the main window, "
		"so the motion can be started and steered there");
	hline->Add(m_autostart, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);

	path->Add(hline, 0, wxALIGN_LEFT | wxALL);
	topSizer->Add(path, 0, wxALIGN_LEFT | wxALL);

	hline = new wxBoxSizer(wxHORIZONTAL);
	m_record_movie = new wxButton(this, ID_RECORD_MOVIE, "Record",
			wxDefaultPosition, BTNSIZE);
	m_test_movie = new wxButton(this, ID_TEST_MOVIE, "Test", wxDefaultPosition,
			BTNSIZE);
	m_save_movie = new wxButton(this, ID_SAVE_MOVIE, "Save", wxDefaultPosition,
			BTNSIZE);
	m_play_movie = new wxButton(this, ID_PLAY_MOVIE, "Play", wxDefaultPosition,
			BTNSIZE);

	hline->Add(m_record_movie, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_test_movie, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_save_movie, 0, wxALIGN_LEFT | wxALL, 0);
	hline->Add(m_play_movie, 0, wxALIGN_LEFT | wxALL, 0);

	// frames Record makes from each path view (interpolated toward the next:
	// Scene::inter_frames) and the video's frame rate (Save, Test:
	// Scene::movie_fps). (Record skips adapting frames as when moving: the
	// Motion controls' skips; 0 skips: every frame adapted)
	hline->Add(new wxStaticText(this, wxID_ANY, "Interp"), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
	wxString steps[10];
	for(int i=0;i<10;i++)
		steps[i]=wxString::Format("%d",i+1);
	m_inter_frames = new wxChoice(this, ID_INTER_FRAMES, wxDefaultPosition, wxSize(45,-1), 10, steps);
	m_inter_frames->SetToolTip("Record: frames made from each view of the path, "
		"interpolated toward the next one. More: smoother and slower motion in "
		"the video. Default 5");
	hline->Add(m_inter_frames, 0, wxALIGN_CENTER_VERTICAL);
	hline->Add(new wxStaticText(this, wxID_ANY, "fps"), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 6);
	wxString rates[NMOVIE_FPS];
	for(int i=0;i<NMOVIE_FPS;i++)
		rates[i]=wxString::Format("%d",movie_fps_list[i]);
	m_movie_fps = new wxChoice(this, ID_MOVIE_FPS, wxDefaultPosition, wxSize(55,-1), NMOVIE_FPS, rates);
	m_movie_fps->SetToolTip("Frames per second of the video (Save) and of Test. "
		"With Frames/step, sets how fast the path plays in the video. Default 20");
	hline->Add(m_movie_fps, 0, wxALIGN_CENTER_VERTICAL);
	movie->Add(hline, 0, wxALIGN_LEFT | wxALL);

	topSizer->Add(movie, 0, wxALIGN_LEFT | wxALL);

	SetSizerAndFit(topSizer);

	Centre();

	position = GetScreenPosition();
	Move(position.x + size.GetWidth() + 150, position.y);
	position = GetScreenPosition();
	m_button_color=m_play_movie->GetBackgroundColour();
	m_pressed_color=m_button_color.ChangeLightness(80);

	return true;
}

void VtxMovieDialog::setTitle() {
	wxString title("Movie Editor");
	SetTitle(title);

}
void VtxMovieDialog::OnOk(wxCommandEvent &event) {
	TheScene->set_movie_mode();
	TheScene->set_function(DFLT);
	TheScene->set_changed_render();
	Show(false);
}
bool VtxMovieDialog::Show(const bool b) {
	if (b)
		UpdateControls();
	else
		TheScene->set_function(DFLT);
	return wxFrame::Show(b);
}

void VtxMovieDialog::UpdateControls() {
	TheScene->set_movie_mode();
	TheScene->set_function(MOVIE);
	TheScene->set_changed_render();
	//if(TheScene->movie->size()==0)
	//	TheScene->movie_open();
}
void VtxMovieDialog::Invalidate() {
}

void VtxMovieDialog::OnLoadPath(wxCommandEvent &event) {
	// m_last_path is a full path: the dialog starts in its folder
	wxFileName last(m_last_path);
    wxFileDialog dialog
                 (
                    this,
                    _T("Open Movie Path"),
                    last.GetPath(),
                    last.GetFullName(),
					_T("*.spx"),
					wxFD_OPEN
                  );
    if (dialog.ShowModal() == wxID_OK) {
    	char path[256];
        strcpy(path, dialog.GetPath().ToAscii());
        m_last_path=dialog.GetPath();
    	vtxScene->open_scene(path);
    	TheScene->movie_open(path);
    	vtxScene->rebuild_all();
    }
}

void VtxMovieDialog::OnSavePath(wxCommandEvent &event) {
	wxFileName last(m_last_path);
    wxFileDialog dialog
                 (
                    this,
                    _T("Save Movie Path"),
                    last.GetPath(),
                    last.GetFullName(),
					_T("*.spx"),
                    wxFD_SAVE
                  );
    if (dialog.ShowModal() == wxID_OK) {
    	char filename[256];
        m_last_path=dialog.GetPath();
        strcpy(filename, dialog.GetPath().ToAscii());
        TheScene->movie_save(filename);
    }
}

wxWindow *VtxMovieDialog::test(wxWindow *w){
	wxPanel *panel = new wxPanel(w);
	wxBoxSizer *hline = new wxBoxSizer(wxHORIZONTAL);
	wxCheckBox *testbtn=new wxCheckBox(panel, ID_TEST_CHECK, "Exit at end");
	testbtn->SetValue(true);
	hline->Add(testbtn, 0, wxALIGN_LEFT | wxALL, 0);
	panel->SetSizerAndFit(hline);
    return panel;
}
//-------------------------------------------------------------
// VideoProcess: ffmpeg run by OnSaveMovie (in the background, no console)
// - says when it's finished: the video file, or that it failed
//-------------------------------------------------------------
class VideoProcess : public wxProcess {
	wxString path;
public:
	VideoProcess(const wxString &p) : wxProcess(), path(p) {}
	void OnTerminate(int pid, int status) {
		if(status==0)
			wxMessageBox("Saved "+path,"Save Video",wxOK|wxICON_INFORMATION);
		else
			wxMessageBox(wxString::Format("ffmpeg failed (exit code %d) making ",status)+path,
				"Save Video",wxOK|wxICON_ERROR);
		delete this;
	}
};

void VtxMovieDialog::OnPlayMovie(wxCommandEvent &event) {
	wxFileName last(m_last_movie);
    wxFileDialog dialog
                 (
                    this,
                    _T("Play Video"),
                    last.GetPath(),
                    last.GetFullName(),
					_T("*.mp4;*.avi"),
					wxFD_OPEN
                  );
    dialog.SetExtraControlCreator(test);
    if (dialog.ShowModal() == wxID_OK) {
    	wxWindow *w=dialog.GetExtraControl();
    	wxCheckBox *testbtn=(wxCheckBox*)dialog.FindWindowById(ID_TEST_CHECK,w);
    	bool testval=testbtn->IsChecked();
    	m_last_movie=dialog.GetPath();
        wxString cmd=wxString("ffplay -fast ");
        if(testval)
        	cmd+=wxString("-autoexit ");
        cmd+=wxString("\"")+dialog.GetPath()+wxString("\"");
        // no ffplay (it isn't always installed with ffmpeg): the default
        // player (and no error box from wxExecute about it)
        long pid=0;
        {
        	wxLogNull nolog;
        	pid=wxExecute(cmd,wxEXEC_ASYNC|wxEXEC_HIDE_CONSOLE);
        }
        if(!pid)
        	wxLaunchDefaultApplication(dialog.GetPath());
    }
}

void VtxMovieDialog::OnSaveMovie(wxCommandEvent &event) {
	wxFileName last(m_last_movie);
    wxFileDialog dialog
                 (
                    this,
                    _T("Save Video File"),
                    last.GetPath(),
                    last.GetName(),
					_T("MPEG *.mp4|*.mp4|AVI *.avi|*.avi"),
                    wxFD_SAVE
                  );
    dialog.SetFilterIndex(m_last_ext==FILE_MP4?0:1);
    if (dialog.ShowModal() == wxID_OK) {
        m_last_ext=dialog.GetFilterIndex()==0?FILE_MP4:FILE_AVI;
        wxFileName out(dialog.GetPath());
        out.SetExt(m_last_ext==FILE_MP4?"mp4":"avi");
        m_last_movie=out.GetFullPath();

        // the frames Record saved (Scene::save_frame)
        char frames[MAXSTR];
        if(!TheScene->make_movie_dir(frames)){
        	wxMessageBox("No Movies folder","Save Video",wxOK|wxICON_ERROR,this);
        	return;
        }
        wxString in=wxString(frames)+FileUtil::separator+TheScene->movie_name()
        	+FileUtil::separator+"frame_%05d.jpg";
        // -framerate is an input option (before -i). H.264 needs even
        // sizes (the window may be odd), so round down to even
        wxString cmd=wxString::Format("ffmpeg -y -framerate %d -i \"",TheScene->movie_fps)+in+wxString("\"")
        	+wxString(" -vf scale=trunc(iw/2)*2:trunc(ih/2)*2");
        if(m_last_ext==FILE_MP4)
        	cmd+=wxString(" -c:v libx264 -crf 19 -pix_fmt yuv420p");
        else
        	cmd+=wxString(" -c:v mpeg4 -q:v 2");
        cmd+=wxString(" \"")+m_last_movie+wxString("\"");
        // no console window; say when it's done (it runs in the background)
        VideoProcess *proc=new VideoProcess(m_last_movie);
        long pid=0;
        {
        	wxLogNull nolog;
        	pid=wxExecute(cmd,wxEXEC_ASYNC|wxEXEC_HIDE_CONSOLE,proc);
        }
        if(!pid){
        	delete proc;
        	wxMessageBox("Could not run ffmpeg (is it installed and on the PATH?)\n"+cmd,
        		"Save Video",wxOK|wxICON_ERROR,this);
        }
    }
}
