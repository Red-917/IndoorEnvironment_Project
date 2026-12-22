#pragma once
#include <QMainWindow>
#include <QSqlDatabase>
#include <QStandardItemModel>
#include <QMap>
#include <QDateTime>
#include "deviceserver.h"
#include "historywidget.h"

class QLabel; class QTableView; class QTextEdit; class QComboBox; class QDoubleSpinBox;
class QPushButton; class QTabWidget;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent=nullptr);
    ~MainWindow();
private slots:
    void handleMessage(const QJsonObject &obj);
    void refreshOnline();
    void sendManualCommand();
    void sendScene(const QString &scene);
    void exportCsv();
    void refreshHistory();
private:
    void setupUi();
    bool initDatabase();
    void saveTelemetry(const QString&, const QDateTime&, double,double,double);
    void saveEvent(const QString&, const QString&, const QString&);
    void updateDeviceRow(const QString&, double,double,double,const QDateTime&);
    void addLog(const QString&);
    void evaluateAlarm(const QString&, double,double,double);
    DeviceServer *server;
    QSqlDatabase db;
    QStandardItemModel *deviceModel;
    QTableView *deviceTable;
    QTextEdit *logView;
    QLabel *connectionLabel, *tempLabel, *humidityLabel, *lightLabel, *alarmLabel;
    QComboBox *deviceBox, *commandBox;
    QDoubleSpinBox *thresholdSpin;
    HistoryWidget *history;
    QMap<QString,QDateTime> lastSeen;
    QMap<QString,QVector<QPair<QDateTime,double>>> temperatureHistory;
    int commandSeq=1;
    int connectedClients=0;
    double tempThreshold=30.0, humidityThreshold=75.0;
};
