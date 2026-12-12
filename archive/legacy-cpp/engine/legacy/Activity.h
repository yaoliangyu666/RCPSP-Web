#ifndef ACTIVITY_H
#define ACTIVITY_H


#include<QVector>
#include<QDebug>
class Activity
{
public:
    static int num;
    static int rtype;
    static int resource[10];
    int duration=0;
    int spend[10] = {0};
    QVector<int>pre;
};



#endif // ACTIVITY_H
