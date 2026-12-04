/** \file
 * \brief WinUI Driver - Table Control
 *
 * Uses Grid as root container with a StackPanel header row and
 * a ListView for data rows. Each row is a Grid with per-column
 * TextBlocks wrapped in Borders (for grid lines and focus indicator).
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstring>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <unordered_set>
#include <vector>
#include <string>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_globalattrib.h"
#include "iup_drvfont.h"
#include "iup_key.h"
#include "iup_table.h"
#include "iup_image.h"
#include "iup_drvinfo.h"
}

#include "iupwinui_drv.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Data.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Windows::Foundation;
using namespace Windows::UI;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Windows::ApplicationModel::DataTransfer;


static void winuiTableApplyCellStyle(Ihandle* ih, int lin, int col, Border border, TextBlock tb);

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static IupWinUITableAux* winuiTableGetAux(Ihandle* ih)
{
  return winuiGetAux<IupWinUITableAux>(ih, IUPWINUI_TABLE_AUX);
}

static ListView winuiTableGetListView(Ihandle* ih)
{
  char* ptr = iupAttribGet(ih, "_IUPWINUI_TABLE_LISTVIEW");
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ptr);
    return obj.try_as<ListView>();
  }
  return nullptr;
}

static void winuiTableSetRowAutomationName(Ihandle* ih, int lin, DependencyObject const& container)
{
  if (!container)
    return;

  std::string name;
  for (int col = 1; col <= ih->data->num_col; col++)
  {
    char* value = iupdrvTableGetCellValue(ih, lin, col);
    if (!value || !value[0])
      continue;

    if (!name.empty())
      name += ", ";
    name += value;
  }

  Automation::AutomationProperties::SetName(container, iupwinuiStringToHString(name.c_str()));
}

static std::vector<IInspectable> winuiTableCopyItems(Windows::Foundation::Collections::IVector<IInspectable> const& source, uint32_t count)
{
  std::vector<IInspectable> items(count);
  if (count)
    source.GetMany(0, items);
  return items;
}

static void winuiTableResetVirtualItems(IupWinUITableAux* aux, ListView listView, int count)
{
  std::vector<IInspectable> items(count);
  for (int i = 0; i < count; i++)
    items[i] = box_value(aux->next_item++);
  listView.ItemsSource(winrt::single_threaded_observable_vector<IInspectable>(std::move(items)));
}

static bool winuiTableSetVirtualItems(IupWinUITableAux* aux, ListView listView, int num_lin)
{
  auto source = listView.ItemsSource().try_as<Windows::Foundation::Collections::IObservableVector<IInspectable>>();
  if (!source)
  {
    winuiTableResetVirtualItems(aux, listView, num_lin);
    return true;
  }

  uint32_t size = source.Size();
  uint32_t count = static_cast<uint32_t>(num_lin);
  auto panel = listView.ItemsPanelRoot().try_as<ItemsStackPanel>();
  uint32_t realized = panel ? static_cast<uint32_t>(panel.LastCacheIndex() - panel.FirstCacheIndex() + 1) : 0;

  if ((size > count ? size - count : count - size) > realized)
  {
    auto items = winuiTableCopyItems(source, std::min(size, count));
    while (items.size() < count)
      items.push_back(box_value(aux->next_item++));
    source.ReplaceAll(items);
    return true;
  }

  while (size > count)
  {
    source.RemoveAtEnd();
    size--;
  }
  while (size++ < count)
    source.Append(box_value(aux->next_item++));
  return false;
}

static StackPanel winuiTableGetHeader(Ihandle* ih)
{
  char* ptr = iupAttribGet(ih, "_IUPWINUI_TABLE_HEADER");
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ptr);
    return obj.try_as<StackPanel>();
  }
  return nullptr;
}

static Grid winuiTableGetRowGrid(Ihandle* ih, int lin)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return nullptr;

  auto index = static_cast<uint32_t>(lin - 1);
  if (index >= listView.Items().Size())
    return nullptr;

  if (aux && aux->isVirtual)
  {
    auto container = listView.ContainerFromIndex(index);
    if (container)
    {
      auto lvi = container.try_as<ListViewItem>();
      if (lvi)
      {
        auto presenter = lvi.ContentTemplateRoot().try_as<ContentPresenter>();
        if (presenter)
          return presenter.Content().try_as<Grid>();
      }
    }
    return nullptr;
  }

  return listView.Items().GetAt(index).try_as<Grid>();
}

static Border winuiTableGetCellBorder(Grid rowGrid, int col)
{
  if (!rowGrid)
    return nullptr;

  for (uint32_t i = 0; i < rowGrid.Children().Size(); i++)
  {
    auto border = rowGrid.Children().GetAt(i).try_as<Border>();
    if (border && Grid::GetColumn(border) == col)
      return border;
  }
  return nullptr;
}

static TextBlock winuiTableGetCellTextBlock(Grid rowGrid, int col)
{
  Border border = winuiTableGetCellBorder(rowGrid, col);
  if (!border)
    return nullptr;

  auto child = border.Child();
  if (!child)
    return nullptr;

  auto tb = child.try_as<TextBlock>();
  if (tb)
    return tb;

  auto panel = child.try_as<Panel>();
  if (panel)
  {
    for (uint32_t i = 0; i < panel.Children().Size(); i++)
    {
      tb = panel.Children().GetAt(i).try_as<TextBlock>();
      if (tb)
        return tb;
    }
  }
  return nullptr;
}

static Controls::Image winuiTableGetCellImage(Grid rowGrid, int col)
{
  Border border = winuiTableGetCellBorder(rowGrid, col);
  if (!border)
    return nullptr;

  auto panel = border.Child().try_as<Panel>();
  if (panel)
  {
    for (uint32_t i = 0; i < panel.Children().Size(); i++)
    {
      auto img = panel.Children().GetAt(i).try_as<Controls::Image>();
      if (img)
        return img;
    }
  }
  return nullptr;
}

static void winuiTableFreeCell(char** cell)
{
  if (cell && *cell)
  {
    free(*cell);
    *cell = nullptr;
  }
}

static void winuiTableSetCell(char** cell, const char* value)
{
  if (*cell)
    free(*cell);

  if (value && value[0])
    *cell = iupStrDup(value);
  else
    *cell = nullptr;
}

static SolidColorBrush winuiTableGridLineBrush()
{
  if (iupGlobalIsDarkMode())
    return SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 60, 60, 60));
  else
    return SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 200, 200, 200));
}

static SolidColorBrush winuiTableHeaderBgBrush()
{
  unsigned char r, g, b;
  const char* bgcolor = IupGetGlobal("DLGBGCOLOR");
  if (iupStrToRGB(bgcolor, &r, &g, &b))
  {
    if (iupGlobalIsDarkMode())
    {
      r = (r + 20 > 255) ? 255 : r + 20;
      g = (g + 20 > 255) ? 255 : g + 20;
      b = (b + 20 > 255) ? 255 : b + 20;
    }
    else
    {
      r = (r > 20) ? r - 20 : 0;
      g = (g > 20) ? g - 20 : 0;
      b = (b > 20) ? b - 20 : 0;
    }
    return SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, r, g, b));
  }
  return SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 200, 200, 200));
}

static SolidColorBrush winuiTableFocusBrush()
{
  unsigned char r = 0, g = 0, b = 0;
  iupStrToRGB(IupGetGlobal("TXTFGCOLOR"), &r, &g, &b);
  return SolidColorBrush(ColorHelper::FromArgb(255, r, g, b));
}

static SolidColorBrush winuiTableSelectionBrush()
{
  using namespace Windows::UI::ViewManagement;
  UISettings settings;
  auto accent = settings.GetColorValue(UIColorType::Accent);
  return SolidColorBrush(ColorHelper::FromArgb(140, accent.R, accent.G, accent.B));
}

static bool winuiTableIsRowSelected(Ihandle* ih, int lin)
{
  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return false;

  if (listView.SelectionMode() == ListViewSelectionMode::None)
    return false;

  if (listView.SelectionMode() == ListViewSelectionMode::Single)
    return listView.SelectedIndex() == lin - 1;

  auto index = static_cast<uint32_t>(lin - 1);
  if (index >= listView.Items().Size())
    return false;

  auto container = listView.ContainerFromIndex(lin - 1).try_as<Primitives::SelectorItem>();
  if (container)
    return container.IsSelected();

  auto item = listView.Items().GetAt(index);
  uint32_t sel_idx;
  return listView.SelectedItems().IndexOf(item, sel_idx);
}

static void winuiTableUpdateRowColors(Ihandle* ih, int lin)
{
  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (!rowGrid)
    return;

  int num_col = ih->data->num_col;
  for (int j = 0; j < num_col; j++)
  {
    Border border = winuiTableGetCellBorder(rowGrid, j);
    TextBlock tb = winuiTableGetCellTextBlock(rowGrid, j);
    if (border && tb)
      winuiTableApplyCellStyle(ih, lin, j + 1, border, tb);
  }
}

static char* winuiTableGetCellFont(Ihandle* ih, int lin, int col)
{
  char* font = iupAttribGetId2(ih, "FONT", lin, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", 0, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", lin, 0);
  return (font && *font) ? font : nullptr;
}

static void winuiTableUpdateCellFont(Ihandle* ih, int lin, int col, TextBlock tb)
{
  char* font = lin > 0 ? winuiTableGetCellFont(ih, lin, col) : nullptr;
  if (font)
    iupwinuiUpdateTextBlockFontStr(tb, font, ih);
  else
    iupwinuiUpdateTextBlockFont(ih, tb);
}

static TextAlignment winuiTableGetColumnAlignment(Ihandle* ih, int col)
{
  char name[50];
  snprintf(name, sizeof(name), "ALIGNMENT%d", col);
  char* align_str = iupAttribGet(ih, name);
  if (align_str)
  {
    if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
      return TextAlignment::Right;
    if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
      return TextAlignment::Center;
  }
  return TextAlignment::Left;
}

/****************************************************************************
 * Row and Header Creation
 ****************************************************************************/

/****************************************************************************
 * Cell Click Detection
 ****************************************************************************/

static void winuiTableGetCellFromPoint(Ihandle* ih, DependencyObject source, int* out_lin, int* out_col)
{
  *out_lin = 0;
  *out_col = 0;

  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return;

  int col = -1;
  DependencyObject current = source;

  while (current)
  {
    auto border = current.try_as<Border>();
    if (border && col < 0)
    {
      auto parent = VisualTreeHelper::GetParent(border);
      if (parent && parent.try_as<Grid>())
        col = Grid::GetColumn(border);
    }

    auto lvi = current.try_as<ListViewItem>();
    if (lvi)
    {
      int row = listView.IndexFromContainer(lvi);
      if (row >= 0 && col >= 0)
      {
        *out_lin = row + 1;
        *out_col = col + 1;
      }
      return;
    }

    current = VisualTreeHelper::GetParent(current);
  }
}

static Grid winuiTableCreateRowGrid(Ihandle* ih, int num_col, bool show_grid)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  Grid grid;

  double scale = iupwinuiGetScale(ih);
  int row_height = iupdrvTableGetRowHeight(ih);
  grid.Height(row_height / scale);

  for (int i = 0; i < num_col; i++)
  {
    ColumnDefinition colDef;
    int width = (aux && aux->col_widths) ? aux->col_widths[i] : 100;
    colDef.Width(GridLength{width / scale, GridUnitType::Pixel});
    grid.ColumnDefinitions().Append(colDef);
  }

  for (int i = 0; i < num_col; i++)
  {
    Border border;
    border.Padding(ThicknessHelper::FromLengths(4, 2, 4, 2));
    Grid::SetColumn(border, i);

    if (show_grid)
      border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
    else
      border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 0));

    border.BorderBrush(winuiTableGridLineBrush());

    TextBlock tb;
    tb.TextTrimming(TextTrimming::CharacterEllipsis);
    winuiTableUpdateCellFont(ih, 0, i + 1, tb);

    if (ih->data->show_image)
    {
      Grid panel;
      ColumnDefinition imgCol;
      imgCol.Width(GridLength{0, GridUnitType::Auto});
      panel.ColumnDefinitions().Append(imgCol);
      panel.ColumnDefinitions().Append(ColumnDefinition{});

      Controls::Image img;
      img.Stretch(Stretch::Uniform);
      img.VerticalAlignment(VerticalAlignment::Center);
      img.Margin(ThicknessHelper::FromLengths(0, 0, 4, 0));
      img.Visibility(Visibility::Collapsed);
      panel.Children().Append(img);

      tb.VerticalAlignment(VerticalAlignment::Center);
      Grid::SetColumn(tb, 1);
      panel.Children().Append(tb);

      border.Child(panel);
    }
    else
    {
      border.Child(tb);
    }

    grid.Children().Append(border);
  }

  grid.PointerPressed([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a)
      return;

    a->click_ignored = false;
    auto click_cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "CLICK_CB"));
    auto source = args.OriginalSource().try_as<DependencyObject>();
    if (!click_cb || !source)
      return;

    int lin = 0, col = 0;
    winuiTableGetCellFromPoint(ih, source, &lin, &col);
    if (lin <= 0 || col <= 0)
      return;

    auto props = args.GetCurrentPoint(nullptr).Properties();
    int keys = iupwinuiGetModifierKeys();
    if (props.IsLeftButtonPressed()) keys |= MK_LBUTTON;
    if (props.IsMiddleButtonPressed()) keys |= MK_MBUTTON;
    if (props.IsRightButtonPressed()) keys |= MK_RBUTTON;

    int doubleclick = 0;
    if (props.IsLeftButtonPressed())
    {
      DWORD now = GetTickCount();
      doubleclick = a->last_click_time && now - a->last_click_time <= GetDoubleClickTime() &&
                    lin == a->last_click_lin && col == a->last_click_col;
      a->last_click_time = doubleclick ? 0 : now;
      a->last_click_lin = lin;
      a->last_click_col = col;
    }

    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupwinuiButtonKeySetStatus(keys, 0, status, doubleclick);

    int ret = click_cb(ih, lin, col, status);
    if (!iupObjectCheck(ih))
    {
      args.Handled(true);
      return;
    }
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
    {
      a->click_ignored = true;
      args.Handled(true);
    }
  });

  grid.PointerReleased([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (a && a->click_ignored)
      args.Handled(true);
  });

  return grid;
}

static void winuiTableUpdateHeaderCell(Ihandle* ih, Border headerBorder, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  int width = aux->col_widths[col];
  headerBorder.Width(width / iupwinuiGetScale(ih));

  auto tb = headerBorder.Child().try_as<TextBlock>();
  if (tb)
  {
    tb.Text(iupwinuiStringToHString(aux->col_titles && aux->col_titles[col] ? aux->col_titles[col] : ""));
    tb.TextAlignment(winuiTableGetColumnAlignment(ih, col + 1));
  }
}

static Border winuiTableCreateHeaderCell(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  Border border;

  double scale = iupwinuiGetScale(ih);
  int width = (aux && aux->col_widths) ? aux->col_widths[col] : 100;
  border.Width(width / scale);
  border.Height(iupdrvTableGetHeaderHeight(ih) / scale);
  border.Padding(ThicknessHelper::FromLengths(4, 4, 4, 4));
  border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
  border.BorderBrush(winuiTableGridLineBrush());
  border.Background(winuiTableHeaderBgBrush());

  TextBlock tb;
  tb.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
  tb.TextTrimming(TextTrimming::CharacterEllipsis);
  winuiTableUpdateCellFont(ih, 0, col + 1, tb);

  if (aux && aux->col_titles && aux->col_titles[col])
    tb.Text(iupwinuiStringToHString(aux->col_titles[col]));

  border.Child(tb);

  border.Tag(box_value(col));

  return border;
}

/****************************************************************************
 * Cell Image Support
 ****************************************************************************/

static void winuiTableSetCellImageFromName(Ihandle* ih, Grid rowGrid, int col, const char* image_name)
{
  Controls::Image img = winuiTableGetCellImage(rowGrid, col);
  if (!img)
    return;

  if (!image_name)
  {
    img.Source(nullptr);
    img.Visibility(Visibility::Collapsed);
    return;
  }

  void* imghandle = iupImageGetImage(image_name, ih, 0, nullptr);
  WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
  if (!bitmap)
  {
    img.Source(nullptr);
    img.Visibility(Visibility::Collapsed);
    return;
  }

  {
    int img_w = bitmap.PixelWidth();
    int img_h = bitmap.PixelHeight();
    int available_height = iupdrvTableGetRowHeight(ih) - static_cast<int>(ceil(5 * iupwinuiGetScale(ih)));
    if (ih->data->fit_image && img_h > available_height && available_height > 0)
      winuiImageSetPixelSize(ih, img, (img_w * available_height) / img_h, available_height);
    else
    {
      double scale = iupwinuiGetScale(ih);
      double needed = (img_h + ceil(5 * scale)) / scale;
      winuiImageSetPixelSize(ih, img, img_w, img_h);
      if (rowGrid.Height() < needed)
        rowGrid.Height(needed);
    }
  }

  img.Source(bitmap);
  img.Visibility(Visibility::Visible);
}

static void winuiTablePopulateCellImages(Ihandle* ih, int lin, Grid rowGrid)
{
  if (!ih->data->show_image)
    return;

  rowGrid.Height(iupdrvTableGetRowHeight(ih) / iupwinuiGetScale(ih));

  for (int col = 1; col <= ih->data->num_col; col++)
  {
    char* image_name = iupTableGetCellImageCb(ih, lin, col);
    if (!image_name)
      image_name = iupAttribGetId2(ih, "_IUPWINUI_CELLIMAGE", lin, col);

    winuiTableSetCellImageFromName(ih, rowGrid, col - 1, image_name);
  }
}

/****************************************************************************
 * Virtual Mode Support
 ****************************************************************************/

static void winuiTablePopulateVirtualRow(Ihandle* ih, int lin, Grid rowGrid)
{
  if (!rowGrid)
    return;

  if (!IupGetCallback(ih, "VALUE_CB"))
    return;

  for (int col = 1; col <= ih->data->num_col; col++)
  {
    TextBlock tb = winuiTableGetCellTextBlock(rowGrid, col - 1);
    if (tb)
    {
      char* value = iupTableGetCellValueCb(ih, lin, col);
      tb.Text(iupwinuiStringToHString(value ? value : ""));
    }
  }

  winuiTablePopulateCellImages(ih, lin, rowGrid);
}

static void winuiTableApplyColumnWidthsToRowGrid(Ihandle* ih, Grid rowGrid, IupWinUITableAux* aux, int num_col)
{
  double scale = iupwinuiGetScale(ih);
  for (int c = 0; c < num_col && static_cast<uint32_t>(c) < rowGrid.ColumnDefinitions().Size(); c++)
    rowGrid.ColumnDefinitions().GetAt(c).Width(GridLength{aux->col_widths[c] / scale, GridUnitType::Pixel});
}

static void winuiTablePopulateVirtualContainer(Ihandle* ih, int lin, Primitives::SelectorItem lvi)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  auto presenter = lvi.ContentTemplateRoot().try_as<ContentPresenter>();
  if (!presenter)
    return;

  int num_col = ih->data->num_col;

  Grid rowGrid = presenter.Content().try_as<Grid>();
  if (!rowGrid || static_cast<int>(rowGrid.ColumnDefinitions().Size()) != num_col)
  {
    rowGrid = winuiTableCreateRowGrid(ih, num_col, aux->show_grid);
    presenter.Content(rowGrid);
  }

  winuiTableApplyColumnWidthsToRowGrid(ih, rowGrid, aux, num_col);

  winuiTablePopulateVirtualRow(ih, lin, rowGrid);
  rowGrid.Tag(box_value(aux->data_gen));

  for (int j = 0; j < num_col; j++)
  {
    Border border = winuiTableGetCellBorder(rowGrid, j);
    TextBlock tb = winuiTableGetCellTextBlock(rowGrid, j);

    if (border && tb)
      winuiTableApplyCellStyle(ih, lin, j + 1, border, tb);

    if (tb)
      tb.TextAlignment(winuiTableGetColumnAlignment(ih, j + 1));

    if (border)
    {
      bool is_focused = (lin == aux->current_row && j + 1 == aux->current_col && iupAttribGetBoolean(ih, "FOCUSFEEDBACK"));
      if (is_focused)
      {
        border.BorderThickness(ThicknessHelper::FromLengths(1, 1, 1, 1));
        border.BorderBrush(winuiTableFocusBrush());
        if (aux->show_grid)
          border.Padding(ThicknessHelper::FromLengths(3, 1, 4, 2));
        else
          border.Padding(ThicknessHelper::FromLengths(3, 1, 3, 1));
      }
      else
      {
        if (aux->show_grid)
          border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
        else
          border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 0));
        border.Padding(ThicknessHelper::FromLengths(4, 2, 4, 2));
        border.BorderBrush(winuiTableGridLineBrush());
      }
    }
  }
}

static void winuiTableRefreshVirtualRows(Ihandle* ih, ListView listView)
{
  ItemsStackPanel panel = listView.ItemsPanelRoot().try_as<ItemsStackPanel>();
  if (!panel || panel.FirstCacheIndex() < 0)
    return;

  int last = panel.LastCacheIndex();
  for (int i = panel.FirstCacheIndex(); i <= last && i < ih->data->num_lin; i++)
  {
    auto container = listView.ContainerFromIndex(i).try_as<Primitives::SelectorItem>();
    if (!container)
      continue;
    winuiTablePopulateVirtualContainer(ih, i + 1, container);
    winuiTableSetRowAutomationName(ih, i + 1, container);
  }
}

static void winuiTableRefreshStaleVisibleRows(Ihandle* ih, ListView listView)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ItemsStackPanel panel = listView.ItemsPanelRoot().try_as<ItemsStackPanel>();
  if (!aux || !panel || panel.FirstVisibleIndex() < 0)
    return;

  int last = panel.LastVisibleIndex();
  for (int i = panel.FirstVisibleIndex(); i <= last && i < ih->data->num_lin; i++)
  {
    auto container = listView.ContainerFromIndex(i).try_as<Primitives::SelectorItem>();
    if (!container)
      continue;
    auto presenter = container.ContentTemplateRoot().try_as<ContentPresenter>();
    Grid rowGrid = presenter ? presenter.Content().try_as<Grid>() : nullptr;
    if (rowGrid && rowGrid.Tag() && unbox_value<int>(rowGrid.Tag()) == aux->data_gen)
      continue;
    winuiTablePopulateVirtualContainer(ih, i + 1, container);
    winuiTableSetRowAutomationName(ih, i + 1, container);
  }
}

/****************************************************************************
 * Column Width Adjustment
 ****************************************************************************/

static int winuiTableCalculateColumnWidth(Ihandle* ih, int col_index)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  int max_width = 0;
  int max_rows_to_check = (ih->data->num_lin > 100) ? 100 : ih->data->num_lin;
  int iup_col = col_index + 1;
  int charheight = 0;
  int image_extra = 0;

  if (ih->data->show_image)
  {
    iupdrvFontGetCharSize(ih, nullptr, &charheight);
    image_extra = charheight + 4;
  }

  if (aux->col_titles && aux->col_titles[col_index])
  {
    int title_width = iupdrvFontGetStringWidth(ih, aux->col_titles[col_index]);
    if (ih->data->sortable)
      title_width += iupdrvFontGetStringWidth(ih, " \xe2\x96\xb2");  /* arrow */
    title_width += 20;
    if (title_width > max_width)
      max_width = title_width;
  }

  for (int lin = 1; lin <= max_rows_to_check; lin++)
  {
    int cell_width = 0;
    char* value = iupdrvTableGetCellValue(ih, lin, iup_col);
    if (value && *value)
    {
      char* font = winuiTableGetCellFont(ih, lin, iup_col);
      if (font)
        iupdrvFontGetTextSize(font, value, static_cast<int>(strlen(value)), &cell_width, nullptr);
      else
        cell_width = iupdrvFontGetStringWidth(ih, value);
    }
    cell_width += 16;

    if (ih->data->show_image)
    {
      char* image_name = iupAttribGetId2(ih, "_IUPWINUI_CELLIMAGE", lin, iup_col);
      if (!image_name)
        image_name = iupTableGetCellImageCb(ih, lin, iup_col);
      if (image_name)
      {
        void* imghandle = ih->data->fit_image ? nullptr : iupImageGetImage(image_name, ih, 0, nullptr);
        int bmp_w, bmp_h, bpp;
        if (imghandle && iupdrvImageGetInfo(imghandle, &bmp_w, &bmp_h, &bpp))
          cell_width += bmp_w + static_cast<int>(ceil(4 * iupwinuiGetScale(ih)));
        else
          cell_width += image_extra;
      }
    }

    if (cell_width > max_width)
      max_width = cell_width;
  }

  if (max_width < 50)
    max_width = 50;

  return max_width;
}

static void winuiTableAdjustColumnWidths(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  int num_col = ih->data->num_col;
  if (num_col <= 0)
    return;

  auto available_width = static_cast<double>(ih->currentwidth);
  if (available_width <= 0)
    return;

  int used_width = 0;
  for (int i = 0; i < num_col - 1; i++)
  {
    if (!aux->col_width_set[i])
      aux->col_widths[i] = winuiTableCalculateColumnWidth(ih, i);
    used_width += aux->col_widths[i];
  }

  int last_col = num_col - 1;
  if (!aux->col_width_set[last_col])
  {
    int content_width = winuiTableCalculateColumnWidth(ih, last_col);
    if (ih->data->stretch_last)
    {
      int remaining = static_cast<int>(available_width) - used_width;
      if (remaining > content_width)
        aux->col_widths[last_col] = remaining;
      else
        aux->col_widths[last_col] = content_width;
    }
    else
    {
      aux->col_widths[last_col] = content_width;
    }
  }

  StackPanel header = winuiTableGetHeader(ih);
  if (header)
  {
    for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < num_col; i++)
    {
      auto border = header.Children().GetAt(i).try_as<Border>();
      if (border)
        border.Width(aux->col_widths[i] / iupwinuiGetScale(ih));
    }
  }

  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return;

  if (aux->isVirtual)
  {
    for (int r = 0; r < ih->data->num_lin; r++)
    {
      auto container = listView.ContainerFromIndex(r);
      if (!container)
        continue;
      auto lvi = container.try_as<ListViewItem>();
      if (!lvi)
        continue;
      auto presenter = lvi.ContentTemplateRoot().try_as<ContentPresenter>();
      if (!presenter)
        continue;
      Grid rowGrid = presenter.Content().try_as<Grid>();
      if (rowGrid)
        winuiTableApplyColumnWidthsToRowGrid(ih, rowGrid, aux, num_col);
    }
  }
  else
  {
    for (uint32_t r = 0; r < listView.Items().Size(); r++)
    {
      auto rowGrid = listView.Items().GetAt(r).try_as<Grid>();
      if (rowGrid)
        winuiTableApplyColumnWidthsToRowGrid(ih, rowGrid, aux, num_col);
    }
  }
}

/****************************************************************************
 * Sorting
 ****************************************************************************/

static void winuiTableUpdateSortArrow(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  StackPanel header = winuiTableGetHeader(ih);
  if (!aux || !header)
    return;

  for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < ih->data->num_col; i++)
  {
    auto border = header.Children().GetAt(i).try_as<Border>();
    if (!border)
      continue;
    auto tb = border.Child().try_as<TextBlock>();
    if (!tb)
      continue;

    const char* title = (aux->col_titles && aux->col_titles[i]) ? aux->col_titles[i] : "";

    if (static_cast<int>(i) == col - 1)
    {
      hstring arrow = (aux->sort_ascending == 1) ? L" \u25B2" : L" \u25BC";
      tb.Text(iupwinuiStringToHString(title) + arrow);
    }
    else
    {
      tb.Text(iupwinuiStringToHString(title));
    }
  }
}

/****************************************************************************
 * Focus Visual
 ****************************************************************************/

static void winuiTableClearFocusVisual(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || aux->current_row <= 0 || aux->current_col <= 0)
    return;

  Grid rowGrid = winuiTableGetRowGrid(ih, aux->current_row);
  if (!rowGrid)
    return;

  Border border = winuiTableGetCellBorder(rowGrid, aux->current_col - 1);
  if (border)
  {
    if (aux->show_grid)
      border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
    else
      border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 0));
    border.Padding(ThicknessHelper::FromLengths(4, 2, 4, 2));
    border.BorderBrush(winuiTableGridLineBrush());
  }
}

static void winuiTableSetFocusVisual(Ihandle* ih, int lin, int col)
{
  if (lin <= 0 || col <= 0)
    return;

  if (!iupAttribGetBoolean(ih, "FOCUSFEEDBACK"))
    return;

  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (!rowGrid)
    return;

  Border border = winuiTableGetCellBorder(rowGrid, col - 1);
  if (border)
  {
    IupWinUITableAux* aux = winuiTableGetAux(ih);
    border.BorderThickness(ThicknessHelper::FromLengths(1, 1, 1, 1));
    border.BorderBrush(winuiTableFocusBrush());
    if (aux && aux->show_grid)
      border.Padding(ThicknessHelper::FromLengths(3, 1, 4, 2));
    else
      border.Padding(ThicknessHelper::FromLengths(3, 1, 3, 1));
  }
}

static void winuiTableSortRows(Ihandle* ih, int col, int ascending, int* order)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  int num_rows = ih->data->num_lin;
  int num_cols = ih->data->num_col;

  for (int i = 0; i < num_rows; i++)
    order[i] = i + 1;

  if (!aux->cell_values || num_rows < 2 || col < 1 || col > num_cols)
    return;

  for (int i = 0; i < num_rows - 1; i++)
  {
    for (int j = 0; j < num_rows - i - 1; j++)
    {
      const char* val1 = aux->cell_values[j][col - 1];
      const char* val2 = aux->cell_values[j + 1][col - 1];

      if (!val1) val1 = "";
      if (!val2) val2 = "";

      int cmp = iupStrCompare(val1, val2, 0, 1);
      int should_swap = ascending ? (cmp > 0) : (cmp < 0);

      if (should_swap)
      {
        char** temp_row = aux->cell_values[j];
        int temp_order = order[j];
        aux->cell_values[j] = aux->cell_values[j + 1];
        aux->cell_values[j + 1] = temp_row;
        order[j] = order[j + 1];
        order[j + 1] = temp_order;
      }
    }
  }
}

static void winuiTableRebuildListViewItems(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  if (aux->isVirtual)
  {
    winuiTableSetVirtualItems(aux, listView, ih->data->num_lin);
    winuiTableRefreshVirtualRows(ih, listView);
    return;
  }

  aux->suppress_reorder = true;
  listView.Items().Clear();

  for (int i = 0; i < ih->data->num_lin; i++)
  {
    Grid rowGrid = winuiTableCreateRowGrid(ih, ih->data->num_col, aux->show_grid);

    for (int j = 0; j < ih->data->num_col; j++)
    {
      Border border = winuiTableGetCellBorder(rowGrid, j);
      TextBlock tb = winuiTableGetCellTextBlock(rowGrid, j);
      if (tb)
      {
        const char* value = nullptr;
        if (aux->cell_values && aux->cell_values[i])
          value = aux->cell_values[i][j];
        if (value)
          tb.Text(iupwinuiStringToHString(value));
        tb.TextAlignment(winuiTableGetColumnAlignment(ih, j + 1));
      }
      if (border && tb)
        winuiTableApplyCellStyle(ih, i + 1, j + 1, border, tb);
    }

    winuiTablePopulateCellImages(ih, i + 1, rowGrid);

    listView.Items().Append(rowGrid);
  }

  aux->suppress_reorder = false;
}

static void winuiTableSort(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || col < 1 || col > ih->data->num_col)
    return;

  int ascending = (aux->sort_column == col && aux->sort_ascending == 1) ? -1 : 1;

  IFni sort_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SORT_CB"));
  if (sort_cb && sort_cb(ih, col) == IUP_IGNORE)
    return;

  aux->sort_column = col;
  aux->sort_ascending = ascending;

  winuiTableUpdateSortArrow(ih, col);

  if (iupAttribGetBoolean(ih, "VIRTUALMODE"))
    return;

  int num_rows = ih->data->num_lin;
  if (num_rows < 2)
    return;

  std::vector<int> order(num_rows);
  std::vector<int> new_pos(num_rows + 1);
  int sel_count = 0;
  int* selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  winuiTableSortRows(ih, col, (aux->sort_ascending == 1), order.data());
  for (int i = 0; i < num_rows; i++)
    new_pos[order[i]] = i + 1;

  for (int c = 1; c <= ih->data->num_col; c++)
  {
    std::vector<std::string> images(num_rows);
    std::vector<bool> has(num_rows);
    for (int i = 0; i < num_rows; i++)
    {
      const char* v = iupAttribGetId2(ih, "_IUPWINUI_CELLIMAGE", i + 1, c);
      has[i] = v != nullptr;
      if (v) images[i] = v;
    }
    for (int i = 0; i < num_rows; i++)
      iupAttribSetStrId2(ih, "_IUPWINUI_CELLIMAGE", i + 1, c, has[order[i] - 1] ? images[order[i] - 1].c_str() : nullptr);
  }

  iupTableSortLinAttribs(ih, order.data());
  if (aux->current_row > 0 && aux->current_row <= num_rows)
    aux->current_row = new_pos[aux->current_row];

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  aux->suppress_callbacks = true;
  winuiTableRebuildListViewItems(ih);
  for (int i = 0; i < sel_count; i++)
  {
    iupdrvTableSelectLin(ih, new_pos[selected[i]], 1);
    winuiTableUpdateRowColors(ih, new_pos[selected[i]]);
  }
  aux->suppress_callbacks = false;
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", nullptr);
  if (selected)
    free(selected);

  if (aux->current_row > 0 && aux->current_col > 0)
    winuiTableSetFocusVisual(ih, aux->current_row, aux->current_col);
}


/****************************************************************************
 * Column Reorder
 ****************************************************************************/

static void winuiTableShiftAttribLinCol(Ihandle* ih, const char* fmt, int lin, int source, int target)
{
  char src_name[50], dst_name[50];
  snprintf(src_name, sizeof(src_name), fmt, lin, source);
  char* saved = iupAttribGet(ih, src_name);
  saved = saved ? iupStrDup(saved) : nullptr;

  if (source < target)
  {
    for (int i = source; i < target; i++)
    {
      char from[50], to[50];
      snprintf(from, sizeof(from), fmt, lin, i + 1);
      snprintf(to, sizeof(to), fmt, lin, i);
      char* val = iupAttribGet(ih, from);
      if (val)
        iupAttribSetStr(ih, to, val);
      else
        iupAttribSet(ih, to, nullptr);
    }
  }
  else
  {
    for (int i = source; i > target; i--)
    {
      char from[50], to[50];
      snprintf(from, sizeof(from), fmt, lin, i - 1);
      snprintf(to, sizeof(to), fmt, lin, i);
      char* val = iupAttribGet(ih, from);
      if (val)
        iupAttribSetStr(ih, to, val);
      else
        iupAttribSet(ih, to, nullptr);
    }
  }

  snprintf(dst_name, sizeof(dst_name), fmt, lin, target);
  if (saved)
  {
    iupAttribSetStr(ih, dst_name, saved);
    free(saved);
  }
  else
    iupAttribSet(ih, dst_name, nullptr);
}

static void winuiTableMoveRow(Ihandle* ih, int source, int target)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || source == target || !aux->cell_values)
    return;

  int src_idx = source - 1;
  int tgt_idx = target - 1;

  char** saved_row = aux->cell_values[src_idx];
  if (source < target)
    memmove(&aux->cell_values[src_idx], &aux->cell_values[src_idx + 1], (tgt_idx - src_idx) * sizeof(char**));
  else
    memmove(&aux->cell_values[tgt_idx + 1], &aux->cell_values[tgt_idx], (src_idx - tgt_idx) * sizeof(char**));
  aux->cell_values[tgt_idx] = saved_row;

  iupTableMoveLinAttribs(ih, source, target);

  if (aux->current_row == source)
    aux->current_row = target;
  else if (source < target && aux->current_row > source && aux->current_row <= target)
    aux->current_row--;
  else if (source > target && aux->current_row >= target && aux->current_row < source)
    aux->current_row++;
}

static void winuiTableOnItemsChanged(Ihandle* ih,
    Windows::Foundation::Collections::IObservableVector<IInspectable> const& sender,
    Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || aux->suppress_reorder)
    return;

  if (args.CollectionChange() == Windows::Foundation::Collections::CollectionChange::ItemRemoved)
  {
    aux->reorder_from = static_cast<int>(args.Index());
    return;
  }

  if (args.CollectionChange() == Windows::Foundation::Collections::CollectionChange::ItemInserted)
  {
    int from = aux->reorder_from;
    int to = static_cast<int>(args.Index());
    aux->reorder_from = -1;

    if (from < 0 || from == to)
      return;

    int drop0 = (to > from) ? to + 1 : to;  /* insert-before index in original order */
    int is_ctrl = 0;
    if (iupTableCallDragDropCb(ih, from, drop0, &is_ctrl) == IUP_CONTINUE)
    {
      winuiTableMoveRow(ih, from + 1, to + 1);

      ListView listView = winuiTableGetListView(ih);
      int first = from < to ? from : to;
      int last = from < to ? to : from;
      for (int i = first; listView && i <= last; i++)
        winuiTableSetRowAutomationName(ih, i + 1, listView.ContainerFromIndex(i));
    }
    else
    {
      aux->suppress_reorder = true;
      IInspectable item = sender.GetAt(to);
      sender.RemoveAt(to);
      sender.InsertAt(from, item);
      aux->suppress_reorder = false;
    }
  }
}

static void winuiTableMoveColumn(Ihandle* ih, int source, int target, int attribs)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || source == target)
    return;

  int src_idx = source - 1;
  int tgt_idx = target - 1;
  int num_lin = ih->data->num_lin;

  int saved_width = aux->col_widths[src_idx];
  bool saved_width_set = aux->col_width_set[src_idx];
  char* saved_title = aux->col_titles[src_idx];

  if (source < target)
  {
    memmove(&aux->col_widths[src_idx], &aux->col_widths[src_idx + 1], (tgt_idx - src_idx) * sizeof(int));
    memmove(&aux->col_width_set[src_idx], &aux->col_width_set[src_idx + 1], (tgt_idx - src_idx) * sizeof(bool));
    memmove(&aux->col_titles[src_idx], &aux->col_titles[src_idx + 1], (tgt_idx - src_idx) * sizeof(char*));
  }
  else
  {
    memmove(&aux->col_widths[tgt_idx + 1], &aux->col_widths[tgt_idx], (src_idx - tgt_idx) * sizeof(int));
    memmove(&aux->col_width_set[tgt_idx + 1], &aux->col_width_set[tgt_idx], (src_idx - tgt_idx) * sizeof(bool));
    memmove(&aux->col_titles[tgt_idx + 1], &aux->col_titles[tgt_idx], (src_idx - tgt_idx) * sizeof(char*));
  }
  aux->col_widths[tgt_idx] = saved_width;
  aux->col_width_set[tgt_idx] = saved_width_set;
  aux->col_titles[tgt_idx] = saved_title;

  if (aux->cell_values)
  {
    for (int lin = 0; lin < num_lin; lin++)
    {
      if (!aux->cell_values[lin])
        continue;
      char* saved_cell = aux->cell_values[lin][src_idx];
      if (source < target)
        memmove(&aux->cell_values[lin][src_idx], &aux->cell_values[lin][src_idx + 1], (tgt_idx - src_idx) * sizeof(char*));
      else
        memmove(&aux->cell_values[lin][tgt_idx + 1], &aux->cell_values[lin][tgt_idx], (src_idx - tgt_idx) * sizeof(char*));
      aux->cell_values[lin][tgt_idx] = saved_cell;
    }
  }

  for (int lin = 1; lin <= num_lin; lin++)
    winuiTableShiftAttribLinCol(ih, "_IUPWINUI_CELLIMAGE%d:%d", lin, source, target);

  if (attribs)
    iupTableMoveColAttribs(ih, source, target);

  if (aux->sort_column > 0)
    aux->sort_column = iupTableMoveColPos(aux->sort_column, source, target);
  if (aux->current_col > 0)
    aux->current_col = iupTableMoveColPos(aux->current_col, source, target);
}

static void winuiTableSetHeaderRowHeight(Ihandle* ih)
{
  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (containerGrid && containerGrid.RowDefinitions().Size() > 0)
  {
    double height = iupdrvTableGetHeaderHeight(ih) / iupwinuiGetScale(ih);
    containerGrid.RowDefinitions().GetAt(0).Height(GridLength{height, GridUnitType::Pixel});
  }
}

void winuiTableUpdateDpi(Ihandle* ih)
{
  StackPanel header = winuiTableGetHeader(ih);
  if (header)
  {
    double height = iupdrvTableGetHeaderHeight(ih) / iupwinuiGetScale(ih);
    for (uint32_t i = 0; i < header.Children().Size(); i++)
    {
      auto border = header.Children().GetAt(i).try_as<Border>();
      if (border)
        border.Height(height);
    }
  }
  winuiTableSetHeaderRowHeight(ih);

  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (aux && aux->isVirtual && listView)
    winuiTableResetVirtualItems(aux, listView, ih->data->num_lin);

  winuiTableRebuildListViewItems(ih);
}

static void winuiTableRefreshAfterReorder(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  StackPanel header = winuiTableGetHeader(ih);
  if (header)
  {
    for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < ih->data->num_col; i++)
    {
      auto border = header.Children().GetAt(i).try_as<Border>();
      if (border)
      {
        winuiTableUpdateHeaderCell(ih, border, static_cast<int>(i));
        border.Tag(box_value(static_cast<int>(i)));
      }
    }
  }

  if (aux->sort_column > 0)
    winuiTableUpdateSortArrow(ih, aux->sort_column);

  int count = 0;
  int* selected = iupdrvTableGetSelectedLins(ih, &count);

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
  aux->suppress_callbacks = true;
  winuiTableRebuildListViewItems(ih);
  for (int i = 0; i < count; i++)
    iupdrvTableSelectLin(ih, selected[i], 1);
  aux->suppress_callbacks = false;
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", nullptr);
  if (selected)
    free(selected);

  winuiTableAdjustColumnWidths(ih);

  if (aux->current_row > 0 && aux->current_col > 0)
    winuiTableSetFocusVisual(ih, aux->current_row, aux->current_col);
}

static Border winuiTableGetDragIndicator(Ihandle* ih)
{
  char* ptr = iupAttribGet(ih, "_IUPWINUI_TABLE_DRAG_INDICATOR");
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ptr);
    return obj.try_as<Border>();
  }
  return nullptr;
}

static Border winuiTableGetOrCreateDragIndicator(Ihandle* ih)
{
  Border indicator = winuiTableGetDragIndicator(ih);
  if (indicator)
    return indicator;

  indicator = Border();
  indicator.Width(2);
  indicator.Background(SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 0, 120, 215)));
  indicator.HorizontalAlignment(HorizontalAlignment::Left);
  indicator.VerticalAlignment(VerticalAlignment::Stretch);
  indicator.Visibility(Visibility::Collapsed);

  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (containerGrid)
  {
    Grid::SetRow(indicator, 0);
    containerGrid.Children().Append(indicator);
  }

  void* indicatorPtr = nullptr;
  winrt::copy_to_abi(indicator, indicatorPtr);
  iupAttribSet(ih, "_IUPWINUI_TABLE_DRAG_INDICATOR", static_cast<char*>(indicatorPtr));

  return indicator;
}

static void winuiTableHideDragIndicator(Ihandle* ih)
{
  Border indicator = winuiTableGetDragIndicator(ih);
  if (indicator)
    indicator.Visibility(Visibility::Collapsed);
}

static int winuiTableFindColumnAtPoint(Ihandle* ih, double pointer_x)
{
  StackPanel header = winuiTableGetHeader(ih);
  if (!header)
    return -1;

  int num_col = ih->data->num_col;

  for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < num_col; i++)
  {
    auto border = header.Children().GetAt(i).try_as<Border>();
    if (!border)
      continue;

    auto transform = border.TransformToVisual(header);
    auto pt = transform.TransformPoint(Point{0, 0});
    double col_left = pt.X;
    double col_width = border.ActualWidth();

    if (pointer_x >= col_left && pointer_x < col_left + col_width)
      return static_cast<int>(i) + 1;
  }

  return num_col;
}

static int winuiTableFindTargetColumn(Ihandle* ih, double pointer_x)
{
  StackPanel header = winuiTableGetHeader(ih);
  if (!header)
    return -1;

  int num_col = ih->data->num_col;

  for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < num_col; i++)
  {
    auto border = header.Children().GetAt(i).try_as<Border>();
    if (!border)
      continue;

    auto transform = border.TransformToVisual(header);
    auto pt = transform.TransformPoint(Point{0, 0});
    double col_left = pt.X;
    double col_width = border.ActualWidth();
    double mid_x = col_left + col_width / 2.0;

    if (pointer_x < mid_x)
      return static_cast<int>(i) + 1;
  }

  return num_col;
}

static void winuiTableUpdateDragIndicator(Ihandle* ih, int target)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  int source = aux->drag_source_col;

  if (target == source || target < 1 || target > ih->data->num_col)
  {
    winuiTableHideDragIndicator(ih);
    return;
  }

  StackPanel header = winuiTableGetHeader(ih);
  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (!header || !containerGrid)
    return;

  auto targetBorder = header.Children().GetAt(target - 1).try_as<Border>();
  if (!targetBorder)
    return;

  auto transform = targetBorder.TransformToVisual(containerGrid);
  auto pt = transform.TransformPoint(Point{0, 0});

  double indicator_x;
  if (source < target)
    indicator_x = pt.X + targetBorder.ActualWidth() - 1;
  else
    indicator_x = pt.X;

  Border indicator = winuiTableGetOrCreateDragIndicator(ih);
  indicator.Margin(ThicknessHelper::FromLengths(indicator_x, 0, 0, 0));
  indicator.Visibility(Visibility::Visible);
}

static int winuiTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;

  return 0;
}

/****************************************************************************
 * Column Resize
 ****************************************************************************/

static int winuiTableFindDividerColumn(Ihandle* ih, double pointer_x)
{
  StackPanel header = winuiTableGetHeader(ih);
  if (!header)
    return 0;

  int num_col = ih->data->num_col;

  for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < num_col; i++)
  {
    auto border = header.Children().GetAt(i).try_as<Border>();
    if (!border)
      continue;

    auto transform = border.TransformToVisual(header);
    auto pt = transform.TransformPoint(Point{0, 0});
    double col_right = pt.X + border.ActualWidth();

    if (pointer_x >= col_right - 4 && pointer_x <= col_right + 4)
      return static_cast<int>(i) + 1;
  }

  return 0;
}

static Border winuiTableGetResizeIndicator(Ihandle* ih)
{
  char* ptr = iupAttribGet(ih, "_IUPWINUI_TABLE_RESIZE_INDICATOR");
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ptr);
    return obj.try_as<Border>();
  }
  return nullptr;
}

static Border winuiTableGetOrCreateResizeIndicator(Ihandle* ih)
{
  Border indicator = winuiTableGetResizeIndicator(ih);
  if (indicator)
    return indicator;

  indicator = Border();
  indicator.Width(2);
  indicator.Background(SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, 0, 120, 215)));
  indicator.HorizontalAlignment(HorizontalAlignment::Left);
  indicator.VerticalAlignment(VerticalAlignment::Stretch);
  indicator.Visibility(Visibility::Collapsed);

  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (containerGrid)
  {
    Grid::SetRow(indicator, 0);
    Grid::SetRowSpan(indicator, 2);
    containerGrid.Children().Append(indicator);
  }

  void* indicatorPtr = nullptr;
  winrt::copy_to_abi(indicator, indicatorPtr);
  iupAttribSet(ih, "_IUPWINUI_TABLE_RESIZE_INDICATOR", static_cast<char*>(indicatorPtr));

  return indicator;
}

static void winuiTableHideResizeIndicator(Ihandle* ih)
{
  Border indicator = winuiTableGetResizeIndicator(ih);
  if (indicator)
    indicator.Visibility(Visibility::Collapsed);
}

static void winuiTableUpdateResizeIndicator(Ihandle* ih, double indicator_x)
{
  Border indicator = winuiTableGetOrCreateResizeIndicator(ih);
  indicator.Margin(ThicknessHelper::FromLengths(indicator_x, 0, 0, 0));
  indicator.Visibility(Visibility::Visible);
}

static void winuiTableSetHeaderCursor(Ihandle* ih, bool resize_cursor)
{
  using namespace Microsoft::UI::Input;

  StackPanel header = winuiTableGetHeader(ih);
  if (!header)
    return;

  auto protectedUI = header.try_as<Microsoft::UI::Xaml::IUIElementProtected>();
  if (!protectedUI)
    return;

  InputSystemCursorShape shape = resize_cursor ? InputSystemCursorShape::SizeWestEast : InputSystemCursorShape::Arrow;
  protectedUI.ProtectedCursor(InputSystemCursor::Create(shape));
}

static int winuiTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;

  return 0;
}

/****************************************************************************
 * Cell Editing
 ****************************************************************************/

static void winuiTableEndEdit(Ihandle* ih, bool save)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || !aux->editing)
    return;

  int lin = aux->edit_row;
  int col = aux->edit_col;

  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (!rowGrid)
  {
    aux->editing = false;
    aux->edit_row = 0;
    aux->edit_col = 0;
    return;
  }

  Border cellBorder = winuiTableGetCellBorder(rowGrid, col - 1);
  if (!cellBorder)
  {
    aux->editing = false;
    aux->edit_row = 0;
    aux->edit_col = 0;
    return;
  }

  auto editBox = cellBorder.Child().try_as<TextBox>();
  char* new_value = nullptr;
  if (editBox)
    new_value = iupwinuiHStringToString(editBox.Text());

  aux->editing = false;
  aux->edit_row = 0;
  aux->edit_col = 0;

  auto editend_cb = reinterpret_cast<IFniisi>(IupGetCallback(ih, "EDITEND_CB"));
  if (editend_cb)
  {
    int ret = editend_cb(ih, lin, col, new_value ? new_value : const_cast<char*>(""), save ? 1 : 0);
    if (ret == IUP_IGNORE)
      save = false;
  }

  TextBlock tb;
  tb.TextTrimming(TextTrimming::CharacterEllipsis);
  winuiTableApplyCellStyle(ih, lin, col, cellBorder, tb);

  if (save)
  {
    char* old_value = iupdrvTableGetCellValue(ih, lin, col);
    char* old_copy = old_value ? iupStrDup(old_value) : nullptr;

    iupdrvTableSetCellValue(ih, lin, col, new_value ? new_value : "");

    int text_changed = 0;
    if (!old_copy && new_value && new_value[0])
      text_changed = 1;
    else if (old_copy && !new_value)
      text_changed = 1;
    else if (old_copy && new_value && strcmp(old_copy, new_value) != 0)
      text_changed = 1;

    if (text_changed)
    {
      auto value_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "VALUECHANGED_CB"));
      if (value_cb)
        value_cb(ih, lin, col);
    }

    tb.Text(iupwinuiStringToHString(new_value ? new_value : ""));

    if (old_copy) free(old_copy);
  }
  else
  {
    const char* original = iupdrvTableGetCellValue(ih, lin, col);
    tb.Text(iupwinuiStringToHString(original ? original : ""));
  }

  cellBorder.Child(tb);

  winuiTableSetFocusVisual(ih, lin, col);

  ListView listView = winuiTableGetListView(ih);
  if (listView)
    listView.Focus(FocusState::Programmatic);
}

static bool winuiTableIsCellEditable(Ihandle* ih, int lin, int col)
{
  if (lin < 1 || col < 1)
    return false;

  char name[50];
  snprintf(name, sizeof(name), "EDITABLE%d", col);
  char* editable = iupAttribGet(ih, name);
  if (!editable)
    editable = iupAttribGet(ih, "EDITABLE");

  return iupStrBoolean(editable) ? true : false;
}

static void winuiTableStartEdit(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  if (!winuiTableIsCellEditable(ih, lin, col))
    return;

  auto editbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "EDITBEGIN_CB"));
  if (editbegin_cb)
  {
    int ret = editbegin_cb(ih, lin, col);
    if (ret == IUP_IGNORE)
      return;
  }

  if (aux->editing)
    winuiTableEndEdit(ih, true);

  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (!rowGrid)
    return;

  Border cellBorder = winuiTableGetCellBorder(rowGrid, col - 1);
  if (!cellBorder)
    return;

  const char* value = iupdrvTableGetCellValue(ih, lin, col);

  TextBox editBox;
  editBox.Text(iupwinuiStringToHString(value ? value : ""));
  iupwinuiUpdateControlFont(ih, editBox);
  editBox.Padding(ThicknessHelper::FromLengths(2, 0, 2, 0));
  editBox.MinHeight(0);
  editBox.MinWidth(0);
  editBox.SelectAll();

  editBox.BeforeTextChanging([ih, lin, col](TextBox const&, TextBoxBeforeTextChangingEventArgs const& args) {
    auto cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "EDITCHANGED_CB"));
    if (!cb)
      return;
    char* text = iupwinuiHStringToString(args.NewText());
    if (cb(ih, lin, col, text ? text : const_cast<char*>("")) == IUP_IGNORE)
      args.Cancel(true);
  });

  editBox.KeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a) return;

    if (args.Key() == Windows::System::VirtualKey::Enter)
    {
      winuiTableEndEdit(ih, true);
      args.Handled(true);
    }
    else if (args.Key() == Windows::System::VirtualKey::Escape)
    {
      winuiTableEndEdit(ih, false);
      args.Handled(true);
    }
  });

  editBox.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (a && a->editing)
      winuiTableEndEdit(ih, true);
  });

  cellBorder.Child(editBox);
  editBox.Focus(FocusState::Programmatic);

  aux->editing = true;
  aux->edit_row = lin;
  aux->edit_col = col;
}

/****************************************************************************
 * Cell Operations
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode))
  {
    if (aux->cell_values)
      winuiTableSetCell(&aux->cell_values[lin - 1][col - 1], value);
  }

  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (rowGrid)
  {
    Border border = winuiTableGetCellBorder(rowGrid, col - 1);
    TextBlock tb = winuiTableGetCellTextBlock(rowGrid, col - 1);
    if (tb)
      tb.Text(iupwinuiStringToHString(value ? value : ""));
    if (border && tb)
      winuiTableApplyCellStyle(ih, lin, col, border, tb);
  }
}

extern "C" IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return nullptr;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return nullptr;

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (iupStrBoolean(virtualmode))
  {
    return iupTableGetCellValueCb(ih, lin, col);
  }

  if (aux->cell_values)
    return aux->cell_values[lin - 1][col - 1];

  return nullptr;
}

extern "C" IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  if (!ih->handle)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  iupAttribSetStrId2(ih, "_IUPWINUI_CELLIMAGE", lin, col, image);

  Grid rowGrid = winuiTableGetRowGrid(ih, lin);
  if (rowGrid)
    winuiTableSetCellImageFromName(ih, rowGrid, col - 1, image);
  else
    iupdrvTableRedraw(ih);
}

/****************************************************************************
 * Column Operations
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || col < 1 || col > ih->data->num_col)
    return;

  if (aux->col_titles[col - 1])
    free(aux->col_titles[col - 1]);
  aux->col_titles[col - 1] = title ? iupStrDup(title) : nullptr;

  StackPanel header = winuiTableGetHeader(ih);
  if (header && static_cast<uint32_t>(col - 1) < header.Children().Size())
  {
    auto border = header.Children().GetAt(col - 1).try_as<Border>();
    if (border)
    {
      auto tb = border.Child().try_as<TextBlock>();
      if (tb)
      {
        tb.Text(iupwinuiStringToHString(title ? title : ""));

        if (aux->sort_column == col)
        {
          hstring arrow = (aux->sort_ascending == 1) ? L" \u25B2" : L" \u25BC";
          tb.Text(tb.Text() + arrow);
        }
      }
    }
  }
}

extern "C" IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || col < 1 || col > ih->data->num_col)
    return nullptr;

  return aux->col_titles[col - 1];
}

extern "C" IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);

  if (!aux || col < 1 || col > ih->data->num_col)
    return;

  aux->sort_column = sign ? col : 0;
  aux->sort_ascending = sign;

  winuiTableUpdateSortArrow(ih, sign ? col : 0);
}

extern "C" IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);

  if (!aux || aux->sort_column != col)
    return 0;

  return aux->sort_ascending;
}

extern "C" IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || col < 1 || col > ih->data->num_col)
    return;

  aux->col_widths[col - 1] = width;
  aux->col_width_set[col - 1] = true;

  StackPanel header = winuiTableGetHeader(ih);
  if (header && static_cast<uint32_t>(col - 1) < header.Children().Size())
  {
    auto border = header.Children().GetAt(col - 1).try_as<Border>();
    if (border)
      border.Width(width / iupwinuiGetScale(ih));
  }

  winuiTableAdjustColumnWidths(ih);
}

extern "C" IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux || col < 1 || col > ih->data->num_col)
    return 0;

  return aux->col_widths[col - 1];
}

/****************************************************************************
 * Selection and Focus
 ****************************************************************************/

static double winuiTableRowHeight(Ihandle* ih, ScrollViewer const& sv, double* first_top)
{
  ListView listView = winuiTableGetListView(ih);
  auto content = sv.Content().try_as<UIElement>();

  *first_top = 0;
  if (ih->data->num_lin < 1)
    return 0;

  if (listView && content)
  {
    auto panel = listView.ItemsPanelRoot().try_as<ItemsStackPanel>();
    int index = panel ? panel.FirstCacheIndex() : -1;
    auto container = index >= 0 ? listView.ContainerFromIndex(index).try_as<FrameworkElement>() : nullptr;
    if (container && container.ActualHeight() > 0)
    {
      double step = container.ActualHeight();
      double y = container.TransformToVisual(content).TransformPoint(Point{0, 0}).Y;
      *first_top = y - index * step;
      return step;
    }
  }

  return sv.ExtentHeight() / ih->data->num_lin;
}

static double winuiTableColumnLeft(Ihandle* ih, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  double x = 0;
  for (int c = 0; c < col - 1 && c < ih->data->num_col; c++)
    x += aux->col_widths[c] / iupwinuiGetScale(ih);
  return x;
}

static void winuiTableUpdateLayout(Ihandle* ih, ListView listView)
{
  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (containerGrid && !std::isnan(containerGrid.Height()))
    listView.UpdateLayout();
}

static bool winuiTableChangeView(Ihandle* ih, double x, double y)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ScrollViewer sv = aux->scrollViewer;

  winuiTableUpdateLayout(ih, winuiTableGetListView(ih));
  x = std::max(0.0, std::min(x, sv.ScrollableWidth()));
  y = std::max(0.0, std::min(y, sv.ScrollableHeight()));
  if (std::fabs(x - sv.HorizontalOffset()) < 0.5 && std::fabs(y - sv.VerticalOffset()) < 0.5)
    return true;

  sv.ChangeView(IReference<double>(x), IReference<double>(y), nullptr, true);
  sv.UpdateLayout();
  if (std::fabs(x - sv.HorizontalOffset()) < 0.5 && std::fabs(y - sv.VerticalOffset()) < 0.5)
    return true;

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
  return false;
}

static bool winuiTableApplyOrigin(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ScrollViewer sv = aux->scrollViewer;
  double x = sv.HorizontalOffset();
  double y = sv.VerticalOffset();

  if (lin > 0 && lin <= ih->data->num_lin)
  {
    double first_top;
    double row_height = winuiTableRowHeight(ih, sv, &first_top);
    y = first_top + (lin - 1) * row_height;
  }
  if (col > 0 && col <= ih->data->num_col)
    x = winuiTableColumnLeft(ih, col);

  return winuiTableChangeView(ih, x, y);
}

static bool winuiTableShowCell(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return true;

  if (!aux->scrollViewer)
  {
    aux->pending_show_lin = lin;
    aux->pending_show_col = col;
    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
      iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
    return false;
  }

  ScrollViewer sv = aux->scrollViewer;
  double x = sv.HorizontalOffset();
  double y = sv.VerticalOffset();

  if (lin > 0 && lin <= ih->data->num_lin)
  {
    double first_top;
    double row_height = winuiTableRowHeight(ih, sv, &first_top);
    double top = first_top + (lin - 1) * row_height;
    if (top < y)
      y = top;
    else if (top + row_height > y + sv.ViewportHeight())
      y = top + row_height - sv.ViewportHeight();
  }

  if (col > 0 && col <= ih->data->num_col)
  {
    double left = winuiTableColumnLeft(ih, col);
    double right = left + aux->col_widths[col - 1] / iupwinuiGetScale(ih);
    if (left < x)
      x = left;
    else if (right > x + sv.ViewportWidth())
      x = std::min(left, right - sv.ViewportWidth());
  }

  return winuiTableChangeView(ih, x, y);
}

static void winuiTableSyncHeader(Ihandle* ih, double offset)
{
  StackPanel header = winuiTableGetHeader(ih);
  if (header)
    Canvas::SetLeft(header, -offset);
}

static void winuiTableAttachScrollViewer(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView || aux->scrollViewer)
    return;

  aux->scrollViewer = iupwinuiFindScrollViewer(listView);
  if (!aux->scrollViewer)
    return;

  aux->scrollViewer.BringIntoViewOnFocusChange(false);

  aux->viewChangingToken = aux->scrollViewer.ViewChanging([ih](IInspectable const&, ScrollViewerViewChangingEventArgs const& args) {
    winuiTableSyncHeader(ih, args.NextView().HorizontalOffset());
  });

  aux->viewChangedToken = aux->scrollViewer.ViewChanged([ih](IInspectable const&, ScrollViewerViewChangedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a || !a->scrollViewer)
      return;
    winuiTableSyncHeader(ih, a->scrollViewer.HorizontalOffset());
    if (a->isVirtual)
    {
      ListView lv = winuiTableGetListView(ih);
      if (lv)
        winuiTableRefreshStaleVisibleRows(ih, lv);
    }
    if (!args.IsIntermediate() && iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
      iupTableScrollDone(ih);
    else
      iupTableNotifyScroll(ih);
  });

  if (!aux->pending_show_lin && !aux->pending_origin_lin && !aux->pending_origin_col)
    return;

  auto dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  if (!dq)
    return;

  dq.TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, [ih]() {
    if (!iupObjectCheck(ih))
      return;
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a || !a->scrollViewer)
      return;

    bool done = true;
    if (a->pending_show_lin)
      done = winuiTableShowCell(ih, a->pending_show_lin, a->pending_show_col) && done;
    if (a->pending_origin_lin || a->pending_origin_col)
      done = winuiTableApplyOrigin(ih, a->pending_origin_lin, a->pending_origin_col) && done;
    a->pending_show_lin = a->pending_show_col = 0;
    a->pending_origin_lin = a->pending_origin_col = 0;

    if (done && iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
      iupTableScrollDone(ih);
  });
}

extern "C" IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  if (lin < 0 || col < 0)
    return;
  if (lin > ih->data->num_lin || col > ih->data->num_col)
    return;

  winuiTableClearFocusVisual(ih);

  aux->current_row = lin;
  aux->current_col = col;

  if (lin == 0 || col == 0)
  {
    listView.SelectedIndex(-1);
    return;
  }

  if (!iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") && !iupTableCellsMode(ih))
  {
    aux->suppress_callbacks = true;
    listView.SelectedIndex(lin - 1);
    aux->suppress_callbacks = false;
  }

  winuiTableShowCell(ih, lin, col);

  winuiTableSetFocusVisual(ih, lin, col);
}

extern "C" IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  *lin = aux->current_row;
  *col = aux->current_col;
}

/****************************************************************************
 * Scrolling
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  if (lin < 1 || lin > ih->data->num_lin)
    return 0;

  return winuiTableIsRowSelected(ih, lin) ? 1 : 0;
}

extern "C" IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  ListView listView = winuiTableGetListView(ih);
  if (!listView || lin < 1 || lin > ih->data->num_lin)
    return;

  auto index = static_cast<uint32_t>(lin - 1);
  if (index >= listView.Items().Size())
    return;

  if (listView.SelectionMode() == ListViewSelectionMode::Single)
  {
    listView.SelectedIndex(select ? static_cast<int>(index) : -1);
    return;
  }

  Data::ItemIndexRange range(static_cast<int>(index), 1);
  if (select)
    listView.SelectRange(range);
  else
    listView.DeselectRange(range);
}

extern "C" IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  ListView listView = winuiTableGetListView(ih);
  *count = 0;

  if (!listView)
    return nullptr;

  if (listView.SelectionMode() == ListViewSelectionMode::None)
    return nullptr;

  if (listView.SelectionMode() == ListViewSelectionMode::Single)
  {
    int index = listView.SelectedIndex();
    if (index < 0)
      return nullptr;

    int* single = static_cast<int*>(malloc(sizeof(int)));
    single[0] = index + 1;
    *count = 1;
    return single;
  }

  auto selected = listView.SelectedItems();
  uint32_t total = selected.Size();
  if (total == 0)
    return nullptr;

  IupWinUITableAux* aux = winuiTableGetAux(ih);
  auto items = winuiTableCopyItems(listView.Items(), listView.Items().Size());
  std::unordered_set<void*> row_set;
  std::unordered_set<int> item_set;
  for (auto const& item : selected)
  {
    if (aux->isVirtual)
      item_set.insert(unbox_value<int>(item));
    else
      row_set.insert(get_abi(item.as<Grid>()));
  }

  int* lins = static_cast<int*>(malloc(sizeof(int) * total));
  uint32_t i = 0;

  for (size_t lin = 0; lin < items.size() && i < total; lin++)
  {
    if (aux->isVirtual ? item_set.count(unbox_value<int>(items[lin])) : row_set.count(get_abi(items[lin].as<Grid>())))
      lins[i++] = static_cast<int>(lin) + 1;
  }

  *count = static_cast<int>(i);
  return lins;
}

extern "C" IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  if (lin < 1 || lin > ih->data->num_lin)
    return;

  winuiTableShowCell(ih, lin, col);
}

extern "C" IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  double row_height, x = 0;

  *lin = 0;
  *col = 0;
  if (!aux || !aux->scrollViewer || ih->data->num_lin < 1 || ih->data->num_col < 1)
    return;

  double first_top;
  row_height = winuiTableRowHeight(ih, aux->scrollViewer, &first_top);
  *lin = row_height > 0 ? static_cast<int>(std::floor((aux->scrollViewer.VerticalOffset() - first_top) / row_height + 1e-6)) + 1 : 1;
  if (*lin < 1)
    *lin = 1;
  if (*lin > ih->data->num_lin)
    *lin = ih->data->num_lin;

  *col = ih->data->num_col;
  for (int c = 0; c < ih->data->num_col; c++)
  {
    x += aux->col_widths[c] / iupwinuiGetScale(ih);
    if (x > aux->scrollViewer.HorizontalOffset() + 0.5)
    {
      *col = c + 1;
      break;
    }
  }
}

extern "C" IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  if (!aux->scrollViewer)
  {
    if (lin)
      aux->pending_origin_lin = lin;
    if (col)
      aux->pending_origin_col = col;
    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
      iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
    return;
  }

  winuiTableApplyOrigin(ih, lin, col);
}

/****************************************************************************
 * Display
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  if (aux->isVirtual)
  {
    aux->data_gen++;
    winuiTableSetVirtualItems(aux, listView, ih->data->num_lin);
    winuiTableRefreshStaleVisibleRows(ih, listView);
    return;
  }

  for (int i = 0; i < ih->data->num_lin; i++)
  {
    Grid rowGrid = winuiTableGetRowGrid(ih, i + 1);
    if (!rowGrid) continue;

    for (int j = 0; j < ih->data->num_col; j++)
    {
      Border border = winuiTableGetCellBorder(rowGrid, j);
      TextBlock tb = winuiTableGetCellTextBlock(rowGrid, j);
      if (border && tb)
        winuiTableApplyCellStyle(ih, i + 1, j + 1, border, tb);
    }
  }

  winuiTableUpdateLayout(ih, listView);
}

void winuiTableRefreshThemeColors(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  SolidColorBrush gridBrush = winuiTableGridLineBrush();

  StackPanel header = winuiTableGetHeader(ih);
  if (header)
  {
    for (uint32_t i = 0; i < header.Children().Size() && static_cast<int>(i) < ih->data->num_col; i++)
    {
      auto border = header.Children().GetAt(i).try_as<Border>();
      if (border)
      {
        border.Background(winuiTableHeaderBgBrush());
        border.BorderBrush(gridBrush);
      }
    }
  }

  if (aux->isVirtual)
  {
    winuiTableRebuildListViewItems(ih);
  }
  else
  {
    for (int i = 0; i < ih->data->num_lin; i++)
    {
      Grid rowGrid = winuiTableGetRowGrid(ih, i + 1);
      if (!rowGrid) continue;

      for (int j = 0; j < ih->data->num_col; j++)
      {
        Border border = winuiTableGetCellBorder(rowGrid, j);
        TextBlock tb = winuiTableGetCellTextBlock(rowGrid, j);
        if (border)
        {
          bool is_focused = (i + 1 == aux->current_row && j + 1 == aux->current_col && iupAttribGetBoolean(ih, "FOCUSFEEDBACK"));
          border.BorderBrush(is_focused ? winuiTableFocusBrush() : gridBrush);
        }
        if (border && tb)
          winuiTableApplyCellStyle(ih, i + 1, j + 1, border, tb);
      }
    }
  }

  winuiTableUpdateLayout(ih, listView);
}

extern "C" IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  aux->show_grid = show ? true : false;

  if (aux->isVirtual)
  {
    iupdrvTableRedraw(ih);
    return;
  }

  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return;

  for (uint32_t r = 0; r < listView.Items().Size(); r++)
  {
    auto rowGrid = listView.Items().GetAt(r).try_as<Grid>();
    if (!rowGrid)
      continue;

    for (uint32_t c = 0; c < rowGrid.Children().Size(); c++)
    {
      auto border = rowGrid.Children().GetAt(c).try_as<Border>();
      if (!border)
        continue;

      bool is_focused = (static_cast<int>(r) + 1 == aux->current_row && Grid::GetColumn(border) == aux->current_col - 1);
      if (is_focused)
        continue;

      if (show)
        border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
      else
        border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 0));
    }
  }
}

/****************************************************************************
 * Sizing
 ****************************************************************************/

static int winuiTableGetBorderWidth(Ihandle* ih)
{
  return static_cast<int>(ceil(2 * iupwinuiGetScale(ih)));
}

static int winuiTableMeasureTextHeight(Ihandle* ih)
{
  TextBlock tb;
  iupwinuiUpdateTextBlockFont(ih, tb);
  tb.Text(L"Wg");
  tb.Measure(Size(10000, 10000));
  return static_cast<int>(ceil(tb.DesiredSize().Height));
}

extern "C" IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  double scale = iupwinuiGetScale(ih);
  int text_height = winuiTableMeasureTextHeight(ih);
  /* Cell Border: Padding(4,2,4,2) + BorderThickness(0,0,1,1) = 2 top + 2 bottom + 1 grid bottom = 5 */
  int row_height = static_cast<int>(ceil((text_height + 5) * scale));

  if (ih->data->show_image)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, nullptr, &charheight);
    int image_height = charheight + static_cast<int>(ceil(8 * scale));
    if (image_height > row_height)
      row_height = image_height;
  }

  return row_height;
}

extern "C" IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  int text_height = winuiTableMeasureTextHeight(ih);
  /* Header Border: Padding(4,4,4,4) + BorderThickness(0,0,1,1) = 4 top + 4 bottom + 1 grid bottom = 9 */
  return static_cast<int>(ceil((text_height + 9) * iupwinuiGetScale(ih)));
}

extern "C" IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  int sb_size = iupdrvGetScrollbarSize();
  int border = winuiTableGetBorderWidth(ih);

  *w += sb_size + border;
  *h += border;
}

/****************************************************************************
 * Table Structure
 ****************************************************************************/

static int winuiTableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

static void winuiTableFollowFocus(Ihandle* ih, int focus_lin, int focus_col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  aux->current_row = focus_lin;
  aux->current_col = focus_col;
  if (aux->current_row > 0 && aux->current_col > 0)
    winuiTableSetFocusVisual(ih, aux->current_row, aux->current_col);
}

extern "C" IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  int old_num_lin = ih->data->num_lin;
  if (num_lin == old_num_lin)
    return;

  if (aux->isVirtual)
  {
    ScrollViewer sv = aux->scrollViewer;
    if (sv && num_lin < old_num_lin)
    {
      double first_top;
      double row_height = winuiTableRowHeight(ih, sv, &first_top);
      double last_page = std::max(0.0, first_top + num_lin * row_height - sv.ViewportHeight());
      if (sv.VerticalOffset() > last_page)
        winuiTableChangeView(ih, sv.HorizontalOffset(), last_page);
    }

    ih->data->num_lin = num_lin;
    if (winuiTableSetVirtualItems(aux, listView, num_lin) && sv)
      winuiTableUpdateLayout(ih, listView);
    winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, num_lin + 1, 0, num_lin), aux->current_col);
    return;
  }

  if (num_lin < old_num_lin)
  {
    for (int i = old_num_lin - 1; i >= num_lin; i--)
      listView.Items().RemoveAt(i);
  }
  else
  {
    for (int i = old_num_lin; i < num_lin; i++)
    {
      Grid rowGrid = winuiTableCreateRowGrid(ih, ih->data->num_col, aux->show_grid);
      listView.Items().Append(rowGrid);
    }
  }

  {
    char*** new_cell_values = static_cast<char***>(calloc(num_lin, sizeof(char**)));

    for (int i = 0; i < num_lin; i++)
    {
      new_cell_values[i] = static_cast<char**>(calloc(ih->data->num_col, sizeof(char*)));

      if (i < old_num_lin && aux->cell_values)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = aux->cell_values[i][j];
      }
    }

    for (int i = num_lin; i < old_num_lin; i++)
    {
      if (aux->cell_values && aux->cell_values[i])
      {
        for (int j = 0; j < ih->data->num_col; j++)
          winuiTableFreeCell(&aux->cell_values[i][j]);
        free(aux->cell_values[i]);
      }
    }

    if (aux->cell_values)
      free(aux->cell_values);

    aux->cell_values = new_cell_values;
  }

  ih->data->num_lin = num_lin;
  winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, num_lin + 1, 0, num_lin), aux->current_col);
}

extern "C" IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  StackPanel header = winuiTableGetHeader(ih);
  if (!aux || !listView)
    return;

  int old_num_col = ih->data->num_col;
  if (num_col == old_num_col)
    return;

  int* new_col_widths = static_cast<int*>(calloc(num_col, sizeof(int)));
  bool* new_col_width_set = static_cast<bool*>(calloc(num_col, sizeof(bool)));
  char** new_col_titles = static_cast<char**>(calloc(num_col, sizeof(char*)));

  for (int i = 0; i < num_col; i++)
  {
    if (i < old_num_col)
    {
      new_col_widths[i] = aux->col_widths[i];
      new_col_width_set[i] = aux->col_width_set[i];
      new_col_titles[i] = aux->col_titles[i];
    }
    else
    {
      new_col_widths[i] = 100;
      new_col_width_set[i] = false;
      new_col_titles[i] = nullptr;
    }
  }

  for (int i = num_col; i < old_num_col; i++)
  {
    if (aux->col_titles[i])
      free(aux->col_titles[i]);
  }

  free(aux->col_widths);
  free(aux->col_width_set);
  free(aux->col_titles);

  aux->col_widths = new_col_widths;
  aux->col_width_set = new_col_width_set;
  aux->col_titles = new_col_titles;

  if (header)
  {
    if (num_col < old_num_col)
    {
      for (int i = old_num_col - 1; i >= num_col; i--)
        header.Children().RemoveAt(i);
    }
    else
    {
      for (int i = old_num_col; i < num_col; i++)
      {
        Border hdr = winuiTableCreateHeaderCell(ih, i);
        hdr.Tapped([ih](IInspectable const& sender, TappedRoutedEventArgs const&) {
          if (!ih->data->sortable) return;
          auto border = sender.try_as<Border>();
          if (!border) return;
          int c = unbox_value<int>(border.Tag()) + 1;
          winuiTableSort(ih, c);
        });
        header.Children().Append(hdr);
      }
    }
  }

  if (!aux->isVirtual)
  {
    for (uint32_t r = 0; r < listView.Items().Size(); r++)
    {
      auto rowGrid = listView.Items().GetAt(r).try_as<Grid>();
      if (!rowGrid)
        continue;

      if (num_col < old_num_col)
      {
        for (int i = old_num_col - 1; i >= num_col; i--)
        {
          if (static_cast<uint32_t>(i) < rowGrid.ColumnDefinitions().Size())
            rowGrid.ColumnDefinitions().RemoveAt(i);
          Border border = winuiTableGetCellBorder(rowGrid, i);
          if (border)
          {
            uint32_t idx;
            if (rowGrid.Children().IndexOf(border, idx))
              rowGrid.Children().RemoveAt(idx);
          }
        }
      }
      else
      {
        for (int i = old_num_col; i < num_col; i++)
        {
          ColumnDefinition colDef;
          colDef.Width(GridLength{100.0, GridUnitType::Pixel});
          rowGrid.ColumnDefinitions().Append(colDef);

          Border border;
          border.Padding(ThicknessHelper::FromLengths(4, 2, 4, 2));
          Grid::SetColumn(border, i);
          if (aux->show_grid)
            border.BorderThickness(ThicknessHelper::FromLengths(0, 0, 1, 1));
          border.BorderBrush(winuiTableGridLineBrush());

          TextBlock tb;
          tb.TextTrimming(TextTrimming::CharacterEllipsis);
          winuiTableUpdateCellFont(ih, 0, i + 1, tb);
          border.Child(tb);

          rowGrid.Children().Append(border);
        }
      }
    }
  }


  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  if (!iupStrBoolean(virtualmode) && aux->cell_values)
  {
    for (int i = 0; i < ih->data->num_lin; i++)
    {
      char** new_row = static_cast<char**>(calloc(num_col, sizeof(char*)));

      for (int j = 0; j < num_col; j++)
      {
        if (j < old_num_col)
          new_row[j] = aux->cell_values[i][j];
        else
          new_row[j] = nullptr;
      }

      for (int j = num_col; j < old_num_col; j++)
        winuiTableFreeCell(&aux->cell_values[i][j]);

      free(aux->cell_values[i]);
      aux->cell_values[i] = new_row;
    }
  }

  ih->data->num_col = num_col;
  if (aux->sort_column > num_col)
    aux->sort_column = 0;
  if (aux->current_col > num_col)
    aux->current_col = num_col;
}

extern "C" IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  if (pos < 1 || pos > ih->data->num_lin + 1)
    pos = ih->data->num_lin + 1;
  pos--;

  if (aux->isVirtual)
  {
    auto source = listView.ItemsSource().as<Collections::IVector<IInspectable>>();
    source.InsertAt(pos, box_value(aux->next_item++));
    ih->data->num_lin++;
    winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, pos + 1, 1, ih->data->num_lin), aux->current_col);
    return;
  }

  Grid rowGrid = winuiTableCreateRowGrid(ih, ih->data->num_col, aux->show_grid);
  listView.Items().InsertAt(pos, rowGrid);

  {
    int new_num_lin = ih->data->num_lin + 1;
    char*** new_cell_values = static_cast<char***>(calloc(new_num_lin, sizeof(char**)));

    for (int i = 0; i < new_num_lin; i++)
    {
      new_cell_values[i] = static_cast<char**>(calloc(ih->data->num_col, sizeof(char*)));

      if (i < pos && aux->cell_values)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = aux->cell_values[i][j];
      }
      else if (i > pos && aux->cell_values)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = aux->cell_values[i - 1][j];
      }
    }

    if (aux->cell_values)
    {
      for (int i = 0; i < ih->data->num_lin; i++)
        free(aux->cell_values[i]);
      free(aux->cell_values);
    }

    aux->cell_values = new_cell_values;
  }

  ih->data->num_lin++;
  winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, pos + 1, 1, ih->data->num_lin), aux->current_col);
}

extern "C" IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView)
    return;

  if (pos < 1 || pos > ih->data->num_lin)
    return;

  if (aux->isVirtual)
  {
    auto source = listView.ItemsSource().as<Collections::IVector<IInspectable>>();
    source.RemoveAt(pos - 1);
    ih->data->num_lin--;
    winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, pos, -1, ih->data->num_lin), aux->current_col);
    return;
  }

  listView.Items().RemoveAt(pos - 1);

  if (aux->cell_values)
  {
    for (int j = 0; j < ih->data->num_col; j++)
      winuiTableFreeCell(&aux->cell_values[pos - 1][j]);

    int new_num_lin = ih->data->num_lin - 1;
    char*** new_cell_values = static_cast<char***>(calloc(new_num_lin, sizeof(char**)));

    for (int i = 0; i < new_num_lin; i++)
    {
      new_cell_values[i] = static_cast<char**>(calloc(ih->data->num_col, sizeof(char*)));

      if (i < pos - 1)
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = aux->cell_values[i][j];
      }
      else
      {
        for (int j = 0; j < ih->data->num_col; j++)
          new_cell_values[i][j] = aux->cell_values[i + 1][j];
      }
    }

    for (int i = 0; i < ih->data->num_lin; i++)
      free(aux->cell_values[i]);
    free(aux->cell_values);

    aux->cell_values = new_cell_values;
  }

  ih->data->num_lin--;
  winuiTableFollowFocus(ih, winuiTableFollowPos(aux->current_row, pos, -1, ih->data->num_lin), aux->current_col);
}

extern "C" IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  int focus_col = aux ? aux->current_col : 0;

  iupdrvTableSetNumCol(ih, ih->data->num_col + 1);
  if (pos < ih->data->num_col)
    winuiTableMoveColumn(ih, ih->data->num_col, pos, 0);
  if (aux)
    aux->current_col = winuiTableFollowPos(focus_col, pos, 1, ih->data->num_col);
  winuiTableRefreshAfterReorder(ih);
}

extern "C" IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  if (pos < 1 || pos > ih->data->num_col)
    return;

  IupWinUITableAux* aux = winuiTableGetAux(ih);
  int focus_col = aux ? aux->current_col : 0;

  if (pos < ih->data->num_col)
    winuiTableMoveColumn(ih, pos, ih->data->num_col, 0);
  iupdrvTableSetNumCol(ih, ih->data->num_col - 1);
  if (aux)
    aux->current_col = winuiTableFollowPos(focus_col, pos, -1, ih->data->num_col);
  winuiTableRefreshAfterReorder(ih);
}

/****************************************************************************
 * Custom Colors
 ****************************************************************************/

static void winuiTableApplyCellStyle(Ihandle* ih, int lin, int col, Border border, TextBlock tb)
{
  int cells_selected = iupTableCellsIsSelected(ih, lin, col);
  bool is_selected = !cells_selected && winuiTableIsRowSelected(ih, lin);

  winuiTableUpdateCellFont(ih, lin, col, tb);

  if (is_selected)
  {
    border.Background(winuiTableSelectionBrush());
    tb.ClearValue(TextBlock::ForegroundProperty());
    return;
  }

  char* bgcolor = cells_selected ? iupTableCellsBgColor() : NULL;
  if (!bgcolor)
    bgcolor = iupTableGetCellBgColor(ih, lin, col);

  if (!bgcolor)
    bgcolor = iupTableGetAlternateColor(ih, lin);

  if (bgcolor && *bgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(bgcolor, &r, &g, &b))
      border.Background(SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, r, g, b)));
    else
      border.ClearValue(Border::BackgroundProperty());
  }
  else
  {
    border.ClearValue(Border::BackgroundProperty());
  }

  char* fgcolor = cells_selected ? iupTableCellsFgColor() : NULL;
  if (!fgcolor)
    fgcolor = iupTableGetCellFgColor(ih, lin, col);

  if (fgcolor && *fgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(fgcolor, &r, &g, &b))
      tb.Foreground(SolidColorBrush(Windows::UI::ColorHelper::FromArgb(255, r, g, b)));
    else
      tb.ClearValue(TextBlock::ForegroundProperty());
  }
  else
  {
    tb.ClearValue(TextBlock::ForegroundProperty());
  }
}

static void winuiTableCellsFocus(Ihandle* ih, int lin, int col)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  int old_row = aux->current_row;
  int old_col = aux->current_col;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  iupdrvTableSetFocusCell(ih, lin, col);
  iupTableCellsCollapse(ih);

  ListView listView = winuiTableGetListView(ih);
  auto container = listView ? listView.ContainerFromIndex(lin - 1).try_as<Control>() : nullptr;
  if (container)
    container.Focus(FocusState::Programmatic);

  if (old_row != lin || old_col != col)
  {
    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
    if (cb) cb(ih, lin, col);
  }
}

static void winuiTableCellsExtendToPoint(Ihandle* ih, PointerRoutedEventArgs const& args)
{
  ListView listView = winuiTableGetListView(ih);
  if (!listView)
    return;

  auto hostPoint = args.GetCurrentPoint(nullptr).Position();
  auto elements = VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, listView.as<UIElement>());
  for (auto const& elem : elements)
  {
    int lin = 0, col = 0;
    winuiTableGetCellFromPoint(ih, elem.as<DependencyObject>(), &lin, &col);
    if (lin > 0 && col > 0)
    {
      iupTableCellsExtendTo(ih, lin, col);
      return;
    }
  }
}

/****************************************************************************
 * Keyboard Handling
 ****************************************************************************/

static void winuiTableKeyDown(Ihandle* ih, KeyRoutedEventArgs const& args)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  if (!aux)
    return;

  if (aux->editing)
    return;

  int lin = aux->current_row;
  int col = aux->current_col;
  bool handled = false;

  auto key = args.Key();

  if (iupTableCellsMode(ih))
  {
    int dlin = 0, dcol = 0;
    if (key == Windows::System::VirtualKey::Up) dlin = -1;
    else if (key == Windows::System::VirtualKey::Down) dlin = 1;
    else if (key == Windows::System::VirtualKey::Left) dcol = -1;
    else if (key == Windows::System::VirtualKey::Right) dcol = 1;

    if (dlin || dcol)
    {
      if (GetKeyState(VK_SHIFT) & 0x8000)
        iupTableCellsExtendBy(ih, dlin, dcol);
      else
        winuiTableCellsFocus(ih, lin + dlin, col + dcol);
      args.Handled(true);
      return;
    }
    if (key == Windows::System::VirtualKey::A && (GetKeyState(VK_CONTROL) & 0x8000))
    {
      iupTableCellsSelectAll(ih);
      args.Handled(true);
      return;
    }
  }

  switch (key)
  {
    case Windows::System::VirtualKey::Up:
      if (lin > 1)
      {
        iupdrvTableSetFocusCell(ih, lin - 1, col);
        auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
        if (cb) cb(ih, lin - 1, col);
        handled = true;
      }
      break;

    case Windows::System::VirtualKey::Down:
      if (lin < ih->data->num_lin)
      {
        iupdrvTableSetFocusCell(ih, lin + 1, col);
        auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
        if (cb) cb(ih, lin + 1, col);
        handled = true;
      }
      break;

    case Windows::System::VirtualKey::Left:
      if (col > 1)
      {
        iupdrvTableSetFocusCell(ih, lin, col - 1);
        auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
        if (cb) cb(ih, lin, col - 1);
        handled = true;
      }
      break;

    case Windows::System::VirtualKey::Right:
      if (col < ih->data->num_col)
      {
        iupdrvTableSetFocusCell(ih, lin, col + 1);
        auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
        if (cb) cb(ih, lin, col + 1);
        handled = true;
      }
      break;

    case Windows::System::VirtualKey::Tab:
      if (!iupwinuiKeyEvent(ih, VK_TAB, 0, 1))
        handled = true;
      break;

    case Windows::System::VirtualKey::Enter:
    case Windows::System::VirtualKey::F2:
      winuiTableStartEdit(ih, lin, col);
      handled = true;
      break;

    case Windows::System::VirtualKey::C:
      if (GetKeyState(VK_CONTROL) & 0x8000)
      {
        const char* value = iupdrvTableGetCellValue(ih, lin, col);
        if (value && *value)
        {
          IupSetGlobal("CLIPBOARD", value);
          handled = true;
        }
      }
      break;

    case Windows::System::VirtualKey::V:
      if (GetKeyState(VK_CONTROL) & 0x8000)
      {
        if (winuiTableIsCellEditable(ih, lin, col))
        {
          const char* text = IupGetGlobal("CLIPBOARD");
          if (text && *text)
          {
            char* old_ptr = iupdrvTableGetCellValue(ih, lin, col);
            char* old_copy = old_ptr ? iupStrDup(old_ptr) : nullptr;

            iupdrvTableSetCellValue(ih, lin, col, text);

            int changed = 0;
            if (!old_copy && text && *text) changed = 1;
            else if (old_copy && !text) changed = 1;
            else if (old_copy && text && strcmp(old_copy, text) != 0) changed = 1;

            if (changed)
            {
              auto value_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "VALUECHANGED_CB"));
              if (value_cb) value_cb(ih, lin, col);
            }

            if (old_copy) free(old_copy);
            handled = true;
          }
        }
      }
      break;

    default:
      break;
  }

  if (handled)
    args.Handled(true);
}

/****************************************************************************
 * Attribute Handlers
 ****************************************************************************/

static int winuiTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);

  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
  {
    ih->data->sortable = 0;

    if (aux)
    {
      aux->sort_column = 0;
      aux->sort_ascending = 0;

      StackPanel header = winuiTableGetHeader(ih);
      if (header)
      {
        for (uint32_t i = 0; i < header.Children().Size(); i++)
        {
          auto border = header.Children().GetAt(i).try_as<Border>();
          if (!border) continue;
          auto tb = border.Child().try_as<TextBlock>();
          if (!tb) continue;

          const char* title = (aux->col_titles && static_cast<int>(i) < ih->data->num_col && aux->col_titles[i]) ? aux->col_titles[i] : "";
          tb.Text(iupwinuiStringToHString(title));
        }
      }
    }
  }

  return 0;
}

static int winuiTableSetAlignmentAttrib(Ihandle* ih, int col, const char* value)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);
  ListView listView = winuiTableGetListView(ih);
  if (!aux || !listView || col < 1 || col > ih->data->num_col)
    return 0;

  TextAlignment align = TextAlignment::Left;
  if (iupStrEqualNoCase(value, "ARIGHT") || iupStrEqualNoCase(value, "RIGHT"))
    align = TextAlignment::Right;
  else if (iupStrEqualNoCase(value, "ACENTER") || iupStrEqualNoCase(value, "CENTER"))
    align = TextAlignment::Center;

  StackPanel headerPanel = winuiTableGetHeader(ih);
  if (headerPanel && static_cast<uint32_t>(col - 1) < headerPanel.Children().Size())
  {
    auto hdrBorder = headerPanel.Children().GetAt(col - 1).try_as<Border>();
    if (hdrBorder)
    {
      auto hdrTb = hdrBorder.Child().try_as<TextBlock>();
      if (hdrTb)
        hdrTb.TextAlignment(align);
    }
  }

  if (aux->isVirtual)
  {
    for (int r = 0; r < ih->data->num_lin; r++)
    {
      auto container = listView.ContainerFromIndex(r);
      if (!container) continue;
      auto lvi = container.try_as<ListViewItem>();
      if (!lvi) continue;
      auto presenter = lvi.ContentTemplateRoot().try_as<ContentPresenter>();
      if (!presenter) continue;
      Grid rowGrid = presenter.Content().try_as<Grid>();
      if (!rowGrid) continue;

      TextBlock tb = winuiTableGetCellTextBlock(rowGrid, col - 1);
      if (tb)
        tb.TextAlignment(align);
    }
  }
  else
  {
    for (uint32_t r = 0; r < listView.Items().Size(); r++)
    {
      auto rowGrid = listView.Items().GetAt(r).try_as<Grid>();
      if (!rowGrid) continue;

      TextBlock tb = winuiTableGetCellTextBlock(rowGrid, col - 1);
      if (tb)
        tb.TextAlignment(align);
    }
  }

  return 1;
}

static int winuiTableSetActiveAttrib(Ihandle* ih, const char* value)
{
  ListView listView = winuiTableGetListView(ih);
  if (listView)
    listView.IsEnabled(iupStrBoolean(value) ? true : false);
  return 0;
}

/****************************************************************************
 * Layout Update
 ****************************************************************************/

static void winuiTableLayoutUpdateMethod(Ihandle* ih)
{
  double scale = iupwinuiGetScale(ih);
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int header_height = iupdrvTableGetHeaderHeight(ih);

  Grid containerGrid = winuiGetHandle<Grid>(ih);
  if (containerGrid)
  {
    Canvas::SetLeft(containerGrid, ih->x / scale);
    Canvas::SetTop(containerGrid, ih->y / scale);
    if (width > 0)
      containerGrid.Width(width / scale);
    if (height > 0)
      containerGrid.Height(height / scale);
  }

  StackPanel headerPanel = winuiTableGetHeader(ih);
  if (headerPanel)
    headerPanel.Height(header_height / scale);
  winuiTableSetHeaderRowHeight(ih);

  winuiTableAdjustColumnWidths(ih);
}

/****************************************************************************
 * Map / UnMap
 ****************************************************************************/

static int winuiTableMapMethod(Ihandle* ih)
{
  if (!ih->parent)
    return IUP_ERROR;

  auto* aux = new IupWinUITableAux();
  winuiSetAux(ih, IUPWINUI_TABLE_AUX, aux);

  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;

  aux->col_widths = static_cast<int*>(calloc(num_col > 0 ? num_col : 1, sizeof(int)));
  aux->col_width_set = static_cast<bool*>(calloc(num_col > 0 ? num_col : 1, sizeof(bool)));
  aux->col_titles = static_cast<char**>(calloc(num_col > 0 ? num_col : 1, sizeof(char*)));

  for (int i = 0; i < num_col; i++)
  {
    aux->col_widths[i] = 100;
    aux->col_width_set[i] = false;
  }

  char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
  int is_virtual = iupStrBoolean(virtualmode);

  if (!is_virtual && num_lin > 0 && num_col > 0)
  {
    aux->cell_values = static_cast<char***>(calloc(num_lin, sizeof(char**)));
    for (int i = 0; i < num_lin; i++)
      aux->cell_values[i] = static_cast<char**>(calloc(num_col, sizeof(char*)));
  }

  aux->current_row = 0;
  aux->current_col = 0;
  aux->sort_column = 0;
  aux->sort_ascending = 0;
  aux->show_grid = iupAttribGetBoolean(ih, "SHOWGRID") ? true : false;
  aux->suppress_callbacks = false;
  aux->editing = false;

  StackPanel headerPanel;
  headerPanel.Orientation(Orientation::Horizontal);
  headerPanel.HorizontalAlignment(HorizontalAlignment::Left);
  headerPanel.Background(winuiTableHeaderBgBrush());

  for (int i = 0; i < num_col; i++)
  {
    Border hdr = winuiTableCreateHeaderCell(ih, i);

    hdr.Tapped([ih](IInspectable const& sender, TappedRoutedEventArgs const&) {
      if (!ih->data->sortable) return;
      auto border = sender.try_as<Border>();
      if (!border) return;
      int c = unbox_value<int>(border.Tag()) + 1;
      winuiTableSort(ih, c);
    });

    headerPanel.Children().Append(hdr);
  }

  headerPanel.PointerPressed([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a)
      return;

    StackPanel header = winuiTableGetHeader(ih);
    if (!header)
      return;

    auto point = args.GetCurrentPoint(header);
    double x = point.Position().X;
    double y = point.Position().Y;

    if (ih->data->user_resize)
    {
      int divider_col = winuiTableFindDividerColumn(ih, x);
      if (divider_col > 0)
      {
        a->resize_col = divider_col;
        a->resize_start_x = x;
        a->resize_start_width = a->col_widths[divider_col - 1];
        header.CapturePointer(args.Pointer());
        args.Handled(true);
        return;
      }
    }

    if (!ih->data->allow_reorder)
      return;

    int col = winuiTableFindColumnAtPoint(ih, x);
    if (col >= 1 && col <= ih->data->num_col)
    {
      a->drag_source_col = col;
      a->drag_target_col = col;
      a->drag_start_x = x;
      a->drag_start_y = y;
      a->dragging = false;
    }
  });

  headerPanel.PointerMoved([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a)
      return;

    StackPanel header = winuiTableGetHeader(ih);
    if (!header)
      return;

    auto point = args.GetCurrentPoint(header);
    double x = point.Position().X;

    if (a->resize_col != 0)
    {
      double scale = iupwinuiGetScale(ih);
      double delta = x - a->resize_start_x;
      int new_width = a->resize_start_width + static_cast<int>(delta * scale);
      if (new_width < 20)
        new_width = 20;

      auto border = header.Children().GetAt(a->resize_col - 1).try_as<Border>();
      if (border)
      {
        Grid containerGrid = winuiGetHandle<Grid>(ih);
        if (containerGrid)
        {
          auto transform = border.TransformToVisual(containerGrid);
          auto pt = transform.TransformPoint(Point{0, 0});
          winuiTableUpdateResizeIndicator(ih, pt.X + new_width / scale);
        }
      }
      return;
    }

    if (a->drag_source_col == 0)
    {
      if (ih->data->user_resize)
      {
        int divider_col = winuiTableFindDividerColumn(ih, x);
        winuiTableSetHeaderCursor(ih, divider_col > 0);
      }
      return;
    }

    double y = point.Position().Y;

    if (!a->dragging)
    {
      double dx = x - a->drag_start_x;
      double dy = y - a->drag_start_y;
      if (dx * dx + dy * dy < 25)
        return;
      a->dragging = true;
      header.CapturePointer(args.Pointer());
    }

    int target = winuiTableFindTargetColumn(ih, x);
    if (target >= 1 && target != a->drag_target_col)
    {
      a->drag_target_col = target;
      winuiTableUpdateDragIndicator(ih, target);
    }
  });

  headerPanel.PointerReleased([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a)
      return;

    StackPanel header = winuiTableGetHeader(ih);

    if (a->resize_col != 0)
    {
      if (header)
        header.ReleasePointerCapture(args.Pointer());

      auto point = args.GetCurrentPoint(header);
      double delta = point.Position().X - a->resize_start_x;
      int new_width = a->resize_start_width + static_cast<int>(delta * iupwinuiGetScale(ih));
      if (new_width < 20)
        new_width = 20;

      int col = a->resize_col;
      a->resize_col = 0;

      winuiTableHideResizeIndicator(ih);
      iupdrvTableSetColWidth(ih, col, new_width);

      args.Handled(true);
      return;
    }

    if (a->drag_source_col == 0)
      return;

    if (header)
      header.ReleasePointerCapture(args.Pointer());

    int source = a->drag_source_col;
    int target = a->drag_target_col;
    bool was_dragging = a->dragging;

    a->drag_source_col = 0;
    a->drag_target_col = 0;
    a->dragging = false;

    winuiTableHideDragIndicator(ih);

    if (was_dragging && source != target && source >= 1 && target >= 1)
    {
      auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "REORDER_CB"));
      if (!cb || cb(ih, source, target) != IUP_IGNORE)
      {
        winuiTableMoveColumn(ih, source, target, 1);
        winuiTableRefreshAfterReorder(ih);
      }
    }

    if (was_dragging)
      args.Handled(true);
  });

  ListView listView;
  listView.HorizontalAlignment(HorizontalAlignment::Left);
  listView.VerticalAlignment(VerticalAlignment::Top);
  ScrollViewer::SetHorizontalScrollMode(listView, ScrollMode::Auto);
  ScrollViewer::SetHorizontalScrollBarVisibility(listView, ScrollBarVisibility::Auto);
  listView.SelectionMode(ListViewSelectionMode::Single);

  char* selmode = iupAttribGet(ih, "SELECTIONMODE");
  if (selmode)
  {
    if (iupStrEqualNoCase(selmode, "MULTIPLE"))
      listView.SelectionMode(ListViewSelectionMode::Extended);
    else if (iupStrEqualNoCase(selmode, "NONE") || iupStrEqualNoCase(selmode, "CELLS"))
      listView.SelectionMode(ListViewSelectionMode::None);
  }

  Style itemStyle{winrt::xaml_typename<ListViewItem>()};
  itemStyle.Setters().Append(Setter{Control::PaddingProperty(), box_value(Thickness{0, 0, 0, 0})});
  itemStyle.Setters().Append(Setter{FrameworkElement::MinHeightProperty(), box_value(0.0)});
  itemStyle.Setters().Append(Setter{FrameworkElement::MarginProperty(), box_value(Thickness{0, 0, 0, 0})});
  itemStyle.Setters().Append(Setter{Control::HorizontalContentAlignmentProperty(), box_value(HorizontalAlignment::Stretch)});
  listView.ItemContainerStyle(itemStyle);
  listView.ItemContainerTransitions(nullptr);

  if (is_virtual)
  {
    aux->isVirtual = true;

    auto dt = XamlReader::Load(hstring(
      LR"(<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ContentPresenter HorizontalContentAlignment='Stretch'/></DataTemplate>)")).as<DataTemplate>();
    listView.ItemTemplate(dt);

    winuiTableSetVirtualItems(aux, listView, num_lin);

    aux->containerContentChangingToken = listView.ContainerContentChanging(
      [ih](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
        if (args.InRecycleQueue())
          return;

        int lin = args.ItemIndex() + 1;
        winuiTablePopulateVirtualContainer(ih, lin, args.ItemContainer());
        winuiTableSetRowAutomationName(ih, lin, args.ItemContainer());
        if (iupTableCellsMode(ih))
          args.ItemContainer().UseSystemFocusVisuals(false);

        args.Handled(true);
      });
  }
  else
  {
    for (int i = 0; i < num_lin; i++)
    {
      Grid rowGrid = winuiTableCreateRowGrid(ih, num_col, aux->show_grid);
      listView.Items().Append(rowGrid);
    }

    aux->containerContentChangingToken = listView.ContainerContentChanging(
      [ih](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
        if (args.InRecycleQueue())
          return;

        winuiTableSetRowAutomationName(ih, args.ItemIndex() + 1, args.ItemContainer());
        if (iupTableCellsMode(ih))
          args.ItemContainer().UseSystemFocusVisuals(false);
      });
  }

  aux->selectionChangedToken = listView.SelectionChanged([ih](IInspectable const&, SelectionChangedEventArgs const&) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a || a->suppress_callbacks)
      return;

    ListView lv = winuiTableGetListView(ih);
    if (!lv) return;

    iupTableCallMultiSelectionCb(ih);

    int old_row = a->current_row;

    int row = lv.SelectedIndex() + 1;
    if (row > 0 && row != a->current_row && !iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
    {
      winuiTableClearFocusVisual(ih);
      a->current_row = row;
      if (iupAttribGetInt(ih, "_IUPWINUI_PRESS_LIN") == row && iupAttribGetInt(ih, "_IUPWINUI_PRESS_COL") > 0)
        a->current_col = iupAttribGetInt(ih, "_IUPWINUI_PRESS_COL");
      iupAttribSet(ih, "_IUPWINUI_PRESS_LIN", nullptr);
      iupAttribSet(ih, "_IUPWINUI_PRESS_COL", nullptr);
      if (a->current_col <= 0)
        a->current_col = 1;

      if (old_row > 0)
        winuiTableUpdateRowColors(ih, old_row);
      winuiTableUpdateRowColors(ih, row);

      winuiTableSetFocusVisual(ih, a->current_row, a->current_col);

      auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
      if (cb) cb(ih, a->current_row, a->current_col);
    }
  });

  aux->doubleTappedToken = listView.DoubleTapped([ih](IInspectable const&, DoubleTappedRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (a && a->click_ignored) return;

    auto source = args.OriginalSource().try_as<DependencyObject>();
    if (!source) return;

    int lin = 0, col = 0;
    winuiTableGetCellFromPoint(ih, source, &lin, &col);
    if (lin > 0 && col > 0)
      winuiTableStartEdit(ih, lin, col);
  });

  aux->keyDownToken = listView.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    winuiTableKeyDown(ih, args);
  });

  listView.Tapped([ih](IInspectable const&, TappedRoutedEventArgs const& args) {
    IupWinUITableAux* a = winuiTableGetAux(ih);
    if (!a || a->click_ignored) return;

    auto source = args.OriginalSource().try_as<DependencyObject>();
    if (!source) return;

    int lin = 0, col = 0;
    winuiTableGetCellFromPoint(ih, source, &lin, &col);

    if (lin > 0 && col > 0)
    {
      if (iupTableCellsMode(ih))
      {
        if (GetKeyState(VK_SHIFT) & 0x8000)
        {
          iupTableCellsExtendTo(ih, lin, col);
          return;
        }
        winuiTableCellsFocus(ih, lin, col);
      }
      else if (lin != a->current_row || col != a->current_col)
      {
        winuiTableClearFocusVisual(ih);
        a->current_row = lin;
        a->current_col = col;
        winuiTableSetFocusVisual(ih, lin, col);

        auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
        if (cb) cb(ih, lin, col);
      }
    }
  });

  aux->rightTappedToken = listView.RightTapped([ih](IInspectable const&, RightTappedRoutedEventArgs const& args) {
    IupWinUITableAux* ra = winuiTableGetAux(ih);
    if (ra && ra->click_ignored) return;

    auto source = args.OriginalSource().try_as<DependencyObject>();
    if (!source) return;

    int lin = 0, col = 0;
    winuiTableGetCellFromPoint(ih, source, &lin, &col);

    if (lin > 0 && col > 0)
    {
      IupWinUITableAux* a = winuiTableGetAux(ih);
      if (iupTableCellsMode(ih))
      {
        iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");
        winuiTableCellsFocus(ih, lin, col);
        iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", nullptr);
      }
      else
      {
        bool moved = a && (lin != a->current_row || col != a->current_col);
        if (moved)
        {
          winuiTableClearFocusVisual(ih);
          a->current_row = lin;
          a->current_col = col;
          winuiTableSetFocusVisual(ih, lin, col);
        }

        if (a && !iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE") && !iupTableRightClickKeepsSelection(ih, lin))
        {
          ListView lv = winuiTableGetListView(ih);
          a->suppress_callbacks = true;
          lv.SelectedIndex(lin - 1);
          a->suppress_callbacks = false;
          iupTableCallMultiSelectionCb(ih);
        }

        if (moved)
        {
          auto enter_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
          if (enter_cb)
            enter_cb(ih, lin, col);
        }
      }

      auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RIGHTCLICK_CB"));
      if (cb)
        cb(ih, lin, col);
    }
  });

  listView.AddHandler(UIElement::PointerPressedEvent(), winrt::box_value(PointerEventHandler([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    IupWinUITableAux* pa = winuiTableGetAux(ih);
    if ((pa && pa->click_ignored) || !args.GetCurrentPoint(nullptr).Properties().IsLeftButtonPressed())
      return;

    auto source = args.OriginalSource().try_as<DependencyObject>();
    int lin = 0, col = 0;
    if (source)
      winuiTableGetCellFromPoint(ih, source, &lin, &col);
    if (!iupTableCellsMode(ih))
    {
      iupAttribSetInt(ih, "_IUPWINUI_PRESS_LIN", lin);
      iupAttribSetInt(ih, "_IUPWINUI_PRESS_COL", col);
      return;
    }
    if (lin > 0 && col > 0)
    {
      if (!(GetKeyState(VK_SHIFT) & 0x8000))
        winuiTableCellsFocus(ih, lin, col);
      iupAttribSet(ih, "_IUPWINUI_CELLS_PRESS", "1");
      winuiTableGetListView(ih).CapturePointer(args.Pointer());
    }
  })), true);

  listView.AddHandler(UIElement::PointerMovedEvent(), winrt::box_value(PointerEventHandler([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    if (!iupAttribGet(ih, "_IUPWINUI_CELLS_PRESS"))
      return;

    auto point = args.GetCurrentPoint(nullptr);
    if (!point.Properties().IsLeftButtonPressed())
    {
      iupAttribSet(ih, "_IUPWINUI_CELLS_PRESS", nullptr);
      return;
    }

    iupAttribSet(ih, "_IUPWINUI_CELLS_PRESS", "2");
    winuiTableCellsExtendToPoint(ih, args);
  })), true);

  listView.AddHandler(UIElement::PointerReleasedEvent(), winrt::box_value(PointerEventHandler([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    if (!iupAttribGet(ih, "_IUPWINUI_CELLS_PRESS"))
      return;

    int dragged = iupAttribGetInt(ih, "_IUPWINUI_CELLS_PRESS") == 2;
    iupAttribSet(ih, "_IUPWINUI_CELLS_PRESS", nullptr);
    winuiTableGetListView(ih).ReleasePointerCapture(args.Pointer());
    if (dragged)
      winuiTableCellsExtendToPoint(ih, args);
  })), true);

  listView.PointerCaptureLost([ih](IInspectable const&, PointerRoutedEventArgs const&) {
    iupAttribSet(ih, "_IUPWINUI_CELLS_PRESS", nullptr);
  });

  aux->sizeChangedToken = listView.SizeChanged([ih](IInspectable const&, SizeChangedEventArgs const&) {
    winuiTableAdjustColumnWidths(ih);
  });

  aux->loadedToken = listView.Loaded([ih](IInspectable const&, RoutedEventArgs const&) {
    winuiTableAttachScrollViewer(ih);
  });

  if (ih->data->show_dragdrop && !aux->isVirtual)
  {
    listView.CanReorderItems(true);
    listView.CanDragItems(true);
    listView.AllowDrop(true);
    aux->itemsChangedToken = listView.Items().VectorChanged(
      [ih](Windows::Foundation::Collections::IObservableVector<IInspectable> const& sender,
           Windows::Foundation::Collections::IVectorChangedEventArgs const& args) {
        winuiTableOnItemsChanged(ih, sender, args);
      });
  }
  else
    listView.AllowDrop(false);

  void* headerPtr = nullptr;
  winrt::copy_to_abi(headerPanel, headerPtr);
  iupAttribSet(ih, "_IUPWINUI_TABLE_HEADER", static_cast<char*>(headerPtr));

  void* lvPtr = nullptr;
  winrt::copy_to_abi(listView, lvPtr);
  iupAttribSet(ih, "_IUPWINUI_TABLE_LISTVIEW", static_cast<char*>(lvPtr));

  Grid containerGrid;
  containerGrid.Background(SolidColorBrush(Microsoft::UI::Colors::Transparent()));

  RowDefinition headerRow;
  headerRow.Height(GridLengthHelper::Auto());
  containerGrid.RowDefinitions().Append(headerRow);

  RowDefinition dataRow;
  dataRow.Height(GridLength{1, GridUnitType::Star});
  containerGrid.RowDefinitions().Append(dataRow);

  Canvas headerHost;
  headerHost.Children().Append(headerPanel);
  Grid::SetRow(headerHost, 0);
  containerGrid.Children().Append(headerHost);

  Grid::SetRow(listView, 1);
  containerGrid.Children().Append(listView);

  auto gridVisual = ElementCompositionPreview::GetElementVisual(containerGrid);
  gridVisual.Clip(gridVisual.Compositor().CreateInsetClip());

  aux->gotFocusToken = listView.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) { iupwinuiFocusInOutEvent(ih, 1); });
  aux->lostFocusToken = listView.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) { iupwinuiFocusInOutEvent(ih, 0); });

  winuiStoreHandle(ih, containerGrid);
  winuiTableSetHeaderRowHeight(ih);

  iupwinuiAddToParent(ih);

  for (int i = 1; i <= num_col; i++)
  {
    char name[50];
    snprintf(name, sizeof(name), "TITLE%d", i);
    char* title = iupAttribGet(ih, name);
    if (title)
      iupdrvTableSetColTitle(ih, i, title);

    snprintf(name, sizeof(name), "RASTERWIDTH%d", i);
    char* rw = iupAttribGet(ih, name);
    if (!rw)
    {
      snprintf(name, sizeof(name), "WIDTH%d", i);
      rw = iupAttribGet(ih, name);
    }
    if (rw)
    {
      int width;
      if (iupStrToInt(rw, &width) && width > 0)
        iupdrvTableSetColWidth(ih, i, width);
    }

    snprintf(name, sizeof(name), "ALIGNMENT%d", i);
    char* align = iupAttribGet(ih, name);
    if (align)
      winuiTableSetAlignmentAttrib(ih, i, align);
  }

  char* focuscell = iupAttribGet(ih, "FOCUSCELL");
  if (focuscell)
  {
    int lin, col;
    if (iupStrToIntInt(focuscell, &lin, &col, ':') == 2)
      iupdrvTableSetFocusCell(ih, lin, col);
  }

  return IUP_NOERROR;
}

static void winuiTableUnMapMethod(Ihandle* ih)
{
  IupWinUITableAux* aux = winuiTableGetAux(ih);

  if (!aux)
  {
    iupwinuiRemoveFromParent(ih);
    winuiReleaseHandle<Grid>(ih);
    return;
  }

  if (aux->editing)
    winuiTableEndEdit(ih, false);

  ListView listView = winuiTableGetListView(ih);
  if (listView)
  {
    listView.SelectionChanged(aux->selectionChangedToken);
    listView.DoubleTapped(aux->doubleTappedToken);
    if (aux->rightTappedToken)
      listView.RightTapped(aux->rightTappedToken);
    listView.PreviewKeyDown(aux->keyDownToken);
    if (aux->gotFocusToken)
      listView.GotFocus(aux->gotFocusToken);
    if (aux->lostFocusToken)
      listView.LostFocus(aux->lostFocusToken);
    listView.SizeChanged(aux->sizeChangedToken);
    if (aux->loadedToken)
      listView.Loaded(aux->loadedToken);
    if (aux->scrollViewer)
    {
      aux->scrollViewer.ViewChanged(aux->viewChangedToken);
      aux->scrollViewer.ViewChanging(aux->viewChangingToken);
      aux->scrollViewer = nullptr;
    }
    if (aux->isVirtual)
      listView.ContainerContentChanging(aux->containerContentChangingToken);
    if (aux->itemsChangedToken)
      listView.Items().VectorChanged(aux->itemsChangedToken);
  }

  char* indicatorPtr = iupAttribGet(ih, "_IUPWINUI_TABLE_DRAG_INDICATOR");
  if (indicatorPtr)
  {
    IInspectable release{nullptr};
    winrt::attach_abi(release, indicatorPtr);
    iupAttribSet(ih, "_IUPWINUI_TABLE_DRAG_INDICATOR", nullptr);
  }

  char* headerPtr = iupAttribGet(ih, "_IUPWINUI_TABLE_HEADER");
  if (headerPtr)
  {
    IInspectable release{nullptr};
    winrt::attach_abi(release, headerPtr);
    iupAttribSet(ih, "_IUPWINUI_TABLE_HEADER", nullptr);
  }

  if (aux->cell_values)
  {
    for (int i = 0; i < ih->data->num_lin; i++)
    {
      if (aux->cell_values[i])
      {
        for (int j = 0; j < ih->data->num_col; j++)
          winuiTableFreeCell(&aux->cell_values[i][j]);
        free(aux->cell_values[i]);
      }
    }
    free(aux->cell_values);
  }

  if (aux->col_titles)
  {
    for (int i = 0; i < ih->data->num_col; i++)
    {
      if (aux->col_titles[i])
        free(aux->col_titles[i]);
    }
    free(aux->col_titles);
  }

  if (aux->col_widths)
    free(aux->col_widths);
  if (aux->col_width_set)
    free(aux->col_width_set);

  char* lvPtr = iupAttribGet(ih, "_IUPWINUI_TABLE_LISTVIEW");
  if (lvPtr)
  {
    IInspectable obj{nullptr};
    winrt::attach_abi(obj, lvPtr);
    iupAttribSet(ih, "_IUPWINUI_TABLE_LISTVIEW", nullptr);
  }

  winuiFreeAux<IupWinUITableAux>(ih, IUPWINUI_TABLE_AUX);

  iupwinuiRemoveFromParent(ih);

  winuiReleaseHandle<Grid>(ih);
}

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

static int winuiTableSetDragSourceAttrib(Ihandle* ih, const char* value)
{
  ListView listView = winuiTableGetListView(ih);
  auto* aux = winuiGetAux<IupWinUITableAux>(ih, IUPWINUI_TABLE_AUX);

  if (!listView || !aux)
    return 1;

  if (aux->dragItemsStartingToken)
  {
    listView.DragItemsStarting(aux->dragItemsStartingToken);
    aux->dragItemsStartingToken = {};
  }
  if (aux->dragItemsCompletedToken)
  {
    listView.DragItemsCompleted(aux->dragItemsCompletedToken);
    aux->dragItemsCompletedToken = {};
  }

  if (!iupStrBoolean(value))
    return 1;

  listView.CanDragItems(true);

  /* ListView detects the drag itself, the shared UIElement::DragStarting never fires */
  aux->dragItemsStartingToken = listView.DragItemsStarting([ih](IInspectable const&, DragItemsStartingEventArgs const& e) {
    char* drag_types = iupAttribGet(ih, "DRAGTYPES");
    if (!drag_types)
      return;

    uint32_t index, selected_index;
    ListView lv = winuiTableGetListView(ih);
    IupWinUITableAux* tableAux = winuiTableGetAux(ih);
    if (lv && tableAux && e.Items().Size() > 0 && lv.Items().IndexOf(e.Items().GetAt(0), index) &&
        static_cast<int>(index) + 1 != tableAux->current_row)
    {
      int lin = static_cast<int>(index) + 1;
      int col = tableAux->current_col > 0 ? tableAux->current_col : 1;
      if (lv.SelectedItems().IndexOf(e.Items().GetAt(0), selected_index))
      {
        winuiTableClearFocusVisual(ih);
        tableAux->current_row = lin;
        tableAux->current_col = col;
        winuiTableSetFocusVisual(ih, lin, col);
      }
      else
        iupdrvTableSetFocusCell(ih, lin, col);
    }

    auto dragbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "DRAGBEGIN_CB"));
    if (dragbegin_cb)
    {
      int x, y;
      iupdrvGetCursorPos(&x, &y);
      iupdrvAddScreenOffset(&x, &y, 1);
      iupdrvScreenToClient(ih, &x, &y);
      if (dragbegin_cb(ih, x, y) == IUP_IGNORE)
      {
        e.Cancel(true);
        return;
      }
    }

    IFns datasize_cb = reinterpret_cast<IFns>(IupGetCallback(ih, "DRAGDATASIZE_CB"));
    auto dragdata_cb = reinterpret_cast<IFnsVi>(IupGetCallback(ih, "DRAGDATA_CB"));

    if (datasize_cb && dragdata_cb)
    {
      int size = datasize_cb(ih, drag_types);
      if (size > 0)
      {
        void* data = malloc(size);
        if (data)
        {
          dragdata_cb(ih, drag_types, data, size);
          winuiDragSetInProcessData(drag_types, data, size);
          e.Data().SetText(iupwinuiStringToHString(drag_types));
        }
      }
    }

    if (iupAttribGetBoolean(ih, "DRAGSOURCEMOVE"))
      e.Data().RequestedOperation(DataPackageOperation::Move | DataPackageOperation::Copy);
    else
      e.Data().RequestedOperation(DataPackageOperation::Copy);
  });

  aux->dragItemsCompletedToken = listView.DragItemsCompleted([ih](ListViewBase const&, DragItemsCompletedEventArgs const& e) {
    IFni dragend_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "DRAGEND_CB"));
    if (dragend_cb)
    {
      int del = -1;
      if (e.DropResult() == DataPackageOperation::Move)
        del = 1;
      else if (e.DropResult() == DataPackageOperation::Copy)
        del = 0;
      dragend_cb(ih, del);
    }
    winuiDragDataCleanup();
  });

  return 1;
}

extern "C" IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  (void)col;

  if (lin > 0)
  {
    winuiTableUpdateRowColors(ih, lin);
    return;
  }

  for (int i = 1; i <= ih->data->num_lin; i++)
    winuiTableUpdateRowColors(ih, i);
}

extern "C" IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = winuiTableMapMethod;
  ic->UnMap = winuiTableUnMapMethod;
  ic->LayoutUpdate = winuiTableLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "SIZE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NOT_MAPPED);

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", nullptr, winuiTableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", nullptr, winuiTableSetAllowReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", nullptr, winuiTableSetUserResizeAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ACTIVE", nullptr, winuiTableSetActiveAttrib);

  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "ALIGNMENT", nullptr, static_cast<IattribSetIdFunc>(winuiTableSetAlignmentAttrib), IUPAF_NO_INHERIT);

  iupClassRegisterReplaceAttribFunc(ic, "DRAGSOURCE", nullptr, winuiTableSetDragSourceAttrib);
}
