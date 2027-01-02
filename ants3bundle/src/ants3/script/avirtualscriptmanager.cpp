#include "avirtualscriptmanager.h"

#include <QtGlobal>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>

namespace
{
QString quoteForDisplay(const QString & value)
{
    QJsonArray array;
    array.append(value);

    const QByteArray encoded = QJsonDocument(array).toJson(QJsonDocument::Compact);

    // Remove the surrounding array brackets.
    return QString::fromUtf8(encoded.mid(1, encoded.size() - 2));
}
}

void AVirtualScriptManager::addQVariantToString(const QVariant & var, QString & string, EScriptLanguage lang, bool bAddQuotation)
{
    //if (var.isNull()) return;
    if (var.isNull())
    {
        if (bAddQuotation) string += (lang == EScriptLanguage::JavaScript ? "null" : "None");
        return;
    }

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    if (var.typeName() == QStringLiteral("QJSValue") )
    {
        addQVariantToString(var.value<QJSValue>().toVariant(), string, lang);
        return;
    }

    switch (var.type())
    {
    case QVariant::Map:
    {
        string += '{';
        const QMap<QString, QVariant> map = var.toMap();
        for (const QString & k : map.keys())  // !!!*** refactor
        {
            string += QString("\"%1\":").arg(k);
            addQVariantToString(map.value(k), string, lang);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        string += '}';
        break;
    }
    case QVariant::List:
        //string += '[';
        string += ( lang == EScriptLanguage::JavaScript ? '[' : '(' );
        for (const QVariant & v : var.toList())
        {
            addQVariantToString(v, string, lang);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        //string += ']';
        string += ( lang == EScriptLanguage::JavaScript ? ']' : ')' );
        break;
    case QVariant::String:
        if (bAddQuotation) string += "\"";
        string += var.toString();
        if (bAddQuotation) string += "\"";
        break;
    default:
        // implicit convertion to string
        string += var.toString();
    }
#else
    if (var.metaType().name() == QStringLiteral("QJSValue") )
    {
        //addQVariantToString(var.value<QJSValue>().toVariant(), string, lang);
        addQVariantToString(var.value<QJSValue>().toVariant(), string, lang, bAddQuotation);
        return;
    }

    switch (var.userType())
    {
    case QMetaType::QVariantMap :
    /*
    {
        string += '{';
        const QMap<QString, QVariant> map = var.toMap();
        for (const QString & k : map.keys())
        {
            string += QString("\"%1\":").arg(k);
            addQVariantToString(map.value(k), string, lang);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        string += '}';
        break;
    }
    */
    {
        string += '{';
        const QMap<QString, QVariant> map = var.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
        {
            string += quoteForDisplay(it.key());
            string += ':';
            addQVariantToString(it.value(), string, lang, true);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        string += '}';
        break;
    }
    case QMetaType::QVariantList :
        /*
        string += ( lang == EScriptLanguage::JavaScript ? '[' : '(' );
        for (const QVariant & v : var.toList())
        {
            addQVariantToString(v, string, lang);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        string += ( lang == EScriptLanguage::JavaScript ? ']' : ')' );
        break;
        */
    {
        string += (lang == EScriptLanguage::JavaScript ? '[' : '(');
        for (const QVariant & v : var.toList())
        {
            addQVariantToString(v, string, lang, true);
            string += ", ";
        }
        if (string.endsWith(", ")) string.chop(2);
        string += (lang == EScriptLanguage::JavaScript ? ']' : ')');
        break;
    }
    case QMetaType::QString:
        /*
        if (bAddQuotation) string += "\"";
        string += var.toString();
        if (bAddQuotation) string += "\"";
        break;
        */
        if (bAddQuotation) string += quoteForDisplay(var.toString());
        else               string += var.toString();
        break;
    default:
        // implicit convertion to string
        string += var.toString();
    }
#endif
}

#include "ascripthub.h"
void AVirtualScriptManager::doBeforeScriptEval()
{
    bAborted = false;
    bFinished = false;

    ConfigRecovery = AConfig::ERecovery::NotNeeded;
    AConfig::getInstance().onScriptStart();
    AScriptHub::getInstance().doBeforeScriptEval();
}

void AVirtualScriptManager::doAfterScriptEval(EScriptLanguage lang)
{
    AConfig & config = AConfig::getInstance();
    QString report;
    bool createBaseline;
    ConfigRecovery = config.onScriptFinished(report, createBaseline);
    if (ConfigRecovery != AConfig::ERecovery::NotNeeded)
    {
        AScriptHub & hub = AScriptHub::getInstance();
        if (ConfigRecovery != AConfig::ERecovery::Failed)
        {
            hub.markConfigSynchronized();
            // Apply recovered settings before createUndo() or the script window reads widgets.
            emit hub.requestUpdateGui();
            if (createBaseline) config.createUndo();
        }
        hub.outputText(report, lang);
    }
    bFinished = true;
}

#include "ascriptinterface.h"
QString AVirtualScriptManager::checkModuleOverrideAttempt(const QString & script, bool isPython)
{
    const std::vector<AScriptInterface*> & interfaces = getInterfaces();

    QSet<QString> names;
    for (const AScriptInterface * inter : interfaces)
        names.insert(inter->Name);

    const int size = script.size();

    auto isIdentifierChar = [](QChar c) {
        return c.isLetterOrNumber() || c == '_';
    };

    auto isIdentifierStart = [](QChar c) {
        return c.isLetter() || c == '_';
    };

    int i = 0;

    while (i < size)
    {
        const QChar c = script[i];

        // Skip single-line comments
        // Python: #
        // JavaScript: //
        if ((isPython && c == '#') ||
            (!isPython && c == '/' &&
             i + 1 < size && script[i + 1] == '/'))
        {
            while (i < size && script[i] != '\n')
                ++i;

            continue;
        }

        // Skip JavaScript block comments: /* ... */
        if (!isPython && c == '/' &&
            i + 1 < size && script[i + 1] == '*')
        {
            i += 2;

            while (i + 1 < size &&
                   !(script[i] == '*' && script[i + 1] == '/'))
                ++i;

            i = std::min(i + 2, size);
            continue;
        }

        // Skip quoted strings
        // Python supports triple quotes; JavaScript supports backticks
        if (c == '"' || c == '\'' || (!isPython && c == '`'))
        {
            const QChar quote = c;

            // Python triple-quoted strings: """...""" or '''...'''
            if (isPython &&
                i + 2 < size &&
                script[i + 1] == quote &&
                script[i + 2] == quote)
            {
                i += 3;

                bool closed = false;

                while (i + 2 < size)
                {
                    if (script[i] == '\\')
                    {
                        i = std::min(i + 2, size);
                        continue;
                    }

                    if (script[i] == quote &&
                        script[i + 1] == quote &&
                        script[i + 2] == quote)
                    {
                        i += 3;
                        closed = true;
                        break;
                    }

                    ++i;
                }

                // Unterminated triple-quoted string
                if (!closed)
                    i = size;

                continue;
            }

            // Ordinary strings (and JavaScript template literals)
            ++i;

            while (i < size)
            {
                if (script[i] == '\\')
                {
                    i = std::min(i + 2, size);
                    continue;
                }

                if (script[i++] == quote)
                    break;
            }

            continue;
        }

        // Find identifiers
        if (!isIdentifierStart(c))
        {
            ++i;
            continue;
        }

        const int start = i++;

        while (i < size && isIdentifierChar(script[i]))
            ++i;

        const QString identifier = script.mid(start, i - start);

        if (!names.contains(identifier))
            continue;

        // Ignore object properties: something.hist = ...
        int before = start - 1;

        while (before >= 0 && script[before].isSpace())
            --before;

        if (before >= 0 && script[before] == '.')
            continue;

        // Skip whitespace after identifier
        int after = i;

        while (after < size && script[after].isSpace())
            ++after;

        // Detect assignment, but not comparison (== or ===)
        if (after < size && script[after] == '=' &&
            (after + 1 == size || script[after + 1] != '='))
        {
            // Find the source line containing the assignment
            const int lineStart = script.lastIndexOf('\n', start - 1) + 1;

            int lineEnd = script.indexOf('\n', start);
            if (lineEnd == -1)
                lineEnd = size;

            const QString line =
                script.mid(lineStart, lineEnd - lineStart).trimmed();

            const int lineNumber = script.left(start).count('\n') + 1;

            return QString(
                       "Overriding script units is forbidden!\n"
                       "Line %1: %2")
                .arg(lineNumber)
                .arg(line);
        }
    }

    return QString();
}
