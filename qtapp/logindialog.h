// 登录对话框：校验账号密码，返回登录用户（含角色与菜单权限）
#pragma once

#include "database.h"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);
    DbUser user() const { return m_user; }

private slots:
    void tryLogin();

private:
    DbUser m_user;
    QLineEdit *m_username = nullptr;
    QLineEdit *m_password = nullptr;
    QLabel *m_error = nullptr;
    QPushButton *m_loginBtn = nullptr;
};
