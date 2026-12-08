QT += core gui widgets network serialbus serialport

CONFIG += c++17 warn_on
TEMPLATE = app
TARGET = ModbusConfigTool

INCLUDEPATH += $$PWD/Source

SOURCES += $$files($$PWD/Source/*.cpp, true)
HEADERS += $$files($$PWD/Source/*.h, true)
RESOURCES += $$PWD/Source/Resources/Resources.qrc

# Windows 可执行文件图标（资源管理器/任务栏）
win32: RC_ICONS += $$PWD/Source/Resources/app.ico

# All build outputs go under build/
DESTDIR = $$PWD/build/bin
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR = $$PWD/build/moc
RCC_DIR = $$PWD/build/rcc
UI_DIR = $$PWD/build/ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target