#include "MainWindow.h"

#include "AppSettings.h"
#include "BookMarksDialog.h"
#include "ConfigureDialog.h"
#include "LogsDialog.h"
#include "SessionWidget.h"
#include "SettingsDialog.h"
#include "SpeedLimitDialog.h"

#include <QActionGroup>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("Mark 1 FTP v1.0.0");
    resize(1400, 900);

    // QMainWindow always renders its menu bar above the central widget (the tab bar, and
    // each tab's own login bar inside that, live inside this), so this satisfies "a menu
    // bar above the connection bar" with no extra layout work needed.
    QMenu *fileMenu = menuBar()->addMenu("File");
    QAction *serversAction = fileMenu->addAction("Servers");
    connect(serversAction, &QAction::triggered, this, [this]() {
        auto *activeSession = qobject_cast<SessionWidget *>(m_tabs->currentWidget());
        ConfigureDialog dialog(activeSession, this);
        if (dialog.exec() == QDialog::Accepted) {
            for (int i = 0; i < m_tabs->count(); ++i)
                static_cast<SessionWidget *>(m_tabs->widget(i))->refreshSavedLogins();
        }
    });
    QAction *bookMarksAction = fileMenu->addAction("Book Marks");
    connect(bookMarksAction, &QAction::triggered, this, [this]() {
        BookMarksDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted) {
            for (int i = 0; i < m_tabs->count(); ++i)
                static_cast<SessionWidget *>(m_tabs->widget(i))->refreshSavedLogins();
        }
    });
    QAction *settingsAction = fileMenu->addAction("Settings");
    connect(settingsAction, &QAction::triggered, this,
            [this]() { SettingsDialog(this).exec(); });

    QMenu *transferMenu = menuBar()->addMenu("Transfer");

    QMenu *transferTypeMenu = transferMenu->addMenu("Transfer Type");
    auto *transferTypeGroup = new QActionGroup(this);
    transferTypeGroup->setExclusive(true);
    struct { const char *label; AppSettings::TransferType type; } transferTypes[] = {
        {"Auto", AppSettings::TransferType::Auto},
        {"ASCII", AppSettings::TransferType::Ascii},
        {"Binary", AppSettings::TransferType::Binary},
    };
    for (const auto &entry : transferTypes) {
        QAction *action = transferTypeMenu->addAction(entry.label);
        action->setCheckable(true);
        action->setChecked(AppSettings::transferType() == entry.type);
        transferTypeGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [type = entry.type]() { AppSettings::setTransferType(type); });
    }

    QMenu *concurrentMenu = transferMenu->addMenu("Concurrent Transfers");
    auto *concurrentGroup = new QActionGroup(this);
    concurrentGroup->setExclusive(true);
    for (int i = 1; i <= 5; ++i) {
        QAction *action = concurrentMenu->addAction(QString::number(i));
        action->setCheckable(true);
        action->setChecked(AppSettings::concurrentTransfers() == i);
        concurrentGroup->addAction(action);
        connect(action, &QAction::triggered, this,
                [i]() { AppSettings::setConcurrentTransfers(i); });
    }

    QAction *speedAction = transferMenu->addAction("Speed...");
    connect(speedAction, &QAction::triggered, this, [this]() { SpeedLimitDialog(this).exec(); });

    transferMenu->addSeparator();
    QAction *logsAction = transferMenu->addAction("Logs");
    connect(logsAction, &QAction::triggered, this, [this]() { LogsDialog(this).exec(); });

    QMenu *helpMenu = menuBar()->addMenu("Help");
    QAction *aboutAction = helpMenu->addAction("About");
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QMessageBox::about(this, "About Mark 1 FTP",
            "<h3>Mark 1 FTP 1.0.0</h3>"
            "<p>A cross-platform FTP, FTPS, and SFTP client for browsing, uploading, and "
            "downloading files between your computer and a remote server.</p>"
            "<p><b>Connecting</b><br>"
            "Supports plain FTP, FTPS (TLS, auto-negotiated with a certificate accept/deny "
            "prompt and a remembered trust store), and SFTP with either a password or an "
            "SSH private key. Saved sites appear in the Quick Connect dropdown and can be "
            "named, defaulted to a starting remote folder, and managed from File &gt; "
            "Book Marks and File &gt; Servers. Multiple sessions can be open at once as "
            "separate tabs.</p>"
            "<p><b>Browsing and transferring</b><br>"
            "Side-by-side local and remote file browsers support navigation, drag-and-drop, "
            "and double-click to upload or download, including whole-folder operations. "
            "Transfers appear in a queue with per-file progress, and can be paused, "
            "resumed, stopped, or retried if a transfer fails - resuming continues an "
            "interrupted file from the exact byte where it left off rather than starting "
            "over. Several transfers run at once (configurable under Transfer &gt; "
            "Concurrent Transfers), and upload/download speed can be capped under "
            "Transfer &gt; Speed.</p>"
            "<p><b>Other features</b><br>"
            "Transfer &gt; Logs keeps a history of connection attempts; File &gt; Settings "
            "controls the application's light/dark theme and font.</p>"
            "<p>By Mark LaForest.</p>");
    });

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabCloseRequested);

    // "+" sits at the far end of the tab row itself - clicking it opens another
    // independent session/tab so the user can be connected to multiple servers at once.
    auto *addButton = new QToolButton(this);
    addButton->setText("+");
    addButton->setToolTip("New Session");
    connect(addButton, &QToolButton::clicked, this, &MainWindow::addSessionTab);
    m_tabs->setCornerWidget(addButton, Qt::TopRightCorner);

    setCentralWidget(m_tabs);

    addSessionTab();
}

void MainWindow::wireUpSession(SessionWidget *session) {
    connect(session, &SessionWidget::statusMessage, this, &MainWindow::onStatusMessage);
    connect(session, &SessionWidget::labelChanged, this, [this, session](const QString &label) {
        int index = m_tabs->indexOf(session);
        if (index < 0)
            return;
        // Falls back to the tab's own position ("Session N") once disconnected (an empty
        // labelChanged) rather than leaving the just-disconnected host name showing stale.
        m_tabs->setTabText(index, label.isEmpty() ? QString("Session %1").arg(index + 1) : label);
    });
}

void MainWindow::addSessionTab() {
    auto *session = new SessionWidget(this);
    wireUpSession(session);
    int index = m_tabs->addTab(session, QString("Session %1").arg(m_tabs->count() + 1));
    m_tabs->setCurrentIndex(index);
    updateTabCloseButtonVisibility();
}

void MainWindow::onTabCloseRequested(int index) {
    QWidget *widget = m_tabs->widget(index);
    m_tabs->removeTab(index);
    // Deferred rather than deleting immediately - this runs from inside a signal
    // ultimately triggered by the tab's own close button, same reasoning as Book Marks'
    // delete-row deferral elsewhere in this app.
    widget->deleteLater();

    // Renumber the remaining "Session N" tabs (anything still showing its default label,
    // i.e. not yet connected to a host) so they stay sequential after a close.
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (m_tabs->tabText(i).startsWith("Session "))
            m_tabs->setTabText(i, QString("Session %1").arg(i + 1));
    }

    if (m_tabs->count() == 0)
        addSessionTab(); // always keep at least one session open
    else
        updateTabCloseButtonVisibility();
}

void MainWindow::updateTabCloseButtonVisibility() {
    bool multiple = m_tabs->count() > 1;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (QWidget *button = m_tabs->tabBar()->tabButton(i, QTabBar::RightSide))
            button->setVisible(multiple);
    }
}

void MainWindow::onStatusMessage(const QString &text, bool isError) {
    statusBar()->showMessage(text, isError ? 8000 : 4000);
}
