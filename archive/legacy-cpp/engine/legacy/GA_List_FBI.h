#ifndef GA_LIST_FBI_H
#define GA_LIST_FBI_H
#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include"Pop_Algorithm.h"



class GA_List_FBI :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit GA_List_FBI(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;
    void init_population(const QVector<QVector<int>>&constration);
    void first_evolution(const QVector<QVector<int>>&constration);
    void decode_first(Initialize *init,const QVector<QVector<int>>&constration);
    void evolution(const QVector<QVector<int>>&constration);
    void decode(Initialize *init,const QVector<QVector<int>>&constration);
    void decode_forward1(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration);
    void decode_backward(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration);
    void decode_forward2(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration);
    void decode_forward3(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration);
    void FBI_first(Initialize *init,const QVector<QVector<int>>&constration);
    void FBI(Initialize *init,const QVector<QVector<int>>&constration);

private:
    int pop_size = 40;
    double mutation_pro = 0.05;
    int iteration_num = 25;
    int population_code[1000][500];
    int population_decode[1000][500];
    int population_code_backward[1000][500];
    int population_decode_backward[1000][500];
    int max_duration = 0;
    int rank_all[500];
    int resourcep[1000][10];  //初始化时间资源二维数组
    int current_iteration=0;
    int last_span=INT_MAX;
    int start[1000];
};



#endif // GA_LIST_FBI_H
