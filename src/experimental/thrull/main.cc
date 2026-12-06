// main.cc
//
// The thrull executable links to Rocket.Gui and is a platformer drawn with the 2D drawing primitives of
// wxWidgets.

#include "GamePanel.h"
#include "Audio.h"

#include <rocket/Process.h>
#include <rocket/version.h>
#include <rocket/cl/cl.h>

#include <rocket-gui/rocket-gui.h>

#include <wx/aboutdlg.h>
#include <wx/taskbar.h>
#include <wx/xrc/xmlres.h>

#include <memory>

using namespace rocket;
using namespace rocket::gui;
using namespace std;

// Macros ---------------------------------------------------------------------------------------------------

#define COPYRIGHT "Copyright © 2026 Philip Köster"

namespace {

// Local functions ------------------------------------------------------------------------------------------

wxSize
initialFrameSize() {
  auto displaySize = wxGetDisplaySize();
  return { displaySize.x / 2, displaySize.y / 2 };
}

wxBitmapBundle
loadLogo(wxSize size = wxSize(192, 192)) {
  return loadSvg("logo.svg", size);
}

// `Pcl` ----------------------------------------------------------------------------------------------------

/// Parsed command line.
struct Pcl {
  optional<bool> help;
  optional<bool> verbose;
  optional<bool> version;
};

Pcl pcl; // NOLINT

} // namespace

// `ThrullId` -----------------------------------------------------------------------------------------------

enum ThrullId : u8 {
  ID_NewGame = 1,
  ID_Music
};

// `MyApp` decl ---------------------------------------------------------------------------------------------

struct MyApp : wxApp {
  int OnExit() override;

  bool OnInit() override;
};

// `MyFrame` decl -------------------------------------------------------------------------------------------

struct MyFrame : wxFrame {
  MyFrame();

private:

  void onAbout(wxCommandEvent& event);

  void onExit(wxCommandEvent& event);

  void onMusic(wxCommandEvent& event);

  void onNewGame(wxCommandEvent& event);

  unique_ptr<wxTaskBarIcon> dockIcon_;
  /// Before the panel, which uses it.
  thrull::Audio audio_;
  thrull::GamePanel* gamePanel_ = nullptr;
};

// Functions ------------------------------------------------------------------------------------------------

void InitXmlResource();

// `MyApp` impl ---------------------------------------------------------------------------------------------

int
MyApp::OnExit() {
  process().exit(EXIT_SUCCESS);
}

bool
MyApp::OnInit() {
  process().init(argc, argv, "Thrull");

  const cl::OptionGroup general("General control");
  const cl::CommandLineConfig config {
    .usages={ "[OPTION]..." },
    .version=fmt::format("{} {}\n\n{}", "Rocket", rocket::VERSION_NAME, COPYRIGHT)
  };
  cl::CommandLine cl({
    cl::Option::help(&general, pcl.help),
    cl::Option::verbose(&general, pcl.verbose),
    cl::Option::version(&general, pcl.version),
  }, {}, config);

  cl.parse(process().args());

  wxXmlResource::Get()->InitAllHandlers();
  InitXmlResource();

  auto* frame = new MyFrame();
  frame->Show(true);
  return true;
}

// `MyFrame` impl -------------------------------------------------------------------------------------------

MyFrame::MyFrame() : wxFrame(
  nullptr,
  wxID_ANY,
  "Thrull",
  wxPoint(50, 50),
  initialFrameSize()) {
  const wxBitmapBundle logo = loadLogo();
  if (logo.IsOk()) {
    wxIconBundle icons;
    for (const int size : { 16, 32, 48, 64, 128, 256, 512 }) {
      icons.AddIcon(logo.GetIcon(wxSize(size, size)));
    }
    SetIcons(icons);
  }

  auto* menuGame = new wxMenu;
  menuGame->Append(ID_NewGame, "&New Game\tCtrl+N", "Restart the level");
  menuGame->AppendCheckItem(ID_Music, "&Music\tCtrl+M", "Play the background music");
  menuGame->Check(ID_Music, audio_.musicEnabled());
  menuGame->AppendSeparator();
  menuGame->Append(wxID_EXIT, "E&xit", "Exit the game");

  auto* menuHelp = new wxMenu;
  menuHelp->Append(wxID_ABOUT, "&About", "About the game");

  auto* menuBar = new wxMenuBar;
  menuBar->Append(menuGame, "&Game");
  menuBar->Append(menuHelp, "&Help");

  SetMenuBar(menuBar);

  CreateStatusBar();
  SetStatusText("Arrows or left stick: move and climb · Space or A: jump · Ctrl or X: strike · Esc: pause");

#ifdef __WXOSX__
  // macOS ignores frame icons. The Dock shows the application icon, which a bare executable does not have
  const wxBitmapBundle dockLogo = loadLogo(wxSize(512, 512));
  if (dockLogo.IsOk()) {
    dockIcon_ = make_unique<wxTaskBarIcon>(wxTBI_DOCK);
    dockIcon_->SetIcon(dockLogo, "Thrull");
  }
#endif

  Bind(wxEVT_MENU, &MyFrame::onAbout, this, wxID_ABOUT);
  Bind(wxEVT_MENU, &MyFrame::onExit, this, wxID_EXIT);
  Bind(wxEVT_MENU, &MyFrame::onMusic, this, ID_Music);
  Bind(wxEVT_MENU, &MyFrame::onNewGame, this, ID_NewGame);

  gamePanel_ = new thrull::GamePanel(this, audio_);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(gamePanel_, 1, wxEXPAND);
  SetSizer(sizer);
  gamePanel_->start();
}

void
MyFrame::onAbout([[maybe_unused]] wxCommandEvent& ev) {
  wxAboutDialogInfo info;
  info.SetCopyright(COPYRIGHT);
  info.SetDescription(
    "A dwarf, an axe and the Hollow Roots.\n\nDrawn with the 2D drawing primitives of wxWidgets.");
  info.SetName(process().name());
  info.SetVersion(fmt::format("Version {}", rocket::VERSION_NAME));
  info.SetWebSite("https://github.com/phkoester/rocket");

  const wxBitmapBundle logo = loadLogo();
  if (logo.IsOk()) {
    info.SetIcon(logo);
  }

  wxAboutBox(info, this);
  gamePanel_->start();
}

void
MyFrame::onExit([[maybe_unused]] wxCommandEvent& ev) {
  Close(true);
}

void
MyFrame::onMusic(wxCommandEvent& ev) {
  audio_.setMusicEnabled(ev.IsChecked());
  gamePanel_->start();
}

void
MyFrame::onNewGame([[maybe_unused]] wxCommandEvent& ev) {
  gamePanel_->restart();
  gamePanel_->start();
}

// `main` ---------------------------------------------------------------------------------------------------

wxIMPLEMENT_APP(MyApp);

// EOF
