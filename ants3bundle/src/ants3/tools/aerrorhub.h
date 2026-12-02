#ifndef AERRORHUB_H
#define AERRORHUB_H

#include <string>

#ifdef QT
    #include <QString>
#endif
class AErrorHub
{
public:
    static void clear(); // clears errors and warnings

    static void addError(const std::string & ErrorLine);
    static void addWarning(const std::string & WarningLine);
#ifdef QT
    static void addQError(const QString & ErrorLine);
    static void addQWarning(const QString & WarningLine);
#endif

    static bool isError();
    static bool isWarning();

    static const std::string & getError();
    static const std::string & getWarning();
 #ifdef QT
    static QString getQError();
    static QString getQWarning();
#endif

private:
    AErrorHub(){}
    ~AErrorHub(){}

    static AErrorHub & getInstance();

    AErrorHub(const AErrorHub&)            = delete;
    AErrorHub(AErrorHub&&)                 = delete;
    AErrorHub& operator=(const AErrorHub&) = delete;
    AErrorHub& operator=(AErrorHub&&)      = delete;

    std::string Error;
    std::string Warning;
};

#endif // AERRORHUB_H
