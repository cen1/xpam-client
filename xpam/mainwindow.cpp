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

#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "torrentdownloader.h"
#include "w3extractor.h"
#include "w3downloaddialog.h"
#include "QDir"
#include "registry.h"
#include "util.h"
#include "logger.h"
#include "QProcess"
#include "QThread"
#include "QTextStream"
#include "QClipboard"
#include "QDesktopServices"
#include "gproxy.h"
#include "w3.h"
#include "patcher.h"
#include "updater.h"
#include "config.h"
#include "QMovie"
#include "QObjectList"
#include "QFileDialog"
#include "QTimer"
#include <QFileSystemWatcher>
#include "QSizePolicy"
#include "QJsonDocument"
#include "QJsonArray"
#include "bnethash.h"
#include "rest.h"
#include "livegames.h"
#include "QUrl"

#ifndef WINUTILS_H
    #include "winutils.h"
#endif

W3 * w3=nullptr;         //w3 process
GProxy * gproxy=nullptr;        //gproxy object
Updater * updater=nullptr;      //updater object
TorrentDownloader * tdl=nullptr;

QThread * w3t=nullptr;
QThread * gpt=nullptr;          //gproxy thread
QThread * upt=nullptr;          //updater thread
QThread * tdlt=nullptr;

Config * config=new Config();   //global config

//Maps a UI widget version postfix ("126"/"128"/"129") to the matching W3 mode key
static QString w3KeyForPostfix(const QString &pf) {
    if (pf=="126") return config->W3_KEY_126;
    if (pf=="128") return config->W3_KEY_128;
    return config->W3_KEY_129;
}

//Inverse of w3KeyForPostfix
static QString postfixForW3Key(const QString &key) {
    if (key == config->W3_KEY_126) return "126";
    if (key == config->W3_KEY_128) return "128";
    return "129";
}


MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    ui->tabWidget->setCurrentWidget(ui->tabLauncher);

    isStartupUpdate=true;
    ismax=false;    

    // GProxy options
    connect(ui->checkBox_console, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_chatbuffer, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_debug, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_telemetry, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_autojoin, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));

    connect(ui->checkBox_option_sounds, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_1, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_2, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_3, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_4, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_5, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_6, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_7, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_8, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_9, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_10, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_11, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));
    connect(ui->checkBox_sound_12, SIGNAL(clicked(bool)), this, SLOT(handleCheckBoxGProxy(bool)));

    connect(ui->spinBox_autojoin_delay, SIGNAL(valueChanged(int)), this, SLOT(handleSpinBoxGProxy(int)));
    connect(ui->spinBox_autojoin_gndelay, SIGNAL(valueChanged(int)), this, SLOT(handleSpinBoxGProxy(int)));

    // W3 options (1.28)
    connect(ui->checkBox_windowed_128, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_opengl_128, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_fullscreen_128, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_borderless_128, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_gproxy_128, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));

    // W3 options (1.29)
    connect(ui->checkBox_windowed_129, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_opengl_129, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_fullscreen_129, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_borderless_129, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_gproxy_129, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));

    connect(ui->checkBox_windowed_126, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_opengl_126, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_gproxy_126, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    connect(ui->checkBox_truewidescreen_126, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxClient(bool)));
    //toggled rather than clicked, so the menu choice also follows startup loading and reverts
    connect(ui->checkBox_truewidescreen_126, SIGNAL(toggled(bool)), ui->widget_truewidescreen_menus_126, SLOT(setVisible(bool)));
    connect(ui->radioButton_tws_menus_stretched_126, SIGNAL(clicked(bool)), this, SLOT(handleTrueWidescreenMenus()));
    connect(ui->radioButton_tws_menus_wide_126, SIGNAL(clicked(bool)), this, SLOT(handleTrueWidescreenMenus()));
    connect(ui->checkBox_w3l_126_lobby, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxW3l(bool)));

    //DotA Options
    connect(ui->checkBox_dota_GAMEOPTIONS_WideScreen, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxDota(bool)));

    //Live games tab
    new LiveGames(config, ui, this);

    // XPAM options
    connect(ui->checkBox_updates, SIGNAL(clicked(bool)), this, SLOT(handleCheckboxXpam(bool)));

    // Load XPAM options
    this->initXpamOptions();

    // Load W3 options
    this->initClientOptions();

    //W3TrueWidescreen menu layout, see handleTrueWidescreenMenus
    {
        QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
        bool wide = settings.value(config->W3_KEY_126 + "/truewidescreen_menulayout", "0").toString() == "3";
        ui->radioButton_tws_menus_wide_126->setChecked(wide);
        ui->radioButton_tws_menus_stretched_126->setChecked(!wide);
        ui->widget_truewidescreen_menus_126->setVisible(ui->checkBox_truewidescreen_126->isChecked());
    }

    //The ini files behind these checkboxes can also be changed from outside the client, with
    //the "Open DotA Config in editor" button or any text editor, so watch them rather than
    //only reading on tab change.
    configWatcher = new QFileSystemWatcher(this);
    connect(configWatcher, SIGNAL(fileChanged(QString)), this, SLOT(configFileChanged(QString)));
    watchConfigFile(config->DOTA_CONFIG_PATH);

    // Initiate GProxy options
    this->initGproxyOptions();

#ifdef XPAM_ACCOUNT_LOGIN
    // Authenticate
    this->initLogin();
#endif

    // Clear the update log on every startup
    QFile log(config->EUROPATH+"/xpam.log");
    (void)log.open(QFile::WriteOnly | QFile::Truncate);
    log.close();

    // Set W3 path labels
    if (config->W3PATH_126!="") {
        ui->label_War126Path->setText(config->W3PATH_126);
        ui->label_War126Path->setToolTip(config->W3PATH_126);
    }
    else {
        ui->label_War126Path->setText("NOT SET!");
    }
    if (config->W3PATH_128!="") {
        ui->label_War128Path->setText(config->W3PATH_128);
        ui->label_War128Path->setToolTip(config->W3PATH_128);
    }
    else {
        ui->label_War128Path->setText("NOT SET!");
    }
    if (config->W3PATH_129!="") {
        ui->label_War129Path->setText(config->W3PATH_129);
        ui->label_War129Path->setToolTip(config->W3PATH_129);
    }
    else {
        ui->label_War129Path->setText("NOT SET!");
    }

    changeActiveMode(config->ACTIVE_MODE_KEY);

    updatesEnabled = ui->checkBox_updates->isChecked();

    //Add CD keys if needed
    Logger::log("CD keys", config);
    Updater::replaceCDKeys(config);

    //Rename war3Patch.mpq to war3Mod.mpq as of 1.28.2+
    Logger::log("war3Patch.mpq", config);;
    Updater::renamePatchMpqForLatestW3(config);

    //Sanity checks
    Logger::log("sanity checks", config);;
    W3::sanityCheck(config);

    //Enforce the stored W3TrueWidescreen preference in case an update re-added the .mix
    applyTrueWidescreen(ui->checkBox_truewidescreen_126->isChecked(), false);

    //Prefill map update info
    Logger::log("map updates", config);
    if (updatesEnabled) {
        Logger::log("Prefilling map update info", config);
        DlResponse jsonResponse = Updater::getUpdateJson(config);
        if (jsonResponse.getSuccess()) {
            loadMapEntries(jsonResponse.getData());
        }
        else {
            Logger::log("Failed to fetch map metadata", config);
            Logger::log(jsonResponse.getErrorMessage(), config);
        }
    }

    //Set TFT as default client
    Logger::log("default client", config);
    Registry r;
    r.createEuroKey();
    r.createBlizzKey();
    r.setDefaultTFT();

    //Temporary hacks
    Logger::log("workarounds", config);
    tmpPlumbing();

    //News web
    Logger::log("web", config);
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    QString newsUrl = settings.value("news_url", "https://eurobattle.net/client/news").toString();
    qDebug() << "News URL: " << newsUrl;
    this->ui->mmWebEngineView->load(QUrl(newsUrl));
    this->ui->mmWebEngineView->show();

    //Web link init
    Logger::log("weblink", config);
    setupWebLinkProtoHandlers();

    //Server status
    Logger::log("server status", config);
    showServerStatus();
    this->serverStatusTimer = new QTimer(this);
    connect(this->serverStatusTimer, SIGNAL(timeout()), this, SLOT(showServerStatus()));
    this->serverStatusTimer->start(1000*60*15);

    this->repaint();
}

//Method that is called after client is up to date and ready to be used
void MainWindow::postUpdate() {

    //Launch game
    if (QCoreApplication::arguments().size()>=2) {
        QString arg = QCoreApplication::arguments().at(1);
        Logger::log(arg, config);
        if ("xpam:126"==arg) {
            on_pushButton126_clicked();
        }
        else if ("xpam:128"==arg){
            on_pushButton128_clicked();
        }
        else if ("xpam:129"==arg){
            on_pushButton129_clicked();
        }
    }
}

/**
 * @brief MainWindow::checkModeAvailability
 *
 * @param mode_key The mode key to check
 * @param should_warn_user Will redirect user to Warcraft page and show the alert
 * @return
 */
bool MainWindow::checkModeAvailability(QString modeKey, bool shouldWarnUser) {
    modeKey = config->getCorrectW3Key(modeKey);
    if (config->getW3Path(modeKey) != "") {
        return true;
    }
    if (shouldWarnUser) {
        QString version = config->getW3Version(modeKey);
        status("Please, select the Warcraft " + version + " directory path in order to use this gateway");
        QMessageBox mb(QMessageBox::Critical, "W3 path not set!",
           "Please, select the Warcraft " + version + " directory path in order to use this gateway", QMessageBox::Ok);
        mb.exec();

        // Go to W3 tab and focus the relevant version's path button
        ui->tabWidget->setCurrentWidget(ui->tabW3);
        if (modeKey == config->W3_KEY_126) {
            ui->tabWidgetWarcraft->setCurrentWidget(ui->tabW3_126);
            ui->pushButton_war126Path->setFocus();
        } else if (modeKey == config->W3_KEY_128) {
            ui->tabWidgetWarcraft->setCurrentWidget(ui->tabW3_128);
            ui->pushButton_war128Path->setFocus();
        } else {
            ui->tabWidgetWarcraft->setCurrentWidget(ui->tabW3_129);
            ui->pushButton_war129Path->setFocus();
        }
    }
    return false;
}

bool MainWindow::changeActiveMode(QString modeKey, bool shouldWarnUser) {
    if (!checkModeAvailability(modeKey, shouldWarnUser)) {
        return false;
    }
    config->ACTIVE_MODE_KEY = modeKey;
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue("active_mode", config->ACTIVE_MODE_KEY);
    return true;
}

MainWindow::~MainWindow()
{
    delete ui;
}

//Dota gateway, Start w3 and gproxy, switch version as needed
void MainWindow::on_pushButton126_clicked()
{
    if (changeActiveMode(config->W3_KEY_126, true)) {
        //Start gproxy gateway
        startW3AndGproxy();
    }
}

//GProxy gateway (1.28), Start w3 and optionally gproxy
//1.28 uses the legacy registry "Battle.net Gateways" mechanism (same as 1.26).
void MainWindow::on_pushButton128_clicked()
{
    if (changeActiveMode(config->W3_KEY_128, true)) {
        if (ui->checkBox_gproxy_128->isChecked()) {
            //Regular GProxy relay: game connects to the local GProxy instance
            Registry::setGproxyGateways();
            startW3AndGproxy();
        }
        else {
            Registry::setGateways();
            runW3();
        }
    }
}

//GProxy gateway (1.29), Start w3 and optionally gproxy
//1.29+ uses realms.ini + Misc\bnetGateway index instead of the registry list.
void MainWindow::on_pushButton129_clicked()
{
    if (changeActiveMode(config->W3_KEY_129, true)) {
        Registry::writeRealmsIni(config->W3PATH_129, config->GPROXY_SERVER);
        if (ui->checkBox_gproxy_129->isChecked()) {
            //Regular GProxy relay: game connects to the local GProxy instance
            Registry::setBnetGatewayIndex(5);
            startW3AndGproxy();
        }
        else {
            Registry::setBnetGatewayIndex(4);
            runW3();
        }
    }
}

void MainWindow::startW3AndGproxy() {

    qDebug("Starting W3 and GProxy ");

    //Hard WINAPI checks for w3 and gproxy running, all kind of problems if they are...
    if (Util::isRunning("war3.exe") || Util::isRunning("Warcraft III.exe")) {
        qDebug() << "w3r";
        status("Warcraft III is already running");
        return;
    }
    if (Util::isRunning("gproxy.exe")) {
        qDebug() << "gpr";
        status("GProxy is already running.");
        return;
    }

    QString w3Path;
    QString w3Exename;

    w3Path = config->getCurrentW3Path();
    w3Exename = config->getCurrentW3Exename();

    //Check if gproxy.exe exists and was not deleted by AV
    QFile gproxyFile(config->GPROXYPATH+"/gproxy.exe");
    if (!gproxyFile.exists()) {
        QMessageBox mb(QMessageBox::Critical, "GProxy missing",
           "GProxy.exe is missing from Eurobattle.net folder. Maybe your AV deleted it?", QMessageBox::Ok);
         mb.exec();
         return;
    }
    //Check if w3l.exe exists and was not deleted by AV
    QString w3exe = w3Path+"\\w3l.exe";
    QFile w3lFile(w3exe);
    if (!w3lFile.exists()) {
        QMessageBox mb(QMessageBox::Critical, "W3l missing",
           "w3l.exe is missing from Warcraft III folder. Maybe your AV deleted it?", QMessageBox::Ok);
         mb.exec();
         return;
    }

    //Preloader
    QMovie *movie = new QMovie(":/assets/preloader.gif");
    ui->preloaderLabel1->setMovie(movie);
    ui->preloaderLabel1->movie()->start();

    //Set gproxy gateway as default. Only needed here for 1.26 (DotA gateway calls
    //startW3AndGproxy directly). 1.28 sets it in on_pushButton128_clicked, 1.29 uses
    //realms.ini written in on_pushButton129_clicked.
    if (config->ACTIVE_MODE_KEY == config->W3_KEY_126) {
        Registry::setGproxyGateways();
    }

    QString gpdir=config->GPROXYPATH;
    QString gpexe="\""+gpdir+"\\gproxy.exe\"";
    QString gpmode=(config->ACTIVE_MODE_KEY == config->W3_KEY_126) ? "restricted" : "normal";
    status("Launching GProxy...");
    ui->labelGproxyout->setText("Working directory: "+gpdir);

    // gproxy.exe restricted "server.eurobattle.net" "war3.exe" "D:\local_games\Warcraft III 1.26"
    gproxy=new GProxy(gpdir, gpexe, gpmode, config->GPROXY_SERVER, w3Exename, w3Path);
    gpt=new QThread();

    QObject::connect(gpt, SIGNAL(started()), gproxy, SLOT(readStdout()));
    QObject::connect(gproxy, SIGNAL(gproxyReady(QString)), this, SLOT(gproxyReady(QString)));
    QObject::connect(gproxy, SIGNAL(gproxyExiting(bool)), this, SLOT(gproxyExiting(bool)));
    QObject::connect(gproxy, SIGNAL(sendLine(QString)), this, SLOT(receiveLine(QString)), Qt::QueuedConnection);
    QObject::connect(this, SIGNAL(terminateCurrentGproxyInstance()), gproxy, SLOT(kill()));

    QObject::connect(gproxy, SIGNAL(gproxyExiting(bool)), gpt, SLOT(quit()));
    QObject::connect(gproxy, SIGNAL(gproxyExiting(bool)), gproxy, SLOT(deleteLater()));
    QObject::connect(gpt, SIGNAL(finished()), gpt, SLOT(deleteLater()));

    gproxy->moveToThread(gpt);
    gpt->start();
}

void MainWindow::runW3() {

    //Again, hard WINAPI check
    if (Util::isRunning("war3.exe") || Util::isRunning("Warcraft III.exe")) {
        status("Warcraft III is already running");
        return;
    }
    QString w3dir=config->getCurrentW3Path();
    QString w3exe=w3dir+"/w3l.exe";

    //Check if w3l.exe exists and was not deleted by AV
    QFile w3lFile(w3exe);
    if (!w3lFile.exists()) {
        QMessageBox mb(QMessageBox::Critical, "W3l missing",
           "w3l.exe is missing from Warcraft III folder. Maybe your AV deleted it?", QMessageBox::Ok);
         mb.exec();
         return;
    }

    status("Launching Warcraft III...");

    QStringList list;
    QString pf = postfixForW3Key(config->ACTIVE_MODE_KEY);
    QCheckBox *cbWindowed = findChild<QCheckBox *>("checkBox_windowed_" + pf);
    QCheckBox *cbFullscreen = findChild<QCheckBox *>("checkBox_fullscreen_" + pf);
    QCheckBox *cbOpengl = findChild<QCheckBox *>("checkBox_opengl_" + pf);
    //Display modes are exclusive, so at most one of them contributes arguments here.
    //Borderless passes nothing on purpose: windowed fullscreen is W3's own default
    //since 1.28 and no argument selects it explicitly before 1.31 (-windowmode).
    if (cbWindowed && cbWindowed->isChecked()) list << "-windowed";
    if (cbFullscreen && cbFullscreen->isChecked()) list << "-nativefullscr";
    if (cbOpengl && cbOpengl->isChecked()) list << "-opengl";

    w3=new W3(w3dir, w3exe, list, config);
    w3t=new QThread();
    w3->moveToThread(w3t);

    QObject::connect(w3t, SIGNAL(started()), w3, SLOT(startW3()));
    QObject::connect(w3, SIGNAL(w3Exited()), this, SLOT(w3Exited()));

    QObject::connect(w3, SIGNAL(w3Exited()), w3t, SLOT(quit()));
    QObject::connect(w3, SIGNAL(w3Exited()), w3, SLOT(deleteLater()));
    QObject::connect(w3t, SIGNAL(finished()), w3t, SLOT(deleteLater()));

    w3t->start();
}

//Start w3 when gproxy emits READY state
void MainWindow::gproxyReady(QString w3Exename) {
    ui->labelGproxyout->setText("EMITTED");
    Logger::log("GProxy is ready", config);

    runW3();

    ui->preloaderLabel1->movie()->stop();
}

void MainWindow::gproxyExiting(bool killedForcefully) {
    qDebug("GProxy exited nicely");
    if (killedForcefully) {
        qDebug("GProxy closed forcefully");
    }
    status("GProxy has closed");
}

void MainWindow::receiveLine(QString line)
{
    ui->labelGproxyout->setText(line);
    if (line=="[GPROXY] Detected W3 as running")
    {
        if (ui->preloaderLabel1->movie()!=0)
        {
            ui->preloaderLabel1->movie()->stop();
            ui->preloaderLabel1->movie()->deleteLater();
        }
        ui->preloaderLabel1->setText(QString("✓"));
        ui->preloaderLabel1->setStyleSheet("color: green");
    }
    else if (line=="GProxy process exited")
    {
        if (ui->preloaderLabel1->movie()!=0)
        {
            ui->preloaderLabel1->movie()->stop();
            ui->preloaderLabel1->movie()->deleteLater();
        }
        ui->preloaderLabel1->setText(QString("x"));
        ui->preloaderLabel1->setStyleSheet("color: red");
    }
    else if (line=="Received the EXIT signal")
    {
        if (ui->preloaderLabel1->movie()!=0)
        {
            ui->preloaderLabel1->movie()->stop();
            ui->preloaderLabel1->movie()->deleteLater();
        }
        ui->preloaderLabel1->setText(QString("x"));
        ui->preloaderLabel1->setStyleSheet("color: red");
    }
    else if (line.startsWith("[AMH]"))
    {
        ui->labelGproxywarnings->setText("Antihack detected a possible hack program.");
        if (ui->preloaderLabel1->movie()!=0)
        {
            ui->preloaderLabel1->movie()->stop();
            ui->preloaderLabel1->movie()->deleteLater();
        }
        ui->preloaderLabel1->setText(QString("x"));
        ui->preloaderLabel1->setStyleSheet("color: red");
    }
    else if (line.startsWith("[SYSERROR]"))
    {
        this->ui->labelGproxywarnings->setText("A critical error encountered.. if you can't fix it yourself, send log to <a style=\"color: #007dc1;\" href=\"http://eurobattle.net/forums/18-Technical-Support\">Tech Support</a>");
        if (this->ui->preloaderLabel1->movie()!=0)
        {
            this->ui->preloaderLabel1->movie()->stop();
            this->ui->preloaderLabel1->movie()->deleteLater();
        }
        this->ui->preloaderLabel1->setText("x");
        this->ui->preloaderLabel1->setStyleSheet("color: red");
    }
}

void MainWindow::w3Exited() {
    status("W3 closed");
}

//Update W3 on startup
bool MainWindow::checkW3Updates(){

    if (config->IS_PORTABLE) {
        return true;
    }

    //1.26 is a fixed repack and is not patched by the client
    if (config->isW3126(config->ACTIVE_MODE_KEY)) return false;

    if (config->getCurrentW3Path() == "") return false; //active w3 version not installed

    QString neededVersion = config->getCurrentW3Version();

    //Either autopatch fails or there is no autopatch and W3 version is incorrect
    QString w3version = Patcher::getCurrentW3Version(config);
    if (w3version!=neededVersion) {
        Logger::log("Warcraft needs to be updated, detected version "+w3version+", needed version "+neededVersion, config);

        //Figure out which incremental version we need to dl
        QRegularExpression rx("(\\.)");
        QStringList query = w3version.split(rx);
        if (query.size()<2) {
            status("Could not parse w3 version");
            Logger::log("Could not parse w3 version", config);
            return false;
        }
        QString baseVersion = query.at(0)+"."+query.at(1)+"."+query.at(2);

        bool goAhead=false;

        if (config->ASK_FOR_W3_FAST_UPDATE) {
            QMessageBox patchW3;
            patchW3.setWindowTitle("Patch W3?");
            patchW3.setText("Detected version "+w3version+", needed version "+neededVersion+". Click Yes to update automatically or No to update manually.");
            patchW3.setStandardButtons(QMessageBox::Yes);
            patchW3.addButton(QMessageBox::No);
            patchW3.setDefaultButton(QMessageBox::No);
            if (patchW3.exec() == QMessageBox::Yes) {
                goAhead=true;
            }
        }
        else {
            goAhead=true;
        }

        if (goAhead) {
            this->diffW3Update(baseVersion);
            return true;
        }
    }
    return false;
}

//Update client at startup
void MainWindow::checkUpdates(){

    isStartupUpdate=true;

    //disable beta button or all kind of hell will ensue
    ui->pushButtonBU->setDisabled(true);

    ui->tabWidget->setCurrentWidget(ui->tabUpdate);
    lockTabs(ui->tabWidget->currentIndex());

    updater=new Updater(config, 0);
    upt=new QThread();
    updater->moveToThread(upt);

    QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
    QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));
    QObject::connect(updater, SIGNAL(hideSplashScreen()), this, SLOT(hideSplashScreen()));

    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
    QObject::connect(updater, SIGNAL(updateFinished(bool ,bool ,bool, bool, int)), updater, SLOT(deleteLater()));
    QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

    updateInProgress=true;

    upt->start();
}

//Beta update
void MainWindow::on_pushButtonBU_clicked()
{
    //Only one updater may run at a time, W3 download flow uses it for the quick patch
    if (updateInProgress || this->currentTorrentVersionDl!=0) return;

    isStartupUpdate=false;
    ui->textBrowserUpdate->clear();

    if (config->BETAPIN!=ui->betapinbox->text()) return;
    lockTabs(ui->tabWidget->currentIndex());

    updater=new Updater(config, 3);
    upt=new QThread();
    updater->moveToThread(upt);

    QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
    QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));

    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), updater, SLOT(deleteLater()));
    QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

    updateInProgress=true;
    ui->pushButtonBU->setEnabled(false);

    upt->start();
}

//Fills UPDATE_MAPS from the "maps" array of the update json, replacing whatever was there
//and rewinding the iterator. Returns the number of entries found.
int MainWindow::loadMapEntries(const QByteArray &jsonba) {
    UPDATE_MAPS.clear();
    this->lastCheckedMap=0;

    QJsonObject obj = QJsonDocument::fromJson(jsonba).object();
    if (!obj.keys().contains("maps")) return 0;

    Logger::log("Mandatory maps found on remote", config);
    foreach (const QJsonValue & value, obj.value("maps").toArray()) {
        QJsonObject mapEntry = value.toObject();
        UPDATE_MAPS.append(mapEntry);
        Logger::log("Added remote map entry "+mapEntry.value("name").toString(), config);
    }
    return UPDATE_MAPS.size();
}

//Works out where a map entry from the update json belongs and whether it is already there.
//Returns false when the entry does not apply to this machine, because the W3 version it
//targets is not installed or has no map folder. Otherwise fullPath is where the map itself
//goes and complete says whether it and all of its additional files are on disk.
bool MainWindow::resolveMapEntry(const QJsonObject &mapEntry, QString &fullPath, bool &complete) {
    QString mapName = mapEntry.value("name").toString();
    bool is126 = (mapEntry.value("targetPath").toString() == "W3PATH_126");

    // Modern versions (1.28/1.29) store maps in the shared Documents folder.
    QString dlPath;
    if (is126) {
        if (config->W3PATH_126=="" || !QDir(config->MAPPATH_126DL).exists()) return false;
        dlPath = config->MAPPATH_126DL;
    }
    else {
        bool anyModernInstalled = (config->W3PATH_128 != "" || config->W3PATH_129 != "");
        if (!anyModernInstalled || !QDir(config->DOCMAPPATHDL).exists()) return false;
        dlPath = config->DOCMAPPATHDL;
    }

    fullPath = dlPath+"/"+mapName;

    // Check main map file
    if (!QFile(fullPath).exists()) {
        Logger::log("Main map missing: " + mapName, config);
        complete = false;
        return true;
    }

    // Check additional files
    if (mapEntry.contains("additional_files") && mapEntry.value("additional_files").isArray()) {
        QJsonArray additionalFiles = mapEntry.value("additional_files").toArray();
        for (const QJsonValue& fileEntry : additionalFiles) {
            if (!fileEntry.isObject()) continue; //malformed..

            QJsonObject fileObj = fileEntry.toObject();
            QString extraFileName = fileObj.value("name").toString();
            QString extraPathKey = fileObj.value("path").toString();
            QString extraPath = config->getPathFromKey(extraPathKey);

            QFile extraFile(extraPath + "/" + extraFileName);
            if (!extraFile.exists()) {
                Logger::log("Additional file missing: " + extraFileName, config);
                complete = false;
                return true;
            }
        }
    }

    complete = true;
    return true;
}

//Iterates over map vector and downloads missing maps. Returns false when no updates exist.
int MainWindow::checkMapUpdates() {

    if (this->UPDATE_MAPS.size() > 0 && this->lastCheckedMap < this->UPDATE_MAPS.size()) {

        QJsonObject mapEntry = this->UPDATE_MAPS.at(this->lastCheckedMap);

        QString mapName = mapEntry.value("name").toString();

        Logger::log("Checking if map exist: "+mapName, config);

        QString fullPath;
        bool complete = false;
        if (!resolveMapEntry(mapEntry, fullPath, complete)) {
            Logger::log("Map path does not exist, ignoring map download.", config);
            return 0;
        }

        if (complete) {
            Logger::log(mapName + " and all additional files exist.", config);
            this->lastCheckedMap++;
            return checkMapUpdates(); // recursive call to continue
        }

        isStartupUpdate=false;
        ui->textBrowserUpdate->clear();

        lockTabs(ui->tabWidget->currentIndex());

        updater=new Updater(config, 4, mapName);
        upt=new QThread();
        updater->moveToThread(upt);

        QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
        QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
        QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
        QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));

        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), updater, SLOT(deleteLater()));
        QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

        updateInProgress=true;
        ui->pushButtonBU->setEnabled(false);

        //Increment
        this->lastCheckedMap++;

        Logger::log(mapName+" does not exist or is missing extra files, downloading.", config);

        upt->start();

        return 1;
    }
    return 0;
}

// Checks if core files are missing from W3 installs.
// Iterates all installed versions (counter 2->1.29, 1->1.28, 0->1.26).
// Returns 1 if update is needed
int MainWindow::checkW3LoaderFiles() {

    if (this->w3LoaderCheckCounter<0) return 0;

    QString modeKey;
    switch (this->w3LoaderCheckCounter) {
        case 2:  modeKey = config->W3_KEY_129; break;
        case 1:  modeKey = config->W3_KEY_128; break;
        default: modeKey = config->W3_KEY_126; break;
    }
    QString path = config->getW3Path(modeKey);

    this->w3LoaderCheckCounter--;

    if (path == "") {
        checkW3LoaderFiles(); // go to next w3
        return 0;
    }

    // Minimal loader files per version (matches the installer's quick_patch/<ver>_quick):
    //  - 1.26: classic launcher + classic patch dll (which links openssl+zlib)
    //  - 1.28: classic launcher + the self-contained wl27.dll (no openssl/zlib)
    //  - 1.29: exe_29 launcher + the self-contained w3lh29.dll (no openssl/zlib)
    QStringList required;
    required << "w3l.exe";
    if (config->usesRealmsIni(modeKey)) {
        required << "w3lh29.dll";
    }
    else if (modeKey == config->W3_KEY_128) {
        required << "wl27.dll";
    }
    else {
        required << "w3lh.dll" << "libssl-3.dll" << "libcrypto-3.dll" << "zlib1.dll";
    }

    bool missing = false;
    for (const QString &f : required) {
        if (!QFile::exists(path + "\\" + f)) {
            missing = true;
            break;
        }
    }

    if (missing) {

        Logger::log("Missing loader file detected", config);

        isStartupUpdate=false;

        lockTabs(ui->tabWidget->currentIndex());

        QString jsonKey = config->getQuickJsonKey(modeKey);

        updater=new Updater(config, 5, jsonKey);
        upt=new QThread();
        updater->moveToThread(upt);

        QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
        QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
        QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
        QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));

        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
        QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), updater, SLOT(deleteLater()));
        QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

        updateInProgress=true;
        ui->pushButtonBU->setEnabled(false);

        Logger::log(path+" has missing loader files, downloading.", config);

        upt->start();

        return 1;
    }
    else {
        Logger::log("Loader files for "+path+" are present", config);
        checkW3LoaderFiles(); // go to next w3
    }

    return 0;
}

void MainWindow::updateFinished(bool restartNeeded, bool ok, bool isUpToDate, bool canceled, int type) {

    Logger::log("Update finished", config);
    updateInProgress=false;
    bool enableButtons=true;

    //An update may have dropped W3TrueWidescreen.mix into the 1.26 folder, which is the
    //loaded name. Park it again right away if the option is off, rather than leaving the
    //mod live until the next client start.
    applyTrueWidescreen(ui->checkBox_truewidescreen_126->isChecked(), false);

    ui->textBrowserUpdate->append("Updater finished");
    if (isStartupUpdate) hideSplashScreen();

    //Do a diff W3 update
    if (type==1 && ok) {
        Logger::log("Diff update successful", config);
        bool patchResult = Patcher::patch(config);

        if (!patchResult) {
            Patcher::cleanMetadata(config);
            QMessageBox msgBox;
            msgBox.setText("Unable to do fast incremental update to W3 "+config->getCurrentW3Version()+".");
            msgBox.setStandardButtons(QMessageBox::Yes);
            if(msgBox.exec() == QMessageBox::Yes){
                //Execute manual update
                //on_pushButton_updateW3_released();
            }
        }
        else {
            ui->tabWidget->setCurrentWidget(ui->tabLauncher);
            if (checkW3Updates()) {
                enableButtons=false;
            }
            else {
                //Return 0 means no updates are needed (anymore), go to initial tab
                int mapret = checkMapUpdates();
                if (mapret==0) {
                    ui->tabWidget->setCurrentWidget(ui->tabLauncher);
                    postUpdate();
                }
                else if (mapret==1) {
                    enableButtons=false;
                }
            }
        }
    }
    else if (type==1 && !ok) {
        status("Could not find an incremental W3 patch, full upgrade needed.");
        Logger::log("Could not find an incremental W3 patch, full upgrade needed.", config);
        QMessageBox msgBox;
        msgBox.setText("Unable to do fast incremental update to W3 "+config->getCurrentW3Version()+".");
        msgBox.setStandardButtons(QMessageBox::Yes);
        if(msgBox.exec() == QMessageBox::Yes){
            //Execute manual update
            //on_pushButton_updateW3_released();
        }
    }
    /*else if (type==2 && !ok) {
        status("Full W3 update failed, you will have to update manually.");
        Logger::log("Full W3 update failed, you will have to update manually.", config);
        ui->pushButton_updateW3->setText("Perform full W3 update (1GB download)");
    }*/
    else if (type==2 && canceled) {
        status("Full W3 update was canceled.");
        Logger::log("Full W3 update was canceled.", config);
    }
    else if (type==4 && ok) {
        Logger::log("Map download successful", config);
        if (checkMapUpdates()==0) {
            ui->tabWidget->setCurrentWidget(ui->tabLauncher);
            postUpdate();
        }
    }
    else if (type==6) {
        if (!ok) {
            finishW3Download(false, "Warcraft III was extracted, but installing the loader files failed. Check the client log for details.");
        }
        else if (isUpToDate) {
            finishW3Download(false, "Warcraft III was extracted, but no loader patch is published for this version.");
        }
        else {
            finishW3Download(true, "");
        }
    }
    else if (type==5 && ok) {
        Logger::log("Loader files fixed successfully", config);
        if (checkW3LoaderFiles()==0) {
            //Map dl is always last step, bad design but it is what it is..
            int mapret = checkMapUpdates();
            if (mapret==0) {
                ui->tabWidget->setCurrentWidget(ui->tabLauncher);
            }
            else if (mapret==1) {
                enableButtons=false;
            }
        }
    }
    else {
        Logger::log("Client update finished", config);

        //Client updates
        if (isUpToDate) {
            status("Client is up to date");
            Logger::log("Client is up to date", config);

            //No new patch, now check if W3 needs updating
            if (checkW3Updates()) {
                Logger::log("W3 needs to be updated", config);
                enableButtons=false;
            }
            else {
                //No W3 updates needed
                Logger::log("W3 is up to date", config);

                if (checkW3LoaderFiles()) {
                    Logger::log("W3 loader files need to be updated", config);
                    enableButtons=false;
                }
                else {
                    //Return 0 means no updates are needed (anymore), go to initial tab
                    int mapret = checkMapUpdates();
                    if (mapret==0) {
                        ui->tabWidget->setCurrentWidget(ui->tabLauncher);
                    }
                    else if (mapret==1) {
                        enableButtons=false;
                    }
                }
            }

            postUpdate();
        }
        else {
            //Client needed updating
            if (ok) {
                Logger::log("Client was updated", config);
                ui->textBrowserUpdate->append("Client was updated");

                ui->pushButtonBU->setEnabled(true);
                if (restartNeeded){
                    QStringList args;
                    args << "/c";
                    args << "update.bat";
                    QProcess::startDetached(config->SYSTEM+"\\cmd.exe", args);

                    //We might not be in event loop yet
                    QTimer::singleShot(1000, this, SLOT(quit()));
                }
                else {
                    postUpdate();
                }
            }
            else {
                Logger::log("Client update failed", config);
                ui->textBrowserUpdate->append("Update failed. Check the log or update tab to find out the reason.");
                status("Update failed due to critical error");
                ui->pushButtonBU->setEnabled(true);

                postUpdate();
            }
        }
    }

    if (enableButtons) {
        ui->pushButtonBU->setEnabled(true);
        unlockTabs();
    }
}

//Handle XPAM options
void MainWindow::handleCheckboxXpam(bool checked)
{
    QString option = QObject::sender()->objectName().remove("checkBox_");
    QString value = "0";
    if (checked) value="1";
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(option, value);
}

//Handle GProxy checkbox options
void MainWindow::handleCheckBoxGProxy(bool checked)
{
    QString name = QObject::sender()->objectName().remove("checkBox_");
    name = name.remove("_129").remove("_128").remove("_126").remove("_latest");
    QString option = Util::fromCamelCase(name);
    QString value = "0";
    if (checked) value="1";
    QSettings settings(config->GPROXY_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(option, value);
}

//Handle GProxy spinBox options
void MainWindow::handleSpinBoxGProxy(int value)
{
    QString option = QObject::sender()->objectName().remove("spinBox_");
    QSettings settings(config->GPROXY_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(option, QString::number(value));
}

//Handle client options
void MainWindow::handleCheckboxClient(bool checked)
{
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    QStringList tokens = QObject::sender()->objectName().split("_");

    if (tokens.size() != 3) {
        return;
    }
    // checkBox_[option_name]_[126/128/129]
    QString option = tokens[1];
    QString postfix = tokens[2];
    QString mode_key = w3KeyForPostfix(postfix);

    if (mode_key!=config->W3_KEY_126 || option!="gproxy") {
        settings.setValue(mode_key + "/" + option, checked ? "1" : "0");
    }

    //Must run after the clicked option is stored, since it may overwrite it again
    if (config->W3_DISPLAY_OPTIONS.contains(option)) {
        normalizeDisplayMode(postfix, option, settings);
    }

    if (option=="truewidescreen") {
        applyTrueWidescreen(checked, true);
    }

    //126 gateway always uses gproxy
    if (!ui->checkBox_gproxy_126->isChecked()) {
        ui->checkBox_gproxy_126->setChecked(true);
    }
}

//Keeps the display mode checkboxes of one version in a consistent state: exactly one
//of them is checked. "preferred" is the option the user just clicked, which wins over
//the others; pass an empty string to let W3_DISPLAY_OPTIONS priority decide instead.
//Versions with no borderless checkbox (1.26) can legitimately end up with none checked.
void MainWindow::normalizeDisplayMode(const QString &postfix, const QString &preferred, QSettings &settings) {
    QString mode_key = w3KeyForPostfix(postfix);
    QCheckBox *cbPreferred = preferred.isEmpty() ? 0
        : findChild<QCheckBox *>("checkBox_" + preferred + "_" + postfix);
    QString active = (cbPreferred && cbPreferred->isChecked()) ? preferred : QString();

    foreach (const QString &option_name, config->W3_DISPLAY_OPTIONS) {
        if (option_name == active) continue;
        QCheckBox *cb = findChild<QCheckBox *>("checkBox_" + option_name + "_" + postfix);
        if (cb == 0 || !cb->isChecked()) continue;
        if (active.isEmpty()) {
            active = option_name;
            continue;
        }
        cb->setChecked(false);
        settings.setValue(mode_key + "/" + option_name, "0");
    }

    //Borderless is W3's own default, so fall back to it rather than showing no mode
    if (active.isEmpty()) {
        QCheckBox *cb = findChild<QCheckBox *>("checkBox_borderless_" + postfix);
        if (cb != 0) {
            cb->setChecked(true);
            settings.setValue(mode_key + "/borderless", "1");
        }
    }
}

//W3TrueWidescreen has no off switch of its own, so enabling and disabling it means renaming
//its .mix in and out of the name Miles loads (see w3.cpp). The ini stays authoritative and the
//folder is brought in line with it, so an update that drops the .mix back in gets undone here.
//"interactive" tells a click apart from the startup pass, which must stay quiet because the
//client never ships the mod and most folders will not have it.
void MainWindow::applyTrueWidescreen(bool enabled, bool interactive) {
    if (!W3::trueWidescreenInstalled(config)) {
        if (interactive && enabled) {
            Util::msgbox(W3::TWS_MIX+" was not found in the Warcraft III 1.26 folder. "
                         "Put the mod there first, then enable this option.");
            revertTrueWidescreen(false);
        }
        return;
    }

    //Renaming a .mix out from under a running game would be unkind
    bool renaming = W3::trueWidescreenEnabled(config) != enabled;
    if (renaming && (Util::isRunning("war3.exe") || Util::isRunning("Warcraft III.exe"))) {
        if (interactive) {
            Util::msgbox("Close Warcraft III before changing the W3TrueWidescreen option.");
            revertTrueWidescreen(!enabled);
        }
        return;
    }

    //Always run, even with nothing to rename: it also re-asserts DotAOriginal, which an
    //update shipping a fresh W3TrueWidescreen.ini would otherwise quietly reset
    QString err;
    if (W3::setTrueWidescreen(config, enabled, trueWidescreenMenuLayout(), err)) {
        if (renaming) Logger::log("W3TrueWidescreen "+QString(enabled ? "enabled" : "disabled"), config);
        return;
    }

    Logger::log("W3TrueWidescreen: "+err, config);
    if (interactive) Util::msgbox("Could not change the W3TrueWidescreen option: "+err);
    //Leave the checkbox showing what is in the folder, not what we failed to put there
    revertTrueWidescreen(W3::trueWidescreenEnabled(config));
}

//The mod's MenuLayout value picked by the radio buttons under the checkbox
int MainWindow::trueWidescreenMenuLayout() {
    return ui->radioButton_tws_menus_wide_126->isChecked() ? 3 : 0;
}

//Stores the menu layout choice and writes it into the mod's ini right away. The mod only reads
//its ini at game start, so a running game is left alone and picks it up on the next launch.
void MainWindow::handleTrueWidescreenMenus() {
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(config->W3_KEY_126 + "/truewidescreen_menulayout", QString::number(trueWidescreenMenuLayout()));
    applyTrueWidescreen(ui->checkBox_truewidescreen_126->isChecked(), true);
}

//Puts the checkbox and its stored value back to "state" after a change that did not happen
void MainWindow::revertTrueWidescreen(bool state) {
    ui->checkBox_truewidescreen_126->setChecked(state);
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    settings.setValue(config->W3_KEY_126 + "/truewidescreen", state ? "1" : "0");
}

//Handle DotA options
void MainWindow::handleCheckboxDota(bool checked)
{
    QSettings settings(config->DOTA_CONFIG_PATH, QSettings::IniFormat);
    QStringList tokens = QObject::sender()->objectName().split("_");

    if (tokens.size() != 4 || tokens[1]!="dota") {
        return;
    }
    // checkBox_dota_[group]_[option] e.g. checkBox_dota_GAMEOPTIONS_WideScreen
    QString group = tokens[2];
    QString option = tokens[3];

    settings.setValue(group + "/" + option, QVariant(checked).toString());
}

//Handle w3l options
void MainWindow::handleCheckboxW3l(bool checked)
{
    // checkBox_w3l_[126/latest]_option

    QStringList tokens = QObject::sender()->objectName().split("_");

    if (tokens.size() != 4) {
        return;
    }

    QString configPath = config->getW3lConfigPath(w3KeyForPostfix(tokens[2]));

    QSettings settings(configPath, QSettings::IniFormat);
    QString option = tokens[3];

    if (option=="lobby") {
         settings.setValue("DOTA/lobby_overlay_enabled", QVariant(checked).toString());
    }
}

//Init XPAM checkboxes according to ini file
void MainWindow::initXpamOptions() {
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    foreach (const QString &option_name, config->XPAM_OPTIONS) {
        QCheckBox * find = this->findChild<QCheckBox *>("checkBox_"+option_name);
        if (find != 0) {
            find->setChecked(settings.value(option_name, "0") == "1" ? true : false);
        }
    }
}

//Init gproxy checkboxes according to ini file
void MainWindow::initGproxyOptions() {
    QSettings settings(config->GPROXY_CONFIG_PATH, QSettings::IniFormat);
    foreach (const QString &option_name, config->GPROXY_OPTIONS) {
        QCheckBox * find = this->findChild<QCheckBox *>("checkBox_"+option_name);
        if (find != 0) {
            find->setChecked(settings.value(option_name, "0") == "1" ? true : false);
        }
    }

    ui->spinBox_autojoin_delay->setValue(settings.value("autojoin_delay", "2").toInt());
    ui->spinBox_autojoin_gndelay->setValue(settings.value("autojoin_gndelay", "2").toInt());
}

//Init client checkboxes according to ini file
void MainWindow::initClientOptions() {
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    QVector<QString> checkbox_postfixes = {"126", "128", "129"};

    foreach (const QString &postfix, checkbox_postfixes) {
        foreach (const QString &option_name, config->W3_OPTIONS) {
            QCheckBox * find = this->findChild<QCheckBox *>("checkBox_"+option_name + "_" + postfix);
            if (find != 0) {
                QString mode_key = w3KeyForPostfix(postfix);
                find->setChecked(settings.value(mode_key + "/" + option_name, "0") == "1" ? true : false);
            }
        }
    }

   //Only one display mode can be active at a time. An ini file with several of them
   //enabled (or none) gets resolved by W3_DISPLAY_OPTIONS priority.
   foreach (const QString &postfix, checkbox_postfixes) {
       normalizeDisplayMode(postfix, QString(), settings);
   }

   //126 gateway always uses gproxy
   if (!ui->checkBox_gproxy_126->isChecked()) {
       ui->checkBox_gproxy_126->setChecked(true);
   }
}

//This slot is only connected for startup update check
//signal emitted when there is an update avalible
//so we hide splash screen to see progress
void MainWindow::hideSplashScreen() {
    qDebug() << "Closing splash screen";
    emit updateCheckFinished();
}

//Update log in case program crashes and you can't see the text browser for errors
void MainWindow::logUpdate(QString line) {
    Logger::log(line, config);
}

void MainWindow::lockTabs(int except){
    for (int i=0; i<ui->tabWidget->count(); i++) {
        if (i!=except) ui->tabWidget->setTabEnabled(i, false);
    }
}

void MainWindow::unlockTabs() {
    for (int i=0; i<ui->tabWidget->count(); i++) {
        ui->tabWidget->setTabEnabled(i, true);
    }
}

//Deletes last in text browser and appends a new one
void MainWindow::modifyLastLineSlot(QString line) {
    removeLastLine();
    ui->textBrowserUpdate->append(line);
}

//Deletes last line in text browser
void MainWindow::removeLastLine() {
    ui->textBrowserUpdate->setFocus();
    QTextCursor storeCursorPos = ui->textBrowserUpdate->textCursor();
    ui->textBrowserUpdate->moveCursor(QTextCursor::End, QTextCursor::MoveAnchor);
    ui->textBrowserUpdate->moveCursor(QTextCursor::StartOfLine, QTextCursor::MoveAnchor);
    ui->textBrowserUpdate->moveCursor(QTextCursor::End, QTextCursor::KeepAnchor);
    ui->textBrowserUpdate->textCursor().removeSelectedText();
    ui->textBrowserUpdate->textCursor().deletePreviousChar();
    ui->textBrowserUpdate->setTextCursor(storeCursorPos);
}

//Write to status bar
void MainWindow::status(QString status) {
    ui->statusBar->showMessage(status, 10000);
}

//Copy gproxy log to clipboard
void MainWindow::on_pushButtonGPCL_clicked()
{
    QFile logfile(config->GPROXYPATH+"/gproxy.log");
    if (logfile.open(QFile::ReadOnly))
    {
        QString s(logfile.readAll());
        QApplication::clipboard()->setText(s);
    }
}

//Open gproxy log in notepad
void MainWindow::on_pushButtonGPNOTEPAD_clicked()
{
    QDesktopServices::openUrl(QUrl("file:///"+config->GPROXYPATH+"/gproxy.log"));
}

//Open client log in notepad
void MainWindow::on_pushButtonClientLog_clicked()
{
    QDesktopServices::openUrl(QUrl("file:///"+config->EUROPATH+"/xpam.log"));
}

bool MainWindow::showW3PathDialog(QString modeKey) {
    modeKey = config->getCorrectW3Key(modeKey);
    QString exename = config->getW3Exename(modeKey);
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);

    QFileDialog qfd;
    qfd.setDirectory(settings.value(modeKey + "/path", "").toString());
    const QString path = qfd.getExistingDirectory(this);
    QString p = path;
    p = p.replace(QChar('\\'), QChar('/'));

    if (p=="") {  //On Cancel it returns empty
        return false;
    }
    QString w3_path = p+"/"+exename;
    QFile f(w3_path);
    if (!f.exists()) {
        status("Failed to set W3 path, " + exename + " not present in that directory.");
        return false;
    }
    QString w3version = Winutils::getFileVersion(w3_path);
    QString expectedW3Version = config->getW3Version(modeKey);
    if (w3version != expectedW3Version) {
        status("Failed to set W3 path, " + exename + " has the wrong version. Expected: " + expectedW3Version + ", got: " + w3version);
        return false;
    }
    setNewW3PathSetting(modeKey, &settings, p);

    return true;
}

void MainWindow::setNewW3PathSetting(QString modeKey, QSettings *settings, QString newPath) {

    newPath = newPath.replace(QChar('\\'), QChar('/'));

    settings->setValue(modeKey + "/path", newPath);
    modeKey = config->getCorrectW3Key(modeKey);
    if (modeKey == config->W3_KEY_126) {
        ui->label_War126Path->setText(newPath);
        config->W3PATH_126 = newPath;
    } else if (modeKey == config->W3_KEY_128) {
        ui->label_War128Path->setText(newPath);
        config->W3PATH_128 = newPath;
    } else {
        ui->label_War129Path->setText(newPath);
        config->W3PATH_129 = newPath;
    }
}

//Set new W3 path for 1.26
void MainWindow::on_pushButton_war126Path_clicked()
{
    showW3PathDialog(config->W3_KEY_126);
}

//Clear path for W3 1.26
void MainWindow::on_pushButton_war126Clear_clicked()
{
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    setNewW3PathSetting(config->W3_KEY_126, &settings, "");
}

//Set new W3 path for 1.28
void MainWindow::on_pushButton_war128Path_clicked()
{
    showW3PathDialog(config->W3_KEY_128);
}

//Clear path for W3 1.28
void MainWindow::on_pushButton_war128Clear_clicked()
{
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    setNewW3PathSetting(config->W3_KEY_128, &settings, "");
}

//Set new W3 path for 1.29
void MainWindow::on_pushButton_war129Path_clicked()
{
    showW3PathDialog(config->W3_KEY_129);
}

//Clear path for W3 1.29
void MainWindow::on_pushButton_war129Clear_clicked()
{
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    setNewW3PathSetting(config->W3_KEY_129, &settings, "");
}

//Diff W3 update
void MainWindow::diffW3Update(QString version) {
    Logger::log("Starting quick W3 update", config);

    isStartupUpdate=false;
    ui->textBrowserUpdate->clear();

    ui->pushButtonBU->setEnabled(false);

    ui->tabWidget->setCurrentWidget(ui->tabUpdate);
    lockTabs(ui->tabWidget->currentIndex());

    updater=new Updater(config, 1, version);
    upt=new QThread();
    updater->moveToThread(upt);

    QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
    QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));

    QObject::connect(this, SIGNAL(cancelUpdate()), updater, SLOT(cancelUpdate()));

    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), updater, SLOT(deleteLater()));
    QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

    updateInProgress=true;

    upt->start();
}

bool MainWindow::checkW3PathUnicode() {
    bool isUnicode = false;
    QString w3path = config->W3PATH_129;

    if (w3path != "") {
        for(int i = 0; i < w3path.size(); i++) {
            if(w3path.at(i).unicode() > 127) {
                isUnicode = true;
                break;
            }
        }

        //Check if w3 path contains .exe
        QFile f(config->W3PATH_129+"\\"+config->W3_EXENAME_129);
        if (!f.exists()) {

            // Try to set from w3dir registry
            Registry r;
            QString wp = r.getW3dir();
            if (wp!="") {
                QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
                this->setNewW3PathSetting(config->W3_KEY_129, &settings, wp);
            }

            QFile f2(config->W3PATH_129+"\\"+config->W3_EXENAME_129);
            if (!f2.exists()) {
                QMessageBox mb(QMessageBox::Critical, "W3 path alert",
                   "Your W3 1.29.2 path is missing '"+config->W3_EXENAME_129+"' which probably means the path is incorrect.\n\nPath: "+config->W3PATH_129,
                   QMessageBox::Ok);
                 mb.exec();
                 return false;
            }
        }

        Logger::log("W3 path sanity check: "+w3path, config);
        if (isUnicode) {
            Logger::log("W3 path is unicode", config);
            QMessageBox mb(QMessageBox::Critical, "Unicode alert",
               "It appears your W3 is installed in  path that contains non-ASCII characters. Please move it to path that conains only ASCII characters or you will have a lot of problems.",
               QMessageBox::Ok);
             mb.exec();
             return false;
        }
    }

    return true;
}

void MainWindow::quit() {
    Logger::log("Quitting due to restart", config);
    QApplication::quit();
}

void MainWindow::on_checkBoxUseGproxy126Toggled(bool checked) {
    UNREFERENCED_PARAMETER(checked);
    ui->checkBox_gproxy_126->setChecked(true);
}

//The same procedure as the startup map check, on demand: re-read the update json, then let
//checkMapUpdates fetch whatever is missing on the update tab. Unlike startup this runs even
//with automatic updates switched off, since the user asked for it explicitly.
void MainWindow::on_pushButton_DownloadLatest_clicked() {
    if (updateInProgress || this->currentTorrentVersionDl!=0) {
        Util::msgbox("An update is already running. Wait for it to finish and try again.");
        return;
    }

    status("Checking for the latest map...");
    DlResponse jsonResponse = Updater::getUpdateJson(config);
    if (!jsonResponse.getSuccess()) {
        Logger::log("Failed to fetch map metadata", config);
        Logger::log(jsonResponse.getErrorMessage(), config);
        Util::msgbox("Could not reach the update server:\n\n"+jsonResponse.getErrorMessage());
        return;
    }

    if (loadMapEntries(jsonResponse.getData())==0) {
        status("No maps are published");
        Util::msgbox("The update server does not list any maps.");
        return;
    }

    //Say what is already on disk rather than downloading it again
    QStringList present;
    bool applicable=false;
    bool missing=false;
    foreach (const QJsonObject &mapEntry, UPDATE_MAPS) {
        QString fullPath;
        bool complete=false;
        if (!resolveMapEntry(mapEntry, fullPath, complete)) continue;
        applicable=true;
        if (complete) present << QDir::toNativeSeparators(fullPath);
        else missing=true;
    }

    if (!applicable) {
        status("No map folder to download into");
        Util::msgbox("No Warcraft III installation with a map folder was found, "
                     "so there is nowhere to put the map.");
        return;
    }
    if (!missing) {
        status("Maps are up to date");
        Util::msgbox("The latest map is already downloaded:\n\n"+present.join("\n"));
        return;
    }

    ui->tabWidget->setCurrentWidget(ui->tabUpdate);
    checkMapUpdates();
}

void MainWindow::on_pushButton_DotaConfig_clicked() {
    QString cfg = config->DOTA_CONFIG_PATH;
    QFile f(cfg);
    if (f.exists()) {
        QDesktopServices::openUrl(QUrl("file:///"+cfg));
    }
    else {
        QMessageBox mb(QMessageBox::Critical, "No dota.config.ini",
           "There is no dota.config.ini in your W3 folder.",
           QMessageBox::Ok);
         mb.exec();
    }
}

//Eurobattle.net account login, used by the removed auto port forwarding. Kept for reuse but
//compiled out: its widgets (groupBox_pf with label_register, label_offline, label_online,
//lineEdit_username, lineEdit_password, pushButton_login, pushButton_diff_account) are no longer
//in mainwindow.ui. Put them back and define XPAM_ACCOUNT_LOGIN to bring it back.
#ifdef XPAM_ACCOUNT_LOGIN
void MainWindow::on_pushButton_login_clicked()
{
    doLogin();
}

void MainWindow::initLogin() {
    QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
    QString username = settings.value("username", "").toString();
    QString secret = settings.value("secret", "").toString();
    if (username=="" || secret=="") {
        ui->label_online->hide();
        ui->pushButton_diff_account->hide();
    }
    else {
        bool auth = Rest::authenticate(username, secret);
        if (auth) {
            ui->label_offline->hide();
            ui->lineEdit_username->hide();
            ui->lineEdit_password->hide();
            ui->pushButton_login->hide();

            ui->pushButton_diff_account->show();
            ui->label_online->show();
            ui->label_online->setText("<html><head/><body><p>You are currently <span style=\" color:#55aa00;\">online</span> as <span style=\"color: rgb(0, 170, 255);\">"+username+"</span></p></body></html>");
        }
        else {
            ui->label_online->hide();
            ui->pushButton_diff_account->hide();
            status("Failed to login on startup");
        }
    }
}

void MainWindow::on_pushButton_diff_account_clicked()
{
    ui->lineEdit_username->show();
    ui->lineEdit_password->show();
    ui->pushButton_login->show();
    ui->pushButton_diff_account->hide();
}
#endif

/*void MainWindow::rewriteGproxyCfg(QString key, QString value) {

    QFile gpCfg(config->GPROXY_CONFIG_PATH_CFG);

    if (gpCfg.open(QIODevice::ReadOnly)) {
       QTextStream in(&gpCfg);
       QStringList lines;

       bool updated=false;

       while (!in.atEnd()) {
          QString line = in.readLine();
          if (line.startsWith(key)) {
              lines << key+" = "+value;
              updated=true;
          }
          else {
              lines << line;
          }
       }
       if (!updated) {
           lines << key+" = "+value;
       }

       gpCfg.close();

       if (gpCfg.open(QFile::WriteOnly | QFile::Truncate)) {
           QTextStream out(&gpCfg);
           for (int i = 0; i < lines.size(); ++i) {
               out << lines.at(i) << "\r\n";
           }
           gpCfg.close();
       }
    }
}*/

#ifdef XPAM_ACCOUNT_LOGIN
void MainWindow::on_lineEdit_username_returnPressed()
{
    doLogin();
}

void MainWindow::on_lineEdit_password_returnPressed()
{
    doLogin();
}

void MainWindow::doLogin() {
    QString username = ui->lineEdit_username->text();
    QString pass = ui->lineEdit_password->text().toLower();

    if (username=="" || pass=="") {
        QMessageBox mb(QMessageBox::Critical, "Failed to login", "Empty username or password.", QMessageBox::Ok);
        mb.exec();
    }

    Bnethash bh;
    QString hashStr = bh.getHashString(pass);

    QString hash256 = QString(QCryptographicHash::hash(hashStr.toLocal8Bit(), QCryptographicHash::Sha256).toHex());

    bool auth = Rest::authenticate(username, hash256);
    if (auth) {
        ui->label_offline->hide();
        ui->lineEdit_username->hide();
        ui->lineEdit_password->hide();
        ui->pushButton_login->hide();

        ui->pushButton_diff_account->show();
        ui->label_online->show();
        ui->label_online->setText("<html><head/><body><p>You are currently <span style=\" color:#55aa00;\">online</span> as <span style=\"color: rgb(0, 170, 255);\">"+username+"</span></p></body></html>");

        QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
        settings.setValue("username", ui->lineEdit_username->text());
        settings.setValue("secret", hash256);

        QSettings settingsGp(config->GPROXY_CONFIG_PATH, QSettings::IniFormat);
        settingsGp.setValue("pf_username", ui->lineEdit_username->text());
        settingsGp.setValue("pf_secret", hash256);
    }
    else {
        ui->label_online->hide();
        ui->pushButton_diff_account->hide();
        QMessageBox mb(QMessageBox::Critical, "Failed to login", "Failed to login due to bad username or password.", QMessageBox::Ok);
        mb.exec();
    }
}
#endif

//Temporary things which need to be run due to insufficient updater capabilities
void MainWindow::tmpPlumbing() {
    QFile f1(config->EUROPATH+"/euro3icons.bni");
    if (f1.exists()) {
        QFile f11(config->APPDATA_BNET_DOWNLOADS+"/euro3icons.bni");
        if (f11.exists()) {
            f11.remove();

        }
        bool f1b = f1.rename(config->APPDATA_BNET_DOWNLOADS+"/euro3icons.bni");
        if (f1b) qDebug() << "f1 renamed";
        else qDebug() << "f1 renamed failed";
    }
    else {
        Logger::log("Ignoring f1, foes not exist", config);
    }

    QFile f2(config->EUROPATH+"/bncache.dat");
    if (f2.exists()) {
        QFile f22(config->APPDATA_BNET_CACHE+"/bncache.dat");
        if (f22.exists()) {
            f22.remove();
        }
        bool f2b = f2.rename(config->APPDATA_BNET_CACHE+"/bncache.dat");
        if (f2b) qDebug() << "f2 renamed";
        else qDebug() << "f2 renamed failed";
    }
    else {
        Logger::log("Ignoring f2, foes not exist", config);
    }
}

void MainWindow::on_pushButtonGPNOTEPAD_CFG_clicked()
{
    QDesktopServices::openUrl(QUrl("file:///"+config->GPROXY_CONFIG_PATH));
}

void MainWindow::on_pushButtonClientConfig_clicked()
{
    QDesktopServices::openUrl(QUrl("file:///"+config->EUROPATH+"/xpam.ini"));
}

void MainWindow::on_tabWidget_currentChanged(int index)
{
    if (ui->tabWidget->widget(index)==ui->tabW3) {
        //W3l config
        qDebug() << config->W3l_CONFIG_PATH_126;
        QSettings settingsW3l126(config->W3l_CONFIG_PATH_126, QSettings::IniFormat);
        bool lobby = settingsW3l126.value("DOTA/lobby_overlay_enabled", "false").toBool();
        ui->checkBox_w3l_126_lobby->setChecked(lobby);
    }
    else if (ui->tabWidget->widget(index)==ui->tabDota) {
        //DotA config
        watchConfigFile(config->DOTA_CONFIG_PATH);
        loadDotaOptions();
    }
}

//Reads the DotA options out of config.dota.ini. Safe to call at any time: setChecked does not
//emit clicked(), so this never writes straight back through handleCheckboxDota.
void MainWindow::loadDotaOptions() {
    QSettings settingsDota(config->DOTA_CONFIG_PATH, QSettings::IniFormat);
    bool goWideScreen = settingsDota.value("GAMEOPTIONS/WideScreen", "false").toBool();
    ui->checkBox_dota_GAMEOPTIONS_WideScreen->setChecked(goWideScreen);
}

//Watches one ini file, if it exists and is not watched already
void MainWindow::watchConfigFile(const QString &path) {
    if (path.isEmpty() || !QFile::exists(path)) return;
    if (configWatcher->files().contains(path)) return;
    configWatcher->addPath(path);
}

void MainWindow::configFileChanged(QString path) {
    UNREFERENCED_PARAMETER(path);
    //Editors and QSettings alike save by replacing the file instead of editing it in place.
    //That drops the path from the watcher and leaves it missing for a moment, so re-arm and
    //re-read once the save has settled rather than reading a half written file.
    QTimer::singleShot(250, this, SLOT(reloadWatchedConfigs()));
}

void MainWindow::reloadWatchedConfigs() {
    watchConfigFile(config->DOTA_CONFIG_PATH);
    loadDotaOptions();
}

void MainWindow::setupWebLinkProtoHandlers() {
     Registry r;
     bool s = r.createWebProtoKeys(config->EUROPATH+"/xpam.exe");
     if (s) Logger::log("Web link proto initialized", config);
     else Logger::log("Web link proto not initialized", config);
}

void MainWindow::showServerStatus() {
    qDebug() << "server status update";
    QString status = Rest::getSeverStatus();
    if (""!=status) {
        ui->label_serverStatus->setText(status);
        ui->label_serverStatus->setStyleSheet("QLabel {color:#55aa00}");
    }
    else {
        ui->label_serverStatus->setText("Could not fetch server status.");
        ui->label_serverStatus->setStyleSheet("QLabel {color:red}");
    }
}

void MainWindow::on_pushButton_download_126_clicked()
{
    startW3Download(126);
}

void MainWindow::on_pushButton_download_128_clicked()
{
    startW3Download(128);
}

void MainWindow::on_pushButton_download_129_clicked()
{
    startW3Download(129);
}

//Download -> extract -> quick patch for the given version, blocking on a modal until everything finishes
void MainWindow::startW3Download(int version)
{
    if (this->currentTorrentVersionDl!=0) return;

    QString shortVersion = config->getW3ShortVersion(w3KeyForPostfix(QString::number(version)));
    QString baseDir = QFileDialog::getExistingDirectory(this, "Select where to install Warcraft III "+shortVersion);
    if (baseDir.isEmpty()) {  //On Cancel it returns empty
        return;
    }
    QString target = QDir::cleanPath(baseDir+"/Warcraft_III_"+shortVersion);

    QMessageBox confirm(this);
    confirm.setIcon(QMessageBox::Question);
    confirm.setWindowTitle("Install Warcraft III "+shortVersion);
    confirm.setText("Warcraft III "+shortVersion+" will be downloaded and installed to:\n\n"+QDir::toNativeSeparators(target));
    QDir targetDir(target);
    if (targetDir.exists() && !targetDir.isEmpty()) {
        confirm.setInformativeText("This folder already exists and is not empty. Existing files will be overwritten.");
    }
    QPushButton *continueButton = confirm.addButton("Continue", QMessageBox::AcceptRole);
    confirm.addButton(QMessageBox::Cancel);
    confirm.setDefaultButton(continueButton);
    confirm.exec();
    if (confirm.clickedButton() != continueButton) {
        return;
    }

    Logger::log("W3 "+shortVersion+" download target: "+target, config);

    this->currentW3DlTarget = target;
    this->currentW3DlArchive.clear();
    this->currentTorrentVersionDl = version;

    this->w3DlDialog = new W3DownloadDialog(this);
    connect(this->w3DlDialog, SIGNAL(cancelRequested()), this, SIGNAL(cancelTorrentDownload()));
    this->w3DlDialog->setStage("Downloading Warcraft III "+shortVersion+" to "+QDir::toNativeSeparators(config->APPDATA)+"...", true);
    this->w3DlDialog->show();

    this->initTorrentDownload();
}

void MainWindow::initTorrentDownload()
{
    QString magnetLink = config->W3_MAGNET_129;
    if (this->currentTorrentVersionDl == 126) {
        magnetLink=config->W3_MAGNET_126;
    }
    else if (this->currentTorrentVersionDl == 128) {
        magnetLink=config->W3_MAGNET_128;
    }

    tdl=new TorrentDownloader(magnetLink, config->APPDATA);
    tdlt=new QThread();
    tdl->moveToThread(tdlt);

    connect(tdl, SIGNAL(progress(int)), this->w3DlDialog, SLOT(setProgress(int)));
    connect(tdl, SIGNAL(downloadedFile(QString)), this, SLOT(handleTorrentFile(QString)));
    connect(tdl, SIGNAL(finished(int)), this, SLOT(handleTorrentFinished(int)));
    connect(tdl, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    connect(tdlt, SIGNAL(started()), tdl, SLOT(download()));
    connect(this, SIGNAL(cancelTorrentDownload()), tdl, SLOT(cancelDownload()));

    tdlt->start();
}

void MainWindow::handleTorrentFile(QString path)
{
    Logger::log("Torrent downloaded file: "+path, config);
    this->currentW3DlArchive = path;
}

void MainWindow::handleTorrentFinished(int code)
{
    Logger::log("tdl UI: received finished("+QString::number(code)+")", config);
    //Stale finish for a downloader that was already cleaned up
    if (tdl==nullptr || QObject::sender()!=tdl) return;

    tdlt->quit();
    tdl->deleteLater();
    tdlt->deleteLater();
    tdl=nullptr;
    tdlt=nullptr;

    if (code!=0) {
        if (code==2) {
            status("Download cancelled");
        }
        else {
            status("Download failed with error code "+QString::number(code));
        }
        resetW3DownloadUi();
        Logger::log("tdl UI: download dialog reset", config);
        return;
    }

    extractW3Archive();
}

void MainWindow::extractW3Archive()
{
    if (this->currentW3DlArchive.isEmpty() || !QFile::exists(this->currentW3DlArchive)) {
        finishW3Download(false, "Download finished but the archive could not be found in "+config->APPDATA);
        return;
    }

    Logger::log("Extracting "+this->currentW3DlArchive+" to "+this->currentW3DlTarget, config);
    status("Extracting Warcraft III to "+this->currentW3DlTarget);

    //Extraction can't be cancelled
    this->w3DlDialog->setStage("Extracting Warcraft III to "+QDir::toNativeSeparators(this->currentW3DlTarget)+"...", false);

    W3Extractor *extractor = new W3Extractor(this->currentW3DlArchive, this->currentW3DlTarget);
    QThread *extractorThread = new QThread();
    extractor->moveToThread(extractorThread);

    connect(extractorThread, SIGNAL(started()), extractor, SLOT(extract()));
    connect(extractor, SIGNAL(progress(int)), this->w3DlDialog, SLOT(setProgress(int)));
    connect(extractor, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    connect(extractor, SIGNAL(finished(bool, QString)), this, SLOT(handleW3ExtractFinished(bool, QString)));

    connect(extractor, SIGNAL(finished(bool, QString)), extractorThread, SLOT(quit()));
    connect(extractorThread, SIGNAL(finished()), extractor, SLOT(deleteLater()));
    connect(extractorThread, SIGNAL(finished()), extractorThread, SLOT(deleteLater()));

    extractorThread->start();
}

void MainWindow::handleW3ExtractFinished(bool ok, QString error)
{
    if (!ok) {
        Logger::log("W3 extraction failed: "+error, config);
        finishW3Download(false, "Extracting Warcraft III failed: "+error);
        return;
    }
    Logger::log("W3 extraction finished", config);
    installQuickPatchIntoW3Target();
}

//Fetches the per-version quick loader patch from update.json into the freshly extracted W3
void MainWindow::installQuickPatchIntoW3Target()
{
    if (updateInProgress) {
        finishW3Download(false, "Warcraft III was extracted, but the loader files could not be installed because another update is running. They will be installed on next client start once the game path is set.");
        return;
    }

    this->w3DlDialog->setStage("Installing loader files...", false);
    status("Installing loader files into "+this->currentW3DlTarget);

    QString modeKey = w3KeyForPostfix(QString::number(this->currentTorrentVersionDl));

    isStartupUpdate=false;
    updater=new Updater(config, 6, config->getQuickJsonKey(modeKey));
    updater->setW3PathOverride(this->currentW3DlTarget);
    upt=new QThread();
    updater->moveToThread(upt);

    QObject::connect(upt, SIGNAL(started()), updater, SLOT(startUpdate()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), this, SLOT(updateFinished(bool, bool, bool, bool, int)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), this, SLOT(logUpdate(QString)));
    QObject::connect(updater, SIGNAL(sendLine(QString)), ui->textBrowserUpdate, SLOT(append(QString)), Qt::QueuedConnection);
    QObject::connect(updater, SIGNAL(modifyLastLine(QString)), this, SLOT(modifyLastLineSlot(QString)));

    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), upt, SLOT(quit()));
    QObject::connect(updater, SIGNAL(updateFinished(bool, bool, bool, bool, int)), updater, SLOT(deleteLater()));
    QObject::connect(upt, SIGNAL(finished()), upt, SLOT(deleteLater()));

    updateInProgress=true;

    upt->start();
}

void MainWindow::finishW3Download(bool ok, QString message)
{
    QString modeKey = w3KeyForPostfix(QString::number(this->currentTorrentVersionDl));
    QString shortVersion = config->getW3ShortVersion(modeKey);
    QString target = this->currentW3DlTarget;
    QString archive = this->currentW3DlArchive;

    resetW3DownloadUi();

    if (ok) {
        //Always switch to the fresh install, replacing any previously set path
        QSettings settings(config->XPAM_CONFIG_PATH, QSettings::IniFormat);
        setNewW3PathSetting(modeKey, &settings, target);

        Logger::log("W3 "+shortVersion+" installed to "+target+", game path set", config);
        status("Warcraft III "+shortVersion+" installed");

        QMessageBox msgBox(this);
        msgBox.setIcon(QMessageBox::Information);
        msgBox.setWindowTitle("Warcraft III installed");
        msgBox.setText("Warcraft III "+shortVersion+" was successfully installed to "+target+" and set as your game path.");
        msgBox.setInformativeText("Do you want to delete the temporarily downloaded archive?\n"+QDir::toNativeSeparators(archive));
        msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        msgBox.setDefaultButton(QMessageBox::Yes);

        if (msgBox.exec() == QMessageBox::Yes) {
            if (QFile::remove(archive)) {
                Logger::log("Deleted "+archive, config);
            }
            else {
                Logger::log("Could not delete "+archive, config);
                status("Could not delete "+QDir::toNativeSeparators(archive));
            }
        }
        return;
    }

    Logger::log(message, config);
    status(message);

    QMessageBox msgBox(this);
    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setText(message);
    QPushButton *openButton = msgBox.addButton("Open folder", QMessageBox::ActionRole);
    msgBox.addButton("Close", QMessageBox::RejectRole);

    msgBox.exec();

    if (msgBox.clickedButton() == openButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(target).exists() ? target : config->APPDATA));
    }
}

void MainWindow::resetW3DownloadUi()
{
    this->currentTorrentVersionDl = 0;
    this->currentW3DlTarget.clear();
    this->currentW3DlArchive.clear();

    if (this->w3DlDialog) {
        this->w3DlDialog->finish();
        this->w3DlDialog->deleteLater();
        this->w3DlDialog=nullptr;
    }
}


