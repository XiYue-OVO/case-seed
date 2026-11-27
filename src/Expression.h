#pragma once

// Expression.h - 小型表达式求值器
// 支持 + - * / % 、括号、一元正负号、变量名（变量名由回调解析）。
// 典型用途：占位符范围 min/max 写成 "1"、"n*n"、"n-1"、"m" 等。

#include "Common.h"

#include <functional>

// 变量名解析回调：找到则写入 value 并返回 true，否则返回 false。
using VarResolver = std::function<bool(const std::wstring& name, double& value)>;

bool EvaluateExpression(const std::wstring& expr, const VarResolver& resolveVar,
                        double& outValue, std::wstring* err = nullptr);
