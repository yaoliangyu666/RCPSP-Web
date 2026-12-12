#include "GAs_Rk.h"

int GAs_Rk::get_bar_value()
{
    return 100*(current_iteration)/iteration_num;
}

void GAs_Rk::set_parameters()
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



QString GAs_Rk::get_current_text()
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
        last_span=this->result;
    }
    return text;
}


void GAs_Rk::run(Initialize *init)
{
    //先初始化约束

    QVector<QVector<int>>constration;
    for(int i=0;i<Activity::num;++i)
    {
        constration.push_back(init->work[i]->pre);
    }
    QVector<QVector<int>> copy_constration(constration);  //复制一下各资源的约束关系

    //进行运行
    init_population();
    first_evolution();
    decode_first(init,constration);
    for(;current_iteration<iteration_num;++current_iteration)
    {
        evolution();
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



void GAs_Rk::init_population()   //建立种群基因

{
    //使用资源无约束的串行调度方案
    //cout <<endl<<"种群基因为：" << endl;
    for (int k = 0; k < pop_size; k++)
    {
        for (int m = 0; m < Activity::num; m++)
        {
            population_code[k][m] = static_cast<double>(rand() % 100) / 100;
        }
    }

}


void GAs_Rk::first_evolution()
{
    //两点交叉
    int cr_number = pop_size;
    for(int i=0;i<pop_size/2;i++)
    {
    FLAG:
        int q1 = rand() % (Activity::num - 2) + 1;
        int q2 = rand() % (Activity::num - 2) + 1;
        int mother = rand() % pop_size;
        int father = rand() % pop_size;
        if (q1 >= q2 || mother == father)
        {
            goto FLAG;
        }
        else
        {
            //先生成母亲片段开头的子基因
            for (int i = 0; i < q1; i++)
            {
                population_code[cr_number][i] = population_code[mother][i];
            }
            for (int i = q1; i < q2; i++)
            {
                population_code[cr_number][i] = population_code[father][i];
            }
            for (int i = q2; i < Activity::num; i++)
            {
                population_code[cr_number][i] = population_code[mother][i];
            }
            cr_number++;

            //后生成父亲开头的子基因
            for (int i = 0; i < q1; i++)
            {
                population_code[cr_number][i] = population_code[father][i];
            }
            for (int i = q1; i < q2; i++)
            {
                population_code[cr_number][i] = population_code[mother][i];
            }
            for (int i = q2; i < Activity::num; i++)
            {
                population_code[cr_number][i] = population_code[father][i];
            }
            cr_number++;
        }
    }
    //进行突变操作  突变概率为0.05
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num; j++)
        {
            double pro_num = static_cast<double>(rand() % 100)/100;
            if (pro_num < mutation_pro)
            {
                population_code[i][j] = static_cast<float>(rand() % 100) / 100;
            }
        }
    }
}

void GAs_Rk::evolution()
{
    //两点交叉
    int cr_number = pop_size;
    for (int i = 0; i < pop_size/2; i++)
    {
    FLAG:
        int q1 = rand() % (Activity::num - 2) + 1;
        int q2 = rand() % (Activity::num - 2) + 1;
        int mother = rand() % pop_size;
        int father = rand() % pop_size;
        if (q1 >= q2 || mother == father)
        {
            goto FLAG;
        }
        else
        {
            //先生成母亲片段开头的子基因
            for (int i = 0; i < q1; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[mother]][i];
            }
            for (int i = q1; i < q2; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[father]][i];
            }
            for (int i = q2; i < Activity::num; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[mother]][i];
            }
            cr_number++;

            //后生成父亲开头的子基因
            for (int i = 0; i < q1; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[father]][i];
            }
            for (int i = q1; i < q2; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[mother]][i];
            }
            for (int i = q2; i < Activity::num; i++)
            {
                population_code[rank_all[cr_number]][i] = population_code[rank_all[father]][i];
            }
            cr_number++;
        }
    }
    //进行突变操作  突变概率为0.05
    for (int i = pop_size; i < pop_size*2; i++)
    {
        for (int j = 0; j < Activity::num; j++)
        {
            double pro_num =static_cast<double>( rand() % 100)/100;
            if (pro_num <mutation_pro)
            {
                population_code[rank_all[i]][j] = static_cast<double>(rand() % 100) / 100;
            }
        }
    }
    //打印出来基因
    //cout << endl;
    //cout << "进化之后的基因为:" << endl;
    //for (int i = 0; i < 80; i++)
    //{
    //	for (int j = 0; j < num; j++)
    //	{
    //		cout << left << setw(2) << population_code[rank_all[i]][j] << " ";
    //	}
    //	cout << endl;
    //}
}


void GAs_Rk::decode_first(Initialize *init,const QVector<QVector<int>>&constration)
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
    for (int k = 0; k < pop_size*2; k++)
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
      while(digit<Activity::num)
      {
            int max_start = 0;  //先把开始时间设置为0
            //先确定可以选的活动
            for (int i = 0; i < Activity::num; i++)
            {
                if (constration_copy[i].size()==0)
                {
                    v1.push_back(i + 1);
                    constration_copy[i].push_back(-1);
                }
            }

            //先找到优先级最高的
            int max_pri = -1;
            if(v1.size())
            {
                    max_pri = v1[0] - 1;
                int max_num = population_code[k][v1[0] - 1];
                for (auto it : v1)
                {
                    if (population_code[k][it - 1]>max_num)
                    {
                        max_pri = it - 1;
                    }
                }
            }
            else
            {
                exit(0);
            }

            //找到该活动前驱活动对应的最早开始时间
            for (auto it : constration[max_pri])
            {
                max_start = std::max(max_start, start[it - 1]+init->work[it-1]->duration);
            }

            int delay = 0;
            //检测资源约束可行
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[max_pri]->duration + delay; i++)
                {
                    if (resourcep[i][j] <init->work[max_pri]->spend[j])
                    {
                        delay =i- max_start + 1;
                        goto Flag1;
                    }
                }
            }
        }

        max_start+= delay;  //最早开始时间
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
                    resourcep[i][j] -= init->work[max_pri]->spend[j];
                }
            }
        }

        //去除constration_copy中已经安排过的活动
        for (int i=0; i < Activity::num; i++)
        {
            for (auto it = constration_copy[i].begin(); it!=constration_copy[i].end();)
            {
                if ((*it)==(max_pri +1))
                {
                    it=constration_copy[i].erase(it);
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



void GAs_Rk::decode(Initialize *init,const QVector<QVector<int>>&constration)
{
    //对种群进行串行解码调度
    for (int k = pop_size; k < pop_size*2; k++)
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

            //先找到优先级最高的
            int max_pri = -1;
            if (v1.size())
            {
                max_pri = v1[0] - 1;
                int max_num = population_code[rank_all[k]][v1[0] - 1];
                for (auto it : v1)
                {
                    if (population_code[rank_all[k]][it - 1] > max_num)
                    {
                        max_pri = it - 1;
                    }
                }
            }
            else
            {
                exit(0);
            }

            //找到该活动前驱活动对应的最早开始时间
            for (auto it : constration[max_pri])
            {
                max_start = std::max(max_start, start[it - 1] + init->work[it-1]->duration);
            }

            int delay = 0;
            //检测资源约束可行
        Flag1:	for (int j = 0; j < Activity::rtype; j++)
        {
            if (init->work[max_pri]->spend[j])
            {
                for (int i = (max_start + delay); i < max_start + init->work[max_pri]->duration+ delay; i++)
                {
                    if (resourcep[i][j] < init->work[max_pri]->spend[j])
                    {
                        delay = i - max_start + 1;
                        goto Flag1;
                    }
                }
            }
        }

        max_start += delay;  //最早开始时间
        population_decode[rank_all[k]][max_pri] = max_start;
        start[max_pri] = max_start;
        max_span = std::max(max_span, max_start);
        //减去消耗的资源
        for (int j = 0; j <Activity::rtype; j++)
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






