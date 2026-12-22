#pragma once
#include <QWidget>
#include <QVector>
#include <QDateTime>
class HistoryWidget : public QWidget {
    Q_OBJECT
public:
    explicit HistoryWidget(QWidget *parent=nullptr);
    void setValues(const QVector<QPair<QDateTime,double>> &values);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QVector<QPair<QDateTime,double>> points;
};
