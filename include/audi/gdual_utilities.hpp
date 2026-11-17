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

#ifndef AUDI_GD_UTILS_HPP
#define AUDI_GD_UTILS_HPP

#include <boost/numeric/interval.hpp>
#include <boost/numeric/interval/utility.hpp>
#include <unordered_map>
#include <audi/gdual.hpp>

/// Root namespace for AuDi symbols
namespace audi
{

/// Increase the order of a gdual polynomial
/**
 * Constructs a new gdual with the specified higher order and substitutes
 * the given polynomial into it. This effectively increases the truncation
 * order of the input gdual.
 *
 * @tparam T the coefficient type of the gdual
 * @param poly the input gdual polynomial
 * @param new_order the new truncation order to assign
 *
 * @return a gdual polynomial with the specified higher order
 */
template <typename T>
static audi::gdual<T> get_increased_order(const audi::gdual<T> &poly, unsigned int new_order)
{
    // Create a dummy polynomial with a higher order
    audi::gdual<T> temp(0.0, "temp", new_order);

    // Substitute poly into temp
    return temp.subs("dtemp", poly);
}

} // end of namespace audi

#endif
