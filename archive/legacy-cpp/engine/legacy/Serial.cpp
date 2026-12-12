#include "Serial.h"


int Serial::get_bar_value()
{
    return finish? 100:0;
}

void Serial::set_parameters()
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

QString Serial::get_current_text()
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


void Serial::run(Initialize *init)
{
    //生成基因
    QVector<QVector<int>>constration;
    int code[1000]={0};
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }

    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系
    QVector<int> v1;
    v1.clear();
    int digit = 0;
    while (digit < Activity::num)
    {
        //先找到已经没有前驱的活动
        for (int i = 0; i <Activity::num; i++)
        {
            if (copy_constration[i].size() == 0)
            {
                v1.push_back(i + 1);
                copy_constration[i].push_back(-1); //安排过的活动之后不再安排 加入-1
            }
        }
        //v1中的活动就是待安排的活动

        //基于 赌轮盘选择活动
        int number = static_cast<int> (v1.size());
        int flag2 = 0; //记录被选择的活动
        if (number == 1)
        {
            code[digit++] = v1[0];
            flag2 = v1[0];
        }
        else
        {
            int random_value=rand()%(v1.size());
            code[digit++] = v1[random_value];
            flag2 = v1[random_value];
        }


        //把被选择中的活动flag2在copy_constration中清除掉
        for (int i = 0; i <Activity::num; i++)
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


    //解码基因
    int max_duration=0;
    for (int i = 0; i <Activity::num; i++)
    {
        max_duration +=init->work[i]->duration;
    }
    //活动的顺序有了，只考虑资源约束
    //先初始化资源数组
    for (int j = 0; j <Activity::rtype; j++)
    {
        for (int t = 0; t < max_duration; t++)
        {
            resource[t][j] = Activity::resource[j];
        }
    }
    int max_span = 0;  //记录最大周期

    for (int m = 0; m <Activity::num; m++)
    {
        int max_start = 0;
        int act = code[m] - 1;
        for (auto it : constration[act])
        {
            max_start = std::max(max_start, start[it - 1] + init->work[it - 1]->duration);
        }

        int delay = 0;
    Flag1:	for (int j = 0; j <Activity::rtype; j++)
    {
        if (init->work[act]->spend[j])
        {
            for (int i = (max_start + delay); i < max_start + init->work[act]->duration + delay; i++)
            {
                if (resource[i][j] <init->work[act]->spend[j])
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
                resource[i][j] -= init->work[act]->spend[j];
            }
        }

    }
    }
    result = max_span;
    finish=true;
    //qDebug()<<"最短周期为："<<result;
}


