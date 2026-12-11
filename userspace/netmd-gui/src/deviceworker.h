#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

struct netmd_context;
struct netmd_dev_handle;

class DeviceWorker : public QObject
{
    Q_OBJECT
public:
    explicit DeviceWorker(QObject *parent = nullptr);
    ~DeviceWorker() override;

public slots:
    void init();
    void refreshAll();
    void refreshStatus();
    void play();
    void pause();
    void stop();
    void next();
    void prev();
    void restart();
    void fastForward();
    void rewind();
    void gotoTrack(int track);
    void renameTrack(int track, const QString &title);
    void renameDisc(const QString &title);
    void deleteTrack(int track);
    void moveTrack(int from, int to);
    void createGroup(const QString &name);
    void deleteGroup(int index);
    void renameGroup(int index, const QString &name);
    void putTrackInGroup(int track, int group);
    void moveGroup(int group, int track);
    void wipe();
    void recordFile(const QString &path, const QString &title);

signals:
    void deviceChanged(const QString &name);
    void statusChanged(const QString &statusText, int track, const QString &positionText);
    void discChanged(const QString &discTitle, const QString &capacityText);
    void tracksChanged(const QVariantList &tracks);
    void groupsChanged(const QVariantList &groups);
    void busyChanged(bool busy);
    void progressChanged(double fraction);
    void notification(const QString &message, bool isError);

private:
    bool ensureOpen();
    void emitStatus();
    void emitDisc();
    void emitTracks();
    void runSimple(const char *what, int (DeviceWorker::*fn)());

    netmd_context *m_ctx = nullptr;
    netmd_dev_handle *m_dev = nullptr;
};
