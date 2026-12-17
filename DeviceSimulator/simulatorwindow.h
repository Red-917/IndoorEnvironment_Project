#ifndef SIMULATORWINDOW_H
#define SIMULATORWINDOW_H

#include <QMainWindow>
#include <QTcpSocket>
#include <QTimer>
#include <QJsonObject>
#include <QByteArray>

class QLineEdit;
class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
class QLabel;
class QTextEdit;
class QPushButton;

class SimulatorWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit SimulatorWindow(QWidget *parent = nullptr);

private slots:
    void connectToServer();
    void disconnectFromServer();
    void toggleTelemetry();
    void sendTelemetry();
    void sendHeartbeat();
    void readServerData();
    void socketStateChanged(QAbstractSocket::SocketState state);

private:
    void buildUi();
    void appendLog(const QString &text);
    void sendJson(const QJsonObject &obj);
    void handleCommand(const QJsonObject &obj);
    QString nowUtc() const;

    QTcpSocket *socket;
    QTimer *telemetryTimer;
    QTimer *heartbeatTimer;
    QByteArray receiveBuffer;
    int sequence;
    double temperature;
    double humidity;
    int light;
    bool fanOn;
    bool lampOn;
    double targetTemperature;

    QLineEdit *hostEdit;
    QSpinBox *portSpin;
    QLineEdit *deviceIdEdit;
    QDoubleSpinBox *temperatureSpin;
    QDoubleSpinBox *humiditySpin;
    QSpinBox *lightSpin;
    QDoubleSpinBox *targetSpin;
    QCheckBox *fanCheck;
    QCheckBox *lampCheck;
    QLabel *connectionLabel;
    QTextEdit *logEdit;
    QPushButton *connectButton;
    QPushButton *telemetryButton;
};

#endif // SIMULATORWINDOW_H
