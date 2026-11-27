#include "RandomGen.h"

#include "Expression.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <utility>

namespace {

class Generator {
public:
    Generator(const PlaceholderMap& configs, uint64_t seed)
        : m_configs(configs), m_rng(seed) {}

    bool Render(const TemplateDoc& doc, std::wstring& out, std::wstring& err) {
        if (!RenderNodes(doc, out)) {
            err = m_error;
            return false;
        }
        return true;
    }

private:
    // ---- 表达式求值：变量名通过回调走 ResolveVar，可触发惰性生成 ----
    bool EvalExpr(const std::wstring& text, double& value) {
        VarResolver resolver = [this](const std::wstring& name, double& v) -> bool {
            return ResolveVar(name, v);
        };
        if (!EvaluateExpression(text, resolver, value, &m_error)) {
            return false;
        }
        return true;
    }

    // 变量解析：若该占位符尚未生成，则先生成它。
    // 这是"表达式引用求值"的核心：例如 maxExpr = "n*n" 时，
    // n 可能还没被模板渲染到，这里按需生成 n 并取其数值。
    bool ResolveVar(const std::wstring& name, double& value) {
        if (!EnsureGenerated(name)) {
            return false;
        }
        const auto it = m_numeric.find(name);
        if (it == m_numeric.end()) {
            m_error = L"占位符 $" + name + L"$ 不是数值类型，不能用于表达式";
            return false;
        }
        value = it->second;
        return true;
    }

    // ---- 同名占位符一致性 ----
    // 每个名字只在第一次需要时生成一次，结果缓存在 m_values / m_numeric 中；
    // 之后所有对该名字的引用（模板中出现、表达式引用）都直接取缓存。
    bool EnsureGenerated(const std::wstring& name) {
        if (m_values.find(name) != m_values.end()) {
            return true;  // 已生成，直接复用 —— 保证同名同值
        }
        const auto cfgIt = m_configs.find(name);
        if (cfgIt == m_configs.end() || !cfgIt->second.configured) {
            m_error = L"占位符 $" + name + L"$ 尚未配置类型与范围";
            return false;
        }
        if (m_generating.find(name) != m_generating.end()) {
            m_error = L"占位符 $" + name + L"$ 存在循环依赖（表达式互相引用）";
            return false;
        }

        m_generating.insert(name);
        const bool ok = GenerateOne(cfgIt->second);
        m_generating.erase(name);
        return ok;
    }

    bool GenerateOne(const PlaceholderConfig& cfg) {
        double lo = 0.0;
        double hi = 0.0;

        if (cfg.type == ValueType::String) {
            if (!EvalExpr(cfg.lenMinExpr, lo)) {
                return false;
            }
            if (!EvalExpr(cfg.lenMaxExpr, hi)) {
                return false;
            }
        } else {
            if (!EvalExpr(cfg.minExpr, lo)) {
                return false;
            }
            if (!EvalExpr(cfg.maxExpr, hi)) {
                return false;
            }
        }

        // 求值后保证 min <= max：表达式可能算出反过来（例如 n-1 与 n-n），这里统一交换。
        if (lo > hi) {
            std::swap(lo, hi);
        }

        std::wstring core;
        double numeric = 0.0;

        if (cfg.type == ValueType::Integer || cfg.type == ValueType::LongInteger ||
            cfg.type == ValueType::Char) {
            long long ilo = static_cast<long long>(std::floor(lo));
            long long ihi = static_cast<long long>(std::floor(hi));
            if (cfg.type == ValueType::Char) {
                ilo = std::max<long long>(0, std::min<long long>(0xFFFF, ilo));
                ihi = std::max<long long>(0, std::min<long long>(0xFFFF, ihi));
            }
            if (ilo > ihi) {
                std::swap(ilo, ihi);
            }
            long long value = 0;
            bool done = false;
            for (int attempt = 0; attempt < 200 && !done; ++attempt) {
                // 边界优先：一半概率直接取 min 或 max，便于构造边界测试
                if (cfg.preferBoundary && (m_rng() % 2 == 0)) {
                    value = (m_rng() % 2 == 0) ? ilo : ihi;
                } else {
                    value = std::uniform_int_distribution<long long>(ilo, ihi)(m_rng);
                }
                core = (cfg.type == ValueType::Char)
                           ? std::wstring(1, static_cast<wchar_t>(value))
                           : std::to_wstring(value);
                done = cfg.allowDuplicate || m_usedValues.find(core) == m_usedValues.end();
            }
            numeric = static_cast<double>(value);
        } else if (cfg.type == ValueType::Float) {
            const int decimals = std::clamp(cfg.decimals, 0, 10);
            double value = 0.0;
            bool done = false;
            for (int attempt = 0; attempt < 200 && !done; ++attempt) {
                if (cfg.preferBoundary && (m_rng() % 2 == 0)) {
                    value = (m_rng() % 2 == 0) ? lo : hi;
                } else {
                    value = std::uniform_real_distribution<double>(lo, hi)(m_rng);
                }
                // 先求实际所需长度再动态分配，避免固定缓冲区在极大数值/多小数位时溢出
                // （swprintf_s 缓冲不足会 __fastfail，导致闪退）。
                const int need = _scwprintf(L"%.*f", decimals, value);
                if (need > 0) {
                    std::wstring tmp(static_cast<size_t>(need) + 1, L'\0');
                    swprintf_s(&tmp[0], tmp.size(), L"%.*f", decimals, value);
                    tmp.resize(static_cast<size_t>(need));
                    core = std::move(tmp);
                } else {
                    core = std::to_wstring(value);
                }
                done = cfg.allowDuplicate || m_usedValues.find(core) == m_usedValues.end();
            }
            numeric = value;
        } else {  // ValueType::String
            if (cfg.charset.empty()) {
                m_error = L"占位符 $" + cfg.name + L"$ 的字符集为空";
                return false;
            }
            const int ilo = static_cast<int>(std::floor(lo));
            const int ihi = static_cast<int>(std::floor(hi));
            const int len = std::uniform_int_distribution<int>(
                std::max(0, ilo), std::max(0, ihi))(m_rng);
            core.reserve(static_cast<size_t>(len));
            for (int i = 0; i < len; ++i) {
                const size_t index = static_cast<size_t>(m_rng() % cfg.charset.size());
                core.push_back(cfg.charset[index]);
            }
            numeric = static_cast<double>(len);  // 字符串长度可被表达式引用
        }

        const std::wstring full = cfg.prefix + core + cfg.suffix;
        m_values[cfg.name] = full;
        m_numeric[cfg.name] = numeric;
        m_usedValues.insert(core);
        return true;
    }

    bool RenderNodes(const TemplateDoc& doc, std::wstring& out) {
        for (const auto& node : doc) {
            if (node.type == NodeType::Text) {
                out += node.text;
            } else {  // NodeType::Placeholder
                if (!EnsureGenerated(node.text)) {
                    return false;
                }
                out += m_values[node.text];
            }
        }
        return true;
    }

    const PlaceholderMap& m_configs;
    std::mt19937_64 m_rng;
    std::map<std::wstring, std::wstring> m_values;
    std::map<std::wstring, double> m_numeric;
    std::set<std::wstring> m_generating;
    std::set<std::wstring> m_usedValues;
    std::wstring m_error;
};

}  // namespace

bool GenerateSample(const TemplateDoc& doc, const PlaceholderMap& configs,
                    uint64_t seedValue, bool crlf, std::wstring& outText,
                    std::wstring& err) {
    Generator generator(configs, seedValue);
    std::wstring text;
    if (!generator.Render(doc, text, err)) {
        return false;
    }
    if (crlf) {
        cs::ReplaceAll(text, L"\n", L"\r\n");
    }
    outText = std::move(text);
    return true;
}
