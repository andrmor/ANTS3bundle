#include "TCanvas.h"
#include "ageometrywindow.h"
#include "ui_ageometrywindow.h"
#include "ageometryhub.h"
#include "asensorhub.h"
#include "amonitorhub.h"
#include "arasterwindow.h"
#include "a3global.h"
#include "ajsontools.h"
#include "ageomarkerclass.h"
#include "ageoshape.h"
#include "ageospecial.h"
#include "aphotonfunctionalmodel.h"
#include "ageoobject.h"
#include "acameracontroldialog.h"
#include "guitools.h"
#include "ascripthub.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <QMessageBox>

#include <QStringList>
#include <QDebug>
#include <QFileDialog>
#include <QDesktopServices>
#include <QVBoxLayout>
#include <QActionGroup>

#ifdef __USE_ANTS_JSROOT__
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
//#include <QWebEngineDownloadItem>
#endif
#ifdef USE_ROOT_HTML
#include "aroothttpserver.h"
#endif

#include "TView3D.h"
#include "TView.h"
#include "TGeoManager.h"
#include "TGeoMatrix.h"
#include "TGeoNode.h"
#include "TGeoVolume.h"
#include "TVirtualGeoTrack.h"

AGeometryWindow::AGeometryWindow(bool jsrootViewer, QWidget * parent) :
    AGuiWindow("Geo", parent),
    UseJSRoot(jsrootViewer),
    Geometry(AGeometryHub::getInstance()),
    ui(new Ui::AGeometryWindow)
{
    ui->setupUi(this);

    Qt::WindowFlags windowFlags = (Qt::Window | Qt::CustomizeWindowHint);
    windowFlags |= Qt::WindowCloseButtonHint;
    windowFlags |= Qt::WindowMinimizeButtonHint;
    windowFlags |= Qt::WindowMaximizeButtonHint;
    this->setWindowFlags( windowFlags );

    this->setMinimumWidth(200);

#ifndef __USE_ANTS_JSROOT__
    if (UseJSRoot)
    {
        qWarning() << "Cannot use JSROOT viewer: ANTS3 was compiled without flag ants3_jsroot";
        UseJSRoot = false;
    }
    ui->cobViewer->setEnabled(false);
#endif

    if (!UseJSRoot)
    {
        RasterWindow = new ARasterWindow(this);
        ui->hlMain->addWidget(RasterWindow);
        connect(RasterWindow, &ARasterWindow::userChangedWindow, this, &AGeometryWindow::onRasterWindowChange);

        ui->cbWireFrame->setVisible(false);
        CameraControl = new ACameraControlDialog(RasterWindow, this);
        CameraControl->setModal(false);
    }
    else
    {
#ifdef __USE_ANTS_JSROOT__
        WebView = new QWebEngineView(this);
        ui->hlMain->addWidget(WebView);
        ui->pbCameraDialog->setVisible(false);
        redrawWebView();
#endif
    }

    TMPignore = true;
    ui->cobViewer->setCurrentIndex(UseJSRoot ? 1 : 0);
    TMPignore = false;

    GeoMarkProps = A3Global::getConstInstance().GeoMarkersDefaults;
}

AGeometryWindow::~AGeometryWindow()
{
    delete ui;
    clearGeoMarkers(0);
}

void AGeometryWindow::on_cobViewer_currentIndexChanged(int index)
{
    if (TMPignore) return;

    if (index == 1)
    {
#ifdef __USE_ANTS_JSROOT__
        ARootHttpServer & rs = ARootHttpServer::getInstance();
        if (!rs.isRunning())
        {
            qDebug() << "Root server is not running, starting...";
            bool bOK = rs.start();
            if (!bOK)
            {
                ui->cobViewer->setCurrentIndex(0);
                guitools::message("Failed to start root http server. Check if another server is running at the same port", this);
                emit requestShowNetSettings();
                return;
            }
        }
#else
        ui->cobViewer->setCurrentIndex(0);
        guitools::message("Enable ants3_jsroot in ants3.pro and rebuild ants3", this);
        return;
#endif
    }

    storeGeomStatus();

    bool requestJSRoot = (index == 1);
    emit requestChangeGeoViewer(requestJSRoot);
}

void AGeometryWindow::adjustGeoAttributes(TGeoVolume * vol, int Mode, int transp, bool adjustVis, int visLevel, int currentLevel)
{
    const int totNodes = vol->GetNdaughters();
    for (int i=0; i<totNodes; i++)
    {
        TGeoNode* thisNode = (TGeoNode*)vol->GetNodes()->At(i);
        TGeoVolume * v = thisNode->GetVolume();
        v->SetTransparency(Mode == 0 ? 0 : transp);
        if (Mode != 0)
        {
            if (adjustVis)
                v->SetAttBit(TGeoAtt::kVisOnScreen, (currentLevel < visLevel) );
            else
                v->SetAttBit(TGeoAtt::kVisOnScreen, true );
        }

        adjustGeoAttributes(v, Mode, transp, adjustVis, visLevel, currentLevel+1);
    }
}

void AGeometryWindow::prepareGeoManager(bool ColorUpdateAllowed)
{
    if (!Geometry.Top) return;

    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot

    //root segments for roundish objects
    Geometry.GeoManager->SetNsegments(A3Global::getInstance().NumSegmentsTGeo);

    //control of visibility of inner volumes
    int level = ui->sbLimitVisibility->value();
    if (!ui->cbLimitVisibility->isChecked()) level = -1;
    Geometry.GeoManager->SetVisLevel(level);

    if (ColorUpdateAllowed)
    {
        if (ColorByMaterial) Geometry.colorVolumes(1);
        else Geometry.colorVolumes(0);
    }

    Geometry.GeoManager->SetTopVisible(ui->cbShowTop->isChecked());
    Geometry.Top->SetAttBit(TGeoAtt::kVisOnScreen, ui->cbShowTop->isChecked());

    int transp = ui->sbTransparency->value();
    Geometry.Top->SetTransparency(UseJSRoot ? transp : 0);
    adjustGeoAttributes(Geometry.Top, Mode, transp, ui->cbLimitVisibility->isChecked(), level, 0);

    //making contaners visible
    Geometry.Top->SetVisContainers(true);
}

void AGeometryWindow::on_pbShowGeometry_clicked()
{
    //qDebug() << "Redraw triggered!";
    ShowAndFocus();
    if (!UseJSRoot) fRecallWindow = false;
    ShowGeometry(true, false); //not doing "same" option!
}

void AGeometryWindow::ShowGeometry(bool activateWindow, bool same, bool colorUpdateAllowed)
{
    if (bDisableDraw) return;
    prepareGeoManager(colorUpdateAllowed);

    if (activateWindow) ShowAndFocus();

    if (UseJSRoot) showGeometryJSRootWindow();
    else showGeometryRasterWindow(same);
}

#include <QThread>
void AGeometryWindow::onRequestRedrawFromScript()
{
    //qDebug() << "<<<>>>---- Thread id in win:" << QThread::currentThreadId();
    readRasterWindowProperties();
    ShowGeometry(false);
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::showGeometryRasterWindow(bool same)
{
    SetAsActiveRootWindow();
    setHideUpdate(true);
    ClearRootCanvas();
    if (same) Geometry.Top->Draw("SAME");  // is it still needed?
    else Geometry.Top->Draw("");
    PostDraw();

    if (ui->pbShowParticleSources->isChecked() || ui->pbShowPhotonSources->isChecked()) showSources();

    showGeoMarkers();

    UpdateRootCanvas();
    CameraControl->updateGui();
}

void AGeometryWindow::showGeometryJSRootWindow()
{
    //copyGeoMarksToGeoManager();  // !!!*** check with markers
    Geometry.notifyRootServerGeometryChanged();

#ifdef __USE_ANTS_JSROOT__
    QWebEnginePage * page = WebView->page();
    QString js = "getAnts3Camera()";
    qDebug() << "Run js:" << js;
    page->runJavaScript(js, [this](const QVariant & v) {this->onWebPageReplyViewPort(v);});

/*
    bool showAxes = ui->cbShowAxes->isChecked();
    bool wireFrame = ui->cbWireFrame->isChecked();
    bool showTop = ui->cbShowTop->isChecked();
    int  numSegments = (ui->cbWireFrame->isChecked() ? 360.0 / A3Global::getInstance().NumSegmentsTGeo : 6);

    QString sShowAxes  = (showAxes  ? "true" : "false");
    QString sWireFrame = (wireFrame ? "true" : "false");
    QString sShowTop   = (showTop   ? "true" : "false");
    QString sNumSeg    = QString::number(numSegments);

    QWebEnginePage * page = WebView->page();
    //QString js = "doAnts3Redraw()";
    QString js = QString("doAnts3Redraw(%1, %2, %3, %4)").arg(sShowAxes, sWireFrame, sShowTop, sNumSeg);
    qDebug() << "Run js:" << js;
    //page->runJavaScript(js);
    page->runJavaScript(js, [](const QVariant &v) { qDebug() << v.toString(); });
*/
#endif
}

void AGeometryWindow::onWebPageReplyViewPort(const QVariant & reply)
{
    qDebug() << reply;
    QStringList argList = reply.toString().split(',', Qt::SkipEmptyParts);

    QString extraArgs = ";";
    for (const QString & s : argList) extraArgs += (s + ";");
    redrawWebView(extraArgs);
}

void AGeometryWindow::copyGeoMarksToGeoManager()
{
    //deleting old markers
      //qDebug() << "Before:" << Detector.GeoManager->GetListOfTracks()->GetEntriesFast() << "markers: "<< MW->GeoMarkers.size();
    TObjArray * Arr = Geometry.GeoManager->GetListOfTracks();
    const int numObj = Arr->GetEntriesFast();
    int iObj = 0;
    for (; iObj<numObj; iObj++)
        if (!dynamic_cast<TVirtualGeoTrack*>(Arr->At(iObj))) break;
    if (iObj < numObj)
    {
        //qDebug() << "First non-track object:"<<iObj;
        for (int iMarker=iObj; iMarker<numObj; iMarker++)
        {
            delete Arr->At(iMarker);
            (*Arr)[iMarker] = nullptr;
        }
        Arr->Compress();
    }
    //qDebug() << "After filtering markers:"<<Detector.GeoManager->GetListOfTracks()->GetEntriesFast();

    if (!GeoMarkers.empty())
    {
        for (size_t i = 0; i < GeoMarkers.size(); i++)
        {
            AGeoMarkerClass * gm = GeoMarkers[i];
            if (gm->Type != EGeoMarkerType::Undefined)
                GeoMarkProps.applyProperties(gm);

            TPolyMarker3D * mark = new TPolyMarker3D(*gm);
            Geometry.GeoManager->GetListOfTracks()->Add(mark);
        }
    }
    //qDebug() << "After:" << Detector.GeoManager->GetListOfTracks()->GetEntriesFast();
}

bool drawIfFound(TGeoNode * node, const TString & name, bool same = false)
{
    if (node->GetName() == name)
    {
        TGeoVolume * vol = node->GetVolume();
        vol->SetLineColor(2);
        AGeometryHub::getInstance().GeoManager->SetTopVisible(true);
        vol->Draw(same ? "same" : "");

        const int totNodes = node->GetNdaughters();
        for (int i = 0; i < totNodes; i++)
        {
            TGeoNode * daugtherNode = node->GetDaughter(i);
            if ( drawIfFound(daugtherNode, daugtherNode->GetName(), true) ) return true;
        }
        return true;
    }

    const int totNodes = node->GetNdaughters();
    for (int i = 0; i < totNodes; i++)
    {
        TGeoNode * daugtherNode = node->GetDaughter(i);
        if ( drawIfFound(daugtherNode, name) ) return true;
    }
    return false;
}

void AGeometryWindow::showRecursive(QString objectName)
{
    ShowAndFocus();

    TString tname = objectName.toLatin1().data();
    tname += "_0";
    bool found = drawIfFound(Geometry.GeoManager->GetTopNode(), tname);
    if (!found)
    {
        tname = objectName.toLatin1().data();
        tname += "_1";
        drawIfFound(Geometry.GeoManager->GetTopNode(), tname);
    }

    UpdateRootCanvas();
}

void AGeometryWindow::PostDraw()
{
    TView3D * v = dynamic_cast<TView3D*>(RasterWindow->fCanvas->GetView());
    if (!v)
    {
        qWarning() << "There is no TView3D!";
        setHideUpdate(false);
        return;
    }

    if (!fRecallWindow) Zoom();

    if (ModePerspective)
    {
        if (!v->IsPerspective()) v->SetPerspective();
    }
    else
    {
        if (v->IsPerspective()) v->SetParallel();
    }

    if (fRecallWindow) RasterWindow->setWindowProperties();

    if (ui->cbShowAxes->isChecked()) v->ShowAxis();
    setHideUpdate(false);

    //canvas is updated in the caller
}

/*
page->runJavaScript("JSROOT.GetMainPainter(\"onlineGUI_drawing\").produceCameraUrl(6)", [page](const QVariant &v)
{
    QString reply = v.toString();
    qDebug() << reply;
    QStringList sl = reply.split(',', QString::SkipEmptyParts); //quick parse just for now
    if (sl.size() > 2)
    {
        QString s;
        //s += "roty" + ui->leY->text() + ",";
        s += sl.at(0) + ",";
        //s += "rotz" + ui->leZ->text() + ",";
        s += sl.at(1) + ",";
        //s += "zoom" + ui->leZoom->text() + ",";
        s += sl.at(2) + ",";
        s += "dray,nohighlight,all,tracks,transp50";
        qDebug() << s;

        page->runJavaScript("JSROOT.redraw(\"onlineGUI_drawing\", JSROOT.GetMainPainter(\"onlineGUI_drawing\").GetObject(), \"" + s + "\");");
    }
});
*/


void AGeometryWindow::ShowAndFocus()
{
    if (!UseJSRoot) RasterWindow->fCanvas->cd();
    show();
    activateWindow();
    raise();
}

void AGeometryWindow::SetAsActiveRootWindow()
{
    if (UseJSRoot) qDebug() << "SetAsActiveRootWindow called in JSRoot mode!!!";
    else RasterWindow->fCanvas->cd();
}

void AGeometryWindow::ClearRootCanvas()
{
    if (UseJSRoot) qDebug() << "ClearRootCanvas called in JSRoot mode!!!";
    else
    {
        RasterWindow->fCanvas->Clear();
        RasterWindow->fCanvas->cd();
    }
}

void AGeometryWindow::onNewConfigLoaded()
{
    clearGeoMarkers();
    ClearTracks(false);
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::UpdateRootCanvas()
{
    if (UseJSRoot) qDebug() << "UpdateRootCanvas called in JSRoot mode!!!";
    else RasterWindow->updateRootCanvas();
}

void AGeometryWindow::SaveAs(const QString & filename)
{
    if (UseJSRoot)
    {
        qWarning() << "Saving image is not supported for the JSROOT viewer";
        return;
    }

    RasterWindow->saveAs(filename);
}

void AGeometryWindow::ResetView()
{
    if (UseJSRoot) qDebug() << "ResetView called in JSRoot mode!!!";
    else
    {
        if (ui->cobViewer->currentIndex() == 0)
        {
            TView3D *v = dynamic_cast<TView3D*>(RasterWindow->fCanvas->GetView());
            if (!v) return;

            TMPignore = true;
            ui->cobViewType->setCurrentIndex(0);
            TMPignore = false;

            //CameraControl->resetView();  //does not work: Draw() method resets canvas orientation to the last draw
            //RasterWindow->UpdateRootCanvas();
        }
    }
}

void AGeometryWindow::setHideUpdate(bool flag)
{
    if (UseJSRoot) qDebug() << "setHideUpdate called in JSRoot mode!!!";
    else RasterWindow->setVisible(!flag);
}

void AGeometryWindow::onBusyOn()
{
    this->setEnabled(false);
    if (!UseJSRoot) RasterWindow->setBlockEvents(true);
}

void AGeometryWindow::onBusyOff()
{
    this->setEnabled(true);
    if (!UseJSRoot) RasterWindow->setBlockEvents(false);
}

void AGeometryWindow::writeToJson(QJsonObject & json) const
{
    json["ZoomLevel"] = ZoomLevel;

    // Text using tracks
    {
        QJsonObject js;
            GeoWriter.writeToJson(js);
        json["GeoWriter"] = js;
    }

    // Visibility level control
    {
        QJsonObject js;
            js["Enabled"] = ui->cbLimitVisibility->isChecked();
            js["Level"]   = ui->sbLimitVisibility->value();
        json["LimitVisibility"] = js;
    }

    // Marker properties
    {
        QJsonObject js;
        GeoMarkProps.writeToJson(js);
        json["GeoMarkProps"] = js;
    }
}

void AGeometryWindow::readFromJson(const QJsonObject & json)
{
    fRecallWindow = false;
    bool ok = jstools::parseJson(json, "ZoomLevel", ZoomLevel);
    if (ok && !UseJSRoot) Zoom(true);

    // Text using tracks
    {
        QJsonObject js;
        ok = jstools::parseJson(json, "GeoWriter", js);
        if (ok) GeoWriter.readFromJson(js);
    }

    // Visibility level control
    {
        QJsonObject js;
        ok = jstools::parseJson(json, "LimitVisibility", js);
        bool on = false;
        jstools::parseJson(js, "Enabled", on);
        ui->cbLimitVisibility->setChecked(on);
        int level = 3;
        jstools::parseJson(js, "Level", level);
        ui->sbLimitVisibility->setValue(level);
    }

    // Marker properties
    {
        QJsonObject js;
        ok = jstools::parseJson(json, "GeoMarkProps", js);
        if (ok) GeoMarkProps.readFromJson(js);
    }

    if (!UseJSRoot) RasterWindow->forceResize();
}

bool AGeometryWindow::event(QEvent *event)
{
    if (event->type() == QEvent::WindowActivate)
    {
        if (UseJSRoot) ; // !!!***
        else RasterWindow->updateRootCanvas();
    }

    return AGuiWindow::event(event);
}

#include <QCloseEvent>
void AGeometryWindow::closeEvent(QCloseEvent * event)
{
    //fix for bug with root reported for Qt 5.14: close then restore results in resize of the canvas to huge size, and nothing is shown on the widow
    event->ignore();
    hide();
}

//#include "anetworkmodule.h"
void AGeometryWindow::showSensorIndexes()
{
    std::vector<QString> tmp;
    for (int i = 0; i < ASensorHub::getConstInstance().countSensors(); i++)
        tmp.push_back( QString::number(i) );
    showText(tmp, kBlue, AGeoWriter::Sensors);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

#include "acalorimeterhub.h"
void AGeometryWindow::showCalorimeterIndexes()
{
    const size_t numCal = ACalorimeterHub::getConstInstance().countCalorimeters();
    std::vector<QString> tmp;
    for (size_t i = 0; i < numCal; i++)
        tmp.push_back( QString::number(i) );
    showText(tmp, kRed, AGeoWriter::Calorimeters);
}

void AGeometryWindow::showText(const std::vector<QString> & textVec, int color, AGeoWriter::EDraw onWhat, bool bFullCycle)
{
    if (bFullCycle) Geometry.GeoManager->ClearTracks();
    if (!isVisible()) showNormal();

    if (!RasterWindow->fCanvas->HasViewer3D()) return;

    AGeoViewParameters & p = RasterWindow->ViewParameters;
    p.read(RasterWindow->fCanvas);

    GeoWriter.setOrientationRoot(p.Lat, p.Long/*, p.Psi*/);

    if (bFullCycle) ShowGeometry(false);

    GeoWriter.drawText(textVec, color, onWhat);

    if (bFullCycle)
    {
        Geometry.GeoManager->DrawTracks();
        UpdateRootCanvas();
    }
}

void AGeometryWindow::AddLineToGeometry(QPointF& start, QPointF& end, Color_t color, int width)
{
    Int_t track_index = Geometry.GeoManager->AddTrack(2,22); //  Here track_index is the index of the newly created track in the array of primaries. One can get the pointer of this track and make it known as current track by the manager class:
    TVirtualGeoTrack *track = Geometry.GeoManager->GetTrack(track_index);
    track->SetLineColor(color);
    track->SetLineWidth(width);

    track->AddPoint(start.x(), start.y(), 0, 0);
    track->AddPoint(end.x(), end.y(), 0, 0);
}

void AGeometryWindow::AddPolygonfToGeometry(QPolygonF& poly, short color, int width)
{
    if (poly.size()<2) return;
    for (int i=0; i<poly.size()-1; i++)
        AddLineToGeometry(poly[i], poly[i+1], color, width);
}

void AGeometryWindow::ShowPMsignals(const std::vector<float> & event, bool bFullCycle)
{
    std::vector<QString> tmp;
    for (const float & f : event)
        tmp.push_back( QString::number(f) );
    showText(tmp, kBlack, AGeoWriter::Sensors, bFullCycle);
}

void AGeometryWindow::showGeoMarkers()
{
    if (GeoMarkers.empty()) return;

    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        SetAsActiveRootWindow();
        for (AGeoMarkerClass * gm : GeoMarkers)
        {
            if (gm->Type != EGeoMarkerType::Undefined) GeoMarkProps.applyProperties(gm);
            gm->Draw("same");
        }
        UpdateRootCanvas();
    }
    else
        ShowGeometry(false);
}

#include "anoderecord.h"
void AGeometryWindow::addPhotonNodeGeoMarker(const ANodeRecord & record)
{
    if (GeoMarkers.empty() || GeoMarkers.back()->Type != EGeoMarkerType::PosTrue)
    {
        AGeoMarkerClass * gm = new AGeoMarkerClass(EGeoMarkerType::PosTrue, 21, 10, kBlue);
        GeoMarkers.push_back(gm);
    }
    GeoMarkers.back()->SetNextPoint(record.R[0], record.R[1], record.R[2]);
}

void AGeometryWindow::addGeoMarkers(const std::vector<std::array<double, 3>> & XYZs, int color, int style, double size)
{
    AGeoMarkerClass * M = new AGeoMarkerClass(EGeoMarkerType::Undefined, style, size, color);
    for (const auto & pos : XYZs)
        M->SetNextPoint(pos[0], pos[1], pos[2]);
    GeoMarkers.push_back(M);
}

void AGeometryWindow::showPhotonTunnel(int from, int to, int color)
{
    if (from < 0 || from >= Geometry.PhotonFunctionals.size()) return;
    if (to   < 0 ||   to >= Geometry.PhotonFunctionals.size()) return;

    int track_index = Geometry.GeoManager->AddTrack(2, 22);
    TVirtualGeoTrack * track = Geometry.GeoManager->GetTrack(track_index);
    track->SetLineColor(color);
    track->SetLineWidth(2);
    //track->SetLineStyle(1);

    const AVector3 & fromPos = std::get<2>(Geometry.PhotonFunctionals[from]);
    track->AddPoint(fromPos[0], fromPos[1], fromPos[2], 0);

    const AVector3 & toPos = std::get<2>(Geometry.PhotonFunctionals[to]);
    track->AddPoint(toPos[0], toPos[1], toPos[2], 0);
}

#include "aparticlesourceplotter.h"
#include "aphotonsourceplotter.h"
#include "aparticlesimhub.h"
#include "aphotonsimhub.h"
void AGeometryWindow::showSources()
{
    ClearTracks(false);
    bool triggerShowTracks = false;

    clearSourceMarkers();

    if (ui->pbShowParticleSources->isChecked())
    {
        if (AParticleSimHub::getInstance().Settings.GenerationMode == AParticleSimSettings::Sources)
        {
            ASourceGeneratorSettings & simSet = AParticleSimHub::getInstance().Settings.SourceGenSettings;
            if (simSet.SourceEdit)
            {
                AGeoMarkerClass * marks = AParticleSourcePlotter::plotSource(simSet.SourceEdit);
                if (marks) GeoMarkers.push_back(marks); // show is in the caller
            }
            else
            {
                for (AParticleSourceRecordBase * source : simSet.SourceData)
                {
                    if (source->Activity == 0) continue;
                    AGeoMarkerClass * marks = AParticleSourcePlotter::plotSource(source);
                    if (marks) GeoMarkers.push_back(marks); // show is in the caller
                }
            }
            triggerShowTracks = true;
        }
    }

    if (ui->pbShowPhotonSources->isChecked())
    {
        if (APhotonSimHub::getConstInstance().Settings.SimType == EPhotSimType::PhotonBombs)
        {
            AGeoMarkerClass * marks = APhotonSourcePlotter::plotSource();
            if (marks) GeoMarkers.push_back(marks); // show is in the caller
            else       triggerShowTracks = true;
        }
    }

    if (triggerShowTracks) ShowTracks();
}

#include "aphotonfunctionalhub.h"
void AGeometryWindow::onRequestShowConnection(int index, bool outgoing, bool incoming)
{
    if (!Geometry.GeoManager) return;
    ClearTracks(false);
    if ((outgoing || incoming) && index >= 0 && size_t(index) < Geometry.PhotonFunctionals.size())
    {
        const auto & hub = APhotonFunctionalHub::getConstInstance();
        const int to = hub.destination(index);
        const bool pair = outgoing && incoming && to >= 0 && hub.destination(to) == index;
        if (outgoing && to >= 0)
            showPhotonTunnel(index, to, pair ? kViolet : kBlue);
        if (incoming)
            for (const auto & rec : hub.records())
                if (rec.LinkedTo == index && !(pair && rec.Index == to))
                    showPhotonTunnel(rec.Index, index, kOrange + 7);
    }
    ShowTracks();
}

void AGeometryWindow::onRequestShowAllConnections()
{
    ClearTracks();

    const APhotonFunctionalHub & hub = APhotonFunctionalHub::getConstInstance();
    for (const auto & rec : hub.records())
        if (rec.LinkedTo >= 0) showPhotonTunnel(rec.Index, rec.LinkedTo, kBlue);

    ShowTracks();
}

void AGeometryWindow::ShowTracksAndMarkers()
{
    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        ShowTracks();
        showGeoMarkers();
    }
    else
    {
        ShowGeometry(true, false);
    }
}

void AGeometryWindow::ClearTracks(bool bRefreshWindow)
{
    Geometry.GeoManager->ClearTracks();
    if (bRefreshWindow)
    {
        int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
        if (Mode == 0)
        {
            SetAsActiveRootWindow();
            UpdateRootCanvas();
        }
        else ShowGeometry(false);
    }
}

void AGeometryWindow::clearSourceMarkers()
{
    for (int i = GeoMarkers.size() - 1; i > -1; i--)
    {
        if (GeoMarkers[i]->Type == EGeoMarkerType::PrimarySource)
        {
            delete GeoMarkers[i];
            GeoMarkers.erase(GeoMarkers.begin() + i);
        }
    }
}

void AGeometryWindow::clearGeoMarkers(int All_Rec_True)
{
    for (int i = GeoMarkers.size()-1; i>-1; i--)
    {
        switch (All_Rec_True)
        {
        case 1:
            if (GeoMarkers[i]->Type == EGeoMarkerType::PosReconstructed)
            {
                delete GeoMarkers[i];
                GeoMarkers.erase(GeoMarkers.begin() + i);
            }
            break;
        case 2:
            if (GeoMarkers[i]->Type == EGeoMarkerType::PosTrue)
            {
                delete GeoMarkers[i];
                GeoMarkers.erase(GeoMarkers.begin() + i);
            }
            break;
        case 0:
        default:
            delete GeoMarkers[i];
        }
    }

    if (All_Rec_True == 0) GeoMarkers.clear();
}

void AGeometryWindow::on_cbColor_toggled(bool checked)
{
    ColorByMaterial = checked;
    //emit requestUpdateMaterialListWidget();
    ShowGeometry(true, false);
}

void AGeometryWindow::on_pbShowTracks_clicked()
{
    ShowTracks();
}

void AGeometryWindow::onParticleSourcesChanged()
{
    if (ui->pbShowParticleSources->isChecked()) ShowGeometry(false, true, false);
}

void AGeometryWindow::onPhotonSourcesChanged()
{
    if (ui->pbShowPhotonSources->isChecked()) ShowGeometry(false, true, false);
}

// Coordinates in the local midplane. u is transverse to a wire, v runs along it.
struct WireGridFamily
{
    int axis = 0;
    double pitch = 0, offset = 0;
    int first = 0, count = 0;
    double halfLength = 0, radius = 0, tolerance = 0;
    struct Vertex {double u, v;};
    std::vector<Vertex> vertices;

    bool prepare(const AGeoShape * shape, const APFM_WireGrid & model, int direction)
    {
        axis = direction;
        pitch = model.Value_mm[axis == 0 ? APFM_WireGrid::PitchX : APFM_WireGrid::PitchY];
        const double shift = model.Value_mm[axis == 0 ? APFM_WireGrid::ShiftX : APFM_WireGrid::ShiftY];
        // Same phase as APFM_WireGrid::firstHit: zero shift centres an opening.
        offset = std::remainder(shift, pitch) + 0.5 * pitch;

        double low, high;
        if (const auto * box = dynamic_cast<const AGeoBox*>(shape))
        {
            high = axis == 0 ? box->dx : box->dy;
            low = -high;
            halfLength = axis == 0 ? box->dy : box->dx;
        }
        else if (const auto * tube = dynamic_cast<const AGeoTube*>(shape))
        {
            if (tube->rmin != 0) return false;
            radius = high = tube->rmax;
            low = -high;
        }
        else if (const auto * poly = dynamic_cast<const AGeoPolygon*>(shape))
        {
            if (poly->nedges < 3 || poly->dphi != 360 || poly->rminL != 0 ||
                poly->rminU != 0 || poly->rmaxL != poly->rmaxU) return false;
            // TGeoPgon starts at a vertex on +X and specifies the apothem.
            const double step = 2 * std::acos(-1.0) / poly->nedges;
            const double r = poly->rmaxL / std::cos(0.5 * step);
            low = high = 0;
            for (int i = 0; i < poly->nedges; ++i)
            {
                const double x = r * std::cos(i * step), y = r * std::sin(i * step);
                vertices.push_back(axis == 0 ? Vertex{x,y} : Vertex{y,x});
                low = std::min(low, vertices.back().u);
                high = std::max(high, vertices.back().u);
            }
        }
        else return false;

        // Count before allocating ROOT tracks, even for an extremely small pitch.
        tolerance = 16 * std::numeric_limits<double>::epsilon() * std::max(-low, high);
        const double begin = std::ceil((low - tolerance - offset) / pitch);
        const double end = std::floor((high + tolerance - offset) / pitch);
        if (!(end - begin < std::numeric_limits<int>::max())) return false;
        first = static_cast<int>(begin);
        count = static_cast<int>(end - begin + 1);
        // A tangent touching only one point has no visible axis.
        double a, b;
        if (count > 0 && !clip(coordinate(first), a, b)) { ++first; --count; }
        if (count > 0 && !clip(coordinate(first + count - 1), a, b)) --count;
        return true;
    }

    double coordinate(int index) const {return std::fma(index, pitch, offset);}

    bool clip(double u, double & a, double & b) const
    {
        if (vertices.empty())
        {
            if (radius > 0 && std::abs(u) >= radius - tolerance) return false;
            b = radius > 0 ? std::sqrt((radius-u)*(radius+u)) : halfLength;
            a = -b;
            return b > 0;
        }

        a = std::numeric_limits<double>::infinity();
        b = -a;
        Vertex prev = vertices.back();
        for (const Vertex & next : vertices)
        {
            if (std::abs(next.u - u) <= tolerance)
            {
                a = std::min(a, next.v);
                b = std::max(b, next.v);
            }
            else if (u > std::min(prev.u, next.u) && u < std::max(prev.u, next.u))
            {
                const double v = prev.v + (next.v - prev.v) * ((u - prev.u) / (next.u - prev.u));
                a = std::min(a, v);
                b = std::max(b, v);
            }
            prev = next;
        }
        return b - a > tolerance;
    }
};

static bool addWireGridTracks(const AGeoObject * obj, AGeometryHub & geo, QWidget * parent)
{
    if (!obj || !geo.Top) return false;
    const auto * role = dynamic_cast<const AGeoPhotonFunctional*>(obj->Role);
    if (!role) return false;
    const auto * model = dynamic_cast<const APFM_WireGrid*>(role->DefaultModel);
    if (!model) return false;

    const QString error = model->checkModel(false);
    if (!error.isEmpty())
    {
        guitools::message(error, parent);
        return false;
    }

    std::vector<WireGridFamily> families(model->Crossed ? 2 : 1);
    qint64 perCopy = 0;
    for (int axis = 0; axis < int(families.size()); ++axis)
    {
        if (!families[axis].prepare(obj->Shape, *model, axis))
        {
            guitools::message("Cannot display wire axes. Check the carrier shape and wire pitch.", parent);
            return false;
        }
        perCopy += families[axis].count;
    }
    if (perCopy == 0) return false;

    const QByteArray name = obj->Name.toLocal8Bit();
    TGeoIterator scan(geo.Top);
    qint64 total = 0;
    while (TGeoNode * node = scan())
        if (name == node->GetVolume()->GetName()) total += perCopy;

    if (total == 0) return false;
    if (total > std::numeric_limits<int>::max())
    {
        guitools::message("Too many wire axes for ROOT track indices.", parent);
        return false;
    }
    if (total > 10000)
    {
        const QString question = QString("Displaying this wire grid requires %1 tracks and may slow down the geometry viewer. Continue?").arg(total);
        if (QMessageBox::question(parent, "WireGrid", question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
    }

    TGeoIterator it(geo.Top);
    while (TGeoNode * node = it())
    {
        if (name != node->GetVolume()->GetName()) continue;
        const TGeoMatrix * matrix = it.GetCurrentMatrix();
        for (const WireGridFamily & family : families)
            for (int i = 0; i < family.count; ++i)
            {
                const double u = family.coordinate(family.first + i);
                double a, b;
                if (!family.clip(u, a, b)) continue;
                const int index = geo.GeoManager->AddTrack(1, 22);
                TVirtualGeoTrack * track = geo.GeoManager->GetTrack(index);
                track->SetLineColor(kRed);
                track->SetLineWidth(1);
                for (double v : {a, b})
                {
                    double local[3] = {}, world[3];
                    local[family.axis] = u;
                    local[1-family.axis] = v;
                    matrix->LocalToMaster(local, world);
                    track->AddPoint(world[0], world[1], world[2], 0);
                }
            }
    }
    return true;
}

void AGeometryWindow::showHighlightedObject(QString name)
{
    if (bDisableDraw) return;

    // Raster source plotting can clear tracks. JSROOT draws them with the geometry.
    if (!UseJSRoot) ShowGeometry(true, false, false);
    const bool added = addWireGridTracks(Geometry.World->findObjectByName(name), Geometry, this);
    if (UseJSRoot) ShowGeometry(true, false, false);
    else if (added) ShowTracks();
}

void AGeometryWindow::ShowTracks(bool activateWindow)
{
    if (bDisableDraw) return;

    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        SetAsActiveRootWindow();
        Geometry.GeoManager->DrawTracks();
        UpdateRootCanvas();
    }
    else ShowGeometry(false);

    if (activateWindow) ShowAndFocus();
}

void AGeometryWindow::onRequestShowTracksFromScript()
{
    ShowTracks();
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::onRequestClearTracksFromScript()
{
    Geometry.GeoManager->ClearTracks();
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::onRequestClearMarkersFromScript()
{
    clearGeoMarkers();
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::onRequestSaveImageFromScript(QString fileName)
{
    SaveAs(fileName);
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::onRequestAddMarkersFromScript(AGeoMarkerClass * markers)
{
    GeoMarkers.push_back(markers);
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::onRequestAddTrackFromScript(TVirtualGeoTrack * track)
{
    Geometry.GeoManager->AddTrack(track);
    qApp->processEvents();
    emit taskRequestedFromScriptCompleted();
}

void AGeometryWindow::ShowPoint(const double *r, bool keepTracks)
{
    clearGeoMarkers();

    AGeoMarkerClass * marks = new AGeoMarkerClass(EGeoMarkerType::Undefined, 3, 10, kBlack);
    marks->SetNextPoint(r[0], r[1], r[2]);
    GeoMarkers.push_back(marks);
    AGeoMarkerClass* marks1 = new AGeoMarkerClass(EGeoMarkerType::Undefined, 4, 3, kRed);
    marks1->SetNextPoint(r[0], r[1], r[2]);
    GeoMarkers.push_back(marks1);

    ShowGeometry(false);
    if (keepTracks) ShowTracks();

    showNormal();
    activateWindow();
}

void AGeometryWindow::addGenerationMarker(const double * Pos)
{
    AGeoMarkerClass * marks = nullptr;
    if (!GeoMarkers.empty() && GeoMarkers.back()->Type == EGeoMarkerType::PointOfOrigin) marks = GeoMarkers.back();
    else
    {
        marks = new AGeoMarkerClass(EGeoMarkerType::PointOfOrigin, 7, 1, 1);
        GeoMarkers.push_back(marks);
    }

    marks->SetNextPoint(Pos[0], Pos[1], Pos[2]);
}

void AGeometryWindow::CenterView(double *r)
{
    if (UseJSRoot) return;

    if (!RasterWindow->fCanvas->HasViewer3D()) return;

    AGeoViewParameters & p = RasterWindow->ViewParameters;
    p.read(RasterWindow->fCanvas);

    const double size = 100.0;

    for (int i=0; i<3; i++)
    {
        p.RangeLL[i] = r[i] - size;
        p.RangeUR[i] = r[i] + size;
    }
    p.WinX = 0;
    p.WinY = 0;

    RasterWindow->setVisible(false);
    p.apply(RasterWindow->fCanvas);
    RasterWindow->setVisible(true);
    TView3D * v = static_cast<TView3D*>(RasterWindow->fCanvas->GetView());
    v->Zoom();
}

void AGeometryWindow::on_pbClearTracks_clicked()
{
    Geometry.GeoManager->ClearTracks();
    //Geometry.notifyRootServerGeometryChanged();
    ShowGeometry(true, false);
}

void AGeometryWindow::on_pbTop_clicked()
{
    if (ui->cobViewer->currentIndex() == 0)
    {
        SetAsActiveRootWindow();
        TView * v = RasterWindow->fCanvas->GetView();
        v->Top();
        RasterWindow->fCanvas->Modified();
        RasterWindow->fCanvas->Update();
        readRasterWindowProperties();
        CameraControl->updateGui();
    }
    else
        redrawWebView(";roty90.0;rotz0");
}

void AGeometryWindow::on_pbFront_clicked()
{
    if (ui->cobViewer->currentIndex() == 0)
    {
        SetAsActiveRootWindow();
        TView *v = RasterWindow->fCanvas->GetView();
        v->Front();
        RasterWindow->fCanvas->Modified();
        RasterWindow->fCanvas->Update();
        readRasterWindowProperties();
        CameraControl->updateGui();
    }
    else
        redrawWebView(";roty90.0;rotz90.0");
}

void AGeometryWindow::on_pbSide_clicked()
{
    if (ui->cobViewer->currentIndex() == 0)
    {
        SetAsActiveRootWindow();
        TView *v = RasterWindow->fCanvas->GetView();
        v->Side();
        RasterWindow->fCanvas->Modified();
        RasterWindow->fCanvas->Update();
        readRasterWindowProperties();
        CameraControl->updateGui();
    }
    else
        redrawWebView(";roty180.0,rotz0");
}

void AGeometryWindow::onRasterWindowChange()
{
    fRecallWindow = true;
    CameraControl->updateGui();
}

void AGeometryWindow::readRasterWindowProperties()
{
    if (UseJSRoot) return; // no RasterWindow in this mode
    fRecallWindow = true;
    RasterWindow->ViewParameters.read(RasterWindow->fCanvas);
}

void AGeometryWindow::on_cbShowAxes_toggled(bool /*checked*/)
{
    if (ui->cobViewer->currentIndex() == 0)
    {
        TView *v = RasterWindow->fCanvas->GetView();
        v->ShowAxis(); //it actually toggles show<->hide
    }
    else ShowGeometry(true, false);
}

void AGeometryWindow::Zoom(bool update)
{
    TView3D *v = dynamic_cast<TView3D*>(RasterWindow->fCanvas->GetView());
    if (!v) return;

    double zoomFactor = 1.0;
    if (ZoomLevel > 0) zoomFactor = pow(1.25, ZoomLevel);
    else if (ZoomLevel < 0) zoomFactor = pow(0.8, -ZoomLevel);
    if (ZoomLevel != 0) v->ZoomView(0, zoomFactor);
    if (update)
    {
        RasterWindow->forceResize();
        //fRecallWindow = false;
        UpdateRootCanvas();
    }
}

void AGeometryWindow::FocusVolume(QString name)
{
    if (UseJSRoot) return;
    CameraControl->setFocus(name);
}

void AGeometryWindow::on_actionDefault_zoom_1_triggered()
{
    ZoomLevel++;
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::on_actionDefault_zoom_2_triggered()
{
    ZoomLevel--;
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::on_actionDefault_zoom_to_0_triggered()
{
    ZoomLevel = 0;
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::on_actionSet_line_width_for_objects_triggered()
{
    doChangeLineWidth(1);
}

void AGeometryWindow::on_actionDecrease_line_width_triggered()
{
    doChangeLineWidth(-1);
}

void AGeometryWindow::doChangeLineWidth(int deltaWidth)
{
    TObjArray * list = Geometry.GeoManager->GetListOfVolumes();
    const int numVolumes = list->GetEntries();
    for (int i = 0; i < numVolumes; i++)
    {
        TGeoVolume * tv = (TGeoVolume*)list->At(i);
        int LWidth = tv->GetLineWidth() + deltaWidth;
        if (LWidth < 1) LWidth = 1;
        tv->SetLineWidth(LWidth);
    }
    Geometry.changeLineWidthOfVolumes(deltaWidth);
    ShowGeometry(true, false);
}

void AGeometryWindow::redrawWebView(QString extraArguments)
{
#ifdef __USE_ANTS_JSROOT__
    QString s = "http://localhost:8080/?nobrowser&item=Objects/GeoWorld/world&opt=nohighlight;dray;all;tracks";
    //QString s = "http://localhost:8080/?item=Objects/GeoWorld/world&opt=nohighlight;dray;all;tracks"; // with browser

    if (ui->cbShowTop->isChecked())           s += ";showtop";
    if (ui->cobViewType->currentIndex() == 1) s += ";ortho_camera_rotate";
    if (ui->cbWireFrame->isChecked())         s += ";wire";
    if (ui->cbShowAxes->isChecked())          s += ";axis";

    s += ";z";
    s += QString(";transp%1").arg(ui->sbTransparency->value());
    //s += QString(";geosegm20");  // ?before? geosegm=20

    s += extraArguments;

    qDebug() << "---->" << s;

    prepareGeoManager(true);
    Geometry.notifyRootServerGeometryChanged();

    WebView->load(QUrl(s));
    WebView->show();
#endif
}

void AGeometryWindow::on_actionOpen_GL_viewer_triggered()
{
    if (UseJSRoot) return;

    int tran = ui->sbTransparency->value();
    TObjArray * list = Geometry.GeoManager->GetListOfVolumes();
    int numVolumes = list->GetEntries();

    for (int i = 0; i < numVolumes; i++)
    {
        TGeoVolume * tv = (TGeoVolume*)list->At(i);
        tv->SetTransparency(tran);
    }

    RasterWindow->fCanvas->GetViewer3D("ogl");
}

void AGeometryWindow::on_actionJSROOT_in_browser_triggered()
{
#ifdef USE_ROOT_HTML
    ARootHttpServer & RootServer = ARootHttpServer::getInstance();
    if (RootServer.isRunning())
    {

        // !!!*** use the same code to generate URL as in the widget

        //QString t = "http://localhost:8080/?nobrowser&item=[Objects/GeoWorld/WorldBox_1,Objects/GeoTracks/TObjArray]&opt=dray;all;tracks";
        //QString t = "http://localhost:8080/?nobrowser&item=Objects/GeoWorld/world&opt=dray;all;tracks";
        QString t = "http://localhost:8080/?nobrowser&item=Objects/GeoWorld/world&opt=all;tracks";
        t += ";transp"+QString::number(ui->sbTransparency->value());
        if (ui->cbShowAxes->isChecked()) t += ";axis";

        QDesktopServices::openUrl(QUrl(t));
    }
    else
    {
        guitools::message("Start ROOT http server to use this feature"
                          "\nUse MainWindow->Menu->Settings->Net->Run_ROOT_HTTP_server", this);
    }
#else
    guitools::message("ANTS3 has to be compiled with the activated option in ants3.pro:"
            "\nCONFIG += ants3_RootServer\n", this);
#endif
}

/*
    QWebEnginePage * page = WebView->page();
    page->runJavaScript(

//    "JSROOT.NewHttpRequest(\"http://localhost:8080/Objects/GeoWorld/WorldBox_1/root.json\", \"object\","
//    //"JSROOT.NewHttpRequest(\"http://localhost:8080/Objects/GeoTracks/TObjArray/root.json\", \"object\","
//    "function(res) {"
//        //"if (res) console.log('Retrieve object', res._typename);"
//        //    "else console.error('Fail to get object');"
//        //  "JSROOT.cleanup();"

//          //"JSROOT.redraw(\"onlineGUI_drawing\", res, \"transp50,tracks\");"
//          //"JSROOT.redraw(\"onlineGUI_drawing\", res, \"transp50,tracks\");"
//          "JSROOT.draw(\"onlineGUI_drawing\", res, \"transp50,tracks\");"
//    "}).send();");



                "var xhr = JSROOT.NewHttpRequest('http://localhost:8080/multi.json?number=2', 'multi', function(res)"
                                                        "{"
                                                            "if (!res) return;"
                                                            "JSROOT.redraw('onlineGUI_drawing', res[0], 'transp50;tracks');"
                                                        "}"
                                                ");"
                "xhr.send('Objects/GeoWorld/WorldBox_1/root.json\\nObjects/GeoTracks/TObjArray/root.json\\n');"
                //"xhr.send('/Objects/GeoWorld/WorldBox_1/root.json\n');"
                );
*/

void AGeometryWindow::on_cbLimitVisibility_clicked()
{
    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
        ShowGeometry(true, false);
    else
        redrawWebView();
}

void AGeometryWindow::on_sbLimitVisibility_editingFinished()
{
    ui->sbLimitVisibility->blockSignals(true);

    ui->sbLimitVisibility->clearFocus();
    on_cbLimitVisibility_clicked();

    ui->sbLimitVisibility->blockSignals(false);
}

void AGeometryWindow::on_cobViewType_currentIndexChanged(int index)
{
    if (TMPignore) return;

    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        TView *v = RasterWindow->fCanvas->GetView();
        if (index == 0)
        {
            ModePerspective = true;
            v->SetPerspective();
        }
        else
        {
            ModePerspective = false;
            v->SetParallel();
        }

        RasterWindow->fCanvas->Modified();
        RasterWindow->fCanvas->Update();
        readRasterWindowProperties();
        CameraControl->updateGui();

#if ROOT_VERSION_CODE < ROOT_VERSION(6,11,1)
        RasterWindow->setInvertedXYforDrag( index==1 );
#endif
    }
    else
    {
        prepareGeoManager();
        redrawWebView();
        // ShowGeometry(true, false);
    }
}

void AGeometryWindow::on_pbSaveAs_clicked()
{
    QFileDialog *fileDialog = new QFileDialog;
    fileDialog->setDefaultSuffix("png");
    QString fileName = fileDialog->getSaveFileName(this, "Save image as file", "", "png (*.png);;gif (*.gif);;Jpg (*.jpg)");
    if (fileName.isEmpty()) return;

    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        QFileInfo file(fileName);
        if(file.suffix().isEmpty()) fileName += ".png";
        AGeometryWindow::SaveAs(fileName);
//        if (AGlobalSettings::getInstance().fOpenImageExternalEditor) QDesktopServices::openUrl(QUrl("file:"+fileName, QUrl::TolerantMode));
    }
    else
    {
#ifdef __USE_ANTS_JSROOT__
        WebView->grab().save(fileName, "PNG");
#endif
    }
}

#include <QApplication>
#include <QClipboard>
void AGeometryWindow::on_pbSaveAs_customContextMenuRequested(const QPoint &)
{
    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
    {
        RasterWindow->saveAs("tmpImage.png");
        QImage image("tmpImage.png");
        QApplication::clipboard()->setImage(image, QClipboard::Clipboard);
    }
    else
    {
#ifdef __USE_ANTS_JSROOT__
        WebView->grab().save("tmpImage.png", "PNG");
        QImage image("tmpImage.png");
        QApplication::clipboard()->setImage(image, QClipboard::Clipboard);
#endif
    }
}

void AGeometryWindow::on_pbCameraDialog_clicked()
{
    if (UseJSRoot) return;

    if (CameraControl->xPos == 0 && CameraControl->yPos == 0)
    {
        CameraControl->xPos = x() + width() + 3;
        CameraControl->yPos = y() + 0.5*height() - 0.5*CameraControl->height();

        CameraControl->move(CameraControl->xPos, CameraControl->yPos);
        bool bVis = guitools::assureWidgetIsWithinVisibleArea(CameraControl);
        if (!bVis)
        {
            CameraControl->xPos = x() + 0.5*width()  - 0.5*CameraControl->width();
            CameraControl->yPos = y() + 0.5*height() - 0.5*CameraControl->height();
        }
    }

    CameraControl->showAndUpdate();
}

void AGeometryWindow::on_pbClearMarkers_clicked()
{
    clearGeoMarkers();
    //on_pbShowGeometry_clicked();
    ShowGeometry(true, false);
}

void AGeometryWindow::showParticleMonIndexes()
{
    Geometry.GeoManager->ClearTracks();

    const int numMon = AMonitorHub::getConstInstance().countMonitors(AMonitorHub::Particle);
    std::vector<QString> tmp;
    for (int i = 0; i < numMon; i++) tmp.push_back( QString::number(i) );
    showText(tmp, kGreen, AGeoWriter::PartMons, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showPhotonMonIndexes()
{
    Geometry.GeoManager->ClearTracks();

    int numMon = AMonitorHub::getConstInstance().countMonitors(AMonitorHub::Photon);
    std::vector<QString> tmp;
    for (int i = 0; i < numMon; i++) tmp.push_back( QString::number(i) );
    showText(tmp, kBlue, AGeoWriter::PhotMons, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showSensorModelIndexes(int iModel)
{
    Geometry.GeoManager->ClearTracks();

    const ASensorHub & SH = ASensorHub::getConstInstance();
    int numSensors = SH.countSensors();
    std::vector<QString> tmp;
    for (int i = 0; i < numSensors; i++)
    {
        const int index = SH.getModelIndex(i);
        if (iModel != -1 && iModel != index)
            tmp.push_back("");
        else
            tmp.push_back( QString::number(index) );
    }
    showText(tmp, kRed, AGeoWriter::Sensors, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showSensorGains()
{
    Geometry.GeoManager->ClearTracks();

    const ASensorHub & SH = ASensorHub::getConstInstance();
    const int numSensors = SH.countSensors();
    const size_t numGains = SH.SensorGains.size();

    std::vector<QString> tmp;
    for (int i = 0; i < numSensors; i++)
    {
        if (i < numGains) tmp.push_back( QString::number(SH.SensorGains[i]) );
        else              tmp.push_back("");
    }

    showText(tmp, kMagenta, AGeoWriter::Sensors, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showPhotonFunctionalIndexes()
{
    Geometry.GeoManager->ClearTracks();

    //const APhotonFunctionalHub & PhFunHub = APhotonFunctionalHub::getConstInstance();
    const size_t num = Geometry.PhotonFunctionals.size();
    std::vector<QString> tmp;
    for (size_t i = 0; i < num; i++) tmp.push_back( QString::number(i) );
    showText(tmp, kRed, AGeoWriter::PhotonFunctional, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showAnalyzerIndexes()
{
    Geometry.GeoManager->ClearTracks();

    const size_t num = Geometry.countParticleAnalyzers();
    std::vector<QString> tmp;
    for (size_t i = 0; i < num; i++) tmp.push_back( QString::number(i) );
    showText(tmp, kRed, AGeoWriter::Analyzers, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

void AGeometryWindow::showScintillatorIndexes()
{
    Geometry.GeoManager->ClearTracks();

    const size_t num = Geometry.countScintillators();
    std::vector<QString> tmp;
    for (size_t i = 0; i < num; i++) tmp.push_back( QString::number(i) );
    showText(tmp, kBlue, AGeoWriter::Scints, true);

    /*
    emit requestUpdateRegisteredGeoManager();
    */
}

#include "ashownumbersdialog.h"
void AGeometryWindow::on_pbShowNumbers_clicked()
{
    AShowNumbersDialog d(LastShowObjectType, *this);
    d.exec();
    LastShowObjectType = d.getLastSelectedObjectType();
}

void AGeometryWindow::on_cbWireFrame_clicked(bool)
{
    ShowGeometry(true, false);
}

void AGeometryWindow::on_sbTransparency_editingFinished()
{
    ShowGeometry(true, false);
}

void AGeometryWindow::on_cbShowTop_clicked(bool checked)
{
    Geometry.Top->SetVisibility(checked);
    ShowGeometry(true, false);
/*
    int Mode = ui->cobViewer->currentIndex(); // 0 - standard, 1 - jsroot
    if (Mode == 0)
        ShowGeometry(true, false);
    else
    {
#ifdef __USE_ANTS_JSROOT__
        ShowGeometry(true, false);
        QWebEnginePage * page = WebView->page();
        QString js = "var painter = JSROOT.GetMainPainter(\"onlineGUI_drawing\");";
        //js += QString("painter.options.showtop = %1;").arg(checked ? "true" : "false");
        js += QString("painter.setShowTop(%1);").arg(checked ? "true" : "false");
        js += "painter.startDrawGeometry();";
        page->runJavaScript(js);
#endif
    }
*/
}

/*
void AGeometryWindow::on_pushButton_clicked()
{
    if (!UseJSRoot) return;

    QWebEnginePage * page = WebView->page();
    QString js = "getAnts3Camera()";
    qDebug() << "Run js:" << js;

    //page->runJavaScript(js, [](const QVariant & v) {qDebug() << v.toString(); });
    page->runJavaScript(js, [this](const QVariant & v) {this->onWebPageReplyViewPort(v);});
}
*/

#include "amaterialhub.h"
#include "TColor.h"
#include "TROOT.h"
void AGeometryWindow::on_cbColor_customContextMenuRequested(const QPoint & pos)
{
    if (!ui->cbColor->isChecked()) return;

    QDialog d(this);
    d.setWindowTitle("Material colors");
    d.setModal(true);
    d.show();
    d.move(this->mapToGlobal(pos));

    const AMaterialHub & MatHub = AMaterialHub::getConstInstance();
    const QStringList ml = MatHub.getListOfMaterialNames();

    QVBoxLayout * lMain = new QVBoxLayout(&d);

    int index = 1;
    for (const QString & m : ml)
    {
        TColor * tc = gROOT->GetColor(index++);
        if (!tc) return; // !!!***

        int red   = 255 * tc->GetRed();
        int green = 255 * tc->GetGreen();
        int blue  = 255 * tc->GetBlue();

        QHBoxLayout * l = new QHBoxLayout();
            QFrame * fr = new QFrame;
            fr->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
            fr->setMaximumWidth(25);
            fr->setMinimumWidth(25);
            fr->setStyleSheet(QString("background-color: rgb(%0,%1,%2)").arg(red).arg(green).arg(blue));
            l->addWidget(fr);
            l->addWidget(new QLabel(m));
            l->addStretch(15);

        lMain->addLayout(l);
    }
    d.exec();
}

void AGeometryWindow::on_cbLimitVisibility_toggled(bool checked)
{
    QFont font = ui->cbLimitVisibility->font();
    font.setBold(checked);
    ui->cbLimitVisibility->setFont(font);
}

void AGeometryWindow::on_actionSet_number_of_segments_triggered()
{
    guitools::inputInteger("Number of segments in TGeo viewer", A3Global::getInstance().NumSegmentsTGeo, 3, 1000, this);
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::on_pbShowParticleSources_clicked(bool /*checked*/)
{
    on_pbShowGeometry_clicked();
}

void AGeometryWindow::on_pbShowPhotonSources_clicked(bool checked)
{
    if (!checked) clearGeoMarkers(0);
    on_pbShowGeometry_clicked();
}

#include "ageomarkerpropsdialog.h"
void AGeometryWindow::on_actionConfigure_triggered()
{
    std::set<QString> presentTypes;
    for (AGeoMarkerClass * gm : GeoMarkers)
        presentTypes.insert(AGeoMarkerPropDatabase::typeToString(gm->Type));

    AGeoMarkerPropsDialog dia(GeoMarkProps, presentTypes, this);
    connect(&dia, &AGeoMarkerPropsDialog::requestRedraw, this, &AGeometryWindow::ShowGeometry);
    dia.exec();
}
