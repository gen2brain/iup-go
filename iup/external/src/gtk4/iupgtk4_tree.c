/** \file
 * \brief Tree Control
 *
 * See Copyright Notice in iup.h
 */

#include <gtk/gtk.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"
#include "iup_tree.h"

#include "iupgtk4_drv.h"

#define ITREE_INDENTATION_DEFAULT 12


/*****************************************************************************/
/* Helper functions                                                          */
/*****************************************************************************/

IUP_DRV_API int iupgtk4GetColor(const char* value, GdkRGBA* color)
{
  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
  {
    iupgtk4ColorSetRGB(color, r, g, b);
    return 1;
  }
  return 0;
}

/*****************************************************************************/
/* IupGtk4TreeNode GObject - Holds data for a single tree node               */
/*****************************************************************************/

#define IUP_GTK4_TYPE_TREE_NODE (iup_gtk4_tree_node_get_type())
G_DECLARE_FINAL_TYPE(IupGtk4TreeNode, iup_gtk4_tree_node, IUP_GTK4, TREE_NODE, GObject)

struct _IupGtk4TreeNode
{
  GObject parent_instance;

  char* title;
  int kind;                        /* ITREE_BRANCH or ITREE_LEAF */
  GdkTexture* image;
  GdkTexture* image_expanded;
  gboolean has_image;
  gboolean has_image_expanded;
  GdkRGBA* color;
  PangoFontDescription* font;
  gboolean selected;
  gboolean check;
  gboolean three_state;
  gboolean toggle_visible;

  GListStore* children;            /* Child nodes (NULL for leaves until first child added) */
  IupGtk4TreeNode* parent;         /* Parent node (NULL for root level) */
  void* userdata;
  Ihandle* ih;                     /* Back-reference to IUP handle */
};

enum {
  PROP_NODE_0,
  PROP_NODE_TITLE,
  PROP_NODE_KIND,
  PROP_NODE_IMAGE,
  PROP_NODE_IMAGE_EXPANDED,
  PROP_NODE_HAS_IMAGE,
  PROP_NODE_HAS_IMAGE_EXPANDED,
  PROP_NODE_COLOR,
  PROP_NODE_FONT,
  PROP_NODE_SELECTED,
  PROP_NODE_CHECK,
  PROP_NODE_THREE_STATE,
  PROP_NODE_TOGGLE_VISIBLE,
  PROP_NODE_CHILDREN,
  PROP_NODE_EXPANDABLE,
  N_NODE_PROPERTIES
};

static GParamSpec* node_properties[N_NODE_PROPERTIES] = { NULL, };

G_DEFINE_TYPE(IupGtk4TreeNode, iup_gtk4_tree_node, G_TYPE_OBJECT)

static void
iup_gtk4_tree_node_dispose(GObject* object)
{
  IupGtk4TreeNode* self = IUP_GTK4_TREE_NODE(object);

  g_clear_object(&self->children);
  g_clear_object(&self->image);
  g_clear_object(&self->image_expanded);

  G_OBJECT_CLASS(iup_gtk4_tree_node_parent_class)->dispose(object);
}

static void
iup_gtk4_tree_node_finalize(GObject* object)
{
  IupGtk4TreeNode* self = IUP_GTK4_TREE_NODE(object);

  g_free(self->title);
  if (self->color)
    gdk_rgba_free(self->color);
  if (self->font)
    pango_font_description_free(self->font);

  G_OBJECT_CLASS(iup_gtk4_tree_node_parent_class)->finalize(object);
}

static void
iup_gtk4_tree_node_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec)
{
  IupGtk4TreeNode* self = IUP_GTK4_TREE_NODE(object);

  switch (prop_id)
  {
    case PROP_NODE_TITLE:
      g_value_set_string(value, self->title);
      break;
    case PROP_NODE_KIND:
      g_value_set_int(value, self->kind);
      break;
    case PROP_NODE_IMAGE:
      g_value_set_object(value, self->image);
      break;
    case PROP_NODE_IMAGE_EXPANDED:
      g_value_set_object(value, self->image_expanded);
      break;
    case PROP_NODE_HAS_IMAGE:
      g_value_set_boolean(value, self->has_image);
      break;
    case PROP_NODE_HAS_IMAGE_EXPANDED:
      g_value_set_boolean(value, self->has_image_expanded);
      break;
    case PROP_NODE_COLOR:
      g_value_set_boxed(value, self->color);
      break;
    case PROP_NODE_FONT:
      g_value_set_boxed(value, self->font);
      break;
    case PROP_NODE_SELECTED:
      g_value_set_boolean(value, self->selected);
      break;
    case PROP_NODE_CHECK:
      g_value_set_boolean(value, self->check);
      break;
    case PROP_NODE_THREE_STATE:
      g_value_set_boolean(value, self->three_state);
      break;
    case PROP_NODE_TOGGLE_VISIBLE:
      g_value_set_boolean(value, self->toggle_visible);
      break;
    case PROP_NODE_CHILDREN:
      g_value_set_object(value, self->children);
      break;
    case PROP_NODE_EXPANDABLE:
      g_value_set_boolean(value, self->kind == ITREE_BRANCH);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
      break;
  }
}

static void
iup_gtk4_tree_node_set_property(GObject* object, guint prop_id, const GValue* value, GParamSpec* pspec)
{
  IupGtk4TreeNode* self = IUP_GTK4_TREE_NODE(object);

  switch (prop_id)
  {
    case PROP_NODE_TITLE:
      g_free(self->title);
      self->title = g_value_dup_string(value);
      break;
    case PROP_NODE_KIND:
      self->kind = g_value_get_int(value);
      break;
    case PROP_NODE_IMAGE:
      g_set_object(&self->image, g_value_get_object(value));
      break;
    case PROP_NODE_IMAGE_EXPANDED:
      g_set_object(&self->image_expanded, g_value_get_object(value));
      break;
    case PROP_NODE_HAS_IMAGE:
      self->has_image = g_value_get_boolean(value);
      break;
    case PROP_NODE_HAS_IMAGE_EXPANDED:
      self->has_image_expanded = g_value_get_boolean(value);
      break;
    case PROP_NODE_COLOR:
      if (self->color)
        gdk_rgba_free(self->color);
      self->color = g_value_dup_boxed(value);
      break;
    case PROP_NODE_FONT:
      if (self->font)
        pango_font_description_free(self->font);
      self->font = g_value_dup_boxed(value);
      break;
    case PROP_NODE_SELECTED:
      self->selected = g_value_get_boolean(value);
      break;
    case PROP_NODE_CHECK:
      self->check = g_value_get_boolean(value);
      break;
    case PROP_NODE_THREE_STATE:
      self->three_state = g_value_get_boolean(value);
      break;
    case PROP_NODE_TOGGLE_VISIBLE:
      self->toggle_visible = g_value_get_boolean(value);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
      break;
  }
}

static void
iup_gtk4_tree_node_class_init(IupGtk4TreeNodeClass* klass)
{
  GObjectClass* object_class = G_OBJECT_CLASS(klass);

  object_class->dispose = iup_gtk4_tree_node_dispose;
  object_class->finalize = iup_gtk4_tree_node_finalize;
  object_class->get_property = iup_gtk4_tree_node_get_property;
  object_class->set_property = iup_gtk4_tree_node_set_property;

  node_properties[PROP_NODE_TITLE] =
    g_param_spec_string("title", NULL, NULL, "", G_PARAM_READWRITE);

  node_properties[PROP_NODE_KIND] =
    g_param_spec_int("kind", NULL, NULL, ITREE_BRANCH, ITREE_LEAF, ITREE_LEAF, G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY);

  node_properties[PROP_NODE_IMAGE] =
    g_param_spec_object("image", NULL, NULL, GDK_TYPE_TEXTURE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_IMAGE_EXPANDED] =
    g_param_spec_object("image-expanded", NULL, NULL, GDK_TYPE_TEXTURE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_HAS_IMAGE] =
    g_param_spec_boolean("has-image", NULL, NULL, FALSE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_HAS_IMAGE_EXPANDED] =
    g_param_spec_boolean("has-image-expanded", NULL, NULL, FALSE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_COLOR] =
    g_param_spec_boxed("color", NULL, NULL, GDK_TYPE_RGBA, G_PARAM_READWRITE);

  node_properties[PROP_NODE_FONT] =
    g_param_spec_boxed("font", NULL, NULL, PANGO_TYPE_FONT_DESCRIPTION, G_PARAM_READWRITE);

  node_properties[PROP_NODE_SELECTED] =
    g_param_spec_boolean("selected", NULL, NULL, FALSE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_CHECK] =
    g_param_spec_boolean("check", NULL, NULL, FALSE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_THREE_STATE] =
    g_param_spec_boolean("three-state", NULL, NULL, FALSE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_TOGGLE_VISIBLE] =
    g_param_spec_boolean("toggle-visible", NULL, NULL, TRUE, G_PARAM_READWRITE);

  node_properties[PROP_NODE_CHILDREN] =
    g_param_spec_object("children", NULL, NULL, G_TYPE_LIST_MODEL, G_PARAM_READABLE);

  node_properties[PROP_NODE_EXPANDABLE] =
    g_param_spec_boolean("expandable", NULL, NULL, FALSE, G_PARAM_READABLE);

  g_object_class_install_properties(object_class, N_NODE_PROPERTIES, node_properties);
}

static void
iup_gtk4_tree_node_init(IupGtk4TreeNode* self)
{
  self->title = g_strdup("");
  self->kind = ITREE_LEAF;
  self->image = NULL;
  self->image_expanded = NULL;
  self->has_image = FALSE;
  self->has_image_expanded = FALSE;
  self->color = NULL;
  self->font = NULL;
  self->selected = FALSE;
  self->check = FALSE;
  self->three_state = FALSE;
  self->toggle_visible = TRUE;
  self->children = NULL;
  self->parent = NULL;
  self->userdata = NULL;
  self->ih = NULL;
}

static IupGtk4TreeNode*
iup_gtk4_tree_node_new(Ihandle* ih, int kind, const char* title)
{
  IupGtk4TreeNode* node = g_object_new(IUP_GTK4_TYPE_TREE_NODE,
                                        "kind", kind,
                                        "title", title ? title : "",
                                        NULL);
  node->ih = ih;

  /* Branches always have a children store, even if empty */
  if (kind == ITREE_BRANCH)
    node->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);

  return node;
}

static void
iup_gtk4_tree_node_add_child(IupGtk4TreeNode* parent, IupGtk4TreeNode* child, int position)
{
  if (!parent->children)
    parent->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);

  child->parent = parent;

  if (position < 0 || position >= (int)g_list_model_get_n_items(G_LIST_MODEL(parent->children)))
    g_list_store_append(parent->children, child);
  else
    g_list_store_insert(parent->children, position, child);
}

static void
iup_gtk4_tree_node_remove_child(IupGtk4TreeNode* parent, int position)
{
  if (parent->children && position >= 0 && position < (int)g_list_model_get_n_items(G_LIST_MODEL(parent->children)))
    g_list_store_remove(parent->children, position);
}

static int
iup_gtk4_tree_node_get_child_count(IupGtk4TreeNode* node)
{
  if (!node->children)
    return 0;
  return g_list_model_get_n_items(G_LIST_MODEL(node->children));
}

static IupGtk4TreeNode*
iup_gtk4_tree_node_get_child(IupGtk4TreeNode* node, int index)
{
  if (!node->children)
    return NULL;
  return g_list_model_get_item(G_LIST_MODEL(node->children), index);
}


/*****************************************************************************/
/* GtkTreeListModel child model creation function                            */
/*****************************************************************************/

static GListModel*
iupgtk4TreeCreateChildModel(gpointer item, gpointer user_data)
{
  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
  (void)user_data;

  if (node->kind == ITREE_BRANCH && node->children != NULL)
  {
    return G_LIST_MODEL(g_object_ref(node->children));
  }

  return NULL;
}


/*****************************************************************************/
/* Helper functions                                                          */
/*****************************************************************************/

static int
iupgtk4TreeGetVisiblePosition(Ihandle* ih, IupGtk4TreeNode* target_node)
{
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  guint n_items = g_list_model_get_n_items(G_LIST_MODEL(tree_model));
  guint i;

  for (i = 0; i < n_items; i++)
  {
    GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, i);
    if (row)
    {
      gpointer item = gtk_tree_list_row_get_item(row);
      g_object_unref(row);

      if (item == target_node)
      {
        g_object_unref(item);
        return (int)i;
      }
      g_object_unref(item);
    }
  }

  return -1;
}

static IupGtk4TreeNode*
iupgtk4TreeGetNodeFromId(Ihandle* ih, int id)
{
  InodeHandle* handle = iupTreeGetNode(ih, id);
  return (IupGtk4TreeNode*)handle;
}

static int
iupgtk4TreeFindNodeId(Ihandle* ih, IupGtk4TreeNode* node)
{
  return iupTreeFindNodeId(ih, (InodeHandle*)node);
}

static int
iupgtk4TreeFindPositionInParent(IupGtk4TreeNode* node)
{
  GListStore* parent_store;
  guint n_items, i;

  if (!node->parent)
  {
    GListStore* root_store = (GListStore*)iupAttribGet(node->ih, "_IUPGTK4_ROOT_STORE");
    parent_store = root_store;
  }
  else
  {
    parent_store = node->parent->children;
  }

  if (!parent_store)
    return -1;

  n_items = g_list_model_get_n_items(G_LIST_MODEL(parent_store));
  for (i = 0; i < n_items; i++)
  {
    gpointer item = g_list_model_get_item(G_LIST_MODEL(parent_store), i);
    gboolean found = (item == node);
    g_object_unref(item);
    if (found)
      return (int)i;
  }

  return -1;
}

static GListStore*
iupgtk4TreeGetParentStore(Ihandle* ih, IupGtk4TreeNode* node)
{
  if (!node->parent)
    return (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
  return node->parent->children;
}

static int
iupgtk4TreeTotalChildCountRec(IupGtk4TreeNode* node)
{
  int count = 0;
  int i, n;

  if (!node->children)
    return 0;

  n = g_list_model_get_n_items(G_LIST_MODEL(node->children));
  for (i = 0; i < n; i++)
  {
    IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(node->children), i);
    count++;
    count += iupgtk4TreeTotalChildCountRec(child);
    g_object_unref(child);
  }

  return count;
}

/* Get toggle check state: 1=checked, 0=unchecked, -1=indeterminate */
static int
iupgtk4TreeToggleGetCheck(IupGtk4TreeNode* node, int show_toggle)
{
  if (node->three_state && show_toggle == 2)
    return -1;
  return node->check ? 1 : 0;
}

/*****************************************************************************/
/* Item widget structure - used by factory callbacks and rename functions    */
/*****************************************************************************/

typedef struct {
  GtkWidget* expander;
  GtkWidget* box;
  GtkWidget* check;
  GtkWidget* image;
  GtkWidget* label;       /* GtkLabel if !show_rename, GtkOverlay containing GtkLabel if show_rename */
  gulong row_notify_handler;
  gulong check_toggled_handler;
} IupGtk4TreeItemWidgets;

static IupGtk4TreeNode*
iupgtk4TreeGetNodeFromVisiblePosition(Ihandle* ih, int pos)
{
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  GtkTreeListRow* row;
  gpointer item;
  IupGtk4TreeNode* node = NULL;

  if (!tree_model || pos < 0)
    return NULL;

  row = gtk_tree_list_model_get_row(tree_model, (guint)pos);
  if (!row)
    return NULL;

  item = gtk_tree_list_row_get_item(row);
  g_object_unref(row);
  if (item)
  {
    node = (IupGtk4TreeNode*)item;
    g_object_unref(item);
  }
  return node;
}

/*****************************************************************************/
/* Rename editing support using GtkLabel + GtkOverlay + GtkText              */
/*****************************************************************************/

static void iupgtk4TreeStartRenameEditing(GtkListItem* list_item);

static void
iupgtk4TreeCleanupRenameEntry(GtkWidget* entry)
{
  GtkWidget* overlay = gtk_widget_get_parent(entry);
  GtkWidget* label;

  if (!overlay || !GTK_IS_OVERLAY(overlay))
    return;

  label = gtk_overlay_get_child(GTK_OVERLAY(overlay));
  gtk_overlay_remove_overlay(GTK_OVERLAY(overlay), entry);
  if (label)
    gtk_widget_set_visible(label, TRUE);
}

static void
iupgtk4TreeFinishRenameEditing(GtkWidget* entry, gpointer user_data, int from_enter)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  GtkTreeListRow* row;
  gpointer item;
  IupGtk4TreeNode* node;
  Ihandle* ih;
  int id;
  GtkWidget* overlay;
  GtkWidget* label;
  const char* new_text;
  const char* old_text;

  overlay = gtk_widget_get_parent(entry);
  if (!overlay || !GTK_IS_OVERLAY(overlay))
    return;

  row = gtk_list_item_get_item(list_item);
  if (!row)
    return;

  item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  node = IUP_GTK4_TREE_NODE(item);
  ih = node->ih;
  id = iupgtk4TreeFindNodeId(ih, node);

  old_text = iupAttribGet(ih, "_IUPTREE_RENAME_OLDTEXT");
  if (!old_text)
  {
    g_object_unref(item);
    return;
  }

  new_text = gtk_editable_get_text(GTK_EDITABLE(entry));

  if (new_text && strcmp(new_text, old_text) != 0)
  {
    IFnis cbRename = (IFnis)IupGetCallback(ih, "RENAME_CB");
    if (cbRename)
    {
      if (cbRename(ih, id, iupgtk4StrConvertFromSystem(new_text)) != IUP_IGNORE)
      {
        g_free(node->title);
        node->title = g_strdup(new_text);

        label = gtk_overlay_get_child(GTK_OVERLAY(overlay));
        if (label)
          gtk_label_set_text(GTK_LABEL(label), new_text);
      }
      else if (from_enter)
      {
        g_object_unref(item);
        return;
      }
    }
    else
    {
      g_free(node->title);
      node->title = g_strdup(new_text);

      label = gtk_overlay_get_child(GTK_OVERLAY(overlay));
      if (label)
        gtk_label_set_text(GTK_LABEL(label), new_text);
    }
  }

  iupAttribSet(ih, "_IUPTREE_RENAME_OLDTEXT", NULL);
  iupAttribSet(ih, "_IUPTREE_EDITING_ENTRY", NULL);

  iupgtk4TreeCleanupRenameEntry(entry);

  g_object_unref(item);
}

static void
iupgtk4TreeCancelRenameEditing(GtkWidget* entry, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  GtkWidget* overlay;
  GtkTreeListRow* row;
  gpointer item;

  overlay = gtk_widget_get_parent(entry);
  if (!overlay || !GTK_IS_OVERLAY(overlay))
    return;

  row = gtk_list_item_get_item(list_item);
  if (row)
  {
    item = gtk_tree_list_row_get_item(row);
    if (item)
    {
      IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
      Ihandle* ih = node->ih;
      iupAttribSet(ih, "_IUPTREE_RENAME_OLDTEXT", NULL);
      iupAttribSet(ih, "_IUPTREE_EDITING_ENTRY", NULL);
      g_object_unref(item);
    }
  }

  iupgtk4TreeCleanupRenameEntry(entry);
}

static void
iupgtk4TreeRenameEntryActivate(GtkWidget* entry, gpointer user_data)
{
  iupgtk4TreeFinishRenameEditing(entry, user_data, 1);
}

static gboolean
iupgtk4TreeRenameEntryKeyPressed(GtkEventControllerKey* controller, guint keyval,
                                  guint keycode, GdkModifierType state, gpointer user_data)
{
  if (keyval == GDK_KEY_Escape)
  {
    GtkWidget* entry = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
    iupgtk4TreeCancelRenameEditing(entry, user_data);
    return TRUE;
  }
  return FALSE;

  (void)keycode;
  (void)state;
}

static gboolean
iupgtk4TreeRenameEntryFocusOutIdle(gpointer entry)
{
  GtkListItem* list_item = g_object_get_data(G_OBJECT(entry), "iup-rename-list-item");
  if (list_item)
  {
    g_object_ref(list_item);
    g_object_set_data(G_OBJECT(entry), "iup-rename-list-item", NULL);
    iupgtk4TreeFinishRenameEditing(GTK_WIDGET(entry), list_item, 0);
    g_object_unref(list_item);
  }
  g_object_unref(entry);
  return G_SOURCE_REMOVE;
}

static void
iupgtk4TreeRenameEntryFocusOut(GtkEventControllerFocus* controller, gpointer user_data)
{
  GtkWidget* entry = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
  g_object_set_data_full(G_OBJECT(entry), "iup-rename-list-item", g_object_ref(user_data), g_object_unref);
  g_idle_add(iupgtk4TreeRenameEntryFocusOutIdle, g_object_ref(entry));
}

static void
iupgtk4TreeStartRenameEditing(GtkListItem* list_item)
{
  IupGtk4TreeItemWidgets* widgets;
  GtkTreeListRow* row;
  gpointer item;
  IupGtk4TreeNode* node;
  Ihandle* ih;
  int id;
  GtkWidget* entry;
  GtkWidget* label;
  GtkEventController* key_controller;
  GtkEventController* focus_controller;

  widgets = g_object_get_data(G_OBJECT(list_item), "iup-widgets");
  if (!widgets || !widgets->label)
    return;

  row = gtk_list_item_get_item(list_item);
  if (!row)
    return;

  item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  node = IUP_GTK4_TREE_NODE(item);
  ih = node->ih;
  id = iupgtk4TreeFindNodeId(ih, node);

  IFni cbShowRename = (IFni)IupGetCallback(ih, "SHOWRENAME_CB");
  if (cbShowRename && cbShowRename(ih, id) == IUP_IGNORE)
  {
    iupAttribSet(ih, "RENAMETEXT", NULL);
    g_object_unref(item);
    return;
  }

  iupAttribSet(ih, "_IUPTREE_RENAME_OLDTEXT", node->title);

  label = gtk_overlay_get_child(GTK_OVERLAY(widgets->label));

  entry = gtk_text_new();
  gtk_editable_set_text(GTK_EDITABLE(entry), node->title ? node->title : "");
  gtk_widget_set_halign(entry, GTK_ALIGN_FILL);
  gtk_widget_set_valign(entry, GTK_ALIGN_FILL);
  gtk_widget_set_hexpand(entry, TRUE);

  g_signal_connect(entry, "activate", G_CALLBACK(iupgtk4TreeRenameEntryActivate), list_item);

  key_controller = gtk_event_controller_key_new();
  g_signal_connect(key_controller, "key-pressed", G_CALLBACK(iupgtk4TreeRenameEntryKeyPressed), list_item);
  gtk_widget_add_controller(entry, key_controller);

  focus_controller = gtk_event_controller_focus_new();
  g_signal_connect(focus_controller, "leave", G_CALLBACK(iupgtk4TreeRenameEntryFocusOut), list_item);
  gtk_widget_add_controller(entry, focus_controller);

  gtk_widget_set_visible(label, FALSE);
  gtk_overlay_add_overlay(GTK_OVERLAY(widgets->label), entry);

  iupAttribSet(ih, "_IUPTREE_EDITING_ENTRY", (char*)entry);

  const char* rename_text = iupAttribGet(ih, "RENAMETEXT");
  if (rename_text)
  {
    gtk_editable_set_text(GTK_EDITABLE(entry), rename_text);
    iupAttribSet(ih, "RENAMETEXT", NULL);
  }

  const char* caret = iupAttribGetStr(ih, "RENAMECARET");
  if (caret)
  {
    int pos = 0;
    if (iupStrToInt(caret, &pos))
    {
      pos--;
      if (pos < 0) pos = 0;
      gtk_editable_set_position(GTK_EDITABLE(entry), pos);
    }
  }

  const char* selection = iupAttribGetStr(ih, "RENAMESELECTION");
  if (selection)
  {
    int start = 0, end = 0;
    if (iupStrToIntInt(selection, &start, &end, ':') == 2)
    {
      start--;
      end--;
      if (start < 0) start = 0;
      if (end < 0) end = 0;
      gtk_editable_select_region(GTK_EDITABLE(entry), start, end);
    }
  }
  else
  {
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
  }

  gtk_widget_grab_focus(entry);

  g_object_unref(item);
}

static void
iupgtk4TreeTakeFocus(Ihandle* ih)
{
  GtkRoot* root = gtk_widget_get_root(ih->handle);
  GtkWidget* focus = root ? gtk_root_get_focus(root) : NULL;

  if ((!focus || (focus != ih->handle && !gtk_widget_is_ancestor(focus, ih->handle))) && iupdrvIsActive(ih))
    gtk_widget_grab_focus(ih->handle);
}

static void
iupgtk4TreeStartRenameNode(Ihandle* ih, IupGtk4TreeNode* node)
{
  GtkListItem* list_item;

  if (!ih->data->show_rename || !node)
    return;

  list_item = g_object_get_data(G_OBJECT(node), "_iup_list_item");
  if (list_item)
    iupgtk4TreeStartRenameEditing(list_item);
}

static void
iupgtk4TreeCancelRenameClick(Ihandle* ih)
{
  guint source = (guint)iupAttribGetInt(ih, "_IUPGTK4_RENAME_TIMER");
  if (source)
    g_source_remove(source);
  iupAttribSet(ih, "_IUPGTK4_RENAME_TIMER", NULL);
}

static gboolean
iupgtk4TreeRenameClickTimeout(gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  iupAttribSet(ih, "_IUPGTK4_RENAME_TIMER", NULL);
  iupgtk4TreeStartRenameNode(ih, iupgtk4TreeGetNodeFromId(ih, IupGetInt(ih, "VALUE")));
  return G_SOURCE_REMOVE;
}

static void
iupgtk4TreeLabelClickReleased(GtkGestureClick* gesture, int n_press, double x, double y, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  GtkTreeListRow* row = gtk_list_item_get_item(list_item);
  gpointer item;
  Ihandle* ih;

  if (!row)
    return;

  item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  ih = IUP_GTK4_TREE_NODE(item)->ih;
  if (n_press == 1 && iupAttribGet(ih, "_IUPGTK4_RENAME_CLICK") == (char*)item)
  {
    int time;
    g_object_get(gtk_widget_get_settings(ih->handle), "gtk-double-click-time", &time, NULL);
    iupAttribSetInt(ih, "_IUPGTK4_RENAME_TIMER", (int)g_timeout_add((guint)time, iupgtk4TreeRenameClickTimeout, ih));
  }
  iupAttribSet(ih, "_IUPGTK4_RENAME_CLICK", NULL);

  g_object_unref(item);
  (void)gesture;
  (void)x;
  (void)y;
}

static void
iupgtk4TreeLabelClickPressed(GtkGestureClick* gesture, int n_press, double x, double y, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));

  GtkTreeListRow* row = gtk_list_item_get_item(list_item);
  if (!row)
    return;

  gpointer item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
  Ihandle* ih = node->ih;
  int id = iupgtk4TreeFindNodeId(ih, node);

  iupgtk4TreeTakeFocus(ih);

  if (button == GDK_BUTTON_SECONDARY)
  {
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);

    IFni cb = (IFni)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cb)
      cb(ih, id);

    g_object_unref(item);
    return;
  }

  iupgtk4TreeCancelRenameClick(ih);
  iupAttribSet(ih, "_IUPGTK4_RENAME_CLICK", NULL);

  if (button == GDK_BUTTON_PRIMARY && n_press == 1 && ih->data->show_rename == ITREE_RENAME_YES &&
      gtk_list_item_get_selected(list_item) && id == IupGetInt(ih, "VALUE"))
  {
    GdkModifierType state = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
    if (!(state & (GDK_SHIFT_MASK | GDK_CONTROL_MASK)))
      iupAttribSet(ih, "_IUPGTK4_RENAME_CLICK", (char*)item);
  }

  g_object_unref(item);
  (void)x;
  (void)y;
}

/*****************************************************************************/
/* GtkSignalListItemFactory callbacks                                        */
/*****************************************************************************/

static GdkTexture*
iupgtk4TreeGetNodeTexture(Ihandle* ih, IupGtk4TreeNode* node, gboolean expanded)
{
  if (node->kind == ITREE_BRANCH)
  {
    if (expanded)
    {
      if (node->has_image_expanded && node->image_expanded)
        return node->image_expanded;
      return ih->data->def_image_expanded;
    }

    if (node->has_image && node->image)
      return node->image;
    return ih->data->def_image_collapsed;
  }

  if (node->has_image && node->image)
    return node->image;
  return ih->data->def_image_leaf;
}

static void
iupgtk4TreeRowExpandedChanged(GObject* row, GParamSpec* pspec, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  IupGtk4TreeItemWidgets* widgets = g_object_get_data(G_OBJECT(list_item), "iup-widgets");
  GtkTreeListRow* tree_row = GTK_TREE_LIST_ROW(row);

  if (!widgets)
    return;

  gpointer item = gtk_tree_list_row_get_item(tree_row);
  if (!item)
    return;

  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
  Ihandle* ih = node->ih;
  gboolean expanded = gtk_tree_list_row_get_expanded(tree_row);

  GdkTexture* texture = iupgtk4TreeGetNodeTexture(ih, node, expanded);

  if (texture && widgets->image)
  {
    GdkPaintable* paintable = iupgtk4ImageNewPaintable(texture);
    gtk_image_set_from_paintable(GTK_IMAGE(widgets->image), paintable);
    g_object_unref(paintable);
  }

  if (!iupAttribGet(ih, "_IUPTREE_IGNORE_BRANCH_CB"))
  {
    int id = iupgtk4TreeFindNodeId(ih, node);
    if (expanded)
    {
      IFni cb = (IFni)IupGetCallback(ih, "BRANCHOPEN_CB");
      if (cb)
        cb(ih, id);
    }
    else
    {
      IFni cb = (IFni)IupGetCallback(ih, "BRANCHCLOSE_CB");
      if (cb)
        cb(ih, id);
    }
  }

  g_object_unref(item);
  (void)pspec;
}

static void
iupgtk4TreeCheckToggled(GtkCheckButton* check, gpointer user_data)
{
  GtkListItem* list_item = GTK_LIST_ITEM(user_data);
  GtkTreeListRow* row = gtk_list_item_get_item(list_item);

  if (!row)
    return;

  gpointer item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
  Ihandle* ih = node->ih;

  gboolean active = gtk_check_button_get_active(check);
  node->check = active;

  IFnii cb = (IFnii)IupGetCallback(ih, "TOGGLEVALUE_CB");
  if (cb)
  {
    int id = iupgtk4TreeFindNodeId(ih, node);
    cb(ih, id, active ? 1 : 0);
  }

  if (iupAttribGetBoolean(ih, "MARKWHENTOGGLE"))
  {
    int id = iupgtk4TreeFindNodeId(ih, node);
    IupSetAttributeId(ih, "MARKED", id, active ? "Yes" : "No");
  }

  g_object_unref(item);
}

static void
iupgtk4TreeSetupCb(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IupGtk4TreeItemWidgets* widgets = g_new0(IupGtk4TreeItemWidgets, 1);

  widgets->expander = gtk_tree_expander_new();
  if (iupAttribGetBoolean(ih, "HIDEBUTTONS"))
    gtk_tree_expander_set_hide_expander(GTK_TREE_EXPANDER(widgets->expander), TRUE);
  widgets->box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  widgets->image = gtk_image_new();

  if (ih->data->show_rename)
  {
    GtkWidget* overlay;
    GtkWidget* label;
    GtkGesture* click_gesture;

    overlay = gtk_overlay_new();
    label = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_set_hexpand(label, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), label);
    gtk_widget_set_hexpand(overlay, TRUE);

    click_gesture = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gesture), 0);
    g_signal_connect(click_gesture, "pressed", G_CALLBACK(iupgtk4TreeLabelClickPressed), list_item);
    g_signal_connect(click_gesture, "released", G_CALLBACK(iupgtk4TreeLabelClickReleased), list_item);
    gtk_widget_add_controller(label, GTK_EVENT_CONTROLLER(click_gesture));

    g_object_set_data(G_OBJECT(overlay), "iup-list-item", list_item);

    widgets->label = overlay;
  }
  else
  {
    widgets->label = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(widgets->label), 0.0);
    gtk_widget_set_hexpand(widgets->label, TRUE);
  }

  if (ih->data->show_toggle)
  {
    widgets->check = gtk_check_button_new();
    gtk_box_append(GTK_BOX(widgets->box), widgets->check);
  }

  gtk_box_append(GTK_BOX(widgets->box), widgets->image);
  gtk_box_append(GTK_BOX(widgets->box), widgets->label);

  gtk_tree_expander_set_child(GTK_TREE_EXPANDER(widgets->expander), widgets->box);
  gtk_list_item_set_child(list_item, widgets->expander);

  /* Disable list item focus, keep it in expander for keybindings */
  gtk_list_item_set_focusable(list_item, FALSE);

  g_object_set_data_full(G_OBJECT(list_item), "iup-widgets", widgets, g_free);

  (void)factory;
}

/* the ring marks the focus node only where the selection does not already show it */
static int
iupgtk4TreeFocusRingVisible(Ihandle* ih, IupGtk4TreeNode* node, GtkTreeListRow* row)
{
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));
  GtkBitset* selected;
  int visible;

  if (!iupAttribGet(ih, "_IUPGTK4_TREE_HASFOCUS") ||
      iupgtk4TreeFindNodeId(ih, node) != iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID"))
    return 0;

  if (!selection)
    return 1;

  selected = gtk_selection_model_get_selection(selection);
  visible = gtk_bitset_get_size(selected) > 1 || !gtk_bitset_contains(selected, gtk_tree_list_row_get_position(row));
  gtk_bitset_unref(selected);
  return visible;
}

static void
iupgtk4TreeUpdateItemWidgets(Ihandle* ih, IupGtk4TreeItemWidgets* widgets, IupGtk4TreeNode* node, GtkTreeListRow* row)
{
  /* widgets->label is GtkOverlay (if show_rename) or GtkLabel */
  if (ih->data->show_rename)
  {
    GtkWidget* label = gtk_overlay_get_child(GTK_OVERLAY(widgets->label));
    gtk_label_set_text(GTK_LABEL(label), node->title ? node->title : "");
  }
  else
  {
    gtk_label_set_text(GTK_LABEL(widgets->label), node->title ? node->title : "");
  }

  GdkTexture* texture = iupgtk4TreeGetNodeTexture(ih, node, gtk_tree_list_row_get_expanded(row));

  if (texture)
  {
    GdkPaintable* paintable = iupgtk4ImageNewPaintable(texture);
    gtk_image_set_from_paintable(GTK_IMAGE(widgets->image), paintable);
    g_object_unref(paintable);
  }
  else
  {
    gtk_image_clear(GTK_IMAGE(widgets->image));
  }

  {
    GtkWidget* label_widget = ih->data->show_rename ?
      gtk_overlay_get_child(GTK_OVERLAY(widgets->label)) : widgets->label;

    if (node->font)
    {
      PangoAttrList* attrs = pango_attr_list_new();
      pango_attr_list_insert(attrs, pango_attr_font_desc_new(node->font));
      gtk_label_set_attributes(GTK_LABEL(label_widget), attrs);
      pango_attr_list_unref(attrs);
    }
    else
    {
      gtk_label_set_attributes(GTK_LABEL(label_widget), NULL);
    }

    if (node->color)
    {
      PangoAttrList* attrs = gtk_label_get_attributes(GTK_LABEL(label_widget));
      if (!attrs)
        attrs = pango_attr_list_new();
      else
        attrs = pango_attr_list_copy(attrs);

      PangoAttribute* color_attr = pango_attr_foreground_new(
        (guint16)(node->color->red * 65535),
        (guint16)(node->color->green * 65535),
        (guint16)(node->color->blue * 65535));
      pango_attr_list_insert(attrs, color_attr);
      gtk_label_set_attributes(GTK_LABEL(label_widget), attrs);
      pango_attr_list_unref(attrs);
    }
  }

  if (widgets->check)
  {
    if (!node->toggle_visible && iupAttribGetBoolean(ih, "EMPTYAS3STATE"))
    {
      gtk_widget_set_visible(widgets->check, TRUE);
      gtk_widget_set_can_target(widgets->check, FALSE);
      gtk_check_button_set_active(GTK_CHECK_BUTTON(widgets->check), FALSE);
      gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(widgets->check), TRUE);
    }
    else
    {
      gtk_widget_set_visible(widgets->check, node->toggle_visible);
      gtk_widget_set_can_target(widgets->check, TRUE);
      gtk_check_button_set_active(GTK_CHECK_BUTTON(widgets->check), node->check);
      gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(widgets->check), ih->data->show_toggle == 2 && node->three_state);
    }
  }

  if (iupgtk4TreeFocusRingVisible(ih, node, row))
    gtk_widget_add_css_class(widgets->box, "iup-tree-focus");
  else
    gtk_widget_remove_css_class(widgets->box, "iup-tree-focus");
}

static void
iupgtk4TreeNotifyNodeChanged(Ihandle* ih, IupGtk4TreeNode* node)
{
  GtkListItem* list_item = g_object_get_data(G_OBJECT(node), "_iup_list_item");
  IupGtk4TreeItemWidgets* widgets;
  GtkTreeListRow* row;

  if (!list_item)
    return;

  widgets = g_object_get_data(G_OBJECT(list_item), "iup-widgets");
  row = gtk_list_item_get_item(list_item);
  if (!widgets || !row)
    return;

  if (widgets->check_toggled_handler)
    g_signal_handler_block(widgets->check, widgets->check_toggled_handler);

  iupgtk4TreeUpdateItemWidgets(ih, widgets, node, row);

  if (widgets->check_toggled_handler)
    g_signal_handler_unblock(widgets->check, widgets->check_toggled_handler);
}

static void
iupgtk4TreeUpdateFocusRing(Ihandle* ih)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID"));
  if (node)
    iupgtk4TreeNotifyNodeChanged(ih, node);
}

static void
iupgtk4TreeFocusEnter(GtkEventControllerFocus* controller, Ihandle* ih)
{
  iupAttribSet(ih, "_IUPGTK4_TREE_HASFOCUS", "1");
  iupgtk4TreeUpdateFocusRing(ih);
  (void)controller;
}

static void
iupgtk4TreeFocusLeave(GtkEventControllerFocus* controller, Ihandle* ih)
{
  iupAttribSet(ih, "_IUPGTK4_TREE_HASFOCUS", NULL);
  iupgtk4TreeUpdateFocusRing(ih);
  (void)controller;
}

static void
iupgtk4TreeSetFocusId(Ihandle* ih, int new_id)
{
  int old_id = iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID");
  IupGtk4TreeNode* node;

  if (old_id == new_id)
    return;

  iupAttribSetInt(ih, "_IUPGTK4_FOCUS_ID", new_id);

  if (old_id >= 0)
  {
    node = iupgtk4TreeGetNodeFromId(ih, old_id);
    if (node)
      iupgtk4TreeNotifyNodeChanged(ih, node);
  }
  if (new_id >= 0)
  {
    node = iupgtk4TreeGetNodeFromId(ih, new_id);
    if (node)
      iupgtk4TreeNotifyNodeChanged(ih, node);
  }
}

static void
iupgtk4TreeBindCb(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  IupGtk4TreeItemWidgets* widgets = g_object_get_data(G_OBJECT(list_item), "iup-widgets");
  GtkTreeListRow* row = gtk_list_item_get_item(list_item);

  if (!widgets || !row)
    return;

  gpointer item = gtk_tree_list_row_get_item(row);
  if (!item)
    return;

  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);

  /* Store reference from node to its current list_item */
  g_object_set_data(G_OBJECT(node), "_iup_list_item", list_item);

  gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(widgets->expander), row);

  iupgtk4TreeUpdateItemWidgets(ih, widgets, node, row);

  if (widgets->check)
  {
    widgets->check_toggled_handler = g_signal_connect(widgets->check, "toggled",
                                                       G_CALLBACK(iupgtk4TreeCheckToggled), list_item);
  }

  widgets->row_notify_handler = g_signal_connect(row, "notify::expanded",
                                                  G_CALLBACK(iupgtk4TreeRowExpandedChanged), list_item);

  g_object_unref(item);
  (void)factory;
}

static void
iupgtk4TreeUnbindCb(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  IupGtk4TreeItemWidgets* widgets = g_object_get_data(G_OBJECT(list_item), "iup-widgets");
  GtkTreeListRow* row = gtk_list_item_get_item(list_item);

  if (row)
  {
    gpointer item = gtk_tree_list_row_get_item(row);
    if (item)
    {
      if (g_object_get_data(G_OBJECT(item), "_iup_list_item") == list_item)
        g_object_set_data(G_OBJECT(item), "_iup_list_item", NULL);
      g_object_unref(item);
    }
  }

  if (widgets)
  {
    if (row && widgets->row_notify_handler)
    {
      g_signal_handler_disconnect(row, widgets->row_notify_handler);
      widgets->row_notify_handler = 0;
    }

    if (widgets->check && widgets->check_toggled_handler)
    {
      g_signal_handler_disconnect(widgets->check, widgets->check_toggled_handler);
      widgets->check_toggled_handler = 0;
    }

    gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(widgets->expander), NULL);
  }

  (void)factory;
  (void)user_data;
}

static void
iupgtk4TreeTeardownCb(GtkListItemFactory* factory, GtkListItem* list_item, gpointer user_data)
{
  /* Widget data is automatically freed by g_object_set_data_full */
  (void)factory;
  (void)list_item;
  (void)user_data;
}

/*****************************************************************************/
/* Selection handling                                                        */
/*****************************************************************************/

static void
iupgtk4TreeSelectionChanged(GtkSelectionModel* selection, guint position, guint n_items, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GtkTreeListModel* tree_model;
  IFnii cbSelec;
  guint i;

  if (iupAttribGet(ih, "_IUPTREE_IGNORE_SELECTION_CB"))
  {
    iupgtk4TreeUpdateFocusRing(ih);
    return;
  }

  tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  if (!tree_model)
    return;

  cbSelec = (IFnii)IupGetCallback(ih, "SELECTION_CB");

  int focus_id = -1;
  for (i = position; i < position + n_items; i++)
  {
    GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, i);
    if (row)
    {
      gpointer item = gtk_tree_list_row_get_item(row);
      if (item)
      {
        IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
        gboolean selected = gtk_selection_model_is_selected(selection, i);
        int id = iupgtk4TreeFindNodeId(ih, node);

        node->selected = selected;

        if (selected)
          focus_id = id;

        if (cbSelec)
          cbSelec(ih, id, selected ? 1 : 0);

        g_object_unref(item);
      }
      g_object_unref(row);
    }
  }

  if (focus_id >= 0)
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    iupgtk4TreeSetFocusId(ih, focus_id);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
  }

  iupgtk4TreeUpdateFocusRing(ih);
}

/*****************************************************************************/
/* Row activation                                                            */
/*****************************************************************************/

static void
iupgtk4TreeRowActivated(GtkListView* list_view, guint position, gpointer user_data)
{
  Ihandle* ih = (Ihandle*)user_data;
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));

  iupgtk4TreeCancelRenameClick(ih);

  GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, position);
  if (!row)
    return;

  gpointer item = gtk_tree_list_row_get_item(row);
  if (!item)
  {
    g_object_unref(row);
    return;
  }

  IupGtk4TreeNode* node = IUP_GTK4_TREE_NODE(item);
  int id = iupgtk4TreeFindNodeId(ih, node);

  if (node->kind == ITREE_LEAF)
  {
    IFni cb = (IFni)IupGetCallback(ih, "EXECUTELEAF_CB");
    if (cb)
      cb(ih, id);
  }
  else
  {
    IFni cb = (IFni)IupGetCallback(ih, "EXECUTEBRANCH_CB");
    if (cb)
      cb(ih, id);

    gboolean expanded = gtk_tree_list_row_get_expanded(row);
    gtk_tree_list_row_set_expanded(row, !expanded);
  }

  g_object_unref(item);
  g_object_unref(row);
  (void)list_view;
}

/*****************************************************************************/
/* Event controllers                                                         */
/*****************************************************************************/

static void
iupgtk4TreeButtonPressed(GtkGestureClick* gesture, int n_press, double x, double y, Ihandle* ih)
{
  int button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));

  iupgtk4TreeTakeFocus(ih);
  iupgtk4TreeCancelRenameClick(ih);

  iupgtk4ButtonPressed(gesture, n_press, x, y, ih);

  if (n_press == 1 && button == 3)  /* right single click */
  {
    IFni cbRightClick = (IFni)IupGetCallback(ih, "RIGHTCLICK_CB");
    if (cbRightClick)
    {
      int id = IupGetInt(ih, "VALUE");
      if (id >= 0)
        cbRightClick(ih, id);
    }
  }
}

static gboolean
iupgtk4TreeKeyPressed(GtkEventControllerKey* controller, guint keyval, guint keycode, GdkModifierType state, Ihandle* ih)
{
  if (iupgtk4KeyPressEvent(controller, keyval, keycode, state, ih) == TRUE)
    return TRUE;

  if (keyval == GDK_KEY_F2 && ih->data->show_rename)
  {
    int id = IupGetInt(ih, "VALUE");
    if (id >= 0)
    {
      IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
      if (node)
        iupgtk4TreeStartRenameNode(ih, node);
    }
    return TRUE;
  }

  return FALSE;
}

static void
iupgtk4TreeSetupEventControllers(Ihandle* ih)
{
  GtkWidget* listview = ih->handle;

  GtkGesture* click_gesture = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click_gesture), 0);  /* all buttons */
  gtk_widget_add_controller(listview, GTK_EVENT_CONTROLLER(click_gesture));
  g_signal_connect(click_gesture, "pressed", G_CALLBACK(iupgtk4TreeButtonPressed), ih);
  g_signal_connect(click_gesture, "released", G_CALLBACK(iupgtk4ButtonReleased), ih);

  GtkEventController* key_controller = gtk_event_controller_key_new();
  gtk_widget_add_controller(listview, key_controller);
  g_signal_connect(key_controller, "key-pressed", G_CALLBACK(iupgtk4TreeKeyPressed), ih);

  GtkEventController* focus_controller = gtk_event_controller_focus_new();
  gtk_widget_add_controller(listview, focus_controller);
  g_signal_connect(focus_controller, "enter", G_CALLBACK(iupgtk4TreeFocusEnter), ih);
  g_signal_connect(focus_controller, "leave", G_CALLBACK(iupgtk4TreeFocusLeave), ih);
}

/*****************************************************************************/
/* Default images                                                            */
/*****************************************************************************/

static GdkTexture*
iupgtk4TreeGetThemeIcon(Ihandle* ih, const char* icon_name, int size)
{
  GdkTexture* texture = NULL;

  GtkIconTheme* icon_theme = gtk_icon_theme_get_for_display(gdk_display_get_default());
  GtkIconPaintable* icon_paintable = gtk_icon_theme_lookup_icon(icon_theme, icon_name, NULL, size, 1, GTK_TEXT_DIR_NONE, 0);
  if (icon_paintable)
  {
    GFile* file = gtk_icon_paintable_get_file(icon_paintable);
    if (file)
    {
      GError* error = NULL;
      texture = gdk_texture_new_from_file(file, &error);
      if (error)
      {
        g_error_free(error);
        texture = NULL;
      }
      g_object_unref(file);
    }
    g_object_unref(icon_paintable);
  }
  (void)ih;

  return texture;
}

static void
iupgtk4TreeInitDefaultImages(Ihandle* ih)
{
  char* img_name;

  img_name = iupAttribGetStr(ih, "IMAGELEAF");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGLEAF"))
    ih->data->def_image_leaf = iupImageGetImage(img_name, ih, 0, NULL);
  else
  {
    ih->data->def_image_leaf = iupgtk4TreeGetThemeIcon(ih, "text-x-generic", 16);
    if (ih->data->def_image_leaf)
      iupAttribSet(ih, "_IUPGTK4_THEMED_LEAF", (char*)ih->data->def_image_leaf);
  }

  img_name = iupAttribGetStr(ih, "IMAGEBRANCHCOLLAPSED");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGCOLLAPSED"))
    ih->data->def_image_collapsed = iupImageGetImage(img_name, ih, 0, NULL);
  else
  {
    ih->data->def_image_collapsed = iupgtk4TreeGetThemeIcon(ih, "folder", 16);
    if (ih->data->def_image_collapsed)
      iupAttribSet(ih, "_IUPGTK4_THEMED_COLLAPSED", (char*)ih->data->def_image_collapsed);
  }

  img_name = iupAttribGetStr(ih, "IMAGEBRANCHEXPANDED");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGEXPANDED"))
    ih->data->def_image_expanded = iupImageGetImage(img_name, ih, 0, NULL);
  else
  {
    ih->data->def_image_expanded = iupgtk4TreeGetThemeIcon(ih, "folder-open", 16);
    if (!ih->data->def_image_expanded)
      ih->data->def_image_expanded = iupgtk4TreeGetThemeIcon(ih, "folder", 16);
    if (ih->data->def_image_expanded)
      iupAttribSet(ih, "_IUPGTK4_THEMED_EXPANDED", (char*)ih->data->def_image_expanded);
  }
}

/*****************************************************************************/
/* Node cache management                                                     */
/*****************************************************************************/

static void
iupgtk4TreeRebuildCacheRec(Ihandle* ih, IupGtk4TreeNode* node, int* id)
{
  int i, n;

  if (!node->children)
    return;

  n = g_list_model_get_n_items(G_LIST_MODEL(node->children));
  for (i = 0; i < n; i++)
  {
    IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(node->children), i);
    (*id)++;
    ih->data->node_cache[*id].node_handle = (InodeHandle*)child;
    iupgtk4TreeRebuildCacheRec(ih, child, id);
    g_object_unref(child);
  }
}

static void
iupgtk4TreeRebuildNodeCache(Ihandle* ih, int start_id, IupGtk4TreeNode* start_node)
{
  int id = start_id;
  ih->data->node_cache[id].node_handle = (InodeHandle*)start_node;
  iupgtk4TreeRebuildCacheRec(ih, start_node, &id);
}

/*****************************************************************************/
/* ADDING ITEMS                                                              */
/*****************************************************************************/

IUP_SDK_API void iupdrvTreeAddNode(Ihandle* ih, int id, int kind, const char* title, int add)
{
  GListStore* root_store = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
  IupGtk4TreeNode* new_node, *ref_node = NULL;
  GListStore* target_store;
  int insert_pos = 0;
  int kindPrev = -1;

  if (!root_store)
    return;

  if (id == IUP_INVALID_ID && ih->data->node_count != 0)
    id = iupTreeFindNodeId(ih, iupdrvTreeGetFocusNode(ih));

  if (id >= 0)
  {
    ref_node = iupgtk4TreeGetNodeFromId(ih, id);
    if (!ref_node)
      return;
    kindPrev = ref_node->kind;
  }

  new_node = iup_gtk4_tree_node_new(ih, kind, title);

  if (kind == ITREE_LEAF)
  {
    if (ih->data->def_image_leaf)
    {
      new_node->image = g_object_ref(ih->data->def_image_leaf);
    }
  }
  else
  {
    if (ih->data->def_image_collapsed)
      new_node->image = g_object_ref(ih->data->def_image_collapsed);
    if (ih->data->def_image_expanded)
      new_node->image_expanded = g_object_ref(ih->data->def_image_expanded);
  }

  if (id == -1)
  {
    target_store = root_store;
    insert_pos = 0;
    new_node->parent = NULL;
  }
  else if (kindPrev == -1)
  {
    target_store = root_store;
    insert_pos = g_list_model_get_n_items(G_LIST_MODEL(root_store));
    new_node->parent = NULL;
  }
  else if (kindPrev == ITREE_BRANCH && add)
  {
    if (!ref_node->children)
      ref_node->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);
    target_store = ref_node->children;
    insert_pos = 0;
    new_node->parent = ref_node;
  }
  else
  {
    target_store = iupgtk4TreeGetParentStore(ih, ref_node);
    insert_pos = iupgtk4TreeFindPositionInParent(ref_node) + 1;
    new_node->parent = ref_node->parent;
  }

  g_list_store_insert(target_store, insert_pos, new_node);

  iupTreeAddToCache(ih, add, kindPrev, (InodeHandle*)ref_node, (InodeHandle*)new_node);

  if (ih->data->node_count == 1)
  {
    /* MarkStart node */
    iupAttribSet(ih, "_IUPTREE_MARKSTART_NODE", (char*)new_node);

    GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));
    if (selection)
    {
      iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
      if (ih->data->mark_mode == ITREE_MARK_SINGLE)
        gtk_selection_model_select_item(selection, 0, TRUE);
      iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
    }
  }

  if (ref_node && kindPrev == ITREE_BRANCH && add)
  {
    int child_count = g_list_model_get_n_items(G_LIST_MODEL(ref_node->children));
    if (child_count == 1)
    {
      int pos = iupgtk4TreeGetVisiblePosition(ih, ref_node);
      if (pos >= 0)
      {
        GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
        GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, pos);
        if (row)
        {
          iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", "1");
          gtk_tree_list_row_set_expanded(row, ih->data->add_expanded);
          iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", NULL);
          g_object_unref(row);
        }
      }
    }
  }

  g_object_unref(new_node);
}

IUP_SDK_API int iupdrvTreeTotalChildCount(Ihandle* ih, InodeHandle* node_handle)
{
  IupGtk4TreeNode* node = (IupGtk4TreeNode*)node_handle;
  return iupgtk4TreeTotalChildCountRec(node);
}

IUP_SDK_API InodeHandle* iupdrvTreeGetFocusNode(Ihandle* ih)
{
  int focus_id = iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID");
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, focus_id);

  if (node)
    return (InodeHandle*)node;
  if (ih->data->node_count > 0)
    return (InodeHandle*)iupgtk4TreeGetNodeFromId(ih, 0);
  return NULL;
}

IUP_SDK_API void iupdrvTreeUpdateMarkMode(Ihandle* ih)
{
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  GtkSelectionModel* new_selection;

  if (!tree_model)
    return;

  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    new_selection = GTK_SELECTION_MODEL(gtk_single_selection_new(G_LIST_MODEL(g_object_ref(tree_model))));
  else
    new_selection = GTK_SELECTION_MODEL(gtk_multi_selection_new(G_LIST_MODEL(g_object_ref(tree_model))));

  g_signal_connect(new_selection, "selection-changed", G_CALLBACK(iupgtk4TreeSelectionChanged), ih);

  gtk_list_view_set_model(GTK_LIST_VIEW(ih->handle), new_selection);

  iupAttribSet(ih, "_IUPGTK4_SELECTION", (char*)new_selection);
  g_object_unref(new_selection);

  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE && iupAttribGetBoolean(ih, "RUBBERBAND"))
    gtk_list_view_set_enable_rubberband(GTK_LIST_VIEW(ih->handle), TRUE);
  else
    gtk_list_view_set_enable_rubberband(GTK_LIST_VIEW(ih->handle), FALSE);
}

/*****************************************************************************/
/* XY to Position conversion for drag-drop                                   */
/*****************************************************************************/

static int gtkTreeConvertXYToPos(Ihandle* ih, int x, int y)
{
  GtkWidget* widget;
  GtkWidget* expander;
  gpointer item;
  IupGtk4TreeNode* node;
  int id;

  widget = gtk_widget_pick(ih->handle, (double)x, (double)y, GTK_PICK_DEFAULT);
  if (!widget)
    return -1;

  /* GtkListItem is not a widget in GTK4; the GtkTreeExpander knows its list row */
  expander = gtk_widget_get_ancestor(widget, GTK_TYPE_TREE_EXPANDER);
  if (!expander)
    return -1;

  item = gtk_tree_expander_get_item(GTK_TREE_EXPANDER(expander));
  if (!item)
    return -1;

  node = IUP_GTK4_TREE_NODE(item);
  id = iupTreeFindNodeId(ih, (InodeHandle*)node);

  g_object_unref(item);
  return id;
}

/*****************************************************************************/
/* Map/Unmap methods                                                         */
/*****************************************************************************/

static int gtkTreeMapMethod(Ihandle* ih)
{
  GtkWidget* listview;
  GtkWidget* scrolled_window;
  GListStore* root_store;
  GtkTreeListModel* tree_model;
  GtkSelectionModel* selection;
  GtkListItemFactory* factory;

  root_store = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);
  iupAttribSet(ih, "_IUPGTK4_ROOT_STORE", (char*)root_store);

  tree_model = gtk_tree_list_model_new(
    G_LIST_MODEL(root_store),
    FALSE,                              /* passthrough = FALSE (we need GtkTreeListRow) */
    ih->data->add_expanded,             /* autoexpand */
    iupgtk4TreeCreateChildModel,
    ih,
    NULL
  );
  iupAttribSet(ih, "_IUPGTK4_TREE_MODEL", (char*)tree_model);

  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    selection = GTK_SELECTION_MODEL(gtk_single_selection_new(G_LIST_MODEL(tree_model)));
  else
    selection = GTK_SELECTION_MODEL(gtk_multi_selection_new(G_LIST_MODEL(tree_model)));
  iupAttribSet(ih, "_IUPGTK4_SELECTION", (char*)selection);

  factory = gtk_signal_list_item_factory_new();
  g_signal_connect(factory, "setup", G_CALLBACK(iupgtk4TreeSetupCb), ih);
  g_signal_connect(factory, "bind", G_CALLBACK(iupgtk4TreeBindCb), ih);
  g_signal_connect(factory, "unbind", G_CALLBACK(iupgtk4TreeUnbindCb), ih);
  g_signal_connect(factory, "teardown", G_CALLBACK(iupgtk4TreeTeardownCb), ih);

  listview = gtk_list_view_new(selection, factory);
  ih->handle = listview;

  iupgtk4CssAddStaticRule(".iup-tree-focus", "outline: 2px solid alpha(currentColor, 0.6); outline-offset: -2px;");
  iupgtk4CssAddStaticRule("listview > row:focus:focus-visible, listview > row treeexpander:focus:focus-visible", "outline: none;");

  gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(listview), FALSE);
  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE && iupAttribGetBoolean(ih, "RUBBERBAND"))
    gtk_list_view_set_enable_rubberband(GTK_LIST_VIEW(listview), TRUE);

  scrolled_window = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_window), listview);
  gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scrolled_window), TRUE);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_window), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  iupAttribSet(ih, "_IUP_EXTRAPARENT", (char*)scrolled_window);

  g_signal_connect(listview, "activate", G_CALLBACK(iupgtk4TreeRowActivated), ih);
  g_signal_connect(selection, "selection-changed", G_CALLBACK(iupgtk4TreeSelectionChanged), ih);

  iupgtk4TreeSetupEventControllers(ih);

  iupgtk4SetupEnterLeaveEvents(scrolled_window, ih);
  iupgtk4SetupFocusEvents(scrolled_window, ih);
  iupgtk4SetupMotionEvents(scrolled_window, ih);

  iupgtk4AddToParent(ih);

  if (!iupAttribGetBoolean(ih, "CANFOCUS"))
    iupgtk4SetCanFocus(listview, 0);

  gtk_widget_realize(scrolled_window);
  gtk_widget_realize(listview);

  iupgtk4TreeInitDefaultImages(ih);

  if (iupAttribGetInt(ih, "ADDROOT"))
    iupdrvTreeAddNode(ih, -1, ITREE_BRANCH, "", 0);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  iupgtk4UpdateMnemonic(ih);

  IupSetCallback(ih, "_IUP_XY2POS_CB", (Icallback)gtkTreeConvertXYToPos);

  return IUP_NOERROR;
}

static void gtkTreeUnMapMethod(Ihandle* ih)
{
  GdkTexture* texture;
  GtkListView* list_view = GTK_LIST_VIEW(ih->handle);

  ih->data->node_count = 0;

  iupgtk4TreeCancelRenameClick(ih);

  /* Disconnect the model from the ListView BEFORE destroying anything */
  if (list_view)
    gtk_list_view_set_model(list_view, NULL);

  iupdrvBaseUnMapMethod(ih);

  /* Free themed icons if they were created, these we DO own */
  texture = (GdkTexture*)iupAttribGet(ih, "_IUPGTK4_THEMED_LEAF");
  if (texture)
    g_object_unref(texture);

  texture = (GdkTexture*)iupAttribGet(ih, "_IUPGTK4_THEMED_COLLAPSED");
  if (texture)
    g_object_unref(texture);

  texture = (GdkTexture*)iupAttribGet(ih, "_IUPGTK4_THEMED_EXPANDED");
  if (texture)
    g_object_unref(texture);
}

/*****************************************************************************/
/* GET AND SET ATTRIBUTES                                                    */
/*****************************************************************************/

static char* gtkTreeGetIndentationAttrib(Ihandle* ih)
{
  int indent;
  char* value = iupAttribGet(ih, "INDENTATION");
  if (value && iupStrToInt(value, &indent) && indent >= 0)
    return iupStrReturnInt(indent);
  return iupStrReturnInt(ITREE_INDENTATION_DEFAULT);
}

static int gtkTreeSetIndentationAttrib(Ihandle* ih, const char* value)
{
  char css_decl[64];
  int indent;

  if (!iupStrToInt(value, &indent) || indent < 0)
    return 1;
  if (!ih->handle)
    return 1;

  /* GtkTreeExpander prepends one "indent" node per depth level */
  g_snprintf(css_decl, sizeof(css_decl), "min-width: %dpx;", indent);
  iupgtk4CssSetWidgetSubRule(ih->handle, " row treeexpander indent", css_decl);
  return 1;
}

static int gtkTreeSetTopItemAttrib(Ihandle* ih, const char* value)
{
  IupGtk4TreeNode* node;
  int id;

  if (!iupStrToInt(value, &id))
    return 0;

  node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return 0;

  int pos = iupgtk4TreeGetVisiblePosition(ih, node);
  if (pos >= 0)
    gtk_list_view_scroll_to(GTK_LIST_VIEW(ih->handle), pos, GTK_LIST_SCROLL_FOCUS, NULL);

  return 0;
}

static int gtkTreeSetSpacingAttrib(Ihandle* ih, const char* value)
{
  char css_decl[64];

  iupStrToInt(value, &ih->data->spacing);
  if (ih->data->spacing < 0)
    ih->data->spacing = 0;

  if (!ih->handle)
    return 1;

  g_snprintf(css_decl, sizeof(css_decl), "padding-top: %dpx; padding-bottom: %dpx;",
             ih->data->spacing, ih->data->spacing);
  iupgtk4CssSetWidgetSubRule(ih->handle, " > row", css_decl);
  return 0;
}

static int gtkTreeSetExpandAllAttrib(Ihandle* ih, const char* value)
{
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  gboolean expand = iupStrBoolean(value);
  guint n_items, i;

  if (!tree_model)
    return 0;

  iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", "1");

  n_items = g_list_model_get_n_items(G_LIST_MODEL(tree_model));
  for (i = 0; i < n_items; i++)
  {
    GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, i);
    if (row)
    {
      if (gtk_tree_list_row_is_expandable(row))
        gtk_tree_list_row_set_expanded(row, expand);
      g_object_unref(row);
    }

    /* Re-get n_items as expanding may have changed it */
    if (expand)
      n_items = g_list_model_get_n_items(G_LIST_MODEL(tree_model));
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", NULL);

  return 0;
}

static char* gtkTreeGetDepthAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  int depth = 0;

  if (!node)
    return NULL;

  IupGtk4TreeNode* p = node->parent;
  while (p)
  {
    depth++;
    p = p->parent;
  }

  return iupStrReturnInt(depth);
}

static char* gtkTreeGetKindAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  return (node->kind == ITREE_BRANCH) ? "BRANCH" : "LEAF";
}

static char* gtkTreeGetParentAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !node->parent)
    return NULL;

  return iupStrReturnInt(iupgtk4TreeFindNodeId(ih, node->parent));
}

static char* gtkTreeGetStateAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || node->kind != ITREE_BRANCH)
    return NULL;

  int pos = iupgtk4TreeGetVisiblePosition(ih, node);
  if (pos < 0)
    return "COLLAPSED";

  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, pos);
  if (!row)
    return "COLLAPSED";

  gboolean expanded = gtk_tree_list_row_get_expanded(row);
  g_object_unref(row);

  return expanded ? "EXPANDED" : "COLLAPSED";
}

static int gtkTreeSetStateAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || node->kind != ITREE_BRANCH)
    return 0;

  int pos = iupgtk4TreeGetVisiblePosition(ih, node);
  if (pos < 0)
    return 0;

  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, pos);
  if (!row)
    return 0;

  iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", "1");
  gtk_tree_list_row_set_expanded(row, iupStrEqualNoCase(value, "EXPANDED"));
  iupAttribSet(ih, "_IUPTREE_IGNORE_BRANCH_CB", NULL);

  g_object_unref(row);

  return 0;
}

static char* gtkTreeGetTitleAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  return iupStrReturnStr(node->title);
}

static int gtkTreeSetTitleAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return 0;

  g_free(node->title);
  node->title = g_strdup(value ? value : "");

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static char* gtkTreeGetValueAttrib(Ihandle* ih)
{
  int focus_id = iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID");

  if (focus_id >= 0 && focus_id < ih->data->node_count)
    return iupStrReturnInt(focus_id);
  if (ih->data->node_count)
    return "0";
  return "-1";
}

static int gtkTreeSetValueAttrib(Ihandle* ih, const char* value)
{
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));
  GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(ih, "_IUPGTK4_TREE_MODEL"));
  IupGtk4TreeNode* node;
  int id, cur_id, cur_pos, vis_count, pos;

  if (!selection || !tree_model)
    return 0;

  if (iupStrEqualNoCase(value, "CLEAR"))
  {
    iupgtk4TreeSetFocusId(ih, -1);
    return 0;
  }

  vis_count = (int)g_list_model_get_n_items(G_LIST_MODEL(tree_model));
  cur_id = iupAttribGetInt(ih, "_IUPGTK4_FOCUS_ID");
  node = iupgtk4TreeGetNodeFromId(ih, cur_id);
  cur_pos = node ? iupgtk4TreeGetVisiblePosition(ih, node) : -1;
  if (cur_pos < 0)
    cur_pos = 0;

  if (iupStrEqualNoCase(value, "ROOT") || iupStrEqualNoCase(value, "FIRST"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, 0);
  else if (iupStrEqualNoCase(value, "LAST"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, vis_count - 1);
  else if (iupStrEqualNoCase(value, "NEXT"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, cur_pos + 1 < vis_count ? cur_pos + 1 : vis_count - 1);
  else if (iupStrEqualNoCase(value, "PREVIOUS"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, cur_pos > 0 ? cur_pos - 1 : 0);
  else if (iupStrEqualNoCase(value, "PGDN"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, cur_pos + 10 < vis_count ? cur_pos + 10 : vis_count - 1);
  else if (iupStrEqualNoCase(value, "PGUP"))
    node = iupgtk4TreeGetNodeFromVisiblePosition(ih, cur_pos > 10 ? cur_pos - 10 : 0);
  else if (iupStrToInt(value, &id))
    node = iupgtk4TreeGetNodeFromId(ih, id);
  else
    return 0;

  if (!node)
    return 0;

  id = iupgtk4TreeFindNodeId(ih, node);

  pos = iupgtk4TreeGetVisiblePosition(ih, node);
  if (pos < 0)
  {
    IupGtk4TreeNode* p = node->parent;
    while (p)
    {
      int ppos = iupgtk4TreeGetVisiblePosition(ih, p);
      if (ppos >= 0)
      {
        GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, ppos);
        if (row)
        {
          gtk_tree_list_row_set_expanded(row, TRUE);
          g_object_unref(row);
        }
      }
      p = p->parent;
    }
    pos = iupgtk4TreeGetVisiblePosition(ih, node);
  }

  if (ih->data->mark_mode == ITREE_MARK_SINGLE && pos >= 0)
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    gtk_selection_model_select_item(selection, pos, TRUE);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
  }

  iupgtk4TreeSetFocusId(ih, id);

  if (pos >= 0)
    gtk_list_view_scroll_to(GTK_LIST_VIEW(ih->handle), pos, GTK_LIST_SCROLL_FOCUS, NULL);

  return 0;
}

static char* gtkTreeGetMarkedAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  return iupStrReturnBoolean(node->selected);
}

static int gtkTreeSetMarkedAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));

  if (!node || !selection)
    return 0;

  int pos = iupgtk4TreeGetVisiblePosition(ih, node);
  gboolean select = iupStrBoolean(value);

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

  node->selected = select;
  if (pos >= 0)
  {
    if (select)
      gtk_selection_model_select_item(selection, pos, FALSE);
    else
      gtk_selection_model_unselect_item(selection, pos);
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);

  return 0;
}

static char* gtkTreeGetColorAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;
  if (!node->color)
    return iupAttribGetStr(ih, "FGCOLOR");

  return iupStrReturnStrf("%d %d %d",
                          (int)(node->color->red * 255),
                          (int)(node->color->green * 255),
                          (int)(node->color->blue * 255));
}

static int gtkTreeSetColorAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  GdkRGBA color;
  unsigned char r, g, b;

  if (!node)
    return 0;

  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4ColorSetRGB(&color, r, g, b);

  if (node->color)
    gdk_rgba_free(node->color);
  node->color = gdk_rgba_copy(&color);

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static char* gtkTreeGetTitleFontAttrib(Ihandle* ih, int id)
{
  char* fontname;
  char* value;
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !node->font)
    return NULL;

  fontname = pango_font_description_to_string(node->font);
  value = iupStrReturnStr(fontname);
  g_free(fontname);
  return value;
}

static int gtkTreeSetTitleFontAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return 0;

  if (node->font)
  {
    pango_font_description_free(node->font);
    node->font = NULL;
  }

  if (value)
  {
    PangoFontDescription* fontdesc = iupgtk4GetPangoFontDesc(value);
    if (fontdesc)
      node->font = pango_font_description_copy(fontdesc);
  }

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static char* gtkTreeGetToggleValueAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !ih->data->show_toggle)
    return NULL;

  return iupStrReturnChecked(iupgtk4TreeToggleGetCheck(node, ih->data->show_toggle));
}

static int gtkTreeSetToggleValueAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !ih->data->show_toggle)
    return 0;

  if (ih->data->show_toggle == 2 && iupStrEqualNoCase(value, "NOTDEF"))
  {
    node->three_state = TRUE;
    node->check = FALSE;
  }
  else
  {
    node->three_state = FALSE;
    node->check = iupStrEqualNoCase(value, "ON");
  }

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static char* gtkTreeGetToggleVisibleAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !ih->data->show_toggle)
    return NULL;

  return iupStrReturnBoolean(node->toggle_visible);
}

static int gtkTreeSetToggleVisibleAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || !ih->data->show_toggle)
    return 0;

  node->toggle_visible = iupStrBoolean(value);
  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static int gtkTreeSetImageAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return 0;

  GdkTexture* texture = iupImageGetImage(value, ih, 0, NULL);

  if (texture)
  {
    g_set_object(&node->image, texture);
    node->has_image = TRUE;
  }
  else
  {
    if (node->kind == ITREE_BRANCH && ih->data->def_image_collapsed)
      g_set_object(&node->image, ih->data->def_image_collapsed);
    else if (ih->data->def_image_leaf)
      g_set_object(&node->image, ih->data->def_image_leaf);
    node->has_image = FALSE;
  }

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static int gtkTreeSetImageExpandedAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node || node->kind != ITREE_BRANCH)
    return 0;

  GdkTexture* texture = iupImageGetImage(value, ih, 0, NULL);

  if (texture)
  {
    g_set_object(&node->image_expanded, texture);
    node->has_image_expanded = TRUE;
  }
  else
  {
    if (ih->data->def_image_expanded)
      g_set_object(&node->image_expanded, ih->data->def_image_expanded);
    node->has_image_expanded = FALSE;
  }

  iupgtk4TreeNotifyNodeChanged(ih, node);

  return 0;
}

static int gtkTreeSetImageLeafAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_leaf = iupImageGetImage(value, ih, 0, NULL);

  GListStore* root_store = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
  if (root_store)
  {
  }

  return 1;
}

static int gtkTreeSetImageBranchCollapsedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_collapsed = iupImageGetImage(value, ih, 0, NULL);
  return 1;
}

static int gtkTreeSetImageBranchExpandedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_expanded = iupImageGetImage(value, ih, 0, NULL);
  return 1;
}

static int gtkTreeSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;

  GtkScrolledWindow* scrolled_window = (GtkScrolledWindow*)iupAttribGet(ih, "_IUP_EXTRAPARENT");
  if (scrolled_window && iupStrBoolean(IupGetGlobal("SB_BGCOLOR")))
  {
    char* parent_value = iupBaseNativeParentGetBgColor(ih);

    if (iupStrToRGB(parent_value, &r, &g, &b))
    {
      GtkWidget* sb;

      iupgtk4SetBgColor((GtkWidget*)scrolled_window, r, g, b);

      sb = gtk_scrolled_window_get_hscrollbar(scrolled_window);
      if (sb) iupgtk4SetBgColor(sb, r, g, b);

      sb = gtk_scrolled_window_get_vscrollbar(scrolled_window);
      if (sb) iupgtk4SetBgColor(sb, r, g, b);
    }
  }

  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupdrvBaseSetBgColorAttrib(ih, value);

  return 1;
}

static int gtkTreeSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupgtk4SetFgColor(ih->handle, r, g, b);

  return 1;
}

static int gtkTreeSetShowRenameAttrib(Ihandle* ih, const char* value)
{
  ih->data->show_rename = iupTreeShowRenameValue(value);
  return 0;
}

static char* gtkTreeGetChildCountAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  return iupStrReturnInt(iup_gtk4_tree_node_get_child_count(node));
}

static char* gtkTreeGetRootCountAttrib(Ihandle* ih)
{
  GListStore* root_store = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
  if (!root_store)
    return "0";

  return iupStrReturnInt(g_list_model_get_n_items(G_LIST_MODEL(root_store)));
}

static char* gtkTreeGetNextAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
  if (!parent_store)
    return NULL;

  int pos = iupgtk4TreeFindPositionInParent(node);
  if (pos < 0 || pos >= (int)g_list_model_get_n_items(G_LIST_MODEL(parent_store)) - 1)
    return NULL;

  IupGtk4TreeNode* next = g_list_model_get_item(G_LIST_MODEL(parent_store), pos + 1);
  if (!next)
    return NULL;

  int next_id = iupgtk4TreeFindNodeId(ih, next);
  g_object_unref(next);

  return iupStrReturnInt(next_id);
}

static char* gtkTreeGetPreviousAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
  if (!parent_store)
    return NULL;

  int pos = iupgtk4TreeFindPositionInParent(node);
  if (pos <= 0)
    return NULL;

  IupGtk4TreeNode* prev = g_list_model_get_item(G_LIST_MODEL(parent_store), pos - 1);
  if (!prev)
    return NULL;

  int prev_id = iupgtk4TreeFindNodeId(ih, prev);
  g_object_unref(prev);

  return iupStrReturnInt(prev_id);
}

/*****************************************************************************/
/* MARK OPERATIONS                                                           */
/*****************************************************************************/

static char* gtkTreeGetFirstAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
  if (!parent_store || g_list_model_get_n_items(G_LIST_MODEL(parent_store)) == 0)
    return "0";

  IupGtk4TreeNode* first = g_list_model_get_item(G_LIST_MODEL(parent_store), 0);
  if (!first)
    return NULL;

  int first_id = iupgtk4TreeFindNodeId(ih, first);
  g_object_unref(first);

  return iupStrReturnInt(first_id);
}

static char* gtkTreeGetLastAttrib(Ihandle* ih, int id)
{
  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return NULL;

  GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
  if (!parent_store)
    return NULL;

  guint n = g_list_model_get_n_items(G_LIST_MODEL(parent_store));
  if (n == 0)
    return NULL;

  IupGtk4TreeNode* last = g_list_model_get_item(G_LIST_MODEL(parent_store), n - 1);
  if (!last)
    return NULL;

  int last_id = iupgtk4TreeFindNodeId(ih, last);
  g_object_unref(last);

  return iupStrReturnInt(last_id);
}

static int gtkTreeSetMarkStartAttrib(Ihandle* ih, const char* value)
{
  int id;
  if (!iupStrToInt(value, &id))
    return 0;

  IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!node)
    return 0;

  iupAttribSet(ih, "_IUPTREE_MARKSTART_NODE", (char*)node);
  return 1;
}

static void iupgtk4TreeSelectAll(Ihandle* ih, gboolean select)
{
  int i;
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));

  if (!selection)
    return;

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

  for (i = 0; i < ih->data->node_count; i++)
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
    if (node)
      node->selected = select;
  }

  if (select)
    gtk_selection_model_select_all(selection);
  else
    gtk_selection_model_unselect_all(selection);

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
}

static void iupgtk4TreeSelectRange(Ihandle* ih, int id1, int id2)
{
  int i;
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));

  if (!selection)
    return;

  if (id1 > id2)
  {
    int tmp = id1;
    id1 = id2;
    id2 = tmp;
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

  for (i = id1; i <= id2; i++)
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
    if (node)
    {
      node->selected = TRUE;
      int pos = iupgtk4TreeGetVisiblePosition(ih, node);
      if (pos >= 0)
        gtk_selection_model_select_item(selection, pos, FALSE);
    }
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
}

static int gtkTreeSetMarkAttrib(Ihandle* ih, const char* value)
{
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));

  if (ih->data->mark_mode == ITREE_MARK_SINGLE || !selection)
    return 0;

  if (iupStrEqualNoCase(value, "BLOCK"))
  {
    IupGtk4TreeNode* mark_start = (IupGtk4TreeNode*)iupAttribGet(ih, "_IUPTREE_MARKSTART_NODE");
    int focus_id = IupGetInt(ih, "VALUE");

    if (mark_start && focus_id >= 0)
    {
      int start_id = iupgtk4TreeFindNodeId(ih, mark_start);
      iupgtk4TreeSelectRange(ih, start_id, focus_id);
    }
  }
  else if (iupStrEqualNoCase(value, "CLEARALL"))
    iupgtk4TreeSelectAll(ih, FALSE);
  else if (iupStrEqualNoCase(value, "MARKALL"))
    iupgtk4TreeSelectAll(ih, TRUE);
  else if (iupStrEqualNoCase(value, "INVERTALL"))
  {
    int i;
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    for (i = 0; i < ih->data->node_count; i++)
    {
      IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
      if (node)
      {
        node->selected = !node->selected;
        int pos = iupgtk4TreeGetVisiblePosition(ih, node);
        if (pos >= 0)
        {
          if (node->selected)
            gtk_selection_model_select_item(selection, pos, FALSE);
          else
            gtk_selection_model_unselect_item(selection, pos);
        }
      }
    }

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
  }
  else if (iupStrEqualPartial(value, "INVERT"))
  {
    int id;
    if (iupStrToInt(&value[strlen("INVERT")], &id))
    {
      IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
      if (node)
      {
        iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
        node->selected = !node->selected;
        int pos = iupgtk4TreeGetVisiblePosition(ih, node);
        if (pos >= 0)
        {
          if (node->selected)
            gtk_selection_model_select_item(selection, pos, FALSE);
          else
            gtk_selection_model_unselect_item(selection, pos);
        }
        iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
      }
    }
  }
  else
  {
    char str1[50], str2[50];
    if (iupStrToStrStr(value, str1, sizeof(str1), str2, sizeof(str2), '-') == 2)
    {
      int id1, id2;
      if (iupStrToInt(str1, &id1) && iupStrToInt(str2, &id2))
        iupgtk4TreeSelectRange(ih, id1, id2);
    }
  }

  return 1;
}

static char* gtkTreeGetMarkedNodesAttrib(Ihandle* ih)
{
  char* str = iupStrGetMemory(ih->data->node_count + 1);
  int i;

  for (i = 0; i < ih->data->node_count; i++)
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
    str[i] = (node && node->selected) ? '+' : '-';
  }

  str[ih->data->node_count] = 0;
  return str;
}

static int gtkTreeSetMarkedNodesAttrib(Ihandle* ih, const char* value)
{
  int count, i;
  GtkSelectionModel* selection = GTK_SELECTION_MODEL(iupAttribGet(ih, "_IUPGTK4_SELECTION"));

  if (ih->data->mark_mode == ITREE_MARK_SINGLE || !value || !selection)
    return 0;

  count = (int)strlen(value);
  if (count > ih->data->node_count)
    count = ih->data->node_count;

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

  for (i = 0; i < count; i++)
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
    if (node)
    {
      gboolean select = (value[i] == '+');
      node->selected = select;
      int pos = iupgtk4TreeGetVisiblePosition(ih, node);
      if (pos >= 0)
      {
        if (select)
          gtk_selection_model_select_item(selection, pos, FALSE);
        else
          gtk_selection_model_unselect_item(selection, pos);
      }
    }
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);

  return 0;
}

static int gtkTreeSetRenameAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->show_rename)
  {
    int id = IupGetInt(ih, "VALUE");
    if (id >= 0)
    {
      IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
      if (node)
        iupgtk4TreeStartRenameNode(ih, node);
    }
  }
  (void)value;
  return 0;
}

/*****************************************************************************/
/* DELETE NODES                                                              */
/*****************************************************************************/

static void iupgtk4TreeCallNodeRemovedRec(Ihandle* ih, IupGtk4TreeNode* node, IFns cb, int* id)
{
  int i, n;
  int node_id = *id;

  if (node->children)
  {
    n = g_list_model_get_n_items(G_LIST_MODEL(node->children));
    for (i = 0; i < n; i++)
    {
      IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(node->children), i);
      (*id)++;
      iupgtk4TreeCallNodeRemovedRec(ih, child, cb, id);
      g_object_unref(child);
    }
  }

  cb(ih, (char*)ih->data->node_cache[node_id].userdata);

  ih->data->node_count--;
}

static void iupgtk4TreeCallNodeRemoved(Ihandle* ih, IupGtk4TreeNode* node)
{
  int old_count = ih->data->node_count;
  int id = iupgtk4TreeFindNodeId(ih, node);
  int start_id = id;

  IFns cb = (IFns)IupGetCallback(ih, "NODEREMOVED_CB");
  if (cb)
    iupgtk4TreeCallNodeRemovedRec(ih, node, cb, &id);
  else
  {
    int removed_count = iupgtk4TreeTotalChildCountRec(node) + 1;
    ih->data->node_count -= removed_count;
  }

  iupTreeDelFromCache(ih, start_id, old_count - ih->data->node_count);
}

static int gtkTreeSetDelNodeAttrib(Ihandle* ih, int id, const char* value)
{
  GListStore* root_store = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");

  if (!ih->handle || !root_store)
    return 0;

  if (iupStrEqualNoCase(value, "ALL"))
  {
    IFns cb = (IFns)IupGetCallback(ih, "NODEREMOVED_CB");
    if (cb)
    {
      int i;
      for (i = 0; i < ih->data->node_count; i++)
        cb(ih, (char*)ih->data->node_cache[i].userdata);
    }

    int old_count = ih->data->node_count;
    ih->data->node_count = 0;
    iupTreeDelFromCache(ih, 0, old_count);

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    g_list_store_remove_all(root_store);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);

    return 0;
  }

  if (iupStrEqualNoCase(value, "SELECTED"))
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
    if (!node)
      return 0;

    GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
    int pos = iupgtk4TreeFindPositionInParent(node);

    if (parent_store && pos >= 0)
    {
      iupgtk4TreeCallNodeRemoved(ih, node);

      iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
      g_list_store_remove(parent_store, pos);
      iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);
    }

    return 0;
  }

  if (iupStrEqualNoCase(value, "CHILDREN"))
  {
    IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, id);
    if (!node || !node->children)
      return 0;

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    int n = g_list_model_get_n_items(G_LIST_MODEL(node->children));
    while (n > 0)
    {
      IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(node->children), n - 1);
      iupgtk4TreeCallNodeRemoved(ih, child);
      g_object_unref(child);
      g_list_store_remove(node->children, n - 1);
      n--;
    }

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);

    return 0;
  }

  if (iupStrEqualNoCase(value, "MARKED"))
  {
    int i;
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    for (i = ih->data->node_count - 1; i >= 0; i--)
    {
      IupGtk4TreeNode* node = iupgtk4TreeGetNodeFromId(ih, i);
      if (node && node->selected)
      {
        GListStore* parent_store = iupgtk4TreeGetParentStore(ih, node);
        int pos = iupgtk4TreeFindPositionInParent(node);

        if (parent_store && pos >= 0)
        {
          iupgtk4TreeCallNodeRemoved(ih, node);
          g_list_store_remove(parent_store, pos);
        }
      }
    }

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", NULL);

    return 0;
  }

  return 0;
}

/*****************************************************************************/
/* COPY/MOVE NODES                                                           */
/*****************************************************************************/

static void iupgtk4TreeCopyNodeRec(Ihandle* ih, IupGtk4TreeNode* src, IupGtk4TreeNode* dst_parent, int position)
{
  IupGtk4TreeNode* new_node = iup_gtk4_tree_node_new(ih, src->kind, src->title);

  if (src->image)
    new_node->image = g_object_ref(src->image);
  if (src->image_expanded)
    new_node->image_expanded = g_object_ref(src->image_expanded);
  new_node->has_image = src->has_image;
  new_node->has_image_expanded = src->has_image_expanded;
  if (src->color)
    new_node->color = gdk_rgba_copy(src->color);
  if (src->font)
    new_node->font = pango_font_description_copy(src->font);
  new_node->toggle_visible = src->toggle_visible;

  new_node->parent = dst_parent;
  if (dst_parent)
  {
    if (!dst_parent->children)
      dst_parent->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);
    g_list_store_insert(dst_parent->children, position, new_node);
  }
  else
  {
    GListStore* root_store = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
    g_list_store_insert(root_store, position, new_node);
  }

  ih->data->node_count++;

  if (src->children)
  {
    int i, n = g_list_model_get_n_items(G_LIST_MODEL(src->children));
    for (i = 0; i < n; i++)
    {
      IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(src->children), i);
      iupgtk4TreeCopyNodeRec(ih, child, new_node, i);
      g_object_unref(child);
    }
  }

  g_object_unref(new_node);
}

static int gtkTreeSetMoveNodeAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* src_node, *dst_node;
  int dst_id;

  if (!ih->handle)
    return 0;

  src_node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!src_node)
    return 0;

  if (!iupStrToInt(value, &dst_id))
    return 0;

  dst_node = iupgtk4TreeGetNodeFromId(ih, dst_id);
  if (!dst_node)
    return 0;

  IupGtk4TreeNode* p = dst_node->parent;
  while (p)
  {
    if (p == src_node)
      return 0;  /* Can't move to descendant */
    p = p->parent;
  }

  GListStore* src_store = iupgtk4TreeGetParentStore(ih, src_node);
  int src_pos = iupgtk4TreeFindPositionInParent(src_node);

  GListStore* dst_store;
  int dst_pos;

  if (dst_node->kind == ITREE_BRANCH)
  {
    if (!dst_node->children)
      dst_node->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);
    dst_store = dst_node->children;
    dst_pos = 0;
    src_node->parent = dst_node;
  }
  else
  {
    dst_store = iupgtk4TreeGetParentStore(ih, dst_node);
    dst_pos = iupgtk4TreeFindPositionInParent(dst_node) + 1;
    src_node->parent = dst_node->parent;
  }

  g_object_ref(src_node);
  g_list_store_remove(src_store, src_pos);

  /* Adjust destination position if same parent and source was before destination */
  if (src_store == dst_store && src_pos < dst_pos)
    dst_pos--;

  g_list_store_insert(dst_store, dst_pos, src_node);
  g_object_unref(src_node);

  {
    GListStore* root_store_tmp = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
    if (root_store_tmp)
    {
      guint n_roots = g_list_model_get_n_items(G_LIST_MODEL(root_store_tmp));
      guint ri;
      int cache_id = -1;
      for (ri = 0; ri < n_roots; ri++)
      {
        IupGtk4TreeNode* rn = g_list_model_get_item(G_LIST_MODEL(root_store_tmp), ri);
        if (rn)
        {
          cache_id++;
          ih->data->node_cache[cache_id].node_handle = (InodeHandle*)rn;
          iupgtk4TreeRebuildCacheRec(ih, rn, &cache_id);
          g_object_unref(rn);
        }
      }
    }
  }

  return 0;
}

static int gtkTreeSetCopyNodeAttrib(Ihandle* ih, int id, const char* value)
{
  IupGtk4TreeNode* src_node, *dst_node;
  int dst_id;

  if (!ih->handle)
    return 0;

  src_node = iupgtk4TreeGetNodeFromId(ih, id);
  if (!src_node)
    return 0;

  if (!iupStrToInt(value, &dst_id))
    return 0;

  dst_node = iupgtk4TreeGetNodeFromId(ih, dst_id);
  if (!dst_node)
    return 0;

  IupGtk4TreeNode* p = dst_node->parent;
  while (p)
  {
    if (p == src_node)
      return 0;
    p = p->parent;
  }

  int dst_pos;
  IupGtk4TreeNode* dst_parent;

  if (dst_node->kind == ITREE_BRANCH)
  {
    dst_parent = dst_node;
    dst_pos = 0;
  }
  else
  {
    dst_parent = dst_node->parent;
    dst_pos = iupgtk4TreeFindPositionInParent(dst_node) + 1;
  }

  iupgtk4TreeCopyNodeRec(ih, src_node, dst_parent, dst_pos);

  iupTreeIncCacheMem(ih);

  {
    GListStore* root_store_tmp = (GListStore*)iupAttribGet(ih, "_IUPGTK4_ROOT_STORE");
    if (root_store_tmp)
    {
      guint n_roots = g_list_model_get_n_items(G_LIST_MODEL(root_store_tmp));
      guint ri;
      int cache_id = -1;
      for (ri = 0; ri < n_roots; ri++)
      {
        IupGtk4TreeNode* rn = g_list_model_get_item(G_LIST_MODEL(root_store_tmp), ri);
        if (rn)
        {
          cache_id++;
          ih->data->node_cache[cache_id].node_handle = (InodeHandle*)rn;
          iupgtk4TreeRebuildCacheRec(ih, rn, &cache_id);
          g_object_unref(rn);
        }
      }
    }
  }

  return 0;
}

static void iupgtk4TreeCrossTreeCopyNodeRec(Ihandle* dst, IupGtk4TreeNode* src_node, IupGtk4TreeNode* dst_parent, int position)
{
  IupGtk4TreeNode* new_node = iup_gtk4_tree_node_new(dst, src_node->kind, src_node->title);

  if (src_node->image)
    new_node->image = g_object_ref(src_node->image);
  if (src_node->image_expanded)
    new_node->image_expanded = g_object_ref(src_node->image_expanded);
  new_node->has_image = src_node->has_image;
  new_node->has_image_expanded = src_node->has_image_expanded;
  if (src_node->color)
    new_node->color = gdk_rgba_copy(src_node->color);
  if (src_node->font)
    new_node->font = pango_font_description_copy(src_node->font);
  new_node->toggle_visible = src_node->toggle_visible;

  new_node->parent = dst_parent;
  if (dst_parent)
  {
    if (!dst_parent->children)
      dst_parent->children = g_list_store_new(IUP_GTK4_TYPE_TREE_NODE);
    g_list_store_insert(dst_parent->children, position, new_node);
  }
  else
  {
    GListStore* root_store = (GListStore*)iupAttribGet(dst, "_IUPGTK4_ROOT_STORE");
    g_list_store_insert(root_store, position, new_node);
  }

  dst->data->node_count++;

  if (src_node->children)
  {
    int i, n = g_list_model_get_n_items(G_LIST_MODEL(src_node->children));
    for (i = 0; i < n; i++)
    {
      IupGtk4TreeNode* child = g_list_model_get_item(G_LIST_MODEL(src_node->children), i);
      iupgtk4TreeCrossTreeCopyNodeRec(dst, child, new_node, i);
      g_object_unref(child);
    }
  }

  g_object_unref(new_node);
}

IUP_SDK_API void iupdrvTreeDragDropCopyNode(Ihandle* src, Ihandle* dst, InodeHandle* itemSrc, InodeHandle* itemDst)
{
  IupGtk4TreeNode* src_node = (IupGtk4TreeNode*)itemSrc;
  IupGtk4TreeNode* dst_node = (IupGtk4TreeNode*)itemDst;
  int position = 0;
  IupGtk4TreeNode* dst_parent;
  int old_count = dst->data->node_count;
  int id_dst, id_new, count;

  id_dst = iupgtk4TreeFindNodeId(dst, dst_node);
  id_new = id_dst + 1;

  if (dst_node->kind == ITREE_BRANCH)
  {
    int pos = iupgtk4TreeGetVisiblePosition(dst, dst_node);
    if (pos >= 0)
    {
      GtkTreeListModel* tree_model = GTK_TREE_LIST_MODEL(iupAttribGet(dst, "_IUPGTK4_TREE_MODEL"));
      GtkTreeListRow* row = gtk_tree_list_model_get_row(tree_model, pos);
      if (row)
      {
        gboolean expanded = gtk_tree_list_row_get_expanded(row);
        g_object_unref(row);
        if (expanded)
        {
          dst_parent = dst_node;
          position = 0;
        }
        else
        {
          int child_count = iupgtk4TreeTotalChildCountRec(dst_node);
          id_new += child_count;
          dst_parent = dst_node->parent;
          position = iupgtk4TreeFindPositionInParent(dst_node) + 1;
        }
      }
      else
      {
        dst_parent = dst_node->parent;
        position = iupgtk4TreeFindPositionInParent(dst_node) + 1;
      }
    }
    else
    {
      dst_parent = dst_node->parent;
      position = iupgtk4TreeFindPositionInParent(dst_node) + 1;
    }
  }
  else
  {
    dst_parent = dst_node->parent;
    position = iupgtk4TreeFindPositionInParent(dst_node) + 1;
  }

  iupgtk4TreeCrossTreeCopyNodeRec(dst, src_node, dst_parent, position);

  count = dst->data->node_count - old_count;
  iupTreeCopyMoveCache(dst, id_dst, id_new, count, 1);

  {
    GListStore* store;
    IupGtk4TreeNode* new_node;

    if (dst_parent)
      store = dst_parent->children;
    else
      store = (GListStore*)iupAttribGet(dst, "_IUPGTK4_ROOT_STORE");

    new_node = g_list_model_get_item(G_LIST_MODEL(store), position);
    iupgtk4TreeRebuildNodeCache(dst, id_new, new_node);
    g_object_unref(new_node);
  }
}

/*****************************************************************************/
/* Class initialization                                                      */
/*****************************************************************************/

IUP_SDK_API void iupdrvTreeAddBorders(Ihandle* ih, int* w, int* h)
{
  int border = 2 * 2;
  int sb = iupdrvGetScrollbarSize();
  int indent_icon = 16 + 18;  /* expander column + 1 indent step */
  (void)ih;
  *w += border + sb + indent_icon;
  *h += border;
}

IUP_SDK_API void iupdrvTreeInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = gtkTreeMapMethod;
  ic->UnMap = gtkTreeUnMapMethod;

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", NULL, gtkTreeSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", NULL, gtkTreeSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);

  /* IupTree Attributes - GENERAL */
  iupClassRegisterAttribute(ic, "EXPANDALL", NULL, gtkTreeSetExpandAllAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INDENTATION", gtkTreeGetIndentationAttrib, gtkTreeSetIndentationAttrib, NULL, NULL, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "SPACING", iupTreeGetSpacingAttrib, gtkTreeSetSpacingAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "TOPITEM", NULL, gtkTreeSetTopItemAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  /* IupTree Attributes - IMAGES */
  iupClassRegisterAttributeId(ic, "IMAGE", NULL, gtkTreeSetImageAttrib, IUPAF_IHANDLENAME | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGEEXPANDED", NULL, gtkTreeSetImageExpandedAttrib, IUPAF_IHANDLENAME | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "IMAGELEAF", NULL, gtkTreeSetImageLeafAttrib, IUPAF_SAMEASSYSTEM, "IMGLEAF", IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHCOLLAPSED", NULL, gtkTreeSetImageBranchCollapsedAttrib, IUPAF_SAMEASSYSTEM, "IMGCOLLAPSED", IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHEXPANDED", NULL, gtkTreeSetImageBranchExpandedAttrib, IUPAF_SAMEASSYSTEM, "IMGEXPANDED", IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);

  /* IupTree Attributes - NODES */
  iupClassRegisterAttributeId(ic, "STATE", gtkTreeGetStateAttrib, gtkTreeSetStateAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "DEPTH", gtkTreeGetDepthAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "KIND", gtkTreeGetKindAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PARENT", gtkTreeGetParentAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "NEXT", gtkTreeGetNextAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PREVIOUS", gtkTreeGetPreviousAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "COLOR", gtkTreeGetColorAttrib, gtkTreeSetColorAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TITLE", gtkTreeGetTitleAttrib, gtkTreeSetTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TOGGLEVALUE", gtkTreeGetToggleValueAttrib, gtkTreeSetToggleValueAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TOGGLEVISIBLE", gtkTreeGetToggleVisibleAttrib, gtkTreeSetToggleVisibleAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterReplaceAttribFunc(ic, "SHOWRENAME", NULL, gtkTreeSetShowRenameAttrib);

  iupClassRegisterAttributeId(ic, "CHILDCOUNT", gtkTreeGetChildCountAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TITLEFONT", gtkTreeGetTitleFontAttrib, gtkTreeSetTitleFontAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ROOTCOUNT", gtkTreeGetRootCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "FIRST", gtkTreeGetFirstAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "LAST", gtkTreeGetLastAttrib, NULL, IUPAF_READONLY | IUPAF_NO_INHERIT);

  /* IupTree Attributes - MARKS */
  iupClassRegisterAttributeId(ic, "MARKED", gtkTreeGetMarkedAttrib, gtkTreeSetMarkedAttrib, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARK", NULL, gtkTreeSetMarkAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKSTART", NULL, gtkTreeSetMarkStartAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKEDNODES", gtkTreeGetMarkedNodesAttrib, gtkTreeSetMarkedNodesAttrib, NULL, NULL, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKWHENTOGGLE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VALUE", gtkTreeGetValueAttrib, gtkTreeSetValueAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);

  /* IupTree Attributes - ACTION */
  iupClassRegisterAttribute(ic, "RENAME", NULL, gtkTreeSetRenameAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "DELNODE", NULL, gtkTreeSetDelNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "MOVENODE", NULL, gtkTreeSetMoveNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "COPYNODE", NULL, gtkTreeSetCopyNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  /* IupTree Attributes - GTK Only */
  iupClassRegisterAttribute(ic, "RUBBERBAND", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HIDELINES", NULL, NULL, NULL, NULL, IUPAF_NOT_SUPPORTED | IUPAF_NO_INHERIT);
}
