#include "Population.h"


int Population::get_bar_value()
{
    if (this->search_time)
    {
        if (!this->first_step)
        {
            return 50 * (current_iteration) / iteration_num;
        }
        else 
        {
            if (!this->finish)
            {
                return 50+(std::min(50 * (static_cast<double>(cur_time.elapsed()) / 1000) / this->search_time, static_cast<double>(49)));
            }
            else
            {
                return 100;
            }
        }
    }
    else 
    {
        return 100 * (current_iteration) / iteration_num;
    }
    
}



void Population::set_parameters()
{
    setWindowTitle("设置参数");
    //显示当前的默认参数 或者是之前设置的参数
    QFormLayout*layout=new QFormLayout(this);
    QLineEdit*pop=new QLineEdit(this);
    pop->setText(QString::number(pop_size));
    QLabel*text1=new QLabel("种群");
    text1->setAlignment(Qt::AlignCenter);
    text1->setMinimumWidth(200);
    layout->addRow(text1,pop);

    QLineEdit*ite_num=new QLineEdit(this);
    ite_num->setText(QString::number(iteration_num));
    QLabel*text2=new QLabel("迭代次数");
    text2->setAlignment(Qt::AlignCenter);
    text2->setMinimumWidth(200);
    layout->addRow(text2,ite_num);

    QLineEdit*muta_pro=new QLineEdit(this);
    muta_pro->setText(QString::number(mutation_pr));
    QLabel*text3=new QLabel("突变概率");
    text3->setAlignment(Qt::AlignCenter);
    text3->setMinimumWidth(200);
    layout->addRow(text3,muta_pro);


    QLineEdit*ite_time=new QLineEdit(this);
    ite_time->setText(QString::number(mutation_num));
    QLabel*text4=new QLabel("突变次数");
    text4->setAlignment(Qt::AlignCenter);
    text4->setMinimumWidth(200);
    layout->addRow(text4,ite_time);


    QLineEdit*child_n=new QLineEdit(this);
    child_n->setText(QString::number(child_num));
    QLabel*text5=new QLabel("孩子个数");
    text5->setAlignment(Qt::AlignCenter);
    text5->setMinimumWidth(200);
    layout->addRow(text5,child_n);

    QLineEdit* search_t = new QLineEdit(this);
    search_t->setText(QString::number(search_time));
    QLabel* text6 = new QLabel("精确搜索时间");
    text6->setAlignment(Qt::AlignCenter);
    text6->setMinimumWidth(200);
    layout->addRow(text6, search_t);


    //设置主布局
    this->setLayout(layout);

    //设置大小
    this->setMinimumWidth(500);

    //去掉对话框的右边问号按钮
    Qt::WindowFlags flags=this->windowFlags();
    flags &=~Qt::WindowContextHelpButtonHint;
    this->setWindowFlags(flags);
    this->exec();

    //从编辑框中获取数值
    pop_size=pop->text().toInt();
    iteration_num=ite_num->text().toInt();
    mutation_pr=muta_pro->text().toDouble();
    child_num=child_n->text().toInt();
    mutation_num=ite_time->text().toInt();
    search_time = search_t->text().toDouble();
}





QString Population::get_current_text()
{
    //如果当前代码正在运行 且更新了最佳值 返回当前的文本信息
    QString text;
    if(last_span>this->result)
    {
        text="Length : "+QString::number(this->result)+"\nstart:";
        text+="[ ";
        for(int i=0;i<Activity::num-1;++i)
        {
            text+=QString::number(this->result_arr[i])+" ,";
        }
        text+=QString::number(this->result_arr[Activity::num-1])+" ]";
        last_span=result;
    }
    return text;
}

namespace operations_research {
    namespace sat {

        int Minimal_maxspan(Initialize* init,QVector<QVector<int>>&peak, int UB, double time,int EST[],int LST[],int result[])
        {
            QVector<QVector<int>>constration;
            for (int i = 0; i < Activity::num; ++i)
            {
                constration.push_back(init->work[i]->pre);
            }
            QVector<int>act_order;

            // Creates the model.   
            CpModelBuilder cp_model;
            SatParameters parameters;
            parameters.set_max_time_in_seconds(time);
            parameters.set_preferred_variable_order(SatParameters_VariableOrder_IN_ORDER);
            //做所有活动的时间间隔变量
            std::vector<IntervalVar> all_activities;
            all_activities.reserve(Activity::num);


            //设置虚拟节点的约束
            IntVar start1 = cp_model.NewIntVar({ 0,UB });
            int64_t d1 = init->work[0]->duration;
            IntervalVar result1 = cp_model.NewIntervalVar(start1, d1, start1 + d1);
            all_activities.push_back(result1);
            act_order.push_back(0);
            //定义一个收集非峰值变量的visit数组
            bool visited[N] = { false };
            //先设置峰值优先的变量
            for (int i = 0; i < peak.size(); ++i)
            {
                for (int k = 0; k < peak[i].size(); ++k)
                {
                    int peak_act = peak[i][k] - 1;
                    IntVar start = cp_model.NewIntVar({ EST[peak_act],LST[peak_act] });
                    int64_t d = init->work[peak_act]->duration;
                    IntervalVar result = cp_model.NewIntervalVar(start, d, start + d);
                    all_activities[peak_act] = result;
                    visited[peak_act] = true;
                    act_order.push_back(peak_act);
                }
            }
            //剩下的非峰值的变量再进行设置使得先设置的变量可以先进行搜寻
            /* max_act = population_decode[rank_all[index]][N];
             interval = max_act/2;*/
            for (int i = 1; i < Activity::num; i++)  //对于每一个活动设置一个变量
            {
                if (!visited[i])
                {
                    IntVar start = cp_model.NewIntVar({ EST[i],LST[i] });
                    int64_t d = init->work[i]->duration;
                    IntervalVar result = cp_model.NewIntervalVar(start, d, start + d);
                    all_activities[i] = result;
                    act_order.push_back(i);
                }

            }
            //添加约束的部分

            // 添加前驱约束  每个活动的开始时间不能小于它前驱的结束时间
            for (int i = 0; i < Activity::num; i++)
            {
                for (auto at : constration[i])
                {
                    cp_model.AddGreaterOrEqual(all_activities[i].StartExpr(), all_activities[at - 1].EndExpr());
                }
            }

            //添加资源约束 使得每个时间点发生的活动资源数相加小于对应的种类的数量

            LinearExpr capacity1(Activity::resource[0]);
            LinearExpr capacity2(Activity::resource[1]);
            LinearExpr capacity3(Activity::resource[2]);
            LinearExpr capacity4(Activity::resource[3]);

            CumulativeConstraint con1 = cp_model.AddCumulative(capacity1);
            CumulativeConstraint con2 = cp_model.AddCumulative(capacity2);
            CumulativeConstraint con3 = cp_model.AddCumulative(capacity3);
            CumulativeConstraint con4 = cp_model.AddCumulative(capacity4);

            for (int i = 0; i < Activity::num; i++)
            {
                con1.AddDemand(all_activities[i], init->work[i]->spend[0]);
                con2.AddDemand(all_activities[i], init->work[i]->spend[1]);
                con3.AddDemand(all_activities[i], init->work[i]->spend[2]);
                con4.AddDemand(all_activities[i], init->work[i]->spend[3]);
            }


            // Makespan objective

            cp_model.Minimize(all_activities[0].EndExpr());

            const CpSolverResponse response = SolveWithParameters(cp_model.Build(), parameters);

            if (response.status() == CpSolverStatus::OPTIMAL ||
                response.status() == CpSolverStatus::FEASIBLE) {
                //std::cout << "Solution:" << std::endl;

                //对结果进行替换
                result[0]= response.solution().at(0);
                result[N] = response.solution().at(0);
                for (int i = 2; i < response.solution().size(); ++i)
                {
                    result[act_order[i - 1]] = response.solution().at(i);
                }

                return response.objective_value();

            }
            else {
                return UB;
            }
        }


    }  // namespace sat
}  // namespace operations_research



void Population::run(Initialize *init)
{
    //进行运行
    this->first_step = false;
    this->finish = false;
    caculate_LFT(init);
    //先初始化左种群
    Init_population(init);
    Init_peak();
    decode_forward(init,0, pop_size, population_lcode, population_ldecode, resource_lthree);

    //之后进行遗传算法的迭代过程
    bool direction = false;
    for(;current_iteration<iteration_num;++current_iteration)
    {
        update_right(init);
        update_left(init);
        update_index();
        if(this->result>std::min(population_ldecode[best_left][N], population_rdecode[best_right][N]))
        {
            this->result=std::min(population_ldecode[best_left][N], population_rdecode[best_right][N]);
                bool flag = population_ldecode[best_left][N] <= population_rdecode[best_right][N] ? true : false;
                direction = flag;
            for(int i=0;i<Activity::num;++i)
            {
                if(flag)
                {
                    this->result_arr[i]=population_ldecode[best_left][i];
                }
                else
                {
                    this->result_arr[i]=population_rdecode[best_right][i];
                }

            }
        }
    }
    this->first_step = true;
    //调用or-tools
   
    if (this->search_time)
    {
        this->caculate_LST(init, this->result);
        QVector<QVector<int>>peak;
        if (direction)
        {
            peak = peak_left[best_left];
        }
        else
        {
            peak = peak_right[best_right];
        }
        cur_time.start();
        this->result = operations_research::sat::Minimal_maxspan(init, peak, this->result, this->search_time, EST, LST, this->result_arr);
    }
   
    //设置结果值
    finish=true;
}



 void Population::caculate_LFT(Initialize *init)
 {
     for (int i = 0; i <Activity::num; i++)
     {
         max_duration +=init->work[i]->duration;
     }
     for (int i = 0; i < pop_size; i++)
     {
         population_rdecode[i][N] = INT_MAX;
     }

     QVector<QVector<int>> copy_constration;//复制一下各资源的约束关系
     for(int i=0;i<Activity::num;++i)
     {
         copy_constration.push_back(init->work[i]->pre);
     }

     //无资源约束生成关键路径
     QVector<int> v1;
     int flag = 0;
     while (flag <Activity::num)
     {
         //清除容器v1
         v1.clear();
         //先找到已经没有前驱的活动
         for (int i = 0; i <Activity::num; i++)
         {
             if (copy_constration[i].size() == 0)
             {
                 v1.push_back(i + 1);
                 flag++;
                 copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
             }
         }
         //确定容器v1中的活动时间
         for (auto it : v1)
         {
             if (init->work[it - 1]->pre.size() == 0)
             {
                 start[it - 1] = 0;
             }
             else
             {
                 int result = 0;
                 for (auto at : init->work[it - 1]->pre)
                 {
                     result = std::max(result, (start[at - 1] + init->work[at - 1]->duration));
                 }
                 start[it - 1] = result;
             }
         }
         //把v1中的活动在copy_constration中清除掉
         for (auto it : v1)
         {
             for (int i = 0; i <Activity::num; i++)
             {
                 for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
                 {
                     if (*at == it)
                     {
                         at = copy_constration[i].erase(at);
                     }
                     else
                     {
                         at++;
                     }
                 }
             }
         }

     }

     for (int i = 0; i <Activity::num; ++i)
     {
         EST[i] = start[i];
     }



     QVector<QVector<int>>back; //每个活动对应的后继活动

     for (int i = 0; i < Activity::num; ++i)
     {
         QVector<int>v; //装对于i活动的后继元素
         for (int j = 0; j <Activity::num; ++j)
         {
             for (auto it :init->work[j]->pre)
             {
                 if (i + 1 == it)
                 {
                     v.push_back(j + 1);
                     break;
                 }
             }
         }
         back.push_back(v);
     }


     //开始计算每个活动的LFT和LST
     QVector<QVector<int>> copy_back(back);  //复制一下各资源的约束关系
     QVector<int> v;
     v.clear();
     int digit = 0;
     while (digit < Activity::num)
     {
         //先找到已经没有后继的活动
         for (int i = 0; i < Activity::num; i++)
         {
             if (copy_back[i].size() == 0)
             {
                 v1.push_back(i + 1);
                 copy_back[i].push_back(-1); //安排过的活动之后不再安排 加入-1
             }
         }


         //v1中的活动就是待安排的活动
         int flag2 = 0;
         //记录被选择的活动
         LFT[v1[0]-1] =start[0];
         for (auto it : back[v1[0] - 1])
         {
             LFT[v1[0] - 1] = std::min(LFT[v1[0] - 1], LST[it - 1]);
         }
         LST[v1[0] - 1] = LFT[v1[0] - 1] - init->work[v1[0] - 1]->duration;
         digit++;
         flag2 = v1[0];


         //把被选择中的活动flag2在copy_back中清除掉
         for (int i = 0; i < Activity::num; i++)
         {
             for (auto at = copy_back[i].begin(); at != copy_back[i].end();)
             {
                 if (*at == flag2)
                 {
                     at = copy_back[i].erase(at);
                 }
                 else
                 {
                     at++;
                 }
             }
         }
         //把被选择的活动flag2在v1中清除掉
         for (auto it = v1.begin(); it != v1.end();)
         {
             if (flag2 == *it)
             {
                 it = v1.erase(it);
                 break;
             }
             else
             {
                 it++;
             }
         }
     }


 }


void Population::Init_population(Initialize *init)
{
      //创建种群  两种方法 LFT 和 LST 各0.5概率
      for (int k = 0; k < pop_size; k++)
      {
          //采用基于后悔有偏LFT的方法创建种群 并且固定a=1
             //无资源约束生成基因
          QVector<QVector<int>>constration;
          for(int i=0;i<Activity::num;++i)
          {
              constration.push_back(init->work[i]->pre);
          }

          QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
          QVector<int> v1;
          v1.clear();
          int digit = 0;
          while (digit < Activity::num)
          {
              //先找到已经没有前驱的活动
              for (int i = 0; i <Activity::num; i++)
              {
                  if (copy_constration[i].size() == 0)
                  {
                      v1.push_back(i + 1);
                      copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
                  }
              }
              //v1中的活动就是待安排的活动

              //基于后悔有偏差选择概率
              int number = static_cast<int> (v1.size());
              int flag2 = 0; //记录被选择的活动
              if (number == 1)
              {
                  population_lcode[k][digit++] = v1[0];
                  flag2 = v1[0];
              }
              else
              {
                  int array[100] = { 0 };
                  //记录各活动的LFT的最大值
                  int max_num = 0;
                  for (auto a : v1)
                  {
                      max_num = std::max(max_num, LFT[a - 1]);
                  }
                  //计算数组元素和数组的总和
                  int sum_num = 0;
                  for (int i = 0; i < number; i++)
                  {
                      array[i] = max_num - LFT[v1[i] - 1] + 1;
                      sum_num += array[i];
                  }
                  //生成随机数来决定选取哪一个活动
                  int pro_n = rand() % sum_num;
                  if (pro_n < array[0])
                  {
                      population_lcode[k][digit++] = v1[0];
                      flag2 = v1[0];
                  }
                  else
                  {
                      for (int i = 1; i < number; i++)
                      {
                          array[i] += array[i - 1];
                          if (pro_n < array[i])
                          {
                              population_lcode[k][digit++] = v1[i];
                              flag2 = v1[i];
                              break;
                          }
                      }
                  }
              }


              //把被选择中的活动flag2在copy_constration中清除掉
              for (int i = 0; i <Activity::num; i++)
              {
                  for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
                  {
                      if (*at == flag2)
                      {
                          at = copy_constration[i].erase(at);
                      }
                      else
                      {
                          at++;
                      }
                  }
              }
              //把被选择的活动flag2在v1中清除掉
              for (auto it = v1.begin(); it != v1.end();)
              {
                  if (flag2 == *it)
                  {
                      it = v1.erase(it);
                      break;
                  }
                  else
                  {
                      it++;
                  }
              }
          }
      }
}


void Population::Init_peak()
{
    //对peak进行初始化
    QVector<QVector<int>>v;
    v.clear();
    for (int i = 0; i < pop_size; i++)
    {
        peak_left.push_back(v);
        peak_right.push_back(v);
    }
}



 void Population::decode_forward(Initialize *init,int start_index, int end_index, int population_code[][N], int population_decode[][N+1], int resource_three[][1000][10])
 {
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }
     //根据解码基因对种群进行串行解码调度
     for (int k = start_index; k < end_index; k++)
     {
         //活动的顺序有了，只考虑资源约束
         //先初始化资源数组
         for (int j = 0; j <Activity::rtype; j++)
         {
             for (int t = 0; t < max_duration; t++)
             {
                 resource_three[k][t][j] = Activity::resource[j];
             }
         }
         int max_span = 0;  //记录最大周期

         for (int m = 0; m <Activity::num; m++)
         {
             int max_start = 0;
             int act = population_code[k][m] - 1;
             for (auto it : constration[act])
             {
                 max_start = std::max(max_start, start[it - 1] + init->work[it - 1]->duration);
             }

             int delay = 0;
         Flag1:	for (int j = 0; j <Activity::rtype; j++)
         {
             if (init->work[act]->spend[j])
             {
                 for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                 {
                     if (resource_three[k][i][j] <init->work[act]->spend[j])
                     {
                         delay = i - max_start + 1;
                         goto Flag1;
                     }
                 }
             }
         }
         max_start += delay;  //最早开始时间
         population_decode[k][act] = max_start;
         start[act] = max_start;
         max_span = std::max(max_span, max_start);
         //减去消耗的资源
         for (int j = 0; j <Activity::rtype; j++)
         {
             if (init->work[act]->spend[j])
             {
                 for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                 {
                     resource_three[k][i][j] -= init->work[act]->spend[j];
                 }
             }

         }
         }
         population_decode[k][N] = max_span;

     }

     for (int k = start_index; k < end_index; ++k)
     {
         int back_code[N] = { 0 };
         int number = Activity::num - 1;
         //向右调度的顺序进行计算
         QVector<int>v;   //可以进行决策的集合
         bool visit[N] = { false };

         while (number >= 0)
         {
             bool mark[N] = { false };
             for (int i = 0; i <Activity::num; ++i)
             {
                 mark[i] = visit[i];
             }


             v.clear();
             //先扫描所有未安排的活动，没有后继的活动放入到集合中
             for (int i = 0; i < Activity::num; ++i)
             {
                 if (!visit[i]) //没有放入决策集的活动
                 {
                     for (auto it : constration[i])
                     {
                         mark[it - 1] = true;
                     }

                 }
             }

             //再扫描mark数组，找到当前可以进行安排的活动加入到v中
             for (int i = Activity::num - 1; i >= 0; --i)
             {
                 if (!mark[i])  v.push_back(i + 1);
             }


             //找到v中优先级最高的活动 也就是完成时间最大的活动
             int max_value = population_decode[k][v[0] - 1] + init->work[v[0] - 1]->duration;
             int index = v[0];
             for (auto it : v)
             {
                 if ((population_decode[k][it - 1] + init->work[it - 1]->duration) > max_value)
                 {
                     index = it;
                     max_value = population_decode[k][it - 1] + init->work[it - 1]->duration;
                 }
             }

             //把最终找到的活动index加入到back_code数组中
             back_code[number--] = index;
             visit[index - 1] = true;
         }
         for (int i = 0; i < Activity::num; ++i)
         {
             population_code[k][i] = back_code[i];
         }
     }
 }




 void Population::decode_backward(Initialize *init,int start_index, int end_index,int population_code[][N], int population_decode[][N+1], int resource_three[][1000][10])
 {
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }
     //根据解码基因对种群进行串行解码调度
     for (int k = start_index; k < end_index; k++)
     {

         //活动的顺序有了，只考虑资源约束
         //先初始化资源数组
         for (int j = 0; j < Activity::rtype; j++)
         {
             for (int t = 0; t <= max_duration; t++)
             {
                 resourcep[t][j] = Activity::resource[j];
             }
         }

         for (int m = Activity::num - 1; m >= 0; m--)
         {
             int max_start = max_duration; //最大为活动的最大周期
             int act = population_code[k][m] - 1;
             QVector<int>back;  //存储act活动的后继
             for (int i = 0; i <Activity::num; i++)
             {
                 for (auto it = constration[i].begin(); it != constration[i].end(); it++)
                 {
                     if ((*it - 1) == act)
                     {
                         back.push_back(i + 1);
                     }
                 }
             }

             for (auto it : back)
             {
                 max_start = std::min(max_start, start[it - 1] - init->work[act]->duration);
             }

             int delay = 0;
         Flag1:
             for (int j = 0; j < Activity::rtype; j++)
             {
                 if (init->work[act]->spend[j])
                 {
                     for (int i = (max_start - delay); i < max_start + init->work[act]->duration- delay; i++)
                     {
                         if (resourcep[i][j] <init->work[act]->spend[j])
                         {
                             delay += (max_start +init->work[act]->duration- delay - i);
                             goto Flag1;
                         }
                     }
                 }
             }
             max_start -= delay;  //最早开始时间
             population_decode[k][act] = max_start;
             start[act] = max_start;

             //减去消耗的资源
             for (int j = 0; j < Activity::rtype; j++)
             {
                 if (init->work[act]->spend[j])
                 {
                     for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                     {
                         resourcep[i][j] -=init->work[act]->spend[j];
                     }
                 }
             }
         }

         //把解码的活动的开始时间进行移动
         int interval = start[Activity::num - 1];
         for (int i = 0; i < Activity::num; ++i)
         {
             population_decode[k][i] -= interval;
         }
         population_decode[k][N] = population_decode[k][0];

         //把对应的资源数组进行更新
         for (int j = 0; j < Activity::rtype; j++)
         {
             for (int t = 0; t <= population_decode[k][N]; t++)
             {
                 resource_three[k][t][j] = resourcep[t + interval][j];
             }
         }
     }


     //将基因根据解码的开始时间解码成可以正向调度的AL
     for (int k = start_index; k < end_index; ++k)
     {
         //无资源约束生成基因
         QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
         QVector<int> v1;
         v1.clear();
         int digit = 0;
         while (digit < Activity::num)
         {
             //先找到已经没有前驱的活动
             for (int i = 0; i < Activity::num; i++)
             {
                 if (copy_constration[i].size() == 0)
                 {
                     v1.push_back(i + 1);
                     copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
                 }
             }
             //v1中的活动就是待安排的活动

             int number = static_cast<int> (v1.size());
             int flag2 = 0; //记录被选择的活动
             if (number == 1)
             {
                 population_code[k][digit++] = v1[0];
                 flag2 = v1[0];
             }
             else
             {
                 //选择开始时间最小的活动
                 int index = v1[0];
                 int min_value = population_decode[k][v1[0] - 1];
                 for (auto it : v1)
                 {
                     if (min_value > population_decode[k][it - 1])
                     {
                         index = it;
                         min_value = population_decode[k][it - 1];
                     }
                 }
                 population_code[k][digit++] = index;
                 flag2 = index;
             }
             //把被选择中的活动flag2在copy_constration中清除掉
             for (int i = 0; i < Activity::num; i++)
             {
                 for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
                 {
                     if (*at == flag2)
                     {
                         at = copy_constration[i].erase(at);
                     }
                     else
                     {
                         at++;
                     }
                 }
             }
             //把被选择的活动flag2在v1中清除掉
             for (auto it = v1.begin(); it != v1.end();)
             {
                 if (flag2 == *it)
                 {
                     it = v1.erase(it);
                     break;
                 }
                 else
                 {
                     it++;
                 }
             }
         }
     }
 }


 void Population::caculate_LST(Initialize *init,int UB)
 {
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }

     QVector<QVector<int>>back; //每个活动对应的后继活动

     for (int i = 0; i < Activity::num; ++i)
     {
         QVector<int>v; //装对于i活动的后继元素
         for (int j = 0; j < Activity::num; ++j)
         {
             for (auto it : constration[j])
             {
                 if (i + 1 == it)
                 {
                     v.push_back(j + 1);
                     break;
                 }
             }
         }
         back.push_back(v);
     }


     //开始计算每个活动的LFT和LST
     QVector<QVector<int>> copy_back(back);  //复制一下各资源的约束关系
     QVector<int> v1;
     v1.clear();
     int digit = 0;
     while (digit < Activity::num)
     {
         //先找到已经没有后继的活动
         for (int i = 0; i < Activity::num; i++)
         {
             if (copy_back[i].size() == 0)
             {
                 v1.push_back(i + 1);
                 copy_back[i].push_back(-1); //安排过的活动之后不再安排 加入-1
             }
         }


         //v1中的活动就是待安排的活动
         int flag2 = 0;
         //记录被选择的活动
         LFT[v1[0]-1] = UB;
         for (auto it : back[v1[0] - 1])
         {
             LFT[v1[0] - 1] = std::min(LFT[v1[0] - 1], LST[it - 1]);
         }
         LST[v1[0] - 1] = LFT[v1[0] - 1] - init->work[v1[0] - 1]->duration;
         digit++;
         flag2 = v1[0];


         //把被选择中的活动flag2在copy_back中清除掉
         for (int i = 0; i < Activity::num; i++)
         {
             for (auto at = copy_back[i].begin(); at != copy_back[i].end();)
             {
                 if (*at == flag2)
                 {
                     at = copy_back[i].erase(at);
                 }
                 else
                 {
                     at++;
                 }
             }
         }
         //把被选择的活动flag2在v1中清除掉
         for (auto it = v1.begin(); it != v1.end();)
         {
             if (flag2 == *it)
             {
                 it = v1.erase(it);
                 break;
             }
             else
             {
                 it++;
             }
         }
     }
 }


 void Population::peak_caculate(Initialize *init,int population_code[][N], int population_decode[][N + 1], QVector<QVector<QVector<int>>>& peak, int resource_three[][1000][10], int peak_array[][120])
 {
     //先按照峰的阈值判断是否为峰,并将判断为峰的基因片段存储起来
     //阈值的左区间为0.75  右区间为0.9
     double peak_judge = static_cast<float>(rand() % 15) / 100+0.75;
     //然后判断单位时间里面的峰值是否满足阈值标准
     for (int k = 0; k < pop_size; k++)
     {
         bool flag = false; //用于判断是否时间点连续的峰值活动
         QVector<QVector<int>>v1;//记录k基因的二维峰
         QVector<int>v2;       //记录单个峰的基因片段
         for (int t = 0; t < population_decode[k][N]; t++)
         {
             //对于每一个时间点，计算资源占有率是否超过了阈值
             double sum_resource = 0;
             double peak_value = 0;
             for (int j = 0; j < Activity::rtype; j++)
             {
                 sum_resource += (static_cast<double>(resource_three[k][t][j]) / Activity::resource[j] / Activity::rtype);
             }
             if ((1 - sum_resource) > peak_judge && flag == true)
             {
                 peak_value = std::max(1 - sum_resource, peak_value);
                 //先检测出在这个时间点发生的活动
                 for (int i = 1; i < Activity::num - 1; i++)
                 {
                     if (population_decode[k][population_code[k][i] - 1] <= t && t < population_decode[k][population_code[k][i] - 1] + init->work[population_code[k][i] - 1]->duration)
                     {
                         auto loc = std::find(v2.begin(), v2.end(), population_code[k][i]);
                         bool judge = true;
                         for (int m = 0; m < v1.size(); m++)
                         {
                             auto judge_num = std::find(v1[m].begin(), v1[m].end(), population_code[k][i]);
                             if (judge_num != v1[m].end())
                             {
                                 judge = false;
                             }
                         }
                         if (loc == v2.end() && judge)
                         {
                             v2.push_back(population_code[k][i]);
                         }
                     }
                 }
             }
             else if ((1 - sum_resource) > peak_judge && flag == false)
             {
                 flag = true;
                 peak_value = (1 - sum_resource);
                 //先检测出在这个时间点发生的活动
                 for (int i = 1; i < Activity::num - 1; i++)
                 {
                     if (population_decode[k][population_code[k][i] - 1] <= t && t < population_decode[k][population_code[k][i] - 1] + init->work[population_code[k][i] - 1]->duration)
                     {
                         bool judge = true;
                         for (int m = 0; m < v1.size(); m++)
                         {
                             auto judge_num = std::find(v1[m].begin(), v1[m].end(), population_code[k][i]);
                             if (judge_num != v1[m].end())
                             {
                                 judge = false;
                             }
                         }
                         if (judge)
                         {
                             v2.push_back(population_code[k][i]);
                         }
                     }
                 }
             }
             else if ((1 - sum_resource) < peak_judge && flag == true)
             {
                 flag = false;
                 //把v2放进去之前 看一看新的v2和前一个v2是否存在重复 如果有重复且后面的占用比较大的话那就放进去  否则不放进去
                 bool is_overlap = false;
                 if (v1.size())
                 {
                     for (auto it : v1[v1.size() - 1])
                     {
                         for (int i = 0; i < v2.size(); ++i)
                         {
                             if (it == v2[i]) is_overlap = true;
                         }
                     }

                 }
                 if (is_overlap && (peak_array[k][v1.size() - 1] < peak_value))
                 {
                     v1[v1.size() - 1] = v2;
                 }
                 else
                 {
                     v1.push_back(v2);
                 }
                 v2.clear();
                 peak_array[k][v1.size() - 1] = peak_value;

             }
             else
             {
                 continue;
             }
             if (v2.size() != 0 && t == population_decode[k][N] - 1)
             {
                 //把v2放进去之前 看一看新的v2和前一个v2是否存在重复 如果有重复且后面的占用比较大的话那就放进去  否则不放进去
                 bool is_overlap = false;
                 if (v1.size())
                 {
                     for (auto it : v1[v1.size() - 1])
                     {
                         for (int i = 0; i < v2.size(); ++i)
                         {
                             if (it == v2[i]) is_overlap = true;
                         }
                     }

                 }
                 if (is_overlap && (peak_array[k][v1.size() - 1] < peak_value))
                 {
                     v1[v1.size() - 1] = v2;
                 }
                 else
                 {
                     v1.push_back(v2);
                 }
                 peak_array[k][v1.size() - 1] = peak_value;
             }
         }
         peak[k] = v1; //把v1加入到peak中
     }
 }



 void Population::peak_cross(Initialize *init,int population_code[][N],int population_decode[][N+1],int father,int mother, QVector<QVector<QVector<int>>>& peak,int child_code[][N],int child_index,bool direction)
 {
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }
     //进行峰值交叉操作
     //生成孩子的基因的操作
     if (peak[father].size() != 0 || peak[mother].size() != 0)
     {


         //无资源约束生成基因
         QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
         QVector<int> v1;
         v1.clear();
         int start_index = 0;  //每个峰值开始对应的后代下标
         //int peak_index = 0;    //第index对应的的峰值
         //int peak_num = 0;
         int peak_father_loc = 0;
         int peak_mother_loc = 0;
         int choose_gene = father;
         int peak_index = -1;
         while (start_index <Activity::num)
         {
             //先找到已经没有前驱的活动
             for (int i = 0; i < Activity::num; i++)
             {
                 if (copy_constration[i].size() == 0)
                 {
                     v1.push_back(i + 1);
                     copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
                 }
             }

             //寻找两个人峰值的最好片段对应的最大索引
             if (start_index > peak_index)
             {
                 //先要更新两个基因的峰值索引
                 bool visit[N] = { false };
                 for (int i = 0; i < start_index; ++i)
                 {
                     visit[child_code[child_index][i] - 1] = true;
                 }

                 //更新父亲的峰值索引
                 if (peak_father_loc < peak[father].size())
                 {
                     bool is_complete = false;
                     while (!is_complete)
                     {
                         is_complete = true;
                         for (auto it : peak[father][peak_father_loc])
                         {
                             if (visit[it - 1])
                             {
                                 if ((peak_father_loc + 1) == peak[father].size())
                                 {
                                     peak_father_loc++;
                                     break;
                                 }
                                 else
                                 {
                                     peak_father_loc++;
                                     is_complete = false;
                                     break;
                                 }
                             }
                         }
                     }
                 }



                 //更新母亲的峰值索引
                 if (peak_mother_loc < peak[mother].size())
                 {
                     bool is_complete = false;
                     while (!is_complete)
                     {
                         is_complete = true;
                         for (auto it : peak[mother][peak_mother_loc])
                         {
                             if (visit[it - 1])
                             {
                                 if ((peak_mother_loc + 1) == peak[mother].size())
                                 {
                                     peak_mother_loc++;
                                     break;
                                 }
                                 else
                                 {
                                     peak_mother_loc++;
                                     is_complete = false;
                                     break;
                                 }
                             }
                         }
                     }
                 }




                 //要进行俩个人峰值的选择
                 if (peak_father_loc < peak[father].size() && peak_mother_loc < peak[mother].size())
                 {
                     if (direction)
                     {
                         choose_gene = peak_left_value[father][peak_father_loc] >= peak_left_value[mother][peak_mother_loc] ? father : mother;
                     }
                     else
                     {
                         choose_gene = peak_right_value[father][peak_father_loc] >= peak_right_value[mother][peak_mother_loc] ? father : mother;
                     }
                 }
                 else if (peak_father_loc < peak[father].size())
                 {
                     choose_gene = father;
                 }
                 else if (peak_mother_loc < peak[mother].size())
                 {
                     choose_gene = mother;
                 }
                 else
                 {
                     choose_gene = population_decode[father][N] <= population_decode[mother][N] ? father : mother;
                     peak_index = Activity::num - 1;
                 }

                 //然后找出对应峰值在基因中的最大索引
                 if (choose_gene == father)
                 {
                     if (peak_father_loc < peak[father].size())
                     {
                         //找出父亲对应峰值的最大索引
                         int act = peak[father][peak_father_loc][peak[father][peak_father_loc].size() - 1];
                         for (int f = 0; f < Activity::num; f++)
                         {
                             if (act == population_code[father][f])
                             {
                                 peak_index = f;
                                 break;
                             }
                         }
                     }

                 }
                 else
                 {
                     if (peak_mother_loc < peak[mother].size())
                     {
                         //找出母亲对应峰值的最大索引
                         int act = peak[mother][peak_mother_loc][peak[mother][peak_mother_loc].size() - 1];
                         for (int m = 0; m < Activity::num; m++)
                         {
                             if (act == population_code[mother][m])
                             {
                                 peak_index = m;
                                 break;
                             }
                         }
                     }
                 }
             }


             //v1中的活动就是待安排的活动
             int flag2 = 0; //记录被选择的活动
             int number = v1.size();
             if (number == 1)
             {
                 child_code[child_index][start_index++] = v1[0];
                 flag2 = v1[0];
             }
             else
             {

                 bool is_over = false;
                 for (int i = 0; i < Activity::num && !is_over; ++i)
                 {
                     for (auto it : v1)
                     {
                         if (it == population_code[choose_gene][i])
                         {
                             child_code[child_index][start_index++] = it;
                             flag2 = it;
                             is_over = true;
                             break;
                         }
                     }
                 }


             }


             //把被选择中的活动flag2在copy_constration中清除掉
             for (int i = 0; i < Activity::num; i++)
             {
                 for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
                 {
                     if (*at == flag2)
                     {
                         at = copy_constration[i].erase(at);
                     }
                     else
                     {
                         at++;
                     }
                 }
             }
             //把被选择的活动flag2在v1中清除掉
             for (auto it = v1.begin(); it != v1.end();)
             {
                 if (flag2 == *it)
                 {
                     it = v1.erase(it);
                     break;
                 }
                 else
                 {
                     it++;
                 }
             }
         }


     }
     else
     {
         //如果父母基因的峰值为空 ，则儿子完全克隆父母中优秀的基因
         int choose_gene = population_decode[father][N] < population_decode[mother][N] ? father : mother;
         for (int i = 0; i < Activity::num; i++)
         {
             child_code[child_index][i] = population_code[choose_gene][i];
         }
     }
 }




 void Population::random_cross(Initialize *init,int population_code[][N],int father,int mother, int child_code[][N],int child_index)
 {

     //进行随机交叉的操作
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }
     QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
     QVector<int> v1;
     v1.clear();
     int digit = 0;
     while (digit < Activity::num)
     {
         //先找到已经没有前驱的活动
         for (int i = 0; i < Activity::num; i++)
         {
             if (copy_constration[i].size() == 0)
             {
                 v1.push_back(i + 1);
                 copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
             }
         }
         //v1中的活动就是待安排的活动

         //基于后悔有偏差选择概率
         int number = static_cast<int> (v1.size());
         int flag2 = 0; //记录被选择的活动
         if (number == 1)
         {
             child_code[child_index][digit++] = v1[0];
             flag2 = v1[0];
         }
         else
         {
             bool flag = rand() % 2;
             if (flag)
             {
                 for (int i = 0; i < Activity::num; ++i)
                 {
                     auto loc=std::find(v1.begin(), v1.end(), population_code[father][i]);
                     if (loc != v1.end())
                     {
                         flag2 = population_code[father][i];
                         child_code[child_index][digit++] =flag2;
                         break;
                     }
                 }
             }
             else
             {
                 for (int i = 0; i < Activity::num; ++i)
                 {
                     auto loc = std::find(v1.begin(), v1.end(), population_code[mother][i]);
                     if (loc != v1.end())
                     {
                         flag2 = population_code[mother][i];
                         child_code[child_index][digit++] = flag2;
                         break;
                     }
                 }
             }
         }


         //把被选择中的活动flag2在copy_constration中清除掉
         for (int i = 0; i < Activity::num; i++)
         {
             for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
             {
                 if (*at == flag2)
                 {
                     at = copy_constration[i].erase(at);
                 }
                 else
                 {
                     at++;
                 }
             }
         }
         //把被选择的活动flag2在v1中清除掉
         for (auto it = v1.begin(); it != v1.end();)
         {
             if (flag2 == *it)
             {
                 it = v1.erase(it);
                 break;
             }
             else
             {
                 it++;
             }
         }
     }
 }


 void  Population::evolution(Initialize *init,int population_code[][N], int population_decode[][N + 1], QVector<QVector<QVector<int>>>& peak, int resource_three[][1000][10], bool  direction, int replace_code[][N], int replace_decode[][N + 1])
 {
     QVector<QVector<int>>constration;
     for(int i=0;i<Activity::num;++i)
     {
         constration.push_back(init->work[i]->pre);
     }
     //峰值交叉  其中一个选用当前索引元素  另一个随机选取两位比较其周期大小
     for (int k = 0; k < pop_size; ++k)
     {

         //先把数量为child_num这么多的孩子先生成
         int child_code[10][N];
         int child_decode[10][N+1];
         int child_source_three[10][1000][10];
         for (int child_index = 0; child_index < child_num; child_index++)
         {
             //进行父母基因的选择
             int index_first = k;  //选择下表所在的基因
             int index_second = 0; //另一个变量随机进行选取两个取最小周期的那一位
             int father = 0;
             int mother = 0;

             int one = rand() % pop_size;
             int two = rand() % pop_size;

             if (population_decode[one][N] > population_decode[two][N])
             {
                 index_second = two;
             }
             else
             {
                 index_second = one;
             }
             bool flag = rand() % 2;
             if (flag)
             {
                 father = index_first;
                 mother = index_second;
             }
             else
             {
                 father = index_second;
                 mother = index_first;
             }

             bool judge = rand() % 2;
             if (judge)
             {
                 peak_cross(init,population_code, population_decode, father, mother, peak, child_code, child_index, direction);
             }
             else
             {
                 random_cross(init,population_code,father, mother, child_code, child_index);
             }


         }

         //之后对生成的孩子进行突变操作
         //进行突变操作
         for (int i = 0; i < child_num; i++)
         {
             for (int j = 1; j < Activity::num - 1; j++)
             {
                 double prob = static_cast<double>(rand() % 100) / 100;
                 int numbers = 0;
                 if (prob <mutation_pr)
                 {
                     for (auto at : constration[child_code[i][j + 1] - 1])
                     {
                         if (child_code[i][j] == at)
                         {
                             break;
                         }
                         else
                         {
                             numbers++;
                         }
                     }
                     if (numbers == constration[child_code[i][j + 1] - 1].size())
                     {
                         std::swap(child_code[i][j], child_code[i][j + 1]);
                     }
                 }
             }
         }



         //对生成的孩子进行突变操作
         for (int i = 0; i < mutation_num; ++i)
         {
             //1. 染色体上面随机选择一对活动并交换它们的位置
             for (int ch = 0; ch < child_num; ch++)
             {
                 //对于每个孩子选择一对不相等的活动并在满足约束的情况下交换他们的位置
                 bool flag1 = false;
                 bool flag2 = false;
                 int index_one = rand() % (Activity::num - 2) + 1;
                 int index_two = rand() % (Activity::num - 2) + 1;
                 while (index_one == index_two)
                 {
                     index_one = rand() % (Activity::num - 2) + 1;
                     index_two = rand() % (Activity::num - 2) + 1;
                 }

                 //看看是否满足前驱后继关系
                 if (index_one > index_two) std::swap(index_one, index_two);
                 int sum_num = 0;  //index_one 前面index_two活动的前驱个数
                 for (int m = 0; m < index_one; ++m)
                 {
                     for (auto it : constration[child_code[ch][index_two] - 1])
                     {
                         if (it == child_code[ch][m])
                         {
                             sum_num++;
                             break;
                         }
                     }
                 }
                 if (sum_num == constration[child_code[ch][index_two] - 1].size())
                 {
                     //满足可以交换的条件之一  即中间部分不存在后面index_two的前驱活动
                     flag1 = true;
                 }

                 for (int m = index_one + 1; m < index_two; ++m)
                 {
                     for (auto it : constration[child_code[ch][m] - 1])
                     {
                         if (child_code[ch][index_one] == it)
                         {
                             flag2 = false;
                             break;
                         }
                     }
                 }

                 if (flag1 && flag2)
                 {
                     std::swap(child_code[ch][index_one], child_code[ch][index_two]);
                 }


             }
             //2.染色体上的随机活动移动到不同的位置
             for (int ch = 0; ch < child_num; ch++)
             {
                 //对于某个孩子随机选择一个除虚拟头节点和尾结点的活动 进行移动到不相同的位置
                 int random_index = rand() % (Activity::num - 2) + 1;
                 //计算出它的可以移动的下标区间为开区间
                 int low = 0;
                 int high = Activity::num - 1;
                 //对于其前驱活动
                 for (int m = random_index - 1; m >= 0; --m)
                 {
                     bool flag = false;
                     for (auto it : constration[child_code[ch][random_index] - 1])
                     {
                         if (it == child_code[ch][m])
                         {
                             low = m;
                             flag = true;
                         }
                     }
                     if (flag) break;
                 }
                 //对于其后继活动
                 for (int m = random_index + 1; m < Activity::num; ++m)
                 {
                     bool flag = false;
                     for (auto it : constration[child_code[ch][m] - 1])
                     {
                         if (it == child_code[ch][random_index])
                         {
                             high = m;
                             flag = true;
                         }
                     }
                     if (flag) break;
                 }

                 //找到了区间之后进行随机的移动
                 if ((high - low) != 2)
                 {
                     //只要不是不能移动 都可以进行移动
                     int move_index = rand() % (high - low - 1) + low + 1;
                     while (random_index == move_index)
                     {
                         move_index = rand() % (high - low - 1) + low + 1;
                     }

                     //两个不相等的位置进行移动
                     if (move_index < random_index)
                     {
                         int temp = child_code[ch][random_index];
                         for (int m = random_index; m > move_index; --m)
                         {
                             child_code[ch][m] = child_code[ch][m - 1];
                         }
                         child_code[ch][move_index] = temp;
                     }
                     else
                     {
                         int temp = child_code[ch][random_index];
                         for (int m = random_index; m < move_index; ++m)
                         {
                             child_code[ch][m] = child_code[ch][m + 1];
                         }
                         child_code[ch][move_index] = temp;
                     }
                 }
             }
         }



         //对生产的孩子进行解码比较和替换
         if (direction)
         {
             decode_backward(init,0, child_num, child_code, child_decode, child_source_three);
         }
         else
         {
             decode_forward(init,0, child_num, child_code, child_decode, child_source_three);
         }

         //之后进行比较和替换
         int best_child = 0;
         int best_span = child_decode[0][N];
         for (int i = 1; i < child_num; ++i)
         {
             if (child_decode[i][N] < best_span)
             {
                 best_child = i;
                 best_span = child_decode[i][N];
             }
         }
         /*cout << "优秀基因为："<<endl;
         for (int i = 0; i < num; ++i)
         {
             cout << left << setw(4) << child_code[best_child][i];
         }
         cout << endl;

         cout << "优秀基因对应的开始时间为：" <<endl;
         for (int i = 0; i < num; ++i)
         {
             cout << left << setw(4) << child_decode[best_child][i];
         }
         cout << endl;*/

         //如果不是当前最优秀的基因
         if (replace_decode[k][N] > child_decode[best_child][N])
         {
             //进行替换  分别为 code 、decode  还有资源数组
             for (int i = 0; i < Activity::num; ++i)
             {
                 replace_code[k][i] = child_code[best_child][i];
                 replace_decode[k][i] = child_decode[best_child][i];
             }
             replace_decode[k][N] = child_decode[best_child][N];

             for (int j = 0; j < Activity::rtype; j++)
             {
                 for (int t = 0; t <= replace_decode[k][N]; t++)
                 {
                     resource_three[k][t][j] = child_source_three[best_child][t][j];
                 }
             }
         }

     }
 }

 void Population::update_index()
 {
     //处理完进化之后 维护种群的最优值索引
     int index_left = 0;
     int min_lspan = population_ldecode[0][N];
     int index_right = 0;
     int min_rspan = population_rdecode[0][N];
     for (int i = 1; i < pop_size; ++i)
     {
         if (population_ldecode[i][N] < min_lspan)
         {
             index_left = i;
             min_lspan = population_ldecode[i][N];
         }
         if (population_rdecode[i][N] < min_rspan)
         {
             index_right = i;
             min_rspan = population_rdecode[i][N];
         }

     }
     best_right = index_right;
     best_left = index_left;
 }



void Population::update_right(Initialize *init)
{
    //用左种群更新右种群
    //进行峰值计算
    peak_caculate(init,population_lcode, population_ldecode, peak_left, resource_lthree, peak_left_value);
    //然后进行交叉和突变解码后再然后替换
    evolution(init,population_lcode, population_ldecode, peak_left, resource_rthree, true, population_rcode, population_rdecode);
}



void Population::update_left(Initialize *init)
{
    //用右种群更新左种群
    //进行峰值计算
    peak_caculate(init,population_rcode, population_rdecode, peak_right, resource_rthree, peak_right_value);
    //然后进行交叉和突变解码后再然后替换
    evolution(init,population_rcode, population_rdecode, peak_right, resource_lthree, false, population_lcode, population_ldecode);
}

