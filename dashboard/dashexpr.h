#ifndef DASHEXPR_H
#define DASHEXPR_H

#include <QString>
#include <QStringList>
#include <QVector>

//A formula over signal values, such as "Pack_V * Pack_I / 1000" or "max(T1, T2, T3)". Parsed once, then
//evaluated for every new input value, so it's a small tree of numbers rather than a script: it can't loop, call
//out or hang the GUI.
//
//  numbers      12, 0.5, 1e3, 0x1F          constants   pi, e
//  signals      RPM, ENGINE.RPM, [Any name with spaces or symbols]
//  operators    + - * / % ^ (power), comparisons < <= > >= == !=, logic && || !, a ? b : c,
//               bitwise & | << >> on whole numbers
//  functions    abs min max sqrt pow round floor ceil clamp log log10 exp sin cos tan atan2 sign if
//
//Comparisons and logic give 1 or 0.
class DashExpression
{
public:
    bool parse(const QString &text, QString *error = nullptr);
    bool isValid() const { return !nodes.isEmpty(); }
    QString text() const { return source; }

    //the signal names it uses, in the order they first appear, without duplicates
    const QStringList &variables() const { return vars; }
    //values in the order of variables(); NaN when the result isn't a number (0/0, sqrt(-1))
    double evaluate(const QVector<double> &values) const;

    //a signal name as it has to be written in a formula: as it is when it can be, else in [brackets]
    static QString quoteName(const QString &name);

private:
    enum class Op : quint8
    {
        Number, Variable,
        Neg, Not,
        Add, Sub, Mul, Div, Mod, Pow,
        Less, LessEq, Greater, GreaterEq, Equal, NotEqual,
        And, Or, BitAnd, BitOr, ShiftLeft, ShiftRight,
        Ternary,
        Call
    };
    struct Node
    {
        Op op = Op::Number;
        double number = 0.0; //Number
        int index = 0;       //Variable: into vars; Call: function id
        QVector<int> args;   //child nodes
    };
    friend class DashExprParser;

    double eval(int node, const QVector<double> &values) const;

    QString source;
    QStringList vars;
    QVector<Node> nodes;
    int root = -1;
};

#endif // DASHEXPR_H
