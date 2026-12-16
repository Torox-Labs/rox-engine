// nya-engine (C) nyan.developer@gmail.com released under the MIT license (see LICENSE)

#pragma once

#include "RoxMath/RoxVector.h"
#include <vector>
#include <string>
#include <cstring>

namespace RoxFormats
{

    class RoxMathExprParser
    {
    public:
        using Function = void (*)(float* args, float* return_value);

        void setFunction(const char* name, int argsCount, int returnCount, Function f);
        void setConstant(const char* name, float value);

    public:
        bool parse(const char* expr);

    public:
        int getVarIdx(const char* name) const;
        int getVarsCount() const;
        const char* getVarName(int idx) const;
        bool setVar(const char* name, float value, bool allowUnfound = true);
        bool setVar(int idx, float value);
        const float* getVars() const;
        float* getVars();

    public:
        float calculate() const;
        RoxMath::Vector4 calculateVec4() const;

    public:
        RoxMathExprParser() : m_opsCount(0) {}
        RoxMathExprParser(const char* expr) : m_opsCount(0) { parse(expr); }

    private:
        int addVar(const char* name);
        template<typename T>
        float calculate(T& stack) const;

    private:
        std::vector<std::pair<std::string, float>> m_constants;
        std::vector<float> m_vars;
        std::vector<std::string> m_varNames;
        std::vector<int> m_ops;

        struct UserFunction
        {
            std::string name;
            char argsCount;
            char returnCount;
            Function f;
        };
        std::vector<UserFunction> m_functions;

        class RoxStackValidator
        {
        public:
            void clear() { m_buf.clear(); m_dummy = 0.0f; }
            void add(float) { m_buf.push_back(1); if (static_cast<int>(m_buf.size()) > m_size) m_size = static_cast<int>(m_buf.size()); }
            float& get() { if (m_buf.empty()) m_valid = false; return m_dummy; }
            RoxMath::Vector2 get2() { if (static_cast<int>(m_buf.size()) < 2) m_valid = false; return RoxMath::Vector2(); }
            RoxMath::Vector3 get3() { if (static_cast<int>(m_buf.size()) < 3) m_valid = false; return RoxMath::Vector3(); }
            RoxMath::Vector4 get4() { if (static_cast<int>(m_buf.size()) < 4) m_valid = false; return RoxMath::Vector4(); }
            void set2(const RoxMath::Vector2&) { if (static_cast<int>(m_buf.size()) < 2) m_valid = false; }
            void set3(const RoxMath::Vector3&) { if (static_cast<int>(m_buf.size()) < 3) m_valid = false; }
            void set4(const RoxMath::Vector4&) { if (static_cast<int>(m_buf.size()) < 4) m_valid = false; }
            template<int Count> void pop() { if (static_cast<int>(m_buf.size()) < Count) m_valid = false; else m_buf.resize(m_buf.size() - Count); }
            void pop() { if (m_buf.empty()) m_valid = false; else m_buf.pop_back(); }
            void call(const UserFunction& f);
            void invalidate() { m_valid = false; }

        public:
            void validateOp(size_t idx);

        public:
            void markScalar() { markN<1>(); }
            void markVec2() { markN<2>(); }
            void markVec3() { markN<3>(); }
            void markVec4() { markN<4>(); }

        public:
            bool isValid() const { return m_valid; }
            int getSize() const { return m_size; }

        public:
            RoxStackValidator(std::vector<int>& ops) : m_valid(true), m_ops(ops), m_size(0), m_dummy(0.0f) {}

        private:
            template<int Count> void markN()
            {
                if (static_cast<int>(m_buf.size()) < Count) { m_valid = false; }
                else { for (int i = 0; i < Count; ++i) m_buf[m_buf.size() - i - 1] = Count; }
            }

        private:
            bool m_valid;
            std::vector<int> m_buf;
            std::vector<int>& m_ops;
            int m_size;
            float m_dummy;
        };

        class RoxStack
        {
        public:
            void clear() { m_pos = 0; }
            void add(const float& f) { if (m_pos + 1 < static_cast<int>(m_buf.size())) m_buf[++m_pos] = f; }
            float& get() { return (m_pos >= 0 && m_pos < static_cast<int>(m_buf.size())) ? m_buf[m_pos] : m_buf[0]; }
            RoxMath::Vector2 get2() const
            {
                const int start = m_pos - 1;
                return hasSlice(start, 2) ? RoxMath::Vector2(m_buf[static_cast<size_t>(start)], m_buf[static_cast<size_t>(start + 1)]) : RoxMath::Vector2();
            }
            RoxMath::Vector3 get3() const
            {
                const int start = m_pos - 2;
                return hasSlice(start, 3) ? RoxMath::Vector3(m_buf[static_cast<size_t>(start)], m_buf[static_cast<size_t>(start + 1)], m_buf[static_cast<size_t>(start + 2)]) : RoxMath::Vector3();
            }
            RoxMath::Vector4 get4() const
            {
                const int start = m_pos - 3;
                return hasSlice(start, 4) ? RoxMath::Vector4(m_buf[static_cast<size_t>(start)], m_buf[static_cast<size_t>(start + 1)], m_buf[static_cast<size_t>(start + 2)], m_buf[static_cast<size_t>(start + 3)]) : RoxMath::Vector4();
            }
            void set2(const RoxMath::Vector2& v)
            {
                const int start = m_pos - 1;
                if (hasSlice(start, 2))
                {
                    m_buf[static_cast<size_t>(start)] = v.x;
                    m_buf[static_cast<size_t>(start + 1)] = v.y;
                }
            }
            void set3(const RoxMath::Vector3& v)
            {
                const int start = m_pos - 2;
                if (hasSlice(start, 3))
                {
                    m_buf[static_cast<size_t>(start)] = v.x;
                    m_buf[static_cast<size_t>(start + 1)] = v.y;
                    m_buf[static_cast<size_t>(start + 2)] = v.z;
                }
            }
            void set4(const RoxMath::Vector4& v)
            {
                const int start = m_pos - 3;
                if (hasSlice(start, 4))
                {
                    m_buf[static_cast<size_t>(start)] = v.x;
                    m_buf[static_cast<size_t>(start + 1)] = v.y;
                    m_buf[static_cast<size_t>(start + 2)] = v.z;
                    m_buf[static_cast<size_t>(start + 3)] = v.w;
                }
            }

            template<int Count> void pop() { m_pos = (m_pos >= Count) ? (m_pos - Count) : 0; }
            void pop() { if (m_pos > 0) --m_pos; }
            void call(const UserFunction& f);
            bool empty() const { return m_pos <= 0; }
            void invalidate() {}

        public:
            // m_buf[0] is reserved for constant state
            void setSize(int size) { if (size < 0) size = 0; m_buf.assign(static_cast<size_t>(size) + 1, 0.0f); m_pos = 0; }
            void setConstant(float value) { m_buf.assign(1, value); m_pos = 0; }

        public:
            RoxStack() { setConstant(0.0f); }

        public:
            void validateOp(size_t) {}

        public:
            void markScalar() {}
            void markVec2() {}
            void markVec3() {}
            void markVec4() {}

        private:
            bool hasSlice(int start, int count) const
            {
                return start >= 0 && start + count <= static_cast<int>(m_buf.size());
            }

        private:
            std::vector<float> m_buf;
            int m_pos;
        };

        mutable RoxStack m_stack;
        int m_opsCount;
    };

} // namespace RoxFormats
