#include "TransferManager.h"
#include "AppSettings.h"

#include <QFile>
#include <QFileInfo>

#include <utility>

TransferManager::TransferManager(QObject *parent) : QObject(parent) {}

TransferManager::~TransferManager() {
    for (std::thread &worker : m_workers) {
        if (worker.joinable())
            worker.join();
    }
}

void TransferManager::resetBatchStateIfIdle() {
    if (hasOutstandingWork())
        return;
    emit batchReset();
    std::lock_guard<std::mutex> lock(m_conflictMutex);
    m_batchOverwriteAll = 0;
    m_existingNamesByDir.clear();
}

void TransferManager::resetSessionTally() {
    m_sessionUploaded = 0;
    m_sessionUploadFailed = 0;
    m_sessionDownloaded = 0;
    m_sessionDownloadFailed = 0;
}

void TransferManager::enqueueUpload(const QString &localPath, const QString &remoteDir) {
    resetBatchStateIfIdle();

    Task task;
    task.id = m_nextId++;
    task.isUpload = true;
    task.localPath = localPath;
    task.remoteDir = remoteDir;
    task.remoteFileName = QFileInfo(localPath).fileName();
    task.fileName = task.remoteFileName;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_tasksById[task.id] = task;
        m_pendingIds.push_back(task.id);
    }
    {
        std::lock_guard<std::mutex> lock(m_uploadBatch.mutex);
        ++m_uploadBatch.pending;
    }
    emit itemAdded(task.id, task.fileName, "Upload");
    emit itemStatus(task.id, "Pending");
    ensureWorkersRunning();
    emit queueStateChanged();
}

void TransferManager::enqueueDownload(const QString &remotePath, const QString &localPath) {
    resetBatchStateIfIdle();

    Task task;
    task.id = m_nextId++;
    task.isUpload = false;
    task.remotePath = remotePath;
    task.localPath = localPath;
    task.fileName = QFileInfo(localPath).fileName();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_tasksById[task.id] = task;
        m_pendingIds.push_back(task.id);
    }
    {
        std::lock_guard<std::mutex> lock(m_downloadBatch.mutex);
        ++m_downloadBatch.pending;
    }
    emit itemAdded(task.id, task.fileName, "Download");
    emit itemStatus(task.id, "Pending");
    ensureWorkersRunning();
    emit queueStateChanged();
}

bool TransferManager::recordBatchOutcome(BatchTracker &batch, bool ok, int &succeeded, int &failed) {
    std::lock_guard<std::mutex> lock(batch.mutex);
    if (ok)
        ++batch.succeeded;
    else
        ++batch.failed;
    if (--batch.pending == 0) {
        succeeded = batch.succeeded;
        failed = batch.failed;
        batch.succeeded = 0;
        batch.failed = 0;
        return true;
    }
    return false;
}

TransferManager::ConflictChoice TransferManager::decideConflictChoice(const QString &fileName) {
    if (m_batchOverwriteAll == 1)
        return ConflictChoice::Overwrite;
    if (m_batchOverwriteAll == 2)
        return ConflictChoice::Skip;

    ConflictChoice choice = ConflictChoice::Overwrite; // fail open if no prompt is wired up
    if (conflictPrompt) {
        // conflictPrompt shows a real Qt dialog, which must happen on the GUI thread -
        // this whole method runs on a worker thread, so marshal the call across and block
        // only THIS worker until the user answers (BlockingQueuedConnection), not the GUI
        // thread or any other worker.
        QMetaObject::invokeMethod(
            this, [this, fileName, &choice]() { choice = conflictPrompt(fileName); },
            Qt::BlockingQueuedConnection);
    }

    if (choice == ConflictChoice::OverwriteAll)
        m_batchOverwriteAll = 1;
    else if (choice == ConflictChoice::SkipAll)
        m_batchOverwriteAll = 2;
    return choice;
}

bool TransferManager::resolveConflict(IRemoteClient *client, qint64 id, const Task &task) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_tasksById.find(id);
        if (it == m_tasksById.end() || it->second.conflictChecked)
            return true;
        it->second.conflictChecked = true;
    }

    std::lock_guard<std::mutex> lock(m_conflictMutex);

    if (task.isUpload) {
        QSet<QString> *names;
        auto found = m_existingNamesByDir.find(task.remoteDir);
        if (found == m_existingNamesByDir.end()) {
            QSet<QString> fresh;
            std::vector<RemoteEntry> entries;
            QString listError;
            if (client->listDirectory(task.remoteDir, entries, listError)) {
                for (const RemoteEntry &entry : entries) {
                    if (!entry.isDirectory)
                        fresh.insert(entry.name);
                }
            }
            // Listing failure fails open (treated as "nothing there yet") rather than
            // blocking every upload in the batch on a problem that may be unrelated to
            // this specific file.
            found = m_existingNamesByDir.insert(task.remoteDir, fresh);
        }
        names = &found.value();

        if (!names->contains(task.remoteFileName))
            return true;

        ConflictChoice choice = decideConflictChoice(task.fileName);
        if (choice == ConflictChoice::Skip || choice == ConflictChoice::SkipAll)
            return false;

        // Overwrite: delete the existing remote file first so the transfer starts fresh
        // from byte 0, rather than uploadFile's own resume logic treating it as a
        // continuation of what is actually an unrelated file. Best-effort - if the delete
        // itself fails, the upload still proceeds (worst case it falls back to the normal
        // resume behavior against the file that's still there).
        QString dir = task.remoteDir;
        if (!dir.endsWith('/'))
            dir += '/';
        QString deleteError;
        client->deleteEntry(dir + task.remoteFileName, false, deleteError);
        names->remove(task.remoteFileName);
        return true;
    }

    // Download: the conflict is a LOCAL file already sitting at the destination path - a
    // plain filesystem check, no network round trip or per-directory cache needed.
    if (!QFileInfo::exists(task.localPath))
        return true;

    ConflictChoice choice = decideConflictChoice(task.fileName);
    if (choice == ConflictChoice::Skip || choice == ConflictChoice::SkipAll)
        return false;

    // Overwrite: delete the existing local file first, same reasoning as the upload side -
    // downloadFile's own resume logic otherwise treats an unrelated same-named local file
    // as a partial copy of THIS download and corrupts it by appending onto it.
    QFile::remove(task.localPath);
    return true;
}

void TransferManager::updateCancelFlag() {
    m_cancelFlag = m_pauseRequested.load() || m_stopRequested.load();
}

void TransferManager::ensureWorkersRunning() {
    // While paused or still winding down a stop(), new workers must not start - paused
    // work just waits for resume(), and anything enqueued mid-stop waits for
    // onWorkerExiting() to clear m_stopRequested once the last worker has actually drained.
    if (m_pauseRequested || m_stopRequested)
        return;

    size_t queueSize;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        queueSize = m_pendingIds.size();
    }
    // Deliberately NOT "min(queueSize, kMaxWorkers)" - that looked right but caused
    // exactly the "uploads one at a time" bug: if a file is dropped while one worker is
    // already busy, queueSize at THAT instant is just 1, so wanted came out to 1 and no
    // second worker ever started - the new file just waited for the busy worker to loop
    // back around, serializing every upload that doesn't happen to land in the queue in
    // the same instant as an earlier one. Any pending work at all should try to bring the
    // full worker count online; a worker that starts and finds the queue already drained
    // by faster siblings just exits immediately - cheap and harmless.
    int wanted = queueSize > 0 ? AppSettings::concurrentTransfers() : 0;
    while (m_activeWorkers < wanted) {
        m_activeWorkers++;
        m_workers.emplace_back(&TransferManager::workerThreadMain, this);
    }
}

void TransferManager::pause() {
    m_pauseRequested = true;
    updateCancelFlag();
    emit queueStateChanged();
}

void TransferManager::resume() {
    m_pauseRequested = false;
    updateCancelFlag();
    ensureWorkersRunning();
    emit queueStateChanged();
}

void TransferManager::stop() {
    m_stopRequested = true;
    m_pauseRequested = false; // stop supersedes a pause - nothing is left resumable
    updateCancelFlag();

    // Anything still sitting in the pending queue never reaches a worker (and so never
    // gets a chance to see m_cancelFlag) - discard it here directly. Whatever's currently
    // IN FLIGHT is handled by the worker itself once its uploadFile/downloadFile call
    // aborts (see workerThreadMain) - this just has to wait for that to happen rather than
    // trying to force it from outside.
    std::vector<std::pair<qint64, bool>> canceled; // (id, isUpload)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        while (!m_pendingIds.empty()) {
            qint64 id = m_pendingIds.front();
            m_pendingIds.pop_front();
            auto it = m_tasksById.find(id);
            if (it == m_tasksById.end())
                continue;
            it->second.state = TaskState::Canceled;
            canceled.emplace_back(id, it->second.isUpload);
        }
    }

    for (const auto &entry : canceled) {
        emit itemStatus(entry.first, "Canceled");
        int succeeded = 0, failed = 0;
        if (entry.second) {
            if (recordBatchOutcome(m_uploadBatch, false, succeeded, failed))
                emit allUploadsFinished(succeeded, failed);
        } else {
            if (recordBatchOutcome(m_downloadBatch, false, succeeded, failed))
                emit allDownloadsFinished(succeeded, failed);
        }
    }

    // No worker is going to call onWorkerExiting() if none was running in the first
    // place (queue was idle, or every task was still merely Pending and just got
    // discarded above) - settle the stop state here instead so a later enqueue isn't
    // mistaken for still winding down a stop that never actually had anything in flight.
    if (m_activeWorkers == 0) {
        m_stopRequested = false;
        updateCancelFlag();
    }
    emit queueStateChanged();
}

void TransferManager::retryFailed() {
    std::vector<qint64> retryIds;
    int retryUploads = 0, retryDownloads = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto &entry : m_tasksById) {
            if (entry.second.state != TaskState::Error)
                continue;
            entry.second.state = TaskState::Pending;
            m_pendingIds.push_back(entry.first);
            retryIds.push_back(entry.first);
            if (entry.second.isUpload)
                ++retryUploads;
            else
                ++retryDownloads;
        }
    }

    if (retryUploads > 0) {
        std::lock_guard<std::mutex> lock(m_uploadBatch.mutex);
        m_uploadBatch.pending += retryUploads;
    }
    if (retryDownloads > 0) {
        std::lock_guard<std::mutex> lock(m_downloadBatch.mutex);
        m_downloadBatch.pending += retryDownloads;
    }

    for (qint64 id : retryIds)
        emit itemStatus(id, "Pending");
    ensureWorkersRunning();
    emit queueStateChanged();
}

bool TransferManager::hasFailedTasks() {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto &entry : m_tasksById) {
        if (entry.second.state == TaskState::Error)
            return true;
    }
    return false;
}

bool TransferManager::hasOutstandingWork() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_pendingIds.empty())
            return true;
    }
    return m_activeWorkers > 0;
}

void TransferManager::onWorkerExiting() {
    bool wasLastWorker = (--m_activeWorkers == 0);
    if (wasLastWorker && m_stopRequested) {
        m_stopRequested = false;
        updateCancelFlag();
        ensureWorkersRunning(); // picks up anything enqueued while the stop was draining
    }
    emit queueStateChanged();
}

void TransferManager::workerThreadMain() {
    QString cloneError;
    std::unique_ptr<IRemoteClient> client = m_client ? m_client->clone(cloneError) : nullptr;
    if (!client) {
        onWorkerExiting();
        return;
    }

    while (true) {
        qint64 id;
        Task task;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_pauseRequested || m_pendingIds.empty())
                break;
            id = m_pendingIds.front();
            m_pendingIds.pop_front();
            auto it = m_tasksById.find(id);
            if (it == m_tasksById.end())
                continue;
            it->second.state = TaskState::Active;
            task = it->second;
        }

        if (!resolveConflict(client.get(), id, task)) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto it = m_tasksById.find(id);
                if (it != m_tasksById.end())
                    it->second.state = TaskState::Skipped;
            }
            emit itemStatus(id, "Skipped");
            int succeeded = 0, failed = 0;
            if (task.isUpload) {
                if (recordBatchOutcome(m_uploadBatch, false, succeeded, failed))
                    emit allUploadsFinished(succeeded, failed);
            } else {
                if (recordBatchOutcome(m_downloadBatch, false, succeeded, failed))
                    emit allDownloadsFinished(succeeded, failed);
            }
            emit queueStateChanged();
            continue;
        }

        emit itemStatus(id, task.isUpload ? "Uploading" : "Downloading");

        auto progress = [this, id](qint64 transferred, qint64 total) {
            emit itemProgress(id, transferred, total);
        };

        QString error;
        bool ok = task.isUpload
                      ? client->uploadFile(task.localPath, task.remoteDir, task.remoteFileName,
                                           progress, error, &m_cancelFlag)
                      : client->downloadFile(task.remotePath, task.localPath, progress, error,
                                             &m_cancelFlag);

        if (ok) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto it = m_tasksById.find(id);
                if (it != m_tasksById.end())
                    it->second.state = TaskState::Done;
            }
            emit itemRemoved(id);
            emit transferFinished();
            if (task.isUpload)
                m_sessionUploaded.fetch_add(1);
            else
                m_sessionDownloaded.fetch_add(1);
            int succeeded = 0, failed = 0;
            if (task.isUpload) {
                if (recordBatchOutcome(m_uploadBatch, true, succeeded, failed))
                    emit allUploadsFinished(succeeded, failed);
            } else {
                if (recordBatchOutcome(m_downloadBatch, true, succeeded, failed))
                    emit allDownloadsFinished(succeeded, failed);
            }
        } else if (m_stopRequested.load()) {
            // Aborted because of stop() - discarded for good, not resumed later.
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto it = m_tasksById.find(id);
                if (it != m_tasksById.end())
                    it->second.state = TaskState::Canceled;
            }
            emit itemStatus(id, "Canceled");
            int succeeded = 0, failed = 0;
            if (task.isUpload) {
                if (recordBatchOutcome(m_uploadBatch, false, succeeded, failed))
                    emit allUploadsFinished(succeeded, failed);
            } else {
                if (recordBatchOutcome(m_downloadBatch, false, succeeded, failed))
                    emit allDownloadsFinished(succeeded, failed);
            }
        } else if (m_pauseRequested.load()) {
            // Aborted because of pause() - left as Pending (not Done/Error) and put back
            // at the FRONT of the queue so resume() continues this file before starting
            // any others, rather than cycling it to the back behind unrelated work. The
            // actual resume point is handled entirely inside uploadFile/downloadFile the
            // next time this id is picked up - nothing about where it stopped is tracked
            // here.
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto it = m_tasksById.find(id);
                if (it != m_tasksById.end())
                    it->second.state = TaskState::Paused;
                m_pendingIds.push_front(id);
            }
            emit itemStatus(id, "Paused");
            // Not resolved against the batch tracker - this task is still outstanding,
            // just not currently running.
        } else {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                auto it = m_tasksById.find(id);
                if (it != m_tasksById.end())
                    it->second.state = TaskState::Error;
            }
            emit itemStatus(id, "Error: " + error);
            if (task.isUpload)
                m_sessionUploadFailed.fetch_add(1);
            else
                m_sessionDownloadFailed.fetch_add(1);
            int succeeded = 0, failed = 0;
            if (task.isUpload) {
                if (recordBatchOutcome(m_uploadBatch, false, succeeded, failed))
                    emit allUploadsFinished(succeeded, failed);
            } else {
                if (recordBatchOutcome(m_downloadBatch, false, succeeded, failed))
                    emit allDownloadsFinished(succeeded, failed);
            }
        }
        emit queueStateChanged();
    }

    onWorkerExiting();
}
