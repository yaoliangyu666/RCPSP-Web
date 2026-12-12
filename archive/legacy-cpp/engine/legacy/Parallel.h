#ifndef PARALLEL_H
#define PARALLEL_H
#include<QVector>
#include<QDebug>
#include<QFormLayout>
#include<QLineEdit>
#include"Single_Algorithm.h"

class Parallel :public Single_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
   explicit  Parallel(QWidget*parent=nullptr):Single_Algorithm(parent){};
   virtual void run(Initialize *init) override;
   virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;
};

#endif // PARALLEL_H
