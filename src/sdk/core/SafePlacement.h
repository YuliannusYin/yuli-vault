// coding: utf-8
// =============================================================================
// SafePlacement.h
//
// Rules for where a vault item may live in the safe tree.
//   - Root holds pages (SecureNote) and notebooks.
//   - A notebook holds pages and one level of groups.
//   - A group holds pages only.
//   - Login / card / identity / custom stay at parent_id 0, outside the tree.
// =============================================================================
#pragma once

#include <optional>

#include "Error.h"
#include "Types.h"

namespace yuli::vault::core {

/// `parent_type` is empty when `parent_id == 0` (the safe root).
inline Error validate_safe_placement(VaultItemType type,
                                     int64_t parent_id,
                                     const std::optional<VaultItemType>& parent_type) {
    if (parent_id < 0) {
        return Error(ErrorCode::InvalidArgument, "parent id must not be negative");
    }
    if (parent_id == 0) {
        if (parent_type.has_value()) {
            return Error(ErrorCode::InvalidArgument, "the safe root has no parent type");
        }
    } else if (!parent_type.has_value()) {
        return Error(ErrorCode::InvalidArgument, "parent type is required");
    }

    if (!is_safe_tree_item(type)) {
        if (parent_id != 0) {
            return Error(ErrorCode::InvalidArgument,
                         "only pages, notebooks, and groups can be nested");
        }
        return Error{};
    }

    if (type == VaultItemType::Notebook) {
        if (parent_id != 0) {
            return Error(ErrorCode::InvalidArgument, "a notebook stays at the safe root");
        }
        return Error{};
    }

    if (type == VaultItemType::Group) {
        if (!parent_type.has_value() || *parent_type != VaultItemType::Notebook) {
            return Error(ErrorCode::InvalidArgument, "a group belongs inside a notebook");
        }
        return Error{};
    }

    if (parent_id == 0) {
        return Error{};
    }
    if (*parent_type == VaultItemType::Notebook || *parent_type == VaultItemType::Group) {
        return Error{};
    }
    return Error(ErrorCode::InvalidArgument,
                 "a page belongs at the root, in a notebook, or in a group");
}

}  // namespace yuli::vault::core
