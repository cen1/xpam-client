#include "livegames.h"
#include "config.h"
#include "ui_mainwindow.h"

#include <windows.h>
#include <mmsystem.h>

#include <QCheckBox>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QSettings>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

//REST API, see https://eurobattle.net/api-doc
static const QString API_BASE = "https://eurobattle.net";
static const QString API_MELEE = "/new/api/pvpgn/games/melee/json";
static const QString API_BOTS = "/api/la/live/games";

//Same refresh period as the website lists
static const int REFRESH_MS = 30000;

//Notification sound, in GProxy's "sounds" folder
static const QString SOUND_NOTIFY = "playerinvite.wav";
//xpam.ini keys of the notification checkboxes
static const QString KEY_NOTIFY_DOTA = "livegames/notify_dota";
static const QString KEY_NOTIFY_MELEE = "livegames/notify_melee";


LiveGames::LiveGames(Config *config, Ui::MainWindow *ui, QObject *parent) : QObject(parent), config(config)
{
    tab = ui->tabGames;
    paneDota = ui->textBrowser_gamesDota;
    paneMelee = ui->textBrowser_gamesMelee;
    paneCg = ui->textBrowser_gamesCg;
    notifyDota = ui->checkBox_notifyDota;
    notifyMelee = ui->checkBox_notifyMelee;

    //The CSS for the generated HTML (classes used in botSection, section, table, note) is the
    //htmlStyleSheet property of tabWidgetGames in mainwindow.ui. It must be set before any setHtml.
    QString css = ui->tabWidgetGames->property("htmlStyleSheet").toString();
    for (QTextBrowser *pane : {paneDota, paneMelee, paneCg}) pane->document()->setDefaultStyleSheet(css);

    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    notifyDota->setChecked(settings.value(KEY_NOTIFY_DOTA, "0").toString() == "1");
    //Exclusive: nobody waits for a DotA lobby and a melee game at the same time. An ini with
    //both set (edited by hand) keeps DotA.
    notifyMelee->setChecked(!notifyDota->isChecked() && settings.value(KEY_NOTIFY_MELEE, "0").toString() == "1");
    connect(notifyDota, &QCheckBox::clicked, this, &LiveGames::notifyToggled);
    connect(notifyMelee, &QCheckBox::clicked, this, &LiveGames::notifyToggled);

    QString loading = note("Loading...");
    paneMelee->setHtml(page(loading));
    paneCg->setHtml(page(loading));
    paneDota->setHtml(page(loading));

    //Coming back to the Games tab (or restoring the window) refreshes a stale list right away
    tab->installEventFilter(this);

    nam = new QNetworkAccessManager(this);
    timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &LiveGames::refresh);
    timer->start(REFRESH_MS);

    //With a notification on, start watching right away instead of when the tab is first opened
    if (notifying()) QTimer::singleShot(0, this, &LiveGames::refresh);
}

bool LiveGames::notifying() const
{
    return notifyDota->isChecked() || notifyMelee->isChecked();
}

void LiveGames::notifyToggled()
{
    //Ticking one unticks the other; unticking leaves both off
    QCheckBox *clicked = qobject_cast<QCheckBox *>(sender());
    QCheckBox *other = clicked == notifyDota ? notifyMelee : notifyDota;
    if (clicked && clicked->isChecked()) other->setChecked(false);

    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(KEY_NOTIFY_DOTA, notifyDota->isChecked() ? "1" : "0");
    settings.setValue(KEY_NOTIFY_MELEE, notifyMelee->isChecked() ? "1" : "0");
}

//Asynchronous, so a refresh never waits for the sound. A missing file is skipped quietly
//rather than falling back to the Windows default beep.
void LiveGames::playSound(const QString &file)
{
    QString path = QDir::toNativeSeparators(config->GPROXYPATH + "/sounds/" + file);
    if (!QFile::exists(path)) return;
    PlaySoundW((LPCWSTR)path.utf16(), NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

//A lobby is new when its hash was not in the previous refresh
void LiveGames::checkNewDotaLobbies(const QJsonArray &bots)
{
    QSet<QString> lobbies;
    for (const QJsonValue &v : bots) {
        QJsonObject bot = v.toObject();
        if (bot.value("bot").toString() != "la-dota") continue;
        for (const QJsonValue &l : bot.value("lobbies").toArray()) lobbies.insert(l.toObject().value("hash").toString());
    }
    bool isNew = false;
    for (const QString &hash : std::as_const(lobbies)) if (!seenDotaLobbies.contains(hash)) isNew = true;

    if (seenDotaValid && isNew && notifyDota->isChecked()) playSound(SOUND_NOTIFY);
    seenDotaLobbies = lobbies;
    seenDotaValid = true;
}

//A search is new when a game type has more players searching than in the previous refresh
void LiveGames::checkNewMeleeSearches(const QJsonObject &data)
{
    QMap<QString, int> searching;
    for (const QJsonValue &v : data.value("queues").toArray()) {
        QJsonObject q = v.toObject();
        searching.insert(q.value("queue").toString(), q.value("searching").toInt());
    }
    bool isNew = false;
    for (auto it = searching.cbegin(); it != searching.cend(); ++it) {
        if (it.value() > seenMeleeSearching.value(it.key(), 0)) isNew = true;
    }

    if (seenMeleeValid && isNew && notifyMelee->isChecked()) playSound(SOUND_NOTIFY);
    seenMeleeSearching = searching;
    seenMeleeValid = true;
}

bool LiveGames::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == tab && event->type() == QEvent::Show
        && QDateTime::currentMSecsSinceEpoch() - lastRefresh >= REFRESH_MS) {
        refresh();
    }
    return QObject::eventFilter(watched, event);
}

void LiveGames::refresh()
{
    //Nobody is looking (other tab active or window minimized) and nothing to notify about
    if (!notifying() && (!tab->isVisible() || tab->window()->isMinimized())) return;
    lastRefresh = QDateTime::currentMSecsSinceEpoch();

#ifdef LIVEGAMES_FAKE_DATA
    renderMelee(fakeMelee());
    renderBots(fakeBots());
    return;
#endif

    if (meleeReply) meleeReply->abort();
    if (botsReply) botsReply->abort();
    meleeReply = get(API_MELEE);
    botsReply = get(API_BOTS);
    connect(meleeReply, &QNetworkReply::finished, this, &LiveGames::meleeFinished);
    connect(botsReply, &QNetworkReply::finished, this, &LiveGames::botsFinished);
}

#ifdef LIVEGAMES_FAKE_DATA
//Made up API responses with many games, long names and full lobbies, to see how the panes
//cope with a busy server. Different on every refresh, so the 30s update is visible too.
//Names from the LagAbuse historic winners (https://eurobattle.net/ladder/la/historic), each
//player at most once per game (n is never above 12)
static QJsonArray fakePlayers(QRandomGenerator *rng, int n)
{
    QStringList names = { "-[rz]-", "-gecekondu", "^venom^", "arch81", "e6aka228", "fenerlii", "fortepsai",
        "greenthumb", "hanna^", "huntersoul", "krhlo_mt", "kurunir", "malaleche", "miley_cyrus_", "mitrandir_boj",
        "mr.doc", "myubernick", "nodotanolife", "panda_95", "proffesor_x", "spartanac400" };
    QJsonArray players;
    for (int i = 0; i < n && !names.isEmpty(); i++) players.append(names.takeAt(rng->bounded(names.size())));
    return players;
}

QJsonObject LiveGames::fakeMelee()
{
    QRandomGenerator *rng = QRandomGenerator::global();
    static const char *queues[] = { "1v1", "2v2", "3v3", "4v4", "ffa", "at2v2", "at3v3", "tournament" };
    static const int sizes[] = { 2, 4, 6, 8, 4, 4, 6, 2 };
    static const char *states[] = { "joining", "loading", "playing" };
    static const char *maps[] = { "(2)EchoIsles", "(4)TwistedMeadows", "(2)TerenasStand", "(6)Monsoon", "(8)Mur'gulOasis" };

    QJsonArray queueList, matches;
    for (int i = 0; i < 8; i++) {
        int searching = rng->bounded(3) == 0 ? 0 : rng->bounded(1, 6);
        queueList.append(QJsonObject{{"queue", queues[i]}, {"searching", searching},
                                     {"wait", searching ? rng->bounded(5, 900) : 0}});
    }
    qint64 now = QDateTime::currentSecsSinceEpoch();
    for (int i = 0; i < 14; i++) {
        int q = rng->bounded(8);
        matches.append(QJsonObject{{"queue", queues[q]}, {"state", states[rng->bounded(3)]},
                                   {"map", maps[rng->bounded(5)]}, {"created_at", now - rng->bounded(30, 4500)},
                                   {"players", fakePlayers(rng, sizes[q])}});
    }
    return QJsonObject{{"queues", queueList}, {"matches", matches}};
}

QJsonArray LiveGames::fakeBots()
{
    QRandomGenerator *rng = QRandomGenerator::global();
    static const char *dotaNames[] = { "TRAPEM EU +2", "Sd eu", "-apem 1600+ only, no noobs please, EU/RU ping", "ar", "-sd balanced" };
    static const char *cgNames[] = { "Legion TD Mega 4.0 #12", "Castle Fight 1.80", "Island Defense", "Footman Frenzy",
        "Enfo's Team Survival", "Element TD 5.0 hard mode, experienced players welcome", "Hero Line Wars", "Tree Tag" };

    auto bot = [&](const QString &name, const QString &desc, const char **gameNames, int nameCount, bool dota, int lobbies, int games) {
        QJsonArray lobbyList, gameList;
        for (int i = 0; i < lobbies; i++) {
            int max = dota ? 10 : 12, used = rng->bounded(1, max + 1);
            lobbyList.append(QJsonObject{{"hash", QString::number(rng->bounded(0x10000, 0xfffff), 16)},
                {"dotaVariant", dota ? QJsonValue(rng->bounded(2) ? "v7" : "v6") : QJsonValue()},
                {"usedSlots", used}, {"maxSlots", max}, {"gn", gameNames[rng->bounded(nameCount)]},
                {"players", fakePlayers(rng, used)}});
        }
        for (int i = 0; i < games; i++) {
            gameList.append(QJsonObject{{"hash", QString::number(rng->bounded(0x10000, 0xfffff), 16)},
                {"dotaVariant", dota ? QJsonValue(rng->bounded(2) ? "v7" : "v6") : QJsonValue()},
                {"duration", rng->bounded(60, 5400)}, {"gn", gameNames[rng->bounded(nameCount)]},
                {"players", fakePlayers(rng, dota ? 10 : rng->bounded(2, 12))}});
        }
        return QJsonObject{{"bot", name}, {"description", desc}, {"online", true}, {"lobbies", lobbyList}, {"games", gameList}};
    };
    return QJsonArray{bot("la-dota", "DotA, version 1.26", dotaNames, 5, true, 4, 12),
                      bot("cg128", "Custom games, version 1.28", cgNames, 8, false, 5, 10),
                      bot("cg129", "Custom games, version 1.29", cgNames, 8, false, 3, 6)};
}
#endif

QNetworkReply *LiveGames::get(const QString &path)
{
    QNetworkRequest request(QUrl(API_BASE + path));
    request.setTransferTimeout(10000);
    return nam->get(request);
}

void LiveGames::meleeFinished()
{
    QNetworkReply *reply = meleeReply;
    meleeReply = nullptr;
    reply->deleteLater();
    if (reply->error() == QNetworkReply::OperationCanceledError) return;

    QJsonDocument json = QJsonDocument::fromJson(reply->readAll());
    if (reply->error() != QNetworkReply::NoError || !json.isObject()) {
        //503 carries {"error": "..."} when the game server is unreachable
        QString err = json.object().value("error").toString();
        paneMelee->setHtml(page(
            note(err.isEmpty() ? "Could not load the melee games." : err.toHtmlEscaped())));
        return;
    }
    renderMelee(json.object());
}

void LiveGames::botsFinished()
{
    QNetworkReply *reply = botsReply;
    botsReply = nullptr;
    reply->deleteLater();
    if (reply->error() == QNetworkReply::OperationCanceledError) return;

    QJsonDocument json = QJsonDocument::fromJson(reply->readAll());
    if (reply->error() != QNetworkReply::NoError || !json.isArray()) {
        QString err = note("Could not load the live games.");
        paneCg->setHtml(page(err));
        paneDota->setHtml(page(err));
        return;
    }
    renderBots(json.array());
}

void LiveGames::renderMelee(const QJsonObject &data)
{
    checkNewMeleeSearches(data);
    QString body;

    //Only the game types somebody is searching; the website lists all of them, which does
    //not fit here
    QList<QStringList> searching;
    int searchingTotal = 0;
    for (const QJsonValue &v : data.value("queues").toArray()) {
        QJsonObject q = v.toObject();
        int n = q.value("searching").toInt();
        searchingTotal += n;
        if (n > 0) {
            searching << QStringList{queueName(q.value("queue").toString()), QString::number(n),
                                     duration(q.value("wait").toInt())};
        }
    }
    body += section("Searching for a game", searchingTotal);
    body += searching.isEmpty() ? note("Nobody is searching right now.")
                                : table({"Game type", "Players", "Longest wait"}, searching);

    QList<QStringList> matches;
    qint64 now = QDateTime::currentSecsSinceEpoch();
    for (const QJsonValue &v : data.value("matches").toArray()) {
        QJsonObject m = v.toObject();
        QStringList players;
        for (const QJsonValue &p : m.value("players").toArray()) players << p.toString().toHtmlEscaped();
        qint64 created = m.value("created_at").toInteger();
        matches << QStringList{queueName(m.value("queue").toString()),
                               players.join(m.value("queue").toString() == "1v1" ? " vs " : ", "),
                               m.value("state").toString(),
                               created > 0 ? duration(now - created) : "-"};
    }
    body += section("In progress", matches.size());
    body += matches.isEmpty() ? note("No games in progress right now.")
                              : table({"Type", "Players", "State", "Time"}, matches);

    paneMelee->setHtml(page(body));
}

void LiveGames::renderBots(const QJsonArray &bots)
{
    checkNewDotaLobbies(bots);
    QString cg, dota;
    for (const QJsonValue &v : bots) {
        QJsonObject bot = v.toObject();
        QString name = bot.value("bot").toString();
        if (name == "la-dota") dota += botSection(bot, false);
        else if (name.startsWith("cg")) cg += botSection(bot, true);
    }
    if (cg.isEmpty()) cg = note("There are no games right now.");
    if (dota.isEmpty()) dota = note("There are no games right now.");
    paneCg->setHtml(page(cg));
    paneDota->setHtml(page(dota));
}

//One hosting bot: its open lobbies (with who is waiting in them) and its games in progress
QString LiveGames::botSection(const QJsonObject &bot, bool showBotName)
{
    QString html;
    if (showBotName) {
        html += "<p class=\"bot\"><b>" + bot.value("bot").toString().toUpper().toHtmlEscaped()
              + "</b> <span class=\"muted\">" + bot.value("description").toString().toHtmlEscaped() + "</span></p>";
    }
    if (!bot.value("online").toBool()) return html + note("The bot is offline.");

    const QJsonArray lobbies = bot.value("lobbies").toArray();
    const QJsonArray games = bot.value("games").toArray();
    //Both sections always, so an empty one says so instead of silently missing (as on the melee pane)
    if (lobbies.isEmpty()) {
        html += section("Lobbies", 0) + note("There are no open lobbies right now.");
    } else {
        QList<QStringList> rows;
        for (const QJsonValue &v : lobbies) {
            QJsonObject l = v.toObject();
            QStringList players;
            for (const QJsonValue &p : l.value("players").toArray()) players << p.toString().toHtmlEscaped();
            QString variant = l.value("dotaVariant").toString();
            rows << QStringList{l.value("gn").toString().toHtmlEscaped()
                                    + (variant.isEmpty() ? "" : " <span class=\"muted\">" + variant.toHtmlEscaped() + "</span>"),
                                "<span class=\"slots\">" + QString::number(l.value("usedSlots").toInt())
                                    + "/" + QString::number(l.value("maxSlots").toInt()) + "</span>",
                                players.join(", ")};
        }
        html += section("Lobbies", rows.size()) + table({"Game name", "Slots", "Players"}, rows);
    }
    if (games.isEmpty()) {
        html += section("In progress", 0) + note("No games in progress right now.");
    } else {
        QList<QStringList> rows;
        for (const QJsonValue &v : games) {
            QJsonObject g = v.toObject();
            QString variant = g.value("dotaVariant").toString();
            rows << QStringList{g.value("gn").toString().toHtmlEscaped()
                                    + (variant.isEmpty() ? "" : " <span class=\"muted\">" + variant.toHtmlEscaped() + "</span>"),
                                duration(g.value("duration").toInt()),
                                QString::number(g.value("players").toArray().size())};
        }
        html += section("In progress", rows.size()) + table({"Game name", "Time", "Players"}, rows);
    }
    return html;
}

//The tab names the list, so the page itself is only its sections
QString LiveGames::page(const QString &body)
{
    return "<html><body>" + body + "</body></html>";
}

//The bar above each list, e.g. "LOBBIES (1)"
QString LiveGames::section(const QString &title, int count)
{
    return "<table class=\"section\" width=\"100%\" cellspacing=\"0\" cellpadding=\"3\">"
           "<tr><td class=\"bar\">" + title.toUpper() + " (" + QString::number(count) + ")</td></tr></table>";
}

//Cells are HTML already (escaped by the caller)
QString LiveGames::table(const QStringList &headers, const QList<QStringList> &rows)
{
    QString html = "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\"><tr>";
    for (const QString &h : headers) {
        html += "<td class=\"head\">" + h.toUpper() + "</td>";
    }
    html += "</tr>";
    for (int i = 0; i < rows.size(); i++) {
        html += "<tr>";
        for (const QString &cell : rows[i]) {
            html += QString("<td class=\"") + (i % 2 ? "alt" : "row") + "\">" + cell + "</td>";
        }
        html += "</tr>";
    }
    return html + "</table>";
}

QString LiveGames::note(const QString &text)
{
    return "<p class=\"note\">" + text + "</p>";
}

//"-" for nothing, m:ss under an hour, h:mm:ss above
QString LiveGames::duration(qint64 seconds)
{
    if (seconds <= 0) return "-";
    qint64 h = seconds / 3600, m = (seconds % 3600) / 60, s = seconds % 60;
    if (h > 0) return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

QString LiveGames::queueName(const QString &queue)
{
    if (queue == "ffa") return "FFA";
    if (queue == "tournament") return "Tournament";
    if (queue.startsWith("at")) return "Arranged team " + queue.mid(2);
    return queue.toHtmlEscaped();
}
