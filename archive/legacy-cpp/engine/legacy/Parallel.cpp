#include "Parallel.h"


int  Parallel::get_bar_value()
{
    return finish? 100:0;
}

void Parallel::set_parameters()
{
    setWindowTitle("设置参数");
    QFormLayout*layout=new QFormLayout(this);
    //QLineEdit*pop=new QLineEdit(this);
    //layout->addRow("种群",pop);
    //设置主布局

    this->setLayout(layout);

    //设置大小
    this->setMinimumWidth(300);

    //去掉对话框的右边问号按钮

    Qt::WindowFlags flags=this->windowFlags();
    flags &=~Qt::WindowContextHelpButtonHint;
    this->setWindowFlags(flags);
    QLabel *label=new QLabel("该求解器没有参数",this);
    label->setAlignment(Qt::AlignCenter);
    layout->addRow(label);
    this->exec();
}



QString Parallel::get_current_text()
{
    //如果当前代码运行完了 返回当前的文本信息
    QString result;
    if(finish)
    {
        result="Length : "+QString::number(this->result)+"\nstart:";
        result+="[ ";
        for(int i=0;i<Activity::num-1;++i)
        {
            result+=QString::number(this->start[i])+" ,";
        }
        result+=QString::number(this->start[Activity::num-1])+" ]";
    }
    return result;
}




void Parallel::run(Initialize *init)
{
    //生成基因
    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }

    int max_duration=0;
    for (int i = 0; i <Activity::num; i++)
    {
        max_duration +=init->work[i]->duration;
    }

    QVector<QVector<int>>constration_copy(constration);
    QVector<int>v1;    //已经安排活动的数组
    QVector<int> v2;  // 正在安排活动的数组
    QVector<int> v3;  //决策集
    int time = 0;
    int t;   //每个阶段的时间

    for (int j = 0; j <Activity::rtype; j++)       //初始化动态资源时间数组
    {
        for (int i = 0; i <= max_duration; i++)
        {
            resource[i][j] = Activity::resource[j];
        }
    }


    while ((v1.size()+v2.size())< Activity::num)
    {
        //第一个阶段

        //更新时间节点
        if (v2.size() == 0) t= 0;
        else
        {
            t = INT_MAX;
            for (auto it : v2)
            {
                t = std::min(t,start[it - 1] + init->work[it-1]->duration);
            }
        }

        //更新正在发生活动的集合
        for (auto it=v2.begin();it!=v2.end();)
        {
            if ((start[*it - 1] + init->work[*it - 1]->duration) <= t)
            {
                v1.push_back(*it);   //更新已经完成的活动集合


                //更新资源和决策集

                for (int i = start[*it- 1]; i <= start[*it- 1] +init->work[*it - 1]->duration; i++)
                {
                    for (int j = 0; j < Activity::rtype; j++)
                    {
                        resource[i][j] += init->work[v2[0] - 1]->spend[j];
                    }
                }

                it=v2.erase(it);   //从正在发生的活动中刨去已经发生的活动
            }
            else
            {
                it++;
            }

        }

        //计算决策集合

        for (QVector<int>::iterator it = v1.begin(); it != v1.end();it++)            //把完整集中包含的元素在前驱中去掉
        {
            for (int i = 0; i < Activity::num; i++)
            {
                for (QVector<int>::iterator at = constration_copy[i].begin(); at != constration_copy[i].end();)
                {
                    if (*at == *it)
                    {
                        at = constration_copy[i].erase(at);
                    }
                    else
                    {
                        at++;
                    }
                }
            }
        }
        // 已经完成的活动不能当选决策集
            for (auto it = v1.begin(); it != v1.end(); it++)
            {
                if(constration_copy[*it - 1].size()==0)
                constration_copy[*it - 1].push_back(-1);
            }

            //正在进行的活动不能当选决策集
            for (auto it = v2.begin(); it != v2.end(); it++)
            {
                if (constration_copy[*it - 1].size() == 0)
                    constration_copy[*it - 1].push_back(-1);
            }


        //查找约束为零的活动加入到决策集合中
        for (QVector<QVector<int>>::iterator it = constration_copy.begin(); it != constration_copy.end(); it++)
        {
            bool flag = true;
            for (int j = 0; j < Activity::rtype; j++)
            {
                if (resource[t][j] < init->work[it-constration_copy.begin()]->spend[j])
                    flag = false;
            }
            if ((it->size() == 0)&&flag)   //资源和前驱约束都满足
            {
                v3.push_back(it-constration_copy.begin()+ 1);
            }
        }


        //步骤二 计算决策集合中的优先度 开始进行调度

        while (v3.size())
        {

            //以决策集中随机一个为最优先优先级
            int act = 0;
            int index = 0;
            if (v3.size() == 1)
            {
                start[v3[0] - 1] = t;
                act = v3[0]-1;
                index = 0;
                v2.push_back(v3[0]);   //把决策集中的一个元素放入到进行集中
            }
            else
            {
                index = rand() % (v3.size());
                start[v3[index] - 1] = t;
                act = v3[index]-1;
                v2.push_back(v3[index]);   //把决策集中的一个元素放入到进行集中
            }


            //计算资源

            for (int i = start[act]; i <= start[act] + init->work[act]->duration; i++)
            {
                for (int j = 0; j < Activity::rtype; j++)
                {
                    resource[i][j] -= init->work[act]->spend[j];
                }
            }

            //计算决策集
            v3.erase(v3.begin()+index);

             // 计算决策集中剩余活动是否满足资源约束

            for (auto it = v3.begin(); it != v3.end();)
            {
                bool f = true;
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (resource[t][j] < init->work[*it - 1]->spend[j])
                        f = false;
                }
                if (!f) it = v3.erase(it);
                else
                    it++;
            }

        }
        time++;  //并行调度阶段的次数
    }
    result = start[0];
    finish=true;
    //qDebug()<<"最短周期为："<<result;
}
