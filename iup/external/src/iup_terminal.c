/** \file
 * \brief Terminal Control.
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"
#include "iupkey.h"

#include "iup_drvdraw.h"
#include "iup_draw.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_image.h"
#include "iup_drvfont.h"
#include "iup_stdcontrols.h"
#include "iup_register.h"

#include "iup_terminal.h"

#define ITERM_PTY_RATE 25
#define ITERM_PTY_CHUNK 16384
#define ITERM_PTY_MAXREAD (256*1024)
#define ITERM_MEASURE_RUN 100
#define ITERM_ARC_STEPS 8
#define ITERM_LINK_MAXLINES 16
#define ITERM_DEF_FGCOLOR "229 229 229"
#define ITERM_DEF_BGCOLOR "0 0 0"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

struct _IcontrolData
{
  iupCanvas canvas;  /* from IupCanvas (must reserve it) */

  Iterm term;
  int ch_w, ch_h;
  double ch_wf;
  int pad_x, pad_y;
  const char* input_source;
  unsigned int cursor_color, sel_bg, sel_fg;
  int view_offset;
  int has_focus;
  int blink_on;
  Ihandle* blink_timer;
  Ihandle* sync_timer;
  Ihandle* size_timer;
  int size_cols, size_rows;
  int size_cell_w, size_cell_h;
  Ihandle* paint_timer;
  int output_pending;
  int mouse_col, mouse_row;

  /* selection anchored to monotonic line ids so it survives scrolling */
  int sel_valid, sel_dragging, sel_mode;
  int sel_anchor_line, sel_anchor_col;
  int sel_start_line, sel_start_col;
  int sel_end_line, sel_end_col;
  int last_click_count;
  int drag_x, drag_y;

  int hover_valid, hover_vr, hover_col;
  unsigned int hover_link;
  int hover_l0, hover_c0, hover_l1, hover_c1;
  int link_click;

  unsigned int* find_pat;
  int find_len, find_case;

  char font_face[64];
  int font_size;

  ItermPty* pty;
  Ihandle* pty_timer;
  Ihandle* pty_watch;
  int pty_eof;
  unsigned int last_paint;
};

static int itermColX(Ihandle* ih, int col)
{
  return ih->data->pad_x + (int)(col * ih->data->ch_wf + 0.5);
}

#define ITERM_NOCOLOR 0xFFFFFFFF

static unsigned int itermPackColor(const char* value, unsigned int def)
{
  unsigned char r, g, b;
  if (value && iupStrToRGB(value, &r, &g, &b))
    return ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
  return def;
}

static void itermUpdateScrollbar(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  int total, pos;

  if (t->modes & ITERM_MODE_ALTSCREEN)
  {
    ih->data->view_offset = 0;
    total = t->rows;
    pos = 0;
  }
  else
  {
    total = t->sb_count + t->rows;
    if (ih->data->view_offset > t->sb_count)
      ih->data->view_offset = t->sb_count;
    pos = t->sb_count - ih->data->view_offset;
  }

  IupSetInt(ih, "YMIN", 0);
  IupSetInt(ih, "YMAX", total);
  IupSetInt(ih, "DY", t->rows);
  IupSetInt(ih, "LINEY", 1);
  IupSetInt(ih, "POSY", pos);
}

static void itermRedraw(Ihandle* ih)
{
  if (ih->handle && !(ih->data->term.modes & ITERM_MODE_SYNC))
    IupUpdate(ih);
}

static void itermCellColors(Ihandle* ih, ItermCell* cell, unsigned int* fg, unsigned int* bg)
{
  Iterm* t = &ih->data->term;
  unsigned int f = (cell->flags & ITERM_FL_FG_DEFAULT) ? t->def_fg : cell->fg;
  unsigned int b = (cell->flags & ITERM_FL_BG_DEFAULT) ? t->def_bg : cell->bg;

  if (cell->flags & ITERM_FL_INVERSE)
  {
    unsigned int tmp = f;
    f = b;
    b = tmp;
  }
  if (cell->flags & ITERM_FL_HIDDEN)
    f = b;
  if (cell->flags & ITERM_FL_DIM)
    f = ((f >> 1) & 0x7F7F7F);

  *fg = f;
  *bg = b;
}

static long itermDrawColor(unsigned int rgb)
{
  return iupDrawColor((unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8), (unsigned char)rgb, 255);
}

/* U+2500..U+257F arms: up, right, down, left; 1 light, 2 heavy, 3 double; 0 = drawn by shape */
#define ITERM_BOX(u, r, d, l) (unsigned char)(((u) << 6) | ((r) << 4) | ((d) << 2) | (l))
static const unsigned char iterm_box_arms[128] = {
  ITERM_BOX(0,1,0,1), ITERM_BOX(0,2,0,2), ITERM_BOX(1,0,1,0), ITERM_BOX(2,0,2,0),
  0, 0, 0, 0, 0, 0, 0, 0,
  ITERM_BOX(0,1,1,0), ITERM_BOX(0,2,1,0), ITERM_BOX(0,1,2,0), ITERM_BOX(0,2,2,0),
  ITERM_BOX(0,0,1,1), ITERM_BOX(0,0,1,2), ITERM_BOX(0,0,2,1), ITERM_BOX(0,0,2,2),
  ITERM_BOX(1,1,0,0), ITERM_BOX(1,2,0,0), ITERM_BOX(2,1,0,0), ITERM_BOX(2,2,0,0),
  ITERM_BOX(1,0,0,1), ITERM_BOX(1,0,0,2), ITERM_BOX(2,0,0,1), ITERM_BOX(2,0,0,2),
  ITERM_BOX(1,1,1,0), ITERM_BOX(1,2,1,0), ITERM_BOX(2,1,1,0), ITERM_BOX(1,1,2,0),
  ITERM_BOX(2,1,2,0), ITERM_BOX(2,2,1,0), ITERM_BOX(1,2,2,0), ITERM_BOX(2,2,2,0),
  ITERM_BOX(1,0,1,1), ITERM_BOX(1,0,1,2), ITERM_BOX(2,0,1,1), ITERM_BOX(1,0,2,1),
  ITERM_BOX(2,0,2,1), ITERM_BOX(2,0,1,2), ITERM_BOX(1,0,2,2), ITERM_BOX(2,0,2,2),
  ITERM_BOX(0,1,1,1), ITERM_BOX(0,1,1,2), ITERM_BOX(0,2,1,1), ITERM_BOX(0,2,1,2),
  ITERM_BOX(0,1,2,1), ITERM_BOX(0,1,2,2), ITERM_BOX(0,2,2,1), ITERM_BOX(0,2,2,2),
  ITERM_BOX(1,1,0,1), ITERM_BOX(1,1,0,2), ITERM_BOX(1,2,0,1), ITERM_BOX(1,2,0,2),
  ITERM_BOX(2,1,0,1), ITERM_BOX(2,1,0,2), ITERM_BOX(2,2,0,1), ITERM_BOX(2,2,0,2),
  ITERM_BOX(1,1,1,1), ITERM_BOX(1,1,1,2), ITERM_BOX(1,2,1,1), ITERM_BOX(1,2,1,2),
  ITERM_BOX(2,1,1,1), ITERM_BOX(1,1,2,1), ITERM_BOX(2,1,2,1), ITERM_BOX(2,1,1,2),
  ITERM_BOX(2,2,1,1), ITERM_BOX(1,1,2,2), ITERM_BOX(1,2,2,1), ITERM_BOX(2,2,1,2),
  ITERM_BOX(1,2,2,2), ITERM_BOX(2,1,2,2), ITERM_BOX(2,2,2,1), ITERM_BOX(2,2,2,2),
  0, 0, 0, 0,
  ITERM_BOX(0,3,0,3), ITERM_BOX(3,0,3,0), ITERM_BOX(0,3,1,0), ITERM_BOX(0,1,3,0),
  ITERM_BOX(0,3,3,0), ITERM_BOX(0,0,1,3), ITERM_BOX(0,0,3,1), ITERM_BOX(0,0,3,3),
  ITERM_BOX(1,3,0,0), ITERM_BOX(3,1,0,0), ITERM_BOX(3,3,0,0), ITERM_BOX(1,0,0,3),
  ITERM_BOX(3,0,0,1), ITERM_BOX(3,0,0,3), ITERM_BOX(1,3,1,0), ITERM_BOX(3,1,3,0),
  ITERM_BOX(3,3,3,0), ITERM_BOX(1,0,1,3), ITERM_BOX(3,0,3,1), ITERM_BOX(3,0,3,3),
  ITERM_BOX(0,3,1,3), ITERM_BOX(0,1,3,1), ITERM_BOX(0,3,3,3), ITERM_BOX(1,3,0,3),
  ITERM_BOX(3,1,0,1), ITERM_BOX(3,3,0,3), ITERM_BOX(1,3,1,3), ITERM_BOX(3,1,3,1),
  ITERM_BOX(3,3,3,3),
  0, 0, 0, 0, 0, 0, 0,
  ITERM_BOX(0,0,0,1), ITERM_BOX(1,0,0,0), ITERM_BOX(0,1,0,0), ITERM_BOX(0,0,1,0),
  ITERM_BOX(0,0,0,2), ITERM_BOX(2,0,0,0), ITERM_BOX(0,2,0,0), ITERM_BOX(0,0,2,0),
  ITERM_BOX(0,2,0,1), ITERM_BOX(1,0,2,0), ITERM_BOX(0,1,0,2), ITERM_BOX(2,0,1,0)
};

static int itermIsBoxChar(unsigned int cp)
{
  return cp >= 0x2500 && cp <= 0x259F;
}

static void itermBoxLine(IdrawCanvas* dc, int horiz, int a1, int a2, int p, int ww, long color)
{
  int p1 = p - ww / 2, p2 = p1 + ww - 1;
  if (a2 < a1)
    return;
  if (horiz)
    iupdrvDrawRectangle(dc, a1, p1, a2, p2, color, IUP_DRAW_FILL, 1);
  else
    iupdrvDrawRectangle(dc, p1, a1, p2, a2, color, IUP_DRAW_FILL, 1);
}

static void itermBoxArm(IdrawCanvas* dc, const int* arm, int i, int x, int y, int w, int h, int lw, long color)
{
  int horiz = (i == 1 || i == 3), pos = (i == 1 || i == 2);
  int self = arm[i], opp = arm[(i + 2) % 4];
  int s1 = arm[horiz ? 0 : 3], s2 = arm[horiz ? 2 : 1];
  int c = horiz ? x + w / 2 : y + h / 2;
  int cp = horiz ? y + h / 2 : x + w / 2;
  int first = horiz ? x : y, last = horiz ? x + w - 1 : y + h - 1;
  int d = lw, o, ww, k;

  if (self != 3)
  {
    int sw = self == 2 ? 2 * lw : lw;
    int maxw = (s1 == 2 || s2 == 2) ? 2 * lw : ((s1 == 1 || s2 == 1) ? lw : sw);

    if (opp)
      o = 0, ww = maxw;
    else if (s1 == 3 && s2 == 3)
      o = d, ww = lw;
    else if (s1 == 3 || s2 == 3)
      o = -d, ww = lw;
    else
      o = 0, ww = maxw;

    if (pos)
      itermBoxLine(dc, horiz, (c + o) - ww / 2, last, cp, sw, color);
    else
      itermBoxLine(dc, horiz, first, (c - o) - ww / 2 + ww - 1, cp, sw, color);
    return;
  }

  for (k = 0; k < 2; k++)
  {
    int s = k == 0 ? s1 : s2, t = k == 0 ? s2 : s1;
    int lp = cp + (k == 0 ? -d : d);

    if (s == 3)
      o = d, ww = lw;
    else if (s)
      o = 0, ww = s == 2 ? 2 * lw : lw;
    else if (t == 3)
      o = -d, ww = lw;
    else
      o = 0, ww = lw;

    if (pos)
      itermBoxLine(dc, horiz, (c + o) - ww / 2, last, lp, lw, color);
    else
      itermBoxLine(dc, horiz, first, (c - o) - ww / 2 + ww - 1, lp, lw, color);
  }
}

static unsigned int itermBlendColor(unsigned int fg, unsigned int bg, int num, int den)
{
  unsigned int r = (((fg >> 16) & 0xFF) * num + ((bg >> 16) & 0xFF) * (den - num)) / den;
  unsigned int g = (((fg >> 8) & 0xFF) * num + ((bg >> 8) & 0xFF) * (den - num)) / den;
  unsigned int b = ((fg & 0xFF) * num + (bg & 0xFF) * (den - num)) / den;
  return (r << 16) | (g << 8) | b;
}

static void itermDrawBoxChar(IdrawCanvas* dc, unsigned int cp, int x, int y, int w, int h, unsigned int fg, unsigned int bg)
{
  long color = itermDrawColor(fg);
  int lw = w / 8 > 0 ? w / 8 : 1;
  int x2 = x + w - 1, y2 = y + h - 1;
  int cx = x + w / 2, cy = y + h / 2;
  int i;

  if (cp >= 0x2580)
  {
    static const unsigned char quad[10] = { 4, 8, 1, 13, 9, 7, 11, 2, 6, 14 };
    int n;

    if (cp == 0x2580)
      iupdrvDrawRectangle(dc, x, y, x2, y + h / 2 - 1, color, IUP_DRAW_FILL, 1);
    else if (cp <= 0x2588)
    {
      n = (int)(cp - 0x2580);
      iupdrvDrawRectangle(dc, x, y2 - (h * n + 4) / 8 + 1, x2, y2, color, IUP_DRAW_FILL, 1);
    }
    else if (cp <= 0x258F)
    {
      n = 8 - (int)(cp - 0x2588);
      iupdrvDrawRectangle(dc, x, y, x2 - (w * (8 - n) + 4) / 8, y2, color, IUP_DRAW_FILL, 1);
    }
    else if (cp == 0x2590)
      iupdrvDrawRectangle(dc, x + w / 2, y, x2, y2, color, IUP_DRAW_FILL, 1);
    else if (cp <= 0x2593)
      iupdrvDrawRectangle(dc, x, y, x2, y2, itermDrawColor(itermBlendColor(fg, bg, (int)(cp - 0x2590), 4)), IUP_DRAW_FILL, 1);
    else if (cp == 0x2594)
      iupdrvDrawRectangle(dc, x, y, x2, y + (h + 4) / 8 - 1, color, IUP_DRAW_FILL, 1);
    else if (cp == 0x2595)
      iupdrvDrawRectangle(dc, x2 - (w + 4) / 8 + 1, y, x2, y2, color, IUP_DRAW_FILL, 1);
    else
    {
      int q = quad[cp - 0x2596];
      if (q & 1) iupdrvDrawRectangle(dc, x, y, x + w / 2 - 1, y + h / 2 - 1, color, IUP_DRAW_FILL, 1);
      if (q & 2) iupdrvDrawRectangle(dc, x + w / 2, y, x2, y + h / 2 - 1, color, IUP_DRAW_FILL, 1);
      if (q & 4) iupdrvDrawRectangle(dc, x, y + h / 2, x + w / 2 - 1, y2, color, IUP_DRAW_FILL, 1);
      if (q & 8) iupdrvDrawRectangle(dc, x + w / 2, y + h / 2, x2, y2, color, IUP_DRAW_FILL, 1);
    }
    return;
  }

  cp -= 0x2500;
  if (iterm_box_arms[cp])
  {
    int arm[4];
    arm[0] = (iterm_box_arms[cp] >> 6) & 3;
    arm[1] = (iterm_box_arms[cp] >> 4) & 3;
    arm[2] = (iterm_box_arms[cp] >> 2) & 3;
    arm[3] = iterm_box_arms[cp] & 3;
    for (i = 0; i < 4; i++)
    {
      if (arm[i])
        itermBoxArm(dc, arm, i, x, y, w, h, lw, color);
    }
  }
  else if ((cp >= 0x04 && cp <= 0x0B) || (cp >= 0x4C && cp <= 0x4F))
  {
    int n = cp >= 0x4C ? 2 : (cp <= 0x07 ? 3 : 4);
    int sub = cp >= 0x4C ? (int)(cp - 0x4C) : (int)(cp - (cp <= 0x07 ? 0x04 : 0x08));
    int horiz = sub < 2, ww = (sub & 1) ? 2 * lw : lw;
    int len = horiz ? w : h, first = horiz ? x : y;
    int gap = len / (2 * n) > 0 ? len / (2 * n) : 1;
    for (i = 0; i < n; i++)
      itermBoxLine(dc, horiz, first + i * len / n + gap / 2, first + (i + 1) * len / n - (gap - gap / 2) - 1,
                   horiz ? cy : cx, ww, color);
  }
  else if (cp >= 0x6D && cp <= 0x70)
  {
    int sx = (cp == 0x6D || cp == 0x70) ? 1 : -1;
    int sy = (cp == 0x6D || cp == 0x6E) ? 1 : -1;
    int lx = cx - lw / 2, ly = cy - lw / 2;
    int r = iupMAX(lw, iupMIN(w, h) / 2);
    int ox = sx > 0 ? lx : lx + lw, oy = sy > 0 ? ly : ly + lw;
    int ax = ox + sx * r, ay = oy + sy * r;
    int pts[2 * 2 * (ITERM_ARC_STEPS + 1)], n = 0;

    for (i = 0; i <= ITERM_ARC_STEPS; i++)
    {
      double t = (M_PI / 2) * i / ITERM_ARC_STEPS;
      pts[n++] = ax - sx * (int)floor(r * cos(t) + 0.5);
      pts[n++] = ay - sy * (int)floor(r * sin(t) + 0.5);
    }
    for (i = ITERM_ARC_STEPS; i >= 0; i--)
    {
      double t = (M_PI / 2) * i / ITERM_ARC_STEPS;
      pts[n++] = ax - sx * (int)floor((r - lw) * cos(t) + 0.5);
      pts[n++] = ay - sy * (int)floor((r - lw) * sin(t) + 0.5);
    }
    iupdrvDrawPolygon(dc, pts, n / 2, color, IUP_DRAW_FILL, 1);

    if (sx > 0)
      iupdrvDrawRectangle(dc, ax, ly, x2, ly + lw - 1, color, IUP_DRAW_FILL, 1);
    else
      iupdrvDrawRectangle(dc, x, ly, ax - 1, ly + lw - 1, color, IUP_DRAW_FILL, 1);
    if (sy > 0)
      iupdrvDrawRectangle(dc, lx, ay, lx + lw - 1, y2, color, IUP_DRAW_FILL, 1);
    else
      iupdrvDrawRectangle(dc, lx, y, lx + lw - 1, ay - 1, color, IUP_DRAW_FILL, 1);
  }
  else
  {
    if (cp == 0x71 || cp == 0x73)
      iupdrvDrawLine(dc, x2, y, x, y2, color, IUP_DRAW_STROKE, lw);
    if (cp == 0x72 || cp == 0x73)
      iupdrvDrawLine(dc, x, y, x2, y2, color, IUP_DRAW_STROKE, lw);
  }
}

#define ITERM_SEL_CHAR 0
#define ITERM_SEL_WORD 1
#define ITERM_SEL_LINE 2

/* monotonic id of the line shown at visible row vr */
static int itermVisibleLineId(Ihandle* ih, int vr)
{
  Iterm* t = &ih->data->term;
  int g = t->sb_count - ih->data->view_offset + vr;
  return t->sb_pushed - t->sb_count + g;
}

static ItermLine* itermLineById(Ihandle* ih, int line_id)
{
  Iterm* t = &ih->data->term;
  int rel = line_id - (t->sb_pushed - t->sb_count);
  if (rel < 0)
    return NULL;
  if (rel < t->sb_count)
    return iupTermScreenHistoryLine(t, rel);
  return iupTermScreenLine(t, rel - t->sb_count);
}

static int itermSelOrder(Ihandle* ih)
{
  if (ih->data->sel_start_line > ih->data->sel_end_line ||
      (ih->data->sel_start_line == ih->data->sel_end_line &&
       ih->data->sel_start_col > ih->data->sel_end_col))
    return 1;
  return 0;
}

static void itermSelBounds(Ihandle* ih, int* l0, int* c0, int* l1, int* c1)
{
  if (itermSelOrder(ih))
  {
    *l0 = ih->data->sel_end_line;   *c0 = ih->data->sel_end_col;
    *l1 = ih->data->sel_start_line; *c1 = ih->data->sel_start_col;
  }
  else
  {
    *l0 = ih->data->sel_start_line; *c0 = ih->data->sel_start_col;
    *l1 = ih->data->sel_end_line;   *c1 = ih->data->sel_end_col;
  }
}

static int itermInRange(int l0, int c0, int l1, int c1, int line_id, int col)
{
  if (line_id < l0 || line_id > l1)
    return 0;
  if (line_id == l0 && col < c0)
    return 0;
  if (line_id == l1 && col >= c1)
    return 0;
  return 1;
}

static int itermCellSelected(Ihandle* ih, int line_id, int col)
{
  int l0, c0, l1, c1;
  if (!ih->data->sel_valid)
    return 0;
  itermSelBounds(ih, &l0, &c0, &l1, &c1);
  return itermInRange(l0, c0, l1, c1, line_id, col);
}

static int itermIsWordChar(unsigned int cp)
{
  if (cp == 0)
    return 0;
  if (cp >= 0x80)
    return 1;
  return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') ||
         (cp >= 'a' && cp <= 'z') || cp == '_';
}

static void itermSelectWord(Ihandle* ih, int line_id, int col)
{
  ItermLine* line = itermLineById(ih, line_id);
  int a = col, b = col;
  if (!line || col >= line->ncells)
    return;
  if (!itermIsWordChar(line->cells[col].cp))
  {
    ih->data->sel_start_line = ih->data->sel_end_line = line_id;
    ih->data->sel_start_col = col;
    ih->data->sel_end_col = col + 1;
    return;
  }
  while (a > 0 && itermIsWordChar(line->cells[a - 1].cp)) a--;
  while (b + 1 < line->ncells && itermIsWordChar(line->cells[b + 1].cp)) b++;
  ih->data->sel_start_line = ih->data->sel_end_line = line_id;
  ih->data->sel_start_col = a;
  ih->data->sel_end_col = b + 1;
}

static void itermSelectLine(Ihandle* ih, int line_id)
{
  ih->data->sel_start_line = ih->data->sel_end_line = line_id;
  ih->data->sel_start_col = 0;
  ih->data->sel_end_col = ih->data->term.cols;
}

static char* itermSelectionText(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  int l0, c0, l1, c1, line_id;
  int cap, len = 0;
  char* out;

  if (!ih->data->sel_valid)
    return NULL;

  itermSelBounds(ih, &l0, &c0, &l1, &c1);
  cap = (l1 - l0 + 1) * (t->cols * ITERM_CELL_TEXT_MAX + 2) + 1;
  out = (char*)malloc(cap);
  if (!out)
    return NULL;

  for (line_id = l0; line_id <= l1; line_id++)
  {
    ItermLine* line = itermLineById(ih, line_id);
    int from = (line_id == l0) ? c0 : 0;
    int to = (line_id == l1) ? c1 : t->cols;
    int c, last = from - 1;

    if (!line)
      continue;
    if (to > line->ncells) to = line->ncells;

    for (c = from; c < to; c++)
      if (line->cells[c].cp != 0)
        last = c;

    for (c = from; c <= last; c++)
    {
      if (line->cells[c].flags & ITERM_FL_WIDECONT)
        continue;
      len += iupTermCellText(t, &line->cells[c], out + len);
    }

    if (line_id != l1 && !line->wrapped)
      out[len++] = '\n';
  }

  out[len] = 0;
  return out;
}

static void itermSetClipboard(Ihandle* ih, const char* text)
{
  Ihandle* clip;
  if (!text)
    return;
  clip = IupClipboard();
  if (!clip)
    return;
  IupSetStrAttribute(clip, "TEXT", text);
  IupDestroy(clip);
}

static char* itermGetClipboard(void)
{
  Ihandle* clip = IupClipboard();
  char* text;
  char* copy = NULL;
  if (!clip)
    return NULL;
  text = IupGetAttribute(clip, "TEXT");
  if (text)
    copy = iupStrDup(text);
  IupDestroy(clip);
  return copy;
}

static void itermCopySelection(Ihandle* ih)
{
  char* text = itermSelectionText(ih);
  if (text)
  {
    itermSetClipboard(ih, text);
    free(text);
  }
}

static ItermLine* itermVisibleLine(Ihandle* ih, int vr)
{
  Iterm* t = &ih->data->term;
  int g = t->sb_count - ih->data->view_offset + vr;
  if (g < t->sb_count)
    return iupTermScreenHistoryLine(t, g);
  return iupTermScreenLine(t, g - t->sb_count);
}

typedef struct _ItermTextChar
{
  unsigned int cp;
  int line_id, col, width;
} ItermTextChar;

typedef struct _ItermText
{
  ItermTextChar* chars;
  int count, alloc;
  int last_id;
} ItermText;

static int itermFirstLineId(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  if (t->modes & ITERM_MODE_ALTSCREEN)
    return t->sb_pushed;
  return t->sb_pushed - t->sb_count;
}

static int itermLastLineId(Ihandle* ih)
{
  return ih->data->term.sb_pushed + ih->data->term.rows - 1;
}

static int itermLogicalStart(Ihandle* ih, int line_id, int max_lines)
{
  int first = itermFirstLineId(ih);
  while (line_id > first && max_lines-- > 0)
  {
    ItermLine* prev = itermLineById(ih, line_id - 1);
    if (!prev || !prev->wrapped)
      break;
    line_id--;
  }
  return line_id;
}

static int itermTextAppend(ItermText* tx, unsigned int cp, int line_id, int col, int width)
{
  if (tx->count == tx->alloc)
  {
    int alloc = tx->alloc ? 2 * tx->alloc : 256;
    ItermTextChar* chars = (ItermTextChar*)realloc(tx->chars, alloc * sizeof(ItermTextChar));
    if (!chars)
      return 0;
    tx->chars = chars;
    tx->alloc = alloc;
  }
  tx->chars[tx->count].cp = cp;
  tx->chars[tx->count].line_id = line_id;
  tx->chars[tx->count].col = col;
  tx->chars[tx->count].width = width;
  tx->count++;
  return 1;
}

static void itermTextBuild(Ihandle* ih, ItermText* tx, int line_id, int max_lines)
{
  int last = itermLastLineId(ih);
  tx->count = 0;
  tx->last_id = line_id;
  for (;;)
  {
    ItermLine* line = itermLineById(ih, line_id);
    int c, n;
    if (!line)
      break;
    n = line->ncells;
    while (n > 0 && line->cells[n - 1].cp == 0)
      n--;
    for (c = 0; c < n; c++)
    {
      ItermCell* cell = &line->cells[c];
      if (cell->flags & ITERM_FL_WIDECONT)
        continue;
      if (!itermTextAppend(tx, cell->cp ? cell->cp : ' ', line_id, c, (cell->flags & ITERM_FL_WIDE) ? 2 : 1))
        return;
    }
    tx->last_id = line_id;
    if (!line->wrapped || line_id >= last || --max_lines <= 0)
      break;
    line_id++;
  }
}

static char* itermTextString(ItermText* tx, int from, int to)
{
  char* out = (char*)malloc((to - from) * 4 + 1);
  int i, len = 0;
  if (!out)
    return NULL;
  for (i = from; i < to; i++)
    len += iupTermUtf8Encode(tx->chars[i].cp, out + len);
  out[len] = 0;
  return out;
}

static unsigned int itermFoldCase(unsigned int cp)
{
  if (cp >= 'A' && cp <= 'Z')
    return cp + 32;
  if (cp < 0xC0)
    return cp;
  if (cp <= 0xDE)
    return cp == 0xD7 ? cp : cp + 32;
  if (cp >= 0x100 && cp <= 0x17F)
  {
    if (cp == 0x138 || cp == 0x149 || cp == 0x17F)
      return cp;
    if (cp == 0x178)
      return 0xFF;
    if ((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E))
      return (cp & 1) ? cp + 1 : cp;
    return cp | 1;
  }
  if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2)
    return cp + 32;
  if (cp >= 0x400 && cp <= 0x40F)
    return cp + 80;
  if (cp >= 0x410 && cp <= 0x42F)
    return cp + 32;
  return cp;
}

static int itermUtf8Decode(const char* str, unsigned int* out)
{
  const unsigned char* p = (const unsigned char*)str;
  int n = 0;
  while (*p)
  {
    unsigned int cp = *p++;
    int more = 0;
    if (cp >= 0xF0) { cp &= 0x07; more = 3; }
    else if (cp >= 0xE0) { cp &= 0x0F; more = 2; }
    else if (cp >= 0xC0) { cp &= 0x1F; more = 1; }
    while (more > 0 && (*p & 0xC0) == 0x80)
    {
      cp = (cp << 6) | (*p++ & 0x3F);
      more--;
    }
    out[n++] = cp;
  }
  return n;
}

static int itermTextMatch(ItermText* tx, int i, const unsigned int* pat, int n, int matchcase)
{
  int k;
  for (k = 0; k < n; k++)
  {
    unsigned int cp = tx->chars[i + k].cp;
    if (!matchcase)
      cp = itermFoldCase(cp);
    if (cp != pat[k])
      return 0;
  }
  return 1;
}

static unsigned char* itermFindMarks(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  int n = ih->data->find_len;
  int top, bottom, last, line_id;
  unsigned char* marks;
  ItermText tx;

  if (n <= 0)
    return NULL;
  marks = (unsigned char*)calloc((size_t)(t->rows * t->cols), 1);
  if (!marks)
    return NULL;

  top = itermVisibleLineId(ih, 0);
  bottom = top + t->rows - 1;
  last = itermLastLineId(ih);
  line_id = itermLogicalStart(ih, top, t->rows);

  memset(&tx, 0, sizeof(ItermText));
  while (line_id <= bottom && line_id <= last)
  {
    int i = 0;
    itermTextBuild(ih, &tx, line_id, bottom - line_id + 1 + t->rows);
    while (i + n <= tx.count)
    {
      int k;
      if (!itermTextMatch(&tx, i, ih->data->find_pat, n, ih->data->find_case))
      {
        i++;
        continue;
      }
      for (k = i; k < i + n; k++)
      {
        ItermTextChar* ch = &tx.chars[k];
        int w;
        if (ch->line_id < top || ch->line_id > bottom)
          continue;
        for (w = 0; w < ch->width && ch->col + w < t->cols; w++)
          marks[(ch->line_id - top) * t->cols + ch->col + w] = 1;
      }
      i += n;
    }
    line_id = tx.last_id + 1;
  }

  free(tx.chars);
  return marks;
}

static const char* iterm_url_schemes[] = { "https://", "http://", "ftp://", "file://", "mailto:" };

static int itermIsUrlChar(unsigned int cp)
{
  if (cp >= 0x80)
    return 1;
  if (cp <= ' ' || cp == 0x7F)
    return 0;
  return strchr("\"'<>`", (int)cp) == NULL;
}

static int itermTextUrlEnd(ItermText* tx, int i)
{
  int s, k = 0, j, depth, m;

  for (s = 0; s < (int)(sizeof(iterm_url_schemes) / sizeof(iterm_url_schemes[0])); s++)
  {
    const char* scheme = iterm_url_schemes[s];
    for (k = 0; scheme[k]; k++)
    {
      if (i + k >= tx->count || itermFoldCase(tx->chars[i + k].cp) != (unsigned char)scheme[k])
        break;
    }
    if (!scheme[k])
      break;
  }
  if (s == (int)(sizeof(iterm_url_schemes) / sizeof(iterm_url_schemes[0])))
    return 0;

  j = i + k;
  while (j < tx->count && itermIsUrlChar(tx->chars[j].cp))
    j++;

  while (j > i + k)
  {
    unsigned int cp = tx->chars[j - 1].cp;
    if (cp == ')' || cp == ']')
    {
      unsigned int open = (cp == ')') ? '(' : '[';
      depth = 0;
      for (m = i + k; m < j; m++)
      {
        if (tx->chars[m].cp == open) depth++;
        else if (tx->chars[m].cp == cp) depth--;
      }
      if (depth >= 0)
        break;
    }
    else if (cp >= 0x80 || !strchr(".,;:!?", (int)cp))
      break;
    j--;
  }

  return j > i + k ? j : 0;
}

static char* itermLinkAt(Ihandle* ih, int line_id, int col, unsigned int* link, int* range)
{
  Iterm* t = &ih->data->term;
  ItermLine* line = itermLineById(ih, line_id);
  ItermText tx;
  char* uri = NULL;
  int i, pos = -1;

  if (!line || col < 0 || col >= line->ncells)
    return NULL;
  if ((line->cells[col].flags & ITERM_FL_WIDECONT) && col > 0)
    col--;

  if (line->cells[col].link)
  {
    const char* link_uri = iupTermLinkUri(t, line->cells[col].link);
    if (link_uri)
    {
      *link = line->cells[col].link;
      return iupStrDup(link_uri);
    }
  }

  if (!iupAttribGetBoolean(ih, "DETECTLINKS"))
    return NULL;

  memset(&tx, 0, sizeof(ItermText));
  itermTextBuild(ih, &tx, itermLogicalStart(ih, line_id, ITERM_LINK_MAXLINES), 2 * ITERM_LINK_MAXLINES + 1);
  for (i = 0; i < tx.count; i++)
  {
    if (tx.chars[i].line_id == line_id && tx.chars[i].col == col)
    {
      pos = i;
      break;
    }
  }

  i = 0;
  while (pos >= 0 && i <= pos)
  {
    int end = (i == 0 || !itermIsWordChar(tx.chars[i - 1].cp)) ? itermTextUrlEnd(&tx, i) : 0;
    if (!end)
    {
      i++;
      continue;
    }
    if (pos < end)
    {
      *link = 0;
      range[0] = tx.chars[i].line_id;
      range[1] = tx.chars[i].col;
      range[2] = tx.chars[end - 1].line_id;
      range[3] = tx.chars[end - 1].col + tx.chars[end - 1].width;
      uri = itermTextString(&tx, i, end);
      break;
    }
    i = end;
  }

  free(tx.chars);
  return uri;
}

static int itermCellHovered(Ihandle* ih, ItermCell* cell, int line_id, int col)
{
  if (!ih->data->hover_valid)
    return 0;
  if (ih->data->hover_link)
    return cell->link == ih->data->hover_link;
  if (!cell->cp && !(cell->flags & ITERM_FL_WIDECONT))
    return 0;
  return itermInRange(ih->data->hover_l0, ih->data->hover_c0, ih->data->hover_l1, ih->data->hover_c1, line_id, col);
}

static void itermCellDrawColors(Ihandle* ih, ItermCell* cell, int line_id, int c, const unsigned char* marks,
                                unsigned int hl, unsigned int* fg, unsigned int* bg)
{
  itermCellColors(ih, cell, fg, bg);
  if (itermCellSelected(ih, line_id, c))
  {
    if (ih->data->sel_bg != ITERM_NOCOLOR)
      *bg = ih->data->sel_bg;
    else
    {
      unsigned int sw = *fg; *fg = *bg; *bg = sw;
    }
    if (ih->data->sel_fg != ITERM_NOCOLOR)
      *fg = ih->data->sel_fg;
  }
  else if (marks && marks[c])
  {
    unsigned int lum = (299 * ((hl >> 16) & 0xFF) + 587 * ((hl >> 8) & 0xFF) + 114 * (hl & 0xFF)) / 1000;
    *bg = hl;
    *fg = lum > 128 ? 0x000000 : 0xFFFFFF;
  }
}

static void itermDrawDecorations(Ihandle* ih, IdrawCanvas* dc, ItermCell* cell, int x, int y, int w, unsigned int fg, int hover)
{
  int th = ih->data->ch_h / 16 > 1 ? ih->data->ch_h / 16 : 1;
  int yl = y + ih->data->ch_h - 1 - th;
  int style = (cell->flags & ITERM_FL_ULSTYLE) >> ITERM_FL_ULSTYLE_SHIFT;
  long color = itermDrawColor((cell->ul & ITERM_UL_COLOR_SET) ? (cell->ul & 0xFFFFFF) : fg);

  if (cell->flags & ITERM_FL_STRIKE)
  {
    int ys = y + (ih->data->ch_h * 11) / 20;
    iupdrvDrawRectangle(dc, x, ys, x + w - 1, ys + th - 1, itermDrawColor(fg), IUP_DRAW_FILL, 1);
  }

  if (!(cell->flags & ITERM_FL_UNDERLINE))
  {
    if (!hover)
      return;
    style = ITERM_UL_SINGLE;
    color = itermDrawColor(fg);
  }

  switch (style)
  {
  case ITERM_UL_DOUBLE:
    iupdrvDrawRectangle(dc, x, yl - 2 * th, x + w - 1, yl - th - 1, color, IUP_DRAW_FILL, 1);
    iupdrvDrawRectangle(dc, x, yl, x + w - 1, yl + th - 1, color, IUP_DRAW_FILL, 1);
    break;
  case ITERM_UL_DOTTED:
    iupdrvDrawLine(dc, x, yl, x + w - 1, yl, color, IUP_DRAW_STROKE_DOT, th);
    break;
  case ITERM_UL_DASHED:
    iupdrvDrawLine(dc, x, yl, x + w - 1, yl, color, IUP_DRAW_STROKE_DASH, th);
    break;
  case ITERM_UL_CURLY:
    {
      int amp = th + 1, step = ih->data->ch_w / 2 > 2 ? ih->data->ch_w / 2 : 2;
      int n = w / step + 2, i;
      int* points = (int*)malloc(2 * n * sizeof(int));
      if (!points)
        break;
      for (i = 0; i < n; i++)
      {
        points[2 * i] = x + i * step < x + w - 1 ? x + i * step : x + w - 1;
        points[2 * i + 1] = (i % 2) ? yl - amp : yl;
      }
      iupdrvDrawPolygon(dc, points, n, color, IUP_DRAW_STROKE, th);
      free(points);
    }
    break;
  default:
    iupdrvDrawRectangle(dc, x, yl, x + w - 1, yl + th - 1, color, IUP_DRAW_FILL, 1);
    break;
  }
}

static void itermRunFont(Ihandle* ih, unsigned short flags, char* font)
{
  sprintf(font, "%s, %s%s%d", ih->data->font_face,
          (flags & ITERM_FL_BOLD) ? "Bold " : "",
          (flags & ITERM_FL_ITALIC) ? "Italic " : "",
          ih->data->font_size);
}

static void itermDrawCursor(Ihandle* ih, IdrawCanvas* dc)
{
  Iterm* t = &ih->data->term;
  int vr, x, y;
  ItermLine* line;
  ItermCell* cell;
  unsigned int fg, bg;
  long color;

  if (!(t->modes & ITERM_MODE_CURSORVIS) || ih->data->view_offset != 0)
    return;

  vr = t->cy;
  x = itermColX(ih, t->cx);
  y = ih->data->pad_y + vr * ih->data->ch_h;

  line = iupTermScreenLine(t, t->cy);
  cell = &line->cells[t->cx];
  itermCellColors(ih, cell, &fg, &bg);
  if (ih->data->cursor_color != ITERM_NOCOLOR)
    color = itermDrawColor(ih->data->cursor_color);
  else
    color = itermDrawColor((cell->flags & ITERM_FL_FG_DEFAULT) ? t->def_fg : fg);

  if (!ih->data->has_focus)
  {
    iupdrvDrawRectangle(dc, x, y, itermColX(ih, t->cx + 1) - 1, y + ih->data->ch_h - 1,
                        color, IUP_DRAW_STROKE, 1);
    return;
  }

  if ((t->modes & ITERM_MODE_CURSORBLK) && !ih->data->blink_on)
    return;

  switch (t->cursor_style)
  {
  case ITERM_CURSOR_BAR:
    iupdrvDrawRectangle(dc, x, y, x + 1, y + ih->data->ch_h - 1, color, IUP_DRAW_FILL, 1);
    break;
  case ITERM_CURSOR_UNDERLINE:
    iupdrvDrawRectangle(dc, x, y + ih->data->ch_h - 2, itermColX(ih, t->cx + 1) - 1,
                        y + ih->data->ch_h - 1, color, IUP_DRAW_FILL, 1);
    break;
  default:
    {
      int w = itermColX(ih, t->cx + ((cell->flags & ITERM_FL_WIDE) ? 2 : 1)) - x;
      char text[ITERM_CELL_TEXT_MAX + 1], font[128];
      int len;
      iupdrvDrawRectangle(dc, x, y, x + w - 1, y + ih->data->ch_h - 1, color, IUP_DRAW_FILL, 1);
      if (cell->cp && !cell->combo && itermIsBoxChar(cell->cp))
        itermDrawBoxChar(dc, cell->cp, x, y, w, ih->data->ch_h, bg, fg);
      else if (cell->cp)
      {
        len = iupTermCellText(t, cell, text);
        text[len] = 0;
        itermRunFont(ih, cell->flags, font);
        iupdrvDrawText(dc, text, len, x, y, w, ih->data->ch_h,
                       itermDrawColor(bg), font, IUP_DRAW_LEFT, 0);
      }
      itermDrawDecorations(ih, dc, cell, x, y, w, bg, 0);
    }
    break;
  }
}

static void itermDrawCells(Ihandle* ih, IdrawCanvas* dc, char* text, unsigned char* marks, unsigned int hl, int pass)
{
  Iterm* t = &ih->data->term;
  char font[128];
  int vr;

  for (vr = 0; vr < t->rows; vr++)
  {
    ItermLine* line = itermVisibleLine(ih, vr);
    int line_id = itermVisibleLineId(ih, vr);
    int y = ih->data->pad_y + vr * ih->data->ch_h;
    int c = 0, ncells;
    unsigned char* row_marks = marks ? marks + vr * t->cols : NULL;

    if (!line)
      continue;
    ncells = line->ncells < t->cols ? line->ncells : t->cols;

    while (c < ncells)
    {
      ItermCell* cell = &line->cells[c];
      unsigned int fg, bg;
      unsigned short style = (unsigned short)(cell->flags & ITERM_FL_STYLEMASK);
      int start = c, len = 0, run_w, has_glyph = 0;
      int x = itermColX(ih, c);
      int solo = (cell->cp >= 0x80 || cell->combo);
      int hover = itermCellHovered(ih, cell, line_id, c);

      itermCellDrawColors(ih, cell, line_id, c, row_marks, hl, &fg, &bg);

      while (c < ncells)
      {
        ItermCell* rc = &line->cells[c];
        unsigned int rfg, rbg;
        /* a non-ASCII glyph may come from a fallback font with another advance, keep it on its own cell */
        if (c > start && !(rc->flags & ITERM_FL_WIDECONT) && (solo || rc->cp >= 0x80 || rc->combo))
          break;
        if ((unsigned short)(rc->flags & ITERM_FL_STYLEMASK) != style || rc->ul != cell->ul ||
            itermCellHovered(ih, rc, line_id, c) != hover)
          break;
        itermCellDrawColors(ih, rc, line_id, c, row_marks, hl, &rfg, &rbg);
        if (rfg != fg || rbg != bg)
          break;
        if (!(rc->flags & ITERM_FL_WIDECONT))
        {
          if (pass & 2)
            len += iupTermCellText(t, rc, text + len);
          if (rc->cp)
            has_glyph = 1;
        }
        c++;
      }
      run_w = itermColX(ih, c) - x;

      if ((pass & 1) && bg != t->def_bg)
        iupdrvDrawRectangle(dc, x, y, x + run_w - 1,
                            y + ih->data->ch_h - 1, itermDrawColor(bg), IUP_DRAW_FILL, 1);

      if (!(pass & 2))
        continue;

      if (!cell->combo && itermIsBoxChar(cell->cp))
        itermDrawBoxChar(dc, cell->cp, x, y, run_w, ih->data->ch_h, fg, bg);
      else if (has_glyph)
      {
        text[len] = 0;
        itermRunFont(ih, style, font);
        iupdrvDrawText(dc, text, len, x, y, run_w, ih->data->ch_h,
                       itermDrawColor(fg), font, IUP_DRAW_LEFT, 0);
      }

      if ((style & (ITERM_FL_UNDERLINE | ITERM_FL_STRIKE)) || hover)
        itermDrawDecorations(ih, dc, cell, x, y, run_w, fg, hover);
    }
  }
}

#define ITERM_LAYER_BELOW_BG   0
#define ITERM_LAYER_BELOW_TEXT 1
#define ITERM_LAYER_ABOVE      2

typedef struct _ItermVisiblePlace
{
  ItermPlacement* place;
  int top;
} ItermVisiblePlace;

static int itermPlaceLayer(ItermPlacement* p)
{
  if (p->z < -1073741824)
    return ITERM_LAYER_BELOW_BG;
  return p->z < 0 ? ITERM_LAYER_BELOW_TEXT : ITERM_LAYER_ABOVE;
}

static int itermPlaceCompare(const void* a, const void* b)
{
  const ItermPlacement* pa = ((const ItermVisiblePlace*)a)->place;
  const ItermPlacement* pb = ((const ItermVisiblePlace*)b)->place;
  if (pa->z != pb->z)
    return pa->z < pb->z ? -1 : 1;
  if (pa->image->id != pb->image->id)
    return pa->image->id < pb->image->id ? -1 : 1;
  if (pa->image->serial != pb->image->serial)
    return pa->image->serial < pb->image->serial ? -1 : 1;
  return pa < pb ? -1 : (pa > pb ? 1 : 0);
}

static ItermVisiblePlace* itermVisiblePlaces(Ihandle* ih, int* count)
{
  Iterm* t = &ih->data->term;
  ItermVisiblePlace* list;
  int vr, i, n = 0;
  int alt = (t->modes & ITERM_MODE_ALTSCREEN) != 0;

  *count = 0;
  if (!t->places_count)
    return NULL;
  list = (ItermVisiblePlace*)malloc(t->places_count * sizeof(ItermVisiblePlace));
  if (!list)
    return NULL;

  for (vr = -t->img_maxrows; vr < t->rows + t->img_maxrows && n < t->places_count; vr++)
  {
    ItermLine* line;
    if (vr >= 0 && vr < t->rows)
      line = itermVisibleLine(ih, vr);
    else if (alt)
      continue;
    else
      line = itermLineById(ih, itermVisibleLineId(ih, vr));
    if (!line || !line->image)
      continue;
    for (i = 0; i < t->places_count && n < t->places_count; i++)
    {
      ItermPlacement* p = &t->places[i];
      int top = vr - p->skip;
      if (p->tag != line->image || top >= t->rows || top + p->rows <= 0)
        continue;
      list[n].place = p;
      list[n].top = top;
      n++;
    }
  }

  qsort(list, n, sizeof(ItermVisiblePlace), itermPlaceCompare);
  *count = n;
  return list;
}

static void itermDrawPlaces(Ihandle* ih, IdrawCanvas* dc, ItermVisiblePlace* list, int count, int layer)
{
  int i;
  for (i = 0; i < count; i++)
  {
    ItermPlacement* p = list[i].place;
    ItermImage* img = p->image;
    double sx, sy;
    int x, y, w, h, src_y, src_h;

    if (itermPlaceLayer(p) != layer)
      continue;

    if (!img->handle && img->rgba)
    {
      Ihandle* image = IupImageRGBA(img->width, img->height, img->rgba);
      if (image)
      {
        char name[64];
        IupSetAttribute(image, "AUTOSCALE", "1");
        sprintf(name, "_IUPTERM_IMAGE_%p", (void*)image);
        IupSetHandle(name, image);
        img->handle = image;
        if (!img->cells)
        {
          free(img->rgba);
          img->rgba = NULL;
        }
      }
    }
    if (!img->handle)
      continue;

    sx = (double)ih->data->term.cell_w / p->cell_w;
    sy = (double)ih->data->term.cell_h / p->cell_h;
    x = itermColX(ih, p->col) + (int)(p->off_x * sx + 0.5);
    y = ih->data->pad_y + list[i].top * ih->data->ch_h + (int)(p->off_y * sy + 0.5);
    w = (int)(p->pix_w * sx + 0.5);
    h = (int)(p->pix_h * sy + 0.5);
    src_y = p->src_y;
    src_h = p->src_h;

    /* rows that scrolled out with a freed anchor line are gone, the image starts at the anchor row */
    if (p->skip > 0)
    {
      int cut = p->skip * p->cell_h - p->off_y;
      if (cut >= p->pix_h)
        continue;
      if (cut > 0)
      {
        int src_cut = (int)((double)cut * p->src_h / p->pix_h + 0.5);
        src_y += src_cut;
        src_h -= src_cut;
        y += (int)(cut * sy + 0.5);
        h -= (int)(cut * sy + 0.5);
      }
    }
    if (w <= 0 || h <= 0 || src_h <= 0)
      continue;

    iupdrvDrawImage(dc, IupGetName((Ihandle*)img->handle), 0, NULL, IUP_DRAW_NO_TINT, 255, x, y, w, h,
                    p->src_x, src_y, p->src_w, src_h,
                    (w == p->src_w && h == src_h) ? IUP_DRAW_IMAGE_NEAREST : IUP_DRAW_IMAGE_LINEAR);
  }
}

static int itermRedraw_CB(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  IdrawCanvas* dc = iupdrvDrawCreateCanvas(ih);
  int w, h, i, places_count = 0, below = 0;
  char* text;
  int restore_utf8mode = 0;
  unsigned char* marks;
  unsigned int hl = 0;
  ItermVisiblePlace* places;

  ih->data->last_paint = iupdrvGetTickCount();

  /* cell text is always UTF-8 */
  if (!IupGetInt(NULL, "UTF8MODE"))
  {
    IupSetGlobal("UTF8MODE", "YES");
    restore_utf8mode = 1;
  }

  iupdrvDrawGetSize(dc, &w, &h);
  iupdrvDrawRectangle(dc, 0, 0, w - 1, h - 1, itermDrawColor(t->def_bg), IUP_DRAW_FILL, 1);

  text = (char*)malloc(t->cols * ITERM_CELL_TEXT_MAX + 1);
  if (!text)
  {
    iupdrvDrawKillCanvas(dc);
    return IUP_DEFAULT;
  }
  marks = itermFindMarks(ih);
  if (marks)
    hl = itermPackColor(iupAttribGetStr(ih, "FINDHLCOLOR"), 0xFFC83C);

  places = itermVisiblePlaces(ih, &places_count);
  for (i = 0; i < places_count; i++)
  {
    if (places[i].place->z < 0)
      below = 1;
  }

  if (below)
  {
    itermDrawPlaces(ih, dc, places, places_count, ITERM_LAYER_BELOW_BG);
    itermDrawCells(ih, dc, text, marks, hl, 1);
    itermDrawPlaces(ih, dc, places, places_count, ITERM_LAYER_BELOW_TEXT);
    itermDrawCells(ih, dc, text, marks, hl, 2);
  }
  else
    itermDrawCells(ih, dc, text, marks, hl, 3);
  itermDrawPlaces(ih, dc, places, places_count, ITERM_LAYER_ABOVE);

  free(places);
  free(text);
  free(marks);

  itermDrawCursor(ih, dc);

  if (restore_utf8mode)
    IupSetGlobal("UTF8MODE", "NO");

  memset(t->dirty, 0, t->rows);
  t->all_dirty = 0;

  iupdrvDrawFlush(dc);
  iupdrvDrawKillCanvas(dc);
  return IUP_DEFAULT;
}

static void itermSendInputFrom(Ihandle* ih, const char* source, const char* bytes, int len)
{
  IFnsi cb = (IFnsi)IupGetCallback(ih, "INPUT_CB");
  const char* old_source;
  int ret = IUP_DEFAULT;

  if (cb)
  {
    old_source = ih->data->input_source;
    ih->data->input_source = source;
    ret = cb(ih, (char*)bytes, len);
    if (!iupObjectCheck(ih))
      return;
    ih->data->input_source = old_source;
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }

  if (ih->data->pty && ret != IUP_IGNORE)
    iupTermPtyWrite(ih->data->pty, bytes, len);
}

static void itermSendInput(Ihandle* ih, const char* bytes, int len)
{
  itermSendInputFrom(ih, "KEY", bytes, len);
}

static void itermXY2Cell(Ihandle* ih, int x, int y, int* col, int* vr)
{
  int c = (int)((x - ih->data->pad_x) / ih->data->ch_wf);
  int r = (y - ih->data->pad_y) / ih->data->ch_h;
  if (c < 0) c = 0;
  if (c > ih->data->term.cols) c = ih->data->term.cols;
  if (r < 0) r = 0;
  if (r > ih->data->term.rows - 1) r = ih->data->term.rows - 1;
  *col = c;
  *vr = r;
}

static int itermMouseReporting(Ihandle* ih)
{
  return (ih->data->term.modes & ITERM_MODE_MOUSE_CLK) != 0;
}

/* xterm mouse report; SGR (1006) when the app asked for it, else the legacy form */
static void itermSendMouse(Ihandle* ih, int btn, int press, int col, int vr)
{
  Iterm* t = &ih->data->term;
  char buf[40];
  int len;

  if (col >= t->cols) col = t->cols - 1;

  if (t->modes & ITERM_MODE_MOUSE_SGR)
    len = sprintf(buf, "\033[<%d;%d;%d%c", btn, col + 1, vr + 1, press ? 'M' : 'm');
  else
  {
    if (!press)
      btn = 3;
    if (col > 222 || vr > 222)
      return;
    len = sprintf(buf, "\033[M%c%c%c", (char)(32 + btn), (char)(33 + col), (char)(33 + vr));
  }
  itermSendInputFrom(ih, "MOUSE", buf, len);
}

static int itermLinkModifier(Ihandle* ih, const char* status)
{
  return (iup_iscontrol(status) || iup_issys(status)) && (!itermMouseReporting(ih) || iup_isshift(status));
}

static void itermSetHover(Ihandle* ih, int vr, int col, int on)
{
  unsigned int link = 0;
  int range[4] = {0, 0, 0, 0};
  char* uri = on ? itermLinkAt(ih, itermVisibleLineId(ih, vr), col, &link, range) : NULL;

  if (!uri)
  {
    if (!ih->data->hover_valid)
      return;
    ih->data->hover_valid = 0;
    IupSetStrAttribute(ih, "CURSOR", iupAttribGet(ih, "_IUPTERM_CURSOR"));
    itermRedraw(ih);
    return;
  }
  free(uri);

  ih->data->hover_vr = vr;
  ih->data->hover_col = col;
  if (ih->data->hover_valid && link == ih->data->hover_link &&
      (link || (range[0] == ih->data->hover_l0 && range[1] == ih->data->hover_c0 &&
                range[2] == ih->data->hover_l1 && range[3] == ih->data->hover_c1)))
    return;

  if (!ih->data->hover_valid)
  {
    iupAttribSetStr(ih, "_IUPTERM_CURSOR", iupAttribGetStr(ih, "CURSOR"));
    IupSetAttribute(ih, "CURSOR", "HAND");
  }
  ih->data->hover_valid = 1;
  ih->data->hover_link = link;
  ih->data->hover_l0 = range[0];
  ih->data->hover_c0 = range[1];
  ih->data->hover_l1 = range[2];
  ih->data->hover_c1 = range[3];
  itermRedraw(ih);
}

static void itermOpenLink(Ihandle* ih, const char* uri)
{
  IFns cb = (IFns)IupGetCallback(ih, "LINK_CB");
  int ret = cb ? cb(ih, (char*)uri) : IUP_DEFAULT;
  if (ret == IUP_CLOSE)
    IupExitLoop();
  else if (ret == IUP_DEFAULT)
    IupHelp(uri);
}

static void itermModelResponse(void* user, const char* bytes, int len)
{
  itermSendInputFrom((Ihandle*)user, "REPLY", bytes, len);
}

static unsigned char* itermModelDecode(void* user, const unsigned char* data, int len, int* width, int* height)
{
  Ihandle* image = IupImageFromBuffer(data, len);
  unsigned char* rgba;
  (void)user;
  if (!image)
    return NULL;
  rgba = iupImageGetRGBAData(image, 0, NULL, width, height);
  IupDestroy(image);
  return rgba;
}

static void itermModelImageFree(void* user, void* handle)
{
  (void)user;
  IupDestroy((Ihandle*)handle);
}

static void itermModelBell(void* user)
{
  Ihandle* ih = (Ihandle*)user;
  Icallback cb = IupGetCallback(ih, "BELL_CB");
  if (cb && cb(ih) == IUP_CLOSE)
    IupExitLoop();
}

/* OSC 52 lets whatever is running in the terminal write the system clipboard, so it stays opt-in */
static void itermModelClipboard(void* user, const char* text)
{
  Ihandle* ih = (Ihandle*)user;
  Ihandle* clip;

  if (!iupAttribGetBoolean(ih, "ALLOWOSC52"))
    return;

  clip = IupClipboard();
  if (!clip)
    return;

  IupSetStrAttribute(clip, "TEXT", text);
  IupDestroy(clip);
}

static void itermModelCommand(void* user, int status)
{
  Ihandle* ih = (Ihandle*)user;
  IFni cb = (IFni)IupGetCallback(ih, "COMMANDEXIT_CB");
  if (cb && cb(ih, status) == IUP_CLOSE)
    IupExitLoop();
}

static void itermModelCwd(void* user, const char* host, const char* path)
{
  Ihandle* ih = (Ihandle*)user;
  IFns cb;

  if (iupTermPtyHostIsLocal(host))
  {
    host = NULL;
    if (path[0] == '/' && path[1] && path[2] == ':')
      path++;
  }
  if (iupStrEqual(iupAttribGet(ih, "_IUPTERM_CURRENTDIR"), path) && iupStrEqual(iupAttribGet(ih, "_IUPTERM_CURRENTHOST"), host))
    return;

  iupAttribSetStr(ih, "_IUPTERM_CURRENTHOST", host);
  iupAttribSetStr(ih, "_IUPTERM_CURRENTDIR", path);
  cb = (IFns)IupGetCallback(ih, "DIRCHANGED_CB");
  if (cb && cb(ih, (char*)path) == IUP_CLOSE)
    IupExitLoop();
}

static void itermModelTitle(void* user, const char* title)
{
  Ihandle* ih = (Ihandle*)user;
  IFns cb = (IFns)IupGetCallback(ih, "TITLECHANGED_CB");
  if (cb && cb(ih, (char*)title) == IUP_CLOSE)
    IupExitLoop();
}

static void itermAfterOutput(Ihandle* ih)
{
  Iterm* t = &ih->data->term;

  if (ih->data->sync_timer && ((t->modes & ITERM_MODE_SYNC) != 0) != IupGetInt(ih->data->sync_timer, "RUN"))
    IupSetAttribute(ih->data->sync_timer, "RUN", (t->modes & ITERM_MODE_SYNC) ? "YES" : "NO");

  if (ih->data->view_offset != 0 && iupAttribGetBoolean(ih, "SCROLLONOUTPUT"))
    ih->data->view_offset = 0;

  itermUpdateScrollbar(ih);
  if (ih->data->hover_valid)
    itermSetHover(ih, ih->data->hover_vr, ih->data->hover_col, 1);
  itermRedraw(ih);

  if (t->sb_count == 0 && ih->data->view_offset > 0)
    ih->data->view_offset = 0;
}

static void itermNotifySize(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  IFnii cb;
  int grid = t->cols != ih->data->size_cols || t->rows != ih->data->size_rows;

  if (!grid && t->cell_w == ih->data->size_cell_w && t->cell_h == ih->data->size_cell_h)
    return;
  ih->data->size_cols = t->cols;
  ih->data->size_rows = t->rows;
  ih->data->size_cell_w = t->cell_w;
  ih->data->size_cell_h = t->cell_h;

  if (ih->data->pty)
    iupTermPtyResize(ih->data->pty, t->cols, t->rows, t->cols * t->cell_w, t->rows * t->cell_h);
  if (!grid)
    return;
  cb = (IFnii)IupGetCallback(ih, "TERMSIZE_CB");
  if (cb && cb(ih, t->cols, t->rows) == IUP_CLOSE)
    IupExitLoop();
}

static int itermSizeTimer_CB(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUPTERM_IH");
  IupSetAttribute(timer, "RUN", "NO");
  itermNotifySize(ih);
  return IUP_DEFAULT;
}

static void itermUpdateGrid(Ihandle* ih)
{
  Iterm* t = &ih->data->term;
  int width = 0, height = 0, cols, rows;

  /* DRAWSIZE is in canvas coordinates, RESIZE_CB reports HW pixels */
  IupGetIntInt(ih, "DRAWSIZE", &width, &height);
  if (width <= 0 || height <= 0)
    return;

  cols = (int)((width - 2 * ih->data->pad_x) / ih->data->ch_wf);
  rows = (height - 2 * ih->data->pad_y) / ih->data->ch_h;

  /* before the first layout there is no room for a grid, resizing to it would drop the contents */
  if (cols < 2 || rows < 1)
    return;

  if (cols != t->cols || rows != t->rows)
  {
    int delay = iupAttribGetInt(ih, "RESIZEDELAY");
    iupTermScreenResize(t, cols, rows);
    ih->data->sel_valid = 0;
    itermSetHover(ih, 0, 0, 0);
    itermUpdateScrollbar(ih);

    if (ih->data->size_timer)
      IupSetAttribute(ih->data->size_timer, "RUN", "NO");
    if (delay <= 0 || !ih->data->size_timer || ih->data->size_cols == 0)
      itermNotifySize(ih);
    else
    {
      IupSetInt(ih->data->size_timer, "TIME", delay);
      IupSetAttribute(ih->data->size_timer, "RUN", "YES");
    }
  }
  else if (ih->data->size_cols && (t->cell_w != ih->data->size_cell_w || t->cell_h != ih->data->size_cell_h))
    itermNotifySize(ih);
}

static int itermResize_CB(Ihandle* ih, int width, int height)
{
  (void)width;
  (void)height;
  itermUpdateGrid(ih);
  return IUP_DEFAULT;
}

static int itermScroll_CB(Ihandle* ih, int op, float posx, float posy)
{
  Iterm* t = &ih->data->term;
  (void)op;
  (void)posx;
  if (!(t->modes & ITERM_MODE_ALTSCREEN))
  {
    int pos = (int)(posy + 0.5f);
    ih->data->view_offset = t->sb_count - pos;
    if (ih->data->view_offset < 0) ih->data->view_offset = 0;
    if (ih->data->view_offset > t->sb_count) ih->data->view_offset = t->sb_count;
  }
  itermRedraw(ih);
  return IUP_DEFAULT;
}

static int itermFocus_CB(Ihandle* ih, int focus)
{
  if (ih->data->term.modes & ITERM_MODE_FOCUS)
    itermSendInputFrom(ih, "FOCUS", focus ? "\033[I" : "\033[O", 3);
  ih->data->has_focus = focus;
  ih->data->blink_on = 1;
  if (ih->data->blink_timer)
    IupSetAttribute(ih->data->blink_timer, "RUN", focus ? "YES" : "NO");
  itermRedraw(ih);
  return IUP_DEFAULT;
}

static int itermSyncTimer_CB(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUPTERM_IH");
  ih->data->term.modes &= ~ITERM_MODE_SYNC;
  itermAfterOutput(ih);
  return IUP_DEFAULT;
}

static int itermPaintTimer_CB(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUPTERM_IH");
  IupSetAttribute(timer, "RUN", "NO");
  if (ih->data->output_pending)
  {
    ih->data->output_pending = 0;
    itermAfterOutput(ih);
  }
  return IUP_DEFAULT;
}

static int itermBlinkTimer_CB(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUPTERM_IH");
  Iterm* t = &ih->data->term;
  if ((t->modes & ITERM_MODE_CURSORBLK) && (t->modes & ITERM_MODE_CURSORVIS))
  {
    ih->data->blink_on = !ih->data->blink_on;
    itermRedraw(ih);
  }
  else
    ih->data->blink_on = 1;
  return IUP_DEFAULT;
}

static void itermScrollOnKey(Ihandle* ih)
{
  if (ih->data->view_offset != 0 && iupAttribGetBoolean(ih, "SCROLLONKEY"))
  {
    ih->data->view_offset = 0;
    itermUpdateScrollbar(ih);
    itermRedraw(ih);
  }
}

static void itermPasteText(Ihandle* ih, const char* text)
{
  Iterm* t = &ih->data->term;
  int len;
  if (!text || !text[0])
    return;
  len = (int)strlen(text);
  if (t->modes & ITERM_MODE_BRACKPASTE)
  {
    char* clean = (char*)malloc(len + 1);
    int i, n = 0;
    if (!clean)
      return;
    for (i = 0; i < len; i++)
    {
      unsigned char c = (unsigned char)text[i];
      if (c >= 0x20 || c == '\t' || c == '\n' || c == '\r')
        clean[n++] = (char)c;
    }
    itermSendInputFrom(ih, "PASTE", "\033[200~", 6);
    if (iupObjectCheck(ih))
      itermSendInputFrom(ih, "PASTE", clean, n);
    if (iupObjectCheck(ih))
      itermSendInputFrom(ih, "PASTE", "\033[201~", 6);
    free(clean);
    if (!iupObjectCheck(ih))
      return;
  }
  else
    itermSendInputFrom(ih, "PASTE", text, len);
  itermScrollOnKey(ih);
}

static int itermButton_CB(Ihandle* ih, int button, int pressed, int x, int y, char* status)
{
  int col, vr, line_id;
  int shift = iup_isshift(status);

  if (!ih->data->has_focus)
    IupSetFocus(ih);

  itermXY2Cell(ih, x, y, &col, &vr);
  line_id = itermVisibleLineId(ih, vr);

  if (button == IUP_BUTTON1 && pressed && itermLinkModifier(ih, status))
  {
    unsigned int link = 0;
    int range[4];
    char* uri = itermLinkAt(ih, line_id, col, &link, range);
    if (uri)
    {
      ih->data->link_click = 1;
      itermOpenLink(ih, uri);
      free(uri);
      return IUP_DEFAULT;
    }
  }
  if (button == IUP_BUTTON1 && !pressed && ih->data->link_click)
  {
    ih->data->link_click = 0;
    return IUP_DEFAULT;
  }

  if (button == IUP_BUTTON2 && pressed && !itermMouseReporting(ih))
  {
    char* text = itermGetClipboard();
    if (text)
    {
      itermPasteText(ih, text);
      free(text);
    }
    return IUP_DEFAULT;
  }

  /* the app owns the mouse unless Shift is held, matching xterm */
  if (itermMouseReporting(ih) && !shift)
  {
    if (button >= IUP_BUTTON1 && button <= IUP_BUTTON3)
    {
      itermSendMouse(ih, button - IUP_BUTTON1, pressed, col, vr);
      ih->data->mouse_col = col;
      ih->data->mouse_row = vr;
    }
    return IUP_DEFAULT;
  }

  if (button == IUP_BUTTON3 && pressed)
  {
    IFnii cb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb && cb(ih, vr + 1, (col < ih->data->term.cols ? col : ih->data->term.cols - 1) + 1) == IUP_CLOSE)
      IupExitLoop();
    return IUP_DEFAULT;
  }

  if (button != IUP_BUTTON1)
    return IUP_DEFAULT;

  if (pressed)
  {
    int dbl = iup_isdouble(status);

    /* a second double-click inside the current word selection extends it to the line */
    if (!dbl)
      ih->data->last_click_count = 1;
    else if (ih->data->last_click_count >= 2 && ih->data->sel_mode == ITERM_SEL_WORD &&
             ih->data->sel_start_line == line_id)
      ih->data->last_click_count = 3;
    else
      ih->data->last_click_count = 2;

    ih->data->sel_valid = 1;
    if (ih->data->last_click_count == 3)
    {
      ih->data->sel_mode = ITERM_SEL_LINE;
      itermSelectLine(ih, line_id);
      ih->data->sel_dragging = 0;
    }
    else if (ih->data->last_click_count == 2)
    {
      ih->data->sel_mode = ITERM_SEL_WORD;
      itermSelectWord(ih, line_id, col < ih->data->term.cols ? col : ih->data->term.cols - 1);
      ih->data->sel_dragging = 0;
    }
    else if (shift && ih->data->sel_valid)
    {
      ih->data->sel_end_line = line_id;
      ih->data->sel_end_col = col;
      ih->data->sel_dragging = 1;
    }
    else
    {
      ih->data->sel_anchor_line = ih->data->sel_start_line = ih->data->sel_end_line = line_id;
      ih->data->sel_anchor_col = ih->data->sel_start_col = ih->data->sel_end_col = col;
      ih->data->sel_valid = 0;
      ih->data->sel_dragging = 1;
    }
    itermRedraw(ih);
  }
  else
  {
    ih->data->sel_dragging = 0;
    if (ih->data->sel_valid && iupAttribGetBoolean(ih, "AUTOCOPY"))
      itermCopySelection(ih);
  }

  return IUP_DEFAULT;
}

static int itermMotion_CB(Ihandle* ih, int x, int y, char* status)
{
  int col, vr;

  itermXY2Cell(ih, x, y, &col, &vr);

  if (!ih->data->sel_dragging)
    itermSetHover(ih, vr, col, itermLinkModifier(ih, status));

  if (itermMouseReporting(ih) && !iup_isshift(status))
  {
    unsigned int modes = ih->data->term.modes;
    int btn = iup_isbutton1(status) ? 0 : iup_isbutton2(status) ? 1 : iup_isbutton3(status) ? 2 : 3;
    if (((btn < 3 && (modes & ITERM_MODE_MOUSE_DRAG)) || (btn == 3 && (modes & ITERM_MODE_MOUSE_ANY))) &&
        (col != ih->data->mouse_col || vr != ih->data->mouse_row))
    {
      ih->data->mouse_col = col;
      ih->data->mouse_row = vr;
      itermSendMouse(ih, 32 + btn, 1, col, vr);
    }
    return IUP_DEFAULT;
  }

  if (!ih->data->sel_dragging || !iup_isbutton1(status))
    return IUP_DEFAULT;

  ih->data->sel_end_line = itermVisibleLineId(ih, vr);
  ih->data->sel_end_col = col;
  ih->data->sel_valid = (ih->data->sel_end_line != ih->data->sel_anchor_line ||
                         ih->data->sel_end_col != ih->data->sel_anchor_col);
  ih->data->sel_start_line = ih->data->sel_anchor_line;
  ih->data->sel_start_col = ih->data->sel_anchor_col;
  itermRedraw(ih);
  return IUP_DEFAULT;
}

static int itermLeaveWindow_CB(Ihandle* ih)
{
  itermSetHover(ih, 0, 0, 0);
  return IUP_DEFAULT;
}

static int itermWheel_CB(Ihandle* ih, float delta, int x, int y, char* status)
{
  Iterm* t = &ih->data->term;
  int lines = (int)(delta > 0 ? delta : -delta) * 3;
  int i;
  (void)x; (void)y; (void)status;

  if (lines < 1) lines = 1;

  /* on the alternate screen there is no history: feed arrows like xterm does */
  if (t->modes & ITERM_MODE_ALTSCREEN)
  {
    const char* seq = (t->modes & ITERM_MODE_CKM)
                      ? (delta > 0 ? "\033OA" : "\033OB")
                      : (delta > 0 ? "\033[A" : "\033[B");
    for (i = 0; i < lines; i++)
      itermSendInputFrom(ih, "MOUSE", seq, 3);
    return IUP_DEFAULT;
  }

  ih->data->view_offset += (delta > 0) ? lines : -lines;
  if (ih->data->view_offset < 0) ih->data->view_offset = 0;
  if (ih->data->view_offset > t->sb_count) ih->data->view_offset = t->sb_count;
  itermUpdateScrollbar(ih);
  itermRedraw(ih);
  return IUP_DEFAULT;
}

static int itermTextInput_CB(Ihandle* ih, char* value)
{
  itermSendInput(ih, value, (int)strlen(value));
  itermScrollOnKey(ih);
  return IUP_IGNORE;
}

static int itermKAny_CB(Ihandle* ih, int c)
{
  Iterm* t = &ih->data->term;
  char buf[16];
  int len = 0;
  int base = c & 0x0FFFFFFF;
  int ctrl = iup_isCtrlXkey(c);
  int alt = iup_isAltXkey(c);
  int shift = iup_isShiftXkey(c);
  int sys = iup_isSysXkey(c);
  int mod = 1 + (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
  const char* seq = NULL;

  if ((ctrl && shift) || sys)
  {
    if (base == 'C' || base == 'c')
    {
      itermCopySelection(ih);
      return IUP_IGNORE;
    }
    if (base == 'V' || base == 'v')
    {
      char* text = itermGetClipboard();
      if (text)
      {
        itermPasteText(ih, text);
        free(text);
      }
      return IUP_IGNORE;
    }
  }
  if (sys)
    return IUP_CONTINUE;

  switch (base)
  {
  case K_KP_UP:    base = K_UP; break;
  case K_KP_DOWN:  base = K_DOWN; break;
  case K_KP_RIGHT: base = K_RIGHT; break;
  case K_KP_LEFT:  base = K_LEFT; break;
  case K_KP_HOME:  base = K_HOME; break;
  case K_KP_END:   base = K_END; break;
  case K_KP_PGUP:  base = K_PGUP; break;
  case K_KP_PGDN:  base = K_PGDN; break;
  case K_KP_INS:   base = K_INS; break;
  case K_KP_DEL:   base = K_DEL; break;
  }

  {
    char kp_char = 0, kp_app = 0;
    switch (base)
    {
    case K_KP_0: case K_KP_1: case K_KP_2: case K_KP_3: case K_KP_4:
    case K_KP_5: case K_KP_6: case K_KP_7: case K_KP_8: case K_KP_9:
      kp_char = (char)('0' + (base - K_KP_0));
      kp_app = (char)('p' + (base - K_KP_0));
      break;
    case K_KP_DECIMAL: kp_char = '.'; kp_app = 'n'; break;
    case K_KP_SEP:     kp_char = ','; kp_app = 'l'; break;
    case K_KP_PLUS:    kp_char = '+'; kp_app = 'k'; break;
    case K_KP_MINUS:   kp_char = '-'; kp_app = 'm'; break;
    case K_KP_MULT:    kp_char = '*'; kp_app = 'j'; break;
    case K_KP_DIV:     kp_char = '/'; kp_app = 'o'; break;
    case K_KP_EQUAL:   kp_char = '='; kp_app = 'X'; break;
    case K_KP_CR:      kp_char = '\r'; kp_app = 'M'; break;
    case K_KP_MIDDLE:  kp_app = 'E'; break;
    }
    if (kp_app)
    {
      if (base == K_KP_MIDDLE)
        len = sprintf(buf, (t->modes & ITERM_MODE_CKM) ? "\033OE" : "\033[E");
      else if (t->modes & ITERM_MODE_KEYPAD)
        len = sprintf(buf, "\033O%c", kp_app);
      else
        buf[len++] = kp_char;
      itermSendInput(ih, buf, len);
      itermScrollOnKey(ih);
      return IUP_IGNORE;
    }
  }

  switch (base)
  {
  case K_UP:    seq = "A"; break;
  case K_DOWN:  seq = "B"; break;
  case K_RIGHT: seq = "C"; break;
  case K_LEFT:  seq = "D"; break;
  case K_HOME:  seq = "H"; break;
  case K_END:   seq = "F"; break;
  }
  if (seq)
  {
    if (mod > 1)
      len = sprintf(buf, "\033[1;%d%s", mod, seq);
    else if (t->modes & ITERM_MODE_CKM)
      len = sprintf(buf, "\033O%s", seq);
    else
      len = sprintf(buf, "\033[%s", seq);
    itermSendInput(ih, buf, len);
    return IUP_IGNORE;
  }

  {
    int num = 0;
    switch (base)
    {
    case K_INS:  num = 2; break;
    case K_DEL:
      if (mod == 1 && iupStrEqualNoCase(iupAttribGetStr(ih, "DELETEKEY"), "DEL"))
      {
        buf[len++] = 0x7F;
        itermSendInput(ih, buf, len);
        itermScrollOnKey(ih);
        return IUP_IGNORE;
      }
      num = 3;
      break;
    case K_PGUP: num = 5; break;
    case K_PGDN: num = 6; break;
    case K_F1: case K_F2: case K_F3: case K_F4:
      if (mod > 1)
        len = sprintf(buf, "\033[1;%d%c", mod, 'P' + (base - K_F1));
      else
        len = sprintf(buf, "\033O%c", 'P' + (base - K_F1));
      itermSendInput(ih, buf, len);
      return IUP_IGNORE;
    case K_F5:  num = 15; break;
    case K_F6:  num = 17; break;
    case K_F7:  num = 18; break;
    case K_F8:  num = 19; break;
    case K_F9:  num = 20; break;
    case K_F10: num = 21; break;
    case K_F11: num = 23; break;
    case K_F12: num = 24; break;
    }
    if (num)
    {
      if (mod > 1)
        len = sprintf(buf, "\033[%d;%d~", num, mod);
      else
        len = sprintf(buf, "\033[%d~", num);
      itermSendInput(ih, buf, len);
      return IUP_IGNORE;
    }
  }

  switch (base)
  {
  case K_CR:  buf[len++] = '\r'; break;
  case K_BS:
    {
      int bs = iupStrEqualNoCase(iupAttribGetStr(ih, "BACKSPACEKEY"), "BS");
      if (ctrl)
        bs = !bs;
      if (alt)
        buf[len++] = 0x1B;
      buf[len++] = bs ? 0x08 : 0x7F;
    }
    break;
  case K_TAB:
    if (shift)
      len = sprintf(buf, "\033[Z");
    else
      buf[len++] = '\t';
    break;
  case K_ESC: buf[len++] = 0x1B; break;
  case K_SP:
    if (ctrl) buf[len++] = 0;
    else buf[len++] = ' ';
    break;
  default:
    if (ctrl && base >= 'a' && base <= 'z')
      buf[len++] = (char)(base - 'a' + 1);
    else if (ctrl && base >= 'A' && base <= 'Z')
      buf[len++] = (char)(base - 'A' + 1);
    else if (ctrl && base >= 1 && base <= 26)
      buf[len++] = (char)base;
    else if (base >= 32 && base < 127 && !ctrl)
    {
      if (alt)
      {
        if (base >= 'A' && base <= 'Z' && !shift)
          base += 'a' - 'A';
        if (iupStrEqualNoCase(iupAttribGetStr(ih, "ALTKEY"), "8BIT"))
        {
          buf[len++] = (char)(0xC0 | ((base | 0x80) >> 6));
          buf[len++] = (char)(0x80 | (base & 0x3F));
          break;
        }
        buf[len++] = 0x1B;
      }
      buf[len++] = (char)base;
    }
    else if (alt && !ctrl && base >= 0xA0 && (base < 0xFF00 || base > 0xFFFF))
    {
      if (base == K_Ccedilla && !shift)
        base = K_ccedilla;
      buf[len++] = 0x1B;
      len += iupTermUtf8Encode((unsigned int)base, buf + len);
    }
    break;
  }

  if (len > 0)
  {
    itermSendInput(ih, buf, len);
    itermScrollOnKey(ih);
    return IUP_IGNORE;
  }

  return IUP_CONTINUE;
}

/* a run minus a single character recovers the fractional advance that per-string rounding loses */
static int itermMeasureAdvance(Ihandle* ih, char c, int* height, double* exact)
{
  char run_font[128];
  char probe[ITERM_MEASURE_RUN + 1];
  char single[2];
  int w1 = 0, wn = 0, h = 0;

  itermRunFont(ih, 0, run_font);
  memset(probe, c, ITERM_MEASURE_RUN);
  probe[ITERM_MEASURE_RUN] = 0;
  single[0] = c;
  single[1] = 0;

  iupdrvFontGetTextSize(run_font, single, 1, &w1, &h);
  iupdrvFontGetTextSize(run_font, probe, ITERM_MEASURE_RUN, &wn, NULL);

  if (height)
    *height = h;
  if (exact)
    *exact = (wn > w1) ? (double)(wn - w1) / (ITERM_MEASURE_RUN - 1) : (double)w1;

  return (wn > w1) ? (wn - w1 + (ITERM_MEASURE_RUN - 2) / 2) / (ITERM_MEASURE_RUN - 1) : w1;
}

static int itermFontIsMonospace(Ihandle* ih, int* advance, int* height, double* exact)
{
  int wide = itermMeasureAdvance(ih, 'W', height, exact);
  int narrow = itermMeasureAdvance(ih, 'i', NULL, NULL);

  *advance = wide;
  return wide > 0 && wide == narrow;
}

static void itermUpdateFontInfo(Ihandle* ih, const char* font_value)
{
  char typeface[64] = "Courier";
  int size = 10, b, i, u, s;
  int advance = 0, height = 0;
  double exact = 0;
  const char* font = font_value ? font_value : IupGetAttribute(ih, "FONT");

  if (font && iupGetFontInfo(font, typeface, sizeof(typeface), &size, &b, &i, &u, &s))
  {
    strcpy(ih->data->font_face, typeface);
    ih->data->font_size = size;
  }
  else
  {
    strcpy(ih->data->font_face, "Courier");
    ih->data->font_size = 10;
  }

  /* a proportional face would put every glyph out of its cell */
  if (!itermFontIsMonospace(ih, &advance, &height, &exact))
  {
    char requested[64];

    strcpy(requested, ih->data->font_face);
    strcpy(ih->data->font_face, "Monospace");

    if (!itermFontIsMonospace(ih, &advance, &height, &exact))
    {
      strcpy(ih->data->font_face, requested);
      advance = itermMeasureAdvance(ih, 'W', &height, &exact);
    }
  }

  ih->data->ch_w = advance;
  ih->data->ch_wf = exact;
  ih->data->ch_h = height;
  if (ih->data->ch_w <= 0) ih->data->ch_w = 8;
  if (ih->data->ch_wf <= 0) ih->data->ch_wf = ih->data->ch_w;
  if (ih->data->ch_h <= 0) ih->data->ch_h = 16;
  ih->data->term.cell_w = (int)(ih->data->ch_wf + 0.5);
  ih->data->term.cell_h = ih->data->ch_h;
}

/*****************************************************************************/

static int itermSetWriteAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    iupTermParseBytes(&ih->data->term, value, (int)strlen(value));
    itermAfterOutput(ih);
  }
  return 0;
}

static int itermSetWriteDataAttrib(Ihandle* ih, const char* value)
{
  int size = iupAttribGetInt(ih, "WRITEDATASIZE");
  if (value && size > 0)
  {
    iupTermParseBytes(&ih->data->term, value, size);
    itermAfterOutput(ih);
  }
  return 0;
}

static int itermSetInputAttrib(Ihandle* ih, const char* value)
{
  if (value && value[0])
    itermSendInputFrom(ih, "INPUT", value, (int)strlen(value));
  return 0;
}

static int itermSetInputDataAttrib(Ihandle* ih, const char* value)
{
  int size = iupAttribGetInt(ih, "INPUTDATASIZE");
  if (value && size > 0)
    itermSendInputFrom(ih, "INPUT", value, size);
  return 0;
}

static char* itermGetInputSourceAttrib(Ihandle* ih)
{
  return (char*)ih->data->input_source;
}

static int itermSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    iupTermParseBytes(&ih->data->term, value, (int)strlen(value));
    iupTermParseBytes(&ih->data->term, "\r\n", 2);
    itermAfterOutput(ih);
  }
  return 0;
}

static char* itermGetColumnsAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->term.cols);
}

static char* itermGetLinesAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->term.rows);
}

static int itermSetFgColorAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  t->def_fg = itermPackColor(value, t->def_fg);
  iupTermScreenDamageAll(t);
  itermRedraw(ih);
  return 1;
}

static int itermSetBgColorAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  t->def_bg = itermPackColor(value, t->def_bg);
  iupTermScreenDamageAll(t);
  itermRedraw(ih);
  return 1;
}

static int itermSetColorAttrib(Ihandle* ih, int index, const char* value)
{
  Iterm* t = &ih->data->term;
  if (index >= 0 && index < 16)
  {
    t->palette[index] = itermPackColor(value, t->palette[index]);
    itermRedraw(ih);
  }
  return 1;
}

static char* itermGetColorAttrib(Ihandle* ih, int index)
{
  Iterm* t = &ih->data->term;
  if (index >= 0 && index < 16)
  {
    unsigned int c = t->palette[index];
    return iupStrReturnStrf("%d %d %d", (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
  }
  return NULL;
}

static int itermSetCursorStyleAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  if (iupStrEqualNoCase(value, "BAR"))
    t->cursor_style = ITERM_CURSOR_BAR;
  else if (iupStrEqualNoCase(value, "UNDERLINE"))
    t->cursor_style = ITERM_CURSOR_UNDERLINE;
  else
    t->cursor_style = ITERM_CURSOR_BLOCK;
  itermRedraw(ih);
  return 1;
}

static char* itermGetCursorStyleAttrib(Ihandle* ih)
{
  switch (ih->data->term.cursor_style)
  {
  case ITERM_CURSOR_BAR: return "BAR";
  case ITERM_CURSOR_UNDERLINE: return "UNDERLINE";
  }
  return "BLOCK";
}

static int itermSetCursorBlinkAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  if (iupStrBoolean(value))
    t->modes |= ITERM_MODE_CURSORBLK;
  else
    t->modes &= ~ITERM_MODE_CURSORBLK;
  ih->data->blink_on = 1;
  itermRedraw(ih);
  return 1;
}

static char* itermGetCursorBlinkAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->term.modes & ITERM_MODE_CURSORBLK);
}

static int itermSetScrollbackLinesAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  int lines;
  if (iupStrToInt(value, &lines) && lines >= 0 && lines != t->sb_max)
  {
    iupTermScreenClearScrollback(t);
    free(t->sb);
    t->sb = lines > 0 ? (ItermLine*)malloc(lines * sizeof(ItermLine)) : NULL;
    t->sb_max = lines;
    ih->data->view_offset = 0;
    itermUpdateScrollbar(ih);
    itermRedraw(ih);
  }
  return 0;
}

static char* itermGetScrollbackLinesAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->term.sb_max);
}

static char* itermGetSelectedTextAttrib(Ihandle* ih)
{
  char* text = itermSelectionText(ih);
  char* ret;
  if (!text)
    return NULL;
  ret = iupStrReturnStr(text);
  free(text);
  return ret;
}

static int itermSetClipboardAttrib(Ihandle* ih, const char* value)
{
  if (iupStrEqualNoCase(value, "COPY"))
    itermCopySelection(ih);
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    char* text = itermGetClipboard();
    if (text)
    {
      itermPasteText(ih, text);
      free(text);
    }
  }
  return 0;
}

static int itermSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (value && value[0])
    itermPasteText(ih, value);
  return 0;
}

static void itermShowLine(Ihandle* ih, int line_id)
{
  Iterm* t = &ih->data->term;
  int g = line_id - (t->sb_pushed - t->sb_count);
  int top = t->sb_count - ih->data->view_offset;

  if (t->modes & ITERM_MODE_ALTSCREEN)
    return;
  if (g < top)
    ih->data->view_offset = t->sb_count - g;
  else if (g > top + t->rows - 1)
    ih->data->view_offset = t->sb_count - g + t->rows - 1;
  if (ih->data->view_offset < 0) ih->data->view_offset = 0;
  if (ih->data->view_offset > t->sb_count) ih->data->view_offset = t->sb_count;
  itermUpdateScrollbar(ih);
}

static void itermSelectLastOutput(Ihandle* ih)
{
  int first = itermFirstLineId(ih), last = itermLastLineId(ih);
  int start, end;

  ih->data->sel_valid = 0;
  for (start = last; start >= first; start--)
  {
    if (itermLineById(ih, start)->mark & ITERM_MARK_OUTPUT)
      break;
  }
  if (start < first)
    return;

  for (end = start; end <= last; end++)
  {
    ItermLine* line = itermLineById(ih, end);
    if ((line->mark & ITERM_MARK_DONE) || (end > start && (line->mark & ITERM_MARK_PROMPT)))
      break;
  }
  if (end <= start)
    return;

  ih->data->sel_valid = 1;
  ih->data->sel_dragging = 0;
  ih->data->sel_mode = ITERM_SEL_LINE;
  ih->data->sel_anchor_line = ih->data->sel_start_line = start;
  ih->data->sel_anchor_col = ih->data->sel_start_col = 0;
  ih->data->sel_end_line = end - 1;
  ih->data->sel_end_col = ih->data->term.cols;
  itermShowLine(ih, start);
}

static int itermSetSelectionAttrib(Ihandle* ih, const char* value)
{
  if (iupStrEqualNoCase(value, "ALL"))
  {
    Iterm* t = &ih->data->term;
    ih->data->sel_valid = 1;
    ih->data->sel_mode = ITERM_SEL_LINE;
    ih->data->sel_start_line = t->sb_pushed - t->sb_count;
    ih->data->sel_start_col = 0;
    ih->data->sel_end_line = t->sb_pushed + t->rows - 1;
    ih->data->sel_end_col = t->cols;
  }
  else if (iupStrEqualNoCase(value, "NONE"))
    ih->data->sel_valid = 0;
  else if (iupStrEqualNoCase(value, "LASTOUTPUT"))
    itermSelectLastOutput(ih);
  else
    return 0;

  itermRedraw(ih);
  return 0;
}

static int itermSetScrollToPromptAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  int first = itermFirstLineId(ih), last = itermLastLineId(ih);
  int top = itermVisibleLineId(ih, 0);
  int next = iupStrEqualNoCase(value, "NEXT");
  int id;

  if ((t->modes & ITERM_MODE_ALTSCREEN) || (!next && !iupStrEqualNoCase(value, "PREVIOUS")))
    return 0;

  for (id = next ? top + 1 : top - 1; id >= first && id <= last; id += next ? 1 : -1)
  {
    if (itermLineById(ih, id)->mark & ITERM_MARK_PROMPT)
    {
      ih->data->view_offset = t->sb_count - (id - (t->sb_pushed - t->sb_count));
      if (ih->data->view_offset < 0) ih->data->view_offset = 0;
      if (ih->data->view_offset > t->sb_count) ih->data->view_offset = t->sb_count;
      itermUpdateScrollbar(ih);
      itermRedraw(ih);
      break;
    }
  }
  return 0;
}

static char* itermGetCurrentDirAttrib(Ihandle* ih)
{
  return iupAttribGet(ih, "_IUPTERM_CURRENTDIR");
}

static char* itermGetCurrentHostAttrib(Ihandle* ih)
{
  return iupAttribGet(ih, "_IUPTERM_CURRENTHOST");
}

static char* itermGetLineValueAttrib(Ihandle* ih, int id)
{
  Iterm* t = &ih->data->term;
  ItermLine* line;
  char* out;
  int c, last = -1, len = 0;

  if (id >= 0)
  {
    if (id >= t->rows)
      return NULL;
    line = iupTermScreenLine(t, id);
  }
  else
  {
    if (-id > t->sb_count)
      return NULL;
    line = iupTermScreenHistoryLine(t, t->sb_count + id);
  }

  for (c = 0; c < line->ncells; c++)
  {
    if (line->cells[c].cp != 0)
      last = c;
  }

  out = iupStrGetMemory((last + 1) * ITERM_CELL_TEXT_MAX + 1);
  for (c = 0; c <= last; c++)
  {
    if (line->cells[c].flags & ITERM_FL_WIDECONT)
      continue;
    len += iupTermCellText(t, &line->cells[c], out + len);
  }
  out[len] = 0;
  return out;
}

static char* itermGetHistoryLinesAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->term.sb_count);
}

static void itermRedrawAll(Ihandle* ih)
{
  if (ih->handle)
  {
    iupTermScreenDamageAll(&ih->data->term);
    itermRedraw(ih);
  }
}

static int itermSetCursorColorAttrib(Ihandle* ih, const char* value)
{
  ih->data->cursor_color = itermPackColor(value, ITERM_NOCOLOR);
  itermRedrawAll(ih);
  return 1;
}

static int itermSetPsColorAttrib(Ihandle* ih, const char* value)
{
  ih->data->sel_bg = itermPackColor(value, ITERM_NOCOLOR);
  itermRedrawAll(ih);
  return 1;
}

static int itermSetTextPsColorAttrib(Ihandle* ih, const char* value)
{
  ih->data->sel_fg = itermPackColor(value, ITERM_NOCOLOR);
  itermRedrawAll(ih);
  return 1;
}

static int itermSetGraphicsAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  t->graphics = iupStrBoolean(value);
  if (!t->graphics)
  {
    iupTermImageReset(t);
    if (ih->handle)
      IupUpdate(ih);
  }
  return 1;
}

static int itermSetGraphicsMemoryAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  int mb = 0;
  if (!iupStrToInt(value, &mb) || mb < 1)
    return 0;
  t->img_quota = (double)mb * 1024 * 1024;
  if (t->img_bytes > t->img_quota)
  {
    iupTermImageEnforceQuota(t, NULL);
    if (ih->handle)
      IupUpdate(ih);
  }
  return 1;
}

static int itermSetBoldBrightAttrib(Ihandle* ih, const char* value)
{
  ih->data->term.bold_bright = iupStrBoolean(value);
  return 1;
}

static int itermSetPaddingAttrib(Ihandle* ih, const char* value)
{
  int x = 0, y = 0;
  iupStrToIntInt(value, &x, &y, 'x');
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  ih->data->pad_x = x;
  ih->data->pad_y = y;
  if (ih->handle)
  {
    itermUpdateGrid(ih);
    itermRedrawAll(ih);
  }
  return 1;
}

static char* itermGetPaddingAttrib(Ihandle* ih)
{
  return iupStrReturnIntInt(ih->data->pad_x, ih->data->pad_y, 'x');
}

static int itermPosCompare(int l0, int c0, int l1, int c1)
{
  if (l0 != l1)
    return l0 < l1 ? -1 : 1;
  if (c0 != c1)
    return c0 < c1 ? -1 : 1;
  return 0;
}

static void itermFind(Ihandle* ih)
{
  int up = !iupStrEqualNoCase(iupAttribGetStr(ih, "FINDDIRECTION"), "DOWN");
  int matchcase = ih->data->find_case;
  int first = itermFirstLineId(ih), last = itermLastLineId(ih);
  int max_lines = last - first + 1;
  int has_start = 0, start_line = 0, start_col = 0;
  int line_id, start_logical, phase = 0, found = -1, guard = max_lines + 2;
  unsigned int* pat = ih->data->find_pat;
  int n = ih->data->find_len;
  ItermText tx;

  if (ih->data->sel_valid)
  {
    int l1, c1;
    itermSelBounds(ih, &start_line, &start_col, &l1, &c1);
    has_start = (start_line >= first && start_line <= last);
  }

  if (has_start)
    line_id = itermLogicalStart(ih, start_line, max_lines);
  else
    line_id = up ? itermLogicalStart(ih, last, max_lines) : first;
  start_logical = line_id;

  memset(&tx, 0, sizeof(ItermText));
  while (n > 0 && guard-- > 0)
  {
    int i;
    itermTextBuild(ih, &tx, line_id, max_lines);

    for (i = up ? tx.count - n : 0; i >= 0 && i + n <= tx.count; i += up ? -1 : 1)
    {
      if (has_start && phase != 1)
      {
        int cmp = itermPosCompare(tx.chars[i].line_id, tx.chars[i].col, start_line, start_col);
        if (phase == 0 && (up ? cmp >= 0 : cmp <= 0))
          continue;
        if (phase == 2 && (up ? cmp < 0 : cmp > 0))
          break;
      }
      if (itermTextMatch(&tx, i, pat, n, matchcase))
      {
        found = i;
        break;
      }
    }
    if (found >= 0)
      break;

    if (up)
      line_id = itermLogicalStart(ih, line_id <= first ? last : line_id - 1, max_lines);
    else
      line_id = tx.last_id + 1 > last ? first : tx.last_id + 1;

    if (line_id == start_logical)
    {
      if (!has_start || phase == 2)
        break;
      phase = 2;
    }
    else
      phase = 1;
  }

  if (found >= 0)
  {
    ItermTextChar* end = &tx.chars[found + n - 1];
    ih->data->sel_valid = 1;
    ih->data->sel_dragging = 0;
    ih->data->sel_mode = ITERM_SEL_CHAR;
    ih->data->sel_anchor_line = ih->data->sel_start_line = tx.chars[found].line_id;
    ih->data->sel_anchor_col = ih->data->sel_start_col = tx.chars[found].col;
    ih->data->sel_end_line = end->line_id;
    ih->data->sel_end_col = end->col + end->width;
    itermShowLine(ih, tx.chars[found].line_id);
  }
  else
    ih->data->sel_valid = 0;

  free(tx.chars);
  itermRedraw(ih);
}

static int itermSetFindAttrib(Ihandle* ih, const char* value)
{
  int k;

  free(ih->data->find_pat);
  ih->data->find_pat = NULL;
  ih->data->find_len = 0;

  if (!value || !value[0])
  {
    iupAttribSet(ih, "FIND", NULL);
    itermRedraw(ih);
    return 0;
  }

  ih->data->find_pat = (unsigned int*)malloc((strlen(value) + 1) * sizeof(unsigned int));
  if (!ih->data->find_pat)
    return 0;
  ih->data->find_len = itermUtf8Decode(value, ih->data->find_pat);
  ih->data->find_case = iupAttribGetBoolean(ih, "FINDMATCHCASE");
  if (!ih->data->find_case)
  {
    for (k = 0; k < ih->data->find_len; k++)
      ih->data->find_pat[k] = itermFoldCase(ih->data->find_pat[k]);
  }

  itermFind(ih);
  return 1;
}

static char* itermGetFindCountAttrib(Ihandle* ih)
{
  int first = itermFirstLineId(ih), last = itermLastLineId(ih);
  int n = ih->data->find_len, count = 0, line_id = first;
  ItermText tx;

  if (n <= 0)
    return iupStrReturnInt(0);

  memset(&tx, 0, sizeof(ItermText));
  while (line_id <= last)
  {
    int i = 0;
    itermTextBuild(ih, &tx, line_id, last - line_id + 1);
    while (i + n <= tx.count)
    {
      if (itermTextMatch(&tx, i, ih->data->find_pat, n, ih->data->find_case))
      {
        count++;
        i += n;
      }
      else
        i++;
    }
    line_id = tx.last_id + 1;
  }
  free(tx.chars);
  return iupStrReturnInt(count);
}

static int itermSetResetAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  (void)value;
  iupTermScreenClearScrollback(t);
  iupTermScreenReset(t);
  ih->data->sel_valid = 0;
  ih->data->view_offset = 0;
  itermUpdateScrollbar(ih);
  itermRedraw(ih);
  return 0;
}

static int itermSetClearScreenAttrib(Ihandle* ih, const char* value)
{
  Iterm* t = &ih->data->term;
  (void)value;
  iupTermScreenEraseDisplay(t, 2);
  iupTermScreenSetCursor(t, 0, 0);
  itermRedraw(ih);
  return 0;
}

static int itermSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;
  if (ih->handle)
  {
    itermUpdateFontInfo(ih, value);
    itermUpdateGrid(ih);
    iupTermScreenDamageAll(&ih->data->term);
    itermRedraw(ih);
  }
  return 1;
}

/*****************************************************************************/

static void itermPtyDetach(Ihandle* ih)
{
  if (ih->data->pty_timer)
    IupSetAttribute(ih->data->pty_timer, "RUN", "NO");
  if (ih->data->pty_watch)
    IupSetAttribute(ih->data->pty_watch, "RUN", "NO");

  if (ih->data->pty)
  {
    iupTermPtyClose(ih->data->pty);
    ih->data->pty = NULL;
  }
  ih->data->pty_eof = 0;
}

static int itermPtyReadAvailable(Ihandle* ih)
{
  char buf[ITERM_PTY_CHUNK];
  int total = 0;

  while (!ih->data->pty_eof)
  {
    int n = iupTermPtyRead(ih->data->pty, buf, sizeof(buf));
    if (n > 0)
    {
      IFnsi cb = (IFnsi)IupGetCallback(ih, "OUTPUT_CB");
      if (cb)
      {
        int ret = cb(ih, buf, n);
        if (!iupObjectCheck(ih))
          return 0;
        if (ret == IUP_CLOSE)
          IupExitLoop();
      }
      iupTermParseBytes(&ih->data->term, buf, n);
      total += n;
      if (total >= ITERM_PTY_MAXREAD || !ih->data->pty)
        break;
      continue;
    }
    if (n < 0)
      ih->data->pty_eof = 1;
    break;
  }

  if (total)
  {
    if (iupdrvGetTickCount() - ih->data->last_paint >= ITERM_PTY_RATE)
    {
      ih->data->output_pending = 0;
      itermAfterOutput(ih);
    }
    else
    {
      ih->data->output_pending = 1;
      if (ih->data->paint_timer && !IupGetInt(ih->data->paint_timer, "RUN"))
        IupSetAttribute(ih->data->paint_timer, "RUN", "YES");
    }
  }
  return total;
}

static int itermPtyTimer_CB(Ihandle* timer)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(timer, "_IUPTERM_IH");

  if (!ih || !ih->data->pty)
    return IUP_DEFAULT;

  itermPtyReadAvailable(ih);
  if (!iupObjectCheck(ih) || !ih->data->pty)
    return IUP_DEFAULT;

  /* the child can still be running after it closed the terminal, so keep polling for its status */
  if (ih->data->pty_eof)
  {
    int status = 0;
    if (iupTermPtyCheckExit(ih->data->pty, &status))
    {
      IFni cb;
      itermPtyDetach(ih);
      cb = (IFni)IupGetCallback(ih, "EXECEXIT_CB");
      if (cb && cb(ih, status) == IUP_CLOSE)
        IupExitLoop();
    }
  }

  return IUP_DEFAULT;
}

static void itermPtyStartTimer(Ihandle* ih)
{
  if (!ih->data->pty_timer)
  {
    ih->data->pty_timer = IupTimer();
    IupSetInt(ih->data->pty_timer, "TIME", ITERM_PTY_RATE);
    iupAttribSet(ih->data->pty_timer, "_IUPTERM_IH", (char*)ih);
    IupSetCallback(ih->data->pty_timer, "ACTION_CB", (Icallback)itermPtyTimer_CB);
  }
  IupSetAttribute(ih->data->pty_timer, "RUN", "YES");
}

static int itermPtyWatch_CB(Ihandle* watch)
{
  Ihandle* ih = (Ihandle*)iupAttribGet(watch, "_IUPTERM_IH");
  int total;

  if (!ih || !ih->data->pty)
    return IUP_DEFAULT;

  total = itermPtyReadAvailable(ih);
  if (!iupObjectCheck(ih) || !ih->data->pty)
    return IUP_DEFAULT;

  if (total && ih->handle && !(ih->data->term.modes & ITERM_MODE_SYNC) &&
      iupdrvGetTickCount() - ih->data->last_paint >= ITERM_PTY_RATE)
    IupRedraw(ih, 0);

  if (ih->data->pty_eof)
  {
    IupSetAttribute(watch, "RUN", "NO");
    itermPtyStartTimer(ih);
  }
  return IUP_DEFAULT;
}

static int itermSetExecAttrib(Ihandle* ih, const char* value)
{
  char error[256] = "";
  ItermPty* pty;

  if (!ih->handle)
  {
    iupAttribSetStr(ih, "_IUPTERM_EXEC", value ? value : "");
    return 0;
  }

  itermPtyDetach(ih);
  iupAttribSet(ih, "_IUPTERM_PTYERROR", NULL);

  pty = iupTermPtyStart(value, iupAttribGet(ih, "EXECDIR"), IupGetAttribute(ih, "TERMNAME"), ih->data->term.cols, ih->data->term.rows,
                        ih->data->term.cols * ih->data->term.cell_w, ih->data->term.rows * ih->data->term.cell_h,
                        iupAttribGetBoolean(ih, "SHELLINTEGRATION"), error, sizeof(error));
  if (!pty)
  {
    iupAttribSetStr(ih, "_IUPTERM_PTYERROR", error);
    return 0;
  }

  ih->data->pty = pty;

  if (iupTermPtyFd(pty) >= 0)
  {
    if (!ih->data->pty_watch)
    {
      ih->data->pty_watch = IupFdWatch();
      iupAttribSet(ih->data->pty_watch, "_IUPTERM_IH", (char*)ih);
      IupSetCallback(ih->data->pty_watch, "ACTION_CB", (Icallback)itermPtyWatch_CB);
    }
    IupSetInt(ih->data->pty_watch, "FD", iupTermPtyFd(pty));
    IupSetAttribute(ih->data->pty_watch, "RUN", "YES");
    if (IupGetInt(ih->data->pty_watch, "RUN"))
      return 0;
  }

  itermPtyStartTimer(ih);
  return 0;
}

static int itermSetKillAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->pty)
    iupTermPtyKill(ih->data->pty, iupStrEqualNoCase(value, "FORCE"));
  return 0;
}

static char* itermGetPtyPidAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->pty ? (int)iupTermPtyGetPid(ih->data->pty) : -1);
}

static char* itermGetPtyErrorAttrib(Ihandle* ih)
{
  return iupAttribGet(ih, "_IUPTERM_PTYERROR");
}

static char* itermGetAvailableAttrib(Ihandle* ih)
{
  (void)ih;
  return iupStrReturnBoolean(iupTermPtyAvailable());
}

static int itermMapMethod(Ihandle* ih)
{
  itermUpdateFontInfo(ih, NULL);

  ih->data->blink_timer = IupTimer();
  IupSetAttribute(ih->data->blink_timer, "TIME", "500");
  iupAttribSet(ih->data->blink_timer, "_IUPTERM_IH", (char*)ih);
  IupSetCallback(ih->data->blink_timer, "ACTION_CB", itermBlinkTimer_CB);

  ih->data->sync_timer = IupTimer();
  IupSetAttribute(ih->data->sync_timer, "TIME", "1000");
  iupAttribSet(ih->data->sync_timer, "_IUPTERM_IH", (char*)ih);
  IupSetCallback(ih->data->sync_timer, "ACTION_CB", itermSyncTimer_CB);

  ih->data->size_timer = IupTimer();
  iupAttribSet(ih->data->size_timer, "_IUPTERM_IH", (char*)ih);
  IupSetCallback(ih->data->size_timer, "ACTION_CB", itermSizeTimer_CB);

  ih->data->paint_timer = IupTimer();
  IupSetInt(ih->data->paint_timer, "TIME", ITERM_PTY_RATE);
  iupAttribSet(ih->data->paint_timer, "_IUPTERM_IH", (char*)ih);
  IupSetCallback(ih->data->paint_timer, "ACTION_CB", itermPaintTimer_CB);

  itermUpdateScrollbar(ih);

  {
    char* exec = iupAttribGet(ih, "_IUPTERM_EXEC");
    if (exec)
    {
      itermSetExecAttrib(ih, exec[0] ? exec : NULL);
      iupAttribSet(ih, "_IUPTERM_EXEC", NULL);
    }
  }
  return IUP_NOERROR;
}

static void itermDestroyMethod(Ihandle* ih)
{
  itermPtyDetach(ih);
  if (ih->data->pty_timer)
    IupDestroy(ih->data->pty_timer);
  if (ih->data->pty_watch)
    IupDestroy(ih->data->pty_watch);
  if (ih->data->blink_timer)
    IupDestroy(ih->data->blink_timer);
  if (ih->data->sync_timer)
    IupDestroy(ih->data->sync_timer);
  if (ih->data->size_timer)
    IupDestroy(ih->data->size_timer);
  if (ih->data->paint_timer)
    IupDestroy(ih->data->paint_timer);
  iupTermScreenRelease(&ih->data->term);
  free(ih->data->find_pat);
}

static void itermComputeNaturalSizeMethod(Ihandle* ih, int* w, int* h, int* children_expand)
{
  int cols = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  int rows = iupAttribGetInt(ih, "VISIBLELINES");
  int ch_h;

  if (cols <= 0) cols = 80;
  if (rows <= 0) rows = 24;

  itermUpdateFontInfo(ih, NULL);
  ch_h = ih->data->ch_h;

  *w = itermColX(ih, cols) + ih->data->pad_x;
  *h = rows * ch_h + 2 * ih->data->pad_y;

  {
    int sb = iupBaseGetScrollbar(ih);
    if (sb & IUP_SB_VERT)
      *w += iupdrvGetScrollbarSize();
    if (sb & IUP_SB_HORIZ)
      *h += iupdrvGetScrollbarSize();
  }
  (void)children_expand;
}

static int itermCreateMethod(Ihandle* ih, void** params)
{
  Iterm* t;
  (void)params;

  free(ih->data);
  ih->data = iupALLOCCTRLDATA();

  t = &ih->data->term;
  iupTermScreenInit(t, 80, 24, ITERM_DEF_SCROLLBACK);
  t->def_fg = itermPackColor(ITERM_DEF_FGCOLOR, t->def_fg);
  t->def_bg = itermPackColor(ITERM_DEF_BGCOLOR, t->def_bg);
  iupTermScreenReset(t);

  t->cb.response = itermModelResponse;
  t->cb.bell = itermModelBell;
  t->cb.title = itermModelTitle;
  t->cb.clipboard = itermModelClipboard;
  t->cb.command = itermModelCommand;
  t->cb.cwd = itermModelCwd;
  t->cb.decode = itermModelDecode;
  t->cb.image_free = itermModelImageFree;
  t->cb_user = ih;

  ih->data->blink_on = 1;
  ih->data->mouse_col = -1;
  ih->data->mouse_row = -1;
  strcpy(ih->data->font_face, "Courier");
  ih->data->font_size = 10;
  ih->data->ch_w = 8;
  ih->data->ch_wf = 8;
  ih->data->ch_h = 16;
  ih->data->pad_x = 2;
  ih->data->pad_y = 2;
  ih->data->cursor_color = ITERM_NOCOLOR;
  ih->data->sel_bg = ITERM_NOCOLOR;
  ih->data->sel_fg = ITERM_NOCOLOR;

  IupSetAttribute(ih, "SCROLLBAR", "VERTICAL");
  IupSetAttribute(ih, "FONT", "Courier, 10");

  IupSetCallback(ih, "ACTION", (Icallback)itermRedraw_CB);
  IupSetCallback(ih, "RESIZE_CB", (Icallback)itermResize_CB);
  IupSetCallback(ih, "SCROLL_CB", (Icallback)itermScroll_CB);
  IupSetCallback(ih, "FOCUS_CB", (Icallback)itermFocus_CB);
  IupSetCallback(ih, "BUTTON_CB", (Icallback)itermButton_CB);
  IupSetCallback(ih, "MOTION_CB", (Icallback)itermMotion_CB);
  IupSetCallback(ih, "WHEEL_CB", (Icallback)itermWheel_CB);
  IupSetCallback(ih, "LEAVEWINDOW_CB", (Icallback)itermLeaveWindow_CB);
  IupSetCallback(ih, "K_ANY", (Icallback)itermKAny_CB);
  IupSetCallback(ih, "TEXTINPUT_CB", (Icallback)itermTextInput_CB);

  return IUP_NOERROR;
}

Iclass* iupTerminalNewClass(void)
{
  Iclass* ic = iupClassNew(iupRegisterFindClass("canvas"));

  ic->name = "terminal";
  ic->format = NULL;
  ic->nativetype = IUP_TYPECANVAS;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 1;
  ic->has_attrib_id = 1;

  ic->New = iupTerminalNewClass;
  ic->Create = itermCreateMethod;
  ic->Destroy = itermDestroyMethod;
  ic->Map = itermMapMethod;
  ic->ComputeNaturalSize = itermComputeNaturalSizeMethod;

  iupClassRegisterCallback(ic, "INPUT_CB", "si");
  iupClassRegisterCallback(ic, "OUTPUT_CB", "si");
  iupClassRegisterCallback(ic, "TITLECHANGED_CB", "s");
  iupClassRegisterCallback(ic, "BELL_CB", "");
  iupClassRegisterCallback(ic, "TERMSIZE_CB", "ii");
  iupClassRegisterCallback(ic, "EXECEXIT_CB", "i");
  iupClassRegisterCallback(ic, "RIGHTCLICK_CB", "ii");
  iupClassRegisterCallback(ic, "LINK_CB", "s");
  iupClassRegisterCallback(ic, "COMMANDEXIT_CB", "i");
  iupClassRegisterCallback(ic, "DIRCHANGED_CB", "s");

  iupClassRegisterReplaceAttribDef(ic, "BORDER", "NO", NULL);
  iupClassRegisterReplaceAttribFlags(ic, "BORDER", IUPAF_READONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "WRITE", NULL, itermSetWriteAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", NULL, itermSetAppendAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WRITEDATA", NULL, itermSetWriteDataAttrib, NULL, NULL, IUPAF_NO_STRING | IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WRITEDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INPUT", NULL, itermSetInputAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INPUTDATA", NULL, itermSetInputDataAttrib, NULL, NULL, IUPAF_NO_STRING | IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INPUTDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INPUTSOURCE", itermGetInputSourceAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BACKSPACEKEY", NULL, NULL, IUPAF_SAMEASSYSTEM, "DEL", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DELETEKEY", NULL, NULL, IUPAF_SAMEASSYSTEM, "SEQUENCE", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALTKEY", NULL, NULL, IUPAF_SAMEASSYSTEM, "ESCAPE", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COLUMNS", itermGetColumnsAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINES", itermGetLinesAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VISIBLECOLUMNS", NULL, NULL, IUPAF_SAMEASSYSTEM, "80", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VISIBLELINES", NULL, NULL, IUPAF_SAMEASSYSTEM, "24", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLBACKLINES", itermGetScrollbackLinesAttrib, itermSetScrollbackLinesAttrib, IUPAF_SAMEASSYSTEM, "5000", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CURSORSTYLE", itermGetCursorStyleAttrib, itermSetCursorStyleAttrib, IUPAF_SAMEASSYSTEM, "BLOCK", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CURSORBLINK", itermGetCursorBlinkAttrib, itermSetCursorBlinkAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLONOUTPUT", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLONKEY", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OPTIONASMETA", NULL, NULL, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALLOWOSC52", NULL, NULL, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESET", NULL, itermSetResetAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLEARSCREEN", NULL, itermSetClearScreenAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "EXEC", NULL, itermSetExecAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "KILL", NULL, itermSetKillAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PTYPID", itermGetPtyPidAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PTYERROR", itermGetPtyErrorAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AVAILABLE", itermGetAvailableAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "EXECDIR", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SHELLINTEGRATION", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CURRENTDIR", itermGetCurrentDirAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CURRENTHOST", itermGetCurrentHostAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "LINEVALUE", itermGetLineValueAttrib, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HISTORYLINES", itermGetHistoryLinesAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPROMPT", NULL, itermSetScrollToPromptAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RESIZEDELAY", NULL, NULL, IUPAF_SAMEASSYSTEM, "100", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TERMNAME", NULL, NULL, IUPAF_SAMEASSYSTEM, "xterm-256color", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", itermGetSelectedTextAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", NULL, itermSetSelectionAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPBOARD", NULL, itermSetClipboardAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", NULL, itermSetInsertAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOCOPY", NULL, NULL, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DETECTLINKS", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FIND", NULL, itermSetFindAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FINDDIRECTION", NULL, NULL, IUPAF_SAMEASSYSTEM, "UP", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FINDMATCHCASE", NULL, NULL, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FINDCOUNT", itermGetFindCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FINDHLCOLOR", NULL, NULL, IUPAF_SAMEASSYSTEM, "255 200 60", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CURSORCOLOR", NULL, itermSetCursorColorAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PSCOLOR", NULL, itermSetPsColorAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTPSCOLOR", NULL, itermSetTextPsColorAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BOLDBRIGHT", NULL, itermSetBoldBrightAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "GRAPHICS", NULL, itermSetGraphicsAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "GRAPHICSMEMORY", NULL, itermSetGraphicsMemoryAttrib, IUPAF_SAMEASSYSTEM, "320", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PADDING", itermGetPaddingAttrib, itermSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "2x2", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "COLOR", itermGetColorAttrib, itermSetColorAttrib, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, itermSetFgColorAttrib, IUPAF_SAMEASSYSTEM, ITERM_DEF_FGCOLOR, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, itermSetBgColorAttrib, IUPAF_SAMEASSYSTEM, ITERM_DEF_BGCOLOR, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FONT", NULL, itermSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NO_SAVE | IUPAF_NOT_MAPPED);

  return ic;
}

IUP_API Ihandle* IupTerminal(void)
{
  return IupCreate("terminal");
}
