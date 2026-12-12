#ifndef ASCE_H
#define ASCE_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<queue>
#include"Pop_Algorithm.h"
class ASCE :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit ASCE(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;

    void caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration);
    void init_population(Initialize *init,const QVector<QVector<int>>&constration);
    void decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward3(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void FBI_first(Initialize *init,const QVector<QVector<int>>&constration);
    void FBI(Initialize *init,const QVector<QVector<int>>&constration);
    void evolution(const QVector<QVector<int>>&constration,QVector<int>&v3,QVector<int>&v4, int rank[],int gen);


private:

    QVector<int> v1;  // 正在安排活动的数组
    QVector<int> v2;  //决策集
    int start[500];     //活动的开始时间
    int LFT[500];       //每个活动的LFT时间
    int resourcep[1000][10];  //初始化时间资源二维数组
    //种群大小 30 60 120 240 480  初步先设置为60
    QVector<int> prority_decode;
    QVector<int> random_decode;
    int pj[500] = {0};
    int max_duration = 0;
    int population_code[1000][500];
    int population_code_backward[1000][500];
    int population_decode[1000][500];
    int population_decode_backward[1000][500];
    int rank_all[1000];
    int pop_size = 60;
    int last_span=INT_MAX;
    int iteration_num = 50;
    int current_iteration = 0;

};



#endif // ASCE_H
