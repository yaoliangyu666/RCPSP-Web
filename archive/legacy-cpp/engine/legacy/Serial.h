#ifndef SERIAL_H
#define SERIAL_H
#include<QVector>
#include<QDebug>
#include<QFormLayout>
#include<QLineEdit>
#include"Single_Algorithm.h"

class Serial : public Single_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit Serial(QWidget*parent=nullptr):Single_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;
};

#endif // SERIAL_H
