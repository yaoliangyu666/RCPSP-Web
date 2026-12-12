#include "Or_tools.h"


namespace operations_research {
    namespace sat {

        int Minimal_result(Initialize* init, double time, int result[],bool*optimal)
        {
            int max_duration = 0;
            for (int i = 0; i < Activity::num; i++)
            {
                max_duration += init->work[i]->duration;
            }

            // Creates the model.
            CpModelBuilder cp_model;
            SatParameters parameters;
            parameters.set_max_time_in_seconds(time);
            //做所有活动的时间间隔变量
            std::vector<IntervalVar> all_activities;

            for (int i = 0; i < Activity::num; i++)  //对于每一个活动设置一个变量
            {
                IntVar start = cp_model.NewIntVar({ 0,max_duration });
                int64_t d = init->work[i]->duration;
                IntervalVar result = cp_model.NewIntervalVar(start, d, start + d);
                all_activities.push_back(result);
            }


            QVector<QVector<int>>constration;
            for (int i = 0; i < Activity::num; ++i)
            {
                constration.push_back(init->work[i]->pre);
            }
            //添加约束的部分
            // 添加前驱约束  每个活动的开始时间不能小于它前驱的结束时间
            for (int i = 0; i < Activity::num; i++)
            {
                for (auto at : constration[i])
                {
                    cp_model.AddGreaterOrEqual(all_activities[i].StartExpr(), all_activities[at - 1].EndExpr());
                }
            }

            //添加资源约束 使得每个时间点发生的活动资源数相加小于对应的种类的数量

            LinearExpr capacity1(Activity::resource[0]);
            LinearExpr capacity2(Activity::resource[1]);
            LinearExpr capacity3(Activity::resource[2]);
            LinearExpr capacity4(Activity::resource[3]);

            CumulativeConstraint con1 = cp_model.AddCumulative(capacity1);
            CumulativeConstraint con2 = cp_model.AddCumulative(capacity2);
            CumulativeConstraint con3 = cp_model.AddCumulative(capacity3);
            CumulativeConstraint con4 = cp_model.AddCumulative(capacity4);

            for (int i = 0; i < Activity::num; i++)
            {
                con1.AddDemand(all_activities[i], init->work[i]->spend[0]);
                con2.AddDemand(all_activities[i], init->work[i]->spend[1]);
                con3.AddDemand(all_activities[i], init->work[i]->spend[2]);
                con4.AddDemand(all_activities[i], init->work[i]->spend[3]);
            }

            // Makespan objective.

            cp_model.Minimize(all_activities[0].EndExpr());
            const CpSolverResponse response = SolveWithParameters(cp_model.Build(), parameters);

            if (response.status() == CpSolverStatus::OPTIMAL ||
                response.status() == CpSolverStatus::FEASIBLE)
            {
                result[0] = response.solution().at(0);
                for (int i = 2; i < response.solution().size(); ++i)
                {
                    result[i-1] = response.solution().at(i);
                }
                if (response.status() == CpSolverStatus::OPTIMAL)
                {
                    *optimal = true;
                }
                return response.objective_value();
                
            }
            else
            {
                //没能求解成功
                return -1;
            }

            // Statistics.
            //std::cout << "Statistics" << std::endl;
            //std::cout << CpSolverResponseStats(response) << std::endl;
        }
    }  // namespace sat
}  // namespace operations_research




void Or_tools::run(Initialize *init)
{
    cur_time.start();
    this->result = operations_research::sat::Minimal_result(init, this->time, this->result_arr,&(this->optimal));
    this->finish = true;
}

int Or_tools::get_bar_value()
{
    if (!this->finish)
    {
        return std::min(100 * (static_cast<double>(cur_time.elapsed()) / 1000) / this->time, static_cast<double>(99));
    }
    else
    {
        return 100;
    }
}

QString Or_tools::get_current_text()
{
    //如果当前代码运行完了 返回当前的文本信息
    QString result;
    if (finish)
    {
        result = "Length : " + QString::number(this->result) + "\nstart:";
        result += "[ ";
        for (int i = 0; i < Activity::num - 1; ++i)
        {
            result += QString::number(this->result_arr[i]) + " ,";
        }
        result += QString::number(this->result_arr[Activity::num - 1]) + " ]";
        if (this->optimal)
        {
            result += "\n____________________";
            result += "\nState:  Optimal solution";
        }
    }
    return result;
}


void Or_tools::set_parameters()
{
    setWindowTitle("设置参数");
    //显示当前的默认参数 或者是之前设置的参数
    QFormLayout* layout = new QFormLayout(this);



    QLineEdit* qtime = new QLineEdit(this);
    qtime->setText(QString::number(this->time));
    QLabel* text = new QLabel("求解器求解时间（秒）");
    text->setAlignment(Qt::AlignCenter);
    text->setMinimumWidth(200);
    layout->addRow(text, qtime);


    //设置主布局
    this->setLayout(layout);

    //设置大小
    this->setMinimumWidth(500);

    //去掉对话框的右边问号按钮
    Qt::WindowFlags flags = this->windowFlags();
    flags &= ~Qt::WindowContextHelpButtonHint;
    this->setWindowFlags(flags);
    this->exec();

    //从编辑框中获取数值
    this->time = qtime->text().toDouble();
}



