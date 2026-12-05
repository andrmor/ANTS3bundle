#ifndef AINTERACTIONLOGGERDIALOG_H
#define AINTERACTIONLOGGERDIALOG_H

#include <QDialog>
#include "aparticlerunsettings.h"

namespace Ui { class AInteractionLoggerDialog; }
class QPushButton;

class AInteractionLoggerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AInteractionLoggerDialog(const AInteractionLoggerSettings & settings, QWidget * parent = nullptr);
    ~AInteractionLoggerDialog();
    const AInteractionLoggerSettings & getSettings() const { return Draft; }

private slots:
    void on_cobCategory_currentIndexChanged(int index);
    void on_cobSubtype_currentIndexChanged(int index);
    void on_pbAddType_clicked();
    void on_pbAddName_clicked();
    void on_lwProcesses_currentRowChanged(int row);
    void on_pbRemove_clicked();
    void on_pbInfo_clicked();
    void on_pbAccept_clicked();
    void on_pbCancel_clicked();

private:
    AInteractionLoggerSettings currentSettings() const;
    void updateStatus();
    void appendSelection(const AInteractionLoggerSettings::ProcessSelection & selection, QPushButton * button);
    AInteractionLoggerSettings Draft;
    Ui::AInteractionLoggerDialog * ui = nullptr;
};

#endif // AINTERACTIONLOGGERDIALOG_H
