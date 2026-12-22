#include "mainwindow.h"
#include <QApplication>
#include <QHeaderView>
#include <QTableView>
#include <QTextEdit>
#include <QLabel>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>

MainWindow::MainWindow(QWidget *parent):QMainWindow(parent),server(new DeviceServer(this)) {
    setupUi();
    if(!initDatabase()) addLog("数据库初始化失败");
    connect(server,&DeviceServer::messageReceived,this,&MainWindow::handleMessage);
    connect(server,&DeviceServer::logMessage,this,&MainWindow::addLog);
    connect(server,&DeviceServer::clientCountChanged,this,[this](int count){ connectedClients=count; refreshOnline(); });
    server->start(45454);
    auto *timer=new QTimer(this); connect(timer,&QTimer::timeout,this,&MainWindow::refreshOnline); timer->start(1000);
    refreshHistory();
}
MainWindow::~MainWindow(){ if(db.isOpen()) db.close(); }
void MainWindow::setupUi(){
    setWindowTitle("室内环境监测与智能调节系统"); resize(1120,760);
    auto *tabs=new QTabWidget(this); setCentralWidget(tabs);
    auto *dashboard=new QWidget; auto *root=new QVBoxLayout(dashboard);
    auto *cards=new QHBoxLayout;
    auto makeCard=[&](const QString &title,QLabel **value){
        auto *box=new QGroupBox(title); auto *v=new QVBoxLayout(box);
        *value=new QLabel("--"); (*value)->setStyleSheet("font-size:26px;font-weight:600;color:#1769aa;");
        v->addWidget(*value); cards->addWidget(box);
    };
    makeCard("当前温度",&tempLabel); makeCard("当前湿度",&humidityLabel); makeCard("当前光照",&lightLabel);
    root->addLayout(cards);
    alarmLabel=new QLabel("告警：暂无"); alarmLabel->setStyleSheet("padding:8px;background:#eef5fb;border-radius:5px;");
    root->addWidget(alarmLabel);
    connectionLabel=new QLabel("TCP服务：启动中"); root->addWidget(connectionLabel);
    deviceModel=new QStandardItemModel(this);
    deviceModel->setHorizontalHeaderLabels({"设备ID","在线状态","温度(℃)","湿度(%)","光照(lx)","最后上报"});
    deviceTable = new QTableView;
    deviceTable->setModel(deviceModel);

    // 点击设备时，选中整行
    deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);

    // 一次只允许选择一个设备
    deviceTable->setSelectionMode(QAbstractItemView::SingleSelection);

    deviceTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);    root->addWidget(deviceTable,1);
    auto *sceneRow=new QHBoxLayout;
    for(const QString &s:QStringList{"舒适模式","节能模式","通风模式"}){
        auto *b=new QPushButton(s); sceneRow->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,s]{sendScene(s);});
    }
    root->addLayout(sceneRow);
    tabs->addTab(dashboard,"环境总览");
    auto *control=new QWidget; auto *form=new QFormLayout(control);
    deviceBox=new QComboBox; deviceBox->addItem("ALL","*");
    commandBox=new QComboBox; commandBox->addItems({"fan_on","fan_off","light_on","light_off","set_target"});
    thresholdSpin=new QDoubleSpinBox; thresholdSpin->setRange(0,100); thresholdSpin->setValue(26); thresholdSpin->setSuffix(" ℃");
    auto *send=new QPushButton("发送控制命令");
    form->addRow("目标设备",deviceBox); form->addRow("控制命令",commandBox); form->addRow("目标温度",thresholdSpin); form->addRow(send);
    connect(send,&QPushButton::clicked,this,&MainWindow::sendManualCommand);
    tabs->addTab(control,"设备控制");
    auto *historyPage=new QWidget; auto *hv=new QVBoxLayout(historyPage);
    history=new HistoryWidget; hv->addWidget(history);
    auto *exportBtn=new QPushButton("导出历史数据 CSV"); hv->addWidget(exportBtn);
    connect(exportBtn,&QPushButton::clicked,this,&MainWindow::exportCsv);
    tabs->addTab(historyPage,"历史数据");
    auto *logPage=new QWidget; auto *lv=new QVBoxLayout(logPage);
    logView=new QTextEdit; logView->setReadOnly(true); lv->addWidget(logView);
    tabs->addTab(logPage,"通信日志");
    statusBar()->showMessage("等待模拟设备连接");
}
bool MainWindow::initDatabase(){
    db=QSqlDatabase::addDatabase("QSQLITE"); db.setDatabaseName("environment.db");
    if(!db.open()){addLog(db.lastError().text());return false;}
    QSqlQuery q;
    return q.exec("CREATE TABLE IF NOT EXISTS telemetry(id INTEGER PRIMARY KEY AUTOINCREMENT, device_id TEXT, ts TEXT, temperature REAL, humidity REAL, light REAL)")
        && q.exec("CREATE TABLE IF NOT EXISTS events(id INTEGER PRIMARY KEY AUTOINCREMENT, ts TEXT, device_id TEXT, level TEXT, message TEXT)")
        && q.exec("CREATE TABLE IF NOT EXISTS commands(id INTEGER PRIMARY KEY AUTOINCREMENT, ts TEXT, device_id TEXT, command TEXT, result TEXT)");
}
void MainWindow::addLog(const QString &s){ if(logView) logView->append(QDateTime::currentDateTime().toString("HH:mm:ss  ")+s); }
void MainWindow::handleMessage(const QJsonObject &o){
    const QString id=o.value("device_id").toString();
    const QString type=o.value("msg_type").toString();
    const QDateTime now=QDateTime::currentDateTime();
    // 在线状态由TCP会话中的心跳/数据消息共同刷新；停止遥测不等于断开设备。
    lastSeen[id]=now;
    if(deviceBox->findData(id)<0) deviceBox->addItem(id,id);
    if(type=="telemetry"){
        const QJsonObject p=o.value("payload").toObject();
        if(!p.contains("temperature")||!p.contains("humidity")||!p.contains("light")){addLog("遥测字段不完整");return;}
        double t=p.value("temperature").toDouble(-999), h=p.value("humidity").toDouble(-1), l=p.value("light").toDouble(-1);
        if(t < -20 || t > 80 || h < 0 || h > 100 || l < 0 || l > 200000){addLog("遥测数值超出允许范围，已忽略");return;}
        updateDeviceRow(id,t,h,l,now); saveTelemetry(id,now,t,h,l); evaluateAlarm(id,t,h,l);
        tempLabel->setText(QString::number(t,'f',1)+" ℃"); humidityLabel->setText(QString::number(h,'f',1)+" %"); lightLabel->setText(QString::number(l,'f',0)+" lx");
        auto &v=temperatureHistory[id]; v.append({now,t}); if(v.size()>60)v.remove(0,v.size()-60);
        refreshHistory();
    } else if(type=="heartbeat") {
        addLog(QString("心跳：%1（设备保持在线）").arg(id));
    } else if(type=="ack") {
        const QString result=o.value("status").toString("unknown");
        saveEvent(id,"INFO",QString("命令应答：%1").arg(result));
        addLog(QString("ACK %1 seq=%2 status=%3").arg(id).arg(o.value("seq").toInt()).arg(result));
    } else if(type=="event") {
        const QString msg=o.value("message").toString("设备事件");
        saveEvent(id,"WARN",msg); alarmLabel->setText("告警："+id+" - "+msg);
    } else addLog("未知消息类型："+type);
}
void MainWindow::updateDeviceRow(const QString &id,double t,double h,double l,const QDateTime &ts){
    int row=-1;
    for(int i=0;i<deviceModel->rowCount();++i) if(deviceModel->item(i,0)->text()==id){row=i;break;}
    if(row<0){row=deviceModel->rowCount();deviceModel->insertRow(row);deviceModel->setItem(row,0,new QStandardItem(id));}
    QStringList vals={id,"在线",QString::number(t,'f',1),QString::number(h,'f',1),QString::number(l,'f',0),ts.toString("yyyy-MM-dd HH:mm:ss")};
    for(int c=1;c<vals.size();++c) deviceModel->setItem(row,c,new QStandardItem(vals[c]));
}
void MainWindow::refreshOnline(){
    const auto now=QDateTime::currentDateTime();
    for(int r=0;r<deviceModel->rowCount();++r){
        QString id=deviceModel->item(r,0)->text();
        bool online=lastSeen.contains(id)&&lastSeen[id].secsTo(now)<=6;
        deviceModel->item(r,1)->setText(online?"在线":"离线");
    }
    connectionLabel->setText(QString("TCP服务：%1 | 已连接模拟设备：%2").arg(server->isListening()?"监听中":"停止").arg(connectedClients));
}
void MainWindow::saveTelemetry(const QString&id,const QDateTime&ts,double t,double h,double l){
    QSqlQuery q; q.prepare("INSERT INTO telemetry(device_id,ts,temperature,humidity,light) VALUES(?,?,?,?,?)");
    q.addBindValue(id);q.addBindValue(ts.toString(Qt::ISODate));q.addBindValue(t);q.addBindValue(h);q.addBindValue(l);
    if(!q.exec()) addLog("保存遥测失败："+q.lastError().text());
}
void MainWindow::saveEvent(const QString&id,const QString&level,const QString&msg){
    QSqlQuery q; q.prepare("INSERT INTO events(ts,device_id,level,message) VALUES(?,?,?,?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));q.addBindValue(id);q.addBindValue(level);q.addBindValue(msg);q.exec();
}
void MainWindow::evaluateAlarm(const QString&id,double t,double h,double){
    QStringList alarms;
    if(t>tempThreshold) alarms<<"温度超阈值";
    if(h>humidityThreshold) alarms<<"湿度超阈值";
    if(!alarms.isEmpty()){QString msg=alarms.join("、");alarmLabel->setText("告警："+id+" - "+msg);saveEvent(id,"WARN",msg);}
    else alarmLabel->setText("告警：暂无超阈值数据");
}
void MainWindow::sendManualCommand(){
    QString cmd=commandBox->currentText(); QJsonObject params;
    if(cmd=="set_target") params.insert("target",thresholdSpin->value());
    const QString id=deviceBox->currentData().toString();
    server->sendCommand(id,cmd,params,commandSeq++);
    QSqlQuery q; q.prepare("INSERT INTO commands(ts,device_id,command,result) VALUES(?,?,?,?)");
    q.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));q.addBindValue(id);q.addBindValue(cmd);q.addBindValue("已发送/等待ACK");q.exec();
}
void MainWindow::sendScene(const QString &scene)
{
    // 获取主页设备表格当前选中的行
    QModelIndex index = deviceTable->currentIndex();

    if (!index.isValid()) {
        QMessageBox::warning(this, "提示", "请先在环境总览中选择一个设备！");
        return;
    }

    // 获取选中设备的ID
    int row = index.row();
    QString id = deviceModel->item(row, 0)->text();

    // 根据选中的设备发送场景命令
    if (scene == "舒适模式") {
        server->sendCommand(id, "fan_on", {}, commandSeq++);
        server->sendCommand(id, "set_target",
                            {{"target", 25.0}}, commandSeq++);
    }
    else if (scene == "节能模式") {
        server->sendCommand(id, "fan_off", {}, commandSeq++);
        server->sendCommand(id, "light_off", {}, commandSeq++);
    }
    else if (scene == "通风模式") {
        server->sendCommand(id, "fan_on", {}, commandSeq++);
    }

    addLog(QString("设备 %1 已切换场景：%2").arg(id, scene));
}
void MainWindow::refreshHistory(){
    QSqlQuery q("SELECT ts,temperature FROM telemetry ORDER BY id DESC LIMIT 40");
    QVector<QPair<QDateTime,double>> v;
    while(q.next()) v.prepend({QDateTime::fromString(q.value(0).toString(),Qt::ISODate),q.value(1).toDouble()});
    if(history) history->setValues(v);
}
void MainWindow::exportCsv(){
    QString path=QFileDialog::getSaveFileName(this,"导出历史数据","environment_history.csv","CSV (*.csv)");
    if(path.isEmpty())return;
    QFile f(path); if(!f.open(QIODevice::WriteOnly|QIODevice::Text)){QMessageBox::warning(this,"导出失败","无法写入文件");return;}
    QTextStream out(&f); out<<"device_id,timestamp,temperature,humidity,light\n";
    QSqlQuery q("SELECT device_id,ts,temperature,humidity,light FROM telemetry ORDER BY id");
    while(q.next()) out<<q.value(0).toString()<<","<<q.value(1).toString()<<","<<q.value(2).toString()<<","<<q.value(3).toString()<<","<<q.value(4).toString()<<"\n";
    QMessageBox::information(this,"导出完成","历史数据已导出。");
}
