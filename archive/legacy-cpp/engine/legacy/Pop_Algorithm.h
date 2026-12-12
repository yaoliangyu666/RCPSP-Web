#ifndef POP_ALGORITHM_H
#define POP_ALGORITHM_H

#include<vector>
#include<time.h>
#include<queue>
#include<unordered_set>
#include <stdlib.h>
#include <algorithm>
#include <cstdint>
#include <map>
#include <numeric>
#include <string>
#include<chrono>
#include <tuple>
//#include "absl/strings/str_format.h"
//#include "ortools/base/logging.h"
//#include "ortools/sat/cp_model.h"
//#include "ortools/sat/cp_model.pb.h"
//#include "ortools/sat/cp_model_solver.h"
//#include"ortools/sat/cumulative.h"
#include<QDialog>
#include<QLineEdit>
#include<QLabel>
#include<QVBoxLayout>
#include"Initialize.h"

class Pop_Algorithm :public QDialog
{
     Q_OBJECT
public:

    Pop_Algorithm(QWidget*parent=nullptr):QDialog(parent){};
    virtual void run(Initialize *init)=0;
    virtual int get_bar_value()=0;
    virtual QString get_current_text()=0;
    virtual void set_parameters()=0;
    int result_arr[1000] = {0};
    int result=INT_MAX;
    bool finish=false;
};














#endif // POP_ALGORITHM_H
