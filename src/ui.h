// Shared GUI state and drawing helpers (dark theme, custom-drawn with GDI+).
#pragma once
#include "catalog.h"
#include "engine.h"
#include "renderer.h"
#include "settings.h"

#include <commctrl.h>
#include <commdlg.h>

#include <memory>

using namespace Gdiplus;

constexpr float kWinW = 1240, kWinH = 780, kBottom = 756;
constexpr UINT WM_APP_FRAME = WM_APP + 1;
constexpr UINT WM_APP_TRAY = WM_APP + 2;
constexpr UINT WM_APP_ENDEDIT = WM_APP + 3;
enum : UINT_PTR { TIMER_EDIT = 1, TIMER_PUSH, TIMER_SAVE, TIMER_TOAST };

namespace col {
constexpr ARGB bg = 0xFF101217;
constexpr ARGB sidebar = 0xFF0B0D11;
constexpr ARGB card = 0xFF171A20;
constexpr ARGB cardBorder = 0xFF242831;
constexpr ARGB input = 0xFF0E1015;
constexpr ARGB inputBorder = 0xFF2A2F38;
constexpr ARGB btn = 0xFF252A34;
constexpr ARGB btnHover = 0xFF2F3541;
constexpr ARGB btnPress = 0xFF1D2129;
constexpr ARGB navHover = 0xFF15181E;
constexpr ARGB navSel = 0xFF1B1F27;
constexpr ARGB text = 0xFFE8EAED;
constexpr ARGB dim = 0xFF9AA1AD;
constexpr ARGB faint = 0xFF697180;
constexpr ARGB accent = 0xFF22D3EE;
constexpr ARGB accentHover = 0xFF67E8F9;
constexpr ARGB accentText = 0xFF052530;
constexpr ARGB green = 0xFF34D399;
constexpr ARGB amber = 0xFFFBBF24;
constexpr ARGB red = 0xFFF87171;
constexpr ARGB pink = 0xFFF472B6;
constexpr ARGB track = 0xFF2A2F38;
}  // namespace col

// Segoe Fluent Icons / MDL2 Assets glyphs
namespace ico {
constexpr const wchar_t* dash = L"\xEC4A";
constexpr const wchar_t* image = L"\xE91B";
constexpr const wchar_t* text = L"\xE8D2";
constexpr const wchar_t* layout = L"\xF246";
constexpr const wchar_t* settings = L"\xE713";
constexpr const wchar_t* bright = L"\xE706";
constexpr const wchar_t* rotate = L"\xE7AD";
constexpr const wchar_t* refresh = L"\xE72C";
constexpr const wchar_t* power = L"\xE7E8";
constexpr const wchar_t* folder = L"\xE838";
constexpr const wchar_t* color = L"\xE790";
constexpr const wchar_t* info = L"\xE946";
constexpr const wchar_t* warn = L"\xE7BA";
constexpr const wchar_t* edit = L"\xE70F";
constexpr const wchar_t* monitor = L"\xE7F4";
constexpr const wchar_t* disk = L"\xEDA2";
constexpr const wchar_t* clock = L"\xE823";
constexpr const wchar_t* chart = L"\xE9F9";
constexpr const wchar_t* layers = L"\xE81E";
constexpr const wchar_t* pulse = L"\xE9D9";
constexpr const wchar_t* sliders = L"\xE9E9";
constexpr const wchar_t* temp = L"\xE9CA";
constexpr const wchar_t* chip = L"\xE950";
constexpr const wchar_t* net = L"\xE968";
constexpr const wchar_t* search = L"\xE721";
constexpr const wchar_t* undo = L"\xE7A7";
constexpr const wchar_t* redo = L"\xE7A6";
constexpr const wchar_t* del = L"\xE74D";
constexpr const wchar_t* copy = L"\xE8C8";
constexpr const wchar_t* sort = L"\xE8CB";
constexpr const wchar_t* grid = L"\xF0E2";
constexpr const wchar_t* move = L"\xE7C2";
constexpr const wchar_t* circle = L"\xEA3A";
constexpr const wchar_t* lock = L"\xE72E";
constexpr const wchar_t* unlock = L"\xE785";
constexpr const wchar_t* eye = L"\xE890";
constexpr const wchar_t* eyeOff = L"\xED1A";
constexpr const wchar_t* plus = L"\xE710";
constexpr const wchar_t* close = L"\xE711";
constexpr const wchar_t* save = L"\xE74E";
constexpr const wchar_t* open = L"\xE8E5";
constexpr const wchar_t* alignL = L"\xE8E4";
constexpr const wchar_t* alignC = L"\xE8E3";
constexpr const wchar_t* alignR = L"\xE8E2";
constexpr const wchar_t* sparkle = L"\xF4A5";
constexpr const wchar_t* keyboard = L"\xE765";
}  // namespace ico

enum Page { PG_DASH = 0, PG_IMAGE, PG_TEXT, PG_DESIGNER, PG_SETTINGS };

enum Id : int {
  ID_NONE = 0,
  ID_NAV,
  ID_RECONNECT,
  ID_QUIT,
  ID_DASH_BG_BROWSE,
  ID_DASH_BG_CLEAR,
  ID_SW_CPU,
  ID_SW_GPU,
  ID_SW_RAM,
  ID_DISK,
  ID_IMG_DROP,
  ID_IMG_FIT,
  ID_SW_IMGBG,
  ID_TXT_VAR,
  ID_TXT_SIZE,
  ID_TXT_BOLD,
  ID_SW_TXT,
  ID_SW_TXTBG,
  ID_BRIGHT,
  ID_SCREEN_OFF,
  ID_ROT,
  ID_FPS,
  ID_QUALITY,
  ID_AUTOSTART,
  ID_STARTMIN,
  ID_OPEN_DESIGNER,
  // Designer (handled in designer.cpp)
  ID_D_FIRST = 100,
  ID_D_TAB,
  ID_D_SEARCH,
  ID_D_TOOL,
  ID_D_ADD_TILE,
  ID_D_PRESET,
  ID_D_TEMPLATE,
  ID_D_LAYER,
  ID_D_LAYER_EYE,
  ID_D_LAYER_LOCK,
  ID_D_SEL_ACTION,
  ID_D_NUM,
  ID_D_TEXT,
  ID_D_COLOR,
  ID_D_BOOL,
  ID_D_CHOICE,
  ID_D_DATA,
  ID_D_DATA_EDIT,
  ID_D_ICON,
  ID_D_FONT,
  ID_D_FILE,
  ID_D_FILE_CLEAR,
  ID_D_INSERT_DATA,
  ID_D_BG_COLOR,
  ID_D_BG2,
  ID_D_BG_STYLE,
  ID_D_BG_IMG,
  ID_D_BG_IMG_CLEAR,
  ID_D_BG_FIT,
  ID_D_BG_DIM,
  ID_D_FILE_OPEN,
  ID_D_FILE_SAVEAS,
  ID_D_FILE_FOLDER,
  ID_D_ADD_HINT,
};

struct Hit {
  int id = 0, idx = -1;
  RectF rc;
  bool slider = false;
  float vmin = 0, vmax = 0, x0 = 0, x1 = 0;
};

struct Fonts {
  std::unique_ptr<Font> brand, brandSub, title, sub, section, nav, navSel, cardTitle, body, bodySemi, caption,
      captionSemi, value, pill, inputLg, icon, iconSm, iconXs, iconLg, iconXl;
};

struct App {
  HINSTANCE inst = nullptr;
  HWND hwnd = nullptr;
  float scale = 1.f;
  Settings s;
  std::wstring settingsPath;
  Engine engine;
  int page = PG_DASH;

  std::vector<Hit> hits;
  int hotId = 0, hotIdx = -1, activeId = 0, activeIdx = -1;
  bool tracking = false;
  bool fullDirty = true;
  bool clipHits = false;
  RectF hitClip;

  HDC memDC = nullptr;
  HBITMAP memBmp = nullptr;
  HGDIOBJ memOld = nullptr;
  int bufW = 0, bufH = 0;

  HWND edit = nullptr;  // Text page editor
  HFONT editFont = nullptr;
  HBRUSH editBrush = nullptr;
  bool editFocus = false;

  Fonts f;
  HICON iconBig = nullptr, iconSmall = nullptr;
  bool trayAdded = false, trayHintShown = false;
  UINT taskbarCreatedMsg = 0;
  bool screenOff = false;
  int brightnessBeforeOff = 100;
  std::vector<wchar_t> disks;

  Engine::Status lastStatus;
  bool haveStatus = false;

  std::wstring imgInfoPath, imgInfoLine;
  bool imgInfoOk = false;
};
extern App g;

extern const ARGB kAccentPalette[9];
extern const ARGB kBgPalette[8];
extern const wchar_t kImageFilter[];

// ---- ui.cpp
float S(float v);
RectF R(float x, float y, float w, float h);
Color C(ARGB c);
Color CA(ARGB c, BYTE a);
RectF Inflate(RectF r, float dx, float dy);
void CreateFonts();
void RoundPath(GraphicsPath& p, const RectF& r, float rad);
void FillRound(Graphics& gr, const RectF& r, float rad, ARGB c);
void StrokeRound(Graphics& gr, const RectF& r, float rad, ARGB c, float w = 1.f);
// ha: 0 left, 1 center, 2 right - va: 0 top, 1 middle, 2 bottom
void Str(Graphics& gr, const std::wstring& s, const Font* f, ARGB c, const RectF& r, int ha = 0, int va = 1,
         bool wrap = false);
float TextW(Graphics& gr, const std::wstring& s, const Font* f);
void Icon(Graphics& gr, const wchar_t* glyph, const Font* f, ARGB c, float cx, float cy);
bool Hot(int id, int idx = -1);
bool Pressed(int id, int idx = -1);
void AddHit(int id, int idx, const RectF& rc);
void AddHitEx(Hit h);
const Hit* HitAt(float x, float y);
const Hit* FindHit(int id, int idx);
std::wstring FileNameOf(const std::wstring& p);

void Card(Graphics& gr, const RectF& r, const wchar_t* icon, const std::wstring& title);
void Button(Graphics& gr, int id, const RectF& r, const std::wstring& label, const wchar_t* icon = nullptr,
            bool primary = false, int idx = -1);
void IconButton(Graphics& gr, int id, int idx, const RectF& r, const wchar_t* glyph, bool on = false,
                bool enabled = true);
void InputBox(Graphics& gr, const RectF& r, bool focus = false);
void Toggle(Graphics& gr, int id, const RectF& row, const std::wstring& label, const std::wstring& desc, bool on,
            int idx = -1);
void Slider(Graphics& gr, int id, const RectF& r, const std::wstring& label, float v, float vmin, float vmax,
            const std::wstring& valueText, bool muted = false);
void Segmented(Graphics& gr, int id, const RectF& r, const std::vector<std::wstring>& opts, int sel, int idxBase = 0);
void Swatches(Graphics& gr, int id, float x, float y, const ARGB* pal, int n, ARGB current, int idxBase = 0,
              float size = 20, bool allowNone = false);
void Chip(Graphics& gr, int id, int idx, const RectF& r, const std::wstring& label);
void Section(Graphics& gr, const std::wstring& label, float x, float y);

bool PickColor(ARGB* c);
bool PickFile(const wchar_t* filter, const std::wstring& current, std::wstring* out);
bool PickSaveFile(const wchar_t* filter, const std::wstring& current, const wchar_t* defExt, std::wstring* out);
void OpenWithShell(const wchar_t* verb, const std::wstring& file, const std::wstring& params = L"");
void InvalidateAll();
void Apply(bool save = true);

// ---- gui_main.cpp
void GoToPage(int page);
void SetScreenOff(bool off);

// ---- designer.cpp
void DesignerInit();
void DesignerPaint(Graphics& gr);
bool DesignerMouseDown(float x, float y, bool dbl);
bool DesignerDragging();
void DesignerMouseMove(float x, float y);
void DesignerMouseUp(float x, float y);
void DesignerHover(float x, float y);
bool DesignerWheel(float x, float y, int delta);
bool DesignerKey(WPARAM vk);
LPCWSTR DesignerCursor(float x, float y);
void DesignerClick(int id, int idx);
void DesignerSlider(int id, float v, bool final);
bool DesignerContextMenu(float x, float y);
void DesignerDrop(const std::wstring& path, float x, float y);
void DesignerOpenFile(const std::wstring& path);
void DesignerTimer(UINT_PTR id);
void DesignerFrame();
void DesignerFlush();
bool DesignerOwnsEdit(HWND h);
void DesignerEditChanged();
void DesignerEndEdit(bool commit);
int DesignerSelectionCount();
void DesignerUseResult(const SearchResult& r, SearchScope scope, const std::wstring& key, int mode);
void RunAction(const std::wstring& id, bool hasNumber, double number);
void ShowToast(const std::wstring& msg);

// ---- palette.cpp
enum { PAL_SET = 0, PAL_INSERT = 1 };
void OpenPalette(SearchScope scope, const std::wstring& propKey = L"", int mode = PAL_SET);
void ClosePalette();
bool PaletteIsOpen();
void PalettePaint(Graphics& gr);
void PaletteMouseDown(float x, float y);
void PaletteMouseMove(float x, float y);
void PaletteWheel(int delta);
bool PaletteKey(WPARAM vk);
void PaletteChar(wchar_t c);
