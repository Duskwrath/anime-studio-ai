#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QSettings>
#include <QPalette>
#include <QStyleFactory>
#include "ui/mainwindow.h"
#ifdef STUDIO_UI_SMOKE
#include "../../tests/screen_smoke.h"
#endif
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#1b1e26"));
    palette.setColor(QPalette::WindowText, QColor("#f0f0f4"));
    palette.setColor(QPalette::Base, QColor("#1a1d26"));
    palette.setColor(QPalette::AlternateBase, QColor("#252832"));
    palette.setColor(QPalette::Text, QColor("#f0f0f4"));
    palette.setColor(QPalette::Button, QColor("#292c36"));
    palette.setColor(QPalette::ButtonText, QColor("#f0f0f4"));
    palette.setColor(QPalette::Highlight, QColor("#a58cf1"));
    palette.setColor(QPalette::HighlightedText, QColor("#17131e"));
    palette.setColor(QPalette::PlaceholderText, QColor("#9294a2"));
    app.setPalette(palette);
    app.setOrganizationName("AnimeStudioAI");
    app.setApplicationName("Anime Studio AI");
    app.setApplicationVersion("0.2.0");
    QFile theme(":/resources/theme.qss");
    if (theme.open(QIODevice::ReadOnly))
    {
        auto sheet = QString::fromUtf8(theme.readAll());
        const auto n = qBound(10, QSettings().value("appearance/fontSize", 13).toInt(), 20);
        const auto pos = sheet.indexOf("font-size: 13px;");
        if (pos >= 0)
            sheet.replace(pos, QString("font-size: 13px;").size(), QString("font-size: %1px;").arg(n));
        app.setStyleSheet(sheet);
    }
#ifdef STUDIO_UI_SMOKE
    if (app.arguments().contains("--ui-smoke"))
    {
        const int i = app.arguments().indexOf("--ui-smoke");
        return runUiSmoke(app, app.arguments().value(i + 1));
    }
#endif
    Studio::MainWindow window;
    window.show();
    return app.exec();
}
