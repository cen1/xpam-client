/*
Copyright (c) 2013, cen (imbacen@gmail.com)
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met: 

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer. 
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution. 
   
THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#ifndef QUAZIP_STATIC
    #define QUAZIP_STATIC
#endif


#include "QThread"
#include "QJsonArray"
#include "QJsonDocument"
#include "QStringList"
#include "QDir"
#include "QFile"
#include "QCryptographicHash"
#include "QTextStream"
#include "QEventLoop"
#include "QRandomGenerator"

#include "quazip.h"
#include "util.h"
#include "updater.h"
#include "registry.h"
#include "mpq.h"
#include "logger.h"

DlResponse::DlResponse(bool success, QString errorMessage, QByteArray data) : success(success), errorMessage(errorMessage), data(data) {}

bool DlResponse::getSuccess() {
    return this->success;
}

QString DlResponse::getErrorMessage() {
    return this->errorMessage;
}

QByteArray DlResponse::getData() {
    return this->data;
}

/* Types
 * 0 = client
 * 1 = diff w3 patch
 * 2 = full w3 upate
 * 3 = beta
 * 4 = map
 * 5 = quick loader patch
 * 6 = quick loader patch into a freshly extracted W3 (see setW3PathOverride)
 */
Updater::Updater(Config * c, int t, QString w) {
    config=c;
    type=t;
    jsonKey=w;
    mirrorno=0;
    restartNeeded=false;
    downloader=nullptr;
    zippath = config->APPDATA+"\\patch.zip";
}

Updater::~Updater() {

}

void Updater::setW3PathOverride(QString path) {
    w3PathOverride = path;
}

void Updater::startUpdate() {
    /*
     * XPAM CLIENT UPDATE PROCEDURE - DOCUMENTATION
     * 1. Access 3 different update.json mirrors. 2 out of 3 must be the same for the procedure to continue
     * 2. First object is latest stable patch, second object is beta patch. Each patch has current patch version,
     *    4 mirrors to the update zip archive and sha1 hash of the archive. Patches are full, not incremental.
     *    See Other Files->update.json
     * 3. If JSON patch version is bigger than your current in registry, download the archive.
     * 4. If you fail to download from the first mirror, fallback to the second etc
     * 5. When the archive is downloaded, compare the hash
     * 6. Download and extract the archive to %appdata%/Eurobattle.net
     * 7. Open instructions.txt and execute the commands
     * 8. COMMANDS
     *    MOVE <from> <to EUROPATH | W3PATH | W3PATH_126 | W3PATH_128 | W3PATH_129 | MAPPATH | MAPPATH_126> //always overwrite (W3PATH = active version's install)
     *    <from> may end in .126/.128/.129/.w3 to disambiguate same-named bundle files;
     *    the marker is stripped from the installed name for W3PATH* targets
     *    DELETE <filename> <location EUROPATH | W3PATH | MAPPATH>                //deletes a file
     *
     * 9. Cleanup %appdata$ after update
     * 10. If instructions.txt included a file called newxpam.exe then start update.bat and exit app.
     *     Update.bat removes xpam.exe and renames newxpam.exe (if it exists). Then starts xpam.exe
     *
     *
     * UPLOAD INSTRUCTIONS
     * -Google Drive: make sure you mark as public
     */
    if (downloader!=nullptr) {
        emit sendLine("FORBIDDEN RESTART");
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    DlResponse dlr1=simpleDl(config->json1);
    DlResponse dlr2=simpleDl(config->json2);
    DlResponse dlr3=simpleDl(config->json3);

    int failures = 0;
    if (!dlr1.getSuccess()) {
        emit sendLine(dlr1.getErrorMessage());
        failures++;
    }
    if (!dlr2.getSuccess()) {
        emit sendLine(dlr2.getErrorMessage());
        failures++;
    }
    if (!dlr3.getSuccess()) {
        emit sendLine(dlr3.getErrorMessage());
        failures++;
    }

    if (failures>=2) {
        emit sendLine("2 or more failures when trying to fetch update metadata, there might be issue with update servers");
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    QByteArray j1=dlr1.getData();
    QByteArray j2=dlr2.getData();
    QByteArray j3=dlr3.getData();

    if ((j1.isEmpty() && j2.isEmpty()) || (j1.isEmpty() && j3.isEmpty()) || (j2.isEmpty() && j3.isEmpty())) {
        emit sendLine("Update info is empty. Update servers are down or there might be a problem with your internet connection");
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    QCryptographicHash h1(QCryptographicHash::Sha1);
    h1.addData(j1);
    QString sh1(h1.result().toHex());
    emit sendLine("Hash 1 is: "+sh1);
    h1.reset();
    h1.addData(j2);
    QString sh2(h1.result().toHex());
    emit sendLine("Hash 2 is: "+sh2);
    h1.reset();
    h1.addData(j3);
    QString sh3(h1.result().toHex());
    emit sendLine("Hash 3 is: "+sh3);

    if (j1==j2){
        jsonba=j1;
    }
    else if (j1==j3){
        jsonba=j1;
    }
    else if (j2==j3){
        jsonba=j2;
    }
    else {
        emit sendLine("Update info mismatch.");
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    int setResult = setCurrentPlusOneJson();
    if (setResult==0){
        //Up to date client
        Logger::log("Client is up to date", config);
        emit updateFinished(restartNeeded, true, true, false, type);
        return;
    }
    else if (setResult==2){
        //No W3 patch found
        Logger::log("No W3 patch found to dl", config);
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    latestVersion = qRound(real.value("version").toDouble());
    if (type==0 || type==3) {
        emit sendLine("Local version: "+QString::number(config->PATCH)+" Incremental version: "+QString::number(latestVersion));
    }

    //Tell splash screen to hide, only taken into account if it is a startup update
    //This means that we have an update so it'd be nice to see the progress
    if (type==3) emit hideSplashScreen();

    //Only the mirrors the json actually carries. A missing or empty key used to end up in
    //the list as an empty url and was handed to the downloader like a real one, costing a
    //retry and reporting a download error for a mirror that was never published.
    foreach (const QString &key, QStringList({"mirror1", "mirror2", "mirror3", "mirror4"})) {
        QString mirror = real.value(key).toString();
        if (!mirror.isEmpty()) mirrors << mirror;
    }

    if (mirrors.isEmpty()) {
        emit sendLine("No download mirrors are published for this patch. Aborting the update");
        emit updateFinished(restartNeeded, false, false, false, type);
        return;
    }

    QString mirrorUrl = mirrors[mirrorno];
    if (type==2) {
        int mn = getRandomMirror();
        mirrorUrl = mirrors.at(mn);
        emit sendLine("Downloading from random: mirror "+(QString::number(mn))+" ("+mirrorUrl+")");
    }
    else {
        emit sendLine("Downloading from: mirror "+(QString::number(mirrorno))+" ("+mirrorUrl+")");
    }

    QUrl url(mirrorUrl);

    dlthread = new QThread();
    downloader=new Downloader(url, config);
    downloader->moveToThread(dlthread);

    QObject::connect(dlthread, SIGNAL(started()), downloader, SLOT(startDl()));
    QObject::connect(downloader, SIGNAL(progress(qint64,qint64)), this, SLOT(receiveProgress(qint64,qint64)));
    QObject::connect(downloader, SIGNAL(sendInfo(QString)), this, SIGNAL(sendLine(QString)));
    QObject::connect(downloader, SIGNAL(finisheddl()), this, SLOT(receiveFinishdl()));

    QObject::connect(downloader, SIGNAL(finisheddl()), dlthread, SLOT(quit()));
    QObject::connect(downloader, SIGNAL(finisheddl()), downloader, SLOT(deleteLater()));
    QObject::connect(dlthread, SIGNAL(finished()), dlthread, SLOT(deleteLater()));

    progressTime = QElapsedTimer();
    progressTime.start();

    dlthread->start();
}

/*
 * Extracts patch.zip
 */
bool Updater::extractZip() {

    Logger::log("1", config);
    emit sendLine("...");
    QuaZip zip(zippath);
    zip.open(QuaZip::mdUnzip);

    if (zip.isOpen()) {
        for (bool f = zip.goToFirstFile(); f; f=zip.goToNextFile()) {

            QString filePath = zip.getCurrentFileName();
            QuaZipFile zFile(zip.getZipName(), filePath);
            qDebug() << filePath;

            if (zFile.open(QIODevice::ReadOnly)) {
                qint64 size=zFile.size();
                char * buffer = (char *)malloc(size);
                qint64 ret = zFile.read(buffer, size);
                zFile.close();

                emit sendLine("Extracting "+filePath+" ("+QString::number(size)+") read "+QString::number(ret)+"-"+QString::number(sizeof(buffer)));

                if (QFile::exists(config->APPDATA+"\\"+filePath)) QFile::remove(config->APPDATA+"\\"+filePath);

                QFile dstFile(config->APPDATA+"\\"+filePath);

                (void)dstFile.open(QIODevice::WriteOnly);
                if (dstFile.isOpen()){
                    dstFile.write(buffer, size);
                    dstFile.close();
                    free(buffer);
                }
                else {
                    emit sendLine("Could not extract file "+filePath+" "+dstFile.errorString());
                    free(buffer);
                    return false;
                }
            }
            else {
                qDebug() << "Failed to open zipped file";
                return false;
            }
        }
    }
    else {
        emit sendLine("Could not open the zip file");
        return false;
    }
    zip.close();

    //cleanup
    QFile::remove(zippath);

    emit sendLine("...");
    return true;
}

bool Updater::instructions() {
    //read instructions.txt and execute
    /*
     * MOVE, DELETE or ICONS
     * Filename
     * EUROPATH, GPROXYPATH, SOUNDPATH, W3PATH, W3PATH_126, W3PATH_128, W3PATH_129, MAPPATH, MAPPATH_126
    */
    QFile inst(config->APPDATA+"\\instructions.txt");
    if (inst.open(QIODevice::ReadOnly)) {
        QTextStream in(&inst);
        while (!in.atEnd()) {
            QString line = in.readLine();
            QStringList l = line.split(" ");
            QString midParam=Util::getMiddleParam(l);

            //emit sendLine("Instruction: <"+l.first()+"> <"+midParam+"> <"+l.last()+">");

            QString dstPath;
            if      (l.last()=="EUROPATH") dstPath=config->EUROPATH;
            else if (l.last()=="GPROXYPATH") dstPath=config->GPROXYPATH;
            else if (l.last()=="W3PATH") dstPath=config->getCurrentW3Path();
            else if (l.last()=="W3PATH_126") dstPath=config->W3PATH_126;
            else if (l.last()=="W3PATH_128") dstPath=config->W3PATH_128;
            else if (l.last()=="W3PATH_129") dstPath=config->W3PATH_129;
            else if (l.last()=="MAPPATH") dstPath=config->DOCMAPPATHDL;
            else if (l.last()=="MAPPATH_126") dstPath=config->MAPPATH_126DL;
            else if (l.last()=="SOUNDPATH") dstPath=config->SOUNDPATH;
            else if (l.last()=="APPDATA_BNET_CACHE") dstPath=config->APPDATA_BNET_CACHE;
            else if (l.last()=="APPDATA_BNET_DOWNLOADS") dstPath=config->APPDATA_BNET_DOWNLOADS;

            if (!w3PathOverride.isEmpty() && l.last().startsWith("W3PATH")) dstPath=w3PathOverride;

            if (l[0]=="MOVE") {

                //Files bound for a game folder may carry a variant marker in the bundle;
                //they are read under the shipped name but installed under the plain one
                QString dstFile = l.last().startsWith("W3PATH")
                                  ? Util::stripVariantSuffix(midParam) : midParam;

                //Skip cdkey files if they exist in destination
                if (midParam=="roc.w3k" || midParam=="tft.w3k") {
                    QFile cdkey(dstPath+"/"+dstFile);
                    if (cdkey.exists()) {
                        continue;
                    }
                }

                QFile from(config->APPDATA+"\\"+midParam);
                if (QFile::exists(dstPath+"\\"+dstFile)) QFile::remove(dstPath+"\\"+dstFile);

                //check if destination folder exists
                if(l.last()=="MAPPATH" || l.last()=="MAPPATH_126" || l.last()=="GPROXYPATH")
                {
                    if (!QDir().exists(dstPath))
                        QDir().mkdir(dstPath);
                }

                emit sendLine("Moving to "+dstPath+"\\"+dstFile);
                if (!from.rename(dstPath+"\\"+dstFile)) {
                    emit sendLine("Could not move file "+from.fileName()+" to "+dstPath+"\\"+dstFile+" -- "+from.errorString());
                    return false;
                }
                if (midParam=="newxpam.exe") restartNeeded=true;
            }
            else if (l[0]=="DELETE") {
                emit sendLine("Deleting "+midParam);

                QFile::remove(dstPath+"\\"+midParam);
            }
            else if (l[0]=="ICONS") {
                if (!updateMPQ(dstPath)) {
                    emit sendLine("Failed to update icons. Please contact Technical Support");
                    return false;
                }
                QFile::remove(config->APPDATA+"\\icons.txt");
            }
        }
    }
    else {
        emit sendLine("Could not open instructions file");
        return false;
    }
    inst.close();

    //cleanup appdata
    QFile::remove(config->APPDATA+"\\instructions.txt");

    emit sendLine("...");
    return true;
}

bool Updater::updateMPQ(QString w3path)
{
    emit sendLine("Updating MPQ with custom icons");
    //O = open
    //d = delete file
    //f = flush
    //a = add from to
    //C = close
    //exit
    Mpq mpq;
    QFile inputFile(config->APPDATA+"\\icons.txt");
    if (inputFile.open(QIODevice::ReadOnly)) {
        QTextStream in(&inputFile);
        while (!in.atEnd()) {
            QString line = in.readLine();
            QStringList l = line.split(" ");

            if (l[0]=="O") {
                if (mpq.open(w3path+"\\"+l[1])==false) {
                    emit sendLine(Util::getLastErrorMsg()+config->getCurrentW3Path()+"\\"+l[1]);
                    return false;
                }
            }
            else if(l[0]=="d") {
                mpq.removeFile(l[1]);
            }
            else if(l[0]=="f") {

            }
            else if(l[0]=="a") {
                QFile f(config->APPDATA+"\\"+l[1]);
                (void)f.open(QIODevice::ReadOnly);
                QByteArray ba;
                ba = f.readAll();
                DWORD size=ba.size();
                emit sendLine(l[2]+" ("+QString::number(size)+")");

                if (size==0) return false;
                if (mpq.createFile(l[2], size)==false) {
                    emit sendLine(Util::getLastErrorMsg());
                    return false;
                }
                if (mpq.writeFile(ba)==false) {
                    emit sendLine(Util::getLastErrorMsg());
                    return false;
                }
                if (mpq.finishWriteFile()==false) {
                    emit sendLine(Util::getLastErrorMsg());
                    return false;
                }
                f.close();
                QFile::remove(config->APPDATA+"\\"+l[1]);
            }
            else if(l[0]=="c") {
                emit sendLine("Closing mpq");
                mpq.close();
            }
            else if(l[0]=="exit") {
                emit sendLine("End of icons.txt instruction file");
                inputFile.close();
                return true;
            }
        }
    }
    else {
        emit sendLine("Could not open file icons.txt");
        return false;
    }
    emit sendLine("Something went terribly wrong...");
    return false;
}

// Receives download progress from downloader
// We use a timer so we don't waste cycles
void Updater::receiveProgress(qint64 bytesReceived, qint64 bytesTotal) {
    //emit sendLine("Slot activated "+QString::number(bytesReceived));
    if (progressTime.elapsed() > 200 && bytesTotal != -1) {
        int percents = qRound((((float)bytesReceived/(float)bytesTotal)*100.0));
        emit modifyLastLine("("+QString::number(bytesReceived)+" Bytes / "+QString::number(bytesTotal)+" Bytes) -- "+QString::number(percents)+"%");

        progressTime.restart();
    }
}

void Updater::receiveFinishdl() {

    //Check hash
    Logger::log("Checking file hash...", config);
    emit sendLine("Checking file hash...");

    bool hashok=false;
    QString sha1="unknown";

    QFile fz(zippath);
    if (fz.exists() && fz.size()!=0) {

        QCryptographicHash crypto(QCryptographicHash::Sha1);
        (void)fz.open(QFile::ReadOnly);
        while(!fz.atEnd()){
          crypto.addData(fz.read(8192));
        }
        QByteArray hash = crypto.result();
        sha1 = QString(hash.toHex());
        if (sha1==real.value("sha1").toString()) {
            hashok=true;
        }
        fz.close();
    }
    else {
        emit sendLine("Error with download, could not open result file.");
        Logger::log("Error with download, could not open result file.", config);
    }

    //Data is empty or hash mismatch
    if (!hashok) {
        if (mirrorno >= (int)mirrors.size()-1) {
            emit sendLine("All mirrors failed. Aborting the update");
            emit updateFinished(restartNeeded, false, false, false, type);
            return;
        }
        emit sendLine("Remote checksum: "+real.value("sha1").toString()+"; Local checksum: "+sha1);
        emit sendLine("There was an error downloading the update files. Trying another mirror");
        mirrorno++;

        QString mirrorUrl = mirrors[mirrorno];
        if (type==2) {
            int mn = getRandomMirror();
            mirrorUrl = mirrors.at(mn);
            emit sendLine("Downloading from random: mirror "+(QString::number(mn))+" ("+mirrorUrl+")");
        }
        else {
            emit sendLine("Downloading from: mirror "+(QString::number(mirrorno))+" ("+mirrorUrl+")");
        }

        QUrl url(mirrorUrl);

        downloader=new Downloader(url, config);
        dlthread = new QThread();
        downloader->moveToThread(dlthread);

        QObject::connect(dlthread, SIGNAL(started()), downloader, SLOT(startDl()));
        QObject::connect(downloader, SIGNAL(progress(qint64,qint64)), this, SLOT(receiveProgress(qint64,qint64)));
        QObject::connect(downloader, SIGNAL(sendInfo(QString)), this, SIGNAL(sendLine(QString)));
        QObject::connect(downloader, SIGNAL(finisheddl()), this, SLOT(receiveFinishdl()));

        QObject::connect(downloader, SIGNAL(finisheddl(QByteArray)), dlthread, SLOT(quit()));
        QObject::connect(downloader, SIGNAL(finisheddl(QByteArray)), downloader, SLOT(deleteLater()));
        QObject::connect(dlthread, SIGNAL(finished()), dlthread, SLOT(deleteLater()));

        dlthread->start();
    }
    else {
        //Download was OK
        Logger::log("Extracting zip", config);
        emit sendLine("File hash OK. Extracting update ZIP...");

        if (!extractZip()){
            emit sendLine("Extraction process failed. Aborting update");
            emit updateFinished(restartNeeded, false, false, false, type);
            return;
        }
        if (!instructions()){
            emit sendLine("Instruction process failed. Aborting update");
            emit updateFinished(restartNeeded, false, false, false, type);
            return;
        }
        //Change registry version
        if (type==0 || type==3) {
            if (!Registry::setPatchVersion(latestVersion)){
                emit sendLine("Error changing current version in registry. Aborting update");
                return;
            }
            //Change config
            config->PATCH=Registry::getPatchVersion();

            QFile f(config->EUROPATH+"\\changelog.txt");
            (void)f.open(QFile::ReadOnly);
            if (f.isOpen()) {
                QString changelog(f.readAll());
                emit sendLine(changelog);
                f.close();
            }

            emit sendLine("...");

            //Check if an even newer (incremental) update exists
            emit sendLine("Checking if there is an even newer patch...");
            if (setCurrentPlusOneJson()==1) { //if next patch exists
                restartNeeded=true; //client will restart and then do the next incremental update
            }
        }

        //Successful update
        emit updateFinished(restartNeeded, true, false, false, type);
    }
}

int Updater::setCurrentPlusOneJson() {
    QJsonDocument json = QJsonDocument::fromJson(jsonba);
    QJsonObject obj=json.object();
    QJsonValue value;

    if (type==3) {
        emit sendLine("Requested patch: beta");
        QString key = "beta";
        QStringList keys = obj.keys();

        if (!keys.contains(key)) {
            emit sendLine("No beta patch exists. Xpam is up to date");
            return 0;
        }
        value=obj.value("beta");
        real=value.toObject();
        if (qRound(real.value("version").toDouble()) <= config->PATCH) {
            emit sendLine("Beta patch is current. Xpam is up to date");
            return 0;
        }
    }
    else if (type==1 || type==2) {
        //Full or partial W3 update
        emit sendLine("Requested patch: full or quick W3 update");
        QString key = jsonKey;
        QStringList keys = obj.keys();

        if (!keys.contains(key)) {
            emit sendLine("No W3 patch exists.");
            return 2;
        }
        value=obj.value(jsonKey);
        real=value.toObject();
    }
    else if (type==4) {
        //Map download
        emit sendLine("Requested patch: map download: "+jsonKey);

        //Key here means map name in maps array!
        QString key = jsonKey;

        QJsonValue value = obj.value("maps");
        QJsonArray maps = value.toArray();

        bool found = false;
        foreach (const QJsonValue & v, maps) {
            QJsonObject obj = v.toObject();
            if (obj.value("name").toString()==key) {
                found = true;
                real=v.toObject();
            }
        }

        if (!found) {
            emit sendLine("No map exists on download server.");
            return 2;
        }
    }
    else if (type==5 || type==6) {
        //Loader quick patch
        emit sendLine("Requested patch: loader fix "+jsonKey);

        if (obj.contains(jsonKey)) {
            QJsonValue value = obj.value(jsonKey);

            real = value.toObject();
        }
        else {
            //No quick loader patch published for this version (e.g. a new/experimental
            //W3 version). Treat it as "nothing to do" and continue gracefully instead
            //of failing the whole updater.
            emit sendLine("No quick loader patch available for "+jsonKey+", skipping.");
            return 0;
        }
    }
    else {
        emit sendLine("Requested patch: stable");
        int incremental=config->PATCH+1;
        QString key = QString::number(incremental);
        QStringList keys = obj.keys();

        if (!keys.contains(key)) {
            emit sendLine("No newer patch exists. Xpam is up to date");
            return 0;
        }
        value=obj.value(key);
        real=value.toObject();
    }
    return 1;
}

DlResponse Updater::simpleDl(QUrl url) {
    QNetworkAccessManager nam;
    QNetworkRequest request(url);
    request.setTransferTimeout(5000);
    QNetworkReply * reply = nam.get(request);

    QEventLoop loop;
    connect(reply, SIGNAL(finished()), &loop, SLOT(quit()));
    loop.exec();

    if (reply->error() == QNetworkReply::NoError) {
        QByteArray ba(reply->readAll());
        reply->deleteLater();
        return DlResponse(true, "", ba);
    }
    else {
        QByteArray ba;
        reply->deleteLater();
        return DlResponse(false, "Error for url " + url.toString() + ", error: " + reply->errorString(), ba);
    }
}

DlResponse Updater::getUpdateJson(Config * config) {

    DlResponse dlr1=simpleDl(config->json1);
    DlResponse dlr2=simpleDl(config->json2);
    DlResponse dlr3=simpleDl(config->json3);

    if (dlr1.getSuccess() && dlr2.getSuccess() && dlr1.getData()==dlr2.getData()) {
        return dlr1;
    }
    else if (dlr1.getSuccess() && dlr3.getSuccess() && dlr1.getData()==dlr3.getData()){
        return dlr1;
    }
    else if (dlr2.getSuccess() && dlr3.getSuccess() && dlr2.getData()==dlr3.getData()){
        return dlr2;
    }

    if (!dlr1.getSuccess()) {
        return dlr1;
    }
    else if (!dlr2.getSuccess()) {
        return dlr2;
    }
    else {
        return dlr3;
    }
}

QString Updater::moveToDocuments(Config *config) {

    QStringList folders;
    folders << "Ai Scripts";
    folders << "Campaigns";
    folders << "Errors";
    folders << "Maps";
    folders << "Replay";
    folders << "ScreenShots";
    folders << "Scripts";
    folders << "Strings";
    folders << "Logs";

    QString log="";

    QDir w3doc(config->DOCPATH);
    if (!w3doc.exists()) {
        w3doc.mkpath(".");
    }

    QDir dir;

    for (int i = 0; i < folders.size(); ++i) {
        boolean moved = dir.rename(config->getCurrentW3Path()+"\\"+folders.at(i), config->DOCPATH+"/"+folders.at(i));

        log+="<br />"+config->getCurrentW3Path()+"\\"+folders.at(i)+" -> "+config->DOCPATH+"/"+folders.at(i);
        if (moved) {
            log+=" (MOVED)";
        }
        else {
            log+=" (FAILED)";
            QDir newdir(config->DOCPATH+"//"+folders.at(i));
            if (!newdir.exists()) {
                newdir.mkpath(".");
                log+=" (created new empty folder)";
            }
        }
    }
    return log;
}

void Updater::replaceCDKeys(Config *config) {
       QFile roc(config->getCurrentW3Path()+"\\roc.w3k");
       if (!roc.exists()) {
           QFile rocNew(config->getCurrentW3Path()+"\\roc.w3k.new");
           if (rocNew.exists()) {
               rocNew.rename(config->getCurrentW3Path()+"\\roc.w3k");
           }
       }

       QFile tft(config->getCurrentW3Path()+"\\tft.w3k");
       if (!tft.exists()) {
           QFile tftnew(config->getCurrentW3Path()+"\\tft.w3k.new");
           if (tftnew.exists()) {
               tftnew.rename(config->getCurrentW3Path()+"\\tft.w3k");
           }
       }
}

void Updater::renamePatchMpqForLatestW3(Config *config) {
    //War3Patch.mpq was renamed to War3Mod.mpq as of 1.28.2. Applies to the modern
    //installs (1.28 and 1.29) only; a 1.26 install legitimately ships War3Patch.mpq.
    QStringList modernPaths = { config->W3PATH_128, config->W3PATH_129 };
    for (const QString &p : modernPaths) {
        if (p=="") continue;
        QFile modMpq(p+"\\War3Mod.mpq");
        if (!modMpq.exists()) {
            QFile patchMpq(p+"\\War3Patch.mpq");
            if (patchMpq.exists()) {
                patchMpq.copy(p+"\\War3Mod.mpq");
            }
        }
    }
}

void Updater::cancelUpdate() {
    this->downloader->reply->abort();
    this->downloader->deleteLater();
    emit sendLine("Update ABORTED BY USER");
    emit updateFinished(false, true, true, true, type);
}

int Updater::getRandomMirror() {

    QString mirrorsTried="";
    for (int i=0; i<this->usedMirrors.size(); i++) {
        mirrorsTried+=QString::number(this->usedMirrors.at(i))+"..";
    }
    if (mirrorsTried=="") {
        emit sendLine("Mirrors tried so far: none");
    }
    else {
        emit sendLine("Mirrors tried so far: "+mirrorsTried);
    }

    //bounded() is half open, so the range has to be the mirror count to reach the last one.
    //With a fixed range of 3 the fourth mirror was never picked, and once all of the reachable
    //ones had been tried the loop below had nothing left to find and spun forever.
    int high=(int)this->mirrors.size();
    int low=0;
    if (this->usedMirrors.size() >= this->mirrors.size()) {
        emit sendLine("Every mirror has been tried already");
        return high-1;
    }

    int mirrorNo = QRandomGenerator::global()->bounded(low, high);
    while (this->usedMirrors.contains(mirrorNo)) {
        mirrorNo = QRandomGenerator::global()->bounded(low, high);
    }
    //Does not contain
    this->usedMirrors.append(mirrorNo);

    emit sendLine("Picked random mirror: "+QString::number(mirrorNo));
    return mirrorNo;
}
