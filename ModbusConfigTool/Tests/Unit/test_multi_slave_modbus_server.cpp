#include "Infrastructure/Modbus/multi_slave_modbus_server.h"

#include "test_registry.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTest>

class MultiSlaveModbusServerTest : public QObject
{
    Q_OBJECT

private slots:
    void rejectsInvalidListenAddress()
    {
        ModbusRegisterStore store;
        MultiSlaveModbusServer server(&store);
        ServerProfile profile;
        profile.tcpHost = QStringLiteral("not-an-ip");
        profile.tcpPort = 0;
        QVERIFY(!server.start(profile));
        QVERIFY(!server.isRunning());
        QVERIFY(!server.errorString().isEmpty());
    }

    void localhostListensOnlyOnLoopback()
    {
        ModbusRegisterStore store;
        MultiSlaveModbusServer server(&store);
        ServerProfile profile;
        profile.tcpHost = QStringLiteral("localhost");
        profile.tcpPort = 0;
        QVERIFY(server.start(profile));
        const auto *listener = server.findChild<QTcpServer *>();
        QVERIFY(listener);
        QVERIFY(listener->serverAddress().isLoopback());
    }

    void parsesValidRequestFrame()
    {
        // 01 03 00 00 00 02：从站 1 读保持寄存器，地址 0，数量 2
        QByteArray buffer = QByteArray::fromHex("010300000002C40B");
        const QVector<MultiSlaveModbusServer::RtuFrame> frames =
            MultiSlaveModbusServer::takeRtuFrames(buffer);

        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first().slaveAddress, quint8(1));
        QCOMPARE(frames.first().functionCode, QModbusPdu::ReadHoldingRegisters);
        QCOMPARE(frames.first().data, QByteArray::fromHex("00000002"));
        QVERIFY(buffer.isEmpty());
    }

    void resynchronizesAfterStrayBytes()
    {
        // 半双工适配器把刚发出的响应回显到接收缓冲（9 字节），
        // 随后才是主站的下一次请求；解析必须跳过回显找到请求帧。
        const QByteArray echoedResponse = QByteArray::fromHex("01030400CF01250A47");
        const QByteArray request = QByteArray::fromHex("010300000002C40B");
        QByteArray buffer = echoedResponse + request;
        const QVector<MultiSlaveModbusServer::RtuFrame> frames =
            MultiSlaveModbusServer::takeRtuFrames(buffer);

        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first().slaveAddress, quint8(1));
        QCOMPARE(frames.first().functionCode, QModbusPdu::ReadHoldingRegisters);
        QCOMPARE(frames.first().data, QByteArray::fromHex("00000002"));
        QVERIFY(buffer.isEmpty());
    }

    void keepsIncompleteFrameBuffered()
    {
        QByteArray buffer = QByteArray::fromHex("0103000000");
        const QVector<MultiSlaveModbusServer::RtuFrame> frames =
            MultiSlaveModbusServer::takeRtuFrames(buffer);

        QVERIFY(frames.isEmpty());
        QCOMPARE(buffer, QByteArray::fromHex("0103000000"));
    }
};

REGISTER_TEST(MultiSlaveModbusServerTest);

#include "test_multi_slave_modbus_server.moc"
