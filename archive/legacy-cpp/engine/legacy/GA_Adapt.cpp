#include "GA_Adapt.h"


int GA_Adapt::get_bar_value()
{
    return 100*(current_iteration)/iteration_num;
}

void GA_Adapt::set_parameters()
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

QString GA_Adapt::get_current_text()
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


void GA_Adapt::run(Initialize *init)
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







void GA_Adapt::caculate_LFT(Initialize *init,const QVector<QVector<int>>&constration)  //计算关键路径和LFT
{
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

    MIN_SPAN = start[0];  //更新最小下界
    //1号虚拟活动是最大的时间也是关键路径上面不可缺少的活动

    //计算每个活动的LFT
    std::queue<int> q;
    int path[500] = { 0 };
    q.push(0);
    LFT[0] = start[0];
    LST[0] = LFT[0] - init->work[0]->duration;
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



void GA_Adapt::init_population(const QVector<QVector<int>>&constration)
{
    //创建种群  两种方法 LFT 和 LST 各0.5概率
    for (int k= 0; k < pop_size; k++)
    {
        double random_number = static_cast<double>(rand() % 100)/100;
        if (random_number < 0.50)//随机数小于5的话采用LFT的方法  否则使用LST的方法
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
                        array[i] = max_num-LFT[v1[i] - 1]+ 1;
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
        else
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
                    //记录各活动的LST的最大值
                    int max_num =0;
                    for (auto a : v1)
                    {
                        max_num = std::max(max_num, LST[a - 1]);
                    }
                    //计算数组元素和数组的总和
                    int sum_num = 0;
                    for (int i = 0; i < number; i++)
                    {
                        array[i] = max_num-LST[v1[i] - 1] + 1;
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
        population_code[k][500] = rand() % 2;  //随机生成串并行解码基因 各为0.5概率
    }


}



void GA_Adapt::first_evolution(const QVector<QVector<int>>&constration)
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
        if ((mother != father) && (q1 < q2))
        {
            //0-q1 属于mother的基因
            for (int m = 0; m < q1; m++)
            {
                population_code[generation_num][m] = population_code[mother][m];
            }
            //解码基因也属于mother基因
                population_code[generation_num][500]= population_code[mother][500];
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
                    if (population_code[mother][m]== population_code[generation_num][n])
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

            //解码基因也属于father基因
            population_code[generation_num][500] = population_code[father][500];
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


    //进行突变操作
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num - 1; j++)
        {
            double prob =static_cast<double>(rand() % 100)/100;
            int numbers = 0;
            if (prob < mutation_pro)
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
                    int temp = population_code[i][j + 1];
                    population_code[i][j + 1] = population_code[i][j];
                    population_code[i][j] = temp;
                }
            }
        }
    }
    for (int i = pop_size; i < pop_size*2; i++)  //对解码基因的突变 有0.05的概率
    {
        double prob = static_cast<double>(rand() % 100) / 100;
        if (prob < mutation_pro)
        {
            if (population_code[i][500])
            {
                population_code[i][500] = 0;
            }
            else
            {
                population_code[i][500] = 1;
            }
        }
    }
}


void GA_Adapt::decode_first(Initialize *init,const QVector<QVector<int>>&constration)
{
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }

    for (int i = 0; i <pop_size*2; i++)
    {
        rank_all[i] = i;
    }

    //根据解码基因对种群进行串行解码调度  或者  并行调度解码
    for (int k = 0; k < pop_size * 2; k++)
    {
        if(population_code[k][500])  //如果为1则采用串行调度解码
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
        else  //否则采用并行调度解码
        {
            //计算关于时间的资源数量
            int resource_num[10] = { 0 };
            //设置d和c对应的是需要调度的集合和已经完成的集合
            QVector<int>d;  //调度的决定集合
            QVector<int>a;   //调度的发生集合
            QVector<int>c;   //调度已经完成的集合
            int t = 0;   //调度活动的时间
            int g = 0;   //调度活动的次数
            QVector<QVector<int>> copy_constration(constration);
            //已经调度完成的活动 和 正在进行的活动 还有相对应的时间节点
            a.push_back(population_code[k][0]);
            copy_constration[population_code[k][0] - 1].push_back(-1);
            population_decode[k][population_code[k][0] - 1] = 0;
            start[population_code[k][0] - 1]=0;
            g++;
            while (g<Activity::num)
            {

                //计算时间节点t
                if(a.size())
                {
                    t = start[a[0]-1] +init->work[a[0] - 1]->duration;
                    for (auto it : a)
                    {

                        t = std::min(t, start[it-1] + init->work[it- 1]->duration);
                    }
                }
                //计算这个时间点的 c，a，d 和资源数组
                for (int i = 0; i < Activity::rtype; i++)
                {
                    resource_num[i] = Activity::resource[i];
                }

                //除去在a中已经完成的活动,加入到完成集合中
                for (auto it = a.begin(); it!=a.end();)
                {
                    if ((start[*it-1]+init->work[*it - 1]->duration)<=t)
                    {
                        c.push_back(*it);
                        //把加入完成集合中的活动在前驱约束中除去
                        int target = *it;
                        for (int h = 0; h < Activity::num; h++)
                        {
                            for (auto at=copy_constration[h].begin();at!=copy_constration[h].end();)
                            {
                                if (target ==*at)
                                {
                                    at = copy_constration[h].erase(at);
                                }
                                else
                                {
                                    at++;
                                }
                            }
                        }
                        it = a.erase(it);  //把完成的活动从a中除去
                    }
                    else
                    {
                        it++;
                    }
                }

                //把正在发生的资源在资源数组中减去
                for (int i = 0; i < Activity::rtype; i++)
                {
                    for(auto it:a)
                    {
                        resource_num[i] -= init->work[it-1]->spend[i];
                    }
                }
                //更新d  活动的前驱已经完成并且资源可满足就可以加入d中
                for (int i = 0; i < Activity::num; i++)
                {
                    bool flag1 = true;
                    for (int j = 0; j < Activity::rtype; j++)
                    {
                        if (init->work[i]->spend[j] > resource_num[j])
                        {
                            flag1 = false;
                        }
                    }
                    if ((copy_constration[i].size()== 0)&&flag1)
                    {
                        d.push_back(i + 1);
                    }
                }

                while (d.size())
                {
                    //选择d中的活动在基因中具有最小索引的活动加入a中
                    for (int i = 0; i < Activity::num; i++)
                    {
                        for (auto it=d.begin();it!=d.end();)
                        {
                            if (population_code[k][i]==*it)
                            {
                                //此时选用it活动然后确定it活动的开始时间
                                start[*it - 1] = t;
                                population_decode[k][*it - 1] = t;
                                a.push_back(*it);
                                //再把it对应的copy约束添加-1
                                copy_constration[*it - 1].push_back(-1);
                                //把it消耗的资源做一个更新
                                for (int j = 0; j < Activity::rtype; j++)
                                {
                                    resource_num[j]-=init->work[*it - 1]->spend[j];
                                }
                                g++;
                                //在d中再除去it
                                it = d.erase(it);
                                goto FLAG;
                            }
                            else
                            {
                                it++;
                            }
                        }
                    }
                 FLAG:
                    //再计算资源，a，d
                    //a和资源在上面已经更新过了
                    //更新d的话就是检验d中的活动资源约束是否还满足即可

                    //更新d
                    for (auto it=d.begin();it!=d.end();)
                    {
                        bool flag2 = true;
                        for (int j = 0; j < Activity::rtype; j++)
                        {
                            if (init->work[*it-1]->spend[j] > resource_num[j])
                            {
                                flag2 = false;
                            }
                        }
                        if (flag2)
                        {
                            it++;
                        }
                        else
                        {
                            it = d.erase(it);
                        }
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

}



void GA_Adapt::evolution(const QVector<QVector<int>>&constration)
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
            //解码基因也属于mother基因
            population_code[rank_all[generation_num]][500] = population_code[mother][500];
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

            //解码基因也属于father基因
            population_code[rank_all[generation_num]][500] = population_code[father][500];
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
            double prob = static_cast<double>(rand() % 100)/100;
            int numbers = 0;
            if (prob <mutation_pro)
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
                    int temp = population_code[rank_all[i]][j + 1];
                    population_code[rank_all[i]][j + 1] = population_code[rank_all[i]][j];
                    population_code[rank_all[i]][j] = temp;
                }
            }
        }
    }
    for (int i = pop_size; i < pop_size * 2; i++)  //对解码基因的突变 有0.05的概率
    {
        double prob = static_cast<double>(rand() % 100) / 100;
        if (prob < mutation_pro)
        {
            if (population_code[rank_all[i]][500])
            {
                population_code[rank_all[i]][500] = 0;
            }
            else
            {
                population_code[rank_all[i]][500] = 1;
            }
        }
    }
}



void GA_Adapt::decode(Initialize *init,const QVector<QVector<int>>&constration)
{
    //先计算更新最劣上界活动周期的LFT和LST
    std::queue<int> q;
    int path[500] = { 0 };
    q.push(0);
    LFT[0] = population_decode[rank_all[pop_size-1]][0];
    LST[0] = LFT[0] - init->work[0]->duration;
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
                LFT[it - 1] = LFT[temp] -init->work[temp]->duration;
                LST[it - 1] = LFT[it - 1] - init->work[it-1]->duration;
                q.push(it - 1);
                path[it - 1] = 1;
            }
        }
    }

    //根据解码基因对种群进行串行解码调度  或者  并行调度解码
    for (int k=pop_size; k <pop_size*2; k++)
    {
        if (population_code[rank_all[k]][500])  //如果为1则采用串行调度解码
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
            //如果解码各活动的开始时间大于最晚开始时间 即淘汰
            if (population_decode[rank_all[k]][act] > LST[act])
            {
                population_decode[rank_all[k]][0] = LST[0] + 1; //赋值比第40名更大的周期 意味着必将淘汰
                goto FLAG3;
            }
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

            if (MIN_SPAN == population_decode[k][0])
            {
                //退出逻辑
                current_iteration=iteration_num-1;
            }
        FLAG3:;
        }
        else  //否则采用并行调度解码
        {
            //计算关于时间的资源数量
            int resource_num[10] = { 0 };
            //设置d和c对应的是需要调度的集合和已经完成的集合
            QVector<int>d;  //调度的决定集合
            QVector<int>a;   //调度的发生集合
            QVector<int>c;   //调度已经完成的集合
            int t = 0;   //调度活动的时间
            int g = 0;   //调度活动的次数
            QVector<QVector<int>> copy_constration(constration);
            //已经调度完成的活动 和 正在进行的活动 还有相对应的时间节点
            a.push_back(population_code[rank_all[k]][0]);
            copy_constration[population_code[rank_all[k]][0] - 1].push_back(-1);
            population_decode[rank_all[k]][population_code[rank_all[k]][0] - 1] = 0;
            start[population_code[rank_all[k]][0] - 1] = 0;
            g++;
            while (g < Activity::num)
            {

                //计算时间节点t
                if (a.size())
                {
                    t = start[a[0] - 1] +init->work[a[0]-1]->duration;
                    for (auto it : a)
                    {

                        t = std::min(t, start[it - 1] +init->work[it-1]->duration);
                    }
                }
                //计算这个时间点的 c，a，d 和资源数组
                for (int i = 0; i < Activity::rtype; i++)
                {
                    resource_num[i] = Activity::resource[i];
                }

                //除去在a中已经完成的活动,加入到完成集合中
                for (auto it = a.begin(); it != a.end();)
                {
                    if ((start[*it - 1] +init->work[*it-1]->duration) <= t)
                    {
                        c.push_back(*it);
                        //把加入完成集合中的活动在前驱约束中除去
                        int target = *it;
                        for (int h = 0; h < Activity::num; h++)
                        {
                            for (auto at = copy_constration[h].begin(); at != copy_constration[h].end();)
                            {
                                if (target == *at)
                                {
                                    at = copy_constration[h].erase(at);
                                }
                                else
                                {
                                    at++;
                                }
                            }
                        }
                        it = a.erase(it);  //把完成的活动从a中除去
                    }
                    else
                    {
                        it++;
                    }
                }

                //把正在发生的资源在资源数组中减去
                for (int i = 0; i < Activity::rtype; i++)
                {
                    for (auto it : a)
                    {
                        resource_num[i] -= init->work[it-1]->spend[i];
                    }
                }
                //更新d  活动的前驱已经完成并且资源可满足就可以加入d中
                for (int i = 0; i < Activity::num; i++)
                {
                    bool flag1 = true;
                    for (int j = 0; j < Activity::rtype; j++)
                    {
                        if (init->work[i]->spend[j] > resource_num[j])
                        {
                            flag1 = false;
                        }
                    }
                    if ((copy_constration[i].size() == 0) && flag1)
                    {
                        d.push_back(i + 1);
                    }
                }

                while (d.size())
                {
                    //选择d中的活动在基因中具有最小索引的活动加入a中
                    for (int i = 0; i < Activity::num; i++)
                    {
                        for (auto it = d.begin(); it != d.end();)
                        {
                            if (population_code[k][i] == *it)
                            {
                                //此时选用it活动然后确定it活动的开始时间
                                start[*it - 1] = t;
                                population_decode[k][*it - 1] = t;

                                //如果解码各活动的开始时间大于最晚开始时间 即淘汰
                                if (population_decode[rank_all[k]][*it-1] > LST[*it-1])
                                {
                                    population_decode[rank_all[k]][0] = LST[0] + 1; //赋值比第40名更大的周期 意味着必将淘汰
                                    goto FLAG4;
                                }
                                a.push_back(*it);
                                //再把it对应的copy约束添加-1
                                copy_constration[*it - 1].push_back(-1);
                                //把it消耗的资源做一个更新
                                for (int j = 0; j < Activity::rtype; j++)
                                {
                                    resource_num[j] -= init->work[*it-1]->spend[j];
                                }
                                g++;
                                //在d中再除去it
                                it = d.erase(it);
                                goto FLAG;
                            }
                            else
                            {
                                it++;
                            }
                        }
                    }
                FLAG:
                    //再计算资源，a，d
                    //a和资源在上面已经更新过了
                    //更新d的话就是检验d中的活动资源约束是否还满足即可

                    //更新d
                    for (auto it = d.begin(); it != d.end();)
                    {
                        bool flag2 = true;
                        for (int j = 0; j < Activity::rtype; j++)
                        {
                            if (init->work[*it-1]->spend[j] > resource_num[j])
                            {
                                flag2 = false;
                            }
                        }
                        if (flag2)
                        {
                            it++;
                        }
                        else
                        {
                            it = d.erase(it);
                        }
                    }
                }
            }

            if (MIN_SPAN == population_decode[rank_all[k]][0])
            {
               //退出逻辑
                current_iteration=iteration_num-1;
            }
        }
        FLAG4: ;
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

}


