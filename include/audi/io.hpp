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
#include <boost/numeric/interval.hpp>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <audi/exceptions.hpp>
#include <audi/gdual.hpp>
#include <audi/taylor_model.hpp>

using int_d = boost::numeric::interval<
    double, boost::numeric::interval_lib::policies<
                boost::numeric::interval_lib::save_state<boost::numeric::interval_lib::rounded_transc_std<double>>,
                boost::numeric::interval_lib::checking_no_nan<double>>>;
using var_map_d = std::unordered_map<std::string, double>;
using var_map_i = std::unordered_map<std::string, int_d>;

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
inline void stream_impl(std::ostream &os, const T &x, const Args &...args)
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
    void add_row(const Args &...args)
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
inline void stream(std::ostream &os, const Args &...args)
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
inline void print(const Args &...args)
{
    stream(std::cout, args...);
}

// ---------- minimal JSON reader ----------

/// Minimal JSON reader for the subset of JSON written by this header
/**
 * Supports objects, arrays, double-quoted strings without escape sequences,
 * and numbers. Whitespace between tokens is ignored. The reader keeps a
 * reference to the text, so the text must outlive the reader.
 */
struct json_reader {
    const std::string &s; ///< the text being read
    std::size_t p = 0;    ///< current byte position

    /// Creates a reader over the given text
    /**
     * The reader stores a reference to text, so text must remain valid while the reader is used.
     *
     * @param text the JSON text to read
     */
    explicit json_reader(const std::string &text) : s(text) {}

    /// Throws a runtime_error that reports the current byte position
    /**
     * @param msg description of the problem
     *
     * @throws std::runtime_error always
     */
    [[noreturn]] void fail(const std::string &msg) const
    {
        throw std::runtime_error("json: " + msg + " (at byte " + std::to_string(p) + ")");
    }

    /// Skips whitespace at the current position
    /**
     * Advances past spaces, tabs, carriage returns, and newlines.
     */
    void ws()
    {
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p])))
            ++p;
    }

    /// Checks whether the next non-whitespace character is c
    /**
     * Skips whitespace first, then compares the next character without consuming it.
     *
     * @param c the character to look for
     *
     * @return true if the next character is c, false otherwise or at the end of the text
     */
    bool next_is(char c)
    {
        ws();
        return p < s.size() && s[p] == c;
    }

    /// Consumes the next non-whitespace character, which must be c
    /**
     * @param c the character that must come next
     *
     * @throws std::runtime_error if the next character is not c
     */
    void expect(char c)
    {
        if (!next_is(c)) fail(std::string("expected '") + c + "'");
        ++p;
    }

    /// Reads a double-quoted string
    /**
     * Escape sequences are not decoded. The string is copied up to the next double quote.
     *
     * @return the contents of the string without the quotes
     *
     * @throws std::runtime_error if the string is not opened or closed properly
     */
    std::string str()
    {
        expect('"');
        std::string out;
        while (p < s.size() && s[p] != '"')
            out += s[p++];
        expect('"');
        return out;
    }

    /// Reads a number
    /**
     * Uses std::strtod, so the usual floating-point formats are accepted.
     *
     * @return the parsed value
     *
     * @throws std::runtime_error if no number is found at the current position
     */
    double num()
    {
        ws();
        char *end = nullptr;
        const double v = std::strtod(s.c_str() + p, &end);
        if (end == s.c_str() + p) fail("expected a number");
        p = static_cast<std::size_t>(end - s.c_str());
        return v;
    }

    /// Reads a JSON object, calling f for each member
    /**
     * f receives each key and must read the member value before returning.
     *
     * @tparam F callable type taking a const std::string& key
     * @param f callback invoked once per member
     *
     * @throws std::runtime_error if the object is malformed
     */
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

    /// Reads a JSON array, calling f for each element
    /**
     * f must read the element before returning.
     *
     * @tparam F callable type taking no arguments
     * @param f callback invoked once per element
     *
     * @throws std::runtime_error if the array is malformed
     */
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

// ---------- file helpers ----------

/// Reads an entire file into a string
/**
 * @param filename path of the file to read
 *
 * @return the file contents
 *
 * @throws std::runtime_error if the file cannot be opened
 */
inline std::string read_text(const std::string &filename)
{
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("cannot open file for reading: " + filename);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Writes text to a file, replacing any existing contents
/**
 * @param filename path of the file to write
 * @param text the text to write
 *
 * @throws std::runtime_error if the file cannot be opened or the write fails
 */
inline void write_text(const std::string &filename, const std::string &text)
{
    std::ofstream f(filename);
    if (!f) throw std::runtime_error("cannot open file for writing: " + filename);
    f << text;
    if (!f) throw std::runtime_error("error writing file: " + filename);
}

/// Identifies which kind of object a file holds
/**
 * Used by save_object to refuse mixing gdual and taylor_model objects in one file.
 */
enum class object_kind {
    gdual,       ///< a gdual object
    taylor_model ///< a taylor_model object
};

/// Returns true if JSON text holds Taylor model objects rather than gdual objects
/**
 * Taylor model objects are the only ones with "domain" and "remainder_bound" members.
 *
 * @param text the JSON text to check
 *
 * @return true if the text contains both members, false otherwise
 */
inline bool text_holds_taylor(const std::string &text)
{
    return text.find("\"domain\": {") != std::string::npos && text.find("\"remainder_bound\": [") != std::string::npos;
}

/// Writes one JSON object to a file, appending to any objects already there
/**
 * The file is handled as follows:
 * - no file, or an empty file: the object is written alone;
 * - the file holds an empty array: the file becomes an array holding the object;
 * - the file holds one object: the file becomes an array holding that object and the new one;
 * - the file holds an array of objects: the new object is appended to it;
 * - the file holds a matrix, or an object of the other kind: an error is thrown.
 *
 * @param filename path of the file to write
 * @param object the JSON text of the object to write
 * @param kind the kind of object being written
 *
 * @throws std::runtime_error if the file is not valid JSON, is not an object or array,
 *         holds a matrix, or holds a different kind of object
 */
inline void save_object(const std::string &filename, const std::string &object, object_kind kind)
{
    std::string text;
    if (std::ifstream in(filename); in)
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        write_text(filename, object + "\n");
        return;
    }

    const std::size_t last = text.find_last_not_of(" \t\r\n");
    const std::string body = text.substr(first, last - first + 1);

    if (body[0] != '{' && body[0] != '[')
        throw std::runtime_error("save: " + filename + " is not a JSON object or array");
    if (body.back() != (body[0] == '{' ? '}' : ']'))
        throw std::runtime_error("save: " + filename + " is not valid JSON");

    if (body[0] == '[') {
        const std::size_t inner = body.find_first_not_of(" \t\r\n", 1);
        if (inner != std::string::npos && body[inner] == '[')
            throw std::runtime_error("save: " + filename + " holds a matrix; a single object cannot be added to it");
    }

    const bool is_empty_array = body[0] == '[' && body.find_first_not_of(" \t\r\n", 1) == body.size() - 1;
    if (is_empty_array) {
        write_text(filename, "[\n" + object + "\n]\n");
        return;
    }

    const bool holds_taylor = text_holds_taylor(body);
    if (holds_taylor != (kind == object_kind::taylor_model))
        throw std::runtime_error("save: " + filename + " already holds a different object type");

    if (body[0] == '{') {
        write_text(filename, "[\n" + body + ",\n" + object + "\n]\n");
        return;
    }

    // Array: insert the new object before the closing ']'.
    std::string head = body.substr(0, body.size() - 1);
    head.erase(head.find_last_not_of(" \t\r\n") + 1);
    write_text(filename, head + ",\n" + object + "\n]\n");
}

/// Returns the symbol names of a gdual in sorted order
/**
 * Sorting fixes the variable order, so the exponent vectors used when writing
 * and when rebuilding a gdual match.
 *
 * @tparam T coefficient type of the gdual
 * @param g the gdual whose symbols are returned
 *
 * @return the sorted symbol names
 */
template <typename T>
std::vector<std::string> sorted_symbols(const gdual<T> &g)
{
    auto vars = g.get_symbol_set();
    std::sort(vars.begin(), vars.end());
    return vars;
}

// ---------- writing ----------

/// Writes the "variables" and "order" members of a gdual object
/**
 * Writes the members without the enclosing braces. The output ends with a comma
 * and a space so that the terms can follow.
 *
 * @tparam T coefficient type of the gdual
 * @param f stream to write to
 * @param g the gdual whose order is written
 * @param vars the sorted symbol names, as returned by sorted_symbols
 */
template <typename T>
void write_variables_order(std::ostream &f, const gdual<T> &g, const std::vector<std::string> &vars)
{
    f << "\"variables\": [";
    for (std::size_t i = 0; i < vars.size(); ++i)
        f << (i ? ", " : "") << '"' << vars[i] << '"';
    f << "], \"order\": " << g.get_order() << ", ";
}

/// Writes the "terms" member of a gdual object
/**
 * Writes every nonzero coefficient with its exponent vector. The exponents are stored
 * as a sparse object that lists only the nonzero entries. A gdual with no symbols is
 * written as a single constant term. Coefficients use the stream's current precision.
 *
 * @tparam T coefficient type of the gdual
 * @param f stream to write to
 * @param g the gdual whose terms are written
 * @param vars the sorted symbol names, as returned by sorted_symbols
 */
template <typename T>
void write_terms(std::ostream &f, const gdual<T> &g, const std::vector<std::string> &vars)
{
    f << "\"terms\": [";
    if (vars.empty()) {
        const double c = static_cast<double>(g.constant_cf());
        if (c != 0.0) f << "{\"coeff\": " << c << ", \"exp\": {}}";
        f << "]";
        return;
    }

    std::vector<unsigned int> e(vars.size(), 0);
    bool first = true;
    std::function<void(std::size_t, unsigned int)> rec = [&](std::size_t i, unsigned int left) {
        if (i == vars.size()) {
            const double c = static_cast<double>(g.find_cf(e));
            if (c == 0.0) return;
            f << (first ? "" : ", ") << "{\"coeff\": " << c << ", \"exp\": {";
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
    rec(0, g.get_order());
    f << "]";
}

/// Returns the JSON text of a gdual object, without saving it
/**
 * @tparam T coefficient type of the gdual
 * @param g the gdual to convert
 *
 * @return the JSON text of one object
 */
template <typename T>
std::string to_json(const gdual<T> &g)
{
    const auto vars = sorted_symbols(g);

    std::ostringstream f;
    f << std::setprecision(std::numeric_limits<double>::max_digits10);
    f << "{";
    write_variables_order(f, g, vars);
    write_terms(f, g, vars);
    f << "}";
    return f.str();
}

/// Saves a gdual to a JSON file
/**
 * The object is added to the file using the rules described in save_object. Repeated
 * calls with the same file therefore build up a JSON array.
 *
 * @tparam T coefficient type of the gdual
 * @param g the gdual to save
 * @param filename path of the file to write
 *
 * @throws std::runtime_error if the file cannot be written or already holds a taylor_model
 */
template <typename T>
void save(const gdual<T> &g, const std::string &filename)
{
    save_object(filename, to_json(g), object_kind::gdual);
}

/// Returns the JSON text of a Taylor model object, without saving it
/**
 * Includes the polynomial together with its expansion point, domain, and remainder bound.
 *
 * @param tm the Taylor model to convert
 *
 * @return the JSON text of one object
 *
 * @throws std::out_of_range if the expansion point or domain lacks a variable of the polynomial
 */
inline std::string to_json(const taylor_model &tm)
{
    const gdual<double> &g = tm.get_tpol();
    const auto vars = sorted_symbols(g);

    std::ostringstream f;
    f << std::setprecision(std::numeric_limits<double>::max_digits10);
    f << "{";
    write_variables_order(f, g, vars);

    f << "\"expansion_point\": {";
    for (std::size_t i = 0; i < vars.size(); ++i)
        f << (i ? ", " : "") << '"' << vars[i] << "\": " << tm.get_exp().at(vars[i]);
    f << "}, ";

    f << "\"domain\": {";
    for (std::size_t i = 0; i < vars.size(); ++i) {
        const auto &d = tm.get_dom().at(vars[i]);
        f << (i ? ", " : "") << '"' << vars[i] << "\": [" << d.lower() << ", " << d.upper() << "]";
    }
    f << "}, ";

    f << "\"remainder_bound\": [" << tm.get_rem().lower() << ", " << tm.get_rem().upper() << "], ";

    write_terms(f, g, vars);
    f << "}";
    return f.str();
}

/// Saves a Taylor model to a JSON file
/**
 * Writes the polynomial together with its expansion point, domain, and remainder bound.
 * The object is added to the file using the rules described in save_object.
 *
 * @param tm the Taylor model to save
 * @param filename path of the file to write
 *
 * @throws std::runtime_error if the file cannot be written or already holds a gdual
 * @throws std::out_of_range if the expansion point or domain lacks a variable of the polynomial
 */
inline void save(const taylor_model &tm, const std::string &filename)
{
    save_object(filename, to_json(tm), object_kind::taylor_model);
}

// ---------- reading ----------

/// One term of a polynomial as read from JSON
struct json_term {
    double coeff = 0.0;                                    ///< coefficient of the term
    std::vector<std::pair<std::string, unsigned int>> exp; ///< exponent of each listed variable
};

/// Reads the "terms" array into a list of json_term objects
/**
 * @param r reader positioned at the start of the terms array
 * @param terms receives one entry per term; entries are appended
 *
 * @throws std::runtime_error if the array is malformed or contains an unknown key
 */
inline void read_terms(json_reader &r, std::vector<json_term> &terms)
{
    r.array([&] {
        json_term t;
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
}

/// Rebuilds a gdual from its variable names, order, and terms
/**
 * Each variable is created as a gdual with the stored order. Each term is built as its
 * coefficient times the product of its variables. A term whose degree exceeds the order
 * is rejected before it is added.
 *
 * @tparam T coefficient type of the gdual
 * @param vars the variable names, without the "d" prefix
 * @param order the truncation order
 * @param terms the terms to add
 *
 * @return the rebuilt gdual
 *
 * @throws std::runtime_error if a term uses an unknown variable or its degree exceeds the order
 */
template <typename T>
gdual<T> build_gdual(const std::vector<std::string> &vars, unsigned int order, const std::vector<json_term> &terms)
{
    std::vector<gdual<T>> xs;
    for (const auto &v : vars)
        xs.emplace_back(T(0.0), v, order);

    gdual<T> result = xs.empty() ? gdual<T>(T(0.0)) : xs[0] * T(0.0);
    for (const auto &t : terms) {
        gdual<T> m(T(t.coeff));
        unsigned int degree = 0;
        for (const auto &[name, power] : t.exp) {
            const auto it = std::find(vars.begin(), vars.end(), name);
            if (it == vars.end()) throw std::runtime_error("load: unknown variable " + name);
            const gdual<T> &x = xs[static_cast<std::size_t>(it - vars.begin())];
            for (unsigned int k = 0; k < power; ++k)
                m = m * x;
            degree += power;
        }
        if (degree > order) throw std::runtime_error("load: term degree exceeds order");
        result = result + m;
    }
    return result;
}

/// Reads a two-element JSON array as an interval
/**
 * @param r reader positioned at the start of the array, e.g. [lower, upper]
 *
 * @return the interval with the two values as its bounds
 *
 * @throws std::runtime_error if the array does not contain exactly two numbers
 */
inline int_d read_interval(json_reader &r)
{
    double b[2] = {0.0, 0.0};
    std::size_t n = 0;
    r.array([&] {
        if (n >= 2) r.fail("interval needs exactly two numbers");
        b[n++] = r.num();
    });
    if (n != 2) r.fail("interval needs exactly two numbers");
    return int_d(b[0], b[1]);
}

/// Parses one gdual object from a reader
/**
 * Reads the "variables", "order", and "terms" members. The reader is left positioned
 * after the object, so it can read the next object in a list.
 *
 * @tparam T coefficient type of the gdual
 * @param r reader positioned at the start of the object
 *
 * @return the parsed gdual
 *
 * @throws std::runtime_error if the object is malformed or contains an unknown key
 */
template <typename T>
gdual<T> parse_gdual(json_reader &r)
{
    std::vector<std::string> vars;
    std::vector<json_term> terms;
    unsigned int order = 0;

    r.object([&](const std::string &key) {
        if (key == "variables") {
            r.array([&] { vars.push_back(r.str()); });
        } else if (key == "order") {
            order = static_cast<unsigned int>(r.num());
        } else if (key == "terms") {
            read_terms(r, terms);
        } else {
            r.fail("unknown key " + key);
        }
    });

    return build_gdual<T>(vars, order, terms);
}

/// Loads a gdual from a file that holds a single gdual object
/**
 * @tparam T coefficient type of the gdual
 * @param filename path of the file to read
 *
 * @return the loaded gdual
 *
 * @throws std::runtime_error if the file cannot be read or is malformed
 */
template <typename T>
gdual<T> load_gdual(const std::string &filename)
{
    const std::string text = read_text(filename);
    json_reader r(text);
    return parse_gdual<T>(r);
}

/// Parses one taylor_model object from a reader
/**
 * Reads the members of a Taylor model object, including the expansion point, domain,
 * and remainder bound, then rebuilds the polynomial. The reader is left positioned after the object.
 *
 * @param r reader positioned at the start of the object
 *
 * @return the parsed Taylor model
 *
 * @throws std::runtime_error if the object is malformed or contains an unknown key
 */
inline taylor_model parse_taylor_model(json_reader &r)
{
    std::vector<std::string> vars;
    std::vector<json_term> terms;
    unsigned int order = 0;
    var_map_d exp;
    var_map_i dom;
    int_d rem(0.0, 0.0);

    r.object([&](const std::string &key) {
        if (key == "variables") {
            r.array([&] { vars.push_back(r.str()); });
        } else if (key == "order") {
            order = static_cast<unsigned int>(r.num());
        } else if (key == "expansion_point") {
            r.object([&](const std::string &v) { exp[v] = r.num(); });
        } else if (key == "domain") {
            r.object([&](const std::string &v) { dom[v] = read_interval(r); });
        } else if (key == "remainder_bound") {
            rem = read_interval(r);
        } else if (key == "terms") {
            read_terms(r, terms);
        } else {
            r.fail("unknown key " + key);
        }
    });

    return taylor_model(build_gdual<double>(vars, order, terms), rem, exp, dom);
}

/// Loads a Taylor model from a file that holds a single Taylor model object
/**
 * @param filename path of the file to read
 *
 * @return the loaded Taylor model
 *
 * @throws std::runtime_error if the file cannot be read or is malformed
 */
inline taylor_model load_taylor_model(const std::string &filename)
{
    const std::string text = read_text(filename);
    json_reader r(text);
    return parse_taylor_model(r);
}

/// Reads a file holding either one object or an array of objects
/**
 * If the text starts with "{" it is read as one object. Otherwise it is read as an array.
 * Empty text gives an empty result.
 *
 * @tparam T element type of the result
 * @tparam Parse callable taking json_reader& and returning T
 * @param text the JSON text to read
 * @param parse function that parses one object from the reader
 *
 * @return the parsed objects in file order
 *
 * @throws std::runtime_error if the text is malformed
 */
template <typename T, typename Parse>
std::vector<T> parse_list(const std::string &text, Parse parse)
{
    std::vector<T> out;
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return out;

    json_reader r(text);
    if (text[first] == '{')
        out.push_back(parse(r));
    else
        r.array([&] { out.push_back(parse(r)); });
    return out;
}

/// Reads an array of arrays, calling parse once per element
/**
 * An empty or blank text gives an empty matrix. Every row must have the same length.
 *
 * @tparam T element type
 * @tparam Parse callable taking json_reader& and returning T
 * @param text the JSON text to read
 * @param parse function that parses one object from the reader
 *
 * @return the matrix as a vector of rows
 *
 * @throws std::runtime_error if the text is malformed or the rows have different lengths
 */
template <typename T, typename Parse>
std::vector<std::vector<T>> parse_matrix(const std::string &text, Parse parse)
{
    std::vector<std::vector<T>> m;
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) return m;

    json_reader r(text);
    r.array([&] {
        std::vector<T> row;
        r.array([&] { row.push_back(parse(r)); });
        m.push_back(std::move(row));
    });

    for (const auto &row : m)
        if (row.size() != m.front().size()) throw std::runtime_error("load: matrix rows have different lengths");
    return m;
}

// ---------- vectors and matrices ----------

/// Saves a vector of gdual or taylor_model objects to a JSON file
/**
 * The file is reset to an empty array, and each element is then added with save. The
 * result is a JSON array with one object per element.
 *
 * @tparam T element type, gdual<U> or taylor_model
 * @param v the elements to save
 * @param filename path of the file to write
 *
 * @throws std::runtime_error if the file cannot be written
 */
template <typename T>
void save_vector(const std::vector<T> &v, const std::string &filename)
{
    write_text(filename, "[]\n");
    for (const auto &e : v)
        save(e, filename);
}

/// Saves a matrix of gdual or taylor_model objects to a JSON file
/**
 * Writes an array of rows, each row an array of objects, so the file records its own shape.
 * The file is replaced. An empty matrix is written as an empty array.
 *
 * @tparam T element type, gdual<U> or taylor_model
 * @param m the matrix to save; all rows must have the same length
 * @param filename path of the file to write
 *
 * @throws std::invalid_argument if the rows do not all have the same length
 * @throws std::runtime_error if the file cannot be written
 */
template <typename T>
void save_matrix(const std::vector<std::vector<T>> &m, const std::string &filename)
{
    const std::size_t cols = m.empty() ? 0 : m.front().size();
    for (const auto &row : m)
        if (row.size() != cols) throw std::invalid_argument("save_matrix: rows have different lengths");

    std::ostringstream f;
    f << "[";
    for (std::size_t i = 0; i < m.size(); ++i) {
        f << (i ? ",\n  [" : "\n  [");
        for (std::size_t j = 0; j < cols; ++j)
            f << (j ? ", " : "") << to_json(m[i][j]);
        f << "]";
    }
    f << (m.empty() ? "]\n" : "\n]\n");
    write_text(filename, f.str());
}

/// Loads a vector of gdual objects from a file
/**
 * The file may hold a JSON array of gdual objects, or a single gdual object, which is
 * returned as a one-element vector.
 *
 * @tparam T coefficient type of the gdual objects
 * @param filename path of the file to read
 *
 * @return the gdual objects in file order
 *
 * @throws std::runtime_error if the file cannot be read or is malformed
 */
template <typename T>
std::vector<gdual<T>> load_gdual_vector(const std::string &filename)
{
    return parse_list<gdual<T>>(read_text(filename), [](json_reader &r) { return parse_gdual<T>(r); });
}

/// Loads a vector of Taylor models from a file
/**
 * The file may hold a JSON array of Taylor model objects, or a single Taylor model object,
 * which is returned as a one-element vector.
 *
 * @param filename path of the file to read
 *
 * @return the Taylor models in file order
 *
 * @throws std::runtime_error if the file cannot be read or is malformed
 */
inline std::vector<taylor_model> load_taylor_vector(const std::string &filename)
{
    return parse_list<taylor_model>(read_text(filename), [](json_reader &r) { return parse_taylor_model(r); });
}

/// Loads a matrix of gdual objects from a file
/**
 * The file must be an array of rows, as written by save_matrix. The shape is taken from the file.
 *
 * @tparam T coefficient type of the gdual objects
 * @param filename path of the file to read
 *
 * @return the matrix as a vector of rows
 *
 * @throws std::runtime_error if the file cannot be read, is malformed, or has rows of different lengths
 */
template <typename T>
std::vector<std::vector<gdual<T>>> load_gdual_matrix(const std::string &filename)
{
    return parse_matrix<gdual<T>>(read_text(filename), [](json_reader &r) { return parse_gdual<T>(r); });
}

/// Loads a matrix of Taylor models from a file
/**
 * The file must be an array of rows, as written by save_matrix. The shape is taken from the file.
 *
 * @param filename path of the file to read
 *
 * @return the matrix as a vector of rows
 *
 * @throws std::runtime_error if the file cannot be read, is malformed, or has rows of different lengths
 */
inline std::vector<std::vector<taylor_model>> load_taylor_matrix(const std::string &filename)
{
    return parse_matrix<taylor_model>(read_text(filename), [](json_reader &r) { return parse_taylor_model(r); });
}

// ---------- single entry points ----------

/// Saves a matrix of gdual or Taylor model objects to a JSON file
/**
 * Replaces the contents of the file. The shape is stored, so the matrix can be loaded without it.
 *
 * @tparam T element type, gdual<U> or taylor_model
 * @param m the matrix to save; all rows must have the same length
 * @param filename path of the file to write
 *
 * @throws std::invalid_argument if the rows do not all have the same length
 * @throws std::runtime_error if the file cannot be written
 */
template <typename T>
void save(const std::vector<std::vector<T>> &m, const std::string &filename)
{
    save_matrix(m, filename);
}

/// Saves a list of gdual or Taylor model objects to a JSON file
/**
 * Replaces the contents of the file, as with save_vector.
 *
 * @tparam T element type, gdual<U> or taylor_model
 * @param v the elements to save
 * @param filename path of the file to write
 *
 * @throws std::runtime_error if the file cannot be written
 */
template <typename T>
void save(const std::vector<T> &v, const std::string &filename)
{
    save_vector(v, filename);
}

/// The kind of object a file holds, as returned by detect_file_type
enum class file_type {
    empty,         ///< no objects: an empty file, an empty list, or an empty matrix
    gdual,         ///< a single gdual
    taylor_model,  ///< a single Taylor model
    gdual_vector,  ///< a list of gduals
    taylor_vector, ///< a list of Taylor models
    gdual_matrix,  ///< a matrix of gduals
    taylor_matrix  ///< a matrix of Taylor models
};

/// Reports what a file holds, from its top-level structure and element type
/**
 * A file starting with "{" holds a single object. A file starting with "[" followed by "{"
 * holds a list, and one followed by "[" holds a matrix. The element type is found with
 * text_holds_taylor, so a file must hold one kind of object throughout, which save enforces.
 *
 * @param filename path of the file to inspect
 *
 * @return the kind of object in the file
 *
 * @throws std::runtime_error if the file cannot be read, is truncated, or does not start with "{" or "["
 */
inline file_type detect_file_type(const std::string &filename)
{
    const std::string text = read_text(filename);
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return file_type::empty;

    const bool taylor = text_holds_taylor(text);
    if (text[first] == '{') return taylor ? file_type::taylor_model : file_type::gdual;
    if (text[first] != '[') throw std::runtime_error("detect: " + filename + " is not a JSON object or array");

    const std::size_t inner = text.find_first_not_of(" \t\r\n", first + 1);
    if (inner == std::string::npos) throw std::runtime_error("detect: " + filename + " is truncated");
    if (text[inner] == ']') return file_type::empty;
    if (text[inner] == '[') return taylor ? file_type::taylor_matrix : file_type::gdual_matrix;
    return taylor ? file_type::taylor_vector : file_type::gdual_vector;
}

namespace detail
{

/// Maps a requested type to the function that loads it. The primary template is undefined.
template <typename R>
struct load_impl;

/// Loads a single gdual
template <typename T>
struct load_impl<gdual<T>> {
    static gdual<T> get(const std::string &f)
    {
        return load_gdual<T>(f);
    }
};

/// Loads a single Taylor model
template <>
struct load_impl<taylor_model> {
    static taylor_model get(const std::string &f)
    {
        return load_taylor_model(f);
    }
};

/// Loads a list of gduals
template <typename T>
struct load_impl<std::vector<gdual<T>>> {
    static std::vector<gdual<T>> get(const std::string &f)
    {
        return load_gdual_vector<T>(f);
    }
};

/// Loads a list of Taylor models
template <>
struct load_impl<std::vector<taylor_model>> {
    static std::vector<taylor_model> get(const std::string &f)
    {
        return load_taylor_vector(f);
    }
};

/// Loads a matrix of gduals
template <typename T>
struct load_impl<std::vector<std::vector<gdual<T>>>> {
    static std::vector<std::vector<gdual<T>>> get(const std::string &f)
    {
        return load_gdual_matrix<T>(f);
    }
};

/// Loads a matrix of Taylor models
template <>
struct load_impl<std::vector<std::vector<taylor_model>>> {
    static std::vector<std::vector<taylor_model>> get(const std::string &f)
    {
        return load_taylor_matrix(f);
    }
};

} // namespace detail

/// Loads a gdual, Taylor model, list, or matrix from a JSON file
/**
 * The requested type must match the file. Use detect_file_type to find out what a file holds.
 *
 * @tparam R the type to load: gdual<T>, taylor_model, a std::vector of either, or a
 *           std::vector of std::vector of either
 * @param filename path of the file to read
 *
 * @return the loaded object
 *
 * @throws std::runtime_error if the file cannot be read, is malformed, or holds a different type
 */
template <typename R>
R load(const std::string &filename)
{
    return detail::load_impl<R>::get(filename);
}

} // namespace audi

#undef AUDI_MAX_OUTPUT_LENGTH

#endif
