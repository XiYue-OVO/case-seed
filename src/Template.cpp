#include "Template.h"

#include <algorithm>
#include <set>
#include <utility>

namespace {

bool IsIdentChar(wchar_t c) {
    return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
           (c >= L'0' && c <= L'9') || c == L'_';
}

// 从 pos 开始找下一个特殊标记：占位符 '$' 或循环块 "for(" 的起点。
// 必须同时考虑 "for("，否则普通文本会把 "for(" 连同前面内容一起吞掉。
size_t NextSpecial(const std::wstring& s, size_t pos) {
    const size_t dollar = s.find(L'$', pos);
    const size_t forPos = s.find(L"for(", pos);
    if (dollar == std::wstring::npos) return forPos;
    if (forPos == std::wstring::npos) return dollar;
    return (forPos < dollar) ? forPos : dollar;
}

// 尝试在 pos 处解析循环块 for($n$,$a$)。
// 只有完整匹配时才消费字符并追加节点，否则返回 false 交给普通文本处理。
// seen 为当前已按文本顺序出现过的占位符名，用于判定 $n$ 是否"在本行之前出现"。
bool TryParseFor(const std::wstring& s, size_t& pos, TemplateDoc& out,
                 const std::set<std::wstring>& seen) {
    const std::wstring kFor = L"for(";
    if (s.compare(pos, kFor.size(), kFor) != 0) return false;

    size_t p = pos + kFor.size();
    const auto skipWs = [&s, &p]() {
        while (p < s.size() && (s[p] == L' ' || s[p] == L'\t')) ++p;
    };

    auto readDollarName = [&s, &p](std::wstring& name) -> bool {
        if (p >= s.size() || s[p] != L'$') return false;
        const size_t close = s.find(L'$', p + 1);
        if (close == std::wstring::npos) return false;
        name = s.substr(p + 1, close - p - 1);
        if (!IsValidPlaceholderName(name)) return false;
        p = close + 1;
        return true;
    };

    skipWs();
    std::wstring countName;
    if (!readDollarName(countName)) return false;
    skipWs();
    if (p >= s.size() || s[p] != L',') return false;
    ++p;
    skipWs();
    std::wstring itemName;
    if (!readDollarName(itemName)) return false;
    skipWs();
    if (p >= s.size() || s[p] != L')') return false;
    ++p;

    // 是否独占一行：向前只允许空白到行首，向后只允许空白到行尾
    bool lineAlone = true;
    for (size_t q = pos; q > 0; --q) {
        const wchar_t c = s[q - 1];
        if (c == L'\n') break;
        if (c != L' ' && c != L'\t' && c != L'\r') {
            lineAlone = false;
            break;
        }
    }
    if (lineAlone) {
        for (size_t q = p; q < s.size(); ++q) {
            const wchar_t c = s[q];
            if (c == L'\n') break;
            if (c != L' ' && c != L'\t' && c != L'\r') {
                lineAlone = false;
                break;
            }
        }
    }

    TemplateNode node;
    node.type = NodeType::ForLine;
    node.text = countName;
    node.itemName = itemName;
    node.countDefinedBefore = seen.find(countName) != seen.end();
    node.lineAlone = lineAlone;
    out.push_back(std::move(node));
    pos = p;
    return true;
}

void ParseNodes(const std::wstring& s, size_t& pos, TemplateDoc& out) {
    // 按文本顺序记录已经出现过的占位符名（用于循环块的"必须先出现"判定）
    std::set<std::wstring> seen;
    while (pos < s.size()) {
        // 循环块 for($n$,$a$)
        if (s[pos] == L'f' && TryParseFor(s, pos, out, seen)) {
            continue;
        }

        // 占位符 $name$
        if (s[pos] == L'$') {
            const size_t close = s.find(L'$', pos + 1);
            if (close != std::wstring::npos) {
                const std::wstring name = s.substr(pos + 1, close - pos - 1);
                if (IsValidPlaceholderName(name)) {
                    TemplateNode node;
                    node.type = NodeType::Placeholder;
                    node.text = name;
                    out.push_back(std::move(node));
                    seen.insert(name);
                    pos = close + 1;
                    continue;
                }
            }
        }

        // 普通文本：累积到下一个 '$' 之前
        const size_t next = NextSpecial(s, pos);
        const size_t stop = (next == std::wstring::npos) ? s.size() : next;
        if (stop > pos) {
            TemplateNode node;
            node.type = NodeType::Text;
            node.text = s.substr(pos, stop - pos);
            out.push_back(std::move(node));
            pos = stop;
        } else {
            // 无法识别的单个字符（例如不成对的 '$'），作为文本推进，避免死循环
            TemplateNode node;
            node.type = NodeType::Text;
            node.text = s.substr(pos, 1);
            out.push_back(std::move(node));
            ++pos;
        }
    }
}

void CollectNames(const TemplateDoc& doc, std::vector<std::wstring>& names) {
    const auto add = [&names](const std::wstring& name) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    };
    for (const auto& node : doc) {
        if (node.type == NodeType::Placeholder) {
            add(node.text);
        } else if (node.type == NodeType::ForLine) {
            // 元素占位符也需要在列表中配置（它是"每行元素的模板"）
            add(node.itemName);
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
