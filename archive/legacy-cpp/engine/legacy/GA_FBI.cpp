#include "GA_FBI.h"





int GA_FBI::get_bar_value()
{
    return 100*(current_iteration)/iteration_num;
}




void GA_FBI::set_parameters()
{
    setWindowTitle("设置参数");
    //显示当前的默认参数 或者是之前设置的参数
    QFormLayout*layout=new QFormLayout(this);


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

    iteration_num=ite_num->text().toInt();

}



QString GA_FBI::get_current_text()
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




void GA_FBI::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系


    //进行运行
    initpopulation(); //初始化种群
    first_schedule_generation(init,constration);   //解码和生成调度方案
    evolution(priority_gene, random_gene, rank); //第一代进化
    //重复迭代n轮 进行遗传算法的过程
    for (; current_iteration <iteration_num; current_iteration++)
    {
        schedule_generation(init,constration,rank);    //调度生成方案
        evolution(priority_gene,random_gene,rank); //重复进行进化
        if(this->result>decode[rank[0]][0])
        {
            this->result=decode[rank[0]][0];
            for(int i=0;i<Activity::num;++i)
            {
                this->result_arr[i]=decode[rank[0]][i];
            }
        }

    }

    //设置结果值
    finish=true;

}












void GA_FBI::initpopulation()  //创建种群 初始化种群
{
    float temp;
        //设置随机数种子
    for (int i = 0; i < 5 * (Activity::num - 2); i++)
    {
        for (int j = 0; j < Activity::num; j++) //优先级基因
        {

            temp = static_cast<float> (rand() % 99+1) / 100;
            chromosome[i][j] = temp;
        }
        for (int j = 122 + 0; j < 122 + Activity::num; j++) //延迟时间基因
        {
            temp = static_cast<float> (rand() % 99+1) / 100;
            chromosome[i][j] = temp;
        }
    }
    //打印一下种群
    //for (int i = 0; i < 3 * (num - 2); i++)
    //{
    //	for (int j = 0; j < num; j++) //优先级基因
    //	{
    //
    //		cout << std::left<<std::setw(8)<<chromosome[i][j];
    //	}
    //	for (int j = 122 + 0; j < 122 + num; j++) //延迟时间基因
    //	{
    //
    //		cout << std::left << std::setw(8) << chromosome[i][j];
    //	}
    //	cout << endl;
    //}
}


void GA_FBI::decode_pr(Initialize *init,const QVector<QVector<int>>&constration)  //计算解码参数llp 和lcp
{
    QVector<QVector<int>> copy_constration(constration);

    //无资源约束生成关键路径

    std::vector<int> v1;
    int flag = 0;
    while(flag<Activity::num)
    {
        //清除容器v1
        v1.clear();
        //先找到已经没有前驱的活动
        for (int i = 0; i < Activity::num; i++)
        {
            if (copy_constration[i].size() == 0)
            {
                v1.push_back(i+1);
                flag++;
                copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
            }
        }
        //确定容器v1中的活动时间
        for (auto it : v1)
        {
            if (constration[it-1].size() == 0)
            {
                start[it-1] = 0;
            }
            else
            {
                int result = 0;
                for (auto at : constration[it-1])
                {
                    result = std::max(result,(start[at-1] + init->work[at-1]->duration));
                }
                start[it-1] = result;
            }
        }
        //把v1中的活动在copy_constration中清除掉
        for (auto it : v1)
        {
            for (int i = 0; i < Activity::num; i++)
            {
                for (auto at = copy_constration[i].begin(); at!= copy_constration[i].end();)
                {
                    if (*at==it)
                    {
                        at=copy_constration[i].erase(at);
                    }
                    else
                    {
                        at++;
                    }
                }
            }
        }
    }


    //计算每个活动对应的llp和lcp
    int result=0;
    for (int i = 0; i < Activity::num; i++)
    {
        result = std::max(result,start[i]+init->work[i]->duration);
    }
    lcp = result;

    for (int i = 0; i < Activity::num; i++)
    {
        llp[i] = lcp - start[i];
    }
}




void GA_FBI::first_decode_delay(Initialize *init,const QVector<QVector<int>>&constration)
{
    decode_pr(init,constration);//更新llp数组和lcp
    //float temp;
    for (int i = 0; i < Activity::num; i++)
    {
        maxduration = std::max(maxduration, init->work[i]->duration);
    }
    for(int i=0;i<(Activity::num-2)*5;i++)
    {
        for (int j = 0; j < Activity::num; j++) //解码优先级
        {
            priority_delay[i][j] = static_cast<float>(llp[j]) / lcp * ((1 + chromosome[i][j]) / 2);
        }
        for (int j = 0 + 122; j < 122 + Activity::num; j++) //解码延迟时间
        {
            priority_delay[i][j] = static_cast<float>(chromosome[i][j] * 1.5 * maxduration);
        }
    }

}




void GA_FBI::decode_delay(const int rank[])
{
    for (int i = (Activity::num-2)*3/4; i < (Activity::num - 2) * 5; i++)
    {
        for (int j = 0; j < Activity::num; j++) //解码优先级
        {
            priority_delay[rank[i]][j] = static_cast<float>(llp[j]) / lcp * ((1 + chromosome[rank[i]][j]) / 2);
        }
        for (int j = 0 + 122; j < 122 + Activity::num; j++) //解码延迟时间
        {
            priority_delay[rank[i]][j] = static_cast<float>(chromosome[rank[i]][j] * 1.5 * maxduration);
        }
    }
}



void GA_FBI::first_schedule_generation(Initialize *init,const QVector<QVector<int>>&constration)   //遗传算法进行迭代
{
    first_decode_delay(init,constration); //更新种群优先级和延迟时间
    //通过优先级和延迟时间生成调度方案
    for(int m=0;m<(Activity::num-2)*5;m++)  //每个基因 进行一次生成方案
    {
        QVector<int>Sg;  //已完成调度的活动
        QVector<int> Eg; //可以进行调度的活动
        QVector<QVector<int>>copy_constration(constration);
        Sg.clear();
        Eg.clear();
        int t = 0, g = 1;
        int end[500] = { 0 };
        int max_duration = 0;
        for (int i = 0; i < Activity::num; i++)
        {
            max_duration += init->work[i]->duration;
        }
        //时间资源的数组进行初始化
        for(int i=0;i<Activity::rtype;i++)
        for (int j = 0; j < max_duration; j++)
        {
            resourcep[j][i] = Activity::resource[i];
        }
        //进行调度方案的生成
        while ((int)Sg.size() < Activity::num)
        {

            //更新可以调度的活动集合
            for (int i = 0; i < Activity::num; i++)
            {
                if (copy_constration[i].size()== 0)
                {
                    int span = 0;
                    if (constration[i].size() == 0)
                    {
                        end[i] = 0 + init->work[i]->duration;
                    }
                    else
                    {
                        for (auto it : constration[i])
                        {
                            span = std::max(span, end[it - 1]);
                        }
                    }
                    if (span <= t + static_cast<int>(priority_delay[m][g - 1 + 122]))
                    {
                        Eg.push_back(i); //把满足要求的活动放入将要调度的集合中
                        copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
                    }
                }
            }
            //当可以调度的集合中不为空集时
            while (Eg.size() != 0)
            {
                //挑选其中优先级最高的活动
                float  pri = 0;
                int flag1=-1;  //优先级最高的活动
                for (auto at :  Eg)
                {
                    if (priority_delay[m][at] >= pri)
                    {
                        pri = priority_delay[m][at];
                        flag1 = at;
                    }
                }
                //计算该活动的最早完成时间(根据前驱约束关系)
                int Early_fin = 0;
                for (auto it : constration[flag1])
                {
                    Early_fin = std::max(Early_fin, end[it - 1]);
                }
                Early_fin += init->work[flag1]->duration;
                //计算该活动的最早完成时间（根据资源约束关系）
                int re_delay = 0;

                Flag1:	for (int j = 0; j < Activity::rtype; j++)
                    {
                        if (init->work[flag1]->spend[j])
                        {
                            for (int i = (Early_fin - init->work[flag1]->duration + re_delay); i < Early_fin + re_delay; i++)
                            {
                                if (resourcep[i][j] < init->work[flag1]->spend[j])
                                {
                                    re_delay = i - (Early_fin - init->work[flag1]->duration) + 1;
                                    goto Flag1;
                                }
                            }
                        }
                    }
                //最终计算的延迟时间
                int finish_time = Early_fin + re_delay;
                //更新Sg容器 完成的活动
                Sg.push_back(flag1);
                //更新完成的时间
                end[flag1] = finish_time;
                //迭代次数加一
                g++;
                //更新正在发生的活动，可以调度的活动，还有资源的情况
                Eg.erase(std::find(Eg.begin(), Eg.end(), flag1));
                //先把放入Sg中的活动在copy_constration中清除
                for (int i = 0; i < Activity::num; i++)
                {
                    for (QVector<int>::iterator it = copy_constration[i].begin(); it != copy_constration[i].end();)
                    {
                        if (flag1 == (*it - 1))
                        {
                            it=copy_constration[i].erase(it);
                        }
                        else
                        {
                            it++;
                        }
                    }
                  }
                //更新可以调度的活动集合

                for (int i = 0; i < Activity::num; i++)
                {
                    if (copy_constration[i].size() == 0)
                    {
                        int span = 0;
                        if (constration[i].size() == 0)
                        {
                            end[i] = 0 +init->work[i]->duration;
                        }
                        else
                        {
                            for (auto it : constration[i])
                            {
                                span = std::max(span, end[it - 1]);
                            }
                        }
                        if (span <= t + static_cast<int>(priority_delay[m][g - 1 + 122]))
                        {
                            Eg.push_back(i); //把满足要求的活动放入将要调度的集合中
                            copy_constration[i].push_back(-1); //加入过的活动之后不再安排 加入-1
                        }
                    }
                }
                //更新时间对应的资源约束
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[flag1]->spend[j])
                    {
                        for (int i = finish_time -init->work[flag1]->duration; i < finish_time; i++)
                        {
                            resourcep[i][j] -=init->work[flag1]->spend[j];
                        }
                    }
                }

            }



            int min_t = 10000;
            for (auto it : Sg)
            {
               if((end[it]>t)&&(min_t>end[it]))
                   min_t=end[it];
            }
            t = min_t;
        }
        //一条基因的解码结束
        int max_time = 0, flag3 = 0;
        for (int i = 0; i < Activity::num; i++)
        {
            if(max_time<end[i])
            {
                max_time = end[i];
                flag3 = i;
            }
        }
        for (int i = 0; i < Activity::num; ++i)
        {
            decode[m][i] = end[i];
        }
        priority_delay[m][244] = max_time;
        //L=2 时候的最大修正
        float max_timepro = max_time;
        for (auto it : constration[flag3])
        {
            max_timepro += static_cast<float>(end[it-1]) / max_time;
            for (auto at : constration[it - 1])
            {
                max_timepro += static_cast<float>(end[at - 1]) / max_time;
            }
        }
        priority_delay[m][245] = max_timepro;
    }
    // 修正最大maxspan
        /*cout << "打印出来所有基因的最大周期和最大修正周期：" << endl;
    for (int i = 0; i < (num - 2) * 5; i++)
    {
        cout << priority_delay[i][244] << "  " << priority_delay[i][245] <<endl;
    }*/
}



void GA_FBI::schedule_generation(Initialize *init,const QVector<QVector<int>>&constration,const int rank[])   //遗传算法进行迭代
{
    decode_delay(rank); //更新种群优先级和延迟时间
    //通过优先级和延迟时间生成调度方案
    for (int m =(Activity::num-2)*3/4; m < (Activity::num - 2) * 5; m++)  //每个基因 进行一次生成方案
    {
        QVector<int>Sg;  //已完成调度的活动
        QVector<int> Eg; //可以进行调度的活动
        QVector<QVector<int>>copy_constration(constration);
        Sg.clear();
        Eg.clear();
        int t = 0, g = 1;
        int end[500] = { 0 };
        int max_duration = 0;
        for (int i = 0; i < Activity::num; i++)
        {
            max_duration += init->work[i]->duration;
        }
        //时间资源的数组进行初始化
        for (int i = 0; i < Activity::rtype; i++)
            for (int j = 0; j < max_duration; j++)
            {
                resourcep[j][i] = Activity::resource[i];
            }
        //进行调度方案的生成
        while (Sg.size() < Activity::num)
        {

            //更新可以调度的活动集合
            for (int i = 0; i < Activity::num; i++)
            {
                if (copy_constration[i].size() == 0)
                {
                    int span = 0;
                    if (constration[i].size() == 0)
                    {
                        end[i] = 0 +init->work[i]->duration;
                    }
                    else
                    {
                        for (auto it : constration[i])
                        {
                            span = std::max(span, end[it - 1]);
                        }
                    }
                    if (span <= t + static_cast<int>(priority_delay[rank[m]][g - 1 + 122]))
                    {
                        Eg.push_back(i); //把满足要求的活动放入将要调度的集合中
                        copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
                    }
                }
            }
            //当可以调度的集合中不为空集时
            while (Eg.size() != 0)
            {
                //挑选其中优先级最高的活动
                float  pri = 0;
                int flag1 = -1;  //优先级最高的活动
                for (auto at : Eg)
                {
                    if (priority_delay[rank[m]][at] >= pri)
                    {
                        pri = priority_delay[rank[m]][at];
                        flag1 = at;
                    }
                }
                //计算该活动的最早完成时间(根据前驱约束关系)
                int Early_fin = 0;
                for (auto it : constration[flag1])
                {
                    Early_fin = std::max(Early_fin, end[it - 1]);
                }
                Early_fin +=init->work[flag1]->duration;
                //计算该活动的最早完成时间（根据资源约束关系）
                int re_delay = 0;

            Flag1:	for (int j = 0; j < Activity::rtype; j++)
            {
                if (init->work[flag1]->spend[j])
                {
                    for (int i = (Early_fin - init->work[flag1]->duration + re_delay); i < Early_fin + re_delay; i++)
                    {
                        if (resourcep[i][j] < init->work[flag1]->spend[j])
                        {
                            re_delay = i - (Early_fin - init->work[flag1]->duration) + 1;
                            goto Flag1;
                        }
                    }
                }
            }
            //最终计算的延迟时间
            int finish_time = Early_fin + re_delay;
            //更新Sg容器 完成的活动
            Sg.push_back(flag1);
            //更新完成的时间
            end[flag1] = finish_time;
            //迭代次数加一
            g++;
            //更新正在发生的活动，可以调度的活动，还有资源的情况
            Eg.erase(std::find(Eg.begin(), Eg.end(), flag1));
            //先把放入Sg中的活动在copy_constration中清除
            for (int i = 0; i < Activity::num; i++)
            {
                for (QVector<int>::iterator it = copy_constration[i].begin(); it != copy_constration[i].end();)
                {
                    if (flag1 == (*it - 1))
                    {
                        it = copy_constration[i].erase(it);
                    }
                    else
                    {
                        it++;
                    }
                }
            }
            //更新可以调度的活动集合

            for (int i = 0; i < Activity::num; i++)
            {
                if (copy_constration[i].size() == 0)
                {
                    int span = 0;
                    if (constration[i].size() == 0)
                    {
                        end[i] = 0 +init->work[i]->duration;
                    }
                    else
                    {
                        for (auto it : constration[i])
                        {
                            span = std::max(span, end[it - 1]);
                        }
                    }
                    if (span <= t + static_cast<int>(priority_delay[rank[m]][g - 1 + 122]))
                    {
                        Eg.push_back(i); //把满足要求的活动放入将要调度的集合中
                        copy_constration[i].push_back(-1); //加入过的活动之后不再安排 加入-1
                    }
                }
            }
            //更新时间对应的资源约束
            for (int j = 0; j < Activity::rtype; j++)
            {
                if (init->work[flag1]->spend[j])
                {
                    for (int i = finish_time - init->work[flag1]->duration; i < finish_time; i++)
                    {
                        resourcep[i][j] -= init->work[flag1]->spend[j];
                    }
                }
            }

            }



            int min_t = 10000;
            for (auto it : Sg)
            {
                if ((end[it] > t) && (min_t > end[it]))
                    min_t = end[it];
            }
            t = min_t;
        }
        //一条基因的解码结束
        int max_time = 0, flag3 = 0;
        for (int i = 0; i < Activity::num; i++)
        {
            if (max_time < end[i])
            {
                max_time = end[i];
                flag3 = i;
            }
        }
        for (int i = 0; i < Activity::num; ++i)
        {
            decode[rank[m]][i] = end[i];
        }

        priority_delay[rank[m]][244] = max_time;
        //L=2 时候的最大修正
        float max_timepro = max_time;
        for (auto it : constration[flag3])
        {
            max_timepro += static_cast<float>(end[it - 1]) / max_time;
            for (auto at : constration[it - 1])
            {
                max_timepro += static_cast<float>(end[at - 1]) / max_time;
            }
        }
        priority_delay[rank[m]][245] = max_timepro;
    }
    // 修正最大maxspan
    /*cout << "打印出来所有基因的最大周期和最大修正周期：" << endl;
    for (int i = 0; i < (num - 2) * 5; i++)
    {
        cout << priority_delay[i][244] << "  " << priority_delay[i][245] << endl;
    }*/
}


void GA_FBI::evolution(std::vector<int>& v1, std::vector<int>& v2, int rank[])  //进化操作
{
    //先修正rank数组解码之后的的顺序
    for (int i = 0; i < (Activity::num - 2) * 5; i++)
    {
        rank[i] = i;
    }
    //对所有优先级修正的最大跨度进行排序
    for (int i = 1; i < (Activity::num - 2) * 5; i++)
    {
        for (int j = 0; j < (Activity::num - 2) * 5 - i; j++)
        {
            if (priority_delay[rank[j]][245] > priority_delay[rank[j+1]][245])
            {
                int temp = rank[j];
                rank[j] = rank[j + 1];
                rank[j + 1] = temp;
            }
        }
    }

    //把上次的先清理掉
    v1.clear();
    v2.clear();
    //排序完成之后把最优秀的15%进行存储到priority_gene中
    for (int i = 0; i < (Activity::num - 2) * 3/4; i++)
    {
        v1.push_back(rank[i]);
    }
    //把最劣质的20%存储在random_gene中
    for (int i = (Activity::num - 2) *4; i < (Activity::num - 2) * 5; i++)
    {
        v2.push_back(rank[i]);
    }
    //进行交叉的操作
    for (int i = (Activity::num - 2) * 3 / 4; i < (Activity::num - 2) * 4; i++)
    {
        //对优先级基因进行交叉
        for (int j = 0; j < Activity::num; j++)
        {
            float number = static_cast<float>(std::rand() % 100) / 1000;
            int pr_rand = rand() % ((Activity::num - 2) * 3 / 4);
            if (number > 0.3)
            {
                chromosome[rank[i]][j] = chromosome[rank[pr_rand]][j];
            }
        }

        //对延迟时间进行交叉

        for (int j = 0 + 122; j < Activity::num + 122; j++)
        {
            float number = static_cast<float>(std::rand() % 100) / 1000;
            int pr_rand = rand() % ((Activity::num - 2) * 3 / 4);
            if (number > 0.3)
            {
                chromosome[rank[i]][j] = chromosome[rank[pr_rand]][j];
            }
        }
    }

    //把对坏的百分之20进行随机生成
    float temp = 0;
    for (auto i:v2)
    {
        for (int j = 0; j < Activity::num; j++) //优先级基因
        {

            temp = static_cast<float> (rand() % 99 + 1) / 100;
            chromosome[i][j] = temp;
        }
        for (int j = 122 + 0; j < 122 + Activity::num; j++) //延迟时间基因
        {
            temp = static_cast<float> (rand() % 99 + 1) / 100;
            chromosome[i][j] = temp;
        }
    }
}








