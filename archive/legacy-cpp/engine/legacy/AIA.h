#ifndef AIA_H
#define AIA_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include"Pop_Algorithm.h"
class AIA :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit AIA(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;


    void init_population(const QVector<QVector<int>>&constration);
    void decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void first_FBI(Initialize *init,const QVector<QVector<int>>&constration);
    int  add_population();
    void one_change(Initialize *init,const QVector<QVector<int>>&constration,int total);
    void two_change(Initialize *init,const QVector<QVector<int>>&constration,int total);
    void replace(int total);




private:

    int pop_size = 50;
    int iteration_num = 5000;
    int population_code[1000][500];
    int population_decode[1000][500];
    int population_code_backward[1000][500];
    int population_decode_backward[1000][500];
    int max_duration = 0;
    int rank_all[1000]; //初始化排序数组
    bool visit[1000] = { false };  //初始化访问数组
    int resourcep[1000][10];  //初始化时间资源二维数组
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};





#endif // AIA_H
