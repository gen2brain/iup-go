/** \file
 * \brief IupTable control - GTK driver (GTK2/GTK3)
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>
#if !GTK_CHECK_VERSION(3, 0, 0)
#include <gdk/gdkkeysyms.h>
#endif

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

#include "iupgtk_drv.h"
#include "iup_table.h"


/* ========================================================================= */
/* GTK-specific data structure                                              */
/* ========================================================================= */

typedef struct _IupGtkVirtualModel IupGtkVirtualModel;
typedef struct _IupGtkVirtualModelClass IupGtkVirtualModelClass;

struct _IupGtkVirtualModel
{
  GObject parent;
  Ihandle* ih;
  gint stamp;   /* Random integer to check whether an iter belongs to our model */
};

struct _IupGtkVirtualModelClass
{
  GObjectClass parent_class;
};

GType iup_gtk_virtual_model_get_type(void);
#define IUP_TYPE_GTK_VIRTUAL_MODEL (iup_gtk_virtual_model_get_type())
#define IUP_GTK_VIRTUAL_MODEL(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), IUP_TYPE_GTK_VIRTUAL_MODEL, IupGtkVirtualModel))

typedef struct _IgtkTableData
{
  GtkWidget* scrolled_win;
  GtkWidget* tree_view;
  GtkListStore* store;  /* Used in normal mode */
  IupGtkVirtualModel* virtual_model;  /* Used in VIRTUALMODE */
  GType* column_types;
  int is_virtual;

  /* Sorting state for virtual mode */
  int sort_column;      /* Currently sorted column (1-based, 0=none) */
  int sort_ascending;   /* Sort direction: 1=ascending, 0=descending */
} IgtkTableData;

#define IGTK_TABLE_DATA(ih) ((IgtkTableData*)((ih)->data->native_data))

static int gtkTableModelColCount(Ihandle* ih);
static int gtkTableTextModelCol(Ihandle* ih, int iup_col);
static int gtkTableImageModelCol(int iup_col);

/* ========================================================================= */
/* Custom Virtual Tree Model Implementation                                  */
/* ========================================================================= */

static void iup_gtk_virtual_model_tree_model_init(GtkTreeModelIface* iface);

G_DEFINE_TYPE_WITH_CODE(IupGtkVirtualModel, iup_gtk_virtual_model, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(GTK_TYPE_TREE_MODEL, iup_gtk_virtual_model_tree_model_init))

static void iup_gtk_virtual_model_init(IupGtkVirtualModel* model)
{
  model->stamp = g_random_int();
}

static void iup_gtk_virtual_model_class_init(IupGtkVirtualModelClass* klass)
{
}

/* GtkTreeModel interface implementation */

static GtkTreeModelFlags iup_gtk_virtual_model_get_flags(GtkTreeModel* tree_model)
{
  return GTK_TREE_MODEL_LIST_ONLY;  /* Flat list, no hierarchy */
}

static gint iup_gtk_virtual_model_get_n_columns(GtkTreeModel* tree_model)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);
  if (!model->ih) return 0;
  return gtkTableModelColCount(model->ih);
}

static GType iup_gtk_virtual_model_get_column_type(GtkTreeModel* tree_model, gint index)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);
  if (model->ih && model->ih->data->show_image && (index % 2 == 0))
    return GDK_TYPE_PIXBUF;
  return G_TYPE_STRING;
}

static gboolean iup_gtk_virtual_model_get_iter(GtkTreeModel* tree_model, GtkTreeIter* iter, GtkTreePath* path)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);
  gint* indices = gtk_tree_path_get_indices(path);
  gint depth = gtk_tree_path_get_depth(path);

  if (depth != 1)
    return FALSE;

  gint row = indices[0];
  if (row < 0 || row >= model->ih->data->num_lin)
    return FALSE;

  iter->stamp = model->stamp;
  iter->user_data = GINT_TO_POINTER(row);
  iter->user_data2 = NULL;
  iter->user_data3 = NULL;

  return TRUE;
}

static GtkTreePath* iup_gtk_virtual_model_get_path(GtkTreeModel* tree_model, GtkTreeIter* iter)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (iter->stamp != model->stamp)
    return NULL;

  gint row = GPOINTER_TO_INT(iter->user_data);
  return gtk_tree_path_new_from_indices(row, -1);
}

static void iup_gtk_virtual_model_get_value(GtkTreeModel* tree_model, GtkTreeIter* iter, gint column, GValue* value)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (iter->stamp != model->stamp)
    return;

  gint row = GPOINTER_TO_INT(iter->user_data);

  if (model->ih->data->show_image && (column % 2 == 0))
  {
    g_value_init(value, GDK_TYPE_PIXBUF);

    gint iup_col = column / 2;
    char* image_name = iupTableGetCellImageCb(model->ih, row + 1, iup_col + 1);
    if (image_name)
    {
      GdkPixbuf* pixbuf = (GdkPixbuf*)iupImageGetImage(image_name, model->ih, 0, NULL);
      if (pixbuf && model->ih->data->fit_image)
      {
        int charheight;
        iupdrvFontGetCharSize(model->ih, NULL, &charheight);
        GdkPixbuf* scaled = iupgtkPixbufFitHeight(pixbuf, charheight + 4);
        if (scaled)
        {
          g_value_take_object(value, scaled);
          return;
        }
      }
      g_value_set_object(value, pixbuf);
    }
    return;
  }

  g_value_init(value, G_TYPE_STRING);

  gint iup_col = model->ih->data->show_image ? (column / 2) : column;

  /* Query data via VALUE_CB (row and column are 1-based for IUP) */
  sIFnii value_cb = (sIFnii)IupGetCallback(model->ih, "VALUE_CB");
  if (value_cb)
  {
    char* cell_value = value_cb(model->ih, row + 1, iup_col + 1);
    if (cell_value)
    {
      g_value_set_string(value, cell_value);
      return;
    }
  }

  g_value_set_string(value, "");
}

static gboolean iup_gtk_virtual_model_iter_next(GtkTreeModel* tree_model, GtkTreeIter* iter)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (iter->stamp != model->stamp)
    return FALSE;

  gint row = GPOINTER_TO_INT(iter->user_data);
  row++;

  if (row >= model->ih->data->num_lin)
    return FALSE;

  iter->user_data = GINT_TO_POINTER(row);
  return TRUE;
}

static gboolean iup_gtk_virtual_model_iter_children(GtkTreeModel* tree_model, GtkTreeIter* iter, GtkTreeIter* parent)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (parent != NULL)
    return FALSE;

  if (model->ih->data->num_lin == 0)
    return FALSE;

  iter->stamp = model->stamp;
  iter->user_data = GINT_TO_POINTER(0);
  return TRUE;
}

static gboolean iup_gtk_virtual_model_iter_has_child(GtkTreeModel* tree_model, GtkTreeIter* iter)
{
  return FALSE;  /* Flat list has no children */
}

static gint iup_gtk_virtual_model_iter_n_children(GtkTreeModel* tree_model, GtkTreeIter* iter)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (iter == NULL)
    return model->ih->data->num_lin;

  return 0;
}

static gboolean iup_gtk_virtual_model_iter_nth_child(GtkTreeModel* tree_model, GtkTreeIter* iter, GtkTreeIter* parent, gint n)
{
  IupGtkVirtualModel* model = IUP_GTK_VIRTUAL_MODEL(tree_model);

  if (parent != NULL)
    return FALSE;

  if (n < 0 || n >= model->ih->data->num_lin)
    return FALSE;

  iter->stamp = model->stamp;
  iter->user_data = GINT_TO_POINTER(n);
  return TRUE;
}

static gboolean iup_gtk_virtual_model_iter_parent(GtkTreeModel* tree_model, GtkTreeIter* iter, GtkTreeIter* child)
{
  return FALSE;  /* Flat list has no parents */
}

static void iup_gtk_virtual_model_tree_model_init(GtkTreeModelIface* iface)
{
  iface->get_flags = iup_gtk_virtual_model_get_flags;
  iface->get_n_columns = iup_gtk_virtual_model_get_n_columns;
  iface->get_column_type = iup_gtk_virtual_model_get_column_type;
  iface->get_iter = iup_gtk_virtual_model_get_iter;
  iface->get_path = iup_gtk_virtual_model_get_path;
  iface->get_value = iup_gtk_virtual_model_get_value;
  iface->iter_next = iup_gtk_virtual_model_iter_next;
  iface->iter_children = iup_gtk_virtual_model_iter_children;
  iface->iter_has_child = iup_gtk_virtual_model_iter_has_child;
  iface->iter_n_children = iup_gtk_virtual_model_iter_n_children;
  iface->iter_nth_child = iup_gtk_virtual_model_iter_nth_child;
  iface->iter_parent = iup_gtk_virtual_model_iter_parent;
}

static IupGtkVirtualModel* iup_gtk_virtual_model_new(Ihandle* ih)
{
  IupGtkVirtualModel* model = g_object_new(IUP_TYPE_GTK_VIRTUAL_MODEL, NULL);
  model->ih = ih;
  return model;
}

/* ========================================================================= */
/* Utility Functions                                                         */
/* ========================================================================= */

static void gtkTableShowSortSign(Ihandle* ih, int col, int sign)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GList* columns, *l;
  int i = 1;

  if (!gtk_data || !gtk_data->tree_view)
    return;

  columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));

  for (l = columns; l != NULL; l = l->next, i++)
  {
    GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(l->data);

    if (i == col && sign != 0)
    {
      gtk_tree_view_column_set_sort_indicator(column, TRUE);
      gtk_tree_view_column_set_sort_order(column, sign > 0 ? GTK_SORT_ASCENDING : GTK_SORT_DESCENDING);
    }
    else
      gtk_tree_view_column_set_sort_indicator(column, FALSE);
  }

  g_list_free(columns);
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data)
    return;

  gtk_data->sort_column = sign ? col : 0;
  gtk_data->sort_ascending = (sign >= 0);

  gtkTableShowSortSign(ih, col, sign);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data || gtk_data->sort_column != col)
    return 0;

  return gtk_data->sort_ascending ? 1 : -1;
}

static void gtkTableColumnClicked(GtkTreeViewColumn* column, Ihandle* ih);

static int gtkTableModelColCount(Ihandle* ih)
{
  if (ih->data->show_image)
    return ih->data->num_col * 2;
  return ih->data->num_col;
}

static int gtkTableTextModelCol(Ihandle* ih, int iup_col)
{
  if (ih->data->show_image)
    return iup_col * 2 + 1;
  return iup_col;
}

static int gtkTableImageModelCol(int iup_col)
{
  return iup_col * 2;
}

static void gtkTableImageCellDataFunc(GtkTreeViewColumn* column, GtkCellRenderer* renderer, GtkTreeModel* model, GtkTreeIter* iter, gpointer data)
{
  GdkPixbuf* pixbuf = NULL;
  gtk_tree_model_get(model, iter, GPOINTER_TO_INT(data), &pixbuf, -1);
  iupgtkCellRendererSetPixbuf(renderer, pixbuf);
  if (pixbuf)
    g_object_unref(pixbuf);
  (void)column;
}

/* Sort rows in place; GtkListStore auto-sort reorders on every cell set, so setting cells by row index breaks. col_index is 1-based. */
static void gtkTableSortStore(Ihandle* ih, int col_index, int ascending)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  if (!gtk_data || !gtk_data->store)
    return;

  GtkTreeModel* model = GTK_TREE_MODEL(gtk_data->store);
  int n = gtk_tree_model_iter_n_children(model, NULL);
  if (n < 2)
    return;

  int text_col = gtkTableTextModelCol(ih, col_index - 1);

  char** values = (char**)malloc(sizeof(char*) * n);
  gint* order = (gint*)malloc(sizeof(gint) * n);

  int i;
  for (i = 0; i < n; i++)
  {
    GtkTreeIter iter;
    gchar* val = NULL;
    gtk_tree_model_iter_nth_child(model, &iter, NULL, i);
    gtk_tree_model_get(model, &iter, text_col, &val, -1);
    values[i] = val ? val : g_strdup("");
    order[i] = i;
  }

  /* Stable insertion sort of the index array (row counts here are small). */
  for (i = 1; i < n; i++)
  {
    gint cur = order[i];
    int j = i - 1;
    while (j >= 0)
    {
      int cmp = iupStrCompare(values[order[j]], values[cur], 0, 1);
      if (!ascending)
        cmp = -cmp;
      if (cmp <= 0)
        break;
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = cur;
  }

  gtk_list_store_reorder(gtk_data->store, order);

  for (i = 0; i < n; i++)
    order[i]++;
  iupTableSortLinAttribs(ih, order);
  gtk_widget_queue_draw(gtk_data->tree_view);

  for (i = 0; i < n; i++)
    g_free(values[i]);
  free(values);
  free(order);
}

/* ========================================================================= */
/* GTK Signal Callbacks                                                      */
/* ========================================================================= */

static void gtkTableEditorDeleteText(GtkEditable* editable, gint start, gint end, Ihandle* ih)
{
  gint sel_start, sel_end;
  GdkEvent* event;

  if (!gtk_editable_get_selection_bounds(editable, &sel_start, &sel_end) || sel_start != start || sel_end != end)
    return;

  event = gtk_get_current_event();
  if (event)
  {
    if (event->type == GDK_KEY_PRESS)
    {
      guint32 ch = gdk_keyval_to_unicode(event->key.keyval);
      if (ch >= 32 && ch != 127)
        g_object_set_data(G_OBJECT(editable), "_iup_edit_skip", GINT_TO_POINTER(1));
    }
    gdk_event_free(event);
  }
  (void)ih;
}

static void gtkTableEditorChanged(GtkEditable* editable, Ihandle* ih)
{
  IFniis cb = (IFniis)IupGetCallback(ih, "EDITCHANGED_CB");
  const char* text = gtk_entry_get_text(GTK_ENTRY(editable));
  const char* last = (const char*)g_object_get_data(G_OBJECT(editable), "_iup_edit_text");

  if (g_object_get_data(G_OBJECT(editable), "_iup_edit_skip"))
  {
    g_object_set_data(G_OBJECT(editable), "_iup_edit_skip", NULL);
    return;
  }

  if (cb && cb(ih, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(editable), "_iup_edit_lin")),
               GPOINTER_TO_INT(g_object_get_data(G_OBJECT(editable), "_iup_edit_col")), (char*)text) == IUP_IGNORE)
  {
    int pos = gtk_editable_get_position(editable);
    int added = (int)g_utf8_strlen(text, -1) - (last ? (int)g_utf8_strlen(last, -1) : 0);
    if (added > 0)
      pos -= added;
    g_signal_handlers_block_by_func(editable, G_CALLBACK(gtkTableEditorChanged), ih);
    gtk_entry_set_text(GTK_ENTRY(editable), last ? last : "");
    g_signal_handlers_unblock_by_func(editable, G_CALLBACK(gtkTableEditorChanged), ih);
    gtk_editable_set_position(editable, pos > 0 ? pos : 0);
    return;
  }

  g_object_set_data_full(G_OBJECT(editable), "_iup_edit_text", g_strdup(text), g_free);
}

static gboolean gtkTableEditorKeyPress(GtkWidget* widget, GdkEventKey* evt, gpointer user_data)
{
  (void)user_data;
  if (evt->keyval == GDK_KEY_Tab || evt->keyval == GDK_KEY_ISO_Left_Tab || evt->keyval == GDK_KEY_KP_Tab)
  {
    gtk_cell_editable_editing_done(GTK_CELL_EDITABLE(widget));
    gtk_cell_editable_remove_widget(GTK_CELL_EDITABLE(widget));
    return TRUE;
  }
  return FALSE;
}

static gboolean gtkTableCancelIgnoredEdit(gpointer data)
{
  GtkCellEditable* editable = GTK_CELL_EDITABLE(data);
  GtkCellRenderer* renderer = (GtkCellRenderer*)g_object_get_data(G_OBJECT(editable), "_iup_edit_renderer");
  if (gtk_widget_get_parent(GTK_WIDGET(editable)))
  {
    g_object_set(editable, "editing-canceled", TRUE, NULL);
    gtk_cell_editable_editing_done(editable);
    gtk_cell_editable_remove_widget(editable);
  }
  if (renderer)
    g_object_set_data(G_OBJECT(renderer), "_iup_edit_ignored", NULL);
  g_object_unref(editable);
  return FALSE;
}

static void gtkTableCellEditingStarted(GtkCellRenderer* renderer, GtkCellEditable* editable, gchar* path_string, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  GtkTreePath* path = gtk_tree_path_new_from_string(path_string);
  int* indices = gtk_tree_path_get_indices(path);
  int lin = indices[0] + 1;  /* 1-based */
  gtk_tree_path_free(path);

  GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
  int col = 0;
  GList* iter;
  for (iter = columns; iter != NULL; iter = g_list_next(iter))
  {
    GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(iter->data);
    GList* renderers = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
    if (renderers && renderers->data == renderer)
    {
      col = g_list_index(columns, column) + 1;  /* 1-based */
      g_list_free(renderers);
      break;
    }
    if (renderers)
      g_list_free(renderers);
  }
  g_list_free(columns);

  if (col < 1)
    return;

  IFnii editbegin_cb = (IFnii)IupGetCallback(ih, "EDITBEGIN_CB");
  if (editbegin_cb)
  {
    int ret = editbegin_cb(ih, lin, col);
    if (ret == IUP_IGNORE)
    {
      g_object_set_data(G_OBJECT(renderer), "_iup_edit_ignored", GINT_TO_POINTER(1));
      g_object_set_data(G_OBJECT(editable), "_iup_edit_renderer", renderer);
      g_idle_add_full(G_PRIORITY_HIGH_IDLE, gtkTableCancelIgnoredEdit, g_object_ref(editable), NULL);
      return;
    }
  }

  if (GTK_IS_ENTRY(editable))
  {
    g_object_set_data(G_OBJECT(editable), "_iup_edit_lin", GINT_TO_POINTER(lin));
    g_object_set_data(G_OBJECT(editable), "_iup_edit_col", GINT_TO_POINTER(col));
    g_object_set_data_full(G_OBJECT(editable), "_iup_edit_text", g_strdup(gtk_entry_get_text(GTK_ENTRY(editable))), g_free);
    g_signal_connect(G_OBJECT(editable), "delete-text", G_CALLBACK(gtkTableEditorDeleteText), ih);
    g_signal_connect(G_OBJECT(editable), "changed", G_CALLBACK(gtkTableEditorChanged), ih);
    g_signal_connect(G_OBJECT(editable), "key-press-event", G_CALLBACK(gtkTableEditorKeyPress), ih);
  }
}

static void gtkTableCellEditingCanceled(GtkCellRenderer* renderer, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (g_object_get_data(G_OBJECT(renderer), "_iup_edit_ignored"))
  {
    g_object_set_data(G_OBJECT(renderer), "_iup_edit_ignored", NULL);
    return;
  }

  GtkTreePath* path;
  GtkTreeViewColumn* column;
  gtk_tree_view_get_cursor(GTK_TREE_VIEW(gtk_data->tree_view), &path, &column);

  if (!path || !column)
  {
    if (path) gtk_tree_path_free(path);
    return;
  }

  int* indices = gtk_tree_path_get_indices(path);
  int lin = indices[0] + 1;  /* 1-based */

  GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
  int col = g_list_index(columns, column) + 1;  /* 1-based */
  g_list_free(columns);

  char* value = iupdrvTableGetCellValue(ih, lin, col);

  IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
  if (editend_cb)
  {
    editend_cb(ih, lin, col, value ? value : "", 0);  /* 0 = cancelled */
  }

  gtk_tree_path_free(path);
}

static void gtkTableCellEdited(GtkCellRendererText* renderer, gchar* path_string, gchar* new_text, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (g_object_get_data(G_OBJECT(renderer), "_iup_edit_ignored"))
    return;

  GtkTreePath* path = gtk_tree_path_new_from_string(path_string);
  int* indices = gtk_tree_path_get_indices(path);
  int lin = indices[0] + 1;  /* 1-based */
  gtk_tree_path_free(path);

  GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
  int col = 0;
  GList* iter;
  for (iter = columns; iter != NULL; iter = g_list_next(iter))
  {
    GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(iter->data);
    GList* renderers = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
    if (renderers && renderers->data == renderer)
    {
      col = g_list_index(columns, column) + 1;  /* 1-based */
      g_list_free(renderers);
      break;
    }
    if (renderers)
      g_list_free(renderers);
  }
  g_list_free(columns);

  if (col < 1)
    return;

  /* Get old value for comparison - must copy before it gets modified */
  char* old_text_ptr = iupdrvTableGetCellValue(ih, lin, col);
  char* old_text = old_text_ptr ? iupStrDup(old_text_ptr) : NULL;

  IFniisi editend_cb = (IFniisi)IupGetCallback(ih, "EDITEND_CB");
  if (editend_cb)
  {
    int ret = editend_cb(ih, lin, col, new_text, 1);  /* 1 = accepted */
    if (ret == IUP_IGNORE)
    {
      free(old_text);
      return;
    }
  }

  iupdrvTableSetCellValue(ih, lin, col, new_text);

  int text_changed = 0;
  if (!old_text && new_text && *new_text)
    text_changed = 1;
  else if (old_text && !new_text)
    text_changed = 1;
  else if (old_text && new_text && strcmp(old_text, new_text) != 0)
    text_changed = 1;

  if (text_changed)
  {
    IFnii vcb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
    if (vcb)
      vcb(ih, lin, col);
  }

  if (old_text)
    free(old_text);
}

static void gtkTableCursorChanged(GtkTreeView* tree_view, Ihandle* ih)
{
  GtkTreePath* path = NULL;
  GtkTreeViewColumn* column = NULL;
  gtk_tree_view_get_cursor(tree_view, &path, &column);

  GtkTreeViewColumn* dummy_column = (GtkTreeViewColumn*)iupAttribGet(ih, "_IUPGTK_DUMMY_COLUMN");
  if (dummy_column && column == dummy_column && path)
  {
    GtkTreeViewColumn* last_real_col = gtk_tree_view_get_column(tree_view, ih->data->num_col - 1);
    if (last_real_col)
    {
      gtk_tree_view_set_cursor(tree_view, path, last_real_col, FALSE);
    }
    gtk_tree_path_free(path);
    return;
  }

  IFnii cb = (IFnii)IupGetCallback(ih, "ENTERITEM_CB");
  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB") || iupAttribGet(ih, "_IUPGTK_TABLE_SETCURSOR"))
  {
    if (path)
      gtk_tree_path_free(path);
    return;
  }

  if (path && column)
  {
    gint* indices = gtk_tree_path_get_indices(path);
    int lin = indices[0] + 1;  /* Convert to 1-based */

    int col = 1;
    GList* columns = gtk_tree_view_get_columns(tree_view);
    for (GList* l = columns; l != NULL; l = l->next, col++)
    {
      if ((GtkTreeViewColumn*)l->data == column)
        break;
    }
    g_list_free(columns);

    iupTableCellsCollapse(ih);

    if (cb)
      cb(ih, lin, col);
  }

  if (path)
    gtk_tree_path_free(path);
}

static void gtkTableSetCursor(Ihandle* ih, GtkTreeView* tree_view, GtkTreePath* path, GtkTreeViewColumn* column, gboolean start_editing)
{
  iupAttribSet(ih, "_IUPGTK_TABLE_SETCURSOR", "1");
  gtk_tree_view_set_cursor(tree_view, path, column, start_editing);
  iupAttribSet(ih, "_IUPGTK_TABLE_SETCURSOR", NULL);
  gtkTableCursorChanged(tree_view, ih);
}

static gboolean gtkTableButtonEvent(GtkWidget* widget, GdkEventButton* evt, Ihandle* ih)
{
  /* Only cell-area clicks; a grip press has window-relative coords that would match a phantom cell and block resize. */
  if (evt->window != gtk_tree_view_get_bin_window(GTK_TREE_VIEW(widget)))
    return FALSE;

  GtkTreePath* path;
  GtkTreeViewColumn* column;

  if (!gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(widget), (gint)evt->x, (gint)evt->y, &path, &column, NULL, NULL))
    return FALSE;

  GtkTreeViewColumn* dummy_column = (GtkTreeViewColumn*)iupAttribGet(ih, "_IUPGTK_DUMMY_COLUMN");
  if (dummy_column && column == dummy_column)
  {
    gtk_tree_path_free(path);
    return (evt->button == 1) ? TRUE : FALSE;
  }

  if (evt->type == GDK_BUTTON_PRESS)
  {
    IFniis cb = (IFniis)IupGetCallback(ih, "CLICK_CB");
    iupAttribSet(ih, "_IUPGTK_TABLE_CLICK_IGNORED", NULL);
    if (cb)
    {
      GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(widget));
      int col_index = g_list_index(columns, column) + 1;
      int* indices = gtk_tree_path_get_indices(path);
      int lin = indices[0] + 1;
      g_list_free(columns);

      char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
      iupgtkButtonKeySetStatus(evt->state, evt->button, status, 0);

      int ret = cb(ih, lin, col_index, status);
      if (!iupObjectCheck(ih))
      {
        gtk_tree_path_free(path);
        return TRUE;
      }
      if (ret == IUP_CLOSE)
        IupExitLoop();
      else if (ret == IUP_IGNORE)
        iupAttribSet(ih, "_IUPGTK_TABLE_CLICK_IGNORED", "1");
    }
  }

  if (iupAttribGet(ih, "_IUPGTK_TABLE_CLICK_IGNORED"))
  {
    gtk_tree_path_free(path);
    return TRUE;
  }

  if (evt->button == 1 && evt->type == GDK_BUTTON_PRESS && (evt->state & GDK_SHIFT_MASK) && iupTableCellsMode(ih))
  {
    int lin = gtk_tree_path_get_indices(path)[0] + 1;
    GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(widget));
    int col = g_list_index(columns, column) + 1;
    g_list_free(columns);

    gtk_tree_path_free(path);
    iupTableCellsExtendTo(ih, lin, col);
    return TRUE;
  }

  if (evt->button == 3 && evt->type == GDK_BUTTON_PRESS)
  {
    int lin = gtk_tree_path_get_indices(path)[0] + 1;
    GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(widget));
    int col = g_list_index(columns, column) + 1;
    g_list_free(columns);

    iupTableRightClickBegin(ih, lin);
    gtkTableSetCursor(ih, GTK_TREE_VIEW(widget), path, column, FALSE);
    iupTableRightClickEnd(ih);
    gtk_tree_path_free(path);
    if (!gtk_widget_has_focus(widget))
      gtk_widget_grab_focus(widget);

    IFnii cb = (IFnii)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb)
      cb(ih, lin, col);
    return TRUE;
  }

  if (evt->button != 1)
  {
    gtk_tree_path_free(path);
    return FALSE;
  }

  if (ih->data->show_dragdrop)
    iupAttribSetInt(ih, "_IUPTABLE_DRAGITEM", gtk_tree_path_get_indices(path)[0] + 1);

  if (evt->type == GDK_BUTTON_PRESS)
  {
    int extend = (evt->state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) &&
                 iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "MULTIPLE");

    if (extend && !gtk_widget_has_focus(widget))
      gtk_widget_grab_focus(widget);  /* GtkTreeView ignores a ctrl or shift click while unfocused */

    if (ih->data->show_dragdrop || iupAttribGetBoolean(ih, "DRAGSOURCE"))
    {
      gtk_tree_path_free(path);
      return FALSE;  /* let GtkTreeView select and start the row drag */
    }

    if (extend)
    {
      gtk_tree_path_free(path);
      return FALSE;  /* set_cursor would clear the selection GtkTreeView is extending */
    }

    gtkTableSetCursor(ih, GTK_TREE_VIEW(widget), path, column, FALSE);
    gtk_tree_path_free(path);
    if (!gtk_widget_has_focus(widget))
      gtk_widget_grab_focus(widget);
    return TRUE;
  }
  else if (evt->type == GDK_2BUTTON_PRESS)
  {
    gtkTableSetCursor(ih, GTK_TREE_VIEW(widget), path, column, TRUE);
    gtk_tree_path_free(path);
    return TRUE;
  }

  gtk_tree_path_free(path);
  return FALSE;
}

static gboolean gtkTableMotionEvent(GtkWidget* widget, GdkEventMotion* evt, Ihandle* ih)
{
  GtkTreePath* path;
  GtkTreeViewColumn* column;

  if (!(evt->state & GDK_BUTTON1_MASK) || !iupTableCellsMode(ih))
    return FALSE;

  if (evt->window != gtk_tree_view_get_bin_window(GTK_TREE_VIEW(widget)))
    return FALSE;

  if (!gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(widget), (gint)evt->x, (gint)evt->y, &path, &column, NULL, NULL))
    return FALSE;

  GtkTreeViewColumn* dummy_column = (GtkTreeViewColumn*)iupAttribGet(ih, "_IUPGTK_DUMMY_COLUMN");
  if (!dummy_column || column != dummy_column)
  {
    GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(widget));
    int col = g_list_index(columns, column) + 1;
    g_list_free(columns);
    iupTableCellsExtendTo(ih, gtk_tree_path_get_indices(path)[0] + 1, col);
  }

  gtk_tree_path_free(path);
  return TRUE;
}

static void gtkTableColumnClicked(GtkTreeViewColumn* column, Ihandle* ih)
{
  if (!ih->data->sortable)
    return;

  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  if (!gtk_data)
    return;

  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_tree_view_column_get_tree_view(column));
  GList* columns = gtk_tree_view_get_columns(tree_view);
  int col_index = g_list_index(columns, column) + 1;  /* 1-based */

  if (col_index < 1 || col_index > ih->data->num_col)
  {
    g_list_free(columns);
    return;
  }

  int ascending = (gtk_data->sort_column == col_index) ? !gtk_data->sort_ascending : 1;

  IFni sort_cb = (IFni)IupGetCallback(ih, "SORT_CB");
  if (sort_cb && sort_cb(ih, col_index) == IUP_IGNORE)
  {
    g_list_free(columns);
    return;
  }

  gtk_data->sort_column = col_index;
  gtk_data->sort_ascending = ascending;

  gtkTableShowSortSign(ih, col_index, gtk_data->sort_ascending ? 1 : -1);

  g_list_free(columns);

  if (!gtk_data->is_virtual)
    gtkTableSortStore(ih, col_index, gtk_data->sort_ascending);
}


static void gtkTableApplyColumnRenderer(Ihandle* ih, int col)
{
  char name[50];
  GtkCellRenderer* renderer;
  char* value;
  float xalign = 0.0f;

  snprintf(name, sizeof(name), "_IUPGTK_RENDERER_%d", col - 1);
  renderer = (GtkCellRenderer*)iupAttribGet(ih, name);
  if (!renderer)
    return;

  value = iupAttribGetId(ih, "EDITABLE", col);
  if (!value)
    value = iupAttribGet(ih, "EDITABLE");
  g_object_set(G_OBJECT(renderer), "editable", iupStrBoolean(value) ? TRUE : FALSE, NULL);

  value = iupAttribGetId(ih, "ALIGNMENT", col);
  if (iupStrEqualNoCase(value, "ARIGHT") || iupStrEqualNoCase(value, "RIGHT"))
    xalign = 1.0f;
  else if (iupStrEqualNoCase(value, "ACENTER") || iupStrEqualNoCase(value, "CENTER"))
    xalign = 0.5f;
  g_object_set(G_OBJECT(renderer), "xalign", xalign, NULL);
}

static void gtkTableMoveColumn(Ihandle* ih, int from_col, int to_col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  int num_col = ih->data->num_col;
  char** titles = (char**)calloc(num_col, sizeof(char*));
  GtkTreeViewColumnSizing* sizing = (GtkTreeViewColumnSizing*)calloc(num_col, sizeof(GtkTreeViewColumnSizing));
  int* widths = (int*)calloc(num_col, sizeof(int));
  int c;

  for (c = 0; c < num_col; c++)
  {
    GtkTreeViewColumn* column = gtk_tree_view_get_column(tree_view, c);
    titles[c] = g_strdup(gtk_tree_view_column_get_title(column));
    sizing[c] = gtk_tree_view_column_get_sizing(column);
    widths[c] = gtk_tree_view_column_get_fixed_width(column);
  }

  if (gtk_data->store && !gtk_data->is_virtual)
  {
    GtkTreeModel* model = GTK_TREE_MODEL(gtk_data->store);
    int n_model = gtk_tree_model_get_n_columns(model);
    GValue* values = g_new0(GValue, n_model);
    GtkTreeIter iter;
    gboolean valid = gtk_tree_model_get_iter_first(model, &iter);

    while (valid)
    {
      int m;
      for (m = 0; m < n_model; m++)
        gtk_tree_model_get_value(model, &iter, m, &values[m]);

      for (c = 0; c < num_col; c++)
      {
        int n = iupTableMoveColPos(c + 1, from_col, to_col) - 1;
        gtk_list_store_set_value(gtk_data->store, &iter, gtkTableTextModelCol(ih, n), &values[gtkTableTextModelCol(ih, c)]);
        if (ih->data->show_image)
          gtk_list_store_set_value(gtk_data->store, &iter, gtkTableImageModelCol(n), &values[gtkTableImageModelCol(c)]);
      }

      for (m = 0; m < n_model; m++)
        g_value_unset(&values[m]);

      valid = gtk_tree_model_iter_next(model, &iter);
    }

    g_free(values);
  }

  iupTableMoveColAttribs(ih, from_col, to_col);

  for (c = 0; c < num_col; c++)
  {
    int n = iupTableMoveColPos(c + 1, from_col, to_col) - 1;
    GtkTreeViewColumn* column = gtk_tree_view_get_column(tree_view, n);
    gtk_tree_view_column_set_title(column, titles[c] ? titles[c] : "");
    gtk_tree_view_column_set_sizing(column, sizing[c]);
    if (sizing[c] == GTK_TREE_VIEW_COLUMN_FIXED)
      gtk_tree_view_column_set_fixed_width(column, widths[c]);
    g_free(titles[c]);
  }

  for (c = 1; c <= num_col; c++)
    gtkTableApplyColumnRenderer(ih, c);

  if (gtk_data->sort_column > 0)
  {
    gtk_data->sort_column = iupTableMoveColPos(gtk_data->sort_column, from_col, to_col);
    gtkTableShowSortSign(ih, gtk_data->sort_column, gtk_data->sort_ascending ? 1 : -1);
  }

  free(titles);
  free(sizing);
  free(widths);

  {
    GtkTreePath* path = NULL;
    GtkTreeViewColumn* focus_column = NULL;

    gtk_tree_view_get_cursor(tree_view, &path, &focus_column);
    if (path && focus_column)
    {
      int pos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(focus_column), "iup_col"));
      int new_pos = iupTableMoveColPos(pos, from_col, to_col);
      if (pos > 0 && new_pos != pos)
      {
        GtkTreeSelection* selection = gtk_tree_view_get_selection(tree_view);
        GList* rows = gtk_tree_selection_get_selected_rows(selection, NULL);
        GList* l;

        iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");
        gtk_tree_view_set_cursor(tree_view, path, gtk_tree_view_get_column(tree_view, new_pos - 1), FALSE);
        gtk_tree_selection_unselect_all(selection);
        for (l = rows; l != NULL; l = l->next)
          gtk_tree_selection_select_path(selection, (GtkTreePath*)l->data);
        iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", NULL);

        g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);
      }
    }
    if (path)
      gtk_tree_path_free(path);
  }

  gtk_widget_queue_draw(gtk_data->tree_view);
}

static GtkTreeViewColumn* gtkTableFindColumn(GtkTreeView* tree_view, int iup_col)
{
  GList* columns = gtk_tree_view_get_columns(tree_view);
  GList* l;
  GtkTreeViewColumn* found = NULL;

  for (l = columns; l != NULL; l = l->next)
  {
    if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(l->data), "iup_col")) == iup_col)
    {
      found = GTK_TREE_VIEW_COLUMN(l->data);
      break;
    }
  }

  g_list_free(columns);
  return found;
}

static void gtkTableColumnsChanged(GtkTreeView* tree_view, Ihandle* ih)
{
  GList* columns;
  GList* l;
  int* order;
  int n = 0, a = 0, b = 0, from, to, i;

  if (!ih->data->allow_reorder || iupAttribGet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED"))
    return;

  order = (int*)calloc(ih->data->num_col + 1, sizeof(int));
  columns = gtk_tree_view_get_columns(tree_view);
  for (l = columns; l != NULL && n < ih->data->num_col; l = l->next)
  {
    int stored = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(l->data), "iup_col"));
    if (stored > 0)
      order[++n] = stored;
  }
  g_list_free(columns);

  if (n != ih->data->num_col)
  {
    free(order);
    return;
  }

  for (i = 1; i <= n; i++)
  {
    if (order[i] != i)
    {
      if (!a) a = i;
      b = i;
    }
  }

  if (!a || (order[b] != a && order[a] != b))
  {
    free(order);
    return;
  }

  from = (order[b] == a) ? a : b;
  to = (order[b] == a) ? b : a;
  free(order);

  {
    IFnii cb = (IFnii)IupGetCallback(ih, "REORDER_CB");
    int ret;

    iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", "1");
    gtk_tree_view_move_column_after(tree_view, gtkTableFindColumn(tree_view, from), from > 1 ? gtkTableFindColumn(tree_view, from - 1) : NULL);
    iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", NULL);

    ret = cb ? cb(ih, from, to) : IUP_DEFAULT;
    if (ret != IUP_IGNORE)
      gtkTableMoveColumn(ih, from, to);
    if (ret == IUP_CLOSE)
      IupExitLoop();
  }
}

static void gtkTableSelectionChanged(GtkTreeSelection* selection, Ihandle* ih)
{
  (void)selection;
  iupTableCallMultiSelectionCb(ih);
}

/* ========================================================================= */
/* Cell Data Functions                                                      */
/* ========================================================================= */

typedef struct {
  Ihandle* ih;
  int col;  /* 1-based column index */
} IgtkCellDataInfo;

static void gtkTableCellDataFunc(GtkTreeViewColumn* column, GtkCellRenderer* renderer,
                                   GtkTreeModel* model, GtkTreeIter* iter, gpointer user_data)
{
  IgtkCellDataInfo* info = (IgtkCellDataInfo*)user_data;
  Ihandle* ih = info->ih;
  int col = info->col;

  GtkTreePath* path = gtk_tree_model_get_path(model, iter);
  int* indices = gtk_tree_path_get_indices(path);
  int lin = indices[0] + 1;  /* 1-based */
  gtk_tree_path_free(path);
  unsigned char r, g, b;

  /* the text comes from the model or the store, this only sets colors */

  /* Hierarchy: per-cell (L:C) > per-column (:C) > per-row (L:*) > alternating > default */

  int cells_selected = iupTableCellsIsSelected(ih, lin, col);

  char* bgcolor = cells_selected ? iupTableCellsBgColor() : NULL;
  if (!bgcolor)
    bgcolor = iupTableGetCellBgColor(ih, lin, col);

  if (!bgcolor)
    bgcolor = iupTableGetAlternateColor(ih, lin);

  if (bgcolor && iupStrToRGB(bgcolor, &r, &g, &b))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GdkRGBA color;
    iupgdkRGBASet(&color, r, g, b);
    g_object_set(renderer, "background-rgba", &color, "background-set", TRUE, NULL);
#else
    GdkColor color;
    iupgdkColorSetRGB(&color, r, g, b);
    g_object_set(renderer, "background-gdk", &color, "background-set", TRUE, NULL);
#endif
  }
  else
    g_object_set(renderer, "background-set", FALSE, NULL);

  char* fgcolor = cells_selected ? iupTableCellsFgColor() : NULL;
  if (!fgcolor)
    fgcolor = iupTableGetCellFgColor(ih, lin, col);

  if (fgcolor && iupStrToRGB(fgcolor, &r, &g, &b))
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GdkRGBA color;
    iupgdkRGBASet(&color, r, g, b);
    g_object_set(renderer, "foreground-rgba", &color, "foreground-set", TRUE, NULL);
#else
    GdkColor color;
    iupgdkColorSetRGB(&color, r, g, b);
    g_object_set(renderer, "foreground-gdk", &color, "foreground-set", TRUE, NULL);
#endif
  }
  else
    g_object_set(renderer, "foreground-set", FALSE, NULL);

  char* font = iupAttribGetId2(ih, "FONT", lin, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", 0, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", lin, 0);

  if (font && *font)
  {
    PangoFontDescription* fontdesc = iupgtkGetPangoFontDesc(font);
    if (fontdesc)
    {
      g_object_set(renderer, "font-desc", fontdesc, NULL);
    }
  }
  else
  {
    g_object_set(renderer, "font-desc", NULL, NULL);
  }
}

/* ========================================================================= */
/* Driver Functions - Keyboard Navigation                                   */
/* ========================================================================= */

static gboolean gtkTableKeyPressEvent(GtkWidget* widget, GdkEventKey* event, Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreePath* path = NULL;
  GtkTreeViewColumn* column = NULL;

  gtk_tree_view_get_cursor(GTK_TREE_VIEW(gtk_data->tree_view), &path, &column);

  if (!path)
    return FALSE;  /* No cell selected, let GTK handle it */

  gint* indices = gtk_tree_path_get_indices(path);
  int lin = indices[0] + 1;  /* Convert 0-based to 1-based */

  int col = 1;
  GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
  for (GList* l = columns; l != NULL; l = l->next, col++)
  {
    if ((GtkTreeViewColumn*)l->data == column)
      break;
  }
  g_list_free(columns);

  gboolean handled = FALSE;

  if (iupTableCellsMode(ih))
  {
    if (event->state & GDK_SHIFT_MASK)
    {
      int dlin = 0, dcol = 0;
      switch (event->keyval)
      {
        case GDK_KEY_Left:  dcol = -1; break;
        case GDK_KEY_Right: dcol = 1; break;
        case GDK_KEY_Up:    dlin = -1; break;
        case GDK_KEY_Down:  dlin = 1; break;
      }
      if (dlin || dcol)
      {
        iupTableCellsExtendBy(ih, dlin, dcol);
        gtk_tree_path_free(path);
        return TRUE;
      }
    }
    else if ((event->keyval == GDK_KEY_a || event->keyval == GDK_KEY_A) && (event->state & GDK_CONTROL_MASK))
    {
      iupTableCellsSelectAll(ih);
      gtk_tree_path_free(path);
      return TRUE;
    }
  }

  switch (event->keyval)
  {
    case GDK_KEY_Left:
      if (col > 1)
      {
        GtkTreeViewColumn* prev_col = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 2);
        if (prev_col)
        {
          gtkTableSetCursor(ih, GTK_TREE_VIEW(gtk_data->tree_view), path, prev_col, FALSE);
          handled = TRUE;
        }
      }
      break;

    case GDK_KEY_Right:
      if (col < ih->data->num_col)
      {
        GtkTreeViewColumn* next_col = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col);
        if (next_col)
        {
          gtkTableSetCursor(ih, GTK_TREE_VIEW(gtk_data->tree_view), path, next_col, FALSE);
          handled = TRUE;
        }
      }
      break;

    case GDK_KEY_Escape:
      break;

    case GDK_KEY_c:
    case GDK_KEY_C:
      if (event->state & GDK_CONTROL_MASK)
      {
        IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
        GtkTreeIter iter;
        gchar* value = NULL;

        if (gtk_data->is_virtual)
          break;

        if (gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(gtk_data->store), &iter, NULL, lin - 1))
        {
          gtk_tree_model_get(GTK_TREE_MODEL(gtk_data->store), &iter, gtkTableTextModelCol(ih, col - 1), &value, -1);
        }

        if (value && *value)
        {
          IupStoreGlobal("CLIPBOARD", value);
          g_free(value);
          handled = TRUE;
        }
        else if (value)
        {
          g_free(value);
        }
      }
      break;

    case GDK_KEY_v:
    case GDK_KEY_V:
      if (event->state & GDK_CONTROL_MASK)
      {
        char name[50];
        snprintf(name, sizeof(name), "EDITABLE%d", col);
        char* editable = iupAttribGet(ih, name);
        if (!editable)
          editable = iupAttribGet(ih, "EDITABLE");

        if (iupStrBoolean(editable))
        {
          IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
          const char* text;

          if (gtk_data->is_virtual)
            break;

          text = IupGetGlobal("CLIPBOARD");
          if (text && *text)
          {
            GtkTreeIter iter;

            iupAttribSetId2(ih, "", lin, col, text);

            if (gtk_tree_model_iter_nth_child(GTK_TREE_MODEL(gtk_data->store), &iter, NULL, lin - 1))
            {
              gtk_list_store_set(gtk_data->store, &iter, gtkTableTextModelCol(ih, col - 1), text, -1);
            }

            IFnii value_cb = (IFnii)IupGetCallback(ih, "VALUECHANGED_CB");
            if (value_cb)
              value_cb(ih, lin, col);

            handled = TRUE;
          }
        }
      }
      break;
  }

  gtk_tree_path_free(path);

  if (!handled)
    return iupgtkKeyPressEvent(widget, event, ih);

  return handled;  /* TRUE = stop event propagation, FALSE = continue */
}

#if GTK_CHECK_VERSION(3, 0, 0)
static gboolean gtkTableDrawFocusRect(GtkWidget* widget, cairo_t* cr, Ihandle* ih)
#else
static gboolean gtkTableDrawFocusRect(GtkWidget* widget, GdkEventExpose* event, Ihandle* ih)
#endif
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data)
    return FALSE;

  if (!iupAttribGetBoolean(ih, "FOCUSFEEDBACK"))
    return FALSE;

  GtkTreePath* path = NULL;
  GtkTreeViewColumn* column = NULL;
  gtk_tree_view_get_cursor(GTK_TREE_VIEW(gtk_data->tree_view), &path, &column);

  if (!path || !column)
  {
    if (path)
      gtk_tree_path_free(path);
    return FALSE;
  }

  GtkTreeViewColumn* dummy_column = (GtkTreeViewColumn*)iupAttribGet(ih, "_IUPGTK_DUMMY_COLUMN");
  if (dummy_column && column == dummy_column)
  {
    gtk_tree_path_free(path);
    return FALSE;
  }

  GdkRectangle cell_area;
  gtk_tree_view_get_cell_area(GTK_TREE_VIEW(gtk_data->tree_view), path, column, &cell_area);
  gtk_tree_path_free(path);

  gtk_tree_view_convert_bin_window_to_widget_coords(GTK_TREE_VIEW(gtk_data->tree_view), cell_area.x, cell_area.y, &cell_area.x, &cell_area.y);

#if GTK_CHECK_VERSION(3, 0, 0)
  GtkStyleContext* context = gtk_widget_get_style_context(widget);
  GdkRGBA color;
  if (!gtk_style_context_lookup_color(context, "borders", &color) &&
      !gtk_style_context_lookup_color(context, "theme_unfocused_border_color", &color))
  {
    color.red = 0.5; color.green = 0.5; color.blue = 0.5; color.alpha = 1.0;
  }

  cairo_set_source_rgba(cr, color.red, color.green, color.blue, 0.5);
  cairo_set_line_width(cr, 1.0);

  double dashes[] = {2.0, 2.0};
  cairo_set_dash(cr, dashes, 2, 0);

  cairo_rectangle(cr, cell_area.x + 0.5, cell_area.y + 0.5, cell_area.width - 1, cell_area.height - 1);
  cairo_stroke(cr);
#else
  GtkStyle* style = gtk_widget_get_style(widget);
  GdkWindow* window = gtk_tree_view_get_bin_window(GTK_TREE_VIEW(gtk_data->tree_view));

  if (!window)
    return FALSE;

  /* Convert widget coords back to bin window coords for GTK2 */
  int bin_x, bin_y;
  gtk_tree_view_convert_widget_to_bin_window_coords(GTK_TREE_VIEW(gtk_data->tree_view), cell_area.x, cell_area.y, &bin_x, &bin_y);

#ifndef GDK_DISABLE_DEPRECATED
  {
    GdkGC* gc = gdk_gc_new(window);

    gint8 dashes[2] = {2, 2};
    gdk_gc_set_dashes(gc, 0, dashes, 2);

    GdkGCValues gcval;
    gcval.line_style = GDK_LINE_ON_OFF_DASH;
    gcval.line_width = 1;
    gdk_gc_set_values(gc, &gcval, GDK_GC_LINE_STYLE | GDK_GC_LINE_WIDTH);

    GdkColor* border_color = &style->dark[GTK_STATE_NORMAL];
    gdk_gc_set_rgb_fg_color(gc, border_color);

    gdk_draw_rectangle(window, gc, FALSE, bin_x, bin_y, cell_area.width - 1, cell_area.height - 1);

    g_object_unref(gc);
  }
#else
  {
    cairo_t* cr = gdk_cairo_create(window);
    if (!cr)
      return FALSE;

    GdkColor* border_color = &style->dark[GTK_STATE_NORMAL];
    gdk_cairo_set_source_color(cr, border_color);
    cairo_set_line_width(cr, 1.0);

    double dashes[] = {2.0, 2.0};
    cairo_set_dash(cr, dashes, 2, 0);

    cairo_rectangle(cr, bin_x + 0.5, bin_y + 0.5, cell_area.width - 1, cell_area.height - 1);
    cairo_stroke(cr);

    cairo_destroy(cr);
  }
#endif
#endif

  return FALSE;  /* Allow other handlers to run */
}

/* ========================================================================= */
/* Driver Functions - Widget Lifecycle                                      */
/* ========================================================================= */

static int gtk3TableCalculateColumnWidth(Ihandle* ih, int col_index)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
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

  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col_index);
  if (column)
  {
    const char* title = gtk_tree_view_column_get_title(column);
    if (title && title[0])
    {
      int title_width = iupdrvFontGetStringWidth(ih, title) + 8;
      if (title_width > max_width)
        max_width = title_width;
    }
  }

  GtkTreeModel* model = gtk_tree_view_get_model(GTK_TREE_VIEW(gtk_data->tree_view));
  if (model)
  {
    GtkTreeIter iter;
    int row = 0;
    if (gtk_tree_model_get_iter_first(model, &iter))
    {
      do {
        int cell_width = 0;
        GValue value = G_VALUE_INIT;
        gtk_tree_model_get_value(model, &iter, gtkTableTextModelCol(ih, col_index), &value);
        if (G_VALUE_HOLDS_STRING(&value))
        {
          const char* text = g_value_get_string(&value);
          if (text && text[0])
            cell_width = iupdrvFontGetStringWidth(ih, text);
        }
        g_value_unset(&value);
        cell_width += 8;

        if (ih->data->show_image)
        {
          char* image_name = iupAttribGetId2(ih, "IMAGE", row + 1, iup_col);
          if (!image_name)
            image_name = iupTableGetCellImageCb(ih, row + 1, iup_col);
          if (image_name)
            cell_width += image_extra;
        }

        if (cell_width > max_width)
          max_width = cell_width;

        row++;
      } while (row < max_rows_to_check && gtk_tree_model_iter_next(model, &iter));
    }
  }

  if (max_width < 20)
    max_width = 20;

  return max_width;
}

static void gtkTableLayoutUpdateMethod(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkWidget* widget = gtk_data->scrolled_win;
  int width = ih->currentwidth;
  int height = ih->currentheight;

  GtkWidget* parent = gtk_widget_get_parent(widget);
  while (parent && !GTK_IS_FIXED(parent))
    parent = gtk_widget_get_parent(parent);

  if (parent)
  {
    iupgtkNativeContainerMove(parent, widget, ih->x, ih->y);
    gtk_widget_set_size_request(widget, width, height);
  }
}

static gboolean gtkTableDragMotion(GtkWidget* widget, GdkDragContext* context, gint x, gint y, guint time, Ihandle* ih)
{
  GtkTreePath* path;
  GtkTreeViewDropPosition pos;
  if (gtk_tree_view_get_dest_row_at_pos(GTK_TREE_VIEW(ih->handle), x, y, &path, &pos))
  {
    gtk_tree_view_set_drag_dest_row(GTK_TREE_VIEW(widget), path, pos);
    gtk_tree_path_free(path);
    gdk_drag_status(context, gdk_drag_context_get_suggested_action(context), time);
    return TRUE;
  }
  return FALSE;
}

static void gtkTableDragDataReceived(GtkWidget* widget, GdkDragContext* context, gint x, gint y,
                                     GtkSelectionData* selection_data, guint info, guint time, Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  int is_ctrl;
  int idDrag = iupAttribGetInt(ih, "_IUPTABLE_DRAGITEM");  /* 1-based */
  int idDrop;
  GtkTreePath* drop_path = NULL;
  GtkTreeViewDropPosition drop_pos;

  if (gtk_tree_view_get_dest_row_at_pos(GTK_TREE_VIEW(ih->handle), x, y, &drop_path, &drop_pos))
  {
    idDrop = gtk_tree_path_get_indices(drop_path)[0] + 1;  /* 1-based */
    if (drop_pos == GTK_TREE_VIEW_DROP_AFTER || drop_pos == GTK_TREE_VIEW_DROP_INTO_OR_AFTER)
      idDrop++;
    gtk_tree_path_free(drop_path);
  }
  else
    idDrop = -1;

  idDrag--;  /* 0-based */
  idDrop--;

  if (iupTableCallDragDropCb(ih, idDrag, idDrop, &is_ctrl) == IUP_CONTINUE && !gtk_data->is_virtual && idDrag >= 0)
  {
    int count = ih->data->num_lin;
    GtkTreeModel* model = GTK_TREE_MODEL(gtk_data->store);
    GtkTreeIter iterDrag, iterDrop;

    if (gtk_tree_model_iter_nth_child(model, &iterDrag, NULL, idDrag))
    {
      GtkTreeSelection* selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(ih->handle));
      GtkTreePath* to_path;
      int to_lin;

      if (idDrop >= 0 && idDrop < count)
      {
        gtk_tree_model_iter_nth_child(model, &iterDrop, NULL, idDrop);
        gtk_list_store_move_before(gtk_data->store, &iterDrag, &iterDrop);
        to_lin = (idDrag < idDrop) ? idDrop - 1 : idDrop;
      }
      else
      {
        gtk_list_store_move_before(gtk_data->store, &iterDrag, NULL);  /* to end */
        to_lin = count - 1;
      }

      iupTableMoveLinAttribs(ih, idDrag + 1, to_lin + 1);

      to_path = gtk_tree_path_new_from_indices(to_lin, -1);
      gtk_tree_selection_select_path(selection, to_path);
      gtk_tree_path_free(to_path);

      iupdrvTableRedraw(ih);
    }
  }

  gtk_drag_finish(context, TRUE, FALSE, time);
  (void)widget;
  (void)selection_data;
  (void)info;
}

static void gtkTableEnableDragDrop(Ihandle* ih)
{
  const GtkTargetEntry row_targets[] = {
    { "IUP_TABLE_ROW", GTK_TARGET_SAME_WIDGET, 0 }
  };

  gtk_tree_view_enable_model_drag_source(GTK_TREE_VIEW(ih->handle), GDK_BUTTON1_MASK,
    row_targets, G_N_ELEMENTS(row_targets), GDK_ACTION_MOVE);
  gtk_tree_view_enable_model_drag_dest(GTK_TREE_VIEW(ih->handle),
    row_targets, G_N_ELEMENTS(row_targets), GDK_ACTION_MOVE);

  g_signal_connect(G_OBJECT(ih->handle), "drag-motion", G_CALLBACK(gtkTableDragMotion), ih);
  g_signal_connect(G_OBJECT(ih->handle), "drag-data-received", G_CALLBACK(gtkTableDragDataReceived), ih);
}

static GtkListStore* gtkTableNewStore(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  int model_cols = gtkTableModelColCount(ih);
  int i;

  if (gtk_data->column_types)
    free(gtk_data->column_types);

  if (model_cols < 1)
  {
    gtk_data->column_types = (GType*)malloc(sizeof(GType));
    gtk_data->column_types[0] = G_TYPE_STRING;
    return gtk_list_store_newv(1, gtk_data->column_types);
  }

  gtk_data->column_types = (GType*)malloc(sizeof(GType) * model_cols);
  if (ih->data->show_image)
  {
    for (i = 0; i < ih->data->num_col; i++)
    {
      gtk_data->column_types[i * 2] = GDK_TYPE_PIXBUF;
      gtk_data->column_types[i * 2 + 1] = G_TYPE_STRING;
    }
  }
  else
  {
    for (i = 0; i < ih->data->num_col; i++)
      gtk_data->column_types[i] = G_TYPE_STRING;
  }

  return gtk_list_store_newv(model_cols, gtk_data->column_types);
}

static void gtkTableCreateColumns(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  int col;

  if (ih->data->num_col > 0)
  {
    for (col = 0; col < ih->data->num_col; col++)
    {
      GtkCellRenderer* renderer = gtk_cell_renderer_text_new();

      char renderer_name[50];
      snprintf(renderer_name, sizeof(renderer_name), "_IUPGTK_RENDERER_%d", col);
      iupAttribSet(ih, renderer_name, (char*)renderer);

      char name[50];
      snprintf(name, sizeof(name), "EDITABLE%d", col + 1);
      char* editable_str = iupAttribGet(ih, name);
      if (!editable_str)
        editable_str = iupAttribGet(ih, "EDITABLE");

      if (iupStrBoolean(editable_str))
      {
        g_object_set(G_OBJECT(renderer), "editable", TRUE, NULL);

        gboolean is_editable = FALSE;
        g_object_get(G_OBJECT(renderer), "editable", &is_editable, NULL);
      }

      snprintf(name, sizeof(name), "ALIGNMENT%d", col + 1);
      char* align_str = iupAttribGet(ih, name);
      float xalign = 0.0f;

      if (align_str)
      {
        if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
          xalign = 1.0f;
        else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
          xalign = 0.5f;

        g_object_set(G_OBJECT(renderer), "xalign", xalign, NULL);
      }

      g_signal_connect(G_OBJECT(renderer), "editing-started", G_CALLBACK(gtkTableCellEditingStarted), ih);
      g_signal_connect(G_OBJECT(renderer), "edited", G_CALLBACK(gtkTableCellEdited), ih);
      g_signal_connect(G_OBJECT(renderer), "editing-canceled", G_CALLBACK(gtkTableCellEditingCanceled), ih);

      int text_model_col = gtkTableTextModelCol(ih, col);
      GtkTreeViewColumn* column = gtk_tree_view_column_new();

      if (ih->data->show_image)
      {
        GtkCellRenderer* pix_renderer = gtk_cell_renderer_pixbuf_new();
        gtk_tree_view_column_pack_start(column, pix_renderer, FALSE);
        gtk_tree_view_column_set_cell_data_func(column, pix_renderer, gtkTableImageCellDataFunc, GINT_TO_POINTER(gtkTableImageModelCol(col)), NULL);
      }

      gtk_tree_view_column_pack_start(column, renderer, TRUE);
      gtk_tree_view_column_add_attribute(column, renderer, "text", text_model_col);

      gtk_tree_view_column_set_reorderable(column, ih->data->allow_reorder);

      IgtkCellDataInfo* data_info = (IgtkCellDataInfo*)malloc(sizeof(IgtkCellDataInfo));
      data_info->ih = ih;
      data_info->col = col + 1;  /* 1-based */
      gtk_tree_view_column_set_cell_data_func(column, renderer, gtkTableCellDataFunc, data_info, free);  /* free as destroy notify */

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
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
          gtk_tree_view_column_set_fixed_width(column, col_width);
          gtk_tree_view_column_set_expand(column, FALSE);
        }
        else if (ih->data->stretch_last && !gtk_data->is_virtual)
        {
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_AUTOSIZE);
          gtk_tree_view_column_set_expand(column, TRUE);
        }
        else
        {
          const char* title = gtk_tree_view_column_get_title(column);
          int fixed_width = 80;

          if (title && title[0])
          {
            int title_width = iupdrvFontGetStringWidth(ih, (char*)title);
            title_width += 20;  /* Padding for sort arrow */
            if (title_width > fixed_width)
              fixed_width = title_width;
          }

          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
          gtk_tree_view_column_set_fixed_width(column, fixed_width);
          gtk_tree_view_column_set_expand(column, gtk_data->is_virtual ? FALSE : ih->data->stretch_last);
        }
      }
      else
      {
        if (has_explicit_width)
        {
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
          gtk_tree_view_column_set_fixed_width(column, col_width);
        }
        else if (gtk_data->is_virtual)
        {
          /* Virtual mode requires FIXED sizing for fixed_height_mode */
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
        }
        else
        {
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_AUTOSIZE);
        }
        gtk_tree_view_column_set_expand(column, FALSE);
      }

      gtk_tree_view_column_set_resizable(column, ih->data->user_resize ? TRUE : FALSE);

      IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
      if (ih->data->sortable)
      {
        gtk_tree_view_column_set_sort_column_id(column, -1);
        gtk_tree_view_column_set_clickable(column, TRUE);
        g_signal_connect(G_OBJECT(column), "clicked", G_CALLBACK(gtkTableColumnClicked), ih);
      }
      else
      {
        gtk_tree_view_column_set_sort_column_id(column, -1);
        gtk_tree_view_column_set_clickable(column, FALSE);
      }

      /* clickable adds a button widget with its own alignment, so align the header after */
      if (align_str)
        gtk_tree_view_column_set_alignment(column, xalign);

      gtk_tree_view_append_column(GTK_TREE_VIEW(gtk_data->tree_view), column);
#if !GTK_CHECK_VERSION(3, 0, 0)
      gtk_button_set_focus_on_click(GTK_BUTTON(column->button), FALSE);
#endif
      g_object_set_data(G_OBJECT(column), "iup_col", GINT_TO_POINTER(col + 1));
    }

    /* GTK gives the extra space to the LAST column when all have expand=FALSE, so a dummy column absorbs it */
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
      int width = 0;
      last_col_has_width = (width_str && iupStrToInt(width_str, &width) && width > 0);
    }

    if (!ih->data->stretch_last || last_col_has_width)
    {
      GtkCellRenderer* dummy_renderer = gtk_cell_renderer_text_new();
      GtkTreeViewColumn* dummy_column = gtk_tree_view_column_new_with_attributes("", dummy_renderer, NULL);

      /* Must be VISIBLE (GTK finds last_column by skipping invisible ones) but with minimal width */
      gtk_tree_view_column_set_visible(dummy_column, TRUE);
      gtk_tree_view_column_set_sizing(dummy_column, GTK_TREE_VIEW_COLUMN_FIXED);
      gtk_tree_view_column_set_fixed_width(dummy_column, 1);
      gtk_tree_view_column_set_expand(dummy_column, TRUE);
      gtk_tree_view_column_set_resizable(dummy_column, FALSE);
      gtk_tree_view_column_set_reorderable(dummy_column, FALSE);
      gtk_tree_view_column_set_clickable(dummy_column, FALSE);

      gtk_tree_view_append_column(GTK_TREE_VIEW(gtk_data->tree_view), dummy_column);

      /* Zero the blank filler header button's extents so a narrow allocation doesn't warn. */
#if GTK_CHECK_VERSION(3, 0, 0)
      {
        GtkWidget* dummy_button = gtk_tree_view_column_get_button(dummy_column);
        if (dummy_button)
        {
          GtkCssProvider* provider = gtk_css_provider_new();
          gtk_css_provider_load_from_data(provider, "button { padding: 0; border: 0; margin: 0; min-width: 0; }", -1, NULL);
          gtk_style_context_add_provider(gtk_widget_get_style_context(dummy_button), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
          g_object_unref(provider);
        }
      }
#endif

      iupAttribSet(ih, "_IUPGTK_DUMMY_COLUMN", (char*)dummy_column);
    }
  }
}

static void gtkTableRebuildColumns(Ihandle* ih, int old_num_col, int add_pos, int del_pos)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  int num_col = ih->data->num_col;
  int* src = (int*)malloc(sizeof(int) * (num_col > 0 ? num_col : 1));
  char** titles = (char**)calloc(old_num_col > 0 ? old_num_col : 1, sizeof(char*));
  int* selected;
  int sel_count = 0;
  int focus_lin = 0, focus_col = 0;
  GtkTreePath* cursor_path = NULL;
  GtkTreeViewColumn* cursor_column = NULL;
  GList* columns;
  GList* l;
  int c;

  for (c = 0; c < num_col; c++)
  {
    if (add_pos)
      src[c] = (c < add_pos - 1) ? c : ((c == add_pos - 1) ? -1 : c - 1);
    else if (del_pos)
      src[c] = (c < del_pos - 1) ? c : c + 1;
    else
      src[c] = (c < old_num_col) ? c : -1;
  }

  for (c = 0; c < old_num_col; c++)
  {
    GtkTreeViewColumn* column = gtk_tree_view_get_column(tree_view, c);
    const gchar* title = column ? gtk_tree_view_column_get_title(column) : NULL;
    titles[c] = title ? iupStrDup(title) : NULL;
  }

  selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  gtk_tree_view_get_cursor(tree_view, &cursor_path, &cursor_column);
  if (cursor_path)
  {
    focus_lin = gtk_tree_path_get_indices(cursor_path)[0] + 1;
    focus_col = 1;
    if (cursor_column)
    {
      columns = gtk_tree_view_get_columns(tree_view);
      focus_col = g_list_index(columns, cursor_column) + 1;
      g_list_free(columns);
    }
    gtk_tree_path_free(cursor_path);
  }

  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", "1");

  columns = gtk_tree_view_get_columns(tree_view);
  for (l = columns; l != NULL; l = l->next)
    gtk_tree_view_remove_column(tree_view, GTK_TREE_VIEW_COLUMN(l->data));
  g_list_free(columns);
  iupAttribSet(ih, "_IUPGTK_DUMMY_COLUMN", NULL);

  if (gtk_data->is_virtual)
  {
    gtk_tree_view_set_model(tree_view, NULL);
    gtk_tree_view_set_model(tree_view, GTK_TREE_MODEL(gtk_data->virtual_model));
  }
  else
  {
    GtkListStore* old_store = gtk_data->store;
    GtkListStore* store;
    GtkTreeIter old_iter;
    gboolean valid;

    g_object_ref(old_store);
    store = gtkTableNewStore(ih);

    valid = gtk_tree_model_get_iter_first(GTK_TREE_MODEL(old_store), &old_iter);
    while (valid)
    {
      GtkTreeIter iter;
      gtk_list_store_append(store, &iter);
      for (c = 0; c < num_col; c++)
      {
        gchar* text = NULL;
        if (src[c] >= 0)
          gtk_tree_model_get(GTK_TREE_MODEL(old_store), &old_iter, gtkTableTextModelCol(ih, src[c]), &text, -1);
        gtk_list_store_set(store, &iter, gtkTableTextModelCol(ih, c), text ? text : "", -1);
        g_free(text);

        if (ih->data->show_image && src[c] >= 0)
        {
          GdkPixbuf* pixbuf = NULL;
          gtk_tree_model_get(GTK_TREE_MODEL(old_store), &old_iter, gtkTableImageModelCol(src[c]), &pixbuf, -1);
          if (pixbuf)
          {
            gtk_list_store_set(store, &iter, gtkTableImageModelCol(c), pixbuf, -1);
            g_object_unref(pixbuf);
          }
        }
      }
      valid = gtk_tree_model_iter_next(GTK_TREE_MODEL(old_store), &old_iter);
    }

    gtk_tree_view_set_model(tree_view, GTK_TREE_MODEL(store));
    g_object_unref(store);
    gtk_data->store = store;
    g_object_unref(old_store);
  }

  for (c = num_col; c < old_num_col; c++)
  {
    char name[50];
    snprintf(name, sizeof(name), "_IUPGTK_RENDERER_%d", c);
    iupAttribSet(ih, name, NULL);
  }

  gtkTableCreateColumns(ih);

  for (c = 0; c < num_col; c++)
    iupdrvTableSetColTitle(ih, c + 1, src[c] >= 0 ? titles[src[c]] : NULL);

  if (focus_lin && num_col > 0)
  {
    int new_col = 0;
    for (c = 0; c < num_col; c++)
    {
      if (src[c] == focus_col - 1)
        new_col = c + 1;
    }
    if (!new_col)
      new_col = focus_col < num_col ? focus_col : num_col;

    cursor_path = gtk_tree_path_new_from_indices(focus_lin - 1, -1);
    gtk_tree_view_set_cursor(tree_view, cursor_path, gtk_tree_view_get_column(tree_view, new_col - 1), FALSE);
    gtk_tree_path_free(cursor_path);
  }

  gtk_tree_selection_unselect_all(gtk_tree_view_get_selection(tree_view));
  for (c = 0; c < sel_count; c++)
    iupdrvTableSelectLin(ih, selected[c], 1);

  iupAttribSet(ih, "_IUPTABLE_IGNORE_COLUMNS_CHANGED", NULL);

  for (c = 0; c < old_num_col; c++)
  {
    if (titles[c])
      free(titles[c]);
  }
  free(titles);
  free(src);
  if (selected)
    free(selected);
}

static void gtkTableAdjustmentChanged(GtkAdjustment* adjustment, Ihandle* ih);

static void gtkTableAdjustmentValueChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  (void)adjustment;
  iupTableNotifyScroll(ih);
}

static int gtkTableMapMethod(Ihandle* ih)
{
  GtkListStore* store;
  int col;

  IgtkTableData* gtk_data = (IgtkTableData*)malloc(sizeof(IgtkTableData));
  memset(gtk_data, 0, sizeof(IgtkTableData));
  ih->data->native_data = gtk_data;

  gtk_data->is_virtual = iupAttribGetBoolean(ih, "VIRTUALMODE");

  GtkTreeModel* model = NULL;

  if (gtk_data->is_virtual)
  {
    gtk_data->virtual_model = iup_gtk_virtual_model_new(ih);
    model = GTK_TREE_MODEL(gtk_data->virtual_model);
  }
  else
  {
    gtk_data->store = gtkTableNewStore(ih);

    store = gtk_data->store;
    model = GTK_TREE_MODEL(store);
  }

  gtk_data->scrolled_win = gtk_scrolled_window_new(NULL, NULL);
  /* AUTOMATIC shows scrollbars only when needed */
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

  gtk_data->tree_view = gtk_tree_view_new_with_model(model);
  if (!gtk_data->is_virtual)
    g_object_unref(store);  /* Tree view holds reference */

  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(gtk_data->tree_view), TRUE);
  gtk_tree_view_set_enable_search(GTK_TREE_VIEW(gtk_data->tree_view), FALSE);

  /* Enable fixed height mode for virtual mode, prevents GTK from iterating all rows */
  if (gtk_data->is_virtual)
    gtk_tree_view_set_fixed_height_mode(GTK_TREE_VIEW(gtk_data->tree_view), TRUE);

  gtk_widget_set_can_focus(gtk_data->tree_view, TRUE);
#if GTK_CHECK_VERSION(3, 0, 0)
  gtk_widget_set_focus_on_click(gtk_data->tree_view, TRUE);
#endif

  GtkTreeSelection* selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(gtk_data->tree_view));
  char* selmode = iupAttribGetStr(ih, "SELECTIONMODE");
  if (!selmode)
    selmode = "SINGLE";

  if (iupStrEqualNoCase(selmode, "NONE") || iupStrEqualNoCase(selmode, "CELLS"))
    gtk_tree_selection_set_mode(selection, GTK_SELECTION_NONE);
  else if (iupStrEqualNoCase(selmode, "MULTIPLE"))
    gtk_tree_selection_set_mode(selection, GTK_SELECTION_MULTIPLE);
  else
    gtk_tree_selection_set_mode(selection, GTK_SELECTION_SINGLE);

  gtkTableCreateColumns(ih);

  gtk_container_add(GTK_CONTAINER(gtk_data->scrolled_win), gtk_data->tree_view);
  g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "value-changed", G_CALLBACK(gtkTableAdjustmentValueChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "value-changed", G_CALLBACK(gtkTableAdjustmentValueChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "changed", G_CALLBACK(gtkTableAdjustmentChanged), ih);
  g_signal_connect(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), "changed", G_CALLBACK(gtkTableAdjustmentChanged), ih);

  ih->handle = gtk_data->tree_view;
  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)gtk_data->scrolled_win);

  /* Suppress GTK's built-in focus rendering, we draw our own via FOCUSFEEDBACK */
#if GTK_CHECK_VERSION(3, 0, 0)
  {
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, "treeview.view { outline-width: 0; } treeview.view row:focus { outline-width: 0; }", -1, NULL);
    gtk_style_context_add_provider(gtk_widget_get_style_context(gtk_data->tree_view), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
  }
#endif

  g_signal_connect(gtk_data->tree_view, "button-press-event", G_CALLBACK(gtkTableButtonEvent), ih);
  g_signal_connect(gtk_data->tree_view, "motion-notify-event", G_CALLBACK(gtkTableMotionEvent), ih);
  g_signal_connect(gtk_data->tree_view, "focus-in-event", G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(gtk_data->tree_view, "focus-out-event", G_CALLBACK(iupgtkFocusInOutEvent), ih);
  g_signal_connect(gtk_data->tree_view, "key-press-event", G_CALLBACK(gtkTableKeyPressEvent), ih);
  g_signal_connect(gtk_data->tree_view, "cursor-changed", G_CALLBACK(gtkTableCursorChanged), ih);
  g_signal_connect(gtk_data->tree_view, "columns-changed", G_CALLBACK(gtkTableColumnsChanged), ih);

  g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(gtk_data->tree_view)), "changed", G_CALLBACK(gtkTableSelectionChanged), ih);

  if (ih->data->show_dragdrop)
    gtkTableEnableDragDrop(ih);
#if GTK_CHECK_VERSION(3, 0, 0)
  g_signal_connect_after(gtk_data->tree_view, "draw", G_CALLBACK(gtkTableDrawFocusRect), ih);
#else
  g_signal_connect_after(gtk_data->tree_view, "expose-event", G_CALLBACK(gtkTableDrawFocusRect), ih);
#endif

  gtk_widget_show(gtk_data->tree_view);
  gtk_widget_show(gtk_data->scrolled_win);

  iupgtkAddToParent(ih);

  if (iupAttribGetBoolean(ih, "CANFOCUS"))
    iupgtkSetCanFocus(ih->handle, 1);

  for (col = 1; col <= ih->data->num_col; col++)
  {
    char name[50];
    snprintf(name, sizeof(name), "TITLE%d", col);
    char* title = iupAttribGet(ih, name);
    if (title)
      iupdrvTableSetColTitle(ih, col, title);
  }

  if (ih->data->num_lin > 0)
    iupdrvTableSetNumLin(ih, ih->data->num_lin);

  iupdrvTableSetShowGrid(ih, iupAttribGetBoolean(ih, "SHOWGRID"));

  return IUP_NOERROR;
}

static void gtkTableUnMapMethod(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (gtk_data)
  {
    /* For virtual mode, set num_lin to 0 so GTK sees empty model during detach */
    if (gtk_data->is_virtual && ih->data)
    {
      ih->data->num_lin = 0;
    }

    /* Detach model from tree_view BEFORE destruction to avoid expensive iteration during cleanup */
    if (gtk_data->tree_view)
    {
      gtk_tree_view_set_model(GTK_TREE_VIEW(gtk_data->tree_view), NULL);
    }

    if (gtk_data->virtual_model)
    {
      g_object_unref(gtk_data->virtual_model);
    }

    if (gtk_data->column_types)
      free(gtk_data->column_types);

    free(gtk_data);
    ih->data->native_data = NULL;
  }

  iupdrvBaseUnMapMethod(ih);
}

/* ========================================================================= */
/* Helper function for dialog to detach virtual table models early         */
/* ========================================================================= */

static void iupgtkTableDetachVirtualModelsRecursive(Ihandle* ih)
{
  Ihandle* child;

  if (!ih)
    return;

  if (iupStrEqual(ih->iclass->name, "table"))
  {
    IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
    if (gtk_data && gtk_data->is_virtual && gtk_data->tree_view)
    {
      ih->data->num_lin = 0;
      gtk_tree_view_set_model(GTK_TREE_VIEW(gtk_data->tree_view), NULL);
    }
  }

  child = ih->firstchild;
  while (child)
  {
    iupgtkTableDetachVirtualModelsRecursive(child);
    child = child->brother;
  }
}

IUP_DRV_API void iupgtkTableDetachVirtualModels(Ihandle* dialog)
{
  iupgtkTableDetachVirtualModelsRecursive(dialog);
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
  gtkTableRebuildColumns(ih, old_num_col, 0, 0);
}

static void gtkTableGetCursorCell(Ihandle* ih, int* lin, int* col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreePath* path = NULL;
  GtkTreeViewColumn* column = NULL;

  *lin = 0;
  *col = 0;
  gtk_tree_view_get_cursor(GTK_TREE_VIEW(gtk_data->tree_view), &path, &column);
  if (!path)
    return;

  *lin = gtk_tree_path_get_indices(path)[0] + 1;
  *col = 1;
  if (column)
  {
    GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
    *col = g_list_index(columns, column) + 1;
    g_list_free(columns);
  }
  gtk_tree_path_free(path);
}

static void gtkTableFollowLins(Ihandle* ih, int* selected, int sel_count, int pos, int delta, int focus_lin, int focus_col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  int num_lin = ih->data->num_lin;
  int cur_lin, cur_col, cur_count = 0, new_count = 0, i;
  int* current;

  gtkTableGetCursorCell(ih, &cur_lin, &cur_col);

  if (focus_lin > 0 && num_lin > 0)
  {
    if (focus_lin >= pos && !(delta < 0 && focus_lin == pos))
      focus_lin += delta;
    if (focus_lin > num_lin)
      focus_lin = num_lin;
    if (focus_lin != cur_lin || focus_col != cur_col)
    {
      GtkTreePath* path = gtk_tree_path_new_from_indices(focus_lin - 1, -1);
      gtk_tree_view_set_cursor(tree_view, path, gtk_tree_view_get_column(tree_view, focus_col - 1), FALSE);
      gtk_tree_path_free(path);
    }
  }

  for (i = 0; i < sel_count; i++)
  {
    int lin = selected[i];
    if (delta < 0 && lin == pos)
      continue;
    if (lin >= pos)
      lin += delta;
    if (lin <= num_lin)
      selected[new_count++] = lin;
  }

  current = iupdrvTableGetSelectedLins(ih, &cur_count);
  if (cur_count != new_count || (new_count && memcmp(current, selected, new_count * sizeof(int)) != 0))
  {
    gtk_tree_selection_unselect_all(gtk_tree_view_get_selection(tree_view));
    for (i = 0; i < new_count; i++)
      iupdrvTableSelectLin(ih, selected[i], 1);
  }

  if (current)
    free(current);
  if (selected)
    free(selected);
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  int focus_lin, focus_col, sel_count = 0;
  int* selected;

  if (!gtk_data)
    return;

  if (num_lin < 0)
    num_lin = 0;

  if (gtk_data->is_virtual && !gtk_data->virtual_model)
  {
    ih->data->num_lin = num_lin;
    return;
  }

  if (!gtk_data->is_virtual && !gtk_data->store)
  {
    ih->data->num_lin = num_lin;
    return;
  }

  gtkTableGetCursorCell(ih, &focus_lin, &focus_col);
  selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  if (focus_lin > num_lin && num_lin > 0)
  {
    GtkTreePath* path = gtk_tree_path_new_from_indices(num_lin - 1, -1);
    GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
    gtk_tree_view_set_cursor(tree_view, path, gtk_tree_view_get_column(tree_view, focus_col - 1), FALSE);
    gtk_tree_path_free(path);
  }

  if (gtk_data->is_virtual)
  {
    GtkTreeModel* model = GTK_TREE_MODEL(gtk_data->virtual_model);

    /* GtkTreeView tracks the row count only through these signals */
    while (ih->data->num_lin < num_lin)
    {
      GtkTreePath* path = gtk_tree_path_new_from_indices(ih->data->num_lin, -1);
      GtkTreeIter iter;
      ih->data->num_lin++;
      if (gtk_tree_model_get_iter(model, &iter, path))
        gtk_tree_model_row_inserted(model, path, &iter);
      gtk_tree_path_free(path);
    }

    while (ih->data->num_lin > num_lin)
    {
      GtkTreePath* path;
      ih->data->num_lin--;
      path = gtk_tree_path_new_from_indices(ih->data->num_lin, -1);
      gtk_tree_model_row_deleted(model, path);
      gtk_tree_path_free(path);
    }

    if (gtk_data->tree_view)
      gtk_widget_queue_draw(gtk_data->tree_view);
  }
  else
  {
    GtkTreeModel* model = GTK_TREE_MODEL(gtk_data->store);
    int current_rows = gtk_tree_model_iter_n_children(model, NULL);

    ih->data->num_lin = current_rows;

    while (ih->data->num_lin < num_lin)
    {
      GtkTreeIter iter;
      int col;

      gtk_list_store_append(gtk_data->store, &iter);
      for (col = 0; col < ih->data->num_col; col++)
        gtk_list_store_set(gtk_data->store, &iter, gtkTableTextModelCol(ih, col), "", -1);
      ih->data->num_lin++;
    }

    while (ih->data->num_lin > num_lin)
    {
      GtkTreeIter iter;
      if (!gtk_tree_model_iter_nth_child(model, &iter, NULL, ih->data->num_lin - 1))
        break;
      gtk_list_store_remove(gtk_data->store, &iter);
      ih->data->num_lin--;
    }
  }

  gtkTableFollowLins(ih, selected, sel_count, num_lin + 1, 0, focus_lin, focus_col);
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  ih->data->num_col++;
  gtkTableRebuildColumns(ih, ih->data->num_col - 1, pos, 0);
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  if (ih->data->num_col < 1)
    return;
  ih->data->num_col--;
  gtkTableRebuildColumns(ih, ih->data->num_col + 1, 0, pos);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data)
    return;

  if (gtk_data->is_virtual)
  {
    GtkTreePath* path;
    GtkTreeIter iter;

    if (pos <= 0 || pos > ih->data->num_lin + 1)
      pos = ih->data->num_lin + 1;

    ih->data->num_lin++;
    if (!gtk_data->virtual_model)
      return;

    path = gtk_tree_path_new_from_indices(pos - 1, -1);
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->virtual_model), &iter, path))
      gtk_tree_model_row_inserted(GTK_TREE_MODEL(gtk_data->virtual_model), path, &iter);
    gtk_tree_path_free(path);
    gtk_widget_queue_draw(gtk_data->tree_view);
    return;
  }

  if (!gtk_data->store)
    return;

  GtkTreeIter iter;

  if (pos <= 0 || pos > ih->data->num_lin + 1)
  {
    gtk_list_store_append(gtk_data->store, &iter);
  }
  else
  {
    /* Insert at position (pos-1 because GTK is 0-based) */
    GtkTreeIter iter_pos;
    GtkTreePath* path = gtk_tree_path_new_from_indices(pos - 1, -1);

    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->store), &iter_pos, path))
    {
      gtk_list_store_insert_before(gtk_data->store, &iter, &iter_pos);
    }
    else
    {
      gtk_list_store_append(gtk_data->store, &iter);
    }

    gtk_tree_path_free(path);
  }

  int col;
  for (col = 0; col < ih->data->num_col; col++)
  {
    gtk_list_store_set(gtk_data->store, &iter, gtkTableTextModelCol(ih, col), "", -1);
  }

  ih->data->num_lin++;
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data)
    return;

  if (pos < 1 || pos > ih->data->num_lin)
    return;

  if (gtk_data->is_virtual)
  {
    int focus_lin, focus_col, sel_count = 0;
    int* selected;
    GtkTreePath* path;

    if (!gtk_data->virtual_model)
    {
      ih->data->num_lin--;
      return;
    }

    gtkTableGetCursorCell(ih, &focus_lin, &focus_col);
    selected = iupdrvTableGetSelectedLins(ih, &sel_count);

    ih->data->num_lin--;
    path = gtk_tree_path_new_from_indices(pos - 1, -1);
    gtk_tree_model_row_deleted(GTK_TREE_MODEL(gtk_data->virtual_model), path);
    gtk_tree_path_free(path);
    gtk_widget_queue_draw(gtk_data->tree_view);

    gtkTableFollowLins(ih, selected, sel_count, pos, -1, focus_lin, focus_col);
    return;
  }

  if (!gtk_data->store)
    return;

  GtkTreeIter iter;
  GtkTreePath* path = gtk_tree_path_new_from_indices(pos - 1, -1);
  int focus_lin, focus_col, sel_count = 0;
  int* selected;

  gtkTableGetCursorCell(ih, &focus_lin, &focus_col);
  selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->store), &iter, path))
  {
    gtk_list_store_remove(gtk_data->store, &iter);
    ih->data->num_lin--;
  }

  gtk_tree_path_free(path);

  gtkTableFollowLins(ih, selected, sel_count, pos, -1, focus_lin, focus_col);
}

/* ========================================================================= */
/* Driver Functions - Cell Operations                                       */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data || !gtk_data->store)
  {
    return;
  }

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
  {
    return;
  }

  GtkTreeIter iter;
  GtkTreePath* path = gtk_tree_path_new_from_indices(lin - 1, -1);

  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->store), &iter, path))
  {
    int model_col = gtkTableTextModelCol(ih, col - 1);
    gtk_list_store_set(gtk_data->store, &iter, model_col, value ? value : "", -1);
  }

  gtk_tree_path_free(path);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data || !gtk_data->store)
    return NULL;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return NULL;

  GtkTreeIter iter;
  GtkTreePath* path = gtk_tree_path_new_from_indices(lin - 1, -1);
  char* value = NULL;

  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->store), &iter, path))
  {
    gchar* gtk_value;
    int model_col = gtkTableTextModelCol(ih, col - 1);
    gtk_tree_model_get(GTK_TREE_MODEL(gtk_data->store), &iter, model_col, &gtk_value, -1);

    if (gtk_value)
    {
      value = iupStrReturnStr(gtk_value);
      g_free(gtk_value);
    }
  }

  gtk_tree_path_free(path);
  return value;
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (!gtk_data || !gtk_data->store)
    return;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  GtkTreeIter iter;
  GtkTreePath* path = gtk_tree_path_new_from_indices(lin - 1, -1);

  if (gtk_tree_model_get_iter(GTK_TREE_MODEL(gtk_data->store), &iter, path))
  {
    int model_col = gtkTableImageModelCol(col - 1);
    GdkPixbuf* pixbuf = NULL;

    if (image)
    {
      pixbuf = (GdkPixbuf*)iupImageGetImage(image, ih, 0, NULL);
      if (pixbuf && ih->data->fit_image)
      {
        int charheight;
        iupdrvFontGetCharSize(ih, NULL, &charheight);
        GdkPixbuf* scaled = iupgtkPixbufFitHeight(pixbuf, charheight + 4);
        if (scaled)
        {
          gtk_list_store_set(gtk_data->store, &iter, model_col, scaled, -1);
          g_object_unref(scaled);
          gtk_tree_path_free(path);
          return;
        }
      }
    }

    gtk_list_store_set(gtk_data->store, &iter, model_col, pixbuf, -1);
  }

  gtk_tree_path_free(path);
}

/* ========================================================================= */
/* Driver Functions - Column Operations                                     */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return;

  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 1);
  if (column)
  {
    gtk_tree_view_column_set_title(column, title ? title : "");
  }
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return NULL;

  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 1);
  if (column)
  {
    const gchar* title = gtk_tree_view_column_get_title(column);
    return iupStrReturnStr(title);
  }

  return NULL;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return;

  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 1);
  if (column)
  {
    /* Explicit width is FIXED so it is honored; USERRESIZE only toggles resizing. */
    gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
    gtk_tree_view_column_set_fixed_width(column, width);
    gtk_tree_view_column_set_resizable(column, ih->data->user_resize ? TRUE : FALSE);
  }
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (col < 1 || col > ih->data->num_col)
    return 0;

  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 1);
  if (column)
  {
    return gtk_tree_view_column_get_width(column);
  }

  return 0;
}

/* ========================================================================= */
/* Driver Functions - Selection                                             */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  GtkTreePath* path = gtk_tree_path_new_from_indices(lin - 1, -1);
  GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col - 1);

  if (column)
  {
    gtk_tree_view_set_cursor(GTK_TREE_VIEW(gtk_data->tree_view), path, column, FALSE);
    gtk_tree_view_scroll_to_cell(GTK_TREE_VIEW(gtk_data->tree_view), path, column, FALSE, 0, 0);
  }

  gtk_tree_path_free(path);
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  GtkTreePath* path;
  GtkTreeViewColumn* column;

  gtk_tree_view_get_cursor(GTK_TREE_VIEW(gtk_data->tree_view), &path, &column);

  if (path)
  {
    int* indices = gtk_tree_path_get_indices(path);
    *lin = indices[0] + 1;  /* 1-based */

    if (column)
    {
      GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
      *col = g_list_index(columns, column) + 1;  /* 1-based */
      g_list_free(columns);
    }
    else
    {
      *col = 1;
    }

    gtk_tree_path_free(path);
  }
  else
  {
    *lin = 1;
    *col = 1;
  }
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeSelection* selection;
  GtkTreePath* path;
  int selected;

  if (lin < 1 || lin > ih->data->num_lin)
    return 0;

  selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(gtk_data->tree_view));
  path = gtk_tree_path_new_from_indices(lin - 1, -1);
  selected = gtk_tree_selection_path_is_selected(selection, path);
  gtk_tree_path_free(path);

  return selected;
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeSelection* selection;
  GtkTreePath* path;

  if (lin < 1 || lin > ih->data->num_lin)
    return;

  selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(gtk_data->tree_view));
  path = gtk_tree_path_new_from_indices(lin - 1, -1);

  if (select)
    gtk_tree_selection_select_path(selection, path);
  else
    gtk_tree_selection_unselect_path(selection, path);

  gtk_tree_path_free(path);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeSelection* selection;
  GList* rows;
  GList* item;
  int* lins;
  int i = 0;

  *count = 0;

  selection = gtk_tree_view_get_selection(GTK_TREE_VIEW(gtk_data->tree_view));
  rows = gtk_tree_selection_get_selected_rows(selection, NULL);
  if (!rows)
    return NULL;

  lins = (int*)malloc(sizeof(int) * g_list_length(rows));

  for (item = rows; item; item = item->next)
  {
    int* indices = gtk_tree_path_get_indices((GtkTreePath*)item->data);
    lins[i++] = indices[0] + 1;
  }

  g_list_free_full(rows, (GDestroyNotify)gtk_tree_path_free);

  *count = i;
  return lins;
}

/* ========================================================================= */
/* Driver Functions - Scrolling                                             */
/* ========================================================================= */

static void gtkTableApplyShow(Ihandle* ih, int lin, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  GtkAdjustment* hadj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  GdkRectangle rect, visible;
  GtkTreePath* path;
  int tx, ty;

  if (lin < 1 || lin > ih->data->num_lin || col < 1 || col > ih->data->num_col)
    return;

  path = gtk_tree_path_new_from_indices(lin - 1, -1);
  gtk_tree_view_get_background_area(tree_view, path, gtk_tree_view_get_column(tree_view, col - 1), &rect);
  gtk_tree_path_free(path);
  gtk_tree_view_convert_bin_window_to_tree_coords(tree_view, rect.x, rect.y, &tx, &ty);
  gtk_tree_view_get_visible_rect(tree_view, &visible);

  if (ty < visible.y)
    gtk_adjustment_set_value(vadj, ty);
  else if (ty + rect.height > visible.y + visible.height)
    gtk_adjustment_set_value(vadj, ty + rect.height - visible.height);

  if (tx < visible.x)
    gtk_adjustment_set_value(hadj, tx);
  else if (tx + rect.width > visible.x + visible.width)
    gtk_adjustment_set_value(hadj, tx + rect.width - visible.width);
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  GtkTreePath* start = NULL;
  double left;
  int c;

  *lin = 0;
  *col = 0;

  if (!gtk_tree_view_get_visible_range(tree_view, &start, NULL))
    return;

  *lin = gtk_tree_path_get_indices(start)[0] + 1;

  left = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)));
  *col = ih->data->num_col;
  for (c = 1; c <= ih->data->num_col; c++)
  {
    GtkTreeViewColumn* column = gtk_tree_view_get_column(tree_view, c - 1);
    GdkRectangle rect;
    if (!column || !gtk_tree_view_column_get_visible(column))
      continue;
    gtk_tree_view_get_background_area(tree_view, start, column, &rect);
    if (rect.x + rect.width > left)
    {
      *col = c;
      break;
    }
  }
  gtk_tree_path_free(start);
}

static void gtkTableApplyOrigin(Ihandle* ih, int lin, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  GtkTreePath* path;
  GtkTreeViewColumn* column = NULL;
  GdkRectangle rect;
  int tx, ty;
  int set_lin = (lin > 0 && lin <= ih->data->num_lin);

  if (!set_lin)
    lin = 1;
  if (col > 0 && col <= ih->data->num_col)
    column = gtk_tree_view_get_column(tree_view, col - 1);

  path = gtk_tree_path_new_from_indices(lin - 1, -1);
  gtk_tree_view_get_background_area(tree_view, path, column, &rect);
  gtk_tree_view_convert_bin_window_to_tree_coords(tree_view, rect.x, rect.y, &tx, &ty);
  gtk_tree_path_free(path);

  if (column)
    gtk_adjustment_set_value(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), tx);
  if (set_lin)
    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win)), ty);
}

static int gtkTableLaidOut(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  GtkTreeView* tree_view = GTK_TREE_VIEW(gtk_data->tree_view);
  GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(gtk_data->scrolled_win));
  GdkRectangle rect;
  GtkTreePath* path;
  int tx, ty;

  if (gtk_adjustment_get_page_size(vadj) <= 0)
    return 0;
  if (ih->data->num_lin < 1)
    return 1;

  path = gtk_tree_path_new_from_indices(ih->data->num_lin - 1, -1);
  gtk_tree_view_get_background_area(tree_view, path, NULL, &rect);
  gtk_tree_path_free(path);
  gtk_tree_view_convert_bin_window_to_tree_coords(tree_view, rect.x, rect.y, &tx, &ty);
  return ty + rect.height <= gtk_adjustment_get_upper(vadj);
}

static void gtkTableDropPending(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPGTK_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPGTK_TABLE_ORIGIN", NULL);
  iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", NULL);
}

static void gtkTableMarkPending(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  if (!gtkTableLaidOut(ih))
  {
    iupAttribSetStrf(ih, "_IUPGTK_TABLE_SHOW", "%d:%d", lin, col);
    gtkTableMarkPending(ih);
    return;
  }
  gtkTableDropPending(ih);
  gtkTableApplyShow(ih, lin, col);
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  if (!gtkTableLaidOut(ih))
  {
    int old_lin = 0, old_col = 0;
    iupStrToIntInt(iupAttribGet(ih, "_IUPGTK_TABLE_ORIGIN"), &old_lin, &old_col, ':');
    iupAttribSetStrf(ih, "_IUPGTK_TABLE_ORIGIN", "%d:%d", lin ? lin : old_lin, col ? col : old_col);
    gtkTableMarkPending(ih);
    return;
  }
  gtkTableDropPending(ih);
  gtkTableApplyOrigin(ih, lin, col);
}

static gboolean gtkTableApplyPending(gpointer data)
{
  Ihandle* ih = (Ihandle*)data;
  int lin, col;

  if (!iupObjectCheck(ih))
    return G_SOURCE_REMOVE;

  iupAttribSet(ih, "_IUPGTK_TABLE_PENDING_IDLE", NULL);

  if (iupStrToIntInt(iupAttribGet(ih, "_IUPGTK_TABLE_SHOW"), &lin, &col, ':') == 2)
    gtkTableApplyShow(ih, lin, col);
  if (iupStrToIntInt(iupAttribGet(ih, "_IUPGTK_TABLE_ORIGIN"), &lin, &col, ':') == 2)
    gtkTableApplyOrigin(ih, lin, col);
  iupAttribSet(ih, "_IUPGTK_TABLE_SHOW", NULL);
  iupAttribSet(ih, "_IUPGTK_TABLE_ORIGIN", NULL);

  if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
  return G_SOURCE_REMOVE;
}

static void gtkTableAdjustmentChanged(GtkAdjustment* adjustment, Ihandle* ih)
{
  (void)adjustment;

  if (!gtkTableLaidOut(ih) || iupAttribGet(ih, "_IUPGTK_TABLE_PENDING_IDLE") ||
      (!iupAttribGet(ih, "_IUPGTK_TABLE_SHOW") && !iupAttribGet(ih, "_IUPGTK_TABLE_ORIGIN")))
    return;

  /* low priority runs after the tree view has validated its rows, so the scroll range is final */
  iupAttribSet(ih, "_IUPGTK_TABLE_PENDING_IDLE", "1");
  g_idle_add_full(G_PRIORITY_LOW, gtkTableApplyPending, ih, NULL);
}

/* ========================================================================= */
/* Driver Functions - Display                                               */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  gtk_widget_queue_draw(gtk_data->tree_view);
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
  (void)lin;
  (void)col;

  gtk_widget_queue_draw(gtk_data->tree_view);
}

#if !GTK_CHECK_VERSION(3, 0, 0)
/* GTK 2 strokes each vertical grid line over the whole tree height on every expose */
static gboolean gtkTableVerticalGridExpose(GtkWidget* widget, GdkEventExpose* event, Ihandle* ih)
{
  GtkTreeView* tree_view = GTK_TREE_VIEW(widget);
  GList* columns, *list;
  gint line_width = 1, x = 0, n = 0, i = 0;
  gchar* pattern = NULL;
  cairo_t* cr;

  if (!iupAttribGet(ih, "_IUPGTK_TABLE_VGRID") || event->window != gtk_tree_view_get_bin_window(tree_view))
    return FALSE;

  gtk_widget_style_get(widget, "grid-line-width", &line_width, "grid-line-pattern", &pattern, NULL);

  cr = gdk_cairo_create(event->window);
  cairo_set_source_rgb(cr, 0, 0, 0);
  cairo_set_line_width(cr, line_width);
  if (pattern && pattern[0])
  {
    double dashes[2];
    dashes[0] = pattern[0];
    dashes[1] = pattern[1];
    cairo_set_dash(cr, dashes, 2, 0.5 + event->area.y);
  }
  g_free(pattern);

  columns = gtk_tree_view_get_columns(tree_view);
  for (list = columns; list; list = list->next)
  {
    if (gtk_tree_view_column_get_visible(GTK_TREE_VIEW_COLUMN(list->data)))
      n++;
  }
  for (list = columns; list && i < n - 1; list = list->next)
  {
    GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(list->data);
    if (!gtk_tree_view_column_get_visible(column))
      continue;
    i++;
    x += gtk_tree_view_column_get_width(column);
    cairo_move_to(cr, x - 1 + 0.5, event->area.y + 0.5);
    cairo_line_to(cr, x - 1 + 0.5, event->area.y + event->area.height + 0.5);
  }
  g_list_free(columns);

  cairo_stroke(cr);
  cairo_destroy(cr);
  return FALSE;
}
#endif

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

#if GTK_CHECK_VERSION(3, 0, 0)
  gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(gtk_data->tree_view), show ? GTK_TREE_VIEW_GRID_LINES_BOTH : GTK_TREE_VIEW_GRID_LINES_NONE);
#else
  if (!iupAttribGet(ih, "_IUPGTK_TABLE_VGRID_CB"))
  {
    g_signal_connect_after(G_OBJECT(gtk_data->tree_view), "expose-event", G_CALLBACK(gtkTableVerticalGridExpose), ih);
    iupAttribSet(ih, "_IUPGTK_TABLE_VGRID_CB", "1");
  }
  iupAttribSet(ih, "_IUPGTK_TABLE_VGRID", show ? "1" : NULL);
  gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(gtk_data->tree_view), show ? GTK_TREE_VIEW_GRID_LINES_HORIZONTAL : GTK_TREE_VIEW_GRID_LINES_NONE);
  gtk_widget_queue_draw(gtk_data->tree_view);
#endif
}

static int gtk3_table_row_height_nogrid = -1;
static int gtk3_table_row_height_grid = -1;
static int gtk3_table_header_height = -1;

static void gtk3TableMeasureRowMetrics(Ihandle* ih, int with_grid)
{
  int* row_height_ptr = with_grid ? &gtk3_table_row_height_grid : &gtk3_table_row_height_nogrid;
  if (*row_height_ptr >= 0 && gtk3_table_header_height >= 0)
    return;

  GtkWidget* temp_window = gtk_offscreen_window_new();
  GtkListStore* store = gtk_list_store_new(1, G_TYPE_STRING);
  GtkWidget* tree_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));

  GtkCellRenderer* renderer = gtk_cell_renderer_text_new();
  (void)renderer;
  GtkTreeViewColumn* column = gtk_tree_view_column_new_with_attributes(
    "Test", renderer, "text", 0, NULL);
  gtk_tree_view_append_column(GTK_TREE_VIEW(tree_view), column);

  GtkTreeIter iter;
  gtk_list_store_append(store, &iter);
  gtk_list_store_set(store, &iter, 0, "X", -1);
  gtk_list_store_append(store, &iter);
  gtk_list_store_set(store, &iter, 0, "X", -1);

  if (with_grid)
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(tree_view), GTK_TREE_VIEW_GRID_LINES_BOTH);

  gtk_container_add(GTK_CONTAINER(temp_window), tree_view);
  gtk_widget_show_all(temp_window);
  gtk_widget_realize(temp_window);
  gtk_widget_realize(tree_view);

  /* Measure row height by comparing Y positions of row 0 and row 1 */
  {
    GtkTreePath* path0 = gtk_tree_path_new_from_string("0");
    GtkTreePath* path1 = gtk_tree_path_new_from_string("1");
    GdkRectangle rect0, rect1;

    gtk_tree_view_get_background_area(GTK_TREE_VIEW(tree_view), path0, NULL, &rect0);
    gtk_tree_view_get_background_area(GTK_TREE_VIEW(tree_view), path1, NULL, &rect1);

    *row_height_ptr = rect1.y - rect0.y;

    gtk_tree_path_free(path0);
    gtk_tree_path_free(path1);
  }

  if (*row_height_ptr <= 0)
  {
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    *row_height_ptr = charheight + 4 + (with_grid ? 1 : 0);
  }

  if (gtk3_table_header_height < 0)
  {
#if GTK_CHECK_VERSION(3, 0, 0)
    GtkWidget* header_button = gtk_tree_view_column_get_button(column);
    if (header_button)
    {
      GtkRequisition req;
      gtk_widget_get_preferred_size(header_button, NULL, &req);
      gtk3_table_header_height = req.height;
    }
    else
    {
      gtk3_table_header_height = *row_height_ptr + 4;
    }
#else
    int charheight;
    iupdrvFontGetCharSize(ih, NULL, &charheight);
    gtk3_table_header_height = charheight + 8;
#endif
  }

  /* Clean up */
  g_object_unref(store);
  gtk_widget_destroy(temp_window);
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (gtk_data && gtk_data->tree_view)
  {
    GtkTreeModel* model = gtk_tree_view_get_model(GTK_TREE_VIEW(gtk_data->tree_view));
    int row_count = model ? gtk_tree_model_iter_n_children(model, NULL) : 0;

    if (row_count >= 2)
    {
      GtkTreePath* path0 = gtk_tree_path_new_from_string("0");
      GtkTreePath* path1 = gtk_tree_path_new_from_string("1");
      GdkRectangle rect0, rect1;

      gtk_tree_view_get_background_area(GTK_TREE_VIEW(gtk_data->tree_view), path0, NULL, &rect0);
      gtk_tree_view_get_background_area(GTK_TREE_VIEW(gtk_data->tree_view), path1, NULL, &rect1);

      int row_height = rect1.y - rect0.y;

      gtk_tree_path_free(path0);
      gtk_tree_path_free(path1);

      if (row_height > 0)
        return row_height;
    }
  }

  int with_grid = iupAttribGetBoolean(ih, "SHOWGRID");
  gtk3TableMeasureRowMetrics(ih, with_grid);
  return with_grid ? gtk3_table_row_height_grid : gtk3_table_row_height_nogrid;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

#if GTK_CHECK_VERSION(3, 0, 0)
  if (gtk_data && gtk_data->tree_view)
  {
    GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));
    if (columns)
    {
      GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(columns->data);
      GtkWidget* button = gtk_tree_view_column_get_button(column);
      if (button)
      {
        GtkRequisition req;
        gtk_widget_get_preferred_size(button, NULL, &req);
        g_list_free(columns);
        return req.height;
      }
      g_list_free(columns);
    }
  }
#else
  (void)gtk_data;
#endif

  gtk3TableMeasureRowMetrics(ih, iupAttribGetBoolean(ih, "SHOWGRID"));
  return gtk3_table_header_height;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  int sb_size = iupdrvGetScrollbarSize();

  *w += sb_size;

  *h += 2;

  /* Add horizontal scrollbar height when VISIBLECOLUMNS causes it to appear */
  int visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  if (visiblecolumns > 0 && ih->data->num_col > visiblecolumns)
    *h += sb_size;
}

/* ========================================================================= */
/* Attribute Handlers                                                        */
/* ========================================================================= */

static int gtkTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
    ih->data->sortable = 0;

  if (ih->handle)
  {
    IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
    if (gtk_data && gtk_data->tree_view)
    {
      GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));

      for (GList* l = columns; l != NULL; l = l->next)
      {
        GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(l->data);

        if (ih->data->sortable)
        {
          /* Manual sort on click (no GtkTreeSortable auto-sort); handler connected at map */
          gtk_tree_view_column_set_sort_column_id(column, -1);
          gtk_tree_view_column_set_clickable(column, TRUE);
        }
        else
        {
          gtk_tree_view_column_set_sort_column_id(column, -1);
          gtk_tree_view_column_set_clickable(column, FALSE);
        }
      }

      g_list_free(columns);

      if (!ih->data->sortable)
      {
        gtk_data->sort_column = 0;
        gtkTableShowSortSign(ih, 0, 0);
      }
    }
  }
  return 0; /* do not store in hash table */
}

static int gtkTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;

  if (ih->handle)
  {
    IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);
    if (gtk_data && gtk_data->tree_view)
    {
      GList* columns = gtk_tree_view_get_columns(GTK_TREE_VIEW(gtk_data->tree_view));

      for (GList* l = columns; l != NULL; l = l->next)
      {
        GtkTreeViewColumn* column = GTK_TREE_VIEW_COLUMN(l->data);
        gtk_tree_view_column_set_reorderable(column, ih->data->allow_reorder);
      }

      g_list_free(columns);
    }
  }
  return 0; /* do not store in hash table */
}

static int gtkTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  IgtkTableData* gtk_data = IGTK_TABLE_DATA(ih);

  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;

  if (!gtk_data || !gtk_data->tree_view)
    return 0;

  int col;
  for (col = 0; col < ih->data->num_col; col++)
  {
    GtkTreeViewColumn* column = gtk_tree_view_get_column(GTK_TREE_VIEW(gtk_data->tree_view), col);
    if (column)
    {
      if (ih->data->user_resize)
      {
        gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_AUTOSIZE);
        gtk_tree_view_column_set_resizable(column, TRUE);
      }
      else
      {
        if (gtk_tree_view_column_get_fixed_width(column) > 0)
        {
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_FIXED);
          gtk_tree_view_column_set_resizable(column, FALSE);
        }
        else
        {
          gtk_tree_view_column_set_sizing(column, GTK_TREE_VIEW_COLUMN_AUTOSIZE);
          gtk_tree_view_column_set_resizable(column, FALSE);
        }
      }
    }
  }

  return 0; /* do not store in hash table */
}

/* ========================================================================= */
/* Driver Class Initialization                                              */
/* ========================================================================= */

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = gtkTableMapMethod;
  ic->UnMap = gtkTableUnMapMethod;
  ic->LayoutUpdate = gtkTableLayoutUpdateMethod;

  iupClassRegisterAttribute(ic, "SIZE", NULL, NULL, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NOT_MAPPED);

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", NULL, gtkTableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", NULL, gtkTableSetAllowReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", NULL, gtkTableSetUserResizeAttrib);
}
