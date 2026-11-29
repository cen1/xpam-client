#ifndef TORRENTDOWNLOADER_H
#define TORRENTDOWNLOADER_H

#include <QObject>
#include <QString>
#include <QSet>
#include <QTimer>
#include <libtorrent/session.hpp>

class TorrentDownloader : public QObject
{
    Q_OBJECT

public:
    TorrentDownloader(const QString& magnetLink, const QString& downloadDir);

public slots:
    void download();
    void cancelDownload();

signals:
    void progress(int percent);
    void working(bool finished);
    void finished(int code);
    void downloadedFile(QString path); // emitted right before finished(0)
    void internalFinish();
    void sendLine(QString line);

private:
    lt::session session;
    bool exitBool=false; //set once finished() has been emitted, it must only be emitted once
    const QString magnetLink;
    const QString downloadDir;
    QTimer *timer=nullptr;
    int pollCount = 0;
    int lastLoggedState = -1;
    QSet<QString> loggedTrackerErrors;

private slots:
    void processLibtorrentEvents();

};

#endif // TORRENTDOWNLOADER_H
