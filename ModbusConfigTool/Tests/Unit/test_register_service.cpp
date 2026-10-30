#include "Application/Project/project_service.h"
#include "Application/Registers/register_service.h"
#include "Domain/Models/project_factory.h"
#include "Infrastructure/Persistence/json_project_repository.h"
#include "test_registry.h"

#include <QTest>

class RegisterServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void copiesGroupDataAndIncrementsSlaveAddress()
    {
        JsonProjectRepository repository;
        ProjectService projectService(&repository);
        projectService.newProject();
        RegisterService service(&projectService);

        ProjectDocument document = projectService.document();
        RegisterGroup source;
        source.id = QStringLiteral("group-source");
        source.name = QStringLiteral("water_gy_shrm");
        source.color = QStringLiteral("#123456");
        source.description = QStringLiteral("由 CSV 导入：water_gy_shrm.csv");
        source.enabled = true;
        source.portId.clear();
        source.canvasX = 80;
        source.canvasY = 120;
        document.groups.append(source);

        RegisterPoint first = ProjectFactory::createRegister(source.id, 10);
        first.slaveAddress = 1;
        first.name = QStringLiteral("point_a");
        first.protocolKey = QStringLiteral("key_a");
        RegisterPoint second = ProjectFactory::createRegister(source.id, 20);
        second.slaveAddress = 1;
        second.name = QStringLiteral("point_b");
        second.protocolKey = QStringLiteral("key_b");
        document.registers.append(first);
        document.registers.append(second);
        projectService.editableDocument() = document;

        const OperationResult result = service.copyGroup(source.id);
        QVERIFY2(result.success, qPrintable(result.message + result.detail));

        const ProjectDocument &copiedDoc = projectService.document();
        QCOMPARE(copiedDoc.groups.size(), 3); // 默认分组 + source + copy

        const RegisterGroup *copiedGroup = nullptr;
        for (const RegisterGroup &group : copiedDoc.groups)
        {
            if (group.name == QStringLiteral("water_gy_shrm_2"))
            {
                copiedGroup = &group;
                break;
            }
        }
        QVERIFY(copiedGroup);
        QVERIFY(copiedGroup->id != source.id);
        QCOMPARE(copiedGroup->color, source.color);
        QCOMPARE(copiedGroup->description, source.description);
        QCOMPARE(copiedGroup->enabled, source.enabled);
        QCOMPARE(copiedGroup->portId, source.portId);
        QCOMPARE(copiedGroup->canvasX, source.canvasX + 40);
        QCOMPARE(copiedGroup->canvasY, source.canvasY + 40);
        QVERIFY(!copiedGroup->isDefault);

        QList<RegisterPoint> copiedPoints;
        for (const RegisterPoint &point : copiedDoc.registers)
        {
            if (point.groupId == copiedGroup->id)
            {
                copiedPoints.append(point);
            }
        }
        QCOMPARE(copiedPoints.size(), 2);
        QCOMPARE(copiedPoints.at(0).slaveAddress, quint8(2));
        QCOMPARE(copiedPoints.at(1).slaveAddress, quint8(2));
        QCOMPARE(copiedPoints.at(0).address, first.address);
        QCOMPARE(copiedPoints.at(1).address, second.address);
        QVERIFY(copiedPoints.at(0).id != first.id);
        QVERIFY(copiedPoints.at(1).id != second.id);
    }

    void keepsCopiedGroupEnabledWhenOnlySlaveAddressDiffers()
    {
        JsonProjectRepository repository;
        ProjectService projectService(&repository);
        projectService.newProject();
        RegisterService service(&projectService);

        ProjectDocument document = projectService.document();
        const QString portId = document.ports.first().id;

        RegisterGroup source;
        source.id = QStringLiteral("group-bound");
        source.name = QStringLiteral("bound_group");
        source.enabled = true;
        source.portId = portId;
        source.canvasX = 10;
        source.canvasY = 10;
        document.groups.append(source);

        RegisterPoint point = ProjectFactory::createRegister(source.id, 100);
        point.slaveAddress = 3;
        document.registers.append(point);
        projectService.editableDocument() = document;

        const OperationResult result = service.copyGroup(source.id);
        QVERIFY2(result.success, qPrintable(result.message + result.detail));

        const RegisterGroup *copiedGroup = nullptr;
        for (const RegisterGroup &group : projectService.document().groups)
        {
            if (group.name == QStringLiteral("bound_group_2"))
            {
                copiedGroup = &group;
                break;
            }
        }
        QVERIFY(copiedGroup);
        QCOMPARE(copiedGroup->portId, portId);
        // 从站 +1 后与原分组不再冲突，应保持启用
        QCOMPARE(copiedGroup->enabled, true);

        for (const RegisterPoint &item : projectService.document().registers)
        {
            if (item.groupId == copiedGroup->id)
            {
                QCOMPARE(item.slaveAddress, quint8(4));
            }
        }
    }
};

REGISTER_TEST(RegisterServiceTest);

#include "test_register_service.moc"
