#ifndef INSTALLMANIFEST_H
#define INSTALLMANIFEST_H

#include <QString>

/*
 * Record of what Eurobattle.net put outside its own folder, read by xpam-uninstaller.
 *
 * The installer writes it at the end of a successful install and the client appends to it
 * whenever it adds something to a Warcraft III folder later (loader patches, realms.ini, ...).
 * Everything inside EUROPATH needs no record, the uninstaller removes that folder as a whole.
 *
 * File: EUROPATH\uninstall\installed.txt, UTF-8, one entry per line, tab separated, paths
 * absolute with forward slashes. Lines starting with # are comments.
 *   file <path>             delete it
 *   dir  <path>             remove it if it is empty (after all files are gone)
 *   mpq  <path> <backup>    put the backup copy back, or delete the archive when backup is "-"
 *
 * An entry is only added once (paths compare case-insensitively). For mpq that means the
 * first record wins: the backup taken before we ever touched the archive is the original,
 * a later install or update must not replace it with an already patched copy.
 *
 * The same file is kept in xpam-installer and xpam-client; keep them identical.
 */
namespace InstallManifest {
    QString filePath(const QString &europath);

    bool contains(const QString &europath, const QString &kind, const QString &target);

    //Appends the entry unless it is already recorded. Returns false only on a write error.
    bool add(const QString &europath, const QString &kind, const QString &target, const QString &extra = QString());

    //Call before modifying the archive at mpqPath. The first time a path is seen, its current
    //content is copied to EUROPATH\uninstall\mpq_<n>\ and recorded as the original, or, when
    //it does not exist or holds nothing worth keeping (originalUsable false), recorded as ours
    //to delete. Later calls for the same path change nothing. Returns false if the backup
    //could not be made.
    bool recordMpq(const QString &europath, const QString &mpqPath, bool originalUsable = true);
}

#endif // INSTALLMANIFEST_H
