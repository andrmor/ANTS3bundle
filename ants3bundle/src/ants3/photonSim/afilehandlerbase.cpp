#include "afilehandlerbase.h"
#include "aerrorhub.h"
#include "adataiobase.h"
#include "ajsontools.h"

#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <QDebug>

#include <fstream>
#include <limits>

AFileHandlerBase::AFileHandlerBase(AFileSettingsBase & settings) : BaseSettings(settings) {}

AFileHandlerBase::~AFileHandlerBase()
{
    clearResources();
}

void AFileHandlerBase::determineFormat()
{
    QFile TextFile(BaseSettings.FileName);
    if (!TextFile.open(QIODevice::ReadOnly | QFile::Text))
    {
        BaseSettings.FileFormat = AFileSettingsBase::Invalid;
        return;
    }
    QTextStream TextStream(&TextFile);

    QString Line = TextStream.readLine();
    if (Line.startsWith('#'))
    {
        Line.remove(0, 1);
        bool ok;
        Line.toInt(&ok);
        if (ok)
        {
            BaseSettings.FileFormat = AFileSettingsBase::Ascii;
            return;
        }
    }

    std::ifstream inStream(BaseSettings.FileName.toLatin1().data(), std::ios::in | std::ios::binary);
    if (!inStream.is_open())
    {
        BaseSettings.FileFormat = AFileSettingsBase::Invalid;
        return;
    }
    char header = 0x00;
    inStream >> header;
    if (inStream.good() && header == (char)0xEE)
    {
        BaseSettings.FileFormat = AFileSettingsBase::Binary;
        return;
    }

    BaseSettings.FileFormat = AFileSettingsBase::Undefined;
}

bool AFileHandlerBase::checkFile()
{
    AErrorHub::clear();
    BaseSettings.NumEvents = 0;
    BaseSettings.LastModified = QDateTime();

    if (!init(0)) return false;

    int count = 1;
    while (gotoEvent(count))
    {
        if (count == std::numeric_limits<int>::max())
        {
            AErrorHub::addError("Too many events in input file");
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            return false;
        }
        ++count;
    }

    if (!bFileEndReachedInGoto)
    {
        BaseSettings.FileFormat = AFileSettingsBase::Invalid;
        return false;
    }

    AErrorHub::clear();
    BaseSettings.NumEvents = count;
    BaseSettings.LastModified = QFileInfo(BaseSettings.FileName).lastModified();
    return true;
}

bool AFileHandlerBase::collectStatistics()
{
    AErrorHub::clear();
    clearStatistics();
    BaseSettings.NumEvents = 0;
    BaseSettings.LastModified = QDateTime();

    if (!init(0)) return false;

    int count = 0;
    while (true)
    {
        fillStatisticsForCurrentEvent();
        const bool next = hasNextEventHeader();
        if (!finishEvent(next))
        {
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            return false;
        }
        ++count;
        if (!next) break;
        if (count == std::numeric_limits<int>::max())
        {
            AErrorHub::addError("Too many events in input file");
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            return false;
        }
    }

    BaseSettings.NumEvents = count;
    BaseSettings.LastModified = QFileInfo(BaseSettings.FileName).lastModified();
    return true;
}

bool AFileHandlerBase::init(int expectedFirstEvent)
{
    clearResources();

    if (BaseSettings.FileName.isEmpty())
    {
        AErrorHub::addQError("File name is empty!");
        BaseSettings.FileFormat = AFileSettingsBase::Undefined;
        return false;
    }

    if (!BaseSettings.isValidated())
    {
        determineFormat();

        if (BaseSettings.FileFormat == AFileSettingsBase::Invalid)
        {
            AErrorHub::addQError("Cannot open file: " + BaseSettings.FileName);
            return false;
        }
        if (BaseSettings.FileFormat == AFileSettingsBase::Undefined)
        {
            AErrorHub::addError("Invalid format of the file!");
            return false;
        }
    }

    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        inStream = new std::ifstream(BaseSettings.FileName.toLatin1().data(), std::ios::in | std::ios::binary);

        if (!inStream->is_open())
        {
            BaseSettings.FileFormat = AFileSettingsBase::Undefined;
            AErrorHub::addQError( QString("Cannot open %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }

        char header;
        if (!inStream->get(header) || header != (char)0xEE)
        {
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            AErrorHub::addQError( QString("Bad format of binary %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }
    }
    else
    {
        inTextFile = new QFile(BaseSettings.FileName);
        if (!inTextFile->open(QIODevice::ReadOnly | QFile::Text))
        {
            BaseSettings.FileFormat = AFileSettingsBase::Undefined;
            AErrorHub::addQError( QString("Cannot open %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }
        inTextStream = new QTextStream(inTextFile);

        LineText = inTextStream->readLine();
        if (!LineText.startsWith('#'))
        {
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            AErrorHub::addQError( QString("Bad format of ascii %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }
    }
    if (!processEventHeader()) return false;
    if (expectedFirstEvent >= 0 && CurrentEvent != expectedFirstEvent)
    {
        AErrorHub::addQError(QString("Expected first %1 event %2, found %3")
                            .arg(FileType).arg(expectedFirstEvent).arg(CurrentEvent));
        BaseSettings.FileFormat = AFileSettingsBase::Invalid;
        return false;
    }
    return true;
}

bool AFileHandlerBase::isInitialized() const
{
    if (!BaseSettings.isValidated()) return false;

    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        if (!inStream) return false;
        return inStream->is_open();
    }
    else
    {
        if (!inTextFile || !inTextStream) return false;
        return true;
    }
}

bool AFileHandlerBase::gotoEvent(int iEvent)
{
    bFileEndReachedInGoto = false;

    if (CurrentEvent == iEvent && !ReadingEvent) return true;

    if (CurrentEvent >= iEvent)
    {
        if (!init()) return false;
        if (CurrentEvent == iEvent) return true;
    }

    // iEvent is larger than CurrentEvent
    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        //AErrorHub::addError("Binary format not yet implemented"); return false;
        while (true)
        {
            acknowledgeNextEvent();
            dummyReadBinaryDataUntilNewEvent();
            if (AErrorHub::isError()) return false;
            if (atEnd()) break;

            if (!readConsecutiveEventHeader()) return false;
            if (CurrentEvent == iEvent) return true;
        }
    }
    else
    {
        do
        {
            LineText = inTextStream->readLine();
            if (!LineText.startsWith('#')) continue;
            if (!readConsecutiveEventHeader()) return false;
            if (CurrentEvent == iEvent) return true;
        }
        while (!inTextStream->atEnd());
    }

    bFileEndReachedInGoto = true;
    AErrorHub::addError("Cannot reach requested event number in the file");
    return false;
}

bool AFileHandlerBase::atEnd() const
{
    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
        return inStream->eof();
    else if (BaseSettings.FileFormat == AFileSettingsBase::Ascii)
        return inTextStream->atEnd();
    return true;
}

bool AFileHandlerBase::readNextRecordSameEvent(ADataIOBase & record)
{
    if (EventEndReached) return false;

    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        char header;
        if (!inStream->get(header))
        {
            if (inStream->eof() && !inStream->bad())
                EventEndReached = true;
            else
                AErrorHub::addError("Error reading input stream");
            return false;
        }

        if (header == (char)0xFF)
        {
            ReadingEvent = true;
            return record.readBinary(*inStream);
        }
        if (header == (char)0xEE)
        {
            EventEndReached = true;
            return false;
        }
        AErrorHub::addError("Unexpected format of a line in the binary file with the deposition data");
        return false;
    }
    else
    {
        if (inTextStream->atEnd())
        {
            EventEndReached = true;
            return false;
        }

        do
        {
            LineText = inTextStream->readLine();
            if (inTextStream->atEnd() && LineText.isEmpty()) // empty line at the end of the file
            {
                EventEndReached = true;
                return false;
            }
        }
        while (LineText.isEmpty());

        if (LineText.startsWith('#'))
        {
            EventEndReached = true;
            return false;
        }
        else ReadingEvent = true;

        return record.readAscii(LineText);
    }
}

bool AFileHandlerBase::hasNextEventHeader() const
{
    if (!EventEndReached) return false;
    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
        return !inStream->eof();
    return LineText.startsWith('#');
}

bool AFileHandlerBase::readConsecutiveEventHeader()
{
    const int previous = CurrentEvent;
    if (!processEventHeader()) return false;
    if (previous == std::numeric_limits<int>::max() || CurrentEvent != previous + 1)
    {
        AErrorHub::addQError(QString("Non-consecutive %1 event numbers: %2 followed by %3")
                            .arg(FileType).arg(previous).arg(CurrentEvent));
        return false;
    }
    return true;
}

bool AFileHandlerBase::finishEvent(bool expectNext)
{
    if (AErrorHub::isError()) return false;
    if (!EventEndReached)
    {
        AErrorHub::addQError(QString("Incomplete %1 event %2").arg(FileType).arg(CurrentEvent));
        return false;
    }

    const bool next = hasNextEventHeader();
    if (expectNext != next)
    {
        AErrorHub::addQError(QString("%1 in %2 file after event %3")
                            .arg(expectNext ? "Premature end of input" : "Unexpected extra event")
                            .arg(FileType).arg(CurrentEvent));
        return false;
    }
    return !next || readConsecutiveEventHeader();
}

bool AFileHandlerBase::copyToFileBuffered(int fromEvent, int toEvent, const QString & fileName, ADataIOBase & buffer)
{
    if (fromEvent < 0 || toEvent <= fromEvent || toEvent > BaseSettings.NumEvents)
    {
        AErrorHub::addError("Invalid input event range");
        return false;
    }
    if (!gotoEvent(fromEvent)) return false;

    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        std::ofstream OutStream(fileName.toLatin1().data(), std::ios::out | std::ios::binary);
        if (!OutStream.is_open())
        {
            AErrorHub::addQError(QString("Cannot open binary %1 output file: %2").arg(FileType, fileName));
            return false;
        }

        for (int event = fromEvent; event < toEvent; ++event)
        {
            OutStream << char(0xEE);
            OutStream.write((char*)&CurrentEvent, sizeof(int));
            while (readNextRecordSameEvent(buffer))
                buffer.writeBinary(OutStream);
            if (!finishEvent(event + 1 < BaseSettings.NumEvents)) return false;
        }
        OutStream.close();
        if (OutStream.fail())
        {
            AErrorHub::addQError("Cannot write input partition: " + fileName);
            return false;
        }
    }
    else
    {
        QFile OutFile(fileName);
        if (!OutFile.open(QIODevice::WriteOnly | QFile::Text))
        {
            AErrorHub::addQError(QString("Cannot open %1 output file: %2").arg(FileType, fileName));
            return false;
        }
        QTextStream OutStream(&OutFile);

        for (int event = fromEvent; event < toEvent; ++event)
        {
            OutStream << '#' << CurrentEvent << '\n';
            while (readNextRecordSameEvent(buffer))
                buffer.writeAscii(OutStream);
            if (!finishEvent(event + 1 < BaseSettings.NumEvents)) return false;
        }
        OutStream.flush();
        if (OutStream.status() != QTextStream::Ok || !OutFile.flush())
        {
            AErrorHub::addQError("Cannot write input partition: " + fileName);
            return false;
        }
    }

    return true;
}

QString AFileHandlerBase::preview(ADataIOBase & buffer, int numLines)
{
    if (!init()) return AErrorHub::getQError();

    QString text;
    while (numLines > 0)
    {
        text += "#" + QString::number(CurrentEvent) + "\n";
        if (--numLines == 0) break;

        while (readNextRecordSameEvent(buffer))
        {
            buffer.print(text);
            if (--numLines == 0) return text;
        }

        const bool next = hasNextEventHeader();
        if (!finishEvent(next)) return AErrorHub::getQError();
        if (!next) break;
    }
    return text;
}

void AFileHandlerBase::dummyReadBinaryDataUntilNewEvent()
{
    AErrorHub::addQError("Not yet implemented 'dummyReadBinaryDataUntilNewEvent()' for sub-class of AFileHandlerBase");
}

void AFileHandlerBase::clearResources()
{
    delete inStream;     inStream     = nullptr;

    delete inTextStream; inTextStream = nullptr;

    if (inTextFile) inTextFile->close();
    delete inTextFile;   inTextFile   = nullptr;

    CurrentEvent    = -1;
    EventEndReached = false;
    ReadingEvent    = false;
}

bool AFileHandlerBase::processEventHeader()
{
    if (BaseSettings.FileFormat == AFileSettingsBase::Binary)
    {
        inStream->read((char*)&CurrentEvent, sizeof(int));
        if (inStream->fail())
        {
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            AErrorHub::addQError( QString("Bad format of binary %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }
    }
    else
    {
        LineText.remove(0, 1);
        bool ok;
        CurrentEvent = LineText.toInt(&ok);
        if (!ok)
        {
            BaseSettings.FileFormat = AFileSettingsBase::Invalid;
            AErrorHub::addQError( QString("Bad format of ascii %0 input file: %1").arg(FileType, BaseSettings.FileName) );
            return false;
        }
    }

    if (CurrentEvent < 0)
    {
        AErrorHub::addQError(QString("Negative %1 event number: %2").arg(FileType).arg(CurrentEvent));
        BaseSettings.FileFormat = AFileSettingsBase::Invalid;
        return false;
    }
    ReadingEvent = false;
    EventEndReached = false;
    return true;
}
