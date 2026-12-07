/** \file
 * \brief Terminal Control escape sequence parser.
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iup_terminal.h"

enum {
  IPSTATE_GROUND,
  IPSTATE_ESC,
  IPSTATE_ESC2,
  IPSTATE_CSI,
  IPSTATE_OSC,
  IPSTATE_STR,
  IPSTATE_DCS,
  IPSTATE_SIXEL,
  IPSTATE_APC,
  IPSTATE_KITTY,
  IPSTATE_ITERM
};

/* DEC Special Graphics, 0x5F..0x7E */
static const unsigned short iterm_decgraph[] = {
  0x00A0, 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0x00B0,
  0x00B1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C, 0x2514, 0x253C,
  0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534,
  0x252C, 0x2502, 0x2264, 0x2265, 0x03C0, 0x2260, 0x00A3, 0x00B7
};

void iupTermParseInit(Iterm* t)
{
  t->pstate = IPSTATE_GROUND;
  t->utf8_more = 0;
  t->osc_len = 0;
  t->osc_esc = 0;
  t->last_cp = 0;
}

static void itermRespond(Iterm* t, const char* str)
{
  if (t->cb.response)
    t->cb.response(t->cb_user, str, (int)strlen(str));
}

static int itermCsiArg(Iterm* t, int i, int def)
{
  if (i >= t->csi_argc || t->csi_args[i] < 0)
    return def;
  return t->csi_args[i];
}

static void itermPutChar(Iterm* t, unsigned int cp)
{
  if (t->charset[t->charset_gl] && cp >= 0x5F && cp <= 0x7E)
    cp = iterm_decgraph[cp - 0x5F];
  iupTermScreenPutChar(t, cp);
  t->last_cp = cp;
}

static void itermSetMode(Iterm* t, unsigned int mode, int set)
{
  if (set)
    t->modes |= mode;
  else
    t->modes &= ~mode;
}

static void itermDecMode(Iterm* t, int mode, int set)
{
  switch (mode)
  {
  case 1: itermSetMode(t, ITERM_MODE_CKM, set); break;
  case 6:
    itermSetMode(t, ITERM_MODE_ORIGIN, set);
    iupTermScreenSetCursor(t, 0, 0);
    break;
  case 7: itermSetMode(t, ITERM_MODE_AUTOWRAP, set); break;
  case 12: itermSetMode(t, ITERM_MODE_CURSORBLK, set); break;
  case 66: itermSetMode(t, ITERM_MODE_KEYPAD, set); break;
  case 25:
    itermSetMode(t, ITERM_MODE_CURSORVIS, set);
    iupTermScreenDamageAll(t);
    break;
  case 47:
    iupTermScreenSetAltScreen(t, set, 0, 0);
    break;
  case 1047:
    iupTermScreenSetAltScreen(t, set, 0, set);
    break;
  case 1048:
    if (set) iupTermScreenSaveCursor(t);
    else iupTermScreenRestoreCursor(t);
    break;
  case 1049:
    iupTermScreenSetAltScreen(t, set, 1, set);
    break;
  case 1000:
    itermSetMode(t, ITERM_MODE_MOUSE_CLK, set);
    if (set)
      t->modes &= ~(ITERM_MODE_MOUSE_DRAG | ITERM_MODE_MOUSE_ANY);
    break;
  case 1002:
    itermSetMode(t, ITERM_MODE_MOUSE_CLK, set);
    itermSetMode(t, ITERM_MODE_MOUSE_DRAG, set);
    if (set)
      t->modes &= ~ITERM_MODE_MOUSE_ANY;
    break;
  case 1003:
    itermSetMode(t, ITERM_MODE_MOUSE_CLK, set);
    itermSetMode(t, ITERM_MODE_MOUSE_DRAG, set);
    itermSetMode(t, ITERM_MODE_MOUSE_ANY, set);
    break;
  case 1004: itermSetMode(t, ITERM_MODE_FOCUS, set); break;
  case 1006: itermSetMode(t, ITERM_MODE_MOUSE_SGR, set); break;
  case 2004: itermSetMode(t, ITERM_MODE_BRACKPASTE, set); break;
  case 2026: itermSetMode(t, ITERM_MODE_SYNC, set); break;
  case 2027: itermSetMode(t, ITERM_MODE_GRAPHEME, set); t->gc_valid = 0; break;
  case 80: itermSetMode(t, ITERM_MODE_SIXELDM, set); break;
  case 1070: itermSetMode(t, ITERM_MODE_SIXELPRIV, set); break;
  case 8452: itermSetMode(t, ITERM_MODE_SIXELRIGHT, set); break;
  }
}

static int itermDecModeState(Iterm* t, int mode)
{
  unsigned int flag;
  switch (mode)
  {
  case 1: flag = ITERM_MODE_CKM; break;
  case 6: flag = ITERM_MODE_ORIGIN; break;
  case 7: flag = ITERM_MODE_AUTOWRAP; break;
  case 12: flag = ITERM_MODE_CURSORBLK; break;
  case 25: flag = ITERM_MODE_CURSORVIS; break;
  case 66: flag = ITERM_MODE_KEYPAD; break;
  case 47:
  case 1047:
  case 1049: flag = ITERM_MODE_ALTSCREEN; break;
  case 1000: flag = ITERM_MODE_MOUSE_CLK; break;
  case 1002: flag = ITERM_MODE_MOUSE_DRAG; break;
  case 1003: flag = ITERM_MODE_MOUSE_ANY; break;
  case 1004: flag = ITERM_MODE_FOCUS; break;
  case 1006: flag = ITERM_MODE_MOUSE_SGR; break;
  case 2004: flag = ITERM_MODE_BRACKPASTE; break;
  case 2026: flag = ITERM_MODE_SYNC; break;
  case 2027: flag = ITERM_MODE_GRAPHEME; break;
  case 80: flag = ITERM_MODE_SIXELDM; break;
  case 1070: flag = ITERM_MODE_SIXELPRIV; break;
  case 8452: flag = ITERM_MODE_SIXELRIGHT; break;
  default: return 0;
  }
  return (t->modes & flag) ? 1 : 2;
}

static unsigned int iterm256Color(Iterm* t, int n)
{
  static const unsigned char cube[6] = { 0, 95, 135, 175, 215, 255 };
  if (n < 0) n = 0;
  if (n < 16)
    return t->palette[n];
  if (n < 232)
  {
    int v = n - 16;
    return ((unsigned int)cube[v / 36] << 16) |
           ((unsigned int)cube[(v / 6) % 6] << 8) |
           (unsigned int)cube[v % 6];
  }
  if (n < 256)
  {
    unsigned int g = 8 + 10 * (n - 232);
    return (g << 16) | (g << 8) | g;
  }
  return t->def_fg;
}

/* consumes 38/48 extended color args, returns count consumed after the introducer */
static int itermSgrExtColor(Iterm* t, int i, unsigned int* color)
{
  int kind = itermCsiArg(t, i + 1, 0);
  int subs = 0, j;
  for (j = i; j < t->csi_argc && t->csi_colon[j]; j++)
    subs++;
  if (kind == 5)
  {
    *color = iterm256Color(t, itermCsiArg(t, i + 2, 0));
    return subs > 0 ? subs : 2;
  }
  if (kind == 2)
  {
    int k = (subs >= 5) ? i + 3 : i + 2;
    unsigned int r = (unsigned int)itermCsiArg(t, k, 0) & 0xFF;
    unsigned int g = (unsigned int)itermCsiArg(t, k + 1, 0) & 0xFF;
    unsigned int b = (unsigned int)itermCsiArg(t, k + 2, 0) & 0xFF;
    *color = (r << 16) | (g << 8) | b;
    return subs > 0 ? subs : k + 2 - i;
  }
  return 0;
}

static void itermSgrUnderline(Iterm* t, int style)
{
  t->pen.flags = (unsigned short)((t->pen.flags & ~ITERM_FL_ULSTYLE) | ITERM_FL_UNDERLINE | (style << ITERM_FL_ULSTYLE_SHIFT));
}

static void itermSgr(Iterm* t)
{
  int i;
  if (t->csi_argc == 0)
  {
    t->pen.fg = t->def_fg;
    t->pen.bg = t->def_bg;
    t->pen.ul = 0;
    t->pen.flags = ITERM_FL_FG_DEFAULT | ITERM_FL_BG_DEFAULT;
    t->pen.fg_index = 0;
    return;
  }

  for (i = 0; i < t->csi_argc; i++)
  {
    int n = itermCsiArg(t, i, 0);
    switch (n)
    {
    case 0:
      t->pen.fg = t->def_fg;
      t->pen.bg = t->def_bg;
      t->pen.ul = 0;
      t->pen.flags = ITERM_FL_FG_DEFAULT | ITERM_FL_BG_DEFAULT;
      t->pen.fg_index = 0;
      break;
    case 1: t->pen.flags |= ITERM_FL_BOLD; break;
    case 2: t->pen.flags |= ITERM_FL_DIM; break;
    case 3: t->pen.flags |= ITERM_FL_ITALIC; break;
    case 4:
      if (t->csi_colon[i])
      {
        int style = itermCsiArg(t, i + 1, 1);
        i++;
        if (style == 0)
          t->pen.flags &= ~(ITERM_FL_UNDERLINE | ITERM_FL_ULSTYLE);
        else if (style == 2)
          itermSgrUnderline(t, ITERM_UL_DOUBLE);
        else if (style == 3)
          itermSgrUnderline(t, ITERM_UL_CURLY);
        else if (style == 4)
          itermSgrUnderline(t, ITERM_UL_DOTTED);
        else if (style == 5)
          itermSgrUnderline(t, ITERM_UL_DASHED);
        else
          itermSgrUnderline(t, ITERM_UL_SINGLE);
      }
      else
        itermSgrUnderline(t, ITERM_UL_SINGLE);
      break;
    case 7: t->pen.flags |= ITERM_FL_INVERSE; break;
    case 8: t->pen.flags |= ITERM_FL_HIDDEN; break;
    case 9: t->pen.flags |= ITERM_FL_STRIKE; break;
    case 21: itermSgrUnderline(t, ITERM_UL_DOUBLE); break;
    case 22: t->pen.flags &= ~(ITERM_FL_BOLD | ITERM_FL_DIM); break;
    case 23: t->pen.flags &= ~ITERM_FL_ITALIC; break;
    case 24: t->pen.flags &= ~(ITERM_FL_UNDERLINE | ITERM_FL_ULSTYLE); break;
    case 27: t->pen.flags &= ~ITERM_FL_INVERSE; break;
    case 28: t->pen.flags &= ~ITERM_FL_HIDDEN; break;
    case 29: t->pen.flags &= ~ITERM_FL_STRIKE; break;
    case 38:
      i += itermSgrExtColor(t, i, &t->pen.fg);
      t->pen.flags &= ~ITERM_FL_FG_DEFAULT;
      t->pen.fg_index = 0;
      break;
    case 39:
      t->pen.fg = t->def_fg;
      t->pen.flags |= ITERM_FL_FG_DEFAULT;
      t->pen.fg_index = 0;
      break;
    case 48:
      i += itermSgrExtColor(t, i, &t->pen.bg);
      t->pen.flags &= ~ITERM_FL_BG_DEFAULT;
      break;
    case 49:
      t->pen.bg = t->def_bg;
      t->pen.flags |= ITERM_FL_BG_DEFAULT;
      break;
    case 58:
      {
        unsigned int c = 0;
        int used = itermSgrExtColor(t, i, &c);
        if (used)
          t->pen.ul = ITERM_UL_COLOR_SET | c;
        i += used;
      }
      break;
    case 59: t->pen.ul = 0; break;
    default:
      if (n >= 30 && n <= 37)
      {
        t->pen.fg = t->palette[n - 30];
        t->pen.flags &= ~ITERM_FL_FG_DEFAULT;
        t->pen.fg_index = (unsigned char)(n - 30 + 1);
      }
      else if (n >= 40 && n <= 47)
      {
        t->pen.bg = t->palette[n - 40];
        t->pen.flags &= ~ITERM_FL_BG_DEFAULT;
      }
      else if (n >= 90 && n <= 97)
      {
        t->pen.fg = t->palette[n - 82];
        t->pen.flags &= ~ITERM_FL_FG_DEFAULT;
        t->pen.fg_index = 0;
      }
      else if (n >= 100 && n <= 107)
      {
        t->pen.bg = t->palette[n - 92];
        t->pen.flags &= ~ITERM_FL_BG_DEFAULT;
      }
      break;
    }
  }

  if (t->pen.fg_index && !(t->pen.flags & ITERM_FL_FG_DEFAULT))
    t->pen.fg = t->palette[t->pen.fg_index - 1 + ((t->bold_bright && (t->pen.flags & ITERM_FL_BOLD)) ? 8 : 0)];
}

/* XTSMGRAPHICS: only reads are honored, the limits are fixed */
static void itermGraphicsAttributes(Iterm* t)
{
  char buf[64];
  int item = itermCsiArg(t, 0, 0);
  int action = itermCsiArg(t, 1, 0);

  if (!t->graphics || item < 1 || item > 2 || action < 1 || action > 4)
    sprintf(buf, "\033[?%d;%d;0S", item, (item == 1 || item == 2) && t->graphics ? 2 : 1);
  else if (item == 1)
    sprintf(buf, "\033[?1;0;256S");
  else if (action == 4)
    sprintf(buf, "\033[?2;0;10000;10000S");
  else
    sprintf(buf, "\033[?2;0;%d;%dS", t->cols * (t->cell_w > 0 ? t->cell_w : 8), t->rows * (t->cell_h > 0 ? t->cell_h : 16));
  itermRespond(t, buf);
}

static void itermCsiDispatch(Iterm* t, char final)
{
  char buf[64];
  int i, n;

  if (t->csi_leader == '?')
  {
    if (final == 'h' || final == 'l')
    {
      for (i = 0; i < t->csi_argc; i++)
        itermDecMode(t, itermCsiArg(t, i, 0), final == 'h');
    }
    else if (final == 'p' && t->csi_intermed == '$')
    {
      n = itermCsiArg(t, 0, 0);
      sprintf(buf, "\033[?%d;%d$y", n, itermDecModeState(t, n));
      itermRespond(t, buf);
    }
    else if (final == 'S')
      itermGraphicsAttributes(t);
    return;
  }
  if (t->csi_leader == '>')
  {
    if (final == 'c' && itermCsiArg(t, 0, 0) == 0)
      itermRespond(t, "\033[>1;10;0c");
    else if (final == 'q' && itermCsiArg(t, 0, 0) == 0)
      itermRespond(t, "\033P>|IupTerminal\033\\");
    return;
  }
  if (t->csi_leader)
    return;
  if (final == 'p' && t->csi_intermed == '$')
  {
    sprintf(buf, "\033[%d;0$y", itermCsiArg(t, 0, 0));
    itermRespond(t, buf);
    return;
  }

  switch (final)
  {
  case '@': iupTermScreenInsertChars(t, itermCsiArg(t, 0, 1)); break;
  case 'A': iupTermScreenMoveCursor(t, 0, -itermCsiArg(t, 0, 1)); break;
  case 'B': iupTermScreenMoveCursor(t, 0, itermCsiArg(t, 0, 1)); break;
  case 'C': iupTermScreenMoveCursor(t, itermCsiArg(t, 0, 1), 0); break;
  case 'D': iupTermScreenMoveCursor(t, -itermCsiArg(t, 0, 1), 0); break;
  case 'E':
    iupTermScreenMoveCursor(t, 0, itermCsiArg(t, 0, 1));
    iupTermScreenCarriageReturn(t);
    break;
  case 'F':
    iupTermScreenMoveCursor(t, 0, -itermCsiArg(t, 0, 1));
    iupTermScreenCarriageReturn(t);
    break;
  case 'G':
  case '`':
    iupTermScreenSetCursorCol(t, itermCsiArg(t, 0, 1) - 1);
    break;
  case 'H':
  case 'f':
    iupTermScreenSetCursor(t, itermCsiArg(t, 1, 1) - 1, itermCsiArg(t, 0, 1) - 1);
    break;
  case 'I': iupTermScreenTab(t, itermCsiArg(t, 0, 1), 0); break;
  case 'J':
    n = itermCsiArg(t, 0, 0);
    if (n == 3)
      iupTermScreenClearScrollback(t);
    else
      iupTermScreenEraseDisplay(t, n);
    break;
  case 'K': iupTermScreenEraseLine(t, itermCsiArg(t, 0, 0)); break;
  case 'L': iupTermScreenInsertLines(t, itermCsiArg(t, 0, 1)); break;
  case 'M': iupTermScreenDeleteLines(t, itermCsiArg(t, 0, 1)); break;
  case 'P': iupTermScreenDeleteChars(t, itermCsiArg(t, 0, 1)); break;
  case 'S': iupTermScreenScroll(t, itermCsiArg(t, 0, 1)); break;
  case 'T': iupTermScreenScroll(t, -itermCsiArg(t, 0, 1)); break;
  case 'X': iupTermScreenEraseChars(t, itermCsiArg(t, 0, 1)); break;
  case 'Z': iupTermScreenTab(t, itermCsiArg(t, 0, 1), 1); break;
  case 'a': iupTermScreenMoveCursor(t, itermCsiArg(t, 0, 1), 0); break;
  case 'b':
    if (t->last_cp)
    {
      n = itermCsiArg(t, 0, 1);
      for (i = 0; i < n; i++)
        iupTermScreenPutChar(t, t->last_cp);
    }
    break;
  case 'c':
    itermRespond(t, t->graphics ? "\033[?62;4;22c" : "\033[?62;22c");
    break;
  case 'd': iupTermScreenSetCursorRow(t, itermCsiArg(t, 0, 1) - 1); break;
  case 'e': iupTermScreenMoveCursor(t, 0, itermCsiArg(t, 0, 1)); break;
  case 'g': iupTermScreenClearTab(t, itermCsiArg(t, 0, 0) == 3); break;
  case 'n':
    n = itermCsiArg(t, 0, 0);
    if (n == 5)
      itermRespond(t, "\033[0n");
    else if (n == 6)
    {
      int row = t->cy + 1;
      if (t->modes & ITERM_MODE_ORIGIN)
        row -= t->scroll_top;
      sprintf(buf, "\033[%d;%dR", row, t->cx + 1);
      itermRespond(t, buf);
    }
    break;
  case 'q':
    if (t->csi_intermed == ' ')
    {
      n = itermCsiArg(t, 0, 0);
      switch (n)
      {
      case 0: case 1: case 2: t->cursor_style = ITERM_CURSOR_BLOCK; break;
      case 3: case 4: t->cursor_style = ITERM_CURSOR_UNDERLINE; break;
      case 5: case 6: t->cursor_style = ITERM_CURSOR_BAR; break;
      }
      itermSetMode(t, ITERM_MODE_CURSORBLK, n == 0 || n == 1 || n == 3 || n == 5);
      iupTermScreenDamageAll(t);
    }
    break;
  case 'm': itermSgr(t); break;
  case 'r':
    iupTermScreenSetScrollRegion(t, itermCsiArg(t, 0, 1) - 1, itermCsiArg(t, 1, t->rows) - 1);
    break;
  case 's': iupTermScreenSaveCursor(t); break;
  case 'u': iupTermScreenRestoreCursor(t); break;
  case 't':
    n = itermCsiArg(t, 0, 0);
    if (n == 14 && t->cell_w > 0)
    {
      sprintf(buf, "\033[4;%d;%dt", t->rows * t->cell_h, t->cols * t->cell_w);
      itermRespond(t, buf);
    }
    else if (n == 16 && t->cell_w > 0)
    {
      sprintf(buf, "\033[6;%d;%dt", t->cell_h, t->cell_w);
      itermRespond(t, buf);
    }
    else if (n == 18)
    {
      sprintf(buf, "\033[8;%d;%dt", t->rows, t->cols);
      itermRespond(t, buf);
    }
    break;
  }
}

static unsigned int itermParseColorSpec(const char* spec)
{
  unsigned int r, g, b;
  if (sscanf(spec, "rgb:%x/%x/%x", &r, &g, &b) == 3)
  {
    if (r > 255) r >>= 8;
    if (g > 255) g >>= 8;
    if (b > 255) b >>= 8;
    return (r << 16) | (g << 8) | b;
  }
  if (spec[0] == '#' && sscanf(spec + 1, "%6x", &r) == 1)
    return r;
  return 0xFFFFFFFF;
}

static int itermHexDigit(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void itermContextUnescape(char* value)
{
  char* src;
  char* dst = value;
  for (src = value; *src; src++)
  {
    int hi, lo;
    if (src[0] == '\\' && src[1] == 'x' && (hi = itermHexDigit(src[2])) >= 0 && (lo = itermHexDigit(src[3])) >= 0)
    {
      *dst++ = (char)(hi * 16 + lo);
      src += 3;
    }
    else
      *dst++ = *src;
  }
  *dst = 0;
}

static int itermBase64Decode(const char* in, char* out, int out_max)
{
  static const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int len = 0, bits = 0, acc = 0;

  for (; *in && *in != '='; in++)
  {
    const char* p = strchr(chars, *in);
    if (!p)
      continue;

    acc = (acc << 6) | (int)(p - chars);
    bits += 6;

    if (bits >= 8)
    {
      bits -= 8;
      if (len >= out_max - 1)
        return -1;
      out[len++] = (char)((acc >> bits) & 0xFF);
      acc &= (1 << bits) - 1;
    }
  }

  out[len] = 0;
  return len;
}

static void itermOscDispatch(Iterm* t)
{
  char buf[64];
  t->osc_buf[t->osc_len] = 0;

  if (t->osc_cmd < 0)
  {
    t->osc_cmd = atoi(t->osc_buf);
    t->osc_len = 0;
    t->osc_buf[0] = 0;
  }

  switch (t->osc_cmd)
  {
  case 0:
  case 2:
    if (t->cb.title)
      t->cb.title(t->cb_user, t->osc_buf);
    break;
  case 4:
    {
      char* sep = strchr(t->osc_buf, ';');
      if (sep)
      {
        int index = atoi(t->osc_buf);
        if (index >= 0 && index < 16)
        {
          if (sep[1] == '?')
          {
            unsigned int c = t->palette[index];
            sprintf(buf, "\033]4;%d;rgb:%02x/%02x/%02x\033\\", index,
                    (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
            itermRespond(t, buf);
          }
          else
          {
            unsigned int c = itermParseColorSpec(sep + 1);
            if (c != 0xFFFFFFFF)
            {
              t->palette[index] = c;
              if (t->cb.palette)
                t->cb.palette(t->cb_user, index, c);
            }
          }
        }
      }
    }
    break;
  case 1337:
    if (strncmp(t->osc_buf, "MultipartFile=", 14) == 0)
      iupTermITermMultipart(t, t->osc_buf + 14, t->osc_len - 14);
    else if (strcmp(t->osc_buf, "FileEnd") == 0)
      iupTermITermFileEnd(t);
    else if (strcmp(t->osc_buf, "ReportCellSize") == 0)
    {
      sprintf(buf, "\033]1337;ReportCellSize=%d.0;%d.0;1.0\033\\", t->cell_h > 0 ? t->cell_h : 16, t->cell_w > 0 ? t->cell_w : 8);
      itermRespond(t, buf);
    }
    else if (strcmp(t->osc_buf, "Capabilities") == 0)
      itermRespond(t, t->graphics ? "\033]1337;Capabilities=T3MBFGsSyHSx\033\\" : "\033]1337;Capabilities=T3MBFGsSyH\033\\");
    break;
  case 52:
    {
      /* the payload is base64 and can fill the OSC buffer, so decode in place of the encoded text */
      char* sep = strchr(t->osc_buf, ';');
      if (sep && sep[1] != '?' && t->cb.clipboard)
      {
        char* text = (char*)malloc(ITERM_OSC_MAX);
        if (text)
        {
          if (itermBase64Decode(sep + 1, text, ITERM_OSC_MAX) >= 0)
            t->cb.clipboard(t->cb_user, text);
          free(text);
        }
      }
    }
    break;
  case 10:
  case 11:
    {
      unsigned int c = (t->osc_cmd == 10) ? t->def_fg : t->def_bg;
      if (t->osc_buf[0] == '?')
      {
        sprintf(buf, "\033]%d;rgb:%02x%02x/%02x%02x/%02x%02x\033\\", t->osc_cmd,
                (c >> 16) & 0xFF, (c >> 16) & 0xFF,
                (c >> 8) & 0xFF, (c >> 8) & 0xFF,
                c & 0xFF, c & 0xFF);
        itermRespond(t, buf);
      }
      else
      {
        c = itermParseColorSpec(t->osc_buf);
        if (c != 0xFFFFFFFF)
        {
          if (t->osc_cmd == 10) t->def_fg = c;
          else t->def_bg = c;
          iupTermScreenDamageAll(t);
        }
      }
    }
    break;
  case 8:
    {
      char* uri = strchr(t->osc_buf, ';');
      if (!uri)
        break;
      *uri++ = 0;
      if (!uri[0])
        t->pen.link = 0;
      else
      {
        char* id = NULL;
        char* p = t->osc_buf;
        while (p && *p)
        {
          char* next = strchr(p, ':');
          if (next)
            *next++ = 0;
          if (strncmp(p, "id=", 3) == 0 && p[3])
            id = p + 3;
          p = next;
        }
        t->pen.link = iupTermLinkAdd(t, uri, id);
      }
    }
    break;
  case 133:
    switch (t->osc_buf[0])
    {
    case 'A':
      {
        const char* redraw = strstr(t->osc_buf, ";redraw=");
        t->prompt_redraw = 1;
        if (redraw)
        {
          redraw += 8;
          if (redraw[0] == '0' && (redraw[1] == 0 || redraw[1] == ';'))
            t->prompt_redraw = 0;
          else if (strncmp(redraw, "last", 4) == 0 && (redraw[4] == 0 || redraw[4] == ';'))
            t->prompt_redraw = 2;
        }
      }
      iupTermScreenMark(t, ITERM_MARK_PROMPT);
      t->cmd_running = 0;
      break;
    case 'C':
      iupTermScreenMark(t, ITERM_MARK_OUTPUT);
      t->cmd_running = 1;
      break;
    case 'D':
      if (t->cmd_running)
      {
        iupTermScreenMark(t, ITERM_MARK_DONE);
        t->cmd_running = 0;
        if (t->cb.command)
          t->cb.command(t->cb_user, t->osc_buf[1] == ';' ? atoi(t->osc_buf + 2) : 0);
      }
      break;
    }
    break;
  case 7:
    if (strncmp(t->osc_buf, "file://", 7) == 0 && t->cb.cwd)
    {
      char host[256];
      char* path = strchr(t->osc_buf + 7, '/');
      char* src;
      char* dst;
      int host_len;
      if (!path)
        break;
      host_len = (int)(path - (t->osc_buf + 7));
      if (host_len >= (int)sizeof(host))
        break;
      memcpy(host, t->osc_buf + 7, host_len);
      host[host_len] = 0;
      for (src = dst = path; *src; src++)
      {
        int hi, lo;
        if (*src == '%' && (hi = itermHexDigit(src[1])) >= 0 && (lo = itermHexDigit(src[2])) >= 0)
        {
          *dst++ = (char)(hi * 16 + lo);
          src += 2;
        }
        else
          *dst++ = *src;
      }
      *dst = 0;
      t->cb.cwd(t->cb_user, host, path);
    }
    break;
  case 3008:
    if (strncmp(t->osc_buf, "start=", 6) == 0)
    {
      char* host = NULL;
      char* cwd = NULL;
      char* type = NULL;
      char* p = t->osc_buf;
      while (p)
      {
        char* next = strchr(p, ';');
        if (next)
          *next++ = 0;
        if (strncmp(p, "type=", 5) == 0)
          type = p + 5;
        else if (strncmp(p, "hostname=", 9) == 0)
          host = p + 9;
        else if (strncmp(p, "cwd=", 4) == 0)
          cwd = p + 4;
        p = next;
      }
      if (type && strcmp(type, "shell") == 0)
      {
        t->prompt_redraw = 2;
        iupTermScreenMark(t, ITERM_MARK_PROMPT);
        t->cmd_running = 0;
      }
      else if (type && strcmp(type, "command") == 0)
      {
        iupTermScreenMark(t, ITERM_MARK_OUTPUT);
        t->cmd_running = 1;
      }
      if (cwd && cwd[0] && t->cb.cwd)
      {
        itermContextUnescape(cwd);
        if (host)
          itermContextUnescape(host);
        t->cb.cwd(t->cb_user, host ? host : "", cwd);
      }
    }
    break;
  case 104:
    iupTermScreenResetPalette(t, t->osc_len ? atoi(t->osc_buf) : -1);
    break;
  }
}

static void itermEscDispatch(Iterm* t, char c)
{
  switch (c)
  {
  case '7': iupTermScreenSaveCursor(t); break;
  case '8': iupTermScreenRestoreCursor(t); break;
  case 'D': iupTermScreenLineFeed(t); break;
  case 'E':
    iupTermScreenCarriageReturn(t);
    iupTermScreenLineFeed(t);
    break;
  case 'H': iupTermScreenSetTab(t); break;
  case 'M': iupTermScreenReverseLineFeed(t); break;
  case '=': t->modes |= ITERM_MODE_KEYPAD; break;
  case '>': t->modes &= ~ITERM_MODE_KEYPAD; break;
  case 'c':
    iupTermScreenClearScrollback(t);
    iupTermScreenReset(t);
    break;
  }
}

static void itermControl(Iterm* t, unsigned char c)
{
  switch (c)
  {
  case 0x07: if (t->cb.bell) t->cb.bell(t->cb_user); break;
  case 0x08: iupTermScreenBackspace(t); break;
  case 0x09: iupTermScreenTab(t, 1, 0); break;
  case 0x0A:
  case 0x0B:
  case 0x0C: iupTermScreenLineFeed(t); break;
  case 0x0D: iupTermScreenCarriageReturn(t); break;
  case 0x0E: t->charset_gl = 1; break;
  case 0x0F: t->charset_gl = 0; break;
  }
}

static void itermCsiInit(Iterm* t)
{
  t->csi_argc = 0;
  t->csi_has_arg = 0;
  t->csi_leader = 0;
  t->csi_intermed = 0;
  memset(t->csi_colon, 0, sizeof(t->csi_colon));
  t->csi_args[0] = -1;
}

static void itermByte(Iterm* t, unsigned char c)
{
  /* NUL and DEL are ignored in every state */
  if (c == 0x00 || c == 0x7F)
    return;

  switch (t->pstate)
  {
  case IPSTATE_GROUND:
    if (c == 0x1B)
    {
      t->utf8_more = 0;
      t->gc_valid = 0;
      t->pstate = IPSTATE_ESC;
    }
    else if (c < 0x20)
    {
      t->utf8_more = 0;
      t->gc_valid = 0;
      itermControl(t, c);
    }
    else if (c < 0x80)
    {
      t->utf8_more = 0;
      itermPutChar(t, c);
    }
    else if (c < 0xC0)
    {
      if (t->utf8_more > 0)
      {
        t->utf8_cp = (t->utf8_cp << 6) | (c & 0x3F);
        t->utf8_more--;
        if (t->utf8_more == 0)
          itermPutChar(t, t->utf8_cp < 0x80 ? 0xFFFD : t->utf8_cp);
      }
      else
        itermPutChar(t, 0xFFFD);
    }
    else if (c < 0xE0)
    {
      t->utf8_cp = c & 0x1F;
      t->utf8_more = 1;
    }
    else if (c < 0xF0)
    {
      t->utf8_cp = c & 0x0F;
      t->utf8_more = 2;
    }
    else if (c < 0xF8)
    {
      t->utf8_cp = c & 0x07;
      t->utf8_more = 3;
    }
    else
      itermPutChar(t, 0xFFFD);
    break;

  case IPSTATE_ESC:
    t->pstate = IPSTATE_GROUND;
    switch (c)
    {
    case '[':
      itermCsiInit(t);
      t->pstate = IPSTATE_CSI;
      break;
    case ']':
      t->osc_cmd = -1;
      t->osc_len = 0;
      t->osc_esc = 0;
      t->osc_buf[0] = 0;
      t->pstate = IPSTATE_OSC;
      break;
    case 'P':
      itermCsiInit(t);
      t->osc_esc = 0;
      t->pstate = IPSTATE_DCS;
      break;
    case '_':
      t->osc_esc = 0;
      t->pstate = IPSTATE_APC;
      break;
    case 'X':
    case '^':
      t->osc_esc = 0;
      t->pstate = IPSTATE_STR;
      break;
    case '(':
    case ')':
    case '#':
      t->osc_cmd = c;
      t->pstate = IPSTATE_ESC2;
      break;
    case 0x1B:
      t->pstate = IPSTATE_ESC;
      break;
    default:
      itermEscDispatch(t, (char)c);
      break;
    }
    break;

  case IPSTATE_ESC2:
    if (t->osc_cmd == '(')
      t->charset[0] = (c == '0');
    else if (t->osc_cmd == ')')
      t->charset[1] = (c == '0');
    t->pstate = IPSTATE_GROUND;
    break;

  case IPSTATE_CSI:
    if (c >= '0' && c <= '9')
    {
      if (t->csi_argc < ITERM_CSI_MAXARGS)
      {
        if (t->csi_args[t->csi_argc] < 0)
          t->csi_args[t->csi_argc] = 0;
        t->csi_args[t->csi_argc] = t->csi_args[t->csi_argc] * 10 + (c - '0');
        if (t->csi_args[t->csi_argc] > 0xFFFF)
          t->csi_args[t->csi_argc] = 0xFFFF;
      }
      t->csi_has_arg = 1;
    }
    else if (c == ';' || c == ':')
    {
      if (t->csi_argc < ITERM_CSI_MAXARGS)
      {
        t->csi_colon[t->csi_argc] = (c == ':');
        t->csi_argc++;
        if (t->csi_argc < ITERM_CSI_MAXARGS)
          t->csi_args[t->csi_argc] = -1;
      }
      t->csi_has_arg = 1;
    }
    else if (c >= 0x3C && c <= 0x3F)
    {
      if (!t->csi_leader)
        t->csi_leader = (char)c;
    }
    else if (c >= 0x20 && c <= 0x2F)
      t->csi_intermed = (char)c;
    else if (c >= 0x40 && c <= 0x7E)
    {
      if (t->csi_has_arg && t->csi_argc < ITERM_CSI_MAXARGS)
        t->csi_argc++;
      t->pstate = IPSTATE_GROUND;
      itermCsiDispatch(t, (char)c);
    }
    else if (c == 0x1B)
      t->pstate = IPSTATE_ESC;
    else if (c == 0x18 || c == 0x1A)
      t->pstate = IPSTATE_GROUND;
    else if (c < 0x20)
      itermControl(t, c);
    break;

  case IPSTATE_OSC:
    if (t->osc_esc)
    {
      t->osc_esc = 0;
      if (c == '\\')
      {
        t->pstate = IPSTATE_GROUND;
        itermOscDispatch(t);
      }
      else
      {
        t->pstate = IPSTATE_ESC;
        itermByte(t, c);
      }
      break;
    }
    if (c == 0x07)
    {
      t->pstate = IPSTATE_GROUND;
      itermOscDispatch(t);
    }
    else if (c == 0x1B)
      t->osc_esc = 1;
    else if (c == 0x18 || c == 0x1A)
      t->pstate = IPSTATE_GROUND;
    else if (t->osc_cmd < 0)
    {
      if (c == ';')
      {
        t->osc_buf[t->osc_len] = 0;
        t->osc_cmd = atoi(t->osc_buf);
        t->osc_len = 0;
        t->osc_buf[0] = 0;
      }
      else if (t->osc_len < ITERM_OSC_MAX - 1)
        t->osc_buf[t->osc_len++] = (char)c;
    }
    else if (t->osc_cmd == 1337 && c == ':' && t->osc_len >= 5 && memcmp(t->osc_buf, "File=", 5) == 0)
    {
      iupTermITermFile(t, t->osc_buf + 5, t->osc_len - 5);
      t->pstate = IPSTATE_ITERM;
    }
    else
    {
      if (t->osc_len < ITERM_OSC_MAX - 1)
        t->osc_buf[t->osc_len++] = (char)c;
      if (t->osc_cmd == 1337 && t->osc_len == 9 && memcmp(t->osc_buf, "FilePart=", 9) == 0)
      {
        iupTermITermPart(t);
        t->pstate = IPSTATE_ITERM;
      }
    }
    break;

  case IPSTATE_ITERM:
    if (t->osc_esc)
    {
      t->osc_esc = 0;
      t->pstate = IPSTATE_GROUND;
      if (c == '\\')
        iupTermITermEnd(t, 0);
      else
      {
        iupTermITermEnd(t, 1);
        t->pstate = IPSTATE_ESC;
        itermByte(t, c);
      }
      break;
    }
    if (c == 0x1B)
      t->osc_esc = 1;
    else if (c == 0x07)
    {
      t->pstate = IPSTATE_GROUND;
      iupTermITermEnd(t, 0);
    }
    else if (c == 0x18 || c == 0x1A)
    {
      t->pstate = IPSTATE_GROUND;
      iupTermITermEnd(t, 1);
    }
    else
      iupTermITermByte(t, c);
    break;

  case IPSTATE_DCS:
    if (c >= '0' && c <= '9')
    {
      if (t->csi_argc < ITERM_CSI_MAXARGS)
      {
        if (t->csi_args[t->csi_argc] < 0)
          t->csi_args[t->csi_argc] = 0;
        if (t->csi_args[t->csi_argc] < 0xFFFF)
          t->csi_args[t->csi_argc] = t->csi_args[t->csi_argc] * 10 + (c - '0');
      }
      t->csi_has_arg = 1;
    }
    else if (c == ';')
    {
      if (t->csi_argc < ITERM_CSI_MAXARGS - 1)
        t->csi_args[++t->csi_argc] = -1;
      t->csi_has_arg = 1;
    }
    else if (c >= 0x20 && c <= 0x2F)
      t->csi_intermed = (char)c;
    else if (c >= 0x40 && c <= 0x7E)
    {
      if (t->csi_has_arg && t->csi_argc < ITERM_CSI_MAXARGS)
        t->csi_argc++;
      if (c == 'q' && !t->csi_intermed && t->graphics)
      {
        int params[3], i;
        for (i = 0; i < 3; i++)
          params[i] = itermCsiArg(t, i, 0);
        iupTermSixelStart(t, params, 3);
        t->pstate = IPSTATE_SIXEL;
      }
      else
        t->pstate = IPSTATE_STR;
    }
    else
    {
      t->pstate = IPSTATE_STR;
      itermByte(t, c);
    }
    break;

  case IPSTATE_SIXEL:
    if (t->osc_esc)
    {
      t->osc_esc = 0;
      iupTermSixelEnd(t);
      t->pstate = IPSTATE_GROUND;
      if (c != '\\')
      {
        t->pstate = IPSTATE_ESC;
        itermByte(t, c);
      }
      break;
    }
    if (c == 0x1B)
      t->osc_esc = 1;
    else if (c == 0x18 || c == 0x1A)
    {
      iupTermSixelCancel(t);
      t->pstate = IPSTATE_GROUND;
    }
    else
      iupTermSixelByte(t, c);
    break;

  case IPSTATE_APC:
    if (c == 'G' && t->graphics)
    {
      iupTermKittyStart(t);
      t->pstate = IPSTATE_KITTY;
    }
    else
    {
      t->pstate = IPSTATE_STR;
      itermByte(t, c);
    }
    break;

  case IPSTATE_KITTY:
    if (t->osc_esc)
    {
      t->osc_esc = 0;
      t->pstate = IPSTATE_GROUND;
      if (c == '\\')
        iupTermKittyEnd(t, 0);
      else
      {
        iupTermKittyEnd(t, 1);
        t->pstate = IPSTATE_ESC;
        itermByte(t, c);
      }
      break;
    }
    if (c == 0x1B)
      t->osc_esc = 1;
    else if (c == 0x07)
    {
      t->pstate = IPSTATE_GROUND;
      iupTermKittyEnd(t, 0);
    }
    else if (c == 0x18 || c == 0x1A)
    {
      t->pstate = IPSTATE_GROUND;
      iupTermKittyEnd(t, 1);
    }
    else
      iupTermKittyByte(t, c);
    break;

  case IPSTATE_STR:
    if (t->osc_esc)
    {
      t->osc_esc = 0;
      if (c == '\\')
        t->pstate = IPSTATE_GROUND;
      else if (c == 0x1B)
        t->osc_esc = 1;
      break;
    }
    if (c == 0x1B)
      t->osc_esc = 1;
    else if (c == 0x07 || c == 0x18 || c == 0x1A)
      t->pstate = IPSTATE_GROUND;
    break;
  }
}

void iupTermParseBytes(Iterm* t, const char* buf, int len)
{
  int i;
  for (i = 0; i < len; i++)
    itermByte(t, (unsigned char)buf[i]);
}
