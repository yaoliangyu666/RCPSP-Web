#include "COAs.h"





int COAs::get_bar_value()
{
    if(!this->finish)
    {
        return std::min(100*current_iteration/iteration_num,99);
    }else
    {
        return 100;
    }

}



void COAs::set_parameters()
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



QString COAs::get_current_text()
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



void COAs::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系



    //进行运行

    init_populaiton(init);
    qDebug()<<"here0";
    convert_code(constration,0, pop_size);
        qDebug()<<"here1";
    SGS(init,constration,0, pop_size);
        qDebug()<<"here2";
    local_search(init,constration,0, pop_size);
        qDebug()<<"here3";
    convert_itos(0, pop_size);
    iteration(init,constration,iteration_num);



    //设置结果值
    finish=true;

}















void COAs::init_populaiton(Initialize *init)
{
    //计算一下max_duration的大小
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }
    //随机生成乱序的1-num的数字
    QVector<int> v; //里面装着活动的数字 从1-num 的数字
    for(int k=0;k<pop_size;k++)
    {
        for (int i = 0; i < Activity::num; i++)
        {
            v.push_back(i + 1);
        }
        //根据v的大小进行选择随机生成基因
        for (int j = 0; j < Activity::num; ++j)
        {
            int dig = rand()%(v.size());
            population_code[k][j] = v[dig];
            auto loc = v.begin() + dig;
            v.erase(loc);
        }
    }

    //对解码后的基因进行排序操作
    for (int i = 0; i < pop_size*2; i++)
    {
        rank_all[i] = i;
    }
}



void COAs::convert_code(const QVector<QVector<int>>&constration,int begin, int end)
{


    //将随机生成向量基因转变为可以满足前驱后继关系的基因
    for (int k = begin; k < end; ++k)
    {
        //无资源约束生成关键路径
        QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
        QVector<int> v1;
        int code[500] = { 0 };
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


            //把原始基因中最前面且在决定集合中的活动进行安排
            int flag2 = 0; //记录被选择的活动
            if (v1.size()== 1)
            {
                code[digit++] = v1[0];
                flag2 = v1[0];
            }
            else
            {
                bool judge = true;
                for (int i = 0; (i< Activity::num)&&judge; ++i)
                {
                    for (auto it : v1)
                    {
                        if (population_code[rank_all[k]][i] == it)
                        {
                            flag2 = it;
                            judge = false;
                            break;
                        }
                    }
                }
                code[digit++] = flag2;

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
        for (int i = 0; i < Activity::num; ++i)
        {
            population_code[rank_all[k]][i] = code[i];
        }
    }

    //打印一下
    /*cout << "convert_code的打印" << endl;
    for (int k = begin; k < end; ++k)
    {
        for (int i = 0; i < num; ++i)
        {
            cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
        }
        cout << endl;
    }
    cout << endl << endl;*/
}


void COAs::SGS(Initialize *init,const QVector<QVector<int>>&constration,int begin,int end)
{
    //对AL基因进行串行调度的解码 解码出各活动的开始时间

    //对种群进行串行解码调度
    for (int k = begin; k < end; k++)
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
                max_start=std::max(max_start,start[it - 1]+init->work[it-1]->duration);
            }

            int delay = 0;
        Flag:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[act]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                {
                    if (resourcep[i][j] <init->work[act]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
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

    //打印一下
    /*for (int k = 0; k < 20; ++k)
    {
        for (int i = 0; i < num; ++i)
        {
            cout << left << setw(2) << population_decode[rank_all[k]][i] << " ";
        }
        cout << endl;
    }*/
}




void COAs::convert_itos(int start, int end)
{   if(Activity::num>=1&&Activity::num<=500)
   {
    //从整数到连续的数字
    for (int k = start; k<end; k++)
    {
        //对于第一个虚拟的活动直接生成【0-1】之间的随机数
        population_scode[k][0] = static_cast<float>(rand() % 101) / 100;

        //对于中间的活动要看排列的位置才能决定
        std::map<int, int> m;
        for (int i = 0; i < Activity::num; i++)
        {
            m.insert(std::make_pair(population_code[rank_all[k]][i], i + 1));
        }
        for (int i = 1; i < Activity::num - 1; ++i)
        {
            population_scode[rank_all[k]][i] = m[i + 1] + static_cast<float>(rand() % 101) / 100;
        }
        population_scode[rank_all[k]][Activity::num - 1] = Activity::num + static_cast<float>(rand() % 101) / 100;
    }
    ////打印一下
    /*for (int k = 0; k < 10; ++k)
    {
        for (int i = 0; i < num; ++i)
        {
            cout << left << setw(2) << population_scode[k][i] << " ";
        }
        cout << endl;
    }*/
   }
}



void COAs::convert_stoi(int start, int end)
{
    std::map<double, int> mp;
    for (int k = start; k < end; ++k)
    {
        mp.clear();
        for (int i = 0; i < Activity::num; ++i)
        {
            mp.insert(std::make_pair(population_scode[rank_all[k]][i], i + 1));
        }

        int location = 0;
        for (auto it = mp.begin(); it != mp.end(); ++it)
        {
            population_code[rank_all[k]][location++] = it->second;
        }
    }
}



double COAs::generate_normal(double mean, double stddev)
{
    std::random_device rd;
    std::mt19937 gen(rd());
    std::normal_distribution<double> normal(mean, stddev);
    return normal(gen);
}


double COAs::generate_cauchy(double x, double gamma)
{
    std::random_device rd;
    std::mt19937 gen(rd());
    std::cauchy_distribution<double> cauchy(x, gamma);
    return cauchy(gen);
}



void COAs::local_search(Initialize *init,const QVector<QVector<int>>&constration,int start_index ,int end_index)
{
    if (Activity::num >= 1 && Activity::num <= 500) //判定num的数值是否符合要求
    {
        //根据解码基因对种群进行向后的串行解码调度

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

            QVector<int>back;  //存储act活动的后继
            for (int m = Activity::num - 1; m >= 0; m--)
            {
                int max_start = population_decode[rank_all[k]][0] + 100; //最大为活动的最大周期
                int act = population_code[rank_all[k]][m] - 1;
                back.clear();  //把back容器清理干净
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
               Flag:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start + init->work[act]->duration- delay; i++)
                        {
                            if (resourcep[i][j] < init->work[act]->spend[j])
                            {
                                delay += (max_start +init->work[act]->duration- delay - i);
                                goto Flag;
                            }
                        }
                    }
                }
                max_start -= delay;  //最早开始时间

                start[act] = max_start;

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


            if (abs(start[0] - start[Activity::num - 1])<population_decode[rank_all[k]][0])
            {
                //将基因解码成AL然后再进行正向调度改进
                //cout << k<< "号local进行了改进,改进到："<< population_decode[rank_all[k]][N]<< endl;

                for (int i = 0; i < Activity::num; i++)
                {
                    population_code[rank_all[k]][i] = i + 1;
                }

                //使用冒泡排序根据各活动的开始时间对其进行排序

                for (int i = 1; i < Activity::num; i++)
                {
                    for (int j = 0; j < Activity::num-i; j++)
                    {
                        if (start[population_code[rank_all[k]][j] - 1] > start[population_code[rank_all[k]][j + 1] - 1])
                        {
                            std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
                        }
                        else if (start[population_code[rank_all[k]][j] - 1] == start[population_code[rank_all[k]][j + 1] - 1] && (population_code[rank_all[k]][j + 1] == Activity::num || population_code[rank_all[k]][j] == 1))
                        {
                            std::swap(population_code[rank_all[k]][j], population_code[rank_all[k]][j + 1]);
                        }
                        else continue;
                    }
                }

            }
        }
    }
}



void COAs::algorithm1() //生成两点交叉
{

    //先对visit数组进行赋值 看是否是属于n1 还是属于n2
    QVector<int>v1;
    QVector<int>v2;
    for (int i = 0; i < pop_size; ++i)
    {
        if (static_cast<double>(rand() % 101) / 100 <= prob_GA1)
        {
            v1.push_back(i);
            visit1[i] = true;
        }
        else
        {
            v2.push_back(i);
            visit1[i] = false;
        }
    }

    //两个容器中至少有一个元素
    if (v1.size() == 0)
    {
        int random_num = rand() % (v2.size());
        v1.push_back(v2[random_num]);
        auto it = v2.begin();
        v2.erase(it + random_num);
    }
    else if (v2.size() == 0)
    {
        int random_num = rand() % (v1.size());
        v2.push_back(v1[random_num]);
        auto it = v1.begin();
        v1.erase(it + random_num);
    }

    /*cout << "两点交叉的基因有：" << endl;
    for (auto it : v1)
    {
        cout << it << " ";
    }*/

    //cout << endl;

        while (v1.size()) //对v1中的元素进行交叉运算
        {
            if (v1.size() == 1)
            {
                //不进行交叉运算了
                for(int i=0;i<Activity::num;++i)
                {
                    population_code[rank_all[v1[0] + pop_size]][i] = population_code[rank_all[v1[0]]][i];
                }
                v1.clear();
            }
            else
            {
                //随机选择里面的两个元素进行交叉运算

                int mother = v1[rand() % v1.size()];
                int father = v1[rand() % v1.size()];
                //对优先级基因进行交叉
                //先设置随机点 q1 和 q2
                int q1 = rand() % (Activity::num - 2) + 1;
                int q2 = rand() % (Activity::num - 2) + 1;
                while (1)
                {
                    if ((mother != father) && (q1 < q2))
                        break;
                    else
                    {
                        mother = v1[rand() % v1.size()];
                        father = v1[rand() % v1.size()];
                        //对优先级基因进行交叉
                        //先设置随机点 q1 和 q2
                        q1 = rand() % (Activity::num - 2) + 1;
                        q2 = rand() % (Activity::num - 2) + 1;
                    }
                }
                //cout << "q1 q2 分别为：" << q1 << "  " << q2 << endl;
                int generation_num1 = rank_all[father + pop_size];
                int generation_num2 = rank_all[mother + pop_size];
                std::unordered_set<int> set1;
                std::unordered_set<int> set2;
                //father的 0-q1 和  q2-num 属于generation_num1的基因
                for (int m = 0; m < q1; m++)
                {
                    population_code[generation_num1][m] = population_code[rank_all[father]][m];
                    set1.insert(population_code[generation_num1][m]);
                }
                for (int m =q2; m <Activity::num; m++)
                {
                    population_code[generation_num1][m] = population_code[rank_all[father]][m];
                    set1.insert(population_code[generation_num1][m]);
                }

                //mother的0-q1 和  q2-num 属于generation_num2的基因
                for (int m = 0; m < q1; m++)
                {
                    population_code[generation_num2][m] = population_code[rank_all[mother]][m];
                    set2.insert(population_code[generation_num2][m]);
                }
                for (int m = q2; m < Activity::num; m++)
                {
                    population_code[generation_num2][m] = population_code[rank_all[mother]][m];
                    set2.insert(population_code[generation_num2][m]);
                }

                //generation_num1其中的q1-q2 属于mother的基因
                      int number= q1;
                    //在mother中遍历在数组中不存在的元素
                    for (int i = 0; i < Activity::num; i++)
                    {
                        auto loc = set1.find(population_code[rank_all[mother]][i]);
                        if (loc==set1.end()&&number<q2)
                        {
                            population_code[generation_num1][number++] = population_code[rank_all[mother]][i];
                        }
                    }


                //generation_num2的其中的q1-q2 属于father的基因

                           number= q1;
                    //在father中遍历在mother数组中不存在的元素
                    for (int i = 0; i < Activity::num; i++)
                    {
                        auto loc = set2.find(population_code[rank_all[father]][i]);
                        if (loc == set2.end() && number < q2)
                        {
                            population_code[generation_num2][number++] = population_code[rank_all[father]][i];
                        }
                    }

                //然后把选中的元素在v1之中删除
                for (auto it = v1.begin(); it != v1.end();++it)
                {
                    if (*it == father)
                    {
                        it = v1.erase(it); break;
                    }

                }

                for (auto it = v1.begin(); it != v1.end();++it)
                {
                    if (*it == mother)
                    {
                        it = v1.erase(it); break;
                    }
                }
            }
        }

        //cout << "v1交叉完毕" << endl;

        //对v2中的元素应用均匀交叉

        //生成均匀交叉
        while (v2.size())
        {

            if (v2.size() == 1)
            {
                //不进行交叉运算了
                for (int i = 0; i < Activity::num; ++i)
                {
                    population_code[rank_all[v2[0] + pop_size]][i] = population_code[rank_all[v2[0]]][i];
                }
                v2.clear();
            }
            else
            {
                //生成一个新的删除掉一个
                int mother = v2[rand() % v2.size()];
                int father = v2[rand() % v2.size()];
                while (1)
                {
                    if (mother != father) break;
                    mother = v2[rand() % v2.size()];
                    father = v2[rand() % v2.size()];

                }
                QVector<bool> visited(Activity::num + 1, false); //记录已经被放置的活动
                QVector<int> v;  //装入没有被放置的位置
                int generation_num = rank_all[father + pop_size];
                for (int i = 0; i < Activity::num; ++i)
                {
                    if (static_cast<double>(rand() % 101) / 100 <= 0.5)
                    {
                        population_code[generation_num][i] = population_code[rank_all[father]][i];
                        visited[population_code[generation_num][i]] = true;
                    }
                    else
                    {
                        v.push_back(i);
                    }
                }

                  int dig = 0;

                    for (int i = 0; i < Activity::num; ++i)
                    {
                        if (!visited[population_code[rank_all[mother]][i]])
                        {
                            population_code[generation_num][v[dig++]] = population_code[rank_all[mother]][i];
                        }
                    }


                //删掉已经生成的新基因对应老基因的位置


                //然后把选中的元素在v2之中删除
                for (auto it = v2.begin(); it != v2.end();it++)
                {
                    if (*it == father)
                    {
                        it = v2.erase(it);
                        break;
                    }

                }
            }
        }

}


void COAs::algorithm2()
{
    //先对visit数组进行赋值 看是否是属于n1 还是属于n2
    QVector<int>v1;
    QVector<int>v2;
    for (int i = 0; i < pop_size; ++i)
    {
        if (static_cast<double>(rand() % 101) / 100 <= prob_ED1)
        {
            v1.push_back(i);
            visit2[i] = true;
        }
        else
        {
            v2.push_back(i);
            visit2[i] = false;
        }
    }

    //两个容器中至少有一个元素
    if (v1.size() == 0)
    {
        int random_num = rand() % (v2.size());
        v1.push_back(v2[random_num]);
        auto it = v2.begin();
        v2.erase(it + random_num);
    }
    else if (v2.size() == 0)
    {
        int random_num = rand() % (v1.size());
        v2.push_back(v1[random_num]);
        auto it = v1.begin();
        v1.erase(it + random_num);
    }

    //先 生成v1对应的新基因
    if (v1.size()<= 3)
    {
        for (auto it : v1)
        {
            for (int j = 0; j < Activity::num; ++j)
            {
                population_scode[rank_all[it + pop_size]][j] = population_scode[rank_all[it]][j];
            }
        }
    }
    else
    {
        int location = 0;
        while (location < v1.size())
        {
            //先算一下cr的值  cr为均值为0.5 方差为0.1的正态分布的随机数
            double Cr = generate_normal(0.5, 0.1);
            if(static_cast<double>(rand()%101)/100<=Cr)  //如果小于cr可以进行生成
            {
                QVector<int>v(v1);
                //对v1里面的大小进行选择
                int loc_0 = v[location];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_0)
                    {
                        v.erase(it);
                        break;
                    }
                }
                int loc_1 = v[rand() % v.size()];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_1)
                    {
                        v.erase(it);
                        break;
                    }
                }
                int loc_2 = v[rand() % v.size()];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_2)
                    {
                        v.erase(it);
                        break;
                    }
                }

                int loc_3 = v[rand() % v.size()];

                //这时候生成location位置+10 位置对应的新基因
                //先算一下柯西分布 Fr的值

                double Fr = generate_cauchy(0.5, 0.1);
                for (int i = 0; i < Activity::num; ++i)
                {
                    population_scode[rank_all[loc_0+ pop_size]][i] = population_scode[rank_all[loc_0]][i]+Fr*(population_scode[rank_all[loc_1]][i]+ population_scode[rank_all[loc_2]][i]- population_scode[rank_all[loc_0]][i]- population_scode[rank_all[loc_3]][i]);
                }
            }
            else
            {
                //这时候直接生成location位置+10 位置对应的新基因
                for (int i = 0; i < Activity::num; ++i)
                {
                    population_scode[rank_all[v1[location] + pop_size]][i] = population_scode[rank_all[v1[location]]][i];
                }
            }

            //其中的一个生成之后
            location++;
        }
    }

    //生成v2对应的基因
    if (v2.size() <= 3)
    {
        for (auto it : v2)
        {
            for (int j = 0; j < Activity::num; ++j)
            {
                population_scode[rank_all[it + pop_size]][j] = population_scode[rank_all[it]][j];
            }
        }
    }
    else
    {
        int location = 0;

        while (location < v2.size())
        {
            //先算一下cr的值  cr为均值为0.5 方差为0.1的正态分布的随机数
            double Cr = generate_normal(0.5, 0.1);
            if (static_cast<double>(rand() % 101) / 100 <= Cr)  //如果小于cr可以进行生成
            {
                QVector<int>v(v2);
                //对v1里面的大小进行选择
                int loc_0 = v[location];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_0)
                    {
                        v.erase(it);
                        break;
                    }
                }
                int loc_1 = v[rand() % v.size()];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_1)
                    {
                        v.erase(it);
                        break;
                    }
                }
                int loc_2 = v[rand() % v.size()];
                for (auto it = v.begin(); it != v.end(); ++it)
                {
                    if (*it == loc_2)
                    {
                        v.erase(it);
                        break;
                    }
                }
                int loc_4 = 0;
                if (static_cast<double>(rand() % 10) / 10 < 0.5)
                {
                    loc_4 = v[rand() % v.size()];
                }
                else
                {
                    loc_4 = v1[rand() % v1.size()];
                }

                //这时候生成location位置+10 位置对应的新基因
                //先算一下柯西分布 Fr的值

                double Fr = generate_cauchy(0.5, 0.1);
                for (int i = 0; i < Activity::num; ++i)
                {
                    population_scode[rank_all[loc_0 + pop_size]][i] = population_scode[rank_all[loc_0]][i] + Fr * (population_scode[rank_all[loc_1]][i] + population_scode[rank_all[loc_2]][i] - population_scode[rank_all[loc_0]][i] - population_scode[rank_all[loc_4]][i]);
                }
            }
            else
            {
                //这时候直接生成location位置+10 位置对应的新基因
                for (int i = 0; i < Activity::num; ++i)
                {
                    population_scode[rank_all[v2[location] + pop_size]][i] = population_scode[rank_all[v2[location]]][i];
                }
            }

            //其中的一个生成之后
            location++;
        }
    }
}


void COAs::iteration(Initialize *init,const QVector<QVector<int>>&constration,int all_total)
{
    int  cycle = 50, cycle_time = 0;
    float prob1 = 1, prob2 = 1;
    int fitness[2][100];
    //对排序数组进行冒泡排序根据周期值  前十个先排序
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

    //记录一个周期50轮的算法1和算法2分别的最好适应度值
    fitness[0][0] = fitness[1][0] = population_decode[rank_all[0]][0];

    while (current_iteration <all_total)
    {
        cycle_time += 1;

        if (cycle_time == cycle)
        {
            //计算prob1 和 prob2
            double caculate[2] = { 0 };
            for (int i = 0; i < 49; i++)
            {
                caculate[0]+= static_cast<double>(fitness[0][i] - fitness[0][i + 1])/ fitness[0][i];
                caculate[1] += static_cast<double>(fitness[1][i] - fitness[1][i + 1]) / fitness[1][i];
            }
            prob1 = std::max(0.1, std::min(0.9, caculate[0] / (caculate[0] + caculate[1])));
            prob2 = std::max(0.1, std::min(0.9, caculate[1] / (caculate[0] + caculate[1])));

        }
        if (cycle_time == 2 * cycle)
        {
            prob1 = prob2 = 1;
            cycle_time = 0;
        }

        bool flag = true; //假设第一个算法有运行

        //先判断第一个算法有没有运行
        if (static_cast<double>(rand() % 101) / 100 <= prob1)
        {
            //进行第一个算法的操作
            /*cout << "algorithm1开始" << endl;
            cout << "交叉之前的基因型：" << endl;
            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/
            algorithm1();


            /*cout << "交叉之后的基因型：" << endl;
            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/

            //对生产的新基因应用突变算法进行改进
            double mu_prob = 0.05 * (1.0 - static_cast<double>(cycle) / current_iteration);
            for (int i = pop_size; i < pop_size*2; ++i)
            {
                for (int j = 1; j < Activity::num; ++j)
                {
                    if (static_cast<double>(rand() % 1001)/1000 <= mu_prob)
                    {
                        //cout << "突变了！,是排名第" << i << "基因" << endl;
                        int location = rand() % j;
                           //进行交换
                            int temp = population_code[rank_all[i]][j];
                            for (int k = j; k > location; --k)
                            {
                                population_code[rank_all[i]][k] = population_code[rank_all[i]][k - 1];
                            }
                            population_code[rank_all[i]][location] = temp;

                    }
                }
            }
         /*	cout << "突变之后的基因型：" << endl;
            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/

            //把新基因转换成可行的基因
            convert_code(constration,pop_size, pop_size*2);
            /*cout << "转换可行方案之后的基因型：" << endl;
            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/

            convert_itos(pop_size, pop_size*2);
            //计算解码 然后进行局部搜索
            /*cout << "算法1解码前的基因" << endl;

            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/
            SGS(init,constration,pop_size, pop_size*2);
            /*cout << "local search之前的基因" << endl;

            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }*/
            local_search(init,constration,pop_size, pop_size*2);
            /*cout << "local search之后的基因" << endl;

            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/
            //cout << "algorithm1结束" << endl;
            //开始更新prob_GA1
            double GA1_sum = 0, GA2_sum = 0;
            for (int i = 0; i < pop_size; ++i)
            {
                if (visit1[i])
                {
                    GA1_sum += std::max(0, population_decode[rank_all[i]][0] - population_decode[rank_all[i + pop_size]][0]);
                }
                else
                {
                    GA2_sum += std::max(0, population_decode[rank_all[i]][0] - population_decode[rank_all[i + pop_size]][0]);
                }
            }
            prob_GA1 = std::max(0.1, std::min(0.9, GA1_sum / (GA1_sum + GA2_sum)));
            //cout << "prob_GA1的大小为：" << prob_GA1 << endl;
            //进行选择淘汰后面的10个基因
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
            fitness[0][cycle_time] = population_decode[rank_all[0]][0]; //更新新一代的新值

            //最后更新total
            current_iteration += pop_size*2;
        }
        else
        {
            flag = false;
            fitness[0][cycle_time] = fitness[0][cycle_time-1]; //更新新一代的新值
        }



        //cout << "开始第二个算法" << endl;
        //在判断第二个算法要不要运行
        float rand_num2 = static_cast<float>(rand() % 101) / 100;

        if (!flag||rand_num2 <= prob2)
        {
          //进行第二个算法的操作
            //cout << "algorithm2开始" << endl;
            algorithm2();

            /*cout << "算法2交叉后的基因" << endl;

            for (int k = 10; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/
            convert_stoi(pop_size, pop_size*2);
            convert_code(constration,pop_size, pop_size*2);
            convert_itos(pop_size, pop_size*2);
            /*cout << "算法2解码前的基因" << endl;

            for (int k = 10; k < 20; ++k)
            {
                for (int i = 0; i < num; ++i)
                {
                    cout << left << setw(2) << population_code[rank_all[k]][i] << " ";
                }
                cout << endl;
            }
            cout << endl << endl;*/

            SGS(init,constration,pop_size, pop_size*2);
            local_search(init,constration,pop_size, pop_size*2);
            //cout << "algorithm2结束" << endl;
            //开始更新prob_DE1
            double ED1_sum = 0, ED2_sum = 0;
            for (int i = 0; i < pop_size; ++i)
            {
                if (visit1[i])
                {
                    ED1_sum += std::max(0, population_decode[rank_all[i]][0] - population_decode[rank_all[i + pop_size]][0]);
                }
                else
                {
                    ED2_sum += std::max(0, population_decode[rank_all[i]][0] - population_decode[rank_all[i + pop_size]][0]);
                }
            }
            prob_ED1 = std::max(0.1, std::min(0.9, ED1_sum / (ED1_sum + ED2_sum)));

            //进行选择淘汰后面的10个基因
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
            fitness[1][cycle_time] = population_decode[rank_all[0]][0]; //更新新一代的新值

            //最后更新total
            current_iteration += pop_size*2;
        }
        else
        {
            fitness[1][cycle_time] = fitness[1][cycle_time - 1]; //更新新一代的新值
        }

        //进行迭代中的更新
        if(this->result>population_decode[rank_all[0]][0])
        {
            this->result=population_decode[rank_all[0]][0];
            for(int i=0;i<Activity::num;++i)
            {
                this->result_arr[i]=population_decode[rank_all[0]][i];
            }
        }
    }
}







