#include "LogsDialog.h"
#include "ConnectionLogStore.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

LogsDialog::LogsDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Connection Logs");
    setMinimumSize(700, 400);

    auto *layout = new QVBoxLayout(this);

    m_table = new QTableWidget(0, 5, this);
    m_table->setHorizontalHeaderLabels({"Timestamp", "Protocol", "Host", "Result", "Message"});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    layout->addWidget(m_table);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *clearButton = buttons->addButton("Clear", QDialogButtonBox::ActionRole);
    connect(clearButton, &QPushButton::clicked, this, &LogsDialog::onClear);
    layout->addWidget(buttons);

    populate();
}

void LogsDialog::populate() {
    QVector<ConnectionLogEntry> entries = ConnectionLogStore::load();
    m_table->setRowCount(entries.size());
    for (int row = 0; row < entries.size(); ++row) {
        const ConnectionLogEntry &entry = entries[row];
        m_table->setItem(row, 0, new QTableWidgetItem(entry.timestamp.toString("yyyy-MM-dd hh:mm:ss")));
        m_table->setItem(row, 1, new QTableWidgetItem(entry.protocol == RemoteProtocol::Sftp ? "SFTP" : "FTP"));
        m_table->setItem(row, 2, new QTableWidgetItem(entry.username + "@" + entry.host + ":" +
                                                       QString::number(entry.port)));
        m_table->setItem(row, 3, new QTableWidgetItem(entry.success ? "Success" : "Failed"));
        m_table->setItem(row, 4, new QTableWidgetItem(entry.message));
    }
}

void LogsDialog::onClear() {
    auto reply = QMessageBox::question(this, "Clear Logs", "Clear all connection logs?",
                                        QMessageBox::Yes | QMessageBox::No);
    if (reply != QMessageBox::Yes)
        return;
    ConnectionLogStore::clear();
    populate();
}
