/** \file
 * \brief WebAssembly Text
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <emscripten.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_class.h"
#include "iup_str.h"
#include "iup_array.h"
#include "iup_mask.h"
#include "iup_image.h"
#include "iup_text.h"

#include "iupwasm_drv.h"


EM_JS(int, iupwasmJsCreateText, (int multiline, int password, int spin, int formatting, int wordwrap), {
  if (!globalThis.__iup) globalThis.__iup = { els: {}, next: 1 };
  var id = globalThis.__iup.next++;
  globalThis.__iupApply({ op: 'createtext', id: id, multiline: multiline, password: password, spin: spin, formatting: formatting, wordwrap: wordwrap });
  return id;
})

/* SELECTION "l1,c1:l2,c2" (1-based, end-exclusive, col clamped to line end) -> a styled run. */
EM_JS(void, iupwasmJsTextAddTag, (int id, int l1, int c1, int l2, int c2, const char* css), {
  globalThis.__iupApply({ op: 'textaddtag', id: id, l1: l1, c1: c1, l2: l2, c2: c2, css: UTF8ToString(css) });
})

/* SELECTIONPOS "start:end" (0-based char offsets, used by the Markdown converter). */
EM_JS(void, iupwasmJsTextAddTagPos, (int id, int start, int end, const char* css), {
  globalThis.__iupApply({ op: 'textaddtagpos', id: id, start: start, end: end, css: UTF8ToString(css) });
})

EM_JS(void, iupwasmJsTextAddImageTag, (int id, int l1, int c1, int l2, int c2, int imgId, int w, int h), {
  globalThis.__iupApply({ op: 'textaddimagetag', id: id, l1: l1, c1: c1, l2: l2, c2: c2, imgId: imgId, w: w, h: h });
})

EM_JS(void, iupwasmJsTextAddImageTagPos, (int id, int start, int end, int imgId, int w, int h), {
  globalThis.__iupApply({ op: 'textaddimagetagpos', id: id, start: start, end: end, imgId: imgId, w: w, h: h });
})

EM_JS(void, iupwasmJsTextAddAlign, (int id, int l1, int c1, int l2, int c2, const char* align), {
  globalThis.__iupApply({ op: 'textaddalign', id: id, l1: l1, c1: c1, l2: l2, c2: c2, align: UTF8ToString(align) });
})

EM_JS(void, iupwasmJsTextAddAlignPos, (int id, int start, int end, const char* align), {
  globalThis.__iupApply({ op: 'textaddalignpos', id: id, start: start, end: end, align: UTF8ToString(align) });
})

EM_JS(void, iupwasmJsTextAddPCss, (int id, int l1, int c1, int l2, int c2, const char* pcss), {
  globalThis.__iupApply({ op: 'textaddpcss', id: id, l1: l1, c1: c1, l2: l2, c2: c2, pcss: UTF8ToString(pcss) });
})

EM_JS(void, iupwasmJsTextAddPCssPos, (int id, int start, int end, const char* pcss), {
  globalThis.__iupApply({ op: 'textaddpcsspos', id: id, start: start, end: end, pcss: UTF8ToString(pcss) });
})

EM_JS(void, iupwasmJsTextAddNumbering, (int id, int l1, int c1, int l2, int c2, const char* kind, const char* nstyle), {
  globalThis.__iupApply({ op: 'textaddnumbering', id: id, l1: l1, c1: c1, l2: l2, c2: c2, kind: UTF8ToString(kind), nstyle: UTF8ToString(nstyle) });
})

EM_JS(void, iupwasmJsTextAddNumberingPos, (int id, int start, int end, const char* kind, const char* nstyle), {
  globalThis.__iupApply({ op: 'textaddnumberingpos', id: id, start: start, end: end, kind: UTF8ToString(kind), nstyle: UTF8ToString(nstyle) });
})

EM_JS(void, iupwasmJsTextAddLink, (int id, int l1, int c1, int l2, int c2, int idx), {
  globalThis.__iupApply({ op: 'textaddlink', id: id, l1: l1, c1: c1, l2: l2, c2: c2, idx: idx });
})

EM_JS(void, iupwasmJsTextAddLinkPos, (int id, int start, int end, int idx), {
  globalThis.__iupApply({ op: 'textaddlinkpos', id: id, start: start, end: end, idx: idx });
})

EM_JS(void, iupwasmJsTextSpinRange, (int id, int min, int max, int step, int noauto), {
  globalThis.__iupApply({ op: 'textspinrange', id: id, min: min, max: max, step: step, noauto: noauto });
})

EM_JS(void, iupwasmJsTextSpinPos, (int id, int pos), {
  globalThis.__iupApply({ op: 'textspinpos', id: id, pos: pos });
})

EM_JS(void, iupwasmJsTextSpinWire, (int id, int noauto, int wrap), {
  globalThis.__iupApply({ op: 'textspinwire', id: id, noauto: noauto, wrap: wrap });
})

EM_JS(void, iupwasmJsTextSetValue, (int id, const char* v), {
  globalThis.__iupApply({ op: 'textsetvalue', id: id, value: UTF8ToString(v) });
})

EM_JS(void, iupwasmJsTextAppend, (int id, const char* v, int multiline), {
  globalThis.__iupApply({ op: 'textappend', id: id, value: UTF8ToString(v), multiline: multiline });
})

EM_JS(char*, iupwasmJsTextGetValue, (int id), {
  var s;
  if (typeof document === 'undefined') s = globalThis.__iupReadSync({ op: 'textvalue', id: id });
  else { var el = globalThis.__iup.els[id]; s = el ? el.value : ""; }
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len);
  stringToUTF8(s, p, len);
  return p;
})

EM_JS(char*, iupwasmJsTextGetFormatRuns, (int id), {
  var s;
  if (typeof document === 'undefined') s = globalThis.__iupReadSync({ op: 'textformatruns', id: id });
  else s = globalThis.__iupTextRuns ? globalThis.__iupTextRuns(globalThis.__iup.els[id]) : "";
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len);
  stringToUTF8(s, p, len);
  return p;
})

EM_JS(void, iupwasmJsTextSetReadOnly, (int id, int ro), {
  globalThis.__iupApply({ op: 'textreadonly', id: id, ro: ro });
})

EM_JS(void, iupwasmJsTextClearTags, (int id), { globalThis.__iupApply({ op: 'textcleartags', id: id }); })

EM_JS(void, iupwasmJsTextSetPlaceholder, (int id, const char* v), {
  globalThis.__iupApply({ op: 'textplaceholder', id: id, value: UTF8ToString(v) });
})

EM_JS(void, iupwasmJsTextSetAlign, (int id, const char* a), {
  globalThis.__iupApply({ op: 'textalign', id: id, align: UTF8ToString(a) });
})

EM_JS(void, iupwasmJsTextSetMaxLength, (int id, int n), {
  globalThis.__iupApply({ op: 'textmaxlen', id: id, n: n });
})

EM_JS(int, iupwasmJsTextXY2Pos, (int id, int x, int y), {
  var req = { op: 'textxy2pos', id: id, x: x, y: y };
  return typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
})

EM_JS(int, iupwasmJsTextGetCaret, (int id), {
  var req = { op: 'textcaret', id: id };
  return typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
})

EM_JS(void, iupwasmJsTextSetCaret, (int id, int pos), {
  globalThis.__iupApply({ op: 'textsetcaret', id: id, pos: pos });
})

EM_JS(void, iupwasmJsTextSetSelectionPos, (int id, int start, int end), {
  globalThis.__iupApply({ op: 'textsetselpos', id: id, start: start, end: end });
})

EM_JS(int, iupwasmJsTextGetSelectionPos, (int id), {
  var s;
  var req = { op: 'textselpos', id: id };
  s = typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len);
  stringToUTF8(s, p, len);
  return p;
})

EM_JS(int, iupwasmJsTextGetSelectedText, (int id), {
  var s;
  var req = { op: 'textseltext', id: id };
  s = typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len);
  stringToUTF8(s, p, len);
  return p;
})

EM_JS(void, iupwasmJsTextInsert, (int id, const char* v), {
  globalThis.__iupApply({ op: 'textinsert', id: id, value: UTF8ToString(v) });
})

EM_JS(int, iupwasmJsTextCount, (int id), {
  var req = { op: 'textcount', id: id };
  return typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
})

EM_JS(void, iupwasmJsTextSetSelectedText, (int id, const char* v), {
  globalThis.__iupApply({ op: 'textsetseltext', id: id, value: UTF8ToString(v) });
})

EM_JS(void, iupwasmJsTextSetTabSize, (int id, int n), {
  globalThis.__iupApply({ op: 'texttabsize', id: id, n: n });
})

EM_JS(void, iupwasmJsTextWire, (int id), { globalThis.__iupApply({ op: 'textwire', id: id }); })

/* lin/col forms compute against the live textarea value, so they are multiline-correct */
EM_JS(char*, iupwasmJsTextGetCaretLC, (int id), {
  var req = { op: 'textcaretlc', id: id };
  var s = (typeof document === 'undefined') ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len); stringToUTF8(s, p, len); return p;
})

EM_JS(void, iupwasmJsTextSetCaretLC, (int id, int lin, int col), {
  globalThis.__iupApply({ op: 'textsetcaretlc', id: id, lin: lin, col: col });
})

EM_JS(char*, iupwasmJsTextGetSelectionLC, (int id), {
  var req = { op: 'textsellc', id: id };
  var s = (typeof document === 'undefined') ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len); stringToUTF8(s, p, len); return p;
})

EM_JS(void, iupwasmJsTextSetSelectionLC, (int id, int l1, int c1, int l2, int c2), {
  globalThis.__iupApply({ op: 'textsetsellc', id: id, l1: l1, c1: c1, l2: l2, c2: c2 });
})

EM_JS(int, iupwasmJsTextLineCount, (int id), {
  if (typeof document === 'undefined') return globalThis.__iupReadSync({ op: 'textlinecount', id: id });
  var el = globalThis.__iup.els[id]; return el ? el.value.split('\n').length : 1;
})

EM_JS(char*, iupwasmJsTextGetLineValue, (int id), {
  var s = (typeof document === 'undefined') ? globalThis.__iupReadSync({ op: 'textlinevalue', id: id }) : "";
  var len = lengthBytesUTF8(s) + 1, p = _malloc(len); stringToUTF8(s, p, len); return p;
})

EM_JS(void, iupwasmJsTextClipboard, (int id, const char* action), {
  globalThis.__iupApply({ op: 'textclipboard', id: id, action: UTF8ToString(action) });
})

EM_JS(void, iupwasmJsTextScrollToPos, (int id, int pos), {
  globalThis.__iupApply({ op: 'textscrolltopos', id: id, pos: pos });
})

EM_JS(void, iupwasmJsTextScrollTop, (int id, int pos), {
  globalThis.__iupApply({ op: 'textscrolltop', id: id, pos: pos });
})

EM_JS(void, iupwasmJsTextPassword, (int id, int on), {
  globalThis.__iupApply({ op: 'textpassword', id: id, on: on });
})

EM_JS(void, iupwasmJsTextFilter, (int id, const char* mode), {
  globalThis.__iupApply({ op: 'textfilter', id: id, mode: UTF8ToString(mode) });
})

EM_JS(void, iupwasmJsTextOverwrite, (int id, int on), {
  globalThis.__iupApply({ op: 'textoverwrite', id: id, on: on });
})

EM_JS(void, iupwasmJsTextScrollTo, (int id, int lin), {
  globalThis.__iupApply({ op: 'textscrollto', id: id, lin: lin });
})

/* fix=1 rewrites the text (rejected or replaced edit); either way it releases the edit queue */
EM_JS(void, iupwasmJsTextEditDone, (int id, int fix, const char* value, int caret), {
  globalThis.__iupApply({ op: 'texteditdone', id: id, fix: fix, value: UTF8ToString(value), caret: caret });
})

/* the DOM sends the text as it was before the edit, so MASK, NC and ACTION see the old value */
EMSCRIPTEN_KEEPALIVE void iupwasmDispatchTextEdit(int id, const char* oldvalue, const char* insert,
                                                  int start, int end, int remove_dir, int keyseq)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  IFnis cb;
  Icallback vc;
  int ret;

  if (!ih)
    return;

  if (iupwasmKeyIgnored(keyseq))
  {
    iupwasmJsTextEditDone(id, 1, oldvalue ? oldvalue : "", start);
    return;
  }

  iupAttribSetStr(ih, "_IUPWASM_EDITOLD", oldvalue ? oldvalue : "");
  cb = (IFnis)IupGetCallback(ih, "ACTION");
  ret = iupEditCallActionCb(ih, cb, (insert && insert[0]) ? insert : NULL, start, end,
                            ih->data->mask, ih->data->nc, remove_dir, 1);
  if (!iupObjectCheck(ih))
    return;
  iupAttribSet(ih, "_IUPWASM_EDITOLD", NULL);

  if (ret == 0)
  {
    iupwasmJsTextEditDone(id, 1, oldvalue ? oldvalue : "", start);
    return;
  }

  if (ret > 0)
  {
    char rep[2];
    char* fixed;
    rep[0] = (char)ret;
    rep[1] = 0;
    fixed = iupStrInsert(oldvalue ? oldvalue : "", rep, start, end, 1);
    iupwasmJsTextEditDone(id, 1, fixed ? fixed : "", start + 1);
    if (fixed && fixed != oldvalue)
      free(fixed);
  }
  else
    iupwasmJsTextEditDone(id, 0, "", 0);

  vc = IupGetCallback(ih, "VALUECHANGED_CB");
  if (vc)
    vc(ih);
}

EMSCRIPTEN_KEEPALIVE int iupwasmDispatchTextAction(int id, int ch, const char* newvalue)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  IFnis cb;
  if (!ih)
    return IUP_DEFAULT;
  cb = (IFnis)IupGetCallback(ih, "ACTION");
  if (cb)
    return cb(ih, ch, (char*)newvalue);
  return IUP_DEFAULT;
}

EMSCRIPTEN_KEEPALIVE void iupwasmDispatchValueChanged(int id)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  Icallback cb;
  if (!ih)
    return;
  cb = IupGetCallback(ih, "VALUECHANGED_CB");
  if (cb)
    cb(ih);
}

EMSCRIPTEN_KEEPALIVE void iupwasmDispatchTextCaret(int id, int lin, int col, int pos)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  IFniii cb;
  if (!ih)
    return;
  cb = (IFniii)IupGetCallback(ih, "CARET_CB");
  if (!cb)
    return;
  if (pos != ih->data->last_caret_pos)
  {
    ih->data->last_caret_pos = pos;
    cb(ih, lin, col, pos);
  }
}

EMSCRIPTEN_KEEPALIVE void iupwasmDispatchSpin(int id, int inc)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  IFni cb;
  if (!ih)
    return;
  cb = (IFni)IupGetCallback(ih, "SPIN_CB");
  if (cb)
    cb(ih, inc);
}

static int wasmTextSetValueAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id)
    iupwasmJsTextSetValue(id, value ? value : "");
  return 0;
}

static char* wasmTextGetValueAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  char* editing = iupAttribGet(ih, "_IUPWASM_EDITOLD");
  if (editing)
    return editing;
  if (!id)
    return NULL;
  p = iupwasmJsTextGetValue(id);
  r = iupStrReturnStr(p);
  free(p);
  return r;
}

static int wasmTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && value)
    iupwasmJsTextAppend(id, value, ih->data->is_multiline);
  return 0;
}

static int wasmTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  int pos = 0, min, max;

  if (!id || !iupAttribGetBoolean(ih, "SPIN"))
    return 1;

  iupStrToInt(value, &pos);
  min = iupAttribGetInt(ih, "SPINMIN");
  max = iupAttribGetInt(ih, "SPINMAX");
  if (max < min) max = min;
  if (pos < min) pos = min;
  else if (pos > max) pos = max;
  iupwasmJsTextSpinPos(id, pos);

  /* SPINAUTO=NO keeps the counter apart from the text, which the application owns */
  if (iupAttribGetBoolean(ih, "SPINAUTO"))
    iupwasmJsTextSetValue(id, iupStrReturnInt(pos));
  return 1;
}

static char* wasmTextGetSpinValueAttrib(Ihandle* ih)
{
  if (!iupAttribGetBoolean(ih, "SPIN"))
    return NULL;
  if (!iupAttribGetBoolean(ih, "SPINAUTO"))
    return iupAttribGet(ih, "SPINVALUE");
  return wasmTextGetValueAttrib(ih);
}

static int wasmTextSetSpinRangeAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  (void)value;
  if (id && iupAttribGetBoolean(ih, "SPIN"))
    iupwasmJsTextSpinRange(id, iupAttribGetInt(ih, "SPINMIN"), iupAttribGetInt(ih, "SPINMAX"),
                           iupAttribGetInt(ih, "SPININC"), !iupAttribGetBoolean(ih, "SPINAUTO"));
  return 1;
}

static int wasmTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id)
    iupwasmJsTextSetReadOnly(id, iupStrBoolean(value));
  return 1;
}

static int wasmTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && value)
    iupwasmJsTextSetPlaceholder(id, value);
  return 1;
}

static int wasmTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  const char* css = "left";
  if (iupStrEqualNoCase(value, "ARIGHT")) css = "right";
  else if (iupStrEqualNoCase(value, "ACENTER")) css = "center";
  if (id)
    iupwasmJsTextSetAlign(id, css);
  return 1;
}

static int wasmTextSetNCAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  int nc = 0;
  iupStrToInt(value, &nc);
  if (id)
    iupwasmJsTextSetMaxLength(id, nc);
  return 1;
}

static char* wasmTextGetCaretPosAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  return id ? iupStrReturnInt(iupwasmJsTextGetCaret(id)) : NULL;
}

static int wasmTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), pos = 0;
  if (id && iupStrToInt(value, &pos))
    iupwasmJsTextSetCaret(id, pos);
  return 0;
}

static char* wasmTextGetSelectionPosAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  if (!id)
    return NULL;
  p = (char*)(intptr_t)iupwasmJsTextGetSelectionPos(id);
  r = iupStrReturnStr(p);
  free(p);
  return r;
}

static int wasmTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), start = 0, end = 0;
  if (id && iupStrToIntInt(value, &start, &end, ':') == 2)
    iupwasmJsTextSetSelectionPos(id, start, end);
  return 0;
}

static char* wasmTextGetSelectedTextAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  if (!id)
    return NULL;
  p = (char*)(intptr_t)iupwasmJsTextGetSelectedText(id);
  r = iupStrReturnStr(p);
  free(p);
  return r;
}

static int wasmTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && value)
    iupwasmJsTextSetSelectedText(id, value);
  return 0;
}

static int wasmTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && value)
    iupwasmJsTextInsert(id, value);
  return 0;
}

static char* wasmTextGetCountAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  return id ? iupStrReturnInt(iupwasmJsTextCount(id)) : NULL;
}

static int wasmTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');
  if (ih->handle)
    iupwasmJsSetPadding(iupwasmIdOf(ih), ih->data->horiz_padding, ih->data->vert_padding);
  return 0;
}

static int wasmTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), n = 8;
  iupStrToInt(value, &n);
  if (id)
    iupwasmJsTextSetTabSize(id, n);
  return 1;
}

static char* wasmTextGetCaretAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  if (!id) return NULL;
  p = (char*)(intptr_t)iupwasmJsTextGetCaretLC(id);
  if (!ih->data->is_multiline && p && strchr(p, ','))
    r = iupStrReturnStr(strchr(p, ',') + 1);
  else
    r = iupStrReturnStr(p);
  free(p);
  return r;
}

static int wasmTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), lin = 1, col = 1;
  if (id && value && iupStrToIntInt(value, &lin, &col, ',') > 0)
  {
    if (!ih->data->is_multiline) { col = lin; lin = 1; }  /* single-line CARET is just the column */
    iupwasmJsTextSetCaretLC(id, lin, col);
  }
  return 0;
}

static char* wasmTextGetSelectionAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  if (!id) return NULL;
  p = (char*)(intptr_t)iupwasmJsTextGetSelectionLC(id);
  if (!p || !*p) { free(p); return NULL; }
  if (ih->data->is_multiline)
    r = iupStrReturnStr(p);
  else
  {
    int l1, c1, l2, c2;
    r = iupStrToLinColRange(p, &l1, &c1, &l2, &c2) ? iupStrReturnIntInt(c1, c2, ':') : NULL;
  }
  free(p);
  return r;
}

static int wasmTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), l1 = 1, c1 = 1, l2 = 1, c2 = 1;
  char p1[40] = "", p2[40] = "";
  if (!id || !value) return 0;
  if (iupStrEqualNoCase(value, "NONE")) { iupwasmJsTextSetSelectionLC(id, 0, 0, 0, 0); return 0; }
  if (iupStrEqualNoCase(value, "ALL")) { iupwasmJsTextSetSelectionLC(id, 1, 1, 999999, 999999); return 0; }
  iupStrToStrStr(value, p1, sizeof(p1), p2, sizeof(p2), ':');
  iupStrToIntInt(p1, &l1, &c1, ',');
  iupStrToIntInt(p2, &l2, &c2, ',');
  if (!ih->data->is_multiline) { c1 = l1; l1 = 1; c2 = l2; l2 = 1; }
  iupwasmJsTextSetSelectionLC(id, l1, c1, l2, c2);
  return 0;
}

static char* wasmTextGetLineCountAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  if (!id || !ih->data->is_multiline) return "1";
  return iupStrReturnInt(iupwasmJsTextLineCount(id));
}

static char* wasmTextGetLineValueAttrib(Ihandle* ih)
{
  int id = iupwasmIdOf(ih);
  char* p, *r;
  if (!id) return NULL;
  p = (char*)(intptr_t)iupwasmJsTextGetLineValue(id);
  r = iupStrReturnStr(p);
  free(p);
  return r;
}

static int wasmTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && value)
    iupwasmJsTextClipboard(id, value);
  return 0;
}

IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  int id = iupwasmIdOf(ih);
  if (id && ih->data->is_multiline)
    iupwasmJsTextScrollTop(id, pos < 0 ? 0 : pos);
}

static int wasmTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), pos = 0;
  if (id && iupStrToInt(value, &pos))
  {
    if (ih->data->is_multiline)
      iupwasmJsTextScrollToPos(id, pos);
    else
      iupwasmJsTextSetCaret(id, pos < 0 ? 0 : pos);
  }
  return 0;
}

static int wasmTextSetPasswordAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id && !ih->data->is_multiline)
    iupwasmJsTextPassword(id, iupStrBoolean(value));
  return 1;
}

static int wasmTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  int id = iupwasmIdOf(ih);
  return id ? iupwasmJsTextXY2Pos(id, x, y) : -1;
}

static int wasmTextMapMethod(Ihandle* ih)
{
  char* val;
  int password = iupAttribGetBoolean(ih, "PASSWORD");
  int spin = iupAttribGetBoolean(ih, "SPIN") && !ih->data->is_multiline;
  int wordwrap = iupAttribGetBoolean(ih, "WORDWRAP");
  int id = iupwasmJsCreateText(ih->data->is_multiline, password && !ih->data->is_multiline, spin, ih->data->has_formatting, wordwrap);
  ih->handle = (InativeHandle*)(intptr_t)id;
  iupwasmRegisterHandle(id, ih);

  if (spin)
  {
    int noauto = !iupAttribGetBoolean(ih, "SPINAUTO");
    iupwasmJsTextSpinRange(id, iupAttribGetInt(ih, "SPINMIN"), iupAttribGetInt(ih, "SPINMAX"),
                           iupAttribGetInt(ih, "SPININC"), noauto);
    val = iupAttribGet(ih, "SPINVALUE");
    if (val)
    {
      int pos = 0;
      iupStrToInt(val, &pos);
      iupwasmJsTextSpinPos(id, pos);
      if (!noauto)
        iupwasmJsTextSetValue(id, val);
    }
    iupwasmJsTextSpinWire(id, noauto, iupAttribGetBoolean(ih, "SPINWRAP"));
  }

  val = iupAttribGet(ih, "VALUE");
  if (val)
    iupwasmJsTextSetValue(id, val);
  if (iupAttribGetBoolean(ih, "READONLY"))
    iupwasmJsTextSetReadOnly(id, 1);
  val = iupAttribGet(ih, "CUEBANNER");
  if (val)
    iupwasmJsTextSetPlaceholder(id, val);

  if (ih->data->has_formatting)
    iupTextUpdateFormatTags(ih);

  iupwasmJsTextWire(id);
  iupwasmAddToParent(ih);
  IupSetCallback(ih, "_IUP_XY2POS_CB", (Icallback)wasmTextConvertXYToPos);

  return IUP_NOERROR;
}

IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  if (w) *w += 6;
  if (h) *h += 6;  /* 2px border + 4px vertical padding; line box itself is VISIBLELINES*charheight */
}

IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  (void)w;
  (void)h;
}

IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
  (void)ih;
  (void)h;
  if (w) *w += 18;  /* native number-input spin arrows */
}

EM_JS(int, iupwasmJsTextLcToPos, (int id, int lin, int col), {
  var req = { op: 'textlctopos', id: id, lin: lin, col: col };
  return typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
})

EM_JS(void, iupwasmJsTextPosToLc, (int id, int pos, int* lp, int* cp), {
  var req = { op: 'textpostolc', id: id, pos: pos };
  var r = typeof document === 'undefined' ? globalThis.__iupReadSync(req) : globalThis.__iupRead(req);
  HEAP32[lp >> 2] = r[0];
  HEAP32[cp >> 2] = r[1];
})

IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  int id = iupwasmIdOf(ih);
  if (pos)
    *pos = id ? iupwasmJsTextLcToPos(id, lin, col) : ((col > 0) ? col - 1 : 0);
}

IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  int id = iupwasmIdOf(ih);
  int l = 1, c = pos + 1;
  if (id)
    iupwasmJsTextPosToLc(id, pos, &l, &c);
  if (lin) *lin = l;
  if (col) *col = c;
}

IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih)
{
  (void)ih;
  return NULL;
}

IUP_SDK_API void iupdrvTextAddFormatTagStopBulk(Ihandle* ih, void* state)
{
  (void)ih;
  (void)state;
}

static void wasmTextCssCat(char* css, int size, const char* str)
{
  int len = (int)strlen(css);
  if (len < size)
    iupStrCopyN(css + len, size - len, str);
}

IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk)
{
  int id = iupwasmIdOf(ih);
  int l1, c1, l2, c2, p1, p2, use_pos = 0;
  char css[512] = "";
  char* sel;
  char* selpos;
  char* v;
  unsigned char r, g, b;
  (void)bulk;

  if (!id || !ih->data->has_formatting)
    return;
  selpos = iupAttribGet(formattag, "SELECTIONPOS");
  sel = iupAttribGet(formattag, "SELECTION");
  if (iupStrToIntInt(selpos, &p1, &p2, ':') == 2)
    use_pos = 1;
  else if (!sel || !iupStrToLinColRange(sel, &l1, &c1, &l2, &c2))
    return;

  v = iupAttribGet(formattag, "WEIGHT");
  if (v && (iupStrEqualNoCase(v, "BOLD") || iupStrEqualNoCase(v, "SEMIBOLD") || iupStrEqualNoCase(v, "HEAVY")))
    wasmTextCssCat(css, sizeof(css), "font-weight:bold;");
  if (iupAttribGetBoolean(formattag, "ITALIC"))
    wasmTextCssCat(css, sizeof(css), "font-style:italic;");
  {
    char deco[40] = "";
    v = iupAttribGet(formattag, "UNDERLINE");
    if (v && !iupStrEqualNoCase(v, "NONE"))
      strcat(deco, "underline ");
    if (iupAttribGetBoolean(formattag, "STRIKEOUT"))
      strcat(deco, "line-through ");
    if (deco[0])
    {
      wasmTextCssCat(css, sizeof(css), "text-decoration:");
      wasmTextCssCat(css, sizeof(css), deco);
      wasmTextCssCat(css, sizeof(css), ";");
    }
  }
  v = iupAttribGet(formattag, "FGCOLOR");
  if (v && iupStrToRGB(v, &r, &g, &b))
  {
    char c[40];
    snprintf(c, sizeof(c), "color:rgb(%d,%d,%d);", r, g, b);
    wasmTextCssCat(css, sizeof(css), c);
  }
  v = iupAttribGet(formattag, "BGCOLOR");
  if (v && iupStrToRGB(v, &r, &g, &b))
  {
    char c[50];
    snprintf(c, sizeof(c), "background-color:rgb(%d,%d,%d);", r, g, b);
    wasmTextCssCat(css, sizeof(css), c);
  }
  v = iupAttribGet(formattag, "FONTSIZE");
  if (v)
  {
    int sz = 0;
    if (iupStrToInt(v, &sz) && sz > 0)
    {
      char c[30];
      snprintf(c, sizeof(c), "font-size:%dpt;", sz);
      wasmTextCssCat(css, sizeof(css), c);
    }
  }
  v = iupAttribGet(formattag, "FONTSCALE");  /* Markdown headings scale relative to the base font */
  if (v)
  {
    double sc = 0;
    if (iupStrEqualNoCase(v, "XX-SMALL")) sc = 0.5787037037037;
    else if (iupStrEqualNoCase(v, "X-SMALL")) sc = 0.6444444444444;
    else if (iupStrEqualNoCase(v, "SMALL")) sc = 0.8333333333333;
    else if (iupStrEqualNoCase(v, "MEDIUM")) sc = 1.0;
    else if (iupStrEqualNoCase(v, "LARGE")) sc = 1.2;
    else if (iupStrEqualNoCase(v, "X-LARGE")) sc = 1.44;
    else if (iupStrEqualNoCase(v, "XX-LARGE")) sc = 1.728;
    else iupStrToDouble(v, &sc);
    if (sc > 0)
    {
      char c[30];
      snprintf(c, sizeof(c), "font-size:%.3gem;", sc);
      wasmTextCssCat(css, sizeof(css), c);
    }
  }
  v = iupAttribGet(formattag, "FONTFACE");
  if (v && v[0])
  {
    char c[100];
    snprintf(c, sizeof(c), "font-family:%s;", v);
    wasmTextCssCat(css, sizeof(css), c);
  }
  v = iupAttribGet(formattag, "RISE");
  if (v)
  {
    int rise = 0;
    if (iupStrEqualNoCase(v, "SUPERSCRIPT")) wasmTextCssCat(css, sizeof(css), "vertical-align:super;");
    else if (iupStrEqualNoCase(v, "SUBSCRIPT")) wasmTextCssCat(css, sizeof(css), "vertical-align:sub;");
    else if (iupStrToInt(v, &rise) && rise != 0)
    {
      char c[40];
      snprintf(c, sizeof(c), "vertical-align:%dpx;", rise);
      wasmTextCssCat(css, sizeof(css), c);
    }
  }
  if (iupAttribGetBoolean(formattag, "SMALLCAPS"))
    wasmTextCssCat(css, sizeof(css), "font-variant:small-caps;");

  v = iupAttribGet(formattag, "IMAGE");
  if (v && v[0])
  {
    void* img = iupImageGetImage(v, ih, 0, NULL);
    int imgId = (int)(intptr_t)img;
    int w = 0, hh = 0;
    iupStrToInt(iupAttribGet(formattag, "WIDTH"), &w);
    iupStrToInt(iupAttribGet(formattag, "HEIGHT"), &hh);
    if (imgId)
    {
      if (use_pos)
        iupwasmJsTextAddImageTagPos(id, p1, p2, imgId, w, hh);
      else
        iupwasmJsTextAddImageTag(id, l1, c1, l2, c2, imgId, w, hh);
    }
  }

  v = iupAttribGet(formattag, "ALIGNMENT");
  if (v)
  {
    const char* a = "left";
    if (iupStrEqualNoCase(v, "CENTER") || iupStrEqualNoCase(v, "ACENTER")) a = "center";
    else if (iupStrEqualNoCase(v, "RIGHT") || iupStrEqualNoCase(v, "ARIGHT")) a = "right";
    else if (iupStrEqualNoCase(v, "JUSTIFY") || iupStrEqualNoCase(v, "AJUSTIFY")) a = "justify";
    if (use_pos)
      iupwasmJsTextAddAlignPos(id, p1, p2, a);
    else
      iupwasmJsTextAddAlign(id, l1, c1, l2, c2, a);
  }

  {
    char pcss[160] = "";
    int n;
    v = iupAttribGet(formattag, "INDENT");
    if (v && iupStrToInt(v, &n) && n > 0)
    {
      char c[40];
      snprintf(c, sizeof(c), "padding-left:%dpx;", n);
      strcat(pcss, c);
    }
    v = iupAttribGet(formattag, "LINESPACING");
    if (v)
    {
      char c[40] = "";
      if (iupStrEqualNoCase(v, "SINGLE")) strcpy(c, "line-height:1;");
      else if (iupStrEqualNoCase(v, "ONEHALF")) strcpy(c, "line-height:1.5;");
      else if (iupStrEqualNoCase(v, "DOUBLE")) strcpy(c, "line-height:2;");
      else if (iupStrToInt(v, &n) && n > 0) snprintf(c, sizeof(c), "line-height:%dpx;", n);
      if (c[0]) strcat(pcss, c);
    }
    v = iupAttribGet(formattag, "SPACEBEFORE");
    if (v && iupStrToInt(v, &n) && n > 0)
    {
      char c[40];
      snprintf(c, sizeof(c), "margin-top:%dpx;", n);
      strcat(pcss, c);
    }
    v = iupAttribGet(formattag, "SPACEAFTER");
    if (v && iupStrToInt(v, &n) && n > 0)
    {
      char c[40];
      snprintf(c, sizeof(c), "margin-bottom:%dpx;", n);
      strcat(pcss, c);
    }
    v = iupAttribGet(formattag, "WRAP");
    if (v && !iupStrBoolean(v))
      strcat(pcss, "white-space:pre;");
    if (pcss[0])
    {
      if (use_pos)
        iupwasmJsTextAddPCssPos(id, p1, p2, pcss);
      else
        iupwasmJsTextAddPCss(id, l1, c1, l2, c2, pcss);
    }
  }

  v = iupAttribGet(formattag, "NUMBERING");
  if (v && !iupStrEqualNoCase(v, "NONE"))
  {
    char* nstyle = iupAttribGet(formattag, "NUMBERINGSTYLE");
    if (!nstyle) nstyle = "";
    if (use_pos)
      iupwasmJsTextAddNumberingPos(id, p1, p2, v, nstyle);
    else
      iupwasmJsTextAddNumbering(id, l1, c1, l2, c2, v, nstyle);
  }

  v = iupAttribGet(formattag, "LINK");
  if (v && v[0])
  {
    int idx = iupAttribGetInt(ih, "_IUP_WASMLINK_COUNT");
    char name[40];
    snprintf(name, sizeof(name), "_IUP_WASMLINK_%d", idx);
    iupAttribSetStr(ih, name, v);
    iupAttribSetInt(ih, "_IUP_WASMLINK_COUNT", idx + 1);
    if (use_pos)
      iupwasmJsTextAddLinkPos(id, p1, p2, idx);
    else
      iupwasmJsTextAddLink(id, l1, c1, l2, c2, idx);
  }

  if (css[0])
  {
    if (use_pos)
      iupwasmJsTextAddTagPos(id, p1, p2, css);
    else
      iupwasmJsTextAddTag(id, l1, c1, l2, c2, css);
  }
}

EMSCRIPTEN_KEEPALIVE void iupwasmTextLinkClick(int id, int idx)
{
  Ihandle* ih = iupwasmHandleFromId(id);
  char name[40];
  char* url;
  IFns cb;
  if (!ih)
    return;
  snprintf(name, sizeof(name), "_IUP_WASMLINK_%d", idx);
  url = iupAttribGet(ih, name);
  if (!url)
    return;
  cb = (IFns)IupGetCallback(ih, "LINK_CB");
  if (cb)
  {
    int ret = cb(ih, url);
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_DEFAULT)
      iupTextOpenLink(ih, url);
  }
  else
    iupTextOpenLink(ih, url);
}

static int wasmTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  (void)value;
  if (id && ih->data->is_multiline)
    iupwasmJsTextClearTags(id);
  return 0;
}

static int wasmTextSetFilterAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id)
    iupwasmJsTextFilter(id, value ? value : "");
  return 1;
}

static int wasmTextSetOverwriteAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih);
  if (id)
    iupwasmJsTextOverwrite(id, iupStrBoolean(value));
  return 1;
}

static int wasmTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  int id = iupwasmIdOf(ih), lin = 1, col = 1;
  if (id && value)
  {
    if (!ih->data->is_multiline)
    {
      iupStrToInt(value, &col);
      iupwasmJsTextSetCaret(id, col > 1 ? col - 1 : 0);
      return 0;
    }
    iupStrToIntInt(value, &lin, &col, ',');
    if (lin < 1) lin = 1;
    iupwasmJsTextScrollTo(id, lin);
  }
  return 0;
}

static void wasmTextParseRunCss(const char* css, const char* pcss, Ihandle* formattag)
{
  const char* v;

  if (strstr(css, "font-weight:bold"))
    IupSetAttribute(formattag, "WEIGHT", "BOLD");
  if (strstr(css, "font-style:italic"))
    IupSetAttribute(formattag, "ITALIC", "YES");
  if (strstr(css, "line-through"))
    IupSetAttribute(formattag, "STRIKEOUT", "YES");

  v = strstr(css, "font-family:");
  if (v)
  {
    char face[80];
    int i = 0;
    v += 12;
    while (v[i] && v[i] != ';' && i < (int)sizeof(face) - 1)
    {
      face[i] = v[i];
      i++;
    }
    face[i] = 0;
    IupSetStrAttribute(formattag, "FONTFACE", face);
  }

  v = strstr(css, "font-size:");
  if (v)
  {
    char value[40];
    double size = 0;
    int i = 0;

    v += 10;
    while (v[i] && v[i] != ';' && i < (int)sizeof(value) - 1)
    {
      value[i] = v[i];
      i++;
    }
    value[i] = 0;

    if (iupStrToDouble(value, &size) && size > 0)
    {
      if (strstr(value, "em"))
        IupSetDouble(formattag, "FONTSCALE", size);
      else
        IupSetInt(formattag, "FONTSIZE", (int)(size + 0.5));
    }
  }

  v = strstr(pcss, "padding-left:");
  if (v)
  {
    int indent = 0;
    if (iupStrToInt(v + 13, &indent) && indent > 0)
      IupSetInt(formattag, "INDENT", indent);
  }
}

IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
  int id = iupwasmIdOf(ih);
  char* runs;
  char* line;
  char* saveptr;

  if (!id || !ih->data->is_multiline || !ih->data->has_formatting)
    return 0;

  runs = iupwasmJsTextGetFormatRuns(id);
  if (!runs)
    return 1;

  line = strtok_r(runs, "\n", &saveptr);
  while (line)
  {
    char css[512] = "", pcss[256] = "";
    int start = 0, end = 0, link = -1;
    char* field = line;
    int index = 0;

    while (field && index < 5)
    {
      char* tab = strchr(field, '\t');
      if (tab)
        *tab = 0;

      switch (index)
      {
      case 0: iupStrToInt(field, &start); break;
      case 1: iupStrToInt(field, &end); break;
      case 2: iupStrCopyN(css, sizeof(css), field); break;
      case 3: iupStrCopyN(pcss, sizeof(pcss), field); break;
      case 4: iupStrToInt(field, &link); break;
      }

      field = tab ? tab + 1 : NULL;
      index++;
    }

    if (end > start)
    {
      Ihandle* formattag = IupUser();
      IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", start, end);
      IupAppend(bulk_tag, formattag);

      wasmTextParseRunCss(css, pcss, formattag);

      if (link >= 0)
      {
        char name[40];
        char* url;
        snprintf(name, sizeof(name), "_IUP_WASMLINK_%d", link);
        url = iupAttribGet(ih, name);
        if (url)
          IupSetStrAttribute(formattag, "LINK", url);
      }
    }

    line = strtok_r(NULL, "\n", &saveptr);
  }

  free(runs);
  return 1;
}

static int wasmTextSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
  int ret = set(ih, value);
  if (iupwasmIdOf(ih))
    iupStrToInt(wasmTextGetCaretPosAttrib(ih), &ih->data->last_caret_pos);
  return ret;
}

static int wasmTextSetValueAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetValueAttrib);
}

static int wasmTextSetAppendAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetAppendAttrib);
}

static int wasmTextSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetCaretPosAttrib);
}

static int wasmTextSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetSelectionPosAttrib);
}

static int wasmTextSetSelectedTextAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetSelectedTextAttrib);
}

static int wasmTextSetInsertAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetInsertAttrib);
}

static int wasmTextSetCaretAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetCaretAttrib);
}

static int wasmTextSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetSelectionAttrib);
}

static int wasmTextSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetClipboardAttrib);
}

static int wasmTextSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetScrollToPosAttrib);
}

static int wasmTextSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
  return wasmTextSetSilent(ih, value, wasmTextSetScrollToAttrib);
}

IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  ic->Map = wasmTextMapMethod;
  ic->UnMap = iupdrvBaseUnMapMethod;
  ic->LayoutUpdate = iupdrvBaseLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "VALUE", wasmTextGetValueAttrib, wasmTextSetValueAttribSilent, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", NULL, wasmTextSetReadOnlyAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMIN", NULL, wasmTextSetSpinRangeAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", NULL, wasmTextSetSpinRangeAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", NULL, wasmTextSetSpinRangeAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINVALUE", wasmTextGetSpinValueAttrib, wasmTextSetSpinValueAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", NULL, wasmTextSetAppendAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CUEBANNER", NULL, wasmTextSetCueBannerAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALIGNMENT", NULL, wasmTextSetAlignmentAttrib, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, iupdrvBaseSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, iupdrvBaseSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG", NULL, iupTextSetAddFormatTagAttrib, NULL, NULL, IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", NULL, iupTextSetAddFormatTagHandleAttrib, NULL, NULL, IUPAF_IHANDLE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", NULL, wasmTextSetRemoveFormattingAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NC", NULL, wasmTextSetNCAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", wasmTextGetCaretPosAttrib, wasmTextSetCaretPosAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", wasmTextGetSelectionPosAttrib, wasmTextSetSelectionPosAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", wasmTextGetSelectedTextAttrib, wasmTextSetSelectedTextAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", NULL, wasmTextSetInsertAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", wasmTextGetCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, wasmTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "TABSIZE", NULL, wasmTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", wasmTextGetCaretAttrib, wasmTextSetCaretAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", wasmTextGetSelectionAttrib, wasmTextSetSelectionAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", wasmTextGetLineCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", wasmTextGetLineValueAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPBOARD", NULL, wasmTextSetClipboardAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", NULL, wasmTextSetScrollToPosAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PASSWORD", NULL, wasmTextSetPasswordAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", NULL, wasmTextSetFilterAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", iupwasmGetScrollVisibleAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OVERWRITE", NULL, wasmTextSetOverwriteAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", NULL, wasmTextSetScrollToAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
}
