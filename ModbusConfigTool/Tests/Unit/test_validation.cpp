#include "Domain/Validation/validation_service.h"
#include "Domain/Models/project_factory.h"
#include "Domain/Models/connection_port.h"
#include "test_registry.h"

#include <QTest>

class ValidationTest : public QObject
{
    Q_OBJECT

private slots:
    void rejectsOverlappingRanges()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        RegisterPoint first = ProjectFactory::createRegister(document.groups.first().id, 10);
        RegisterPoint second = ProjectFactory::createRegister(document.groups.first().id, 10);
        second.protocolKey = QStringLiteral("overlap_second");
        document.registers = {first, second};

        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(!result.success);
        QCOMPARE(result.code, QStringLiteral("address_overlap"));
    }

    void acceptsDuplicateProtocolKey()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        RegisterPoint first = ProjectFactory::createRegister(document.groups.first().id, 1);
        RegisterPoint second = ProjectFactory::createRegister(document.groups.first().id, 2);
        second.protocolKey = first.protocolKey;
        document.registers = {first, second};

        // 协议键允许重复，保持导入原文，不做自动改名。
        QVERIFY(ValidationService::validateProject(document).success);
    }

    void rejectsGroupBoundToMissingPort()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        document.groups.first().portId = QStringLiteral("no-such-port");
        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(!result.success);
        QCOMPARE(result.code, QStringLiteral("missing_port"));
    }

    void rejectsDuplicatePortId()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        ConnectionPort dup = document.ports.first();
        document.ports.append(dup);
        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(!result.success);
        QCOMPARE(result.code, QStringLiteral("duplicate_port"));
    }

    void rejectsNegativeCanvasCoordinate()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        document.groups.first().canvasX = -5;
        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(!result.success);
        QCOMPARE(result.code, QStringLiteral("invalid_canvas_coord"));
    }

    void acceptsEmptyPortId()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        document.groups.first().portId.clear();
        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(result.success);
    }

    void acceptsSameRegisterAddressOnDifferentSlaveAcrossGroups()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        const QString portId = document.ports.first().id;

        RegisterGroup first = document.groups.first();
        first.enabled = true;
        first.portId = portId;
        document.groups[0] = first;

        RegisterGroup second;
        second.id = QStringLiteral("group-slave-2");
        second.name = QStringLiteral("slave2_group");
        second.enabled = true;
        second.portId = portId;
        document.groups.append(second);

        RegisterPoint a = ProjectFactory::createRegister(first.id, 4112);
        a.slaveAddress = 1;
        a.registerCount = 2;
        a.dataType = DataType::Float32;
        RegisterPoint b = ProjectFactory::createRegister(second.id, 4112);
        b.slaveAddress = 2;
        b.registerCount = 2;
        b.dataType = DataType::Float32;
        b.protocolKey = QStringLiteral("other_key");
        document.registers = {a, b};

        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY2(result.success, qPrintable(result.message + result.detail));
    }

    void rejectsSameRegisterAddressOnSameSlaveAcrossEnabledGroups()
    {
        ProjectDocument document = ProjectFactory::createEmpty();
        const QString portId = document.ports.first().id;

        RegisterGroup first = document.groups.first();
        first.enabled = true;
        first.portId = portId;
        document.groups[0] = first;

        RegisterGroup second;
        second.id = QStringLiteral("group-same-slave");
        second.name = QStringLiteral("same_slave_group");
        second.enabled = true;
        second.portId = portId;
        document.groups.append(second);

        RegisterPoint a = ProjectFactory::createRegister(first.id, 4112);
        a.slaveAddress = 1;
        RegisterPoint b = ProjectFactory::createRegister(second.id, 4112);
        b.slaveAddress = 1;
        b.protocolKey = QStringLiteral("other_key");
        document.registers = {a, b};

        const OperationResult result = ValidationService::validateProject(document);
        QVERIFY(!result.success);
        QCOMPARE(result.code, QStringLiteral("address_overlap"));
    }
};

REGISTER_TEST(ValidationTest);

#include "test_validation.moc"
