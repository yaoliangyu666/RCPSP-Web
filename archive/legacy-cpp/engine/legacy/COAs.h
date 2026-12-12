#ifndef COAS_H
#define COAS_H

#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include<map>
#include<random>
#include<unordered_set>
#include"Pop_Algorithm.h"
class COAs :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit COAs(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;

    void init_populaiton(Initialize *init);
    void convert_code(const QVector<QVector<int>>&constration,int begin, int end);
    void SGS(Initialize *init,const QVector<QVector<int>>&constration,int begin,int end);
    void convert_itos(int start, int end);
    void convert_stoi(int start, int end);
    double generate_normal(double mean, double stddev);
    double generate_cauchy(double x, double gamma);
    void local_search(Initialize *init,const QVector<QVector<int>>&constration,int start_index ,int end_index);
    void algorithm1();
    void algorithm2();
    void iteration(Initialize *init,const QVector<QVector<int>>&constration,int all_total);



private:

    int pop_size =20;
    int resourcep[1000][10];  //初始化时间资源二维数组
    //种群大小设置为10
    int population_code[1000][500];
    double population_scode[1000][500];
    int population_decode[1000][500];
    int max_duration = 0;
    int rank_all[1000];
    bool visit1[1000];
    bool visit2[1000];
    double prob_GA1 = 0.5;
    double prob_ED1 = 0.5;
    int current_iteration = 0;
    int iteration_num = 1000;
    int last_span=INT_MAX;
    int start[1000];


};



#endif // COAS_H
