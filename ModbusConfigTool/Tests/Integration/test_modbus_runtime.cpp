#include "Application/Runtime/runtime_service.h"
#include "Domain/Models/project_factory.h"
#include "Infrastructure/Modbus/modbus_register_store.h"
#include "Infrastructure/Modbus/modbus_runtime_worker.h"
#include "ViewModels/Main/main_window_view_model.h"
#include "test_registry.h"

#include <QTemporaryDir>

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
    void wrongTypeCannotChangeAdjacentPoint()
    {
        ServerProfile profile;
        profile.tcpPort = 0;
        RegisterPoint first = ProjectFactory::createRegister(QStringLiteral("g"), 0);
        RegisterPoint second = ProjectFactory::createRegister(first.groupId, 1);
        first.currentValue = RegisterValue::fromUnsigned64(11, DataType::UInt16);
        second.currentValue = RegisterValue::fromUnsigned64(22, DataType::UInt16);

        ModbusRuntimeWorker worker;
        QSignalSpy started(&worker, &ModbusRuntimeWorker::started);
        worker.start(profile, {first, second}, {});
        QCOMPARE(started.count(), 1);
        QHash<QString, quint64> values;
        connect(&worker, &ModbusRuntimeWorker::valueChanged, this,
                [&values](const QString &id, const RegisterValue &value) { values[id] = value.toUnsigned64(); });
        worker.writePoint(first.id, RegisterValue::fromUnsigned64(0x10002, DataType::UInt32));
        worker.refreshValues();
        QCOMPARE(values.value(first.id), quint64(11));
        QCOMPARE(values.value(second.id), quint64(22));
        worker.stop();
    }

    void incompatibleManualValueIsNotSaved()
    {
        MainWindowViewModel model;
        RegisterPoint point = ProjectFactory::createRegister(model.document().groups.first().id, 0);
        point.currentValue = RegisterValue::fromUnsigned64(7, DataType::UInt16);
        QVERIFY(model.addRegister(point).success);
        const auto wide = RegisterValue::fromUnsigned64(70000, DataType::UInt32);
        model.writePoint(point.id, wide);
        QCOMPARE(model.document().registers.first().currentValue.toUnsigned64(), quint64(7));
        model.writePoints({qMakePair(point.id, wide)});
        QCOMPARE(model.document().registers.first().currentValue.toUnsigned64(), quint64(7));
    }

    void projectReplacementStopsOldPort_data()
    {
        QTest::addColumn<bool>("reopen");
        QTest::newRow("new") << false;
        QTest::newRow("open-same-ids") << true;
    }

    void projectReplacementStopsOldPort()
    {
        QFETCH(bool, reopen);
        MainWindowViewModel model;
        ConnectionPort port = model.document().ports.first();
        port.profile.tcpPort = 0;
        QVERIFY(model.updatePort(port).success);
        RegisterPoint point = ProjectFactory::createRegister(model.document().groups.first().id, 0);
        point.currentValue = RegisterValue::fromUnsigned64(7, DataType::UInt16);
        QVERIFY(model.addRegister(point).success);
        QTemporaryDir dir;
        const QString saved = dir.filePath(QStringLiteral("project.mctproj"));
        QVERIFY(model.saveProject(saved).success);
        model.startPort(port.id);
        QTRY_COMPARE_WITH_TIMEOUT(model.portState(port.id), RuntimeState::Running, 3000);
        QVERIFY(!model.openProject(dir.filePath(QStringLiteral("missing.mctproj"))).success);
        QCOMPARE(model.portState(port.id), RuntimeState::Running);

        model.writePoint(point.id, RegisterValue::fromUnsigned64(99, DataType::UInt16));
        if (reopen)
        {
            QVERIFY(model.openProject(saved).success);
        }
        else
        {
            model.newProject();
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(model.portState(port.id), RuntimeState::Idle);
        QVERIFY(!model.isDirty());
        if (reopen)
        {
            QCOMPARE(model.document().registers.first().currentValue.toUnsigned64(), quint64(7));
        }
        model.removeRecentFile(saved);
    }

    void coilWritesReachDocument_data()
    {
        QTest::addColumn<int>("count");
        QTest::newRow("single-coil") << 1;
        QTest::newRow("multiple-coils") << 2;
    }

    void coilWritesReachDocument()
    {
        QFETCH(int, count);
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        MainWindowViewModel model;
        ConnectionPort port = model.document().ports.first();
        port.profile.tcpPort = probe.serverPort();
        probe.close();
        QVERIFY(model.updatePort(port).success);
        for (int i = 0; i < count; ++i)
        {
            auto point = ProjectFactory::createRegister(model.document().groups.first().id, quint16(i));
            point.storageType = StorageType::Coil;
            point.readFunctionCode = 1;
            QVERIFY(model.addRegister(point).success);
        }
        model.startPort(port.id);
        QTRY_COMPARE_WITH_TIMEOUT(model.portState(port.id), RuntimeState::Running, 3000);
        QModbusTcpClient client;
        client.setConnectionParameter(QModbusDevice::NetworkAddressParameter, port.profile.tcpHost);
        client.setConnectionParameter(QModbusDevice::NetworkPortParameter, port.profile.tcpPort);
        QVERIFY(client.connectDevice());
        QTRY_COMPARE_WITH_TIMEOUT(client.state(), QModbusDevice::ConnectedState, 1000);
        const QModbusDataUnit coils(QModbusDataUnit::Coils, 0, QVector<quint16>(count, 1));
        QModbusReply *reply = client.sendWriteRequest(coils, 1);
        QVERIFY(reply);
        QTRY_VERIFY_WITH_TIMEOUT(reply->isFinished(), 1000);
        QCOMPARE(reply->error(), QModbusDevice::NoError);
        for (int i = 0; i < count; ++i)
        {
            QTRY_COMPARE_WITH_TIMEOUT(model.document().registers.at(i).currentValue.toUnsigned64(),
                                      quint64(1), 1000);
        }
    }

    void acceptsFullSizeBitOperations_data()
    {
        QTest::addColumn<int>("code");
        QTest::newRow("coil-read") << 1;
        QTest::newRow("discrete-read") << 2;
        QTest::newRow("coil-write") << 15;
    }

    void acceptsFullSizeBitOperations()
    {
        QFETCH(int, code);
        ModbusRegisterStore store;
        const StorageType storage = code == 2 ? StorageType::Discrete : StorageType::Coil;
        QList<RegisterPoint> points;
        for (int i = 0; i < 2000; ++i)
        {
            RegisterPoint point = ProjectFactory::createRegister(QStringLiteral("g"), quint16(i));
            point.storageType = storage;
            points.append(point);
        }
        store.build(points, storage);
        if (code == 15)
        {
            const QVector<quint16> on(1968, 1);
            QVERIFY(store.write(1, QModbusDataUnit::Coils, 0, on));
            quint16 last = 0;
            QVERIFY(store.readOne(1, QModbusDataUnit::Coils, 1967, &last));
            QCOMPARE(last, quint16(1));
            QVERIFY(!store.write(1, QModbusDataUnit::Coils, 0, QVector<quint16>(1969, 1)));
        }
        else
        {
            const auto fc = code == 1 ? QModbusPdu::ReadCoils : QModbusPdu::ReadDiscreteInputs;
            const auto response = store.processRequest(1, QModbusRequest(fc, quint16(0), quint16(2000)));
            QVERIFY(response.isValid() && !response.isException());
            QCOMPARE(response.data().size(), 251); // 长度字节 + 250 字节位数据
            QVERIFY(store.processRequest(1, QModbusRequest(fc, quint16(0), quint16(2001))).isException());
        }
    }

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