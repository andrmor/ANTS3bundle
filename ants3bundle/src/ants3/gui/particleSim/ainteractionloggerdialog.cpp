#include "ainteractionloggerdialog.h"
#include "ui_ainteractionloggerdialog.h"
#include "aparticlesimmanager.h"

#include <QRegularExpression>
#include <QStringList>
#include <QToolTip>
#include <QMessageBox>


namespace
{
using Selection = AInteractionLoggerSettings::ProcessSelection;
struct ProcessEntry { int Category; int Subtype; const char * Label; };
const ProcessEntry Catalogue[] = {
    {0, 1, "Coulomb scattering"}, {0, 2, "Ionisation"},
    {0, 3, "Bremsstrahlung"}, {0, 4, "Pair production by charged particle"},
    {0, 5, "Annihilation"}, {0, 11, "Rayleigh scattering"},
    {0, 12, "Photoelectric effect"}, {0, 13, "Compton scattering"},
    {0, 14, "Gamma conversion"},
    {1, 111, "Hadron elastic"}, {1, 121, "Hadron inelastic"},
    {1, 131, "Capture"}, {1, 132, "Muon atomic capture"},
    {1, 141, "Fission"}, {1, 151, "Hadron at rest"},
    {1, 152, "Lepton at rest"}, {1, 161, "Charge exchange"},
    {2, 201, "Decay"}, {2, 210, "Radioactive decay"},
    {3, AInteractionLoggerSettings::CreationSubtype, "Particle creation"}
};

QString describe(const Selection & p)
{
    if (p.Mode == Selection::ByName) return "ByName: " + QString::fromLatin1(p.Name.data());
    if (p.Mode != Selection::ByType) return "Undefined process selection";
    QString text = QString("ByType: %1").arg(p.Subtype);
    for (const auto & e : Catalogue)
        if (e.Subtype == p.Subtype) return text + " - " + e.Label;
    return text;
}

QString joinNames(const std::vector<std::string> & names)
{
    QStringList list;
    for (const auto & name : names) list << QString::fromLatin1(name.data());
    // Distinguish a single invalid empty entry from the valid empty list.
    if (list.size() == 1 && list.first().isEmpty()) return ",";
    return list.join(", ");
}

std::vector<std::string> splitNames(const QString & text)
{
    std::vector<std::string> names;
    for (const auto & name : text.split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts))
        names.push_back(name.toLatin1().toStdString());
    return names;
}
}


AInteractionLoggerDialog::AInteractionLoggerDialog(const AInteractionLoggerSettings & settings, QWidget * parent) :
    QDialog(parent), Draft(settings), ui(new Ui::AInteractionLoggerDialog)
{
    ui->setupUi(this);
    ui->leParticles->setText(joinNames(Draft.Particles));
    ui->leVolumes->setText(joinNames(Draft.Volumes));
    ui->cbPrimary->setChecked(Draft.Primary);
    ui->cbSecondary->setChecked(Draft.Secondary);
    for (const auto & p : Draft.Processes) ui->lwProcesses->addItem(describe(p));
    on_cobCategory_currentIndexChanged(ui->cobCategory->currentIndex());
    on_cobSubtype_currentIndexChanged(ui->cobSubtype->currentIndex());

    connect(ui->leParticles, &QLineEdit::textChanged, this, &AInteractionLoggerDialog::updateStatus);
    connect(ui->leVolumes, &QLineEdit::textChanged, this, &AInteractionLoggerDialog::updateStatus);
    connect(ui->cbPrimary, &QCheckBox::toggled, this, &AInteractionLoggerDialog::updateStatus);
    connect(ui->cbSecondary, &QCheckBox::toggled, this, &AInteractionLoggerDialog::updateStatus);
    updateStatus();

    ui->labProcSpacer->setMinimumHeight(ui->leVolumes->height());
}

AInteractionLoggerDialog::~AInteractionLoggerDialog()
{
    delete ui;
}

void AInteractionLoggerDialog::on_cobCategory_currentIndexChanged(int index)
{
    ui->cobSubtype->clear();
    for (const auto & e : Catalogue)
        if (e.Category == index)
            ui->cobSubtype->addItem(QString("%1 - %2").arg(e.Subtype).arg(e.Label), e.Subtype);
}

void AInteractionLoggerDialog::on_cobSubtype_currentIndexChanged(int)
{
    ui->cobSubtype->setToolTip(ui->cobSubtype->currentText() + "\n" + ui->lwProcesses->toolTip());
}

void AInteractionLoggerDialog::appendSelection(const Selection & p, QPushButton * button)
{
    for (const auto & old : Draft.Processes)
        if (old.Mode == p.Mode && (p.Mode == Selection::ByType ? old.Subtype == p.Subtype : old.Name == p.Name))
        {
            QToolTip::showText(button->mapToGlobal(button->rect().bottomLeft()), "Selection already present.", button);
            return;
        }
    Draft.Processes.push_back(p);
    ui->lwProcesses->addItem(describe(p));
    ui->lwProcesses->setCurrentRow(ui->lwProcesses->count()-1);
    updateStatus();
    QToolTip::showText(button->mapToGlobal(button->rect().bottomLeft()), "Process selection added.", button);
}

void AInteractionLoggerDialog::on_pbAddType_clicked()
{
    if (ui->cobSubtype->currentIndex() < 0) return;
    Selection p;
    p.Subtype = ui->cobSubtype->currentData().toInt();
    appendSelection(p, ui->pbAddType);
}

void AInteractionLoggerDialog::on_pbAddName_clicked()
{
    const QString text = ui->leProcessName->text().trimmed();
    if (text.isEmpty() || text.contains(QRegularExpression("\\s")))
    {
        QToolTip::showText(ui->leProcessName->mapToGlobal(ui->leProcessName->rect().bottomLeft()), "Enter one exact process name.", ui->leProcessName);
        return;
    }
    Selection p;
    p.Mode = Selection::ByName;
    p.Name = text.toLatin1().toStdString();
    appendSelection(p, ui->pbAddName);
    ui->leProcessName->clear();
}

void AInteractionLoggerDialog::on_lwProcesses_currentRowChanged(int row)
{
    ui->pbRemove->setEnabled(row >= 0);
}

void AInteractionLoggerDialog::on_pbRemove_clicked()
{
    const int row = ui->lwProcesses->currentRow();
    if (row < 0) return;
    Draft.Processes.erase(Draft.Processes.begin()+row);
    delete ui->lwProcesses->takeItem(row);
    updateStatus();
}

AInteractionLoggerSettings AInteractionLoggerDialog::currentSettings() const
{
    AInteractionLoggerSettings settings = Draft;
    if (ui->leParticles->text() != joinNames(Draft.Particles)) settings.Particles = splitNames(ui->leParticles->text());
    if (ui->leVolumes->text() != joinNames(Draft.Volumes)) settings.Volumes = splitNames(ui->leVolumes->text());
    settings.Primary = ui->cbPrimary->isChecked();
    settings.Secondary = ui->cbSecondary->isChecked();
    return settings;
}

void AInteractionLoggerDialog::updateStatus()
{
    const QString error = AParticleSimManager::validateInteractionLogger(currentSettings(), true);
    ui->labStatus->setToolTip(error);
    if (error.isEmpty())
    {
        ui->labStatus->setText("Configuration is valid");
        return;
    }

    QString reason = error;
    const QString prefix = "Interaction Logger: ";
    if (reason.startsWith(prefix)) reason.remove(0, prefix.size());
    if (reason == "neither primary nor secondary particles selected") reason = "both particle types disabled";
    else if (reason == "empty process selection") reason = "processes not defined";
    else if (reason.startsWith("The following volumes/wildcards")) reason = "volume selection not found";
    else if (reason.startsWith("invalid volume selector:")) reason = "volume selector syntax";
    else if (reason == "invalid process selection mode") reason = "undefined process selection";
    ui->labStatus->setText("Invalid: " + reason);
}

void AInteractionLoggerDialog::on_pbAccept_clicked()
{
    Draft = currentSettings();
    accept();
}

void AInteractionLoggerDialog::on_pbCancel_clicked()
{
    reject();
}

void AInteractionLoggerDialog::on_pbInfo_clicked()
{
    QMessageBox::information(this, "Interaction logger info",
        "One record per selected step or particle creation; overlapping selections do not duplicate records. "
        "Volume selection uses the pre-step volume (initial volume for creation), case-sensitive names, trailing * for prefix matching, "
        "and leading + for recursive inclusion of physical daughters. Empty particle or volume lists accept all. "
        "Select at least one process before simulation.\n\n"
        "ASCII: #EventIndex, then records with fields:\n"
        "Particle TrackID ParentID Process Subtype X Y Z Time Energy Vx Vy Vz\n"
        "For ordinary interactions, position (mm) and global time (ns) are post-step; kinetic energy (keV) and direction are pre-step. "
        "For charged particles the pre-step state can differ from the state immediately before the discrete interaction.\n\n"
        "Creation (subtype -1, name Creation) is an artificial process. It records the initial state of a primary or secondary "
        "particle when it starts tracking, subject to the same particle, origin and volume filters. "
        "It does not identify the Geant4 creator process. Particles that never start tracking are not recorded.\n\n"
        "Binary: 0xEE + event int; 0xFF + record (two null-terminated strings, three ints, eight doubles in the same field order). "
        "Empty events retain their markers. Common ASCII/binary settings apply.\n\n"
        "Native process names and subtypes depend on the physics configuration. Revalidate selections after changing it.");
}
