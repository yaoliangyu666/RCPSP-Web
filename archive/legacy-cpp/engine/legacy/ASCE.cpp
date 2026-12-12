#include "ASCE.h"



int ASCE::get_bar_value()
{

    return 100*(current_iteration)/iteration_num;

}

void ASCE::set_parameters()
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



QString ASCE::get_current_text()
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




void ASCE::run(Initialize *init)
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
    init_population(init,constration);
    FBI_first(init,constration);
    for(;current_iteration<iteration_num;current_iteration++)
    {
        evolution(constration,prority_decode, random_decode, rank_all, current_iteration);
        FBI(init,constration);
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












void ASCE::caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration)  //计算关键路径和LFT
{
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    //无资源约束生成关键路径
    QVector<int> v1;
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
                    result = std::max(result, (start[at - 1] + init->work[at-1]->duration));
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
    }*/
    //1号虚拟活动是最大的时间也是关键路径上面不可缺少的活动
    //计算每个活动的LFT
    std::queue<int> q;
    int path[500] = { 0 };
    q.push(0);
    LFT[0] = start[0];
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
            }
            else
            {
                LFT[it - 1] = LFT[temp] - init->work[temp]->duration;
                q.push(it - 1);
                path[it - 1] = 1;
            }
        }
    }
     //打印每个活动的LFT
    /*for (int i = 0; i < num; i++)
    {
        cout << LFT[i] << " ";
    }*/
}




void ASCE::init_population(Initialize *init,const QVector<QVector<int>>&constration)  //建立种群基因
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
            int number = v1.size();
            int flag2 = 0;
            if (number== 1)
            {
                population_code[k][digit++] = v1[0];
                flag2 = v1[0];
            }
            else
            {
                for (auto it : v1)
                {
                    for (auto at : v1)
                        pj[it - 1] = std::max(pj[it - 1], LFT[at - 1] - LFT[it - 1]);
                }
                int sumpj = 0;
                for (auto it : v1)
                {
                    sumpj += (pj[it - 1] + 1);
                }
                float pro_array[500] = { 0 };
                for (int i=0;i<number;i++)
                {
                    pro_array[i] = static_cast<float>(pj[v1[i] - 1] + 1) / sumpj;
                }
                float random_num = static_cast<float>(rand() % 100)/100;

                if (random_num < pro_array[0])
                {
                    population_code[k][digit++] = v1[0];
                    flag2 = v1[0];
                }
                else
                {
                    for (int i = 1; i <number; i++)
                    {
                        pro_array[i] += pro_array[i - 1];
                        if (random_num < pro_array[i])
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
                for (auto it=v1.begin();it!=v1.end();)
                {
                    if (flag2 == *it)
                    {
                        it=v1.erase(it);
                        break;
                    }
                    else
                    {
                        it++;
                    }
                }
        }
    }
    //打印出来基因
    /*for (int i = 0; i < 60; i++)
    {
        for (int j = 0; j < num; j++)
        {
            cout << population_code[i][j] << " ";
        }
        cout << endl;
     }*/
    for (int i = 0; i < pop_size; i++)
    {
        rank_all[i] = i;
    }
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }
}




void ASCE::decode_forward1(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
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
                max_start = std::max(max_start, start[it - 1] +init->work[it-1]->duration);
            }

            int delay = 0;
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->spend[j] + delay; i++)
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

    //对排序数组进行冒泡排序根据周期值
    /*for (int i = 1; i < 50; i++)
    {
        for (int j = 0; j < 50-i; j++)
        {
            if (population_decode[rank_all[j]][N] > population_decode[rank_all[j + 1]][N])
            {
                swap(rank_all[j], rank_all[j + 1]);
            }
        }
    }*/

    //打印出来基因
    /*cout << endl;
    cout << "解码之后的基因为:" << endl;
    for (int i = 0; i <50; i++)
    {
        cout << left << setw(2) << population_decode[rank_all[i]][N] << " " << endl;
    }*/
}



void ASCE::decode_backward(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{
    if (Activity::num >= 1 && Activity::num <= 502) //判定num的数值是否符合要求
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
                    max_start =std::min(max_start, start[it - 1] - init->work[act]->duration);
                }

                int delay = 0;
            Flag1:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start +init->work[act]->duration- delay; i++)
                        {
                            if (resourcep[i][j] < init->work[act]->spend[j])
                            {
                                delay += (max_start +init->work[act]->duration- delay - i);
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
                        for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                        {
                            resourcep[i][j] -= init->work[act]->spend[j];
                        }
                    }

                }
            }


            /*if (start[num - 1]>= 30)
            {
                cout << "向后调度完成+1" << endl;
                for (int i = 0; i < num; i++)
                {
                    cout << left << setw(4) << start[i];
                }
                population_decode_backward[k][N] = abs(start[0] - start[num - 1]);
                cout << endl;
            }
            else
            {
                cout << "退化了！" << endl;
                population_decode_backward[k][N] = abs(start[0] - start[num - 1]);
            }*/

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
}



void ASCE::decode_forward2(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{

    //根据解码基因对种群进行串行解码调度
    bool visit[1000] = { false }; //对改进的活动进行AL解码 没有改进的就不进行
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
                for (int i = (max_start + delay); i < max_start +init->work[act]->duration+ delay; i++)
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

        if (max_span < population_decode[rank_all[k]][0])
        {
            visit[rank_all[k]] = true;
            //更新基因值和解码周期值
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[rank_all[k]][i] = start[i];
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k < end_index; k++)
    {
        if (visit[rank_all[k]])
        {
            for (int i = 1; i < Activity::num; i++)
            {
                for (int j = 0; j < Activity::num - i; j++)
                {
                    if (population_decode[rank_all[k]][population_code[rank_all[k]][j] - 1] > population_decode[rank_all[k]][population_code[rank_all[k]][j + 1] - 1])
                    {
                        std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
                    }
                    else if (population_decode[rank_all[k]][population_code[rank_all[k]][j] - 1] == population_decode[rank_all[k]][population_code[rank_all[k]][j + 1] - 1] && population_code[rank_all[k]][j + 1] == Activity::num)
                    {
                        std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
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

    //对所有的基因解码后进行排序
    for (int i = 0; i <pop_size; i++)
    {
        rank_all[i] = i;
    }

    //对排序数组进行冒泡排序根据周期值
    for (int i = 1; i <pop_size; i++)
    {
        for (int j = 0; j <pop_size - i; j++)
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

    //打印出来基因
    /*cout << endl;
    cout << "解码之后的基因为:" << endl;
    for (int i = 0; i < 50; i++)
    {
        cout << left << setw(2) << population_decode[rank_all[i]][N] << " " << endl;
    }*/
}


void ASCE::decode_forward3(Initialize *init,const QVector<QVector<int>>&constration,int start_index, int end_index)
{

    //根据解码基因对种群进行串行解码调度
    bool visit[1000] = { false }; //对改进的活动进行AL解码 没有改进的就不进行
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
                for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                {
                    resourcep[i][j] -=init->work[act]->spend[j];
                }
            }

        }
        }

        if (max_span < population_decode[rank_all[k]][0])
        {
            //更新基因值和解码周期值
            visit[rank_all[k]] = true;
            for (int i = 0; i < Activity::num; i++)
            {
                population_decode[rank_all[k]][i] = start[i];
            }
        }
    }

    //对前后调度改进过的种群进行排序


    //使用冒泡排序进行排序
    for (int k = start_index; k < end_index; k++)
    {
        if (visit[rank_all[k]])
        {
            for (int i = 1; i < Activity::num; i++)
            {
                for (int j = 0; j < Activity::num - i; j++)
                {
                    if (population_decode[rank_all[k]][population_code[rank_all[k]][j] - 1] > population_decode[rank_all[k]][population_code[rank_all[k]][j + 1] - 1])
                    {
                        std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
                    }
                    else if (population_decode[rank_all[k]][population_code[rank_all[k]][j] - 1] == population_decode[rank_all[k]][population_code[rank_all[k]][j + 1] - 1] && population_code[rank_all[k]][j + 1] == Activity::num)
                    {
                        std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
                    }
                }
            }
        }
        else
        {
            continue;
        }
    }



    for (int i = 0; i < pop_size; i++)
    {
        rank_all[i] = i;
    }

    //对排序数组进行冒泡排序根据周期值
    for (int i = 1; i < pop_size; i++)
    {
        for (int j = 0; j < pop_size - i; j++)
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

    //打印出来基因
    /*cout << endl;
    cout << "解码之后的基因为:" << endl;
    for (int i = 0; i < 50; i++)
    {
        cout << left << setw(2) << population_decode[rank_all[i]][N] << " " << endl;
    }*/
}



void ASCE::FBI_first(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,0, pop_size);
    decode_backward(init,constration,0, pop_size);
    decode_forward2(init,constration,0, pop_size);
}

void ASCE::FBI(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(init,constration,pop_size/10, pop_size);
    decode_backward(init,constration,pop_size/10, pop_size);
    decode_forward3(init,constration,pop_size/10, pop_size);
}




void ASCE::evolution(const QVector<QVector<int>>&constration,QVector<int>&v3,QVector<int>&v4, int rank[],int gen)
{


    //把上次的先清理掉
    v3.clear();
    v4.clear();
    //排序完成之后把最优秀的10%进行存储到priority_decode中
    for (int i = 0; i < pop_size/10; i++)
    {
        v3.push_back(rank[i]);
    }
    //把最劣质的10%存储在random_decode中
    for (int i = pop_size- pop_size/10; i < pop_size; i++)
    {
        v4.push_back(rank[i]);
    }
    //进行两点交叉的操作
    for (int i = pop_size/10; i < pop_size- pop_size/10; i++)
    {
        //对优先级基因进行交叉
        float number = static_cast<float>(rand() % 100) / 100;
        if (number > 0.2) //进行交叉操作
        {
            //先设置随机点 q1 和 q2
          FLAG:
            int q1 = rand() % (Activity::num - 2) + 1;
            int q2 = rand() % (Activity::num - 2) + 1;
            int mother = rank[rand() % pop_size/10];
            int father = rank[i];
            int temp[1000] = { 0 }; //设置临时数组
            if (q1>=q2)
            {
                goto FLAG;
            }
            else
            {
                //0-q1 属于mother的基因
                for (int m = 0; m < q1; m++)
                {
                    temp[m] = population_code[mother][m];
                }

                // father 的0 -  J 不属于temp的基因
                   int numbers = q1;
                    for (int n = 0; n < Activity::num; n++)
                    {
                        int time1 = 0;
                        for (int k = 0; k < q1; k++)
                        {
                            if (population_code[father][n] == temp[k])
                                break;
                            else
                            {
                                time1++;
                            }
                            if (time1 == q1)
                            {
                                temp[numbers++] = population_code[father][n];
                            }
                        }
                        if (numbers == q2)
                            break;
                    }

                    //把mother中剩余的基因放回temp中
                    for (int m =q1; m < Activity::num; m++)
                    {
                        int time2 = 0;
                        for (int n = 0; n < q2; n++)
                        {
                            if (population_code[mother][m] == temp[n])
                                break;
                            else
                            {
                                time2++;
                            }
                            if (time2 == q2)
                            {
                                temp[numbers++] = population_code[mother][m];
                            }
                        }
                    }
                    //最后把temp中的替换到father中

                    for (int m = 0; m < Activity::num; m++)
                    {
                        population_code[father][m] = temp[m];
                    }

            }
        }
    }

    //最底部百分之10的基因进行随机生成

    for (auto at:v4)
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

            //基于概率进行度轮盘安排活动 相同概率

            int flag2 = v1[rand()%(v1.size())];
            population_code[at][digit++] = flag2;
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

    //突变操作 基于线性概率递减的变化
    float mprob = 0.1;
    mprob *= (static_cast<float>(iteration_num- gen) / (iteration_num));

    for (int m = pop_size/10; m < pop_size-pop_size/10; m++)
    {
        //寻找突变的基因点
        for (int n = 1; n < Activity::num - 1; n++)
        {
            float odds = static_cast<float>(rand() % 100) / 100;
            if (odds < mprob)
            {
                //在n点开始突变
                //先算n点活动的前驱最晚位置
                int time1 = 0;
                for (auto it : constration[population_code[rank[m]][n] - 1])
                {
                    for(int i=0;i<Activity::num;i++)
                    {
                        if (population_code[rank[m]][i] == it)
                            time1 = std::max(time1, i);
                    }
                 }

                //再算n点活动后继的最早位置
                int time2 =Activity::num;
                QVector<int> succeed;
                for (int i = 0; i < Activity::num; i++)
                {
                    for (auto it : constration[i])
                    {
                        if (it == population_code[rank[m]][n])
                        {
                            succeed.push_back(i + 1);
                            break;
                        }
                    }
                }
                //寻找后继在数组中的最早位置
                for (auto it : succeed)
                {
                    for (int i = 0; i < Activity::num; i++)
                    {
                        if (it == population_code[rank[m]][i])
                        {
                            time2 = std::min(time2, i);
                        }
                    }
                }
                //n必定在time1<n<time2
                //然后进行突变
                if ((time2 - time1) == 2)
                {
                    continue;
                }
                else
                {
                  FLAG2:	int insert_location = rand() % (time2 - time1 - 1) + (time1 + 1);
                    if (n != insert_location)
                    {
                        if (n < insert_location)
                        {
                            int temp = population_code[rank[m]][n];
                            for (int i =n; i<insert_location; i++)
                            {
                                population_code[rank[m]][i] = population_code[rank[m]][i + 1];
                            }
                            population_code[rank[m]][insert_location] = temp;
                        }
                        else
                        {
                            int temp = population_code[rank[m]][n];
                            for (int i = n; i > insert_location; i--)
                            {
                                population_code[rank[m]][i] = population_code[rank[m]][i - 1];
                            }
                            population_code[rank[m]][insert_location] = temp;
                        }
                    }
                    else
                    {
                        goto FLAG2;
                    }
                }
                break;
            }
        }
    }
}


