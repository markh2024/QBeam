#include "mainwindow.h"
#include "aboutdialog.h"
#include "secrets.h"
#include <QDialogButtonBox>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QMenu>
#include <QToolButton>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QHeaderView>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <QTimeZone>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <QStyle>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUrl>
#include <QStandardPaths>

static const QString WEBROOT = "/domains/eliteprojects.x10host.com/public_html";

// Local .../public_html/x/y maps to WEBROOT/x/y; empty if outside public_html
static QString remoteFor(const QString &local)
{
    const int at = local.indexOf("/public_html/");
    return at < 0 ? QString() : WEBROOT + local.mid(at + 12);
}

// Quote a value for an lftp command
static QString quote(QString v)
{
    v.replace('\\', "\\\\").replace('"', "\\\"");
    return '"' + v + '"';
}

// MSYS2 lftp wants /c/dir, not C:/dir
static QString lftpPath(QString p)
{
#ifdef Q_OS_WIN
    if (p.size() > 1 && p[1] == ':')
        p = '/' + p.left(1).toLower() + p.mid(2);
#endif
    return p;
}

// One line of "cls -F": folders end in '/', links in '@'
static void addEntry(QTreeWidgetItem *parent, QString name)
{
    const bool dir = name.endsWith('/');
    if (dir || name.endsWith('@')) name.chop(1);
    if (name.isEmpty() || name == "." || name == "..") return;
    auto *item = new QTreeWidgetItem(parent, {name});
    item->setData(0, Qt::UserRole, parent->data(0, Qt::UserRole).toString() + '/' + name);
    item->setIcon(0, QApplication::style()->standardIcon(
        dir ? QStyle::SP_DirIcon : QStyle::SP_FileIcon));
    if (dir) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(std::make_unique<Ui::MainWindow>())
{
    ui->setupUi(this);
    QSettings s;
    dbUser = s.value("db/user").toString();
    dbName = s.value("db/name").toString();
    ftpHost = s.value("ftp/host", "ftp.eliteprojects.x10host.com").toString();
    ftpUser = s.value("ftp/user", "eliteel5").toString();

    localModel.setRootPath(QDir::homePath());
    ui->LocalFiles->setModel(&localModel);
    ui->LocalFiles->setRootIndex(localModel.index(QDir::homePath()));
    ui->FilesTransferTable->setModel(&queue);
    ui->FilesTransferTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->FilesTransferTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (QHeaderView *h : {ui->LocalFiles->header(), ui->RemoteFiles->header()}) {
        h->setStretchLastSection(false);
        h->setSectionResizeMode(QHeaderView::ResizeToContents);
    }

    connect(ui->actionDB_Details, &QAction::triggered, this, [this] {
        if (ask("Database name", dbName)) QSettings().setValue("db/name", dbName);
    });
    connect(ui->actionUser_Details, &QAction::triggered, this, [this] {
        if (ask("MariaDB user", dbUser) && ask("MariaDB password", dbPass, true))
            QSettings().setValue("db/user", dbUser);   // password is never saved
    });
    connect(ui->actionTest_Connection, &QAction::triggered, this, &MainWindow::testDatabase);
    connect(ui->actionSite_Details, &QAction::triggered, this, &MainWindow::editSite);

    connect(ui->actionList_Remote, &QAction::triggered, this, [this] {
        QString dir = WEBROOT;
        if (lftp.state() == QProcess::NotRunning && ask("Remote directory to list", dir))
            setRemoteRoot(dir);
    });
    connect(ui->actionDisconnect, &QAction::triggered, this, &MainWindow::disconnectRemote);
    connect(ui->actionExit, &QAction::triggered, this, &QWidget::close);
    connect(ui->RemoteFiles, &QTreeWidget::itemExpanded, this, &MainWindow::listDir);
    setRemoteRoot(WEBROOT);
    connect(ui->actionUpload, &QAction::triggered, this, &MainWindow::uploadSelected);
    connect(ui->actionShow_Pending, &QAction::triggered, this, [this] { showAll = false; loadFiles(); });
    connect(ui->actionShow_All, &QAction::triggered, this, [this] { showAll = true; loadFiles(); });
    connect(ui->actionMark_Done, &QAction::triggered, this, [this] {
        const auto rows = ui->FilesTransferTable->selectionModel()->selectedRows();
        if (rows.isEmpty() || QMessageBox::question(this, "QBeam",
                QString("Mark %1 file(s) done without uploading?").arg(rows.size()))
                != QMessageBox::Yes) return;
        for (const QModelIndex &i : rows)
            markDone(i.data(Qt::UserRole).toString(), i.data(Qt::UserRole + 1).toString(), false);
        loadFiles();
    });

    lftp.setProcessChannelMode(QProcess::MergedChannels);
    connect(&lftp, &QProcess::readyReadStandardOutput, this, [this] {
        while (lftp.canReadLine()) {
            const QString line = QString::fromUtf8(lftp.readLine()).trimmed();
            log("<< " + line);
            const QStringList f = line.split('|');
            if (f.size() == 3 && f[0] == "QBEAM-OK") markDone(f[1], f[2], true);
            if (line.startsWith("QBEAM-DL|")) recordDownload(line.mid(9));
            if (line.startsWith("QBEAM-")) step();
            if (listing && listTarget) addEntry(listTarget, line);
        }
    });
    connect(&lftp, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
        log(st == QProcess::NormalExit && code == 0 ? "OK: lftp finished."
                                                    : "ERROR: lftp failed.");
        const bool ok = st == QProcess::NormalExit && code == 0;
        if (ok) saveSecret("ftp", ftpPass);   // only ever save one that worked
        else ftpPass.clear();
        if (bar->maximum() == 0) bar->setRange(0, 1);
        if (ok && !listing) bar->setValue(bar->maximum());
        bar->setFormat(ok ? "Finished" : "Failed");
        if (!listing) { loadFiles(); return; }
        if (!ok && listTarget) {    // let the folder be expanded again
            qDeleteAll(listTarget->takeChildren());
            listTarget->setData(0, Qt::UserRole + 1, false);
            listTarget->setExpanded(false);
        }
    });
    connect(&lftp, &QProcess::errorOccurred, this, [this] {
        log("ERROR: " + lftp.errorString());
    });
    queue.setHorizontalHeaderLabels({"Local file", "Status", "Done",
        "Altered date", "Altered time", "File date", "File time", "Uploaded date",
        "Uploaded time", "Downloaded date", "Downloaded time", "URL"});
    QHeaderView *head = ui->FilesTransferTable->horizontalHeader();
    head->setSectionResizeMode(QHeaderView::Interactive);   // drag to resize
    head->resizeSection(0, 380);
    head->restoreState(s.value("ui/columns").toByteArray());
    ui->RemoteFiles->setSelectionMode(QAbstractItemView::ExtendedSelection);
    bar = new QProgressBar(this);
    bar->setRange(0, 1);
    bar->setValue(0);
    bar->setFormat("Idle");
    ui->statusbar->addPermanentWidget(bar, 1);
    connect(ui->actionDownload, &QAction::triggered, this, &MainWindow::downloadSelected);
    auto *refresh = new QTimer(this);   // show what the watcher has found
    connect(refresh, &QTimer::timeout, this, [this] {
        if (QSqlDatabase::database("main", false).isOpen()
            && lftp.state() == QProcess::NotRunning) loadFiles(true);
    });
    refresh->start(10000);
    connect(ui->actionHow_To, &QAction::triggered, this, [this] {
        auto *d = new QDialog(this);
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowTitle("How to use QBeam");
        d->resize(560, 520);
        auto *text = new QTextBrowser(d);
        text->setHtml(R"(
<h3>Before you start</h3>
<p>MariaDB must be running, with the <b>qbeamd</b> watcher service recording your website folder.</p>
<h3>Upload changed files</h3>
<ol><li><b>Files &gt; Show Pending</b> (F5) and enter the database password.</li>
<li>Select rows (Ctrl or Shift for several).</li>
<li><b>Upload Selected</b>, check the destinations, confirm and enter the FTP password.</li></ol>
<p>Only files inside <b>public_html</b> are uploaded.</p>
<h3>Refresh the local table</h3>
<p>After removing or changing records, press <b>Refresh table</b> above the top-left table (Ctrl+R). It keeps the current Pending or All view.</p>
<h3>Refresh the remote tree</h3>
<p>After an upload, right-click a remote folder and choose <b>Refresh folder</b>, or select it and press F6. Choosing a file refreshes its folder. Open subfolders close again.</p>
<h3>SQL Console</h3>
<p><b>Database &gt; SQL Console</b> (Ctrl+E) opens a separate window.</p>
<ul><li>The tree on the left lists your databases. Open one to see its tables, views, procedures, functions and triggers, then open a table to see its columns. The current database is in <b>bold</b>.</li>
<li>Double-click an item to put a statement in the editor. Nothing runs until you press Run. For a procedure or function, replace the comment with your values.</li>
<li>To change the current database, double-click it and run the <b>USE</b> line.</li>
<li>Right-click an item and choose <b>Show definition</b> to see how it was created.</li>
<li>The tree refreshes after each Run, every 10 seconds, and with <b>Refresh tree</b>.</li>
<li><b>Run</b> (Ctrl+Return) runs the highlighted text, or everything if nothing is highlighted.</li>
<li>Results are in the middle (up to 5000 rows each). The report below shows OK or FAILED with the error.</li>
<li>Copy and paste with Ctrl+C and Ctrl+V. Changes are permanent; you are asked before DELETE, UPDATE, DROP, TRUNCATE or ALTER.</li>
<li>The report is also saved to <b>sql.log</b> in QBeam's application data folder.</li></ul>
<h3>Colours</h3>
<p>Amber: altered, waiting to upload. Red: deleted (see <b>Show All</b>).</p>
<h3>Download</h3>
<ol><li>Expand folders in the remote tree.</li><li>Select files.</li>
<li><b>Download Selected</b>. This overwrites your local copies.</li></ol>
<h3>Other actions</h3>
<p><b>Mark Selected Done</b>: clear files already on the site, without uploading.<br>
<b>List Remote Folder</b>: start the tree somewhere else.<br>
<b>Close Remote Connection</b> (Ctrl+D): stop a transfer and forget the FTP password.<br>
<b>Database / Remote Site menus</b>: change login details and test the database.<br>
<b>Exit</b>: Ctrl+Q.</p>)");
        auto *box = new QDialogButtonBox(QDialogButtonBox::Close, d);
        connect(box, &QDialogButtonBox::rejected, d, &QDialog::close);
        auto *v = new QVBoxLayout(d);
        v->addWidget(text);
        v->addWidget(box);
        d->show();
    });
    connect(ui->actionAbout_App, &QAction::triggered, this, [this] {
        QMessageBox::about(this, "About QBeam", "<h2>QBeam 0.1</h2><p>Tracks changes to your "
            "website files in MariaDB and transfers them over FTP with TLS using lftp.</p>"
            "<p>Built with Qt " + QString(qVersion()) + "<br>Elite Services</p>");
    });
    connect(ui->actionAbout_Author, &QAction::triggered, this, [this] { AboutDialog(this).exec(); });
    // Desktop theme icon if there is one, otherwise a built-in Qt icon
    const auto icon = [this](QAction *a, const char *theme, QStyle::StandardPixmap fallback) {
        a->setIcon(QIcon::fromTheme(theme, style()->standardIcon(fallback)));
    };
    icon(ui->actionShow_Pending, "view-refresh", QStyle::SP_BrowserReload);
    icon(ui->actionShow_All, "view-list-details", QStyle::SP_FileDialogDetailedView);
    icon(ui->actionUpload, "go-up", QStyle::SP_ArrowUp);
    icon(ui->actionDownload, "go-down", QStyle::SP_ArrowDown);
    icon(ui->actionMark_Done, "dialog-ok-apply", QStyle::SP_DialogApplyButton);
    icon(ui->actionExit, "application-exit", QStyle::SP_DialogCloseButton);
    icon(ui->actionDB_Details, "server-database", QStyle::SP_DriveHDIcon);
    icon(ui->actionUser_Details, "user-identity", QStyle::SP_FileDialogInfoView);
    icon(ui->actionTest_Connection, "network-connect", QStyle::SP_DialogYesButton);
    icon(ui->actionSite_Details, "network-server", QStyle::SP_DriveNetIcon);
    icon(ui->actionList_Remote, "folder-remote", QStyle::SP_DirOpenIcon);
    icon(ui->actionDisconnect, "network-disconnect", QStyle::SP_DialogCancelButton);
    icon(ui->actionHow_To, "help-contents", QStyle::SP_DialogHelpButton);
    icon(ui->actionAbout_App, "help-about", QStyle::SP_MessageBoxInformation);
    icon(ui->actionAbout_Author, "user-info", QStyle::SP_FileDialogContentsView);
    ui->toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(ui->actionForget, &QAction::triggered, this, [this] {
        delete sqlWindow;
        forgetSecret("db");
        forgetSecret("ftp");
        dbPass.clear();
        ftpPass.clear();
        QSqlDatabase::database("main", false).close();
        log("Saved passwords removed.");
    });
    addRefreshAndSql();
    checkTools();
}

void MainWindow::addRefreshAndSql()
{
    // Refresh button above the top-left table
    auto *reload = new QAction(ui->actionShow_Pending->icon(), "Refresh table", this);
    reload->setShortcut(QKeySequence("Ctrl+R"));
    addAction(reload);
    connect(reload, &QAction::triggered, this, [this] { loadFiles(); });
    auto *pane = new QWidget;
    pane->setSizePolicy(ui->FilesTransferTable->sizePolicy());
    auto *button = new QToolButton;
    button->setDefaultAction(reload);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto *v = new QVBoxLayout(pane);
    v->setContentsMargins(0, 0, 0, 0);
    const int at = ui->leftSplit->indexOf(ui->FilesTransferTable);
    v->addWidget(button, 0, Qt::AlignLeft);
    v->addWidget(ui->FilesTransferTable);
    ui->leftSplit->insertWidget(at, pane);

    auto *sql = new QAction("SQL Console...", this);
    sql->setShortcut(QKeySequence("Ctrl+E"));
    ui->menuDatabase->addSeparator();
    ui->menuDatabase->addAction(sql);
    connect(sql, &QAction::triggered, this, &MainWindow::openSqlConsole);
    ui->FilesTransferTable->addActions({reload, sql});
    ui->FilesTransferTable->setContextMenuPolicy(Qt::ActionsContextMenu);

    // Right-click (or F6) on the remote tree re-reads a folder
    auto *remote = new QAction(ui->actionShow_Pending->icon(), "Refresh remote folder", this);
    remote->setShortcut(QKeySequence("F6"));
    ui->menuRemote_Site->addAction(remote);
    connect(remote, &QAction::triggered, this,
            [this] { refreshRemote(ui->RemoteFiles->currentItem()); });
    ui->RemoteFiles->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->RemoteFiles, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QTreeWidgetItem *item = ui->RemoteFiles->itemAt(p);
        if (!item) return;
        QMenu menu;
        connect(menu.addAction("Refresh folder"), &QAction::triggered, this,
                [this, item] { refreshRemote(item); });
        menu.addAction(ui->actionDownload);
        menu.exec(ui->RemoteFiles->viewport()->mapToGlobal(p));
    });
}

// A file refreshes the folder holding it; nothing selected refreshes the top
void MainWindow::refreshRemote(QTreeWidgetItem *item)
{
    if (lftp.state() != QProcess::NotRunning) { log("lftp is busy, try again in a moment."); return; }
    if (!item) item = ui->RemoteFiles->topLevelItem(0);
    if (item && item->childIndicatorPolicy() != QTreeWidgetItem::ShowIndicator)
        item = item->parent();
    if (!item) return;
    const bool open = item->isExpanded();
    listTarget = nullptr;
    qDeleteAll(item->takeChildren());
    item->setData(0, Qt::UserRole + 1, false);
    if (open) listDir(item);
    else item->setExpanded(true);   // expanding lists it
}

void MainWindow::openSqlConsole()
{
    if (!openDb()) return;
    if (!sqlWindow) {
        sqlWindow = new SqlConsole(QSqlDatabase::database("main"), this);
        connect(sqlWindow, &SqlConsole::executed, this, [this] { loadFiles(true); });
    }
    sqlWindow->show();
    sqlWindow->raise();
    sqlWindow->activateWindow();
}

void MainWindow::log(const QString &text)
{
    ui->TxtReports->appendPlainText(
        QDateTime::currentDateTime().toString("[HH:mm:ss] ") + text);
}

bool MainWindow::ask(const QString &label, QString &value, bool secret)
{
    bool ok = false;
    const QString v = QInputDialog::getText(this, "QBeam", label,
        secret ? QLineEdit::Password : QLineEdit::Normal, value, &ok);
    if (ok) value = v;
    return ok;
}

void MainWindow::checkTools()
{
    for (const char *tool : {"lftp", "mariadb"}) {
        const QString path = QStandardPaths::findExecutable(tool);
        log(QString(tool) + (path.isEmpty() ? ": MISSING (run the setup script)" : ": " + path));
    }
    log(QSqlDatabase::isDriverAvailable("QMARIADB") || QSqlDatabase::isDriverAvailable("QMYSQL")
            ? "Qt MariaDB driver: available" : "Qt MariaDB driver: MISSING");
}

void MainWindow::testDatabase()
{
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(
            QSqlDatabase::isDriverAvailable("QMARIADB") ? "QMARIADB" : "QMYSQL", "test");
        db.setHostName("localhost");
        db.setDatabaseName(dbName);
        db.setUserName(dbUser);
        if (dbPass.isEmpty()) dbPass = loadSecret("db");
        db.setPassword(dbPass);
        log(">> Testing local database " + dbName);
        log(db.open() ? "<< Connection OK" : "<< " + db.lastError().text());
    }
    QSqlDatabase::removeDatabase("test");
}

void MainWindow::editSite()
{
    if (ask("FTP host", ftpHost) && ask("FTP user", ftpUser)
        && ask("FTP password", ftpPass, true)) {
        QSettings s;
        s.setValue("ftp/host", ftpHost);
        s.setValue("ftp/user", ftpUser);
    }
}

bool MainWindow::openDb()
{
    QSqlDatabase db = QSqlDatabase::database("main", false);
    if (db.isValid() && db.isOpen()) return true;
    if (dbUser.isEmpty()) dbUser = "root";
    if (dbName.isEmpty()) dbName = "FTPUploads";
    if (dbPass.isEmpty()) dbPass = loadSecret("db");
    if (dbPass.isEmpty() && !ask("MariaDB password for " + dbUser, dbPass, true)) return false;
    if (!db.isValid())
        db = QSqlDatabase::addDatabase(
            QSqlDatabase::isDriverAvailable("QMARIADB") ? "QMARIADB" : "QMYSQL", "main");
    db.setHostName("localhost");
    db.setDatabaseName(dbName);
    db.setUserName(dbUser);
    db.setPassword(dbPass);
    if (db.open()) { saveSecret("db", dbPass); return true; }
    log("ERROR: " + db.lastError().text());
    dbPass.clear();
    return false;
}

void MainWindow::loadFiles(bool quiet)
{
    if (!openDb()) return;
    QSqlQuery q(QSqlDatabase::database("main"));
    const QString f = "DATE_FORMAT(TIMESTAMP(%1),'%Y-%m-%d %H:%i:%s')";
    if (!q.exec("SELECT Id, CONCAT(" + f.arg("FileDate,FileTime") + ",'/',FileSize), FilePath, Status, "
                "IF(Done,'yes','no'), WebsiteURL, " + f.arg("DateAltered,TimeAltered") + ',' + f.arg("FileDate,FileTime")
                + ',' + f.arg("DateUploaded,TimeUploaded") + ',' + f.arg("DateDownloaded,TimeDownloaded") + " FROM files "
                + (showAll ? "" : "WHERE NOT Done AND NOT Deleted ") + "ORDER BY FilePath")) {
        log("ERROR: " + q.lastError().text());
        return;
    }
    QTableView *t = ui->FilesTransferTable;
    QSet<QString> selected;
    for (const QModelIndex &i : t->selectionModel()->selectedRows())
        selected << i.data(Qt::UserRole).toString();
    const int scroll = t->verticalScrollBar()->value();

    queue.removeRows(0, queue.rowCount());
    while (q.next()) {
        const QString status = q.value(3).toString(), done = q.value(4).toString();
        QList<QStandardItem *> row;
        for (int i : {2, 3, 4}) row << new QStandardItem(q.value(i).toString());
        for (int i : {6, 7, 8, 9}) {   // UTC in the database, local time on screen
            QDateTime d = QDateTime::fromString(q.value(i).toString(), "yyyy-MM-dd HH:mm:ss");
            d.setTimeZone(QTimeZone::utc());
            d = d.toLocalTime();
            row << new QStandardItem(d.toString("dd/MM/yyyy"))
                << new QStandardItem(d.toString("HH:mm:ss"));
        }
        row << new QStandardItem(q.value(5).toString());
        row[0]->setData(q.value(0), Qt::UserRole);
        row[0]->setData(q.value(1), Qt::UserRole + 1);
        const QString colour = status == "deleted" ? "#f4a6a6"
                             : status == "altered" && done == "no" ? "#ffd27f" : "";
        if (!colour.isEmpty())
            for (QStandardItem *item : row) item->setBackground(QColor(colour));
        queue.appendRow(row);
        if (selected.contains(q.value(0).toString()))
            t->selectionModel()->select(queue.index(queue.rowCount() - 1, 0),
                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    t->verticalScrollBar()->setValue(scroll);
    if (!quiet) log(QString("%1 file(s) listed.").arg(queue.rowCount()));
}

void MainWindow::step()
{
    if (bar->maximum() > 0) bar->setValue(bar->value() + 1);
}

void MainWindow::downloadSelected()
{
    const QString root = QSettings().value("local/root",
        QDir::homePath() + "/eliteprojects.x10host.com").toString() + "/public_html";
    QStringList cmds, targets;
    for (QTreeWidgetItem *item : ui->RemoteFiles->selectedItems()) {
        const QString remote = item->data(0, Qt::UserRole).toString();
        if (item->childIndicatorPolicy() == QTreeWidgetItem::ShowIndicator
            || !remote.startsWith(WEBROOT + '/')) continue;
        const QString local = root + remote.mid(WEBROOT.size());
        QDir().mkpath(QFileInfo(local).path());
        targets << local;
        cmds << "get " + quote(remote) + " -o " + quote(lftpPath(local))
             << "echo " + quote("QBEAM-DL|" + local);
    }
    if (targets.isEmpty()) { log("Select one or more files in the remote tree."); return; }
    if (QMessageBox::question(this, "QBeam",
            "Download and OVERWRITE these local files?\n\n" + targets.mid(0, 10).join('\n')
            + (targets.size() > 10 ? "\n..." : "")) == QMessageBox::Yes)
        runLftp(cmds, false);
}

// Store the new date/size too, so the watcher does not report our own download
void MainWindow::recordDownload(const QString &local)
{
    if (!openDb()) return;
    const QFileInfo info(local);
    QSqlQuery q(QSqlDatabase::database("main"));
    q.prepare("INSERT INTO files (PathKey,WebsiteURL,FileName,FilePath,FileSize,FileDate,FileTime,"
        "DateDownloaded,TimeDownloaded,Done,Status) VALUES (SHA2(?,256),?,?,?,?,?,?,UTC_DATE(),UTC_TIME(),TRUE,'synced') "
        "ON DUPLICATE KEY UPDATE FileSize=VALUES(FileSize), FileDate=VALUES(FileDate), FileTime=VALUES(FileTime), "
        "DateDownloaded=UTC_DATE(), TimeDownloaded=UTC_TIME(), Done=TRUE, Deleted=FALSE, Status='synced'");
    for (const QVariant &v : {QVariant(local),
             QVariant("ftp://" + ftpHost + remoteFor(local)), QVariant(info.fileName()),
             QVariant(local), QVariant(info.size()),
             QVariant(info.lastModified().toUTC().toString("yyyy-MM-dd")),
             QVariant(info.lastModified().toUTC().toString("HH:mm:ss"))})
        q.addBindValue(v);
    if (!q.exec()) log("ERROR: " + q.lastError().text());
}

// stamp = date/size seen at listing time: a file altered since then stays pending
void MainWindow::markDone(const QString &id, const QString &stamp, bool uploaded)
{
    if (!openDb()) return;
    QSqlQuery q(QSqlDatabase::database("main"));
    q.prepare(QString("UPDATE files SET Done=TRUE, DateCompleted=UTC_DATE(), TimeCompleted=UTC_TIME()")
              + (uploaded ? ", DateUploaded=UTC_DATE(), TimeUploaded=UTC_TIME()" : "")
              + " WHERE Id=? AND NOT Deleted AND "
                "CONCAT(DATE_FORMAT(TIMESTAMP(FileDate,FileTime),'%Y-%m-%d %H:%i:%s'),'/',FileSize)=?");
    q.addBindValue(id);
    q.addBindValue(stamp);
    if (!q.exec()) log("ERROR: " + q.lastError().text());
}

void MainWindow::uploadSelected()
{
    const auto rows = ui->FilesTransferTable->selectionModel()->selectedRows();
    QStringList cmds, targets;
    for (const QModelIndex &i : rows) {
        if (i.siblingAtColumn(1).data().toString() == "deleted") continue;
        const QString remote = remoteFor(i.data().toString());
        if (remote.isEmpty()) {
            log("SKIPPED (not in public_html): " + i.data().toString());
            continue;
        }
        targets << remote;
        const QString dir = remote.left(remote.lastIndexOf('/'));
        cmds << "mkdir -p -f " + quote(dir)
             << "put " + quote(lftpPath(i.data().toString())) + " -o " + quote(remote)
             << "echo " + quote("QBEAM-OK|" + i.data(Qt::UserRole).toString() + '|'
                                + i.data(Qt::UserRole + 1).toString());
    }
    if (cmds.isEmpty()) { log("Select one or more files first."); return; }
    if (QMessageBox::question(this, "QBeam",
            QString("Upload %1 file(s) to the live site?\n\n").arg(targets.size())
                + targets.mid(0, 10).join('\n') + (targets.size() > 10 ? "\n..." : ""))
            == QMessageBox::Yes)
        runLftp(cmds, false);
}

void MainWindow::runLftp(const QStringList &commands, bool isListing)
{
    if (lftp.state() != QProcess::NotRunning) { log("lftp is busy."); return; }
    if (ftpPass.isEmpty()) ftpPass = loadSecret("ftp");
    if (ftpPass.isEmpty()) editSite();
    if (ftpPass.isEmpty()) return;

    listing = isListing;
    for (const QString &c : commands) log(">> " + c);

    // Commands go through stdin, so the password never touches the disk
    QStringList script{"set cmd:fail-exit yes", "set ftp:ssl-force true",
        "set ftp:ssl-protect-data true", "set ssl:verify-certificate true",
        "set ssl:check-hostname false",   // as in the original script
        "open " + quote("ftp://" + ftpHost),
        "user " + quote(ftpUser) + ' ' + quote(ftpPass)};
    script << "set xfer:clobber yes" << "set xfer:use-temp-file yes" << commands << "bye";
    const int files = commands.filter("QBEAM-").size();
    bar->setRange(0, files > 1 ? files : 0);   // one file or a listing: busy animation
    bar->setValue(0);
    bar->setFormat("%v of %m files");
    lftp.start("lftp", QStringList{});
    lftp.write((script.join('\n') + '\n').toUtf8());
    lftp.closeWriteChannel();
}

void MainWindow::setRemoteRoot(const QString &path)
{
    listTarget = nullptr;
    ui->RemoteFiles->clear();
    auto *root = new QTreeWidgetItem(ui->RemoteFiles, {path});
    root->setData(0, Qt::UserRole, path);
    root->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
    root->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
}

void MainWindow::listDir(QTreeWidgetItem *item)
{
    if (item->data(0, Qt::UserRole + 1).toBool()) return;   // already loaded
    if (lftp.state() != QProcess::NotRunning) {
        log("lftp is busy, try again in a moment.");
        item->setExpanded(false);
        return;
    }
    listTarget = item;
    item->setData(0, Qt::UserRole + 1, true);
    runLftp({"cd " + quote(item->data(0, Qt::UserRole).toString()), "cls -1 -a -F"}, true);
    if (lftp.state() == QProcess::NotRunning) {             // password cancelled
        item->setData(0, Qt::UserRole + 1, false);
        item->setExpanded(false);
    }
}

// lftp only stays connected while a command runs: stop it, forget the password
void MainWindow::disconnectRemote()
{
    if (lftp.state() != QProcess::NotRunning) {
        lftp.kill();
        lftp.waitForFinished(3000);
    }
    ftpPass.clear();
    setRemoteRoot(WEBROOT);
    log("Remote connection closed.");
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (lftp.state() != QProcess::NotRunning) {
        if (QMessageBox::question(this, "QBeam",
                "A remote operation is still running. Stop it and exit?")
                != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        disconnectRemote();
    }
    QSettings().setValue("ui/columns",
        ui->FilesTransferTable->horizontalHeader()->saveState());
    event->accept();
}
