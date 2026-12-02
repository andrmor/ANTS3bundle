#include "aerrorhub.h"

AErrorHub &AErrorHub::getInstance()
{
    static AErrorHub instance;
    return instance;
}

void AErrorHub::clear()
{
    getInstance().Error.clear();
    getInstance().Warning.clear();
}

void AErrorHub::addError(const std::string & ErrorLine)
{
    if (ErrorLine.empty()) return;

    std::string & err = getInstance().Error;
    if (!err.empty()) err += '\n';

    err += ErrorLine;
}

void AErrorHub::addWarning(const std::string & WarningLine)
{
    if (WarningLine.empty()) return;

    std::string & warning = getInstance().Warning;
    if (!warning.empty()) warning += '\n';

    warning += WarningLine;
}

#ifdef QT
void AErrorHub::addQError(const QString & ErrorLine)
{
    AErrorHub::addError(std::string(ErrorLine.toLatin1().data()));
}

void AErrorHub::addQWarning(const QString & WarningLine)
{
    AErrorHub::addWarning(std::string(WarningLine.toUtf8().constData()));
}
#endif

bool AErrorHub::isError()
{
    return !getInstance().Error.empty();
}

bool AErrorHub::isWarning()
{
    return !getInstance().Warning.empty();
}

const std::string &AErrorHub::getError()
{
    return getInstance().Error;
}

const std::string &AErrorHub::getWarning()
{
    return getInstance().Warning;
}

#ifdef QT
QString AErrorHub::getQError()
{
    return QString(getInstance().Error.data());
}

QString AErrorHub::getQWarning()
{
    return QString::fromUtf8(getInstance().Warning.c_str());
}
#endif
