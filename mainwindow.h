#pragma once
#include <QFileSystemModel>
#include <QMainWindow>
#include <QProcess>
#include <QPointer>
#include <QProgressBar>
#include <QStandardItemModel>
#include <memory>
#include "ui_mainwindow.h"
#include "sqlconsole.h"

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    void disconnectRemote();
    void refreshRemote(QTreeWidgetItem *item);
    void openSqlConsole();
    void addRefreshAndSql();
    QPointer<SqlConsole> sqlWindow;
    std::unique_ptr<Ui::MainWindow> ui;
    QFileSystemModel localModel;
    QStandardItemModel queue;
    QProcess lftp;
    QString dbUser, dbPass, dbName, ftpHost, ftpUser, ftpPass;
    bool listing = false;

    void log(const QString &text);
    void checkTools();
    void testDatabase();
    void editSite();
    bool openDb();
    void loadFiles(bool quiet = false);
    void downloadSelected();
    void recordDownload(const QString &local);
    void step();
    QProgressBar *bar = nullptr;
    void uploadSelected();
    void markDone(const QString &id, const QString &stamp, bool uploaded);
    bool showAll = false;
    QTreeWidgetItem *listTarget = nullptr;   // folder being listed
    void setRemoteRoot(const QString &path);
    void listDir(QTreeWidgetItem *item);
    void runLftp(const QStringList &commands, bool isListing);
    bool ask(const QString &label, QString &value, bool secret = false);
};
