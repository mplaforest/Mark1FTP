#pragma once

#include "RemoteClient.h"

#include <QObject>

#include <atomic>
#include <deque>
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

private:
    struct Task {
        qint64 id;
        bool isUpload;
        QString localPath;
        QString remoteDir;     // upload destination directory
        QString remoteFileName; // upload destination filename
        QString remotePath;    // download source (full path)
        QString fileName;      // for display
    };

    void ensureWorkersRunning();
    void workerThreadMain();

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
    std::mutex m_mutex;
    std::deque<Task> m_queue;
    std::vector<std::thread> m_workers;
    std::atomic<int> m_activeWorkers{0};
    qint64 m_nextId = 1;

    BatchTracker m_uploadBatch;
    BatchTracker m_downloadBatch;
};
