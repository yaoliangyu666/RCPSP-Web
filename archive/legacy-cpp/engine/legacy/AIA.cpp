#include "AIA.h"





int AIA::get_bar_value()
{
    if(!this->finish)
    {
        return std::min(100*(current_iteration)/iteration_num,99);
    }else
    {
        return 100;
    }

}



void AIA::set_parameters()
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
    QLabel*text2=new QLabel("调度生成次数");
    text2->setAlignment(Qt::AlignCenter);
    text2->setMinimumWidth(200);
    layout->addRow(text2,ite_num);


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


}



QString AIA::get_current_text()
{
    //如果当前代码正在运行 且更新了最佳值 返回当前的文本信息
    QString text;
    if(!finish&&last_span>this->result)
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








void AIA::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    for (int i = 0; i <Activity::num; i++)
    {
       max_duration += init->work[i]->duration;
    }


    //进行运行
    init_population(constration);
    first_FBI(init,constration);
    int copy_num = 0;
    while (current_iteration <iteration_num)
    {
        copy_num = add_population();
        one_change(init,constration,copy_num);
        two_change(init,constration,copy_num);
        replace(copy_num);
        if(this->result>population_decode[rank_all[0]][0])
        {
            this->result=population_decode[rank_all[0]][0];
            for(int i=0;i<Activity::num;++i)
            {
                this->result_arr[i]=population_decode[rank_all[0]][i];
            }
        }

    }

    //设置结果值
    finish=true;

}






void AIA::init_population(const QVector<QVector<int>>&constration)  //建立种群基因  随机生成
{

    //使用资源无约束的串行调度方案
    //cout <<endl<<"种群基因为：" << endl;
    for (int k = 0; k < pop_size; k++)
    {
        //无资源约束生成关键路径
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

            //基于概率进行度轮盘安排活动
            int number = static_cast<int> (v1.size());
            int random_num = rand() % number;
            int flag2 = 0; //记录被选择的活动
            if (number == 1)
            {
                population_code[k][digit++] = v1[0];
                flag2 = v1[0];
            }
            else
            {

                population_code[k][digit++] = v1[random_num];
                flag2 = v1[random_num];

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


    //计算makespan
    for (int i =0; i < pop_size; i++)
    {
        rank_all[i] = i;
    }

}



void AIA::decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{

    //根据解码基因对种群进行串行解码调度
    for (int k = start_index; k < end_index; k++)
    {
        //活动的顺序有了，只考虑资源约束
        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }
        int max_span = 0;  //记录最大周期

        for (int m = 0; m < Activity::num; m++)
        {
            int max_start = 0;
            int act = population_code[rank_all[k]][m] - 1;
            for (auto it : constration[act])
            {
                max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
            }

            int delay = 0;
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                {
                    if (resourcep[i][j] < init->work[act]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag1;
                    }
                }
            }
        }
        max_start += delay;  //最早开始时间
        population_decode[rank_all[k]][act] = max_start;
        start[act] = max_start;
        max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                {
                    resourcep[i][j] -= init->work[act]->spend[j];
                }
            }

        }
        }
    }

}


void AIA::decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{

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
            int max_start = population_decode[rank_all[k]][0] + 100; //最大为活动的最大周期
            int act = population_code[rank_all[k]][m] - 1;
            QVector<int>back;  //存储act活动的后继
            for (int i = 0; i < Activity::num; i++)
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
                    for (int i = (max_start - delay); i < max_start + init->work[act]->duration - delay; i++)
                    {
                        if (resourcep[i][j] < init->work[act]->spend[j])
                        {
                            delay += (max_start + init->work[act]->duration - delay - i);
                            goto Flag1;
                        }
                    }
                }
            }
            max_start -= delay;  //最早开始时间
            population_decode_backward[rank_all[k]][act] = max_start;
            start[act] = max_start;
            //如果开始的时间小于零 说明生成的调度不如原来的调度，直接进行舍弃
            //if (max_start < 0)
            //{
            //	population_decode_backward[k][N] = -1; //将其解码基因置于-1
            //	break;
            //}
            //减去消耗的资源
            for (int j = 0; j < Activity::rtype; j++)
            {
                if (init->work[act]->spend[j])
                {
                    for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                    {
                        resourcep[i][j] -= init->work[act]->spend[j];
                    }
                }

            }
        }


    }


    //将基因解码成AL然后再进行正向调度改进
    for (int k = start_index; k < end_index; k++)
    {
        for (int i = 0; i < Activity::num; i++)
        {
            population_code_backward[rank_all[k]][i] = i + 1;
        }
    }

    //使用冒泡排序根据各活动的开始时间对其进行排序
    for (int k = start_index; k < end_index; k++)
    {
        for (int i = 1; i < Activity::num; i++)
        {
            for (int j = 0; j < Activity::num - i; j++)
            {
                if (population_decode_backward[rank_all[k]][population_code_backward[rank_all[k]][j] - 1] > population_decode_backward[rank_all[k]][population_code_backward[rank_all[k]][j + 1] - 1])
                {
                    std::swap(population_code_backward[rank_all[k]][j], population_code_backward[rank_all[k]][j + 1]);
                }
                else if (population_decode_backward[rank_all[k]][population_code_backward[rank_all[k]][j] - 1] == population_decode_backward[rank_all[k]][population_code_backward[rank_all[k]][j + 1] - 1] && population_code_backward[rank_all[k]][j + 1] == Activity::num)
                {
                    std::swap(population_code_backward[rank_all[k]][j], population_code_backward[rank_all[k]][j + 1]);
                }
            }
        }
    }

}



void AIA::decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    //根据解码基因对种群进行串行解码调度
    bool visit_change[1000] = { false }; //对改进的活动进行AL解码 没有改进的就不进行
    for (int k = start_index; k < end_index; k++)
    {
        //活动的顺序有了，只考虑资源约束
        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }
        int max_span = 0;  //记录最大周期

        for (int m = 0; m < Activity::num; m++)
        {
            int max_start = 0;
            int act = population_code_backward[rank_all[k]][m] - 1;
            for (auto it : constration[act])
            {
                max_start = std::max(max_start, start[it - 1] +init->work[it-1]->duration);
            }

            int delay = 0;
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                {
                    if (resourcep[i][j] < init->work[act]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag1;
                    }
                }
            }
        }
        max_start += delay;  //最早开始时间
        start[act] = max_start;
        max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                {
                    resourcep[i][j] -= init->work[act]->spend[j];
                }
            }

        }
        }

        if (max_span < population_decode[k][0])
        {
            visit_change[k] = true;
            //更新基因值和解码周期值
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[k][i] = start[i];
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k < end_index; k++)
    {
        if (visit_change[k])
        {
            for (int i = 1; i < Activity::num; i++)
            {
                for (int j = 0; j < Activity::num - i; j++)
                {
                    if (population_decode[k][population_code[k][j] - 1] > population_decode[k][population_code[k][j + 1] - 1])
                    {
                        std::swap(population_code[k][j], population_code[k][j + 1]);
                    }
                    else if (population_decode[k][population_code[k][j] - 1] == population_decode[k][population_code[k][j + 1] - 1] && population_code[k][j + 1] == Activity::num)
                    {
                        std::swap(population_code[k][j], population_code[k][j + 1]);
                    }
                }
            }
        }
        else
        {
            continue;
        }
    }


    //对排序数组进行冒泡排序根据周期值
    for (int i = start_index + 1; i < end_index; i++)
    {
        for (int j = start_index; j < end_index - i; j++)
        {
            if (population_decode[rank_all[j]][0] > population_decode[rank_all[j + 1]][0])
            {
                int temp = rank_all[j];
                rank_all[j] = rank_all[j + 1];
                rank_all[j + 1] = temp;
            }
            else
            {
                continue;
            }
        }
    }

}


void AIA::first_FBI(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,0, pop_size);
    decode_backward(init,constration,0, pop_size);
    decode_forward2(init,constration,0, pop_size);
}

int AIA::add_population()
{
    int total =0;
    int max_span =population_decode[rank_all[pop_size-1]][0];
    for (int i = 0; i < pop_size; i++)
    {
        total += (max_span - population_decode[i][0]);
    }


    int total_number = 0;
    int digit = pop_size;

    for (int k = 0; k < pop_size; k++)
    {
        int number = 1;
        if (total!=0)
        {
            number = (static_cast<double>(max_span - population_decode[k][0]) * pop_size / total);
        }

        for (int i=digit; i <number+digit; i++)
        {
            for (int j = 0; j < Activity::num; j++)
            {
                population_code[i][j] = population_code[k][j];
                population_decode[i][j] = population_decode[k][j];
            }
        }
        digit+=number;
        total_number += number;
    }
    //cout << "数量为：" << total_number << endl;
    return total_number;
}


void AIA::one_change(Initialize *init,const QVector<QVector<int>>&constration,int total)
{
    for(int k= pop_size;k<total+ pop_size;k++)
    {
        visit[k] = false;
        //进行单点突变的操作
        //先选择要突变的基因位置，第一个虚拟活动和最后一个虚拟活动除外
        int random_num = rand() % (Activity::num - 2) + 1;
        //找到该活动的前驱最大位置和后继最小位置
        int left = 0;
        int right = Activity::num-1;
        bool flag1 = true;
        for (int i = random_num-1; i>=0&&flag1; i--)
        {
            for (auto at : constration[population_code[k][random_num]-1])
            {
                if (at == population_code[k][i])
                {
                    left = i;
                    flag1 = false;
                    break;
                }
            }
        }

        bool flag2 = true;
        for (int i = random_num + 1; (i < Activity::num)&&flag2; i++)
        {
            for (auto at : constration[population_code[k][i] - 1])
            {
                if (at ==population_code[k][random_num])
                {
                    right = i;
                    flag2 = false;
                    break;
                }
            }
        }

        //随机插入可以插入的点位 然后更新对于的基因
        if ((right - left)== 2)
        {
            //这样的话动不了了没办法进行单点交叉
            continue;
        }
        else
        {
            //可以移动的空间大于2的话就可以进行移动的操作
            bool flag = true;
            while (flag)
            {
                int move_location = rand() % (right - left - 1) + left + 1; //可以插入到位点
                if (move_location != random_num)
                {
                    flag = false;
                    if (move_location < random_num)
                    {
                        int temp = population_code[k][random_num];
                        for (int i = random_num; i >move_location; i--)
                        {
                            population_code[k][i] = population_code[k][i - 1];
                        }
                        population_code[k][move_location] = temp;
                    }
                    else
                    {
                        int temp = population_code[k][random_num];
                        for (int i = random_num; i < move_location; i++)
                        {
                            population_code[k][i] = population_code[k][i + 1];
                        }
                        population_code[k][move_location] = temp;
                    }
                }
            }
        }

        //对该基因进行解码，如果优于之间的个体，则不做处理，否则进行多点操作

        //活动的顺序有了，只考虑资源约束
        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }
        int max_span = 0;  //记录最大周期

        for (int m = 0; m < Activity::num; m++)
        {
            int max_start = 0;
            int act = population_code[k][m] - 1;
            for (auto it : constration[act])
            {
                max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
            }

            int delay = 0;
          Flag:	for (int j = 0; j < Activity::rtype; j++)
          {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                {
                    if (resourcep[i][j] < init->work[act]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
                    }
                }
            }
          }

          max_start += delay;  //最早开始时间
          population_decode[k][act] = max_start;
          start[act] = max_start;
          max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                {
                    resourcep[i][j] -= init->work[act]->spend[j];
                }
            }

         }
        }
        if (max_span <population_decode[k][0])
        {
            visit[k] = true; //单点突变改进了
        }

        current_iteration++;

    }
}

void AIA::two_change(Initialize *init,const QVector<QVector<int>>&constration,int total)
{
    //进行多点突变操作
    for (int k = pop_size; k < pop_size +total; k++)
    {
        if(!visit[k])
        {
           for (int j = 0; j < Activity::num - 1; j++)
           {
              int numbers = 0;
              for (auto at : constration[population_code[k][j + 1] - 1])
              {
                if (population_code[k][j] == at)
                {
                    break;
                }
                else
                {
                    numbers++;
                }
              }
              if (numbers == constration[population_code[k][j + 1] - 1].size())
              {
                float prob =1-0.1*(iteration_num/100);
                float random = static_cast<float>(rand() % 100) / 100;
                if (random<prob)
                {
                    std::swap(population_code[k][j + 1], population_code[k][j]);
                }
              }
           }


           //再加上前后改进
           //活动的顺序有了，只考虑资源约束
           //先初始化资源数组  向前
           {
               for (int j = 0; j < Activity::rtype; j++)
               {
                   for (int t = 0; t < max_duration; t++)
                   {
                       resourcep[t][j] = Activity::resource[j];
                   }
               }
               int  max_span1 = 0;  //记录最大周期

               for (int m = 0; m < Activity::num; m++)
               {
                   int max_start = 0;
                   int act = population_code[k][m] - 1;
                   for (auto it : constration[act])
                   {
                       max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
                   }

                   int delay = 0;
               Flag:	for (int j = 0; j < Activity::rtype; j++)
               {
                   if (init->work[act]->spend[j])
                   {
                       for (int i = (max_start + delay); i < max_start +init->work[act]->duration + delay; i++)
                       {
                           if (resourcep[i][j] < init->work[act]->spend[j])
                           {
                               delay = i - max_start + 1;
                               goto Flag;
                           }
                       }
                   }
               }
               max_start += delay;  //最早开始时间
               population_decode[k][act] = max_start;
               start[act] = max_start;
               max_span1 = std::max(max_span1, max_start);
               //减去消耗的资源
               for (int j = 0; j < Activity::rtype; j++)
               {
                   if (init->work[act]->spend[j])
                   {
                       for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                       {
                           resourcep[i][j] -= init->work[act]->spend[j];
                       }
                   }

               }
               }
           }



           //向后
           //活动的顺序有了，只考虑资源约束
           //先初始化资源数组
           {
               for (int j = 0; j < Activity::rtype; j++)
               {
                   for (int t = 0; t < max_duration+100; t++)
                   {
                       resourcep[t][j] = Activity::resource[j];
                   }
               }

               for (int m = Activity::num - 1; m >= 0; m--)
               {
                   int max_start = population_decode[k][0]+100; //最大为活动的最大周期
                   int act = population_code[k][m] - 1;
                   QVector<int>back;  //存储act活动的后继
                   for (int i = 0; i < Activity::num; i++)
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
                       max_start = std::min(max_start, start[it - 1] -init->work[act]->duration);
                   }

                   int delay = 0;
               Flag1:
                   for (int j = 0; j < Activity::rtype; j++)
                   {
                       if (init->work[act]->spend[j])
                       {
                           for (int i = (max_start - delay); i < max_start + init->work[act]->duration - delay; i++)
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
                   population_decode_backward[k][act] = max_start;
                   start[act] = max_start;

                   //减去消耗的资源
                   for (int j = 0; j < Activity::rtype; j++)
                   {
                       if (init->work[act]->spend[j])
                       {
                           for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                           {
                               resourcep[i][j]-=init->work[act]->spend[j];
                           }
                       }

                   }
               }



               for (int i = 0; i < Activity::num; i++)
               {
                   population_code_backward[k][i] = i + 1;
               }

               for (int i = 1; i < Activity::num; i++)
               {
                   for (int j = 0; j < Activity::num - i; j++)
                   {
                       if (population_decode_backward[k][population_code_backward[k][j] - 1] > population_decode_backward[k][population_code_backward[k][j + 1] - 1])
                       {
                           std::swap(population_code_backward[k][j], population_code_backward[k][j + 1]);
                       }
                       else if (population_decode_backward[k][population_code_backward[k][j] - 1] == population_decode_backward[k][population_code_backward[k][j + 1] - 1] && population_code_backward[k][j + 1] == Activity::num)
                       {
                           std::swap(population_code_backward[k][j], population_code_backward[k][j + 1]);
                       }
                   }
               }
           }

           //再向前
           //先初始化资源数组
           {
               for (int j = 0; j < Activity::rtype; j++)
               {
                   for (int t = 0; t <= max_duration; t++)
                   {
                       resourcep[t][j] = Activity::resource[j];
                   }
               }

               int max_span3 = 0;  //记录最大周期
               for (int m = 0; m < Activity::num; m++)
               {
                   int max_start = 0;
                   int act = population_code_backward[k][m] - 1;
                   for (auto it : constration[act])
                   {
                       max_start = std::max(max_start, start[it - 1] +init->work[it-1]->duration);
                   }

                   int delay = 0;
               Flag2:	for (int j = 0; j < Activity::rtype; j++)
               {
                   if (init->work[act]->spend[j])
                   {
                       for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                       {
                           if (resourcep[i][j] < init->work[act]->spend[j])
                           {
                               delay = i - max_start + 1;
                               goto Flag2;
                           }
                       }
                   }
               }
               max_start += delay;  //最早开始时间
               start[act] = max_start;
               max_span3 = std::max(max_span3, max_start);
               //减去消耗的资源
               for (int j = 0; j < Activity::rtype; j++)
               {
                   if (init->work[act]->spend[j])
                   {
                       for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                       {
                           resourcep[i][j] -= init->work[act]->spend[j];
                       }
                   }

               }
               }

               if (max_span3 < population_decode[k][0])
               {
                   //更新基因值和解码周期值
                   for (int i = 0; i < Activity::num; i++)
                   {
                       population_decode[k][i] = start[i];
                   }
               }
           }
           current_iteration += 3;
           /*if (sum_num >= 1000)
           {
               cout << "\n最短的周期为：" << population_decode[rank_all[0]][N] << endl;
               clock_t end_time = clock();
               cout << "运行时间为：" << static_cast<float>(end_time - start_time) / 1000 << "秒" << endl;
               cout << "生成调度的数量为：" << sum_num << endl;
               exit(0);
           }*/
        }
        else
        {
            continue;
        }
    }
}


void AIA::replace(int total)
{
    //把最坏的百分之十的基因进行替换掉
    //先把新生成的进行排序
    for (int k = pop_size; k < pop_size + total; k++)
    {
        rank_all[k] = k;
    }

    //对排序数组进行冒泡排序根据周期值
    for (int i = pop_size + 1; i < pop_size +total; i++)
    {
        for (int j = pop_size; j < pop_size +total - i; j++)
        {
            if (population_decode[rank_all[j]][0] > population_decode[rank_all[j + 1]][0])
            {
                std::swap(rank_all[j], rank_all[j + 1]);
            }
            else
            {
                continue;
            }
        }
    }

    if (total >= (pop_size / 10))
    {
        for (int k = pop_size-(pop_size/10); k < pop_size; k++)
        {
            for (int i = 0; i < Activity::num; i++)
            {
                population_code[rank_all[k]][i] = population_code[rank_all[k + 5]][i];
                population_decode[rank_all[k]][i] = population_decode[rank_all[k + 5]][i];
            }
        }
    }
    else
    {
        int digit = pop_size;
        for (int k = pop_size - total; k < pop_size; k++)
        {
            for (int i = 0; i < Activity::num; i++)
            {
                population_code[rank_all[k]][i] = population_code[rank_all[digit]][i];
                population_decode[rank_all[k]][i] = population_decode[rank_all[digit]][i];
            }
            digit++;
        }
    }

    /*cout << "替换成功!" << endl;*/
    //把之后加进去的进行排序
    for (int i =1; i < pop_size; i++)
    {
        for (int j =0; j < pop_size -i; j++)
        {
            if (population_decode[rank_all[j]][0] > population_decode[rank_all[j + 1]][0])
            {
                std::swap(rank_all[j], rank_all[j + 1]);
            }
            else
            {
                continue;
            }
        }
    }

}












