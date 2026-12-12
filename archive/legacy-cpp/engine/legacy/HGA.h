#ifndef HGA_H
#define HGA_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<queue>
#include"Pop_Algorithm.h"
class HGA :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit HGA(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;



    void init_population(const QVector<QVector<int>>&constration);
    void caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration);
    void decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index,int end_index);
    void decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward3(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void decode_forward4(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index);
    void FBI_change1(Initialize *init,const QVector<QVector<int>>&constration);
    void FBI_change2(Initialize *init,const QVector<QVector<int>>&constration);
    void FBI_change3(Initialize *init,const QVector<QVector<int>>&constration);
    void FBI_change4(Initialize *init,const QVector<QVector<int>>&constration);
    void peak_caculate1(Initialize *init);
    void peak_caculate2(Initialize *init,int start_index,int end_index);
    void evolution_first(const QVector<QVector<int>>&constration);
    void evolution(const QVector<QVector<int>>&constration,int iteration,int generate_num,const int rand_index ,const int mution_start,const int mution_end);
    void the_two_phase(Initialize *init,const QVector<QVector<int>>&constration);


private:


    int resourcep[1000][10];  //初始化时间资源二维数组
    int pop_size = 50;
    int neighbor_size =30;
    int iteration_time_1 = 3;
    int iteration_time_2 = 3;
    double mutation_pro = 0.05;
    int resource_three[1000][1000][10];//初始化时间资源三位数组
    QVector<QVector<QVector<int>>>peak;  //峰值数组
    //种群大小选择50  父母交叉比例为1
    int population_code[1000][500];
    int population_code_backward[1000][500] ;
    int population_decode[1000][500];
    int population_decode_backward[1000][500];
    int max_duration = 0;
    int rank_all[1000];
    //下面两个数组创建初始种群需要 之后便用于更新最差上届对应的时间
    int LFT[500];
    int LST[500];
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};









#endif // HGA_H
