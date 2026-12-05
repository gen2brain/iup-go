/** \file
 * \brief Text Control
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_class.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_array.h"
#include "iup_mask.h"
#include "iup_text.h"
#include "iup_image.h"
#include "iup_drvfont.h"

#include "iupefl_drv.h"


/****************************************************************
                     Image Overlay Management
****************************************************************/

typedef struct _IeflImageOverlay {
  Evas_Object* image_obj;
  int item_pos;
  struct _IeflImageOverlay* next;
} IeflImageOverlay;

static Evas_Object* eflTextGetTextblock(Ihandle* ih)
{
  return (Evas_Object*)iupAttribGet(ih, "_IUP_EFL_TEXTBLOCK");
}

static void eflTextUpdateImageOverlays(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  IeflImageOverlay* overlay;
  Evas_Object* textblock;
  Evas_Coord tx, ty;
  Evas_Textblock_Cursor* cur;

  if (!entry)
    return;

  overlay = (IeflImageOverlay*)iupAttribGet(ih, "_IUP_EFL_IMAGE_OVERLAYS");
  if (!overlay)
    return;

  textblock = eflTextGetTextblock(ih);
  if (!textblock)
    return;

  {
    Eina_Rect geom = efl_gfx_entity_geometry_get(textblock);
    tx = geom.x; ty = geom.y;
  }

  evas_object_textblock_size_formatted_get(textblock, NULL, NULL);

  cur = evas_object_textblock_cursor_new(textblock);
  if (!cur)
    return;

  while (overlay)
  {
    Evas_Coord cx, cy, cw, ch;

    evas_textblock_cursor_pos_set(cur, overlay->item_pos);

    if (evas_textblock_cursor_format_item_geometry_get(cur, &cx, &cy, &cw, &ch))
    {
      efl_gfx_entity_position_set(overlay->image_obj, EINA_POSITION2D(tx + cx, ty + cy));
      efl_gfx_entity_size_set(overlay->image_obj, EINA_SIZE2D(cw, ch));
      efl_gfx_entity_visible_set(overlay->image_obj, EINA_TRUE);
    }
    else
    {
      efl_gfx_entity_visible_set(overlay->image_obj, EINA_FALSE);
    }

    overlay = overlay->next;
  }

  evas_textblock_cursor_free(cur);
}

static void eflTextImageOverlayResizeCB(void* data, Evas* e, Evas_Object* obj, void* event_info)
{
  (void)e;
  (void)obj;
  (void)event_info;
  eflTextUpdateImageOverlays((Ihandle*)data);
}

static void eflTextImageOverlayMoveCB(void* data, Evas* e, Evas_Object* obj, void* event_info)
{
  (void)e;
  (void)obj;
  (void)event_info;
  eflTextUpdateImageOverlays((Ihandle*)data);
}

static void eflTextDestroyImageOverlays(Ihandle* ih)
{
  IeflImageOverlay* overlay;
  Evas_Object* textblock;

  overlay = (IeflImageOverlay*)iupAttribGet(ih, "_IUP_EFL_IMAGE_OVERLAYS");

  while (overlay)
  {
    IeflImageOverlay* next = overlay->next;
    if (overlay->image_obj)
      efl_del(overlay->image_obj);
    free(overlay);
    overlay = next;
  }

  iupAttribSet(ih, "_IUP_EFL_IMAGE_OVERLAYS", NULL);

  textblock = eflTextGetTextblock(ih);
  if (textblock)
  {
    evas_object_event_callback_del_full(textblock, EVAS_CALLBACK_RESIZE, eflTextImageOverlayResizeCB, ih);
    evas_object_event_callback_del_full(textblock, EVAS_CALLBACK_MOVE, eflTextImageOverlayMoveCB, ih);
  }
}


/****************************************************************
                     Callbacks
****************************************************************/

IUP_DRV_API void iupeflTextSetCursor(Eo* entry, int pos)
{
  Efl_Text_Cursor_Object* main_cur = efl_text_interactive_main_cursor_get(entry);
  if (main_cur)
    efl_text_cursor_object_position_set(main_cur, pos);
}

IUP_DRV_API void iupeflTextDeleteRange(Eo* entry, int start, int end)
{
  Efl_Text_Cursor_Object* cur_start = efl_ui_textbox_cursor_create(entry);
  Efl_Text_Cursor_Object* cur_end = efl_ui_textbox_cursor_create(entry);
  if (cur_start && cur_end)
  {
    efl_text_cursor_object_position_set(cur_start, start);
    efl_text_cursor_object_position_set(cur_end, end);
    efl_text_cursor_object_range_delete(cur_start, cur_end);
  }
  if (cur_start) efl_del(cur_start);
  if (cur_end) efl_del(cur_end);
  iupeflTextSetCursor(entry, start);
}

IUP_DRV_API void iupeflTextInsertAt(Eo* entry, int pos, const char* text)
{
  Efl_Text_Cursor_Object* cur = efl_ui_textbox_cursor_create(entry);
  if (cur)
  {
    efl_text_cursor_object_position_set(cur, pos);
    efl_text_cursor_object_text_insert(cur, text);
    efl_del(cur);
  }
  iupeflTextSetCursor(entry, pos + eina_unicode_utf8_get_len(text));
}

static int eflTextOverwriteChar(Ihandle* ih, Eo* entry, const Efl_Text_Change_Info* info)
{
  Efl_Text_Cursor_Object* cur;
  Eina_Unicode next = 0;

  if (info->type != EFL_TEXT_CHANGE_TYPE_INSERT || !info->content || info->length != 1 ||
      info->content[0] == '\n' || !iupAttribGetBoolean(ih, "OVERWRITE"))
    return 0;

  cur = efl_ui_textbox_cursor_create(entry);
  if (cur)
  {
    efl_text_cursor_object_position_set(cur, (int)(info->position + info->length));
    next = efl_text_cursor_object_content_get(cur);
    efl_del(cur);
  }

  return next != 0 && next != '\n' && next != 0x2028 && next != 0x2029;
}

static void eflTextCallCaretCb(Ihandle* ih);

static void eflTextChangedCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  int caret_before = ih->data->last_caret_pos;
  Efl_Text_Change_Info* info = (Efl_Text_Change_Info*)ev->info;
  IFnis action_cb;
  IFn value_cb;
  int ret, overwrite;
  const char* content = info->content;

  if (ih->data->disable_callbacks)
    return;

  overwrite = eflTextOverwriteChar(ih, ev->object, info);

  if (info->type == EFL_TEXT_CHANGE_TYPE_INSERT && info->content && info->length > 0)
  {
    const char* filter = iupAttribGet(ih, "FILTER");
    if (filter)
    {
      Eo* entry = ev->object;
      Eina_Bool reject = EINA_FALSE;
      char* xform = NULL;

      if (iupStrEqualNoCase(filter, "NUMBER"))
      {
        const char* p = info->content;
        while (*p)
        {
          if (*p < '0' || *p > '9') { reject = EINA_TRUE; break; }
          p++;
        }
      }
      else if (iupStrEqualNoCase(filter, "UPPERCASE") || iupStrEqualNoCase(filter, "LOWERCASE"))
      {
        Eina_Bool to_upper = iupStrEqualNoCase(filter, "UPPERCASE");
        Eina_Bool changed = EINA_FALSE;
        size_t n = strlen(info->content);
        xform = (char*)malloc(n + 1);
        if (xform)
        {
          for (size_t i = 0; i < n; i++)
          {
            xform[i] = (char)(to_upper ? iup_toupper(info->content[i]) : iup_tolower(info->content[i]));
            if (xform[i] != info->content[i]) changed = EINA_TRUE;
          }
          xform[n] = 0;
          if (!changed) { free(xform); xform = NULL; }
        }
      }

      if (reject || xform)
      {
        ih->data->disable_callbacks = 1;
        Efl_Text_Cursor_Object* cur_start = efl_ui_textbox_cursor_create(entry);
        Efl_Text_Cursor_Object* cur_end = efl_ui_textbox_cursor_create(entry);
        if (cur_start && cur_end)
        {
          efl_text_cursor_object_position_set(cur_start, (int)info->position);
          efl_text_cursor_object_position_set(cur_end, (int)(info->position + info->length));
          efl_text_cursor_object_range_delete(cur_start, cur_end);
          if (xform)
          {
            efl_text_cursor_object_position_set(cur_start, (int)info->position);
            efl_text_cursor_object_text_insert(cur_start, xform);
            Efl_Text_Cursor_Object* main_cur = efl_text_interactive_main_cursor_get(entry);
            if (main_cur)
              efl_text_cursor_object_position_set(main_cur, (int)info->position + (int)strlen(xform));
          }
        }
        if (cur_start) efl_del(cur_start);
        if (cur_end) efl_del(cur_end);
        ih->data->disable_callbacks = 0;
        if (reject)
        {
          free(xform);
          return;
        }
        content = xform;
      }
    }
  }

  action_cb = (IFnis)IupGetCallback(ih, "ACTION");

  if (action_cb || ih->data->mask || ih->data->nc)
  {
    const char* insert_value = NULL;
    int start, end;
    int remove_dir = 0;

    if (info->type == EFL_TEXT_CHANGE_TYPE_INSERT)
    {
      insert_value = content;
      start = (int)info->position;
      end = start + overwrite;
    }
    else
    {
      Efl_Text_Cursor_Object* main_cur = efl_text_interactive_main_cursor_get(ev->object);
      start = (int)info->position;
      if (main_cur && efl_text_cursor_object_position_get(main_cur) < start)
        start = efl_text_cursor_object_position_get(main_cur);
      end = start + (int)info->length;
      remove_dir = 1;
    }

    ih->data->disable_callbacks = 1;
    if (insert_value)
      iupeflTextDeleteRange(ev->object, start, start + (int)info->length);
    else
      iupeflTextInsertAt(ev->object, start, info->content);
    ih->data->disable_callbacks = 0;

    ret = iupEditCallActionCb(ih, action_cb, insert_value, start, end, ih->data->mask, ih->data->nc, remove_dir, 1);

    ih->data->disable_callbacks = 1;
    if (ret == 0)
      iupeflTextSetCursor(ev->object, insert_value ? start : end);
    else if (insert_value)
    {
      char replacement[2];
      if (ret != -1 && info->length == 1)
      {
        replacement[0] = (char)ret;
        replacement[1] = 0;
        insert_value = replacement;
      }
      iupeflTextInsertAt(ev->object, start, insert_value);
    }
    else
      iupeflTextDeleteRange(ev->object, start, end);
    ih->data->disable_callbacks = 0;

    if (ret == 0)
    {
      if (content != info->content) free((char*)content);
      return;
    }
  }

  if (overwrite)
  {
    int pos = (int)(info->position + info->length);
    ih->data->disable_callbacks = 1;
    iupeflTextDeleteRange(ev->object, pos, pos + 1);
    ih->data->disable_callbacks = 0;
  }

  if (content != info->content) free((char*)content);

  value_cb = (IFn)IupGetCallback(ih, "VALUECHANGED_CB");
  if (value_cb)
    value_cb(ih);

  if (iupObjectCheck(ih))
  {
    ih->data->last_caret_pos = caret_before;
    eflTextCallCaretCb(ih);
  }
}

static void eflTextCallCaretCb(Ihandle* ih)
{
  IFniii cb;
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cursor = entry ? efl_text_interactive_main_cursor_get(entry) : NULL;
  Efl_Text_Cursor_Object* line_cursor;
  int pos, lin, col, line_start_pos;

  if (!cursor)
    return;

  pos = efl_text_cursor_object_position_get(cursor);
  if (pos == ih->data->last_caret_pos)
    return;
  ih->data->last_caret_pos = pos;

  cb = (IFniii)IupGetCallback(ih, "CARET_CB");
  if (!cb) return;

  lin = efl_text_cursor_object_line_number_get(cursor) + 1;
  col = 1;

  line_cursor = efl_ui_textbox_cursor_create(entry);
  if (line_cursor)
  {
    efl_text_cursor_object_line_number_set(line_cursor, lin - 1);
    efl_text_cursor_object_move(line_cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
    line_start_pos = efl_text_cursor_object_position_get(line_cursor);
    col = pos - line_start_pos + 1;
    efl_del(line_cursor);
  }

  if (cb(ih, lin, col, pos) == IUP_CLOSE)
    IupExitLoop();
}

static void eflTextCursorChangedCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  Efl_Text_Cursor_Object* cursor = (Efl_Text_Cursor_Object*)ev->object;

  if (ih->data->disable_callbacks)
  {
    if (cursor)
      ih->data->last_caret_pos = efl_text_cursor_object_position_get(cursor);
    return;
  }

  eflTextCallCaretCb(ih);
}

static void eflSpinChangedCallback(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  IFni cb;
  int pos;

  if (ih->data->disable_callbacks)
    return;

  pos = (int)efl_ui_range_value_get(ev->object);

  cb = (IFni)IupGetCallback(ih, "SPIN_CB");
  if (cb)
    cb(ih, pos);

  IFn vcb = (IFn)IupGetCallback(ih, "VALUECHANGED_CB");
  if (vcb)
    vcb(ih);
}

/****************************************************************
                     Attributes
****************************************************************/

static int eflTextSetValueAttrib(Ihandle* ih, const char* value)
{
  Eo* widget = iupeflGetWidget(ih);

  if (!widget)
    return 0;

  if (iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    if (!iupAttribGetBoolean(ih, "SPINAUTO"))
    {
      iupAttribSetStr(ih, "_IUPEFL_SPIN_TEXT", value);
      Eo* text_button = efl_content_get(efl_part(widget, "efl.text_button"));
      if (text_button)
        efl_text_set(text_button, value ? value : "");
    }
    else if (value && value[0])
    {
      int val = 0; iupStrToInt(value, &val);
      ih->data->disable_callbacks = 1;
      efl_ui_range_value_set(widget, (double)val);
      ih->data->disable_callbacks = 0;
    }
    return 0;
  }

  ih->data->disable_callbacks = 1;

  if (value && value[0])
    iupeflSetText(widget, value);
  else
    iupeflSetText(widget, "");

  if (ih->data->is_multiline)
  {
    Efl_Text_Cursor_Object* cur = efl_text_interactive_main_cursor_get(widget);
    if (cur)
      efl_text_cursor_object_move(cur, EFL_TEXT_CURSOR_MOVE_TYPE_FIRST);
  }

  ih->data->disable_callbacks = 0;

  return 0;
}

static char* eflTextGetValueAttrib(Ihandle* ih)
{
  Eo* widget = iupeflGetWidget(ih);

  if (!widget)
    return NULL;

  if (iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    if (!iupAttribGetBoolean(ih, "SPINAUTO"))
    {
      char* text = iupAttribGet(ih, "_IUPEFL_SPIN_TEXT");
      if (text && text[0])
        return iupStrReturnStr(text);
      return NULL;
    }
    int val = (int)efl_ui_range_value_get(widget);
    return iupStrReturnInt(val);
  }

  const char* text = iupeflGetText(widget);
  return iupStrReturnStr(text ? text : "");
}

static int eflTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  Eo* widget = iupeflGetWidget(ih);

  if (!widget || !iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (value)
  {
    int val = 0, min = iupAttribGetInt(ih, "SPINMIN"), max = iupAttribGetInt(ih, "SPINMAX");
    iupStrToInt(value, &val);
    if (max < min) max = min;
    if (val < min) val = min;
    else if (val > max) val = max;
    ih->data->disable_callbacks = 1;
    efl_ui_range_value_set(widget, (double)val);
    ih->data->disable_callbacks = 0;

    if (!iupAttribGetBoolean(ih, "SPINAUTO"))
    {
      Eo* text_button = efl_content_get(efl_part(widget, "efl.text_button"));
      if (text_button)
      {
        char* text_value = iupAttribGet(ih, "_IUPEFL_SPIN_TEXT");
        if (text_value)
          efl_text_set(text_button, text_value);
      }
    }
  }

  return 0;
}

static char* eflTextGetSpinValueAttrib(Ihandle* ih)
{
  Eo* widget = iupeflGetWidget(ih);

  if (!widget || !iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "0";

  int val = (int)efl_ui_range_value_get(widget);
  return iupStrReturnInt(val);
}

/* EFL's spin rejects min==max and value out of range; widen a degenerate range and clamp the value. */
static void eflSpinApplyLimits(Ihandle* ih, Eo* widget, int min, int max)
{
  double cur = efl_ui_range_value_get(widget);

  if (max < min) max = min;
  if (cur < min) cur = min;
  else if (cur > max) cur = max;

  ih->data->disable_callbacks = 1;
  efl_ui_range_limits_set(widget, (double)min, (double)(max > min ? max : min + 1));
  efl_ui_range_value_set(widget, cur);
  ih->data->disable_callbacks = 0;
}

static int eflTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
  Eo* widget = iupeflGetWidget(ih);

  if (widget && iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    int min = 0;
    if (value) iupStrToInt(value, &min);
    eflSpinApplyLimits(ih, widget, min, iupAttribGetInt(ih, "SPINMAX"));
  }

  return 1;
}

static int eflTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
  Eo* widget = iupeflGetWidget(ih);

  if (widget && iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    int max = 0;
    if (value) iupStrToInt(value, &max);
    eflSpinApplyLimits(ih, widget, iupAttribGetInt(ih, "SPINMIN"), max);
  }

  return 1;
}

static int eflTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
  Eo* widget = iupeflGetWidget(ih);

  if (widget && iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    if (value)
    {
      int inc = 0; iupStrToInt(value, &inc);
      efl_ui_range_step_set(widget, (double)inc);
    }
  }

  return 1;
}

static int eflTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  efl_text_interactive_editable_set(entry, iupStrBoolean(value) ? EINA_FALSE : EINA_TRUE);

  return 0;
}

static char* eflTextGetReadOnlyAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "NO";

  return efl_text_interactive_editable_get(entry) ? "NO" : "YES";
}

static char* eflTextGetScrollVisibleAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Evas_Object* tb;
  Evas_Coord wx, wy, ww, wh;
  Evas_Coord fw, fh;
  int sb_h = 0, sb_v = 0;

  if (!ih->data->is_multiline || !entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "NO";
  if (!efl_ui_textbox_scrollable_get(entry))
    return "NO";
  tb = (Evas_Object*)iupAttribGet(ih, "_IUP_EFL_TEXTBLOCK");
  if (!tb)
    return "NO";
  evas_object_geometry_get(entry, &wx, &wy, &ww, &wh);
  evas_object_textblock_size_formatted_get(tb, &fw, &fh);
  if (ih->data->sb & IUP_SB_HORIZ) sb_h = (fw > ww);
  if (ih->data->sb & IUP_SB_VERT)  sb_v = (fh > wh);
  if (sb_h && sb_v) return "YES";
  if (sb_h) return "HORIZONTAL";
  if (sb_v) return "VERTICAL";
  return "NO";
}

static int eflTextSetPasswordAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  efl_text_password_set(entry, iupStrBoolean(value) ? EINA_TRUE : EINA_FALSE);

  return 0;
}

static int eflTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int pos = 0;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  iupStrToInt(value, &pos);

  Efl_Text_Cursor_Object* cur = efl_text_interactive_main_cursor_get(entry);
  if (cur)
    efl_text_cursor_object_position_set(cur, pos);

  return 0;
}

static char* eflTextGetCaretPosAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  int pos = 0;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "0";

  Efl_Text_Cursor_Object* cur = efl_text_interactive_main_cursor_get(entry);
  if (cur)
    pos = efl_text_cursor_object_position_get(cur);

  return iupStrReturnInt(pos);
}

static int eflTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int start = 0, end = 0;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!value || !value[0])
  {
    efl_text_interactive_all_unselect(entry);
    return 0;
  }

  if (iupStrEqualNoCase(value, "NONE"))
  {
    efl_text_interactive_all_unselect(entry);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    efl_text_interactive_all_select(entry);
    return 0;
  }

  if (ih->data->is_multiline)
  {
    int lin1 = 1, col1 = 1, lin2 = 1, col2 = 1;
    if (!iupStrToLinColRange(value, &lin1, &col1, &lin2, &col2))
      return 0;
    iupdrvTextConvertLinColToPos(ih, lin1, col1, &start);
    iupdrvTextConvertLinColToPos(ih, lin2, col2, &end);
  }
  else
  {
    if (iupStrToIntInt(value, &start, &end, ':') != 2)
      return 0;
    if (start < 1) start = 1;
    if (end < 1) end = 1;
    start--; end--;
  }

  {
    Efl_Text_Cursor_Object* cur = efl_ui_textbox_cursor_create(entry);
    Efl_Text_Cursor_Object* cur2 = efl_ui_textbox_cursor_create(entry);

    if (cur && cur2)
    {
      efl_text_cursor_object_position_set(cur, start);
      efl_text_cursor_object_position_set(cur2, end);
      efl_text_interactive_selection_cursors_set(entry, cur, cur2);
    }
  }

  return 0;
}

static char* eflTextGetSelectionAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* sel_start, *sel_end;
  int start, end;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  if (!efl_text_interactive_have_selection_get(entry))
    return NULL;

  efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
  if (!sel_start || !sel_end)
    return NULL;

  start = efl_text_cursor_object_position_get(sel_start);
  end = efl_text_cursor_object_position_get(sel_end);

  if (ih->data->is_multiline)
  {
    int lin1, col1, lin2, col2;
    iupdrvTextConvertPosToLinCol(ih, start, &lin1, &col1);
    iupdrvTextConvertPosToLinCol(ih, end, &lin2, &col2);
    return iupStrReturnStrf("%d,%d:%d,%d", lin1, col1, lin2, col2);
  }
  return iupStrReturnIntInt(start + 1, end + 1, ':');
}

static char* eflTextGetSelectedTextAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* sel_start, *sel_end;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  if (!efl_text_interactive_have_selection_get(entry))
    return NULL;

  efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
  if (!sel_start || !sel_end)
    return NULL;

  char* text = efl_text_cursor_object_range_text_get(sel_start, sel_end);
  if (text && text[0])
  {
    char* ret = iupStrReturnStr(text);
    free(text);
    return ret;
  }

  return NULL;
}

static int eflTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* sel_start, *sel_end;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!efl_text_interactive_have_selection_get(entry))
    return 0;

  efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
  if (!sel_start || !sel_end)
    return 0;

  ih->data->disable_callbacks = 1;

  efl_text_cursor_object_range_delete(sel_start, sel_end);

  if (value && value[0])
    efl_text_cursor_object_text_insert(sel_start, value);

  ih->data->disable_callbacks = 0;

  return 0;
}

static void eflTextScrollEndJob(void* data)
{
  Ihandle* ih = (Ihandle*)data;
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cur;

  iupAttribSet(ih, "_IUP_EFL_SCROLL_JOB", NULL);
  if (!entry)
    return;

  cur = efl_text_interactive_main_cursor_get(entry);
  if (cur)
  {
    Eina_Rect rect = efl_text_cursor_object_cursor_geometry_get(cur, EFL_TEXT_CURSOR_TYPE_BEFORE);
    efl_ui_scrollable_scroll(entry, rect, EINA_FALSE);
  }
}

static int eflTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cur;
  int pos;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  ih->data->disable_callbacks = 1;

  cur = efl_text_interactive_main_cursor_get(entry);
  if (cur)
  {
    efl_text_cursor_object_move(cur, EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
    pos = efl_text_cursor_object_position_get(cur);

    if (ih->data->is_multiline && ih->data->append_newline && pos != 0)
    {
      char* joined = (char*)malloc(strlen(value ? value : "") + 2);
      joined[0] = '\n';
      strcpy(joined + 1, value ? value : "");
      efl_text_cursor_object_text_insert(cur, joined);
      free(joined);
    }
    else if (value)
      efl_text_cursor_object_text_insert(cur, value);

    if (ih->data->is_multiline && ih->data->append_scroll && !iupAttribGet(ih, "_IUP_EFL_SCROLL_JOB"))
      iupAttribSet(ih, "_IUP_EFL_SCROLL_JOB", (char*)ecore_job_add(eflTextScrollEndJob, ih));
  }

  ih->data->disable_callbacks = 0;

  return 0;
}

static int eflTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!value)
    value = "";

  ih->data->disable_callbacks = 1;

  Efl_Text_Cursor_Object* sel_start = NULL, *sel_end = NULL;
  Efl_Text_Cursor_Object* cur = efl_text_interactive_main_cursor_get(entry);
  efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
  if (efl_text_interactive_have_selection_get(entry) && sel_start && sel_end &&
      efl_text_cursor_object_position_get(sel_start) != efl_text_cursor_object_position_get(sel_end))
  {
    efl_text_cursor_object_range_delete(sel_start, sel_end);
    cur = sel_start;
  }

  if (cur)
    efl_text_cursor_object_text_insert(cur, value);

  ih->data->disable_callbacks = 0;

  return 0;
}

static int eflTextSetActiveAttrib(Ihandle* ih, const char* value)
{
  return iupBaseSetActiveAttrib(ih, value);
}

static int eflTextSetBgColorAttrib(Ihandle* ih, const char* value)
{
  if (iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  return iupeflSetBgColorAttrib(ih, value);
}

static int eflTextSetFgColorAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  unsigned char r, g, b;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  efl_text_color_set(entry, r, g, b, 255);
  return 1;
}

static void eflTextScrollToCursor(Eo* entry, Efl_Text_Cursor_Object* cur)
{
  Eina_Rect rect;
  if (!efl_ui_textbox_scrollable_get(entry))
    return;
  rect = efl_text_cursor_object_cursor_geometry_get(cur, EFL_TEXT_CURSOR_TYPE_BEFORE);
  efl_ui_scrollable_scroll(entry, rect, EINA_FALSE);
}

static void eflTextScrollToPosition(Ihandle* ih, Eo* entry, int pos)
{
  Efl_Text_Cursor_Object* cur;

  if (ih->data->is_multiline)
  {
    cur = efl_ui_textbox_cursor_create(entry);
    if (!cur)
      return;
    efl_text_cursor_object_position_set(cur, pos);
    eflTextScrollToCursor(entry, cur);
    efl_del(cur);
    return;
  }

  cur = efl_text_interactive_main_cursor_get(entry);
  if (cur)
  {
    efl_text_cursor_object_position_set(cur, pos);
    eflTextScrollToCursor(entry, cur);
  }
}

IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cur;
  Eina_Rect rect;
  Eina_Position2D content;

  if (!entry || !ih->data->is_multiline || !efl_ui_textbox_scrollable_get(entry))
    return;

  cur = efl_ui_textbox_cursor_create(entry);
  if (!cur)
    return;
  efl_text_cursor_object_position_set(cur, pos);
  rect = efl_text_cursor_object_cursor_geometry_get(cur, EFL_TEXT_CURSOR_TYPE_BEFORE);
  efl_del(cur);

  content = efl_ui_scrollable_content_pos_get(entry);
  efl_ui_scrollable_content_pos_set(entry, EINA_POSITION2D(content.x, rect.y));
}

static int eflTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int pos = 0;

  if (!entry || !value || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    if (iupStrToIntInt(value, &lin, &col, ',') < 1) return 0;
    if (lin < 1) lin = 1;
    if (col < 1) col = 1;
    iupdrvTextConvertLinColToPos(ih, lin, col, &pos);
  }
  else
  {
    if (!iupStrToInt(value, &pos)) return 0;
    pos--;
    if (pos < 0) pos = 0;
  }

  eflTextScrollToPosition(ih, entry, pos);
  return 0;
}

static int eflTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int pos = 0;

  if (!entry || !value || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  eflTextScrollToPosition(ih, entry, pos);
  return 0;
}

static int eflTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  double align = 0.0;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (iupStrEqualNoCase(value, "ACENTER"))
    align = 0.5;
  else if (iupStrEqualNoCase(value, "ARIGHT"))
    align = 1.0;

  efl_text_horizontal_align_set(entry, align);
  return 1;
}

static char* eflTextGetAlignmentAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  double align;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "ALEFT";

  align = efl_text_horizontal_align_get(entry);
  if (align > 0.75)
    return "ARIGHT";
  else if (align > 0.25)
    return "ACENTER";
  return "ALEFT";
}

static int eflTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cursor;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;
  if (!value)
    return 0;

  cursor = efl_text_interactive_main_cursor_get(entry);
  if (!cursor)
    return 0;

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1;
    int line_start_pos;
    Efl_Text_Cursor_Object* line_cursor;

    iupStrToIntInt(value, &lin, &col, ',');
    if (lin < 1) lin = 1;
    if (col < 1) col = 1;

    line_cursor = efl_ui_textbox_cursor_create(entry);
    if (!line_cursor)
      return 0;

    efl_text_cursor_object_line_number_set(line_cursor, lin - 1);
    efl_text_cursor_object_move(line_cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
    line_start_pos = efl_text_cursor_object_position_get(line_cursor);

    efl_text_cursor_object_position_set(cursor, line_start_pos + col - 1);

    efl_del(line_cursor);
  }
  else
  {
    int pos = 1;
    iupStrToInt(value, &pos);
    pos--;
    if (pos < 0) pos = 0;
    efl_text_cursor_object_position_set(cursor, pos);
  }

  return 0;
}

static char* eflTextGetCaretAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cursor;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  cursor = efl_text_interactive_main_cursor_get(entry);
  if (!cursor)
    return NULL;

  if (!ih->data->is_multiline)
    return iupStrReturnInt(efl_text_cursor_object_position_get(cursor) + 1);

  {
    Efl_Text_Cursor_Object* line_cursor;
    int lin, col;
    int line_start_pos, cursor_pos;

    lin = efl_text_cursor_object_line_number_get(cursor) + 1;

    line_cursor = efl_ui_textbox_cursor_create(entry);
    if (!line_cursor)
      return iupStrReturnIntInt(lin, 1, ',');

    efl_text_cursor_object_line_number_set(line_cursor, lin - 1);
    efl_text_cursor_object_move(line_cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
    line_start_pos = efl_text_cursor_object_position_get(line_cursor);
    cursor_pos = efl_text_cursor_object_position_get(cursor);
    col = cursor_pos - line_start_pos + 1;

    efl_del(line_cursor);

    return iupStrReturnIntInt(lin, col, ',');
  }
}

static int eflTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cursor_start, *cursor_end;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!value)
    return 0;

  if (iupStrEqualNoCase(value, "COPY"))
    efl_ui_textbox_selection_copy(entry);
  else if (iupStrEqualNoCase(value, "CUT"))
    efl_ui_textbox_selection_cut(entry);
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    Ihandle* clipboard = IupClipboard();
    char* text = iupStrDup(IupGetAttribute(clipboard, "TEXT"));
    IupDestroy(clipboard);
    if (text && iupObjectCheck(ih) && ih->handle)
      eflTextSetInsertAttrib(ih, text);
    free(text);
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
  {
    if (efl_text_interactive_have_selection_get(entry))
    {
      efl_text_interactive_selection_cursors_get(entry, &cursor_start, &cursor_end);
      if (cursor_start && cursor_end)
        efl_text_cursor_object_range_delete(cursor_start, cursor_end);
    }
  }

  return 0;
}

static char* eflTextGetCountAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* text;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "0";

  text = efl_text_get(entry);
  if (!text)
    return "0";

  {
    int count = 0;
    const char* p;
    for (p = text; *p; p++)
      if (((unsigned char)*p & 0xC0) != 0x80)
        count++;
    return iupStrReturnInt(count);
  }
}

static char* eflTextGetLineCountAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* text;
  const char* p;
  int count = 1;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "1";

  text = efl_text_get(entry);
  if (!text || !*text)
    return "1";

  p = text;
  while (*p)
  {
    if (*p == '\n')
      count++;
    p++;
  }

  return iupStrReturnInt(count);
}

static char* eflTextGetLineValueAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cursor;
  Efl_Text_Cursor_Object* line_start;
  Efl_Text_Cursor_Object* line_end;
  char* line_text;
  char* ret;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  cursor = efl_text_interactive_main_cursor_get(entry);
  if (!cursor)
    return NULL;

  line_start = efl_ui_textbox_cursor_create(entry);
  line_end = efl_ui_textbox_cursor_create(entry);
  if (!line_start || !line_end)
  {
    if (line_start) efl_del(line_start);
    if (line_end) efl_del(line_end);
    return NULL;
  }

  efl_text_cursor_object_position_set(line_start, efl_text_cursor_object_position_get(cursor));
  efl_text_cursor_object_position_set(line_end, efl_text_cursor_object_position_get(cursor));

  efl_text_cursor_object_move(line_start, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
  efl_text_cursor_object_move(line_end, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_END);

  line_text = efl_text_cursor_object_range_text_get(line_start, line_end);

  efl_del(line_start);
  efl_del(line_end);

  if (line_text)
  {
    ret = iupStrReturnStr(line_text);
    free(line_text);
    return ret;
  }

  return NULL;
}

static int eflTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int start = 0, end = 0;
  Efl_Text_Cursor_Object* cursor_start;
  Efl_Text_Cursor_Object* cursor_end;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (!value || !value[0])
  {
    efl_text_interactive_all_unselect(entry);
    return 0;
  }

  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;

  if (start < 0) start = 0;
  if (end < 0) end = 0;

  cursor_start = efl_ui_textbox_cursor_create(entry);
  cursor_end = efl_ui_textbox_cursor_create(entry);

  if (cursor_start && cursor_end)
  {
    efl_text_cursor_object_position_set(cursor_start, start);
    efl_text_cursor_object_position_set(cursor_end, end);
    efl_text_interactive_selection_cursors_set(entry, cursor_start, cursor_end);
  }

  return 0;
}

static char* eflTextGetSelectionPosAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* sel_start, *sel_end;
  int start_pos, end_pos;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  if (!efl_text_interactive_have_selection_get(entry))
    return NULL;

  efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
  if (!sel_start || !sel_end)
    return NULL;

  start_pos = efl_text_cursor_object_position_get(sel_start);
  end_pos = efl_text_cursor_object_position_get(sel_end);

  if (start_pos == end_pos)
    return NULL;

  return iupStrReturnIntInt(start_pos, end_pos, ':');
}

static int eflTextSetNCAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    ih->data->nc = 0;
  else
    { int tmp = 0; iupStrToInt(value, &tmp); ih->data->nc = tmp; }
  return 0;
}

static int eflTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  efl_text_set(efl_part(entry, "efl.text_guide"), value ? value : "");
  return 1;
}

static char* eflTextGetCueBannerAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* text;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return NULL;

  text = efl_text_get(efl_part(entry, "efl.text_guide"));
  if (!text || !*text)
    return NULL;
  return iupStrReturnStr(text);
}

static int eflTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  Eo* entry = iupeflGetWidget(ih);
  int tabsize = 8;
  int charwidth, charheight;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  if (value)
    iupStrToInt(value, &tabsize);

  iupdrvFontGetCharSize(ih, &charwidth, &charheight);
  if (charwidth <= 0) charwidth = 8;

  efl_text_tab_stops_set(entry, tabsize * charwidth);
  return 0;
}

static char* eflTextGetTabSizeAttrib(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  int tabpixels;
  int charwidth, charheight;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return "8";

  tabpixels = efl_text_tab_stops_get(entry);

  iupdrvFontGetCharSize(ih, &charwidth, &charheight);
  if (charwidth > 0)
    return iupStrReturnInt(tabpixels / charwidth);
  return "8";
}

static int eflTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  int horiz = 0, vert = 0;
  Eo* entry;

  iupStrToIntInt(value, &horiz, &vert, 'x');

  ih->data->horiz_padding = horiz;
  ih->data->vert_padding = vert;

  entry = iupeflGetWidget(ih);
  if (entry && !iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    efl_gfx_hint_margin_set(entry, horiz, horiz, vert, vert);
  }

  return 0;
}

static char* eflTextGetPaddingAttrib(Ihandle* ih)
{
  return iupStrReturnIntInt(ih->data->horiz_padding, ih->data->vert_padding, 'x');
}

/****************************************************************
                     Link Support
****************************************************************/

static const char* eflTextFindLinkUrl(Ihandle* ih, int pos)
{
  int count = iupAttribGetInt(ih, "_IUP_LINK_COUNT");
  int i;

  for (i = 0; i < count; i++)
  {
    int start, end;
    char range_attr[80];
    const char* url;

    snprintf(range_attr, sizeof(range_attr), "_IUP_LINK_RANGE_%d", i);
    if (iupStrToIntInt(iupAttribGet(ih, range_attr), &start, &end, ':') == 2)
    {
      if (pos >= start && pos < end)
      {
        char url_attr[80];
        snprintf(url_attr, sizeof(url_attr), "_IUP_LINK_URL_%d", i);
        url = iupAttribGet(ih, url_attr);
        if (url)
          return url;
      }
    }
  }

  return NULL;
}

static void eflTextSetLinkCursor(Ihandle* ih, int over_link)
{
  Eo* entry = iupeflGetWidget(ih);
  if (!entry)
    return;

  if (over_link)
    efl_ui_widget_cursor_set(entry, "hand1");
  else
    efl_ui_widget_cursor_set(entry, NULL);
}

static void eflTextLinkRelease(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  Efl_Input_Pointer* pointer = ev->info;
  Eo* entry;
  Evas_Object* textblock;
  Eina_Position2D pos;
  Evas_Coord tx, ty;
  int button;
  Efl_Text_Cursor_Object* cursor;
  int char_pos;
  const char* url;

  button = efl_input_pointer_button_get(pointer);
  if (button != 1)
    return;

  entry = iupeflGetWidget(ih);
  if (!entry)
    return;

  textblock = eflTextGetTextblock(ih);
  if (!textblock)
    return;

  pos = efl_input_pointer_position_get(pointer);
  {
    Eina_Rect geom = efl_gfx_entity_geometry_get(textblock);
    tx = geom.x; ty = geom.y;
  }

  cursor = efl_ui_textbox_cursor_create(entry);
  if (!cursor)
    return;

  efl_text_cursor_object_char_coord_set(cursor, EINA_POSITION2D(pos.x - tx, pos.y - ty));
  char_pos = efl_text_cursor_object_position_get(cursor);
  efl_del(cursor);

  url = eflTextFindLinkUrl(ih, char_pos);
  if (url)
  {
    IFns cb = (IFns)IupGetCallback(ih, "LINK_CB");
    if (cb)
    {
      int ret = cb(ih, (char*)url);
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_DEFAULT)
        iupTextOpenLink(ih, url);
    }
    else
      iupTextOpenLink(ih, url);
  }
}

static void eflTextLinkMotion(void* data, const Efl_Event* ev)
{
  Ihandle* ih = (Ihandle*)data;
  Efl_Input_Pointer* pointer = ev->info;
  Eo* entry;
  Evas_Object* textblock;
  Eina_Position2D pos;
  Evas_Coord tx, ty;
  Efl_Text_Cursor_Object* cursor;
  int char_pos;
  const char* url;
  int over_link;

  entry = iupeflGetWidget(ih);
  if (!entry)
    return;

  textblock = eflTextGetTextblock(ih);
  if (!textblock)
    return;

  pos = efl_input_pointer_position_get(pointer);
  {
    Eina_Rect geom = efl_gfx_entity_geometry_get(textblock);
    tx = geom.x; ty = geom.y;
  }

  cursor = efl_ui_textbox_cursor_create(entry);
  if (!cursor)
    return;

  efl_text_cursor_object_char_coord_set(cursor, EINA_POSITION2D(pos.x - tx, pos.y - ty));
  char_pos = efl_text_cursor_object_position_get(cursor);
  efl_del(cursor);

  url = eflTextFindLinkUrl(ih, char_pos);
  over_link = (url != NULL);

  if (over_link != iupAttribGetInt(ih, "_IUP_EFL_OVER_LINK"))
  {
    iupAttribSetInt(ih, "_IUP_EFL_OVER_LINK", over_link);
    eflTextSetLinkCursor(ih, over_link);
  }
}

/****************************************************************
                     Methods
****************************************************************/

static int eflTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  Eo* entry = iupeflGetWidget(ih);
  Efl_Text_Cursor_Object* cur;
  Eina_Position2D entry_pos, text_pos;
  Eo* text_obj;
  int pos;

  if (!entry || !efl_isa(entry, EFL_UI_TEXTBOX_CLASS))
    return -1;

  cur = efl_ui_textbox_cursor_create(entry);
  if (!cur)
    return -1;

  /* the cursor works in text object coordinates, the mouse callbacks in widget coordinates */
  text_obj = efl_text_cursor_object_text_object_get(cur);
  entry_pos = efl_gfx_entity_position_get(entry);
  text_pos = text_obj ? efl_gfx_entity_position_get(text_obj) : entry_pos;
  efl_text_cursor_object_cluster_coord_set(cur, EINA_POSITION2D(entry_pos.x + x - text_pos.x, entry_pos.y + y - text_pos.y));
  pos = efl_text_cursor_object_position_get(cur);
  efl_del(cur);
  return pos;
}

static int eflTextMapMethod(Ihandle* ih)
{
  Eo* parent;
  Eo* parent_win;
  Eo* widget;
  char* value;
  int is_spin;

  parent = iupeflGetParentWidget(ih);
  if (!parent)
    return IUP_ERROR;

  /* EFL_UI_TEXTBOX_CLASS and EFL_UI_SPIN_BUTTON_CLASS require a proper window parent for their internal canvas objects. */
  parent_win = efl_provider_find(parent, EFL_UI_WIN_CLASS);
  if (!parent_win)
    parent_win = iupeflGetMainWindow();
  if (!parent_win)
    return IUP_ERROR;

  is_spin = iupAttribGetBoolean(ih, "SPIN");

  if (is_spin && !ih->data->is_multiline)
  {
    double min = (double)iupAttribGetInt(ih, "SPINMIN");
    double max = (double)iupAttribGetInt(ih, "SPINMAX");
    double inc = (double)iupAttribGetInt(ih, "SPININC");
    double val = (double)iupAttribGetInt(ih, "SPINVALUE");

    if (max < min) max = min;
    if (inc <= 0) inc = 1;
    if (val < min) val = min;
    else if (val > max) val = max;

    widget = efl_add(EFL_UI_SPIN_BUTTON_CLASS, parent_win);
    if (!widget)
      return IUP_ERROR;

    efl_ui_range_limits_set(widget, min, max > min ? max : min + 1);
    efl_ui_range_step_set(widget, inc);
    efl_ui_range_value_set(widget, val);
    efl_ui_spin_button_direct_text_input_set(widget, EINA_TRUE);

    if (iupAttribGetBoolean(ih, "SPINWRAP"))
      efl_ui_spin_button_wraparound_set(widget, EINA_TRUE);

    efl_event_callback_add(widget, EFL_UI_RANGE_EVENT_CHANGED, eflSpinChangedCallback, ih);

    iupAttribSet(ih, "_IUP_EFL_IS_SPINNER", "1");
  }
  else
  {
    widget = efl_add(EFL_UI_TEXTBOX_CLASS, parent_win);
    if (!widget)
      return IUP_ERROR;

    {
      Evas_Object* edje = elm_layout_edje_get(widget);
      if (edje)
      {
        Evas_Object* swallowed = edje_object_part_swallow_get(edje, "efl.text");
        if (!swallowed)
          swallowed = edje_object_part_swallow_get(edje, "elm.text");
        if (swallowed)
        {
          const char* obj_type = evas_object_type_get(swallowed);
          if (obj_type && strcmp(obj_type, "textblock") == 0)
          {
            iupAttribSet(ih, "_IUP_EFL_TEXTBLOCK", (char*)swallowed);
          }
          else
          {
            Eina_Iterator* it = evas_object_smart_iterator_new(swallowed);
            if (it)
            {
              Evas_Object* child;
              while (eina_iterator_next(it, (void**)&child))
              {
                obj_type = evas_object_type_get(child);
                if (obj_type && strcmp(obj_type, "textblock") == 0)
                {
                  iupAttribSet(ih, "_IUP_EFL_TEXTBLOCK", (char*)child);
                  break;
                }
              }
              eina_iterator_free(it);
            }
          }
        }
      }
    }

    Eina_Bool has_border = iupAttribGetBoolean(ih, "BORDER") ? EINA_TRUE : EINA_FALSE;

    if (ih->data->is_multiline)
    {
      Evas_Object* tb = eflTextGetTextblock(ih);

      efl_text_multiline_set(widget, EINA_TRUE);
      efl_ui_textbox_scrollable_set(widget, EINA_TRUE);
      if (tb)
        efl_canvas_textblock_newline_as_paragraph_separator_set(tb, EINA_TRUE);

      if (iupAttribGetBoolean(ih, "WORDWRAP"))
        efl_text_wrap_set(widget, EFL_TEXT_FORMAT_WRAP_WORD);
      else
        efl_text_wrap_set(widget, EFL_TEXT_FORMAT_WRAP_NONE);

      {
        Efl_Ui_Scrollbar_Mode on_mode = iupAttribGetBoolean(ih, "AUTOHIDE") ? EFL_UI_SCROLLBAR_MODE_AUTO : EFL_UI_SCROLLBAR_MODE_ON;
        Efl_Ui_Scrollbar_Mode hp = (ih->data->sb & IUP_SB_HORIZ) ? (iupAttribGetBoolean(ih, "WORDWRAP") ? EFL_UI_SCROLLBAR_MODE_AUTO : on_mode) : EFL_UI_SCROLLBAR_MODE_OFF;
        Efl_Ui_Scrollbar_Mode vp = (ih->data->sb & IUP_SB_VERT) ? on_mode : EFL_UI_SCROLLBAR_MODE_OFF;
        Eina_Iterator* it = efl_children_iterator_new(widget);
        Eo* child;

        EINA_ITERATOR_FOREACH(it, child)
        {
          if (efl_isa(child, EFL_UI_SCROLLBAR_INTERFACE))
          {
            efl_ui_scrollbar_bar_mode_set(child, hp, vp);
            if (!has_border && efl_isa(child, EFL_UI_LAYOUT_BASE_CLASS))
            {
              Evas_Object* edje = elm_layout_edje_get(child);
              if (edje)
              {
                edje_object_color_class_set(edje, "/bg/normal/entry", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
                edje_object_color_class_set(edje, "/bg/selected/entry/focus", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
              }
            }
          }
        }
        eina_iterator_free(it);
      }
    }
    else
    {
      efl_text_multiline_set(widget, EINA_FALSE);
      efl_ui_textbox_scrollable_set(widget, has_border);
    }

    if (iupAttribGetBoolean(ih, "PASSWORD"))
      efl_text_password_set(widget, EINA_TRUE);

    value = iupAttribGet(ih, "VALUE");
    if (value && value[0])
      iupeflSetText(widget, value);

    /* EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER only fires for user-initiated changes, not programmatic style changes. */
    efl_event_callback_add(widget, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, eflTextChangedCallback, ih);

    {
      Efl_Text_Cursor_Object* main_cur = efl_text_interactive_main_cursor_get(widget);
      if (main_cur)
        efl_event_callback_add(main_cur, EFL_TEXT_CURSOR_OBJECT_EVENT_CHANGED, eflTextCursorChangedCallback, ih);
    }
  }

  ih->handle = (InativeHandle*)widget;

  iupeflBaseAddCallbacks(ih, widget);
  IupSetCallback(ih, "_IUP_XY2POS_CB", (Icallback)eflTextConvertXYToPos);

  if (ih->data->is_multiline && !is_spin)
  {
    efl_event_callback_add(widget, EFL_EVENT_POINTER_UP, eflTextLinkRelease, ih);
    efl_event_callback_add(widget, EFL_EVENT_POINTER_MOVE, eflTextLinkMotion, ih);
  }

  iupeflAddToParent(ih);

  if (!iupAttribGet(ih, "_IUP_EFL_IS_SPINNER") && iupAttribGetBoolean(ih, "BORDER"))
    iupeflSetBgColorAttrib(ih, iupAttribGetStr(ih, "BGCOLOR"));

  iupeflApplyTextStyle(ih, widget);

  if (ih->data->formattags)
    iupTextUpdateFormatTags(ih);

  if (!iupAttribGetBoolean(ih, "CANFOCUS"))
    iupeflSetCanFocus(widget, 0);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

static void eflTextUnMapMethod(Ihandle* ih)
{
  Eo* entry = iupeflGetWidget(ih);
  Ecore_Job* job = (Ecore_Job*)iupAttribGet(ih, "_IUP_EFL_SCROLL_JOB");

  if (job)
  {
    ecore_job_del(job);
    iupAttribSet(ih, "_IUP_EFL_SCROLL_JOB", NULL);
  }

  eflTextDestroyImageOverlays(ih);

  if (entry)
  {
    if (iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
      efl_event_callback_del(entry, EFL_UI_RANGE_EVENT_CHANGED, eflSpinChangedCallback, ih);
    else
    {
      efl_event_callback_del(entry, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, eflTextChangedCallback, ih);

      if (ih->data->is_multiline)
      {
        efl_event_callback_del(entry, EFL_EVENT_POINTER_UP, eflTextLinkRelease, ih);
        efl_event_callback_del(entry, EFL_EVENT_POINTER_MOVE, eflTextLinkMotion, ih);
      }
    }

    iupeflBaseRemoveCallbacks(ih, entry);
    iupeflDelete(entry);
  }

  ih->handle = NULL;

}

static int eflTextSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  if (ih->handle)
    iupeflApplyTextStyle(ih, iupeflGetWidget(ih));

  return 1;
}

/****************************************************************
                     Driver Functions
****************************************************************/

static int efl_text_border_x = -1;
static int efl_text_border_y = -1;
static int efl_text_multiline_border_x = -1;
static int efl_text_multiline_border_y = -1;
static int efl_spinner_width = -1;
static int efl_spinner_height = -1;

static void eflTextMeasureBorders(void)
{
  Eo* temp_win;
  Eo* textbox;
  Eina_Size2D single_min;
  int charwidth, charheight;

  if (efl_text_border_x >= 0)
    return;

  temp_win = efl_add(EFL_UI_WIN_CLASS, iupeflGetLoop(),
                     efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC),
                     efl_text_set(efl_added, "iup_text_measure"));
  if (!temp_win)
  {
    efl_text_border_x = 10;
    efl_text_border_y = 6;
    efl_text_multiline_border_x = 10;
    efl_text_multiline_border_y = 4;
    efl_spinner_width = 80;
    efl_spinner_height = 34;
    return;
  }

  textbox = efl_add(EFL_UI_TEXTBOX_CLASS, temp_win);
  if (textbox)
  {
    Efl_Text_Cursor_Object* cursor;
    Eina_Rect cursor_rect;

    efl_text_multiline_set(textbox, EINA_FALSE);
    efl_text_set(textbox, "W");
    efl_gfx_entity_visible_set(textbox, EINA_TRUE);
    efl_canvas_group_calculate(textbox);
    single_min = efl_gfx_hint_size_combined_min_get(textbox);

    cursor = efl_text_interactive_main_cursor_get(textbox);
    if (cursor)
    {
      cursor_rect = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
      charwidth = cursor_rect.w > 0 ? cursor_rect.w : 8;
      charheight = cursor_rect.h > 0 ? cursor_rect.h : 16;
    }
    else
    {
      iupdrvFontGetCharSize(NULL, &charwidth, &charheight);
      if (charwidth <= 0) charwidth = 8;
      if (charheight <= 0) charheight = 16;
    }

    efl_text_border_x = single_min.w - charwidth;
    efl_text_border_y = single_min.h - charheight;

    if (efl_text_border_x < 0) efl_text_border_x = 0;
    if (efl_text_border_y < 0) efl_text_border_y = 0;

    efl_del(textbox);
  }
  else
  {
    efl_text_border_x = 10;
    efl_text_border_y = 6;
  }

  efl_text_multiline_border_x = efl_text_border_x;
  efl_text_multiline_border_y = efl_text_border_y;

  {
    Eo* spinner = efl_add(EFL_UI_SPIN_BUTTON_CLASS, temp_win);
    if (spinner)
    {
      Eina_Size2D spin_min;
      efl_ui_range_limits_set(spinner, 0, 100);
      efl_canvas_group_calculate(spinner);
      spin_min = efl_gfx_hint_size_combined_min_get(spinner);
      efl_spinner_width = spin_min.w;
      efl_spinner_height = spin_min.h;
      if (efl_spinner_width < 80) efl_spinner_width = 80;
      if (efl_spinner_height < 20) efl_spinner_height = 34;
      efl_del(spinner);
    }
    else
    {
      efl_spinner_width = 80;
      efl_spinner_height = 34;
    }
  }

  efl_del(temp_win);
}

IUP_DRV_API void iupeflTextGetBorder(int* border_x, int* border_y)
{
  eflTextMeasureBorders();

  if (border_x)
    *border_x = efl_text_border_x;
  if (border_y)
    *border_y = efl_text_border_y;
}

IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  eflTextMeasureBorders();

  if (ih->data && ih->data->is_multiline)
  {
    *w += efl_text_multiline_border_x;
    *h += efl_text_multiline_border_y;
  }
  else
  {
    if (iupAttribGetBoolean(ih, "SPIN"))
    {
      int add = efl_spinner_height - *h;
      if (add < 0) add = 0;
      *h += add;
    }
    else
    {
      *w += efl_text_border_x;
      *h += efl_text_border_y;
    }
  }
}

IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
  (void)ih;
  (void)h;
  eflTextMeasureBorders();

  if (*w < efl_spinner_width)
    *w = efl_spinner_width;
}

IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* text;
  int current_line = 1;
  int current_pos = 0;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    *pos = (lin - 1) * 80 + (col - 1);
    return;
  }

  text = iupeflGetText(entry);
  if (!text)
  {
    *pos = 0;
    return;
  }

  const char* p = text;
  while (*p && current_line < lin)
  {
    if (*p == '\n')
      current_line++;
    current_pos++;
    if ((*p & 0x80) == 0)        p++;
    else if ((*p & 0xE0) == 0xC0) p += 2;
    else if ((*p & 0xF0) == 0xE0) p += 3;
    else                           p += 4;
  }

  int line_len = 0;
  const char* lp = p;
  while (*lp && *lp != '\n')
  {
    line_len++;
    if ((*lp & 0x80) == 0)        lp++;
    else if ((*lp & 0xE0) == 0xC0) lp += 2;
    else if ((*lp & 0xF0) == 0xE0) lp += 3;
    else                            lp += 4;
  }

  int c = col - 1;
  if (c < 0) c = 0;
  if (c > line_len) c = line_len;

  *pos = current_pos + c;
}

IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* text;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
  {
    *lin = (pos / 80) + 1;
    *col = (pos % 80) + 1;
    return;
  }

  text = iupeflGetText(entry);
  if (!text)
  {
    *lin = 1;
    *col = 1;
    return;
  }

  int current_line = 1;
  int current_col = 1;
  int current_pos = 0;
  const char* p = text;

  while (*p && current_pos < pos)
  {
    if (*p == '\n')
    {
      current_line++;
      current_col = 1;
    }
    else
    {
      current_col++;
    }
    current_pos++;
    if ((*p & 0x80) == 0)        p++;
    else if ((*p & 0xE0) == 0xC0) p += 2;
    else if ((*p & 0xF0) == 0xE0) p += 3;
    else                           p += 4;
  }

  *lin = current_line;
  *col = current_col;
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

static int eflTextParseSelection(Ihandle* ih, const char* value, int* start, int* end)
{
  int lin_start = 1, col_start = 1, lin_end = 1, col_end = 1;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    *start = 0;
    *end = 0;
    return 1;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    Eo* entry = iupeflGetWidget(ih);
    const char* text = iupeflGetText(entry);
    *start = 0;
    *end = text ? (int)strlen(text) : 0;
    return 1;
  }

  if (!iupStrToLinColRange(value, &lin_start, &col_start, &lin_end, &col_end))
    return 0;

  if (lin_start < 1 || col_start < 1 || lin_end < 1 || col_end < 1)
    return 0;

  iupdrvTextConvertLinColToPos(ih, lin_start, col_start, start);
  iupdrvTextConvertLinColToPos(ih, lin_end, col_end, end);
  return 1;
}

static void eflTextBuildCharacterFormat(Ihandle* ih, Ihandle* formattag, char* format, int format_size)
{
  char* attr;
  int pos = (int)strlen(format);
  int remaining;

#define EFL_FMT_APPEND(s) do { remaining = format_size - pos; if (remaining > 1) pos += snprintf(format + pos, remaining, "%s", (s)); } while(0)

  attr = iupAttribGet(formattag, "FONTFACE");
  if (attr)
  {
    const char* mapped_name = iupFontGetPangoName(attr);
    remaining = format_size - pos;
    if (remaining > 1)
    {
      if (mapped_name)
        pos += snprintf(format + pos, remaining, "font=%s ", mapped_name);
      else
        pos += snprintf(format + pos, remaining, "font=%s ", attr);
    }
  }

  attr = iupAttribGet(formattag, "FONTSIZE");
  if (attr)
  {
    int val;
    if (iupStrToInt(attr, &val))
    {
      val = iupeflFontSizeToNative(val);
      if (val > 0)
      {
        remaining = format_size - pos;
        if (remaining > 1)
          pos += snprintf(format + pos, remaining, "font_size=%d ", val);
      }
    }
  }

  attr = iupAttribGet(formattag, "FONTSCALE");
  if (attr)
  {
    double fval = 0;
    if (iupStrEqualNoCase(attr, "XX-SMALL"))
      fval = 0.5806;
    else if (iupStrEqualNoCase(attr, "X-SMALL"))
      fval = 0.6944;
    else if (iupStrEqualNoCase(attr, "SMALL"))
      fval = 0.8333;
    else if (iupStrEqualNoCase(attr, "MEDIUM"))
      fval = 1.0;
    else if (iupStrEqualNoCase(attr, "LARGE"))
      fval = 1.2;
    else if (iupStrEqualNoCase(attr, "X-LARGE"))
      fval = 1.4400;
    else if (iupStrEqualNoCase(attr, "XX-LARGE"))
      fval = 1.7280;
    else
      iupStrToDouble(attr, &fval);

    if (fval > 0)
    {
      int base_size = 0;
      char* size_str = iupGetFontSizeAttrib(ih);
      if (size_str)
        iupStrToInt(size_str, &base_size);
      base_size = iupeflFontSizeToNative(base_size);
      if (base_size > 0)
      {
        int new_size = (int)(base_size * fval + 0.5);
        if (new_size > 0)
        {
          remaining = format_size - pos;
          if (remaining > 1)
            pos += snprintf(format + pos, remaining, "font_size=%d ", new_size);
        }
      }
    }
  }

  attr = iupAttribGet(formattag, "LANGUAGE");
  if (attr)
  {
    remaining = format_size - pos;
    if (remaining > 1)
      pos += snprintf(format + pos, remaining, "lang=%s ", attr);
  }

  attr = iupAttribGet(formattag, "STRETCH");
  if (attr)
  {
    if (iupStrEqualNoCase(attr, "EXTRA_CONDENSED"))
      EFL_FMT_APPEND("font_width=extracondensed ");
    else if (iupStrEqualNoCase(attr, "CONDENSED"))
      EFL_FMT_APPEND("font_width=condensed ");
    else if (iupStrEqualNoCase(attr, "SEMI_CONDENSED"))
      EFL_FMT_APPEND("font_width=semicondensed ");
    else if (iupStrEqualNoCase(attr, "SEMI_EXPANDED"))
      EFL_FMT_APPEND("font_width=semiexpanded ");
    else if (iupStrEqualNoCase(attr, "EXPANDED"))
      EFL_FMT_APPEND("font_width=expanded ");
    else if (iupStrEqualNoCase(attr, "EXTRA_EXPANDED"))
      EFL_FMT_APPEND("font_width=extraexpanded ");
    else
      EFL_FMT_APPEND("font_width=normal ");
  }

  attr = iupAttribGet(formattag, "ITALIC");
  if (attr)
  {
    if (iupStrBoolean(attr))
      EFL_FMT_APPEND("font_style=italic ");
    else
      EFL_FMT_APPEND("font_style=normal ");
  }

  attr = iupAttribGet(formattag, "STRIKEOUT");
  if (attr)
  {
    if (iupStrBoolean(attr))
    {
      unsigned char r = 0, g = 0, b = 0, a = 255;
      const char* fgattr = iupAttribGet(formattag, "FGCOLOR");
      if (fgattr)
        iupStrToRGB(fgattr, &r, &g, &b);
      else
        efl_text_color_get(iupeflGetWidget(ih), &r, &g, &b, &a);
      EFL_FMT_APPEND("strikethrough_type=single ");
      remaining = format_size - pos;
      if (remaining > 1)
        pos += snprintf(format + pos, remaining, "strikethrough_color=#%02X%02X%02X%02X ", r, g, b, a);
    }
    else
      EFL_FMT_APPEND("strikethrough_type=none ");
  }

  attr = iupAttribGet(formattag, "WEIGHT");
  if (attr)
  {
    if (iupStrEqualNoCase(attr, "EXTRALIGHT"))
      EFL_FMT_APPEND("font_weight=ultralight ");
    else if (iupStrEqualNoCase(attr, "LIGHT"))
      EFL_FMT_APPEND("font_weight=light ");
    else if (iupStrEqualNoCase(attr, "SEMIBOLD"))
      EFL_FMT_APPEND("font_weight=semibold ");
    else if (iupStrEqualNoCase(attr, "BOLD"))
      EFL_FMT_APPEND("font_weight=bold ");
    else if (iupStrEqualNoCase(attr, "EXTRABOLD"))
      EFL_FMT_APPEND("font_weight=extrabold ");
    else if (iupStrEqualNoCase(attr, "HEAVY"))
      EFL_FMT_APPEND("font_weight=black ");
    else
      EFL_FMT_APPEND("font_weight=normal ");
  }
  else
  {
    attr = iupAttribGet(formattag, "BOLD");
    if (attr)
    {
      if (iupStrBoolean(attr))
        EFL_FMT_APPEND("font_weight=bold ");
      else
        EFL_FMT_APPEND("font_weight=normal ");
    }
  }

  attr = iupAttribGet(formattag, "FGCOLOR");
  if (attr)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(attr, &r, &g, &b))
    {
      remaining = format_size - pos;
      if (remaining > 1)
        pos += snprintf(format + pos, remaining, "color=#%02X%02X%02X ", r, g, b);
    }
  }

  attr = iupAttribGet(formattag, "BGCOLOR");
  if (attr)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(attr, &r, &g, &b))
    {
      remaining = format_size - pos;
      if (remaining > 1)
        pos += snprintf(format + pos, remaining, "background_type=solid background_color=#%02X%02X%02X ", r, g, b);
    }
  }

  attr = iupAttribGet(formattag, "UNDERLINE");
  if (attr)
  {
    if (iupStrEqualNoCase(attr, "SINGLE") || iupStrEqualNoCase(attr, "DOUBLE") ||
        iupStrEqualNoCase(attr, "DOTTED") || iupStrBoolean(attr))
    {
      unsigned char r = 0, g = 0, b = 0, a = 255;
      const char* fgattr = iupAttribGet(formattag, "FGCOLOR");
      if (fgattr)
        iupStrToRGB(fgattr, &r, &g, &b);
      else
        efl_text_color_get(iupeflGetWidget(ih), &r, &g, &b, &a);

      if (iupStrEqualNoCase(attr, "DOUBLE"))
        EFL_FMT_APPEND("underline_type=double ");
      else if (iupStrEqualNoCase(attr, "DOTTED"))
        EFL_FMT_APPEND("underline_type=dashed ");
      else
        EFL_FMT_APPEND("underline_type=single ");

      remaining = format_size - pos;
      if (remaining > 1)
        pos += snprintf(format + pos, remaining, "underline_color=#%02X%02X%02X%02X ", r, g, b, a);

      if (iupStrEqualNoCase(attr, "DOUBLE"))
      {
        remaining = format_size - pos;
        if (remaining > 1)
          pos += snprintf(format + pos, remaining, "secondary_underline_color=#%02X%02X%02X%02X ", r, g, b, a);
      }
    }
    else
      EFL_FMT_APPEND("underline_type=none ");
  }

  attr = iupAttribGet(formattag, "LINK");
  if (attr)
  {
    if (!iupAttribGet(formattag, "FGCOLOR"))
      EFL_FMT_APPEND("color=#0000FF ");

    if (!iupAttribGet(formattag, "UNDERLINE"))
      EFL_FMT_APPEND("underline_type=single underline_color=#0000FFFF ");
  }

#undef EFL_FMT_APPEND
}

static void eflIntToRoman(int num, char* buf, int bufsize, int uppercase)
{
  static const int values[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
  static const char* upper_sym[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
  static const char* lower_sym[] = {"m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i"};
  const char** sym = uppercase ? upper_sym : lower_sym;
  int i, pos = 0;

  if (num <= 0 || num > 3999)
  {
    buf[0] = '?';
    buf[1] = '\0';
    return;
  }

  for (i = 0; i < 13 && num > 0; i++)
  {
    while (num >= values[i] && pos < bufsize - 4)
    {
      int len = (int)strlen(sym[i]);
      memcpy(buf + pos, sym[i], len);
      pos += len;
      num -= values[i];
    }
  }
  buf[pos] = '\0';
}

static int eflNumberingPrefix(int counter, const char* numbering, const char* style, char* buf, int bufsize)
{
  char number[64] = "";

  if (iupStrEqualNoCase(numbering, "BULLET"))
  {
    snprintf(buf, bufsize, "\xe2\x80\xa2 ");
    return (int)strlen(buf);
  }

  if (iupStrEqualNoCase(numbering, "ARABIC"))
    snprintf(number, sizeof(number), "%d", counter);
  else if (iupStrEqualNoCase(numbering, "LCLETTER"))
  {
    if (counter >= 1 && counter <= 26)
      snprintf(number, sizeof(number), "%c", 'a' + counter - 1);
    else
      snprintf(number, sizeof(number), "%d", counter);
  }
  else if (iupStrEqualNoCase(numbering, "UCLETTER"))
  {
    if (counter >= 1 && counter <= 26)
      snprintf(number, sizeof(number), "%c", 'A' + counter - 1);
    else
      snprintf(number, sizeof(number), "%d", counter);
  }
  else if (iupStrEqualNoCase(numbering, "LCROMAN"))
    eflIntToRoman(counter, number, sizeof(number), 0);
  else if (iupStrEqualNoCase(numbering, "UCROMAN"))
    eflIntToRoman(counter, number, sizeof(number), 1);
  else
    return 0;

  if (style)
  {
    if (iupStrEqualNoCase(style, "RIGHTPARENTHESIS"))
      snprintf(buf, bufsize, "%s) ", number);
    else if (iupStrEqualNoCase(style, "PARENTHESES"))
      snprintf(buf, bufsize, "(%s) ", number);
    else if (iupStrEqualNoCase(style, "PERIOD"))
      snprintf(buf, bufsize, "%s. ", number);
    else if (iupStrEqualNoCase(style, "NONUMBER"))
      snprintf(buf, bufsize, " ");
    else
      snprintf(buf, bufsize, "%s ", number);
  }
  else
    snprintf(buf, bufsize, "%s ", number);

  return (int)strlen(buf);
}

static void eflTextApplyNumbering(Eo* entry, int* p_start_pos, int* p_end_pos,
                                  const char* numbering, const char* style)
{
  Efl_Text_Cursor_Object* cursor;
  Efl_Text_Cursor_Object* tmp;
  int start_line, end_line, line;

  tmp = efl_ui_textbox_cursor_create(entry);
  if (!tmp)
    return;

  efl_text_cursor_object_position_set(tmp, *p_start_pos);
  start_line = efl_text_cursor_object_line_number_get(tmp);

  efl_text_cursor_object_position_set(tmp, *p_end_pos);
  end_line = efl_text_cursor_object_line_number_get(tmp);

  if (end_line > start_line)
  {
    efl_text_cursor_object_move(tmp, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
    if (efl_text_cursor_object_position_get(tmp) == *p_end_pos)
      end_line--;
  }

  efl_del(tmp);

  cursor = efl_ui_textbox_cursor_create(entry);
  if (!cursor)
    return;

  for (line = start_line; line <= end_line; line++)
  {
    char prefix[128];

    efl_text_cursor_object_line_number_set(cursor, line);
    efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);

    if (eflNumberingPrefix(line - start_line + 1, numbering, style, prefix, sizeof(prefix)) > 0)
      efl_text_cursor_object_text_insert(cursor, prefix);
  }

  efl_text_cursor_object_line_number_set(cursor, start_line);
  efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
  *p_start_pos = efl_text_cursor_object_position_get(cursor);

  efl_text_cursor_object_line_number_set(cursor, end_line);
  efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_END);
  *p_end_pos = efl_text_cursor_object_position_get(cursor);

  efl_del(cursor);
}

static void eflTextBuildParagraphFormat(Ihandle* formattag, char* format, int format_size)
{
  char* attr;
  int val;
  int pos = (int)strlen(format);
  int remaining;

#define EFL_FMT_APPEND(s) do { remaining = format_size - pos; if (remaining > 1) pos += snprintf(format + pos, remaining, "%s", (s)); } while(0)

  attr = iupAttribGet(formattag, "WRAP");
  if (attr && !iupStrBoolean(attr))
    EFL_FMT_APPEND("wrap=none ");

  attr = iupAttribGet(formattag, "ALIGNMENT");
  if (attr)
  {
    if (iupStrEqualNoCase(attr, "RIGHT"))
      EFL_FMT_APPEND("align=right ");
    else if (iupStrEqualNoCase(attr, "CENTER"))
      EFL_FMT_APPEND("align=center ");
    else
      EFL_FMT_APPEND("align=left ");
  }

  attr = iupAttribGet(formattag, "INDENT");
  if (attr && iupStrToInt(attr, &val))
  {
    remaining = format_size - pos;
    if (remaining > 1)
      pos += snprintf(format + pos, remaining, "left_margin=%d ", val);
  }

  attr = iupAttribGet(formattag, "INDENTRIGHT");
  if (attr && iupStrToInt(attr, &val))
  {
    remaining = format_size - pos;
    if (remaining > 1)
      pos += snprintf(format + pos, remaining, "right_margin=%d ", val);
  }

  attr = iupAttribGet(formattag, "LINESPACING");
  if (attr && iupStrToInt(attr, &val))
  {
    remaining = format_size - pos;
    if (remaining > 1)
      pos += snprintf(format + pos, remaining, "line_gap=%d ", val);
  }

  attr = iupAttribGet(formattag, "NUMBERING");
  if (attr && !iupStrEqualNoCase(attr, "NONE"))
  {
    if (!iupAttribGet(formattag, "INDENT"))
    {
      int numberingtab = 24;
      char* tab_str = iupAttribGet(formattag, "NUMBERINGTAB");
      if (tab_str)
        iupStrToInt(tab_str, &numberingtab);

      remaining = format_size - pos;
      if (remaining > 1)
        snprintf(format + pos, remaining, "left_margin=%d ", numberingtab);
    }
  }

#undef EFL_FMT_APPEND
}

IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk)
{
  Eo* entry = iupeflGetWidget(ih);
  int start_pos, end_pos;
  char format[512] = "";
  char* selection;
  Efl_Text_Cursor_Object* start_cursor;
  Efl_Text_Cursor_Object* end_cursor;

  (void)bulk;

  if (!ih->data->is_multiline)
    return;

  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return;

  selection = iupAttribGet(formattag, "SELECTION");
  if (selection)
  {
    if (!eflTextParseSelection(ih, selection, &start_pos, &end_pos))
      return;
  }
  else
  {
    char* selectionpos = iupAttribGet(formattag, "SELECTIONPOS");
    if (selectionpos)
    {
      if (iupStrToIntInt(selectionpos, &start_pos, &end_pos, ':') != 2)
        return;
    }
    else
    {
      Efl_Text_Cursor_Object* cur = efl_text_interactive_main_cursor_get(entry);
      if (!cur)
        return;
      start_pos = efl_text_cursor_object_position_get(cur);
      end_pos = start_pos;
    }
  }

  {
    char* numbering = iupAttribGet(formattag, "NUMBERING");
    if (numbering && !iupStrEqualNoCase(numbering, "NONE"))
    {
      char* numbering_style = iupAttribGet(formattag, "NUMBERINGSTYLE");
      eflTextApplyNumbering(entry, &start_pos, &end_pos, numbering, numbering_style);
    }
  }

  start_cursor = efl_ui_textbox_cursor_create(entry);
  end_cursor = efl_ui_textbox_cursor_create(entry);

  if (!start_cursor || !end_cursor)
  {
    if (start_cursor) efl_del(start_cursor);
    if (end_cursor) efl_del(end_cursor);
    return;
  }

  efl_text_cursor_object_position_set(start_cursor, start_pos);
  efl_text_cursor_object_position_set(end_cursor, end_pos);

  {
    char* image_name = iupAttribGet(formattag, "IMAGE");
    if (image_name)
    {
      int img_w, img_h;
      int new_w = 0, new_h = 0;
      char* attr;
      char item_markup[128];
      void* native_img;
      Evas_Object* textblock;

      iupImageGetInfo(image_name, &img_w, &img_h, NULL);

      attr = iupAttribGet(formattag, "WIDTH");
      if (attr) iupStrToInt(attr, &new_w);
      attr = iupAttribGet(formattag, "HEIGHT");
      if (attr) iupStrToInt(attr, &new_h);

      if (new_w <= 0) new_w = img_w;
      if (new_h <= 0) new_h = img_h;

      native_img = iupImageGetImage(image_name, ih, 0, NULL);
      if (!native_img)
      {
        efl_del(start_cursor);
        efl_del(end_cursor);
        return;
      }

      if (start_pos != end_pos)
        efl_text_cursor_object_range_delete(start_cursor, end_cursor);

      snprintf(item_markup, sizeof(item_markup), "<item absize=%dx%d></item>", new_w, new_h);
      efl_text_cursor_object_markup_insert(start_cursor, item_markup);

      textblock = eflTextGetTextblock(ih);
      if (textblock)
      {
        Evas* evas = evas_object_evas_get(entry);
        Evas_Object* overlay_img = evas_object_image_filled_add(evas);
        Evas_Object* clip;
        IeflImageOverlay* overlay;
        IeflImageOverlay* existing;
        int pos_adjustment = 1 - (end_pos - start_pos);
        Eina_Size2D src_size;
        int src_w, src_h;
        int stride = 0;
        Eina_Rw_Slice mapped;

        src_size = efl_gfx_buffer_size_get((Eo*)native_img);
        src_w = src_size.w;
        src_h = src_size.h;
        evas_object_image_alpha_set(overlay_img, efl_gfx_buffer_alpha_get((Eo*)native_img));
        evas_object_image_size_set(overlay_img, src_w, src_h);

        mapped = efl_gfx_buffer_map((Eo*)native_img, EFL_GFX_BUFFER_ACCESS_MODE_READ, NULL, EFL_GFX_COLORSPACE_ARGB8888, 0, &stride);
        if (mapped.mem)
        {
          unsigned int* dst_pixels = evas_object_image_data_get(overlay_img, EINA_TRUE);
          if (dst_pixels)
          {
            int y;
            for (y = 0; y < src_h; y++)
              memcpy(dst_pixels + y * src_w, (unsigned char*)mapped.mem + y * stride, src_w * sizeof(unsigned int));
            evas_object_image_data_set(overlay_img, dst_pixels);
            evas_object_image_data_update_add(overlay_img, 0, 0, src_w, src_h);
          }
          efl_gfx_buffer_unmap((Eo*)native_img, mapped);
        }

        evas_object_pass_events_set(overlay_img, EINA_TRUE);

        evas_object_layer_set(overlay_img, evas_object_layer_get(textblock) + 1);

        clip = evas_object_clip_get(textblock);
        if (clip)
          evas_object_clip_set(overlay_img, clip);

        for (existing = (IeflImageOverlay*)iupAttribGet(ih, "_IUP_EFL_IMAGE_OVERLAYS"); existing; existing = existing->next)
        {
          if (existing->item_pos > start_pos)
            existing->item_pos += pos_adjustment;
        }

        overlay = (IeflImageOverlay*)calloc(1, sizeof(IeflImageOverlay));
        overlay->image_obj = overlay_img;
        overlay->item_pos = start_pos;
        overlay->next = (IeflImageOverlay*)iupAttribGet(ih, "_IUP_EFL_IMAGE_OVERLAYS");

        if (!overlay->next)
        {
          evas_object_event_callback_add(textblock, EVAS_CALLBACK_RESIZE, eflTextImageOverlayResizeCB, ih);
          evas_object_event_callback_add(textblock, EVAS_CALLBACK_MOVE, eflTextImageOverlayMoveCB, ih);
        }

        iupAttribSet(ih, "_IUP_EFL_IMAGE_OVERLAYS", (char*)overlay);

        eflTextUpdateImageOverlays(ih);
      }

      efl_del(start_cursor);
      efl_del(end_cursor);
      return;
    }
  }

  eflTextBuildCharacterFormat(ih, formattag, format, sizeof(format));
  eflTextBuildParagraphFormat(formattag, format, sizeof(format));

  if (format[0])
    efl_text_formatter_attribute_insert(start_cursor, end_cursor, format);

  {
    char* link_url = iupAttribGet(formattag, "LINK");
    if (link_url)
    {
      int idx = iupAttribGetInt(ih, "_IUP_LINK_COUNT");
      char attr[80];

      snprintf(attr, sizeof(attr), "_IUP_LINK_URL_%d", idx);
      iupAttribSetStr(ih, attr, link_url);

      snprintf(attr, sizeof(attr), "_IUP_LINK_RANGE_%d", idx);
      iupAttribSetStrf(ih, attr, "%d:%d", start_pos, end_pos);

      iupAttribSetInt(ih, "_IUP_LINK_COUNT", idx + 1);
    }
  }

  efl_del(start_cursor);
  efl_del(end_cursor);
}

static int eflTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
  Eo* entry;
  Efl_Text_Cursor_Object* start_cursor, *end_cursor;

  if (!ih->data->is_multiline)
    return 0;

  entry = iupeflGetWidget(ih);
  if (!entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  start_cursor = efl_ui_textbox_cursor_create(entry);
  end_cursor = efl_ui_textbox_cursor_create(entry);
  if (!start_cursor || !end_cursor)
  {
    if (start_cursor) efl_del(start_cursor);
    if (end_cursor) efl_del(end_cursor);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    const char* text = iupeflGetText(entry);
    int len = text ? (int)strlen(text) : 0;
    efl_text_cursor_object_position_set(start_cursor, 0);
    efl_text_cursor_object_position_set(end_cursor, len);
    efl_text_formatter_attribute_clear(start_cursor, end_cursor);
  }
  else
  {
    if (efl_text_interactive_have_selection_get(entry))
    {
      Efl_Text_Cursor_Object* sel_start, *sel_end;
      int start_pos, end_pos;
      efl_text_interactive_selection_cursors_get(entry, &sel_start, &sel_end);
      if (sel_start && sel_end)
      {
        start_pos = efl_text_cursor_object_position_get(sel_start);
        end_pos = efl_text_cursor_object_position_get(sel_end);
        efl_text_cursor_object_position_set(start_cursor, start_pos);
        efl_text_cursor_object_position_set(end_cursor, end_pos);
        efl_text_formatter_attribute_clear(start_cursor, end_cursor);
      }
    }
  }

  efl_del(start_cursor);
  efl_del(end_cursor);
  return 0;
}

IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  eflTextMeasureBorders();

  if (w) *w += 4;
  if (h) *h += efl_text_border_y > 4 ? efl_text_border_y / 2 : 4;
}

static const char* eflTextMarkupFindKey(const char* format, const char* key)
{
  int len = (int)strlen(key);
  const char* p = format;

  while (*p)
  {
    if ((p == format || p[-1] == ' ') && strncmp(p, key, len) == 0 && p[len] == '=')
      return p + len + 1;
    p++;
  }
  return NULL;
}

static int eflTextMarkupGetKey(const char* format, const char* key, char* value, int size)
{
  const char* found = eflTextMarkupFindKey(format, key);
  int i = 0;

  if (!found)
    return 0;

  while (found[i] && found[i] != ' ' && i < size - 1)
  {
    value[i] = found[i];
    i++;
  }
  value[i] = 0;
  return 1;
}

static void eflTextMarkupApplyFormat(const char* format, Ihandle* formattag)
{
  char value[128];

  if (eflTextMarkupGetKey(format, "font_weight", value, sizeof(value)))
    IupSetAttribute(formattag, "WEIGHT",
      (iupStrEqualNoCase(value, "bold") || iupStrEqualNoCase(value, "semibold") ||
       iupStrEqualNoCase(value, "extrabold") || iupStrEqualNoCase(value, "ultrabold") ||
       iupStrEqualNoCase(value, "black")) ? "BOLD" : "NORMAL");

  if (eflTextMarkupGetKey(format, "font_style", value, sizeof(value)))
    IupSetAttribute(formattag, "ITALIC",
      (iupStrEqualNoCase(value, "italic") || iupStrEqualNoCase(value, "oblique")) ? "YES" : "NO");

  if (eflTextMarkupGetKey(format, "strikethrough_type", value, sizeof(value)))
    IupSetAttribute(formattag, "STRIKEOUT", iupStrEqualNoCase(value, "none") ? "NO" : "YES");

  if (eflTextMarkupGetKey(format, "font", value, sizeof(value)))
    IupSetStrAttribute(formattag, "FONTFACE", value);

  if (eflTextMarkupGetKey(format, "font_size", value, sizeof(value)))
  {
    int native_size = 0;
    if (iupStrToInt(value, &native_size))
      IupSetInt(formattag, "FONTSIZE", iupeflFontSizeFromNative(native_size));
  }

  if (eflTextMarkupGetKey(format, "left_margin", value, sizeof(value)))
    IupSetStrAttribute(formattag, "INDENT", value);
}

static void eflTextMarkupEmitRun(Ihandle* bulk_tag, char** stack, int count, int start, int end)
{
  Ihandle* formattag;
  int i;

  if (count == 0 || end <= start)
    return;

  formattag = IupUser();
  IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", start, end);
  IupAppend(bulk_tag, formattag);

  for (i = 0; i < count; i++)
    eflTextMarkupApplyFormat(stack[i], formattag);
}

static int eflTextMarkupIsStandalone(const char* tag, int len)
{
  static const char* names[] = { "br", "ps", "tab", "item", NULL };
  int i;

  for (i = 0; names[i]; i++)
  {
    int name_len = (int)strlen(names[i]);
    if (len >= name_len && strncmp(tag, names[i], name_len) == 0 &&
        (len == name_len || tag[name_len] == ' ' || tag[name_len] == '/'))
      return 1;
  }
  return 0;
}

IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
  Eo* entry = iupeflGetWidget(ih);
  const char* markup;
  const char* p;
  char* stack[32];
  int stack_count = 0;
  int pos = 0, run_start = 0, i, link_count;

  if (!ih->data->is_multiline || !entry || iupAttribGet(ih, "_IUP_EFL_IS_SPINNER"))
    return 0;

  markup = efl_text_markup_get(entry);
  if (!markup)
    return 1;

  p = markup;
  while (*p)
  {
    if (*p == '<')
    {
      const char* close = strchr(p, '>');
      int len;

      if (!close)
        break;

      len = (int)(close - p - 1);

      eflTextMarkupEmitRun(bulk_tag, stack, stack_count, run_start, pos);

      if (len > 0 && p[1] == '/')
      {
        if (stack_count > 0)
        {
          stack_count--;
          free(stack[stack_count]);
        }
      }
      else if (len > 0 && eflTextMarkupIsStandalone(p + 1, len))
        pos++;
      else if (len > 0 && stack_count < 32)
      {
        char* format = (char*)malloc(len + 1);
        memcpy(format, p + 1, len);
        format[len] = 0;
        stack[stack_count] = format;
        stack_count++;
      }

      run_start = pos;
      p = close + 1;
      continue;
    }

    if (*p == '&')
    {
      const char* semi = strchr(p, ';');
      if (semi && semi - p < 12)
      {
        pos++;
        p = semi + 1;
        continue;
      }
    }

    if (((unsigned char)*p & 0xC0) != 0x80)
      pos++;
    p++;
  }

  eflTextMarkupEmitRun(bulk_tag, stack, stack_count, run_start, pos);

  while (stack_count > 0)
  {
    stack_count--;
    free(stack[stack_count]);
  }

  link_count = iupAttribGetInt(ih, "_IUP_LINK_COUNT");
  for (i = 0; i < link_count; i++)
  {
    char name[80];
    char* url, *range;
    int start, end;

    snprintf(name, sizeof(name), "_IUP_LINK_URL_%d", i);
    url = iupAttribGet(ih, name);
    snprintf(name, sizeof(name), "_IUP_LINK_RANGE_%d", i);
    range = iupAttribGet(ih, name);

    if (url && range && iupStrToIntInt(range, &start, &end, ':') == 2)
    {
      Ihandle* formattag = IupUser();
      IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", start, end);
      IupSetStrAttribute(formattag, "LINK", url);
      IupAppend(bulk_tag, formattag);
    }
  }

  return 1;
}

static int eflTextSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
  int saved = ih->data->disable_callbacks, ret;
  ih->data->disable_callbacks = 1;
  ret = set(ih, value);
  ih->data->disable_callbacks = saved;
  return ret;
}

static int eflTextSetCaretAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetCaretAttrib);
}

static int eflTextSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetCaretPosAttrib);
}

static int eflTextSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetScrollToAttrib);
}

static int eflTextSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetScrollToPosAttrib);
}

static int eflTextSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetSelectionAttrib);
}

static int eflTextSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetSelectionPosAttrib);
}

static int eflTextSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
  return eflTextSetSilent(ih, value, eflTextSetClipboardAttrib);
}

IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  ic->Map = eflTextMapMethod;
  ic->UnMap = eflTextUnMapMethod;

  iupClassRegisterAttribute(ic, "VALUE", eflTextGetValueAttrib, eflTextSetValueAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", eflTextGetReadOnlyAttrib, eflTextSetReadOnlyAttrib, NULL, NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "PASSWORD", NULL, eflTextSetPasswordAttrib, NULL, NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "CARETPOS", eflTextGetCaretPosAttrib, eflTextSetCaretPosAttribSilent, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", eflTextGetSelectionAttrib, eflTextSetSelectionAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", eflTextGetSelectedTextAttrib, eflTextSetSelectedTextAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", NULL, eflTextSetAppendAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", NULL, eflTextSetInsertAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", NULL, eflTextSetScrollToAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", NULL, eflTextSetScrollToPosAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ACTIVE", iupeflBaseGetActiveAttrib, eflTextSetActiveAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, eflTextSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, eflTextSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FONT", NULL, eflTextSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NO_SAVE | IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "ALIGNMENT", eflTextGetAlignmentAttrib, eflTextSetAlignmentAttrib, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", eflTextGetCaretAttrib, eflTextSetCaretAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CLIPBOARD", NULL, eflTextSetClipboardAttribSilent, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", eflTextGetCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", eflTextGetLineCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", eflTextGetLineValueAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", eflTextGetSelectionPosAttrib, eflTextSetSelectionPosAttribSilent, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NC", iupTextGetNCAttrib, eflTextSetNCAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CUEBANNER", eflTextGetCueBannerAttrib, eflTextSetCueBannerAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSIZE", eflTextGetTabSizeAttrib, eflTextSetTabSizeAttrib, "8", NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "PADDING", eflTextGetPaddingAttrib, eflTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OVERWRITE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SPINVALUE", eflTextGetSpinValueAttrib, eflTextSetSpinValueAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMIN", NULL, eflTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", NULL, eflTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", NULL, eflTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMATTAG", NULL, iupTextSetAddFormatTagAttrib, NULL, NULL, IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", NULL, iupTextSetAddFormatTagHandleAttrib, NULL, NULL, IUPAF_IHANDLE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", NULL, eflTextSetRemoveFormattingAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILTER", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", eflTextGetScrollVisibleAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
}
