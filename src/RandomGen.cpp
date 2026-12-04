#include "RandomGen.h"

#include "Expression.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <utility>

namespace {

// 循环块单次展开的元素上限（防止数量异常导致内存暴涨）
constexpr long long kMaxForCount = 1000000;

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
        std::wstring value;
        double numeric = 0.0;
        const bool ok = GenerateValue(cfgIt->second, value, numeric);
        m_generating.erase(name);
        if (!ok) return false;
        // 只有"按名字生成"才写入同名同值缓存；循环块里的批量值不写缓存
        m_values[name] = std::move(value);
        m_numeric[name] = numeric;
        return true;
    }

    // 取值范围（已保证 lo <= hi）。循环块一次性求好后复用，避免每个元素重复求值表达式。
    struct Range {
        double lo = 0.0;
        double hi = 0.0;
    };

    bool ResolveRange(const PlaceholderConfig& cfg, Range& r) {
        if (cfg.type == ValueType::String) {
            if (!EvalExpr(cfg.lenMinExpr, r.lo)) {
                return false;
            }
            if (!EvalExpr(cfg.lenMaxExpr, r.hi)) {
                return false;
            }
        } else {
            if (!EvalExpr(cfg.minExpr, r.lo)) {
                return false;
            }
            if (!EvalExpr(cfg.maxExpr, r.hi)) {
                return false;
            }
        }
        // 求值后保证 min <= max：表达式可能算出反过来（例如 n-1 与 n-n），这里统一交换。
        if (r.lo > r.hi) {
            std::swap(r.lo, r.hi);
        }
        return true;
    }

    // 按配置生成一个值（不写 m_values 缓存）。内部求一次范围。
    bool GenerateValue(const PlaceholderConfig& cfg, std::wstring& value, double& numeric) {
        Range r;
        if (!ResolveRange(cfg, r)) {
            return false;
        }
        return GenerateValueInRange(cfg, r, value, numeric);
    }

    // 用已求好的范围生成一个值（循环块为每个元素调用它，避免重复求值表达式）。
    bool GenerateValueInRange(const PlaceholderConfig& cfg, const Range& range,
                              std::wstring& value, double& numeric) {
        const double lo = range.lo;
        const double hi = range.hi;

        std::wstring core;
        double numResult = 0.0;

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
            long long intValue = 0;
            bool done = false;
            for (int attempt = 0; attempt < 200 && !done; ++attempt) {
                // 边界优先：一半概率直接取 min 或 max，便于构造边界测试
                if (cfg.preferBoundary && (m_rng() % 2 == 0)) {
                    intValue = (m_rng() % 2 == 0) ? ilo : ihi;
                } else {
                    intValue = std::uniform_int_distribution<long long>(ilo, ihi)(m_rng);
                }
                core = (cfg.type == ValueType::Char)
                           ? std::wstring(1, static_cast<wchar_t>(intValue))
                           : std::to_wstring(intValue);
                done = cfg.allowDuplicate || m_usedValues.find(core) == m_usedValues.end();
            }
            if (!done) {
                // 尝试次数内没找到未用过的值：宁可直接失败，也不静默输出重复数据
                m_error = L"占位符 $" + cfg.name +
                          L"$ 在设定范围内已找不到不重复的值（请扩大范围或允许重复）";
                return false;
            }
            numResult = static_cast<double>(intValue);
        } else if (cfg.type == ValueType::Float) {
            const int decimals = std::clamp(cfg.decimals, 0, 10);
            double floatValue = 0.0;
            bool done = false;
            for (int attempt = 0; attempt < 200 && !done; ++attempt) {
                if (cfg.preferBoundary && (m_rng() % 2 == 0)) {
                    floatValue = (m_rng() % 2 == 0) ? lo : hi;
                } else {
                    floatValue = std::uniform_real_distribution<double>(lo, hi)(m_rng);
                }
                // 先求实际所需长度再动态分配，避免固定缓冲区在极大数值/多小数位时溢出
                // （swprintf_s 缓冲不足会 __fastfail，导致闪退）。
                const int need = _scwprintf(L"%.*f", decimals, floatValue);
                if (need > 0) {
                    std::wstring tmp(static_cast<size_t>(need) + 1, L'\0');
                    swprintf_s(&tmp[0], tmp.size(), L"%.*f", decimals, floatValue);
                    tmp.resize(static_cast<size_t>(need));
                    core = std::move(tmp);
                } else {
                    core = std::to_wstring(floatValue);
                }
                done = cfg.allowDuplicate || m_usedValues.find(core) == m_usedValues.end();
            }
            if (!done) {
                m_error = L"占位符 $" + cfg.name +
                          L"$ 在设定范围内已找不到不重复的值（请扩大范围或允许重复）";
                return false;
            }
            numResult = floatValue;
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
            numResult = static_cast<double>(len);  // 字符串长度可被表达式引用
        }

        const std::wstring full = cfg.prefix + core + cfg.suffix;
        m_usedValues.insert(core);
        value = full;
        numeric = numResult;
        return true;
    }

    bool RenderNodes(const TemplateDoc& doc, std::wstring& out) {
        // 循环块自带换行；若模板里紧跟一个换行则吞掉它，避免多出空行
        bool swallowNewline = false;
        for (const auto& node : doc) {
            if (node.type == NodeType::Text) {
                std::wstring text = node.text;
                if (swallowNewline) {
                    swallowNewline = false;
                    // 行尾可能还有空格/制表符，跳过它们再判断换行，
                    // 否则会留下"只含空格"的多余行。
                    size_t k = 0;
                    while (k < text.size() &&
                           (text[k] == L' ' || text[k] == L'\t' || text[k] == L'\r')) {
                        ++k;
                    }
                    if (k < text.size() && text[k] == L'\n') {
                        text.erase(0, k + 1);
                    }
                }
                out += text;
            } else if (node.type == NodeType::Placeholder) {
                swallowNewline = false;
                if (!EnsureGenerated(node.text)) {
                    return false;
                }
                out += m_values[node.text];
            } else {  // NodeType::ForLine
                if (!RenderForLine(node, out)) {
                    return false;
                }
                swallowNewline = true;
            }
        }
        return true;
    }

    // 判断"不重复"取值时，值域是否容不下 count 个不同值。
    // 仅整数类可可靠计算；浮点/字符串按"容量足够"处理。
    bool DistinctCapacityExceeded(const PlaceholderConfig& cfg, const Range& r,
                                  long long count) const {
        if (cfg.type != ValueType::Integer && cfg.type != ValueType::LongInteger &&
            cfg.type != ValueType::Char) {
            return false;
        }
        double ilo = std::floor(r.lo);
        double ihi = std::floor(r.hi);
        if (cfg.type == ValueType::Char) {
            ilo = std::max<double>(0.0, std::min<double>(0xFFFF, ilo));
            ihi = std::max<double>(0.0, std::min<double>(0xFFFF, ihi));
        }
        if (ilo > ihi) std::swap(ilo, ihi);
        // 用 double 计算容量，避免 long long 在极大范围下溢出
        const double capacity = ihi - ilo + 1.0;
        return capacity < static_cast<double>(count);
    }

    // 循环块 for($n$,$a$)：输出 n 个"按 $a$ 的配置生成"的值，空格分隔 + 换行。
    bool RenderForLine(const TemplateNode& node, std::wstring& out) {
        // 1) 必须独占一行（for 代表"一整行"）
        if (!node.lineAlone) {
            m_error = L"循环块 for($" + node.text + L"$,$" + node.itemName +
                      L"$) 必须独占一行（行内不能有其他内容）";
            return false;
        }

        // 2) 数量占位符必须按模板文本顺序先出现
        if (!node.countDefinedBefore) {
            m_error = L"循环块 for($" + node.text + L"$,$" + node.itemName +
                      L"$) 中的 $" + node.text + L"$ 必须在本行之前作为占位符出现";
            return false;
        }

        const auto cntCfgIt = m_configs.find(node.text);
        const auto numIt = m_numeric.find(node.text);
        if (cntCfgIt == m_configs.end() || numIt == m_numeric.end() ||
            m_values.find(node.text) == m_values.end()) {
            m_error = L"循环块 for($" + node.text + L"$,$" + node.itemName +
                      L"$) 中的 $" + node.text + L"$ 必须在本行之前作为占位符出现";
            return false;
        }

        // 3) 数量只接受整数/浮点；字符（字符码）与字符串（长度）容易误用，直接拒绝
        const ValueType cntType = cntCfgIt->second.type;
        if (cntType == ValueType::Char || cntType == ValueType::String) {
            m_error = L"循环块的数量 $" + node.text + L"$ 必须是整数或浮点数（当前为" +
                      ValueTypeName(cntType) + L"）";
            return false;
        }

        // 4) 数量换算（先做范围判断再转整数，避免浮点极大值转换的行为不确定）
        const double dv = numIt->second;
        if (!(dv > 0.0)) {  // n <= 0 或非数值：输出空行
            out += L'\n';
            return true;
        }
        if (dv >= static_cast<double>(kMaxForCount) + 1.0) {
            m_error = L"循环块数量 " + std::to_wstring(static_cast<long long>(kMaxForCount)) +
                      L" 已是上限，请减小 $" + node.text + L"$";
            return false;
        }
        const long long count = static_cast<long long>(std::floor(dv));

        const auto cfgIt = m_configs.find(node.itemName);
        if (cfgIt == m_configs.end() || !cfgIt->second.configured) {
            m_error = L"循环块的元素占位符 $" + node.itemName + L"$ 尚未配置类型与范围";
            return false;
        }
        const PlaceholderConfig& cfg = cfgIt->second;

        // 5) 范围只求一次，供全部元素复用（避免每元素重复求值表达式）
        Range range;
        if (!ResolveRange(cfg, range)) {
            return false;
        }

        // 6) 要求不重复但值域不够时明确报错，而不是静默输出重复值
        if (!cfg.allowDuplicate && !cfg.preferBoundary &&
            DistinctCapacityExceeded(cfg, range, count)) {
            m_error = L"循环块需要 " + std::to_wstring(count) + L" 个不重复的值，但 $" +
                      node.itemName + L"$ 的取值范围容不下（请扩大范围或允许重复）";
            return false;
        }

        for (long long i = 0; i < count; ++i) {
            std::wstring value;
            double numeric = 0.0;
            if (!GenerateValueInRange(cfg, range, value, numeric)) {
                return false;
            }
            if (i > 0) out += L' ';
            out += value;
        }
        out += L'\n';  // "然后回车"；\r\n 转换由 GenerateSample 统一处理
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
