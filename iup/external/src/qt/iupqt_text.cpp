/** \file
 * \brief Text Control - Qt Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <QLineEdit>
#include <QTextEdit>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextCharFormat>
#include <QTextOption>
#include <QScrollBar>
#include <QDoubleSpinBox>
#include <QWidget>
#include <QWheelEvent>
#include <QString>
#include <QFont>
#include <QColor>
#include <QUrl>
#include <QFrame>
#include <QTextList>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QStyleOptionSpinBox>
#include <QApplication>
#include <QClipboard>

#include <cstdlib>
#include <cstdio>
#include <cstring>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_mask.h"
#include "iup_drvfont.h"
#include "iup_array.h"
#include "iup_text.h"
#include "iup_key.h"
}

#include "iupqt_drv.h"


/****************************************************************************
 * Custom Widgets with Event Handling
 ****************************************************************************/

static int qtTextKeyPress(Ihandle* ih, QKeyEvent* evt);
static void qtTextArbitrateHistory(Ihandle* ih, int redo);
static int qtTextArbitrateClipboard(Ihandle* ih, int cut);
static int qtTextOverwriteKey(Ihandle* ih, QKeyEvent* evt);

static bool qtTextWheelEvent(Ihandle* ih, QWheelEvent* event)
{
  if (!ih)
    return false;

  auto cb = reinterpret_cast<IFnfiis>(IupGetCallback(ih, "WHEEL_CB"));
  if (!cb || event->angleDelta().y() == 0)
    return false;

  int x = static_cast<int>(event->position().x());
  int y = static_cast<int>(event->position().y());

  char status[IUPKEY_STATUS_SIZE] = IUPKEY_STATUS_INIT;
  iupqtButtonKeySetStatus(event->modifiers(), event->buttons(), 0, status, 0);
  event->accept();
  if (cb(ih, event->angleDelta().y() / 120.0f, x, y, status) == IUP_CLOSE)
    IupExitLoop();
  return true;
}

class IupQtLineEdit : public QLineEdit
{
private:
  Ihandle* ih;
  bool overwrite_mode;

public:
  explicit IupQtLineEdit(Ihandle* ihandle) : QLineEdit(), ih(ihandle), overwrite_mode(false)
  {
    setAcceptDrops(true);
    iupqtUpdatePlaceholderColor(this);
  }

  void setIupOverwriteMode(bool mode) { overwrite_mode = mode; }
  bool isIupOverwriteMode() const { return overwrite_mode; }

  QSize sizeHint() const override
  {
    QFontMetrics fm(font());
    int h = fm.height() + 2;
    int w = fm.horizontalAdvance('X');
    return {w, h};
  }

protected:
  void changeEvent(QEvent* event) override
  {
    QLineEdit::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
      iupqtUpdatePlaceholderColor(this);
  }

  void wheelEvent(QWheelEvent* event) override
  {
    if (!qtTextWheelEvent(ih, event))
      QLineEdit::wheelEvent(event);
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (event->key() == Qt::Key_Insert && event->modifiers() == Qt::NoModifier)
    {
      overwrite_mode = !overwrite_mode;
      event->accept();
      return;
    }

    if (qtTextKeyPress(ih, event))
    {
      event->accept();
      return;
    }

    if (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo))
    {
      int redo = event->matches(QKeySequence::Redo);
      QLineEdit::keyPressEvent(event);
      qtTextArbitrateHistory(ih, redo);
      return;
    }

    if ((event->matches(QKeySequence::Paste) || event->matches(QKeySequence::Cut)) &&
        !qtTextArbitrateClipboard(ih, event->matches(QKeySequence::Cut)))
    {
      if (event->matches(QKeySequence::Cut))
        copy();

      event->accept();
      return;
    }

    if (qtTextOverwriteKey(ih, event))
    {
      int pos = cursorPosition();
      QString current = text();
      current.remove(pos, 1);
      setText(current);
      setCursorPosition(pos);
    }

    QLineEdit::keyPressEvent(event);
  }

  void focusInEvent(QFocusEvent* event) override
  {
    QLineEdit::focusInEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    QLineEdit::focusOutEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }
};

class IupQtSpinBox : public QSpinBox
{
public:
  Ihandle* ih;
  bool spinauto;

  explicit IupQtSpinBox(Ihandle* ihandle) : QSpinBox(), ih(ihandle), spinauto(true) {}

  QLineEdit* edit() const { return lineEdit(); }

  void setDisplayText(const QString& text)
  {
    lineEdit()->setText(text);
  }

  QString displayText() const
  {
    return lineEdit()->text();
  }

protected:
  QString textFromValue(int value) const override
  {
    if (!spinauto)
    {
      return lineEdit()->text();
    }
    return QSpinBox::textFromValue(value);
  }

  int valueFromText(const QString& text) const override
  {
    if (!spinauto)
      return this->value();
    return QSpinBox::valueFromText(text);
  }

  QValidator::State validate(QString& input, int& pos) const override
  {
    if (!spinauto)
      return QValidator::Acceptable;
    return QSpinBox::validate(input, pos);
  }

  void wheelEvent(QWheelEvent* event) override
  {
    if (!qtTextWheelEvent(ih, event))
      QSpinBox::wheelEvent(event);
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (ih && qtTextKeyPress(ih, event))
    {
      event->accept();
      return;
    }
    QSpinBox::keyPressEvent(event);
  }

  void focusInEvent(QFocusEvent* event) override
  {
    QSpinBox::focusInEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    QSpinBox::focusOutEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }
};

static QLineEdit* qtTextGetLineEdit(Ihandle* ih)
{
  auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  return spin ? spin->edit() : reinterpret_cast<QLineEdit*>(ih->handle);
}

#define IUPQT_TEXT_MARGIN 4

class IupQtTextEdit : public QTextEdit
{
private:
  Ihandle* ih;
  bool overwrite_mode;

public:
  explicit IupQtTextEdit(Ihandle* ihandle) : QTextEdit(), ih(ihandle), overwrite_mode(false)
  {
    setAcceptDrops(true);
    setMouseTracking(true);
  }

  void setIupOverwriteMode(bool mode) { overwrite_mode = mode; }
  bool isIupOverwriteMode() const { return overwrite_mode; }

  /* the document margin scrolls with the text, the viewport margins frame it */
  void setIupMargins(int horiz, int vert)
  {
    document()->setDocumentMargin(0);
    setViewportMargins(horiz, vert, horiz, vert);
  }

protected:
  void wheelEvent(QWheelEvent* event) override
  {
    if (!qtTextWheelEvent(ih, event))
      QTextEdit::wheelEvent(event);
  }

  void keyPressEvent(QKeyEvent* event) override
  {
    if (event->key() == Qt::Key_Insert && event->modifiers() == Qt::NoModifier)
    {
      overwrite_mode = !overwrite_mode;
      setOverwriteCursor(overwrite_mode);
      event->accept();
      return;
    }

    if (qtTextKeyPress(ih, event))
    {
      event->accept();
      return;
    }

    if (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo))
    {
      int redo = event->matches(QKeySequence::Redo);
      QTextEdit::keyPressEvent(event);
      qtTextArbitrateHistory(ih, redo);
      return;
    }

    if ((event->matches(QKeySequence::Paste) || event->matches(QKeySequence::Cut)) &&
        !qtTextArbitrateClipboard(ih, event->matches(QKeySequence::Cut)))
    {
      if (event->matches(QKeySequence::Cut))
        copy();

      event->accept();
      return;
    }

    if (qtTextOverwriteKey(ih, event))
    {
      QTextCursor cursor = textCursor();
      cursor.deleteChar();
      setTextCursor(cursor);
    }

    QTextEdit::keyPressEvent(event);
  }

  void focusInEvent(QFocusEvent* event) override
  {
    QTextEdit::focusInEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void focusOutEvent(QFocusEvent* event) override
  {
    QTextEdit::focusOutEvent(event);
    iupqtFocusInOutEvent(this, event, ih);
  }

  void mouseReleaseEvent(QMouseEvent* event) override
  {
    if (event->button() == Qt::LeftButton)
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
      QString url = anchorAt(event->position().toPoint());
#else
      QString url = anchorAt(event->pos());
#endif
      if (!url.isEmpty())
      {
        QByteArray urlBytes = url.toUtf8();
        IFns cb = reinterpret_cast<IFns>(IupGetCallback(ih, "LINK_CB"));
        if (cb)
        {
          int ret = cb(ih, const_cast<char*>(urlBytes.constData()));
          if (ret == IUP_CLOSE)
            IupExitLoop();
          else if (ret == IUP_DEFAULT)
            iupTextOpenLink(ih, urlBytes.constData());
        }
        else
          iupTextOpenLink(ih, urlBytes.constData());
      }
    }

    QTextEdit::mouseReleaseEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override
  {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QString url = anchorAt(event->position().toPoint());
#else
    QString url = anchorAt(event->pos());
#endif

    if (!url.isEmpty())
      viewport()->setCursor(Qt::PointingHandCursor);
    else
      viewport()->setCursor(Qt::IBeamCursor);

    QTextEdit::mouseMoveEvent(event);
  }

  void setOverwriteCursor(bool overwrite)
  {
    (void)overwrite;
  }
};

/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static int iupqt_entry_border_x = -1;
static int iupqt_entry_border_y = -1;
static int iupqt_multiline_border_x = -1;
static int iupqt_multiline_border_y = -1;

static void iupqtTextMeasureEntryBorders()
{
  if (iupqt_entry_border_x < 0)
  {
    auto* temp_entry = new QLineEdit();
    temp_entry->setFrame(true);

    int probe = 1000;
    temp_entry->resize(probe, temp_entry->sizeHint().height());

    QStyleOptionFrame opt;
    opt.initFrom(temp_entry);
    opt.rect = temp_entry->rect();
    opt.lineWidth = temp_entry->style()->pixelMetric(QStyle::PM_DefaultFrameWidth, &opt, temp_entry);
    opt.midLineWidth = 0;
    opt.state |= QStyle::State_Sunken;
    opt.features = QStyleOptionFrame::None;

    QRect content = temp_entry->style()->subElementRect(QStyle::SE_LineEditContents, &opt, temp_entry);
    content = content.marginsRemoved(temp_entry->textMargins());

    /* QLineEdit draws text inset by horizontalMargin (2px) on each side of the contents rect */
    iupqt_entry_border_x = probe - content.width() + 2 * 2;
    iupqt_entry_border_y = temp_entry->sizeHint().height() - QFontMetrics(temp_entry->font()).height();

    if (iupqt_entry_border_x < 6) iupqt_entry_border_x = 6;
    if (iupqt_entry_border_y < 6) iupqt_entry_border_y = 6;

    delete temp_entry;
  }
}

static void iupqtTextMeasureMultilineBorders()
{
  if (iupqt_multiline_border_x < 0)
  {
    auto* temp_text = new QTextEdit();
    temp_text->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    temp_text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    temp_text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    int frame_width = temp_text->frameWidth();

    iupqt_multiline_border_x = 2 * frame_width;
    iupqt_multiline_border_y = 2 * frame_width;

    delete temp_text;
  }
}

extern "C" IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
  static int spin_extra_width = -1;

  (void)ih;
  (void)h;

  if (spin_extra_width < 0)
  {
    auto* temp_spin = new QSpinBox();
    int probe = 1000;

    QStyleOptionSpinBox opt;
    opt.initFrom(temp_spin);
    opt.rect = QRect(0, 0, probe, temp_spin->sizeHint().height());
    opt.subControls = QStyle::SC_SpinBoxFrame | QStyle::SC_SpinBoxEditField | QStyle::SC_SpinBoxUp | QStyle::SC_SpinBoxDown;
    opt.frame = true;
    opt.buttonSymbols = temp_spin->buttonSymbols();
    opt.stepEnabled = QAbstractSpinBox::StepUpEnabled | QAbstractSpinBox::StepDownEnabled;

    QRect edit = temp_spin->style()->subControlRect(QStyle::CC_SpinBox, &opt, QStyle::SC_SpinBoxEditField, temp_spin);

    iupqtTextMeasureEntryBorders();
    spin_extra_width = (probe - edit.width() + 2 * 2) - iupqt_entry_border_x;
    if (spin_extra_width < 0)
      spin_extra_width = 0;

    delete temp_spin;
  }

  *w += spin_extra_width;
}

extern "C" IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h)
{
  if (iupAttribGetBoolean(ih, "_IUP_MULTILINE_TEXT"))
  {
    iupqtTextMeasureMultilineBorders();
    (*w) += iupqt_multiline_border_x;
    (*h) += iupqt_multiline_border_y;

    if (!ih->data->horiz_padding && !ih->data->vert_padding)
    {
      (*w) += 2 * IUPQT_TEXT_MARGIN;
      (*h) += 2 * IUPQT_TEXT_MARGIN;
    }
  }
  else
  {
    iupqtTextMeasureEntryBorders();
    (*w) += iupqt_entry_border_x;
    (*h) += iupqt_entry_border_y;
  }
}

extern "C" IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
  (void)ih;
  (void)w;
  (void)h;
}

static QString qtTextGetString(Ihandle* ih)
{
  if (ih->data->is_multiline)
    return reinterpret_cast<IupQtTextEdit*>(ih->handle)->document()->toPlainText();
  return qtTextGetLineEdit(ih)->text();
}

static void qtTextLinColToUnit(Ihandle* ih, int lin, int col, int* pos)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextDocument* doc = text->document();

    lin--; /* IUP starts at 1 */
    col--;

    QTextBlock block = doc->findBlockByNumber(lin);
    if (block.isValid())
    {
      col = iupqtStrCharToUnit(block.text(), col);
      int blockLen = block.length() - 1;
      if (col > blockLen)
        col = blockLen;
      if (col < 0)
        col = 0;
      *pos = block.position() + col;
    }
    else
      *pos = 0;
  }
  else
    *pos = iupqtStrCharToUnit(qtTextGetLineEdit(ih)->text(), col - 1); /* single line, position is column */
}

static void qtTextUnitToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextDocument* doc = text->document();
    QTextBlock block = doc->findBlock(pos);

    if (block.isValid())
    {
      *lin = block.blockNumber() + 1; /* IUP starts at 1 */
      *col = iupqtStrUnitToChar(block.text(), pos - block.position()) + 1;
    }
    else
    {
      *lin = 1;
      *col = 1;
    }
  }
  else
  {
    *lin = 1;
    *col = iupqtStrUnitToChar(qtTextGetLineEdit(ih)->text(), pos) + 1;
  }
}

extern "C" IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
  qtTextLinColToUnit(ih, lin, col, pos);
  *pos = iupqtStrUnitToChar(qtTextGetString(ih), *pos);
}

extern "C" IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
  qtTextUnitToLinCol(ih, iupqtStrCharToUnit(qtTextGetString(ih), pos), lin, col);
}

/****************************************************************************
 * Callbacks
 ****************************************************************************/

static void qtTextValueChanged(Ihandle* ih)
{
  if (ih->data->disable_callbacks)
    return;

  IFn cb = static_cast<IFn>(IupGetCallback(ih, "VALUECHANGED_CB"));
  if (cb)
    cb(ih);
}

static int qtTextGetCaretChar(Ihandle* ih)
{
  int pos;
  if (ih->data->is_multiline)
    pos = reinterpret_cast<IupQtTextEdit*>(ih->handle)->textCursor().position();
  else
    pos = qtTextGetLineEdit(ih)->cursorPosition();
  return iupqtStrUnitToChar(qtTextGetString(ih), pos);
}

static void qtTextCallCaretCb(Ihandle* ih)
{
  auto cb = reinterpret_cast<IFniii>(IupGetCallback(ih, "CARET_CB"));
  int pos = qtTextGetCaretChar(ih);
  if (pos == ih->data->last_caret_pos)
    return;
  ih->data->last_caret_pos = pos;
  if (cb)
  {
    int lin, col;
    iupdrvTextConvertPosToLinCol(ih, pos, &lin, &col);
    cb(ih, lin, col, pos);
  }
}

static void qtTextCursorPositionChanged(Ihandle* ih)
{
  if (!ih->handle)
    return;

  if (ih->data->disable_callbacks)
  {
    ih->data->last_caret_pos = qtTextGetCaretChar(ih);
    return;
  }

  QMetaObject::invokeMethod(reinterpret_cast<QWidget*>(ih->handle), [ih]() {
    if (iupObjectCheck(ih) && !ih->data->disable_callbacks)
      qtTextCallCaretCb(ih);
  }, Qt::QueuedConnection);
}

namespace {
struct QtTextSilent
{
  Ihandle* ih;
  int saved;
  explicit QtTextSilent(Ihandle* h) : ih(h), saved(h->data->disable_callbacks) { ih->data->disable_callbacks = 1; }
  ~QtTextSilent() { ih->data->disable_callbacks = saved; }
};
}

static void qtTextGetEditRange(Ihandle* ih, int* start, int* end)
{
  QString text = qtTextGetString(ih);
  if (ih->data->is_multiline)
  {
    QTextCursor cursor = (reinterpret_cast<IupQtTextEdit*>(ih->handle))->textCursor();
    *start = cursor.selectionStart();
    *end = cursor.selectionEnd();
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    *start = edit->hasSelectedText() ? edit->selectionStart() : edit->cursorPosition();
    *end = edit->hasSelectedText() ? *start + static_cast<int>(edit->selectedText().length()) : *start;
  }
  *start = iupqtStrUnitToChar(text, *start);
  *end = iupqtStrUnitToChar(text, *end);
}

/* the history is applied first, then validated as a whole value and undone again when refused */
static void qtTextArbitrateHistory(Ihandle* ih, int redo)
{
  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  QString value;

  if (!cb && !ih->data->mask)
    return;

  if (ih->data->is_multiline)
    value = (reinterpret_cast<IupQtTextEdit*>(ih->handle))->toPlainText();
  else
    value = (qtTextGetLineEdit(ih))->text();

  if (iupEditCheckNewValue(ih, cb, value.toUtf8().constData(), ih->data->mask, 0, 1))
    return;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* edit = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    if (redo) edit->undo(); else edit->redo();
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    if (redo) edit->undo(); else edit->redo();
  }

  ih->data->disable_callbacks = 0;
}

/* the clipboard text is known before it is applied, so it is validated like a typed key;
   a refused cut still copies, only the removal is dropped */
static int qtTextArbitrateClipboard(Ihandle* ih, int cut)
{
  auto cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  int start, end, ret;

  if (!cb && !ih->data->mask && !ih->data->nc)
    return 1;

  qtTextGetEditRange(ih, &start, &end);

  if (cut)
  {
    if (start == end)
      return 1;

    ret = iupEditCallActionCb(ih, cb, nullptr, start, end, ih->data->mask, ih->data->nc, 0, 1);
  }
  else
  {
    QString clip = QApplication::clipboard()->text();

    if (clip.isEmpty())
      return 1;

    ret = iupEditCallActionCb(ih, cb, clip.toUtf8().constData(), start, end, ih->data->mask, ih->data->nc, 0, 1);
  }

  return ret != 0;
}

static int qtTextOverwriteKey(Ihandle* ih, QKeyEvent* evt)
{
  QString text = evt->text();
  if (text.isEmpty() || !text.at(0).isPrint())
    return 0;

  if (ih->data->is_multiline)
  {
    auto* edit = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = edit->textCursor();
    return edit->isIupOverwriteMode() && !cursor.hasSelection() && !cursor.atBlockEnd();
  }

  if (iupAttribGet(ih, "_IUPQT_SPINBOX"))
    return 0;

  auto* edit = reinterpret_cast<IupQtLineEdit*>(ih->handle);
  return edit->isIupOverwriteMode() && !edit->hasSelectedText() && edit->cursorPosition() < edit->text().length();
}

static void qtTextInsertKey(Ihandle* ih, const QString& text, int start, int end)
{
  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* edit = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = edit->textCursor();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    cursor.insertText(text);
    edit->setTextCursor(cursor);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    QString current = edit->text();
    current.replace(start, end - start, text);
    edit->setText(current);
    edit->setCursorPosition(start + text.length());
  }

  ih->data->disable_callbacks = 0;
}

static int qtTextKeyPress(Ihandle* ih, QKeyEvent* evt)
{
  IFnis cb;
  QString text;
  int start, end, ret;

  if (iupqtKeyPressEvent(reinterpret_cast<QWidget*>(ih->handle), evt, ih))
    return 1;

  cb = reinterpret_cast<IFnis>(IupGetCallback(ih, "ACTION"));
  if (!cb && !ih->data->mask && !ih->data->nc)
    return 0;

  qtTextGetEditRange(ih, &start, &end);

  if ((evt->key() == Qt::Key_Backspace || evt->key() == Qt::Key_Delete) && !(evt->modifiers() & (Qt::ControlModifier | Qt::AltModifier)))
  {
    int remove_dir = evt->key() == Qt::Key_Delete ? 1 : -1;
    QString value = qtTextGetString(ih);
    int len = iupqtStrUnitToChar(value, static_cast<int>(value.length()));
    if (start == end && ((remove_dir == -1 && start == 0) || (remove_dir == 1 && start >= len)))
      return 0;
    ret = iupEditCallActionCb(ih, cb, nullptr, start, end, ih->data->mask, ih->data->nc, remove_dir, 1);
    return ret == 0;
  }

  text = evt->text();
  if (text.isEmpty() || !text.at(0).isPrint() || text.at(0).unicode() < 32)
    return 0;

  if (qtTextOverwriteKey(ih, evt))
    end = start + 1;

  ret = iupEditCallActionCb(ih, cb, text.toUtf8().constData(), start, end,
                            ih->data->mask, ih->data->nc, 0, 1);
  if (ret == 0)
    return 1;

  if (ret != -1)  /* the callback replaced the character */
  {
    qtTextInsertKey(ih, QString(QChar(ret)), start, end);
    return 1;
  }

  return 0;
}

/****************************************************************************
 * Attribute Setters/Getters
 ****************************************************************************/

static int qtTextSetValueAttrib(Ihandle* ih, const char* value)
{
  if (!value) value = "";

  if (!ih->handle)
    return 0;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->setPlainText(QString::fromUtf8(value));
  }
  else
  {
    auto* spinbox = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
    if (spinbox)
    {
      if (!spinbox->spinauto)
      {
        spinbox->setDisplayText(QString::fromUtf8(value));
      }
      else
      {
        int int_value = 0;
        if (value && *value)
          iupStrToInt(value, &int_value);
        spinbox->setValue(int_value);
      }
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->setText(QString::fromUtf8(value));
    }
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static char* qtTextGetValueAttrib(Ihandle* ih)
{
  QString value;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    value = text->toPlainText();
  }
  else
  {
    auto* spinbox = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
    if (spinbox)
    {
      if (!spinbox->spinauto)
        return iupStrReturnStr(spinbox->displayText().toUtf8().constData());
      else
        return iupStrReturnInt(spinbox->value());
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      value = edit->text();
    }
  }

  return iupStrReturnStr(value.toUtf8().constData());
}

static char* qtTextGetLineValueAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    QTextBlock block = cursor.block();
    return iupStrReturnStr(block.text().toUtf8().constData());
  }
  else
    return qtTextGetValueAttrib(ih);
}

static int qtTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->insertPlainText(QString::fromUtf8(value));
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->insert(QString::fromUtf8(value));
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static char* qtTextGetSelectedTextAttrib(Ihandle* ih)
{
  QString value;
  bool has_selection;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    has_selection = cursor.hasSelection();
    value = cursor.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    has_selection = edit->hasSelectedText();
    value = edit->selectedText();
  }

  if (!has_selection)
    return nullptr;
  return iupStrReturnStr(value.toUtf8().constData());
}

static int qtTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  int start = 1, end = 1;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      QTextCursor cursor = text->textCursor();
      cursor.clearSelection();
      text->setTextCursor(cursor);
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->deselect();
    }
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->selectAll();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->selectAll();
    }
    return 0;
  }

  if (ih->data->is_multiline)
  {
    int lin1 = 1, col1 = 1, lin2 = 1, col2 = 1;
    if (!iupStrToLinColRange(value, &lin1, &col1, &lin2, &col2))
      return 0;
    qtTextLinColToUnit(ih, lin1, col1, &start);
    qtTextLinColToUnit(ih, lin2, col2, &end);
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    text->setTextCursor(cursor);
  }
  else
  {
    if (iupStrToIntInt(value, &start, &end, ':') != 2)
      return 0;
    if (start < 1) start = 1;
    if (end < 1) end = 1;
    auto* edit = qtTextGetLineEdit(ih);
    start = iupqtStrCharToUnit(edit->text(), start - 1);
    end = iupqtStrCharToUnit(edit->text(), end - 1);
    edit->setSelection(start, end - start);
  }

  return 0;
}

static char* qtTextGetSelectionAttrib(Ihandle* ih)
{
  int start, end;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    if (!cursor.hasSelection())
      return nullptr;
    start = cursor.selectionStart();
    end = cursor.selectionEnd();
    int lin1, col1, lin2, col2;
    qtTextUnitToLinCol(ih, start, &lin1, &col1);
    qtTextUnitToLinCol(ih, end, &lin2, &col2);
    return iupStrReturnStrf("%d,%d:%d,%d", lin1, col1, lin2, col2);
  }

  auto* edit = qtTextGetLineEdit(ih);
  start = edit->selectionStart();
  if (start < 0)
    return nullptr;
  end = start + edit->selectedText().length();
  return iupStrReturnStrf("%d:%d", iupqtStrUnitToChar(edit->text(), start) + 1, iupqtStrUnitToChar(edit->text(), end) + 1);
}

static int qtTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  int start = 0, end = 0;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      QTextCursor cursor = text->textCursor();
      cursor.clearSelection();
      text->setTextCursor(cursor);
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->deselect();
    }
    return 0;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->selectAll();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->selectAll();
    }
    return 0;
  }

  if (iupStrToIntInt(value, &start, &end, ':') != 2)
    return 0;

  if (start < 0) start = 0;
  if (end < 0) end = 0;

  {
    QString str = qtTextGetString(ih);
    start = iupqtStrCharToUnit(str, start);
    end = iupqtStrCharToUnit(str, end);
  }

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    text->setTextCursor(cursor);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setSelection(start, end - start);
  }

  return 0;
}

static char* qtTextGetSelectionPosAttrib(Ihandle* ih)
{
  int start, end;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    start = cursor.selectionStart();
    end = cursor.selectionEnd();
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    start = edit->selectionStart();
    if (start < 0)
      return nullptr;
    end = start + edit->selectedText().length();
  }

  QString str = qtTextGetString(ih);
  return iupStrReturnStrf("%d:%d", iupqtStrUnitToChar(str, start), iupqtStrUnitToChar(str, end));
}

static int qtTextSetCaretAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  if (!value)
    return 0;

  if (ih->data->is_multiline)
  {
    int lin = 1, col = 1, pos;
    iupStrToIntInt(value, &lin, &col, ',');
    qtTextLinColToUnit(ih, lin, col, &pos);
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    cursor.setPosition(pos);
    text->setTextCursor(cursor);
  }
  else
  {
    int pos = 1;
    iupStrToInt(value, &pos);
    pos--;
    if (pos < 0) pos = 0;
    auto* edit = qtTextGetLineEdit(ih);
    edit->setCursorPosition(iupqtStrCharToUnit(edit->text(), pos));
  }

  return 0;
}

static char* qtTextGetCaretAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    int lin, col;
    qtTextUnitToLinCol(ih, cursor.position(), &lin, &col);
    return iupStrReturnIntInt(lin, col, ',');
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    return iupStrReturnInt(iupqtStrUnitToChar(edit->text(), edit->cursorPosition()) + 1);
  }
}

static int qtTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  int pos = 0;

  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;
  pos = iupqtStrCharToUnit(qtTextGetString(ih), pos);

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    cursor.setPosition(pos);
    text->setTextCursor(cursor);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setCursorPosition(pos);
  }

  return 0;
}

static char* qtTextGetCaretPosAttrib(Ihandle* ih)
{
  int pos;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QTextCursor cursor = text->textCursor();
    pos = cursor.position();
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    pos = edit->cursorPosition();
  }

  return iupStrReturnInt(iupqtStrUnitToChar(qtTextGetString(ih), pos));
}

static void qtTextScrollToUnit(IupQtTextEdit* text, int pos)
{
  QTextCursor cursor(text->document());
  cursor.setPosition(pos);
  QRect rect = text->cursorRect(cursor);
  QRect view = text->viewport()->rect();

  QScrollBar* vbar = text->verticalScrollBar();
  if (rect.top() < view.top())
    vbar->setValue(vbar->value() + rect.top() - view.top());
  else if (rect.bottom() > view.bottom())
    vbar->setValue(vbar->value() + rect.bottom() - view.bottom());

  QScrollBar* hbar = text->horizontalScrollBar();
  if (rect.left() < view.left())
    hbar->setValue(hbar->value() + rect.left() - view.left());
  else if (rect.right() > view.right())
    hbar->setValue(hbar->value() + rect.right() - view.right());
}

extern "C" IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
  if (!ih->handle || !ih->data->is_multiline)
    return;

  auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
  QTextCursor cursor(text->document());
  cursor.setPosition(qBound(0, iupqtStrCharToUnit(qtTextGetString(ih), pos), text->document()->characterCount() - 1));
  QRect rect = text->cursorRect(cursor);
  QScrollBar* vbar = text->verticalScrollBar();
  vbar->setValue(vbar->value() + rect.top() - text->viewport()->rect().top());
}

static int qtTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  int lin = 1, col = 1, pos;

  if (!value)
    return 0;

  if (ih->data->is_multiline)
    iupStrToIntInt(value, &lin, &col, ',');
  else
    iupStrToInt(value, &col);
  if (lin < 1) lin = 1;
  if (col < 1) col = 1;

  qtTextLinColToUnit(ih, lin, col, &pos);

  if (ih->data->is_multiline)
    qtTextScrollToUnit(reinterpret_cast<IupQtTextEdit*>(ih->handle), pos);
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setCursorPosition(pos);
  }

  return 0;
}

static int qtTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  int pos = 0;

  if (!value)
    return 0;

  iupStrToInt(value, &pos);
  if (pos < 0) pos = 0;
  pos = iupqtStrCharToUnit(qtTextGetString(ih), pos);

  if (ih->data->is_multiline)
    qtTextScrollToUnit(reinterpret_cast<IupQtTextEdit*>(ih->handle), pos);
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setCursorPosition(pos);
  }

  return 0;
}

static int qtTextSetInsertAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;
  if (!value)
    return 0;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->insertPlainText(QString::fromUtf8(value));
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->insert(QString::fromUtf8(value));
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static void qtTextAppendPlain(QTextDocument* doc, const QString& str)
{
  QTextCursor cursor(doc);
  QStringList lines = str.split('\n');
  cursor.movePosition(QTextCursor::End);
  for (int i = 0; i < lines.size(); i++)
  {
    if (i > 0)
      cursor.insertBlock(QTextBlockFormat(), QTextCharFormat());
    if (!lines[i].isEmpty())
      cursor.insertText(lines[i], QTextCharFormat());
  }
}

static int qtTextSetAppendAttrib(Ihandle* ih, const char* value)
{
  if (!ih->handle)
    return 0;

  ih->data->disable_callbacks = 1;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QString to_insert = QString::fromUtf8(value);
    if (ih->data->append_newline && !text->document()->isEmpty())
      to_insert.prepend('\n');

    if (ih->data->append_scroll)
    {
      QTextCursor end_cursor(text->document());
      qtTextAppendPlain(text->document(), to_insert);
      end_cursor.movePosition(QTextCursor::End);
      text->setTextCursor(end_cursor);
      text->ensureCursorVisible();
    }
    else
    {
      QTextCursor saved_cursor = text->textCursor();
      int saved_v = text->verticalScrollBar()->value();
      int saved_h = text->horizontalScrollBar()->value();
      qtTextAppendPlain(text->document(), to_insert);
      text->setTextCursor(saved_cursor);
      text->verticalScrollBar()->setValue(saved_v);
      text->horizontalScrollBar()->setValue(saved_h);
    }
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setText(edit->text() + QString::fromUtf8(value));
  }

  ih->data->disable_callbacks = 0;
  return 0;
}

static int qtTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->setReadOnly(iupStrBoolean(value));
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setReadOnly(iupStrBoolean(value));
  }

  return 0;
}

static char* qtTextGetReadOnlyAttrib(Ihandle* ih)
{
  bool readonly;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    readonly = text->isReadOnly();
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    readonly = edit->isReadOnly();
  }

  return iupStrReturnBoolean(readonly);
}

static int qtTextSetNCAttrib(Ihandle* ih, const char* value)
{
  if (!iupStrToInt(value, &ih->data->nc))
    ih->data->nc = 0;

  return 0;
}

static char* qtTextGetNCAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline)
  {
    auto* edit = qtTextGetLineEdit(ih);
    return iupStrReturnInt(edit->maxLength());
  }

  return nullptr;
}

static int qtTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
  QtTextSilent silent(ih);
  if (!value)
    return 0;

  if (iupStrEqualNoCase(value, "COPY"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->copy();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->copy();
    }
  }
  else if (iupStrEqualNoCase(value, "CUT"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->cut();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->cut();
    }
  }
  else if (iupStrEqualNoCase(value, "PASTE"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->paste();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      edit->paste();
    }
  }
  else if (iupStrEqualNoCase(value, "CLEAR"))
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      QTextCursor cursor = text->textCursor();
      if (cursor.hasSelection())
        cursor.removeSelectedText();
      else
        text->clear();
    }
    else
    {
      auto* edit = qtTextGetLineEdit(ih);
      if (edit->hasSelectedText())
        edit->del();
      else
        edit->clear();
    }
  }
  else if (iupStrEqualNoCase(value, "UNDO"))
  {
    if (ih->data->is_multiline)
      (reinterpret_cast<IupQtTextEdit*>(ih->handle))->undo();
    else
      (qtTextGetLineEdit(ih))->undo();

    qtTextArbitrateHistory(ih, 0);
  }
  else if (iupStrEqualNoCase(value, "REDO"))
  {
    if (ih->data->is_multiline)
      (reinterpret_cast<IupQtTextEdit*>(ih->handle))->redo();
    else
      (qtTextGetLineEdit(ih))->redo();

    qtTextArbitrateHistory(ih, 1);
  }
  else if (iupStrEqualNoCase(value, "CLEARUNDO"))
  {
    if (ih->data->is_multiline)
      (reinterpret_cast<IupQtTextEdit*>(ih->handle))->document()->clearUndoRedoStacks();
  }

  return 0;
}

static int qtTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
  auto* spinbox = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  if (spinbox)
  {
    int pos;
    if (iupStrToInt(value, &pos))
    {
      ih->data->disable_callbacks = 1;
      spinbox->setValue(pos);
      ih->data->disable_callbacks = 0;
    }
  }
  return 1;
}

static char* qtTextGetSpinValueAttrib(Ihandle* ih)
{
  auto* spinbox = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  if (spinbox)
    return iupStrReturnInt(spinbox->value());
  return nullptr;
}

static int qtTextSetPasswordAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline)
  {
    auto* edit = qtTextGetLineEdit(ih);
    if (iupStrBoolean(value))
      edit->setEchoMode(QLineEdit::Password);
    else
      edit->setEchoMode(QLineEdit::Normal);
  }

  return 0;
}

static int qtTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
  Qt::Alignment align = Qt::AlignLeft;

  if (iupStrEqualNoCase(value, "ARIGHT"))
    align = Qt::AlignRight;
  else if (iupStrEqualNoCase(value, "ACENTER"))
    align = Qt::AlignHCenter;
  else /* "ALEFT" */
    align = Qt::AlignLeft;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->setAlignment(align);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    edit->setAlignment(align);
  }

  return 1;
}

static char* qtTextGetCountAttrib(Ihandle* ih)
{
  int count;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    QString str = text->toPlainText();
    count = iupqtStrUnitToChar(str, static_cast<int>(str.length()));
  }
  else
  {
    QString str = qtTextGetLineEdit(ih)->text();
    count = iupqtStrUnitToChar(str, static_cast<int>(str.length()));
  }

  return iupStrReturnInt(count);
}

static char* qtTextGetLineCountAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    return iupStrReturnInt(text->document()->blockCount());
  }

  return iupStrReturnInt(1);
}

static int qtTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline)
  {
    auto* edit = qtTextGetLineEdit(ih);
    if (value)
      edit->setPlaceholderText(QString::fromUtf8(value));
    else
      edit->setPlaceholderText(QString());
  }

  return 1;
}

static char* qtTextGetCueBannerAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline)
  {
    auto* edit = qtTextGetLineEdit(ih);
    QString text = edit->placeholderText();
    if (!text.isEmpty())
      return iupStrReturnStr(text.toUtf8().constData());
  }

  return nullptr;
}

static void qtTextApplyFilter(Ihandle* ih)
{
  const char* filter = iupAttribGet(ih, "FILTER");
  if (!filter || !ih->handle)
    return;

  bool is_number = iupStrEqualNoCase(filter, "NUMBER");
  bool is_upper = iupStrEqualNoCase(filter, "UPPERCASE");
  bool is_lower = iupStrEqualNoCase(filter, "LOWERCASE");
  if (!is_number && !is_upper && !is_lower)
    return;

  QString text;
  if (ih->data->is_multiline)
    text = (reinterpret_cast<IupQtTextEdit*>(ih->handle))->toPlainText();
  else
    text = (qtTextGetLineEdit(ih))->text();

  QString filtered;
  filtered.reserve(text.size());
  if (is_number)
  {
    for (QChar c : text)
      if (c.isDigit()) filtered.append(c);
  }
  else if (is_upper)
    filtered = text.toUpper();
  else
    filtered = text.toLower();

  if (filtered == text)
    return;

  if (ih->data->is_multiline)
  {
    auto* te = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    int pos = te->textCursor().position();
    QSignalBlocker blocker(te);
    te->setPlainText(filtered);
    QTextCursor c = te->textCursor();
    c.setPosition(qMin(pos, static_cast<int>(filtered.length())));
    te->setTextCursor(c);
  }
  else
  {
    auto* le = qtTextGetLineEdit(ih);
    int pos = le->cursorPosition();
    QSignalBlocker blocker(le);
    le->setText(filtered);
    le->setCursorPosition(qMin(static_cast<int>(filtered.length()), pos));
  }
}

static int qtTextSetFilterAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  qtTextApplyFilter(ih);
  return 1;
}

static int qtTextSetOverwriteAttrib(Ihandle* ih, const char* value)
{
  bool overwrite = iupStrBoolean(value);

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    text->setIupOverwriteMode(overwrite);
  }
  else if (!iupAttribGet(ih, "_IUPQT_SPINBOX"))
  {
    auto* edit = reinterpret_cast<IupQtLineEdit*>(ih->handle);
    edit->setIupOverwriteMode(overwrite);
  }

  return 0;
}

static char* qtTextGetOverwriteAttrib(Ihandle* ih)
{
  bool overwrite = false;

  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    overwrite = text->isIupOverwriteMode();
  }
  else if (!iupAttribGet(ih, "_IUPQT_SPINBOX"))
  {
    auto* edit = reinterpret_cast<IupQtLineEdit*>(ih->handle);
    overwrite = edit->isIupOverwriteMode();
  }

  return iupStrReturnBoolean(overwrite);
}

static int qtTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    int tabsize = 8;
    iupStrToInt(value, &tabsize);

    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);

    QFontMetrics metrics(text->font());
    int tabStopWidth = tabsize * metrics.horizontalAdvance(' ');

    text->setTabStopDistance(tabStopWidth);
  }

  return 1;
}

static int qtTextSetBorderAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    if (iupStrBoolean(value))
      text->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    else
      text->setFrameStyle(QFrame::NoFrame);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    if (iupStrBoolean(value))
      edit->setFrame(true);
    else
      edit->setFrame(false);
  }

  return 1;
}

static int qtTextSetVisibleColumnsAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline)
  {
    /* Qt's widget minimum must not constrain the IUP layout */
    auto* edit = qtTextGetLineEdit(ih);
    QFontMetrics metrics(edit->font());
    int min_width = metrics.horizontalAdvance('X');
    edit->setMinimumWidth(min_width);
  }

  return 1;
}

static int qtTextSetVisibleLinesAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->is_multiline)
  {
    int lines;
    if (iupStrToInt(value, &lines))
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);

      QFontMetrics metrics(text->font());
      int height = lines * metrics.lineSpacing();
      text->setMinimumHeight(height);
    }
  }

  return 1;
}

static char* qtTextGetScrollVisibleAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);

    int horiz_visible = 0, vert_visible = 0;

    QScrollBar* hsb = text->horizontalScrollBar();
    QScrollBar* vsb = text->verticalScrollBar();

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

  return nullptr;
}

static char* qtTextGetPasswordAttrib(Ihandle* ih)
{
  if (!ih->data->is_multiline)
  {
    auto* edit = qtTextGetLineEdit(ih);
    return iupStrReturnBoolean(edit->echoMode() == QLineEdit::Password);
  }

  return nullptr;
}

static char* qtTextGetBorderAttrib(Ihandle* ih)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
    return iupStrReturnBoolean(text->frameStyle() != QFrame::NoFrame);
  }
  else
  {
    auto* edit = qtTextGetLineEdit(ih);
    return iupStrReturnBoolean(edit->hasFrame());
  }
}

/****************************************************************************
 * Spin Attribute Setters
 ****************************************************************************/

static int qtTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
  auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  if (spin)
  {
    int min;
    if (iupStrToInt(value, &min))
    {
      ih->data->disable_callbacks = 1;
      spin->setMinimum(min);
      ih->data->disable_callbacks = 0;
    }
  }
  return 1;
}

static int qtTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
  auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  if (spin)
  {
    int max;
    if (iupStrToInt(value, &max))
    {
      ih->data->disable_callbacks = 1;
      spin->setMaximum(max);
      ih->data->disable_callbacks = 0;
    }
  }
  return 1;
}

static int qtTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
  auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  if (spin)
  {
    int inc;
    if (iupStrToInt(value, &inc))
      spin->setSingleStep(inc);
  }
  return 1;
}

/****************************************************************************
 * UnMap Method
 ****************************************************************************/

static void qtTextUnMapMethod(Ihandle* ih)
{
  if (ih->handle)
  {
    auto* widget = reinterpret_cast<QWidget*>(ih->handle);

    iupqtTipsDestroy(ih);

    delete widget;
    ih->handle = nullptr;
  }
}

/****************************************************************************
 * Map Method
 ****************************************************************************/

class IupQtTextMouseFilter : public QObject
{
public:
  explicit IupQtTextMouseFilter(Ihandle* ihandle, QObject* parent) : QObject(parent), ih(ihandle) {}

protected:
  bool eventFilter(QObject* obj, QEvent* event) override
  {
    switch (event->type())
    {
      case QEvent::MouseButtonPress:
      case QEvent::MouseButtonRelease:
      case QEvent::MouseButtonDblClick:
        iupqtMouseButtonEvent(qobject_cast<QWidget*>(obj), event, ih);
        break;
      case QEvent::MouseMove:
        iupqtMouseMoveEvent(qobject_cast<QWidget*>(obj), event, ih);
        break;
      default:
        break;
    }
    return false;
  }

private:
  Ihandle* ih;
};

static void qtTextAttachMouse(Ihandle* ih, QWidget* target)
{
  target->setMouseTracking(true);
  target->installEventFilter(new IupQtTextMouseFilter(ih, target));
}

static int qtTextConvertXYToPos(Ihandle* ih, int x, int y)
{
  if (ih->data->is_multiline)
  {
    auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
    return iupqtStrUnitToChar(qtTextGetString(ih), text->cursorForPosition(QPoint(x, y)).position());
  }

  auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX"));
  QLineEdit* edit = spin ? spin->edit() : reinterpret_cast<QLineEdit*>(ih->handle);
  return iupqtStrUnitToChar(edit->text(), edit->cursorPositionAt(QPoint(x, y)));
}

static int qtTextMapMethod(Ihandle* ih)
{
  QWidget* widget = nullptr;

  if (ih->data->is_multiline)
  {
    auto* text = new IupQtTextEdit(ih);
    text->setBackgroundRole(QPalette::Base);
    text->setAutoFillBackground(true);
    text->setIupMargins(IUPQT_TEXT_MARGIN, IUPQT_TEXT_MARGIN);

    text->setAcceptRichText(false);
    if (iupAttribGetBoolean(ih, "WORDWRAP"))
      text->setLineWrapMode(QTextEdit::WidgetWidth);
    else
      text->setLineWrapMode(QTextEdit::NoWrap);
    text->setTabStopDistance(40);

    Qt::ScrollBarPolicy on_policy = iupAttribGetBoolean(ih, "AUTOHIDE")
      ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOn;

    if (ih->data->sb & IUP_SB_VERT)
      text->setVerticalScrollBarPolicy(on_policy);
    else
      text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    if (ih->data->sb & IUP_SB_HORIZ)
      text->setHorizontalScrollBarPolicy(iupAttribGetBoolean(ih, "WORDWRAP") ? Qt::ScrollBarAsNeeded : on_policy);
    else
      text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    QObject::connect(text, &QTextEdit::textChanged, [ih]() {
      qtTextApplyFilter(ih);
      qtTextValueChanged(ih);
    });

    QObject::connect(text, &QTextEdit::cursorPositionChanged, [ih]() {
      qtTextCursorPositionChanged(ih);
    });

    widget = text;
  }
  else if (iupAttribGetBoolean(ih, "SPIN"))
  {
    auto* spin = new IupQtSpinBox(ih);
    iupAttribSet(ih, "_IUPQT_SPINBOX", reinterpret_cast<char*>(spin));

    int min = iupAttribGetInt(ih, "SPINMIN");
    int max = iupAttribGetInt(ih, "SPINMAX");
    int inc = iupAttribGetInt(ih, "SPININC");

    if (max == 0) max = 100;
    if (inc == 0) inc = 1;

    spin->setRange(min, max);
    spin->setSingleStep(inc);
    spin->setWrapping(iupAttribGetBoolean(ih, "SPINWRAP"));

    if (!iupAttribGetBoolean(ih, "SPINAUTO"))
      spin->spinauto = false;

    const char* spinvalue = iupAttribGetStr(ih, "SPINVALUE");
    if (spinvalue)
    {
      int spinval = 0;
      iupStrToInt(spinvalue, &spinval);
      spin->setValue(spinval);
    }

    QObject::connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [ih, spin](int value) {
      if (ih->data->disable_callbacks)
        return;

      iupAttribSetInt(ih, "SPINVALUE", value);
      qtTextValueChanged(ih);

      IFni spin_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "SPIN_CB"));
      if (spin_cb)
        spin_cb(ih, value);
    });

    widget = spin;
  }
  else
  {
    auto* edit = new IupQtLineEdit(ih);

    QObject::connect(edit, &QLineEdit::textChanged, [ih]() {
      qtTextApplyFilter(ih);
      qtTextValueChanged(ih);
    });

    QObject::connect(edit, &QLineEdit::cursorPositionChanged, [ih]() {
      qtTextCursorPositionChanged(ih);
    });

    widget = edit;
  }

  if (!widget)
    return IUP_ERROR;

  ih->handle = reinterpret_cast<InativeHandle*>(widget);

  iupqtAddToParent(ih);

  if (ih->data->is_multiline)
    qtTextAttachMouse(ih, reinterpret_cast<QTextEdit*>(widget)->viewport());
  else if (auto* spin = reinterpret_cast<IupQtSpinBox*>(iupAttribGet(ih, "_IUPQT_SPINBOX")))
    qtTextAttachMouse(ih, spin->edit());
  else
    qtTextAttachMouse(ih, widget);
  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(qtTextConvertXYToPos));

  if (!iupAttribGetBoolean(ih, "CANFOCUS"))
    iupqtSetCanFocus(widget, 0);

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  if (ih->data->formattags)
    iupTextUpdateFormatTags(ih);

  return IUP_NOERROR;
}

/****************************************************************************
 * Attribute Setters
 ****************************************************************************/

static int qtTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
  iupStrToIntInt(value, &ih->data->horiz_padding, &ih->data->vert_padding, 'x');

  if (ih->handle)
  {
    if (ih->data->is_multiline)
    {
      auto* text = reinterpret_cast<IupQtTextEdit*>(ih->handle);
      text->setIupMargins(ih->data->horiz_padding, ih->data->vert_padding);
    }
    else
    {
      auto* edit = reinterpret_cast<QLineEdit*>(ih->handle);
      edit->setTextMargins(ih->data->horiz_padding, ih->data->vert_padding,
                           ih->data->horiz_padding, ih->data->vert_padding);
    }
    return 0;
  }
  else
    return 1; /* store until not mapped, when mapped will be set again */
}

static int qtTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value);

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
  /* Driver Dependent Class functions */
  ic->Map = qtTextMapMethod;
  ic->UnMap = qtTextUnMapMethod;

  /* Driver Dependent Attribute functions */

  /* Visual */
  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, iupdrvBaseSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, iupdrvBaseSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);

  /* IupText only */
  iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, qtTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "VALUE", qtTextGetValueAttrib, qtTextSetValueAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINEVALUE", qtTextGetLineValueAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_DEFAULTVALUE | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTEDTEXT", qtTextGetSelectedTextAttrib, qtTextSetSelectedTextAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTION", qtTextGetSelectionAttrib, qtTextSetSelectionAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SELECTIONPOS", qtTextGetSelectionPosAttrib, qtTextSetSelectionPosAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARET", qtTextGetCaretAttrib, qtTextSetCaretAttrib, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CARETPOS", qtTextGetCaretPosAttrib, qtTextSetCaretPosAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_SAVE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "INSERT", nullptr, qtTextSetInsertAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "APPEND", nullptr, qtTextSetAppendAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "READONLY", qtTextGetReadOnlyAttrib, qtTextSetReadOnlyAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "NC", qtTextGetNCAttrib, qtTextSetNCAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED);
  iupClassRegisterAttribute(ic, "CLIPBOARD", nullptr, qtTextSetClipboardAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTO", nullptr, qtTextSetScrollToAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLTOPOS", nullptr, qtTextSetScrollToPosAttrib, nullptr, nullptr, IUPAF_WRITEONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMIN", nullptr, qtTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINMAX", nullptr, qtTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPININC", nullptr, qtTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SPINVALUE", qtTextGetSpinValueAttrib, qtTextSetSpinValueAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "COUNT", qtTextGetCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LINECOUNT", qtTextGetLineCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ALIGNMENT", nullptr, qtTextSetAlignmentAttrib, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PASSWORD", qtTextGetPasswordAttrib, qtTextSetPasswordAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "CUEBANNER", qtTextGetCueBannerAttrib, qtTextSetCueBannerAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILTER", nullptr, qtTextSetFilterAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "OVERWRITE", qtTextGetOverwriteAttrib, qtTextSetOverwriteAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSIZE", nullptr, qtTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "BORDER", qtTextGetBorderAttrib, qtTextSetBorderAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "VISIBLECOLUMNS", nullptr, qtTextSetVisibleColumnsAttrib, IUPAF_SAMEASSYSTEM, "5", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VISIBLELINES", nullptr, qtTextSetVisibleLinesAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", qtTextGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMATTAG", nullptr, iupTextSetAddFormatTagAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", nullptr, iupTextSetAddFormatTagHandleAttrib, nullptr, nullptr, IUPAF_IHANDLE | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TABSARRAY", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "REMOVEFORMATTING", nullptr, qtTextSetRemoveFormattingAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
}

static bool qtTextParseSelectionPos(const char* selectionpos, int* start, int* end)
{
  if (!selectionpos)
    return false;

  if (iupStrToIntInt(selectionpos, start, end, ':') == 2)
    return true;

  return false;
}

static bool qtTextParseSelection(Ihandle* ih, const char* value, int* start, int* end)
{
  int lin_start = 1, col_start = 1, lin_end = 1, col_end = 1;

  if (!value || iupStrEqualNoCase(value, "NONE"))
  {
    *start = 0;
    *end = 0;
    return true;
  }

  if (iupStrEqualNoCase(value, "ALL"))
  {
    auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
    *start = 0;
    *end = text->document()->characterCount() - 1;
    return true;
  }

  if (!iupStrToLinColRange(value, &lin_start, &col_start, &lin_end, &col_end))
    return false;

  if (lin_start < 1 || col_start < 1 || lin_end < 1 || col_end < 1)
    return false;

  qtTextLinColToUnit(ih, lin_start, col_start, start);
  qtTextLinColToUnit(ih, lin_end, col_end, end);
  return true;
}

static bool qtTextParseParagraphFormat(Ihandle* formattag, QTextBlockFormat* blockFormat)
{
  int val;
  const char* format;
  bool has_format = false;

  format = iupAttribGet(formattag, "WRAP");
  if (format && !iupStrBoolean(format))
  {
    blockFormat->setNonBreakableLines(true);
    has_format = true;
  }

  format = iupAttribGet(formattag, "ALIGNMENT");
  if (format)
  {
    if (iupStrEqualNoCase(format, "JUSTIFY"))
      blockFormat->setAlignment(Qt::AlignJustify);
    else if (iupStrEqualNoCase(format, "RIGHT"))
      blockFormat->setAlignment(Qt::AlignRight);
    else if (iupStrEqualNoCase(format, "CENTER"))
      blockFormat->setAlignment(Qt::AlignCenter);
    else
      blockFormat->setAlignment(Qt::AlignLeft);
    has_format = true;
  }

  format = iupAttribGet(formattag, "INDENT");
  if (format && iupStrToInt(format, &val))
  {
    blockFormat->setLeftMargin(val);

    const char* indent_right = iupAttribGet(formattag, "INDENTRIGHT");
    if (indent_right && iupStrToInt(indent_right, &val))
      blockFormat->setRightMargin(val);

    const char* indent_offset = iupAttribGet(formattag, "INDENTOFFSET");
    if (indent_offset && iupStrToInt(indent_offset, &val))
      blockFormat->setTextIndent(val);

    has_format = true;
  }

  format = iupAttribGet(formattag, "SPACEBEFORE");
  if (format && iupStrToInt(format, &val))
  {
    blockFormat->setTopMargin(val);
    has_format = true;
  }

  format = iupAttribGet(formattag, "SPACEAFTER");
  if (format && iupStrToInt(format, &val))
  {
    blockFormat->setBottomMargin(val);
    has_format = true;
  }

  format = iupAttribGet(formattag, "LINESPACING");
  if (format)
  {
    if (iupStrEqualNoCase(format, "SINGLE"))
      blockFormat->setLineHeight(100, QTextBlockFormat::ProportionalHeight);
    else if (iupStrEqualNoCase(format, "ONEHALF"))
      blockFormat->setLineHeight(150, QTextBlockFormat::ProportionalHeight);
    else if (iupStrEqualNoCase(format, "DOUBLE"))
      blockFormat->setLineHeight(200, QTextBlockFormat::ProportionalHeight);
    else if (iupStrToInt(format, &val))
      blockFormat->setLineHeight(val, QTextBlockFormat::FixedHeight);
    has_format = true;
  }

  format = iupAttribGet(formattag, "TABSARRAY");
  if (format)
  {
    QList<QTextOption::Tab> tabs;
    int pos, i = 0;
    char* str;

    while (format)
    {
      str = iupStrDupUntil(&format, ' ');
      if (!str) break;
      iupStrToInt(str, &pos);
      free(str);

      str = iupStrDupUntil(&format, ' ');
      if (!str)
      {
        if (!format || !*format) break;
        str = iupStrDup(format);
        format = nullptr;
      }

      QTextOption::TabType tabType = QTextOption::LeftTab;
      if (iupStrEqualNoCase(str, "RIGHT"))
        tabType = QTextOption::RightTab;
      else if (iupStrEqualNoCase(str, "CENTER"))
        tabType = QTextOption::CenterTab;
      else if (iupStrEqualNoCase(str, "DECIMAL"))
        tabType = QTextOption::DelimiterTab;
      free(str);

      tabs.append(QTextOption::Tab(pos, tabType));
      i++;
      if (i == 32) break;
    }

    blockFormat->setTabPositions(tabs);
    has_format = true;
  }

  return has_format;
}

static void qtTextParseCharacterFormat(Ihandle* formattag, QTextCharFormat* charFormat)
{
  int val;
  const char* format;

  format = iupAttribGet(formattag, "FONTFACE");
  if (format)
  {
    const char* mapped_name = iupFontGetPangoName(format);
    if (mapped_name)
      charFormat->setFontFamilies({QString(mapped_name)});
    else
      charFormat->setFontFamilies({QString(format)});
  }

  format = iupAttribGet(formattag, "FONTSIZE");
  if (format && iupStrToInt(format, &val))
  {
    if (val < 0)
      charFormat->setProperty(QTextFormat::FontPixelSize, -val);
    else
      charFormat->setFontPointSize(val);
  }

  format = iupAttribGet(formattag, "FONTSCALE");
  if (format)
  {
    double fval = 0;
    if (iupStrEqualNoCase(format, "XX-SMALL"))
      fval = 0.5787037037037;
    else if (iupStrEqualNoCase(format, "X-SMALL"))
      fval = 0.6444444444444;
    else if (iupStrEqualNoCase(format, "SMALL"))
      fval = 0.8333333333333;
    else if (iupStrEqualNoCase(format, "MEDIUM"))
      fval = 1.0;
    else if (iupStrEqualNoCase(format, "LARGE"))
      fval = 1.2;
    else if (iupStrEqualNoCase(format, "X-LARGE"))
      fval = 1.4399999999999;
    else if (iupStrEqualNoCase(format, "XX-LARGE"))
      fval = 1.728;
    else
      iupStrToDouble(format, &fval);

    if (fval > 0)
    {
      double currentSize = charFormat->fontPointSize();
      if (currentSize > 0)
        charFormat->setFontPointSize(currentSize * fval);
    }
  }

  format = iupAttribGet(formattag, "RISE");
  if (format)
  {
    if (iupStrEqualNoCase(format, "SUPERSCRIPT"))
      charFormat->setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    else if (iupStrEqualNoCase(format, "SUBSCRIPT"))
      charFormat->setVerticalAlignment(QTextCharFormat::AlignSubScript);
    else if (iupStrToInt(format, &val))
    {
      if (val > 0)
        charFormat->setVerticalAlignment(QTextCharFormat::AlignSuperScript);
      else if (val < 0)
        charFormat->setVerticalAlignment(QTextCharFormat::AlignSubScript);
      else
        charFormat->setVerticalAlignment(QTextCharFormat::AlignNormal);
    }
  }

  format = iupAttribGet(formattag, "SMALLCAPS");
  if (format)
  {
    if (iupStrBoolean(format))
      charFormat->setFontCapitalization(QFont::SmallCaps);
    else
      charFormat->setFontCapitalization(QFont::MixedCase);
  }

  format = iupAttribGet(formattag, "ITALIC");
  if (format)
  {
    charFormat->setFontItalic(iupStrBoolean(format));
  }

  format = iupAttribGet(formattag, "STRIKEOUT");
  if (format)
  {
    charFormat->setFontStrikeOut(iupStrBoolean(format));
  }

  format = iupAttribGet(formattag, "PROTECTED");
  if (format)
  {
    if (iupStrBoolean(format))
      charFormat->setObjectType(QTextFormat::UserObject);
  }

  format = iupAttribGet(formattag, "FGCOLOR");
  if (format)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(format, &r, &g, &b))
      charFormat->setForeground(QColor(r, g, b));
  }

  format = iupAttribGet(formattag, "BGCOLOR");
  if (format)
  {
    unsigned char r, g, b;
    if (iupStrToRGB(format, &r, &g, &b))
      charFormat->setBackground(QColor(r, g, b));
  }

  format = iupAttribGet(formattag, "UNDERLINE");
  if (format)
  {
    if (iupStrEqualNoCase(format, "SINGLE"))
      charFormat->setUnderlineStyle(QTextCharFormat::SingleUnderline);
    else if (iupStrEqualNoCase(format, "DOUBLE"))
      charFormat->setUnderlineStyle(QTextCharFormat::WaveUnderline);
    else if (iupStrEqualNoCase(format, "DOTTED"))
      charFormat->setUnderlineStyle(QTextCharFormat::DotLine);
    else
      charFormat->setUnderlineStyle(QTextCharFormat::NoUnderline);
  }

  format = iupAttribGet(formattag, "WEIGHT");
  if (format)
  {
    if (iupStrEqualNoCase(format, "EXTRALIGHT"))
      charFormat->setFontWeight(QFont::ExtraLight);
    else if (iupStrEqualNoCase(format, "LIGHT"))
      charFormat->setFontWeight(QFont::Light);
    else if (iupStrEqualNoCase(format, "SEMIBOLD"))
      charFormat->setFontWeight(QFont::DemiBold);
    else if (iupStrEqualNoCase(format, "BOLD"))
      charFormat->setFontWeight(QFont::Bold);
    else if (iupStrEqualNoCase(format, "EXTRABOLD"))
      charFormat->setFontWeight(QFont::ExtraBold);
    else if (iupStrEqualNoCase(format, "HEAVY"))
      charFormat->setFontWeight(QFont::Black);
    else
      charFormat->setFontWeight(QFont::Normal);
  }

  format = iupAttribGet(formattag, "LINK");
  if (format)
  {
    charFormat->setAnchor(true);
    charFormat->setAnchorHref(QString(format));

    if (!iupAttribGet(formattag, "FGCOLOR"))
      charFormat->setForeground(QColor(0, 0, 255));

    if (!iupAttribGet(formattag, "UNDERLINE"))
      charFormat->setUnderlineStyle(QTextCharFormat::SingleUnderline);
  }
}

extern "C" IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
  if (!ih->data->is_multiline)
    return 0;

  auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
  if (!text)
    return 0;

  QTextDocument* doc = text->document();
  QString doc_text = doc->toPlainText();

  for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
  {
    qreal left_margin = block.blockFormat().leftMargin();

    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it)
    {
      QTextFragment fragment = it.fragment();
      if (!fragment.isValid())
        continue;

      QTextCharFormat charFormat = fragment.charFormat();
      QFont font = charFormat.font();
      Ihandle* formattag = IupUser();

      IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", iupqtStrUnitToChar(doc_text, fragment.position()), iupqtStrUnitToChar(doc_text, fragment.position() + fragment.length()));
      IupAppend(bulk_tag, formattag);

      IupSetAttribute(formattag, "WEIGHT", charFormat.fontWeight() >= QFont::DemiBold ? "BOLD" : "NORMAL");
      IupSetAttribute(formattag, "ITALIC", font.italic() ? "YES" : "NO");
      IupSetAttribute(formattag, "STRIKEOUT", font.strikeOut() ? "YES" : "NO");

      if (!font.family().isEmpty())
        IupSetStrAttribute(formattag, "FONTFACE", font.family().toUtf8().constData());

      qreal base_size = doc->defaultFont().pointSizeF();
      if (charFormat.fontPointSize() > 0 && base_size > 0)
        IupSetDouble(formattag, "FONTSCALE", charFormat.fontPointSize() / base_size);

      if (charFormat.isAnchor() && !charFormat.anchorHref().isEmpty())
        IupSetStrAttribute(formattag, "LINK", charFormat.anchorHref().toUtf8().constData());

      if (charFormat.isImageFormat())
      {
        QString name = charFormat.toImageFormat().name();
        if (name.startsWith(QStringLiteral("iup_image_")))
          name = name.mid(10);
        if (!name.isEmpty())
          IupSetStrAttribute(formattag, "IMAGE", name.toUtf8().constData());
      }

      if (left_margin > 0)
        IupSetInt(formattag, "INDENT", static_cast<int>(left_margin));
    }
  }

  return 1;
}

static int qtTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->is_multiline)
    return 0;

  auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
  if (!text)
    return 0;

  QTextCursor cursor = text->textCursor();

  if (iupStrEqualNoCase(value, "ALL"))
    cursor.select(QTextCursor::Document);
  else if (!cursor.hasSelection())
    return 0;

  cursor.setCharFormat(QTextCharFormat());
  cursor.setBlockFormat(QTextBlockFormat());

  return 0;
}

extern "C" IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih)
{
  if (!ih->data->is_multiline)
    return nullptr;

  auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
  if (!text)
    return nullptr;

  bool* undo_enabled = new bool(text->isUndoRedoEnabled());
  text->setUndoRedoEnabled(false);

  return reinterpret_cast<void*>(undo_enabled);
}

extern "C" IUP_SDK_API void iupdrvTextAddFormatTagStopBulk(Ihandle* ih, void* state)
{
  if (!ih->data->is_multiline || !state)
    return;

  auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
  if (!text)
    return;

  bool* undo_enabled = static_cast<bool*>(state);
  text->setUndoRedoEnabled(*undo_enabled);
  delete undo_enabled;
}

extern "C" IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk)
{
  (void)bulk;

  if (!ih->data->is_multiline)
    return;

  auto* text = reinterpret_cast<QTextEdit*>(ih->handle);
  if (!text)
    return;

  int start_pos = 0, end_pos = 0;

  const char* selection = iupAttribGet(formattag, "SELECTION");
  if (selection)
  {
    if (!qtTextParseSelection(ih, selection, &start_pos, &end_pos))
      return;
  }
  else
  {
    const char* selectionpos = iupAttribGet(formattag, "SELECTIONPOS");
    if (selectionpos)
    {
      if (!qtTextParseSelectionPos(selectionpos, &start_pos, &end_pos))
        return;
      QString str = qtTextGetString(ih);
      start_pos = iupqtStrCharToUnit(str, start_pos);
      end_pos = iupqtStrCharToUnit(str, end_pos);
    }
    else
    {
      QTextCursor cur = text->textCursor();
      start_pos = cur.position();
      end_pos = cur.position();
    }
  }

  QTextCursor cursor = text->textCursor();
  cursor.setPosition(start_pos);
  cursor.setPosition(end_pos, QTextCursor::KeepAnchor);

  {
    const char* image_name = iupAttribGet(formattag, "IMAGE");
    if (image_name)
    {
      auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(image_name, ih, 0, nullptr));
      if (pixmap)
      {
        int img_w, img_h;
        int new_w = 0, new_h = 0;
        const char* attr;

        iupImageGetInfo(image_name, &img_w, &img_h, nullptr);

        attr = iupAttribGet(formattag, "WIDTH");
        if (attr) iupStrToInt(attr, &new_w);
        attr = iupAttribGet(formattag, "HEIGHT");
        if (attr) iupStrToInt(attr, &new_h);

        QString resName = QString("iup_image_%1").arg(image_name);
        text->document()->addResource(QTextDocument::ImageResource, QUrl(resName), *pixmap);

        cursor.removeSelectedText();

        QTextImageFormat imgFormat;
        imgFormat.setName(resName);
        if (new_w > 0) imgFormat.setWidth(new_w);
        if (new_h > 0) imgFormat.setHeight(new_h);

        cursor.insertImage(imgFormat);
      }
      return;
    }
  }

  if (iupAttribGet(formattag, "FONTSCALE") && !iupAttribGet(formattag, "FONTSIZE"))
    iupAttribSet(formattag, "FONTSIZE", iupGetFontSizeAttrib(ih));

  QTextCharFormat charFormat;
  qtTextParseCharacterFormat(formattag, &charFormat);
  cursor.mergeCharFormat(charFormat);

  QTextBlockFormat blockFormat;
  if (qtTextParseParagraphFormat(formattag, &blockFormat))
    cursor.mergeBlockFormat(blockFormat);

  const char* numbering = iupAttribGet(formattag, "NUMBERING");
  if (numbering)
  {
    if (iupStrEqualNoCase(numbering, "NONE"))
    {
      QTextList* list = cursor.currentList();
      if (list)
      {
        QTextBlock block = cursor.block();
        list->remove(block);
      }
    }
    else
    {
      QTextListFormat listFormat;

      if (iupStrEqualNoCase(numbering, "BULLET"))
        listFormat.setStyle(QTextListFormat::ListDisc);
      else if (iupStrEqualNoCase(numbering, "ARABIC"))
        listFormat.setStyle(QTextListFormat::ListDecimal);
      else if (iupStrEqualNoCase(numbering, "LCLETTER"))
        listFormat.setStyle(QTextListFormat::ListLowerAlpha);
      else if (iupStrEqualNoCase(numbering, "UCLETTER"))
        listFormat.setStyle(QTextListFormat::ListUpperAlpha);
      else if (iupStrEqualNoCase(numbering, "LCROMAN"))
        listFormat.setStyle(QTextListFormat::ListLowerRoman);
      else if (iupStrEqualNoCase(numbering, "UCROMAN"))
        listFormat.setStyle(QTextListFormat::ListUpperRoman);
      else
        listFormat.setStyle(QTextListFormat::ListDisc);

      const char* style = iupAttribGet(formattag, "NUMBERINGSTYLE");
      if (style)
      {
        if (iupStrEqualNoCase(style, "RIGHTPARENTHESIS"))
        {
          listFormat.setNumberPrefix(QString());
          listFormat.setNumberSuffix(QStringLiteral(")"));
        }
        else if (iupStrEqualNoCase(style, "PARENTHESES"))
        {
          listFormat.setNumberPrefix(QStringLiteral("("));
          listFormat.setNumberSuffix(QStringLiteral(")"));
        }
        else if (iupStrEqualNoCase(style, "PERIOD"))
        {
          listFormat.setNumberPrefix(QString());
          listFormat.setNumberSuffix(QStringLiteral("."));
        }
        else if (iupStrEqualNoCase(style, "NONUMBER"))
        {
          listFormat.setNumberPrefix(QString());
          listFormat.setNumberSuffix(QString());
        }
      }

      const char* numberingtab = iupAttribGet(formattag, "NUMBERINGTAB");
      if (numberingtab)
      {
        int tabval = 0;
        if (iupStrToInt(numberingtab, &tabval))
          listFormat.setIndent(tabval / 8);
      }

      cursor.createList(listFormat);
    }
  }
}
