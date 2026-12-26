#include "agui_si.h"
#include "ascripthub.h"
#include "ajscriptmanager.h"
#include "guitools.h"
#include "alineedit.h"
#include "aguifromscrwin.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QSpacerItem>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QFont>
#include <QFrame>
#include <QDebug>
#include <QIntValidator>
#include <QDoubleValidator>
#include <QCompleter>
#include <QApplication>
#include <QFileDialog>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QThread>
#include <utility>

#ifdef ANTS3_PYTHON
    #include "apythonscriptmanager.h"
#endif

AGui_SI::AGui_SI(AGuiFromScrWin * win) :
    Win(win)
{
    connect(Win, &AGuiFromScrWin::windowClosed, this, &AGui_SI::windowClosed);
    Description = "Build an interactive window. Use unique control names and an empty string for the root layout. "
                  "Programmatic updates do not trigger callbacks. Each action runs on the script worker with the window disabled.";
    Help["buttonNew"] = "Add a push button to the named layout.";
    Help["buttonSetText"] = "Set the button caption and optional bold style.";
    Help["labelNew"] = "Add a label to the named layout.";
    Help["labelSetText"] = "Set the label text.";
    Help["editNew"] = "Add a single-line input field.";
    Help["editSetText"] = "Set the field text without invoking its callback.";
    Help["editGetText"] = "Return the current field text.";
    Help["editSetIntValidator"] = "Restrict integer input to the specified range. Check for incomplete input before using the value.";
    Help["editSetDoubleValidator"] = "Restrict numeric input by range and decimal places. Check for incomplete input before using the value.";
    Help["editSetCompleter"] = "Offer completions from an array of strings.";
    Help["comboboxNew"] = "Add an empty drop-down list.";
    Help["comboboxAppend"] = "Append an array of entries without invoking the selection callback.";
    Help["comboboxSetSelected"] = "Select the first exact text match without invoking the callback. Missing text aborts the script.";
    Help["comboboxClear"] = "Remove all entries without invoking the callback.";
    Help["comboboxGetSelected"] = "Return the selected text or an empty string if no item is selected.";
    Help["textNew"] = "Add a multiline text field.";
    Help["textClear"] = "Clear the multiline field.";
    Help["textAppendPlainText"] = "Append a plain text paragraph.";
    Help["textAppendHtml"] = "Append an HTML paragraph.";
    Help["textGet"] = "Return the plain text of the multiline field.";
    Help["checkboxNew"] = "Add a checkbox with optional text and initial state.";
    Help["checkboxSetText"] = "Set the checkbox caption.";
    Help["checkboxSetChecked"] = "Set the checked state without invoking the callback.";
    Help["checkboxIsChecked"] = "Return true if the checkbox is checked.";
    Help["setToolTip"] = "Set the tooltip for a control.";
    Help["addStretch"] = "Insert expanding space to group related controls.";
    Help["addHorizontalLine"] = "Separate groups of controls with a horizontal line.";
    Help["addVerticalLine"] = "Separate groups of controls with a vertical line.";
    Help["verticalLayout"] = "Add a vertical layout to the parent layout. Use an empty parent name for the root.";
    Help["horizontalLayout"] = "Add a horizontal layout to the parent layout. Use an empty parent name for the root.";
    Help["messageBox"] = "Show a message and wait for dismissal.";
    Help["show"] = "Show the window. Actions are handled after the main script body finishes. Closing the window ends the session.";
    Help["close"] = "Close the window. The current function continues until it returns.";
    Help["resize"] = "Resize the window in pixels.";
    Help["move"] = "Move the window to the given screen coordinates.";
    Help["setAlwaysOnTop"] = "Request an always-on-top window before calling show().";
    Help["setWidgetTitle"] = "Set the window title.";
    Help["setEnabled"] = "Enable or disable a control. The window remains disabled during a callback.";
    Help["setVisible"] = "Show or hide an individual control.";
    Help["getOpenFileName"] = "Choose an existing file. Optional title, initial path and filter. Cancel returns an empty string.";
    Help["getSaveFileName"] = "Choose a file name for saving. Optional title, initial path and filter. Cancel returns an empty string.";
    Help["getExistingDirectory"] = "Choose an existing directory. Optional title and initial path. Cancel returns an empty string.";
    Help["setMinimumWidth"] = "Set the minimum width of a control in pixels.";
    Help["setMinimumHeight"] = "Set the minimum height of a control in pixels.";
    Help["setMaximumWidth"] = "Set the maximum width of a control in pixels.";
    Help["setMaximumHeight"] = "Set the maximum height of a control in pixels.";

    const QString callback = " Supply a function name (JavaScript on Qt 6 also accepts a function). No arguments are passed.";
    Help["buttonOnClick"] = "Run on button click." + callback;
    Help["buttonOnRightClick"] = "Run on a context menu request." + callback;
    Help["editOnTextModified"] = "Run on Return or when a modified field loses focus, subject to validation." + callback;
    Help["comboboxOnSelectionChanged"] = "Run when the user changes the selected index." + callback;
    Help["checkboxOnClick"] = "Run when the user clicks the checkbox." + callback;
}

bool AGui_SI::beforeRun()
{
    Pending = Closed;
    NeedsInit = true;
    return true;
}

void AGui_SI::runGui(const std::function<void(QString &)> & operation)
{
    if (Pending == Aborted) return;
    QString error;
    const bool completed = Win->runOnGuiThread([&]()
    {
        if (Pending == Aborted) return;
        QScopedValueRollback<bool> updating(Updating, true);
        // Ordinary scripts should not wait for a GUI round trip.
        if (NeedsInit)
        {
            Widgets.clear();
            Layouts.clear();
            Layouts.insert("", Win->resetLayout());
            Win->setEnabled(true);
            NeedsInit = false;
        }
        operation(error);
    });
    if (!completed) abort("Could not execute the GUI operation");
    else if (!error.isEmpty()) abort(error);
}

void AGui_SI::requestAction(int index)
{
    // GUI thread. Reserve the action before disabling can cause focus changes.
    if (Updating) return;
    int expected = Ready;
    if (Pending.compare_exchange_strong(expected, index))
        Win->setEnabled(false);
}

void AGui_SI::windowClosed()
{
    int state = Pending;
    while (state != Aborted && state != Closed)
        if (Pending.compare_exchange_weak(state, Closed)) break;
}

void AGui_SI::abortRun()
{
    // Can also be called by Stop on the GUI thread. Never wait for the worker here.
    Pending = Aborted;
}

bool AGui_SI::afterRun()
{
    if (NeedsInit)
    {
        Handlers.clear();
        return true;
    }

    // A setup error after show() must not leave the worker waiting for input.
    AScriptHub & hub = AScriptHub::getInstance();
    if (Lang == EScriptLanguage::JavaScript && hub.getJScriptManager().isError()) abortRun();
#ifdef ANTS3_PYTHON
    if (Lang == EScriptLanguage::Python && hub.getPythonManager().isError()) abortRun();
#endif

    for (;;)
    {
        int index = Pending;
        if (index == Closed || index == Aborted) break;
        if (index < 0)
        {
            QThread::usleep(100);
            QApplication::processEvents();
            continue;
        }
        if (!Pending.compare_exchange_strong(index, Executing)) continue;

        // A callback can register another callback and reallocate the vector.
        const Handler handler = Handlers[index];
        if (!handler.Call())
        {
            if (Pending != Aborted) abort("Callback failed for widget " + handler.Widget);
            break;
        }

        if (Pending == Closed || Pending == Aborted) break;
        runGui([&](QString &)
        {
            int expected = Executing;
            if (Pending.compare_exchange_strong(expected, Ready) || expected == Ready)
                Win->setEnabled(true);
        });
    }

    const bool cleanedUp = Win->runOnGuiThread([this]()
    {
        Win->hide();
        Win->setEnabled(true);
    });
#ifdef ANTS3_PYTHON
    // Stop can post KeyboardInterrupt while no Python bytecode is executing.
    if (Lang == EScriptLanguage::Python && Pending == Aborted)
        hub.getPythonManager().checkSignals();
#endif
    Handlers.clear(); // release JavaScript values on the worker before engine shutdown
    if (!cleanedUp) abort("Could not close the script window");
    return cleanedUp;
}

void AGui_SI::buttonNew(QString name, QString addTo, QString text)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QPushButton * b = new QPushButton(text);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        Widgets.insert(name, b);
        lay->addWidget(b);
    });
}

void AGui_SI::buttonSetText(QString name, QString text, bool bold)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QPushButton * b = dynamic_cast<QPushButton*>(w);
        if (!b) error = "Button " + name + " does not exist";
        else
        {
            b->setText(text);
            QFont fo = b->font();
            fo.setBold(bold);
            b->setFont(fo);
        }
    });
}

void AGui_SI::labelNew(QString name, QString addTo, QString text)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QLabel * l = new QLabel(text);
        Widgets.insert(name, l);
        lay->addWidget(l);
    });
}

void AGui_SI::labelSetText(QString name, QString labelText)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QLabel * l = dynamic_cast<QLabel*>(w);
        if (!l)
        {
            error = "Label " + name + " does not exist";
            return;
        }
        l->setText(labelText);
    });
}

void AGui_SI::editNew(QString name, QString addTo, QString text)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        ALineEdit * e = new ALineEdit(text);
        Widgets.insert(name, e);
        lay->addWidget(e);
    });
}

void AGui_SI::editSetText(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        ALineEdit * e = dynamic_cast<ALineEdit*>(w);
        if (!e) error = "Edit box " + name + " does not exist";
        else e->setText(text);
    });
}

QString AGui_SI::editGetText(QString name)
{
    QString result;
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        ALineEdit * e = dynamic_cast<ALineEdit*>(w);
        if (!e)
        {
            error = "Edit box " + name + " does not exist";
            return;
        }
        result = e->text();
    });
    return result;
}

void AGui_SI::editSetIntValidator(QString name, int min, int max)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        ALineEdit * e = dynamic_cast<ALineEdit*>(w);
        if (!e) error = "Edit box " + name + " does not exist";
        else
        {
            const QValidator * old = e->validator();
            if (old) delete old;

            QValidator * validator = new QIntValidator(min, max, e);
            e->setValidator(validator);
        }
    });
}

void AGui_SI::editSetDoubleValidator(QString name, double min, double max, int decimals)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        ALineEdit * e = dynamic_cast<ALineEdit*>(w);
        if (!e) error = "Edit box " + name + " does not exist";
        else
        {
            const QValidator * old = e->validator();
            if (old) delete old;

            QValidator * validator = new QDoubleValidator(min, max, decimals, e);
            e->setValidator(validator);
        }
    });
}

void AGui_SI::editSetCompleter(QString name, QVariant arrayOfStrings)
{
    QStringList items;
    const QVariantList values = arrayOfStrings.toList();
    for (const QVariant & value : values) items.append(value.toString());

    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        ALineEdit * e = dynamic_cast<ALineEdit*>(w);
        if (!e) error = "Edit box " + name + " does not exist";
        else
        {
            const QCompleter * old = e->completer();
            if (old) delete old;

            QCompleter * completer = new QCompleter(items, e);
            completer->setCaseSensitivity(Qt::CaseInsensitive); //Qt::CaseSensitive
            completer->setCompletionMode(QCompleter::PopupCompletion);
            //completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
            completer->setFilterMode(Qt::MatchContains);
            completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
            completer->setWrapAround(false);
            e->setCompleter(completer);
        }
    });
}

void AGui_SI::comboboxNew(QString name, QString addTo)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QComboBox * e = new QComboBox();
        //e->setEditable(editable);
        Widgets.insert(name, e);
        lay->addWidget(e);
    });
}

void AGui_SI::comboboxAppend(QString name, QVariant entries)
{
    QStringList items;
    const QVariantList values = entries.toList();
    for (const QVariant & value : values) items.append(value.toString());

    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QComboBox * e = dynamic_cast<QComboBox*>(w);
        if (!e) error = "Combobox " + name + " does not exist";
        else
        {
            const QSignalBlocker blocker(e);
            e->addItems(items);
        }
    });
}

void AGui_SI::comboboxSetSelected(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QComboBox * box = dynamic_cast<QComboBox*>(Widgets.value(name));
        if (!box)
        {
            error = "Combobox " + name + " does not exist";
            return;
        }
        const int index = box->findText(text, Qt::MatchExactly | Qt::MatchCaseSensitive);
        if (index < 0)
        {
            error = "Combobox " + name + " has no entry: " + text;
            return;
        }
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(index);
    });
}

void AGui_SI::comboboxClear(QString name)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QComboBox * e = dynamic_cast<QComboBox*>(w);
        if (!e) error = "Combobox " + name + " does not exist";
        else
        {
            const QSignalBlocker blocker(e);
            e->clear();
        }
    });
}

QString AGui_SI::comboboxGetSelected(QString name)
{
    QString result;
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QComboBox * e = dynamic_cast<QComboBox*>(w);
        if (!e)
        {
            error = "Combobox " + name + " does not exist";
            return;
        }
        result = e->currentText();
    });
    return result;
}

void AGui_SI::textNew(QString name, QString addTo, QString text)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QPlainTextEdit * t = new QPlainTextEdit(text);
        Widgets.insert(name, t);
        lay->addWidget(t);
    });
}

void AGui_SI::textClear(QString name)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QPlainTextEdit * t = dynamic_cast<QPlainTextEdit*>(w);
        if (!t)
        {
            error = "Text box " + name + " does not exist";
            return;
        }
        t->clear();
    });
}

void AGui_SI::textAppendPlainText(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QPlainTextEdit * t = dynamic_cast<QPlainTextEdit*>(w);
        if (!t)
        {
            error = "Text box " + name + " does not exist";
            return;
        }
        t->appendPlainText(text);
    });
}

void AGui_SI::textAppendHtml(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QPlainTextEdit * t = dynamic_cast<QPlainTextEdit*>(w);
        if (!t)
        {
            error = "Text box " + name + " does not exist";
            return;
        }
        t->appendHtml(text);
    });
}

QString AGui_SI::textGet(QString name)
{
    QString result;
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QPlainTextEdit * t = dynamic_cast<QPlainTextEdit*>(w);
        if (!t)
        {
            error = "Text box " + name + " does not exist";
            return;
        }
        result = t->document()->toPlainText();
    });
    return result;
}

void AGui_SI::checkboxNew(QString name, QString addTo, QString text, bool checked)
{
    runGui([&](QString & error)
    {
        if (Widgets.contains(name))
        {
            error = "Widget " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QCheckBox * cb = new QCheckBox(text);
        cb->setChecked(checked);
        Widgets.insert(name, cb);
        lay->addWidget(cb);
    });
}

void AGui_SI::checkboxSetText(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QCheckBox * cb = dynamic_cast<QCheckBox*>(w);
        if (!cb) error = "Checkbox " + name + " does not exist";
        else cb->setText(text);
    });
}

void AGui_SI::checkboxSetChecked(QString name, bool checked)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QCheckBox * cb = dynamic_cast<QCheckBox*>(w);
        if (!cb) error = "Checkbox " + name + " does not exist";
        else cb->setChecked(checked);
    });
}

bool AGui_SI::checkboxIsChecked(QString name)
{
    bool result = false;
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        QCheckBox * cb = dynamic_cast<QCheckBox*>(w);
        if (!cb)
        {
            error = "Checkbox " + name + " does not exist";
            return;
        }
        result = cb->isChecked();
    });
    return result;
}

void AGui_SI::setMinimumWidth(QString name, int min)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setMinimumWidth(min);
    });
}

void AGui_SI::setMinimumHeight(QString name, int min)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setMinimumHeight(min);
    });
}

void AGui_SI::setMaximumWidth(QString name, int max)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setMaximumWidth(max);
    });
}

void AGui_SI::setMaximumHeight(QString name, int max)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setMaximumHeight(max);
    });
}

void AGui_SI::setToolTip(QString name, QString text)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setToolTip(text);
    });
}

void AGui_SI::addStretch(QString addTo)
{
    runGui([&](QString & error)
    {
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QVBoxLayout * v = dynamic_cast<QVBoxLayout*>(lay);
        if (v) v->addStretch();
        else
        {
            QHBoxLayout * h = dynamic_cast<QHBoxLayout*>(lay);
            if (h) h->addStretch();
        }
    });
}

void AGui_SI::addHorizontalLine(QString addTo)
{
    runGui([&](QString & error)
    {
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QFrame * e = new QFrame;
        e->setFrameShape(QFrame::HLine);
        e->setFrameShadow(QFrame::Raised);
        lay->addWidget(e);
    });
}

void AGui_SI::addVerticalLine(QString addTo)
{
    runGui([&](QString & error)
    {
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QFrame * e = new QFrame;
        e->setFrameShape(QFrame::VLine);
        e->setFrameShadow(QFrame::Raised);
        lay->addWidget(e);
    });
}

void AGui_SI::verticalLayout(QString name, QString addTo)
{
    runGui([&](QString & error)
    {
        if (Layouts.contains(name))
        {
            error = "Layout " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QVBoxLayout * l = new QVBoxLayout();
        Layouts.insert(name, l);

        QVBoxLayout * v = dynamic_cast<QVBoxLayout*>(lay);
        if (v) v->addLayout(l);
        else
        {
            QHBoxLayout * h = dynamic_cast<QHBoxLayout*>(lay);
            if (h) h->addLayout(l);
        }
    });
}

void AGui_SI::horizontalLayout(QString name, QString addTo)
{
    runGui([&](QString & error)
    {
        if (Layouts.contains(name))
        {
            error = "Layout " + name + " already exists";
            return;
        }
        QLayout * lay = Layouts.value(addTo, 0);
        if (!lay)
        {
            error = "Layout " + addTo + " does not exist";
            return;
        }
        QHBoxLayout * l = new QHBoxLayout();
        Layouts.insert(name, l);

        QVBoxLayout * v = dynamic_cast<QVBoxLayout*>(lay);
        if (v) v->addLayout(l);
        else
        {
            QHBoxLayout * h = dynamic_cast<QHBoxLayout*>(lay);
            if (h) h->addLayout(l);
        }
    });
}

void AGui_SI::messageBox(QString text)
{
    runGui([&](QString &)
    {
        guitools::message(text, Win);
    });
}

void AGui_SI::show()
{
    runGui([&](QString &)
    {
        int expected = Closed;
        Pending.compare_exchange_strong(expected, Ready);
        Win->restoreGeomStatus();
        Win->showNormal();
        Win->activateWindow();
    });
}

void AGui_SI::close()
{
    runGui([&](QString &){ Win->close(); });
}

void AGui_SI::setWidgetTitle(QString title)
{
    runGui([&](QString &)
    {
        Win->setWindowTitle(title);
    });
}

void AGui_SI::resize(int width, int height)
{
    runGui([&](QString &){ Win->resize(width, height); });
}

void AGui_SI::move(int x, int y)
{
    runGui([&](QString &){ Win->move(x, y); });
}

void AGui_SI::setAlwaysOnTop()
{
    runGui([&](QString &){ Win->setWindowFlag(Qt::WindowStaysOnTopHint); });
}

void AGui_SI::setEnabled(QString name, bool flag)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setEnabled(flag);
    });
}

void AGui_SI::setVisible(QString name, bool flag)
{
    runGui([&](QString & error)
    {
        QWidget * w = Widgets.value(name, 0);
        if (!w) error = "Widget " + name + " does not exist";
        else w->setVisible(flag);
    });
}

QString AGui_SI::getOpenFileName(QString title, QString initialPath, QString filter)
{
    QString path;
    runGui([&](QString &)
    {
        path = QFileDialog::getOpenFileName(Win, title, initialPath, filter);
    });
    return path;
}

QString AGui_SI::getSaveFileName(QString title, QString initialPath, QString filter)
{
    QString path;
    runGui([&](QString &)
    {
        path = QFileDialog::getSaveFileName(Win, title, initialPath, filter);
    });
    return path;
}

QString AGui_SI::getExistingDirectory(QString title, QString initialPath)
{
    QString path;
    runGui([&](QString &)
    {
        path = QFileDialog::getExistingDirectory(Win, title, initialPath);
    });
    return path;
}

void AGui_SI::bindAction(const QString & name, Action action, Callback callback)
{
    const int index = static_cast<int>(Handlers.size());
    Handlers.push_back({name, std::move(callback)});
    runGui([&](QString & error)
    {
        QWidget * widget = Widgets.value(name);
        const auto trigger = [this, index](){ requestAction(index); };
        QMetaObject::Connection connection;
        switch (action)
        {
        case Action::Click:
            if (auto * control = dynamic_cast<QPushButton*>(widget))
                connection = connect(control, &QPushButton::clicked, Win, trigger);
            break;
        case Action::RightClick:
            if (auto * control = dynamic_cast<QPushButton*>(widget))
                connection = connect(control, &QPushButton::customContextMenuRequested, Win, trigger);
            break;
        case Action::Edit:
            if (auto * control = dynamic_cast<ALineEdit*>(widget))
            {
                // setText() clears isModified(), but Qt can still emit editingFinished
                // on a later focus loss. Count user completion and explicit Return as edits.
                connect(control, &ALineEdit::textChanged, Win, [this, control]()
                {
                    if (!Updating) control->setModified(true); // includes ALineEdit completion
                });
                connect(control, &ALineEdit::returnPressed, Win, [control]()
                {
                    control->setModified(true);
                });
                connection = connect(control, &ALineEdit::editingFinished, Win, [control, trigger]()
                {
                    if (!control->isModified()) return;
                    control->setModified(false);
                    trigger();
                });
            }
            break;
        case Action::Select:
            if (auto * control = dynamic_cast<QComboBox*>(widget))
                connection = connect(control, QOverload<int>::of(&QComboBox::currentIndexChanged), Win, trigger);
            break;
        case Action::Check:
            if (auto * control = dynamic_cast<QCheckBox*>(widget))
                connection = connect(control, &QCheckBox::clicked, Win, trigger);
            break;
        }
        if (!connection) error = "Missing or incompatible control for callback: " + name;
    });
}

// ---- JavaScript ----

AGui_JS_SI::AGui_JS_SI(AGuiFromScrWin * win) :
    AGui_SI(win) {}

void AGui_JS_SI::bind(const QString & name, Action action, const QJSValue & function)
{
    if (function.isCallable())
    {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        abort("Use a function name for GUI callbacks on Qt 5");
#else
        bindAction(name, action, [function](){ return !function.call().isError(); });
#endif
        return;
    }

    const QString functionName = function.toString();
    bindAction(name, action, [functionName]()
    {
        return AScriptHub::getInstance().getJScriptManager().callFunctionNoArguments(functionName);
    });
}

void AGui_JS_SI::buttonOnClick(QString name, QJSValue scriptFunction)
{
    bind(name, Action::Click, scriptFunction);
}

void AGui_JS_SI::buttonOnRightClick(QString name, QJSValue scriptFunction)
{
    bind(name, Action::RightClick, scriptFunction);
}

void AGui_JS_SI::editOnTextModified(QString name, QJSValue scriptFunction)
{
    bind(name, Action::Edit, scriptFunction);
}

void AGui_JS_SI::comboboxOnSelectionChanged(QString name, QJSValue scriptFunction)
{
    bind(name, Action::Select, scriptFunction);
}

void AGui_JS_SI::checkboxOnClick(QString name, QJSValue scriptFunction)
{
    bind(name, Action::Check, scriptFunction);
}

#ifdef ANTS3_PYTHON
// ---- Python ----

AGui_Py_SI::AGui_Py_SI(AGuiFromScrWin * win) :
    AGui_SI(win) {}

void AGui_Py_SI::bind(const QString & name, Action action, const QString & function)
{
    if (!AScriptHub::getInstance().getPythonManager().isCallable(function))
    {
        abort("Not a callable Python function: " + function);
        return;
    }
    bindAction(name, action, [function]()
    {
        return AScriptHub::getInstance().getPythonManager().callFunctionNoArguments(function);
    });
}

void AGui_Py_SI::buttonOnClick(QString name, QString scriptFunctionName)
{
    bind(name, Action::Click, scriptFunctionName);
}

void AGui_Py_SI::buttonOnRightClick(QString name, QString scriptFunctionName)
{
    bind(name, Action::RightClick, scriptFunctionName);
}

void AGui_Py_SI::editOnTextModified(QString name, QString scriptFunctionName)
{
    bind(name, Action::Edit, scriptFunctionName);
}

void AGui_Py_SI::comboboxOnSelectionChanged(QString name, QString scriptFunctionName)
{
    bind(name, Action::Select, scriptFunctionName);
}

void AGui_Py_SI::checkboxOnClick(QString name, QString scriptFunctionName)
{
    bind(name, Action::Check, scriptFunctionName);
}

#endif
