#pragma once

// Template.h - 模板解析与占位符配置结构
// 模板语法：
//   $name$              占位符（name 由字母/数字/下划线组成）
//   for($n$,$a$)        循环块：输出 n 个"按 $a$ 的配置生成"的值（空格分隔 + 换行）
//                       $n$ 必须是本行之前已出现过的占位符

#include "Common.h"

#include <map>
#include <vector>

enum class ValueType { Integer, LongInteger, Float, Char, String };

std::wstring ValueTypeName(ValueType type);
ValueType ValueTypeFromIndex(int index);
int ValueTypeToIndex(ValueType type);

struct PlaceholderConfig {
    std::wstring name;
    ValueType type = ValueType::Integer;

    // min/max 支持纯数字或表达式（变量名、+ - * / %、括号）
    std::wstring minExpr = L"1";
    std::wstring maxExpr = L"100";

    int decimals = 2;  // 浮点数保留小数位
    std::wstring charset = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::wstring lenMinExpr = L"1";
    std::wstring lenMaxExpr = L"10";

    bool allowDuplicate = true;   // 同一文件内是否允许重复值
    bool preferBoundary = false;  // 是否优先取边界值（便于测试边界）
    bool configured = false;      // 用户是否已在属性对话框中确认过配置

    std::wstring prefix;  // 可选前后缀（作用于最终输出值）
    std::wstring suffix;
};

using PlaceholderMap = std::map<std::wstring, PlaceholderConfig>;

enum class NodeType { Text, Placeholder, ForLine };

struct TemplateNode {
    NodeType type = NodeType::Text;
    std::wstring text;      // Text:字面文本；Placeholder:名称；ForLine:数量占位符名
    std::wstring itemName;  // ForLine:元素占位符名（用它的配置生成每个元素）

    // 仅 ForLine 使用（解析阶段填写，供渲染阶段校验）
    bool countDefinedBefore = true;  // $n$ 是否在模板文本顺序上先出现（不被表达式懒生成影响）
    bool lineAlone = true;           // 是否独占一行（前后除空白外没有其他内容）
};

using TemplateDoc = std::vector<TemplateNode>;

// 解析模板；会把 \r\n / \r 统一归一化成 \n
TemplateDoc ParseTemplate(const std::wstring& source);

// 收集模板中所有占位符名称（按首次出现顺序去重）
std::vector<std::wstring> CollectPlaceholderNames(const TemplateDoc& doc);

// 在原始文本中定位 "$name$" 的字符位置，找不到返回 std::wstring::npos
size_t FindPlaceholderPosition(const std::wstring& text, const std::wstring& name);

// 判断字符串是否为合法的占位符名称
bool IsValidPlaceholderName(const std::wstring& name);
