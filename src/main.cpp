#include <QApplication>
#include <QLocale>
#include <QSqlDatabase>
#include <QMessageBox>
#include <QFontDatabase>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QPalette>
#include <QStyleFactory>
#include "MainWindow.h"
#include <QIcon>

/** Тёмная тема оболочки в стиле окна «Фильтр» из меню лупы.
 *  Окна чтения текста сохраняют бумажный фон собственными стилями. */
static void applyShellTheme()
{
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    // Цвета окна «Фильтр»
    const QColor shell(0x2c, 0x26, 0x20);
    const QColor shellList(0x1e, 0x1a, 0x16);
    const QColor shellFg(0xf0, 0xe6, 0xd6);
    const QColor shellSel(0x4a, 0x40, 0x34);
    const QColor shellButton(0x4a, 0x40, 0x34);
    const QColor shellBorder(0x6a, 0x5a, 0x48);
    const QColor shellAccent(0xe0, 0x90, 0x00);
    const QColor shellDisabled(0x8a, 0x7a, 0x68);

    QPalette p;
    p.setColor(QPalette::Window, shell);
    p.setColor(QPalette::WindowText, shellFg);
    p.setColor(QPalette::Base, shellList);
    p.setColor(QPalette::AlternateBase, shell);
    p.setColor(QPalette::ToolTipBase, shellList);
    p.setColor(QPalette::ToolTipText, shellFg);
    p.setColor(QPalette::Text, shellFg);
    p.setColor(QPalette::Button, shellButton);
    p.setColor(QPalette::ButtonText, shellFg);
    p.setColor(QPalette::BrightText, QColor(0xff, 0xf8, 0xe8));
    p.setColor(QPalette::Link, QColor(0xd4, 0xa8, 0x5a));
    p.setColor(QPalette::LinkVisited, shellAccent);
    p.setColor(QPalette::Highlight, shellSel);
    p.setColor(QPalette::HighlightedText, QColor(0xff, 0xf8, 0xe8));
    p.setColor(QPalette::PlaceholderText, shellDisabled);
    p.setColor(QPalette::Mid, shellBorder);
    p.setColor(QPalette::Dark, shellList);
    p.setColor(QPalette::Light, QColor(0x5a, 0x50, 0x44));

    // Неактивные и отключённые элементы
    for (int role = QPalette::Window; role <= QPalette::PlaceholderText; ++role) {
        const auto r = static_cast<QPalette::ColorRole>(role);
        const QColor c = p.color(QPalette::Active, r);
        p.setColor(QPalette::Inactive, r, c);
        p.setColor(QPalette::Disabled, r,
                   role == QPalette::WindowText || role == QPalette::Text
                       || role == QPalette::ButtonText
                       ? shellDisabled : c);
    }
    QApplication::setPalette(p);

    const QString tooltip = QStringLiteral(
        "QToolTip { background-color:#1e1a16; color:#f0e6d6; border:1px solid #6a5a48; padding:3px; }");
    qApp->setStyleSheet(tooltip);
}

static void loadBundledFonts()
{
    QStringList dirs;
    dirs << QStringLiteral("/usr/share/bibleapp/fonts");
    dirs << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/fonts");
    dirs << QCoreApplication::applicationDirPath() + QStringLiteral("/fonts");
    dirs << QStringLiteral("/home/workdir/artifacts/bibleapp/resources/fonts");

    for (const QString &dir : dirs) {
        QDir d(dir);
        if (!d.exists())
            continue;
        const QStringList files = d.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf")},
                                              QDir::Files);
        for (const QString &f : files) {
            const QString path = d.absoluteFilePath(f);
            const int id = QFontDatabase::addApplicationFont(path);
            if (id >= 0) {
                const QStringList families = QFontDatabase::applicationFontFamilies(id);
                qDebug() << "Font loaded:" << path << families;
            }
        }
    }
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("StronexBible"));
    QApplication::setApplicationName(QStringLiteral("StronexBible"));
    QApplication::setApplicationVersion(QStringLiteral("1.7.21"));
    QApplication::setApplicationDisplayName(QString::fromUtf8("StronexBible"));
    QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));

    // Одинаковый вид на всех системах, независимо от темы рабочего стола:
    // оболочка в стиле окна «Фильтр», окна чтения остаются бумажными
    applyShellTheme();

    loadBundledFonts();

    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        QMessageBox::critical(nullptr,
            QString::fromUtf8("Ошибка"),
            QString::fromUtf8(
                "Не найден драйвер SQLite.\n\n"
                "Выполните в терминале:\n"
                "sudo apt install libqt6sql6-sqlite"));
        return 1;
    }

    MainWindow window;
    window.setWindowIcon(QIcon(":/bibleapp.png"));
    window.show();
    return app.exec();
}
