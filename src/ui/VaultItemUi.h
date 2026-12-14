// coding: utf-8
// =============================================================================
// VaultItemUi.h
//
// VaultItemType 的 UI 层共享工具：类型标签 + 按类型的字段语义映射。
// v4.0.0 起所有 5 种类型均可查看/编辑；后端 payload 使用统一 5 槽位
// (account/username/password/website/note)，此处定义每个槽位在不同类型下的
// UI 语义，供新建 / 编辑 / 详情三处复用，保证语义一致。
// =============================================================================
#pragma once

#include <QCoreApplication>
#include <QString>

#include "Types.h"

namespace yuli::vault::ui {

inline QString vault_item_type_label(core::VaultItemType type) {
    switch (type) {
        case core::VaultItemType::Login:
            return QCoreApplication::translate("VaultItemType", "Login");
        case core::VaultItemType::SecureNote:
            return QCoreApplication::translate("VaultItemType", "Secure note");
        case core::VaultItemType::Card:
            return QCoreApplication::translate("VaultItemType", "Card");
        case core::VaultItemType::Identity:
            return QCoreApplication::translate("VaultItemType", "Identity");
        case core::VaultItemType::Custom:
            return QCoreApplication::translate("VaultItemType", "Custom");
    }
    return QCoreApplication::translate("VaultItemType", "Unknown");
}

/// 字段槽位在某种类型下的 UI 语义。
struct FieldSemantics {
    const char* title;
    const char* username;
    const char* account;
    const char* password;
    const char* website;
    bool show_username;
    bool show_account;
    bool show_password;
    bool show_website;
    bool account_required;
    bool password_required;
};

/// 按类型返回 5 个通用字段槽位的语义（标题为裸字符串，调用方 tr() 后再用）。
/// 映射与 InputView / EditEntryDialog / PasswordBookView 共享，避免语义漂移。
inline FieldSemantics field_semantics(core::VaultItemType type) {
    switch (type) {
        case core::VaultItemType::SecureNote:
            return {"Title", "Username", "Account", "Password", "Website",
                    false, false, false, false, false, false};
        case core::VaultItemType::Card:
            return {"Card name", "Cardholder", "Card number", "CVV", "Issuing bank",
                    true, true, true, true, true, false};
        case core::VaultItemType::Identity:
            return {"Full name", "ID number", "ID type", "Password", "Email",
                    true, true, false, true, true, false};
        case core::VaultItemType::Custom:
            return {"Title", "Field 1", "Field 2", "Field 3", "Field 4",
                    true, true, true, true, true, false};
        case core::VaultItemType::Login:
        default:
            return {"Title", "Username", "Account", "Password", "Website",
                    true, true, true, true, true, true};
    }
}

}  // namespace yuli::vault::ui
