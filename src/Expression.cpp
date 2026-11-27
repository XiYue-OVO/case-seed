#include "Expression.h"

#include <cmath>
#include <cstdlib>

namespace {

// 求值过程中的错误（含中文原因，直接回显到日志）
struct ExprError {
    std::wstring msg;
};

enum class TokKind {
    End,
    Number,
    Ident,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    LParen,
    RParen
};

struct Token {
    TokKind kind = TokKind::End;
    double number = 0.0;
    std::wstring ident;
};

bool IsAsciiDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }
bool IsAsciiAlpha(wchar_t c) {
    return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z');
}
bool IsIdentChar(wchar_t c) { return IsAsciiAlpha(c) || IsAsciiDigit(c) || c == L'_'; }

class Parser {
public:
    Parser(const std::wstring& text, const VarResolver& resolver)
        : m_text(text), m_resolver(resolver) {}

    double Parse() {
        m_pos = 0;
        m_tok = NextToken();
        const double value = ParseExpr();
        if (m_tok.kind != TokKind::End) {
            throw ExprError{L"表达式中存在多余内容"};
        }
        return value;
    }

private:
    // expr := term { ('+'|'-') term }
    double ParseExpr() {
        double value = ParseTerm();
        for (;;) {
            if (m_tok.kind == TokKind::Plus) {
                m_tok = NextToken();
                value += ParseTerm();
            } else if (m_tok.kind == TokKind::Minus) {
                m_tok = NextToken();
                value -= ParseTerm();
            } else {
                return value;
            }
        }
    }

    // term := factor { ('*'|'/'|'%') factor }
    double ParseTerm() {
        double value = ParseFactor();
        for (;;) {
            if (m_tok.kind == TokKind::Star) {
                m_tok = NextToken();
                value *= ParseFactor();
            } else if (m_tok.kind == TokKind::Slash) {
                m_tok = NextToken();
                const double rhs = ParseFactor();
                if (rhs == 0.0) {
                    throw ExprError{L"表达式除数为 0"};
                }
                value /= rhs;
            } else if (m_tok.kind == TokKind::Percent) {
                m_tok = NextToken();
                const double rhs = ParseFactor();
                if (rhs == 0.0) {
                    throw ExprError{L"表达式取模除数为 0"};
                }
                value = std::fmod(value, rhs);
            } else {
                return value;
            }
        }
    }

    // factor := ('+'|'-') factor | primary
    double ParseFactor() {
        if (m_tok.kind == TokKind::Plus) {
            m_tok = NextToken();
            return ParseFactor();
        }
        if (m_tok.kind == TokKind::Minus) {
            m_tok = NextToken();
            return -ParseFactor();
        }
        return ParsePrimary();
    }

    // primary := number | ident | '(' expr ')'
    double ParsePrimary() {
        if (m_tok.kind == TokKind::Number) {
            const double value = m_tok.number;
            m_tok = NextToken();
            return value;
        }
        if (m_tok.kind == TokKind::Ident) {
            const std::wstring name = m_tok.ident;
            m_tok = NextToken();
            double value = 0.0;
            if (!m_resolver || !m_resolver(name, value)) {
                throw ExprError{L"表达式引用了未定义或未生成的变量: " + name};
            }
            return value;
        }
        if (m_tok.kind == TokKind::LParen) {
            m_tok = NextToken();
            const double value = ParseExpr();
            if (m_tok.kind != TokKind::RParen) {
                throw ExprError{L"表达式缺少右括号"};
            }
            m_tok = NextToken();
            return value;
        }
        throw ExprError{L"表达式语法错误"};
    }

    Token NextToken() {
        while (m_pos < m_text.size() &&
               (m_text[m_pos] == L' ' || m_text[m_pos] == L'\t')) {
            ++m_pos;
        }
        Token tok;
        if (m_pos >= m_text.size()) {
            tok.kind = TokKind::End;
            return tok;
        }
        const wchar_t ch = m_text[m_pos];
        if (IsAsciiDigit(ch) || ch == L'.') {
            const size_t start = m_pos;
            bool hasDot = (ch == L'.');
            ++m_pos;
            while (m_pos < m_text.size()) {
                const wchar_t c = m_text[m_pos];
                if (IsAsciiDigit(c)) {
                    ++m_pos;
                } else if (c == L'.' && !hasDot) {
                    hasDot = true;
                    ++m_pos;
                } else {
                    break;
                }
            }
            const std::wstring num = m_text.substr(start, m_pos - start);
            tok.kind = TokKind::Number;
            tok.number = std::wcstod(num.c_str(), nullptr);
            return tok;
        }
        if (IsAsciiAlpha(ch) || ch == L'_') {
            const size_t start = m_pos;
            while (m_pos < m_text.size() && IsIdentChar(m_text[m_pos])) {
                ++m_pos;
            }
            tok.kind = TokKind::Ident;
            tok.ident = m_text.substr(start, m_pos - start);
            return tok;
        }
        ++m_pos;
        switch (ch) {
            case L'+': tok.kind = TokKind::Plus; break;
            case L'-': tok.kind = TokKind::Minus; break;
            case L'*': tok.kind = TokKind::Star; break;
            case L'/': tok.kind = TokKind::Slash; break;
            case L'%': tok.kind = TokKind::Percent; break;
            case L'(': tok.kind = TokKind::LParen; break;
            case L')': tok.kind = TokKind::RParen; break;
            default: throw ExprError{L"表达式包含非法字符"};
        }
        return tok;
    }

    const std::wstring& m_text;
    const VarResolver& m_resolver;
    size_t m_pos = 0;
    Token m_tok;
};

}  // namespace

bool EvaluateExpression(const std::wstring& expr, const VarResolver& resolveVar,
                        double& outValue, std::wstring* err) {
    if (cs::Trim(expr).empty()) {
        if (err) {
            *err = L"表达式为空";
        }
        return false;
    }
    try {
        Parser parser(expr, resolveVar);
        outValue = parser.Parse();
        return true;
    } catch (const ExprError& e) {
        if (err) {
            *err = e.msg;
        }
        return false;
    } catch (...) {
        if (err) {
            *err = L"表达式求值失败";
        }
        return false;
    }
}
