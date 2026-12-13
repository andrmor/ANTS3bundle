#include "afileparticlegenerator.h"
#include "afilegeneratorsettings.h"
#include "aparticlesimsettings.h"
#include "aparticlerecord.h"
#include "aerrorhub.h"

#ifdef GEANT4
    #include "SessionManager.hh"  // needed for particle name -> geant4 particle definition, plan to move to separate class !!!***
#else
    #include <QStringList>
    #include <QFileInfo>
#endif

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <istream>
#include <iostream>
#include <algorithm>
#include <stdexcept>

namespace
{
    bool parseAsciiEventId(const std::string & header, int & eventId)
    {
        const std::string id = header.substr(1);
        try
        {
            size_t end = 0;
            eventId = std::stoi(id, &end);
            if (id.find_first_not_of(" \t\r\n\v\f", end) == std::string::npos) return true;
        }
        catch (const std::invalid_argument &) {}
        catch (const std::out_of_range &) {}

        AErrorHub::addError("Invalid ASCII event header: " + header);
        return false;
    }

    bool checkEventId(int eventId, int expected)
    {
        if (eventId == expected) return true;
        AErrorHub::addError("Non-sequential event ID: expected " + std::to_string(expected) +
                           ", found " + std::to_string(eventId));
        return false;
    }

    bool readBinaryEventId(std::istream & stream, int & eventId)
    {
        if (stream.read((char*)&eventId, sizeof(int))) return true;
        AErrorHub::addError("Incomplete binary event header");
        return false;
    }
}

AFileParticleGenerator::AFileParticleGenerator(AFileGeneratorSettings & settings) :
    Settings(settings) {}

AFileParticleGenerator::~AFileParticleGenerator()
{
    delete Engine; Engine = nullptr;
}

bool AFileParticleGenerator::init()
{
    releaseResources();

    switch (Settings.FileFormat)
    {
    case AFileGeneratorSettings::G4Binary:
        Engine = new AFilePGEngineG4antsBin(Settings);
        break;
    case AFileGeneratorSettings::G4Ascii:
        Engine = new AFilePGEngineG4antsTxt(Settings);
        break;
    default:
        AErrorHub::addError("Invalid file format");
        return false;
    }

    return Engine->doInit();
}

bool AFileParticleGenerator::checkFile(bool bExpanded)
{
    bool bNeedInspect = !Settings.isValidated() || bExpanded;
    if (bNeedInspect) Settings.clearStatistics();

    releaseResources();

    if (Settings.FileName.empty())
    {
        AErrorHub::addError("File name is not defined");
        return false;
    }

    determineFileFormat();
    if (AErrorHub::isError()) return false;

    switch (Settings.FileFormat)
    {
    case AFileGeneratorSettings::G4Binary:
        Engine = new AFilePGEngineG4antsBin(Settings);
        break;
    case AFileGeneratorSettings::G4Ascii:
        Engine = new AFilePGEngineG4antsTxt(Settings);
        break;
    default:
        AErrorHub::addError("Invalid file format");
        return false;
    }

    if (bNeedInspect)
    {
        bool bOK = Engine->inspect(bExpanded);
        if (!bOK)
        {
            Settings.FileFormat = AFileGeneratorSettings::Invalid;
            Settings.NumEvents = 0;
            return false;
        }

        if (bOK && Settings.ParticleStat.size() > 0)
        {
            std::sort(Settings.ParticleStat.begin(), Settings.ParticleStat.end(),
                      [](const AParticleInFileStatRecord & l, const AParticleInFileStatRecord & r)
                      {
                        return (l.Entries > r.Entries);
                      });
        }
    }

    return Engine->doInit();
}

void AFileParticleGenerator::determineFileFormat()
{
    if (AFilePGEngineG4antsBin::isFileG4AntsBin(Settings.FileName))
    {
        Settings.FileFormat = AFileGeneratorSettings::G4Binary;
        return;
    }
    if (AErrorHub::isError()) return;

    if (AFilePGEngineG4antsTxt::isFileG4AntsAscii(Settings.FileName))
    {
        Settings.FileFormat = AFileGeneratorSettings::G4Ascii;
        return;
    }
    if (AErrorHub::isError()) return;

    Settings.FileFormat = AFileGeneratorSettings::Invalid;
    AErrorHub::addError("Invalid format of the primary particle file " + Settings.FileName);
    return;
}

void AFileParticleGenerator::releaseResources()
{
    delete Engine; Engine = nullptr;
}

bool AFileParticleGenerator::generateEvent(std::function<void(const AParticleRecord&)> handler, int /*iEvent*/)
{
    if (!Engine)
    {
        AErrorHub::addError("Generator is not configured!");
        return false;
    }

    return Engine->doGenerateEvent(handler);
}

bool AFileParticleGenerator::setStartEvent(int startEvent)
{
    if (!Engine)
    {
        AErrorHub::addError("Generator is not configured!");
        return false;
    }
    if (Engine->doSetStartEvent(startEvent)) return true;

    if (!AErrorHub::isError())
        AErrorHub::addError("Cannot find start event " + std::to_string(startEvent) + " in particle input file");
    return false;
}

std::string AFileParticleGenerator::getPreview(int maxLines)
{
    if (Engine) return Engine->getPreview(maxLines);
    else return "";
}

bool AFileParticleGenerator::generateG4File(int eventBegin, int eventEnd, const std::string & FileName)
{
    if (Engine)
        return Engine->doGenerateG4File(eventBegin, eventEnd, FileName);

    AErrorHub::addError("Generator is not configured!");
    return false;
}

// ***************************************************************************

bool AFilePGEngine::inspect(bool bDetailedInspection)
{
    bool ok = doInspect(bDetailedInspection);
    if (!ok) return false;

#ifndef GEANT4
        Settings.FileLastModified = QFileInfo(Settings.FileName.data()).lastModified();
#endif

    return true;
}

// ***************************************************************************

AFilePGEngineG4antsTxt::~AFilePGEngineG4antsTxt()
{
    if (inStream) inStream->close();
    delete inStream; inStream = nullptr;
}

bool AFilePGEngineG4antsTxt::doInit()
{
    inStream = new std::ifstream(Settings.FileName);
    if (!inStream->is_open())
    {
        AErrorHub::addError("Cannot open file " + Settings.FileName);
        return false;
    }
    return true;
}

bool AFilePGEngineG4antsTxt::doInspect(bool bDetailedInspection)
{
    inStream = new std::ifstream(Settings.FileName);

    if (!inStream->is_open())
    {
        AErrorHub::addError("Cannot open file " + Settings.FileName);
        return false;
    }

    std::string str;
    std::vector<std::string> vec(100);
    bool bWasParticle = true;
    bool bWasMulty    = false;
    Settings.NumEvents = 0;
    while (!inStream->eof())
    {
        getline( *inStream, str );
        if (str.empty())
        {
            if (inStream->eof())
            {
                inStream->clear();  // will reuse the stream
                break;
            }

            AErrorHub::addError("Found empty line!");
            return false;
        }

        if (str[0] == '#')
        {
            //new event
            int eventId;
            if (!parseAsciiEventId(str, eventId) || !checkEventId(eventId, Settings.NumEvents)) return false;
            Settings.NumEvents++;
            if (bWasMulty)     Settings.statNumMultipleEvents++;
            if (!bWasParticle) Settings.statNumEmptyEventsInFile++;
            bWasMulty = false;
            bWasParticle = false;
            continue;
        }

        //pname en x y z i j k time
        vec.clear();
        size_t pos = 0;
        while ((pos = str.find(' ')) != std::string::npos)
        {
            vec.push_back(str.substr(0, pos));
            str.erase(0, pos + 1);
        }
        vec.push_back(str);
        //std::string sss; for (auto & s : vec) sss += " " + s; qDebug() << vec.size() << "->" << sss.data();

        if (vec.size() != 9)
        {
            AErrorHub::addError("Bad format of particle record!");
            return false;
        }
        const std::string & name = vec[0];
        double energy = std::atof(vec[1].data()); // gives 0 on string, but we cannot forbid 0
        if (energy < 0)
        {
            AErrorHub::addError("Bad format of particle record: found negative energy");
            return false;
        }

        if (bDetailedInspection)
        {
            bool bNotFound = true;
            for (AParticleInFileStatRecord & rec : Settings.ParticleStat)
            {
                if (rec.Name == name)
                {
                    rec.Entries++;
                    rec.Energy += energy;
                    bNotFound = false;
                    break;
                }
            }

            if (bNotFound) Settings.ParticleStat.push_back(AParticleInFileStatRecord(name, energy));
        }

        if (bWasParticle) bWasMulty = true;
        bWasParticle = true;
    }
    if (bWasMulty)     Settings.statNumMultipleEvents++;
    if (!bWasParticle) Settings.statNumEmptyEventsInFile++;

    return true;
}

//#include <QDebug>
bool AFilePGEngineG4antsTxt::doGenerateEvent(std::function<void (const AParticleRecord &)> handler)
{
    std::string str;
    while ( getline(*inStream, str) )
    {
        //qDebug() << str.data();
        if (str.empty())
        {
            if (inStream->eof()) return false;
            AErrorHub::addError("Found empty line!");
            return false;
        }

        if (str[0] == '#') return true; //new event

        std::string particleName;

        AParticleRecord p;
        std::stringstream ss(str);
        ss >> particleName
           >> p.energy
           >> p.r[0] >> p.r[1] >> p.r[2]
           >> p.v[0] >> p.v[1] >> p.v[2]
           >> p.time;

     #ifdef GEANT4
        p.particle = SessionManager::getInstance().findGeant4Particle(particleName);
        //qDebug() << name << p.particle;
     #else
        //kill [***] appearing in ion names !!!***
        //int iBracket = name.indexOf('[');
        //if (iBracket != -1) name = name.left(iBracket);
        p.particle = particleName;
     #endif

        handler(p);
    }

    if (inStream->eof()) return true;
    return false;
}

bool AFilePGEngineG4antsTxt::doSetStartEvent(int startEvent)
{
    if (!inStream) return false;

    inStream->clear();
    inStream->seekg(0);

    std::string str;

    while ( getline(*inStream, str) )
    {
        if (!str.empty() && str[0] == '#') //new event
        {
            int iEvent;
            if (!parseAsciiEventId(str, iEvent)) return false;
            if (iEvent == startEvent)
                return true;
        }
    }
    return false;
}

bool AFilePGEngineG4antsTxt::doGenerateG4File(int eventBegin, int eventEnd, const std::string & FileName)
{
    inStream->clear();
    inStream->seekg(0);

    std::ofstream outStream;
    outStream.open(FileName);
    if (!outStream.is_open())
    {
        AErrorHub::addError("Cannot open file to export primaries for G4ants sim");
        return false;
    }

    int currentEvent = -1;
    int eventsToDo = eventEnd - eventBegin;
    bool bSkippingEvents = (eventBegin != 0);
    std::string str;
    while ( getline(*inStream, str) )
    {
        if (str.empty())
        {
            AErrorHub::addError("Found empty line!");
            return false;
        }

        if (str[0] == '#')
        {
            if (eventsToDo == 0) return true;
            currentEvent++;
            int eventId;
            if (!parseAsciiEventId(str, eventId) || !checkEventId(eventId, currentEvent)) return false;

            if (currentEvent == eventBegin) bSkippingEvents = false;

            if (!bSkippingEvents) eventsToDo--;
        }

        if (!bSkippingEvents) outStream << str << '\n';
    }

    outStream.close();

    if (eventsToDo == 0) return true;

    AErrorHub::addError("Unexpected end of file");
    return false;
}

std::string AFilePGEngineG4antsTxt::getPreview(int maxLines)
{
    std::ifstream tmpStream(Settings.FileName);
    if (!tmpStream.is_open()) return "Cannot open file " + Settings.FileName;

    int iCounter = maxLines;
    std::string txt, str;
    while (!tmpStream.eof() && iCounter > 0)
    {
        getline(tmpStream, str);
        txt += str + '\n';
        iCounter--;
    }

    if (maxLines > 0 && iCounter == 0) txt += "...";
    return txt;
}

bool AFilePGEngineG4antsTxt::isFileG4AntsAscii(const std::string & FileName)
{
    std::ifstream inT(FileName);
    if (!inT.is_open())
    {
        AErrorHub::addError("Cannot open file " + FileName);
        return false;
    }

    std::string str;
    getline(inT, str);
    inT.close();
    if (str.size() > 1 && str[0] == '#')
    {
        str.erase(0, 1);
        int iEvent = -1;
        iEvent = std::atoi(str.data());
        if (iEvent == 0) return true;
    }
    return false;
}

AFilePGEngineG4antsBin::~AFilePGEngineG4antsBin()
{
    if (inStream) inStream->close();
    delete inStream; inStream = nullptr;
}

bool AFilePGEngineG4antsBin::doInit()
{
    inStream = new std::ifstream(Settings.FileName, std::ios::in | std::ios::binary);
    if (!inStream->is_open()) //paranoic
    {
        AErrorHub::addError("Cannot open file " + Settings.FileName);
        return false;
    }
    inStream->clear();
    return true;
}

bool AFilePGEngineG4antsBin::doInspect(bool bDetailedInspection)
{
    inStream = new std::ifstream(Settings.FileName, std::ios::in | std::ios::binary);

    if (!inStream->is_open()) //paranoic
    {
        AErrorHub::addError("Cannot open file " + Settings.FileName);
        return false;
    }

        //qDebug() << "Inspecting G4ants-generated bin file:" << FileName;
        bool bWasParticle = true;
        bool bWasMulty    = false;
        std::string ParticleName;
        double energy, time;
        double PosDir[6];
        char h;
        int eventId;
        Settings.NumEvents = 0;
        while (inStream->get(h))
        {
            if (h == char(0xEE)) //new event
            {
                if (!readBinaryEventId(*inStream, eventId) || !checkEventId(eventId, Settings.NumEvents)) return false;
                Settings.NumEvents++;
                if (bWasMulty)     Settings.statNumMultipleEvents++;
                if (!bWasParticle) Settings.statNumEmptyEventsInFile++;
                bWasMulty = false;
                bWasParticle = false;
            }
            else if (h == char(0xFF))
            {
                //data line
                ParticleName.clear();
                bool bCopyToName = true;
                while (*inStream >> h)
                {
                    if (h == (char)0x00) break;
                    if (bCopyToName)
                    {
                        if (h == '[') bCopyToName = false;
                        else ParticleName += h;
                    }
                }

                inStream->read((char*)&energy,       sizeof(double));
                inStream->read((char*)&PosDir,     6*sizeof(double));
                inStream->read((char*)&time,         sizeof(double));
                if (inStream->fail())
                {
                    AErrorHub::addError("Unexpected format of a line in the binary file with the input particles");
                    return false;
                }

                if (bDetailedInspection)
                {
                    bool bNotFound = true;
                    for (AParticleInFileStatRecord & rec : Settings.ParticleStat)
                    {
                        if (rec.Name == ParticleName)
                        {
                            rec.Entries++;
                            rec.Energy += energy;
                            bNotFound = false;
                            break;
                        }
                    }

                    if (bNotFound)
                        Settings.ParticleStat.push_back(AParticleInFileStatRecord(ParticleName, energy));
                }

                if (bWasParticle) bWasMulty = true;
                bWasParticle = true;
            }
            else
            {
                AErrorHub::addError("Format error in binary file!");
                return false;
            }
        }
        if (!inStream->eof())
        {
            AErrorHub::addError("Format error in binary file!");
            return false;
        }
        if (bWasMulty)     Settings.statNumMultipleEvents++;
        if (!bWasParticle) Settings.statNumEmptyEventsInFile++;

    inStream->clear();
    return true;
}

bool AFilePGEngineG4antsBin::doGenerateEvent(std::function<void(const AParticleRecord&)> handler)
{
    char h;
    int eventId;
    std::string pn;
    while (inStream->get(h))
    {
        if (h == (char)0xEE)
        {
            //next event starts here!
            return readBinaryEventId(*inStream, eventId);
        }
        else if (h == (char)0xFF)
        {
            //data line
            pn.clear();
            while (*inStream >> h)
            {
                if (h == (char)0x00) break;
                pn += h;
            }

            AParticleRecord p;
        #ifdef GEANT4
            p.particle = SessionManager::getInstance().findGeant4Particle(pn);
        #else
            // !!!*** remove part after '['
            p.particle = pn;
        #endif
            inStream->read((char*)&p.energy,   sizeof(double));
            inStream->read((char*)&p.r,      3*sizeof(double));
            inStream->read((char*)&p.v,      3*sizeof(double));
            inStream->read((char*)&p.time,     sizeof(double));
            if (inStream->fail())
            {
                AErrorHub::addError("Unexpected format of a line in the binary file with the input particles");
                return false;
            }

            handler(p);
        }
        else
        {
            AErrorHub::addError("Unexpected format of a line in the binary file with the input particles");
            return false;
        }
    }

    if (inStream->eof()) return true;
    return false;
}

bool AFilePGEngineG4antsBin::doSetStartEvent(int startEvent)
{
    if (!inStream) return false;

    inStream->clear();
    inStream->seekg(0);

    char h;
    int eventId;
    double buf[8];
    while (inStream->get(h))
    {
        if (h == (char)0xEE)
        {
            //next event starts here
            if (!readBinaryEventId(*inStream, eventId)) return false;
            //qDebug() << "Event Id in seaching for" << startEvent << " found:" << eventId;
            if (eventId == startEvent)
                return true;
        }
        else if (h == (char)0xFF)
        {
            //data line
            while (*inStream >> h)
            {
                if (h == (char)0x00) break;
            }
            inStream->read((char*)buf, 8*sizeof(double));
        }
        else
        {
            AErrorHub::addError("Unexpected format of a line in the binary file with the input particles");
            return false;
        }
    }
    return false;
}

bool AFilePGEngineG4antsBin::doGenerateG4File(int eventBegin, int eventEnd, const std::string & FileName)
{
    std::ofstream  outStream;
    outStream.open(FileName, std::ios::out | std::ios::binary);
    if (!outStream.is_open())
    {
        AErrorHub::addError("Cannot open file to export primaries for G4ants sim");
        return false;
    }

    int currentEvent = -1;
    int eventsToDo = eventEnd - eventBegin;
    bool bSkippingEvents = (eventBegin != 0);
    int eventId;
    std::string pn;
    double energy, time;
    double posDir[6];
    char ch;
    inStream->clear();
    inStream->seekg(0);
    while (inStream->get(ch))
    {
        if (inStream->eof())
        {
            if (eventsToDo == 0) return true;
            else
            {
                AErrorHub::addError("Unexpected end of file");
                return false;
            }
        }
        if (inStream->fail())
        {
            AErrorHub::addError("Unexpected error during reading of a header char in the G4ants binary file");
            return false;
        }

        if (ch == (char)0xEE)
        {
            if (eventsToDo == 0) return true;
            if (!readBinaryEventId(*inStream, eventId)) return false;
            currentEvent++;
            if (!checkEventId(eventId, currentEvent)) return false;

            if (bSkippingEvents && currentEvent == eventBegin) bSkippingEvents = false;

            if (!bSkippingEvents)
            {
                outStream << ch;
                outStream.write((char*)&eventId, sizeof(int));
                eventsToDo--;
            }

            continue;
        }
        else if (ch == (char)0xFF)
        {
            //data line
            pn.clear();
            while (*inStream >> ch)
            {
                if (ch == (char)0x00) break;
                pn += ch;
            }
            //qDebug() << pn.data();
            inStream->read((char*)&energy,   sizeof(double));
            inStream->read((char*)&posDir, 6*sizeof(double));
            inStream->read((char*)&time,     sizeof(double));
            if (inStream->fail())
            {
                AErrorHub::addError("Unexpected format of a line in the G4ants binary file");
                return false;
            }
            if (!bSkippingEvents)
            {
                outStream << (char)0xFF;
                outStream << pn << (char)0x00;
                outStream.write((char*)&energy,  sizeof(double));
                outStream.write((char*)posDir, 6*sizeof(double));
                outStream.write((char*)&time,    sizeof(double));
            }
        }
        else
        {
            AErrorHub::addError("Unexpected format of a header char in the binary file with the input particles");
            return false;
        }
    }

    if (eventsToDo == 0) return true;

    AErrorHub::addError("Unexpected end of file");
    return false;
}

std::string AFilePGEngineG4antsBin::getPreview(int maxLines)
{
    std::ifstream inB(Settings.FileName, std::ios::in | std::ios::binary);
    if (!inB.is_open()) return "Cannot open file " + Settings.FileName;

    int iCounter = maxLines;
    std::string txt;
    char h;
    int eventId;
    while (inB.get(h) && iCounter > 0)
    {
        if (h == (char)0xEE)
        {
            inB.read((char*)&eventId, sizeof(int));
            txt += "EE -> " + std::to_string(eventId)+ '\n';
        }
        else if (h == (char)0xFF)
        {
            std::string pn;
            while (inB >> h)
            {
                if (h == (char)0x00) break;
                pn += h;
            }
            double buf[8];
            inB.read((char*)buf, 8*sizeof(double));
            if (inB.fail())
                txt += "Unexpected format of a line in the binary file with the input particles";
            else
            {
                std::string s = pn;
                for (int i = 0; i < 8; i++)
                    s += " " + std::to_string(buf[i]);
                txt += "FF -> " + s + '\n';
            }
        }
        else
        {
            txt += "Unexpected format of a line in the binary file with the input particles";
            break;
        }
        iCounter--;
    }

    if (maxLines > 0 && iCounter == 0) txt += "...";
    return txt;
}

bool AFilePGEngineG4antsBin::isFileG4AntsBin(const std::string & FileName)
{
    std::ifstream inB(FileName, std::ios::in | std::ios::binary);
    if (!inB.is_open())
    {
        AErrorHub::addError("Cannot open file " + FileName);
        return false;
    }
    char ch;
    inB.get(ch);
    if (ch == (char)0xEE)
    {
        int iEvent = -1;
        inB.read((char*)&iEvent, sizeof(int));
        if (iEvent == 0) return true;
    }
    return false;
}

AParticleInFileStatRecord::AParticleInFileStatRecord(const std::string & name, double energy)
    : Name(name), Entries(1), Energy(energy) {}
