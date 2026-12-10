#include "RemoteBrowserWidget.h"

#include <QFileInfo>
#include <QItemSelectionModel>
#include <QMenu>
#include <QTableView>

RemoteBrowserWidget::RemoteBrowserWidget(QWidget *parent) : DirectoryBrowserWidget('/', parent) {
    m_model = new RemoteEntryModel(this);
    setModel(m_model);

    // Lets the view drag rows OUT (for drag-to-download onto the local pane) - the
    // viewport's own drop acceptance is left alone (still NoDragDrop), so incoming drops
    // keep going through this widget's own dragEnterEvent/dropEvent override exactly as
    // they already did for local-file-drop uploads.
    tableView()->setDragEnabled(true);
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
    m_model->setCurrentPath(path);
    return true;
}

bool RemoteBrowserWidget::doCreateFolder(const QString &path, QString &error) {
    return m_client && m_client->createDirectory(path, error);
}

bool RemoteBrowserWidget::doRename(const QString &path, const QString &newName, QString &error) {
    return m_client && m_client->renameEntry(path, newName, error);
}

bool RemoteBrowserWidget::doDelete(const QString &path, bool isDirectory, QString &error) {
    // isDirectory reflects a symlink's resolved TARGET type (see RemoteEntry) so
    // navigation/icons work - but removing a symlink always uses the file-delete command
    // regardless of what it points to (standard Unix unlink semantics: rmdir refuses a
    // symlink even to an empty directory). Re-checking by name here, rather than changing
    // what doDelete's own isDirectory parameter means, keeps every other caller/override
    // of this exact same virtual untouched.
    QString name = QFileInfo(path).fileName();
    if (m_model->isSymlink(name))
        isDirectory = false;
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

void RemoteBrowserWidget::onFileActivated(const QString &path) {
    emit downloadRequested(path, path.section('/', -1));
}

void RemoteBrowserWidget::populateExtraContextMenuActions(QMenu &menu, const QModelIndex &index,
                                                           bool hasSelection) {
    if (!hasSelection)
        return;
    QString name = model()->nameAt(index.row());
    // A symlink still offers Download even when it's showing as a "folder" - FTP (unlike
    // SFTP) has no cheap way to resolve what a symlink actually points to, so that's a
    // guess (see RemoteEntry's comment); if it turns out to really be a symlink to a file,
    // this is the only way to still get at it.
    bool offerDownload = !model()->isDirectoryAt(index.row()) || m_model->isSymlink(name);
    if (!offerDownload)
        return;
    QAction *downloadAction = menu.addAction("Download...");
    // Downloading is still single-file only - disabled rather than silently downloading
    // just the row that happened to be right-clicked, same reasoning as Rename above.
    downloadAction->setEnabled(tableView()->selectionModel()->selectedRows().size() <= 1);
    connect(downloadAction, &QAction::triggered, this,
            [this, name]() { emit downloadRequested(combinePath(currentPath(), name), name); });
}
