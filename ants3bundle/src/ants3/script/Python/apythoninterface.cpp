#include "apythoninterface.h"
#include "aconfig.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include <QObject>
#include <QDebug>
#include <QMetaMethod>
#include <QMetaType>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

struct AModuleData
{
    std::string   StrName;
    QObject     * Object;
};
static std::vector<AModuleData*> ModData;          // filled directly
static std::string * strName;                      // used to transfer the module name to function pointer during init phase
static std::vector<PyModuleDef*> ModDefinitions;   // filled indirectly

static PyObject * initModule() // requires strName to be filled with the pointer to a persistent name c-string!
{
    //qDebug() << "init called!";

    PyModuleDef * md = new PyModuleDef{PyModuleDef_HEAD_INIT, strName->data(), NULL, -1, NULL, NULL, NULL,NULL,NULL};
    ModDefinitions.push_back(md);

    return PyModule_Create(md);
}

APythonInterface::APythonInterface()
{
    const wchar_t * program = Py_DecodeLocale(QString("Ants3Python").toLatin1().data(), NULL);
    Py_SetProgramName(program);
}

APythonInterface::~APythonInterface()
{
    //qDebug() << "Destr for PythonInterface";
    Py_FinalizeEx();
}

bool APythonInterface::registerUnit(QObject * unit, const QString & unitName)  // just the first phase, continues in initialize()
{
    AModuleData * data = new AModuleData();
    ModData.push_back(data);

    data->Object  = unit;
    data->StrName = unitName.toLatin1().data();

    PyImport_AppendInittab(data->StrName.data(), initModule);
    return true;
}

// Python -> Qt. Keep all mutable state local to the call: an iterator can
// itself call another script method while we are preparing the arguments.
namespace
{
struct AArgDataHolder
{
    bool         Bool = false;
    int          Int = 0;
    float        Float = 0;
    double       Double = 0;
    QString      String;
    QVariant     Variant;
    QVariantList List;
    QVariantMap  Map;
};

#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
using AMethodArg = QGenericArgument;
#else
using AMethodArg = QMetaMethodArgument;
#endif

class AInputConversion
{
public:
    bool argument(PyObject * obj, int type, AArgDataHolder & data, AMethodArg & arg);
    bool variant(PyObject * obj, QVariant & value);
    bool sequence(PyObject * obj, QVariantList & list);
    bool dictionary(PyObject * obj, QVariantMap & map);

    // Construct the path only on failure, while unwinding nested containers.
    QString Path;
    QString Reason;
    PyObject * ErrorType = PyExc_TypeError;

    bool report(const QString & context)
    {
        // Preserve exceptions raised by user iterators and by the Python API.
        if (!PyErr_Occurred())
            PyErr_SetString(ErrorType, (context + Path + ": " + Reason).toUtf8().constData());
        return false;
    }

private:
    std::vector<PyObject*> Active;

    bool fail(const QString & reason, PyObject * type = PyExc_TypeError)
    {
        Reason = reason;
        ErrorType = type;
        return false;
    }

    bool string(PyObject * obj, QString & value);
    bool integer(PyObject * obj, qlonglong & value);
    bool real(PyObject * obj, double & value);
    bool enter(PyObject * obj);
    void leave();
    bool readSequence(PyObject * obj, QVariantList & result);
    bool readDictionary(PyObject * obj, QVariantMap & result);
};

bool AInputConversion::string(PyObject * obj, QString & value)
{
    if (!PyUnicode_Check(obj)) return fail("expected a string");
    Py_ssize_t size;
    const char * text = PyUnicode_AsUTF8AndSize(obj, &size);
    if (!text) return false;
    if (size > std::numeric_limits<int>::max()) return fail("string too large", PyExc_OverflowError);
    value = QString::fromUtf8(text, int(size));
    return true;
}

bool AInputConversion::integer(PyObject * obj, qlonglong & value)
{
    value = PyLong_AsLongLong(obj);
    if (value != -1 || !PyErr_Occurred()) return true;
    if (!PyErr_ExceptionMatches(PyExc_OverflowError)) return false;
    PyErr_Clear();
    return fail("integer outside signed 64-bit range", PyExc_OverflowError);
}

bool AInputConversion::real(PyObject * obj, double & value)
{
    if (PyBool_Check(obj)) return fail("expected a number, got bool");
    if (PyFloat_Check(obj)) value = PyFloat_AsDouble(obj);
    else if (PyLong_Check(obj)) value = PyLong_AsDouble(obj);
    else return fail("expected a real number");
    if (PyErr_Occurred()) return false;
    if (!std::isfinite(value)) return fail("expected a finite number", PyExc_ValueError);
    return true;
}

bool AInputConversion::argument(PyObject * obj, int type, AArgDataHolder & data, AMethodArg & arg)
{
    switch (type)
    {
    case QMetaType::Bool:
        {
            if (!PyLong_Check(obj)) return fail("expected bool or integer 0 or 1");
            qlonglong number;
            if (!integer(obj, number)) return false;
            if (number != 0 && number != 1) return fail("expected bool or integer 0 or 1", PyExc_ValueError);
            data.Bool = (number == 1);
            arg = Q_ARG(bool, data.Bool);
            return true;
        }
    case QMetaType::Int:
        {
            double number;
            if (!real(obj, number)) return false;
            if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
                return fail("outside int range", PyExc_OverflowError);
            if (number != std::trunc(number)) return fail("expected an integral value", PyExc_ValueError);
            data.Int = static_cast<int>(number);
            arg = Q_ARG(int, data.Int);
            return true;
        }
    case QMetaType::Float:
        if (!real(obj, data.Double)) return false;
        if (std::abs(data.Double) > std::numeric_limits<float>::max())
            return fail("outside float range", PyExc_OverflowError);
        data.Float = static_cast<float>(data.Double);
        if (data.Float == 0 && data.Double != 0)
            return fail("float underflow", PyExc_OverflowError);
        arg = Q_ARG(float, data.Float);
        return true;
    case QMetaType::Double:
        if (!real(obj, data.Double)) return false;
        arg = Q_ARG(double, data.Double);
        return true;
    case QMetaType::QString:
        if (!string(obj, data.String)) return false;
        arg = Q_ARG(QString, data.String);
        return true;
    case QMetaType::QVariant:
        if (!variant(obj, data.Variant)) return false;
        arg = Q_ARG(QVariant, data.Variant);
        return true;
    case QMetaType::QVariantList:
        if (!sequence(obj, data.List)) return false;
        arg = Q_ARG(QVariantList, data.List);
        return true;
    case QMetaType::QVariantMap:
        if (!dictionary(obj, data.Map)) return false;
        arg = Q_ARG(QVariantMap, data.Map);
        return true;
    default:
        return fail("unsupported Qt argument type");
    }
}

bool AInputConversion::variant(PyObject * obj, QVariant & value)
{
    if (PyBool_Check(obj)) value = (obj == Py_True);
    else if (PyLong_Check(obj))
    {
        qlonglong number;
        if (!integer(obj, number)) return false;
        if (number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max())
            value = static_cast<int>(number);
        else value = number;
    }
    else if (PyFloat_Check(obj))
    {
        value = PyFloat_AsDouble(obj);
        if (PyErr_Occurred()) return false;
    }
    else if (PyUnicode_Check(obj))
    {
        QString text;
        if (!string(obj, text)) return false;
        value = text;
    }
    else if (PyList_Check(obj) || PyTuple_Check(obj) || PyRange_Check(obj))
    {
        QVariantList list;
        if (!sequence(obj, list)) return false;
        value = list;
    }
    else if (PyDict_Check(obj))
    {
        QVariantMap map;
        if (!dictionary(obj, map)) return false;
        value = map;
    }
    else return fail(QString("unsupported Python type %1").arg(QString::fromUtf8(Py_TYPE(obj)->tp_name)));
    return true;
}

bool AInputConversion::enter(PyObject * obj)
{
    if (std::find(Active.begin(), Active.end(), obj) != Active.end())
        return fail("recursive container", PyExc_ValueError);
    if (Py_EnterRecursiveCall(" while converting an ANTS3 argument")) return false;
    Active.push_back(obj);
    return true;
}

void AInputConversion::leave()
{
    Active.pop_back();
    Py_LeaveRecursiveCall();
}

bool AInputConversion::sequence(PyObject * obj, QVariantList & list)
{
    if (PyAnySet_Check(obj) || PyDict_Check(obj) || PyUnicode_Check(obj) ||
        PyBytes_Check(obj) || PyByteArray_Check(obj) || PyDictKeys_Check(obj) ||
        PyDictItems_Check(obj) || PyDictValues_Check(obj))
        return fail("expected an ordered sequence of values");
    if (!enter(obj)) return false;
    QVariantList result;
    const bool ok = readSequence(obj, result);
    leave();
    if (ok) list.swap(result);
    return ok;
}

bool AInputConversion::readSequence(PyObject * obj, QVariantList & result)
{
    const bool tuple = PyTuple_Check(obj);
    if (tuple || PyList_Check(obj))
    {
        const Py_ssize_t size = tuple ? PyTuple_Size(obj) : PyList_Size(obj);
        if (size > std::numeric_limits<int>::max()) return fail("sequence too large", PyExc_OverflowError);
        result.reserve(int(size));
        for (int i = 0; i < size; ++i)
        {
            PyObject * item = tuple ? PyTuple_GetItem(obj, i) : PyList_GetItem(obj, i); // borrowed
            QVariant value;
            if (!item || !variant(item, value))
            {
                Path.prepend(QString("[%1]").arg(i));
                return false;
            }
            result.append(value);
        }
        return true;
    }

    PyObject * iterator = PyObject_GetIter(obj);
    if (!iterator) return false;
    while (PyObject * item = PyIter_Next(iterator))
    {
        QVariant value;
        bool ok = variant(item, value);
        Py_DECREF(item);
        if (ok && result.size() == std::numeric_limits<int>::max())
            ok = fail("sequence too large", PyExc_OverflowError);
        if (!ok || PyErr_Occurred())
        {
            Path.prepend(QString("[%1]").arg(result.size()));
            Py_DECREF(iterator);
            return false;
        }
        result.append(value);
    }
    Py_DECREF(iterator);
    return !PyErr_Occurred(); // distinguish an empty iterator from a raised exception
}

bool AInputConversion::dictionary(PyObject * obj, QVariantMap & map)
{
    if (!PyDict_Check(obj)) return fail("expected a dictionary");
    if (!enter(obj)) return false;
    QVariantMap result;
    const bool ok = readDictionary(obj, result);
    leave();
    if (ok) map.swap(result);
    return ok;
}

bool AInputConversion::readDictionary(PyObject * obj, QVariantMap & result)
{
    Py_ssize_t position = 0;
    PyObject * key;
    PyObject * item;
    while (PyDict_Next(obj, &position, &key, &item))
    {
        if (!PyUnicode_Check(key)) return fail("dictionary keys must be strings");
        QString name;
        if (!string(key, name)) return false;
        QVariant value;
        if (!variant(item, value))
        {
            Path.prepend("['" + name + "']");
            return false;
        }
        result.insert(name, value);
    }
    return true;
}
}

bool APythonInterface::pyObjectToVariant(PyObject * obj, QVariant & value)
{
    AInputConversion conversion;
    return conversion.variant(obj, value) || conversion.report("QVariant");
}

bool APythonInterface::pyObjectToVariantList(PyObject * obj, QVariantList & list)
{
    AInputConversion conversion;
    return conversion.sequence(obj, list) || conversion.report("QVariantList");
}

bool APythonInterface::pyObjectToVariantMap(PyObject * obj, QVariantMap & map)
{
    AInputConversion conversion;
    return conversion.dictionary(obj, map) || conversion.report("QVariantMap");
}

// Qt -> Python. A null PyObject pointer always means a Python exception.
// Only an explicit null value (or a void method) produces Python None.
static PyObject * pythonString(const QString & text)
{
    const QByteArray utf8 = text.toUtf8();
    return PyUnicode_DecodeUTF8(utf8.constData(), utf8.size(), "strict");
}

PyObject * APythonInterface::variantToPyObject(const QVariant & value)
{
    if (!value.isValid())
    {
        PyErr_SetString(PyExc_RuntimeError, "ANTS3 returned an invalid QVariant");
        return nullptr;
    }
    switch (value.userType())
    {
    case QMetaType::Nullptr:      Py_RETURN_NONE;
    case QMetaType::Bool:         return PyBool_FromLong(value.toBool());
    case QMetaType::Char:         return PyLong_FromLong(value.value<char>());
    case QMetaType::SChar:
    case QMetaType::Short:
    case QMetaType::Int:
    case QMetaType::Long:
    case QMetaType::LongLong:     return PyLong_FromLongLong(value.toLongLong());
    case QMetaType::UChar:
    case QMetaType::UShort:
    case QMetaType::UInt:
    case QMetaType::ULong:
    case QMetaType::ULongLong:    return PyLong_FromUnsignedLongLong(value.toULongLong());
    case QMetaType::Float:
    case QMetaType::Double:       return PyFloat_FromDouble(value.toDouble());
    case QMetaType::QString:      return pythonString(value.toString());
    case QMetaType::QVariantList: return listToTuple(value.toList());
    case QMetaType::QVariantMap:  return mapToDict(value.toMap());
    default:
        PyErr_Format(PyExc_TypeError, "Unsupported ANTS3 return type '%s'", value.typeName());
        return nullptr;
    }
}

PyObject * APythonInterface::listToTuple(const QVariantList & list)
{
    PyObject * tuple = PyTuple_New(list.size());
    if (!tuple) return nullptr;
    for (Py_ssize_t i = 0; i < list.size(); ++i)
    {
        PyObject * value = variantToPyObject(list.at(i));
        if (!value || PyTuple_SetItem(tuple, i, value) < 0) // steals the reference
        {
            Py_DECREF(tuple);
            return nullptr;
        }
    }
    return tuple;
}

PyObject * APythonInterface::mapToDict(const QVariantMap & map)
{
    PyObject * dict = PyDict_New();
    if (!dict) return nullptr;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it)
    {
        PyObject * key = pythonString(it.key());
        PyObject * value = key ? variantToPyObject(it.value()) : nullptr;
        const bool ok = value && PyDict_SetItem(dict, key, value) == 0;
        Py_XDECREF(value);
        Py_XDECREF(key);
        if (!ok)
        {
            Py_DECREF(dict);
            return nullptr;
        }
    }
    return dict;
}

namespace
{
// Keep the original argument-count dispatch, including Qt's default-argument
// slots. Q_ARG points into the caller's holders until the direct call finishes.
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
constexpr int MaxArguments = 10;
#else
constexpr int MaxArguments = 20;
#endif

template<typename... Args>
PyObject * invokeMethod(QObject * obj, const QMetaMethod & method, Args... args)
{
    AArgDataHolder result;
    bool ok;
    const int type = method.returnType();
    switch (type)
    {
    case QMetaType::Void:
        ok = method.invoke(obj, Qt::DirectConnection, args...);
        break;
    case QMetaType::Bool:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(bool, result.Bool), args...);
        break;
    case QMetaType::Int:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(int, result.Int), args...);
        break;
    case QMetaType::Float:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(float, result.Float), args...);
        break;
    case QMetaType::Double:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(double, result.Double), args...);
        break;
    case QMetaType::QString:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(QString, result.String), args...);
        break;
    case QMetaType::QVariant:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(QVariant, result.Variant), args...);
        break;
    case QMetaType::QVariantList:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(QVariantList, result.List), args...);
        break;
    case QMetaType::QVariantMap:
        ok = method.invoke(obj, Qt::DirectConnection, Q_RETURN_ARG(QVariantMap, result.Map), args...);
        break;
    default:
        PyErr_Format(PyExc_TypeError, "Method '%s' has unsupported return type '%s'",
                     method.name().constData(), method.typeName());
        return nullptr;
    }

    if (PyErr_Occurred()) return nullptr;
    if (!ok)
    {
        PyErr_Format(PyExc_RuntimeError, "Cannot invoke '%s'", method.methodSignature().constData());
        return nullptr;
    }

    switch (type)
    {
    case QMetaType::Void:         Py_RETURN_NONE;
    case QMetaType::Bool:         return PyBool_FromLong(result.Bool);
    case QMetaType::Int:          return PyLong_FromLong(result.Int);
    case QMetaType::Float:        return PyFloat_FromDouble(result.Float);
    case QMetaType::Double:       return PyFloat_FromDouble(result.Double);
    case QMetaType::QString:      return pythonString(result.String);
    case QMetaType::QVariant:     return APythonInterface::variantToPyObject(result.Variant);
    case QMetaType::QVariantList: return APythonInterface::listToTuple(result.List);
    case QMetaType::QVariantMap:  return APythonInterface::mapToDict(result.Map);
    default:
        PyErr_SetString(PyExc_RuntimeError, "Unexpected ANTS3 return type");
        return nullptr;
    }
}

// QMetaMethod::invoke takes a parameter pack, not a dynamic argument array.
template<size_t... I>
PyObject * dispatch(QObject * obj, const QMetaMethod & method, const AMethodArg * args,
                    std::index_sequence<I...>)
{
    return invokeMethod(obj, method, args[I]...);
}

template<size_t N = 0>
PyObject * dispatch(QObject * obj, const QMetaMethod & method, const AMethodArg * args, int count)
{
    if (count == int(N)) return dispatch(obj, method, args, std::make_index_sequence<N>{});
    if constexpr (N < MaxArguments) return dispatch<N + 1>(obj, method, args, count);
    PyErr_SetString(PyExc_TypeError, "Too many arguments for this Qt version");
    return nullptr;
}
}

static PyObject * baseFunction(PyObject * caller, PyObject * args)
{
    // Python can catch KeyboardInterrupt while the configuration is only partially applied.
    if (AConfig::getConstInstance().isScriptRestorePending())
    {
        PyErr_SetString(PyExc_RuntimeError, "Configuration restoration is pending");
        return nullptr;
    }

    const int module = PyLong_AsLong(PyTuple_GetItem(caller, 0));
    QObject * obj = ModData[module]->Object;
    QMetaMethod method;
    const Py_ssize_t count = PyTuple_Size(args);
    for (Py_ssize_t i = 1; i < PyTuple_Size(caller); ++i)
    {
        const int index = PyLong_AsLong(PyTuple_GetItem(caller, i));
        method = obj->metaObject()->method(index);
        if (count == method.parameterCount()) break;
    }
    if (count != method.parameterCount())
    {
        PyErr_Format(PyExc_TypeError, "No overload of '%s' takes %zd argument(s)",
                     method.name().constData(), count);
        return nullptr;
    }
    if (count > MaxArguments)
    {
        PyErr_Format(PyExc_TypeError, "Method '%s' exceeds the limit of %d arguments for this Qt version",
                     method.name().constData(), MaxArguments);
        return nullptr;
    }

    std::array<AArgDataHolder, MaxArguments> holders;
    std::array<AMethodArg, MaxArguments> arguments{};
    AInputConversion conversion;
    for (int i = 0; i < count; ++i)
    {
        if (!conversion.argument(PyTuple_GetItem(args, i), method.parameterType(i), holders[i], arguments[i]))
        {
            conversion.report(QString("Method '%1' argument %2 conversion error to %3")
                              .arg(QString::fromLatin1(method.name())).arg(i)
                              .arg(QString::fromLatin1(method.parameterTypes().at(i))));
            return nullptr;
        }
    }
    return dispatch(obj, method, arguments.data(), int(count));
}

static PyMethodDef baseMethodDef = {"dummy",
                                    &baseFunction,
                                    METH_VARARGS,
                                    "Base method for interfacing QObjects"};

/*
void APythonInterface::initialize()
{
    Py_Initialize();

    PyObject * mainModule = PyImport_GetModuleDict();

    for (size_t iUnit = 0; iUnit < ModData.size(); iUnit++)
    {
        //qDebug() << "-->" << iUnit;
        strName = &ModData[iUnit]->StrName;
        evalScript( QString("import %1").arg(strName->data()) );

        PyObject * module = PyDict_GetItemString(mainModule, strName->data());
        //qDebug() << "  module:" << module;

        const int numMethods = ModData[iUnit]->Object->metaObject()->methodCount();
        //qDebug() << "  num meta methods" << numMethods;
        for (int iMet = 0; iMet < numMethods; iMet++)
        {
            QMetaMethod meta = ModData[iUnit]->Object->metaObject()->method(iMet);
            if ((meta.methodType() == QMetaMethod::Slot) && meta.access() == QMetaMethod::Public)
            {
                if (meta.name() == "deleteLater") continue;
                //qDebug() << "  ->" << meta.name() << " with meta index:" << iMet;

                PyObject * caller = PyTuple_Pack(2, PyLong_FromSize_t(iUnit), PyLong_FromLong(iMet));
                PyObject * pyFunc = PyCFunction_New(&baseMethodDef, caller);
                if (pyFunc == NULL) qDebug() << "PyCFunction is null!";
                int res = PyModule_AddObject(module, meta.name(), pyFunc);
                if (res < 0) qDebug() << "Failed to create object for method" << meta.name();
            }
        }
    }

    //evalScript( "def print(txt): core.print(str(txt))" );
    evalScript( "def print(*txt):\n s=''\n for t in txt: s+=str(t)+' '\n core.print(s)" );

    //qDebug() << "initialized finished\n";
}
*/

void APythonInterface::initialize()
{
    Py_Initialize();

    PyObject * mainModule = PyImport_GetModuleDict();

    for (size_t iUnit = 0; iUnit < ModData.size(); iUnit++)
    {
        strName = &ModData[iUnit]->StrName;
        //qDebug() << "-->" << QString(strName->data());
        evalScript( QString("import %1").arg(strName->data()) );

        PyObject * module = PyDict_GetItemString(mainModule, strName->data());

        const int numMethods = ModData[iUnit]->Object->metaObject()->methodCount();
        //qDebug() << "  num meta methods" << numMethods;
        QSet<int> AlreadyProcessedMethods;
        for (int iMet = 0; iMet < numMethods; iMet++)
        {
            if (AlreadyProcessedMethods.contains(iMet))
            {
                //qDebug() << "Already processed!";
                continue;
            }
            QMetaMethod meta = ModData[iUnit]->Object->metaObject()->method(iMet);
            if ((meta.methodType() == QMetaMethod::Slot) && meta.access() == QMetaMethod::Public)
            {
                if (meta.name() == "deleteLater") continue;
                //qDebug() << "  ->" << meta.name() << " with meta index:" << iMet;

                std::vector<int> sameNameMethods;
                collectOverloaded(iUnit, iMet, sameNameMethods);
                PyObject * caller;
                if (sameNameMethods.empty())
                {
                    caller = PyTuple_Pack(2, PyLong_FromSize_t(iUnit), PyLong_FromLong(iMet));
                }
                else
                {
                    caller = PyTuple_New(2 + sameNameMethods.size());
                    PyTuple_SetItem(caller, 0, PyLong_FromSize_t(iUnit));
                    PyTuple_SetItem(caller, 1, PyLong_FromLong(iMet));
                    for (size_t index = 0; index < sameNameMethods.size(); index++)
                    {
                        const int iOtherMethod = sameNameMethods[index];
                        PyTuple_SetItem(caller, 2 + index, PyLong_FromLong(iOtherMethod));
                        AlreadyProcessedMethods << iOtherMethod;
                    }
                    //qDebug() << PyTuple_Size(caller);
                }
                PyObject * pyFunc = PyCFunction_New(&baseMethodDef, caller);
                if (pyFunc == NULL) qDebug() << "PyCFunction is null!";
                int res = PyModule_AddObject(module, meta.name(), pyFunc);
                if (res < 0) qDebug() << "Failed to create object for method" << meta.name();
            }
        }
    }

    if (!evalScript(
        "def print(*txt):\n"
        "    core.print(' '.join(str(t) for t in txt))\n"
        "\n"
        "def printHtml(*txt):\n"
        "    core.printHtml(' '.join(str(t) for t in txt))\n"
        )) qWarning() << "Failed to define built-in Python functions print/printHtml:" << ErrorDescription << "line" << ErrorLineNumber;

    if (!evalScript(
        "def _ants_makeIncludeTab():\n"
        "    class IncludeTabError(Exception):\n"
        "        pass\n"
        "\n"
        "    def includeTab(tabName, bookName=''):\n"
        "        if includeTab.depth >= 16:\n"
        "            core.abort('includeTab: nesting too deep (circular include?)')\n"
        "            return\n"
        "        code = core.getTabScript(tabName, bookName)   # aborts by itself if not found\n"
        "        fname = '<tab: ' + (bookName + '/' if bookName else '') + tabName + '>'\n"
        "        includeTab.depth += 1\n"
        "        try:\n"
        "            exec(compile(code, fname, 'exec'), globals())\n"
        "        except Exception as e:\n"
        "            line = None\n"
        "            if isinstance(e, SyntaxError) and e.filename == fname:\n"
        "                line = e.lineno\n"
        "            else:\n"
        "                tb = e.__traceback__\n"
        "                while tb is not None:\n"
        "                    if tb.tb_frame.f_code.co_filename == fname:\n"
        "                        line = tb.tb_lineno\n"
        "                    tb = tb.tb_next\n"
        "            where = ', line ' + str(line) if line else ''\n"
        "            raise IncludeTabError(\"In included tab '\" + tabName + \"'\" + where + ': (' + type(e).__name__ + ') ' + str(e)) from None\n"
        "        finally:\n"
        "            includeTab.depth -= 1\n"
        "\n"
        "    includeTab.depth = 0\n"
        "    return includeTab\n"
        "\n"
        "includeTab = _ants_makeIncludeTab()\n"
        "del _ants_makeIncludeTab\n"
        )) qWarning() << "Failed to define built-in Python function includeTab:" << ErrorDescription << "line" << ErrorLineNumber;
}

void APythonInterface::collectOverloaded(int Unit, int Method, std::vector<int> & SameNameMethods)
{
    const int numMethods = ModData[Unit]->Object->metaObject()->methodCount();
    const QByteArray Name = ModData[Unit]->Object->metaObject()->method(Method).name();
    for (int iMet = Method + 1; iMet < numMethods; iMet++)
    {
        QMetaMethod meta = ModData[Unit]->Object->metaObject()->method(iMet);
        if (meta.methodType() == QMetaMethod::Slot && meta.access() == QMetaMethod::Public)
        {
            if (Name != meta.name()) continue;
            SameNameMethods.push_back(iMet);
        }
    }
}

bool APythonInterface::evalScript(const QString & script)
{
    PyErr_Clear();

    PyObject * mainModule = getMainModule();

    PyObject * dict = PyModule_GetDict(mainModule);
    if (!dict)
    {
        qCritical() << "Cannot get dictionary of the main module!";
        exit(111);
    }

    ErrorDescription.clear();
    ErrorLineNumber = -1;

    //qDebug() << "Running script:" << script;
    PyObject * outObj = PyRun_String(script.toLatin1().data(), Py_file_input, dict, dict);
    if (!outObj)
    {
        handleError();
        return false;
    }

    Py_DECREF(outObj);
    return true;
}

void APythonInterface::abort()
{
    //qDebug() << "--> abort of Python Interface...";
    PyErr_SetInterrupt();
    //qDebug() << PyErr_SetInterruptEx(2);
}

PyObject * APythonInterface::getMainModule()
{
    PyObject * md = PyImport_GetModuleDict();    // borrowed
    return PyDict_GetItemString(md, "__main__"); // borrowed
}

void APythonInterface::handleError()
{
    //qDebug() << "-------------Python interpreter signals an error-----------";

    PyObject * pyErr = PyErr_Occurred();
    if (!pyErr)
    {
        ErrorDescription = "Error reported, by PyErr not generated!";
        return;
    }

    //qDebug() << QString::number(PY_VERSION_HEX, 16);

#if PY_VERSION_HEX < 0x030C0000
    PyObject * ptype;
    PyObject * pvalue;
    PyObject * ptraceback;
    PyErr_Fetch(&ptype, &pvalue, &ptraceback);

    if (PyErr_GivenExceptionMatches(pyErr, PyExc_SyntaxError))
    {
        //qDebug() << "...syntax-related error";  //e.g. exception SyntaxError(message, details)

        PyObject * first = PyTuple_GetItem(pvalue, 0); // borrowed
        ErrorDescription = PyUnicode_AsUTF8(PyObject_Str(first));
        PyObject * second = PyTuple_GetItem(pvalue, 1); // borrowed
        ErrorLineNumber = PyLong_AsLong( PyTuple_GetItem(second, 1) );

        return;
    }

    if (ptraceback)
    {
        PyTracebackObject *tb_o = (PyTracebackObject *)ptraceback;
        ErrorLineNumber = tb_o->tb_lineno;
    }

    PyObject * repr = PyObject_Repr(pvalue);
    PyObject * str = PyUnicode_AsEncodedString(repr, "utf-8", "~E~");
    const char * bytes = PyBytes_AS_STRING(str);
    ErrorDescription = QString(bytes);
    Py_XDECREF(repr);
    Py_XDECREF(str);

#else
    // SyntaxError is special, doesn't have __traceback__ attribute
    if (PyErr_GivenExceptionMatches(pyErr, PyExc_SyntaxError))
    {
        //qDebug() << "...syntax-related error";
        PyObject * exc = PyErr_GetRaisedException();
        PyObject* linePy = PyObject_GetAttrString(exc,"lineno");
        if (linePy) ErrorLineNumber = PyLong_AsLong(linePy);
        PyObject* descPy = PyObject_GetAttrString(exc,"msg");
        //if (descPy) ErrorDescription = PyUnicode_AsUTF8(PyObject_Str(descPy));
        if (descPy) ErrorDescription = QString("(SyntaxError) %1").arg(PyUnicode_AsUTF8(PyObject_Str(descPy)));
        //ErrorDescription = PyUnicode_AsUTF8(PyObject_Str(exc));

        Py_XDECREF(descPy);
        Py_XDECREF(linePy);
        Py_XDECREF(exc);
        return;
    }

    PyObject* pException = PyErr_GetRaisedException();
    PyObject* pErrClass = PyObject_GetAttrString(PyObject_Type(pException), "__name__");
    const char* err_class = PyUnicode_AsUTF8(pErrClass);
    PyObject* pErrorString = PyObject_Str(pException); // just in case: In the case of syntax error, also contains line number.
    const char* err_msg = PyUnicode_AsUTF8(pErrorString);
    if (err_class && err_msg)
    {
        ErrorDescription = QString("(%1) %2").arg(err_class).arg(err_msg);
        //qDebug() << "aaaaaaaaaaaaaaaaaaaaaaaaa" <<err_class <<err_msg;
    }
    else
        ErrorDescription = "Unknown error";

    PyObject* pTraceback = PyObject_GetAttrString(pException,"__traceback__");
    PyObject* pErrLine = PyObject_GetAttrString(pTraceback,"tb_lineno");
    if (pErrLine)
    {
        ErrorLineNumber = PyLong_AsLong(pErrLine);
        //qDebug() << "aaaaaaaaaaaaaaaaaaaaaaaaa" << PyLong_AsLong(pErrLine);
    }
    else ErrorLineNumber = -1;

    Py_XDECREF(pErrLine);
    Py_XDECREF(pTraceback);
    Py_XDECREF(pErrorString);
    Py_XDECREF(pErrClass);
    Py_XDECREF(pException);

    //PyErr_Fetch(&ptype, &pvalue, &ptraceback); // Deprecated since version 3.12: Use PyErr_GetRaisedException() instead.
    //PyErr_GetExcInfo(&ptype, &pvalue, &ptraceback); // no info in traceback
    /*
    PyObject * ptype;
    PyObject * pvalue;
    PyObject * ptraceback;

    PyErr_Fetch(&ptype, &pvalue, &ptraceback);
    if (ptraceback)
    {
        PyTracebackObject *tb_o = (PyTracebackObject *)ptraceback;
        ErrorLineNumber = tb_o->tb_lineno;
        //qDebug() << "bbbbbbbbbbbbbbbbbbbbbbbbbbb" << ErrorLineNumber;
    }

    PyObject * repr = PyObject_Repr(pvalue);
    PyObject * str = PyUnicode_AsEncodedString(repr, "utf-8", "~E~");
    const char * bytes = PyBytes_AS_STRING(str);
    ErrorDescription = QString(bytes);
    Py_XDECREF(repr);
    Py_XDECREF(str);
    */
#endif

    //qDebug() << ">>>>>>>" << ErrorDescription << ErrorLineNumber;
}
