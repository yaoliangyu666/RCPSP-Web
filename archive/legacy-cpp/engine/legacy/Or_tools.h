#ifndef OR_TOOLS_H
#define OR_TOOLS_H
#include<QString>
#include"Initialize.h"
#include <stdlib.h>
#include<algorithm>
#include <cstdint>
#include<QFormLayout>
#include<QLineEdit>
#include<QLabel>
#include <numeric>
#include <string>
#include <tuple>
#include <vector>
#include<iostream>
#include<time.h>
#include<iomanip>
#include<QElapsedTimer>
#include "absl/strings/str_format.h"
#include "ortools/base/logging.h"
#include "ortools/sat/cp_model.h"
#include "ortools/sat/cp_model.pb.h"
#include "ortools/sat/cp_model_solver.h"
#include"ortools/sat/cumulative.h"
#include"ortools/sat/sat_parameters.pb.h"


class Or_tools :public QDialog
{
    friend class WebBridge;
    Q_OBJECT
public:
    Or_tools(QWidget* parent = nullptr) :QDialog(parent) {};
    void run(Initialize *init);
    int get_bar_value();
    QString get_current_text();
    void set_parameters();

    int result_arr[1000] = {0};
    int result=INT_MAX;
    bool finish=false;
    double time=1;
    bool optimal = false;
    QElapsedTimer cur_time;
};

#endif // OR_TOOLS_H
