// coding: utf-8
// =============================================================================
// SafeView.h
//
// 保险柜：根上并列放 Markdown 页面和本子。本子里可以混放页面和一层分组，
// 分组里只有页面。同一容器内的顺序可以拖拽或用上移/下移调整。
// 页面正文在 note 字段里，开启程序密码后由 service 加密；标题保持明文。
// =============================================================================
#pragma once

#include <QTreeWidget>
#include <QWidget>

#include <cstdint>
#include <vector>

#include "Types.h"

class QDragMoveEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTextBrowser;
class QWidget;

namespace yuli::vault::ui {

class IpcClient;
class TagInputWidget;

class SafeTree : public QTreeWidget {
    Q_OBJECT
public:
    explicit SafeTree(QWidget* parent = nullptr);
    QTreeWidgetItem* find_id(qint64 id) const;

signals:
    void item_reparented(qint64 id, qint64 new_parent, int index);

protected:
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    struct ResolvedDrop {
        bool ok = false;
        qint64 parent_id = 0;
        int index = 0;
    };

    ResolvedDrop resolve_drop(const QDropEvent* event) const;
};

class SafeView : public QWidget {
    Q_OBJECT
public:
    explicit SafeView(IpcClient* client, QWidget* parent = nullptr);

    void refresh();
    void clear_contents();

signals:
    void page_count_changed(int count);

private slots:
    void on_current_changed(QTreeWidgetItem* current, QTreeWidgetItem* previous);
    void on_item_reparented(qint64 id, qint64 new_parent, int index);

private:
    enum class UnsavedChoice { Save, Discard, Cancel };

    void reload();
    void rebuild_tree(int64_t prefer_id);
    void load_editor(int64_t id);
    void update_buttons();
    bool save_current(bool reload_after);
    bool prepare_to_leave_editor();
    UnsavedChoice ask_unsaved() const;
    void create_item(core::VaultItemType type);
    void delete_current();
    void move_current(int delta);
    bool reorder(int64_t parent_id, const std::vector<int64_t>& ordered_ids);

    const core::VaultItem* find_item(int64_t id) const;
    core::VaultItem* find_item(int64_t id);
    std::vector<int64_t> ordered_child_ids(int64_t parent_id) const;
    int64_t notebook_id_for(const core::VaultItem* item) const;
    int64_t page_parent_for_new() const;
    QString default_title(core::VaultItemType type) const;
    QString kind_text(core::VaultItemType type) const;

    IpcClient* client_ = nullptr;
    SafeTree* tree_ = nullptr;
    QWidget* form_ = nullptr;
    QLabel* empty_label_ = nullptr;
    QLabel* kind_label_ = nullptr;
    QLineEdit* title_edit_ = nullptr;
    QPlainTextEdit* body_edit_ = nullptr;
    QTextBrowser* preview_ = nullptr;
    TagInputWidget* tags_ = nullptr;
    QWidget* body_panel_ = nullptr;
    QPushButton* new_page_btn_ = nullptr;
    QPushButton* new_notebook_btn_ = nullptr;
    QPushButton* new_group_btn_ = nullptr;
    QPushButton* up_btn_ = nullptr;
    QPushButton* down_btn_ = nullptr;
    QPushButton* save_btn_ = nullptr;
    QPushButton* delete_btn_ = nullptr;

    std::vector<core::VaultItem> items_;
    int64_t editor_id_ = 0;
    int64_t select_after_load_ = 0;
    int load_generation_ = 0;
    bool dirty_ = false;
    bool loading_editor_ = false;
    bool applying_selection_ = false;
};

}  // namespace yuli::vault::ui
