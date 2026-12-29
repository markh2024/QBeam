// qbeamd: records files under the website folder in FTPUploads.files
#include <QtCore>
#include <QtSql>

static const char *SCHEMA = R"(CREATE TABLE IF NOT EXISTS files (
  Id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
  PathKey CHAR(64) NOT NULL UNIQUE,
  WebsiteURL VARCHAR(2048) NOT NULL,
  FileName VARCHAR(255) NOT NULL,
  FilePath VARCHAR(4096) NOT NULL,
  FileSize BIGINT NOT NULL,
  FileDate DATE NOT NULL,
  FileTime TIME NOT NULL,
  DateUploaded DATE NULL,
  TimeUploaded TIME NULL,
  DateDownloaded DATE NULL,
  TimeDownloaded TIME NULL,
  Done BOOLEAN NOT NULL DEFAULT FALSE,
  DateCompleted DATE NULL,
  TimeCompleted TIME NULL,
  Deleted BOOLEAN NOT NULL DEFAULT FALSE,
  Status VARCHAR(8) NOT NULL DEFAULT 'new',
  DateAltered DATE NULL,
  TimeAltered TIME NULL
) CHARACTER SET utf8mb4 COLLATE utf8mb4_bin)";

// Split an old DATETIME column into date + time, keeping the data.
// Does nothing once the column is already a DATE.
static bool split(const QString &date, const QString &time, const QString &null)
{
    QSqlQuery q;
    if (!q.exec("SELECT DATA_TYPE FROM information_schema.COLUMNS WHERE TABLE_SCHEMA='FTPUploads' "
                "AND TABLE_NAME='files' AND COLUMN_NAME='" + date + "'") || !q.next())
        return false;
    if (q.value(0).toString() != "datetime") return true;
    for (const QString &sql : {
            "ALTER TABLE files ADD COLUMN IF NOT EXISTS " + time + " TIME NULL AFTER " + date,
            "UPDATE files SET " + time + "=TIME(" + date + ")",
            "ALTER TABLE files MODIFY " + date + " DATE " + null + ", MODIFY " + time + " TIME " + null})
        if (!q.exec(sql)) { qCritical().noquote() << q.lastError().text(); return false; }
    qInfo().noquote() << "Split column" << date;
    return true;
}

static bool run(QSqlQuery &q)
{
    if (q.exec()) return true;
    qCritical().noquote() << "SQL:" << q.lastError().text();
    return false;
}

static bool scan(const QString &root, const QString &baseUrl)
{
    // Never mark everything deleted just because the folder is unavailable
    if (!QFileInfo(root).isDir()) { qWarning() << "Folder not found:" << root; return false; }

    QSqlDatabase db = QSqlDatabase::database();
    QHash<QString, QString> known;   // path key -> "size|date" of live rows
    QSqlQuery q(db);
    q.prepare("SELECT PathKey, CONCAT(FileSize,'|',FileDate,' ',FileTime) "
              "FROM files WHERE NOT Deleted");
    if (!run(q)) return false;
    while (q.next()) known.insert(q.value(0).toString(), q.value(1).toString());

    QSqlQuery save(db);
    save.prepare("INSERT INTO files (PathKey,WebsiteURL,FileName,FilePath,FileSize,FileDate,FileTime) "
        "VALUES (?,?,?,?,?,?,?) ON DUPLICATE KEY UPDATE FileSize=VALUES(FileSize), "
        "FileDate=VALUES(FileDate), FileTime=VALUES(FileTime), Deleted=FALSE, Done=FALSE, "
        "DateUploaded=NULL, TimeUploaded=NULL, DateCompleted=NULL, TimeCompleted=NULL, "
        "Status='altered', DateAltered=UTC_DATE(), TimeAltered=UTC_TIME()");

    int changed = 0, gone = 0;
    QDirIterator it(root, QDir::Files | QDir::Hidden | QDir::NoSymLinks,
                    QDirIterator::Subdirectories);
    const QDir base(root);
    while (it.hasNext()) {
        const QString path = it.next();
        const QString rel = base.relativeFilePath(path);
        if (rel.startsWith(".git/") || rel.contains("/.git/")) continue;
        const QFileInfo info = it.fileInfo();
        if (info.fileName().startsWith(".in.")) continue;   // lftp download in progress
        const QString key = QCryptographicHash::hash(path.toUtf8(),
                                QCryptographicHash::Sha256).toHex();
        const QString date = info.lastModified().toUTC().toString("yyyy-MM-dd HH:mm:ss");
        if (known.take(key) == QString::number(info.size()) + '|' + date) continue;

        save.addBindValue(key);
        save.addBindValue(baseUrl + QString::fromLatin1(QUrl::toPercentEncoding(rel, "/")));
        save.addBindValue(info.fileName());
        save.addBindValue(path);
        save.addBindValue(info.size());
        save.addBindValue(date.left(10));
        save.addBindValue(date.mid(11));
        if (!run(save)) return false;
        qInfo().noquote() << (save.numRowsAffected() == 1 ? "NEW:" : "ALTERED:") << rel;
        ++changed;
    }

    // Whatever is left in 'known' was not found on disk
    QSqlQuery del(db);
    del.prepare("UPDATE files SET Deleted=TRUE, Done=FALSE, Status='deleted', "
                "DateAltered=UTC_DATE(), TimeAltered=UTC_TIME() WHERE PathKey=?");
    for (auto k = known.cbegin(); k != known.cend(); ++k) {
        del.addBindValue(k.key());
        if (!run(del)) return false;
        ++gone;
        QSqlQuery name(db);
        name.prepare("SELECT FilePath FROM files WHERE PathKey=?");
        name.addBindValue(k.key());
        if (run(name) && name.next())
            qInfo().noquote() << "DELETED:" << name.value(0).toString();
    }
    if (changed || gone) qInfo() << "New or changed:" << changed << "Deleted:" << gone;
    return true;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const bool once = app.arguments().contains("--once");
    const QString root = qEnvironmentVariable("QBEAM_ROOT",
                             "/home/mark/eliteprojects.x10host.com");
    const QString url = qEnvironmentVariable("QBEAM_URL",
                             "ftp://ftp.eliteprojects.x10host.com/domains/eliteprojects.x10host.com/");

    QSqlDatabase db = QSqlDatabase::addDatabase(
        QSqlDatabase::isDriverAvailable("QMARIADB") ? "QMARIADB" : "QMYSQL");
    db.setHostName("localhost");
    db.setUserName(qEnvironmentVariable("QBEAM_DB_USER", "root"));
    db.setPassword(qEnvironmentVariable("QBEAM_DB_PASS"));
    if (!db.open()) { qCritical().noquote() << db.lastError().text(); return 1; }

    for (const QString &sql : {QString("CREATE DATABASE IF NOT EXISTS FTPUploads"),
                               QString("USE FTPUploads"), QString(SCHEMA),
            // upgrades a table made by the first version
            QString("ALTER TABLE files ADD COLUMN IF NOT EXISTS Status VARCHAR(8) NOT NULL "
                    "DEFAULT 'new', ADD COLUMN IF NOT EXISTS DateAltered DATETIME NULL")}) {
        QSqlQuery q(db);
        if (!q.exec(sql)) { qCritical().noquote() << q.lastError().text(); return 1; }
    }

    if (!split("FileDate", "FileTime", "NOT NULL") || !split("DateUploaded", "TimeUploaded", "NULL")
        || !split("DateDownloaded", "TimeDownloaded", "NULL")
        || !split("DateCompleted", "TimeCompleted", "NULL")
        || !split("DateAltered", "TimeAltered", "NULL")) return 1;
    QSqlQuery().exec("DROP VIEW IF EXISTS files_split");

    if (once) return scan(root, url) ? 0 : 1;

    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        // Exit on failure so that systemd restarts us with a fresh connection
        if (!scan(root, url) && QFileInfo(root).isDir()) app.exit(1);
    });
    timer.start(30000);
    scan(root, url);
    return app.exec();
}
