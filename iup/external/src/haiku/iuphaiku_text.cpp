/** \file
 * \brief Haiku Text Implementation
 *
 * Single-line: BTextControl. Multi-line: BTextView in BScrollView.
 *
 * See Copyright Notice in "iup.h"
 */

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

#include <Bitmap.h>
#include <Button.h>
#include <Clipboard.h>
#include <ControlLook.h>
#include <Cursor.h>
#include <Font.h>
#include <GraphicsDefs.h>
#include <InterfaceDefs.h>
#include <Looper.h>
#include <Message.h>
#include <MessageFilter.h>
#include <MessageQueue.h>
#include <Rect.h>
#include <Region.h>
#include <String.h>
#include <ScrollView.h>
#include <TextControl.h>
#include <TextView.h>
#include <View.h>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_array.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_key.h"
#include "iup_mask.h"
#include "iup_text.h"
#include "iup_drvfont.h"
}

#include "iuphaiku_drv.h"


#define IUPHAIKU_TEXT_MODIFIED_MSG 'IupT'
#define IUPHAIKU_TEXT_INVOKE_MSG   'IupI'
#define IUPHAIKU_TEXT_CARET_MSG    'IupK'

static void haikuTextFireCaretCb(Ihandle* ih, BTextView* tv);

/* B_KEY_DOWN filter on the inner BTextView for char-by-char ACTION dispatch. */
class IupHaikuTextKeyFilter : public BMessageFilter
{
public:
  explicit IupHaikuTextKeyFilter(Ihandle* ih)
    : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_KEY_DOWN),
      fIhandle(ih) {}

  filter_result Filter(BMessage* msg, BHandler** target) override
  {
    if (!fIhandle || !fIhandle->handle || fIhandle->data->disable_callbacks)
      return B_DISPATCH_MESSAGE;

    const char* bytes = nullptr;
    ssize_t byte_count = 0;
    if (msg->FindData("bytes", B_STRING_TYPE, reinterpret_cast<const void**>(&bytes), &byte_count) != B_OK || !bytes)
      return B_DISPATCH_MESSAGE;

    BTextView* tv = nullptr;
    if (target && *target) tv = dynamic_cast<BTextView*>(*target);
    if (!tv) return B_DISPATCH_MESSAGE;

    /* K_ANY dispatch walks up the IUP parent chain so dialog-level handlers see the key first. */
    int32 raw_char = 0, mods = 0, raw_key = 0;
    msg->FindInt32("raw_char", &raw_char);
    msg->FindInt32("key", &raw_key);
    msg->FindInt32("modifiers", &mods);
    int code = iuphaikuKeyDecode(static_cast<unsigned char>(bytes[0]), static_cast<int>(raw_char), static_cast<int>(raw_key), static_cast<unsigned>(mods));
    if (code)
    {
      int r = (mods & B_COMMAND_KEY) ? IUP_DEFAULT : iupKeyCallKeyCb(fIhandle, code);
      iuphaikuKeyMark(msg);
      if (r == IUP_CLOSE) { IupExitLoop(); return B_SKIP_MESSAGE; }
      if (r == IUP_IGNORE) return B_SKIP_MESSAGE;
    }

    auto action_cb = reinterpret_cast<IFnis>(IupGetCallback(fIhandle, "ACTION"));
    if (!action_cb && !fIhandle->data->mask && fIhandle->data->nc <= 0)
      return B_DISPATCH_MESSAGE;

    /* "bytes" is stored null-terminated, FindData reports size+1 */
    int char_len = (byte_count > 0 && bytes[byte_count - 1] == 0) ? static_cast<int>(byte_count) - 1 : static_cast<int>(byte_count);

    /* Control keys (incl. Tab/Enter for navigate/invoke) bypass the mask. */
    if (char_len == 1 && static_cast<unsigned char>(bytes[0]) < B_SPACE)
      return B_DISPATCH_MESSAGE;

    int32 sel_s = 0, sel_e = 0;
    tv->GetSelection(&sel_s, &sel_e);

    char tmp[8] = {0};
    int copy = char_len < 7 ? char_len : 7;
    memcpy(tmp, bytes, copy);

    const char* filter = iupAttribGet(fIhandle, "FILTER");
    if (filter)
    {
      if (iupStrEqualNoCase(filter, "NUMBER"))
      {
        for (int i = 0; i < copy; i++)
          if (tmp[i] < '0' || tmp[i] > '9')
            return B_SKIP_MESSAGE;
      }
      else if (iupStrEqualNoCase(filter, "UPPERCASE") || iupStrEqualNoCase(filter, "LOWERCASE"))
      {
        bool to_upper = iupStrEqualNoCase(filter, "UPPERCASE");
        bool changed = false;
        for (int i = 0; i < copy; i++)
        {
          char c = static_cast<char>(to_upper ? iup_toupper(tmp[i]) : iup_tolower(tmp[i]));
          if (c != tmp[i]) { tmp[i] = c; changed = true; }
        }
        if (changed)
        {
          msg->ReplaceData("bytes", B_STRING_TYPE, tmp, copy + 1);
          if (copy == 1)
          {
            int8 raw = static_cast<int8>(tmp[0]);
            if (msg->HasInt8("byte")) msg->ReplaceInt8("byte", raw);
            else                       msg->AddInt8("byte", raw);
          }
        }
      }
    }

    int ret = iupEditCallActionCb(fIhandle, action_cb, tmp, sel_s, sel_e,
                                  fIhandle->data->mask,
                                  fIhandle->data->nc, 0, 1);
    if (ret == 0) return B_SKIP_MESSAGE;
    if (ret != -1 && char_len == 1)
    {
      char rep[2] = { static_cast<char>(ret), 0 };
      msg->ReplaceData("bytes", B_STRING_TYPE, rep, 2);
      int8 raw = static_cast<int8>(rep[0]);
      if (msg->HasInt8("byte")) msg->ReplaceInt8("byte", raw);
      else                           msg->AddInt8("byte", raw);
    }
    return B_DISPATCH_MESSAGE;
  }

private:
  Ihandle* fIhandle;
};


static void haikuTextUndo(Ihandle* ih, BTextView* tv, bool want_redo)
{
  auto action_cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  bool is_redo = false;
  char* before;

  if (tv->UndoState(&is_redo) == B_UNDO_UNAVAILABLE || is_redo != want_redo)
    return;

  before = iupStrDup(tv->Text());
  tv->Undo(be_clipboard);

  if ((action_cb || ih->data->mask || ih->data->nc) && !iupStrEqual(before, tv->Text()))
  {
    char* value = iupStrDup(tv->Text());
    if (!iupEditCheckNewValue(ih, action_cb, value, ih->data->mask, ih->data->nc, 1))
    {
      ih->data->disable_callbacks = 1;
      tv->Undo(be_clipboard);
      ih->data->disable_callbacks = 0;
    }
    free(value);
  }

  free(before);
}

class IupHaikuTextUndoFilter : public BMessageFilter
{
public:
  explicit IupHaikuTextUndoFilter(Ihandle* ih)
    : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_UNDO),
      fIhandle(ih) {}

  filter_result Filter(BMessage* msg, BHandler** target) override
  {
    auto* tv = dynamic_cast<BTextView*>(*target);
    (void)msg;
    if (!tv || !fIhandle || !fIhandle->handle || fIhandle->data->disable_callbacks)
      return B_DISPATCH_MESSAGE;

    bool is_redo = false;
    if (tv->UndoState(&is_redo) == B_UNDO_UNAVAILABLE)
      return B_DISPATCH_MESSAGE;

    haikuTextUndo(fIhandle, tv, is_redo);
    return B_SKIP_MESSAGE;
  }

private:
  Ihandle* fIhandle;
};

static bool haikuTextWheel(Ihandle* ih, BView* view, BMessage* msg)
{
  auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, "WHEEL_CB"));
  float dy = 0.0f;
  if (!cb || msg->FindFloat("be:wheel_delta_y", &dy) != B_OK || dy == 0.0f)
    return false;

  int32 mods = 0;
  if (msg->FindInt32("modifiers", &mods) != B_OK)
    mods = static_cast<int32>(modifiers());

  BPoint pt;
  uint32 buttons = 0;
  view->GetMouse(&pt, &buttons, false);

  char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  iuphaikuButtonKeySetStatus(static_cast<unsigned>(mods), buttons, 0, status, 0);
  if (cb(ih, -dy, static_cast<int>(pt.x), static_cast<int>(pt.y), status) == IUP_CLOSE)
    IupExitLoop();
  return true;
}

class IupHaikuTextWheelFilter : public BMessageFilter
{
public:
  explicit IupHaikuTextWheelFilter(Ihandle* ih)
    : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_MOUSE_WHEEL_CHANGED),
      fIhandle(ih) {}

  filter_result Filter(BMessage* msg, BHandler** target) override
  {
    auto* view = dynamic_cast<BView*>(*target);
    if (!view || !fIhandle || !fIhandle->handle)
      return B_DISPATCH_MESSAGE;
    return haikuTextWheel(fIhandle, view, msg) ? B_SKIP_MESSAGE : B_DISPATCH_MESSAGE;
  }

private:
  Ihandle* fIhandle;
};

class IupHaikuTextCaretFilter : public BMessageFilter
{
public:
  explicit IupHaikuTextCaretFilter(BHandler* control)
    : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE), fControl(control) {}

  filter_result Filter(BMessage* msg, BHandler** target) override
  {
    (void)target;
    switch (msg->what)
    {
      case B_MOUSE_MOVED:
      {
        int32 buttons = 0;
        if (msg->FindInt32("buttons", &buttons) != B_OK || buttons == 0)
          break;
      }
      /* fall through */
      case B_KEY_DOWN:
      case B_MOUSE_DOWN:
      case B_MOUSE_UP:
      case B_SELECT_ALL:
      case B_PASTE:
      case B_CUT:
      case B_UNDO:
        if (fControl->Looper())
          fControl->Looper()->PostMessage(IUPHAIKU_TEXT_CARET_MSG, fControl);
        break;
    }
    return B_DISPATCH_MESSAGE;
  }

private:
  BHandler* fControl;
};

IUP_DRV_API void iuphaikuDrawCueBanner(BTextControl* control, Ihandle* ih, BRect updateRect)
{
  const char* cue = iupAttribGet(ih, "CUEBANNER");
  if (!cue || !cue[0]) return;
  if (control->TextLength() != 0) return;
  BTextView* tv = control->TextView();
  if (!tv || tv->IsFocus()) return;

  BRect tf = tv->Frame();
  if (!tf.Intersects(updateRect)) return;

  BFont font;
  rgb_color text_color;
  tv->GetFontAndColor(0, &font, &text_color);
  control->SetFont(&font);
  control->SetHighColor(mix_color(text_color, tv->ViewColor(), 128));
  control->SetLowColor(B_TRANSPARENT_COLOR);

  font_height fh;
  font.GetHeight(&fh);
  BPoint p(tf.left + ceilf(be_control_look->DefaultLabelSpacing() / 2.0f),
           tf.top + ceilf((tf.Height() + 1 - fh.ascent - fh.descent) / 2.0f) + fh.ascent);
  control->DrawString(cue, p);
}

class IupHaikuTextControl : public BTextControl
{
public:
  explicit IupHaikuTextControl(Ihandle* ih)
    : BTextControl(BRect(0, 0, 0, 0), "iup_text", nullptr, "",
                   nullptr, B_FOLLOW_NONE),
      fIhandle(ih), fKeyFilter(nullptr), fUndoFilter(nullptr), fWheelFilter(nullptr), fCaretFilter(nullptr), fMute(0)
  {
    BTextControl::SetDivider(0);
    /* Keep B_NAVIGABLE: SetFlags syncs it to the inner view, else Tab skips it. */
    SetFlags(Flags() | B_DRAW_ON_CHILDREN | B_NAVIGABLE);
  }

  ~IupHaikuTextControl() override
  {
    if (fKeyFilter && TextView())
      TextView()->RemoveFilter(fKeyFilter);
    delete fKeyFilter;
    if (fUndoFilter && TextView())
      TextView()->RemoveFilter(fUndoFilter);
    delete fUndoFilter;
    if (fWheelFilter && TextView())
      TextView()->RemoveFilter(fWheelFilter);
    delete fWheelFilter;
    if (fCaretFilter && TextView())
      TextView()->RemoveFilter(fCaretFilter);
    delete fCaretFilter;
  }

  void AttachedToWindow() override
  {
    BTextControl::AttachedToWindow();
    SetTarget(this);
    SetModificationMessage(new BMessage(IUPHAIKU_TEXT_MODIFIED_MSG));
    /* Invoked on Enter and on focus loss with a changed value. */
    SetMessage(new BMessage(IUPHAIKU_TEXT_INVOKE_MSG));

    if (fIhandle && !fKeyFilter && TextView())
    {
      fKeyFilter = new IupHaikuTextKeyFilter(fIhandle);
      TextView()->AddFilter(fKeyFilter);
      fUndoFilter = new IupHaikuTextUndoFilter(fIhandle);
      TextView()->AddFilter(fUndoFilter);
      fWheelFilter = new IupHaikuTextWheelFilter(fIhandle);
      TextView()->AddFilter(fWheelFilter);
      fCaretFilter = new IupHaikuTextCaretFilter(this);
      TextView()->AddFilter(fCaretFilter);
    }
  }

  /* the inner BTextView holds the focus and invalidates on focus change */
  void Draw(BRect updateRect) override
  {
    BTextControl::Draw(updateRect);
    bool focused = TextView() && TextView()->IsFocus();
    if (focused != fLastFocus)
    {
      fLastFocus = focused;
      if (fIhandle) iuphaikuFocusInOutEvent(fIhandle, focused ? 1 : 0);
    }
  }

  /* SetDivider resets fText's frame; SetInsets + SetTextRect drive _ResetTextRect to re-center H and V. */
  void FrameResized(float w, float h) override
  {
    BTextControl::FrameResized(w, h);
    SetDivider(0);
    BTextView* tv = TextView();
    if (!tv || !tv->Bounds().IsValid()) return;

    float h_inset = floorf(be_control_look->DefaultLabelSpacing() / 2.0f);
    float line_h = tv->LineHeight(0);
    float v_inset = (tv->Bounds().Height() + 1 - line_h) / 2;
    if (v_inset < 1) v_inset = 1;
    tv->SetInsets(h_inset, v_inset, h_inset, v_inset);
    tv->SetTextRect(tv->Bounds());
  }

  void MessageReceived(BMessage* msg) override
  {
    if (msg && msg->what == IUPHAIKU_TEXT_MODIFIED_MSG && fIhandle)
    {
      Ihandle* ih = fIhandle;
      Icallback cb = IupGetCallback(ih, "VALUECHANGED_CB");
      if (cb && cb(ih) == IUP_CLOSE) { IupExitLoop(); return; }
      if (iupObjectCheck(ih) && ih->handle && TextView()) haikuTextFireCaretCb(ih, TextView());
      return;
    }
    if (msg && msg->what == IUPHAIKU_TEXT_CARET_MSG)
    {
      if (fIhandle && TextView() && !Looper()->MessageQueue()->FindMessage(static_cast<uint32>(IUPHAIKU_TEXT_MODIFIED_MSG), 0))
        haikuTextFireCaretCb(fIhandle, TextView());
      return;
    }
    /* Async, so focus already moved; call KILLFOCUS_CB directly past the guard. */
    if (msg && msg->what == IUPHAIKU_TEXT_INVOKE_MSG && fIhandle)
    {
      Icallback cb = IupGetCallback(fIhandle, "KILLFOCUS_CB");
      if (cb)
      {
        int ret = cb(fIhandle);
        if (ret == IUP_CLOSE) IupExitLoop();
      }
      return;
    }
    BTextControl::MessageReceived(msg);
  }

  void DrawAfterChildren(BRect updateRect) override
  {
    if (fIhandle)
      iuphaikuDrawCueBanner(this, fIhandle, updateRect);
  }

  /* Clear the modification message around programmatic SetText so VALUECHANGED_CB stays user-only. */
  void MuteBegin()
  {
    if (fMute++ == 0)
      SetModificationMessage(nullptr);
  }
  void MuteEnd()
  {
    if (fMute > 0 && --fMute == 0)
      SetModificationMessage(new BMessage(IUPHAIKU_TEXT_MODIFIED_MSG));
  }

  void SetIhandle(Ihandle* ih) { fIhandle = ih; }

private:
  Ihandle* fIhandle;
  IupHaikuTextKeyFilter* fKeyFilter;
  IupHaikuTextUndoFilter* fUndoFilter;
  IupHaikuTextWheelFilter* fWheelFilter;
  IupHaikuTextCaretFilter* fCaretFilter;
  int fMute;
  bool fLastFocus = false;
};


static void haikuTextShiftLinks(Ihandle* ih, int32 from, int32 delta)
{
  int count = iupAttribGetInt(ih, "_IUPHAIKU_LINK_COUNT");
  for (int i = 0; i < count; i++)
  {
    char key[64];
    snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", i);
    int s = 0, e = 0;
    const char* range = iupAttribGet(ih, key);
    if (!range || iupStrToIntInt(range, &s, &e, ':') != 2) continue;
    if (s >= from) s += delta;
    if (e >= from) e += delta;
    iupAttribSetStrf(ih, key, "%d:%d", s, e);
  }
}

static void haikuTextCollapseLinks(Ihandle* ih, int32 from, int32 to)
{
  int count = iupAttribGetInt(ih, "_IUPHAIKU_LINK_COUNT");
  for (int i = 0; i < count; i++)
  {
    char key[64];
    snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", i);
    int s = 0, e = 0;
    const char* range = iupAttribGet(ih, key);
    if (!range || iupStrToIntInt(range, &s, &e, ':') != 2) continue;
    s = (s <= from) ? s : (s >= to ? s - (to - from) : from);
    e = (e <= from) ? e : (e >= to ? e - (to - from) : from);
    iupAttribSetStrf(ih, key, "%d:%d", s, e);
  }
}

class IupHaikuTextView : public BTextView
{
public:
  struct BgRange { int32 start; int32 end; rgb_color color; };
  struct FgRange { int32 start; int32 end; };
  struct ImageRange { int32 offset; BBitmap* bm; int w; int h; };

  explicit IupHaikuTextView(Ihandle* ih)
    : BTextView(BRect(0, 0, 100, 100), "iup_textview", BRect(2, 2, 98, 98),
                B_FOLLOW_ALL_SIDES, B_WILL_DRAW | B_NAVIGABLE | B_FRAME_EVENTS),
      fIhandle(ih), fSuppress(false), fOverwrite(false),
      fLinkCursor(B_CURSOR_ID_FOLLOW_LINK)
  {
    SetInsets(2, 2, 2, 2);
  }

  void MessageReceived(BMessage* msg) override
  {
    if (msg->what == B_MOUSE_WHEEL_CHANGED && fIhandle && haikuTextWheel(fIhandle, this, msg))
      return;
    BTextView::MessageReceived(msg);
    if (fIhandle) haikuTextFireCaretCb(fIhandle, this);
  }

  void MakeFocus(bool focused = true) override
  {
    BTextView::MakeFocus(focused);
    if (fIhandle) iuphaikuFocusInOutEvent(fIhandle, focused ? 1 : 0);
  }

  void Draw(BRect updateRect) override
  {
    BTextView::Draw(updateRect);
    if (!fBgRanges.empty())
    {
      PushState();
      SetDrawingMode(B_OP_ALPHA);
      SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
      for (const auto& bg : fBgRanges)
      {
        if (bg.start >= bg.end) continue;
        BRegion reg;
        GetTextRegion(bg.start, bg.end, &reg);
        rgb_color c = bg.color;
        c.alpha = 110;
        SetHighColor(c);
        for (int32 j = 0; j < reg.CountRects(); ++j)
        {
          BRect r = reg.RectAt(j);
          if (r.Intersects(updateRect)) FillRect(r);
        }
      }
      PopState();
    }
    if (!fImageRanges.empty())
    {
      PushState();
      SetDrawingMode(B_OP_ALPHA);
      SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_COMPOSITE);
      for (const auto& ir : fImageRanges)
      {
        if (!ir.bm) continue;
        float lh = 0;
        BPoint p = PointAt(ir.offset, &lh);
        BRect dst(p.x, p.y, p.x + ir.w - 1, p.y + ir.h - 1);
        if (dst.Intersects(updateRect)) DrawBitmap(ir.bm, dst);
      }
      PopState();
    }
  }

  void AddBgRange(int32 start, int32 end, rgb_color color)
  {
    if (start >= end) return;
    fBgRanges.push_back({start, end, color});
    Invalidate();
  }

  void ClearBgRanges(int32 from, int32 to)
  {
    if (from <= 0 && to >= TextLength())
    {
      fBgRanges.clear();
    }
    else
    {
      std::vector<BgRange> kept;
      for (const auto& r : fBgRanges)
      {
        if (r.end <= from || r.start >= to) kept.push_back(r);
      }
      fBgRanges.swap(kept);
    }
    Invalidate();
  }

  void AddImageRange(int32 offset, BBitmap* bm, int w, int h)
  {
    if (!bm) return;
    fImageRanges.push_back({offset, bm, w, h});
    Invalidate();
  }

  void ClearImageRanges(int32 from, int32 to)
  {
    if (from <= 0 && to >= TextLength())
    {
      fImageRanges.clear();
    }
    else
    {
      std::vector<ImageRange> kept;
      for (const auto& r : fImageRanges)
      {
        if (r.offset < from || r.offset >= to) kept.push_back(r);
      }
      fImageRanges.swap(kept);
    }
    Invalidate();
  }

  void ShiftImageRanges(int32 from, int32 delta)
  {
    for (auto& range : fImageRanges)
      if (range.offset >= from) range.offset += delta;
  }

  void AddFgRange(int32 start, int32 end)
  {
    if (start < end) fFgRanges.push_back({start, end});
  }

  void ClearFgRanges(int32 from, int32 to)
  {
    std::vector<FgRange> kept;
    for (const auto& r : fFgRanges)
    {
      if (r.end <= from || r.start >= to) kept.push_back(r);
    }
    fFgRanges.swap(kept);
  }

  const std::vector<FgRange>& FgRanges() const { return fFgRanges; }

  /* tag backgrounds, colors and links follow inserted and deleted text */
  void ShiftTagRanges(int32 offset, int32 length)
  {
    ShiftImageRanges(offset, length);
    for (auto& range : fBgRanges)
    {
      if (range.start >= offset) range.start += length;
      if (range.end >= offset) range.end += length;
    }
    for (auto& range : fFgRanges)
    {
      if (range.start >= offset) range.start += length;
      if (range.end >= offset) range.end += length;
    }
    if (fIhandle) haikuTextShiftLinks(fIhandle, offset, length);
  }

  void CollapseTagRanges(int32 from, int32 to)
  {
    auto collapse = [from, to](int32 p) { return p <= from ? p : (p >= to ? p - (to - from) : from); };
    ClearImageRanges(from, to);
    ShiftImageRanges(to, from - to);
    std::vector<BgRange> bg_kept;
    for (auto range : fBgRanges)
    {
      range.start = collapse(range.start);
      range.end = collapse(range.end);
      if (range.start < range.end) bg_kept.push_back(range);
    }
    fBgRanges.swap(bg_kept);
    std::vector<FgRange> fg_kept;
    for (auto range : fFgRanges)
    {
      range.start = collapse(range.start);
      range.end = collapse(range.end);
      if (range.start < range.end) fg_kept.push_back(range);
    }
    fFgRanges.swap(fg_kept);
    if (fIhandle) haikuTextCollapseLinks(fIhandle, from, to);
  }

protected:
  void InsertText(const char* text, int32 length, int32 offset, const text_run_array* runs) override
  {
    if (fSuppress || !fIhandle || fIhandle->data->disable_callbacks)
    {
      BTextView::InsertText(text, length, offset, runs);
      ShiftTagRanges(offset, length);
      return;
    }

    bool overwrite = fOverwrite && length == 1 && text && text[0] != '\n' &&
                     offset < TextLength() && ByteAt(offset) != '\n';

    const char* filter = iupAttribGet(fIhandle, "FILTER");
    char* filter_buf = nullptr;
    if (filter && text && length > 0)
    {
      if (iupStrEqualNoCase(filter, "NUMBER"))
      {
        for (int32 i = 0; i < length; i++)
          if (text[i] < '0' || text[i] > '9') return;
      }
      else if (iupStrEqualNoCase(filter, "UPPERCASE") || iupStrEqualNoCase(filter, "LOWERCASE"))
      {
        bool to_upper = iupStrEqualNoCase(filter, "UPPERCASE");
        filter_buf = static_cast<char*>(malloc(length));
        if (filter_buf)
        {
          for (int32 i = 0; i < length; i++)
            filter_buf[i] = static_cast<char>(to_upper ? iup_toupper(text[i]) : iup_tolower(text[i]));
          text = filter_buf;
        }
      }
    }

    auto action_cb = reinterpret_cast<IFnis>(IupGetCallback(fIhandle, "ACTION"));
    if (action_cb || fIhandle->data->mask || fIhandle->data->nc > 0)
    {
      int32 sel_s = 0, sel_e = 0;
      GetSelection(&sel_s, &sel_e);
      int start = (offset == sel_s) ? sel_s : offset;
      int end   = (offset == sel_s) ? sel_e : offset;
      if (overwrite && start == end)
        end++;

      char* tmp = static_cast<char*>(malloc(length + 1));
      memcpy(tmp, text, length);
      tmp[length] = '\0';

      int ret = iupEditCallActionCb(fIhandle, action_cb, tmp, start, end,
                                    reinterpret_cast<void*>(fIhandle->data->mask),
                                    fIhandle->data->nc, 0, 1);
      free(tmp);

      if (ret == 0) { free(filter_buf); return; }
      if (overwrite)
        OverwriteDelete(offset);
      if (ret != -1 && length == 1)
      {
        char rep = static_cast<char>(ret);
        BTextView::InsertText(&rep, 1, offset, runs);
        ShiftTagRanges(offset, 1);
        fireValueChanged();
        free(filter_buf);
        return;
      }
    }
    else if (overwrite)
      OverwriteDelete(offset);

    BTextView::InsertText(text, length, offset, runs);
    ShiftTagRanges(offset, length);
    fireValueChanged();
    free(filter_buf);
  }

  void OverwriteDelete(int32 offset)
  {
    BTextView::DeleteText(offset, offset + 1);
    CollapseTagRanges(offset, offset + 1);
  }

  void DeleteText(int32 fromOffset, int32 toOffset) override
  {
    if (fSuppress || !fIhandle || fIhandle->data->disable_callbacks)
    {
      BTextView::DeleteText(fromOffset, toOffset);
      CollapseTagRanges(fromOffset, toOffset);
      return;
    }

    auto action_cb = reinterpret_cast<IFnis>(IupGetCallback(fIhandle, "ACTION"));
    if (action_cb || fIhandle->data->mask)
    {
      int ret = iupEditCallActionCb(fIhandle, action_cb, nullptr,
                                    fromOffset, toOffset,
                                    fIhandle->data->mask,
                                    fIhandle->data->nc, 0, 1);
      if (ret == 0) return;
    }

    BTextView::DeleteText(fromOffset, toOffset);
    CollapseTagRanges(fromOffset, toOffset);
    fireValueChanged();
  }

public:
  void KeyDown(const char* bytes, int32 numBytes) override
  {
    BTextView::KeyDown(bytes, numBytes);
    if (fIhandle) haikuTextFireCaretCb(fIhandle, this);
  }

  void MouseUp(BPoint where) override
  {
    BTextView::MouseUp(where);
    if (fIhandle) haikuTextFireCaretCb(fIhandle, this);
  }

  bool LinkAt(BPoint where) const
  {
    if (!fIhandle) return false;
    int count = iupAttribGetInt(fIhandle, "_IUPHAIKU_LINK_COUNT");
    if (count <= 0) return false;
    int32 pos = this->OffsetAt(where);
    for (int i = 0; i < count; ++i)
    {
      char key[64];
      snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", i);
      int s = 0, e = 0;
      if (iupStrToIntInt(iupAttribGet(fIhandle, key), &s, &e, ':') == 2 &&
          pos >= s && pos < e)
        return true;
    }
    return false;
  }

  void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override
  {
    BTextView::MouseMoved(where, transit, drag);
    if (fIhandle) haikuTextFireCaretCb(fIhandle, this);
    if (transit == B_EXITED_VIEW || transit == B_OUTSIDE_VIEW) return;
    SetViewCursor(LinkAt(where) ? &fLinkCursor : B_CURSOR_I_BEAM, true);
  }

  void MouseDown(BPoint where) override
  {
    if (fIhandle && !fIhandle->data->disable_callbacks)
    {
      int count = iupAttribGetInt(fIhandle, "_IUPHAIKU_LINK_COUNT");
      if (count > 0)
      {
        int32 pos = OffsetAt(where);
        for (int i = 0; i < count; ++i)
        {
          char key[64];
          snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", i);
          int s = 0, e = 0;
          if (iupStrToIntInt(iupAttribGet(fIhandle, key), &s, &e, ':') == 2 &&
              pos >= s && pos < e)
          {
            snprintf(key, sizeof(key), "_IUPHAIKU_LINK_URL_%d", i);
            char* url = iupAttribGet(fIhandle, key);
            if (url)
            {
              IFns cb = reinterpret_cast<IFns>(IupGetCallback(fIhandle, "LINK_CB"));
              if (cb)
              {
                int ret = cb(fIhandle, url);
                if (ret == IUP_CLOSE) IupExitLoop();
                if (ret == IUP_DEFAULT) iupTextOpenLink(fIhandle, url);
              }
              else
              {
                iupTextOpenLink(fIhandle, url);
              }
              return;
            }
          }
        }
      }
    }
    BTextView::MouseDown(where);
    if (fIhandle) haikuTextFireCaretCb(fIhandle, this);
  }

  void SetIhandle(Ihandle* ih) { fIhandle = ih; }
  void SetSuppress(bool s) { fSuppress = s; }
  void SetOverwrite(bool o) { fOverwrite = o; }

private:
  void fireValueChanged()
  {
    if (!fIhandle || fIhandle->data->disable_callbacks) return;
    Icallback cb = IupGetCallback(fIhandle, "VALUECHANGED_CB");
    if (cb)
    {
      int ret = cb(fIhandle);
      if (ret == IUP_CLOSE) IupExitLoop();
    }
  }

  Ihandle* fIhandle;
  bool fSuppress;
  bool fOverwrite;
  BCursor fLinkCursor;
  std::vector<BgRange> fBgRanges;
  std::vector<FgRange> fFgRanges;
  std::vector<ImageRange> fImageRanges;
};


static void haikuTextFireCaretCb(Ihandle* ih, BTextView* tv)
{
  if (!ih || !tv) return;
  if (ih->data->disable_callbacks) return;

  auto cb = reinterpret_cast<IFniii>(IupGetCallback(ih, "CARET_CB"));
  if (!cb) return;

  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  int pos = iupStrUtf8ByteToChar(tv->Text(), s);

  int last = iupAttribGetInt(ih, "_IUPHAIKU_LAST_CARET");
  if (last == pos + 1) return;
  iupAttribSetInt(ih, "_IUPHAIKU_LAST_CARET", pos + 1);

  int32 ln = tv->LineAt(s);
  int lin = ln + 1;
  int col = pos - iupStrUtf8ByteToChar(tv->Text(), tv->OffsetAt(ln)) + 1;
  if (cb(ih, lin, col, pos) == IUP_CLOSE) IupExitLoop();
}

static void haikuTextRecordCaret(Ihandle* ih, BTextView* tv)
{
  if (!IupGetCallback(ih, "CARET_CB"))
    return;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  iupAttribSetInt(ih, "_IUPHAIKU_LAST_CARET", iupStrUtf8ByteToChar(tv->Text(), s) + 1);
}

#define IUPHAIKU_SPIN_UP_MSG   'IupU'
#define IUPHAIKU_SPIN_DOWN_MSG 'IupD'

class IupHaikuSpinWrap : public BView
{
public:
  IupHaikuSpinWrap(Ihandle* ih, IupHaikuTextControl* tc)
    : BView(BRect(0, 0, 0, 0), "iup_spin_wrap", B_FOLLOW_NONE,
            B_WILL_DRAW | B_FRAME_EVENTS),
      fIhandle(ih), fText(tc),
      fMin(0), fMax(100), fStep(1), fValue(0), fWrap(false)
  {
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    fUp   = new BButton(BRect(0,0,0,0), "iup_spin_up",   "+",
                        new BMessage(IUPHAIKU_SPIN_UP_MSG),   B_FOLLOW_NONE);
    fDown = new BButton(BRect(0,0,0,0), "iup_spin_down", "\xe2\x88\x92",  /* − */
                        new BMessage(IUPHAIKU_SPIN_DOWN_MSG), B_FOLLOW_NONE);
    AddChild(fText);
    AddChild(fUp);
    AddChild(fDown);
  }

  IupHaikuTextControl* TextControl() const { return fText; }
  void SetMin(int32 v)  { fMin = v; }
  void SetMax(int32 v)  { fMax = v; }
  void SetStep(int32 v) { fStep = v > 0 ? v : 1; }
  void SetWrap(bool w)  { fWrap = w; }
  void SetButtonsEnabled(bool e) { if (fUp) fUp->SetEnabled(e); if (fDown) fDown->SetEnabled(e); }
  int32 Value() const { return fValue; }
  void SetSpinValue(int32 v) { fValue = v; }
  int32 Clamp(int32 v) const { return v < fMin ? fMin : (v > fMax ? fMax : v); }

  bool IsSpinAuto() const
  {
    return !fIhandle || iupAttribGetBoolean(fIhandle, "SPINAUTO");
  }

  void SetIhandle(Ihandle* ih) { fIhandle = ih; if (fText) fText->SetIhandle(ih); }

  void AttachedToWindow() override
  {
    BView::AttachedToWindow();
    fUp->SetTarget(this);
    fDown->SetTarget(this);
  }

  void FrameResized(float w, float h) override
  {
    BView::FrameResized(w, h);
    Layout();
  }

  void Layout()
  {
    BRect b = Bounds();
    float btn_w = 22;
    fText->MoveTo(0, 0);
    fText->ResizeTo(b.Width() - btn_w - 2, b.Height());
    float half = (b.Height() - 1) / 2;
    fUp->MoveTo(b.Width() - btn_w, 0);
    fUp->ResizeTo(btn_w, half);
    fDown->MoveTo(b.Width() - btn_w, half + 1);
    fDown->ResizeTo(btn_w, b.Height() - half - 1);
  }

  void MessageReceived(BMessage* msg) override
  {
    if (msg && msg->what == IUPHAIKU_SPIN_UP_MSG)   { Adjust(+1); return; }
    if (msg && msg->what == IUPHAIKU_SPIN_DOWN_MSG) { Adjust(-1); return; }
    BView::MessageReceived(msg);
  }

private:
  void Adjust(int dir)
  {
    int32 nw = fValue + dir * fStep;
    if (nw > fMax) nw = fWrap ? fMin : fMax;
    if (nw < fMin) nw = fWrap ? fMax : fMin;
    fValue = nw;
    if (IsSpinAuto())
    {
      char buf[32];
      snprintf(buf, sizeof(buf), "%d", static_cast<int>(nw));
      fText->MuteBegin();
      fText->SetText(buf);
      fText->MuteEnd();
    }
    if (fIhandle)
    {
      IFni cb = reinterpret_cast<IFni>(IupGetCallback(fIhandle, "SPIN_CB"));
      if (cb) cb(fIhandle, static_cast<int>(nw));
    }
  }

  Ihandle* fIhandle;
  IupHaikuTextControl* fText;
  BButton* fUp;
  BButton* fDown;
  int32 fMin, fMax, fStep, fValue;
  bool fWrap;
};

static IupHaikuSpinWrap* haikuTextGetSpinWrap(Ihandle* ih)
{
  if (!ih || !ih->handle || ih->data->is_multiline) return nullptr;
  return dynamic_cast<IupHaikuSpinWrap*>(reinterpret_cast<BView*>(ih->handle));
}

static BTextControl* haikuTextGetTextControl(Ihandle* ih)
{
  if (!ih || !ih->handle || ih->data->is_multiline) return nullptr;
  if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
    return sw->TextControl();
  return reinterpret_cast<BTextControl*>(ih->handle);
}

static BTextView* haikuTextGetEditor(Ihandle* ih)
{
  if (!ih || !ih->handle) return nullptr;
  if (ih->data->is_multiline)
    return reinterpret_cast<BTextView*>(iupAttribGet(ih, "_IUPHAIKU_TEXT_INNER"));
  BTextControl* tc = haikuTextGetTextControl(ih);
  return tc ? tc->TextView() : nullptr;
}

static BLooper* haikuTextGetLooper(Ihandle* ih)
{
  if (!ih || !ih->handle) return nullptr;
  return (reinterpret_cast<BView*>(ih->handle))->Looper();
}

static IupHaikuTextView* haikuTextGetMultilineView(Ihandle* ih)
{
  if (!ih || !ih->data->is_multiline) return nullptr;
  return reinterpret_cast<IupHaikuTextView*>(iupAttribGet(ih, "_IUPHAIKU_TEXT_INNER"));
}

/* BTextView offsets are byte offsets into the UTF-8 buffer; IUP positions are character indices. */
static int32 haikuTextCharToByte(BTextView* tv, int char_pos)
{
  return static_cast<int32>(iupStrUtf8CharToByte(tv->Text(), char_pos));
}

static int haikuTextByteToChar(BTextView* tv, int32 byte_pos)
{
  return iupStrUtf8ByteToChar(tv->Text(), static_cast<int>(byte_pos));
}

static int32 haikuTextLinColToByte(BTextView* tv, int lin, int col)
{
  int32 lines = tv->CountLines();
  int32 start, end, b;

  if (lin < 1) lin = 1;
  if (lin > lines) lin = lines;
  start = tv->OffsetAt(lin - 1);
  end = lin < lines ? tv->OffsetAt(lin) : tv->TextLength();
  if (end > start && tv->ByteAt(end - 1) == '\n')
    end--;

  for (b = start; col > 1 && b < end; col--)
  {
    b++;
    while (b < end && (tv->ByteAt(b) & 0xC0) == 0x80)
      b++;
  }
  return b;
}

static void haikuTextByteToLinCol(BTextView* tv, int32 byte_pos, int* lin, int* col)
{
  int32 ln = tv->LineAt(byte_pos);
  int32 b;

  *lin = ln + 1;
  *col = 1;
  for (b = tv->OffsetAt(ln); b < byte_pos; b++)
  {
    if ((tv->ByteAt(b) & 0xC0) != 0x80)
      (*col)++;
  }
}

static int haikuTextParseRange(BTextView* tv, const char* sel, bool one_based, int32* start, int32* end, int char_offset = 0)
{
  if (!tv || !sel) return 0;
  int s = 0, e = 0;
  if (iupStrToIntInt(sel, &s, &e, ':') != 2) return 0;
  if (one_based) { s -= 1; e -= 1; }
  s += char_offset;
  e += char_offset;
  if (s < 0) s = 0;
  if (e < s) e = s;
  *start = haikuTextCharToByte(tv, s);
  *end = haikuTextCharToByte(tv, e);
  return 1;
}

static void haikuTextSetTextSuppressed(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    IupHaikuTextView* tv = haikuTextGetMultilineView(ih);
    if (tv)
    {
      tv->SetSuppress(true);
      tv->SetText(value ? value : "");
      tv->SetSuppress(false);
    }
  }
  else
  {
    if (auto* tc = dynamic_cast<IupHaikuTextControl*>(haikuTextGetTextControl(ih)))
    {
      tc->MuteBegin();
      tc->SetText(value ? value : "");
      tc->MuteEnd();
    }
  }
}

static int haikuTextSetValueAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  haikuTextSetTextSuppressed(ih, value);
  return 0;
}

static char* haikuTextGetValueAttrib(Ihandle* ih)
{
  if (!ih->handle) return nullptr;
  if (ih->data->is_multiline)
  {
    BTextView* tv = haikuTextGetEditor(ih);
    if (!tv) return nullptr;
    int32 len = tv->TextLength();
    char* buf = iupStrGetMemory(len + 1);
    tv->GetText(0, len, buf);
    buf[len] = '\0';
    return buf;
  }
  BTextControl* tc = haikuTextGetTextControl(ih);
  return tc ? iupStrReturnStr(tc->Text()) : nullptr;
}

static int haikuTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 1;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  tv->MakeEditable(!iupStrBoolean(value));
  return 1;
}

static char* haikuTextGetReadOnlyAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  return iupStrReturnBoolean(!tv->IsEditable());
}

static char* haikuTextGetScrollVisibleAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline || !ih->handle) return const_cast<char*>("NO");
  auto* sv = reinterpret_cast<BScrollView*>(ih->handle);
  LooperLockGuard guard(haikuTextGetLooper(ih));
  BScrollBar* hb = sv->ScrollBar(B_HORIZONTAL);
  BScrollBar* vb = sv->ScrollBar(B_VERTICAL);
  int sb_h = (hb && !hb->IsHidden()) ? 1 : 0;
  int sb_v = (vb && !vb->IsHidden()) ? 1 : 0;
  if (sb_h && sb_v) return const_cast<char*>("YES");
  if (sb_h) return const_cast<char*>("HORIZONTAL");
  if (sb_v) return const_cast<char*>("VERTICAL");
  return const_cast<char*>("NO");
}

static int haikuTextSetBgColorAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  unsigned char r, g, b;
  if (!tv || !iupStrToRGB(value, &r, &g, &b)) return 1;

  rgb_color c = { r, g, b, 255 };
  LooperLockGuard guard(haikuTextGetLooper(ih));
  tv->SetViewColor(c);
  tv->SetLowColor(c);
  if (ih->data->is_multiline)
  {
    auto* container = reinterpret_cast<BView*>(ih->handle);
    container->SetViewColor(c);
    container->Invalidate();
  }
  tv->Invalidate();
  return 1;
}

static int haikuTextSetFontAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->has_formatting && ih->handle &&
      iuphaikuGetBFont(value) == reinterpret_cast<BFont*>(iupAttribGet(ih, "_IUPHAIKU_FONT_APPLIED")))
    return 1;
  return iupdrvSetFontAttrib(ih, value);
}

static rgb_color haikuTextDefaultColor(Ihandle* ih)
{
  unsigned char r, g, b;
  if (iupStrToRGB(iupAttribGet(ih, "_IUPHAIKU_DEFAULT_FGCOLOR"), &r, &g, &b))
    return (rgb_color){ r, g, b, 255 };
  return iuphaikuColor(B_DOCUMENT_TEXT_COLOR);
}

static int haikuTextSetFgColorAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  unsigned char r, g, b;
  if (!tv || !iupStrToRGB(value, &r, &g, &b)) return 1;

  rgb_color c = { r, g, b, 255 };
  LooperLockGuard guard(haikuTextGetLooper(ih));
  tv->SetHighColor(c);
  int32 length = tv->TextLength();
  if (ih->data->is_multiline && tv->IsStylable())
  {
    /* text outside the format tag colors follows the default */
    std::vector<IupHaikuTextView::FgRange> tagged = static_cast<IupHaikuTextView*>(tv)->FgRanges();
    std::sort(tagged.begin(), tagged.end(),
              [](const IupHaikuTextView::FgRange& a, const IupHaikuTextView::FgRange& b) { return a.start < b.start; });
    int32 pos = 0;
    for (const auto& range : tagged)
    {
      if (range.start > pos)
        tv->SetFontAndColor(pos, range.start, nullptr, 0, &c);
      if (range.end > pos)
        pos = range.end;
    }
    if (pos < length)
      tv->SetFontAndColor(pos, length, nullptr, 0, &c);
  }
  else
    tv->SetFontAndColor(0, length, nullptr, 0, &c);
  iupAttribSetStr(ih, "_IUPHAIKU_DEFAULT_FGCOLOR", value);
  tv->Invalidate();
  return 1;
}

static int haikuTextSetActiveAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle)
  {
    LooperLockGuard guard(haikuTextGetLooper(ih));
    if (ih->data->is_multiline)
    {
      BTextView* tv = haikuTextGetEditor(ih);
      if (tv) tv->MakeEditable(iupStrBoolean(value) && !iupAttribGetBoolean(ih, "READONLY"));
    }
    else
    {
      if (BTextControl* tc = haikuTextGetTextControl(ih))
        tc->SetEnabled(iupStrBoolean(value));
      if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
        sw->SetButtonsEnabled(iupStrBoolean(value));
      if (iupStrBoolean(value))
      {
        haikuTextSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));
        haikuTextSetFgColorAttrib(ih, iupAttribGetStr(ih, "FGCOLOR"));
      }
    }
  }
  return iupBaseSetActiveAttrib(ih, value);
}

static int haikuTextSetNCAttrib(Ihandle* ih, const char* value)
{
  int nc;
  if (!iupStrToInt(value, &nc)) return 0;
  ih->data->nc = nc;

  if (ih->handle && nc > 0 && !ih->data->is_multiline)
  {
    BTextControl* tc = haikuTextGetTextControl(ih);
    if (tc)
    {
      LooperLockGuard guard(tc->Looper());
      tc->TextView()->SetMaxBytes(nc);
    }
  }
  return 0;
}

static int haikuTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    int32 s = 0, e = 0;
    tv->GetSelection(&s, &e);
    tv->Select(e, e);
    return 0;
  }
  if (iupStrEqualNoCase(value, "ALL"))
  {
    tv->SelectAll();
    return 0;
  }
  int32 s = 0, e = 0;
  if (ih->data->is_multiline)
  {
    int lin1 = 1, col1 = 1, lin2 = 1, col2 = 1;
    if (!iupStrToLinColRange(value, &lin1, &col1, &lin2, &col2))
      return 0;
    s = haikuTextLinColToByte(tv, lin1, col1);
    e = haikuTextLinColToByte(tv, lin2, col2);
    tv->Select(s, e);
    return 0;
  }
  if (haikuTextParseRange(tv, value, true /*1-based*/, &s, &e))
    tv->Select(s, e);
  return 0;
}

static int haikuTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    int32 s = 0, e = 0;
    tv->GetSelection(&s, &e);
    tv->Select(e, e);
    return 0;
  }
  if (iupStrEqualNoCase(value, "ALL"))
  {
    tv->SelectAll();
    return 0;
  }
  int32 s = 0, e = 0;
  if (haikuTextParseRange(tv, value, false /*0-based*/, &s, &e))
    tv->Select(s, e);
  return 0;
}

static char* haikuTextGetSelectionAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (s == e) return nullptr;
  if (ih->data->is_multiline)
  {
    int lin1, col1, lin2, col2;
    haikuTextByteToLinCol(tv, s, &lin1, &col1);
    haikuTextByteToLinCol(tv, e, &lin2, &col2);
    return iupStrReturnStrf("%d,%d:%d,%d", lin1, col1, lin2, col2);
  }
  return iupStrReturnStrf("%d:%d", haikuTextByteToChar(tv, s) + 1, haikuTextByteToChar(tv, e) + 1);
}

static char* haikuTextGetSelectionPosAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (s == e) return nullptr;
  return iupStrReturnStrf("%d:%d", haikuTextByteToChar(tv, s), haikuTextByteToChar(tv, e));
}

static char* haikuTextGetSelectedTextAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (s == e) return nullptr;
  int len = e - s;
  char* buf = iupStrGetMemory(len + 1);
  tv->GetText(s, len, buf);
  buf[len] = '\0';
  return buf;
}

static int haikuTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  if (!value || !ih->handle) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (s == e) return 0;
  tv->Delete(s, e);
  int vlen = static_cast<int>(strlen(value));
  tv->Insert(s, value, vlen);
  tv->Select(s + vlen, s + vlen);
  return 0;
}

static int haikuTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  int pos = 0;
  if (!iupStrToInt(value, &pos)) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 byte = haikuTextCharToByte(tv, pos < 0 ? 0 : pos);
  tv->Select(byte, byte);
  tv->ScrollToOffset(byte);
  return 0;
}

static char* haikuTextGetCaretPosAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  return iupStrReturnInt(haikuTextByteToChar(tv, s));
}

static int haikuTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline)
  {
    int col = 1;
    iupStrToInt(value, &col);
    col--;
    if (col < 0) col = 0;
    return haikuTextSetCaretPosAttrib(ih, iupStrReturnInt(col));
  }
  int lin = 1, col = 1;
  if (iupStrToIntInt(value, &lin, &col, ',') != 2) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 byte = haikuTextLinColToByte(tv, lin, col);
  tv->Select(byte, byte);
  tv->ScrollToOffset(byte);
  return 0;
}

static char* haikuTextGetCaretAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (!ih->data->is_multiline) return iupStrReturnInt(haikuTextByteToChar(tv, s) + 1);
  int lin = 1, col = 1;
  haikuTextByteToLinCol(tv, s, &lin, &col);
  return iupStrReturnIntInt(lin, col, ',');
}

static int haikuTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (!value || !ih->handle) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));

  if (ih->data->is_multiline)
  {
    IupHaikuTextView* tv = haikuTextGetMultilineView(ih);
    if (!tv) return 0;
    int32 end = tv->TextLength();
    const char* prefix = (ih->data->append_newline && end > 0) ? "\n" : "";
    char* full = static_cast<char*>(malloc(strlen(prefix) + strlen(value) + 1));
    strcpy(full, prefix);
    strcat(full, value);
    ih->data->disable_callbacks = 1;
    tv->Insert(end, full, strlen(full));
    ih->data->disable_callbacks = 0;
    free(full);
    if (ih->data->append_scroll)
      tv->ScrollToOffset(tv->TextLength());
  }
  else
  {
    BTextControl* tc = haikuTextGetTextControl(ih);
    if (!tc) return 0;
    int32 len = tc->TextLength();
    char* full = static_cast<char*>(malloc(len + strlen(value) + 1));
    strcpy(full, tc->Text());
    strcat(full, value);
    if (auto* itc = dynamic_cast<IupHaikuTextControl*>(tc))
    {
      itc->MuteBegin();
      tc->SetText(full);
      itc->MuteEnd();
    }
    free(full);
  }
  return 0;
}

static int haikuTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (!value || !ih->handle) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  if (s != e) tv->Delete(s, e);
  tv->Insert(s, value, strlen(value));
  tv->Select(s + static_cast<int32>(strlen(value)), s + static_cast<int32>(strlen(value)));
  return 0;
}

static int haikuTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  /* Multi-line: "lin,col" 1-based. Single-line: integer pos. */
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    if (iupStrToIntInt(value, &lin, &col, ',') < 1) return 0;
    tv->ScrollToOffset(haikuTextLinColToByte(tv, lin, col));
  }
  else
  {
    int pos = 0;
    if (!iupStrToInt(value, &pos)) return 0;
    pos--;
    if (pos < 0) pos = 0;
    int32 byte = haikuTextCharToByte(tv, pos);
    tv->Select(byte, byte);
    tv->ScrollToOffset(byte);
  }
  return 0;
}

extern "C" IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv || !ih->data->is_multiline) return;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  float height = 0;
  BPoint point = tv->PointAt(haikuTextCharToByte(tv, pos < 0 ? 0 : pos), &height);
  BScrollBar* sb = tv->ScrollBar(B_VERTICAL);
  if (sb)
    sb->SetValue(point.y);
  else
    tv->ScrollTo(tv->Bounds().left, point.y);
}

static int haikuTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;
  int pos = 0;
  if (!iupStrToInt(value, &pos)) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 byte = haikuTextCharToByte(tv, pos < 0 ? 0 : pos);
  if (!ih->data->is_multiline)
    tv->Select(byte, byte);
  tv->ScrollToOffset(byte);
  return 0;
}

static int haikuTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv || !value) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  if      (iupStrEqualNoCase(value, "COPY"))  tv->Copy(be_clipboard);
  else if (iupStrEqualNoCase(value, "CUT"))   tv->Cut(be_clipboard);
  else if (iupStrEqualNoCase(value, "PASTE")) tv->Paste(be_clipboard);
  else if (iupStrEqualNoCase(value, "CLEAR")) tv->Clear();
  else if (iupStrEqualNoCase(value, "UNDO") || iupStrEqualNoCase(value, "REDO"))
    haikuTextUndo(ih, tv, iupStrEqualNoCase(value, "REDO") ? true : false);
  return 0;
}

static int haikuTextSetWordWrapAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 1;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  tv->SetWordWrap(iupStrBoolean(value));
  return 1;
}

static int haikuTextSetPasswordAttrib(Ihandle* ih, const char* value)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 1;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  tv->HideTyping(iupStrBoolean(value) ? true : false);
  return 1;
}

static int haikuTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (ih->data->is_multiline)
    return 0;
  auto* tc = reinterpret_cast<IupHaikuTextControl*>(ih->handle);
  if (tc)
  {
    LooperLockGuard guard(haikuTextGetLooper(ih));
    tc->Invalidate();
  }
  return 1;
}

static int haikuTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 1;
  int n;
  if (!iupStrToInt(value, &n)) return 0;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  BFont font;
  tv->GetFont(&font);
  tv->SetTabWidth(font.StringWidth(" ") * static_cast<float>(n));
  return 1;
}

static int haikuTextSetOverwriteAttrib(Ihandle* ih, const char* value)
{
  IupHaikuTextView* tv = haikuTextGetMultilineView(ih);
  if (!tv) return 0;
  tv->SetOverwrite(iupStrBoolean(value) ? true : false);
  return 1;
}

static int haikuTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
  alignment a = B_ALIGN_LEFT;
  if      (iupStrEqualNoCase(value, "ARIGHT"))  a = B_ALIGN_RIGHT;
  else if (iupStrEqualNoCase(value, "ACENTER")) a = B_ALIGN_CENTER;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  if (ih->data->is_multiline)
  {
    BTextView* tv = haikuTextGetEditor(ih);
    if (tv) tv->SetAlignment(a);
  }
  else
  {
    BTextControl* tc = haikuTextGetTextControl(ih);
    if (tc) tc->SetAlignment(B_ALIGN_LEFT, a);
  }
  return 1;
}

/* BTextView has no per-range hooks for ALIGNMENT / INDENT / RISE. */
static void haikuTextApplyFormatTagFont(BFont& bfont, Ihandle* tag, uint32* mode)
{
  *mode = 0;

  /* FONT (full IUP font string takes precedence). */
  char* font_value = iupAttribGet(tag, "FONT");
  if (font_value)
  {
    char typeface[1024] = {0};
    int size = 0, bold = 0, italic = 0, underline = 0, strikeout = 0;
    if (iupGetFontInfo(font_value, typeface, sizeof(typeface), &size, &bold, &italic, &underline, &strikeout))
    {
      if (typeface[0])
      {
        font_family family;
        if (iuphaikuFindFontFamily(typeface, family))
        {
          font_style style;
          iupStrCopyN(style, sizeof(style), "Regular");
          bfont.SetFamilyAndStyle(family, style);
          *mode |= B_FONT_FAMILY_AND_STYLE;
        }
      }
      if (size != 0) { bfont.SetSize(iuphaikuFontSizeToNative(size)); *mode |= B_FONT_SIZE; }
      uint16 face = 0;
      if (bold) face |= B_BOLD_FACE;
      if (italic) face |= B_ITALIC_FACE;
      if (underline) face |= B_UNDERSCORE_FACE;
      if (strikeout) face |= B_STRIKEOUT_FACE;
      if (face) { bfont.SetFace(face); *mode |= B_FONT_FACE; }
    }
  }

  /* FONTFACE: family name only, preserve current size/face. */
  char* fontface = iupAttribGet(tag, "FONTFACE");
  if (fontface)
  {
    font_family family;
    if (iuphaikuFindFontFamily(fontface, family))
    {
      font_style style;
      bfont.GetFamilyAndStyle(nullptr, &style);
      bfont.SetFamilyAndStyle(family, style);
      *mode |= B_FONT_FAMILY_AND_STYLE;
    }
  }

  char* fontsize = iupAttribGet(tag, "FONTSIZE");
  if (fontsize)
  {
    int sz = 0;
    if (iupStrToInt(fontsize, &sz) && sz != 0)
    {
      bfont.SetSize(iuphaikuFontSizeToNative(sz));
      *mode |= B_FONT_SIZE;
    }
  }

  char* fontscale = iupAttribGet(tag, "FONTSCALE");
  if (fontscale)
  {
    double scale = 1.0;
    if      (iupStrEqualNoCase(fontscale, "XX-LARGE")) scale = 2.0;
    else if (iupStrEqualNoCase(fontscale, "X-LARGE"))  scale = 1.5;
    else if (iupStrEqualNoCase(fontscale, "LARGE"))    scale = 1.25;
    else if (iupStrEqualNoCase(fontscale, "MEDIUM"))   scale = 1.0;
    else if (iupStrEqualNoCase(fontscale, "SMALL"))    scale = 0.83;
    else if (iupStrEqualNoCase(fontscale, "X-SMALL"))  scale = 0.69;
    else if (iupStrEqualNoCase(fontscale, "XX-SMALL")) scale = 0.58;
    else iupStrToDouble(fontscale, &scale);
    bfont.SetSize(static_cast<float>(bfont.Size() * scale));
    *mode |= B_FONT_SIZE;
  }

  uint16 face = bfont.Face();
  bool is_bold = (face & B_BOLD_FACE) != 0;
  bool is_italic = (face & B_ITALIC_FACE) != 0;
  bool is_underline = (face & B_UNDERSCORE_FACE) != 0;
  bool is_strikeout = (face & B_STRIKEOUT_FACE) != 0;
  bool face_changed = false;

  char* weight = iupAttribGet(tag, "WEIGHT");
  if (weight)
  {
    is_bold = iupStrEqualNoCase(weight, "BOLD") || iupStrEqualNoCase(weight, "EXTRABOLD");
    face_changed = true;
  }

  char* italic = iupAttribGet(tag, "ITALIC");
  if (italic)
  {
    is_italic = iupStrBoolean(italic);
    face_changed = true;
  }

  char* underline = iupAttribGet(tag, "UNDERLINE");
  if (underline)
  {
    is_underline = iupStrEqualNoCase(underline, "SINGLE") || iupStrEqualNoCase(underline, "DOUBLE");
    face_changed = true;
  }

  char* strikeout = iupAttribGet(tag, "STRIKEOUT");
  if (strikeout)
  {
    is_strikeout = iupStrBoolean(strikeout);
    face_changed = true;
  }

  if (face_changed)
  {
    iuphaikuFontApplyFace(&bfont, is_bold, is_italic, is_underline, is_strikeout);
    *mode |= B_FONT_FAMILY_AND_STYLE | B_FONT_FACE;
  }
}

static void haikuTextIntToRoman(int value, char* buf, int bufsize, int upper)
{
  static const int vals[] = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
  static const char* syms_lower[] = { "m","cm","d","cd","c","xc","l","xl","x","ix","v","iv","i" };
  static const char* syms_upper[] = { "M","CM","D","CD","C","XC","L","XL","X","IX","V","IV","I" };
  const char** syms = upper ? syms_upper : syms_lower;

  buf[0] = '\0';
  for (int i = 0; i < 13 && value > 0; i++)
  {
    while (value >= vals[i])
    {
      if (static_cast<int>(strlen(buf)) + static_cast<int>(strlen(syms[i])) < bufsize - 1)
        strcat(buf, syms[i]);
      value -= vals[i];
    }
  }
}

static bool haikuTextNumberingPrefix(int counter, const char* numbering, const char* style, BString& prefix)
{
  char number[64] = "";

  if (iupStrEqualNoCase(numbering, "BULLET"))
  {
    prefix = "  \xe2\x80\xa2 ";
    return true;
  }

  if (iupStrEqualNoCase(numbering, "ARABIC"))
    snprintf(number, sizeof(number), "%d", counter);
  else if (iupStrEqualNoCase(numbering, "LCLETTER") || iupStrEqualNoCase(numbering, "UCLETTER"))
  {
    char first = iupStrEqualNoCase(numbering, "LCLETTER") ? 'a' : 'A';
    if (counter >= 1 && counter <= 26)
      snprintf(number, sizeof(number), "%c", first + counter - 1);
    else
      snprintf(number, sizeof(number), "%d", counter);
  }
  else if (iupStrEqualNoCase(numbering, "LCROMAN"))
    haikuTextIntToRoman(counter, number, sizeof(number), 0);
  else if (iupStrEqualNoCase(numbering, "UCROMAN"))
    haikuTextIntToRoman(counter, number, sizeof(number), 1);
  else
    return false;

  if (style && iupStrEqualNoCase(style, "RIGHTPARENTHESIS"))
    prefix.SetToFormat("  %s) ", number);
  else if (style && iupStrEqualNoCase(style, "PARENTHESES"))
    prefix.SetToFormat("  (%s) ", number);
  else if (style && iupStrEqualNoCase(style, "NONUMBER"))
    prefix = "    ";
  else
    prefix.SetToFormat("  %s. ", number);
  return true;
}

static int haikuTextUtf8Count(const char* s, int32 bytes)
{
  int count = 0;
  for (int32 i = 0; i < bytes; i++)
    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) count++;
  return count;
}

static int32 haikuTextInsertPrefix(IupHaikuTextView* tv, int32 pos, const char* text, int32 len, float indent)
{
  BFont font;
  rgb_color color;
  tv->GetFontAndColor(pos, &font, &color);

  tv->SetSuppress(true);
  tv->Insert(pos, text, len);
  tv->SetSuppress(false);
  tv->SetFontAndColor(pos, pos + len, &font, B_FONT_ALL, &color);

  if (indent > 0)
  {
    BFont probe(font);
    probe.SetSize(100.0f);
    float ratio = probe.StringWidth(" ") / 100.0f;
    if (ratio > 0)
    {
      BFont space(font);
      space.SetSize(indent / (len * ratio));
      tv->SetFontAndColor(pos, pos + len, &space, B_FONT_SIZE, nullptr);
    }
  }

  return len;
}

/* NUMBERING and INDENT insert per-paragraph prefixes (bullet/number text, sized spaces), like FLTK. */
static void haikuTextApplyParagraphPrefixes(Ihandle* ih, IupHaikuTextView* tv, Ihandle* tag, int32* start, int32* end, bool batch)
{
  const char* numbering = iupAttribGet(tag, "NUMBERING");
  if (numbering && iupStrEqualNoCase(numbering, "NONE")) numbering = nullptr;
  int indent = 0;
  char* indent_value = iupAttribGet(tag, "INDENT");
  if (indent_value) iupStrToInt(indent_value, &indent);
  if (!numbering && indent <= 0) return;

  const char* text = tv->Text();
  int32 length = tv->TextLength();
  if (*start > length) *start = length;
  if (*end > length) *end = length;

  int32 first = *start;
  while (first > 0 && text[first - 1] != '\n') first--;

  std::vector<int32> paragraphs;
  if (numbering || first == *start) paragraphs.push_back(first);
  for (int32 i = *start; i < *end; i++)
    if (text[i] == '\n' && i + 1 < *end) paragraphs.push_back(i + 1);

  const char* style = iupAttribGet(tag, "NUMBERINGSTYLE");
  int32 inserted = 0;
  int32 before_start = 0;
  int chars = 0;
  for (size_t n = paragraphs.size(); n-- > 0; )
  {
    int32 pos = paragraphs[n];
    BString prefix;
    if (numbering && haikuTextNumberingPrefix(static_cast<int>(n) + 1, numbering, style, prefix))
    {
      int32 len = haikuTextInsertPrefix(tv, pos, prefix.String(), prefix.Length(), 0);
      inserted += len;
      if (pos < *start) before_start += len;
      chars += haikuTextUtf8Count(prefix.String(), len);
    }
    if (indent > 0)
    {
      BFont font;
      tv->GetFontAndColor(pos, &font, nullptr);
      BFont probe(font);
      probe.SetSize(100.0f);
      float em = probe.StringWidth(" ") / 100.0f * font.Size();
      int count = em > 0 ? static_cast<int>(ceilf(static_cast<float>(indent) / em)) : 1;
      if (count < 1) count = 1;
      BString spaces;
      spaces.Append(' ', count);
      inserted += haikuTextInsertPrefix(tv, pos, spaces.String(), count, static_cast<float>(indent));
      if (pos < *start) before_start += count;
      chars += count;
    }
  }

  *start += before_start;
  *end += inserted;
  if (batch)
    iupAttribSetInt(ih, "_IUPHAIKU_FORMAT_OFFSET", iupAttribGetInt(ih, "_IUPHAIKU_FORMAT_OFFSET") + chars);
}

extern "C" IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* tag, int bulk)
{
  if (!ih->data->is_multiline) return;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv || !tag) return;

  LooperLockGuard guard(haikuTextGetLooper(ih));

  bool batch = bulk || iupAttribGet(ih, "_IUPHAIKU_FORMAT_MAPPING") != nullptr;
  int32 start = 0, end = 0;
  char* sel = iupAttribGet(tag, "SELECTION");
  char* sel_pos = iupAttribGet(tag, "SELECTIONPOS");
  if (sel)
  {
    /* SELECTION format on tag: "lin1,col1:lin2,col2" or "start:end" linear. */
    int l1 = 1, c1 = 1, l2 = 1, c2 = 1;
    if (iupStrToLinColRange(sel, &l1, &c1, &l2, &c2))
    {
      int p1 = 0, p2 = 0;
      iupdrvTextConvertLinColToPos(ih, l1, c1, &p1);
      iupdrvTextConvertLinColToPos(ih, l2, c2, &p2);
      start = haikuTextCharToByte(tv, p1); end = haikuTextCharToByte(tv, p2);
    }
    else if (haikuTextParseRange(tv, sel, true, &start, &end)) { /* range parsed */ }
    else return;
  }
  else if (sel_pos)
  {
    if (!haikuTextParseRange(tv, sel_pos, false, &start, &end, batch ? iupAttribGetInt(ih, "_IUPHAIKU_FORMAT_OFFSET") : 0)) return;
  }
  else
  {
    int32 s = 0, e = 0;
    tv->GetSelection(&s, &e);
    start = s; end = e;
  }

  haikuTextApplyParagraphPrefixes(ih, static_cast<IupHaikuTextView*>(tv), tag, &start, &end, batch);

  /* IMAGE replaces the range with a U+FFFC placeholder; BBitmap drawn over it. */
  char* image_name = iupAttribGet(tag, "IMAGE");
  if (image_name)
  {
    auto* bm = static_cast<BBitmap*>(iupImageGetImage(image_name, ih, 0, nullptr));
    if (!bm) return;
    int img_w = static_cast<int>(bm->Bounds().Width() + 1);
    int img_h = static_cast<int>(bm->Bounds().Height() + 1);
    int nw = 0, nh = 0;
    char* a = iupAttribGet(tag, "WIDTH");  if (a) iupStrToInt(a, &nw);
    a = iupAttribGet(tag, "HEIGHT");       if (a) iupStrToInt(a, &nh);
    if (nw > 0) img_w = nw;
    if (nh > 0) img_h = nh;

    auto* itv = static_cast<IupHaikuTextView*>(tv);
    itv->SetSuppress(true);
    if (end > start) tv->Delete(start, end);
    static const char ph[3] = { static_cast<char>(0xEF), static_cast<char>(0xBF), static_cast<char>(0xBC) };
    tv->Insert(start, ph, 3);
    BFont ifont(be_plain_font);
    ifont.SetSize(static_cast<float>(img_h));
    rgb_color ph_color = tv->ViewColor();
    ph_color.alpha = 255;
    tv->SetFontAndColor(start, start + 3, &ifont, B_FONT_ALL, &ph_color);
    itv->AddFgRange(start, start + 3);
    itv->AddImageRange(start, bm, img_w, img_h);
    itv->SetSuppress(false);
    return;
  }

  if (start == end) return;

  BFont bfont;
  rgb_color color;
  tv->GetFontAndColor(start, &bfont, &color);

  uint32 mode = 0;
  haikuTextApplyFormatTagFont(bfont, tag, &mode);

  bool color_changed = false;
  char* fg = iupAttribGet(tag, "FGCOLOR");
  if (fg)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(fg, &r, &g, &b))
    {
      color = (rgb_color){ r, g, b, 255 };
      color_changed = true;
    }
  }

  char* link_url = iupAttribGet(tag, "LINK");
  if (link_url && start != end)
  {
    int idx = iupAttribGetInt(ih, "_IUPHAIKU_LINK_COUNT");
    char key[64];
    snprintf(key, sizeof(key), "_IUPHAIKU_LINK_URL_%d", idx);
    iupAttribSetStr(ih, key, link_url);
    snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", idx);
    iupAttribSetStrf(ih, key, "%d:%d", static_cast<int>(start), static_cast<int>(end));
    iupAttribSetInt(ih, "_IUPHAIKU_LINK_COUNT", idx + 1);

    uint16 face = bfont.Face();
    face |= B_UNDERSCORE_FACE;
    bfont.SetFace(face);
    mode |= B_FONT_FACE;
    color = (rgb_color){ 0, 0, 255, 255 };
    color_changed = true;
  }

  if (mode != 0)
    tv->SetFontAndColor(start, end, &bfont, mode, nullptr);
  if (color_changed)
  {
    tv->SetFontAndColor(start, end, nullptr, 0, &color);
    (static_cast<IupHaikuTextView*>(tv))->AddFgRange(start, end);
  }

  char* bg = iupAttribGet(tag, "BGCOLOR");
  if (bg)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(bg, &r, &g, &b))
    {
      rgb_color bgcol = (rgb_color){ r, g, b, 255 };
      (static_cast<IupHaikuTextView*>(tv))->AddBgRange(start, end, bgcol);
    }
  }
}

extern "C" IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih)
{
  if (!iupAttribGet(ih, "_IUPHAIKU_FORMAT_MAPPING"))
    iupAttribSet(ih, "_IUPHAIKU_FORMAT_OFFSET", nullptr);
  return nullptr;
}
extern "C" IUP_SDK_API void  iupdrvTextAddFormatTagStopBulk (Ihandle* /*ih*/, void* /*state*/) {}

static int haikuTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline) return 0;
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return 0;

  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 s = 0, e = tv->TextLength();
  if (!iupStrEqualNoCase(value, "ALL"))
    tv->GetSelection(&s, &e);

  BFont base_font(be_plain_font);
  rgb_color base_col = haikuTextDefaultColor(ih);
  tv->SetFontAndColor(s, e, &base_font, B_FONT_ALL, &base_col);
  (static_cast<IupHaikuTextView*>(tv))->ClearBgRanges(s, e);
  (static_cast<IupHaikuTextView*>(tv))->ClearFgRanges(s, e);
  (static_cast<IupHaikuTextView*>(tv))->ClearImageRanges(s, e);
  return 0;
}

class IupHaikuTextMouseFilter : public BMessageFilter
{
public:
  explicit IupHaikuTextMouseFilter(Ihandle* ih)
    : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE), fIhandle(ih) {}

  filter_result Filter(BMessage* msg, BHandler** target) override
  {
    if (msg->what != B_MOUSE_DOWN && msg->what != B_MOUSE_UP && msg->what != B_MOUSE_MOVED)
      return B_DISPATCH_MESSAGE;

    auto* view = dynamic_cast<BView*>(*target);
    if (!view || !fIhandle || !fIhandle->handle)
      return B_DISPATCH_MESSAGE;

    BPoint where;
    if (msg->FindPoint("be:view_where", &where) != B_OK)
    {
      BPoint screen;
      if (msg->FindPoint("screen_where", &screen) != B_OK)
        return B_DISPATCH_MESSAGE;
      where = view->ConvertFromScreen(screen);
    }

    if (msg->what == B_MOUSE_MOVED)
    {
      int32 transit = B_INSIDE_VIEW;
      msg->FindInt32("be:transit", &transit);
      iuphaikuMouseMoveEvent(fIhandle, msg, where, static_cast<uint32>(transit));
    }
    else
      iuphaikuMouseButtonEvent(fIhandle, msg, where, msg->what == B_MOUSE_DOWN ? 1 : 0);

    return B_DISPATCH_MESSAGE;
  }

private:
  Ihandle* fIhandle;
};

static int haikuTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv)
    return -1;
  LooperLockGuard guard(haikuTextGetLooper(ih));
  return haikuTextByteToChar(tv, tv->OffsetAt(BPoint(static_cast<float>(x), static_cast<float>(y))));
}

static int haikuTextMapMethod(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* tv = new IupHaikuTextView(ih);
    bool has_h = (ih->data->sb & IUP_SB_HORIZ) != 0;
    bool has_v = (ih->data->sb & IUP_SB_VERT) != 0;
    auto* sv = new BScrollView("iup_text_scroll", tv, B_FOLLOW_NONE,
                                      B_WILL_DRAW | B_FRAME_EVENTS, has_h, has_v);
    ih->handle = reinterpret_cast<InativeHandle*>(sv);
    iupAttribSet(ih, "_IUPHAIKU_TEXT_INNER", reinterpret_cast<char*>(tv));

    iuphaikuAddToParent(ih);

    /* once attached every BView call needs the window lock, a map after Show runs on a live looper */
    LooperLockGuard guard(tv->Looper());

    if (!iupAttribGetBoolean(ih, "WORDWRAP"))    tv->SetWordWrap(false);
    if (iupAttribGetBoolean(ih, "OVERWRITE"))    tv->SetOverwrite(true);
    if (ih->data->has_formatting)                tv->SetStylable(true);
    char* value = iupAttribGet(ih, "VALUE");
    if (value) { tv->SetSuppress(true); tv->SetText(value); tv->SetSuppress(false); }
    if (iupAttribGetBoolean(ih, "READONLY"))     tv->MakeEditable(false);
    char* align = iupAttribGet(ih, "ALIGNMENT");
    if (align) haikuTextSetAlignmentAttrib(ih, align);
  }
  else
  {
    auto* tc = new IupHaikuTextControl(ih);
    bool spin = iupAttribGetBoolean(ih, "SPIN");
    if (spin)
    {
      auto* sw = new IupHaikuSpinWrap(ih, tc);
      sw->SetMin(iupAttribGetInt(ih, "SPINMIN"));
      sw->SetMax(iupAttribGet(ih, "SPINMAX") ? iupAttribGetInt(ih, "SPINMAX") : 100);
      sw->SetStep(iupAttribGet(ih, "SPININC") ? iupAttribGetInt(ih, "SPININC") : 1);
      sw->SetWrap(iupAttribGetBoolean(ih, "SPINWRAP"));
      ih->handle = reinterpret_cast<InativeHandle*>(sw);
    }
    else
    {
      ih->handle = reinterpret_cast<InativeHandle*>(tc);
    }
    iupAttribSet(ih, "_IUPHAIKU_TEXT_INNER", reinterpret_cast<char*>(tc->TextView()));

    iuphaikuAddToParent(ih);

    LooperLockGuard guard(tc->Looper());

    char* value = iupAttribGet(ih, "VALUE");
    if (value)
    {
      tc->MuteBegin();
      tc->SetText(value);
      tc->MuteEnd();
    }
    if (ih->data->nc > 0) tc->TextView()->SetMaxBytes(ih->data->nc);
    if (iupAttribGetBoolean(ih, "READONLY")) tc->TextView()->MakeEditable(false);
    char* align = iupAttribGet(ih, "ALIGNMENT");
    if (align) haikuTextSetAlignmentAttrib(ih, align);
  }

  iuphaikuUpdateWidgetFont(ih, reinterpret_cast<BView*>(ih->handle));

  if (ih->data->is_multiline && ih->data->formattags)
  {
    iupAttribSet(ih, "_IUPHAIKU_FORMAT_OFFSET", nullptr);
    iupAttribSet(ih, "_IUPHAIKU_FORMAT_MAPPING", "1");
    iupTextUpdateFormatTags(ih);
    iupAttribSet(ih, "_IUPHAIKU_FORMAT_MAPPING", nullptr);
  }

  if (!iupAttribGetBoolean(ih, "CANFOCUS"))
  {
    BView* focus_view = ih->data->is_multiline
      ? reinterpret_cast<BView*>(iupAttribGet(ih, "_IUPHAIKU_TEXT_INNER"))
      : reinterpret_cast<BView*>(ih->handle);
    iuphaikuSetCanFocus(focus_view, 0);
  }

  if (BTextView* editor = haikuTextGetEditor(ih))
  {
    editor->AddFilter(new IupHaikuTextMouseFilter(ih));
    haikuTextRecordCaret(ih, editor);
  }
  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(haikuTextConvertXYToPos));

  return IUP_NOERROR;
}

static void haikuTextUnMapMethod(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* tv = reinterpret_cast<IupHaikuTextView*>(iupAttribGet(ih, "_IUPHAIKU_TEXT_INNER"));
    if (tv) tv->SetIhandle(nullptr);
  }
  else
  {
    if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
    {
      sw->SetIhandle(nullptr);
    }
    else
    {
      auto* tc = reinterpret_cast<IupHaikuTextControl*>(ih->handle);
      if (tc) tc->SetIhandle(nullptr);
    }
  }
  iupAttribSet(ih, "_IUPHAIKU_TEXT_INNER", nullptr);
  iupdrvBaseUnMapMethod(ih);
}

/* BTextControl chrome is unconditional, so AddBorders and AddExtraPadding agree. */
static void haikuTextProbeChrome(int* w, int* h)
{
  static int probe_w = -1, probe_h = -1;
  if (probe_w < 0)
  {
    BTextControl probe(BRect(0, 0, 0, 0), "iup_probe", nullptr, nullptr, nullptr);
    float pw = 0, ph = 0;
    probe.GetPreferredSize(&pw, &ph);
    font_height fh;
    probe.GetFontHeight(&fh);
    int charh = static_cast<int>(ceilf(fh.ascent + fh.descent + fh.leading));
    if (charh < 1) charh = 1;
    probe_h = static_cast<int>(ceilf(ph)) - charh;
    if (probe_h < 10) probe_h = 10;
    probe_w = 8;
  }
  if (w) *w += probe_w;
  if (h) *h += probe_h;
}

extern "C" IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  if (ih && ih->data && ih->data->is_multiline)
  {
    /* BScrollView fancy border, and BTextView spaces the lines 1 pixel more than the font height */
    if (w) *w += 6;
    if (h) *h += 2 * 2 + iupAttribGetInt(ih, "VISIBLELINES");
    return;
  }
  haikuTextProbeChrome(w, h);
}

extern "C" IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  /* IUP core calls this on BORDER=NO; BTextControl still has chrome on Haiku. */
  if (ih && ih->data && ih->data->is_multiline) return;
  haikuTextProbeChrome(w, h);
}
extern "C" IUP_SDK_API void iupdrvTextAddSpin(Ihandle* /*ih*/, int* w, int /*h*/)
{
  if (w) *w += 24;
}

static char* haikuTextGetLineValueAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  if (!ih->data->is_multiline)
  {
    BTextControl* tc = haikuTextGetTextControl(ih);
    return tc ? iupStrReturnStr(tc->Text()) : nullptr;
  }
  int32 s = 0, e = 0;
  tv->GetSelection(&s, &e);
  int32 ln = tv->LineAt(s);
  int32 line_start = tv->OffsetAt(ln);
  int32 line_end   = tv->OffsetAt(ln + 1);
  int32 len = line_end - line_start;
  if (len > 0)
  {
    char last = tv->ByteAt(line_end - 1);
    if (last == '\n' || last == '\r') len--;
  }
  char* buf = iupStrGetMemory(len + 1);
  tv->GetText(line_start, len, buf);
  buf[len] = '\0';
  return buf;
}

static char* haikuTextGetCountAttrib(Ihandle* ih)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  const char* text = tv->Text();
  int count = 0;
  if (text)
    for (const char* p = text; *p; ++p)
      if ((static_cast<unsigned char>(*p) & 0xC0) != 0x80)
        count++;
  return iupStrReturnInt(count);
}

static char* haikuTextGetLineCountAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline) return iupStrReturnInt(1);
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) return nullptr;
  return iupStrReturnInt(tv->CountLines());
}

static int haikuTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');
  if (ih->handle && ih->data->is_multiline)
  {
    BTextView* tv = haikuTextGetEditor(ih);
    if (tv)
    {
      LooperLockGuard guard(haikuTextGetLooper(ih));
      auto pad_x = static_cast<float>(ih->data->horiz_padding + 2);
      auto pad_y = static_cast<float>(ih->data->vert_padding + 2);
      tv->SetInsets(pad_x, pad_y, pad_x, pad_y);
    }
  }
  return 0;
}

static int haikuTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
  if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
  {
    int n = 0;
    if (iupStrToInt(value, &n)) sw->SetMin(n);
  }
  return 1;
}

static int haikuTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
  if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
  {
    int n = 0;
    if (iupStrToInt(value, &n)) sw->SetMax(n);
  }
  return 1;
}

static int haikuTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
  if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
  {
    int n = 0;
    if (iupStrToInt(value, &n)) sw->SetStep(n);
  }
  return 1;
}

static int haikuTextSetSpinWrapAttrib(Ihandle* ih, const char* value)
{
  if (IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih))
    sw->SetWrap(iupStrBoolean(value) != 0);
  return 1;
}

static int haikuTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih);
  if (!sw || !value) return 1;
  int n = 0;
  if (!iupStrToInt(value, &n)) return 1;
  n = sw->Clamp(n);
  sw->SetSpinValue(n);
  if (!sw->IsSpinAuto()) return 1;  /* SPINAUTO=NO: caller manages text via SPIN_CB */
  IupHaikuTextControl* tc = sw->TextControl();
  if (!tc) return 1;
  LooperLockGuard guard(tc->Looper());
  tc->MuteBegin();
  tc->SetText(iupStrReturnInt(n));
  tc->MuteEnd();
  return 1;
}

static char* haikuTextGetSpinValueAttrib(Ihandle* ih)
{
  IupHaikuSpinWrap* sw = haikuTextGetSpinWrap(ih);
  if (sw && !sw->IsSpinAuto()) return iupStrReturnInt(sw->Value());
  BTextControl* tc = haikuTextGetTextControl(ih);
  return tc ? iupStrReturnStr(tc->Text()) : nullptr;
}

extern "C" IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) { if (pos) *pos = 0; return; }
  LooperLockGuard guard(haikuTextGetLooper(ih));

  int line_start = haikuTextByteToChar(tv, tv->OffsetAt(lin - 1));
  int line_len = haikuTextByteToChar(tv, tv->OffsetAt(lin)) - line_start;
  if (col - 1 > line_len) col = line_len + 1;
  if (pos) *pos = line_start + col - 1;
}

extern "C" IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv) { if (lin) *lin = 1; if (col) *col = 1; return; }
  LooperLockGuard guard(haikuTextGetLooper(ih));
  int32 ln = tv->LineAt(haikuTextCharToByte(tv, pos));
  int32 ls = tv->OffsetAt(ln);
  if (lin) *lin = ln + 1;
  if (col) *col = pos - haikuTextByteToChar(tv, ls) + 1;
}

static int haikuTextSameFont(const BFont& a, const BFont& b, const rgb_color& color_a, const rgb_color& color_b)
{
  font_family family_a, family_b;
  font_style style_a, style_b;

  if (a.Face() != b.Face() || a.Size() != b.Size())
    return 0;

  if (color_a.red != color_b.red || color_a.green != color_b.green || color_a.blue != color_b.blue)
    return 0;

  a.GetFamilyAndStyle(&family_a, &style_a);
  b.GetFamilyAndStyle(&family_b, &style_b);

  return strcmp(family_a, family_b) == 0 && strcmp(style_a, style_b) == 0;
}

static void haikuTextAddFormatRun(Ihandle* ih, Ihandle* bulk_tag, const BFont& bfont, int start, int end, int32 byte_start)
{
  Ihandle* formattag = IupUser();
  uint16 face = bfont.Face();
  font_family family;
  font_style style;
  int count, i;

  IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", start, end);
  IupAppend(bulk_tag, formattag);

  bfont.GetFamilyAndStyle(&family, &style);

  IupSetAttribute(formattag, "WEIGHT", (face & B_BOLD_FACE) ? "BOLD" : "NORMAL");
  IupSetAttribute(formattag, "ITALIC", (face & B_ITALIC_FACE) ? "YES" : "NO");
  IupSetAttribute(formattag, "STRIKEOUT", (face & B_STRIKEOUT_FACE) ? "YES" : "NO");
  IupSetStrAttribute(formattag, "FONTFACE", family);
  IupSetInt(formattag, "FONTSIZE", iuphaikuFontSizeFromNative(bfont.Size()));

  count = iupAttribGetInt(ih, "_IUPHAIKU_LINK_COUNT");
  for (i = 0; i < count; ++i)
  {
    char key[64];
    int link_start = 0, link_end = 0;

    snprintf(key, sizeof(key), "_IUPHAIKU_LINK_RANGE_%d", i);
    if (iupStrToIntInt(iupAttribGet(ih, key), &link_start, &link_end, ':') == 2 &&
        byte_start >= link_start && byte_start < link_end)
    {
      snprintf(key, sizeof(key), "_IUPHAIKU_LINK_URL_%d", i);
      char* url = iupAttribGet(ih, key);
      if (url)
        IupSetStrAttribute(formattag, "LINK", url);
      break;
    }
  }
}

extern "C" IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
  if (!ih->data->is_multiline)
    return 0;

  BTextView* tv = haikuTextGetEditor(ih);
  if (!tv)
    return 0;

  LooperLockGuard guard(haikuTextGetLooper(ih));

  const char* text = tv->Text();
  int32 length = tv->TextLength();
  if (!text || length <= 0)
    return 1;

  BFont run_font;
  rgb_color run_color;
  rgb_color color;
  int32 byte = 0;
  int32 run_byte = 0;

  tv->GetFontAndColor(0, &run_font, &run_color);

  while (byte < length)
  {
    auto c = static_cast<unsigned char>(text[byte]);
    int32 next = byte + ((c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4);
    BFont bfont;

    if (next > length)
      next = length;

    tv->GetFontAndColor(byte, &bfont, &color);

    if (byte > 0 && !haikuTextSameFont(bfont, run_font, color, run_color))
    {
      haikuTextAddFormatRun(ih, bulk_tag, run_font, iupStrUtf8ByteToChar(text, run_byte), iupStrUtf8ByteToChar(text, byte), run_byte);
      run_byte = byte;
      run_font = bfont;
      run_color = color;
    }

    byte = next;
  }

  haikuTextAddFormatRun(ih, bulk_tag, run_font, iupStrUtf8ByteToChar(text, run_byte), iupStrUtf8ByteToChar(text, length), run_byte);

  return 1;
}

static int haikuTextSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
  if (!ih->handle) return set(ih, value);
  LooperLockGuard guard(haikuTextGetLooper(ih));
  auto* tc = dynamic_cast<IupHaikuTextControl*>(haikuTextGetTextControl(ih));
  int saved = ih->data->disable_callbacks;
  ih->data->disable_callbacks = 1;
  if (tc) tc->MuteBegin();
  int ret = set(ih, value);
  if (tc) tc->MuteEnd();
  ih->data->disable_callbacks = saved;
  if (BTextView* tv = haikuTextGetEditor(ih))
    haikuTextRecordCaret(ih, tv);
  return ret;
}

static int haikuTextSetValueAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetValueAttrib);
}

static int haikuTextSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetSelectionAttrib);
}

static int haikuTextSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetSelectionPosAttrib);
}

static int haikuTextSetSelectedTextAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetSelectedTextAttrib);
}

static int haikuTextSetCaretAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetCaretAttrib);
}

static int haikuTextSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetCaretPosAttrib);
}

static int haikuTextSetAppendAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetAppendAttrib);
}

static int haikuTextSetInsertAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetInsertAttrib);
}

static int haikuTextSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetScrollToAttrib);
}

static int haikuTextSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetScrollToPosAttrib);
}

static int haikuTextSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
  return haikuTextSetSilent(ih, value, haikuTextSetClipboardAttrib);
}

extern "C" IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  ic->Map = haikuTextMapMethod;
  ic->UnMap = haikuTextUnMapMethod;

  iupClassRegisterAttribute(ic, "FONT", nullptr, haikuTextSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, haikuTextSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, haikuTextSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "ACTIVE", iupBaseGetActiveAttrib, haikuTextSetActiveAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "VALUE", haikuTextGetValueAttrib, haikuTextSetValueAttribSilent, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", haikuTextGetLineValueAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", haikuTextGetCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", haikuTextGetLineCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", haikuTextGetReadOnlyAttrib, haikuTextSetReadOnlyAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", haikuTextGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NC", iupTextGetNCAttrib, haikuTextSetNCAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, haikuTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "SELECTION", haikuTextGetSelectionAttrib, haikuTextSetSelectionAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", haikuTextGetSelectionPosAttrib, haikuTextSetSelectionPosAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", haikuTextGetSelectedTextAttrib, haikuTextSetSelectedTextAttribSilent, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CARET", haikuTextGetCaretAttrib, haikuTextSetCaretAttribSilent, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", haikuTextGetCaretPosAttrib, haikuTextSetCaretPosAttribSilent, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "APPEND", nullptr, haikuTextSetAppendAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", nullptr, haikuTextSetInsertAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPBOARD", nullptr, haikuTextSetClipboardAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SCROLLTO", nullptr, haikuTextSetScrollToAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", nullptr, haikuTextSetScrollToPosAttribSilent, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "WORDWRAP", nullptr, haikuTextSetWordWrapAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "TABSIZE", nullptr, haikuTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "ALIGNMENT", nullptr, haikuTextSetAlignmentAttrib, "ALEFT", nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OVERWRITE", nullptr, haikuTextSetOverwriteAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "PASSWORD", nullptr, haikuTextSetPasswordAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CUEBANNER", nullptr, haikuTextSetCueBannerAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", nullptr, haikuTextSetRemoveFormattingAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG", nullptr, iupTextSetAddFormatTagAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", nullptr, iupTextSetAddFormatTagHandleAttrib, nullptr, nullptr, IUPAF_IHANDLE|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SPIN", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMIN", nullptr, haikuTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", nullptr, haikuTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", nullptr, haikuTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINWRAP", nullptr, haikuTextSetSpinWrapAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINVALUE", haikuTextGetSpinValueAttrib, haikuTextSetSpinValueAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
}
