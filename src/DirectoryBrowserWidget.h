#pragma once

#include "EntryModel.h"

#include <QModelIndex>
#include <QWidget>

class QLineEdit;
class QMenu;
class QSortFilterProxyModel;
class QTableView;
class QTextBrowser;

// Shared chrome for both panes (local filesystem and remote FTP/SFTP): an Explorer-style
// path bar (clickable breadcrumb segments that toggles into a plain editable text field -
// click empty space in the bar, or type a path directly and press Enter), F5-to-refresh,
// and a right-click New Folder/Rename/Delete context menu - mirrors ExifBatchEditor's
// remote browser panel, applied symmetrically to both sides here since Mark 1 FTP's local
// pane is a real directory browser (not a manually-loaded flat file list like the EXIF
// editor's was).
class DirectoryBrowserWidget : public QWidget {
    Q_OBJECT
public:
    explicit DirectoryBrowserWidget(QChar separator, QWidget *parent = nullptr);

    QString currentPath() const { return m_currentPath; }
    // Returns false (and emits a statusMessage error) if the path doesn't exist/can't be
    // listed - callers that care whether navigation actually succeeded (the path bar's own
    // typed-entry handler, to decide whether to stay in edit mode) check this; everyone
    // else already ignored the old void return by not using it.
    bool navigateTo(const QString &path);
    void refresh();

    // Internal MIME type used to recognize an in-app drag of remote file paths (for
    // remote-to-local download via drag-and-drop) - distinct from a real local-file drag
    // (QMimeData::hasUrls()), and never meaningful to any other application. Public so
    // RemoteEntryModel::mimeData() (which builds the drag payload) can reference the same
    // literal as dragEnterEvent/dropEvent below, without risk of the two drifting apart.
    static constexpr const char *kRemotePathsMimeType = "application/x-mark1ftp-remotepaths";

signals:
    void statusMessage(const QString &text, bool isError);
    // Emitted after navigating somewhere new or refreshing - lets MainWindow keep the
    // other pane's "upload/download target" in sync with whichever directory is showing.
    void pathChanged(const QString &path);

protected:
    // --- Hooks subclasses implement ---
    virtual bool doListEntries(const QString &path, QString &error) = 0;
    virtual bool doCreateFolder(const QString &path, QString &error) { Q_UNUSED(path); Q_UNUSED(error); return false; }
    virtual bool doRename(const QString &path, const QString &newName, QString &error) { Q_UNUSED(path); Q_UNUSED(newName); Q_UNUSED(error); return false; }
    virtual bool doDelete(const QString &path, bool isDirectory, QString &error) { Q_UNUSED(path); Q_UNUSED(isDirectory); Q_UNUSED(error); return false; }
    virtual QString combinePath(const QString &base, const QString &name) const;
    virtual QString parentPath(const QString &path) const;
    virtual bool isAtRoot(const QString &path) const;
    virtual QString initialPath() const = 0;
    // Called when a non-directory row is double-clicked - base class does nothing by
    // default (e.g. local side could open the file; remote side ignores it).
    virtual void onFileActivated(const QString &path) { Q_UNUSED(path); }

    // Lets a subclass add its own context-menu actions (e.g. the remote pane's
    // "Download..."), wired up with their own connect() calls rather than routed through
    // onContextMenuRequested's own New Folder/Rename/Delete dispatch.
    virtual void populateExtraContextMenuActions(QMenu &menu, const QModelIndex &index,
                                                  bool hasSelection) {
        Q_UNUSED(menu); Q_UNUSED(index); Q_UNUSED(hasSelection);
    }

    void setModel(EntryModel *model);
    EntryModel *model() const { return m_model; }
    // Clears the breadcrumb and current-path tracking (used on disconnect) - the model's
    // own entries are the subclass's responsibility to clear alongside this.
    void resetBreadcrumb();
    QTableView *tableView() const { return m_tableView; }

    // Drop-target support (used by the remote pane to accept files dragged from the local
    // pane for upload - the local pane doesn't override acceptsFileDrops(), so it stays a
    // drag SOURCE only, matching ExifBatchEditor's upload-by-drag scope).
    virtual bool acceptsFileDrops() const { return false; }
    virtual void handleDroppedLocalFiles(const QStringList &paths) { Q_UNUSED(paths); }

    // Mirror image of the above, for the opposite direction - the local pane accepts a
    // drag of remote paths (dropped from the remote pane) to trigger a download, while the
    // remote pane stays a drag SOURCE only for this.
    virtual bool acceptsRemoteDrops() const { return false; }
    virtual void handleDroppedRemotePaths(const QStringList &remotePaths) { Q_UNUSED(remotePaths); }

    bool eventFilter(QObject *watched, QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

    // Default builds a plain Unix-style "/ seg1 / seg2" breadcrumb (what the remote pane
    // wants). The local pane overrides this entirely - Windows paths have a drive letter
    // as their first segment (no leading separator) and a "This PC" pseudo-root above
    // that, neither of which fits this default's assumptions.
    virtual void buildBreadcrumb(const QString &path);
    void setBreadcrumbHtml(const QString &html);

private slots:
    void onDoubleClicked(const QModelIndex &index);
    void onContextMenuRequested(const QPoint &pos);
    void onPathEditReturnPressed();

private:
    // Switches the path bar from breadcrumb display into a plain editable QLineEdit
    // showing the raw current path (selected, focused) - triggered by clicking empty space
    // in the breadcrumb (see eventFilter) or could be wired to a future keyboard shortcut.
    void enterPathEditMode();
    // Reverts back to breadcrumb display without navigating anywhere - Escape, clicking
    // away (FocusOut), or a successfully-applied typed path all land here.
    void exitPathEditMode();

    QChar m_separator;
    QString m_currentPath;
    EntryModel *m_model = nullptr;
    QSortFilterProxyModel *m_proxyModel;
    QTextBrowser *m_breadcrumb;
    QLineEdit *m_pathEdit;
    QTableView *m_tableView;
};
