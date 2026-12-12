#ifndef SINGLE_ALGORITHM_H
#define SINGLE_ALGORITHM_H
#include<QDialog>
#include<QLineEdit>
#include<QLabel>
#include<QVBoxLayout>
#include"Initialize.h"

class Single_Algorithm :public QDialog
{
     Q_OBJECT
public:

    Single_Algorithm(QWidget*parent=nullptr):QDialog(parent){};
    virtual void run(Initialize *init)=0;
    virtual int get_bar_value()=0;
    virtual QString get_current_text()=0;
    virtual void set_parameters()=0;
    int resource[1000][500];
    int start[1000];
    int result=0;
    bool finish=false;
};

#endif // SINGLE_ALGORITHM_H
