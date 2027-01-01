#include "ui/MainWindow.h"
#include "ui/common/PopupWindowHeader.h"

#include <QApplication>
#include <QDir>
#include <QGuiApplication>
#include <QSettings>
#include <QTranslator>

int main(int argc, char* argv[]) {
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Advanced-PLM"));
    app.setOrganizationName(QStringLiteral("AdvancedPLM"));

    // Clear Fontconfig explicit styleName (e.g. "Regular"/"Book") so Qt 6 honors setBold(true) app-wide
    QFont baseFont = app.font();
    if (!baseFont.styleName().isEmpty()) {
        baseFont.setStyleName(QString());
        app.setFont(baseFont);
    }
    app.setApplicationVersion(QStringLiteral(PLM_APP_VERSION));

    QSettings settings(QStringLiteral("AdvancedPLM"), QStringLiteral("AdvancedPLM"));
    const QString language = settings.value(QStringLiteral("ui/language"), QStringLiteral("en_US")).toString();

    QTranslator translator;
    if (language == QLatin1String("pt_BR")) {
        if (translator.load(QStringLiteral(":/i18n/advanced_plm_pt_BR.qm"))) {
            app.installTranslator(&translator);
        }
    }

    plm::installGlobalPopupHeaderFilter(&app);

    plm::MainWindow win;
    win.show();

    if (argc > 1) {
        const QString argPath = QString::fromLocal8Bit(argv[1]);
        if (QDir(argPath).exists()) {
            win.openWorkspacePath(argPath);
        }
    }

    return app.exec();
}
