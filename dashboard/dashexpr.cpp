#include "dashexpr.h"
#include <QObject>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
enum Func { FAbs, FMin, FMax, FSqrt, FPow, FRound, FFloor, FCeil, FClamp, FLog, FLog10, FExp, FSin, FCos, FTan,
            FAtan2, FSign, FIf };
struct FuncInfo
{
    const char *name;
    Func id;
    int minArgs;
    int maxArgs; //-1: any number
};
const FuncInfo functions[] = {
    {"abs", FAbs, 1, 1},     {"min", FMin, 1, -1},    {"max", FMax, 1, -1},     {"sqrt", FSqrt, 1, 1},
    {"pow", FPow, 2, 2},     {"round", FRound, 1, 1}, {"floor", FFloor, 1, 1},  {"ceil", FCeil, 1, 1},
    {"clamp", FClamp, 3, 3}, {"log", FLog, 1, 1},     {"log10", FLog10, 1, 1},  {"exp", FExp, 1, 1},
    {"sin", FSin, 1, 1},     {"cos", FCos, 1, 1},     {"tan", FTan, 1, 1},      {"atan2", FAtan2, 2, 2},
    {"sign", FSign, 1, 1},   {"if", FIf, 3, 3},
};

const FuncInfo *findFunction(const QString &name)
{
    for (const FuncInfo &f : functions)
        if (name == QLatin1String(f.name)) return &f;
    return nullptr;
}

bool isNameStart(QChar c) { return c.isLetter() || c == '_'; }
bool isNameChar(QChar c) { return c.isLetterOrNumber() || c == '_'; }

qint64 toInt(double v)
{
    if (!std::isfinite(v)) return 0;
    return qint64(std::trunc(std::clamp(v, -9.2e18, 9.2e18)));
}
}

//Recursive descent over the text, building DashExpression's node list
class DashExprParser
{
public:
    DashExprParser(DashExpression &target, const QString &text) : out(target), s(text) {}

    bool run(QString *error)
    {
        int node = expression();
        skipSpace();
        if (failed.isEmpty() && pos < s.size()) fail(QObject::tr("Unexpected \"%1\"").arg(s.mid(pos, 12)));
        if (!failed.isEmpty())
        {
            if (error) *error = failed;
            return false;
        }
        out.root = node;
        return true;
    }

private:
    using Op = DashExpression::Op;

    void fail(const QString &message)
    {
        if (failed.isEmpty()) failed = message;
    }
    bool ok() const { return failed.isEmpty(); }

    void skipSpace()
    {
        while (pos < s.size() && s[pos].isSpace()) pos++;
    }
    //the next token is this operator (and not the start of a longer one); takes it if so
    bool take(const char *op)
    {
        skipSpace();
        const QLatin1String token(op);
        if (!s.mid(pos).startsWith(token)) return false;
        const int after = pos + token.size();
        if (token.size() == 1 && after < s.size())
        {
            //"<" isn't "<=" or "<<", "&" isn't "&&", "|" isn't "||", "=" alone isn't an operator
            const QChar c = token[0], n = s[after];
            if ((c == '<' && (n == '=' || n == '<')) || (c == '>' && (n == '=' || n == '>')) ||
                (c == '&' && n == '&') || (c == '|' && n == '|') || (c == '!' && n == '='))
                return false;
        }
        pos = after;
        return true;
    }

    int add(Op op, QVector<int> args = {}, double number = 0.0, int index = 0)
    {
        DashExpression::Node n;
        n.op = op;
        n.args = std::move(args);
        n.number = number;
        n.index = index;
        out.nodes.append(n);
        return out.nodes.size() - 1;
    }

    int expression()
    {
        if (++depth > 200)
        {
            fail(QObject::tr("The formula is nested too deeply"));
            depth--;
            return -1;
        }
        int node = ternary();
        depth--;
        return node;
    }

    int ternary()
    {
        int cond = binary(0);
        if (!ok() || !take("?")) return cond;
        int a = expression();
        if (!ok()) return -1;
        if (!take(":"))
        {
            fail(QObject::tr("Missing \":\" after \"?\""));
            return -1;
        }
        int b = expression();
        return add(Op::Ternary, {cond, a, b});
    }

    //binary operators by precedence level, loosest first
    int binary(int level)
    {
        struct Level { const char *tokens[4]; Op ops[4]; };
        static const Level levels[] = {
            {{"||"}, {Op::Or}},
            {{"&&"}, {Op::And}},
            {{"|"}, {Op::BitOr}},
            {{"&"}, {Op::BitAnd}},
            {{"==", "!="}, {Op::Equal, Op::NotEqual}},
            {{"<=", ">=", "<", ">"}, {Op::LessEq, Op::GreaterEq, Op::Less, Op::Greater}},
            {{"<<", ">>"}, {Op::ShiftLeft, Op::ShiftRight}},
            {{"+", "-"}, {Op::Add, Op::Sub}},
            {{"*", "/", "%"}, {Op::Mul, Op::Div, Op::Mod}},
        };
        constexpr int count = int(sizeof(levels) / sizeof(levels[0]));
        if (level >= count) return unary();

        int left = binary(level + 1);
        while (ok())
        {
            bool matched = false;
            for (int i = 0; i < 4 && levels[level].tokens[i]; i++)
            {
                if (!take(levels[level].tokens[i])) continue;
                int right = binary(level + 1);
                left = add(levels[level].ops[i], {left, right});
                matched = true;
                break;
            }
            if (!matched) break;
        }
        return left;
    }

    int unary()
    {
        if (++depth > 200)
        {
            fail(QObject::tr("The formula is nested too deeply"));
            depth--;
            return -1;
        }
        int node;
        if (take("-")) node = add(Op::Neg, {unary()});
        else if (take("+")) node = unary();
        else if (take("!")) node = add(Op::Not, {unary()});
        else node = power();
        depth--;
        return node;
    }

    int power()
    {
        int base = primary();
        if (ok() && take("^")) return add(Op::Pow, {base, unary()}); //right to left: 2^3^2 = 2^9
        return base;
    }

    int variable(const QString &name)
    {
        int index = out.vars.indexOf(name);
        if (index < 0)
        {
            out.vars.append(name);
            index = out.vars.size() - 1;
        }
        return add(Op::Variable, {}, 0.0, index);
    }

    int primary()
    {
        skipSpace();
        if (pos >= s.size())
        {
            fail(s.trimmed().isEmpty() ? QObject::tr("The formula is empty") : QObject::tr("The formula ends too soon"));
            return -1;
        }
        const QChar c = s[pos];

        if (c == '(')
        {
            pos++;
            int inner = expression();
            if (ok() && !take(")")) fail(QObject::tr("Missing \")\""));
            return inner;
        }

        if (c == '[')
        {
            int end = s.indexOf(']', pos + 1);
            if (end < 0)
            {
                fail(QObject::tr("Missing \"]\""));
                return -1;
            }
            QString name = s.mid(pos + 1, end - pos - 1).trimmed();
            pos = end + 1;
            if (name.isEmpty())
            {
                fail(QObject::tr("Empty signal name in [ ]"));
                return -1;
            }
            return variable(name);
        }

        if (c.isDigit() || (c == '.' && pos + 1 < s.size() && s[pos + 1].isDigit()))
        {
            if (c == '0' && pos + 1 < s.size() && (s[pos + 1] == 'x' || s[pos + 1] == 'X'))
            {
                int start = pos + 2, end = start;
                while (end < s.size() && QString("0123456789abcdefABCDEF").contains(s[end])) end++;
                bool good = false;
                qulonglong v = s.mid(start, end - start).toULongLong(&good, 16);
                if (!good)
                {
                    fail(QObject::tr("Bad hex number"));
                    return -1;
                }
                pos = end;
                return add(Op::Number, {}, double(v));
            }
            int end = pos;
            while (end < s.size() && (s[end].isDigit() || s[end] == '.')) end++;
            if (end < s.size() && (s[end] == 'e' || s[end] == 'E'))
            {
                int exp = end + 1;
                if (exp < s.size() && (s[exp] == '+' || s[exp] == '-')) exp++;
                if (exp < s.size() && s[exp].isDigit())
                {
                    end = exp;
                    while (end < s.size() && s[end].isDigit()) end++;
                }
            }
            bool good = false;
            double v = s.mid(pos, end - pos).toDouble(&good);
            if (!good)
            {
                fail(QObject::tr("Bad number \"%1\"").arg(s.mid(pos, end - pos)));
                return -1;
            }
            pos = end;
            return add(Op::Number, {}, v);
        }

        if (isNameStart(c))
        {
            int end = pos;
            for (;;)
            {
                while (end < s.size() && isNameChar(s[end])) end++;
                //Message.Signal: a dot followed by another name
                if (end + 1 < s.size() && s[end] == '.' && isNameStart(s[end + 1])) end++;
                else break;
            }
            QString name = s.mid(pos, end - pos);
            pos = end;
            skipSpace();
            if (pos < s.size() && s[pos] == '(')
            {
                const FuncInfo *f = findFunction(name);
                if (!f)
                {
                    fail(QObject::tr("Unknown function \"%1\"").arg(name));
                    return -1;
                }
                pos++;
                QVector<int> args;
                if (!take(")"))
                {
                    for (;;)
                    {
                        args.append(expression());
                        if (!ok()) return -1;
                        if (take(")")) break;
                        if (!take(","))
                        {
                            fail(QObject::tr("Missing \",\" or \")\" in %1()").arg(name));
                            return -1;
                        }
                    }
                }
                if (args.size() < f->minArgs || (f->maxArgs >= 0 && args.size() > f->maxArgs))
                {
                    fail(f->minArgs == f->maxArgs
                             ? QObject::tr("%1() takes %n value(s)", nullptr, f->minArgs).arg(name)
                             : QObject::tr("%1() takes at least %n value(s)", nullptr, f->minArgs).arg(name));
                    return -1;
                }
                return add(Op::Call, args, 0.0, int(f->id));
            }
            if (name == "pi") return add(Op::Number, {}, 3.14159265358979323846);
            if (name == "e") return add(Op::Number, {}, 2.71828182845904523536);
            return variable(name);
        }

        fail(QObject::tr("Unexpected \"%1\"").arg(c));
        return -1;
    }

    DashExpression &out;
    const QString &s;
    int pos = 0;
    int depth = 0;
    QString failed;
};

bool DashExpression::parse(const QString &text, QString *error)
{
    source = text;
    vars.clear();
    nodes.clear();
    root = -1;
    DashExprParser parser(*this, text);
    if (!parser.run(error))
    {
        vars.clear();
        nodes.clear();
        root = -1;
        return false;
    }
    return true;
}

double DashExpression::evaluate(const QVector<double> &values) const
{
    if (root < 0 || values.size() < vars.size()) return std::numeric_limits<double>::quiet_NaN();
    return eval(root, values);
}

double DashExpression::eval(int index, const QVector<double> &values) const
{
    const Node &n = nodes[index];
    auto arg = [&](int i) { return eval(n.args[i], values); };
    switch (n.op)
    {
    case Op::Number: return n.number;
    case Op::Variable: return values[n.index];
    case Op::Neg: return -arg(0);
    case Op::Not: return arg(0) == 0.0 ? 1.0 : 0.0;
    case Op::Add: return arg(0) + arg(1);
    case Op::Sub: return arg(0) - arg(1);
    case Op::Mul: return arg(0) * arg(1);
    case Op::Div: return arg(0) / arg(1);
    case Op::Mod: return std::fmod(arg(0), arg(1));
    case Op::Pow: return std::pow(arg(0), arg(1));
    case Op::Less: return arg(0) < arg(1) ? 1.0 : 0.0;
    case Op::LessEq: return arg(0) <= arg(1) ? 1.0 : 0.0;
    case Op::Greater: return arg(0) > arg(1) ? 1.0 : 0.0;
    case Op::GreaterEq: return arg(0) >= arg(1) ? 1.0 : 0.0;
    case Op::Equal: return arg(0) == arg(1) ? 1.0 : 0.0;
    case Op::NotEqual: return arg(0) != arg(1) ? 1.0 : 0.0;
    case Op::And: return (arg(0) != 0.0 && arg(1) != 0.0) ? 1.0 : 0.0;
    case Op::Or: return (arg(0) != 0.0 || arg(1) != 0.0) ? 1.0 : 0.0;
    case Op::BitAnd: return double(toInt(arg(0)) & toInt(arg(1)));
    case Op::BitOr: return double(toInt(arg(0)) | toInt(arg(1)));
    case Op::ShiftLeft: return double(quint64(toInt(arg(0))) << std::clamp<qint64>(toInt(arg(1)), 0, 63));
    case Op::ShiftRight: return double(toInt(arg(0)) >> std::clamp<qint64>(toInt(arg(1)), 0, 63));
    case Op::Ternary: return arg(0) != 0.0 ? arg(1) : arg(2);
    case Op::Call:
        switch (Func(n.index))
        {
        case FAbs: return std::fabs(arg(0));
        case FMin:
        case FMax:
        {
            double best = arg(0);
            for (int i = 1; i < n.args.size(); i++)
            {
                double v = arg(i);
                if (std::isnan(v) || std::isnan(best)) return std::numeric_limits<double>::quiet_NaN();
                best = Func(n.index) == FMin ? std::min(best, v) : std::max(best, v);
            }
            return best;
        }
        case FSqrt: return std::sqrt(arg(0));
        case FPow: return std::pow(arg(0), arg(1));
        case FRound: return std::round(arg(0));
        case FFloor: return std::floor(arg(0));
        case FCeil: return std::ceil(arg(0));
        case FClamp:
        {
            double v = arg(0), lo = arg(1), hi = arg(2);
            if (lo > hi) std::swap(lo, hi);
            return std::min(std::max(v, lo), hi);
        }
        case FLog: return std::log(arg(0));
        case FLog10: return std::log10(arg(0));
        case FExp: return std::exp(arg(0));
        case FSin: return std::sin(arg(0));
        case FCos: return std::cos(arg(0));
        case FTan: return std::tan(arg(0));
        case FAtan2: return std::atan2(arg(0), arg(1));
        case FSign: { double v = arg(0); return v > 0 ? 1.0 : (v < 0 ? -1.0 : 0.0); }
        case FIf: return arg(0) != 0.0 ? arg(1) : arg(2);
        }
    }
    return std::numeric_limits<double>::quiet_NaN();
}

QString DashExpression::quoteName(const QString &name)
{
    bool plain = !name.isEmpty() && name != "pi" && name != "e";
    bool segmentStart = true;
    for (int i = 0; plain && i < name.size(); i++)
    {
        const QChar c = name[i];
        if (segmentStart)
        {
            plain = isNameStart(c);
            segmentStart = false;
        }
        else if (c == '.') segmentStart = true;
        else plain = isNameChar(c);
    }
    if (segmentStart) plain = false; //ends with a dot
    return plain ? name : "[" + name + "]";
}
