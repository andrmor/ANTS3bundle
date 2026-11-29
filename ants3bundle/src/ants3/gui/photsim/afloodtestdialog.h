#ifndef AFLOODTESTDIALOG_H
#define AFLOODTESTDIALOG_H

#include <QDialog>
#include <vector>

class APhotonBombsSettings;
class AFloodSettings;
class QSpinBox;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class TObject;
class QCloseEvent;
class QJsonObject;

// Generates flood positions with the same code as lsim and shows their distributions in the graph window
class AFloodTestDialog : public QDialog
{
    Q_OBJECT

public:
    AFloodTestDialog(const APhotonBombsSettings & bombSettings, QWidget * parent = nullptr);

    QJsonObject writeToJson() const;
    void readFromJson(const QJsonObject & js);
    void refresh();

signals:
    void requestDraw(TObject * obj, const QString & options, bool transferOwnership, bool focusWindow);

protected:
    void closeEvent(QCloseEvent * event) override;
    void reject() override;

private:
    const APhotonBombsSettings & BombSet;

    QSpinBox     * sbPoints   = nullptr;
    QCheckBox    * cbLimits   = nullptr;
    QCheckBox    * cbLocal    = nullptr;
    QComboBox    * cobDimension = nullptr;
    QComboBox    * cobQuantity = nullptr;
    QSpinBox     * sbBins1D   = nullptr;
    QSpinBox     * sbBinsX    = nullptr;
    QSpinBox     * sbBinsY    = nullptr;
    QCheckBox    * cbAutoRange = nullptr;
    QWidget      * SettingsPanel = nullptr;
    QWidget      * RangeRows[2] = {};
    QLabel       * labRange[2] = {};
    QLabel       * labBinsX = nullptr;
    QLabel       * labBinsY = nullptr;
    QLineEdit    * leFrom[2];
    QLineEdit    * leTo[2];
    QCheckBox    * cbOverlay  = nullptr;
    QPushButton  * pbGenerate = nullptr;
    QPushButton  * pbAbort    = nullptr;
    QLabel       * labStatus  = nullptr;

    bool ApplyLimitsPreference = true;
    bool bAbortRequested = false;
    bool Generating = false;
    bool CloseRequested = false;

    enum EQuantity {QX, QY, QZ, QR, QAxial, QXY, QXZ, QYZ, QAxialR};
    std::vector<EQuantity> ShownQuantities;
    EQuantity SelectedQuantity[2] = {QX, QXY};

    void updateQuantities();
    void updateControls();
    void generate();

    int    dimension() const;
    void   autoRange(const AFloodSettings & fs, EQuantity q, bool local, double * from, double * to) const;
    static void quantityValues(const AFloodSettings & fs, EQuantity q, const double * global, bool local, double * out);
    static QString quantityTitle(EQuantity q, int index);
    static int  profileCoordinate(const AFloodSettings & fs, EQuantity q);   // -1 if not a profile coordinate
};

#endif // AFLOODTESTDIALOG_H
