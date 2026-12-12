#include "Initialize.h"

Initialize::Initialize()
{

}


void Initialize::print()
{

    qDebug()<<Activity::num<<endl;
    qDebug()<<Activity::rtype<<endl;
    for(int i=0;i<Activity::rtype;++i)
    {
         qDebug()<<Activity::resource[i];
    }
   for(int i=0;i<Activity::num;++i)
   {
       qDebug()<<work[i]->duration;
   }
   for(int i=0;i<Activity::num;++i)
   {
       for(int j=0;j<work[i]->pre.size();++j)
       {
           qDebug().noquote()<<work[i]->pre[j];
       }
       qDebug()<<"";
   }
   for(int i=0;i<Activity::num;++i)
   {
       for(int j=0;j<Activity::rtype;++j)
       {
           qDebug().noquote()<<work[i]->spend[j];
       }
       qDebug()<<"";
   }
}



void Initialize::init_activity()
{
    //如果先前进行过初始化  先清除掉
    if(work.size())
    {
        for(int i=0;i<Activity::num;++i)
        {
            delete work[i];
        }
        work.clear();
    }


    QFile file(QDir::currentPath()+"/data.txt");
    if(!file.open(QIODevice::ReadOnly|QIODevice::Text))
    {
       qDebug()<<"无法打开文件读取"<<file.errorString();

    }
    QTextStream in(&file);
    QList<int> text;
    while(!in.atEnd())
    {
        QString line=in.readLine();
        QStringList strnumbers=line.split(QRegExp("\\s+"),QString::SkipEmptyParts);
        for(const QString &strNum : strnumbers)
        {
            bool ok;
            int number=strNum.toInt(&ok);
            if(ok)
            {
                text.push_back(number);
            }
        }
    }

    int location=0;
    Activity::rtype=text[location++];

    for (int i = 0; i < Activity::rtype; ++i)
    {
        Activity::resource[i]=text[location++];
    }

   Activity::num=text[location++];

    //初始化活动的持续时间
    for (int i = 0; i < Activity::num; ++i)
    {
        Activity* act = new Activity;
        act->duration=text[location++];
        work.push_back(act);
    }
    //初始化活动的前驱关系
    for (int i = 0; i < Activity::num; ++i)
    {
        int n = 0;
        n=text[location++];
        if(n!=0)
        {
            for (int j = 0; j < n; ++j)
            {
                work[i]->pre.push_back(text[location++]);
            }
        }
    }
    //初始化活动的消耗资源数量
    for (int i = 0; i < Activity::num; ++i)
    {
        for(int j=0;j<Activity::rtype;++j)
        {
            work[i]->spend[j]=text[location++];
        }
    }
    //qDebug()<< "初始化活动成功" << endl;
}

void Initialize::change_state(int num)
{
    this->state=num;
}
void Initialize::state_1()
{
    //编辑的操作在widget那边进行操作

}
void Initialize::state_2()
{
    
}
void Initialize::state_3(QString name)
{
    //把选择的绝对路径的文件转到相对路径data文件中
    QFile read_file(name);
    if(!read_file.open(QIODevice::ReadOnly|QIODevice::Text))
    {
       qDebug()<<"无法打开文件读取"<<read_file.errorString();
       return;
    }
    QTextStream in(&read_file);
    QString filecontent=in.readAll();

    read_file.close();


    QFile load_file(QDir::currentPath()+"/data.txt");
    if(!load_file.open(QIODevice::WriteOnly|QIODevice::Text))
    {
       qDebug()<<"无法打开文件书写"<<load_file.errorString();
       return;
    }
    QTextStream out(&load_file);
    out<<filecontent;
    load_file.close();

}

int Initialize::get_state()
{
    return this->state;
}

Initialize::~Initialize()
{

    for(int i=0;i<Activity::num;++i)
    {
        delete work[i];
    }
}
