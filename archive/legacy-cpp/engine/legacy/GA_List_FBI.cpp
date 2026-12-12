#include "GA_List_FBI.h"

int GA_List_FBI::get_bar_value()
{
    return 100*(current_iteration)/iteration_num;
}

void GA_List_FBI::set_parameters()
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
    muta_pro->setText(QString::number(mutation_pro));
    QLabel*text3=new QLabel("突变概率");
    text3->setAlignment(Qt::AlignCenter);
    text3->setMinimumWidth(200);
    layout->addRow(text3,muta_pro);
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
    mutation_pro=muta_pro->text().toDouble();

}

void GA_List_FBI::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
    //计算一下max_duration
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }



    //进行运行
    init_population(constration);
    FBI_first(init,constration);
    first_evolution(constration);
    FBI(init,constration);
    for(;current_iteration<iteration_num;++current_iteration)
    {
        evolution(constration);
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


QString GA_List_FBI::get_current_text()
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



void GA_List_FBI::init_population(const QVector<QVector<int>>&constration)  //建立种群基因
{

    //使用资源无约束的串行调度方案
    //cout <<endl<<"种群基因为：" << endl;
    for (int k = 0; k < pop_size; k++)
    {
        //无资源约束生成关键路径
        QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
        std::vector<int> v1;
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


    for (int i = 0; i < pop_size*2; i++)
    {
        rank_all[i] = i;
    }

}


void GA_List_FBI::decode_forward1(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration)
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
                for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                {
                    resourcep[i][j] -= init->work[act]->spend[j];
                }
            }

        }
        }
    }


}


void GA_List_FBI::decode_backward(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration)
{
    if (Activity::num >= 1 && Activity::num <= 122) //判定num的数值是否符合要求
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
}


void GA_List_FBI::decode_forward2(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration)
{

    //根据解码基因对种群进行串行解码调度
    bool visit[500] = { false }; //对改进的活动进行AL解码 没有改进的就不进行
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
                for (int i = (max_start + delay); i < max_start +init->work[act]->duration + delay; i++)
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
        if(visit[rank_all[k]])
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


}


void GA_List_FBI::decode_forward3(int start_index, int end_index,Initialize *init,const QVector<QVector<int>>&constration)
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
                for (int i = max_start; i < max_start +init->work[act]->duration; i++)
                {
                    resourcep[i][j] -= init->work[act]->spend[j];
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
        if(visit[rank_all[k]])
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

    for (int i = 0; i < pop_size*2; i++)
    {
        rank_all[i] = i;
    }

    //对排序数组进行冒泡排序根据周期值
    for (int i = 1; i < pop_size*2; i++)
    {
        for (int j = 0; j < pop_size*2 - i; j++)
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


void GA_List_FBI::FBI_first(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(0, pop_size,init,constration);
    decode_backward(0, pop_size,init,constration);
    decode_forward2(0, pop_size,init,constration);
}


void GA_List_FBI::FBI(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_forward1(pop_size, pop_size*2,init,constration);
    decode_backward(pop_size, pop_size*2,init,constration);
    decode_forward3(pop_size, pop_size*2,init,constration);
}



void GA_List_FBI::first_evolution(const QVector<QVector<int>>&constration)
{
    //进行两点交叉的操作
    int generation_num = pop_size;
    for (int i = 0; i < pop_size/2; i++)
    {
    FLAG:
        int mother = rand() % pop_size;
        int father = rand() % pop_size;
        //对优先级基因进行交叉
        //先设置随机点 q1 和 q2
        int q1 = rand() % (Activity::num - 2) + 1;
        int q2 = rand() % (Activity::num - 2) + 1;
        if (mother >= 0 && mother < pop_size && father >= 0 && father < pop_size && q1 >= 0 && q2 >= 0)
        {
            if ((mother != father) && (q1 < q2))
            {
                //0-q1 属于mother的基因
                for (int m = 0; m < q1; m++)
                {
                    population_code[generation_num][m] = population_code[mother][m];
                }

                // father 的0 -  J 不属于temp的基因
                int numbers = q1;
                for (int n = 0; n < Activity::num; n++)
                {
                    int time1 = 0;
                    for (int k = 0; k < q1; k++)
                    {
                        if (population_code[father][n] == population_code[generation_num][k])
                            break;
                        else
                        {
                            time1++;
                        }
                        if (time1 == q1)
                        {
                            population_code[generation_num][numbers++] = population_code[father][n];
                        }
                    }
                    if (numbers == q2)
                        break;
                }

                //把mother中剩余的基因放回temp中
                for (int m = q1; m < Activity::num; m++)
                {
                    int time2 = 0;
                    for (int n = 0; n < q2; n++)
                    {
                        if (population_code[mother][m] == population_code[generation_num][n])
                            break;
                        else
                        {
                            time2++;
                        }
                        if (time2 == q2)
                        {
                            population_code[generation_num][numbers++] = population_code[mother][m];
                        }
                    }
                }
                generation_num++;

                //0-q1 属于father的基因
                for (int m = 0; m < q1; m++)
                {
                    population_code[generation_num][m] = population_code[father][m];
                }

                // mother 的0 -  J 不属于temp的基因
                numbers = q1;
                for (int n = 0; n < Activity::num; n++)
                {
                    int time1 = 0;
                    for (int k = 0; k < q1; k++)
                    {
                        if (population_code[mother][n] == population_code[generation_num][k])
                            break;
                        else
                        {
                            time1++;
                        }
                        if (time1 == q1)
                        {
                            population_code[generation_num][numbers++] = population_code[mother][n];
                        }
                    }
                    if (numbers == q2)
                        break;
                }

                //把father中剩余的基因放回
                for (int m = q1; m < Activity::num; m++)
                {
                    int time2 = 0;
                    for (int n = 0; n < q2; n++)
                    {
                        if (population_code[father][m] == population_code[generation_num][n])
                            break;
                        else
                        {
                            time2++;
                        }
                        if (time2 == q2)
                        {
                            population_code[generation_num][numbers++] = population_code[father][m];
                        }
                    }
                }
                generation_num++;

            }
            else
            {
                goto FLAG;
            }
        }
    }

    //进行突变操作
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num - 1; j++)
        {
            int numbers = 0;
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
                double prob =static_cast<double>(rand() % 100)/100;
                if (prob <mutation_pro)
                {
                    int temp = population_code[i][j + 1];
                    population_code[i][j + 1] = population_code[i][j];
                    population_code[i][j] = temp;
                }
            }
        }
    }
}


void GA_List_FBI::evolution(const QVector<QVector<int>>&constration)
{
    //进行两点交叉的操作
    int generation_num = pop_size;
    for (int i = 0; i < pop_size/2; i++)
    {
    FLAG:
        int mother = rank_all[rand() % pop_size];
        int father = rank_all[rand() % pop_size];
        //对优先级基因进行交叉
        //先设置随机点 q1 和 q2
        int q1 = rand() % (Activity::num - 2) + 1;
        int q2 = rand() % (Activity::num - 2) + 1;
        if ((mother != father) && (q1 < q2))
        {
            //0-q1 属于mother的基因
            for (int m = 0; m < q1; m++)
            {
                population_code[rank_all[generation_num]][m] = population_code[mother][m];
            }

            // father 的0 -  J 不属于temp的基因
            int numbers = q1;
            for (int n = 0; n < Activity::num; n++)
            {
                int time1 = 0;
                for (int k = 0; k < q1; k++)
                {
                    if (population_code[father][n] == population_code[rank_all[generation_num]][k])
                        break;
                    else
                    {
                        time1++;
                    }
                    if (time1 == q1)
                    {
                        population_code[rank_all[generation_num]][numbers++] = population_code[father][n];
                    }
                }
                if (numbers == q2)
                    break;
            }

            //把mother中剩余的基因放回temp中
            for (int m = q1; m < Activity::num; m++)
            {
                int time2 = 0;
                for (int n = 0; n < q2; n++)
                {
                    if (population_code[mother][m] == population_code[rank_all[generation_num]][n])
                        break;
                    else
                    {
                        time2++;
                    }
                    if (time2 == q2)
                    {
                        population_code[rank_all[generation_num]][numbers++] = population_code[mother][m];
                    }
                }
            }
            generation_num++;

            //0-q1 属于father的基因
            for (int m = 0; m < q1; m++)
            {
                population_code[rank_all[generation_num]][m] = population_code[father][m];
            }

            // mother 的0 -  J 不属于temp的基因
            numbers = q1;
            for (int n = 0; n < Activity::num; n++)
            {
                int time1 = 0;
                for (int k = 0; k < q1; k++)
                {
                    if (population_code[mother][n] == population_code[rank_all[generation_num]][k])
                        break;
                    else
                    {
                        time1++;
                    }
                    if (time1 == q1)
                    {
                        population_code[rank_all[generation_num]][numbers++] = population_code[mother][n];
                    }
                }
                if (numbers == q2)
                    break;
            }

            //把father中剩余的基因放回
            for (int m = q1; m < Activity::num; m++)
            {
                int time2 = 0;
                for (int n = 0; n < q2; n++)
                {
                    if (population_code[father][m] == population_code[rank_all[generation_num]][n])
                        break;
                    else
                    {
                        time2++;
                    }
                    if (time2 == q2)
                    {
                        population_code[rank_all[generation_num]][numbers++] = population_code[father][m];
                    }
                }
            }
            generation_num++;

        }
        else
        {
            goto FLAG;
        }
    }

    //进行突变操作
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num - 1; j++)
        {
            int numbers = 0;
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
                double prob =static_cast<double>(rand() % 100)/100;
                if (prob <mutation_pro)
                {
                    int temp = population_code[rank_all[i]][j + 1];
                    population_code[rank_all[i]][j + 1] = population_code[rank_all[i]][j];
                    population_code[rank_all[i]][j] = temp;
                }
            }
        }
    }
}
