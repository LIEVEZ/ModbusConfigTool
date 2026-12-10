#include "Infrastructure/Persistence/csv_register_gateway_impl.h"
#include "Domain/Models/project_factory.h"
#include "Application/Registers/register_service.h"
#include "Application/Project/project_service.h"
#include "Infrastructure/Persistence/json_project_repository.h"
#include "test_registry.h"

#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTest>

class CsvGatewayTest : public QObject
{
    Q_OBJECT

private slots:
    void validatesMappingBeforeImport_data()
    {
        QTest::addColumn<QByteArray>("row");
        QTest::addColumn<int>("readCode");  // 负数表示该行应被拒绝
        QTest::newRow("input-without-read") << QByteArray("65535,p,UINT16,input,") << 4;
        QTest::newRow("coil-without-read") << QByteArray("0,p,BOOL,coil,") << 1;
        QTest::newRow("discrete-without-read") << QByteArray("0,p,BOOL,discrete,") << 2;
        QTest::newRow("matching-fields") << QByteArray("0,p,UINT16,input,0x04") << 4;
        QTest::newRow("conflicting-fields") << QByteArray("0,p,UINT16,input,0x03") << -1;
        QTest::newRow("invalid-storage") << QByteArray("0,p,UINT16,typo,") << -1;
        QTest::newRow("invalid-read") << QByteArray("0,p,UINT16,input,bad") << -1;
        QTest::newRow("address-too-large") << QByteArray("65536,p,UINT16,holding,3") << -1;
        QTest::newRow("range-too-large") << QByteArray("65535,p,UINT32,holding,3") << -1;
    }

    void validatesMappingBeforeImport()
    {
        QFETCH(QByteArray, row);
        QFETCH(int, readCode);
        QTemporaryDir directory;
        QFile file(directory.filePath(QStringLiteral("points.csv")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("address,name,data_type,storage_type,read\n" + row + '\n');
        file.close();

        const auto imported = CsvRegisterGatewayImpl().importFile(file.fileName(), ProjectFactory::createEmpty());
        if (readCode < 0)
        {
            QVERIFY(!imported.result.success);
            QVERIFY(imported.result.message.contains(QStringLiteral("2")));
            return;
        }
        QVERIFY2(imported.result.success, qPrintable(imported.result.message));
        QCOMPARE(imported.registers.size(), 1);
        QCOMPARE(int(imported.registers.first().readFunctionCode), readCode);
        if (readCode == 4)
        {
            QCOMPARE(imported.registers.first().storageType, StorageType::Input);
        }
    }

    void exportsAndImportsQuotedText()
    {
        QTemporaryDir directory;
        ProjectDocument document = ProjectFactory::createEmpty();
        RegisterPoint point = ProjectFactory::createRegister(document.groups.first().id, 0);
        point.name = QStringLiteral("温度,主通道");
        point.protocolKey = QStringLiteral("temperature_main");
        document.registers.append(point);
        CsvRegisterGatewayImpl gateway;
        const QString path = directory.filePath(QStringLiteral("points.csv"));

        QVERIFY(gateway.exportFile(path, document).success);
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());

        QVERIFY(imported.result.success);
        QCOMPARE(imported.registers.size(), 1);
        QCOMPARE(imported.registers.first().name, QStringLiteral("温度,主通道"));
    }

            void keepsProtocolKeyExactlyWithoutSuffix()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("dup_key.csv"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream stream(&file);
        stream.setCodec("UTF-8");
        stream << "slave_addr,start_addr,quantity,name,data_type,encode_mode,offset,precision,unit, read,write,protocol_key,upload,label\n";
        stream << "1,525,2,计划功率10结束时间年月日,UINT32,LITSWAP,0,1,,0x03,0x10,endTimeYmd,TRUE,emsData\n";
        stream << "1,625,2,计划功率11结束时间年月日,UINT32,LITSWAP,0,1,,0x03,0x10,endTimeYmd,TRUE,emsData\n";
        stream.flush();
        file.close();

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success, qPrintable(imported.result.message));
        QCOMPARE(imported.registers.size(), 2);
        QCOMPARE(imported.registers.at(0).protocolKey, QStringLiteral("endTimeYmd"));
        QCOMPARE(imported.registers.at(1).protocolKey, QStringLiteral("endTimeYmd"));
    }
    void keepsEmptyProtocolKeyAndWriteCode()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("empty_key.csv"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream stream(&file);
        stream.setCodec("UTF-8");
        stream << "slave_addr,start_addr,quantity,name,data_type,encode_mode,offset,precision,unit, read,write,protocol_key,upload,label\n";
        stream << "1,115,1,总运行模式,UINT16,BIG,0,1,,0x04,, ,TRUE,emsData\n";
        stream.flush();
        file.close();

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success, qPrintable(imported.result.message));
        QCOMPARE(imported.registers.size(), 1);
        const RegisterPoint &point = imported.registers.first();
        QCOMPARE(point.address, quint16(115));
        QVERIFY(point.protocolKey.trimmed().isEmpty());
        QCOMPARE(point.writeFunctionCode, 0);
        QCOMPARE(point.readFunctionCode, quint8(4));
    }
    void importsEnergyStyleCsvAliases()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("energy_like.csv"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("\xEF\xBB\xBF");
        QTextStream stream(&file);
        stream.setCodec("UTF-8");
        stream << "slave_addr,start_addr,quantity,name,data_type,encode_mode,offset,precision,unit, read,write,protocol_key,upload,label\n";
        stream << "1,101,1,pcsActivePower,INT16,BIG,0,10,,0x04,,pcsActivePowerSum,TRUE,emsData\n";
        stream.flush();
        file.close();

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success, qPrintable(imported.result.message));
        QCOMPARE(imported.registers.size(), 1);
        const RegisterPoint &point = imported.registers.first();
        QCOMPARE(point.slaveAddress, quint8(1));
        QCOMPARE(point.address, quint16(101));
        QCOMPARE(point.protocolKey, QStringLiteral("pcsActivePowerSum"));
        QCOMPARE(point.dataType, DataType::Int16);
        QCOMPARE(point.endian, Endian::Big);
        QCOMPARE(point.readFunctionCode, quint8(4));
        QCOMPARE(point.storageType, StorageType::Input);
        QCOMPARE(point.label, QStringLiteral("emsData"));
        QCOMPARE(point.precision, 10);
    }

    void importsEnergyGtYhsIfPresent()
    {
        const QString path = QStringLiteral("E:/04_Git/01_github/ModbusConfigTool/energy_gt_yhs.csv");
        if (!QFile::exists(path))
        {
            QSKIP("energy_gt_yhs.csv not found");
        }

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success,
                 qPrintable(imported.result.message + QLatin1Char(' ') + imported.result.detail));
        QVERIFY(imported.registers.size() >= 300);

        int emptyProtocolKeys = 0;
        for (const RegisterPoint &point : imported.registers)
        {
            if (point.protocolKey.trimmed().isEmpty())
            {
                ++emptyProtocolKeys;
                QCOMPARE(point.writeFunctionCode, 0);
            }
        }
        QVERIFY(emptyProtocolKeys > 0);
    }

    void importsQuotedMultiLineCells()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("multiline_cells.csv"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream stream(&file);
        stream.setCodec("UTF-8");
        // 引号内的换行（description 说明文字跨多个物理行）与转义引号都应被正确解析。
        // 注意：QTextStream << const char* 按 Latin-1 解读，含中文的行必须用 QStringLiteral 包装。
        stream << "slave_addr,start_addr,quantity,name,description,data_type,encode_mode,offset,precision,unit, read,write,protocol_key,upload,label\n";
        stream << QStringLiteral("0,12288,1,变频器运行状态,\"0001 正转运行\n0002 反转运行\n0003 停机\",UINT16,BIG,,,,0x03,0x06,statusWord,TRUE,data\n");
        stream << QStringLiteral("0,32768,1,变频器故障,\"0 无故障\n1 保留\n2 加速过电流\n40 快速限流超时故障\",UINT16,BIG,,,,0x03,0x06,faultCode,TRUE,data\n");
        stream << QStringLiteral("0,8192,1,\"控制命令 ： \"\"cmd\"\"\",\"  值：\"\"forwardRun\"\"\n  值：\"\"reset\"\"\",UINT16,BIG,,,,0x03,0x06,,,\n");
        stream.flush();
        file.close();

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success,
                 qPrintable(imported.result.message + QLatin1Char(' ') + imported.result.detail));
        QCOMPARE(imported.registers.size(), 3);
        QCOMPARE(imported.registers.at(0).name, QStringLiteral("变频器运行状态"));
        QCOMPARE(imported.registers.at(0).protocolKey, QStringLiteral("statusWord"));
        QCOMPARE(imported.registers.at(0).slaveAddress, quint8(1)); // 0 回落为 1
        QCOMPARE(imported.registers.at(1).name, QStringLiteral("变频器故障"));
        QCOMPARE(imported.registers.at(1).protocolKey, QStringLiteral("faultCode"));
        QCOMPARE(imported.registers.at(2).name, QStringLiteral("控制命令 ： \"cmd\""));
        QVERIFY(imported.registers.at(2).protocolKey.trimmed().isEmpty());
    }

    void importsInverterCfgIfPresent()
    {
        // 实测文件：多行 description 单元格 + 转义引号，曾触发"第 9 行列数不匹配"
        const QString path = QStringLiteral(
            "E:/06_Project/04_EdgeGateway/02_Program/linux_edge_gateway/Source/ConfigFile/"
            "ModbusRtuCfg/InverterCfg/inverter_gy_inv_sdlJld6000x.csv");
        if (!QFile::exists(path))
        {
            QSKIP("inverter_gy_inv_sdlJld6000x.csv not found");
        }

        CsvRegisterGatewayImpl gateway;
        const CsvImportResult imported = gateway.importFile(path, ProjectFactory::createEmpty());
        QVERIFY2(imported.result.success,
                 qPrintable(imported.result.message + QLatin1Char(' ') + imported.result.detail));
        QCOMPARE(imported.registers.size(), 16); // 文件共 16 条记录（含 6 条多行 description）
        QCOMPARE(imported.registers.at(0).name, QStringLiteral("运行频率"));
        QCOMPARE(imported.registers.at(0).slaveAddress, quint8(1)); // 0 回落为 1
        for (const RegisterPoint &point : imported.registers)
        {
            if (point.protocolKey == QStringLiteral("statusWord"))
            {
                QCOMPARE(point.name, QStringLiteral("变频器运行状态"));
                QCOMPARE(point.address, quint16(12288));
            }
            if (point.protocolKey == QStringLiteral("faultCode"))
            {
                QCOMPARE(point.name, QStringLiteral("变频器故障"));
            }
        }
    }

    void importIntoGroupForcesGroupId()
    {
        JsonProjectRepository repository;
        ProjectService projectService(&repository);
        projectService.newProject();
        RegisterService service(&projectService);
        const QString groupId = projectService.document().groups.first().id;

        CsvImportResult imported;
        RegisterPoint a = ProjectFactory::createRegister(groupId, 0);
        a.protocolKey = QStringLiteral("k_a");
        RegisterPoint b = ProjectFactory::createRegister(groupId, 1);
        b.protocolKey = QStringLiteral("k_b");
        imported.registers = {a, b};
        imported.result = OperationResult::ok();

        const OperationResult result = service.importCsvIntoGroup(groupId, imported, false);
        QVERIFY2(result.success, qPrintable(result.message));
        for (const RegisterPoint &point : projectService.document().registers)
        {
            QCOMPARE(point.groupId, groupId);
        }
        QCOMPARE(projectService.document().registers.size(), 2);
    }
};

REGISTER_TEST(CsvGatewayTest);

#include "test_csv_gateway.moc"
