/** \file
 * \brief WinUI Driver - Text Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <string>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_array.h"
#include "iup_drvfont.h"
#include "iup_mask.h"
#include "iup_text.h"
#include "iup_image.h"
#include "iup_focus.h"
#include "iup_drvinfo.h"
#include "iup_key.h"
}

#include "iupwinui_drv.h"

#include <winrt/Microsoft.UI.Text.h>
#include <winrt/Windows.Storage.Streams.h>

using namespace winrt;
using namespace Microsoft::UI;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Text;
using namespace Windows::Foundation;
using namespace Windows::Storage::Streams;
using namespace Microsoft::UI::Dispatching;


static TextBox winuiFindTextBox(DependencyObject parent)
{
  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    auto child = VisualTreeHelper::GetChild(parent, i);
    auto tb = child.try_as<TextBox>();
    if (tb)
      return tb;
    tb = winuiFindTextBox(child);
    if (tb)
      return tb;
  }
  return nullptr;
}

static bool winuiRemoveDeleteButton(DependencyObject parent)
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
    if (winuiRemoveDeleteButton(child))
      return true;
  }
  return false;
}

static void winuiTextSetScrollBarArrowCursors(DependencyObject parent)
{
  using namespace Microsoft::UI::Xaml::Controls::Primitives;

  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    auto child = VisualTreeHelper::GetChild(parent, i);
    auto sb = child.try_as<ScrollBar>();
    if (sb)
    {
      auto protectedUI = sb.try_as<IUIElementProtected>();
      if (protectedUI)
        protectedUI.ProtectedCursor(Microsoft::UI::Input::InputSystemCursor::Create(Microsoft::UI::Input::InputSystemCursorShape::Arrow));
    }
    else
      winuiTextSetScrollBarArrowCursors(child);
  }
}

static int winuiTextUnitToChar(Ihandle* ih, int unit);
static void winuiTextUnitToLinCol(Ihandle* ih, int pos, int* lin, int* col);

/* each Changing is raised inside the programmatic set and pairs with one queued Changed */
static void winuiTextChanging(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (aux && ih->data->disable_callbacks)
    aux->programTextChanges++;
  else if (aux)
    iupAttribSet(ih, "_IUPWINUI_USER_EDIT", "1");
}

static int winuiTextCaretUnit(Ihandle* ih)
{
  if (auto reb = winuiGetHandle<RichEditBox>(ih))
    return reb.Document().Selection().StartPosition();
  if (auto tb = winuiGetHandle<TextBox>(ih))
    return tb.SelectionStart();
  return 0;
}

static void winuiTextCallCaretCb(Ihandle* ih)
{
  int unit = winuiTextCaretUnit(ih);
  int pos = winuiTextUnitToChar(ih, unit);
  if (pos == ih->data->last_caret_pos)
    return;
  ih->data->last_caret_pos = pos;

  auto cb = reinterpret_cast<IFniii>(IupGetCallback(ih, "CARET_CB"));
  if (cb)
  {
    int lin, col;
    winuiTextUnitToLinCol(ih, unit, &lin, &col);
    if (cb(ih, lin, col, pos) == IUP_CLOSE)
      IupExitLoop();
  }
}

static void winuiTextSelectionChanged(Ihandle* ih)
{
  if (ih->data->disable_callbacks || iupAttribGet(ih, "_IUPWINUI_USER_EDIT"))
    return;
  winuiTextCallCaretCb(ih);
}

static bool winuiTextIsProgramChange(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->programTextChanges <= 0)
    return false;
  aux->programTextChanges--;
  return true;
}

static void winuiTextCallValueChanged(Ihandle* ih)
{
  if (ih->data->disable_callbacks)
    return;

  IFn cb = static_cast<IFn>(IupGetCallback(ih, "VALUECHANGED_CB"));
  if (cb)
  {
    int ret = cb(ih);
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }
}

static void winuiTextBoxApplyCaseFilter(Ihandle* ih)
{
  const char* filter = iupAttribGet(ih, "FILTER");
  if (!filter)
    return;
  bool is_upper = iupStrEqualNoCase(filter, "UPPERCASE");
  bool is_lower = iupStrEqualNoCase(filter, "LOWERCASE");
  if (!is_upper && !is_lower)
    return;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return;
    auto sel = reb.Document().Selection();
    int32_t start = sel.StartPosition();
    int32_t end = sel.EndPosition();
    auto range = reb.Document().GetRange(0, INT32_MAX);
    hstring h;
    range.GetText(Microsoft::UI::Text::TextGetOptions::None, h);
    std::wstring src(h.c_str());
    std::wstring dst = src;
    if (is_upper)
      std::transform(dst.begin(), dst.end(), dst.begin(), ::towupper);
    else
      std::transform(dst.begin(), dst.end(), dst.begin(), ::towlower);
    if (dst != src)
    {
      ih->data->disable_callbacks = 1;
      range.SetText(Microsoft::UI::Text::TextSetOptions::None, hstring(dst));
      sel.SetRange(start, end);
      ih->data->disable_callbacks = 0;
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return;
    int start = tb.SelectionStart();
    int len = tb.SelectionLength();
    std::wstring src(tb.Text().c_str());
    std::wstring dst = src;
    if (is_upper)
      std::transform(dst.begin(), dst.end(), dst.begin(), ::towupper);
    else
      std::transform(dst.begin(), dst.end(), dst.begin(), ::towlower);
    if (dst != src)
    {
      ih->data->disable_callbacks = 1;
      tb.Text(hstring(dst));
      tb.Select(start, len);
      aux->savedText = dst;
      ih->data->disable_callbacks = 0;
    }
  }
}

static void winuiTextBoxTextChanged(Ihandle* ih)
{
  if (winuiTextIsProgramChange(ih) || ih->data->disable_callbacks)
    return;

  iupAttribSet(ih, "_IUPWINUI_USER_EDIT", nullptr);
  winuiTextBoxApplyCaseFilter(ih);
  winuiTextCallValueChanged(ih);
  if (iupObjectCheck(ih))
    winuiTextCallCaretCb(ih);
}

static void winuiTextRichTextChanged(Ihandle* ih)
{
  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  char* saved = iupAttribGet(ih, "_IUPWINUI_RICH_SAVED");
  char* current = IupGetAttribute(ih, "VALUE");

  if (!current)
    current = const_cast<char*>("");

  if (!saved)
  {
    iupAttribSetStr(ih, "_IUPWINUI_RICH_SAVED", "");
    saved = iupAttribGet(ih, "_IUPWINUI_RICH_SAVED");
  }

  if (winuiTextIsProgramChange(ih))
  {
    iupAttribSetStr(ih, "_IUPWINUI_RICH_SAVED", current);
    return;
  }

  iupAttribSet(ih, "_IUPWINUI_USER_EDIT", nullptr);

  if (iupStrEqual(saved, current))
    return;

  if (!ih->data->disable_callbacks && (cb || ih->data->mask || ih->data->nc))
  {
    char* new_value = iupStrDup(current);
    int key = iupAttribGetInt(ih, "_IUPWINUI_RICH_KEY");

    if (key && iupStrUtf8ByteToChar(current, (int)strlen(current)) != iupStrUtf8ByteToChar(saved, (int)strlen(saved)) + 1)
      key = 0;
    iupAttribSet(ih, "_IUPWINUI_RICH_KEY", nullptr);

    if (!iupEditCheckNewValueKey(ih, cb, key, new_value, ih->data->mask, ih->data->nc, 1))
    {
      free(new_value);
      IupSetStrAttribute(ih, "VALUE", saved);
      return;
    }

    free(new_value);
  }

  iupAttribSetStr(ih, "_IUPWINUI_RICH_SAVED", current);
  winuiTextCallValueChanged(ih);
  if (iupObjectCheck(ih))
    winuiTextCallCaretCb(ih);
}

static bool winuiTextIsOverwriteKey(Windows::System::VirtualKey k)
{
  if ((GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000))
    return false;

  return k == Windows::System::VirtualKey::Space ||
         (k >= Windows::System::VirtualKey::Number0 && k <= Windows::System::VirtualKey::Z) ||
         (k >= Windows::System::VirtualKey::NumberPad0 && k <= Windows::System::VirtualKey::Divide) ||
         (static_cast<int>(k) >= 0xBA && static_cast<int>(k) <= 0xE2);
}

static void winuiTextBeforeTextChanging(Ihandle* ih, TextBox const& sender, TextBoxBeforeTextChangingEventArgs const& args)
{
  if (ih->data->disable_callbacks)
    return;

  const char* filter = iupAttribGet(ih, "FILTER");
  if (filter && iupStrEqualNoCase(filter, "NUMBER"))
  {
    hstring newH = args.NewText();
    const wchar_t* w = newH.c_str();
    for (size_t i = 0; w[i]; i++)
    {
      if (w[i] < L'0' || w[i] > L'9')
      {
        args.Cancel(true);
        return;
      }
    }
  }

  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  if (!cb && !ih->data->mask && !ih->data->nc)
    return;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return;

  hstring newHStr = args.NewText();
  char* temp_new = iupwinuiHStringToString(newHStr);
  char* new_value = iupStrDup(temp_new ? temp_new : "");

  if (ih->data->is_multiline)
    iupStrToUnix(new_value);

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
    int oldLen = static_cast<int>(aux->savedText.size());
    int newLen = static_cast<int>(newHStr.size());

    const wchar_t* oldStr = aux->savedText.c_str();
    const wchar_t* newStr = newHStr.c_str();
    int insertPos = 0;
    while (insertPos < oldLen && insertPos < newLen && oldStr[insertPos] == newStr[insertPos])
      insertPos++;

    int replaced = newLen == oldLen && insertPos < newLen && wcscmp(oldStr + insertPos + 1, newStr + insertPos + 1) == 0;

    int key = 0;
    if ((newLen == oldLen + 1 || replaced) && insertPos < newLen)
    {
      wchar_t wch = newStr[insertPos];
      if (wch == L'\r')
        wch = L'\n';
      if (wch > 0 && wch < 128)
        key = static_cast<int>(wch);
    }

    int cb_ret = cb(ih, key, new_value);
    if (cb_ret == IUP_IGNORE)
    {
      free(new_value);
      args.Cancel(true);
      return;
    }
    else if (cb_ret == IUP_CLOSE)
    {
      IupExitLoop();
      free(new_value);
      args.Cancel(true);
      return;
    }
    else if (cb_ret != 0 && key != 0 && cb_ret != IUP_DEFAULT && cb_ret != IUP_CONTINUE)
    {
      args.Cancel(true);

      int replaceCh = cb_ret;
      void* dq_ptr = iupwinuiGetDispatcherQueue();
      if (dq_ptr)
      {
        Windows::Foundation::IInspectable dq_obj{nullptr};
        winrt::copy_from_abi(dq_obj, dq_ptr);
        DispatcherQueue dq = dq_obj.as<DispatcherQueue>();

        dq.TryEnqueue([ih, replaceCh, insertPos, replaced]()
        {
          if (!iupObjectCheck(ih))
            return;

          auto* a = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
          if (!a)
            return;

          auto tb = winuiGetHandle<TextBox>(ih);
          if (!tb)
            return;

          std::wstring text(a->savedText);
          text.replace(insertPos, replaced, 1, static_cast<wchar_t>(replaceCh));

          ih->data->disable_callbacks = 1;
          tb.Text(hstring(text));
          tb.SelectionStart(insertPos + 1);
          tb.SelectionLength(0);
          ih->data->disable_callbacks = 0;

          a->savedText = text;
        });
      }

      free(new_value);
      return;
    }
  }

  aux->savedText = std::wstring(newHStr.c_str(), newHStr.size());
  free(new_value);
}

static void winuiTextSpinValueChanged(Ihandle* ih, NumberBox const& nb, NumberBoxValueChangedEventArgs const& args)
{
  (void)nb;

  if (ih->data->disable_callbacks)
    return;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);

  int newValue, oldValue;
  if (aux && !aux->spinauto && aux->spinStep > 0)
  {
    newValue = static_cast<int>(round((args.NewValue() - aux->spinActualMin) / aux->spinStep));
    oldValue = static_cast<int>(round((args.OldValue() - aux->spinActualMin) / aux->spinStep));
    int spinMin = iupAttribGetInt(ih, "_IUPWINUI_SPINMIN");
    int spinMax = iupAttribGetInt(ih, "_IUPWINUI_SPINMAX");
    if (newValue < spinMin) newValue = spinMin;
    if (newValue > spinMax) newValue = spinMax;
  }
  else
  {
    newValue = static_cast<int>(args.NewValue());
    oldValue = static_cast<int>(args.OldValue());
  }

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SPIN_CB"));
  if (cb)
  {
    int ret = cb(ih, newValue);
    if (ret == IUP_IGNORE)
    {
      auto numberBox = winuiGetHandle<NumberBox>(ih);
      if (numberBox)
      {
        ih->data->disable_callbacks = 1;
        numberBox.Value(args.OldValue());
        ih->data->disable_callbacks = 0;
      }
      return;
    }
  }

  winuiTextCallValueChanged(ih);
}

static std::wstring winuiTextToControl(Ihandle* ih, const char* value)
{
  if (!value)
    value = "";

  if (ih->data->is_multiline && strchr(value, '\n') != nullptr)
  {
    value = iupStrReturnStr(value);
    iupStrToMac(const_cast<char*>(value));
  }

  return iupwinuiStringToWString(value);
}

static hstring winuiTextFaceName(const char* face)
{
  const char* mapped_name = iupFontGetWinName(face);
  return iupwinuiStringToHString(mapped_name ? mapped_name : face);
}

static void winuiTextReapplyFaces(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!aux || !reb || aux->faceRanges.empty())
    return;

  bool wasReadOnly = reb.IsReadOnly();
  if (wasReadOnly)
    reb.IsReadOnly(false);

  for (auto const& entry : aux->faceRanges)
  {
    if (entry.first.StartPosition() < entry.first.EndPosition())
    {
      auto cf = entry.first.CharacterFormat();
      cf.Name(entry.second);
      entry.first.CharacterFormat(cf);
    }
  }

  if (wasReadOnly)
    reb.IsReadOnly(true);
}

static void winuiTextForgetFaces(IupWinUITextAux* aux, int start, int end)
{
  std::vector<std::pair<ITextRange, hstring>> kept;
  for (auto const& entry : aux->faceRanges)
  {
    int s = entry.first.StartPosition();
    int e = entry.first.EndPosition();
    if (e <= start || s >= end)
    {
      kept.push_back(entry);
      continue;
    }
    if (s < start)
    {
      ITextRange head = entry.first.GetClone();
      head.SetRange(s, start);
      kept.emplace_back(head, entry.second);
    }
    if (e > end)
    {
      ITextRange tail = entry.first.GetClone();
      tail.SetRange(end, e);
      kept.emplace_back(tail, entry.second);
    }
  }
  aux->faceRanges.swap(kept);
}

static int winuiTextSetValueAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return 0;

  ih->data->disable_callbacks = 1;

  if (aux->isSpin)
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
    {
      if (!aux->spinauto && aux->spinStep > 0)
      {
        double dval = 0;
        if (value)
          iupStrToDouble(value, &dval);
        nb.Value(dval);
      }
      else
      {
        int val = 0;
        if (value)
          iupStrToInt(value, &val);
        nb.Value(static_cast<double>(val));
      }
    }
  }
  else if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
      pb.Password(iupwinuiStringToHString(value ? value : ""));
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      bool wasReadOnly = reb.IsReadOnly();
      if (wasReadOnly)
        reb.IsReadOnly(false);
      reb.Document().SetText(TextSetOptions::None, hstring(winuiTextToControl(ih, value)));
      if (wasReadOnly)
        reb.IsReadOnly(true);
    }
    aux->faceRanges.clear();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    std::wstring text = winuiTextToControl(ih, value);
    if (tb)
      tb.Text(hstring(text));
    aux->savedText = text;
  }

  ih->data->disable_callbacks = 0;

  return 0;
}

static char* winuiTextGetValueAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return nullptr;

  if (aux->isSpin)
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
    {
      if (!aux->spinauto && aux->spinStep > 0)
        return iupStrReturnDouble(nb.Value());
      else
        return iupStrReturnInt(static_cast<int>(nb.Value()));
    }
  }
  else if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
      return iupwinuiHStringToString(pb.Password());
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      hstring text;
      reb.Document().GetText(TextGetOptions::None, text);
      uint32_t len = text.size();
      char* str;
      if (len > 0 && text.c_str()[len - 1] == L'\r')
        str = iupwinuiHStringToString(hstring(std::wstring_view(text.c_str(), len - 1)));
      else
        str = iupwinuiHStringToString(text);
      iupStrToUnix(str);
      return str;
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      char* str = iupwinuiHStringToString(tb.Text());
      if (!str)
        return const_cast<char*>("");
      if (ih->data->is_multiline)
        iupStrToUnix(str);
      return str;
    }
  }

  return nullptr;
}

#define IUPWINUI_TEXT_SCROLLEND -2

static void winuiTextScrollPending(IupWinUITextAux* aux, RichEditBox const& reb)
{
  int scroll = aux->pendingScroll;
  bool top = aux->pendingScrollTop;
  if (scroll == -1 || aux->displayFrozen || !reb.IsLoaded())
    return;

  aux->pendingScroll = -1;
  aux->pendingScrollTop = false;
  reb.UpdateLayout();

  if (scroll == IUPWINUI_TEXT_SCROLLEND)
  {
    ScrollViewer sv = iupwinuiFindScrollViewer(reb);
    if (sv)
      sv.ChangeView(nullptr, sv.ScrollableHeight(), nullptr, true);
  }
  else if (top)
  {
    ScrollViewer sv = iupwinuiFindScrollViewer(reb);
    if (sv)
    {
      Windows::Foundation::Rect rect;
      int hit = 0;
      reb.Document().Selection().SetRange(scroll, scroll);
      reb.Document().GetRange(scroll, scroll).GetRect(PointOptions::ClientCoordinates | PointOptions::Start, rect, hit);
      sv.ChangeView(nullptr, sv.VerticalOffset() + rect.Y, nullptr, true);
    }
  }
  else
    reb.Document().GetRange(scroll, scroll).ScrollIntoView(PointOptions::Start);
}

static void winuiTextThawDisplay(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->displayFrozen)
    return;

  aux->displayFrozen = false;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return;

  reb.Document().ApplyDisplayUpdates();
  winuiTextScrollPending(aux, reb);
}

/* a rendered RichEditBox updates its whole display on every text change; changes made in one pass of the main loop share one update */
static void winuiTextFreezeDisplay(Ihandle* ih, IupWinUITextAux* aux, RichEditBox const& reb)
{
  if (aux->displayFrozen)
    return;

  Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  if (!dq)
    return;

  reb.Document().BatchDisplayUpdates();
  aux->displayFrozen = true;
  dq.TryEnqueue([ih]() {
    if (iupObjectCheck(ih) && ih->handle)
      winuiTextThawDisplay(ih);
  });
}

static void winuiTextQueueScrollEnd(Ihandle* ih, IupWinUITextAux* aux)
{
  if (aux->scrollEndQueued)
    return;

  Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  if (!dq)
    return;

  aux->scrollEndQueued = true;
  dq.TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, [ih]() {
    if (!iupObjectCheck(ih) || !ih->handle)
      return;
    auto* a = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!a || !tb)
      return;
    a->scrollEndQueued = false;
    tb.UpdateLayout();
    ScrollViewer sv = iupwinuiFindScrollViewer(tb);
    if (sv)
      sv.ChangeView(nullptr, sv.ScrollableHeight(), nullptr, true);
  });
}

static int winuiTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin)
    return 0;

  if (!value)
    value = "";

  ih->data->disable_callbacks = 1;

  if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
    {
      std::wstring newText(pb.Password().c_str());
      newText += iupwinuiStringToHString(value).c_str();
      pb.Password(hstring(newText));
    }
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      bool wasReadOnly = reb.IsReadOnly();
      if (wasReadOnly)
        reb.IsReadOnly(false);

      winuiTextFreezeDisplay(ih, aux, reb);

      auto doc = reb.Document();
      int32_t endPos = doc.GetRange(0, 0).StoryLength();

      std::wstring appendStr;
      if (ih->data->append_newline && endPos > 1)
        appendStr = L"\r";
      appendStr += winuiTextToControl(ih, value);

      auto range = doc.GetRange(endPos, endPos);
      range.SetText(TextSetOptions::None, hstring(appendStr));
      range.CharacterFormat().SetClone(doc.GetDefaultCharacterFormat());
      auto newline = appendStr.find(L'\r');
      if (newline != std::wstring::npos)
        doc.GetRange(endPos + static_cast<int32_t>(newline) + 1, range.EndPosition()).ParagraphFormat().SetClone(doc.GetDefaultParagraphFormat());
      winuiTextForgetFaces(aux, range.StartPosition(), range.EndPosition());

      if (wasReadOnly)
        reb.IsReadOnly(true);

      if (ih->data->append_scroll)
      {
        int32_t caret = doc.GetRange(0, 0).StoryLength() - 1;
        doc.Selection().SetRange(caret, caret);
        aux->pendingScroll = IUPWINUI_TEXT_SCROLLEND;
        aux->pendingScrollTop = false;
        winuiTextScrollPending(aux, reb);
      }
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      int32_t len = static_cast<int32_t>(tb.Text().size());
      int32_t selStart = tb.SelectionStart(), selLength = tb.SelectionLength();
      bool wasReadOnly = tb.IsReadOnly();
      std::wstring add;

      if (aux->isMultiline && ih->data->append_newline && len > 0)
        add = L"\r";
      add += winuiTextToControl(ih, value);

      if (wasReadOnly)
        tb.IsReadOnly(false);
      tb.Select(len, 0);
      tb.SelectedText(hstring(add));
      if (wasReadOnly)
        tb.IsReadOnly(true);

      if (aux->savedText.size() == static_cast<size_t>(len))
        aux->savedText += add;
      else
        aux->savedText = std::wstring(tb.Text().c_str());

      if (aux->isMultiline && ih->data->append_scroll)
      {
        tb.Select(len + static_cast<int32_t>(add.size()), 0);
        winuiTextQueueScrollEnd(ih, aux);
      }
      else
        tb.Select(selStart, selLength);
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static int winuiTextSetAutoCorrectAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isPassword || aux->isSpin)
    return 1;

  bool enable = iupStrBoolean(value) ? true : false;
  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      reb.IsSpellCheckEnabled(enable);
      reb.IsTextPredictionEnabled(enable);
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      tb.IsSpellCheckEnabled(enable);
      tb.IsTextPredictionEnabled(enable);
    }
  }
  return 1;
}

static int winuiTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isPassword)
    return 0;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.IsReadOnly(iupStrBoolean(value));
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.IsReadOnly(iupStrBoolean(value));
  }

  return 0;
}

static char* winuiTextGetScrollVisibleAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isPassword || aux->isSpin)
    return const_cast<char*>("NO");
  if (!ih->data->is_multiline)
    return const_cast<char*>("NO");

  ScrollViewer sv = nullptr;
  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb) sv = iupwinuiFindScrollViewer(reb);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb) sv = iupwinuiFindScrollViewer(tb);
  }
  return iupwinuiScrollViewerVisible(sv);
}

static char* winuiTextGetReadOnlyAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isPassword || aux->isSpin)
    return nullptr;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      return iupStrReturnBoolean(reb.IsReadOnly());
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      return iupStrReturnBoolean(tb.IsReadOnly());
  }

  return nullptr;
}

static char* winuiTextGetLineValueAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isPassword || aux->isSpin)
    return nullptr;

  hstring fullText;
  int caretPos = 0;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    hstring val;
    reb.Document().GetText(winrt::Microsoft::UI::Text::TextGetOptions::None, val);
    fullText = val;
    auto sel = reb.Document().Selection();
    caretPos = sel.StartPosition();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    fullText = tb.Text();
    caretPos = tb.SelectionStart();
  }

  std::wstring text(fullText.c_str(), fullText.size());
  if (text.empty())
    return nullptr;

  int lineStart = caretPos;
  while (lineStart > 0 && text[lineStart - 1] != L'\r' && text[lineStart - 1] != L'\n')
    lineStart--;

  int lineEnd = caretPos;
  int len = static_cast<int>(text.size());
  while (lineEnd < len && text[lineEnd] != L'\r' && text[lineEnd] != L'\n')
    lineEnd++;

  std::wstring line = text.substr(lineStart, lineEnd - lineStart);
  return iupwinuiHStringToString(hstring(line));
}

static int winuiTextSetActiveAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return 0;

  bool enabled = iupStrBoolean(value);

  if (aux->isSpin)
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
      nb.IsEnabled(enabled);
  }
  else if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
      pb.IsEnabled(enabled);
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.IsEnabled(enabled);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.IsEnabled(enabled);
  }

  return 0;
}

static const char* winuiTextFindLinkUrl(Ihandle* ih, int pos);

static int winuiTextGetPosFromPoint(Ihandle* ih, Windows::Foundation::Point point)
{
  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return -1;

  try
  {
    auto doc = reb.Document();
    auto range = doc.GetRangeFromPoint(point, PointOptions::ClientCoordinates);
    if (!range)
      return -1;

    return range.StartPosition();
  }
  catch (...)
  {
    return -1;
  }
}

static void winuiTextLinkTapped(Ihandle* ih, Windows::Foundation::Point point)
{
  int pos = winuiTextGetPosFromPoint(ih, point);
  if (pos < 0)
    return;

  const char* url = winuiTextFindLinkUrl(ih, pos);
  if (url)
  {
    IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "LINK_CB"));
    if (cb)
    {
      int ret = cb(ih, const_cast<char*>(url));
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_DEFAULT)
        iupTextOpenLink(ih, url);
    }
    else
      iupTextOpenLink(ih, url);
  }
}

static void winuiTextLinkPointerMoved(Ihandle* ih, Windows::Foundation::Point clientPoint, Windows::Foundation::Point hostPoint)
{
  using namespace Microsoft::UI::Input;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return;

  int pos = winuiTextGetPosFromPoint(ih, clientPoint);
  const char* url = (pos >= 0) ? winuiTextFindLinkUrl(ih, pos) : nullptr;
  InputSystemCursorShape shape = url ? InputSystemCursorShape::Hand : InputSystemCursorShape::IBeam;

  auto elements = VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, reb.as<UIElement>());
  for (auto const& elem : elements)
  {
    auto protectedUI = elem.try_as<Microsoft::UI::Xaml::IUIElementProtected>();
    if (protectedUI)
    {
      protectedUI.ProtectedCursor(InputSystemCursor::Create(shape));
      break;
    }
  }
}

static int winuiTextCharToUnit(Ihandle* ih, int pos);

static int winuiTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return -1;

  double scale = iupwinuiGetScale(ih);
  Windows::Foundation::Point point{static_cast<float>(x / scale), static_cast<float>(y / scale)};

  if (aux->isMultiline && winuiGetHandle<RichEditBox>(ih))
  {
    int pos = winuiTextGetPosFromPoint(ih, point);
    return pos < 0 ? pos : winuiTextUnitToChar(ih, pos);
  }

  auto tb = winuiGetHandle<TextBox>(ih);
  if (!tb)
    return -1;

  /* character rects are relative to the text start: the content scroller plus the TextBox padding */
  if (auto content = iupwinuiFindScrollViewer(tb))
  {
    auto origin = content.TransformToVisual(tb).TransformPoint(Windows::Foundation::Point{0, 0});
    point.X -= origin.X;
    point.Y -= origin.Y;
  }
  point.X -= static_cast<float>(tb.Padding().Left);
  point.Y -= static_cast<float>(tb.Padding().Top);

  int count = static_cast<int>(tb.Text().size());
  int best = 0;
  float best_dist = -1;
  for (int pos = 0; pos <= count; pos++)
  {
    Windows::Foundation::Rect edge = (pos < count) ? tb.GetRectFromCharacterIndex(pos, false) : tb.GetRectFromCharacterIndex(count - 1, true);
    float dx = point.X > edge.X ? point.X - edge.X : edge.X - point.X;
    float dy = point.Y < edge.Y ? edge.Y - point.Y : (point.Y > edge.Y + edge.Height ? point.Y - (edge.Y + edge.Height) : 0);
    float dist = dy * 10000 + dx;
    if (best_dist < 0 || dist < best_dist)
    {
      best_dist = dist;
      best = pos;
    }
    if (count == 0)
      break;
  }
  return winuiTextUnitToChar(ih, best);
}

static int winuiTextMapMethod(Ihandle* ih)
{
  auto* aux = new IupWinUITextAux();
  int isPassword = iupAttribGetBoolean(ih, "PASSWORD");
  int isMultiline = ih->data->is_multiline;
  int isSpin = !isMultiline && !isPassword && iupAttribGetBoolean(ih, "SPIN");

  aux->isPassword = isPassword ? true : false;
  aux->isMultiline = isMultiline ? true : false;
  aux->isSpin = isSpin ? true : false;
  aux->spinauto = iupAttribGetBoolean(ih, "SPINAUTO") ? true : false;

  const char* value = iupAttribGet(ih, "VALUE");

  if (aux->isSpin)
  {
    NumberBox nb;
    nb.HorizontalAlignment(HorizontalAlignment::Left);
    nb.VerticalAlignment(VerticalAlignment::Top);
    nb.MinWidth(0);
    nb.MinHeight(0);
    nb.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
    nb.IsWrapEnabled(iupAttribGetBoolean(ih, "SPINWRAP") ? true : false);

    int spinMin = iupAttribGetInt(ih, "SPINMIN");
    int spinMax = iupAttribGetInt(ih, "SPINMAX");
    int spinInc = iupAttribGetInt(ih, "SPININC");
    int spinValue = iupAttribGetInt(ih, "SPINVALUE");

    if (spinMax == 0 && spinMin == 0)
      spinMax = 100;
    if (spinInc == 0)
      spinInc = 1;

    if (!aux->spinauto)
    {
      double actualMin = iupAttribGetDouble(ih, "_IUPWINUI_MASKFLOAT_MIN");
      double actualMax = iupAttribGetDouble(ih, "_IUPWINUI_MASKFLOAT_MAX");
      if (actualMax > actualMin)
      {

        int spinRange = spinMax - spinMin;
        if (spinRange <= 0) spinRange = 100;
        double step = (actualMax - actualMin) / static_cast<double>(spinRange) * static_cast<double>(spinInc);

        aux->spinStep = step;
        aux->spinActualMin = actualMin;

        iupAttribSetInt(ih, "_IUPWINUI_SPINMIN", spinMin);
        iupAttribSetInt(ih, "_IUPWINUI_SPINMAX", spinMax);

        nb.Minimum(actualMin);
        nb.Maximum(actualMax);
        nb.SmallChange(step);
        nb.LargeChange(step);

        {
          int precision = IupGetInt(nullptr, "DEFAULTPRECISION");
          if (precision <= 0) precision = 2;
          using IFmtOpts = winrt::Windows::Globalization::NumberFormatting::INumberFormatterOptions;
          auto opts = nb.NumberFormatter().as<IFmtOpts>();
          reinterpret_cast<winrt::impl::abi<IFmtOpts>::type*>(winrt::get_abi(opts))->put_FractionDigits(precision);
        }

        double dval = 0;
        if (value)
          iupStrToDouble(value, &dval);
        else
          dval = static_cast<double>(spinValue) * step + actualMin;
        nb.Value(dval);

        goto spin_events;
      }
    }

    nb.Minimum(static_cast<double>(spinMin));
    nb.Maximum(static_cast<double>(spinMax));
    nb.SmallChange(static_cast<double>(spinInc));
    nb.LargeChange(static_cast<double>(spinInc));

    if (value)
    {
      int val = 0;
      iupStrToInt(value, &val);
      nb.Value(static_cast<double>(val));
    }
    else
      nb.Value(static_cast<double>(spinValue));

    spin_events:

    aux->valueChangedToken = nb.ValueChanged([ih](NumberBox const& sender, NumberBoxValueChangedEventArgs const& args) {
      winuiTextSpinValueChanged(ih, sender, args);
    });

    aux->gotFocusToken = nb.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = nb.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 0);
    });

    aux->keyDownToken = nb.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    iupwinuiUpdateControlFont(ih, nb);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(nb);

    nb.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
      TextBox tb = winuiFindTextBox(sender.as<DependencyObject>());
      if (tb)
      {
        tb.ApplyTemplate();
        winuiRemoveDeleteButton(tb.as<DependencyObject>());
      }
    });

    winuiStoreHandle(ih, nb);
  }
  else if (aux->isPassword)
  {
    PasswordBox pb = PasswordBox();
    pb.HorizontalAlignment(HorizontalAlignment::Left);
    pb.VerticalAlignment(VerticalAlignment::Top);
    pb.MinWidth(0);
    pb.MinHeight(0);

    if (value)
      pb.Password(iupwinuiStringToHString(value));

    aux->textChangingToken = pb.PasswordChanging([ih](PasswordBox const&, PasswordBoxPasswordChangingEventArgs const&) {
      winuiTextChanging(ih);
    });

    aux->textChangedToken = pb.PasswordChanged([ih](IInspectable const&, RoutedEventArgs const&) {
      if (!winuiTextIsProgramChange(ih))
        winuiTextCallValueChanged(ih);
    });

    aux->gotFocusToken = pb.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = pb.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 0);
    });

    aux->keyDownToken = pb.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    iupwinuiUpdateControlFont(ih, pb);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(pb);

    winuiStoreHandle(ih, pb);
  }
  else if (ih->data->has_formatting && isMultiline)
  {
    RichEditBox reb;
    reb.HorizontalAlignment(HorizontalAlignment::Left);
    reb.VerticalAlignment(VerticalAlignment::Top);
    reb.MinWidth(0);
    reb.MinHeight(0);
    reb.SelectionFlyout(nullptr);
    reb.ContextFlyout(nullptr);

    if (iupAttribGetBoolean(ih, "WORDWRAP"))
    {
      reb.TextWrapping(TextWrapping::Wrap);
      reb.HorizontalAlignment(HorizontalAlignment::Stretch);
      ih->data->sb &= ~IUP_SB_HORIZ;
    }
    else
      reb.TextWrapping(TextWrapping::NoWrap);

    if (ih->data->sb & IUP_SB_HORIZ)
    {
      if (iupAttribGetBoolean(ih, "AUTOHIDE"))
        ScrollViewer::SetHorizontalScrollBarVisibility(reb, ScrollBarVisibility::Auto);
      else
        ScrollViewer::SetHorizontalScrollBarVisibility(reb, ScrollBarVisibility::Visible);
    }
    else
      ScrollViewer::SetHorizontalScrollBarVisibility(reb, ScrollBarVisibility::Disabled);

    if (ih->data->sb & IUP_SB_VERT)
    {
      if (iupAttribGetBoolean(ih, "AUTOHIDE"))
        ScrollViewer::SetVerticalScrollBarVisibility(reb, ScrollBarVisibility::Auto);
      else
        ScrollViewer::SetVerticalScrollBarVisibility(reb, ScrollBarVisibility::Visible);
    }
    else
      ScrollViewer::SetVerticalScrollBarVisibility(reb, ScrollBarVisibility::Disabled);

    aux->textChangingToken = reb.TextChanging([ih](RichEditBox const&, RichEditBoxTextChangingEventArgs const&) {
      winuiTextChanging(ih);
    });

    aux->textChangedToken = reb.TextChanged([ih](IInspectable const&, RoutedEventArgs const&) {
      winuiTextRichTextChanged(ih);
    });

    aux->selectionChangedToken = reb.SelectionChanged([ih](IInspectable const&, RoutedEventArgs const&) {
      winuiTextSelectionChanged(ih);
    });

    reb.CharacterReceived([ih](UIElement const&, CharacterReceivedRoutedEventArgs const& args) {
      wchar_t ch = args.Character();
      iupAttribSetInt(ih, "_IUPWINUI_RICH_KEY", (ch >= 32 && ch < 128) ? static_cast<int>(ch) : 0);
    });

    aux->gotFocusToken = reb.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = reb.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 0);
    });

    aux->keyDownToken = reb.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (args.Key() == Windows::System::VirtualKey::Insert)
      {
        bool cur = iupAttribGetBoolean(ih, "OVERWRITE");
        iupAttribSet(ih, "OVERWRITE", cur ? "NO" : "YES");
        auto reb = winuiGetHandle<RichEditBox>(ih);
        if (reb)
        {
          auto sel = reb.Document().Selection();
          if (!cur)
          {
            int32_t pos = sel.StartPosition();
            auto range = reb.Document().GetRange(pos, pos + 1);
            hstring rt;
            range.GetText(Microsoft::UI::Text::TextGetOptions::None, rt);
            if (!rt.empty() && rt[0] != L'\n')
              sel.SetRange(pos, pos + 1);
          }
        }
        args.Handled(true);
        return;
      }
      if (args.Key() == Windows::System::VirtualKey::Tab && ih->data->is_multiline &&
          !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))
      {
        if (iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        {
          auto reb = winuiGetHandle<RichEditBox>(ih);
          if (reb && !reb.IsReadOnly())
            reb.Document().Selection().SetText(TextSetOptions::None, L"\t");
        }
        args.Handled(true);
        return;
      }
      if (iupAttribGetBoolean(ih, "OVERWRITE"))
      {
        auto reb = winuiGetHandle<RichEditBox>(ih);
        if (reb)
        {
          auto sel = reb.Document().Selection();
          if (sel.Length() == 0)
          {
            int32_t pos = sel.StartPosition();
            auto range = reb.Document().GetRange(pos, pos + 1);
            hstring rt;
            range.GetText(Microsoft::UI::Text::TextGetOptions::None, rt);
            if (!rt.empty() && rt[0] != L'\n' && rt[0] != L'\r' && winuiTextIsOverwriteKey(args.Key()))
              sel.SetRange(pos, pos + 1);
          }
        }
      }
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    reb.AddHandler(UIElement::PointerReleasedEvent(), winrt::box_value(
      PointerEventHandler([ih](IInspectable const& sender, PointerRoutedEventArgs const& args) {
        auto pt = args.GetCurrentPoint(sender.as<UIElement>());
        if (pt.Properties().PointerUpdateKind() == Microsoft::UI::Input::PointerUpdateKind::LeftButtonReleased)
          winuiTextLinkTapped(ih, pt.Position());
      })), true);

    reb.AddHandler(UIElement::PointerMovedEvent(), winrt::box_value(
      PointerEventHandler([ih](IInspectable const& sender, PointerRoutedEventArgs const& args) {
        auto clientPt = args.GetCurrentPoint(sender.as<UIElement>()).Position();
        auto hostPt = args.GetCurrentPoint(nullptr).Position();
        winuiTextLinkPointerMoved(ih, clientPt, hostPt);
      })), true);

    iupwinuiUpdateControlFont(ih, reb);

    reb.ClearValue(Control::FontSizeProperty());

    {
      auto doc = reb.Document();
      auto dcf = doc.GetDefaultCharacterFormat();
      int fontSize = 0;
      char* szStr = iupGetFontSizeAttrib(ih);
      if (szStr && iupStrToInt(szStr, &fontSize))
      {
        if (fontSize < 0)
          fontSize = (-fontSize) * 72 / static_cast<int>(iupdrvGetScreenDpi());
        dcf.Size(static_cast<float>(fontSize));
      }
      char* fontFace = iupGetFontFaceAttrib(ih);
      if (fontFace)
        dcf.Name(iupwinuiStringToHString(fontFace));
      doc.SetDefaultCharacterFormat(dcf);
    }

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(reb);

    reb.IsSpellCheckEnabled(false);
    reb.IsTextPredictionEnabled(false);
    reb.ApplyTemplate();

    reb.Loaded([ih](IInspectable const& sender, RoutedEventArgs const&) {
      winuiTextSetScrollBarArrowCursors(sender.as<DependencyObject>());
      if (iupObjectCheck(ih))
      {
        auto* loaded_aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
        if (loaded_aux)
          winuiTextScrollPending(loaded_aux, sender.as<RichEditBox>());
      }
      Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
      if (dq)
        dq.TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, [ih]() {
          if (iupObjectCheck(ih))
            winuiTextReapplyFaces(ih);
        });
    });

    winuiStoreHandle(ih, reb);
    aux->isFormatted = true;
  }
  else
  {
    TextBox tb = TextBox();
    tb.HorizontalAlignment(HorizontalAlignment::Left);
    tb.VerticalAlignment(VerticalAlignment::Top);
    tb.MinWidth(0);
    tb.MinHeight(0);

    if (aux->isMultiline)
    {
      tb.AcceptsReturn(true);

      if (iupAttribGetBoolean(ih, "WORDWRAP"))
      {
        tb.TextWrapping(TextWrapping::Wrap);
        tb.HorizontalAlignment(HorizontalAlignment::Stretch);
        ih->data->sb &= ~IUP_SB_HORIZ;
      }
      else
        tb.TextWrapping(TextWrapping::NoWrap);

      if (ih->data->sb & IUP_SB_HORIZ)
      {
        if (iupAttribGetBoolean(ih, "AUTOHIDE"))
          ScrollViewer::SetHorizontalScrollBarVisibility(tb, ScrollBarVisibility::Auto);
        else
          ScrollViewer::SetHorizontalScrollBarVisibility(tb, ScrollBarVisibility::Visible);
      }
      else
        ScrollViewer::SetHorizontalScrollBarVisibility(tb, ScrollBarVisibility::Disabled);

      if (ih->data->sb & IUP_SB_VERT)
      {
        if (iupAttribGetBoolean(ih, "AUTOHIDE"))
          ScrollViewer::SetVerticalScrollBarVisibility(tb, ScrollBarVisibility::Auto);
        else
          ScrollViewer::SetVerticalScrollBarVisibility(tb, ScrollBarVisibility::Visible);
      }
      else
        ScrollViewer::SetVerticalScrollBarVisibility(tb, ScrollBarVisibility::Disabled);

      tb.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
        winuiTextSetScrollBarArrowCursors(sender.as<DependencyObject>());
      });
    }

    if (!iupAttribGetBoolean(ih, "BORDER"))
    {
      tb.BorderThickness(Thickness{0, 0, 0, 0});
      tb.Padding(Thickness{0, 0, 0, 0});
    }

    if (!ih->data->is_multiline)
    {
      tb.Loaded([](IInspectable const& sender, RoutedEventArgs const&) {
        TextBox box = sender.as<TextBox>();
        box.ApplyTemplate();
        winuiRemoveDeleteButton(box.as<DependencyObject>());
      });
    }

    int isReadOnly = iupAttribGetBoolean(ih, "READONLY");
    tb.IsReadOnly(isReadOnly ? true : false);
    tb.IsSpellCheckEnabled(false);
    tb.IsTextPredictionEnabled(false);

    if (value)
    {
      tb.Text(iupwinuiStringToHString(value));
      aux->savedText = iupwinuiStringToWString(value);
    }

    aux->beforeTextChangingToken = tb.BeforeTextChanging([ih](TextBox const& sender, TextBoxBeforeTextChangingEventArgs const& args) {
      winuiTextBeforeTextChanging(ih, sender, args);
    });

    aux->textChangingToken = tb.TextChanging([ih](TextBox const&, TextBoxTextChangingEventArgs const&) {
      winuiTextChanging(ih);
    });

    aux->textChangedToken = tb.TextChanged([ih](IInspectable const&, TextChangedEventArgs const&) {
      winuiTextBoxTextChanged(ih);
    });

    aux->selectionChangedToken = tb.SelectionChanged([ih](IInspectable const&, RoutedEventArgs const&) {
      winuiTextSelectionChanged(ih);
    });

    aux->gotFocusToken = tb.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 1);
    });

    aux->lostFocusToken = tb.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
      iupwinuiFocusInOutEvent(ih, 0);
    });

    aux->keyDownToken = tb.PreviewKeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
      if (args.Key() == Windows::System::VirtualKey::Insert)
      {
        bool cur = iupAttribGetBoolean(ih, "OVERWRITE");
        iupAttribSet(ih, "OVERWRITE", cur ? "NO" : "YES");
        args.Handled(true);
        return;
      }
      if (iupAttribGetBoolean(ih, "OVERWRITE") && winuiTextIsOverwriteKey(args.Key()))
      {
        auto tbox = winuiGetHandle<TextBox>(ih);
        if (tbox && tbox.SelectionLength() == 0)
        {
          int start = tbox.SelectionStart();
          hstring text = tbox.Text();
          if (start < static_cast<int>(text.size()) && text[start] != L'\r' && text[start] != L'\n')
            tbox.Select(start, 1);
        }
      }
      if (args.Key() == Windows::System::VirtualKey::Tab && ih->data->is_multiline &&
          !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000))
      {
        if (iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        {
          auto tbox = winuiGetHandle<TextBox>(ih);
          if (tbox && !tbox.IsReadOnly())
          {
            int start = tbox.SelectionStart();
            std::wstring text(tbox.Text().c_str());
            text.replace(start, tbox.SelectionLength(), L"\t");
            tbox.Text(hstring(text));
            tbox.Select(start + 1, 0);
          }
        }
        args.Handled(true);
        return;
      }
      if (!iupwinuiKeyEvent(ih, static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0, 1))
        args.Handled(true);
    });

    iupwinuiUpdateControlFont(ih, tb);

    Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
    if (parentCanvas)
      parentCanvas.Children().Append(tb);

    winuiStoreHandle(ih, tb);
  }

  winuiSetAux(ih, IUPWINUI_TEXT_AUX, aux);

  iupwinuiAttachPointerEvents(ih, winuiGetHandle<UIElement>(ih), &aux->pointerHandlers);
  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(winuiTextConvertXYToPos));

  winuiGetHandle<UIElement>(ih).AddHandler(UIElement::PointerWheelChangedEvent(), winrt::box_value(
    PointerEventHandler([ih](IInspectable const& sender, PointerRoutedEventArgs const& args) {
      auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, "WHEEL_CB"));
      if (!cb)
        return;
      auto point = args.GetCurrentPoint(sender.as<UIElement>());
      int delta = point.Properties().MouseWheelDelta();
      if (delta == 0 || point.Properties().IsHorizontalMouseWheel())
        return;
      int x, y;
      iupwinuiPointerToPixel(ih, point.Position(), &x, &y);
      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupwinuiButtonKeySetStatus(iupwinuiGetModifierKeys(), 0, status, 0);
      args.Handled(true);
      if (cb(ih, static_cast<float>(delta) / 120.0f, x, y, status) == IUP_CLOSE)
        IupExitLoop();
    })), true);

  if (ih->data->has_formatting)
  {
    iupAttribSet(ih, "_IUPWINUI_FONTUPDATECHECK", "1");
    iupUpdateFontAttrib(ih);
  }

  iupTextUpdateFormatTags(ih);

  if (!iupAttribGetBoolean(ih, "CANFOCUS"))
    iupwinuiSetCanFocus(ih->handle, 0);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

static void winuiTextUnMapMethod(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);

  if (ih->handle && aux)
  {
    iupwinuiDetachPointerEvents(winuiGetHandle<UIElement>(ih), &aux->pointerHandlers);

    if (aux->isSpin)
    {
      auto nb = winuiGetHandle<NumberBox>(ih);
      if (nb)
      {
        if (aux->valueChangedToken)
          nb.ValueChanged(aux->valueChangedToken);
        if (aux->gotFocusToken)
          nb.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          nb.LostFocus(aux->lostFocusToken);
        if (aux->keyDownToken)
          nb.PreviewKeyDown(aux->keyDownToken);
      }
    }
    else if (aux->isPassword)
    {
      auto pb = winuiGetHandle<PasswordBox>(ih);
      if (pb)
      {
        if (aux->textChangingToken)
          pb.PasswordChanging(aux->textChangingToken);
        if (aux->textChangedToken)
          pb.PasswordChanged(aux->textChangedToken);
        if (aux->gotFocusToken)
          pb.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          pb.LostFocus(aux->lostFocusToken);
        if (aux->keyDownToken)
          pb.PreviewKeyDown(aux->keyDownToken);
      }
    }
    else if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        if (aux->textChangingToken)
          reb.TextChanging(aux->textChangingToken);
        if (aux->textChangedToken)
          reb.TextChanged(aux->textChangedToken);
        if (aux->selectionChangedToken)
          reb.SelectionChanged(aux->selectionChangedToken);
        if (aux->gotFocusToken)
          reb.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          reb.LostFocus(aux->lostFocusToken);
        if (aux->keyDownToken)
          reb.PreviewKeyDown(aux->keyDownToken);
        if (aux->tappedToken)
          reb.Tapped(aux->tappedToken);
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        if (aux->beforeTextChangingToken)
          tb.BeforeTextChanging(aux->beforeTextChangingToken);
        if (aux->textChangingToken)
          tb.TextChanging(aux->textChangingToken);
        if (aux->textChangedToken)
          tb.TextChanged(aux->textChangedToken);
        if (aux->selectionChangedToken)
          tb.SelectionChanged(aux->selectionChangedToken);
        if (aux->gotFocusToken)
          tb.GotFocus(aux->gotFocusToken);
        if (aux->lostFocusToken)
          tb.LostFocus(aux->lostFocusToken);
        if (aux->keyDownToken)
          tb.PreviewKeyDown(aux->keyDownToken);
      }
    }
  }

  bool isSpin = aux ? aux->isSpin : false;
  bool isPassword = aux ? aux->isPassword : false;
  bool isFormatted = aux ? aux->isFormatted : false;
  winuiFreeAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);

  iupwinuiRemoveFromParent(ih);

  if (isSpin)
    winuiReleaseHandle<NumberBox>(ih);
  else if (isPassword)
    winuiReleaseHandle<PasswordBox>(ih);
  else if (isFormatted)
    winuiReleaseHandle<RichEditBox>(ih);
  else
    winuiReleaseHandle<TextBox>(ih);

  iupwinuiReleaseStateBrushes(ih);
}

static int winuiTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isSpin)
    return 1;

  int val = 0;
  iupStrToInt(value, &val);

  if (!aux->spinauto && aux->spinStep > 0)
    iupAttribSetInt(ih, "_IUPWINUI_SPINMIN", val);
  else
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
      nb.Minimum(static_cast<double>(val));
  }

  return 1;
}

static int winuiTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isSpin)
    return 1;

  int val = 100;
  iupStrToInt(value, &val);

  if (!aux->spinauto && aux->spinStep > 0)
    iupAttribSetInt(ih, "_IUPWINUI_SPINMAX", val);
  else
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
      nb.Maximum(static_cast<double>(val));
  }

  return 1;
}

static int winuiTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isSpin)
    return 1;

  if (!aux->spinauto && aux->spinStep > 0)
    return 1;

  int val = 1;
  iupStrToInt(value, &val);

  auto nb = winuiGetHandle<NumberBox>(ih);
  if (nb)
  {
    nb.SmallChange(static_cast<double>(val));
    nb.LargeChange(static_cast<double>(val));
  }

  return 1;
}

static int winuiTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isSpin)
    return 1;

  int val = 0;
  iupStrToInt(value, &val);

  if (!aux->spinauto && aux->spinStep > 0)
    return 1;

  auto nb = winuiGetHandle<NumberBox>(ih);
  if (nb)
  {
    ih->data->disable_callbacks = 1;
    nb.Value(static_cast<double>(val));
    ih->data->disable_callbacks = 0;
  }

  return 1;
}

static char* winuiTextGetSpinValueAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isSpin)
    return nullptr;

  auto nb = winuiGetHandle<NumberBox>(ih);
  if (nb)
  {
    if (!aux->spinauto && aux->spinStep > 0)
      return iupStrReturnInt(static_cast<int>(round((nb.Value() - aux->spinActualMin) / aux->spinStep)));
    else
      return iupStrReturnInt(static_cast<int>(nb.Value()));
  }

  return nullptr;
}

static float winui_multiline_border_height = -1;
static int winui_border_x = -1;
static int winui_border_y = -1;

static void winuiTextMeasureBorderMetrics()
{
  if (winui_border_x >= 0)
    return;

  float border_v = 0;
  float border_h = 0;
  auto resources = Application::Current().Resources();

  auto borderKey = box_value(L"TextControlBorderThemeThickness");
  if (resources.HasKey(borderKey))
  {
    auto bt = unbox_value<Thickness>(resources.Lookup(borderKey));
    border_v += static_cast<float>(bt.Top + bt.Bottom);
    border_h += static_cast<float>(bt.Left + bt.Right);
  }

  auto paddingKey = box_value(L"TextControlThemePadding");
  if (resources.HasKey(paddingKey))
  {
    auto pd = unbox_value<Thickness>(resources.Lookup(paddingKey));
    border_v += static_cast<float>(pd.Top + pd.Bottom);
    border_h += static_cast<float>(pd.Left + pd.Right);
  }

  winui_multiline_border_height = border_v;
  if (winui_multiline_border_height < 2) winui_multiline_border_height = 6;

  winui_border_x = static_cast<int>(ceil(border_h));
  winui_border_y = static_cast<int>(ceil(border_v));
  if (winui_border_x < 6) winui_border_x = 6;
  if (winui_border_y < 6) winui_border_y = 6;
}

extern "C" IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  winuiTextMeasureBorderMetrics();

  double scale = iupwinuiGetScale(ih);

  if (ih->data && ih->data->is_multiline)
  {
    int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");

    *w += static_cast<int>(ceil(winui_border_x * scale));

    if (visiblelines > 0)
    {
      int char_height;
      iupdrvFontGetCharSize(ih, nullptr, &char_height);

      float line_height_f = iupwinuiFontGetMultilineLineHeightF(ih);

      *h -= char_height * visiblelines;
      *h += static_cast<int>(ceil(winui_multiline_border_height * scale + line_height_f * visiblelines));
    }
    else
    {
      *h += static_cast<int>(ceil(winui_multiline_border_height * scale));
    }
  }
  else
  {
    *w += static_cast<int>(ceil(winui_border_x * scale));
    *h += static_cast<int>(ceil(winui_border_y * scale));
  }
}

extern "C" IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
  (void)h;
  /* two spin buttons at 32 DIP each, from NumberBoxSpinButtonStyle MinWidth */
  *w += static_cast<int>(ceil(64 * iupwinuiGetScale(ih)));
}

static int winuiTextLinColToPos(ITextDocument const& doc, int lin, int col);

static int winuiTextStringLinColToPos(const wchar_t* text, int textLen, int lin, int col)
{
  int currentLine = 1;
  int lineStart = 0;

  while (currentLine < lin && lineStart < textLen)
  {
    if (text[lineStart] == L'\r')
      currentLine++;
    lineStart++;
  }

  int lineLen = 0;
  int p = lineStart;
  while (p < textLen && text[p] != L'\r')
  {
    lineLen++;
    p++;
  }

  col--;
  if (col < 0) col = 0;
  col = iupStrUtf16CharToUnit(reinterpret_cast<const unsigned short*>(text + lineStart), lineLen, col);

  return lineStart + col;
}

static void winuiTextStringPosToLinCol(const wchar_t* text, int textLen, int pos, int* lin, int* col)
{
  if (pos > textLen)
    pos = textLen;
  if (pos < 0)
    pos = 0;

  int currentLine = 1;
  int lineStart = 0;

  for (int i = 0; i < pos; i++)
  {
    if (text[i] == L'\r')
    {
      currentLine++;
      lineStart = i + 1;
    }
  }

  *lin = currentLine;
  *col = iupStrUtf16UnitToChar(reinterpret_cast<const unsigned short*>(text + lineStart), textLen - lineStart, pos - lineStart) + 1;
}

static hstring winuiTextNativeText(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  hstring text;
  if (aux && aux->isFormatted)
  {
    if (auto reb = winuiGetHandle<RichEditBox>(ih))
      reb.Document().GetText(TextGetOptions::None, text);
  }
  else if (auto tb = winuiGetHandle<TextBox>(ih))
    text = tb.Text();
  return text;
}

static int winuiTextUnitToChar(Ihandle* ih, int unit)
{
  return iupwinuiStrUnitToChar(winuiTextNativeText(ih), unit);
}

static int winuiTextCharToUnit(Ihandle* ih, int pos)
{
  return iupwinuiStrCharToUnit(winuiTextNativeText(ih), pos);
}

static void winuiTextLinColToUnit(Ihandle* ih, int lin, int col, int* pos)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
  {
    *pos = 0;
    return;
  }

  if (!ih->data->is_multiline)
  {
    *pos = winuiTextCharToUnit(ih, col - 1 < 0 ? 0 : col - 1);
    return;
  }

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      *pos = winuiTextLinColToPos(reb.Document(), lin, col);
    else
      *pos = 0;
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      hstring text = tb.Text();
      *pos = winuiTextStringLinColToPos(text.c_str(), static_cast<int>(text.size()), lin, col);
    }
    else
      *pos = 0;
  }
}

static void winuiTextUnitToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  if (!ih->data->is_multiline)
  {
    *lin = 1;
    *col = winuiTextUnitToChar(ih, pos) + 1;
    return;
  }

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      hstring text;
      reb.Document().GetText(TextGetOptions::None, text);
      winuiTextStringPosToLinCol(text.c_str(), static_cast<int>(text.size()), pos, lin, col);
    }
    else
    {
      *lin = 0;
      *col = 0;
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      hstring text = tb.Text();
      winuiTextStringPosToLinCol(text.c_str(), static_cast<int>(text.size()), pos, lin, col);
    }
    else
    {
      *lin = 0;
      *col = 0;
    }
  }
}

extern "C" IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  winuiTextLinColToUnit(ih, lin, col, pos);
  *pos = winuiTextUnitToChar(ih, *pos);
}

extern "C" IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  winuiTextUnitToLinCol(ih, winuiTextCharToUnit(ih, pos), lin, col);
}

extern "C" IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih)
{
  (void)ih;
  return nullptr;
}

extern "C" IUP_SDK_API void iupdrvTextAddFormatTagStopBulk(Ihandle* ih, void* state)
{
  (void)ih;
  (void)state;
}

static int winuiTextLinColToPos(ITextDocument const& doc, int lin, int col)
{
  hstring text;
  doc.GetText(TextGetOptions::None, text);
  return winuiTextStringLinColToPos(text.c_str(), static_cast<int>(text.size()), lin, col);
}

static void winuiTextParseCharacterFormat(Ihandle* formattag, ITextRange const& range)
{
  auto cf = range.CharacterFormat();
  bool changed = false;
  char* val;

  val = iupAttribGet(formattag, "BGCOLOR");
  if (val)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(val, &r, &g, &b))
    {
      Windows::UI::Color color;
      color.A = 255; color.R = r; color.G = g; color.B = b;
      cf.BackgroundColor(color);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "FGCOLOR");
  if (val)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(val, &r, &g, &b))
    {
      Windows::UI::Color color;
      color.A = 255; color.R = r; color.G = g; color.B = b;
      cf.ForegroundColor(color);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "ITALIC");
  if (val)
  {
    cf.Italic(iupStrBoolean(val) ? FormatEffect::On : FormatEffect::Off);
    changed = true;
  }

  val = iupAttribGet(formattag, "STRIKEOUT");
  if (val)
  {
    cf.Strikethrough(iupStrBoolean(val) ? FormatEffect::On : FormatEffect::Off);
    changed = true;
  }

  val = iupAttribGet(formattag, "UNDERLINE");
  if (val)
  {
    if (iupStrEqualNoCase(val, "SINGLE"))
      cf.Underline(UnderlineType::Single);
    else if (iupStrEqualNoCase(val, "DOUBLE"))
      cf.Underline(UnderlineType::Double);
    else if (iupStrEqualNoCase(val, "DOTTED"))
      cf.Underline(UnderlineType::Dotted);
    else
      cf.Underline(UnderlineType::None);
    changed = true;
  }

  val = iupAttribGet(formattag, "WEIGHT");
  if (val)
  {
    int weight = 400;
    if (iupStrEqualNoCase(val, "EXTRALIGHT")) weight = 200;
    else if (iupStrEqualNoCase(val, "LIGHT")) weight = 300;
    else if (iupStrEqualNoCase(val, "NORMAL")) weight = 400;
    else if (iupStrEqualNoCase(val, "SEMIBOLD")) weight = 600;
    else if (iupStrEqualNoCase(val, "BOLD")) weight = 700;
    else if (iupStrEqualNoCase(val, "EXTRABOLD")) weight = 800;
    else if (iupStrEqualNoCase(val, "HEAVY")) weight = 900;
    cf.Weight(weight);
    changed = true;
  }

  val = iupAttribGet(formattag, "PROTECTED");
  if (val)
  {
    cf.ProtectedText(iupStrBoolean(val) ? FormatEffect::On : FormatEffect::Off);
    changed = true;
  }

  val = iupAttribGet(formattag, "SMALLCAPS");
  if (val)
  {
    cf.SmallCaps(iupStrBoolean(val) ? FormatEffect::On : FormatEffect::Off);
    changed = true;
  }

  val = iupAttribGet(formattag, "FONTSIZE");
  if (val)
  {
    int size = 0;
    if (iupStrToInt(val, &size))
    {
      float fontSize;
      if (size > 0)
        fontSize = static_cast<float>(size);
      else
        fontSize = static_cast<float>(-size) * 72.0f / static_cast<float>(iupdrvGetScreenDpi());

      char* fontscale = iupAttribGet(formattag, "FONTSCALE");
      if (fontscale)
      {
        double scale = 0;
        if (iupStrEqualNoCase(fontscale, "XX-SMALL")) scale = 0.5787;
        else if (iupStrEqualNoCase(fontscale, "X-SMALL")) scale = 0.6944;
        else if (iupStrEqualNoCase(fontscale, "SMALL")) scale = 0.8333;
        else if (iupStrEqualNoCase(fontscale, "MEDIUM")) scale = 1.0;
        else if (iupStrEqualNoCase(fontscale, "LARGE")) scale = 1.2;
        else if (iupStrEqualNoCase(fontscale, "X-LARGE")) scale = 1.44;
        else if (iupStrEqualNoCase(fontscale, "XX-LARGE")) scale = 1.728;
        else iupStrToDouble(fontscale, &scale);

        if (scale > 0)
          fontSize = static_cast<float>(fontSize * scale);
      }

      cf.Size(fontSize);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "FONTFACE");
  if (val)
  {
    cf.Name(winuiTextFaceName(val));
    changed = true;
  }

  val = iupAttribGet(formattag, "LINK");
  if (val)
  {
    if (!iupAttribGet(formattag, "FGCOLOR"))
    {
      Windows::UI::Color blue;
      blue.A = 255; blue.R = 0; blue.G = 0; blue.B = 255;
      cf.ForegroundColor(blue);
    }

    if (!iupAttribGet(formattag, "UNDERLINE"))
      cf.Underline(UnderlineType::Single);

    changed = true;
  }

  if (changed)
    range.CharacterFormat(cf);
}

static void winuiTextParseParagraphFormat(Ihandle* formattag, ITextRange const& range)
{
  auto pf = range.ParagraphFormat();
  bool changed = false;
  char* val;
  float pixelToPoint = 72.0f / static_cast<float>(iupdrvGetScreenDpi());

  val = iupAttribGet(formattag, "UNITS");
  if (val && iupStrEqualNoCase(val, "TWIPS"))
    pixelToPoint = 1.0f / 20.0f;

  val = iupAttribGet(formattag, "ALIGNMENT");
  if (val)
  {
    if (iupStrEqualNoCase(val, "JUSTIFY"))
      pf.Alignment(ParagraphAlignment::Justify);
    else if (iupStrEqualNoCase(val, "RIGHT"))
      pf.Alignment(ParagraphAlignment::Right);
    else if (iupStrEqualNoCase(val, "CENTER"))
      pf.Alignment(ParagraphAlignment::Center);
    else
      pf.Alignment(ParagraphAlignment::Left);
    changed = true;
  }

  val = iupAttribGet(formattag, "INDENT");
  if (val)
  {
    int ival = 0;
    if (iupStrToInt(val, &ival))
    {
      float leftIndent = static_cast<float>(ival) * pixelToPoint;

      char* indentRight = iupAttribGet(formattag, "INDENTRIGHT");
      int irval = ival;
      if (indentRight)
        iupStrToInt(indentRight, &irval);
      float rightIndent = static_cast<float>(irval) * pixelToPoint;

      float firstLineIndent = 0;
      char* indentOffset = iupAttribGet(formattag, "INDENTOFFSET");
      if (indentOffset)
      {
        int ioval = 0;
        iupStrToInt(indentOffset, &ioval);
        firstLineIndent = static_cast<float>(ioval) * pixelToPoint;
      }

      pf.SetIndents(firstLineIndent, leftIndent, rightIndent);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "SPACEBEFORE");
  if (val)
  {
    int ival = 0;
    if (iupStrToInt(val, &ival))
    {
      pf.SpaceBefore(static_cast<float>(ival) * pixelToPoint);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "SPACEAFTER");
  if (val)
  {
    int ival = 0;
    if (iupStrToInt(val, &ival))
    {
      pf.SpaceAfter(static_cast<float>(ival) * pixelToPoint);
      changed = true;
    }
  }

  val = iupAttribGet(formattag, "LINESPACING");
  if (val)
  {
    if (iupStrEqualNoCase(val, "SINGLE"))
      pf.SetLineSpacing(LineSpacingRule::Multiple, 1.0f);
    else if (iupStrEqualNoCase(val, "ONEHALF"))
      pf.SetLineSpacing(LineSpacingRule::Multiple, 1.5f);
    else if (iupStrEqualNoCase(val, "DOUBLE"))
      pf.SetLineSpacing(LineSpacingRule::Multiple, 2.0f);
    else
    {
      int ival = 0;
      if (iupStrToInt(val, &ival))
        pf.SetLineSpacing(LineSpacingRule::AtLeast, static_cast<float>(ival) * pixelToPoint);
    }
    changed = true;
  }

  val = iupAttribGet(formattag, "TABSARRAY");
  if (val)
  {
    char* str = val;
    int count = 0;
    pf.ClearAllTabs();
    while (str && count < 32)
    {
      char* postok = iupStrDupUntil(const_cast<const char**>(&str), ' ');
      if (!postok) break;
      int pos = 0;
      iupStrToInt(postok, &pos);
      free(postok);

      char* aligntok = iupStrDupUntil(const_cast<const char**>(&str), ' ');
      if (!aligntok)
      {
        if (!str || !*str) break;
        aligntok = iupStrDup(str);
        str = nullptr;
      }
      TabAlignment ta = TabAlignment::Left;
      if (iupStrEqualNoCase(aligntok, "DECIMAL")) ta = TabAlignment::Decimal;
      else if (iupStrEqualNoCase(aligntok, "RIGHT")) ta = TabAlignment::Right;
      else if (iupStrEqualNoCase(aligntok, "CENTER")) ta = TabAlignment::Center;
      free(aligntok);

      pf.AddTab(static_cast<float>(pos) * pixelToPoint, ta, TabLeader::Spaces);
      count++;
    }
    changed = true;
  }

  val = iupAttribGet(formattag, "NUMBERING");
  if (val)
  {
    if (iupStrEqualNoCase(val, "BULLET"))
      pf.ListType(MarkerType::Bullet);
    else if (iupStrEqualNoCase(val, "ARABIC"))
      pf.ListType(MarkerType::Arabic);
    else if (iupStrEqualNoCase(val, "LCLETTER"))
      pf.ListType(MarkerType::LowercaseEnglishLetter);
    else if (iupStrEqualNoCase(val, "UCLETTER"))
      pf.ListType(MarkerType::UppercaseEnglishLetter);
    else if (iupStrEqualNoCase(val, "LCROMAN"))
      pf.ListType(MarkerType::LowercaseRoman);
    else if (iupStrEqualNoCase(val, "UCROMAN"))
      pf.ListType(MarkerType::UppercaseRoman);
    else
      pf.ListType(MarkerType::None);

    char* style = iupAttribGet(formattag, "NUMBERINGSTYLE");
    if (style)
    {
      if (iupStrEqualNoCase(style, "RIGHTPARENTHESIS"))
        pf.ListStyle(MarkerStyle::Parenthesis);
      else if (iupStrEqualNoCase(style, "PARENTHESES"))
        pf.ListStyle(MarkerStyle::Parentheses);
      else if (iupStrEqualNoCase(style, "PERIOD"))
        pf.ListStyle(MarkerStyle::Period);
      else if (iupStrEqualNoCase(style, "NONUMBER"))
        pf.ListStyle(MarkerStyle::NoNumber);
      else
        pf.ListStyle(MarkerStyle::Plain);
    }

    char* numberingtab = iupAttribGet(formattag, "NUMBERINGTAB");
    if (numberingtab)
    {
      int tabval = 0;
      if (iupStrToInt(numberingtab, &tabval))
        pf.ListTab(static_cast<float>(tabval) * pixelToPoint);
    }

    changed = true;
  }

  if (changed)
    range.ParagraphFormat(pf);
}

static int winuiTextHasRtfCharAttribs(Ihandle* formattag)
{
  return iupAttribGet(formattag, "RISE") != nullptr;
}

static void winuiTextApplyCharFormatViaRtf(Ihandle* ih, Ihandle* formattag, ITextRange const& sel)
{
  hstring plainText;
  sel.GetText(TextGetOptions::None, plainText);
  auto wtext = plainText.c_str();
  int textLen = static_cast<int>(plainText.size());

  if (textLen <= 0)
    return;

  char* val;

  char defaultFontFace[128] = "";
  char* fontFace = iupAttribGet(formattag, "FONTFACE");
  if (fontFace)
  {
    const char* mapped_name = iupFontGetWinName(fontFace);
    if (mapped_name)
      fontFace = const_cast<char*>(mapped_name);
  }
  else
  {
    char* face = iupGetFontFaceAttrib(ih);
    if (face)
    {
      iupStrCopyN(defaultFontFace, sizeof(defaultFontFace), face);
      defaultFontFace[sizeof(defaultFontFace) - 1] = '\0';
    }
  }

  unsigned char fgR = 0, fgG = 0, fgB = 0;
  int hasFg = 0;
  val = iupAttribGet(formattag, "FGCOLOR");
  if (val && iupStrToRGB(val, &fgR, &fgG, &fgB))
    hasFg = 1;

  unsigned char bgR = 0, bgG = 0, bgB = 0;
  int hasBg = 0;
  val = iupAttribGet(formattag, "BGCOLOR");
  if (val && iupStrToRGB(val, &bgR, &bgG, &bgB))
    hasBg = 1;

  size_t bufSize = 1024 + textLen * 12;
  char* rtf = static_cast<char*>(malloc(bufSize));
  int pos = 0;

  pos += snprintf(rtf + pos, bufSize - pos, "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fnil %s;}}",
                 fontFace ? fontFace : defaultFontFace);

  if (hasFg || hasBg)
  {
    pos += snprintf(rtf + pos, bufSize - pos, "{\\colortbl;");
    if (hasFg)
      pos += snprintf(rtf + pos, bufSize - pos, "\\red%d\\green%d\\blue%d;", fgR, fgG, fgB);
    if (hasBg)
    {
      if (!hasFg)
        pos += snprintf(rtf + pos, bufSize - pos, ";");
      pos += snprintf(rtf + pos, bufSize - pos, "\\red%d\\green%d\\blue%d;", bgR, bgG, bgB);
    }
    pos += snprintf(rtf + pos, bufSize - pos, "}");
  }

  pos += snprintf(rtf + pos, bufSize - pos, "\\f0");

  val = iupAttribGet(formattag, "FONTSIZE");
  if (val)
  {
    int size = 0;
    if (iupStrToInt(val, &size))
    {
      float fontSize;
      if (size > 0)
        fontSize = static_cast<float>(size);
      else
        fontSize = static_cast<float>(-size) * 72.0f / static_cast<float>(iupdrvGetScreenDpi());

      char* fontscale = iupAttribGet(formattag, "FONTSCALE");
      if (fontscale)
      {
        double scale = 0;
        if (iupStrEqualNoCase(fontscale, "XX-SMALL")) scale = 0.5787;
        else if (iupStrEqualNoCase(fontscale, "X-SMALL")) scale = 0.6944;
        else if (iupStrEqualNoCase(fontscale, "SMALL")) scale = 0.8333;
        else if (iupStrEqualNoCase(fontscale, "MEDIUM")) scale = 1.0;
        else if (iupStrEqualNoCase(fontscale, "LARGE")) scale = 1.2;
        else if (iupStrEqualNoCase(fontscale, "X-LARGE")) scale = 1.44;
        else if (iupStrEqualNoCase(fontscale, "XX-LARGE")) scale = 1.728;
        else iupStrToDouble(fontscale, &scale);

        if (scale > 0)
          fontSize = static_cast<float>(fontSize * scale);
      }

      pos += snprintf(rtf + pos, bufSize - pos, "\\fs%d", static_cast<int>(fontSize * 2.0f));
    }
  }

  val = iupAttribGet(formattag, "ITALIC");
  if (val)
    pos += snprintf(rtf + pos, bufSize - pos, iupStrBoolean(val) ? "\\i" : "\\i0");

  val = iupAttribGet(formattag, "STRIKEOUT");
  if (val)
    pos += snprintf(rtf + pos, bufSize - pos, iupStrBoolean(val) ? "\\strike" : "\\strike0");

  val = iupAttribGet(formattag, "UNDERLINE");
  if (val)
  {
    if (iupStrEqualNoCase(val, "SINGLE"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\ul");
    else if (iupStrEqualNoCase(val, "DOUBLE"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\uldb");
    else if (iupStrEqualNoCase(val, "DOTTED"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\uld");
    else
      pos += snprintf(rtf + pos, bufSize - pos, "\\ulnone");
  }

  val = iupAttribGet(formattag, "WEIGHT");
  if (val)
  {
    if (iupStrEqualNoCase(val, "BOLD") || iupStrEqualNoCase(val, "EXTRABOLD") ||
        iupStrEqualNoCase(val, "HEAVY") || iupStrEqualNoCase(val, "SEMIBOLD"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\b");
    else
      pos += snprintf(rtf + pos, bufSize - pos, "\\b0");
  }

  val = iupAttribGet(formattag, "RISE");
  if (val)
  {
    if (iupStrEqualNoCase(val, "SUPERSCRIPT"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\super");
    else if (iupStrEqualNoCase(val, "SUBSCRIPT"))
      pos += snprintf(rtf + pos, bufSize - pos, "\\sub");
    else
      pos += snprintf(rtf + pos, bufSize - pos, "\\nosupersub");
  }

  if (hasFg)
    pos += snprintf(rtf + pos, bufSize - pos, "\\cf1");
  if (hasBg)
    pos += snprintf(rtf + pos, bufSize - pos, "\\highlight%d", hasFg ? 2 : 1);

  val = iupAttribGet(formattag, "SMALLCAPS");
  if (val)
    pos += snprintf(rtf + pos, bufSize - pos, iupStrBoolean(val) ? "\\scaps" : "\\scaps0");

  val = iupAttribGet(formattag, "PROTECTED");
  if (val)
    pos += snprintf(rtf + pos, bufSize - pos, iupStrBoolean(val) ? "\\protect" : "\\protect0");

  rtf[pos++] = ' ';

  for (int i = 0; i < textLen; i++)
  {
    wchar_t ch = wtext[i];
    if (ch == L'\\')
    { rtf[pos++] = '\\'; rtf[pos++] = '\\'; }
    else if (ch == L'{')
    { rtf[pos++] = '\\'; rtf[pos++] = '{'; }
    else if (ch == L'}')
    { rtf[pos++] = '\\'; rtf[pos++] = '}'; }
    else if (ch == L'\r')
    {
      memcpy(rtf + pos, "\\par ", 5);
      pos += 5;
    }
    else if (ch < 128)
      rtf[pos++] = static_cast<char>(ch);
    else
      pos += snprintf(rtf + pos, bufSize - pos, "\\u%d?", static_cast<int>(static_cast<int16_t>(ch)));
  }

  rtf[pos++] = '}';
  rtf[pos] = '\0';

  sel.SetText(TextSetOptions::FormatRtf, winrt::to_hstring(rtf));
  free(rtf);
}

extern "C" IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isFormatted)
    return;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return;

  bool wasReadOnly = reb.IsReadOnly();
  if (wasReadOnly)
    reb.IsReadOnly(false);

  (void)bulk;

  if (iupAttribGet(formattag, "FONTSCALE") && !iupAttribGet(formattag, "FONTSIZE"))
    iupAttribSet(formattag, "FONTSIZE", iupGetFontSizeAttrib(ih));

  auto doc = reb.Document();
  ITextRange target = doc.Selection().as<ITextRange>();

  int start_pos = -1, end_pos = -1;

  char* selection = iupAttribGet(formattag, "SELECTION");
  if (selection)
  {
    if (iupStrEqualNoCase(selection, "ALL"))
    {
      hstring text;
      doc.GetText(TextGetOptions::None, text);
      start_pos = 0;
      end_pos = static_cast<int>(text.size());
    }
    else if (!iupStrEqualNoCase(selection, "NONE"))
    {
      int lin_start = 1, col_start = 1, lin_end = 1, col_end = 1;
      if (iupStrToLinColRange(selection, &lin_start, &col_start, &lin_end, &col_end))
      {
        start_pos = winuiTextLinColToPos(doc, lin_start, col_start);
        end_pos = winuiTextLinColToPos(doc, lin_end, col_end);
      }
    }
  }
  else
  {
    char* selectionpos = iupAttribGet(formattag, "SELECTIONPOS");
    if (selectionpos)
    {
      if (iupStrEqualNoCase(selectionpos, "ALL"))
      {
        hstring text;
        doc.GetText(TextGetOptions::None, text);
        start_pos = 0;
        end_pos = static_cast<int>(text.size());
      }
      else if (!iupStrEqualNoCase(selectionpos, "NONE"))
      {
        iupStrToIntInt(selectionpos, &start_pos, &end_pos, ':');
        start_pos = winuiTextCharToUnit(ih, start_pos);
        end_pos = winuiTextCharToUnit(ih, end_pos);
      }
    }
  }

  if (start_pos >= 0 && end_pos >= 0)
    target = doc.GetRange(start_pos, end_pos);

  {
    char* image_name = iupAttribGet(formattag, "IMAGE");
    if (image_name)
    {
      void* handle = iupImageGetImage(image_name, ih, 0, nullptr);
      WriteableBitmap bitmap = winuiGetBitmapFromHandle(handle);

      if (bitmap)
      {
        int img_w, img_h;
        int new_w = 0, new_h = 0;
        char* attr;

        iupImageGetInfo(image_name, &img_w, &img_h, nullptr);

        attr = iupAttribGet(formattag, "WIDTH");
        if (attr) iupStrToInt(attr, &new_w);
        attr = iupAttribGet(formattag, "HEIGHT");
        if (attr) iupStrToInt(attr, &new_h);

        if (new_w <= 0) new_w = img_w;
        if (new_h <= 0) new_h = img_h;

        auto pngStream = winuiBitmapToPngStream(bitmap, new_w, new_h);
        if (pngStream)
        {
          double scale = iupwinuiGetScale(ih);
          target.InsertImage(static_cast<int>(new_w / scale + 0.5), static_cast<int>(new_h / scale + 0.5), 0, VerticalCharacterAlignment::Baseline, iupwinuiStringToHString(image_name), pngStream);
        }
      }

      if (wasReadOnly)
        reb.IsReadOnly(true);
      return;
    }
  }

  {
    int range_start = target.StartPosition();
    int range_end = target.EndPosition();
    ITextRange selRange = target;

    if (winuiTextHasRtfCharAttribs(formattag))
    {
      winuiTextApplyCharFormatViaRtf(ih, formattag, target);
      target.SetRange(range_start, range_end);

      if (iupAttribGet(formattag, "LINK"))
        winuiTextParseCharacterFormat(formattag, selRange);
    }
    else
    {
      winuiTextParseCharacterFormat(formattag, selRange);
    }

    winuiTextParseParagraphFormat(formattag, selRange);

    {
      char* face = iupAttribGet(formattag, "FONTFACE");
      if (face && range_start < range_end)
      {
        ITextRange faceRange = selRange.GetClone();
        faceRange.SetRange(range_start, range_end);
        aux->faceRanges.emplace_back(faceRange, winuiTextFaceName(face));
      }
    }

    {
      char* link_url = iupAttribGet(formattag, "LINK");
      if (link_url)
      {
        int idx = iupAttribGetInt(ih, "_IUP_LINK_COUNT");
        char attr_name[80];

        snprintf(attr_name, sizeof(attr_name), "_IUP_LINK_URL_%d", idx);
        iupAttribSetStr(ih, attr_name, link_url);

        snprintf(attr_name, sizeof(attr_name), "_IUP_LINK_RANGE_%d", idx);
        iupAttribSetStrf(ih, attr_name, "%d:%d", range_start, range_end);

        iupAttribSetInt(ih, "_IUP_LINK_COUNT", idx + 1);
      }
    }
  }

  if (wasReadOnly)
    reb.IsReadOnly(true);
}

static const char* winuiTextFindLinkUrl(Ihandle* ih, int pos)
{
  int count = iupAttribGetInt(ih, "_IUP_LINK_COUNT");

  for (int i = 0; i < count; i++)
  {
    int start, end;
    char attr_name[80];

    snprintf(attr_name, sizeof(attr_name), "_IUP_LINK_RANGE_%d", i);
    if (iupStrToIntInt(iupAttribGet(ih, attr_name), &start, &end, ':') == 2)
    {
      if (pos >= start && pos < end)
      {
        snprintf(attr_name, sizeof(attr_name), "_IUP_LINK_URL_%d", i);
        return iupAttribGet(ih, attr_name);
      }
    }
  }

  return nullptr;
}

static int winui_singleline_extra_h = -1;

static void winuiTextMeasureSingleLineMetrics()
{
  if (winui_singleline_extra_h >= 0)
    return;

  TextBox tb;
  tb.BorderThickness(Thickness{0, 0, 0, 0});
  tb.Padding(Thickness{0, 0, 0, 0});
  tb.Text(L"Wj");
  tb.Measure(Size(10000, 10000));
  int textbox_height = static_cast<int>(ceil(tb.DesiredSize().Height));

  TextBlock tblock;
  tblock.Text(L"Wj");
  tblock.Measure(Size(10000, 10000));
  int text_height = static_cast<int>(ceil(tblock.DesiredSize().Height));

  winui_singleline_extra_h = textbox_height - text_height;
  if (winui_singleline_extra_h < 0) winui_singleline_extra_h = 0;
}

extern "C" IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  winuiTextMeasureSingleLineMetrics();

  int extra = static_cast<int>(ceil(winui_singleline_extra_h * iupwinuiGetScale(ih)));
  *w += extra;
  *h += extra;
}

static char* winuiTextGetSelectedTextAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return nullptr;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      auto sel = reb.Document().Selection();
      if (sel.StartPosition() != sel.EndPosition())
      {
        hstring text;
        sel.GetText(TextGetOptions::None, text);
        char* str = iupwinuiHStringToString(text);
        if (str)
          iupStrToUnix(str);
        return str;
      }
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      int start = tb.SelectionStart();
      int len = tb.SelectionLength();
      if (len > 0)
      {
        hstring fullText = tb.Text();
        std::wstring selected(fullText.c_str() + start, len);
        char* str = iupwinuiHStringToString(hstring(selected));
        if (str && ih->data->is_multiline)
          iupStrToUnix(str);
        return str;
      }
    }
  }

  return nullptr;
}

static int winuiTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  if (!value)
    value = "";

  ih->data->disable_callbacks = 1;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      auto sel = reb.Document().Selection();
      if (sel.StartPosition() != sel.EndPosition())
        sel.SetText(TextSetOptions::None, hstring(winuiTextToControl(ih, value)));
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      int start = tb.SelectionStart();
      int len = tb.SelectionLength();
      if (len > 0)
      {
        std::wstring fullText(tb.Text().c_str());
        std::wstring replacement = winuiTextToControl(ih, value);
        fullText.replace(start, len, replacement);
        tb.Text(hstring(fullText));
        tb.Select(start + static_cast<int>(replacement.size()), 0);
        aux->savedText = fullText;
      }
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static char* winuiTextGetSelectionAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return nullptr;

  int start, end;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    auto sel = reb.Document().Selection();
    start = sel.StartPosition();
    end = sel.EndPosition();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    start = tb.SelectionStart();
    end = start + tb.SelectionLength();
  }

  if (start == end)
    return nullptr;

  if (ih->data->is_multiline)
  {
    int lin1, col1, lin2, col2;
    winuiTextUnitToLinCol(ih, start, &lin1, &col1);
    winuiTextUnitToLinCol(ih, end, &lin2, &col2);
    return iupStrReturnStrf("%d,%d:%d,%d", lin1, col1, lin2, col2);
  }
  else
    return iupStrReturnIntInt(winuiTextUnitToChar(ih, start) + 1, winuiTextUnitToChar(ih, end) + 1, ':');
}

static int winuiTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  if (iupStrEqualNoCase(value, "NONE"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        auto sel = reb.Document().Selection();
        sel.SetRange(sel.StartPosition(), sel.StartPosition());
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
        tb.Select(tb.SelectionStart(), 0);
    }
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        hstring text;
        reb.Document().GetText(TextGetOptions::None, text);
        reb.Document().Selection().SetRange(0, static_cast<int32_t>(text.size()));
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
        tb.SelectAll();
    }
    return 0;
  }

  if (ih->data->is_multiline)
  {
    int lin1 = 1, col1 = 1, lin2 = 1, col2 = 1;
    if (!iupStrToLinColRange(value, &lin1, &col1, &lin2, &col2))
      return 0;

    int start, end;
    winuiTextLinColToUnit(ih, lin1, col1, &start);
    winuiTextLinColToUnit(ih, lin2, col2, &end);

    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Selection().SetRange(start, end);
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
        tb.Select(start, end - start);
    }
  }
  else
  {
    int start = 1, end = 1;
    if (iupStrToIntInt(value, &start, &end, ':') != 2)
      return 0;
    start--;
    end--;
    if (start < 0) start = 0;
    if (end < 0) end = 0;
    start = winuiTextCharToUnit(ih, start);
    end = winuiTextCharToUnit(ih, end);

    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(start, end - start);
  }

  return 0;
}

static char* winuiTextGetSelectionPosAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return nullptr;

  int start, end;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    auto sel = reb.Document().Selection();
    start = sel.StartPosition();
    end = sel.EndPosition();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    start = tb.SelectionStart();
    end = start + tb.SelectionLength();
  }

  if (start == end)
    return nullptr;

  return iupStrReturnIntInt(winuiTextUnitToChar(ih, start), winuiTextUnitToChar(ih, end), ':');
}

static int winuiTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  if (iupStrEqualNoCase(value, "NONE"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        auto sel = reb.Document().Selection();
        sel.SetRange(sel.StartPosition(), sel.StartPosition());
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
        tb.Select(tb.SelectionStart(), 0);
    }
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        hstring text;
        reb.Document().GetText(TextGetOptions::None, text);
        reb.Document().Selection().SetRange(0, static_cast<int32_t>(text.size()));
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
        tb.SelectAll();
    }
    return 0;
  }

  int start = 0, end = 0;
  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;
  if (start < 0) start = 0;
  if (end < 0) end = 0;
  start = winuiTextCharToUnit(ih, start);
  end = winuiTextCharToUnit(ih, end);

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Document().Selection().SetRange(start, end);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(start, end - start);
  }

  return 0;
}

static char* winuiTextGetCaretAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return nullptr;

  int pos;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    pos = reb.Document().Selection().StartPosition();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    pos = tb.SelectionStart();
  }

  if (ih->data->is_multiline)
  {
    int lin, col;
    winuiTextUnitToLinCol(ih, pos, &lin, &col);
    return iupStrReturnIntInt(lin, col, ',');
  }
  else
    return iupStrReturnInt(winuiTextUnitToChar(ih, pos) + 1);
}

static int winuiTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  int pos;
  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    iupStrToIntInt(value, &lin, &col, ',');
    if (lin < 1) lin = 1;
    if (col < 1) col = 1;
    winuiTextLinColToUnit(ih, lin, col, &pos);
  }
  else
  {
    pos = 1;
    iupStrToInt(value, &pos);
    pos--;
    if (pos < 0) pos = 0;
    pos = winuiTextCharToUnit(ih, pos);
  }

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Document().Selection().SetRange(pos, pos);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(pos, 0);
  }

  return 0;
}

static char* winuiTextGetCaretPosAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return nullptr;

  int pos;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    pos = reb.Document().Selection().StartPosition();
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    pos = tb.SelectionStart();
  }

  return iupStrReturnInt(winuiTextUnitToChar(ih, pos));
}

static int winuiTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  int pos = 0;
  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;
  pos = winuiTextCharToUnit(ih, pos);

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Document().Selection().SetRange(pos, pos);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(pos, 0);
  }

  return 0;
}

static int winuiTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle || !value)
    return 0;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  ih->data->disable_callbacks = 1;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      bool wasReadOnly = reb.IsReadOnly();
      if (wasReadOnly)
        reb.IsReadOnly(false);
      reb.Document().Selection().SetText(TextSetOptions::None, hstring(winuiTextToControl(ih, value)));
      if (wasReadOnly)
        reb.IsReadOnly(true);
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
    {
      int pos = tb.SelectionStart();
      int len = tb.SelectionLength();
      std::wstring fullText(tb.Text().c_str());
      std::wstring insertText = winuiTextToControl(ih, value);
      fullText.replace(pos, len, insertText);
      tb.Text(hstring(fullText));
      tb.Select(pos + static_cast<int>(insertText.size()), 0);
      aux->savedText = fullText;
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static char* winuiTextGetCountAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return nullptr;

  if (aux->isSpin || aux->isPassword)
  {
    char* value = IupGetAttribute(ih, "VALUE");
    return iupStrReturnInt(value ? iupStrUtf8ByteToChar(value, static_cast<int>(strlen(value))) : 0);
  }

  int count;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    hstring text;
    reb.Document().GetText(TextGetOptions::None, text);
    count = static_cast<int>(text.size());
    if (count > 0 && text.c_str()[count - 1] == L'\r')
      count--;
    count = iupStrUtf16UnitToChar(reinterpret_cast<const unsigned short*>(text.c_str()), count, count);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    hstring text = tb.Text();
    count = iupStrUtf16UnitToChar(reinterpret_cast<const unsigned short*>(text.c_str()), static_cast<int>(text.size()), static_cast<int>(text.size()));
  }

  return iupStrReturnInt(count);
}

static char* winuiTextGetLineCountAttrib(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return nullptr;

  if (!ih->data->is_multiline)
    return iupStrReturnInt(1);

  int lineCount = 1;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (!reb) return nullptr;
    hstring text;
    reb.Document().GetText(TextGetOptions::None, text);
    int len = static_cast<int>(text.size());
    if (len > 0 && text.c_str()[len - 1] == L'\r')
      len--;
    for (int i = 0; i < len; i++)
    {
      if (text.c_str()[i] == L'\r')
        lineCount++;
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (!tb) return nullptr;
    hstring text = tb.Text();
    for (uint32_t i = 0; i < text.size(); i++)
    {
      if (text.c_str()[i] == L'\r')
        lineCount++;
    }
  }

  return iupStrReturnInt(lineCount);
}

static int winuiTextSetNCAttrib(Ihandle* ih, const char* value)
{
  int nc = 0;
  if (value)
    iupStrToInt(value, &nc);
  ih->data->nc = nc;

  if (!ih->handle)
    return 1;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isFormatted)
    return 0;

  if (!ih->data->is_multiline)
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.MaxLength(nc);
  }

  return 0;
}

static void winuiTextCopyToClipboard(const wchar_t* text)
{
  if (!OpenClipboard(nullptr))
    return;
  EmptyClipboard();

  size_t extra = 0;
  for (const wchar_t* p = text; *p; p++)
  {
    if (*p == L'\r' && p[1] != L'\n')
      extra++;
  }

  size_t len = wcslen(text) + extra + 1;
  HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len * sizeof(wchar_t));
  if (hMem)
  {
    auto* pMem = static_cast<wchar_t*>(GlobalLock(hMem));
    if (pMem)
    {
      wchar_t* d = pMem;
      for (const wchar_t* p = text; *p; p++)
      {
        *d++ = *p;
        if (*p == L'\r' && p[1] != L'\n')
          *d++ = L'\n';
      }
      *d = 0;
      GlobalUnlock(hMem);
      SetClipboardData(CF_UNICODETEXT, hMem);
    }
  }
  CloseClipboard();
}

static wchar_t* winuiTextGetFromClipboard()
{
  if (!OpenClipboard(nullptr))
    return nullptr;
  HANDLE hData = GetClipboardData(CF_UNICODETEXT);
  wchar_t* result = nullptr;
  if (hData)
  {
    auto* pszText = static_cast<wchar_t*>(GlobalLock(hData));
    if (pszText)
    {
      size_t len = wcslen(pszText) + 1;
      result = static_cast<wchar_t*>(malloc(len * sizeof(wchar_t)));
      if (result)
      {
        wchar_t* d = result;
        for (const wchar_t* p = pszText; *p; p++)
        {
          if (*p == L'\r' && p[1] == L'\n')
            continue;
          *d++ = (*p == L'\n')? L'\r': *p;
        }
        *d = 0;
      }
      GlobalUnlock(hData);
    }
  }
  CloseClipboard();
  return result;
}

static int winuiTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  if (iupStrEqualNoCase(value, "COPY"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Selection().Copy();
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        int start = tb.SelectionStart();
        int len = tb.SelectionLength();
        if (len > 0)
        {
          hstring text = tb.Text();
          std::wstring selected(text.c_str() + start, len);
          winuiTextCopyToClipboard(selected.c_str());
        }
      }
    }
  }
  else if (iupStrEqualNoCase(value, "CUT"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Selection().Cut();
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        int start = tb.SelectionStart();
        int len = tb.SelectionLength();
        if (len > 0)
        {
          hstring text = tb.Text();
          std::wstring selected(text.c_str() + start, len);
          winuiTextCopyToClipboard(selected.c_str());
          ih->data->disable_callbacks = 1;
          std::wstring fullText(text.c_str());
          fullText.erase(start, len);
          tb.Text(hstring(fullText));
          tb.Select(start, 0);
          aux->savedText = fullText;
          ih->data->disable_callbacks = 0;
        }
      }
    }
  }
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Selection().Paste(0);
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        wchar_t* pasteText = winuiTextGetFromClipboard();
        if (pasteText)
        {
          int start = tb.SelectionStart();
          int len = tb.SelectionLength();
          std::wstring fullText(tb.Text().c_str());
          std::wstring paste(pasteText);
          ih->data->disable_callbacks = 1;
          fullText.replace(start, len, paste);
          tb.Text(hstring(fullText));
          tb.Select(start + static_cast<int>(paste.size()), 0);
          aux->savedText = fullText;
          ih->data->disable_callbacks = 0;
          free(pasteText);
        }
      }
    }
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Selection().SetText(TextSetOptions::None, L"");
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        int start = tb.SelectionStart();
        int len = tb.SelectionLength();
        if (len > 0)
        {
          ih->data->disable_callbacks = 1;
          std::wstring fullText(tb.Text().c_str());
          fullText.erase(start, len);
          tb.Text(hstring(fullText));
          tb.Select(start, 0);
          aux->savedText = fullText;
          ih->data->disable_callbacks = 0;
        }
      }
    }
  }
  else if (iupStrEqualNoCase(value, "UNDO"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Undo();
    }
  }
  else if (iupStrEqualNoCase(value, "REDO"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
        reb.Document().Redo();
    }
  }
  else if (iupStrEqualNoCase(value, "CLEARUNDO"))
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        auto doc = reb.Document();
        int32_t saved = doc.UndoLimit();
        doc.UndoLimit(0);
        doc.UndoLimit(saved ? saved : 100);
      }
    }
  }

  return 0;
}

static int winuiTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    iupStrToIntInt(value, &lin, &col, ',');
    if (lin < 1) lin = 1;
    if (col < 1) col = 1;

    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        int pos = winuiTextLinColToPos(reb.Document(), lin, col);
        aux->pendingScroll = pos;
        aux->pendingScrollTop = false;
        winuiTextScrollPending(aux, reb);
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        ScrollViewer sv = iupwinuiFindScrollViewer(tb);
        if (sv)
        {
          float lineHeight = iupwinuiFontGetMultilineLineHeightF(ih);
          double yOffset = (lin - 1) * lineHeight;
          sv.ChangeView(nullptr, yOffset, nullptr);
        }
      }
    }
  }
  else
  {
    int pos = 1;
    iupStrToInt(value, &pos);
    if (pos < 1) pos = 1;
    pos = winuiTextCharToUnit(ih, pos - 1);

    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(pos, 0);
  }

  return 0;
}

extern "C" IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !ih->data->is_multiline || !aux->isFormatted)
    return;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return;

  aux->pendingScroll = winuiTextCharToUnit(ih, pos);
  aux->pendingScrollTop = true;
  winuiTextScrollPending(aux, reb);
}

static int winuiTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;
  if (!value)
    return 0;

  int pos = 0;
  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;
  pos = winuiTextCharToUnit(ih, pos);

  if (ih->data->is_multiline)
  {
    if (aux->isFormatted)
    {
      auto reb = winuiGetHandle<RichEditBox>(ih);
      if (reb)
      {
        aux->pendingScroll = pos;
        aux->pendingScrollTop = false;
        winuiTextScrollPending(aux, reb);
      }
    }
    else
    {
      auto tb = winuiGetHandle<TextBox>(ih);
      if (tb)
      {
        int lin, col;
        hstring text = tb.Text();
        winuiTextStringPosToLinCol(text.c_str(), static_cast<int>(text.size()), pos, &lin, &col);
        ScrollViewer sv = iupwinuiFindScrollViewer(tb);
        if (sv)
        {
          float lineHeight = iupwinuiFontGetMultilineLineHeightF(ih);
          double yOffset = (lin - 1) * lineHeight;
          sv.ChangeView(nullptr, yOffset, nullptr);
        }
      }
    }
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Select(pos, 0);
  }

  return 0;
}

static int winuiTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  TextAlignment align = TextAlignment::Left;
  if (iupStrEqualNoCase(value, "ARIGHT"))
    align = TextAlignment::Right;
  else if (iupStrEqualNoCase(value, "ACENTER"))
    align = TextAlignment::Center;

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.TextAlignment(align);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.TextAlignment(align);
  }

  return 1;
}

static int winuiTextSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return 0;

  Windows::UI::Color color;
  color.A = 255; color.R = r; color.G = g; color.B = b;
  SolidColorBrush brush(color);

  if (aux->isSpin)
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
      nb.Background(brush);
  }
  else if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
      pb.Background(brush);
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Background(brush);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Background(brush);
  }

  static const wchar_t* keys[] = {L"TextControlBackgroundPointerOver", L"TextControlBackgroundFocused"};
  iupwinuiSetStateBrushes(ih, winuiGetHandle<FrameworkElement>(ih), keys, 2, color);

  return 1;
}

static int winuiTextSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux)
    return 0;

  Windows::UI::Color color;
  color.A = 255; color.R = r; color.G = g; color.B = b;
  SolidColorBrush brush(color);

  if (aux->isSpin)
  {
    auto nb = winuiGetHandle<NumberBox>(ih);
    if (nb)
      nb.Foreground(brush);
  }
  else if (aux->isPassword)
  {
    auto pb = winuiGetHandle<PasswordBox>(ih);
    if (pb)
      pb.Foreground(brush);
  }
  else if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Foreground(brush);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Foreground(brush);
  }

  static const wchar_t* keys[] = {L"TextControlForegroundPointerOver", L"TextControlForegroundFocused"};
  iupwinuiSetStateBrushes(ih, winuiGetHandle<FrameworkElement>(ih), keys, 2, color);

  return 1;
}

static int winuiTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &(ih->data->horiz_padding), &(ih->data->vert_padding), 'x');

  if (!ih->handle)
    return 1;

  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  double scale = iupwinuiGetScale(ih);
  Thickness padding = {ih->data->horiz_padding / scale, ih->data->vert_padding / scale,
                       ih->data->horiz_padding / scale, ih->data->vert_padding / scale};

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
      reb.Padding(padding);
  }
  else
  {
    auto tb = winuiGetHandle<TextBox>(ih);
    if (tb)
      tb.Padding(padding);
  }

  return 0;
}

static int winuiTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || aux->isSpin || aux->isPassword)
    return 0;

  if (ih->data->is_multiline)
    return 0;

  auto tb = winuiGetHandle<TextBox>(ih);
  if (tb)
    tb.PlaceholderText(iupwinuiStringToHString(value ? value : ""));

  return 1;
}

static int winuiTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !ih->data->is_multiline)
    return 0;

  int tabsize = 8;
  iupStrToInt(value, &tabsize);

  if (aux->isFormatted)
  {
    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      int charwidth;
      iupdrvFontGetCharSize(ih, &charwidth, nullptr);
      float tabStopPoints = static_cast<float>(tabsize * charwidth) * 72.0f / static_cast<float>(iupdrvGetScreenDpi());
      reb.Document().DefaultTabStop(tabStopPoints);
    }
  }

  return 1;
}

static int winuiTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isFormatted)
    return 0;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return 0;

  bool wasReadOnly = reb.IsReadOnly();
  if (wasReadOnly)
    reb.IsReadOnly(false);

  auto doc = reb.Document();
  auto defaultCF = doc.GetDefaultCharacterFormat();
  auto defaultPF = doc.GetDefaultParagraphFormat();

  if (iupStrEqualNoCase(value, "ALL"))
  {
    hstring text;
    doc.GetText(TextGetOptions::None, text);
    auto range = doc.GetRange(0, static_cast<int32_t>(text.size()));
    range.CharacterFormat().SetClone(defaultCF);
    range.ParagraphFormat().SetClone(defaultPF);
    aux->faceRanges.clear();
  }
  else
  {
    auto sel = doc.Selection();
    if (sel.StartPosition() != sel.EndPosition())
    {
      auto range = sel.GetClone();
      range.CharacterFormat().SetClone(defaultCF);
      range.ParagraphFormat().SetClone(defaultPF);
      winuiTextForgetFaces(aux, sel.StartPosition(), sel.EndPosition());
    }
  }

  if (wasReadOnly)
    reb.IsReadOnly(true);

  return 0;
}

static int winuiTextSetLoadRtfAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isFormatted)
  {
    iupAttribSet(ih, "LOADRTFSTATUS", "FAILED");
    return 0;
  }
  if (!value)
    return 0;

  std::ifstream f(value, std::ios::binary);
  if (!f.is_open())
  {
    iupAttribSet(ih, "LOADRTFSTATUS", "FAILED");
    return 0;
  }
  std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::wstring wide(bytes.begin(), bytes.end());  /* RTF is 7-bit ASCII; widen byte-for-byte */

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
  {
    iupAttribSet(ih, "LOADRTFSTATUS", "FAILED");
    return 0;
  }

  bool wasReadOnly = reb.IsReadOnly();
  if (wasReadOnly) reb.IsReadOnly(false);
  try
  {
    reb.Document().SetText(TextSetOptions::FormatRtf, hstring(wide));
    aux->faceRanges.clear();
    iupAttribSet(ih, "LOADRTFSTATUS", "OK");
  }
  catch (...)
  {
    iupAttribSet(ih, "LOADRTFSTATUS", "FAILED");
  }
  if (wasReadOnly) reb.IsReadOnly(true);
  return 0;
}

static int winuiTextSetSaveRtfAttrib(Ihandle* ih, const char* value)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isFormatted)
  {
    iupAttribSet(ih, "SAVERTFSTATUS", "FAILED");
    return 0;
  }
  if (!value)
    return 0;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
  {
    iupAttribSet(ih, "SAVERTFSTATUS", "FAILED");
    return 0;
  }

  hstring rtf_text;
  try
  {
    reb.Document().GetText(TextGetOptions::FormatRtf, rtf_text);
  }
  catch (...)
  {
    iupAttribSet(ih, "SAVERTFSTATUS", "FAILED");
    return 0;
  }

  std::ofstream f(value, std::ios::binary);
  if (!f.is_open())
  {
    iupAttribSet(ih, "SAVERTFSTATUS", "FAILED");
    return 0;
  }
  char* rtf = iupwinuiHStringToString(rtf_text);
  if (rtf)
    f.write(rtf, strlen(rtf));
  iupAttribSet(ih, "SAVERTFSTATUS", "OK");
  return 0;
}

static int winuiTextSetFontAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->has_formatting && ih->handle)
  {
    if (!iupAttribGet(ih, "_IUPWINUI_FONTUPDATECHECK"))
    {
      char* cur_value = iupAttribGetStr(ih, "FONT");
      if (iupStrEqual(value, cur_value))
        return 0;
    }
    iupAttribSet(ih, "_IUPWINUI_FONTUPDATECHECK", nullptr);

    int ret = iupdrvSetFontAttrib(ih, value);

    auto reb = winuiGetHandle<RichEditBox>(ih);
    if (reb)
    {
      reb.ClearValue(Control::FontSizeProperty());
      winuiTextReapplyFaces(ih);
    }

    return ret;
  }

  return iupdrvSetFontAttrib(ih, value);
}

static int winuiTextSetMaskFloatAttrib(Ihandle* ih, const char* value)
{
  if (!value)
  {
    if (ih->data->mask)
    {
      iupMaskDestroy(ih->data->mask);
      ih->data->mask = nullptr;
    }
  }
  else
  {
    Imask* mask;
    float min, max;
    char* decimal_symbol = iupAttribGet(ih, "MASKDECIMALSYMBOL");
    if (!decimal_symbol)
      decimal_symbol = IupGetGlobal("DEFAULTDECIMALSYMBOL");

    if (iupStrToFloatFloat(value, &min, &max, ':') != 2)
      return 0;

    iupAttribSetDouble(ih, "_IUPWINUI_MASKFLOAT_MIN", static_cast<double>(min));
    iupAttribSetDouble(ih, "_IUPWINUI_MASKFLOAT_MAX", static_cast<double>(max));

    mask = iupMaskCreateFloat(min, max, decimal_symbol);
    if (mask)
    {
      int val = iupAttribGetInt(ih, "MASKNOEMPTY");
      iupMaskSetNoEmpty(mask, val);

      if (ih->data->mask)
        iupMaskDestroy(ih->data->mask);

      ih->data->mask = mask;
    }
  }
  return 0;
}

extern "C" IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
  auto* aux = winuiGetAux<IupWinUITextAux>(ih, IUPWINUI_TEXT_AUX);
  if (!aux || !aux->isFormatted)
    return 0;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  if (!reb)
    return 0;

  auto doc = reb.Document();
  hstring text;
  doc.GetText(TextGetOptions::None, text);

  int count = static_cast<int>(text.size());
  if (count <= 0)
    return 1;

  bool run_bold = false, run_italic = false, run_strike = false;
  float run_size = 0, run_indent = 0;
  UnderlineType run_underline = UnderlineType::None;
  hstring run_name;
  int run_start = 0;

  for (int pos = 0; pos <= count; pos++)
  {
    bool bold = false, italic = false, strike = false;
    float size = 0, indent = 0;
    UnderlineType underline = UnderlineType::None;
    hstring name;

    if (pos < count)
    {
      auto range = doc.GetRange(pos, pos + 1);
      auto cf = range.CharacterFormat();

      bold = (cf.Bold() == FormatEffect::On);
      italic = (cf.Italic() == FormatEffect::On);
      strike = (cf.Strikethrough() == FormatEffect::On);
      underline = cf.Underline();
      size = cf.Size();
      name = cf.Name();
      indent = range.ParagraphFormat().LeftIndent();
    }

    if (pos == 0)
    {
      run_bold = bold; run_italic = italic; run_strike = strike;
      run_underline = underline;
      run_size = size; run_name = name; run_indent = indent;
      continue;
    }

    if (pos == count || bold != run_bold || italic != run_italic || strike != run_strike ||
        underline != run_underline || size != run_size || name != run_name || indent != run_indent)
    {
      Ihandle* formattag = IupUser();
      const char* url;

      IupSetStrf(formattag, "SELECTIONPOS", "%d:%d",
                 iupStrUtf16UnitToChar(reinterpret_cast<const unsigned short*>(text.c_str()), static_cast<int>(text.size()), run_start),
                 iupStrUtf16UnitToChar(reinterpret_cast<const unsigned short*>(text.c_str()), static_cast<int>(text.size()), pos));
      IupAppend(bulk_tag, formattag);

      IupSetAttribute(formattag, "WEIGHT", run_bold ? "BOLD" : "NORMAL");
      IupSetAttribute(formattag, "ITALIC", run_italic ? "YES" : "NO");
      IupSetAttribute(formattag, "STRIKEOUT", run_strike ? "YES" : "NO");

      if (!run_name.empty())
        IupSetStrAttribute(formattag, "FONTFACE", winrt::to_string(run_name).c_str());
      if (run_size > 0)
        IupSetInt(formattag, "FONTSIZE", static_cast<int>(run_size + 0.5f));
      if (run_indent > 0)
        IupSetInt(formattag, "INDENT", static_cast<int>(run_indent));

      url = winuiTextFindLinkUrl(ih, run_start);
      if (url)
        IupSetStrAttribute(formattag, "LINK", url);

      run_start = pos;
      run_bold = bold; run_italic = italic; run_strike = strike;
      run_underline = underline;
      run_size = size; run_name = name; run_indent = indent;
    }
  }

  return 1;
}

static int winuiTextSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
  int saved = ih->data->disable_callbacks, ret;
  ih->data->disable_callbacks = 1;
  ret = set(ih, value);
  ih->data->disable_callbacks = saved;
  if (ih->handle && IupGetCallback(ih, "CARET_CB"))
    ih->data->last_caret_pos = winuiTextUnitToChar(ih, winuiTextCaretUnit(ih));
  return ret;
}

static int winuiTextSetValueAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetValueAttrib);
}

static int winuiTextSetAppendAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetAppendAttrib);
}

static int winuiTextSetSelectedTextAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetSelectedTextAttrib);
}

static int winuiTextSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetSelectionAttrib);
}

static int winuiTextSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetSelectionPosAttrib);
}

static int winuiTextSetCaretAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetCaretAttrib);
}

static int winuiTextSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetCaretPosAttrib);
}

static int winuiTextSetInsertAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetInsertAttrib);
}

static int winuiTextSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetClipboardAttrib);
}

static int winuiTextSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetScrollToAttrib);
}

static int winuiTextSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
  return winuiTextSetSilent(ih, value, winuiTextSetScrollToPosAttrib);
}

/* with an explicit Width a wrapping text measures the natural size of the whole text on every layout */
static void winuiTextLayoutUpdateMethod(Ihandle* ih)
{
  if (!ih || !ih->handle)
    return;

  auto reb = winuiGetHandle<RichEditBox>(ih);
  auto tb = winuiGetHandle<TextBox>(ih);
  bool wrap = (reb && reb.TextWrapping() == TextWrapping::Wrap) || (tb && tb.TextWrapping() == TextWrapping::Wrap);
  if (!wrap)
  {
    iupdrvBaseLayoutUpdateMethod(ih);
    return;
  }

  auto fe = winuiGetHandle<FrameworkElement>(ih);
  double scale = iupwinuiGetScale(ih);
  Canvas::SetLeft(fe, ih->x / scale);
  Canvas::SetTop(fe, ih->y / scale);
  if (ih->currentwidth > 0)
  {
    fe.MinWidth(ih->currentwidth / scale);
    fe.MaxWidth(ih->currentwidth / scale);
  }
  if (ih->currentheight > 0)
    fe.Height(ih->currentheight / scale);
}

extern "C" IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  ic->Map = winuiTextMapMethod;
  ic->UnMap = winuiTextUnMapMethod;
  ic->LayoutUpdate = winuiTextLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "FONT", nullptr, winuiTextSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "VALUE", winuiTextGetValueAttrib, winuiTextSetValueAttribSilent, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", nullptr, winuiTextSetAppendAttribSilent, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", winuiTextGetReadOnlyAttrib, winuiTextSetReadOnlyAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "AUTOCORRECT", nullptr, winuiTextSetAutoCorrectAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", winuiTextGetLineValueAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ACTIVE", nullptr, winuiTextSetActiveAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "SPINMIN", nullptr, winuiTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", nullptr, winuiTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", nullptr, winuiTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINVALUE", winuiTextGetSpinValueAttrib, winuiTextSetSpinValueAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "MASKFLOAT", nullptr, winuiTextSetMaskFloatAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG", nullptr, iupTextSetAddFormatTagAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", nullptr, iupTextSetAddFormatTagHandleAttrib, nullptr, nullptr, IUPAF_IHANDLE|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SELECTEDTEXT", winuiTextGetSelectedTextAttrib, winuiTextSetSelectedTextAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", winuiTextGetSelectionAttrib, winuiTextSetSelectionAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", winuiTextGetSelectionPosAttrib, winuiTextSetSelectionPosAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CARET", winuiTextGetCaretAttrib, winuiTextSetCaretAttribSilent, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", winuiTextGetCaretPosAttrib, winuiTextSetCaretPosAttribSilent, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "INSERT", nullptr, winuiTextSetInsertAttribSilent, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPBOARD", nullptr, winuiTextSetClipboardAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "COUNT", winuiTextGetCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", winuiTextGetLineCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NC", iupTextGetNCAttrib, winuiTextSetNCAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "SCROLLTO", nullptr, winuiTextSetScrollToAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", nullptr, winuiTextSetScrollToPosAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ALIGNMENT", nullptr, winuiTextSetAlignmentAttrib, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, winuiTextSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, winuiTextSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, winuiTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CUEBANNER", nullptr, winuiTextSetCueBannerAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSIZE", nullptr, winuiTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", nullptr, winuiTextSetRemoveFormattingAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LOADRTF", nullptr, winuiTextSetLoadRtfAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVERTF", nullptr, winuiTextSetSaveRtfAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PASSWORD", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPENDNEWLINE", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "OVERWRITE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", winuiTextGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
}
