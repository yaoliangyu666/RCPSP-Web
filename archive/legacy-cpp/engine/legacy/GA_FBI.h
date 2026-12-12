#ifndef GA_FBI_H
#define GA_FBI_H


#include<QVector>
#include<QFormLayout>
#include<QLineEdit>
#include<QDebug>
#include"Pop_Algorithm.h"
class GA_FBI :public Pop_Algorithm
{
    friend class WebBridge;
    Q_OBJECT
public:
    explicit GA_FBI(QWidget*parent=nullptr):Pop_Algorithm(parent){};
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;

    void initpopulation();
    void decode_pr(Initialize *init,const QVector<QVector<int>>&constration);
    void first_decode_delay(Initialize *init,const QVector<QVector<int>>&constration);
    void decode_delay(const int rank[]);
    void first_schedule_generation(Initialize *init,const QVector<QVector<int>>&constration);
    void schedule_generation(Initialize *init,const QVector<QVector<int>>&constration,const int rank[]);
    void evolution(std::vector<int>& v1, std::vector<int>& v2, int rank[]);





private:

    int start[1000];     //活动的开始时间
    std::vector<int> v1;  // 正在安排活动的数组
    std::vector<int> v2;  //决策集
    std::vector<int> priority_gene;  //优势基因
    std::vector<int> random_gene;    //随机基因
    int resourcep[1000][10] ;  //初始化时间资源二维数组
    int decode[600][122];
    double chromosome[600][244]; //染色体长度  优先级0-121  延迟时间122-243 对应0-121的活动
    double priority_delay[600][246];  //解码染色体长度  优先级0-121  延迟时间122-243 对应0-121的活动  244为活动的最大maxspan 245为修正maxspan
    int llp[122];
    int lcp;
    int maxduration = 0;
    int rank[600] = { 0 };
    int iteration_num = 10;

    int current_iteration=0;
    int last_span=INT_MAX;

};


#endif // GA_FBI_H
