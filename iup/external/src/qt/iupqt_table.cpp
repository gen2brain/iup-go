/** \file
 * \brief Table Control - Qt driver
 *
 * See Copyright Notice in "iup.h"
 */

#include <QTableWidget>
#include <QHeaderView>
#include <QTimer>
#include <QTableWidgetItem>
#include <QScrollBar>
#include <QApplication>
#include <QClipboard>
#include <QShowEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QStyleOptionFocusRect>
#include <QStyleOptionViewItem>
#include <QFontMetrics>
#include <QLineEdit>
#include <QMimeData>
#include <QDrag>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QMouseEvent>

#include <QItemSelectionModel>

#include <algorithm>
#include <vector>
#include <cstdio>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_image.h"
#include "iup_key.h"
#include "iup_table.h"
}

#include "iupqt_drv.h"


static void qtTableConfigureItem(Ihandle* ih, QTableWidgetItem* item, int lin, int col);
static void qtTableApplyCellColors(Ihandle* ih, QTableWidgetItem* item, int lin, int col);

/****************************************************************************
 * Table cell item with natural, numeric-aware sorting
 ****************************************************************************/

class IupQtTableItem : public QTableWidgetItem
{
public:
  bool operator<(const QTableWidgetItem& other) const override
  {
    return iupStrCompare(text().toUtf8().constData(), other.text().toUtf8().constData(), 0, 1) < 0;
  }
};

/****************************************************************************
 * Custom QLineEdit with fixed size hints
 ****************************************************************************/

class IupQtFixedLineEdit : public QLineEdit
{
private:
  QSize m_fixedSize;

public:
  IupQtFixedLineEdit(QWidget* parent = nullptr) : QLineEdit(parent), m_fixedSize(179, 29) {}

  void setFixedSizeHint(const QSize& size) { m_fixedSize = size; }

  QSize sizeHint() const override {
    return m_fixedSize;
  }

  QSize minimumSizeHint() const override {
    return m_fixedSize;
  }
};

/****************************************************************************
 * Virtual Mode Delegate
 ****************************************************************************/

class IupQtTableDelegate : public QStyledItemDelegate
{
private:
  Ihandle* ih;

public:
  explicit IupQtTableDelegate(Ihandle* ih_param, QObject* parent = nullptr)
    : QStyledItemDelegate(parent), ih(ih_param) {}

  QString displayText(const QVariant& value, const QLocale& locale) const override
  {
    (void)locale;

    char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
    if (!iupStrBoolean(virtualmode))
      return QStyledItemDelegate::displayText(value, locale);

    return value.toString();
  }

  /* colors are read live, so a change needs no re-baked QTableWidgetItem brushes */
  void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
  {
    QStyledItemDelegate::initStyleOption(option, index);

    int lin = index.row() + 1;
    int col = index.column() + 1;
    int cells_selected = iupTableCellsIsSelected(ih, lin, col);

    char* bgcolor = cells_selected ? iupTableCellsBgColor() : NULL;
    if (!bgcolor)
      bgcolor = iupTableGetCellBgColor(ih, lin, col);
    if (!bgcolor)
      bgcolor = iupTableGetAlternateColor(ih, lin);

    if (bgcolor && *bgcolor)
    {
      unsigned char r, g, b;
      if (iupStrToRGB(bgcolor, &r, &g, &b))
        option->backgroundBrush = QBrush(QColor(r, g, b));
    }

    char* fgcolor = cells_selected ? iupTableCellsFgColor() : NULL;
    if (!fgcolor)
      fgcolor = iupTableGetCellFgColor(ih, lin, col);

    if (fgcolor && *fgcolor)
    {
      unsigned char r, g, b;
      if (iupStrToRGB(fgcolor, &r, &g, &b))
        option->palette.setColor(QPalette::Text, QColor(r, g, b));
    }
  }

  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    bool hasFocus = (option.state & QStyle::State_HasFocus);

    QStyleOptionViewItem opt = option;
    opt.state &= ~QStyle::State_HasFocus;

    QStyledItemDelegate::paint(painter, opt, index);

    if (hasFocus && iupAttribGetBoolean(ih, "FOCUSFEEDBACK"))
    {
      QStyleOptionFocusRect focusOption;
      focusOption.rect = option.rect.adjusted(1, 1, -1, -1);
      focusOption.state = option.state | QStyle::State_KeyboardFocusChange;
      focusOption.backgroundColor = option.palette.color(QPalette::Highlight);

      QStyle* style = QApplication::style();
      style->drawPrimitive(QStyle::PE_FrameFocusRect, &focusOption, painter);

#ifdef __APPLE__
      QPen oldPen = painter->pen();
      painter->setPen(QPen(option.palette.color(QPalette::WindowText), 1, Qt::DotLine));
      painter->drawRect(focusOption.rect);
      painter->setPen(oldPen);
#endif
    }
  }

  QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    int lin = index.row() + 1;  /* 1-based */
    int col = index.column() + 1;  /* 1-based */

    auto editbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "EDITBEGIN_CB"));
    if (editbegin_cb)
    {
      int ret = editbegin_cb(ih, lin, col);
      if (ret == IUP_IGNORE)
        return nullptr;
    }

    auto* fixedLineEdit = new IupQtFixedLineEdit(parent);
    fixedLineEdit->setFrame(false);
    fixedLineEdit->setTextMargins(0, 0, 0, 0);
    fixedLineEdit->setContentsMargins(0, 0, 0, 0);

    fixedLineEdit->installEventFilter(const_cast<IupQtTableDelegate*>(this));
    fixedLineEdit->setProperty("iup_row", lin);
    fixedLineEdit->setProperty("iup_col", col);
    fixedLineEdit->setProperty("iup_fixed_lineedit_ptr", QVariant::fromValue(reinterpret_cast<void*>(fixedLineEdit)));

    Ihandle* table = ih;
    QObject::connect(fixedLineEdit, &QLineEdit::textEdited, fixedLineEdit, [table, lin, col, fixedLineEdit](const QString& text) {
      auto cb = reinterpret_cast<IFniis>(IupGetCallback(table, "EDITCHANGED_CB"));
      QVariant last = fixedLineEdit->property("iup_edit_text");
      if (!last.isValid())
      {
        const char* value = iupdrvTableGetCellValue(table, lin, col);
        last = QString::fromUtf8(value ? value : "");
      }

      if (cb && cb(table, lin, col, const_cast<char*>(text.toUtf8().constData())) == IUP_IGNORE)
      {
        QString old = last.toString();
        int pos = fixedLineEdit->cursorPosition();
        int added = static_cast<int>(text.length() - old.length());
        if (added > 0)
          pos -= added;
        fixedLineEdit->setText(old);
        fixedLineEdit->setCursorPosition(pos > 0 ? pos : 0);
        return;
      }

      fixedLineEdit->setProperty("iup_edit_text", text);
    });

    return fixedLineEdit;
  }

  void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const override
  {
    if (!editor)
      return;

    QRect editorRect = option.rect;

    auto* lineEdit = qobject_cast<QLineEdit*>(editor);
    if (lineEdit)
    {
      /* setTextMargins() calls updateGeometry(), so the fixed size has to come after it */
      lineEdit->setTextMargins(0, 0, 0, 0);
    }

    editor->setGeometry(editorRect);

    if (lineEdit)
    {
      QVariant ptrVariant = lineEdit->property("iup_fixed_lineedit_ptr");
      if (ptrVariant.isValid())
      {
        auto* fixedLineEdit = static_cast<IupQtFixedLineEdit*>(ptrVariant.value<void*>());
        if (fixedLineEdit)
        {
          fixedLineEdit->setFixedSizeHint(QSize(editorRect.width(), editorRect.height()));
        }
      }

      lineEdit->setFixedSize(editorRect.width(), editorRect.height());
    }
  }

protected:
  bool eventFilter(QObject* object, QEvent* event) override
  {
    if (event->type() == QEvent::KeyPress)
    {
      auto* keyEvent = static_cast<QKeyEvent*>(event);
      if (keyEvent->key() == Qt::Key_Escape)
      {
        QWidget* editor = qobject_cast<QWidget*>(object);
        if (editor)
        {
          int lin = editor->property("iup_row").toInt();
          int col = editor->property("iup_col").toInt();

          QVariant value = editor->property("text");
          QString current_text = value.toString();

          auto editend_cb = reinterpret_cast<IFniisi>(IupGetCallback(ih, "EDITEND_CB"));
          if (editend_cb)
          {
            editend_cb(ih, lin, col, const_cast<char*>(current_text.toUtf8().constData()), 0);  /* 0 = cancelled */
          }
        }
      }
    }
    return QStyledItemDelegate::eventFilter(object, event);
  }

public:
  void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
  {
    int lin = index.row() + 1;  /* 1-based */
    int col = index.column() + 1;  /* 1-based */

    QVariant value = editor->property("text");
    QString new_text = value.toString();

    auto editend_cb = reinterpret_cast<IFniisi>(IupGetCallback(ih, "EDITEND_CB"));
    if (editend_cb)
    {
      int ret = editend_cb(ih, lin, col, const_cast<char*>(new_text.toUtf8().constData()), 1);  /* 1 = accepted */
      if (ret == IUP_IGNORE)
        return;
    }

    QStyledItemDelegate::setModelData(editor, model, index);
  }
};

/****************************************************************************
 * Custom Table Widget
 ****************************************************************************/

static void qtTableSetFullIcon(QTableWidget* table, QTableWidgetItem* item, int row, QPixmap* pixmap)
{
  item->setIcon(QIcon(*pixmap));

  int img_w, img_h;
  iupqtPixmapGetSize(pixmap, &img_w, &img_h);

  QSize size = table->iconSize().expandedTo(QSize(img_w, img_h));
  if (size != table->iconSize())
    table->setIconSize(size);

  int height = img_h + 4;
  if (table->rowHeight(row) < height)
    table->setRowHeight(row, height);
}

static void qtTableApplyPending(Ihandle* ih);

static QTableWidget* qtTableGetWidget(Ihandle* ih)
{
  return reinterpret_cast<QTableWidget*>(ih->handle);
}

static int qtTableColWidthAttrib(Ihandle* ih, int col)
{
  char name[50];
  int w = 0;
  snprintf(name, sizeof(name), "RASTERWIDTH%d", col);
  char* ws = iupAttribGet(ih, name);
  if (!ws)
  {
    snprintf(name, sizeof(name), "WIDTH%d", col);
    ws = iupAttribGet(ih, name);
  }
  if (ws && iupStrToInt(ws, &w) && w > 0)
    return w;
  return 0;
}

/* a column whose width no longer matches the last fit was sized by the user or by WIDTHn */
static void qtTableAutoSizeColumns(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  QHeaderView* hHeader = table->horizontalHeader();
  for (int col = 1; col <= ih->data->num_col && col <= table->columnCount(); col++)
  {
    QHeaderView::ResizeMode mode = hHeader->sectionResizeMode(col - 1);
    if (mode == QHeaderView::Stretch || qtTableColWidthAttrib(ih, col) > 0)
      continue;
    if (mode == QHeaderView::Interactive && iupAttribGetId(ih, "_IUPQT_COLFIT", col) &&
        table->columnWidth(col - 1) != iupAttribGetIntId(ih, "_IUPQT_COLFIT", col))
      continue;
    table->resizeColumnToContents(col - 1);
    iupAttribSetIntId(ih, "_IUPQT_COLFIT", col, table->columnWidth(col - 1));
  }
}

static void qtTableQueueAutoSize(Ihandle* ih)
{
  if (!ih->handle || iupAttribGet(ih, "_IUPQT_AUTOSIZE_PENDING"))
    return;

  iupAttribSet(ih, "_IUPQT_AUTOSIZE_PENDING", "1");
  QTimer::singleShot(0, [ih]() {
    if (!iupObjectCheck(ih))
      return;
    iupAttribSet(ih, "_IUPQT_AUTOSIZE_PENDING", nullptr);
    qtTableAutoSizeColumns(ih);
  });
}

class IupQtTableWidget : public QTableWidget
{
private:
  Ihandle* ih;
  bool firstShow;
  bool click_ignored;
  QPoint press_pos;  /* drag hotspot, viewport-relative */

public:
  using QTableWidget::executeDelayedItemsLayout;

  explicit IupQtTableWidget(Ihandle* ih_param, QWidget* parent = nullptr)
    : QTableWidget(parent), ih(ih_param), firstShow(true), click_ignored(false)
  {
    /* signals stay blocked until the first focus, so populating cells fires no VALUECHANGED_CB */
    blockSignals(true);
    setupCallbacks();
  }

  void enableChangeNotifications()
  {
    firstShow = false;
    blockSignals(false);
  }

  void populateVirtualCells(int firstRow, int lastRow, int firstCol, int lastCol)
  {
    char* virtualmode = iupAttribGet(ih, "VIRTUALMODE");
    if (!iupStrBoolean(virtualmode))
      return;

    if (!IupGetCallback(ih, "VALUE_CB"))
      return;

    bool wasBlocked = signalsBlocked();
    blockSignals(true);
    bool modelBlocked = model()->blockSignals(true);
    int fillLastRow = -1, fillLastCol = -1;

    for (int row = firstRow; row <= lastRow && row < rowCount(); row++)
    {
      for (int col = firstCol; col <= lastCol && col < columnCount(); col++)
      {
        QTableWidgetItem* existingItem = item(row, col);
        if (!existingItem)
        {
          existingItem = new IupQtTableItem();
          setItem(row, col, existingItem);
        }

        char* value = iupTableGetCellValueCb(ih, row + 1, col + 1);
        if (value)
        {
          existingItem->setText(QString::fromUtf8(value));
        }
        else
        {
          existingItem->setText(QString());
        }

        if (ih->data->show_image)
        {
          char* image_name = iupTableGetCellImageCb(ih, row + 1, col + 1);
          if (image_name)
          {
            auto* pixImage = static_cast<QPixmap*>(iupImageGetImage(image_name, ih, 0, nullptr));
            if (pixImage)
            {
              if (ih->data->fit_image)
              {
                int charheight;
                iupdrvFontGetCharSize(ih, nullptr, &charheight);
                int available_height = charheight + 4;
                int img_h;
                iupqtPixmapGetSize(pixImage, nullptr, &img_h);
                if (img_h > available_height)
                {
                  QPixmap scaled = iupqtPixmapScaledToHeight(pixImage, available_height);
                  existingItem->setIcon(QIcon(scaled));
                }
                else
                  existingItem->setIcon(QIcon(*pixImage));
              }
              else
                qtTableSetFullIcon(this, existingItem, row, pixImage);
            }
            else
              existingItem->setIcon(QIcon());
          }
          else
            existingItem->setIcon(QIcon());
        }

        qtTableConfigureItem(ih, existingItem, row + 1, col + 1);
        fillLastRow = row;
        fillLastCol = col;
      }
    }

    model()->blockSignals(modelBlocked);
    blockSignals(wasBlocked);

    if (fillLastRow >= 0 && !modelBlocked)
      Q_EMIT model()->dataChanged(model()->index(firstRow, firstCol), model()->index(fillLastRow, fillLastCol));

    if (fillLastRow >= 0)
      qtTableQueueAutoSize(ih);
  }

  void updateVirtualCells()
  {
    QRect visibleRect = viewport()->rect();
    int firstRow = rowAt(visibleRect.top());
    int lastRow = rowAt(visibleRect.bottom());
    int firstCol = columnAt(visibleRect.left());
    int lastCol = columnAt(visibleRect.right());

    if (firstRow < 0) firstRow = 0;
    if (lastRow < 0) lastRow = rowCount() - 1;
    if (firstCol < 0) firstCol = 0;
    if (lastCol < 0) lastCol = columnCount() - 1;

    populateVirtualCells(firstRow, lastRow, firstCol, lastCol);
  }

  QSize sizeHint() const override
  {
    QFontMetrics fm(font());
    int charWidth = fm.horizontalAdvance('X');
    int charHeight = fm.height();

    int w = charWidth * 10;
    int h = charHeight * 3;

    return {w, h};
  }

  QSize minimumSizeHint() const override
  {
    QFontMetrics fm(font());
    int charWidth = fm.horizontalAdvance('X');
    int charHeight = fm.height();

    return {charWidth * 5, charHeight * 2};
  }

protected:
  void showEvent(QShowEvent* event) override
  {
    QTableWidget::showEvent(event);

    updateVirtualCells();
    schedulePending();
  }

  void focusInEvent(QFocusEvent* event) override
  {
    if (firstShow && signalsBlocked())
    {
      enableChangeNotifications();
    }
    QTableWidget::focusInEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    QTableWidget::focusOutEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void scrollContentsBy(int dx, int dy) override
  {
    QTableWidget::scrollContentsBy(dx, dy);
    updateVirtualCells();
  }

  void changeEvent(QEvent* event) override
  {
    QTableWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
      qtTableQueueAutoSize(ih);
  }

  void resizeEvent(QResizeEvent* event) override
  {
    QTableWidget::resizeEvent(event);
    updateVirtualCells();
    schedulePending();
  }

  void schedulePending()
  {
    if (iupAttribGet(ih, "_IUPQT_TABLE_SHOW") || iupAttribGet(ih, "_IUPQT_TABLE_ORIGIN"))
    {
      Ihandle* table_ih = ih;
      QTimer::singleShot(0, this, [table_ih]() { qtTableApplyPending(table_ih); });
    }
  }

  QColor rowFillerColor(int row)  /* 0-based */
  {
    if (selectionModel() && selectionModel()->isRowSelected(row, QModelIndex()))
      return palette().color(QPalette::Highlight);

    int lin = row + 1;
    char* bgcolor = iupAttribGetId2(ih, "BGCOLOR", lin, 0);
    if (!bgcolor)
      bgcolor = iupTableGetAlternateColor(ih, lin);
    if (!bgcolor)
      bgcolor = iupAttribGet(ih, "BGCOLOR");

    unsigned char r, g, b;
    if (bgcolor && *bgcolor && iupStrToRGB(bgcolor, &r, &g, &b))
      return {r, g, b};
    return palette().color(QPalette::Base);
  }

  void paintEvent(QPaintEvent* event) override
  {
    QTableWidget::paintEvent(event);

    int cols = columnCount(), rows = rowCount();
    if (cols == 0 || rows == 0)
      return;

    int rightEdge = columnViewportPosition(cols - 1) + columnWidth(cols - 1);
    int vw = viewport()->width(), vh = viewport()->height();
    if (rightEdge >= vw)
      return;

    QStyleOptionViewItem opt;
    opt.initFrom(this);
    int gridHint = style()->styleHint(QStyle::SH_Table_GridLineColor, &opt, this);
    QPen gridPen(QColor::fromRgba(static_cast<QRgb>(gridHint)), 1, gridStyle());

    int firstRow = rowAt(0);
    int lastRow = rowAt(vh - 1);
    if (firstRow < 0)
      firstRow = 0;
    if (lastRow < 0)
      lastRow = rows - 1;

    QPainter painter(viewport());
    for (int r = firstRow; r <= lastRow; r++)
    {
      int ry = rowViewportPosition(r), rh = rowHeight(r);
      if (ry + rh <= 0 || ry >= vh)
        continue;

      painter.fillRect(rightEdge, ry, vw - rightEdge, rh, rowFillerColor(r));
      if (showGrid())
      {
        painter.setPen(gridPen);
        painter.drawLine(rightEdge, ry + rh - 1, vw, ry + rh - 1);
      }
    }
  }

  /* Qt invalidates only the cell rects on selection change; repaint the filler too. */
  void selectionChanged(const QItemSelection& selected, const QItemSelection& deselected) override
  {
    QTableWidget::selectionChanged(selected, deselected);
    viewport()->update();
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (iupqtKeyPressEvent(this, event, ih))
    {
      event->accept();
      return;
    }

    if (iupTableCellsMode(ih))
    {
      if (event->modifiers() & Qt::ShiftModifier)
      {
        int dlin = 0, dcol = 0;
        switch (event->key())
        {
          case Qt::Key_Left:  dcol = -1; break;
          case Qt::Key_Right: dcol = 1; break;
          case Qt::Key_Up:    dlin = -1; break;
          case Qt::Key_Down:  dlin = 1; break;
        }
        if (dlin || dcol)
        {
          iupTableCellsExtendBy(ih, dlin, dcol);
          event->accept();
          return;
        }
      }
      else if (event->matches(QKeySequence::SelectAll))
      {
        iupTableCellsSelectAll(ih);
        event->accept();
        return;
      }
    }

    if (event->matches(QKeySequence::Copy))
    {
      copySelection();
      event->accept();
      return;
    }
    else if (event->matches(QKeySequence::Paste))
    {
      pasteToSelection();
      event->accept();
      return;
    }
    else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
    {
      QModelIndex index = currentIndex();
      if (index.isValid() && (model()->flags(index) & Qt::ItemIsEditable))
      {
        edit(index, QAbstractItemView::EditKeyPressed, event);
        event->accept();
        return;
      }
    }

    QTableWidget::keyPressEvent(event);
  }

  bool callClickCb(QMouseEvent* event, const QPoint& pos, int doubleclick)
  {
    auto cb = reinterpret_cast<IFniis>(IupGetCallback(ih, "CLICK_CB"));
    if (!cb)
      return false;

    QModelIndex index = indexAt(pos);
    if (!index.isValid())
      return false;

    int button = 0;
    if (event->button() == Qt::LeftButton)
      button = IUP_BUTTON1;
    else if (event->button() == Qt::MiddleButton)
      button = IUP_BUTTON2;
    else if (event->button() == Qt::RightButton)
      button = IUP_BUTTON3;
    else if (event->button() == Qt::XButton1)
      button = IUP_BUTTON4;
    else if (event->button() == Qt::XButton2)
      button = IUP_BUTTON5;

    char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
    iupqtButtonKeySetStatus(event->modifiers(), event->button(), button, status, doubleclick);
    int ret = cb(ih, index.row() + 1, index.column() + 1, status);
    if (!iupObjectCheck(ih))
    {
      event->accept();
      return true;
    }
    if (ret == IUP_CLOSE)
      IupExitLoop();
    else if (ret == IUP_IGNORE)
    {
      click_ignored = true;
      event->accept();
      return true;
    }
    return false;
  }

  void mousePressEvent(QMouseEvent* event) override
  {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPoint pos = event->position().toPoint();
#else
    QPoint pos = event->pos();
#endif

    if (event->button() == Qt::LeftButton)
      press_pos = pos;

    click_ignored = false;
    if (callClickCb(event, pos, 0))
      return;

    if (event->button() == Qt::LeftButton && iupTableCellsMode(ih))
    {
      QModelIndex index = indexAt(pos);
      if (index.isValid() && (event->modifiers() & Qt::ShiftModifier))
      {
        iupTableCellsExtendTo(ih, index.row() + 1, index.column() + 1);
        return;
      }
      QTableWidget::mousePressEvent(event);
      if (index.isValid())
        iupTableCellsCollapse(ih);
      return;
    }

    if (event->button() == Qt::RightButton)
      iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", "1");
    QTableWidget::mousePressEvent(event);
    iupAttribSet(ih, "_IUPTABLE_CELLS_KEEP", nullptr);

    if (event->button() == Qt::RightButton)
    {
      QModelIndex index = indexAt(pos);
      if (index.isValid())
      {
        auto rcb = reinterpret_cast<IFnii>(IupGetCallback(ih, "RIGHTCLICK_CB"));
        if (rcb)
          rcb(ih, index.row() + 1, index.column() + 1);
      }
    }
  }

  void mouseReleaseEvent(QMouseEvent* event) override
  {
    if (click_ignored)
    {
      event->accept();
      return;
    }
    QTableWidget::mouseReleaseEvent(event);
  }

  void mouseDoubleClickEvent(QMouseEvent* event) override
  {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPoint pos = event->position().toPoint();
#else
    QPoint pos = event->pos();
#endif

    click_ignored = false;
    if (callClickCb(event, pos, 1))
      return;

    QTableWidget::mouseDoubleClickEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override
  {
    if (click_ignored && event->buttons() != Qt::NoButton)
    {
      event->accept();
      return;
    }

    if ((event->buttons() & Qt::LeftButton) && iupTableCellsMode(ih))
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      QModelIndex index = indexAt(event->position().toPoint());
#else
      QModelIndex index = indexAt(event->pos());
#endif
      if (index.isValid())
        iupTableCellsExtendTo(ih, index.row() + 1, index.column() + 1);
      return;
    }

    QTableWidget::mouseMoveEvent(event);
  }

  void startDrag(Qt::DropActions /*supportedActions*/) override
  {
    int row = currentRow();
    if (row < 0)
      return;

    iupAttribSetInt(ih, "_IUPTABLE_DRAGITEM", row + 1);  /* 1-based for the drop side */

    auto* data = new QMimeData();
    data->setData("application/x-iup-table-row", QByteArray::number(row));

    auto* drag = new QDrag(this);
    drag->setMimeData(data);

    QRect rect = visualRect(model()->index(row, 0));
    rect.setRight(viewport()->rect().right());
    if (!rect.isEmpty())
    {
      drag->setPixmap(viewport()->grab(rect));
      drag->setHotSpot(press_pos - rect.topLeft());
    }

    drag->exec(Qt::MoveAction, Qt::MoveAction);

    iupAttribSet(ih, "_IUPTABLE_DRAGITEM", nullptr);
  }

  void dragEnterEvent(QDragEnterEvent* event) override
  {
    if (event->mimeData()->hasFormat("application/x-iup-table-row"))
      event->acceptProposedAction();
    else
      QTableWidget::dragEnterEvent(event);
  }

  void dragMoveEvent(QDragMoveEvent* event) override
  {
    if (event->mimeData()->hasFormat("application/x-iup-table-row"))
      event->acceptProposedAction();
    else
      QTableWidget::dragMoveEvent(event);
  }

  void dropEvent(QDropEvent* event) override
  {
    int drag_id = iupAttribGetInt(ih, "_IUPTABLE_DRAGITEM");  /* 1-based */
    if (drag_id < 1)
    {
      event->ignore();
      return;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QPoint drop_pos = event->position().toPoint();
#else
    QPoint drop_pos = event->pos();
#endif
    QModelIndex drop_index = indexAt(drop_pos);
    int drop_id;
    if (drop_index.isValid())
    {
      drop_id = drop_index.row() + 1;  /* 1-based */
      QRect rect = visualRect(drop_index);
      if (drop_pos.y() > rect.top() + rect.height() / 2)  /* lower half means insert after */
        drop_id++;
    }
    else
      drop_id = -1;

    int is_ctrl = 0;
    if (iupTableCallDragDropCb(ih, drag_id - 1, drop_id - 1, &is_ctrl) == IUP_CONTINUE &&
        !iupStrBoolean(iupAttribGet(ih, "VIRTUALMODE")))
    {
      int src = drag_id - 1;  /* 0-based */
      int ncol = columnCount();
      QList<QTableWidgetItem*> items;
      int dest, c;

      bool wasBlocked = signalsBlocked();
      blockSignals(true);

      for (c = 0; c < ncol; c++)
        items.append(takeItem(src, c));
      removeRow(src);

      if (drop_id < 1)
        dest = rowCount();
      else
        dest = (drop_id - 1 > src) ? drop_id - 2 : drop_id - 1;

      insertRow(dest);
      for (c = 0; c < ncol; c++)
        if (items[c])
          setItem(dest, c, items[c]);

      iupTableMoveLinAttribs(ih, src + 1, dest + 1);
      selectRow(dest);

      blockSignals(wasBlocked);
    }

    event->acceptProposedAction();
  }

  void copySelection()
  {
    QTableWidgetItem* item = currentItem();
    if (!item)
      return;

    QString text = item->text();
    QApplication::clipboard()->setText(text);
  }

  void pasteToSelection()
  {
    QTableWidgetItem* item = currentItem();
    if (!item)
      return;

    if (!(item->flags() & Qt::ItemIsEditable))
      return;

    QString text = QApplication::clipboard()->text();
    item->setText(text);
  }

private:
  void setupCallbacks()
  {
    connect(this, &QTableWidget::cellDoubleClicked, this, &IupQtTableWidget::onCellDoubleClicked);
    connect(this, &QTableWidget::currentCellChanged, this, &IupQtTableWidget::onCurrentCellChanged);
    connect(this, &QTableWidget::cellChanged, this, &IupQtTableWidget::onCellChanged);
    connect(this, &QTableWidget::itemSelectionChanged, this, &IupQtTableWidget::onSelectionChanged);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { iupTableNotifyScroll(ih); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { iupTableNotifyScroll(ih); });
  }

  void onSelectionChanged()
  {
    iupTableCallMultiSelectionCb(ih);
  }

  void onCellDoubleClicked(int row, int column)
  {
    (void)row;
    (void)column;
  }

  void onCurrentCellChanged(int currentRow, int currentColumn, int previousRow, int previousColumn)
  {
    (void)previousRow;
    (void)previousColumn;

    int lin = currentRow + 1;
    int col = currentColumn + 1;

    if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB"))
      return;

    iupTableCellsCollapse(ih);

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "ENTERITEM_CB"));
    if (cb)
    {
      cb(ih, lin, col);
    }
  }

  void onCellChanged(int row, int column)
  {
    int lin = row + 1;
    int col = column + 1;

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "VALUECHANGED_CB"));
    if (cb)
    {
      cb(ih, lin, col);
    }
  }
};

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static void qtTableReapplyAllColors(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  for (int row = 0; row < table->rowCount(); row++)
  {
    for (int col = 0; col < table->columnCount(); col++)
    {
      QTableWidgetItem* item = table->item(row, col);
      if (item)
      {
        qtTableApplyCellColors(ih, item, row + 1, col + 1);
      }
    }
  }
}

static Qt::Alignment qtTableGetColumnAlignment(Ihandle* ih, int col)
{
  char name[50];
  snprintf(name, sizeof(name), "ALIGNMENT%d", col);
  char* align_str = iupAttribGet(ih, name);

  if (!align_str)
    return Qt::AlignLeft | Qt::AlignVCenter;  /* Default */

  if (iupStrEqualNoCase(align_str, "ARIGHT") || iupStrEqualNoCase(align_str, "RIGHT"))
    return Qt::AlignRight | Qt::AlignVCenter;
  else if (iupStrEqualNoCase(align_str, "ACENTER") || iupStrEqualNoCase(align_str, "CENTER"))
    return Qt::AlignCenter;
  else
    return Qt::AlignLeft | Qt::AlignVCenter;
}

static int qtTableIsColumnEditable(Ihandle* ih, int col)
{
  char name[50];
  snprintf(name, sizeof(name), "EDITABLE%d", col);
  char* editable_str = iupAttribGet(ih, name);

  if (!editable_str)
    editable_str = iupAttribGet(ih, "EDITABLE");

  return iupStrBoolean(editable_str);
}

static void qtTableEnsureItem(QTableWidget* table, int row, int col)
{
  if (!table->item(row, col))
  {
    QTableWidgetItem* item = new IupQtTableItem();
    table->setItem(row, col, item);
  }
}

static void qtTableApplyCellColors(Ihandle* ih, QTableWidgetItem* item, int lin, int col)
{
  char* bgcolor = iupTableGetCellBgColor(ih, lin, col);

  if (!bgcolor)
    bgcolor = iupTableGetAlternateColor(ih, lin);

  if (bgcolor && *bgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(bgcolor, &r, &g, &b))
    {
      item->setBackground(QBrush(QColor(r, g, b)));
    }
  }
  else
  {
    item->setData(Qt::BackgroundRole, QVariant());
  }

  char* fgcolor = iupTableGetCellFgColor(ih, lin, col);

  if (fgcolor && *fgcolor)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(fgcolor, &r, &g, &b))
    {
      item->setForeground(QBrush(QColor(r, g, b)));
    }
  }
  else
  {
    item->setData(Qt::ForegroundRole, QVariant());
  }
}

static void qtTableApplyCellFont(Ihandle* ih, QTableWidgetItem* item, int lin, int col)
{
  char* font = iupAttribGetId2(ih, "FONT", lin, col);
  if (!font)
    font = iupAttribGetId2(ih, "FONT", 0, col);  /* Per-column */
  if (!font)
    font = iupAttribGetId2(ih, "FONT", lin, 0);  /* Per-row */

  if (font)
  {
    QFont* qfont = iupqtGetQFont(font);
    if (qfont)
    {
      item->setFont(*qfont);
    }
  }
}

static void qtTableConfigureItem(Ihandle* ih, QTableWidgetItem* item, int lin, int col)
{
  /* lin and col are 1-based IUP indices */
  if (!item)
    return;

  Qt::Alignment alignment = qtTableGetColumnAlignment(ih, col);
  item->setTextAlignment(alignment);

  int editable = qtTableIsColumnEditable(ih, col);
  Qt::ItemFlags flags = item->flags();

  if (editable)
    flags |= Qt::ItemIsEditable;
  else
    flags &= ~Qt::ItemIsEditable;

  item->setFlags(flags);

  qtTableApplyCellColors(ih, item, lin, col);
  qtTableApplyCellFont(ih, item, lin, col);
}

/****************************************************************************
 * Widget Lifecycle
 ****************************************************************************/

static void qtTableLayoutUpdateMethod(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  QWidget* parent = table->parentWidget();
  if (parent)
    iupqtSetPosSize(parent, table, ih->x, ih->y, ih->currentwidth, ih->currentheight);
}

static void qtTableSortRows(Ihandle* ih, QTableWidget* table, int col, int ascending)
{
  int num_lin = table->rowCount();
  int num_col = table->columnCount();
  int focus_lin = table->currentRow() + 1;
  int focus_col = table->currentColumn() + 1;
  int sel_count = 0;
  int* selected;
  char* ignore;

  if (num_lin < 2 || col < 1 || col > num_col)
    return;

  std::vector<QByteArray> keys(num_lin);
  std::vector<int> order(num_lin);
  for (int r = 0; r < num_lin; r++)
  {
    QTableWidgetItem* item = table->item(r, col - 1);
    keys[r] = item ? item->text().toUtf8() : QByteArray();
    order[r] = r + 1;
  }

  std::stable_sort(order.begin(), order.end(), [&keys, ascending](int a, int b) {
    int cmp = iupStrCompare(keys[a - 1].constData(), keys[b - 1].constData(), 0, 1);
    return ascending ? cmp < 0 : cmp > 0;
  });

  std::vector<int> new_pos(num_lin + 1);
  for (int i = 0; i < num_lin; i++)
    new_pos[order[i]] = i + 1;

  selected = iupdrvTableGetSelectedLins(ih, &sel_count);

  ignore = iupAttribGet(ih, "_IUPTABLE_IGNORE_SELECTION_CB");
  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", "1");

  std::vector<QTableWidgetItem*> items(static_cast<size_t>(num_lin) * num_col);
  for (int r = 0; r < num_lin; r++)
    for (int c = 0; c < num_col; c++)
      items[static_cast<size_t>(r) * num_col + c] = table->takeItem(r, c);

  for (int r = 0; r < num_lin; r++)
    for (int c = 0; c < num_col; c++)
    {
      QTableWidgetItem* item = items[static_cast<size_t>(order[r] - 1) * num_col + c];
      if (item)
        table->setItem(r, c, item);
    }

  iupTableSortLinAttribs(ih, order.data());

  if (focus_lin > 0 && focus_col > 0)
    table->selectionModel()->setCurrentIndex(table->model()->index(new_pos[focus_lin] - 1, focus_col - 1), QItemSelectionModel::NoUpdate);

  table->selectionModel()->clearSelection();
  for (int i = 0; i < sel_count; i++)
    iupdrvTableSelectLin(ih, new_pos[selected[i]], 1);

  iupAttribSet(ih, "_IUPTABLE_IGNORE_SELECTION_CB", ignore);

  if (selected)
    free(selected);
  table->viewport()->update();
}

static void qtTableMoveColumn(Ihandle* ih, int from_col, int to_col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int rows = table->rowCount();
  int cols = table->columnCount();
  int current_row = table->currentRow();
  int current_col = table->currentColumn();
  bool blocked = table->blockSignals(true);
  QList<QTableWidgetItem*> headers;
  QList<int> widths;

  for (int c = 0; c < cols; c++)
  {
    headers << table->takeHorizontalHeaderItem(c);
    widths << table->columnWidth(c);
  }

  for (int r = 0; r < rows; r++)
  {
    QList<QTableWidgetItem*> items;
    for (int c = 0; c < cols; c++)
      items << table->takeItem(r, c);
    for (int c = 0; c < cols; c++)
      table->setItem(r, iupTableMoveColPos(c + 1, from_col, to_col) - 1, items[c]);
  }

  for (int c = 0; c < cols; c++)
  {
    int n = iupTableMoveColPos(c + 1, from_col, to_col) - 1;
    table->setHorizontalHeaderItem(n, headers[c]);
    table->setColumnWidth(n, widths[c]);
  }

  if (current_row >= 0 && current_col >= 0)
    table->setCurrentCell(current_row, iupTableMoveColPos(current_col + 1, from_col, to_col) - 1, QItemSelectionModel::NoUpdate);

  table->blockSignals(blocked);

  iupTableMoveColAttribs(ih, from_col, to_col);

  int sort_col = iupAttribGetInt(ih, "_QT_SORT_COLUMN");
  if (sort_col > 0)
  {
    sort_col = iupTableMoveColPos(sort_col, from_col, to_col);
    iupAttribSetInt(ih, "_QT_SORT_COLUMN", sort_col);
    table->horizontalHeader()->setSortIndicator(sort_col - 1, iupAttribGetInt(ih, "_QT_SORT_ASCENDING") ? Qt::AscendingOrder : Qt::DescendingOrder);
  }

  if (iupAttribGetBoolean(ih, "VIRTUALMODE"))
    iupdrvTableRedraw(ih);
  else
    table->viewport()->update();
}

static int qtTableMapMethod(Ihandle* ih)
{
  if (!ih->parent)
    return IUP_ERROR;

  int num_col = ih->data->num_col;
  int num_lin = ih->data->num_lin;

  auto* table = new IupQtTableWidget(ih, nullptr);

  auto* delegate = new IupQtTableDelegate(ih, table);
  table->setItemDelegate(delegate);

  table->setRowCount(num_lin);
  table->setColumnCount(num_col);

  table->setShowGrid(iupAttribGetBoolean(ih, "SHOWGRID"));
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::SingleSelection);

  table->setEditTriggers(QAbstractItemView::DoubleClicked |
                         QAbstractItemView::EditKeyPressed |
                         QAbstractItemView::AnyKeyPressed);

  QHeaderView* hHeader = table->horizontalHeader();

  if (ih->data->sortable)
  {
    /* SORT_CB can veto, so rows are sorted here and not by the widget */
    table->setSortingEnabled(false);
    hHeader->setSectionsClickable(true);
    hHeader->setSortIndicatorShown(true);

    QObject::connect(hHeader, &QHeaderView::sectionClicked, [ih, hHeader, table](int logicalIndex) {
      int prev_col = iupAttribGetInt(ih, "_QT_SORT_COLUMN");
      int prev_ascending = iupAttribGetInt(ih, "_QT_SORT_ASCENDING");
      int ascending = (prev_col == (logicalIndex + 1)) ? !prev_ascending : 1;

      IFni sort_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SORT_CB"));
      if (sort_cb && sort_cb(ih, logicalIndex + 1) == IUP_IGNORE)
      {
        /* QHeaderView flips its own indicator before emitting this, so put it back */
        hHeader->setSortIndicator(prev_col - 1, prev_ascending ? Qt::AscendingOrder : Qt::DescendingOrder);
        return;
      }

      iupAttribSetInt(ih, "_QT_SORT_COLUMN", logicalIndex + 1);
      iupAttribSetInt(ih, "_QT_SORT_ASCENDING", ascending);
      hHeader->setSortIndicator(logicalIndex, ascending ? Qt::AscendingOrder : Qt::DescendingOrder);

      if (!iupAttribGetBoolean(ih, "VIRTUALMODE"))
        qtTableSortRows(ih, table, logicalIndex + 1, ascending);
    });
  }
  else
  {
    table->setSortingEnabled(false);
    hHeader->setSectionsClickable(false);
  }

  hHeader->setSectionsMovable(ih->data->allow_reorder);

  QObject::connect(hHeader, &QHeaderView::sectionMoved, [ih, hHeader](int logicalIndex, int oldVisualIndex, int newVisualIndex) {
    (void)logicalIndex;
    bool blocked = hHeader->blockSignals(true);
    hHeader->moveSection(newVisualIndex, oldVisualIndex);
    hHeader->blockSignals(blocked);

    auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "REORDER_CB"));
    int ret = cb ? cb(ih, oldVisualIndex + 1, newVisualIndex + 1) : IUP_DEFAULT;
    if (ret != IUP_IGNORE)
      qtTableMoveColumn(ih, oldVisualIndex + 1, newVisualIndex + 1);
    if (ret == IUP_CLOSE)
      IupExitLoop();
  });

  bool last_col_has_width = qtTableColWidthAttrib(ih, num_col) > 0;

  {
    int header_height = hHeader->sizeHint().height();
    if (header_height > 0)
      hHeader->setFixedHeight(header_height);
  }

  bool stretch_last = (ih->data->stretch_last && !last_col_has_width);
  hHeader->setStretchLastSection(false);

  for (int col = 1; col <= num_col; col++)
  {
    int qt_col = col - 1;
    int width = qtTableColWidthAttrib(ih, col);

    if (width > 0)
    {
      table->setColumnWidth(qt_col, width);

      if (ih->data->user_resize)
        hHeader->setSectionResizeMode(qt_col, QHeaderView::Interactive);
      else
        hHeader->setSectionResizeMode(qt_col, QHeaderView::Fixed);
    }
    else if (col == num_col && stretch_last)
    {
      hHeader->setSectionResizeMode(qt_col, QHeaderView::Stretch);
    }
    else if (ih->data->user_resize)
    {
      hHeader->setSectionResizeMode(qt_col, QHeaderView::Interactive);
    }
    else
    {
      hHeader->setSectionResizeMode(qt_col, QHeaderView::Fixed);
    }
  }
  qtTableQueueAutoSize(ih);

  char* sel_mode = iupAttribGetStr(ih, "SELECTIONMODE");
  if (sel_mode)
  {
    if (iupStrEqualNoCase(sel_mode, "MULTIPLE") || iupStrEqualNoCase(sel_mode, "EXTENDED"))
    {
      /* Qt has one ExtendedSelection for both MULTIPLE and EXTENDED */
      table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    }
    else if (iupStrEqualNoCase(sel_mode, "NONE") || iupStrEqualNoCase(sel_mode, "CELLS"))
    {
      table->setSelectionMode(QAbstractItemView::NoSelection);
    }
  }

  QHeaderView* vHeader = table->verticalHeader();
  vHeader->setVisible(false);

  QFontMetrics fm(table->font());
  int margin = table->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, table);
  int row_height = fm.height() + 2 * margin;
  vHeader->setDefaultSectionSize(row_height);

  table->clearSelection();
  table->setCurrentCell(-1, -1);

  if (ih->data->show_dragdrop)
  {
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setDragEnabled(true);
    table->setAcceptDrops(true);
    table->setDragDropMode(QAbstractItemView::DragDrop);
    table->setDropIndicatorShown(true);
    table->setDefaultDropAction(Qt::MoveAction);
  }

  ih->handle = reinterpret_cast<InativeHandle*>(table);

  iupqtAddToParent(ih);

  return IUP_NOERROR;
}

static void qtTableUnMapMethod(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (table)
  {
    delete table;
    ih->handle = nullptr;
  }

  iupdrvBaseUnMapMethod(ih);
}

/****************************************************************************
 * Driver Functions - Table Structure
 ****************************************************************************/

static int qtTableFollowPos(int cur, int pos, int delta, int count)
{
  if (cur <= 0)
    return cur;
  if (cur >= pos && !(delta < 0 && cur == pos))
    cur += delta;
  if (cur > count)
    cur = count;
  return cur;
}

struct IqtTableFollow
{
  int focus_lin = 0, focus_col = 0;
  int* selected = nullptr;
  int sel_count = 0;
};

static void qtTableFollowBegin(Ihandle* ih, QTableWidget* table, IqtTableFollow* follow)
{
  follow->focus_lin = table->currentRow() + 1;
  follow->focus_col = table->currentColumn() + 1;
  follow->selected = iupdrvTableGetSelectedLins(ih, &follow->sel_count);
}

static void qtTableFollowEnd(Ihandle* ih, QTableWidget* table, IqtTableFollow* follow, int lin_pos, int lin_delta, int col_pos, int col_delta)
{
  int lin = qtTableFollowPos(follow->focus_lin, lin_pos, lin_delta, table->rowCount());
  int col = qtTableFollowPos(follow->focus_col, col_pos, col_delta, table->columnCount());
  int new_count = 0, cur_count = 0;
  int* current;

  if (lin > 0 && col > 0 && (table->currentRow() != lin - 1 || table->currentColumn() != col - 1))
    table->selectionModel()->setCurrentIndex(table->model()->index(lin - 1, col - 1), QItemSelectionModel::NoUpdate);

  for (int i = 0; i < follow->sel_count; i++)
  {
    int l = follow->selected[i];
    if (lin_delta < 0 && l == lin_pos)
      continue;
    if (l >= lin_pos)
      l += lin_delta;
    if (l <= table->rowCount())
      follow->selected[new_count++] = l;
  }

  current = iupdrvTableGetSelectedLins(ih, &cur_count);
  if (cur_count != new_count || (new_count && memcmp(current, follow->selected, new_count * sizeof(int)) != 0))
  {
    table->selectionModel()->clearSelection();
    for (int i = 0; i < new_count; i++)
      iupdrvTableSelectLin(ih, follow->selected[i], 1);
  }

  if (current)
    free(current);
  if (follow->selected)
    free(follow->selected);
}

IUP_SDK_API void iupdrvTableSetNumCol(Ihandle* ih, int num_col)
{
  if (num_col < 0)
    num_col = 0;

  ih->data->num_col = num_col;

  if (ih->handle)
  {
    QTableWidget* table = qtTableGetWidget(ih);
    IqtTableFollow follow;
    qtTableFollowBegin(ih, table, &follow);
    table->setColumnCount(num_col);
    qtTableFollowEnd(ih, table, &follow, ih->data->num_lin + 1, 0, num_col + 1, 0);
  }
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableSetNumLin(Ihandle* ih, int num_lin)
{
  if (num_lin < 0)
    num_lin = 0;

  ih->data->num_lin = num_lin;

  if (ih->handle)
  {
    QTableWidget* table = qtTableGetWidget(ih);
    IqtTableFollow follow;
    qtTableFollowBegin(ih, table, &follow);
    table->setRowCount(num_lin);
    qtTableFollowEnd(ih, table, &follow, num_lin + 1, 0, ih->data->num_col + 1, 0);
  }
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableAddCol(Ihandle* ih, int pos)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  /* pos is 1-based, 0 means append */
  if (pos == 0)
    pos = ih->data->num_col + 1;

  if (pos < 1 || pos > ih->data->num_col + 1)
    return;

  IqtTableFollow follow;
  qtTableFollowBegin(ih, table, &follow);
  table->insertColumn(pos - 1);
  ih->data->num_col++;
  qtTableFollowEnd(ih, table, &follow, ih->data->num_lin + 1, 0, pos, 1);
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableDelCol(Ihandle* ih, int pos)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  if (pos < 1 || pos > ih->data->num_col)
    return;

  IqtTableFollow follow;
  qtTableFollowBegin(ih, table, &follow);
  table->removeColumn(pos - 1);
  ih->data->num_col--;
  qtTableFollowEnd(ih, table, &follow, ih->data->num_lin + 1, 0, pos, -1);
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableAddLin(Ihandle* ih, int pos)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  /* pos is 1-based, 0 means append */
  if (pos == 0)
    pos = ih->data->num_lin + 1;

  if (pos < 1 || pos > ih->data->num_lin + 1)
    return;

  IqtTableFollow follow;
  qtTableFollowBegin(ih, table, &follow);
  table->insertRow(pos - 1);
  ih->data->num_lin++;
  qtTableFollowEnd(ih, table, &follow, pos, 1, ih->data->num_col + 1, 0);
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableDelLin(Ihandle* ih, int pos)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  if (pos < 1 || pos > ih->data->num_lin)
    return;

  IqtTableFollow follow;
  qtTableFollowBegin(ih, table, &follow);
  table->removeRow(pos - 1);
  ih->data->num_lin--;
  qtTableFollowEnd(ih, table, &follow, pos, -1, ih->data->num_col + 1, 0);
  qtTableQueueAutoSize(ih);
}

/****************************************************************************
 * Driver Functions - Cell Operations
 ****************************************************************************/

IUP_SDK_API void iupdrvTableSetCellValue(Ihandle* ih, int lin, int col, const char* value)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_row = lin - 1;
  int qt_col = col - 1;

  if (qt_row < 0 || qt_row >= table->rowCount() ||
      qt_col < 0 || qt_col >= table->columnCount())
    return;

  qtTableEnsureItem(table, qt_row, qt_col);

  QTableWidgetItem* item = table->item(qt_row, qt_col);
  if (item)
  {
    /* VALUECHANGED_CB must fire only for interactive changes */
    bool wasBlocked = table->signalsBlocked();
    table->blockSignals(true);

    qtTableConfigureItem(ih, item, lin, col);

    item->setText(value ? QString::fromUtf8(value) : QString());

    table->blockSignals(wasBlocked);
  }
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API char* iupdrvTableGetCellValue(Ihandle* ih, int lin, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return nullptr;

  int qt_row = lin - 1;
  int qt_col = col - 1;

  if (qt_row < 0 || qt_row >= table->rowCount() ||
      qt_col < 0 || qt_col >= table->columnCount())
    return nullptr;

  QTableWidgetItem* item = table->item(qt_row, qt_col);
  if (!item)
    return nullptr;

  QString text = item->text();
  if (text.isEmpty())
    return nullptr;

  return iupStrReturnStr(text.toUtf8().constData());
}

IUP_SDK_API void iupdrvTableSetCellImage(Ihandle* ih, int lin, int col, const char* image)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_row = lin - 1;
  int qt_col = col - 1;

  if (qt_row < 0 || qt_row >= table->rowCount() ||
      qt_col < 0 || qt_col >= table->columnCount())
    return;

  qtTableEnsureItem(table, qt_row, qt_col);
  QTableWidgetItem* item = table->item(qt_row, qt_col);
  if (!item)
    return;

  if (image)
  {
    auto* pixImage = static_cast<QPixmap*>(iupImageGetImage(image, ih, 0, nullptr));
    if (pixImage)
    {
      if (ih->data->fit_image)
      {
        int charheight;
        iupdrvFontGetCharSize(ih, nullptr, &charheight);
        int available_height = charheight + 4;
        int img_h;
        iupqtPixmapGetSize(pixImage, nullptr, &img_h);
        if (img_h > available_height)
        {
          QPixmap scaled = iupqtPixmapScaledToHeight(pixImage, available_height);
          item->setIcon(QIcon(scaled));
        }
        else
          item->setIcon(QIcon(*pixImage));
      }
      else
        qtTableSetFullIcon(table, item, qt_row, pixImage);
    }
    else
      item->setIcon(QIcon());
  }
  else
    item->setIcon(QIcon());
  qtTableQueueAutoSize(ih);
}

/****************************************************************************
 * Driver Functions - Column Operations
 ****************************************************************************/

IUP_SDK_API void iupdrvTableSetColTitle(Ihandle* ih, int col, const char* title)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_col = col - 1;

  if (qt_col < 0 || qt_col >= table->columnCount())
    return;

  auto* headerItem = new QTableWidgetItem(title ? QString::fromUtf8(title) : QString());
  table->setHorizontalHeaderItem(qt_col, headerItem);
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API char* iupdrvTableGetColTitle(Ihandle* ih, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return nullptr;

  int qt_col = col - 1;

  if (qt_col < 0 || qt_col >= table->columnCount())
    return nullptr;

  QTableWidgetItem* headerItem = table->horizontalHeaderItem(qt_col);
  if (!headerItem)
    return nullptr;

  QString text = headerItem->text();
  if (text.isEmpty())
    return nullptr;

  return iupStrReturnStr(text.toUtf8().constData());
}

IUP_SDK_API void iupdrvTableSetSortSign(Ihandle* ih, int col, int sign)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  QHeaderView* hHeader = table->horizontalHeader();

  if (sign == 0)
  {
    iupAttribSetInt(ih, "_QT_SORT_COLUMN", 0);
    hHeader->setSortIndicatorShown(false);
    return;
  }

  iupAttribSetInt(ih, "_QT_SORT_COLUMN", col);
  iupAttribSetInt(ih, "_QT_SORT_ASCENDING", sign > 0);

  hHeader->setSortIndicatorShown(true);
  hHeader->setSortIndicator(col - 1, sign > 0 ? Qt::AscendingOrder : Qt::DescendingOrder);
}

IUP_SDK_API int iupdrvTableGetSortSign(Ihandle* ih, int col)
{
  if (iupAttribGetInt(ih, "_QT_SORT_COLUMN") != col)
    return 0;

  return iupAttribGetInt(ih, "_QT_SORT_ASCENDING") ? 1 : -1;
}

IUP_SDK_API void iupdrvTableSetColWidth(Ihandle* ih, int col, int width)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_col = col - 1;

  if (qt_col < 0 || qt_col >= table->columnCount())
    return;

  QHeaderView* hHeader = table->horizontalHeader();

  table->setColumnWidth(qt_col, width);

  if (ih->data->user_resize)
  {
    hHeader->setSectionResizeMode(qt_col, QHeaderView::Interactive);
  }
  else
  {
    hHeader->setSectionResizeMode(qt_col, QHeaderView::Fixed);
  }
}

IUP_SDK_API int iupdrvTableGetColWidth(Ihandle* ih, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return 0;

  int qt_col = col - 1;

  if (qt_col < 0 || qt_col >= table->columnCount())
    return 0;

  return table->columnWidth(qt_col);
}

/****************************************************************************
 * Driver Functions - Navigation and Display
 ****************************************************************************/

IUP_SDK_API void iupdrvTableSetFocusCell(Ihandle* ih, int lin, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_row = lin - 1;
  int qt_col = col - 1;

  if (qt_row >= 0 && qt_row < table->rowCount() &&
      qt_col >= 0 && qt_col < table->columnCount())
  {
    if (iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "NONE"))
      table->setCurrentCell(qt_row, qt_col, QItemSelectionModel::NoUpdate);
    else
      table->setCurrentCell(qt_row, qt_col, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    table->scrollTo(table->model()->index(qt_row, qt_col));
  }
}

IUP_SDK_API void iupdrvTableGetFocusCell(Ihandle* ih, int* lin, int* col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
  {
    *lin = 0;
    *col = 0;
    return;
  }

  *lin = table->currentRow() + 1;
  *col = table->currentColumn() + 1;
}

IUP_SDK_API int iupdrvTableIsLinSelected(Ihandle* ih, int lin)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table || !table->selectionModel())
    return 0;

  if (lin < 1 || lin > table->rowCount())
    return 0;

  return table->selectionModel()->isRowSelected(lin - 1, QModelIndex()) ? 1 : 0;
}

IUP_SDK_API void iupdrvTableSelectLin(Ihandle* ih, int lin, int select)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table || !table->selectionModel())
    return;

  if (lin < 1 || lin > table->rowCount() || table->columnCount() == 0)
    return;

  QModelIndex first = table->model()->index(lin - 1, 0);
  QModelIndex last = table->model()->index(lin - 1, table->columnCount() - 1);

  QItemSelectionModel::SelectionFlags mode = QItemSelectionModel::Deselect;
  if (select)
    mode = iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTIONMODE"), "SINGLE") ? QItemSelectionModel::ClearAndSelect : QItemSelectionModel::Select;
  table->selectionModel()->select(QItemSelection(first, last), mode | QItemSelectionModel::Rows);
}

IUP_SDK_API int* iupdrvTableGetSelectedLins(Ihandle* ih, int* count)
{
  QTableWidget* table = qtTableGetWidget(ih);
  *count = 0;

  if (!table || !table->selectionModel())
    return nullptr;

  QModelIndexList rows = table->selectionModel()->selectedRows();
  if (rows.isEmpty())
    return nullptr;

  QList<int> lins;
  for (const QModelIndex& index : rows)
    lins.append(index.row() + 1);

  std::sort(lins.begin(), lins.end());

  int* result = static_cast<int*>(malloc(sizeof(int) * lins.size()));
  for (int i = 0; i < lins.size(); i++)
    result[i] = lins[i];

  *count = static_cast<int>(lins.size());
  return result;
}

static void qtTableApplyShow(Ihandle* ih, int lin, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int qt_row = lin - 1;
  int qt_col = col - 1;

  if (qt_row >= 0 && qt_row < table->rowCount() &&
      qt_col >= 0 && qt_col < table->columnCount())
  {
    static_cast<IupQtTableWidget*>(table)->executeDelayedItemsLayout();
    qtTableEnsureItem(table, qt_row, qt_col);
    QTableWidgetItem* item = table->item(qt_row, qt_col);
    if (item)
    {
      table->scrollToItem(item);
    }
  }
}

IUP_SDK_API void iupdrvTableGetOrigin(Ihandle* ih, int* lin, int* col)
{
  QTableWidget* table = qtTableGetWidget(ih);

  *lin = 0;
  *col = 0;
  if (!table || table->rowCount() == 0 || table->columnCount() == 0)
    return;

  int row = table->rowAt(0);
  int column = table->columnAt(0);
  *lin = row >= 0 ? row + 1 : 0;
  *col = column >= 0 ? column + 1 : 0;
}

static void qtTableScrollToSection(QAbstractItemView::ScrollMode mode, QHeaderView* header, QScrollBar* bar, int section)
{
  if (mode == QAbstractItemView::ScrollPerItem)
    bar->setValue(header->visualIndex(section));
  else
    bar->setValue(header->sectionPosition(section));
}

static void qtTableApplyOrigin(Ihandle* ih, int lin, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  static_cast<IupQtTableWidget*>(table)->executeDelayedItemsLayout();
  if (lin > 0 && lin <= table->rowCount())
    qtTableScrollToSection(table->verticalScrollMode(), table->verticalHeader(), table->verticalScrollBar(), lin - 1);
  if (col > 0 && col <= table->columnCount())
    qtTableScrollToSection(table->horizontalScrollMode(), table->horizontalHeader(), table->horizontalScrollBar(), col - 1);
}

static int qtTableLaidOut(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  return table && table->isVisible() && table->viewport()->height() > 0;
}

static void qtTableDropPending(Ihandle* ih)
{
  iupAttribSet(ih, "_IUPQT_TABLE_SHOW", nullptr);
  iupAttribSet(ih, "_IUPQT_TABLE_ORIGIN", nullptr);
  iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", nullptr);
}

static void qtTableMarkPending(Ihandle* ih)
{
  if (iupAttribGet(ih, "_IUPTABLE_IGNORE_SCROLL"))
    iupAttribSet(ih, "_IUPTABLE_SCROLL_PENDING", "1");
}

IUP_SDK_API void iupdrvTableScrollToCell(Ihandle* ih, int lin, int col)
{
  if (!qtTableLaidOut(ih))
  {
    iupAttribSetStrf(ih, "_IUPQT_TABLE_SHOW", "%d:%d", lin, col);
    qtTableMarkPending(ih);
    return;
  }
  qtTableDropPending(ih);
  qtTableApplyShow(ih, lin, col);
}

IUP_SDK_API void iupdrvTableSetOrigin(Ihandle* ih, int lin, int col)
{
  if (!qtTableLaidOut(ih))
  {
    int old_lin = 0, old_col = 0;
    iupStrToIntInt(iupAttribGet(ih, "_IUPQT_TABLE_ORIGIN"), &old_lin, &old_col, ':');
    iupAttribSetStrf(ih, "_IUPQT_TABLE_ORIGIN", "%d:%d", lin ? lin : old_lin, col ? col : old_col);
    qtTableMarkPending(ih);
    return;
  }
  qtTableDropPending(ih);
  qtTableApplyOrigin(ih, lin, col);
}

static void qtTableApplyPending(Ihandle* ih)
{
  int lin, col;

  if (!iupObjectCheck(ih) || !qtTableLaidOut(ih))
    return;

  if (iupStrToIntInt(iupAttribGet(ih, "_IUPQT_TABLE_SHOW"), &lin, &col, ':') == 2)
    qtTableApplyShow(ih, lin, col);
  if (iupStrToIntInt(iupAttribGet(ih, "_IUPQT_TABLE_ORIGIN"), &lin, &col, ':') == 2)
    qtTableApplyOrigin(ih, lin, col);
  iupAttribSet(ih, "_IUPQT_TABLE_SHOW", nullptr);
  iupAttribSet(ih, "_IUPQT_TABLE_ORIGIN", nullptr);

  if (iupAttribGet(ih, "_IUPTABLE_SCROLL_PENDING"))
    iupTableScrollDone(ih);
}

IUP_SDK_API void iupdrvTableRedraw(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (table)
  {
    if (iupStrBoolean(iupAttribGet(ih, "VIRTUALMODE")))
      static_cast<IupQtTableWidget*>(table)->updateVirtualCells();
    else
      qtTableReapplyAllColors(ih);

    table->viewport()->update();
  }
}

IUP_SDK_API void iupdrvTableUpdateCellStyle(Ihandle* ih, int lin, int col)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (!table)
    return;

  int firstRow = lin > 0 ? lin - 1 : 0;
  int lastRow = lin > 0 ? lin - 1 : table->rowCount() - 1;
  int firstCol = col > 0 ? col - 1 : 0;
  int lastCol = col > 0 ? col - 1 : table->columnCount() - 1;

  bool wasBlocked = table->blockSignals(true);
  bool modelBlocked = table->model()->blockSignals(true);

  for (int row = firstRow; row <= lastRow && row < table->rowCount(); row++)
  {
    for (int c = firstCol; c <= lastCol && c < table->columnCount(); c++)
    {
      QTableWidgetItem* item = table->item(row, c);
      if (item)
        qtTableConfigureItem(ih, item, row + 1, c + 1);
    }
  }

  table->model()->blockSignals(modelBlocked);

  if (!modelBlocked && lastRow >= firstRow && lastCol >= firstCol && lastRow < table->rowCount() && lastCol < table->columnCount())
    Q_EMIT table->model()->dataChanged(table->model()->index(firstRow, firstCol), table->model()->index(lastRow, lastCol));

  table->blockSignals(wasBlocked);

  table->viewport()->update();
  qtTableQueueAutoSize(ih);
}

IUP_SDK_API void iupdrvTableSetShowGrid(Ihandle* ih, int show)
{
  QTableWidget* table = qtTableGetWidget(ih);
  if (table)
  {
    table->setShowGrid(show != 0);
  }
}

/****************************************************************************
 * Attribute Handlers
 ****************************************************************************/

static int qtTableSetSortableAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->sortable = 1;
  else
    ih->data->sortable = 0;

  if (ih->handle)
  {
    QTableWidget* table = qtTableGetWidget(ih);
    if (table)
    {
      QHeaderView* hHeader = table->horizontalHeader();

      table->setSortingEnabled(false);
      hHeader->setSectionsClickable(ih->data->sortable ? true : false);
      hHeader->setSortIndicatorShown(ih->data->sortable ? true : false);

      if (!ih->data->sortable)
      {
        iupAttribSet(ih, "_QT_SORT_COLUMN", nullptr);
        iupAttribSet(ih, "_QT_SORT_ASCENDING", nullptr);
        hHeader->setSortIndicator(-1, Qt::AscendingOrder);
      }
    }
  }
  return 0; /* do not store in hash table */
}

static int qtTableSetAllowReorderAttrib(Ihandle* ih, const char* value)
{
  if (iupStrBoolean(value))
    ih->data->allow_reorder = 1;
  else
    ih->data->allow_reorder = 0;

  if (ih->handle)
  {
    QTableWidget* table = qtTableGetWidget(ih);
    QHeaderView* hHeader = table->horizontalHeader();
    if (hHeader)
      hHeader->setSectionsMovable(ih->data->allow_reorder);
  }
  return 0; /* do not store in hash table */
}

static int qtTableSetUserResizeAttrib(Ihandle* ih, const char* value)
{
  QTableWidget* table = qtTableGetWidget(ih);

  if (iupStrBoolean(value))
    ih->data->user_resize = 1;
  else
    ih->data->user_resize = 0;

  if (!table)
    return 0;

  bool last_col_has_width = qtTableColWidthAttrib(ih, ih->data->num_col) > 0;
  bool stretch_last = (ih->data->stretch_last && !last_col_has_width);

  QHeaderView* hHeader = table->horizontalHeader();

  for (int col = 0; col < ih->data->num_col; col++)
  {
    if (ih->data->user_resize)
    {
      hHeader->setSectionResizeMode(col, QHeaderView::Interactive);
    }
    else if (col == ih->data->num_col - 1 && stretch_last)
    {
      hHeader->setSectionResizeMode(col, QHeaderView::Stretch);
    }
    else
    {
      hHeader->setSectionResizeMode(col, QHeaderView::Fixed);
    }
  }
  qtTableQueueAutoSize(ih);

  return 0; /* do not store in hash table */
}

/****************************************************************************
 * Class Registration
 ****************************************************************************/

extern "C" {

static int qt_table_row_height = -1;
static int qt_table_header_height = -1;

static void qtTableMeasureRowMetrics(Ihandle* ih)
{
  if (qt_table_row_height >= 0)
    return;

  auto* temp_table = new QTableWidget(1, 1);
  temp_table->setItem(0, 0, new QTableWidgetItem("WWWWWWWWWW"));

  QFontMetrics fm(temp_table->font());
  int margin = temp_table->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, temp_table);
  int calculated_height = fm.height() + 2 * margin;

  temp_table->verticalHeader()->setDefaultSectionSize(calculated_height);
  qt_table_row_height = calculated_height;

  qt_table_header_height = temp_table->horizontalHeader()->sizeHint().height();
  if (qt_table_header_height <= 0)
    qt_table_header_height = calculated_height;

  delete temp_table;

  (void)ih;
}

IUP_SDK_API int iupdrvTableGetRowHeight(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);

  if (table && table->rowCount() > 0)
  {
    int row_height = table->rowHeight(0);
    if (row_height > 0)
      return row_height;
  }

  qtTableMeasureRowMetrics(ih);
  return qt_table_row_height;
}

IUP_SDK_API int iupdrvTableGetHeaderHeight(Ihandle* ih)
{
  QTableWidget* table = qtTableGetWidget(ih);

  if (table)
  {
    QHeaderView* header = table->horizontalHeader();
    int height = header->sizeHint().height();
    if (height > 0)
      return height;
  }

  qtTableMeasureRowMetrics(ih);
  return qt_table_header_height;
}

IUP_SDK_API void iupdrvTableAddBorders(Ihandle* ih, int* w, int* h)
{
  QTableWidget* table = qtTableGetWidget(ih);

  int frame_width = 2;  /* Default */
  if (table)
    frame_width = table->frameWidth();

  int sb_size = iupdrvGetScrollbarSize();

  *w += sb_size + 2 * frame_width;

  *h += 2 * frame_width;

  int visiblecolumns = iupAttribGetInt(ih, "VISIBLECOLUMNS");
  if (visiblecolumns > 0 && ih->data->num_col > visiblecolumns)
    *h += sb_size;
}

IUP_SDK_API void iupdrvTableInitClass(Iclass* ic)
{
  ic->Map = qtTableMapMethod;
  ic->UnMap = qtTableUnMapMethod;
  ic->LayoutUpdate = qtTableLayoutUpdateMethod;

  iupClassRegisterReplaceAttribFunc(ic, "SORTABLE", nullptr, qtTableSetSortableAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "ALLOWREORDER", nullptr, qtTableSetAllowReorderAttrib);
  iupClassRegisterReplaceAttribFunc(ic, "USERRESIZE", nullptr, qtTableSetUserResizeAttrib);
}

} /* extern "C" */
