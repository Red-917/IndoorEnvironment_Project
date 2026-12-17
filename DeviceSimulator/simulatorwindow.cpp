#include "simulatorwindow.h"

#include <QLineEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLabel>
#include <QTextEdit>
#include <QPushButton>
#include <QGroupBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRandomGenerator>
#include <QStatusBar>

SimulatorWindow::SimulatorWindow(QWidget *parent)
    : QMainWindow(parent), socket(new QTcpSocket(this)),
      telemetryTimer(new QTimer(this)), heartbeatTimer(new QTimer(this)), sequence(0), temperature(24.0),
      humidity(50.0), light(350), fanOn(false), lampOn(false),
      targetTemperature(26.0)
{
    buildUi();
    telemetryTimer->setInterval(2000);
    heartbeatTimer->setInterval(2000);
    connect(heartbeatTimer, &QTimer::timeout, this, &SimulatorWindow::sendHeartbeat);
    connect(telemetryTimer, &QTimer::timeout, this, &SimulatorWindow::sendTelemetry);
    connect(socket, &QTcpSocket::readyRead, this, &SimulatorWindow::readServerData);
    connect(socket, &QTcpSocket::stateChanged, this, &SimulatorWindow::socketStateChanged);
    connect(socket,
            QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this,
            [this](QAbstractSocket::SocketError) {
                appendLog(QStringLiteral("网络错误：") + socket->errorString());
            });
}

void SimulatorWindow::buildUi()
{
    setWindowTitle(QStringLiteral("Qt 设备模拟客户端"));
    resize(680, 620);

    QWidget *central = new QWidget(this);
    QVBoxLayout *root = new QVBoxLayout(central);

    QGroupBox *connectionBox = new QGroupBox(QStringLiteral("服务器连接"), central);
    QFormLayout *connectionForm = new QFormLayout(connectionBox);
    hostEdit = new QLineEdit(QStringLiteral("127.0.0.1"), connectionBox);
    portSpin = new QSpinBox(connectionBox);
    portSpin->setRange(1, 65535);
    portSpin->setValue(45454);
    deviceIdEdit = new QLineEdit(QStringLiteral("room-01"), connectionBox);
    connectionForm->addRow(QStringLiteral("服务器地址："), hostEdit);
    connectionForm->addRow(QStringLiteral("端口："), portSpin);
    connectionForm->addRow(QStringLiteral("设备编号："), deviceIdEdit);
    QHBoxLayout *connectionButtons = new QHBoxLayout;
    connectButton = new QPushButton(QStringLiteral("连接服务器"), connectionBox);
    QPushButton *disconnectButton = new QPushButton(QStringLiteral("断开连接"), connectionBox);
    connectionButtons->addWidget(connectButton);
    connectionButtons->addWidget(disconnectButton);
    connectionForm->addRow(connectionButtons);
    connectionLabel = new QLabel(QStringLiteral("未连接"), connectionBox);
    connectionForm->addRow(QStringLiteral("连接状态："), connectionLabel);
    root->addWidget(connectionBox);

    QGroupBox *dataBox = new QGroupBox(QStringLiteral("模拟传感器数据"), central);
    QFormLayout *dataForm = new QFormLayout(dataBox);
    temperatureSpin = new QDoubleSpinBox(dataBox);
    temperatureSpin->setRange(-20, 60); temperatureSpin->setDecimals(1); temperatureSpin->setValue(24.0); temperatureSpin->setSuffix(QStringLiteral(" ℃"));
    humiditySpin = new QDoubleSpinBox(dataBox);
    humiditySpin->setRange(0, 100); humiditySpin->setDecimals(1); humiditySpin->setValue(50.0); humiditySpin->setSuffix(QStringLiteral(" %"));
    lightSpin = new QSpinBox(dataBox);
    lightSpin->setRange(0, 2000); lightSpin->setValue(350); lightSpin->setSuffix(QStringLiteral(" lx"));
    targetSpin = new QDoubleSpinBox(dataBox);
    targetSpin->setRange(16, 30); targetSpin->setDecimals(1); targetSpin->setValue(26.0); targetSpin->setSuffix(QStringLiteral(" ℃"));
    fanCheck = new QCheckBox(QStringLiteral("风扇开启"), dataBox);
    lampCheck = new QCheckBox(QStringLiteral("照明开启"), dataBox);
    dataForm->addRow(QStringLiteral("温度："), temperatureSpin);
    dataForm->addRow(QStringLiteral("湿度："), humiditySpin);
    dataForm->addRow(QStringLiteral("光照："), lightSpin);
    dataForm->addRow(QStringLiteral("目标温度："), targetSpin);
    dataForm->addRow(fanCheck);
    dataForm->addRow(lampCheck);
    root->addWidget(dataBox);

    QHBoxLayout *actions = new QHBoxLayout;
    telemetryButton = new QPushButton(QStringLiteral("开始自动上报"), central);
    QPushButton *onceButton = new QPushButton(QStringLiteral("立即上报一次"), central);
    actions->addWidget(telemetryButton);
    actions->addWidget(onceButton);
    root->addLayout(actions);

    logEdit = new QTextEdit(central);
    logEdit->setReadOnly(true);
    logEdit->setPlaceholderText(QStringLiteral("这里显示连接、数据上报和服务器控制命令的通信日志。"));
    root->addWidget(logEdit, 1);

    setCentralWidget(central);
    connect(connectButton, &QPushButton::clicked, this, &SimulatorWindow::connectToServer);
    connect(disconnectButton, &QPushButton::clicked, this, &SimulatorWindow::disconnectFromServer);
    connect(telemetryButton, &QPushButton::clicked, this, &SimulatorWindow::toggleTelemetry);
    connect(onceButton, &QPushButton::clicked, this, &SimulatorWindow::sendTelemetry);
}

QString SimulatorWindow::nowUtc() const
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

void SimulatorWindow::appendLog(const QString &text)
{
    logEdit->append(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + text);
}

void SimulatorWindow::connectToServer()
{
    if (deviceIdEdit->text().trimmed().isEmpty()) {
        appendLog(QStringLiteral("设备编号不能为空。"));
        return;
    }
    if (socket->state() == QAbstractSocket::ConnectedState) return;
    appendLog(QStringLiteral("正在连接服务器 %1:%2 ...").arg(hostEdit->text()).arg(portSpin->value()));
    socket->connectToHost(hostEdit->text().trimmed(), static_cast<quint16>(portSpin->value()));
}

void SimulatorWindow::disconnectFromServer()
{
    telemetryTimer->stop();
    telemetryButton->setText(QStringLiteral("开始自动上报"));
    socket->disconnectFromHost();
}

void SimulatorWindow::socketStateChanged(QAbstractSocket::SocketState state)
{
    const bool connected = (state == QAbstractSocket::ConnectedState);
    if (connected) {
        heartbeatTimer->start();
        sendHeartbeat();
    } else if (state == QAbstractSocket::UnconnectedState) {
        heartbeatTimer->stop();
    }
    connectionLabel->setText(connected ? QStringLiteral("已连接") : QStringLiteral("未连接"));
    connectButton->setEnabled(!connected && state != QAbstractSocket::ConnectingState);
    if (connected) appendLog(QStringLiteral("TCP连接成功。"));
    else if (state == QAbstractSocket::UnconnectedState) appendLog(QStringLiteral("TCP连接已断开。"));
}

void SimulatorWindow::toggleTelemetry()
{
    if (socket->state() != QAbstractSocket::ConnectedState) {
        appendLog(QStringLiteral("请先连接服务器，再开始自动上报。"));
        return;
    }
    if (telemetryTimer->isActive()) {
        telemetryTimer->stop();
        telemetryButton->setText(QStringLiteral("开始自动上报"));
        appendLog(QStringLiteral("已停止自动上报；TCP连接和心跳保持，设备仍在线。"));
    } else {
        telemetryTimer->start();
        telemetryButton->setText(QStringLiteral("停止自动上报"));
        sendTelemetry();
        appendLog(QStringLiteral("已启动自动上报，间隔2秒。"));
    }
}

void SimulatorWindow::sendJson(const QJsonObject &obj)
{
    if (socket->state() != QAbstractSocket::ConnectedState) {
        appendLog(QStringLiteral("发送失败：尚未连接服务器。"));
        return;
    }
    const QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact) + "\n";
    socket->write(bytes);
}

void SimulatorWindow::sendHeartbeat()
{
    if (socket->state() != QAbstractSocket::ConnectedState) return;
    QJsonObject message;
    message.insert("device_id", deviceIdEdit->text().trimmed());
    message.insert("msg_type", "heartbeat");
    message.insert("timestamp", nowUtc());
    message.insert("seq", ++sequence);
    sendJson(message);
}

void SimulatorWindow::sendTelemetry()
{
    if (socket->state() != QAbstractSocket::ConnectedState) return;

    // 在界面当前值附近加入轻微随机波动，模拟传感器连续采样。
    const double temperatureBase = temperatureSpin->value();
    const double humidityBase = humiditySpin->value();
    const int lightBase = lightSpin->value();
    temperature = qBound(16.0, temperatureBase + (static_cast<int>(QRandomGenerator::global()->bounded(11)) - 5) * 0.1, 35.0);
    humidity = qBound(20.0, humidityBase + (static_cast<int>(QRandomGenerator::global()->bounded(11)) - 5) * 0.2, 80.0);
    light = qBound(50, lightBase + static_cast<int>(QRandomGenerator::global()->bounded(31)) - 15, 1000);
    temperatureSpin->setValue(temperature);
    humiditySpin->setValue(humidity);
    lightSpin->setValue(light);
    fanOn = fanCheck->isChecked();
    lampOn = lampCheck->isChecked();
    targetTemperature = targetSpin->value();

    QJsonObject payload;
    payload.insert("temperature", temperature);
    payload.insert("humidity", humidity);
    payload.insert("light", light);
    payload.insert("fan", fanOn);
    payload.insert("lamp", lampOn);
    payload.insert("target", targetTemperature);

    QJsonObject message;
    message.insert("device_id", deviceIdEdit->text().trimmed());
    message.insert("msg_type", "telemetry");
    message.insert("timestamp", nowUtc());
    message.insert("seq", ++sequence);
    message.insert("payload", payload);
    sendJson(message);
    appendLog(QStringLiteral("已上报：温度%1℃，湿度%2%，光照%3lx")
              .arg(temperature, 0, 'f', 1).arg(humidity, 0, 'f', 1).arg(light));
}

void SimulatorWindow::readServerData()
{
    receiveBuffer += socket->readAll();
    while (true) {
        const int pos = receiveBuffer.indexOf('\n');
        if (pos < 0) break;
        const QByteArray line = receiveBuffer.left(pos).trimmed();
        receiveBuffer.remove(0, pos + 1);
        if (line.isEmpty()) continue;
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            appendLog(QStringLiteral("收到无法解析的服务器消息。"));
            continue;
        }
        handleCommand(doc.object());
    }
}

void SimulatorWindow::handleCommand(const QJsonObject &obj)
{
    if (obj.value("msg_type").toString() != "command") return;
    const QString targetDevice = obj.value("device_id").toString();
    if (targetDevice != deviceIdEdit->text().trimmed()) return;

    const QString command = obj.value("command").toString();
    const int commandSeq = obj.value("seq").toInt();
    QString status = "ok";
    if (command == "fan_on") fanOn = true;
    else if (command == "fan_off") fanOn = false;
    else if (command == "lamp_on" || command == "light_on") lampOn = true;
    else if (command == "lamp_off" || command == "light_off") lampOn = false;
    else if (command == "set_target") {
        const double value = obj.value("params").toObject().value("target").toDouble(-1);
        if (value < 16 || value > 30) status = "rejected";
        else targetTemperature = value;
    } else {
        status = "rejected";
    }

    fanCheck->setChecked(fanOn);
    lampCheck->setChecked(lampOn);
    targetSpin->setValue(targetTemperature);

    QJsonObject payload;
    payload.insert("fan", fanOn);
    payload.insert("lamp", lampOn);
    payload.insert("target", targetTemperature);
    QJsonObject ack;
    ack.insert("device_id", deviceIdEdit->text().trimmed());
    ack.insert("msg_type", "ack");
    ack.insert("timestamp", nowUtc());
    ack.insert("seq", commandSeq);
    ack.insert("status", status);
    ack.insert("payload", payload);
    sendJson(ack);
    appendLog(QStringLiteral("收到服务器命令：%1，已回复ACK（%2）").arg(command, status));
}
