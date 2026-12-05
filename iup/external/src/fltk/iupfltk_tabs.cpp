/** \file
 * \brief Tabs Control - FLTK Implementation
 *
 * FLTK Fl_Tabs uses child Fl_Group widgets as tab pages. The visible
 * tab is controlled by Fl_Tabs::value(). Tab labels come from the
 * child Fl_Group::label().
 *
 * See Copyright Notice in "iup.h"
 */

#include <FL/Fl.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tooltip.H>
#include <FL/fl_draw.H>

#include <cstdlib>
#include <cstring>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_tabs.h"
}

#include "iupfltk_drv.h"


static int fltkTabsPosToIndex(Ihandle* ih, int pos)
{
  int index = 0, p = 0;
  for (Ihandle* c = ih->firstchild; c; c = c->brother, p++)
  {
    if (iupAttribGet(c, "_IUPFLTK_TAB_HIDDEN"))
    {
      if (p == pos) return -1;
      continue;
    }
    if (p == pos) return index;
    index++;
  }
  return -1;
}

static int fltkTabsIndexToPos(Ihandle* ih, int index)
{
  int seen = 0, p = 0;
  for (Ihandle* c = ih->firstchild; c; c = c->brother, p++)
  {
    if (iupAttribGet(c, "_IUPFLTK_TAB_HIDDEN")) continue;
    if (seen == index) return p;
    seen++;
  }
  return -1;
}

static Ihandle* fltkTabsChildFromPage(Ihandle* ih, void* page)
{
  for (Ihandle* c = ih->firstchild; c; c = c->brother)
    if (iupAttribGet(c, "_IUPTAB_PAGE") == static_cast<char*>(page))
      return c;
  return nullptr;
}


class IupFltkTabs : public Fl_Tabs
{
public:
  Ihandle* iup_handle;
  int prev_index;
  int drag_source;
  int drag_target;
  int drag_start_x, drag_start_y;
  int is_dragging;

  IupFltkTabs(int x, int y, int w, int h, Ihandle* ih)
    : Fl_Tabs(x, y, w, h), iup_handle(ih), prev_index(-1),
      drag_source(-1), drag_target(-1), drag_start_x(0), drag_start_y(0), is_dragging(0)
  {
  }

  void clampTabOffset()
  {
    int m = overflow_type == OVERFLOW_PULLDOWN ? abs(tab_height()) : 0;
    if (children() == 0)
      return;

    tab_positions();

    int dw = tab_pos[children()] + tab_offset - w();
    if (dw < -m)
      tab_offset -= dw + m;
    if (tab_offset > 0)
      tab_offset = 0;
    redraw_tabs();
  }

  int findTabIndex(int ex, int ey)
  {
    Fl_Widget* w = which(ex, ey);
    if (w)
      return find(w);
    return -1;
  }

  void redrawTabsArea() { redraw_tabs(); }

  void draw_tab(int x1, int x2, int W, int H, Fl_Widget* o, int flags, int sel) override
  {
    Fl_Color saved = labelcolor();
    if (sel)
      labelcolor(o->labelcolor());
    Fl_Tabs::draw_tab(x1, x2, W, H, o, flags, sel);
    labelcolor(saved);
  }

  bool inTabStrip(int ey)
  {
    int H = tab_height();
    return H >= 0 ? ey <= y() + H : ey >= y() + h() + H;
  }

  void hideTabTip()
  {
    if (Fl_Tooltip::current() == this)
      Fl_Tooltip::enter_area(this, 0, 0, 0, 0, nullptr);
  }

  void showTabTip(int ex, int ey)
  {
    Fl_Widget* page = which(ex, ey);
    Ihandle* child = page ? fltkTabsChildFromPage(iup_handle, page) : nullptr;
    const char* tip = child ? iupAttribGet(child, "_IUPFLTK_TABTIP") : nullptr;
    int i = page ? find(page) : -1;

    tab_positions();
    if (!tip || !tip[0] || i < 0 || i >= tab_count)
    {
      hideTabTip();
      return;
    }

    int H = tab_height();
    Fl_Tooltip::enter_area(this, tab_pos[i] + tab_offset, H >= 0 ? 0 : h() + H, tab_width[i], H >= 0 ? H : -H, tip);
  }

protected:
  void draw() override
  {
    Fl_Tabs::draw();

    if (is_dragging && drag_source >= 0 && drag_target >= 0 && drag_source != drag_target)
    {
      int th = tab_height();
      int ind_y, ind_h;

      if (th > 0) { ind_y = y(); ind_h = th; }
      else { ind_y = y() + h() + th; ind_h = -th; }

      tab_positions();

      int ind_x = x();
      if (drag_target < tab_count && tab_pos)
        ind_x = x() + tab_pos[drag_target];
      else if (tab_count > 0 && tab_pos && tab_width)
        ind_x = x() + tab_pos[tab_count - 1] + tab_width[tab_count - 1];

      fl_color(FL_SELECTION_COLOR);
      fl_line_style(FL_SOLID, 2);
      fl_line(ind_x, ind_y, ind_x, ind_y + ind_h);
      fl_line_style(FL_SOLID, 1);
    }
  }

public:
  int handle(int event) override
  {
    switch (event)
    {
      case FL_FOCUS:
      case FL_UNFOCUS:
        iupfltkFocusInOutEvent(this, iup_handle, event);
        break;
      case FL_KEYBOARD:
        if (Fl::event_key() == FL_Tab && iupfltkKeyPressEvent(this, iup_handle))
          return 1;
        break;
      case FL_ENTER:
      case FL_LEAVE:
        if (event == FL_LEAVE)
          hideTabTip();
        iupfltkEnterLeaveEvent(this, iup_handle, event);
        break;
      case FL_MOVE:
        if (inTabStrip(Fl::event_y()))
        {
          int ret = Fl_Group::handle(event);
          showTabTip(Fl::event_x(), Fl::event_y());
          return ret;
        }
        hideTabTip();
        break;
    }

    if (event == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE)
    {
      IFni cb = reinterpret_cast<IFni>(IupGetCallback(iup_handle, "RIGHTCLICK_CB"));
      if (cb)
      {
        int idx = findTabIndex(Fl::event_x(), Fl::event_y());
        int pos = idx >= 0 ? fltkTabsIndexToPos(iup_handle, idx) : -1;
        if (pos >= 0)
        {
          cb(iup_handle, pos);
          return 1;
        }
      }
    }

    if (event == FL_PUSH && iup_handle->data->show_close)
    {
      /* Let close button handling happen first */
    }

    if (event == FL_PUSH && iupAttribGetBoolean(iup_handle, "ALLOWREORDER"))
    {
      int idx = findTabIndex(Fl::event_x(), Fl::event_y());
      if (idx >= 0)
      {
        drag_source = idx;
        drag_target = idx;
        drag_start_x = Fl::event_x();
        drag_start_y = Fl::event_y();
        is_dragging = 0;
      }
    }

    if (event == FL_DRAG && drag_source >= 0 && iupAttribGetBoolean(iup_handle, "ALLOWREORDER"))
    {
      int dx = Fl::event_x() - drag_start_x;
      int dy = Fl::event_y() - drag_start_y;
      if (!is_dragging && (dx * dx + dy * dy) >= 25)
        is_dragging = 1;

      if (is_dragging)
      {
        tab_positions();

        int mx = Fl::event_x() - x();
        int new_target = tab_count;

        for (int i = 0; i < tab_count; i++)
        {
          if (tab_pos && tab_width)
          {
            int mid = tab_pos[i] + tab_width[i] / 2;
            if (mx < mid)
            {
              new_target = i;
              break;
            }
          }
        }

        if (new_target != drag_target)
        {
          drag_target = new_target;
          redraw();
        }
      }
      return 1;
    }

    if (event == FL_RELEASE && drag_source >= 0 && iupAttribGetBoolean(iup_handle, "ALLOWREORDER"))
    {
      int src = drag_source;
      int tgt = drag_target;
      int was_dragging = is_dragging;

      drag_source = -1;
      drag_target = -1;
      is_dragging = 0;

      if (was_dragging && src >= 0 && tgt >= 0)
      {
        /* tgt is the insertion point index, not a tab index */
        int dst = tgt > src ? tgt - 1 : tgt;

        if (dst != src)
        {
          int iup_src = fltkTabsIndexToPos(iup_handle, src);
          int iup_dst = fltkTabsIndexToPos(iup_handle, dst);

          auto reorder_cb = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "REORDER_CB"));
          int ret = IUP_DEFAULT;
          if (reorder_cb)
            ret = reorder_cb(iup_handle, iup_src, iup_dst);

          if (ret != IUP_IGNORE)
          {
            iupAttribSet(iup_handle, "_IUPTABS_REORDERING", "1");

            Fl_Widget* fl_child = child(src);
            Ihandle* src_child = fltkTabsChildFromPage(iup_handle, fl_child);

            insert(*fl_child, tgt);

            if (src_child)
            {
              int new_index = find(fl_child);
              Fl_Widget* ref_widget = (new_index + 1 < children()) ? child(new_index + 1) : nullptr;
              Ihandle* ref_child = ref_widget ? fltkTabsChildFromPage(iup_handle, ref_widget) : nullptr;

              IupReparent(src_child, iup_handle, ref_child);

              value(fl_child);
              prev_index = new_index;
            }

            iupAttribSet(iup_handle, "_IUPTABS_REORDERING", nullptr);
          }
        }
      }

      redraw();
      redraw_tabs();
      if (was_dragging)
        return 1;
    }

    int ret = Fl_Tabs::handle(event);

    if (event == FL_PUSH && drag_source < 0)
    {
      Fl_Widget* cur = value();
      if (cur)
      {
        int new_index = find(cur);
        if (new_index != prev_index && new_index >= 0 && new_index < children())
        {
          int new_pos = fltkTabsIndexToPos(iup_handle, new_index);
          int prev_pos = prev_index >= 0 ? fltkTabsIndexToPos(iup_handle, prev_index) : -1;

          Ihandle* child_ih = new_pos >= 0 ? IupGetChild(iup_handle, new_pos) : nullptr;
          Ihandle* prev_child = prev_pos >= 0 ? IupGetChild(iup_handle, prev_pos) : nullptr;

          auto cb = reinterpret_cast<IFnnn>(IupGetCallback(iup_handle, "TABCHANGE_CB"));
          if (cb)
            cb(iup_handle, child_ih, prev_child);
          else
          {
            auto cb2 = reinterpret_cast<IFnii>(IupGetCallback(iup_handle, "TABCHANGEPOS_CB"));
            if (cb2 && prev_pos >= 0)
              cb2(iup_handle, new_pos, prev_pos);
          }

          prev_index = new_index;
        }
      }
    }

    return ret;
  }
};

static int fltkTabsGetTabHeight(Ihandle* ih)
{
  int ch;
  iupdrvFontGetCharSize(ih, nullptr, &ch);
  int h = ch;

  int has_image = 0;
  for (Ihandle* child = ih->firstchild; child; child = child->brother)
  {
    int pos = IupGetChildPos(ih, child);
    if (iupAttribGetId(ih, "TABIMAGE", pos) || iupAttribGet(child, "TABIMAGE"))
    {
      has_image = 1;
      break;
    }
  }
  if (has_image)
  {
    int box_w = 0, box_h = 0;
    iupTabsGetImageBoxSize(ih, &box_w, &box_h);
    if (box_h > h) h = box_h;
  }

  return h + 8;
}

/****************************************************************************
 * Tab Size / Position
 ****************************************************************************/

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
  {
    iupdrvFontGetMultiLineStringSize(ih, tab_title, &w, &h);
    w += 16;
    h += 8;
  }
  else
  {
    iupdrvFontGetCharSize(ih, &w, &h);
    w = 40;
    h += 8;
  }

  if (tab_image)
  {
    void* img = iupImageGetImage(tab_image, ih, 0, nullptr);
    if (img)
    {
      auto* fl_img = static_cast<Fl_Image*>(img);
      int iw = fl_img->w();
      int ih_img = fl_img->h();
      iupTabsScaleImageSize(ih, iw, ih_img, &iw, &ih_img);
      w += iw + 4;
      if (ih_img + 8 > h)
        h = ih_img + 8;
    }
  }

  if (ih->data->show_close)
    w += FL_NORMAL_SIZE / 2 + 2;

  if (tab_width) *tab_width = w;
  if (tab_height) *tab_height = h;
}

/****************************************************************************
 * Tab Navigation
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return;

  int index = fltkTabsPosToIndex(ih, pos);
  if (index >= 0 && index < tabs->children())
  {
    tabs->value(tabs->child(index));
    tabs->prev_index = index;
    tabs->redraw();
  }
}

extern "C" IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return -1;

  Fl_Widget* cur = tabs->value();
  if (cur)
    return fltkTabsIndexToPos(ih, tabs->find(cur));

  return -1;
}

extern "C" IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int pos)
{
  (void)pos;
  return iupAttribGet(child, "_IUPFLTK_TAB_HIDDEN") ? 0 : 1;
}

/****************************************************************************
 * Attribute Handlers
 ****************************************************************************/

static int fltkTabsSetTabTitleAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (!child)
    return 0;

  iupAttribSetStr(child, "TABTITLE", value);

  auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(child, "_IUPTAB_CONTAINER"));
  if (page)
  {
    page->copy_label(value ? value : "");
    reinterpret_cast<IupFltkTabs*>(ih->handle)->redraw();
  }
  return 0;
}

static void fltkTabsStoreTabTip(Ihandle* child, const char* value)
{
  char* tip = value ? iupfltkEscapeSymbols(value) : nullptr;
  iupAttribSetStr(child, "_IUPFLTK_TABTIP", tip);
  free(tip);
}

static int fltkTabsSetTabTipAttrib(Ihandle* ih, int pos, const char* value)
{
  Ihandle* child = IupGetChild(ih, pos);
  if (child)
    fltkTabsStoreTabTip(child, value);
  return 1;
}

static void fltkTabsAssignTabImage(Ihandle* ih, Ihandle* child, Fl_Widget* page, Fl_Image* src)
{
  auto* prev = reinterpret_cast<Fl_Image*>(iupAttribGet(child, "_IUPFLTK_TABIMAGE_OWNED"));
  iupAttribSet(child, "_IUPFLTK_TABIMAGE_OWNED", nullptr);

  if (!src)
  {
    page->image(nullptr);
    delete prev;
    return;
  }

  int raw_w = src->w();
  int raw_h = src->h();
  int dst_w = raw_w, dst_h = raw_h;
  iupTabsScaleImageSize(ih, raw_w, raw_h, &dst_w, &dst_h);
  if (dst_w == raw_w && dst_h == raw_h)
  {
    page->image(src);
  }
  else
  {
    Fl_RGB_Scaling prev = Fl_Image::RGB_scaling();
    Fl_Image::RGB_scaling(FL_RGB_SCALING_BILINEAR);
    Fl_Image* scaled = src->copy(dst_w * src->data_w() / raw_w, dst_h * src->data_h() / raw_h);
    if (scaled)
      scaled->scale(dst_w, dst_h, 0, 1);
    Fl_Image::RGB_scaling(prev);
    page->image(scaled);
    iupAttribSet(child, "_IUPFLTK_TABIMAGE_OWNED", reinterpret_cast<char*>(scaled));
  }
  delete prev;
}

static int fltkTabsSetTabImageAttrib(Ihandle* ih, int pos, const char* value)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return 0;

  Ihandle* child = IupGetChild(ih, pos);
  if (!child) return 0;

  if (pos >= 0 && pos < tabs->children())
  {
    Fl_Widget* page = tabs->child(pos);
    if (value)
    {
      const char* bgcolor = iupBaseNativeParentGetBgColorAttrib(ih);
      auto* image = static_cast<Fl_Image*>(iupImageGetImage(value, ih, 0, bgcolor));
      if (image)
      {
        fltkTabsAssignTabImage(ih, child, page, image);
        tabs->tab_align(FL_ALIGN_IMAGE_NEXT_TO_TEXT);
      }
    }
    else
    {
      fltkTabsAssignTabImage(ih, child, page, nullptr);
    }
    tabs->redraw();
  }
  return 1;
}

static void fltkTabsShowTab(Ihandle* ih, Ihandle* child, int show)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return;

  auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(child, "_IUPTAB_PAGE"));
  if (!page) return;

  int hidden = iupAttribGet(child, "_IUPFLTK_TAB_HIDDEN") ? 1 : 0;
  int pos = IupGetChildPos(ih, child);

  if (!show && !hidden)
  {
    iupTabsCheckCurrentTab(ih, pos, 0);
    iupAttribSet(child, "_IUPFLTK_TAB_HIDDEN", "1");
    tabs->remove(page);
  }
  else if (show && hidden)
  {
    iupAttribSet(child, "_IUPFLTK_TAB_HIDDEN", nullptr);
    int index = fltkTabsPosToIndex(ih, pos);
    if (index < 0) index = tabs->children();
    tabs->insert(*page, index);
  }
  else
    return;

  Fl_Widget* cur = tabs->value();
  tabs->prev_index = cur ? tabs->find(cur) : -1;
  tabs->redraw();
  tabs->redrawTabsArea();
}

static void fltkTabsCloseCallback(Fl_Widget* w, void* data)
{
  (void)w;
  auto* child = static_cast<Ihandle*>(data);
  if (!child) return;

  if (Fl::callback_reason() != FL_REASON_CLOSED)
    return;

  Ihandle* ih = child->parent;
  if (!ih) return;

  int pos = IupGetChildPos(ih, child);

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "TABCLOSE_CB"));
  if (cb)
  {
    int ret = cb(ih, pos);
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_CONTINUE)
    {
      IupDetach(child);
      IupDestroy(child);
    }
    else if (ret == IUP_DEFAULT)
      fltkTabsShowTab(ih, child, 0);
  }
}

static void fltkTabsApplyShowClose(Ihandle* ih, IupFltkTabs* tabs, int pos, Ihandle* child, int show)
{
  if (pos < 0 || pos >= tabs->children())
    return;

  Fl_Widget* page = tabs->child(pos);
  if (show)
  {
    page->when(page->when() | FL_WHEN_CLOSED);
    page->callback(fltkTabsCloseCallback, reinterpret_cast<void*>(child));
  }
  else
  {
    page->when(page->when() & ~FL_WHEN_CLOSED);
  }
}

static int fltkTabsSetShowCloseAttrib(Ihandle* ih, int pos, const char* value)
{
  if (pos == IUP_INVALID_ID)
  {
    ih->data->show_close = iupStrBoolean(value);

    if (ih->handle)
    {
      auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
      for (int i = 0; i < tabs->children(); i++)
      {
        Ihandle* child = IupGetChild(ih, i);
        if (child)
          fltkTabsApplyShowClose(ih, tabs, i, child, ih->data->show_close);
      }
      tabs->redraw();
    }
    return 1;
  }

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return 0;

  Ihandle* child = IupGetChild(ih, pos);
  if (child)
    iupAttribSetStr(child, "SHOWCLOSE", value);

  fltkTabsApplyShowClose(ih, tabs, pos, child, iupStrBoolean(value));
  tabs->redraw();

  return 0;
}

static int fltkTabsSetTabVisibleAttrib(Ihandle* ih, int pos, const char* value)
{
  if (!ih->handle) return 0;

  Ihandle* child = IupGetChild(ih, pos);
  if (child)
    fltkTabsShowTab(ih, child, iupStrBoolean(value));
  return 0;
}

static int fltkTabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle) /* set only before mapping */
    return 0;

  if (iupStrEqualNoCase(value, "BOTTOM"))
    ih->data->type = ITABS_BOTTOM;
  else /* Fl_Tabs has no side tabs, LEFT and RIGHT fall back to TOP */
    ih->data->type = ITABS_TOP;

  return 0;
}

static int fltkTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');
  return 1;
}

static int fltkTabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (tabs)
  {
    tabs->selection_color(fl_rgb_color(r, g, b));
    tabs->redraw();
  }
  return 1;
}

static void fltkTabsUpdatePageLabelColor(Ihandle* ih, Ihandle* child)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(child, "_IUPTAB_PAGE"));
  unsigned char r, g, b;

  if (!tabs || !page)
    return;

  if (iupStrToRGB(iupAttribGet(child, "TABFORECOLOR"), &r, &g, &b))
    page->labelcolor(fl_rgb_color(r, g, b));
  else
    page->labelcolor(tabs->labelcolor());
  tabs->redrawTabsArea();
}

static int fltkTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (tabs)
  {
    tabs->labelcolor(fl_rgb_color(r, g, b));
    for (Ihandle* child = ih->firstchild; child; child = child->brother)
      fltkTabsUpdatePageLabelColor(ih, child);
    tabs->redraw();
  }
  return 1;
}

static int fltkTabsSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  int fl_font, fl_size;
  if (tabs && iupfltkGetFontFromString(value, &fl_font, &fl_size))
  {
    for (int i = 0; i < tabs->children(); i++)
    {
      tabs->child(i)->labelfont(static_cast<Fl_Font>(fl_font));
      tabs->child(i)->labelsize(static_cast<Fl_Fontsize>(fl_size));
    }
    tabs->redraw();
  }

  return 1;
}

static char* fltkTabsGetClientSizeAttrib(Ihandle* ih)
{
  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return nullptr;

  int tab_h = fltkTabsGetTabHeight(ih);
  int w = tabs->w() - 4;
  int h = tabs->h() - tab_h - 4;
  if (w < 0) w = 0;
  if (h < 0) h = 0;

  return iupStrReturnIntInt(w, h, 'x');
}

static char* fltkTabsGetClientOffsetAttrib(Ihandle* ih)
{
  int tab_h = fltkTabsGetTabHeight(ih);
  if (ih->data->type == ITABS_BOTTOM)
    return iupStrReturnIntInt(2, 2, 'x');
  return iupStrReturnIntInt(2, 2 + tab_h, 'x');
}

/****************************************************************************
 * Child Management
 ****************************************************************************/

static void* fltkTabsGetInnerNativeContainerHandleMethod(Ihandle* ih, Ihandle* child)
{
  Ihandle* parent = child;
  while (parent && parent->parent != ih)
    parent = parent->parent;

  if (parent)
  {
    auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(parent, "_IUPTAB_CONTAINER"));
    if (page)
      return reinterpret_cast<void*>(page);
  }

  return reinterpret_cast<void*>(ih->handle);
}

static void fltkTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  if (!iupAttribGetHandleName(child))
    iupAttribSetHandleName(child);

  if (ih->handle)
  {
    auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
    int pos = IupGetChildPos(ih, child);
    int tab_h = fltkTabsGetTabHeight(ih);
    Fl_Widget* current = tabs->value();

    tabs->begin();

    int page_y = (ih->data->type == ITABS_BOTTOM) ? (tabs->y() + 2) : (tabs->y() + tab_h + 2);
    auto* page = new Fl_Group(tabs->x() + 2, page_y,
                                  tabs->w() - 4, tabs->h() - tab_h - 4);
    page->end();
    page->box(FL_NO_BOX);
    page->resizable(nullptr);
    iupfltkSetTextLabel(page);

    char* tabtitle = iupAttribGet(child, "TABTITLE");
    if (!tabtitle)
    {
      tabtitle = iupAttribGetId(ih, "TABTITLE", pos);
      if (tabtitle)
        iupAttribSetStr(child, "TABTITLE", tabtitle);
    }

    if (!tabtitle)
      tabtitle = const_cast<char*>("     ");

    page->copy_label(tabtitle);

    int fl_font, fl_size;
    if (iupfltkGetFont(ih, &fl_font, &fl_size))
    {
      page->labelfont(static_cast<Fl_Font>(fl_font));
      page->labelsize(static_cast<Fl_Fontsize>(fl_size));
    }

    char* tabimage = iupAttribGet(child, "TABIMAGE");
    if (!tabimage)
      tabimage = iupAttribGetId(ih, "TABIMAGE", pos);
    if (tabimage)
    {
      const char* bgcolor = iupBaseNativeParentGetBgColorAttrib(ih);
      auto* img = static_cast<Fl_Image*>(iupImageGetImage(tabimage, ih, 0, bgcolor));
      if (img)
      {
        fltkTabsAssignTabImage(ih, child, page, img);
        tabs->tab_align(FL_ALIGN_IMAGE_NEXT_TO_TEXT);
      }
    }

    char* child_show_close = iupAttribGet(child, "SHOWCLOSE");
    int do_show_close = child_show_close ? iupStrBoolean(child_show_close) : ih->data->show_close;
    if (do_show_close)
    {
      page->when(page->when() | FL_WHEN_CLOSED);
      page->callback(fltkTabsCloseCallback, reinterpret_cast<void*>(child));
    }

    char* tabtip = iupAttribGet(child, "TABTIP");
    if (!tabtip)
      tabtip = iupAttribGetId(ih, "TABTIP", pos);
    fltkTabsStoreTabTip(child, tabtip);

    tabs->end();
    tabs->insert(*page, fltkTabsPosToIndex(ih, pos));

    iupAttribSet(child, "_IUPTAB_CONTAINER", reinterpret_cast<char*>(page));
    iupAttribSet(child, "_IUPTAB_PAGE", reinterpret_cast<char*>(page));

    iupTabsGetTabForeColor(ih, child, pos);
    fltkTabsUpdatePageLabelColor(ih, child);

    if (current)
    {
      tabs->value(current);
      tabs->prev_index = tabs->find(current);
      page->hide();
    }
    else
    {
      tabs->value(page);
      tabs->prev_index = tabs->find(page);
    }
  }
}

static void fltkTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING"))
    return;

  if (ih->handle)
  {
    auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
    auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(child, "_IUPTAB_CONTAINER"));
    bool was_current = page && tabs->value() == page;

    if (page)
    {
      page->image(nullptr);
      tabs->remove(page);
      delete page;
    }

    {
      auto* owned = reinterpret_cast<Fl_Image*>(iupAttribGet(child, "_IUPFLTK_TABIMAGE_OWNED"));
      delete owned;
      iupAttribSet(child, "_IUPFLTK_TABIMAGE_OWNED", nullptr);
    }

    iupAttribSet(child, "_IUPTAB_CONTAINER", nullptr);
    iupAttribSet(child, "_IUPTAB_PAGE", nullptr);

    if (was_current && tabs->children() > 0)
      iupTabsSelectNearestTab(ih, pos);

    tabs->clampTabOffset();
    tabs->redraw();
  }
}

/****************************************************************************
 * Layout
 ****************************************************************************/

static void fltkTabsLayoutUpdateMethod(Ihandle* ih)
{
  iupTabsUpdateEmptyVisible(ih);
  iupdrvBaseLayoutUpdateMethod(ih);

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (!tabs) return;

  tabs->handle_overflow(ih->currentwidth < ih->naturalwidth ? Fl_Tabs::OVERFLOW_PULLDOWN : Fl_Tabs::OVERFLOW_COMPRESS);
  tabs->clampTabOffset();

  int tab_h = fltkTabsGetTabHeight(ih);
  int page_x = tabs->x() + 2;
  int page_y = (ih->data->type == ITABS_BOTTOM) ? (tabs->y() + 2) : (tabs->y() + tab_h + 2);
  int page_w = tabs->w() - 4;
  int page_h = tabs->h() - tab_h - 4;
  if (page_w < 1) page_w = 1;
  if (page_h < 1) page_h = 1;

  for (int i = 0; i < tabs->children(); i++)
  {
    Fl_Widget* page = tabs->child(i);
    page->resize(page_x, page_y, page_w, page_h);
  }
}

/****************************************************************************
 * Map / UnMap
 ****************************************************************************/

static int fltkTabsMapMethod(Ihandle* ih)
{
  auto* tabs = new IupFltkTabs(0, 0, 10, 10, ih);
  tabs->end();

  ih->handle = reinterpret_cast<InativeHandle*>(tabs);

  iupfltkAddToParent(ih);

  if (ih->firstchild)
  {
    Ihandle* child;
    auto* current_child = reinterpret_cast<Ihandle*>(iupAttribGet(ih, "_IUPTABS_VALUE_HANDLE"));

    for (child = ih->firstchild; child; child = child->brother)
      fltkTabsChildAddedMethod(ih, child);

    if (current_child)
    {
      int pos = IupGetChildPos(ih, current_child);
      if (pos >= 0)
        iupdrvTabsSetCurrentTab(ih, pos);

      iupAttribSet(ih, "_IUPTABS_VALUE_HANDLE", nullptr);
    }
    else
    {
      iupdrvTabsSetCurrentTab(ih, 0);
    }
  }

  return IUP_NOERROR;
}

static void fltkTabsUnMapMethod(Ihandle* ih)
{
  for (Ihandle* child = ih->firstchild; child; child = child->brother)
  {
    auto* owned = reinterpret_cast<Fl_Image*>(iupAttribGet(child, "_IUPFLTK_TABIMAGE_OWNED"));
    if (owned)
    {
      auto* page = reinterpret_cast<Fl_Widget*>(iupAttribGet(child, "_IUPTAB_PAGE"));
      if (page) page->image(nullptr);
      delete owned;
      iupAttribSet(child, "_IUPFLTK_TABIMAGE_OWNED", nullptr);
    }

    if (iupAttribGet(child, "_IUPFLTK_TAB_HIDDEN"))
    {
      auto* page = reinterpret_cast<Fl_Group*>(iupAttribGet(child, "_IUPTAB_PAGE"));
      if (page)
      {
        page->image(nullptr);
        delete page;
      }
      iupAttribSet(child, "_IUPTAB_PAGE", nullptr);
      iupAttribSet(child, "_IUPTAB_CONTAINER", nullptr);
    }
  }

  auto* tabs = reinterpret_cast<IupFltkTabs*>(ih->handle);
  if (tabs)
  {
    delete tabs;
    ih->handle = nullptr;
  }
}

/****************************************************************************
 * Class Registration
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  Ihandle* child = IupGetChild(ih, pos);
  (void)color;
  if (child)
    fltkTabsUpdatePageLabelColor(ih, child);
}

extern "C" IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  ic->Map = fltkTabsMapMethod;
  ic->UnMap = fltkTabsUnMapMethod;
  ic->LayoutUpdate = fltkTabsLayoutUpdateMethod;
  ic->ChildAdded = fltkTabsChildAddedMethod;
  ic->ChildRemoved = fltkTabsChildRemovedMethod;
  ic->GetInnerNativeContainerHandle = fltkTabsGetInnerNativeContainerHandleMethod;

  iupClassRegisterCallback(ic, "TABCHANGE_CB", "nn");
  iupClassRegisterCallback(ic, "TABCHANGEPOS_CB", "ii");
  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");

  iupClassRegisterAttribute(ic, "FONT", nullptr, fltkTabsSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, fltkTabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, fltkTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, fltkTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, static_cast<IattribSetIdFunc>(fltkTabsSetTabTitleAttrib), IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, static_cast<IattribSetIdFunc>(fltkTabsSetTabVisibleAttrib), IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", nullptr, static_cast<IattribSetIdFunc>(fltkTabsSetTabImageAttrib), IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTIP", nullptr, static_cast<IattribSetIdFunc>(fltkTabsSetTabTipAttrib), IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "SHOWCLOSE", nullptr, static_cast<IattribSetIdFunc>(fltkTabsSetShowCloseAttrib), IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "MULTILINE", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABORIENTATION", iupTabsGetTabOrientationAttrib, nullptr, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, fltkTabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CLIENTSIZE", fltkTabsGetClientSizeAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIENTOFFSET", fltkTabsGetClientOffsetAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
}
