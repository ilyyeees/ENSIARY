#include <QApplication>
#include <QStyleFactory>
#include <QDir>
#include <QStandardPaths>
#include <QMessageBox>
#include <QLocale>
#include <QTranslator>
#include <QLockFile>
#include "mainwindow.h"
#ifndef APP_NAME
#define APP_NAME "ENSIARY"
#endif
#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif
bool setupApplicationDirectories() {
    QDir appDir;
    QString dataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appDir.exists(dataPath)) {
        if (!appDir.mkpath(dataPath)) {
            QMessageBox::critical(nullptr, "ENSIARY - Error", 
                                "Failed to create application data directory.\n" +
                                dataPath);
            return false;
        }
    }
    return true;
}
void configureApplicationStyle(QApplication& app) {
    app.setApplicationName(APP_NAME);
    app.setApplicationVersion(APP_VERSION);
    app.setApplicationDisplayName(QStringLiteral(APP_NAME) + " - Library Management System");
    app.setOrganizationName("ENSIARY Development Team");
    app.setOrganizationDomain("ensiary.edu");
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette lightPalette;
    lightPalette.setColor(QPalette::Window, QColor(241, 245, 249));
    lightPalette.setColor(QPalette::WindowText, QColor(15, 23, 42));
    lightPalette.setColor(QPalette::Base, QColor(255, 255, 255));
    lightPalette.setColor(QPalette::AlternateBase, QColor(248, 250, 252));
    lightPalette.setColor(QPalette::ToolTipBase, QColor(255, 255, 255));
    lightPalette.setColor(QPalette::ToolTipText, QColor(15, 23, 42));
    lightPalette.setColor(QPalette::Text, QColor(15, 23, 42));
    lightPalette.setColor(QPalette::Button, QColor(15, 118, 110));
    lightPalette.setColor(QPalette::ButtonText, QColor(255, 255, 255));
    lightPalette.setColor(QPalette::BrightText, Qt::red);
    lightPalette.setColor(QPalette::Link, QColor(15, 118, 110));
    lightPalette.setColor(QPalette::Highlight, QColor(15, 118, 110));
    lightPalette.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    app.setPalette(lightPalette);
}
int main(int argc, char *argv[])
{    
    QApplication app(argc, argv);    
    app.setWindowIcon(QIcon(":/icon.png"));
    configureApplicationStyle(app);
    if (!setupApplicationDirectories()) {
        return -1;
    }
    const QString appDataPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QLockFile instanceLock(QDir(appDataPath).filePath("ENSIARY.instance.lock"));
    instanceLock.setStaleLockTime(30000);
    if (!instanceLock.tryLock(100)) {
        QMessageBox::warning(nullptr,
                             "ENSIARY - Already Running",
                             "Another ENSIARY instance is already using this data directory.\n\n"
                             "Close the other instance before starting ENSIARY again.");
        return 0;
    }
    QTranslator translator;
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString &locale : uiLanguages) {
        const QString baseName = "ENSIARY_" + QLocale(locale).name();
        if (translator.load(":/i18n/" + baseName)) {
            app.installTranslator(&translator);
            break;
        }
    }
    try {
        MainWindow window;
        window.show();
        return app.exec();
    }
    catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "ENSIARY - Critical Error", 
                            QString("An unexpected error occurred:\n%1\n\n"
                                   "The application will now exit.").arg(e.what()));
        return -1;
    }
    catch (...) {
        QMessageBox::critical(nullptr, "ENSIARY - Critical Error", 
                            "An unknown error occurred.\n"
                            "The application will now exit.");
        return -1;
    }
}
