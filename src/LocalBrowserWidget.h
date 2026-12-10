#pragma once

#include "DirectoryBrowserWidget.h"
#include "LocalEntryModel.h"

// Local filesystem browser pane - drag source for uploads. '/' is used as the separator
// throughout (Qt's QDir/QFileInfo accept '/' on Windows too), so path-math inherited from
// DirectoryBrowserWidget works, but root detection and actual rename/move/delete go
// through QDir/QFile/QFileInfo for correctness on all three OSes.
//
// A virtual "This PC" pseudo-directory sits above every real drive root (kThisPc, a
// sentinel path string that never corresponds to a real filesystem location) - it is
// what doListEntries lists via QDir::drives() when navigated to, and what parentPath()
// returns when already at a drive root (e.g. "C:/"), giving Windows users a way back to
// see every drive, not just the one their home folder happens to live on. On single-root
// OSes (Mac/Linux) QDir::drives() just returns "/", so This PC still works there, just
// with one entry instead of several.
class LocalBrowserWidget : public DirectoryBrowserWidget {
    Q_OBJECT
public:
    explicit LocalBrowserWidget(QWidget *parent = nullptr);

    // False while showing the virtual "This PC" level itself - currentPath() there is just
    // the literal sentinel string, not a real filesystem location, so anything that writes
    // INTO "the current local folder" (e.g. a remote download's destination) needs to check
    // this first rather than blindly combining it into a bogus path.
    bool isAtRealPath() const { return !isAtRoot(currentPath()); }

signals:
    // Emitted when a local file is double-clicked (upload) or a remote file/selection is
    // dropped onto this pane (download) - SessionWidget wires both to the transfer queue.
    void fileActivatedForUpload(const QString &localPath);
    void remoteDownloadRequested(const QStringList &remotePaths);

protected:
    bool doListEntries(const QString &path, QString &error) override;
    bool doCreateFolder(const QString &path, QString &error) override;
    bool doRename(const QString &path, const QString &newName, QString &error) override;
    bool doDelete(const QString &path, bool isDirectory, QString &error) override;
    QString combinePath(const QString &base, const QString &name) const override;
    QString parentPath(const QString &path) const override;
    bool isAtRoot(const QString &path) const override;
    QString initialPath() const override;
    void buildBreadcrumb(const QString &path) override;
    void onFileActivated(const QString &path) override;
    bool acceptsRemoteDrops() const override { return true; }
    void handleDroppedRemotePaths(const QStringList &remotePaths) override;

private:
    LocalEntryModel *m_model;
};
