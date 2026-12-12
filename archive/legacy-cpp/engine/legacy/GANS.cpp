#include "GANS.h"





int GANS::get_bar_value()
{
    if(!this->finish)
    {
        return std::min(100*iteration/iteration_num,99);
    }else
    {
        return 100;
    }

}



void GANS::set_parameters()
{
    setWindowTitle("设置参数");
    //显示当前的默认参数 或者是之前设置的参数
    QFormLayout*layout=new QFormLayout(this);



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
    iteration_num=ite_num->text().toInt();


}



QString GANS::get_current_text()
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



void GANS::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系


    //进行运行
    init_population(init,constration);
    while (iteration < iteration_num)
    {
        evolution(init,constration);
        if(this->result>population_code[rank_all[0]][0])
        {
            this->result=population_code[rank_all[0]][0];
            for(int i=0;i<Activity::num;++i)
            {
                this->result_arr[i]=population_code[rank_all[0]][i];
            }
        }

    }



    //设置结果值
    finish=true;

}














void GANS::init_population(Initialize *init,const QVector<QVector<int>>&constration)  //建立种群基因并进行解码调度
{

    //使用资源无约束的串行调度方案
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
            int choose_act = 0; //记录被选择的活动
            if (number == 1)
            {
                population_code[k][digit++] = v1[0];
                choose_act = v1[0];
            }
            else
            {

                population_code[k][digit++] = v1[random_num];
                choose_act = v1[random_num];

            }



            //把被选择中的活动在copy_constration中清除掉
            for (int i = 0; i < Activity::num; i++)
            {
                for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
                {
                    if (*at == choose_act)
                    {
                        at = copy_constration[i].erase(at);
                    }
                    else
                    {
                        at++;
                    }
                }
            }
            //把被选择的活动在v1中清除掉
            for (auto it = v1.begin(); it != v1.end();)
            {
                if (choose_act == *it)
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


    //之后对基因进行解码操作
    for (int i = 0; i < Activity::num; i++) //计算最大周期值
    {
        max_duration += init->work[i]->duration;
    }


    //设置一个开始的局部数组变量
    int start[500] = { 0 };
    //对种群进行串行解码调度
    for (int k = 0; k< pop_size; k++)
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

        for (int m = 0; m <Activity::num; m++)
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
                    if (resourcep[i][j] <init->work[act]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
                    }
                }
            }
         }
          max_start += delay;  //最早开始时间
          start[act] = max_start;
          //减去消耗的资源
          for (int j = 0; j < Activity::rtype; j++)
          {
               if(init->work[act]->spend[j])
               {
                   for (int i = max_start; i < max_start + init->work[act]->duration ; i++)
                   {
                    resourcep[i][j] -= init->work[act]->spend[j];
                   }
               }

          }
        }
        //对解码过后的基因进行赋值
        for (int i = 0; i < Activity::num; ++i)
        {
            population_code[k][i] = start[i];
        }
        population_code[k][500] = start[0];
    }

    //对基因的后三个基因X，Y，Z基因进行初始化   x属于1-（num-2） y初始化为0    z初始化为0或者1
    for (int k = 0; k < pop_size; ++k)
    {
        population_code[k][501] = rand() % (Activity::num - 2) + 1;
        population_code[k][502] = 0;
        population_code[k][503] = rand()%2;
    }

    //对数组rank_all进行初始化
    for (int i = 0; i < pop_size*2; ++i)
    {
        rank_all[i] = i;
    }

    //对生成的种群进行计数
    iteration += pop_size;
}



unsigned int GANS::choose_function_father()
{
    double random_key = static_cast<double>(rand() % 1000) / 1000;
    double all_sum = 0;
    double all_pro = 0;
    for (int k = 0; k < pop_size; ++k)
    {
        all_sum += (static_cast<double>(1) / population_code[rank_all[k]][500]);
    }

    for (int k = 0; k < pop_size; ++k)
    {
        all_pro += (static_cast<double>(1) / population_code[rank_all[k]][500]) / all_sum;
        if (all_pro > random_key) return rank_all[k];
        else continue;
    }
    return rank_all[pop_size-1];
}

unsigned int  GANS::choose_function_mother()
{
    double random_key = static_cast<double>(rand() % 1000) / 1000;
    double all_sum = 0;
    double all_pro = 0;
    for (int k = 0; k < 40; ++k)
    {
        all_sum +=(population_code[rank_all[k]][502]);
    }

    for (int k = 0; k < 40; ++k)
    {
        all_pro += (population_code[rank_all[k]][502]+1) / all_sum;
        if (all_pro > random_key) return rank_all[k];
        else continue;
    }
    return rank_all[pop_size-1];
}



unsigned int  GANS::choose_next_pop(int lb)
{
    double random_key = static_cast<double>(rand() % 1000)/1000;
    double all_sum = 0;
    double all_pro = 0;
    for (int k =lb; k <2* pop_size; ++k)
    {
        all_sum += (static_cast<double>(1) / population_code[rank_all[k]][500]);
    }

    for (int k =lb; k <2* pop_size; ++k)
    {
        all_pro += (static_cast<double>(1) / population_code[rank_all[k]][500]) / all_sum;
        if (all_pro > random_key) return k;
        else continue;
    }
    return 2*2*pop_size-1;
}


void GANS::caculate_set(Initialize *init,Block&B)
{
    int b = 0;
    int index = 0;
    std::vector<int>random_set;
    //step0:
  FLAG0:
    B.v.clear();
    random_set.clear();
    index = 0;
    for (int i = 1; i < Activity::num - 1; ++i)
    {
        if (i != B.index)
        random_set.push_back(i);
    }
    std::random_device rd;
    std::mt19937 g(rd());
    shuffle(random_set.begin(), random_set.end(), g);
    //先把基因index放进去
    B.v.push_back(B.index);

    //step1:
  FLAG1:
    if ((population_code[B.location][B.index] - init->work[random_set[index]]->duration - b) <= population_code[B.location][random_set[index]] && (population_code[B.location][B.index] + init->work[B.index]->duration + b) >= population_code[B.location][random_set[index]])
    {
        B.v.push_back(random_set[0]);
    }

    //step2:
    if ((int)B.v.size()==(Activity::num - 2)/5)
    {
        return ;
    }

    //step3:
    if ((int)(random_set.size() - 1) == index)
    {
        b += 1;
        goto FLAG0;
    }

    //step4:
    index++;
    goto FLAG1;

}



void GANS::generate_sub_list(const QVector<QVector<int>>&constration,QVector<int>&v,const bool visit[500])
{
    v.clear();
    int list_code[500] = { 0 };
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
        int choose_act = 0; //记录被选择的活动
        if (number == 1)
        {
            list_code[digit++] = v1[0];
            choose_act = v1[0];
        }
        else
        {

            list_code[digit++] = v1[random_num];
            choose_act = v1[random_num];

        }



        //把被选择中的活动在copy_constration中清除掉
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
            {
                if (*at == choose_act)
                {
                    at = copy_constration[i].erase(at);
                }
                else
                {
                    at++;
                }
            }
        }

        //把被选择的活动在v1中清除掉
        for (auto it = v1.begin(); it != v1.end();)
        {
            if (choose_act == *it)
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

    //在v中装好排序好的块儿活动
    for (int i = 0; i < Activity::num; ++i)
    {
        if (visit[list_code[i] - 1])
        {
            v.push_back(list_code[i] - 1);
        }
    }
}



void GANS::caculate_Bound(Initialize *init,const QVector<QVector<int>>&constration,Block&B)
{
    //先计算EST

    int AL[500] = { 0 };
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
        int choose_act = 0; //记录被选择的活动
        if (number == 1)
        {
            AL[digit++] = v1[0];
            choose_act = v1[0];
        }
        else
        {

            AL[digit++] = v1[random_num];
            choose_act = v1[random_num];

        }



        //把被选择中的活动在copy_constration中清除掉
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
            {
                if (*at == choose_act)
                {
                    at = copy_constration[i].erase(at);
                }
                else
                {
                    at++;
                }
            }
        }

        //把被选择的活动在v1中清除掉
        for (auto it = v1.begin(); it != v1.end();)
        {
            if (choose_act == *it)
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

    B.v.clear();
    for (int i = 0; i < Activity::num;++i)
    {
        if (B.visit[AL[i]-1])
        {
            B.v.push_back(AL[i] - 1);
        }
    }


    //之后开始计算EST
    for (int i=0;i<(int)B.v.size();++i)
    {
        int act = B.v[i];
        B.start[act] = 0;
        for (auto it : constration[act])
        {
            B.start[act] = std::max(B.start[act], B.start[it - 1] + init->work[it-1]->duration);
        }
    }
    //把计算结果加入到哈希表之中

    for (auto act : B.v)
    {
        Bound bo;
        bo.EST = B.start[act];
        B.m.insert(std::make_pair(act, bo));
    }

    //再计算LFT
    //初始化一个后继LFT  end数组
    int end[500] = { 0 };
    for (int i = 0; i < Activity::num; ++i)
    {
        if (!B.visit[i])
        {
            end[i] = B.start[i] + init->work[i]->duration;
        }
    }


    for (int m=B.v.size()-1;m>=0;--m)
    {
        int act = B.v[m];
        //搜集后继活动集合
        QVector<int>back;
        for (int i = 0; i < Activity::num; ++i)
        {
            for (auto it : constration[i])
            {
                if (act == (it - 1))
                {
                    back.push_back(i);
                    break;
                }
            }
        }
        end[act] = INT_MAX;
        for (auto it : back)
        {
            end[act] = std::min(end[act], end[it]-init->work[it]->duration);
        }
    }

    //把计算结果加入到哈希表之中
    for (auto act : B.v)
    {
        B.m[act].LFT = end[act];
    }

}



void GANS::generate_AL(const QVector<QVector<int>>&constration,Block& B, int AL[500])
{
    //根据Block 里面的start数组的开始时间进行调度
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

        //基于start数组优先级进行调度安排活动
        //int number = static_cast<int> (v1.size());
        int index = v1[0];
        int min_start = B.start[index - 1];
        for (auto it : v1)
        {
            if (min_start > B.start[it - 1])
            {
                index = it;
                min_start = B.start[it - 1];
            }
        }


        int choose_act = index; //记录被选择的活动
        AL[digit++] = index-1;


        //把被选择中的活动在copy_constration中清除掉
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto at = copy_constration[i].begin(); at != copy_constration[i].end();)
            {
                if (*at == choose_act)
                {
                    at = copy_constration[i].erase(at);
                }
                else
                {
                    at++;
                }
            }
        }

        //把被选择的活动在v1中清除掉
        for (auto it = v1.begin(); it != v1.end();)
        {
            if (choose_act == *it)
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



int GANS::generate_child(Initialize *init,const QVector<QVector<int>>&constration,Block&fa,int generate_location)
{
    //判断调度的方向
    if (fa.Direction)
    {
        //子调度进行向前调度

        //初始化块儿中的bool  visit数组
        for (auto it : fa.v)
        {
            //标记块儿活动
            fa.visit[it] = true;
        }
        //初始化块儿中的start数组
        for (int i = 0; i < Activity::num; ++i)
        {
            if (!fa.visit[i])
            {
                fa.start[i] = population_code[fa.location][i];
            }
        }
        //计算每个块包含活动对应的EST和LFT 并加入到哈希表中
        caculate_Bound(init,constration,fa);

        bool flag = true;  //初始化一个代表不越界[时间窗口]的标志 越界之后重新来
        int  iteration_time = I;
        int  local_search_time = 0;
        while (iteration_time)
        {
            //初始化块类的资源数组block_resource
            for (int i = 0; i < max_duration; ++i)
            {
                for (int j = 0; j < Activity::rtype; ++j)
                {
                    fa.block_resource[i][j] = Activity::resource[j];
                }
            }

            //没有在块儿中的活动从活动资源进行减去
            //初始化块儿的资源数组
            for (int i = 0; i < Activity::num; ++i)
            {
                if (!fa.visit[i])
                {
                    for (int j = 0; j< Activity::rtype; ++j)
                    {
                        if (init->work[i]->spend[j])
                        {
                            for (int m = fa.start[i]; m < fa.start[i] + init->work[i]->duration; ++m)
                            {
                                fa.block_resource[m][j] -=init->work[i]->spend[j];
                            }
                        }
                    }
                }
            }


            //然后生成一个随机的数列之后对子调度进行向前调度
            QVector<int>sub_list;
            generate_sub_list(constration,sub_list, fa.visit);

            int SGS_index = 0;
            while (SGS_index < sub_list.size())
            {
                int act = sub_list[SGS_index];
                int max_start = fa.m[act].EST;
                int delay = 0;
              Flag:	for (int j = 0; j < Activity::rtype; j++)
              {
                if (init->work[act]->spend[j])
                {
                    for (int i = (max_start + delay); i < (max_start + init->work[act]->duration + delay); i++)
                    {
                        if (fa.block_resource[i][j] < init->work[act]->spend[j])
                        {
                            delay = i - max_start + 1;
                            goto Flag;
                        }
                    }
                }
              }

                max_start += delay;  //最早开始时间
                 if (max_start > (fa.m[act].LFT - init->work[act]->duration))
                 {
                    flag = false;
                    break;
                 }
                 fa.start[act] = max_start;
                //减去消耗的资源
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = max_start; i < max_start + init->work[act]->duration; i++)
                        {
                            fa.block_resource[i][j] -= init->work[act]->spend[j];
                        }
                    }

                }
                 SGS_index++;
            }

            //子调度调度完之后进行全局左移

            if (flag)
            {
                //根据块儿中的start数组进行活动的AL列表排序 然后进行全局正向调度进行左移
                //冒泡排序
                int AL_list[500] = {0};
                generate_AL(constration,fa, AL_list);
                //对其进行解码操作
                /*cout << "AL的基因为：" << endl;
                for (int i = 0; i < num; i++)
                {
                    cout << left << setw(2) << AL_list[i] << "  ";
                }
                cout << endl;*/

                //活动的顺序有了，只考虑资源约束
                //先初始化资源数组
                for (int j = 0; j < Activity::rtype; j++)
                {
                    for (int t = 0; t < max_duration; t++)
                    {
                        resourcep[t][j] = Activity::resource[j];
                    }
                }

                for (int m = 0; m < Activity::num; m++)
                {
                    int max_start = 0;
                    int act = AL_list[m];
                    for (auto it : constration[act])
                    {
                        max_start = std::max(max_start, fa.decode[it - 1] +init->work[it-1]->duration);
                    }

                    int delay = 0;
                  FlAG:	for (int j = 0; j < Activity::rtype; j++)
                  {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
                        {
                            if (resourcep[i][j] <init->work[act]->spend[j])
                            {
                                delay = i - max_start + 1;
                                goto FlAG;
                            }
                        }
                    }
                  }
                    max_start += delay;  //最早开始时间
                    fa.decode[act] = max_start;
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

                fa.decode[500] = fa.decode[0];
                //如果全局移动后的周期小于之前的最大周期则跳出NS搜索
                if (fa.decode[500] < population_code[fa.location][500])
                {
                    int digit = population_code[fa.location][500] - fa.decode[500];
                    //对解码过后的基因进行赋值到给孩子身上
                    int child = rank_all[generate_location];
                    for (int i = 0; i < Activity::num; ++i)
                    {
                        population_code[child][i] = fa.decode[i];
                    }
                    population_code[child][500] = fa.decode[500];

                    population_code[child][501] = fa.index;
                    population_code[child][502] = digit;
                    population_code[child][503] = fa.Direction;
                    iteration_time--;
                    return 2 * (I - iteration_time)+local_search_time;
                }
                else
                {
                    iteration_time--;
                }
            }
            else
            {
                local_search_time++;
                if (local_search_time == 100)  break;
            }

        }

        //迭代次数用完了还没有改善
        int child = rank_all[generate_location];
        for (int i = 0; i < Activity::num; ++i)
        {
            population_code[child][i] = population_code[fa.location][i];
        }
        population_code[child][500] = population_code[fa.location][500];

        population_code[child][501] = fa.index;
        population_code[child][502] = 0;
        population_code[child][503] = fa.Direction;
        return 2 * (I - iteration_time) + local_search_time;
    }
    else
    {
        //子调度进行向后调度

        //初始化块儿中的bool  visit数组
        for (auto it : fa.v)
        {
            //标记块儿活动
            fa.visit[it] = true;
        }
        //初始化块儿中的start数组
        for (int i = 0; i < Activity::num; ++i)
        {
            if (!fa.visit[i])
            {
                fa.start[i] = population_code[fa.location][i]+50;
            }
        }
        //计算每个块包含活动对应的EST和LFT 并加入到哈希表中
        caculate_Bound(init,constration,fa);

        bool flag = true;  //初始化一个代表不越界[时间窗口]的标志 越界之后重新来
        int  iteration_time = I;
        int local_search_time = 0;
        while (iteration_time)
        {
            //初始化块类的资源数组block_resource
            for (int i = 0; i < max_duration; ++i)
            {
                for (int j = 0; j < Activity::rtype; ++j)
                {
                    fa.block_resource[i][j] = Activity::resource[j];
                }
            }

            //没有在块儿中的活动从活动资源进行减去
            //初始化块儿的资源数组
            for (int i = 0; i < Activity::num; ++i)
            {
                if (!fa.visit[i])
                {
                    for (int j = 0; j < Activity::rtype; ++j)
                    {
                        if (init->work[i]->spend[j])
                        {
                            for (int m = fa.start[i]; m < fa.start[i] + init->work[i]->duration; ++m)
                            {
                                fa.block_resource[m][j] -=init->work[i]->spend[j];
                            }
                        }
                    }
                }
            }


            //然后生成一个随机的数列之后对子调度进行向后调度
            QVector<int>sub_list;
            generate_sub_list(constration,sub_list, fa.visit);

            int SGS_index = sub_list.size() - 1;
            while (SGS_index >= 0)
            {
                int act = sub_list[SGS_index];
                int max_start = fa.m[act].LFT -init->work[act]->duration;
                int delay = 0;
              Flag2:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start - delay); i < (max_start + init->work[act]->duration - delay); i++)
                        {
                            if (fa.block_resource[i][j] < init->work[act]->spend[j])
                            {
                                delay += (max_start + init->work[act]->duration - delay - i);
                                goto Flag2;
                            }
                        }
                    }
                }
                max_start -= delay;  //最早开始时间
                if (max_start < fa.m[act].EST)
                {
                    flag = false;
                    break;
                }
                fa.start[act] = max_start;
                //减去消耗的资源
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = max_start; i < (max_start +init->work[act]->duration); i++)
                        {
                            fa.block_resource[i][j] -= init->work[act]->spend[j];
                        }
                    }

                }
                SGS_index--;
            }

            //子调度调度完之后进行全局右移再左移
            if (flag)
            {
                //根据块儿中的start数组进行活动的AL列表排序 然后进行全局左移
                //冒泡排序
                int AL_list[500] = { 0 };
                generate_AL(constration,fa, AL_list);

                //活动的顺序有了，只考虑资源约束
                //先初始化资源数组
                for (int j = 0; j < Activity::rtype; j++)
                {
                    for (int t = 0; t < max_duration; t++)
                    {
                        resourcep[t][j] = Activity::resource[j];
                    }
                }

                for (int m = 0; m < Activity::num; m++)
                {
                    int max_start = 0;
                    int act = AL_list[m];
                    for (auto it : constration[act])
                    {
                        max_start = std::max(max_start, fa.decode[it - 1] + init->work[it-1]->duration);
                    }

                    int delay = 0;
                FlAG2:	for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[act]->spend[j])
                    {
                        for (int i = (max_start + delay); i < max_start + init->work[act]->duration+ delay; i++)
                        {
                            if (resourcep[i][j] <init->work[act]->spend[j])
                            {
                                delay = i - max_start + 1;
                                goto FlAG2;
                            }
                        }
                    }
                }
                max_start += delay;  //最早开始时间
                fa.decode[act] = max_start;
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

                fa.decode[500] = fa.decode[0];
                //如果全局移动后的周期小于之前的最大周期则跳出NS搜索
                if (fa.decode[500] < population_code[fa.location][500])
                {
                    int digit = population_code[fa.location][500] - fa.decode[500];
                    //对解码过后的基因进行赋值到给孩子身上
                    int child = rank_all[generate_location];
                    for (int i = 0; i < Activity::num; ++i)
                    {
                        population_code[child][i] = fa.decode[i];
                    }
                    population_code[child][500] = fa.decode[500];

                    population_code[child][501] = fa.index;
                    population_code[child][502] = digit;
                    population_code[child][503] = fa.Direction;
                    iteration_time--;
                    return 2 * (I - iteration_time)+local_search_time;
                }
                else
                {
                    iteration_time--;
                }
            }
            else
            {
                local_search_time++;
                if (local_search_time == 100)  break;

            }
        }

        //迭代次数用完了还没有改善

        int child = rank_all[generate_location];
        for (int i = 0; i < Activity::num; ++i)
        {
            population_code[child][i] = population_code[fa.location][i];
        }
        population_code[child][500] = population_code[fa.location][500];

        population_code[child][501] = fa.index;
        population_code[child][502] = 0;
        population_code[child][503] = fa.Direction;

        return 2 * (I - iteration_time) + local_search_time;
    }
}




void GANS::cross(Initialize *init,const QVector<QVector<int>>&constration)
{
     unsigned int generate_location = pop_size;
    for (int k = 0; k < Np; ++k)
    {
        //1.选择父母基因
        unsigned int father = choose_function_father();
        unsigned int mother = choose_function_mother();
        //2. 计算父母的块儿活动集合 和生成孩子基因
        //2.1设置fa和mo块的类 并且初始化 七个参数
        Block* fa = new Block();
        fa->location = father;
        fa->Direction = population_code[mother][503];
        fa->index = population_code[mother][501];
        caculate_set(init,*fa);
        Block* mo=new Block();
        mo->location = mother;
        mo->Direction = population_code[father][503];
        mo->index = population_code[father][501];
        caculate_set(init,*mo);



        //2.1先生成父亲这边对应的子调度
        iteration+= generate_child(init,constration,*fa, generate_location);
        ++generate_location;
        //2.2再生成母亲这边对应的子调度
        iteration+= generate_child(init,constration,*mo, generate_location);
        ++generate_location;
        delete fa;
        delete mo;
    }

}


void GANS::mutation()
{
    for (int k = pop_size; k< 2 * pop_size;++k)
    {
        //对于每个生成的孩子进行突变操作
        double rand_one = static_cast<double>(rand() % 100) / 100;
        if (rand_one < Pmut_one)
        {
            int child = rank_all[k];
            int random_index= rand() % (Activity::num - 2) + 1;
            population_code[child][501] = random_index;
            double rand_two = static_cast<double>(rand() % 100) / 100;
            if (rand_two < Pmut_two)
            {
                if (population_code[child][503])
                {
                    population_code[child][503] = false;
                }
                else
                {
                    population_code[child][503] = true;
                }
            }

        }
    }
}


void GANS::choose()
{
    for (int i = 0; i < 2 * pop_size; ++i)
    {
        rank_all[i] = i;
    }
    //先采用冒泡排序冒Nt次把周期最小的前Nt个冒泡到上面
    for (int k = 0; k < Nt; ++k)
    {
        for (int j = (2 * pop_size - 1); j > k; j--)
        {
            if (population_code[rank_all[j - 1]][500] > population_code[rank_all[j]][500])
            {
                std::swap(rank_all[j], rank_all[j - 1]);
            }
        }
    }

    //之后采用赌轮盘的方式进行筛选后面的基因
    for (int k = Nt; k < pop_size; ++k)
    {
        int index = choose_next_pop(k);
        if (index != k)
        {
            std::swap(rank_all[k], rank_all[index]);
        }
    }

}



void GANS::evolution(Initialize *init,const QVector<QVector<int>>&constration)
{

    //1.进行交叉操作
    cross(init,constration);

    //2.进行变异操作
    mutation();

    //3.进行选择操作
    choose();
}













