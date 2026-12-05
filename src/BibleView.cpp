#include <QUrl>
#include <QPixmap>
#include <QImage>
#include <QPair>
#include <functional>
#include <QApplication>
#include <QClipboard>
#include <QTextDocument>
#include <QCursor>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QDir>
#include <QHash>
#include <QUrlQuery>
#include <algorithm>
#include <QVector>
#include "BibleView.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QListView>
#include <QStandardItem>
#include <QFrame>
#include <QAbstractItemView>
#include <QFontComboBox>
#include <QStyle>
#include <QPainter>
#include <QtMath>
#include <QPaintEvent>
#include <QTabWidget>
#include <QFontDatabase>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>
#include <QMainWindow>
#include <QSize>
#include <QWidget>
#include <QEasingCurve>
#include <QWheelEvent>
#include <QPropertyAnimation>
#include <QAbstractAnimation>
#include <QGraphicsOpacityEffect>
#include <QScroller>
#include <QScrollerProperties>
#include <QLabel>
#include <QSizePolicy>
#include <QPushButton>
#include <QLineEdit>
#include <QEvent>
#include <QResizeEvent>
#include <QPalette>
#include <QColor>
#include <QListWidget>
#include <QSet>
#include <QSplitter>
#include <QTimer>
#include <QMenu>
#include <QListWidgetItem>
#include <QDialogButtonBox>
#include <QDialog>
#include <QCursor>
#include <QClipboard>
#include <QApplication>
#include <QGuiApplication>
#include <QAction>
#include <QTextCursor>
#include <QScrollBar>
#include <QScreen>
#include <QTextEdit>
#include <QColor>
#include <QHash>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>

static QSettings &appSettings()
{
    static QSettings *s = nullptr;
    if (!s) {
        const QString dir = QDir::homePath() + QStringLiteral("/.config/bibleapp");
        QDir().mkpath(dir);
        s = new QSettings(dir + QStringLiteral("/ui.ini"), QSettings::IniFormat);
        s->setFallbacksEnabled(false);
    }
    return *s;
}

static void savePanelState(BibleView *view);

static void savePanelState(BibleView *view)
{
    if (!view || view->settingsSaveBlocked())
        return;
    QString key = QStringLiteral("panel/left");
    if (view->objectName() == QLatin1String("panelRight"))
        key = QStringLiteral("panel/right");
    QSettings &st = appSettings();
    st.setValue(key + QStringLiteral("/fontSize"), view->fontSize());
    st.setValue(key + QStringLiteral("/fontFamily"), view->fontFamily());
    if (view->module()) {
        st.setValue(key + QStringLiteral("/module"), view->module()->name());
        st.setValue(key + QStringLiteral("/book"), view->currentBook());
        st.setValue(key + QStringLiteral("/chapter"), view->currentChapter());
    }
    if (view->contentSplitter()) {
        const QList<int> sizes = view->contentSplitter()->sizes();
        if (sizes.size() >= 2 && sizes[0] + sizes[1] > 100) {
            st.setValue(key + QStringLiteral("/splitText"), sizes[0]);
            st.setValue(key + QStringLiteral("/splitSide"), sizes[1]);
        }
    }
    st.sync();
}

#include <QKeyEvent>
#include <QTextCursor>
#include <QScrollBar>
#include <QScreen>
#include <QTextEdit>
#include <QColor>
#include <QMessageBox>

static QStringList parallelRefs(int book, int chapter, int verse)
{
    QString key = QString("%1:%2:%3").arg(book).arg(chapter).arg(verse);
    static QHash<QString, QStringList> map;
    if (map.isEmpty()) {
        map["1:1:1"] = {QString::fromUtf8("Ин 1:1–3"), QString::fromUtf8("Евр 11:3")};
        map["1:1:3"] = {QString::fromUtf8("2 Кор 4:6")};
        map["43:1:1"] = {QString::fromUtf8("Быт 1:1"), QString::fromUtf8("1 Ин 1:1–2")};
        map["43:1:12"] = {QString::fromUtf8("Рим 8:14–16"), QString::fromUtf8("Гал 3:26")};
        map["19:1:1"] = {QString::fromUtf8("Иер 17:7–8")};
        map["19:1:3"] = {QString::fromUtf8("Иер 17:8")};
    }
    return map.value(key);
}


/** QComboBox, который всегда открывает список прямо под собой */
class AnchoredComboBox : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void showPopup() override
    {
        // Больше видимых строк — длинный список книг Библии
        if (maxVisibleItems() < 25)
            setMaxVisibleItems(25);

        QComboBox::showPopup();

        QAbstractItemView *v = view();
        if (v) {
            v->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            v->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            // убедиться, что можно доскроллить до последнего пункта
            if (v->model() && v->model()->rowCount() > 0) {
                // не прыгаем — только политика скролла
            }
        }

        QWidget *popup = this->findChild<QFrame *>();
        if (!popup) {
            if (v)
                popup = v->window();
        }
        if (!popup)
            return;

        // Ширина не меньше комбобокса
        const int w = qMax(popup->width(), width());
        // Не принудительно move() вниз — Qt сам учитывает край экрана.
        // Только подогнать ширину, сохранив позицию, выбранную Qt.
        if (popup->width() < w)
            popup->resize(w, popup->height());

        // Если попап всё же ушёл за низ экрана — поднять
        const QRect screen = popup->screen() ? popup->screen()->availableGeometry()
                                             : QRect();
        if (screen.isValid()) {
            QRect g = popup->geometry();
            if (g.bottom() > screen.bottom()) {
                g.moveBottom(screen.bottom() - 4);
                popup->setGeometry(g);
            }
            if (g.top() < screen.top()) {
                g.moveTop(screen.top() + 4);
                popup->setGeometry(g);
            }
            // если всё ещё не влазит — уменьшить высоту, скролл внутри
            g = popup->geometry();
            if (g.height() > screen.height() - 20) {
                g.setHeight(screen.height() - 20);
                g.moveTop(screen.top() + 10);
                popup->setGeometry(g);
            }
        }
    }
};


// Плавная прокрутка колёсиком мыши для QTextBrowser

// ---------------------------------------------------------------------------
// Ссылки на стихи в сносках → все переводы
// ---------------------------------------------------------------------------

static QString normalizeRuBookAlias(QString s)
{
    s = s.trimmed();
    s.replace(QChar(0x00A0), QLatin1Char(' '));
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    // убрать точку в конце «Притч.»
    if (s.endsWith(QLatin1Char('.')))
        s.chop(1);
    s = s.trimmed();
    const QString low = s.toLower();

    static const struct { const char *key; const char *name; } kMap[] = {
        {"быт", "Бытие"}, {"бытие", "Бытие"},
        {"исх", "Исход"}, {"исход", "Исход"},
        {"лев", "Левит"}, {"левит", "Левит"},
        {"чис", "Числа"}, {"числа", "Числа"},
        {"втор", "Второзаконие"}, {"второзаконие", "Второзаконие"},
        {"нав", "Иисус Навин"}, {"ис.нав", "Иисус Навин"},
        {"суд", "Судьи"}, {"судьи", "Судьи"},
        {"руф", "Руфь"}, {"руфь", "Руфь"},
        {"1 цар", "1 Царств"}, {"2 цар", "2 Царств"}, {"3 цар", "3 Царств"}, {"4 цар", "4 Царств"},
        {"1 пар", "1 Паралипоменон"}, {"2 пар", "2 Паралипоменон"},
        {"езд", "Ездра"}, {"ездра", "Ездра"},
        {"неем", "Неемия"}, {"неемия", "Неемия"},
        {"есф", "Есфирь"}, {"есфирь", "Есфирь"},
        {"иов", "Иов"},
        {"пс", "Псалтирь"}, {"псалом", "Псалтирь"}, {"псалтирь", "Псалтирь"}, {"пс.", "Псалтирь"},
        {"притч", "Притчи"}, {"прит", "Притчи"}, {"притчи", "Притчи"},
        {"еккл", "Екклесиаст"}, {"екклесиаст", "Екклесиаст"},
        {"песн", "Песнь Песней"}, {"песнь", "Песнь Песней"},
        {"ис", "Исаия"}, {"исаия", "Исаия"}, {"ис.", "Исаия"},
        {"иер", "Иеремия"}, {"иеремия", "Иеремия"},
        {"плач", "Плач Иеремии"},
        {"иез", "Иезекииль"}, {"иезекииль", "Иезекииль"},
        {"дан", "Даниил"}, {"даниил", "Даниил"},
        {"ос", "Осия"}, {"осия", "Осия"},
        {"иоил", "Иоиль"}, {"иоиль", "Иоиль"},
        {"ам", "Амос"}, {"амос", "Амос"},
        {"авд", "Авдий"}, {"авдий", "Авдий"},
        {"ион", "Иона"}, {"иона", "Иона"},
        {"мих", "Михей"}, {"михей", "Михей"},
        {"наум", "Наум"},
        {"авв", "Аввакум"}, {"аввакум", "Аввакум"},
        {"соф", "Софония"}, {"софония", "Софония"},
        {"агг", "Аггей"}, {"аггей", "Аггей"},
        {"зах", "Захария"}, {"захария", "Захария"},
        {"мал", "Малахия"}, {"малахия", "Малахия"},
        {"мф", "От Матфея"}, {"матф", "От Матфея"}, {"матфей", "От Матфея"}, {"от матфея", "От Матфея"},
        {"мк", "От Марка"}, {"марк", "От Марка"}, {"от марка", "От Марка"},
        {"лк", "От Луки"}, {"лук", "От Луки"}, {"луки", "От Луки"}, {"от луки", "От Луки"},
        {"ин", "От Иоанна"}, {"иоан", "От Иоанна"}, {"от иоанна", "От Иоанна"},
        {"деян", "Деяния"}, {"деяния", "Деяния"},
        {"иак", "Иакова"}, {"иаков", "Иакова"},
        {"1 пет", "1-е Петра"}, {"2 пет", "2-е Петра"},
        {"1 ин", "1-е Иоанна"}, {"2 ин", "2-е Иоанна"}, {"3 ин", "3-е Иоанна"},
        {"иуд", "Иуды"}, {"иуда", "Иуды"},
        {"рим", "К Римлянам"}, {"римлянам", "К Римлянам"},
        {"1 кор", "1-е Коринфянам"}, {"2 кор", "2-е Коринфянам"},
        {"кор", "1-е Коринфянам"},
        {"гал", "К Галатам"}, {"галатам", "К Галатам"},
        {"еф", "К Ефесянам"}, {"ефес", "К Ефесянам"}, {"ефесянам", "К Ефесянам"},
        {"флп", "К Филиппийцам"}, {"филип", "К Филиппийцам"},
        {"кол", "К Колоссянам"}, {"колос", "К Колоссянам"}, {"колоссянам", "К Колоссянам"},
        {"1 фес", "1-е Фессалоникийцам"}, {"2 фес", "2-е Фессалоникийцам"},
        {"1 тим", "1-е Тимофею"}, {"2 тим", "2-е Тимофею"},
        {"тит", "К Титу"}, {"титу", "К Титу"},
        {"флм", "К Филимону"}, {"филимон", "К Филимону"},
        {"евр", "К Евреям"}, {"евреям", "К Евреям"},
        {"откр", "Откровение"}, {"откровение", "Откровение"}, {"апок", "Откровение"},
        {"прем", "Премудрость Соломона"}, {"сир", "Премудрость Сираха"},
        {"тов", "Товит"}, {"иудиф", "Иудифь"}, {"вар", "Варух"},
    };
    // Только точное совпадение (длинные ключи первыми). Без startsWith:
    // иначе «тимофею» → «тит» → Титу, «иоанн» путается с сокращениями.
    struct Pair { QString key; QString name; };
    QVector<Pair> entries;
    entries.reserve(int(sizeof(kMap) / sizeof(kMap[0])));
    for (const auto &e : kMap)
        entries.append({QString::fromUtf8(e.key), QString::fromUtf8(e.name)});
    std::sort(entries.begin(), entries.end(),
              [](const Pair &a, const Pair &b) { return a.key.size() > b.key.size(); });

    for (const auto &e : entries) {
        if (low == e.key)
            return e.name;
    }
    QString compact = low;
    compact.remove(QLatin1Char(' '));
    compact.remove(QLatin1Char('.'));
    compact.remove(QLatin1Char('-'));
    for (const auto &e : entries) {
        QString k = e.key;
        k.remove(QLatin1Char(' '));
        k.remove(QLatin1Char('.'));
        k.remove(QLatin1Char('-'));
        if (compact == k)
            return e.name;
    }
    return s; // как есть
}


/** Иконка лупы для меню стиха — через QTextDocument::ImageResource (без emoji). */
static QImage makeLupaImage(int size = 32)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor orange(0xc4, 0x78, 0x00);
    QPen pen(orange, qMax(2.0, size * 0.12));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const qreal m = size * 0.12;
    const qreal d = size * 0.58;
    p.drawEllipse(QRectF(m, m, d, d));
    const QPointF c(m + d * 0.5, m + d * 0.5);
    const qreal r = d * 0.5;
    const qreal ang = 0.785398; // 45°
    QPointF start(c.x() + r * qCos(ang), c.y() + r * qSin(ang));
    QPointF end(size * 0.88, size * 0.88);
    p.drawLine(start, end);
    p.end();
    return img;
}

static void setBrowserHtml(QTextBrowser *browser, const QString &html)
{
    if (!browser)
        return;
    // Ресурс до setHtml — надёжный показ <img src="lupa://icon">
    QTextDocument *doc = browser->document();
    doc->addResource(QTextDocument::ImageResource,
                     QUrl(QStringLiteral("lupa://icon")),
                     QVariant::fromValue(makeLupaImage(32)));
    browser->setHtml(html);
    // setHtml иногда сбрасывает ресурсы — регистрируем снова
    browser->document()->addResource(QTextDocument::ImageResource,
                                     QUrl(QStringLiteral("lupa://icon")),
                                     QVariant::fromValue(makeLupaImage(32)));
}

static bool booksMatch(const QString &a, const QString &b)
{
    if (a.isEmpty() || b.isEmpty())
        return false;
    const QString ca = normalizeRuBookAlias(a).toLower().simplified();
    const QString cb = normalizeRuBookAlias(b).toLower().simplified();
    if (ca == cb)
        return true;
    auto strip = [](QString s) {
        s = s.toLower().simplified();
        if (s.startsWith(QString::fromUtf8("к ")))
            s = s.mid(2).trimmed();
        if (s.startsWith(QString::fromUtf8("от ")))
            s = s.mid(3).trimmed();
        s.replace(QString::fromUtf8("ё"), QString::fromUtf8("е"));
        s.remove(QLatin1Char('.'));
        return s.simplified();
    };
    return strip(a) == strip(b);
}

/** Если в «стихе» лежит вся глава — оставляем только нужный номер. */
static QString clipToSingleVerse(QString text, int verse)
{
    if (text.trimmed().isEmpty() || verse <= 0)
        return text;

    text.replace(QRegularExpression(
                     QStringLiteral(R"(^\s*(?:<sup\b[^>]*>\s*)?%1(?:\s*</sup>)?\s*)").arg(verse),
                     QRegularExpression::CaseInsensitiveOption),
                 QString());

    const int next = verse + 1;
    const QRegularExpression reNext(
        QStringLiteral(
            R"((?:^|[\s>\[])(?:<sup\b[^>]*>\s*)?%1(?:\s*</sup>)?(?:\s*[\]:]|\s+(?=[«"(\[А-ЯA-Z])))")
            .arg(next),
        QRegularExpression::CaseInsensitiveOption);

    const auto m = reNext.match(text);
    if (m.hasMatch())
        text = text.left(int(m.capturedStart())).trimmed();

    if (text.length() > 600) {
        const QRegularExpression reHard(QStringLiteral(R"(\s%1\s+)").arg(next));
        const auto mh = reHard.match(text);
        if (mh.hasMatch())
            text = text.left(int(mh.capturedStart())).trimmed();
    }
    return text.trimmed();
}

static bool isSynodalLikeName(const QString &name)
{
    const QString n = name.toLower();
    return n.contains(QString::fromUtf8("синодальн"))
        || n.contains(QLatin1String("synodal"));
}

/** Собирает стих во всех переводах: книга через findBookIdMatching (без путаницы Иоанна). */
static QString htmlAllTranslations(Module *sourceMod, int sourceBookId,
                                   int chapter, int verseFrom, int verseTo)
{
    if (verseTo < verseFrom)
        verseTo = verseFrom;
    if (!sourceMod || sourceBookId <= 0 || chapter <= 0)
        return QString::fromUtf8("<p style='color:#666'>Некорректная ссылка на стих.</p>");

    const QString bookName = sourceMod->bookNameById(sourceBookId);
    const QString sourceName = sourceMod->name();
    const bool sourceIsSynodal = isSynodalLikeName(sourceName);

    QString refLabel = bookName;
    if (verseFrom == verseTo)
        refLabel += QStringLiteral(" %1:%2").arg(chapter).arg(verseFrom);
    else
        refLabel += QStringLiteral(" %1:%2–%3").arg(chapter).arg(verseFrom).arg(verseTo);

    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules");
    roots << QStringLiteral("/usr/share/bibleapp/modules");

    QString body;
    int found = 0;
    QSet<QString> seenNames;

    for (const QString &root : roots) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            Module mod(dir.absoluteFilePath(folder));
            if (!mod.isValid() || !mod.isBibleText())
                continue;
            const QString modName = mod.name();
            if (seenNames.contains(modName))
                continue;
            seenNames.insert(modName);

            if (modName == sourceName)
                continue;
            if (sourceIsSynodal && isSynodalLikeName(modName))
                continue;

            const int bookId = mod.findBookIdMatching(sourceMod, sourceBookId);
            if (bookId < 0)
                continue;

            QString versesHtml;
            for (int v = verseFrom; v <= verseTo; ++v) {
                QString vt = mod.getVerseText(bookId, chapter, v);
                if (vt.trimmed().isEmpty())
                    continue;
                vt.replace(QRegularExpression(QStringLiteral("<br\\s*/?>"),
                                              QRegularExpression::CaseInsensitiveOption),
                           QStringLiteral(" "));
                if (verseFrom == verseTo)
                    vt = clipToSingleVerse(vt, v);
                versesHtml += QStringLiteral(
                    "<div style='margin:0.25em 0'><sup style='color:#8a5a2b;font-weight:700'>%1</sup> %2</div>")
                                  .arg(v)
                                  .arg(vt);
            }
            if (versesHtml.isEmpty())
                continue;

            ++found;
            body += QStringLiteral(
                "<div style='margin:0 0 1em 0; padding:0.6em 0.75em; "
                "background:#fff8e8; border:1px solid #e0d0b0; border-radius:6px;'>"
                "<div style='font-weight:700; color:#5a3a14; margin-bottom:0.35em; font-size:0.95em'>%1</div>"
                "<div style='color:#1a120a; line-height:1.45'>%2</div></div>")
                            .arg(modName.toHtmlEscaped(), versesHtml);
        }
    }

    QString html = QStringLiteral(
        "<div style='font-size:1.05em; font-weight:700; color:#2c1810; margin-bottom:0.6em'>%1</div>")
                       .arg(refLabel.toHtmlEscaped());
    if (found == 0) {
        html += QString::fromUtf8(
            "<p style='color:#666'>Стих не найден ни в одном установленном переводе Библии. "
            "Добавьте модули через «Моя библиотека».</p>");
    } else {
        html += QString::fromUtf8(
            "<p style='color:#6a5a40; font-size:12px; margin:0 0 0.6em 0'>Переводов: %1</p>")
                    .arg(found);
        html += body;
    }
    return html;
}

/** По имени книги: находим модуль-источник и делегируем в findBookIdMatching. */
static QString htmlAllTranslations(const QString &bookName, int chapter, int verseFrom, int verseTo)
{
    if (bookName.trimmed().isEmpty() || chapter <= 0)
        return QString::fromUtf8("<p style='color:#666'>Некорректная ссылка на стих.</p>");

    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules");
    roots << QStringLiteral("/usr/share/bibleapp/modules");

    for (const QString &root : roots) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            Module mod(dir.absoluteFilePath(folder));
            if (!mod.isValid() || !mod.isBibleText())
                continue;
            for (const auto &bi : mod.books()) {
                if (booksMatch(bi.fullName, bookName) || booksMatch(bi.shortName, bookName)) {
                    return htmlAllTranslations(&mod, bi.id, chapter, verseFrom, verseTo);
                }
            }
        }
    }
    return QString::fromUtf8(
        "<p style='color:#666'>Книга «%1» не найдена ни в одном установленном переводе.</p>")
        .arg(bookName.toHtmlEscaped());
}


/** Канонические имена книг Библии (1..66). */
static const char *const kCanonicalBookNames[66] = {
    "Бытие","Исход","Левит","Числа","Второзаконие",
    "Иисус Навин","Судьи","Руфь","1 Царств","2 Царств",
    "3 Царств","4 Царств","1 Паралипоменон","2 Паралипоменон","Ездра",
    "Неемия","Есфирь","Иов","Псалтирь","Притчи",
    "Екклесиаст","Песнь Песней","Исаия","Иеремия","Плач Иеремии",
    "Иезекииль","Даниил","Осия","Иоиль","Амос",
    "Авдий","Иона","Михей","Наум","Аввакум",
    "Софония","Аггей","Захария","Малахия",
    "От Матфея","От Марка","От Луки","От Иоанна","Деяния",
    "Иакова","1-е Петра","2-е Петра","1-е Иоанна","2-е Иоанна",
    "3-е Иоанна","Иуды","К Римлянам","1-е Коринфянам","2-е Коринфянам",
    "К Галатам","К Ефесянам","К Филиппийцам","К Колоссянам",
    "1-е Фессалоникийцам","2-е Фессалоникийцам","1-е Тимофею","2-е Тимофею",
    "К Титу","К Филимону","К Евреям","Откровение"
};

static QString canonicalBookNameByNum(int num)
{
    if (num < 1 || num > 66)
        return {};
    return QString::fromUtf8(kCanonicalBookNames[num - 1]);
}

static int canonicalBookNumber(const QString &alias)
{
    const QString name = normalizeRuBookAlias(alias);
    const QString want = name.toLower().simplified();
    for (int i = 0; i < 66; ++i) {
        if (QString::fromUtf8(kCanonicalBookNames[i]).toLower().simplified() == want)
            return i + 1;
    }
    for (int i = 0; i < 66; ++i) {
        const QString n = QString::fromUtf8(kCanonicalBookNames[i]);
        if (booksMatch(n, name) || booksMatch(n, alias))
            return i + 1;
    }
    return 0;
}

static bool parseBibleRefUrl(const QUrl &url, QString *bookOut, int *chOut, int *v1Out, int *v2Out)
{
    if (!bookOut || !chOut || !v1Out || !v2Out)
        return false;
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("synref") && scheme != QLatin1String("ref"))
        return false;

    QUrlQuery q(url);
    if (q.hasQueryItem(QStringLiteral("c"))) {
        *chOut = q.queryItemValue(QStringLiteral("c")).toInt();
        *v1Out = q.queryItemValue(QStringLiteral("v")).toInt();
        if (*v1Out <= 0)
            *v1Out = 1;
        *v2Out = q.hasQueryItem(QStringLiteral("v2"))
                     ? q.queryItemValue(QStringLiteral("v2")).toInt()
                     : *v1Out;
        if (*v2Out < *v1Out)
            *v2Out = *v1Out;
        if (q.hasQueryItem(QStringLiteral("b")))
            *bookOut = canonicalBookNameByNum(q.queryItemValue(QStringLiteral("b")).toInt());
        if (bookOut->isEmpty() && q.hasQueryItem(QStringLiteral("n")))
            *bookOut = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("n")).toUtf8());
        return *chOut > 0 && !bookOut->isEmpty();
    }

    QStringList parts;
    QString path = url.path();
    if (path.startsWith(QLatin1Char('/')))
        path = path.mid(1);
    if (!path.isEmpty())
        parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (!url.host().isEmpty()
        && url.host() != QLatin1String("x")
        && url.host() != QLatin1String("verse")
        && !url.host().contains(QLatin1Char('.'))) {
        parts.prepend(url.host());
    }
    int i = 0;
    if (!parts.isEmpty() && (parts.at(0) == QLatin1String("x") || parts.at(0) == QLatin1String("verse")))
        ++i;
    if (parts.size() - i < 3)
        return false;
    bool ok = false;
    const int bn = parts.at(i).toInt(&ok);
    if (ok && bn >= 1 && bn <= 66)
        *bookOut = canonicalBookNameByNum(bn);
    else
        *bookOut = QUrl::fromPercentEncoding(parts.at(i).toUtf8()).trimmed();
    *chOut = parts.at(i + 1).toInt();
    *v1Out = parts.at(i + 2).toInt();
    *v2Out = (parts.size() > i + 3) ? parts.at(i + 3).toInt() : *v1Out;
    if (*v2Out < *v1Out)
        *v2Out = *v1Out;
    return !bookOut->isEmpty() && *chOut > 0 && *v1Out > 0;
}

static QString htmlSynodalOnly(const QString &bookName, int chapter, int verseFrom, int verseTo)
{
    if (verseTo < verseFrom)
        verseTo = verseFrom;
    if (bookName.trimmed().isEmpty() || chapter <= 0 || verseFrom <= 0)
        return QString::fromUtf8("<p style='color:#666'>Некорректная ссылка.</p>");

    const int canon = canonicalBookNumber(bookName);
    const QString want = canon > 0 ? canonicalBookNameByNum(canon) : normalizeRuBookAlias(bookName);

    // Только пользовательские модули (без вшитых). Ищем «синодальный» среди установленных.
    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
    // старые и альтернативные пути установки
    roots << QDir::homePath() + QStringLiteral("/.local/share/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/StronexBible/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/StronexBible/modules");

    QString bestPath;
    int bestScore = -1;
    QString anyBibleWithBook;

    for (const QString &root : roots) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString folderPath = dir.absoluteFilePath(folder);
            Module mod(folderPath);
            if (!mod.isValid() || !mod.isBibleText())
                continue;

            const QString n = mod.name().toLower();
            int score = 0;
            if (n.contains(QString::fromUtf8("синодальн")) || n.contains(QLatin1String("synodal")))
                score += 100;
            if (n.contains(QString::fromUtf8("рсп")) || n.contains(QLatin1String("rsp")))
                score += 40;
            if (n.contains(QString::fromUtf8("синод")))
                score += 30;
            if (folder.toLower().contains(QLatin1String("synodal"))
                || folder.toLower().contains(QString::fromUtf8("синод")))
                score += 20;
            // полный канон предпочтительнее
            if (mod.books().size() >= 66)
                score += 15;
            else if (mod.books().size() >= 39)
                score += 5;
            // стронг — запасной вариант
            if (n.contains(QLatin1String("strong")) || n.contains(QString::fromUtf8("стронг")))
                score -= 25;

            // есть ли нужная книга
            bool hasBook = false;
            for (const auto &bi : mod.books()) {
                if (booksMatch(bi.fullName, want) || booksMatch(bi.shortName, want)) {
                    hasBook = true;
                    break;
                }
            }
            if (!hasBook)
                continue;

            if (anyBibleWithBook.isEmpty())
                anyBibleWithBook = folderPath;

            if (score > bestScore) {
                bestScore = score;
                bestPath = folderPath;
            }
        }
    }
    // если по имени «синодальный» не нашли — берём любой библейский модуль с этой книгой
    if (bestPath.isEmpty())
        bestPath = anyBibleWithBook;
    if (bestPath.isEmpty())
        return QString::fromUtf8(
            "<p style='color:#666'>Не найден установленный модуль с этой книгой. "
            "Добавьте синодальный (или другой) перевод через «Моя библиотека».</p>");

    Module mod(bestPath);
    if (!mod.isValid())
        return QString::fromUtf8("<p style='color:#666'>Не удалось открыть синодальный модуль.</p>");

    int bookId = -1;
    QString resolvedName = want;
    for (const auto &bi : mod.books()) {
        if (booksMatch(bi.fullName, want) || booksMatch(bi.shortName, want)) {
            bookId = bi.id;
            resolvedName = !bi.fullName.isEmpty() ? bi.fullName : bi.shortName;
            break;
        }
    }
    if (bookId < 0) {
        return QString::fromUtf8(
            "<p style='color:#666'>В синодальном переводе не найдена книга «%1».</p>")
            .arg(want.toHtmlEscaped());
    }

    QString body;
    for (int v = verseFrom; v <= verseTo; ++v) {
        QString vt = mod.getVerseText(bookId, chapter, v);
        if (vt.trimmed().isEmpty()) continue;
        vt = clipToSingleVerse(vt, v);
        vt.replace(QRegularExpression(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral(" "));
        vt.replace(QRegularExpression(QStringLiteral("<a\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption), QString());
        vt.replace(QStringLiteral("</a>"), QString());
        body += QStringLiteral(
            "<div style='margin:0.35em 0; line-height:1.55'>"
            "<sup style='color:#8a5a2b;font-weight:700'>%1</sup> %2</div>")
                    .arg(v).arg(vt);
    }
    if (body.isEmpty()) {
        return QString::fromUtf8(
            "<p style='color:#666'>Стих %1 %2:%3 в синодальном переводе не найден.</p>")
            .arg(resolvedName.toHtmlEscaped()).arg(chapter).arg(verseFrom);
    }

    QString refLabel = resolvedName;
    if (verseFrom == verseTo)
        refLabel += QStringLiteral(" %1:%2").arg(chapter).arg(verseFrom);
    else
        refLabel += QStringLiteral(" %1:%2–%3").arg(chapter).arg(verseFrom).arg(verseTo);

    return QStringLiteral(
               "<div style='font-size:1.1em; font-weight:700; color:#2c1810; margin-bottom:0.45em'>%1</div>"
               "<div style='color:#6a5a40; font-size:12px; margin:0 0 0.6em 0'>%2</div>"
               "<div style='padding:0.65em 0.8em; background:#fff8e8; border:1px solid #e0d0b0; "
               "border-radius:8px; color:#1a120a'>%3</div>")
        .arg(refLabel.toHtmlEscaped(), mod.name().toHtmlEscaped(), body);
}

/** Делает кликабельными полные ссылки: «2 Цар 22:16», «Иов 37:10», «Исх 3:2-6; 13:21-22». */
static QString linkifyBibleRefs(const QString &html)
{
    QString work = html;

    // Убрать уже стоящие ссылки только на «гл:ст» — чтобы собрать полную «книга гл:ст»
    {
        static const QRegularExpression reUnwrap(
            QStringLiteral(
                R"(<a\b[^>]*>\s*(\d{1,3}\s*:\s*\d{1,3}(?:\s*[-–—]\s*\d{1,3})?)\s*</a>)"),
            QRegularExpression::CaseInsensitiveOption);
        work.replace(reUnwrap, QStringLiteral("\\1"));
    }

    // Полная ссылка: [N] Книга гл:ст[-ст]
    // «2 Цар 22:16», «Лк 21:25», «Мат 3:11», «1 Кор 1:30»
    static const QRegularExpression reFull(
        QStringLiteral(
            "(?<![\\w#/=])"
            "("
              "(?:\\d{1,2}\\s*)?"                          // 1 / 2 / 3 перед книгой
              "(?:[А-Яа-яЁёA-Za-z]{2,}\\.?)"             // Цар. / Иов / Лк
              "(?:\\s+[А-Яа-яЁёA-Za-z]{2,}\\.?)?"        // опционально второе слово
            ")"
            "\\s+"
            "(\\d{1,3})\\s*:\\s*(\\d{1,3})"
            "(?:\\s*[-–—]\\s*(\\d{1,3}))?"),
        QRegularExpression::UseUnicodePropertiesOption);

    // Продолжение без книги: «; 13:21-22» после уже известной книги
    static const QRegularExpression reCont(
        QStringLiteral(
            "([;,]\\s*)(\\d{1,3})\\s*:\\s*(\\d{1,3})(?:\\s*[-–—]\\s*(\\d{1,3}))?"),
        QRegularExpression::UseUnicodePropertiesOption);

    auto makeLink = [](const QString &book, int ch, int v1, int v2, const QString &visible) -> QString {
        const int bn = canonicalBookNumber(book);
        const int vv2 = v2 > 0 ? v2 : v1;
        QString href;
        if (bn > 0) {
            href = QStringLiteral("synref://verse?b=%1&c=%2&v=%3&v2=%4")
                       .arg(bn).arg(ch).arg(v1).arg(vv2);
        } else {
            href = QStringLiteral("synref://verse?n=%1&c=%2&v=%3&v2=%4")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(book)))
                       .arg(ch).arg(v1).arg(vv2);
        }
        return QStringLiteral(
                   "<a href=\"%1\" style=\"color:#6b3a1a; font-weight:600; text-decoration:underline;\" "
                   "title=\"Открыть в синодальном переводе\">%2</a>")
            .arg(href.toHtmlEscaped(), visible.toHtmlEscaped());
    };

    struct Hit {
        int from = 0;
        int to = 0;
        QString book;
        int ch = 0, v1 = 0, v2 = 0;
        QString vis;
    };
    QList<Hit> hits;

    auto it = reFull.globalMatch(work);
    while (it.hasNext()) {
        const auto m = it.next();
        const int from = int(m.capturedStart());
        const QString before = work.mid(qMax(0, from - 20), 20);
        if (before.contains(QLatin1String("href=")) || before.contains(QLatin1String("<a ")))
            continue;
        // отсечь ложные «от G1096» и т.п.
        const QString bookRaw = m.captured(1).trimmed();
        if (bookRaw.size() <= 1)
            continue;
        if (bookRaw.at(0) == QLatin1Char('G') || bookRaw.at(0) == QLatin1Char('H'))
            continue;
        const QString low = bookRaw.toLower();
        if (low == QLatin1String("от") || low == QLatin1String("см") || low == QLatin1String("ср")
            || low == QLatin1String("рг") || low == QLatin1String("part") || low == QLatin1String("gen")
            || low == QLatin1String("aor") || low == QLatin1String("ind") || low == QLatin1String("med")
            || low == QLatin1String("act") || low == QLatin1String("pass") || low == QLatin1String("dep"))
            continue;

        Hit h;
        h.from = from;
        h.to = int(m.capturedEnd());
        h.book = normalizeRuBookAlias(bookRaw);
        h.ch = m.captured(2).toInt();
        h.v1 = m.captured(3).toInt();
        h.v2 = m.captured(4).isEmpty() ? h.v1 : m.captured(4).toInt();
        h.vis = m.captured(0); // вся «2 Цар 22:16»
        if (h.ch > 0 && h.v1 > 0)
            hits.append(h);
    }

    auto itc = reCont.globalMatch(work);
    while (itc.hasNext()) {
        const auto m = itc.next();
        const int from = int(m.capturedStart());
        bool overlap = false;
        for (const Hit &h : hits) {
            if (from < h.to && int(m.capturedEnd()) > h.from) {
                overlap = true;
                break;
            }
        }
        if (overlap)
            continue;
        QString book;
        int best = -1;
        for (const Hit &h : hits) {
            if (h.to <= from && h.to > best) {
                best = h.to;
                book = h.book;
            }
        }
        if (book.isEmpty())
            continue;
        Hit h;
        h.from = from + m.captured(1).size();
        h.to = int(m.capturedEnd());
        h.book = book;
        h.ch = m.captured(2).toInt();
        h.v1 = m.captured(3).toInt();
        h.v2 = m.captured(4).isEmpty() ? h.v1 : m.captured(4).toInt();
        h.vis = work.mid(h.from, h.to - h.from);
        if (h.ch > 0 && h.v1 > 0)
            hits.append(h);
    }

    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.from < b.from; });
    QList<Hit> clean;
    int lastEnd = -1;
    for (const Hit &h : hits) {
        if (h.from < lastEnd)
            continue;
        clean.append(h);
        lastEnd = h.to;
    }

    QString result;
    int cursor = 0;
    for (const Hit &h : clean) {
        result += work.mid(cursor, h.from - cursor);
        result += makeLink(h.book, h.ch, h.v1, h.v2, h.vis);
        cursor = h.to;
    }
    result += work.mid(cursor);
    return result;
}


/** Делает кликабельными номера Стронга: G1247, (G5319), H7225. */
static QString linkifyStrongNums(const QString &html)
{
    // G/H + 1–5 цифр. Суффикс (H7225a) — только строчная буква, за которой нет цифры,
    // иначе в «H7225H1254» второе число теряло бы свой префикс.
    static const QRegularExpression re(
        QStringLiteral(R"(([GHgh])\s*([0-9]{1,5})([a-z](?![0-9]))?)"),
        QRegularExpression::UseUnicodePropertiesOption);

    // Границы уже существующих ссылок: внутрь них вставлять новые <a> нельзя
    // (вложенные якоря ломают разметку подстрочника).
    QVector<QPair<int, int>> anchorRanges;
    {
        static const QRegularExpression reAnchor(
            QStringLiteral("<a\\b[^>]*>.*?</a>"),
            QRegularExpression::CaseInsensitiveOption
                | QRegularExpression::DotMatchesEverythingOption);
        auto ai = reAnchor.globalMatch(html);
        while (ai.hasNext()) {
            const auto am = ai.next();
            anchorRanges.append({int(am.capturedStart()), int(am.capturedEnd())});
        }
    }
    auto insideAnchor = [&](int p) {
        for (const auto &r : anchorRanges) {
            if (p >= r.first && p < r.second)
                return true;
        }
        return false;
    };

    QString out;
    int pos = 0;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        const int from = int(m.capturedStart());
        const int to = int(m.capturedEnd());
        if (from < pos)
            continue;

        // не трогать атрибуты тегов и уже готовые ссылки
        const int lastLt = html.lastIndexOf(QLatin1Char('<'), from);
        const int lastGt = html.lastIndexOf(QLatin1Char('>'), from);
        if (lastLt > lastGt)
            continue;
        if (insideAnchor(from))
            continue;
        const QString before = html.mid(qMax(0, from - 64), 64);
        if (before.contains(QLatin1String("href=")) || before.contains(QLatin1String("strong.local")))
            continue;

        // не матчить куски внутри слов латиницы (редко)
        if (from > 0) {
            const QChar prev = html.at(from - 1);
            if (prev.isLetter() && prev.unicode() < 0x80)
                continue;
        }

        out += html.mid(pos, from - pos);
        const QString letter = m.captured(1).toUpper();
        const QString digits = m.captured(2);
        const QString suffix = m.captured(3);
        const QString num = letter + digits + suffix;
        // Захватить соседние скобки в видимую ссылку
        int visFrom = from;
        int visTo = to;
        if (visFrom > 0 && (html.at(visFrom - 1) == QLatin1Char('(')
                            || html.at(visFrom - 1) == QChar(0xFF08))) {
            --visFrom;
        }
        if (visTo < html.size() && (html.at(visTo) == QLatin1Char(')')
                                    || html.at(visTo) == QChar(0xFF09))) {
            ++visTo;
        }
        const QString visible = html.mid(visFrom, visTo - visFrom);
        // http-ссылка — QTextBrowser гарантированно шлёт anchorClicked
        const QString href = QStringLiteral("http://strong.local/%1").arg(num);
        out += QStringLiteral(
                   "<a href=\"%1\" style=\"color:#8B0000;font-weight:700;"
                   "text-decoration:underline;cursor:pointer;margin-right:4px;\">%2</a>")
                   .arg(href.toHtmlEscaped(), visible.toHtmlEscaped());
        pos = visTo;
        // если скобки захватили, pos уже visTo; иначе to
        if (pos < to)
            pos = to;
    }
    out += html.mid(pos);
    return out;
}

class WordInfoWindow : public QMainWindow
{
public:
    explicit WordInfoWindow(QWidget *parent = nullptr)
        : QMainWindow(parent)
    {
        setWindowTitle(QString::fromUtf8("Справка"));
        setAttribute(Qt::WA_DeleteOnClose, false);
        setWindowFlags(Qt::Window
                       | Qt::WindowTitleHint
                       | Qt::WindowSystemMenuHint
                       | Qt::WindowMinMaxButtonsHint
                       | Qt::WindowCloseButtonHint);
        resize(520, 480);
        setMinimumSize(320, 240);

        auto *central = new QWidget(this);
        auto *lay = new QVBoxLayout(central);
        lay->setContentsMargins(8, 8, 8, 8);
        lay->setSpacing(6);

        auto *topRow = new QHBoxLayout;
        topRow->setSpacing(6);

        const QString btnCss = QStringLiteral(
            "QPushButton { background:#efe4d0; color:#3a2410; border:1px solid #c4a882; "
            "border-radius:6px; padding:4px 12px; font-weight:600; }"
            "QPushButton:hover:enabled { background:#e8d5b5; }"
            "QPushButton:disabled { color:#a09080; background:#f5efe4; border-color:#ddd0b8; }"
            "QPushButton:checked { background:#e0c090; border-color:#a07030; }");

        m_backBtn = new QPushButton(QString::fromUtf8("← Назад"), central);
        m_backBtn->setEnabled(false);
        m_backBtn->setCursor(Qt::PointingHandCursor);
        m_backBtn->setFixedHeight(32);
        m_backBtn->setStyleSheet(btnCss);
        QObject::connect(m_backBtn, &QPushButton::clicked, [this]() { goBack(); });
        topRow->addWidget(m_backBtn, 0, Qt::AlignLeft);

        m_filterBtn = new QPushButton(QString::fromUtf8("Фильтр"), central);
        m_filterBtn->setCursor(Qt::PointingHandCursor);
        m_filterBtn->setFixedHeight(32);
        m_filterBtn->setStyleSheet(btnCss);
        m_filterBtn->setToolTip(QString::fromUtf8(
            "Показать только выбранные модули из категорий «Комментарии» и «Толкования»"));
        QObject::connect(m_filterBtn, &QPushButton::clicked, [this]() { showFilterMenu(); });
        topRow->addWidget(m_filterBtn, 0, Qt::AlignLeft);

        topRow->addStretch(1);

        m_fontMinus = new QPushButton(QStringLiteral("A-"), central);
        m_fontPlus = new QPushButton(QStringLiteral("A+"), central);
        m_fontLabel = new QLabel(QString::number(m_fontPt), central);
        m_fontLabel->setStyleSheet(QStringLiteral(
            "color:#1a120a; font-weight:700; min-width:28px; font-size:13px;"));
        m_fontLabel->setAlignment(Qt::AlignCenter);
        const QString fontBtnCss = QStringLiteral(
            "QPushButton { background:#efe4d0; color:#1a120a; border:1px solid #c4a882; "
            "border-radius:6px; padding:2px 8px; font-weight:700; font-size:14px; "
            "font-family: 'DejaVu Sans', 'Liberation Sans', Arial, sans-serif; }"
            "QPushButton:hover:enabled { background:#e8d5b5; }"
            "QPushButton:disabled { color:#a09080; background:#f5efe4; border-color:#ddd0b8; }");
        for (QPushButton *b : {m_fontMinus, m_fontPlus}) {
            b->setCursor(Qt::PointingHandCursor);
            b->setFixedSize(40, 32);
            b->setStyleSheet(fontBtnCss);
            b->setToolTip(b == m_fontMinus
                              ? QString::fromUtf8("Уменьшить шрифт")
                              : QString::fromUtf8("Увеличить шрифт"));
        }
        QObject::connect(m_fontMinus, &QPushButton::clicked, [this]() { setFontPt(m_fontPt - 1); });
        QObject::connect(m_fontPlus, &QPushButton::clicked, [this]() { setFontPt(m_fontPt + 1); });
        topRow->addWidget(m_fontMinus);
        topRow->addWidget(m_fontLabel);
        topRow->addWidget(m_fontPlus);

        lay->addLayout(topRow);

        m_browser = new QTextBrowser(central);
        m_browser->setOpenLinks(false);
        m_browser->setOpenExternalLinks(false);
        m_browser->setReadOnly(true);
        m_browser->setTextInteractionFlags(Qt::TextBrowserInteraction);
        lay->addWidget(m_browser, 1);
        setCentralWidget(central);

        QObject::connect(m_browser, &QTextBrowser::anchorClicked, [this](const QUrl &url) {
            onPopupAnchorClicked(url);
        });

        applyPaperStyle();
        m_currentTitle = QString::fromUtf8("Справка");
        m_currentHtml = QString::fromUtf8(
            "<p class='hint'>Нажмите на греческое слово, номер Стронга или сноску в тексте — "
            "здесь появится информация.</p>");
        m_browser->setHtml(wrapHtml(m_currentHtml));
        updateFilterButtonState();
    }

    QString documentCss() const
    {
        return QStringLiteral(
            "body { background-color:#f7f0e0; color:#1a120a; "
            "font-family:'Noto Serif','DejaVu Serif',serif; font-size:%1px; "
            "line-height:1.55; margin:0; padding:8px 12px 16px 12px; }"
            "a { color:#6b3a1a; text-decoration:underline; }"
            "a:hover { color:#8a4a20; }"
            ".hint { color:#5a4a3a; font-size:0.95em; }"
        ).arg(m_fontPt);
    }

    void applyPaperStyle()
    {
        if (m_browser) {
            m_browser->setStyleSheet(QStringLiteral(
                "QTextBrowser { background-color:#f7f0e0; color:#1a120a; border:1px solid #e0d0b0; "
                "border-radius:6px; padding:0; selection-background-color:#e0d0a0; }"
                "QTextBrowser QScrollBar:vertical { background:#f0e6d0; width:12px; border-radius:6px; }"
                "QTextBrowser QScrollBar::handle:vertical { background:#c4b090; min-height:28px; border-radius:6px; }"
                "QTextBrowser QScrollBar::add-line:vertical, QTextBrowser QScrollBar::sub-line:vertical { height:0; }"));
        }
        setStyleSheet(QStringLiteral("QMainWindow { background-color:#f7f0e0; }"));
    }

    QString wrapHtml(const QString &html) const
    {
        return QStringLiteral(
            "<!DOCTYPE html><html><head><meta charset='utf-8'><style>%1</style></head>"
            "<body>%2</body></html>").arg(documentCss(), html);
    }

    void onPopupAnchorClicked(const QUrl &url)
    {
        const QString scheme = url.scheme().toLower();
        if (scheme == QLatin1String("ref") || scheme == QLatin1String("synref")
            || url.toString().startsWith(QLatin1String("ref:"), Qt::CaseInsensitive)
            || url.toString().startsWith(QLatin1String("synref:"), Qt::CaseInsensitive)) {
            QString book;
            int ch = 0, v1 = 0, v2 = 0;
            if (parseBibleRefUrl(url, &book, &ch, &v1, &v2)) {
                const QString title = QString::fromUtf8("Синодальный — %1 %2:%3")
                                          .arg(book).arg(ch).arg(v1);
                navigateTo(title, htmlSynodalOnly(book, ch, v1, v2));
            }
            return;
        }
        {
            QString strong;
            const QString host = url.host().toLower();
            if (host == QLatin1String("strong.local") || host == QLatin1String("strong")) {
                strong = url.path();
                if (strong.startsWith(QLatin1Char('/')))
                    strong = strong.mid(1);
            } else {
                const QString frag = url.fragment();
                if (frag.startsWith(QLatin1String("strong-"), Qt::CaseInsensitive))
                    strong = frag.mid(7);
                else if (scheme == QLatin1String("strong")) {
                    strong = url.path().isEmpty() ? url.toString().section(QLatin1Char(':'), 1)
                                                  : url.path();
                    if (strong.startsWith(QLatin1Char('/')))
                        strong = strong.mid(1);
                } else if (scheme == QLatin1String("w")) {
                    QUrlQuery q(url);
                    strong = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("s")).toUtf8());
                }
            }
            strong = strong.trimmed();
            if (strong.startsWith(QLatin1String("strong-"), Qt::CaseInsensitive))
                strong = strong.mid(7);
            if (!strong.isEmpty()) {
                QChar c0 = strong[0].toUpper();
                if (c0 == QLatin1Char('G') || c0 == QLatin1Char('H') || c0.isDigit()) {
                    if (c0.isDigit())
                        strong.prepend(QLatin1Char('G'));
                    QString article = Module::lookupStrongArticle(strong);
                    if (article.isEmpty()) {
                        article = QString::fromUtf8(
                            "<p style='color:#666'>Статья Стронга <b>%1</b> не найдена.<br>"
                            "Установите модуль словаря Стронга через «Моя библиотека».</p>")
                            .arg(strong.toHtmlEscaped());
                    }
                    navigateTo(QString::fromUtf8("Стронг %1").arg(strong.toUpper()), article);
                    return;
                }
            }
        }
        if (m_externalAnchorHandler) {
            m_nestedRequest = true;
            m_externalAnchorHandler(url);
            m_nestedRequest = false;
        }
    }

    void setExternalAnchorHandler(const std::function<void(const QUrl &)> &handler)
    {
        m_externalAnchorHandler = handler;
    }

    bool takeNestedRequest()
    {
        const bool v = m_nestedRequest;
        return v;
    }

    bool isNestedRequest() const { return m_nestedRequest; }

    void setHtml(const QString &html)
    {
        m_history.clear();
        m_isCommentaryMode = false;
        m_commentSections.clear();
        m_commentHeader.clear();
        m_filterAllNames.clear();
        m_filterEnabled.clear();
        m_filterDialogTitle.clear();
        m_sectionLoader = {};
        m_currentTitle = QString::fromUtf8("Справка");
        m_currentHtml = html;
        updateFilterButtonState();
        applyPage();
    }

    /** Секции + список модулей категории для фильтра (комментарии или Библия).
     *  sectionLoader — подгрузка текста модуля по имени (когда включили в фильтре). */
    void setFilterableContent(const QString &title,
                              const QString &headerHtml,
                              const QVector<QPair<QString, QString>> &sections,
                              const QStringList &allCategoryModules,
                              const QString &filterDialogTitle,
                              const std::function<QString(const QString &)> &sectionLoader = {})
    {
        m_history.clear();
        m_isCommentaryMode = true;
        m_filterDialogTitle = filterDialogTitle;
        m_currentTitle = title;
        m_commentHeader = headerHtml;
        m_commentSections = sections;
        m_filterAllNames = allCategoryModules;
        m_sectionLoader = sectionLoader;
        loadFilterEnabledFromSettings();
        ensureSectionsForEnabled();
        rebuildCommentaryHtml();
        updateFilterButtonState();
        applyPage();
    }

    void setCommentaryContent(const QString &title,
                              const QString &headerHtml,
                              const QVector<QPair<QString, QString>> &sections,
                              const QStringList &allCategoryModules)
    {
        setFilterableContent(title, headerHtml, sections, allCategoryModules,
                             QString::fromUtf8("Фильтр — Комментарии и толкования"));
    }

    void navigateTo(const QString &title, const QString &html)
    {
        m_history.append(qMakePair(m_currentTitle, m_currentHtml));
        m_currentTitle = title;
        m_currentHtml = html;
        // при переходе по ссылке — не режим фильтра комментариев
        if (!title.contains(QString::fromUtf8("комментарии"), Qt::CaseInsensitive)
            && !title.contains(QString::fromUtf8("толкован"), Qt::CaseInsensitive)) {
            m_isCommentaryMode = false;
        }
        updateFilterButtonState();
        applyPage();
    }

    void goBack()
    {
        if (m_history.isEmpty())
            return;
        const auto prev = m_history.takeLast();
        m_currentTitle = prev.first;
        m_currentHtml = prev.second;
        applyPage();
    }

private:
    void setFontPt(int pt)
    {
        m_fontPt = qBound(10, pt, 28);
        if (m_fontLabel)
            m_fontLabel->setText(QString::number(m_fontPt));
        applyPage();
    }

    QString filterSettingsKey() const
    {
        if (m_filterDialogTitle.contains(QString::fromUtf8("Библия"), Qt::CaseInsensitive))
            return QStringLiteral("filter/bible/enabled");
        return QStringLiteral("filter/commentary/enabled");
    }

    void loadFilterEnabledFromSettings()
    {
        m_filterEnabled.clear();
        QSettings &st = appSettings();
        const QString key = filterSettingsKey();
        // Ещё ни разу не сохраняли — все имена категории (загрузка текста — отдельно)
        if (!st.contains(key)) {
            for (const QString &n : m_filterAllNames)
                m_filterEnabled.insert(n);
            return;
        }
        const QStringList saved = st.value(key).toStringList();
        QSet<QString> known;
        for (const QString &n : m_filterAllNames)
            known.insert(n);
        for (const QString &n : saved) {
            if (known.contains(n))
                m_filterEnabled.insert(n);
        }
    }

    /** Подгрузить текст для включённых в фильтр модулей, которых ещё нет в секциях. */
    void ensureSectionsForEnabled()
    {
        if (!m_sectionLoader)
            return;
        QSet<QString> have;
        for (const auto &s : m_commentSections)
            have.insert(s.first);
        for (const QString &name : m_filterEnabled) {
            if (have.contains(name))
                continue;
            const QString html = m_sectionLoader(name);
            if (!html.trimmed().isEmpty()) {
                m_commentSections.append(qMakePair(name, html));
                have.insert(name);
            }
        }
    }

    void saveFilterEnabledToSettings()
    {
        QStringList list;
        for (const QString &n : m_filterEnabled)
            list.append(n);
        list.sort(Qt::CaseInsensitive);
        QSettings &st = appSettings();
        st.setValue(filterSettingsKey(), list);
        st.sync();
    }

    void updateFilterButtonState()
    {
        if (!m_filterBtn)
            return;
        m_filterBtn->setEnabled(m_isCommentaryMode && !m_filterAllNames.isEmpty());
        if (!m_isCommentaryMode)
            m_filterBtn->setText(QString::fromUtf8("Фильтр"));
        else {
            const int on = m_filterEnabled.size();
            const int all = m_filterAllNames.size();
            m_filterBtn->setText(QString::fromUtf8("Фильтр (%1/%2)").arg(on).arg(all));
        }
    }

    void rebuildCommentaryHtml()
    {
        QString body;
        int found = 0;
        for (const auto &sec : m_commentSections) {
            if (!m_filterEnabled.contains(sec.first))
                continue;
            ++found;
            body += QStringLiteral(
                "<div style='margin:0 0 1em 0; padding:0.6em 0.75em; "
                "background:#fff8e8; border:1px solid #e0d0b0; border-radius:6px;'>"
                "<div style='font-weight:700; color:#5a3a14; margin-bottom:0.35em;'>%1</div>"
                "<div style='color:#1a120a; line-height:1.45'>%2</div></div>")
                        .arg(sec.first.toHtmlEscaped(), sec.second);
        }
        QString html = m_commentHeader;
        if (found == 0) {
            html += QString::fromUtf8(
                "<p style='color:#666'>Нет текста по выбранным в фильтре модулям.<br/>"
                "Откройте «Фильтр» и отметьте нужные модули.</p>");
        } else {
            html += QString::fromUtf8("<p style='color:#6a5a40;font-size:12px'>Показано: %1</p>").arg(found);
            html += body;
        }
        m_currentHtml = html;
    }

    void showFilterMenu()
    {
        if (!m_isCommentaryMode)
            return;

        QDialog dlg(this);
        dlg.setWindowTitle(m_filterDialogTitle.isEmpty()
                                 ? QString::fromUtf8("Фильтр")
                                 : m_filterDialogTitle);
        dlg.setModal(true);
        dlg.setMinimumSize(360, 420);
        dlg.resize(400, 480);
        dlg.setStyleSheet(QStringLiteral(
            "QDialog { background-color:#2c2620; color:#f0e6d6; }"
            "QLabel { color:#f0e6d6; }"
            "QPushButton { background:#4a4034; color:#f5efe4; border:1px solid #8a7050; "
            "border-radius:6px; padding:6px 14px; font-weight:600; }"
            "QPushButton:hover { background:#5a5044; }"
            "QListWidget { background-color:#1e1a16; color:#f0e6d6; border:1px solid #6a5a48; "
            "border-radius:6px; padding:4px; outline:none; font-size:13px; }"
            "QListWidget::item { padding:6px 8px; border-radius:4px; }"
            "QListWidget::item:selected { background:#4a4034; color:#fff8e8; }"
            "QListWidget::item:hover { background:#3a322c; }"
            /* Заметные квадраты галочек */
            "QListWidget::indicator { width:18px; height:18px; border:2px solid #d4a85a; "
            "border-radius:3px; background:#2a241c; margin-right:8px; }"
            "QListWidget::indicator:unchecked { background:#2a241c; border:2px solid #d4a85a; }"
            "QListWidget::indicator:checked { background:#e09000; border:2px solid #f0c878; }"
            "QListWidget::indicator:checked:hover { background:#f0a020; }"));

        auto *lay = new QVBoxLayout(&dlg);
        auto *hint = new QLabel(
            m_filterDialogTitle.contains(QString::fromUtf8("Библия"), Qt::CaseInsensitive)
                ? QString::fromUtf8("Только модули категории «Библия» (переводы):")
                : QString::fromUtf8("Только модули категорий «Комментарии» и «Толкования»:"),
            &dlg);
        hint->setWordWrap(true);
        lay->addWidget(hint);

        auto *list = new QListWidget(&dlg);
        list->setSelectionMode(QAbstractItemView::NoSelection);
        list->setUniformItemSizes(true);

        if (m_filterAllNames.isEmpty()) {
            auto *empty = new QListWidgetItem(
                (m_filterDialogTitle.contains(QString::fromUtf8("Библия"), Qt::CaseInsensitive)
                     ? QString::fromUtf8("Нет установленных модулей категории «Библия»")
                     : QString::fromUtf8("Нет установленных модулей «Комментарии» / «Толкования»")), list);
            empty->setFlags(Qt::ItemIsEnabled);
        } else {
            for (const QString &name : m_filterAllNames) {
                auto *item = new QListWidgetItem(name, list);
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
                item->setCheckState(m_filterEnabled.contains(name) ? Qt::Checked : Qt::Unchecked);
            }
        }
        lay->addWidget(list, 1);

        auto *btnRow = new QHBoxLayout;
        auto *btnAll = new QPushButton(QString::fromUtf8("Отметить все"), &dlg);
        auto *btnNone = new QPushButton(QString::fromUtf8("Снять все"), &dlg);
        btnRow->addWidget(btnAll);
        btnRow->addWidget(btnNone);
        btnRow->addStretch(1);
        lay->addLayout(btnRow);

        auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        box->button(QDialogButtonBox::Ok)->setText(QString::fromUtf8("Применить"));
        box->button(QDialogButtonBox::Cancel)->setText(QString::fromUtf8("Отмена"));
        lay->addWidget(box);
        QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

        QObject::connect(btnAll, &QPushButton::clicked, list, [list]() {
            for (int i = 0; i < list->count(); ++i) {
                QListWidgetItem *it = list->item(i);
                if (it && (it->flags() & Qt::ItemIsUserCheckable))
                    it->setCheckState(Qt::Checked);
            }
        });
        QObject::connect(btnNone, &QPushButton::clicked, list, [list]() {
            for (int i = 0; i < list->count(); ++i) {
                QListWidgetItem *it = list->item(i);
                if (it && (it->flags() & Qt::ItemIsUserCheckable))
                    it->setCheckState(Qt::Unchecked);
            }
        });

        if (dlg.exec() != QDialog::Accepted)
            return;

        m_filterEnabled.clear();
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *it = list->item(i);
            if (it && (it->flags() & Qt::ItemIsUserCheckable) && it->checkState() == Qt::Checked)
                m_filterEnabled.insert(it->text());
        }
        saveFilterEnabledToSettings();
        ensureSectionsForEnabled();
        rebuildCommentaryHtml();
        updateFilterButtonState();
        applyPage();
    }

    void applyPage()
    {
        if (!m_browser)
            return;
        setWindowTitle(m_currentTitle.isEmpty() ? QString::fromUtf8("Справка") : m_currentTitle);
        applyPaperStyle();
        const QString linked = linkifyStrongNums(linkifyBibleRefs(m_currentHtml));
        m_browser->setHtml(wrapHtml(linked));
        if (m_backBtn)
            m_backBtn->setEnabled(!m_history.isEmpty());
        if (!isVisible())
            show();
        raise();
        activateWindow();
    }

    QTextBrowser *m_browser = nullptr;
    QPushButton *m_backBtn = nullptr;
    QPushButton *m_filterBtn = nullptr;
    QPushButton *m_fontMinus = nullptr;
    QPushButton *m_fontPlus = nullptr;
    QLabel *m_fontLabel = nullptr;
    int m_fontPt = 14;
    QList<QPair<QString, QString>> m_history;
    QString m_currentTitle;
    QString m_currentHtml;
    bool m_isCommentaryMode = false;
    QString m_commentHeader;
    QVector<QPair<QString, QString>> m_commentSections;
    QStringList m_filterAllNames;
    QSet<QString> m_filterEnabled;
    QString m_filterDialogTitle;
    std::function<QString(const QString &)> m_sectionLoader;
    std::function<void(const QUrl &)> m_externalAnchorHandler;
    bool m_nestedRequest = false;
};

class SmoothWheelFilter : public QObject
{
public:
    explicit SmoothWheelFilter(QScrollBar *bar, QObject *parent = nullptr)
        : QObject(parent)
        , m_bar(bar)
    {
        m_anim = new QPropertyAnimation(bar, "value", this);
        m_anim->setDuration(180);
        m_anim->setEasingCurve(QEasingCurve::OutCubic);
    }

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (!m_bar || event->type() != QEvent::Wheel)
            return QObject::eventFilter(obj, event);

        auto *we = static_cast<QWheelEvent *>(event);
        // Тачпад / горизонталь — не трогаем
        if (we->angleDelta().y() == 0)
            return QObject::eventFilter(obj, event);

        const int delta = we->angleDelta().y();
        // Один «щелчок» ≈ 120; крутим примерно на 3 строки
        const int step = m_bar->singleStep() > 0 ? m_bar->singleStep() * 3 : 60;
        int target;
        if (m_anim->state() == QAbstractAnimation::Running) {
            target = m_anim->endValue().toInt();
            m_anim->stop();
        } else {
            target = m_bar->value();
        }
        target -= (delta / 120.0) * step;
        target = qBound(m_bar->minimum(), target, m_bar->maximum());

        m_anim->setStartValue(m_bar->value());
        m_anim->setEndValue(target);
        m_anim->start();
        return true; // съели событие
    }

private:
    QScrollBar *m_bar = nullptr;
    QPropertyAnimation *m_anim = nullptr;
};

BibleView::BibleView(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(4);

    auto *topLayout = new QHBoxLayout;
    m_moduleLabel = new QLabel(QString::fromUtf8("Модуль не выбран"), this);
    m_moduleLabel->setStyleSheet("font-weight: 600;");
    topLayout->addWidget(m_moduleLabel, 1);
    m_loadBtn = new QPushButton(QString::fromUtf8("Выбрать книгу…"), this);
    topLayout->addWidget(m_loadBtn);
    connect(m_loadBtn, &QPushButton::clicked, this, &BibleView::requestLoadModule);
    mainLayout->addLayout(topLayout);

    // Навигация
    auto *navLayout = new QHBoxLayout;
    navLayout->setSpacing(4);

    auto makeNavLabel = [this](const QString &text) {
        auto *lb = new QLabel(text, this);
        lb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        lb->setMinimumWidth(lb->fontMetrics().horizontalAdvance(text) + 4);
        return lb;
    };

    navLayout->addWidget(makeNavLabel(QString::fromUtf8("Книга:")));
    m_bookCombo = new AnchoredComboBox(this);
    m_bookCombo->setMinimumWidth(100);
    m_bookCombo->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    navLayout->addWidget(m_bookCombo);

    m_chapterNavLabel = makeNavLabel(QString::fromUtf8("Глава:"));
    navLayout->addWidget(m_chapterNavLabel);
    m_chapterCombo = new AnchoredComboBox(this);
    m_chapterCombo->setMinimumWidth(56);
    m_chapterCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_chapterCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    navLayout->addWidget(m_chapterCombo);

    m_prevBtn = new QPushButton(QString::fromUtf8("◀"), this);
    m_prevBtn->setToolTip(QString::fromUtf8("Предыдущая глава (←)"));
    m_prevBtn->setFixedSize(28, 28);
    m_prevBtn->setMaximumWidth(28);
    navLayout->addWidget(m_prevBtn);

    m_nextBtn = new QPushButton(QString::fromUtf8("▶"), this);
    m_nextBtn->setToolTip(QString::fromUtf8("Следующая глава (→)"));
    m_nextBtn->setFixedSize(28, 28);
    m_nextBtn->setMaximumWidth(28);
    navLayout->addWidget(m_nextBtn);

    m_chapterLabel = new QLabel(this);
    m_chapterLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    m_chapterLabel->setMinimumWidth(36);
    navLayout->addWidget(m_chapterLabel);

    navLayout->addSpacing(6);
    navLayout->addWidget(makeNavLabel(QString::fromUtf8("Стих:")));
    m_verseCombo = new AnchoredComboBox(this);
    m_verseCombo->setMinimumWidth(52);
    m_verseCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_verseCombo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_verseCombo->setToolTip(QString::fromUtf8("Выбор стиха"));
    navLayout->addWidget(m_verseCombo);

    navLayout->addSpacing(6);
    navLayout->addWidget(makeNavLabel(QString::fromUtf8("Шрифт:")));
    auto *fontMinus = new QPushButton("A−", this);
    fontMinus->setFixedWidth(36);
    auto *fontPlus = new QPushButton("A+", this);
    fontPlus->setFixedWidth(36);
    m_fontLabel = new QLabel("13", this);
    navLayout->addWidget(fontMinus);
    navLayout->addWidget(m_fontLabel);
    navLayout->addWidget(fontPlus);
    connect(fontMinus, &QPushButton::clicked, this, &BibleView::onFontSmaller);
    connect(fontPlus, &QPushButton::clicked, this, &BibleView::onFontBigger);

    navLayout->addStretch();
    mainLayout->addLayout(navLayout);

    connect(m_prevBtn, &QPushButton::clicked, this, &BibleView::onPrevChapter);
    connect(m_nextBtn, &QPushButton::clicked, this, &BibleView::onNextChapter);
    connect(m_verseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BibleView::onVerseChanged);


    // Поиск
    auto *searchLayout = new QHBoxLayout;
    m_searchEdit = new QLineEdit(this);
    // Системный placeholder часто полупрозрачный — рисуем свою яркую подсказку
    m_searchEdit->setPlaceholderText(QString());
    m_searchEdit->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  color: #ffffff;"
        "  background-color: rgba(0,0,0,40%);"
        "  border: 1px solid #666666;"
        "  border-radius: 3px;"
        "  padding: 4px 8px;"
        "  selection-background-color: #5a7aaa;"
        "  selection-color: #ffffff;"
        "}"
    ));
    searchLayout->addWidget(m_searchEdit, 1);

    // Белая непрозрачная подсказка поверх поля (пока пусто)
    {
        auto *hint = new QLabel(QString::fromUtf8("Поиск"), m_searchEdit);
        hint->setObjectName(QStringLiteral("searchHint"));
        hint->setStyleSheet(QStringLiteral(
            "QLabel#searchHint {"
            "  color: #ffffff;"
            "  background: transparent;"
            "  padding-left: 8px;"
            "  font-size: 13px;"
            "}"
        ));
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        hint->setGeometry(0, 0, m_searchEdit->width(), m_searchEdit->height());
        auto reposition = [hint](QLineEdit *edit) {
            if (!hint || !edit) return;
            hint->setGeometry(2, 0, qMax(10, edit->width() - 4), edit->height());
            hint->setVisible(edit->text().isEmpty());
        };
        m_searchEdit->installEventFilter(this);
        QObject::connect(m_searchEdit, &QLineEdit::textChanged, this, [hint](const QString &t) {
            if (hint) hint->setVisible(t.isEmpty());
        });
        QTimer::singleShot(0, m_searchEdit, [m_searchEdit = m_searchEdit, hint, reposition]() {
            reposition(m_searchEdit);
        });
        m_searchEdit->setProperty("hasSearchHint", true);
        hint->raise();
    }

    // Маленькая кнопка очистки поля поиска
    auto *clearFieldBtn = new QPushButton(QString::fromUtf8("✕"), this);
    clearFieldBtn->setFixedSize(28, 28);
    clearFieldBtn->setToolTip(QString::fromUtf8("Очистить поле поиска"));
    clearFieldBtn->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  font-size: 12px;"
        "  padding: 0;"
        "  min-width: 28px;"
        "}"
    ));
    searchLayout->addWidget(clearFieldBtn);
    connect(clearFieldBtn, &QPushButton::clicked, this, [this]() {
        if (m_searchEdit)
            m_searchEdit->clear();
        onClearSearchResults();
    });

    auto *searchBtn = new QPushButton(QString::fromUtf8("Найти"), this);
    searchLayout->addWidget(searchBtn);
    connect(searchBtn, &QPushButton::clicked, this, &BibleView::onSearch);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &BibleView::onSearch);
    mainLayout->addLayout(searchLayout);



    m_contentSplitter = new QSplitter(Qt::Horizontal, this);

    m_textView = new QTextBrowser(this);
    m_textView->setOpenLinks(false);
    m_textView->setOpenExternalLinks(false);
    connect(m_textView, &QTextBrowser::anchorClicked, this, &BibleView::onAnchorClicked);
    m_textView->setReadOnly(true);
    m_textView->setContextMenuPolicy(Qt::CustomContextMenu);
    // Плавная прокрутка
    {
        QScrollBar *vsb = m_textView->verticalScrollBar();
        vsb->setSingleStep(24); // мельче шаг — мягче ощущения
        auto *smooth = new SmoothWheelFilter(vsb, m_textView);
        m_textView->viewport()->installEventFilter(smooth);
        // Кинетический скролл (тачпад / палец)
        QScroller::grabGesture(m_textView->viewport(), QScroller::TouchGesture);
        QScroller *sc = QScroller::scroller(m_textView->viewport());
        if (sc) {
            QScrollerProperties prop = sc->scrollerProperties();
            prop.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy,
                                 QVariant::fromValue(QScrollerProperties::OvershootWhenScrollable));
            prop.setScrollMetric(QScrollerProperties::DecelerationFactor, 0.12);
            prop.setScrollMetric(QScrollerProperties::DragVelocitySmoothingFactor, 0.8);
            prop.setScrollMetric(QScrollerProperties::FrameRate,
                                 QVariant::fromValue(QScrollerProperties::Fps60));
            sc->setScrollerProperties(prop);
        }
    }
    // Синхронный скролл
    connect(m_textView->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) {
        emit scrollRatioChanged(scrollRatio());
    });
    connect(m_textView, &QWidget::customContextMenuRequested,
            this, &BibleView::onTextContextMenu);
    m_contentSplitter->addWidget(m_textView);

    auto *side = new QWidget(this);
    auto *sideOuter = new QVBoxLayout(side);
    sideOuter->setContentsMargins(0, 0, 0, 0);
    m_sideTabs = new QTabWidget(side);

    // --- Вкладка: Закладки / поиск / параллели ---
    auto *sideTools = new QWidget(m_sideTabs);
    auto *sideLayout = new QVBoxLayout(sideTools);
    sideLayout->setContentsMargins(4, 4, 4, 4);

    sideLayout->addWidget(new QLabel(QString::fromUtf8("Закладки:"), sideTools));
    m_bookmarkList = new QListWidget(sideTools);
    m_bookmarkList->setMaximumHeight(140);
    sideLayout->addWidget(m_bookmarkList);
    connect(m_bookmarkList, &QListWidget::itemDoubleClicked, this, &BibleView::onBookmarkClicked);

    auto *bmBtnRow = new QHBoxLayout;
    auto *gotoBm = new QPushButton(QString::fromUtf8("Перейти"), sideTools);
    auto *delBm = new QPushButton(QString::fromUtf8("Удалить"), sideTools);
    delBm->setToolTip(QString::fromUtf8("Удалить выделенную закладку"));
    auto *clearBm = new QPushButton(QString::fromUtf8("Очистить"), sideTools);
    clearBm->setToolTip(QString::fromUtf8("Удалить все закладки этого модуля"));
    bmBtnRow->addWidget(gotoBm);
    bmBtnRow->addWidget(delBm);
    bmBtnRow->addWidget(clearBm);
    sideLayout->addLayout(bmBtnRow);
    connect(gotoBm, &QPushButton::clicked, this, &BibleView::onBookmarkClicked);
    connect(delBm, &QPushButton::clicked, this, &BibleView::onRemoveBookmark);
    connect(clearBm, &QPushButton::clicked, this, &BibleView::onClearBookmarks);

    {
        auto *srRow = new QHBoxLayout;
        srRow->addWidget(new QLabel(QString::fromUtf8("Результаты поиска:"), sideTools));
        srRow->addStretch();
        auto *clearSearchBtn = new QPushButton(QString::fromUtf8("Очистить"), sideTools);
        clearSearchBtn->setToolTip(QString::fromUtf8("Очистить результаты поиска и подсветку"));
        srRow->addWidget(clearSearchBtn);
        sideLayout->addLayout(srRow);
        connect(clearSearchBtn, &QPushButton::clicked, this, &BibleView::onClearSearchResults);
    }
    m_searchResults = new QListWidget(sideTools);
    sideLayout->addWidget(m_searchResults, 1);
    connect(m_searchResults, &QListWidget::itemClicked, this, &BibleView::onSearchResultClicked);

    sideLayout->addWidget(new QLabel(QString::fromUtf8("Параллельные места:"), sideTools));
    m_parallelList = new QListWidget(sideTools);
    m_parallelList->setMaximumHeight(120);
    sideLayout->addWidget(m_parallelList);
    connect(m_parallelList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (!item || !item->data(Qt::UserRole).isValid())
            return;
        const int b = item->data(Qt::UserRole).toInt();
        const int c = item->data(Qt::UserRole + 1).toInt();
        const int v = item->data(Qt::UserRole + 2).toInt();
        m_lastSearchQuery.clear();
        goTo(b, c, v);
        QTimer::singleShot(80, this, [this, b, c, v]() { revealParallelVerse(b, c, v); });
        QTimer::singleShot(250, this, [this, b, c, v]() { revealParallelVerse(b, c, v); });
    });

    m_sideTabs->addTab(sideTools, QString::fromUtf8("Закладки"));

    // --- Вкладка: История ---
    auto *histPage = new QWidget(m_sideTabs);
    auto *histLay = new QVBoxLayout(histPage);
    histLay->setContentsMargins(4, 4, 4, 4);
    histLay->addWidget(new QLabel(QString::fromUtf8(
        "Места чтения (модуль, книга, глава:стих):"), histPage));
    m_historyList = new QListWidget(histPage);
    histLay->addWidget(m_historyList, 1);
    connect(m_historyList, &QListWidget::itemDoubleClicked, this, &BibleView::onHistoryClicked);
    connect(m_historyList, &QListWidget::itemClicked, this, &BibleView::onHistoryClicked);

    auto *histBtnRow = new QHBoxLayout;
    auto *gotoHist = new QPushButton(QString::fromUtf8("Перейти"), histPage);
    auto *clearHist = new QPushButton(QString::fromUtf8("Очистить"), histPage);
    clearHist->setToolTip(QString::fromUtf8("Очистить всю историю чтения"));
    histBtnRow->addWidget(gotoHist);
    histBtnRow->addWidget(clearHist);
    histLay->addLayout(histBtnRow);
    connect(gotoHist, &QPushButton::clicked, this, &BibleView::onHistoryClicked);
    connect(clearHist, &QPushButton::clicked, this, &BibleView::onClearHistory);

    m_sideTabs->addTab(histPage, QString::fromUtf8("История"));


    sideOuter->addWidget(m_sideTabs);
    m_fontCombo = nullptr;

    m_contentSplitter->addWidget(side);
    m_contentSplitter->setChildrenCollapsible(false);
    m_contentSplitter->setStretchFactor(0, 0);
    m_contentSplitter->setStretchFactor(1, 0);
    mainLayout->addWidget(m_contentSplitter, 1);
    connect(m_contentSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        savePanelState(this);
    });
    // восстановить ширину текст/боковая панель после показа
    QTimer::singleShot(100, this, [this]() { restoreContentSplitter(); });
    QTimer::singleShot(400, this, [this]() { restoreContentSplitter(); });

    connect(m_bookCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BibleView::onBookChanged);
    connect(m_chapterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) {
                if (!m_chapterCombo || m_chapterCombo->currentData().isNull())
                    return;
                onChapterChanged(m_chapterCombo->currentData().toInt());
            });

    applyTextStyle();
    loadHistory();
}


bool BibleView::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == m_searchEdit && m_searchEdit) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show) {
            if (QLabel *hint = m_searchEdit->findChild<QLabel *>(QStringLiteral("searchHint"))) {
                hint->setGeometry(2, 0, qMax(10, m_searchEdit->width() - 4), m_searchEdit->height());
                hint->setVisible(m_searchEdit->text().isEmpty());
                hint->raise();
            }
        }
    }
    return QWidget::eventFilter(obj, event);
}

void BibleView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Left) {
        onPrevChapter();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Right) {
        onNextChapter();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void BibleView::fillChapterCombo(int book, int selectChapter)
{
    if (!m_chapterCombo)
        return;

    m_chapterCombo->blockSignals(true);
    m_chapterCombo->clear();

    QVector<int> chapters;
    if (m_module)
        chapters = m_module->chapterNumbers(book);
    if (chapters.isEmpty())
        chapters << 1;

    for (int c : chapters) {
        const QString label = (c == 0) ? QString::fromUtf8("Введение")
                                       : QString::number(c);
        m_chapterCombo->addItem(label, c);
    }

    int ix = m_chapterCombo->findData(selectChapter);
    if (ix < 0)
        ix = 0;
    m_chapterCombo->setCurrentIndex(ix);
    m_chapterCombo->blockSignals(false);

    if (m_chapterLabel)
        m_chapterLabel->setText(QString::fromUtf8("из %1").arg(chapters.size()));
    if (m_chapterNavLabel) {
        const QString word = m_module ? m_module->chapterLabel(book)
                                      : QString::fromUtf8("Глава");
        m_chapterNavLabel->setText(word + QLatin1Char(':'));
    }
}

void BibleView::fillVerseCombo(int book, int chapter, int selectVerse)
{
    if (!m_verseCombo)
        return;

    m_verseCombo->blockSignals(true);
    m_verseCombo->clear();

    QVector<int> verses;
    if (m_module)
        verses = m_module->verseNumbers(book, chapter);
    if (verses.isEmpty())
        verses << 1;

    for (int v : verses) {
        const QString label = (v == 0) ? QString::fromUtf8("Вступление")
                                       : QString::number(v);
        m_verseCombo->addItem(label, v);
    }
    m_verseCombo->setToolTip(QString::fromUtf8("Выбор стиха"));

    int ix = m_verseCombo->findData(selectVerse);
    if (ix < 0)
        ix = 0;
    m_verseCombo->setCurrentIndex(ix);
    m_verseCombo->blockSignals(false);
    m_currentVerse = m_verseCombo->currentData().toInt();
}


void BibleView::onPrevChapter()
{
    if (!m_module || m_bookCombo->count() == 0)
        return;

    const int idx = m_chapterCombo->currentIndex();
    if (idx > 0) {
        m_chapterCombo->blockSignals(true);
        m_chapterCombo->setCurrentIndex(idx - 1);
        m_chapterCombo->blockSignals(false);
        m_currentChapter = m_chapterCombo->currentData().toInt();
        m_currentVerse = 1;
        loadChapter();
        refillVerseCombo(1);
        return;
    }

    int bookIdx = m_bookCombo->currentIndex() - 1;
    while (bookIdx >= 0 && m_bookCombo->itemData(bookIdx).toInt() <= 0)
        --bookIdx;
    if (bookIdx >= 0) {
        m_bookCombo->blockSignals(true);
        m_bookCombo->setCurrentIndex(bookIdx);
        m_bookCombo->blockSignals(false);
        m_currentBook = m_bookCombo->itemData(bookIdx).toInt();
        const QVector<int> chapters = m_module->chapterNumbers(m_currentBook);
        const int last = chapters.isEmpty() ? 1 : chapters.last();
        fillChapterCombo(m_currentBook, last);
        m_currentChapter = m_chapterCombo->currentData().toInt();
        m_currentVerse = 1;
        loadChapter();
        refillVerseCombo(1);
    }
}

void BibleView::onNextChapter()
{
    if (!m_module || m_bookCombo->count() == 0)
        return;

    const int idx = m_chapterCombo->currentIndex();
    if (idx >= 0 && idx + 1 < m_chapterCombo->count()) {
        m_chapterCombo->blockSignals(true);
        m_chapterCombo->setCurrentIndex(idx + 1);
        m_chapterCombo->blockSignals(false);
        m_currentChapter = m_chapterCombo->currentData().toInt();
        m_currentVerse = 1;
        loadChapter();
        refillVerseCombo(1);
        return;
    }

    int bookIdx = m_bookCombo->currentIndex() + 1;
    while (bookIdx < m_bookCombo->count() && m_bookCombo->itemData(bookIdx).toInt() <= 0)
        ++bookIdx;
    if (bookIdx < m_bookCombo->count()) {
        m_bookCombo->blockSignals(true);
        m_bookCombo->setCurrentIndex(bookIdx);
        m_bookCombo->blockSignals(false);
        m_currentBook = m_bookCombo->itemData(bookIdx).toInt();
        fillChapterCombo(m_currentBook, 1);
        m_currentChapter = m_chapterCombo->currentData().toInt();
        m_currentVerse = 1;
        loadChapter();
        refillVerseCombo(1);
    }
}

QString BibleView::bookmarkKey() const
{
    if (!m_module) return "none";
    return m_module->name();
}

void BibleView::loadBookmarks()
{
    refreshBookmarkList();
}

void BibleView::saveBookmarks()
{
    // список уже в QSettings через refresh при add/remove
}

void BibleView::refreshBookmarkList()
{
    m_bookmarkList->clear();
    if (!m_module) return;

    QSettings &s = appSettings();
    QStringList list = s.value("bookmarks/" + bookmarkKey()).toStringList();
    for (const QString &entry : list) {
        // format: bookId|chapter|label|snippet
        QStringList parts = entry.split('|');
        if (parts.size() >= 3) {
            auto *item = new QListWidgetItem(parts[2], m_bookmarkList);
            item->setData(Qt::UserRole, parts[0].toInt());
            item->setData(Qt::UserRole + 1, parts[1].toInt());
            if (parts.size() >= 4)
                item->setData(Qt::UserRole + 2, parts[3]);
            else
                item->setData(Qt::UserRole + 2, QString());
        }
    }
}

void BibleView::addBookmarkWithLabel(const QString &label, const QString &snippet)
{
    if (!m_module || m_bookCombo->currentIndex() < 0)
        return;

    int book = m_bookCombo->currentData().toInt();
    int chapter = m_chapterCombo->currentData().toInt();
    QString safeLabel = label;
    safeLabel.replace(QLatin1Char('|'), QLatin1Char('/'));
    QString safeSnippet = snippet.simplified();
    safeSnippet.replace(QLatin1Char('|'), QLatin1Char('/'));
    if (safeSnippet.length() > 200)
        safeSnippet = safeSnippet.left(200);

    QString entry = QString("%1|%2|%3|%4").arg(book).arg(chapter).arg(safeLabel).arg(safeSnippet);

    QSettings &s = appSettings();
    QString key = "bookmarks/" + bookmarkKey();
    QStringList list = s.value(key).toStringList();
    if (!list.contains(entry)) {
        list.append(entry);
        s.setValue(key, list);
        s.sync();
    }
    refreshBookmarkList();
}

void BibleView::onAddBookmark()
{
    if (!m_module || m_bookCombo->currentIndex() < 0) return;
    QString label = QString("%1 %2").arg(m_bookCombo->currentText()).arg(m_chapterCombo->currentData().toInt());
    addBookmarkWithLabel(label);
}

void BibleView::onTextContextMenu(const QPoint &pos)
{
    if (!m_textView)
        return;

    QString selected = m_textView->textCursor().selectedText();
    // QTextDocument may use U+2029 as paragraph separator
    selected.replace(QChar(0x2029), QChar(' '));
    selected = selected.trimmed();
    selected = selected.simplified();

    QMenu menu(m_textView);

    QAction *actBookmark = menu.addAction(QString::fromUtf8("В закладки"));
    if (!m_module) {
        actBookmark->setEnabled(false);
    } else if (selected.isEmpty()) {
        actBookmark->setText(QString::fromUtf8("В закладки (текущая глава)"));
    }

    QAction *actCopy = menu.addAction(QString::fromUtf8("Копировать"));
    actCopy->setEnabled(!selected.isEmpty());

    menu.addSeparator();
    QAction *actSelectAll = menu.addAction(QString::fromUtf8("Выделить всё"));

    QAction *chosen = menu.exec(m_textView->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == actBookmark) {
        if (!selected.isEmpty()) {
            QString snippet = selected;
            if (snippet.length() > 60)
                snippet = snippet.left(57) + QString::fromUtf8("…");
            QString label = QString::fromUtf8("%1 %2 — «%3»")
                                .arg(m_bookCombo->currentText())
                                .arg(m_chapterCombo->currentData().toInt())
                                .arg(snippet);
            addBookmarkWithLabel(label, selected);
        } else {
            onAddBookmark();
        }
    } else if (chosen == actCopy) {
        m_textView->copy();
    } else if (chosen == actSelectAll) {
        m_textView->selectAll();
    }
}

void BibleView::revealTextSnippet(const QString &snippet)
{
    if (!m_textView || snippet.trimmed().isEmpty())
        return;

    // Только тот текст, который пользователь сохранил в закладку
    const QString needle = snippet.trimmed().simplified();
    QTextDocument *doc = m_textView->document();
    if (!doc)
        return;

    QTextCursor found = doc->find(needle, 0);
    if (found.isNull() && needle.length() > 30) {
        // допуск: первые 30 символов фразы, если в тексте чуть другая пунктуация
        found = doc->find(needle.left(30), 0);
        if (!found.isNull()) {
            // расширить выделение до длины needle по возможности
            int startPos = found.selectionStart();
            QTextCursor ext(doc);
            ext.setPosition(startPos);
            int endPos = qMin(startPos + needle.length(), doc->characterCount() - 1);
            ext.setPosition(endPos, QTextCursor::KeepAnchor);
            found = ext;
        }
    }
    if (found.isNull())
        return;

    // Жёлтая подсветка только этого фрагмента
    QTextEdit::ExtraSelection sel;
    sel.cursor = found;
    sel.format.setBackground(QColor(255, 226, 138));
    sel.format.setForeground(QColor(26, 16, 0));
    m_textView->setExtraSelections({sel});

    m_textView->setTextCursor(found);
    m_textView->ensureCursorVisible();

    QScrollBar *sb = m_textView->verticalScrollBar();
    if (sb) {
        const QRect r = m_textView->cursorRect(found);
        const int viewH = m_textView->viewport()->height();
        if (r.top() < 20 || r.bottom() > viewH - 20) {
            const int delta = r.center().y() - viewH / 2;
            sb->setValue(sb->value() + delta);
        }
    }
}


void BibleView::revealParallelVerse(int book, int chapter, int verse)
{
    if (!m_textView || !m_module || verse < 1)
        return;

    m_textView->scrollToAnchor(QStringLiteral("v%1").arg(verse));

    QString verseText = m_module->getVerseText(book, chapter, verse);
    verseText = verseText.trimmed().simplified();
    {
        const QString lead = QString::number(verse);
        if (verseText.startsWith(lead)) {
            verseText = verseText.mid(lead.size());
            if (verseText.startsWith(QLatin1Char('.')) || verseText.startsWith(QLatin1Char(')'))
                || verseText.startsWith(QLatin1Char(':')))
                verseText = verseText.mid(1);
            verseText = verseText.trimmed();
        }
    }
    if (verseText.isEmpty())
        return;

    QString needle = verseText;
    if (needle.length() > 120)
        needle = needle.left(120);

    QTextDocument *doc = m_textView->document();
    if (!doc)
        return;

    QTextCursor found = doc->find(needle, 0);
    if (found.isNull() && needle.length() > 40)
        found = doc->find(needle.left(40), 0);
    if (found.isNull())
        return;

    QTextEdit::ExtraSelection sel;
    sel.cursor = found;
    sel.format.setBackground(QColor(255, 226, 138));
    sel.format.setForeground(QColor(26, 16, 0));
    m_textView->setExtraSelections({sel});
    m_textView->setTextCursor(found);
    m_textView->ensureCursorVisible();

    QScrollBar *sb = m_textView->verticalScrollBar();
    if (sb) {
        const QRect r = m_textView->cursorRect(found);
        const int viewH = m_textView->viewport()->height();
        if (r.top() < 20 || r.bottom() > viewH - 20)
            sb->setValue(sb->value() + (r.center().y() - viewH / 2));
    }
}

void BibleView::onBookmarkClicked()
{
    auto *item = m_bookmarkList->currentItem();
    if (!item)
        return;
    const int book = item->data(Qt::UserRole).toInt();
    const int chapter = item->data(Qt::UserRole + 1).toInt();
    const QString snippet = item->data(Qt::UserRole + 2).toString().trimmed();

    m_pendingSnippet = snippet;
    // Не используем поиск по словам — только точная фраза закладки
    m_lastSearchQuery.clear();

    goTo(book, chapter, 1);

    const QString sn = snippet;
    QTimer::singleShot(80, this, [this, sn]() { revealTextSnippet(sn); });
    QTimer::singleShot(250, this, [this, sn]() { revealTextSnippet(sn); });
}

void BibleView::onRemoveBookmark()
{
    auto *item = m_bookmarkList->currentItem();
    if (!item || !m_module)
        return;

    const int book = item->data(Qt::UserRole).toInt();
    const int chapter = item->data(Qt::UserRole + 1).toInt();
    const QString label = item->text();
    const QString snippet = item->data(Qt::UserRole + 2).toString();

    // Формат: book|chapter|label|snippet
    QString entry = QString("%1|%2|%3|%4").arg(book).arg(chapter).arg(label).arg(snippet);
    QString entryOld = QString("%1|%2|%3").arg(book).arg(chapter).arg(label);

    QSettings &s = appSettings();
    const QString key = "bookmarks/" + bookmarkKey();
    QStringList list = s.value(key).toStringList();

    // Удаляем только выбранную запись
    bool removed = false;
    for (int i = list.size() - 1; i >= 0; --i) {
        const QString &e = list.at(i);
        if (e == entry || e == entryOld) {
            list.removeAt(i);
            removed = true;
            break; // только одну — выделенную
        }
        // совпадение по book|chapter|label (если snippet чуть отличается)
        QStringList parts = e.split('|');
        if (parts.size() >= 3
            && parts[0].toInt() == book
            && parts[1].toInt() == chapter
            && parts[2] == label) {
            list.removeAt(i);
            removed = true;
            break;
        }
    }
    if (removed) {
        s.setValue(key, list);
        s.sync();
        refreshBookmarkList();
        if (m_textView)
            m_textView->setExtraSelections({});
    }
}


void BibleView::onClearBookmarks()
{
    if (!m_module)
        return;
    const int ret = QMessageBox::question(
        this,
        QString::fromUtf8("Очистить закладки"),
        QString::fromUtf8("Удалить все закладки для модуля «%1»?").arg(m_module->name()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (ret != QMessageBox::Yes)
        return;
    QSettings &s = appSettings();
    s.remove("bookmarks/" + bookmarkKey());
    s.sync();
    refreshBookmarkList();
    if (m_textView)
        m_textView->setExtraSelections({});
}


void BibleView::restoreContentSplitter()
{
    if (!m_contentSplitter)
        return;
    QString key = QStringLiteral("panel/left");
    if (objectName() == QLatin1String("panelRight"))
        key = QStringLiteral("panel/right");
    QSettings &st = appSettings();
    const int a = st.value(key + QStringLiteral("/splitText"), -1).toInt();
    const int b = st.value(key + QStringLiteral("/splitSide"), -1).toInt();
    if (a > 50 && b > 20)
        m_contentSplitter->setSizes(QList<int>() << a << b);
}




double BibleView::scrollRatio() const
{
    if (!m_textView)
        return 0.0;
    QScrollBar *sb = m_textView->verticalScrollBar();
    if (!sb)
        return 0.0;
    const int maxv = sb->maximum();
    if (maxv <= 0)
        return 0.0;
    return double(sb->value()) / double(maxv);
}

void BibleView::setScrollRatio(double ratio)
{
    if (!m_textView)
        return;
    QScrollBar *sb = m_textView->verticalScrollBar();
    if (!sb)
        return;
    const int maxv = sb->maximum();
    if (maxv <= 0)
        return;
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;
    const int target = int(ratio * maxv + 0.5);
    if (sb->value() != target)
        sb->setValue(target);
}

void BibleView::setActiveHighlight(bool active)
{
    m_activeHighlight = active;
    // Никакого setStyleSheet на панель — иначе QComboBox открывается «в космос»
    setStyleSheet(QString());
    if (m_activeBanner) {
        if (active) {
            m_activeBanner->setText(QString::fromUtf8("● Активное окно"));
            m_activeBanner->setStyleSheet(QStringLiteral(
                "QLabel {"
                "  background-color: rgba(255, 255, 255, 0.92);"
                "  color: #444444;"
                "  font-weight: 600;"
                "  font-size: 11px;"
                "  border: 1px solid rgba(255, 255, 255, 0.5);"
                "  border-radius: 4px;"
                "  padding: 2px 8px;"
                "}"
            ));
            m_activeBanner->setVisible(true);
        } else {
            m_activeBanner->clear();
            m_activeBanner->setVisible(false);
        }
    }
    update();
}

void BibleView::setFontSize(int points)
{
    m_fontSize = qBound(10, points, 28);
    if (m_fontLabel)
        m_fontLabel->setText(QString::number(m_fontSize));
    if (auto *lbl = findChild<QLabel*>(QStringLiteral("fontTabSizeLabel")))
        lbl->setText(QString::number(m_fontSize));
    applyTextStyle();
    loadChapter();
    savePanelState(this);
}

void BibleView::setFontFamily(const QString &family)
{
    if (family.trimmed().isEmpty())
        return;
    m_fontFamily = family.trimmed();
    if (m_fontCombo) {
        m_fontCombo->blockSignals(true);
        m_fontCombo->setCurrentFont(QFont(m_fontFamily));
        m_fontCombo->blockSignals(false);
    }
    applyTextStyle();
    loadChapter();
    savePanelState(this);
}

void BibleView::populateFontCombo()
{
    if (!m_fontCombo)
        return;
    // предпочитаемые в начале списка — через setCurrentFont
    m_fontCombo->setCurrentFont(QFont(m_fontFamily));
}

void BibleView::onFontBigger() { setFontSize(m_fontSize + 1); }
void BibleView::onFontSmaller() { setFontSize(m_fontSize - 1); }

void BibleView::applyTextStyle()
{
    if (!m_textView)
        return;
    const QString family = m_fontFamily.isEmpty() ? QStringLiteral("Noto Serif") : m_fontFamily;
    m_textView->setStyleSheet(
        QStringLiteral(
            "QTextBrowser {"
            "  background-color: #f7f0e0;"
            "  color: #2c1810;"
            "  border: 1px solid #d4c4a8;"
            "  border-radius: 4px;"
            "  padding: 14px;"
            "  font-family: \"%1\", \"Noto Serif\", \"Gentium Plus\", \"Noto Serif Hebrew\", \"FreeSerif\", serif;"
            "  font-size: %2pt;"
            "  selection-background-color: #e0d0a0;"
            "}"
            "QTextBrowser QScrollBar:vertical {"
            "  background: #f0e6d0; width: 14px; margin: 0; border-radius: 7px;"
            "}"
            "QTextBrowser QScrollBar::handle:vertical {"
            "  background: #c4b090; min-height: 32px; border-radius: 7px; border: 1px solid #a89070;"
            "}"
            "QTextBrowser QScrollBar::handle:vertical:hover { background: #b09a78; }"
            "QTextBrowser QScrollBar::add-line:vertical,"
            "QTextBrowser QScrollBar::sub-line:vertical { height: 0; background: none; }"
            "QTextBrowser QScrollBar::add-page:vertical,"
            "QTextBrowser QScrollBar::sub-page:vertical { background: #f0e6d0; }"
            "QTextBrowser QScrollBar:horizontal {"
            "  background: #f0e6d0; height: 14px; margin: 0; border-radius: 7px;"
            "}"
            "QTextBrowser QScrollBar::handle:horizontal {"
            "  background: #c4b090; min-width: 32px; border-radius: 7px; border: 1px solid #a89070;"
            "}"
            "QTextBrowser QScrollBar::handle:horizontal:hover { background: #b09a78; }"
            "QTextBrowser QScrollBar::add-line:horizontal,"
            "QTextBrowser QScrollBar::sub-line:horizontal { width: 0; background: none; }"
            "QTextBrowser QScrollBar::add-page:horizontal,"
            "QTextBrowser QScrollBar::sub-page:horizontal { background: #f0e6d0; }"
        ).arg(family, QString::number(m_fontSize))
    );
}

namespace {

bool isNewTestamentBookName(const QString &fullName, const QString &shortName = QString())
{
    auto norm = [](QString s) {
        s = s.trimmed().toLower();
        s.replace(QString::fromUtf8("ё"), QString::fromUtf8("е"));
        return s;
    };
    const QString n = norm(fullName);
    const QString s = norm(shortName);

    // Явно не НЗ (апокрифы / ВЗ, которые могут пересечься по подстроке)
    if (n.contains(QString::fromUtf8("иудиф")) || n.contains(QString::fromUtf8("сирах"))
        || n.contains(QString::fromUtf8("товий")) || n.contains(QString::fromUtf8("маткав"))
        || n.contains(QString::fromUtf8("маккав")))
        return false;

    // Короткие коды НЗ
    static const char *ntShort[] = {
        "мф", "мат", "mk", "мк", "мар", "лк", "лук", "ин", "иоан",
        "деян", "рим", "1кор", "2кор", "гал", "еф", "флп", "кол",
        "1фес", "2фес", "1тим", "2тим", "тит", "флм", "евр", "иак",
        "1пет", "2пет", "1ин", "2ин", "3ин", "иуд", "откр", "откровение"
    };
    for (const char *code : ntShort) {
        if (!s.isEmpty() && s == QString::fromUtf8(code))
            return true;
    }

    // Евангелия
    if (n.contains(QString::fromUtf8("от матфе")) || n.startsWith(QString::fromUtf8("матфе"))
        || n.contains(QString::fromUtf8("ев. от матф")) || n.contains(QString::fromUtf8("евангелие от матф")))
        return true;
    if (n.contains(QString::fromUtf8("от марк")) || n.startsWith(QString::fromUtf8("марк"))
        || n.contains(QString::fromUtf8("евангелие от марк")))
        return true;
    if (n.contains(QString::fromUtf8("от лук")) || n.startsWith(QString::fromUtf8("лук"))
        || n.contains(QString::fromUtf8("евангелие от лук")))
        return true;
    if (n.contains(QString::fromUtf8("от иоанн")) || n.contains(QString::fromUtf8("евангелие от иоанн")))
        return true;
    // Голое «Иоанна» / «Ин» без 1/2/3 — Евангелие
    if ((n == QString::fromUtf8("иоанна") || n == QString::fromUtf8("ин"))
        && !n.contains(QLatin1Char('1')) && !n.contains(QLatin1Char('2')) && !n.contains(QLatin1Char('3')))
        return true;

    if (n.startsWith(QString::fromUtf8("деяния")) || n.contains(QString::fromUtf8("деяния апостол")))
        return true;
    if (n.contains(QString::fromUtf8("римлян")))
        return true;
    if (n.contains(QString::fromUtf8("коринф")))
        return true;
    if (n.contains(QString::fromUtf8("галат")))
        return true;
    if (n.contains(QString::fromUtf8("ефес")))
        return true;
    if (n.contains(QString::fromUtf8("филиппи")))
        return true;
    if (n.contains(QString::fromUtf8("колосс")))
        return true;
    if (n.contains(QString::fromUtf8("фессалон")))
        return true;
    if (n.contains(QString::fromUtf8("тимоф")))
        return true;
    if (n.startsWith(QString::fromUtf8("титу")) || n.contains(QString::fromUtf8("к титу")))
        return true;
    if (n.contains(QString::fromUtf8("филимон")))
        return true;
    if (n.contains(QString::fromUtf8("евреям")))
        return true;
    if (n.contains(QString::fromUtf8("иаков")))
        return true;
    if (n.contains(QString::fromUtf8("петра")))
        return true;
    // 1–3 Иоанна
    if (n.contains(QString::fromUtf8("иоанна")) && (n.contains(QLatin1Char('1')) || n.contains(QLatin1Char('2'))
            || n.contains(QLatin1Char('3')) || n.contains(QString::fromUtf8("1-"))
            || n.contains(QString::fromUtf8("2-")) || n.contains(QString::fromUtf8("3-"))
            || n.startsWith(QString::fromUtf8("1 ")) || n.startsWith(QString::fromUtf8("2 "))
            || n.startsWith(QString::fromUtf8("3 "))))
        return true;
    if (n.contains(QString::fromUtf8("иуды")) || n.startsWith(QString::fromUtf8("иуда"))
        || n.contains(QString::fromUtf8("послание иуды")))
        return true;
    if (n.contains(QString::fromUtf8("откровен")) || n.contains(QString::fromUtf8("апокалипс")))
        return true;
    return false;
}

/** Делегат: заголовки ВЗ/НЗ по центру выпадающего списка */
class BookComboDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const int bookId = index.data(Qt::UserRole).toInt();
        if (bookId <= 0) {
            QStyleOptionViewItem opt = option;
            initStyleOption(&opt, index);
            opt.displayAlignment = Qt::AlignCenter;
            // Яркий цвет заголовка
            opt.palette.setColor(QPalette::Text, QColor(0xe6, 0x7e, 0x00));
            opt.palette.setColor(QPalette::WindowText, QColor(0xe6, 0x7e, 0x00));
            opt.palette.setColor(QPalette::HighlightedText, QColor(0xe6, 0x7e, 0x00));
            QFont f = opt.font;
            f.setBold(true);
            opt.font = f;
            opt.fontMetrics = QFontMetrics(f);

            painter->save();
            // Фон как у остальных пунктов
            if (opt.state & QStyle::State_Selected)
                painter->fillRect(opt.rect, opt.palette.highlight());
            else
                painter->fillRect(opt.rect, opt.palette.base());

            painter->setPen(QColor(0xe6, 0x7e, 0x00));
            painter->setFont(f);
            painter->drawText(opt.rect, Qt::AlignCenter, index.data(Qt::DisplayRole).toString());
            painter->restore();
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
    }
};

void ensureBookComboDelegate(QComboBox *combo)
{
    if (!combo || !combo->view())
        return;
    if (combo->view()->itemDelegate() && combo->view()->itemDelegate()->property("bookComboDelegate").toBool())
        return;
    auto *del = new BookComboDelegate(combo);
    del->setProperty("bookComboDelegate", true);
    combo->setItemDelegate(del);
    if (auto *lv = qobject_cast<QListView *>(combo->view()))
        lv->setTextElideMode(Qt::ElideNone);
}

void addBookComboHeader(QComboBox *combo, const QString &title)
{
    if (!combo)
        return;
    ensureBookComboDelegate(combo);
    const int row = combo->count();
    combo->addItem(title);
    combo->setItemData(row, -1); // не книга
    combo->setItemData(row, int(Qt::AlignCenter), Qt::TextAlignmentRole);
    if (auto *model = qobject_cast<QStandardItemModel *>(combo->model())) {
        if (QStandardItem *it = model->item(row)) {
            it->setFlags(Qt::ItemIsEnabled); // виден, но ниже отключим selectable через id
            it->setFlags(it->flags() & ~Qt::ItemIsSelectable);
            QFont f = it->font();
            f.setBold(true);
            it->setFont(f);
            it->setForeground(QBrush(QColor(0xe6, 0x7e, 0x00)));
            it->setTextAlignment(Qt::AlignCenter);
            it->setData(int(Qt::AlignCenter), Qt::TextAlignmentRole);
        }
    }
}

} // namespace

void BibleView::setModule(Module *module)
{
    const bool prevBlock = m_blockSettingsSave;
    m_blockSettingsSave = true;

    m_module = module;
    m_bookCombo->clear();
    ensureBookComboDelegate(m_bookCombo);
    m_searchResults->clear();
    m_parallelList->clear();

    if (!m_module || !m_module->isValid()) {
        m_moduleLabel->setText(QString::fromUtf8("Модуль не выбран"));
        setBrowserHtml(m_textView, QString::fromUtf8("<p style='color:#666'>Выберите модуль.</p>"));
        m_bookmarkList->clear();
        m_blockSettingsSave = prevBlock;
        return;
    }

    {
        const int nb = m_module->books().size();
        if (nb > 0)
            m_moduleLabel->setText(QString::fromUtf8("%1  ·  %2 кн.")
                                       .arg(m_module->name()).arg(nb));
        else
            m_moduleLabel->setText(m_module->name());
    }

    const QVector<BookInfo> books = m_module->books();
    const bool showTestaments = m_module->isBibleText() && !m_module->isDictionary()
                                && books.size() >= 10;
    // Схема нумерации: MyBible (10,20…470…) vs канон 1..66
    bool myBibleIds = false;
    int maxId = 0;
    for (const auto &b : books) {
        if (b.id > maxId) maxId = b.id;
        if (b.id > 66)
            myBibleIds = true;
    }
    bool otHeader = false;
    bool ntHeader = false;
    for (const auto &book : books) {
        if (showTestaments) {
            bool nt = isNewTestamentBookName(book.fullName, book.shortName);
            if (!nt) {
                // id только как запасной путь, если имя не распознано
                if (myBibleIds)
                    nt = (book.id >= 470); // MyBible: Матфей = 470
                else if (maxId <= 66 && books.size() >= 39)
                    nt = (book.id >= 40 && book.id <= 66); // протестантский 1..66
                // иначе не гадаем по id (чтобы «Числа»=40 в MyBible не стала НЗ)
            }
            if (!nt && !otHeader) {
                addBookComboHeader(m_bookCombo, QString::fromUtf8("—— Ветхий Завет ——"));
                otHeader = true;
            }
            if (nt && !ntHeader) {
                addBookComboHeader(m_bookCombo, QString::fromUtf8("—— Новый Завет ——"));
                ntHeader = true;
            }
        }
        m_bookCombo->addItem(book.fullName, book.id);
    }

    loadBookmarks();

    // Первая реальная книга, не заголовок
    int first = 0;
    while (first < m_bookCombo->count() && m_bookCombo->itemData(first).toInt() <= 0)
        ++first;
    if (first < m_bookCombo->count()) {
        m_bookCombo->setCurrentIndex(first);
        onBookChanged(first);
    }
    m_blockSettingsSave = prevBlock;
}

void BibleView::goTo(int book, int chapter, int verse)
{
    if (!m_module) return;
    const bool prevBlock = m_blockSettingsSave;
    m_blockSettingsSave = true;
    for (int i = 0; i < m_bookCombo->count(); ++i) {
        if (m_bookCombo->itemData(i).toInt() == book) {
            m_bookCombo->blockSignals(true);
            m_bookCombo->setCurrentIndex(i);
            m_bookCombo->blockSignals(false);
            break;
        }
    }
    m_currentBook = book;
    fillChapterCombo(book, chapter);
    m_currentChapter = m_chapterCombo->currentData().toInt();
    m_currentVerse = verse;
    loadChapter();
    refillVerseCombo(verse);
    if (verse > 1) {
        QTimer::singleShot(80, this, [this, book, chapter, verse]() {
            revealParallelVerse(book, chapter, verse);
        });
    }
    m_blockSettingsSave = prevBlock;
    addHistoryEntry(book, chapter, verse > 0 ? verse : 1);
    savePanelState(this);
    setFocus();
}

void BibleView::onBookChanged(int index)
{
    if (!m_module || index < 0)
        return;
    const int bookId = m_bookCombo->itemData(index).toInt();
    // Заголовок «Ветхий/Новый Завет» — не выбирать
    if (bookId <= 0) {
        int next = index + 1;
        while (next < m_bookCombo->count() && m_bookCombo->itemData(next).toInt() <= 0)
            ++next;
        if (next < m_bookCombo->count()) {
            m_bookCombo->blockSignals(true);
            m_bookCombo->setCurrentIndex(next);
            m_bookCombo->blockSignals(false);
            index = next;
        } else {
            return;
        }
    }
    m_currentBook = m_bookCombo->itemData(index).toInt();
    fillChapterCombo(m_currentBook, 1);
    m_currentChapter = m_chapterCombo->currentData().toInt();
    m_currentVerse = 1;
    loadChapter();
    refillVerseCombo(1);
    if (!m_blockSettingsSave)
        addHistoryEntry(m_currentBook, m_currentChapter, 1);
    savePanelState(this);
}

void BibleView::onChapterChanged(int chapter)
{
    if (!m_module)
        return;
    m_currentChapter = chapter;
    m_currentVerse = 1;
    loadChapter();
    if (!m_blockSettingsSave)
        addHistoryEntry(m_currentBook, m_currentChapter, 1);
    refillVerseCombo(1);
    savePanelState(this);
}


void BibleView::refillVerseCombo(int selectVerse)
{
    fillVerseCombo(m_currentBook, m_currentChapter, selectVerse);
}

void BibleView::onVerseChanged(int index)
{
    if (index < 0 || !m_verseCombo)
        return;
    const int v = m_verseCombo->itemData(index).toInt();
    if (v < 0)
        return;
    m_currentVerse = v;
    if (v > 0 && m_module && m_currentBook > 0 && m_currentChapter > 0) {
        QTimer::singleShot(30, this, [this, v]() {
            revealParallelVerse(m_currentBook, m_currentChapter, v);
        });
    }
    savePanelState(this);
}

void BibleView::loadChapter()
{
    if (!m_module || !m_textView) return;
    int index = m_bookCombo->currentIndex();
    if (index < 0) {
        setBrowserHtml(m_textView, QString::fromUtf8("<p style='color:#666'>Выберите книгу.</p>"));
        return;
    }

    m_currentBook = m_bookCombo->itemData(index).toInt();
    m_currentChapter = m_chapterCombo->currentData().toInt();
    if (m_currentBook <= 0 || m_currentChapter < 0) {
        setBrowserHtml(m_textView, QString::fromUtf8("<p style='color:#666'>Некорректная ссылка.</p>"));
        return;
    }

    const QString type = m_module->type().toLower();
    const bool isDictionary = type.contains(QLatin1String("dict"))
                              || type.contains(QString::fromUtf8("слов"))
                              || type.contains(QLatin1String("concord"));
    int limit = isDictionary ? 100 : -1;

    QString html = m_module->getChapterText(m_currentBook, m_currentChapter, m_lastSearchQuery, limit);
    // Номера Стронга в тексте (в т.ч. импортированные MyBible) — кликабельны
    if (!isDictionary && !html.isEmpty())
        html = linkifyStrongNums(linkifyBibleRefs(html));
    // Ссылки MyBible B:книга глава:стих → кликабельный mbible:
    {
        static const QRegularExpression re1(
            QStringLiteral("href\\s*=\\s*['\"]B:(\\d+)\\s+(\\d+):(\\d+)['\"]"),
            QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression re2(
            QStringLiteral("href\\s*=\\s*['\"]B:(\\d+):(\\d+):(\\d+)['\"]"),
            QRegularExpression::CaseInsensitiveOption);
        html.replace(re1, QStringLiteral("href=\"mbible:\\1/\\2/\\3\""));
        html.replace(re2, QStringLiteral("href=\"mbible:\\1/\\2/\\3\""));
    }

    if (html.isEmpty()) {
        setBrowserHtml(m_textView, QString::fromUtf8(
            "<p style='color:#666'>Нет текста для %1, глава %2.</p>")
            .arg(m_bookCombo->currentText()).arg(m_currentChapter));
    } else {
        const QString chapterTitle = (m_currentChapter == 0)
                                         ? QString::fromUtf8("Введение")
                                         : QString::number(m_currentChapter);
        const QString headerText = isDictionary
                                       ? m_bookCombo->currentText().toHtmlEscaped()
                                       : QString::fromUtf8("%1 %2")
                                             .arg(m_bookCombo->currentText().toHtmlEscaped(),
                                                  chapterTitle);
        QString header = QString(
            "<div style='margin:0 0 0.55em 0;'>"
            "<div style='font-weight:700; font-size:1.4em; color:#2c1810; margin:0 0 0.4em 0;'>%1</div>"
            "</div>")
                             .arg(headerText);

        // Красивые стрелки внизу главы: предыдущая / следующая
        QString prevLabel = QString::fromUtf8("◀  Предыдущая");
        QString nextLabel = QString::fromUtf8("Следующая  ▶");
        QString centerLabel;
        if (!isDictionary && m_currentChapter > 0) {
            const QString chWord = m_module ? m_module->chapterLabel(m_currentBook)
                                            : QString::fromUtf8("Глава");
            centerLabel = QStringLiteral("%1 %2").arg(chWord).arg(m_currentChapter);
        } else {
            centerLabel = headerText;
        }
        QString footer = QStringLiteral(
            "<div style='margin:1.6em 0 0.4em 0; padding-top:12px; border-top:1px solid #d4c4a8;'>"
            "<table width='100%' cellspacing='0' cellpadding='0' style='border:none;'>"
            "<tr>"
            "<td align='left' width='33%' style='vertical-align:middle;'>"
            "<a class='chnav' href='chnav:prev'>%1</a></td>"
            "<td align='center' width='34%' style='vertical-align:middle;"
            "color:#8a7a68; font-size:0.9em;'>%2</td>"
            "<td align='right' width='33%' style='vertical-align:middle;'>"
            "<a class='chnav' href='chnav:next'>%3</a></td>"
            "</tr></table></div>")
            .arg(prevLabel.toHtmlEscaped(), centerLabel.toHtmlEscaped(), nextLabel.toHtmlEscaped());

        setBrowserHtml(m_textView, header + html + footer);
        m_textView->moveCursor(QTextCursor::Start);
    }
    showParallelForCurrent();
    emit verseChanged(m_currentBook, m_currentChapter, m_currentVerse);
}




void BibleView::showParallelForCurrent()
{
    showParallelsForVerse(m_currentBook, m_currentChapter, m_currentVerse);
}


void BibleView::scrollToSearchMatch(const QString &query, int verse)
{
    if (!m_textView || query.trimmed().isEmpty())
        return;

    // 1) Сначала к якорю стиха
    if (verse > 0)
        m_textView->scrollToAnchor(QStringLiteral("v%1").arg(verse));

    QTextDocument *doc = m_textView->document();
    if (!doc)
        return;

    const QString phrase = query.trimmed().simplified();
    if (phrase.isEmpty())
        return;

    auto findNeedle = [&](const QString &needle) -> QTextCursor {
        if (needle.isEmpty())
            return QTextCursor();
        QTextCursor c = doc->find(needle, 0);
        if (c.isNull())
            c = doc->find(needle, QTextCursor(doc));
        return c;
    };

    // 2) Ищем целую фразу, затем отдельные слова
    QTextCursor found = findNeedle(phrase);
    if (found.isNull()) {
        // без лишних пробелов / регистр — Qt find по умолчанию case-insensitive
        const QStringList parts = phrase.split(QRegularExpression(QStringLiteral("\\s+")),
                                               Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            // пробуем первые 2–3 слова как подфразу
            found = findNeedle(parts.mid(0, qMin(3, parts.size())).join(QLatin1Char(' ')));
        }
        if (found.isNull() && !parts.isEmpty())
            found = findNeedle(parts.first());
    }
    if (found.isNull())
        return;

    QTextEdit::ExtraSelection sel;
    sel.cursor = found;
    sel.format.setBackground(QColor(255, 226, 138));
    sel.format.setForeground(QColor(26, 16, 0));
    m_textView->setExtraSelections({sel});

    m_textView->setTextCursor(found);
    m_textView->ensureCursorVisible();

    QScrollBar *sb = m_textView->verticalScrollBar();
    if (sb) {
        const QRect r = m_textView->cursorRect(found);
        const int viewH = m_textView->viewport()->height();
        if (r.top() < 40 || r.bottom() > viewH - 40) {
            const int delta = r.center().y() - viewH / 3;
            sb->setValue(sb->value() + delta);
        }
    }
}


void BibleView::onSearch()
{
    m_searchResults->clear();
    if (!m_module)
        return;

    const QString q = m_searchEdit->text().trimmed();
    m_lastSearchQuery = q;
    if (q.isEmpty()) {
        m_highlightVerse = 0;
        loadChapter();
        return;
    }

    // Поиск по ВСЕМУ модулю (все книги), не только текущая глава
    const int booksTotal = m_module->books().size();
    auto results = m_module->search(q, 10000);

    QSet<int> booksHit;
    for (const auto &r : results)
        booksHit.insert(r.book);

    for (const auto &r : results) {
        QString label = QString("%1 %2:%3 — %4")
                            .arg(r.bookName).arg(r.chapter).arg(r.verse).arg(r.snippet);
        auto *item = new QListWidgetItem(label, m_searchResults);
        item->setData(Qt::UserRole, r.book);
        item->setData(Qt::UserRole + 1, r.chapter);
        item->setData(Qt::UserRole + 2, r.verse);
    }
    if (results.isEmpty()) {
        m_searchResults->addItem(QString::fromUtf8(
            "Ничего не найдено по всем %1 книгам модуля").arg(booksTotal));
        m_highlightVerse = 0;
        loadChapter();
        return;
    }

    m_searchResults->insertItem(0, QString::fromUtf8(
        "Найдено: %1 в %2 книгах (из %3) — поиск по всему модулю")
        .arg(results.size()).arg(booksHit.size()).arg(booksTotal));
    m_searchResults->item(0)->setFlags(Qt::ItemIsEnabled);

    // Перейти к первому результату, подсветить, прокрутить к слову
    const auto &first = results.first();
    m_highlightVerse = first.verse;
    goTo(first.book, first.chapter, first.verse);
    m_searchResults->setCurrentRow(1); // строка после заголовка

    const QString qFind = m_lastSearchQuery;
    const int verse = first.verse;
    QTimer::singleShot(60, this, [this, qFind, verse]() {
        scrollToSearchMatch(qFind, verse);
    });
    QTimer::singleShot(220, this, [this, qFind, verse]() {
        scrollToSearchMatch(qFind, verse);
    });
}


void BibleView::onClearSearchResults()
{
    if (m_searchResults)
        m_searchResults->clear();
    if (m_searchEdit)
        m_searchEdit->clear();
    m_lastSearchQuery.clear();
    m_highlightVerse = 0;
    if (m_textView)
        m_textView->setExtraSelections({});
    loadChapter(); // перерисовать без подсветки поиска
}

void BibleView::onSearchResultClicked()
{
    auto *item = m_searchResults->currentItem();
    if (!item || !item->data(Qt::UserRole).isValid()) return;
    m_highlightVerse = item->data(Qt::UserRole + 2).toInt();
    if (!m_searchEdit->text().trimmed().isEmpty())
        m_lastSearchQuery = m_searchEdit->text().trimmed();
    goTo(item->data(Qt::UserRole).toInt(),
         item->data(Qt::UserRole + 1).toInt(),
         m_highlightVerse);

    // После загрузки главы: прокрутить к найденному слову и подсветить
    const QString q = m_lastSearchQuery;
    const int verse = m_highlightVerse;
    QTimer::singleShot(60, this, [this, q, verse]() {
        scrollToSearchMatch(q, verse);
    });
    QTimer::singleShot(200, this, [this, q, verse]() {
        scrollToSearchMatch(q, verse);
    });
}

void BibleView::showParallelsForVerse(int book, int chapter, int verse)
{
    if (!m_parallelList)
        return;
    m_parallelList->clear();
    m_currentVerse = verse;

    const auto refs = Module::lookupCrossRefs(book, chapter, verse);
    if (refs.isEmpty()) {
        m_parallelList->addItem(QString::fromUtf8("Для %1 параллели не найдены")
                                    .arg(Module::formatRef(book, chapter, verse)));
        return;
    }

    auto *header = new QListWidgetItem(
        QString::fromUtf8("Параллели для %1 (%2)")
            .arg(Module::formatRef(book, chapter, verse))
            .arg(refs.size()),
        m_parallelList);
    header->setFlags(Qt::ItemIsEnabled);

    int shown = 0;
    const int maxShow = 200;
    for (const auto &cr : refs) {
        if (shown >= maxShow) {
            auto *more = new QListWidgetItem(
                QString::fromUtf8("… и ещё %1 (показаны первые %2)")
                    .arg(refs.size() - maxShow).arg(maxShow),
                m_parallelList);
            more->setFlags(Qt::ItemIsEnabled);
            break;
        }
        QString label = cr.display;
        if (!cr.note.isEmpty()) {
            QString n = cr.note;
            if (n == QLatin1String("tsk"))
                n = QString::fromUtf8("TSK");
            else if (n == QLatin1String("apocrypha"))
                n = QString::fromUtf8("апокрифы");
            else if (n == QLatin1String("synoptic"))
                n = QString::fromUtf8("синоптики");
            label += QString::fromUtf8("  · %1").arg(n);
        }
        auto *item = new QListWidgetItem(label, m_parallelList);
        item->setData(Qt::UserRole, cr.refBook);
        item->setData(Qt::UserRole + 1, cr.refChapter);
        item->setData(Qt::UserRole + 2, cr.refVerseStart);
        item->setToolTip(QString::fromUtf8("Перейти к %1").arg(cr.display));
        ++shown;
    }
}



void BibleView::showVerseMenu(int book, int chapter, int verse)
{
    if (!m_module || book <= 0 || chapter <= 0 || verse <= 0)
        return;

    const QString bookName = m_module->bookNameById(book);
    QString plain = m_module->getVerseText(book, chapter, verse);
    plain.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
    plain = plain.simplified();
    const QPoint globalPos = QCursor::pos();

    // Меню после отпускания клика по ссылке — иначе QTextBrowser сразу закрывает popup
    QTimer::singleShot(0, this, [this, book, chapter, verse, bookName, plain, globalPos]() {
        QMenu menu(this);
        // Тёмный стиль как у окна «Фильтр»
        menu.setWindowFlags(menu.windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        menu.setAttribute(Qt::WA_TranslucentBackground);
        menu.setStyleSheet(QStringLiteral(
            "QMenu {"
            "  background-color: #2c2620;"
            "  color: #f0e6d6;"
            "  border: 1px solid #6a5a48;"
            "  border-radius: 10px;"
            "  padding: 6px 4px;"
            "}"
            "QMenu::item {"
            "  background: transparent;"
            "  color: #f0e6d6;"
            "  padding: 8px 22px 8px 18px;"
            "  border-radius: 6px;"
            "  margin: 2px 6px;"
            "}"
            "QMenu::item:selected {"
            "  background-color: #4a4034;"
            "  color: #fff8e8;"
            "}"
            "QMenu::item:disabled { color: #8a7a68; }"
            "QMenu::separator {"
            "  height: 1px;"
            "  background: #6a5a48;"
            "  margin: 4px 10px;"
            "}"
        ));
        QAction *actCompare = menu.addAction(QString::fromUtf8("Сравнить переводы"));
        QAction *actCopy = menu.addAction(QString::fromUtf8("Копировать стих"));
        QAction *actComment = menu.addAction(QString::fromUtf8("Комментарии и толкования"));

        QAction *chosen = menu.exec(globalPos);
        if (!chosen)
            return;

        if (chosen == actCompare) {
            QStringList roots;
            roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/StronexBible/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/ModulariuM/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/StronexBible/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/ModulariuM/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
            roots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules");
            roots << QStringLiteral("/usr/share/bibleapp/modules");

            auto isBibleCategory = [](const Module &mod) -> bool {
                if (!mod.isValid())
                    return false;
                const QString tl = mod.type().toLower().trimmed();
                const QString nl = mod.name().toLower();
                if (mod.isDictionary() || mod.isCommentary())
                    return false;
                if (tl.contains(QLatin1String("footnote")) || tl.contains(QString::fromUtf8("сноск"))
                    || nl.contains(QString::fromUtf8("сноск")))
                    return false;
                if (tl.contains(QLatin1String("dict")) || tl.contains(QLatin1String("lexicon"))
                    || tl.contains(QLatin1String("comment")) || tl.contains(QString::fromUtf8("коммент"))
                    || tl.contains(QString::fromUtf8("толкован")) || tl.contains(QLatin1String("exposit")))
                    return false;
                if (tl.contains(QLatin1String("interlinear")) || nl.contains(QString::fromUtf8("подстроч")))
                    return false;
                return mod.isBibleText();
            };

            const QString sourceName = m_module->name();
            const bool sourceIsSynodal = isSynodalLikeName(sourceName);
            QHash<QString, QString> nameToPath;
            QStringList allCategory;

            for (const QString &root : roots) {
                QDir dir(root);
                if (!dir.exists())
                    continue;
                for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    const QString path = dir.absoluteFilePath(folder);
                    Module mod(path);
                    if (!isBibleCategory(mod))
                        continue;
                    const QString modName = mod.name();
                    if (nameToPath.contains(modName))
                        continue;
                    nameToPath.insert(modName, path);
                    allCategory.append(modName);
                }
            }
            allCategory.sort(Qt::CaseInsensitive);

            // Какие грузить: из сохранённого фильтра (или все при первом запуске)
            QSet<QString> wantLoad;
            {
                QSettings &st = appSettings();
                const QString key = QStringLiteral("filter/bible/enabled");
                if (!st.contains(key)) {
                    for (const QString &n : allCategory)
                        wantLoad.insert(n);
                } else {
                    for (const QString &n : st.value(key).toStringList()) {
                        if (nameToPath.contains(n))
                            wantLoad.insert(n);
                    }
                }
            }

            auto loadOne = [this, book, chapter, verse, sourceName, sourceIsSynodal, nameToPath](const QString &modName) -> QString {
                if (modName == sourceName)
                    return {};
                if (sourceIsSynodal && isSynodalLikeName(modName))
                    return {};
                const QString path = nameToPath.value(modName);
                if (path.isEmpty())
                    return {};
                Module mod(path);
                if (!mod.isValid())
                    return {};
                const int bookId = mod.findBookIdMatching(m_module, book);
                if (bookId < 0)
                    return {};
                QString vt = mod.getVerseText(bookId, chapter, verse);
                if (vt.trimmed().isEmpty())
                    return {};
                vt.replace(QRegularExpression(QStringLiteral("<br\\s*/?>"),
                                              QRegularExpression::CaseInsensitiveOption),
                           QStringLiteral(" "));
                vt = clipToSingleVerse(vt, verse);
                if (vt.trimmed().isEmpty())
                    return {};
                return QStringLiteral(
                    "<div style='margin:0.25em 0'><sup style='color:#8a5a2b;font-weight:700'>%1</sup> %2</div>")
                    .arg(verse)
                    .arg(vt);
            };

            QVector<QPair<QString, QString>> sections;
            for (const QString &modName : allCategory) {
                if (!wantLoad.contains(modName))
                    continue;
                const QString html = loadOne(modName);
                if (!html.isEmpty())
                    sections.append(qMakePair(modName, html));
            }

            const QString title = QString::fromUtf8("%1 %2:%3 — сравнение переводов")
                                      .arg(bookName).arg(chapter).arg(verse);
            const QString header = QStringLiteral(
                "<div style='font-weight:700; font-size:1.05em; margin-bottom:0.5em'>%1</div>")
                                       .arg(title.toHtmlEscaped());

            if (!m_wordWindow) {
                QWidget *top = window();
                m_wordWindow = new WordInfoWindow(top);
                m_wordWindow->setExternalAnchorHandler([this](const QUrl &url) {
                    onAnchorClicked(url);
                });
            }
            m_wordWindow->setFilterableContent(
                title, header, sections, allCategory,
                QString::fromUtf8("Фильтр — Библия"),
                loadOne);
            m_wordWindow->show();
            m_wordWindow->raise();
            m_wordWindow->activateWindow();
            return;
        }
        if (chosen == actCopy) {
            const QString ref = QStringLiteral("%1 %2:%3").arg(bookName).arg(chapter).arg(verse);
            const QString clip = plain.isEmpty() ? ref : (ref + QLatin1Char('\n') + plain);
            if (QClipboard *cb = QGuiApplication::clipboard())
                cb->setText(clip);
            return;
        }
        if (chosen == actComment) {
            QStringList roots;
            roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/StronexBible/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/ModulariuM/modules");
            roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/StronexBible/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/ModulariuM/modules");
            roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
            roots << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules");
            roots << QStringLiteral("/usr/share/bibleapp/modules");

            auto isCommentOrExposition = [](const Module &mod) -> bool {
                const QString tl = mod.type().toLower().trimmed();
                const QString nl = mod.name().toLower();
                // Строго: только «Комментарии» и «Толкования»
                if (tl.contains(QLatin1String("footnote")) || tl.contains(QString::fromUtf8("сноск"))
                    || nl.contains(QString::fromUtf8("сноск")) || tl.contains(QLatin1String("apparatus")))
                    return false;
                if (mod.isDictionary() || tl.contains(QLatin1String("dict"))
                    || tl.contains(QLatin1String("lexicon")) || tl.contains(QString::fromUtf8("симфон"))
                    || nl.contains(QString::fromUtf8("симфон")) || nl.contains(QString::fromUtf8("слов")))
                    return false;
                if (tl.contains(QLatin1String("interlinear")) || nl.contains(QString::fromUtf8("подстроч")))
                    return false;
                if (tl == QLatin1String("bible") || tl == QLatin1String("text")
                    || tl == QLatin1String("biblequote"))
                    return false;
                // Толкования
                if (tl.contains(QString::fromUtf8("толкован")) || tl.contains(QLatin1String("exposit"))
                    || tl.contains(QLatin1String("interpret"))
                    || nl.contains(QString::fromUtf8("толкован")) || nl.contains(QLatin1String("exposit")))
                    return true;
                // Комментарии
                if (tl.contains(QLatin1String("comment")) || tl.contains(QString::fromUtf8("коммент"))
                    || nl.contains(QString::fromUtf8("коммент")) || nl.contains(QLatin1String("comment"))
                    || nl.contains(QString::fromUtf8("комментар")))
                    return true;
                // type=notes как комментарий, но не библейский текст
                if ((tl.contains(QLatin1String("notes")) || tl == QLatin1String("notes"))
                    && !mod.isBibleText())
                    return true;
                if (mod.isCommentary() && !mod.isBibleText() && !mod.isDictionary())
                    return true;
                return false;
            };

            QHash<QString, QString> nameToPath;
            QStringList allCategory;

            for (const QString &root : roots) {
                QDir dir(root);
                if (!dir.exists())
                    continue;
                for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                    const QString path = dir.absoluteFilePath(folder);
                    Module mod(path);
                    if (!mod.isValid() || !isCommentOrExposition(mod))
                        continue;
                    const QString modName = mod.name();
                    if (nameToPath.contains(modName))
                        continue;
                    nameToPath.insert(modName, path);
                    allCategory.append(modName);
                }
            }
            allCategory.sort(Qt::CaseInsensitive);

            QSet<QString> wantLoad;
            {
                QSettings &st = appSettings();
                const QString key = QStringLiteral("filter/commentary/enabled");
                if (!st.contains(key)) {
                    for (const QString &n : allCategory)
                        wantLoad.insert(n);
                } else {
                    for (const QString &n : st.value(key).toStringList()) {
                        if (nameToPath.contains(n))
                            wantLoad.insert(n);
                    }
                }
            }

            auto loadOne = [this, book, chapter, verse, nameToPath](const QString &modName) -> QString {
                const QString path = nameToPath.value(modName);
                if (path.isEmpty())
                    return {};
                Module mod(path);
                if (!mod.isValid())
                    return {};
                const int bookId = mod.findBookIdMatching(m_module, book);
                if (bookId < 0)
                    return {};
                QString txt = mod.getVerseText(bookId, chapter, verse);
                if (txt.trimmed().isEmpty())
                    return {};
                return linkifyStrongNums(linkifyBibleRefs(txt));
            };

            QVector<QPair<QString, QString>> sections;
            for (const QString &modName : allCategory) {
                if (!wantLoad.contains(modName))
                    continue;
                const QString html = loadOne(modName);
                if (!html.isEmpty())
                    sections.append(qMakePair(modName, html));
            }

            const QString title = QString::fromUtf8("%1 %2:%3 — комментарии и толкования")
                                      .arg(bookName).arg(chapter).arg(verse);
            const QString header = QStringLiteral(
                "<div style='font-weight:700; font-size:1.05em; margin-bottom:0.5em'>%1</div>")
                                       .arg(title.toHtmlEscaped());

            if (!m_wordWindow) {
                QWidget *top = window();
                m_wordWindow = new WordInfoWindow(top);
                m_wordWindow->setExternalAnchorHandler([this](const QUrl &url) {
                    onAnchorClicked(url);
                });
            }
            m_wordWindow->setFilterableContent(
                title, header, sections, allCategory,
                QString::fromUtf8("Фильтр — Комментарии и толкования"),
                loadOne);
            m_wordWindow->show();
            m_wordWindow->raise();
            m_wordWindow->activateWindow();
        }
    });
}

void BibleView::onAnchorClicked(const QUrl &url)
{
    // Меню стиха (лупа): verseact:book:chapter:verse  или  vm://...
    {
        const QString s = url.toString();
        QString payload;
        if (url.scheme().toLower() == QLatin1String("verseact")) {
            payload = s.mid(QStringLiteral("verseact:").size());
            if (payload.startsWith(QLatin1String("//")))
                payload = payload.mid(2);
        } else if (s.startsWith(QLatin1String("verseact:"), Qt::CaseInsensitive)) {
            payload = s.mid(9);
        }
        if (!payload.isEmpty()) {
            payload.replace(QLatin1Char('/'), QLatin1Char(':'));
            const QStringList parts = payload.split(QLatin1Char(':'), Qt::SkipEmptyParts);
            if (parts.size() >= 3) {
                const int book = parts.at(0).toInt();
                const int chapter = parts.at(1).toInt();
                const int verse = parts.at(2).toInt();
                if (book > 0 && chapter > 0 && verse > 0)
                    showVerseMenu(book, chapter, verse);
            }
            return;
        }
        if (url.scheme().toLower() == QLatin1String("vm")) {
            QStringList parts;
            if (!url.host().isEmpty())
                parts << url.host();
            QString path = url.path();
            if (path.startsWith(QLatin1Char('/')))
                path = path.mid(1);
            parts += path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (parts.size() >= 3) {
                const int book = parts.at(0).toInt();
                const int chapter = parts.at(1).toInt();
                const int verse = parts.at(2).toInt();
                if (book > 0 && chapter > 0 && verse > 0)
                    showVerseMenu(book, chapter, verse);
            }
            return;
        }
    }

    // Номера Стронга: http://strong.local/G5319
    {
        QString strong;
        const QString host = url.host().toLower();
        if (host == QLatin1String("strong.local") || host == QLatin1String("strong")) {
            strong = url.path();
            if (strong.startsWith(QLatin1Char('/')))
                strong = strong.mid(1);
        } else {
            const QString frag = url.fragment();
            if (frag.startsWith(QLatin1String("strong-"), Qt::CaseInsensitive))
                strong = frag.mid(7);
            else if (url.scheme().toLower() == QLatin1String("strong")) {
                strong = url.path();
                if (strong.startsWith(QLatin1Char('/')))
                    strong = strong.mid(1);
            }
        }
        strong = strong.trimmed();
        if (!strong.isEmpty()) {
            QChar c0 = strong[0].toUpper();
            if (c0 == QLatin1Char('G') || c0 == QLatin1Char('H') || c0.isDigit()) {
                if (c0.isDigit())
                    strong.prepend(QLatin1Char('G'));
                QString article = Module::lookupStrongArticle(strong);
                if (article.isEmpty()) {
                    article = QString::fromUtf8(
                        "<p style='color:#666'>Статья Стронга <b>%1</b> не найдена.<br>"
                        "Установите модуль словаря Стронга через «Моя библиотека».</p>")
                        .arg(strong.toHtmlEscaped());
                }
                showWordInfo(article);
                return;
            }
        }
    }

    // Ссылки на стихи → только синодальный во всплывающем окне
    {
        const QString sch = url.scheme().toLower();
        if (sch == QLatin1String("ref") || sch == QLatin1String("synref")
            || url.toString().startsWith(QLatin1String("ref:"), Qt::CaseInsensitive)
            || url.toString().startsWith(QLatin1String("synref:"), Qt::CaseInsensitive)) {
            QString book;
            int ch = 0, v1 = 0, v2 = 0;
            if (parseBibleRefUrl(url, &book, &ch, &v1, &v2))
                showWordInfo(htmlSynodalOnly(book, ch, v1, v2));
            return;
        }
    }

    // Сноски: note://1  note://t
    {
        const QString scheme0 = url.scheme().toLower();
        if (scheme0 == QLatin1String("note")) {
            // note://n/5  или  note://n/t  — path /5; не используем host (Qt: 5 → 0.0.0.5)
            QString mk = url.path();
            if (mk.startsWith(QLatin1Char('/')))
                mk = mk.mid(1);
            int noteVerse = 0;
            // note://n/<стих>/<маркер> (новый формат) или note://n/<маркер>
            if (url.host().compare(QLatin1String("n"), Qt::CaseInsensitive) == 0) {
                const QStringList noteParts = mk.split(QLatin1Char('/'), Qt::SkipEmptyParts);
                if (noteParts.size() >= 2) {
                    noteVerse = noteParts.at(0).toInt();
                    mk = noteParts.at(1);
                }
            }
            if (mk.startsWith(QLatin1String("n/")))
                mk = mk.mid(2);
            if (mk.isEmpty()) {
                mk = url.host();
                // 0.0.0.5 → 5
                if (mk.contains(QLatin1Char('.'))) {
                    const QStringList ip = mk.split(QLatin1Char('.'));
                    bool allNum = true;
                    for (const QString &p : ip) {
                        bool ok = false; p.toInt(&ok);
                        if (!ok) { allNum = false; break; }
                    }
                    if (allNum && !ip.isEmpty())
                        mk = ip.last();
                }
            }
            mk = QUrl::fromPercentEncoding(mk.toUtf8()).trimmed();
            if (mk.isEmpty()) {
                QString s = url.toString();
                const int slash = s.lastIndexOf(QLatin1Char('/'));
                if (slash >= 0)
                    mk = s.mid(slash + 1);
            }
            const int book = m_currentBook;
            const int chapter = m_currentChapter;
            int verse = noteVerse > 0 ? noteVerse : m_currentVerse;
            if (verse <= 0)
                verse = 1;
            QString bookName = m_module ? m_module->bookNameById(book) : QString();
            QString prefMod;
            if (m_module)
                prefMod = m_module->name();
            QString html = Module::lookupFootnote(bookName, chapter, verse, mk, prefMod);
            html.replace(QStringLiteral("%COLOR_RED%"), QStringLiteral("#c62828"));
            html.replace(QStringLiteral("%COLOR_BLUE%"), QStringLiteral("#1565c0"));
            html.replace(QStringLiteral("%COLOR_BLACK%"), QStringLiteral("#1a120a"));
            html.replace(QLatin1String("class='grcuncial'"),
                         QLatin1String("style='color:#c62828;font-family:serif'"));
            html.replace(QLatin1String("class=\"grcuncial\""),
                         QLatin1String("style='color:#c62828;font-family:serif'"));
            html.replace(QLatin1String("class='grc'"),
                         QLatin1String("style='color:#c62828;font-family:serif'"));
            html.replace(QLatin1String("class=\"grc\""),
                         QLatin1String("style='color:#c62828;font-family:serif'"));
            html.replace(QLatin1String("class='casrc'"),
                         QLatin1String("style='color:#333;font-weight:600'"));
            html.replace(QLatin1String("class=\"casrc\""),
                         QLatin1String("style='color:#333;font-weight:600'"));
            html = linkifyStrongNums(linkifyBibleRefs(html));
            showWordInfo(html);
            return;
        }
    }

    // Ссылки на стихи → только синодальный во всплывающем окне
    {
        const QString sch = url.scheme().toLower();
        if (sch == QLatin1String("ref") || sch == QLatin1String("synref")
            || url.toString().startsWith(QLatin1String("ref:"), Qt::CaseInsensitive)
            || url.toString().startsWith(QLatin1String("synref:"), Qt::CaseInsensitive)) {
            QString book;
            int ch = 0, v1 = 0, v2 = 0;
            if (parseBibleRefUrl(url, &book, &ch, &v1, &v2))
                showWordInfo(htmlSynodalOnly(book, ch, v1, v2));
            return;
        }
    }

    // Ссылки симфонии/MyBible: mbible:book/chapter/verse  или  B:book chapter:verse
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("mbible") || scheme == QLatin1String("b")) {
        int book = 0, chapter = 0, verse = 0;
        QString parsedBookName;
        if (scheme == QLatin1String("mbible")) {
            QString p = url.path();
            if (p.startsWith(QLatin1Char('/')))
                p = p.mid(1);
            if (p.isEmpty())
                p = url.toString(QUrl::RemoveScheme);
            const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            if (parts.size() >= 3) {
                book = parts[0].toInt();
                chapter = parts[1].toInt();
                verse = parts[2].toInt();
            }
        } else {
            QString s = url.toString();
            if (s.startsWith(QStringLiteral("B:"), Qt::CaseInsensitive))
                s = s.mid(2);
            QRegularExpression reNum(QStringLiteral("^\\s*(\\d+)\\s+(\\d+):(\\d+)"));
            auto mNum = reNum.match(s);
            if (mNum.hasMatch()) {
                book = mNum.captured(1).toInt();
                chapter = mNum.captured(2).toInt();
                verse = mNum.captured(3).toInt();
            } else {
                QRegularExpression reName(QStringLiteral("^\\s*(.+?)\\s+(\\d+):(\\d+)"));
                auto mName = reName.match(s);
                if (mName.hasMatch()) {
                    parsedBookName = mName.captured(1).trimmed();
                    chapter = mName.captured(2).toInt();
                    verse = mName.captured(3).toInt();
                }
            }
        }

        if ((book > 0 || !parsedBookName.isEmpty()) && chapter > 0 && verse > 0) {
            static const QHash<int, QString> kBooks = []() {
                QHash<int, QString> h;
                const struct { int n; const char *name; } t[] = {
                    {10,"Бытие"},{20,"Исход"},{30,"Левит"},{40,"Числа"},{50,"Второзаконие"},
                    {60,"Иисус Навин"},{70,"Судьи"},{80,"Руфь"},
                    {90,"1 Царств"},{100,"2 Царств"},{110,"3 Царств"},{120,"4 Царств"},
                    {130,"1 Паралипоменон"},{140,"2 Паралипоменон"},{150,"Ездра"},{160,"Неемия"},
                    {190,"Есфирь"},{220,"Иов"},{230,"Псалтирь"},{240,"Притчи"},{250,"Екклесиаст"},
                    {260,"Песнь Песней"},{290,"Исаия"},{300,"Иеремия"},{310,"Плач Иеремии"},
                    {330,"Иезекииль"},{340,"Даниил"},{350,"Осия"},{360,"Иоиль"},{370,"Амос"},
                    {380,"Авдий"},{390,"Иона"},{400,"Михей"},{410,"Наум"},{420,"Аввакум"},
                    {430,"Софония"},{440,"Аггей"},{450,"Захария"},{460,"Малахия"},
                    {470,"Матфей"},{480,"Марк"},{490,"Лука"},{500,"Иоанн"},{510,"Деяния"},
                    {520,"Римлянам"},{530,"1 Коринфянам"},{540,"2 Коринфянам"},
                    {550,"Галатам"},{560,"Ефесянам"},{570,"Филиппийцам"},{580,"Колоссянам"},
                    {590,"1 Фессалоникийцам"},{600,"2 Фессалоникийцам"},
                    {610,"1 Тимофею"},{620,"2 Тимофею"},{630,"Титу"},{640,"Филимону"},
                    {650,"Евреям"},{660,"Иаков"},{670,"1 Петра"},{680,"2 Петра"},
                    {690,"1 Иоанна"},{700,"2 Иоанна"},{710,"3 Иоанна"},{720,"Иуда"},
                    {730,"Откровение"},
                    {165,"2 Ездры"},{170,"Товит"},{180,"Иудифь"},{270,"Премудрость Соломона"},
                    {280,"Премудрость Сираха"},{315,"Послание Иеремии"},{320,"Варух"},
                    {462,"1 Маккавейская"},{464,"2 Маккавейская"},{466,"3 Маккавейская"}
                };
                for (const auto &e : t)
                    h.insert(e.n, QString::fromUtf8(e.name));
                return h;
            }();

            QString bookName = parsedBookName;
            // Сначала пробуем нумерацию текущего модуля: она совпадает с той,
            // что используют комментарии/словари этого же семейства MyBible.
            if (bookName.isEmpty() && m_module && book > 0) {
                const QString fromModule = m_module->bookNameById(book);
                if (!fromModule.isEmpty() && fromModule != QString::number(book))
                    bookName = fromModule;
            }
            if (bookName.isEmpty()) {
                if (kBooks.contains(book)) {
                    bookName = kBooks.value(book);
                } else if (book >= 1 && book <= 66) {
                    static const char *stdBooks[] = {
                        "", "Бытие", "Исход", "Левит", "Числа", "Второзаконие",
                        "Иисус Навин", "Судьи", "Руфь", "1 Царств", "2 Царств",
                        "3 Царств", "4 Царств", "1 Паралипоменон", "2 Паралипоменон", "Ездра", "Неемия",
                        "Есфирь", "Иов", "Псалтирь", "Притчи", "Екклесиаст",
                        "Песнь Песней", "Исаия", "Иеремия", "Плач Иеремии", "Иезекииль", "Даниил",
                        "Осия", "Иоиль", "Амос", "Авдий", "Иона", "Михей", "Наум", "Аввакум",
                        "Софония", "Аггей", "Захария", "Малахия",
                        "Матфей", "Марк", "Лука", "Иоанн", "Деяния",
                        "Иаков", "1 Петра", "2 Петра", "1 Иоанна", "2 Иоанна", "3 Иоанна", "Иуда",
                        "Римлянам", "1 Коринфянам", "2 Коринфянам", "Галатам", "Ефесянам",
                        "Филиппийцам", "Колоссянам", "1 Фессалоникийцам", "2 Фессалоникийцам",
                        "1 Тимофею", "2 Тимофею", "Титу", "Филимону", "Евреям", "Откровение"
                    };
                    if (book < int(sizeof(stdBooks)/sizeof(stdBooks[0])))
                        bookName = QString::fromUtf8(stdBooks[book]);
                }
                if (bookName.isEmpty()) {
                    bookName = QString::fromUtf8("Книга %1").arg(book);
                }
            }

            const QString ref = QStringLiteral("%1 %2:%3").arg(bookName).arg(chapter).arg(verse);

            // Пытаемся взять текст стиха из установленного синодального/библейского модуля
            showWordInfo(htmlSynodalOnly(bookName, chapter, verse, verse));
        }
        return;
    }

    if (scheme == QLatin1String("chnav")) {
        // href="chnav:prev" / "chnav:next" — path, host или opaque
        QString cmd = url.path();
        if (cmd.startsWith(QLatin1Char('/')))
            cmd = cmd.mid(1);
        if (cmd.isEmpty())
            cmd = url.host();
        if (cmd.isEmpty()) {
            QString s = url.toString(QUrl::RemoveScheme);
            if (s.startsWith(QLatin1Char('/')))
                s = s.mid(1);
            cmd = s;
        }
        cmd = cmd.toLower().trimmed();
        if (cmd.startsWith(QLatin1String("prev")))
            onPrevChapter();
        else if (cmd.startsWith(QLatin1String("next")))
            onNextChapter();
        return;
    }

    if (scheme == QLatin1String("menu")) {
        QString path = url.path();
        if (path.startsWith(QLatin1Char('/'))) path = path.mid(1);
        QStringList parts = path.split('/');
        if (parts.size() < 3 && !url.host().isEmpty()) {
            parts = (QStringList() << url.host()) + parts;
        }
        if (parts.size() >= 3) {
            int book = parts[0].toInt();
            int chapter = parts[1].toInt();
            int verse = parts[2].toInt();

            QMenu menu(this);
            menu.setStyleSheet(QStringLiteral(
                "QMenu { background-color:#2c2620; color:#f0e6d6; border:1px solid #6a5a48; "
                "border-radius:10px; padding:6px 4px; }"
                "QMenu::item { background:transparent; color:#f0e6d6; "
                "padding:8px 22px 8px 18px; border-radius:6px; margin:2px 6px; }"
                "QMenu::item:selected { background-color:#4a4034; color:#fff8e8; }"
                "QMenu::item:disabled { color:#8a7a68; }"
                "QMenu::separator { height:1px; background:#6a5a48; margin:4px 10px; }"));
            QAction *actCopy = menu.addAction(QString::fromUtf8("Копировать стих"));
            QAction *actCompare = menu.addAction(QString::fromUtf8("Сравнить переводы"));
            QAction *actComment = menu.addAction(QString::fromUtf8("Комментарии и толкования"));

            QAction *chosen = menu.exec(QCursor::pos());
            auto getRef = [this](int b, int c, int v) {
                QString bname = m_module ? m_module->bookShortNameById(b) : QString();
                if (bname.isEmpty() || bname == QString::number(b)) {
                    bname = m_module ? m_module->bookNameById(b) : QString();
                }
                if (bname.isEmpty()) bname = QString::number(b);
                return QStringLiteral("%1 %2:%3").arg(bname).arg(c).arg(v);
            };

            if (chosen == actCopy) {
                QString text = m_module->getVerseText(book, chapter, verse);
                QTextDocument doc;
                doc.setHtml(text);
                QApplication::clipboard()->setText(doc.toPlainText());
            } else if (chosen == actCompare) {
                QString refStr = getRef(book, chapter, verse);
                QString html = QString::fromUtf8("<div class='ref-title'>Сравнение переводов: %1</div>")
                                   .arg(refStr.toHtmlEscaped());
                const QStringList roots = {
                    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules"),
                    QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules"),
                    QStringLiteral("/usr/share/bibleapp/modules")
                };
                int found = 0;
                for (const QString &root : roots) {
                    QDir dir(root);
                    if (!dir.exists()) continue;
                    for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                        Module mod(dir.absoluteFilePath(folder));
                        if (!mod.isValid() || !mod.isBibleText()) continue;
                        // Исключаем текущий модуль (Синодальный)
                        if (m_module && mod.path() == m_module->path()) continue;

                        int targetBook = mod.findBookIdMatching(m_module, book);
                        if (targetBook <= 0) continue;

                        QString t = mod.getVerseText(targetBook, chapter, verse);
                        if (!t.isEmpty()) {
                            QString mRef = QStringLiteral("%1 %2:%3").arg(mod.bookShortNameById(targetBook)).arg(chapter).arg(verse);
                            html += QString::fromUtf8("<div style='margin-bottom:12px; padding-bottom:8px; border-bottom:1px solid #e8dcc8;'>"
                                                      "<div style='color:#6a5a40; font-size:12px; margin-bottom:4px;'><b>%1</b> · %2</div>"
                                                      "<div style='color:#1a120a; line-height:1.45;'>%3</div></div>")
                                        .arg(mod.name().toHtmlEscaped(), mRef.toHtmlEscaped(), t);
                            found++;
                        }
                    }
                }
                if (found == 0) {
                    html += QString::fromUtf8("<p class='hint'>Другие переводы для этого стиха не найдены.</p>");
                }
                showWordInfo(html);
            } else if (chosen == actComment) {
                QString refStr = getRef(book, chapter, verse);
                QString html = QString::fromUtf8("<div class='ref-title'>Комментарии и толкования: %1</div>")
                                   .arg(refStr.toHtmlEscaped());
                const QStringList roots = {
                    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules"),
                    QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/modules"),
                    QStringLiteral("/usr/share/bibleapp/modules")
                };
                int found = 0;
                for (const QString &root : roots) {
                    QDir dir(root);
                    if (!dir.exists()) continue;
                    for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                        Module mod(dir.absoluteFilePath(folder));
                        if (!mod.isValid() || !mod.isCommentary()) continue;

                        int targetBook = mod.findBookIdMatching(m_module, book);
                        if (targetBook <= 0) continue;

                        QString t = mod.getVerseText(targetBook, chapter, verse);
                        if (t.isEmpty()) {
                            // Пробуем общий комментарий на главу (стих 0)
                            t = mod.getVerseText(targetBook, chapter, 0);
                        }
                        if (!t.isEmpty()) {
                            html += QString::fromUtf8("<div style='margin-bottom:12px; padding-bottom:8px; border-bottom:1px solid #e8dcc8;'>"
                                                      "<div style='color:#6a5a40; font-size:12px; margin-bottom:4px;'><b>%1</b></div>"
                                                      "<div style='color:#1a120a; line-height:1.45;'>%2</div></div>")
                                        .arg(mod.name().toHtmlEscaped(), t);
                            found++;
                        }
                    }
                }
                if (found == 0) {
                    html += QString::fromUtf8("<p class='hint'>Комментарии для этого стиха не найдены.</p>");
                }
                showWordInfo(html);
            }
        }
        return;
    }

    if (url.scheme() == QStringLiteral("v")) {
        // Клик по номеру стиха: параллели + Стронг
        QString path = url.path();
        if (path.startsWith('/')) path = path.mid(1);
        // host may hold book if URL is v://book/chapter/verse
        QStringList parts = path.split('/');
        if (parts.size() < 3 && !url.host().isEmpty()) {
            parts = (QStringList() << url.host()) + parts;
        }
        if (parts.size() >= 3) {
            int book = parts[0].toInt();
            int chapter = parts[1].toInt();
            int verse = parts[2].toInt();
            if (book <= 0) book = m_currentBook;
            if (chapter <= 0) chapter = m_currentChapter;

            // Только параллельные места справа — панель греческого слова не трогаем
            showParallelsForVerse(book, chapter, verse);
        }
        return;
    }

    if (scheme == QLatin1String("s") || scheme == QLatin1String("dict")) {
        QString topic = url.path();
        if (topic.startsWith(QLatin1Char('/'))) topic = topic.mid(1);
        if (topic.isEmpty()) topic = url.host();
        if (topic.isEmpty()) {
            QString s = url.toString(QUrl::RemoveScheme);
            if (s.startsWith(QLatin1Char(':'))) s = s.mid(1);
            if (s.startsWith(QLatin1String("//"))) s = s.mid(2);
            topic = s;
        }
        topic = QUrl::fromPercentEncoding(topic.toUtf8()).trimmed();
        QString html = Module::lookupInDictionaries(topic);
        if (html.isEmpty()) {
            html = QString::fromUtf8(
                       "<i>Статья «%1» не найдена в установленных словарях.</i><br/>"
                       "<span style='color:#666;font-size:12px'>"
                       "Установите словарь Стронга / лексикон через «Моя библиотека» → "
                       "«Менеджер модулей» → «MyBible».</span>")
                       .arg(topic.toHtmlEscaped());
        }
        showWordInfo(html);
        return;
    }

    if (scheme != QLatin1String("w"))
        return;

    QUrlQuery q(url);
    QString word = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("g")).toUtf8());
    QString meaning = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("m")).toUtf8());
    QString strong = QUrl::fromPercentEncoding(q.queryItemValue(QStringLiteral("s")).toUtf8());
    if (strong.isEmpty() && !url.path().isEmpty()) {
        // запасной путь: w://G976/...
        QString pth = url.path();
        if (pth.startsWith(QLatin1Char('/')))
            pth = pth.mid(1);
        if (pth.startsWith(QLatin1Char('G')) || pth.startsWith(QLatin1Char('H'))
            || pth.startsWith(QLatin1Char('g')) || pth.startsWith(QLatin1Char('h')))
            strong = pth.split(QLatin1Char('/')).value(0);
    }

    if (word.isEmpty()) {
        QString s = url.toString();
        if (s.startsWith("w:"))
            s = s.mid(2);
        int bar = s.indexOf('|');
        if (bar >= 0) {
            word = QUrl::fromPercentEncoding(s.left(bar).toUtf8());
            meaning = QUrl::fromPercentEncoding(s.mid(bar + 1).toUtf8());
        } else {
            word = QUrl::fromPercentEncoding(s.toUtf8());
        }
    }

    QString html;
    // 1) сначала греческое/евр. слово в установленных словарях (СимфГрч, лексиконы…)
    if (!word.isEmpty())
        html = Module::lookupInDictionaries(word);
    // 2) затем номер Стронга
    if (html.isEmpty() && !strong.isEmpty())
        html = Module::lookupInDictionaries(strong);
    // 2б) слово/номер в комментариях и лингвистических ключах (греческий ключ НЗ)
    {
        const QString inCommentaries = Module::lookupInCommentaries(word, strong);
        if (!inCommentaries.isEmpty()) {
            if (!html.isEmpty())
                html += QStringLiteral(
                    "<div style=\"margin:16px 0;border-top:2px solid #c4b090;\"></div>");
            html += inCommentaries;
        }
    }
    // 3) глосса из подстрочника / мини-лексикон
    if (html.isEmpty()) {
        if (meaning.isEmpty())
            meaning = Module::lookupGloss(word);
        if (meaning.isEmpty() || meaning == QString::fromUtf8("—"))
            meaning = QString::fromUtf8("перевод не найден");

        html = QString::fromUtf8("<b>%1</b> — %2").arg(word.toHtmlEscaped(), meaning.toHtmlEscaped());
        if (!strong.isEmpty())
            html = QString::fromUtf8("<b>%1</b> · ").arg(strong.toHtmlEscaped()) + html;
    }
    showWordInfo(html);
}

void BibleView::showWordInfo(const QString &html)
{
    if (!m_wordWindow) {
        QWidget *top = window();
        m_wordWindow = new WordInfoWindow(top);
        m_wordWindow->setExternalAnchorHandler([this](const QUrl &url) {
            onAnchorClicked(url);
        });
    }
    // Из окна справки (клик по ссылке/греческому) — navigateTo, история «Назад» сохраняется
    const bool nested = m_wordWindow->isNestedRequest();
    const bool isTranslations = html.contains(QString::fromUtf8("Переводов:"));
    if (nested || (isTranslations && m_wordWindow->isVisible())) {
        QString title = QString::fromUtf8("Справка");
        if (isTranslations)
            title = QString::fromUtf8("Переводы");
        else if (html.contains(QLatin1String("G")) || html.contains(QString::fromUtf8("Стронг")))
            title = QString::fromUtf8("Стронг / слово");
        m_wordWindow->navigateTo(title, html);
    } else {
        m_wordWindow->setHtml(html);
    }
    m_wordWindow->show();
    m_wordWindow->raise();
    m_wordWindow->activateWindow();
}

void BibleView::addHistoryEntry(int book, int chapter, int verse)
{
    if (!m_module || book <= 0 || chapter < 0)
        return;
    const QString modName = m_module->name();
    QString bookName = modName;
    for (const auto &b : m_module->books()) {
        if (b.id == book) {
            bookName = b.fullName;
            break;
        }
    }
    // формат: module|bookId|chapter|verse|bookName
    const QString entry = QStringLiteral("%1|%2|%3|%4|%5")
                              .arg(modName)
                              .arg(book)
                              .arg(chapter)
                              .arg(verse > 0 ? verse : 1)
                              .arg(bookName);

    QSettings &s = appSettings();
    QStringList list = s.value(QStringLiteral("history/entries")).toStringList();
    // убрать дубликат того же места
    list.removeAll(entry);
    list.prepend(entry);
    while (list.size() > 200)
        list.removeLast();
    s.setValue(QStringLiteral("history/entries"), list);
    s.sync();
    refreshHistoryList();
}

void BibleView::loadHistory()
{
    refreshHistoryList();
}

void BibleView::saveHistory()
{
    // уже пишется в addHistoryEntry / onClearHistory
}

void BibleView::refreshHistoryList()
{
    if (!m_historyList)
        return;
    m_historyList->clear();
    QSettings &s = appSettings();
    const QStringList list = s.value(QStringLiteral("history/entries")).toStringList();
    for (const QString &raw : list) {
        const QStringList p = raw.split(QLatin1Char('|'));
        if (p.size() < 5)
            continue;
        const QString mod = p[0];
        const int book = p[1].toInt();
        const int chapter = p[2].toInt();
        const int verse = p[3].toInt();
        const QString bookName = p[4];
        QString label = QString::fromUtf8("%1 — %2 %3:%4")
                            .arg(mod, bookName)
                            .arg(chapter)
                            .arg(verse);
        auto *item = new QListWidgetItem(label, m_historyList);
        item->setData(Qt::UserRole, mod);
        item->setData(Qt::UserRole + 1, book);
        item->setData(Qt::UserRole + 2, chapter);
        item->setData(Qt::UserRole + 3, verse);
    }
}

void BibleView::onHistoryClicked()
{
    if (!m_historyList)
        return;
    auto *item = m_historyList->currentItem();
    if (!item || !item->data(Qt::UserRole + 1).isValid())
        return;
    const QString modName = item->data(Qt::UserRole).toString();
    const int book = item->data(Qt::UserRole + 1).toInt();
    const int chapter = item->data(Qt::UserRole + 2).toInt();
    const int verse = item->data(Qt::UserRole + 3).toInt();

    // если другой модуль — ищем среди загруженных через менеджер нельзя отсюда;
    // переходим в текущем модуле, если имя совпадает; иначе всё равно goTo по книге
    if (m_module && m_module->name() == modName) {
        goTo(book, chapter, verse);
        return;
    }
    // попробовать найти модуль на диске через путь modules
    // просто goTo — если книги есть в текущем модуле
    goTo(book, chapter, verse);
}

void BibleView::onClearHistory()
{
    QSettings &s = appSettings();
    s.remove(QStringLiteral("history/entries"));
    s.sync();
    if (m_historyList)
        m_historyList->clear();
}


