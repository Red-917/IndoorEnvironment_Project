#pragma once

#include <QTcpServer>
#include <QTcpSocket>
#include <QHash>
#include <QJsonObject>

class DeviceServer : public QTcpServer {
    Q_OBJECT

public:
    explicit DeviceServer(QObject *parent = nullptr);

    bool start(quint16 port = 45454);

    void sendCommand(
        const QString &deviceId,
        const QString &command,
        const QJsonObject &params,
        int seq
        );

signals:
    void messageReceived(const QJsonObject &message);
    void logMessage(const QString &text);
    void clientCountChanged(int count);

protected:
    void incomingConnection(qintptr handle) override;

private slots:
    void readClient();
    void clientDisconnected();

private:
    QHash<QTcpSocket*, QByteArray> buffers;

    // 记录每个TCP连接对应的真实设备编号
    QHash<QTcpSocket*, QString> deviceIds;

    void writeJson(QTcpSocket *socket, const QJsonObject &obj);
};
