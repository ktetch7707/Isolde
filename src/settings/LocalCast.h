#pragma once

#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QSslCertificate>
#include <QSslKey>
#include <QTcpServer>
#include <QTimer>

class QProcess;
class QSslSocket;

class LocalCast final : public QTcpServer
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ isListening NOTIFY changed)
    Q_PROPERTY(bool tvSelected READ tvSelected NOTIFY changed)
    Q_PROPERTY(bool remoteSelected READ remoteSelected NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString tvPassword READ tvPassword NOTIFY changed)
    Q_PROPERTY(QString remotePassword READ remotePassword NOTIFY changed)
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY changed)

public:
    // Scope the listener, credentials and active clients to the current profile.
    explicit LocalCast(QObject* parent = nullptr);
    // Revoke connections and stop capture before destroying the profile.
    ~LocalCast() override;
    // Report the bound HTTPS origin for pairing.
    QString address() const;
    // Expose startup and capture failures in Network settings.
    QString error() const;
    // Show the current TV credential on the local screen.
    QString tvPassword() const;
    // Show the current phone credential on the local screen.
    QString remotePassword() const;
    // Allow clients to verify the private certificate out of band.
    QString fingerprint() const;
    // Report whether TV viewing is selected when Cast is on.
    bool tvSelected() const;
    // Report whether phone control is selected when Cast is on.
    bool remoteSelected() const;
    // Start or immediately revoke LAN access.
    Q_INVOKABLE void setEnabled(bool enabled);
    // Select an individual service and revoke its active connections when disabled.
    Q_INVOKABLE void setViewEnabled(bool remote, bool enabled);
    // Apply a password edit while the corresponding view is unavailable.
    Q_INVOKABLE void setPassword(bool remote, const QString& password);
    // Suspend desktop capture while Network settings exposes credentials.
    Q_INVOKABLE void setPairingVisible(bool visible);

signals:
    void changed();
    void remoteCommand(int command);

protected:
    // Reject off-link connections before any TLS or HTTP data is exchanged.
    void incomingConnection(qintptr descriptor) override;

private:
    // Apply the master switch and individual selection to one route.
    bool viewAvailable(bool remote) const;
    // Recheck the exact address and direct interface before serving clients.
    bool linkAvailable() const;
    // Shut down capture and every associated browser connection.
    void stop();
    // Parse one bounded HTTPS request and route authorized operations.
    void readRequest(QSslSocket* socket);
    // Capture the active X11 desktop and its local audio output for one TV.
    void startVideo(QSslSocket* socket);
    // Close the video connection and discard the encoder.
    void stopVideo();

    QString m_device;
    QHostAddress m_local;
    QHostAddress m_certificateIp;
    int m_prefix = 0;
    QString m_error;
    QString m_tvPassword;
    QString m_remotePassword;
    QSslCertificate m_certificate;
    QSslKey m_key;
    QTimer m_linkCheck;
    QPointer<QSslSocket> m_viewer;
    QPointer<QProcess> m_encoder;
    bool m_pairingVisible = false;
    bool m_tvSelected = true;
    bool m_remoteSelected = true;
    qint64 m_lastCommand = 0;
};
