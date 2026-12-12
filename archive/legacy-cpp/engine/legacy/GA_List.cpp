#include "GA_List.h"


int GA_List::get_bar_value()
{
    return 100*(current_iteration)/iteration_num;
}

void GA_List::set_parameters()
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



QString GA_List::get_current_text()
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




void GA_List::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    //进行运行
    init_population(constration);
    first_evolution(constration);
    decode_first(init,constration);
    for(;current_iteration<iteration_num;++current_iteration)
    {
        evolution(constration);
        decode(init,constration);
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

void GA_List::init_population(const QVector<QVector<int>>&constration)  //建立种群基因
{

    //使用资源无约束的串行调度方案
    //cout <<endl<<"种群基因为：" << endl;
    for (int k = 0; k < pop_size; k++)
    {
        //无资源约束生成关键路径
        QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
        QVector<int> v1;
        v1.clear();;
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
    //打印出来基因
    /*for (int i = 0; i < 40; i++)
    {
        for (int j = 0; j < num; j++)
        {
            cout << population_code[i][j] << " ";
        }
        cout << endl;
     }*/
}


void GA_List::first_evolution(const QVector<QVector<int>>&constration)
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
                if (prob < mutation_pro)
                {
                    int temp = population_code[i][j + 1];
                    population_code[i][j + 1] = population_code[i][j];
                    population_code[i][j] = temp;
                }
            }
        }
    }
}

void GA_List::decode_first(Initialize *init,const QVector<QVector<int>>&constration)
{
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }

    for (int i = 0; i < pop_size*2; i++)
    {
        rank_all[i] = i;
    }

    //对种群进行串行解码调度
    for (int k = 0; k < pop_size * 2; k++)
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
            int act = population_code[k][m] - 1;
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
                    if (resourcep[i][j] <init->work[act]->spend[j])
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
    for (int i = 1; i < pop_size * 2; i++)
    {
        for (int j = 0; j < pop_size * 2 - i; j++)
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
    for (int i = 0; i < 80; i++)
    {
        for (int j = 0; j < num; j++)
        {
            cout << left << setw(2) << population_decode[i][j] << " ";
        }
        cout << endl;
    }*/
}

void GA_List::evolution(const QVector<QVector<int>>&constration)
{
    //进行两点交叉的操作
    int generation_num = pop_size;
    for (int i = 0; i < pop_size/2; i++)
    {
    FLAG:
        int mother = rank_all[rand() % pop_size ];
        int father = rank_all[rand() % pop_size ];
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
    for (int i = pop_size; i < pop_size * 2; i++)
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
                double prob = static_cast<double>(rand() % 100) / 100;
                if (prob < mutation_pro)
                {
                    int temp = population_code[rank_all[i]][j + 1];
                    population_code[rank_all[i]][j + 1] = population_code[rank_all[i]][j];
                    population_code[rank_all[i]][j] = temp;
                }
            }
        }
    }
}

void GA_List::decode(Initialize *init,const QVector<QVector<int>>&constration)
{

    //对种群进行串行解码调度
    for (int k = pop_size; k < pop_size*2; k++)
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
                    if (resourcep[i][j] <init->work[act]->spend[j])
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
                    resourcep[i][j] -=init->work[act]->spend[j];
                }
            }

        }
        }

    }


    //对排序数组进行冒泡排序根据周期值
    for (int i = 1; i < pop_size*2; i++)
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

    //打印出来基因
    //cout << endl;
    //cout << "解码之后的基因为:" << endl;
    //for (int i = 0; i < 80; i++)
    //{
    //	for (int j = 0; j < num; j++)
    //	{
    //		cout << left << setw(2) << population_decode[i][j] << " ";
    //	}
    //	cout << endl;
    //}
}
