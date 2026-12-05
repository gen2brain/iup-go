/** \file
 * \brief Tree Control - Qt implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QScrollBar>
#include <QWidget>
#include <QFont>
#include <QColor>
#include <QPixmap>
#include <QIcon>
#include <QString>
#include <QMouseEvent>
#include <QAbstractItemView>
#include <QApplication>
#include <QStyle>
#include <QProxyStyle>
#include <QStyleOption>
#include <QStyledItemDelegate>
#include <QKeyEvent>
#include <QLineEdit>

#include <cstring>
#include <functional>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"
#include "iup_tree.h"
}

#include "iupqt_drv.h"


static int qtTreeFindNodeId(Ihandle* ih, QTreeWidgetItem* item);

/* HIDELINES/HIDEBUTTONS via the branch indicator state. */
class IupQtTreeBranchStyle : public QProxyStyle
{
public:
  bool hide_lines;
  bool hide_buttons;
  IupQtTreeBranchStyle(bool hl, bool hb) : hide_lines(hl), hide_buttons(hb) { iupqtProxyStyleUpdateBase(this); }

  void drawPrimitive(PrimitiveElement pe, const QStyleOption* opt, QPainter* p, const QWidget* w) const override
  {
    if (pe == PE_IndicatorBranch)
    {
      QStyleOption o(*opt);
      if (hide_lines)
        o.state &= ~(State_Item | State_Sibling);
      if (hide_buttons)
        o.state &= ~(State_Children | State_Open);
      QProxyStyle::drawPrimitive(pe, &o, p, w);
      return;
    }
    QProxyStyle::drawPrimitive(pe, opt, p, w);
  }
};

/****************************************************************************
 * Custom Item Delegate for Rename Support
 ****************************************************************************/

class IupQtTreeDelegate : public QStyledItemDelegate
{
private:
  Ihandle* ih;
  QString old_text;
  QTreeWidgetItem* edit_item = nullptr;
  bool rename_done = false;

public:
  IupQtTreeDelegate(Ihandle* ih_param, QObject* parent = nullptr)
    : QStyledItemDelegate(parent), ih(ih_param) {}

  bool eventFilter(QObject* object, QEvent* event) override
  {
    auto* lineEdit = qobject_cast<QLineEdit*>(object);
    if (lineEdit && ih && edit_item && event->type() == QEvent::KeyPress)
    {
      auto* keyEvent = static_cast<QKeyEvent*>(event);
      auto cbRename = reinterpret_cast<IFnis>(IupGetCallback(ih, "RENAME_CB"));
      if (cbRename && (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) &&
          lineEdit->text() != old_text)
      {
        Ihandle* handle = ih;
        int ret = cbRename(handle, qtTreeFindNodeId(handle, edit_item), const_cast<char*>(lineEdit->text().toUtf8().constData()));
        if (!iupObjectCheck(handle) || ret == IUP_IGNORE)
          return true;
        rename_done = true;
      }
    }
    return QStyledItemDelegate::eventFilter(object, event);
  }

  void destroyEditor(QWidget* editor, const QModelIndex& index) const override
  {
    const_cast<IupQtTreeDelegate*>(this)->edit_item = nullptr;
    QStyledItemDelegate::destroyEditor(editor, index);
  }

  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    if (ih)
      size.setHeight(size.height() + 2 * ih->data->spacing);
    return size;
  }

  QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    if (!ih || !ih->data->show_rename)
      return nullptr;

    auto* item = static_cast<QTreeWidgetItem*>(index.internalPointer());
    if (!item)
      return nullptr;

    int id = qtTreeFindNodeId(ih, item);

    IFni cbShowRename = reinterpret_cast<IFni>(IupGetCallback(ih, "SHOWRENAME_CB"));
    if (cbShowRename && cbShowRename(ih, id) == IUP_IGNORE)
    {
      iupAttribSet(ih, "RENAMETEXT", nullptr);
      return nullptr;
    }

    const_cast<IupQtTreeDelegate*>(this)->old_text = item->text(0);
    const_cast<IupQtTreeDelegate*>(this)->edit_item = item;
    const_cast<IupQtTreeDelegate*>(this)->rename_done = false;

    auto* editor = new QLineEdit(parent);
    (void)option;
    return editor;
  }

  void setEditorData(QWidget* editor, const QModelIndex& index) const override
  {
    QStyledItemDelegate::setEditorData(editor, index);

    auto* lineEdit = qobject_cast<QLineEdit*>(editor);
    if (!lineEdit || !ih)
      return;

    char* value = iupAttribGet(ih, "RENAMETEXT");
    if (value)
    {
      lineEdit->setText(QString::fromUtf8(value));
      iupAttribSet(ih, "RENAMETEXT", nullptr);
    }

    value = iupAttribGetStr(ih, "RENAMECARET");
    int pos = 1;
    bool has_caret = value && iupStrToInt(value, &pos);

    value = iupAttribGetStr(ih, "RENAMESELECTION");
    int start = 1, end = 1;
    bool has_selection = value && iupStrToIntInt(value, &start, &end, ':') == 2 && start >= 1 && end >= 1;

    if (!has_caret && !has_selection)
      return;

    QMetaObject::invokeMethod(lineEdit, [lineEdit, has_caret, pos, has_selection, start, end]() {
      if (has_caret)
        lineEdit->setCursorPosition(pos < 1 ? 0 : pos - 1);
      if (has_selection)
        lineEdit->setSelection(start - 1, end - start);
    }, Qt::QueuedConnection);
  }

  void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
  {
    auto* lineEdit = qobject_cast<QLineEdit*>(editor);
    if (!lineEdit || !ih)
    {
      QStyledItemDelegate::setModelData(editor, model, index);
      return;
    }

    QString new_text = lineEdit->text();

    if (new_text == old_text)
      return;

    auto* item = static_cast<QTreeWidgetItem*>(index.internalPointer());
    if (!item)
      return;

    int id = qtTreeFindNodeId(ih, item);

    auto cbRename = reinterpret_cast<IFnis>(IupGetCallback(ih, "RENAME_CB"));
    if (rename_done)
    {
      const_cast<IupQtTreeDelegate*>(this)->rename_done = false;
      cbRename = nullptr;
    }
    if (cbRename)
    {
      if (cbRename(ih, id, const_cast<char*>(new_text.toUtf8().constData())) == IUP_IGNORE)
        return;
    }

    model->setData(index, new_text, Qt::EditRole);
  }
};

/****************************************************************************
 * System Icon Loading
 ****************************************************************************/

static QPixmap* qtTreeGetThemeIcon(Ihandle* ih, const char* icon_name, int size)
{
  (void)ih;

  QIcon icon = QIcon::fromTheme(QString::fromUtf8(icon_name));

  if (icon.isNull())
  {
    QStyle* style = QApplication::style();

    if (strcmp(icon_name, "text-x-generic") == 0 || strcmp(icon_name, "text-plain") == 0)
    {
      icon = style->standardIcon(QStyle::SP_FileIcon);
    }
    else if (strcmp(icon_name, "folder") == 0)
    {
      icon = style->standardIcon(QStyle::SP_DirClosedIcon);
    }
    else if (strcmp(icon_name, "folder-open") == 0)
    {
      icon = style->standardIcon(QStyle::SP_DirOpenIcon);
    }
  }

  if (!icon.isNull())
  {
    auto* pixmap = new QPixmap(icon.pixmap(QSize(size, size)));
    return pixmap;
  }

  return nullptr;
}

/****************************************************************************
 * Custom Tree Widget
 ****************************************************************************/

static void qtTreeReloadThemeIcons(Ihandle* ih);

class IupQtTree : public QTreeWidget
{
private:
  Ihandle* ih;
  QTreeWidgetItem* mark_start_node;
  bool keep_marks_press;

protected:
  void changeEvent(QEvent* event) override
  {
    if (ih && (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange))
    {
      auto* branch_style = reinterpret_cast<QProxyStyle*>(iupAttribGet(ih, "_IUPQT_BRANCHSTYLE"));
      if (branch_style)
        iupqtProxyStyleUpdateBase(branch_style);
      qtTreeReloadThemeIcons(ih);
    }
    QTreeWidget::changeEvent(event);
  }

  void mousePressEvent(QMouseEvent* event) override
  {
    if (!ih)
    {
      QTreeWidget::mousePressEvent(event);
      return;
    }

    iupqtMouseButtonEvent(this, event, ih);

    QTreeWidgetItem* pressed_item = itemAt(event->pos());
    keep_marks_press = event->button() == Qt::LeftButton && ih->data->mark_mode == ITREE_MARK_MULTIPLE &&
                       !(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) &&
                       iupAttribGetBoolean(ih, "DRAGSOURCE") && pressed_item && pressed_item->isSelected() &&
                       selectedItems().size() > 1;

    if (event->button() == Qt::RightButton)
    {
      QTreeWidgetItem* item = itemAt(event->pos());
      if (item)
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "RIGHTCLICK_CB"));
        if (cb)
        {
          int id = static_cast<int>(reinterpret_cast<size_t>(item->data(0, Qt::UserRole).value<void*>()));
          cb(ih, id);
        }
      }
    }
    QTreeWidget::mousePressEvent(event);
  }

  void mouseReleaseEvent(QMouseEvent* event) override
  {
    keep_marks_press = false;
    QTreeWidget::mouseReleaseEvent(event);
    if (ih)
      iupqtMouseButtonEvent(this, event, ih);
  }

  void mouseMoveEvent(QMouseEvent* event) override
  {
    /* the universal event filter in iupqt_dragdrop.cpp owns drag initiation */
    if (!keep_marks_press || !(event->buttons() & Qt::LeftButton))
      QTreeWidget::mouseMoveEvent(event);
    if (ih)
      iupqtMouseMoveEvent(this, event, ih);
  }

  void mouseDoubleClickEvent(QMouseEvent* event) override
  {
    if (!ih)
    {
      QTreeWidget::mouseDoubleClickEvent(event);
      return;
    }

    iupqtMouseButtonEvent(this, event, ih);

    QTreeWidgetItem* item = itemAt(event->pos());
    if (item)
    {
      int id = static_cast<int>(reinterpret_cast<size_t>(item->data(0, Qt::UserRole).value<void*>()));
      int kind = item->childCount() > 0 || item->data(0, Qt::UserRole + 1).toBool() ? ITREE_BRANCH : ITREE_LEAF;

      if (kind == ITREE_LEAF)
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "EXECUTELEAF_CB"));
        if (cb)
          cb(ih, id);
      }
      else
      {
        IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "EXECUTEBRANCH_CB"));
        if (cb)
          cb(ih, id);
      }
    }

    QTreeWidget::mouseDoubleClickEvent(event);
  }

  bool event(QEvent* e) override
  {
    if (!ih)
      return QTreeWidget::event(e);

    if (e->type() == QEvent::ToolTip)
    {
      auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "TIPS_CB"));
      if (cb && !iupAttribGetBoolean(ih, "INFOTIP"))
      {
        auto* helpEvent = static_cast<QHelpEvent*>(e);
        cb(ih, helpEvent->pos().x(), helpEvent->pos().y());
        return true;
      }
    }

    return QTreeWidget::event(e);
  }

  void focusInEvent(QFocusEvent* event) override
  {
    QTreeWidget::focusInEvent(event);
    if (ih)
      iupqtFocusInOutEvent(this, event, ih);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    QTreeWidget::focusOutEvent(event);
    if (ih)
      iupqtFocusInOutEvent(this, event, ih);
  }

public:
  IupQtTree(Ihandle* ih_param) : QTreeWidget(), ih(ih_param), mark_start_node(nullptr), keep_marks_press(false) { setMouseTracking(true); }

  void setMarkStartNode(QTreeWidgetItem* node) { mark_start_node = node; }
  QTreeWidgetItem* getMarkStartNode() const { return mark_start_node; }
};

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static QTreeWidgetItem* qtTreeFindNode(Ihandle* ih, int id)
{
  return reinterpret_cast<QTreeWidgetItem*>(iupTreeGetNode(ih, id));
}

static int qtTreeFindNodeId(Ihandle* ih, QTreeWidgetItem* item)
{
  if (!item)
    return -1;

  return iupTreeFindNodeId(ih, reinterpret_cast<InodeHandle*>(item));
}

static void qtTreeRebuildNodeCacheRec(Ihandle* ih, QTreeWidgetItem* item, int* id)
{
  int child_count = item->childCount();
  for (int i = 0; i < child_count; i++)
  {
    (*id)++;
    QTreeWidgetItem* child = item->child(i);
    ih->data->node_cache[*id].node_handle = reinterpret_cast<InodeHandle*>(child);
    child->setData(0, Qt::UserRole, QVariant::fromValue(reinterpret_cast<void*>(static_cast<size_t>(*id))));

    qtTreeRebuildNodeCacheRec(ih, child, id);
  }
}

static void qtTreeRebuildNodeCache(Ihandle* ih, int& id, QTreeWidgetItem* item)
{
  ih->data->node_cache[id].node_handle = reinterpret_cast<InodeHandle*>(item);
  item->setData(0, Qt::UserRole, QVariant::fromValue(reinterpret_cast<void*>(static_cast<size_t>(id))));

  qtTreeRebuildNodeCacheRec(ih, item, &id);
}

static void qtTreeRebuildEntireCache(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  if (!tree)
    return;

  int id = -1;
  int top_count = tree->topLevelItemCount();
  for (int i = 0; i < top_count; i++)
  {
    QTreeWidgetItem* item = tree->topLevelItem(i);
    id++;
    qtTreeRebuildNodeCache(ih, id, item);
  }
}

static int qtTreeGetNodeKind(QTreeWidgetItem* item)
{
  if (item->data(0, Qt::UserRole + 1).toBool())
    return ITREE_BRANCH;

  if (item->childCount() > 0)
    return ITREE_BRANCH;

  return ITREE_LEAF;
}

static void qtTreeSetNodeKind(QTreeWidgetItem* item, int kind)
{
  item->setData(0, Qt::UserRole + 1, kind == ITREE_BRANCH);
}

static QTreeWidgetItem* qtTreeGetNextItem(Ihandle* ih, QTreeWidgetItem* item, int only_siblings)
{
  QTreeWidgetItem* next_item;

  if (!only_siblings && item->childCount() > 0)
    return item->child(0);

  next_item = item;
  QTreeWidgetItem* parent = next_item->parent();

  while (next_item)
  {
    int index;
    if (parent)
      index = parent->indexOfChild(next_item);
    else
    {
      auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
      index = tree->indexOfTopLevelItem(next_item);
    }

    if (parent && index < parent->childCount() - 1)
      return parent->child(index + 1);
    else if (!parent)
    {
      auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
      if (index < tree->topLevelItemCount() - 1)
        return tree->topLevelItem(index + 1);
      else
        return nullptr;
    }

    next_item = parent;
    parent = next_item ? next_item->parent() : nullptr;

    if (only_siblings)
      return nullptr;
  }

  return nullptr;
}

static QTreeWidgetItem* qtTreeGetPreviousItem(Ihandle* ih, QTreeWidgetItem* item)
{
  QTreeWidgetItem* parent = item->parent();
  int index;

  if (parent)
    index = parent->indexOfChild(item);
  else
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    index = tree->indexOfTopLevelItem(item);
  }

  if (index > 0)
  {
    QTreeWidgetItem* prev;
    if (parent)
      prev = parent->child(index - 1);
    else
    {
      auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
      prev = tree->topLevelItem(index - 1);
    }

    while (prev->childCount() > 0)
      prev = prev->child(prev->childCount() - 1);

    return prev;
  }

  return parent;
}

/****************************************************************************
 * Driver Functions
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvTreeTotalChildCount(Ihandle* ih, InodeHandle* node_handle)
{
  auto* item = reinterpret_cast<QTreeWidgetItem*>(node_handle);
  if (!item)
    return 0;

  int count = 0;
  std::function<void(QTreeWidgetItem*)> count_children = [&](QTreeWidgetItem* it) {
    for (int i = 0; i < it->childCount(); i++)
    {
      count++;
      count_children(it->child(i));
    }
  };

  count_children(item);
  return count;
}

extern "C" IUP_SDK_API void iupdrvTreeUpdateMarkMode(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);

  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
  else if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
  {
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);

    if (iupAttribGetInt(ih, "RUBBERBAND"))
      tree->setSelectionBehavior(QAbstractItemView::SelectItems);
  }
}

/****************************************************************************
 * Node Addition Functions
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTreeAddNode(Ihandle* ih, int id, int kind, const char* title, int add)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QTreeWidgetItem* new_item = nullptr;
  QTreeWidgetItem* ref_item = nullptr;
  int kindPrev = -1;

  if (id == IUP_INVALID_ID && ih->data->node_count != 0)
    id = iupTreeFindNodeId(ih, iupdrvTreeGetFocusNode(ih));

  if (id >= 0 && id < ih->data->node_count)
  {
    ref_item = qtTreeFindNode(ih, id);
    if (ref_item)
      kindPrev = qtTreeGetNodeKind(ref_item);
  }

  new_item = new QTreeWidgetItem();
  if (title)
    new_item->setText(0, QString::fromUtf8(title));
  qtTreeSetNodeKind(new_item, kind);

  if (ih->data->show_rename)
    new_item->setFlags(new_item->flags() | Qt::ItemIsEditable);

  QPixmap* def_image = nullptr;
  if (kind == ITREE_BRANCH)
    def_image = static_cast<QPixmap*>(ih->data->def_image_collapsed);
  else
    def_image = static_cast<QPixmap*>(ih->data->def_image_leaf);

  if (def_image)
    new_item->setIcon(0, QIcon(*def_image));

  if (ih->data->show_toggle)
  {
    new_item->setData(0, Qt::UserRole + 3, static_cast<int>(Qt::Unchecked));
    new_item->setCheckState(0, Qt::Unchecked);
  }

  if (ref_item)
  {
    if (kindPrev == ITREE_BRANCH && add)
    {
      ref_item->insertChild(0, new_item);
    }
    else
    {
      QTreeWidgetItem* parent = ref_item->parent();
      if (parent)
      {
        int index = parent->indexOfChild(ref_item);
        parent->insertChild(index + 1, new_item);
      }
      else
      {
        int index = tree->indexOfTopLevelItem(ref_item);
        tree->insertTopLevelItem(index + 1, new_item);
      }
    }
    iupTreeAddToCache(ih, add, kindPrev, reinterpret_cast<InodeHandle*>(ref_item), reinterpret_cast<InodeHandle*>(new_item));
  }
  else
  {
    if (id == -1) /* Prepend */
      tree->insertTopLevelItem(0, new_item);
    else /* Append (first node in empty tree) */
      tree->addTopLevelItem(new_item);

    iupTreeAddToCache(ih, 0, 0, nullptr, reinterpret_cast<InodeHandle*>(new_item));
  }

  QTreeWidgetItem* parent = new_item->parent();
  if (parent && parent->childCount() == 1)
  {
    if (ih->data->add_expanded)
      parent->setExpanded(true);
    else
      parent->setExpanded(false);
  }

  if (ih->data->node_count == 1)
  {
    tree->setMarkStartNode(new_item);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    tree->setCurrentItem(new_item);
    if (ih->data->mark_mode != ITREE_MARK_SINGLE)
      new_item->setSelected(false);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
  }

  qtTreeRebuildEntireCache(ih);
}

/****************************************************************************
 * Copy/Move Node Functions
 ****************************************************************************/

static QTreeWidgetItem* qtTreeCopyNode(Ihandle* ih, QTreeWidgetItem* src, QTreeWidgetItem* dst_parent, int dst_index)
{
  auto* new_item = new QTreeWidgetItem();

  new_item->setText(0, src->text(0));
  new_item->setIcon(0, src->icon(0));
  new_item->setFont(0, src->font(0));
  new_item->setForeground(0, src->foreground(0));
  new_item->setBackground(0, src->background(0));
  new_item->setData(0, Qt::UserRole + 1, src->data(0, Qt::UserRole + 1));
  new_item->setData(0, Qt::UserRole + 5, src->data(0, Qt::UserRole + 5));

  if (ih->data->show_rename)
    new_item->setFlags(new_item->flags() | Qt::ItemIsEditable);

  if (ih->data->show_toggle)
  {
    new_item->setData(0, Qt::UserRole + 3, static_cast<int>(src->checkState(0)));
    new_item->setCheckState(0, src->checkState(0));
  }

  ih->data->node_count++;

  if (dst_parent)
    dst_parent->insertChild(dst_index, new_item);
  else
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    tree->insertTopLevelItem(dst_index, new_item);
  }

  for (int i = 0; i < src->childCount(); i++)
  {
    qtTreeCopyNode(ih, src->child(i), new_item, i);
  }

  return new_item;
}

static QTreeWidgetItem* qtTreeDragDropCopyItem(Ihandle* src_ih, Ihandle* dst_ih, QTreeWidgetItem* src_item,
                                                QTreeWidgetItem* dst_parent, int dst_index)
{
  auto* new_item = new QTreeWidgetItem();

  new_item->setText(0, src_item->text(0));
  new_item->setIcon(0, src_item->icon(0));
  new_item->setFont(0, src_item->font(0));
  new_item->setForeground(0, src_item->foreground(0));
  new_item->setBackground(0, src_item->background(0));
  new_item->setData(0, Qt::UserRole + 1, src_item->data(0, Qt::UserRole + 1));
  new_item->setData(0, Qt::UserRole + 2, src_item->data(0, Qt::UserRole + 2));
  new_item->setData(0, Qt::UserRole + 5, src_item->data(0, Qt::UserRole + 5));

  if (dst_ih->data->show_rename)
    new_item->setFlags(new_item->flags() | Qt::ItemIsEditable);

  if (dst_ih->data->show_toggle)
  {
    new_item->setData(0, Qt::UserRole + 3, static_cast<int>(src_item->checkState(0)));
    new_item->setCheckState(0, src_item->checkState(0));
  }

  dst_ih->data->node_count++;

  if (dst_parent)
    dst_parent->insertChild(dst_index, new_item);
  else
  {
    auto* dst_tree = reinterpret_cast<IupQtTree*>(dst_ih->handle);
    dst_tree->insertTopLevelItem(dst_index, new_item);
  }

  return new_item;
}

static void qtTreeDragDropCopyChildren(Ihandle* src_ih, Ihandle* dst_ih, QTreeWidgetItem* src_item,
                                        QTreeWidgetItem* dst_item)
{
  int child_count = src_item->childCount();

  if (child_count == 0)
    return;

  for (int i = 0; i < child_count; i++)
  {
    QTreeWidgetItem* src_child = src_item->child(i);
    if (!src_child)
      continue;

    QTreeWidgetItem* new_item = qtTreeDragDropCopyItem(src_ih, dst_ih, src_child, dst_item, dst_item->childCount());
    qtTreeDragDropCopyChildren(src_ih, dst_ih, src_child, new_item);
  }
}

static int qtTreeSetCopyNodeAttrib(Ihandle* ih, int id_src, const char* name_dst)
{
  QTreeWidgetItem* src = qtTreeFindNode(ih, id_src);
  if (!src)
    return 0;

  int id_dst;
  if (iupStrToInt(name_dst, &id_dst))
  {
    QTreeWidgetItem* dst = qtTreeFindNode(ih, id_dst);
    if (!dst)
      return 0;

    QTreeWidgetItem* dst_parent;
    int dst_index;

    if (qtTreeGetNodeKind(dst) == ITREE_BRANCH && dst->isExpanded())
    {
      dst_parent = dst;
      dst_index = 0;
    }
    else
    {
      dst_parent = dst->parent();
      if (dst_parent)
        dst_index = dst_parent->indexOfChild(dst) + 1;
      else
      {
        auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
        dst_index = tree->indexOfTopLevelItem(dst) + 1;
      }
    }

    int old_count = ih->data->node_count;
    QTreeWidgetItem* new_item = qtTreeCopyNode(ih, src, dst_parent, dst_index);

    int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(src));
    ih->data->node_count = old_count + count;

    int id_new = id_dst + 1;
    if (qtTreeGetNodeKind(dst) == ITREE_BRANCH && !dst->isExpanded())
    {
      id_new += iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(dst));
    }

    iupTreeCopyMoveCache(ih, id_src, id_new, count, 1);
    qtTreeRebuildNodeCache(ih, id_new, new_item);
  }

  return 1;
}

static int qtTreeSetMoveNodeAttrib(Ihandle* ih, int id_src, const char* name_dst)
{
  QTreeWidgetItem* src = qtTreeFindNode(ih, id_src);
  if (!src)
    return 0;

  int id_dst;
  if (iupStrToInt(name_dst, &id_dst))
  {
    QTreeWidgetItem* dst = qtTreeFindNode(ih, id_dst);
    if (!dst || src == dst)
      return 0;

    QTreeWidgetItem* parent = dst->parent();
    while (parent)
    {
      if (parent == src)
        return 0;
      parent = parent->parent();
    }

    QTreeWidgetItem* src_parent = src->parent();
    if (src_parent)
      src_parent->removeChild(src);
    else
    {
      auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
      int index = tree->indexOfTopLevelItem(src);
      tree->takeTopLevelItem(index);
    }

    QTreeWidgetItem* dst_parent;
    int dst_index;
    int id_new;

    if (qtTreeGetNodeKind(dst) == ITREE_BRANCH && dst->isExpanded())
    {
      dst_parent = dst;
      dst_index = 0;
      id_new = id_dst + 1;
    }
    else
    {
      dst_parent = dst->parent();
      if (dst_parent)
        dst_index = dst_parent->indexOfChild(dst) + 1;
      else
      {
        auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
        dst_index = tree->indexOfTopLevelItem(dst) + 1;
      }

      id_new = id_dst + 1;
      if (qtTreeGetNodeKind(dst) == ITREE_BRANCH)
      {
        id_new += iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(dst));
      }
    }

    if (dst_parent)
      dst_parent->insertChild(dst_index, src);
    else
    {
      auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
      tree->insertTopLevelItem(dst_index, src);
    }

    int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(src));

    ih->data->node_count += count;
    iupTreeCopyMoveCache(ih, id_src, id_new, count, 0);
    ih->data->node_count -= count;
    qtTreeRebuildEntireCache(ih);
  }

  return 1;
}

/****************************************************************************
 * Attribute Setters/Getters
 ****************************************************************************/

static int qtTreeSetImageBranchExpandedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_expanded = iupImageGetImage(value, ih, 0, nullptr);
  return 1;
}

static int qtTreeSetImageBranchCollapsedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_collapsed = iupImageGetImage(value, ih, 0, nullptr);
  return 1;
}

static int qtTreeSetImageLeafAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_leaf = iupImageGetImage(value, ih, 0, nullptr);
  return 1;
}

static int qtTreeSetImageAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  if (value)
  {
    auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
    if (pixmap)
    {
      item->setIcon(0, QIcon(*pixmap));
      item->setData(0, Qt::UserRole + 5, true);
    }
  }
  else
  {
    int kind = qtTreeGetNodeKind(item);
    item->setData(0, Qt::UserRole + 5, QVariant());
    QPixmap* def_image = nullptr;

    if (kind == ITREE_BRANCH)
    {
      if (item->isExpanded())
        def_image = static_cast<QPixmap*>(ih->data->def_image_expanded);
      else
        def_image = static_cast<QPixmap*>(ih->data->def_image_collapsed);
    }
    else
      def_image = static_cast<QPixmap*>(ih->data->def_image_leaf);

    if (def_image)
      item->setIcon(0, QIcon(*def_image));
  }

  return 1;
}

static int qtTreeSetImageExpandedAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  item->setData(0, Qt::UserRole + 2, QString::fromUtf8(value ? value : ""));

  if (item->isExpanded() && value)
  {
    auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
    if (pixmap)
      item->setIcon(0, QIcon(*pixmap));
  }

  return 1;
}

static int qtTreeSetIndentationAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  int indent = 0;
  iupStrToInt(value, &indent);

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  tree->setIndentation(indent);

  return 1;
}

static char* qtTreeGetIndentationAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return nullptr;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  return iupStrReturnInt(tree->indentation());
}

static int qtTreeSetSpacingAttrib(Ihandle* ih, const char* value)
{
  iupStrToInt(value, &ih->data->spacing);
  if (ih->data->spacing < 0)
    ih->data->spacing = 0;

  if (!ih->handle)
    return 1;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  tree->doItemsLayout();
  return 0;
}

static int qtTreeSetHlColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  if (ih->handle)
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    QPalette palette = tree->palette();
    if (iupClassObjectIsGlobalDefaultColor(ih, "HLCOLOR", value))
      iupqtPaletteUnsetRole(palette, QPalette::Highlight);
    else
      palette.setColor(QPalette::Highlight, QColor(r, g, b));
    iupqtSetWidgetPalette(tree, palette);
  }

  return 1;
}

static int qtTreeSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QPalette palette = tree->palette();
  if (iupClassObjectIsGlobalDefaultColor(ih, "BGCOLOR", value))
    iupqtPaletteUnsetRole(palette, QPalette::Base);
  else
    palette.setColor(QPalette::Base, QColor(r, g, b));
  iupqtSetWidgetPalette(tree, palette);

  return 1;
}

static char* qtTreeGetBgColorAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return nullptr;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QColor color = tree->palette().color(QPalette::Base);
  return iupStrReturnStrf("%d %d %d", color.red(), color.green(), color.blue());
}

static int qtTreeSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QPalette palette = tree->palette();
  if (iupClassObjectIsGlobalDefaultColor(ih, "FGCOLOR", value))
    iupqtPaletteUnsetRole(palette, QPalette::Text);
  else
    iupqtPaletteSetForeground(palette, QPalette::Text, QColor(r, g, b));
  iupqtSetWidgetPalette(tree, palette);

  return 1;
}

static int qtTreeSetTitleAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);

  if (!item && id == 0 && ih->data->node_count == 0)
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    if (tree)
    {
      item = new QTreeWidgetItem(tree);
      tree->addTopLevelItem(item);
      qtTreeSetNodeKind(item, ITREE_BRANCH);

      if (ih->data->show_rename)
        item->setFlags(item->flags() | Qt::ItemIsEditable);

      ih->data->node_count = 1;
      ih->data->node_cache[0].node_handle = reinterpret_cast<InodeHandle*>(item);
      item->setData(0, Qt::UserRole, QVariant::fromValue(static_cast<void*>(nullptr)));

      auto* def_image = static_cast<QPixmap*>(ih->data->def_image_collapsed);
      if (def_image)
        item->setIcon(0, QIcon(*def_image));

      tree->setMarkStartNode(item);
    }
  }

  if (!item)
    return 0;

  if (value)
    item->setText(0, QString::fromUtf8(value));

  return 1;
}

static char* qtTreeGetTitleAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  QString text = item->text(0);
  return iupStrReturnStr(text.toUtf8().constData());
}

static int qtTreeSetTitleFontAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  QFont* font = iupqtGetQFont(value);
  if (font)
    item->setFont(0, *font);

  return 1;
}

static char* qtTreeGetTitleFontAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  QFont font = item->font(0);
  return iupStrReturnStr(font.toString().toUtf8().constData());
}

static int qtTreeSetColorAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
    item->setForeground(0, QBrush(QColor(r, g, b)));

  return 1;
}

static char* qtTreeGetColorAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  QBrush brush = item->foreground(0);
  QColor color = brush.color();

  if (!color.isValid())
    return nullptr;

  return iupStrReturnRGB(color.red(), color.green(), color.blue());
}

/* Expanded branch icon: per-node IMAGEEXPANDED if set, else the global IMAGEBRANCHEXPANDED */
static void qtTreeUpdateExpandImage(Ihandle* ih, QTreeWidgetItem* item)
{
  QPixmap* pixmap = nullptr;
  QString expanded_img = item->data(0, Qt::UserRole + 2).toString();
  if (!expanded_img.isEmpty())
    pixmap = static_cast<QPixmap*>(iupImageGetImage(expanded_img.toUtf8().constData(), ih, 0, nullptr));
  if (!pixmap)
    pixmap = static_cast<QPixmap*>(ih->data->def_image_expanded);
  if (pixmap)
    item->setIcon(0, QIcon(*pixmap));
}

static void qtTreeReloadThemeIcon(Ihandle* ih, const char* marker, void** image, const char* icon_name, const char* fallback_name)
{
  auto* old_pixmap = reinterpret_cast<QPixmap*>(iupAttribGet(ih, marker));
  if (!old_pixmap || *image != old_pixmap)
    return;

  QPixmap* pixmap = qtTreeGetThemeIcon(ih, icon_name, 16);
  if (!pixmap && fallback_name)
    pixmap = qtTreeGetThemeIcon(ih, fallback_name, 16);
  if (!pixmap)
    return;

  delete old_pixmap;
  *image = pixmap;
  iupAttribSet(ih, marker, reinterpret_cast<char*>(pixmap));
}

static void qtTreeReloadThemeIcons(Ihandle* ih)
{
  if (!ih->handle)
    return;

  qtTreeReloadThemeIcon(ih, "_IUPQT_THEMED_LEAF", &ih->data->def_image_leaf, "text-x-generic", nullptr);
  qtTreeReloadThemeIcon(ih, "_IUPQT_THEMED_COLLAPSED", &ih->data->def_image_collapsed, "folder", nullptr);
  qtTreeReloadThemeIcon(ih, "_IUPQT_THEMED_EXPANDED", &ih->data->def_image_expanded, "folder-open", "folder");

  auto* tree = reinterpret_cast<QTreeWidget*>(ih->handle);
  for (QTreeWidgetItemIterator it(tree); *it; ++it)
  {
    QTreeWidgetItem* item = *it;
    if (item->data(0, Qt::UserRole + 5).toBool())
      continue;

    if (qtTreeGetNodeKind(item) == ITREE_BRANCH)
    {
      if (item->isExpanded())
        qtTreeUpdateExpandImage(ih, item);
      else if (ih->data->def_image_collapsed)
        item->setIcon(0, QIcon(*static_cast<QPixmap*>(ih->data->def_image_collapsed)));
    }
    else if (ih->data->def_image_leaf)
      item->setIcon(0, QIcon(*static_cast<QPixmap*>(ih->data->def_image_leaf)));
  }
}

static int qtTreeSetStateAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  if (iupStrEqualNoCase(value, "EXPANDED"))
    item->setExpanded(true);
  else
    item->setExpanded(false);

  if (item->isExpanded())
    qtTreeUpdateExpandImage(ih, item);
  else if (ih->data->def_image_collapsed)
    item->setIcon(0, QIcon(*static_cast<QPixmap*>(ih->data->def_image_collapsed)));

  return 1;
}

static char* qtTreeGetStateAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item || iupStrEqual(IupGetAttributeId(ih, "KIND", id), "LEAF"))
    return nullptr;

  if (item->isExpanded())
    return const_cast<char*>("EXPANDED");
  else
    return const_cast<char*>("COLLAPSED");
}

static char* qtTreeGetDepthAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  int depth = 0;
  QTreeWidgetItem* parent = item->parent();
  while (parent)
  {
    depth++;
    parent = parent->parent();
  }

  return iupStrReturnInt(depth);
}

static char* qtTreeGetKindAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  int kind = qtTreeGetNodeKind(item);
  if (kind == ITREE_BRANCH)
    return const_cast<char*>("BRANCH");
  else
    return const_cast<char*>("LEAF");
}

static char* qtTreeGetParentAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  QTreeWidgetItem* parent = item->parent();
  if (!parent)
    return nullptr;

  int parent_id = qtTreeFindNodeId(ih, parent);
  return iupStrReturnInt(parent_id);
}

static char* qtTreeGetNextAttrib(Ihandle* ih, int id)
{
  int brother = iupTreeGetBrother(ih, id, "NEXT");
  return brother >= 0 ? iupStrReturnInt(brother) : nullptr;
}

static char* qtTreeGetPreviousAttrib(Ihandle* ih, int id)
{
  int brother = iupTreeGetBrother(ih, id, "PREVIOUS");
  return brother >= 0 ? iupStrReturnInt(brother) : nullptr;
}

static char* qtTreeGetFirstAttrib(Ihandle* ih, int id)
{
  int brother = iupTreeGetBrother(ih, id, "FIRST");
  return brother >= 0 ? iupStrReturnInt(brother) : nullptr;
}

static char* qtTreeGetLastAttrib(Ihandle* ih, int id)
{
  int brother = iupTreeGetBrother(ih, id, "LAST");
  return brother >= 0 ? iupStrReturnInt(brother) : nullptr;
}

static char* qtTreeGetChildCountAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  return iupStrReturnInt(item->childCount());
}

static char* qtTreeGetRootCountAttrib(Ihandle* ih)
{
  if (!ih->handle)
    return nullptr;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  return iupStrReturnInt(tree->topLevelItemCount());
}

static char* qtTreeGetCountAttrib(Ihandle* ih)
{
  return iupStrReturnInt(ih->data->node_count);
}

static int qtTreeSetValueAttrib(Ihandle* ih, const char* value)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QTreeWidgetItem* cur = tree->currentItem();
  if (!cur)
    cur = tree->topLevelItem(0);

  QTreeWidgetItem* item = nullptr;

  if (iupStrEqualNoCase(value, "ROOT") || iupStrEqualNoCase(value, "FIRST"))
    item = tree->topLevelItem(0);
  else if (iupStrEqualNoCase(value, "LAST"))
  {
    item = tree->topLevelItem(0);
    while (item && tree->itemBelow(item))
      item = tree->itemBelow(item);
  }
  else if (iupStrEqualNoCase(value, "NEXT"))
    item = cur ? tree->itemBelow(cur) : nullptr;
  else if (iupStrEqualNoCase(value, "PREVIOUS"))
    item = cur ? tree->itemAbove(cur) : nullptr;
  else if (iupStrEqualNoCase(value, "PGDN"))
  {
    item = cur;
    for (int i = 0; i < 10 && item && tree->itemBelow(item); i++)
      item = tree->itemBelow(item);
  }
  else if (iupStrEqualNoCase(value, "PGUP"))
  {
    item = cur;
    for (int i = 0; i < 10 && item && tree->itemAbove(item); i++)
      item = tree->itemAbove(item);
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    tree->setCurrentItem(nullptr);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    return 0;
  }
  else
  {
    int id = 0;
    iupStrToInt(value, &id);
    item = qtTreeFindNode(ih, id);
  }

  if (item)
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
    /* single mode selects the focus node; multiple mode moves focus only */
    if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    {
      tree->clearSelection();
      tree->setCurrentItem(item);
    }
    else
      tree->setCurrentItem(item, 0, QItemSelectionModel::NoUpdate);
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    tree->scrollToItem(item);
  }

  return 0;
}

static char* qtTreeGetValueAttrib(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QTreeWidgetItem* item = tree->currentItem();

  if (ih->data->node_count == 0)
    return const_cast<char*>("-1");
  if (!item)
    return const_cast<char*>("0");

  int id = qtTreeFindNodeId(ih, item);
  return iupStrReturnInt(id);
}

static int qtTreeSetMarkedAttrib(Ihandle* ih, int id, const char* value)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  item->setSelected(iupStrBoolean(value));
  return 1;
}

static char* qtTreeGetMarkedAttrib(Ihandle* ih, int id)
{
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  return iupStrReturnBoolean(item->isSelected());
}

static int qtTreeSetMarkAttribRaw(Ihandle* ih, const char* value);

static int qtTreeSetMarkAttrib(Ihandle* ih, const char* value)
{
  char* saved = iupAttribGet(ih, "_IUPTREE_IGNORE_SELECTION_CB");
  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
  int ret = qtTreeSetMarkAttribRaw(ih, value);
  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", saved);
  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
    iupTreeReportMarks(ih, 0);
  return ret;
}

static int qtTreeSetMarkAttribRaw(Ihandle* ih, const char* value)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);

  if (iupStrEqualNoCase(value, "BLOCK"))
  {
    QTreeWidgetItem* mark_start = tree->getMarkStartNode();
    QTreeWidgetItem* current = tree->currentItem();

    if (mark_start && current)
    {
      int id_start = qtTreeFindNodeId(ih, mark_start);
      int id_end = qtTreeFindNodeId(ih, current);

      if (id_start > id_end)
      {
        int tmp = id_start;
        id_start = id_end;
        id_end = tmp;
      }

      for (int i = id_start; i <= id_end; i++)
      {
        QTreeWidgetItem* item = qtTreeFindNode(ih, i);
        if (item)
          item->setSelected(true);
      }
    }
  }
  else if (iupStrEqualNoCase(value, "CLEARALL"))
  {
    tree->clearSelection();
  }
  else if (iupStrEqualNoCase(value, "MARKALL"))
  {
    tree->selectAll();
  }
  else if (iupStrEqualNoCase(value, "INVERTALL"))
  {
    for (int i = 0; i < ih->data->node_count; i++)
    {
      QTreeWidgetItem* item = qtTreeFindNode(ih, i);
      if (item)
        item->setSelected(!item->isSelected());
    }
  }
  else if (iupStrEqualPartial(value, "INVERT")) /* INVERTid, after INVERTALL */
  {
    int id = IUP_INVALID_ID;
    iupStrToInt(&value[strlen("INVERT")], &id);
    QTreeWidgetItem* item = qtTreeFindNode(ih, id);
    if (!item)
      item = tree->currentItem();
    if (item)
      item->setSelected(!item->isSelected());
  }
  else /* start-end range */
  {
    int id1, id2;
    if (iupStrToIntInt(value, &id1, &id2, '-') == 2)
    {
      if (id1 > id2) { int tmp = id1; id1 = id2; id2 = tmp; }
      for (int i = id1; i <= id2; i++)
      {
        QTreeWidgetItem* item = qtTreeFindNode(ih, i);
        if (item)
          item->setSelected(true);
      }
    }
  }

  return 1;
}

static int qtTreeSetMarkStartAttrib(Ihandle* ih, const char* value)
{
  int id = 0;
  iupStrToInt(value, &id);
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);

  if (item)
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    tree->setMarkStartNode(item);
  }

  return 1;
}

static char* qtTreeGetMarkedNodesAttrib(Ihandle* ih)
{
  char* str = iupStrGetMemory(ih->data->node_count + 1);
  for (int i = 0; i < ih->data->node_count; i++)
  {
    QTreeWidgetItem* item = qtTreeFindNode(ih, i);
    str[i] = (item && item->isSelected()) ? '+' : '-';
  }
  str[ih->data->node_count] = 0;
  return str;
}

static int qtTreeSetMarkedNodesAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->mark_mode == ITREE_MARK_SINGLE || !value)
    return 0;

  int count = static_cast<int>(strlen(value));
  if (count > ih->data->node_count)
    count = ih->data->node_count;

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");
  for (int i = 0; i < count; i++)
  {
    QTreeWidgetItem* item = qtTreeFindNode(ih, i);
    if (item)
      item->setSelected(value[i] == '+');
  }
  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);

  return 0;
}

static int qtTreeSetToggleValueAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->data->show_toggle)
    return 0;

  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  Qt::CheckState target = item->checkState(0);
  if (iupStrEqualNoCase(value, "ON"))
    target = Qt::Checked;
  else if (iupStrEqualNoCase(value, "OFF"))
    target = Qt::Unchecked;
  else if (iupStrEqualNoCase(value, "NOTDEF") && ih->data->show_toggle == 2)
    target = Qt::PartiallyChecked;

  /* programmatic change: do not fire TOGGLEVALUE_CB */
  {
    QSignalBlocker blocker(reinterpret_cast<IupQtTree*>(ih->handle));
    item->setData(0, Qt::UserRole + 3, static_cast<int>(target));
    item->setCheckState(0, target);
  }

  return 1;
}

static char* qtTreeGetToggleValueAttrib(Ihandle* ih, int id)
{
  if (!ih->data->show_toggle)
    return nullptr;

  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  Qt::CheckState state = item->checkState(0);
  if (state == Qt::Checked)
    return const_cast<char*>("ON");
  else if (state == Qt::Unchecked)
    return const_cast<char*>("OFF");
  else if (state == Qt::PartiallyChecked && ih->data->show_toggle == 2)
    return const_cast<char*>("NOTDEF");

  return nullptr;
}

static int qtTreeSetToggleVisibleAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->data->show_toggle)
    return 0;

  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return 0;

  QSignalBlocker blocker(reinterpret_cast<IupQtTree*>(ih->handle));
  if (iupStrBoolean(value))
  {
    QVariant last = item->data(0, Qt::UserRole + 3);
    item->setData(0, Qt::UserRole + 4, QVariant());
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(0, last.isValid() ? static_cast<Qt::CheckState>(last.toInt()) : Qt::Unchecked);
  }
  else
  {
    item->setData(0, Qt::UserRole + 4, true);
    if (iupAttribGetBoolean(ih, "EMPTYAS3STATE"))
    {
      item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
      item->setCheckState(0, Qt::PartiallyChecked);
    }
    else
      item->setData(0, Qt::CheckStateRole, QVariant());
  }

  return 1;
}

static char* qtTreeGetToggleVisibleAttrib(Ihandle* ih, int id)
{
  if (!ih->data->show_toggle)
    return nullptr;

  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (!item)
    return nullptr;

  return iupStrReturnBoolean(!item->data(0, Qt::UserRole + 4).isValid() && item->data(0, Qt::CheckStateRole).isValid());
}

static char* qtTreeGetScrollVisibleAttrib(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);

  int horiz_visible = 0, vert_visible = 0;

  QScrollBar* hsb = tree->horizontalScrollBar();
  QScrollBar* vsb = tree->verticalScrollBar();

  if (hsb && hsb->isVisible())
    horiz_visible = 1;
  if (vsb && vsb->isVisible())
    vert_visible = 1;

  if (horiz_visible && vert_visible)
    return const_cast<char*>("YES");
  else if (horiz_visible)
    return const_cast<char*>("HORIZONTAL");
  else if (vert_visible)
    return const_cast<char*>("VERTICAL");
  else
    return const_cast<char*>("NO");
}

static int qtTreeSetShowRenameAttrib(Ihandle* ih, const char* value)
{
  ih->data->show_rename = iupTreeShowRenameValue(value);

  if (ih->handle)
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    if (ih->data->show_rename == ITREE_RENAME_YES)
      tree->setEditTriggers(QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);
    else if (ih->data->show_rename == ITREE_RENAME_KEY)
      tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
    else
      tree->setEditTriggers(QAbstractItemView::NoEditTriggers);

    for (int i = 0; i < ih->data->node_count; i++)
    {
      auto* item = reinterpret_cast<QTreeWidgetItem*>(ih->data->node_cache[i].node_handle);
      if (item)
      {
        if (ih->data->show_rename)
          item->setFlags(item->flags() | Qt::ItemIsEditable);
        else
          item->setFlags(item->flags() & ~Qt::ItemIsEditable);
      }
    }
  }

  return 0;
}

static int qtTreeSetRenameAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->show_rename)
  {
    auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
    QTreeWidgetItem* item = tree->currentItem();
    if (item)
      tree->editItem(item, 0);
  }

  (void)value;
  return 0;
}

static int qtTreeSetTopItemAttrib(Ihandle* ih, const char* value)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  int id = 0;
  iupStrToInt(value, &id);
  QTreeWidgetItem* item = qtTreeFindNode(ih, id);

  if (item)
    tree->scrollToItem(item, QAbstractItemView::PositionAtTop);

  return 1;
}

static bool qtTreeIsAncestorOf(QTreeWidgetItem* ancestor, QTreeWidgetItem* node)
{
  while (node)
  {
    if (node == ancestor)
      return true;
    node = node->parent();
  }
  return false;
}

static void qtTreeClearMarkStartIfNeeded(IupQtTree* tree, QTreeWidgetItem* deleted_item)
{
  QTreeWidgetItem* mark = tree->getMarkStartNode();
  if (mark && qtTreeIsAncestorOf(deleted_item, mark))
    tree->setMarkStartNode(nullptr);
}

static int qtTreeSetDelNodeAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->handle)
    return 0;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);

  if (iupStrEqualNoCase(value, "ALL"))
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    tree->setMarkStartNode(nullptr);

    IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "NODEREMOVED_CB"));
    if (cb)
    {
      for (int i = 0; i < ih->data->node_count; i++)
        cb(ih, static_cast<char*>(ih->data->node_cache[i].userdata));
    }

    tree->clear();
    int count = ih->data->node_count;
    ih->data->node_count = 0;
    iupTreeDelFromCache(ih, 0, count);

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    return 0;
  }

  if (iupStrEqualNoCase(value, "SELECTED"))
  {
    QTreeWidgetItem* item = qtTreeFindNode(ih, id);
    if (!item)
      return 0;

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "NODEREMOVED_CB"));
    if (cb)
    {
      std::function<void(QTreeWidgetItem*)> call_rec = [&](QTreeWidgetItem* it) {
        int it_id = qtTreeFindNodeId(ih, it);
        if (it_id != -1)
        {
          for (int i = 0; i < it->childCount(); i++)
            call_rec(it->child(i));
          cb(ih, static_cast<char*>(ih->data->node_cache[it_id].userdata));
        }
      };
      call_rec(item);
    }

    int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(item));

    qtTreeClearMarkStartIfNeeded(tree, item);

    QTreeWidgetItem* parent = item->parent();
    if (parent)
      parent->removeChild(item);
    else
    {
      int index = tree->indexOfTopLevelItem(item);
      if (index >= 0)
        tree->takeTopLevelItem(index);
    }

    delete item;
    ih->data->node_count -= count;
    iupTreeDelFromCache(ih, id, count);

    qtTreeRebuildEntireCache(ih);

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    return 1;
  }

  if (iupStrEqualNoCase(value, "CHILDREN"))
  {
    QTreeWidgetItem* item = qtTreeFindNode(ih, id);
    if (!item)
      return 0;

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    while (item->childCount() > 0)
    {
      QTreeWidgetItem* child = item->child(0);
      int child_id = qtTreeFindNodeId(ih, child);

      IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "NODEREMOVED_CB"));
      if (cb)
      {
        std::function<void(QTreeWidgetItem*)> call_rec = [&](QTreeWidgetItem* it) {
          int it_id = qtTreeFindNodeId(ih, it);
          if (it_id != -1)
          {
            for (int i = 0; i < it->childCount(); i++)
              call_rec(it->child(i));
            cb(ih, static_cast<char*>(ih->data->node_cache[it_id].userdata));
          }
        };
        call_rec(child);
      }

      int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(child));
      qtTreeClearMarkStartIfNeeded(tree, child);
      item->removeChild(child);
      delete child;
      ih->data->node_count -= count;
      iupTreeDelFromCache(ih, child_id, count);
    }

    qtTreeRebuildEntireCache(ih);

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    return 1;
  }

  if (iupStrEqualNoCase(value, "MARKED"))
  {
    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

    /* deleting a parent frees its children, so selected descendants must be dropped first */
    QList<QTreeWidgetItem*> items_to_delete;
    QSet<QTreeWidgetItem*> selected_set;
    for (int i = 0; i < ih->data->node_count; i++)
    {
      QTreeWidgetItem* item = qtTreeFindNode(ih, i);
      if (item && item->isSelected())
        selected_set.insert(item);
    }

    for (QTreeWidgetItem* item : selected_set)
    {
      bool has_selected_ancestor = false;
      QTreeWidgetItem* p = item->parent();
      while (p)
      {
        if (selected_set.contains(p))
        {
          has_selected_ancestor = true;
          break;
        }
        p = p->parent();
      }
      if (!has_selected_ancestor)
        items_to_delete.append(item);
    }

    for (QTreeWidgetItem* item : items_to_delete)
    {
      int item_id = qtTreeFindNodeId(ih, item);
      if (item_id == -1)
        continue;

      IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "NODEREMOVED_CB"));
      if (cb)
      {
        std::function<void(QTreeWidgetItem*)> call_rec = [&](QTreeWidgetItem* it) {
          int it_id = qtTreeFindNodeId(ih, it);
          if (it_id != -1)
          {
            for (int j = 0; j < it->childCount(); j++)
              call_rec(it->child(j));
            cb(ih, static_cast<char*>(ih->data->node_cache[it_id].userdata));
          }
        };
        call_rec(item);
      }

      int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(item));

      qtTreeClearMarkStartIfNeeded(tree, item);

      QTreeWidgetItem* parent = item->parent();
      if (parent)
        parent->removeChild(item);
      else
      {
        int index = tree->indexOfTopLevelItem(item);
        if (index >= 0)
          tree->takeTopLevelItem(index);
      }

      delete item;
      ih->data->node_count -= count;
      iupTreeDelFromCache(ih, item_id, count);
    }

    qtTreeRebuildEntireCache(ih);

    iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);
    return 1;
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", "1");

  QTreeWidgetItem* item = qtTreeFindNode(ih, id);
  if (item)
  {
    IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "NODEREMOVED_CB"));
    if (cb)
    {
      std::function<void(QTreeWidgetItem*)> call_rec = [&](QTreeWidgetItem* it) {
        int it_id = qtTreeFindNodeId(ih, it);
        if (it_id != -1)
        {
          for (int i = 0; i < it->childCount(); i++)
            call_rec(it->child(i));
          cb(ih, static_cast<char*>(ih->data->node_cache[it_id].userdata));
        }
      };
      call_rec(item);
    }

    int count = 1 + iupdrvTreeTotalChildCount(ih, reinterpret_cast<InodeHandle*>(item));

    QTreeWidgetItem* parent = item->parent();
    if (parent)
      parent->removeChild(item);
    else
    {
      int index = tree->indexOfTopLevelItem(item);
      if (index >= 0)
        tree->takeTopLevelItem(index);
    }

    delete item;
    ih->data->node_count -= count;
    iupTreeDelFromCache(ih, id, count);

    qtTreeRebuildEntireCache(ih);
  }

  iupAttribSet(ih, "_IUPTREE_IGNORE_SELECTION_CB", nullptr);

  return 1;
}

static int qtTreeSetExpandAllAttrib(Ihandle* ih, const char* value)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  bool expand = iupStrBoolean(value);

  if (expand)
    tree->expandAll();
  else
    tree->collapseAll();

  return 0;
}

/****************************************************************************
 * Callbacks
 ****************************************************************************/

static void qtTreeSelectionChanged(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QList<QTreeWidgetItem*> selected = tree->selectedItems();
  auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "SELECTION_CB"));

  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
  {
    auto* last = reinterpret_cast<QTreeWidgetItem*>(iupAttribGet(ih, "_IUPQT_TREE_LASTSEL"));
    QTreeWidgetItem* current = selected.count() > 0 ? selected.first() : nullptr;
    iupAttribSet(ih, "_IUPQT_TREE_LASTSEL", reinterpret_cast<char*>(current));
    if (current && !iupAttribGet(ih, "_IUPTREE_IGNORE_SELECTION_CB"))
      tree->setMarkStartNode(current);
    if (iupAttribGet(ih, "_IUPTREE_IGNORE_SELECTION_CB") || current == last)
      return;

    int last_id = qtTreeFindNodeId(ih, last);
    if (cb && last_id >= 0)
      cb(ih, last_id, 0);
    if (cb && current && iupObjectCheck(ih))
      cb(ih, qtTreeFindNodeId(ih, current), 1);
  }
  else
    iupTreeReportMarks(ih, !iupAttribGet(ih, "_IUPTREE_IGNORE_SELECTION_CB"));
}

static void qtTreeItemExpanded(Ihandle* ih, QTreeWidgetItem* item)
{
  int id = qtTreeFindNodeId(ih, item);

  qtTreeUpdateExpandImage(ih, item);

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "BRANCHOPEN_CB"));
  if (cb)
  {
    if (cb(ih, id) == IUP_IGNORE)
      item->setExpanded(false);
  }
}

static void qtTreeItemCollapsed(Ihandle* ih, QTreeWidgetItem* item)
{
  int id = qtTreeFindNodeId(ih, item);

  auto* def_image = static_cast<QPixmap*>(ih->data->def_image_collapsed);
  if (def_image)
    item->setIcon(0, QIcon(*def_image));

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "BRANCHCLOSE_CB"));
  if (cb)
  {
    if (cb(ih, id) == IUP_IGNORE)
      item->setExpanded(true);
  }
}

static void qtTreeItemChanged(Ihandle* ih, QTreeWidgetItem* item, int column)
{
  if (column != 0)
    return;

  if (ih->data->show_toggle)
  {
    Qt::CheckState state = item->checkState(0);
    QVariant last = item->data(0, Qt::UserRole + 3);
    if (last.isValid() && last.toInt() == static_cast<int>(state))
      return;
    item->setData(0, Qt::UserRole + 3, static_cast<int>(state));

    int id = qtTreeFindNodeId(ih, item);
    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "TOGGLEVALUE_CB"));
    if (cb)
    {
      int value = (state == Qt::Checked) ? 1 : (state == Qt::Unchecked ? 0 : -1);
      cb(ih, id, value);
    }

    if (iupAttribGetBoolean(ih, "MARKWHENTOGGLE"))
    {
      item->setSelected(state == Qt::Checked);
    }
  }
}


/****************************************************************************
 * Convert XY to Position - for drag-drop support
 ****************************************************************************/

static int qtTreeConvertXYToPos(Ihandle* ih, int x, int y)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QTreeWidgetItem* item = tree->itemAt(QPoint(x, y));

  if (item)
  {
    int id = qtTreeFindNodeId(ih, item);
    return id;
  }

  return -1;
}


/****************************************************************************
 * Map Method
 ****************************************************************************/

static int qtTreeMapMethod(Ihandle* ih)
{
  auto* tree = new IupQtTree(ih);

  ih->handle = reinterpret_cast<InativeHandle*>(tree);

  tree->setColumnCount(1);
  tree->setHeaderHidden(true);

  int indent = iupAttribGetInt(ih, "INDENTATION");
  if (indent > 0)
    tree->setIndentation(indent);
  else
    tree->setIndentation(20);

  tree->setUniformRowHeights(false);
  tree->setAnimated(true);

  {
    bool hl = iupAttribGetBoolean(ih, "HIDELINES");
    bool hb = iupAttribGetBoolean(ih, "HIDEBUTTONS");
    if (hl || hb)
    {
      auto* branch_style = new IupQtTreeBranchStyle(hl, hb);
      branch_style->setParent(tree);
      tree->setStyle(branch_style);
      iupAttribSet(ih, "_IUPQT_BRANCHSTYLE", reinterpret_cast<char*>(branch_style));
    }
  }

  if (ih->data->show_rename == ITREE_RENAME_YES)
    tree->setEditTriggers(QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);
  else if (ih->data->show_rename == ITREE_RENAME_KEY)
    tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
  else
    tree->setEditTriggers(QAbstractItemView::NoEditTriggers);

  auto* delegate = new IupQtTreeDelegate(ih, tree);
  tree->setItemDelegate(delegate);

  iupdrvTreeUpdateMarkMode(ih);

  if (IupGetCallback(ih, "TIPS_CB"))
    tree->viewport()->setAttribute(Qt::WA_AlwaysShowToolTips);

  iupqtAddToParent(ih);

  QObject::connect(tree, &QTreeWidget::itemSelectionChanged, [ih]() {
    qtTreeSelectionChanged(ih);
  });

  QObject::connect(tree, &QTreeWidget::itemExpanded, [ih](QTreeWidgetItem* item) {
    qtTreeItemExpanded(ih, item);
  });

  QObject::connect(tree, &QTreeWidget::itemCollapsed, [ih](QTreeWidgetItem* item) {
    qtTreeItemCollapsed(ih, item);
  });

  QObject::connect(tree, &QTreeWidget::itemChanged, [ih](QTreeWidgetItem* item, int column) {
    qtTreeItemChanged(ih, item, column);
  });

  if (iupAttribGetBoolean(ih, "ADDROOT"))
    iupdrvTreeAddNode(ih, -1, ITREE_BRANCH, "", 0);

  {
    char* img_name = iupAttribGetStr(ih, "IMAGELEAF");
    if (img_name && !iupStrEqualNoCase(img_name, "IMGLEAF"))
      ih->data->def_image_leaf = iupImageGetImage(img_name, ih, 0, nullptr);
    else
    {
      ih->data->def_image_leaf = qtTreeGetThemeIcon(ih, "text-x-generic", 16);
      if (ih->data->def_image_leaf)
        iupAttribSet(ih, "_IUPQT_THEMED_LEAF", static_cast<char*>(ih->data->def_image_leaf));
    }
  }

  {
    char* img_name = iupAttribGetStr(ih, "IMAGEBRANCHCOLLAPSED");
    if (img_name && !iupStrEqualNoCase(img_name, "IMGCOLLAPSED"))
      ih->data->def_image_collapsed = iupImageGetImage(img_name, ih, 0, nullptr);
    else
    {
      ih->data->def_image_collapsed = qtTreeGetThemeIcon(ih, "folder", 16);
      if (ih->data->def_image_collapsed)
        iupAttribSet(ih, "_IUPQT_THEMED_COLLAPSED", static_cast<char*>(ih->data->def_image_collapsed));
    }
  }

  {
    char* img_name = iupAttribGetStr(ih, "IMAGEBRANCHEXPANDED");
    if (img_name && !iupStrEqualNoCase(img_name, "IMGEXPANDED"))
      ih->data->def_image_expanded = iupImageGetImage(img_name, ih, 0, nullptr);
    else
    {
      ih->data->def_image_expanded = qtTreeGetThemeIcon(ih, "folder-open", 16);
      if (!ih->data->def_image_expanded)
        ih->data->def_image_expanded = qtTreeGetThemeIcon(ih, "folder", 16);
      if (ih->data->def_image_expanded)
        iupAttribSet(ih, "_IUPQT_THEMED_EXPANDED", static_cast<char*>(ih->data->def_image_expanded));
    }
  }

  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(qtTreeConvertXYToPos));

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  iupTreeReportMarks(ih, 0);

  return IUP_NOERROR;
}

static void qtTreeUnMapMethod(Ihandle* ih)
{
  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);

  if (tree)
  {
    auto* pixmap = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_THEMED_LEAF"));
    if (pixmap)
    {
      delete pixmap;
      iupAttribSet(ih, "_IUPQT_THEMED_LEAF", nullptr);
    }

    pixmap = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_THEMED_COLLAPSED"));
    if (pixmap)
    {
      delete pixmap;
      iupAttribSet(ih, "_IUPQT_THEMED_COLLAPSED", nullptr);
    }

    pixmap = reinterpret_cast<QPixmap*>(iupAttribGet(ih, "_IUPQT_THEMED_EXPANDED"));
    if (pixmap)
    {
      delete pixmap;
      iupAttribSet(ih, "_IUPQT_THEMED_EXPANDED", nullptr);
    }

    delete tree;
    ih->handle = nullptr;
  }

  ih->data->node_count = 0;
}

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTreeAddBorders(Ihandle* ih, int* w, int* h)
{
  int border = 2 * 2;
  int sb = iupdrvGetScrollbarSize();
  int indent_icon = 16 + 20;  /* expander branch + 1 indent step (Qt default) */
  (void)ih;
  *w += border + sb + indent_icon;
  *h += border;
}

extern "C" IUP_SDK_API void iupdrvTreeInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = qtTreeMapMethod;
  ic->UnMap = qtTreeUnMapMethod;

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", qtTreeGetBgColorAttrib, qtTreeSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, qtTreeSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "HLCOLOR", nullptr, qtTreeSetHlColorAttrib, IUPAF_SAMEASSYSTEM, "TXTHLCOLOR", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  /* IupTree Attributes - GENERAL */
  iupClassRegisterAttribute(ic, "SHOWRENAME", iupTreeGetShowRenameAttrib, qtTreeSetShowRenameAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "RENAME", nullptr, qtTreeSetRenameAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPITEM", nullptr, qtTreeSetTopItemAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", qtTreeGetCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ROOTCOUNT", qtTreeGetRootCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "EXPANDALL", nullptr, qtTreeSetExpandAllAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INDENTATION", qtTreeGetIndentationAttrib, qtTreeSetIndentationAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "SPACING", iupTreeGetSpacingAttrib, qtTreeSetSpacingAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "EMPTYAS3STATE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKWHENTOGGLE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INFOTIP", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);

  /* IupTree Attributes - IMAGES */
  iupClassRegisterAttribute(ic, "IMAGELEAF", nullptr, qtTreeSetImageLeafAttrib, IUPAF_SAMEASSYSTEM, "IMGLEAF", IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHCOLLAPSED", nullptr, qtTreeSetImageBranchCollapsedAttrib, IUPAF_SAMEASSYSTEM, "IMGCOLLAPSED", IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHEXPANDED", nullptr, qtTreeSetImageBranchExpandedAttrib, IUPAF_SAMEASSYSTEM, "IMGEXPANDED", IUPAF_IHANDLENAME | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  /* IupTree Attributes - NODES */
  iupClassRegisterAttributeId(ic, "STATE", qtTreeGetStateAttrib, qtTreeSetStateAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "DEPTH", qtTreeGetDepthAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "KIND", qtTreeGetKindAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PARENT", qtTreeGetParentAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "NEXT", qtTreeGetNextAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PREVIOUS", qtTreeGetPreviousAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "FIRST", qtTreeGetFirstAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "LAST", qtTreeGetLastAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "CHILDCOUNT", qtTreeGetChildCountAttrib, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TITLE", qtTreeGetTitleAttrib, qtTreeSetTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TITLEFONT", qtTreeGetTitleFontAttrib, qtTreeSetTitleFontAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "COLOR", qtTreeGetColorAttrib, qtTreeSetColorAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGE", nullptr, qtTreeSetImageAttrib, IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGEEXPANDED", nullptr, qtTreeSetImageExpandedAttrib, IUPAF_IHANDLENAME | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TOGGLEVALUE", qtTreeGetToggleValueAttrib, qtTreeSetToggleValueAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TOGGLEVISIBLE", qtTreeGetToggleVisibleAttrib, qtTreeSetToggleVisibleAttrib, IUPAF_NO_INHERIT);

  /* IupTree Attributes - MARKS */
  iupClassRegisterAttributeId(ic, "MARKED", qtTreeGetMarkedAttrib, qtTreeSetMarkedAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARK", nullptr, qtTreeSetMarkAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKSTART", nullptr, qtTreeSetMarkStartAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKEDNODES", qtTreeGetMarkedNodesAttrib, qtTreeSetMarkedNodesAttrib, nullptr, nullptr, IUPAF_NO_SAVE | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VALUE", qtTreeGetValueAttrib, qtTreeSetValueAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);

  /* IupTree Attributes - ACTION */
  iupClassRegisterAttribute(ic, "ADDROOT", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "DELNODE", nullptr, qtTreeSetDelNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "COPYNODE", nullptr, qtTreeSetCopyNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "MOVENODE", nullptr, qtTreeSetMoveNodeAttrib, IUPAF_NOT_MAPPED | IUPAF_WRITEONLY | IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "RUBBERBAND", nullptr, nullptr, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", qtTreeGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
}

extern "C" IUP_SDK_API InodeHandle* iupdrvTreeGetFocusNode(Ihandle* ih)
{
  if (!ih->handle)
    return nullptr;

  auto* tree = reinterpret_cast<IupQtTree*>(ih->handle);
  QTreeWidgetItem* item = tree->currentItem();

  return reinterpret_cast<InodeHandle*>(item);
}

extern "C" IUP_SDK_API void iupdrvTreeDragDropCopyNode(Ihandle* src, Ihandle* dst, InodeHandle* itemSrc, InodeHandle* itemDst)
{
  if (!src || !dst || !itemSrc || !itemDst)
    return;

  auto* src_item = reinterpret_cast<QTreeWidgetItem*>(itemSrc);
  auto* dst_item = reinterpret_cast<QTreeWidgetItem*>(itemDst);

  int old_count = dst->data->node_count;

  int id_dst = qtTreeFindNodeId(dst, dst_item);
  int id_new = id_dst + 1;

  int kind = qtTreeGetNodeKind(dst_item);

  QTreeWidgetItem* dst_parent;
  int dst_index;

  if (kind == ITREE_BRANCH && dst_item->isExpanded())
  {
    dst_parent = dst_item;
    dst_index = 0;
  }
  else
  {
    dst_parent = dst_item->parent();
    if (dst_parent)
      dst_index = dst_parent->indexOfChild(dst_item) + 1;
    else
    {
      auto* tree = reinterpret_cast<IupQtTree*>(dst->handle);
      dst_index = tree->indexOfTopLevelItem(dst_item) + 1;
    }

    if (kind == ITREE_BRANCH)
    {
      int child_count = iupdrvTreeTotalChildCount(dst, reinterpret_cast<InodeHandle*>(dst_item));
      id_new += child_count;
    }
  }

  QTreeWidgetItem* new_item = qtTreeDragDropCopyItem(src, dst, src_item, dst_parent, dst_index);
  qtTreeDragDropCopyChildren(src, dst, src_item, new_item);

  int count = dst->data->node_count - old_count;

  iupTreeCopyMoveCache(dst, id_dst, id_new, count, 1);
  qtTreeRebuildNodeCache(dst, id_new, new_item);
}
