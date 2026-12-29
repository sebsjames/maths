// -*- C++ -*-
/*!
 * This file is part of sebsjames/maths, a library of maths code for modern C++
 *
 * See https://github.com/sebsjames/maths
 *
 * \file
 * \brief An N dimensional vector class template which derives from std::array.
 *
 * \author Seb James (with thanks to Konrad Rudolph and Miguel Avila for code review)
 * \date April 2020
 */
module;

#include <cstdint>
#include <cmath>
#include <array>
#include <iostream>
#include <string>
#include <sstream>
#include <type_traits>
#include <numeric>
#include <limits>
#include <iomanip>
#include <algorithm>
#include <functional>
#include <cstddef>
#include <complex>

export module sm.vec;

import sm.trait_tests;
import sm.random;
import sm.constexpr_math;
export import sm.interval;

namespace sm
{
    /*
     * This is a workaround for an issue that shows up in GCC but not in Clang.
     *
     * vec<F> may have F = std::complex<T> (e.g. from sm::mat::eigenvector). Arithmetic on F in our
     * templates is a dependent operator expression, so GCC (15, 16 and trunk) does not keep
     * std::operator/ etc. from the global module fragment as reachable, and then fails to find them
     * when the template is instantiated in a TU that imports this module but does not include
     * <complex>. These (non-exported) using-declarations make the std operators visible from within
     * namespace sm at template definition time.
     */
    using std::operator+;
    using std::operator-;
    using std::operator*;
    using std::operator/;
    using std::operator==;

    /*!
     * \brief N-D vector class
     *
     * An N dimensional vector class template which derives from std::array. vec
     * components are of scalar type S. It is anticipated that S will be set either to
     * floating point scalar types such as float or double, or to integer scalar types
     * such as std::int32_t, long long int and so on. Thus, a typical (and in fact, the default)
     * signature would be:
     *
     * vec<float, 3> v;
     *
     * The class inherits std:array's fixed-size array of memory for storing the
     * components of the vector. It adds numerous methods which allow objects of type
     * vec to have arithmetic operations applied to them, either scalar (add a scalar
     * to all elements; divide all elements by a scalar, etc) or vector (including dot
     * and cross products, normalization and so on.
     *
     * Because sm::vec extends std::array, it works best when compiled with a
     * c++-17 compiler (although it can be compiled with a c++-11 compiler). This is
     * because std::array is an 'aggregate class' with no user-provided constructors,
     * and sm::vec does not add any of its own constructors. Prior to c++-17,
     * aggregate classes were not permitted to have base classes. So, if you want to do:
     *
     * vec<float, 3> v = { 1.0f , 1.0f, 1.0f };
     *
     * You need c++-17. Otherwise, restrict your client code to doing:
     *
     * vec<float, 3> v;
     * v[0] = 1.0f; v[1] = 1.0f; v[2] = 1.0f;
     */
    export template <typename S, std::size_t N> struct vec;

    /*!
     * Template friendly mechanism to overload the stream operator.
     *
     * Note forward declaration of the vec template class and this template for
     * stream operator overloading. Example adapted from
     * https://stackoverflow.com/questions/4660123
     */
    export template <typename S, std::size_t N> std::ostream& operator<< (std::ostream&, const vec<S, N>&);

    export template <typename S=float, std::size_t N=3>
    struct vec
    {
        // The data itself is held in a member array
        std::array<S, N> data; // maybe make this arr to be like sm::mat?

        // Our vec needs size and empty methods to behave like an std::array
        constexpr std::size_t size() const { return N; }
        constexpr bool empty() const { return N == 0; }

        // It needs iterators
        typedef std::array<S, N>::iterator iterator;
        typedef std::array<S, N>::const_iterator const_iterator;
        constexpr iterator begin() { return this->data.begin(); }
        constexpr iterator end() { return this->data.end(); }
        constexpr const_iterator cbegin() const { return this->data.cbegin(); }
        constexpr const_iterator cend() const { return this->data.cend(); }

        // The at() method
        S at (const std::size_t idx) const { return this->data.at (idx); }

        // It needs an array operator
        //! Access elements of the underlying array (returns ref, so not const)
        constexpr S& operator[] (const std::size_t idx) noexcept { return this->data[idx]; }
        //! Access elements of the underlying array with const promise
        constexpr S operator[] (const std::size_t idx) const noexcept { return this->data[idx]; }

        //! \return the first component of the vector
        template <std::size_t Ny = N> requires (Ny > 0)
        constexpr S x() const noexcept { return this->data[0]; }
        //! \return the second component of the vector
        template <std::size_t Ny = N> requires (Ny > 1)
        constexpr S y() const noexcept { return this->data[1]; }
        //! \return the third component of the vector
        template <std::size_t Ny = N> requires (Ny > 2)
        constexpr S z() const noexcept { return this->data[2]; }
        //! \return the fourth component of the vector
        template <std::size_t Ny = N> requires (Ny > 3)
        constexpr S w() const noexcept { return this->data[3]; }

        // Unit x vector
        template <std::size_t Ny = N> requires (Ny > 0)
        static constexpr vec<S, Ny> ux() { return vec<S, Ny>{ S{1} }; }

        // Unit y vector
        template <std::size_t Ny = N> requires (Ny > 1)
        static constexpr vec<S, Ny> uy() { return vec<S, Ny>{ S{0}, S{1} }; }

        // Unit z vector
        template <std::size_t Ny = N> requires (Ny > 2)
        static constexpr vec<S, Ny> uz() { return vec<S, Ny>{ S{0}, S{0}, S{1} }; }

        // Unit vector in the Dim dimension. For example, u<0>() and ux() are equivalent
        template <std::size_t Dim, std::size_t Ny = N>
        static constexpr vec<S, Ny> u()
        {
            vec<S, Ny> unit = {};
            unit[Dim] = S{1};
            return unit;
        }

        // Another unit vector, but this one takes dim as an argument
        template <std::size_t Ny = N>
        static constexpr vec<S, Ny> u (const std::size_t dim)
        {
            vec<S, Ny> unit = {};
            unit[dim] = S{1};
            return unit;
        }

        //! Set data members from an std::vector
        template <typename Sy=S>
        void set_from (const std::vector<Sy>& vec) noexcept
        {
            std::size_t n = std::min (N, vec.size());
            for (std::size_t i = 0; i < n; ++i) { this->data[i] = vec[i]; }
        }

        //! Set data members from an array the of same size and type.
        template <typename Sy=S>
        constexpr void set_from (const std::array<Sy, N>& ar) noexcept
        {
            for (std::size_t i = 0; i < N; ++i) { this->data[i] = ar[i]; }
        }

        /*!
         * Set the data members of this vec from the passed in, larger array, \a ar,
         * ignoring the last element of \a ar. Used when working with 4D vectors in
         * graphics applications involving 4x4 transform matrices.
         */
        template <typename Sy=S>
        constexpr void set_from (const std::array<Sy, (N+1)>& ar) noexcept
        {
            for (std::size_t i = 0; i < N; ++i) { this->data[i] = ar[i]; }
        }

        /*!
         * Set the data members of this vec from the passed in, smaller array, \a ar,
         * ignoring the last element of this vector (which is set to 0). Used when
         * working with 2D vectors that you want to visualise in a 3D environment with
         * z set to 0.
         */
        template <typename Sy=S>
        constexpr void set_from (const std::array<Sy, (N-1)>& ar) noexcept
        {
            for (std::size_t i = 0; i < N-1; ++i) { this->data[i] = ar[i]; }
            this->data[N-1] = S{0};
        }

        /*!
         * Set an N D vec from an N+1 D vec. Intended to convert 4D vectors (that
         * have been operated on by 4x4 matrices) into 3D vectors.
         */
        template <typename Sy=S>
        constexpr void set_from (const vec<Sy, (N+1)>& v) noexcept
        {
            for (std::size_t i = 0; i < N; ++i) { this->data[i] = v[i]; }
        }

        //! Set an N D vec from an (N-1) D vec.
        template <typename Sy=S>
        constexpr void set_from (const vec<Sy, (N-1)>& v) noexcept
        {
            for (std::size_t i = 0; i < N-1; ++i) { this->data[i] = v[i]; }
            this->data[N-1] = S{0};
        }

        //! Set all elements from the value type v
        template <typename Sy=S>
        constexpr void set_from (const Sy& v) noexcept { std::fill (this->data.begin(), this->data.end(), v); }

        /*!
         * Set from a tokenized string (commas by default). Works for simple types S
         *
         * This function throws exceptions, which may originate from std::stof (and friends) due to
         * bad input. For example, vec<float, 3>::set_from_str ("1,2,f") will throw an error because
         * the third element is a bad numeric string. However, you *can* leave elements
         * empty. vec<float, 3>::set_from_str ("1,,3") should result in a vec containing {1,0,3}
         */
        void set_from_str (const std::string& s, const std::string sep = ",")
        {
            if constexpr (false == (std::is_same_v<std::decay_t<S>, float> || std::is_same_v<std::decay_t<S>, double>
                                    || std::is_same_v<std::decay_t<S>, std::int32_t> || std::is_same_v<std::decay_t<S>, std::int64_t>
                                    || std::is_same_v<std::decay_t<S>, std::uint32_t> || std::is_same_v<std::decay_t<S>, std::uint64_t>)) {
                // Causes compile-time error. If you find you need to set from string with S==std::uint8_t, or
                // short 16 or something, then add the types here. For now stick to 32/64 bit types
                []<bool flag = false>() { static_assert(flag, "set_from (string type) only for simple scalar types S"); }();
            }

            if (sep.empty()) { return; } // Need to know separator

            *this = {}; // Zero first

            std::string::size_type ssz = sep.size(), a = 0, b = 0;
            std::size_t i = 0;
            while (a < s.size() && (b = s.find (sep, a)) != std::string::npos && i < N) {
                // convert s.substr (a, b-a) to type S and insert into *this[i++]
                std::string sub = s.substr (a, b-a);
                if (sub.empty()) {
                    this->data[i++] = S{0};
                } else {
                    if constexpr (std::is_same_v<std::decay_t<S>, float>) {
                        this->data[i++] = std::stof (s.substr (a, b - a));
                    } else if constexpr (std::is_same_v<std::decay_t<S>, double>) {
                        this->data[i++] = std::stod (s.substr (a, b - a));
                    } else if constexpr (std::is_same_v<std::decay_t<S>, std::int32_t>) {
                        this->data[i++] = std::stol (s.substr (a, b - a));
                    } else if constexpr (std::is_same_v<std::decay_t<S>, std::int64_t>) {
                        this->data[i++] = std::stoll (s.substr (a, b - a));
                    } else if constexpr (std::is_same_v<std::decay_t<S>, std::uint32_t>) {
                        this->data[i++] = std::stoul (s.substr (a, b - a));
                    } else if constexpr (std::is_same_v<std::decay_t<S>, std::uint64_t>) {
                        this->data[i++] = std::stoull (s.substr (a, b - a));
                    } // there's no else
                }
                a = b + ssz;
            }
            // Last element probably has no separator
            if (a < s.size() && i < N) {
                b = s.size();
                if constexpr (std::is_same_v<std::decay_t<S>, float>) {
                    this->data[i++] = std::stof (s.substr (a, b - a));
                } else if constexpr (std::is_same_v<std::decay_t<S>, double>) {
                    this->data[i++] = std::stod (s.substr (a, b - a));
                } else if constexpr (std::is_same_v<std::decay_t<S>, std::int32_t>) {
                    this->data[i++] = std::stol (s.substr (a, b - a));
                } else if constexpr (std::is_same_v<std::decay_t<S>, std::int64_t>) {
                    this->data[i++] = std::stoll (s.substr (a, b - a));
                } else if constexpr (std::is_same_v<std::decay_t<S>, std::uint32_t>) {
                    this->data[i++] = std::stoul (s.substr (a, b - a));
                } else if constexpr (std::is_same_v<std::decay_t<S>, std::uint64_t>) {
                    this->data[i++] = std::stoull (s.substr (a, b - a));
                } // there's no else
            }
        }
        //! Set from a tokenized string provided as std::string (commas by default). Works for simple types S
        void set_from (const std::string& s, const std::string sep = ",") { this->set_from_str (s, sep); }
        //! Set from a tokenized string provided as const char* (commas by default). Works for simple types S
        void set_from (const char* s, const std::string sep = ",") { this->set_from_str (s, sep); }

        /*!
         * Set a linear sequence into the vector from value start to value stop. Uses
         * the vec's size to determine how many values to create. You *can* use this
         * with integer types, but be prepared to notice strange rounding errors.
         */
        template <typename Sy=S, typename Sy2=S>
        constexpr void linspace (const Sy start, const Sy2 stop) noexcept
        {
            S increment = (static_cast<S>(stop) - static_cast<S>(start)) / (N-1);
            for (std::size_t i = 0; i < this->size(); ++i) { this->data[i] = start + increment * i; }
        }

        /*!
         * Similar to numpy's arange. Set a linear sequence from start to stop with the given step
         * size. If this leads to too many elements to fit in this vec, simply stop when it's
         * full. If too few, then the rest will be 0.
         */
        template <typename Sy=S, typename Sy2=S>
        constexpr void arange (const Sy start, const Sy2 stop, const Sy2 increment) noexcept
        {
            this->zero();
            // Figure out how many elements given the increment:
            S num = sm::cem::ceil((stop - start) / increment);
            if (num > S{0}) {
                for (std::size_t i = 0; i < static_cast<std::size_t>(num) && i < N; ++i) {
                    this->data[i] = start + increment * static_cast<S>(i);
                }
            } // else vector will now be full of zeros, not quite like Python does it (it returns an
              // empty array with no elements)
        }

        //! Return a vector with one less dimension - losing the last one.
        constexpr vec<S, N-1> less_one_dim () const noexcept
        {
            vec<S, N-1> rtn;
            for (std::size_t i = 0; i < N-1; ++i) { rtn[i] = this->data[i]; }
            return rtn;
        }

        //! Return a vector with one additional dimension - setting it to 0.
        constexpr vec<S, N+1> plus_one_dim () const noexcept
        {
            vec<S, N+1> rtn;
            for (std::size_t i = 0; i < N; ++i) { rtn[i] = this->data[i]; }
            rtn[N] = S{0};
            return rtn;
        }

        //! Return a vector with one additional dimension - setting it to val.
        constexpr vec<S, N+1> plus_one_dim (const S val) const noexcept
        {
            vec<S, N+1> rtn;
            for (std::size_t i = 0; i < N; ++i) { rtn[i] = this->data[i]; }
            rtn[N] = val;
            return rtn;
        }

        //! Return a vec that contains the elements of this vec in type \tparam T
        template<typename T>
        constexpr vec<T, N> as() const noexcept
        {
            if constexpr (std::is_same_v<S, T> == true) {
                return *this;
            } else {
                vec<T, N> v = { T{0} };
                v += *this;
                return v;
            }
        }

        //! Return this vec in single precision, float format
        constexpr vec<float, N> as_float() const noexcept { return this->as<float>(); }

        //! Return this vec in double precision, float format
        constexpr vec<double, N> as_double() const noexcept { return this->as<double>(); }

        //! Return this vec in single precision, std::int32_t format
        constexpr vec<std::int32_t, N> as_int() const noexcept { return this->as<std::int32_t>(); }
        constexpr vec<std::int32_t, N> as_int32_t() const noexcept { return this->as<std::int32_t>(); }

        //! Return this vec in single precision, std::uint32_t format
        constexpr vec<std::uint32_t, N> as_uint() const noexcept { return this->as<std::uint32_t>(); }
        constexpr vec<std::uint32_t, N> as_uint32_t() const noexcept { return this->as<std::uint32_t>(); }

        //! \return the first and last elements in the vec as a two element vec. If *this is
        //! empty, return a 2 element vec containing zeros.
        constexpr vec<S, 2> firstlast() const noexcept
        {
            vec<S, 2> rtn = { S{0}, S{0} };
            if (N > 0) { rtn = { this->data[0], this->data[N - 1] }; }
            return rtn;
        }

        //! Stream the elements of the vector into \a ss as a comma separated list.
        void str_comma_separated (std::stringstream& ss, const char sep = ',') const
        {
            ss.precision (std::numeric_limits<S>::max_digits10);
            bool first = true;
            for (auto i : this->data) {
                if (first) {
                    first = false;
                } else {
                    ss << sep;
                }
                if constexpr (std::is_same<S, std::uint8_t>::value == true || std::is_same<S, char>::value == true) {
                    ss << static_cast<std::int32_t>(i);
                } else { ss << i; }
            }
        }

        std::string str_comma_separated (const char sep = ',') const
        {
            std::stringstream ss;
            this->str_comma_separated (ss, sep);
            return ss.str();
        }

        /*!
         * Create a string representation of the vector
         *
         * \return A 'coordinate format' string such as "(1,1,2)", "(0.2,0.4)" or
         * "(5,4,5,5,40)".
         */
        std::string str() const
        {
            std::stringstream ss;
            ss << "(";
            this->str_comma_separated (ss);
            ss << ")";
            return ss.str();
        }

        //! Output the vector in a form suitable to paste into MATLAB or Octave
        std::string str_mat() const
        {
            std::stringstream ss;
            ss << "[";
            this->str_comma_separated (ss);
            ss << "]";
            return ss.str();
        }

        //! Output the vector in a form suitable to paste into Python, as a numpy
        //! vector, assuming you imported numpy as np
        std::string str_numpy() const
        {
            std::stringstream ss;
            ss << "np.array((";
            this->str_comma_separated (ss);
            ss << "))";
            return ss.str();
        }

        //! Output in a form that can be used as an initializer list in C++
        std::string str_initializer() const
        {
            std::stringstream ss;
            ss << "{";
            this->str_comma_separated (ss);
            ss << "}";
            return ss.str();
        }

        //! Renormalize the vector to length 1.0. Only for S types that are floating point.
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr void renormalize() noexcept
        {
            auto add_squared = [](Sy a, Sy b) { return a + b * b; };
            const Sy denom = sm::cem::sqrt (std::accumulate (this->data.begin(), this->data.end(), Sy{0}, add_squared));
            if (denom != Sy{0}) {
                Sy oneovermag = Sy{1} / denom;
                auto x_oneovermag = [oneovermag](Sy f) { return f * oneovermag; };
                std::transform (this->data.begin(), this->data.end(), this->data.begin(), x_oneovermag);
            }
        }

        //! Rescale the vector elements so that they all lie in the range 0-1. NOT the same as renormalize.
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr void rescale() noexcept
        {
            sm::interval<Sy> r = this->range();
            Sy m = r.max - r.min;
            if (m != Sy{0}) {
                Sy g = r.min;
                auto rescale_op = [m, g](Sy f) { return (f - g) / m; };
                std::transform (this->data.begin(), this->data.end(), this->data.begin(), rescale_op);
            } else {
                // max and min are the same, so all values must be same. If necessary change to all
                // 0 or all 1, but if values already in range 0 to 1, leave them unmodified
                if (r.min > Sy{1}) {
                    this->set_from (S{1});
                } else if (r.min < Sy{0}) {
                    this->set_from (S{0});
                } // else no change
            }
        }

        //! Rescale the vector elements so that they all lie in the range -1 to 0.
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr void rescale_neg() noexcept
        {
            sm::interval<Sy> r = this->range();
            Sy m = r.max - r.min;
            if (m != Sy{0}) {
                Sy g = r.max;
                auto rescale_op = [m, g](Sy f) { return (f - g) / m; };
                std::transform (this->data.begin(), this->data.end(), this->data.begin(), rescale_op);
            } else {
                // max and min are the same, so all values must be same. If necessary change to all
                // -1 or all 0, but if values already in range -1 to 0, leave them unmodified
                if (r.min > Sy{0}) {
                    this->set_from (S{0});
                } else if (r.min < Sy{-1}) {
                    this->set_from (S{-1});
                } // else no change
            }
        }

        //! Rescale the vector elements symetrically about 0 so that they all lie in the range -1 to 1.
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr void rescale_sym() noexcept
        {
            sm::interval<Sy> r = this->range();
            Sy m = (r.max - r.min) / Sy{2};
            if (m != Sy{0}) {
                Sy g = (r.max + r.min) / Sy{2};
                auto rescale_op = [m, g](Sy f) { return (f - g) / m; };
                std::transform (this->data.begin(), this->data.end(), this->data.begin(), rescale_op);
            } else {
                if (r.min > Sy{1}) {
                    this->set_from (S{1});
                } else if (r.min < Sy{-1}) {
                    this->set_from (S{-1});
                } // else no change
            }
        }

        /*!
         * Permute the elements in a rotation. 0->N-1, 1->0, 2->1, etc. Useful for
         * swapping x and y in a 2D vec.
         */
        constexpr void rotate() noexcept
        {
            if constexpr (N>1) {
                S z_el = this->data[0];
                for (std::size_t i = 1; i < N; ++i) {
                    this->data[i-1] = this->data[i];
                }
                this->data[N-1] = z_el;
            } // else no op
        }

        //! Templated rotate for integral types T
        template <typename T=std::int32_t>
        constexpr void rotate (T n) noexcept
        {
            static_assert (std::numeric_limits<T>::is_integer);

            n %= static_cast<T>(N);

            auto _start = this->data.begin();
            if constexpr (std::numeric_limits<T>::is_signed) {
                std::size_t _n = n >= 0 ? n : N + n;
                std::advance (_start, _n);
            } else {
                std::advance (_start, n);
            }
            std::rotate (this->data.begin(), _start, this->data.end());
        }

        //! If N is even, permute pairs of elements in a rotation. 0->1, 1->0, 2->3, 3->2, etc.
        constexpr void rotate_pairs() noexcept
        {
            static_assert ((N%2==0), "N must be even to call sm::vec::rotate_pairs");
            S tmp_el = S{0};
            for (std::size_t i = 0; i < N; i+=2) {
                tmp_el = this->data[i];
                this->data[i] = this->data[i+1];
                this->data[i+1] = tmp_el;
            }
        }

        //! Zero the vector. Set all elements to 0
        constexpr void zero() noexcept { std::fill (this->data.begin(), this->data.end(), S{0}); }
        //! Set all elements of the vector to the maximum possible value given type S
        constexpr void set_max() noexcept { std::fill (this->data.begin(), this->data.end(), std::numeric_limits<S>::max()); }
        //! Set all elements of the vector to the lowest (i.e. most negative) possible value given type S
        constexpr void set_lowest() noexcept { std::fill (this->data.begin(), this->data.end(), std::numeric_limits<S>::lowest()); }

        /*!
         * Randomize the vector
         *
         * Randomly set the elements of the vector. Elements are set to random
         * numbers drawn from a uniform distribution between 0 and 1 if S is a
         * floating point type or to integers between std::numeric_limits<S>::min()
         * and std::numeric_limits<S>::max() if S is an integral type (See
         * sm::rand_uniform for details).
         */
        void randomize() noexcept
        {
            rand_uniform<S> ru;
            ru.get (this->data);
        }

        /*!
         * Randomize the vector with provided bounds
         *
         * Randomly set the elements of the vector. Elements are set to random
         * numbers drawn from a uniform distribution between \a min and \a
         * max. Strictly, the range is [min, max)
         */
        void randomize (S min, S max) noexcept
        {
            rand_uniform<S> ru (min, max);
            ru.get (this->data);
        }

        /*!
         * Randomize the vector from a Gaussian distribution
         *
         * Randomly set the elements of the vector. Elements are set to random
         * numbers drawn from a uniform distribution between \a min and \a
         * max. Strictly, the range is [min, max)
         */
        void randomize_normal (S _mean, S _sd) noexcept
        {
            rand_normal<S> rn (_mean, _sd);
            rn.get (this->data);
        }

        /*!
         * constexpr function to return a type-suitable value for the 'unit threshold'. A perfect
         * unit vector has length==1. abs(1 - length(any vector)) gives an error value. If this
         * error value is smaller than the unit threshold, we call the vector a unit vector to
         * within the tolerances that we can compute.
         */
        static constexpr S unit_thresh() noexcept
        {
            // Note: std::float16_t comes with C++23
            if constexpr (std::is_same<S, float>::value) {
                return S{1e-6};
            } else if constexpr (std::is_same<S, double>::value) {
                return S{1e-14};
            } else {
                return S{0};
            }
        }

        /*!
         * Test to see if this vector is a unit vector (it doesn't *have* to be).
         *
         * \return true if the length of the vector is 1.
         */
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr bool checkunit() const noexcept
        {
            auto subtract_squared = [](Sy a, Sy b) { return static_cast<Sy>(a - b * b); };
            const Sy metric = std::accumulate (this->data.begin(), this->data.end(), Sy{1}, subtract_squared);
            if (sm::cem::abs(metric) > sm::vec<Sy>::unit_thresh()) {
                return false;
            }
            return true;
        }

        /*!
         * Find the length of the vector.
         *
         * \return a value which is as close as possible to the length
         */
        template <typename Sy=S>
        constexpr Sy length() const noexcept
        {
            auto add_squared = [](Sy a, S b) { return a + b * b; };
            // Add check on whether return type Sy is integral or float. If integral, then std::round then cast the result of sqrt()
            if constexpr (std::is_integral<std::decay_t<Sy>>::value == true) {
                return static_cast<Sy>(std::round(sm::cem::sqrt(std::accumulate(this->data.begin(), this->data.end(), Sy{0}, add_squared))));
            } else {
                return sm::cem::sqrt(std::accumulate(this->data.begin(), this->data.end(), Sy{0}, add_squared));
            }
        }

        //! Reduce the length of the vector by the amount dl, if possible. If dl makes the vector
        //! have a negative length, then return a null vector
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr vec<S, N> shorten (const S dl) const noexcept
        {
            vec<S, N> v = *this;
            S newlen = this->length() - dl;
            if (newlen <= S{0}) {
                v.zero();
            } else {
                v *= newlen/this->length();
            }
            return v;
        }

        //! Increase the length of the vector by the amount dl, if possible. If dl makes the vector
        //! have a negative length, then return a null vector
        template <typename Sy=S> requires (!std::is_integral_v<std::decay_t<Sy>>)
        constexpr vec<S, N> lengthen (const S dl) const noexcept
        {
            vec<S, N> v = *this;
            S newlen = this->length() + dl;
            if (newlen <= S{0}) { // dl could be negative, so still need to test new length of vector
                v.zero();
            } else {
                v *= newlen/this->length();
            }
            return v;
        }

        /*!
         * Find the squared length of the vector which is the same as the sum of squared
         * elements, if elements are scalar.
         *
         * If S typed elements are sm::vecs or sm::vvecs, then return the sum of the squares
         * of the lengths of the elements in the return Sy type, which you will have to ensure to be
         * a scalar.
         */
        template <typename Sy=S>
        constexpr Sy length_sq() const noexcept
        {
            Sy _sos = Sy{0};
            if constexpr (std::is_scalar<std::decay_t<S>>::value) {
                if constexpr (std::is_scalar<std::decay_t<Sy>>::value) {
                    // Return type is also scalar
                    _sos = this->sos<Sy>();
                } else {
                    // Return type is a vector. Too weird.
                    []<bool flag = false>() { static_assert(flag, "Won't compute sum of squared scalar elements into a vector type"); }();
                }
            } else {
                // S is a vector so i is a vector.
                if constexpr (std::is_scalar<std::decay_t<Sy>>::value) {
                    // Return type Sy is a scalar
                    for (auto& i : *this) { _sos += i.template sos<Sy>(); }
                } else {
                    // Return type Sy is also a vector, place result in 0th element? No, can now use vvec<vec<float>>::sos<float>()
                    []<bool flag = false>() { static_assert(flag, "Won't compute sum of squared vector length elements into a vector type"); }();
                }
            }
            return _sos;
        }

        /*!
         * Return the sum of the squares of the elements.
         *
         * If S is a vector type, then the result will be a vector type containing the
         * sos of all elements i - that is, element 0 of the returned vector will contain
         *  the sum of squares of element 0 of all members of *this.
         *
         * \return the length squared
         */
        template <typename Sy=S>
        constexpr Sy sos() const noexcept
        {
            auto add_squared = [](Sy a, S b) { return a + b * b; };
            return std::accumulate (this->data.begin(), this->data.end(), Sy{0}, add_squared);
        }

        //! Return the value of the longest component of the vector.
        constexpr S longest() const noexcept
        {
            auto abs_compare = [](S a, S b) { return (sm::cem::abs(a) < sm::cem::abs(b)); };
            auto thelongest = std::max_element (this->data.begin(), this->data.end(), abs_compare);
            S rtn = *thelongest;
            return rtn;
        }

        //! Return the index of the longest component of the vector.
        constexpr std::size_t arglongest() const noexcept
        {
            std::size_t idx = 0;
            if constexpr (std::is_scalar<std::decay_t<S>>::value) {
                auto abs_compare = [](S a, S b) { return (sm::cem::abs(a) < sm::cem::abs(b)); };
                auto thelongest = std::max_element (this->data.begin(), this->data.end(), abs_compare);
                idx = (thelongest - this->data.begin());
            } else {
                auto vec_compare = [](S a, S b) { return (a.length() < b.length()); };
                auto thelongest = std::max_element (this->data.begin(), this->data.end(), vec_compare);
                idx = (thelongest - this->data.begin());
            }
            return idx;
        }

        //! Return the value of the shortest component of the vector.
        constexpr S shortest() const noexcept
        {
            auto abs_compare = [](S a, S b) { return (sm::cem::abs(a) > sm::cem::abs(b)); };
            auto theshortest = std::max_element (this->data.begin(), this->data.end(), abs_compare);
            S rtn = *theshortest;
            return rtn;
        }

        //! Return the index of the shortest component of the vector.
        constexpr std::size_t argshortest() const noexcept
        {
            std::size_t idx = 0;
            // Check on the type S. If S is a vec thing, then abs_compare needs to be different.
            if constexpr (std::is_scalar<std::decay_t<S>>::value) {
                auto abs_compare = [](S a, S b) { return (sm::cem::abs(a) > sm::cem::abs(b)); };
                auto theshortest = std::max_element (this->data.begin(), this->data.end(), abs_compare);
                idx = (theshortest - this->data.begin());
            } else {
                auto vec_compare = [](S a, S b) { return (a.length() > b.length()); };
                auto theshortest = std::max_element (this->data.begin(), this->data.end(), vec_compare);
                idx = (theshortest - this->data.begin());
            }
            return idx;
        }

        //! Return the value of the maximum (most positive) component of the vector.
        constexpr S max() const noexcept
        {
            auto themax = std::max_element (this->data.begin(), this->data.end());
            S rtn = *themax;
            return rtn;
        }

        //! Return the index of the maximum (most positive) component of the vector.
        constexpr std::size_t argmax() const noexcept
        {
            auto themax = std::max_element (this->data.begin(), this->data.end());
            std::size_t idx = (themax - this->data.begin());
            return idx;
        }

        //! Return the index of the maximum (most positive) component of the vector in the first_n elements
        constexpr std::size_t argmax (const std::size_t first_n) const noexcept
        {
            auto eiter = first_n >= this->size() ? this->data.end() : this->data.begin() + first_n;
            auto themax = std::max_element (this->data.begin(), eiter);
            std::size_t idx = (themax - this->data.begin());
            return idx;
        }

        //! Return the value of the minimum (smallest or most negative) component of the vector.
        constexpr S min() const noexcept
        {
            auto themin = std::min_element (this->data.begin(), this->data.end());
            S rtn = *themin;
            return rtn;
        }

        //! Return the index of the minimum (smallest or most negative) component of the vector.
        constexpr std::size_t argmin() const noexcept
        {
            auto themin = std::min_element (this->data.begin(), this->data.end());
            std::size_t idx = (themin - this->data.begin());
            return idx;
        }

        //! Return the range of the vec (the min and max values of the vec)
        constexpr sm::interval<S> range() const noexcept
        {
            auto mm = std::minmax_element (this->data.begin(), this->data.end());
            return sm::interval<S>(*mm.first, *mm.second);
        }

        //! Return true if any element is zero
        constexpr bool has_zero() const noexcept
        {
            return std::any_of (this->data.cbegin(), this->data.cend(), [](S i){ return i == S{0}; });
        }

        //! Return true if any element is infinity
        constexpr bool has_inf() const noexcept
        {
            if constexpr (std::numeric_limits<S>::has_infinity) {
                return std::any_of (this->data.cbegin(), this->data.cend(), [](S i){return sm::cem::isinf(i);});
            } else {
                return false;
            }
        }

        //! Return true if any element is NaN
        constexpr bool has_nan() const noexcept
        {
            if constexpr (std::numeric_limits<S>::has_quiet_NaN || std::numeric_limits<S>::has_signaling_NaN) {
                return std::any_of (this->data.cbegin(), this->data.cend(), [](S i){return sm::cem::isnan(i);});
            } else {
                return false;
            }
        }

        //! Return true if any element is NaN or infinity
        constexpr bool has_nan_or_inf() const noexcept
        {
            bool has_nan_or_inf = false;
            has_nan_or_inf = this->has_nan();
            return has_nan_or_inf ? has_nan_or_inf : this->has_inf();
        }

        constexpr void replace_nan_with (const S replacement) noexcept
        {
            static_assert (std::numeric_limits<S>::has_quiet_NaN, "S does not have quiet_NaNs");
            for (auto& i : *this) { if (sm::cem::isnan(i)) { i = replacement; } }
        }

        constexpr void replace_nan_or_inf_with (const S replacement) noexcept
        {
            static_assert (std::numeric_limits<S>::has_quiet_NaN, "S does not have quiet_NaNs");
            static_assert (std::numeric_limits<S>::has_infinity, "S does not have infinities");
            for (auto& i : *this) { if (sm::cem::isnan(i) || sm::cem::isinf(i)) { i = replacement; } }
        }

        /*!
         * An equality operation that returns true if all elements match rhs
         */
        constexpr bool all_elements_equal (const S& rhs)
        {
            for (std::size_t i = 0u; i < N; ++i) { if (this->data[i] != rhs) { return false; } }
            return true;
        }

        /*!
         * Considering the 3 element vec as RGB pixels, convert to greyscale using the
         * technique described in
         * https://docs.opencv.org/3.4/de/d25/imgproc_color_conversions.html
         *
         * Only enabled for arrays of size 3 (for now, RGBA vecs could also be considered)
         *
         * Only really makes sense for real types S/Sy.
         */
        template <typename Sy=S, std::size_t Ny = N> requires (Ny == 3)
        constexpr Sy rgb_to_grey() const noexcept
        {
            const Sy grey = Sy{0.299} * this->data[0] + Sy{0.587} * this->data[1] + Sy{0.114} * this->data[2];
            return grey;
        }

        //! Return the arithmetic mean of the elements
        template<typename Sy=S>
        constexpr Sy mean() const noexcept
        {
            const Sy sum = std::accumulate (this->data.begin(), this->data.end(), Sy{0});
            return sum / this->size();
        }

        //! Return the variance of the elements. Passing template arg correction = -1
        //! estimates a population variance from the sample
        template<typename Sy=S, std::int64_t correction = 0>
        constexpr Sy variance() const noexcept
        {
            if (this->empty()) { return S{0}; }
            Sy _mean = this->mean<Sy>();
            Sy sos_deviations = Sy{0};
            for (const S val : this->data) {
                sos_deviations += ((val - _mean) * (val - _mean));
            }
            std::int64_t sz = this->size();
            Sy variance = sos_deviations / (sz + correction);
            return variance;
        }

        //! Return the standard deviation of the elements
        template<typename Sy=S>
        constexpr Sy std() const noexcept
        {
            if (this->empty()) { return Sy{0}; }
            return sm::cem::sqrt (this->variance<Sy>());
        }

        //! Return the sum of the elements
        template<typename Sy=S>
        constexpr Sy sum() const noexcept
        {
            return std::accumulate (this->data.begin(), this->data.end(), Sy{0});
        }

        //! Return the product of the elements
        template<typename Sy=S>
        constexpr Sy product() const noexcept
        {
            auto _product = [](Sy a, S b) mutable { return a ? a * b : b; };
            return std::accumulate (this->data.begin(), this->data.end(), Sy{0}, _product);
        }

        /*!
         * Compute the element-wise pth power of the vector
         *
         * \return a vec whose elements have been raised to the power p
         */
        constexpr vec<S, N> pow (const S& p) const noexcept
        {
            vec<S, N> rtn{};
            auto raise_to_p = [p](S elmnt) -> S { return static_cast<S>(sm::cem::pow (elmnt, p)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), raise_to_p);
            return rtn;
        }
        //! Raise each element to the power p
        constexpr void pow_inplace (const S& p) noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::pow (i, p)); } }

        //! Element-wise power
        template<typename Sy=S>
        constexpr vec<S, N> pow (const vec<Sy, N>& p) const noexcept
        {
            auto pi = p.cbegin();
            vec<S, N> rtn{};
            auto raise_to_p = [pi](S elmnt) mutable -> S { return static_cast<S>(sm::cem::pow (elmnt, (*pi++))); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), raise_to_p);
            return rtn;
        }
        template<typename Sy=S>
        constexpr void pow_inplace (const vec<Sy, N>& p) noexcept
        {
            auto pi = p.cbegin();
            for (auto& i : *this) { i = static_cast<S>(sm::cem::pow (i, (*pi++))); }
        }

        //! Return the signum of the vec, with signum(0)==0
        constexpr vec<S, N> signum() const noexcept
        {
            vec<S, N> rtn{};
            auto _signum = [](S elmnt) -> S { return (elmnt > S{0} ? S{1} : (elmnt == S{0} ? S{0} : S{-1})); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), _signum);
            return rtn;
        }
        constexpr void signum_inplace() noexcept { for (auto& i : *this) { i = (i > S{0} ? S{1} : (i == S{0} ? S{0} : S{-1})); } }

        //! macc 1. a and b both arithmetic type
        template <typename Sy1=S, typename Sy2=S>
        requires (std::is_arithmetic_v<Sy1> && std::is_arithmetic_v<Sy2>)
        vec<S, N> macc (const Sy1& a, const Sy2& b) const noexcept
        {
            vec<S, N> rtn = {};
            for (std::size_t i = 0u; i < N; ++i) { rtn[i] = this->data[i] * a + b; }
            return rtn;
        }

        //! macc 2. a is arithmetic, b is container
        template <typename Sy1=S, typename Sy2=S>
        requires (std::is_arithmetic_v<Sy1> && sm::is_copyable_container<Sy2>::value)
        vec<S, N> macc (const Sy1& a, const Sy2& b) const noexcept
        {
            vec<S, N> rtn = {};
            if (b.size() != this->size()) { return rtn; } // empty
            for (std::size_t i = 0u; i < this->size(); ++i) {
                rtn[i] = this->data[i] * a + b[i];
            }
            return rtn;
        }

        //! macc 3. a is container, b is arithmetic
        template <typename Sy1=S, typename Sy2=S>
        requires (sm::is_copyable_container<Sy1>::value && std::is_arithmetic_v<Sy2>)
        vec<S, N> macc (const Sy1& a, const Sy2& b) const noexcept
        {
            vec<S, N> rtn = {};
            if (a.size() != this->size()) { return rtn; } // empty
            for (std::size_t i = 0u; i < this->size(); ++i) {
                rtn[i] = this->data[i] * a[i] + b;
            }
            return rtn;
        }

        //! macc 4. both are containers
        template <typename Sy1=S, typename Sy2=S>
        requires (sm::is_copyable_container<Sy1>::value && sm::is_copyable_container<Sy2>::value)
        vec<S, N> macc (const Sy1& a, const Sy2& b) const noexcept
        {
            vec<S, N> rtn = {};
            if (a.size() != this->size()) { return rtn; } // empty
            for (std::size_t i = 0u; i < this->size(); ++i) {
                rtn[i] = this->data[i] * a[i] + b[i];
            }
            return rtn;
        }

        //! macc_inplace 1. multiply/accumulate in place. a and b both arithmetic type
        template <typename Sy1=S, typename Sy2=S>
        requires (std::is_arithmetic_v<Sy1> && std::is_arithmetic_v<Sy2>)
        void macc_inplace (const Sy1& a, const Sy2& b) noexcept
        {
            for (auto& el : *this) { el = el * a + b; }
        }

        //! macc_inplace 2. a is arithmetic, b is container
        template <typename Sy1=S, typename Sy2=S>
        requires (std::is_arithmetic_v<Sy1> && sm::is_copyable_container<Sy2>::value)
        void macc_inplace (const Sy1& a, const Sy2& b) noexcept
        {
            std::size_t i = 0u;
            if (b.size() != this->size()) { return; } // no change
            for (auto& el : *this) {
                el = el * a + b[i];
                i++;
            }
        }

        //! macc_inplace 3. a is container, b is arithmetic
        template <typename Sy1=S, typename Sy2=S>
        requires (sm::is_copyable_container<Sy1>::value && std::is_arithmetic_v<Sy2>)
        void macc_inplace (const Sy1& a, const Sy2& b) noexcept
        {
            std::size_t i = 0u;
            if (a.size() != this->size()) { return; } // no change
            for (auto& el : *this) {
                el = el * a[i] + b;
                i++;
            }
        }

        //! macc_inplace 4. Multiply and accumulate in place. a and b are both container types
        template <typename Sy1=S, typename Sy2=S>
        requires (sm::is_copyable_container<Sy1>::value && sm::is_copyable_container<Sy2>::value)
        void macc_inplace (const Sy1& a, const Sy2& b) noexcept
        {
            std::size_t i = 0u;
            if (a.size() != b.size() || a.size() != this->size()) { return; } // no change
            for (auto& el : *this) {
                el = el * a[i] + b[i];
                i++;
            }
        }

        //! Return the floor of the vec
        constexpr vec<S, N> floor() const noexcept
        {
            vec<S, N> rtn{};
            auto _floor = [](S elmnt) -> S { return (sm::cem::floor (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), _floor);
            return rtn;
        }
        constexpr void floor_inplace() noexcept { for (auto& i : *this) { i = sm::cem::floor(i); } }

        //! Return the floor-or-ceiling of the vector's elements - i.e. apply trunc()
        constexpr vec<S, N> trunc() const noexcept
        {
            vec<S, N> rtn{};
            auto _trunc = [](S elmnt) -> S { return (sm::cem::trunc(elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), _trunc);
            return rtn;
        }
        constexpr void trunc_inplace() noexcept { for (auto& i : *this) { i = sm::cem::trunc(i); } }

        //! Return the ceiling of the vec
        constexpr vec<S, N> ceil() const noexcept
        {
            vec<S, N> rtn{};
            auto _ceil = [](S elmnt) -> S { return (sm::cem::ceil (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), _ceil);
            return rtn;
        }
        constexpr void ceil_inplace() noexcept { for (auto& i : *this) { i = sm::cem::ceil(i); } }

        /*!
         * Compute the element-wise square root of the vector
         *
         * \return a vec whose elements have been square-rooted
         */
        constexpr vec<S, N> sqrt() const noexcept
        {
            vec<S, N> rtn{};
            auto sqrt_element = [](S elmnt) -> S { return static_cast<S>(sm::cem::sqrt (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), sqrt_element);
            return rtn;
        }
        //! Replace each element with its own square root
        constexpr void sqrt_inplace() noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::sqrt (i)); } }

        /*!
         * Compute the element-wise square of the vector
         *
         * \return a vec whose elements have been squared
         */
        constexpr vec<S, N> sq() const noexcept
        {
            vec<S, N> rtn{};
            auto sq_element = [](S elmnt) -> S { return (elmnt * elmnt); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), sq_element);
            return rtn;
        }
        //! Replace each element with its own square
        constexpr void sq_inplace() noexcept { for (auto& i : *this) { i = (i*i); } }

        /*!
         * Compute the element-wise natural log of the vector
         *
         * \return a vec whose elements have been logged
         */
        constexpr vec<S, N> log() const noexcept
        {
            vec<S, N> rtn{};
            auto log_element = [](S elmnt) -> S { return static_cast<S>(sm::cem::log (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), log_element);
            return rtn;
        }
        //! Replace each element with its own natural log
        constexpr void log_inplace() noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::log (i)); } }

        /*!
         * Compute the element-wise log to base 10 of the vector
         *
         * \return a vec whose elements have been logged
         */
        constexpr vec<S, N> log10() const noexcept
        {
            vec<S, N> rtn{};
            auto log_element = [](S elmnt) -> S { return static_cast<S>(sm::cem::log10 (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), log_element);
            return rtn;
        }
        //! Replace each element with its own log to base 10
        constexpr void log10_inplace() noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::log10 (i)); } }

        /*!
         * Compute the element-wise natural exponential of the vector
         *
         * \return a vec whose elements have been exponentiated
         */
        constexpr vec<S, N> exp() const noexcept
        {
            vec<S, N> rtn{};
            auto exp_element = [](S elmnt) -> S { return static_cast<S>(sm::cem::exp (elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), exp_element);
            return rtn;
        }
        //! Replace each element with its own natural exponential
        constexpr void exp_inplace() noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::exp (i)); } }

        /*!
         * Compute the element-wise absolute values of the vector
         *
         * \return a vec of the absolute values of *this
         */
        constexpr vec<S, N> abs() const noexcept
        {
            vec<S, N> rtn{};
            auto abs_element = [](S elmnt) -> S { return static_cast<S>(sm::cem::abs(elmnt)); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), abs_element);
            return rtn;
        }
        //! Replace each element with its own absolute value
        constexpr void abs_inplace() noexcept { for (auto& i : *this) { i = static_cast<S>(sm::cem::abs(i)); } }

        //! Less than a scalar. Return true if every element is less than the scalar
        constexpr bool operator<(const S rhs) const noexcept
        {
            auto _element_fails = [rhs](S a, S b) -> S { return a + (b < rhs ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! <= a scalar. Return true if every element is less than the scalar
        constexpr bool operator<=(const S rhs) const noexcept
        {
            auto _element_fails = [rhs](S a, S b) -> S { return a + (b <= rhs ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! Greater than a scalar. Return true if every element is gtr than the scalar
        constexpr bool operator>(const S rhs) const noexcept
        {
            auto _element_fails = [rhs](S a, S b) { return a + (b > rhs ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! >= a scalar. Return true if every element is gtr than the scalar
        constexpr bool operator>=(const S rhs) const noexcept
        {
            auto _element_fails = [rhs](S a, S b) { return a + (b >= rhs ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        /*!
         * Use something like this as a compare function when storing sm::vecs in
         * a std::set:
         *
         *    auto _cmp = [](vec<float, 3> a, vec<float, 3> b) { return a.lexical_lessthan(b); };
         *    std::set<vec<float, 3>, decltype(_cmp)> aset(_cmp);
         *
         * The default comparison for std::set is the operator<. The definition here
         * applied to !comp(a,b) && !comp(b,a) will suggest that two different vecs
         * are equal even when they're not and so your std::sets will fail to insert
         * unique vecs.
         *
         * This can also be an issue with using a sm::vec as a key to an std::map. So similarly
         * do something like this to create a map with a key type sm::vec<std::int32_t, 2> and a value
         * type std::string:
         *
         *    auto _cmp = [](sm::vec<std::int32_t,2> a, sm::vec<std::int32_t,2> b){return a.lexical_lessthan(b);};
         *    std::map<sm::vec<std::int32_t, 2>, std::string, decltype(_cmp)> themap(_cmp);
         */
        template<typename Sy=S>
        bool lexical_lessthan (const vec<Sy, N>& rhs) const noexcept
        {
            return std::lexicographical_compare (this->data.begin(), this->data.end(), rhs.cbegin(), rhs.cend());
        }

        /*!
         * Like lexical_lessthan, but elements of vec must be less than by at least n_eps *
         * numeric_limits<Sy>::epsilon() to be different. If *this is less than rhs on that basis,
         * return true.
         */
        template<typename Sy=S>
        bool lexical_lessthan_beyond_epsilon (const vec<Sy, N>& rhs, const std::int32_t n_eps = 1) const noexcept
        {
            for (std::size_t i = 0; i < N; ++i) {
                const Sy _this = this->data[i];
                const Sy _rhs = rhs[i];
                const Sy eps = std::numeric_limits<Sy>::epsilon() * n_eps;
                if ((_rhs - _this) > eps) {
                    // _rhs is properly less than _this, so _this is gtr than _rhs
                    return false;
                } else if ((_this - _rhs) > eps) {
                    // _rhs is properly greater than _this, so _this is less than _rhs
                    return true;
                } // else next element
            }
            return false;
        }

        //! Another way to compare vectors would be by length.
        template<typename Sy=S>
        bool length_lessthan (const vec<Sy, N>& rhs) const noexcept { return this->length() < rhs.length(); }

        //! Length less-than-or-equal
        template<typename Sy=S>
        bool length_lte (const vec<Sy, N>& rhs) const noexcept { return this->length() <= rhs.length(); }

        //! Length greater-than
        template<typename Sy=S>
        bool length_gtrthan (const vec<Sy, N>& rhs) const noexcept { return this->length() > rhs.length(); }

        //! Length greater-than-or-equal
        template<typename Sy=S>
        bool length_gte (const vec<Sy, N>& rhs) const noexcept { return this->length() >= rhs.length(); }

        //! Return true if each element of *this is less than its counterpart in rhs.
        template<typename Sy=S>
        constexpr bool operator< (const vec<Sy, N>& rhs) const noexcept
        {
            auto ri = rhs.cbegin();
            auto _element_fails = [ri](S a, S b) mutable { return a + (b < (*ri++) ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! Return true if each element of *this is <= its counterpart in rhs.
        template<typename Sy=S>
        constexpr bool operator<= (const vec<Sy, N>& rhs) const noexcept
        {
            auto ri = rhs.cbegin();
            auto _element_fails = [ri](S a, S b) mutable { return a + (b <= (*ri++) ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! Return true if each element of *this is greater than its counterpart in rhs.
        template<typename Sy=S>
        constexpr bool operator> (const vec<Sy, N>& rhs) const noexcept
        {
            auto ri = rhs.cbegin();
            auto _element_fails = [ri](S a, S b) mutable { return a + (b > (*ri++) ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! Return true if each element of *this is >= its counterpart in rhs.
        template<typename Sy=S>
        constexpr bool operator>= (const vec<Sy, N>& rhs) const noexcept
        {
            auto ri = rhs.cbegin();
            auto _element_fails = [ri](S a, S b) mutable { return a + (b >= (*ri++) ? S{0} : S{1}); };
            return std::accumulate (this->data.begin(), this->data.end(), S{0}, _element_fails) == S{0} ? true : false;
        }

        //! C++ modules change
        //! With modules (or g++-14?) we apparently no longer inherit operator!=
        constexpr bool operator!= (const vec<S, N>& rhs) const noexcept
        {
            std::uint32_t ndiff = 0u;
            for (std::uint32_t i = 0u; i < N && ndiff == 0u; ++i) { ndiff += this->data[i] == rhs[i] ? 0u : 1u; }
            return ndiff > 0u;
        }

        constexpr bool operator== (const vec<S, N>& rhs) const noexcept
        {
            std::uint32_t ndiff = 0u;
            for (std::uint32_t i = 0u; i < N && ndiff == 0u; ++i) { ndiff += this->data[i] == rhs[i] ? 0u : 1u; }
            return ndiff == 0u;
        }

        /*!
         * Unary negate operator
         *
         * \return a vec whose elements have been negated.
         */
        constexpr vec<S, N> operator-() const noexcept
        {
            vec<S, N> rtn{};
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), std::negate<S>());
            return rtn;
        }

        /*!
         * Unary not operator.
         *
         * \return true if the vector length is 0, otherwise it returns false.
         */
        constexpr bool operator!() const noexcept { return (this->length() == S{0}) ? true : false; }

        /*!
         * \brief Scalar (dot) product
         *
         * Compute the scalar product of this vec and the vec, v.
         *
         * \return scalar product
         */
        template<typename Sy=S>
        constexpr S dot (const vec<Sy, N>& v) const noexcept
        {
            auto vi = v.cbegin();
            auto dot_product = [vi](S a, Sy b) mutable { return a + b * (*vi++); };
            const S rtn = std::accumulate (this->data.begin(), this->data.end(), S{0}, dot_product);
            return rtn;
        }

        /*!
         * vec cross product.
         *
         * Cross product of this with another vector \a v (if N==3). In
         * higher dimensions, its more complicated to define what the cross product is,
         * and I'm unlikely to need anything other than the plain old 3D cross product.
         */
        template <typename Sy=S, std::size_t Ny = N> requires (Ny == 3)
        constexpr vec<S, Ny> cross (const vec<Sy, Ny>& v) const noexcept
        {
            vec<S, Ny> vrtn{};
            vrtn[0] = this->data[1] * v.z() - this->data[2] * v.y();
            vrtn[1] = this->data[2] * v.x() - this->data[0] * v.z();
            vrtn[2] = this->data[0] * v.y() - this->data[1] * v.x();
            return vrtn;
        }

        //! Define a 2D cross product, v x w to be v_x w_y - v_y w_x.
        template <typename Sy=S, std::size_t Ny = N> requires (Ny == 2)
        constexpr S cross (const vec<Sy, Ny>& w) const noexcept
        {
            S rtn = this->data[0] * w.y() - this->data[1] * w.x();
            return rtn;
        }

        /*!
         * Convert 3D Cartesian (x,y,z) to spherical coordinates (rho, theta, phi) where theta is
         * the angle (in radians) about the z axis (range [0, 2pi]) and phi is the azimuthal angle
         * (range [0, pi]).  This is the naming convention in mathematical texts. YOU MAY NEED TO
         * SWITCH theta AND phi because some functions, including boost::math for its spherical
         * harmonics uses a different convention, swapping theta and phi (the 'physics' convention)!
         */
        template <std::size_t Ny = N> requires (Ny == 3)
        constexpr vec<S, Ny> cartesian_to_spherical() const noexcept
        {
            vec<S, Ny> spherical = {S{0}}; // { rho, theta, phi }
            // Assuming *this is cartesian, convert to spherical coordinates.
            S rho = this->length();
            spherical[0] = rho;                                      // rho
            spherical[1] = sm::cem::atan2 (this->data[1], this->data[0]);  // theta
            spherical[2] = sm::cem::acos (this->data[2] / rho);         // phi
            return spherical;
        }

        /*!
         * Convert spherical coordinates (rho, theta, phi) to 3D Cartesian (x,y,z) where theta is
         * the angle in radians about the z axis (range [0, 2pi]) and phi is the azimuthal angle
         * (range [0, pi]).  This is the naming convention in mathematical texts, rather than the
         * 'physics' convention.
         */
        template <std::size_t Ny = N> requires (Ny == 3)
        constexpr vec<S, Ny> spherical_to_cartesian() const noexcept
        {
            vec<S, Ny> cartesian = {S{0}};
            // Assuming *this is (maths convention) spherical, convert to cartesian coordinates.
            const S rho = this->data[0];
            const S theta = this->data[1];
            const S phi = this->data[2];
            // Project rho onto the plane
            S rho_proj = rho * sm::cem::sin (phi);
            // x and y come from theta and the rho projection
            cartesian[0] = rho_proj * sm::cem::sin (theta);
            cartesian[1] = rho_proj * sm::cem::cos (theta);
            // z from phi and rho
            cartesian[2] = rho * sm::cem::cos (phi);
            return cartesian;
        }

        /*!
         * Return the magnitude of the angle (in radians) between this vector and the other. Works
         * for any N.
         */
        constexpr S angle (const vec<S, N>& other) const noexcept
        {
            S cos_theta = this->dot(other) / (this->length() * other.length());
            return sm::cem::acos (cos_theta);
        }

        /*!
         * Return the angle in radians between this vector and the other. Works for any N.
         *
         * axis is the axis of rotation, so this angle IS signed, positive if 'other' is at a
         * positive right-handed angle wrt *this. axis does not need to be *exactly* the axis of
         * rotation, though it could be.
         */
        constexpr S angle (const vec<S, N>& other, const vec<S, N>& axis) const noexcept
        {
            S angle_magn = this->angle (other);
            return (this->cross (other).dot (axis) > S{0}) ? angle_magn : -angle_magn;
        }

        /*!
         * Two dimensional angle in radians (only for N=2) wrt to the axes
         */
        template <typename Sy=S, std::size_t Ny = N> requires (Ny == 2)
        constexpr S angle() const noexcept
        {
            S _angle = sm::cem::atan2 (this->data[1], this->data[0]);
            return _angle;
        }

        /*!
         * Set a two dimensional angle in radians (only for N=2). Preserve length, unless vector
         * length is 0, in which case set as unit vector.
         */
        template <typename Sy=S, std::size_t Ny = N> requires (Ny == 2)
        constexpr void set_angle (const Sy _ang) noexcept
        {
            S l = this->length();
            this->data[0] = sm::cem::cos (_ang);
            this->data[1] = sm::cem::sin (_ang);
            (*this) *= l > S{0} ? l : S{1};
        }

        /*!
         * Scalar multiply * operator
         *
         * This function will only be defined if typename Sy is a
         * scalar type. Multiplies this vec<S, N> by s, element-wise.
         */
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr vec<S, N> operator* (const Sy& s) const noexcept
        {
            vec<S, N> rtn{};
            auto mult_by_s = [s](S elmnt) { return elmnt * s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), mult_by_s);
            return rtn;
        }

        /*!
         * operator* gives the Hadamard product.
         *
         * Hadamard product - elementwise multiplication. If the vectors are of
         * differing lengths, then an exception is thrown.
         *
         * \return Hadamard product of left hand size this->data and right hand size (\a v)
         */
        template<typename Sy=S>
        constexpr vec<S, N> operator* (const vec<Sy, N>& v) const noexcept
        {
            vec<S, N> rtn = {};
            auto vi = v.cbegin();
            auto mult_by_s = [vi](S lhs) mutable -> S { return lhs * static_cast<S>(*vi++); };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), mult_by_s);
            return rtn;
        }

        /*!
         * Scalar multiply *= operator
         *
         * This function will only be defined if typename Sy is a
         * scalar type. Multiplies this vec<S, N> by s, element-wise.
         */
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr void operator*= (const Sy& s) noexcept
        {
            auto mult_by_s = [s](S elmnt) { return elmnt * s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), mult_by_s);
        }

        /*!
         * vec multiply *= operator.
         *
         * Hadamard product. Multiply *this vector with \a v, elementwise.
         */
        template <typename Sy=S>
        constexpr void operator*= (const vec<Sy, N>& v) noexcept
        {
            auto vi = v.cbegin();
            auto mult_by_s = [vi](S lhs) mutable -> S { return lhs * static_cast<S>(*vi++); };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), mult_by_s);
        }

        //! Scalar divide by s
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr vec<S, N> operator/ (const Sy& s) const noexcept
        {
            vec<S, N> rtn;
            for (std::size_t i = 0; i < N; ++i) { rtn[i] = S{0}; } // init rtn
            auto div_by_s = [s](S elmnt) { return elmnt / s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), div_by_s);
            return rtn;
        }

        /*!
         * operator/ gives a 'Hadamard' division - elementwise division.
         *
         * If the vectors are of differing lengths, then an exception is thrown.
         *
         * \return elementwise division of left hand size this->data by right hand size (\a v)
         */
        template<typename Sy=S>
        constexpr vec<S, N> operator/ (const vec<Sy, N>& v) const noexcept
        {
            vec<S, N> rtn{};
            std::transform (this->data.begin(), this->data.end(), v.cbegin(), rtn.begin(), std::divides<S>());
            return rtn;
        }

        //! Scalar divide by s
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr void operator/= (const Sy& s) noexcept
        {
            auto div_by_s = [s](S elmnt) { return elmnt / s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), div_by_s);
        }

        /*!
         * vec division /= operator.
         *
         * Element by element division. Divide *this vector by \a v, elementwise.
         */
        template <typename Sy=S>
        constexpr void operator/= (const vec<Sy, N>& v) noexcept
        {
            std::transform (this->data.begin(), this->data.end(), v.cbegin(), this->data.begin(), std::divides<S>());
        }

        //! Scalar addition
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr vec<S, N> operator+ (const Sy& s) const noexcept
        {
            vec<S, N> rtn{};
            auto add_s = [s](S elmnt) { return elmnt + s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), add_s);
            return rtn;
        }

        //! Addition which should work for any member type that implements the + operator
        constexpr vec<S, N> operator+ (const S& s) const noexcept
        {
            vec<S, N> rtn{};
            auto add_s = [s](S elmnt) { return elmnt + s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), add_s);
            return rtn;
        }

        //! vec addition operator
        template<typename Sy=S>
        constexpr vec<S, N> operator+ (const vec<Sy, N>& v) const noexcept
        {
            vec<S, N> vrtn{};
            auto vi = v.cbegin();
            auto add_v = [vi](S a) mutable { return a + (*vi++); };
            std::transform (this->data.begin(), this->data.end(), vrtn.begin(), add_v);
            return vrtn;
        }

        //! Scalar addition
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr void operator+= (const Sy& s) noexcept
        {
            auto add_s = [s](S elmnt) { return elmnt + s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), add_s);
        }

        //! Addition += operator for any type same as the enclosed type that implements + op
        constexpr void operator+= (const S& s) noexcept
        {
            auto add_s = [s](S elmnt) { return elmnt + s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), add_s);
        }

        //! vec addition operator
        template<typename Sy=S>
        constexpr void operator+= (const vec<Sy, N>& v) noexcept
        {
            auto vi = v.cbegin();
            auto add_v = [vi](S a) mutable { return a + (*vi++); };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), add_v);
        }

        //! Scalar subtraction
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr vec<S, N> operator- (const Sy& s) const noexcept
        {
            vec<S, N> rtn{};
            auto subtract_s = [s](S elmnt) { return elmnt - s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), subtract_s);
            return rtn;
        }

        //! Subtraction which should work for any member type that implements the - operator
        constexpr vec<S, N> operator- (const S& s) const noexcept
        {
            vec<S, N> rtn{};
            auto subtract_s = [s](S elmnt) { return elmnt - s; };
            std::transform (this->data.begin(), this->data.end(), rtn.begin(), subtract_s);
            return rtn;
        }

        //! vec subtraction operator
        template<typename Sy=S>
        constexpr vec<S, N> operator- (const vec<Sy, N>& v) const noexcept
        {
            vec<S, N> vrtn{};
            auto vi = v.cbegin();
            auto subtract_v = [vi](S a) mutable { return a - (*vi++); };
            std::transform (this->data.begin(), this->data.end(), vrtn.begin(), subtract_v);
            return vrtn;
        }

        //! Scalar subtraction
        template <typename Sy=S> requires std::is_scalar_v<std::decay_t<Sy>>
        constexpr void operator-= (const Sy& s) noexcept
        {
            auto subtract_s = [s](S elmnt) { return elmnt - s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), subtract_s);
        }

        //! Subtraction -= operator for any time same as the enclosed type that implements - op
        constexpr void operator-= (const S& s) noexcept
        {
            auto subtract_s = [s](S elmnt) { return elmnt - s; };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), subtract_s);
        }

        //! vec subtraction operator
        template<typename Sy=S>
        constexpr void operator-= (const vec<Sy, N>& v) noexcept
        {
            auto vi = v.cbegin();
            auto subtract_v = [vi](S a) mutable { return a - (*vi++); };
            std::transform (this->data.begin(), this->data.end(), this->data.begin(), subtract_v);
        }

        //! Overload the stream output operator
        friend std::ostream& operator<< <S, N> (std::ostream& os, const vec<S, N>& v);

        //! Define a hash function for sm::vec that can be passed to unordered_map to use vec as a key
        // e.g.: std::unordered_map<sm::vec<float, 2>, std::int32_t, sm::vec<float, 2>::hash> vec_keyed_unordered_map;
        struct hash
        {
            std::size_t operator()(const vec<S, N>& v) const
            {
                if constexpr (N > 0u) {
                    // Combine the hash of each element of the vec:
                    std::size_t h = std::hash<S>{}(v[0]);
                    for (std::size_t n = 1u; n < N; ++n) {
                        h = h ^ (std::hash<S>{}(v[n]) << 1);
                    }
                    return h;
                } else {
                    return 0u;
                }
            }
        };
    };

    export template <typename S=float, std::size_t N=3>
    std::ostream& operator<< (std::ostream& os, const vec<S, N>& v)
    {
        os << v.str();
        return os;
    }

    // Operators that can do premultiply, predivide by scaler so you could do,
    // e.g. vec<float> denom = {1,2,3}; vec<float> result = float(1) / denom;

    //! Scalar * vec<> (commutative; lhs * rhs == rhs * lhs, so return rhs * lhs)
    export template <typename T, typename S, std::size_t N> requires std::is_arithmetic_v<T>
    constexpr vec<S, N> operator* (T lhs, const vec<S, N>& rhs) noexcept { return rhs * lhs; }

    //! Scalar / vec<>
    export template <typename T, typename S, std::size_t N> requires std::is_arithmetic_v<T>
    constexpr vec<S, N> operator/ (T lhs, const vec<S, N>& rhs) noexcept
    {
        vec<S, N> division;
        auto lhs_div_by_vec = [lhs](S elmnt) { return static_cast<S>(lhs / elmnt); };
        std::transform (rhs.cbegin(), rhs.cend(), division.begin(), lhs_div_by_vec);
        return division;
    }

    //! Scalar + vec<> (commutative)
    export template <typename T, typename S, std::size_t N> requires std::is_arithmetic_v<T>
    constexpr vec<S, N> operator+ (T lhs, const vec<S, N>& rhs) noexcept { return rhs + lhs; }

    //! Scalar - vec<>
    export template <typename T, typename S, std::size_t N> requires std::is_arithmetic_v<T>
    constexpr vec<S, N> operator- (T lhs, const vec<S, N>& rhs) noexcept
    {
        vec<S, N> subtraction;
        auto lhs_minus_vec = [lhs](S elmnt) { return static_cast<S>(lhs - elmnt); };
        std::transform (rhs.cbegin(), rhs.cend(), subtraction.begin(), lhs_minus_vec);
        return subtraction;
    }

} // namespace sm
