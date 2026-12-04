/** \file
 * \brief WinUI Driver - Tabs Control
 *
 * Uses WinUI TabView control.
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdlib>
#include <cstring>
#include <cmath>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_key.h"
#include "iup_drvfont.h"
#include "iup_tabs.h"
#include "iup_image.h"
}

#include "iupwinui_drv.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Windows::Foundation;


#define IUPWINUI_TABS_AUX "_IUPWINUI_TABS_AUX"
#define IUPWINUI_TABITEMNATIVE "_IUPWINUI_TABITEMNATIVE"
#define IUPWINUI_TABIMAGE_NATIVE "_IUPWINUI_TABIMAGE_NATIVE"
#define IUPWINUI_TABLABEL_NATIVE "_IUPWINUI_TABLABEL_NATIVE"
#define IUPWINUI_TABRIGHTTOKEN "_IUPWINUI_TABRIGHTTOKEN"

static void winuiTabsReleaseChildAttrib(Ihandle* child, const char* attr_name)
{
  void* ptr = reinterpret_cast<void*>(iupAttribGet(child, attr_name));
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::attach_abi(obj, ptr);
  }
  iupAttribSet(child, attr_name, nullptr);
}

struct IupWinUITabsAux
{
  event_token selectionChangedToken;
  event_token tabCloseToken;
  event_token keyDownToken;
  event_token tabItemsChangedToken;
  int ignoreChange;
  int previousIndex;

  winrt::event_token gotFocusToken{};
  winrt::event_token lostFocusToken{};

  IupWinUITabsAux() : selectionChangedToken{}, tabCloseToken{}, keyDownToken{}, tabItemsChangedToken{}, ignoreChange(0), previousIndex(0) {}
};

static TabView winuiTabsGetTabView(Ihandle* ih)
{
  return winuiGetHandle<TabView>(ih);
}

static bool winuiTabsIsOwnSource(IInspectable const& sender, IInspectable const& source)
{
  DependencyObject self = sender.try_as<DependencyObject>();
  DependencyObject src = source.try_as<DependencyObject>();
  if (src == self)
    return true;
  for (DependencyObject d = src; d && d != self; d = VisualTreeHelper::GetParent(d))
  {
    if (d.try_as<TabViewItem>())
      return true;
  }
  return false;
}

static void winuiTabsSelectionChanged(Ihandle* ih, IInspectable const& sender, SelectionChangedEventArgs const& args)
{
  (void)sender;
  (void)args;

  auto* aux = winuiGetAux<IupWinUITabsAux>(ih, IUPWINUI_TABS_AUX);
  if (!aux || aux->ignoreChange)
    return;

  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return;

  int newIndex = tabView.SelectedIndex();
  int oldIndex = aux->previousIndex;

  if (newIndex == oldIndex)
    return;

  Ihandle* newChild = IupGetChild(ih, newIndex);
  Ihandle* oldChild = IupGetChild(ih, oldIndex);

  auto cb = reinterpret_cast<IFnnn>(IupGetCallback(ih, "TABCHANGE_CB"));
  if (cb)
    cb(ih, newChild, oldChild);

  auto cb2 = reinterpret_cast<IFnii>(IupGetCallback(ih, "TABCHANGEPOS_CB"));
  if (cb2)
    cb2(ih, newIndex, oldIndex);

  aux->previousIndex = newIndex;
}

static Controls::Image winuiTabsGetTabImage(Ihandle* child)
{
  void* ptr = reinterpret_cast<void*>(iupAttribGet(child, IUPWINUI_TABIMAGE_NATIVE));
  if (!ptr)
    return nullptr;

  IInspectable obj{nullptr};
  winrt::copy_from_abi(obj, ptr);
  return obj.try_as<Controls::Image>();
}

static TextBlock winuiTabsGetTabLabel(Ihandle* child)
{
  void* ptr = reinterpret_cast<void*>(iupAttribGet(child, IUPWINUI_TABLABEL_NATIVE));
  if (!ptr)
    return nullptr;

  IInspectable obj{nullptr};
  winrt::copy_from_abi(obj, ptr);
  return obj.try_as<TextBlock>();
}

static void winuiTabsUpdateLabelColor(Ihandle* ih, Ihandle* child, const char* fgcolor)
{
  TextBlock tabLabel = winuiTabsGetTabLabel(child);
  const char* value = iupAttribGet(child, "TABFORECOLOR");
  unsigned char r, g, b;

  if (!tabLabel)
    return;

  if (!iupStrToRGB(value, &r, &g, &b))
  {
    value = fgcolor;
    if (!iupStrToRGB(value, &r, &g, &b) || iupClassObjectIsGlobalDefaultColor(ih, "FGCOLOR", value))
    {
      tabLabel.ClearValue(TextBlock::ForegroundProperty());
      return;
    }
  }

  Windows::UI::Color color;
  color.A = 255;
  color.R = r;
  color.G = g;
  color.B = b;
  tabLabel.Foreground(SolidColorBrush(color));
}

static void winuiTabsSetItemIcon(Ihandle* child, const char* tabimage, Ihandle* ih)
{
  Controls::Image img = winuiTabsGetTabImage(child);
  if (!img)
    return;

  if (!tabimage)
  {
    img.Visibility(Visibility::Collapsed);
    return;
  }

  void* imghandle = iupImageGetImage(tabimage, ih, 0, nullptr);
  WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
  if (!bitmap)
    return;

  int raw_w = 0, raw_h = 0;
  iupdrvImageGetInfo(imghandle, &raw_w, &raw_h, nullptr);
  int dst_w = raw_w, dst_h = raw_h;
  iupTabsScaleImageSize(ih, raw_w, raw_h, &dst_w, &dst_h);

  img.Source(bitmap);
  if (dst_w > 0 && dst_h > 0)
    winuiImageSetPixelSize(ih, img, dst_w, dst_h);
  else
    winuiImageSetPixelSize(ih, img, raw_w, raw_h);
  img.Visibility(Visibility::Visible);
}

static TabViewItem winuiTabsGetTabViewItem(Ihandle* child)
{
  void* ptr = reinterpret_cast<void*>(iupAttribGet(child, IUPWINUI_TABITEMNATIVE));
  if (!ptr)
    return nullptr;

  IInspectable obj{nullptr};
  winrt::copy_from_abi(obj, ptr);
  return obj.try_as<TabViewItem>();
}

static int winuiTabsGetItemPos(TabView const& tabView, TabViewItem const& item)
{
  uint32_t count = tabView.TabItems().Size();
  for (uint32_t i = 0; i < count; i++)
  {
    if (tabView.TabItems().GetAt(i).try_as<TabViewItem>() == item)
      return static_cast<int>(i);
  }
  return -1;
}

static void winuiTabsRevokeRightTapped(Ihandle* child)
{
  const char* tok = iupAttribGet(child, IUPWINUI_TABRIGHTTOKEN);
  if (!tok)
    return;

  TabViewItem item = winuiTabsGetTabViewItem(child);
  if (item)
    item.RightTapped(event_token{ static_cast<int64_t>(std::strtoll(tok, nullptr, 10)) });

  iupAttribSet(child, IUPWINUI_TABRIGHTTOKEN, nullptr);
}

static int winuiTabsSetTabTipAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child && ih->handle)
  {
    TabViewItem item = winuiTabsGetTabViewItem(child);
    if (item)
    {
      if (value)
        ToolTipService::SetToolTip(item, box_value(winrt::hstring(iupwinuiStringToHString(value))));
      else
        ToolTipService::SetToolTip(item, nullptr);
    }
  }

  return 0;
}

static void winuiTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (!ih->handle)
    return;

  iupAttribSet(ih, "_IUPTABS_REORDERING", "1");

  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
  {
    iupAttribSet(ih, "_IUPTABS_REORDERING", nullptr);
    return;
  }

  TabViewItem item;

  int pos = IupGetChildPos(ih, child);

  StackPanel headerPanel;
  headerPanel.Orientation(Orientation::Horizontal);
  headerPanel.Spacing(4);

  Controls::Image tabImage;
  tabImage.Stretch(Stretch::None);
  tabImage.VerticalAlignment(VerticalAlignment::Center);
  tabImage.Visibility(Visibility::Collapsed);
  headerPanel.Children().Append(tabImage);

  char* title = iupAttribGetId(ih, "TABTITLE", pos);
  if (!title) title = iupAttribGet(child, "TABTITLE");

  TextBlock tabLabel;
  if (title)
  {
    char c = 0;
    iupwinuiSetMnemonicText(tabLabel, title, &c);
    iupKeySetMnemonic(ih, c, pos);
  }
  else
  {
    tabLabel.Text(hstring(L"Tab"));
    iupKeySetMnemonic(ih, 0, pos);
  }
  tabLabel.VerticalAlignment(VerticalAlignment::Center);

  if (ih->data->horiz_padding || ih->data->vert_padding)
  {
    double scale = iupwinuiGetScale(ih);
    tabLabel.Margin(ThicknessHelper::FromLengths(ih->data->horiz_padding / scale, ih->data->vert_padding / scale, ih->data->horiz_padding / scale, ih->data->vert_padding / scale));
  }

  tabLabel.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
  tabLabel.Measure(Size(10000.0f, 10000.0f));
  tabLabel.MinWidth(tabLabel.DesiredSize().Width);
  tabLabel.ClearValue(TextBlock::FontWeightProperty());

  headerPanel.Children().Append(tabLabel);

  item.Header(headerPanel);

  void* imgPtr = nullptr;
  winrt::copy_to_abi(tabImage, imgPtr);
  iupAttribSet(child, IUPWINUI_TABIMAGE_NATIVE, static_cast<char*>(imgPtr));

  void* lblPtr = nullptr;
  winrt::copy_to_abi(tabLabel, lblPtr);
  iupAttribSet(child, IUPWINUI_TABLABEL_NATIVE, static_cast<char*>(lblPtr));

  iupTabsGetTabForeColor(ih, child, pos);
  winuiTabsUpdateLabelColor(ih, child, iupAttribGet(ih, "FGCOLOR"));

  char* tabimage = iupAttribGetId(ih, "TABIMAGE", pos);
  if (!tabimage) tabimage = iupAttribGet(child, "TABIMAGE");
  if (tabimage)
    winuiTabsSetItemIcon(child, tabimage, ih);

  if (ih->data->show_close)
    item.IsClosable(true);
  else
    item.IsClosable(false);

  Canvas contentCanvas;
  contentCanvas.HorizontalAlignment(HorizontalAlignment::Stretch);
  contentCanvas.VerticalAlignment(VerticalAlignment::Stretch);
  item.Content(contentCanvas);

  void* canvasPtr = nullptr;
  winrt::copy_to_abi(contentCanvas, canvasPtr);
  iupAttribSet(child, "_IUPTAB_CONTAINER", static_cast<char*>(canvasPtr));

  void* itemPtr = nullptr;
  winrt::copy_to_abi(item, itemPtr);
  iupAttribSet(child, IUPWINUI_TABITEMNATIVE, static_cast<char*>(itemPtr));

  iupAttribSetHandleName(child);

  {
    auto* aux = winuiGetAux<IupWinUITabsAux>(ih, IUPWINUI_TABS_AUX);
    int cur = tabView.SelectedIndex();
    IInspectable curItem = (cur >= 0 && cur < static_cast<int>(tabView.TabItems().Size())) ? tabView.TabItems().GetAt(cur) : nullptr;

    if (aux)
      aux->ignoreChange = 1;

    tabView.TabItems().InsertAt(pos, item);

    uint32_t index;
    if (curItem && tabView.TabItems().IndexOf(curItem, index) && static_cast<int>(index) != tabView.SelectedIndex())
    {
      tabView.SelectedIndex(static_cast<int>(index));
      if (aux)
        aux->previousIndex = static_cast<int>(index);
    }

    if (aux)
      aux->ignoreChange = 0;
  }

  event_token rightToken = item.RightTapped([ih](IInspectable const& sender, Input::RightTappedRoutedEventArgs const&) {
    auto tappedItem = sender.try_as<TabViewItem>();
    if (!tappedItem)
      return;
    TabView tv = winuiTabsGetTabView(ih);
    if (!tv)
      return;
    int tappedPos = winuiTabsGetItemPos(tv, tappedItem);
    if (tappedPos < 0)
      return;
    IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "RIGHTCLICK_CB"));
    if (cb)
      cb(ih, tappedPos);
  });
  iupAttribSetStrf(child, IUPWINUI_TABRIGHTTOKEN, "%lld", static_cast<long long>(rightToken.value));

  {
    int pos = IupGetChildPos(ih, child);
    const char* tabtip = iupAttribGetId(ih, "TABTIP", pos);
    if (tabtip)
      ToolTipService::SetToolTip(item, box_value(winrt::hstring(iupwinuiStringToHString(tabtip))));
  }

  iupAttribSet(ih, "_IUPTABS_REORDERING", nullptr);
}

static int winuiTabsSetTabVisibleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (!child)
    return 0;

  TabViewItem item = winuiTabsGetTabViewItem(child);
  if (item)
  {
    if (iupStrBoolean(value))
      item.Visibility(Visibility::Visible);
    else if (item.Visibility() == Visibility::Visible)
    {
      iupTabsCheckCurrentTab(ih, pos, 0);
      item.Visibility(Visibility::Collapsed);
    }
  }

  return 0;
}

static void winuiTabsCloseRequested(Ihandle* ih, TabView const& sender, TabViewTabCloseRequestedEventArgs const& args)
{
  (void)sender;

  TabViewItem item = args.Tab();
  if (!item)
    return;

  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return;

  int pos = winuiTabsGetItemPos(tabView, item);
  if (pos < 0)
    return;

  int ret = IUP_DEFAULT;
  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "TABCLOSE_CB"));
  if (cb)
    ret = cb(ih, pos);

  if (ret == IUP_CONTINUE)
  {
    Ihandle* child = IupGetChild(ih, pos);
    if (child)
    {
      IupDetach(child);
      IupDestroy(child);
    }
  }
  else if (ret == IUP_DEFAULT)
  {
    winuiTabsSetTabVisibleAttrib(ih, pos, "NO");
  }
}

static int winuiTabsMapMethod(Ihandle* ih)
{
  TabView tabView;
  tabView.HorizontalAlignment(HorizontalAlignment::Left);
  tabView.VerticalAlignment(VerticalAlignment::Top);

  tabView.IsAddTabButtonVisible(false);
  tabView.TabWidthMode(TabViewWidthMode::SizeToContent);
  tabView.CanReorderTabs(false);
  tabView.KeyboardAccelerators().Clear();

  auto* aux = new IupWinUITabsAux();

  aux->selectionChangedToken = tabView.SelectionChanged([ih](IInspectable const& sender, SelectionChangedEventArgs const& args) {
    winuiTabsSelectionChanged(ih, sender, args);
  });

  aux->tabCloseToken = tabView.TabCloseRequested([ih](TabView const& sender, TabViewTabCloseRequestedEventArgs const& args) {
    winuiTabsCloseRequested(ih, sender, args);
  });

  aux->tabItemsChangedToken = tabView.TabItemsChanged([ih](TabView const&, Windows::Foundation::Collections::IVectorChangedEventArgs const& args) {
    if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
      return;

    auto change = args.CollectionChange();
    if (change == Windows::Foundation::Collections::CollectionChange::ItemRemoved)
    {
      iupAttribSetInt(ih, "_IUPTABS_REORDER_FROM", static_cast<int>(args.Index()));
    }
    else if (change == Windows::Foundation::Collections::CollectionChange::ItemInserted)
    {
      const char* from_str = iupAttribGet(ih, "_IUPTABS_REORDER_FROM");
      if (from_str)
      {
        int from = iupAttribGetInt(ih, "_IUPTABS_REORDER_FROM");
        int to = static_cast<int>(args.Index());
        iupAttribSet(ih, "_IUPTABS_REORDER_FROM", nullptr);

        if (from != to)
        {
          auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "REORDER_CB"));
          if (cb)
            cb(ih, from, to);
        }
      }
    }
  });

  aux->keyDownToken = tabView.PreviewKeyDown([ih](IInspectable const& sender, Input::KeyRoutedEventArgs const& args) {
    if (!winuiTabsIsOwnSource(sender, args.OriginalSource()))
      return;
    if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
      args.Handled(true);
  });

  Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
  if (parentCanvas)
    parentCanvas.Children().Append(tabView);

  aux->gotFocusToken = tabView.GotFocus([ih](IInspectable const& sender, RoutedEventArgs const& args) {
    if (winuiTabsIsOwnSource(sender, args.OriginalSource()))
      iupwinuiFocusInOutEvent(ih, 1);
  });
  aux->lostFocusToken = tabView.LostFocus([ih](IInspectable const& sender, RoutedEventArgs const& args) {
    if (winuiTabsIsOwnSource(sender, args.OriginalSource()))
      iupwinuiFocusInOutEvent(ih, 0);
  });

  winuiSetAux(ih, IUPWINUI_TABS_AUX, aux);
  winuiStoreHandle(ih, tabView);

  /* Create pages and tabs */
  if (ih->firstchild)
  {
    Ihandle* child;
    auto* current_child = reinterpret_cast<Ihandle*>(iupAttribGet(ih, "_IUPTABS_VALUE_HANDLE"));

    for (child = ih->firstchild; child; child = child->brother)
      winuiTabsChildAddedMethod(ih, child);

    if (current_child)
    {
      IupSetAttribute(ih, "VALUE_HANDLE", reinterpret_cast<char*>(current_child));

      /* current value is now given by the native system */
      iupAttribSet(ih, "_IUPTABS_VALUE_HANDLE", nullptr);
    }

    if (!current_child)
      iupdrvTabsSetCurrentTab(ih, 0);
  }

  return IUP_NOERROR;
}

static void winuiTabsUnMapMethod(Ihandle* ih)
{
  Ihandle* child;
  for (child = ih->firstchild; child; child = child->brother)
  {
    winuiTabsRevokeRightTapped(child);
    winuiTabsReleaseChildAttrib(child, "_IUPTAB_CONTAINER");
    winuiTabsReleaseChildAttrib(child, IUPWINUI_TABITEMNATIVE);
    winuiTabsReleaseChildAttrib(child, IUPWINUI_TABIMAGE_NATIVE);
    winuiTabsReleaseChildAttrib(child, IUPWINUI_TABLABEL_NATIVE);
  }

  auto* aux = winuiGetAux<IupWinUITabsAux>(ih, IUPWINUI_TABS_AUX);
  if (aux)
  {
    TabView tabView = winuiTabsGetTabView(ih);
    if (tabView)
    {
      tabView.SelectionChanged(aux->selectionChangedToken);
      tabView.TabCloseRequested(aux->tabCloseToken);
      tabView.TabItemsChanged(aux->tabItemsChangedToken);
      if (aux->keyDownToken)
        tabView.PreviewKeyDown(aux->keyDownToken);
      if (aux->gotFocusToken)
        tabView.GotFocus(aux->gotFocusToken);
      if (aux->lostFocusToken)
        tabView.LostFocus(aux->lostFocusToken);
    }
    delete aux;
    iupAttribSet(ih, IUPWINUI_TABS_AUX, nullptr);
  }

  if (ih->handle)
  {
    iupwinuiRemoveFromParent(ih);
    winuiReleaseHandle<TabView>(ih);
  }
  ih->handle = nullptr;
}

static void winuiTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (!ih->handle)
    return;

  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return;

  iupTabsCheckCurrentTab(ih, pos, 1);

  auto* aux = winuiGetAux<IupWinUITabsAux>(ih, IUPWINUI_TABS_AUX);
  if (aux) aux->ignoreChange = 1;

  winuiTabsRevokeRightTapped(child);

  if (pos >= 0 && static_cast<uint32_t>(pos) < tabView.TabItems().Size())
    tabView.TabItems().RemoveAt(pos);

  if (aux) aux->ignoreChange = 0;

  tabView.UpdateLayout();
  if (tabView.SelectedIndex() >= 0)
  {
    if (auto item = tabView.ContainerFromIndex(tabView.SelectedIndex()).try_as<UIElement>())
      item.StartBringIntoView();
  }

  winuiTabsReleaseChildAttrib(child, "_IUPTAB_CONTAINER");
  winuiTabsReleaseChildAttrib(child, IUPWINUI_TABITEMNATIVE);
  winuiTabsReleaseChildAttrib(child, IUPWINUI_TABIMAGE_NATIVE);
  winuiTabsReleaseChildAttrib(child, IUPWINUI_TABLABEL_NATIVE);
}

static int winuiTabsSetTabTitleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (!child)
    return 1;

  iupAttribSetStr(child, "TABTITLE", value);

  TextBlock tabLabel = winuiTabsGetTabLabel(child);
  if (tabLabel)
  {
    char c = 0;
    iupwinuiSetMnemonicText(tabLabel, value, &c);
    iupKeySetMnemonic(ih, c, pos);

    tabLabel.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
    tabLabel.Measure(Size(10000.0f, 10000.0f));
    tabLabel.MinWidth(tabLabel.DesiredSize().Width);
    tabLabel.ClearValue(TextBlock::FontWeightProperty());
  }

  return 1;
}

static int winuiTabsSetShowCloseAttrib(Ihandle* ih, const char* value)
{
  bool closable = iupStrBoolean(value) ? true : false;

  /* this setter replaces the core one, a tab added later reads show_close */
  ih->data->show_close = closable ? 1 : 0;

  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return 1;

  uint32_t count = tabView.TabItems().Size();
  for (uint32_t i = 0; i < count; i++)
  {
    auto item = tabView.TabItems().GetAt(i).try_as<TabViewItem>();
    if (item)
      item.IsClosable(closable);
  }

  return 1;
}

static int winuiTabsSetTabImageAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (!child)
    return 1;

  winuiTabsSetItemIcon(child, value, ih);

  return 1;
}

extern "C" IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return 0;
  return tabView.SelectedIndex();
}

IUP_DRV_API int iupwinuiIsInCurrentTab(Ihandle* ih)
{
  Ihandle* prev = ih;
  for (Ihandle* p = ih->parent; p; prev = p, p = p->parent)
  {
    if (IupClassMatch(p, "tabs") && IupGetChildPos(p, prev) != iupdrvTabsGetCurrentTab(p))
      return 0;
  }
  return 1;
}

extern "C" IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  TabView tabView = winuiTabsGetTabView(ih);
  if (!tabView)
    return;

  auto* aux = winuiGetAux<IupWinUITabsAux>(ih, IUPWINUI_TABS_AUX);
  if (aux)
    aux->ignoreChange = 1;

  tabView.SelectedIndex(pos);

  if (aux)
  {
    aux->ignoreChange = 0;
    aux->previousIndex = pos;
  }
}

extern "C" IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  (void)pos;
  TabViewItem item = winuiTabsGetTabViewItem(child);
  if (item)
    return item.Visibility() == Visibility::Visible ? 1 : 0;
  return 1;
}

extern "C" IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* ih)
{
  (void)ih;
  return 0;
}

extern "C" IUP_SDK_API int iupdrvTabsExtraMargin(void)
{
  return 0;
}

extern "C" IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* ih)
{
  (void)ih;
  return 1;
}

extern "C" IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int w = 0, h = 0;

  if (tab_title)
    iupdrvFontGetMultiLineStringSize(ih, tab_title, &w, &h);

  if (tab_image)
  {
    void* img = iupImageGetImage(tab_image, ih, 0, nullptr);
    if (img)
    {
      int img_w = 0, img_h = 0;
      iupdrvImageGetInfo(img, &img_w, &img_h, nullptr);
      iupTabsScaleImageSize(ih, img_w, img_h, &img_w, &img_h);
      w += img_w;
      if (img_h > h) h = img_h;
    }
  }

  double scale = iupwinuiGetScale(ih);

  w += static_cast<int>(ceil(24 * scale));
  h += static_cast<int>(ceil(10 * scale));

  if (w < static_cast<int>(ceil(90 * scale))) w = static_cast<int>(ceil(90 * scale));
  if (h < static_cast<int>(ceil(32 * scale))) h = static_cast<int>(ceil(32 * scale));

  *tab_width = w;
  *tab_height = h;
}

static void winuiTabsUpdatePagePadding(Ihandle* ih)
{
  Ihandle* child;
  double scale = iupwinuiGetScale(ih);
  Thickness margin = ThicknessHelper::FromLengths(ih->data->horiz_padding / scale, ih->data->vert_padding / scale, ih->data->horiz_padding / scale, ih->data->vert_padding / scale);

  for (child = ih->firstchild; child; child = child->brother)
  {
    TextBlock tabLabel = winuiTabsGetTabLabel(child);
    if (tabLabel)
      tabLabel.Margin(margin);
  }
}

static int winuiTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
  {
    winuiTabsUpdatePagePadding(ih);
    return 0;
  }
  else
    return 1;
}

static int winuiTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  for (Ihandle* child = ih->firstchild; child; child = child->brother)
    winuiTabsUpdateLabelColor(ih, child, value);

  return 1;
}

static int winuiTabsSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  TabView tabView = winuiTabsGetTabView(ih);
  if (tabView)
    tabView.CanReorderTabs(iupStrBoolean(value) ? true : false);
  return 1;
}

extern "C" IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  Ihandle* child = IupGetChild(ih, pos);
  (void)color;
  if (child)
    winuiTabsUpdateLabelColor(ih, child, iupAttribGet(ih, "FGCOLOR"));
}

extern "C" IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  ic->Map = winuiTabsMapMethod;
  ic->UnMap = winuiTabsUnMapMethod;
  ic->ChildAdded = winuiTabsChildAddedMethod;
  ic->ChildRemoved = winuiTabsChildRemovedMethod;

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, iupdrvBaseSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_NO_SAVE);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, winuiTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);

  /* IupTabs only */
  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, winuiTabsSetTabTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTIP", nullptr, winuiTabsSetTabTipAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", nullptr, winuiTabsSetTabImageAttrib, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, winuiTabsSetTabVisibleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, winuiTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHOWCLOSE", nullptr, winuiTabsSetShowCloseAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", nullptr, winuiTabsSetAllowReorderAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "TABTYPE", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MULTILINE", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
