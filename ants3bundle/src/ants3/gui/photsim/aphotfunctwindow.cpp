#include "aphotfunctwindow.h"
#include "ui_aphotfunctwindow.h"
#include "aphotonfunctionalhub.h"
#include "afunctionalmodelwidget.h"
#include "ageometryhub.h"
#include "ageoobject.h"
#include "guitools.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QMenu>
#include <QSignalBlocker>
#include <QJsonObject>
#include <limits>

APhotFunctWindow::APhotFunctWindow(QWidget * parent) :
    AGuiWindow("PhotFun", parent),
    PhFunHub(APhotonFunctionalHub::getInstance()),
    GeoHub(AGeometryHub::getConstInstance()),
    ui(new Ui::APhotFunctWindow)
{
    ui->setupUi(this);

    auto * table = ui->tabwConnections;
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->horizontalHeader()->setStretchLastSection(true);
    connect(table->horizontalHeader(), &QHeaderView::sectionClicked, this, &APhotFunctWindow::onHeaderClicked);
    table->hideColumn(1);
    connect(ui->cbNames, &QCheckBox::toggled, this, [table](bool show)
    {
        table->setColumnHidden(1, !show);
        if (show) table->resizeColumnToContents(1);
    });

    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QTableWidget::customContextMenuRequested, this, [this, table](const QPoint & pos)
    {
        const int row = table->rowAt(pos.y());
        if (row < 0) return;
        const int index = table->item(row, 0)->text().toInt();
        const auto * rec = PhFunHub.findRecord(index);
        if (!rec || rec->LinkedTo < 0) return;

        QMenu menu(this);
        menu.addAction(QString("Disconnect %1 → %2").arg(index).arg(rec->LinkedTo));
        if (menu.exec(table->viewport()->mapToGlobal(pos)))
        {
            table->setCurrentCell(row, 0);
            finishEdit(PhFunHub.disconnect(index));
        }
    });

    ui->sbFrom->setRange(-1, std::numeric_limits<int>::max());
    ui->sbFrom->setSpecialValueText("—");
    ui->sbFrom->setReadOnly(true);
    ui->sbFrom->setToolTip("Select the source in the table");
    ui->sbTo->setRange(-1, std::numeric_limits<int>::max());
    ui->sbTo->setSpecialValueText("—");
    ui->sbTo->setToolTip("Choose the destination. Right-click a connected row to disconnect it.");
    ui->pbResetToDefault->setToolTip("Restore model inheritance. Connections and disabled status are retained.");
    connect(ui->sbTo, qOverload<int>(&QSpinBox::valueChanged), this, [this]()
    {
        setModifiedStatus(true);
        updateControls();
    });
    connect(ui->cbDisabled, &QCheckBox::clicked, this, [this]()
    {
        setModifiedStatus(true);
        updateControls();
    });
    connect(ui->cbBoth, &QCheckBox::clicked, this, [this](){ setModifiedStatus(true); });

    RedCircle = guitools::createColorCirclePixmap({15,15}, Qt::red);
    DefaultBrush = ASortableTableWidgetItem().foreground();
    updateGui();
}

APhotFunctWindow::~APhotFunctWindow()
{
    delete LastWidget;
    delete LocalModel;
    delete ui;
}

void APhotFunctWindow::fillCell(int row, int column, const QString & txt, bool invalid, bool custom)
{
    auto * item = new ASortableTableWidgetItem();
    item->setForeground(invalid ? QBrush(Qt::red) : DefaultBrush);
    item->setTextAlignment(Qt::AlignCenter);
    QFont font = item->font();
    font.setWeight(custom ? QFont::DemiBold : QFont::Normal);
    item->setFont(font);
    item->setText(txt);
    ui->tabwConnections->setItem(row, column, item);
}

void APhotFunctWindow::updateGui()
{
    auto * table = ui->tabwConnections;
    const QSignalBlocker blocker(table);
    table->clearContents();
    table->setCurrentCell(-1, -1);
    ui->frConnectionDelegate->setEnabled(false);
    delete LastWidget; LastWidget = nullptr;
    delete LocalModel; LocalModel = nullptr;
    ui->sbFrom->setValue(-1);
    ui->leModelTypeName->clear();
    ui->cbDisabled->setChecked(false);
    ui->cbDisabled->hide();
    ui->labLinked->hide();
    ui->sbTo->hide();
    ui->cbBoth->hide();
    ui->cbShowConnection->hide();
    ui->cbBoth->setChecked(false);
    ui->sbTo->setValue(-1);
    setModifiedStatus(false);
    ui->label_3->clear();

    const int count = int(GeoHub.PhotonFunctionals.size());
    table->setRowCount(count + int(PhFunHub.records().size()));
    int row = 0;
    for (int i = 0; i < count; ++i)
    {
        const auto * obj = std::get<0>(GeoHub.PhotonFunctionals[i]);
        const auto * rec = PhFunHub.findRecord(i);
        const auto * model = PhFunHub.findModel(i);
        const QString error = PhFunHub.checkAssignment(i);
        const bool invalid = !error.isEmpty();
        const bool custom = rec && rec->Model;
        const bool disabled = rec && rec->Disabled;
        const int to = rec ? rec->LinkedTo : -1;
        QString link = "—";
        if (to >= 0) link = QString::number(to);
        else if (!disabled && model && model->isLink()) link = "?";

        fillCell(row, 0, QString::number(i), invalid, false);
        fillCell(row, 1, obj->Name, invalid, false);
        fillCell(row, 2, link, invalid, false);
        QString type = model ? model->getType() : "Missing model";
        if (custom) type += " (*)";
        fillCell(row, 3, disabled ? "Disabled" : type, invalid, custom && !disabled);
        fillCell(row, 4, disabled || !model ? "—" : model->printSettingsToString(), invalid, custom && !disabled);
        if (invalid)
            for (int col = 0; col < 5; ++col) table->item(row, col)->setToolTip(error);
        else if (disabled)
            table->item(row, 3)->setToolTip("Functional behaviour is disabled. Ordinary material transport applies.");
        else if (to == i && model && model->getType() == "OpticalFiber")
        {
            table->item(row, 2)->setForeground(QColor(192, 115, 0));
            table->item(row, 2)->setToolTip("Deprecated fiber self-connection");
        }
        ++row;
    }

    for (const auto & rec : PhFunHub.records())
    {
        if (rec.Index < count) continue;
        fillCell(row, 0, QString::number(rec.Index), true, false);
        fillCell(row, 1, "Missing object", true, false);
        fillCell(row, 2, rec.LinkedTo < 0 ? "—" : QString::number(rec.LinkedTo), true, false);
        fillCell(row, 3, rec.Model ? rec.Model->getType() : "—", true, false);
        fillCell(row, 4, rec.Model ? rec.Model->printSettingsToString() : "—", true, false);
        ++row;
    }
    table->setRowCount(row);
    table->sortByColumn(SortByColumnIndex, AscendingSortOrder ? Qt::AscendingOrder : Qt::DescendingOrder);
    if (ui->cbNames->isChecked()) table->resizeColumnToContents(1);
}

void APhotFunctWindow::onHeaderClicked(int index)
{
    if (SortByColumnIndex == index) AscendingSortOrder = !AscendingSortOrder;
    else SortByColumnIndex = index;
    updateGui();
}

void APhotFunctWindow::on_tabwConnections_currentCellChanged(int row, int, int previousRow, int)
{
    if (row == previousRow) return;
    ui->frConnectionDelegate->setEnabled(false);
    if (row < 0) return;
    const int index = ui->tabwConnections->item(row, 0)->text().toInt();
    if (index < 0 || size_t(index) >= GeoHub.PhotonFunctionals.size()) return;
    const auto * model = PhFunHub.findModel(index);
    if (!model) return;

    delete LastWidget;
    delete LocalModel;
    LocalModel = APhotonFunctionalModel::clone(model);
    LastWidget = AFunctionalModelWidget::factory(LocalModel, this);
    ui->verticalLayout_3->insertWidget(3, LastWidget);
    connect(LastWidget, &AFunctionalModelWidget::modified, this, [this]()
    {
        SettingsEdited = true;
        setModifiedStatus(true);
    });
    connect(LastWidget, &AFunctionalModelWidget::requestDraw, this, &APhotFunctWindow::requestDraw);

    const auto * rec = PhFunHub.findRecord(index);
    ui->sbFrom->setValue(index);
    ui->leModelTypeName->setText(model->getType());
    ui->cbDisabled->setChecked(rec && rec->Disabled);
    ui->cbBoth->setChecked(false);
    const QSignalBlocker blocker(ui->sbTo);
    ui->sbTo->setValue(rec ? rec->LinkedTo : -1);
    ui->pbResetToDefault->setEnabled(rec && rec->Model);
    ui->frConnectionDelegate->setEnabled(true);
    updateControls();
    SettingsEdited = false;
    setModifiedStatus(false);
}

void APhotFunctWindow::updateControls()
{
    if (!LocalModel) return;
    const bool link = LocalModel->isLink();
    const int index = ui->sbFrom->value();
    const auto * rec = PhFunHub.findRecord(index);
    const bool disabled = link && ui->cbDisabled->isChecked();
    const bool connected = rec && rec->LinkedTo >= 0;
    ui->cbDisabled->setVisible(link);
    ui->cbDisabled->setEnabled(disabled || (!connected && !PhFunHub.hasIncoming(index) && ui->sbTo->value() < 0));
    ui->labLinked->setVisible(link);
    ui->sbTo->setVisible(link);
    ui->cbBoth->setVisible(link);
    ui->cbShowConnection->setVisible(link);
    ui->sbTo->setEnabled(!disabled && !connected);
    ui->labLinked->setEnabled(!disabled);
    ui->cbBoth->setEnabled(!disabled && ui->sbTo->value() >= 0);
    if (!ui->cbBoth->isEnabled()) ui->cbBoth->setChecked(false);
    ui->cbShowConnection->setEnabled(!disabled && ui->sbTo->value() >= 0);
    LastWidget->setEnabled(!disabled);
    if (ui->cbShowConnection->isChecked()) showLink();
}

void APhotFunctWindow::finishEdit(const QString & error)
{
    if (!error.isEmpty())
    {
        guitools::message(error, this);
        return;
    }
    const int index = ui->sbFrom->value();
    updateGui();
    for (int row = 0; row < ui->tabwConnections->rowCount(); ++row)
        if (ui->tabwConnections->item(row, 0)->text().toInt() == index)
        {
            ui->tabwConnections->setCurrentCell(row, 0);
            break;
        }
}

void APhotFunctWindow::on_pbAddModify_clicked()
{
    if (!LocalModel || !LastWidget) return;
    const int index = ui->sbFrom->value();
    const bool link = LocalModel->isLink();
    const bool disabled = link && ui->cbDisabled->isChecked();
    const int to = link && !disabled ? ui->sbTo->value() : -1;
    const auto * rec = PhFunHub.findRecord(index);
    const bool wasDisabled = rec && rec->Disabled;
    const bool both = to >= 0 && ui->cbBoth->isChecked();
    const bool newLink = to >= 0 && (both || !rec || rec->LinkedTo != to);

    bool changeModel = false;
    if (SettingsEdited)
    {
        const QString error = LastWidget->updateModel(LocalModel);
        if (!error.isEmpty())
        {
            guitools::message(QString("Photon functional %1 (%2): %3").arg(index).arg(LocalModel->getType(), error), this);
            return;
        }
        // Finishing an edit without changing a value must not break inheritance.
        QJsonObject oldSettings, newSettings;
        const auto * current = PhFunHub.findModel(index);
        if (!current) return updateGui();
        current->writeSettingsToJson(oldSettings);
        LocalModel->writeSettingsToJson(newSettings);
        changeModel = oldSettings != newSettings;
    }

    QString error;
    if (newLink || changeModel)
        error = PhFunHub.apply(index, changeModel ? LocalModel : nullptr, newLink ? to : -1, both);
    if (error.isEmpty() && !newLink && wasDisabled != disabled)
        error = PhFunHub.setDisabled(index, disabled);
    finishEdit(error);
}

void APhotFunctWindow::on_pbResetToDefault_clicked()
{
    finishEdit(PhFunHub.resetModel(ui->sbFrom->value()));
}

void APhotFunctWindow::on_actionShow_all_linked_pairs_triggered()
{
    emit requestShowAllConnections();
}

void APhotFunctWindow::showLink()
{
    if (ui->cbShowConnection->isChecked() && ui->cbShowConnection->isEnabled())
        emit requestShowConnection(ui->sbFrom->value(), ui->sbTo->value());
    else emit requestShowConnection(-1, -1);
}

void APhotFunctWindow::on_cbShowConnection_clicked(bool)
{
    showLink();
}

void APhotFunctWindow::setModifiedStatus(bool flag)
{
    ui->pbAddModify->setIcon(flag ? RedCircle : QPixmap());
}

void APhotFunctWindow::on_actionReset_all_to_default_triggered()
{
    if (!guitools::confirm("Remove all individual settings, connections and disabled states?", this)) return;
    PhFunHub.clearAllRecords();
    updateGui();
}

void APhotFunctWindow::on_actionClearConnections_triggered()
{
    if (!guitools::confirm("Clear all connections and disabled states, retaining individual settings?", this)) return;
    PhFunHub.clearConnections();
    updateGui();
}

void APhotFunctWindow::on_actionDisableUnconnected_triggered()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Disable unconnected functionals");
    auto * layout = new QVBoxLayout(&dialog);
    auto * objects = new QComboBox(&dialog);
    objects->addItem("All eligible objects", QString());
    for (int i : PhFunHub.unconnected())
    {
        const QString name = std::get<0>(GeoHub.PhotonFunctionals[i])->templateName();
        if (objects->findData(name) < 0) objects->addItem(name, name);
    }
    layout->addWidget(objects);
    auto * info = new QLabel(&dialog);
    layout->addWidget(info);
    auto * buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Disable");
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto refresh = [this, objects, info, buttons]()
    {
        int already = 0;
        const auto indices = PhFunHub.unconnected(objects->currentData().toString());
        for (int index : indices)
        {
            const auto * rec = PhFunHub.findRecord(index);
            if (rec && rec->Disabled) ++already;
        }
        const int affected = int(indices.size()) - already;
        info->setText(QString("To disable: %1     Already disabled: %2").arg(affected).arg(already));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(affected > 0);
    };
    connect(objects, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, refresh);
    refresh();
    if (dialog.exec() != QDialog::Accepted) return;
    PhFunHub.disableUnconnected(objects->currentData().toString());
    updateGui();
}

void APhotFunctWindow::on_actionRemove_records_with_invalid_index_triggered()
{
    if (!guitools::confirm("Remove assignments for missing objects and links to missing destinations?", this)) return;
    PhFunHub.removeInvalidRecords();
    updateGui();
}

void APhotFunctWindow::on_actionCheck_all_records_triggered()
{
    const QString error = PhFunHub.checkRecordsReadyForRun();
    guitools::message(error.isEmpty() ? QString("No errors were detected") : error, this);
}

void APhotFunctWindow::on_pbHelp_clicked()
{
    guitools::message(
        "An entering photon is processed after transmission through the interface. "
        "Set the default model in the geometry designer. Filter changes transmission, ThinLens redirects rays "
        "and OpticalFiber transports photons between cylindrical endpoints.\n\n"
        "Select a row and edit settings to override this copy (*). Restore default settings resumes inheritance. "
        "Changing only a connection keeps the existing settings. Indices follow geometry registration order. "
        "Recheck assignments after geometry changes.\n\n"
        "A question mark indicates a missing link. Choose a destination and click Modify. "
        "Bidirectional adds the reverse link. Right-click a row to remove its outgoing link. "
        "Fiber self-links are deprecated (orange).\n\n"
        "Only endpoints without incoming or outgoing links can be disabled. Their volumes retain normal "
        "optical transport. A new connection reactivates its endpoints.", this);
}
