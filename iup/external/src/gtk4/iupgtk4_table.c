/** \file
 * \brief IupTable control - GTK4 driver (GtkColumnView)
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_key.h"
#include "iup_image.h"
#include "iup_focus.h"

#include "iupgtk4_drv.h"
#include "iup_table.h"


/* ========================================================================= */
/* Row Data Object for GListModel                                           */
/* ========================================================================= */

typedef struct _IupTableRow IupTableRow;
typedef struct _IupTableRowClass IupTableRowClass;

struct _IupTableRow
{
  GObject parent;
  gchar** values;  /* Array of string values (one per column) */
  GdkPaintable** images;  /* Array of image paintable (one per column), NULL if no images */
  gint num_cols;
  gint row_index;  /* 1-based row index for IUP callbacks */
  guint update_count;  /* Incremented whenever any value changes */
  gint update_col;  /* Column of the pending notify, -1 for the whole row */
  GHashTable* cache;
};

struct _IupTableRowClass
{
  GObjectClass parent_class;
};

enum {
  PROP_0,
  PROP_UPDATE,
  N_PROPS
};

static GParamSpec* row_props[N_PROPS] = { NULL, };

GType iup_table_row_get_type(void);
#define IUP_TYPE_TABLE_ROW (iup_table_row_get_type())
#define IUP_TABLE_ROW(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), IUP_TYPE_TABLE_ROW, IupTableRow))

G_DEFINE_TYPE(IupTableRow, iup_table_row, G_TYPE_OBJECT)

static void iup_table_row_finalize(GObject* object)
{
  IupTableRow* row = IUP_TABLE_ROW(object);

  if (row->cache)
    g_hash_table_remove(row->cache, GINT_TO_POINTER(row->row_index));

  if (row->values)
  {
    for (gint i = 0; i < row->num_cols; i++)
      g_free(row->values[i]);
    g_free(row->values);
  }

  if (row->images)
  {
    for (gint i = 0; i < row->num_cols; i++)
    {
      if (row->images[i])
        g_object_unref(row->images[i]);
    }
    g_free(row->images);
  }

  G_OBJECT_CLASS(iup_table_row_parent_class)->finalize(object);
}

static void iup_table_row_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec)
{
  IupTableRow* row = IUP_TABLE_ROW(object);
  switch (prop_id)
  {
    case PROP_UPDATE:
      g_value_set_uint(value, row->update_count);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
  }
}

static void iup_table_row_init(IupTableRow* row)
{
  row->values = NULL;
  row->images = NULL;
  row->num_cols = 0;
  row->row_index = 0;
  row->update_count = 0;
  row->update_col = -1;
  row->cache = NULL;
}

static void iup_table_row_class_init(IupTableRowClass* klass)
{
  GObjectClass* object_class = G_OBJECT_CLASS(klass);
  object_class->finalize = iup_table_row_finalize;
  object_class->get_property = iup_table_row_get_property;

  row_props[PROP_UPDATE] = g_param_spec_uint("update", "Update", "Update counter",
                                               0, G_MAXUINT, 0,
                                               G_PARAM_READABLE);
  g_object_class_install_properties(object_class, N_PROPS, row_props);
}

static IupTableRow* iup_table_row_new(gint num_cols, gint row_index)
{
  IupTableRow* row = g_object_new(IUP_TYPE_TABLE_ROW, NULL);
  row->num_cols = num_cols;
  row->row_index = row_index;
  row->values = g_new0(gchar*, num_cols);

  for (gint i = 0; i < num_cols; i++)
  {
    row->values[i] = g_strdup("");
  }

  return row;
}

static void iup_table_row_set_value(IupTableRow* row, gint col_index, const char* value)
{
  if (!row || col_index < 0 || col_index >= row->num_cols)
    return;

  g_free(row->values[col_index]);
  row->values[col_index] = g_strdup(value ? value : "");

  row->update_count++;
  row->update_col = col_index;
  g_object_notify_by_pspec(G_OBJECT(row), row_props[PROP_UPDATE]);
  row->update_col = -1;
}

static void iup_table_row_set_image(IupTableRow* row, gint col_index, GdkPaintable* paintable)
{
  if (!row || col_index < 0 || col_index >= row->num_cols)
    return;

  if (!row->images)
    row->images = g_new0(GdkPaintable*, row->num_cols);

  if (row->images[col_index])
    g_object_unref(row->images[col_index]);

  row->images[col_index] = paintable;
  if (paintable)
    g_object_ref(paintable);

  row->update_count++;
  row->update_col = col_index;
  g_object_notify_by_pspec(G_OBJECT(row), row_props[PROP_UPDATE]);
  row->update_col = -1;
}

/* ========================================================================= */
/* Virtual Model for VIRTUALMODE (GListModel implementation)                */
/* ========================================================================= */

typedef struct _IupTableVirtualModel IupTableVirtualModel;
typedef struct _IupTableVirtualModelClass IupTableVirtualModelClass;

struct _IupTableVirtualModel
{
  GObject parent;
  Ihandle* ih;
  GHashTable* rows;
};

struct _IupTableVirtualModelClass
{
  GObjectClass parent_class;
};

GType iup_table_virtual_model_get_type(void);
#define IUP_TYPE_TABLE_VIRTUAL_MODEL (iup_table_virtual_model_get_type())
#define IUP_TABLE_VIRTUAL_MODEL(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), IUP_TYPE_TABLE_VIRTUAL_MODEL, IupTableVirtualModel))

static void iup_table_virtual_model_list_model_init(GListModelInterface* iface);

G_DEFINE_TYPE_WITH_CODE(IupTableVirtualModel, iup_table_virtual_model, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(G_TYPE_LIST_MODEL, iup_table_virtual_model_list_model_init))

static void iup_table_virtual_model_init(IupTableVirtualModel* model)
{
  model->ih = NULL;
  model->rows = g_hash_table_new(NULL, NULL);
}

static void iup_table_virtual_model_finalize(GObject* object)
{
  IupTableVirtualModel* model = IUP_TABLE_VIRTUAL_MODEL(object);
  GHashTableIter iter;
  gpointer value;

  g_hash_table_iter_init(&iter, model->rows);
  while (g_hash_table_iter_next(&iter, NULL, &value))
    IUP_TABLE_ROW(value)->cache = NULL;
  g_hash_table_destroy(model->rows);

  G_OBJECT_CLASS(iup_table_virtual_model_parent_class)->finalize(object);
}

static void iup_table_virtual_model_class_init(IupTableVirtualModelClass* klass)
{
  G_OBJECT_CLASS(klass)->finalize = iup_table_virtual_model_finalize;
}

static GType iup_table_virtual_model_get_item_type(GListModel* list)
{
  return IUP_TYPE_TABLE_ROW;
}

static guint iup_table_virtual_model_get_n_items(GListModel* list)
{
  IupTableVirtualModel* model = IUP_TABLE_VIRTUAL_MODEL(list);
  return model->ih ? model->ih->data->num_lin : 0;
}

static void iup_table_virtual_model_load_row(IupTableVirtualModel* model, IupTableRow* row)
{
  Ihandle* ih = model->ih;
  gint col;

  for (col = 0; col < row->num_cols; col++)
  {
    g_free(row->values[col]);
    if (row->images && row->images[col])
      g_object_unref(row->images[col]);
  }
  g_free(row->values);
  g_free(row->images);
  row->images = NULL;
  row->num_cols = ih->data->num_col;
  row->values = g_new0(gchar*, row->num_cols > 0 ? row->num_cols : 1);

  for (col = 0; col < row->num_cols; col++)
  {
    char* value = iupTableGetCellValueCb(ih, row->row_index, col + 1);
    row->values[col] = g_strdup(value ? value : "");
  }

  if (ih->data->show_image)
  {
    for (col = 0; col < row->num_cols; col++)
    {
      char* image_name = iupTableGetCellImageCb(ih, row->row_index, col + 1);
      if (image_name)
      {
        GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(image_name, ih, 0, NULL);
        if (paintable)
        {
          if (!row->images)
            row->images = g_new0(GdkPaintable*, row->num_cols);
          row->images[col] = g_object_ref(paintable);
        }
      }
    }
  }
}

static gpointer iup_table_virtual_model_get_item(GListModel* list, guint position)
{
  IupTableVirtualModel* model = IUP_TABLE_VIRTUAL_MODEL(list);
  IupTableRow* row;

  if (!model->ih || position >= (guint)model->ih->data->num_lin)
    return NULL;

  row = g_hash_table_lookup(model->rows, GINT_TO_POINTER(position + 1));
  if (row)
    return g_object_ref(row);

  row = iup_table_row_new(0, position + 1);
  iup_table_virtual_model_load_row(model, row);
  row->cache = model->rows;
  g_hash_table_insert(model->rows, GINT_TO_POINTER(row->row_index), row);
  return row;
}

/* GtkListItemManager keeps the items after a change and only moves them, so the held rows are renumbered here */
static void iup_table_virtual_model_shift(IupTableVirtualModel* model, int pos, int delta)
{
  GPtrArray* rows = g_ptr_array_new();
  GHashTableIter iter;
  gpointer value;
  guint i;

  g_hash_table_iter_init(&iter, model->rows);
  while (g_hash_table_iter_next(&iter, NULL, &value))
    g_ptr_array_add(rows, value);
  g_hash_table_remove_all(model->rows);

  for (i = 0; i < rows->len; i++)
  {
    IupTableRow* row = g_ptr_array_index(rows, i);
    if (row->row_index >= pos)
    {
      if (delta < 0 && row->row_index == pos)
      {
        row->cache = NULL;
        continue;
      }
      row->row_index += delta;
    }
    g_hash_table_insert(model->rows, GINT_TO_POINTER(row->row_index), row);
  }

  g_ptr_array_unref(rows);
}

static void iup_table_virtual_model_truncate(IupTableVirtualModel* model, int num_lin)
{
  GHashTableIter iter;
  gpointer value;

  g_hash_table_iter_init(&iter, model->rows);
  while (g_hash_table_iter_next(&iter, NULL, &value))
  {
    IupTableRow* row = IUP_TABLE_ROW(value);
    if (row->row_index > num_lin)
    {
      row->cache = NULL;
      g_hash_table_iter_remove(&iter);
    }
  }
}

static void iup_table_virtual_model_refresh(IupTableVirtualModel* model)
{
  GPtrArray* rows = g_ptr_array_new_with_free_func(g_object_unref);
  GHashTableIter iter;
  gpointer value;
  guint i;

  g_hash_table_iter_init(&iter, model->rows);
  while (g_hash_table_iter_next(&iter, NULL, &value))
    g_ptr_array_add(rows, g_object_ref(value));

  for (i = 0; i < rows->len; i++)
  {
    IupTableRow* row = g_ptr_array_index(rows, i);
    iup_table_virtual_model_load_row(model, row);
    row->update_count++;
    g_object_notify_by_pspec(G_OBJECT(row), row_props[PROP_UPDATE]);
  }

  g_ptr_array_unref(rows);
}

static void iup_table_virtual_model_list_model_init(GListModelInterface* iface)
{
  iface->get_item_type = iup_table_virtual_model_get_item_type;
  iface->get_n_items = iup_table_virtual_model_get_n_items;
  iface->get_item = iup_table_virtual_model_get_item;
}

static IupTableVirtualModel* iup_table_virtual_model_new(Ihandle* ih)
{
  IupTableVirtualModel* model = g_object_new(IUP_TYPE_TABLE_VIRTUAL_MODEL, NULL);
  model->ih = ih;
  return model;
}

/* ========================================================================= */
/* GTK-specific data structure                                              */
/* ========================================================================= */

typedef struct _Igtk4TableData
{
  GtkWidget* scrolled_win;
  GtkWidget* column_view;
  GListModel* model;  /* IupTableVirtualModel or GListStore */
  GtkSelectionModel* selection_model;
  GtkEventController* click_controller;
  GtkEventController* key_controller;
  GtkEventController* focus_controller;
  int is_virtual;
  int sort_display_only;
  int num_columns;
  int current_row;  /* Current focused row (1-based row_index, 0=none) */
  int current_col;  /* Current focused column (1-based, 0=none) */
  int has_focus;
  double saved_scroll;
  guint laid_items;
  gulong layout_handler;
  GtkWidget* drop_highlight_row;
} Igtk4TableData;

#define IGTK4_TABLE_DATA(ih) ((Igtk4TableData*)((ih)->data->native_data))

/* the sort model reorders the view, so a store row_index is not the position the selection uses */
static guint gtk4TableViewPos(Igtk4TableData* gtk_data, int lin)
{
  GListModel* view = G_LIST_MODEL(gtk_data->selection_model);
  guint n, i;

  if (!view)
    return GTK_INVALID_LIST_POSITION;

  n = g_list_model_get_n_items(view);
  if (gtk_data->is_virtual)
    return (lin >= 1 && (guint)lin <= n) ? (guint)(lin - 1) : GTK_INVALID_LIST_POSITION;

  for (i = 0; i < n; i++)
  {
    IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(view, i));
    gboolean found = (row && row->row_index == lin);
    if (row)
      g_object_unref(row);
    if (found)
      return i;
  }

  return GTK_INVALID_LIST_POSITION;
}

/* GtkListBase keeps its own cursor; when it is left on a removed or moved row its focus fallback selects row 0 */
static void gtk4TableSyncCursor(Igtk4TableData* gtk_data)
{
  GtkScrollInfo* scroll;
  guint pos;

  if (gtk_data->current_row < 1)
    return;

  pos = gtk4TableViewPos(gtk_data, gtk_data->current_row);
  if (pos == GTK_INVALID_LIST_POSITION)
    return;

  scroll = gtk_scroll_info_new();
  gtk_scroll_info_set_enable_horizontal(scroll, FALSE);
  gtk_scroll_info_set_enable_vertical(scroll, FALSE);
  gtk_column_view_scroll_to(GTK_COLUMN_VIEW(gtk_data->column_view), pos, NULL, GTK_LIST_SCROLL_FOCUS, scroll);
}

static int gtk4TableLinFromViewPos(Igtk4TableData* gtk_data, guint pos)
{
  GListModel* view = G_LIST_MODEL(gtk_data->selection_model);
  IupTableRow* row;
  int lin;

  if (!view || pos == GTK_INVALID_LIST_POSITION)
    return 0;

  row = IUP_TABLE_ROW(g_list_model_get_item(view, pos));
  if (!row)
    return 0;

  lin = row->row_index;
  g_object_unref(row);
  return lin;
}

/* ========================================================================= */
/* Cell Factory Data                                                         */
/* ========================================================================= */

typedef struct _IupCellFactoryData
{
  Ihandle* ih;
  gint col_index;  /* 0-based column index */
} IupCellFactoryData;

/* ========================================================================= */
/* Cell Factory Callbacks                                                    */
/* ========================================================================= */

static GtkWidget* currently_editing_label = NULL;

static gboolean on_text_key_pressed(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, gpointer user_data)
{
  GtkWidget* label = GTK_WIDGET(user_data);

  if (keyval == GDK_KEY_Escape)
    g_object_set_data(G_OBJECT(label), "edit_canceled", GINT_TO_POINTER(1));

  (void)controller;
  (void)keycode;
  (void)state;
  return FALSE;
}


static void gtk4TableEditorChanged(GtkEditable* editable, Ihandle* ih)
{
  IFniis cb = (IFniis)IupGetCallback(ih, "EDITCHANGED_CB");
  const char* text = gtk_editable_get_text(editable);
  const char* last = (const char*)g_object_get_data(G_OBJECT(editable), "_iup_edit_text");

  if (!g_object_get_data(G_OBJECT(editable), "_iup_edit_active"))
    return;

  if (cb && cb(ih, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(editable), "_iup_edit_lin")),
               GPOINTER_TO_INT(g_object_get_data(G_OBJECT(editable), "_iup_edit_col")), (char*)text) == IUP_IGNORE)
  {
    int pos = gtk_editable_get_position(editable);
    int added = (int)g_utf8_strlen(text, -1) - (last ? (int)g_utf8_strlen(last, -1) : 0);
    if (added > 0)
      pos -= added;
    g_signal_handlers_block_by_func(editable, G_CALLBACK(gtk4TableEditorChanged), ih);
    gtk_editable_set_text(editable, last ? last : "");
    g_signal_handlers_unblock_by_func(editable, G_CALLBACK(gtk4TableEditorChanged), ih);
    gtk_editable_set_position(editable, pos > 0 ? pos : 0);
    return;
  }

  g_object_set_data_full(G_OBJECT(editable), "_iup_edit_text", g_strdup(text), g_free);
}

static void on_edit_done(GtkEditable* editable, gpointer user_data);

static void on_editing_notify(GObject* object, GParamSpec* pspec, gpointer user_data)
{
  IupCellFactoryData* data = (IupCellFactoryData*)user_data;
  Ihandle* ih = data->ih;
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  gint col = data->col_index;

  GtkEditableLabel* label = GTK_EDITABLE_LABEL(object);
  gboolean editing = gtk_editable_label_get_editing(label);

  if (editing)
  {
    GtkListItem* list_item = g_object_get_data(object, "list_item");
    if (!list_item)
      return;

    IupTableRow* row = IUP_TABLE_ROW(gtk_list_item_get_item(list_item));
    if (!row)
      return;

    gint lin = row->row_index;

    if (GTK_IS_SINGLE_SELECTION(gtk_data->selection_model))
    {
      guint pos = gtk4TableViewPos(gtk_data, lin);
      if (pos != GTK_INVALID_LIST_POSITION &&
          pos != gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model)))
      {
        gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model), pos);
        gtk_data->current_row = lin;
      }
    }

    currently_editing_label = GTK_WIDGET(object);

    char* original_value = iupdrvTableGetCellValue(ih, lin, col + 1);
    g_object_set_data_full(object, "original_value", original_value ? g_strdup(original_value) : NULL, g_free);

    g_object_set_data(object, "edit_canceled", GINT_TO_POINTER(0));

    GtkEditable* editable = GTK_EDITABLE(object);
    GtkWidget* delegate = GTK_WIDGET(gtk_editable_get_delegate(editable));
    if (delegate && GTK_IS_TEXT(delegate))
    {
      GtkEventController* key_controller = gtk_event_controller_key_new();
      g_signal_connect(key_controller, "key-pressed", G_CALLBACK(on_text_key_pressed), object);
      gtk_widget_add_controller(delegate, key_controller);
      g_object_set_data(object, "key_controller", key_controller);
    }

    IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
    if (editbegin_cb)
    {
      int ret = editbegin_cb(ih, lin, col + 1);
      if (ret == IUP_IGNORE)
      {
        g_object_set_data(object, "edit_ignored", GINT_TO_POINTER(1));
        gtk_editable_label_stop_editing(label, FALSE);
        return;
      }
    }

    if (delegate && GTK_IS_TEXT(delegate))
    {
      GObject* text = G_OBJECT(delegate);
      g_object_set_data(text, "_iup_edit_lin", GINT_TO_POINTER(lin));
      g_object_set_data(text, "_iup_edit_col", GINT_TO_POINTER(col + 1));
      g_object_set_data_full(text, "_iup_edit_text", g_strdup(gtk_editable_get_text(GTK_EDITABLE(delegate))), g_free);
      g_object_set_data(text, "_iup_edit_active", GINT_TO_POINTER(1));
      if (!g_object_get_data(text, "_iup_edit_connected"))
      {
        g_signal_connect(text, "changed", G_CALLBACK(gtk4TableEditorChanged), ih);
        g_object_set_data(text, "_iup_edit_connected", GINT_TO_POINTER(1));
      }
    }
  }
  else
  {
    GtkWidget* delegate = GTK_WIDGET(gtk_editable_get_delegate(GTK_EDITABLE(object)));
    if (delegate)
      g_object_set_data(G_OBJECT(delegate), "_iup_edit_active", NULL);

    GtkEventController* key_controller = g_object_get_data(object, "key_controller");
    if (key_controller)
    {
      if (delegate)
        gtk_widget_remove_controller(delegate, key_controller);
      g_object_set_data(object, "key_controller", NULL);
    }

    if (currently_editing_label == GTK_WIDGET(object))
      currently_editing_label = NULL;

    if (g_object_get_data(object, "edit_ignored"))
    {
      g_object_set_data(object, "edit_ignored", NULL);
      g_object_set_data(object, "edit_canceled", NULL);
      g_object_set_data(object, "original_value", NULL);
      return;
    }

    GtkListItem* list_item = g_object_get_data(object, "list_item");
    if (!list_item)
      return;

    IupTableRow* row = IUP_TABLE_ROW(gtk_list_item_get_item(list_item));
    if (!row)
      return;

    gint lin = row->row_index;
    const char* current_text = gtk_editable_get_text(GTK_EDITABLE(label));

    const char* old_text = g_object_get_data(object, "original_value");

    int edit_canceled = GPOINTER_TO_INT(g_object_get_data(object, "edit_canceled"));
    int apply = edit_canceled ? 0 : 1;

    IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
    if (editend_cb && editend_cb(ih, lin, col + 1, (char*)current_text, apply) == IUP_IGNORE && apply)
    {
      g_signal_handlers_block_by_func(object, G_CALLBACK(on_edit_done), data);
      gtk_editable_set_text(GTK_EDITABLE(label), old_text ? old_text : "");
      g_signal_handlers_unblock_by_func(object, G_CALLBACK(on_edit_done), data);
      iup_table_row_set_value(row, col, old_text ? old_text : "");
      apply = 0;
    }

    if (apply)
    {
      int text_changed = 0;
      if (!old_text && current_text && *current_text)
        text_changed = 1;
      else if (old_text && !current_text)
        text_changed = 1;
      else if (old_text && current_text && strcmp(old_text, current_text) != 0)
        text_changed = 1;

      if (text_changed)
      {
        IFnii valuechanged_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
        if (valuechanged_cb)
          valuechanged_cb(ih, lin, col + 1);
      }
    }

    g_object_set_data(object, "edit_canceled", NULL);
    g_object_set_data(object, "original_value", NULL);
  }

  (void)pspec;
}

static void on_edit_done(GtkEditable* editable, gpointer user_data)
{
  IupCellFactoryData* data = (IupCellFactoryData*)user_data;
  gint col = data->col_index;

  GtkListItem* list_item = g_object_get_data(G_OBJECT(editable), "list_item");
  if (!list_item)
    return;

  IupTableRow* row = IUP_TABLE_ROW(gtk_list_item_get_item(list_item));
  if (!row)
    return;

  const char* new_text = gtk_editable_get_text(editable);

  iup_table_row_set_value(row, col, new_text);
}

static void on_label_click_pressed(GtkGestureClick* gesture, int n_press, double x, double y, gpointer user_data)
{
  GtkWidget* widget = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));

  if (currently_editing_label && currently_editing_label != widget &&
      GTK_IS_EDITABLE_LABEL(currently_editing_label) &&
      gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(currently_editing_label)))
  {
    gtk_editable_label_stop_editing(GTK_EDITABLE_LABEL(currently_editing_label), TRUE);
  }

  /* Start editing on double-click via idle to run after row selection settles focus */
  if (n_press >= 2 && GTK_IS_EDITABLE_LABEL(widget))
    g_idle_add_once((GDestroyNotify)gtk_editable_label_start_editing, widget);

  (void)gesture; (void)x; (void)y; (void)user_data;
}

/* ========================================================================= */
/* Row drag-reorder (SHOWDRAGDROP)                                           */
/* ========================================================================= */

static GtkWidget* gtk4TableFindRowWidget(GtkWidget* w)
{
  while (w)
  {
    if (g_strcmp0(G_OBJECT_TYPE_NAME(w), "GtkColumnViewRowWidget") == 0)
      return w;
    w = gtk_widget_get_parent(w);
  }
  return NULL;
}

static void gtk4TableClearDropHighlight(Igtk4TableData* gtk_data)
{
  if (gtk_data->drop_highlight_row)
  {
    gtk_widget_remove_css_class(gtk_data->drop_highlight_row, "iup-table-drop-above");
    gtk_widget_remove_css_class(gtk_data->drop_highlight_row, "iup-table-drop-below");
    g_object_remove_weak_pointer(G_OBJECT(gtk_data->drop_highlight_row), (gpointer*)&gtk_data->drop_highlight_row);
    gtk_data->drop_highlight_row = NULL;
  }
}

static void gtk4TableReindexRows(Igtk4TableData* gtk_data)
{
  guint n = g_list_model_get_n_items(gtk_data->model);
  for (guint i = 0; i < n; i++)
  {
    IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, i));
    if (row)
    {
      row->row_index = (gint)i + 1;
      row->update_count++;
      g_object_notify_by_pspec(G_OBJECT(row), row_props[PROP_UPDATE]);
      g_object_unref(row);
    }
  }
}

static void gtk4TableMoveRow(Ihandle* ih, int from, int to)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GListStore* store;
  IupTableRow* row;

  if (!gtk_data || gtk_data->is_virtual || from == to)
    return;
  if (from < 1 || to < 1 || from > ih->data->num_lin || to > ih->data->num_lin)
    return;

  store = G_LIST_STORE(gtk_data->model);
  row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, from - 1));
  if (!row)
    return;

  g_list_store_remove(store, from - 1);
  g_list_store_insert(store, to - 1, row);
  g_object_unref(row);

  iupTableMoveLinAttribs(ih, from, to);
  gtk4TableReindexRows(gtk_data);

  gtk_data->current_row = to;
  if (GTK_IS_SINGLE_SELECTION(gtk_data->selection_model))
    gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model), gtk4TableViewPos(gtk_data, to));
  gtk4TableSyncCursor(gtk_data);
}

static GdkContentProvider* on_row_drag_prepare(GtkDragSource* source, double x, double y, gpointer user_data)
{
  GtkWidget* box = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
  GtkListItem* list_item = g_object_get_data(G_OBJECT(box), "iup-list-item");
  guint pos;
  GValue v = G_VALUE_INIT;
  GdkContentProvider* provider;

  (void)x; (void)y; (void)user_data;

  if (!list_item)
    return NULL;
  pos = gtk_list_item_get_position(list_item);
  if (pos == GTK_INVALID_LIST_POSITION)
    return NULL;

  g_value_init(&v, G_TYPE_INT);
  g_value_set_int(&v, (int)pos + 1);
  provider = gdk_content_provider_new_for_value(&v);
  g_value_unset(&v);
  return provider;
}

static GdkDragAction on_row_drop_motion(GtkDropTarget* target, double x, double y, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkWidget* box = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
  GtkWidget* row_widget = gtk4TableFindRowWidget(box);
  int above = (y < gtk_widget_get_height(box) / 2.0);

  (void)x;

  gtk4TableClearDropHighlight(gtk_data);
  if (row_widget)
  {
    gtk_widget_add_css_class(row_widget, above ? "iup-table-drop-above" : "iup-table-drop-below");
    gtk_data->drop_highlight_row = row_widget;
    g_object_add_weak_pointer(G_OBJECT(row_widget), (gpointer*)&gtk_data->drop_highlight_row);
  }
  return GDK_ACTION_MOVE;
}

static void on_row_drop_leave(GtkDropTarget* target, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  (void)target;
  gtk4TableClearDropHighlight(IGTK4_TABLE_DATA(ih));
}

static gboolean on_row_drop(GtkDropTarget* target, const GValue* value, double x, double y, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkWidget* box = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
  GtkListItem* list_item = g_object_get_data(G_OBJECT(box), "iup-list-item");
  int source_lin, target_lin, insert_before, is_ctrl = 0;
  guint tpos;

  (void)x;

  gtk4TableClearDropHighlight(gtk_data);

  if (!G_VALUE_HOLDS_INT(value) || !list_item)
    return FALSE;

  source_lin = g_value_get_int(value);
  tpos = gtk_list_item_get_position(list_item);
  if (tpos == GTK_INVALID_LIST_POSITION)
    return FALSE;
  target_lin = (int)tpos + 1;

  if (y < gtk_widget_get_height(box) / 2.0)
    insert_before = target_lin - 1;
  else
    insert_before = target_lin;

  if (iupTableCallDragDropCb(ih, source_lin - 1, insert_before, &is_ctrl) == IUP_CONTINUE)
  {
    int to = (insert_before > source_lin - 1) ? insert_before - 1 : insert_before;
    if (to >= ih->data->num_lin) to = ih->data->num_lin - 1;
    if (to < 0) to = 0;
    gtk4TableMoveRow(ih, source_lin, to + 1);
  }
  return TRUE;
}

static void cell_factory_setup(GtkSignalListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  IupCellFactoryData* data = (IupCellFactoryData*)user_data;
  Ihandle* ih = data->ih;
  gint col = data->col_index;

  char* editable_str = iupAttribGetId(ih, "EDITABLE", col + 1);
  if (!editable_str)
    editable_str = iupAttribGet(ih, "EDITABLE");
  int is_editable = iupStrBoolean(editable_str);

  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, ih->data->show_image ? 4 : 0);
  gtk_widget_set_hexpand(box, TRUE);

  gtk_widget_add_css_class(box, "iup-table-cell-box");

  GtkWidget* widget;
  if (is_editable)
  {
    widget = gtk_editable_label_new("");
    gtk_editable_set_editable(GTK_EDITABLE(widget), TRUE);

    /* Remove inner GtkLabel's click gesture that claims events and blocks row selection */
    {
      GtkWidget* child;
      for (child = gtk_widget_get_first_child(widget); child; child = gtk_widget_get_next_sibling(child))
      {
        if (GTK_IS_STACK(child))
        {
          GtkWidget* inner_label = gtk_stack_get_child_by_name(GTK_STACK(child), "label");
          if (inner_label)
          {
            GListModel* controllers = gtk_widget_observe_controllers(inner_label);
            guint n = g_list_model_get_n_items(controllers);
            for (guint i = 0; i < n; i++)
            {
              GtkEventController* ctrl = g_list_model_get_item(controllers, i);
              if (GTK_IS_GESTURE_CLICK(ctrl))
              {
                gtk_widget_remove_controller(inner_label, ctrl);
                g_object_unref(ctrl);
                break;
              }
              g_object_unref(ctrl);
            }
            g_object_unref(controllers);
          }
          break;
        }
      }
    }

    GtkGesture* click_gesture = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gesture), 0);
    g_signal_connect(click_gesture, "pressed", G_CALLBACK(on_label_click_pressed), NULL);
    gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click_gesture));

    g_signal_connect(widget, "notify::editing", G_CALLBACK(on_editing_notify), data);
    g_signal_connect(widget, "changed", G_CALLBACK(on_edit_done), data);
  }
  else
  {
    widget = gtk_label_new(NULL);
  }

  if (ih->data->show_image)
  {
    GtkWidget* image = gtk_picture_new();
    gtk_picture_set_can_shrink(GTK_PICTURE(image), FALSE);
    gtk_picture_set_content_fit(GTK_PICTURE(image), GTK_CONTENT_FIT_SCALE_DOWN);
    gtk_widget_set_valign(image, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(image, FALSE);
    gtk_box_append(GTK_BOX(box), image);
  }

  gtk_widget_set_hexpand(widget, TRUE);
  gtk_box_append(GTK_BOX(box), widget);

  if (ih->data->show_dragdrop && !IGTK4_TABLE_DATA(ih)->is_virtual)
  {
    GtkDragSource* drag = gtk_drag_source_new();
    gtk_drag_source_set_actions(drag, GDK_ACTION_MOVE);
    g_signal_connect(drag, "prepare", G_CALLBACK(on_row_drag_prepare), ih);
    gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(drag));

    GtkDropTarget* drop = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
    g_signal_connect(drop, "motion", G_CALLBACK(on_row_drop_motion), ih);
    g_signal_connect(drop, "leave", G_CALLBACK(on_row_drop_leave), ih);
    g_signal_connect(drop, "drop", G_CALLBACK(on_row_drop), ih);
    gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(drop));
  }

  gtk_list_item_set_child(list_item, box);
}

static void gtk4TableNotifyRow(Igtk4TableData* gtk_data, int lin)
{
  if (lin >= 1 && gtk_data->model)
  {
    IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, lin - 1));
    if (row)
    {
      row->update_count++;
      g_object_notify_by_pspec(G_OBJECT(row), row_props[PROP_UPDATE]);
      g_object_unref(row);
    }
  }
}

static void gtk4TableUpdateCellFocusRect(Ihandle* ih, GtkWidget* box, int row_index, int col_index)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  int is_focus_cell = iupAttribGetBoolean(ih, "FOCUSFEEDBACK") &&
                      row_index == gtk_data->current_row &&
                      col_index + 1 == gtk_data->current_col;

  if (is_focus_cell && gtk_data->has_focus)
  {
    gtk_widget_add_css_class(box, "iup-table-focus-rect");
    gtk_widget_remove_css_class(box, "iup-table-focus-rect-unfocused");
  }
  else if (is_focus_cell)
  {
    gtk_widget_remove_css_class(box, "iup-table-focus-rect");
    gtk_widget_add_css_class(box, "iup-table-focus-rect-unfocused");
  }
  else
  {
    gtk_widget_remove_css_class(box, "iup-table-focus-rect");
    gtk_widget_remove_css_class(box, "iup-table-focus-rect-unfocused");
  }
}

static GdkPaintable* gtk4TableCellPaintable(Ihandle* ih, GdkPaintable* paintable)
{
  if (!ih->data->fit_image || !GDK_IS_TEXTURE(paintable))
    return iupgtk4ImageNewPaintable(paintable);

  GdkTexture* texture = GDK_TEXTURE(paintable);
  int width = gdk_texture_get_width(texture);
  int height = gdk_texture_get_height(texture);
  double scale = iupgtk4ImageGetScale(texture);
  int charheight;
  iupdrvFontGetCharSize(ih, NULL, &charheight);
  if (height <= iupRound(charheight * scale) || charheight <= 0)
    return iupgtk4ImageNewPaintable(paintable);

  int new_height = iupRound(charheight * scale);
  int new_width = (width * new_height) / height;
  if (new_width < 1)
    new_width = 1;

  guchar* src = g_malloc((gsize)width * height * 4);
  gdk_texture_download(texture, src, (gsize)width * 4);
  guchar* dst = g_malloc((gsize)new_width * new_height * 4);
  iupImageResizeRGBA(width, height, src, new_width, new_height, dst, 4);
  g_free(src);

  GBytes* bytes = g_bytes_new_take(dst, (gsize)new_width * new_height * 4);
  GdkTexture* scaled = gdk_memory_texture_new(new_width, new_height, GDK_MEMORY_DEFAULT, bytes, (gsize)new_width * 4);
  g_bytes_unref(bytes);
  iupgtk4TextureSetScale(scaled, scale);
  GdkPaintable* shown = iupgtk4ImageNewPaintable(scaled);
  g_object_unref(scaled);
  return shown;
}

static void gtk4TableSetCellImage(Ihandle* ih, GtkWidget* picture, GdkPaintable* paintable)
{
  if (paintable)
  {
    GdkPaintable* shown = gtk4TableCellPaintable(ih, paintable);
    gtk_picture_set_paintable(GTK_PICTURE(picture), shown);
    g_object_unref(shown);
    gtk_widget_set_visible(picture, TRUE);
  }
  else
  {
    gtk_picture_set_paintable(GTK_PICTURE(picture), NULL);
    gtk_widget_set_visible(picture, FALSE);
  }
}

static void gtk4TableApplyAlignment(Ihandle* ih, GtkWidget* widget, int col)
{
  char* alignment = iupAttribGetId(ih, "ALIGNMENT", col);
  float xalign = 0.0f;

  if (iupStrEqualNoCase(alignment, "ACENTER"))
    xalign = 0.5f;
  else if (iupStrEqualNoCase(alignment, "ARIGHT"))
    xalign = 1.0f;

  if (GTK_IS_LABEL(widget))
    gtk_label_set_xalign(GTK_LABEL(widget), xalign);
  else if (GTK_IS_EDITABLE(widget))
    gtk_editable_set_alignment(GTK_EDITABLE(widget), xalign);
}

static void gtk4TableApplyCellStyle(Ihandle* ih, GtkWidget* box, GtkWidget* widget, int lin, int col, gboolean is_selected)
{
  PangoAttrList* attr_list = NULL;

  gtk4TableApplyAlignment(ih, widget, col + 1);

  int cells_selected = iupTableCellsIsSelected(ih, lin, col + 1);

  char* fgcolor = cells_selected ? iupTableCellsFgColor() : NULL;
  if (!fgcolor)
    fgcolor = iupTableGetCellFgColor(ih, lin, col + 1);

  unsigned char r, g, b;
  if (fgcolor && iupStrToRGB(fgcolor, &r, &g, &b))
  {
    if (!attr_list)
      attr_list = pango_attr_list_new();

    PangoAttribute* attr = pango_attr_foreground_new((guint16)(r * 257), (guint16)(g * 257), (guint16)(b * 257));
    pango_attr_list_insert(attr_list, attr);
  }

  char* bgcolor = NULL;
  if (cells_selected)
    bgcolor = iupTableCellsBgColor();
  else if (!is_selected)
  {
    bgcolor = iupTableGetCellBgColor(ih, lin, col + 1);

    if (!bgcolor)
      bgcolor = iupTableGetAlternateColor(ih, lin);
  }

  if (bgcolor && iupStrToRGB(bgcolor, &r, &g, &b))
  {
    char class_name[64];
    snprintf(class_name, sizeof(class_name), "iup-cell-bg-%02x%02x%02x", r, g, b);

    const char* old_class = g_object_get_data(G_OBJECT(box), "iup-bgcolor-class");
    if (old_class)
    {
      gtk_widget_remove_css_class(box, old_class);
    }

    /* Use row:not(:selected) so selection highlight shows through */
    char css_rules[128];
    char selector[96];
    snprintf(css_rules, sizeof(css_rules), "background-color: rgb(%d, %d, %d);", r, g, b);
    snprintf(selector, sizeof(selector), "row:not(:selected) .%s", class_name);
    iupgtk4CssAddStaticRule(selector, css_rules);

    gtk_widget_add_css_class(box, class_name);
    g_object_set_data_full(G_OBJECT(box), "iup-bgcolor-class", g_strdup(class_name), g_free);
  }
  else
  {
    const char* old_class = g_object_get_data(G_OBJECT(box), "iup-bgcolor-class");
    if (old_class)
    {
      gtk_widget_remove_css_class(box, old_class);
      g_object_set_data(G_OBJECT(box), "iup-bgcolor-class", NULL);
    }
  }

  char* font = iupAttribGetId2(ih, "FONT", lin, col + 1);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", 0, col + 1);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", lin, 0);

  if (font && *font)
  {
    PangoFontDescription* fontdesc = iupgtk4GetPangoFontDesc(font);
    if (fontdesc)
    {
      if (!attr_list)
        attr_list = pango_attr_list_new();

      PangoAttribute* attr = pango_attr_font_desc_new(fontdesc);
      pango_attr_list_insert(attr_list, attr);
    }
  }

  if (GTK_IS_EDITABLE_LABEL(widget))
  {
    GtkWidget* child = gtk_widget_get_first_child(widget);
    while (child && !GTK_IS_STACK(child))
      child = gtk_widget_get_next_sibling(child);
    widget = child ? gtk_stack_get_child_by_name(GTK_STACK(child), "label") : NULL;
  }

  if (widget && GTK_IS_LABEL(widget))
    gtk_label_set_attributes(GTK_LABEL(widget), attr_list);

  if (attr_list)
    pango_attr_list_unref(attr_list);
}

static void on_row_update(IupTableRow* row, GParamSpec* pspec, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  GtkWidget* box = gtk_list_item_get_child(list_item);
  if (!box)
    return;

  IupCellFactoryData* data = g_object_get_data(G_OBJECT(box), "iup-factory-data");
  if (!data)
    return;

  gint col = data->col_index;
  if (col >= row->num_cols || (row->update_col >= 0 && row->update_col != col))
    return;

  g_object_set_data(G_OBJECT(box), "iup-row-index", GINT_TO_POINTER(row->row_index));

  GtkWidget* widget = gtk_widget_get_first_child(box);
  if (!widget)
    return;

  if (GTK_IS_PICTURE(widget))
  {
    GdkPaintable* paintable = (row->images && col < row->num_cols) ? row->images[col] : NULL;
    gtk4TableSetCellImage(data->ih, widget, paintable);
    widget = gtk_widget_get_next_sibling(widget);
    if (!widget)
      return;
  }

  if (GTK_IS_EDITABLE_LABEL(widget))
  {
    gboolean editing = gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(widget));
    if (!editing)
    {
      g_signal_handlers_block_by_func(widget, G_CALLBACK(on_edit_done), data);
      gtk_editable_set_text(GTK_EDITABLE(widget), row->values[col]);
      g_signal_handlers_unblock_by_func(widget, G_CALLBACK(on_edit_done), data);
    }
  }
  else if (GTK_IS_LABEL(widget))
  {
    gtk_label_set_text(GTK_LABEL(widget), row->values[col]);
  }

  gtk4TableApplyCellStyle(data->ih, box, widget, row->row_index, col, gtk_list_item_get_selected(list_item));
  gtk4TableUpdateCellFocusRect(data->ih, box, row->row_index, col);
}

static void cell_factory_bind(GtkSignalListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  IupCellFactoryData* data = (IupCellFactoryData*)user_data;
  Ihandle* ih = data->ih;
  gint col = data->col_index;

  GtkWidget* box = gtk_list_item_get_child(list_item);
  GtkWidget* widget = gtk_widget_get_first_child(box);
  IupTableRow* row = IUP_TABLE_ROW(gtk_list_item_get_item(list_item));

  if (!row || col >= row->num_cols)
  {
    return;
  }

  g_object_set_data(G_OBJECT(box), "iup-factory-data", data);
  g_object_set_data(G_OBJECT(box), "iup-row-index", GINT_TO_POINTER(row->row_index));
  g_object_set_data(G_OBJECT(box), "iup-list-item", list_item);

  gint lin = row->row_index;
  gboolean is_selected = gtk_list_item_get_selected(list_item);

  if (GTK_IS_PICTURE(widget))
  {
    GdkPaintable* paintable = (row->images && col < row->num_cols) ? row->images[col] : NULL;
    gtk4TableSetCellImage(ih, widget, paintable);

    widget = gtk_widget_get_next_sibling(widget);
  }

  if (GTK_IS_EDITABLE_LABEL(widget))
  {
    g_object_set_data(G_OBJECT(widget), "list_item", list_item);

    g_signal_handlers_block_by_func(widget, G_CALLBACK(on_edit_done), data);
    gtk_editable_set_text(GTK_EDITABLE(widget), row->values[col]);
    g_signal_handlers_unblock_by_func(widget, G_CALLBACK(on_edit_done), data);
  }
  else if (GTK_IS_LABEL(widget))
  {
    gtk_label_set_text(GTK_LABEL(widget), row->values[col]);
  }

  gulong handler_id = g_signal_connect(row, "notify::update", G_CALLBACK(on_row_update), list_item);
  g_object_set_data(G_OBJECT(list_item), "update-handler", GUINT_TO_POINTER(handler_id));
  g_object_set_data(G_OBJECT(list_item), "bound-row", row);

  gtk4TableApplyCellStyle(ih, box, widget, lin, col, is_selected);

  gtk4TableUpdateCellFocusRect(ih, box, lin, col);
}

static void cell_factory_unbind(GtkSignalListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  GtkWidget* box = gtk_list_item_get_child(list_item);
  if (box)
  {
    gtk_widget_remove_css_class(box, "iup-table-focus-rect");
    gtk_widget_remove_css_class(box, "iup-table-focus-rect-unfocused");

    if (currently_editing_label)
    {
      GtkWidget* child = gtk_widget_get_first_child(box);
      while (child)
      {
        if (child == currently_editing_label)
        {
          if (GTK_IS_EDITABLE_LABEL(child) && gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(child)))
            gtk_editable_label_stop_editing(GTK_EDITABLE_LABEL(child), TRUE);
          currently_editing_label = NULL;
          break;
        }
        child = gtk_widget_get_next_sibling(child);
      }
    }
  }

  gulong handler_id = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(list_item), "update-handler"));
  if (handler_id)
  {
    IupTableRow* row = g_object_get_data(G_OBJECT(list_item), "bound-row");
    if (row)
    {
      g_signal_handler_disconnect(row, handler_id);
      g_object_set_data(G_OBJECT(list_item), "update-handler", NULL);
      g_object_set_data(G_OBJECT(list_item), "bound-row", NULL);
    }
  }

  (void)factory;
  (void)user_data;
}

static void cell_factory_teardown(GtkSignalListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
}

/* ========================================================================= */
/* Signal Callbacks                                                          */
/* ========================================================================= */

static void on_selection_changed(GtkSelectionModel* selection, guint position, guint n_items, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  int old_row = gtk_data->current_row;

  iupTableCallMultiSelectionCb(ih);

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
    return;

  if (GTK_IS_SINGLE_SELECTION(selection))
  {
    GObject* item = gtk_single_selection_get_selected_item(GTK_SINGLE_SELECTION(selection));
    if (item)
    {
      IupTableRow* row = IUP_TABLE_ROW(item);
      gtk_data->current_row = row->row_index;
      if (gtk_data->current_col == 0)
        gtk_data->current_col = 1;
    }
    else
    {
      gtk_data->current_row = 0;
      gtk_data->current_col = 0;
    }
  }
  else if (GTK_IS_MULTI_SELECTION(selection))
  {
    /* Focus cell is managed by on_click and on_key_pressed handlers */
    return;
  }

  if (old_row != gtk_data->current_row)
  {
    IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");

    gtk4TableNotifyRow(gtk_data, old_row);
    gtk4TableNotifyRow(gtk_data, gtk_data->current_row);

    if (cb)
      cb(ih, gtk_data->current_row, gtk_data->current_col);
  }
}

static int gtk4TableFindClickedCell(Ihandle* ih, GtkWidget* column_view, double x, double y, int* out_row, int* out_col)
{
  GtkWidget* picked = gtk_widget_pick(column_view, x, y, GTK_PICK_DEFAULT);
  if (!picked)
    return 0;

  GtkWidget* w = picked;
  while (w && w != column_view)
  {
    IupCellFactoryData* data = g_object_get_data(G_OBJECT(w), "iup-factory-data");
    if (data)
    {
      *out_col = data->col_index + 1;
      *out_row = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "iup-row-index"));
      return 1;
    }
    w = gtk_widget_get_parent(w);
  }

  return 0;
}

static void on_click_capture(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  IFniis click_cb = (IFniis)IupGetCallback(ih, "CLICK_CB");
  int lin = 0, col = 0;
  (void)n_press;

  if (!click_cb || !gtk4TableFindClickedCell(ih, gtk_data->column_view, x, y, &lin, &col))
    return;

  char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
  GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
  iupgtk4ButtonKeySetStatus(state, button, status, 0);

  int ret = click_cb(ih, lin, col, status);
  if (!iupObjectCheck(ih))
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  else if (ret == IUP_CLOSE)
    IupExitLoop();
  else if (ret == IUP_IGNORE)
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

static void on_click(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));

  int clicked_row = 0, clicked_col = 0;
  if (!gtk4TableFindClickedCell(ih, gtk_data->column_view, x, y, &clicked_row, &clicked_col))
    return;

  if (button == GDK_BUTTON_PRIMARY && iupTableCellsMode(ih) &&
      (gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture)) & GDK_SHIFT_MASK))
  {
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    iupTableCellsExtendTo(ih, clicked_row, clicked_col);
    return;
  }

  int old_row = gtk_data->current_row;
  int old_col = gtk_data->current_col;
  gtk_data->current_row = clicked_row;
  gtk_data->current_col = clicked_col;

  if (old_row != gtk_data->current_row && old_row >= 1)
    gtk4TableNotifyRow(gtk_data, old_row);
  gtk4TableNotifyRow(gtk_data, gtk_data->current_row);

  if (button == GDK_BUTTON_SECONDARY)
    iupTableRightClickBegin(ih, clicked_row);
  iupTableCellsCollapse(ih);

  IFnii enter_cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
  if (enter_cb && (old_row != clicked_row || old_col != clicked_col))
    enter_cb(ih, gtk_data->current_row, gtk_data->current_col);

  if (button == GDK_BUTTON_SECONDARY)
  {
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);

    guint pos = gtk4TableViewPos(gtk_data, clicked_row);
    if (pos != GTK_INVALID_LIST_POSITION && !iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE"))
      gtk_selection_model_select_item(gtk_data->selection_model, pos, TRUE);
    iupTableRightClickEnd(ih);

    IFnii cb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb)
      cb(ih, gtk_data->current_row, gtk_data->current_col);
  }
}

static void on_drag_update(GtkGestureDrag* gesture, double offset_x, double offset_y, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  double start_x, start_y;
  int lin = 0, col = 0;

  if (!iupTableCellsMode(ih))
    return;

  if (!gtk_gesture_drag_get_start_point(gesture, &start_x, &start_y))
    return;

  if (gtk4TableFindClickedCell(ih, gtk_data->column_view, start_x + offset_x, start_y + offset_y, &lin, &col))
    iupTableCellsExtendTo(ih, lin, col);
}

static gboolean on_key_pressed(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (iupTableCellsMode(ih))
  {
    if (state & GDK_SHIFT_MASK)
    {
      int dlin = 0, dcol = 0;
      switch (keyval)
      {
        case GDK_KEY_Left:  dcol = -1; break;
        case GDK_KEY_Right: dcol = 1; break;
        case GDK_KEY_Up:    dlin = -1; break;
        case GDK_KEY_Down:  dlin = 1; break;
      }
      if (dlin || dcol)
      {
        iupTableCellsExtendBy(ih, dlin, dcol);
        return TRUE;
      }
    }
    else if ((keyval == GDK_KEY_a || keyval == GDK_KEY_A) && (state & GDK_CONTROL_MASK))
    {
      iupTableCellsSelectAll(ih);
      return TRUE;
    }
    else if ((keyval == GDK_KEY_Up && gtk_data->current_row > 1) || (keyval == GDK_KEY_Down && gtk_data->current_row < ih->data->num_lin))
    {
      int old_row = gtk_data->current_row;
      gtk_data->current_row += (keyval == GDK_KEY_Up) ? -1 : 1;
      if (gtk_data->current_col == 0)
        gtk_data->current_col = 1;

      gtk4TableNotifyRow(gtk_data, old_row);
      gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
      gtk4TableSyncCursor(gtk_data);
      iupTableCellsCollapse(ih);

      IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
      if (cb)
        cb(ih, gtk_data->current_row, gtk_data->current_col);

      return TRUE;
    }
  }

  if (keyval == GDK_KEY_Left || keyval == GDK_KEY_Right)
  {
    GtkWidget* current = gtk_data->column_view;
    while (current)
    {
      if (GTK_IS_EDITABLE_LABEL(current))
      {
        gboolean editing = gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(current));
        if (editing)
          return FALSE;
        break;
      }
      current = gtk_widget_get_focus_child(current);
    }

    if (keyval == GDK_KEY_Left && gtk_data->current_col > 1)
    {
      int old_col = gtk_data->current_col;
      gtk_data->current_col--;

      if (old_col != gtk_data->current_col)
        gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
      iupTableCellsCollapse(ih);

      IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
      if (cb)
        cb(ih, gtk_data->current_row, gtk_data->current_col);

      return FALSE;
    }
    else if (keyval == GDK_KEY_Right && gtk_data->current_col < ih->data->num_col)
    {
      int old_col = gtk_data->current_col;
      gtk_data->current_col++;

      if (old_col != gtk_data->current_col)
        gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
      iupTableCellsCollapse(ih);

      IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
      if (cb)
        cb(ih, gtk_data->current_row, gtk_data->current_col);

      return FALSE;
    }
  }
  else if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter)
  {
    GtkWidget* current = gtk_data->column_view;
    while (current)
    {
      if (GTK_IS_EDITABLE_LABEL(current))
      {
        gboolean editing = gtk_editable_label_get_editing(GTK_EDITABLE_LABEL(current));
        if (editing)
          return FALSE;
        break;
      }
      current = gtk_widget_get_focus_child(current);
    }

    if (GTK_IS_SINGLE_SELECTION(gtk_data->selection_model))
    {
      int lin = gtk4TableLinFromViewPos(gtk_data, gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model)));
      if (lin > 0)
      {
        gtk_data->current_row = lin;
      }
    }

    if (gtk_data->current_col == 0)
      gtk_data->current_col = 1;

    int row = gtk_data->current_row;
    int col = gtk_data->current_col;

    char* editable_str = iupAttribGetId(ih, "EDITABLE", col);
    if (!editable_str)
      editable_str = iupAttribGet(ih, "EDITABLE");

    if (iupStrBoolean(editable_str))
    {
      if (GTK_IS_SINGLE_SELECTION(gtk_data->selection_model))
      {
        if (row > 0 && row <= ih->data->num_lin)
        {
          guint pos = gtk4TableViewPos(gtk_data, row);
          if (pos != GTK_INVALID_LIST_POSITION &&
              pos != gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model)))
          {
            gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model), pos);

            while (g_main_context_pending(NULL))
              g_main_context_iteration(NULL, FALSE);
          }
        }
      }

      GtkWidget* editable_label = NULL;

      GtkWidget* row_widget = NULL;
      GtkWidget* walk = gtk_data->column_view;
      while (walk)
      {
        const char* type_name = G_OBJECT_TYPE_NAME(walk);
        if (g_strcmp0(type_name, "GtkColumnViewRowWidget") == 0)
        {
          row_widget = walk;
          break;
        }
        walk = gtk_widget_get_focus_child(walk);
      }

      if (row_widget)
      {
        GtkWidget* cell = gtk_widget_get_first_child(row_widget);
        while (cell && !editable_label)
        {
          GtkWidget* box = gtk_widget_get_first_child(cell);
          if (box)
          {
            GtkWidget* label = gtk_widget_get_first_child(box);
            if (label && GTK_IS_PICTURE(label))
              label = gtk_widget_get_next_sibling(label);
            if (label && GTK_IS_EDITABLE_LABEL(label))
            {
              IupCellFactoryData* factory_data = g_object_get_data(G_OBJECT(box), "iup-factory-data");
              if (factory_data && factory_data->col_index + 1 == col)
              {
                editable_label = label;
                break;
              }
            }
          }
          cell = gtk_widget_get_next_sibling(cell);
        }
      }

      if (editable_label)
      {
        gtk_editable_label_start_editing(GTK_EDITABLE_LABEL(editable_label));
        return TRUE;
      }
      else
        return FALSE;
    }

    return TRUE;
  }
  else if ((keyval == GDK_KEY_c || keyval == GDK_KEY_C) && (state & GDK_CONTROL_MASK))
  {
    if (gtk_data->current_row > 0 && gtk_data->current_col > 0)
    {
      char* value = iupdrvTableGetCellValue(ih, gtk_data->current_row, gtk_data->current_col);
      if (value)
      {
        IupSetGlobal("CLIPBOARD", value);
      }
    }
    return TRUE;
  }
  else if ((keyval == GDK_KEY_v || keyval == GDK_KEY_V) && (state & GDK_CONTROL_MASK))
  {
    const char* text = IupGetGlobal("CLIPBOARD");
    if (gtk_data->current_row > 0 && gtk_data->current_col > 0)
    {
      if (text && *text)
      {
        iupdrvTableSetCellValue(ih, gtk_data->current_row, gtk_data->current_col, text);
        gtk_widget_queue_draw(gtk_data->column_view);

        IFnii cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
        if (cb)
          cb(ih, gtk_data->current_row, gtk_data->current_col);
      }
    }
    return TRUE;
  }

  return iupgtk4KeyPressEvent(controller, keyval, keycode, state, ih);
}

/* ========================================================================= */
/* Sorting                                                                   */
/* ========================================================================= */

typedef struct _IupSortData
{
  Ihandle* ih;
  gint col;
} IupSortData;

static int table_sort_func(gconstpointer a, gconstpointer b, gpointer user_data)
{
  IupSortData* sort_data = (IupSortData*)user_data;

  if (!sort_data || !sort_data->ih)
    return GTK_ORDERING_EQUAL;

  if (!sort_data->ih->data->sortable)
    return GTK_ORDERING_EQUAL;

  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(sort_data->ih);
  if (!gtk_data)
    return GTK_ORDERING_EQUAL;

  if (gtk_data->is_virtual)
    return GTK_ORDERING_EQUAL;

  /* the application sorted its own rows, the sorter only carries the arrow */
  if (gtk_data->sort_display_only)
    return GTK_ORDERING_EQUAL;

  IupTableRow* row_a = IUP_TABLE_ROW((gpointer)a);
  IupTableRow* row_b = IUP_TABLE_ROW((gpointer)b);
  gint col = sort_data->col;

  if (!row_a || !row_b || col >= row_a->num_cols || col >= row_b->num_cols)
    return GTK_ORDERING_EQUAL;

  int result = iupStrCompare(row_a->values[col], row_b->values[col], 0, 1);
  if (result < 0)
    return GTK_ORDERING_SMALLER;
  else if (result > 0)
    return GTK_ORDERING_LARGER;
  else
    return GTK_ORDERING_EQUAL;
}

/* ========================================================================= */
/* GTK4 Signal Callbacks                                                     */
/* ========================================================================= */

/* GtkListBase keeps its anchor row in place across a sort, every other driver keeps the viewport */
static gboolean gtk4TableReanchor(GtkWidget* widget, GdkFrameClock* clock, gpointer user_data)
{
  Igtk4TableData* gtk_data = (Igtk4TableData*)user_data;
  GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  guint n_items = g_list_model_get_n_items(G_LIST_MODEL(gtk_data->selection_model));
  double upper;
  guint top = 0;
  (void)widget;
  (void)clock;

  if (!vadj || n_items == 0)
    return G_SOURCE_REMOVE;

  upper = gtk_adjustment_get_upper(vadj);
  if (upper > 0)
    top = (guint)((gtk_data->saved_scroll * n_items) / upper);
  if (top >= n_items)
    top = n_items - 1;

  gtk_column_view_scroll_to(GTK_COLUMN_VIEW(gtk_data->column_view), top, NULL, GTK_LIST_SCROLL_NONE, NULL);

  return G_SOURCE_REMOVE;
}

static void gtk4TableSortStore(Ihandle* ih, int col, int ascending)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GListStore* store = G_LIST_STORE(gtk_data->model);
  guint n = g_list_model_get_n_items(gtk_data->model);
  IupTableRow** rows;
  gpointer* items;
  int* order;
  int* new_pos;
  int* selected;
  int sel_count = 0, i;
  char* ignore;

  if (n < 2)
    return;

  rows = (IupTableRow**)malloc(n * sizeof(IupTableRow*));
  items = (gpointer*)malloc(n * sizeof(gpointer));
  order = (int*)malloc(n * sizeof(int));
  new_pos = (int*)malloc((n + 1) * sizeof(int));

  for (i = 0; i < (int)n; i++)
  {
    rows[i] = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, (guint)i));
    order[i] = i + 1;
  }

  for (i = 1; i < (int)n; i++)
  {
    int cur = order[i];
    const char* cur_value = (col < rows[cur - 1]->num_cols && rows[cur - 1]->values[col]) ? rows[cur - 1]->values[col] : "";
    int j = i - 1;
    while (j >= 0)
    {
      IupTableRow* prev = rows[order[j] - 1];
      const char* prev_value = (col < prev->num_cols && prev->values[col]) ? prev->values[col] : "";
      int cmp = iupStrCompare(prev_value, cur_value, 0, 1);
      if (!ascending)
        cmp = -cmp;
      if (cmp <= 0)
        break;
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = cur;
  }

  for (i = 0; i < (int)n; i++)
  {
    items[i] = rows[order[i] - 1];
    new_pos[order[i]] = i + 1;
  }

  selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  ignore = iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB");
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");

  iupTableSortLinAttribs(ih, order);
  if (gtk_data->current_row > 0 && gtk_data->current_row <= (int)n)
    gtk_data->current_row = new_pos[gtk_data->current_row];

  g_list_store_splice(store, 0, n, items, n);
  gtk4TableReindexRows(gtk_data);

  gtk_selection_model_unselect_all(gtk_data->selection_model);
  for (i = 0; i < sel_count; i++)
    iupdrvTableSelectLin(ih, new_pos[selected[i]], 1);
  gtk4TableSyncCursor(gtk_data);

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", ignore);

  for (i = 0; i < (int)n; i++)
    g_object_unref(rows[i]);
  if (selected)
    free(selected);
  free(rows);
  free(items);
  free(order);
  free(new_pos);
}

static void gtk4TableSorterChanged(GtkSorter* sorter, GtkSorterChange change, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  (void)change;

  if (!ih || !ih->data->sortable || iupAttribGet(ih, "_IUP_GTK4_SORTBUSY"))
    return;

  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  if (!gtk_data || !gtk_data->column_view)
    return;

  GtkColumnViewSorter* view_sorter = GTK_COLUMN_VIEW_SORTER(sorter);
  GtkColumnViewColumn* primary_column = gtk_column_view_sorter_get_primary_sort_column(view_sorter);

  if (!primary_column)
    return;

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  guint n_columns = g_list_model_get_n_items(columns);

  for (guint i = 0; i < n_columns; i++)
  {
    GtkColumnViewColumn* column = g_list_model_get_item(columns, i);
    if (column == primary_column)
    {
      IFni sort_cb = (IFni)IupGetCallback(ih, "SORT_CB");

      iupAttribSet(ih, "_IUP_GTK4_SORTSET", NULL);

      if (sort_cb && sort_cb(ih, (int)i + 1) == IUP_IGNORE)
      {
        /* put the sorter back where it was; the signal it emits must not run this again */
        if (!iupAttribGet(ih, "_IUP_GTK4_SORTSET"))
        {
          GtkColumnViewColumn* prev = (GtkColumnViewColumn*)iupAttribGet(ih, "_IUP_GTK4_SORTCOL");
          GtkSortType prev_order = (GtkSortType)iupAttribGetInt(ih, "_IUP_GTK4_SORTORDER");
          iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", "1");
          gtk_column_view_sort_by_column(GTK_COLUMN_VIEW(gtk_data->column_view), prev, prev_order);
          iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", NULL);
        }
      }
      else
      {
        GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));

        iupAttribSet(ih, "_IUP_GTK4_SORTCOL", (char*)primary_column);
        iupAttribSetInt(ih, "_IUP_GTK4_SORTORDER", (int)gtk_column_view_sorter_get_primary_sort_order(view_sorter));

        if (!gtk_data->is_virtual)
        {
          gtk_data->sort_display_only = 1;
          iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", "1");
          gtk_sorter_changed(sorter, GTK_SORTER_CHANGE_DIFFERENT);
          iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", NULL);
          gtk4TableSortStore(ih, (int)i, gtk_column_view_sorter_get_primary_sort_order(view_sorter) == GTK_SORT_ASCENDING);
        }

        if (vadj)
        {
          gtk_data->saved_scroll = gtk_adjustment_get_value(vadj);
          gtk_widget_add_tick_callback(gtk_data->column_view, gtk4TableReanchor, gtk_data, NULL);
        }
      }
      g_object_unref(column);
      break;
    }
    if (column)
      g_object_unref(column);
  }
}

/* ========================================================================= */
/* Driver Functions - Widget Lifecycle                                      */
/* ========================================================================= */

static void gtk4TableLayoutUpdateMethod(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkWidget* widget = gtk_data->scrolled_win;

  GtkWidget* parent = gtk_widget_get_parent(widget);
  if (parent)
    iupgtk4NativeContainerSetBounds(parent, widget, ih->x, ih->y, ih->currentwidth, ih->currentheight);
}

static void gtk4TableResetFactories(Igtk4TableData* gtk_data)
{
  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  guint n_columns = g_list_model_get_n_items(columns);

  for (guint i = 0; i < n_columns; i++)
  {
    GtkColumnViewColumn* column = g_list_model_get_item(columns, i);
    if (column)
    {
      GtkListItemFactory* factory = gtk_column_view_column_get_factory(column);
      if (factory)
      {
        g_object_ref(factory);
        gtk_column_view_column_set_factory(column, NULL);
        gtk_column_view_column_set_factory(column, factory);
        g_object_unref(factory);
      }
      g_object_unref(column);
    }
  }
}

static void gtk4TableMoveColumn(Ihandle* ih, int from_col, int to_col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkColumnView* column_view = GTK_COLUMN_VIEW(gtk_data->column_view);
  GListModel* columns = gtk_column_view_get_columns(column_view);
  GtkColumnViewColumn* sort_col = (GtkColumnViewColumn*)iupAttribGet(ih, "_IUP_GTK4_SORTCOL");
  int num_col = ih->data->num_col;
  char** titles = (char**)calloc(num_col, sizeof(char*));
  int* widths = (int*)calloc(num_col, sizeof(int));
  int sort_pos = 0;
  int c;

  for (c = 0; c < num_col; c++)
  {
    GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, c));
    titles[c] = g_strdup(gtk_column_view_column_get_title(column));
    widths[c] = gtk_column_view_column_get_fixed_width(column);
    if (column == sort_col)
      sort_pos = c + 1;
    g_object_unref(column);
  }

  if (!gtk_data->is_virtual && gtk_data->model)
  {
    guint n = g_list_model_get_n_items(gtk_data->model);
    guint i;
    for (i = 0; i < n; i++)
    {
      IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, i));
      int cols = row->num_cols < num_col ? row->num_cols : num_col;
      gchar** values = g_new0(gchar*, cols);
      GdkPaintable** images = row->images ? g_new0(GdkPaintable*, cols) : NULL;

      for (c = 0; c < cols; c++)
      {
        int nc = iupTableMoveColPos(c + 1, from_col, to_col) - 1;
        if (nc >= cols)
          nc = c;
        values[nc] = row->values[c];
        if (images)
          images[nc] = row->images[c];
      }
      for (c = 0; c < cols; c++)
      {
        row->values[c] = values[c];
        if (images)
          row->images[c] = images[c];
      }

      g_free(values);
      g_free(images);
      g_object_unref(row);
    }
  }

  iupTableMoveColAttribs(ih, from_col, to_col);

  for (c = 0; c < num_col; c++)
  {
    GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, iupTableMoveColPos(c + 1, from_col, to_col) - 1));
    gtk_column_view_column_set_title(column, titles[c]);
    gtk_column_view_column_set_fixed_width(column, widths[c]);
    g_object_unref(column);
    g_free(titles[c]);
  }
  free(titles);
  free(widths);

  if (sort_pos > 0)
  {
    GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, iupTableMoveColPos(sort_pos, from_col, to_col) - 1));
    iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", "1");
    gtk_column_view_sort_by_column(column_view, column, (GtkSortType)iupAttribGetInt(ih, "_IUP_GTK4_SORTORDER"));
    iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", NULL);
    iupAttribSet(ih, "_IUP_GTK4_SORTCOL", (char*)column);
    g_object_unref(column);
  }

  if (gtk_data->current_col > 0)
    gtk_data->current_col = iupTableMoveColPos(gtk_data->current_col, from_col, to_col);

  gtk4TableResetFactories(gtk_data);
}

static gboolean gtk4TableReorderIdle(gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  Igtk4TableData* gtk_data;
  GListModel* columns;
  GtkColumnViewColumn* column;
  int from, to, ret;
  IFnii cb;

  if (!iupObjectCheck(ih) || !ih->handle)
    return G_SOURCE_REMOVE;

  gtk_data = IGTK4_TABLE_DATA(ih);
  from = iupAttribGetInt(ih, "_IUPTABLE_REORDER_OLD");
  to = iupAttribGetInt(ih, "_IUPTABLE_REORDER_NEW");
  iupAttribSet(ih, "_IUPTABLE_REORDER_OLD", NULL);
  iupAttribSet(ih, "_IUPTABLE_REORDER_NEW", NULL);
  if (from < 1 || to < 1 || from == to)
    return G_SOURCE_REMOVE;

  columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, to - 1));
  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", "1");
  gtk_column_view_insert_column(GTK_COLUMN_VIEW(gtk_data->column_view), from - 1, column);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", NULL);
  g_object_unref(column);

  cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
  ret = cb ? cb(ih, from, to) : IUP_DEFAULT;
  if (ret != IUP_IGNORE)
    gtk4TableMoveColumn(ih, from, to);
  if (ret == IUP_CLOSE)
    IupExitLoop();

  return G_SOURCE_REMOVE;
}

static void gtk4TableColumnsChanged(GListModel* model, guint position, guint removed, guint added, Ihandle* ih)
{
  (void)model;

  if (!ih->data->allow_reorder)
    return;

  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED"))
    return;

  if (removed == 1 && added == 0)
  {
    iupAttribSetInt(ih, "_IUPTABLE_REORDER_FROM", (int)position + 1);
  }
  else if (removed == 0 && added == 1)
  {
    const char* from_str = iupAttribGet(ih, "_IUPTABLE_REORDER_FROM");
    if (from_str)
    {
      int from = iupAttribGetInt(ih, "_IUPTABLE_REORDER_FROM");
      int to = (int)position + 1;
      iupAttribSet(ih, "_IUPTABLE_REORDER_FROM", NULL);

      if (from != to)
      {
        iupAttribSetInt(ih, "_IUPTABLE_REORDER_OLD", from);
        iupAttribSetInt(ih, "_IUPTABLE_REORDER_NEW", to);
        g_idle_add(gtk4TableReorderIdle, ih);
      }
    }
  }
  else
  {
    iupAttribSet(ih, "_IUPTABLE_REORDER_FROM", NULL);
  }
}

static void gtk4TableFocusEnter(GtkEventControllerFocus* controller, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  (void)controller;
  gtk_data->has_focus = 1;
  if (gtk_data->current_row >= 1)
    gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
  if (iupObjectCheck(ih) && iupdrvIsActive(ih))
    iupCallGetFocusCb(ih);
}

static void gtk4TableFocusLeave(GtkEventControllerFocus* controller, Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  (void)controller;
  gtk_data->has_focus = 0;
  if (gtk_data->current_row >= 1)
    gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
  if (iupObjectCheck(ih))
    iupCallKillFocusCb(ih);
}

static void gtk4TableCreateColumns(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  for (int col = 0; col < ih->data->num_col; col++)
  {
    IupCellFactoryData* factory_data = g_new0(IupCellFactoryData, 1);
    factory_data->ih = ih;
    factory_data->col_index = col;

    GtkListItemFactory* factory = gtk_signal_list_item_factory_new();
    g_object_set_data_full(G_OBJECT(factory), "iup-factory-data", factory_data, g_free);
    g_signal_connect(factory, "setup", G_CALLBACK(cell_factory_setup), factory_data);
    g_signal_connect(factory, "bind", G_CALLBACK(cell_factory_bind), factory_data);
    g_signal_connect(factory, "unbind", G_CALLBACK(cell_factory_unbind), factory_data);
    g_signal_connect(factory, "teardown", G_CALLBACK(cell_factory_teardown), factory_data);

    GtkColumnViewColumn* column = gtk_column_view_column_new("", factory);
    gtk_column_view_column_set_resizable(column, ih->data->user_resize);

    char name[50];
    snprintf(name, sizeof(name), "RASTERWIDTH%d", col + 1);
    char* width_str = iupAttribGet(ih, name);
    if (!width_str)
    {
      snprintf(name, sizeof(name), "WIDTH%d", col + 1);
      width_str = iupAttribGet(ih, name);
    }

    int col_width = 0;
    int has_explicit_width = (width_str && iupStrToInt(width_str, &col_width) && col_width > 0);

    if (col == ih->data->num_col - 1)
    {
      if (has_explicit_width)
      {
        gtk_column_view_column_set_fixed_width(column, col_width);
        gtk_column_view_column_set_expand(column, FALSE);
      }
      else if (ih->data->stretch_last)
      {
        gtk_column_view_column_set_expand(column, TRUE);
      }
      else
      {
        gtk_column_view_column_set_expand(column, FALSE);
      }
    }
    else
    {
      if (has_explicit_width)
      {
        gtk_column_view_column_set_fixed_width(column, col_width);
      }
      gtk_column_view_column_set_expand(column, FALSE);
    }

    if (ih->data->sortable)
    {
      if (gtk_data->is_virtual)
      {
        /* This makes header clickable but doesn't fetch items */
        GtkCustomSorter* sorter = gtk_custom_sorter_new(NULL, NULL, NULL);
        g_object_set_data_full(G_OBJECT(column), "iup-sorter", g_object_ref(sorter), g_object_unref);

        gtk_column_view_column_set_sorter(column, GTK_SORTER(sorter));

        g_object_unref(sorter);
      }
      else
      {
        IupSortData* sort_data = g_new0(IupSortData, 1);
        sort_data->ih = ih;
        sort_data->col = col;

        GtkCustomSorter* sorter = gtk_custom_sorter_new(table_sort_func, sort_data, g_free);
        g_object_set_data_full(G_OBJECT(column), "iup-sorter", g_object_ref(sorter), g_object_unref);

        gtk_column_view_column_set_sorter(column, GTK_SORTER(sorter));

        g_object_unref(sorter);
      }
    }

    gtk_column_view_append_column(GTK_COLUMN_VIEW(gtk_data->column_view), column);
    g_object_unref(column);
    gtk_data->num_columns++;
  }

  /* GTK4 needs at least one expanding column or scrollbar calculations fail */
  int last_col_has_width = 0;
  {
    char name[50];
    snprintf(name, sizeof(name), "RASTERWIDTH%d", ih->data->num_col);
    char* width_str = iupAttribGet(ih, name);
    if (!width_str)
    {
      snprintf(name, sizeof(name), "WIDTH%d", ih->data->num_col);
      width_str = iupAttribGet(ih, name);
    }
    int col_width = 0;
    last_col_has_width = (width_str && iupStrToInt(width_str, &col_width) && col_width > 0);
  }

  if (!ih->data->stretch_last || last_col_has_width)
  {
    GtkColumnViewColumn* dummy_column = gtk_column_view_column_new("", NULL);
    gtk_column_view_column_set_expand(dummy_column, TRUE);
    gtk_column_view_column_set_resizable(dummy_column, FALSE);
    gtk_column_view_append_column(GTK_COLUMN_VIEW(gtk_data->column_view), dummy_column);
    g_object_unref(dummy_column);
  }
}

static void gtk4TableRebuildColumns(Ihandle* ih, int old_num_col, int add_pos, int del_pos)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkColumnView* column_view = GTK_COLUMN_VIEW(gtk_data->column_view);
  GListModel* columns = gtk_column_view_get_columns(column_view);
  GtkColumnViewColumn* sort_col = (GtkColumnViewColumn*)iupAttribGet(ih, "_IUP_GTK4_SORTCOL");
  int num_col = ih->data->num_col;
  int* src = (int*)malloc(sizeof(int) * (num_col > 0 ? num_col : 1));
  char** titles = (char**)calloc(old_num_col > 0 ? old_num_col : 1, sizeof(char*));
  int* widths = (int*)calloc(old_num_col > 0 ? old_num_col : 1, sizeof(int));
  int sort_old = -1, c;
  guint n;

  for (c = 0; c < num_col; c++)
  {
    if (add_pos)
      src[c] = (c < add_pos - 1) ? c : ((c == add_pos - 1) ? -1 : c - 1);
    else if (del_pos)
      src[c] = (c < del_pos - 1) ? c : c + 1;
    else
      src[c] = (c < old_num_col) ? c : -1;
  }

  for (c = 0; c < old_num_col && c < (int)g_list_model_get_n_items(columns); c++)
  {
    GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, c));
    titles[c] = g_strdup(gtk_column_view_column_get_title(column));
    widths[c] = gtk_column_view_column_get_fixed_width(column);
    if (column == sort_col)
      sort_old = c;
    g_object_unref(column);
  }

  if (!gtk_data->is_virtual && gtk_data->model)
  {
    guint i, rows = g_list_model_get_n_items(gtk_data->model);
    for (i = 0; i < rows; i++)
    {
      IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, i));
      gchar** values = g_new0(gchar*, num_col > 0 ? num_col : 1);
      GdkPaintable** images = row->images ? g_new0(GdkPaintable*, num_col > 0 ? num_col : 1) : NULL;
      int* used = (int*)calloc(row->num_cols > 0 ? row->num_cols : 1, sizeof(int));

      for (c = 0; c < num_col; c++)
      {
        int o = src[c];
        if (o >= 0 && o < row->num_cols)
        {
          values[c] = row->values[o];
          if (images)
            images[c] = row->images[o];
          used[o] = 1;
        }
        else
          values[c] = g_strdup("");
      }

      for (c = 0; c < row->num_cols; c++)
      {
        if (!used[c])
        {
          g_free(row->values[c]);
          if (row->images && row->images[c])
            g_object_unref(row->images[c]);
        }
      }

      g_free(row->values);
      g_free(row->images);
      free(used);
      row->values = values;
      row->images = images;
      row->num_cols = num_col;
      row->update_count++;
      g_object_unref(row);
    }
  }
  else if (gtk_data->is_virtual && gtk_data->model)
    iup_table_virtual_model_refresh(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model));

  iupAttribSet(ih, "_IUP_GTK4_SORTCOL", NULL);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", "1");
  n = g_list_model_get_n_items(columns);
  while (n > 0)
  {
    GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, n - 1));
    gtk_column_view_remove_column(column_view, column);
    g_object_unref(column);
    n = g_list_model_get_n_items(columns);
  }
  gtk_data->num_columns = 0;
  gtk4TableCreateColumns(ih);
  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", NULL);

  for (c = 0; c < num_col; c++)
  {
    int o = src[c];
    if (o < 0)
      continue;
    iupdrvTableSetColTitle(ih, c + 1, titles[o]);
    if (widths[o] > 0)
    {
      GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, c));
      gtk_column_view_column_set_fixed_width(column, widths[o]);
      g_object_unref(column);
    }
    if (o == sort_old)
    {
      GtkColumnViewColumn* column = GTK_COLUMN_VIEW_COLUMN(g_list_model_get_item(columns, c));
      iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", "1");
      gtk_column_view_sort_by_column(column_view, column, (GtkSortType)iupAttribGetInt(ih, "_IUP_GTK4_SORTORDER"));
      iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", NULL);
      iupAttribSet(ih, "_IUP_GTK4_SORTCOL", (char*)column);
      g_object_unref(column);
    }
  }

  if (gtk_data->current_col > 0)
  {
    int cur = 0;
    for (c = 0; c < num_col; c++)
    {
      if (src[c] == gtk_data->current_col - 1)
        cur = c + 1;
    }
    if (!cur)
      cur = gtk_data->current_col < num_col ? gtk_data->current_col : num_col;
    gtk_data->current_col = cur;
  }

  for (c = 0; c < old_num_col; c++)
    g_free(titles[c]);
  free(titles);
  free(widths);
  free(src);
}

static void gtk4TableAdjustmentChanged(GtkAdjustment* adjustment, Ihandle* ih);

static void gtk4TableAdjustmentValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  (void)adjustment;
  iupTableNotifyScroll(ih);
}

static int gtk4TableMapMethod(Ihandle* ih)
{
  Igtk4TableData* gtk_data = (Igtk4TableData*)calloc(1, sizeof(Igtk4TableData));
  if (!gtk_data)
    return IUP_ERROR;
  ih->data->native_data = gtk_data;

  gtk_data->is_virtual = iupAttribGetBoolean(ih, "VIRTUALMODE");

  if (gtk_data->is_virtual)
  {
    IupTableVirtualModel* vmodel = iup_table_virtual_model_new(ih);
    gtk_data->model = G_LIST_MODEL(vmodel);
  }
  else
  {
    GListStore* store = g_list_store_new(IUP_TYPE_TABLE_ROW);
    gtk_data->model = G_LIST_MODEL(store);
  }

  gtk_data->column_view = gtk_column_view_new(NULL);

  gtk4TableCreateColumns(ih);

  GListModel* model_for_selection;

  if (gtk_data->is_virtual)
  {
    /* Sorters return EQUAL so no actual sorting happens */
    model_for_selection = gtk_data->model;

    if (ih->data->sortable)
    {
      GtkSorter* sorter = gtk_column_view_get_sorter(GTK_COLUMN_VIEW(gtk_data->column_view));
      g_signal_connect(G_OBJECT(sorter), "changed", G_CALLBACK(gtk4TableSorterChanged), ih);
    }
  }
  else
  {
    GtkSorter* sorter = gtk_column_view_get_sorter(GTK_COLUMN_VIEW(gtk_data->column_view));
    GtkSortListModel* sort_model = gtk_sort_list_model_new(gtk_data->model, g_object_ref(sorter));
    model_for_selection = G_LIST_MODEL(sort_model);

    if (ih->data->sortable)
    {
      g_signal_connect(G_OBJECT(sorter), "changed", G_CALLBACK(gtk4TableSorterChanged), ih);
    }
  }

  char* selmode = iupAttribGetStr(ih, "SELECTIONMODE");
  if (!selmode)
    selmode = "SINGLE";

  if (iupStrEqualNoCase(selmode, "NONE") || iupStrEqualNoCase(selmode, "CELLS"))
  {
    gtk_data->selection_model = GTK_SELECTION_MODEL(gtk_no_selection_new(model_for_selection));
  }
  else if (iupStrEqualNoCase(selmode, "MULTIPLE"))
  {
    gtk_data->selection_model = GTK_SELECTION_MODEL(gtk_multi_selection_new(model_for_selection));
  }
  else
  {
    GtkSingleSelection* single_sel = gtk_single_selection_new(model_for_selection);
    gtk_single_selection_set_autoselect(single_sel, FALSE);
    gtk_single_selection_set_can_unselect(single_sel, TRUE);
    gtk_data->selection_model = GTK_SELECTION_MODEL(single_sel);
  }

  gtk_column_view_set_model(GTK_COLUMN_VIEW(gtk_data->column_view), gtk_data->selection_model);

  if (GTK_IS_SINGLE_SELECTION(gtk_data->selection_model))
  {
    gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(gtk_data->selection_model), GTK_INVALID_LIST_POSITION);
  }
  else if (GTK_IS_MULTI_SELECTION(gtk_data->selection_model))
  {
    gtk_selection_model_unselect_all(gtk_data->selection_model);
  }

  static GtkCssProvider* table_css_provider = NULL;
  if (!table_css_provider)
  {
    table_css_provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(table_css_provider,
      ".iup-table-cell-box {\n"
      "  padding: 0;\n"
      "  margin: 0;\n"
      "}\n"
      ".iup-table-cell-box > label,\n"
      ".iup-table-cell-box > editablelabel {\n"
      "  padding: 6px;\n"
      "}\n"
      "columnview row > cell {\n"
      "  padding: 0;\n"
      "}\n"
      ".iup-table-focus-rect {\n"
      "  outline: 1px dashed rgba(50,50,50,0.8);\n"
      "  outline-offset: -2px;\n"
      "}\n"
      ".iup-table-focus-rect-unfocused {\n"
      "  outline: 1px dashed rgba(150,150,150,0.5);\n"
      "  outline-offset: -2px;\n"
      "}\n"
      ".iup-table-drop-above {\n"
      "  box-shadow: inset 0 2px 0 0 rgb(53,132,228);\n"
      "}\n"
      ".iup-table-drop-below {\n"
      "  box-shadow: inset 0 -2px 0 0 rgb(53,132,228);\n"
      "}\n");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(table_css_provider), GTK_STYLE_PROVIDER_PRIORITY_USER);
  }


  gtk_data->scrolled_win = gtk_scrolled_window_new();
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win), gtk_data->column_view);
  g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "value-changed", G_CALLBACK(gtk4TableAdjustmentValueChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "value-changed", G_CALLBACK(gtk4TableAdjustmentValueChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "changed", G_CALLBACK(gtk4TableAdjustmentChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "changed", G_CALLBACK(gtk4TableAdjustmentChanged), ih);

  ih->handle = gtk_data->column_view;
  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)gtk_data->scrolled_win);

  g_signal_connect(gtk_data->selection_model, "selection-changed", G_CALLBACK(on_selection_changed), ih);

  {
    GListModel* columns_model = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
    g_signal_connect(columns_model, "items-changed", G_CALLBACK(gtk4TableColumnsChanged), ih);
  }

  gtk_data->click_controller = GTK_EVENT_CONTROLLER(gtk_gesture_click_new());
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gtk_data->click_controller), 0);
  gtk_widget_add_controller(gtk_data->column_view, gtk_data->click_controller);
  g_signal_connect(gtk_data->click_controller, "pressed", G_CALLBACK(on_click), ih);

  {
    GtkGesture* click_capture = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_capture), 0);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click_capture), GTK_PHASE_CAPTURE);
    gtk_widget_add_controller(gtk_data->column_view, GTK_EVENT_CONTROLLER(click_capture));
    g_signal_connect(click_capture, "pressed", G_CALLBACK(on_click_capture), ih);
  }

  {
    GtkGesture* drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    gtk_widget_add_controller(gtk_data->column_view, GTK_EVENT_CONTROLLER(drag));
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), ih);
  }

  gtk_data->key_controller = gtk_event_controller_key_new();
  gtk_event_controller_set_propagation_phase(gtk_data->key_controller, GTK_PHASE_CAPTURE);
  gtk_widget_add_controller(gtk_data->column_view, gtk_data->key_controller);
  g_signal_connect(gtk_data->key_controller, "key-pressed", G_CALLBACK(on_key_pressed), ih);

  gtk_data->focus_controller = gtk_event_controller_focus_new();
  gtk_widget_add_controller(gtk_data->column_view, gtk_data->focus_controller);
  g_signal_connect(gtk_data->focus_controller, "enter", G_CALLBACK(gtk4TableFocusEnter), ih);
  g_signal_connect(gtk_data->focus_controller, "leave", G_CALLBACK(gtk4TableFocusLeave), ih);

  for (int col = 1; col <= ih->data->num_col; col++)
  {
    char name[50];
    snprintf(name, sizeof(name), "TITLE%d", col);
    char* title = iupAttribGet(ih, name);
    if (title)
      iupdrvTableSetColTitle(ih, col, title);
  }

  if (!gtk_data->is_virtual && ih->data->num_lin > 0 && ih->data->num_col > 0)
  {
    GListStore* store = G_LIST_STORE(gtk_data->model);
    gpointer* rows = g_new(gpointer, ih->data->num_lin);

    for (int lin = 1; lin <= ih->data->num_lin; lin++)
    {
      IupTableRow* row = iup_table_row_new(ih->data->num_col, lin);

      for (int col = 1; col <= ih->data->num_col; col++)
      {
        char* value = iupAttribGetId2(ih, "", lin, col);
        if (value && *value)
        {
          g_free(row->values[col - 1]);
          row->values[col - 1] = g_strdup(value);
        }
      }

      rows[lin - 1] = row;
    }

    g_list_store_splice(store, 0, 0, rows, ih->data->num_lin);

    for (int lin = 0; lin < ih->data->num_lin; lin++)
      g_object_unref(rows[lin]);
    g_free(rows);
  }

  iupgtk4AddToParent(ih);

  iupdrvTableSetShowGrid(ih, iupAttribGetBoolean(ih, "SHOWGRID"));

  return IUP_NOERROR;
}

static void gtk4TableUnMapMethod(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (gtk_data)
  {
    g_object_set_data(G_OBJECT(gtk_data->column_view), "_IUPGTK4_TABLE", NULL);
    if (gtk_data->focus_controller)
      g_signal_handlers_disconnect_by_data(gtk_data->focus_controller, ih);
    if (gtk_data->key_controller)
      g_signal_handlers_disconnect_by_data(gtk_data->key_controller, ih);
    if (gtk_data->click_controller)
      g_signal_handlers_disconnect_by_data(gtk_data->click_controller, ih);
    if (gtk_data->selection_model)
    {
      g_signal_handlers_disconnect_by_data(gtk_data->selection_model, ih);
      g_object_unref(gtk_data->selection_model);
    }

    free(gtk_data);
    ih->data->native_data = NULL;
  }

  iupdrvBaseUnMapMethod(ih);
}

/* ========================================================================= */
/* Driver Functions - Table Structure                                       */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  int old_num_col = ih->data->num_col;

  if (num_col < 0)
    num_col = 0;

  if (num_col == old_num_col)
    return;

  ih->data->num_col = num_col;
  if (IGTK4_TABLE_DATA(ih))
    gtk4TableRebuildColumns(ih, old_num_col, 0, 0);
}

static int gtk4TableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

static void gtk4TableClockLayout(GdkFrameClock* clock, GtkWidget* column_view)
{
  Ihandle* ih = (Ihandle*)g_object_get_data(G_OBJECT(column_view), "_IUPGTK4_TABLE");
  Igtk4TableData* gtk_data;

  if (!iupObjectCheck(ih) || !IGTK4_TABLE_DATA(ih))
    return;

  gtk_data = IGTK4_TABLE_DATA(ih);
  g_signal_handler_disconnect(clock, gtk_data->layout_handler);
  gtk_data->layout_handler = 0;
  gtk4TableAdjustmentChanged(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), ih);
}

static void gtk4TableItemsChanging(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GdkFrameClock* clock;

  if (gtk_data->layout_handler || !gtk_widget_get_mapped(gtk_data->column_view))
    return;

  clock = gtk_widget_get_frame_clock(gtk_data->column_view);
  if (!clock)
    return;

  g_object_set_data(G_OBJECT(gtk_data->column_view), "_IUPGTK4_TABLE", ih);
  gtk_data->laid_items = g_list_model_get_n_items(G_LIST_MODEL(gtk_data->selection_model));
  gtk_data->layout_handler = g_signal_connect_object(clock, "layout", G_CALLBACK(gtk4TableClockLayout), gtk_data->column_view, G_CONNECT_AFTER);
  gdk_frame_clock_request_phase(clock, GDK_FRAME_CLOCK_PHASE_LAYOUT);
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  int old_row;

  if (!gtk_data)
    return;

  if (num_lin < 0)
    num_lin = 0;

  gtk4TableItemsChanging(ih);

  if (gtk_data->is_virtual)
  {
    /* the model reports num_lin, so read it before assigning */
    guint old_count = g_list_model_get_n_items(gtk_data->model);
    ih->data->num_lin = num_lin;

    if ((guint)num_lin > old_count)
      g_list_model_items_changed(gtk_data->model, old_count, 0, (guint)num_lin - old_count);
    else if ((guint)num_lin < old_count)
    {
      iup_table_virtual_model_truncate(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model), num_lin);
      g_list_model_items_changed(gtk_data->model, (guint)num_lin, old_count - (guint)num_lin, 0);
    }
    old_row = gtk_data->current_row;
    gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, num_lin + 1, 0, num_lin);
    if (gtk_data->current_row >= 1)
      gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
    if (gtk_data->current_row != old_row)
      gtk4TableSyncCursor(gtk_data);
    return;
  }

  ih->data->num_lin = num_lin;

  GListStore* store = G_LIST_STORE(gtk_data->model);
  guint current_rows = g_list_model_get_n_items(gtk_data->model);

  if (num_lin > (int)current_rows)
  {
    guint n = (guint)num_lin - current_rows;
    gpointer* rows = g_new(gpointer, n);

    for (guint i = 0; i < n; i++)
      rows[i] = iup_table_row_new(ih->data->num_col, (gint)(current_rows + i) + 1);

    g_list_store_splice(store, current_rows, 0, rows, n);

    for (guint i = 0; i < n; i++)
      g_object_unref(rows[i]);
    g_free(rows);
  }
  else if (num_lin < (int)current_rows)
  {
    g_list_store_splice(store, num_lin, current_rows - num_lin, NULL, 0);
  }

  old_row = gtk_data->current_row;
  gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, num_lin + 1, 0, num_lin);
  if (gtk_data->current_row >= 1)
    gtk4TableNotifyRow(gtk_data, gtk_data->current_row);
  if (gtk_data->current_row != old_row)
    gtk4TableSyncCursor(gtk_data);
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  ih->data->num_col++;
  gtk4TableRebuildColumns(ih, ih->data->num_col - 1, pos, 0);
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  if (ih->data->num_col < 1)
    return;
  ih->data->num_col--;
  gtk4TableRebuildColumns(ih, ih->data->num_col + 1, 0, pos);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (!gtk_data)
    return;

  gtk4TableItemsChanging(ih);

  if (gtk_data->is_virtual)
  {
    ih->data->num_lin++;
    iup_table_virtual_model_shift(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model), pos, 1);
    g_list_model_items_changed(gtk_data->model, (guint)(pos - 1), 0, 1);
    gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, pos, 1, ih->data->num_lin);
    iup_table_virtual_model_refresh(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model));
    return;
  }

  GListStore* store = G_LIST_STORE(gtk_data->model);

  if (pos <= 0 || pos > ih->data->num_lin + 1)
    pos = ih->data->num_lin + 1;

  IupTableRow* row = iup_table_row_new(ih->data->num_col, pos);
  g_list_store_insert(store, pos - 1, row);
  g_object_unref(row);

  ih->data->num_lin++;
  gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, pos, 1, ih->data->num_lin);
  gtk4TableReindexRows(gtk_data);
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (!gtk_data)
    return;

  if (pos < 1 || pos > ih->data->num_lin)
    return;

  int focus_deleted = gtk_data->current_row == pos;

  gtk4TableItemsChanging(ih);

  if (gtk_data->is_virtual)
  {
    ih->data->num_lin--;
    iup_table_virtual_model_shift(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model), pos, -1);
    g_list_model_items_changed(gtk_data->model, (guint)(pos - 1), 1, 0);
    gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, pos, -1, ih->data->num_lin);
    iup_table_virtual_model_refresh(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model));
    if (focus_deleted)
      gtk4TableSyncCursor(gtk_data);
    return;
  }

  GListStore* store = G_LIST_STORE(gtk_data->model);
  g_list_store_remove(store, pos - 1);

  ih->data->num_lin--;
  gtk_data->current_row = gtk4TableFollowPos(gtk_data->current_row, pos, -1, ih->data->num_lin);
  gtk4TableReindexRows(gtk_data);
  if (focus_deleted)
    gtk4TableSyncCursor(gtk_data);
}

/* ========================================================================= */
/* Driver Functions - Cell Operations                                       */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
  {
    return;
  }

  if (!gtk_data || gtk_data->is_virtual)
  {
    return;
  }

  IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, lin - 1));

  if (row)
  {
    iup_table_row_set_value(row, col - 1, value);
    g_object_unref(row);
  }
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (!gtk_data || gtk_data->is_virtual)
    return NULL;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return NULL;

  IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, lin - 1));

  if (row)
  {
    char* value = iupStrReturnStr(row->values[col - 1]);
    g_object_unref(row);
    return value;
  }

  return NULL;
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  if (!gtk_data || gtk_data->is_virtual)
    return;

  IupTableRow* row = IUP_TABLE_ROW(g_list_model_get_item(gtk_data->model, lin - 1));
  if (row)
  {
    GdkPaintable* paintable = NULL;
    if (image)
      paintable = (GdkPaintable*)iupImageGetImage(image, ih, 0, NULL);

    iup_table_row_set_image(row, col - 1, paintable);
    g_object_unref(row);
  }
}

/* ========================================================================= */
/* Driver Functions - Column Operations                                     */
/* ========================================================================= */

static int gtk4TableCalculateColumnWidth(Ihandle* ih, int col_index)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  int max_width = 0;
  int max_rows_to_check = (ih->data->num_lin > 100) ? 100 : ih->data->num_lin;
  int iup_col = col_index + 1;
  int charheight = 0;
  int image_extra = 0;

  if (ih->data->show_image)
  {
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    image_extra = charheight + 4;
  }

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  GtkColumnViewColumn* column = g_list_model_get_item(columns, col_index);
  if (column)
  {
    const gchar* title = gtk_column_view_column_get_title(column);
    if (title && *title)
    {
      int title_width = iupdrvFontGetStringWidth(ih, (char*)title);
      title_width += 20;  /* Padding for sort indicator */
      if (title_width > max_width)
        max_width = title_width;
    }
    g_object_unref(column);
  }

  for (int lin = 1; lin <= max_rows_to_check; lin++)
  {
    int cell_width = 0;
    /* the core drops the cell attributes once it replays them, the model keeps them */
    char* cell_value = iupdrvTableGetCellValue(ih, lin, iup_col);
    if (!cell_value || !*cell_value)
      cell_value = iupAttribGetId2(ih, "", lin, iup_col);
    if (cell_value && *cell_value)
      cell_width = iupdrvFontGetStringWidth(ih, cell_value);
    cell_width += 16;  /* Add padding (8px left + 8px right) */

    if (ih->data->show_image)
    {
      char* image_name = iupAttribGetId2(ih, "IMAGE", lin, iup_col);
      if (!image_name)
        image_name = iupTableGetCellImageCb(ih, lin, iup_col);
      if (image_name)
        cell_width += image_extra;
    }

    if (cell_width > max_width)
      max_width = cell_width;
  }

  return max_width;
}

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return;

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  GtkColumnViewColumn* column = g_list_model_get_item(columns, col - 1);

  if (column)
  {
    gtk_column_view_column_set_title(column, title ? title : "");

    int col_index = col - 1;

    char width_name[50];
    snprintf(width_name, sizeof(width_name), "RASTERWIDTH%d", col);
    char* width_str = iupAttribGet(ih, width_name);
    if (!width_str)
    {
      snprintf(width_name, sizeof(width_name), "WIDTH%d", col);
      width_str = iupAttribGet(ih, width_name);
    }

    if (!width_str && (col_index < ih->data->num_col - 1 || !ih->data->stretch_last))
    {
      /* When using GtkSortListModel (normal mode sortable), don't set fixed width */
      Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
      if (!ih->data->sortable || gtk_data->is_virtual)
      {
        int calculated_width = gtk4TableCalculateColumnWidth(ih, col_index);
        gtk_column_view_column_set_fixed_width(column, calculated_width);
      }
    }

    g_object_unref(column);
  }
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return NULL;

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  GtkColumnViewColumn* column = g_list_model_get_item(columns, col - 1);

  if (column)
  {
    const gchar* title = gtk_column_view_column_get_title(column);
    g_object_unref(column);
    return iupStrReturnStr(title);
  }

  return NULL;
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GListModel* columns;
  GtkColumnViewColumn* column = NULL;

  if (!gtk_data || !gtk_data->column_view || col < 1 || col > ih->data->num_col)
    return;

  columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  if (sign != 0)
    column = (GtkColumnViewColumn*)g_list_model_get_item(columns, (guint)(col - 1));

  gtk_data->sort_display_only = 1;

  iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", "1");
  gtk_column_view_sort_by_column(GTK_COLUMN_VIEW(gtk_data->column_view), column,
                                 sign > 0 ? GTK_SORT_ASCENDING : GTK_SORT_DESCENDING);
  iupAttribSet(ih, "_IUP_GTK4_SORTBUSY", NULL);

  iupAttribSet(ih, "_IUP_GTK4_SORTCOL", (char*)column);
  iupAttribSetInt(ih, "_IUP_GTK4_SORTORDER", sign > 0 ? GTK_SORT_ASCENDING : GTK_SORT_DESCENDING);
  iupAttribSet(ih, "_IUP_GTK4_SORTSET", "1");

  if (column)
    g_object_unref(column);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GListModel* columns;
  GtkColumnViewColumn* current = (GtkColumnViewColumn*)iupAttribGet(ih, "_IUP_GTK4_SORTCOL");
  GtkColumnViewColumn* column;
  int sign = 0;

  if (!gtk_data || !gtk_data->column_view || !current || col < 1 || col > ih->data->num_col)
    return 0;

  columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  column = (GtkColumnViewColumn*)g_list_model_get_item(columns, (guint)(col - 1));

  if (column == current)
    sign = (iupAttribGetInt(ih, "_IUP_GTK4_SORTORDER") == GTK_SORT_ASCENDING) ? 1 : -1;

  if (column)
    g_object_unref(column);

  return sign;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return;

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  GtkColumnViewColumn* column = g_list_model_get_item(columns, col - 1);

  if (column)
  {
    gtk_column_view_column_set_fixed_width(column, width);
    gtk_column_view_column_set_resizable(column, ih->data->user_resize);
    g_object_unref(column);
  }
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return 0;

  GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
  GtkColumnViewColumn* column = g_list_model_get_item(columns, col - 1);

  if (column)
  {
    int width = gtk_column_view_column_get_fixed_width(column);
    g_object_unref(column);
    if (width > 0)
      return width;

    GtkWidget* header = gtk_widget_get_first_child(gtk_data->column_view);
    GtkWidget* row = header ? gtk_widget_get_first_child(gtk_widget_get_next_sibling(header)) : NULL;
    GtkWidget* parent = row && gtk_widget_get_first_child(row) ? row : header;
    GtkWidget* cell = parent ? gtk_widget_get_first_child(parent) : NULL;
    GtkWidget* next;
    graphene_rect_t bounds, next_bounds;

    for (int c = 1; cell && c < col; c++)
      cell = gtk_widget_get_next_sibling(cell);
    if (!cell || !gtk_widget_compute_bounds(cell, parent, &bounds))
      return 0;

    next = gtk_widget_get_next_sibling(cell);
    if (next && gtk_widget_compute_bounds(next, parent, &next_bounds) && next_bounds.origin.x > bounds.origin.x)
      return (int)(next_bounds.origin.x - bounds.origin.x);
    return (int)bounds.size.width;
  }

  return 0;
}

/* ========================================================================= */
/* Driver Functions - Selection                                             */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  {
    int old_row = gtk_data->current_row;
    guint pos = gtk4TableViewPos(gtk_data, lin);

    gtk_data->current_row = lin;
    gtk_data->current_col = col;

    if (pos != GTK_INVALID_LIST_POSITION && !iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE"))
      gtk_selection_model_select_item(gtk_data->selection_model, pos, TRUE);

    gtk4TableNotifyRow(gtk_data, old_row);
    if (lin != old_row)
      gtk4TableNotifyRow(gtk_data, lin);

    gtk4TableSyncCursor(gtk_data);
    iupdrvTableScrollToCell(ih, lin, col);
  }
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (!gtk_data)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  *lin = gtk_data->current_row;
  *col = gtk_data->current_col;
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  guint pos;

  if (!gtk_data || !gtk_data->selection_model)
    return 0;

  pos = gtk4TableViewPos(gtk_data, lin);
  if (pos == GTK_INVALID_LIST_POSITION)
    return 0;

  return gtk_selection_model_is_selected(gtk_data->selection_model, pos);
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  guint pos;

  if (!gtk_data || !gtk_data->selection_model)
    return;

  pos = gtk4TableViewPos(gtk_data, lin);
  if (pos == GTK_INVALID_LIST_POSITION)
    return;

  if (select)
    gtk_selection_model_select_item(gtk_data->selection_model, pos, FALSE);
  else
    gtk_selection_model_unselect_item(gtk_data->selection_model, pos);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkBitset* set;
  GtkBitsetIter iter;
  int* lins;
  guint pos;
  int i = 0;

  *count = 0;

  if (!gtk_data || !gtk_data->selection_model)
    return NULL;

  set = gtk_selection_model_get_selection(gtk_data->selection_model);
  if (gtk_bitset_is_empty(set))
  {
    gtk_bitset_unref(set);
    return NULL;
  }

  lins = (int*)malloc(sizeof(int) * gtk_bitset_get_size(set));

  if (gtk_bitset_iter_init_first(&iter, set, &pos))
  {
    do
    {
      int lin = gtk4TableLinFromViewPos(gtk_data, pos);
      if (lin > 0)
        lins[i++] = lin;
    } while (gtk_bitset_iter_next(&iter, &pos));
  }

  gtk_bitset_unref(set);

  *count = i;
  return lins;
}

/* ========================================================================= */
/* Driver Functions - Scrolling                                             */
/* ========================================================================= */

static double gtk4TableRowStep(Igtk4TableData* gtk_data, GtkAdjustment* vadj)
{
  guint n_items = gtk_data->layout_handler ? gtk_data->laid_items : g_list_model_get_n_items(G_LIST_MODEL(gtk_data->selection_model));
  double upper = gtk_adjustment_get_upper(vadj);
  if (n_items == 0 || upper <= 0)
    return 0;
  return upper / n_items;
}

static int gtk4TableColumnX(Ihandle* ih, int col)
{
  int x = 0, c;
  for (c = 1; c < col; c++)
  {
    int w = iupdrvTableGetColWidth(ih, c);
    if (w > 0)
      x += w;
  }
  return x;
}

static void gtk4TableScrollAdjustment(GtkAdjustment* adj, double pos, double size, int align)
{
  double value = gtk_adjustment_get_value(adj);
  double page = gtk_adjustment_get_page_size(adj);

  if (align || pos < value)
    gtk_adjustment_set_value(adj, pos);
  else if (pos + size > value + page)
    gtk_adjustment_set_value(adj, pos + size - page);
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  GtkAdjustment* hadj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  guint n_items = g_list_model_get_n_items(G_LIST_MODEL(gtk_data->selection_model));
  double step = gtk4TableRowStep(gtk_data, vadj);
  double hvalue = gtk_adjustment_get_value(hadj);
  guint pos;
  int c, x = 0;

  *lin = 0;
  *col = 0;
  if (n_items == 0 || step <= 0 || ih->data->num_col < 1)
    return;

  pos = (guint)(gtk_adjustment_get_value(vadj) / step);
  if (pos >= n_items)
    pos = n_items - 1;
  *lin = gtk4TableLinFromViewPos(gtk_data, pos);

  *col = ih->data->num_col;
  for (c = 1; c <= ih->data->num_col; c++)
  {
    x += iupdrvTableGetColWidth(ih, c);
    if (x > hvalue)
    {
      *col = c;
      break;
    }
  }
}

static void gtk4TableApplyOrigin(Ihandle* ih, int lin, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (lin > 0 && lin <= ih->data->num_lin)
  {
    GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
    guint pos = gtk4TableViewPos(gtk_data, lin);
    double step = gtk4TableRowStep(gtk_data, vadj);
    if (pos != GTK_INVALID_LIST_POSITION && step > 0)
      gtk4TableScrollAdjustment(vadj, pos * step, step, 1);
  }

  if (col > 0 && col <= ih->data->num_col)
    gtk4TableScrollAdjustment(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), gtk4TableColumnX(ih, col), iupdrvTableGetColWidth(ih, col), 1);
}

static void gtk4TableApplyShow(Ihandle* ih, int lin, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  GtkAdjustment* vadj;
  guint pos;
  double step;

  if (lin < 1 || lin > ih->data->num_lin)
    return;

  vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  pos = gtk4TableViewPos(gtk_data, lin);
  step = gtk4TableRowStep(gtk_data, vadj);
  if (pos != GTK_INVALID_LIST_POSITION && step > 0)
    gtk4TableScrollAdjustment(vadj, pos * step, step, 0);

  if (col >= 1 && col <= ih->data->num_col)
    gtk4TableScrollAdjustment(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), gtk4TableColumnX(ih, col), iupdrvTableGetColWidth(ih, col), 0);
}

static int gtk4TableLaidOut(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  return !gtk_data->layout_handler && gtk_adjustment_get_page_size(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win))) > 0;
}

static void gtk4TableDropPending(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPGTK4_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPGTK4_TABLE_ORIGIN", NULL);
  iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", NULL);
}

static void gtk4TableMarkPending(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  if (!gtk4TableLaidOut(ih))
  {
    iupAttribSetStrf(ih, "_IUPGTK4_TABLE_SHOW", "%d:%d", lin, col);
    gtk4TableMarkPending(ih);
    return;
  }
  gtk4TableDropPending(ih);
  gtk4TableApplyShow(ih, lin, col);
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  if (!gtk4TableLaidOut(ih))
  {
    int old_lin = 0, old_col = 0;
    iupStrToIntInt(iupAttribGet(ih, "_IUPGTK4_TABLE_ORIGIN"), &old_lin, &old_col, ':');
    iupAttribSetStrf(ih, "_IUPGTK4_TABLE_ORIGIN", "%d:%d", lin ? lin : old_lin, col ? col : old_col);
    gtk4TableMarkPending(ih);
    return;
  }
  gtk4TableDropPending(ih);
  gtk4TableApplyOrigin(ih, lin, col);
}

static gboolean gtk4TableApplyPending(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  int lin, col;

  if (!iupObjectCheck(ih))
    return G_SOURCE_REMOVE;

  iupAttribSet(ih, "_IUPGTK4_TABLE_PENDING_IDLE", NULL);

  if (iupStrToIntInt(iupAttribGet(ih, "_IUPGTK4_TABLE_SHOW"), &lin, &col, ':') == 2)
    gtk4TableApplyShow(ih, lin, col);
  if (iupStrToIntInt(iupAttribGet(ih, "_IUPGTK4_TABLE_ORIGIN"), &lin, &col, ':') == 2)
    gtk4TableApplyOrigin(ih, lin, col);
  iupAttribSet(ih, "_IUPGTK4_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPGTK4_TABLE_ORIGIN", NULL);

  if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
  return G_SOURCE_REMOVE;
}

static void gtk4TableAdjustmentChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  (void)adjustment;

  if (!gtk4TableLaidOut(ih) || iupAttribGet(ih, "_IUPGTK4_TABLE_PENDING_IDLE") ||
      (!iupAttribGet(ih, "_IUPGTK4_TABLE_SHOW") && !iupAttribGet(ih, "_IUPGTK4_TABLE_ORIGIN")))
    return;

  iupAttribSet(ih, "_IUPGTK4_TABLE_PENDING_IDLE", "1");
  g_idle_add_full(G_PRIORITY_LOW, gtk4TableApplyPending, ih, NULL);
}

/* ========================================================================= */
/* Driver Functions - Display                                               */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (gtk_data->is_virtual)
    iup_table_virtual_model_refresh(IUP_TABLE_VIRTUAL_MODEL(gtk_data->model));
  else
    gtk4TableResetFactories(gtk_data);
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  (void)col;

  if (!gtk_data || !gtk_data->model)
    return;

  if (lin > 0)
    gtk4TableNotifyRow(gtk_data, lin);
  else if (gtk_data->is_virtual)
    iupdrvTableRedraw(ih);
  else
  {
    int i;
    for (i = 1; i <= ih->data->num_lin; i++)
      gtk4TableNotifyRow(gtk_data, i);
  }
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  gtk_column_view_set_show_column_separators(GTK_COLUMN_VIEW(gtk_data->column_view), show);
  gtk_column_view_set_show_row_separators(GTK_COLUMN_VIEW(gtk_data->column_view), show);
}

static int gtk4_table_row_height = -1;
static int gtk4_table_header_height = -1;

static void gtk4TableMeasureRowMetrics(Ihandle* ih)
{
  if (gtk4_table_row_height >= 0)
    return;

  GtkWidget* temp_window = gtk_window_new();

  GtkWidget* temp_label = gtk_label_new("Wg");

  GtkWidget* temp_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_box_append(GTK_BOX(temp_box), temp_label);

  gtk_window_set_child(GTK_WINDOW(temp_window), temp_box);

  gtk_widget_realize(temp_window);

  int min_h, nat_h;
  gtk_widget_measure(temp_box, GTK_ORIENTATION_VERTICAL, -1, &min_h, &nat_h, NULL, NULL);

  /* GtkColumnView adds padding around each row */
  gtk4_table_row_height = nat_h + 6;

  GtkWidget* temp_header_label = gtk_label_new("Header");
  GtkWidget* temp_header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_box_append(GTK_BOX(temp_header_box), temp_header_label);

  int header_min, header_nat;
  gtk_widget_measure(temp_header_label, GTK_ORIENTATION_VERTICAL, -1, &header_min, &header_nat, NULL, NULL);
  gtk4_table_header_height = header_nat + 10;

  /* Clean up */
  gtk_window_destroy(GTK_WINDOW(temp_window));

  (void)ih;
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);

  if (gtk_data && gtk_data->column_view && ih->data->num_lin > 0)
  {
    GtkSelectionModel* model = gtk_column_view_get_model(GTK_COLUMN_VIEW(gtk_data->column_view));
    if (model)
    {
      GListModel* list_model = G_LIST_MODEL(model);
      guint n_items = g_list_model_get_n_items(list_model);
      if (n_items > 0)
      {
        int min_h, nat_h;
        gtk_widget_measure(gtk_data->column_view, GTK_ORIENTATION_VERTICAL, -1, &min_h, &nat_h, NULL, NULL);

        gtk4TableMeasureRowMetrics(ih);
        int content_height = nat_h - gtk4_table_header_height;
        if (content_height > 0 && n_items > 0)
        {
          int measured_row = content_height / n_items;
          if (measured_row > 0)
            return measured_row;
        }
      }
    }
  }

  gtk4TableMeasureRowMetrics(ih);
  return gtk4_table_row_height;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  gtk4TableMeasureRowMetrics(ih);
  return gtk4_table_header_height;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  int sb_size = iupdrvGetScrollbarSize();

  *w += sb_size;

  /* GtkScrolledWindow frame border */
  *h += 2;
}

/* ========================================================================= */
/* Attribute Handlers                                                        */
/* ========================================================================= */

static int gtk4TableSetSortableAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
    ih->data->sortable = 0;

  if (ih->handle)
  {
    Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
    if (gtk_data && gtk_data->column_view)
    {
      GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
      guint n_columns = g_list_model_get_n_items(columns);

      for (guint i = 0; i < n_columns; i++)
      {
        GtkColumnViewColumn* column = g_list_model_get_item(columns, i);
        if (column)
        {
          if (ih->data->sortable)
          {
            GtkSorter* sorter = g_object_get_data(G_OBJECT(column), "iup-sorter");
            gtk_column_view_column_set_sorter(column, sorter);
          }
          else
          {
            gtk_column_view_column_set_sorter(column, NULL);
          }
          g_object_unref(column);
        }
      }

      if (!ih->data->sortable)
      {
        iupAttribSet(ih, "_IUP_GTK4_SORTCOL", NULL);
        iupAttribSet(ih, "_IUP_GTK4_SORTSET", NULL);
      }
    }
  }

  return 0;
}

static int gtk4TableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;

  Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
  if (gtk_data && gtk_data->column_view)
  {
    gtk_column_view_set_reorderable(GTK_COLUMN_VIEW(gtk_data->column_view), ih->data->allow_reorder);
  }

  return 0;
}

static int gtk4TableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;

  if (ih->handle)
  {
    Igtk4TableData* gtk_data = IGTK4_TABLE_DATA(ih);
    if (gtk_data && gtk_data->column_view)
    {
      GListModel* columns = gtk_column_view_get_columns(GTK_COLUMN_VIEW(gtk_data->column_view));
      guint n_columns = g_list_model_get_n_items(columns);

      for (guint i = 0; i < n_columns; i++)
      {
        GtkColumnViewColumn* column = g_list_model_get_item(columns, i);
        if (column)
        {
          gtk_column_view_column_set_resizable(column, ih->data->user_resize);
          g_object_unref(column);
        }
      }
    }
  }

  return 0;
}

/* ========================================================================= */
/* Driver Class Initialization                                              */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = gtk4TableMapMethod;
  ic->UnMap = gtk4TableUnMapMethod;
  ic->LayoutUpdate = gtk4TableLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "SIZE", NULL, NULL, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "FOCUSFEEDBACK", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", NULL, gtk4TableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", NULL, gtk4TableSetAllowReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", NULL, gtk4TableSetUserResizeAttrib);
}
