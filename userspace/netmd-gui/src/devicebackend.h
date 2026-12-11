#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

class QThread;
class DeviceWorker;

class DeviceBackend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceNameChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString positionText READ positionText NOTIFY positionTextChanged)
    Q_PROPERTY(QString discTitle READ discTitle NOTIFY discTitleChanged)
    Q_PROPERTY(QString capacityText READ capacityText NOTIFY capacityTextChanged)
    Q_PROPERTY(int currentTrack READ currentTrack NOTIFY currentTrackChanged)
    Q_PROPERTY(bool hasDevice READ hasDevice NOTIFY hasDeviceChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double recordProgress READ recordProgress NOTIFY recordProgressChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit DeviceBackend(QObject *parent = nullptr);
    ~DeviceBackend() override;

    QString deviceName() const { return m_deviceName; }
    QString statusText() const { return m_statusText; }
    QString positionText() const { return m_positionText; }
    QString discTitle() const { return m_discTitle; }
    QString capacityText() const { return m_capacityText; }
    int currentTrack() const { return m_currentTrack; }
    bool hasDevice() const { return m_hasDevice; }
    bool busy() const { return m_busy; }
    double recordProgress() const { return m_recordProgress; }
    QVariantList tracks() const { return m_tracks; }
    QVariantList groups() const { return m_groups; }
    QString message() const { return m_message; }

    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void nextTrack();
    Q_INVOKABLE void prevTrack();
    Q_INVOKABLE void restartTrack();
    Q_INVOKABLE void fastForward();
    Q_INVOKABLE void rewind();
    Q_INVOKABLE void gotoTrack(int track);
    Q_INVOKABLE void renameTrack(int track, const QString &title);
    Q_INVOKABLE void renameDisc(const QString &title);
    Q_INVOKABLE void deleteTrack(int track);
    Q_INVOKABLE void moveTrack(int from, int to);
    Q_INVOKABLE void createGroup(const QString &name);
    Q_INVOKABLE void deleteGroup(int index);
    Q_INVOKABLE void renameGroup(int index, const QString &name);
    Q_INVOKABLE void putTrackInGroup(int track, int group);
    Q_INVOKABLE void moveGroup(int group, int track);
    Q_INVOKABLE void wipe();
    Q_INVOKABLE void recordFile(const QString &path, const QString &title);

signals:
    void deviceNameChanged();
    void statusTextChanged();
    void positionTextChanged();
    void discTitleChanged();
    void capacityTextChanged();
    void currentTrackChanged();
    void hasDeviceChanged();
    void busyChanged();
    void recordProgressChanged();
    void tracksChanged();
    void groupsChanged();
    void messageChanged();
    // worker requests (queued to the worker thread)
    void initRequested();
    void refreshAllRequested();
    void refreshStatusRequested();
    void playRequested();
    void pauseRequested();
    void stopRequested();
    void nextRequested();
    void prevRequested();
    void restartRequested();
    void ffRequested();
    void rewRequested();
    void gotoRequested(int track);
    void renameTrackRequested(int track, const QString &title);
    void renameDiscRequested(const QString &title);
    void deleteTrackRequested(int track);
    void moveTrackRequested(int from, int to);
    void createGroupRequested(const QString &name);
    void deleteGroupRequested(int index);
    void renameGroupRequested(int index, const QString &name);
    void putTrackRequested(int track, int group);
    void moveGroupRequested(int group, int track);
    void wipeRequested();
    void recordRequested(const QString &path, const QString &title);

private:
    void setDeviceName(const QString &v);
    void setStatus(const QString &status, int track, const QString &position);
    void setDisc(const QString &title, const QString &capacity);
    void setBusy(bool v);
    void setProgress(double v);
    void setMessage(const QString &v, bool isError);

    QThread *m_thread = nullptr;
    DeviceWorker *m_worker = nullptr;
    QTimer m_statusTimer;

    QString m_deviceName = QStringLiteral("No device");
    QString m_statusText;
    QString m_positionText;
    QString m_discTitle;
    QString m_capacityText;
    int m_currentTrack = 0;
    bool m_hasDevice = false;
    bool m_busy = false;
    double m_recordProgress = 0.0;
    QVariantList m_tracks;
    QVariantList m_groups;
    QString m_message;
    bool m_messageIsError = false;
};
