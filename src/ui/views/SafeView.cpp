// coding: utf-8
// =============================================================================
// SafeView.cpp
// =============================================================================
#include "SafeView.h"

#include "ErrorMessages.h"
#include "IconKit.h"
#include "IpcClient.h"
#include "MarkdownUtil.h"
#include "SafePlacement.h"
#include "TagInputWidget.h"
#include "Theme.h"

#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace yuli::vault::ui {

namespace {

constexpr int kRoleId = Qt::UserRole;
constexpr int kRoleType = Qt::UserRole + 1;

qint64 item_id(const QTreeWidgetItem* item) {
    return item->data(0, kRoleId).toLongLong();
}

core::VaultItemType item_type(const QTreeWidgetItem* item) {
    return static_cast<core::VaultItemType>(item->data(0, kRoleType).toInt());
}

QString icon_for(core::VaultItemType type) {
    switch (type) {
        case core::VaultItemType::Notebook:
            return QStringLiteral(":/icons/folder-open.svg");
        case core::VaultItemType::Group:
            return QStringLiteral(":/icons/chevron-down.svg");
        default:
            return QStringLiteral(":/icons/pencil.svg");
    }
}

QTreeWidgetItem* find_in(QTreeWidgetItem* item, qint64 id) {
    if (item_id(item) == id) return item;
    for (int i = 0; i < item->childCount(); ++i) {
        if (auto* found = find_in(item->child(i), id)) return found;
    }
    return nullptr;
}

}  // namespace

SafeTree::SafeTree(QWidget* parent) : QTreeWidget(parent) {
    setHeaderHidden(true);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::MoveAction);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setRootIsDecorated(true);
    setIconSize(QSize(16, 16));
}

QTreeWidgetItem* SafeTree::find_id(qint64 id) const {
    for (int i = 0; i < topLevelItemCount(); ++i) {
        if (auto* found = find_in(topLevelItem(i), id)) return found;
    }
    return nullptr;
}

SafeTree::ResolvedDrop SafeTree::resolve_drop(const QDropEvent* event) const {
    ResolvedDrop rejected;
    if (event->source() != this) return rejected;
    auto* dragged = currentItem();
    if (dragged == nullptr) return rejected;

    const qint64 dragged_id = item_id(dragged);
    const auto dragged_type = item_type(dragged);
    auto* target = itemAt(event->position().toPoint());
    const auto indicator = dropIndicatorPosition();
    if (target != nullptr && item_id(target) == dragged_id) return rejected;

    auto parent_id_of = [](QTreeWidgetItem* item) -> qint64 {
        if (item == nullptr || item->parent() == nullptr) return 0;
        return item_id(item->parent());
    };

    qint64 new_parent = 0;
    bool append = false;
    bool below = false;
    QTreeWidgetItem* anchor = nullptr;

    if (target == nullptr || indicator == QAbstractItemView::OnViewport) {
        new_parent = 0;
        append = true;
    } else if (indicator == QAbstractItemView::OnItem) {
        const auto target_type = item_type(target);
        if (target_type == core::VaultItemType::Notebook ||
            target_type == core::VaultItemType::Group) {
            new_parent = item_id(target);
            append = true;
        } else {
            new_parent = parent_id_of(target);
            anchor = target;
            below = true;
        }
    } else {
        new_parent = parent_id_of(target);
        anchor = target;
        below = indicator == QAbstractItemView::BelowItem;
    }

    if (new_parent == dragged_id) return rejected;

    std::optional<core::VaultItemType> parent_type;
    if (new_parent != 0) {
        auto* parent_item = find_id(new_parent);
        if (parent_item == nullptr) return rejected;
        parent_type = item_type(parent_item);
    }
    if (!core::validate_safe_placement(dragged_type, new_parent, parent_type).ok()) {
        return rejected;
    }

    QTreeWidgetItem* parent_item = new_parent == 0 ? nullptr : find_id(new_parent);
    const int count = parent_item != nullptr ? parent_item->childCount() : topLevelItemCount();
    QList<QTreeWidgetItem*> siblings;
    for (int i = 0; i < count; ++i) {
        auto* child = parent_item != nullptr ? parent_item->child(i) : topLevelItem(i);
        if (item_id(child) != dragged_id) siblings.append(child);
    }

    int index = static_cast<int>(siblings.size());
    if (!append && anchor != nullptr) {
        int at = static_cast<int>(siblings.indexOf(anchor));
        if (at < 0) at = index;
        index = below ? at + 1 : at;
    }
    return ResolvedDrop{true, new_parent, index};
}

void SafeTree::dragMoveEvent(QDragMoveEvent* event) {
    QTreeWidget::dragMoveEvent(event);
    if (resolve_drop(event).ok) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void SafeTree::dropEvent(QDropEvent* event) {
    const auto drop = resolve_drop(event);
    auto* dragged = currentItem();
    if (!drop.ok || dragged == nullptr) {
        event->ignore();
        return;
    }
    // CopyAction keeps the source row. The model reload applies the real move.
    // MoveAction would make QAbstractItemView delete the row after dropEvent.
    event->setDropAction(Qt::CopyAction);
    event->accept();
    emit item_reparented(item_id(dragged), drop.parent_id, drop.index);
}

SafeView::SafeView(IpcClient* client, QWidget* parent)
    : QWidget(parent), client_(client) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(0);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    auto* left = new QWidget(splitter);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 8, 0);
    left_layout->setSpacing(8);

    auto* tools = new QHBoxLayout();
    tools->setSpacing(8);
    new_page_btn_ = new QPushButton(tr("New page"), left);
    new_notebook_btn_ = new QPushButton(tr("New notebook"), left);
    new_group_btn_ = new QPushButton(tr("New group"), left);
    for (auto* button : {new_page_btn_, new_notebook_btn_, new_group_btn_}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("cssClass", QStringLiteral("outline"));
        tools->addWidget(button);
    }
    tools->addStretch(1);
    left_layout->addLayout(tools);

    tree_ = new SafeTree(left);
    tree_->setProperty("cssClass", QStringLiteral("card"));
    left_layout->addWidget(tree_, 1);

    auto* move_row = new QHBoxLayout();
    up_btn_ = new QPushButton(tr("Move up"), left);
    down_btn_ = new QPushButton(tr("Move down"), left);
    for (auto* button : {up_btn_, down_btn_}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("cssClass", QStringLiteral("outline"));
        move_row->addWidget(button);
    }
    move_row->addStretch(1);
    left_layout->addLayout(move_row);

    auto* right = new QWidget(splitter);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(8, 0, 0, 0);
    right_layout->setSpacing(8);

    empty_label_ = new QLabel(tr("Select a page, or create one."), right);
    empty_label_->setProperty("cssClass", QStringLiteral("emptyHint"));
    empty_label_->setAlignment(Qt::AlignCenter);
    right_layout->addWidget(empty_label_, 1);

    form_ = new QWidget(right);
    auto* form_layout = new QVBoxLayout(form_);
    form_layout->setContentsMargins(0, 0, 0, 0);
    form_layout->setSpacing(8);

    kind_label_ = new QLabel(form_);
    kind_label_->setProperty("cssClass", QStringLiteral("caption"));
    form_layout->addWidget(kind_label_);

    title_edit_ = new QLineEdit(form_);
    title_edit_->setPlaceholderText(tr("Title"));
    title_edit_->setProperty("cssClass", QStringLiteral("inputField"));
    form_layout->addWidget(title_edit_);

    body_panel_ = new QWidget(form_);
    auto* body_layout = new QVBoxLayout(body_panel_);
    body_layout->setContentsMargins(0, 0, 0, 0);
    body_layout->setSpacing(8);
    auto* tags_caption = new QLabel(tr("Tags"), body_panel_);
    tags_caption->setProperty("cssClass", QStringLiteral("caption"));
    body_layout->addWidget(tags_caption);
    tags_ = new TagInputWidget(body_panel_);
    body_layout->addWidget(tags_);

    auto* editors = new QSplitter(Qt::Vertical, body_panel_);
    body_edit_ = new QPlainTextEdit(editors);
    body_edit_->setPlaceholderText(tr("Markdown"));
    preview_ = new QTextBrowser(editors);
    preview_->setOpenExternalLinks(true);
    editors->addWidget(body_edit_);
    editors->addWidget(preview_);
    editors->setStretchFactor(0, 1);
    editors->setStretchFactor(1, 1);
    body_layout->addWidget(editors, 1);
    form_layout->addWidget(body_panel_, 1);

    auto* actions = new QHBoxLayout();
    save_btn_ = new QPushButton(tr("Save"), form_);
    save_btn_->setProperty("cssClass", QStringLiteral("primary"));
    delete_btn_ = new QPushButton(tr("Delete"), form_);
    delete_btn_->setProperty("cssClass", QStringLiteral("outline"));
    save_btn_->setCursor(Qt::PointingHandCursor);
    delete_btn_->setCursor(Qt::PointingHandCursor);
    actions->addWidget(save_btn_);
    actions->addWidget(delete_btn_);
    actions->addStretch(1);
    form_layout->addLayout(actions);

    right_layout->addWidget(form_, 1);
    form_->hide();

    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({280, 640});
    root->addWidget(splitter);

    connect(new_page_btn_, &QPushButton::clicked, this, [this] {
        create_item(core::VaultItemType::SecureNote);
    });
    connect(new_notebook_btn_, &QPushButton::clicked, this, [this] {
        create_item(core::VaultItemType::Notebook);
    });
    connect(new_group_btn_, &QPushButton::clicked, this, [this] {
        create_item(core::VaultItemType::Group);
    });
    connect(up_btn_, &QPushButton::clicked, this, [this] { move_current(-1); });
    connect(down_btn_, &QPushButton::clicked, this, [this] { move_current(1); });
    connect(save_btn_, &QPushButton::clicked, this, [this] { (void)save_current(false); });
    connect(delete_btn_, &QPushButton::clicked, this, &SafeView::delete_current);
    connect(tree_, &QTreeWidget::currentItemChanged, this, &SafeView::on_current_changed);
    connect(tree_, &SafeTree::item_reparented, this, &SafeView::on_item_reparented);
    connect(title_edit_, &QLineEdit::textChanged, this, [this] {
        if (!loading_editor_) dirty_ = true;
    });
    connect(body_edit_, &QPlainTextEdit::textChanged, this, [this] {
        if (loading_editor_) return;
        dirty_ = true;
        preview_->setHtml(markdown_to_html(body_edit_->toPlainText()));
    });
    connect(tags_, &TagInputWidget::tags_changed, this, [this] {
        if (!loading_editor_) dirty_ = true;
    });
    if (auto* theme = Theme::instance()) {
        connect(theme, &Theme::theme_changed, this, [this](Theme::Mode) {
            rebuild_tree(editor_id_);
        });
    }
    update_buttons();
}

void SafeView::refresh() {
    if (!prepare_to_leave_editor()) return;
    reload();
}

void SafeView::clear_contents() {
    ++load_generation_;
    dirty_ = false;
    items_.clear();
    editor_id_ = 0;
    select_after_load_ = 0;
    if (tree_ != nullptr) {
        QSignalBlocker blocker(tree_);
        tree_->clear();
    }
    load_editor(0);
    emit page_count_changed(0);
}

void SafeView::reload() {
    if (client_ == nullptr) return;
    const int generation = ++load_generation_;
    auto* watcher = new QFutureWatcher<core::Result<protocol::ListEntriesResponse>>(this);
    connect(watcher, &QFutureWatcher<core::Result<protocol::ListEntriesResponse>>::finished,
            this, [this, watcher, generation] {
        auto result = watcher->result();
        watcher->deleteLater();
        if (generation != load_generation_) return;
        if (!result.ok()) {
            QMessageBox::warning(this, tr("Safe"), friendly_message(result.error()));
            return;
        }
        items_.clear();
        for (const auto& entry : result.value().entries) {
            if (core::is_safe_tree_item(entry.type)) items_.push_back(entry);
        }
        if (tags_ != nullptr) {
            auto tags = client_->list_tags();
            if (tags.ok()) tags_->set_existing_tags(tags.value().tags);
        }
        const int64_t prefer = select_after_load_ != 0 ? select_after_load_ : editor_id_;
        select_after_load_ = 0;
        rebuild_tree(prefer);
        emit page_count_changed(static_cast<int>(items_.size()));
    });
    watcher->setFuture(client_->list_entries_async());
}

void SafeView::rebuild_tree(int64_t prefer_id) {
    QString kept_title;
    QString kept_body;
    std::vector<core::Tag> kept_tags;
    const bool keep_dirty = dirty_ && editor_id_ != 0;
    if (keep_dirty) {
        kept_title = title_edit_->text();
        kept_body = body_edit_->toPlainText();
        kept_tags = tags_->selected_tags();
    }

    QSignalBlocker blocker(tree_);
    applying_selection_ = true;
    tree_->clear();

    std::function<void(QTreeWidgetItem*, int64_t)> add_children =
        [&](QTreeWidgetItem* parent_node, int64_t parent_id) {
            std::vector<const core::VaultItem*> kids;
            for (const auto& item : items_) {
                if (item.parent_id == parent_id && core::is_safe_tree_item(item.type)) {
                    kids.push_back(&item);
                }
            }
            std::sort(kids.begin(), kids.end(),
                      [](const core::VaultItem* a, const core::VaultItem* b) {
                          if (a->sort_order != b->sort_order) return a->sort_order < b->sort_order;
                          return a->id < b->id;
                      });
            for (const auto* item : kids) {
                auto* node = new QTreeWidgetItem();
                node->setText(0, QString::fromStdString(item->title));
                node->setData(0, kRoleId, static_cast<qlonglong>(item->id));
                node->setData(0, kRoleType, static_cast<int>(item->type));
                node->setIcon(0, tinted_icon(icon_for(item->type), IconRole::Normal));
                if (parent_node != nullptr) parent_node->addChild(node);
                else tree_->addTopLevelItem(node);
                add_children(node, item->id);
            }
        };
    add_children(nullptr, 0);
    tree_->expandAll();

    QTreeWidgetItem* selected = prefer_id != 0 ? tree_->find_id(prefer_id) : nullptr;
    if (selected == nullptr && tree_->topLevelItemCount() > 0) {
        selected = tree_->topLevelItem(0);
    }
    tree_->setCurrentItem(selected);
    applying_selection_ = false;
    editor_id_ = selected != nullptr ? item_id(selected) : 0;
    load_editor(editor_id_);
    if (keep_dirty && editor_id_ == prefer_id && editor_id_ != 0) {
        loading_editor_ = true;
        title_edit_->setText(kept_title);
        body_edit_->setPlainText(kept_body);
        preview_->setHtml(markdown_to_html(kept_body));
        tags_->set_selected_tags(kept_tags);
        loading_editor_ = false;
        dirty_ = true;
    }
    update_buttons();
}

void SafeView::load_editor(int64_t id) {
    const auto* item = find_item(id);
    loading_editor_ = true;
    if (item == nullptr) {
        form_->hide();
        empty_label_->show();
        title_edit_->clear();
        body_edit_->clear();
        preview_->clear();
        tags_->set_selected_tags({});
        dirty_ = false;
        loading_editor_ = false;
        update_buttons();
        return;
    }
    empty_label_->hide();
    form_->show();
    kind_label_->setText(kind_text(item->type));
    title_edit_->setText(QString::fromStdString(item->title));
    const bool is_page = item->type == core::VaultItemType::SecureNote;
    body_panel_->setVisible(is_page);
    if (is_page) {
        body_edit_->setPlainText(QString::fromStdString(item->note));
        preview_->setHtml(markdown_to_html(item->note));
        tags_->set_selected_tags(item->tags);
    } else {
        body_edit_->clear();
        preview_->clear();
        tags_->set_selected_tags({});
    }
    dirty_ = false;
    loading_editor_ = false;
    update_buttons();
}

void SafeView::update_buttons() {
    const auto* item = find_item(editor_id_);
    const bool has_item = item != nullptr;
    save_btn_->setEnabled(has_item);
    delete_btn_->setEnabled(has_item);
    new_group_btn_->setEnabled(notebook_id_for(item) != 0);
    bool can_up = false;
    bool can_down = false;
    if (item != nullptr) {
        const auto ids = ordered_child_ids(item->parent_id);
        const auto it = std::find(ids.begin(), ids.end(), item->id);
        if (it != ids.end()) {
            const auto index = static_cast<int>(std::distance(ids.begin(), it));
            can_up = index > 0;
            can_down = index + 1 < static_cast<int>(ids.size());
        }
    }
    up_btn_->setEnabled(can_up);
    down_btn_->setEnabled(can_down);
}

bool SafeView::save_current(bool reload_after) {
    auto* item = find_item(editor_id_);
    if (item == nullptr || client_ == nullptr) return false;
    const QString title = title_edit_->text().trimmed();
    if (title.isEmpty()) {
        QMessageBox::warning(this, tr("Safe"), tr("Title is required."));
        return false;
    }
    core::VaultItem copy = *item;
    copy.title = title.toStdString();
    if (copy.type == core::VaultItemType::SecureNote) {
        copy.note = body_edit_->toPlainText().toStdString();
        copy.tags = tags_->selected_tags();
    } else {
        copy.note.clear();
        copy.tags.clear();
    }
    auto result = client_->update_entry(copy);
    if (!result.ok()) {
        QMessageBox::warning(this, tr("Safe"), friendly_message(result.error()));
        return false;
    }
    *item = result.value().entry;
    dirty_ = false;
    if (auto* node = tree_->find_id(item->id)) {
        node->setText(0, QString::fromStdString(item->title));
    }
    if (reload_after) reload();
    return true;
}

bool SafeView::prepare_to_leave_editor() {
    if (!dirty_) return true;
    switch (ask_unsaved()) {
        case UnsavedChoice::Cancel:
            return false;
        case UnsavedChoice::Discard:
            dirty_ = false;
            return true;
        case UnsavedChoice::Save:
            return save_current(false);
    }
    return false;
}

SafeView::UnsavedChoice SafeView::ask_unsaved() const {
    const auto* item = find_item(editor_id_);
    const QString title = item != nullptr
        ? QString::fromStdString(item->title)
        : title_edit_->text().trimmed();
    QMessageBox box(const_cast<SafeView*>(this));
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Unsaved changes"));
    box.setText(tr("Save changes to \"%1\"?").arg(title));
    auto* save = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
    auto* cancel = box.addButton(tr("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(save);
    box.exec();
    if (box.clickedButton() == save) return UnsavedChoice::Save;
    if (box.clickedButton() == cancel) return UnsavedChoice::Cancel;
    return UnsavedChoice::Discard;
}

void SafeView::create_item(core::VaultItemType type) {
    if (client_ == nullptr) return;
    if (!prepare_to_leave_editor()) return;
    int64_t parent = 0;
    if (type == core::VaultItemType::Group) {
        parent = notebook_id_for(find_item(editor_id_));
        if (parent == 0) {
            QMessageBox::information(this, tr("New group"),
                                     tr("A group can only be created inside a notebook."));
            return;
        }
    } else if (type == core::VaultItemType::SecureNote) {
        parent = page_parent_for_new();
    }

    core::VaultItem item;
    item.type = type;
    item.parent_id = parent;
    item.title = default_title(type).toStdString();
    auto result = client_->add_entry(item);
    if (!result.ok()) {
        QMessageBox::warning(this, tr("Safe"), friendly_message(result.error()));
        return;
    }
    select_after_load_ = result.value().entry.id;
    dirty_ = false;
    reload();
}

void SafeView::delete_current() {
    auto* item = find_item(editor_id_);
    if (item == nullptr || client_ == nullptr) return;
    QString question = tr("Delete this page?");
    if (item->type == core::VaultItemType::Notebook) {
        question = tr("Delete this notebook and everything inside it?");
    } else if (item->type == core::VaultItemType::Group) {
        question = tr("Delete this group and its pages?");
    }
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Delete"));
    box.setText(question);
    auto* remove = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
    auto* cancel = box.addButton(tr("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.exec();
    if (box.clickedButton() != remove) return;

    const int64_t id = item->id;
    auto result = client_->remove_entry(id);
    if (!result.ok()) {
        QMessageBox::warning(this, tr("Safe"), friendly_message(result.error()));
        return;
    }
    dirty_ = false;
    editor_id_ = 0;
    reload();
}

void SafeView::move_current(int delta) {
    auto* item = find_item(editor_id_);
    if (item == nullptr) return;
    if (dirty_ && !save_current(false)) return;
    auto ids = ordered_child_ids(item->parent_id);
    const auto it = std::find(ids.begin(), ids.end(), item->id);
    if (it == ids.end()) return;
    const int index = static_cast<int>(std::distance(ids.begin(), it));
    const int next = index + delta;
    if (next < 0 || next >= static_cast<int>(ids.size())) return;
    std::swap(ids[static_cast<size_t>(index)], ids[static_cast<size_t>(next)]);
    if (!reorder(item->parent_id, ids)) return;
    select_after_load_ = item->id;
    reload();
}

bool SafeView::reorder(int64_t parent_id, const std::vector<int64_t>& ordered_ids) {
    if (client_ == nullptr) return false;
    auto result = client_->reorder_children(parent_id, ordered_ids);
    if (!result.ok()) {
        QMessageBox::warning(this, tr("Safe"), friendly_message(result.error()));
        reload();
        return false;
    }
    return true;
}

void SafeView::on_current_changed(QTreeWidgetItem* current, QTreeWidgetItem* previous) {
    if (applying_selection_) return;
    const int64_t now = current != nullptr ? item_id(current) : 0;
    if (now == editor_id_) return;
    if (dirty_) {
        const auto choice = ask_unsaved();
        if (choice == UnsavedChoice::Cancel ||
            (choice == UnsavedChoice::Save && !save_current(false))) {
            applying_selection_ = true;
            tree_->setCurrentItem(previous);
            applying_selection_ = false;
            return;
        }
        dirty_ = false;
    }
    editor_id_ = now;
    load_editor(editor_id_);
}

void SafeView::on_item_reparented(qint64 id, qint64 new_parent, int index) {
    auto* item = find_item(id);
    if (item == nullptr || client_ == nullptr) return;
    const int64_t old_parent = item->parent_id;
    if (old_parent == new_parent) {
        if (dirty_ && !save_current(false)) return;
        auto ids = ordered_child_ids(old_parent);
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
        if (index < 0) index = 0;
        if (index > static_cast<int>(ids.size())) index = static_cast<int>(ids.size());
        ids.insert(ids.begin() + index, id);
        if (!reorder(old_parent, ids)) return;
        select_after_load_ = id;
        reload();
        return;
    }

    if (dirty_ && editor_id_ != id && !save_current(false)) return;
    core::VaultItem copy = *item;
    if (editor_id_ == id) {
        const QString title = title_edit_->text().trimmed();
        if (!title.isEmpty()) copy.title = title.toStdString();
        if (copy.type == core::VaultItemType::SecureNote) {
            copy.note = body_edit_->toPlainText().toStdString();
            copy.tags = tags_->selected_tags();
        }
    }
    copy.parent_id = new_parent;
    copy.sort_order = index;
    auto updated = client_->update_entry(copy);
    if (!updated.ok()) {
        QMessageBox::warning(this, tr("Safe"), friendly_message(updated.error()));
        return;
    }
    dirty_ = false;

    auto new_ids = ordered_child_ids(new_parent);
    if (index < 0) index = 0;
    if (index > static_cast<int>(new_ids.size())) index = static_cast<int>(new_ids.size());
    new_ids.insert(new_ids.begin() + index, id);
    auto old_ids = ordered_child_ids(old_parent);
    old_ids.erase(std::remove(old_ids.begin(), old_ids.end(), id), old_ids.end());
    if (!reorder(new_parent, new_ids)) return;
    if (!reorder(old_parent, old_ids)) return;
    select_after_load_ = id;
    reload();
}

const core::VaultItem* SafeView::find_item(int64_t id) const {
    if (id == 0) return nullptr;
    for (const auto& item : items_) {
        if (item.id == id) return &item;
    }
    return nullptr;
}

core::VaultItem* SafeView::find_item(int64_t id) {
    if (id == 0) return nullptr;
    for (auto& item : items_) {
        if (item.id == id) return &item;
    }
    return nullptr;
}

std::vector<int64_t> SafeView::ordered_child_ids(int64_t parent_id) const {
    std::vector<const core::VaultItem*> kids;
    for (const auto& item : items_) {
        if (item.parent_id == parent_id && core::is_safe_tree_item(item.type)) {
            kids.push_back(&item);
        }
    }
    std::sort(kids.begin(), kids.end(),
              [](const core::VaultItem* a, const core::VaultItem* b) {
                  if (a->sort_order != b->sort_order) return a->sort_order < b->sort_order;
                  return a->id < b->id;
              });
    std::vector<int64_t> ids;
    ids.reserve(kids.size());
    for (const auto* kid : kids) ids.push_back(kid->id);
    return ids;
}

int64_t SafeView::notebook_id_for(const core::VaultItem* item) const {
    if (item == nullptr) return 0;
    if (item->type == core::VaultItemType::Notebook) return item->id;
    if (item->type == core::VaultItemType::Group) return item->parent_id;
    if (item->type == core::VaultItemType::SecureNote) {
        const auto* parent = find_item(item->parent_id);
        if (parent == nullptr) return 0;
        if (parent->type == core::VaultItemType::Notebook) return parent->id;
        if (parent->type == core::VaultItemType::Group) return parent->parent_id;
    }
    return 0;
}

int64_t SafeView::page_parent_for_new() const {
    const auto* item = find_item(editor_id_);
    if (item == nullptr) return 0;
    if (item->type == core::VaultItemType::Notebook ||
        item->type == core::VaultItemType::Group) {
        return item->id;
    }
    return item->parent_id;
}

QString SafeView::default_title(core::VaultItemType type) const {
    switch (type) {
        case core::VaultItemType::Notebook:
            return tr("Notebook");
        case core::VaultItemType::Group:
            return tr("Group");
        default:
            return tr("Untitled");
    }
}

QString SafeView::kind_text(core::VaultItemType type) const {
    switch (type) {
        case core::VaultItemType::Notebook:
            return tr("Notebook");
        case core::VaultItemType::Group:
            return tr("Group");
        default:
            return tr("Page");
    }
}

}  // namespace yuli::vault::ui
