#pragma once

// RandomGen.h - 随机数据生成
// 关键保证：
//   1) 同一份样例中同名占位符只生成一次，所有出现位置共享同一个值；
//   2) min/max 表达式可以引用其他占位符，引用时按需惰性生成被引用变量；
//   3) 检测循环引用，避免无限递归。

#include "Common.h"
#include "Template.h"

#include <cstdint>

bool GenerateSample(const TemplateDoc& doc, const PlaceholderMap& configs,
                    uint64_t seedValue, bool crlf, std::wstring& outText,
                    std::wstring& err);
