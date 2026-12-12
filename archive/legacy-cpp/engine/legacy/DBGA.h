#ifndef DBGA_H
#define DBGA_H
#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<queue>
#include"Pop_Algorithm.h"
class DBGA :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit DBGA(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;


    void init_population();
    void first_evolution(const QVector<QVector<int>>&constration);
    void decode_first(Initialize *init,const QVector<QVector<int>>&constration);
    void evolution(const QVector<QVector<int>>&constration);
    void decode(Initialize *init,const QVector<QVector<int>>&constration);
    void connect_node(int start_node,int end_node,bool visited[],bool arrange[],std::queue<int>&que);



    void ldecode(Initialize *init,const QVector<QVector<int>>&constration,int population_code[][500], int population_decode[][500],int start_index,int end_index);
    void rdecode(Initialize *init,const QVector<QVector<int>>&constration,int population_code[][500], int population_decode[][500], int start_index, int end_index);
    void sub_ldecode(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index,bool flag[]);
    void sub_rdecode(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index,bool flag[]);
    void connect_node(const QVector<QVector<int>>&constration,int start_node,int end_node,bool visited[],bool arrange[],std::queue<int>&que);
    void left_SGS(Initialize *init,int population_code[][500],int population_decode[][500],int start_index,int end_index,bool flag[]);
    void right_SGS(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index, bool flag[]);
    void GA_iteration(Initialize *init,int start_index,int end_index,bool visited[]);
    int the_first_step(Initialize *init,const QVector<QVector<int>>&constration,double low_bound,double high_bound);
    void the_second_step(Initialize *init);
    void the_third_step(Initialize *init,const QVector<QVector<int>>&constration,int pt1,int start_index,int end_index);
private:
    int pop_size = 40;
    int iteration_num = 25;
    const int child_num = 2;

    int population_lcode[500][500];
    int population_rcode[500][500];
    int population_ldecode[500][500];
    int population_rdecode[500][500];


    //分解之后的全局变量
    int Sb[500];
    QVector<int> B1;
    QVector<int> core;
    QVector<int> B2;
    QVector<QVector<int>>sub_constration;
    int sub_duration[500];

    int max_duration = 0;
    int resourcep[1000][10];  //初始化时间资源二维数组
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};


#endif // DBGA_H
