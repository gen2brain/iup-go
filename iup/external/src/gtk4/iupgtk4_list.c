/** \file
 * \brief List Control for GTK4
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
#include "iup_mask.h"
#include "iup_image.h"
#include "iup_list.h"

#include "iupgtk4_drv.h"


/* ========================================================================= */
/* List Item Data Object for GListModel                                     */
/* ========================================================================= */

#define IUP_TYPE_LIST_ITEM (iup_list_item_get_type())
#define IUP_LIST_ITEM(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), IUP_TYPE_LIST_ITEM, IupListItem))

typedef struct _IupListItem IupListItem;
typedef struct _IupListItemClass IupListItemClass;

struct _IupListItem
{
  GObject parent;
  gchar* text;
  GdkTexture* image;
  gboolean enabled;
  gpointer user_data;
  guint update_count;
};

struct _IupListItemClass
{
  GObjectClass parent_class;
};

enum {
  ITEM_PROP_0,
  ITEM_PROP_TEXT,
  ITEM_PROP_IMAGE,
  ITEM_PROP_ENABLED,
  ITEM_PROP_UPDATE,
  ITEM_N_PROPS
};

static GParamSpec* item_props[ITEM_N_PROPS] = { NULL, };

GType iup_list_item_get_type(void);
G_DEFINE_TYPE(IupListItem, iup_list_item, G_TYPE_OBJECT)

static void iup_list_item_finalize(GObject* object)
{
  IupListItem* item = IUP_LIST_ITEM(object);

  g_free(item->text);
  if (item->image)
    g_object_unref(item->image);

  G_OBJECT_CLASS(iup_list_item_parent_class)->finalize(object);
}

static void iup_list_item_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec)
{
  IupListItem* item = IUP_LIST_ITEM(object);

  switch (prop_id)
  {
    case ITEM_PROP_TEXT:
      g_value_set_string(value, item->text);
      break;
    case ITEM_PROP_IMAGE:
      g_value_set_object(value, item->image);
      break;
    case ITEM_PROP_ENABLED:
      g_value_set_boolean(value, item->enabled);
      break;
    case ITEM_PROP_UPDATE:
      g_value_set_uint(value, item->update_count);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
  }
}

static void iup_list_item_set_property(GObject* object, guint prop_id, const GValue* value, GParamSpec* pspec)
{
  IupListItem* item = IUP_LIST_ITEM(object);

  switch (prop_id)
  {
    case ITEM_PROP_TEXT:
      g_free(item->text);
      item->text = g_value_dup_string(value);
      item->update_count++;
      g_object_notify_by_pspec(object, item_props[ITEM_PROP_UPDATE]);
      break;
    case ITEM_PROP_IMAGE:
      if (item->image)
        g_object_unref(item->image);
      item->image = g_value_dup_object(value);
      item->update_count++;
      g_object_notify_by_pspec(object, item_props[ITEM_PROP_UPDATE]);
      break;
    case ITEM_PROP_ENABLED:
      item->enabled = g_value_get_boolean(value);
      item->update_count++;
      g_object_notify_by_pspec(object, item_props[ITEM_PROP_UPDATE]);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
  }
}

static void iup_list_item_init(IupListItem* item)
{
  item->text = g_strdup("");
  item->image = NULL;
  item->enabled = TRUE;
  item->user_data = NULL;
  item->update_count = 0;
}

static void iup_list_item_class_init(IupListItemClass* klass)
{
  GObjectClass* object_class = G_OBJECT_CLASS(klass);

  object_class->finalize = iup_list_item_finalize;
  object_class->get_property = iup_list_item_get_property;
  object_class->set_property = iup_list_item_set_property;

  item_props[ITEM_PROP_TEXT] = g_param_spec_string("text", "Text", "Item text", "", G_PARAM_READWRITE);
  item_props[ITEM_PROP_IMAGE] = g_param_spec_object("image", "Image", "Item image", GDK_TYPE_TEXTURE, G_PARAM_READWRITE);
  item_props[ITEM_PROP_ENABLED] = g_param_spec_boolean("enabled", "Enabled", "Item enabled state", TRUE, G_PARAM_READWRITE);
  item_props[ITEM_PROP_UPDATE] = g_param_spec_uint("update", "Update", "Update counter", 0, G_MAXUINT, 0, G_PARAM_READABLE);

  g_object_class_install_properties(object_class, ITEM_N_PROPS, item_props);
}

static IupListItem* iup_list_item_new(const char* text)
{
  IupListItem* item = g_object_new(IUP_TYPE_LIST_ITEM, NULL);
  if (text)
  {
    g_free(item->text);
    item->text = g_strdup(text);
  }
  return item;
}

static void iup_list_item_set_text(IupListItem* item, const char* text)
{
  if (!item)
    return;

  g_object_set(item, "text", text ? text : "", NULL);
}

static const char* iup_list_item_get_text(IupListItem* item)
{
  return item ? item->text : NULL;
}

static void iup_list_item_set_image(IupListItem* item, GdkTexture* image)
{
  if (!item)
    return;

  g_object_set(item, "image", image, NULL);
}

static GdkTexture* iup_list_item_get_image(IupListItem* item)
{
  return item ? item->image : NULL;
}

static void iup_list_item_set_enabled(IupListItem* item, gboolean enabled)
{
  if (!item)
    return;

  g_object_set(item, "enabled", enabled, NULL);
}

static gboolean iup_list_item_get_enabled(IupListItem* item)
{
  return item ? item->enabled : FALSE;
}

static void iup_list_item_set_user_data(IupListItem* item, gpointer data)
{
  if (item)
    item->user_data = data;
}

static gpointer iup_list_item_get_user_data(IupListItem* item)
{
  return item ? item->user_data : NULL;
}

typedef struct _IupGtk4VirtualListModel IupGtk4VirtualListModel;
typedef struct _IupGtk4VirtualListModelClass IupGtk4VirtualListModelClass;

struct _IupGtk4VirtualListModel
{
  GObject parent;
  Ihandle* ih;
  guint count;  /* Model's own count for change notifications */
};

struct _IupGtk4VirtualListModelClass
{
  GObjectClass parent_class;
};

GType iup_gtk4_virtual_list_model_get_type(void);
#define IUP_TYPE_GTK4_VIRTUAL_LIST_MODEL (iup_gtk4_virtual_list_model_get_type())
#define IUP_GTK4_VIRTUAL_LIST_MODEL(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), IUP_TYPE_GTK4_VIRTUAL_LIST_MODEL, IupGtk4VirtualListModel))

static void iup_gtk4_virtual_list_model_iface_init(GListModelInterface* iface);

G_DEFINE_TYPE_WITH_CODE(IupGtk4VirtualListModel, iup_gtk4_virtual_list_model, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(G_TYPE_LIST_MODEL, iup_gtk4_virtual_list_model_iface_init))

static void iup_gtk4_virtual_list_model_init(IupGtk4VirtualListModel* model)
{
  model->ih = NULL;
  model->count = 0;
}

static void iup_gtk4_virtual_list_model_class_init(IupGtk4VirtualListModelClass* klass)
{
  (void)klass;
}

static GType iup_gtk4_virtual_list_model_get_item_type(GListModel* list)
{
  (void)list;
  return IUP_TYPE_LIST_ITEM;
}

static guint iup_gtk4_virtual_list_model_get_n_items(GListModel* list)
{
  IupGtk4VirtualListModel* model;

  if (!IUP_GTK4_VIRTUAL_LIST_MODEL(list))
    return 0;

  model = IUP_GTK4_VIRTUAL_LIST_MODEL(list);
  return model->count;
}

static gpointer iup_gtk4_virtual_list_model_get_item(GListModel* list, guint position)
{
  IupGtk4VirtualListModel* model;
  char* text;
  IupListItem* item;

  if (!IUP_GTK4_VIRTUAL_LIST_MODEL(list))
    return NULL;

  model = IUP_GTK4_VIRTUAL_LIST_MODEL(list);

  if (!model->ih || position >= model->count)
    return NULL;

  text = iupListGetItemValueCb(model->ih, position + 1);  /* 1-based */
  item = iup_list_item_new(text ? text : "");

  if (model->ih->data->show_image)
  {
    char* image_name = iupListGetItemImageCb(model->ih, position + 1);
    if (image_name)
    {
      GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(image_name, model->ih, 0, NULL);
      if (paintable)
      {
        GdkTexture* texture = GDK_TEXTURE(paintable);
        iup_list_item_set_image(item, texture);
      }
    }
  }

  return item;
}

static void iup_gtk4_virtual_list_model_iface_init(GListModelInterface* iface)
{
  iface->get_item_type = iup_gtk4_virtual_list_model_get_item_type;
  iface->get_n_items = iup_gtk4_virtual_list_model_get_n_items;
  iface->get_item = iup_gtk4_virtual_list_model_get_item;
}

static IupGtk4VirtualListModel* iup_gtk4_virtual_list_model_new(Ihandle* ih)
{
  IupGtk4VirtualListModel* model = g_object_new(IUP_TYPE_GTK4_VIRTUAL_LIST_MODEL, NULL);
  model->ih = ih;
  model->count = ih->data->item_count;
  return model;
}

static void iup_gtk4_virtual_list_model_set_count(IupGtk4VirtualListModel* model, int new_count)
{
  guint old_count = model->count;
  if (old_count != (guint)new_count)
  {
    model->count = new_count;
    g_list_model_items_changed(G_LIST_MODEL(model), 0, old_count, new_count);
  }
}

/* ========================================================================= */

static GListStore* gtk4ListGetGListStore(Ihandle* ih)
{
  return (GListStore*)iupAttribGet(ih, "_IUPGTK4_GLISTSTORE");
}

static void gtk4ListSetGListStore(Ihandle* ih, GListStore* store)
{
  iupAttribSet(ih, "_IUPGTK4_GLISTSTORE", (char*)store);
}

static GListModel* gtk4ListGetListModel(Ihandle* ih)
{
  if (ih->data->is_virtual)
    return G_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_VIRTUAL_MODEL"));
  else
    return G_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_GLISTSTORE"));
}

static GtkSelectionModel* gtk4ListGetSelectionModel(Ihandle* ih)
{
  return (GtkSelectionModel*)iupAttribGet(ih, "_IUPGTK4_SELECTIONMODEL");
}

static void gtk4ListSetSelectionModel(Ihandle* ih, GtkSelectionModel* model)
{
  iupAttribSet(ih, "_IUPGTK4_SELECTIONMODEL", (char*)model);
}

static GtkListItemFactory* gtk4ListGetFactory(Ihandle* ih)
{
  return (GtkListItemFactory*)iupAttribGet(ih, "_IUPGTK4_FACTORY");
}

static void gtk4ListSetFactory(Ihandle* ih, GtkListItemFactory* factory)
{
  iupAttribSet(ih, "_IUPGTK4_FACTORY", (char*)factory);
}

static int gtk4_list_item_spacing = -1;
static int gtk4_list_item_height = -1;

IUP_SDK_API void iupdrvListAddItemSpace(Ihandle* ih, int* h)
{
  if (gtk4_list_item_spacing == -1)
  {
    GtkWidget* listbox = gtk_list_box_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget* label = gtk_label_new("Wg");
    PangoFontDescription* fontdesc = (PangoFontDescription*)iupgtk4GetPangoFontDescAttrib(ih);
    int char_height, row_height;

    if (fontdesc)
    {
      PangoAttrList* attrs = pango_attr_list_new();
      pango_attr_list_insert(attrs, pango_attr_font_desc_new(fontdesc));
      gtk_label_set_attributes(GTK_LABEL(label), attrs);
      pango_attr_list_unref(attrs);
    }

    gtk_box_append(GTK_BOX(box), label);
    gtk_list_box_append(GTK_LIST_BOX(listbox), box);
    g_object_ref_sink(listbox);
    gtk_widget_measure(gtk_widget_get_parent(box), GTK_ORIENTATION_VERTICAL, -1, NULL, &row_height, NULL, NULL);
    g_object_unref(listbox);

    iupdrvFontGetCharSize(ih, NULL, &char_height);
    gtk4_list_item_spacing = row_height - char_height;
    if (gtk4_list_item_spacing < 0)
      gtk4_list_item_spacing = 0;
    gtk4_list_item_height = char_height + gtk4_list_item_spacing;
  }

  *h += gtk4_list_item_spacing;
}

IUP_SDK_API void iupdrvListAddBorders(Ihandle* ih, int* w, int* h)
{
  static int editbox_border_x = -1, editbox_border_y = -1, editbox_entry_natural_height = -1;
  static int dropdown_border_x = -1, dropdown_border_y = -1;
  static int dropdown_editbox_border_x = -1, dropdown_editbox_border_y = -1;
  static int scrolled_window_frame_border = -1;
  static int css_frame_border_compensation = -1;

  int border_size = 2 * 5;
  int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");

  if (scrolled_window_frame_border == -1)
  {
    /* GTK4 scrolled_window has no internal overhead, only external CSS border */
    scrolled_window_frame_border = 2;
  }
  if (css_frame_border_compensation == -1)
  {
    css_frame_border_compensation = 2;  /* 1px top + 1px bottom */
  }

  (*w) += border_size;

  if (!ih->data->is_dropdown && !ih->data->has_editbox && visiblelines > 0)
  {
    (*h) += css_frame_border_compensation;
  }
  else
  {
    (*h) += border_size;
  }

  /* GtkBox with 4px spacing between image and text */
  if (ih->data->show_image)
    (*w) += 4;

  if (ih->data->is_dropdown)
  {
    if (dropdown_border_x == -1)
    {
      static const char* const sample[] = {"XXXXXXXXXXXXXXXX", NULL};
      GtkWidget* temp_window = gtk_window_new();
      GtkWidget* temp_combo = gtk_drop_down_new_from_strings(sample);
      GtkWidget* temp_label = gtk_label_new(sample[0]);
      int nat_w, nat_h, label_w, label_h;

      gtk_window_set_child(GTK_WINDOW(temp_window), temp_combo);
      gtk_widget_measure(temp_combo, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &nat_w, NULL, NULL);
      gtk_widget_measure(temp_combo, GTK_ORIENTATION_VERTICAL, -1, NULL, &nat_h, NULL, NULL);
      gtk_widget_measure(temp_label, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &label_w, NULL, NULL);
      gtk_widget_measure(temp_label, GTK_ORIENTATION_VERTICAL, -1, NULL, &label_h, NULL, NULL);

      dropdown_border_x = nat_w - label_w - border_size - iupdrvGetScrollbarSize();
      if (dropdown_border_x < 0) dropdown_border_x = 0;

      dropdown_border_y = nat_h - label_h - border_size;

      gtk_window_destroy(GTK_WINDOW(temp_window));
      g_object_ref_sink(temp_label);
      g_object_unref(temp_label);
    }

    if (ih->data->has_editbox)
    {
      if (dropdown_editbox_border_x == -1)
      {
        GtkWidget* temp_entry = gtk_entry_new();
        gtk_editable_set_width_chars(GTK_EDITABLE(temp_entry), 1);
        GtkWidget* temp_dropdown = gtk_drop_down_new(NULL, NULL);
        GtkWidget* temp_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        int vbox_nat_w, vbox_nat_h;
        int char_width, char_height;
        int sb_size = iupdrvGetScrollbarSize();

        gtk_box_append(GTK_BOX(temp_vbox), temp_entry);
        gtk_box_append(GTK_BOX(temp_vbox), temp_dropdown);

        gtk_widget_measure(temp_vbox, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &vbox_nat_w, NULL, NULL);
        gtk_widget_measure(temp_vbox, GTK_ORIENTATION_VERTICAL, -1, NULL, &vbox_nat_h, NULL, NULL);

        iupdrvFontGetCharSize(ih, &char_width, &char_height);

        {
          int dd_nat_w, dd_nat_h;
          gtk_widget_measure(temp_dropdown, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &dd_nat_w, NULL, NULL);
          gtk_widget_measure(temp_dropdown, GTK_ORIENTATION_VERTICAL, -1, NULL, &dd_nat_h, NULL, NULL);

          /* X: use dropdown width (entry stretches to fill, dropdown has fixed arrow) */
          dropdown_editbox_border_x = dd_nat_w - char_width - border_size - sb_size;
          if (dropdown_editbox_border_x < 0) dropdown_editbox_border_x = 0;

          /* Y: use VBox height (entry + dropdown stacked) */
          dropdown_editbox_border_y = vbox_nat_h - char_height - border_size;
          if (dropdown_editbox_border_y < 0) dropdown_editbox_border_y = 0;
        }

        g_object_ref_sink(temp_vbox);
        g_object_unref(temp_vbox);
      }
      (*w) += dropdown_editbox_border_x;
      (*h) += dropdown_editbox_border_y;
    }
    else
    {
      (*w) += dropdown_border_x;
      (*h) += dropdown_border_y;
    }
  }
  else
  {
    int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");

    if (ih->data->has_editbox)
    {
      if (editbox_border_x == -1 || editbox_border_y == -1)
      {
        GtkWidget* temp_entry = gtk_entry_new();

        int min_w, nat_w, min_h, nat_h;

        gtk_widget_measure(temp_entry, GTK_ORIENTATION_HORIZONTAL, -1, &min_w, &nat_w, NULL, NULL);
        gtk_widget_measure(temp_entry, GTK_ORIENTATION_VERTICAL, -1, &min_h, &nat_h, NULL, NULL);

        editbox_entry_natural_height = nat_h;
        editbox_border_x = 0;
        /* Entry height + small gap for VBox spacing between entry and list */
        int entry_gap = 3;
        editbox_border_y = editbox_entry_natural_height + entry_gap;

        g_object_ref_sink(temp_entry);
        g_object_unref(temp_entry);
      }

      (*w) += editbox_border_x;

      if (visiblelines > 0)
      {
        /* with EDITBOX, VISIBLELINES counts the entry line */
        int char_width, char_height;
        iupdrvFontGetCharSize(ih, &char_width, &char_height);

        int iup_item_height = char_height;
        iupdrvListAddItemSpace(ih, &iup_item_height);

        int list_items = visiblelines - 1;
        if (list_items < 1) list_items = 1;

        int iup_total = iup_item_height * visiblelines;

        int list_part_h = iup_item_height * list_items;
        int needed_total = editbox_entry_natural_height + list_part_h + scrolled_window_frame_border;

        int current_total = iup_total + border_size;
        int adjustment = needed_total - current_total;

        (*h) += adjustment;
      }
      else
      {
        (*h) += editbox_border_y;
      }

      if (ih->data->sb && !visiblelines)
      {
        (*h) += iupdrvGetScrollbarSize();
      }
    }
    else if (ih->data->sb && !visiblelines)
    {
      (*h) += iupdrvGetScrollbarSize();
    }
  }
}

static int gtk4ListConvertXYToPos(Ihandle* ih, int x, int y)
{
  if (!ih->data->is_dropdown)
  {
    GListStore* store = gtk4ListGetGListStore(ih);

    if (store)
    {
      GtkWidget* picked = gtk_widget_pick(ih->handle, x, y, GTK_PICK_DEFAULT);
      if (picked)
      {
        /* Live position via the box's GtkListItem; cached position+1 would go stale on model shifts. */
        GtkWidget* current = picked;
        int depth = 0;
        while (current && current != ih->handle)
        {
          const char* type_name = G_OBJECT_TYPE_NAME(current);
          GtkWidget* box = NULL;

          if (strcmp(type_name, "GtkListItemWidget") == 0)
          {
            GtkWidget* child = gtk_widget_get_first_child(current);
            if (child && strcmp(G_OBJECT_TYPE_NAME(child), "GtkBox") == 0)
              box = child;
          }
          else if (strcmp(type_name, "GtkBox") == 0)
          {
            box = current;
          }

          if (box)
          {
            GtkListItem* list_item = (GtkListItem*)g_object_get_data(G_OBJECT(box), "iup-list-item");
            if (list_item)
            {
              guint position = gtk_list_item_get_position(list_item);
              if (position != GTK_INVALID_LIST_POSITION)
                return (int)position + 1;  /* IUP uses 1-based indexing */
            }
            if (strcmp(type_name, "GtkListItemWidget") == 0)
              break;
          }

          current = gtk_widget_get_parent(current);
          depth++;
          if (depth > 20) break;
        }
      }
      return -1;
    }
  }

  return -1;
}

IUP_SDK_API int iupdrvListGetCount(Ihandle* ih)
{
  GListModel* model = gtk4ListGetListModel(ih);
  if (!model)
    return 0;
  return (int)g_list_model_get_n_items(model);
}

/* SORT: ascending insert position. */
static int gtk4ListSortPos(GListStore* store, const char* value)
{
  int n = (int)g_list_model_get_n_items(G_LIST_MODEL(store));
  int i;
  for (i = 0; i < n; i++)
  {
    IupListItem* it = (IupListItem*)g_list_model_get_item(G_LIST_MODEL(store), i);
    int cmp = iupStrCompare(it ? iup_list_item_get_text(it) : "", value, 0, 1);
    if (it) g_object_unref(it);
    if (cmp > 0) return i;
  }
  return n;
}

IUP_SDK_API void iupdrvListAppendItem(Ihandle* ih, const char* value)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    IupListItem* item = iup_list_item_new(iupgtk4StrConvertToSystem(value));

    int pos = g_list_model_get_n_items(G_LIST_MODEL(store));
    char attr_name[30];
    snprintf(attr_name, sizeof(attr_name), "IMAGE%d", pos + 1);
    const char* image_name = iupAttribGet(ih, attr_name);
    if (image_name)
    {
      GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(image_name, ih, 0, NULL);
      if (paintable)
      {
        GdkTexture* texture = GDK_TEXTURE(paintable);
        iup_list_item_set_image(item, texture);
      }
    }

    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
    if (iupAttribGetBoolean(ih, "SORT"))
      g_list_store_insert(store, gtk4ListSortPos(store, value), item);
    else
      g_list_store_append(store, item);
    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
    g_object_unref(item);
  }
}

IUP_SDK_API void iupdrvListInsertItem(Ihandle* ih, int pos, const char* value)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    IupListItem* item = iup_list_item_new(iupgtk4StrConvertToSystem(value));

    char attr_name[30];
    snprintf(attr_name, sizeof(attr_name), "IMAGE%d", pos + 1);
    const char* image_name = iupAttribGet(ih, attr_name);
    if (image_name)
    {
      GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(image_name, ih, 0, NULL);
      if (paintable)
      {
        GdkTexture* texture = GDK_TEXTURE(paintable);
        iup_list_item_set_image(item, texture);
      }
    }

    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
    g_list_store_insert(store, iupAttribGetBoolean(ih, "SORT") ? gtk4ListSortPos(store, value) : pos, item);
    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
    g_object_unref(item);

    iupListUpdateOldValue(ih, pos, 0);
  }
}

IUP_SDK_API void iupdrvListRemoveItem(Ihandle* ih, int pos)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    if (ih->data->is_dropdown && !ih->data->has_editbox)
    {
      GtkDropDown* dropdown = GTK_DROP_DOWN(ih->handle);
      guint curpos = gtk_drop_down_get_selected(dropdown);

      if (pos == (int)curpos)
      {
        int new_pos = -1;
        if (curpos > 0)
          new_pos = curpos - 1;
        else if (iupdrvListGetCount(ih) > 1)
          new_pos = 0;

        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
        if (new_pos >= 0)
          gtk_drop_down_set_selected(dropdown, new_pos);
        else
          gtk_drop_down_set_selected(dropdown, GTK_INVALID_LIST_POSITION);
        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
      }
    }

    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
    g_list_store_remove(store, pos);
    iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);

    iupListUpdateOldValue(ih, pos, 1);
  }
}

IUP_SDK_API void iupdrvListRemoveAllItems(Ihandle* ih)
{
  GListStore* store = gtk4ListGetGListStore(ih);
  if (!store)
    return;

  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
  g_list_store_remove_all(store);
  iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
}

IUP_SDK_API void iupdrvListSetItemCount(Ihandle* ih, int count)
{
  IupGtk4VirtualListModel* model;

  if (!ih->data->is_virtual)
    return;

  model = (IupGtk4VirtualListModel*)iupAttribGet(ih, "_IUPGTK4_VIRTUAL_MODEL");
  if (model)
    iup_gtk4_virtual_list_model_set_count(model, count);
}

static int gtk4ListSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  if (ih->handle)
  {
    if (ih->data->has_editbox)
    {
      GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
      if (entry)
        iupgtk4UpdateWidgetFont(ih, (GtkWidget*)entry);
    }
  }
  return 1;
}

static char* gtk4ListGetIdValueAttrib(Ihandle* ih, int id)
{
  int pos = iupListGetPosAttrib(ih, id);
  if (pos >= 0)
  {
    if (ih->data->is_virtual)
    {
      char* text = iupListGetItemValueCb(ih, pos + 1);  /* 1-based */
      return text;
    }
    else
    {
      GListStore* store = gtk4ListGetGListStore(ih);

      if (store)
      {
        IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), pos);
        if (item)
        {
          const char* text = iup_list_item_get_text(item);
          char* ret_str = iupStrReturnStr(iupgtk4StrConvertFromSystem(text));
          g_object_unref(item);
          return ret_str;
        }
      }
    }
  }
  return NULL;
}

static int gtk4ListSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;

  GtkScrolledWindow* scrolled_window = (GtkScrolledWindow*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (scrolled_window && !ih->data->is_dropdown && iupStrBoolean(IupGetGlobal("SB_BGCOLOR")))
  {
    char* parent_value = iupBaseNativeParentGetBgColor(ih);

    if (iupStrToRGB(parent_value, &r, &g, &b))
    {
      GtkWidget* sb;

      if (!GTK_IS_SCROLLED_WINDOW(scrolled_window))
        scrolled_window = (GtkScrolledWindow*)iupAttribGet(ih, "_IUPGTK4_SCROLLED_WINDOW");

      iupgtk4SetBgColor((GtkWidget*)scrolled_window, r, g, b);

      sb = gtk_scrolled_window_get_hscrollbar(scrolled_window);
      if (sb) iupgtk4SetBgColor(sb, r, g, b);

      sb = gtk_scrolled_window_get_vscrollbar(scrolled_window);
      if (sb) iupgtk4SetBgColor(sb, r, g, b);
    }
  }

  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  if (ih->data->has_editbox)
  {
    GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    iupgtk4SetBgColor(entry, r, g, b);
  }

  return iupdrvBaseSetBgColorAttrib(ih, value);
}

static int gtk4ListSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetFgColor(ih->handle, r, g, b);

  if (ih->data->has_editbox)
  {
    GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    iupgtk4SetFgColor(entry, r, g, b);
  }

  return 1;
}

static char* gtk4ListGetValueAttrib(Ihandle* ih)
{
  if (ih->data->has_editbox)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    return iupStrReturnStr(iupgtk4StrConvertFromSystem(gtk_editable_get_text(GTK_EDITABLE(entry))));
  }
  else
  {
    if (gtk4ListGetListModel(ih))
    {
      if (ih->data->is_dropdown)
      {
        guint pos = gtk_drop_down_get_selected(GTK_DROP_DOWN(ih->handle));
        if (pos == GTK_INVALID_LIST_POSITION)
          return "0";
        return iupStrReturnInt((int)pos + 1);
      }
      else
      {
        GtkSelectionModel* selection = gtk4ListGetSelectionModel(ih);

        if (!ih->data->is_multiple)
        {
          guint pos = gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(selection));
          if (pos == GTK_INVALID_LIST_POSITION)
            return NULL;
          return iupStrReturnInt((int)pos + 1);
        }
        else
        {
          int count = iupdrvListGetCount(ih);
          char* str = iupStrGetMemory(count+1);
          memset(str, '-', count);
          str[count] = 0;

          GtkBitset* bitset = gtk_selection_model_get_selection(selection);

          for (int i = 0; i < count; i++)
          {
            if (gtk_bitset_contains(bitset, i))
              str[i] = '+';
          }

          gtk_bitset_unref(bitset);
          return str;
        }
      }
    }
  }

  return NULL;
}

static int gtk4ListSetValueAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->has_editbox)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    if (!value) value = "";
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
    gtk_editable_set_text(GTK_EDITABLE(entry), iupgtk4StrConvertToSystem(value));
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
  }
  else
  {
    if (gtk4ListGetListModel(ih))
    {
      if (ih->data->is_dropdown)
      {
        int pos;
        int count = iupdrvListGetCount(ih);
        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
        if (iupStrToInt(value, &pos) == 1 && (pos > 0 && pos <= count))
        {
          gtk_drop_down_set_selected(GTK_DROP_DOWN(ih->handle), pos - 1);
          iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos);
        }
        else
        {
          gtk_drop_down_set_selected(GTK_DROP_DOWN(ih->handle), GTK_INVALID_LIST_POSITION);
          iupAttribSet(ih, "_IUPLIST_OLDVALUE", NULL);
        }
        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
      }
      else
      {
        GtkSelectionModel* selection = gtk4ListGetSelectionModel(ih);

        if (!ih->data->is_multiple)
        {
          int pos;
          iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
          if (iupStrToInt(value, &pos) == 1)
          {
            gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(selection), pos - 1);
            iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos);
          }
          else
          {
            gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(selection), GTK_INVALID_LIST_POSITION);
            iupAttribSet(ih, "_IUPLIST_OLDVALUE", NULL);
          }
          iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
        }
        else
        {
          int i, len, count;

          iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");

          gtk_selection_model_unselect_all(selection);

          if (!value)
          {
            iupAttribSet(ih, "_IUPLIST_OLDVALUE", NULL);
            iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
            return 0;
          }

          len = (int)strlen(value);
          count = iupdrvListGetCount(ih);
          if (len < count)
            count = len;

          for (i = 0; i < count; i++)
          {
            if (value[i] == '+')
              gtk_selection_model_select_item(selection, i, FALSE);
          }
          iupAttribSetStr(ih, "_IUPLIST_OLDVALUE", value);
          iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
        }
      }
    }
  }

  return 0;
}

static int gtk4ListSetShowDropdownAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_dropdown)
  {
    GListStore* store = gtk4ListGetGListStore(ih);

    if (store)
    {
      (void)value;
    }
  }
  return 0;
}

static int gtk4ListSetTopItemAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_dropdown)
  {
    int pos = 1;
    if (iupStrToInt(value, &pos))
    {
      gtk_list_view_scroll_to(GTK_LIST_VIEW(ih->handle), pos - 1, GTK_LIST_SCROLL_FOCUS, NULL);
    }
  }
  return 0;
}

static int gtk4ListSetSpacingAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_dropdown)
    return 0;

  if (!iupStrToInt(value, &ih->data->spacing))
    ih->data->spacing = 0;

  if (ih->handle)
    return 0;
  else
    return 1;
}

static int gtk4ListSetPaddingAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');
  if (ih->handle)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    iupgtk4SetMargin(GTK_WIDGET(entry), ih->data->horiz_padding, ih->data->vert_padding);
    return 0;
  }
  else
    return 1;
}

static int gtk4ListSetSelectionAttrib(Ihandle* ih, const char* value)
{
  int start=1, end=1;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, 0);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
    return 0;
  }

  if (iupStrToIntInt(value, &start, &end, ':')!=2)
    return 0;

  if (start<1 || end<1)
    return 0;

  start--;
  end--;

  gtk_editable_select_region(GTK_EDITABLE(entry), start, end);

  return 0;
}

static char* gtk4ListGetSelectionAttrib(Ihandle* ih)
{
  int start, end;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return NULL;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
  {
    start++;
    end++;
    return iupStrReturnIntInt(start, end, ':');
  }

  return NULL;
}

static char* gtk4ListGetSelectionPosAttrib(Ihandle* ih)
{
  int start, end;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return NULL;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
    return iupStrReturnIntInt(start, end, ':');

  return NULL;
}

static int gtk4ListSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  int start=0, end=0;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, 0);
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
    return 0;
  }

  if (iupStrToIntInt(value, &start, &end, ':')!=2)
    return 0;

  if (start<0 || end<0)
    return 0;

  gtk_editable_select_region(GTK_EDITABLE(entry), start, end);

  return 0;
}

static char* gtk4ListGetSelectedTextAttrib(Ihandle* ih)
{
  int start, end;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return NULL;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
  {
    char* selectedtext = gtk_editable_get_chars(GTK_EDITABLE(entry), start, end);
    char* str = iupStrReturnStr(iupgtk4StrConvertFromSystem(selectedtext));
    g_free(selectedtext);
    return str;
  }

  return NULL;
}

static int gtk4ListSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  int start, end;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
  {
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
    gtk_editable_delete_selection(GTK_EDITABLE(entry));
    gtk_editable_insert_text(GTK_EDITABLE(entry), iupgtk4StrConvertToSystem(value), -1, &start);
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
  }
  return 0;
}

static int gtk4ListSetCaretAttrib(Ihandle* ih, const char* value)
{
  int pos = 1;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  pos--;
  if (pos < 0) pos = 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_set_position(GTK_EDITABLE(entry), pos);

  return 0;
}

static char* gtk4ListGetCaretAttrib(Ihandle* ih)
{
  if (ih->data->has_editbox)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    int pos = gtk_editable_get_position(GTK_EDITABLE(entry));
    pos++;
    return iupStrReturnInt(pos);
  }
  else
    return NULL;
}

static int gtk4ListSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_set_position(GTK_EDITABLE(entry), pos);

  return 0;
}

static char* gtk4ListGetCaretPosAttrib(Ihandle* ih)
{
  if (ih->data->has_editbox)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    int pos = gtk_editable_get_position(GTK_EDITABLE(entry));
    return iupStrReturnInt(pos);
  }
  else
    return NULL;
}

static int gtk4ListSetScrollToAttrib(Ihandle* ih, const char* value)
{
  int pos = 1;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 1) pos = 1;
  pos--;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_set_position(GTK_EDITABLE(entry), pos);

  return 0;
}

static int gtk4ListSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  int pos = 0;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;

  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_set_position(GTK_EDITABLE(entry), pos);

  return 0;
}

static int gtk4ListSetInsertAttrib(Ihandle* ih, const char* value)
{
  int pos;
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  if (!value)
    return 0;

  iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_delete_selection(GTK_EDITABLE(entry));
  pos = gtk_editable_get_position(GTK_EDITABLE(entry));
  gtk_editable_insert_text(GTK_EDITABLE(entry), iupgtk4StrConvertToSystem(value), -1, &pos);
  iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);

  return 0;
}

static int gtk4ListSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->has_editbox)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    int pos = (int)strlen(gtk_editable_get_text(GTK_EDITABLE(entry)))+1;
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
    gtk_editable_insert_text(GTK_EDITABLE(entry), iupgtk4StrConvertToSystem(value), -1, &pos);
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
  }
  return 0;
}

static int gtk4ListSetNCAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  if (!iupStrToInt(value, &ih->data->nc))
    ih->data->nc = INT_MAX;

  if (ih->handle)
  {
    GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
    gtk_entry_set_max_length(entry, ih->data->nc);
    return 0;
  }
  else
    return 1;
}

static void gtk4ListPasteReadyCb(GObject* source, GAsyncResult* result, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GError* error = NULL;
  char* text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, &error);
  if (error)
    g_error_free(error);
  if (text)
  {
    if (iupObjectCheck(ih))
    {
      GtkEditable* entry = (GtkEditable*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
      if (entry)
      {
        int pos = gtk_editable_get_position(entry);
        gtk_editable_insert_text(entry, text, -1, &pos);
        gtk_editable_set_position(entry, pos);
      }
    }
    g_free(text);
  }
}

static int gtk4ListSetClipboardAttrib(Ihandle* ih, const char* value)
{
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;

  iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  if (iupStrEqualNoCase(value, "COPY"))
  {
    int start, end;
    if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
    {
      const char* text = gtk_editable_get_text(GTK_EDITABLE(entry));
      char* sel = iupStrDup(text);
      sel[end] = 0;
      GdkClipboard* clipboard = gtk_widget_get_clipboard((GtkWidget*)entry);
      gdk_clipboard_set_text(clipboard, sel + start);
      free(sel);
    }
  }
  else if (iupStrEqualNoCase(value, "CUT"))
  {
    int start, end;
    if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end))
    {
      const char* text = gtk_editable_get_text(GTK_EDITABLE(entry));
      char* sel = iupStrDup(text);
      sel[end] = 0;
      GdkClipboard* clipboard = gtk_widget_get_clipboard((GtkWidget*)entry);
      gdk_clipboard_set_text(clipboard, sel + start);
      free(sel);
      gtk_editable_delete_selection(GTK_EDITABLE(entry));
    }
  }
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    GdkClipboard* clipboard = gtk_widget_get_clipboard((GtkWidget*)entry);
    gdk_clipboard_read_text_async(clipboard, NULL, gtk4ListPasteReadyCb, ih);
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
    gtk_editable_delete_selection(GTK_EDITABLE(entry));
  iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
  return 0;
}

static int gtk4ListSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->has_editbox)
    return 0;

  gtk_entry_set_placeholder_text((GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY"), iupgtk4StrConvertToSystem(value));
  return 1;
}

static int gtk4ListSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return 0;
  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk_editable_set_editable(GTK_EDITABLE(entry), !iupStrBoolean(value));
  return 0;
}

static char* gtk4ListGetReadOnlyAttrib(Ihandle* ih)
{
  GtkEntry* entry;
  if (!ih->data->has_editbox)
    return NULL;
  entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  return iupStrReturnBoolean(!gtk_editable_get_editable(GTK_EDITABLE(entry)));
}

static int gtk4ListSetImageAttrib(Ihandle* ih, int id, const char* value)
{
  GListStore* store = gtk4ListGetGListStore(ih);
  GdkPaintable* paintable = (GdkPaintable*)iupImageGetImage(value, ih, 0, NULL);
  int pos = iupListGetPosAttrib(ih, id);

  if (store)
  {
    IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), pos);
    if (!item)
      return 0;
    if (paintable)
    {
      GdkTexture* texture = GDK_TEXTURE(paintable);
      iup_list_item_set_image(item, texture);
    }
    else
    {
      iup_list_item_set_image(item, NULL);
    }

    g_list_model_items_changed(G_LIST_MODEL(store), pos, 1, 1);

    g_object_unref(item);
    return 1;
  }

  return 0;
}

static void gtk4ListEditMoveCursor(GtkWidget* entry, GtkMovementStep step, gint count, gboolean extend_selection, Ihandle* ih)
{
  int pos;

  IFniii cb = (IFniii)IupGetCallback(ih, "CARET_CB");
  if (!cb) return;

  pos = gtk_editable_get_position(GTK_EDITABLE(entry));

  if (pos != ih->data->last_caret_pos)
  {
    ih->data->last_caret_pos = pos;

    cb(ih, 1, pos+1, pos);
  }

  (void)step;
  (void)count;
  (void)extend_selection;
}

static gboolean gtk4ListEditKeyPressEvent(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");

  if (iupgtk4KeyPressEvent(controller, keyval, keycode, state, ih) == TRUE)
  {
    return TRUE;
  }

  if ((keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up) ||
      (keyval == GDK_KEY_Prior || keyval == GDK_KEY_KP_Page_Up) ||
      (keyval == GDK_KEY_Down || keyval == GDK_KEY_KP_Down) ||
      (keyval == GDK_KEY_Next || keyval == GDK_KEY_KP_Page_Down))
  {
    GListStore* store = gtk4ListGetGListStore(ih);
    int count = iupdrvListGetCount(ih);

    if (store && count > 0)
    {
      int pos = -1;
      GtkSelectionModel* selection = gtk4ListGetSelectionModel(ih);
      guint selected;
      IupListItem* item;

      if (ih->data->is_dropdown)
        selected = (guint)(iupAttribGetInt(ih, "_IUPLIST_OLDVALUE") - 1);
      else
        selected = gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(selection));

      if (selected != GTK_INVALID_LIST_POSITION && (int)selected < count)
        pos = (int)selected;

      if (pos == -1)
        pos = 0;
      else if (keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up)
        pos--;
      else if (keyval == GDK_KEY_Prior || keyval == GDK_KEY_KP_Page_Up)
        pos -= 5;
      else if (keyval == GDK_KEY_Down || keyval == GDK_KEY_KP_Down)
        pos++;
      else if (keyval == GDK_KEY_Next || keyval == GDK_KEY_KP_Page_Down)
        pos += 5;

      if (pos < 0) pos = 0;
      if (pos > count-1) pos = count-1;

      item = g_list_model_get_item(G_LIST_MODEL(store), pos);

      if (ih->data->is_dropdown)
      {
        if (item)
        {
          const char* text = iup_list_item_get_text(item);
          if (text)
            g_object_set(gtk_editable_get_delegate(GTK_EDITABLE(entry)), "text", text, NULL);
        }

        IFnsii cb = (IFnsii)IupGetCallback(ih, "ACTION");
        if (gtk_drop_down_get_selected(GTK_DROP_DOWN(ih->handle)) != (guint)pos)
          gtk_drop_down_set_selected(GTK_DROP_DOWN(ih->handle), pos);
        else if (cb)
          iupListSingleCallActionCb(ih, cb, pos + 1);

        if (!cb)
          iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos + 1);
      }
      else
      {
        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
        gtk_single_selection_set_selected(GTK_SINGLE_SELECTION(selection), pos);
        iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
        iupAttribSetInt(ih, "_IUPLIST_OLDVALUE", pos+1);

        if (item)
        {
          const char* text = iup_list_item_get_text(item);
          if (text)
            g_object_set(gtk_editable_get_delegate(GTK_EDITABLE(entry)), "text", text, NULL);
        }
      }

      if (item)
        g_object_unref(item);

      return TRUE;
    }
  }

  return FALSE;
}

static gboolean gtk4ListEditKeyReleaseEvent(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk4ListEditMoveCursor(entry, 0, 0, 0, ih);
  (void)controller;
  (void)keyval;
  (void)keycode;
  (void)state;
  return FALSE;
}

static void gtk4ListEditButtonPressed(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  GtkWidget* entry = (GtkWidget*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
  gtk4ListEditMoveCursor(entry, 0, 0, 0, ih);
  (void)gesture;
  (void)n_press;
  (void)x;
  (void)y;
}

static void gtk4ListEditDeleteText(GtkEditable* editable, int start, int end, Ihandle* ih)
{
  IFnis cb = (IFnis)IupGetCallback(ih, "EDIT_CB");
  int ret;

  if (iupAttribGet(ih, "_IUPGTK4_DISABLE_TEXT_CB"))
    return;

  ret = iupEditCallActionCb(ih, cb, NULL, start, end, ih->data->mask, ih->data->nc, 1, 1);
  if (ret == 0)
    g_signal_stop_emission_by_name(editable, "delete_text");
}

static void gtk4ListEditInsertText(GtkEditable* editable, char* insert_value, int len, int* pos, Ihandle* ih)
{
  IFnis cb = (IFnis)IupGetCallback(ih, "EDIT_CB");
  int ret;

  if (iupAttribGet(ih, "_IUPGTK4_DISABLE_TEXT_CB"))
    return;

  ret = iupEditCallActionCb(ih, cb, iupgtk4StrConvertFromSystem(insert_value), *pos, *pos, ih->data->mask, ih->data->nc, 0, 1);
  if (ret == 0)
    g_signal_stop_emission_by_name(editable, "insert_text");
  else if (ret != -1)
  {
    char new_insert[2];
    new_insert[0] = (char)ret;
    new_insert[1] = 0;

    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
    gtk_editable_insert_text(editable, new_insert, 1, pos);
    iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);

    g_signal_stop_emission_by_name(editable, "insert_text");
  }

  (void)len;
}

static void gtk4ListEditChanged(void* dummy, Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPGTK4_DISABLE_TEXT_CB"))
    return;

  iupBaseCallValueChangedCb(ih);
  (void)dummy;
}

static gboolean gtk4ListSimpleKeyPressEvent(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  if (iupgtk4KeyPressEvent(controller, keyval, keycode, state, ih) == TRUE)
    return TRUE;

  if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter)
    return TRUE;
  return FALSE;
}

static GdkContentProvider* gtk4ListDragPrepare(GtkDragSource* source, double x, double y, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GtkWidget* row_box = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(source));
  GtkListItem* list_item;
  GdkPaintable* paintable;
  guint position;

  if (!row_box)
    return NULL;

  list_item = (GtkListItem*)g_object_get_data(G_OBJECT(row_box), "iup-list-item");
  if (!list_item)
    return NULL;

  position = gtk_list_item_get_position(list_item);
  if (position == GTK_INVALID_LIST_POSITION)
    return NULL;

  iupAttribSetInt(ih, "_IUPLIST_DRAGITEM", (int)position + 1);  /* 1-based for the drop side */

  /* Snapshot the row container; the inner box has no selection background. */
  {
    GtkWidget* row_widget = gtk_widget_get_parent(row_box);
    GtkWidget* preview = (row_widget && strcmp(G_OBJECT_TYPE_NAME(row_widget), "GtkListItemWidget") == 0)
                         ? row_widget : row_box;
    paintable = gtk_widget_paintable_new(preview);
    if (paintable)
    {
      graphene_point_t in_pt = GRAPHENE_POINT_INIT((float)x, (float)y);
      graphene_point_t out_pt = in_pt;
      if (preview != row_box && !gtk_widget_compute_point(row_box, preview, &in_pt, &out_pt))
        out_pt = in_pt;
      gtk_drag_source_set_icon(source, paintable, (int)out_pt.x, (int)out_pt.y);
      g_object_unref(paintable);
    }
  }

  return gdk_content_provider_new_typed(G_TYPE_UINT, position + 1);
}

static gboolean gtk4ListDragDrop(GtkDropTarget* target, const GValue* value, double x, double y, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GListStore* store;
  GListModel* model;
  IupListItem* drag_item;
  char* text_dup;
  GdkTexture* image;
  int idDrag, idDrop, count, is_ctrl;

  (void)target;
  (void)value;

  idDrag = iupAttribGetInt(ih, "_IUPLIST_DRAGITEM");
  if (idDrag < 1)
    return FALSE;

  idDrop = gtk4ListConvertXYToPos(ih, (int)x, (int)y);  /* 1-based, -1 if past end */

  /* Lower half of the hit row means insert AFTER it. */
  if (idDrop > 0)
  {
    GtkWidget* picked = gtk_widget_pick(ih->handle, x, y, GTK_PICK_DEFAULT);
    GtkWidget* row_widget = NULL;
    int depth = 0;
    while (picked && picked != ih->handle)
    {
      if (strcmp(G_OBJECT_TYPE_NAME(picked), "GtkListItemWidget") == 0)
      {
        row_widget = picked;
        break;
      }
      picked = gtk_widget_get_parent(picked);
      if (++depth > 20) break;
    }
    if (row_widget)
    {
      graphene_rect_t bounds;
      if (gtk_widget_compute_bounds(row_widget, ih->handle, &bounds))
      {
        double mid_y = bounds.origin.y + bounds.size.height / 2.0;
        if (y > mid_y)
          idDrop++;
      }
    }
  }

  /* shift to 0-based for the callback */
  idDrag--;
  idDrop--;

  is_ctrl = 0;
  if (iupListCallDragDropCb(ih, idDrag, idDrop, &is_ctrl) != IUP_CONTINUE)
  {
    iupAttribSet(ih, "_IUPLIST_DRAGITEM", NULL);
    return FALSE;
  }

  store = gtk4ListGetGListStore(ih);
  if (!store)
  {
    iupAttribSet(ih, "_IUPLIST_DRAGITEM", NULL);
    return FALSE;
  }

  model = G_LIST_MODEL(store);
  count = (int)g_list_model_get_n_items(model);

  drag_item = (IupListItem*)g_list_model_get_item(model, idDrag);
  if (!drag_item)
  {
    iupAttribSet(ih, "_IUPLIST_DRAGITEM", NULL);
    return FALSE;
  }

  text_dup = g_strdup(iup_list_item_get_text(drag_item));
  image = iup_list_item_get_image(drag_item);
  if (image)
    g_object_ref(image);
  g_object_unref(drag_item);

  if (idDrop >= 0 && idDrop < count)
  {
    iupdrvListInsertItem(ih, idDrop, "");
    if (idDrag > idDrop)
      idDrag++;
  }
  else
  {
    iupdrvListAppendItem(ih, "");
    idDrop = count;
  }

  {
    IupListItem* dropped = (IupListItem*)g_list_model_get_item(model, idDrop);
    if (dropped)
    {
      iup_list_item_set_text(dropped, text_dup);
      if (image)
        iup_list_item_set_image(dropped, image);
      g_object_unref(dropped);
    }
  }

  g_free(text_dup);
  if (image)
    g_object_unref(image);

  if (!is_ctrl)
    iupdrvListRemoveItem(ih, idDrag);

  iupAttribSet(ih, "_IUPLIST_DRAGITEM", NULL);
  return TRUE;
}

static void gtk4ListFactory_setup(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  GtkWidget* picture = gtk_picture_new();
  GtkWidget* label = gtk_label_new("");

  gtk_label_set_xalign(GTK_LABEL(label), 0.0);
  gtk_widget_set_hexpand(label, TRUE);
  if (ih && ih->data->is_dropdown)
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);

  gtk_widget_set_valign(picture, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(label, GTK_ALIGN_CENTER);

  gtk_box_append(GTK_BOX(box), picture);
  gtk_box_append(GTK_BOX(box), label);

  gtk_list_item_set_child(list_item, box);

  if (ih && ih->data->show_dragdrop && !ih->data->is_dropdown && !ih->data->is_multiple)
  {
    GtkDragSource* drag_source = gtk_drag_source_new();
    gtk_drag_source_set_actions(drag_source, GDK_ACTION_MOVE | GDK_ACTION_COPY);
    g_signal_connect(drag_source, "prepare", G_CALLBACK(gtk4ListDragPrepare), ih);
    gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(drag_source));
  }

  (void)factory;
}

static void gtk4ListItem_onPropertyUpdate(GObject* object, GParamSpec* pspec, gpointer user_data)
{
  IupListItem* item = IUP_LIST_ITEM(object);
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);

  if (!list_item || !item)
    return;

  GtkWidget* box = gtk_list_item_get_child(list_item);
  if (!box)
    return;

  GtkWidget* picture = gtk_widget_get_first_child(box);
  GtkWidget* label = gtk_widget_get_last_child(box);

  const char* text = iup_list_item_get_text(item);
  gtk_label_set_text(GTK_LABEL(label), text ? text : "");

  GdkTexture* texture = iup_list_item_get_image(item);
  if (texture)
  {
    GdkPaintable* paintable = iupgtk4ImageNewPaintable(texture);
    gtk_picture_set_paintable(GTK_PICTURE(picture), paintable);
    g_object_unref(paintable);
    gtk_widget_set_visible(picture, TRUE);
  }
  else
  {
    gtk_picture_set_paintable(GTK_PICTURE(picture), NULL);
    gtk_widget_set_visible(picture, FALSE);
  }

  gboolean enabled = iup_list_item_get_enabled(item);
  gtk_widget_set_sensitive(box, enabled);

  (void)pspec;
}

static void gtk4ListFactory_bind(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IupListItem* item = IUP_LIST_ITEM(gtk_list_item_get_item(list_item));

  if (!item)
    return;

  GtkWidget* box = gtk_list_item_get_child(list_item);
  GtkWidget* picture = gtk_widget_get_first_child(box);
  GtkWidget* label = gtk_widget_get_last_child(box);

  const char* text = iup_list_item_get_text(item);
  gtk_label_set_text(GTK_LABEL(label), text ? text : "");

  if (ih->data->fit_image)
    gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_SCALE_DOWN);
  else
    gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_FILL);

  GdkTexture* texture = iup_list_item_get_image(item);
  if (texture)
  {
    GdkPaintable* paintable = iupgtk4ImageNewPaintable(texture);
    gtk_picture_set_paintable(GTK_PICTURE(picture), paintable);
    g_object_unref(paintable);
    gtk_widget_set_visible(picture, TRUE);
  }
  else
  {
    gtk_picture_set_paintable(GTK_PICTURE(picture), NULL);
    gtk_widget_set_visible(picture, FALSE);
  }

  gboolean enabled = iup_list_item_get_enabled(item);
  gtk_widget_set_sensitive(box, enabled);

  g_object_set_data(G_OBJECT(box), "iup-list-item", list_item);

  gulong handler_id = g_signal_connect(item, "notify::update", G_CALLBACK(gtk4ListItem_onPropertyUpdate), list_item);
  g_object_set_data(G_OBJECT(item), "iup-notify-handler", GSIZE_TO_POINTER((gsize)handler_id));

  (void)factory;
}

static void gtk4ListFactory_unbind(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  IupListItem* item = IUP_LIST_ITEM(gtk_list_item_get_item(list_item));

  if (item)
  {
    gulong handler_id = (gulong)GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(item), "iup-notify-handler"));
    if (handler_id)
    {
      g_signal_handler_disconnect(item, handler_id);
      g_object_set_data(G_OBJECT(item), "iup-notify-handler", NULL);
    }
  }

  (void)factory;
  (void)user_data;
}

static GtkListItemFactory* gtk4ListCreateFactory(Ihandle* ih)
{
  GtkListItemFactory* factory = gtk_signal_list_item_factory_new();

  g_signal_connect(factory, "setup", G_CALLBACK(gtk4ListFactory_setup), ih);
  g_signal_connect(factory, "bind", G_CALLBACK(gtk4ListFactory_bind), ih);
  g_signal_connect(factory, "unbind", G_CALLBACK(gtk4ListFactory_unbind), ih);

  return factory;
}

static void gtk4ListViewSelectionChanged(GtkSelectionModel* selection, guint position, guint n_items, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IFnsii cb;
  IFns multi_cb;

  if (!ih || iupAttribGet(ih, "_IUPLIST_IGNORE_ACTION"))
    return;

  if (ih->data->has_editbox && !ih->data->is_multiple)
  {
    guint selected = gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(selection));
    if (selected != GTK_INVALID_LIST_POSITION)
    {
      GListStore* store = gtk4ListGetGListStore(ih);
      if (store)
      {
        IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), selected);
        if (item)
        {
          const char* text = iup_list_item_get_text(item);
          GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
          if (entry && text)
          {
            iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
            gtk_editable_set_text(GTK_EDITABLE(entry), text);
            iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
          }
          g_object_unref(item);
        }
      }
    }
  }

  cb = (IFnsii)IupGetCallback(ih, "ACTION");
  multi_cb = (IFns)IupGetCallback(ih, "MULTISELECT_CB");

  if (multi_cb || cb)
  {
    if (multi_cb && ih->data->is_multiple)
    {
      GtkBitset* bitset = gtk_selection_model_get_selection(selection);
      GListModel* model = gtk4ListGetListModel(ih);
      guint64 size = model ? g_list_model_get_n_items(model) : 0;
      int* pos = malloc((size > 0 ? size : 1) * sizeof(int));
      int sel_count = 0;

      for (guint64 i = 0; i < size; i++)
      {
        if (gtk_bitset_contains(bitset, i))
        {
          pos[sel_count] = (int)i;
          sel_count++;
        }
      }

      iupListMultipleCallActionCb(ih, cb, multi_cb, pos, sel_count);
      free(pos);
      gtk_bitset_unref(bitset);
    }
    else if (cb && !ih->data->is_multiple)
    {
      guint selected = gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(selection));
      if (selected != GTK_INVALID_LIST_POSITION)
      {
        int pos = (int)selected + 1;
        iupListSingleCallActionCb(ih, cb, pos);
      }
    }
  }

  if (!ih->data->has_editbox)
    iupBaseCallValueChangedCb(ih);

  (void)position;
  (void)n_items;
}

static void gtk4ListViewItemActivated(GtkListView* list_view, guint position, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IFnis cb = (IFnis)IupGetCallback(ih, "DBLCLICK_CB");

  if (cb)
  {
    GListModel* model = gtk4ListGetListModel(ih);
    IupListItem* item = model ? g_list_model_get_item(model, position) : NULL;

    if (item)
    {
      const char* text = iup_list_item_get_text(item);
      cb(ih, (int)position + 1, (char*)text);
      g_object_unref(item);
    }
  }

  (void)list_view;
}

static void gtk4ListUpdateMinSize(Ihandle* ih)
{
  if (!ih->data->is_dropdown)
  {
    /* plain lists are sized by the core ComputeNaturalSize */
    if (!ih->data->has_editbox && !ih->data->is_virtual)
    {
      int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
      if (visiblelines == 0)
      {
        GtkScrolledWindow* scrolled_window = (GtkScrolledWindow*)iupAttribGet(ih, "_IUPGTK4_SCROLLED_WINDOW");
        if (!scrolled_window)
        {
          scrolled_window = (GtkScrolledWindow*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
          if (!scrolled_window || !GTK_IS_SCROLLED_WINDOW(scrolled_window))
            return;
        }

        int natural_w = 0, natural_h = 0;
        int char_height;
        int item_count;

        iupdrvFontGetCharSize(ih, NULL, &char_height);

        int visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
        if (visiblecolumns)
        {
          natural_w = iupFontGetZerosWidth(ih, 10);
          natural_w = (visiblecolumns * natural_w) / 10;
        }
        else
        {
          item_count = iupdrvListGetCount(ih);
          for (int i = 1; i <= item_count; i++)
          {
            char* value = IupGetAttributeId(ih, "", i);
            if (value)
            {
              int item_w = iupListGetItemWidth(ih, value);
              if (item_w > natural_w)
                natural_w = item_w;
            }
          }

          if (natural_w == 0)
            natural_w = iupFontGetZerosWidth(ih, 5);
        }

        natural_w += 2 * ih->data->spacing;

        item_count = iupdrvListGetCount(ih);
        if (item_count == 0) item_count = 1;

        natural_h = char_height;
        iupdrvListAddItemSpace(ih, &natural_h);
        natural_h += 2 * ih->data->spacing;
        natural_h = natural_h * item_count;

        iupdrvListAddBorders(ih, &natural_w, &natural_h);

        if (ih->data->sb)
        {
          int sb_size = iupdrvGetScrollbarSize();
          natural_w += sb_size;
        }

        gtk_scrolled_window_set_min_content_height(scrolled_window, natural_h - 2);
        gtk_scrolled_window_set_min_content_width(scrolled_window, natural_w - 2);
      }
    }
  }
  else
  {
    int natural_w = 0, natural_h = 0;
    int char_height;
    int visiblecolumns, item_count;
    int sb_size = iupdrvGetScrollbarSize();

    iupdrvFontGetCharSize(ih, NULL, &char_height);

    visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
    if (visiblecolumns)
    {
      natural_w = iupFontGetZerosWidth(ih, 10);
      natural_w = (visiblecolumns * natural_w) / 10;
    }
    else
    {
      item_count = iupdrvListGetCount(ih);
      for (int i = 1; i <= item_count; i++)
      {
        char* value = IupGetAttributeId(ih, "", i);
        if (value)
        {
          int item_w = iupListGetItemWidth(ih, value);
          if (item_w > natural_w)
            natural_w = item_w;
        }
      }

      if (natural_w == 0)
        natural_w = iupFontGetZerosWidth(ih, 5);
    }

    natural_h = char_height;

    iupdrvListAddBorders(ih, &natural_w, &natural_h);

    natural_w += sb_size;
    if (natural_h < sb_size)
      natural_h = sb_size;

    if (ih->data->has_editbox)
    {
      natural_w += 2 * ih->data->horiz_padding;
      natural_h += 2 * ih->data->vert_padding;
    }

    if (ih->data->has_editbox)
    {
      GtkWidget* vbox = (GtkWidget*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
      if (vbox)
        gtk_widget_set_size_request(vbox, natural_w, natural_h);
    }
    else
      gtk_widget_set_size_request(ih->handle, natural_w, natural_h);
  }
}

static void gtk4DropDownPopoverNotifyVisible(GObject* object, GParamSpec* pspec, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IFni cb = (IFni)IupGetCallback(ih, "DROPDOWN_CB");
  if (cb)
  {
    gboolean visible = gtk_widget_get_visible(GTK_WIDGET(object));
    cb(ih, visible ? 1 : 0);
  }
  (void)pspec;
}

static void gtk4DropDownSelectionChanged(GObject* object, GParamSpec* pspec, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GtkDropDown* dropdown = GTK_DROP_DOWN(object);
  IFnsii cb;

  if (iupAttribGet(ih, "_IUPLIST_IGNORE_ACTION"))
    return;

  if (ih->data->has_editbox)
  {
    guint selected = gtk_drop_down_get_selected(dropdown);
    if (selected != GTK_INVALID_LIST_POSITION)
    {
      GListStore* store = gtk4ListGetGListStore(ih);
      if (store)
      {
        IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), selected);
        if (item)
        {
          const char* text = iup_list_item_get_text(item);
          GtkEntry* entry = (GtkEntry*)iupAttribGet(ih, "_IUPGTK4_ENTRY");
          if (entry && text)
          {
            iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", "1");
            gtk_editable_set_text(GTK_EDITABLE(entry), text);
            iupAttribSet(ih, "_IUPGTK4_DISABLE_TEXT_CB", NULL);
          }
          g_object_unref(item);
        }
      }
    }
  }

  cb = (IFnsii)IupGetCallback(ih, "ACTION");
  if (cb)
  {
    guint selected = gtk_drop_down_get_selected(dropdown);

    if (selected != GTK_INVALID_LIST_POSITION)
    {
      int pos = (int)selected + 1;
      iupListSingleCallActionCb(ih, cb, pos);
    }
  }

  if (!ih->data->has_editbox)
    iupBaseCallValueChangedCb(ih);

  (void)pspec;
}

static int gtk4ListMapMethod(Ihandle* ih)
{
  GtkScrolledWindow* scrolled_window = NULL;
  GListStore* glist_store = NULL;
  GListModel* list_model = NULL;
  GtkListItemFactory* factory;
  GtkSelectionModel* selection_model;

  if (ih->data->is_virtual && !ih->data->is_dropdown && !ih->data->has_editbox)
  {
    IupGtk4VirtualListModel* virtual_model = iup_gtk4_virtual_list_model_new(ih);
    list_model = G_LIST_MODEL(virtual_model);
    /* Keep a reference so the model survives even when selection model takes ownership */
    g_object_ref(virtual_model);
    iupAttribSet(ih, "_IUPGTK4_VIRTUAL_MODEL", (char*)virtual_model);
    iupAttribSetInt(ih, "_IUPGTK4_VIRTUAL_OLD_COUNT", ih->data->item_count);
  }
  else
  {
    glist_store = g_list_store_new(IUP_TYPE_LIST_ITEM);
    list_model = G_LIST_MODEL(glist_store);
    gtk4ListSetGListStore(ih, glist_store);
  }

  factory = gtk4ListCreateFactory(ih);
  gtk4ListSetFactory(ih, factory);

  if (ih->data->is_dropdown)
  {
    ih->handle = gtk_drop_down_new(list_model, NULL);

    if (!ih->handle)
      return IUP_ERROR;

    gtk_drop_down_set_factory(GTK_DROP_DOWN(ih->handle), factory);
    gtk_drop_down_set_list_factory(GTK_DROP_DOWN(ih->handle), factory);
    gtk_drop_down_set_enable_search(GTK_DROP_DOWN(ih->handle), ih->data->has_editbox ? TRUE : FALSE);

    {
      int natural_w = 0, natural_h = 0;
      int char_width, char_height;
      int visiblecolumns, item_count;
      int sb_size = iupdrvGetScrollbarSize();

      iupdrvFontGetCharSize(ih, &char_width, &char_height);

      visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
      if (visiblecolumns)
      {
        natural_w = iupFontGetZerosWidth(ih, 10);
        natural_w = (visiblecolumns * natural_w) / 10;
      }
      else
      {
        item_count = iupdrvListGetCount(ih);
        for (int i = 1; i <= item_count; i++)
        {
          char* value = IupGetAttributeId(ih, "", i);
          if (value)
          {
            int item_w = iupListGetItemWidth(ih, value);
            if (item_w > natural_w)
              natural_w = item_w;
          }
        }

        if (natural_w == 0)
          natural_w = iupFontGetZerosWidth(ih, 5);
      }

      natural_h = char_height;

      iupdrvListAddBorders(ih, &natural_w, &natural_h);

      natural_w += sb_size;
      if (natural_h < sb_size)
        natural_h = sb_size;

      if (ih->data->has_editbox)
      {
        natural_w += 2 * ih->data->horiz_padding;
        natural_h += 2 * ih->data->vert_padding;
      }

      if (ih->data->has_editbox)
      {
        /* the VBox is sized by the core layout, so only the width is stored for the entry */
        iupAttribSetInt(ih, "_IUP_DROPDOWN_NATURAL_W", natural_w);
      }
      else
        gtk_widget_set_size_request(ih->handle, natural_w, natural_h);
    }

    if (ih->data->has_editbox)
    {
      GtkWidget* entry = gtk_entry_new();
      gtk_editable_set_width_chars(GTK_EDITABLE(entry), 1);
      iupAttribSet(ih, "_IUPGTK4_ENTRY", (char*)entry);

      GtkBox* vbox = (GtkBox*)gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
      gtk_box_set_homogeneous(vbox, FALSE);
      gtk_widget_set_vexpand((GtkWidget*)vbox, FALSE);
      gtk_widget_set_hexpand((GtkWidget*)vbox, FALSE);

      gtk_widget_set_vexpand(entry, FALSE);
      gtk_widget_set_valign(entry, GTK_ALIGN_CENTER);
      iupgtk4ClearSizeStyleCSS(entry);

      gtk_box_append(vbox, entry);
      gtk_box_append(vbox, ih->handle);

      iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)vbox);

      iupgtk4SetupEnterLeaveEvents(entry, ih);
      iupgtk4SetupFocusEvents(entry, ih);
      iupAttribSet(ih, "_IUPGTK4_FOCUSWIDGET", (char*)entry);

      GtkEventController* key_controller = gtk_event_controller_key_new();
      gtk_event_controller_set_propagation_phase(key_controller, GTK_PHASE_CAPTURE);
      gtk_widget_add_controller(entry, key_controller);
      g_signal_connect(key_controller, "key-pressed", G_CALLBACK(gtk4ListEditKeyPressEvent), ih);
      g_signal_connect(key_controller, "key-released", G_CALLBACK(gtk4ListEditKeyReleaseEvent), ih);

      GtkGesture* click_gesture = gtk_gesture_click_new();
      gtk_widget_add_controller(entry, GTK_EVENT_CONTROLLER(click_gesture));
      g_signal_connect(click_gesture, "pressed", G_CALLBACK(gtk4ListEditButtonPressed), ih);

      {
        GtkEditable* delegate = gtk_editable_get_delegate(GTK_EDITABLE(entry));
        if (delegate)
        {
          g_signal_connect(G_OBJECT(delegate), "delete-text", G_CALLBACK(gtk4ListEditDeleteText), ih);
          g_signal_connect(G_OBJECT(delegate), "insert-text", G_CALLBACK(gtk4ListEditInsertText), ih);
        }
      }
      g_signal_connect(G_OBJECT(entry), "changed", G_CALLBACK(gtk4ListEditChanged), ih);

      if (!iupAttribGetBoolean(ih, "CANFOCUS"))
      {
        iupgtk4SetCanFocus(ih->handle, 0);
        iupgtk4SetCanFocus(entry, 0);
      }
    }
    else
    {
      iupgtk4SetupFocusEvents(ih->handle, ih);
      iupgtk4SetupEnterLeaveEvents(ih->handle, ih);
      iupgtk4SetupKeyEvents(ih->handle, ih);

      if (!iupAttribGetBoolean(ih, "CANFOCUS"))
        iupgtk4SetCanFocus(ih->handle, 0);
    }

    g_signal_connect(ih->handle, "notify::selected", G_CALLBACK(gtk4DropDownSelectionChanged), ih);

    {
      GtkWidget* popover = gtk_widget_get_last_child(ih->handle);
      if (popover && GTK_IS_POPOVER(popover))
        g_signal_connect(popover, "notify::visible", G_CALLBACK(gtk4DropDownPopoverNotifyVisible), ih);
    }
  }
  else
  {
    GtkPolicyType scrollbar_policy;

    if (!ih->data->has_editbox && ih->data->is_multiple)
      selection_model = GTK_SELECTION_MODEL(gtk_multi_selection_new(list_model));
    else
    {
      selection_model = GTK_SELECTION_MODEL(gtk_single_selection_new(list_model));

      g_object_set(selection_model, "autoselect", FALSE, "can-unselect", TRUE, NULL);
    }

    gtk4ListSetSelectionModel(ih, selection_model);

    ih->handle = gtk_list_view_new(selection_model, factory);

    if (!ih->handle)
      return IUP_ERROR;

    gtk_list_view_set_show_separators(GTK_LIST_VIEW(ih->handle), FALSE);
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(ih->handle), FALSE);

    if (ih->data->show_dragdrop && !ih->data->is_multiple)
    {
      GtkDropTarget* drop_target = gtk_drop_target_new(G_TYPE_UINT, GDK_ACTION_MOVE | GDK_ACTION_COPY);
      g_signal_connect(drop_target, "drop", G_CALLBACK(gtk4ListDragDrop), ih);
      gtk_widget_add_controller(ih->handle, GTK_EVENT_CONTROLLER(drop_target));
    }

    scrolled_window = (GtkScrolledWindow*)gtk_scrolled_window_new();

    {
      int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
      if (visiblelines > 0 && !ih->data->has_editbox)
      {
        int char_height;
        iupdrvFontGetCharSize(ih, NULL, &char_height);

        int content_h = char_height;
        iupdrvListAddItemSpace(ih, &content_h);
        content_h += 2 * ih->data->spacing;
        content_h = content_h * visiblelines;

        gtk_scrolled_window_set_min_content_height(scrolled_window, content_h);
      }
    }

    if (ih->data->has_editbox)
    {
      int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
      GtkWidget* container;

      /* For VISIBLELINES, use GtkFixed to avoid GtkBox enforcing scrolled_window's 46px minimum */
      if (visiblelines > 0)
      {
        container = gtk_fixed_new();
      }
      else
      {
        container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_set_homogeneous(GTK_BOX(container), FALSE);
      }

      gtk_widget_set_vexpand(container, FALSE);
      gtk_widget_set_hexpand(container, FALSE);

      GtkWidget* entry = gtk_entry_new();
      gtk_widget_set_vexpand(entry, FALSE);
      gtk_widget_set_hexpand(entry, FALSE);
      gtk_widget_set_valign(entry, GTK_ALIGN_CENTER);
      iupgtk4ClearSizeStyleCSS(entry);

      iupAttribSet(ih, "_IUPGTK4_ENTRY", (char*)entry);

      if (visiblelines > 0)
      {

        /* For EDITBOX, VISIBLELINES includes the entry line, so list shows (visiblelines - 1) items */
        int list_items = visiblelines - 1;
        if (list_items < 1) list_items = 1;

        int char_width, char_height;
        iupdrvFontGetCharSize(ih, &char_width, &char_height);

        int content_h = char_height;
        iupdrvListAddItemSpace(ih, &content_h);
        content_h += 2 * ih->data->spacing;
        content_h = content_h * list_items;

        int scrolled_window_frame = 2;  /* CSS border, same as plain list and multiline text */
        int total_h = content_h + scrolled_window_frame;

        gtk_widget_set_size_request(GTK_WIDGET(scrolled_window), -1, total_h);
        gtk_widget_set_vexpand(GTK_WIDGET(scrolled_window), FALSE);
        gtk_widget_set_valign(GTK_WIDGET(scrolled_window), GTK_ALIGN_START);

        int entry_min_h, entry_nat_h;
        gtk_widget_measure(entry, GTK_ORIENTATION_VERTICAL, -1, &entry_min_h, &entry_nat_h, NULL, NULL);

        gtk_fixed_put(GTK_FIXED(container), entry, 0, 0);

        gtk_fixed_put(GTK_FIXED(container), GTK_WIDGET(scrolled_window), 0, entry_nat_h);

        iupAttribSetInt(ih, "_IUPGTK4_ENTRY_HEIGHT", entry_nat_h);

        /* Mark container and scrolled_window so layout manager doesn't enforce GTK's minimums */
        g_object_set_data(G_OBJECT(container), "iup-visiblelines-set", (gpointer)"1");
        g_object_set_data(G_OBJECT(scrolled_window), "iup-visiblelines-set", (gpointer)"1");
      }
      else
      {
        gtk_box_append(GTK_BOX(container), entry);
        gtk_widget_set_vexpand((GtkWidget*)scrolled_window, TRUE);
        gtk_box_append(GTK_BOX(container), (GtkWidget*)scrolled_window);
      }

      iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)container);
      iupAttribSet(ih, "_IUPGTK4_SCROLLED_WINDOW", (char*)scrolled_window);

      iupgtk4SetCanFocus(ih->handle, 0);
      if (!iupAttribGetBoolean(ih, "CANFOCUS"))
        iupgtk4SetCanFocus(entry, 0);

      iupgtk4SetupEnterLeaveEvents(entry, ih);
      iupgtk4SetupFocusEvents(entry, ih);
      iupAttribSet(ih, "_IUPGTK4_FOCUSWIDGET", (char*)entry);

      GtkEventController* key_controller = gtk_event_controller_key_new();
      gtk_event_controller_set_propagation_phase(key_controller, GTK_PHASE_CAPTURE);
      gtk_widget_add_controller(entry, key_controller);
      g_signal_connect(key_controller, "key-pressed", G_CALLBACK(gtk4ListEditKeyPressEvent), ih);
      g_signal_connect(key_controller, "key-released", G_CALLBACK(gtk4ListEditKeyReleaseEvent), ih);

      GtkGesture* click_gesture = gtk_gesture_click_new();
      gtk_widget_add_controller(entry, GTK_EVENT_CONTROLLER(click_gesture));
      g_signal_connect(click_gesture, "pressed", G_CALLBACK(gtk4ListEditButtonPressed), ih);

      {
        GtkEditable* delegate = gtk_editable_get_delegate(GTK_EDITABLE(entry));
        if (delegate)
        {
          g_signal_connect(G_OBJECT(delegate), "delete-text", G_CALLBACK(gtk4ListEditDeleteText), ih);
          g_signal_connect(G_OBJECT(delegate), "insert-text", G_CALLBACK(gtk4ListEditInsertText), ih);
        }
      }
      g_signal_connect(G_OBJECT(entry), "changed", G_CALLBACK(gtk4ListEditChanged), ih);
    }
    else
    {
      iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)scrolled_window);

      if (!iupAttribGetBoolean(ih, "CANFOCUS"))
        iupgtk4SetCanFocus(ih->handle, 0);

      iupgtk4SetupEnterLeaveEvents(ih->handle, ih);
      iupgtk4SetupFocusEvents(ih->handle, ih);

      GtkEventController* key_controller = gtk_event_controller_key_new();
      gtk_event_controller_set_propagation_phase(key_controller, GTK_PHASE_CAPTURE);
      gtk_widget_add_controller(ih->handle, key_controller);
      g_signal_connect(key_controller, "key-pressed", G_CALLBACK(gtk4ListSimpleKeyPressEvent), ih);
    }

    gtk_scrolled_window_set_child(scrolled_window, ih->handle);
    gtk_scrolled_window_set_has_frame(scrolled_window, TRUE);

    if (ih->data->sb)
    {
      if (iupAttribGetBoolean(ih, "AUTOHIDE"))
        scrollbar_policy = GTK_POLICY_AUTOMATIC;
      else
        scrollbar_policy = GTK_POLICY_ALWAYS;
    }
    else
    {
      /* max_content_height only clamps when the scrollbar policy is not NEVER */
      int visiblelines = iupAttribGetInt(ih, "VISIBLELINES");
      if (visiblelines > 0)
        scrollbar_policy = GTK_POLICY_AUTOMATIC;
      else
        scrollbar_policy = GTK_POLICY_NEVER;
    }

    gtk_scrolled_window_set_policy(scrolled_window, scrollbar_policy, scrollbar_policy);

    g_signal_connect(selection_model, "selection-changed", G_CALLBACK(gtk4ListViewSelectionChanged), ih);
    g_signal_connect(ih->handle, "activate", G_CALLBACK(gtk4ListViewItemActivated), ih);

    iupgtk4SetupMotionEvents(ih->handle, ih);
    iupgtk4SetupButtonEvents(ih->handle, ih);
  }

  iupgtk4ClearSizeStyleCSS(ih->handle);

  iupgtk4AddToParent(ih);

  if (scrolled_window)
    gtk_widget_realize((GtkWidget*)scrolled_window);
  gtk_widget_realize(ih->handle);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  IupSetCallback(ih, "_IUP_XY2POS_CB", (Icallback)gtk4ListConvertXYToPos);

  if (!ih->data->is_virtual)
    iupListSetInitialItems(ih);

  gtk4ListUpdateMinSize(ih);

  iupgtk4UpdateMnemonic(ih);

  return IUP_NOERROR;
}

IUP_SDK_API void* iupdrvListGetImageHandle(Ihandle* ih, int id)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), id - 1);
    if (item)
    {
      GdkTexture* texture = iup_list_item_get_image(item);
      g_object_unref(item);
      return texture;
    }
  }
  return NULL;
}

IUP_SDK_API int iupdrvListSetImageHandle(Ihandle* ih, int id, void* hImage)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), id);
    if (item)
    {
      iup_list_item_set_image(item, (GdkTexture*)hImage);
      g_object_unref(item);
    }
  }
  return 0;
}

static char* gtk4ListGetImageNativeHandleAttribId(Ihandle* ih, int id)
{
  GListStore* store = gtk4ListGetGListStore(ih);

  if (store)
  {
    IupListItem* item = g_list_model_get_item(G_LIST_MODEL(store), id - 1);
    if (item)
    {
      GdkTexture* texture = iup_list_item_get_image(item);
      g_object_unref(item);
      return (char*)texture;
    }
  }
  return NULL;
}

static void gtk4ListUnMapMethod(Ihandle* ih)
{
  if (ih->data->is_virtual)
  {
    IupGtk4VirtualListModel* model = (IupGtk4VirtualListModel*)iupAttribGet(ih, "_IUPGTK4_VIRTUAL_MODEL");
    if (model)
    {
      iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", "1");
      iup_gtk4_virtual_list_model_set_count(model, 0);
      iupAttribSet(ih, "_IUPLIST_IGNORE_ACTION", NULL);
      model->ih = NULL;
      g_object_unref(model);
      iupAttribSet(ih, "_IUPGTK4_VIRTUAL_MODEL", NULL);
    }
  }

  iupdrvBaseUnMapMethod(ih);
}

static int gtk4ListSetRecord(Ihandle* ih, const char* value, IattribSetFunc set)
{
  int ret = set(ih, value);
  if (ih->handle && ih->data->has_editbox)
    ih->data->last_caret_pos = IupGetInt(ih, "CARETPOS");
  return ret;
}

static int gtk4ListSetValueAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetValueAttrib);
}

static int gtk4ListSetCaretAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetCaretAttrib);
}

static int gtk4ListSetCaretPosAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetCaretPosAttrib);
}

static int gtk4ListSetSelectionAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetSelectionAttrib);
}

static int gtk4ListSetSelectionPosAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetSelectionPosAttrib);
}

static int gtk4ListSetSelectedTextAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetSelectedTextAttrib);
}

static int gtk4ListSetInsertAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetInsertAttrib);
}

static int gtk4ListSetAppendAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetAppendAttrib);
}

static int gtk4ListSetScrollToAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetScrollToAttrib);
}

static int gtk4ListSetScrollToPosAttribRecord(Ihandle* ih, const char* value)
{
  return gtk4ListSetRecord(ih, value, gtk4ListSetScrollToPosAttrib);
}

IUP_SDK_API void iupdrvListInitClass(Iclass* ic)
{
  ic->Map = gtk4ListMapMethod;
  ic->UnMap = gtk4ListUnMapMethod;

  iupClassRegisterAttribute(ic, "FONT", NULL, gtk4ListSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtk4ListSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtk4ListSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "VALUE", gtk4ListGetValueAttrib, gtk4ListSetValueAttribRecord, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IDVALUE", gtk4ListGetIdValueAttrib, iupListSetIdValueAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SHOWDROPDOWN", NULL, gtk4ListSetShowDropdownAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPITEM", NULL, gtk4ListSetTopItemAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPACING", iupListGetSpacingAttrib, gtk4ListSetSpacingAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "PADDING", iupListGetPaddingAttrib, gtk4ListSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", gtk4ListGetSelectedTextAttrib, gtk4ListSetSelectedTextAttribRecord, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", gtk4ListGetSelectionAttrib, gtk4ListSetSelectionAttribRecord, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", gtk4ListGetSelectionPosAttrib, gtk4ListSetSelectionPosAttribRecord, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", gtk4ListGetCaretAttrib, gtk4ListSetCaretAttribRecord, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", gtk4ListGetCaretPosAttrib, gtk4ListSetCaretPosAttribRecord, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", NULL, gtk4ListSetInsertAttribRecord, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", NULL, gtk4ListSetAppendAttribRecord, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", gtk4ListGetReadOnlyAttrib, gtk4ListSetReadOnlyAttrib, NULL, NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "CUEBANNER", NULL, gtk4ListSetCueBannerAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "NC", iupListGetNCAttrib, gtk4ListSetNCAttrib, NULL, NULL, IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CLIPBOARD", NULL, gtk4ListSetClipboardAttrib, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", NULL, gtk4ListSetScrollToAttribRecord, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", NULL, gtk4ListSetScrollToPosAttribRecord, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "IMAGE", NULL, gtk4ListSetImageAttrib, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGENATIVEHANDLE", gtk4ListGetImageNativeHandleAttribId, NULL, IUPAF_NO_STRING | IUPAF_READONLY | IUPAF_NO_INHERIT);

  /* Not Supported */
  iupClassRegisterAttribute(ic, "VISIBLEITEMS", NULL, NULL, IUPAF_SAMEASSYSTEM, "5", IUPAF_NOT_SUPPORTED);
  iupClassRegisterAttribute(ic, "DROPEXPAND", NULL, NULL, IUPAF_SAMEASSYSTEM, "Yes", IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUTOREDRAW", NULL, NULL, IUPAF_SAMEASSYSTEM, "Yes", IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
