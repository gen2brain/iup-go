/** \file
 * \brief Haiku Tabs Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstddef>
#include <cmath>

#include <AffineTransform.h>
#include <Bitmap.h>
#include <CardLayout.h>
#include <ControlLook.h>
#include <List.h>
#include <Rect.h>
#include <TabView.h>
#include <Layout.h>
#include <LayoutItem.h>
#include <View.h>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_class.h"
#include "iup_classbase.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_key.h"
#include "iup_tabs.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_image.h"
}

#include "iuphaiku_drv.h"


class IupHaikuTab : public BTab
{
public:
  static constexpr int kIconPad   = 4;
  static constexpr int kClosePad  = 4;
  static constexpr int kCloseSize = 12;

  IupHaikuTab() : fIcon(nullptr), fIconW(0), fIconH(0), fPadH(0), fShowClose(false), fCloseHot(false), fHasFgColor(false) {}

  /* bm is a weak ref into the IUP image cache */
  void SetIcon(BBitmap* bm, int draw_w, int draw_h)
  {
    fIcon = bm;
    if (bm && (draw_w <= 0 || draw_h <= 0))
    {
      draw_w = static_cast<int>(bm->Bounds().Width() + 1);
      draw_h = static_cast<int>(bm->Bounds().Height() + 1);
    }
    fIconW = bm ? draw_w : 0;
    fIconH = bm ? draw_h : 0;
  }
  void SetShowClose(bool v) { fShowClose = v; }
  bool ShowClose() const { return fShowClose; }
  void SetCloseHot(bool v) { fCloseHot = v; }
  void SetFgColor(bool has, rgb_color c) { fHasFgColor = has; fFgColor = c; }
  float IconWidth() const { return fIcon ? static_cast<float>(fIconW) : 0.0f; }
  float IconHeight() const { return fIcon ? static_cast<float>(fIconH) : 0.0f; }
  void SetPadding(int horiz) { fPadH = horiz; }
  float ExtraWidth() const
  {
    float extra = static_cast<float>(2 * fPadH);
    if (fIcon)      extra += IconWidth() + kIconPad;
    if (fShowClose) extra += kCloseSize + kClosePad;
    return extra;
  }

  BRect IconRect(BRect frame) const
  {
    if (!fIcon) return {};
    float spacing = be_control_look ? be_control_look->DefaultLabelSpacing() : 4.0f;
    auto iw = static_cast<float>(fIconW);
    auto ih = static_cast<float>(fIconH);
    float cy = frame.top + (frame.Height() - ih) / 2.0f;
    float cx = frame.left + spacing + fPadH;
    return {cx, cy, cx + iw - 1, cy + ih - 1};
  }

  BRect CloseRect(BRect frame) const
  {
    if (!fShowClose) return {};
    float spacing = be_control_look ? be_control_look->DefaultLabelSpacing() : 4.0f;
    float cy = frame.top + (frame.Height() - kCloseSize) / 2.0f;
    float cx = frame.right - spacing - fPadH - kCloseSize + 1;
    return {cx, cy, cx + kCloseSize - 1, cy + kCloseSize - 1};
  }

  void DrawLabel(BView* owner, BRect frame) override
  {
    auto* tv = dynamic_cast<BTabView*>(owner);
    BTabView::tab_side side = tv ? tv->TabSide() : BTabView::kTopSide;
    bool horizontal = (side == BTabView::kTopSide || side == BTabView::kBottomSide);

    if (!fHasFgColor && (!horizontal || (!fIcon && !fShowClose)))
    {
      BTab::DrawLabel(owner, frame);
      return;
    }

    rgb_color base = iuphaikuColor(B_PANEL_BACKGROUND_COLOR);
    rgb_color textcolor = fHasFgColor ? fFgColor : iuphaikuColor(B_PANEL_TEXT_COLOR);
    uint32 flags = IsEnabled() ? 0 : BControlLook::B_DISABLED;
    BAlignment center(B_ALIGN_HORIZONTAL_CENTER, B_ALIGN_VERTICAL_CENTER);

    if (!horizontal)
    {
      float rotation = (side == BTabView::kLeftSide) ? 270.0f : 90.0f;
      BPoint pivot(frame.left + frame.Width() / 2, frame.top + frame.Height() / 2);
      BRect orig(frame);
      frame.top = pivot.y - orig.Width() / 2;
      frame.bottom = pivot.y + orig.Width() / 2;
      frame.left = pivot.x - orig.Height() / 2;
      frame.right = pivot.x + orig.Height() / 2;

      BAffineTransform transform;
      transform.RotateBy(pivot, rotation * M_PI / 180.0f);
      owner->SetTransform(transform);
      be_control_look->DrawLabel(owner, Label(), frame, frame, base, flags, center, &textcolor);
      owner->SetTransform(BAffineTransform());
      return;
    }

    BRect icon = IconRect(frame);
    BRect close = CloseRect(frame);

    BRect label = frame;
    if (fIcon)    label.left  = icon.right + kIconPad;
    if (fShowClose) label.right = close.left - kClosePad;

    if (fIcon)
    {
      owner->SetDrawingMode(B_OP_ALPHA);
      owner->DrawBitmap(fIcon, fIcon->Bounds(), icon, B_FILTER_BITMAP_BILINEAR);
      owner->SetDrawingMode(B_OP_COPY);
    }

    if (be_control_look)
      be_control_look->DrawLabel(owner, Label(), label, label, base, flags, center, &textcolor);

    if (fShowClose)
    {
      rgb_color cross = textcolor;
      if (fCloseHot)
      {
        owner->SetHighColor(tint_color(base, B_DARKEN_2_TINT));
        owner->FillRect(close);
        cross = iuphaikuColor(B_DOCUMENT_BACKGROUND_COLOR);
      }
      owner->SetHighColor(cross);
      float inset = 3.0f;
      owner->StrokeLine(BPoint(close.left + inset,  close.top + inset),
                        BPoint(close.right - inset, close.bottom - inset));
      owner->StrokeLine(BPoint(close.left + inset,  close.bottom - inset),
                        BPoint(close.right - inset, close.top + inset));
    }
  }

private:
  BBitmap* fIcon;
  int fIconW;
  int fIconH;
  int fPadH;
  bool fShowClose;
  bool fCloseHot;
  bool fHasFgColor;
  rgb_color fFgColor;
};


class IupHaikuTabView : public BTabView
{
public:
  explicit IupHaikuTabView(Ihandle* ih)
    : BTabView(BRect(0, 0, 0, 0), "iup_tabs", B_WIDTH_FROM_LABEL),
      fIhandle(ih), fHotCloseTab(-1), fHotTipTab(-1),
      fDragSource(-1), fDragTarget(-1), fDragging(false),
      fSuppressSelectCallbacks(false)
  {
  }

  void MakeFocus(bool focus = true) override
  {
    BTabView::MakeFocus(focus);
    if (fIhandle) iuphaikuFocusInOutEvent(fIhandle, focus ? 1 : 0);
  }

  BTab* RemoveTab(int32 index) override
  {
    BLayout* layout = ContainerView() ? ContainerView()->GetLayout() : nullptr;
    BLayoutItem* item = layout ? layout->ItemAt(index) : nullptr;
    BTab* tab = BTabView::RemoveTab(index);
    if (tab)
      delete item;
    ScrollToTab(Selection());
    return tab;
  }

  /* BTabView indices skip hidden tabs; convert to IUP child positions. */
  int IupPosFromBTab(int bp) const
  {
    if (!fIhandle || bp < 0) return -1;
    int seen = 0, i = 0;
    for (Ihandle* c = fIhandle->firstchild; c; c = c->brother, i++)
    {
      if (iupAttribGet(c, "_IUPHAIKU_HIDDEN_TAB")) continue;
      if (seen == bp) return i;
      seen++;
    }
    return -1;
  }

  void Select(int32 tab) override
  {
    int32 prev = Selection();
    /* Freshly-attached pages keep their initial (0,0,0,0) frame; pre-size them. */
    BTab* btab = TabAt(tab);
    if (btab && btab->View() && ContainerView())
    {
      BRect cb = ContainerView()->Bounds();
      btab->View()->MoveTo(0, 0);
      btab->View()->ResizeTo(cb.Width(), cb.Height());
    }

    BTabView::Select(tab);
    ScrollToTab(Selection());
    if (fSuppressSelectCallbacks) return;
    if (!fIhandle || prev == tab || prev < 0) return;

    int iup_new = IupPosFromBTab(tab);
    int iup_old = IupPosFromBTab(prev);

    auto cb = reinterpret_cast<IFnnn>(IupGetCallback(fIhandle, "TABCHANGE_CB"));
    if (cb)
    {
      Ihandle* new_child = (iup_new >= 0) ? IupGetChild(fIhandle, iup_new) : nullptr;
      Ihandle* old_child = (iup_old >= 0) ? IupGetChild(fIhandle, iup_old) : nullptr;
      cb(fIhandle, new_child, old_child);
    }
    auto cb2 = reinterpret_cast<IFnii>(IupGetCallback(fIhandle, "TABCHANGEPOS_CB"));
    if (cb2) cb2(fIhandle, iup_new, iup_old);
  }

  /* Close-box hit-test runs before BTabView's tab-switch lookup. */
  void MouseDown(BPoint where) override
  {
    if (fIhandle && !iupdrvIsActive(fIhandle)) return;

    if (IsOverflowing() && ArrowsRect().Contains(where))
    {
      float step = (Bounds().right - kArrowsWidth) / 2.0f;
      ScrollTabsBy(where.x < ArrowsRect().left + kArrowsWidth / 2.0f ? step : -step);
      return;
    }

    BPoint mouse_pt;
    uint32 buttons = 0;
    GetMouse(&mouse_pt, &buttons, false);
    if ((buttons & B_SECONDARY_MOUSE_BUTTON) && fIhandle && iupObjectCheck(fIhandle))
    {
      IFni cb = reinterpret_cast<IFni>(IupGetCallback(fIhandle, "RIGHTCLICK_CB"));
      if (cb)
      {
        for (int32 i = 0; i < CountTabs(); i++)
        {
          if (TabFrame(i).Contains(where))
          {
            int iup_pos = IupPosFromBTab(i);
            if (iup_pos >= 0)
              cb(fIhandle, iup_pos);
            break;
          }
        }
      }
      return;
    }

    int btab_idx = HitCloseAt(where);
    if (btab_idx >= 0 && fIhandle && iupObjectCheck(fIhandle))
    {
      int iup_pos = IupPosFromBTab(btab_idx);
      if (iup_pos < 0) return;
      IFni cb = reinterpret_cast<IFni>(IupGetCallback(fIhandle, "TABCLOSE_CB"));
      int ret = cb ? cb(fIhandle, iup_pos) : IUP_DEFAULT;
      if (ret == IUP_IGNORE) return;

      Ihandle* child = IupGetChild(fIhandle, iup_pos);
      if (ret == IUP_CONTINUE && child) IupDestroy(child);
      else if (child) IupSetAttributeId(fIhandle, "TABVISIBLE", iup_pos, "NO");
      Invalidate();
      return;
    }

    if (fIhandle && iupAttribGetBoolean(fIhandle, "ALLOWREORDER"))
    {
      for (int32 i = 0; i < CountTabs(); i++)
      {
        if (TabFrame(i).Contains(where))
        {
          fDragSource = i;
          fDragTarget = i;
          fDragStart = where;
          fDragging = false;
          SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
          break;
        }
      }
    }

    BTabView::MouseDown(where);
  }

  void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override
  {
    int idx = HitCloseAt(where);
    if (idx != fHotCloseTab)
    {
      IupHaikuTab* old = (fHotCloseTab >= 0) ? dynamic_cast<IupHaikuTab*>(TabAt(fHotCloseTab)) : nullptr;
      if (old) { old->SetCloseHot(false); Invalidate(TabFrame(fHotCloseTab)); }
      IupHaikuTab* nw = (idx >= 0) ? dynamic_cast<IupHaikuTab*>(TabAt(idx)) : nullptr;
      if (nw)  { nw->SetCloseHot(true);  Invalidate(TabFrame(idx)); }
      fHotCloseTab = idx;
    }

    int tip_idx = -1;
    if (!(IsOverflowing() && ArrowsRect().Contains(where)))
    {
      for (int32 i = 0; i < CountTabs(); i++)
        if (TabFrame(i).Contains(where)) { tip_idx = i; break; }
    }
    if (tip_idx != fHotTipTab)
    {
      fHotTipTab = tip_idx;
      const char* tip = nullptr;
      if (tip_idx >= 0 && fIhandle)
      {
        int iup_pos = IupPosFromBTab(tip_idx);
        Ihandle* ch = (iup_pos >= 0) ? IupGetChild(fIhandle, iup_pos) : nullptr;
        if (ch) tip = iupAttribGet(ch, "TABTIP");
        if (!tip && iup_pos >= 0) tip = iupAttribGetId(fIhandle, "TABTIP", iup_pos);
      }
      SetToolTip(tip);
    }

    if (fDragSource >= 0)
    {
      float dx = where.x - fDragStart.x;
      float dy = where.y - fDragStart.y;
      if (!fDragging && (dx * dx + dy * dy) >= 25.0f) fDragging = true;
      if (fDragging)
      {
        int new_target = -1;
        for (int32 i = 0; i < CountTabs(); i++)
          if (TabFrame(i).Contains(where)) { new_target = i; break; }
        if (new_target >= 0 && new_target != fDragTarget)
        {
          fDragTarget = new_target;
          Invalidate();
        }
      }
    }

    BTabView::MouseMoved(where, transit, drag);
  }

  void MouseUp(BPoint where) override
  {
    int src = fDragSource, tgt = fDragTarget;
    bool was = fDragging;
    fDragSource = -1; fDragTarget = -1; fDragging = false;

    if (was && src >= 0 && tgt >= 0 && src != tgt)
      ReorderBTab(src, tgt);
    if (was) Invalidate();

    BTabView::MouseUp(where);
  }

  void Draw(BRect updateRect) override
  {
    BTabView::Draw(updateRect);
    if (fDragging && fDragTarget >= 0)
    {
      BRect t = TabFrame(fDragTarget);
      float x = (fDragSource < fDragTarget) ? t.right : t.left;
      SetHighColor(ui_color(B_CONTROL_HIGHLIGHT_COLOR));
      StrokeLine(BPoint(x, t.top), BPoint(x, t.bottom));
      StrokeLine(BPoint(x + 1, t.top), BPoint(x + 1, t.bottom));
    }
    if (IsOverflowing())
      DrawArrows();
  }

  void InsertBTab(BTab* tab, int index)
  {
    int prev_selection = static_cast<int>(Selection());
    bool had_tabs = CountTabs() > 0;
    fSuppressSelectCallbacks = true;

    BList tail;
    for (int n = CountTabs() - index; n > 0; --n)
    {
      BTab* t = RemoveTab(index);
      if (t) tail.AddItem(t);
    }
    AddTab(tab->View(), tab);
    for (int32 i = 0; i < tail.CountItems(); i++)
    {
      BTab* t = static_cast<BTab*>(tail.ItemAt(i));
      AddTab(t->View(), t);
    }

    if (had_tabs && prev_selection >= 0)
      Select(prev_selection >= index ? prev_selection + 1 : prev_selection);
    fSuppressSelectCallbacks = false;
  }

  void ReorderBTab(int src_btab_pos, int tgt_btab_pos)
  {
    if (!fIhandle || src_btab_pos == tgt_btab_pos) return;
    int iup_src = IupPosFromBTab(src_btab_pos);
    int iup_tgt = IupPosFromBTab(tgt_btab_pos);
    if (iup_src < 0 || iup_tgt < 0) return;

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(fIhandle, "REORDER_CB"));
    if (cb && cb(fIhandle, iup_src, iup_tgt) == IUP_IGNORE) return;

    Ihandle* dragged = IupGetChild(fIhandle, iup_src);
    if (!dragged) return;

    /* BTabView has no insert-at-pos; RemoveTab dragged + tail from tgt, append, restore tail.
     * tgt is the FINAL index of the moved tab. */
    int prev_selection = static_cast<int>(Selection());
    fSuppressSelectCallbacks = true;
    BTab* moving = RemoveTab(src_btab_pos);
    if (!moving) { fSuppressSelectCallbacks = false; return; }

    BList tail;
    for (int n = CountTabs() - tgt_btab_pos; n > 0; --n)
    {
      BTab* t = RemoveTab(tgt_btab_pos);
      if (t) tail.AddItem(t);
    }
    AddTab(moving->View(), moving);
    for (int32 i = 0; i < tail.CountItems(); i++)
    {
      BTab* t = static_cast<BTab*>(tail.ItemAt(i));
      AddTab(t->View(), t);
    }
    fSuppressSelectCallbacks = false;

    Ihandle* ref_child = (iup_src < iup_tgt)
                          ? IupGetChild(fIhandle, iup_tgt + 1)
                          : IupGetChild(fIhandle, iup_tgt);
    iupAttribSet(fIhandle, "_IUPTABS_REORDERING", "1");
    IupReparent(dragged, fIhandle, ref_child);
    iupAttribSet(fIhandle, "_IUPTABS_REORDERING", nullptr);

    int new_selection = prev_selection;
    if (prev_selection == src_btab_pos) new_selection = tgt_btab_pos;
    else if (src_btab_pos < tgt_btab_pos && prev_selection > src_btab_pos && prev_selection <= tgt_btab_pos) new_selection--;
    else if (src_btab_pos > tgt_btab_pos && prev_selection >= tgt_btab_pos && prev_selection < src_btab_pos) new_selection++;
    Select(new_selection);
  }

  int HitCloseAt(BPoint where) const
  {
    for (int32 i = 0; i < CountTabs(); i++)
    {
      auto* t = dynamic_cast<IupHaikuTab*>(TabAt(i));
      if (!t || !t->ShowClose()) continue;
      BRect tf = this->TabFrame(i);
      if (t->CloseRect(tf).Contains(where)) return i;
    }
    return -1;
  }

  BRect TabFrame(int32 index) const override
  {
    BRect r = RawTabFrame(index);
    if (IsHorizontalSide() && r.IsValid())
      r.OffsetBy(fScrollOffset, 0);
    return r;
  }

  /* Same as BTabView::TabFrame B_WIDTH_FROM_LABEL, plus per-tab icon+close extras. */
  BRect RawTabFrame(int32 index) const
  {
    if (index >= CountTabs() || index < 0) return {};
    const float pad = ceilf(be_control_look->DefaultLabelSpacing() * 3.3f);
    const float height = TabHeight();
    const float offset = 4.0f + iupdrvTabsExtraMargin();
    const BRect bounds(Bounds());
    tab_side side = TabSide();

    float x = 0.0f;
    for (int32 i = 0; i <= index; i++)
    {
      auto* t = dynamic_cast<IupHaikuTab*>(TabAt(i));
      float extra = t ? t->ExtraWidth() : 0.0f;
      float w = StringWidth(TabAt(i)->Label()) + pad + extra;
      if (i == index)
      {
        switch (side)
        {
          case kTopSide:    return {offset + x, 0.0f, offset + x + w, height};
          case kBottomSide: return {offset + x, bounds.bottom - height, offset + x + w, bounds.bottom};
          case kLeftSide:   return {0.0f, offset + x, height, offset + x + w};
          case kRightSide:  return {bounds.right - height, offset + x, bounds.right, offset + x + w};
        }
      }
      x += w;
    }
    return {};
  }

  bool IsHorizontalSide() const
  {
    return TabSide() == kTopSide || TabSide() == kBottomSide;
  }

  bool IsOverflowing() const
  {
    int32 count = CountTabs();
    return count > 0 && IsHorizontalSide() && RawTabFrame(count - 1).right > Bounds().right;
  }

  BRect ArrowsRect() const
  {
    BRect b = Bounds();
    float h = TabHeight();
    if (TabSide() == kBottomSide)
      return {b.right - kArrowsWidth, b.bottom - h, b.right, b.bottom};
    return {b.right - kArrowsWidth, 0.0f, b.right, h};
  }

  float MinScrollOffset() const
  {
    return (Bounds().right - kArrowsWidth) - RawTabFrame(CountTabs() - 1).right;
  }

  void ClampScroll()
  {
    if (!IsOverflowing())
    {
      fScrollOffset = 0.0f;
      return;
    }
    if (fScrollOffset < MinScrollOffset())
      fScrollOffset = MinScrollOffset();
    if (fScrollOffset > 0.0f)
      fScrollOffset = 0.0f;
  }

  void ScrollToTab(int32 index)
  {
    if (IsOverflowing() && index >= 0 && index < CountTabs())
    {
      BRect r = RawTabFrame(index);
      float first = RawTabFrame(0).left;
      float limit = Bounds().right - kArrowsWidth;
      if (r.left + fScrollOffset < first)
        fScrollOffset = first - r.left;
      else if (r.right + fScrollOffset > limit)
        fScrollOffset = limit - r.right;
    }
    ClampScroll();
    Invalidate();
  }

  void ScrollTabsBy(float delta)
  {
    fScrollOffset += delta;
    ClampScroll();
    Invalidate();
  }

  void DrawArrows()
  {
    BRect arrows = ArrowsRect();
    float mid = arrows.top + arrows.Height() / 2.0f;
    float lx = arrows.left + kArrowsWidth / 4.0f;
    float rx = arrows.right - kArrowsWidth / 4.0f;
    rgb_color text = ui_color(B_PANEL_TEXT_COLOR);
    rgb_color dim = tint_color(ui_color(B_PANEL_BACKGROUND_COLOR), B_DISABLED_LABEL_TINT);

    SetHighColor(ui_color(B_PANEL_BACKGROUND_COLOR));
    FillRect(arrows);

    SetHighColor(fScrollOffset < 0.0f ? text : dim);
    FillTriangle(BPoint(lx - 3.0f, mid), BPoint(lx + 3.0f, mid - 5.0f), BPoint(lx + 3.0f, mid + 5.0f));
    SetHighColor(fScrollOffset > MinScrollOffset() ? text : dim);
    FillTriangle(BPoint(rx + 3.0f, mid), BPoint(rx - 3.0f, mid - 5.0f), BPoint(rx - 3.0f, mid + 5.0f));
  }

  void FrameResized(float width, float height) override
  {
    BTabView::FrameResized(width, height);
    ScrollToTab(Selection());
  }

  void SetIhandle(Ihandle* ih) { fIhandle = ih; }
  void SetSuppressSelectCallbacks(bool suppress) { fSuppressSelectCallbacks = suppress; }

private:
  static constexpr float kArrowsWidth = 36.0f;
  float fScrollOffset = 0.0f;
  Ihandle* fIhandle;
  int fHotCloseTab;
  int fHotTipTab;
  int fDragSource;
  int fDragTarget;
  BPoint fDragStart;
  bool fDragging;
  bool fSuppressSelectCallbacks;
};


static BBitmap* haikuTabsResolveImage(Ihandle* ih, const char* name)
{
  if (!name) return nullptr;
  const char* bgcolor = iupBaseNativeParentGetBgColorAttrib(ih);
  return static_cast<BBitmap*>(iupImageGetImage(name, ih, 0, bgcolor));
}

static void haikuTabsAssignIcon(IupHaikuTab* tab, Ihandle* ih, BBitmap* bm)
{
  if (!bm)
  {
    tab->SetIcon(nullptr, 0, 0);
    return;
  }
  int raw_w = static_cast<int>(bm->Bounds().Width() + 1);
  int raw_h = static_cast<int>(bm->Bounds().Height() + 1);
  int dst_w = raw_w, dst_h = raw_h;
  iupTabsScaleImageSize(ih, raw_w, raw_h, &dst_w, &dst_h);
  tab->SetIcon(bm, dst_w, dst_h);
}

static int haikuTabsBTabIndex(Ihandle* ih, int pos)
{
  int btab_pos = 0, i = 0;
  for (Ihandle* c = ih->firstchild; c && i < pos; c = c->brother, i++)
    if (!iupAttribGet(c, "_IUPHAIKU_HIDDEN_TAB")) btab_pos++;
  return btab_pos;
}

static void haikuTabsSetTabLabel(Ihandle* ih, BTab* tab, int pos, const char* title)
{
  if (!title) title = "";
  iupKeySetMnemonic(ih, iupStrFindMnemonic(title), pos);
  char* str = iupStrProcessMnemonic(title, nullptr, 0);
  tab->SetLabel(str ? str : "");
  if (str && str != title) free(str);
}

static BTab* haikuTabsChildTab(Ihandle* ih, Ihandle* child)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs || !child) return nullptr;
  BTab* hidden = reinterpret_cast<BTab*>(iupAttribGet(child, "_IUPHAIKU_HIDDEN_TAB"));
  if (hidden) return hidden;
  return tabs->TabAt(haikuTabsBTabIndex(ih, IupGetChildPos(ih, child)));
}

/* Native BTabView strip height = font + 8; grow it to fit the tallest tab icon. */
static void haikuTabsUpdateStripHeight(Ihandle* ih)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return;
  font_height fh;
  tabs->GetFontHeight(&fh);
  float natural = ceilf(fh.ascent + fh.descent + fh.leading + 8.0f);
  float wanted = natural;
  int n = tabs->CountTabs();
  for (int i = 0; i < n; i++)
  {
    auto* t = dynamic_cast<IupHaikuTab*>(tabs->TabAt(i));
    if (!t) continue;
    float h = t->IconHeight() + 8.0f;
    if (h > wanted) wanted = h;
  }
  wanted += static_cast<float>(2 * ih->data->vert_padding);
  if (wanted != tabs->TabHeight())
    tabs->SetTabHeight(wanted);
}

static void haikuTabsApplyFgColor(Ihandle* child, IupHaikuTab* tab, const char* fgcolor)
{
  unsigned char r, g, b;
  bool has = iupStrToRGB(iupAttribGet(child, "TABFORECOLOR"), &r, &g, &b) || iupStrToRGB(fgcolor, &r, &g, &b);
  rgb_color color = { has ? r : static_cast<uint8>(0), has ? g : static_cast<uint8>(0), has ? b : static_cast<uint8>(0), 255 };
  tab->SetFgColor(has, color);
}

static void haikuTabsChildAddedMethod(Ihandle* ih, Ihandle* child)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING")) return;

  if (!iupAttribGetHandleName(child))
    iupAttribSetHandleName(child);

  if (!ih->handle) return;

  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  int pos = IupGetChildPos(ih, child);

  LooperLockGuard guard(tabs->Looper());

  auto* page = new BView(BRect(0, 0, 0, 0), "iup_tab_page", B_FOLLOW_ALL_SIDES, B_WILL_DRAW);
  page->SetViewColor(tabs->ViewColor());
  page->SetLowColor(tabs->ViewColor());
  page->SetHighColor(tabs->HighColor());

  auto* tab = new IupHaikuTab();
  tab->SetView(page);

  char* title = iupAttribGet(child, "TABTITLE");
  if (!title)
  {
    title = iupAttribGetId(ih, "TABTITLE", pos);
    if (title) iupAttribSetStr(child, "TABTITLE", title);
  }
  if (title) haikuTabsSetTabLabel(ih, tab, pos, title);

  char* image = iupAttribGetId(ih, "TABIMAGE", pos);
  if (!image) image = iupAttribGet(child, "TABIMAGE");
  if (image) haikuTabsAssignIcon(tab, ih, haikuTabsResolveImage(ih, image));

  if (ih->data->show_close) tab->SetShowClose(true);
  tab->SetPadding(ih->data->horiz_padding);

  iupTabsGetTabForeColor(ih, child, pos);
  haikuTabsApplyFgColor(child, tab, iupAttribGet(ih, "FGCOLOR"));

  tabs->InsertBTab(tab, haikuTabsBTabIndex(ih, pos));
  haikuTabsUpdateStripHeight(ih);

  iupAttribSet(child, "_IUPTAB_CONTAINER", reinterpret_cast<char*>(page));
}

static void haikuTabsChildRemovedMethod(Ihandle* ih, Ihandle* child, int pos)
{
  if (iupAttribGet(ih, "_IUPTABS_REORDERING")) return;
  if (!ih->handle) return;

  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  LooperLockGuard guard(tabs->Looper());

  /* Hidden via TABCLOSE_CB IUP_DEFAULT: BTab was RemoveTab'd, just delete the stash. */
  BTab* hidden = reinterpret_cast<BTab*>(iupAttribGet(child, "_IUPHAIKU_HIDDEN_TAB"));
  if (hidden)
  {
    delete hidden;
    iupAttribSet(child, "_IUPHAIKU_HIDDEN_TAB", nullptr);
    iupAttribSet(child, "_IUPTAB_CONTAINER", nullptr);
    return;
  }

  int btab_pos = haikuTabsBTabIndex(ih, pos);
  bool was_current = (tabs->Selection() == btab_pos);
  tabs->SetSuppressSelectCallbacks(true);
  BTab* tab = tabs->RemoveTab(btab_pos);
  tabs->SetSuppressSelectCallbacks(false);
  delete tab;

  if (was_current && tabs->CountTabs() > 0)
    iupTabsSelectNearestTab(ih, pos);

  iupAttribSet(child, "_IUPTAB_CONTAINER", nullptr);
}

static int haikuTabsMapMethod(Ihandle* ih)
{
  auto* tabs = new IupHaikuTabView(ih);
  ih->handle = reinterpret_cast<InativeHandle*>(tabs);
  iuphaikuAddToParent(ih);

  /* Keep every page attached so FOLLOW propagation works in unselected tabs. */
  if (tabs->ContainerView() && !tabs->ContainerView()->GetLayout())
    tabs->ContainerView()->SetLayout(new BCardLayout());

  BTabView::tab_side side;
  switch (ih->data->type)
  {
    case ITABS_BOTTOM: side = BTabView::kBottomSide; break;
    case ITABS_LEFT:   side = BTabView::kLeftSide;   break;
    case ITABS_RIGHT:  side = BTabView::kRightSide;  break;
    default:           side = BTabView::kTopSide;    break;
  }
  {
    LooperLockGuard guard(tabs->Looper());
    tabs->SetTabSide(side);
  }

  for (Ihandle* c = ih->firstchild; c; c = c->brother)
    haikuTabsChildAddedMethod(ih, c);

  return IUP_NOERROR;
}

static void haikuTabsUnMapMethod(Ihandle* ih)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (tabs) tabs->SetIhandle(nullptr);
  iupdrvBaseUnMapMethod(ih);
}

extern "C" IUP_SDK_API int iupdrvTabsExtraDecor(Ihandle* /*ih*/) { return 0; }
extern "C" IUP_SDK_API int iupdrvTabsExtraMargin(void) { return 0; }
extern "C" IUP_SDK_API int iupdrvTabsIsTabVisible(Ihandle* child, int /*pos*/)
{
  return iupAttribGet(child, "_IUPHAIKU_HIDDEN_TAB") ? 0 : 1;
}
extern "C" IUP_SDK_API int iupdrvTabsGetLineCountAttrib(Ihandle* /*ih*/) { return 1; }

extern "C" IUP_SDK_API void iupdrvTabsSetCurrentTab(Ihandle* ih, int pos)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return;

  Ihandle* child = IupGetChild(ih, pos);
  if (!child || iupAttribGet(child, "_IUPHAIKU_HIDDEN_TAB")) return;

  LooperLockGuard guard(tabs->Looper());
  tabs->SetSuppressSelectCallbacks(true);
  tabs->Select(haikuTabsBTabIndex(ih, pos));
  tabs->SetSuppressSelectCallbacks(false);
}

extern "C" IUP_SDK_API int iupdrvTabsGetCurrentTab(Ihandle* ih)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return -1;
  return tabs->IupPosFromBTab(tabs->Selection());
}

extern "C" IUP_SDK_API void iupdrvTabsGetTabSize(Ihandle* ih, const char* tab_title, const char* tab_image, int* tab_width, int* tab_height)
{
  int text_w = 0, text_h = 0;
  if (tab_title)
  {
    text_w = iupdrvFontGetStringWidth(ih, tab_title);
    iupdrvFontGetCharSize(ih, nullptr, &text_h);
  }
  if (tab_image)
  {
    int iw = 0, ih_ = 0;
    iupImageGetInfo(tab_image, &iw, &ih_, nullptr);
    iupTabsScaleImageSize(ih, iw, ih_, &iw, &ih_);
    text_w += iw + (tab_title ? IupHaikuTab::kIconPad : 0);
    if (ih_ > text_h) text_h = ih_;
  }
  if (ih->data->show_close)
    text_w += IupHaikuTab::kCloseSize + IupHaikuTab::kClosePad;

  float spacing = be_control_look->DefaultLabelSpacing();
  int long_pad = static_cast<int>(ceilf(spacing * 3.3f));    /* per-tab padding on the stack axis */
  int strip_pad = static_cast<int>(ceilf(spacing * 1.3f));   /* fTabHeight extra over the font   */

  int pad_w = 2 * ih->data->horiz_padding;
  int pad_h = 2 * ih->data->vert_padding;

  if (ih->data->type == ITABS_LEFT || ih->data->type == ITABS_RIGHT)
  {
    if (tab_width)  *tab_width  = text_h + strip_pad + pad_h;
    if (tab_height) *tab_height = text_w + long_pad + pad_w;
  }
  else
  {
    if (tab_width)  *tab_width  = text_w + long_pad + pad_w;
    if (tab_height) *tab_height = text_h + pad_h;
  }
}

static int haikuTabsSetTabTypeAttrib(Ihandle* ih, const char* value)
{
  if (ih->handle) return 0;  /* pre-Map only */
  if      (iupStrEqualNoCase(value, "BOTTOM")) { ih->data->type = ITABS_BOTTOM; ih->data->orientation = ITABS_HORIZONTAL; }
  else if (iupStrEqualNoCase(value, "LEFT"))   { ih->data->type = ITABS_LEFT;   ih->data->orientation = ITABS_VERTICAL; }
  else if (iupStrEqualNoCase(value, "RIGHT"))  { ih->data->type = ITABS_RIGHT;  ih->data->orientation = ITABS_VERTICAL; }
  else                                          { ih->data->type = ITABS_TOP;    ih->data->orientation = ITABS_HORIZONTAL; }
  return 0;
}

static int haikuTabsSetTabTitleAttribId(Ihandle* ih, int i, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return 1;
  LooperLockGuard guard(tabs->Looper());
  Ihandle* child = IupGetChild(ih, i);
  if (child) iupAttribSetStr(child, "TABTITLE", value);
  BTab* tab = haikuTabsChildTab(ih, child);
  if (tab) { haikuTabsSetTabLabel(ih, tab, i, value); tabs->Invalidate(); }
  return 1;
}

static int haikuTabsSetTabImageAttribId(Ihandle* ih, int i, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return 1;
  auto* tab = dynamic_cast<IupHaikuTab*>(haikuTabsChildTab(ih, IupGetChild(ih, i)));
  if (!tab) return 1;
  LooperLockGuard guard(tabs->Looper());
  haikuTabsAssignIcon(tab, ih, haikuTabsResolveImage(ih, value));
  haikuTabsUpdateStripHeight(ih);
  tabs->Invalidate();
  return 1;
}

static int haikuTabsSetTabVisibleAttribId(Ihandle* ih, int pos, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  Ihandle* child = IupGetChild(ih, pos);
  if (!tabs || !child) return 1;

  LooperLockGuard guard(tabs->Looper());
  BTab* hidden = reinterpret_cast<BTab*>(iupAttribGet(child, "_IUPHAIKU_HIDDEN_TAB"));
  if (iupStrBoolean(value))
  {
    if (!hidden) return 1;
    iupAttribSet(child, "_IUPHAIKU_HIDDEN_TAB", nullptr);
    tabs->InsertBTab(hidden, haikuTabsBTabIndex(ih, pos));
  }
  else
  {
    if (hidden) return 1;
    iupTabsCheckCurrentTab(ih, pos, 0);
    tabs->SetSuppressSelectCallbacks(true);
    BTab* tab = tabs->RemoveTab(haikuTabsBTabIndex(ih, pos));
    tabs->SetSuppressSelectCallbacks(false);
    if (tab) iupAttribSet(child, "_IUPHAIKU_HIDDEN_TAB", reinterpret_cast<char*>(tab));
  }
  tabs->Invalidate();
  return 1;
}

static int haikuTabsSetTabPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return 0;

  LooperLockGuard guard(tabs->Looper());
  for (Ihandle* c = ih->firstchild; c; c = c->brother)
    if (auto* t = dynamic_cast<IupHaikuTab*>(haikuTabsChildTab(ih, c)))
      t->SetPadding(ih->data->horiz_padding);
  haikuTabsUpdateStripHeight(ih);
  tabs->Invalidate();
  return 0;
}

static char* haikuTabsGetShowCloseAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->show_close);
}

static int haikuTabsSetShowCloseAttrib(Ihandle* ih, const char* value)
{
  int v = iupStrBoolean(value);
  ih->data->show_close = v ? 1 : 0;

  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return 0;
  LooperLockGuard guard(tabs->Looper());
  for (Ihandle* c = ih->firstchild; c; c = c->brother)
    if (auto* t = dynamic_cast<IupHaikuTab*>(haikuTabsChildTab(ih, c)))
      t->SetShowClose(v != 0);
  tabs->Invalidate();
  return 0;
}

static int haikuTabsSetBgColorAttrib(Ihandle* ih, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  unsigned char r, g, b;
  if (!tabs || !iupStrToRGB(value, &r, &g, &b)) return 1;

  rgb_color c = { r, g, b, 255 };
  LooperLockGuard guard(tabs->Looper());
  tabs->SetViewColor(c);
  tabs->SetLowColor(c);
  for (Ihandle* child = ih->firstchild; child; child = child->brother)
  {
    BTab* t = haikuTabsChildTab(ih, child);
    BView* page = t ? t->View() : nullptr;
    if (page)
    {
      page->SetViewColor(c);
      page->SetLowColor(c);
      page->SetHighColor(iuphaikuColor(B_PANEL_TEXT_COLOR));
      page->Invalidate();
    }
  }
  tabs->Invalidate();
  return 1;
}

static int haikuTabsSetFgColorAttrib(Ihandle* ih, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (!tabs) return 1;
  LooperLockGuard guard(tabs->Looper());
  for (Ihandle* c = ih->firstchild; c; c = c->brother)
    if (auto* t = dynamic_cast<IupHaikuTab*>(haikuTabsChildTab(ih, c)))
      haikuTabsApplyFgColor(c, t, value);
  tabs->Invalidate();
  return 1;
}

extern "C" IUP_SDK_API void iupdrvTabsSetTabForeColor(Ihandle* ih, int pos, const char* color)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  Ihandle* child = IupGetChild(ih, pos);
  (void)color;
  if (!tabs || !child) return;
  LooperLockGuard guard(tabs->Looper());
  if (auto* t = dynamic_cast<IupHaikuTab*>(haikuTabsChildTab(ih, child)))
    haikuTabsApplyFgColor(child, t, iupAttribGet(ih, "FGCOLOR"));
  tabs->Invalidate();
}

static int haikuTabsSetActiveAttrib(Ihandle* ih, const char* value)
{
  auto* tabs = reinterpret_cast<IupHaikuTabView*>(ih->handle);
  if (tabs)
  {
    LooperLockGuard guard(tabs->Looper());
    bool enable = iupStrBoolean(value);
    for (Ihandle* c = ih->firstchild; c; c = c->brother)
      if (BTab* t = haikuTabsChildTab(ih, c)) t->SetEnabled(enable);
  }
  return iupBaseSetActiveAttrib(ih, value);
}

extern "C" IUP_SDK_API void iupdrvTabsInitClass(Iclass* ic)
{
  ic->Map = haikuTabsMapMethod;
  ic->UnMap = haikuTabsUnMapMethod;
  ic->ChildAdded = haikuTabsChildAddedMethod;
  ic->ChildRemoved = haikuTabsChildRemovedMethod;

  iupClassRegisterReplaceAttribFunc(ic, "ACTIVE", iupBaseGetActiveAttrib, haikuTabsSetActiveAttrib);

  iupClassRegisterCallback(ic, "TABCLOSE_CB", "i");
  iupClassRegisterCallback(ic, "REORDER_CB", "ii");

  iupClassRegisterAttribute(ic, "FONT", nullptr, iupdrvSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, haikuTabsSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, haikuTabsSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "DLGFGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttributeId(ic, "TABTITLE", iupTabsGetTitleAttrib, haikuTabsSetTabTitleAttribId, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABIMAGE", nullptr, haikuTabsSetTabImageAttribId, IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABTIP", nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TABVISIBLE", iupTabsGetTabVisibleAttrib, haikuTabsSetTabVisibleAttribId, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABPADDING", iupTabsGetTabPaddingAttrib, haikuTabsSetTabPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABTYPE", iupTabsGetTabTypeAttrib, haikuTabsSetTabTypeAttrib, IUPAF_SAMEASSYSTEM, "TOP", IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  /* LEFT/RIGHT is always rotated (BeOS); TOP/BOTTOM is always horizontal. */
  iupClassRegisterAttribute(ic, "TABORIENTATION", iupTabsGetTabOrientationAttrib, nullptr, IUPAF_SAMEASSYSTEM, "HORIZONTAL", IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWREORDER", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MULTILINE", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHOWCLOSE", haikuTabsGetShowCloseAttrib, haikuTabsSetShowCloseAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
}
