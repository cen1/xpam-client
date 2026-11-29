#include "torrentdownloader.h"
#include <libtorrent/session.hpp>
#include <libtorrent/session_params.hpp>
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/version.hpp>
#include <libtorrent/posix_disk_io.hpp>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include "QDebug"
#include "QThread"
#include "QTimer"

namespace {
bool runningUnderWine()
{
#ifdef Q_OS_WIN
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
#else
    return false;
#endif
}

lt::session_params torrentSessionParams()
{
    lt::settings_pack settings;
    settings.set_int(lt::settings_pack::alert_mask,
                        lt::alert_category::error
                        | lt::alert_category::storage
                        | lt::alert_category::file_progress
                        | lt::alert_category::tracker
                        | lt::alert_category::connect
                        | lt::alert_category::status);

    lt::session_params params(settings);
    // Avoid Windows memory-mapped disk I/O under Wine. This must be selected
    // before the session starts; apply_settings cannot change the disk backend.
    if (runningUnderWine()) params.disk_io_constructor = lt::posix_disk_io_constructor;
    return params;
}
}

TorrentDownloader::TorrentDownloader(const QString& magnetLink, const QString& downloadDir)
    : session(torrentSessionParams()), magnetLink(magnetLink), downloadDir(downloadDir)
{
}

void TorrentDownloader::cancelDownload() {
    //Already finished, failed or cancelled (e.g. repeated cancel clicks)
    if (exitBool) return;
    exitBool=true;

    emit sendLine("tdl cancelled by user");
    if (timer) timer->stop();
    emit sendLine("tdl cancel: calling session.pause()");
    session.pause();
    emit sendLine("tdl cancel: session.pause() returned");
    // pause() is asynchronous. is_paused() would block waiting for the session
    // thread, making cancellation hang if disk I/O has stalled that thread.
    emit sendLine("tdl cancel: emitting finished(2)");
    emit finished(2);
}

void TorrentDownloader::download()
{
    emit sendLine("Starting tdl download");
    emit sendLine(runningUnderWine() ? "tdl disk backend: portable POSIX (Wine)"
                                   : "tdl disk backend: libtorrent default");
    if (!QDir().mkpath(downloadDir)) {
        emit sendLine("tdl cannot create save directory: " + downloadDir);
        exitBool = true;
        emit finished(1);
        return;
    }
    QTemporaryFile writeProbe(QDir(downloadDir).filePath(".tdl-write-test-XXXXXX"));
    if (!writeProbe.open()) {
        emit sendLine("tdl cannot write to save directory: " + downloadDir + ": " + writeProbe.errorString());
        exitBool = true;
        emit finished(1);
        return;
    }
    writeProbe.remove();
    emit sendLine(QString("tdl libtorrent %1; save path: %2; exists: %3; writable: %4")
                  .arg(QString::fromLatin1(LIBTORRENT_VERSION), QDir(downloadDir).absolutePath())
                  .arg(QFileInfo(downloadDir).isDir()).arg(QFileInfo(downloadDir).isWritable()));
    boost::system::error_code ec;
    emit sendLine("tdl parsing magnet URI");
    lt::add_torrent_params params = lt::parse_magnet_uri(magnetLink.toStdString(), ec);
    if (ec) {
        emit sendLine(QString("tdl magnet parse failed: %1 (%2)").arg(QString::fromStdString(ec.message())).arg(ec.value()));
        exitBool = true;
        emit finished(1);
        return;
    }
    emit sendLine(QString("tdl magnet parsed; trackers: %1; explicit peers: %2")
                  .arg(static_cast<qulonglong>(params.trackers.size()))
                  .arg(static_cast<qulonglong>(params.peers.size())));
    params.save_path = downloadDir.toStdString();

    emit sendLine("tdl calling session.add_torrent()");
    lt::torrent_handle handle = session.add_torrent(params, ec);
    emit sendLine(QString("tdl session.add_torrent() returned; valid handle: %1; error: %2 (%3)")
                  .arg(handle.is_valid()).arg(QString::fromStdString(ec.message())).arg(ec.value()));
    if (ec || !handle.is_valid()) {
        exitBool = true;
        emit finished(1);
        return;
    }

    timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, SIGNAL(timeout()), this, SLOT(processLibtorrentEvents()));
    timer->start();
    emit sendLine("tdl alert polling started (1 second interval)");
}

void TorrentDownloader::processLibtorrentEvents() {
    ++pollCount;
    const bool logHeartbeat = pollCount == 1 || pollCount % 15 == 0;
    if (pollCount % 60 == 1) loggedTrackerErrors.clear();
    std::vector<lt::alert*> alerts;
    session.pop_alerts(&alerts);

    for (lt::alert const* a : alerts) {
        if (exitBool) break;
        // Keep one error per tracker per minute, without per-interface duplicates.
        bool logTrackerError = true;
        if (auto error = lt::alert_cast<lt::tracker_error_alert>(a)) {
            const QString tracker = QString::fromUtf8(error->tracker_url());
            logTrackerError = !loggedTrackerErrors.contains(tracker);
            loggedTrackerErrors.insert(tracker);
        }
        // Routine announces and file progress are noisy; status is summarized below.
        if (!lt::alert_cast<lt::state_update_alert>(a)
                && !lt::alert_cast<lt::tracker_announce_alert>(a)
                && logTrackerError
                && !(a->category() & lt::alert_category::file_progress)) {
            emit sendLine(QString("tdl alert [%1]: %2")
                          .arg(QString::fromLatin1(a->what()), QString::fromStdString(a->message())));
        }

        if (auto tf = lt::alert_cast<lt::torrent_finished_alert>(a)) {
            //qDebug() << "TORRENT FINISHED";
            emit sendLine("tdl finished");
            exitBool=true;
            timer->stop();
            auto ti = tf->handle.torrent_file();
            if (ti) {
                emit downloadedFile(downloadDir+"/"+QString::fromStdString(ti->files().file_path(lt::file_index_t(0))));
            }
            emit finished(0);
            continue;
        }

        if (auto st = lt::alert_cast<lt::state_update_alert>(a)) {
            if (st->status.empty()) continue;

            lt::torrent_status const& s = st->status[0];
            const int state = static_cast<int>(s.state);
            if (state != lastLoggedState || logHeartbeat) {
                lastLoggedState = state;
                emit sendLine(QString("tdl status: state=%1 (2=metadata, 3=downloading, 4=finished, 5=seeding); metadata=%2; peers=%3; seeds=%4; progress=%5%; download=%6 B/s; total=%7 bytes")
                              .arg(state).arg(s.has_metadata).arg(s.num_peers).arg(s.num_seeds)
                              .arg(s.progress_ppm / 10000).arg(s.download_rate).arg(s.total_done));
            }
            if (s.state == lt::torrent_status::downloading) {
                int percent = s.progress_ppm / 10000;
                emit progress(percent);
            }
        }

        if (lt::alert_cast<lt::torrent_error_alert>(a)) {
            emit sendLine("tdl error");
            exitBool=true;
            timer->stop();
            emit finished(1);
        }

    }
    emit working(exitBool);
    session.post_torrent_updates();
    //qDebug() << "processLibtorrentEvents";
}
