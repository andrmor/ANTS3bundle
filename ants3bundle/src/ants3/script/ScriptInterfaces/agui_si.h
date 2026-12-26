#ifndef AINTERFACETOGUISCRIPT_H
#define AINTERFACETOGUISCRIPT_H

#include "ascriptinterface.h"

#include <atomic>
#include <functional>
#include <vector>

#include <QString>
#include <QVariant>
#include <QMap>

class AGuiFromScrWin;
class QLayout;
class QWidget;

// abstract base class: JS and Python have different function call implementation --> see below
class AGui_SI : public AScriptInterface
{
    Q_OBJECT
public:
    AGui_SI(AGuiFromScrWin * parent);

    bool beforeRun() override;
    bool afterRun() override;
    void abortRun() override;

public slots:
    void buttonNew(QString name, QString addTo, QString text = "");
    void buttonSetText(QString name, QString text, bool bold = false);

    void labelNew(QString name, QString addTo, QString text);
    void labelSetText(QString name, QString labelText);

    void editNew(QString name, QString addTo, QString text = "");
    void editSetText(QString name, QString text);
    QString editGetText(QString name);
    void editSetIntValidator(QString name, int min, int max);
    void editSetDoubleValidator(QString name, double min, double max, int decimals);
    void editSetCompleter(QString name, QVariant arrayOfStrings);

    void comboboxNew(QString name, QString addTo);
    void comboboxAppend(QString name, QVariant entries);
    void comboboxSetSelected(QString name, QString text);
    void comboboxClear(QString name);
    QString comboboxGetSelected(QString name);

    void textNew(QString name, QString addTo, QString text = "");
    void textClear(QString name);
    void textAppendPlainText(QString name, QString text);
    void textAppendHtml(QString name, QString text);
    QString textGet(QString name);

    void checkboxNew(QString name, QString addTo, QString text = "", bool checked = false);
    void checkboxSetText(QString name, QString text);
    void checkboxSetChecked(QString name, bool checked);
    bool checkboxIsChecked(QString name);

    void setMinimumWidth(QString name, int min);
    void setMinimumHeight(QString name, int min);
    void setMaximumWidth(QString name, int max);
    void setMaximumHeight(QString name, int max);

    void setToolTip(QString name, QString text);

    void addStretch(QString addTo);
    void addHorizontalLine(QString addTo);
    void addVerticalLine(QString addTo);

    void verticalLayout(QString name, QString addTo);
    void horizontalLayout(QString name, QString addTo);

    void messageBox(QString text);

    void show();
    void close();
    void resize(int width, int height);
    void move(int x, int y);
    void setAlwaysOnTop();
    void setWidgetTitle(QString title);

    void setEnabled(QString name, bool flag);
    void setVisible(QString name, bool flag);

    QString getOpenFileName(QString title = "", QString initialPath = "", QString filter = "");
    QString getSaveFileName(QString title = "", QString initialPath = "", QString filter = "");
    QString getExistingDirectory(QString title = "", QString initialPath = "");

protected:
    AGuiFromScrWin * Win = nullptr;

    enum class Action { Click, RightClick, Edit, Select, Check };
    using Callback = std::function<bool()>;
    void bindAction(const QString & name, Action action, Callback callback);

private:
    // Only the script worker owns and invokes callbacks. The window sends an index.
    struct Handler
    {
        QString Widget;
        Callback Call;
    };
    std::vector<Handler> Handlers;
    enum State { Aborted = -4, Closed = -3, Executing = -2, Ready = -1 };
    std::atomic<int> Pending {Closed}; // non-negative values are handler indices

    QMap<QString, QWidget*> Widgets;
    QMap<QString, QLayout*> Layouts;
    bool NeedsInit = true;
    bool Updating = false;

    void runGui(const std::function<void(QString &)> & operation);
    void requestAction(int index);
    void windowClosed();
};

// ---- JavaScript ----

#include <QJSValue>
class AGui_JS_SI : public AGui_SI
{
    Q_OBJECT
public:
    AGui_JS_SI(AGuiFromScrWin * win);

    AScriptInterface * cloneBase() const override {return new AGui_JS_SI(Win);}

public slots:
    void buttonOnClick(QString name, QJSValue scriptFunction);
    void buttonOnRightClick(QString name, QJSValue scriptFunction);

    void editOnTextModified(QString name, QJSValue scriptFunction);

    void comboboxOnSelectionChanged(QString name, QJSValue scriptFunction);

    void checkboxOnClick(QString name, QJSValue scriptFunction);

private:
    void bind(const QString & name, Action action, const QJSValue & function);
};

#ifdef ANTS3_PYTHON
// ---- Python ----

class AGui_Py_SI : public AGui_SI
{
    Q_OBJECT
public:
    AGui_Py_SI(AGuiFromScrWin * win);

    AScriptInterface * cloneBase() const override {return new AGui_Py_SI(Win);}

public slots:
    void buttonOnClick(QString name, QString scriptFunctionName);
    void buttonOnRightClick(QString name, QString scriptFunctionName);

    void editOnTextModified(QString name, QString scriptFunctionName);

    void comboboxOnSelectionChanged(QString name, QString scriptFunctionName);

    void checkboxOnClick(QString name, QString scriptFunctionName);

private:
    void bind(const QString & name, Action action, const QString & function);
};
#endif

#endif // AINTERFACETOGUISCRIPT_H
