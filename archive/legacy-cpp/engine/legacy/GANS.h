#ifndef GANS_H
#define GANS_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<random>
#include<unordered_map>
#include"Pop_Algorithm.h"

class Bound
{
public:
    int EST=0;
    int LFT=0;
};
class Block
{
public:
    int location=0; //需要生成块儿的基因位置
    int index=0;    //生成块儿基因的索引
    bool   visit[500] = {0};
    int start[501] = {0};
    int decode[501] = { 0 };
    std::unordered_map<int, Bound>m;
    std::vector<int>v;
    int block_resource[1000][10];
    bool Direction=false;
};



class GANS :  public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit GANS(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;



    void init_population(Initialize *init,const QVector<QVector<int>>&constration);
    unsigned int choose_function_father();
    unsigned int choose_function_mother();
    unsigned int  choose_next_pop(int lb);
    void caculate_set(Initialize *init,Block&B);
    void generate_sub_list(const QVector<QVector<int>>&constration,QVector<int>&v,const bool visit[500]);
    void caculate_Bound(Initialize *init,const QVector<QVector<int>>&constration,Block&B);
    void generate_AL(const QVector<QVector<int>>&constration,Block& B, int AL[500]);
    int generate_child(Initialize *init,const QVector<QVector<int>>&constration,Block&fa,int generate_location);
    void cross(Initialize *init,const QVector<QVector<int>>&constration);
    void mutation();
    void choose();
    void evolution(Initialize *init,const QVector<QVector<int>>&constration);





private:

    int resourcep[1000][10];  //初始化时间资源二维数组
    unsigned int rank_all[1000];     //对基因进行排序的数组
    int max_duration = 0;
    const  int Np = 20;
    const  int Nt = 8;
    const  double  Pmut_one = 0.02;
    const  double  Pmut_two = 0.05;
    const int I = 10;
    int iteration = 0;    //迭代生成调度的数目
    const int pop_size = 40;
    int population_code[1000][504];



    int iteration_num = 5000;

    //int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};











#endif // GANS_H
