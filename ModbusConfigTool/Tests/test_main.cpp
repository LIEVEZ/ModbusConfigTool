#include "test_registry.h"

#include <QApplication>
#include <QTest>

QList<TestFactory> &testFactories()
{
    static QList<TestFactory> factories;
    return factories;
}

TestRegistrar::TestRegistrar(const TestFactory &factory)
{
    testFactories().append(factory);
}

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    const QString filter = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QString();
    int status = 0;
    int ran = 0;
    for (const TestFactory &factory : testFactories())
    {
        QObject *testObject = factory();
        QByteArray executableName = testObject->metaObject()->className();
        if (!filter.isEmpty() && !QString::fromLatin1(executableName).contains(filter, Qt::CaseInsensitive))
        {
            delete testObject;
            continue;
        }
        char *testArguments[] = {executableName.data(), nullptr};
        int testArgumentCount = 1;
        status |= QTest::qExec(testObject, testArgumentCount, testArguments);
        QTest::qCleanup();
        delete testObject;
        ++ran;
    }
    if (!filter.isEmpty() && ran == 0)
    {
        qWarning("No test matched filter: %s", qPrintable(filter));
        return 1;
    }
    return status;
}
