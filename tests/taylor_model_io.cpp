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
#define BOOST_TEST_MODULE taylor_models_test

#include <boost/math/constants/constants.hpp>
#include <boost/numeric/interval.hpp>
#include <boost/numeric/interval/utility.hpp>
#include <boost/test/unit_test.hpp>
#include <boost/test/unit_test_suite.hpp>

#include <stdexcept>
#include <vector>

#include "helpers.hpp"
#include <audi/audi.hpp>
#include <audi/io.hpp>
#include <audi/taylor_model.hpp>
#include <audi/taylor_model_io.hpp>

// using int_d = boost::numeric::interval<double>;
using int_d = boost::numeric::interval<
    double, boost::numeric::interval_lib::policies<
                boost::numeric::interval_lib::save_state<boost::numeric::interval_lib::rounded_transc_std<double>>,
                boost::numeric::interval_lib::checking_no_nan<double>>>;
using var_map_d = std::unordered_map<std::string, double>;
using var_map_i = std::unordered_map<std::string, int_d>;

BOOST_AUTO_TEST_CASE(save_load_round_trip)
{
    const int order = 2;

    std::string var = "x1";
    int_d rem(0.0, 0.0);
    var_map_d exp = {{var, 1.0}};
    var_map_i dom = {{var, int_d(0.975, 1.025)}};
    audi::gdual<double> x1(exp[var], var, order);
    audi::taylor_model tm_x1(x1, rem, exp, dom);

    const std::string gd_file = "save_load_round_trip_gd.json";
    const std::string tm_file = "save_load_round_trip_tm.json";

    audi::save(x1, gd_file);
    audi::gdual<double> gd_loaded = audi::load_gdual<double>(gd_file);
    BOOST_CHECK(gd_loaded == x1);

    audi::save(tm_x1, tm_file);
    audi::taylor_model tm_loaded = audi::load_taylor_model(tm_file);
    BOOST_CHECK(tm_loaded == tm_x1);

    std::remove(gd_file.c_str());
    std::remove(tm_file.c_str());
}
