// 数据中心页：分页签展示操作日志、标注记录、训练记录、量化记录、推理记录
#pragma once

#include "database.h"

#include <QWidget>

class QFrame;
class QLabel;
class QTableWidget;
class QTabWidget;

class RecordsPage : public QWidget
{
    Q_OBJECT
public:
    explicit RecordsPage(QWidget *parent = nullptr);

    void refresh();

private:
    QTableWidget *makeTable();
    void fillTable(QTableWidget *table, const Database::Table &data);
    QFrame *makeStatCard(const QString &caption, QLabel **valueOut);

    QLabel *m_statLog = nullptr;
    QLabel *m_statLabel = nullptr;
    QLabel *m_statTrain = nullptr;
    QLabel *m_statQuant = nullptr;
    QLabel *m_statInfer = nullptr;
    QTabWidget *m_tabs = nullptr;
    QTableWidget *m_logTable = nullptr;
    QTableWidget *m_labelTable = nullptr;
    QTableWidget *m_trainTable = nullptr;
    QTableWidget *m_quantTable = nullptr;
    QTableWidget *m_inferTable = nullptr;
};
