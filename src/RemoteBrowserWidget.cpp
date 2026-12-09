#include "RemoteBrowserWidget.h"

#include <QFileInfo>
#include <QItemSelectionModel>
#include <QMenu>
#include <QTableView>

RemoteBrowserWidget::RemoteBrowserWidget(QWidget *parent) : DirectoryBrowserWidget('/', parent) {
    m_model = new RemoteEntryModel(this);
    setModel(m_model);
}

void RemoteBrowserWidget::setClient(IRemoteClient *client) {
    m_client = client;
    if (client)
        navigateTo(initialPath());
    else
        clearView();
}

void RemoteBrowserWidget::clearView() {
    m_model->setEntries({}, false);
    resetBreadcrumb();
}

bool RemoteBrowserWidget::doListEntries(const QString &path, QString &error) {
    if (!m_client) {
        error = "Not connected.";
        return false;
    }
    std::vector<RemoteEntry> entries;
    if (!m_client->listDirectory(path, entries, error))
        return false;
    m_model->setEntries(entries, path != "/");
    return true;
}

bool RemoteBrowserWidget::doCreateFolder(const QString &path, QString &error) {
    return m_client && m_client->createDirectory(path, error);
}

bool RemoteBrowserWidget::doRename(const QString &path, const QString &newName, QString &error) {
    return m_client && m_client->renameEntry(path, newName, error);
}

bool RemoteBrowserWidget::doDelete(const QString &path, bool isDirectory, QString &error) {
    return m_client && m_client->deleteEntry(path, isDirectory, error);
}

void RemoteBrowserWidget::handleDroppedLocalFiles(const QStringList &paths) {
    QStringList files;
    bool skippedFolders = false;
    for (const QString &path : paths) {
        if (QFileInfo(path).isDir())
            skippedFolders = true;
        else
            files << path;
    }
    if (skippedFolders)
        emit statusMessage("Folders can't be dragged to upload - drag individual files.", true);
    if (!files.isEmpty())
        emit uploadRequested(files, currentPath());
}

void RemoteBrowserWidget::populateExtraContextMenuActions(QMenu &menu, const QModelIndex &index,
                                                           bool hasSelection) {
    if (!hasSelection || model()->isDirectoryAt(index.row()))
        return;
    QString name = model()->nameAt(index.row());
    QAction *downloadAction = menu.addAction("Download...");
    // Downloading is still single-file only - disabled rather than silently downloading
    // just the row that happened to be right-clicked, same reasoning as Rename above.
    downloadAction->setEnabled(tableView()->selectionModel()->selectedRows().size() <= 1);
    connect(downloadAction, &QAction::triggered, this,
            [this, name]() { emit downloadRequested(combinePath(currentPath(), name), name); });
}
