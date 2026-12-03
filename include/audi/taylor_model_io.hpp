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

#ifndef AUDI_TM_IO_HPP
#define AUDI_TM_IO_HPP

#include <boost/numeric/interval.hpp>
#include <boost/numeric/interval/utility.hpp>
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iomanip>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using int_d = boost::numeric::interval<
    double, boost::numeric::interval_lib::policies<
                boost::numeric::interval_lib::save_state<boost::numeric::interval_lib::rounded_transc_std<double>>,
                boost::numeric::interval_lib::checking_no_nan<double>>>;
using var_map_d = std::unordered_map<std::string, double>;
using var_map_i = std::unordered_map<std::string, int_d>;

namespace audi
{

void save(const audi::taylor_model &tm, const std::string &filename)
{
    std::ofstream f(filename);
    if (!f) throw std::runtime_error("cannot open file for writing: " + filename);
    f << std::setprecision(std::numeric_limits<double>::max_digits10);

    const audi::gdual<double> &g = tm.get_tpol();
    auto vars = g.get_symbol_set();
    std::sort(vars.begin(), vars.end());

    f << "{\n  \"variables\": [";
    for (std::size_t i = 0; i < vars.size(); ++i)
        f << (i ? ", " : "") << '"' << vars[i] << '"';
    f << "],\n  \"order\": " << g.get_order() << ",\n";

    f << "  \"expansion_point\": {";
    bool first = true;
    for (const auto &v : vars) {
        f << (first ? "" : ", ") << '"' << v << "\": " << tm.get_exp().at(v);
        first = false;
    }
    f << "},\n";

    f << "  \"domain\": {";
    first = true;
    for (const auto &v : vars) {
        const auto &d = tm.get_dom().at(v);
        f << (first ? "" : ", ") << '"' << v << "\": [" << d.lower() << ", " << d.upper() << "]";
        first = false;
    }
    f << "},\n";

    f << "  \"remainder\": [" << tm.get_rem().lower() << ", " << tm.get_rem().upper() << "],\n";

    f << "  \"terms\": [\n";
    std::vector<unsigned> e(vars.size(), 0);
    first = true;
    std::function<void(std::size_t, unsigned)> rec = [&](std::size_t i, unsigned left) {
        if (i == vars.size()) {
            const double c = static_cast<double>(g.find_cf(e));
            if (c == 0.0) return;
            f << (first ? "" : ",\n") << "    {\"coeff\": " << c << ", \"exp\": {";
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
        for (unsigned k = 0; k <= left; ++k) {
            e[i] = k;
            rec(i + 1, left - k);
        }
        e[i] = 0;
    };
    rec(0, g.get_order());
    f << "\n  ]\n}\n";

    if (!f) throw std::runtime_error("error writing file: " + filename);
}

int_d read_interval(audi::json_reader &r)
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

audi::taylor_model load_taylor_model(const std::string &filename)
{
    std::ifstream in(filename);
    if (!in) throw std::runtime_error("cannot open file for reading: " + filename);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    audi::json_reader r(text);

    struct term_t {
        double coeff = 0.0;
        std::vector<std::pair<std::string, unsigned>> exp;
    };
    std::vector<std::string> vars;
    std::vector<term_t> terms;
    unsigned order = 0;
    var_map_d exp;
    var_map_i dom;
    int_d rem(0.0, 0.0);

    r.object([&](const std::string &key) {
        if (key == "variables") {
            r.array([&] { vars.push_back(r.str()); });
        } else if (key == "order") {
            order = static_cast<unsigned>(r.num());
        } else if (key == "expansion_point") {
            r.object([&](const std::string &v) { exp[v] = r.num(); });
        } else if (key == "domain") {
            r.object([&](const std::string &v) { dom[v] = read_interval(r); });
        } else if (key == "remainder") {
            rem = read_interval(r);
        } else if (key == "terms") {
            r.array([&] {
                term_t t;
                r.object([&](const std::string &k) {
                    if (k == "coeff") {
                        t.coeff = r.num();
                    } else if (k == "exp") {
                        r.object([&](const std::string &v) { t.exp.emplace_back(v, static_cast<unsigned>(r.num())); });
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

    std::vector<audi::gdual<double>> xs;
    for (const auto &v : vars)
        xs.emplace_back(0.0, v, order);

    audi::gdual<double> poly = xs.empty() ? audi::gdual<double>(0.0) : xs[0] * 0.0;
    for (const auto &t : terms) {
        audi::gdual<double> m(t.coeff);
        unsigned degree = 0;
        for (const auto &[name, power] : t.exp) {
            const auto it = std::find(vars.begin(), vars.end(), name);
            if (it == vars.end()) throw std::runtime_error("load: unknown variable " + name);
            const audi::gdual<double> &x = xs[static_cast<std::size_t>(it - vars.begin())];
            for (unsigned k = 0; k < power; ++k)
                m = m * x;
            degree += power;
        }
        if (degree > order) throw std::runtime_error("load: term degree exceeds order");
        poly = poly + m;
    }

    return audi::taylor_model(poly, rem, exp, dom);
}

} // end namespace audi

#endif
