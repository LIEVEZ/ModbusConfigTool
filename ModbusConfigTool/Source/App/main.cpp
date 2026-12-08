#include "Views/Main/main_window.h"
#include "App/application_composition_root.h"

#include <QApplication>
#include <QFile>
#include <QIcon>

namespace
{
QIcon loadAppIcon()
{
    // 多尺寸 PNG（Qt 内建支持）避免依赖 imageformats 插件
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256})
    {
        icon.addFile(QStringLiteral(":/icons/app_%1.png").arg(size));
    }
    return icon;
}

QString loadStyleSheet()
{
    const QStringList paths = {
        QStringLiteral(":/styles/base.qss"),
        QStringLiteral(":/styles/controls.qss"),
        QStringLiteral(":/styles/tables.qss"),
        QStringLiteral(":/styles/dialogs.qss")
    };
    QString styleSheet;

    for (const QString &path : paths)
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            styleSheet += QString::fromUtf8(file.readAll());
        }
    }
    return styleSheet;
}
}

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    application.setApplicationName(QStringLiteral("ModbusConfigTool"));
    application.setOrganizationName(QStringLiteral("LIEVE"));
    application.setWindowIcon(loadAppIcon());
    application.setStyleSheet(loadStyleSheet());

    ApplicationCompositionRoot compositionRoot;
    MainWindow *window = compositionRoot.createMainWindow();
    window->show();
    const int result = application.exec();
    delete window;
    return result;
}
