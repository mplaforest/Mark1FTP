#pragma once

#include <QDialog>

class QTableWidget;

// File > Transfer > Logs - read-only view of every connect attempt ConnectionLogStore has
// recorded, successful and failed alike, newest first.
class LogsDialog : public QDialog {
    Q_OBJECT
public:
    explicit LogsDialog(QWidget *parent = nullptr);

private slots:
    void onClear();

private:
    void populate();

    QTableWidget *m_table;
};
