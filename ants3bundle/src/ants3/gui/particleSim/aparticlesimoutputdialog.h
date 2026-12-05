#ifndef APARTICLESIMOUTPUTDIALOG_H
#define APARTICLESIMOUTPUTDIALOG_H

#include <QDialog>
#include "aparticlerunsettings.h"


namespace Ui {
class AParticleSimOutputDialog;
}

class AParticleSimOutputDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AParticleSimOutputDialog(QWidget *parent = nullptr);
    ~AParticleSimOutputDialog();

private slots:
    void on_pbAccept_clicked();
    void on_pbChangeDir_clicked();
    void on_cobAsciiBinary_currentIndexChanged(int index);

    void on_pbChangeDir_customContextMenuRequested(const QPoint &pos);

    void on_pbSetDefaultDir_clicked();
    void on_pbConfigureInteractionLogger_clicked();

private:
    void updateInteractionLoggerStatus();
    AParticleRunSettings & RunSet;
    AInteractionLoggerSettings InteractionDraft;

    Ui::AParticleSimOutputDialog * ui = nullptr;
};

#endif // APARTICLESIMOUTPUTDIALOG_H
