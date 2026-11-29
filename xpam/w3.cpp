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

#include "w3.h"
#include <QProcess>
#include <QThread>
#include <QDebug>
#include <QFile>
#include <QDir>
#include "winutils.h"
#include "logger.h"
#include "registry.h"
#include "installmanifest.h"

const QString W3::W3_126="126";
const QString W3::W3_LATEST="LATEST";

//W3TrueWidescreen (https://github.com/Hr0ffT/W3TrueWidescreen) is an unstretched widescreen
//mod for 1.26a. Mss32.dll (Miles) globs the game folder for *.mix on its own and loads every
//match, and the mod has no off switch of its own: its ini defaults every option to on, so an
//emptied or deleted ini makes it more active, not less. Presence of the file is therefore the
//only on/off switch, and disabling means parking it under a name Miles does not glob.
//".off" rather than a ".mix.disabled" suffix on purpose: Windows wildcard matching also tests
//8.3 short names, where an extension merely starting with "mix" can still match *.mix.
const QString W3::TWS_MIX="W3TrueWidescreen.mix";
const QString W3::TWS_MIX_OFF="W3TrueWidescreen.off";
const QString W3::TWS_INI="W3TrueWidescreen.ini";

QString W3::getInstalledVersion(Config * config) {
    QString exename = config->getCurrentW3Exename()+"."+W3_LATEST;
    QString fullPath = config->getCurrentW3Path()+"\\"+exename;
    if (!QFile::exists(fullPath)) {
        fullPath = config->getCurrentW3Path()+"\\"+config->getCurrentW3Exename();
    }
    Logger::log(fullPath, config);
    QString w3version = Winutils::getFileVersion(fullPath);
    if (w3version=="1.0.0.1") {
        //Pre 1.28.4
        fullPath = config->getCurrentW3Path()+"\\war3.exe";
        w3version = Winutils::getFileVersion(fullPath);
    }
    return w3version;
}

//True if either name is present, i.e. the mod is in the folder at all. Users without it
//installed must not see errors from the option, since the client never ships the files.
bool W3::trueWidescreenInstalled(Config * config) {
    QString dir = config->getW3Path(config->W3_KEY_126);
    if (dir=="") return false;
    return QFile::exists(dir+"/"+TWS_MIX) || QFile::exists(dir+"/"+TWS_MIX_OFF);
}

bool W3::trueWidescreenEnabled(Config * config) {
    QString dir = config->getW3Path(config->W3_KEY_126);
    if (dir=="") return false;
    return QFile::exists(dir+"/"+TWS_MIX);
}

//Brings the 1.26 folder in line with "enable". Returns false and fills err only when the
//requested state could not be reached; already being in it is a no-op success.
bool W3::setTrueWidescreen(Config * config, bool enable, int menuLayout, QString &err) {
    QString dir = config->getW3Path(config->W3_KEY_126);
    if (dir=="") {
        err="Warcraft III 1.26 folder is not set";
        return false;
    }
    QString active = dir+"/"+TWS_MIX;
    QString parked = dir+"/"+TWS_MIX_OFF;

    //Both names present means an update dropped a fresh .mix next to a parked one. The .mix
    //is the newer file, so throw the parked copy away instead of resurrecting it later.
    if (QFile::exists(active) && QFile::exists(parked) && !QFile::remove(parked)) {
        err="Could not remove "+parked;
        return false;
    }

    if (enable) {
        if (!QFile::exists(active)) {
            if (!QFile::exists(parked)) {
                err=TWS_MIX+" is missing from the Warcraft III 1.26 folder";
                return false;
            }
            if (!QFile::rename(parked, active)) {
                err="Could not rename "+parked+" to "+active;
                return false;
            }
        }
        //DracoL1ch's DotA maps carry their own WideScreen option, which this client exposes on
        //the DotA tab. With DotAOriginal=0 the mod patches that option out in memory while such
        //a map runs, so our checkbox would silently stop doing anything. =1 keeps it in charge.
        //Written through WinAPI rather than QSettings, which would strip the ini's comments.
        QString ini = QDir::toNativeSeparators(dir+"/"+TWS_INI);
        WritePrivateProfileStringA("W3TrueWidescreen", "DotAOriginal", "1", ini.toLocal8Bit().constData());
        //The user picks between the mod's two sensible menu layouts. 3 (the mod's default) widens
        //the menus unstretched, but on the Battle.net screens it keeps the banner, server logo and
        //panel contents at 4:3 size in the middle of the widened panels (by design, not a bug),
        //which leaves wide empty margins on PvPGN servers. 0 lays the menus out stretched as in
        //the original game. Either way games themselves get the unstretched widescreen view.
        WritePrivateProfileStringA("W3TrueWidescreen", "MenuLayout", QByteArray::number(menuLayout).constData(), ini.toLocal8Bit().constData());
        return true;
    }

    //Nothing to park: the mod is not in the folder, which is already the disabled state
    if (!QFile::exists(active)) return true;
    if (!QFile::rename(active, parked)) {
        err="Could not rename "+active+" to "+parked;
        return false;
    }
    //The parked name is ours, the uninstaller would not know it from the installed .mix
    InstallManifest::add(config->EUROPATH, "file", parked);
    return true;
}

W3::W3(QString w, QString e, QStringList a, Config * c) {
    workdir=w;
    exedir=e;
    args=a;
    config = c;
}

W3::~W3() {

}

void W3::startW3() {
    QProcess p;
    p.setWorkingDirectory(workdir);

    p.start(exedir, args);

    if (!p.waitForStarted()) {
        emit w3Exited();
        return;
    }

    while(true) {
        QThread::sleep(1);
        if (p.state() != QProcess::Running) {
            break;
        }
    }
    emit w3Exited();
    return;
}

void W3::sanityCheck(Config * config) {

    //Add old registries back if they do not exist
    Registry reg;
    QString installPath = reg.getInstallPath();
    if (installPath=="") {
        reg.setInstallPath(config->getCurrentW3Path());
    }
    QString installPathX = reg.getInstallPathX();
    if (installPathX=="") {
        reg.setInstallPathX(config->getCurrentW3Path());
    }

    Logger::log("EUROPATH="+config->EUROPATH, config);
    Logger::log("W3PATH_126="+config->W3PATH_126, config);
    Logger::log("W3PATH_128="+config->W3PATH_128, config);
    Logger::log("W3PATH_129="+config->W3PATH_129, config);
}
