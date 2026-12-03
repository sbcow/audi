// Copyright © 2018–2026 Dario Izzo (dario.izzo@gmail.com),
// Francesco Biscani (bluescarni@gmail.com),
// Sean Cowan (lambertarc@icloud.com)
//
// This file is part of the audi library.
//
// The audi library is free software: you can redistribute it and/or modify
// it under the terms of either:
//   - the GNU General Public License as published by the Free Software
//     Foundation, either version 3 of the License, or (at your option)
//     any later version, or
//   - the GNU Lesser General Public License as published by the Free
//     Software Foundation, either version 3 of the License, or (at your
//     option) any later version.
//
// The audi library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License and the GNU Lesser General Public License
// for more details.
//
// You should have received a copy of the GNU General Public License
// and the GNU Lesser General Public License along with the audi library.
// If not, see <https://www.gnu.org/licenses/>.

#ifndef AUDI_IO_HPP
#define AUDI_IO_HPP

#include <algorithm>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iomanip>
#include <limits>

#include <audi/exceptions.hpp>

#define AUDI_MAX_OUTPUT_LENGTH 5u


namespace audi
{

template <typename... Args>
inline void stream(std::ostream &, const Args &...);

namespace detail
{

template <typename T>
inline void stream_impl(std::ostream &os, const T &x)
{
    os << x;
}

inline void stream_impl(std::ostream &os, const bool &b)
{
    if (b) {
        os << "true";
    } else {
        os << "false";
    }
}

template <typename T>
inline void stream_impl(std::ostream &os, const std::vector<T> &v)
{
    auto len = v.size();
    if (len <= AUDI_MAX_OUTPUT_LENGTH) {
        os << '[';
        for (decltype(v.size()) i = 0u; i < v.size(); ++i) {
            stream(os, v[i]);
            if (i != v.size() - 1u) {
                os << ", ";
            }
        }
        os << ']';
    } else {
        os << '[';
        for (decltype(v.size()) i = 0u; i < AUDI_MAX_OUTPUT_LENGTH; ++i) {
            stream(os, v[i], ", ");
        }
        os << "... ]";
    }
}

template <typename T, typename U>
inline void stream_impl(std::ostream &os, const std::pair<T, U> &p)
{
    stream(os, '(', p.first, ',', p.second, ')');
}

template <typename T, typename U>
inline void stream_impl(std::ostream &os, const std::map<T, U> &m)
{
    unsigned counter = 0;
    stream(os, '{');
    for (auto it = m.begin(); it != m.end(); ++counter) {
        if (counter == AUDI_MAX_OUTPUT_LENGTH) {
            stream(os, "...");
            break;
        }
        stream(os, it->first, " : ", it->second);
        ++it;
        if (it != m.end()) {
            stream(os, ",  ");
        }
    }
    stream(os, '}');
}

template <typename T, typename... Args>
inline void stream_impl(std::ostream &os, const T &x, const Args &... args)
{
    stream_impl(os, x);
    stream_impl(os, args...);
}

// A small helper function that transforms x to string, using internally audi::stream.
template <typename T>
inline std::string to_string(const T &x)
{
    std::ostringstream oss;
    stream(oss, x);
    return oss.str();
}

// Gizmo to create simple ascii tables.
class table
{
    using s_size_t = std::string::size_type;

public:
    // Construct from table headers, and optional indentation to be used when printing
    // the table.
    table(std::vector<std::string> headers, std::string indent = "")
        : m_indent(std::move(indent)), m_headers(std::move(headers))
    {
        std::transform(m_headers.begin(), m_headers.end(), std::back_inserter(m_sizes),
                       [](const std::string &s) { return s.size(); });
    }
    // Add a row to the table. The input arguments are converted to string using to_string.
    // assembled in a row, and the row is then added to the table. The maximum column widths
    // are updated if elements in args require more width than currently allocated.
    template <typename... Args>
    void add_row(const Args &... args)
    {
        if (sizeof...(args) != m_headers.size()) {
            audi_throw(std::invalid_argument, "the table was constructed with " + to_string(m_headers.size())
                                                   + " columns, but a row with " + to_string(sizeof...(args))
                                                   + " columns is being added: the two values must be equal");
        }
        // Convert to a vector of strings, and add the row.
        m_rows.emplace_back(std::vector<std::string>{to_string(args)...});
        // Update the column widths as needed.
        std::transform(m_rows.back().begin(), m_rows.back().end(), m_sizes.begin(), m_sizes.begin(),
                       [](const std::string &str, const s_size_t &size) { return (std::max)(str.size(), size); });
    }
    // Print the table to stream.
    friend std::ostream &operator<<(std::ostream &os, const table &t)
    {
        // Small helper functor to print a single row.
        auto print_row = [&t, &os](const std::vector<std::string> &row) {
            std::transform(row.begin(), row.end(), t.m_sizes.begin(), std::ostream_iterator<std::string>(os),
                           [](const std::string &str, const s_size_t &size) {
                               return str + std::string(size - str.size() + 2u, ' ');
                           });
        };
        os << t.m_indent;
        print_row(t.m_headers);
        os << '\n' << t.m_indent;
        std::transform(t.m_sizes.begin(), t.m_sizes.end(), std::ostream_iterator<std::string>(os),
                       [](const s_size_t &size) { return std::string(size + 2u, '-'); });
        os << '\n';
        for (const auto &v : t.m_rows) {
            os << t.m_indent;
            print_row(v);
            os << '\n';
        }
        return os;
    }

private:
    std::string m_indent;
    std::vector<std::string> m_headers;
    std::vector<s_size_t> m_sizes;
    std::vector<std::vector<std::string>> m_rows;
};

} // end of namespace detail

/// The audi streaming function.
/**
 * This function will direct to the output stream \p os the input arguments \p args.
 *
 * @param os the target stream.
 * @param args the objects that will be directed to to \p os.
 */
template <typename... Args>
inline void stream(std::ostream &os, const Args &... args)
{
    detail::stream_impl(os, args...);
}

/// The audi print function.
/**
 * This function is equivalent to calling audi::stream with \p std::cout as first argument.
 *
 * @param args the objects that will be printed to screen.
 */
template <typename... Args>
inline void print(const Args &... args)
{
    stream(std::cout, args...);
}

// Writes the polynomial to `filename`:
// {"variables": ["x"], "order": 4, "terms": [{"coeff": 2.5, "exp": {}}, {"coeff": 0.75, "exp": {"x": 1}}, ...]}
template <typename T>
void save(const audi::gdual<T> &poly, const std::string &filename)
{
    std::ofstream f(filename);
    if (!f) throw std::runtime_error("cannot open file for writing: " + filename);
    f << std::setprecision(std::numeric_limits<double>::max_digits10);

    auto vars = poly.get_symbol_set();
    std::sort(vars.begin(), vars.end());

    f << "{\n  \"variables\": [";
    for (std::size_t i = 0; i < vars.size(); ++i)
        f << (i ? ", " : "") << '"' << vars[i] << '"';
    f << "],\n  \"order\": " << poly.get_order() << ",\n  \"terms\": [\n";

    std::vector<unsigned int> e(vars.size(), 0);
    bool first = true;
    std::function<void(std::size_t, unsigned int)> rec = [&](std::size_t i, unsigned int left) {
        if (i == vars.size()) {
            const T c = poly.find_cf(e);
            if (c == T(0)) return;
            f << (first ? "" : ",\n") << "    {\"coeff\": " << static_cast<double>(c) << ", \"exp\": {";
            bool first_exp = true;
            for (std::size_t j = 0; j < vars.size(); ++j) {
                if (e[j] == 0) continue;
                f << (first_exp ? "" : ", ") << '"' << vars[j] << "\": " << e[j];
                first_exp = false;
            }
            f << "}}";
            first = false;
            return;
        }
        for (unsigned int k = 0; k <= left; ++k) {
            e[i] = k;
            rec(i + 1, left - k);
        }
        e[i] = 0;
    };
    rec(0, poly.get_order());

    f << "\n  ]\n}\n";
    if (!f) throw std::runtime_error("error writing file: " + filename);
}

// Minimal reader for the subset of JSON that save() writes.
struct json_reader {
    const std::string &s;
    std::size_t p = 0;

    explicit json_reader(const std::string &text) : s(text) {}

    [[noreturn]] void fail(const std::string &msg) const
    {
        throw std::runtime_error("gdual load: " + msg + " (at byte " + std::to_string(p) + ")");
    }
    void ws()
    {
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p])))
            ++p;
    }
    bool next_is(char c)
    {
        ws();
        return p < s.size() && s[p] == c;
    }
    void expect(char c)
    {
        if (!next_is(c)) fail(std::string("expected '") + c + "'");
        ++p;
    }
    std::string str()
    {
        expect('"');
        std::string out;
        while (p < s.size() && s[p] != '"')
            out += s[p++];
        expect('"');
        return out;
    }
    double num()
    {
        ws();
        char *end = nullptr;
        const double v = std::strtod(s.c_str() + p, &end);
        if (end == s.c_str() + p) fail("expected a number");
        p = static_cast<std::size_t>(end - s.c_str());
        return v;
    }
    // Calls f(key) for each key; f must consume the value.
    template <class F>
    void object(F f)
    {
        expect('{');
        if (next_is('}')) {
            ++p;
            return;
        }
        for (;;) {
            const std::string key = str();
            expect(':');
            f(key);
            if (!next_is(',')) break;
            ++p;
        }
        expect('}');
    }
    // Calls f() for each element; f must consume the element.
    template <class F>
    void array(F f)
    {
        expect('[');
        if (next_is(']')) {
            ++p;
            return;
        }
        for (;;) {
            f();
            if (!next_is(',')) break;
            ++p;
        }
        expect(']');
    }
};

// Reads a file written by save(). Throws std::runtime_error on malformed input.
template <typename T>
audi::gdual<T> load_gdual(const std::string &filename)
{
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("cannot open file for reading: " + filename);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    audi::json_reader r(text);

    struct term_t {
        double coeff = 0.0;
        std::vector<std::pair<std::string, unsigned int>> exp;
    };
    std::vector<std::string> vars;
    std::vector<term_t> terms;
    unsigned int order = 0;

    r.object([&](const std::string &key) {
        if (key == "variables") {
            r.array([&] { vars.push_back(r.str()); });
        } else if (key == "order") {
            order = static_cast<unsigned int>(r.num());
        } else if (key == "terms") {
            r.array([&] {
                term_t t;
                r.object([&](const std::string &k) {
                    if (k == "coeff") {
                        t.coeff = r.num();
                    } else if (k == "exp") {
                        r.object([&](const std::string &v) { t.exp.emplace_back(v, static_cast<unsigned int>(r.num())); });
                    } else {
                        r.fail("unknown key " + k);
                    }
                });
                terms.push_back(t);
            });
        } else {
            r.fail("unknown key " + key);
        }
    });

    // One gdual per variable, then each term is coeff * product of variables.
    std::vector<audi::gdual<T>> xs;
    for (const auto &v : vars)
        xs.emplace_back(T(0.0), v, order);

    audi::gdual<T> result = xs.empty() ? audi::gdual<T>(T(0.0)) : xs[0] * T(0.0);
    for (const auto &t : terms) {
        audi::gdual<T> m(T(t.coeff));
        unsigned int degree = 0;
        for (const auto &[name, power] : t.exp) {
            const auto it = std::find(vars.begin(), vars.end(), name);
            if (it == vars.end()) throw std::runtime_error("gdual load: unknown variable " + name);
            const audi::gdual<T> &x = xs[static_cast<std::size_t>(it - vars.begin())];
            for (unsigned int k = 0; k < power; ++k)
                m = m * x;
            degree += power;
        }
        if (degree > order) throw std::runtime_error("gdual load: term degree exceeds order");
        result = result + m;
    }
    return result;
}



} // end of namespace audi

#undef AUDI_MAX_OUTPUT_LENGTH

#endif
