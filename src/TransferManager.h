#pragma once

#include "RemoteClient.h"

#include <QObject>

#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

// Multi-threaded upload/download queue - mirrors ExifBatchEditor's UploadDroppedFilesAsync:
// up to AppSettings::concurrentTransfers() (File > Transfer > Concurrent Transfers, 1-5)
// independently-cloned connections pull tasks off one shared queue until it's empty
// (round-robin via contention rather than static pre-assigned buckets, which balances
// naturally when files vary in size). Each worker is a plain std::thread; Qt's
// signal/slot system marshals its progress/status signals back to the GUI thread
// automatically since TransferManager itself lives there.
class TransferManager : public QObject {
    Q_OBJECT
public:
    explicit TransferManager(QObject *parent = nullptr);
    ~TransferManager() override;

    // Not owned, and must already be connected - TransferManager clones it per worker.
    void setClient(IRemoteClient *client) { m_client = client; }

    void enqueueUpload(const QString &localPath, const QString &remoteDir);
    void enqueueDownload(const QString &remotePath, const QString &localPath);

    // Stops any in-flight transfer at its next clean chunk boundary and leaves it (and
    // everything still queued) sitting as Paused/Pending - Resume() picks back up exactly
    // where each one left off (every uploadFile/downloadFile call is resume-aware; nothing
    // extra needs remembering here). Does nothing to tasks that already finished.
    void pause();
    void resume();

    // Cancels in-flight work at its next clean chunk boundary AND discards everything
    // still queued (marked Canceled, not resumed later) - unlike pause(), there is no way
    // back for canceled work short of dropping the files in again.
    void stop();

    // Re-queues every task currently in the Error state as a fresh Pending task (clearing
    // its error) and starts workers back up if needed. Tasks in any other state are left
    // alone.
    void retryFailed();

    bool isPaused() const { return m_pauseRequested.load(); }
    bool hasFailedTasks();
    bool hasOutstandingWork(); // pending queue non-empty, or a worker is still active

signals:
    void itemAdded(qint64 id, const QString &fileName, const QString &direction);
    void itemProgress(qint64 id, qint64 transferred, qint64 total);
    void itemStatus(qint64 id, const QString &status);
    void transferFinished(); // one file completed (success or failure) - browser should refresh

    // Fire once per UPLOAD/DOWNLOAD batch (not per file) - when the last transfer of that
    // kind that was pending at some point finishes, whether the batch was one file or
    // several queued/dropped together. Uploads and downloads are tracked independently -
    // a batch of one kind finishing doesn't affect a still-in-flight batch of the other.
    void allUploadsFinished(int succeeded, int failed);
    void allDownloadsFinished(int succeeded, int failed);

    // Fired whenever pause/resume/stop/retry (or a task settling into Error/clearing out
    // of it) might have changed what the Pause/Resume/Stop/Retry Failed buttons should
    // show - SessionWidget re-reads isPaused()/hasFailedTasks()/hasOutstandingWork() and
    // updates their enabled state in response, rather than this signal carrying the answer
    // itself.
    void queueStateChanged();

private:
    enum class TaskState { Pending, Active, Paused, Done, Error, Canceled };

    struct Task {
        qint64 id;
        bool isUpload;
        QString localPath;
        QString remoteDir;     // upload destination directory
        QString remoteFileName; // upload destination filename
        QString remotePath;    // download source (full path)
        QString fileName;      // for display
        TaskState state = TaskState::Pending;
    };

    void ensureWorkersRunning();
    void workerThreadMain();
    // Called by a worker right before it exits (queue drained, or paused). When this was
    // the last active worker AND a stop() is still winding down, clears that stop state and
    // gives any work enqueued during the drain a chance to start - see stop()'s own comment.
    void onWorkerExiting();
    void updateCancelFlag(); // recomputes m_cancelFlag from pause/stop request state

    // Tracks one batch (uploads and downloads counted separately, see m_uploadBatch/
    // m_downloadBatch below) under its own mutex - not atomics, since the "decrement,
    // check for zero, read-and-reset the tallies" sequence needs to happen as one atomic
    // step, not three separate ones, or a new enqueue landing in between could interleave
    // with the reset and undercount the NEXT batch. Resets itself to zero the moment a
    // batch completes, so a later batch starts counting fresh.
    struct BatchTracker {
        std::mutex mutex;
        int pending = 0;
        int succeeded = 0;
        int failed = 0;
    };

    // Records one task's outcome in the given tracker. Returns true (with succeeded/failed
    // set to that batch's final tally) exactly once per batch - for whichever task happens
    // to be the last one pending when it completes.
    static bool recordBatchOutcome(BatchTracker &batch, bool ok, int &succeeded, int &failed);

    IRemoteClient *m_client = nullptr; // not owned
    std::mutex m_mutex; // protects m_tasksById and m_pendingIds together

    // Every task ever enqueued, retained for its whole lifetime (not just while pending) -
    // unlike the original design, Stop/Pause/Retry Failed all need to find a task's
    // original parameters again after it has left the pending queue, so nothing is ever
    // erased from here; only Task::state changes.
    std::map<qint64, Task> m_tasksById;
    std::deque<qint64> m_pendingIds; // ids in m_tasksById ready for a worker to pick up

    std::vector<std::thread> m_workers;
    std::atomic<int> m_activeWorkers{0};
    qint64 m_nextId = 1;

    // Pause and Stop share one cancel flag (m_cancelFlag) passed into every uploadFile/
    // downloadFile call - a worker that sees it return false afterward tells the two apart
    // from m_pauseRequested/m_stopRequested (never from anything the transfer call itself
    // returned) to decide whether the task becomes Paused (resumable) or Canceled (not).
    std::atomic<bool> m_pauseRequested{false};
    std::atomic<bool> m_stopRequested{false};
    std::atomic<bool> m_cancelFlag{false};

    BatchTracker m_uploadBatch;
    BatchTracker m_downloadBatch;
};
