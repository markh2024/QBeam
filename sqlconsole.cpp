#include "sqlconsole.h"
#include <QtWidgets>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

static const int MAXROWS = 5000;

// what each tree item is, its database, and its name
enum { KIND = Qt::UserRole, SCHEMA, NAME };

SqlConsole::SqlConsole(const QSqlDatabase &main, QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1100, 700);
    // own connection, so USE or a transaction here cannot upset the main window
    db = QSqlDatabase::cloneDatabase(main, "sql");

    tree = new QTreeWidget;
    tree->setHeaderLabel("Databases");
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *reload = new QPushButton("Refresh tree");
    auto *go = new QPushButton("Run (Ctrl+Return)");
    auto *clear = new QPushButton("Clear report");
    editor = new QPlainTextEdit;
    editor->setPlaceholderText("Type SQL here. Highlight part of it to run only that part.");
    results = new QTabWidget;
    reports = new QPlainTextEdit;
    reports->setReadOnly(true);
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    editor->setFont(mono);
    reports->setFont(mono);

    auto *bar = new QHBoxLayout;
    bar->addWidget(reload);
    bar->addWidget(go);
    bar->addWidget(clear);
    bar->addStretch();
    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(editor);
    split->addWidget(results);
    split->addWidget(reports);
    split->setSizes({200, 260, 140});
    auto *sides = new QSplitter;
    sides->addWidget(tree);
    sides->addWidget(split);
    sides->setSizes({280, 820});
    sides->setStretchFactor(1, 1);
    auto *v = new QVBoxLayout(this);
    v->addLayout(bar);
    v->addWidget(sides);

    connect(go, &QPushButton::clicked, this, &SqlConsole::run);
    connect(new QShortcut(QKeySequence("Ctrl+Return"), this), &QShortcut::activated,
            this, &SqlConsole::run);
    connect(reload, &QPushButton::clicked, this, &SqlConsole::refreshTree);
    connect(clear, &QPushButton::clicked, reports, &QPlainTextEdit::clear);
    connect(tree, &QTreeWidget::itemExpanded, this, &SqlConsole::load);
    connect(tree, &QTreeWidget::itemDoubleClicked, this, &SqlConsole::insertStatement);
    connect(tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QTreeWidgetItem *item = tree->itemAt(p);
        if (!item) return;
        const QString kind = item->data(0, KIND).toString();
        QMenu menu;
        if (kind != "group")
            connect(menu.addAction("Put in editor"), &QAction::triggered, this,
                    [this, item] { insertStatement(item); });
        if (kind != "group" && kind != "db" && kind != "column")
            connect(menu.addAction("Show definition"), &QAction::triggered, this,
                    [this, item] { showDefinition(item); });
        connect(menu.addAction("Refresh tree"), &QAction::triggered, this,
                &SqlConsole::refreshTree, Qt::QueuedConnection);
        menu.exec(tree->viewport()->mapToGlobal(p));
    });
    // live view: also picks up changes made by other programs
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible() && !QApplication::activePopupWidget()) refreshTree();
    });
    timer->start(10000);

    if (db.open()) refreshTree();
    else report(db.lastError().text(), true);
}

SqlConsole::~SqlConsole()
{
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase("sql");
}

static QString tick(QString s) { return '`' + s.replace('`', "``") + '`'; }

static QTreeWidgetItem *node(QTreeWidgetItem *parent, const QString &text,
    const QString &kind, const QString &schema, const QString &name)
{
    auto *i = new QTreeWidgetItem(parent, {text});
    i->setData(0, KIND, kind);
    i->setData(0, SCHEMA, schema);
    i->setData(0, NAME, name);
    if (kind == "db" || kind == "table" || kind == "view")
        i->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    return i;
}

// Rebuild from the server, keeping what was open, selected and scrolled to
void SqlConsole::refreshTree()
{
    if (!db.isOpen()) return;
    const auto path = [](QTreeWidgetItem *i) {
        QString p;
        for (; i; i = i->parent()) p.prepend('/' + i->data(0, NAME).toString());
        return p;
    };
    QSet<QString> open;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->isExpanded()) open << path(*it);
    const QString selected = path(tree->currentItem());
    const int scroll = tree->verticalScrollBar()->value();

    QSqlQuery q(db);
    QString current;
    if (q.exec("SELECT DATABASE()") && q.next()) current = q.value(0).toString();
    setWindowTitle("QBeam SQL - " + current);
    const bool first = tree->topLevelItemCount() == 0;
    tree->clear();
    q.exec("SELECT SCHEMA_NAME FROM information_schema.SCHEMATA ORDER BY SCHEMA_NAME");
    while (q.next()) {
        const QString name = q.value(0).toString();
        auto *i = node(tree->invisibleRootItem(), name, "db", name, name);
        if (name == current) {
            QFont f = i->font(0);
            f.setBold(true);
            i->setFont(0, f);
            if (first) open << '/' + name << '/' + name + "/Tables";
        }
    }
    // expanding loads the children, which the iterator then visits
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        const QString p = path(*it);
        if (open.contains(p)) (*it)->setExpanded(true);
        if (p == selected) tree->setCurrentItem(*it);
    }
    tree->verticalScrollBar()->setValue(scroll);
}

void SqlConsole::load(QTreeWidgetItem *item)
{
    if (item->childCount()) return;
    const QString kind = item->data(0, KIND).toString();
    const QString schema = item->data(0, SCHEMA).toString();
    QSqlQuery q(db);
    const auto fetch = [&](const QString &sql, const QStringList &values) {
        q.prepare(sql);
        for (const QString &v : values) q.addBindValue(v);
        if (!q.exec()) report(q.lastError().text(), true);
    };
    if (kind == "table" || kind == "view") {
        fetch("SELECT COLUMN_NAME, COLUMN_TYPE, COLUMN_KEY FROM information_schema.COLUMNS "
              "WHERE TABLE_SCHEMA=? AND TABLE_NAME=? ORDER BY ORDINAL_POSITION",
              {schema, item->data(0, NAME).toString()});
        while (q.next())
            node(item, q.value(0).toString() + "  " + q.value(1).toString()
                 + (q.value(2).toString() == "PRI" ? "  (key)" : ""),
                 "column", schema, q.value(0).toString());
        return;
    }
    if (kind != "db") return;
    const auto group = [&](const QString &title, const QString &type, const QString &sql) {
        auto *g = node(item, title, "group", schema, title);
        fetch(sql, {schema});
        while (q.next())
            node(g, q.value(0).toString(), type, schema, q.value(0).toString());
        g->setText(0, QString("%1 (%2)").arg(title).arg(g->childCount()));
    };
    const QString tables = "SELECT TABLE_NAME FROM information_schema.TABLES "
                           "WHERE TABLE_SCHEMA=? AND TABLE_TYPE";
    const QString routines = "SELECT ROUTINE_NAME FROM information_schema.ROUTINES "
                             "WHERE ROUTINE_SCHEMA=? AND ROUTINE_TYPE=";
    group("Tables", "table", tables + "<>'VIEW' ORDER BY 1");
    group("Views", "view", tables + "='VIEW' ORDER BY 1");
    group("Procedures", "procedure", routines + "'PROCEDURE' ORDER BY 1");
    group("Functions", "function", routines + "'FUNCTION' ORDER BY 1");
    group("Triggers", "trigger", "SELECT TRIGGER_NAME FROM information_schema.TRIGGERS "
                                 "WHERE TRIGGER_SCHEMA=? ORDER BY 1");
}

// Writes the statement into the editor; nothing runs until Run is pressed
void SqlConsole::insertStatement(QTreeWidgetItem *item)
{
    const QString kind = item->data(0, KIND).toString();
    const QString schema = item->data(0, SCHEMA).toString();
    const QString name = item->data(0, NAME).toString();
    const QString full = tick(schema) + '.' + tick(name);
    QString sql;
    if (kind == "db") sql = "USE " + tick(name) + ';';
    else if (kind == "table" || kind == "view") sql = "SELECT * FROM " + full + " LIMIT 100;";
    else if (kind == "column") sql = tick(name);
    else if (kind == "procedure" || kind == "function") {
        QSqlQuery q(db);
        q.prepare("SELECT CONCAT_WS(' ',PARAMETER_MODE,PARAMETER_NAME,DTD_IDENTIFIER) "
                  "FROM information_schema.PARAMETERS WHERE SPECIFIC_SCHEMA=? AND SPECIFIC_NAME=? "
                  "AND ROUTINE_TYPE=? AND ORDINAL_POSITION>0 ORDER BY ORDINAL_POSITION");
        for (const QString &v : {schema, name, kind.toUpper()}) q.addBindValue(v);
        QStringList args;
        if (q.exec()) while (q.next()) args << q.value(0).toString();
        sql = (kind == "procedure" ? "CALL " : "SELECT ") + full + '('
            + (args.isEmpty() ? QString() : "/* " + args.join(", ") + " */") + ");";
    }
    if (sql.isEmpty()) return;
    editor->insertPlainText(kind == "column" ? sql : sql + '\n');
    editor->setFocus();
}

void SqlConsole::showDefinition(QTreeWidgetItem *item)
{
    const QString kind = item->data(0, KIND).toString();
    const QString name = item->data(0, NAME).toString();
    QSqlQuery q(db);
    const int column = kind == "table" || kind == "view" ? 1 : 2;
    if (!q.exec("SHOW CREATE " + kind.toUpper() + ' '
                + tick(item->data(0, SCHEMA).toString()) + '.' + tick(name)) || !q.next()) {
        report(q.lastError().text(), true);
        return;
    }
    auto *text = new QPlainTextEdit(q.isNull(column)
        ? QString("No permission to view this definition.") : q.value(column).toString());
    text->setReadOnly(true);
    text->setFont(editor->font());
    results->setCurrentIndex(results->addTab(text, name));
}

// Shown on screen and appended to sql.log
void SqlConsole::report(const QString &text, bool error)
{
    const QString line = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss ")
        + (error ? "FAILED  " : "OK      ") + text;
    reports->appendPlainText(line);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QFile f(dir + "/sql.log");
    if (f.open(QIODevice::Append | QIODevice::Text)) f.write((line + '\n').toUtf8());
    else reports->appendPlainText("Could not write " + f.fileName());
}

void SqlConsole::run()
{
    QString sql = editor->textCursor().selectedText();
    sql.replace(QChar::ParagraphSeparator, '\n');
    if (sql.trimmed().isEmpty()) sql = editor->toPlainText();
    sql = sql.trimmed();
    if (sql.isEmpty()) return;

    static const QRegularExpression risky("\\b(DELETE|DROP|TRUNCATE|UPDATE|ALTER)\\b",
        QRegularExpression::CaseInsensitiveOption);
    if (sql.contains(risky) && QMessageBox::question(this, "QBeam",
            "This may change or remove data. Run it?\n\n" + sql.left(400)) != QMessageBox::Yes)
        return;

    // keep passwords out of the log
    static const QRegularExpression secret("IDENTIFIED|PASSWORD",
        QRegularExpression::CaseInsensitiveOption);
    const QString shown = sql.contains(secret) ? "(statement hidden: contains a password)"
                                               : sql.simplified();
    while (results->count()) delete results->widget(0);
    if (!db.isOpen() && !db.open()) { report(db.lastError().text(), true); return; }

    QSqlQuery q(db);
    q.setForwardOnly(true);
    if (!q.exec(sql)) {
        report(shown + "\n        " + q.lastError().text(), true);
        refreshTree();
    emit executed();
        return;
    }
    do {
        if (!q.isSelect()) {
            report(QString("%1 row(s) affected: %2").arg(q.numRowsAffected()).arg(shown));
            continue;
        }
        const QSqlRecord rec = q.record();
        auto *t = new QTableWidget(0, rec.count());
        QStringList heads;
        for (int c = 0; c < rec.count(); ++c) heads << rec.fieldName(c);
        t->setHorizontalHeaderLabels(heads);
        t->setEditTriggers(QAbstractItemView::NoEditTriggers);
        int rows = 0;
        while (rows < MAXROWS && q.next()) {
            t->insertRow(rows);
            for (int c = 0; c < rec.count(); ++c)
                t->setItem(rows, c, new QTableWidgetItem(
                    q.isNull(c) ? QString("NULL") : q.value(c).toString()));
            ++rows;
        }
        auto *copy = new QAction("Copy", t);
        copy->setShortcut(QKeySequence::Copy);
        copy->setShortcutContext(Qt::WidgetShortcut);
        connect(copy, &QAction::triggered, t, [t] {   // selection as tab-separated text
            QString out;
            int last = -1;
            auto cells = t->selectionModel()->selectedIndexes();
            std::sort(cells.begin(), cells.end());
            for (const QModelIndex &i : cells) {
                if (last >= 0) out += i.row() == last ? '\t' : '\n';
                out += i.data().toString();
                last = i.row();
            }
            QGuiApplication::clipboard()->setText(out);
        });
        t->addAction(copy);
        t->setContextMenuPolicy(Qt::ActionsContextMenu);
        results->addTab(t, QString("Result %1").arg(results->count() + 1));
        report(QString("%1 row(s) returned: %2").arg(rows).arg(shown));
    } while (q.nextResult());
    // a later statement in a batch can fail after the first one succeeded
    if (q.lastError().isValid()) report(shown + "\n        " + q.lastError().text(), true);
    refreshTree();
    emit executed();
}
