#pragma once

#include <QMainWindow>

class QTabWidget;
class SessionWidget;

// Mark 1 FTP's main window - hosts one or more independent SessionWidget tabs (each its
// own login bar, local+remote browser pair, and transfer queue) so the user can be
// connected to several FTP/SFTP servers at once, plus the app-wide File/Transfer/Help
// menu bar above them.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void addSessionTab();
    void onTabCloseRequested(int index);
    void onStatusMessage(const QString &text, bool isError);

private:
    // Attaches a newly created session's signals (status/label) to this window and the
    // tab bar - shared by both the startup tab and every "+" click.
    void wireUpSession(SessionWidget *session);
    // A lone tab's close button is pointless (there's nothing to fall back to - closing
    // it just reopens a blank one) and reads as broken, so it's hidden whenever only one
    // tab is open and shown again as soon as a second one exists.
    void updateTabCloseButtonVisibility();

    QTabWidget *m_tabs;
};
