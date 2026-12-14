// coding: utf-8
// =============================================================================
// InputView.h
//
// Yuli Vault New Item视图（新设计）。640px 居Medium卡片：
//   - 标题「New login」+ 副标题「Sensitive fields are encrypted locally」
//   - 表单：*Title / *Account / Username / *Password（key 图标 + Generate + 可见性）
//     + 4 段Strong度条 / Website / Tags（芯片流式输入）/ Notes（markdown 源码）
//   - 底部：Clear + 保存按钮
//
// 带 * 号为必填：entry_name / account / password。
// 保存Success后 emit entry_added(id)，清空表单并弹提示。
// 「Generate」按钮 emit password_generator_requested，由 MainWindow 切换到Generator视图。
// =============================================================================
#pragma once

#include <QString>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QProgressBar;
class QShowEvent;
class QTimer;

namespace yuli::vault::core {
struct StrengthEstimate;
}

namespace yuli::vault::ui {

class IpcClient;
class TagInputWidget;

class InputView : public QWidget {
    Q_OBJECT
public:
    explicit InputView(IpcClient* client, QWidget* parent = nullptr);
    ~InputView() override;

    /// 由 MainWindow 调用：将GeneratorGenerate的Password填入Password输入框。
    void set_password(const QString& password);

    /// 让第一个字段获得焦点（由 MainWindow 在点击「新增」时调用）。
    void focus_first_field();

    /// v4.0.0：切换新建条目的类型（由类型选择器调用）。
    void set_item_type(int type);

signals:
    /// 新条目保存Success时触发，\p id 为 service 分配的主键。
    void entry_added(int64_t id);

    /// 用户点击「Generate password」时触发，MainWindow 切换到Generator视图。
    void password_generator_requested();

protected:
    /// 首次显示时触发Tags补全列表异步加载（Task 28 防重）。
    void showEvent(QShowEvent* event) override;

private slots:
    void on_generate_clicked();
    void on_toggle_password_clicked();
    void on_password_changed(const QString& text);
    void on_save_clicked();
    void on_clear_clicked();
    void on_type_clicked(int id);

private:
    void build_ui();
    /// v4.0.0：按类型重映射字段标签/占位符/必填/显隐。
    void apply_type_layout();
    /// 入口：启动 debounce 计时器，300ms 无新输入后发起异步Strong度评估。
    void update_strength(const QString& password);
    /// UI 更新：根据 service 返回的 StrengthEstimate RefreshStrong度条与文案。
    void update_strength_ui(const core::StrengthEstimate& estimate);
    void set_error(const QString& message);
    /// 同步入口（向后兼容），内部委托给 async Version。
    void refresh_existing_tags();
    /// 异步加载全部已知Tags，Refresh TagInputWidget 的补全列表。
    void refresh_existing_tags_async();

    IpcClient* client_;

    // ── v4.0.0：类型选择器 ──
    int current_type_ = 1;  ///< core::VaultItemType，默认 Login
    QButtonGroup* type_group_ = nullptr;

    // 字段 label（按类型改文字）+ 容器（按类型显隐）
    QLabel* title_label_ = nullptr;
    QLabel* username_label_ = nullptr;
    QLabel* account_label_ = nullptr;
    QLabel* password_label_ = nullptr;
    QLabel* website_label_ = nullptr;
    QWidget* username_field_ = nullptr;
    QWidget* account_field_ = nullptr;
    QWidget* password_field_ = nullptr;
    QWidget* website_field_ = nullptr;
    QWidget* strength_row_widget_ = nullptr;

    QLineEdit* entry_name_edit_ = nullptr;  ///< *必填* 条目显示标题
    QLineEdit* account_edit_ = nullptr;      ///< 语义随类型变化
    QLineEdit* username_edit_ = nullptr;     ///< 语义随类型变化
    QLineEdit* password_edit_ = nullptr;     ///< 语义随类型变化
    QLineEdit* website_edit_ = nullptr;     ///< 语义随类型变化
    TagInputWidget* tag_input_ = nullptr;    ///< Tags芯片输入
    QPlainTextEdit* note_edit_ = nullptr;     ///< Notes（markdown 源码）
    QPushButton* generate_button_ = nullptr;
    QPushButton* visibility_btn_ = nullptr;
    QProgressBar* strength_bar_ = nullptr;
    QLabel* strength_label_ = nullptr;
    QPushButton* save_button_ = nullptr;
    QPushButton* clear_button_ = nullptr;
    QLabel* error_label_ = nullptr;
    QTimer* strength_timer_ = nullptr;  ///< Strong度评估 debounce 计时器
    bool password_visible_ = false;
    bool tags_loaded_ = false;       ///< Task 28：Tags补全列表是否已加载，防重复请求
    bool saving_ = false;            ///< 保存Medium状态，防重复点击
    QString pending_password_;       ///< debounce 期间捕获的Password文本
};

}  // namespace yuli::vault::ui
