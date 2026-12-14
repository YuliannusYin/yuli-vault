// coding: utf-8
// =============================================================================
// MainWindow.h
//
// Yuli Vault 主窗口（v4.0.0 重设计）。
//
// 布局：
//   - 左侧 216px 侧边栏，三层结构：
//       1) 视图导航：Vault / Generator / Settings
//       2) 分类筛选：全部 / 登录 / 安全笔记 / 银行卡 / 身份
//       3) 标签筛选：异步加载的标签列表
//       底部：服务连接状态 + 锁定按钮
//   - 右侧内容区：
//       顶栏 56px：全局搜索框 + 新建按钮 + 主题切换 + 置顶 + 锁定
//                   + Minimize / Close 按钮（自定义窗口控制）
//       下方 QStackedWidget：4 个功能视图
//
// 内容栈索引保持稳定（历史原因，勿改）：
//   0 = Vault, 1 = New Item(InputView), 2 = Generator, 3 = Settings。
//   New Item 不再占用侧边栏导航位，改由顶栏「新建」按钮切入 index 1。
//
// 窗口装饰：
//   - 无原生 Windows 标题栏（Qt::FramelessWindowHint），自绘顶栏。
//   - 顶部 56px（侧边栏品牌区 + 顶栏空白处）可拖动；窗口四边/四角可拖动缩放。
//   - 保留 Windows Aero Snap 与任务栏右键菜单。
//
// 启动流程：
//   - 查询 vault 状态：Program password已Enable且Locked → 显示 UnlockView（模态遮罩）
//   - 否则直接进入主界面（明文模式或已Unlock）
//   - IPC 断开 → 弹窗提示并尝试Reconnect
// =============================================================================
#pragma once

#include <QMainWindow>
#include <QPair>
#include <QString>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVector>

#include <cstdint>

class QButtonGroup;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

namespace yuli::vault::ui {

class IpcClient;
class UnlockView;
class PasswordBookView;
class InputView;
class GeneratorView;
class SettingsView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(IpcClient* client, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    /// 处理 Windows 原生消息：无边框窗口的拖动 / 边缘缩放 / Aero Snap / 任务栏菜单。
    bool nativeEvent(const QByteArray& eventType, void* message,
                     qintptr* result) override;
    /// 应用级事件过滤器：监听鼠标 / 键盘活动，重置 autolock_timer_ 倒计时。
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    void on_nav_clicked(int row);
    void on_category_clicked(int id);
    void on_tag_clicked(int id);
    void on_pin_clicked();
    void on_lock_clicked();
    void on_ipc_disconnected();
    void on_ipc_error(const QString& message);

    // 顶栏操作
    void on_new_item_clicked();
    void on_global_search_text_changed(const QString& text);
    void on_theme_clicked();

    // Unlock流程
    void on_unlock_succeeded();
    void on_unlock_rejected();
    void on_lock_requested();

    // Program password状态变化（由 SettingsView 触发）
    void on_password_state_changed(bool enabled);

    // 视图间联动
    void on_entry_added(int64_t id);
    void on_password_generator_requested();
    void on_password_generated(const QString& password);
    void on_entry_count_changed(int count);
    void on_entry_add_requested();
    void on_generate_requested_from_history();
    void on_tags_loaded(const QVector<QPair<int64_t, QString>>& tags);

    // 自定义窗口控制
    void on_minimize_clicked();
    void on_close_clicked();

    // 系统托盘
    void on_tray_activated(QSystemTrayIcon::ActivationReason reason);
    void on_tray_toggle_visible();
    void on_tray_lock();
    void on_tray_quit();

private:
    void build_sidebar(QWidget* parent);
    void build_sidebar_categories(QWidget* parent);
    void build_sidebar_tags(QWidget* parent);
    void build_topbar(QWidget* parent);
    void update_topbar_for_view(int row);
    void update_connection_status();
    void attempt_reconnect();

    /// Settings顶栏标题（带 elide 截断，防止窗口缩小时挤压右侧按钮）。
    void set_topbar_title(const QString& title);

    /// 构建系统托盘图标与右键菜单。
    void build_tray_icon();

    /// 显示并激活主窗口（从托盘还原 / 从Minimize还原统一入口）。
    void show_and_activate();

    /// 异步启动初始流程：查询 vault 状态，加密且Locked则显示Unlock视图。
    void start_initial_flow();

    /// 显示Unlock视图（模态）。
    void show_unlock();

    /// 切换到指定侧边栏视图。
    void switch_to_view(int row);

    /// 重新着色侧边栏导航图标（按选中状态 + 当前Theme）。
    void refresh_nav_icons();

    /// 重新着色顶栏图标按钮（按当前Theme）。
    void refresh_topbar_icons();

    /// 更新主题切换按钮图标（随 Theme::Mode 变化）。
    void refresh_theme_icon();

    /// 应用窗口外缘边框颜色：高对比度开启时按Theme模式设为亮蓝/纯黑。
    void apply_window_border();

    /// 配置Auto-lock：minutes > 0 时启动 / 重置倒计时；minutes == 0 时停止。
    void setup_autolock(int minutes);

    IpcClient* client_;

    // ── 侧边栏 · 视图导航 ──
    QPushButton* nav_book_btn_ = nullptr;
    QPushButton* nav_generator_btn_ = nullptr;
    QPushButton* nav_settings_btn_ = nullptr;
    QButtonGroup* nav_group_ = nullptr;

    // ── 侧边栏 · 分类筛选 ──
    // id: 0=All, 1=Login, 2=SecureNote, 3=Card, 4=Identity
    QButtonGroup* category_group_ = nullptr;

    // ── 侧边栏 · 标签筛选 ──
    QWidget* tag_list_widget_ = nullptr;
    QVBoxLayout* tag_list_layout_ = nullptr;
    QButtonGroup* tag_group_ = nullptr;

    // ── 侧边栏 · 底部状态 ──
    QLabel* service_status_dot_ = nullptr;
    QLabel* service_status_label_ = nullptr;
    QPushButton* sidebar_lock_btn_ = nullptr;

    // ── 顶栏 ──
    QFrame* topbar_frame_ = nullptr;          ///< 顶栏容器（用于 hit-test 判断）
    QLineEdit* global_search_edit_ = nullptr; ///< 全局搜索框
    QPushButton* new_item_btn_ = nullptr;     ///< 新建条目（切入 index 1）
    QPushButton* theme_btn_ = nullptr;        ///< 主题切换
    QPushButton* pin_btn_ = nullptr;
    QPushButton* topbar_lock_btn_ = nullptr;
    QPushButton* minimize_btn_ = nullptr;
    QPushButton* close_btn_ = nullptr;

    QLabel* topbar_title_ = nullptr;
    QLabel* topbar_count_badge_ = nullptr;

    // ── 内容区 ──
    QStackedWidget* content_stack_ = nullptr;

    // ── 功能视图 ──
    PasswordBookView* book_view_ = nullptr;
    InputView* input_view_ = nullptr;
    GeneratorView* generator_view_ = nullptr;
    SettingsView* settings_view_ = nullptr;

    // ── Unlock视图（模态层，按需创建/销毁）──
    UnlockView* unlock_view_ = nullptr;

    // ── 系统托盘 ──
    QSystemTrayIcon* tray_icon_ = nullptr;
    QMenu* tray_menu_ = nullptr;

    // 标记Generator是否由 InputView 请求Open
    bool generator_from_input_ = false;

    // Always on top状态
    bool is_pinned_ = false;

    // 启动流程标记
    bool starting_up_ = true;

    // Auto-lock倒计时 timer
    QTimer* autolock_timer_ = nullptr;
    int autolock_minutes_ = 0;
};

}  // namespace yuli::vault::ui
