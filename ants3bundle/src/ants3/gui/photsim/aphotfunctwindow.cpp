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
#include <QIntValidator>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>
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

    ui->sbFrom->setRange(-1, std::numeric_limits<int>::max());
    ui->sbFrom->setSpecialValueText("—");
    ui->sbFrom->setReadOnly(true);
    ui->sbFrom->setToolTip("Select the source in the table");
    auto * validator = new QIntValidator(0, std::numeric_limits<int>::max(), ui->leTo);
    QLocale locale = QLocale::c();
    locale.setNumberOptions(QLocale::RejectGroupSeparator);
    validator->setLocale(locale);
    ui->leTo->setValidator(validator);
    ui->pbResetToDefault->setToolTip("Restore model inheritance. Connections and disabled status are retained.");
    connect(ui->leTo, &QLineEdit::textEdited, this, [this]()
    {
        const int to = destinationInput();
        const int from = ui->sbFrom->value();
        // An intermediate digit may itself identify a partner. Do not carry that inferred check to the next digit.
        if (to == -1) RequestBoth = false;
        ui->cbBoth->setChecked(to >= 0 && to != from && (RequestBoth || PhFunHub.destination(to) == from));
        setModifiedStatus(true);
        updateControls();
    });
    connect(ui->cbDisabled, &QCheckBox::clicked, this, [this]()
    {
        setModifiedStatus(true);
        updateControls();
    });
    connect(ui->cbBoth, &QCheckBox::clicked, this, [this](bool checked)
    {
        RequestBoth = checked;
        setModifiedStatus(true);
    });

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
    ui->leTo->hide();
    ui->cbBoth->hide();
    ui->cbShowConnection->hide();
    ui->cbBoth->setChecked(false);
    ui->leTo->clear();
    if (ui->cbShowConnection->isChecked())
    {
        ui->cbShowConnection->setChecked(false);
        showLink();
    }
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
    const int to = rec ? rec->LinkedTo : -1;
    ui->leTo->setText(to < 0 ? QString() : QString::number(to));
    RequestBoth = to >= 0 && to != index && PhFunHub.destination(to) == index;
    ui->cbBoth->setChecked(RequestBoth);
    ui->pbResetToDefault->setEnabled(rec && rec->Model);
    ui->frConnectionDelegate->setEnabled(true);
    updateControls();
    SettingsEdited = false;
    setModifiedStatus(false);
}

int APhotFunctWindow::destinationInput() const
{
    if (ui->leTo->text().isEmpty()) return -1;
    if (!ui->leTo->hasAcceptableInput()) return -2;
    return ui->leTo->text().toInt();
}

void APhotFunctWindow::updateControls()
{
    if (!LocalModel) return;
    const bool link = LocalModel->isLink();
    const int index = ui->sbFrom->value();
    const auto * rec = PhFunHub.findRecord(index);
    const bool disabled = link && ui->cbDisabled->isChecked();
    const int to = destinationInput();
    const bool hasTarget = link && !disabled && to >= 0;
    ui->cbDisabled->setVisible(link);
    ui->cbDisabled->setEnabled(disabled || (to == -1 && (!rec || rec->LinkedTo < 0) && !PhFunHub.hasIncoming(index)));
    ui->labLinked->setVisible(link);
    ui->leTo->setVisible(link);
    ui->cbBoth->setVisible(link);
    ui->cbShowConnection->setVisible(link);
    ui->leTo->setEnabled(!disabled);
    ui->labLinked->setEnabled(!disabled);
    ui->cbBoth->setEnabled(hasTarget && to != index);
    if (!ui->cbBoth->isEnabled()) ui->cbBoth->setChecked(false);
    const bool canShow = hasTarget && size_t(to) < GeoHub.PhotonFunctionals.size();
    ui->cbShowConnection->setEnabled(canShow);
    LastWidget->setEnabled(!disabled);
    if (ui->cbShowConnection->isChecked())
    {
        if (!canShow) ui->cbShowConnection->setChecked(false);
        showLink();
    }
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
    const int to = link && !disabled ? destinationInput() : -1;
    if (to < -1)
    {
        guitools::message("Enter a nonnegative destination index or leave the field empty to disconnect.", this);
        return;
    }
    const auto * rec = PhFunHub.findRecord(index);
    const bool wasDisabled = rec && rec->Disabled;
    const bool both = to >= 0 && ui->cbBoth->isChecked();
    const int old = rec ? rec->LinkedTo : -1;
    const bool wasBoth = old >= 0 && old != index && PhFunHub.destination(old) == index;
    const bool editLinks = link && (to != old || both != wasBoth);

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
    if (editLinks)
    {
        bool cancelled = false;
        auto confirm = [this, &cancelled](const std::vector<APhotonFunctionalHub::LinkChange> & changes)
        {
            QStringList remove, add, missing;
            for (const auto & change : changes)
            {
                if (change.OldTo >= 0) remove << QString("%1 → %2").arg(change.From).arg(change.OldTo);
                if (change.NewTo >= 0) add << QString("%1 → %2").arg(change.From).arg(change.NewTo);
                else missing << QString::number(change.From);
            }
            QString text = "Remove directed connections\n" + remove.join("\n");
            if (!add.isEmpty()) text += "\n\nAdd directed connections\n" + add.join("\n");
            if (!missing.isEmpty()) text += "\n\nPhoton functionals left without an outgoing connection: " + missing.join(", ");

            QMessageBox box(QMessageBox::Warning, "Modify photon functional connections?", text, QMessageBox::Cancel, this);
            auto * modify = box.addButton("Modify", QMessageBox::AcceptRole);
            box.setDefaultButton(QMessageBox::Cancel);
            box.exec();
            cancelled = box.clickedButton() != modify;
            return !cancelled;
        };
        error = PhFunHub.replaceConnections(index, changeModel ? LocalModel : nullptr, to, both, confirm);
        if (cancelled) return;
    }
    else
    {
        if (changeModel) error = PhFunHub.apply(index, LocalModel);
        if (error.isEmpty() && wasDisabled != disabled) error = PhFunHub.setDisabled(index, disabled);
    }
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
        emit requestShowConnection(ui->sbFrom->value(), destinationInput());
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
        "Leave Linked to empty to disconnect. Bidirectional means that both ends point to each other. "
        "Uncheck it to remove the reverse connection. Changes to other existing links require confirmation. "
        "Fiber self-links are deprecated (orange).\n\n"
        "Only endpoints without incoming or outgoing links can be disabled. Their volumes retain normal "
        "optical transport. A new connection reactivates its endpoints.", this);
}
