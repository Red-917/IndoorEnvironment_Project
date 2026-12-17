#include "deviceserver.h"

#include <QJsonDocument>
#include <QDateTime>
#include <QJsonParseError>

DeviceServer::DeviceServer(QObject *parent)
    : QTcpServer(parent) {
}

bool DeviceServer::start(quint16 port) {
    const bool ok = listen(QHostAddress::AnyIPv4, port);

    emit logMessage(
        ok ? QString("TCP服务已启动，端口 %1").arg(port)
           : QString("TCP服务启动失败：%1").arg(errorString())
        );

    return ok;
}

void DeviceServer::incomingConnection(qintptr handle) {
    auto *socket = new QTcpSocket(this);

    if (!socket->setSocketDescriptor(handle)) {
        socket->deleteLater();
        return;
    }

    buffers.insert(socket, QByteArray());
    deviceIds.insert(socket, QString());

    connect(socket, &QTcpSocket::readyRead,
            this, &DeviceServer::readClient);

    connect(socket, &QTcpSocket::disconnected,
            this, &DeviceServer::clientDisconnected);

    emit logMessage(
        QString("客户端接入：%1")
            .arg(socket->peerAddress().toString())
        );

    emit clientCountChanged(buffers.size());
}

void DeviceServer::readClient() {
    auto *socket = qobject_cast<QTcpSocket*>(sender());

    if (!socket) {
        return;
    }

    QByteArray &buffer = buffers[socket];
    buffer += socket->readAll();

    while (true) {
        const int pos = buffer.indexOf('\n');

        if (pos < 0) {
            break;
        }

        const QByteArray line = buffer.left(pos).trimmed();
        buffer.remove(0, pos + 1);

        if (line.isEmpty()) {
            continue;
        }

        QJsonParseError error;

        const QJsonDocument doc =
            QJsonDocument::fromJson(line, &error);

        if (error.error != QJsonParseError::NoError
            || !doc.isObject()) {

            emit logMessage("收到非法JSON消息，已忽略");
            continue;
        }

        const QJsonObject obj = doc.object();

        if (!obj.contains("device_id")
            || !obj.contains("msg_type")) {

            emit logMessage(
                "消息缺少device_id或msg_type，已忽略"
                );

            continue;
        }

        // 记录当前连接对应的真实设备编号
        const QString id = obj.value("device_id").toString();

        if (!id.isEmpty() && id != "*") {
            deviceIds[socket] = id;
        }

        emit messageReceived(obj);

        emit logMessage(
            QString("RX %1").arg(QString::fromUtf8(line))
            );
    }
}

void DeviceServer::clientDisconnected() {
    auto *socket = qobject_cast<QTcpSocket*>(sender());

    if (!socket) {
        return;
    }

    emit logMessage(
        QString("客户端断开：%1")
            .arg(socket->peerAddress().toString())
        );

    buffers.remove(socket);
    deviceIds.remove(socket);

    socket->deleteLater();

    emit clientCountChanged(buffers.size());
}

void DeviceServer::writeJson(
    QTcpSocket *socket,
    const QJsonObject &obj
    ) {
    if (socket
        && socket->state() == QAbstractSocket::ConnectedState) {

        socket->write(
            QJsonDocument(obj).toJson(QJsonDocument::Compact)
            + "\n"
            );
    }
}

void DeviceServer::sendCommand(
    const QString &deviceId,
    const QString &command,
    const QJsonObject &params,
    int seq
    ) {
    int sent = 0;

    // 遍历所有已连接客户端
    for (auto it = buffers.begin(); it != buffers.end(); ++it) {

        QTcpSocket *socket = it.key();

        if (!socket
            || socket->state() != QAbstractSocket::ConnectedState) {
            continue;
        }

        // 获取当前连接对应的真实设备编号
        const QString realId = deviceIds.value(socket);

        if (realId.isEmpty()) {
            continue;
        }

        // 指定设备时，只发送给对应设备
        if (deviceId != "*" && deviceId != realId) {
            continue;
        }

        // 每个客户端收到自己的设备编号，而不是"*"
        QJsonObject obj{
            {"device_id", realId},
            {"msg_type", "command"},
            {"timestamp",
             QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {"seq", seq},
            {"command", command},
            {"params", params}
        };

        writeJson(socket, obj);

        ++sent;

        emit logMessage(
            QString("命令发送成功：设备=%1，命令=%2")
                .arg(realId, command)
            );
    }

    if (sent == 0) {
        emit logMessage(
            QString("命令未发送：没有找到符合条件的在线设备，目标=%1")
                .arg(deviceId)
            );
    } else {
        emit logMessage(
            QString("命令发送完成：%1，共发送给 %2 台设备")
                .arg(command)
                .arg(sent)
            );
    }
}
