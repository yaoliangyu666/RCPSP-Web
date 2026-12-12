#ifndef GA_ADAPT_H
#define GA_ADAPT_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<queue>
#include"Pop_Algorithm.h"
class GA_Adapt :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit GA_Adapt(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;
    void caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration);
    void init_population(const QVector<QVector<int>>&constration);
    void first_evolution(const QVector<QVector<int>>&constration);
    void decode_first(Initialize *init,const QVector<QVector<int>>&constration);
    void evolution(const QVector<QVector<int>>&constration);
    void decode(Initialize *init,const QVector<QVector<int>>&constration);
private:
    int pop_size = 40;
    double mutation_pro = 0.05;
    int iteration_num = 25;
    int population_code[1000][501];
    int population_decode[1000][500];
    int max_duration = 0;
    int rank_all[500];
    int resourcep[1000][10];  //初始化时间资源二维数组
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[500];
    int LFT[500];
    int LST[500];
    int MIN_SPAN = INT_MAX;  //添加最小下界
};



#endif // GA_ADAPT_H
