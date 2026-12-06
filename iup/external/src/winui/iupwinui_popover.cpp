/** \file
 * \brief WinUI Driver - Popover Control
 *
 * Uses WinUI Flyout for anchored floating content.
 *
 * See Copyright Notice in "iup.h"
 */

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_class.h"
#include "iup_layout.h"
#include "iup_popover.h"
}

#include "iupwinui_drv.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Windows::Foundation;


static FlyoutPlacementMode winuiPopoverGetPlacement(Ihandle* ih)
{
  int position = iupPopoverGetPosition(ih);
  switch (position)
  {
  case IUP_POPOVER_TOP:           return FlyoutPlacementMode::Top;
  case IUP_POPOVER_LEFT:          return FlyoutPlacementMode::Left;
  case IUP_POPOVER_RIGHT:         return FlyoutPlacementMode::Right;
  case IUP_POPOVER_BOTTOMLEFT:    return FlyoutPlacementMode::BottomEdgeAlignedLeft;
  case IUP_POPOVER_BOTTOMRIGHT:   return FlyoutPlacementMode::BottomEdgeAlignedRight;
  case IUP_POPOVER_TOPLEFT:       return FlyoutPlacementMode::TopEdgeAlignedLeft;
  case IUP_POPOVER_TOPRIGHT:      return FlyoutPlacementMode::TopEdgeAlignedRight;
  case IUP_POPOVER_LEFTBOTTOM:    return FlyoutPlacementMode::LeftEdgeAlignedBottom;
  case IUP_POPOVER_LEFTTOP:       return FlyoutPlacementMode::LeftEdgeAlignedTop;
  case IUP_POPOVER_RIGHTBOTTOM:   return FlyoutPlacementMode::RightEdgeAlignedBottom;
  case IUP_POPOVER_RIGHTTOP:      return FlyoutPlacementMode::RightEdgeAlignedTop;
  default:                        return FlyoutPlacementMode::Bottom;
  }
}

static void winuiPopoverCallShowCB(Ihandle* ih, int state)
{
  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SHOW_CB"));
  if (cb)
  {
    if (cb(ih, state) == IUP_CLOSE)
      IupExitLoop();
  }
}

static int winuiPopoverSetVisibleAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
  {
    auto* anchor = reinterpret_cast<Ihandle*>(iupAttribGet(ih, "_IUP_POPOVER_ANCHOR"));
    int ax, ay, aw_px, ah_px;
    void* area_handle = iupPopoverGetAnchorHandle(ih, &ax, &ay, &aw_px, &ah_px);
    if (!area_handle)
      return 0;
    bool is_area = area_handle != anchor->handle;
    bool use_rect = is_area || iupAttribGet(ih, "ANCHORRECT") != nullptr;

    if (!ih->handle)
    {
      if (IupMap(ih) == IUP_ERROR)
        return 0;
    }

    auto* aux = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
    if (!aux || !aux->flyout)
      return 0;

    FrameworkElement anchorElem{nullptr};
    if (is_area)
      anchorElem = iupwinuiGetParentCanvas(anchor);
    else
      anchorElem = winuiGetHandle<FrameworkElement>(anchor);
    if (!anchorElem)
      return 0;

    if (ih->firstchild)
    {
      iupLayoutCompute(ih);
      iupLayoutUpdate(ih);
    }

    int placement = iupPopoverGetPosition(ih);
    aux->flyout.Placement(winuiPopoverGetPlacement(ih));

    if (!iupAttribGetBoolean(ih, "AUTOHIDE"))
    {
      Ihandle* dialog = IupGetDialog(anchor);
      if (dialog)
      {
        auto* dlgAux = winuiGetAux<IupWinUIDialogAux>(dialog, IUPWINUI_DIALOG_AUX);
        if (dlgAux && dlgAux->rootPanel)
          aux->flyout.OverlayInputPassThroughElement(dlgAux->rootPanel);
      }
    }

    {
      int offsetx = iupAttribGetInt(ih, "OFFSETX");
      int offsety = iupAttribGetInt(ih, "OFFSETY");

      if (offsetx != 0 || offsety != 0 || use_rect)
      {
        double scale = iupwinuiGetScale(ih);
        double aw = use_rect ? aw_px / scale : anchorElem.ActualWidth();
        double ah = use_rect ? ah_px / scale : anchorElem.ActualHeight();
        double bx = use_rect ? ax / scale : 0;
        double by = use_rect ? ay / scale : 0;
        double px, py;

        switch (placement)
        {
        case IUP_POPOVER_LEFT:
        case IUP_POPOVER_LEFTTOP:
        case IUP_POPOVER_LEFTBOTTOM:
          px = 0;
          break;
        case IUP_POPOVER_RIGHT:
        case IUP_POPOVER_RIGHTTOP:
        case IUP_POPOVER_RIGHTBOTTOM:
          px = aw;
          break;
        case IUP_POPOVER_BOTTOMLEFT:
        case IUP_POPOVER_TOPLEFT:
          px = 0;
          break;
        case IUP_POPOVER_BOTTOMRIGHT:
        case IUP_POPOVER_TOPRIGHT:
          px = aw;
          break;
        default:
          px = aw / 2;
          break;
        }

        switch (placement)
        {
        case IUP_POPOVER_TOP:
        case IUP_POPOVER_TOPLEFT:
        case IUP_POPOVER_TOPRIGHT:
          py = 0;
          break;
        case IUP_POPOVER_LEFTTOP:
        case IUP_POPOVER_RIGHTTOP:
          py = 0;
          break;
        case IUP_POPOVER_LEFTBOTTOM:
        case IUP_POPOVER_RIGHTBOTTOM:
          py = ah;
          break;
        case IUP_POPOVER_LEFT:
        case IUP_POPOVER_RIGHT:
          py = ah / 2;
          break;
        default:
          py = ah;
          break;
        }

        FlyoutShowOptions options;
        options.Placement(winuiPopoverGetPlacement(ih));
        options.Position(Point(static_cast<float>(bx + px + offsetx / scale), static_cast<float>(by + py + offsety / scale)));
        aux->flyout.ShowAt(anchorElem, options);
      }
      else
        aux->flyout.ShowAt(anchorElem);
    }
    aux->isVisible = true;

    winuiPopoverCallShowCB(ih, IUP_SHOW);
  }
  else
  {
    auto* aux = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
    if (aux && aux->isVisible)
    {
      aux->programmaticClose = true;
      aux->flyout.Hide();
      aux->programmaticClose = false;
      aux->isVisible = false;
      winuiPopoverCallShowCB(ih, IUP_HIDE);
    }
  }

  return 0;
}

static char* winuiPopoverGetVisibleAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
  if (aux)
    return iupStrReturnBoolean(aux->isVisible);
  return iupStrReturnBoolean(0);
}

static int winuiPopoverMapMethod(Ihandle* ih)
{
  auto* aux = new IupWinUIPopoverAux();

  aux->flyout = Flyout();
  aux->innerCanvas = Canvas();

  aux->flyout.Content(aux->innerCanvas);
  aux->flyout.Placement(winuiPopoverGetPlacement(ih));

  aux->flyout.ShouldConstrainToRootBounds(false);

  aux->closedToken = aux->flyout.Closed([ih](IInspectable const&, IInspectable const&) {
    auto* a = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
    if (a && a->isVisible)
    {
      a->isVisible = false;
      winuiPopoverCallShowCB(ih, IUP_HIDE);
    }
  });

  aux->closingToken = aux->flyout.Closing([ih](FlyoutBase const&, FlyoutBaseClosingEventArgs const& args) {
    auto* a = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
    if (a && a->programmaticClose)
      return;
    if (!iupAttribGetBoolean(ih, "AUTOHIDE"))
      args.Cancel(true);
  });

  winuiSetAux(ih, IUPWINUI_POPOVER_AUX, aux);
  Canvas canvasCopy = aux->innerCanvas;
  winuiStoreHandle(ih, canvasCopy);
  return IUP_NOERROR;
}

static void winuiPopoverUnMapMethod(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);

  if (aux)
  {
    if (aux->flyout)
    {
      if (aux->closingToken)
        aux->flyout.Closing(aux->closingToken);
      if (aux->closedToken)
        aux->flyout.Closed(aux->closedToken);
    }

    if (aux->isVisible)
      aux->flyout.Hide();

    winuiReleaseHandle<Canvas>(ih);
  }

  winuiFreeAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
  ih->handle = nullptr;
}

static void winuiPopoverLayoutUpdateMethod(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIPopoverAux>(ih, IUPWINUI_POPOVER_AUX);
  if (!aux || !aux->innerCanvas)
    return;

  double scale = iupwinuiGetScale(ih);
  aux->innerCanvas.Width(ih->currentwidth / scale);
  aux->innerCanvas.Height(ih->currentheight / scale);

  if (ih->firstchild)
  {
    ih->iclass->SetChildrenPosition(ih, 0, 0);
    iupLayoutUpdate(ih->firstchild);
  }
}

static void* winuiPopoverGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  (void)child;
  return ih->handle;
}

extern "C" IUP_SDK_API void iupdrvPopoverInitClass(Iclass* ic)
{
  ic->Map = winuiPopoverMapMethod;
  ic->UnMap = winuiPopoverUnMapMethod;
  ic->LayoutUpdate = winuiPopoverLayoutUpdateMethod;
  ic->GetInnerNativeContainerHandle = winuiPopoverGetInnerNativeContainerHandleMethod;

  iupClassRegisterAttribute(ic, "VISIBLE", winuiPopoverGetVisibleAttrib, winuiPopoverSetVisibleAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

}
