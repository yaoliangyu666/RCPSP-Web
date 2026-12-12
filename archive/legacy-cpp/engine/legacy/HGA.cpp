#include "HGA.h"

int HGA::get_bar_value()
{
    return 100*(current_iteration)/(iteration_time_1+iteration_time_2);
}



void HGA::set_parameters()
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

    QLineEdit*nei_pop=new QLineEdit(this);
    nei_pop->setText(QString::number(neighbor_size));
    QLabel*text2=new QLabel("第二阶段种群");
    text2->setAlignment(Qt::AlignCenter);
    text2->setMinimumWidth(200);
    layout->addRow(text2,nei_pop);

    QLineEdit*ite_num1=new QLineEdit(this);
    ite_num1->setText(QString::number(iteration_time_1));
    QLabel*text3=new QLabel("第一阶段迭代次数");
    text3->setAlignment(Qt::AlignCenter);
    text3->setMinimumWidth(200);
    layout->addRow(text3,ite_num1);

    QLineEdit*ite_num2=new QLineEdit(this);
    ite_num2->setText(QString::number(iteration_time_2));
    QLabel*text4=new QLabel("第二阶段迭代次数");
    text4->setAlignment(Qt::AlignCenter);
    text4->setMinimumWidth(200);
    layout->addRow(text4,ite_num2);

    QLineEdit*muta_pro=new QLineEdit(this);
    muta_pro->setText(QString::number(mutation_pro));
    QLabel*text5=new QLabel("突变概率");
    text5->setAlignment(Qt::AlignCenter);
    text5->setMinimumWidth(200);
    layout->addRow(text5,muta_pro);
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
    neighbor_size=nei_pop->text().toInt();
    iteration_time_1=ite_num1->text().toInt();
    iteration_time_2=ite_num2->text().toInt();
    mutation_pro=muta_pro->text().toDouble();

}



QString HGA::get_current_text()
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






void HGA::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    //进行运行

    caculate_LFT(init,constration);
    init_population(constration);
    FBI_change1(init,constration);
    peak_caculate1(init);
    evolution_first(constration);
    FBI_change2(init,constration);

    for(current_iteration=0;current_iteration<iteration_time_1;++current_iteration)
    {
        peak_caculate2(init,0,pop_size);
        evolution(constration,pop_size/2, pop_size, pop_size, pop_size, pop_size*2);
        FBI_change2(init,constration);
        if(this->result>population_decode[rank_all[0]][0])
        {
            this->result=population_decode[rank_all[0]][0];
            for(int i=0;i<Activity::num;++i)
            {
                this->result_arr[i]=population_decode[rank_all[0]][i];
            }
        }
    }
    the_two_phase(init,constration);

    //设置结果值
    finish=true;

}



void HGA::caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration)  //计算关键路径和LFT
{
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    //无资源约束生成关键路径
    std::vector<int> v1;
    int flag = 0;
    while (flag < Activity::num)
    {
        //清除容器v1
        v1.clear();
        //先找到已经没有前驱的活动
        for (int i = 0; i < Activity::num; i++)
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
            if (constration[it - 1].size() == 0)
            {
                start[it - 1] = 0;
            }
            else
            {
                int result = 0;
                for (auto at : constration[it - 1])
                {
                    result = std::max(result, (start[at - 1] +init->work[at-1]->duration));
                }
                start[it - 1] = result;
            }
        }
        //把v1中的活动在copy_constration中清除掉
        for (auto it : v1)
        {
            for (int i = 0; i < Activity::num; i++)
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
    //打印出来无资源约束的开始时间数组
    /*cout << "各活动无资源的开始时间为：" << endl;
    for (int i = 0; i < num; i++)
    {
        cout << start[i] << " ";
    }
    cout << endl;*/
    //1号虚拟活动是最大的时间也是关键路径上面不可缺少的活动

    //计算每个活动的LFT
    std::queue<int> q;
    int path[500] = { 0 };
    q.push(0);
    LFT[0] = start[0];
    LST[0] = LFT[0] -init->work[0]->duration;
    path[0] = 1;
    while (!q.empty())
    {
        int temp = q.front();  //处理temp的前驱LFT
        q.pop();
        for (auto it : constration[temp])
        {
            if (path[it - 1])
            {
                LFT[it - 1] = std::min(LFT[it - 1], LFT[temp] - init->work[temp]->duration);
                LST[it - 1] = LFT[it - 1] - init->work[it-1]->duration;
            }
            else
            {
                LFT[it - 1] = LFT[temp] - init->work[temp]->duration;
                LST[it - 1] = LFT[it - 1] - init->work[it-1]->duration;
                q.push(it - 1);
                path[it - 1] = 1;
            }
        }
    }



}


void HGA::init_population(const QVector<QVector<int>>&constration)
{
    //创建种群  两种方法 LFT 和 LST 各0.5概率
    for (int k = 0; k <pop_size; k++)
    {
         //采用基于后悔有偏LFT的方法创建种群 并且固定a=1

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

                //基于后悔有偏差选择概率
                int number = static_cast<int> (v1.size());
                int flag2 = 0; //记录被选择的活动
                if (number == 1)
                {
                    population_code[k][digit++] = v1[0];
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
                        population_code[k][digit++] = v1[0];
                        flag2 = v1[0];
                    }
                    else
                    {
                        for (int i = 1; i < number; i++)
                        {
                            array[i] += array[i - 1];
                            if (pro_n < array[i])
                            {
                                population_code[k][digit++] = v1[i];
                                flag2 = v1[i];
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
}


void HGA::decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index,int end_index)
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
                    resource_three[k][t][j] =  Activity::resource[j];
            }
        }
        int max_span = 0;  //记录最大周期

        for (int m = 0; m <  Activity::num; m++)
        {
                int max_start = 0;
                int act = population_code[k][m] - 1;
                for (auto it : constration[act])
                {
                    max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
                }

                int delay = 0;
            Flag1:	for (int j = 0; j <  Activity::rtype; j++)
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
            for (int j = 0; j <  Activity::rtype; j++)
            {
                if (init->work[act]->spend[j])
                {
                    for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                    {
                        resource_three[k][i][j] -= init->work[act]->spend[j];
                    }
                }

            }
        }
    }


}



void HGA::decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    if(Activity::num>=1&&Activity::num<=122) //判定num的数值是否符合要求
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
                int max_start = population_decode[k][0] + 50; //最大为活动的最大周期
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
                    max_start = std::min(max_start, start[it - 1] - init->work[act]->duration);
                }

                int delay = 0;
            Flag1:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start +init->work[act]->duration - delay; i++)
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
                population_decode_backward[k][act] = max_start;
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
                        for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                        {
                            resourcep[i][j] -= init->work[act]->spend[j];
                        }
                    }

                }
            }


        }


        //将基因解码成AL然后再进行正向调度改进
        for (int k =start_index; k <end_index; k++)
        {
            for (int i = 0; i < Activity::num; i++)
            {
                population_code_backward[k][i] = i+1;
            }
        }

        //使用冒泡排序根据各活动的开始时间对其进行排序
        for(int k=start_index;k<end_index;k++)
        {
            for (int i = 1; i < Activity::num; i++)
            {
                for (int j =0; j < Activity::num - i; j++)
                {
                    if (population_decode_backward[k][population_code_backward[k][j]-1] > population_decode_backward[k][population_code_backward[k][j+1]-1])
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
    }
}



void HGA::decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    for (int i =start_index; i <end_index; i++)
    {
        rank_all[i] = i;
    }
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
            int act = population_code_backward[k][m] - 1;
            for (auto it : constration[act])
            {
                max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
            }

            int delay = 0;
         Flag1:	for (int j = 0; j < Activity::rtype; j++)
                {
                   if (init->work[act]->spend[j])
                   {
                      for (int i = (max_start + delay); i < max_start +init->work[act]->duration + delay; i++)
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
                 for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                 {
                    resourcep[i][j] -= init->work[act]->spend[j];
                 }
               }

            }
        }

        if (max_span <population_decode[k][0])
        {
            //更新基因值和解码周期值
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[k][i] = start[i];
            }
            //更新三维资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t <=max_span; t++)
                {
                    resource_three[k][t][j] = resourcep[t][j];
                }
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k <end_index; k++)
    {
        for (int i = 1; i < Activity::num; i++)
        {
            for (int j = 0; j < Activity::num - i; j++)
            {
                if (population_decode[k][population_code[k][j] - 1] > population_decode[k][population_code[k][j + 1] - 1])
                {
                    std::swap(population_code[k][j], population_code[k][j + 1]);
                }
                else if (population_decode[k][population_code[k][j] - 1] == population_decode[k][population_code[k][j + 1] - 1] && population_code[k][j + 1] ==Activity::num)
                {
                    std::swap(population_code[k][j], population_code[k][j + 1]);
                }
            }
        }
    }



    //对排序数组进行冒泡排序根据周期值
    for (int i =start_index+1; i <end_index; i++)
    {
        for (int j =start_index; j <end_index - i; j++)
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




void HGA::decode_forward3(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    for (int i =0; i < pop_size*2; i++)
    {
        rank_all[i] = i;
    }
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
            int act = population_code_backward[k][m] - 1;
            for (auto it : constration[act])
            {
                max_start = std::max(max_start, start[it - 1] +init->work[it-1]->duration);
            }

            int delay = 0;
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->duration+ delay; i++)
                {
                    if (resourcep[i][j] <init->work[act]->spend[j])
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
        for (int j = 0; j <Activity::rtype; j++)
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
            //更新基因值和解码周期值
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[k][i] = start[i];
            }
            //更新三维资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t <= max_span; t++)
                {
                    resource_three[k][t][j] = resourcep[t][j];
                }
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k < end_index; k++)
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



    //对排序数组进行冒泡排序根据周期值
    for (int i =1; i < pop_size*2; i++)
    {
        for (int j = 0; j < pop_size*2 - i; j++)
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



void HGA::decode_forward4(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    for (int i = 0; i < pop_size; i++)
    {
        rank_all[i] = i;
    }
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
            int act = population_code_backward[k][m] - 1;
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

        if (max_span < population_decode[k][0])
        {
            //更新基因值和解码周期值
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[k][i] = start[i];
            }
            population_decode[k][0] = max_span;
            //更新三维资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t <= max_span; t++)
                {
                    resource_three[k][t][j] = resourcep[t][j];
                }
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k < end_index; k++)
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



    //对排序数组进行冒泡排序根据周期值
    for (int i = 1; i < pop_size; i++)
    {
        for (int j = 0; j < pop_size - i; j++)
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

    //打印出来基因
    /*cout << endl;
    cout << "解码之后的基因为:" << endl;
    for (int i = 0; i < 50; i++)
    {
        cout << left << setw(2) << population_decode[rank_all[i]][N] << " " << endl;
    }*/
}


void HGA::FBI_change1(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,0, pop_size);
    decode_backward(init,constration,0, pop_size);
    decode_forward2(init,constration,0, pop_size);
}
void HGA::FBI_change2(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,pop_size, pop_size*2);
    decode_backward(init,constration,pop_size, pop_size*2);
    decode_forward3(init,constration,pop_size, pop_size*2);
}
void HGA::FBI_change3(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,0, neighbor_size);
    decode_backward(init,constration,0, neighbor_size);
    decode_forward2(init,constration,0, neighbor_size);
}
void HGA::FBI_change4(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,neighbor_size, pop_size);
    decode_backward(init,constration,neighbor_size, pop_size);
    decode_forward4(init,constration,neighbor_size, pop_size);
}



void HGA::peak_caculate1(Initialize *init)
{
    //先按照峰的阈值判断是否为峰,并将判断为峰的基因片段存储起来
    //阈值的左区间为0.75  右区间为0.9
    float peak_judge = static_cast<float>(rand() % 16) / 100 + 0.75;
    //然后判断单位时间里面的峰值是否满足阈值标准
    for (int k = 0; k < pop_size; k++)
    {
        bool flag =false; //用于判断是否连续的变量
        QVector<QVector<int>>v1;//记录k基因的二维峰
        QVector<int>v2;       //记录单个峰的基因片段
        for (int t = 0; t < population_decode[k][0]; t++)
        {
            //对于每一个时间点，计算资源占有率是否超过了阈值
            float sum_resource = 0;

            for (int j = 0; j < Activity::rtype; j++)
            {
                sum_resource += (static_cast<float>(resource_three[k][t][j])/Activity::resource[j]/Activity::rtype);
            }
            if ((1 - sum_resource) > peak_judge&&flag==true)
            {
               //先检测出在这个时间点发生的活动
                for (int i =1; i <Activity::num-1; i++)
                {
                    if (population_decode[k][i] <= t && t < population_decode[k][i] + init->work[i]->duration)
                    {
                        auto loc =std::find(v2.begin(), v2.end(), i + 1);
                        bool judge = true;
                        for (int m = 0; m <v1.size(); m++)
                        {
                            auto judge_num = std::find(v1[m].begin(), v1[m].end(), i + 1);
                            if (judge_num != v1[m].end())
                            {
                                judge = false;
                            }
                        }
                        if (loc == v2.end()&&judge)
                        {
                            v2.push_back(i + 1);
                        }
                    }
                }
            }
            else if ((1 - sum_resource) > peak_judge && flag == false)
            {
                flag = true;
                //先检测出在这个时间点发生的活动
                for (int i = 1; i < Activity::num - 1; i++)
                {
                    if (population_decode[k][i] <= t && t < population_decode[k][i] +init->work[i]->duration)
                    {
                        bool judge = true;
                        for (int m = 0; m < v1.size(); m++)
                        {
                            auto judge_num = std::find(v1[m].begin(), v1[m].end(), i + 1);
                            if (judge_num != v1[m].end())
                            {
                                judge = false;
                            }
                        }
                        if(judge)
                        {
                            v2.push_back(i + 1);
                        }
                    }
                }
            }
            else if((1 - sum_resource)<peak_judge&&flag==true)
            {
                flag = false;
                v1.push_back(v2);
                v2.clear();
            }
            else
            {
                continue;
            }
            if (v2.size()!= 0 && t ==population_decode[k][0] - 1)
            {
                v1.push_back(v2);
            }
        }
        peak.push_back(v1); //把v1加入到peak中
    }
    //把剩下的peak50-100的位置填充完整
    QVector<QVector<int>>v;
    v.clear();
    for (int i= pop_size; i < pop_size*2; i++)
    {
        peak.push_back(v);
    }
}




void HGA::peak_caculate2(Initialize *init,int start_index,int end_index)
{
    //先按照峰的阈值判断是否为峰,并将判断为峰的基因片段存储起来
    //阈值的左区间为0.75  右区间为0.9
    float peak_judge = static_cast<float>(rand() % 16) / 100 + 0.75;
    //然后判断单位时间里面的峰值是否满足阈值标准
    for (int k = start_index; k < end_index; k++)
    {
        bool flag = false; //用于判断是否连续的变量
        QVector<QVector<int>>v1;//记录k基因的二维峰
        QVector<int>v2;       //记录单个峰的基因片段
        for (int t = 0; t < population_decode[rank_all[k]][0]; t++)
        {
            //对于每一个时间点，计算资源占有率是否超过了阈值
            float sum_resource = 0;

            for (int j = 0; j < Activity::rtype; j++)
            {
                sum_resource += (static_cast<float>(resource_three[rank_all[k]][t][j]) / Activity::resource[j] / Activity::rtype);
            }
            if ((1 - sum_resource) > peak_judge && flag == true)
            {
                //先检测出在这个时间点发生的活动
                for (int i = 1; i < Activity::num - 1; i++)
                {
                    if (population_decode[rank_all[k]][i] <= t && t < population_decode[rank_all[k]][i] + init->work[i]->duration)
                    {
                        auto loc = std::find(v2.begin(), v2.end(), i + 1);
                        bool judge = true;
                        for (int m = 0; m < v1.size(); m++)
                        {
                            auto judge_num = std::find(v1[m].begin(), v1[m].end(), i + 1);
                            if (judge_num != v1[m].end())
                            {
                                judge = false;
                            }
                        }
                        if (loc == v2.end() && judge)
                        {
                            v2.push_back(i + 1);
                        }
                    }
                }
            }
            else if ((1 - sum_resource) > peak_judge && flag == false)
            {
                flag = true;
                //先检测出在这个时间点发生的活动
                for (int i = 1; i < Activity::num - 1; i++)
                {
                    if (population_decode[rank_all[k]][i] <= t && t < population_decode[rank_all[k]][i] +init->work[i]->duration)
                    {
                        bool judge = true;
                        for (int m = 0; m < v1.size(); m++)
                        {
                            auto judge_num = std::find(v1[m].begin(), v1[m].end(), i + 1);
                            if (judge_num != v1[m].end())
                            {
                                judge = false;
                            }
                        }
                        if (judge)
                        {
                            v2.push_back(i + 1);
                        }
                    }
                }
            }
            else if ((1 - sum_resource) < peak_judge && flag == true)
            {
                flag = false;
                v1.push_back(v2);
                v2.clear();
            }
            else
            {
                continue;
            }
            if (v2.size() != 0 && t == population_decode[rank_all[k]][0] - 1)
            {
                v1.push_back(v2);
            }
        }
        peak[rank_all[k]]=v1; //把v1加入到peak中
    }
}




void HGA::evolution_first(const QVector<QVector<int>>&constration)
{
    //峰值交叉  其中一个选用最好的  另一个随机选取
    int digit = 0;
    int mother = rank_all[digit];
    bool visit[500] = { false };
    //一共是找取25对
    int number = 0;
    int generate_num = pop_size;
    int father = rand() % pop_size;
    while (number < pop_size/2)
    {
        if(0<=mother&&mother< pop_size &&father>=0&&father< pop_size)
        {
            if (!visit[mother])
            {
                if (!visit[father] && father != mother)
                {
                    //进行峰值交叉操作
                    //生成儿子基因的操作
                    if (peak[father].size() != 0)
                    {
                        int start_index = 0;  //每个峰值开始对应的下标
                        for (int peak_num = 0; peak_num < peak[father].size(); peak_num++)  //对应每个峰
                        {
                            //先找到被安排的峰对应的最小序号
                            int min_index = 0;
                            for (int i = 0; i < Activity::num; i++)
                            {
                                auto flag = std::find(peak[father][peak_num].begin(), peak[father][peak_num].end(), population_code[father][i]);
                                if (flag != peak[father][peak_num].end())
                                {
                                    min_index = i;
                                    break;
                                }
                            }
                            //安排峰值之前的位置
                            int mother_index = 0;
                            while (start_index < min_index)
                            {
                                bool flag1 = true;  //安排活动列表是否存在
                                bool flag2 = true;  //峰值中间是否存在
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (population_code[mother][mother_index] == population_code[generate_num][i])
                                    {
                                        flag1 = false;
                                    }
                                }
                                for (int i = 0; i < peak[father].size(); i++)
                                {
                                    auto it = std::find(peak[father][i].begin(), peak[father][i].end(), population_code[mother][mother_index]);
                                    if (it != peak[father][i].end())
                                    {
                                        flag2 = false;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[generate_num][start_index++] = population_code[mother][mother_index++];
                                }
                                else
                                {
                                    mother_index++;
                                }
                            }
                            //安排该峰值列表对应的所有前驱活动是否已经安排了，没有安排的现在安排
                            QVector<int>v;  //先收集该峰值对应的所有前驱活动
                            v.clear();
                            for (int i = 0; i < peak[father][peak_num].size(); i++)
                            {
                                for (auto it : constration[peak[father][peak_num][i] - 1])
                                {
                                    auto at = std::find(v.begin(), v.end(), it);
                                    if (at == v.end())
                                    {
                                        v.push_back(it);
                                    }
                                }
                            }

                            for (auto it = v.begin(); it != v.end(); it++)
                            {
                                bool flag1 = true;
                                bool flag2 = true;
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (*it == population_code[generate_num][i])
                                    {
                                        flag1 = false;
                                        break;
                                    }
                                }
                                for (int i = 0; i < peak[father].size(); i++)
                                {
                                    auto at = std::find(peak[father][i].begin(), peak[father][i].end(), *it);
                                    if (at != peak[father][i].end())
                                    {
                                        flag2 = false;
                                        break;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[generate_num][start_index++] = *it;
                                }
                            }

                            //之后便把峰值对应的活动加进去
                            for (int i = 0; i < peak[father][peak_num].size(); i++)
                            {
                                population_code[generate_num][start_index++] = peak[father][peak_num][i];
                            }

                        }

                        //把剩余活动放入最后的峰的后面
                        int nums = start_index;
                        int mother_index = 0;
                        while (start_index < Activity::num)
                        {
                            bool flag = true;
                            for (int i = 0; i < nums; i++)
                            {
                                if (population_code[mother][mother_index] == population_code[generate_num][i])
                                {
                                    flag = false;
                                    break;
                                }
                            }
                            if (flag)
                            {
                                population_code[generate_num][start_index++] = population_code[mother][mother_index++];
                            }
                            else
                            {
                                mother_index++;
                            }
                        }
                    }
                    else
                    {
                        //如果父基因的峰值为空 ，则儿子完全克隆父基因
                        for (int i = 0; i < Activity::num; i++)
                        {
                            population_code[generate_num][i] = population_code[father][i];
                        }
                    }
                    generate_num++;
                    //子基因生成完毕

                    //生成女儿基因的操作
                    if (peak[mother].size() != 0)
                    {
                        int start_index = 0;  //每个峰值开始对应的下标
                        for (int peak_num = 0; peak_num < peak[mother].size(); peak_num++)  //对应每个峰
                        {
                            //先找到被安排的峰对应的最小序号
                            int min_index = 0;
                            for (int i = 0; i < Activity::num; i++)
                            {
                                auto flag = std::find(peak[mother][peak_num].begin(), peak[mother][peak_num].end(), population_code[mother][i]);
                                if (flag != peak[mother][peak_num].end())
                                {
                                    min_index = i;
                                    break;
                                }
                            }
                            //安排峰值之前的位置
                            int father_index = 0;
                            while (start_index < min_index)
                            {
                                bool flag1 = true;  //安排活动列表是否存在
                                bool flag2 = true;  //峰值中间是否存在
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (population_code[father][father_index] == population_code[generate_num][i])
                                    {
                                        flag1 = false;
                                    }
                                }
                                for (int i = 0; i < peak[mother].size(); i++)
                                {
                                    auto it = std::find(peak[mother][i].begin(), peak[mother][i].end(), population_code[father][father_index]);
                                    if (it != peak[mother][i].end())
                                    {
                                        flag2 = false;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[generate_num][start_index++] = population_code[father][father_index++];
                                }
                                else
                                {
                                    father_index++;
                                }
                            }
                            //安排该峰值列表对应的所有前驱活动是否已经安排了，没有安排的现在安排
                            QVector<int>v;  //先收集该峰值对应的所有前驱活动
                            v.clear();
                            for (int i = 0; i < peak[mother][peak_num].size(); i++)
                            {
                                for (auto it : constration[peak[mother][peak_num][i] - 1])
                                {
                                    auto at = std::find(v.begin(), v.end(), it);
                                    if (at == v.end())
                                    {
                                        v.push_back(it);
                                    }
                                }
                            }
                            for (auto it = v.begin(); it != v.end(); it++)
                            {
                                bool flag1 = true;
                                bool flag2 = true;
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (*it == population_code[generate_num][i])
                                    {
                                        flag1 = false;
                                        break;
                                    }
                                }
                                for (int i = 0; i < peak[mother].size(); i++)
                                {
                                    auto at = std::find(peak[mother][i].begin(), peak[mother][i].end(), *it);
                                    if (at != peak[mother][i].end())
                                    {
                                        flag2 = false;
                                        break;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[generate_num][start_index++] = *it;
                                }
                            }

                            //之后便把峰值对应的活动加进去
                            for (int i = 0; i < peak[mother][peak_num].size(); i++)
                            {
                                population_code[generate_num][start_index++] = peak[mother][peak_num][i];
                            }

                        }

                        //把剩余活动放入最后的峰的后面
                        int nums = start_index;
                        int father_index = 0;
                        while (start_index < Activity::num)
                        {
                            bool flag = true;
                            for (int i = 0; i < nums; i++)
                            {
                                if (population_code[father][father_index] == population_code[generate_num][i])
                                {
                                    flag = false;
                                    break;
                                }
                            }
                            if (flag)
                            {
                                population_code[generate_num][start_index++] = population_code[father][father_index++];
                            }
                            else
                            {
                                father_index++;
                            }
                        }
                    }
                    else
                    {
                        //如果母基因的峰的个数为零的话，女儿则完全克隆母亲
                        for (int i = 0; i < Activity::num; i++)
                        {
                            population_code[generate_num][i] = population_code[mother][i];
                        }
                    }
                    generate_num++;
                    //女儿基因生成完毕

                   //交叉完之后  更新下一次交叉需要的基因和已经迭代的次数
                    ++digit;
                    digit %= pop_size;
                    mother = rank_all[digit];
                    number++;
                    father = rand() % pop_size;
                    visit[mother] = visit[father] = true;
                }
                else
                {
                    father = rand() % pop_size;
                }
            }
            else
            {
                ++digit;
                digit %= pop_size;
                mother = rank_all[digit];
            }
        }
    }

    //之后对生成的新基因进行突变操作
    //进行突变操作
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num - 1; j++)
        {
            double  prob =static_cast<double>(rand() %100)/100;
            int numbers = 0;
            if (prob <mutation_pro)
            {
                for (auto at : constration[population_code[i][j + 1] - 1])
                {
                    if (population_code[i][j] == at)
                    {
                        break;
                    }
                    else
                    {
                        numbers++;
                    }
                }
                if (numbers == constration[population_code[i][j + 1] - 1].size())
                {
                    std::swap(population_code[i][j], population_code[i][j + 1]);
                }
            }
        }
    }
}



void HGA::evolution(const QVector<QVector<int>>&constration,int iteration,int generate_num,const int rand_index ,const int mution_start,const int mution_end)
{
    //峰值交叉  其中一个选用最好的  另一个随机选取
    int digit = 0;
    int mother = rank_all[digit];
    bool visit[1000] = { false };
    //一共是找取25对
    int number = 0;
    int father = rank_all[rand() % rand_index];
    while (number <iteration)
    {
        if (0 <= mother && mother < pop_size*2 && father >= 0 && father < pop_size*2)
        {
            if (!visit[mother])
            {
                if (!visit[father] && father != mother)
                {
                    //进行峰值交叉操作
                    //生成儿子基因的操作
                    if (peak[father].size() != 0)
                    {
                        int start_index = 0;  //每个峰值开始对应的下标
                        for (int peak_num = 0; peak_num < peak[father].size(); peak_num++)  //对应每个峰
                        {
                            //先找到被安排的峰对应的最小序号
                            int min_index = 0;
                            for (int i = 0; i < Activity::num; i++)
                            {
                                auto flag = std::find(peak[father][peak_num].begin(), peak[father][peak_num].end(), population_code[father][i]);
                                if (flag != peak[father][peak_num].end())
                                {
                                    min_index = i;
                                    break;
                                }
                            }
                            //安排峰值之前的位置
                            int mother_index = 0;
                            while (start_index < min_index)
                            {
                                bool flag1 = true;  //安排活动列表是否存在
                                bool flag2 = true;  //峰值中间是否存在
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (population_code[mother][mother_index] == population_code[rank_all[generate_num]][i])
                                    {
                                        flag1 = false;
                                    }
                                }
                                for (int i = 0; i < peak[father].size(); i++)
                                {
                                    auto it = std::find(peak[father][i].begin(), peak[father][i].end(), population_code[mother][mother_index]);
                                    if (it != peak[father][i].end())
                                    {
                                        flag2 = false;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[rank_all[generate_num]][start_index++] = population_code[mother][mother_index++];
                                }
                                else
                                {
                                    mother_index++;
                                }
                            }
                            //安排该峰值列表对应的所有前驱活动是否已经安排了，没有安排的现在安排
                            QVector<int>v;  //先收集该峰值对应的所有前驱活动
                            v.clear();
                            for (int i = 0; i < peak[father][peak_num].size(); i++)
                            {
                                for (auto it : constration[peak[father][peak_num][i] - 1])
                                {
                                    auto at = std::find(v.begin(), v.end(), it);
                                    if (at == v.end())
                                    {
                                        v.push_back(it);
                                    }
                                }
                            }

                            for (auto it = v.begin(); it != v.end(); it++)
                            {
                                bool flag1 = true;
                                bool flag2 = true;
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (*it == population_code[rank_all[generate_num]][i])
                                    {
                                        flag1 = false;
                                        break;
                                    }
                                }
                                for (int i = 0; i < peak[father].size(); i++)
                                {
                                    auto at = std::find(peak[father][i].begin(), peak[father][i].end(), *it);
                                    if (at != peak[father][i].end())
                                    {
                                        flag2 = false;
                                        break;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[rank_all[generate_num]][start_index++] = *it;
                                }
                            }

                            //之后便把峰值对应的活动加进去
                            for (int i = 0; i < peak[father][peak_num].size(); i++)
                            {
                                population_code[rank_all[generate_num]][start_index++] = peak[father][peak_num][i];
                            }

                        }

                        //把剩余活动放入最后的峰的后面
                        int nums = start_index;
                        int mother_index = 0;
                        while (start_index < Activity::num)
                        {
                            bool flag = true;
                            for (int i = 0; i < nums; i++)
                            {
                                if (population_code[mother][mother_index] == population_code[rank_all[generate_num]][i])
                                {
                                    flag = false;
                                    break;
                                }
                            }
                            if (flag)
                            {
                                population_code[rank_all[generate_num]][start_index++] = population_code[mother][mother_index++];
                            }
                            else
                            {
                                mother_index++;
                            }
                        }
                    }
                    else
                    {
                        //如果父基因的峰值为空 ，则儿子完全克隆父基因
                        for (int i = 0; i < Activity::num; i++)
                        {
                            population_code[rank_all[generate_num]][i] = population_code[father][i];
                        }
                    }
                    generate_num++;
                    //子基因生成完毕

                    //生成女儿基因的操作
                    if (peak[mother].size() != 0)
                    {
                        int start_index = 0;  //每个峰值开始对应的下标
                        for (int peak_num = 0; peak_num < peak[mother].size(); peak_num++)  //对应每个峰
                        {
                            //先找到被安排的峰对应的最小序号
                            int min_index = 0;
                            for (int i = 0; i < Activity::num; i++)
                            {
                                auto flag = std::find(peak[mother][peak_num].begin(), peak[mother][peak_num].end(), population_code[mother][i]);
                                if (flag != peak[mother][peak_num].end())
                                {
                                    min_index = i;
                                    break;
                                }
                            }
                            //安排峰值之前的位置
                            int father_index = 0;
                            while (start_index < min_index)
                            {
                                bool flag1 = true;  //安排活动列表是否存在
                                bool flag2 = true;  //峰值中间是否存在
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (population_code[father][father_index] == population_code[rank_all[generate_num]][i])
                                    {
                                        flag1 = false;
                                    }
                                }
                                for (int i = 0; i < peak[mother].size(); i++)
                                {
                                    auto it = std::find(peak[mother][i].begin(), peak[mother][i].end(), population_code[father][father_index]);
                                    if (it != peak[mother][i].end())
                                    {
                                        flag2 = false;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[rank_all[generate_num]][start_index++] = population_code[father][father_index++];
                                }
                                else
                                {
                                    father_index++;
                                }
                            }
                            //安排该峰值列表对应的所有前驱活动是否已经安排了，没有安排的现在安排
                            QVector<int>v;  //先收集该峰值对应的所有前驱活动
                            v.clear();
                            for (int i = 0; i < peak[mother][peak_num].size(); i++)
                            {
                                for (auto it : constration[peak[mother][peak_num][i] - 1])
                                {
                                    auto at = std::find(v.begin(), v.end(), it);
                                    if (at == v.end())
                                    {
                                        v.push_back(it);
                                    }
                                }
                            }
                            for (auto it = v.begin(); it != v.end(); it++)
                            {
                                bool flag1 = true;
                                bool flag2 = true;
                                for (int i = 0; i < start_index; i++)
                                {
                                    if (*it == population_code[rank_all[generate_num]][i])
                                    {
                                        flag1 = false;
                                        break;
                                    }
                                }
                                for (int i = 0; i < peak[mother].size(); i++)
                                {
                                    auto at = std::find(peak[mother][i].begin(), peak[mother][i].end(), *it);
                                    if (at != peak[mother][i].end())
                                    {
                                        flag2 = false;
                                        break;
                                    }
                                }
                                if (flag1 && flag2)
                                {
                                    population_code[rank_all[generate_num]][start_index++] = *it;
                                }
                            }

                            //之后便把峰值对应的活动加进去
                            for (int i = 0; i < peak[mother][peak_num].size(); i++)
                            {
                                population_code[rank_all[generate_num]][start_index++] = peak[mother][peak_num][i];
                            }

                        }

                        //把剩余活动放入最后的峰的后面
                        int nums = start_index;
                        int father_index = 0;
                        while (start_index < Activity::num)
                        {
                            bool flag = true;
                            for (int i = 0; i < nums; i++)
                            {
                                if (population_code[father][father_index] == population_code[rank_all[generate_num]][i])
                                {
                                    flag = false;
                                    break;
                                }
                            }
                            if (flag)
                            {
                                population_code[rank_all[generate_num]][start_index++] = population_code[father][father_index++];
                            }
                            else
                            {
                                father_index++;
                            }
                        }
                    }
                    else
                    {
                        //如果母基因的峰的个数为零的话，女儿则完全克隆母亲
                        for (int i = 0; i < Activity::num; i++)
                        {
                            population_code[rank_all[generate_num]][i] = population_code[mother][i];
                        }
                    }
                    generate_num++;
                    //女儿基因生成完毕

                   //交叉完之后  更新下一次交叉需要的基因和已经迭代的次数
                    ++digit;
                    digit %= rand_index;
                    mother = rank_all[digit];
                    number++;
                    father =rank_all[rand() % rand_index];
                    visit[mother] = visit[father] = true;
                }
                else
                {
                    father = rank_all[rand() % rand_index];
                }
            }
            else
            {
                ++digit;
                digit %= rand_index;
                mother = rank_all[digit];
            }
        }
    }

    //之后对生成的新基因进行突变操作
    //进行突变操作
    for (int i = mution_start; i <mution_end; i++)
    {
        for (int j = 0; j < Activity::num - 1; j++)
        {
            double prob =static_cast<double>(rand() % 100)/100;
            int numbers = 0;
            if (prob < mutation_pro)
            {
                for (auto at : constration[population_code[rank_all[i]][j + 1] - 1])
                {
                    if (population_code[rank_all[i]][j] == at)
                    {
                        break;
                    }
                    else
                    {
                        numbers++;
                    }
                }
                if (numbers == constration[population_code[rank_all[i]][j + 1] - 1].size())
                {
                    std::swap(population_code[rank_all[i]][j], population_code[rank_all[i]][j + 1]);
                }
            }
        }
    }
}





void HGA::the_two_phase(Initialize *init,const QVector<QVector<int>>&constration)
{
    //先存储最优秀的个体并创造邻居种群
    int excellent_code[500];
    for (int i = 0; i < Activity::num; i++)
    {
        excellent_code[i] = population_code[rank_all[0]][i];
    }

    //创建邻居种群  种群大小
    float pro_num = 1 - static_cast<float>(20)/ Activity::num;
    int population_num = 0;
    while (population_num < neighbor_size)
    {
        double random_num = static_cast<float>(rand() % 100)/100;
        int digit = 0; //创建活动的数量
        int excellent_index = 0;
        //采用基于后悔有偏LFT的方法创建种群 并且固定a=1
        QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
        QVector<int> v1;
        while(digit<Activity::num)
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
            if (random_num < pro_num)
            {
                bool flag;
                do
                {
                    flag = true;
                    for (int i = 0; i < digit; i++)
                    {
                        if (excellent_code[excellent_index] == population_code[population_num][i])
                        {
                            flag = false;
                        }
                    }
                    if (!flag)
                    {
                        excellent_index++;
                    }
                } while (!flag);
                population_code[population_num][digit++] = excellent_code[excellent_index];
                flag2 = excellent_code[excellent_index];
            }
            else
            {
                //基于有偏随机抽样
                if (number == 1)
                {
                    population_code[population_num][digit++] = v1[0];
                    flag2 = v1[0];
                }
                else
                {
                    int array[1000] = { 0 };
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
                        population_code[population_num][digit++] = v1[0];
                        flag2 = v1[0];
                    }
                    else
                    {
                        for (int i = 1; i < number; i++)
                        {
                            array[i] += array[i - 1];
                            if (pro_n < array[i])
                            {
                                population_code[population_num][digit++] = v1[i];
                                flag2 = v1[i];
                                break;
                            }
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
        population_num++;
    }

    //创建完成之后进行迭代邻居种群搜索
    for (int i = 0; i < pop_size; i++)
    {
        rank_all[i] = i;
    }
    FBI_change3(init,constration);
    for (; current_iteration < iteration_time_2+iteration_time_1; ++current_iteration)
    {
        peak_caculate2(init,0, neighbor_size);
        evolution(constration,(pop_size-neighbor_size)/2, neighbor_size, neighbor_size, neighbor_size, pop_size);
        FBI_change4(init,constration);
    }

}
