#include "aparticlerunsettings.h"

#ifndef JSON11
    #include "ajsontools.h"
#endif

// ---

void ASaveParticlesSettings::clear()
{
    Enabled    = false;
    VolumeName.clear();
    StopTrack  = true;
    TimeWindow = false;
    TimeFrom   = 0;
    TimeTo     = 1e10;
}

#ifndef JSON11
void ASaveParticlesSettings::writeToJson(QJsonObject &json) const
{
    json["Enabled"]    = Enabled;
    json["FileName"]   = QString(FileName.data());
    json["VolumeName"] = QString(VolumeName.data());
    json["StopTrack"]  = StopTrack;
    json["TimeWindow"] = TimeWindow;
    json["TimeFrom"]   = TimeFrom;
    json["TimeTo"]     = TimeTo;
}
#endif

#ifdef JSON11
void ASaveParticlesSettings::readFromJson(const json11::Json::object & json)
#else
void ASaveParticlesSettings::readFromJson(const QJsonObject & json)
#endif
{
    clear();

    jstools::parseJson(json, "Enabled",    Enabled);
    jstools::parseJson(json, "FileName",   FileName);
    jstools::parseJson(json, "VolumeName", VolumeName);
    jstools::parseJson(json, "StopTrack",  StopTrack);
    jstools::parseJson(json, "TimeWindow", TimeWindow);
    jstools::parseJson(json, "TimeFrom",   TimeFrom);
    jstools::parseJson(json, "TimeTo",     TimeTo);
}

// ---

#include <cmath>
#include <limits>

bool AInteractionLoggerSettings::ProcessSelection::isCreation() const
{
    return (Mode == ByType && Subtype == CreationSubtype) ||
           (Mode == ByName && Name == CreationName);
}

bool AInteractionLoggerSettings::selectsCreation() const
{
    if (!Enabled) return false;
    for (const auto & p : Processes)
        if (p.isCreation()) return true;
    return false;
}

void AInteractionLoggerSettings::clear()
{
    *this = AInteractionLoggerSettings();
}

std::string AInteractionLoggerSettings::validate(bool ignoreEnabled) const
{
    if (!Enabled && !ignoreEnabled) return "";
    if (FileName.empty()) return "Interaction Logger: empty output filename";
    if (!Primary && !Secondary) return "Interaction Logger: neither primary nor secondary particles selected";
    if (Processes.empty()) return "Interaction Logger: empty process selection";
    for (const auto & p : Processes)
    {
        if (p.Mode == ProcessSelection::ByName && p.Name.empty()) return "Interaction Logger: empty process name";
        if (p.Mode != ProcessSelection::ByName && p.Mode != ProcessSelection::ByType) return "Interaction Logger: invalid process selection mode";
    }
    for (const auto & p : Particles)
        if (p.empty()) return "Interaction Logger: empty particle name";
    for (const auto & v : Volumes)
    {
        const std::string s = (!v.empty() && v.front() == '+') ? v.substr(1) : v;
        if (s.empty() ||
            (s.find('*') != std::string::npos && s.find('*') != s.size()-1))
            return "Interaction Logger: invalid volume selector: " + v;
    }
    return "";
}

#ifndef JSON11
void AInteractionLoggerSettings::writeToJson(QJsonObject & json) const
{
    json["Enabled"] = Enabled;
    json["FileName"] = QString(FileName.data());
    json["Primary"] = Primary;
    json["Secondary"] = Secondary;
    QJsonArray particles, volumes, processes;
    for (const auto & p : Particles) particles.append(QString(p.data()));
    for (const auto & v : Volumes) volumes.append(QString(v.data()));
    for (const auto & p : Processes)
    {
        QJsonObject js;
        if (p.Mode == ProcessSelection::ByType) js["ByType"] = p.Subtype;
        else if (p.Mode == ProcessSelection::ByName) js["ByName"] = QString(p.Name.data());
        processes.append(js);
    }
    json["Particles"] = particles;
    json["Volumes"] = volumes;
    json["Processes"] = processes;
}
#endif

#ifdef JSON11
void AInteractionLoggerSettings::readFromJson(const json11::Json::object & json)
#else
void AInteractionLoggerSettings::readFromJson(const QJsonObject & json)
#endif
{
    clear();
#ifdef JSON11
    const json11::Json obj(json);
    auto get = [&obj](const char * k) { return obj[k]; };
    auto has = [&json](const char * k) { return json.count(k) != 0; };
    auto isBool = [](const json11::Json & v) { return v.is_bool(); };
    auto isString = [](const json11::Json & v) { return v.is_string(); };
    auto isArray = [](const json11::Json & v) { return v.is_array(); };
    auto isObject = [](const json11::Json & v) { return v.is_object(); };
    auto isNumber = [](const json11::Json & v) { return v.is_number(); };
    auto asString = [](const json11::Json & v) { return v.string_value(); };
    auto asArray = [](const json11::Json & v) { return v.array_items(); };
    auto asBool = [](const json11::Json & v) { return v.bool_value(); };
    auto asNumber = [](const json11::Json & v) { return v.number_value(); };
    auto member = [](const json11::Json & v, const char * k) { return v[k]; };
    auto contains = [](const json11::Json & v, const char * k) { return v.object_items().count(k) != 0; };
#else
    auto get = [&json](const char * k) { return json.value(QString::fromLatin1(k)); };
    auto has = [&json](const char * k) { return json.contains(QString::fromLatin1(k)); };
    auto isBool = [](const QJsonValue & v) { return v.isBool(); };
    auto isString = [](const QJsonValue & v) { return v.isString(); };
    auto isArray = [](const QJsonValue & v) { return v.isArray(); };
    auto isObject = [](const QJsonValue & v) { return v.isObject(); };
    auto isNumber = [](const QJsonValue & v) { return v.isDouble(); };
    auto asString = [](const QJsonValue & v) { return v.toString().toLatin1().toStdString(); };
    auto asArray = [](const QJsonValue & v) { return v.toArray(); };
    auto asBool = [](const QJsonValue & v) { return v.toBool(); };
    auto asNumber = [](const QJsonValue & v) { return v.toDouble(); };
    auto member = [](const QJsonValue & v, const char * k) { return v.toObject().value(QString::fromLatin1(k)); };
    auto contains = [](const QJsonValue & v, const char * k) { return v.toObject().contains(QString::fromLatin1(k)); };
#endif
    if (has("Enabled") && isBool(get("Enabled"))) Enabled = asBool(get("Enabled"));

    // An ill-defined particle-origin selection must not silently accept particles.
    if ((has("Primary") && !isBool(get("Primary"))) ||
        (has("Secondary") && !isBool(get("Secondary"))))
        Primary = Secondary = false;
    else
    {
        if (has("Primary")) Primary = asBool(get("Primary"));
        if (has("Secondary")) Secondary = asBool(get("Secondary"));
    }
    if (has("FileName"))
    {
        const auto v = get("FileName");
        FileName = isString(v) ? asString(v) : std::string();
    }
    auto readStrings = [&](const char * k, std::vector<std::string> & target)
    {
        if (!has(k)) return;
        const auto v = get(k);
        // An empty entry is invalid, whereas an empty list means "all".
        if (!isArray(v)) { target.emplace_back(); return; }
        for (const auto & e : asArray(v))
            target.push_back(isString(e) ? asString(e) : std::string());
    };
    readStrings("Particles", Particles);
    readStrings("Volumes", Volumes);
    if (has("Processes"))
    {
        const auto v = get("Processes");
        // Keep undefined entries in the process list itself. They can be removed
        // in the GUI, and serialize as empty selection objects.
        if (!isArray(v))
        {
            ProcessSelection p;
            p.Mode = ProcessSelection::Undefined;
            Processes.push_back(p);
        }
        else for (const auto & e : asArray(v))
        {
            ProcessSelection p;
            p.Mode = ProcessSelection::Undefined;
            if (isObject(e))
            {
                const bool byType = contains(e, "ByType");
                const bool byName = contains(e, "ByName");
                if (byType && !byName)
                {
                    const auto n = member(e, "ByType");
                    const double d = asNumber(n);
                    if (isNumber(n) && std::isfinite(d) && std::floor(d) == d &&
                        d >= std::numeric_limits<int>::min() && d <= std::numeric_limits<int>::max())
                    {
                        p.Mode = ProcessSelection::ByType;
                        p.Subtype = static_cast<int>(d);
                    }
                }
                else if (byName && !byType)
                {
                    const auto n = member(e, "ByName");
                    if (isString(n))
                    {
                        p.Mode = ProcessSelection::ByName;
                        p.Name = asString(n);
                    }
                }
            }
            Processes.push_back(p);
        }
    }
}

// ---

#ifndef JSON11
void AMaterialTransferRecord::writeToJson(QJsonObject & json) const
{
    json["Name"]     = QString(Name.data());
    json["GdmlName"] = QString(GdmlName.data());
    switch (Type)
    {
    case Direct :
        json["Type"] = "Direct";
        if (UseCustomMeanExEnergy) json["MeanExEnergy_eV"] = MeanExEnergy;
        break;
    case Nist :
        json["Type"] = "Nist";
        json["NistName"] = QString(NistName.data());
        break;
    case NCrystal :
        json["Type"] = "NCrystal";
        json["NCrystal"] = QString(NCrystalCfg.data());
        break;
    }
}
#endif

#ifdef JSON11
#include "aerrorhub.h"
void AMaterialTransferRecord::readFromJson(const json11::Json::object & json)
{
    jstools::parseJson(json, "Name",     Name);
    jstools::parseJson(json, "GdmlName", GdmlName);

    std::string type;
    jstools::parseJson(json, "Type", type);
    if      (type == "Direct")   Type = Direct;
    else if (type == "Nist")     Type = Nist;
    else if (type == "NCrystal") Type = NCrystal;
    else AErrorHub::addError("Unknown type \"" + type + "\" of material " + Name);

    jstools::parseJson(json, "NistName", NistName);
    jstools::parseJson(json, "NCrystal", NCrystalCfg);
    UseCustomMeanExEnergy = jstools::parseJson(json, "MeanExEnergy_eV", MeanExEnergy);
}
#endif

// ---

#ifndef JSON11
void AParticleRunSettings::writeToJson(QJsonObject & json, bool includeG4ants3Set) const
{
    json["OutputDirectory"]      = QString(OutputDirectory.data());

    json["SaveConfig"]           = SaveConfig;
    json["FileNameSaveConfig"]   = QString(FileNameSaveConfig.data());

    json["Seed"]                 = Seed;

    json["SaveTrackingHistory"]     = SaveTrackingHistory;
    json["FileNameTrackingHistory"] = QString(FileNameTrackingHistory.data());

    json["SaveDeposition"]       = SaveDeposition;
    json["FileNameDeposition"]   = QString(FileNameDeposition.data());
    {
        QJsonArray ar;
        for (const std::string & str : SaveDepositionVolumes) ar.push_back(QString(str.data()));
        json["SaveDepositionVolumes"] = ar;
    }
    json["SaveDepositionIncludeScintillators"] = SaveDepositionIncludeScintillators;
    {
        QJsonArray ar;
        for (const std::string & str : SaveDepositionScintVolumes) ar.push_back(QString(str.data()));
        json["SaveDepositionScintVolumes"] = ar;
    }

    json["AsciiOutput"]          = AsciiOutput;
    json["AsciiPrecision"]       = AsciiPrecision;

    QJsonObject sjs;
        SaveSettings.writeToJson(sjs);
    json["SaveParticles"] = sjs;

    QJsonObject ijs;
    InteractionLogger.writeToJson(ijs);
    json["InteractionLogger"] = ijs;

    QJsonObject mjs;
        MonitorSettings.writeToJson(mjs, includeG4ants3Set);
    json["MonitorSettings"] = mjs;

    QJsonObject cjs;
        CalorimeterSettings.writeToJson(cjs, includeG4ants3Set);
    json["CalorimeterSettings"] = cjs;

    // Particle analyzers
    {
        QJsonObject js;
        AnalyzerSettings.writeToJson(js, includeG4ants3Set);
        json["AnalyzerSettings"] = js;
    }

    if (includeG4ants3Set)
    {
        json["EventFrom"]            = EventFrom;
        json["EventTo"]              = EventTo;

        {
            QJsonArray ar;
            for (const AMaterialTransferRecord & mat : Materials)
            {
                QJsonObject js;
                mat.writeToJson(js);
                ar.push_back(js);
            }
            json["Materials"] = ar;
        }

        {
            QJsonArray ar;
            for (const auto & pair : RenamedVolumes)
            {
                QJsonObject js;
                js["GdmlName"] = QString(pair.first.data());
                js["Name"]     = QString(pair.second.data());
                ar.push_back(js);
            }
            json["RenamedVolumes"] = ar;
        }

        json["GDML"]                 = QString(GDML.data());
        json["Receipt"]              = QString(Receipt.data());

        json["GuiMode"]              = false; // to be changed by hand in the file if tests are required
    }
}
#endif

#ifdef JSON11
void AParticleRunSettings::readFromJson(const json11::Json::object & json)
#else
void AParticleRunSettings::readFromJson(const QJsonObject & json)
#endif
{
    clear();

    jstools::parseJson(json, "OutputDirectory",      OutputDirectory);

    jstools::parseJson(json, "SaveConfig",           SaveConfig);
    jstools::parseJson(json, "FileNameSaveConfig",   FileNameSaveConfig);

    jstools::parseJson(json, "Seed",                 Seed);

    jstools::parseJson(json, "SaveTrackingHistory",     SaveTrackingHistory);
    jstools::parseJson(json, "FileNameTrackingHistory", FileNameTrackingHistory);

    jstools::parseJson(json, "SaveDeposition",       SaveDeposition);
    jstools::parseJson(json, "FileNameDeposition",   FileNameDeposition);
    SaveDepositionVolumes.clear();
#ifdef JSON11
    {
        json11::Json::array ar;
        jstools::parseJson(json, "SaveDepositionVolumes", ar);
        for (size_t i = 0; i < ar.size(); i++) SaveDepositionVolumes.push_back(ar[i].string_value());
    }
    {
        json11::Json::array ar;
        jstools::parseJson(json, "SaveDepositionScintVolumes", ar);
        for (size_t i = 0; i < ar.size(); i++) SaveDepositionScintVolumes.push_back(ar[i].string_value());
    }
#else
    {
        QJsonArray ar;
        jstools::parseJson(json, "SaveDepositionVolumes", ar);
        for (int i = 0; i < ar.size(); i++) SaveDepositionVolumes.push_back(ar[i].toString().toLatin1().data());
    }
    // do not load SaveDepositionScintVolumes, filled automatically
#endif
    jstools::parseJson(json, "SaveDepositionIncludeScintillators", SaveDepositionIncludeScintillators);

#ifdef JSON11
    json11::Json::object sjs;
#else
    QJsonObject sjs;
#endif
    jstools::parseJson(json, "SaveParticles", sjs);
    SaveSettings.readFromJson(sjs);

    {
#ifdef JSON11
        json11::Json::object js;
#else
        QJsonObject js;
#endif
        jstools::parseJson(json, "InteractionLogger", js);
        InteractionLogger.readFromJson(js);
    }

#ifdef JSON11
    json11::Json::object mjs;
#else
    QJsonObject mjs;
#endif
    jstools::parseJson(json, "MonitorSettings", mjs);
    MonitorSettings.readFromJson(mjs);

#ifdef JSON11
    json11::Json::object cjs;
#else
    QJsonObject cjs;
#endif
    jstools::parseJson(json, "CalorimeterSettings", cjs);
    CalorimeterSettings.readFromJson(cjs);

    // Particle analyzers
    {
#ifdef JSON11
        json11::Json::object js;
#else
        QJsonObject js;
#endif
        jstools::parseJson(json, "AnalyzerSettings", js);
        AnalyzerSettings.readFromJson(js);
    }

    jstools::parseJson(json, "AsciiOutput",          AsciiOutput);
    jstools::parseJson(json, "AsciiPrecision",       AsciiPrecision);


#ifdef JSON11 // g4ants3 only!
    jstools::parseJson(json, "EventFrom",            EventFrom);
    jstools::parseJson(json, "EventTo",              EventTo);

    {
        json11::Json::array ar;
        jstools::parseJson(json, "Materials", ar);
        Materials.resize(ar.size());
        for (size_t i = 0; i < ar.size(); i++) Materials[i].readFromJson(ar[i].object_items());
    }
    {
        json11::Json::array ar;
        jstools::parseJson(json, "RenamedVolumes", ar);
        RenamedVolumes.resize(ar.size());
        for (size_t i = 0; i < ar.size(); i++)
        {
            jstools::parseJson(ar[i], "GdmlName", RenamedVolumes[i].first);
            jstools::parseJson(ar[i], "Name",     RenamedVolumes[i].second);
        }
    }

    jstools::parseJson(json, "GDML",                 GDML);
    jstools::parseJson(json, "Receipt",              Receipt);

    jstools::parseJson(json, "GuiMode",              GuiMode);
#endif
}

void AParticleRunSettings::clear()
{
    OutputDirectory.clear();
    SaveConfig = false;
    FileNameSaveConfig = "Config_ParticleSim.json";

    Seed = 0;

    AsciiOutput    = true;
    AsciiPrecision = 6;

    SaveTrackingHistory = false;
    FileNameTrackingHistory = "TrackingData.dat";

    SaveDeposition = false;
    FileNameDeposition = "Deposition.dat";
    SaveDepositionVolumes.clear();
    SaveDepositionIncludeScintillators = true;

    SaveSettings.clear();
    InteractionLogger.clear();

    MonitorSettings.clear();

    CalorimeterSettings.clear();

    AnalyzerSettings.clear();

    EventFrom = 0;
    EventTo   = 0;

    Materials.clear();
    RenamedVolumes.clear();

    GDML = "";
    Receipt = "";

    GuiMode = false;
}

