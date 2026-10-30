#include "Application/Runtime/runtime_service.h"
#include "Domain/Models/project_factory.h"
#include "Infrastructure/Modbus/modbus_register_store.h"
#include "test_registry.h"

#include <QHostAddress>
#include <QModbusReply>
#include <QModbusRequest>
#include <QModbusTcpClient>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTest>

class ModbusRuntimeTest : public QObject
{
    Q_OBJECT

private slots:
    void tcpClientReadsHoldingRegister()
    {
        QTcpServer portProbe;
        QVERIFY(portProbe.listen(QHostAddress::LocalHost, 0));
        const quint16 port = portProbe.serverPort();
        portProbe.close();

        ProjectDocument document = ProjectFactory::createEmpty();
        const QString portId = document.ports.first().id;
        document.ports.first().profile.tcpHost = QStringLiteral("127.0.0.1");
        document.ports.first().profile.tcpPort = port;
        RegisterPoint point = ProjectFactory::createRegister(
            document.groups.first().id, 0);
        point.currentValue = RegisterValue::fromUnsigned64(42, DataType::UInt16);
        document.registers.append(point);

        RuntimeService service;
        QSignalSpy spy(&service, &RuntimeService::portStateChanged);
        service.startPort(document, portId);
        QTRY_COMPARE_WITH_TIMEOUT(
            service.portState(portId), RuntimeState::Running, 3000);
        QVERIFY(spy.count() >= 2);

        QModbusTcpClient client;
        client.setConnectionParameter(QModbusDevice::NetworkAddressParameter,
                                      QStringLiteral("127.0.0.1"));
        client.setConnectionParameter(QModbusDevice::NetworkPortParameter, port);
        QVERIFY(client.connectDevice());
        QTRY_COMPARE_WITH_TIMEOUT(
            client.state(), QModbusDevice::ConnectedState, 1000);

        QModbusReply *reply = client.sendReadRequest(
            QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 1), 1);
        QVERIFY(reply);
        QSignalSpy finishedSpy(reply, &QModbusReply::finished);
        if (!reply->isFinished())
        {
            QVERIFY(finishedSpy.wait(1000));
        }
        QCOMPARE(reply->error(), QModbusDevice::NoError);
        QCOMPARE(reply->result().value(0), quint16(42));
        reply->deleteLater();
        client.disconnectDevice();

        service.stopPort(portId);
        QTRY_COMPARE(service.portState(portId), RuntimeState::Idle);
    }

    void fillsSmallGapsButKeepsLargeSparseBlocks()
    {
        // 101-111 and 114-136 have a 2-address hole; should merge and read continuously.
        // 200 and 55150 are far apart; should stay separate sparse blocks.
        QList<RegisterPoint> points;
        auto makePoint = [](quint16 address, StorageType storage) {
            RegisterPoint point;
            point.id = QStringLiteral("p%1").arg(address);
            point.groupId = QStringLiteral("g1");
            point.address = address;
            point.registerCount = 1;
            point.enabled = true;
            point.storageType = storage;
            point.slaveAddress = 1;
            point.dataType = DataType::UInt16;
            point.currentValue = RegisterValue::fromUnsigned64(address, DataType::UInt16);
            return point;
        };

        for (quint16 address = 101; address <= 111; ++address)
        {
            points.append(makePoint(address, StorageType::Input));
        }
        for (quint16 address = 114; address <= 136; ++address)
        {
            points.append(makePoint(address, StorageType::Input));
        }
        points.append(makePoint(200, StorageType::Input));
        points.append(makePoint(55150, StorageType::Input));

        ModbusRegisterStore store;
        store.build(points, StorageType::Input);
        QCOMPARE(store.blockCount(QModbusDataUnit::InputRegisters), 3);

        QVector<quint16> values;
        QVERIFY(store.read(1, QModbusDataUnit::InputRegisters, 101, 36, &values));
        QCOMPARE(values.size(), 36);
        QCOMPARE(values.at(0), quint16(101));
        QCOMPARE(values.at(10), quint16(111));
        QCOMPARE(values.at(11), quint16(0));
        QCOMPARE(values.at(12), quint16(0));
        QCOMPARE(values.at(13), quint16(114));
        QCOMPARE(values.at(35), quint16(136));

        quint16 one = 0;
        QVERIFY(store.readOne(1, QModbusDataUnit::InputRegisters, 200, &one));
        QCOMPARE(one, quint16(200));
        QVERIFY(!store.readOne(1, QModbusDataUnit::InputRegisters, 201, &one));
        QVERIFY(store.readOne(1, QModbusDataUnit::InputRegisters, 55150, &one));
        QCOMPARE(one, quint16(55150));

        QModbusRequest request(QModbusPdu::ReadInputRegisters, quint16(101), quint16(36));
        const QModbusResponse response = store.processRequest(1, request);
        QVERIFY(!response.isException());
    }

    void startsAndStopsSinglePortIndependently()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        const QString portId = document.ports.first().id;
        document.ports.first().profile.tcpPort = 15020;
        document.registers.append(
            ProjectFactory::createRegister(document.groups.first().id, 1));
        RuntimeService service;
        QSignalSpy spy(&service, &RuntimeService::portStateChanged);

        service.startPort(document, portId);
        QTRY_COMPARE_WITH_TIMEOUT(
            service.portState(portId), RuntimeState::Running, 3000);
        QVERIFY(spy.count() >= 2);

        service.stopPort(portId);
        QTRY_COMPARE(service.portState(portId), RuntimeState::Idle);
    }

    void reportsPerGroupAddressMapping()
    {
        QTcpServer portProbe;
        QVERIFY(portProbe.listen(QHostAddress::LocalHost, 0));
        const quint16 port = portProbe.serverPort();
        portProbe.close();

        ProjectDocument document = ProjectFactory::createEmpty();
        const QString portId = document.ports.first().id;
        document.ports.first().profile.tcpHost = QStringLiteral("127.0.0.1");
        document.ports.first().profile.tcpPort = port;

        RegisterGroup groupA = document.groups.first();
        groupA.name = QStringLiteral("组A");
        RegisterGroup groupB;
        groupB.id = QStringLiteral("group-b");
        groupB.name = QStringLiteral("组B");
        groupB.portId = portId;
        groupB.enabled = true;
        document.groups = {groupA, groupB};

        RegisterPoint holding = ProjectFactory::createRegister(groupA.id, 100);
        holding.registerCount = 4; // 100-103
        RegisterPoint input = ProjectFactory::createRegister(groupA.id, 200);
        input.storageType = StorageType::Input; // 输入寄存器
        input.readFunctionCode = 0x04;          // 运行时按功能码推导存储区
        RegisterPoint otherGroup = ProjectFactory::createRegister(groupB.id, 300);
        document.registers = {holding, input, otherGroup};

        RuntimeService service;
        QSignalSpy diagnosticsSpy(&service, &RuntimeService::portDiagnostics);
        service.startPort(document, portId);
        QTRY_COMPARE_WITH_TIMEOUT(service.portState(portId), RuntimeState::Running, 3000);

        QTRY_VERIFY_WITH_TIMEOUT([&]() {
            for (const auto &args : diagnosticsSpy)
            {
                if (args.at(1).toString().contains(QStringLiteral("分组映射「组A」")))
                {
                    return true;
                }
            }
            return false;
        }(), 2000);

        const auto groupLine = [&diagnosticsSpy](const QString &name) {
            for (const auto &args : diagnosticsSpy)
            {
                const QString message = args.at(1).toString();
                if (message.contains(QStringLiteral("分组映射「%1」").arg(name)))
                {
                    return message;
                }
            }
            return QString();
        };

        const QString lineA = groupLine(QStringLiteral("组A"));
        QVERIFY(!lineA.isEmpty());
        QVERIFY(lineA.contains(QStringLiteral("Holding S1[100-103]")));
        QVERIFY(lineA.contains(QStringLiteral("Input S1[200-200]")));
        QVERIFY(lineA.contains(QStringLiteral("2 点位")));

        const QString lineB = groupLine(QStringLiteral("组B"));
        QVERIFY(!lineB.isEmpty());
        QVERIFY(lineB.contains(QStringLiteral("S1[300-300]")));

        service.stopPort(portId);
        QTRY_COMPARE(service.portState(portId), RuntimeState::Idle);
    }

    void isolatesRegisterMapsBySlaveAddress()
    {
        QList<RegisterPoint> points;
        auto makePoint = [](quint8 slave, quint16 address, quint16 value) {
            RegisterPoint point;
            point.id = QStringLiteral("s%1_a%2").arg(slave).arg(address);
            point.groupId = QStringLiteral("g");
            point.slaveAddress = slave;
            point.address = address;
            point.registerCount = 1;
            point.enabled = true;
            point.storageType = StorageType::Holding;
            point.dataType = DataType::UInt16;
            point.currentValue = RegisterValue::fromUnsigned64(value, DataType::UInt16);
            return point;
        };
        points.append(makePoint(1, 100, 11));
        points.append(makePoint(2, 100, 22));

        ModbusRegisterStore store;
        store.build(points, StorageType::Holding);
        QCOMPARE(store.slaveAddresses().size(), 2);

        QVector<quint16> values;
        QVERIFY(store.read(1, QModbusDataUnit::HoldingRegisters, 100, 1, &values));
        QCOMPARE(values.at(0), quint16(11));
        QVERIFY(store.read(2, QModbusDataUnit::HoldingRegisters, 100, 1, &values));
        QCOMPARE(values.at(0), quint16(22));

        // 从站1/2 读同一地址应得到各自映射值
        const QModbusRequest request(QModbusPdu::ReadHoldingRegisters, quint16(100), quint16(1));
        const QModbusResponse response1 = store.processRequest(1, request);
        const QModbusResponse response2 = store.processRequest(2, request);
        QVERIFY(response1.isValid());
        QVERIFY(response2.isValid());
        QVERIFY(!response1.isException());
        QVERIFY(!response2.isException());
        QCOMPARE(response1.data().mid(1), QByteArray::fromHex("000B")); // 11
        QCOMPARE(response2.data().mid(1), QByteArray::fromHex("0016")); // 22

        // 未映射从站保持静默（无效响应）
        const QModbusResponse missing = store.processRequest(9, request);
        QVERIFY(!missing.isValid());
    }

};

REGISTER_TEST(ModbusRuntimeTest);

#include "test_modbus_runtime.moc"