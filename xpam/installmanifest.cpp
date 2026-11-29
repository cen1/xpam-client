#include "installmanifest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTextStream>

//See installmanifest.h. Kept identical in xpam-installer and xpam-client.

static QString normalize(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

static QStringList readLines(const QString &europath)
{
    QStringList lines;
    QFile f(InstallManifest::filePath(europath));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return lines;
    QTextStream in(&f);
    while (!in.atEnd()) lines << in.readLine();
    return lines;
}

QString InstallManifest::filePath(const QString &europath)
{
    return normalize(europath) + "/uninstall/installed.txt";
}

bool InstallManifest::contains(const QString &europath, const QString &kind, const QString &target)
{
    QString t = normalize(target);
    for (const QString &line : readLines(europath)) {
        QStringList f = line.split('\t');
        if (f.size() >= 2 && f[0] == kind && f[1].compare(t, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

bool InstallManifest::add(const QString &europath, const QString &kind, const QString &target, const QString &extra)
{
    if (contains(europath, kind, target)) return true;

    QString path = filePath(europath);
    QDir().mkpath(QFileInfo(path).absolutePath());
    bool isNew = !QFile::exists(path);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) return false;
    QTextStream out(&f);
    if (isNew) out << "# Eurobattle.net install manifest v1, read by the uninstaller. See installmanifest.h\n";
    out << kind << '\t' << normalize(target);
    if (!extra.isEmpty()) out << '\t' << extra;
    out << '\n';
    return true;
}

bool InstallManifest::recordMpq(const QString &europath, const QString &mpqPath, bool originalUsable)
{
    if (contains(europath, "mpq", mpqPath)) return true;

    if (!originalUsable || !QFile::exists(mpqPath)) return add(europath, "mpq", mpqPath, "-");

    //Next free backup slot; one per archive, so several W3 folders never share one
    QString base = normalize(europath) + "/uninstall/mpq_";
    int n = 1;
    while (QDir(base + QString::number(n)).exists()) n++;
    QString dir = base + QString::number(n);
    QString backup = dir + "/" + QFileInfo(mpqPath).fileName();

    if (!QDir().mkpath(dir) || !QFile::copy(mpqPath, backup)) return false;
    return add(europath, "mpq", mpqPath, backup);
}
