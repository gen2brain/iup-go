/** \file
 * \brief WinUI Driver - List Control
 *
 * Uses ListBox for plain lists, ComboBox for dropdown mode,
 * and Grid+TextBox+ListBox for editbox mode.
 *
 * See Copyright Notice in "iup.h"
 */

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cwctype>
#include <vector>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_mask.h"
#include "iup_image.h"
#include "iup_list.h"
#include "iup_focus.h"
#include "iup_classbase.h"
#include "iup_key.h"
}

#include "iupwinui_drv.h"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Input;
using namespace Windows::Foundation;
using namespace Windows::UI::Text;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Windows::ApplicationModel::DataTransfer;
using namespace Microsoft::UI::Input;


/****************************************************************************
 * Manual Drag Gesture Tracking for ListBox
 *
 * ListBox captures the pointer for selection, so UIElement never detects the
 * drag gesture and DragStarting never fires.
 ****************************************************************************/

static ListBoxItem s_listDragItem{nullptr};
static PointerPoint s_listDragPointerPoint{nullptr};
static float s_listDragStartX = 0;
static float s_listDragStartY = 0;

static void winuiListClearDragTracking()
{
  s_listDragItem = nullptr;
  s_listDragPointerPoint = nullptr;
  s_listDragStartX = 0;
  s_listDragStartY = 0;
}


static TextBox winuiListFindEditableTextBox(DependencyObject parent)
{
  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    auto child = VisualTreeHelper::GetChild(parent, i);
    auto fe = child.try_as<FrameworkElement>();
    if (fe && fe.Name() == L"EditableText")
    {
      auto tb = child.try_as<TextBox>();
      if (tb)
        return tb;
    }
    auto result = winuiListFindEditableTextBox(child);
    if (result)
      return result;
  }
  return nullptr;
}

static bool winuiListRemoveDeleteButton(DependencyObject parent)
{
  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    auto child = VisualTreeHelper::GetChild(parent, i);
    auto fe = child.try_as<FrameworkElement>();
    if (fe && fe.Name() == L"DeleteButton")
    {
      auto panel = parent.try_as<Panel>();
      if (panel)
      {
        auto uiElem = child.try_as<UIElement>();
        if (uiElem)
        {
          uint32_t index;
          if (panel.Children().IndexOf(uiElem, index))
          {
            panel.Children().RemoveAt(index);
            return true;
          }
        }
      }
      return false;
    }
    if (winuiListRemoveDeleteButton(child))
      return true;
  }
  return false;
}

static void winuiListUpdateTextBlockFont(Ihandle* ih, TextBlock tb)
{
  iupwinuiUpdateTextBlockFont(ih, tb);
}

static ListBox winuiListGetListBox(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isDropdown || aux->isVirtual)
    return nullptr;

  if (aux->hasEditbox)
  {
    char* ptr = iupAttribGet(ih, "_IUPWINUI_LISTBOX");
    if (ptr)
    {
      IInspectable obj{nullptr};
      winrt::copy_from_abi(obj, ptr);
      return obj.try_as<ListBox>();
    }
    return nullptr;
  }

  return winuiGetHandle<ListBox>(ih);
}

static ListView winuiListGetListView(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || !aux->isVirtual)
    return nullptr;

  return winuiGetHandle<ListView>(ih);
}

static char* winuiListGetScrollVisibleAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isDropdown)
    return nullptr;

  if (aux->isVirtual)
    return iupwinuiScrollViewerVisible(iupwinuiFindScrollViewer(winuiListGetListView(ih)));

  return iupwinuiScrollViewerVisible(iupwinuiFindScrollViewer(winuiListGetListBox(ih)));
}

static TextBox winuiListGetTextBox(Ihandle* ih)
{
  char* ptr = iupAttribGet(ih, "_IUPWINUI_TEXTBOX");
  if (ptr)
  {
    IInspectable obj{nullptr};
    winrt::copy_from_abi(obj, ptr);
    return obj.try_as<TextBox>();
  }
  return nullptr;
}

static void winuiListStoreTextBox(Ihandle* ih, TextBox const& tb)
{
  void* ptr = nullptr;
  winrt::copy_to_abi(tb, ptr);
  iupAttribSet(ih, "_IUPWINUI_TEXTBOX", static_cast<char*>(ptr));
}

static void winuiListReleaseTextBoxAttrib(Ihandle* ih)
{
  void* ptr = reinterpret_cast<void*>(iupAttribGet(ih, "_IUPWINUI_TEXTBOX"));
  if (ptr) { IInspectable obj{nullptr}; winrt::attach_abi(obj, ptr); }
  iupAttribSet(ih, "_IUPWINUI_TEXTBOX", nullptr);
}

static hstring winuiListApplyFilter(const char* filter, hstring const& text)
{
  if (!filter)
    return text;

  std::wstring ws(text.c_str(), text.size());
  if (iupStrEqualNoCase(filter, "LOWERCASE"))
  {
    for (auto& c : ws) c = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c)));
  }
  else if (iupStrEqualNoCase(filter, "UPPERCASE"))
  {
    for (auto& c : ws) c = static_cast<wchar_t>(std::towupper(static_cast<wint_t>(c)));
  }
  else if (iupStrEqualNoCase(filter, "NUMBER"))
  {
    std::wstring digits;
    digits.reserve(ws.size());
    for (auto c : ws) { if (c >= L'0' && c <= L'9') digits.push_back(c); }
    ws.swap(digits);
  }
  return hstring(std::wstring_view(ws));
}

static hstring winuiListGetItemText(IInspectable const& content)
{
  if (!content)
    return hstring{};

  if (auto control = content.try_as<ContentControl>())
    return winuiListGetItemText(control.Content());

  TextBlock tb = content.try_as<TextBlock>();
  if (tb)
    return tb.Text();

  StackPanel sp = content.try_as<StackPanel>();
  if (sp)
  {
    for (uint32_t i = 0; i < sp.Children().Size(); i++)
    {
      tb = sp.Children().GetAt(i).try_as<TextBlock>();
      if (tb)
        return tb.Text();
    }
    return hstring{};
  }

  return unbox_value_or<hstring>(content, hstring{});
}

static void winuiListGetScaledImageSize(Ihandle* ih, void* imghandle, int* w, int* h)
{
  int img_w = 0, img_h = 0;
  iupdrvImageGetInfo(imghandle, &img_w, &img_h, nullptr);

  *w = img_w;
  *h = img_h;

  if (ih->data->fit_image && img_h > 0)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, nullptr, &charheight);
    int available_height = charheight + 2 * ih->data->spacing;

    if (img_h > available_height)
    {
      *w = (img_w * available_height) / img_h;
      *h = available_height;
    }
  }
}

static void winuiListSetItemImage(Ihandle* ih, ListBoxItem const& item, void* imghandle)
{
  hstring text;
  auto content = item.Content();
  if (content)
    text = winuiListGetItemText(content);

  if (!imghandle)
  {
    TextBlock plainTb;
    plainTb.Text(text);
    winuiListUpdateTextBlockFont(ih, plainTb);
    item.Content(plainTb);
    item.Tag(nullptr);
    return;
  }

  WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
  if (!bitmap)
    return;

  int draw_w, draw_h;
  winuiListGetScaledImageSize(ih, imghandle, &draw_w, &draw_h);

  StackPanel existingSp = content ? content.try_as<StackPanel>() : nullptr;
  if (existingSp)
  {
    for (uint32_t i = 0; i < existingSp.Children().Size(); i++)
    {
      Image img = existingSp.Children().GetAt(i).try_as<Image>();
      if (img)
      {
        img.Source(bitmap);
        winuiImageSetPixelSize(ih, img, draw_w, draw_h);
        item.Tag(box_value(static_cast<int64_t>(reinterpret_cast<intptr_t>(imghandle))));
        return;
      }
    }
  }

  StackPanel sp;
  sp.Orientation(Orientation::Horizontal);

  Image img;
  img.Source(bitmap);
  winuiImageSetPixelSize(ih, img, draw_w, draw_h);
  img.VerticalAlignment(VerticalAlignment::Center);
  sp.Children().Append(img);

  TextBlock tb;
  tb.Text(text);
  tb.Margin(ThicknessHelper::FromLengths(4, 0, 0, 0));
  tb.VerticalAlignment(VerticalAlignment::Center);
  winuiListUpdateTextBlockFont(ih, tb);
  sp.Children().Append(tb);

  item.Content(sp);
  item.Tag(box_value(static_cast<int64_t>(reinterpret_cast<intptr_t>(imghandle))));
}

static void winuiListSetComboItemImage(Ihandle* ih, ComboBox const& comboBox, int pos, void* imghandle)
{
  auto currentItem = comboBox.Items().GetAt(pos);
  hstring text = winuiListGetItemText(currentItem);

  if (!imghandle)
  {
    comboBox.Items().SetAt(pos, box_value(text));
    return;
  }

  WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
  if (!bitmap)
    return;

  int draw_w, draw_h;
  winuiListGetScaledImageSize(ih, imghandle, &draw_w, &draw_h);

  StackPanel existingSp = currentItem.try_as<StackPanel>();
  if (existingSp)
  {
    for (uint32_t i = 0; i < existingSp.Children().Size(); i++)
    {
      Image img = existingSp.Children().GetAt(i).try_as<Image>();
      if (img)
      {
        img.Source(bitmap);
        winuiImageSetPixelSize(ih, img, draw_w, draw_h);
        existingSp.Tag(box_value(static_cast<int64_t>(reinterpret_cast<intptr_t>(imghandle))));
        return;
      }
    }
  }

  StackPanel sp;
  sp.Orientation(Orientation::Horizontal);

  Image img;
  img.Source(bitmap);
  winuiImageSetPixelSize(ih, img, draw_w, draw_h);
  img.VerticalAlignment(VerticalAlignment::Center);
  sp.Children().Append(img);

  TextBlock tb;
  tb.Text(text);
  tb.Margin(ThicknessHelper::FromLengths(4, 0, 0, 0));
  tb.VerticalAlignment(VerticalAlignment::Center);
  sp.Children().Append(tb);

  sp.Tag(box_value(static_cast<int64_t>(reinterpret_cast<intptr_t>(imghandle))));

  comboBox.Items().SetAt(pos, sp);
}

static void winuiListCallAction(Ihandle* ih, int pos)
{
  if (iupAttribGet(ih, "_IUPLIST_IGNORE_ACTION"))
    return;

  auto cb = reinterpret_cast<IFnsii>(IupGetCallback(ih, "ACTION"));
  if (cb)
    iupListSingleCallActionCb(ih, cb, pos);
}

static void winuiListSelectionChanged(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return;

  if (iupAttribGet(ih, "_IUPLIST_IGNORE_ACTION"))
    return;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    int pos = comboBox ? comboBox.SelectedIndex() + 1 : 0;
    if (pos <= 0)
      return;
    winuiListCallAction(ih, pos);
    if (aux->hasEditbox)
      return;
  }
  else if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView)
    {
      int pos = listView.SelectedIndex() + 1;
      if (pos > 0)
        winuiListCallAction(ih, pos);
    }
  }
  else if (!aux->isMultiple)
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      int pos = listBox.SelectedIndex() + 1;
      if (pos > 0)
      {
        if (aux->hasEditbox)
        {
          auto listItem = listBox.Items().GetAt(pos - 1).try_as<ListBoxItem>();
          if (listItem)
          {
            auto content = listItem.Content();
            if (content)
            {
              hstring text = winuiListGetItemText(content);
              TextBox tb = winuiListGetTextBox(ih);
              if (tb)
              {
                iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", "1");
                tb.Text(text);
                iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", nullptr);
              }
            }
          }
        }
        winuiListCallAction(ih, pos);
      }
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      auto cb = reinterpret_cast<IFnsii>(IupGetCallback(ih, "ACTION"));
      IFns multi_cb = reinterpret_cast<IFns>(IupGetCallback(ih, "MULTISELECT_CB"));

      if (cb || multi_cb)
      {
        auto selectedItems = listBox.SelectedItems();
        int sel_count = static_cast<int>(selectedItems.Size());

        {
          int* pos_array = static_cast<int*>(malloc((sel_count > 0 ? sel_count : 1) * sizeof(int)));
          if (pos_array)
          {
            for (int i = 0; i < sel_count; i++)
            {
              auto item = selectedItems.GetAt(i);
              uint32_t index;
              if (listBox.Items().IndexOf(item, index))
                pos_array[i] = static_cast<int>(index);
              else
                pos_array[i] = 0;
            }
            iupListMultipleCallActionCb(ih, cb, multi_cb, pos_array, sel_count);
            free(pos_array);
          }
        }
      }
    }
  }

  iupBaseCallValueChangedCb(ih);
}

static void winuiListDropDownOpened(Ihandle* ih, int state)
{
  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "DROPDOWN_CB"));
  if (cb)
    cb(ih, state);
}

static void winuiListDoubleTapped(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isDropdown)
    return;

  int pos = -1;

  if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView)
      pos = listView.SelectedIndex();
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
      pos = listBox.SelectedIndex();
  }

  if (pos >= 0)
  {
    auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "DBLCLICK_CB"));
    if (cb)
      iupListSingleCallDblClickCb(ih, cb, pos + 1);
  }
}

static char* winuiListGetValueAttrib(Ihandle* ih);

static int winuiListSetValueAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return 0;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
    {
      int dummy;
      if (aux->hasEditbox && value && !iupStrToInt(value, &dummy))
      {
        hstring text = iupwinuiStringToHString(value);

        int match = -1;
        uint32_t count = comboBox.Items().Size();
        for (uint32_t i = 0; i < count; i++)
        {
          if (unbox_value_or<hstring>(comboBox.Items().GetAt(i), hstring{}) == text)
          {
            match = static_cast<int>(i);
            break;
          }
        }

        if (match >= 0)
        {
          iupAttribSet(ih, "_IUPWINUI_PENDING_EDIT_TEXT", nullptr);
          comboBox.SelectedIndex(match);
        }
        else
        {
          comboBox.SelectedIndex(-1);
          TextBox editBox = winuiListGetTextBox(ih);
          if (editBox)
          {
            iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", "1");
            editBox.Text(text);
            iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", nullptr);
          }
          else
          {
            comboBox.Text(text);
            iupAttribSetStr(ih, "_IUPWINUI_PENDING_EDIT_TEXT", value);
          }
        }
      }
      else
      {
        int pos = 0;
        if (iupStrToInt(value, &pos) && pos > 0 && pos <= static_cast<int>(comboBox.Items().Size()))
        {
          comboBox.SelectedIndex(pos - 1);
          iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos);
        }
        else
        {
          comboBox.SelectedIndex(-1);
          iupAttribSet(ih, "_IUPLIST_OLDVALUE", nullptr);
        }
      }
    }
  }
  else if (aux->hasEditbox)
  {
    TextBox tb = winuiListGetTextBox(ih);
    if (tb)
    {
      if (!value) value = "";
      tb.Text(iupwinuiStringToHString(value));
    }
  }
  else if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView)
    {
      int pos = 0;
      if (iupStrToInt(value, &pos) && pos > 0 && pos <= static_cast<int>(listView.Items().Size()))
      {
        listView.SelectedIndex(pos - 1);
        iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos);
      }
      else
      {
        listView.SelectedIndex(-1);
        iupAttribSet(ih, "_IUPLIST_OLDVALUE", nullptr);
      }
    }
  }
  else if (!aux->isMultiple)
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      int pos = 0;
      if (iupStrToInt(value, &pos) && pos > 0 && pos <= static_cast<int>(listBox.Items().Size()))
      {
        listBox.SelectedIndex(pos - 1);
        iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos);
      }
      else
      {
        listBox.SelectedIndex(-1);
        iupAttribSet(ih, "_IUPLIST_OLDVALUE", nullptr);
      }
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      listBox.SelectedItems().Clear();

      if (value)
      {
        int len = static_cast<int>(strlen(value));
        int count = static_cast<int>(listBox.Items().Size());
        for (int i = 0; i < len && i < count; i++)
        {
          if (value[i] == '+')
            listBox.SelectedItems().Append(listBox.Items().GetAt(i));
        }
      }
      iupAttribSetStr(ih, "_IUPLIST_OLDVALUE", winuiListGetValueAttrib(ih));
    }
  }

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", nullptr);
  return 0;
}

static char* winuiListGetValueAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return nullptr;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
    {
      if (aux->hasEditbox)
      {
        hstring text = comboBox.Text();
        if (!text.empty())
          return iupwinuiHStringToString(text);

        int pos = comboBox.SelectedIndex();
        if (pos >= 0)
          return iupwinuiHStringToString(unbox_value_or<hstring>(comboBox.Items().GetAt(pos), hstring{}));
      }
      else
      {
        int pos = comboBox.SelectedIndex();
        return iupStrReturnInt(pos >= 0 ? pos + 1 : 0);
      }
    }
  }
  else if (aux->hasEditbox)
  {
    TextBox tb = winuiListGetTextBox(ih);
    if (tb)
    {
      hstring text = tb.Text();
      if (!text.empty())
        return iupwinuiHStringToString(text);
    }

    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      int pos = listBox.SelectedIndex();
      if (pos >= 0)
        return iupStrReturnInt(pos + 1);
    }
  }
  else if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView)
    {
      int pos = listView.SelectedIndex();
      if (pos >= 0)
        return iupStrReturnInt(pos + 1);
    }
  }
  else if (!aux->isMultiple)
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      int pos = listBox.SelectedIndex();
      if (pos >= 0)
        return iupStrReturnInt(pos + 1);
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      int count = static_cast<int>(listBox.Items().Size());
      char* str = iupStrGetMemory(count + 1);

      for (int i = 0; i < count; i++)
      {
        auto item = listBox.Items().GetAt(i);
        bool selected = false;
        auto selectedItems = listBox.SelectedItems();
        for (uint32_t j = 0; j < selectedItems.Size(); j++)
        {
          if (selectedItems.GetAt(j) == item)
          {
            selected = true;
            break;
          }
        }
        str[i] = selected ? '+' : '-';
      }
      str[count] = 0;
      return str;
    }
  }

  return nullptr;
}

static char* winuiListGetIdValueAttrib(Ihandle* ih, int pos)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return nullptr;

  if (aux->isVirtual)
    return iupListGetItemValueCb(ih, pos);

  pos--;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox && pos >= 0 && static_cast<uint32_t>(pos) < comboBox.Items().Size())
    {
      auto item = comboBox.Items().GetAt(pos);
      hstring text = winuiListGetItemText(item);
      return iupwinuiHStringToString(text);
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && pos >= 0 && static_cast<uint32_t>(pos) < listBox.Items().Size())
    {
      auto listItem = listBox.Items().GetAt(pos).try_as<ListBoxItem>();
      if (listItem)
      {
        auto content = listItem.Content();
        if (content)
        {
          hstring text = winuiListGetItemText(content);
          return iupwinuiHStringToString(text);
        }
      }
    }
  }

  return nullptr;
}

static int winuiListSetShowDropdownAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || !aux->isDropdown)
    return 0;

  auto comboBox = winuiGetHandle<ComboBox>(ih);
  if (comboBox)
  {
    comboBox.IsDropDownOpen(iupStrBoolean(value));
  }

  return 0;
}

static int winuiListSetTopItemAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isDropdown)
    return 0;

  int pos = 0;
  if (!iupStrToInt(value, &pos) || pos <= 0)
    return 0;

  if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView && pos <= static_cast<int>(listView.Items().Size()))
      listView.ScrollIntoView(listView.Items().GetAt(pos - 1));
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && pos <= static_cast<int>(listBox.Items().Size()))
      listBox.ScrollIntoView(listBox.Items().GetAt(pos - 1));
  }

  return 0;
}

/****************************************************************************
 * ListBox Per-Item Drag Support
 *
 * ListView in virtual mode uses CanDragItems and DragItemsStarting instead.
 ****************************************************************************/

static void winuiListSetItemDragSource(Ihandle* ih, ListBoxItem const& item)
{
  item.DragStarting([ih](UIElement const& sender, DragStartingEventArgs const& e) {
    ListBoxItem lbi = sender.try_as<ListBoxItem>();
    ListBox listBox = winuiListGetListBox(ih);
    if (lbi && listBox && !lbi.IsSelected())
    {
      if (ih->data->is_multiple)
        listBox.SelectedItems().Clear();
      lbi.IsSelected(true);
    }

    auto dragbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "DRAGBEGIN_CB"));
    if (dragbegin_cb)
    {
      double scale = iupwinuiGetScale(ih);
      auto pos = e.GetPosition(listBox);
      int ret = dragbegin_cb(ih, static_cast<int>(pos.X * scale), static_cast<int>(pos.Y * scale));
      if (ret == IUP_IGNORE)
      {
        e.Cancel(true);
        return;
      }
    }

    IFns datasize_cb = reinterpret_cast<IFns>(IupGetCallback(ih, "DRAGDATASIZE_CB"));
    auto dragdata_cb = reinterpret_cast<IFnsVi>(IupGetCallback(ih, "DRAGDATA_CB"));
    char* drag_types = iupAttribGet(ih, "DRAGTYPES");

    if (drag_types && datasize_cb && dragdata_cb)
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

    char* move = iupAttribGet(ih, "DRAGSOURCEMOVE");
    if (iupStrBoolean(move))
      e.Data().RequestedOperation(DataPackageOperation::Move | DataPackageOperation::Copy);
    else
      e.Data().RequestedOperation(DataPackageOperation::Copy);
  });

  item.DropCompleted([ih](UIElement const&, DropCompletedEventArgs const& e) {
    IFni dragend_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "DRAGEND_CB"));
    if (dragend_cb)
    {
      int del = (e.DropResult() == DataPackageOperation::Move) ? 1 : ((e.DropResult() == DataPackageOperation::Copy) ? 0 : -1);
      dragend_cb(ih, del);
    }
    winuiDragDataCleanup();
  });
}

static void winuiListSetItemShowDragDrop(Ihandle* ih, ListBoxItem const& item)
{
  item.DragStarting([ih](UIElement const& sender, DragStartingEventArgs const& e) {
    ListBox listBox = winuiListGetListBox(ih);
    if (!listBox)
    {
      e.Cancel(true);
      return;
    }

    auto lbi = sender.try_as<ListBoxItem>();
    uint32_t index;
    if (!lbi || !listBox.Items().IndexOf(lbi, index))
    {
      e.Cancel(true);
      return;
    }

    iupAttribSetInt(ih, "_IUPLIST_DRAGITEM", static_cast<int>(index));
    e.Data().SetText(L"");
    e.Data().RequestedOperation(DataPackageOperation::Move);
  });
}

static int winuiListSetSpacingAttrib(Ihandle* ih, const char* value)
{
  if (!iupStrToInt(value, &ih->data->spacing))
    ih->data->spacing = 0;

  if (ih->handle && !ih->data->is_dropdown)
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      double sp = ih->data->spacing / iupwinuiGetScale(ih);
      auto items = listBox.Items();
      uint32_t n = items.Size();
      for (uint32_t i = 0; i < n; i++)
      {
        ListBoxItem item = items.GetAt(i).try_as<ListBoxItem>();
        if (item)
          item.Padding(ThicknessHelper::FromLengths(4 + sp, 2 + sp, 4 + sp, 2 + sp));
      }
    }
  }
  return 1;
}

static ListBoxItem winuiListCreateItem(Ihandle* ih, const char* value)
{
  ListBoxItem item;

  TextBlock tb;
  tb.Text(iupwinuiStringToHString(value));
  winuiListUpdateTextBlockFont(ih, tb);
  item.Content(tb);

  double sp = ih->data->spacing / iupwinuiGetScale(ih);
  item.Padding(ThicknessHelper::FromLengths(4 + sp, 2 + sp, 4 + sp, 2 + sp));
  item.MinHeight(0);
  item.MinWidth(0);

  if (iupStrBoolean(iupAttribGet(ih, "DRAGSOURCE")) || iupAttribGet(ih, "_IUPWINUI_LIST_ITEMDRAG"))
  {
    winuiListSetItemDragSource(ih, item);
    iupAttribSet(ih, "_IUPWINUI_LIST_ITEMDRAG", "1");
  }
  else if (ih->data->show_dragdrop)
    winuiListSetItemShowDragDrop(ih, item);

  return item;
}

static int winuiListSetImageAttrib(Ihandle* ih, int id, const char* value)
{
  int pos = iupListGetPosAttrib(ih, id);
  if (!ih->data->show_image || pos < 0)
    return 1;

  void* imghandle = nullptr;
  if (value)
    imghandle = iupImageGetImage(value, ih, 0, nullptr);

  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return 1;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox && pos >= 0 && static_cast<uint32_t>(pos) < comboBox.Items().Size())
      winuiListSetComboItemImage(ih, comboBox, pos, imghandle);
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && pos >= 0 && static_cast<uint32_t>(pos) < listBox.Items().Size())
    {
      auto listItem = listBox.Items().GetAt(pos).try_as<ListBoxItem>();
      if (listItem)
        winuiListSetItemImage(ih, listItem, imghandle);
    }
  }

  return 1;
}

static char* winuiListGetImageNativeHandleAttrib(Ihandle* ih, int id)
{
  int pos = iupListGetPosAttrib(ih, id);
  return static_cast<char*>(iupdrvListGetImageHandle(ih, pos));
}

static int winuiListConvertXYToPos(Ihandle* ih, int x, int y)
{
  ListBox listBox = winuiListGetListBox(ih);
  if (!listBox)
    return -1;

  double scale = iupwinuiGetScale(ih);
  Point pt = listBox.TransformToVisual(nullptr).TransformPoint(Point{static_cast<float>(x / scale), static_cast<float>(y / scale)});
  auto elements = Media::VisualTreeHelper::FindElementsInHostCoordinates(pt, listBox);

  for (auto const& elem : elements)
  {
    auto lbi = elem.try_as<ListBoxItem>();
    if (lbi)
    {
      uint32_t index = 0;
      if (listBox.Items().IndexOf(lbi, index))
        return static_cast<int>(index + 1);
    }
  }

  return -1;
}

static int winuiListHitTestItem(ListBox const& listBox, Point hostPt)
{
  auto elements = VisualTreeHelper::FindElementsInHostCoordinates(hostPt, listBox);
  for (auto const& elem : elements)
  {
    auto lbi = elem.try_as<ListBoxItem>();
    if (lbi)
    {
      uint32_t index = 0;
      if (listBox.Items().IndexOf(lbi, index))
        return static_cast<int>(index);
    }
  }
  return -1;
}

static void winuiListSetupDragTracking(Ihandle* ih, ListBox const& listBox)
{
  if (iupAttribGet(ih, "_IUPWINUI_LIST_DRAGTRACKING"))
    return;
  iupAttribSet(ih, "_IUPWINUI_LIST_DRAGTRACKING", "1");

  listBox.AddHandler(UIElement::PointerPressedEvent(), winrt::box_value(
    PointerEventHandler([ih](IInspectable const& sender, PointerRoutedEventArgs const& e) {
      if (!iupAttribGetBoolean(ih, "DRAGSOURCE") && !ih->data->show_dragdrop)
        return;

      ListBox listBox = sender.as<ListBox>();

      auto hostPt = e.GetCurrentPoint(nullptr);
      Point pt{hostPt.Position().X, hostPt.Position().Y};
      auto elements = VisualTreeHelper::FindElementsInHostCoordinates(pt, listBox);
      for (auto const& elem : elements)
      {
        auto lbi = elem.try_as<ListBoxItem>();
        if (lbi)
        {
          lbi.CanDrag(false);
          s_listDragItem = lbi;
          s_listDragPointerPoint = e.GetCurrentPoint(lbi);
          s_listDragStartX = hostPt.Position().X;
          s_listDragStartY = hostPt.Position().Y;
          return;
        }
      }
    })), true);

  listBox.AddHandler(UIElement::PointerMovedEvent(), winrt::box_value(
    PointerEventHandler([](IInspectable const&, PointerRoutedEventArgs const& e) {
      if (!s_listDragItem)
        return;

      auto pt = e.GetCurrentPoint(nullptr);
      float dx = pt.Position().X - s_listDragStartX;
      float dy = pt.Position().Y - s_listDragStartY;
      if (dx * dx + dy * dy > 16)
      {
        auto item = s_listDragItem;
        auto pointerPoint = s_listDragPointerPoint;
        winuiListClearDragTracking();
        item.CanDrag(true);
        item.StartDragAsync(pointerPoint);
      }
    })), true);

  listBox.AddHandler(UIElement::PointerReleasedEvent(), winrt::box_value(
    PointerEventHandler([](IInspectable const&, PointerRoutedEventArgs const&) {
      winuiListClearDragTracking();
    })), true);
}

static void winuiListEnableDragDrop(Ihandle* ih)
{
  ListBox listBox = winuiListGetListBox(ih);
  if (!listBox)
    return;

  listBox.AllowDrop(true);

  for (uint32_t i = 0; i < listBox.Items().Size(); i++)
  {
    auto item = listBox.Items().GetAt(i).try_as<ListBoxItem>();
    if (item)
      winuiListSetItemShowDragDrop(ih, item);
  }

  winuiListSetupDragTracking(ih, listBox);

  listBox.DragOver([ih](IInspectable const&, DragEventArgs const& e) {
    if (iupAttribGet(ih, "_IUPLIST_DRAGITEM"))
      e.AcceptedOperation(DataPackageOperation::Move);
  });

  listBox.Drop([ih](IInspectable const& sender, DragEventArgs const& e) {
    if (!iupAttribGet(ih, "_IUPLIST_DRAGITEM"))
      return;

    ListBox listBox = sender.as<ListBox>();

    int idDrag = iupAttribGetInt(ih, "_IUPLIST_DRAGITEM");
    int idDrop = winuiListHitTestItem(listBox, e.GetPosition(nullptr));
    int is_ctrl;

    if (iupListCallDragDropCb(ih, idDrag, idDrop, &is_ctrl) == IUP_CONTINUE)
    {
      int count = iupdrvListGetCount(ih);

      auto dragItem = listBox.Items().GetAt(idDrag).try_as<ListBoxItem>();
      hstring text;
      if (dragItem)
        text = winuiListGetItemText(dragItem.Content());

      char* ctext = iupwinuiHStringToString(text);

      if (idDrop >= 0 && idDrop < count)
      {
        iupdrvListInsertItem(ih, idDrop, ctext);
        if (idDrag > idDrop)
          idDrag++;
      }
      else
      {
        iupdrvListAppendItem(ih, ctext);
        idDrop = count;
      }

      listBox.SelectedIndex(idDrop);
      iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", idDrop + 1);

      if (!is_ctrl)
        iupdrvListRemoveItem(ih, idDrag);

      iupdrvRedrawNow(ih);
    }

    iupAttribSet(ih, "_IUPLIST_DRAGITEM", nullptr);
  });
}

static int winuiListSetDragSourceAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isDropdown)
    return 1;

  if (aux->isVirtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (!listView)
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

    if (iupStrBoolean(value))
    {
      listView.CanDragItems(true);

      aux->dragItemsStartingToken = listView.DragItemsStarting(
        [ih](IInspectable const&, DragItemsStartingEventArgs const& e) {
          char* drag_types = iupAttribGet(ih, "DRAGTYPES");
          if (!drag_types)
            return;

          auto items = e.Items();
          if (items.Size() == 0)
            return;

          auto dragbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "DRAGBEGIN_CB"));
          if (dragbegin_cb)
          {
            int ret = dragbegin_cb(ih, 0, 0);
            if (ret == IUP_IGNORE)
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
              }
            }
          }

          char* move = iupAttribGet(ih, "DRAGSOURCEMOVE");
          if (iupStrBoolean(move))
            e.Data().RequestedOperation(DataPackageOperation::Move | DataPackageOperation::Copy);
          else
            e.Data().RequestedOperation(DataPackageOperation::Copy);

          e.Data().SetText(iupwinuiStringToHString(drag_types));
        });

      aux->dragItemsCompletedToken = listView.DragItemsCompleted(
        [ih](ListViewBase const&, DragItemsCompletedEventArgs const& e) {
          IFni dragend_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "DRAGEND_CB"));
          if (dragend_cb)
          {
            int del = (e.DropResult() == DataPackageOperation::Move) ? 1 : ((e.DropResult() == DataPackageOperation::Copy) ? 0 : -1);
            dragend_cb(ih, del);
          }
          winuiDragDataCleanup();
        });
    }
    else
    {
      listView.CanDragItems(false);
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (!listBox)
      return 1;

    bool enable = iupStrBoolean(value) ? true : false;
    bool registered = iupAttribGet(ih, "_IUPWINUI_LIST_ITEMDRAG") != nullptr;
    for (uint32_t i = 0; i < listBox.Items().Size(); i++)
    {
      auto item = listBox.Items().GetAt(i).try_as<ListBoxItem>();
      if (item)
      {
        if (!enable)
          item.CanDrag(false);
        else if (!registered)
          winuiListSetItemDragSource(ih, item);
      }
    }
    if (enable)
    {
      iupAttribSet(ih, "_IUPWINUI_LIST_ITEMDRAG", "1");
      winuiListSetupDragTracking(ih, listBox);
    }
  }

  return 1;
}

static bool winuiListFocusIsInside(UIElement const& widget)
{
  if (!widget)
    return false;

  XamlRoot xamlRoot = widget.XamlRoot();
  if (!xamlRoot)
    return false;

  auto focused = FocusManager::GetFocusedElement(xamlRoot);
  auto current = focused.try_as<DependencyObject>();
  auto widgetDO = widget.as<DependencyObject>();

  while (current)
  {
    if (current == widgetDO)
      return true;
    current = VisualTreeHelper::GetParent(current);
  }
  return false;
}

static void winuiListEditCallCaretCb(Ihandle* ih, TextBox const& tb)
{
  int pos = iupwinuiStrUnitToChar(tb.Text(), tb.SelectionStart());
  if (pos == ih->data->last_caret_pos)
    return;
  ih->data->last_caret_pos = pos;

  auto cb = reinterpret_cast<IFniii>(IupGetCallback(ih, "CARET_CB"));
  if (cb && cb(ih, 1, pos + 1, pos) == IUP_CLOSE)
    IupExitLoop();
}

static void winuiListEditTextChanging(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPWINUI_DISABLE_TEXT_CB"))
    iupAttribSetInt(ih, "_IUPWINUI_LIST_PROGRAM_CHANGES", iupAttribGetInt(ih, "_IUPWINUI_LIST_PROGRAM_CHANGES") + 1);
  else
    iupAttribSet(ih, "_IUPWINUI_LIST_USER_EDIT", "1");
}

static void winuiListEditBeforeTextChanging(Ihandle* ih, TextBox const& tb, TextBoxBeforeTextChangingEventArgs const& args)
{
  if (iupAttribGet(ih, "_IUPWINUI_DISABLE_TEXT_CB"))
    return;

  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "EDIT_CB"));
  if (!cb && !ih->data->mask && !ih->data->nc)
    return;

  hstring oldH = tb.Text();
  hstring newH = args.NewText();
  char* new_value = iupStrDup(iupwinuiHStringToString(newH));
  if (!new_value)
    return;

  if (ih->data->nc && static_cast<int>(strlen(new_value)) > ih->data->nc)
  {
    free(new_value);
    args.Cancel(true);
    return;
  }

  if (ih->data->mask && iupMaskCheck(ih->data->mask, new_value) == 0)
  {
    IFns fail_cb = reinterpret_cast<IFns>(IupGetCallback(ih, "MASKFAIL_CB"));
    if (fail_cb) fail_cb(ih, new_value);
    free(new_value);
    args.Cancel(true);
    return;
  }

  if (cb)
  {
    int oldLen = static_cast<int>(oldH.size());
    int newLen = static_cast<int>(newH.size());
    const wchar_t* oldStr = oldH.c_str();
    const wchar_t* newStr = newH.c_str();
    int insertPos = 0;
    while (insertPos < oldLen && insertPos < newLen && oldStr[insertPos] == newStr[insertPos])
      insertPos++;

    int suffix = 0;
    while (suffix < oldLen - insertPos && suffix < newLen - insertPos && oldStr[oldLen - 1 - suffix] == newStr[newLen - 1 - suffix])
      suffix++;

    int key = 0;
    if (newLen - insertPos - suffix == 1 && newStr[insertPos] > 0 && newStr[insertPos] < 128)
      key = static_cast<int>(newStr[insertPos]);
    int replaced_len = oldLen - insertPos - suffix;

    int ret = cb(ih, key, new_value);
    if (ret == IUP_IGNORE || ret == IUP_CLOSE)
    {
      if (ret == IUP_CLOSE)
        IupExitLoop();
      args.Cancel(true);
    }
    else if (key && ret > 0 && ret != IUP_DEFAULT && ret != IUP_CONTINUE && ret != key)
    {
      std::wstring text(oldStr, oldLen);
      text.replace(insertPos, replaced_len, 1, static_cast<wchar_t>(ret));
      args.Cancel(true);

      void* dq_ptr = iupwinuiGetDispatcherQueue();
      if (dq_ptr)
      {
        Windows::Foundation::IInspectable dq_obj{nullptr};
        winrt::copy_from_abi(dq_obj, dq_ptr);
        TextBox target = tb;
        dq_obj.as<Microsoft::UI::Dispatching::DispatcherQueue>().TryEnqueue([ih, target, text, insertPos]() {
          if (!iupObjectCheck(ih))
            return;
          target.Text(hstring(text));
          target.Select(insertPos + 1, 0);
        });
      }
    }
  }
  free(new_value);
}

static void winuiListEditTextChanged(Ihandle* ih, TextBox const& tb)
{
  int program = iupAttribGetInt(ih, "_IUPWINUI_LIST_PROGRAM_CHANGES");
  if (program > 0)
  {
    iupAttribSetInt(ih, "_IUPWINUI_LIST_PROGRAM_CHANGES", program - 1);
    iupAttribSetStr(ih, "_IUPWINUI_LIST_LASTTEXT", iupwinuiHStringToString(tb.Text()));
    return;
  }
  if (iupAttribGet(ih, "_IUPWINUI_DISABLE_TEXT_CB"))
    return;

  iupAttribSet(ih, "_IUPWINUI_LIST_USER_EDIT", nullptr);

  char* current = iupwinuiHStringToString(tb.Text());
  if (iupStrEqual(current ? current : "", iupAttribGet(ih, "_IUPWINUI_LIST_LASTTEXT")))
    return;

  char* filter = iupAttribGet(ih, "FILTER");
  if (filter)
  {
    hstring original = tb.Text();
    hstring filtered = winuiListApplyFilter(filter, original);
    if (filtered != original)
    {
      int caret = tb.SelectionStart();
      iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", "1");
      tb.Text(filtered);
      tb.Select((std::min)(static_cast<int>(filtered.size()), caret), 0);
      iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", nullptr);
    }
  }

  iupAttribSetStr(ih, "_IUPWINUI_LIST_LASTTEXT", iupwinuiHStringToString(tb.Text()));
  iupBaseCallValueChangedCb(ih);
  if (iupObjectCheck(ih))
    winuiListEditCallCaretCb(ih, tb);
}

static void winuiListEditSelectionChanged(Ihandle* ih, TextBox const& tb)
{
  if (iupAttribGet(ih, "_IUPWINUI_DISABLE_TEXT_CB") || iupAttribGet(ih, "_IUPWINUI_LIST_USER_EDIT"))
    return;
  winuiListEditCallCaretCb(ih, tb);
}

static int winuiListMapMethod(Ihandle* ih)
{
  auto* aux = new IupWinUIListAux();
  aux->isDropdown = ih->data->is_dropdown ? true : false;
  aux->hasEditbox = ih->data->has_editbox ? true : false;
  aux->isMultiple = ih->data->is_multiple ? true : false;

  if (aux->isDropdown)
  {
    ComboBox comboBox;
    comboBox.HorizontalAlignment(HorizontalAlignment::Left);
    comboBox.VerticalAlignment(VerticalAlignment::Top);

    if (aux->hasEditbox)
    {
      comboBox.IsEditable(true);

      comboBox.Loaded([ih](IInspectable const& sender, RoutedEventArgs const&) {
        TextBox editBox = winuiListFindEditableTextBox(sender.as<DependencyObject>());
        if (editBox)
        {
          winuiListReleaseTextBoxAttrib(ih);
          winuiListStoreTextBox(ih, editBox);

          char* pending = iupAttribGet(ih, "_IUPWINUI_PENDING_EDIT_TEXT");
          if (pending)
          {
            editBox.Text(iupwinuiStringToHString(pending));
            iupAttribSet(ih, "_IUPWINUI_PENDING_EDIT_TEXT", nullptr);
          }

          if (ih->data->nc > 0)
            editBox.MaxLength(ih->data->nc);

          {
            char* cue = iupAttribGet(ih, "CUEBANNER");
            if (cue) editBox.PlaceholderText(iupwinuiStringToHString(cue));
          }

          editBox.BeforeTextChanging([ih](TextBox const& sender, TextBoxBeforeTextChangingEventArgs const& args) {
            winuiListEditBeforeTextChanging(ih, sender, args);
          });

          editBox.TextChanging([ih](TextBox const&, TextBoxTextChangingEventArgs const&) {
            winuiListEditTextChanging(ih);
          });

          editBox.TextChanged([ih](IInspectable const& inner_sender, TextChangedEventArgs const&) {
            winuiListEditTextChanged(ih, inner_sender.as<TextBox>());
          });

          editBox.SelectionChanged([ih](IInspectable const& inner_sender, RoutedEventArgs const&) {
            winuiListEditSelectionChanged(ih, inner_sender.as<TextBox>());
          });
        }
      });
    }

    aux->selectionChangedToken = comboBox.SelectionChanged([ih](IInspectable const&, SelectionChangedEventArgs const&) {
      winuiListSelectionChanged(ih);
    });

    aux->dropDownOpenedToken = comboBox.DropDownOpened([ih](IInspectable const&, IInspectable const&) {
      winuiListDropDownOpened(ih, 1);
    });

    aux->dropDownClosedToken = comboBox.DropDownClosed([ih](IInspectable const&, IInspectable const&) {
      winuiListDropDownOpened(ih, 0);
    });

    aux->keyDownToken = comboBox.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    aux->gotFocusToken = comboBox.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = comboBox.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      auto cb = winuiGetHandle<ComboBox>(ih);
      if (cb && cb.IsDropDownOpen())
        return;

      iupwinuiFocusInOutEvent(ih, 0);
    });

    iupwinuiUpdateControlFont(ih, comboBox);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(comboBox);

    winuiStoreHandle(ih, comboBox);
  }
  else if (aux->hasEditbox)
  {
    Grid grid;
    grid.HorizontalAlignment(HorizontalAlignment::Left);
    grid.VerticalAlignment(VerticalAlignment::Top);

    RowDefinition row0;
    row0.Height(GridLengthHelper::Auto());
    RowDefinition row1;
    row1.Height(GridLength{1, GridUnitType::Star});
    grid.RowDefinitions().Append(row0);
    grid.RowDefinitions().Append(row1);

    TextBox textBox;
    textBox.HorizontalAlignment(HorizontalAlignment::Stretch);
    iupwinuiUpdateControlFont(ih, textBox);
    Grid::SetRow(textBox, 0);
    grid.Children().Append(textBox);

    textBox.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
      winuiListRemoveDeleteButton(sender.as<DependencyObject>());
    });

    ListBox listBox;
    listBox.HorizontalAlignment(HorizontalAlignment::Stretch);
    listBox.VerticalAlignment(VerticalAlignment::Stretch);
    listBox.SelectionMode(SelectionMode::Single);
    if (ih->data->sb)
      ScrollViewer::SetVerticalScrollBarVisibility(listBox,
        iupAttribGetBoolean(ih, "AUTOHIDE") ? ScrollBarVisibility::Auto : ScrollBarVisibility::Visible);
    Grid::SetRow(listBox, 1);
    grid.Children().Append(listBox);

    aux->selectionChangedToken = listBox.SelectionChanged([ih](IInspectable const&, SelectionChangedEventArgs const&) {
      winuiListSelectionChanged(ih);
    });

    aux->doubleTappedToken = listBox.DoubleTapped([ih](IInspectable const&, Input::DoubleTappedRoutedEventArgs const&) {
      winuiListDoubleTapped(ih);
    });

    iupwinuiAttachPointerEvents(ih, listBox, &aux->pointerHandlers);

    aux->beforeTextChangingToken = textBox.BeforeTextChanging([ih](TextBox const& sender, TextBoxBeforeTextChangingEventArgs const& args) {
      winuiListEditBeforeTextChanging(ih, sender, args);
    });

    aux->textChangingToken = textBox.TextChanging([ih](TextBox const&, TextBoxTextChangingEventArgs const&) {
      winuiListEditTextChanging(ih);
    });

    aux->textChangedToken = textBox.TextChanged([ih](IInspectable const& sender, TextChangedEventArgs const&) {
      TextBox tb = sender.try_as<TextBox>();
      if (tb)
        winuiListEditTextChanged(ih, tb);
    });

    aux->selectionChangedTextBoxToken = textBox.SelectionChanged([ih](IInspectable const& sender, RoutedEventArgs const&) {
      winuiListEditSelectionChanged(ih, sender.as<TextBox>());
    });

    aux->keyDownToken = grid.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    aux->gotFocusToken = grid.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = grid.LostFocus([ih](IInspectable const& sender, RoutedEventArgs const&) {
      if (winuiListFocusIsInside(sender.try_as<UIElement>()))
        return;
      iupwinuiFocusInOutEvent(ih, 0);
    });

    void* lbPtr = nullptr;
    winrt::copy_to_abi(listBox, lbPtr);
    iupAttribSet(ih, "_IUPWINUI_LISTBOX", static_cast<char*>(lbPtr));

    winuiListStoreTextBox(ih, textBox);

    if (ih->data->nc > 0)
      textBox.MaxLength(ih->data->nc);

    {
      char* cue = iupAttribGet(ih, "CUEBANNER");
      if (cue) textBox.PlaceholderText(iupwinuiStringToHString(cue));
    }

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(grid);

    winuiStoreHandle(ih, grid);
  }
  else if (ih->data->is_virtual)
  {
    aux->isVirtual = true;

    ListView listView;
    listView.HorizontalAlignment(HorizontalAlignment::Left);
    listView.VerticalAlignment(VerticalAlignment::Top);

    if (aux->isMultiple)
      listView.SelectionMode(ListViewSelectionMode::Extended);
    else
      listView.SelectionMode(ListViewSelectionMode::Single);

    Style itemStyle{winrt::xaml_typename<ListViewItem>()};
    itemStyle.Setters().Append(Setter{Control::PaddingProperty(), box_value(Thickness{4, 2, 4, 2})});
    itemStyle.Setters().Append(Setter{FrameworkElement::MinHeightProperty(), box_value(0.0)});
    itemStyle.Setters().Append(Setter{Control::HorizontalContentAlignmentProperty(), box_value(HorizontalAlignment::Stretch)});
    listView.ItemContainerStyle(itemStyle);

    auto dt = XamlReader::Load(hstring(
      LR"(<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><ContentPresenter/></DataTemplate>)"
    )).as<DataTemplate>();
    listView.ItemTemplate(dt);
    listView.Height(1);

    if (ih->data->item_count > 0)
    {
      std::vector<IInspectable> items(ih->data->item_count);
      for (int i = 0; i < ih->data->item_count; i++)
        items[i] = box_value(i);
      listView.ItemsSource(winrt::single_threaded_vector<IInspectable>(std::move(items)));
    }

    aux->containerContentChangingToken = listView.ContainerContentChanging(
      [ih](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
        if (args.InRecycleQueue())
          return;

        auto presenter = args.ItemContainer().ContentTemplateRoot().try_as<ContentPresenter>();
        if (!presenter)
          return;

        int pos = args.ItemIndex() + 1;
        char* text = iupListGetItemValueCb(ih, pos);

        if (ih->data->show_image)
        {
          char* image_name = iupListGetItemImageCb(ih, pos);
          if (image_name && *image_name)
          {
            void* imghandle = iupImageGetImage(image_name, ih, 0, nullptr);
            WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
            if (bitmap)
            {
              int draw_w, draw_h;
              winuiListGetScaledImageSize(ih, imghandle, &draw_w, &draw_h);

              StackPanel sp;
              sp.Orientation(Orientation::Horizontal);

              Image img;
              img.Source(bitmap);
              winuiImageSetPixelSize(ih, img, draw_w, draw_h);
              img.VerticalAlignment(VerticalAlignment::Center);
              sp.Children().Append(img);

              TextBlock tb;
              tb.Text(iupwinuiStringToHString(text ? text : ""));
              tb.Margin(ThicknessHelper::FromLengths(4, 0, 0, 0));
              tb.VerticalAlignment(VerticalAlignment::Center);
              winuiListUpdateTextBlockFont(ih, tb);
              sp.Children().Append(tb);

              presenter.Content(sp);
              args.Handled(true);
              return;
            }
          }
        }

        TextBlock tb;
        tb.Text(iupwinuiStringToHString(text ? text : ""));
        winuiListUpdateTextBlockFont(ih, tb);
        presenter.Content(tb);
        args.Handled(true);
      });

    aux->selectionChangedToken = listView.SelectionChanged([ih](IInspectable const&, SelectionChangedEventArgs const&) {
      winuiListSelectionChanged(ih);
    });

    aux->doubleTappedToken = listView.DoubleTapped([ih](IInspectable const&, DoubleTappedRoutedEventArgs const&) {
      winuiListDoubleTapped(ih);
    });

    aux->keyDownToken = listView.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    aux->gotFocusToken = listView.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = listView.LostFocus([ih](IInspectable const& sender, RoutedEventArgs const&) {
      if (winuiListFocusIsInside(sender.try_as<UIElement>()))
        return;
      iupwinuiFocusInOutEvent(ih, 0);
    });

    iupwinuiAttachPointerEvents(ih, listView, &aux->pointerHandlers);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(listView);

    winuiStoreHandle(ih, listView);
  }
  else
  {
    ListBox listBox;
    listBox.HorizontalAlignment(HorizontalAlignment::Left);
    listBox.VerticalAlignment(VerticalAlignment::Top);

    if (ih->data->sb)
      ScrollViewer::SetVerticalScrollBarVisibility(listBox,
        iupAttribGetBoolean(ih, "AUTOHIDE") ? ScrollBarVisibility::Auto : ScrollBarVisibility::Visible);

    if (aux->isMultiple)
      listBox.SelectionMode(SelectionMode::Extended);
    else
      listBox.SelectionMode(SelectionMode::Single);

    aux->selectionChangedToken = listBox.SelectionChanged([ih](IInspectable const&, SelectionChangedEventArgs const&) {
      winuiListSelectionChanged(ih);
    });

    aux->doubleTappedToken = listBox.DoubleTapped([ih](IInspectable const&, Input::DoubleTappedRoutedEventArgs const&) {
      winuiListDoubleTapped(ih);
    });

    aux->keyDownToken = listBox.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    aux->gotFocusToken = listBox.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = listBox.LostFocus([ih](IInspectable const& sender, RoutedEventArgs const&) {
      if (winuiListFocusIsInside(sender.try_as<UIElement>()))
        return;
      iupwinuiFocusInOutEvent(ih, 0);
    });

    iupwinuiAttachPointerEvents(ih, listBox, &aux->pointerHandlers);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(listBox);

    winuiStoreHandle(ih, listBox);
  }

  winuiSetAux(ih, IUPWINUI_LIST_AUX, aux);

  if (!aux->isDropdown && !aux->isVirtual)
    IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(winuiListConvertXYToPos));

  if (!aux->isVirtual)
    iupListSetInitialItems(ih);

  if (ih->data->show_dragdrop && !aux->isDropdown && !aux->isMultiple)
    winuiListEnableDragDrop(ih);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

static void winuiListUnMapMethod(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);

  iupAttribSet(ih, "_IUPWINUI_LIST_DRAGTRACKING", nullptr);
  iupAttribSet(ih, "_IUPWINUI_LIST_ITEMDRAG", nullptr);
  iupwinuiReleaseStateBrushes(ih);

  if (ih->handle && aux)
  {
    if (aux->isDropdown)
    {
      auto comboBox = winuiGetHandle<ComboBox>(ih);
      if (comboBox)
      {
        if (aux->selectionChangedToken)
          comboBox.SelectionChanged(aux->selectionChangedToken);
        if (aux->dropDownOpenedToken)
          comboBox.DropDownOpened(aux->dropDownOpenedToken);
        if (aux->dropDownClosedToken)
          comboBox.DropDownClosed(aux->dropDownClosedToken);
        if (aux->keyDownToken)
          comboBox.PreviewKeyDown(aux->keyDownToken);
        if (aux->gotFocusToken)
          comboBox.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          comboBox.LostFocus(aux->lostFocusToken);
      }
      winuiListReleaseTextBoxAttrib(ih);
      iupwinuiRemoveFromParent(ih);
      winuiReleaseHandle<ComboBox>(ih);
    }
    else if (aux->hasEditbox)
    {
      ListBox listBox = winuiListGetListBox(ih);
      if (listBox)
      {
        if (aux->selectionChangedToken)
          listBox.SelectionChanged(aux->selectionChangedToken);
        if (aux->doubleTappedToken)
          listBox.DoubleTapped(aux->doubleTappedToken);
        iupwinuiDetachPointerEvents(listBox, &aux->pointerHandlers);
      }

      TextBox textBox = winuiListGetTextBox(ih);
      if (textBox)
      {
        if (aux->textChangedToken)
          textBox.TextChanged(aux->textChangedToken);
        if (aux->beforeTextChangingToken)
          textBox.BeforeTextChanging(aux->beforeTextChangingToken);
        if (aux->textChangingToken)
          textBox.TextChanging(aux->textChangingToken);
        if (aux->selectionChangedTextBoxToken)
          textBox.SelectionChanged(aux->selectionChangedTextBoxToken);
      }

      {
        Grid grid = winuiGetHandle<Grid>(ih);
        if (grid)
        {
          if (aux->keyDownToken)
            grid.PreviewKeyDown(aux->keyDownToken);
          if (aux->gotFocusToken)
            grid.GotFocus(aux->gotFocusToken);
          if (aux->lostFocusToken)
            grid.LostFocus(aux->lostFocusToken);
        }
      }

      {
        void* ptr = reinterpret_cast<void*>(iupAttribGet(ih, "_IUPWINUI_LISTBOX"));
        if (ptr) { IInspectable obj{nullptr}; winrt::attach_abi(obj, ptr); }
        iupAttribSet(ih, "_IUPWINUI_LISTBOX", nullptr);
      }
      winuiListReleaseTextBoxAttrib(ih);
      iupwinuiRemoveFromParent(ih);
      winuiReleaseHandle<Grid>(ih);
    }
    else if (aux->isVirtual)
    {
      auto listView = winuiGetHandle<ListView>(ih);
      if (listView)
      {
        if (aux->containerContentChangingToken)
          listView.ContainerContentChanging(aux->containerContentChangingToken);
        if (aux->selectionChangedToken)
          listView.SelectionChanged(aux->selectionChangedToken);
        if (aux->doubleTappedToken)
          listView.DoubleTapped(aux->doubleTappedToken);
        if (aux->keyDownToken)
          listView.PreviewKeyDown(aux->keyDownToken);
        if (aux->dragItemsStartingToken)
          listView.DragItemsStarting(aux->dragItemsStartingToken);
        if (aux->dragItemsCompletedToken)
          listView.DragItemsCompleted(aux->dragItemsCompletedToken);
        if (aux->gotFocusToken)
          listView.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          listView.LostFocus(aux->lostFocusToken);
        iupwinuiDetachPointerEvents(listView, &aux->pointerHandlers);
      }
      iupwinuiRemoveFromParent(ih);
      winuiReleaseHandle<ListView>(ih);
    }
    else
    {
      auto listBox = winuiGetHandle<ListBox>(ih);
      if (listBox)
      {
        if (aux->selectionChangedToken)
          listBox.SelectionChanged(aux->selectionChangedToken);
        if (aux->doubleTappedToken)
          listBox.DoubleTapped(aux->doubleTappedToken);
        if (aux->keyDownToken)
          listBox.PreviewKeyDown(aux->keyDownToken);
        if (aux->gotFocusToken)
          listBox.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          listBox.LostFocus(aux->lostFocusToken);
        iupwinuiDetachPointerEvents(listBox, &aux->pointerHandlers);
      }
      iupwinuiRemoveFromParent(ih);
      winuiReleaseHandle<ListBox>(ih);
    }
  }

  winuiFreeAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  ih->handle = nullptr;
}

static int winuiListSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (aux && !aux->isDropdown)
  {
    if (aux->hasEditbox)
    {
      TextBox textBox = winuiListGetTextBox(ih);
      if (textBox)
        iupwinuiUpdateControlFont(ih, textBox);
    }

    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      for (uint32_t i = 0; i < listBox.Items().Size(); i++)
      {
        ListBoxItem item = listBox.Items().GetAt(i).try_as<ListBoxItem>();
        if (!item)
          continue;

        TextBlock tb = item.Content().try_as<TextBlock>();
        if (tb)
          winuiListUpdateTextBlockFont(ih, tb);
        else
        {
          StackPanel sp = item.Content().try_as<StackPanel>();
          if (sp)
          {
            for (uint32_t j = 0; j < sp.Children().Size(); j++)
            {
              TextBlock stb = sp.Children().GetAt(j).try_as<TextBlock>();
              if (stb)
                winuiListUpdateTextBlockFont(ih, stb);
            }
          }
        }
      }
    }
  }

  return 1;
}

extern "C" IUP_SDK_API void iupdrvListAddBorders(Ihandle* ih, int* w, int* h)
{
  double scale = iupwinuiGetScale(ih);
  int border = static_cast<int>(ceil(2 * scale));

  *w += 2 * border;

  if (ih->data->is_dropdown)
  {
    *w += static_cast<int>(ceil(36 * scale));
    *h += static_cast<int>(ceil(14 * scale));
  }
  else
  {
    *h += 2 * border;
    *w += static_cast<int>(ceil(24 * scale));

    if (ih->data->has_editbox)
      *h += static_cast<int>(ceil(6 * scale));
  }
}

extern "C" IUP_SDK_API void iupdrvListAddItemSpace(Ihandle* ih, int* h)
{
  double scale = iupwinuiGetScale(ih);

  if (ih->data->is_dropdown)
    *h += static_cast<int>(ceil((5 + 7) * scale));
  else
    *h += static_cast<int>(ceil((2 + 2) * scale));
}

extern "C" IUP_SDK_API int iupdrvListGetCount(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return 0;

  if (aux->isVirtual)
    return ih->data->item_count;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      return static_cast<int>(comboBox.Items().Size());
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
      return static_cast<int>(listBox.Items().Size());
  }

  return 0;
}

template<typename Collection>
static int winuiListSortedInsertPos(Collection const& items, const char* value)
{
  uint32_t size = items.Size();
  for (uint32_t i = 0; i < size; i++)
  {
    hstring existing = winuiListGetItemText(items.GetAt(i));
    char* existing_utf8 = iupwinuiHStringToString(existing);
    if (iupStrCompare(existing_utf8 ? existing_utf8 : "", value, 0, 1) > 0)
      return static_cast<int>(i);
  }
  return static_cast<int>(size);
}

extern "C" IUP_SDK_API void iupdrvListAppendItem(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isVirtual)
    return;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

  bool sort = iupAttribGetBoolean(ih, "SORT") != 0;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
    {
      hstring text = iupwinuiStringToHString(value);
      if (sort)
      {
        int pos = winuiListSortedInsertPos(comboBox.Items(), value);
        comboBox.Items().InsertAt(pos, box_value(text));
      }
      else
        comboBox.Items().Append(box_value(text));
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      if (sort)
      {
        int pos = winuiListSortedInsertPos(listBox.Items(), value);
        listBox.Items().InsertAt(pos, winuiListCreateItem(ih, value));
      }
      else
        listBox.Items().Append(winuiListCreateItem(ih, value));
    }
  }

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", nullptr);
}

extern "C" IUP_SDK_API void iupdrvListInsertItem(Ihandle* ih, int pos, const char* value)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isVirtual)
    return;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      comboBox.Items().InsertAt(pos, box_value(iupwinuiStringToHString(value)));
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
      listBox.Items().InsertAt(pos, winuiListCreateItem(ih, value));
  }

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", nullptr);

  iupListUpdateOldValue(ih, pos, 0);
}

extern "C" IUP_SDK_API void iupdrvListRemoveItem(Ihandle* ih, int pos)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isVirtual)
    return;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox && pos >= 0 && static_cast<uint32_t>(pos) < comboBox.Items().Size())
      comboBox.Items().RemoveAt(pos);
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && pos >= 0 && static_cast<uint32_t>(pos) < listBox.Items().Size())
      listBox.Items().RemoveAt(pos);
  }

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", nullptr);

  iupListUpdateOldValue(ih, pos, 1);
}

extern "C" IUP_SDK_API void iupdrvListRemoveAllItems(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || aux->isVirtual)
    return;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      comboBox.Items().Clear();
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
      listBox.Items().Clear();
  }

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", nullptr);
}

extern "C" IUP_SDK_API void* iupdrvListGetImageHandle(Ihandle* ih, int id)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return nullptr;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox && id >= 0 && static_cast<uint32_t>(id) < comboBox.Items().Size())
    {
      StackPanel sp = comboBox.Items().GetAt(id).try_as<StackPanel>();
      if (sp && sp.Tag())
      {
        auto ptr = unbox_value_or<int64_t>(sp.Tag(), 0);
        if (ptr)
          return reinterpret_cast<void*>(static_cast<intptr_t>(ptr));
      }
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && id >= 0 && static_cast<uint32_t>(id) < listBox.Items().Size())
    {
      auto listItem = listBox.Items().GetAt(id).try_as<ListBoxItem>();
      if (listItem && listItem.Tag())
      {
        auto ptr = unbox_value_or<int64_t>(listItem.Tag(), 0);
        if (ptr)
          return reinterpret_cast<void*>(static_cast<intptr_t>(ptr));
      }
    }
  }

  return nullptr;
}

extern "C" IUP_SDK_API int iupdrvListSetImageHandle(Ihandle* ih, int id, void* hImage)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux)
    return 0;

  if (aux->isDropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox && id >= 0 && static_cast<uint32_t>(id) < comboBox.Items().Size())
    {
      winuiListSetComboItemImage(ih, comboBox, id, hImage);
      return 1;
    }
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox && id >= 0 && static_cast<uint32_t>(id) < listBox.Items().Size())
    {
      auto listItem = listBox.Items().GetAt(id).try_as<ListBoxItem>();
      if (listItem)
      {
        winuiListSetItemImage(ih, listItem, hImage);
        return 1;
      }
    }
  }

  return 0;
}

extern "C" IUP_SDK_API void iupdrvListSetItemCount(Ihandle* ih, int count)
{
  auto* aux = winuiGetAux<IupWinUIListAux>(ih, IUPWINUI_LIST_AUX);
  if (!aux || !aux->isVirtual)
    return;

  ListView listView = winuiListGetListView(ih);
  if (!listView)
    return;

  std::vector<IInspectable> items(count);
  for (int i = 0; i < count; i++)
    items[i] = box_value(i);
  listView.ItemsSource(winrt::single_threaded_vector<IInspectable>(std::move(items)));
}

static char* winuiListGetSelectedTextAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  int len = tb.SelectionLength();
  if (len == 0)
    return nullptr;

  hstring text = tb.SelectedText();
  return iupwinuiHStringToString(text);
}

static int winuiListSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb || tb.SelectionLength() == 0)
    return 0;

  hstring text = iupwinuiStringToHString(value);
  int start = tb.SelectionStart();
  tb.SelectedText(text);
  tb.Select(start + static_cast<int>(text.size()), 0);
  return 0;
}

static char* winuiListGetSelectionAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  int start = tb.SelectionStart();
  int len = tb.SelectionLength();
  if (len == 0)
    return nullptr;

  hstring text = tb.Text();
  return iupStrReturnIntInt(iupwinuiStrUnitToChar(text, start) + 1, iupwinuiStrUnitToChar(text, start + len) + 1, ':');
}

static int winuiListSetSelectionAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    tb.Select(0, 0);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    tb.SelectAll();
    return 0;
  }

  int start = 1, end = 1;
  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;

  if (start < 1 || end < 1)
    return 0;

  start--;
  end--;

  hstring text = tb.Text();
  start = iupwinuiStrCharToUnit(text, start);
  end = iupwinuiStrCharToUnit(text, end);
  tb.Select(start, end > start ? end - start : 0);
  return 0;
}

static char* winuiListGetSelectionPosAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  int start = tb.SelectionStart();
  int len = tb.SelectionLength();
  if (len == 0)
    return nullptr;

  hstring text = tb.Text();
  return iupStrReturnIntInt(iupwinuiStrUnitToChar(text, start), iupwinuiStrUnitToChar(text, start + len), ':');
}

static int winuiListSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    tb.Select(0, 0);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    tb.SelectAll();
    return 0;
  }

  int start = 0, end = 0;
  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;

  if (start < 0 || end < 0)
    return 0;

  hstring text = tb.Text();
  start = iupwinuiStrCharToUnit(text, start);
  end = iupwinuiStrCharToUnit(text, end);
  tb.Select(start, end > start ? end - start : 0);
  return 0;
}

static char* winuiListGetCaretAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  int pos = tb.SelectionStart() + tb.SelectionLength();
  return iupStrReturnInt(iupwinuiStrUnitToChar(tb.Text(), pos) + 1);
}

static int winuiListSetCaretAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  int pos = 1;
  iupStrToInt(value, &pos);
  if (pos < 1) pos = 1;
  pos--;

  tb.Select(iupwinuiStrCharToUnit(tb.Text(), pos), 0);
  return 0;
}

static char* winuiListGetCaretPosAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  int pos = tb.SelectionStart() + tb.SelectionLength();
  return iupStrReturnInt(iupwinuiStrUnitToChar(tb.Text(), pos));
}

static int winuiListSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  int pos = 0;
  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  tb.Select(iupwinuiStrCharToUnit(tb.Text(), pos), 0);
  return 0;
}

static int winuiListSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  hstring text = iupwinuiStringToHString(value);
  int start = tb.SelectionStart();
  tb.SelectedText(text);
  tb.Select(start + static_cast<int>(text.size()), 0);
  return 0;
}

static int winuiListSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  if (!value) value = "";

  int len = static_cast<int>(tb.Text().size());
  tb.Select(len, 0);
  tb.SelectedText(iupwinuiStringToHString(value));
  return 0;
}

static char* winuiListGetReadOnlyAttrib(Ihandle* ih)
{
  if (!ih->data->has_editbox)
    return nullptr;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return nullptr;

  return iupStrReturnBoolean(tb.IsReadOnly());
}

static int winuiListSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  tb.IsReadOnly(iupStrBoolean(value) ? true : false);
  return 0;
}

static int winuiListSetNCAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  if (!iupStrToInt(value, &ih->data->nc))
    ih->data->nc = 0;

  if (ih->handle)
  {
    TextBox tb = winuiListGetTextBox(ih);
    if (tb)
      tb.MaxLength(ih->data->nc);
    return 0;
  }

  return 1;
}

static int winuiListSetClipboardAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  if (iupStrEqualNoCase(value, "COPY"))
    tb.CopySelectionToClipboard();
  else if (iupStrEqualNoCase(value, "CUT"))
    tb.CutSelectionToClipboard();
  else if (iupStrEqualNoCase(value, "PASTE"))
    tb.PasteFromClipboard();
  else if (iupStrEqualNoCase(value, "CLEAR"))
    tb.SelectedText(hstring(L""));
  else if (iupStrEqualNoCase(value, "UNDO"))
    tb.Undo();

  return 0;
}

static int winuiListSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 1;

  hstring text = value ? iupwinuiStringToHString(value) : hstring{};
  if (ih->data->is_dropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      comboBox.PlaceholderText(text);
  }
  else
  {
    TextBox tb = winuiListGetTextBox(ih);
    if (tb)
      tb.PlaceholderText(text);
  }

  return 1;
}

static int winuiListSetFilterAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (tb && value)
  {
    hstring original = tb.Text();
    hstring filtered = winuiListApplyFilter(value, original);
    if (filtered != original)
    {
      iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", "1");
      tb.Text(filtered);
      iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", nullptr);
    }
  }
  return 1;
}

static int winuiListSetScrollToAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  int pos = 1;
  iupStrToInt(value, &pos);
  if (pos < 1) pos = 1;
  pos--;

  tb.Select(iupwinuiStrCharToUnit(tb.Text(), pos), 0);
  return 0;
}

static int winuiListSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox || !value)
    return 0;

  TextBox tb = winuiListGetTextBox(ih);
  if (!tb)
    return 0;

  int pos = 0;
  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  tb.Select(iupwinuiStrCharToUnit(tb.Text(), pos), 0);
  return 0;
}

static int winuiListSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (!ih->data->has_editbox || !ih->handle)
    return 1;

  TextBox tb = winuiListGetTextBox(ih);
  if (tb)
  {
    double scale = iupwinuiGetScale(ih);
    tb.Padding(ThicknessHelper::FromLengths(ih->data->horiz_padding / scale, ih->data->vert_padding / scale, ih->data->horiz_padding / scale, ih->data->vert_padding / scale));
  }
  return 0;
}

static void winuiListLayoutUpdateMethod(Ihandle* ih)
{
  if (ih->data->is_dropdown)
  {
    int voptions = iupAttribGetInt(ih, "VISIBLEITEMS");
    if (voptions <= 0)
      voptions = 5;

    int charheight;
    iupdrvFontGetCharSize(ih, nullptr, &charheight);
    iupdrvListAddItemSpace(ih, &charheight);

    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      comboBox.MaxDropDownHeight((voptions + 1) * charheight / iupwinuiGetScale(ih));
  }

  iupdrvBaseLayoutUpdateMethod(ih);
}

static int winuiListSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  Windows::UI::Color color;
  color.A = 255; color.R = r; color.G = g; color.B = b;
  SolidColorBrush brush(color);

  if (ih->data->is_dropdown)
  {
    auto comboBox = winuiGetHandle<ComboBox>(ih);
    if (comboBox)
      comboBox.Foreground(brush);
  }
  else if (ih->data->is_virtual)
  {
    ListView listView = winuiListGetListView(ih);
    if (listView)
      listView.Foreground(brush);
  }
  else
  {
    ListBox listBox = winuiListGetListBox(ih);
    if (listBox)
    {
      static const wchar_t* keys[] = {L"ListBoxItemForeground"};
      listBox.Foreground(brush);
      iupwinuiSetStateBrushes(ih, listBox, keys, 1, color);
    }

    if (ih->data->has_editbox)
    {
      TextBox textBox = winuiListGetTextBox(ih);
      if (textBox)
      {
        static const wchar_t* keys[] = {L"TextControlForegroundPointerOver", L"TextControlForegroundFocused"};
        textBox.Foreground(brush);
        iupwinuiSetStateBrushes(ih, textBox, keys, 2, color);
      }
    }
  }

  return 1;
}

static int winuiListSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
  char* saved = iupAttribGet(ih, "_IUPWINUI_DISABLE_TEXT_CB");
  int ret;
  iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", "1");
  ret = set(ih, value);
  iupAttribSet(ih, "_IUPWINUI_DISABLE_TEXT_CB", saved);
  if (ih->handle && ih->data->has_editbox)
  {
    TextBox tb = winuiListGetTextBox(ih);
    if (tb)
      ih->data->last_caret_pos = iupwinuiStrUnitToChar(tb.Text(), tb.SelectionStart());
  }
  return ret;
}

static int winuiListSetValueAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetValueAttrib);
}

static int winuiListSetSelectedTextAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetSelectedTextAttrib);
}

static int winuiListSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetSelectionAttrib);
}

static int winuiListSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetSelectionPosAttrib);
}

static int winuiListSetCaretAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetCaretAttrib);
}

static int winuiListSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetCaretPosAttrib);
}

static int winuiListSetInsertAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetInsertAttrib);
}

static int winuiListSetAppendAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetAppendAttrib);
}

static int winuiListSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetClipboardAttrib);
}

static int winuiListSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetScrollToAttrib);
}

static int winuiListSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiListSetSilent(ih, value, winuiListSetScrollToPosAttrib);
}

extern "C" IUP_SDK_API void iupdrvListInitClass(Iclass* ic)
{
  ic->Map = winuiListMapMethod;
  ic->UnMap = winuiListUnMapMethod;
  ic->LayoutUpdate = winuiListLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "FONT", nullptr, winuiListSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, iupdrvBaseSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, winuiListSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "VALUE", winuiListGetValueAttrib, winuiListSetValueAttribSilent, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IDVALUE", winuiListGetIdValueAttrib, iupListSetIdValueAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SHOWDROPDOWN", nullptr, winuiListSetShowDropdownAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPITEM", nullptr, winuiListSetTopItemAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VISIBLEITEMS", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "5", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPACING", iupListGetSpacingAttrib, winuiListSetSpacingAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "PADDING", iupListGetPaddingAttrib, winuiListSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);

  iupClassRegisterAttributeId(ic, "IMAGE", nullptr, winuiListSetImageAttrib, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGENATIVEHANDLE", winuiListGetImageNativeHandleAttrib, nullptr, IUPAF_NO_STRING|IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SELECTEDTEXT", winuiListGetSelectedTextAttrib, winuiListSetSelectedTextAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", winuiListGetSelectionAttrib, winuiListSetSelectionAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", winuiListGetSelectionPosAttrib, winuiListSetSelectionPosAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", winuiListGetCaretAttrib, winuiListSetCaretAttribSilent, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", winuiListGetCaretPosAttrib, winuiListSetCaretPosAttribSilent, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", nullptr, winuiListSetInsertAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", nullptr, winuiListSetAppendAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", winuiListGetReadOnlyAttrib, winuiListSetReadOnlyAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "NC", iupListGetNCAttrib, winuiListSetNCAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CLIPBOARD", nullptr, winuiListSetClipboardAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", nullptr, winuiListSetScrollToAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", nullptr, winuiListSetScrollToPosAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CUEBANNER", nullptr, winuiListSetCueBannerAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", nullptr, winuiListSetFilterAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "DRAGSOURCE", nullptr, winuiListSetDragSourceAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  /* XAML ComboBox dropdown width is bound to the control; not controllable */
  iupClassRegisterAttribute(ic, "DROPEXPAND", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOREDRAW", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "Yes", IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", winuiListGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
}
