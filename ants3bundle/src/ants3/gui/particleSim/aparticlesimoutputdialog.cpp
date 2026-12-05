#include "aparticlesimoutputdialog.h"
#include "ui_aparticlesimoutputdialog.h"
#include "aparticlesimhub.h"

#include <QFileDialog>
#include <QRegularExpression>
#include <QGroupBox>
#include <QFormLayout>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStringList>

AParticleSimOutputDialog::AParticleSimOutputDialog(QWidget *parent) :
    QDialog(parent),
    RunSet(AParticleSimHub::getInstance().Settings.RunSet),
    InteractionDraft(RunSet.InteractionLogger),
    ui(new Ui::AParticleSimOutputDialog)
{
    ui->setupUi(this);

    ui->leOutputDirectory->setText(RunSet.OutputDirectory.data());

    ui->cbSaveConfig->setChecked(RunSet.SaveConfig);

    ui->cobAsciiBinary->setCurrentIndex( RunSet.AsciiOutput ? 0 : 1);
    ui->sbAsciiPrecision->setValue(RunSet.AsciiPrecision);

    ui->cbTrackingData->setChecked(RunSet.SaveTrackingHistory);
    ui->labTracks->setText(RunSet.FileNameTrackingHistory.data());

    ui->cbInteractionLogger->setChecked(InteractionDraft.Enabled);
    ui->labInteractionLog->setText(InteractionDraft.FileName.data());

    ui->cbSaveParticles->setChecked(RunSet.SaveSettings.Enabled);
    ui->labSaveParticles->setText( QString(RunSet.SaveSettings.FileName.data()) );
    ui->leVolume->setText( QString(RunSet.SaveSettings.VolumeName.data()) );
    ui->cbStopTracking->setChecked(RunSet.SaveSettings.StopTrack);
    ui->cbUseTimeWindow->setChecked(RunSet.SaveSettings.TimeWindow);
    ui->ledTimeFrom->setText(QString::number(RunSet.SaveSettings.TimeFrom));
    ui->ledTimeTo->setText(QString::number(RunSet.SaveSettings.TimeTo));

    ui->cbDeposition->setChecked(RunSet.SaveDeposition);
    ui->labDeposition->setText(RunSet.FileNameDeposition.data());
    ui->leDepo->clear();
    QStringList svl;
    for (const auto & s : RunSet.SaveDepositionVolumes) svl << s.data();
    ui->leDepo->setText(svl.join(" "));
    ui->cbDepoIncludeAllScintillators->setChecked(RunSet.SaveDepositionIncludeScintillators);

    ui->cbMonitors->setChecked(RunSet.MonitorSettings.Enabled);
    ui->labMonitors->setText(RunSet.MonitorSettings.FileName.data());

    ui->cbCalorimeters->setChecked(RunSet.CalorimeterSettings.Enabled);
    ui->labCalorimeters->setText(RunSet.CalorimeterSettings.FileName.data());
    ui->cbCalorimeterSaveLog->setChecked(RunSet.CalorimeterSettings.SaveEnergyDepositionLog);

    ui->cbParticleAnalyzers->setChecked(RunSet.AnalyzerSettings.Enabled);
    ui->labParticleAnalyzers->setText(RunSet.AnalyzerSettings.FileName.data());

    resize(width(), height()-50);
}

AParticleSimOutputDialog::~AParticleSimOutputDialog()
{
    delete ui;
}

void AParticleSimOutputDialog::on_pbAccept_clicked()
{
    RunSet.OutputDirectory = ui->leOutputDirectory->text().toLatin1().data();

    RunSet.SaveConfig = ui->cbSaveConfig->isChecked();

    RunSet.AsciiPrecision = ui->sbAsciiPrecision->value();
    RunSet.AsciiOutput = (ui->cobAsciiBinary->currentIndex() == 0);

    InteractionDraft.Enabled = ui->cbInteractionLogger->isChecked();
    RunSet.InteractionLogger = InteractionDraft;

    RunSet.SaveTrackingHistory = ui->cbTrackingData->isChecked();
    //RunSet.FileNameTrackingHistory = ui->leTracks->text().toLatin1().data();

    RunSet.SaveSettings.Enabled = ui->cbSaveParticles->isChecked();
    //RunSet.SaveSettings.FileName = ui->leSaveParticles->text().toLatin1().data();
    RunSet.SaveSettings.VolumeName = ui->leVolume->text().toLatin1().data();
    RunSet.SaveSettings.StopTrack = ui->cbStopTracking->isChecked();
    RunSet.SaveSettings.TimeWindow = ui->cbUseTimeWindow->isChecked();
    RunSet.SaveSettings.TimeFrom = ui->ledTimeFrom->text().toDouble();
    RunSet.SaveSettings.TimeTo = ui->ledTimeTo->text().toDouble();

    RunSet.SaveDeposition = ui->cbDeposition->isChecked();
    //RunSet.FileNameDeposition = ui->leDeposition->text().toLatin1().data();
    const QRegularExpression rx = QRegularExpression("(\\ |\\,|\\n|\\t)"); //separators: ' ' or ',' or '\n' or '\t'
    const QString t = ui->leDepo->text();
    const QStringList sl = t.split(rx, Qt::SkipEmptyParts);
    // !!!*** check for overlaps in names, considering also wildcard
    RunSet.SaveDepositionVolumes.clear();
    for (const QString & s : sl) RunSet.SaveDepositionVolumes.push_back(s.toLatin1().data());
    RunSet.SaveDepositionIncludeScintillators = ui->cbDepoIncludeAllScintillators->isChecked();

    RunSet.MonitorSettings.Enabled = ui->cbMonitors->isChecked();
    //RunSet.MonitorSettings.FileName = ui->leMonitors->text().toLatin1().data();

    RunSet.CalorimeterSettings.Enabled = ui->cbCalorimeters->isChecked();
    //RunSet.CalorimeterSettings.FileName = ui->leCalorimeters->text().toLatin1().data();
    RunSet.CalorimeterSettings.SaveEnergyDepositionLog = ui->cbCalorimeterSaveLog->isChecked();

    RunSet.AnalyzerSettings.Enabled = ui->cbParticleAnalyzers->isChecked();
    //RunSet.AnalyzerSettings.FileName = ui->labParticleAnalyzers->text().toLatin1().data();

    accept();
}

void AParticleSimOutputDialog::on_pbChangeDir_clicked()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Select output directory",
                                                    RunSet.OutputDirectory.data(),
                                                    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (!dir.isEmpty()) ui->leOutputDirectory->setText(dir);
}

void AParticleSimOutputDialog::on_cobAsciiBinary_currentIndexChanged(int index)
{
    ui->labAsciiPrecision->setVisible(index == 0);
    ui->sbAsciiPrecision->setVisible(index == 0);
}

#include <QDesktopServices>
void AParticleSimOutputDialog::on_pbChangeDir_customContextMenuRequested(const QPoint &)
{
    const QString dir = ui->leOutputDirectory->text();
    if (dir.isEmpty()) return;

    QDesktopServices::openUrl(QUrl("file:///" + dir, QUrl::TolerantMode));
}

#include "guitools.h"
#include "a3global.h"
void AParticleSimOutputDialog::on_pbSetDefaultDir_clicked()
{
    bool ok = guitools::confirm("Set output dirtectory to default?", this);
    if (ok) ui->leOutputDirectory->setText( A3Global::getConstInstance().TmpOutputDir );
}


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
    {2, 201, "Decay"}, {2, 210, "Radioactive decay"}
};

QString describe(const Selection & p)
{
    if (p.Mode == Selection::ByName) return "ByName: " + QString::fromLatin1(p.Name.data());
    QString text = QString("ByType: %1").arg(p.Subtype);
    for (const auto & e : Catalogue)
        if (e.Subtype == p.Subtype) return text + " - " + e.Label;
    return text;
}

QString joinNames(const std::vector<std::string> & names)
{
    QStringList list;
    for (const auto & name : names) list << QString::fromLatin1(name.data());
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

void AParticleSimOutputDialog::on_pbConfigureInteractionLogger_clicked()
{
    AInteractionLoggerSettings draft = InteractionDraft;
    QDialog dialog(this);
    dialog.setWindowTitle("Interaction Logger - Configuration");
    auto * layout = new QVBoxLayout(&dialog);
    auto * filters = new QGroupBox("Particle and volume selection", &dialog);
    auto * form = new QFormLayout(filters);
    auto * particles = new QLineEdit(joinNames(draft.Particles), filters);
    auto * volumes = new QLineEdit(joinNames(draft.Volumes), filters);
    form->addRow("Particles:", particles);
    form->addRow(new QLabel("Empty: all particles. Separate names with spaces or commas.", filters));
    form->addRow("Volumes:", volumes);
    auto * volumeHint = new QLabel("Empty: all volumes. Trailing * matches a name prefix; leading + includes physical daughters.", filters);
    volumeHint->setWordWrap(true);
    form->addRow(volumeHint);
    auto * primary = new QCheckBox("Primary particles", filters);
    auto * secondary = new QCheckBox("Secondary particles", filters);
    primary->setChecked(draft.Primary);
    secondary->setChecked(draft.Secondary);
    auto * origins = new QHBoxLayout;
    origins->addWidget(primary);
    origins->addWidget(secondary);
    origins->addStretch();
    form->addRow(origins);
    layout->addWidget(filters);

    auto * processes = new QGroupBox("Process selection", &dialog);
    auto * processLayout = new QVBoxLayout(processes);
    processLayout->addWidget(new QLabel("Selected processes (OR):", processes));
    auto * listRow = new QHBoxLayout;
    auto * list = new QListWidget(processes);
    for (const auto & p : draft.Processes) list->addItem(describe(p));
    auto * remove = new QPushButton("Remove", processes);
    remove->setAutoDefault(false);
    remove->setEnabled(false);
    listRow->addWidget(list, 1);
    listRow->addWidget(remove, 0, Qt::AlignTop);
    processLayout->addLayout(listRow);
    processLayout->addWidget(new QLabel("Add by subtype:", processes));
    auto * typeRow = new QHBoxLayout;
    auto * category = new QComboBox(processes);
    category->addItems({"Electromagnetic", "Hadronic", "Decay"});
    auto * subtype = new QComboBox(processes);
    auto * addType = new QPushButton("Add subtype", processes);
    addType->setAutoDefault(false);
    typeRow->addWidget(category);
    typeRow->addWidget(subtype, 1);
    typeRow->addWidget(addType);
    processLayout->addLayout(typeRow);
    auto populate = [category, subtype]() {
        subtype->clear();
        for (const auto & e : Catalogue)
            if (e.Category == category->currentIndex())
                subtype->addItem(QString("%1 - %2").arg(e.Subtype).arg(e.Label), e.Subtype);
    };
    connect(category, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [populate](int){ populate(); });
    populate();

    processLayout->addWidget(new QLabel("Add by exact process name:", processes));
    auto * nameRow = new QHBoxLayout;
    auto * name = new QLineEdit(processes);
    name->setPlaceholderText("e.g. neutronInelastic");
    auto * addName = new QPushButton("Add", processes);
    addName->setAutoDefault(false);
    nameRow->addWidget(name, 1);
    nameRow->addWidget(addName);
    processLayout->addLayout(nameRow);
    auto * hint = new QLabel("Process names and subtypes may depend on the physics configuration.", processes);
    hint->setWordWrap(true);
    processLayout->addWidget(hint);
    layout->addWidget(processes, 1);
    // Malformed imported JSON is distinct from an editable incomplete selection.
    // Do not silently discard the existing parser error when editing typed fields.
    AInteractionLoggerSettings check = draft;
    check.Enabled = true;
    const std::string error = check.validate();
    if (error.find("Interaction Logger: invalid JSON field ") == 0)
    {
        auto * invalid = new QLabel("Imported logger settings contain malformed JSON. Correct the JSON configuration before simulation. Valid entries are retained.", &dialog);
        invalid->setWordWrap(true);
        layout->addWidget(invalid);
    }

    auto append = [&](const Selection & p) {
        for (const auto & old : draft.Processes)
            if (old.Mode == p.Mode && (p.Mode == Selection::ByType ? old.Subtype == p.Subtype : old.Name == p.Name))
            {
                hint->setText("Selection already present.");
                return;
            }
        draft.Processes.push_back(p);
        list->addItem(describe(p));
        list->setCurrentRow(list->count()-1);
        hint->setText("Process selection added.");
    };
    connect(addType, &QPushButton::clicked, &dialog, [&]() {
        if (subtype->currentIndex() < 0) return;
        Selection p;
        p.Subtype = subtype->currentData().toInt();
        append(p);
    });
    connect(addName, &QPushButton::clicked, &dialog, [&]() {
        const QString text = name->text().trimmed();
        if (text.isEmpty() || text.contains(QRegularExpression("\\s")))
        {
            hint->setText("Enter one exact process name.");
            return;
        }
        Selection p;
        p.Mode = Selection::ByName;
        p.Name = text.toLatin1().toStdString();
        append(p);
        name->clear();
    });
    connect(list, &QListWidget::currentRowChanged, &dialog, [remove](int row){ remove->setEnabled(row >= 0); });
    connect(remove, &QPushButton::clicked, &dialog, [&]() {
        const int row = list->currentRow();
        if (row < 0) return;
        draft.Processes.erase(draft.Processes.begin()+row);
        delete list->takeItem(row);
    });
    auto * buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::helpRequested, &dialog, [&]() {
        QMessageBox::information(&dialog, "Interaction Logger help",
            "One record per selected step; overlapping selections do not duplicate records. "
            "Volume selection uses the pre-step physical volume, case-sensitive names, trailing * for prefix matching, "
            "and leading + for recursive inclusion of physical daughters. Empty particle or volume lists accept all. "
            "Select at least one process before simulation.\n\n"
            "ASCII: #EventIndex, then records with fields:\n"
            "Particle TrackID ParentID Process Subtype X Y Z Time Energy Vx Vy Vz\n"
            "Position (mm) and global time (ns) are post-step; kinetic energy (keV) and direction are pre-step. "
            "For charged particles the pre-step state can differ from the state immediately before the discrete interaction.\n\n"
            "Binary: 0xEE + event int; 0xFF + record (two null-terminated strings, three ints, eight doubles in the same field order). "
            "Empty events retain their markers. Common ASCII/binary settings apply.\n\n"
            "Process names and subtypes depend on the physics configuration. Revalidate selections after changing it.");
    });
    dialog.resize(640, 480);
    if (dialog.exec() != QDialog::Accepted) return;
    // Only reinterpret edited text; preserve untouched typed values, including inactive ones.
    if (particles->text() != joinNames(draft.Particles)) draft.Particles = splitNames(particles->text());
    if (volumes->text() != joinNames(draft.Volumes)) draft.Volumes = splitNames(volumes->text());
    draft.Primary = primary->isChecked();
    draft.Secondary = secondary->isChecked();
    InteractionDraft = draft;
}
