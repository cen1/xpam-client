#ifndef LIVEGAMES_H
#define LIVEGAMES_H

#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>

class Config;
class QCheckBox;
class QNetworkAccessManager;
class QNetworkReply;
class QTextBrowser;
class QTimer;

namespace Ui {
class MainWindow;
}

//Live game lists shown on the Games tab: melee ladder searches and matches, the custom games bots (cg128, cg129) and la-dota.
//The widgets live in mainwindow.ui (tabGames); this fills them and handles the notification checkboxes.
//Requests are asynchronous and only made while the tab is visible, or all the time while a
//sound notification (new DotA lobby, new melee search) is enabled.
class LiveGames : public QObject
{
    Q_OBJECT
public:
    LiveGames(Config *config, Ui::MainWindow *ui, QObject *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void refresh();
    void meleeFinished();
    void botsFinished();
    void notifyToggled();

private:
    Config *config;
    QWidget *tab;
    QNetworkAccessManager *nam;
    QTimer *timer;
    QTextBrowser *paneMelee;
    QTextBrowser *paneCg;
    QTextBrowser *paneDota;
    QCheckBox *notifyDota;
    QCheckBox *notifyMelee;
    QNetworkReply *meleeReply = nullptr;
    QNetworkReply *botsReply = nullptr;
    qint64 lastRefresh = 0;

    //What the previous refresh saw, to tell new lobbies and searches apart. Empty until the
    //first successful refresh, which only sets the baseline and never plays a sound.
    QSet<QString> seenDotaLobbies;
    bool seenDotaValid = false;
    QMap<QString, int> seenMeleeSearching;
    bool seenMeleeValid = false;

    bool notifying() const;
    void playSound(const QString &file);
    void checkNewDotaLobbies(const QJsonArray &bots);
    void checkNewMeleeSearches(const QJsonObject &data);
    QNetworkReply *get(const QString &path);
#ifdef LIVEGAMES_FAKE_DATA
    static QJsonObject fakeMelee();
    static QJsonArray fakeBots();
#endif
    void renderMelee(const QJsonObject &data);
    void renderBots(const QJsonArray &bots);
    QString botSection(const QJsonObject &bot, bool showBotName);

    static QString page(const QString &body);
    static QString section(const QString &title, int count);
    static QString table(const QStringList &headers, const QList<QStringList> &rows);
    static QString note(const QString &text);
    static QString duration(qint64 seconds);
    static QString queueName(const QString &queue);
};

#endif // LIVEGAMES_H
