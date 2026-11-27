#include "Template.h"

#include <algorithm>

namespace {

bool IsIdentChar(wchar_t c) {
    return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
           (c >= L'0' && c <= L'9') || c == L'_';
}

// 从 pos 开始找下一个 '$'（占位符起始）
size_t NextSpecial(const std::wstring& s, size_t pos) {
    return s.find(L'$', pos);
}

void ParseNodes(const std::wstring& s, size_t& pos, TemplateDoc& out) {
    while (pos < s.size()) {
        // 占位符 $name$
        if (s[pos] == L'$') {
            const size_t close = s.find(L'$', pos + 1);
            if (close != std::wstring::npos) {
                const std::wstring name = s.substr(pos + 1, close - pos - 1);
                if (IsValidPlaceholderName(name)) {
                    out.push_back(TemplateNode{NodeType::Placeholder, name});
                    pos = close + 1;
                    continue;
                }
            }
        }

        // 普通文本：累积到下一个 '$' 之前
        const size_t next = NextSpecial(s, pos);
        const size_t stop = (next == std::wstring::npos) ? s.size() : next;
        if (stop > pos) {
            out.push_back(TemplateNode{NodeType::Text, s.substr(pos, stop - pos)});
            pos = stop;
        } else {
            // 无法识别的单个字符（例如不成对的 '$'），作为文本推进，避免死循环
            out.push_back(TemplateNode{NodeType::Text, s.substr(pos, 1)});
            ++pos;
        }
    }
}

void CollectNames(const TemplateDoc& doc, std::vector<std::wstring>& names) {
    for (const auto& node : doc) {
        if (node.type == NodeType::Placeholder) {
            if (std::find(names.begin(), names.end(), node.text) == names.end()) {
                names.push_back(node.text);
            }
        }
    }
}

}  // namespace

bool IsValidPlaceholderName(const std::wstring& name) {
    if (name.empty()) {
        return false;
    }
    for (const wchar_t c : name) {
        if (!IsIdentChar(c)) {
            return false;
        }
    }
    return true;
}

std::wstring ValueTypeName(ValueType type) {
    switch (type) {
        case ValueType::Integer: return L"整数";
        case ValueType::LongInteger: return L"长整数";
        case ValueType::Float: return L"浮点数";
        case ValueType::Char: return L"字符";
        case ValueType::String: return L"字符串";
        default: return L"未知";
    }
}

ValueType ValueTypeFromIndex(int index) {
    switch (index) {
        case 0: return ValueType::Integer;
        case 1: return ValueType::LongInteger;
        case 2: return ValueType::Float;
        case 3: return ValueType::Char;
        case 4: return ValueType::String;
        default: return ValueType::Integer;
    }
}

int ValueTypeToIndex(ValueType type) {
    switch (type) {
        case ValueType::Integer: return 0;
        case ValueType::LongInteger: return 1;
        case ValueType::Float: return 2;
        case ValueType::Char: return 3;
        case ValueType::String: return 4;
        default: return 0;
    }
}

TemplateDoc ParseTemplate(const std::wstring& source) {
    std::wstring normalized = source;
    cs::ReplaceAll(normalized, L"\r\n", L"\n");
    cs::ReplaceAll(normalized, L"\r", L"\n");
    TemplateDoc doc;
    size_t pos = 0;
    ParseNodes(normalized, pos, doc);
    return doc;
}

std::vector<std::wstring> CollectPlaceholderNames(const TemplateDoc& doc) {
    std::vector<std::wstring> names;
    CollectNames(doc, names);
    return names;
}

size_t FindPlaceholderPosition(const std::wstring& text, const std::wstring& name) {
    const std::wstring token = L"$" + name + L"$";
    return text.find(token);
}
