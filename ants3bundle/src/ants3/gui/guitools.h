#ifndef GUITOOLS_H
#define GUITOOLS_H

#include <QString>
#include <QIcon>

#include <vector>

class QWidget;
class QJsonObject;
class QLineEdit;
class QCheckBox;
class QSpinBox;
class QComboBox;
class QTabWidget;
class QGraphicsItem;
class AGeoObject;
class QGraphicsScene;
class QBrush;
class QFrame;
class QStackedWidget;
class TH1;

namespace guitools
{
    void message(QString text, QWidget* parent = nullptr);
    void warning(QString text, QWidget * parent = nullptr);
    void error(QString text, QWidget * parent = nullptr);
    void message1(const QString & text, const QString &title, QWidget * parent = nullptr);
    void messageHtml(const QString & text, const QString &title, QWidget * parent = nullptr);
    void message1notModal(const QString & text, const QString &title, QWidget * parent = nullptr);
    bool confirm(const QString &text, QWidget* parent = nullptr);

    void inputInteger(const QString & text, int & input, int min, int max, QWidget * parent = nullptr);
    void inputString(const QString & label, QString & input, QWidget * parent = nullptr);

    bool assureWidgetIsWithinVisibleArea(QWidget* w);

    QIcon   createColorCircleIcon(QSize size, Qt::GlobalColor color);
    QPixmap createColorCirclePixmap(QSize size, Qt::GlobalColor color);

    QString dialogSaveFile(QWidget * parent, const QString & text, const QString & filePattern);
    QString dialogLoadFile(QWidget * parent, const QString & text, const QString & filePattern);

    QString dialogDirectory(QWidget * parent, const QString & text, const QString & initialDir, bool DefaultRead = false, bool DefaultWrite = false);

    bool    extractNumbersFromQString(const QString & input, std::vector<int> & extracted);

    bool isDarkTheme();

    void parseJsonToQLineEdit(const QJsonObject & json, const QString & name, QLineEdit * le);
    void parseJsonToQCheckBox(const QJsonObject & json, const QString & name, QCheckBox * cb);
    void parseJsonToQSpinBox(const QJsonObject & json, const QString & name, QSpinBox * sb);
    void parseJsonToQComboBox(const QJsonObject & json, const QString & name, QComboBox * cob);
    void parseJsonToQTabWidget(const QJsonObject & json, const QString & name, QTabWidget * tw);

    QGraphicsItem * addGeoObjectToScene(AGeoObject * obj, QGraphicsScene * scene, double GVscale, QBrush & brush);

    QFrame * makeLine(bool horizontal);

    // A QStackedWidget takes the size of its largest page, hidden pages included.
    // After this call, only the current page decides the size (now and on every page change).
    void fitStackedWidgetToCurrentPage(QStackedWidget * sw);

    void setHistAxisTitles(TH1 * h, QString xaxis, QString yaxis, QString zaxis);

}

#endif // GUITOOLS_H
