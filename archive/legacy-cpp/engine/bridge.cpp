// Thin console adapter. No Qt dialogs are shown; original algorithms run synchronously.
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <memory>
#include <iostream>
#include <climits>
#include "legacy/Population.h"
#include "legacy/Serial.h"
#include "legacy/Parallel.h"
#include "legacy/Or_tools.h"
#include "legacy/GA_List.h"
#include "legacy/GAs_Rk.h"
#include "legacy/GA_Adapt.h"
#include "legacy/GA_List_FBI.h"
#include "legacy/DBGA.h"
#include "legacy/HGA.h"
#include "legacy/AIA.h"
#include "legacy/GANS.h"
#include "legacy/ASCE.h"
#include "legacy/GA_FBI.h"
#include "legacy/COAs.h"

class WebBridge {
    static void configure(Population& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
        if (p.contains("mutation_pr")) a.mutation_pr = p.value("mutation_pr").toDouble();
        if (p.contains("mutation_num")) a.mutation_num = p.value("mutation_num").toInt();
        if (p.contains("child_num")) a.child_num = p.value("child_num").toInt();
        if (p.contains("search_time")) a.search_time = p.value("search_time").toDouble();
    }
    static void configure(Serial& a, const QJsonObject& p) {

    }
    static void configure(Parallel& a, const QJsonObject& p) {

    }
    static void configure(Or_tools& a, const QJsonObject& p) {
        if (p.contains("time")) a.time = p.value("time").toDouble();
    }
    static void configure(GA_List& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
        if (p.contains("mutation_pro")) a.mutation_pro = p.value("mutation_pro").toDouble();
    }
    static void configure(GAs_Rk& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
        if (p.contains("mutation_pro")) a.mutation_pro = p.value("mutation_pro").toDouble();
    }
    static void configure(GA_Adapt& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
        if (p.contains("mutation_pro")) a.mutation_pro = p.value("mutation_pro").toDouble();
    }
    static void configure(GA_List_FBI& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
        if (p.contains("mutation_pro")) a.mutation_pro = p.value("mutation_pro").toDouble();
    }
    static void configure(DBGA& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static void configure(HGA& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("neighbor_size")) a.neighbor_size = p.value("neighbor_size").toInt();
        if (p.contains("iteration_time_1")) a.iteration_time_1 = p.value("iteration_time_1").toInt();
        if (p.contains("iteration_time_2")) a.iteration_time_2 = p.value("iteration_time_2").toInt();
        if (p.contains("mutation_pro")) a.mutation_pro = p.value("mutation_pro").toDouble();
    }
    static void configure(AIA& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static void configure(GANS& a, const QJsonObject& p) {
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static void configure(ASCE& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static void configure(GA_FBI& a, const QJsonObject& p) {
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static void configure(COAs& a, const QJsonObject& p) {
        if (p.contains("pop_size")) a.pop_size = p.value("pop_size").toInt();
        if (p.contains("iteration_num")) a.iteration_num = p.value("iteration_num").toInt();
    }
    static QJsonObject result(const int* starts, int span) {
        QJsonArray array;
        for (int i=0; i<Activity::num; ++i) array.append(starts[i]);
        return {{"starts", array}, {"makespan",span}};
    }
    template<class T> static QJsonObject population(Initialize* init, const QJsonObject& p) {
        auto algorithm=std::make_unique<T>();
        configure(*algorithm,p);
        algorithm->run(init);
        return result(algorithm->result_arr,algorithm->result);
    }
    template<class T> static QJsonObject single(Initialize* init, const QJsonObject& p) {
        auto algorithm=std::make_unique<T>();
        configure(*algorithm,p);
        algorithm->run(init);
        return result(algorithm->start,algorithm->result);
    }
public:
    static QJsonObject run(int index, Initialize* init, const QJsonObject& parameters) {
        switch(index) {
        case 0: return population<Population>(init, parameters);
        case 1: return single<Serial>(init, parameters);
        case 2: return single<Parallel>(init, parameters);
        case 3: return population<Or_tools>(init, parameters);
        case 4: return population<GA_List>(init, parameters);
        case 5: return population<GAs_Rk>(init, parameters);
        case 6: return population<GA_Adapt>(init, parameters);
        case 7: return population<GA_List_FBI>(init, parameters);
        case 8: return population<DBGA>(init, parameters);
        case 9: return population<HGA>(init, parameters);
        case 10: return population<AIA>(init, parameters);
        case 11: return population<GANS>(init, parameters);
        case 12: return population<ASCE>(init, parameters);
        case 13: return population<GA_FBI>(init, parameters);
        case 14: return population<COAs>(init, parameters);
        default: throw std::runtime_error("Unknown algorithm index");
        }
    }
};

int main(int argc,char** argv) {
    qputenv("QT_QPA_PLATFORM","offscreen");
    QApplication app(argc,argv);
    try {
        QFile input;
        input.open(stdin,QIODevice::ReadOnly);
        QJsonParseError error;
        auto document=QJsonDocument::fromJson(input.readAll(),&error);
        if (error.error!=QJsonParseError::NoError || !document.isObject()) throw std::runtime_error("Invalid JSON request");
        auto request=document.object();
        auto project=request["project"].toObject();
        const int n=project["n"].toInt(), r=project["r"].toInt();
        if (n<4 || n>120 || r<1 || r>10) throw std::runtime_error("Input exceeds legacy array bounds");
        auto durations=project["durations"].toArray();
        auto predecessors=project["predecessors"].toArray();
        auto demands=project["demands"].toArray();
        auto capacities=project["capacities"].toArray();
        if (durations.size()!=n || predecessors.size()!=n || demands.size()!=n || capacities.size()!=r) throw std::runtime_error("Invalid project dimensions");
        // API performs graph, input, and parameter validation before invoking this process.
        Initialize init;
        Activity::num=n;
        Activity::rtype=r;
        for(int k=0;k<r;++k) Activity::resource[k]=capacities[k].toInt();
        for(int i=0;i<n;++i) {
            auto* act=new Activity;
            act->duration=durations[i].toInt();
            for(auto p:predecessors[i].toArray()) act->pre.push_back(p.toInt());
            auto row=demands[i].toArray();
            for(int k=0;k<r;++k) act->spend[k]=row[k].toInt();
            init.work.push_back(act);
        }
        srand(static_cast<unsigned>(request["seed"].toInt(42)));
        auto output=WebBridge::run(request["index"].toInt(-1),&init,request["parameters"].toObject());
        std::cout << QJsonDocument(output).toJson(QJsonDocument::Compact).constData() << std::endl;
        return 0;
    } catch(const std::exception& exc) {
        std::cerr << exc.what() << std::endl;
        return 1;
    }
}
