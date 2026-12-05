/** \file
 * \brief WinUI Driver - Common Function Declarations
 *
 * - ih->handle stores the native widget directly (raw COM pointer for WinUI controls, HWND for dialogs).
 * - Auxiliary data (event tokens, etc.) is stored in IUP attributes as pointers to small structs allocated per-control.
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPWINUI_DRV_H
#define __IUPWINUI_DRV_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "iup.h"

#ifndef __IUP_OBJECT_H
#include "iup_object.h"
#endif

/****************************************************************************
 * Macros and Type Definitions
 ****************************************************************************/

#define iupwinuiColorFromDouble(_x) (static_cast<int>((_x)*255.0))
#define iupwinuiColorToDouble(_x) (static_cast<double>(_x)/255.0)

/****************************************************************************
 * Color Management
 ****************************************************************************/

IUP_DRV_API void iupwinuiSetBgColor(InativeHandle* handle, unsigned char r, unsigned char g, unsigned char b);
IUP_DRV_API void iupwinuiSetFgColor(InativeHandle* handle, unsigned char r, unsigned char g, unsigned char b);

/****************************************************************************
 * Widget Management
 ****************************************************************************/

IUP_DRV_API void iupwinuiAddToParent(Ihandle* ih);
IUP_DRV_API void iupwinuiRemoveFromParent(Ihandle* ih);
IUP_DRV_API void iupwinuiTipsDestroy(Ihandle* ih);

/****************************************************************************
 * Focus Management
 ****************************************************************************/

IUP_DRV_API void iupwinuiSetCanFocus(void* widget, int can);
IUP_DRV_API void iupwinuiFocusInOutEvent(Ihandle* ih, int got);
IUP_DRV_API int iupwinuiIsInCurrentTab(Ihandle* ih);

/****************************************************************************
 * Key Input Handling
 ****************************************************************************/

IUP_DRV_API int iupwinuiKeyDecode(int keyval, int extended);
IUP_DRV_API int iupwinuiKeyIsExtended(int code);
IUP_DRV_API int iupwinuiMenuActivateAccel(Ihandle* ih_dialog, int code);
IUP_DRV_API int iupwinuiKeyEvent(Ihandle* ih, int wincode, int extended, int press);
IUP_DRV_API void iupwinuiKeySetDispatched(int wincode);
IUP_DRV_API int iupwinuiKeyIsDispatched(int wincode);
IUP_DRV_API void iupwinuiButtonKeySetStatus(int modifiers, int button, char* status, int doubleclick);

/****************************************************************************
 * Font Management
 ****************************************************************************/

IUP_DRV_API char* iupwinuiGetFontAttrib(Ihandle* ih);
IUP_DRV_API int iupwinuiSetFontAttrib(Ihandle* ih, const char* value);
IUP_DRV_API float iupwinuiFontGetMultilineLineHeightF(Ihandle* ih);

/****************************************************************************
 * System Utilities
 ****************************************************************************/

IUP_DRV_API void iupwinuiSetGlobalColors(void);

/****************************************************************************
 * Application Management
 ****************************************************************************/

IUP_DRV_API void* iupwinuiGetDispatcherQueue(void);
IUP_DRV_API void iupwinuiLoopCleanup(void);
IUP_DRV_API void iupwinuiTimerStopAll(void);
IUP_DRV_API BOOL iupwinuiContentPreTranslateMessage(const MSG* msg);
IUP_DRV_API void iupwinuiProcessPendingMessages(void);
IUP_DRV_API void iupwinuiBringWindowToForeground(HWND hwnd);
IUP_DRV_API Ihandle* iupwinuiDialogFromHwnd(HWND hwnd);
IUP_DRV_API void iupwinuiHwndHostRemove(Ihandle* ih);


#ifdef __cplusplus
}

#include "pch.h"
#include <string>
#include <memory>
#include <vector>
#include "iup_attrib.h"

struct IDWriteFactory;
extern IDWriteFactory* winui_dwrite_factory;
extern float winui_screen_dpi;

#define iupWINUI_PT2PIXEL(_pt, _dpi) ((_pt) * (_dpi) / 72.0f)

/****************************************************************************
 * Handle Type Check
 *
 * ih->handle is a raw COM pointer, except for Dialog, GLCanvas and WebBrowser
 * which store a raw HWND.
 ****************************************************************************/

inline bool winuiHandleIsHWND(Ihandle* ih)
{
  return IupClassMatch(ih, "dialog") ||
         (iupAttribGet(ih, "_IUP_GLCONTROLDATA") != nullptr && !IupClassMatch(ih, "glbackgroundbox")) ||
         IupClassMatch(ih, "webbrowser");
}

/****************************************************************************
 * String Conversion Helpers (C++ only)
 ****************************************************************************/

IUP_DRV_API winrt::hstring iupwinuiStringToHString(const char* str);
IUP_DRV_API char* iupwinuiHStringToString(const winrt::hstring& str);
IUP_DRV_API std::wstring iupwinuiStringToWString(const char* str);
IUP_DRV_API int iupwinuiStrUnitToChar(const winrt::hstring& str, int unit);
IUP_DRV_API int iupwinuiStrCharToUnit(const winrt::hstring& str, int pos);

/****************************************************************************
 * Mnemonic Processing Helper
 ****************************************************************************/

IUP_DRV_API winrt::hstring iupwinuiProcessMnemonic(const char* str, char* c);
IUP_DRV_API void iupwinuiSetMnemonicText(winrt::Microsoft::UI::Xaml::Controls::TextBlock const& tb, const char* title, char* c);
IUP_DRV_API void iupwinuiSetAutomationName(Ihandle* ih, const char* title);
IUP_DRV_API winrt::hstring iupwinuiTextBlockText(winrt::Microsoft::UI::Xaml::Controls::TextBlock const& tb);
IUP_DRV_API int iupwinuiShowAccelCues();
IUP_DRV_API void iupwinuiRefreshAccelCues();
IUP_DRV_API void iupwinuiSetAccelCueAlt(int down);

/****************************************************************************
 * Parent Canvas Helper
 ****************************************************************************/

IUP_DRV_API double iupwinuiGetScale(Ihandle* ih);
IUP_DRV_API UINT iupwinuiGetDpi(Ihandle* ih);
IUP_DRV_API winrt::Microsoft::UI::Xaml::Controls::Canvas iupwinuiGetParentCanvas(Ihandle* ih);
IUP_DRV_API winrt::Microsoft::UI::Xaml::Controls::ScrollViewer iupwinuiFindScrollViewer(winrt::Microsoft::UI::Xaml::DependencyObject const& parent);
IUP_DRV_API char* iupwinuiScrollViewerVisible(winrt::Microsoft::UI::Xaml::Controls::ScrollViewer const& sv);

IUP_DRV_API void iupwinuiUpdateControlFont(Ihandle* ih, winrt::Microsoft::UI::Xaml::Controls::Control control);
IUP_DRV_API void iupwinuiSetStateBrushes(Ihandle* ih, winrt::Microsoft::UI::Xaml::FrameworkElement const& fe, const wchar_t* const* keys, int count, winrt::Windows::UI::Color color);
IUP_DRV_API void iupwinuiApplyAccent(Ihandle* ih);
IUP_DRV_API void iupwinuiReleaseStateBrushes(Ihandle* ih);
IUP_DRV_API void iupwinuiUpdateTextBlockFont(Ihandle* ih, winrt::Microsoft::UI::Xaml::Controls::TextBlock textBlock);
IUP_DRV_API void iupwinuiUpdateTextBlockFontStr(winrt::Microsoft::UI::Xaml::Controls::TextBlock textBlock, const char* value, Ihandle* ih);

IUP_DRV_API void iupwinuiApplyMarkupToTextBlock(winrt::Microsoft::UI::Xaml::Controls::TextBlock textBlock, const char* value);
IUP_DRV_API void iupwinuiMeasureMarkupText(Ihandle* ih, const char* markup, int* w, int* h);

void winuiDialogSetMenuBar(Ihandle* ih, winrt::Microsoft::UI::Xaml::Controls::MenuBar menuBar);

winrt::Windows::Foundation::Collections::IVector<winrt::Microsoft::UI::Xaml::Controls::MenuFlyoutItemBase> winuiMenuGetItemsCollection(Ihandle* menu);

IUP_DRV_API void iupwinuiCanvasCallAction(Ihandle* ih);
IUP_DRV_API void iupwinuiCanvasQueueRedraw(Ihandle* ih);

void winuiFrameUpdateBorderColor(Ihandle* ih);
void winuiTableRefreshThemeColors(Ihandle* ih);
void winuiTreeRefreshThemeColors(Ihandle* ih);

void winuiDragSetInProcessData(const char* type, void* data, int size);
void winuiDragDataCleanup();
void winuiDropTargetRemoveHandlers(Ihandle* ih, winrt::Microsoft::UI::Xaml::UIElement const& elem);

winrt::Microsoft::UI::Xaml::Media::Imaging::WriteableBitmap winuiGetBitmapFromHandle(void* handle);
winrt::Windows::Storage::Streams::IRandomAccessStream winuiBitmapToPngStream(winrt::Microsoft::UI::Xaml::Media::Imaging::WriteableBitmap const& bitmap, int width, int height);
void winuiImageSetPixelSize(Ihandle* ih, winrt::Microsoft::UI::Xaml::Controls::Image const& img, int w, int h);
void winuiImageSetSource(Ihandle* ih, winrt::Microsoft::UI::Xaml::Controls::Image const& img, winrt::Microsoft::UI::Xaml::Media::Imaging::WriteableBitmap const& bitmap);
void winuiImageUpdateScale(winrt::Microsoft::UI::Xaml::DependencyObject const& root, double scale);
void winuiTableUpdateDpi(Ihandle* ih);
void winuiTreeUpdateDpi(Ihandle* ih);

/****************************************************************************
 * COM Pointer Storage Helpers
 *
 *   Map:    winuiStoreHandle(ih, widget)     - stores raw pointer, transfers ownership
 *   Use:    auto w = winuiGetHandle<T>(ih)   - gets temporary wrapper (adds ref)
 *   UnMap:  winuiReleaseHandle<T>(ih)        - releases the stored pointer
 ****************************************************************************/

template<typename T>
inline void winuiStoreHandle(Ihandle* ih, T& widget)
{
  ih->handle = reinterpret_cast<InativeHandle*>(winrt::detach_abi(widget));
}

template<typename T>
inline T winuiGetHandle(Ihandle* ih)
{
  T widget{nullptr};
  if (ih && ih->handle && !winuiHandleIsHWND(ih))
  {
    winrt::Windows::Foundation::IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ih->handle);
    widget = obj.try_as<T>();
  }
  return widget;
}

template<typename T>
inline void winuiReleaseHandle(Ihandle* ih)
{
  if (ih && ih->handle)
  {
    winrt::Windows::Foundation::IInspectable obj{nullptr};
    winrt::attach_abi(obj, ih->handle);
    ih->handle = nullptr;
  }
}

/****************************************************************************
 * Pointer Event Helpers
 ****************************************************************************/

inline int iupwinuiGetModifierKeys()
{
  int keys = 0;
  if (GetKeyState(VK_SHIFT) & 0x8000)
    keys |= MK_SHIFT;
  if (GetKeyState(VK_CONTROL) & 0x8000)
    keys |= MK_CONTROL;
  if (GetKeyState(VK_LBUTTON) & 0x8000)
    keys |= MK_LBUTTON;
  if (GetKeyState(VK_MBUTTON) & 0x8000)
    keys |= MK_MBUTTON;
  if (GetKeyState(VK_RBUTTON) & 0x8000)
    keys |= MK_RBUTTON;
  if (GetKeyState(VK_XBUTTON1) & 0x8000)
    keys |= MK_XBUTTON1;
  if (GetKeyState(VK_XBUTTON2) & 0x8000)
    keys |= MK_XBUTTON2;
  return keys;
}

inline int iupwinuiGetPointerButton(winrt::Microsoft::UI::Input::PointerPointProperties const& props)
{
  using winrt::Microsoft::UI::Input::PointerUpdateKind;
  switch (props.PointerUpdateKind())
  {
  case PointerUpdateKind::LeftButtonPressed:   return IUP_BUTTON1;
  case PointerUpdateKind::MiddleButtonPressed: return IUP_BUTTON2;
  case PointerUpdateKind::RightButtonPressed:  return IUP_BUTTON3;
  case PointerUpdateKind::XButton1Pressed:     return IUP_BUTTON4;
  case PointerUpdateKind::XButton2Pressed:     return IUP_BUTTON5;
  default: break;
  }
  if (props.IsLeftButtonPressed())
    return IUP_BUTTON1;
  if (props.IsMiddleButtonPressed())
    return IUP_BUTTON2;
  if (props.IsRightButtonPressed())
    return IUP_BUTTON3;
  return IUP_BUTTON1;
}

inline int iupwinuiGetPointerReleasedButton(winrt::Microsoft::UI::Input::PointerPointProperties const& props)
{
  using winrt::Microsoft::UI::Input::PointerUpdateKind;
  switch (props.PointerUpdateKind())
  {
  case PointerUpdateKind::MiddleButtonReleased: return IUP_BUTTON2;
  case PointerUpdateKind::RightButtonReleased:  return IUP_BUTTON3;
  case PointerUpdateKind::XButton1Released:     return IUP_BUTTON4;
  case PointerUpdateKind::XButton2Released:     return IUP_BUTTON5;
  default: return IUP_BUTTON1;
  }
}

inline void iupwinuiPointerToPixel(Ihandle* ih, winrt::Windows::Foundation::Point const& pos, int* x, int* y)
{
  double scale = iupwinuiGetScale(ih);
  *x = static_cast<int>(pos.X * scale);
  *y = static_cast<int>(pos.Y * scale);
}

/* pointer handlers added with handledEventsToo, so a control that handles the click still reports it */
struct IupWinUIPointerHandlers
{
  winrt::Windows::Foundation::IInspectable pressed{nullptr};
  winrt::Windows::Foundation::IInspectable released{nullptr};
  winrt::Windows::Foundation::IInspectable moved{nullptr};
  DWORD lastClickTime = 0;
  int lastClickX = 0;
  int lastClickY = 0;
  int lastClickButton = 0;
};

IUP_DRV_API void iupwinuiAttachPointerEvents(Ihandle* ih, winrt::Microsoft::UI::Xaml::UIElement const& widget, IupWinUIPointerHandlers* handlers);
IUP_DRV_API void iupwinuiDetachPointerEvents(winrt::Microsoft::UI::Xaml::UIElement const& widget, IupWinUIPointerHandlers* handlers);

/****************************************************************************
 * Auxiliary Data Structures
 *
 * What does not fit in ih->handle: event tokens, secondary widgets, flags.
 ****************************************************************************/

#define IUPWINUI_DIALOG_AUX "_IUPWINUI_DIALOG_AUX"
#define IUPWINUI_BUTTON_AUX "_IUPWINUI_BUTTON_AUX"
#define IUPWINUI_TOGGLE_AUX "_IUPWINUI_TOGGLE_AUX"
#define IUPWINUI_TEXT_AUX "_IUPWINUI_TEXT_AUX"
#define IUPWINUI_FRAME_AUX "_IUPWINUI_FRAME_AUX"
#define IUPWINUI_LIST_AUX "_IUPWINUI_LIST_AUX"
#define IUPWINUI_TREE_AUX "_IUPWINUI_TREE_AUX"
#define IUPWINUI_MENU_AUX "_IUPWINUI_MENU_AUX"
#define IUPWINUI_ITEM_AUX "_IUPWINUI_ITEM_AUX"
#define IUPWINUI_TABLE_AUX "_IUPWINUI_TABLE_AUX"
#define IUPWINUI_LABEL_AUX "_IUPWINUI_LABEL_AUX"
#define IUPWINUI_POPOVER_AUX "_IUPWINUI_POPOVER_AUX"
#define IUPWINUI_CANVAS_AUX "_IUPWINUI_CANVAS_AUX"

struct IupWinUIDialogAux
{
  winrt::Microsoft::UI::Xaml::Hosting::DesktopWindowXamlSource xamlSource;
  winrt::Microsoft::UI::Content::DesktopChildSiteBridge siteBridge;
  winrt::Microsoft::UI::Xaml::Controls::Grid rootPanel;
  winrt::Microsoft::UI::Xaml::Controls::Canvas contentCanvas;
  winrt::Microsoft::UI::Xaml::Controls::MenuBar menuBar;
  winrt::Microsoft::UI::Windowing::AppWindow appWindow;
  winrt::Microsoft::UI::Windowing::AppWindowPresenter windowedPresenter;
  HWND islandHwnd;
  HWND lastFocusedHwnd;
  bool isVisible;
  bool windowCreated;
  winrt::event_token takeFocusToken{};

  IupWinUIDialogAux() : xamlSource(nullptr), siteBridge(nullptr),
                        rootPanel(nullptr), contentCanvas(nullptr), menuBar(nullptr),
                        appWindow(nullptr), windowedPresenter(nullptr),
                        islandHwnd(nullptr), lastFocusedHwnd(nullptr),
                        isVisible(false), windowCreated(false) {}
};

struct IupWinUIButtonAux
{
  winrt::event_token clickToken;
  winrt::event_token pointerPressedToken;
  winrt::event_token captureLostToken;
  winrt::event_token keyDownToken;
  winrt::event_token gotFocusToken;
  winrt::event_token lostFocusToken;
  IupWinUIPointerHandlers pointerHandlers;

  IupWinUIButtonAux() : clickToken{}, pointerPressedToken{}, captureLostToken{}, keyDownToken{}, gotFocusToken{}, lostFocusToken{} {}
};

enum IupWinUIToggleType
{
  IUPWINUI_TOGGLE_CHECKBOX,
  IUPWINUI_TOGGLE_RADIOBUTTON,
  IUPWINUI_TOGGLE_TOGGLEBUTTON,
  IUPWINUI_TOGGLE_TOGGLESWITCH
};

struct IupWinUIToggleAux
{
  winrt::event_token checkedToken;
  winrt::event_token uncheckedToken;
  winrt::event_token indeterminateToken;
  winrt::event_token clickToken;
  winrt::event_token toggledToken;
  winrt::event_token keyDownToken;
  winrt::event_token gotFocusToken;
  winrt::event_token lostFocusToken;
  IupWinUIToggleType controlType;

  IupWinUIToggleAux() : checkedToken{}, uncheckedToken{}, indeterminateToken{}, clickToken{}, toggledToken{},
                        keyDownToken{}, gotFocusToken{}, lostFocusToken{}, controlType(IUPWINUI_TOGGLE_CHECKBOX) {}
};

struct IupWinUITextAux
{
  winrt::event_token beforeTextChangingToken;
  winrt::event_token textChangingToken;
  winrt::event_token textChangedToken;
  winrt::event_token gotFocusToken;
  winrt::event_token lostFocusToken;
  winrt::event_token valueChangedToken;
  winrt::event_token keyDownToken;
  winrt::event_token tappedToken;
  winrt::event_token selectionChangedToken;
  IupWinUIPointerHandlers pointerHandlers;
  std::wstring savedText;
  std::vector<std::pair<winrt::Microsoft::UI::Text::ITextRange, winrt::hstring>> faceRanges;
  bool isPassword;
  bool isMultiline;
  bool isSpin;
  bool isFormatted;
  bool spinauto;
  double spinActualMin;
  double spinStep;
  int programTextChanges;
  bool displayFrozen;
  int pendingScroll;
  bool pendingScrollTop;
  bool scrollEndQueued;

  IupWinUITextAux() : beforeTextChangingToken{}, textChangingToken{}, textChangedToken{}, gotFocusToken{}, lostFocusToken{},
                       valueChangedToken{}, keyDownToken{}, tappedToken{}, selectionChangedToken{},
                       isPassword(false), isMultiline(false), isSpin(false), isFormatted(false), spinauto(true),
                       spinActualMin(0), spinStep(0), programTextChanges(0), displayFrozen(false), pendingScroll(-1),
                       pendingScrollTop(false), scrollEndQueued(false) {}
};

struct IupWinUIFrameAux
{
  winrt::Microsoft::UI::Xaml::Controls::TextBlock titleBlock;
  winrt::Microsoft::UI::Xaml::Controls::Border titleBorder;
  winrt::Microsoft::UI::Xaml::Controls::Border frameBorder;
  winrt::Microsoft::UI::Xaml::Controls::Canvas innerCanvas;
  bool hasTitle;

  IupWinUIFrameAux() : titleBlock(nullptr), titleBorder(nullptr), frameBorder(nullptr), innerCanvas(nullptr), hasTitle(false) {}
};

struct IupWinUIListAux
{
  winrt::event_token selectionChangedToken;
  winrt::event_token textChangedToken;
  winrt::event_token beforeTextChangingToken;
  winrt::event_token textChangingToken;
  winrt::event_token selectionChangedTextBoxToken;
  winrt::event_token dropDownOpenedToken;
  winrt::event_token dropDownClosedToken;
  winrt::event_token doubleTappedToken;
  winrt::event_token keyDownToken;
  winrt::event_token gotFocusToken;
  winrt::event_token lostFocusToken;
  IupWinUIPointerHandlers pointerHandlers;
  winrt::event_token containerContentChangingToken;
  winrt::event_token dragItemsStartingToken;
  winrt::event_token dragItemsCompletedToken;
  bool isDropdown;
  bool hasEditbox;
  bool isMultiple;
  bool isVirtual;

  IupWinUIListAux() : selectionChangedToken{}, textChangedToken{},
                       beforeTextChangingToken{}, textChangingToken{},
                       selectionChangedTextBoxToken{},
                       dropDownOpenedToken{}, dropDownClosedToken{},
                       doubleTappedToken{}, keyDownToken{},
                       gotFocusToken{}, lostFocusToken{},
                       containerContentChangingToken{},
                       dragItemsStartingToken{}, dragItemsCompletedToken{},
                       isDropdown(false), hasEditbox(false), isMultiple(false),
                       isVirtual(false) {}
};

struct IupWinUITreeAux
{
  winrt::event_token expandingToken;
  winrt::event_token collapsedToken;
  winrt::event_token itemInvokedToken;
  winrt::event_token selectionChangedToken;
  winrt::event_token rightTappedToken;
  winrt::event_token keyDownToken;
  winrt::event_token doubleTappedToken;
  winrt::event_token dragItemsStartingToken;
  winrt::event_token dragItemsCompletedToken;
  bool ignoreChange;
  int currentId;
  int clickId;
  int anchorId;
  std::vector<winrt::Microsoft::UI::Xaml::Controls::TreeViewNode> selectedNodes;

  winrt::event_token gotFocusToken{};
  winrt::event_token lostFocusToken{};
  winrt::event_token layoutUpdatedToken{};
  winrt::event_token containerContentChangingToken{};
  winrt::Windows::Foundation::IInspectable toggleTappedHandler{nullptr};
  winrt::Windows::Foundation::IInspectable invokePressHandler{nullptr};
  winrt::Windows::Foundation::IInspectable invokeKeyHandler{nullptr};
  winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer renameTimer{nullptr};
  int renameClickId{-1};
  bool invokeByPointer{false};
  bool invokeByEnter{false};
  ULONGLONG lastPointerInvoke{0};
  IupWinUIPointerHandlers pointerHandlers;
  bool namesDirty;

  IupWinUITreeAux() : expandingToken{}, collapsedToken{},
                       itemInvokedToken{}, selectionChangedToken{},
                       rightTappedToken{}, keyDownToken{}, doubleTappedToken{},
                       dragItemsStartingToken{}, dragItemsCompletedToken{},
                       ignoreChange(false), currentId(-1), clickId(-1), anchorId(-1), namesDirty(false) {}
};

struct IupWinUIMenuAux
{
  bool isMenuBar;
  bool isPopup;

  IupWinUIMenuAux() : isMenuBar(false), isPopup(false) {}
};

struct IupWinUIItemAux
{
  winrt::event_token clickToken;
  bool isCheckable;

  IupWinUIItemAux() : clickToken{}, isCheckable(false) {}
};

struct IupWinUITableAux
{
  int* col_widths;
  bool* col_width_set;
  char** col_titles;
  char*** cell_values;

  int sort_column;
  int sort_ascending;

  int current_row;
  int current_col;

  int edit_row, edit_col;
  bool editing;
  bool isVirtual;
  int data_gen;
  int next_item{0};
  bool show_grid;
  bool suppress_callbacks;
  bool click_ignored;

  int drag_source_col;
  int drag_target_col;
  bool dragging;
  double drag_start_x;
  double drag_start_y;

  int resize_col;
  double resize_start_x;
  int resize_start_width;

  int reorder_from;
  bool suppress_reorder;
  winrt::event_token itemsChangedToken;

  winrt::event_token selectionChangedToken;
  winrt::event_token doubleTappedToken;
  winrt::event_token rightTappedToken;
  winrt::event_token keyDownToken;
  winrt::event_token sizeChangedToken;
  winrt::event_token dragItemsStartingToken;
  winrt::event_token dragItemsCompletedToken;
  winrt::event_token containerContentChangingToken;

  winrt::event_token gotFocusToken{};
  winrt::event_token lostFocusToken{};

  winrt::Microsoft::UI::Xaml::Controls::ScrollViewer scrollViewer{nullptr};
  winrt::event_token loadedToken{};
  winrt::event_token viewChangedToken{};
  winrt::event_token viewChangingToken{};
  int pending_show_lin = 0, pending_show_col = 0;
  int pending_origin_lin = 0, pending_origin_col = 0;
  DWORD last_click_time = 0;
  int last_click_lin = 0, last_click_col = 0;

  IupWinUITableAux() : col_widths(nullptr), col_width_set(nullptr),
                        col_titles(nullptr), cell_values(nullptr),
                        sort_column(0), sort_ascending(0),
                        current_row(0), current_col(0),
                        edit_row(0), edit_col(0),
                        editing(false), isVirtual(false), show_grid(true),
                        suppress_callbacks(false),
                        drag_source_col(0), drag_target_col(0),
                        dragging(false), drag_start_x(0), drag_start_y(0),
                        resize_col(0), resize_start_x(0), resize_start_width(0),
                        reorder_from(-1), suppress_reorder(false), itemsChangedToken{},
                        selectionChangedToken{}, doubleTappedToken{},
                        rightTappedToken{}, keyDownToken{}, sizeChangedToken{},
                        containerContentChangingToken{} {}
};

struct IupWinUILabelAux
{
  winrt::event_token pointerEnteredToken;
  winrt::event_token pointerExitedToken;
  IupWinUIPointerHandlers pointerHandlers;

  IupWinUILabelAux() : pointerEnteredToken{}, pointerExitedToken{} {}
};

struct IupWinUIPopoverAux
{
  winrt::Microsoft::UI::Xaml::Controls::Flyout flyout;
  winrt::Microsoft::UI::Xaml::Controls::Canvas innerCanvas;
  winrt::event_token closedToken;
  winrt::event_token closingToken;
  bool isVisible;
  bool programmaticClose;

  IupWinUIPopoverAux() : flyout(nullptr), innerCanvas(nullptr), closedToken{}, closingToken{}, isVisible(false), programmaticClose(false) {}
};

struct IupWinUICanvasAux
{
  winrt::Microsoft::UI::Xaml::Controls::Image displayImage;
  winrt::Microsoft::UI::Xaml::Media::Imaging::SurfaceImageSource sis;
  int sisWidth;
  int sisHeight;
  winrt::Microsoft::UI::Xaml::Controls::Primitives::ScrollBar sbHoriz;
  winrt::Microsoft::UI::Xaml::Controls::Primitives::ScrollBar sbVert;
  winrt::event_token pointerPressedToken;
  winrt::event_token pointerReleasedToken;
  winrt::event_token pointerMovedToken;
  winrt::event_token pointerWheelToken;
  winrt::event_token pointerEnteredToken;
  winrt::event_token pointerExitedToken;
  winrt::event_token keyDownToken;
  winrt::event_token keyUpToken;
  winrt::event_token charReceivedToken;
  winrt::event_token gotFocusToken;
  winrt::event_token lostFocusToken;
  winrt::event_token sizeChangedToken;
  winrt::event_token sbHorizScrollToken;
  winrt::event_token sbVertScrollToken;
  winrt::event_token manipulationStartedToken;
  winrt::event_token manipulationDeltaToken;
  winrt::event_token manipulationCompletedToken;
  winrt::event_token tappedToken;
  winrt::event_token doubleTappedToken;
  winrt::event_token holdingToken;
  DWORD lastClickTime;
  int lastClickX;
  int lastClickY;
  int lastClickButton;
  std::shared_ptr<bool> alive;

  IupWinUICanvasAux() : displayImage(nullptr), sis(nullptr), sisWidth(0), sisHeight(0),
    sbHoriz(nullptr), sbVert(nullptr),
    pointerPressedToken{}, pointerReleasedToken{}, pointerMovedToken{},
    pointerWheelToken{}, pointerEnteredToken{}, pointerExitedToken{},
    keyDownToken{}, keyUpToken{},
    gotFocusToken{}, lostFocusToken{}, sizeChangedToken{},
    sbHorizScrollToken{}, sbVertScrollToken{},
    manipulationStartedToken{}, manipulationDeltaToken{}, manipulationCompletedToken{},
    tappedToken{}, doubleTappedToken{}, holdingToken{},
    lastClickTime(0), lastClickX(0), lastClickY(0), lastClickButton(0),
    alive(std::make_shared<bool>(true)) {}
};

template<typename AuxType>
inline AuxType* winuiGetAux(Ihandle* ih, const char* attr_name)
{
  return reinterpret_cast<AuxType*>(iupAttribGet(ih, attr_name));
}

template<typename AuxType>
inline void winuiSetAux(Ihandle* ih, const char* attr_name, AuxType* aux)
{
  iupAttribSet(ih, attr_name, reinterpret_cast<const char*>(aux));
}

template<typename AuxType>
inline void winuiFreeAux(Ihandle* ih, const char* attr_name)
{
  auto* aux = winuiGetAux<AuxType>(ih, attr_name);
  if (aux)
  {
    delete aux;
    iupAttribSet(ih, attr_name, nullptr);
  }
}

#endif

#endif /* __IUPWINUI_DRV_H */
