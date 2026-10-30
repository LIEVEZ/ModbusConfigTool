#include "Domain/Values/value_converter.h"
#include "Domain/Models/domain_enums.h"
#include "test_registry.h"

#include <QTest>

class ValueConverterTest : public QObject
{
    Q_OBJECT

private slots:
    void convertsUnsigned32BigEndian()
    {
        const RegisterValue value = RegisterValue::fromUnsigned64(0x12345678,
                                                                   DataType::UInt32);
        const ConversionResult result = ValueConverter::toRegisters(value, Endian::Big);

        QVERIFY(result.result.success);
        QCOMPARE(result.registers, QVector<quint16>({0x1234, 0x5678}));
    }

    void roundTripsFloatLittleSwap()
    {
        const RegisterValue source = RegisterValue::fromFloating(12.5, DataType::Float32);
        const ConversionResult encoded = ValueConverter::toRegisters(source,
                                                                      Endian::LittleSwap);
        const ValueResult decoded = ValueConverter::fromRegisters(DataType::Float32,
                                                                   Endian::LittleSwap,
                                                                   encoded.registers);

        QVERIFY(decoded.result.success);
        QCOMPARE(decoded.value.toDouble(), 12.5);
    }

    void convertsUnsigned32BigSwap()
    {
        // ABCD -> BADC
        const RegisterValue value = RegisterValue::fromUnsigned64(0x12345678,
                                                                   DataType::UInt32);
        const ConversionResult result = ValueConverter::toRegisters(value, Endian::BigSwap);

        QVERIFY(result.result.success);
        QCOMPARE(result.registers, QVector<quint16>({0x3412, 0x7856}));

        const ValueResult decoded = ValueConverter::fromRegisters(DataType::UInt32,
                                                                   Endian::BigSwap,
                                                                   result.registers);
        QVERIFY(decoded.result.success);
        QCOMPARE(decoded.value.toUnsigned64(), quint64(0x12345678));
    }

    void roundTripsBcdBigAndLittle()
    {
        const RegisterValue source = RegisterValue::fromUnsigned64(1234, DataType::UInt16);

        const ConversionResult bigEncoded = ValueConverter::toRegisters(source, Endian::BigBcd);
        QVERIFY(bigEncoded.result.success);
        QCOMPARE(bigEncoded.registers, QVector<quint16>({0x1234}));

        const ValueResult bigDecoded = ValueConverter::fromRegisters(DataType::UInt16,
                                                                     Endian::BigBcd,
                                                                     bigEncoded.registers);
        QVERIFY(bigDecoded.result.success);
        QCOMPARE(bigDecoded.value.toUnsigned64(), quint64(1234));

        const ConversionResult litEncoded = ValueConverter::toRegisters(source, Endian::LittleBcd);
        QVERIFY(litEncoded.result.success);
        QCOMPARE(litEncoded.registers, QVector<quint16>({0x3412}));

        const ValueResult litDecoded = ValueConverter::fromRegisters(DataType::UInt16,
                                                                     Endian::LittleBcd,
                                                                     litEncoded.registers);
        QVERIFY(litDecoded.result.success);
        QCOMPARE(litDecoded.value.toUnsigned64(), quint64(1234));
    }

    void acceptsFloatAndDfloatAliases()
    {
        DataType type = DataType::UInt16;
        QVERIFY(dataTypeFromString(QStringLiteral("FLOAT"), &type));
        QCOMPARE(type, DataType::Float32);
        QVERIFY(dataTypeFromString(QStringLiteral("DFLOAT"), &type));
        QCOMPARE(type, DataType::Float64);
        QCOMPARE(dataTypeToString(DataType::Float32), QStringLiteral("FLOAT32"));
        QCOMPARE(dataTypeToString(DataType::Float64), QStringLiteral("FLOAT64"));
    }

    void parsesNewEndianModes()
    {
        Endian endian = Endian::Big;
        QVERIFY(endianFromString(QStringLiteral("BIGSWAP"), &endian));
        QCOMPARE(endian, Endian::BigSwap);
        QVERIFY(endianFromString(QStringLiteral("BIGBCD"), &endian));
        QCOMPARE(endian, Endian::BigBcd);
        QVERIFY(endianFromString(QStringLiteral("LITBCD"), &endian));
        QCOMPARE(endian, Endian::LittleBcd);
        QCOMPARE(endianToString(Endian::BigSwap), QStringLiteral("BIGSWAP"));
    }
};

REGISTER_TEST(ValueConverterTest);

#include "test_value_converter.moc"
