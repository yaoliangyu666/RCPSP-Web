#include "DBGA.h"



int DBGA::get_bar_value()
{
    return 100*(current_iteration)/(iteration_num+1);
}



void DBGA::set_parameters()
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

QString DBGA::get_current_text()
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




void DBGA::run(Initialize *init)
{

    //先初始化约束
    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);
    //复制一下各资源的约束关系
    for (int i = 0; i < Activity::num; i++)
    {
        max_duration += init->work[i]->duration;
    }
    //进行运行
    init_population();
    int value=the_first_step(init,constration,0,1);
    the_second_step(init);
    the_third_step(init,constration,value,0,pop_size);
    current_iteration+=1;
    //设置结果值
    finish=true;

}



void DBGA::init_population()  //建立种群基因
{
    //随机生成pop_size个左种群和右种群
    for (int k = 0; k < pop_size; ++k)
    {
        for (int i = 0; i < Activity::num; ++i)
        {
            population_lcode[k][i] = rand() % 1000;
            population_rcode[k][i] = population_lcode[k][i];
        }
    }
}


void DBGA::ldecode(Initialize *init,const QVector<QVector<int>>&constration,int population_code[][500], int population_decode[][500],int start_index,int end_index)
{
    //对种群进行串行解码调度
    for (int k = start_index; k < end_index; k++)
    {

        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }

        int max_span = 0;  //记录最大周期
        QVector<QVector<int>> constration_copy(constration);
        QVector<int>v1;
        v1.clear();
        int digit = 0;
        while (digit < Activity::num)
        {
            int max_start = 0;  //先把开始时间设置为0
            //先确定可以选的活动
            for (int i = 0; i < Activity::num; i++)
            {
                if (constration_copy[i].size() == 0)
                {
                    v1.push_back(i + 1);
                    constration_copy[i].push_back(-1);
                }
            }

            //先找到优先级最低的
            int max_pri = INT_MAX;
            if (v1.size())
            {
                max_pri = v1[0] - 1;
                int max_num = population_code[k][v1[0] - 1];
                for (auto it : v1)
                {
                    if (population_code[k][it - 1] < max_num)
                    {
                        max_pri = it - 1;
                    }
                }
            }

            //找到该活动前驱活动对应的最早开始时间
            for (auto it : constration[max_pri])
            {
                max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
            }

            int delay = 0;
            //检测资源约束可行
        Flag:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[max_pri]->duration + delay; i++)
                {
                    if (resourcep[i][j] <init->work[max_pri]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
                    }
                }
            }
        }

        max_start += delay;  //最早开始时间
        population_decode[k][max_pri] = max_start;
        start[max_pri] = max_start;
        max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = max_start; i < max_start + init->work[max_pri]->duration; i++)
                {
                    resourcep[i][j] -=init->work[max_pri]->spend[j];
                }
            }
        }

        //去除constration_copy中已经安排过的活动
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto it = constration_copy[i].begin(); it != constration_copy[i].end();)
            {
                if ((*it) == (max_pri + 1))
                {
                    it = constration_copy[i].erase(it);
                }
                else
                {
                    it++;
                }
            }
        }

        //在v1中除去选中的活动
        for (auto it = v1.begin(); it != v1.end();)
        {
            if ((*it - 1) == max_pri)
            {
                it = v1.erase(it);
                break;
            }
            else
            {
                it++;
            }
        }
        digit++;
        }
    }


}


void DBGA::rdecode(Initialize *init,const QVector<QVector<int>>&constration,int population_code[][500], int population_decode[][500], int start_index, int end_index)
{
    if(Activity::num>=32&&Activity::num<=122)
    {
        //对种群进行串行解码调度
        for (int k = start_index; k < end_index; k++)
        {

            //先初始化资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t < max_duration; t++)
                {
                    resourcep[t][j] = Activity::resource[j];
                }
            }

            QVector<int>v1;  //v1为决定集
            bool visit[500] = { false };
            int digit = 0;
            while (digit < Activity::num)
            {
                int max_start = max_duration - 10;  //先把开始时间设置
                v1.clear();
                //首先初始化v1
                for (int i = 0; i < Activity::num; ++i)
                {
                    if (!visit[i]) v1.push_back(i + 1);
                }

                bool flag[500] = { false };
                for (int i = 0; i < Activity::num; ++i)
                {
                    if (!visit[i])
                    {
                        for (auto it : constration[i])
                        {
                            flag[it - 1] = true;
                        }
                    }
                }

                for (auto it = v1.begin(); it != v1.end();)
                {
                    if (flag[*it - 1])
                    {
                        it = v1.erase(it);
                    }
                    else
                    {
                        it++;
                    }
                }


                //先找到优先级最高的
                int max_pri = -1;
                if (v1.size())
                {
                    max_pri = v1[0] - 1;
                    int max_num = population_code[k][v1[0] - 1];
                    for (auto it : v1)
                    {
                        if (population_code[k][it - 1] > max_num)
                        {
                            max_pri = it - 1;
                        }
                    }
                }

                visit[max_pri] = true;  //做标记

                QVector<int>back;  //存储该活动的后继
                for (int i = 0; i < Activity::num; i++)
                {
                    for (auto it = constration[i].begin(); it != constration[i].end(); it++)
                    {
                        if ((*it - 1) == max_pri)
                        {
                            back.push_back(i + 1);
                        }
                    }
                }
                for (auto it : back)
                {
                    max_start = std::min(max_start, start[it - 1] - init->work[max_pri]->duration);
                }

                int delay = 0;
            Flag:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start + init->work[max_pri]->duration - delay; i++)
                        {
                            if (resourcep[i][j] < init->work[max_pri]->spend[j])
                            {
                                delay += (max_start +init->work[max_pri]->duration - delay - i);
                                goto Flag;
                            }
                        }
                    }
                }

                max_start -= delay;  //最早开始时间
                population_decode[k][max_pri] = max_start;
                start[max_pri] = max_start;

                //减去消耗的资源
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = max_start; i < max_start +init->work[max_pri]->duration; i++)
                        {
                            resourcep[i][j] -=init->work[max_pri]->spend[j];
                        }
                    }
                }

                digit++;
            }

        }
    }


}


void DBGA::sub_ldecode(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index,bool flag[])
{
    int all_num =(B1.size() + B2.size() + core.size() + 2);
    //对种群进行串行解码调度
    for (int k = start_index; k < end_index; k++)
    {

        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }

        int max_span = 0;  //记录最大周期
        QVector<QVector<int>> constration_copy(sub_constration);
        QVector<int>v1;
        v1.clear();
        int digit = 0;
        while (digit < all_num)
        {
            int max_start = 0;  //先把开始时间设置为0
            //先确定可以选的活动
            for (int i = 0; i < Activity::num; i++)
            {
                if (flag[i]&&constration_copy[i].size() == 0)
                {
                    v1.push_back(i + 1);
                    constration_copy[i].push_back(-1);
                }
            }

            //先找到优先级最低的
            int max_pri = INT_MAX;
            if (v1.size())
            {
                max_pri = v1[0] - 1;
                int max_num = population_code[k][v1[0] - 1];
                for (auto it : v1)
                {
                    if (population_code[k][it - 1] < max_num)
                    {
                        max_pri = it - 1;
                        max_num = population_code[k][it - 1];
                    }
                }
            }


            //找到该活动前驱活动对应的最早开始时间
            for (auto it : sub_constration[max_pri])
            {
                max_start = std::max(max_start, start[it - 1] + sub_duration[it - 1]);
            }

            int delay = 0;
            //检测资源约束可行
        Flag:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + sub_duration[max_pri] + delay; i++)
                {
                    if (resourcep[i][j] < init->work[max_pri]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
                    }
                }
            }
        }

        max_start += delay;  //最早开始时间
        population_decode[k][max_pri] = max_start;
        start[max_pri] = max_start;
        max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = max_start; i < max_start + sub_duration[max_pri]; i++)
                {
                    resourcep[i][j] -= init->work[max_pri]->spend[j];
                }
            }
        }

        //去除constration_copy中已经安排过的活动
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto it = constration_copy[i].begin(); it != constration_copy[i].end();)
            {
                if ((*it) == (max_pri + 1))
                {
                    it = constration_copy[i].erase(it);
                }
                else
                {
                    it++;
                }
            }
        }

        //在v1中除去选中的活动
        for (auto it = v1.begin(); it != v1.end();)
        {
            if ((*it - 1) == max_pri)
            {
                it = v1.erase(it);
                break;
            }
            else
            {
                it++;
            }
        }
        digit++;
        }
    }


}


void DBGA::sub_rdecode(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index,bool flag[])
{
    int all_num =static_cast<int>(B1.size() + B2.size() + core.size() + 2);
    if (Activity::num >= 32 && Activity::num <= 122)
    {
        //对种群进行串行解码调度
        for (int k = start_index; k < end_index; k++)
        {

            //先初始化资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t < max_duration; t++)
                {
                    resourcep[t][j] = Activity::resource[j];
                }
            }

            QVector<int>v1;  //v1为决定集
            bool visit[500] = { false };
            int digit = 0;
            while (digit < all_num)
            {
                int max_start = max_duration - 10;  //先把开始时间设置
                v1.clear();
                //首先初始化v1
                for (int i = 0; i < Activity::num; ++i)
                {
                    if (!visit[i]&&flag[i]) v1.push_back(i + 1);
                }

                bool flag_arr[500] = { false };
                for (int i = 0; i < Activity::num; ++i)
                {
                    if (!visit[i])
                    {
                        for (auto it : sub_constration[i])
                        {
                            flag_arr[it - 1] = true;
                        }
                    }
                }

                for (auto it = v1.begin(); it != v1.end();)
                {
                    if (flag_arr[*it - 1])
                    {
                        it = v1.erase(it);
                    }
                    else
                    {
                        it++;
                    }
                }


                //先找到优先级最高的
                int max_pri = -1;
                if (v1.size())
                {
                    max_pri = v1[0] - 1;
                    int max_num = population_code[k][v1[0] - 1];
                    for (auto it : v1)
                    {
                        if (population_code[k][it - 1] > max_num)
                        {
                            max_pri = it - 1;
                            max_num = population_code[k][it - 1];
                        }
                    }
                }
                visit[max_pri] = true;  //做标记

                QVector<int>back;  //存储该活动的后继
                for (int i = 0; i < Activity::num; i++)
                {
                    for (auto it = sub_constration[i].begin(); it != sub_constration[i].end(); it++)
                    {
                        if ((*it - 1) == max_pri)
                        {
                            back.push_back(i + 1);
                        }
                    }
                }
                for (auto it : back)
                {
                    max_start = std::min(max_start, start[it - 1] - sub_duration[max_pri]);
                }

                int delay = 0;
            Flag:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start + sub_duration[max_pri] - delay; i++)
                        {
                            if (resourcep[i][j] < init->work[max_pri]->spend[j])
                            {
                                delay += (max_start + sub_duration[max_pri] - delay - i);
                                goto Flag;
                            }
                        }
                    }
                }

                max_start -= delay;  //最早开始时间
                population_decode[k][max_pri] = max_start;
                start[max_pri] = max_start;

                //减去消耗的资源
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = max_start; i < max_start + sub_duration[max_pri]; i++)
                        {
                            resourcep[i][j] -= init->work[max_pri]->spend[j];
                        }
                    }
                }

                digit++;
            }
        }
    }


}



void DBGA::connect_node(const QVector<QVector<int>>&constration,int start_node,int end_node,bool visited[],bool arrange[],std::queue<int>&que)
{
    if (visited[end_node - 1])
    {
        bool flag = false;
        for (auto it : sub_constration[start_node - 1])
        {
            if (it == end_node)
            {
                flag = true;
            }
        }
        if(!flag)
        {
            sub_constration[start_node - 1].push_back(end_node);
        }
        if (arrange[end_node - 1])
        {
            que.push(end_node);
            arrange[end_node - 1] = false;
        }
        return;
    }
    else
    {
        for (auto it : constration[end_node - 1])
        {
            connect_node(constration,start_node, it, visited,arrange,que);
        }
    }
}



void DBGA::left_SGS(Initialize *init,int population_code[][500],int population_decode[][500],int start_index,int end_index,bool flag[])
{
    int all_num = (B1.size() + B2.size() + core.size() + 2);
    //对种群进行串行解码调度
    for (int k = start_index; k < end_index; k++)
    {

        //先初始化资源数组
        for (int j = 0; j < Activity::rtype; j++)
        {
            for (int t = 0; t < max_duration; t++)
            {
                resourcep[t][j] = Activity::resource[j];
            }
        }

        QVector<QVector<int>> constration_copy(sub_constration);
        QVector<int>v1;
        v1.clear();
        QVector<int>cur_v1(B1);  //做一个当前可以安排的活动
        QVector<int>cur_v2(B2);  //做一个当前可以安排的活动
        cur_v1.push_back(Activity::num);
        cur_v2.push_back(1);

        int cur_duration[500] = { 0 };//调度时间的活动长度
        //初始化该持续数组cur_duration
        for (auto i : B1)
        {
            cur_duration[i - 1] = sub_duration[i - 1];
        }
        for (auto i : core)
        {
            cur_duration[i - 1] = sub_duration[i - 1];
        }
        for (auto i : B2)
        {
            cur_duration[i - 1] = init->work[i-1]->duration;
        }


        int digit = 0;
        while (digit < all_num)
        {
            int max_start = 0;  //先把开始时间设置为0
            //先确定可以选的活动



            //先找到优先级最低的
            int max_pri = INT_MAX;


            //先安排B1中的活动和首节点
            if(digit<=B1.size())
            {
                for (auto i : cur_v1)
                {
                    if (constration_copy[i - 1].size() == 0)
                    {
                        v1.push_back(i);
                        constration_copy[i - 1].push_back(-1);
                    }
                }

                 if (v1.size())
                 {
                    max_pri = v1[0] - 1;
                    int max_num =Sb[v1[0] - 1];
                    for (auto it : v1)
                    {
                        if (Sb[it - 1] < max_num)
                        {
                            max_pri = it - 1;
                            max_num = Sb[it - 1];
                        }
                    }
                 }





            }
            else if (digit <= (B1.size() + core.size()))
            {
                for (auto i : core)
                {
                    if (constration_copy[i - 1].size() == 0)
                    {
                        v1.push_back(i);
                        constration_copy[i - 1].push_back(-1);
                    }
                }

                if (v1.size())
                {
                    max_pri = v1[0] - 1;
                    int max_num = population_code[k][v1[0] - 1];
                    for (auto it : v1)
                    {
                        if (population_code[k][it - 1] < max_num)
                        {
                            max_pri = it - 1;
                            max_num = population_code[k][it - 1];
                        }
                    }
                }



            }
            else
            {
                for (auto i : cur_v2)
                {
                    if (constration_copy[i - 1].size() == 0)
                    {
                        v1.push_back(i);
                        constration_copy[i - 1].push_back(-1);
                    }
                }


                if (v1.size())
                {
                    max_pri = v1[0] - 1;
                    int max_num = Sb[v1[0] - 1];
                    for (auto it : v1)
                    {
                        if (Sb[it - 1] < max_num)
                        {
                            max_pri = it - 1;
                            max_num = Sb[it - 1];
                        }
                    }
                }




            }


            //找到该活动前驱活动对应的最早开始时间
            for (auto it : sub_constration[max_pri])
            {
                max_start = std::max(max_start, start[it - 1] + cur_duration[it - 1]);
            }


            int delay = 0;
            //检测资源约束可行
        Flag:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start +cur_duration[max_pri] + delay; i++)
                {
                    if (resourcep[i][j] < init->work[max_pri]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag;
                    }
                }
            }
        }

        max_start += delay;  //最早开始时间
        population_decode[k][max_pri] = max_start;
        start[max_pri] = max_start;
        //减去消耗的资源
        for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = max_start; i < max_start + cur_duration[max_pri]; i++)
                {
                    resourcep[i][j] -= init->work[max_pri]->spend[j];
                }
            }
        }

        //去除constration_copy中已经安排过的活动
        for (int i = 0; i < Activity::num; i++)
        {
            for (auto it = constration_copy[i].begin(); it != constration_copy[i].end();)
            {
                if ((*it) == (max_pri + 1))
                {
                    it = constration_copy[i].erase(it);
                }
                else
                {
                    it++;
                }
            }
        }

        //在v1中除去选中的活动
        for (auto it = v1.begin(); it != v1.end();)
        {
            if ((*it - 1) == max_pri)
            {
                it = v1.erase(it);
                break;
            }
            else
            {
                it++;
            }
        }
        digit++;
        }

        //全部安排完了之后再把B2的活动周期长度改回来看看最长周期为多少

        int max_span = 0;
        for (int i = 0; i < Activity::num; ++i)
        {
            if (flag[i])
            {
                max_span = std::max(max_span, population_decode[k][i] + sub_duration[i]);
            }
        }
        population_decode[k][0] = max_span;
    }


}


void DBGA::right_SGS(Initialize *init,int population_code[][500], int population_decode[][500], int start_index, int end_index, bool flag[])
{
    int all_num = static_cast<int>(B1.size() + B2.size() + core.size() + 2);
    if (Activity::num >= 32 && Activity::num <= 122)
    {
        //对种群进行串行解码调度
        for (int k = start_index; k < end_index; k++)
        {

            //先初始化资源数组
            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t < max_duration; t++)
                {
                    resourcep[t][j] = Activity::resource[j];
                }
            }

            QVector<int>v1;  //v1为决定集

            bool visit[500] = { false };

            QVector<int>cur_v1(B1);  //做一个当前可以安排的活动
            QVector<int>cur_v2(B2);  //做一个当前可以安排的活动
            cur_v1.push_back(Activity::num);
            cur_v2.push_back(1);

            int cur_duration[500] = { 0 };//调度时间的活动长度
            //初始化该持续数组cur_duration
            for (auto i : B1)
            {
                cur_duration[i - 1] = init->work[i-1]->duration;
            }
            for (auto i : core)
            {
                cur_duration[i - 1] = sub_duration[i - 1];
            }
            for (auto i : B2)
            {
                cur_duration[i - 1] = sub_duration[i - 1];
            }



            int digit = 0;
            while (digit < all_num)
            {
                int max_start = max_duration - 10;  //先把开始时间设置
                v1.clear();
                //首先初始化v1
                //
                //先找到优先级最高的
                int max_pri = -1;


                if (digit <= B2.size())
                {
                    for (auto i : cur_v2)
                    {
                        if(!visit[i-1])
                        {
                            v1.push_back(i);
                        }
                    }


                    bool flag_arr[500] = { false };
                    for (int i=0;i<Activity::num;++i)
                    {
                        if (!visit[i])
                        {
                            for (auto it : sub_constration[i])
                            {
                                flag_arr[it - 1] = true;
                            }
                        }
                    }

                    for (auto it = v1.begin(); it != v1.end();)
                    {
                        if (flag_arr[*it - 1])
                        {
                            it = v1.erase(it);
                        }
                        else
                        {
                            it++;
                        }
                    }



                    //先找到优先级最高的
                    if (v1.size())
                    {
                        max_pri = v1[0] - 1;
                        int max_num =Sb[v1[0] - 1];
                        for (auto it : v1)
                        {
                            if (Sb[it - 1] > max_num)
                            {
                                max_pri = it - 1;
                                max_num = Sb[it - 1];
                            }
                        }
                    }


                }
                else if(digit<=(B2.size()+core.size()))
                {
                    for (auto i : core)
                    {
                        if (!visit[i - 1])
                        {
                            v1.push_back(i);
                        }
                    }


                    bool flag_arr[500] = { false };
                    for (int i = 0; i < Activity::num; ++i)
                    {
                        if (!visit[i])
                        {
                            for (auto it : sub_constration[i])
                            {
                                flag_arr[it - 1] = true;
                            }
                        }
                    }

                    for (auto it = v1.begin(); it != v1.end();)
                    {
                        if (flag_arr[*it - 1])
                        {
                            it = v1.erase(it);
                        }
                        else
                        {
                            it++;
                        }
                    }

                    //先找到优先级最高的
                    if (v1.size())
                    {
                        max_pri = v1[0] - 1;
                        int max_num = population_code[k][v1[0] - 1];
                        for (auto it : v1)
                        {
                            if (population_code[k][it - 1] > max_num)
                            {
                                max_pri = it - 1;
                                max_num = population_code[k][it - 1];
                            }
                        }
                    }


                }
                else
                {
                    for (auto i : cur_v1)
                    {
                        if (!visit[i - 1])
                        {
                            v1.push_back(i);
                        }
                    }



                    bool flag_arr[500] = { false };
                    for (int i = 0; i < Activity::num; ++i)
                    {
                        if (!visit[i])
                        {
                            for (auto it : sub_constration[i])
                            {
                                flag_arr[it - 1] = true;
                            }
                        }
                    }

                    for (auto it = v1.begin(); it != v1.end();)
                    {
                        if (flag_arr[*it - 1])
                        {
                            it = v1.erase(it);
                        }
                        else
                        {
                            it++;
                        }
                    }



                    //先找到优先级最高的
                    if (v1.size())
                    {
                        max_pri = v1[0] - 1;
                        int max_num = Sb[v1[0] - 1];
                        for (auto it : v1)
                        {
                            if (Sb[it - 1] > max_num)
                            {
                                max_pri = it - 1;
                                max_num = Sb[it - 1];
                            }
                        }
                    }

                }










                visit[max_pri] = true;  //做标记

                QVector<int>back;  //存储该活动的后继
                for (int i = 0; i < Activity::num; i++)
                {
                    if(flag[i])
                    {
                        for (auto it = sub_constration[i].begin(); it != sub_constration[i].end(); it++)
                        {
                            if ((*it - 1) == max_pri)
                            {
                                back.push_back(i + 1);
                            }
                        }
                    }
                }

                for (auto it : back)
                {
                    max_start = std::min(max_start, start[it - 1] - cur_duration[max_pri]);
                }

                int delay = 0;
            Flag:
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = (max_start - delay); i < max_start + cur_duration[max_pri] - delay; i++)
                        {
                            if (resourcep[i][j] < init->work[max_pri]->spend[j])
                            {
                                delay += (max_start + cur_duration[max_pri] - delay - i);
                                goto Flag;
                            }
                        }
                    }
                }

                max_start -= delay;  //最早开始时间
                population_decode[k][max_pri] = max_start;
                start[max_pri] = max_start;

                //减去消耗的资源
                for (int j = 0; j < Activity::rtype; j++)
                {
                    if (init->work[max_pri]->spend[j])
                    {
                        for (int i = max_start; i < max_start + cur_duration[max_pri]; i++)
                        {
                            resourcep[i][j] -= init->work[max_pri]->spend[j];
                        }
                    }
                }

                digit++;
            }

            //全部安排完了之后开始 把B1 中的活动长度换为sub_duration
            //对于B1中的活动来说  全部可以退后开始两者的差值
            int min_span = max_duration;


            if(B1.size())
            {
                for (auto i : B1)
                {
                    population_decode[k][i - 1] = population_decode[k][i - 1] + (init->work[i-1]->duration - sub_duration[i - 1]);
                    min_span = std::min(min_span, population_decode[k][i - 1]);
                }
                population_decode[k][Activity::num - 1] = min_span;
            }
            else
            {
                min_span = population_decode[k][Activity::num - 1];
            }

            for (int j = 0; j < Activity::num; j++)
            {
                if (flag[j])
                {
                    population_decode[k][j] -= min_span;
                }
            }
        }


    }
}

void DBGA::GA_iteration(Initialize *init,int start_index,int end_index,bool visited[])
{
    //先更新右种群 然后更新左种群
    for (int k = start_index; k < end_index; ++k)
    {
        int child_code[100][500];  //每次都有child_num个孩子
        int child_decode[100][500];
        for(int ch_num=0;ch_num<child_num;++ch_num)
        {
            bool flag = rand() % 1;
            int father = 0;
            int mother = 0;
            if (flag)
            {
                father = k;
                int choice1 = rand() % end_index;
                int choice2 = rand() % end_index;
                while (choice1 == choice2)
                {
                    choice2 = rand() % end_index;
                }

                //然后让choice1和choice2进行竞争

                if (population_ldecode[choice1][0] < population_ldecode[choice2][0])
                {
                    mother = choice1;
                }
                else
                {
                    mother = choice2;
                }
            }
            else
            {
                mother = k;

                int choice1 = rand() % end_index;
                int choice2 = rand() % end_index;
                while (choice1 == choice2)
                {
                    choice2 = rand() % end_index;
                }

                //然后让choice1和choice2进行竞争

                if (population_ldecode[choice1][0] < population_ldecode[choice2][0])
                {
                    father = choice1;
                }
                else
                {
                    father = choice2;
                }

            }

            //对其所选的父母进行交叉运算
            int len =static_cast<int>( 0.25 * population_ldecode[father][0]);
            int length = 0;
            if (len)
            {
                length = len + rand() % len;
            }

            //开始从0到 maxspan-length的长度进行遍历 看哪一点出发的时候TRU最大
            int start_act = 0;
            int sub_resource[1000][10];
            //初始化sub_resource

            for (int j = 0; j < Activity::rtype; j++)
            {
                for (int t = 0; t < population_ldecode[father][0]; t++)
                {
                    sub_resource[t][j] =  Activity::resource[j];
                }
            }
            for (int i = 0; i <  Activity::num; i++)
            {
                if (visited[i])
                {
                    for (int j = 0; j <  Activity::rtype; ++j)
                    {
                        for (int t = population_ldecode[father][i]; t < population_ldecode[father][i] + sub_duration[i]; t++)
                        {
                            sub_resource[t][j] -= init->work[i]->spend[j];
                        }
                    }
                }

            }
            double TUR = 0;
            double RUR[1000] = {0};
            for (int i = 0; i < population_ldecode[father][0]; ++i)
            {
                RUR[i] = 0;
                for (int j = 0; j <  Activity::rtype; ++j)
                {
                    RUR[i] += static_cast<double>( Activity::resource[j] - sub_resource[i][j]) /  Activity::resource[j];
                }
                RUR[i] /= 4;
                TUR += RUR[i];
            }
            double max_TUR = TUR;
            for (int i = 1; i < population_ldecode[father][0] - length; ++i)
            {
                TUR -= RUR[i - 1];
                TUR += RUR[length - 1 + i];
                if (TUR > max_TUR)
                {
                    start_act = i;
                    max_TUR = TUR;
                }
            }

            //开始定义 交叉区间的 左右边界 st 和 en
            int st = start_act;
            int en = start_act + length;

            //开始进行交叉操作

            for (int i = 0; i <  Activity::num; ++i)
            {
                if (visited[i])
                {
                    if (population_ldecode[mother][i] >= en)
                    {
                        child_code[ch_num][i] = population_lcode[mother][i] + 30;
                    }
                    else if(population_ldecode[mother][i] + sub_duration[i] <= st)
                    {
                        child_code[ch_num][i] = population_lcode[mother][i] -30;
                    }
                    else
                    {
                        child_code[ch_num][i] = population_lcode[father][i];
                    }
                }
            }
        }
        //两个孩子的基因生成之后 对孩子进行 Diversification
        QVector<int>v;
        for (int i = 0; i <  Activity::num; ++i)
        {
            if (visited[i])
            {
                v.push_back(i + 1);
            }
        }

        for(int ch_num=0;ch_num<child_num;++ch_num)
        {
            int num_diver = static_cast<int>(core.size()) / 10;
            while (num_diver--)
            {
                int random_num = rand() % (v.size());
                int random_digit = rand() %  Activity::num;
                bool random_flag = rand() % 1;
                if (random_flag)
                {
                    child_code[ch_num][v[random_num] - 1] += random_digit;
                }
                else
                {
                    child_code[ch_num][v[random_num] - 1] -= random_digit;
                }
            }
        }


        //对两个生成的孩子进行解码
        //由于是生成的左调度 所以对其进行右调度解码
        right_SGS(init,child_code, child_decode, 0, child_num, visited);

        //之后开始进行替换操作
        int min_span = population_rdecode[start_index][0];
        int min_act = start_index;
        for (int i = start_index; i < end_index; ++i)
        {
            if (population_rdecode[i][0] < min_span)
            {
                min_act = i;
                min_span = population_rdecode[i][0];
            }
        }

        //判断目前更新的活动是不是最优的活动
        int min_child = 0;
        if (child_decode[0][0] > child_decode[1][0])
        {
            min_child = 1;
        }

        if (min_act == k)
        {
            if(child_decode[min_child][0] < min_span)
            {
                //更新原来的调度
                for (int i = 0; i <Activity::num; ++i)
                {
                    if (visited[i])
                    {
                        population_rcode[k][i] = child_code[min_child][i];
                    }
                }
            }
        }
        else
        {
            //更新原来的调度
            for (int i = 0; i < Activity::num; ++i)
            {
                if (visited[i])
                {
                    population_rcode[k][i] = child_code[min_child][i];
                }
            }
        }
    }



    //更新左种群  和右种群相似


    for (int k = start_index; k < end_index; ++k)
    {
        int child_code[100][500];  //每次都有两个孩子
        int child_decode[100][500];
        for (int ch_num = 0; ch_num < child_num; ++ch_num)
        {
            bool flag = rand() % 1;
            int father = 0;
            int mother = 0;
            if (flag)
            {
                father = k;
                int choice1 = rand() % end_index;
                int choice2 = rand() % end_index;
                while (choice1 == choice2)
                {
                    choice2 = rand() % end_index;
                }

                //然后让choice1和choice2进行竞争

                if (population_ldecode[choice1][0] < population_ldecode[choice2][0])
                {
                    mother = choice1;
                }
                else
                {
                    mother = choice2;
                }
            }
            else
            {
                mother = k;

                int choice1 = rand() % end_index;
                int choice2 = rand() % end_index;
                while (choice1 == choice2)
                {
                    choice2 = rand() % end_index;
                }

                //然后让choice1和choice2进行竞争

                if (population_rdecode[choice1][0] < population_rdecode[choice2][0])
                {
                    father = choice1;
                }
                else
                {
                    father = choice2;
                }

            }

            //对其所选的父母进行交叉运算
            int len = static_cast<int>(0.25 * population_rdecode[father][0]);
            int length =0;
            if (len)
            {
               length = len + rand() % len;
            }

            //开始从0到 maxspan-length的长度进行遍历 看哪一点出发的时候TRU最大
            int start_act = 0;
            int sub_resource[1000][10];
            //初始化sub_resource

            for (int j = 0; j <  Activity::rtype; j++)
            {
                for (int t = 0; t < population_rdecode[father][0]; t++)
                {
                    sub_resource[t][j] =  Activity::resource[j];
                }
            }
            for (int i = 0; i <  Activity::num; i++)
            {
                if (visited[i])
                {
                    for (int j = 0; j <  Activity::rtype; ++j)
                    {
                        for (int t = population_rdecode[father][i]; t < population_rdecode[father][i] + sub_duration[i]; t++)
                        {
                            sub_resource[t][j] -= init->work[i]->spend[j];
                        }
                    }
                }

            }
            double TUR = 0;
            double RUR[1000] = {0};
            for (int i = 0; i < population_rdecode[father][0]; ++i)
            {
                RUR[i] = 0;
                for (int j = 0; j <  Activity::rtype; ++j)
                {
                    RUR[i] += static_cast<double>( Activity::resource[j] - sub_resource[i][j]) /  Activity::resource[j];
                }
                RUR[i] /= 4;
                TUR += RUR[i];
            }
            double max_TUR = TUR;
            for (int i = 1; i < population_rdecode[father][0] - length; ++i)
            {
                TUR -= RUR[i - 1];
                TUR += RUR[length - 1 + i];
                if (TUR > max_TUR)
                {
                    start_act = i;
                    max_TUR = TUR;
                }
            }

            //开始定义 交叉区间的 左右边界 st 和 en
            int st = start_act;
            int en = start_act + length;

            //开始进行交叉操作

            for (int i = 0; i <  Activity::num; ++i)
            {
                if (visited[i])
                {
                    if (population_rdecode[mother][i] >= en)
                    {
                        child_code[ch_num][i] = population_rcode[mother][i] + 30;
                    }
                    else if (population_rdecode[mother][i] + sub_duration[i] <= st)
                    {
                        child_code[ch_num][i] = population_rcode[mother][i] - 30;
                    }
                    else
                    {
                        child_code[ch_num][i] = population_rcode[father][i];
                    }
                }
            }
        }
        //两个孩子的基因生成之后 对孩子进行 Diversification
        QVector<int>v;
        for (int i = 0; i <  Activity::num; ++i)
        {
            if (visited[i])
            {
                v.push_back(i + 1);
            }
        }

        for (int ch_num = 0; ch_num < child_num; ++ch_num)
        {
            int num_diver = static_cast<int>(core.size()) / 10;
            while (num_diver--)
            {
                int random_num = rand() % (v.size());
                int random_digit = rand() %  Activity::num;
                bool random_flag = rand() % 1;
                if (random_flag)
                {
                    child_code[ch_num][v[random_num] - 1] += random_digit;
                }
                else
                {
                    child_code[ch_num][v[random_num] - 1] -= random_digit;
                }
            }
        }


        //对两个生成的孩子进行解码
        //由于是生成的左调度 所以对其进行右调度解码
        left_SGS(init,child_code, child_decode, 0, child_num, visited);

        //之后开始进行替换操作
        int min_span = population_ldecode[start_index][0];
        int min_act = start_index;
        for (int i = start_index; i < end_index; ++i)
        {
            if (population_ldecode[i][0] < min_span)
            {
                min_act = i;
                min_span = population_ldecode[i][0];
            }
        }

        //判断目前更新的活动是不是最优的活动
        int min_child = 0;
        if (child_decode[0][0] > child_decode[1][0])
        {
            min_child = 1;
        }

        if (min_act == k)
        {
            if (child_decode[min_child][0] < min_span)
            {
                //更新原来的调度
                for (int i = 0; i <  Activity::num; ++i)
                {
                    if (visited[i])
                    {
                        population_lcode[k][i] = child_code[min_child][i];
                    }
                }
            }
        }
        else
        {
            //更新原来的调度
            for (int i = 0; i <  Activity::num; ++i)
            {
                if (visited[i])
                {
                    population_lcode[k][i] = child_code[min_child][i];
                }
            }
        }
    }



}


int DBGA::the_first_step(Initialize *init,const QVector<QVector<int>>&constration,double low_bound,double high_bound)
{
    //先对左右种群进行解码操作
    ldecode(init,constration,population_lcode, population_ldecode, 0, pop_size);
    rdecode(init,constration,population_rcode, population_rdecode, 0, pop_size);
    //先是对整个长度的活动周期进行分解  对于种群迭代的话是分解左右种群都分解
    //即 pt1=0 pt2=maxspan

    //先对lcode 进行分解操作

    //随机选择一个右调度的基因进行分解
    B1.clear();
    core.clear();
    B2.clear();

    int  random_size = rand() % pop_size;
    bool visited[500] = { false }; //标记在pt2之前的所有活动进行调度生成Sb
    int all_num = 0;
    //计算pt1 和 pt2
    int pt1 = static_cast<int>(low_bound * population_rdecode[random_size][0]);
    int pt2 = static_cast<int>(high_bound * population_rdecode[random_size][0]);
    for (int i = 0; i < Activity::num; ++i)
    {
        if (population_rdecode[random_size][i] + init->work[i]->duration <= pt2)
        {
            visited[i] = true;
            all_num++;
        }
    }


    //开始向前调度生成Sb


    //先初始化资源数组
    for (int j = 0; j < Activity::rtype; j++)
    {
        for (int t = 0; t < max_duration; t++)
        {
            resourcep[t][j] = Activity::resource[j];
        }
    }


    QVector<QVector<int>> constration_copy(constration);
    QVector<int>v1;
    v1.clear();
    int digit = 0;
    while (digit < all_num)
    {
        int max_start = 0;  //先把开始时间设置为0
        //先确定可以选的活动
        for (int i = 0; i < Activity::num; i++)
        {
            if (constration_copy[i].size() == 0&&visited[i])
            {
                v1.push_back(i + 1);
                constration_copy[i].push_back(-1);
            }
        }

        //先找到优先级最低的
        int max_pri = INT_MAX;
        if (v1.size())
        {
            max_pri = v1[0] - 1;
            int max_num = population_rdecode[random_size][v1[0] - 1];
            for (auto it : v1)
            {
                if (population_rdecode[random_size][it - 1] < max_num)
                {
                    max_pri = it - 1;
                }
            }
        }

        //找到该活动前驱活动对应的最早开始时间
        for (auto it : constration[max_pri])
        {
            max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
        }

        int delay = 0;
        //检测资源约束可行
      Flag:	for (int j = 0; j < Activity::rtype; j++)
      {
        if (init->work[max_pri]->spend[j])
        {
            for (int i = (max_start + delay); i < max_start +init->work[max_pri]->duration + delay; i++)
            {
                if (resourcep[i][j] < init->work[max_pri]->spend[j])
                {
                    delay = i - max_start + 1;
                    goto Flag;
                }
            }
        }
      }

      max_start += delay;  //最早开始时间
      Sb[max_pri] = max_start;
      start[max_pri] = max_start;

      //减去消耗的资源
      for (int j = 0; j < Activity::rtype; j++)
      {
        if (init->work[max_pri]->spend[j])
        {
            for (int i = max_start; i < max_start +init->work[max_pri]->duration; i++)
            {
                resourcep[i][j] -= init->work[max_pri]->spend[j];
            }
        }
      }

      //去除constration_copy中已经安排过的活动
      for (int i = 0; i < Activity::num; i++)
      {
        for (auto it = constration_copy[i].begin(); it != constration_copy[i].end();)
        {
            if ((*it) == (max_pri + 1))
            {
                it = constration_copy[i].erase(it);
            }
            else
            {
                it++;
            }
        }
      }

      //在v1中除去选中的活动
      for (auto it = v1.begin(); it != v1.end();)
      {
        if ((*it - 1) == max_pri)
        {
            it = v1.erase(it);
            break;
        }
        else
        {
            it++;
        }
      }
       digit++;
    }

    for (int i = 0; i < Activity::num; ++i)
    {
        if (!visited[i])
        {
            Sb[i]= population_rdecode[random_size][i];
        }
    }
    Sb[0] = population_rdecode[random_size][0];

    //开始从Sb生成Psub

    int lft = 0;
    int est = Sb[0];

    for (int i = 0; i < Activity::num; ++i)
    {
        if (Sb[i] < pt1)
        {
            lft = std::max(lft, Sb[i] +init->work[i]->duration);
        }
        if ((Sb[i] +init->work[i]->duration) > pt2)
        {
            est = std::min(est, Sb[i]);
        }
    }

    //接下来开始区分B1 和core以及 B2

    for (int i = 1; i < Activity::num - 1; ++i)
    {
        if (((Sb[i] +init->work[i]->duration) > pt1) && Sb[i] < pt2)
        {
            if (Sb[i] >= lft && (Sb[i] +init->work[i]->duration) <= est)
            {
                core.push_back(i + 1);
            }
            if (Sb[i] < lft)
            {
                B1.push_back(i + 1);
            }
            if ((Sb[i] + init->work[i]->duration) > est)
            {
                B2.push_back(i + 1);
            }
        }
    }

    //区分完了之后利用广度优先遍历构建Psub的前驱后继关系 并初始化sub_constration

    //先插入虚拟节点的尾节点
    std::queue<int>que;


    //设置数组 flag为需要保留的活动

    bool flag[500] = { false };
    bool arrange[500] = { false };
    arrange[Activity::num - 1] = true;
    que.push(1);
    flag[0] = flag[Activity::num - 1] = true;
    for (auto it : B1)
    {
        flag[it - 1] = true;
        arrange[it - 1] = true;
    }
    for (auto it : core)
    {
        flag[it - 1] = true;
        arrange[it - 1] = true;
    }
    for (auto it : B2)
    {
        flag[it - 1] = true;
        arrange[it - 1] = true;
    }

    sub_constration.clear();
    sub_constration.resize(Activity::num);
    while (!que.empty())
    {
        int act = que.front(); //待处理的活动
        for (auto it : constration[act - 1])
        {
            connect_node(constration,act, it, flag,arrange,que);
        }
        que.pop();
    }

    //处理sub_duration数组  主要是关键的

    for (int i = 0; i < Activity::num - 1; ++i)
    {
        if (flag[i])
        {
            if (Sb[i]<pt1 && (Sb[i] +init->work[i]->duration)>pt1)
            {
                sub_duration[i] = (Sb[i] +init->work[i]->duration - pt1);
            }
            else if (Sb[i]<pt2 && (Sb[i] +init->work[i]->duration)>pt2)
            {
                sub_duration[i] = (Sb[i] + init->work[i]->duration - pt2);
            }
            else
            {
                sub_duration[i] = init->work[i]->duration;
            }
        }
    }

    return pt1;
}



void DBGA::the_second_step(Initialize *init)
{
    //对Psub进行左调度解码和右调度解码工作
    //需要解码的活动有虚拟首节点和尾节点 还有B1 B2 和core中的节点活动

    //创立一个需要调度活动的数组  flag
    bool flag[500] = { false };
    flag[0] = flag[Activity::num - 1] = true;
    for (auto it : B1)
    {
        flag[it - 1] = true;
    }
    for (auto it : core)
    {
        flag[it - 1] = true;
    }
    for (auto it : B2)
    {
        flag[it - 1] = true;
    }

    sub_ldecode(init,population_lcode, population_ldecode, 0, pop_size, flag);
    sub_rdecode(init,population_rcode, population_rdecode, 0, pop_size, flag);


    //之后进行遗传算法的迭代
    for (current_iteration = 0; current_iteration < iteration_num; ++current_iteration)
    {
        GA_iteration(init,0, pop_size, flag);
        int min_span = INT_MAX;
        bool is_left=true;
        int location=0;
        for (int k = 0; k < pop_size; ++k)
        {
            if(min_span>population_ldecode[k][0])
            {
                min_span=population_ldecode[k][0];
                location=k;
                is_left=true;
            }
            if(min_span>population_rdecode[k][0])
            {
                min_span=population_rdecode[k][0];
                location=k;
                is_left=false;
            }
        }
        if(this->result>min_span)
        {
            this->result=min_span;
            if(is_left)
            {
                for(int i=0;i<Activity::num;++i)
                {
                    this->result_arr[i]=population_ldecode[location][i];
                }
            }
            else
            {
                for(int i=0;i<Activity::num;++i)
                {
                    this->result_arr[i]=population_rdecode[location][i];
                }
            }

        }

    }

}



void  DBGA::the_third_step(Initialize *init,const QVector<QVector<int>>&constration,int pt1,int start_index,int end_index)
{
    //第三部为合并  先合并左边的种群
    //core中的元素为 pt1+S*b
    //把flag标记为true是core中的活动
    bool flag[500] = { false };

    for (auto i : core)
    {
        flag[i - 1] = true;
    }


    for(int k=start_index;k<end_index;++k)
    {

        for (int i = 0; i < Activity::num; ++i)
        {
            if (!flag[i])
            {
                population_lcode[k][i] = Sb[i]+init->work[i]->duration;
            }
            else
            {
                population_lcode[k][i] = population_ldecode[k][i]+init->work[i]->duration+pt1;
            }
        }
    }




    //第三部为合并  再合并右边的种群
    //core中的元素为 pt1+S*b
    //把flag标记为true是core中的活动
    for (int k = start_index; k < end_index; ++k)
    {
        for (int i = 0; i < Activity::num; ++i)
        {
            if (!flag[i])
            {
                population_rcode[k][i] = Sb[i]+init->work[i]->duration;
            }
            else
            {
                population_rcode[k][i] = population_rdecode[k][i]+init->work[i]->duration+pt1;
            }
        }
    }

    //再对左边的种群和右边的种群分别进行全局调度
    rdecode(init,constration,population_lcode, population_ldecode, 0, pop_size);
    rdecode(init,constration,population_rcode, population_rdecode, 0, pop_size);
}




