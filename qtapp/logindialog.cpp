#include "logindialog.h"

#include "theme.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("矿物识别工作台 · 登录"));
    setFixedSize(440, 372);
    setStyleSheet(QStringLiteral(
        "QDialog { background:%1; }"
        "QLineEdit { background:white; border:1px solid %2; border-radius:6px; padding:8px 10px; color:%3; }"
        "QLineEdit:focus { border-color:%4; }"
        "QPushButton { background:#FFFFFF; border:1px solid %2; border-radius:6px; padding:6px 18px; color:%3; }"
        "QPushButton:hover { border-color:%4; color:%4; }"
        "QPushButton#primary { background:%4; border-color:%4; color:white; font-weight:600; }"
        "QPushButton#primary:hover { background:%5; }")
                      .arg(Theme::Bg.name(), Theme::Border.name(), Theme::Text.name(),
                           Theme::Accent.name(), Theme::AccentDark.name()));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(34, 28, 34, 22);
    root->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("矿物识别工作台"), this);
    title->setFont(Theme::uiFont(18, true));
    title->setAlignment(Qt::AlignCenter);
    auto *sub = new QLabel(QStringLiteral("YOLO26 图像分类 · Qt 桌面应用 · 标注 / 训练 / 量化 / 推理"), this);
    sub->setAlignment(Qt::AlignCenter);
    sub->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    root->addWidget(title);
    root->addWidget(sub);
    root->addSpacing(10);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    card->setStyleSheet(QStringLiteral("QFrame#card { background:white; border:1px solid %1; border-radius:8px; }")
                            .arg(Theme::Border.name()));
    auto *form = new QVBoxLayout(card);
    form->setContentsMargins(20, 18, 20, 18);
    form->setSpacing(10);

    auto *ul = new QLabel(QStringLiteral("用户名"), card);
    ul->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    m_username = new QLineEdit(card);
    m_username->setPlaceholderText(QStringLiteral("请输入用户名"));
    m_username->setMinimumHeight(34);
    auto *pl = new QLabel(QStringLiteral("密码"), card);
    pl->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::TextDim.name()));
    m_password = new QLineEdit(card);
    m_password->setPlaceholderText(QStringLiteral("请输入密码"));
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setMinimumHeight(34);

    form->addWidget(ul);
    form->addWidget(m_username);
    form->addWidget(pl);
    form->addWidget(m_password);
    m_error = new QLabel(card);
    m_error->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(Theme::Danger.name()));
    m_error->setMinimumHeight(18);
    form->addWidget(m_error);
    root->addWidget(card);

    auto *btns = new QHBoxLayout;
    auto *hint = new QLabel(QStringLiteral("内置账号：admin / admin123（管理员）\nresearcher / 123456（科研人员）"), this);
    hint->setStyleSheet(QStringLiteral("color:%1;font-size:11px;").arg(Theme::TextFaint.name()));
    auto *cancel = new QPushButton(QStringLiteral("退出"), this);
    m_loginBtn = new QPushButton(QStringLiteral("登 录"), this);
    m_loginBtn->setObjectName(QStringLiteral("primary"));
    m_loginBtn->setDefault(true);
    m_loginBtn->setMinimumWidth(96);
    m_loginBtn->setMinimumHeight(34);
    btns->addWidget(hint, 1);
    btns->addWidget(cancel);
    btns->addWidget(m_loginBtn);
    root->addLayout(btns);

    connect(m_loginBtn, &QPushButton::clicked, this, &LoginDialog::tryLogin);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_password, &QLineEdit::returnPressed, this, &LoginDialog::tryLogin);
    connect(m_username, &QLineEdit::returnPressed, this, [this]() { m_password->setFocus(); });

    m_username->setFocus();
}

void LoginDialog::tryLogin()
{
    QString err;
    DbUser u;
    if (!Database::instance().login(m_username->text(), m_password->text(), &u, &err)) {
        m_error->setText(err);
        m_password->selectAll();
        m_password->setFocus();
        return;
    }
    m_user = u;
    accept();
}
