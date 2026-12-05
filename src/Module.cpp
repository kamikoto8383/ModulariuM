#include <algorithm>
#include "Module.h"
#include <QRegularExpression>
#include <QSqlQuery>
#include <QHash>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QSqlError>
#include <QSqlRecord>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QUrlQuery>
#include <QDir>
#include <QUuid>
#include <QDebug>
#include <QStandardPaths>

Module::Module(const QString &path)
    : m_path(path)
{
    m_connectionName = QString("mod_") + QUuid::createUuid().toString(QUuid::Id128);
    m_valid = load();
}

bool Module::load()
{
    QFile metaFile(m_path + "/module.json");
    if (!metaFile.exists() || !metaFile.open(QIODevice::ReadOnly))
        return false;

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(metaFile.readAll(), &err);
    metaFile.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    QJsonObject obj = doc.object();
    m_name = obj.value("name").toString(QString::fromUtf8("Без названия"));
    m_description = obj.value("description").toString();
    m_type = obj.value("type").toString("bible");
    m_language = obj.value("language").toString("ru");
    m_chapterString = obj.value("chapter_string").toString();
    m_chapterStringPs = obj.value("chapter_string_ps").toString();

    if (!openDatabase())
        return false;

    QSqlQuery query(m_db);
    if (!query.exec("SELECT id, short_name, full_name, chapters FROM books ORDER BY id")) {
        qWarning() << "Failed to load books:" << query.lastError();
        return false;
    }

    m_books.clear();
    while (query.next()) {
        BookInfo book;
        book.id = query.value(0).toInt();
        book.shortName = query.value(1).toString();
        book.fullName = query.value(2).toString();
        book.chapters = query.value(3).toInt();
        m_books.append(book);
    }

    return !m_books.isEmpty();
}




QString Module::bookShortNameById(int id) const
{
    for (const auto &b : m_books) {
        if (b.id == id)
            return b.shortName;
    }
    return {};
}

static QString normalizeBookKey(QString s)
{
    s = s.toLower().trimmed().simplified();
    s.replace(QString::fromUtf8("ё"), QString::fromUtf8("е"));
    s.remove(QLatin1Char('.'));
    s.remove(QString::fromUtf8("«"));
    s.remove(QString::fromUtf8("»"));
    s.remove(QLatin1Char('('));
    s.remove(QLatin1Char(')'));
    const QStringList strip = {
        QString::fromUtf8("книга "), QString::fromUtf8("книги "),
        QString::fromUtf8("евангелие от "), QString::fromUtf8("евангелие "),
        QString::fromUtf8("послание к "), QString::fromUtf8("послание "),
        QString::fromUtf8("посл. к "), QString::fromUtf8("посл к "),
        QString::fromUtf8("посл. "), QString::fromUtf8("посл "),
        QString::fromUtf8("от "), QString::fromUtf8("к "),
        QString::fromUtf8("св "), QString::fromUtf8("святого "),
        QString::fromUtf8("пророка "), QString::fromUtf8("апостола "),
    };
    for (const QString &p : strip) {
        if (s.startsWith(p))
            s = s.mid(p.size()).trimmed();
    }
    // Псалмы
    if (s.startsWith(QString::fromUtf8("псалом")) || s.startsWith(QString::fromUtf8("псалм"))
        || s == QString::fromUtf8("пс") || s.startsWith(QString::fromUtf8("пс ")))
        return QString::fromUtf8("псалтирь");
    return s;
}

/** Канонический ключ для сопоставления русских названий книг */
static QString canonicalBookKey(const QString &shortName, const QString &fullName)
{
    const QString a = normalizeBookKey(shortName);
    const QString b = normalizeBookKey(fullName);

    struct Alias { const char *key; const char *canon; };
    static const Alias aliases[] = {
        {"быт", "бытие"}, {"бытие", "бытие"},
        {"исх", "исход"}, {"исход", "исход"},
        {"лев", "левит"}, {"левит", "левит"},
        {"чис", "числа"}, {"числа", "числа"},
        {"втор", "второзаконие"}, {"второзаконие", "второзаконие"},
        {"нав", "исус навин"}, {"исус навин", "исус навин"}, {"иис нав", "исус навин"},
        {"суд", "судьи"}, {"судьи", "судьи"},
        {"руф", "руфь"}, {"руфь", "руфь"},
        {"1 цар", "1 царств"}, {"1цар", "1 царств"}, {"1 царств", "1 царств"},
        {"2 цар", "2 царств"}, {"2цар", "2 царств"}, {"2 царств", "2 царств"},
        {"3 цар", "3 царств"}, {"3цар", "3 царств"}, {"3 царств", "3 царств"},
        {"4 цар", "4 царств"}, {"4цар", "4 царств"}, {"4 царств", "4 царств"},
        {"1 пар", "1 паралипоменон"}, {"1пар", "1 паралипоменон"},
        {"2 пар", "2 паралипоменон"}, {"2пар", "2 паралипоменон"},
        {"езд", "ездра"}, {"ездра", "ездра"},
        {"неем", "неемия"}, {"неемия", "неемия"},
        {"есф", "есфирь"}, {"есфирь", "есфирь"},
        {"иов", "иов"},
        {"псалтирь", "псалтирь"}, {"пс", "псалтирь"},
        {"прит", "притчи"}, {"притчи", "притчи"},
        {"еккл", "екклесиаст"}, {"екклесиаст", "екклесиаст"},
        {"песн", "песнь песней"}, {"песнь песней", "песнь песней"},
        {"ис", "исаия"}, {"исаия", "исаия"}, {"исаии", "исаия"},
        {"иер", "иеремия"}, {"иеремия", "иеремия"},
        {"плач", "плач иеремии"}, {"плач иеремии", "плач иеремии"},
        {"иез", "иезекииль"}, {"иезекииль", "иезекииль"},
        {"дан", "даниил"}, {"даниил", "даниил"},
        {"ос", "осия"}, {"осия", "осия"},
        {"иоил", "иоиль"}, {"иоиль", "иоиль"},
        {"ам", "амос"}, {"амос", "амос"},
        {"авд", "авдий"}, {"авдий", "авдий"},
        {"ион", "иона"}, {"иона", "иона"},
        {"мих", "михей"}, {"михей", "михей"},
        {"наум", "наум"},
        {"авв", "аввакум"}, {"аввакум", "аввакум"},
        {"соф", "софония"}, {"софония", "софония"},
        {"агг", "аггей"}, {"аггей", "аггей"},
        {"зах", "захария"}, {"захария", "захария"},
        {"мал", "малахия"}, {"малахия", "малахия"},
        {"мф", "матфея"}, {"матфея", "матфея"}, {"матфей", "матфея"}, {"от матфея", "матфея"},
        {"мк", "марка"}, {"марка", "марка"}, {"марк", "марка"}, {"от марка", "марка"},
        {"лк", "луки"}, {"луки", "луки"}, {"лука", "луки"}, {"от луки", "луки"},
        // Евангелие от Иоанна — отдельный ключ от 1/2/3 Иоанна
        {"ин", "иоанна"}, {"от иоанна", "иоанна"}, {"евангелие от иоанна", "иоанна"}, {"иоанна", "иоанна"},
        {"деян", "деяния"}, {"деяния", "деяния"},
        {"рим", "римлянам"}, {"римлянам", "римлянам"},
        {"1 кор", "1 коринфянам"}, {"1кор", "1 коринфянам"},
        {"2 кор", "2 коринфянам"}, {"2кор", "2 коринфянам"},
        {"гал", "галатам"}, {"галатам", "галатам"},
        {"еф", "ефесянам"}, {"ефесянам", "ефесянам"},
        {"флп", "филиппийцам"}, {"филиппийцам", "филиппийцам"},
        {"кол", "колоссянам"}, {"колоссянам", "колоссянам"},
        {"1 фес", "1 фессалоникийцам"}, {"1фес", "1 фессалоникийцам"},
        {"2 фес", "2 фессалоникийцам"}, {"2фес", "2 фессалоникийцам"},
        {"1 тим", "1 тимофею"}, {"1тим", "1 тимофею"},
        {"2 тим", "2 тимофею"}, {"2тим", "2 тимофею"},
        {"тит", "титу"}, {"титу", "титу"}, {"к титу", "титу"}, {"послание к титу", "титу"}, {"тит.", "титу"},
        {"флм", "филимону"}, {"филимону", "филимону"},
        {"евр", "евреям"}, {"евреям", "евреям"},
        {"иак", "иакова"}, {"иакова", "иакова"},
        {"1 пет", "1 петра"}, {"1пет", "1 петра"}, {"1 петра", "1 петра"},
        {"2 пет", "2 петра"}, {"2пет", "2 петра"}, {"2 петра", "2 петра"},
        {"1 ин", "1 иоанна"}, {"1ин", "1 иоанна"}, {"1 иоанна", "1 иоанна"},
        {"1-е иоанна", "1 иоанна"}, {"1е иоанна", "1 иоанна"}, {"1-oe иоанна", "1 иоанна"},
        {"2 ин", "2 иоанна"}, {"2ин", "2 иоанна"}, {"2 иоанна", "2 иоанна"},
        {"2-е иоанна", "2 иоанна"}, {"2е иоанна", "2 иоанна"},
        {"3 ин", "3 иоанна"}, {"3ин", "3 иоанна"}, {"3 иоанна", "3 иоанна"},
        {"3-е иоанна", "3 иоанна"}, {"3е иоанна", "3 иоанна"},
        {"иуд", "иуды"}, {"иуды", "иуды"}, {"иуда", "иуды"},
        {"иаков", "иакова"}, {"иоанн", "иоанна"},
        {"1 иоанн", "1 иоанна"}, {"2 иоанн", "2 иоанна"}, {"3 иоанн", "3 иоанна"},
        {"откр", "откровение"}, {"откровение", "откровение"}, {"апокалипсис", "откровение"},
        // English (MyBible)
        {"gen", "бытие"}, {"genesis", "бытие"},
        {"exod", "исход"}, {"exodus", "исход"},
        {"matt", "матфея"}, {"matthew", "матфея"},
        {"mark", "марка"}, {"luke", "луки"},
        {"john", "иоанна"}, {"jn", "иоанна"},
        {"acts", "деяния"},
        {"rom", "римлянам"}, {"romans", "римлянам"},
        {"1cor", "1 коринфянам"}, {"2cor", "2 коринфянам"},
        {"gal", "галатам"}, {"eph", "ефесянам"},
        {"phil", "филиппийцам"}, {"col", "колоссянам"},
        {"1thess", "1 фессалоникийцам"}, {"2thess", "2 фессалоникийцам"},
        {"1tim", "1 тимофею"}, {"2tim", "2 тимофею"},
        {"titus", "титу"}, {"tit", "титу"},
        {"phlm", "филимону"}, {"philemon", "филимону"},
        {"heb", "евреям"}, {"hebrews", "евреям"},
        {"jas", "иакова"}, {"james", "иакова"},
        {"1pet", "1 петра"}, {"2pet", "2 петра"},
        {"1john", "1 иоанна"}, {"2john", "2 иоанна"}, {"3john", "3 иоанна"},
        {"jude", "иуды"}, {"rev", "откровение"}, {"revelation", "откровение"},
    };

    auto prepare = [](QString k) {
        k.replace(QString::fromUtf8("-е"), QStringLiteral(" "));
        k.replace(QString::fromUtf8("-oe"), QStringLiteral(" "));
        // «1е иоанна» → «1 иоанна»
        k.replace(QRegularExpression(QStringLiteral("(\\d)е\\s")), QStringLiteral("\\1 "));
        // «послание титу» / «1-е посл. иоанна» → «титу» / «1 иоанна»
        k.replace(QString::fromUtf8("послание "), QString());
        k.replace(QString::fromUtf8("посл. "), QString());
        k.replace(QString::fromUtf8("посл "), QString());
        return k.simplified();
    };

    auto lookup = [&](const QString &raw) -> QString {
        if (raw.isEmpty())
            return {};
        const QString key = prepare(raw);

        // 1) Точное совпадение, приоритет более длинному ключу
        QString best;
        int bestLen = -1;
        for (const auto &al : aliases) {
            const QString ck = QString::fromUtf8(al.key);
            if (key == ck && ck.size() > bestLen) {
                bestLen = ck.size();
                best = QString::fromUtf8(al.canon);
            }
        }
        if (!best.isEmpty())
            return best;

        // 2) Только для нумерованных книг: "1 иоанна ..." — и ключ начинается с цифры
        if (!key.isEmpty() && key.at(0).isDigit()) {
            for (const auto &al : aliases) {
                const QString ck = QString::fromUtf8(al.key);
                if (ck.size() >= 3 && ck.at(0).isDigit()
                    && key.startsWith(ck + QLatin1Char(' ')))
                    return QString::fromUtf8(al.canon);
            }
        }

        // 3) Голое «иоанна» без цифры в начале = Евангелие (не 1/2/3 Иоанна)
        if (key == QString::fromUtf8("иоанна"))
            return QString::fromUtf8("иоанна");

        return key;
    };

    // Нумерованные послания: смотрим short и full, предпочитаем то, что начинается с цифры
    const bool bNumbered = !b.isEmpty() && b.at(0).isDigit();
    const bool aNumbered = !a.isEmpty() && a.at(0).isDigit();
    if (bNumbered)
        return lookup(b);
    if (aNumbered)
        return lookup(a);

    QString cb = lookup(b);
    QString ca = lookup(a);
    // Сравниваем с подготовленными формами: lookup() нормализует «1-е посл.» → «1 посл.»
    if (!b.isEmpty() && cb != prepare(b))
        return cb;
    if (!a.isEmpty() && ca != prepare(a))
        return ca;
    if (!cb.isEmpty())
        return cb;
    if (!ca.isEmpty())
        return ca;
    return !b.isEmpty() ? b : a;
}

/** Порядковый номер книги в протестантском каноне 1–66 (0 = неизвестно). */
static int canonicalOrderFromKey(const QString &key)
{
    if (key.isEmpty())
        return 0;
    static const QStringList order = {
        QString::fromUtf8("бытие"), QString::fromUtf8("исход"), QString::fromUtf8("левит"),
        QString::fromUtf8("числа"), QString::fromUtf8("второзаконие"),
        QString::fromUtf8("исус навин"), QString::fromUtf8("судьи"), QString::fromUtf8("руфь"),
        QString::fromUtf8("1 царств"), QString::fromUtf8("2 царств"),
        QString::fromUtf8("3 царств"), QString::fromUtf8("4 царств"),
        QString::fromUtf8("1 паралипоменон"), QString::fromUtf8("2 паралипоменон"),
        QString::fromUtf8("ездра"), QString::fromUtf8("неемия"), QString::fromUtf8("есфирь"),
        QString::fromUtf8("иов"), QString::fromUtf8("псалтирь"), QString::fromUtf8("притчи"),
        QString::fromUtf8("екклесиаст"), QString::fromUtf8("песнь песней"),
        QString::fromUtf8("исаия"), QString::fromUtf8("иеремия"), QString::fromUtf8("плач иеремии"),
        QString::fromUtf8("иезекииль"), QString::fromUtf8("даниил"),
        QString::fromUtf8("осия"), QString::fromUtf8("иоиль"), QString::fromUtf8("амос"),
        QString::fromUtf8("авдий"), QString::fromUtf8("иона"), QString::fromUtf8("михей"),
        QString::fromUtf8("наум"), QString::fromUtf8("аввакум"), QString::fromUtf8("софония"),
        QString::fromUtf8("аггей"), QString::fromUtf8("захария"), QString::fromUtf8("малахия"),
        QString::fromUtf8("матфея"), QString::fromUtf8("марка"), QString::fromUtf8("луки"),
        QString::fromUtf8("иоанна"),
        QString::fromUtf8("деяния"),
        QString::fromUtf8("римлянам"), QString::fromUtf8("1 коринфянам"), QString::fromUtf8("2 коринфянам"),
        QString::fromUtf8("галатам"), QString::fromUtf8("ефесянам"), QString::fromUtf8("филиппийцам"),
        QString::fromUtf8("колоссянам"), QString::fromUtf8("1 фессалоникийцам"),
        QString::fromUtf8("2 фессалоникийцам"), QString::fromUtf8("1 тимофею"),
        QString::fromUtf8("2 тимофею"), QString::fromUtf8("титу"), QString::fromUtf8("филимону"),
        QString::fromUtf8("евреям"),
        QString::fromUtf8("иакова"), QString::fromUtf8("1 петра"), QString::fromUtf8("2 петра"),
        QString::fromUtf8("1 иоанна"), QString::fromUtf8("2 иоанна"), QString::fromUtf8("3 иоанна"),
        QString::fromUtf8("иуды"),
        QString::fromUtf8("откровение")
    };
    // Порядок выше — западный (Павел после Деяний). Также поддержка «соборные после Деяний»:
    // ищем только точное совпадение ключа.
    const int idx = order.indexOf(key);
    return idx >= 0 ? idx + 1 : 0;
}

/** MyBible book_number → канонический ключ (протестант 66). */
static QString keyFromMyBibleNumber(int id)
{
    static const QHash<int, QString> map = {
        {10, QString::fromUtf8("бытие")}, {20, QString::fromUtf8("исход")},
        {30, QString::fromUtf8("левит")}, {40, QString::fromUtf8("числа")},
        {50, QString::fromUtf8("второзаконие")}, {60, QString::fromUtf8("исус навин")},
        {70, QString::fromUtf8("судьи")}, {80, QString::fromUtf8("руфь")},
        {90, QString::fromUtf8("1 царств")}, {100, QString::fromUtf8("2 царств")},
        {110, QString::fromUtf8("3 царств")}, {120, QString::fromUtf8("4 царств")},
        {130, QString::fromUtf8("1 паралипоменон")}, {140, QString::fromUtf8("2 паралипоменон")},
        {150, QString::fromUtf8("ездра")}, {160, QString::fromUtf8("неемия")},
        {190, QString::fromUtf8("есфирь")}, {220, QString::fromUtf8("иов")},
        {230, QString::fromUtf8("псалтирь")}, {240, QString::fromUtf8("притчи")},
        {250, QString::fromUtf8("екклесиаст")}, {260, QString::fromUtf8("песнь песней")},
        {290, QString::fromUtf8("исаия")}, {300, QString::fromUtf8("иеремия")},
        {310, QString::fromUtf8("плач иеремии")}, {330, QString::fromUtf8("иезекииль")},
        {340, QString::fromUtf8("даниил")}, {350, QString::fromUtf8("осия")},
        {360, QString::fromUtf8("иоиль")}, {370, QString::fromUtf8("амос")},
        {380, QString::fromUtf8("авдий")}, {390, QString::fromUtf8("иона")},
        {400, QString::fromUtf8("михей")}, {410, QString::fromUtf8("наум")},
        {420, QString::fromUtf8("аввакум")}, {430, QString::fromUtf8("софония")},
        {440, QString::fromUtf8("аггей")}, {450, QString::fromUtf8("захария")},
        {460, QString::fromUtf8("малахия")},
        {470, QString::fromUtf8("матфея")}, {480, QString::fromUtf8("марка")},
        {490, QString::fromUtf8("луки")}, {500, QString::fromUtf8("иоанна")},
        {510, QString::fromUtf8("деяния")},
        {520, QString::fromUtf8("римлянам")}, {530, QString::fromUtf8("1 коринфянам")},
        {540, QString::fromUtf8("2 коринфянам")}, {550, QString::fromUtf8("галатам")},
        {560, QString::fromUtf8("ефесянам")}, {570, QString::fromUtf8("филиппийцам")},
        {580, QString::fromUtf8("колоссянам")}, {590, QString::fromUtf8("1 фессалоникийцам")},
        {600, QString::fromUtf8("2 фессалоникийцам")}, {610, QString::fromUtf8("1 тимофею")},
        {620, QString::fromUtf8("2 тимофею")}, {630, QString::fromUtf8("титу")},
        {640, QString::fromUtf8("филимону")}, {650, QString::fromUtf8("евреям")},
        {660, QString::fromUtf8("иакова")}, {670, QString::fromUtf8("1 петра")},
        {680, QString::fromUtf8("2 петра")}, {690, QString::fromUtf8("1 иоанна")},
        {700, QString::fromUtf8("2 иоанна")}, {710, QString::fromUtf8("3 иоанна")},
        {720, QString::fromUtf8("иуды")}, {730, QString::fromUtf8("откровение")},
    };
    return map.value(id);
}

int Module::findBookIdMatching(const Module *other, int otherBookId) const
{
    if (!other || otherBookId < 1 || m_books.isEmpty())
        return -1;

    QString shortN, fullN;
    for (const auto &b : other->books()) {
        if (b.id == otherBookId) {
            shortN = b.shortName;
            fullN = b.fullName;
            break;
        }
    }

    // Ключ источника: имя или номер MyBible / 1–66
    QString want = canonicalBookKey(shortN, fullN);
    if (want.isEmpty() || canonicalOrderFromKey(want) == 0) {
        const QString fromMb = keyFromMyBibleNumber(otherBookId);
        if (!fromMb.isEmpty())
            want = fromMb;
        else if (otherBookId >= 1 && otherBookId <= 66) {
            // 1–66 в западном порядке Павла (как orderFromKey)
            static const QStringList order = {
                QString::fromUtf8("бытие"), QString::fromUtf8("исход"), QString::fromUtf8("левит"),
                QString::fromUtf8("числа"), QString::fromUtf8("второзаконие"),
                QString::fromUtf8("исус навин"), QString::fromUtf8("судьи"), QString::fromUtf8("руфь"),
                QString::fromUtf8("1 царств"), QString::fromUtf8("2 царств"),
                QString::fromUtf8("3 царств"), QString::fromUtf8("4 царств"),
                QString::fromUtf8("1 паралипоменон"), QString::fromUtf8("2 паралипоменон"),
                QString::fromUtf8("ездра"), QString::fromUtf8("неемия"), QString::fromUtf8("есфирь"),
                QString::fromUtf8("иов"), QString::fromUtf8("псалтирь"), QString::fromUtf8("притчи"),
                QString::fromUtf8("екклесиаст"), QString::fromUtf8("песнь песней"),
                QString::fromUtf8("исаия"), QString::fromUtf8("иеремия"), QString::fromUtf8("плач иеремии"),
                QString::fromUtf8("иезекииль"), QString::fromUtf8("даниил"),
                QString::fromUtf8("осия"), QString::fromUtf8("иоиль"), QString::fromUtf8("амос"),
                QString::fromUtf8("авдий"), QString::fromUtf8("иона"), QString::fromUtf8("михей"),
                QString::fromUtf8("наум"), QString::fromUtf8("аввакум"), QString::fromUtf8("софония"),
                QString::fromUtf8("аггей"), QString::fromUtf8("захария"), QString::fromUtf8("малахия"),
                QString::fromUtf8("матфея"), QString::fromUtf8("марка"), QString::fromUtf8("луки"),
                QString::fromUtf8("иоанна"), QString::fromUtf8("деяния"),
                QString::fromUtf8("римлянам"), QString::fromUtf8("1 коринфянам"),
                QString::fromUtf8("2 коринфянам"), QString::fromUtf8("галатам"),
                QString::fromUtf8("ефесянам"), QString::fromUtf8("филиппийцам"),
                QString::fromUtf8("колоссянам"), QString::fromUtf8("1 фессалоникийцам"),
                QString::fromUtf8("2 фессалоникийцам"), QString::fromUtf8("1 тимофею"),
                QString::fromUtf8("2 тимофею"), QString::fromUtf8("титу"),
                QString::fromUtf8("филимону"), QString::fromUtf8("евреям"),
                QString::fromUtf8("иакова"), QString::fromUtf8("1 петра"),
                QString::fromUtf8("2 петра"), QString::fromUtf8("1 иоанна"),
                QString::fromUtf8("2 иоанна"), QString::fromUtf8("3 иоанна"),
                QString::fromUtf8("иуды"), QString::fromUtf8("откровение")
            };
            want = order.at(otherBookId - 1);
        }
    }
    if (want.isEmpty())
        return -1;

    const int wantOrder = canonicalOrderFromKey(want);

    // 1) Точное совпадение канонического ключа
    for (const auto &b : m_books) {
        QString got = canonicalBookKey(b.shortName, b.fullName);
        if (got.isEmpty())
            got = keyFromMyBibleNumber(b.id);
        if (!got.isEmpty() && got == want)
            return b.id;
    }

    // 2) Совпадение по порядковому номеру 1–66 (Титу ≠ Иоанна)
    if (wantOrder > 0) {
        for (const auto &b : m_books) {
            QString got = canonicalBookKey(b.shortName, b.fullName);
            if (got.isEmpty())
                got = keyFromMyBibleNumber(b.id);
            if (canonicalOrderFromKey(got) == wantOrder)
                return b.id;
        }
    }

    // 3) Точное совпадение нормализованных имён (без startsWith)
    const QString wShort = normalizeBookKey(shortN);
    const QString wFull = normalizeBookKey(fullN);
    for (const auto &b : m_books) {
        const QString bs = normalizeBookKey(b.shortName);
        const QString bf = normalizeBookKey(b.fullName);
        if ((!wShort.isEmpty() && (bs == wShort || bf == wShort))
            || (!wFull.isEmpty() && (bs == wFull || bf == wFull))) {
            // Защита: не отдаём книгу с другим каноническим ключом
            QString got = canonicalBookKey(b.shortName, b.fullName);
            if (got.isEmpty())
                got = keyFromMyBibleNumber(b.id);
            if (got.isEmpty() || got == want || canonicalOrderFromKey(got) == wantOrder)
                return b.id;
        }
    }

    return -1;
}

bool Module::isBibleText() const
{
    if (!m_valid)
        return false;
    const QString t = m_type.toLower().trimmed();
    const QString n = m_name.toLower();
    // Словари / комментарии / толкования / сноски — не библейский текст
    if (t.contains(QLatin1String("comment")) || t.contains(QString::fromUtf8("коммент"))
        || t.contains(QLatin1String("dict")) || t.contains(QLatin1String("lexicon"))
        || t.contains(QString::fromUtf8("слов")) || t.contains(QLatin1String("concord"))
        || t.contains(QString::fromUtf8("симфон")) || t.contains(QString::fromUtf8("справ"))
        || t.contains(QString::fromUtf8("толкован")) || t.contains(QLatin1String("exposit"))
        || t.contains(QLatin1String("footnote")) || t.contains(QString::fromUtf8("сноск"))
        || t.contains(QLatin1String("notes")) || t == QLatin1String("strong"))
        return false;
    if (t.isEmpty() || t == QLatin1String("bible") || t == QLatin1String("text")
        || t == QLatin1String("interlinear") || t == QLatin1String("biblequote")
        || t.contains(QLatin1String("bible")))
        return true;
    // Имя словаря без type=bible
    if (n.contains(QString::fromUtf8("словарь")) || n.contains(QString::fromUtf8("словарн"))
        || n.contains(QLatin1String("dict"))
        || n.contains(QString::fromUtf8("симфон")) || n.contains(QString::fromUtf8("лексикон"))
        || n.contains(QString::fromUtf8("дворецк")))
        return false;
    // по умолчанию — библейский текст (переводы)
    return true;
}


bool Module::isDictionary() const
{
    if (!m_valid)
        return false;
    const QString t = m_type.toLower().trimmed();
    const QString n = m_name.toLower();

    // Явный тип словаря / лексикона / симфонии
    if (t.contains(QLatin1String("dict"))
        || t.contains(QLatin1String("lexicon"))
        || t.contains(QString::fromUtf8("словарь"))
        || t.contains(QString::fromUtf8("словар"))
        || t.contains(QLatin1String("concord"))
        || t.contains(QString::fromUtf8("симфон"))
        || t.contains(QString::fromUtf8("справ"))
        || t == QLatin1String("strong"))
        return true;

    // Библейский текст (в т.ч. «с номерами Стронга») — не словарь
    const bool typeBible =
        t.isEmpty() || t == QLatin1String("bible") || t == QLatin1String("text")
        || t == QLatin1String("biblequote") || t == QLatin1String("interlinear")
        || (t.contains(QLatin1String("bible")) && !t.contains(QLatin1String("dict")));
    if (typeBible)
        return false;
    if (t.contains(QLatin1String("comment")) || t.contains(QString::fromUtf8("коммент"))
        || t.contains(QString::fromUtf8("толкован")) || t.contains(QLatin1String("footnote")))
        return false;

    // По имени — только если тип не библия
    return n.contains(QLatin1String("strong"))
        || n.contains(QString::fromUtf8("стронг"))
        || n.contains(QString::fromUtf8("дворецк"))
        || n.contains(QLatin1String("lexicon"))
        || n.contains(QString::fromUtf8("лексикон"))
        || n.contains(QString::fromUtf8("словарь"))
        || n.contains(QString::fromUtf8("словарн"))
        || n.contains(QString::fromUtf8("симфон"))
        || n.contains(QString::fromUtf8("справ"));
}

bool Module::isCommentary() const
{
    if (!m_valid)
        return false;
    const QString t = m_type.toLower().trimmed();
    const QString n = m_name.toLower();
    return t.contains(QLatin1String("comment"))
        || t.contains(QString::fromUtf8("коммент"))
        || t.contains(QLatin1String("notes"))
        || t.contains(QString::fromUtf8("толкован"))
        || t.contains(QLatin1String("exposit"))
        || t.contains(QLatin1String("footnote"))
        || t.contains(QString::fromUtf8("сноск"))
        || t.contains(QLatin1String("apparatus"))
        || n.contains(QString::fromUtf8("коммент"))
        || n.contains(QString::fromUtf8("толкован"))
        || n.contains(QLatin1String("exposit"));
}

bool Module::openDatabase() const
{
    if (QSqlDatabase::contains(m_connectionName)) {
        m_db = QSqlDatabase::database(m_connectionName);
        return m_db.isOpen();
    }

    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        qWarning() << "QSQLITE driver not available";
        return false;
    }

    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    m_db.setDatabaseName(m_path + "/data.sqlite");
    if (!m_db.open()) {
        qWarning() << "Cannot open module database:" << m_db.lastError();
        return false;
    }
    return true;
}

QStringList Module::bookNames() const
{
    QStringList names;
    for (const auto &book : m_books)
        names << book.fullName;
    return names;
}

QString Module::getVerseText(int book, int chapter, int verse) const
{
    if (!openDatabase())
        return {};

    QString result;
    {
        QSqlQuery query(m_db);
        query.prepare("SELECT text FROM verses WHERE book = ? AND chapter = ? AND verse = ?");
        query.addBindValue(book);
        query.addBindValue(chapter);
        query.addBindValue(verse);
        if (query.exec() && query.next())
            result = query.value(0).toString();
    }

    // Комментарий, заданный диапазоном стихов (Мэтью Генри и т.п.):
    // относится ко всем стихам внутри диапазона.
    {
        QSqlQuery ranges(m_db);
        ranges.prepare(QStringLiteral(
            "SELECT text, chapter_from, verse_from FROM verse_ranges "
            "WHERE book = ? "
            "AND ((chapter_from < ?) OR (chapter_from = ? AND verse_from <= ?)) "
            "AND ((chapter_to > ?) OR (chapter_to = ? AND verse_to >= ?)) "
            "ORDER BY chapter_from, verse_from"));
        ranges.addBindValue(book);
        ranges.addBindValue(chapter);
        ranges.addBindValue(chapter);
        ranges.addBindValue(verse);
        ranges.addBindValue(chapter);
        ranges.addBindValue(chapter);
        ranges.addBindValue(verse);
        if (ranges.exec()) {
            while (ranges.next()) {
                // Точный стих уже показан из verses
                if (ranges.value(1).toInt() == chapter && ranges.value(2).toInt() == verse)
                    continue;
                if (!result.isEmpty())
                    result += QStringLiteral("<hr/>");
                result += ranges.value(0).toString();
            }
        }
    }
    return result;
}



static QString greekLexiconPath()
{
    // 1) рядом с бинарником /share
    QStringList candidates;
    candidates << QCoreApplication::applicationDirPath() + "/greek_lexicon.sqlite";
    candidates << QCoreApplication::applicationDirPath() + "/../share/bibleapp/greek_lexicon.sqlite";
    candidates << "/usr/share/bibleapp/greek_lexicon.sqlite";
    candidates << QStandardPaths::locate(QStandardPaths::AppDataLocation, "greek_lexicon.sqlite");
    for (const QString &p : candidates) {
        if (!p.isEmpty() && QFile::exists(p))
            return p;
    }
    return {};
}

static QString lookupFullLexicon(const QString &word)
{
    static bool tried = false;
    static QSqlDatabase db;
    static QString conn = QStringLiteral("greek_lex_conn");

    if (!tried) {
        tried = true;
        QString path = greekLexiconPath();
        if (path.isEmpty() || !QSqlDatabase::isDriverAvailable("QSQLITE"))
            return {};
        if (QSqlDatabase::contains(conn))
            db = QSqlDatabase::database(conn);
        else {
            db = QSqlDatabase::addDatabase("QSQLITE", conn);
            db.setDatabaseName(path);
            db.setConnectOptions("QSQLITE_OPEN_READONLY");
            if (!db.open())
                return {};
        }
    }
    if (!db.isOpen())
        return {};

    QString w = word;
    QSqlQuery q(db);
    q.prepare("SELECT gloss FROM greek WHERE lemma = ? LIMIT 1");
    q.addBindValue(w);
    if (q.exec() && q.next())
        return q.value(0).toString();

    // нормализация без диакритики
    QString folded;
    for (QChar ch : w) {
        // упрощённо: оставляем буквы
        if (ch.isLetter())
            folded.append(ch.toLower());
    }
    q.prepare("SELECT gloss FROM greek WHERE lemma_norm = ? LIMIT 1");
    q.addBindValue(folded);
    if (q.exec() && q.next())
        return q.value(0).toString();

    return {};
}


static QString translateGreekWord(const QString &word)
{
    static QHash<QString, QString> ru;
    if (ru.isEmpty()) {
        auto add = [&](const char *g, const char *r) {
            ru.insert(QString::fromUtf8(g), QString::fromUtf8(r));
        };
        add("ὁ", "арт."); add("ἡ", "арт."); add("τό", "арт."); add("τὸ", "арт.");
        add("καί", "и"); add("καὶ", "и"); add("δέ", "же"); add("δὲ", "же");
        add("γάρ", "ибо"); add("γὰρ", "ибо"); add("ἀλλά", "но"); add("ἀλλὰ", "но"); add("ἀλλ’", "но");
        add("ὅτι", "что, ибо"); add("ἵνα", "чтобы"); add("οὐ", "не"); add("οὐκ", "не"); add("μή", "не"); add("μὴ", "не");
        add("ἐν", "в"); add("Ἐν", "в"); add("εἰς", "в, к"); add("ἐκ", "из"); add("πρὸς", "к, у"); add("πρός", "к, у");
        add("διά", "через"); add("διὰ", "через"); add("δι’", "через"); add("ἀπό", "от"); add("ἀπὸ", "от");
        add("θεός", "Бог"); add("θεὸς", "Бог"); add("θεοῦ", "Бога"); add("θεόν", "Бога"); add("θεὸν", "Бога");
        add("λόγος", "слово"); add("Ἰησοῦς", "Иисус"); add("Χριστός", "Христос"); add("Χριστοῦ", "Христа");
        add("πνεῦμα", "дух"); add("υἱός", "сын"); add("πατήρ", "отец"); add("πατρός", "отца");
        add("ἄνθρωπος", "человек"); add("κόσμος", "мир"); add("ζωή", "жизнь"); add("ζωὴ", "жизнь");
        add("φῶς", "свет"); add("σκοτία", "тьма"); add("ἀρχῇ", "начале"); add("ἀρχή", "начало");
        add("ἦν", "было"); add("ἐγένετο", "стало"); add("γέγονεν", "стало");
        add("αὐτοῦ", "его"); add("αὐτόν", "его"); add("αὐτὸν", "его"); add("αὐτῶν", "их");
        add("οὗτος", "сей"); add("πάντα", "всё"); add("χωρὶς", "без"); add("οὐδὲ", "ни");
        add("Ἰωάννης", "Иоанн"); add("μαρτυρίαν", "свидетельство"); add("φωτίζει", "просвещает");
        add("δόξαν", "славу"); add("χάριτος", "благодати"); add("ἀληθείας", "истины");
        add("μονογενὴς", "единородный"); add("ἐξηγήσατο", "явил");
    }

    QString w = word.trimmed();
    while (!w.isEmpty() && !w[0].isLetter())
        w = w.mid(1);
    while (!w.isEmpty() && !w.back().isLetter())
        w.chop(1);
    if (w.isEmpty())
        return {};

    if (ru.contains(w))
        return ru.value(w);

    for (auto it = ru.constBegin(); it != ru.constEnd(); ++it) {
        if (it.key().compare(w, Qt::CaseInsensitive) == 0)
            return it.value();
    }

    QString full = lookupFullLexicon(w);
    if (!full.isEmpty())
        return full;

    return QString::fromUtf8("—");
}

static bool isGreekToken(const QString &s)
{
    if (s.isEmpty())
        return false;
    int letters = 0, greek = 0;
    for (QChar c : s) {
        if (c.isLetter()) {
            ++letters;
            const uint u = c.unicode();
            // Greek and Coptic, Greek Extended
            if ((u >= 0x0370 && u <= 0x03FF) || (u >= 0x1F00 && u <= 0x1FFF))
                ++greek;
        }
    }
    return letters > 0 && greek * 2 >= letters; // большинство букв — греческие
}

static bool isHebrewToken(const QString &s)
{
    if (s.isEmpty())
        return false;
    int letters = 0, heb = 0;
    for (QChar c : s) {
        if (c.isLetter()) {
            ++letters;
            const uint u = c.unicode();
            if (u >= 0x0590 && u <= 0x05FF)
                ++heb;
        }
    }
    return letters > 0 && heb * 2 >= letters;
}

static bool isCyrillicToken(const QString &s)
{
    if (s.isEmpty())
        return false;
    int letters = 0, cyr = 0;
    for (QChar c : s) {
        if (c.isLetter()) {
            ++letters;
            const uint u = c.unicode();
            if ((u >= 0x0400 && u <= 0x04FF) || (u >= 0x0500 && u <= 0x052F))
                ++cyr;
        }
    }
    return letters > 0 && cyr * 2 >= letters;
}

static bool isStrongNumToken(const QString &s)
{
    if (s.isEmpty())
        return false;
    QString t = s.trimmed();
    // 976  G976  H7225  2424a
    int i = 0;
    if (t.size() >= 2 && (t[0] == QLatin1Char('G') || t[0] == QLatin1Char('g')
                          || t[0] == QLatin1Char('H') || t[0] == QLatin1Char('h')))
        i = 1;
    if (i >= t.size() || !t[i].isDigit())
        return false;
    int digits = 0;
    while (i < t.size() && t[i].isDigit()) {
        ++digits;
        ++i;
    }
    if (digits < 1 || digits > 5)
        return false;
    // суффикс a/b
    if (i < t.size()) {
        if (t.size() - i > 1)
            return false;
        const QChar c = t[i].toLower();
        if (c != QLatin1Char('a') && c != QLatin1Char('b'))
            return false;
    }
    return true;
}

static bool isMorphToken(const QString &s)
{
    if (s.isEmpty() || s.size() > 16)
        return false;
    // N-NSF, V-AAI-3S, CONJ, PREP, T-ASM, P-GSM, ADV, PRT ...
    bool hasLetter = false, hasDigit = false, hasHyphen = false;
    for (QChar c : s) {
        if (c.isLetter())
            hasLetter = true;
        else if (c.isDigit())
            hasDigit = true;
        else if (c == QLatin1Char('-') || c == QLatin1Char('/'))
            hasHyphen = true;
        else
            return false;
    }
    if (!hasLetter)
        return false;
    // CONJ PREP ADV ASN и т.п. без дефиса
    const QString u = s.toUpper();
    if (u == QLatin1String("CONJ") || u == QLatin1String("PREP")
        || u == QLatin1String("ADV") || u == QLatin1String("PRT")
        || u == QLatin1String("COND") || u == QLatin1String("INJ")
        || u == QLatin1String("ARAM") || u == QLatin1String("HEB")
        || u == QLatin1String("N-PRI") || u == QLatin1String("N-LI")
        || u == QLatin1String("N-OI") || u == QLatin1String("ASN")
        || u == QLatin1String("NSN") || u == QLatin1String("NPN"))
        return true;
    // Коды вида X-YYY или V-AAI-3S
    if (hasHyphen)
        return true;
    // Короткий латинский морфокод ЗАГЛАВНЫМИ: ASN, DSM, NPM…
    if (!hasDigit && s.size() >= 2 && s.size() <= 6) {
        bool allLatinUpper = true;
        for (QChar c : s) {
            if (c < QLatin1Char('A') || c > QLatin1Char('Z')) {
                allLatinUpper = false;
                break;
            }
        }
        if (allLatinUpper)
            return true;
    }
    return false;
}

static bool isLatinGreekToken(const QString &s)
{
    if (s.isEmpty() || s.size() > 48)
        return false;
    if (isStrongNumToken(s) || isMorphToken(s))
        return false;
    if (isCyrillicToken(s) || isGreekToken(s) || isHebrewToken(s))
        return false;

    int letters = 0, latin = 0;
    for (QChar c : s) {
        if (c.isLetter()) {
            ++letters;
            const QChar l = c.toLower();
            if (l >= QLatin1Char('a') && l <= QLatin1Char('z'))
                ++latin;
        } else if (c.isDigit()) {
            return false;
        }
    }
    // только латиница
    if (letters < 1 || latin != letters)
        return false;
    return true;
}

static bool isOrigLangToken(const QString &s)
{
    return isGreekToken(s) || isHebrewToken(s) || isLatinGreekToken(s);
}

static bool looksLikePlainInterlinear(const QString &text)
{
    if (text.isEmpty())
        return false;
    if (text.contains(QChar(0x00A6)) || text.contains(QLatin1Char('|')))
        return true;
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("\\s+")),
                                         Qt::SkipEmptyParts);
    if (parts.size() < 4)
        return false;
    int orig = 0, cyr = 0, strongs = 0, morphs = 0, latinG = 0;
    for (const QString &p : parts) {
        if (isGreekToken(p) || isHebrewToken(p))
            ++orig;
        else if (isLatinGreekToken(p)) {
            ++orig;
            ++latinG;
        } else if (isCyrillicToken(p))
            ++cyr;
        else if (isStrongNumToken(p))
            ++strongs;
        else if (isMorphToken(p))
            ++morphs;
    }
    // Unicode-подстрочник со стронгами
    if (orig >= 3 && (cyr >= 2 || strongs >= 2) && (strongs + morphs) >= 2)
        return true;
    // Латинизированный подстрочник BibleQuote: presbuteroV Старец eklekth избранной …
    if (latinG >= 3 && cyr >= 3)
        return true;
    // чередование orig/cyr
    int pairs = 0;
    for (int i = 0; i + 1 < parts.size(); ++i) {
        if (isOrigLangToken(parts.at(i)) && isCyrillicToken(parts.at(i + 1)))
            ++pairs;
    }
    if (pairs >= 3)
        return true;
    return false;
}

static QString makeInterlinearChip(const QString &orig, const QString &gloss,
                                   const QString &strong, const QString &morph,
                                   bool isRed = false)
{
    QString strongFull = strong.trimmed().toUpper();
    if (!strongFull.isEmpty() && strongFull[0].isDigit()) {
        if (isHebrewToken(orig))
            strongFull.prepend(QLatin1Char('H'));
        else
            strongFull.prepend(QLatin1Char('G'));
    }

    QString title = strongFull;
    if (!gloss.isEmpty())
        title = title.isEmpty() ? gloss : (title + QStringLiteral(" — ") + gloss);
    if (!morph.isEmpty())
        title += QStringLiteral(" [") + morph + QLatin1Char(']');

    // Морфология вида T-NSM не должна разрываться по дефису на две строки
    QString morphDisplay = morph;
    morphDisplay.replace(QLatin1Char('-'), QChar(0x2011));
    const QString bottom = strongFull.isEmpty()
                               ? QString()
                               : strongFull.toHtmlEscaped();

    const QString hrefStr = QStringLiteral("w://word?g=%1&m=%2&s=%3&morph=%4")
                                .arg(QString::fromUtf8(QUrl::toPercentEncoding(orig)),
                                     QString::fromUtf8(QUrl::toPercentEncoding(gloss)),
                                     QString::fromUtf8(QUrl::toPercentEncoding(strongFull)),
                                     QString::fromUtf8(QUrl::toPercentEncoding(morph)));

    // Qt не поддерживает inline-block и блочные span, поэтому чип раскладываем
    // в одну inline-строку: оригинал, глосса, номер Стронга, морфология.
    const QString strongPart = bottom.isEmpty()
        ? QString()
        : QStringLiteral(" <span style='font-size:14px;font-weight:600;color:#8B0000;'>%1</span>")
              .arg(bottom);
    const QString morphPart = morph.isEmpty()
        ? QString()
        : QStringLiteral(" <span style='font-size:11px;color:#6a5a4a;'>%1</span>")
              .arg(morphDisplay.toHtmlEscaped());

    // Только одинарные кавычки в атрибутах — чтобы " в тексте не ломал HTML
    return QStringLiteral(
               "<span style='margin:0 14px 0 0;'>"
               "<a href='%1' title='%2' style='text-decoration:none;cursor:pointer'>"
               "<span style='font-size:18px;font-weight:600;color:%6;'>%3</span>"
               " <span style='font-size:15px;color:#1a120a;'>%4</span>"
               "%5%7"
               "</a></span> ")
        .arg(hrefStr.toHtmlEscaped(),
             title.toHtmlEscaped(),
             orig.toHtmlEscaped(),
             gloss.toHtmlEscaped(),
             strongPart,
             isRed ? QStringLiteral("#b71c1c") : QStringLiteral("#c62828"),
             morphPart);
}

static QString splitInterlinearGlued(const QString &text)
{
    auto scriptOf = [](QChar c) -> int {
        const uint u = c.unicode();
        if ((u >= 0x0370 && u <= 0x03FF) || (u >= 0x1F00 && u <= 0x1FFF))
            return 1; // greek
        if ((u >= 0x0400 && u <= 0x04FF) || (u >= 0x0500 && u <= 0x052F))
            return 2; // cyrillic
        if ((c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
            || (c >= QLatin1Char('a') && c <= QLatin1Char('z')))
            return 3; // latin
        if (c.isDigit())
            return 4;
        return 0;
    };
    auto isStrongStart = [](const QString &s, int i) -> int {
        if (i >= s.size())
            return 0;
        int j = i;
        if (s[j] == QLatin1Char('G') || s[j] == QLatin1Char('g')
            || s[j] == QLatin1Char('H') || s[j] == QLatin1Char('h'))
            ++j;
        if (j >= s.size() || !s[j].isDigit())
            return 0;
        int digits = 0;
        while (j < s.size() && s[j].isDigit() && digits < 5) {
            ++j;
            ++digits;
        }
        if (digits < 1)
            return 0;
        if (j < s.size()) {
            const QChar c = s[j].toLower();
            if (c == QLatin1Char('a') || c == QLatin1Char('b'))
                ++j;
        }
        if (s[i] != QLatin1Char('G') && s[i] != QLatin1Char('g')
            && s[i] != QLatin1Char('H') && s[i] != QLatin1Char('h') && digits < 3)
            return 0;
        return j - i;
    };

    QString out;
    out.reserve(text.size() + 128);
    int prevScript = 0;
    for (int i = 0; i < text.size(); ) {
        if (text[i].isSpace()) {
            if (out.isEmpty() || !out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
            prevScript = 0;
            ++i;
            continue;
        }
        // пунктуация — отделяем пробелами
        if (text[i].isPunct() && text[i] != QLatin1Char('-') && text[i] != QLatin1Char('/')) {
            if (!out.isEmpty() && !out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
            out += text[i];
            out += QLatin1Char(' ');
            prevScript = 0;
            ++i;
            continue;
        }
        const int slen = isStrongStart(text, i);
        if (slen > 0) {
            if (!out.isEmpty() && !out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
            out += text.mid(i, slen);
            out += QLatin1Char(' ');
            prevScript = 0;
            i += slen;
            continue;
        }
        const int sc = scriptOf(text[i]);
        if (sc != 0 && prevScript != 0 && sc != prevScript) {
            if (!out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
        }
        out += text[i];
        if (sc != 0)
            prevScript = sc;
        ++i;
    }
    return out.simplified();
}

static QString annotatePlainInterlinear(const QString &text)
{
    const QStringList parts = splitInterlinearGlued(text).split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QStringList out;
    int i = 0;
    const int n = parts.size();
    bool inRed = false;
    while (i < n) {
        QString tok = parts.at(i);
        if (tok.contains(QChar(1))) { inRed = true; tok.remove(QChar(1)); }
        bool endRed = tok.contains(QChar(2));
        if (endRed) tok.remove(QChar(2));
        if (tok.isEmpty()) { ++i; if (endRed) inRed = false; continue; }
        if (isOrigLangToken(tok)) {
            const QString orig = tok;
            ++i;
            // несколько латинских/греч. кусков подряд без кириллицы — одно «слово»?
            // обычно один токен = одно слово
            QStringList glossParts;
            while (i < n && isCyrillicToken(parts.at(i))) {
                glossParts << parts.at(i);
                ++i;
            }
            QString strong;
            if (i < n && isStrongNumToken(parts.at(i))) {
                strong = parts.at(i);
                ++i;
            }
            QString morph;
            if (i < n && isMorphToken(parts.at(i))) {
                morph = parts.at(i);
                ++i;
            }
            out << makeInterlinearChip(orig, glossParts.join(QLatin1Char(' ')), strong, morph, inRed);
            if (endRed) inRed = false;
        } else {
            // пунктуация / мусор
            if (!isStrongNumToken(tok) && !isMorphToken(tok) && !isCyrillicToken(tok)) {
                out << QStringLiteral("<span style=\"color:#999; font-size:11px;\">%1</span> ")
                           .arg(tok.toHtmlEscaped());
            } else if (isCyrillicToken(tok)) {
                // кириллица без исходника — показываем как обычный текст
                out << QStringLiteral("<span style=\"color:#1a120a;font-size:20px;font-weight:600;\">%1</span> ")
                           .arg(tok.toHtmlEscaped());
            }
            ++i;
        }
    }
    return QStringLiteral("<div style='font-size:19px; line-height:2.1;'>")
        + out.join(QString())
        + QStringLiteral("</div>");
}

static QString annotateGreek(const QString &greek)
{
    // Формат подстрочника: ORIG¦GLOSS¦STRONG  (слова через пробел)
    QStringList parts = splitInterlinearGlued(greek).split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QStringList out;
    bool pipeInterlinear = false;
    for (const QString &p : parts) {
        if (p.contains(QChar(0x00A6)) || p.contains(QLatin1Char('|'))) {
            pipeInterlinear = true;
            break;
        }
    }

    if (pipeInterlinear) {
        for (const QString &rawPart : parts) {
            QStringList fields = rawPart.split(QChar(0x00A6));
            if (fields.size() < 2)
                fields = rawPart.split(QLatin1Char('|'));
            if (fields.size() < 2) {
                out << rawPart.toHtmlEscaped() + QLatin1Char(' ');
                continue;
            }
            QString orig = fields.value(0).trimmed();
            QString gloss = fields.value(1).trimmed();
            QString strong = fields.value(2).trimmed().toUpper();
            QString morph = fields.value(3).trimmed();

            if (gloss.isEmpty() && !strong.isEmpty())
                gloss = Module::lookupStrongGloss(strong);
            if (gloss.isEmpty()) {
                gloss = translateGreekWord(orig);
                if (gloss == QString::fromUtf8("—"))
                    gloss.clear();
            }
            out << makeInterlinearChip(orig, gloss, strong, morph);
        }
        return out.join(QString());
    }

    // Сплошной текст: «Βίβλος Книга 976 N-NSF γενέσεως происхождения 1078 N-GSF …»
    if (looksLikePlainInterlinear(greek))
        return annotatePlainInterlinear(greek);

    // Простой греческий текст — кликабельные слова со словарём
    for (const QString &rawPart : parts) {
        QString part = rawPart;
        QString trail;
        while (!part.isEmpty() && !part.back().isLetter()) {
            trail.prepend(part.back());
            part.chop(1);
        }
        QString lead;
        while (!part.isEmpty() && !part[0].isLetter()) {
            lead.append(part[0]);
            part = part.mid(1);
        }
        if (part.isEmpty()) {
            out << rawPart.toHtmlEscaped() + QLatin1Char(' ');
            continue;
        }
        QString meaning = translateGreekWord(part);
        if (meaning == QString::fromUtf8("—"))
            meaning.clear();
        out << makeInterlinearChip(part, meaning, QString(), QString());
        if (!trail.isEmpty())
            out << trail.toHtmlEscaped();
    }
    return out.join(QString());
}

static QString highlightSearchTerms(const QString &escapedText, const QString &query)
{
    if (query.trimmed().isEmpty() || escapedText.isEmpty())
        return escapedText;

    struct Span { int start; int end; };
    QList<Span> spans;

    auto addMatches = [&](const QString &term) {
        if (term.isEmpty())
            return;
        QRegularExpression re(QRegularExpression::escape(term),
                              QRegularExpression::CaseInsensitiveOption);
        auto it = re.globalMatch(escapedText);
        while (it.hasNext()) {
            auto m = it.next();
            spans.append({(int)m.capturedStart(), (int)m.capturedEnd()});
        }
    };

    const QString q = query.trimmed().simplified();
    const QString phrase = q.toHtmlEscaped();

    // 1) Целая фраза целиком (приоритет)
    if (q.contains(QLatin1Char(' '))) {
        addMatches(phrase);
    }

    // 2) По словам — только если фраза не нашлась
    if (spans.isEmpty()) {
        const QStringList words = q.split(QRegularExpression(QStringLiteral("\\s+")),
                                          Qt::SkipEmptyParts);
        for (const QString &w : words) {
            if (w.length() < 2)
                continue;
            addMatches(w.toHtmlEscaped());
        }
    }

    // 3) одно слово
    if (spans.isEmpty() && !q.contains(QLatin1Char(' ')) && q.length() >= 2)
        addMatches(phrase);

    if (spans.isEmpty())
        return escapedText;

    std::sort(spans.begin(), spans.end(), [](const Span &a, const Span &b) {
        return a.start < b.start;
    });
    QList<Span> merged;
    for (const Span &s : spans) {
        if (merged.isEmpty() || s.start > merged.last().end)
            merged.append(s);
        else if (s.end > merged.last().end)
            merged.last().end = s.end;
    }
    QString out;
    int pos = 0;
    for (const Span &s : merged) {
        if (s.start > pos)
            out += escapedText.mid(pos, s.start - pos);
        out += QStringLiteral(
            "<mark style=\"background:#ffe28a;color:#1a1000;padding:0 2px;"
            "border-radius:2px;font-weight:600;\">");
        out += escapedText.mid(s.start, s.end - s.start);
        out += QStringLiteral("</mark>");
        pos = s.end;
    }
    if (pos < escapedText.size())
        out += escapedText.mid(pos);
    return out;
}

/** MyBible: <S>7225</S> → H7225/G7225 (буква по книге; 470+ — Новый Завет).
 *  Кликабельность номерам даёт linkifyStrongNums в окне чтения. */
static QString expandStrongTags(QString html, int book)
{
    static const QRegularExpression re(
        QStringLiteral("<S>\\s*([GH]?)(\\d{1,5})([a-z]?)\\s*</S>"),
        QRegularExpression::CaseInsensitiveOption);
    const QString defaultLetter = book >= 470 ? QStringLiteral("G") : QStringLiteral("H");
    QString out;
    out.reserve(html.size());
    int pos = 0;
    int lastEnd = -1;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        out += html.mid(pos, int(m.capturedStart()) - pos);
        // Два номера подряд (без текста между ними) разделяем пробелом
        if (int(m.capturedStart()) == lastEnd)
            out += QLatin1Char(' ');
        QString letter = m.captured(1).toUpper();
        if (letter.isEmpty())
            letter = defaultLetter;
        out += letter + m.captured(2) + m.captured(3);
        lastEnd = int(m.capturedEnd());
        pos = lastEnd;
    }
    out += html.mid(pos);
    return out;
}

/** Закрывает незакрытые красные span, чтобы красный цвет не «перетекал»
 *  в следующие стихи (вложенные <J> в Синодальном тексте). */
static QString balanceRedSpans(const QString &html)
{
    const QString needle = QStringLiteral("color:#c62828");
    int depth = 0;
    int spansOpen = 0;
    int spansClose = 0;
    QString out;
    out.reserve(html.size() + 16);
    int i = 0;
    while (i < html.size()) {
        if (html.at(i) == QLatin1Char('<')) {
            const int gt = html.indexOf(QLatin1Char('>'), i);
            if (gt < 0)
                break;
            const QString tag = html.mid(i, gt - i + 1);
            const QString low = tag.toLower();
            if (low.startsWith(QLatin1String("<span"))) {
                ++spansOpen;
                if (low.contains(needle))
                    ++depth;
            } else if (low == QLatin1String("</span>")) {
                ++spansClose;
                if (depth > 0)
                    --depth;
            }
            out += tag;
            i = gt + 1;
        } else {
            out += html.at(i);
            ++i;
        }
    }
    // Лишние закрывающие span (в источнике бывает </J> дважды) убираем с конца
    while (spansClose > spansOpen) {
        const int idx = out.lastIndexOf(QStringLiteral("</span>"), -1, Qt::CaseInsensitive);
        if (idx < 0)
            break;
        out.remove(idx, 7);
        --spansClose;
    }
    while (depth-- > 0)
        out += QStringLiteral("</span>");
    return out;
}

/** Оставляет в сохранённом фрагменте только безопасные inline-теги. */
static QString sanitizeStoredVerseHtml(QString html)
{
    static const QRegularExpression reScript(
        QStringLiteral("<script[^>]*>.*?</script>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reStyle(
        QStringLiteral("<style[^>]*>.*?</style>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reComment(
        QStringLiteral("<!--.*?-->"), QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reImg(
        QStringLiteral("<img\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);

    html.replace(reScript, QStringLiteral(" "));
    html.replace(reStyle, QStringLiteral(" "));
    html.replace(reComment, QStringLiteral(" "));
    html.replace(reImg, QStringLiteral(" "));

    static const QRegularExpression reBr(
        QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reBr, QStringLiteral("\n"));

    // MyBible: <pb/> — абзац, <t>…</t> — строка поэзии, <e>…</e> — выделение
    html.replace(QRegularExpression(QStringLiteral("<pb\\s*/?>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("\n"));
    html.replace(QRegularExpression(QStringLiteral("<t\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("\n"));
    html.replace(QRegularExpression(QStringLiteral("</t\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QString());
    html.replace(QRegularExpression(QStringLiteral("<e\\b[^>]*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<i>"));
    html.replace(QRegularExpression(QStringLiteral("</e\\s*>"),
                                    QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("</i>"));

    static const QRegularExpression reBlock(
        QStringLiteral("<\\/?(?:p|div|h[1-6]|li|tr|table|tbody|thead|tfoot|ul|ol|dl|dt|dd|"
                       "blockquote|section|article|header|footer|figure|figcaption|pre)\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reBlock, QStringLiteral("\n"));

    static const QRegularExpression reHr(
        QStringLiteral("<hr\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reHr, QStringLiteral("\n"));

    static const QRegularExpression reCell(
        QStringLiteral("<\\/?t[dh]\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reCell, QStringLiteral(" "));

    static const QRegularExpression reStrongOpen(
        QStringLiteral("<strong\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reStrongClose(
        QStringLiteral("</strong\\s*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reEmOpen(
        QStringLiteral("<em\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reEmClose(
        QStringLiteral("</em\\s*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reStrongOpen, QStringLiteral("<b>"));
    html.replace(reStrongClose, QStringLiteral("</b>"));
    html.replace(reEmOpen, QStringLiteral("<i>"));
    html.replace(reEmClose, QStringLiteral("</i>"));

    static const QRegularExpression reIOpen(
        QStringLiteral("<i\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reBOpen(
        QStringLiteral("<b\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reIOpen, QStringLiteral("<i>"));
    html.replace(reBOpen, QStringLiteral("<b>"));

    // Слова Иисуса / красный текст (BibleQuote, MyBible)
    static const QRegularExpression reFontRed(
        QStringLiteral(
            "<font\\b[^>]*\\bcolor\\s*=\\s*[\"']?\\s*"
            "(?:#?(?:ff0000|c00000|c62828|cc0000|b71c1c|e53935|f44336|d32f2f|800000|990000|8b0000|a52a2a|b22222|dc143c|b71c1c|red|darkred|crimson|firebrick)|"
            "rgb\\s*\\(\\s*2?5?5\\s*,\\s*0\\s*,\\s*0\\s*\\))"
            "[\"']?[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reFontClose(
        QStringLiteral("</font\\s*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reSpanRed(
        QStringLiteral(
            "<span\\b[^>]*style\\s*=\\s*[\"'][^\"']*\\bcolor\\s*:\\s*"
            "(?:#?(?:ff0000|c00000|c62828|cc0000|b71c1c|e53935|f44336|d32f2f|800000|990000|8b0000|a52a2a|b22222|dc143c)|red|"
            "rgb\\s*\\(\\s*2?5?5\\s*,\\s*0\\s*,\\s*0\\s*\\))"
            "[^\"']*[\"'][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reWjOpen(
        QStringLiteral(
            "<(?:span|font)\\b[^>]*class\\s*=\\s*[\"'][^\"']*"
            "(?:\\bwj\\b|words?[-_]?of[-_]?jesus|jesus[-_]?words)"
            "[^\"']*[\"'][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);

    // Слова Иисуса в MyBible / BibleQuote: <j>…</j>
    static const QRegularExpression reJesusOpen(
        QStringLiteral("<j\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reJesusClose(
        QStringLiteral("</j\\s*>"), QRegularExpression::CaseInsensitiveOption);

    const QString redOpen = QStringLiteral("<span style=\"color:#c62828;font-weight:500\">");
    html.replace(reFontRed, redOpen);
    html.replace(reSpanRed, redOpen);
    html.replace(reWjOpen, redOpen);
    html.replace(reJesusOpen, redOpen);
    html.replace(reJesusClose, QStringLiteral("</span>"));
    html.replace(reFontClose, QStringLiteral("</span>"));

    static const QRegularExpression reWjStyleOpen(
        QStringLiteral("<span\\b[^>]*style\\s*=\\s*[\"'][^\"']*color\\s*:\\s*#?c62828[^\"']*[\"'][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reWjStyleOpen, redOpen);

    static const QRegularExpression reClassRed(
        QStringLiteral("<(?:span|font)\\b[^>]*class\\s*=\\s*[\"'][^\"']*\\bred\\b[^\"']*[\"'][^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reClassRed, redOpen);

    // Оставляем только i/b/sup/sub/a/br/span
    static const QRegularExpression reOther(
        QStringLiteral("<(?!/?(?:i|b|sup|sub|a|br|span)\\b)[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reOther, QStringLiteral(" "));

    // Удаляем span без нашего red style
    static const QRegularExpression reBadSpanOpen(
        QStringLiteral("<span\\b(?![^>]*style\\s*=\\s*[\"'][^\"']*color\\s*:\\s*#?c62828)[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reBadSpanOpen, QStringLiteral(""));

    static const QRegularExpression reEmptyI(
        QStringLiteral("<i>\\s*</i>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reEmptyB(
        QStringLiteral("<b>\\s*</b>"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reEmptySup(
        QStringLiteral("<sup>\\s*</sup>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reEmptyI, QString());
    html.replace(reEmptyB, QString());
    html.replace(reEmptySup, QString());

    // Красный текст не должен выходить за пределы стиха
    html = balanceRedSpans(html);

    html.replace(QChar(0x00A0), QLatin1Char(' '));
    return html.trimmed();
}

/** Переписать ссылки MyBible (S:тема, B:книга глава:стих) в кликабельные схемы приложения. */
static QString rewriteDictionaryLinks(const QString &html)
{
    static const QRegularExpression reHref(
        QStringLiteral("href\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);

    QString out;
    int pos = 0;
    auto it = reHref.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        out += html.mid(pos, int(m.capturedStart()) - pos);

        QString target = m.captured(2).trimmed();
        const QString low = target.toLower();
        QString href = target;
        if (low.startsWith(QLatin1String("s:"))) {
            QString topic = target.mid(2).trimmed();
            // не кодируем повторно уже закодированную тему
            topic = QUrl::fromPercentEncoding(topic.toUtf8());
            href = QStringLiteral("s:") + QString::fromLatin1(QUrl::toPercentEncoding(topic));
        } else if (low.startsWith(QLatin1String("b:"))) {
            static const QRegularExpression reB1(
                QStringLiteral("^B:(\\d+)\\s+(\\d+):(\\d+)"),
                QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression reB2(
                QStringLiteral("^B:(\\d+):(\\d+):(\\d+)"),
                QRegularExpression::CaseInsensitiveOption);
            auto bm = reB1.match(target);
            if (!bm.hasMatch())
                bm = reB2.match(target);
            if (bm.hasMatch())
                href = QStringLiteral("mbible:%1/%2/%3").arg(bm.captured(1), bm.captured(2), bm.captured(3));
        }
        out += QStringLiteral("href=\"%1\"").arg(href.toHtmlEscaped());
        pos = int(m.capturedEnd());
    }
    out += html.mid(pos);
    return out;
}

/** Санитайзер статей словарей: сохраняет оформление, списки, таблицы и ссылки. */
static QString sanitizeDictionaryHtml(QString html)
{
    html.remove(QChar(0xFEFF));

    static const QRegularExpression reScript(
        QStringLiteral("<script[^>]*>.*?</script>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reStyle(
        QStringLiteral("<style[^>]*>.*?</style>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reHead(
        QStringLiteral("<head[^>]*>.*?</head>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression reComment(
        QStringLiteral("<!--.*?-->"), QRegularExpression::DotMatchesEverythingOption);
    html.replace(reScript, QStringLiteral(" "));
    html.replace(reStyle, QStringLiteral(" "));
    html.replace(reHead, QStringLiteral(" "));
    html.replace(reComment, QStringLiteral(" "));

    // MyBible-теги оформления → span
    const QString heStyle = QStringLiteral(
        "<span dir=\"rtl\" style=\"font-family:'Noto Serif Hebrew','DejaVu Sans',serif;"
        "color:#1565c0;font-size:1.12em;\">");
    html.replace(QRegularExpression(QStringLiteral("<heb\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption), heStyle);
    html.replace(QRegularExpression(QStringLiteral("<he\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption), heStyle);
    html.replace(QRegularExpression(QStringLiteral("</heb\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));
    html.replace(QRegularExpression(QStringLiteral("</he\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));
    html.replace(QRegularExpression(QStringLiteral("<el\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<span style=\"color:#1565c0;font-weight:700;\">"));
    html.replace(QRegularExpression(QStringLiteral("</el\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));
    html.replace(QRegularExpression(QStringLiteral("<df\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<span style=\"color:#666;font-style:italic;font-weight:700;\">"));
    html.replace(QRegularExpression(QStringLiteral("</df\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));
    html.replace(QRegularExpression(QStringLiteral("<bi\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<span style=\"color:#2e7d32;\">"));
    html.replace(QRegularExpression(QStringLiteral("</bi\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));
    html.replace(QRegularExpression(QStringLiteral("<nm\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption),
                 QStringLiteral("<span style=\"color:#1a120a;font-weight:700;\">"));
    html.replace(QRegularExpression(QStringLiteral("</nm\\s*>"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("</span>"));

    // <font color="3"> — числовые цвета MyBible
    {
        static const QRegularExpression reFont(
            QStringLiteral("<font\\b[^>]*color\\s*=\\s*[\"']?(\\d{1,2}|#[0-9a-fA-F]{3,8}|[a-zA-Z]+)[\"']?[^>]*>"),
            QRegularExpression::CaseInsensitiveOption);
        QString out;
        int pos = 0;
        auto it = reFont.globalMatch(html);
        while (it.hasNext()) {
            const auto m = it.next();
            out += html.mid(pos, int(m.capturedStart()) - pos);
            const QString c = m.captured(1);
            QString color;
            bool ok = false;
            const int idx = c.toInt(&ok);
            if (ok) {
                static const char *palette[] = {
                    "#1a120a", "#c62828", "#2e7d32", "#1565c0", "#6a1b9a",
                    "#8a5a2b", "#00838f", "#ef6c00", "#37474f", "#ad1457"
                };
                color = QString::fromLatin1(palette[qBound(0, idx, 9)]);
            } else {
                color = c;
            }
            out += QStringLiteral("<span style=\"color:%1;\">").arg(color);
            pos = int(m.capturedEnd());
        }
        out += html.mid(pos);
        html = out;
        html.replace(QRegularExpression(QStringLiteral("</font\\s*>"), QRegularExpression::CaseInsensitiveOption),
                     QStringLiteral("</span>"));
        html.replace(QRegularExpression(QStringLiteral("<font\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption),
                     QStringLiteral("<span>"));
    }

    // Ссылки: S:… / B:…
    html = rewriteDictionaryLinks(html);

    // Безопасные атрибуты
    static const QRegularExpression reEventAttr(
        QStringLiteral("\\s+on[a-zA-Z]+\\s*=\\s*(?:\"[^\"]*\"|'[^']*'|[^\\s>]+)"));
    static const QRegularExpression reJsHref(
        QStringLiteral("href\\s*=\\s*['\"]\\s*javascript:[^'\"]*['\"]"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reEventAttr, QString());
    html.replace(reJsHref, QStringLiteral("href=\"#\""));

    static const QRegularExpression reImg(
        QStringLiteral("<img\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reImg, QString());

    // Убираем html/body-обёртки, оставляя содержимое
    static const QRegularExpression reWrapper(
        QStringLiteral("</?(?:html|body)\\b[^>]*>"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reWrapper, QString());

    // Разрешённые теги (оформление статей)
    static const QRegularExpression reOther(
        QStringLiteral("<(?!/?(?:a|b|i|u|s|strike|sup|sub|br|p|div|span|ul|ol|li|"
                       "table|thead|tbody|tfoot|tr|td|th|hr|center|blockquote)\\b)[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    html.replace(reOther, QString());

    // Ссылки делаем заметными
    static const QRegularExpression reAnchor(
        QStringLiteral("<a\\b(?![^>]*style\\s*=)"), QRegularExpression::CaseInsensitiveOption);
    html.replace(reAnchor, QStringLiteral("<a style=\"color:#6b3a1a;text-decoration:underline;\""));

    html.replace(QChar(0x00A0), QLatin1Char(' '));
    return html.trimmed();
}

QString Module::getChapterText(int book, int chapter, const QString &highlightQuery, int limit) const
{
    if (!openDatabase())
        return {};

    // Есть ли колонка text_orig (подстрочник)
    bool hasOrigCol = false;
    {
        QSqlQuery pr(m_db);
        if (pr.exec("PRAGMA table_info(verses)")) {
            while (pr.next()) {
                if (pr.value(1).toString() == QLatin1String("text_orig")) {
                    hasOrigCol = true;
                    break;
                }
            }
        }
    }

    // Словари: статья уже подготовлена конвертером/модулем — не прогоняем её
    // через санитайзер стихов (он удаляет div/ul/span и ссылки).
    const QString typeLowForDict = m_type.toLower();
    const bool dictionaryModule =
        typeLowForDict.contains(QLatin1String("dict"))
        || typeLowForDict.contains(QLatin1String("strong"))
        || typeLowForDict.contains(QLatin1String("lexicon"))
        || typeLowForDict.contains(QString::fromUtf8("слов"))
        || typeLowForDict.contains(QLatin1String("concord"))
        || typeLowForDict.contains(QString::fromUtf8("симфон"));

    QSqlQuery query(m_db);
    if (hasOrigCol)
        query.prepare(QStringLiteral("SELECT verse, text, text_orig FROM verses "
                                     "WHERE book = ? AND chapter = ? ORDER BY verse LIMIT ?"));
    else
        query.prepare(QStringLiteral("SELECT verse, text FROM verses "
                                     "WHERE book = ? AND chapter = ? ORDER BY verse LIMIT ?"));
    query.addBindValue(book);
    query.addBindValue(chapter);
    query.addBindValue(limit >= 0 ? limit : -1);
    if (!query.exec()) {
        qWarning() << "getChapterText failed:" << book << chapter << query.lastError();
        return {};
    }

    if (dictionaryModule) {
        QString out;
        while (query.next()) {
            const int v = query.value(0).toInt();
            QString article = query.value(1).toString();
            if (article.trimmed().isEmpty())
                continue;
            article = sanitizeDictionaryHtml(article);
            out += QStringLiteral("<div id='v%1' style='margin:0 0 1.1em 0;'>%2</div>")
                       .arg(v).arg(article);
        }
        return out;
    }

    QString result;
    const bool isCommentary = m_type.toLower().contains(QLatin1String("comment"))
        || m_type.toLower().contains(QString::fromUtf8("коммент"))
        || m_type.toLower().contains(QLatin1String("dict"))
        || m_type.toLower().contains(QString::fromUtf8("слов"))
        || m_type.toLower().contains(QLatin1String("footnote"))
        || m_type.toLower().contains(QString::fromUtf8("сноск"))
        || m_type.toLower().contains(QLatin1String("apparatus"));
    // Лупа (меню стиха) — только в синодальных переводах
    const QString nameLow = m_name.toLower();
    const bool showVerseMenu = nameLow.contains(QString::fromUtf8("синодальн"))
        || nameLow.contains(QLatin1String("synodal"));

    // Заголовки разделов (MyBible stories): verse → список заголовков
    QHash<int, QStringList> storyHeadings;
    {
        QSqlQuery sq(m_db);
        sq.prepare(QStringLiteral(
            "SELECT verse, title FROM stories WHERE book = ? AND chapter = ? "
            "ORDER BY verse, rowid"));
        sq.addBindValue(book);
        sq.addBindValue(chapter);
        if (sq.exec()) {
            while (sq.next())
                storyHeadings[sq.value(0).toInt()].append(sq.value(1).toString());
        }
    }
    auto storiesHtml = [&](int verse) {
        const QStringList titles = storyHeadings.value(verse);
        QString h;
        for (const QString &t : titles) {
            if (t.trimmed().isEmpty())
                continue;
            h += QStringLiteral(
                     "<div class='story-heading' style='margin:1.1em 0 0.35em 0; "
                     "font-weight:700; font-size:1.05em; color:#6b2c0d;'>%1</div>")
                     .arg(t);
        }
        return h;
    };
    // Заголовок на стих 0 / перед первым стихом
    result += storiesHtml(0);

    while (query.next()) {
        const int v = query.value(0).toInt();
        result += storiesHtml(v);
        QString text = query.value(1).toString();
        // MyBible: <S>7225</S> → H7225/G7225
        if (text.contains(QStringLiteral("<S>"), Qt::CaseInsensitive))
            text = expandStrongTags(text, book);
        // Пустые «стихи» (заполнители диапазона) не показываем
        {
            bool hasLetter = false;
            for (QChar ch : text) {
                if (ch.isLetter()) { hasLetter = true; break; }
            }
            if (!hasLetter)
                continue;
        }

        // Пустой стих (заполнитель после диапазона 1–6) — только номер
        if (text.trimmed().isEmpty() || text == QString(QChar(0x200B)))
            text.clear();

        if (!text.isEmpty()) {
            QString working = text;
            if (working.contains(QLatin1Char('<')))
                working = sanitizeStoredVerseHtml(working);

            QString stripped = working;
            if (stripped.contains(QLatin1Char('<'))) {
                QString built;
                built.reserve(stripped.size());
                int i = 0;
                int redDepth = 0;
                while (i < stripped.size()) {
                    if (stripped.at(i) == QLatin1Char('<')) {
                        const int gt = stripped.indexOf(QLatin1Char('>'), i);
                        if (gt < 0)
                            break;
                        const QString tag = stripped.mid(i, gt - i + 1).toLower();
                        const bool isClose = tag.startsWith(QLatin1String("</"));
                        const bool isRedOpen = !isClose
                            && (tag.contains(QLatin1String("c62828"))
                                || tag.contains(QLatin1String("wj"))
                                || (tag.contains(QLatin1String("color"))
                                    && (tag.contains(QLatin1String("red"))
                                        || tag.contains(QLatin1String("ff0000"))
                                        || tag.contains(QLatin1String("c00000")))));
                        if (isRedOpen) {
                            built += QChar(1);
                            ++redDepth;
                        } else if (isClose && redDepth > 0
                                   && (tag.startsWith(QLatin1String("</span"))
                                       || tag.startsWith(QLatin1String("</font")))) {
                            built += QChar(2);
                            --redDepth;
                        } else {
                            built += QLatin1Char(' ');
                        }
                        i = gt + 1;
                        continue;
                    }
                    built += stripped.at(i);
                    ++i;
                }
                stripped = built;
            }
            {
                static const QRegularExpression reWs(QStringLiteral("\\s+"));
                stripped = stripped.replace(reWs, QStringLiteral(" ")).trimmed();
            }

            const QString typeLow = m_type.toLower();
            const QString nameLow = m_name.toLower();
            const bool forceInterlinear =
                typeLow.contains(QLatin1String("interlinear"))
                || typeLow.contains(QString::fromUtf8("подстроч"))
                || typeLow.contains(QLatin1String("interlin"))
                || nameLow.contains(QString::fromUtf8("подстроч"))
                || nameLow.contains(QLatin1String("interlinear"))
                || nameLow.contains(QLatin1String("interlin"));

            if (forceInterlinear || looksLikePlainInterlinear(stripped))
                text = annotateGreek(stripped);
            else if (working.contains(QLatin1Char('<')))
                text = working;
            else
                text = working.toHtmlEscaped();
        }

        // Диапазоны и номера из источника («1-6а», «17 ») не трогаем.
        // Убираем только технический <sup>N</sup> и мусорные сноски в начале.
        {
            static const QRegularExpression reHasOwnNum(
                QStringLiteral(R"(^\s*\d{1,3}[a-zA-Zа-яА-ЯёЁ]?(?:\s*[-–—]\s*\d{1,3}[a-zA-Zа-яА-ЯёЁ]?)?)"));
            const bool keepSourceNum = reHasOwnNum.match(text).hasMatch();
            if (!keepSourceNum) {
                static const QRegularExpression reLeadNum(
                    QStringLiteral(R"(^\s*\d{1,3}[\.\)\:\*]\s+)"));
                text.replace(reLeadNum, QString());
                static const QRegularExpression reLeadSup(
                    QStringLiteral(R"(^\s*<sup\b[^>]*>\s*\d{1,3}\s*</sup>\s*)"),
                    QRegularExpression::CaseInsensitiveOption);
                text.replace(reLeadSup, QString());
            }
            static const QRegularExpression reJunkLead(
                QStringLiteral(R"(^[\*\†\‡\§]+\s*)"));
            text.replace(reJunkLead, QString());
            text = text.trimmed();
        }

        if (isCommentary)
            text.replace(QRegularExpression(QStringLiteral("\\n{2,}")),
                         QStringLiteral("\n"));
        text.replace(QChar('\n'), QStringLiteral("<br>"));

        if (!highlightQuery.isEmpty())
            text = highlightSearchTerms(text, highlightQuery);

        // Кликабельные сноски [1], [t], [12]… → note://marker
        {
            static const QRegularExpression reNote(
                QStringLiteral(R"(\[(\d{1,3}|[A-Za-zа-яА-ЯёЁ]{1,3})\])"));
            QString out;
            int pos = 0;
            auto it = reNote.globalMatch(text);
            while (it.hasNext()) {
                const auto m = it.next();
                // не трогаем, если уже внутри href
                const int from = int(m.capturedStart());
                const QString before = text.mid(qMax(0, from - 12), 12);
                if (before.contains(QLatin1String("href=")) || before.contains(QLatin1String("note:"))) {
                    continue;
                }
                out += text.mid(pos, from - pos);
                const QString mk = m.captured(1);
                // В ссылке передаём и стих, в котором стоит маркер, иначе сноска
                // ищется по текущему стиху из выпадающего списка, а не по нужному.
                out += QString(
                    QStringLiteral("<a href=\"note://n/%1/%2\" style=\"color:#8B4513;font-weight:700;"
                    "text-decoration:none;\" title=\"Сноска [%2]\">[%2]</a>")
                    .arg(v).arg(mk.toHtmlEscaped()));
                pos = int(m.capturedEnd());
            }
            if (pos > 0) {
                out += text.mid(pos);
                text = out;
            }
        }

        if (hasOrigCol) {
            const QString orig = query.value(2).toString();
            if (!orig.isEmpty()) {
                QString numberHtml = QString(
                    "<a name='v%1'></a>"
                    "<a href='v://%2/%3/%1' style='color:#8a5a2b; text-decoration:none;' "
                    "title='Параллельные места'>"
                    "<sup style='font-weight:700; font-size:0.75em;'>%1</sup></a>")
                    .arg(v).arg(book).arg(chapter);
                if (showVerseMenu) {
                    numberHtml += QString(
                        "<a href='verseact:%2:%3:%1' style='color:#d4891a;text-decoration:none;"
                        "font-size:1.1em;margin-left:4px;vertical-align:middle;opacity:0.95;' "
                        "title='Действия со стихом'><img src='lupa://icon' width='16' height='16' style='vertical-align:middle;margin:0 3px 0 2px;border:0' alt=''/></a>&nbsp;")
                        .arg(v).arg(book).arg(chapter);
                }
                result += QString(
                    "<div style='margin:6px 0 8px 0; padding-bottom:6px; "
                    "border-bottom:1px solid #e8dcc8;' id='v%1'>"
                    "%2"
                    "<div style='color:#2a1f14; line-height:1.55; text-align:justify;'>%3</div>"
                    "<div style='line-height:1.45; padding-left:0.3em; color:#3a3228; "
                    "font-size:0.95em; margin-top:4px;'>%4</div>"
                    "</div>")
                    .arg(v).arg(numberHtml).arg(text).arg(annotateGreek(orig));
                continue;
            }
        }

        QString numberHtml;
        // Если в тексте уже есть номер/диапазон как в источнике («1-6а», «17 »),
        // не дублируем цифру сверху.
        static const QRegularExpression reHasOwnNum(
            QStringLiteral(R"(^\s*(?:<[^>]+>\s*)*\d{1,3}[a-zA-Zа-яА-ЯёЁ]?(?:\s*[-–—]\s*\d{1,3}[a-zA-Zа-яА-ЯёЁ]?)?)"));
        const bool textHasNum = reHasOwnNum.match(text).hasMatch();
        const QString menuIcon = showVerseMenu
            ? QString(
                  "<a href='verseact:%2:%3:%1' style='color:#d4891a;text-decoration:none;"
                  "font-size:1.1em;margin-left:4px;vertical-align:middle;opacity:0.95;' "
                  "title='Действия со стихом'><img src='lupa://icon' width='16' height='16' style='vertical-align:middle;margin:0 3px 0 2px;border:0' alt=''/></a>&nbsp;")
                  .arg(v).arg(book).arg(chapter)
            : QString();
        if (isCommentary) {
            numberHtml = QStringLiteral("<a name='v%1'></a>").arg(v);
        } else if (textHasNum) {
            numberHtml = QStringLiteral("<a name='v%1'></a>").arg(v) + menuIcon;
        } else {
            numberHtml = QString(
                "<a name='v%1'></a>"
                "<a href='v://%2/%3/%1' style='color:#8a5a2b; text-decoration:none;' "
                "title='Параллельные места'>"
                "<sup style='font-weight:700; font-size:0.75em;'>%1</sup></a>")
                .arg(v).arg(book).arg(chapter) + menuIcon;
        }

        result += QString(
            "<div id='v%1' style='"
            "margin:0 0 0.5em 0; "
            "line-height:1.55; "
            "text-align:justify; "
            "color:#2a1f14;'>"
            "%2%3"
            "</div>")
            .arg(v).arg(numberHtml).arg(text);
    }
    return result;
}

int Module::chapterCount(int book) const
{
    // Реальное число глав по стихам (не «дырявый» ChapterQty из ini)
    if (openDatabase()) {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "SELECT COUNT(DISTINCT chapter) FROM verses WHERE book = ? AND length(trim(text)) > 0"));
        query.addBindValue(book);
        if (query.exec() && query.next()) {
            int n = query.value(0).toInt();
            if (n > 0)
                return n;
        }
        query.prepare(QStringLiteral("SELECT COALESCE(MAX(chapter),0) FROM verses WHERE book = ?"));
        query.addBindValue(book);
        if (query.exec() && query.next()) {
            int n = query.value(0).toInt();
            if (n > 0)
                return n;
        }
    }
    for (const auto &b : m_books) {
        if (b.id == book)
            return b.chapters;
    }
    return 0;
}

int Module::verseCount(int book, int chapter) const
{
    if (!openDatabase())
        return 0;

    QSqlQuery query(m_db);
    query.prepare("SELECT COUNT(*) FROM verses WHERE book = ? AND chapter = ?");
    query.addBindValue(book);
    query.addBindValue(chapter);
    if (query.exec() && query.next())
        return query.value(0).toInt();
    return 0;
}

QVector<int> Module::chapterNumbers(int book) const
{
    QVector<int> out;
    if (openDatabase()) {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "SELECT DISTINCT chapter FROM verses "
            "WHERE book = ? AND length(trim(text)) > 0 ORDER BY chapter"));
        query.addBindValue(book);
        if (query.exec()) {
            while (query.next())
                out.append(query.value(0).toInt());
        }
    }

    if (out.isEmpty()) {
        for (const auto &b : m_books) {
            if (b.id == book) {
                const int n = qMax(1, b.chapters);
                for (int c = 1; c <= n; ++c)
                    out.append(c);
                break;
            }
        }
    }
    if (out.isEmpty())
        out.append(1);
    return out;
}

QVector<int> Module::verseNumbers(int book, int chapter) const
{
    QVector<int> out;
    if (openDatabase()) {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral(
            "SELECT DISTINCT verse FROM verses "
            "WHERE book = ? AND chapter = ? AND length(trim(text)) > 0 ORDER BY verse"));
        query.addBindValue(book);
        query.addBindValue(chapter);
        if (query.exec()) {
            while (query.next())
                out.append(query.value(0).toInt());
        }
    }
    if (out.isEmpty())
        out.append(1);
    return out;
}


QString Module::bookNameById(int id) const
{
    for (const auto &b : m_books)
        if (b.id == id) return b.fullName;
    return QString::number(id);
}

QString Module::chapterLabel(int book) const
{
    const QString base = m_chapterString.isEmpty()
                             ? QString::fromUtf8("Глава")
                             : m_chapterString;
    if (!m_chapterStringPs.isEmpty()) {
        const QString full = bookNameById(book).toLower();
        if (full.contains(QString::fromUtf8("псалт")) || full.contains(QString::fromUtf8("псалом")))
            return m_chapterStringPs;
    }
    return base;
}


QString Module::bookAbbr(int bookId)
{
    static const char *abbr[] = {
        "",
        "Быт","Исх","Лев","Чис","Втор","Нав","Суд","Руф","1Цар","2Цар",
        "3Цар","4Цар","1Пар","2Пар","Езд","Неем","Есф","Иов","Пс","Прит",
        "Еккл","Песн","Ис","Иер","Плач","Иез","Дан","Ос","Иоил","Ам",
        "Авд","Ион","Мих","Наум","Авв","Соф","Агг","Зах","Мал",
        "Мф","Мк","Лк","Ин","Деян","Рим","1Кор","2Кор","Гал","Еф",
        "Флп","Кол","1Фес","2Фес","1Тим","2Тим","Тит","Флм","Евр","Иак",
        "1Пет","2Пет","1Ин","2Ин","3Ин","Иуд","Откр",
        // 67+ апокрифы / девтероканон
        "Тов","Иф","Прем","Сир","Вар","1Мак","2Мак","1Ен","Ман"
    };
    const int n = int(sizeof(abbr)/sizeof(abbr[0])) - 1;
    if (bookId < 1 || bookId > n)
        return QString::number(bookId);
    return QString::fromUtf8(abbr[bookId]);
}

QString Module::formatRef(int book, int chapter, int verseStart, int verseEnd)
{
    QString s = QStringLiteral("%1 %2:%3").arg(bookAbbr(book)).arg(chapter).arg(verseStart);
    if (verseEnd > verseStart)
        s += QStringLiteral("–%1").arg(verseEnd);
    return s;
}

QVector<CrossRef> Module::lookupCrossRefs(int book, int chapter, int verse)
{
    QVector<CrossRef> out;
    static QString conn = QStringLiteral("crossrefs_conn");
    QSqlDatabase db;
    if (QSqlDatabase::contains(conn)) {
        db = QSqlDatabase::database(conn);
    } else {
        db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        QStringList candidates;
        candidates << QStringLiteral("/usr/share/bibleapp/crossrefs.sqlite");
        candidates << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/bibleapp/crossrefs.sqlite");
        candidates << QCoreApplication::applicationDirPath() + QStringLiteral("/crossrefs.sqlite");
        candidates << QStringLiteral("/home/workdir/artifacts/bibleapp/resources/crossrefs.sqlite");
        for (const QString &p : candidates) {
            if (QFile::exists(p)) {
                db.setDatabaseName(p);
                break;
            }
        }
        if (db.databaseName().isEmpty() || !db.open())
            return out;
    }
    if (!db.isOpen())
        return out;

    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "SELECT ref_book, ref_chapter, ref_verse_start, ref_verse_end, note "
        "FROM crossrefs WHERE book=? AND chapter=? AND verse=? "
        "ORDER BY ref_book, ref_chapter, ref_verse_start"));
    q.addBindValue(book);
    q.addBindValue(chapter);
    q.addBindValue(verse);
    if (!q.exec())
        return out;

    QSet<QString> seen;
    while (q.next()) {
        CrossRef cr;
        cr.refBook = q.value(0).toInt();
        cr.refChapter = q.value(1).toInt();
        cr.refVerseStart = q.value(2).toInt();
        cr.refVerseEnd = q.value(3).toInt();
        cr.note = q.value(4).toString();
        cr.display = formatRef(cr.refBook, cr.refChapter, cr.refVerseStart, cr.refVerseEnd);
        const QString key = QStringLiteral("%1:%2:%3:%4")
                                .arg(cr.refBook).arg(cr.refChapter)
                                .arg(cr.refVerseStart).arg(cr.refVerseEnd);
        if (seen.contains(key))
            continue;
        seen.insert(key);
        out.append(cr);
    }
    return out;
}

// Поиск по всем книгам модуля (вся таблица verses, без фильтра по book/chapter)

QVector<SearchHit> Module::search(const QString &query, int limit) const
{
    QVector<SearchHit> hits;
    if (!openDatabase() || query.trimmed().isEmpty())
        return hits;

    const QString qNorm = query.trimmed().simplified(); // сжатые пробелы
    const QStringList words = qNorm.split(QRegularExpression(QStringLiteral("\\s+")),
                                          Qt::SkipEmptyParts);
    if (words.isEmpty())
        return hits;

    const bool isPhrase = words.size() >= 2;

    auto variantsOf = [](const QString &w) {
        QStringList v;
        v << w;
        v << w.toLower();
        v << w.toUpper();
        if (w.size() >= 1)
            v << (w.left(1).toUpper() + w.mid(1).toLower());
        v.removeDuplicates();
        return v;
    };

    QString sql = QStringLiteral("SELECT book, chapter, verse, text FROM verses WHERE 1=1");
    QVariantList binds;

    if (isPhrase) {
        // Фраза целиком: несколько регистровых вариантов
        const QStringList phraseVars = variantsOf(qNorm);
        // также вариант только lower для кириллицы
        QStringList likeVars = phraseVars;
        likeVars << qNorm.toLower();
        likeVars.removeDuplicates();
        sql += QStringLiteral(" AND (");
        for (int i = 0; i < likeVars.size(); ++i) {
            if (i) sql += QStringLiteral(" OR ");
            sql += QStringLiteral("text LIKE ?");
            binds << (QStringLiteral("%") + likeVars[i] + QStringLiteral("%"));
        }
        // запасной путь: все слова есть (если регистр/пробелы мешают LIKE фразы)
        sql += QStringLiteral(" OR (");
        for (int wi = 0; wi < words.size(); ++wi) {
            if (wi) sql += QStringLiteral(" AND ");
            sql += QStringLiteral("(");
            const QStringList vars = variantsOf(words[wi]);
            for (int i = 0; i < vars.size(); ++i) {
                if (i) sql += QStringLiteral(" OR ");
                sql += QStringLiteral("text LIKE ?");
                binds << (QStringLiteral("%") + vars[i] + QStringLiteral("%"));
            }
            sql += QStringLiteral(")");
        }
        sql += QStringLiteral("))");
    } else {
        for (const QString &w : words) {
            const QStringList vars = variantsOf(w);
            sql += QStringLiteral(" AND (");
            for (int i = 0; i < vars.size(); ++i) {
                if (i) sql += QStringLiteral(" OR ");
                sql += QStringLiteral("text LIKE ?");
                binds << (QStringLiteral("%") + vars[i] + QStringLiteral("%"));
            }
            sql += QStringLiteral(")");
        }
    }

    sql += QStringLiteral(" ORDER BY book, chapter, verse LIMIT ?");
    binds << (limit <= 0 ? 8000 : qMax(limit * 3, 200)); // запас под фильтр фразы

    QSqlQuery q(m_db);
    if (!q.prepare(sql))
        return hits;
    for (const QVariant &b : binds)
        q.addBindValue(b);
    if (!q.exec())
        return hits;

    static const QRegularExpression reTags(QStringLiteral("<[^>]+>"));
    // фраза с гибкими пробелами в plain-тексте
    QRegularExpression phraseRe;
    if (isPhrase) {
        QStringList esc;
        for (const QString &w : words)
            esc << QRegularExpression::escape(w);
        phraseRe.setPattern(esc.join(QStringLiteral("\\s+")));
        phraseRe.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
    }

    while (q.next()) {
        QString raw = q.value(3).toString();
        QString plain = raw;
        plain.replace(reTags, QStringLiteral(" "));
        plain.replace(QChar(0x00A0), QLatin1Char(' '));
        plain = plain.simplified();

        if (isPhrase) {
            // обязательна целая фраза (слова подряд)
            if (!phraseRe.match(plain).hasMatch()
                && !plain.contains(qNorm, Qt::CaseInsensitive)) {
                continue;
            }
        } else {
            bool ok = true;
            for (const QString &w : words) {
                if (!plain.contains(w, Qt::CaseInsensitive)) {
                    ok = false;
                    break;
                }
            }
            if (!ok)
                continue;
        }

        SearchHit h;
        h.book = q.value(0).toInt();
        h.chapter = q.value(1).toInt();
        h.verse = q.value(2).toInt();
        h.bookName = bookNameById(h.book);

        // сниппет вокруг фразы
        QString snip = plain;
        int pos = plain.indexOf(qNorm, 0, Qt::CaseInsensitive);
        if (pos < 0 && isPhrase) {
            auto m = phraseRe.match(plain);
            if (m.hasMatch())
                pos = m.capturedStart();
        }
        if (pos >= 0) {
            int from = qMax(0, pos - 40);
            int len = qMin(plain.size() - from, qNorm.size() + 80);
            snip = plain.mid(from, len);
            if (from > 0)
                snip.prepend(QStringLiteral("…"));
            if (from + len < plain.size())
                snip.append(QStringLiteral("…"));
        } else if (snip.length() > 120) {
            snip = snip.left(117) + QStringLiteral("...");
        }
        h.snippet = snip;
        hits.append(h);
        if (limit > 0 && hits.size() >= limit)
            break;
    }
    return hits;
}


QString Module::lookupVerseStrongs(int book, int chapter, int verse)
{
    static bool tried = false;
    static QSqlDatabase db;
    static QString conn = QStringLiteral("verse_strongs_conn");
    if (!tried) {
        tried = true;
        QStringList candidates;
        candidates << "/usr/share/bibleapp/verse_strongs.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/../share/bibleapp/verse_strongs.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/verse_strongs.sqlite";
        candidates << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/verse_strongs.sqlite";
        QString path;
        for (const QString &p : candidates) {
            if (QFile::exists(p)) { path = p; break; }
        }
        if (path.isEmpty() || !QSqlDatabase::isDriverAvailable("QSQLITE"))
            return {};
        if (QSqlDatabase::contains(conn))
            db = QSqlDatabase::database(conn);
        else {
            db = QSqlDatabase::addDatabase("QSQLITE", conn);
            db.setDatabaseName(path);
            db.setConnectOptions("QSQLITE_OPEN_READONLY");
            if (!db.open())
                return {};
        }
    }
    if (!db.isOpen())
        return {};
    QSqlQuery q(db);
    q.prepare("SELECT strongs FROM verse_strongs WHERE book=? AND chapter=? AND verse=?");
    q.addBindValue(book);
    q.addBindValue(chapter);
    q.addBindValue(verse);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return {};
}

static QSqlDatabase &strongsDb()
{
    static bool tried = false;
    static QSqlDatabase db;
    static QString conn = QStringLiteral("strongs_full_conn");
    if (!tried) {
        tried = true;
        QStringList candidates;
        const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        candidates << appData + "/strongs_full.sqlite";
        candidates << appData + "/modules/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/ModulariuM/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/StronexBible/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/bibleapp/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/ModulariuM/modules/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/StronexBible/modules/strongs_full.sqlite";
        candidates << QDir::homePath() + "/.local/share/bibleapp/modules/strongs_full.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/strongs_full.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/../share/bibleapp/strongs_full.sqlite";
        candidates << "/usr/share/bibleapp/strongs_full.sqlite";
        candidates << "/usr/share/bibleapp/greek_lexicon.sqlite";

        // Модули пользователя: ищем data.sqlite / *.SQLite3 с таблицей strongs
        QStringList modRoots;
        modRoots << appData + "/modules";
        modRoots << QDir::homePath() + "/.local/share/ModulariuM/modules";
        modRoots << QDir::homePath() + "/.local/share/StronexBible/modules";
        modRoots << QDir::homePath() + "/.local/share/bibleapp/modules";
        for (const QString &root : modRoots) {
            QDir dir(root);
            if (!dir.exists())
                continue;
            for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QString base = dir.absoluteFilePath(folder);
                const QString low = folder.toLower();
                const bool nameHint = low.contains(QLatin1String("strong"))
                    || low.contains(QString::fromUtf8("стронг"))
                    || low.contains(QLatin1String("lexicon"))
                    || low.contains(QString::fromUtf8("лексикон"));
                QStringList files;
                files << base + "/data.sqlite";
                files << base + "/module.sqlite";
                QDir bd(base);
                for (const QFileInfo &fi : bd.entryInfoList(
                         QStringList() << "*.sqlite" << "*.SQLite3" << "*.sqlite3",
                         QDir::Files)) {
                    files << fi.absoluteFilePath();
                }
                for (const QString &f : files) {
                    if (!QFile::exists(f))
                        continue;
                    // сначала файлы с «strong» в имени папки
                    if (nameHint)
                        candidates.prepend(f);
                    else
                        candidates << f;
                }
            }
        }

        QString path;
        for (const QString &p : candidates) {
            if (!QFile::exists(p) || !QSqlDatabase::isDriverAvailable("QSQLITE"))
                continue;
            // проверяем наличие таблицы strongs
            const QString probe = QStringLiteral("strongs_probe_%1")
                                      .arg(qHash(p));
            {
                QSqlDatabase tdb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), probe);
                tdb.setDatabaseName(p);
                tdb.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
                if (tdb.open()) {
                    QSqlQuery q(tdb);
                    if (q.exec(QStringLiteral(
                            "SELECT name FROM sqlite_master WHERE type='table' AND name='strongs' LIMIT 1"))
                        && q.next()) {
                        path = p;
                        tdb.close();
                        QSqlDatabase::removeDatabase(probe);
                        break;
                    }
                    tdb.close();
                }
                QSqlDatabase::removeDatabase(probe);
            }
        }
        if (path.isEmpty())
            return db;
        if (QSqlDatabase::contains(conn))
            db = QSqlDatabase::database(conn);
        else {
            db = QSqlDatabase::addDatabase("QSQLITE", conn);
            db.setDatabaseName(path);
            db.setConnectOptions("QSQLITE_OPEN_READONLY");
            db.open();
        }
    }
    return db;
}

static QString normalizeStrongNum(QString s)
{
    s = s.trimmed().toUpper();
    if (s.startsWith(QLatin1Char('G')) || s.startsWith(QLatin1Char('H'))) {
        QString digits = s.mid(1);
        while (digits.startsWith(QLatin1Char('0')) && digits.size() > 1)
            digits = digits.mid(1);
        return s.left(1) + digits;
    }
    return s;
}


QString Module::lookupStrongByWord(const QString &orig, const QString &gloss)
{
    QSqlDatabase &db = strongsDb();
    if (!db.isOpen())
        return {};

    const QString g = gloss.trimmed();
    const QString o = orig.trimmed();

    if (g.size() >= 2) {
        QString key = g.toLower();
        const int cut = key.indexOf(QRegularExpression(QStringLiteral("[\\s,;\\.]")));
        if (cut > 0)
            key = key.left(cut).trimmed();
        if (key.size() >= 2) {
            QSqlQuery q(db);
            // ищем слово в русской статье
            q.prepare(QStringLiteral(
                "SELECT num FROM strongs WHERE gloss_ru LIKE ? "
                "ORDER BY length(gloss_ru) ASC LIMIT 1"));
            q.addBindValue(QLatin1Char('%') + key + QLatin1Char('%'));
            if (q.exec() && q.next()) {
                const QString num = q.value(0).toString();
                if (!num.isEmpty())
                    return num;
            }
        }
    }

    if (o.size() >= 2) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT num FROM strongs WHERE lemma LIKE ? LIMIT 1"));
        q.addBindValue(QLatin1Char('%') + o + QLatin1Char('%'));
        if (q.exec() && q.next()) {
            const QString num = q.value(0).toString();
            if (!num.isEmpty())
                return num;
        }
        q.prepare(QStringLiteral(
            "SELECT num FROM strongs WHERE lower(lemma) LIKE ? LIMIT 1"));
        q.addBindValue(QLatin1Char('%') + o.toLower() + QLatin1Char('%'));
        if (q.exec() && q.next()) {
            const QString num = q.value(0).toString();
            if (!num.isEmpty())
                return num;
        }
    }

    return {};
}


static QString normalizeBookName(QString name)
{
    name = name.toLower().trimmed();
    name.replace(QString::fromUtf8(" (сноски)"), QString());
    name.replace(QString::fromUtf8(" сноски"), QString());
    name.replace(QStringLiteral(" (footnotes)"), QString());
    name.replace(QStringLiteral(" footnotes"), QString());
    name.replace(QString::fromUtf8(" (аппарат)"), QString());
    name.replace(QString::fromUtf8(" аппарат"), QString());
    name.replace(QStringLiteral(" (critical apparatus)"), QString());
    name.replace(QStringLiteral(" critical apparatus"), QString());
    return name.trimmed();
}

QString Module::lookupFootnote(const QString &bookName, int chapter, int verse, const QString &marker,
                               const QString &preferredModuleName)
{
    QString mk = marker.trimmed();
    if (mk.startsWith(QLatin1Char('[')) && mk.endsWith(QLatin1Char(']')))
        mk = mk.mid(1, mk.size() - 2).trimmed();
    if (mk.isEmpty() || bookName.isEmpty())
        return {};

    // Qt QUrl: note://5 → host 0.0.0.5 — последний октет
    if (mk.contains(QLatin1Char('.'))) {
        const QStringList ipParts = mk.split(QLatin1Char('.'));
        bool allNum = !ipParts.isEmpty();
        for (const QString &p : ipParts) {
            bool ok = false;
            p.toInt(&ok);
            if (!ok) { allNum = false; break; }
        }
        if (allNum)
            mk = ipParts.last();
    }
    if (mk.isEmpty())
        return {};

    int searchChapter = chapter;
    int searchVerse = verse;
    QString searchMk = mk;

    // Обработка маркеров с точками перенесена выше для корректного определения bookId
    if (mk.contains(QLatin1Char('.'))) {
        QStringList parts = mk.split(QLatin1Char('.'));
        if (parts.size() == 2) {
            // Формат: [стих.маркер] или [глава.маркер] - менее вероятно, но всё же
            searchVerse = parts.at(0).toInt();
            searchMk = parts.last();
        }
    }

    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QStringLiteral("/usr/share/bibleapp/modules");

    QStringList moduleDirs;
    for (const QString &root : roots) {
        QDir d(root);
        if (!d.exists())
            continue;
        const auto dirs = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : dirs)
            moduleDirs << d.absoluteFilePath(name);
    }

    // Сначала модуль, который открыт в окне — иначе сноски NRT путаются с «Радостной вестью»
    if (!preferredModuleName.isEmpty()) {
        const QString pref = preferredModuleName.trimmed().toLower();
        std::stable_sort(moduleDirs.begin(), moduleDirs.end(), [&](const QString &a, const QString &b) {
            auto score = [&](const QString &dir) {
                const QString base = QFileInfo(dir).fileName().toLower();
                const QString jsonPath = dir + QStringLiteral("/module.json");
                QString nm = base;
                QFile jf(jsonPath);
                if (jf.open(QIODevice::ReadOnly)) {
                    const QJsonDocument doc = QJsonDocument::fromJson(jf.readAll());
                    if (doc.isObject())
                        nm = doc.object().value(QStringLiteral("name")).toString().toLower();
                }
                if (nm == pref || base == pref)
                    return 0;
                if (nm.contains(pref) || pref.contains(nm) || base.contains(pref))
                    return 1;
                return 2;
            };
            return score(a) < score(b);
        });
    }

    for (const QString &dir : moduleDirs) {
        const QString jsonPath = dir + QStringLiteral("/module.json");
        if (!QFile::exists(jsonPath))
            continue;
        QFile jf(jsonPath);
        if (!jf.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(jf.readAll());
        jf.close();
        if (!doc.isObject())
            continue;
        const QString type = doc.object().value(QStringLiteral("type")).toString().toLower();
        const QString name = doc.object().value(QStringLiteral("name")).toString();
        const bool isFn =
            type.contains(QLatin1String("footnote"))
            || type.contains(QString::fromUtf8("сноск"))
            || type.contains(QLatin1String("apparatus"))
            || name.contains(QString::fromUtf8("сноск"), Qt::CaseInsensitive)
            || name.contains(QString::fromUtf8("аппарат"), Qt::CaseInsensitive)
            || name.contains(QString::fromUtf8("критическ"), Qt::CaseInsensitive);
        if (!isFn)
            continue;

        const QString dbPath = dir + QStringLiteral("/data.sqlite");
        if (!QFile::exists(dbPath))
            continue;

        const QString conn = QStringLiteral("fn_lookup_") + QUuid::createUuid().toString(QUuid::Id128);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
            db.setDatabaseName(dbPath);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            if (!db.open()) {
                QSqlDatabase::removeDatabase(conn);
                continue;
            }
            int bookId = 0;
            {
                QSqlQuery bq(db);
                if (bq.exec(QStringLiteral("SELECT id, full_name, short_name FROM books"))) {
                    QString normTarget = normalizeBookName(bookName);
                    while (bq.next()) {
                        QString fn = normalizeBookName(bq.value(1).toString());
                        QString sn = normalizeBookName(bq.value(2).toString());
                        if (fn == normTarget || sn == normTarget || fn.contains(normTarget) || normTarget.contains(fn)) {
                            bookId = bq.value(0).toInt();
                            break;
                        }
                    }
                }
            }

            // Если маркер содержит точки, он может переопределить bookId (абсолютный маркер)
            bool isAbsolute = false;
            if (mk.contains(QLatin1Char('.'))) {
                QStringList parts = mk.split(QLatin1Char('.'));
                if (parts.size() >= 3) {
                    if (parts.size() >= 4) {
                        bookId = parts.at(0).toInt();
                        searchChapter = parts.at(1).toInt();
                        searchVerse = parts.at(2).toInt();
                        searchMk = parts.last();
                        isAbsolute = true;
                    } else {
                        searchChapter = parts.at(0).toInt();
                        searchVerse = parts.at(1).toInt();
                        searchMk = parts.last();
                    }
                }
            }

            // Для относительных сносок книга должна быть найдена.
            // Для абсолютных (isAbsolute) допускается bookId = 0 (глобальные сноски).
            if (bookId <= 0 && !isAbsolute)
                continue;
            if (bookId < 0)
                continue;

            QSqlQuery q(db);
            // Сначала точный стих, затем вся глава (сноски MyBible часто на verse=0 или другом стихе)
            QString body;
            q.prepare(QStringLiteral(
                "SELECT text FROM verses WHERE book = ? AND chapter = ? AND verse = ? LIMIT 1"));
            q.addBindValue(bookId);
            q.addBindValue(searchChapter);
            q.addBindValue(searchVerse);
            if (q.exec() && q.next())
                body = q.value(0).toString();
            if (body.isEmpty()
                || (!body.contains(QStringLiteral("[%1]").arg(searchMk))
                    && !body.contains(QStringLiteral("data-marker='%1'").arg(searchMk))
                    && !body.contains(QStringLiteral("data-marker=\"%1\"").arg(searchMk)))) {
                q.prepare(QStringLiteral(
                    "SELECT text FROM verses WHERE book = ? AND chapter = ? ORDER BY verse"));
                q.addBindValue(bookId);
                q.addBindValue(searchChapter);
                QString acc;
                if (q.exec()) {
                    while (q.next()) {
                        const QString piece = q.value(0).toString();
                        if (piece.contains(QStringLiteral("[%1]").arg(searchMk))
                            || piece.contains(QStringLiteral("data-marker='%1'").arg(searchMk))
                            || piece.contains(QStringLiteral("data-marker=\"%1\"").arg(searchMk))) {
                            body = piece;
                            break;
                        }
                        acc += piece;
                        acc += QLatin1Char('\n');
                    }
                }
                if (body.isEmpty())
                    body = acc;
            }
            db.close();
            QSqlDatabase::removeDatabase(conn);

            if (body.isEmpty())
                continue;

            // Ищем блок с data-marker="mk" или заголовком [mk]
            {
                // Пробуем найти по полному маркеру, затем по сокращенному
                QStringList markersToTry = { mk, searchMk };
                for (const QString &currentMk : markersToTry) {
                    const QString pat = QStringLiteral(
                        "<div\\b[^>]*data-marker\\s*=\\s*[\"']%1[\"'][^>]*>([\\s\\S]*?)</div>")
                                             .arg(QRegularExpression::escape(currentMk));
                    QRegularExpression re(pat, QRegularExpression::CaseInsensitiveOption);
                    const auto m = re.match(body);
                    if (m.hasMatch()) {
                        QString html = m.captured(0);
                        return QString::fromUtf8(
                            "<div style='color:#3a2a14;line-height:1.45'>"
                            "<div style='font-size:12px;color:#6a5a40;margin-bottom:6px'>"
                            "Сноска <b>[%1]</b> · %2</div>%3</div>")
                            .arg(mk.toHtmlEscaped(), name.toHtmlEscaped(), html);
                    }
                }
            }
            // fallback: [mk] в тексте
            {
                // Пробуем найти [0.0.0.4], затем [4]
                QStringList needles = {
                    QStringLiteral("[%1]").arg(mk),
                    QStringLiteral("[%1]").arg(searchMk)
                };
                for (const QString &needle : needles) {
                    if (body.contains(needle)) {
                        // вернуть весь стих сносок (несколько статей через <hr/>)
                        QString html = body;
                        return QString::fromUtf8(
                            "<div style='color:#3a2a14;line-height:1.45'>"
                            "<div style='font-size:12px;color:#6a5a40;margin-bottom:6px'>"
                            "Сноска <b>[%1]</b> · %2</div>%3</div>")
                            .arg(mk.toHtmlEscaped(), name.toHtmlEscaped(), html);
                    }
                }
            }
            // если маркер один на стих или не размечен — показать весь текст стиха
            if (body.size() > 10) {
                return QString::fromUtf8(
                    "<div style='color:#3a2a14;line-height:1.45'>"
                    "<div style='font-size:12px;color:#6a5a40;margin-bottom:6px'>"
                    "Сноска <b>[%1]</b> · %2</div>%3</div>")
                    .arg(mk.toHtmlEscaped(), name.toHtmlEscaped(), body);
            }
        }
    }
    // Сноски внутри библейского модуля (NRT и т.п.)
    for (const QString &dir : moduleDirs) {
        const QString jsonPath = dir + QStringLiteral("/module.json");
        if (!QFile::exists(jsonPath))
            continue;
        QFile jf(jsonPath);
        if (!jf.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(jf.readAll());
        jf.close();
        if (!doc.isObject())
            continue;
        const QString type = doc.object().value(QStringLiteral("type")).toString().toLower();
        const QString name = doc.object().value(QStringLiteral("name")).toString();
        if (type.contains(QLatin1String("footnote"))
            || type.contains(QString::fromUtf8("сноск"))
            || type.contains(QLatin1String("apparatus")))
            continue;
        // Только открытый модуль — не подставлять сноски из другого перевода
        if (!preferredModuleName.isEmpty()) {
            const QString pref = preferredModuleName.trimmed().toLower();
            const QString base = QFileInfo(dir).fileName().toLower();
            const QString nm = name.toLower();
            if (nm != pref && base != pref
                && !nm.contains(pref) && !pref.contains(nm)
                && !base.contains(pref))
                continue;
        }
        const QString dbPath = dir + QStringLiteral("/data.sqlite");
        if (!QFile::exists(dbPath))
            continue;
        const QString conn = QStringLiteral("fn_bibl_") + QUuid::createUuid().toString(QUuid::Id128);
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
        db.setDatabaseName(dbPath);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (!db.open()) {
            QSqlDatabase::removeDatabase(conn);
            continue;
        }
        int bookId = 0;
        {
            QSqlQuery bq(db);
            if (bq.exec(QStringLiteral("SELECT id, full_name, short_name FROM books"))) {
                const QString normTarget = normalizeBookName(bookName);
                while (bq.next()) {
                    const QString fn = normalizeBookName(bq.value(1).toString());
                    const QString sn = normalizeBookName(bq.value(2).toString());
                    if (fn == normTarget || sn == normTarget
                        || fn.contains(normTarget) || normTarget.contains(fn)) {
                        bookId = bq.value(0).toInt();
                        break;
                    }
                }
            }
        }
        if (bookId <= 0) {
            db.close();
            QSqlDatabase::removeDatabase(conn);
            continue;
        }
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT text FROM verses WHERE book = ? AND chapter = ? ORDER BY verse"));
        q.addBindValue(bookId);
        q.addBindValue(searchChapter);
        QString found;
        const QString needle = QStringLiteral("[%1]").arg(searchMk);
        if (q.exec()) {
            while (q.next()) {
                const QString body = q.value(0).toString();
                const int pos = body.indexOf(needle);
                if (pos < 0)
                    continue;
                int from = pos + needle.size();
                int to = body.size();
                // следующий маркер [N]
                for (int j = from; j + 2 < body.size(); ++j) {
                    if (body.at(j) == QLatin1Char('[') && body.at(j + 1).isDigit()) {
                        int k = j + 1;
                        while (k < body.size() && body.at(k).isDigit())
                            ++k;
                        if (k < body.size() && body.at(k) == QLatin1Char(']')) {
                            to = j;
                            break;
                        }
                    }
                }
                QString snippet = body.mid(from, to - from);
                snippet.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
                snippet = snippet.simplified();
                if (snippet.size() > 2) {
                    found = QStringLiteral("<b>%1</b> %2")
                                .arg(needle.toHtmlEscaped(), snippet.toHtmlEscaped());
                    break;
                }
            }
        }
        db.close();
        QSqlDatabase::removeDatabase(conn);
        if (!found.isEmpty()) {
            return QString::fromUtf8(
                "<div style='color:#3a2a14;line-height:1.45'>"
                "<div style='font-size:12px;color:#6a5a40;margin-bottom:6px'>"
                "Сноска <b>[%1]</b> · %2</div>%3</div>")
                .arg(searchMk.toHtmlEscaped(), name.toHtmlEscaped(), found);
        }
    }

    return QString::fromUtf8(
        "<i>Сноска [%1] не найдена.</i><br/>"
        "<span style='color:#666;font-size:12px'>"
        "Текст сноски не найден в модуле.</span>")
        .arg(searchMk.toHtmlEscaped());
}

static QString dictionaryGlossFromModules(const QString &strongNum);

QString Module::lookupStrongGloss(const QString &strongNum)
{
    QString full = normalizeStrongNum(strongNum);
    QSqlDatabase &db = strongsDb();
    if (db.isOpen()) {
    QSqlQuery q(db);
    q.prepare("SELECT gloss_ru, gloss_en FROM strongs WHERE num = ? LIMIT 1");
    q.addBindValue(full);
    if (q.exec() && q.next()) {
        QString ru = q.value(0).toString().trimmed();
        if (!ru.isEmpty()) {
            // убрать первую строку-лемму без кириллицы
            QStringList lines = ru.split(QChar('\n'), Qt::SkipEmptyParts);
            if (!lines.isEmpty()) {
                bool hasCyr = false;
                for (QChar ch : lines.first()) {
                    const uint u = ch.unicode();
                    if ((u >= 0x0400 && u <= 0x04FF) || ch == QChar(0x0451) || ch == QChar(0x0401)) {
                        hasCyr = true;
                        break;
                    }
                }
                if (!hasCyr && lines.size() > 1)
                    lines = lines.mid(1);
            }
            QString body = lines.join(QStringLiteral(" ")).simplified();
            // короткая глосса — до первой точки с запятой или 120 символов
            int cut = body.indexOf(QLatin1Char(';'));
            if (cut > 8 && cut < 120)
                body = body.left(cut).trimmed();
            else if (body.size() > 120)
                body = body.left(117) + QStringLiteral("...");
            if (!body.isEmpty())
                return body;
        }
        return q.value(1).toString();
    }
    // fallback старый greek_lexicon
    q.prepare("SELECT gloss FROM greek WHERE strongs = ? LIMIT 1");
    q.addBindValue(full);
    if (q.exec() && q.next())
        return q.value(0).toString();
    if (full.startsWith(QLatin1Char('G')) || full.startsWith(QLatin1Char('H'))) {
        q.prepare("SELECT gloss FROM greek WHERE strongs = ? LIMIT 1");
        q.addBindValue(full.mid(1));
        if (q.exec() && q.next())
            return q.value(0).toString();
    }
    }
    // Пользовательские словари (MyBible / конвертированные)
    return dictionaryGlossFromModules(full);
}

// ───────────────────────── Словари MyBible / Стронга ─────────────────────────

struct DictionaryModuleCandidate {
    QString path;
    QString name;
    QString type;
    int rank = 0;
};

static int dictionaryRankForName(const QString &name)
{
    const QString n = name.toLower();
    if (n.contains(QString::fromUtf8("журом")))
        return 0;
    if (n.contains(QString::fromUtf8("дворец")) || n.contains(QString::fromUtf8("полный")))
        return 1;
    if (n.contains(QLatin1String("lexicon")) || n.contains(QString::fromUtf8("лексикон")))
        return 2;
    if (n.contains(QString::fromUtf8("симфон")) || n.contains(QLatin1String("concord")))
        return 3;
    if (n.contains(QLatin1String("strong")) || n.contains(QString::fromUtf8("стронг")))
        return 4;
    return 5;
}

static QStringList dictionaryModuleRoots()
{
    QStringList roots;
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    roots << appData + QStringLiteral("/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/StronexBible/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/StronexBible/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots.removeDuplicates();
    return roots;
}

static QVector<DictionaryModuleCandidate> dictionaryModuleCandidates()
{
    QVector<DictionaryModuleCandidate> out;
    for (const QString &root : dictionaryModuleRoots()) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        const QStringList folders = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &folder : folders) {
            const QString path = dir.absoluteFilePath(folder);
            QFile mf(path + QStringLiteral("/module.json"));
            if (!mf.exists() || !mf.open(QIODevice::ReadOnly))
                continue;
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll(), &err);
            mf.close();
            if (err.error != QJsonParseError::NoError || !doc.isObject())
                continue;
            const QJsonObject obj = doc.object();
            const QString name = obj.value(QStringLiteral("name")).toString();
            const QString type = obj.value(QStringLiteral("type")).toString().toLower();
            const bool dictLike =
                type.contains(QLatin1String("dict"))
                || type.contains(QLatin1String("strong"))
                || type.contains(QLatin1String("lexicon"))
                || type.contains(QString::fromUtf8("слов"))
                || type.contains(QLatin1String("concord"))
                || type.contains(QString::fromUtf8("симфон"))
                || name.contains(QString::fromUtf8("стронг"), Qt::CaseInsensitive)
                || name.contains(QString::fromUtf8("лексикон"), Qt::CaseInsensitive)
                || name.contains(QString::fromUtf8("дворец"), Qt::CaseInsensitive)
                || name.contains(QString::fromUtf8("журом"), Qt::CaseInsensitive)
                || name.contains(QString::fromUtf8("симфон"), Qt::CaseInsensitive);
            if (!dictLike)
                continue;
            if (!QFile::exists(path + QStringLiteral("/data.sqlite")))
                continue;
            DictionaryModuleCandidate c;
            c.path = path;
            c.name = name;
            c.type = type;
            c.rank = dictionaryRankForName(name);
            out.append(c);
        }
    }
    std::sort(out.begin(), out.end(), [](const DictionaryModuleCandidate &a,
                                         const DictionaryModuleCandidate &b) {
        if (a.rank != b.rank)
            return a.rank < b.rank;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return out;
}

static QStringList dictionaryTopicVariants(const QString &rawIn)
{
    QString raw = rawIn.trimmed();
    raw = QUrl::fromPercentEncoding(raw.toUtf8()).trimmed();
    if (raw.startsWith(QLatin1String("S:"), Qt::CaseInsensitive)
        || raw.startsWith(QLatin1String("s:"), Qt::CaseInsensitive))
        raw = raw.mid(2).trimmed();
    if (raw.startsWith(QLatin1String("dict:"), Qt::CaseInsensitive))
        raw = raw.mid(5).trimmed();
    while (raw.size() >= 2
           && ((raw.startsWith(QLatin1Char('"')) && raw.endsWith(QLatin1Char('"')))
               || (raw.startsWith(QLatin1Char('\'')) && raw.endsWith(QLatin1Char('\'')))))
        raw = raw.mid(1, raw.size() - 2).trimmed();

    QStringList variants;
    if (raw.isEmpty())
        return variants;

    auto addStrong = [&](const QString &prefix, const QString &num) {
        QString digits = num;
        while (digits.startsWith(QLatin1Char('0')) && digits.size() > 1)
            digits = digits.mid(1);
        if (!digits.isEmpty())
            variants << prefix + digits;
    };

    bool onlyDigits = true;
    for (QChar c : raw) {
        if (!c.isDigit()) {
            onlyDigits = false;
            break;
        }
    }

    const QString upper = raw.toUpper();
    if (onlyDigits) {
        addStrong(QStringLiteral("G"), raw);
        addStrong(QStringLiteral("H"), raw);
        variants << raw;
    } else if (upper.startsWith(QLatin1Char('G')) || upper.startsWith(QLatin1Char('H'))) {
        const QString letter = upper.left(1);
        QString rest = upper.mid(1).trimmed();
        if (rest.startsWith(QLatin1Char(' ')))
            rest = rest.mid(1).trimmed();
        QString digits;
        int i = 0;
        while (i < rest.size() && rest.at(i).isDigit()) {
            digits += rest.at(i);
            ++i;
        }
        if (!digits.isEmpty()) {
            addStrong(letter, digits);
            const QString suffix = rest.mid(i).trimmed();
            if (!suffix.isEmpty())
                variants << letter + digits + suffix;
        } else {
            variants << raw << upper;
        }
    } else {
        variants << raw << upper;
        // Греческие/еврейские формы: без диакритики (СимфГрч и др.)
        {
            const QString nfd = raw.normalized(QString::NormalizationForm_D);
            QString stripped;
            for (QChar ch : nfd) {
                if (ch.category() == QChar::Mark_NonSpacing
                    || ch.category() == QChar::Mark_SpacingCombining)
                    continue;
                if (ch == QChar(0x03C2))
                    ch = QChar(0x03C3);
                stripped.append(ch);
            }
            stripped = stripped.simplified();
            if (!stripped.isEmpty()) {
                variants << stripped;
                variants << stripped.toLower();
                variants << stripped.toUpper();
            }
        }
    }

    // «G 1247», «G1247a», «H0430»
    variants << raw.simplified() << raw.toLower();
    variants.removeDuplicates();
    return variants;
}

static QString dictionaryPlainText(QString html)
{
    static const QRegularExpression reTags(QStringLiteral("<[^>]+>"));
    html.replace(reTags, QStringLiteral(" "));
    const QString amp = QStringLiteral("&");
    html.replace(amp + QStringLiteral("nbsp;"), QStringLiteral(" "));
    html.replace(amp + QStringLiteral("amp;"), amp);
    html.replace(amp + QStringLiteral("lt;"), QStringLiteral("<"));
    html.replace(amp + QStringLiteral("gt;"), QStringLiteral(">"));
    html.replace(amp + QStringLiteral("quot;"), QStringLiteral("\""));
    html.replace(QRegularExpression(QStringLiteral("&#(\\d+);")), QStringLiteral(" "));
    html = html.simplified();
    return html;
}

/** Нормализация словоформы: без диакритики, нижний регистр, σ вместо ς. */
static QString dictionaryFormNorm(const QString &in)
{
    const QString nfd = in.normalized(QString::NormalizationForm_D);
    QString out;
    for (QChar ch : nfd) {
        if (ch.category() == QChar::Mark_NonSpacing
            || ch.category() == QChar::Mark_SpacingCombining)
            continue;
        if (ch == QChar(0x03C2))
            ch = QChar(0x03C3);
        out.append(ch.toLower());
    }
    return out.simplified();
}

static QString dictionaryGlossFromModules(const QString &strongNum)
{
    static QHash<QString, QString> cache;
    const QString key = strongNum.trimmed().toUpper();
    if (cache.contains(key))
        return cache.value(key);

    const QStringList variants = dictionaryTopicVariants(key);
    const QVector<DictionaryModuleCandidate> candidates = dictionaryModuleCandidates();
    for (const DictionaryModuleCandidate &cand : candidates) {
        const QString dbPath = cand.path + QStringLiteral("/data.sqlite");
        const QString conn = QStringLiteral("dict_gloss_%1").arg(qHash(dbPath + key));
        QString gloss;
        {
            if (QSqlDatabase::contains(conn))
                QSqlDatabase::removeDatabase(conn);
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
            db.setDatabaseName(dbPath);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            if (db.open()) {
                QSqlQuery q(db);
                for (const QString &var : variants) {
                    q.prepare(QStringLiteral(
                        "SELECT short_definition, definition FROM dictionary "
                        "WHERE topic = ? COLLATE NOCASE LIMIT 1"));
                    q.addBindValue(var);
                    if (!q.exec() || !q.next())
                        continue;
                    QString shortDef = q.value(0).toString().trimmed();
                    QString def = q.value(1).toString();
                    QString text = dictionaryPlainText(shortDef.isEmpty() ? def : shortDef);
                    if (text.isEmpty())
                        continue;
                    // Отбросить ведущую лемму без кириллицы
                    int firstCyr = -1;
                    for (int i = 0; i < text.size(); ++i) {
                        const uint u = text.at(i).unicode();
                        if ((u >= 0x0400 && u <= 0x04FF) || u == 0x0451 || u == 0x0401) {
                            firstCyr = i;
                            break;
                        }
                    }
                    if (firstCyr > 0)
                        text = text.mid(firstCyr).trimmed();
                    int cut = text.indexOf(QRegularExpression(QStringLiteral("[;\\.]")));
                    if (cut > 6 && cut < 160)
                        text = text.left(cut).trimmed();
                    else if (text.size() > 160)
                        text = text.left(157) + QStringLiteral("...");
                    gloss = text;
                    break;
                }
            }
            db.close();
        }
        QSqlDatabase::removeDatabase(conn);
        if (!gloss.isEmpty()) {
            cache.insert(key, gloss);
            return gloss;
        }
    }
    cache.insert(key, QString());
    return {};
}

static QString dictionaryCognatesHtml(QSqlDatabase &db, const QString &topic)
{
    QString groupId;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT group_id FROM cognate_strong_numbers WHERE strong_number = ? COLLATE NOCASE LIMIT 1"));
        q.addBindValue(topic);
        if (q.exec() && q.next())
            groupId = q.value(0).toString();
    }
    if (groupId.isEmpty())
        return {};

    QStringList links;
    {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "SELECT strong_number FROM cognate_strong_numbers WHERE group_id = ? "
            "ORDER BY strong_number"));
        q.addBindValue(groupId);
        if (q.exec()) {
            while (q.next()) {
                const QString num = q.value(0).toString().trimmed();
                if (num.isEmpty() || num.compare(topic, Qt::CaseInsensitive) == 0)
                    continue;
                links << QStringLiteral("<a href=\"s:%1\">%2</a>")
                             .arg(QString::fromLatin1(QUrl::toPercentEncoding(num)),
                                  num.toHtmlEscaped());
            }
        }
    }
    if (links.isEmpty())
        return {};

    QString prefix = QString::fromUtf8("Однокоренные:");
    {
        QSqlQuery q(db);
        if (q.exec(QStringLiteral(
                "SELECT value FROM info WHERE name = 'cognate_strong_numbers_info' LIMIT 1"))
            && q.next()) {
            QString tpl = q.value(0).toString();
            if (!tpl.trimmed().isEmpty()) {
                tpl.replace(QStringLiteral("%s"), links.join(QStringLiteral(", ")));
                tpl = sanitizeDictionaryHtml(tpl);
                return QStringLiteral("<div style=\"margin-top:10px; padding-top:8px; "
                                      "border-top:1px solid #e0d0b0; font-size:13px;\">%1</div>")
                    .arg(tpl);
            }
        }
    }
    return QStringLiteral("<div style=\"margin-top:10px; padding-top:8px; "
                          "border-top:1px solid #e0d0b0; font-size:13px;\">"
                          "<b>%1</b> %2</div>")
        .arg(prefix, links.join(QStringLiteral(", ")));
}

QString Module::lookupInDictionaries(const QString &topicIn)
{
    const QStringList variants = dictionaryTopicVariants(topicIn);
    if (variants.isEmpty())
        return {};

    // Показываем статьи из ВСЕХ установленных словарей/лексиконов,
    // которые содержат эту тему, а не только из первого найденного.
    QString combined;
    const QVector<DictionaryModuleCandidate> candidates = dictionaryModuleCandidates();
    for (const DictionaryModuleCandidate &cand : candidates) {
        const QString dbPath = cand.path + QStringLiteral("/data.sqlite");
        const QString conn = QStringLiteral("dict_lookup_%1")
                                 .arg(qHash(dbPath + variants.first()));
        QString result;
        {
            if (QSqlDatabase::contains(conn))
                QSqlDatabase::removeDatabase(conn);
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
            db.setDatabaseName(dbPath);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            if (db.open()) {
                const QStringList tables = db.tables();
                const bool hasDictionary = tables.contains(QStringLiteral("dictionary"), Qt::CaseInsensitive);
                const bool hasStrongs = tables.contains(QStringLiteral("strongs"), Qt::CaseInsensitive);

                auto makeHeader = [&](const QString &topic) {
                    QString h = QStringLiteral(
                        "<div style=\"margin-bottom:8px;\">"
                        "<span style=\"font-size:16px;font-weight:700;color:#6b2c0d;\">%1</span>")
                                    .arg(topic.toHtmlEscaped());
                    if (!cand.name.isEmpty())
                        h += QStringLiteral(" <span style=\"color:#8a7a68;font-size:12px;\">· %1</span>")
                                 .arg(cand.name.toHtmlEscaped());
                    h += QStringLiteral("</div>");
                    return h;
                };

                if (hasDictionary) {
                    auto loadArticle = [&](const QString &topic) -> QString {
                        QString raw;
                        QString shortDef;
                        QString lexeme;
                        QString translit;
                        QString pron;
                        {
                            QSqlQuery q(db);
                            q.prepare(QStringLiteral(
                                "SELECT definition, short_definition, lexeme, transliteration, pronunciation "
                                "FROM dictionary WHERE topic = ? COLLATE NOCASE LIMIT 1"));
                            q.addBindValue(topic);
                            if (q.exec() && q.next()) {
                                raw = q.value(0).toString();
                                shortDef = q.value(1).toString();
                                lexeme = q.value(2).toString();
                                translit = q.value(3).toString();
                                pron = q.value(4).toString();
                            } else {
                                // Старый формат без лексических полей
                                QSqlQuery q2(db);
                                q2.prepare(QStringLiteral(
                                    "SELECT definition, short_definition FROM dictionary "
                                    "WHERE topic = ? COLLATE NOCASE LIMIT 1"));
                                q2.addBindValue(topic);
                                if (!q2.exec() || !q2.next())
                                    return {};
                                raw = q2.value(0).toString();
                                shortDef = q2.value(1).toString();
                            }
                        }
                        QString html = sanitizeDictionaryHtml(raw);
                        if (html.isEmpty()) {
                            const QString sd = shortDef.trimmed();
                            if (!sd.isEmpty())
                                html = sd.toHtmlEscaped();
                        }
                        if (html.isEmpty())
                            return {};
                        QString out = makeHeader(topic);
                        // Лексема, транслитерация, произношение — как задумано в MyBible
                        QStringList extra;
                        if (!lexeme.isEmpty())
                            extra << QStringLiteral("<span style=\"font-size:15px;color:#1565c0;\">%1</span>")
                                         .arg(lexeme.toHtmlEscaped());
                        if (!translit.isEmpty())
                            extra << QStringLiteral("<i>%1</i>").arg(translit.toHtmlEscaped());
                        if (!pron.isEmpty())
                            extra << QStringLiteral("[%1]").arg(pron.toHtmlEscaped());
                        if (!extra.isEmpty())
                            out += QStringLiteral("<div style=\"margin:-4px 0 8px 0;color:#6a5a40;\">%1</div>")
                                       .arg(extra.join(QStringLiteral(" · ")));
                        out += QStringLiteral("<div style=\"line-height:1.5;\">%1</div>").arg(html);
                        out += dictionaryCognatesHtml(db, topic);
                        return out;
                    };

                    // 1) точное совпадение темы
                    for (const QString &var : variants) {
                        QSqlQuery q(db);
                        q.prepare(QStringLiteral(
                            "SELECT topic FROM dictionary WHERE topic = ? COLLATE NOCASE LIMIT 1"));
                        q.addBindValue(var);
                        if (!q.exec() || !q.next())
                            continue;
                        result = loadArticle(q.value(0).toString());
                        if (!result.isEmpty())
                            break;
                    }

                    // 2) ссылка вида S:<слово> — ищем статью, где эта форма упоминается
                    if (result.isEmpty()) {
                        QString lemma = topicIn.trimmed();
                        lemma = QUrl::fromPercentEncoding(lemma.toUtf8()).trimmed();
                        if (lemma.startsWith(QLatin1String("S:"), Qt::CaseInsensitive))
                            lemma = lemma.mid(2).trimmed();
                        if (!lemma.isEmpty()) {
                            QString foundTopic;
                            const bool hasForms = tables.contains(
                                QStringLiteral("dictionary_forms"), Qt::CaseInsensitive);
                            if (hasForms) {
                                for (const QString &var : variants) {
                                    QSqlQuery q(db);
                                    q.prepare(QStringLiteral(
                                        "SELECT topic FROM dictionary_forms "
                                        "WHERE form = ? COLLATE NOCASE LIMIT 1"));
                                    q.addBindValue(var);
                                    if (q.exec() && q.next()) {
                                        foundTopic = q.value(0).toString();
                                        break;
                                    }
                                }
                                if (foundTopic.isEmpty()) {
                                    QSqlQuery q(db);
                                    q.prepare(QStringLiteral(
                                        "SELECT topic FROM dictionary_forms "
                                        "WHERE form_norm = ? LIMIT 1"));
                                    q.addBindValue(dictionaryFormNorm(lemma));
                                    if (q.exec() && q.next())
                                        foundTopic = q.value(0).toString();
                                }
                            }
                            if (foundTopic.isEmpty()) {
                                const QStringList patterns = {
                                    QStringLiteral("%S:") + lemma + QStringLiteral("%"),
                                    QStringLiteral("%S:") + QString::fromLatin1(QUrl::toPercentEncoding(lemma)) + QStringLiteral("%")
                                };
                                for (const QString &pat : patterns) {
                                    QSqlQuery q(db);
                                    q.prepare(QStringLiteral(
                                        "SELECT topic FROM dictionary "
                                        "WHERE raw_definition LIKE ? LIMIT 1"));
                                    q.addBindValue(pat);
                                    if (q.exec() && q.next()) {
                                        foundTopic = q.value(0).toString();
                                        break;
                                    }
                                }
                            }
                            if (!foundTopic.isEmpty())
                                result = loadArticle(foundTopic);
                        }
                    }
                }

                if (result.isEmpty() && hasStrongs) {
                    for (const QString &var : variants) {
                        QSqlQuery q(db);
                        q.prepare(QStringLiteral(
                            "SELECT num, lemma, gloss_ru, gloss_en, def_en FROM strongs "
                            "WHERE num = ? COLLATE NOCASE LIMIT 1"));
                        q.addBindValue(var);
                        if (!q.exec() || !q.next())
                            continue;
                        const QString num = q.value(0).toString();
                        const QString lemma = q.value(1).toString();
                        const QString ru = q.value(2).toString().trimmed();
                        const QString en = q.value(3).toString().trimmed();
                        result = makeHeader(num);
                        result += QStringLiteral("<div style=\"line-height:1.5;\">");
                        if (!lemma.isEmpty())
                            result += QStringLiteral("<div style=\"font-size:16px;color:#1565c0;\">%1</div>")
                                          .arg(lemma.toHtmlEscaped());
                        const QString body = !ru.isEmpty() ? ru : en;
                        if (!body.isEmpty())
                            result += QStringLiteral("<div>%1</div>")
                                          .arg(body.toHtmlEscaped().replace(QStringLiteral("\n"),
                                                                            QStringLiteral("<br>")));
                        result += QStringLiteral("</div>");
                        break;
                    }
                }

                // 3) старый формат: статья в verses, тема в начале жирным
                if (result.isEmpty() && !hasDictionary) {
                    for (const QString &var : variants) {
                        QSqlQuery q(db);
                        q.prepare(QStringLiteral(
                            "SELECT text FROM verses WHERE text LIKE ? ESCAPE '\\' LIMIT 5"));
                        q.addBindValue(QStringLiteral("%") + var + QStringLiteral("%"));
                        if (!q.exec())
                            continue;
                        while (q.next()) {
                            const QString text = q.value(0).toString();
                            const int idx = text.indexOf(var, 0, Qt::CaseInsensitive);
                            if (idx < 0)
                                continue;
                            if (idx > 0) {
                                const QChar prev = text.at(idx - 1);
                                if (prev.isLetterOrNumber())
                                    continue;
                            }
                            const int after = idx + var.size();
                            if (after < text.size() && text.at(after).isDigit())
                                continue;
                            if (idx > 120 && !text.left(idx).contains(QLatin1String("<b")))
                                continue;
                            result = makeHeader(var);
                            result += QStringLiteral("<div style=\"line-height:1.5;\">%1</div>")
                                          .arg(sanitizeDictionaryHtml(text));
                            break;
                        }
                        if (!result.isEmpty())
                            break;
                    }
                }
            }
            db.close();
        }
        QSqlDatabase::removeDatabase(conn);
        if (!result.isEmpty()) {
            if (!combined.isEmpty())
                combined += QStringLiteral(
                    "<div style=\"margin:14px 0;border-top:1px dashed #c4b090;\"></div>");
            combined += result;
        }
    }
    return combined;
}

/** Поиск греческого слова / номера Стронга в установленных комментариях и ключах
 *  (например, лингвистический и экзегетический ключ к греческому НЗ). */
QString Module::lookupInCommentaries(const QString &word, const QString &strongNum)
{
    QStringList patterns;
    const QString strongNorm = normalizeStrongNum(strongNum);
    if (!strongNorm.isEmpty()) {
        for (const QString &v : dictionaryTopicVariants(strongNorm))
            patterns << QStringLiteral("%S:") + v + QStringLiteral("%");
    }
    const QString w = word.trimmed();
    if (!w.isEmpty()) {
        QStringList wordVars;
        wordVars << w << w.toLower() << w.toUpper();
        const QString stripped = dictionaryFormNorm(w);
        if (!stripped.isEmpty()) {
            wordVars << stripped;
            // без конечной сигмы
            QString noFinalSigma = stripped;
            noFinalSigma.replace(QChar(0x03C2), QChar(0x03C3));
            wordVars << noFinalSigma;
        }
        wordVars.removeDuplicates();
        for (const QString &v : wordVars) {
            if (v.size() < 2)
                continue;
            patterns << QStringLiteral("%") + v + QStringLiteral("%");
        }
    }
    patterns.removeDuplicates();
    if (patterns.isEmpty())
        return {};

    QString combined;
    int total = 0;
    QSet<QString> seenModules;
    for (const QString &root : dictionaryModuleRoots()) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (total >= 20)
                break;
            const QString path = dir.absoluteFilePath(folder);
            QFile mf(path + QStringLiteral("/module.json"));
            if (!mf.exists() || !mf.open(QIODevice::ReadOnly))
                continue;
            const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll());
            mf.close();
            if (!doc.isObject())
                continue;
            const QJsonObject obj = doc.object();
            const QString name = obj.value(QStringLiteral("name")).toString();
            const QString type = obj.value(QStringLiteral("type")).toString().toLower();
            const bool commentaryLike =
                type.contains(QLatin1String("comment"))
                || type.contains(QLatin1String("exposit"))
                || type.contains(QLatin1String("notes"))
                || type.contains(QLatin1String("footnote"))
                || type.contains(QString::fromUtf8("коммент"))
                || type.contains(QString::fromUtf8("толкован"))
                || type.contains(QString::fromUtf8("сноск"));
            if (!commentaryLike)
                continue;
            if (seenModules.contains(name))
                continue;
            const QString dbPath = path + QStringLiteral("/data.sqlite");
            if (!QFile::exists(dbPath))
                continue;

            const QString conn = QStringLiteral("comm_lookup_%1").arg(qHash(dbPath));
            QString section;
            {
                if (QSqlDatabase::contains(conn))
                    QSqlDatabase::removeDatabase(conn);
                QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
                db.setDatabaseName(dbPath);
                db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
                if (db.open() && db.tables().contains(QStringLiteral("verses"), Qt::CaseInsensitive)) {
                    QHash<int, QString> bookNames;
                    {
                        QSqlQuery bq(db);
                        if (bq.exec(QStringLiteral("SELECT id, full_name FROM books"))) {
                            while (bq.next())
                                bookNames.insert(bq.value(0).toInt(), bq.value(1).toString());
                        }
                    }

                    QStringList where;
                    for (const QString &pat : patterns)
                        where << QStringLiteral("text LIKE ? ESCAPE '\\'");
                    QSqlQuery q(db);
                    q.prepare(QStringLiteral(
                                  "SELECT book, chapter, verse, text FROM verses WHERE %1 "
                                  "ORDER BY book, chapter, verse LIMIT 40")
                                  .arg(where.join(QStringLiteral(" OR "))));
                    for (const QString &pat : patterns)
                        q.addBindValue(pat);
                    if (q.exec()) {
                        while (q.next() && total < 20) {
                            const int b = q.value(0).toInt();
                            const int c = q.value(1).toInt();
                            const int v = q.value(2).toInt();
                            QString text = q.value(3).toString();
                            if (text.trimmed().isEmpty())
                                continue;
                            text = sanitizeDictionaryHtml(text);
                            if (text.isEmpty())
                                continue;
                            const QString bookName = bookNames.value(
                                b, QString::fromUtf8("Книга %1").arg(b));
                            const QString ref = c > 0
                                ? QStringLiteral("%1 %2:%3").arg(bookName).arg(c).arg(v)
                                : bookName;
                            section += QStringLiteral(
                                "<div style=\"margin:10px 0 12px 0;padding-bottom:8px;"
                                "border-bottom:1px solid #e8dcc8;\">"
                                "<div style=\"font-weight:700;color:#5a3a14;margin-bottom:3px;\">%1"
                                "<span style=\"font-weight:400;color:#8a7a68;font-size:12px;\">"
                                " · %2</span></div>"
                                "<div style=\"line-height:1.45;color:#1a120a;\">%3</div></div>")
                                .arg(ref.toHtmlEscaped(), name.toHtmlEscaped(), text);
                            ++total;
                        }
                    }
                }
                db.close();
            }
            QSqlDatabase::removeDatabase(conn);
            if (!section.isEmpty()) {
                if (!combined.isEmpty())
                    combined += QStringLiteral(
                        "<div style=\"margin:14px 0;border-top:1px dashed #c4b090;\"></div>");
                combined += QStringLiteral(
                    "<div style=\"font-weight:700;color:#6b2c0d;font-size:15px;margin:4px 0 2px 0;\">"
                    "Комментарии и ключи</div>") + section;
            }
        }
    }
    return combined;
}

QString Module::lookupStrongArticle(const QString &strongNum)
{
    QString full = normalizeStrongNum(strongNum);
    if (full.isEmpty())
        return {};

    // Сначала — установленные пользователем словари/лексиконы
    {
        const QString fromModules = lookupInDictionaries(full);
        if (!fromModules.isEmpty())
            return fromModules;
    }

    auto hasCyrillic = [](const QString &s) {
        for (QChar ch : s) {
            const uint u = ch.unicode();
            if ((u >= 0x0400 && u <= 0x04FF) || ch == QChar(0x0451) || ch == QChar(0x0401))
                return true;
        }
        return false;
    };

    auto formatFromStrongsTable = [&](QSqlQuery &q) -> QString {
        QString num = q.value(0).toString();
        QString lemma = q.value(1).toString();
        QString en = q.value(2).toString();
        QString ru = q.value(3).toString();
        QString lemmaRu;
        QString bodyRu = ru.trimmed();
        if (!bodyRu.isEmpty()) {
            const QStringList lines = bodyRu.split(QChar('\n'), Qt::SkipEmptyParts);
            if (!lines.isEmpty()) {
                const QString first = lines.first().trimmed();
                bool firstIsLemma = false;
                for (QChar ch : first) {
                    const uint u = ch.unicode();
                    if ((u >= 0x0370 && u <= 0x03FF) || (u >= 0x1F00 && u <= 0x1FFF)
                        || (u >= 0x0590 && u <= 0x05FF)) {
                        firstIsLemma = true;
                        break;
                    }
                }
                if (firstIsLemma && !hasCyrillic(first)) {
                    lemmaRu = first;
                    bodyRu = QStringList(lines.mid(1)).join(QStringLiteral("\n")).trimmed();
                }
            }
        }
        QString html;
        html += QString::fromUtf8("<div style='line-height:1.45'>");
        html += QString::fromUtf8("<div style='margin-bottom:6px;'>"
                                  "<b style='font-size:15px; color:#6b2c0d;'>%1</b>")
                    .arg(num.toHtmlEscaped());
        if (!lemmaRu.isEmpty())
            html += QString::fromUtf8(" · <span style='font-size:16px;'>%1</span>")
                        .arg(lemmaRu.toHtmlEscaped());
        else if (!lemma.isEmpty())
            html += QString::fromUtf8(" · <span style='font-size:16px;'>%1</span>")
                        .arg(lemma.toHtmlEscaped());
        html += QStringLiteral("</div>");
        if (!bodyRu.isEmpty() && hasCyrillic(bodyRu)) {
            QString pretty = bodyRu.toHtmlEscaped();
            pretty.replace(QStringLiteral("\n"), QStringLiteral("<br>"));
            html += QString::fromUtf8("<div style='font-size:14px; color:#1a120a;'>%1</div>")
                        .arg(pretty);
        } else if (hasCyrillic(ru)) {
            QString pretty = ru.trimmed().toHtmlEscaped();
            pretty.replace(QStringLiteral("\n"), QStringLiteral("<br>"));
            html += QString::fromUtf8("<div style='font-size:14px;'>%1</div>").arg(pretty);
        } else {
            QString fallback = !en.isEmpty() ? en : lemma;
            if (!fallback.isEmpty()) {
                html += QString::fromUtf8(
                    "<div style='color:#666; font-size:13px;'>%1</div>")
                            .arg(fallback.toHtmlEscaped());
            }
        }
        html += QString::fromUtf8("</div>");
        return html;
    };

    // 1) Встроенная/локальная таблица strongs
    {
        QSqlDatabase &db = strongsDb();
        if (db.isOpen()) {
            QSqlQuery q(db);
            q.prepare(QStringLiteral(
                "SELECT num, lemma, gloss_en, gloss_ru, def_en, deriv FROM strongs WHERE num = ? LIMIT 1"));
            q.addBindValue(full);
            if (q.exec() && q.next()) {
                QString html = formatFromStrongsTable(q);
                if (!html.isEmpty())
                    return html;
            }
            // без префикса
            if (full.size() > 1) {
                q.prepare(QStringLiteral(
                    "SELECT num, lemma, gloss_en, gloss_ru, def_en, deriv FROM strongs WHERE num = ? LIMIT 1"));
                q.addBindValue(full.mid(1));
                if (q.exec() && q.next())
                    return formatFromStrongsTable(q);
            }
        }
    }

    // 2) Установленные модули-словари (Стронг, Дворецкий и т.д.)
    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/StronexBible/modules");
    roots << QDir::homePath() + QStringLiteral("/.local/share/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/bibleapp/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/ModulariuM/modules");
    roots << QDir::homePath() + QStringLiteral("/.config/StronexBible/modules");

    QStringList variants;
    variants << full;
    variants << full.toLower();
    if (full.size() > 1) {
        variants << full.mid(1); // 1247
        variants << (QStringLiteral("0") + full.mid(1));
    }
    // G 1247
    if (full.size() > 1)
        variants << (full.left(1) + QStringLiteral(" ") + full.mid(1));

    QStringList results;

    for (const QString &root : roots) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        for (const QString &folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            Module mod(dir.absoluteFilePath(folder));
            if (!mod.isValid())
                continue;
            const QString n = mod.name().toLower();
            const bool dictLike = mod.isDictionary()
                || n.contains(QLatin1String("strong"))
                || n.contains(QString::fromUtf8("стронг"))
                || n.contains(QString::fromUtf8("дворецк"))
                || n.contains(QLatin1String("lexicon"))
                || n.contains(QString::fromUtf8("лексикон"));
            if (!dictLike)
                continue;

            // data.sqlite в папке модуля
            const QString dbPath = dir.absoluteFilePath(folder) + QStringLiteral("/data.sqlite");
            if (!QFile::exists(dbPath))
                continue;

            const QString conn = QStringLiteral("dict_lookup_%1").arg(qHash(dbPath + full));
            {
                if (QSqlDatabase::contains(conn))
                    QSqlDatabase::removeDatabase(conn);
                QSqlDatabase ddb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
                ddb.setDatabaseName(dbPath);
                ddb.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
                if (!ddb.open()) {
                    QSqlDatabase::removeDatabase(conn);
                    continue;
                }

                // Таблица strongs?
                {
                    QSqlQuery q(ddb);
                    if (q.exec(QStringLiteral(
                            "SELECT name FROM sqlite_master WHERE type='table' AND name='strongs'"))
                        && q.next()) {
                        q.prepare(QStringLiteral(
                            "SELECT num, lemma, gloss_en, gloss_ru, def_en, deriv FROM strongs WHERE num = ? LIMIT 1"));
                        q.addBindValue(full);
                        if (q.exec() && q.next()) {
                            QString html = formatFromStrongsTable(q);
                            ddb.close();
                            QSqlDatabase::removeDatabase(conn);
                            if (!html.isEmpty())
                                return html;
                        }
                    }
                }

                // Конвертированный словарь: verses с <b>TOPIC</b>
                for (const QString &var : variants) {
                    QSqlQuery q(ddb);
                    // topic в начале жирным
                    q.prepare(QStringLiteral(
                        "SELECT text FROM verses WHERE text LIKE ? ESCAPE '\\' LIMIT 3"));
                    // ищем <b ...>G1247</b> или просто >G1247<
                    const QString pat = QStringLiteral("%") + var + QStringLiteral("%");
                    q.addBindValue(pat);
                    if (!q.exec())
                        continue;
                    while (q.next()) {
                        QString text = q.value(0).toString();
                        // убедиться, что topic — именно этот номер, а не вхождение в другой статье
                        const QString upper = text.toUpper();
                        const QString vup = var.toUpper();
                        int idx = upper.indexOf(vup);
                        if (idx < 0)
                            continue;
                        // предпочтительно сразу после <b
                        bool okTopic = false;
                        int bPos = text.toLower().indexOf(QLatin1String("<b"));
                        if (bPos >= 0 && bPos < idx && idx - bPos < 80)
                            okTopic = true;
                        // или в начале
                        if (idx < 30)
                            okTopic = true;
                        // точная граница: до/после не цифра
                        if (idx > 0) {
                            QChar prev = upper.at(idx - 1);
                            if (prev.isDigit() || prev.isLetter())
                                continue;
                        }
                        int after = idx + vup.size();
                        if (after < upper.size()) {
                            QChar nxt = upper.at(after);
                            if (nxt.isDigit())
                                continue;
                        }
                        if (!okTopic && idx > 40)
                            continue;

                        // заголовок модуля + текст статьи
                        QString block = QStringLiteral(
                            "<div style='margin-bottom:0.75em;'>"
                            "<div style='color:#6a5a40;font-size:12px;margin-bottom:0.35em'>%1</div>"
                            "%2</div>")
                                            .arg(mod.name().toHtmlEscaped(), text);
                        results.append(block);
                        break; // одна статья из этого модуля
                    }
                    if (!results.isEmpty() && (n.contains(QLatin1String("strong"))
                                               || n.contains(QString::fromUtf8("стронг"))))
                        break; // strong модуль — достаточно
                }
                ddb.close();
                QSqlDatabase::removeDatabase(conn);
            }
            if (!results.isEmpty() && (n.contains(QLatin1String("strong"))
                                       || n.contains(QString::fromUtf8("стронг"))))
                break;
        }
    }

    if (!results.isEmpty()) {
        QString html = QString::fromUtf8(
            "<div style='margin-bottom:6px;'><b style='font-size:15px;color:#6b2c0d;'>%1</b></div>")
                           .arg(full.toHtmlEscaped());
        html += results.join(QString());
        return html;
    }
    return {};
}

QString Module::lookupGloss(const QString &greekWord)
{
    return translateGreekWord(greekWord);
}

static QString stripGreekDiacritics(const QString &in)
{
    // NFD + убрать combining marks (в т.ч. iota subscript U+0345)
    QString nfd = in.normalized(QString::NormalizationForm_D);
    QString out;
    for (QChar ch : nfd) {
        if (ch.category() == QChar::Mark_NonSpacing || ch.category() == QChar::Mark_SpacingCombining)
            continue;
        // final sigma -> sigma
        if (ch == QChar(0x03C2))
            ch = QChar(0x03C3);
        out.append(ch);
    }
    return out;
}

QString Module::lookupThayer(const QString &greekWord)
{
    static bool tried = false;
    static QSqlDatabase db;
    static QString conn = QStringLiteral("thayer_lex_conn");

    if (!tried) {
        tried = true;
        QStringList candidates;
        candidates << "/usr/share/bibleapp/thayer_lexicon.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/../share/bibleapp/thayer_lexicon.sqlite";
        candidates << QCoreApplication::applicationDirPath() + "/thayer_lexicon.sqlite";
        QString path;
        for (const QString &p : candidates) {
            if (QFile::exists(p)) { path = p; break; }
        }
        if (path.isEmpty() || !QSqlDatabase::isDriverAvailable("QSQLITE"))
            return {};
        if (QSqlDatabase::contains(conn))
            db = QSqlDatabase::database(conn);
        else {
            db = QSqlDatabase::addDatabase("QSQLITE", conn);
            db.setDatabaseName(path);
            db.setConnectOptions("QSQLITE_OPEN_READONLY");
            if (!db.open())
                return {};
        }
    }
    if (!db.isOpen())
        return {};

    QString w = greekWord.trimmed();
    while (!w.isEmpty() && !w[0].isLetter()) w = w.mid(1);
    while (!w.isEmpty() && !w.back().isLetter()) w.chop(1);
    if (w.isEmpty()) return {};

    QStringList variants;
    variants << w;
    QString stripped = stripGreekDiacritics(w);
    if (stripped != w)
        variants << stripped;
    variants << w.toLower();
    variants << stripped.toLower();

    QSqlQuery q(db);
    for (const QString &v : variants) {
        q.prepare("SELECT text FROM entries WHERE lemma = ? LIMIT 1");
        q.addBindValue(v);
        if (q.exec() && q.next())
            return q.value(0).toString();
    }
    for (const QString &v : variants) {
        q.prepare("SELECT text FROM entries WHERE lemma_normalized = ? LIMIT 1");
        q.addBindValue(v);
        if (q.exec() && q.next())
            return q.value(0).toString();
    }
    // без диакритики через replace на стороне SQL сложно — перебор LIKE по stripped
    q.prepare("SELECT lemma, text FROM entries WHERE lemma_normalized LIKE ? LIMIT 20");
    q.addBindValue(stripped.toLower() + "%");
    if (q.exec()) {
        while (q.next()) {
            QString lem = q.value(0).toString();
            if (stripGreekDiacritics(lem).compare(stripped, Qt::CaseInsensitive) == 0)
                return q.value(1).toString();
        }
    }
    return {};
}

bool Module::createTestModule(const QString &targetDir)
{
    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath("."))
        return false;

    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        qWarning() << "QSQLITE not available, cannot create test module";
        return false;
    }

    QJsonObject meta;
    meta["name"] = QString::fromUtf8("Синодальный перевод (тестовый)");
    meta["description"] = QString::fromUtf8("Тестовый модуль с несколькими главами");
    meta["type"] = "bible";
    meta["language"] = "ru";
    meta["version"] = "0.3";

    QFile metaFile(targetDir + "/module.json");
    if (!metaFile.open(QIODevice::WriteOnly))
        return false;
    metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
    metaFile.close();

    QString connName = QString("create_test_") + QUuid::createUuid().toString(QUuid::Id128);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
        db.setDatabaseName(targetDir + "/data.sqlite");
        if (!db.open()) {
            QSqlDatabase::removeDatabase(connName);
            return false;
        }

        QSqlQuery q(db);
        q.exec("CREATE TABLE IF NOT EXISTS books (id INTEGER PRIMARY KEY, short_name TEXT, full_name TEXT, chapters INTEGER)");
        q.exec("CREATE TABLE IF NOT EXISTS verses (book INTEGER, chapter INTEGER, verse INTEGER, text TEXT, PRIMARY KEY(book, chapter, verse))");
        q.exec("CREATE INDEX IF NOT EXISTS idx_verses_book_chapter ON verses(book, chapter)");

        q.exec("DELETE FROM books");
        q.exec("DELETE FROM verses");

        q.exec("INSERT INTO books VALUES (1, 'Быт', 'Бытие', 1)");
        q.exec("INSERT INTO books VALUES (43, 'Ин', 'От Иоанна', 1)");
        q.exec("INSERT INTO books VALUES (19, 'Пс', 'Псалтирь', 1)");

        struct V { int b, c, v; const char *t; };
        const V verses[] = {
            {1, 1, 1, "В начале сотворил Бог небо и землю."},
            {1, 1, 2, "Земля же была безвидна и пуста, и тьма над бездною, и Дух Божий носился над водою."},
            {1, 1, 3, "И сказал Бог: да будет свет. И стал свет."},
            {1, 1, 4, "И увидел Бог свет, что он хорош, и отделил Бог свет от тьмы."},
            {1, 1, 5, "И назвал Бог свет днем, а тьму ночью. И был вечер, и было утро: день один."},
            {1, 1, 6, "И сказал Бог: да будет твердь посреди воды, и да отделяет она воду от воды."},
            {1, 1, 7, "И создал Бог твердь, и отделил воду, которая под твердью, от воды, которая над твердью. И стало так."},
            {1, 1, 8, "И назвал Бог твердь небом. И был вечер, и было утро: день второй."},
            {1, 1, 9, "И сказал Бог: да соберется вода, которая под небом, в одно место, и да явится суша. И стало так."},
            {1, 1, 10, "И назвал Бог сушу землею, а собрание вод назвал морями. И увидел Бог, что это хорошо."},
            {43, 1, 1, "В начале было Слово, и Слово было у Бога, и Слово было Бог."},
            {43, 1, 2, "Оно было в начале у Бога."},
            {43, 1, 3, "Все чрез Него начало быть, и без Него ничто не начало быть, что начало быть."},
            {43, 1, 4, "В Нем была жизнь, и жизнь была свет человеков."},
            {43, 1, 5, "И свет во тьме светит, и тьма не объяла его."},
            {43, 1, 6, "Был человек, посланный от Бога; имя ему Иоанн."},
            {43, 1, 7, "Он пришел для свидетельства, чтобы свидетельствовать о Свете, дабы все уверовали чрез него."},
            {43, 1, 8, "Он не был свет, но был послан, чтобы свидетельствовать о Свете."},
            {43, 1, 9, "Был Свет истинный, Который просвещает всякого человека, приходящего в мир."},
            {43, 1, 10, "В мире был, и мир чрез Него начал быть, и мир Его не познал."},
            {43, 1, 11, "Пришел к своим, и свои Его не приняли."},
            {43, 1, 12, "А тем, которые приняли Его, верующим во имя Его, дал власть быть чадами Божиими."},
            {19, 1, 1, "Блажен муж, который не ходит на совет нечестивых и не стоит на пути грешных и не сидит в собрании развратителей,"},
            {19, 1, 2, "но в законе Господа воля его, и о законе Его размышляет он день и ночь!"},
            {19, 1, 3, "И будет он как дерево, посаженное при потоках вод, которое приносит плод свой во время свое, и лист которого не вянет; и во всем, что он ни делает, успеет."},
            {19, 1, 4, "Не так — нечестивые; но они — как прах, возметаемый ветром."},
            {19, 1, 5, "Потому не устоят нечестивые на суде, и грешники — в собрании праведных."},
            {19, 1, 6, "Ибо знает Господь путь праведных, а путь нечестивых погибнет."},
        };

        q.prepare("INSERT INTO verses (book, chapter, verse, text) VALUES (?, ?, ?, ?)");
        for (const auto &v : verses) {
            q.addBindValue(v.b);
            q.addBindValue(v.c);
            q.addBindValue(v.v);
            q.addBindValue(QString::fromUtf8(v.t));
            if (!q.exec())
                qWarning() << q.lastError();
        }

        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    return true;
}


bool Module::createInterlinearModule(const QString &targetDir)
{
    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath("."))
        return false;

    if (!QSqlDatabase::isDriverAvailable("QSQLITE"))
        return false;

    QJsonObject meta;
    meta["name"] = QString::fromUtf8("Подстрочник НЗ (греч. + рус.)");
    meta["description"] = QString::fromUtf8("Русский текст сверху, греческий под ним. Тестовый модуль (Ин 1).");
    meta["type"] = "interlinear";
    meta["language"] = "ru-gr";
    meta["version"] = "0.5";

    QFile metaFile(targetDir + "/module.json");
    if (!metaFile.open(QIODevice::WriteOnly))
        return false;
    metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
    metaFile.close();

    QString connName = QString("create_il_") + QUuid::createUuid().toString(QUuid::Id128);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
        db.setDatabaseName(targetDir + "/data.sqlite");
        if (!db.open()) {
            QSqlDatabase::removeDatabase(connName);
            return false;
        }

        QSqlQuery q(db);
        q.exec("CREATE TABLE IF NOT EXISTS books (id INTEGER PRIMARY KEY, short_name TEXT, full_name TEXT, chapters INTEGER)");
        q.exec("CREATE TABLE IF NOT EXISTS verses (book INTEGER, chapter INTEGER, verse INTEGER, text TEXT, text_orig TEXT, PRIMARY KEY(book, chapter, verse))");
        q.exec("CREATE INDEX IF NOT EXISTS idx_verses_book_chapter ON verses(book, chapter)");
        q.exec("DELETE FROM books");
        q.exec("DELETE FROM verses");

        q.exec("INSERT INTO books VALUES (43, 'Ин', 'От Иоанна', 1)");

        // text = русский, text_orig = греческий (общественное достояние, Nestle-era / стандартный текст)
        struct Row { int v; const char *ru; const char *gr; };
        const Row rows[] = {
            {1, "В начале было Слово, и Слово было у Бога, и Слово было Бог.",
                "Ἐν ἀρχῇ ἦν ὁ λόγος, καὶ ὁ λόγος ἦν πρὸς τὸν θεόν, καὶ θεὸς ἦν ὁ λόγος."},
            {2, "Оно было в начале у Бога.",
                "οὗτος ἦν ἐν ἀρχῇ πρὸς τὸν θεόν."},
            {3, "Все чрез Него начало быть, и без Него ничто не начало быть, что начало быть.",
                "πάντα δι’ αὐτοῦ ἐγένετο, καὶ χωρὶς αὐτοῦ ἐγένετο οὐδὲ ἕν ὃ γέγονεν."},
            {4, "В Нем была жизнь, и жизнь была свет человеков.",
                "ἐν αὐτῷ ζωὴ ἦν, καὶ ἡ ζωὴ ἦν τὸ φῶς τῶν ἀνθρώπων."},
            {5, "И свет во тьме светит, и тьма не объяла его.",
                "καὶ τὸ φῶς ἐν τῇ σκοτίᾳ φαίνει, καὶ ἡ σκοτία αὐτὸ οὐ κατέλαβεν."},
            {6, "Был человек, посланный от Бога; имя ему Иоанн.",
                "ἐγένετο ἄνθρωπος ἀπεσταλμένος παρὰ θεοῦ, ὄνομα αὐτῷ Ἰωάννης."},
            {7, "Он пришел для свидетельства, чтобы свидетельствовать о Свете, дабы все уверовали чрез него.",
                "οὗτος ἦλθεν εἰς μαρτυρίαν, ἵνα μαρτυρήσῃ περὶ τοῦ φωτός, ἵνα πάντες πιστεύσωσιν δι’ αὐτοῦ."},
            {8, "Он не был свет, но был послан, чтобы свидетельствовать о Свете.",
                "οὐκ ἦν ἐκεῖνος τὸ φῶς, ἀλλ’ ἵνα μαρτυρήσῃ περὶ τοῦ φωτός."},
            {9, "Был Свет истинный, Который просвещает всякого человека, приходящего в мир.",
                "ἦν τὸ φῶς τὸ ἀληθινὸν ὃ φωτίζει πάντα ἄνθρωπον ἐρχόμενον εἰς τὸν κόσμον."},
            {10, "В мире был, и мир чрез Него начал быть, и мир Его не познал.",
                "ἐν τῷ κόσμῳ ἦν, καὶ ὁ κόσμος δι’ αὐτοῦ ἐγένετο, καὶ ὁ κόσμος αὐτὸν οὐκ ἔγνω."},
            {11, "Пришел к своим, и свои Его не приняли.",
                "εἰς τὰ ἴδια ἦλθεν, καὶ οἱ ἴδιοι αὐτὸν οὐ παρέλαβον."},
            {12, "А тем, которые приняли Его, верующим во имя Его, дал власть быть чадами Божиими,",
                "ὅσοι δὲ ἔλαβον αὐτόν, ἔδωκεν αὐτοῖς ἐξουσίαν τέκνα θεοῦ γενέσθαι, τοῖς πιστεύουσιν εἰς τὸ ὄνομα αὐτοῦ."},
            {13, "которые ни от крови, ни от хотения плоти, ни от хотения мужа, но от Бога родились.",
                "οἳ οὐκ ἐξ αἱμάτων οὐδὲ ἐκ θελήματος σαρκὸς οὐδὲ ἐκ θελήματος ἀνδρὸς ἀλλ’ ἐκ θεοῦ ἐγεννήθησαν."},
            {14, "И Слово стало плотию и обитало с нами, полное благодати и истины; и мы видели славу Его, славу как Единородного от Отца.",
                "καὶ ὁ λόγος σὰρξ ἐγένετο καὶ ἐσκήνωσεν ἐν ἡμῖν, καὶ ἐθεασάμεθα τὴν δόξαν αὐτοῦ, δόξαν ὡς μονογενοῦς παρὰ πατρός, πλήρης χάριτος καὶ ἀληθείας."},
            {15, "Иоанн свидетельствует о Нем и, восклицая, говорит: Сей был Тот, о Котором я сказал, что Идущий за мною стал впереди меня, потому что был прежде меня.",
                "Ἰωάννης μαρτυρεῖ περὶ αὐτοῦ καὶ κέκραγεν λέγων· οὗτος ἦν ὃν εἶπον· ὁ ὀπίσω μου ἐρχόμενος ἔμπροσθέν μου γέγονεν, ὅτι πρῶτός μου ἦν."},
            {16, "И от полноты Его все мы приняли и благодать на благодать,",
                "ὅτι ἐκ τοῦ πληρώματος αὐτοῦ ἡμεῖς πάντες ἐλάβομεν καὶ χάριν ἀντὶ χάριτος."},
            {17, "ибо закон дан чрез Моисея; благодать же и истина произошли чрез Иисуса Христа.",
                "ὅτι ὁ νόμος διὰ Μωϋσέως ἐδόθη, ἡ χάρις καὶ ἡ ἀλήθεια διὰ Ἰησοῦ Χριστοῦ ἐγένετο."},
            {18, "Бога не видел никто никогда; Единородный Сын, сущий в недре Отчем, Он явил.",
                "θεὸν οὐδεὶς ἑώρακεν πώποτε· μονογενὴς θεὸς ὁ ὢν εἰς τὸν κόλπον τοῦ πατρὸς ἐκεῖνος ἐξηγήσατο."},
        };

        q.prepare("INSERT INTO verses (book, chapter, verse, text, text_orig) VALUES (43, 1, ?, ?, ?)");
        for (const auto &r : rows) {
            q.addBindValue(r.v);
            q.addBindValue(QString::fromUtf8(r.ru));
            q.addBindValue(QString::fromUtf8(r.gr));
            q.exec();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    return true;
}
