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

#include <boost/test/tools/old/interface.hpp>
#define BOOST_TEST_MODULE io_test

#include <boost/math/constants/constants.hpp>
#include <boost/numeric/interval.hpp>
#include <boost/numeric/interval/utility.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/test/unit_test_suite.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

#include <audi/audi.hpp>
#include <audi/io.hpp>
#include <audi/taylor_model.hpp>

// using int_d = boost::numeric::interval<double>;
using int_d = boost::numeric::interval<
    double, boost::numeric::interval_lib::policies<
                boost::numeric::interval_lib::save_state<boost::numeric::interval_lib::rounded_transc_std<double>>,
                boost::numeric::interval_lib::checking_no_nan<double>>>;
using var_map_d = std::unordered_map<std::string, double>;
using var_map_i = std::unordered_map<std::string, int_d>;

// ---------- helpers ----------

namespace
{

using gd_list = std::vector<audi::gdual<double>>;
using gd_matrix = std::vector<std::vector<audi::gdual<double>>>;
using tm_list = std::vector<audi::taylor_model>;
using tm_matrix = std::vector<std::vector<audi::taylor_model>>;

// Path in the temp directory. The file is removed on construction and destruction.
struct temp_file {
    std::string path;

    explicit temp_file(const std::string &name) : path((std::filesystem::temp_directory_path() / name).string())
    {
        std::remove(path.c_str());
    }
    ~temp_file()
    {
        std::remove(path.c_str());
    }
};

void write_raw(const std::string &path, const std::string &text)
{
    std::ofstream f(path);
    f << text;
}

std::size_t count_occurrences(const std::string &text, const std::string &pattern)
{
    std::size_t n = 0;
    for (auto pos = text.find(pattern); pos != std::string::npos; pos = text.find(pattern, pos + pattern.size()))
        ++n;
    return n;
}

// One-variable Taylor model with zero remainder.
audi::taylor_model make_tm(const std::string &var, double x0, unsigned int order)
{
    audi::gdual<double> x(x0, var, order);
    var_map_d exp = {{var, x0}};
    var_map_i dom = {{var, int_d(x0 - 0.025, x0 + 0.025)}};
    return audi::taylor_model(x, int_d(0.0, 0.0), exp, dom);
}

// Two-variable Taylor model with a nonzero remainder bound.
audi::taylor_model make_tm_xy()
{
    audi::gdual<double> x(1.0, "x", 3), y(2.0, "y", 3);
    var_map_d exp = {{"x", 1.0}, {"y", 2.0}};
    var_map_i dom = {{"x", int_d(0.9, 1.1)}, {"y", int_d(1.9, 2.1)}};
    return audi::taylor_model(x * y + x, int_d(-1e-7, 1e-7), exp, dom);
}

template <typename T>
void check_matrix_equal(const std::vector<std::vector<T>> &a, const std::vector<std::vector<T>> &b)
{
    BOOST_REQUIRE_EQUAL(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        BOOST_REQUIRE_EQUAL(a[i].size(), b[i].size());
        for (std::size_t j = 0; j < a[i].size(); ++j)
            BOOST_CHECK(a[i][j] == b[i][j]);
    }
}

} // namespace

// ---------- json_reader ----------

BOOST_AUTO_TEST_CASE(json_reader_reads_values)
{
    std::string text = R"({"a": [1, -2.5e1], "b": "hi", "c": {}})";
    audi::json_reader r(text);
    std::vector<double> nums;
    std::string s;
    int empty_objects = 0;
    r.object([&](const std::string &key) {
        if (key == "a") {
            r.array([&] { nums.push_back(r.num()); });
        } else if (key == "b") {
            s = r.str();
        } else if (key == "c") {
            r.object([&](const std::string &) {});
            ++empty_objects;
        }
    });
    BOOST_REQUIRE_EQUAL(nums.size(), 2u);
    BOOST_CHECK_EQUAL(nums[0], 1.0);
    BOOST_CHECK_EQUAL(nums[1], -25.0);
    BOOST_CHECK_EQUAL(s, "hi");
    BOOST_CHECK_EQUAL(empty_objects, 1);
}

BOOST_AUTO_TEST_CASE(json_reader_empty_containers)
{
    std::string obj = "{}";
    std::string arr = " [ ] ";
    int calls = 0;
    audi::json_reader r1(obj);
    r1.object([&](const std::string &) { ++calls; });
    audi::json_reader r2(arr);
    r2.array([&] { ++calls; });
    BOOST_CHECK_EQUAL(calls, 0);
}

BOOST_AUTO_TEST_CASE(json_reader_rejects_malformed_input)
{
    std::string missing_colon = R"({"a" 1})";
    audi::json_reader r1(missing_colon);
    BOOST_CHECK_THROW(r1.object([](const std::string &) {}), std::runtime_error);

    std::string bad_array = "[1 2]";
    audi::json_reader r2(bad_array);
    BOOST_CHECK_THROW(r2.array([&] { r2.num(); }), std::runtime_error);

    std::string not_number = "x";
    audi::json_reader r3(not_number);
    BOOST_CHECK_THROW(r3.num(), std::runtime_error);

    std::string text = "abc";
    audi::json_reader r4(text);
    BOOST_CHECK_THROW(r4.fail("boom"), std::runtime_error);
}

// ---------- file helpers ----------

BOOST_AUTO_TEST_CASE(read_write_text_round_trip)
{
    temp_file f("audi_text.json");
    BOOST_CHECK_THROW(audi::read_text(f.path), std::runtime_error);
    audi::write_text(f.path, "hello\nworld");
    BOOST_CHECK_EQUAL(audi::read_text(f.path), "hello\nworld");
}

// ---------- text_holds_taylor ----------

BOOST_AUTO_TEST_CASE(text_holds_taylor_detects_members)
{
    audi::gdual<double> x(1.0, "x", 1);
    BOOST_CHECK(!audi::text_holds_taylor(audi::to_json(x)));
    BOOST_CHECK(audi::text_holds_taylor(audi::to_json(make_tm("x", 1.0, 1))));
    BOOST_CHECK(!audi::text_holds_taylor(R"({"domain": {}})")); // domain without remainder_bound
}

// ---------- save_object and single save ----------

BOOST_AUTO_TEST_CASE(save_object_new_and_empty_files)
{
    const std::string gd_obj = R"({"variables": [], "order": 0, "terms": []})";
    temp_file f("audi_obj_new.json");

    audi::save_object(f.path, gd_obj, audi::object_kind::gdual);
    BOOST_CHECK_EQUAL(audi::read_text(f.path), gd_obj + "\n");

    write_raw(f.path, "  \n");
    audi::save_object(f.path, gd_obj, audi::object_kind::gdual);
    BOOST_CHECK_EQUAL(audi::read_text(f.path), gd_obj + "\n");

    write_raw(f.path, "[]");
    audi::save_object(f.path, gd_obj, audi::object_kind::gdual);
    BOOST_CHECK_EQUAL(audi::read_text(f.path), "[\n" + gd_obj + "\n]\n");
}

BOOST_AUTO_TEST_CASE(save_object_appends_to_objects_and_arrays)
{
    const std::string gd_obj = R"({"variables": [], "order": 0, "terms": []})";
    temp_file f("audi_obj_append.json");

    audi::save_object(f.path, gd_obj, audi::object_kind::gdual);
    audi::save_object(f.path, gd_obj, audi::object_kind::gdual); // one object becomes an array of two
    std::string text = audi::read_text(f.path);
    BOOST_CHECK_EQUAL(text.front(), '[');
    BOOST_CHECK_EQUAL(count_occurrences(text, "\"variables\""), 2u);

    audi::save_object(f.path, gd_obj, audi::object_kind::gdual); // array: append
    BOOST_CHECK_EQUAL(count_occurrences(audi::read_text(f.path), "\"variables\""), 3u);
}

BOOST_AUTO_TEST_CASE(save_object_refuses_mixed_and_invalid_files)
{
    const std::string gd_obj = R"({"variables": [], "order": 0, "terms": []})";
    const std::string tm_obj
        = R"({"variables": [], "order": 0, "expansion_point": {}, "domain": {}, "remainder_bound": [0, 0], "terms": []})";

    temp_file g("audi_obj_mixed_gd.json");
    audi::save_object(g.path, gd_obj, audi::object_kind::gdual);
    BOOST_CHECK_THROW(audi::save_object(g.path, tm_obj, audi::object_kind::taylor_model), std::runtime_error);

    temp_file t("audi_obj_mixed_tm.json");
    audi::save_object(t.path, tm_obj, audi::object_kind::taylor_model);
    BOOST_CHECK_THROW(audi::save_object(t.path, gd_obj, audi::object_kind::gdual), std::runtime_error);

    temp_file bad("audi_obj_bad.json");
    write_raw(bad.path, "hello");
    BOOST_CHECK_THROW(audi::save_object(bad.path, gd_obj, audi::object_kind::gdual), std::runtime_error);
    write_raw(bad.path, "[{");
    BOOST_CHECK_THROW(audi::save_object(bad.path, gd_obj, audi::object_kind::gdual), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(single_save_refuses_matrix_file)
{
    temp_file g("audi_refuse_matrix_gd.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(gd_matrix{{x, x}, {x, x}}, g.path);
    BOOST_CHECK_THROW(audi::save(x, g.path), std::runtime_error);

    temp_file t("audi_refuse_matrix_tm.json");
    audi::save(tm_matrix{{make_tm("x", 1.0, 1)}}, t.path);
    BOOST_CHECK_THROW(audi::save(make_tm("x", 1.0, 1), t.path), std::runtime_error);
}

// ---------- sorted_symbols, writing ----------

BOOST_AUTO_TEST_CASE(sorted_symbols_are_sorted)
{
    audi::gdual<double> z(1.0, "z", 1), a(1.0, "a", 1);
    auto syms = audi::sorted_symbols(z * a);
    BOOST_REQUIRE_EQUAL(syms.size(), 2u);
    BOOST_CHECK_EQUAL(syms[0], "a");
    BOOST_CHECK_EQUAL(syms[1], "z");
}

BOOST_AUTO_TEST_CASE(write_variables_order_and_terms_text)
{
    audi::gdual<double> x(1.0, "x", 1);
    auto vars = audi::sorted_symbols(x);

    std::ostringstream vo;
    audi::write_variables_order(vo, x, vars);
    BOOST_CHECK_EQUAL(vo.str(), R"("variables": ["x"], "order": 1, )");

    std::ostringstream to;
    audi::write_terms(to, x, vars);
    BOOST_CHECK_EQUAL(to.str(), R"("terms": [{"coeff": 1, "exp": {}}, {"coeff": 1, "exp": {"x": 1}}])");

    audi::gdual<double> zero = x * 0.0;
    std::ostringstream zo;
    audi::write_terms(zo, zero, audi::sorted_symbols(zero));
    BOOST_CHECK_EQUAL(zo.str(), R"("terms": [])");

    audi::gdual<double> constant(3.5);
    std::ostringstream co;
    audi::write_terms(co, constant, audi::sorted_symbols(constant));
    BOOST_CHECK_EQUAL(co.str(), R"("terms": [{"coeff": 3.5, "exp": {}}])");
}

BOOST_AUTO_TEST_CASE(to_json_matches_save)
{
    temp_file f("audi_to_json.json");
    audi::gdual<double> x(1.0, "x", 2);
    audi::save(x, f.path);
    BOOST_CHECK_EQUAL(audi::read_text(f.path), audi::to_json(x) + "\n");
}

// ---------- reading ----------

BOOST_AUTO_TEST_CASE(read_interval_bounds)
{
    std::string ok = "[1.5, 2.5]";
    audi::json_reader r(ok);
    int_d i = audi::read_interval(r);
    BOOST_CHECK_EQUAL(i.lower(), 1.5);
    BOOST_CHECK_EQUAL(i.upper(), 2.5);

    std::string one = "[1]";
    audi::json_reader r1(one);
    BOOST_CHECK_THROW(audi::read_interval(r1), std::runtime_error);

    std::string three = "[1, 2, 3]";
    audi::json_reader r3(three);
    BOOST_CHECK_THROW(audi::read_interval(r3), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(read_terms_parses_coeffs_and_exponents)
{
    std::string text = R"([{"coeff": 2.5, "exp": {"x": 2}}, {"coeff": -1, "exp": {}}])";
    audi::json_reader r(text);
    std::vector<audi::json_term> terms;
    audi::read_terms(r, terms);
    BOOST_REQUIRE_EQUAL(terms.size(), 2u);
    BOOST_CHECK_EQUAL(terms[0].coeff, 2.5);
    BOOST_REQUIRE_EQUAL(terms[0].exp.size(), 1u);
    BOOST_CHECK_EQUAL(terms[0].exp[0].first, "x");
    BOOST_CHECK_EQUAL(terms[0].exp[0].second, 2u);
    BOOST_CHECK(terms[1].exp.empty());

    std::string bad = R"([{"coeff": 1, "exp": {}, "other": 0}])";
    audi::json_reader rb(bad);
    std::vector<audi::json_term> none;
    BOOST_CHECK_THROW(audi::read_terms(rb, none), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(build_gdual_from_terms)
{
    std::vector<audi::json_term> terms(2);
    terms[0].coeff = 1.0;
    terms[0].exp = {{"x", 1u}, {"y", 1u}};
    terms[1].coeff = 3.0;

    auto g = audi::build_gdual<double>({"x", "y"}, 2u, terms);
    audi::gdual<double> x(0.0, "x", 2), y(0.0, "y", 2);
    BOOST_CHECK(g == x * y + 3.0);
    BOOST_CHECK_EQUAL(g.get_order(), 2u);

    auto constant = audi::build_gdual<double>({}, 0u, {audi::json_term{4.0, {}}});
    BOOST_CHECK_EQUAL(constant.constant_cf(), 4.0);

    std::vector<audi::json_term> bad(1);
    bad[0].coeff = 1.0;
    bad[0].exp = {{"x", 3u}};
    BOOST_CHECK_THROW(audi::build_gdual<double>({"x"}, 2u, bad), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(parse_gdual_from_reader)
{
    std::string text = R"({"variables": ["x"], "order": 1, "terms": [{"coeff": 2, "exp": {"x": 1}}]})";
    audi::json_reader r(text);
    audi::gdual<double> g = audi::parse_gdual<double>(r);
    audi::gdual<double> x(0.0, "x", 1);
    BOOST_CHECK(g == x * 2.0);
    BOOST_CHECK_EQUAL(r.p, text.size()); // reader is left after the object
}

BOOST_AUTO_TEST_CASE(parse_taylor_model_from_reader)
{
    std::string text
        = R"({"variables": ["x"], "order": 2, "expansion_point": {"x": 1}, "domain": {"x": [0.9, 1.1]}, "remainder_bound": [-1e-7, 1e-7], "terms": [{"coeff": 1, "exp": {"x": 1}}]})";
    audi::json_reader r(text);
    audi::taylor_model tm = audi::parse_taylor_model(r);
    BOOST_CHECK_EQUAL(tm.get_order(), 2u);
    BOOST_CHECK_EQUAL(tm.get_dom().at("x").lower(), 0.9);
    BOOST_CHECK_EQUAL(tm.get_rem().upper(), 1e-7);
    BOOST_CHECK_EQUAL(r.p, text.size());
}

BOOST_AUTO_TEST_CASE(parse_list_objects_and_arrays)
{
    const std::string obj = R"({"variables": ["x"], "order": 1, "terms": [{"coeff": 1, "exp": {"x": 1}}]})";
    auto parse = [](audi::json_reader &r) { return audi::parse_gdual<double>(r); };

    BOOST_CHECK(audi::parse_list<audi::gdual<double>>("   \n", parse).empty());
    BOOST_CHECK_EQUAL(audi::parse_list<audi::gdual<double>>(obj, parse).size(), 1u);
    BOOST_CHECK_EQUAL(audi::parse_list<audi::gdual<double>>("[" + obj + ", " + obj + "]", parse).size(), 2u);
    BOOST_CHECK_EQUAL(audi::parse_list<audi::gdual<double>>("[]", parse).size(), 0u);
}

BOOST_AUTO_TEST_CASE(parse_matrix_blank_and_ragged)
{
    auto parse = [](audi::json_reader &r) { return audi::parse_gdual<double>(r); };
    BOOST_CHECK(audi::parse_matrix<audi::gdual<double>>("  \n", parse).empty());

    audi::gdual<double> x(1.0, "x", 1);
    const std::string obj = audi::to_json(x);
    const std::string ragged = "[[" + obj + ", " + obj + "], [" + obj + "]]";
    BOOST_CHECK_THROW(audi::parse_matrix<audi::gdual<double>>(ragged, parse), std::runtime_error);
}

// ---------- gdual save / load ----------

BOOST_AUTO_TEST_CASE(gdual_save_writes_documented_format)
{
    temp_file f("audi_gd_format.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(x, f.path);
    BOOST_CHECK_EQUAL(
        audi::read_text(f.path),
        R"({"variables": ["x"], "order": 1, "terms": [{"coeff": 1, "exp": {}}, {"coeff": 1, "exp": {"x": 1}}]})"
        "\n");
}

BOOST_AUTO_TEST_CASE(gdual_save_load_round_trip)
{
    temp_file f("audi_gd_round_trip.json");
    audi::gdual<double> x(1.0, "x", 3), y(2.0, "y", 3);
    audi::gdual<double> g = x * y + x * x - 0.5;

    audi::save(g, f.path);
    audi::gdual<double> loaded = audi::load_gdual<double>(f.path);
    BOOST_CHECK(loaded == g);
    BOOST_CHECK_EQUAL(loaded.get_order(), g.get_order());
}

BOOST_AUTO_TEST_CASE(gdual_save_load_precision_constant_and_zero)
{
    temp_file p("audi_gd_precision.json");
    audi::gdual<double> tenth(0.1, "x", 1);
    audi::save(tenth, p.path);
    BOOST_CHECK_EQUAL(audi::load_gdual<double>(p.path).constant_cf(), 0.1);

    temp_file c("audi_gd_constant.json");
    audi::gdual<double> constant(3.5);
    audi::save(constant, c.path);
    BOOST_CHECK(audi::load_gdual<double>(c.path) == constant);

    temp_file z("audi_gd_zero.json");
    audi::gdual<double> x(1.0, "x", 2);
    audi::gdual<double> zero = x * 0.0;
    audi::save(zero, z.path);
    BOOST_CHECK(audi::load_gdual<double>(z.path) == zero);
}

BOOST_AUTO_TEST_CASE(gdual_save_writes_sorted_variables)
{
    temp_file f("audi_gd_sorted.json");
    audi::gdual<double> y(1.0, "y", 1), x(1.0, "x", 1);
    audi::save(y * x, f.path);
    BOOST_CHECK(audi::read_text(f.path).find("\"variables\": [\"x\", \"y\"]") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(gdual_save_appends_and_refuses_taylor_files)
{
    temp_file f("audi_gd_append.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(x, f.path);
    audi::save(x * x, f.path);

    auto loaded = audi::load_gdual_vector<double>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), 2u);
    BOOST_CHECK(loaded[0] == x);
    BOOST_CHECK(loaded[1] == x * x);

    BOOST_CHECK_THROW(audi::save(make_tm("x", 1.0, 1), f.path), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(gdual_load_errors)
{
    temp_file f("audi_gd_errors.json");
    BOOST_CHECK_THROW(audi::load_gdual<double>(f.path), std::runtime_error); // missing file

    write_raw(f.path, R"({"variables": ["x"], "order": 2, "terms": [{"coeff": 1, "exp": {"y": 1}}]})");
    BOOST_CHECK_THROW(audi::load_gdual<double>(f.path), std::runtime_error); // unknown variable

    write_raw(f.path, R"({"variables": ["x"], "order": 1, "terms": [{"coeff": 1, "exp": {"x": 2}}]})");
    BOOST_CHECK_THROW(audi::load_gdual<double>(f.path), std::runtime_error); // degree above order

    write_raw(f.path, R"({"variables": ["x"], "order": 1, "terms": [], "extra": 0})");
    BOOST_CHECK_THROW(audi::load_gdual<double>(f.path), std::runtime_error); // unknown key
}

// ---------- taylor_model save / load ----------

BOOST_AUTO_TEST_CASE(taylor_model_save_writes_expected_members)
{
    temp_file f("audi_tm_format.json");
    audi::save(make_tm_xy(), f.path);
    const std::string text = audi::read_text(f.path);
    BOOST_CHECK(text.find("\"expansion_point\": {\"x\": 1, \"y\": 2}, ") != std::string::npos);
    BOOST_CHECK(text.find("\"domain\": {\"x\": [") != std::string::npos);
    BOOST_CHECK(text.find("\"remainder_bound\": [") != std::string::npos);
    BOOST_CHECK(text.find("\"terms\": [") != std::string::npos);
}

BOOST_AUTO_TEST_CASE(taylor_model_save_load_round_trip)
{
    temp_file f("audi_tm_round_trip.json");
    audi::taylor_model tm = make_tm_xy();

    audi::save(tm, f.path);
    audi::taylor_model loaded = audi::load_taylor_model(f.path);

    BOOST_CHECK(loaded == tm);
    BOOST_CHECK_EQUAL(loaded.get_order(), tm.get_order());
    BOOST_CHECK_EQUAL(loaded.get_exp().at("x"), 1.0);
    BOOST_CHECK_EQUAL(loaded.get_exp().at("y"), 2.0);
    BOOST_CHECK_EQUAL(loaded.get_dom().at("y").lower(), tm.get_dom().at("y").lower());
    BOOST_CHECK_EQUAL(loaded.get_dom().at("y").upper(), tm.get_dom().at("y").upper());
    BOOST_CHECK_EQUAL(loaded.get_rem().lower(), tm.get_rem().lower());
    BOOST_CHECK_EQUAL(loaded.get_rem().upper(), tm.get_rem().upper());
}

BOOST_AUTO_TEST_CASE(taylor_model_load_errors)
{
    temp_file f("audi_tm_errors.json");
    BOOST_CHECK_THROW(audi::load_taylor_model(f.path), std::runtime_error); // missing file

    audi::save(make_tm("x", 1.0, 2), f.path);
    BOOST_CHECK_THROW(audi::load_gdual<double>(f.path), std::runtime_error); // taylor file is not a gdual

    write_raw(
        f.path,
        R"({"variables": ["x"], "order": 1, "expansion_point": {"x": 1}, "domain": {"x": [0.9]}, "remainder_bound": [0, 0], "terms": []})");
    BOOST_CHECK_THROW(audi::load_taylor_model(f.path), std::runtime_error); // domain needs two numbers

    write_raw(f.path, R"({"variables": [], "order": 0, "bogus": 1})");
    BOOST_CHECK_THROW(audi::load_taylor_model(f.path), std::runtime_error); // unknown key
}

// ---------- vectors and matrices ----------

BOOST_AUTO_TEST_CASE(save_load_gdual_vector)
{
    temp_file f("audi_gd_vec.json");
    audi::gdual<double> x(1.0, "x", 2), y(2.0, "y", 1);
    std::vector<audi::gdual<double>> v = {x, x * x, y};

    audi::save_vector(v, f.path);
    auto loaded = audi::load_gdual_vector<double>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        BOOST_CHECK(loaded[i] == v[i]);
}

BOOST_AUTO_TEST_CASE(save_load_taylor_vector_and_single_object)
{
    temp_file f("audi_tm_vec.json");
    std::vector<audi::taylor_model> v = {make_tm("x", 1.0, 2), make_tm("x", 2.0, 3), make_tm_xy()};

    audi::save_vector(v, f.path);
    auto loaded = audi::load_taylor_vector(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        BOOST_CHECK(loaded[i] == v[i]);

    // A file written by a single save also loads as a one-element vector.
    temp_file single("audi_tm_single.json");
    audi::save(v[0], single.path);
    BOOST_CHECK_EQUAL(audi::load_taylor_vector(single.path).size(), 1u);
}

BOOST_AUTO_TEST_CASE(save_load_gdual_matrix)
{
    temp_file f("audi_gd_mat.json");
    audi::gdual<double> x(1.0, "x", 2);
    gd_matrix m = {{x, x * x, x * x * x}, {x + 1.0, x - 1.0, x * 2.0}};

    audi::save_matrix(m, f.path);
    check_matrix_equal(m, audi::load_gdual_matrix<double>(f.path));
    BOOST_CHECK(audi::detect_file_type(f.path) == audi::file_type::gdual_matrix);

    std::vector<std::vector<audi::gdual<double>>> ragged = {{x, x}, {x}};
    BOOST_CHECK_THROW(audi::save_matrix(ragged, f.path), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(save_load_taylor_matrix)
{
    temp_file f("audi_tm_mat.json");
    audi::taylor_model a = make_tm("x", 1.0, 2), b = make_tm_xy();
    tm_matrix m = {{a, b}, {b, a}};

    audi::save_matrix(m, f.path);
    check_matrix_equal(m, audi::load_taylor_matrix(f.path));
    BOOST_CHECK(audi::detect_file_type(f.path) == audi::file_type::taylor_matrix);
}

BOOST_AUTO_TEST_CASE(save_load_empty_containers)
{
    temp_file f("audi_empty_containers.json");

    audi::save_vector(std::vector<audi::taylor_model>{}, f.path);
    BOOST_CHECK(audi::load_taylor_vector(f.path).empty());

    audi::save_matrix(std::vector<std::vector<audi::gdual<double>>>{}, f.path);
    BOOST_CHECK(audi::load_gdual_matrix<double>(f.path).empty());
}

BOOST_AUTO_TEST_CASE(vector_load_errors)
{
    temp_file f("audi_vec_errors.json");
    BOOST_CHECK_THROW(audi::load_gdual_vector<double>(f.path), std::runtime_error); // missing file

    write_raw(f.path, "[1]"); // elements must be objects
    BOOST_CHECK_THROW(audi::load_gdual_vector<double>(f.path), std::runtime_error);

    write_raw(f.path, "[{"); // truncated
    BOOST_CHECK_THROW(audi::load_gdual_vector<double>(f.path), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(matrix_load_rejects_ragged_file)
{
    temp_file f("audi_ragged_load.json");
    audi::gdual<double> x(1.0, "x", 1);
    const std::string obj = audi::to_json(x);
    write_raw(f.path, "[\n  [" + obj + ", " + obj + "],\n  [" + obj + "]\n]\n");
    BOOST_CHECK_THROW(audi::load_gdual_matrix<double>(f.path), std::runtime_error);
    BOOST_CHECK_THROW(audi::load<gd_matrix>(f.path), std::runtime_error);
}

// ---------- detect_file_type ----------

BOOST_AUTO_TEST_CASE(detect_file_type_for_each_shape)
{
    audi::gdual<double> x(1.0, "x", 1);
    audi::taylor_model tm = make_tm("x", 1.0, 1);

    temp_file g("audi_detect_gd.json");
    audi::save(x, g.path);
    BOOST_CHECK(audi::detect_file_type(g.path) == audi::file_type::gdual);

    temp_file t("audi_detect_tm.json");
    audi::save(tm, t.path);
    BOOST_CHECK(audi::detect_file_type(t.path) == audi::file_type::taylor_model);

    temp_file gv("audi_detect_gv.json");
    gd_list gl = {x, x};
    audi::save(gl, gv.path);
    BOOST_CHECK(audi::detect_file_type(gv.path) == audi::file_type::gdual_vector);

    temp_file tv("audi_detect_tv.json");
    tm_list tl = {tm, tm};
    audi::save(tl, tv.path);
    BOOST_CHECK(audi::detect_file_type(tv.path) == audi::file_type::taylor_vector);

    temp_file gm("audi_detect_gm.json");
    gd_matrix gmat = {{x, x}, {x, x}};
    audi::save(gmat, gm.path);
    BOOST_CHECK(audi::detect_file_type(gm.path) == audi::file_type::gdual_matrix);

    temp_file tmat("audi_detect_tmat.json");
    tm_matrix tmm = {{tm}, {tm}};
    audi::save(tmm, tmat.path);
    BOOST_CHECK(audi::detect_file_type(tmat.path) == audi::file_type::taylor_matrix);

    temp_file e("audi_detect_empty.json");
    audi::save(gd_list{}, e.path);
    BOOST_CHECK(audi::detect_file_type(e.path) == audi::file_type::empty);
}

BOOST_AUTO_TEST_CASE(detect_file_type_rejects_non_json)
{
    temp_file f("audi_detect_bad.json");
    write_raw(f.path, "hello");
    BOOST_CHECK_THROW(audi::detect_file_type(f.path), std::runtime_error);

    write_raw(f.path, "[");
    BOOST_CHECK_THROW(audi::detect_file_type(f.path), std::runtime_error);
}

// ---------- unified save / load entry points ----------

BOOST_AUTO_TEST_CASE(unified_single_gdual_and_taylor_round_trip)
{
    temp_file g("audi_u_single_gd.json");
    audi::gdual<double> x(1.0, "x", 3), y(2.0, "y", 3);
    audi::gdual<double> poly = x * y - 0.5;
    audi::save(poly, g.path);
    BOOST_CHECK(audi::load<audi::gdual<double>>(g.path) == poly);

    temp_file t("audi_u_single_tm.json");
    audi::taylor_model tm = make_tm_xy();
    audi::save(tm, t.path);
    audi::taylor_model loaded = audi::load<audi::taylor_model>(t.path);
    BOOST_CHECK(loaded == tm);
    BOOST_CHECK_EQUAL(loaded.get_rem().lower(), tm.get_rem().lower());
    BOOST_CHECK_EQUAL(loaded.get_rem().upper(), tm.get_rem().upper());
}

BOOST_AUTO_TEST_CASE(unified_single_save_appends)
{
    temp_file f("audi_u_append.json");
    audi::gdual<double> x(1.0, "x", 2);
    audi::save(x, f.path);
    audi::save(x * x, f.path);
    audi::save(x * x * x, f.path);

    gd_list loaded = audi::load<gd_list>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), 3u);
    BOOST_CHECK(loaded[0] == x);
    BOOST_CHECK(loaded[1] == x * x);
    BOOST_CHECK(loaded[2] == x * x * x);
}

BOOST_AUTO_TEST_CASE(unified_list_save_replaces_contents)
{
    temp_file f("audi_u_replace.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(x, f.path);
    audi::save(x, f.path); // file now holds two objects

    gd_list v = {x * 2.0, x * 3.0};
    audi::save(v, f.path);
    gd_list loaded = audi::load<gd_list>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), 2u);
    BOOST_CHECK(loaded[0] == v[0]);
    BOOST_CHECK(loaded[1] == v[1]);

    // A list save also replaces a file that holds the other kind of object.
    audi::save(tm_list{make_tm("x", 1.0, 1)}, f.path);
    BOOST_CHECK_EQUAL(audi::load<tm_list>(f.path).size(), 1u);
}

BOOST_AUTO_TEST_CASE(unified_vector_round_trip)
{
    temp_file g("audi_u_gd_vec.json");
    audi::gdual<double> x(1.0, "x", 2);
    gd_list gv = {x, x * x, x + 1.0};
    audi::save(gv, g.path);
    gd_list gl = audi::load<gd_list>(g.path);
    BOOST_REQUIRE_EQUAL(gl.size(), gv.size());
    for (std::size_t i = 0; i < gv.size(); ++i)
        BOOST_CHECK(gl[i] == gv[i]);

    temp_file t("audi_u_tm_vec.json");
    tm_list tv = {make_tm("x", 1.0, 2), make_tm_xy()};
    audi::save(tv, t.path);
    tm_list tl = audi::load<tm_list>(t.path);
    BOOST_REQUIRE_EQUAL(tl.size(), tv.size());
    for (std::size_t i = 0; i < tv.size(); ++i)
        BOOST_CHECK(tl[i] == tv[i]);
}

BOOST_AUTO_TEST_CASE(unified_matrix_round_trip)
{
    temp_file g("audi_u_gd_mat.json");
    audi::gdual<double> x(1.0, "x", 2);
    gd_matrix gm = {{x, x * x, x * x * x}, {x + 1.0, x - 1.0, x * 2.0}};
    audi::save(gm, g.path);
    check_matrix_equal(gm, audi::load<gd_matrix>(g.path));

    temp_file t("audi_u_tm_mat.json");
    audi::taylor_model a = make_tm("x", 1.0, 2), b = make_tm_xy();
    tm_matrix tmm = {{a, b}, {b, a}};
    audi::save(tmm, t.path);
    check_matrix_equal(tmm, audi::load<tm_matrix>(t.path));
}

BOOST_AUTO_TEST_CASE(unified_matrix_shape_comes_from_file)
{
    temp_file f("audi_u_shape.json");
    audi::gdual<double> x(1.0, "x", 1);
    gd_matrix m = {{x, x}, {x, x}, {x, x}}; // 3 x 2
    audi::save(m, f.path);

    gd_matrix loaded = audi::load<gd_matrix>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), 3u);
    BOOST_CHECK_EQUAL(loaded[0].size(), 2u);
}

BOOST_AUTO_TEST_CASE(unified_empty_matrix_and_list)
{
    temp_file f("audi_u_empty.json");
    audi::save(gd_matrix{}, f.path);
    BOOST_CHECK(audi::load<gd_matrix>(f.path).empty());

    audi::save(tm_list{}, f.path);
    BOOST_CHECK(audi::load<tm_list>(f.path).empty());
}

BOOST_AUTO_TEST_CASE(unified_ragged_matrix_is_rejected_before_writing)
{
    temp_file f("audi_u_ragged.json");
    audi::gdual<double> x(1.0, "x", 1);
    gd_matrix ragged = {{x, x}, {x}};
    BOOST_CHECK_THROW(audi::save(ragged, f.path), std::invalid_argument);
    BOOST_CHECK(!std::filesystem::exists(f.path));
}

BOOST_AUTO_TEST_CASE(unified_single_file_loads_as_one_element_list)
{
    temp_file f("audi_u_single_as_list.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(x, f.path);

    gd_list loaded = audi::load<gd_list>(f.path);
    BOOST_REQUIRE_EQUAL(loaded.size(), 1u);
    BOOST_CHECK(loaded[0] == x);
}

BOOST_AUTO_TEST_CASE(unified_single_load_rejects_list_file)
{
    temp_file f("audi_u_list_as_single.json");
    audi::gdual<double> x(1.0, "x", 1);
    audi::save(gd_list{x, x * x}, f.path);
    BOOST_CHECK_THROW(audi::load<audi::gdual<double>>(f.path), std::runtime_error);
    BOOST_CHECK_THROW(audi::load<audi::taylor_model>(f.path), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(unified_load_rejects_wrong_kind)
{
    temp_file f("audi_u_wrong_kind.json");
    audi::save(make_tm("x", 1.0, 1), f.path);
    BOOST_CHECK_THROW(audi::load<audi::gdual<double>>(f.path), std::runtime_error);
    BOOST_CHECK_THROW(audi::load<gd_list>(f.path), std::runtime_error);

    audi::gdual<double> x(1.0, "x", 1);
    BOOST_CHECK_THROW(audi::save(x, f.path), std::runtime_error); // a gdual cannot be added to a Taylor file
}
