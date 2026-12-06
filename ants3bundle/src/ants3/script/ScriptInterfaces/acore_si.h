#ifndef ACORESCRIPTINTERFACE_H
#define ACORESCRIPTINTERFACE_H

#include "ascriptinterface.h"

#include <QVariant>
#include <QSet>
#include <QString>
#include <QJSValue>

#include <vector>

class CurveFit;
class AScriptMessenger;
class QFile;
class QTextStream;
class QJsonObject;

class ACore_SI : public AScriptInterface
{
    Q_OBJECT

public:
    ACore_SI();
//  ACore_SI(const ACore_SI& other);

    AScriptInterface * cloneBase() const override {return new ACore_SI();}

    bool beforeRun() override;

public slots:
    // Internal tests
    //QVariant test(QVariant in);
    //double testVFormula(QString formula, QVariantList varNames, QVariantList varValues);
    //QString testComposition(QString comp);
    //int fun(int i, int j, int k);
    //int fun(int i);
    //void fun0();
    //void fun1(int i);
    //void fun2(int i, double d);
    //void test();

    void         abort(QString message);

    // Output
    void         print(QVariant message);
    //void         print(QVariant m1, QVariant m2, QVariant m3=QVariant(), QVariant m4=QVariant(), QVariant m5=QVariant(), QVariant m6=QVariant(), QVariant m7=QVariant(), QVariant m8=QVariant(), QVariant m9=QVariant(), QVariant m10=QVariant());
    void         print(QVariant m1,  QVariant m2, QVariant m3 = QVariant(), QVariant m4 = QVariant(), QVariant m5 = QVariant(), QVariant m6 = QVariant(), QVariant m7 = QVariant(), QVariant m8  = QVariant(), QVariant m9  = QVariant(), QVariant m10 = QVariant(),
                       QVariant m11 = QVariant(), QVariant m12 = QVariant(), QVariant m13 = QVariant(), QVariant m14 = QVariant(), QVariant m15 = QVariant(), QVariant m16 = QVariant(), QVariant m17 = QVariant(), QVariant m18 = QVariant(), QVariant m19 = QVariant(), QVariant m20 = QVariant());
    void         printHtml(QString text);
    void         flushPrintPipeline();
    void         clearOutput();

    // Time
    void         sleep(int ms);
    double       getTimeMarkMilliseconds();
    QString      getDateTimeStamp();

    // Basic io
    void         createDir(QString path);
    bool         isDirExist(QString path);
    void         createFile(QString fileName, bool abortIfExists = true);
    void         deleteFile(QString fileName);
    bool         isFileExist(QString fileName);

    void         setCurrentDir(QString path);
    QString      getCurrentDir();

    QVariantList getDirectories(QString dir, QString dirNamePattern = "*");
    QVariantList getFiles(QString dir, QString fileNamePattern = "*");
    QVariantList setNewFileFinder(QString dir, QString fileNamePattern);
    QVariantList getNewFiles();

    // Text
    void         saveText(QString text, QString fileName);
    void         appendText(QString text, QString fileName);
    QString      loadText(QString fileName);
    QString      loadText(QString fileName, int numLines);
    void         textReader_configure(QString fileName);
    QString      textReader_nextLine();
    bool         textReader_atEnd();
    void         textWriter_configure(QString fileName);
    void         textWriter_write(QString text);
    void         textWriter_writeLine(QString text);
    void         textWriter_flush();

    // Ascii array
    void         saveArray(QVariantList array, QString fileName, bool append = false);
    QVariantList loadNumericArray(QString fileName);
    QVariantList loadArray(QString fileName, QVariantList format);
    QVariantList loadArray(QString fileName, QVariantList format, int fromLine, int untilLine);

    // Binary array
    void         saveBinaryArray(QVariantList array, QString fileName, QVariantList format, bool append = false);
    QVariantList loadArrayBinary(const QString & fileName, const QVariantList & format);

    // 3D arrays
    void         save3DArray(QVariantList array, QString fileName, QString topLevelSeparator, QVariantList topLevelLabels = QVariantList(),  bool append = false);
    QVariantList load3DArray(QString fileName, QString topSeparator, QVariantList format,
                             bool skipEmpty = false, bool allowIncomplete = false, int recordsFrom = 0, int recordsUntil = 2147483647);

    QVariantList load3DBinaryArray(QString fileName, int dataIdChar, QVariantList dataFormat, int separatorIdChar, QVariantList separatorFormat, int recordsFrom = 0, int recordsUntil = 1e6, bool skipEmpty = false);
    void         save3DBinaryArray(QVariantList data, QString fileName, int dataIdChar, QVariantList dataFormat, int separatorIdChar, bool append = false);
    void         save3DBinaryArray(QVariantList data, QString fileName, int dataIdChar, QVariantList dataFormat, int separatorIdChar, QVariantList topLevelLabels, QVariantList separatorFormat, bool append = false);

    // Object
    void        saveObject(QVariantMap Object, QString FileName);
    QVariantMap loadObject(QString fileName);

    // Script books (only when the script is started from the script window)
    QVariantList getBookNames();
    QVariantList getTabNames(QString bookName = "");
    QString      getTabScript(QString tabName, QString bookName = "");

//    QVariant loadArrayFromWeb(QString url, int msTimeout = 3000);

    //misc
    QString str(double value, int precision);
    QString toStr(QVariant var);
    double  arraySum(QVariantList array);
    QVariantList arrayColumn(QVariantList array, int columnIndex);
    QVariantList arrayMultiply(QVariantList array, double factor, int columnIndex = 0);
    QString getExamplesDir();
    void    processEvents();
    void    reportProgress(int percents);

    void requestGuiUpdate();

    void startExternalProcess(QString command, QVariant arguments);
    QString startExternalProcessAndWait(QString command, QVariant arguments, int maxWaitMilliseconds);

private:
    enum EArrayFormat {StringFormat, IntFormat, UI32Format, DoubleFormat, FloatFormat, CharFormat, SkipFormat};

    //file finder
    QSet<QString>   Finder_FileNames;
    QString         Finder_Dir;
    QString         Finder_NamePattern = "*.*";

    QFile       * TextReaderFile   = nullptr;
    QTextStream * TextReaderStream = nullptr;

    QFile       * TextWriterFile   = nullptr;
    QTextStream * TextWriterStream = nullptr;

    AScriptMessenger * Messenger = nullptr;

    void readFormattedLine(const QStringList &fields, const std::vector<EArrayFormat> &FormatSelector, QVariantList &el);
    bool readFormat(const QVariantList & format, std::vector<EArrayFormat> & FormatSelector, bool AllowSkip = true, bool AllowEmptyFormatArray = false);
    bool readFormattedBinaryLine(std::ifstream &inStream, const std::vector<EArrayFormat> &FormatSelector, QVariantList &el);
    bool writeFormattedBinaryLine(std::ofstream &outStream, const std::vector<EArrayFormat> &FormatSelector, QVariantList &el, QString &err);

    bool getBooksSnapshot(QJsonObject & snapshot);                                 // aborts if not available
    int  findBookIndex(const QJsonObject & snapshot, const QString & bookName);    // -1 after abort; empty name = current book
};

#endif // ACORESCRIPTINTERFACE_H
