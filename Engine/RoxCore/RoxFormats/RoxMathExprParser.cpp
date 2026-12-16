// nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#include "RoxMathExprParser.h"
#include "RoxMath/RoxScalar.h"
#include "RoxMath/RoxConstants.h"

#include <sstream>
#include <stack>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>

namespace RoxFormats
{

    static_assert(sizeof(int) == sizeof(float), "int and float must have identical size");

    inline int floatToIntBits(float value)
    {
        int bits = 0;
        std::memcpy(&bits, &value, sizeof(int));
        return bits;
    }

    inline float intBitsToFloat(int bits)
    {
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(float));
        return value;
    }

    inline float safeDiv(float num, float den)
    {
        return (den != 0.0f) ? (num / den) : 0.0f;
    }

    enum OpType
    {
        OP_SUB,
        OP_SUB_SCALAR,
        OP_SUB_VEC2,
        OP_SUB_VEC3,
        OP_SUB_VEC4,

        OP_ADD,
        OP_ADD_SCALAR,
        OP_ADD_VEC2,
        OP_ADD_VEC3,
        OP_ADD_VEC4,

        OP_MUL,
        OP_MUL_SCALAR,
        OP_MUL_VEC2_SCALAR,
        OP_MUL_VEC3_SCALAR,
        OP_MUL_VEC4_SCALAR,

        OP_DIV,
        OP_DIV_SCALAR,
        OP_DIV_VEC2_SCALAR,
        OP_DIV_VEC3_SCALAR,
        OP_DIV_VEC4_SCALAR,
        OP_DIV_VEC2,
        OP_DIV_VEC3,
        OP_DIV_VEC4,

        OP_NEG,
        OP_NEG_SCALAR,
        OP_NEG_VEC2,
        OP_NEG_VEC3,
        OP_NEG_VEC4,

        OP_POW,
        OP_LESS,
        OP_MORE,
        OP_LESS_EQ,
        OP_MORE_EQ,
        OP_FUNC,
        OP_USER_FUNC
    };

    enum ReadType
    {
        READ_CONST = 100,
        READ_VAR
    };

    enum Brace
    {
        BRACE_LEFT = 200,
        BRACE_RIGHT
    };

    enum FuncType
    {
        FUNC_SIN = 100,
        FUNC_COS,
        FUNC_TAN,
        FUNC_ATAN2,
        FUNC_SQRT,
        FUNC_ABS,
        FUNC_RAND,
        FUNC_RAND2,
        FUNC_MIN,
        FUNC_MAX,
        FUNC_FLOOR,
        FUNC_CEIL,
        FUNC_FRACT,
        FUNC_MOD,
        FUNC_CLAMP,
        FUNC_LERP,

        FUNC_LEN,
        FUNC_LEN2,
        FUNC_LEN3,
        FUNC_LEN4,

        FUNC_NORM,
        FUNC_NORM2,
        FUNC_NORM3,
        FUNC_NORM4,

        FUNC_VEC2,
        FUNC_VEC3,
        FUNC_VEC4
    };

    struct OpStruct
    {
        int op;
        int arg;

        inline void copy(std::vector<int>& to) const
        {
            to.push_back(op);
            if (isRead() || isFunction())
                to.push_back(arg);
        }

        int precedence() const
        {
            switch (op)
            {
            case OP_LESS:
            case OP_MORE:
            case OP_LESS_EQ:
            case OP_MORE_EQ: return 1;
            case OP_SUB:
            case OP_ADD: return 2;
            case OP_MUL:
            case OP_DIV: return 3;
            case OP_POW: return 4;
            case OP_NEG: return 5;
            case OP_FUNC:
            case OP_USER_FUNC: return 6;
            default: break;
            }

            return 0;
        }

        bool isRead() const { return op == READ_CONST || op == READ_VAR; }
        bool isFunction() const { return op == OP_FUNC || op == OP_USER_FUNC; }

        OpStruct(OpType ot) : op(static_cast<int>(ot)), arg(0) {}
        OpStruct(Brace bType) : op(static_cast<int>(bType)), arg(0) {}
        OpStruct(ReadType rType) : op(static_cast<int>(rType)), arg(0) {}
    };

    inline bool infixToRpn(const std::vector<OpStruct>& from, std::vector<int>& to)
    {
        std::stack<OpStruct> stc;
        for (size_t i = 0; i < from.size(); i++)
        {
            const OpStruct& os = from[i];

            if (os.op == BRACE_LEFT)
            {
                stc.push(os);
                continue;
            }

            if (os.op == BRACE_RIGHT)
            {
                if (stc.empty())
                    return false;

                while (stc.top().op != BRACE_LEFT)
                {
                    stc.top().copy(to);
                    stc.pop();

                    if (stc.empty())
                        return false;
                }
                stc.pop();
                continue;
            }

            const int prec = os.precedence();
            if (!prec)
            {
                os.copy(to);
                continue;
            }

            const bool rightAssoc = (os.op == OP_POW || os.op == OP_NEG);
            while (!stc.empty() && stc.top().op != BRACE_LEFT)
            {
                const int topPrec = stc.top().precedence();
                if (topPrec > prec || (topPrec == prec && !rightAssoc))
                {
                    stc.top().copy(to);
                    stc.pop();
                }
                else
                {
                    break;
                }
            }
            stc.push(os);
        }

        while (!stc.empty())
        {
            if (stc.top().op == BRACE_LEFT)
                return false;
            stc.top().copy(to);
            stc.pop();
        }

        return true;
    }

    inline size_t checkFuncVarConst(const char* name, bool& isFunc, bool& isVar, bool& isConst)
    {
        isFunc = isVar = isConst = false;
        if (!name)
            return 0;

        size_t i = 0;

        if (std::isdigit(static_cast<unsigned char>(*name)))
        {
            isConst = true;
            while (*name)
            {
                if (!std::isdigit(static_cast<unsigned char>(*name)) && *name != '.')
                    return i;
                ++name, ++i;
            }
            return i;
        }

        if (!std::isalpha(static_cast<unsigned char>(*name)) && !strchr("_.", *name))
            return 0;

        while (*name)
        {
            if (*name == '(')
            {
                isFunc = true;
                return i;
            }

            if (!std::isalpha(static_cast<unsigned char>(*name)) && !strchr("_.", *name) &&
                !std::isdigit(static_cast<unsigned char>(*name)))
            {
                isVar = true;
                return i;
            }

            ++name, ++i;
        }

        isVar = true;
        return i;
    }

    bool RoxMathExprParser::parse(const char* expr)
    {
        setConstant("pi", RoxMath::Constants::pi);

        m_ops.clear();
        m_opsCount = 0;
        m_stack.setConstant(0.0f);
        if (!expr)
            return false;

        struct InitRand { InitRand() { srand(static_cast<unsigned int>(time(nullptr))); rand(); } } static once;

        std::vector<OpStruct> ops;
        for (const char* c = expr; *c; ++c)
        {
            if (static_cast<unsigned char>(*c) <= static_cast<unsigned char>(' '))
                continue;

            switch (*c)
            {
            case '+': ops.emplace_back(OP_ADD); continue;
            case '-': ops.emplace_back(OP_SUB); continue;
            case '*': ops.emplace_back(OP_MUL); continue;
            case '/': ops.emplace_back(OP_DIV); continue;
            case '^': ops.emplace_back(OP_POW); continue;

            case '<':
                if (*(c + 1) == '=')
                {
                    ops.emplace_back(OP_LESS_EQ);
                    ++c;
                }
                else
                {
                    ops.emplace_back(OP_LESS);
                }
                continue;

            case '>':
                if (*(c + 1) == '=')
                {
                    ops.emplace_back(OP_MORE_EQ);
                    ++c;
                }
                else
                {
                    ops.emplace_back(OP_MORE);
                }
                continue;

            case '(':
                ops.emplace_back(BRACE_LEFT);
                ops.emplace_back(BRACE_LEFT); // ToDo: duplicate for function calls only
                continue;

            case ')':
                ops.emplace_back(BRACE_RIGHT);
                ops.emplace_back(BRACE_RIGHT); // ToDo
                continue;

            case ',':
                ops.emplace_back(BRACE_RIGHT);
                ops.emplace_back(BRACE_LEFT);
                continue;
            }

            bool isFunc, isVar, isConst;
            const size_t s = checkFuncVarConst(c, isFunc, isVar, isConst);

            if (isFunc)
            {
                OpStruct os(OP_FUNC);
                const std::string name(c, s);
                if (name == "sin") os.arg = FUNC_SIN;
                else if (name == "cos") os.arg = FUNC_COS;
                else if (name == "tan") os.arg = FUNC_TAN;
                else if (name == "atan2") os.arg = FUNC_ATAN2;
                else if (name == "sqrt") os.arg = FUNC_SQRT;
                else if (name == "abs") os.arg = FUNC_ABS;
                else if (name == "rand") os.arg = FUNC_RAND;
                else if (name == "rand2") os.arg = FUNC_RAND2;
                else if (name == "min") os.arg = FUNC_MIN;
                else if (name == "max") os.arg = FUNC_MAX;
                else if (name == "floor") os.arg = FUNC_FLOOR;
                else if (name == "ceil") os.arg = FUNC_CEIL;
                else if (name == "fract") os.arg = FUNC_FRACT;
                else if (name == "mod") os.arg = FUNC_MOD;
                else if (name == "clamp") os.arg = FUNC_CLAMP;
                else if (name == "lerp") os.arg = FUNC_LERP;
                else if (name == "length") os.arg = FUNC_LEN;
                else if (name == "length2") os.arg = FUNC_LEN2;
                else if (name == "length3") os.arg = FUNC_LEN3;
                else if (name == "length4") os.arg = FUNC_LEN4;
                else if (name == "normalize") os.arg = FUNC_NORM;
                else if (name == "normalize2") os.arg = FUNC_NORM2;
                else if (name == "normalize3") os.arg = FUNC_NORM3;
                else if (name == "normalize4") os.arg = FUNC_NORM4;
                else if (name == "vec2") os.arg = FUNC_VEC2;
                else if (name == "vec3") os.arg = FUNC_VEC3;
                else if (name == "vec4") os.arg = FUNC_VEC4;
                else
                {
                    os.op = OP_USER_FUNC;
                    os.arg = -1;
                    for (int i = 0; i < static_cast<int>(m_functions.size()); ++i)
                    {
                        if (m_functions[i].name == name)
                            os.arg = i;
                    }

                    if (os.arg < 0)
                        return false;
                }

                ops.emplace_back(os);
                c += s - 1;
                continue;
            }

            if (isVar)
            {
                const std::string str(c, s);
                c += s - 1;

                bool isConstant = false;
                for (int i = 0; i < static_cast<int>(m_constants.size()); ++i)
                {
                    if (str != m_constants[i].first)
                        continue;

                    OpStruct os(READ_CONST);
                    os.arg = floatToIntBits(m_constants[i].second);
                    ops.emplace_back(os);
                    isConstant = true;
                    break;
                }

                if (!isConstant)
                {
                    OpStruct os(READ_VAR);
                    os.arg = addVar(str.c_str());
                    ops.emplace_back(os);
                }

                continue;
            }

            if (isConst)
            {
                const std::string str(c, s);
                c += s - 1;
                OpStruct os(READ_CONST);
                float val = 0.0f;
                std::istringstream iss(str);
                if (!(iss >> val))
                    val = 0.0f;
                os.arg = floatToIntBits(val);
                ops.emplace_back(os);
                continue;
            }

            return false;
        }

        // ToDo: Handle function calls and brace duplications appropriately
        for (size_t i = 0; i < ops.size(); ++i)
        {
            if (!ops[i].isFunction())
            {
                if (ops[i].op == OP_SUB && i + 1 < ops.size() &&
                    (ops[i + 1].isRead() || ops[i + 1].op == BRACE_LEFT || ops[i + 1].isFunction()))
                {
                    if (i && (ops[i - 1].isRead() || ops[i - 1].op == BRACE_RIGHT))
                        continue;

                    ops[i].op = OP_NEG;
                }
                continue;
            }

            ops.insert(ops.begin() + i, OpStruct(BRACE_LEFT));
            for (size_t j = ++i, needBrace = 0; j < ops.size(); ++j)
            {
                if (ops[j].op == BRACE_LEFT)
                {
                    ++needBrace;
                    continue;
                }

                if (ops[j].op == BRACE_RIGHT && !(--needBrace))
                {
                    ops.insert(ops.begin() + j, OpStruct(BRACE_RIGHT));
                    break;
                }
            }
        }

        if (!infixToRpn(ops, m_ops))
        {
            m_ops.clear();
            return false;
        }

        // ToDo: Precalculate constant values

        if (m_ops.size() == 2 && m_ops[0] == READ_CONST)
        {
            m_stack.setConstant(intBitsToFloat(m_ops[1]));
            m_ops.clear();
            return true;
        }

        m_opsCount = static_cast<int>(m_ops.size());

        RoxStackValidator v(m_ops);
        calculate(v);
        if (!v.isValid())
        {
            m_ops.clear();
            m_opsCount = 0;
            return false;
        }

        m_stack.setSize(v.getSize());
        return true;
    }

    int RoxMathExprParser::addVar(const char* name)
    {
        int idx = getVarIdx(name);
        if (idx >= 0)
            return idx;

        if (!name)
            return -1;

        idx = static_cast<int>(m_vars.size());
        m_vars.resize(idx + 1);
        m_varNames.resize(m_vars.size());
        m_varNames.back() = name;
        m_vars.back() = 0.0f;
        return idx;
    }

    template<typename T>
    float RoxMathExprParser::calculate(T& stack) const
    {
        float a = 0.0f, a2 = 0.0f;
        RoxMath::Vector2 v2;
        RoxMath::Vector3 v3;
        RoxMath::Vector4 v4;
        stack.clear();
        const size_t opsSize = m_ops.size();
        for (size_t i = 0; i < opsSize; ++i)
        {
            switch (m_ops[i])
            {
            case READ_CONST:
                if (i + 1 >= opsSize) { stack.invalidate(); return 0.0f; }
                stack.add(intBitsToFloat(m_ops[++i]));
                break;
            case READ_VAR:
            {
                if (i + 1 >= opsSize) { stack.invalidate(); return 0.0f; }
                const int varIdx = m_ops[++i];
                if (varIdx < 0 || varIdx >= static_cast<int>(m_vars.size())) { stack.invalidate(); return 0.0f; }
                stack.add(m_vars[static_cast<size_t>(varIdx)]);
                break;
            }

            case OP_SUB_SCALAR:
                a = stack.get();
                stack.pop();
                stack.get() -= a;
                break;
            case OP_SUB_VEC2:
                v2 = stack.get2();
                stack.template pop<2>();
                stack.set2(stack.get2() - v2);
                break;
            case OP_SUB_VEC3:
                v3 = stack.get3();
                stack.template pop<3>();
                stack.set3(stack.get3() - v3);
                break;
            case OP_SUB_VEC4:
                v4 = stack.get4();
                stack.template pop<4>();
                stack.set4(stack.get4() - v4);
                break;

            case OP_ADD_SCALAR:
                a = stack.get();
                stack.pop();
                stack.get() += a;
                break;
            case OP_ADD_VEC2:
                v2 = stack.get2();
                stack.template pop<2>();
                stack.set2(stack.get2() + v2);
                break;
            case OP_ADD_VEC3:
                v3 = stack.get3();
                stack.template pop<3>();
                stack.set3(stack.get3() + v3);
                break;
            case OP_ADD_VEC4:
                v4 = stack.get4();
                stack.template pop<4>();
                stack.set4(stack.get4() + v4);
                break;

            case OP_MUL_SCALAR:
                a = stack.get();
                stack.pop();
                stack.get() *= a;
                break;
            case OP_MUL_VEC2_SCALAR:
                a = stack.get();
                stack.pop();
                stack.set2(stack.get2() * a);
                break;
            case OP_MUL_VEC3_SCALAR:
                a = stack.get();
                stack.pop();
                stack.set3(stack.get3() * a);
                break;
            case OP_MUL_VEC4_SCALAR:
                a = stack.get();
                stack.pop();
                stack.set4(stack.get4() * a);
                break;

            case OP_DIV_SCALAR:
                a = stack.get();
                stack.pop();
                stack.get() = safeDiv(stack.get(), a);
                break;
            case OP_DIV_VEC2_SCALAR:
                a = stack.get();
                stack.pop();
                v2 = (a != 0.0f) ? (stack.get2() / a) : RoxMath::Vector2();
                stack.set2(v2);
                break;
            case OP_DIV_VEC3_SCALAR:
                a = stack.get();
                stack.pop();
                v3 = (a != 0.0f) ? (stack.get3() / a) : RoxMath::Vector3();
                stack.set3(v3);
                break;
            case OP_DIV_VEC4_SCALAR:
                a = stack.get();
                stack.pop();
                v4 = (a != 0.0f) ? (stack.get4() / a) : RoxMath::Vector4();
                stack.set4(v4);
                break;
            case OP_DIV_VEC2:
            {
                v2 = stack.get2();
                stack.template pop<2>();
                RoxMath::Vector2 lhs = stack.get2();
                lhs.x = safeDiv(lhs.x, v2.x);
                lhs.y = safeDiv(lhs.y, v2.y);
                stack.set2(lhs);
                break;
            }
            case OP_DIV_VEC3:
            {
                v3 = stack.get3();
                stack.template pop<3>();
                RoxMath::Vector3 lhs = stack.get3();
                lhs.x = safeDiv(lhs.x, v3.x);
                lhs.y = safeDiv(lhs.y, v3.y);
                lhs.z = safeDiv(lhs.z, v3.z);
                stack.set3(lhs);
                break;
            }
            case OP_DIV_VEC4:
            {
                v4 = stack.get4();
                stack.template pop<4>();
                RoxMath::Vector4 lhs = stack.get4();
                lhs.x = safeDiv(lhs.x, v4.x);
                lhs.y = safeDiv(lhs.y, v4.y);
                lhs.z = safeDiv(lhs.z, v4.z);
                lhs.w = safeDiv(lhs.w, v4.w);
                stack.set4(lhs);
                break;
            }

            case OP_NEG_SCALAR:
                stack.get() = -stack.get();
                break;
            case OP_NEG_VEC2:
                stack.set2(-stack.get2());
                break;
            case OP_NEG_VEC3:
                stack.set3(-stack.get3());
                break;
            case OP_NEG_VEC4:
                stack.set4(-stack.get4());
                break;

            case OP_LESS:
                a = stack.get();
                stack.pop();
                stack.get() = static_cast<float>(stack.get() < a);
                break;
            case OP_MORE:
                a = stack.get();
                stack.pop();
                stack.get() = static_cast<float>(stack.get() > a);
                break;
            case OP_LESS_EQ:
                a = stack.get();
                stack.pop();
                stack.get() = static_cast<float>(stack.get() <= a);
                break;
            case OP_MORE_EQ:
                a = stack.get();
                stack.pop();
                stack.get() = static_cast<float>(stack.get() >= a);
                break;
            case OP_POW:
                a = stack.get();
                stack.pop();
                stack.get() = powf(stack.get(), a);
                break;

            case OP_FUNC:
                if (i + 1 >= opsSize) { stack.invalidate(); return 0.0f; }
                switch (static_cast<FuncType>(m_ops[++i]))
                {
                case FUNC_RAND:
                    stack.add(static_cast<float>(rand()) / (RAND_MAX + 1.0f));
                    break;
                case FUNC_SIN:
                    stack.get() = sinf(stack.get());
                    break;
                case FUNC_COS:
                    stack.get() = cosf(stack.get());
                    break;
                case FUNC_TAN:
                    stack.get() = tanf(stack.get());
                    break;
                case FUNC_ATAN2:
                    a = stack.get();
                    stack.pop();
                    stack.get() = atan2f(stack.get(), a);
                    break;
                case FUNC_SQRT:
                    a = stack.get();
                    stack.get() = (a >= 0.0f) ? sqrtf(a) : 0.0f;
                    break;
                case FUNC_ABS:
                    stack.get() = fabsf(stack.get());
                    break;
                case FUNC_FLOOR:
                    stack.get() = floorf(stack.get());
                    break;
                case FUNC_CEIL:
                    stack.get() = ceilf(stack.get());
                    break;
                case FUNC_FRACT:
                    stack.get() = modff(stack.get(), &a);
                    break;
                case FUNC_MIN:
                    a = stack.get();
                    stack.pop();
                    stack.get() = RoxMath::min(stack.get(), a);
                    break;
                case FUNC_MAX:
                    a = stack.get();
                    stack.pop();
                    stack.get() = RoxMath::max(stack.get(), a);
                    break;
                case FUNC_MOD:
                    a = stack.get();
                    stack.pop();
                    stack.get() = (a != 0.0f) ? fmodf(stack.get(), a) : 0.0f;
                    break;

                case FUNC_RAND2:
                    a = stack.get();
                    stack.pop();
                    stack.get() += static_cast<float>(rand()) / (RAND_MAX + 1.0f) * (a - stack.get());
                    break;

                case FUNC_CLAMP:
                    a2 = stack.get();
                    stack.pop();
                    a = stack.get();
                    stack.pop();
                    stack.get() = RoxMath::clamp(stack.get(), a, a2);
                    break;

                case FUNC_LERP:
                    a2 = stack.get();
                    stack.pop();
                    a = stack.get();
                    stack.pop();
                    stack.get() = RoxMath::lerp(stack.get(), a, a2);
                    break;

                case FUNC_LEN2:
                    a = stack.get2().length();
                    stack.pop();
                    stack.get() = a;
                    stack.markScalar();
                    break;
                case FUNC_LEN3:
                    a = stack.get3().length();
                    stack.template pop<2>();
                    stack.get() = a;
                    stack.markScalar();
                    break;
                case FUNC_LEN4:
                    a = stack.get4().length();
                    stack.template pop<3>();
                    stack.get() = a;
                    stack.markScalar();
                    break;

                case FUNC_NORM2:
                    v2 = stack.get2();
                    v2.normalize();
                    stack.set2(v2);
                    stack.markVec2();
                    break;
                case FUNC_NORM3:
                    v3 = stack.get3();
                    v3.normalize();
                    stack.set3(v3);
                    stack.markVec3();
                    break;
                case FUNC_NORM4:
                    v4 = stack.get4();
                    v4.normalize();
                    stack.set4(v4);
                    stack.markVec4();
                    break;

                case FUNC_VEC2:
                    stack.markVec2();
                    break;
                case FUNC_VEC3:
                    stack.markVec3();
                    break;
                case FUNC_VEC4:
                    stack.markVec4();
                    break;

                case FUNC_LEN:
                case FUNC_NORM:
                    stack.validateOp(i);
                    break;

                default:
                    stack.invalidate();
                    return 0.0f;
                }
                break;

            case OP_USER_FUNC:
            {
                if (i + 1 >= opsSize) { stack.invalidate(); return 0.0f; }
                const int fnIdx = m_ops[++i];
                if (fnIdx < 0 || fnIdx >= static_cast<int>(m_functions.size())) { stack.invalidate(); return 0.0f; }
                stack.call(m_functions[static_cast<size_t>(fnIdx)]);
                stack.markScalar();
                break;
            }

            case OP_SUB:
            case OP_ADD:
            case OP_MUL:
            case OP_DIV:
            case OP_NEG:
                stack.validateOp(i);
                break;

            default:
                stack.invalidate();
                return 0.0f;
            }
        }

        return stack.get();
    }

    void RoxMathExprParser::RoxStack::call(const UserFunction& f)
    {
        const int args = static_cast<int>(f.argsCount);
        const int rets = static_cast<int>(f.returnCount);
        if (args < 0 || rets < 1 || rets > 32 || !f.f)
            return;

        const int newBase = m_pos - args + 1;
        if (newBase < 1 || newBase + args > static_cast<int>(m_buf.size()) ||
            newBase + rets > static_cast<int>(m_buf.size()))
            return;

        float ret[32] = {};
        f.f(&m_buf[static_cast<size_t>(newBase)], ret);
        std::memcpy(&m_buf[static_cast<size_t>(newBase)], ret, static_cast<size_t>(rets) * sizeof(float));
        m_pos = newBase + rets - 1;
    }

    void RoxMathExprParser::RoxStackValidator::call(const UserFunction& f)
    {
        const int args = static_cast<int>(f.argsCount);
        const int rets = static_cast<int>(f.returnCount);
        if (args < 0 || rets < 1 || rets > 32 || args > static_cast<int>(m_buf.size()))
        {
            m_valid = false;
            return;
        }

        m_buf.resize(m_buf.size() - static_cast<size_t>(args) + static_cast<size_t>(rets), 1);
        if (static_cast<int>(m_buf.size()) > m_size)
            m_size = static_cast<int>(m_buf.size());
    }

    void RoxMathExprParser::RoxStackValidator::validateOp(size_t idx)
    {
        if (m_buf.empty())
        {
            m_valid = false;
            return;
        }

        int type2 = m_buf.back();
        if (type2 < 1 || type2 > 4 || type2 > static_cast<int>(m_buf.size()))
        {
            m_valid = false;
            return;
        }

        switch (m_ops[idx])
        {
        case FUNC_LEN:
            if (type2 < 2 || type2 > 4)
            {
                m_valid = false;
                return;
            }
            m_ops[idx] += (type2 - 1);
            m_buf.resize(m_buf.size() - static_cast<size_t>(type2 - 1));
            m_buf.back() = 1;
            return;
        case FUNC_NORM:
            if (type2 < 2 || type2 > 4)
            {
                m_valid = false;
                return;
            }
            m_ops[idx] += (type2 - 1);
            return;
        case OP_NEG:
            m_ops[idx] += type2;
            return;
        }

        m_buf.resize(m_buf.size() - static_cast<size_t>(type2));

        if (m_buf.empty())
        {
            m_valid = false;
            return;
        }

        int type1 = m_buf.back();

        if (type1 < 1 || type1 > 4 || type1 > static_cast<int>(m_buf.size()))
        {
            m_valid = false;
            return;
        }

        switch (m_ops[idx])
        {
        case OP_ADD:
        case OP_SUB:
            if (type1 == type2)
            {
                m_ops[idx] += type1;
                return;
            }
            break;

        case OP_MUL:
            if (type2 == 1)
            {
                m_ops[idx] += type1;
                return;
            }
            break;

        case OP_DIV:
            if (type2 == 1)
            {
                m_ops[idx] += type1;
                return;
            }
            if (type1 == type2 && type1 >= 2 && type1 <= 4)
            {
                m_ops[idx] = OP_DIV_VEC2 + (type1 - 2);
                return;
            }
            break;
        }

        m_valid = false;
    }

    float RoxMathExprParser::calculate() const { return calculate(m_stack); }

    RoxMath::Vector4 RoxMathExprParser::calculateVec4() const
    {
        RoxMath::Vector4 result;
        result.x = calculate(m_stack);
        m_stack.pop();
        if (m_stack.empty())
            return result;

        result.y = m_stack.get();
        m_stack.pop();
        if (m_stack.empty())
        {
            std::swap(result.x, result.y);
            return result;
        }

        result.z = m_stack.get();
        m_stack.pop();
        if (m_stack.empty())
        {
            std::swap(result.x, result.z);
            return result;
        }

        std::swap(result.y, result.z);
        result.w = result.x;
        result.x = m_stack.get();
        return result;
    }

    void RoxMathExprParser::setConstant(const char* name, float value)
    {
        if (!name)
            return;

        for (int i = 0; i < static_cast<int>(m_constants.size()); ++i)
        {
            if (m_constants[i].first == name)
            {
                m_constants[i].second = value;
                return;
            }
        }

        m_constants.emplace_back(std::make_pair(name, value));
    }

    int RoxMathExprParser::getVarIdx(const char* name) const
    {
        if (!name)
            return -1;

        for (int i = 0; i < getVarsCount(); ++i)
        {
            if (m_varNames[i] == name)
                return i;
        }

        return -1;
    }

    int RoxMathExprParser::getVarsCount() const { return static_cast<int>(m_vars.size()); }

    const char* RoxMathExprParser::getVarName(int idx) const
    {
        if (idx < 0 || idx >= getVarsCount())
            return nullptr;

        return m_varNames[idx].c_str();
    }

    bool RoxMathExprParser::setVar(const char* name, float value, bool allowUnfound)
    {
        const int idx = getVarIdx(name);
        if (idx >= 0)
        {
            m_vars[idx] = value;
            return true;
        }

        if (!allowUnfound || !name)
            return false;

        m_vars.emplace_back(value);
        m_varNames.emplace_back(name);
        return true;
    }

    bool RoxMathExprParser::setVar(int idx, float value)
    {
        if (idx < 0 || idx >= getVarsCount())
            return false;

        m_vars[idx] = value;
        return true;
    }

    const float* RoxMathExprParser::getVars() const { return m_vars.empty() ? nullptr : &m_vars[0]; }
    float* RoxMathExprParser::getVars() { return m_vars.empty() ? nullptr : &m_vars[0]; }

    void RoxMathExprParser::setFunction(const char* name, int argsCount, int returnCount, Function f)
    {
        if (!name || !f || argsCount < 0 || argsCount > 127 || returnCount < 1 || returnCount > 32)
            return;

        for (size_t i = 0; i < m_functions.size(); ++i)
        {
            if (m_functions[i].name == name)
            {
                m_functions[i].argsCount = static_cast<char>(argsCount);
                m_functions[i].returnCount = static_cast<char>(returnCount);
                m_functions[i].f = f;

                if (!m_ops.empty())
                {
                    RoxStackValidator v(m_ops);
                    calculate(v);
                    if (!v.isValid())
                    {
                        m_ops.clear();
                        m_opsCount = 0;
                        m_stack.setConstant(0.0f);
                    }
                    else
                    {
                        m_stack.setSize(v.getSize());
                    }
                }
                return;
            }
        }

        m_functions.emplace_back(UserFunction{ name, static_cast<char>(argsCount), static_cast<char>(returnCount), f });
    }

}
