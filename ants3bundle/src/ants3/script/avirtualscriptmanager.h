#ifndef AVIRTUALSCRIPTMANAGER_H
#define AVIRTUALSCRIPTMANAGER_H

#include "escriptlanguage.h"
#include "aconfig.h"

#include <QObject>
#include <QString>
#include <QVariant>

class AScriptInterface;

class AVirtualScriptManager : public QObject
{
    Q_OBJECT

public:
    AVirtualScriptManager(QObject * parent) : QObject(parent) {}

    virtual void registerInterface(AScriptInterface * interface, QString name) = 0;
    virtual const std::vector<AScriptInterface*> & getInterfaces() const = 0;

    virtual QString evaluate(const QString & script) = 0;
    virtual void abort() = 0;  // to abort script use AJScriptHub::abort(message)

    virtual bool isRunning() const = 0;
    bool         isAborted() const {return bAborted;}
    bool         isEvalFinished() const {return bFinished;}

    virtual QVariant getResult() = 0;

    virtual bool isError() const = 0;
    virtual QString getErrorDescription() const = 0;
    virtual int  getErrorLineNumber() = 0; //-1 if no errors

    virtual void collectGarbage() = 0;

    static void addQVariantToString(const QVariant & var, QString & string, EScriptLanguage lang, bool bAddQuotation = false);

    void        doBeforeScriptEval();
    void        doAfterScriptEval(EScriptLanguage lang);

    QString     checkModuleOverrideAttempt(const QString & script, bool isPython);


    //for minimizer
    QString          MiniFunctionName;
    int              MiniNumVariables  = 0;
    double           MiniBestResult    = 1e30;

    AConfig::ERecovery ConfigRecovery = AConfig::ERecovery::NotNeeded;
    bool bFinished = true;
    bool bAborted  = false;
};

#endif // AVIRTUALSCRIPTMANAGER_H
