/** \file
 * \brief Terminal Control internal model.
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_TERMINAL_H
#define __IUP_TERMINAL_H

#ifdef __cplusplus
extern "C" {
#endif

/* self-contained model: no IUP dependencies, colors packed 0x00RRGGBB */

#define ITERM_FL_BOLD       0x0001
#define ITERM_FL_DIM        0x0002
#define ITERM_FL_ITALIC     0x0004
#define ITERM_FL_UNDERLINE  0x0008
#define ITERM_FL_INVERSE    0x0010
#define ITERM_FL_STRIKE     0x0020
#define ITERM_FL_HIDDEN     0x0040
#define ITERM_FL_WIDE       0x0080
#define ITERM_FL_WIDECONT   0x0100
#define ITERM_FL_FG_DEFAULT 0x0200
#define ITERM_FL_BG_DEFAULT 0x0400
#define ITERM_FL_ULSTYLE    0x3800
#define ITERM_FL_ULSTYLE_SHIFT 11

#define ITERM_UL_SINGLE 0
#define ITERM_UL_DOUBLE 1
#define ITERM_UL_CURLY  2
#define ITERM_UL_DOTTED 3
#define ITERM_UL_DASHED 4

#define ITERM_UL_COLOR_SET 0x01000000

#define ITERM_FL_STYLEMASK (ITERM_FL_BOLD|ITERM_FL_DIM|ITERM_FL_ITALIC|ITERM_FL_UNDERLINE|\
                            ITERM_FL_INVERSE|ITERM_FL_STRIKE|ITERM_FL_HIDDEN|\
                            ITERM_FL_FG_DEFAULT|ITERM_FL_BG_DEFAULT|ITERM_FL_ULSTYLE)

#define ITERM_MODE_CKM       0x0001
#define ITERM_MODE_ORIGIN    0x0002
#define ITERM_MODE_AUTOWRAP  0x0004
#define ITERM_MODE_CURSORVIS 0x0008
#define ITERM_MODE_CURSORBLK 0x0010
#define ITERM_MODE_ALTSCREEN 0x0020
#define ITERM_MODE_MOUSE_CLK 0x0040
#define ITERM_MODE_MOUSE_DRAG 0x0080
#define ITERM_MODE_MOUSE_SGR 0x0100
#define ITERM_MODE_BRACKPASTE 0x0200
#define ITERM_MODE_MOUSE_ANY 0x0400
#define ITERM_MODE_FOCUS     0x0800
#define ITERM_MODE_SYNC      0x1000
#define ITERM_MODE_GRAPHEME  0x2000
#define ITERM_MODE_KEYPAD    0x4000
#define ITERM_MODE_SIXELDM   0x8000
#define ITERM_MODE_SIXELPRIV 0x10000
#define ITERM_MODE_SIXELRIGHT 0x20000

#define ITERM_CURSOR_BLOCK     0
#define ITERM_CURSOR_UNDERLINE 1
#define ITERM_CURSOR_BAR       2

#define ITERM_CSI_MAXARGS 32
#define ITERM_OSC_MAX 4096
#define ITERM_DEF_SCROLLBACK 5000

typedef struct _ItermCell
{
  unsigned int cp;
  unsigned int fg, bg;
  unsigned short flags;
  unsigned short combo;
  unsigned int ul;
  unsigned int link;
} ItermCell;

#define ITERM_MAX_COMBINING 15
#define ITERM_CELL_TEXT_MAX (4 * (1 + ITERM_MAX_COMBINING))

typedef struct _ItermCombo
{
  unsigned int cps[ITERM_MAX_COMBINING];
  int count;
  int next_free;
} ItermCombo;

#define ITERM_MARK_PROMPT 0x01
#define ITERM_MARK_OUTPUT 0x02
#define ITERM_MARK_DONE   0x04

typedef struct _ItermLine
{
  ItermCell* cells;
  short ncells;
  unsigned char wrapped;
  unsigned char mark;
  unsigned int image;
} ItermLine;

typedef struct _ItermPen
{
  unsigned int fg, bg;
  unsigned short flags;
  unsigned int ul;
  unsigned int link;
  unsigned char fg_index;
} ItermPen;

typedef struct _ItermLink
{
  char* uri;
  char* id;
} ItermLink;

typedef struct _ItermImage
{
  unsigned int id, number;
  int width, height;
  unsigned char* rgba;
  unsigned int serial;
  int refs;
  int cells;
  size_t opaque;
  void* handle;
} ItermImage;

/* image rows start at the anchor line (tag) minus skip, skip grows when the anchor line scrolls out */
typedef struct _ItermPlacement
{
  ItermImage* image;
  unsigned int pid;
  unsigned int tag;
  int col, skip;
  int cols, rows;
  int src_x, src_y, src_w, src_h;
  int off_x, off_y;
  int pix_w, pix_h;
  int cell_w, cell_h;
  int z;
} ItermPlacement;

typedef struct _ItermKitty ItermKitty;
typedef struct _ItermSixel ItermSixel;
typedef struct _ItermITerm ItermITerm;

typedef struct _ItermCallbacks
{
  void (*response)(void* user, const char* bytes, int len);
  void (*bell)(void* user);
  void (*title)(void* user, const char* title);
  void (*palette)(void* user, int index, unsigned int rgb);
  void (*clipboard)(void* user, const char* text);
  void (*command)(void* user, int status);
  void (*cwd)(void* user, const char* host, const char* path);
  unsigned char* (*decode)(void* user, const unsigned char* data, int len, int* width, int* height);
  void (*image_free)(void* user, void* handle);
} ItermCallbacks;

typedef struct _Iterm
{
  int cols, rows;
  ItermLine* lines;
  ItermLine* alt_lines;

  ItermLine* sb;
  int sb_max, sb_count, sb_head;
  int sb_disabled;
  int sb_pushed;

  ItermCombo* combos;
  int combos_count;
  int combos_alloc;
  int combos_free;

  ItermLink* links;
  int links_alloc;
  int links_gc_at;

  int cx, cy;
  int pending_wrap;
  int scroll_top, scroll_bot;

  ItermPen pen;
  int saved_cx, saved_cy;
  ItermPen saved_pen;
  int saved_charset;
  int alt_saved_cx, alt_saved_cy;
  ItermPen alt_saved_pen;

  unsigned int modes;
  int cursor_style;
  unsigned int last_cp;

  int gc_valid, gc_prev, gc_emoji, gc_ri;
  int cmd_running;
  int prompt_redraw;
  int bold_bright;

  unsigned int palette[16];
  unsigned int def_fg, def_bg;

  unsigned char* tabs;
  int charset_gl;
  int charset[2];

  unsigned char* dirty;
  int all_dirty;

  int graphics;
  int cell_w, cell_h;
  double img_quota, img_bytes;
  ItermImage** images;
  int images_count, images_alloc;
  ItermPlacement* places;
  int places_count, places_alloc;
  unsigned int img_serial, img_next_id, img_next_tag;
  int img_cells, img_maxrows;
  ItermKitty* kitty;
  ItermSixel* sixel;
  ItermITerm* iterm;
  unsigned int sixel_palette[256];

  /* parser */
  int pstate;
  unsigned int utf8_cp;
  int utf8_more;
  int csi_args[ITERM_CSI_MAXARGS];
  unsigned char csi_colon[ITERM_CSI_MAXARGS];
  int csi_argc;
  int csi_has_arg;
  char csi_leader;
  char csi_intermed;
  int osc_cmd;
  char osc_buf[ITERM_OSC_MAX];
  int osc_len;
  int osc_esc;

  ItermCallbacks cb;
  void* cb_user;
} Iterm;

/* iup_termscreen.c */
int  iupTermScreenInit(Iterm* t, int cols, int rows, int sb_max);
void iupTermScreenRelease(Iterm* t);
void iupTermScreenResize(Iterm* t, int cols, int rows);
void iupTermScreenReset(Iterm* t);
ItermLine* iupTermScreenLine(Iterm* t, int row);
ItermLine* iupTermScreenHistoryLine(Iterm* t, int index);
void iupTermScreenPutChar(Iterm* t, unsigned int cp);
void iupTermScreenMark(Iterm* t, unsigned char mark);
int  iupTermUtf8Encode(unsigned int cp, char* out);
int  iupTermCellText(Iterm* t, ItermCell* cell, char* out);
void iupTermScreenLineFeed(Iterm* t);
void iupTermScreenReverseLineFeed(Iterm* t);
void iupTermScreenCarriageReturn(Iterm* t);
void iupTermScreenBackspace(Iterm* t);
void iupTermScreenTab(Iterm* t, int count, int backward);
void iupTermScreenSetTab(Iterm* t);
void iupTermScreenClearTab(Iterm* t, int all);
void iupTermScreenMoveCursor(Iterm* t, int dx, int dy);
void iupTermScreenSetCursor(Iterm* t, int col, int row);
void iupTermScreenSetCursorCol(Iterm* t, int col);
void iupTermScreenSetCursorRow(Iterm* t, int row);
void iupTermScreenSaveCursor(Iterm* t);
void iupTermScreenRestoreCursor(Iterm* t);
void iupTermScreenEraseDisplay(Iterm* t, int mode);
void iupTermScreenEraseLine(Iterm* t, int mode);
void iupTermScreenEraseChars(Iterm* t, int count);
void iupTermScreenInsertChars(Iterm* t, int count);
void iupTermScreenDeleteChars(Iterm* t, int count);
void iupTermScreenInsertLines(Iterm* t, int count);
void iupTermScreenDeleteLines(Iterm* t, int count);
void iupTermScreenScroll(Iterm* t, int count);
void iupTermScreenSetScrollRegion(Iterm* t, int top, int bot);
void iupTermScreenSetAltScreen(Iterm* t, int alt, int save_cursor, int clear);
void iupTermScreenClearScrollback(Iterm* t);
void iupTermScreenResetPalette(Iterm* t, int index);
void iupTermScreenDamageAll(Iterm* t);
int  iupTermCharWidth(unsigned int cp);
unsigned int iupTermLinkAdd(Iterm* t, const char* uri, const char* id);
const char* iupTermLinkUri(Iterm* t, unsigned int link);

/* iup_termimage.c */
void iupTermImageInit(Iterm* t);
void iupTermImageRelease(Iterm* t);
void iupTermImageReset(Iterm* t);
void iupTermImageDropTag(Iterm* t, unsigned int tag);
void iupTermImageCarry(Iterm* t, ItermLine* from, ItermLine* to);
void iupTermImageTouch(Iterm* t, int row, int c0, int c1);
void iupTermImageClearLines(Iterm* t, ItermLine* lines, int count);
void iupTermImageClearScreen(Iterm* t);
unsigned int iupTermImageLineTag(Iterm* t, ItermLine* line);
void iupTermImageEnforceQuota(Iterm* t, ItermImage* keep);
void iupTermKittyStart(Iterm* t);
void iupTermKittyByte(Iterm* t, unsigned char c);
void iupTermKittyEnd(Iterm* t, int cancel);
void iupTermSixelStart(Iterm* t, const int* params, int count);
void iupTermSixelByte(Iterm* t, unsigned char c);
void iupTermSixelEnd(Iterm* t);
void iupTermSixelCancel(Iterm* t);
void iupTermITermFile(Iterm* t, const char* args, int len);
void iupTermITermMultipart(Iterm* t, const char* args, int len);
void iupTermITermPart(Iterm* t);
void iupTermITermByte(Iterm* t, unsigned char c);
void iupTermITermEnd(Iterm* t, int cancel);
void iupTermITermFileEnd(Iterm* t);
void iupTermImageClipBottom(Iterm* t);

/* iup_termparse.c */
void iupTermParseInit(Iterm* t);
void iupTermParseBytes(Iterm* t, const char* buf, int len);

/* iup_termpty.c */
typedef struct _ItermPty ItermPty;

int  iupTermPtyAvailable(void);
ItermPty* iupTermPtyStart(const char* cmd, const char* dir, const char* term_name, int cols, int rows, int width, int height, int shell_integration, char* error, int error_size);
void iupTermPtyClose(ItermPty* pty);
int  iupTermPtyRead(ItermPty* pty, char* buf, int max);
int  iupTermPtyFd(ItermPty* pty);
int  iupTermPtyWrite(ItermPty* pty, const char* buf, int len);
void iupTermPtyResize(ItermPty* pty, int cols, int rows, int width, int height);
int  iupTermPtyCheckExit(ItermPty* pty, int* status);
long iupTermPtyGetPid(ItermPty* pty);
int  iupTermPtyHostIsLocal(const char* host);
void iupTermPtyKill(ItermPty* pty, int force);

#ifdef __cplusplus
}
#endif

#endif
