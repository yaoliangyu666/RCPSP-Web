#ifndef CACULATE_H
#define CACULATE_H
#include<QFile>
#include<QTextStream>
#include<QList>
#include<QVector>
#include<QDir>
#include<QMessageBox>
#include"Activity.h"
class Initialize
{
public:
    Initialize();
    void init_activity();
    void change_state(int num);
    void state_1();
    void state_2();
    void state_3(QString name);
    int get_state();
    void print();
    QVector<Activity*> work;
    ~Initialize();
private:
    int state=0;
};

#endif // CACULATE_H
