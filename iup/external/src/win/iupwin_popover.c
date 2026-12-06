/** \file
 * \brief IupPopover control for Windows
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <commctrl.h>

#include <stdio.h>
#include <string.h>
#include <memory.h>
#include <stdarg.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_layout.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_classbase.h"
#include "iup_drvdraw.h"
#include "iup_draw.h"

#include "iupwin_drv.h"
#include "iupwin_handle.h"

#include "iup_popover.h"


#define IUPWIN_POPOVER_CLASS TEXT("IupPopover")

static LRESULT CALLBACK winPopoverProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
  switch (msg)
  {
    case WM_NCPAINT:
    {
      HDC hdc = GetWindowDC(hwnd);
      if (hdc)
      {
        RECT rect;
        GetWindowRect(hwnd, &rect);
        rect.right -= rect.left;
        rect.bottom -= rect.top;
        rect.left = 0;
        rect.top = 0;

        HPEN hPen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW));
        HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
        HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

        Rectangle(hdc, rect.left, rect.top, rect.right, rect.bottom);

        SelectObject(hdc, hOldBrush);
        SelectObject(hdc, hOldPen);
        DeleteObject(hPen);
        ReleaseDC(hwnd, hdc);
      }
      return 0;
    }

    case WM_ERASEBKGND:
    {
      Ihandle* ih = iupwinHandleGet(hwnd);
      if (ih)
      {
        RECT rect;
        long color = iupDrawStrToColor(iupBaseNativeParentGetBgColorAttrib(ih), 0);
        GetClientRect(hwnd, &rect);
        SetDCBrushColor((HDC)wp, RGB(iupDrawRed(color), iupDrawGreen(color), iupDrawBlue(color)));
        FillRect((HDC)wp, &rect, (HBRUSH)GetStockObject(DC_BRUSH));
        return 1;
      }
      break;
    }

    case WM_ACTIVATE:
    {
      if (LOWORD(wp) == WA_INACTIVE)
      {
        Ihandle* ih = iupwinHandleGet(hwnd);
        HWND new_hwnd = (HWND)lp;
        if (ih && iupAttribGetBoolean(ih, "AUTOHIDE"))
        {
          Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
          int ax, ay, aw, ah;
          HWND area_hwnd = (HWND)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
          HWND anchor_hwnd = (area_hwnd && area_hwnd == (HWND)anchor->handle) ? area_hwnd : NULL;
          HWND parent_hwnd = area_hwnd ? GetAncestor(area_hwnd, GA_ROOT) : NULL;

          if (new_hwnd && (IsChild(hwnd, new_hwnd) || new_hwnd == hwnd))
            break;

          /* Don't auto-hide if clicking on anchor or its children, let anchor handle toggle */
          if (anchor_hwnd && (new_hwnd == anchor_hwnd || IsChild(anchor_hwnd, new_hwnd)))
            break;

          if (parent_hwnd && (new_hwnd == parent_hwnd || IsChild(parent_hwnd, new_hwnd)))
          {
            POINT pt;
            GetCursorPos(&pt);
            HWND clicked = WindowFromPoint(pt);
            if (clicked && anchor_hwnd && (clicked == anchor_hwnd || IsChild(anchor_hwnd, clicked)))
              break;
            if (!anchor_hwnd && area_hwnd)
            {
              POINT origin;
              origin.x = ax;
              origin.y = ay;
              ClientToScreen(area_hwnd, &origin);
              if (pt.x >= origin.x && pt.x < origin.x + aw && pt.y >= origin.y && pt.y < origin.y + ah)
                break;
            }
          }

          IupSetAttribute(ih, "VISIBLE", "NO");
        }
      }
      break;
    }

    case WM_KEYDOWN:
    {
      if (wp == VK_ESCAPE)
      {
        Ihandle* ih = iupwinHandleGet(hwnd);
        if (ih && iupAttribGetBoolean(ih, "AUTOHIDE"))
        {
          IupSetAttribute(ih, "VISIBLE", "NO");
          return 0;
        }
      }
      break;
    }

    case WM_CLOSE:
    {
      Ihandle* ih = iupwinHandleGet(hwnd);
      if (ih)
        IupSetAttribute(ih, "VISIBLE", "NO");
      return 0;
    }

    default:
    {
      Ihandle* ih = iupwinHandleGet(hwnd);
      if (ih)
      {
        LRESULT result = 0;
        if (iupwinBaseContainerMsgProc(ih, msg, wp, lp, &result))
          return result;
      }
      break;
    }
  }

  return DefWindowProc(hwnd, msg, wp, lp);
}

static void winPopoverRegisterClass(void)
{
  static int registered = 0;
  if (!registered)
  {
    WNDCLASS wc;
    ZeroMemory(&wc, sizeof(WNDCLASS));

    wc.lpfnWndProc = winPopoverProc;
    wc.hInstance = iupwin_hinstance;
    wc.lpszClassName = IUPWIN_POPOVER_CLASS;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;

    RegisterClass(&wc);
    registered = 1;
  }
}

static int winPopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  HWND hwnd;

  if (iupStrBoolean(value))
  {
    Ihandle* anchor = (Ihandle*)iupAttribGet(ih, "_IUP_POPOVER_ANCHOR");
    HWND anchor_hwnd;
    RECT anchor_rect;
    int ax, ay, aw, ah;
    int x, y;

    anchor_hwnd = (HWND)iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw, &ah);
    if (!anchor_hwnd)
      return 0;

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    hwnd = (HWND)ih->handle;

    if (anchor_hwnd == (HWND)anchor->handle)
    {
      GetWindowRect(anchor_hwnd, &anchor_rect);
      SetRect(&anchor_rect, anchor_rect.left + ax, anchor_rect.top + ay, anchor_rect.left + ax + aw, anchor_rect.top + ay + ah);
    }
    else
    {
      POINT origin;
      origin.x = ax;
      origin.y = ay;
      ClientToScreen(anchor_hwnd, &origin);
      SetRect(&anchor_rect, origin.x, origin.y, origin.x + aw, origin.y + ah);
    }

    if (ih->firstchild)
    {
      iupLayoutCompute(ih);
      iupLayoutUpdate(ih);
    }

    iupPopoverCalcPosition(ih,
      anchor_rect.left, anchor_rect.top,
      anchor_rect.right - anchor_rect.left, anchor_rect.bottom - anchor_rect.top,
      ih->currentwidth, ih->currentheight,
      &x, &y);

    if (iupAttribGetBoolean(ih, "AUTOHIDE"))
    {
      SetWindowPos(hwnd, HWND_TOPMOST, x, y, ih->currentwidth, ih->currentheight, SWP_SHOWWINDOW);
      ShowWindow(hwnd, SW_SHOW);
      SetForegroundWindow(hwnd);
    }
    else
    {
      SetWindowPos(hwnd, HWND_TOPMOST, x, y, ih->currentwidth, ih->currentheight,
                   SWP_NOACTIVATE | SWP_SHOWWINDOW);
      ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    }

    {
      IFni show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
      if (show_cb)
        show_cb(ih, IUP_SHOW);
    }
  }
  else
  {
    if (ih->handle)
    {
      hwnd = (HWND)ih->handle;
      ShowWindow(hwnd, SW_HIDE);

      {
        IFni show_cb = (IFni)IupGetCallback(ih, "SHOW_CB");
        if (show_cb)
          show_cb(ih, IUP_HIDE);
      }
    }
  }

  return 0;
}

static char* winPopoverGetVisibleAttrib(Ihandle* ih)
{
  HWND hwnd;

  if (!ih->handle)
    return "NO";

  hwnd = (HWND)ih->handle;
  return iupStrReturnBoolean(IsWindowVisible(hwnd));
}

static void winPopoverLayoutUpdateMethod(Ihandle* ih)
{
  if (ih->firstchild)
  {
    ih->iclass->SetChildrenPosition(ih, 0, 0);
    iupLayoutUpdate(ih->firstchild);
  }
}

static int winPopoverMapMethod(Ihandle* ih)
{
  HWND hwnd;
  DWORD dwStyle = WS_POPUP | WS_BORDER | WS_CLIPCHILDREN;
  DWORD dwExStyle = WS_EX_TOOLWINDOW | WS_EX_TOPMOST;

  winPopoverRegisterClass();

  hwnd = CreateWindowEx(
    dwExStyle,
    IUPWIN_POPOVER_CLASS,
    NULL,
    dwStyle,
    CW_USEDEFAULT, CW_USEDEFAULT,
    10, 10,
    NULL,
    NULL,
    iupwin_hinstance,
    NULL
  );

  if (!hwnd)
    return IUP_ERROR;

  ih->handle = hwnd;

  iupwinHandleAdd(ih, hwnd);

  return IUP_NOERROR;
}

static void winPopoverUnMapMethod(Ihandle* ih)
{
  HWND hwnd = (HWND)ih->handle;

  if (hwnd)
  {
    iupwinHandleRemove(hwnd);
    DestroyWindow(hwnd);
  }

  ih->handle = NULL;
}

static void* winPopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return ih->handle;
}

IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = winPopoverMapMethod;
  ic->UnMap = winPopoverUnMapMethod;
  ic->LayoutUpdate = winPopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = winPopoverGetInnerNativeContainerHandleMethod;

  /* NOT_MAPPED because the setter does the mapping */
  iupClassRegisterAttribute(ic, "VISIBLE", winPopoverGetVisibleAttrib, winPopoverSetVisibleAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
}
