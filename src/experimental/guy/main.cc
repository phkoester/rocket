// main.cc
//
// The guy executable links to Rocket.Gui and is a playground for quick and dirty GUI experiments.

#include <rocket/Process.h>
#include <rocket/version.h>
#include <rocket/cl/cl.h>
#include <rocket/codec/JsonCodec.h>
#include <rocket/nio/nio.h>

#include <rocket-gui/rocket-gui.h>

#include "platformer-wxwidgets/PlatformerPanel.h"

#include <fmt/ranges.h>

#include <wx/aboutdlg.h>
#include <wx/taskbar.h>
#include <wx/webview.h>
#include <wx/xrc/xmlres.h>

#include <functional>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

using namespace rocket;
using namespace rocket::gui;
using namespace std;

// Macros ---------------------------------------------------------------------------------------------------

#define COPYRIGHT "Copyright © 2024–2026 Philip Köster"

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr const char* FORM_HTML = R"(<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <title>Form</title>
</head>
<body>
  <form>
    <button type="button">Button A</button>
    <button type="button">Button B</button>
    <button type="button">Button C</button>
  </form>
  <p id="result"></p>
  <script>
    const result = document.getElementById("result");
    for (const button of document.querySelectorAll("button")) {
      button.addEventListener("click", async () => {
        try {
          const ok = await guy.call("messageBox", `${button.textContent} was clicked`, "Form");
          result.textContent = `${button.textContent}: ${ok ? "OK" : "Cancel"}`;
        } catch (e) {
          result.textContent = `Error: ${e.message}`;
        }
      });
    }
  </script>
</body>
</html>
)";

/// The name of the raw script message channel. wxWidgets assigns it to `window.<name>` itself, so the public
/// API lives under a different name.
constexpr const char* MESSAGE_HANDLER_NAME = "guyMessage";

/// Injected into every page. Defines `guy.call(name, ...args)`, which posts `[id, name, argsJson]` to C++
/// and returns a promise that C++ settles through `guy._settle(id, ok, value)`.
constexpr const char* BRIDGE_JS = R"(
(() => {
  const pending = new Map();
  let nextId = 1;
  window.guy = {
    call(name, ...args) {
      const id = nextId++;
      return new Promise((resolve, reject) => {
        pending.set(id, { resolve, reject });
        window.guyMessage.postMessage(JSON.stringify([id, name, JSON.stringify(args)]));
      });
    },
    _settle(id, ok, value) {
      const p = pending.get(id);
      if (p === undefined) {
        return;
      }
      pending.delete(id);
      if (ok) {
        p.resolve(value);
      } else {
        p.reject(new Error(value));
      }
    }
  };
})();
)";

const codec::JsonCodec jsonCodec;

// Local functions ------------------------------------------------------------------------------------------

template<typename T>
T
decodeJson(string_view json) {
  nio::StringSource in(json);
  auto result = jsonCodec.decode<T>(in);
  if (not result) {
    throw runtime_error(result.error().message);
  }
  return std::move(*result);
}

template<typename T>
string
encodeJson(const T& val) {
  nio::StringSink out;
  jsonCodec.encode(val, out);
  return out.str();
}

wxSize
initialFrameSize() {
  auto displaySize = wxGetDisplaySize();
  return { displaySize.x / 3, displaySize.y / 2 };
}

wxBitmapBundle
loadLogo(wxSize size = wxSize(192, 192)) {
  return loadSvg("logo.svg", size);
}

// `Pcl` ----------------------------------------------------------------------------------------------------

/// Parsed command line.
struct Pcl {
  optional<bool> help;
  optional<vector<string>> files;
  optional<bool> verbose;
  optional<bool> version;
};

Pcl pcl; // NOLINT

// `ScriptBridge` -------------------------------------------------------------------------------------------

/// Lets page scripts call bound C++ functions with `await guy.call(name, ...args)`.
///
/// Arguments are decoded from JSON into the parameter types of the bound function, and the return value is
/// encoded as JSON. A C++ exception rejects the promise with the exception's message.
struct ScriptBridge {
  explicit ScriptBridge(wxWebView* webView) : webView_(webView) {}

  /// Binds `fn` under `name`. The parameter and return types must be supported by `JsonCodec`.
  template<typename F>
  void
  bind(const string& name, F fn) {
    bindImpl(name, function(std::move(fn)));
  }

  /// Handles a raw message `[id, name, argsJson]` posted by `guy.call`.
  void
  dispatch(const wxString& message) {
    auto [id, name, argsJson] = decodeJson<tuple<u64, string, string>>(message.utf8_string());
    string value;
    bool ok = true;
    try {
      auto it = handlers_.find(name);
      if (it == handlers_.end()) {
        throw runtime_error(fmt::format("unknown function `{}`", name));
      }
      value = it->second(argsJson);
    } catch (const exception& e) {
      ok = false;
      value = encodeJson(string(e.what()));
    }
    webView_->RunScriptAsync(wxString::FromUTF8(fmt::format("guy._settle({}, {}, {});", id, ok, value)));
  }

private:

  /// Takes the JSON-encoded arguments and returns the JSON-encoded result.
  using Handler = function<string(string_view)>;

  template<typename R, typename... Args>
  void
  bindImpl(const string& name, function<R(Args...)> fn) {
    handlers_[name] = [name, fn = std::move(fn)](string_view argsJson) -> string {
      tuple<decay_t<Args>...> args;
      try {
        args = decodeJson<tuple<decay_t<Args>...>>(argsJson);
      } catch (const exception& e) {
        throw runtime_error(fmt::format("invalid arguments for `{}`: {}", name, e.what()));
      }
      if constexpr (is_void_v<R>) {
        apply(fn, std::move(args));
        return "null";
      } else {
        return encodeJson(apply(fn, std::move(args)));
      }
    };
  }

  unordered_map<string, Handler> handlers_;
  wxWebView* webView_;
};

} // namespace

// `GuyId` --------------------------------------------------------------------------------------------------

enum GuyId : u8 {
  ID_Hello = 1,
  ID_Back,
  ID_Forward,
  ID_Something,
  ID_WxWidgets,
  ID_Form,
  ID_Platformer
};

// `MyApp` decl ---------------------------------------------------------------------------------------------

struct MyApp : wxApp {
  int OnExit() override;

  bool OnInit() override;
};

// `MyFrame` decl -------------------------------------------------------------------------------------------

struct MyTaskBarIcon;

struct MyFrame : wxFrame {
  MyFrame();

private:

  void onAbout(wxCommandEvent& event);

  void onBack(wxCommandEvent& event);

  void onExit(wxCommandEvent& event);

  void onForm(wxCommandEvent& event);

  void onForward(wxCommandEvent& event);

  void onHello(wxCommandEvent& event);

  void onNavigated(wxWebViewEvent& event);

  void onPlatformer(wxCommandEvent& event);

  void onScriptMessage(wxWebViewEvent& event);

  void onWxWidgets(wxCommandEvent& event);

  /// Shows the web view in place of the platformer.
  void showWebView();

  void updateHistoryButtons();

  unique_ptr<wxTaskBarIcon> dockIcon_;
  guy::platformer::PlatformerPanel* platformer_ = nullptr;
  unique_ptr<ScriptBridge> scriptBridge_;
  unique_ptr<MyTaskBarIcon> taskBarIcon_;
  wxWebView* webView_ = nullptr;
};

// `MyTaskBarIcon` decl -------------------------------------------------------------------------------------

struct MyTaskBarIcon : wxTaskBarIcon {
  explicit MyTaskBarIcon(wxFrame* frame);

  wxMenu* CreatePopupMenu() override;

private:

  void onExit(wxCommandEvent& event);

  wxFrame* frame_;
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
  process().init(argc, argv, "Guy");

  const cl::OptionGroup general("General control");
  const cl::CommandLineConfig config {
    .usages={ "[OPTION]... [FILE]..." },
    .version=fmt::format("{} {}\n\n{}", "Rocket", rocket::VERSION_NAME, COPYRIGHT)
  };
  cl::CommandLine cl({
    cl::Option::help(&general, pcl.help),
    cl::Option::verbose(&general, pcl.verbose),
    cl::Option::version(&general, pcl.version),
  }, {
    cl::Parameter::make({ .description="a file", .name="FILE" }, pcl.files)
  }, config);

  cl.parse(process().args());

  nio::out.println("This is {}", process().name());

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
  "guy",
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

  auto* menuFile = new wxMenu;
  menuFile->Append(ID_Hello, "&Hello ...", "Say hello");
  menuFile->Append(ID_Something, "&Something (€, 👨‍👩‍👦) ...", "Do something");
  menuFile->AppendSeparator();
  menuFile->Append(wxID_EXIT, "E&xit", "Exit the application");

  auto* menuGo = new wxMenu;
  menuGo->Append(ID_Back, "&Back\tAlt+Left", "Go back");
  menuGo->Append(ID_Forward, "&Forward\tAlt+Right", "Go forward");
  menuGo->AppendSeparator();
  menuGo->Append(ID_WxWidgets, "&wxWidgets", "Load the wxWidgets website");
  menuGo->Append(ID_Form, "F&orm", "Show a form");
  menuGo->AppendSeparator();
  menuGo->Append(ID_Platformer, "&Platformer (wxWidgets)", "Play a platformer drawn with wxWidgets");

  auto* menuHelp = new wxMenu;
  menuHelp->Append(wxID_ABOUT, "&About", "About the application");

  auto* menuBar = new wxMenuBar;
  menuBar->Append(menuFile, "&File");
  menuBar->Append(menuGo, "&Go");
  menuBar->Append(menuHelp, "&Help");

  SetMenuBar(menuBar);

  CreateStatusBar();
  SetStatusText("Welcome to wxWidgets!");

  taskBarIcon_ = make_unique<MyTaskBarIcon>(this);

#ifdef __WXOSX__
  // macOS ignores frame icons. The Dock shows the application icon, which a bare executable does not have
  const wxBitmapBundle dockLogo = loadLogo(wxSize(512, 512));
  if (dockLogo.IsOk()) {
    dockIcon_ = make_unique<wxTaskBarIcon>(wxTBI_DOCK);
    dockIcon_->SetIcon(dockLogo, "guy");
  }
#endif

  Bind(wxEVT_MENU, &MyFrame::onAbout, this, wxID_ABOUT);
  Bind(wxEVT_MENU, &MyFrame::onExit, this, wxID_EXIT);

  Bind(wxEVT_MENU, &MyFrame::onHello, this, ID_Hello);
  Bind(wxEVT_MENU, &MyFrame::onPlatformer, this, ID_Platformer);

  webView_ = wxWebView::New(this, wxID_ANY, "https://wxwidgets.org");
  if (webView_ == nullptr) {
    SetStatusText("The web view backend is not available");
    return;
  }
  // Makes `guy.call()` available to page scripts
  if (webView_->AddScriptMessageHandler(MESSAGE_HANDLER_NAME)) {
    webView_->AddUserScript(BRIDGE_JS);
    scriptBridge_ = make_unique<ScriptBridge>(webView_);
    scriptBridge_->bind("messageBox", [this](const string& text, const string& title) {
      const int answer = wxMessageBox(
        wxString::FromUTF8(text), wxString::FromUTF8(title), wxOK | wxCANCEL | wxICON_INFORMATION, this);
      return answer == wxOK;
    });
  } else {
    SetStatusText("The web view backend does not support script messages");
  }

  wxToolBar* toolBar = CreateToolBar(wxTB_DEFAULT_STYLE | wxTB_HORZ_TEXT);
  addTool(toolBar, ID_Back, "", "back.svg", "Go Back\tAlt+Left");
  addTool(toolBar, ID_Forward, "", "forward.svg", "Go Forward\tAlt+Right");
  toolBar->Realize();
  updateHistoryButtons();

  // Keyboard accelerators are delivered as menu commands; toolbar clicks stay tool events
  wxAcceleratorEntry entries[] = { // NOLINT
    wxAcceleratorEntry(wxACCEL_ALT, WXK_LEFT, ID_Back),
    wxAcceleratorEntry(wxACCEL_ALT, WXK_RIGHT, ID_Forward)
  };
  SetAcceleratorTable(wxAcceleratorTable(size(entries), entries)); // NOLINT

  Bind(wxEVT_MENU, &MyFrame::onBack, this, ID_Back);
  Bind(wxEVT_MENU, &MyFrame::onForward, this, ID_Forward);

  Bind(wxEVT_TOOL, &MyFrame::onBack, this, ID_Back);
  Bind(wxEVT_TOOL, &MyFrame::onForward, this, ID_Forward);

  Bind(wxEVT_WEBVIEW_NAVIGATED, &MyFrame::onNavigated, this, webView_->GetId());
  Bind(wxEVT_WEBVIEW_LOADED, &MyFrame::onNavigated, this, webView_->GetId());
  Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, &MyFrame::onScriptMessage, this, webView_->GetId());

  Bind(wxEVT_MENU, &MyFrame::onWxWidgets, this, ID_WxWidgets);
  Bind(wxEVT_MENU, &MyFrame::onForm, this, ID_Form);

  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(webView_, 1, wxEXPAND);
  SetSizer(sizer);
}

void
MyFrame::onAbout([[maybe_unused]] wxCommandEvent& ev) {
  string description = fmt::format("This is {}.", process().name());
  if (pcl.files) {
    description += fmt::format("\n\nFiles from the command line: {}", *pcl.files);
  }

  wxAboutDialogInfo info;
  info.SetCopyright(COPYRIGHT);
  info.SetDescription(description);
  info.SetName(process().name());
  info.SetVersion(fmt::format("Version {}", rocket::VERSION_NAME));
  info.SetWebSite("https://github.com/phkoester/rocket");

  const wxBitmapBundle logo = loadLogo();
  if (logo.IsOk()) {
    info.SetIcon(logo);
  }

  wxAboutBox(info, this);
}

void
MyFrame::onBack([[maybe_unused]] wxCommandEvent& ev) {
  showWebView();
  if (webView_->CanGoBack()) {
    webView_->GoBack();
  }
}

void
MyFrame::onExit([[maybe_unused]] wxCommandEvent& ev) {
  Close(true);
}

void
MyFrame::onForm([[maybe_unused]] wxCommandEvent& ev) {
  showWebView();
  webView_->SetPage(FORM_HTML, "");
}

void
MyFrame::onForward([[maybe_unused]] wxCommandEvent& ev) {
  showWebView();
  if (webView_->CanGoForward()) {
    webView_->GoForward();
  }
}

void
MyFrame::onHello([[maybe_unused]] wxCommandEvent& ev) {
  wxLogMessage("Hello world from wxWidgets!");
}

void
MyFrame::onNavigated([[maybe_unused]] wxWebViewEvent& ev) {
  updateHistoryButtons();
}

void
MyFrame::onPlatformer([[maybe_unused]] wxCommandEvent& ev) {
  if (platformer_ == nullptr) {
    platformer_ = new guy::platformer::PlatformerPanel(this);
    wxSizer* sizer = GetSizer();
    if (sizer == nullptr) {
      // Without a web view, the frame has no sizer yet
      sizer = new wxBoxSizer(wxVERTICAL);
      SetSizer(sizer);
    }
    sizer->Add(platformer_, 1, wxEXPAND);
  }
  if (webView_ != nullptr) {
    webView_->Hide();
  }
  platformer_->Show();
  Layout();
  platformer_->start();
  SetStatusText("Arrows or left stick: move and climb · Space or A: jump · Ctrl or X: strike · Esc: pause");
}

void
MyFrame::onScriptMessage(wxWebViewEvent& ev) {
  if (scriptBridge_ == nullptr) {
    return;
  }
  // Leave the backend's callback before running bound functions, which may open modal dialogs
  CallAfter([this, message = ev.GetString()] {
    try {
      scriptBridge_->dispatch(message);
    } catch (const exception& e) {
      wxLogWarning("cannot dispatch script message: %s", e.what());
    }
  });
}

void
MyFrame::onWxWidgets([[maybe_unused]] wxCommandEvent& ev) {
  showWebView();
  webView_->LoadURL("https://wxwidgets.org");
}

void
MyFrame::showWebView() {
  if (platformer_ == nullptr || not platformer_->IsShown()) {
    return;
  }
  platformer_->stop();
  platformer_->Hide();
  webView_->Show();
  Layout();
  SetStatusText("");
}

void
MyFrame::updateHistoryButtons() {
  wxToolBar* toolBar = GetToolBar();
  if (toolBar == nullptr || webView_ == nullptr) {
    return;
  }
  toolBar->EnableTool(ID_Back, webView_->CanGoBack());
  toolBar->EnableTool(ID_Forward, webView_->CanGoForward());
}

// `MyTaskBarIcon` impl -------------------------------------------------------------------------------------

MyTaskBarIcon::MyTaskBarIcon(wxFrame* frame) : frame_(frame) {
  Bind(wxEVT_MENU, &MyTaskBarIcon::onExit, this, wxID_EXIT);

  wxBitmapBundle icon = loadLogo(wxSize(24, 24));
  if (not icon.IsOk()) {
    icon = wxArtProvider::GetBitmapBundle(wxART_EXECUTABLE_FILE, wxART_OTHER, wxSize(16, 16));
  }
  SetIcon(icon, process().name());
}

wxMenu*
MyTaskBarIcon::CreatePopupMenu() {
  auto* menu = new wxMenu;
  menu->Append(wxID_EXIT, "E&xit");
  return menu;
}

void
MyTaskBarIcon::onExit([[maybe_unused]] wxCommandEvent& ev) {
  frame_->Close(true);
}

// `main` ---------------------------------------------------------------------------------------------------

wxIMPLEMENT_APP(MyApp);

// EOF
