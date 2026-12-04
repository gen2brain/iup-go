/** \file
 * \brief WinUI Driver - Canvas Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstring>
#include <cmath>
#include <climits>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_canvas.h"
#include "iup_key.h"
#include "iupkey.h"
#include "iup_classbase.h"
}

#include "iupwinui_drv.h"
#include "../win/iupwin_keyboardgrab.h"
#include "../win/iupwin_pointergrab.h"

#include <d2d1_1.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Input;
using namespace Windows::Foundation;


static int winuiCanvasIsGLCanvas(Ihandle* ih)
{
  return iupAttribGet(ih, "_IUP_GLCONTROLDATA") != nullptr && !IupClassMatch(ih, "glbackgroundbox");
}

/***********************************************************************************
 * GL Canvas
 *
 * A GLCanvas needs a Win32 child HWND with CS_OWNDC, sibling to the Island HWND,
 * found by iup_glcanvas_win.c.
 ***********************************************************************************/

static LRESULT CALLBACK winuiGLCanvasWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
  auto* ih = reinterpret_cast<Ihandle*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
  if (!ih)
    return DefWindowProc(hwnd, msg, wParam, lParam);

  switch (msg)
  {
  case WM_SIZE:
  {
    int w = LOWORD(lParam);
    int h = HIWORD(lParam);
    auto resize_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RESIZE_CB"));
    if (resize_cb && !ih->data->inside_resize)
    {
      ih->data->inside_resize = 1;
      resize_cb(ih, w, h);
      ih->data->inside_resize = 0;
    }
    break;
  }

  case WM_LBUTTONDOWN:
  case WM_MBUTTONDOWN:
  case WM_RBUTTONDOWN:
  {
    auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
    if (cb)
    {
      int button = IUP_BUTTON1;
      if (msg == WM_MBUTTONDOWN) button = IUP_BUTTON2;
      else if (msg == WM_RBUTTONDOWN) button = IUP_BUTTON3;
      int x = static_cast<short>(LOWORD(lParam));
      int y = static_cast<short>(HIWORD(lParam));
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(static_cast<int>(wParam), button, status, 0);
      int ret = cb(ih, button, 1, x, y, status);
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
        return 0;
    }
    break;
  }

  case WM_LBUTTONUP:
  case WM_MBUTTONUP:
  case WM_RBUTTONUP:
  {
    auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
    if (cb)
    {
      int button = IUP_BUTTON1;
      if (msg == WM_MBUTTONUP) button = IUP_BUTTON2;
      else if (msg == WM_RBUTTONUP) button = IUP_BUTTON3;
      int x = static_cast<short>(LOWORD(lParam));
      int y = static_cast<short>(HIWORD(lParam));
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(static_cast<int>(wParam), button, status, 0);
      int ret = cb(ih, button, 0, x, y, status);
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
        return 0;
    }
    break;
  }

  case WM_MOUSEMOVE:
  {
    auto cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "MOTION_CB"));
    if (cb)
    {
      int x = static_cast<short>(LOWORD(lParam));
      int y = static_cast<short>(HIWORD(lParam));
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(static_cast<int>(wParam), 0, status, 0);
      cb(ih, x, y, status);
    }
    break;
  }

  case WM_MOUSEWHEEL:
  case WM_MOUSEHWHEEL:
  {
    auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, msg == WM_MOUSEHWHEEL ? "HWHEEL_CB" : "WHEEL_CB"));
    if (cb)
    {
      int delta = GET_WHEEL_DELTA_WPARAM(wParam);
      if (msg == WM_MOUSEHWHEEL)
        delta = -delta;
      POINT pt;
      pt.x = static_cast<short>(LOWORD(lParam));
      pt.y = static_cast<short>(HIWORD(lParam));
      ScreenToClient(hwnd, &pt);
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(GET_KEYSTATE_WPARAM(wParam), 0, status, 0);
      cb(ih, static_cast<float>(delta) / 120.0f, pt.x, pt.y, status);
    }
    break;
  }

  case WM_KEYDOWN:
  case WM_SYSKEYDOWN:
  {
    int code = iupwinuiKeyDecode(static_cast<int>(wParam), (lParam & 0x01000000)? 1: 0);
    if (code && !iupwinuiKeyIsDispatched(static_cast<int>(wParam)))
    {
      int ret = iupKeyCallKeyCb(ih, code);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        return 0;
      }
      if (ret == IUP_IGNORE)
        return 0;

      ret = iupKeyCallKeyPressCb(ih, code, 1);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        return 0;
      }
      if (ret == IUP_IGNORE)
        return 0;
    }
    break;
  }

  case WM_KEYUP:
  case WM_SYSKEYUP:
  {
    int code = iupwinuiKeyDecode(static_cast<int>(wParam), (lParam & 0x01000000)? 1: 0);
    if (code)
    {
      int ret = iupKeyCallKeyPressCb(ih, code, 0);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        return 0;
      }
      if (ret == IUP_IGNORE)
        return 0;
    }
    break;
  }

  case WM_SETFOCUS:
  {
    IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "FOCUS_CB"));
    if (cb)
      cb(ih, 1);
    break;
  }

  case WM_KILLFOCUS:
  {
    IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "FOCUS_CB"));
    if (cb)
      cb(ih, 0);
    break;
  }

  case WM_PAINT:
  {
    IFn cb = static_cast<IFn>(IupGetCallback(ih, "ACTION"));
    if (cb && !(ih->data->inside_resize))
    {
      PAINTSTRUCT ps;
      BeginPaint(hwnd, &ps);

      cb(ih);

      EndPaint(hwnd, &ps);
      return 0;
    }
    break;
  }

  case WM_ERASEBKGND:
    return 1;
  }

  return DefWindowProc(hwnd, msg, wParam, lParam);
}

static void winuiGLCanvasRegisterClass()
{
  static bool registered = false;
  if (registered)
    return;

  WNDCLASS wc = {};
  wc.hInstance = GetModuleHandle(nullptr);
  wc.lpszClassName = TEXT("IupWinUIGLCanvas");
  wc.lpfnWndProc = winuiGLCanvasWndProc;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.style = CS_DBLCLKS | CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
  wc.hbrBackground = nullptr;
  RegisterClass(&wc);
  registered = true;
}

static int winuiGLCanvasMapMethod(Ihandle* ih)
{
  winuiGLCanvasRegisterClass();

  Ihandle* dialog = IupGetDialog(ih);
  if (!dialog || !dialog->handle)
    return IUP_ERROR;

  HWND dialogHwnd = reinterpret_cast<HWND>(dialog->handle);

  DWORD dwStyle = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS;
  if (iupAttribGetBoolean(ih, "CANFOCUS"))
    dwStyle |= WS_TABSTOP;

  HWND glHwnd = CreateWindowExW(
    0, TEXT("IupWinUIGLCanvas"), nullptr,
    dwStyle,
    0, 0, 100, 100,
    dialogHwnd, nullptr, GetModuleHandle(nullptr), nullptr);

  if (!glHwnd)
    return IUP_ERROR;

  SetWindowLongPtr(glHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ih));

  iupAttribSet(ih, "HWND", reinterpret_cast<char*>(glHwnd));
  ih->handle = reinterpret_cast<InativeHandle*>(glHwnd);

  iupwinuiBringWindowToForeground(dialogHwnd);

  return IUP_NOERROR;
}

static void winuiGLCanvasUnMapMethod(Ihandle* ih)
{
  iupwinuiHwndHostRemove(ih);

  HWND glHwnd = reinterpret_cast<HWND>(iupAttribGet(ih, "HWND"));
  if (glHwnd)
  {
    SetWindowLongPtr(glHwnd, GWLP_USERDATA, 0);
    DestroyWindow(glHwnd);
  }
  iupAttribSet(ih, "HWND", nullptr);
  ih->handle = nullptr;
}

static void winuiGLCanvasLayoutUpdateMethod(Ihandle* ih)
{
  iupdrvBaseLayoutUpdateMethod(ih);
}

static void winuiCanvasGLComposite(Ihandle* ih, const unsigned char* bgra, int w, int h)
{
  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (!aux || !aux->displayImage)
    return;

  WriteableBitmap bitmap = aux->displayImage.Source().try_as<WriteableBitmap>();
  if (!bitmap || bitmap.PixelWidth() != w || bitmap.PixelHeight() != h)
  {
    bitmap = WriteableBitmap(w, h);
    aux->displayImage.Source(bitmap);
  }

  memcpy(bitmap.PixelBuffer().data(), bgra, static_cast<size_t>(w) * h * 4);
  bitmap.Invalidate();
}

/***********************************************************************************
 * Standard XAML Canvas
 ***********************************************************************************/

static void winuiCanvasCallScrollCallback(Ihandle* ih, int op)
{
  auto scroll_cb = reinterpret_cast<IFniff>(IupGetCallback(ih, "SCROLL_CB"));
  if (scroll_cb)
    scroll_cb(ih, op, static_cast<float>(ih->data->posx), static_cast<float>(ih->data->posy));
  else
    iupwinuiCanvasCallAction(ih);
}

/* ScrollEventType -> op; thumb/programmatic stay position */
static int winuiScrollEventTypeToIup(ScrollEventType type, int is_vert)
{
  switch (type)
  {
    case ScrollEventType::SmallDecrement: return is_vert ? IUP_SBUP : IUP_SBLEFT;
    case ScrollEventType::SmallIncrement: return is_vert ? IUP_SBDN : IUP_SBRIGHT;
    case ScrollEventType::LargeDecrement: return is_vert ? IUP_SBPGUP : IUP_SBPGLEFT;
    case ScrollEventType::LargeIncrement: return is_vert ? IUP_SBPGDN : IUP_SBPGRIGHT;
    default:                              return is_vert ? IUP_SBPOSV : IUP_SBPOSH;
  }
}

static void winuiCanvasProcessHorScroll(Ihandle* ih, double newValue, int op)
{
  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (!aux || !aux->sbHoriz)
    return;

  double xmin = iupAttribGetDouble(ih, "XMIN");
  double xmax = iupAttribGetDouble(ih, "XMAX");
  double dx = iupAttribGetDouble(ih, "DX");
  int iposx, ipagex;

  iupCanvasCalcScrollIntPos(xmin, xmax, dx, 0, IUP_SB_MIN, IUP_SB_MAX, &ipagex, nullptr);

  iposx = static_cast<int>(newValue);
  double posx;
  iupCanvasCalcScrollRealPos(xmin, xmax, &posx, IUP_SB_MIN, IUP_SB_MAX, ipagex, &iposx);
  ih->data->posx = posx;

  winuiCanvasCallScrollCallback(ih, op);
}

static void winuiCanvasProcessVerScroll(Ihandle* ih, double newValue, int op)
{
  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (!aux || !aux->sbVert)
    return;

  double ymin = iupAttribGetDouble(ih, "YMIN");
  double ymax = iupAttribGetDouble(ih, "YMAX");
  double dy = iupAttribGetDouble(ih, "DY");
  int iposy, ipagey;

  iupCanvasCalcScrollIntPos(ymin, ymax, dy, 0, IUP_SB_MIN, IUP_SB_MAX, &ipagey, nullptr);

  iposy = static_cast<int>(newValue);
  double posy;
  iupCanvasCalcScrollRealPos(ymin, ymax, &posy, IUP_SB_MIN, IUP_SB_MAX, ipagey, &iposy);
  ih->data->posy = posy;

  winuiCanvasCallScrollCallback(ih, op);
}

static int winuiCanvasSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  auto canvas = winuiGetHandle<Canvas>(ih);
  if (canvas && !IupGetCallback(ih, "ACTION") && iupStrToRGB(value, &r, &g, &b))
  {
    Windows::UI::Color color;
    color.A = 255;
    color.R = r;
    color.G = g;
    color.B = b;
    canvas.Background(SolidColorBrush(color));
  }
  iupdrvPostRedraw(ih);
  return 1;
}

static void winuiCanvasGetContentSize(Ihandle* ih, int* w, int* h)
{
  *w = ih->currentwidth;
  *h = ih->currentheight;

  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (aux)
  {
    if (aux->sbVert && aux->sbVert.Visibility() == Visibility::Visible)
      *w -= iupdrvGetScrollbarSize();
    if (aux->sbHoriz && aux->sbHoriz.Visibility() == Visibility::Visible)
      *h -= iupdrvGetScrollbarSize();
  }
}

static char* winuiCanvasGetScrollVisibleAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (!aux)
    return const_cast<char*>("NO");

  int sb_h = (aux->sbHoriz && aux->sbHoriz.Visibility() == Visibility::Visible) ? 1 : 0;
  int sb_v = (aux->sbVert && aux->sbVert.Visibility() == Visibility::Visible) ? 1 : 0;

  if (sb_h && sb_v) return const_cast<char*>("YES");
  if (sb_h) return const_cast<char*>("HORIZONTAL");
  if (sb_v) return const_cast<char*>("VERTICAL");
  return const_cast<char*>("NO");
}

static char* winuiCanvasGetDrawSizeAttrib(Ihandle* ih)
{
  int w, h;
  winuiCanvasGetContentSize(ih, &w, &h);
  if (w > 0 && h > 0)
    return iupStrReturnIntInt(w, h, 'x');
  return nullptr;
}

static void winuiCanvasUpdateChildLayout(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  if (!aux)
    return;

  double scale = iupwinuiGetScale(ih);
  double width = ih->currentwidth / scale;
  double height = ih->currentheight / scale;
  double sb_size = iupdrvGetScrollbarSize() / scale;
  double sb_vert_width = 0, sb_horiz_height = 0;

  if (aux->sbVert && aux->sbVert.Visibility() == Visibility::Visible)
    sb_vert_width = sb_size;
  if (aux->sbHoriz && aux->sbHoriz.Visibility() == Visibility::Visible)
    sb_horiz_height = sb_size;

  /* WinUI throws on a negative size, the canvas can be smaller than a scrollbar */
  double client_width = width - sb_vert_width;
  double client_height = height - sb_horiz_height;
  if (client_width < 0) client_width = 0;
  if (client_height < 0) client_height = 0;

  if (aux->displayImage)
  {
    aux->displayImage.Width(client_width);
    aux->displayImage.Height(client_height);
  }

  if (aux->sbVert && aux->sbVert.Visibility() == Visibility::Visible)
  {
    Canvas::SetLeft(aux->sbVert, client_width);
    Canvas::SetTop(aux->sbVert, 0.0);
    aux->sbVert.Width(sb_vert_width);
    aux->sbVert.Height(client_height);
  }

  if (aux->sbHoriz && aux->sbHoriz.Visibility() == Visibility::Visible)
  {
    Canvas::SetLeft(aux->sbHoriz, 0.0);
    Canvas::SetTop(aux->sbHoriz, client_height);
    aux->sbHoriz.Width(client_width);
    aux->sbHoriz.Height(sb_horiz_height);
  }
}

static int winuiCanvasSetDXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
    if (!aux || !aux->sbHoriz)
      return 1;

    double posx, xmin, xmax;
    double dx;
    int iposx, ipagex;

    if (!iupStrToDoubleDef(value, &dx, 0.1))
      return 1;

    iupAttribSet(ih, "SB_RESIZE", nullptr);

    xmin = iupAttribGetDouble(ih, "XMIN");
    xmax = iupAttribGetDouble(ih, "XMAX");
    posx = ih->data->posx;

    iupCanvasCalcScrollIntPos(xmin, xmax, dx, posx, IUP_SB_MIN, IUP_SB_MAX, &ipagex, &iposx);

    double linex;
    if (!iupAttribGet(ih, "LINEX"))
    {
      linex = dx / 10;
      if (linex == 0)
        linex = 1;
    }
    else
      linex = iupAttribGetDouble(ih, "LINEX");

    int ilinex;
    iupCanvasCalcScrollIntPos(xmin, xmax, linex, 0, IUP_SB_MIN, IUP_SB_MAX, &ilinex, nullptr);

    if (dx >= (xmax - xmin))
    {
      if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
      {
        if (aux->sbHoriz.Visibility() == Visibility::Visible && iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        iupAttribSet(ih, "XHIDDEN", "YES");
        aux->sbHoriz.Visibility(Visibility::Collapsed);
      }
      else
        aux->sbHoriz.IsEnabled(false);

      ih->data->posx = xmin;
    }
    else
    {
      if (iupAttribGetBoolean(ih, "XAUTOHIDE"))
      {
        if (aux->sbHoriz.Visibility() != Visibility::Visible && iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        iupAttribSet(ih, "XHIDDEN", "NO");
        aux->sbHoriz.Visibility(Visibility::Visible);
      }
      else
        aux->sbHoriz.IsEnabled(true);

      aux->sbHoriz.Minimum(IUP_SB_MIN);
      aux->sbHoriz.Maximum(IUP_SB_MAX);
      aux->sbHoriz.ViewportSize(ipagex);
      aux->sbHoriz.SmallChange(ilinex);
      aux->sbHoriz.LargeChange(ipagex);

      iupCanvasCalcScrollRealPos(xmin, xmax, &posx, IUP_SB_MIN, IUP_SB_MAX, ipagex, &iposx);
      aux->sbHoriz.Value(iposx);
      ih->data->posx = posx;
    }

    if (iupAttribGet(ih, "SB_RESIZE"))
      winuiCanvasUpdateChildLayout(ih);
  }
  return 1;
}

static int winuiCanvasSetDYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
    if (!aux || !aux->sbVert)
      return 1;

    double posy, ymin, ymax;
    double dy;
    int iposy, ipagey;

    if (!iupStrToDoubleDef(value, &dy, 0.1))
      return 1;

    iupAttribSet(ih, "SB_RESIZE", nullptr);

    ymin = iupAttribGetDouble(ih, "YMIN");
    ymax = iupAttribGetDouble(ih, "YMAX");
    posy = ih->data->posy;

    iupCanvasCalcScrollIntPos(ymin, ymax, dy, posy, IUP_SB_MIN, IUP_SB_MAX, &ipagey, &iposy);

    double liney;
    if (!iupAttribGet(ih, "LINEY"))
    {
      liney = dy / 10;
      if (liney == 0)
        liney = 1;
    }
    else
      liney = iupAttribGetDouble(ih, "LINEY");

    int iliney;
    iupCanvasCalcScrollIntPos(ymin, ymax, liney, 0, IUP_SB_MIN, IUP_SB_MAX, &iliney, nullptr);

    if (dy >= (ymax - ymin))
    {
      if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
      {
        if (aux->sbVert.Visibility() == Visibility::Visible && iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        iupAttribSet(ih, "YHIDDEN", "YES");
        aux->sbVert.Visibility(Visibility::Collapsed);
      }
      else
        aux->sbVert.IsEnabled(false);

      ih->data->posy = ymin;
    }
    else
    {
      if (iupAttribGetBoolean(ih, "YAUTOHIDE"))
      {
        if (aux->sbVert.Visibility() != Visibility::Visible && iupdrvIsVisible(ih))
          iupAttribSet(ih, "SB_RESIZE", "YES");
        iupAttribSet(ih, "YHIDDEN", "NO");
        aux->sbVert.Visibility(Visibility::Visible);
      }
      else
        aux->sbVert.IsEnabled(true);

      aux->sbVert.Minimum(IUP_SB_MIN);
      aux->sbVert.Maximum(IUP_SB_MAX);
      aux->sbVert.ViewportSize(ipagey);
      aux->sbVert.SmallChange(iliney);
      aux->sbVert.LargeChange(ipagey);

      iupCanvasCalcScrollRealPos(ymin, ymax, &posy, IUP_SB_MIN, IUP_SB_MAX, ipagey, &iposy);
      aux->sbVert.Value(iposy);
      ih->data->posy = posy;
    }

    if (iupAttribGet(ih, "SB_RESIZE"))
      winuiCanvasUpdateChildLayout(ih);
  }
  return 1;
}

static int winuiCanvasSetPosXAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_HORIZ)
  {
    auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
    if (!aux || !aux->sbHoriz)
      return 1;

    double xmin, xmax, dx;
    double posx;
    int iposx, ipagex;

    if (!iupStrToDouble(value, &posx))
      return 1;

    xmin = iupAttribGetDouble(ih, "XMIN");
    xmax = iupAttribGetDouble(ih, "XMAX");
    dx = iupAttribGetDouble(ih, "DX");

    if (dx >= xmax - xmin)
      return 0;

    if (posx < xmin) posx = xmin;
    if (posx > (xmax - dx)) posx = xmax - dx;
    ih->data->posx = posx;

    iupCanvasCalcScrollIntPos(xmin, xmax, dx, posx, IUP_SB_MIN, IUP_SB_MAX, &ipagex, &iposx);

    aux->sbHoriz.Value(iposx);
  }
  return 1;
}

static int winuiCanvasSetPosYAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->sb & IUP_SB_VERT)
  {
    auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
    if (!aux || !aux->sbVert)
      return 1;

    double ymin, ymax, dy;
    double posy;
    int iposy, ipagey;

    if (!iupStrToDouble(value, &posy))
      return 1;

    ymin = iupAttribGetDouble(ih, "YMIN");
    ymax = iupAttribGetDouble(ih, "YMAX");
    dy = iupAttribGetDouble(ih, "DY");

    if (dy >= ymax - ymin)
      return 0;

    if (posy < ymin) posy = ymin;
    if (posy > (ymax - dy)) posy = ymax - dy;
    ih->data->posy = posy;

    iupCanvasCalcScrollIntPos(ymin, ymax, dy, posy, IUP_SB_MIN, IUP_SB_MAX, &ipagey, &iposy);

    aux->sbVert.Value(iposy);
  }
  return 1;
}

static void winuiScrollBarForceVisible(ScrollBar sb)
{
  sb.IndicatorMode(ScrollingIndicatorMode::MouseIndicator);

  sb.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
    auto ctrl = sender.as<Controls::Control>();
    VisualStateManager::GoToState(ctrl, L"MouseIndicatorFull", false);

    auto root = Media::VisualTreeHelper::GetChild(ctrl, 0);
    if (!root)
      return;

    auto rootFE = root.as<FrameworkElement>();
    auto groups = VisualStateManager::GetVisualStateGroups(rootFE);
    for (uint32_t i = 0; i < groups.Size(); i++)
    {
      auto group = groups.GetAt(i);
      if (group.Name() == L"ScrollingIndicatorStates")
      {
        group.CurrentStateChanged([weak = winrt::make_weak(ctrl)](IInspectable const&, VisualStateChangedEventArgs const&) {
          if (auto bar = weak.get())
            VisualStateManager::GoToState(bar, L"MouseIndicatorFull", false);
        });
        break;
      }
    }
  });
}

static void winuiCanvasFireGesture(Ihandle* ih, int gesture, int state, Point const& pos, double v1, double v2)
{
  auto cb = reinterpret_cast<IFniiiidd>(IupGetCallback(ih, "GESTURE_CB"));
  if (cb)
  {
    int x, y;
    iupwinuiPointerToPixel(ih, pos, &x, &y);
    if (gesture == IUP_GESTURE_PAN)
    {
      double scale = iupwinuiGetScale(ih);
      v1 *= scale;
      v2 *= scale;
    }
    cb(ih, gesture, state, x, y, v1, v2);
  }
}

static int winuiCanvasMapMethod(Ihandle* ih)
{
  if (!ih->parent)
    return IUP_ERROR;

  if (winuiCanvasIsGLCanvas(ih))
    return winuiGLCanvasMapMethod(ih);

  auto* aux = new IupWinUICanvasAux();

  Canvas canvas;
  canvas.HorizontalAlignment(HorizontalAlignment::Left);
  canvas.VerticalAlignment(VerticalAlignment::Top);
  canvas.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent()));

  if (iupAttribGetBoolean(ih, "CANFOCUS"))
    canvas.IsTabStop(true);
  canvas.AllowFocusOnInteraction(false);

  Image displayImage;
  displayImage.Stretch(Stretch::Fill);
  canvas.Children().Append(displayImage);
  aux->displayImage = displayImage;

  if (iupAttribGet(ih, "_IUP_GLCONTROLDATA"))
  {
    Ihandle* dialog = IupGetDialog(ih);
    HWND glHwnd = nullptr;

    winuiGLCanvasRegisterClass();
    if (dialog && dialog->handle)
      glHwnd = CreateWindowExW(0, TEXT("IupWinUIGLCanvas"), nullptr, WS_CHILD | WS_CLIPSIBLINGS,
                               0, 0, 1, 1, reinterpret_cast<HWND>(dialog->handle), nullptr, GetModuleHandle(nullptr), nullptr);

    iupAttribSet(ih, "HWND", reinterpret_cast<char*>(glHwnd));
    iupAttribSet(ih, "_IUPGL_COMPOSITE_CB", reinterpret_cast<char*>(winuiCanvasGLComposite));
  }

  ih->data->sb = iupBaseGetScrollbar(ih);

  if (ih->data->sb & IUP_SB_HORIZ)
  {
    ScrollBar sbHoriz;
    sbHoriz.Orientation(Orientation::Horizontal);
    winuiScrollBarForceVisible(sbHoriz);
    canvas.Children().Append(sbHoriz);
    aux->sbHoriz = sbHoriz;

    aux->sbHorizScrollToken = sbHoriz.Scroll([ih](IInspectable const&, ScrollEventArgs const& args) {
      winuiCanvasProcessHorScroll(ih, args.NewValue(), winuiScrollEventTypeToIup(args.ScrollEventType(), 0));
    });
  }

  if (ih->data->sb & IUP_SB_VERT)
  {
    ScrollBar sbVert;
    sbVert.Orientation(Orientation::Vertical);
    winuiScrollBarForceVisible(sbVert);
    canvas.Children().Append(sbVert);
    aux->sbVert = sbVert;

    aux->sbVertScrollToken = sbVert.Scroll([ih](IInspectable const&, ScrollEventArgs const& args) {
      winuiCanvasProcessVerScroll(ih, args.NewValue(), winuiScrollEventTypeToIup(args.ScrollEventType(), 1));
    });
  }

  aux->pointerPressedToken = canvas.PointerPressed([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    auto c = winuiGetHandle<Canvas>(ih);
    /* a drag source must not capture the pointer, it prevents the drop from completing */
    if (c && !iupAttribGetBoolean(ih, "DRAGSOURCE"))
      c.CapturePointer(args.Pointer());

    auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
    if (cb)
    {
      auto point = args.GetCurrentPoint(c);
      auto props = point.Properties();
      int button = iupwinuiGetPointerButton(props);
      int x, y;
      iupwinuiPointerToPixel(ih, point.Position(), &x, &y);
      int doubleclick = 0;
      auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
      if (aux)
      {
        DWORD now = GetTickCount();
        doubleclick = aux->lastClickButton == button && now - aux->lastClickTime <= GetDoubleClickTime() &&
                      abs(x - aux->lastClickX) <= GetSystemMetrics(SM_CXDOUBLECLK) && abs(y - aux->lastClickY) <= GetSystemMetrics(SM_CYDOUBLECLK);
        aux->lastClickTime = doubleclick ? 0 : now;
        aux->lastClickX = x;
        aux->lastClickY = y;
        aux->lastClickButton = button;
      }
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(iupwinuiGetModifierKeys(), button, status, doubleclick);
      int ret = cb(ih, button, 1, x, y, status);
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
      {
        if (c) c.ReleasePointerCapture(args.Pointer());
        args.Handled(true);
        return;
      }
    }

    if (iupAttribGetBoolean(ih, "CANFOCUS"))
    {
      Ihandle* dlg = IupGetDialog(ih);
      if (dlg && reinterpret_cast<HWND>(dlg->handle) == GetActiveWindow())
      {
        if (c)
          c.Focus(FocusState::Pointer);
      }
    }

    /* the canvas captures the pointer, so CanDrag never fires; track the press to start the drag ourselves */
    if (iupAttribGetBoolean(ih, "DRAGSOURCE"))
    {
      auto hostPt = args.GetCurrentPoint(nullptr);
      iupAttribSetInt(ih, "_IUPWINUI_DRAGX", static_cast<int>(hostPt.Position().X));
      iupAttribSetInt(ih, "_IUPWINUI_DRAGY", static_cast<int>(hostPt.Position().Y));
      iupAttribSet(ih, "_IUPWINUI_DRAGPRESSED", "1");
    }

    args.Handled(true);
  });

  aux->pointerReleasedToken = canvas.PointerReleased([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    auto c = winuiGetHandle<Canvas>(ih);
    if (c)
      c.ReleasePointerCapture(args.Pointer());

    iupAttribSet(ih, "_IUPWINUI_DRAGPRESSED", nullptr);

    Ihandle* dlg = IupGetDialog(ih);
    if (dlg && dlg->handle && !IsWindowEnabled(reinterpret_cast<HWND>(dlg->handle)))
    {
      args.Handled(true);
      return;
    }

    auto cb = reinterpret_cast<IFniiiis>(IupGetCallback(ih, "BUTTON_CB"));
    if (cb)
    {
      auto point = args.GetCurrentPoint(c);
      auto props = point.Properties();
      int button = iupwinuiGetPointerReleasedButton(props);
      int x, y;
      iupwinuiPointerToPixel(ih, point.Position(), &x, &y);
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(iupwinuiGetModifierKeys(), button, status, 0);
      int ret = cb(ih, button, 0, x, y, status);
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
      {
        args.Handled(true);
        return;
      }
    }

    args.Handled(true);
  });

  aux->pointerMovedToken = canvas.PointerMoved([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    auto cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "MOTION_CB"));
    if (cb)
    {
      auto c = winuiGetHandle<Canvas>(ih);
      auto point = args.GetCurrentPoint(c);
      auto props = point.Properties();
      int x, y;
      iupwinuiPointerToPixel(ih, point.Position(), &x, &y);
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      int button = 0;
      if (props.IsLeftButtonPressed()) button = IUP_BUTTON1;
      else if (props.IsRightButtonPressed()) button = IUP_BUTTON3;
      else if (props.IsMiddleButtonPressed()) button = IUP_BUTTON2;
      iupwinuiButtonKeySetStatus(iupwinuiGetModifierKeys(), button, status, 0);
      cb(ih, x, y, status);
    }

    if (iupAttribGet(ih, "_IUPWINUI_DRAGPRESSED"))
    {
      auto c = winuiGetHandle<Canvas>(ih);
      auto hostPt = args.GetCurrentPoint(nullptr);
      float dx = hostPt.Position().X - iupAttribGetInt(ih, "_IUPWINUI_DRAGX");
      float dy = hostPt.Position().Y - iupAttribGetInt(ih, "_IUPWINUI_DRAGY");
      if (c && dx * dx + dy * dy > 16)
      {
        iupAttribSet(ih, "_IUPWINUI_DRAGPRESSED", nullptr);
        c.StartDragAsync(args.GetCurrentPoint(c));
      }
    }

    args.Handled(true);
  });

  aux->pointerEnteredToken = canvas.PointerEntered([ih](IInspectable const&, PointerRoutedEventArgs const&) {
    Icallback cb = IupGetCallback(ih, "ENTERWINDOW_CB");
    if (cb)
      cb(ih);
  });

  aux->pointerExitedToken = canvas.PointerExited([ih](IInspectable const&, PointerRoutedEventArgs const&) {
    Icallback cb = IupGetCallback(ih, "LEAVEWINDOW_CB");
    if (cb)
      cb(ih);
  });

  aux->pointerWheelToken = canvas.PointerWheelChanged([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    auto point = args.GetCurrentPoint(winuiGetHandle<Canvas>(ih));
    auto props = point.Properties();
    bool horizontal = props.IsHorizontalMouseWheel();
    double delta = props.MouseWheelDelta() / 120.0;
    if (horizontal)
      delta = -delta;

    auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, horizontal ? "HWHEEL_CB" : "WHEEL_CB"));
    if (cb)
    {
      int x, y;
      iupwinuiPointerToPixel(ih, point.Position(), &x, &y);
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(iupwinuiGetModifierKeys(), 0, status, 0);
      cb(ih, static_cast<float>(delta), x, y, status);
    }
    else if (ih->data->sb & (horizontal ? IUP_SB_HORIZ : IUP_SB_VERT))
    {
      int op;
      if (horizontal)
      {
        IupSetDouble(ih, "POSX", ih->data->posx - delta * iupAttribGetDouble(ih, "DX") / 10.0);
        op = delta > 0 ? IUP_SBLEFT : IUP_SBRIGHT;
      }
      else
      {
        IupSetDouble(ih, "POSY", ih->data->posy - delta * iupAttribGetDouble(ih, "DY") / 10.0);
        op = delta > 0 ? IUP_SBUP : IUP_SBDN;
      }

      auto scroll_cb = reinterpret_cast<IFniff>(IupGetCallback(ih, "SCROLL_CB"));
      if (scroll_cb)
        scroll_cb(ih, op, static_cast<float>(ih->data->posx), static_cast<float>(ih->data->posy));
    }

    args.Handled(true);
  });

  aux->charReceivedToken = canvas.CharacterReceived([ih](IInspectable const&, winrt::Microsoft::UI::Xaml::Input::CharacterReceivedRoutedEventArgs const& args) {
    char utf8[8];
    int len;
    auto cp = static_cast<unsigned int>(args.Character());

    if (!IupGetCallback(ih, "TEXTINPUT_CB"))
      return;
    if (cp < 0x20 || cp == 0x7F)
      return;
    if (iupAttribGet(ih, "_IUPWINUI_KEYPAD"))
      return;

    if (cp >= 0xD800 && cp <= 0xDBFF)
    {
      iupAttribSetInt(ih, "_IUPWINUI_HIGHSURROGATE", static_cast<int>(cp));
      args.Handled(true);
      return;
    }
    if (cp >= 0xDC00 && cp <= 0xDFFF)
    {
      auto high = static_cast<unsigned int>(iupAttribGetInt(ih, "_IUPWINUI_HIGHSURROGATE"));
      iupAttribSet(ih, "_IUPWINUI_HIGHSURROGATE", nullptr);
      if (high < 0xD800 || high > 0xDBFF)
        return;
      cp = 0x10000 + ((high - 0xD800) << 10) + (cp - 0xDC00);
    }

    if (cp < 0x80)
    {
      utf8[0] = static_cast<char>(cp);
      len = 1;
    }
    else if (cp < 0x800)
    {
      utf8[0] = static_cast<char>(0xC0 | (cp >> 6));
      utf8[1] = static_cast<char>(0x80 | (cp & 0x3F));
      len = 2;
    }
    else if (cp < 0x10000)
    {
      utf8[0] = static_cast<char>(0xE0 | (cp >> 12));
      utf8[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      utf8[2] = static_cast<char>(0x80 | (cp & 0x3F));
      len = 3;
    }
    else
    {
      utf8[0] = static_cast<char>(0xF0 | (cp >> 18));
      utf8[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      utf8[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      utf8[3] = static_cast<char>(0x80 | (cp & 0x3F));
      len = 4;
    }
    utf8[len] = 0;

    if (iupKeyCallTextInputCb(ih, utf8) == IUP_IGNORE)
      args.Handled(true);
  });

  aux->keyDownToken = canvas.KeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    int code = iupwinuiKeyDecode(static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0);
    int is_keypad = iup_isKeyPadXkey(code);

    iupAttribSet(ih, "_IUPWINUI_KEYPAD", is_keypad? "1": nullptr);

    if (IupGetCallback(ih, "TEXTINPUT_CB"))
    {
      int vk = static_cast<int>(args.Key());
      int has_ctrl = GetKeyState(VK_CONTROL) & 0x8000;
      int has_alt = GetKeyState(VK_MENU) & 0x8000;
      if (has_alt && !has_ctrl)
      {
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)  /* Alt+numpad composition */
          return;
      }
      else if (!(has_ctrl && !has_alt) && !is_keypad)
      {
        UINT ch = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_CHAR);
        if ((ch & 0xFFFF) >= 0x20)
          return;
      }
    }

    if (code && !iupwinuiKeyIsDispatched(static_cast<int>(args.Key())))
    {
      int ret = iupKeyCallKeyCb(ih, code);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        args.Handled(true);
        return;
      }
      if (ret == IUP_IGNORE)
      {
        args.Handled(true);
        return;
      }

      ret = iupKeyCallKeyPressCb(ih, code, 1);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        args.Handled(true);
        return;
      }
      if (ret == IUP_IGNORE)
      {
        args.Handled(true);
        return;
      }
    }
  });

  aux->keyUpToken = canvas.KeyUp([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    int code = iupwinuiKeyDecode(static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0);
    if (code)
    {
      int ret = iupKeyCallKeyPressCb(ih, code, 0);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        args.Handled(true);
        return;
      }
      if (ret == IUP_IGNORE)
      {
        args.Handled(true);
        return;
      }
    }
  });

  aux->gotFocusToken = canvas.GotFocus([ih](IInspectable const& sender, RoutedEventArgs const& args) {
    if (args.OriginalSource() == sender)
      iupwinuiFocusInOutEvent(ih, 1);
  });

  aux->lostFocusToken = canvas.LostFocus([ih](IInspectable const& sender, RoutedEventArgs const& args) {
    if (args.OriginalSource() == sender)
      iupwinuiFocusInOutEvent(ih, 0);
  });

  aux->sizeChangedToken = canvas.SizeChanged([ih](IInspectable const&, SizeChangedEventArgs const&) {
    int w, h;
    winuiCanvasGetContentSize(ih, &w, &h);

    auto resize_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RESIZE_CB"));
    if (resize_cb && !ih->data->inside_resize)
    {
      ih->data->inside_resize = 1;
      resize_cb(ih, w, h);
      ih->data->inside_resize = 0;
    }

    iupwinuiCanvasCallAction(ih);
  });

  canvas.ManipulationMode(ManipulationModes::Scale | ManipulationModes::Rotate | ManipulationModes::TranslateX | ManipulationModes::TranslateY);

  aux->manipulationStartedToken = canvas.ManipulationStarted([ih](IInspectable const&, ManipulationStartedRoutedEventArgs const& args) {
    if (args.PointerDeviceType() == Microsoft::UI::Input::PointerDeviceType::Mouse)
      return;
    auto p = args.Position();
    winuiCanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_BEGIN, p, 1.0, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_BEGIN, p, 0, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_BEGIN, p, 0, 0);
  });

  aux->manipulationDeltaToken = canvas.ManipulationDelta([ih](IInspectable const&, ManipulationDeltaRoutedEventArgs const& args) {
    if (args.PointerDeviceType() == Microsoft::UI::Input::PointerDeviceType::Mouse)
      return;
    auto p = args.Position();
    auto c = args.Cumulative();
    winuiCanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_CHANGED, p, c.Scale, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_CHANGED, p, c.Rotation, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_CHANGED, p, c.Translation.X, c.Translation.Y);
  });

  aux->manipulationCompletedToken = canvas.ManipulationCompleted([ih](IInspectable const&, ManipulationCompletedRoutedEventArgs const& args) {
    if (args.PointerDeviceType() == Microsoft::UI::Input::PointerDeviceType::Mouse)
      return;
    auto p = args.Position();
    auto c = args.Cumulative();
    winuiCanvasFireGesture(ih, IUP_GESTURE_PINCH, IUP_GESTURE_END, p, c.Scale, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_ROTATE, IUP_GESTURE_END, p, c.Rotation, 0);
    winuiCanvasFireGesture(ih, IUP_GESTURE_PAN, IUP_GESTURE_END, p, c.Translation.X, c.Translation.Y);
  });

  aux->tappedToken = canvas.Tapped([ih](IInspectable const&, TappedRoutedEventArgs const& args) {
    auto c = winuiGetHandle<Canvas>(ih);
    auto p = args.GetPosition(c);
    winuiCanvasFireGesture(ih, IUP_GESTURE_TAP, IUP_GESTURE_END, p, 1, 0);
  });

  aux->doubleTappedToken = canvas.DoubleTapped([ih](IInspectable const&, DoubleTappedRoutedEventArgs const& args) {
    auto c = winuiGetHandle<Canvas>(ih);
    auto p = args.GetPosition(c);
    winuiCanvasFireGesture(ih, IUP_GESTURE_TAP, IUP_GESTURE_END, p, 2, 0);
  });

  aux->holdingToken = canvas.Holding([ih](IInspectable const&, HoldingRoutedEventArgs const& args) {
    if (args.HoldingState() != HoldingState::Started)
      return;
    auto c = winuiGetHandle<Canvas>(ih);
    auto p = args.GetPosition(c);
    winuiCanvasFireGesture(ih, IUP_GESTURE_LONGPRESS, IUP_GESTURE_END, p, 0, 0);
  });

  canvas.Loaded([ih](IInspectable const&, RoutedEventArgs const&) {
    iupwinuiCanvasCallAction(ih);
  });

  Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
  if (parentCanvas)
    parentCanvas.Children().Append(canvas);

  winuiSetAux(ih, IUPWINUI_CANVAS_AUX, aux);
  winuiStoreHandle(ih, canvas);

  winuiCanvasSetBgColorAttrib(ih, IupGetAttribute(ih, "BGCOLOR"));

  winuiCanvasSetDXAttrib(ih, nullptr);
  winuiCanvasSetDYAttrib(ih, nullptr);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

static void winuiCanvasUnMapMethod(Ihandle* ih)
{
  iupwinPointerGrabStop(ih);
  iupAttribSet(ih, "_IUPCANVAS_PGRAB_ACTIVE", nullptr);

  iupwinKeyboardGrabStop(ih);
  iupAttribSet(ih, "_IUPCANVAS_GRAB_ACTIVE", nullptr);

  if (winuiCanvasIsGLCanvas(ih))
  {
    winuiGLCanvasUnMapMethod(ih);
    return;
  }

  auto* aux = winuiGetAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);

  {
    HWND glHwnd = reinterpret_cast<HWND>(iupAttribGet(ih, "HWND"));
    if (glHwnd)
      DestroyWindow(glHwnd);
    iupAttribSet(ih, "HWND", nullptr);
    iupAttribSet(ih, "_IUPGL_COMPOSITE_CB", nullptr);
  }

  if (ih->handle && aux)
  {
    auto canvas = winuiGetHandle<Canvas>(ih);
    if (canvas)
    {
      if (aux->pointerPressedToken)
        canvas.PointerPressed(aux->pointerPressedToken);
      if (aux->pointerReleasedToken)
        canvas.PointerReleased(aux->pointerReleasedToken);
      if (aux->pointerMovedToken)
        canvas.PointerMoved(aux->pointerMovedToken);
      if (aux->pointerEnteredToken)
        canvas.PointerEntered(aux->pointerEnteredToken);
      if (aux->pointerExitedToken)
        canvas.PointerExited(aux->pointerExitedToken);
      if (aux->pointerWheelToken)
        canvas.PointerWheelChanged(aux->pointerWheelToken);
      if (aux->keyDownToken)
        canvas.KeyDown(aux->keyDownToken);
      if (aux->keyUpToken)
        canvas.KeyUp(aux->keyUpToken);
      if (aux->charReceivedToken)
        canvas.CharacterReceived(aux->charReceivedToken);
      if (aux->gotFocusToken)
        canvas.GotFocus(aux->gotFocusToken);
      if (aux->lostFocusToken)
        canvas.LostFocus(aux->lostFocusToken);
      if (aux->sizeChangedToken)
        canvas.SizeChanged(aux->sizeChangedToken);
      if (aux->manipulationStartedToken)
        canvas.ManipulationStarted(aux->manipulationStartedToken);
      if (aux->manipulationDeltaToken)
        canvas.ManipulationDelta(aux->manipulationDeltaToken);
      if (aux->manipulationCompletedToken)
        canvas.ManipulationCompleted(aux->manipulationCompletedToken);
      if (aux->tappedToken)
        canvas.Tapped(aux->tappedToken);
      if (aux->doubleTappedToken)
        canvas.DoubleTapped(aux->doubleTappedToken);
      if (aux->holdingToken)
        canvas.Holding(aux->holdingToken);
    }

    if (aux->sbHoriz && aux->sbHorizScrollToken)
      aux->sbHoriz.Scroll(aux->sbHorizScrollToken);
    if (aux->sbVert && aux->sbVertScrollToken)
      aux->sbVert.Scroll(aux->sbVertScrollToken);

    iupwinuiRemoveFromParent(ih);
    winuiReleaseHandle<Canvas>(ih);
  }

  {
    auto* buffer = reinterpret_cast<ID2D1Bitmap1*>(iupAttribGet(ih, "_IUPWINUI_CANVAS_BUFFER"));
    if (buffer)
    {
      buffer->Release();
      iupAttribSet(ih, "_IUPWINUI_CANVAS_BUFFER", nullptr);
    }
  }

  if (aux)
    *aux->alive = false;
  winuiFreeAux<IupWinUICanvasAux>(ih, IUPWINUI_CANVAS_AUX);
  ih->handle = nullptr;
}

static void winuiCanvasLayoutUpdateMethod(Ihandle* ih)
{
  if (winuiCanvasIsGLCanvas(ih))
  {
    winuiGLCanvasLayoutUpdateMethod(ih);
    return;
  }

  auto canvas = winuiGetHandle<Canvas>(ih);
  if (!canvas)
    return;

  double scale = iupwinuiGetScale(ih);
  double dw = canvas.Width(), dh = canvas.Height();
  int old_w = std::isnan(dw) ? 0 : static_cast<int>(dw * scale + 0.5);
  int old_h = std::isnan(dh) ? 0 : static_cast<int>(dh * scale + 0.5);

  iupdrvBaseLayoutUpdateMethod(ih);
  winuiCanvasUpdateChildLayout(ih);

  RectangleGeometry clip;
  clip.Rect({ 0, 0, static_cast<float>(ih->currentwidth / scale), static_cast<float>(ih->currentheight / scale) });
  canvas.Clip(clip);

  int new_w = ih->currentwidth;
  int new_h = ih->currentheight;

  if (new_w != old_w || new_h != old_h)
  {
    int content_w, content_h;
    winuiCanvasGetContentSize(ih, &content_w, &content_h);

    auto resize_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RESIZE_CB"));
    if (resize_cb && !ih->data->inside_resize)
    {
      ih->data->inside_resize = 1;
      resize_cb(ih, content_w, content_h);
      ih->data->inside_resize = 0;
    }

    iupwinuiCanvasCallAction(ih);
  }
}

static int winuiCanvasSetUpdateRectAttrib(Ihandle* ih, const char* value)
{
  int x1, y1, x2, y2;
  if (value && !iupAttribGet(ih, "_IUP_GLCONTROLDATA") && iupStrToRect(value, &x1, &y1, &x2, &y2))
  {
    int px1, py1, px2, py2;
    char* pending = iupAttribGet(ih, "_IUPWINUI_UPDATERECT");
    if (pending && iupStrToRect(pending, &px1, &py1, &px2, &py2))
    {
      if (px1 < x1) x1 = px1;
      if (py1 < y1) y1 = py1;
      if (px2 > x2) x2 = px2;
      if (py2 > y2) y2 = py2;
    }
    iupAttribSetStrf(ih, "_IUPWINUI_UPDATERECT", "%d %d %d %d", x1, y1, x2, y2);
    iupwinuiCanvasQueueRedraw(ih);
  }
  else
    iupdrvPostRedraw(ih);
  return 0;
}

extern "C" IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab)
{
  if (!grab)
  {
    if (iupAttribGet(ih, "_IUPCANVAS_GRAB_ACTIVE"))
    {
      iupwinKeyboardGrabStop(ih);
      iupCanvasKeyboardGrabChanged(ih, 0);
    }
    return;
  }

  iupCanvasKeyboardGrabChanged(ih, iupwinKeyboardGrabStart(ih, (HWND)IupGetAttribute(IupGetDialog(ih), "HWND"), iupwinuiKeyDecode));
}

extern "C" IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic)
{
  ic->Map = winuiCanvasMapMethod;
  ic->UnMap = winuiCanvasUnMapMethod;
  ic->LayoutUpdate = winuiCanvasLayoutUpdateMethod;

  iupClassRegisterCallback(ic, "GESTURE_CB", "iiiidd");

  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, winuiCanvasSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "DRAWSIZE", winuiCanvasGetDrawSizeAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "UPDATERECT", nullptr, winuiCanvasSetUpdateRectAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DX", nullptr, winuiCanvasSetDXAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DY", nullptr, winuiCanvasSetDYAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSX", iupCanvasGetPosXAttrib, winuiCanvasSetPosXAttrib, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSY", iupCanvasGetPosYAttrib, winuiCanvasSetPosYAttrib, "0", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "XAUTOHIDE", nullptr, nullptr, "YES", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "YAUTOHIDE", nullptr, nullptr, "YES", nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAWANTIALIAS", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BACKINGSTORE", nullptr, nullptr, "YES", nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", winuiCanvasGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
}
