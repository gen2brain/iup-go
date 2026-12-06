/** \file
 * \brief Text Control - FLTK Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Spinner.H>
#include <FL/fl_draw.H>

#include <cstdlib>
#include <cstdio>
#include <cstring>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_mask.h"
#include "iup_drvfont.h"
#include "iup_array.h"
#include "iup_text.h"
#include "iup_key.h"
}

#include "iupfltk_drv.h"


static int fltkFilterCheckText(Ihandle* ih, const char* text, char** out_buf)
{
  *out_buf = nullptr;
  const char* filter = iupAttribGet(ih, "FILTER");
  if (!filter || !text || !text[0] || static_cast<unsigned char>(text[0]) < 32 || text[0] == 127)
    return 0;

  size_t n = strlen(text);
  if (iupStrEqualNoCase(filter, "NUMBER"))
  {
    for (size_t i = 0; i < n; i++)
      if (text[i] < '0' || text[i] > '9')
        return -1;
    return 0;
  }
  if (iupStrEqualNoCase(filter, "UPPERCASE") || iupStrEqualNoCase(filter, "LOWERCASE"))
  {
    bool to_upper = iupStrEqualNoCase(filter, "UPPERCASE");
    char* buf = static_cast<char*>(malloc(n + 1));
    if (!buf) return 0;
    for (size_t i = 0; i < n; i++)
      buf[i] = static_cast<char>(to_upper ? iup_toupper(text[i]) : iup_tolower(text[i]));
    buf[n] = 0;
    if (memcmp(buf, text, n) == 0)
    {
      free(buf);
      return 0;
    }
    *out_buf = buf;
    return 1;
  }
  return 0;
}

static int fltkApplyFilter(Ihandle* ih, Fl_Input_* input, const char* text, int overwrite)
{
  char* xform = nullptr;
  int r = fltkFilterCheckText(ih, text, &xform);
  if (r < 0) return 1;
  if (r == 0) return 0;
  int sel_start = input->insert_position();
  int sel_end = input->mark();
  if (sel_start > sel_end) { int t = sel_start; sel_start = sel_end; sel_end = t; }
  input->replace(sel_start, sel_end + overwrite, xform);
  free(xform);
  return 1;
}

static int fltkApplyFilterEditor(Ihandle* ih, Fl_Text_Editor* editor, const char* text, int overwrite)
{
  char* xform = nullptr;
  int r = fltkFilterCheckText(ih, text, &xform);
  if (r < 0) return 1;
  if (r == 0) return 0;
  if (overwrite)
    editor->buffer()->remove(editor->insert_position(), editor->insert_position() + 1);
  editor->insert(xform);
  free(xform);
  return 1;
}

IUP_DRV_API int iupfltkEditCheckMask(Ihandle* ih, Fl_Input_* input, int event, const char* cb_name, void* mask, int nc, int overwrite)
{
  if (event != FL_KEYBOARD)
    return 0;

  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, cb_name));
  if (!cb && !mask && nc == 0)
    return 0;

  int key = Fl::event_key();
  if ((key == FL_BackSpace || key == FL_Delete) && !(Fl::event_state() & (FL_CTRL | FL_ALT | FL_META)))
  {
    int start = input->insert_position();
    int end = input->mark();
    if (start > end) { int t = start; start = end; end = t; }
    if (start == end && ((key == FL_BackSpace && start == 0) || (key == FL_Delete && start >= input->size())))
      return 0;
    return iupEditCallActionCb(ih, cb, nullptr, start, end, mask, nc, key == FL_Delete ? 1 : -1, 1) == 0;
  }

  const char* text = Fl::event_text();
  if (!text || !text[0] || text[0] < 32)
    return 0;

  int pos = input->insert_position();
  int ret = iupEditCallActionCb(ih, cb, text, pos, pos + overwrite, mask, nc, 0, 1);

  if (ret == 0)
    return 1;

  if (ret != -1)
  {
    char replacement[2] = { static_cast<char>(ret), '\0' };
    input->replace(pos, pos + overwrite, replacement);
    return 1;
  }

  return 0;
}


static int fltkTextHistoryKey()
{
  int key = Fl::event_key();
  int mods = Fl::event_state() & (FL_SHIFT|FL_CTRL|FL_ALT|FL_META);

  if (key == 'z' && mods == FL_COMMAND)
    return 1;
  if (key == 'z' && mods == (FL_COMMAND|FL_SHIFT))
    return 2;
  if (key == 'y' && mods == FL_COMMAND)
    return 2;
  return 0;
}

static void fltkTextArbitrateHistory(Ihandle* ih, Fl_Input_* input, Fl_Text_Buffer* buf, int redo, char* before)
{
  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  char* value = iupStrDup(IupGetAttribute(ih, "VALUE"));

  if (value && !iupStrEqual(before, value) && (cb || ih->data->mask || ih->data->nc) &&
      !iupEditCheckNewValue(ih, cb, value, ih->data->mask, ih->data->nc, 1))
  {
    ih->data->disable_callbacks = 1;
    if (buf)
    {
      if (redo) buf->undo(); else buf->redo();
    }
    else if (input)
    {
      if (redo) input->undo(); else input->redo();
    }
    ih->data->disable_callbacks = 0;
  }

  free(value);
  free(before);
}

/* IUP text positions count characters, Fl_Input and Fl_Text_Buffer count bytes */
static int fltkBufSkipChars(Fl_Text_Buffer* buf, int from, int count)
{
  int len = buf->length();
  while (count-- > 0 && from < len)
  {
    from++;
    while (from < len && (*buf->address(from) & 0xC0) == 0x80)
      from++;
  }
  return from;
}

static int fltkBufCharsBetween(Fl_Text_Buffer* buf, int from, int to)
{
  int count = 0;
  for (; from < to; from++)
  {
    if ((*buf->address(from) & 0xC0) != 0x80)
      count++;
  }
  return count;
}

static void fltkTextCallCaretCb(Ihandle* ih)
{
  auto cb = reinterpret_cast<IFniii>(IupGetCallback(ih, "CARET_CB"));
  if (!cb) return;

  int lin = 1, col = 1, pos = 0;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<Fl_Text_Editor*>(ih->handle);
    Fl_Text_Buffer* buf = editor ? editor->buffer() : nullptr;
    if (!editor || !buf) return;

    int byte = editor->insert_position();
    lin = buf->count_lines(0, byte) + 1;
    col = fltkBufCharsBetween(buf, buf->line_start(byte), byte) + 1;
    pos = fltkBufCharsBetween(buf, 0, byte);
  }
  else
  {
    auto* input = reinterpret_cast<Fl_Input*>(ih->handle);
    if (!input) return;

    pos = iupStrUtf8ByteToChar(input->value(), input->insert_position());
    col = pos + 1;
  }

  if (cb(ih, lin, col, pos) == IUP_CLOSE)
    IupExitLoop();
}

static int fltkTextCaretByte(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<Fl_Text_Editor*>(ih->handle);
    return editor ? editor->insert_position() : 0;
  }
  auto* input = reinterpret_cast<Fl_Input*>(ih->handle);
  return input ? input->insert_position() : 0;
}

static void fltkTextReportCaret(Ihandle* ih, int caret_before)
{
  if (iupObjectCheck(ih) && fltkTextCaretByte(ih) != caret_before)
    fltkTextCallCaretCb(ih);
}

static void fltkOverwriteToggleOnInsertKey(Ihandle* ih)
{
  if (Fl::event() == FL_KEYBOARD && Fl::event_key() == FL_Insert && Fl::event_state() == 0)
  {
    bool cur = iupAttribGetBoolean(ih, "OVERWRITE");
    iupAttribSet(ih, "OVERWRITE", cur ? "NO" : "YES");
  }
}

static int fltkInputOverwriteKey(Ihandle* ih, Fl_Input_* input)
{
  if (!iupAttribGetBoolean(ih, "OVERWRITE"))
    return 0;
  if (Fl::event() != FL_KEYBOARD)
    return 0;
  const char* text = Fl::event_text();
  if (!text || !text[0] || static_cast<unsigned char>(text[0]) < 32 || text[0] == 127 || text[0] == '\n')
    return 0;
  if (strlen(text) != 1)
    return 0;
  int pos = input->insert_position();
  int mark = input->mark();
  if (pos != mark)
    return 0;
  if (pos >= input->size())
    return 0;
  const char* current = input->value();
  if (current && current[pos] == '\n')
    return 0;
  return 1;
}

static int fltkEditorOverwriteKey(Ihandle* ih, Fl_Text_Editor* editor)
{
  if (!iupAttribGetBoolean(ih, "OVERWRITE"))
    return 0;
  if (Fl::event() != FL_KEYBOARD)
    return 0;
  const char* text = Fl::event_text();
  if (!text || !text[0] || static_cast<unsigned char>(text[0]) < 32 || text[0] == 127 || text[0] == '\n')
    return 0;
  if (strlen(text) != 1)
    return 0;
  Fl_Text_Buffer* buf = editor->buffer();
  if (!buf) return 0;
  int pos = editor->insert_position();
  if (buf->primary_selection()->selected())
    return 0;
  if (pos >= buf->length())
    return 0;
  if (buf->byte_at(pos) == '\n')
    return 0;
  return 1;
}

static int fltkTextSetOverwriteAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 1;
}

static char* fltkTextGetOverwriteAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(iupAttribGetBoolean(ih, "OVERWRITE"));
}

IUP_DRV_API void iupfltkInputDrawCue(Fl_Input* input, Ihandle* ih)
{
  if (input->size() != 0 || Fl::focus() == input) return;
  const char* cue = iupAttribGet(ih, "CUEBANNER");
  if (!cue || !cue[0]) return;

  int dx = Fl::box_dx(input->box());
  int dy = Fl::box_dy(input->box());
  int dw = Fl::box_dw(input->box());
  int dh = Fl::box_dh(input->box());

  fl_push_clip(input->x() + dx, input->y() + dy, input->w() - dw, input->h() - dh);
  fl_font(input->textfont(), input->textsize());
  fl_color(fl_inactive(input->textcolor()));
  fl_draw(cue,
          input->x() + dx + 2, input->y() + dy,
          input->w() - dw - 2, input->h() - dh,
          (input->align() & FL_ALIGN_CENTER ? FL_ALIGN_CENTER : FL_ALIGN_LEFT) | FL_ALIGN_INSIDE | FL_ALIGN_CLIP, nullptr, 0);
  fl_pop_clip();
}

static int fltkTextWheelEvent(Fl_Widget* w, Ihandle* ih)
{
  auto wcb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, "WHEEL_CB"));
  if (!wcb || Fl::event_dy() == 0)
    return 0;

  char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  iupfltkButtonKeySetStatus(Fl::event_state(), 0, status, 0);
  if (wcb(ih, static_cast<float>(-Fl::event_dy()), Fl::event_x() - w->x(), Fl::event_y() - w->y(), status) == IUP_CLOSE)
    IupExitLoop();
  return 1;
}

static int fltkTextMouseEvent(Fl_Widget* w, Ihandle* ih, int event)
{
  switch (event)
  {
    case FL_PUSH:
    case FL_RELEASE:
      return iupfltkMouseButtonEvent(w, ih, event);
    case FL_MOVE:
    case FL_DRAG:
      iupfltkMouseMoveEvent(w, ih);
      break;
    default:
      break;
  }
  return 0;
}

class IupFltkInput : public Fl_Input
{
public:
  Ihandle* iup_handle;

  IupFltkInput(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Input(x, y, w, h), iup_handle(ih) {}

  int iupXScroll() const { return xscroll(); }

  void draw() override
  {
    Fl_Input::draw();
    iupfltkInputDrawCue(this, iup_handle);
  }

  int handle(int event) override
  {
    Ihandle* caret_ih = iup_handle;
    int caret_before = fltkTextCaretByte(caret_ih);
    if (fltkTextMouseEvent(this, iup_handle, event))
      return 1;
    if (event == FL_PASTE && iupfltkHandleDropFiles(iup_handle))
      return 1;
    if (event == FL_MOUSEWHEEL && fltkTextWheelEvent(this, iup_handle))
      return 1;

    switch (event)
    {
      case FL_FOCUS:
      case FL_UNFOCUS:
        iupfltkFocusInOutEvent(this, iup_handle, event);
        break;
      case FL_ENTER:
      case FL_LEAVE:
        iupfltkEnterLeaveEvent(this, iup_handle, event);
        break;
      case FL_KEYBOARD:
        if (iupfltkKeyPressEvent(this, iup_handle))
          return 1;
        fltkOverwriteToggleOnInsertKey(iup_handle);
        {
          int overwrite = fltkInputOverwriteKey(iup_handle, this);
          if (fltkApplyFilter(iup_handle, this, Fl::event_text(), overwrite))
            return 1;
          if (iupfltkEditCheckMask(iup_handle, this, event, "ACTION", iup_handle->data->mask, iup_handle->data->nc, overwrite))
            return 1;
          if (overwrite)
            replace(insert_position(), insert_position() + 1, nullptr);
        }
        {
          int history = fltkTextHistoryKey();
          if (history)
          {
            char* before = iupStrDup(IupGetAttribute(iup_handle, "VALUE"));
            int ret = Fl_Input::handle(event);
            fltkTextArbitrateHistory(iup_handle, this, nullptr, history == 2, before);
            fltkTextReportCaret(caret_ih, caret_before);
            return ret;
          }
        }
        break;
    }
    int ret = Fl_Input::handle(event);
    fltkTextReportCaret(caret_ih, caret_before);
    return ret;
  }
};

class IupFltkSecretInput : public Fl_Secret_Input
{
public:
  Ihandle* iup_handle;

  IupFltkSecretInput(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Secret_Input(x, y, w, h), iup_handle(ih) {}

  int iupXScroll() const { return xscroll(); }

  void draw() override
  {
    Fl_Secret_Input::draw();
    iupfltkInputDrawCue(this, iup_handle);
  }

  int handle(int event) override
  {
    if (fltkTextMouseEvent(this, iup_handle, event))
      return 1;
    if (event == FL_PASTE && iupfltkHandleDropFiles(iup_handle))
      return 1;
    if (event == FL_MOUSEWHEEL && fltkTextWheelEvent(this, iup_handle))
      return 1;

    switch (event)
    {
      case FL_FOCUS:
      case FL_UNFOCUS:
        iupfltkFocusInOutEvent(this, iup_handle, event);
        break;
      case FL_ENTER:
      case FL_LEAVE:
        iupfltkEnterLeaveEvent(this, iup_handle, event);
        break;
      case FL_KEYBOARD:
        if (iupfltkKeyPressEvent(this, iup_handle))
          return 1;
        fltkOverwriteToggleOnInsertKey(iup_handle);
        {
          int overwrite = fltkInputOverwriteKey(iup_handle, this);
          if (fltkApplyFilter(iup_handle, this, Fl::event_text(), overwrite))
            return 1;
          if (iupfltkEditCheckMask(iup_handle, this, event, "ACTION", iup_handle->data->mask, iup_handle->data->nc, overwrite))
            return 1;
          if (overwrite)
            replace(insert_position(), insert_position() + 1, nullptr);
        }
        break;
    }
    return Fl_Secret_Input::handle(event);
  }
};

class IupFltkTextEditor : public Fl_Text_Editor
{
public:
  Ihandle* iup_handle;
  Fl_Text_Buffer* text_buffer;
  int is_readonly;

  IupFltkTextEditor(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Text_Editor(x, y, w, h), iup_handle(ih), is_readonly(0)
  {
    text_buffer = new Fl_Text_Buffer(0, 65536);
    buffer(text_buffer);
  }

  int iupPositionAt(int x, int y) const { return xy_to_position(x, y, CURSOR_POS); }
  bool hScrollVisible() const { return mHScrollBar && mHScrollBar->visible() != 0; }
  bool vScrollVisible() const { return mVScrollBar && mVScrollBar->visible() != 0; }

  ~IupFltkTextEditor() override
  {
    buffer(nullptr);
    delete text_buffer;
  }

  void recalc_display() override
  {
    Fl_Align saved = scrollbar_align();
    if (!(saved & (FL_ALIGN_TOP | FL_ALIGN_BOTTOM)))
    {
      Fl_Text_Display::recalc_display();
      return;
    }

    scrollbar_align(saved & ~(FL_ALIGN_TOP | FL_ALIGN_BOTTOM));
    Fl_Text_Display::recalc_display();
    scrollbar_align(saved);

    if (longest_vline() > text_area.w)
      Fl_Text_Display::recalc_display();
  }

  int handle(int event) override
  {
    Ihandle* caret_ih = iup_handle;
    int caret_before = fltkTextCaretByte(caret_ih);
    if (fltkTextMouseEvent(this, iup_handle, event))
      return 1;
    if (event == FL_PASTE && iupfltkHandleDropFiles(iup_handle))
      return 1;
    if (event == FL_MOUSEWHEEL && fltkTextWheelEvent(this, iup_handle))
      return 1;

    switch (event)
    {
      case FL_FOCUS:
      case FL_UNFOCUS:
        iupfltkFocusInOutEvent(this, iup_handle, event);
        break;
      case FL_ENTER:
      case FL_LEAVE:
        iupfltkEnterLeaveEvent(this, iup_handle, event);
        break;
      case FL_RELEASE:
        if (Fl::event_button() == FL_LEFT_MOUSE && iup_handle->data->has_formatting)
        {
          int pos = xy_to_position(Fl::event_x(), Fl::event_y());
          const char* url = iupfltkFormatGetLinkAtPos(iup_handle, pos);
          if (url)
          {
            IFns cb = reinterpret_cast<IFns>(IupGetCallback(iup_handle, "LINK_CB"));
            if (cb)
            {
              int ret = cb(iup_handle, const_cast<char*>(url));
              if (ret == IUP_CLOSE)
                IupExitLoop();
              else if (ret == IUP_DEFAULT)
                iupTextOpenLink(iup_handle, url);
            }
            else
              iupTextOpenLink(iup_handle, url);
          }
        }
        break;
      case FL_KEYBOARD:
        if (iupfltkKeyPressEvent(this, iup_handle))
          return 1;
        if (is_readonly)
          return Fl_Text_Display::handle(event);
        fltkOverwriteToggleOnInsertKey(iup_handle);
        int overwrite = fltkEditorOverwriteKey(iup_handle, this);
        if (fltkApplyFilterEditor(iup_handle, this, Fl::event_text(), overwrite))
          return 1;
        {
          int key = Fl::event_key();
          if ((key == FL_BackSpace || key == FL_Delete) && !(Fl::event_state() & (FL_CTRL | FL_ALT | FL_META)) && !iup_handle->data->disable_callbacks)
          {
            auto cb = reinterpret_cast<IFnis>(IupGetCallback(iup_handle, "ACTION"));
            if (cb || iup_handle->data->mask || iup_handle->data->nc > 0)
            {
              int start, end;
              if (!text_buffer->selection_position(&start, &end))
                start = end = insert_position();
              if (!(start == end && ((key == FL_BackSpace && start == 0) || (key == FL_Delete && start >= text_buffer->length()))) &&
                  iupEditCallActionCb(iup_handle, cb, nullptr, start, end, iup_handle->data->mask, iup_handle->data->nc, key == FL_Delete ? 1 : -1, 1) == 0)
                return 1;
            }
          }
        }
        {
          const char* text = Fl::event_text();
          if (text && text[0] && text[0] >= 32 && text[0] != 127 && !iup_handle->data->disable_callbacks)
          {
            auto cb = reinterpret_cast<IFnis>(IupGetCallback(iup_handle, "ACTION"));
            if (cb || iup_handle->data->mask || iup_handle->data->nc > 0)
            {
              int pos = insert_position();
              int ret = iupEditCallActionCb(iup_handle, cb, text, pos, pos + overwrite,
                          iup_handle->data->mask, iup_handle->data->nc, 0, 1);
              if (ret == 0)
                return 1;
              if (ret != -1)
              {
                iup_handle->data->disable_callbacks = 1;
                char replacement[2] = { static_cast<char>(ret), '\0' };
                text_buffer->replace(pos, pos + overwrite, replacement);
                insert_position(pos + 1);
                iup_handle->data->disable_callbacks = 0;
                return 1;
              }
            }
          }
        }
        if (overwrite)
          text_buffer->remove(insert_position(), insert_position() + 1);
        {
          int history = fltkTextHistoryKey();
          if (history)
          {
            char* before = iupStrDup(IupGetAttribute(iup_handle, "VALUE"));
            int ret = Fl_Text_Editor::handle(event);
            fltkTextArbitrateHistory(iup_handle, nullptr, text_buffer, history == 2, before);
            fltkTextReportCaret(caret_ih, caret_before);
            return ret;
          }
        }
        break;
    }
    int ret = is_readonly ? Fl_Text_Display::handle(event) : Fl_Text_Editor::handle(event);

    if (event == FL_MOVE && iup_handle->data->has_formatting &&
        text_area.w > 0 && text_area.h > 0 && buffer()->length() > 0)
    {
      int pos = xy_to_position(Fl::event_x(), Fl::event_y());
      const char* url = iupfltkFormatGetLinkAtPos(iup_handle, pos);
      if (url)
        window()->cursor(FL_CURSOR_HAND);
    }

    fltkTextReportCaret(caret_ih, caret_before);
    return ret;
  }
};

static void fltkTextInputCallback(Fl_Widget* w, void* data)
{
  auto* ih = static_cast<Ihandle*>(data);
  if (ih->data->disable_callbacks) return;
  IFn cb = static_cast<IFn>(IupGetCallback(ih, "VALUECHANGED_CB"));
  if (cb)
  {
    if (cb(ih) == IUP_CLOSE)
      IupExitLoop();
  }
}

static void fltkTextEditorModifyCallback(int pos, int nInserted, int nDeleted, int nRestyled, const char* deletedText, void* data)
{
  auto* ih = static_cast<Ihandle*>(data);
  (void)pos;
  (void)nRestyled;
  (void)deletedText;

  if (nInserted == 0 && nDeleted == 0)
    return;
  if (ih->data->disable_callbacks) return;

  IFn cb = static_cast<IFn>(IupGetCallback(ih, "VALUECHANGED_CB"));
  if (cb)
  {
    if (cb(ih) == IUP_CLOSE)
      IupExitLoop();
  }
}

class IupFltkSpinner : public Fl_Spinner
{
public:
  Ihandle* iup_handle;
  char saved_text[256];
  int noauto;
  bool iup_focused;

  IupFltkSpinner(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Spinner(x, y, w, h), iup_handle(ih), noauto(0), iup_focused(false)
  {
    saved_text[0] = '\0';
  }

  int handle(int event) override
  {
    if (event == FL_RELEASE)
      iupfltkSetReleaseTarget(nullptr, nullptr);
    if (fltkTextMouseEvent(this, iup_handle, event))
      return 1;
    if (event == FL_PUSH && IupGetCallback(iup_handle, "BUTTON_CB"))
      iupfltkSetReleaseTarget(this, iup_handle);
    if (event == FL_MOUSEWHEEL && fltkTextWheelEvent(this, iup_handle))
      return 1;
    if (event == FL_FOCUS && !iup_focused)
    {
      iup_focused = true;
      iupfltkFocusInOutEvent(this, iup_handle, FL_FOCUS);
    }
    else if (event == FL_UNFOCUS && iup_focused)
    {
      iup_focused = false;
      iupfltkFocusInOutEvent(this, iup_handle, FL_UNFOCUS);
    }
    if (noauto && (event == FL_PUSH || event == FL_KEYBOARD))
    {
      auto* inp = static_cast<Fl_Input*>(child(0));
      if (inp && inp->value())
        iupStrCopyN(saved_text, sizeof(saved_text), inp->value());
    }
    int ret = Fl_Spinner::handle(event);
    if (noauto && (event == FL_PUSH || event == FL_KEYBOARD))
    {
      auto* inp = static_cast<Fl_Input*>(child(0));
      if (inp)
        inp->value(saved_text);
    }
    return ret;
  }
};

IUP_DRV_API int iupfltkTextSpinInputKey(Fl_Input* input)
{
  auto* spinner = dynamic_cast<IupFltkSpinner*>(input->parent());
  if (!spinner || !iupObjectCheck(spinner->iup_handle))
    return 0;
  Ihandle* ih = spinner->iup_handle;
  int ret = iupfltkKeyPressEvent(input, ih);
  return iupObjectCheck(ih) ? ret : 1;
}

static void fltkSpinCallback(Fl_Widget* w, void* data)
{
  auto* ih = static_cast<Ihandle*>(data);
  auto* spinner = static_cast<IupFltkSpinner*>(w);
  int pos = static_cast<int>(spinner->value());

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SPIN_CB"));
  if (cb)
  {
    int ret = cb(ih, pos);
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  IFn vcb = static_cast<IFn>(IupGetCallback(ih, "VALUECHANGED_CB"));
  if (vcb)
  {
    if (vcb(ih) == IUP_CLOSE)
      IupExitLoop();
  }
}

static Fl_Input* fltkTextGetInputWidget(Ihandle* ih)
{
  if (ih->data->is_multiline)
    return nullptr;

  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
    return static_cast<Fl_Input*>(spinner->child(0));
  }

  return reinterpret_cast<Fl_Input*>(ih->handle);
}

static Fl_Text_Buffer* fltkTextGetBuffer(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    return editor->text_buffer;
  }
  return nullptr;
}

static int fltkTextSetValueAttrib(Ihandle* ih, const char* value)
{
  if (!value) value = "";

  ih->data->disable_callbacks = 1;
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
      buf->text(value);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->value(value);
  }
  ih->data->disable_callbacks = 0;

  return 0;
}

static char* fltkTextGetValueAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
      return iupStrReturnStr(buf->text());
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      return iupStrReturnStr(input->value());
  }
  return nullptr;
}

static char* fltkTextGetScrollVisibleAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline) return const_cast<char*>("NO");
  auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
  if (!editor) return const_cast<char*>("NO");
  bool sb_h = editor->hScrollVisible();
  bool sb_v = editor->vScrollVisible();
  if (sb_h && sb_v) return const_cast<char*>("YES");
  if (sb_h) return const_cast<char*>("HORIZONTAL");
  if (sb_v) return const_cast<char*>("VERTICAL");
  return const_cast<char*>("NO");
}

static int fltkTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      editor->is_readonly = iupStrBoolean(value);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->readonly(iupStrBoolean(value));
  }
  return 0;
}

static char* fltkTextGetReadOnlyAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      return iupStrReturnBoolean(editor->is_readonly);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      return iupStrReturnBoolean(input->readonly());
  }
  return nullptr;
}

static int fltkTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    iupStrToIntInt(value, &lin, &col, ',');
    if (lin < 1) lin = 1;
    if (col < 1) col = 1;
    if (buf && editor)
    {
      int pos = fltkBufSkipChars(buf, buf->skip_lines(0, lin - 1), col - 1);
      editor->insert_position(pos);
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int pos = 1;
      iupStrToInt(value, &pos);
      pos--;
      if (pos < 0) pos = 0;
      input->insert_position(iupStrUtf8CharToByte(input->value(), pos));
    }
  }

  return 0;
}

static char* fltkTextGetCaretAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (buf && editor)
    {
      int pos = editor->insert_position();
      int lin = buf->count_lines(0, pos) + 1;
      int col = fltkBufCharsBetween(buf, buf->line_start(pos), pos) + 1;
      return iupStrReturnIntInt(lin, col, ',');
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int pos = iupStrUtf8ByteToChar(input->value(), input->insert_position());
      return iupStrReturnInt(pos + 1);
    }
  }
  return nullptr;
}

static int fltkTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  if (!value || !ih->handle)
    return 0;

  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (!buf || !editor)
      return 0;

    if (iupStrEqualNoCase(value, "NONE"))
    {
      buf->unselect();
      return 0;
    }

    if (iupStrEqualNoCase(value, "ALL"))
    {
      buf->select(0, buf->length());
      return 0;
    }

    int lin_start = 1, col_start = 1, lin_end = 1, col_end = 1;
    if (!iupStrToLinColRange(value, &lin_start, &col_start, &lin_end, &col_end))
      return 0;

    if (lin_start < 1 || col_start < 1 || lin_end < 1 || col_end < 1)
      return 0;

    int start_pos = fltkBufSkipChars(buf, buf->skip_lines(0, lin_start - 1), col_start - 1);
    int end_pos = fltkBufSkipChars(buf, buf->skip_lines(0, lin_end - 1), col_end - 1);
    buf->select(start_pos, end_pos);
  }
  else
  {
    int start = 1, end = 1;

    if (iupStrEqualNoCase(value, "NONE"))
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->insert_position(input->insert_position());
      return 0;
    }

    if (iupStrEqualNoCase(value, "ALL"))
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->insert_position(0, static_cast<int>(strlen(input->value())));
      return 0;
    }

    if (iupStrToIntInt(value, &start, &end, ':') != 2)
      return 0;

    if (start < 1 || end < 1)
      return 0;

    start--;
    end--;

    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->insert_position(iupStrUtf8CharToByte(input->value(), start), iupStrUtf8CharToByte(input->value(), end));
  }

  return 0;
}

static char* fltkTextGetSelectionAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
    {
      int start, end;
      if (buf->selection_position(&start, &end))
      {
        int start_lin = buf->count_lines(0, start) + 1;
        int start_col = fltkBufCharsBetween(buf, buf->line_start(start), start) + 1;

        int end_lin = buf->count_lines(0, end) + 1;
        int end_col = fltkBufCharsBetween(buf, buf->line_start(end), end) + 1;

        return iupStrReturnStrf("%d,%d:%d,%d", start_lin, start_col, end_lin, end_col);
      }
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int mark = input->mark();
      int pos = input->insert_position();
      if (mark != pos)
      {
        int start = iupStrUtf8ByteToChar(input->value(), mark < pos ? mark : pos);
        int end = iupStrUtf8ByteToChar(input->value(), mark > pos ? mark : pos);
        start++;
        end++;
        return iupStrReturnIntInt(start, end, ':');
      }
    }
  }
  return nullptr;
}

static char* fltkTextGetSelectedTextAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (buf && editor)
    {
      int start, end;
      if (buf->selection_position(&start, &end))
      {
        char* text = buf->selection_text();
        char* ret = iupStrReturnStr(text);
        free(text);
        return ret;
      }
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int mark = input->mark();
      int pos = input->insert_position();
      if (mark != pos)
      {
        int start = mark < pos ? mark : pos;
        int end = mark > pos ? mark : pos;
        const char* val = input->value();
        int len = end - start;
        char* text = static_cast<char*>(malloc(len + 1));
        memcpy(text, val + start, len);
        text[len] = 0;
        char* ret = iupStrReturnStr(text);
        free(text);
        return ret;
      }
    }
  }
  return nullptr;
}

static int fltkTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
    {
      int start, end;
      if (buf->selection_position(&start, &end))
      {
        buf->replace(start, end, value);
        buf->select(start, start + static_cast<int>(strlen(value)));
      }
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int mark = input->mark();
      int pos = input->insert_position();
      if (mark != pos)
      {
        int start = mark < pos ? mark : pos;
        int end = mark > pos ? mark : pos;
        input->replace(start, end, value);
      }
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static int fltkTextSetNCAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    ih->data->nc = 0;
  else
    iupStrToInt(value, &ih->data->nc);

  if (!ih->data->is_multiline)
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input && ih->data->nc > 0)
      input->maximum_size(ih->data->nc);
  }

  return 0;
}

static int fltkTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  if (!value) value = "";

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    Fl_Text_Buffer* buf = editor ? editor->text_buffer : nullptr;
    if (buf)
    {
      int len = buf->length();
      if (ih->data->append_newline && len > 0)
        buf->append("\n");
      buf->append(value);

      if (ih->data->append_scroll)
      {
        int end = buf->length();
        editor->insert_position(end);
        editor->show_insert_position();
      }
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      const char* old_val = input->value();
      int old_len = static_cast<int>(strlen(old_val));
      int new_len = static_cast<int>(strlen(value));
      char* new_val = static_cast<char*>(malloc(old_len + new_len + 1));
      strcpy(new_val, old_val);
      strcat(new_val, value);
      input->value(new_val);
      free(new_val);
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static int fltkTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  ih->data->disable_callbacks = 1;
  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    int start, end;
    if (editor && buf && buf->selection_position(&start, &end))
    {
      buf->remove_selection();
      editor->insert_position(start);
    }
    if (editor)
      editor->insert(value);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int sel_start = input->insert_position();
      int sel_end = input->mark();
      if (sel_start > sel_end) { int t = sel_start; sel_start = sel_end; sel_end = t; }
      input->replace(sel_start, sel_end, value);
    }
  }
  ih->data->disable_callbacks = 0;
  return 0;
}

static int fltkTextSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (widget)
    widget->color(fl_rgb_color(r, g, b));

  return 1;
}

static int fltkTextSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  Fl_Color color = fl_rgb_color(r, g, b);

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      editor->textcolor(color);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->textcolor(color);
  }

  return 1;
}

static int fltkTextSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  if (ih->handle)
  {
    int fl_font, fl_size;
    if (iupfltkGetFontFromString(value, &fl_font, &fl_size))
    {
      if (ih->data->is_multiline)
      {
        auto* editor = reinterpret_cast<Fl_Text_Editor*>(ih->handle);
        editor->textfont(static_cast<Fl_Font>(fl_font));
        editor->textsize(static_cast<Fl_Fontsize>(fl_size));
        editor->redraw();
      }
      else if (iupAttribGetBoolean(ih, "SPIN"))
      {
        auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
        spinner->textfont(static_cast<Fl_Font>(fl_font));
        spinner->textsize(static_cast<Fl_Fontsize>(fl_size));
        spinner->redraw();
      }
      else
      {
        auto* input = reinterpret_cast<Fl_Input*>(ih->handle);
        input->textfont(static_cast<Fl_Font>(fl_font));
        input->textsize(static_cast<Fl_Fontsize>(fl_size));
        input->redraw();
      }
    }
  }

  return 1;
}

static int fltkTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
    int min_val = 0;
    iupStrToInt(value, &min_val);
    spinner->minimum(min_val);
  }
  return 1;
}

static int fltkTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
    int max_val = 100;
    iupStrToInt(value, &max_val);
    spinner->maximum(max_val);
  }
  return 1;
}

static int fltkTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<IupFltkSpinner*>(ih->handle);
    int val = 0;
    iupStrToInt(value, &val);
    if (val < spinner->minimum())
      val = static_cast<int>(spinner->minimum());
    else if (val > spinner->maximum())
      val = static_cast<int>(spinner->maximum());

    if (spinner->noauto)
    {
      auto* input = static_cast<Fl_Input*>(spinner->child(0));
      const char* saved = input ? input->value() : nullptr;
      char saved_buf[256] = "";
      if (saved)
        iupStrCopyN(saved_buf, sizeof(saved_buf), saved);

      spinner->value(val);

      if (input && saved_buf[0])
        input->value(saved_buf);
    }
    else
      spinner->value(val);
  }
  return 1;
}

static char* fltkTextGetSpinValueAttrib(Ihandle* ih)
{
  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
    return iupStrReturnInt(static_cast<int>(spinner->value()));
  }
  return nullptr;
}

static int fltkTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
  if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = reinterpret_cast<Fl_Spinner*>(ih->handle);
    int inc = 1;
    iupStrToInt(value, &inc);
    spinner->step(inc);
  }
  return 1;
}

static int fltkTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;

  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      editor->insert_position(fltkBufSkipChars(editor->buffer(), 0, pos));
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->insert_position(iupStrUtf8CharToByte(input->value(), pos));
  }

  return 0;
}

static char* fltkTextGetCaretPosAttrib(Ihandle* ih)
{
  int pos;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      pos = fltkBufCharsBetween(editor->buffer(), 0, editor->insert_position());
    else
      return nullptr;
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      pos = iupStrUtf8ByteToChar(input->value(), input->insert_position());
    else
      return nullptr;
  }

  return iupStrReturnInt(pos);
}

static int fltkTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  int start = 0, end = 0;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    if (ih->data->is_multiline)
    {
      Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
      if (buf)
        buf->unselect();
    }
    else
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->insert_position(input->insert_position());
    }
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    if (ih->data->is_multiline)
    {
      Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
      if (buf)
        buf->select(0, buf->length());
    }
    else
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->insert_position(0, static_cast<int>(strlen(input->value())));
    }
    return 0;
  }

  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;

  if (start < 0) start = 0;
  if (end < 0) end = 0;

  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
      buf->select(fltkBufSkipChars(buf, 0, start), fltkBufSkipChars(buf, 0, end));
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->insert_position(iupStrUtf8CharToByte(input->value(), start), iupStrUtf8CharToByte(input->value(), end));
  }

  return 0;
}

static char* fltkTextGetSelectionPosAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
    {
      int start, end;
      if (buf->selection_position(&start, &end))
        return iupStrReturnStrf("%d:%d", fltkBufCharsBetween(buf, 0, start), fltkBufCharsBetween(buf, 0, end));
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int mark = input->mark();
      int pos = input->insert_position();
      if (mark != pos)
      {
        int start = iupStrUtf8ByteToChar(input->value(), mark < pos ? mark : pos);
        int end = iupStrUtf8ByteToChar(input->value(), mark > pos ? mark : pos);
        return iupStrReturnStrf("%d:%d", start, end);
      }
    }
  }
  return nullptr;
}

static char* fltkTextGetCountAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
      return iupStrReturnInt(fltkBufCharsBetween(buf, 0, buf->length()));
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
    {
      int count = 0;
      const char* v = input->value();
      for (; *v; v++)
        if ((static_cast<unsigned char>(*v) & 0xC0) != 0x80)
          count++;
      return iupStrReturnInt(count);
    }
  }
  return nullptr;
}

static char* fltkTextGetLineCountAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
      return iupStrReturnInt(buf->count_lines(0, buf->length()) + 1);
  }
  return iupStrReturnInt(1);
}

static int fltkTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  ih->data->disable_callbacks = 1;

  if (iupStrEqualNoCase(value, "COPY"))
  {
    if (ih->data->is_multiline)
    {
      Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
      auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
      if (buf && editor)
      {
        int start, end;
        if (buf->selection_position(&start, &end))
        {
          char* text = buf->selection_text();
          Fl::copy(text, static_cast<int>(strlen(text)), 1);
          free(text);
        }
      }
    }
    else
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->copy(1);
    }
  }
  else if (iupStrEqualNoCase(value, "CUT"))
  {
    if (ih->data->is_multiline)
    {
      Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
      auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
      if (buf && editor)
      {
        int start, end;
        if (buf->selection_position(&start, &end))
        {
          char* text = buf->selection_text();
          Fl::copy(text, static_cast<int>(strlen(text)), 1);
          free(text);
          buf->remove_selection();
        }
      }
    }
    else
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input && input->copy(1))
        input->cut();
    }
  }
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    Ihandle* clipboard = IupClipboard();
    char* text = iupStrDup(IupGetAttribute(clipboard, "TEXT"));
    IupDestroy(clipboard);
    if (text && iupObjectCheck(ih) && ih->handle)
      fltkTextSetInsertAttrib(ih, text);
    free(text);
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
  {
    if (ih->data->is_multiline)
    {
      Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
      if (buf)
      {
        int start, end;
        if (buf->selection_position(&start, &end))
          buf->remove_selection();
      }
    }
    else
    {
      Fl_Input* input = fltkTextGetInputWidget(ih);
      if (input)
        input->cut();
    }
  }
  else if (iupStrEqualNoCase(value, "UNDO") || iupStrEqualNoCase(value, "REDO"))
  {
    int redo = iupStrEqualNoCase(value, "REDO");
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    Fl_Input* input = fltkTextGetInputWidget(ih);
    char* before = iupStrDup(IupGetAttribute(ih, "VALUE"));

    if (buf)
    {
      if (redo) buf->redo(); else buf->undo();
    }
    else if (input)
    {
      if (redo) input->redo(); else input->undo();
    }
    else
    {
      free(before);
      ih->data->disable_callbacks = 0;
      return 0;
    }

    fltkTextArbitrateHistory(ih, input, buf, redo, before);
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static int fltkTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  int lin = 1, col = 1;

  if (!value)
    return 0;

  if (ih->data->is_multiline)
    iupStrToIntInt(value, &lin, &col, ',');
  else
    iupStrToInt(value, &col);
  if (lin < 1) lin = 1;
  if (col < 1) col = 1;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor)
      editor->scroll(lin - 1, 0);
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->insert_position(col - 1);
  }

  return 0;
}

static void fltkTextScrollToTopTimeout(void* data)
{
  Ihandle* ih = static_cast<Ihandle*>(data);
  if (!iupObjectCheck(ih) || !ih->handle)
    return;

  Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
  auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
  if (!buf || !editor)
    return;

  int byte = fltkBufSkipChars(buf, 0, iupAttribGetInt(ih, "_IUPFLTK_SCROLLTOP"));
  editor->insert_position(byte);
  editor->scroll(editor->count_lines(0, byte, true) + 1, 0);
}

extern "C" IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  if (!ih->handle || !ih->data->is_multiline)
    return;

  iupAttribSetInt(ih, "_IUPFLTK_SCROLLTOP", pos);
  Fl::remove_timeout(fltkTextScrollToTopTimeout, ih);
  Fl::add_timeout(0.0, fltkTextScrollToTopTimeout, ih);
}

static int fltkTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;

  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (buf && editor)
    {
      int lin = buf->count_lines(0, fltkBufSkipChars(buf, 0, pos));
      editor->scroll(lin, 0);
    }
  }
  else
  {
    Fl_Input* input = fltkTextGetInputWidget(ih);
    if (input)
      input->insert_position(iupStrUtf8CharToByte(input->value(), pos));
  }

  return 0;
}

static char* fltkTextGetLineValueAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (buf && editor)
    {
      int pos = editor->insert_position();
      int line_start = buf->line_start(pos);
      int line_end = buf->line_end(pos);
      char* text = buf->text_range(line_start, line_end);
      char* ret = iupStrReturnStr(text);
      free(text);
      return ret;
    }
  }
  else
    return fltkTextGetValueAttrib(ih);

  return nullptr;
}

static int fltkTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    int tabsize = 8;
    iupStrToInt(value, &tabsize);

    auto* editor = reinterpret_cast<IupFltkTextEditor*>(ih->handle);
    if (editor && editor->text_buffer)
      editor->text_buffer->tab_distance(tabsize);
  }

  return 1;
}

static int fltkTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
    return 0;

  return 1;
}

extern "C" IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  Fl_Boxtype box = FL_DOWN_BOX;

  if (ih->handle)
  {
    auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
    box = widget->box();
  }

  *w += Fl::box_dw(box) + 6;   /* LEFT_MARGIN(3) + RIGHT_MARGIN(3) in Fl_Text_Display */
  *h += Fl::box_dh(box) + 2;   /* TOP_MARGIN(1) + BOTTOM_MARGIN(1) in Fl_Text_Display */
}

extern "C" IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
  (void)ih;
  (void)h;
  *w += 20;
}

extern "C" IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
    {
      int p = buf->skip_lines(0, lin - 1);
      p += col - 1;
      *pos = p;
      return;
    }
  }
  *pos = col - 1;
}

extern "C" IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  if (ih->data->is_multiline)
  {
    Fl_Text_Buffer* buf = fltkTextGetBuffer(ih);
    if (buf)
    {
      *lin = buf->count_lines(0, pos) + 1;
      int line_start = buf->line_start(pos);
      *col = pos - line_start + 1;
      return;
    }
  }
  *lin = 1;
  *col = pos + 1;
}

extern "C" IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  (void)w;
  (void)h;
}

static int fltkTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (!widget)
    return -1;

  if (ih->data->is_multiline)
  {
    auto* editor = reinterpret_cast<IupFltkTextEditor*>(widget);
    return fltkBufCharsBetween(editor->buffer(), 0, editor->iupPositionAt(editor->x() + x, editor->y() + y));
  }

  Fl_Input* input = fltkTextGetInputWidget(ih);
  if (!input)
    return -1;

  /* the same measure Fl_Input_::handle_mouse uses to place the cursor */
  fl_font(input->textfont(), input->textsize());
  int xscroll = 0;
  if (auto* field = dynamic_cast<IupFltkInput*>(input))
    xscroll = field->iupXScroll();
  else if (auto* secret_field = dynamic_cast<IupFltkSecretInput*>(input))
    xscroll = secret_field->iupXScroll();
  double target = widget->x() + x - input->x() - Fl::box_dx(input->box()) + xscroll;
  const char* value = input->value();
  int size = input->size();
  int secret = input->input_type() == FL_SECRET_INPUT;
  double secret_width = secret ? fl_width("\xe2\x80\xa2") : 0;
  double prev = 0;
  int pos = 0, count = 0;

  while (pos < size)
  {
    int next = pos + fl_utf8len1(value[pos]);
    double width = secret ? (count + 1) * secret_width : fl_width(value, next);
    if (width > target)
      return iupStrUtf8ByteToChar(value, (target - prev < width - target) ? pos : next);
    prev = width;
    pos = next;
    count++;
  }
  return iupStrUtf8ByteToChar(value, size);
}

static int fltkTextMapMethod(Ihandle* ih)
{
  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(fltkTextConvertXYToPos));

  int has_border = iupAttribGetBoolean(ih, "BORDER");

  if (ih->data->is_multiline)
  {
    auto* editor = new IupFltkTextEditor(0, 0, 10, 10, ih);
    ih->handle = reinterpret_cast<InativeHandle*>(editor);

    if (iupAttribGetBoolean(ih, "WORDWRAP") || !(ih->data->sb & IUP_SB_HORIZ))
      editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);

    if (!has_border)
      editor->box(FL_FLAT_BOX);

    char* value = iupAttribGet(ih, "VALUE");
    if (value)
      editor->text_buffer->text(value);

    editor->text_buffer->add_modify_callback(fltkTextEditorModifyCallback, reinterpret_cast<void*>(ih));

    iupfltkAddToParent(ih);

    if (!iupAttribGetBoolean(ih, "CANFOCUS"))
      editor->visible_focus(0);

    if (iupAttribGetBoolean(ih, "READONLY"))
      editor->is_readonly = 1;

    iupfltkFormatInit(ih);

    if (ih->data->formattags)
      iupTextUpdateFormatTags(ih);
  }
  else if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spinner = new IupFltkSpinner(0, 0, 10, 10, ih);
    ih->handle = reinterpret_cast<InativeHandle*>(spinner);
    iupfltkEventDispatchInstall();

    spinner->minimum(iupAttribGetInt(ih, "SPINMIN"));
    spinner->maximum(iupAttribGetInt(ih, "SPINMAX"));
    spinner->step(iupAttribGetInt(ih, "SPININC"));
    spinner->value(iupAttribGetInt(ih, "SPINVALUE"));

    if (!iupAttribGetBoolean(ih, "SPINAUTO"))
      spinner->noauto = 1;

    if (!has_border)
    {
      auto* inp = static_cast<Fl_Input*>(spinner->child(0));
      if (inp) inp->box(FL_FLAT_BOX);
      spinner->box(FL_FLAT_BOX);
    }

    spinner->callback(fltkSpinCallback, reinterpret_cast<void*>(ih));

    iupfltkAddToParent(ih);

    if (!iupAttribGetBoolean(ih, "CANFOCUS"))
      spinner->visible_focus(0);
  }
  else if (iupAttribGetBoolean(ih, "PASSWORD"))
  {
    auto* input = new IupFltkSecretInput(0, 0, 10, 10, ih);
    ih->handle = reinterpret_cast<InativeHandle*>(input);

    if (!has_border)
      input->box(FL_FLAT_BOX);

    char* value = iupAttribGet(ih, "VALUE");
    if (value)
      input->value(value);

    input->when(FL_WHEN_CHANGED);
    input->callback(fltkTextInputCallback, reinterpret_cast<void*>(ih));

    iupfltkAddToParent(ih);

    if (!iupAttribGetBoolean(ih, "CANFOCUS"))
      input->visible_focus(0);
  }
  else
  {
    auto* input = new IupFltkInput(0, 0, 10, 10, ih);
    ih->handle = reinterpret_cast<InativeHandle*>(input);

    if (!has_border)
      input->box(FL_FLAT_BOX);

    char* value = iupAttribGet(ih, "VALUE");
    if (value)
      input->value(value);

    input->when(FL_WHEN_CHANGED);
    input->callback(fltkTextInputCallback, reinterpret_cast<void*>(ih));

    if (ih->data->nc > 0)
      input->maximum_size(ih->data->nc);

    if (iupAttribGetBoolean(ih, "READONLY"))
      input->readonly(1);

    iupfltkAddToParent(ih);

    if (!iupAttribGetBoolean(ih, "CANFOCUS"))
      input->visible_focus(0);
  }

  return IUP_NOERROR;
}

static int fltkTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (ih->data->is_multiline)
    return 0;
  Fl_Input* input = fltkTextGetInputWidget(ih);
  if (input)
    input->redraw();
  return 1;
}

static void fltkTextUnMapMethod(Ihandle* ih)
{
  Fl::remove_timeout(fltkTextScrollToTopTimeout, ih);
  iupfltkFormatCleanup(ih);

  auto* widget = reinterpret_cast<Fl_Widget*>(ih->handle);
  if (widget)
  {
    delete widget;
    ih->handle = nullptr;
  }
}

extern "C" IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  ic->Map = fltkTextMapMethod;
  ic->UnMap = fltkTextUnMapMethod;

  /* Visual */
  iupClassRegisterAttribute(ic, "FONT", nullptr, fltkTextSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, fltkTextSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, fltkTextSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);

  /* IupText only */
  iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, fltkTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "VALUE", fltkTextGetValueAttrib, fltkTextSetValueAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", fltkTextGetLineValueAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", fltkTextGetSelectedTextAttrib, fltkTextSetSelectedTextAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", fltkTextGetSelectionAttrib, fltkTextSetSelectionAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", fltkTextGetSelectionPosAttrib, fltkTextSetSelectionPosAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", fltkTextGetCaretAttrib, fltkTextSetCaretAttrib, nullptr, nullptr, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", fltkTextGetCaretPosAttrib, fltkTextSetCaretPosAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", fltkTextGetReadOnlyAttrib, fltkTextSetReadOnlyAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", fltkTextGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NC", iupTextGetNCAttrib, fltkTextSetNCAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CLIPBOARD", nullptr, fltkTextSetClipboardAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", nullptr, fltkTextSetScrollToAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", nullptr, fltkTextSetScrollToPosAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", nullptr, fltkTextSetAppendAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", nullptr, fltkTextSetInsertAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALIGNMENT", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", fltkTextGetCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", fltkTextGetLineCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG", nullptr, iupTextSetAddFormatTagAttrib, nullptr, nullptr, IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", nullptr, iupTextSetAddFormatTagHandleAttrib, nullptr, nullptr, IUPAF_IHANDLE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", nullptr, iupfltkFormatSetRemoveFormattingAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OVERWRITE", fltkTextGetOverwriteAttrib, fltkTextSetOverwriteAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSIZE", nullptr, fltkTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "CUEBANNER", nullptr, fltkTextSetCueBannerAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SPINMIN", nullptr, fltkTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", nullptr, fltkTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINVALUE", fltkTextGetSpinValueAttrib, fltkTextSetSpinValueAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", nullptr, fltkTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
}
