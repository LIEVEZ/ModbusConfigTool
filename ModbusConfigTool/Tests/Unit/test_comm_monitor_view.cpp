#include "Views/Monitor/comm_monitor_view.h"

#include "test_registry.h"

#include <QFile>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTest>

class CommMonitorViewExportTest : public QObject
{
    Q_OBJECT

private slots:
    void exportsAllFramesToTextFile()
    {
        QTemporaryDir directory;
        CommMonitorView view;

        CommFrame request;
        request.direction = CommDirection::Tx;
        request.functionCodeText = QStringLiteral("03 读保持寄存器");
        request.address = 100;
        request.quantity = 2;
        request.isRequest = true;
        request.pduBytes = QByteArray::fromHex("010300640002");
        view.appendFrame(request);

        CommFrame response;
        response.direction = CommDirection::Rx;
        response.functionCodeText = QStringLiteral("03 读保持寄存器");
        response.address = 100;
        response.quantity = 2;
        response.isRequest = false;
        response.success = true;
        response.pduBytes = QByteArray::fromHex("030400010002");
        view.appendFrame(response);

        QTest::qWait(200); // 等待 flush 定时器把帧写入表格

        auto *table = view.findChild<QTableWidget *>(QStringLiteral("commMonitorTable"));
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 2);

        const QString path = directory.filePath(QStringLiteral("monitor.txt"));
        QVERIFY(view.exportToFile(path));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
        QTextStream stream(&file);
        stream.setCodec("UTF-8");
        const QStringList lines = stream.readAll().split(QLatin1Char('\n'));
        file.close();

        QVERIFY(lines.size() >= 4);
        QString header = lines.at(0);
        if (header.startsWith(QChar(0xFEFF))) // 去掉 UTF-8 BOM
        {
            header.remove(0, 1);
        }
        QVERIFY(header.startsWith(QStringLiteral("时间\t方向\t功能码\t地址\t数量\t结果\tHEX")));
        QVERIFY(lines.at(1).contains(QStringLiteral("发")));
        QVERIFY(lines.at(1).contains(QStringLiteral("01 03 00 64 00 02")));
        QVERIFY(lines.at(2).contains(QStringLiteral("收")));
        QVERIFY(lines.at(2).contains(QStringLiteral("03 04 00 01 00 02")));
        QVERIFY(lines.at(2).contains(QStringLiteral("OK")));
    }

    void rejectsEmptyTableExport()
    {
        QTemporaryDir directory;
        CommMonitorView view;
        QVERIFY(!view.exportToFile(directory.filePath(QStringLiteral("empty.txt"))));
    }
};

REGISTER_TEST(CommMonitorViewExportTest);

#include "test_comm_monitor_view.moc"
