#pragma once
#include <QWidget>
#include <QSqlDatabase>
class QPlainTextEdit; class QTabWidget; class QTreeWidget; class QTreeWidgetItem;

// Separate window: run SQL or stored procedures, with a success/failure report
class SqlConsole : public QWidget {
    Q_OBJECT
public:
    explicit SqlConsole(const QSqlDatabase &main, QWidget *parent = nullptr);
    ~SqlConsole() override;
signals:
    void executed();
private:
    void refreshTree();
    void load(QTreeWidgetItem *item);
    void insertStatement(QTreeWidgetItem *item);
    void showDefinition(QTreeWidgetItem *item);
    void run();
    void report(const QString &text, bool error = false);
    QSqlDatabase db;
    QTreeWidget *tree;
    QPlainTextEdit *editor, *reports;
    QTabWidget *results;
};
