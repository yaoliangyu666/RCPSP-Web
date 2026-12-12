#ifndef POPULATION_H
#define POPULATION_H
const int N=122;
#include<QVector>
#include<QQueue>
#include<algorithm>
#include<QElapsedTimer>
#include<QFormLayout>
#include"Pop_Algorithm.h"
#include "absl/strings/str_format.h"
#include "ortools/base/logging.h"
#include "ortools/sat/cp_model.h"
#include "ortools/sat/cp_model.pb.h"
#include "ortools/sat/cp_model_solver.h"
#include"ortools/sat/cumulative.h"
#include"ortools/sat/sat_parameters.pb.h"

class Population :public Pop_Algorithm
{
    friend class WebBridge;
public:
    explicit Population(QWidget*parent=nullptr):Pop_Algorithm(parent){ };
    virtual void run(Initialize *init) override;
    virtual int get_bar_value() override;
    virtual QString get_current_text() override;
    virtual void set_parameters() override;



    void caculate_LFT(Initialize *init);
    void Init_population(Initialize *init);
    void Init_peak();
    void decode_forward(Initialize *init,int start_index, int end_index, int population_code[][N], int population_decode[][N+1], int resource_three[][1000][10]);
    void decode_backward(Initialize *init,int start_index, int end_index,int population_code[][N], int population_decode[][N+1], int resource_three[][1000][10]);
    void caculate_LST(Initialize *init,int UB);
    void peak_caculate(Initialize *init,int population_code[][N], int population_decode[][N + 1], QVector<QVector<QVector<int>>>& peak, int resource_three[][1000][10], int peak_array[][120]);
    void peak_cross(Initialize *init,int population_code[][N],int population_decode[][N+1],int father,int mother, QVector<QVector<QVector<int>>>& peak,int child_code[][N],int child_index,bool direction);
    void random_cross(Initialize *init,int population_code[][N],int father,int mother, int child_code[][N],int child_index);
    void  evolution(Initialize *init,int population_code[][N], int population_decode[][N + 1], QVector<QVector<QVector<int>>>& peak, int resource_three[][1000][10], bool  direction, int replace_code[][N], int replace_decode[][N + 1]);
    void update_index();
    void update_right(Initialize *init);
    void update_left(Initialize *init);

    int max_duration;
    int pop_size=50;
    int child_num=2;
    double mutation_pr=0.05;
    int mutation_num=3;
    int iteration_num=25;
    int start[N]={0};
    int solution[N]={0};
    int current_iteration=0;
    int last_span=INT_MAX;
    double search_time = 0;
    bool first_step = false;
    QElapsedTimer cur_time;

    int resource_lthree[100][1000][10];//初始化时间资源三位数组
    int resource_rthree[100][1000][10];//初始化时间资源三位数组
    QVector<QVector<QVector<int>>>peak_left;  //峰值数组
    QVector<QVector<QVector<int>>>peak_right;  //峰值数组
    int peak_left_value[100][120];
    int peak_right_value[100][120];
    int resourcep[1000][10];  //初始化时间资源二维数组

    int population_lcode[800][N];
    int population_rcode[800][N];
    int population_ldecode[800][N+1];
    int population_rdecode[800][N+1];
    int LFT[N];
    int LST[N];
    int EST[N];
    int best_left=0;
    int best_right=0;
    int last_arr[1000];
};





#endif // POPULATION_H
