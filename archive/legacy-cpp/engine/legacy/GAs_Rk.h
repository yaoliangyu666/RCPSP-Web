#ifndef GAS_RK_H
#define GAS_RK_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include"Pop_Algorithm.h"
class GAs_Rk :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit GAs_Rk(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;
    void init_population();
    void first_evolution();
    void decode_first(Initialize *init,const QVector<QVector<int>>&constration);
    void evolution();
    void decode(Initialize *init,const QVector<QVector<int>>&constration);
private:
    int pop_size = 40;
    double mutation_pro = 0.05;
    int iteration_num = 25;
    double population_code[1000][500];
    int population_decode[1000][501];
    int max_duration = 0;
    int rank_all[500];
    int resourcep[1000][10];  //初始化时间资源二维数组
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};




#endif // GAS_RK_H
