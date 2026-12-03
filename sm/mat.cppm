// -*- C++ -*-
/*!
 * This file is part of sebsjames/maths, a library of maths code for modern C++
 *
 * See https://github.com/sebsjames/maths
 *
 * \file
 *
 * A matrix class
 *
 * \author Seb James
 * \date 2019
 * Initial code author, maintenance.
 *
 * \author Alex Blenkinsop
 * \date 2025
 * Improvements to methods that specify rotations and translations
 */
module;

#include <cstdint>
#include <limits>
#include <array>
#include <vector>
#include <complex>
#include <compare>
#include <string>
#include <format>
#include <iostream>
#include <type_traits>
#include <initializer_list>

export module sm.mat;

export import sm.mathconst;
export import sm.quaternion;
export import sm.vec;
import sm.trait_tests;
import sm.constexpr_math;
import sm.polysolve;

/*
 * This is a workaround for an issue that shows up in GCC but not in Clang.
 *
 * mat<F> may have F = std::complex<T>. Arithmetic on complex values in our templates (e.g. a / b)
 * is a dependent operator expression, so GCC (15, 16 and 17/master) does not keep reachable symbols
 * for std::operator/ etc. It then fails to find them when the template is instantiated in a TU that
 * imports this module but does not #include <complex>. These (non-exported) using-declarations make
 * the std operators visible from within namespace sm at template definition time.
 */
namespace sm
{
    using std::operator+;
    using std::operator-;
    using std::operator*;
    using std::operator/;
    using std::operator==;
}

// This is another GCC workaround which allows sm::mat::str_arr() to be called in client code
export namespace std { using std::strong_ordering; }

export namespace sm
{
    // Forward declare class and stream operator
    template <typename F, std::uint32_t Nr, std::uint32_t Nc = Nr>
    requires (std::is_floating_point_v<F> || sm::is_complex<F>::value == true) struct mat;

    template <typename F, std::uint32_t Nr, std::uint32_t Nc = Nr> std::ostream& operator<< (std::ostream&, const mat<F, Nr, Nc>&);

    /*!
     * A more general purpose mat class.
     *
     * \templateparam F The arithmetic? floating point? type in which to store the mat44's data.
     */
    template <typename F, std::uint32_t Nr, std::uint32_t Nc>
    requires (std::is_floating_point_v<F> || sm::is_complex<F>::value == true)
    struct mat
    {
        //! Default constructor
        constexpr mat() noexcept { this->set_zero(); }
        //! Construct 4x4 matrix from a 3x3 rotation matrix
        template<typename Fy = F> requires (Nr == 4) && (Nc == 4)
        constexpr mat (const mat<Fy, 3>& other) noexcept
        {
            this->arr[0] = other[0];
            this->arr[1] = other[1];
            this->arr[2] = other[2];
            this->arr[3] = F{0};

            this->arr[4] = other[3];
            this->arr[5] = other[4];
            this->arr[6] = other[5];
            this->arr[7] = F{0};

            this->arr[8] = other[6];
            this->arr[9] = other[7];
            this->arr[10] = other[8];
            this->arr[11] = F{0};

            this->arr[12] = F{0};
            this->arr[13] = F{0};
            this->arr[14] = F{0};
            this->arr[15] = F{1};
        }
        //! Construct a 4x4 transform matrix from a quaternion rotation
        template<typename Fy = F> requires (Nr == 4) && (Nc == 4)
        constexpr mat (const sm::quaternion<Fy>& q) noexcept
        {
            this->set_identity();
            this->rotate (q);
        }
        //! Construct a 3x3 transform matrix from a 2x2 transform matrix
        template<typename Fy = F> requires (Nr == 3) && (Nc == 3)
        constexpr mat (const mat<Fy, 2>& other) noexcept
        {
            this->arr[0] = other[0];
            this->arr[1] = other[1];
            this->arr[2] = F{0};

            this->arr[3] = other[2];
            this->arr[4] = other[3];
            this->arr[5] = F{0};

            this->arr[6] = F{0};
            this->arr[7] = F{0};
            this->arr[8] = F{1};
        }
        //! Initializer list construction
        constexpr mat (std::initializer_list<F> other) noexcept
        {
            std::uint32_t i = 0u;
            for (i = 0u; i < Nr * Nc; ++i) { this->arr[i] = F{0}; }
            i = 0u;
            for (F elem : other) {
                this->arr[i++] = elem;
                if (i == Nr * Nc) { break; } // only first Nr * Nc elements can be copied
            }
        }
        //! Construct with an array containing the matrix values in column-major order
        constexpr mat (const std::array<F, Nr * Nc>& other) noexcept
        {
            std::copy (other.begin(), other.end(), this->arr.begin());
        }
        //! Construct with a vec containing the matrix values in column-major order
        constexpr mat (const sm::vec<F, Nr * Nc>& other) noexcept { this->arr = other; }

        //! User-declared copy constructor
        constexpr mat (const mat<F, Nr, Nc>& other) noexcept : arr(other.arr) {}
        //! User-declared copy assignment constructor
        constexpr mat<F, Nr, Nc>& operator= (const mat<F, Nr, Nc>& other) noexcept
        {
            arr = other.arr;
            return *this;
        }
        //! Explicitly defaulted move constructor
        mat (mat<F, Nr, Nc>&& other) noexcept = default;
        //! Explicitly defaulted move assignment constructor
        mat<F, Nr, Nc>& operator= (mat<F, Nr, Nc>&& other) noexcept = default;

        /*!
         * The transformation matrix data, arranged in column major format to be OpenGL
         * friendly.
         */
        alignas(sm::vec<F, Nr * Nc>) sm::vec<F, Nr * Nc> arr;

        /*!
         * Return a string representation of the passed-in array (assumed column major and containing Nc columns)
         *
         * \param _arr The array representing the matrix
         * \param prec The number of significant figures to show in each element
         * \tparam approximate_zero If true, then for values < 20*epsilon, show "~0" isntead of something like "-1.99349e-07"
         */
        template<bool approximate_zero = true>
        static std::string str (const sm::vec<F, Nr * Nc>& _arr,
                                const std::uint32_t prec = std::numeric_limits<F>::max_digits10) noexcept
        {
            // Extra formatting space. +6 allows for the characters '-.e-NN' in '-x.xxxxxe-NN' and ensure that matrices print out neatly
            constexpr std::uint32_t extra_space = 6u;

            std::string s;
            for (std::uint32_t r = 0; r < Nr; ++r) {
                s += "| ";
                for (std::uint32_t c = 0; c < Nc; ++c) {
                    if constexpr (sm::is_complex<F>::value) {
                        std::string cplx = std::format (" ({:^.{}}, {:^.{}}) ",
                                                        std::real (_arr[r + (c * Nr)]), prec,
                                                        std::imag (_arr[r + (c * Nr)]), prec);
                        s += std::format ("{:^{}}", cplx, prec + extra_space);
                    } else {
                        if constexpr (approximate_zero == true) {
                            const F el = _arr[r + (c * Nr)];
                            if (el != F{0} && sm::cem::abs (el) < 20 * std::numeric_limits<F>::epsilon()) {
                                s += std::format ("{:^{}}", "~0 ", prec + extra_space);
                            } else {
                                s += std::format ("{:^{}.{}}", el, prec + extra_space, prec);
                            }
                        } else {
                            s += std::format ("{:^{}.{}}", _arr[r + (c * Nr)], prec + extra_space, prec);
                        }
                    }
                }
                s += " |\n";
            }
            s += "\n";
            return s;
        }

        //! Return a string representation of the matrix. Note choice of digits10 for the type float, regardless of the type F
        std::string str (const std::uint32_t prec = std::numeric_limits<float>::digits10) const noexcept { return this->str (this->arr, prec); }

        //! Return a string representation of the underlying array (this comes out as [ col0, col1, col2, col3 ])
        static std::string str_arr (const sm::vec<F, Nr * Nc>& _arr, const std::uint32_t prec = std::numeric_limits<F>::max_digits10) noexcept
        {
           std::string s;
           s += "[ ";
           for (std::uint32_t i = 0; i < (Nr * Nc) - 1; ++i) {
               if constexpr (sm::is_complex<F>::value) {
                   s += std::format ("({:^.{}}, {:^.{}}), ", std::real (_arr[i]), prec, std::imag (_arr[i]), prec);
               } else {
                   s += std::format ("{:.{}}, ", _arr[i], prec);
               }
           }
           if constexpr (sm::is_complex<F>::value) {
               s += std::format (" ({:^.{}}, {:^.{}}) ]", std::real (_arr[(Nr * Nc) - 1]), prec, std::imag (_arr[(Nr * Nc) - 1]), prec);
           } else {
               s += std::format ("{:.{}} ]", _arr[(Nr * Nc) - 1], prec);
           }
           return s;
        }

        std::string str_arr (const std::uint32_t prec = std::numeric_limits<float>::digits10) const noexcept
        {
            return str_arr (this->arr, prec);
        }

        //! set_identity is self-explanatory
        constexpr void set_identity() noexcept
        {
            if constexpr (Nr != Nc) {
                []<bool flag = false>() { static_assert(flag, "this function applies to square matrices"); }();
            }
            this->arr.fill (F{0});
            for (std::uint32_t i = 0; i < Nr * Nc; i += Nr + 1) { this->arr[i] = F{1}; }
        }

        constexpr void set_zero() noexcept { this->arr.fill (F{0}); }

        constexpr void set_from (const F val) noexcept { this->arr.fill (val); }

        //! Return the identity matrix
        static constexpr mat<F, Nr, Nc> identity() noexcept
        {
            if constexpr (Nr != Nc) {
                []<bool flag = false>() { static_assert(flag, "this function applies to square matrices"); }();
            }
            sm::mat<F, Nr, Nc> id;
            id.set_identity();
            return id;
        }

        static constexpr mat<F, Nr, Nc> zero() noexcept { return sm::mat<F, Nr, Nc>{{0}}; }

        template<typename T>
        constexpr mat<T, Nr, Nc> as() const noexcept
        {
            mat<T, Nr, Nc> m;
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = static_cast<T>(this->arr[i]); }
            return m;
        }

        //! Set *this from a transform matrix to transform a coordinate into the given coordinate basis set
        constexpr void frombasis_inplace (const sm::vec<F> bx, const sm::vec<F> by, const sm::vec<F> bz)
        {
            if constexpr (Nr != 4 || Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            (*this) = sm::mat<F, 4>::frombasis (bx, by, bz);
        }

        //! Create a transform matrix to transform a coordinate into the given coordinate basis set
        static constexpr mat<F, 4> frombasis (const sm::vec<F> bx, const sm::vec<F> by, const sm::vec<F> bz)
        {
            if constexpr (Nr != 4 || Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::mat<F, 4> m;

            m[0] = bx.x();
            m[1] = bx.y();
            m[2] = bx.z();
            m[3] = F{0};

            m[4] = by.x();
            m[5] = by.y();
            m[6] = by.z();
            m[7] = F{0};

            m[8] = bz.x();
            m[9] = bz.y();
            m[10] = bz.z();
            m[11] = F{0};

            m[12] = F{0};
            m[13] = F{0};
            m[14] = F{0};
            m[15] = F{1};

            return m;
        }

        //! Get value at row, col given in arg. If row/col are outside matrix, return NaN
        constexpr F operator() (std::uint32_t r, std::uint32_t c) const noexcept
        {
            std::uint32_t i = (c * Nr) + r;
            constexpr F badrtn = std::numeric_limits<F>::has_quiet_NaN ? std::numeric_limits<F>::quiet_NaN() : std::numeric_limits<F>::max();
            return i < this->arr.size() ? this->arr[i] : badrtn;
        }

        //! Access (read or write) value at row, col given in arg. If row/col are outside matrix, access last element of matrix.
        constexpr F& operator() (std::uint32_t r, std::uint32_t c)
        {
            std::uint32_t i = (c * Nr) + r;
            return i < this->arr.size() ? this->arr[i] : this->arr[Nr * Nc - 1];
        }

        //! Access elements of the matrix (returns ref, so not const)
        constexpr F& operator[] (const std::uint32_t idx) noexcept { return this->arr[idx]; }

        //! Access elements of the matrix with const promise
        constexpr F operator[] (const std::uint32_t idx) const noexcept { return this->arr[idx]; }
        /* With C++-23 will be able to do:
        constexpr F operator[] (std::uint32_t r, std::uint32_t c) const noexcept
        {
            std::uint32_t i = (c * Nr) + r;
            constexpr F badrtn = std::numeric_limits<F>::has_quiet_NaN ? std::numeric_limits<F>::quiet_NaN() : std::numeric_limits<F>::max();
            return i < this->arr.size() ? this->arr[i] : badrtn;
        }
        */

        //! Access a given row of the matrix
        constexpr sm::vec<F, Nc> row (const std::uint32_t idx) const noexcept
        {
            sm::vec<F, Nc> r = {};
            if (idx >= Nr) { return r; }
            for (std::uint32_t i = 0; i < Nc; ++i) { r[i] = this->arr[idx + Nr * i]; }
            return r;
        }
        constexpr std::uint32_t rows() const noexcept { return Nr; }

        //! Set a row with the passed-in vec
        constexpr void set_row (const std::uint32_t idx, const sm::vec<F, Nc>& rowdata) noexcept
        {
            for (std::uint32_t i = 0; i < Nc; ++i) { this->arr[idx + Nr * i] = rowdata[i]; }
        }

        //! Access a given column of the matrix
        constexpr sm::vec<F, Nr> col (const std::uint32_t idx) const noexcept
        {
            sm::vec<F, Nr> c = {};
            if (idx >= Nc) { return c; }
            std::uint32_t arridx_start = idx * Nr;
            for (std::uint32_t i = 0; i < Nr; ++i) { c[i] = this->arr[arridx_start++]; }
            return c;
        }
        constexpr std::uint32_t cols() const noexcept { return Nc; }

        //! Set a col with the passed-in vec
        constexpr void set_col (const std::uint32_t idx, const sm::vec<F, Nr>& coldata) noexcept
        {
            std::uint32_t arridx_start = idx * Nr;
            for (std::uint32_t i = 0; i < Nr; ++i) { this->arr[arridx_start + i] = coldata[i]; }
        }

        //! Apply pre-translation specified by vector @dv as this = m * this (pre-multiply)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void pretranslate (const sm::vec<T, N>& dv) noexcept
        {
            this->arr[12] += dv[0];
            this->arr[13] += dv[1];
            this->arr[14] += dv[2];
        }

        //! Apply pre-translation specified by vector @dv provided as array of three coordinates as
        //! this = m * this (pre-multiply)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void pretranslate (const std::array<T, N>& dv) noexcept
        {
            this->arr[12] += dv[0];
            this->arr[13] += dv[1];
            this->arr[14] += dv[2];
        }

        //! Apply pre-translation specified by coordinates @dx, @dy and @dz as this = m * this
        //! (pre-multiply)
        template<typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        constexpr void pretranslate (const T& dx, const T& dy, const T& dz) noexcept
        {
            this->arr[12] += dx;
            this->arr[13] += dy;
            this->arr[14] += dz;
        }

        //! Apply translation specified by vector @dv as this = this * m (post-multiply)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void translate (const sm::vec<T, N>& dv) noexcept
        {
            mat<T, Nr, Nc> transmat = mat<T, Nr, Nc>::identity();
            transmat[12] = dv[0];
            transmat[13] = dv[1];
            transmat[14] = dv[2];

            *this *= transmat;
        }

        //! Apply translation specified by vector @dv provided as array of three coordinates as this
        //! = this * m (post-multiply)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void translate (const std::array<T, N>& dv) noexcept
        {
            mat<T, Nr, Nc> transmat = mat<T, Nr, Nc>::identity();
            transmat[12] = dv[0];
            transmat[13] = dv[1];
            transmat[14] = dv[2];

            *this *= transmat;
        }

        //! Apply translation specified by coordinates @dx, @dy and @dz. as this = this * m
        //! (post-multiply)
        template<typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        constexpr void translate (const T& dx, const T& dy, const T& dz) noexcept
        {
            mat<T, Nr, Nc> transmat = mat<T, Nr, Nc>::identity();
            transmat[12] = dx;
            transmat[13] = dy;
            transmat[14] = dz;
            *this *= transmat;
        }

        //! Scaling transformation by individual dims
        template<typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        constexpr void scale (const T& scl_x, const T& scl_y, const T& scl_z) noexcept
        {
            // This is the rotation matrix multiplied by a diagonalized matrix made from scl_x/y/z
            this->arr[0] *= scl_x;
            this->arr[1] *= scl_x;
            this->arr[2] *= scl_x;

            this->arr[4] *= scl_y;
            this->arr[5] *= scl_y;
            this->arr[6] *= scl_y;

            this->arr[8] *= scl_z;
            this->arr[9] *= scl_z;
            this->arr[10] *= scl_z;
        }

        //! Scaling transformation by vector. this = this * m (post-multiplication)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void scale (const sm::vec<T, N>& scl) noexcept
        {
            this->arr[0] *= scl[0];
            this->arr[1] *= scl[0];
            this->arr[2] *= scl[0];

            this->arr[4] *= scl[1];
            this->arr[5] *= scl[1];
            this->arr[6] *= scl[1];

            this->arr[8] *= scl[2];
            this->arr[9] *= scl[2];
            this->arr[10] *= scl[2];
        }

        //! Scaling transformation by array. this = this * m (post-multiplication)
        template<typename T, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void scale (const std::array<T, N>& scl) noexcept
        {
            this->arr[0] *= scl[0];
            this->arr[1] *= scl[0];
            this->arr[2] *= scl[0];

            this->arr[4] *= scl[1];
            this->arr[5] *= scl[1];
            this->arr[6] *= scl[1];

            this->arr[8] *= scl[2];
            this->arr[9] *= scl[2];
            this->arr[10] *= scl[2];
        }

        //! Scaling transformation by scalar. this = this * m (post-multiplication)
        template<typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        constexpr void scale (const T& scl) noexcept
        {
            this->arr[0] *= scl;
            this->arr[1] *= scl;
            this->arr[2] *= scl;

            this->arr[4] *= scl;
            this->arr[5] *= scl;
            this->arr[6] *= scl;

            this->arr[8] *= scl;
            this->arr[9] *= scl;
            this->arr[10] *= scl;
        }

        //! Compute determinant for 3x3 or 4x4 matrix @cm
        static constexpr F determinant (const sm::vec<F, Nr * Nc>& cm) noexcept
        {
            if constexpr (Nr != Nc) {
                []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }();
            }

            F det = F{0};

            if constexpr (Nr == 2) {
                det = ((cm[0] * cm[3]) - (cm[1] * cm[2]));

            } else if constexpr (Nr == 3) {
                det = (cm[0] * cm[4] * cm[8])
                + (cm[3] * cm[7] * cm[2])
                + (cm[6] * cm[1] * cm[5])
                - (cm[6] * cm[4] * cm[2])
                - (cm[0] * cm[7] * cm[5])
                - (cm[3] * cm[1] * cm[8]);

            } else if constexpr (Nr == 4) {
                // Configure the 3x3 matrices that have to be evaluated to get the 4x4 det.
                sm::vec<F, 9> cm33;

                // First 3x3 matrix
                cm33[0] = cm[5];
                cm33[1] = cm[6];
                cm33[2] = cm[7];
                cm33[3] = cm[9];
                cm33[4] = cm[10];
                cm33[5] = cm[11];
                cm33[6] = cm[13];
                cm33[7] = cm[14];
                cm33[8] = cm[15];

                det = cm[0] * mat<F, 3>::determinant (cm33);

                // Second 3x3
                cm33[0] = cm[1];
                cm33[1] = cm[2];
                cm33[2] = cm[3];
                cm33[3] = cm[9];
                cm33[4] = cm[10];
                cm33[5] = cm[11];
                cm33[6] = cm[13];
                cm33[7] = cm[14];
                cm33[8] = cm[15];

                det -= cm[4] * mat<F, 3>::determinant (cm33);

                // Third 3x3
                cm33[0] = cm[1];
                cm33[1] = cm[2];
                cm33[2] = cm[3];
                cm33[3] = cm[5];
                cm33[4] = cm[6];
                cm33[5] = cm[7];
                cm33[6] = cm[13];
                cm33[7] = cm[14];
                cm33[8] = cm[15];

                det += cm[8] * mat<F, 3>::determinant (cm33);

                // Final 3x3
                cm33[0] = cm[1];
                cm33[1] = cm[2];
                cm33[2] = cm[3];
                cm33[3] = cm[5];
                cm33[4] = cm[6];
                cm33[5] = cm[7];
                cm33[6] = cm[9];
                cm33[7] = cm[10];
                cm33[8] = cm[11];

                det -= cm[12] * mat<F, 3>::determinant (cm33);

            } else {
                []<bool flag = false>() { static_assert(flag, "implemented only for 2x2, 3x3, 4x4"); }();
            }

            return det;
        }

        //! Compute determinant for this->arr
        constexpr F determinant() const noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }
            return mat<F, Nr, Nc>::determinant (this->arr);
        }

        /*!
         * The adjugate is the transpose of the cofactor matrix. Recipe:
         * 1. Get the cofactor matrix (with this->cofactor())
         * 2. Obtain the adjugate matrix by transposing the cofactor matrix
         */
        constexpr sm::vec<F, Nr * Nc> adjugate() const noexcept
        {
            sm::vec<F, Nr * Nc> adj = {};
            if constexpr (Nr == Nc && Nr == 2) {
                // Simple recipe for 2x2:
                adj = { this->arr[3], -this->arr[1], -this->arr[2], this->arr[0] };
            } else {
                adj = mat<F, Nr, Nc>::transpose (this->cofactor());
            }
            return adj;
        }

        /*!
         * Compute the cofactor matrix of this->arr. Recipe:
         * 1. Create matrix of minors
         * 2. Multiply matrix of minors by a checkerboard pattern to give the cofactor matrix
         */
        constexpr sm::vec<F, Nr * Nc> cofactor() const noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            sm::vec<F, Nr * Nc> cofac;

            if constexpr (Nr == 3) {

                // Keep to column-major format for all matrices. The elements of the matrix
                // of minors is found, but the cofactor matrix is populated, applying the
                // alternating pattern of +/- as we go.

                // 0.
                sm::vec<F, 4> minor_elem;
                minor_elem[0] = this->arr[4];
                minor_elem[1] = this->arr[5];
                minor_elem[2] = this->arr[7];
                minor_elem[3] = this->arr[8];
                cofac[0] = mat<F, 2>::determinant (minor_elem);

                // 3. Next minor elem matrix has only 2 elements changed
                minor_elem[0] = this->arr[1];
                minor_elem[1] = this->arr[2];
                cofac[3] = -mat<F, 2>::determinant (minor_elem);

                // 6.
                minor_elem[2] = this->arr[4];
                minor_elem[3] = this->arr[5];
                cofac[6] = mat<F, 2>::determinant (minor_elem);

                // 1.
                minor_elem[0] = this->arr[3];
                minor_elem[1] = this->arr[5];
                minor_elem[2] = this->arr[6];
                minor_elem[3] = this->arr[8];
                cofac[1] = -mat<F, 2>::determinant (minor_elem);

                // 4.
                minor_elem[0] = this->arr[0];
                minor_elem[1] = this->arr[2];
                cofac[4] = mat<F, 2>::determinant (minor_elem);

                // 7.
                minor_elem[2] = this->arr[3];
                minor_elem[3] = this->arr[5];
                cofac[7] = -mat<F, 2>::determinant (minor_elem);

                // 2.
                minor_elem[0] = this->arr[3];
                minor_elem[1] = this->arr[4];
                minor_elem[2] = this->arr[6];
                minor_elem[3] = this->arr[7];
                cofac[2] = mat<F, 2>::determinant (minor_elem);

                // 5.
                minor_elem[0] = this->arr[0];
                minor_elem[1] = this->arr[1];
                cofac[5] = -mat<F, 2>::determinant (minor_elem);

                // 8.
                minor_elem[2] = this->arr[3];
                minor_elem[3] = this->arr[4];
                cofac[8] = mat<F, 2>::determinant (minor_elem);

            } else if constexpr (Nr == 4) {

                // Keep to column-major format for all matrices. The elements of the matrix
                // of minors is found, but the cofactor matrix is populated, applying the
                // alternating pattern of +/- as we go.

                // 0.
                sm::vec<F, 9> minor_elem;
                minor_elem[0] = this->arr[5];
                minor_elem[3] = this->arr[9];
                minor_elem[6] = this->arr[13];

                minor_elem[1] = this->arr[6];
                minor_elem[4] = this->arr[10];
                minor_elem[7] = this->arr[14];

                minor_elem[2] = this->arr[7];
                minor_elem[5] = this->arr[11];
                minor_elem[8] = this->arr[15];

                cofac[0] = mat<F, 3>::determinant (minor_elem);

                // 1. Next minor elem matrix has only 3 elements changed
                minor_elem[0] = this->arr[4];
                minor_elem[3] = this->arr[8];
                minor_elem[6] = this->arr[12];
                cofac[1] = -mat<F, 3>::determinant (minor_elem);

                // 2
                minor_elem[1] = this->arr[5];
                minor_elem[4] = this->arr[9];
                minor_elem[7] = this->arr[13];
                cofac[2] = mat<F, 3>::determinant (minor_elem);

                // 3
                minor_elem[2] = this->arr[6];
                minor_elem[5] = this->arr[10];
                minor_elem[8] = this->arr[14];
                cofac[3] = -mat<F, 3>::determinant (minor_elem);

                // 4.
                minor_elem[0] = this->arr[1];
                minor_elem[3] = this->arr[9];
                minor_elem[6] = this->arr[13];

                minor_elem[1] = this->arr[2];
                minor_elem[4] = this->arr[10];
                minor_elem[7] = this->arr[14];

                minor_elem[2] = this->arr[3];
                minor_elem[5] = this->arr[11];
                minor_elem[8] = this->arr[15];

                cofac[4] = -mat<F, 3>::determinant (minor_elem);

                // 5.
                minor_elem[0] = this->arr[0];
                minor_elem[3] = this->arr[8];
                minor_elem[6] = this->arr[12];
                cofac[5] = mat<F, 3>::determinant (minor_elem);

                // 6.
                minor_elem[1] = this->arr[1];
                minor_elem[4] = this->arr[9];
                minor_elem[7] = this->arr[13];
                cofac[6] = -mat<F, 3>::determinant (minor_elem);

                // 7.
                minor_elem[2] = this->arr[2];
                minor_elem[5] = this->arr[10];
                minor_elem[8] = this->arr[14];
                cofac[7] = mat<F, 3>::determinant (minor_elem);

                // 8.
                minor_elem[0] = this->arr[1];
                minor_elem[3] = this->arr[5];
                minor_elem[6] = this->arr[13];

                minor_elem[1] = this->arr[2];
                minor_elem[4] = this->arr[6];
                minor_elem[7] = this->arr[14];

                minor_elem[2] = this->arr[3];
                minor_elem[5] = this->arr[7];
                minor_elem[8] = this->arr[15];

                cofac[8] = mat<F, 3>::determinant (minor_elem);

                // 9.
                minor_elem[0] = this->arr[0];
                minor_elem[3] = this->arr[4];
                minor_elem[6] = this->arr[12];
                cofac[9] = -mat<F, 3>::determinant (minor_elem);

                // 10.
                minor_elem[1] = this->arr[1];
                minor_elem[4] = this->arr[5];
                minor_elem[7] = this->arr[13];
                cofac[10] = mat<F, 3>::determinant (minor_elem);

                // 11.
                minor_elem[2] = this->arr[2];
                minor_elem[5] = this->arr[6];
                minor_elem[8] = this->arr[14];
                cofac[11] = -mat<F, 3>::determinant (minor_elem);

                // 12.
                minor_elem[0] = this->arr[1];
                minor_elem[3] = this->arr[5];
                minor_elem[6] = this->arr[9];

                minor_elem[1] = this->arr[2];
                minor_elem[4] = this->arr[6];
                minor_elem[7] = this->arr[10];

                minor_elem[2] = this->arr[3];
                minor_elem[5] = this->arr[7];
                minor_elem[8] = this->arr[11];

                cofac[12] = -mat<F, 3>::determinant (minor_elem);

                // 13.
                minor_elem[0] = this->arr[0];
                minor_elem[3] = this->arr[4];
                minor_elem[6] = this->arr[8];
                cofac[13] = mat<F, 3>::determinant (minor_elem);

                // 14.
                minor_elem[1] = this->arr[1];
                minor_elem[4] = this->arr[5];
                minor_elem[7] = this->arr[9];
                cofac[14] = -mat<F, 3>::determinant (minor_elem);

                // 15.
                minor_elem[2] = this->arr[2];
                minor_elem[5] = this->arr[6];
                minor_elem[8] = this->arr[10];
                cofac[15] = mat<F, 3>::determinant (minor_elem);

            } else {
                []<bool flag = false>() { static_assert(flag, "cofactor provided only for 3x3 and 4x4 matrices"); }();
            }

            return cofac;
        }

        //! Compute the trace of the matrix (the sum of the diagonal elements)
        constexpr F trace() const noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            F tr = F{0};
            for (std::uint32_t i = 0; i < Nr * Nc; i += Nr + 1) {
                tr += this->arr[i];
            }
            return tr;
        }

        // Return mat with the order of the rows reversed
        constexpr mat<F, Nr, Nc> flipud() const noexcept
        {
            mat<F, Nr, Nc> m;
            for (std::uint32_t i = 0; i < Nr; ++i) { m.set_row (Nr - 1 - i, this->row (i)); }
            return m;
        }

        constexpr void flipud_inplace() noexcept
        {
            mat<F, Nr, Nc> m = this->flipud();
            (*this) = m;
        }

        // Return mat with the order of the cols reversed
        constexpr mat<F, Nr, Nc> fliplr() const noexcept
        {
            mat<F, Nr, Nc> m;
            for (std::uint32_t i = 0; i < Nc; ++i) { m.set_col (Nc - 1 - i, this->col (i)); }
            return m;
        }

        constexpr void fliplr_inplace() noexcept
        {
            mat<F, Nr, Nc> m = this->fliplr();
            (*this) = m;
        }

        /*!
         * Return the inverse matrix.
         *
         * Implement inversion using determinant method. inverse is (1/det) x adjugate
         * matrix.
         *
         * 1. Compute determinant of this->arr (if 0, then there's no inverse)
         * 2. Obtain the adjugate matrix
         * 3. Get the inverse by multiplying 1/determinant by the adjugate
         */
        constexpr mat<F, Nr, Nc> inverse() const noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            F det = this->determinant();
            mat<F, Nr, Nc> m;
            if (det == F{0}) {
                // The transform matrix has no inverse (determinant is 0)
                m.arr.fill (F{0});
            } else {
                m.arr = this->adjugate();
                m *= (F{1} / det);
            }
            return m;
        }

        /*!
         * Turn the matrix into its inverse.
         *
         * Implement inversion using determinant method. inverse is (1/det) x adjugate
         * matrix.
         *
         * 1. Compute determinant of this->arr (if 0, then there's no inverse)
         * 2. Obtain the adjugate matrix
         * 3. Get the inverse by multiplying 1/determinant by the adjugate
         */
        constexpr void inverse_inplace() noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            F det = this->determinant();
            if (det == F{0}) {
                // The transform matrix has no inverse (determinant is 0)
                this->arr.fill (F{0});
            } else {
                this->arr = this->adjugate();
                *this *= (F{1} / det);
            }
        }

        /*!
         * Compute the complex eigenvalues of this square Nr x Nr matrix of real numbers.
         *
         * Returns a vector of Nr complex eigenvalues.
         *
         * Uses the Faddeev-LeVerrier algorithm to compute the characteristic polynomial det(A -
         * lambda*I) = 0, then solves for roots using polysolve.
         *
         * The eigenvalues will be returned with lexicographic ordering, which is ensured in sm::polysolve::sort_roots:
         *
         * Sort complex roots in standard order:
         * Lexicographic ordering by (real, imag) components.
         * This places real roots first in ascending order, followed by complex roots.
         * Complex conjugate pairs naturally appear adjacent.
         */
        template<typename Fy=F> requires std::is_floating_point_v<Fy>
        sm::vec<std::complex<F>, Nr> eigenvalues() const noexcept
        {
            static_assert ((Nr == Nc) && (Nr >= 2u), "eigenvalues method is valid only for square matrices");

            // Use Faddeev-LeVerrier algorithm to get characteristic polynomial
            std::vector<F> coeffs(Nr + 1, F{0});
            coeffs[Nr] = F{1};  // Leading coefficient

            sm::mat<F, Nr> M = sm::mat<F, Nr>::identity();

            for (std::uint32_t k = 1u; k <= Nr; ++k) {
                M = (*this) * M;  // M_k = A * M_{k-1}, where M_0 = I
                coeffs[Nr - k] = -M.trace() / static_cast<F>(k);

                if (k < Nr) {
                    // M = M_k + c_{n-k} * I
                    for (std::uint32_t d = 0u; d < (Nr * Nr); d += (Nr + 1)) { // accesses diagonal elements
                        M[d] += coeffs[Nr - k];
                    }
                }
            }

            std::vector<std::complex<F>> roots_vvec = sm::polysolve::solve<F> (coeffs);

            // Convert from std::vector to sm::vec for return type
            sm::vec<std::complex<F>, Nr> roots;
            for (std::uint32_t k = 0u; k < Nr; ++k) { roots[k] = roots_vvec[k]; }

            return roots;
        }

        // We could also have a specialization to compute Eigenvalues of a complex matrix:
        template<typename Fy=F> requires sm::is_complex<Fy>::value
        sm::vec<F, Nr> eigenvalues() const noexcept
        {
            static_assert (false, "mat<>::eigenvalues for a complex matrix is not yet implemented");
        }

        // in row_echelon_form_inplace we need the underlying type of std::complex<T>
        template<typename T> struct value_type_of { using type = T; };
        template<typename T> struct value_type_of<std::complex<T>> { using type = typename std::complex<T>::value_type; };

        // Convert *this to (unreduced) row echelon form using Gaussian elimination, updating *this
        template<typename Fy=F> requires (Nc >= Nr)
        void row_echelon_form_inplace() noexcept
        {
            std::uint32_t r = 0u; // Initialization of the pivot row
            std::uint32_t c = 0u; // Initialization of the pivot column

            std::uint32_t i_piv = 0u;
            std::uint32_t r_piv = 0u;
            sm::vec<F, Nc> t_row; // temp row

            using F_el = typename value_type_of<F>::type;
            sm::vec<F_el, Nr> t_col; // temp col for norms of values. This will be real whether F is real or std::complex

            // Converted from the Pseudocode on https://en.wikipedia.org/wiki/Gaussian_elimination
            while (r < Nr && c < Nc) {
                // Find the pivot for col c - the row in column c that has the greated abs. value
                for (std::uint32_t i = r; i < Nr; ++i) { t_col[i - r] = std::norm ((*this)(i, c)); }
                i_piv = t_col.argmax (Nr - r); // find index of max element in first (Nr - r) elements of t_col
                r_piv = i_piv + r;

                if (t_col[i_piv] == F_el{0}) {
                    // No pivot in this column, pass to next column
                    c++;
                } else {
                    if (i_piv != 0u) { // and thus r_piv != r
                        // swap rows (r, r_piv);
                        t_row = this->row (r_piv);
                        this->set_row (r_piv, this->row (r));
                        this->set_row (r, t_row);
                    } // else no need to swap rows

                    // Do for all rows below pivot:
                    for (std::uint32_t i = r + 1u; i < Nr; i++) {
                        F f = (*this)(i, c) / (*this)(r, c);
                        // Fill the lower part of pivot column with zeros:
                        (*this)(i, c) = F{0};
                        // Do for all remaining elements in current row:
                        for (std::uint32_t j = c + 1u; j < Nc; j++) { (*this)(i, j) -= (*this)(r, j) * f; }
                    }
                    // Increase pivot row and column
                    r++;
                    c++;
                }
            }
        }

        // Convert a copy of this into (unreduced) row echelon form, using Gaussian elimination. Return the result.
        sm::mat<F, Nr, Nc> row_echelon_form() const noexcept
        {
            sm::mat<F, Nr, Nc> ref = *this;
            ref.row_echelon_form_inplace();
            return ref;
        }

        // Divide each row, r,  of *this by the diagonal element (r, r)
        template<typename Fy=F> requires (Nc >= Nr)
        void divide_rows_by_diagonals_inplace() noexcept
        {
            using F_el = typename value_type_of<F>::type;
            for (std::uint32_t r = 0; r < Nr; ++r) {
                F f = (*this)(r, r);
                f = std::abs(f) > F_el{0} ? f : F{1};
                for (std::uint32_t c = 0; c < Nc; ++c) { (*this)(r, c) /= f; }
            }
        }

        // Convert *this into reduced row echelon form
        template<typename Fy=F> requires (Nc >= Nr)
        void reduced_row_echelon_form_inplace() noexcept
        {
            this->row_echelon_form_inplace();
            this->divide_rows_by_diagonals_inplace();
        }

        // Convert a copy of *this into reduced row echelon form and return the result
        sm::mat<F, Nr, Nc> reduced_row_echelon_form() const noexcept
        {
            sm::mat<F, Nr, Nc> rref = *this;
            rref.row_echelon_form_inplace();
            rref.divide_rows_by_diagonals_inplace();
            return rref;
        }

        /*!
         * Using back-substitution, solve the equation Ax = B, where A and B are represented in
         * *this in the usual way, with A being a square matrix on the left and B the right-most
         * column. *this should thus be the 'augmented matrix'. This matrix should have been reduced
         * to row_echelon_form before calling back_substitution().
         *
         * \return A vec of the solutions, x. NaNs in result mean there was no solution. Currently,
         * I don't represent a free variable. Is that possible? I *could* use limits::max?
         */
        template<typename Fy=F> requires (Nc == Nr + 1)
        sm::vec<F, Nr> back_substitution() const noexcept
        {
            using F_el = typename value_type_of<F>::type;
            constexpr F_el eps = F_el{1e-14}; // needs to be F_el if F is complex

            sm::vec<F, Nr> x = {};

            for (std::uint32_t i = (Nr - 1u); i != std::numeric_limits<std::uint32_t>::max(); i--) {
                const std::uint32_t de = (i * Nr) + i;        // diagonal element A(r, r)
                const std::uint32_t le = ((Nc - 1) * Nr) + i; // last element A(r, Nc - 1)
                if (std::abs (this->arr[de]) > eps) { // std::abs not sm::cem::abs as F may be complex
                    const std::uint32_t n = Nr - i - 1;
                    x[i] = this->arr[le];
                    for (std::uint32_t j = 0; j < n; ++j) {
                        x[i] -= this->arr[(Nr - 1 - j) * Nr + i] * x[i + n - j]; // sum element is A(i, i + n - j)
                    }
                    x[i] /= this->arr[de];
                } else {
                    // arr[de] == 0. If the value in the right-most column is 0 AND the value in the
                    // diagonal is 0, then we have a free value and x[i] remains 0. If the value in
                    // the right most column is != 0, but arr[de] == 0, we have no solution.
                    if constexpr (sm::is_complex<F>::value) {
                        if (this->arr[le] != F{0}) { x[i] = F{std::numeric_limits<F_el>::quiet_NaN()}; }
                    } else {
                        if (this->arr[le] != F{0}) { x[i] = std::numeric_limits<F>::quiet_NaN(); } // else x[i] remains 0
                    }
                }
            }

            return x;
        }

        /*!
         * Find the eigenvectors for the set of eigenvalues found for this matrix of real values.
         * Returns a normalized eigenvector as a complex vector.
         */
        template<typename Fy=F> requires std::is_floating_point_v<Fy>
        sm::vec<std::complex<F>, Nr> eigenvector (const std::complex<F>& lambda) const noexcept
        {
            static_assert ((Nr == Nc) && (Nr >= 2u), "eigenvector method is valid only for square matrices");

            // Let A = (*this)
            // Find non-zero X that satisfies A X = lamba X;
            // I.e. (A - lambda * I) X = 0

            // Create augmented matrix. Here's (A...
            sm::mat<std::complex<F>, Nr, Nc + 1> aug;

            for (std::uint32_t c = 0; c < Nc; ++c) {
                for (std::uint32_t r = 0; r < Nr; ++r) {
                    aug(r, c) = (*this)(r, c);
                }
            }
            // ... and here's: - lambda I)
            for (std::uint32_t d = 0u; d < (Nr * Nr); d += (Nr + 1)) { // accesses diagonal elements
                aug[d] -= lambda;
            }
            // Last col of augmented matrix contains zeros
            for (std::uint32_t r = 0; r < Nr; ++r) {
                aug(r, Nc) = std::complex<F>{ F{0}, F{0} };
            }

            // Change the augmented matrix into row echelon form
            aug.row_echelon_form_inplace();

            // The row in the matrix for the lambda we've been passed will be all zeros and so that v is
            // a 'free value'. It will be the bottom row, so set these two elements to the value 1:
            aug(Nr - 1, Nc - 1) = F{1};
            aug(Nr - 1, Nc) = F{1};

            sm::vec<std::complex<F>, Nr> v = aug.back_substitution();

            // Normalize v
            using F_el = typename value_type_of<F>::type;
            constexpr F_el my_epsilon = F_el{1e-14}; // needs to be F_el if F is complex
            F_el normsq = F_el{0};
            for (std::uint32_t i = 0; i < Nr; ++i) { normsq += std::norm (v[i]); }
            F_el norm = std::sqrt (normsq);
            if (norm > my_epsilon) { v /= norm; }

            return v;
        }

        // Get eigenvector of a complex matrix, given a complex eigenvalue (placeholder)
        template<typename Fy=F> requires sm::is_complex<Fy>::value
        sm::vec<F, Nr> eigenvector (const F& /* lambda */) const noexcept
        {
            static_assert(false, "mat<>::eigenvector for a complex matrix is not yet implemented");
        }

        /*!
         * Compute both eigenvalues and their corresponding eigenvectors.
         * Returns a vector of 4 pairs, each containing an eigenvalue and its eigenvector.
         */
        struct eigenpair
        {
            static_assert ((Nr == Nc) && (Nr >= 2u), "eigenpair is valid only for square matrices");
            std::complex<F> eigenvalue = {};
            sm::vec<std::complex<F>, Nr> eigenvector = {};
        };

        sm::vec<eigenpair, Nr> eigenpairs() const noexcept
        {
            static_assert ((Nr == Nc) && (Nr >= 2u), "eigenpairs method is valid only for square matrices");

            sm::vec<eigenpair, Nr> pairs = {};
            sm::vec<std::complex<F>, Nr> lambdas = this->eigenvalues();

            for (std::uint32_t i = 0; i < Nr; ++i) {
                pairs[i].eigenvalue = lambdas[i];
                pairs[i].eigenvector = this->eigenvector (lambdas[i]);
            }

            return pairs;
        }

        // Compute the reflection across the origin-cutting-plane defined by the unit normal n.
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == 2) && (Nc == 2)
        static constexpr mat<F, 2> reflection (const sm::vec<T, 2>& n) noexcept
        {
            sm::mat<F, 2> r;
            // Reflection matrix = I - 2 * N * N^T
            r[0] = F{1} - n[0] * n[0] * F{2};
            r[1] =        n[1] * n[0] * F{2};

            r[2] =        n[0] * n[1] * F{2};
            r[3] = F{1} - n[1] * n[1] * F{2};

            return r;
        }

        // Compute the reflection across the origin-cutting-plane defined by the unit normal n.
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == 3) && (Nc == 3)
        static constexpr mat<F, 3> reflection (const sm::vec<T, 3>& n) noexcept
        {
            sm::mat<F, 3> r;
            // Reflection matrix = I - 2 * N * N^T
            r[0] = F{1} - n[0] * n[0] * F{2};
            r[1] =        n[1] * n[0] * F{2};
            r[2] =        n[2] * n[0] * F{2};

            r[3] =        n[0] * n[1] * F{2};
            r[4] = F{1} - n[1] * n[1] * F{2};
            r[5] =        n[2] * n[1] * F{2};

            r[6] =        n[0] * n[2] * F{2};
            r[7] =        n[1] * n[2] * F{2};
            r[8] = F{1} - n[2] * n[2] * F{2};

            return r;
        }

        // Set this mat up as a reflection transformation. Any existing transformation in the mat will be lost.
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        static constexpr mat<F, Nr> reflection (const sm::vec<T, 3>& p, const sm::vec<T, 3> n) noexcept
        {
            // Order of operations: Translate -p (so that we reflect about 0), reflect about 0, untranslate.
            sm::mat<F, Nr> tr1 = sm::mat<F, Nr>::identity();
            tr1.translate (-p);
            sm::mat<F, Nr> refl (sm::mat<F, 3>::reflection (n));
            sm::mat<F, Nr> tr2 = sm::mat<F, Nr>::identity();
            tr2.translate (p);
            return /* tr1.inverse() or tr2 */ tr2 * refl * tr1;
        }

        /*!
         * Place a pure rotation q (with no translation) into a mat<F> and return it.
         *
         * This algorithm was obtained from:
         * http://www.j3d.org/matrix_faq/matrfaq_latest.html#Q54 (but was it transposed?
         * seems so. See also https://www.songho.ca/opengl/gl_quaternion.html#overview
         * and https://danceswithcode.net/engineeringnotes/quaternions/quaternions.html)
         */
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == Nc) && (Nr == 3 || Nr == 4)
        static constexpr mat<F, Nr> pure_rotation (const sm::quaternion<T>& q) noexcept
        {
            const F qx = static_cast<F>(q.x);
            const F qy = static_cast<F>(q.y);
            const F qz = static_cast<F>(q.z);
            const F qw = static_cast<F>(q.w);
            const F f2x = qx * F{2};
            const F f2y = qy * F{2};
            const F f2z = qz * F{2};
            const F f2xw = f2x * qw;
            const F f2yw = f2y * qw;
            const F f2zw = f2z * qw;
            const F f2xx = f2x * qx;
            const F f2xy = f2x * qy;
            const F f2xz = f2x * qz;
            const F f2yy = f2y * qy;
            const F f2yz = f2y * qz;
            const F f2zz = f2z * qz;

            mat<F, Nr> m;
            if constexpr (Nr == 4) {
                m[0]  = F{1} - (f2yy + f2zz);
                m[1]  =         f2xy + f2zw;
                m[2]  =         f2xz - f2yw;
                m[3]  = F{0};
                m[4]  =         f2xy - f2zw;
                m[5]  = F{1} - (f2xx + f2zz);
                m[6]  =         f2yz + f2xw;
                m[7]  = F{0};
                m[8]  =         f2xz + f2yw;
                m[9]  =         f2yz - f2xw;
                m[10] = F{1} - (f2xx + f2yy);
                m[11] = F{0};
                m[12] = F{0};
                m[13] = F{0};
                m[14] = F{0};
                m[15] = F{1};
            } else if constexpr (Nr == 3) {
                m[0] = F{1} - (f2yy + f2zz);
                m[1] =         f2xy + f2zw;
                m[2] =         f2xz - f2yw;
                m[3] =         f2xy - f2zw;
                m[4] = F{1} - (f2xx + f2zz);
                m[5] =         f2yz + f2xw;
                m[6] =         f2xz + f2yw;
                m[7] =         f2yz - f2xw;
                m[8] = F{1} - (f2xx + f2yy);
            }
            return m;
        }

        //! Apply the rotation q to this as a pre-multiplication: this = R * this
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == 4) && (Nc == 4)
        constexpr void prerotate (const sm::quaternion<T>& q) noexcept { *this = this->pure_rotation (q) * *this; }

        /*!
         * Pre-rotate an angle theta radians about axis (specified as std::array). By default, axis
         * is not required to be normalized because quaternion::rotate will do this.
         *
         * Result is this = R * this  (rotation pre-multiplies)
         *
         * \tparam renorm If true, renormalize axis to length 1, if false, assume axis has already
         * been renormalized
         *
         * \tparam T type for operations, usually compiler-detected from axis and theta
         *
         * \tparam N Number of elements in the axis vector, compiler-detected from axis. Allows
         * passing of 3D and (3+1)D vectors
         */
        template <bool renorm = true, typename T = F, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void prerotate (const std::array<T, N>& axis, const T& theta) noexcept
        {
            sm::quaternion<T> q;
            q.template rotate<std::array<T, N>, renorm> (axis, theta);
            this->prerotate<T> (q);
        }

        /*!
         * Pre-rotate an angle theta radians about axis (specified as sm::vec). By default, axis is
         * not required to be normalized because quaternion::rotate will do this.
         *
         * Result is this = R * this  (rotation pre-multiplies)
         *
         * \tparam renorm If true, renormalize axis to length 1, if false, assume axis has already
         * been renormalized
         *
         * \tparam T type for operations, usually compiler-detected from axis and theta
         *
         * \tparam N Number of elements in the axis vector, compiler-detected from axis. Allows
         * passing of 3D and (3+1)D vectors
         */
        template <bool renorm = true, typename T = F, std::size_t N = 3> requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == 4) && (Nc == 4)
        constexpr void prerotate (const sm::vec<T, N>& axis, const T& theta) noexcept
        {
            sm::quaternion<T> q;
            q.template rotate<sm::vec<T, N>, renorm> (axis, theta);
            this->prerotate<T> (q);
        }

        //! Rotation by post-multiplication of a pure rotation matrix: this = this * R
        template <typename T> requires std::is_arithmetic_v<T> && (Nr == Nc) && (Nr == 3 || Nr == 4)
        constexpr void rotate (const sm::quaternion<T>& q) noexcept { *this *= this->pure_rotation (q); }

        /*!
         * Rotate an angle theta radians about axis (specified as std::array). By default, the axis
         * is not required to be normalized because quaternion::rotate will do this.
         *
         * Result: this = this * R (post-multiplication)
         *
         * \tparam renorm If true, renormalize axis to length 1, if false, assume axis has already
         * been renormalized
         *
         * \tparam T type for operations, usually compiler-detected from axis and theta
         *
         * \tparam N Number of elements in the axis vector, compiler-detected from axis. Allows
         * passing of 3D and (3+1)D vectors
         */
        template <bool renorm = true, typename T = F, std::size_t N = 3>
        requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == Nc) && (Nr == 3 || Nr == 4)
        constexpr void rotate (const std::array<T, N>& axis, const T& theta) noexcept
        {
            sm::quaternion<T> q;
            q.template rotate<std::array<T, N>, renorm> (axis, theta);
            this->rotate<T> (q);
        }

        /*!
         * Rotate an angle theta radians about axis (specified as sm::vec). By default, the axis is
         * not required to be normalized because quaternion::rotate will do this.
         *
         * Result: this = this * R (post-multiplication)
         *
         * \tparam renorm If true, renormalize axis to length 1, if false, assume axis has already
         * been renormalized
         *
         * \tparam T type for operations, usually compiler-detected from axis and theta
         *
         * \tparam N Number of elements in the axis vector, compiler-detected from axis. Allows
         * passing of 3D and (3+1)D vectors
         */
        template <bool renorm = true, typename T = F, std::size_t N = 3>
        requires std::is_arithmetic_v<T> && (N == 3 || N == 4) && (Nr == Nc) && (Nr == 3 || Nr == 4)
        constexpr void rotate (const sm::vec<T, N>& axis, const T& theta) noexcept
        {
            sm::quaternion<T> q;
            q.template rotate<sm::vec<T, N>, renorm> (axis, theta);
            this->rotate<T> (q);
        }

        //! Set this matrix up so that it would rotate a 2D vector by rot_rad radians, anticlockwise.
        template <typename T = F> requires std::is_arithmetic_v<T> && (Nr == 2) && (Nc == 2)
        constexpr void rotate (const T rot_rad) noexcept
        {
            this->arr[0] = sm::cem::cos (rot_rad);
            this->arr[1] = sm::cem::sin (rot_rad);
            this->arr[2] = -this->arr[1]; // -sin
            this->arr[3] = this->arr[0];
        }

        //! Returns the linear part of the 4x4 or 3x3 matrix (the top left 3x3 or 2x2 matrix)
        constexpr sm::mat<F, Nr - 1> linear() const noexcept
        {
            if constexpr (Nr != Nc || (Nr != 4 && Nr != 3) ) { []<bool flag = false>() { static_assert(flag, "valid only for 3x3/4x4 matrices"); }(); }

            sm::mat<F, Nr - 1> m;

            if constexpr (Nr == 4) {
                m[0] = this->arr[0];
                m[1] = this->arr[1];
                m[2] = this->arr[2];
                m[3] = this->arr[4];
                m[4] = this->arr[5];
                m[5] = this->arr[6];
                m[6] = this->arr[8];
                m[7] = this->arr[9];
                m[8] = this->arr[10];
            } else if constexpr (Nr == 3) {
                m[0] = this->arr[0];
                m[1] = this->arr[1];
                m[2] = this->arr[3];
                m[3] = this->arr[4];
            } else {
                []<bool flag = false>() { static_assert(flag, "valid only for 3x3/4x4 matrices"); }();
            }

            return m;
        }

        //! Returns the translation part of the 4x4 matrix (top three rows of last column)
        constexpr sm::vec<F, 3> translation() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            return { this->arr[12], this->arr[13], this->arr[14] };
        }

        //! Returns a ready-to-use translation matrix
        static constexpr mat<F, 4> translation (const sm::vec<F, 3>& t)
        {
            if constexpr (Nr != 4 || Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::mat<F, 4> m;
            m.pretranslate (t);
            return m;
        }

        static constexpr mat<F, 4> translation (const sm::vec<F, 4>& t)
        {
            if constexpr (Nr != 4 || Nc != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::mat<F, 4> m;
            m.pretranslate (t);
            return m;
        }

        //! Returns a ready-to-use rotation matrix
        template<typename Fy> requires std::is_floating_point_v<Fy>
        static constexpr mat<F, 4> rotation (const sm::vec<Fy, 3>& axis, const Fy& theta)
        {
            if constexpr ((Nr != 4 && Nr != 3) || Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for a 3x3 or 4x4 matrix"); }(); }
            sm::mat<F, 4> m = sm::mat<F, 4>::identity();
            m.rotate (axis, theta);
            return m;
        }

        /*!
         * Returns either the rotation part of the 4x4 matrix (the top left 3x3 matrix, as returned
         * by mat::linear) as a quaternion or the entire 3x3 matrix as a quaternion.
         *
         * In a 4x4 matrix, this does the equivalent of this->linear().rotation()
         *
         * It assumes that your 4x4 matrix encodes rotations without scaling. You could use
         * mat<F, 4>::rotation() to first exclude a uniform or pre-applied scaling.
         *
         * It does *not* check that the matrix determinant is 1 (you could do that first if you need
         * to).
         *
         * It does *not* normalize the generated quaternion before returning it (you could do that
         * afterwards if you need to).
         *
         * Hat tip for the algorithm:
         * https://www.euclideanspace.com/maths/geometry/rotations/conversions/matrixToQuaternion/
         */
        template<typename Fy = F> requires std::is_floating_point_v<Fy>
        constexpr sm::quaternion<Fy> rotation() const noexcept
        {
            if constexpr ((Nr != 4 && Nr != 3) || Nr != Nc) {
                []<bool flag = false>() { static_assert(flag, "valid only for 3x3 and 4x4 matrices"); }();
            }

            sm::quaternion<Fy> q;

            if constexpr (Nr == 3) {

                Fy tr = this->trace();
                if (tr > Fy{0}) {
                    Fy S = sm::cem::sqrt (tr + Fy{1}) * Fy{2}; // S=4*qw
                    q.w = Fy{0.25} * S;
                    q.x = (arr[5] - arr[7]) / S;
                    q.y = (arr[6] - arr[2]) / S;
                    q.z = (arr[1] - arr[3]) / S;
                } else if ((arr[0] > arr[4]) && (arr[0] > arr[8])) {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[0] - arr[4] - arr[8]) * Fy{2}; // S=4*qx
                    q.w = (arr[5] - arr[7]) / S;
                    q.x = Fy{0.25} * S;
                    q.y = (arr[3] + arr[1]) / S;
                    q.z = (arr[6] + arr[2]) / S;
                } else if (arr[4] > arr[8]) {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[4] - arr[0] - arr[8]) * Fy{2}; // S=4*qy
                    q.w = (arr[6] - arr[2]) / S;
                    q.x = (arr[3] + arr[1]) / S;
                    q.y = Fy{0.25} * S;
                    q.z = (arr[7] + arr[5]) / S;
                } else {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[8] - arr[0] - arr[4]) * Fy{2}; // S=4*qz
                    q.w = (arr[1] - arr[3]) / S;
                    q.x = (arr[6] + arr[2]) / S;
                    q.y = (arr[7] + arr[5]) / S;
                    q.z = Fy{0.25} * S;
                }

            } else { // Nr == 4

                Fy tr = arr[0] + arr[5] + arr[10]; // Trace of the 3x3 [so not this->trace()]

                if (tr > Fy{0}) {
                    Fy S = sm::cem::sqrt (tr + Fy{1}) * Fy{2}; // S=4*qw
                    q.w = Fy{0.25} * S;
                    q.x = (arr[6] - arr[9]) / S;
                    q.y = (arr[8] - arr[2]) / S;
                    q.z = (arr[1] - arr[4]) / S;
                } else if ((arr[0] > arr[5]) && (arr[0] > arr[10])) {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[0] - arr[5] - arr[10]) * Fy{2}; // S=4*qx
                    q.w = (arr[6] - arr[9]) / S;
                    q.x = Fy{0.25} * S;
                    q.y = (arr[4] + arr[1]) / S;
                    q.z = (arr[8] + arr[2]) / S;
                } else if (arr[5] > arr[10]) {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[5] - arr[0] - arr[10]) * Fy{2}; // S=4*qy
                    q.w = (arr[8] - arr[2]) / S;
                    q.x = (arr[4] + arr[1]) / S;
                    q.y = Fy{0.25} * S;
                    q.z = (arr[9] + arr[6]) / S;
                } else {
                    Fy S = sm::cem::sqrt (Fy{1} + arr[10] - arr[0] - arr[5]) * Fy{2}; // S=4*qz
                    q.w = (arr[1] - arr[4]) / S;
                    q.x = (arr[8] + arr[2]) / S;
                    q.y = (arr[9] + arr[6]) / S;
                    q.z = Fy{0.25} * S;
                }
            }
            return q;
        }

        //! Obtain the rotation, excluding any uniform, or non-uniform-but-applied-before-rotations scaling.
        constexpr sm::mat<F, 3> rotation_mat33() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::vec<F, 3> c0 = { arr[0], arr[1], arr[2] };
            sm::vec<F, 3> c1 = { arr[4], arr[5], arr[6] };
            sm::vec<F, 3> c2 = { arr[8], arr[9], arr[10] };
            c0 /= c0.length();
            c1 /= c1.length();
            c2 /= c2.length();
            sm::mat<F, 3> m = { c0[0], c0[1], c0[2], c1[0], c1[1], c1[2], c2[0], c2[1], c2[2] };
            return m;
        }

        //! Obtain the rotation, excluding any uniform, or non-uniform-but-applied-before-rotations scaling.
        constexpr sm::mat<F, 4> rotation_mat44() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::vec<F, 3> c0 = { arr[0], arr[1], arr[2] };
            sm::vec<F, 3> c1 = { arr[4], arr[5], arr[6] };
            sm::vec<F, 3> c2 = { arr[8], arr[9], arr[10] };
            c0 /= c0.length();
            c1 /= c1.length();
            c2 /= c2.length();
            sm::mat<F, 4> m = {
                c0[0], c0[1], c0[2], F{0},
                c1[0], c1[1], c1[2], F{0},
                c2[0], c2[1], c2[2], F{0},
                F{0},  F{0},  F{0},  F{1}
            };
            return m;
        }

        //! Obtain scaling from this matrix, returning as a vector of scale factors
        constexpr sm::vec<F, 3> scaling_vec() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            return sm::vec<F, 3>{
                sm::cem::sqrt (arr[0] * arr[0] + arr[1] * arr[1] + arr[2] * arr[2]), // length of 1st col
                sm::cem::sqrt (arr[4] * arr[4] + arr[5] * arr[5] + arr[6] * arr[6]),
                sm::cem::sqrt (arr[8] * arr[8] + arr[9] * arr[9] + arr[10] * arr[10])
            };
        }

        //! Obtain scaling from this matrix, returning as a 3x3 mat33
        constexpr sm::mat<F, 3> scaling_mat33() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::mat<F, 3> m = {
                sm::cem::sqrt (arr[0] * arr[0] + arr[1] * arr[1] + arr[2] * arr[2]),   F{0}, F{0},
                F{0}, sm::cem::sqrt (arr[4] * arr[4] + arr[5] * arr[5] + arr[6] * arr[6]),   F{0},
                F{0}, F{0}, sm::cem::sqrt (arr[8] * arr[8] + arr[9] * arr[9] + arr[10] * arr[10])
            };
            return m;
        }

        //! Obtain scaling from this matrix, returning as a 4x4 mat
        constexpr sm::mat<F, 4> scaling_mat44() const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::mat<F, 4> m = {
                sm::cem::sqrt (arr[0] * arr[0] + arr[1] * arr[1] + arr[2] * arr[2]),   F{0}, F{0}, F{0},
                F{0}, sm::cem::sqrt (arr[4] * arr[4] + arr[5] * arr[5] + arr[6] * arr[6]),   F{0}, F{0},
                F{0}, F{0}, sm::cem::sqrt (arr[8] * arr[8] + arr[9] * arr[9] + arr[10] * arr[10]), F{0},
                F{0}, F{0}, F{0},                                                                  F{1}
            };
            return m;
        }

        //! Add m2 to this matrix
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr void operator+= (const mat<Fy, Nr, Nc>& m2) noexcept
        {
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { this->arr[i] += m2.arr[i]; }
        }

        //! Return this + m2
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr mat<F, Nr, Nc> operator+ (const mat<Fy, Nr, Nc>& m2) const noexcept
        {
            mat<F, Nr, Nc> m = {};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = this->arr[i] + m2.arr[i]; }
            return m;
        }

        //! Add scalar to this matrix
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr void operator+= (const Fy& f) noexcept
        {
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { this->arr[i] += f; }
        }

        //! Return this + scalar
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr mat<F, Nr, Nc> operator+ (const Fy& f) const noexcept
        {
            mat<F, Nr, Nc> m = {};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = this->arr[i] + f; }
            return m;
        }

        //! Subtract m2 from this matrix
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr void operator-= (const mat<Fy, Nr, Nc>& m2) noexcept
        {
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { this->arr[i] -= m2.arr[i]; }
        }

        //! Return this - m2
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr mat<F, Nr, Nc> operator- (const mat<Fy, Nr, Nc>& m2) const noexcept
        {
            mat<F, Nr, Nc> m = {};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = this->arr[i] - m2.arr[i]; }
            return m;
        }

        //! Subtract scalar from this matrix
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr void operator-= (const Fy& f) noexcept
        {
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { this->arr[i] -= f; }
        }

        //! Return this - scalar
        template<typename Fy=F> requires std::is_arithmetic_v<Fy>
        constexpr mat<F, Nr, Nc> operator- (const Fy& f) const noexcept
        {
            mat<F, Nr, Nc> m = {};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = this->arr[i] - f; }
            return m;
        }

        //! Right-multiply this->arr with m2 (only meaningful for square matrices)
        template<typename Fy=F, std::uint32_t Nry = Nr, std::uint32_t Ncy = Nc>
        requires (Nc == Nry) && (std::is_arithmetic_v<Fy> || (sm::is_complex<Fy>::value && sm::is_complex<F>::value))
        constexpr void operator*= (const mat<Fy, Nry, Ncy>& m2) noexcept
        {
            sm::vec<F, Nr * Ncy> m;

            if constexpr (Nr == 2 && Nc == 2 && Nry == 2 && Ncy == 2) {
                // Top row
                m[0] = this->arr[0] * m2.arr[0] + this->arr[2] * m2.arr[1];
                m[2] = this->arr[0] * m2.arr[2] + this->arr[2] * m2.arr[3];
                // Second row
                m[1] = this->arr[1] * m2.arr[0] + this->arr[3] * m2.arr[1];
                m[3] = this->arr[1] * m2.arr[2] + this->arr[3] * m2.arr[3];
            } else if constexpr (Nr == 3 && Nc == 3 && Nry == 3 && Ncy == 3) {
                // Top row
                m[0] = this->arr[0] * m2.arr[0] + this->arr[3] * m2.arr[1] + this->arr[6] * m2.arr[2];
                m[3] = this->arr[0] * m2.arr[3] + this->arr[3] * m2.arr[4] + this->arr[6] * m2.arr[5];
                m[6] = this->arr[0] * m2.arr[6] + this->arr[3] * m2.arr[7] + this->arr[6] * m2.arr[8];
                // Second row
                m[1] = this->arr[1] * m2.arr[0] + this->arr[4] * m2.arr[1] + this->arr[7] * m2.arr[2];
                m[4] = this->arr[1] * m2.arr[3] + this->arr[4] * m2.arr[4] + this->arr[7] * m2.arr[5];
                m[7] = this->arr[1] * m2.arr[6] + this->arr[4] * m2.arr[7] + this->arr[7] * m2.arr[8];
                // Third row
                m[2] = this->arr[2] * m2.arr[0] + this->arr[5] * m2.arr[1] + this->arr[8] * m2.arr[2];
                m[5] = this->arr[2] * m2.arr[3] + this->arr[5] * m2.arr[4] + this->arr[8] * m2.arr[5];
                m[8] = this->arr[2] * m2.arr[6] + this->arr[5] * m2.arr[7] + this->arr[8] * m2.arr[8];
            } else if constexpr (Nr == 4 && Nc == 4 && Nry == 4 && Ncy == 4) {
                // Top row
                m[0] = this->arr[0] * m2.arr[0] + this->arr[4] * m2.arr[1] + this->arr[8] * m2.arr[2] + this->arr[12] * m2.arr[3];
                m[4] = this->arr[0] * m2.arr[4] + this->arr[4] * m2.arr[5] + this->arr[8] * m2.arr[6] + this->arr[12] * m2.arr[7];
                m[8] = this->arr[0] * m2.arr[8] + this->arr[4] * m2.arr[9] + this->arr[8] * m2.arr[10] + this->arr[12] * m2.arr[11];
                m[12] = this->arr[0] * m2.arr[12] + this->arr[4] * m2.arr[13] + this->arr[8] * m2.arr[14] + this->arr[12] * m2.arr[15];
                // Second row
                m[1] = this->arr[1] * m2.arr[0] + this->arr[5] * m2.arr[1] + this->arr[9] * m2.arr[2] + this->arr[13] * m2.arr[3];
                m[5] = this->arr[1] * m2.arr[4] + this->arr[5] * m2.arr[5] + this->arr[9] * m2.arr[6] + this->arr[13] * m2.arr[7];
                m[9] = this->arr[1] * m2.arr[8] + this->arr[5] * m2.arr[9] + this->arr[9] * m2.arr[10] + this->arr[13] * m2.arr[11];
                m[13] = this->arr[1] * m2.arr[12] + this->arr[5] * m2.arr[13] + this->arr[9] * m2.arr[14] + this->arr[13] * m2.arr[15];
                // Third row
                m[2] = this->arr[2] * m2.arr[0] + this->arr[6] * m2.arr[1] + this->arr[10] * m2.arr[2] + this->arr[14] * m2.arr[3];
                m[6] = this->arr[2] * m2.arr[4] + this->arr[6] * m2.arr[5] + this->arr[10] * m2.arr[6] + this->arr[14] * m2.arr[7];
                m[10] = this->arr[2] * m2.arr[8] + this->arr[6] * m2.arr[9] + this->arr[10] * m2.arr[10] + this->arr[14] * m2.arr[11];
                m[14] = this->arr[2] * m2.arr[12] + this->arr[6] * m2.arr[13] + this->arr[10] * m2.arr[14] + this->arr[14] * m2.arr[15];
                // Bottom row
                m[3] = this->arr[3] * m2.arr[0] + this->arr[7] * m2.arr[1] + this->arr[11] * m2.arr[2] + this->arr[15] * m2.arr[3];
                m[7] = this->arr[3] * m2.arr[4] + this->arr[7] * m2.arr[5] + this->arr[11] * m2.arr[6] + this->arr[15] * m2.arr[7];
                m[11] = this->arr[3] * m2.arr[8] + this->arr[7] * m2.arr[9] + this->arr[11] * m2.arr[10] + this->arr[15] * m2.arr[11];
                m[15] = this->arr[3] * m2.arr[12] + this->arr[7] * m2.arr[13] + this->arr[11] * m2.arr[14] + this->arr[15] * m2.arr[15];
            } else {
                // General case left matrix is this->arr, right matrix is m2 (both same size and square)
                for (std::uint32_t r = 0; r < Nr; ++r) { // row in result matrix
                    for (std::uint32_t cy = 0; cy < Ncy; ++cy) { // col in result matrix
                        m.arr[(cy * Nr) + r] = F{0};
                        for (std::uint32_t i = 0; i < Nc; ++i) { // i iterates along row in left matrix and down col in right matrix
                            m.arr[(cy * Nr) + r] += this->arr[(i * Nr) + r] * m2.arr[(cy * Nry) + i];
                        }
                    }
                }
            }

            this->arr.swap (m);
        }

        //! Unary negate operator
        constexpr mat<F, Nr, Nc> operator-() const noexcept
        {
            mat<F, Nr, Nc> m{};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m.arr[i] = -this->arr[i]; }
            return m;
        }

        //! Right multiply this->arr with m2.arr
        template<typename Fy=F, std::uint32_t Nry = Nr, std::uint32_t Ncy = Nc>
        requires (Nc == Nry) && (std::is_arithmetic_v<Fy> || (sm::is_complex<Fy>::value && sm::is_complex<F>::value))
        constexpr mat<F, Nr, Ncy> operator* (const mat<Fy, Nry, Ncy>& m2) const noexcept
        {
            mat<F, Nr, Ncy> m;

            if constexpr (Nr == 2 && Nc == 2 && Nry == 2 && Ncy == 2) {
                // Top row
                m.arr[0] = this->arr[0] * m2.arr[0] + this->arr[2] * m2.arr[1];
                m.arr[2] = this->arr[0] * m2.arr[2] + this->arr[2] * m2.arr[3];
                // Second row
                m.arr[1] = this->arr[1] * m2.arr[0] + this->arr[3] * m2.arr[1];
                m.arr[3] = this->arr[1] * m2.arr[2] + this->arr[3] * m2.arr[3];

            } else if constexpr (Nr == 3 && Nc == 3 && Nry == 3 && Ncy == 3) {
                // Top row
                m.arr[0] = this->arr[0] * m2.arr[0] + this->arr[3] * m2.arr[1] + this->arr[6] * m2.arr[2];
                m.arr[3] = this->arr[0] * m2.arr[3] + this->arr[3] * m2.arr[4] + this->arr[6] * m2.arr[5];
                m.arr[6] = this->arr[0] * m2.arr[6] + this->arr[3] * m2.arr[7] + this->arr[6] * m2.arr[8];
                // Second row
                m.arr[1] = this->arr[1] * m2.arr[0] + this->arr[4] * m2.arr[1] + this->arr[7] * m2.arr[2];
                m.arr[4] = this->arr[1] * m2.arr[3] + this->arr[4] * m2.arr[4] + this->arr[7] * m2.arr[5];
                m.arr[7] = this->arr[1] * m2.arr[6] + this->arr[4] * m2.arr[7] + this->arr[7] * m2.arr[8];
                // Third row
                m.arr[2] = this->arr[2] * m2.arr[0] + this->arr[5] * m2.arr[1] + this->arr[8] * m2.arr[2];
                m.arr[5] = this->arr[2] * m2.arr[3] + this->arr[5] * m2.arr[4] + this->arr[8] * m2.arr[5];
                m.arr[8] = this->arr[2] * m2.arr[6] + this->arr[5] * m2.arr[7] + this->arr[8] * m2.arr[8];

            } else if constexpr (Nr == 4 && Nc == 4 && Nry == 4 && Ncy == 4) {

                // Top row
                m.arr[0] = this->arr[0] * m2.arr[0] + this->arr[4] * m2.arr[1] + this->arr[8] * m2.arr[2] + this->arr[12] * m2.arr[3];
                m.arr[4] = this->arr[0] * m2.arr[4] + this->arr[4] * m2.arr[5] + this->arr[8] * m2.arr[6] + this->arr[12] * m2.arr[7];
                m.arr[8] = this->arr[0] * m2.arr[8] + this->arr[4] * m2.arr[9] + this->arr[8] * m2.arr[10] + this->arr[12] * m2.arr[11];
                m.arr[12] = this->arr[0] * m2.arr[12] + this->arr[4] * m2.arr[13] + this->arr[8] * m2.arr[14] + this->arr[12] * m2.arr[15];
                // Second row
                m.arr[1] = this->arr[1] * m2.arr[0] + this->arr[5] * m2.arr[1] + this->arr[9] * m2.arr[2] + this->arr[13] * m2.arr[3];
                m.arr[5] = this->arr[1] * m2.arr[4] + this->arr[5] * m2.arr[5] + this->arr[9] * m2.arr[6] + this->arr[13] * m2.arr[7];
                m.arr[9] = this->arr[1] * m2.arr[8] + this->arr[5] * m2.arr[9] + this->arr[9] * m2.arr[10] + this->arr[13] * m2.arr[11];
                m.arr[13] = this->arr[1] * m2.arr[12] + this->arr[5] * m2.arr[13] + this->arr[9] * m2.arr[14] + this->arr[13] * m2.arr[15];
                // Third row
                m.arr[2] = this->arr[2] * m2.arr[0] + this->arr[6] * m2.arr[1] + this->arr[10] * m2.arr[2] + this->arr[14] * m2.arr[3];
                m.arr[6] = this->arr[2] * m2.arr[4] + this->arr[6] * m2.arr[5] + this->arr[10] * m2.arr[6] + this->arr[14] * m2.arr[7];
                m.arr[10] = this->arr[2] * m2.arr[8] + this->arr[6] * m2.arr[9] + this->arr[10] * m2.arr[10] + this->arr[14] * m2.arr[11];
                m.arr[14] = this->arr[2] * m2.arr[12] + this->arr[6] * m2.arr[13] + this->arr[10] * m2.arr[14] + this->arr[14] * m2.arr[15];
                // Bottom row
                m.arr[3] = this->arr[3] * m2.arr[0] + this->arr[7] * m2.arr[1] + this->arr[11] * m2.arr[2] + this->arr[15] * m2.arr[3];
                m.arr[7] = this->arr[3] * m2.arr[4] + this->arr[7] * m2.arr[5] + this->arr[11] * m2.arr[6] + this->arr[15] * m2.arr[7];
                m.arr[11] = this->arr[3] * m2.arr[8] + this->arr[7] * m2.arr[9] + this->arr[11] * m2.arr[10] + this->arr[15] * m2.arr[11];
                m.arr[15] = this->arr[3] * m2.arr[12] + this->arr[7] * m2.arr[13] + this->arr[11] * m2.arr[14] + this->arr[15] * m2.arr[15];

            } else {
                // General case left matrix is this->arr, right matrix is m2.arr
                for (std::uint32_t r = 0; r < Nr; ++r) {         // row in result matrix
                    for (std::uint32_t cy = 0; cy < Ncy; ++cy) { // col in result matrix
                        m.arr[(cy * Nr) + r] = F{0};
                        for (std::uint32_t i = 0; i < Nc; ++i) { // i iterates along row in left matrix and down col in right matrix
                            m.arr[(cy * Nr) + r] += this->arr[(i * Nr) + r] * m2.arr[(cy * Nry) + i];
                        }
                    }
                }
            }

            return m;
        }

        //! Do matrix times vector multiplication, v = mat * v1
        constexpr std::array<F, Nr> operator* (const std::array<F, Nr>& v1) const noexcept
        {
            std::array<F, Nr> v = {};
            for (std::uint32_t r = 0; r < Nr; ++r) {
                for (std::uint32_t c = 0; c < Nc; ++c) { v[r] += this->arr[r + c * Nr] * v1[c]; }
            }
            return v;
        }

        //! Do matrix times vector multiplication, v = mat * v1
        constexpr sm::vec<F, Nr> operator* (const sm::vec<F, Nr>& v1) const noexcept
        {
            sm::vec<F, Nr> v = {};
            for (std::uint32_t r = 0; r < Nr; ++r) {
                for (std::uint32_t c = 0; c < Nc; ++c) { v[r] += this->arr[r + c * Nr] * v1[c]; }
            }
            return v;
        }

        //! Do matrix times vector multiplication, v = mat * v1, for the special case that we have a 4x4 matrix and a 3D vector
        constexpr sm::vec<F, Nr> operator* (const sm::vec<F, Nr - 1>& v1) const noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            sm::vec<F, 4> v;
            v[0] = this->arr[0] * v1[0] + this->arr[4] * v1[1] + this->arr[8] * v1[2] + this->arr[12];
            v[1] = this->arr[1] * v1[0] + this->arr[5] * v1[1] + this->arr[9] * v1[2] + this->arr[13];
            v[2] = this->arr[2] * v1[0] + this->arr[6] * v1[1] + this->arr[10] * v1[2] + this->arr[14];
            v[3] = this->arr[3] * v1[0] + this->arr[7] * v1[1] + this->arr[11] * v1[2] + this->arr[15];
            return v;
        }

        //! *= operator for a scalar value.
        template <typename T=F> requires (std::is_arithmetic_v<T> || (sm::is_complex<T>::value && sm::is_complex<F>::value))
        constexpr void operator*= (const T& f) noexcept
        {
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { this->arr[i] *= f; }
        }

        //! * operator for a scalar value.
        template <typename T=F> requires (std::is_arithmetic_v<T> || (sm::is_complex<T>::value && sm::is_complex<F>::value))
        constexpr mat<F, Nr, Nc> operator* (const T& f) noexcept
        {
            mat<F, Nr, Nc> m = {};
            for (std::uint32_t i = 0; i < Nr * Nc; ++i) { m[i] = this->arr[i] * f; }
            return m;
        }

        /*!
         * Equality operator. True if all elements match. The template looks like a no-op, but it
         * prevents mat<F,4,4> == vec<F,16> from working. *Without* the template, the compiler will
         * use the vec<F,16> constructor to make a mat<F,4,4> and then execute this operator
         * function.
         */
        template<typename Fy=F> requires std::is_same_v<Fy, F>
        constexpr bool operator== (const mat<Fy, Nr, Nc>& rhs) const noexcept
        {
            std::uint32_t ndiff = 0;
            for (std::uint32_t i = 0; i < Nr * Nc && ndiff == 0; ++i) {
                ndiff += this->arr[i] == rhs.arr[i] ? 0 : 1;
            }
            return ndiff == 0;
        }

        //! Not equals
        template<typename Fy=F> requires std::is_same_v<Fy, F>
        constexpr bool operator!= (const mat<Fy, Nr, Nc>& rhs) const noexcept
        {
            std::uint32_t ndiff = 0;
            for (std::uint32_t i = 0; i < Nr * Nc && ndiff == 0; ++i) {
                ndiff += this->arr[i] == rhs.arr[i] ? 0 : 1;
            }
            return ndiff > 0;
        }

        //! Transpose this matrix
        constexpr void transpose_inplace() noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            constexpr std::uint32_t N_diamond = ((Nr * Nc) - Nr ) / 2;

            sm::vec<F, N_diamond> a;

            std::uint32_t i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    a[i++] = this->arr[c * Nr + r];
                    this->arr[c * Nr + r] = this->arr[r * Nr + c];
                }
            }
            i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    this->arr[r * Nr + c] = a[i++];
                }
            }
        }

        //! Return the matrix transposed
        constexpr mat<F, Nc, Nr> transpose() const noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            constexpr std::uint32_t N_diamond = ((Nr * Nc) - Nr ) / 2;

            sm::vec<F, N_diamond> a;

            mat<F, Nc, Nr> m = *this;

            std::uint32_t i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    a[i++] = this->arr[c * Nr + r];
                    m[c * Nr + r] = this->arr[r * Nr + c];
                }
            }
            i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    m[r * Nr + c] = a[i++];
                }
            }

            return m;
        }

        //! Transpose the matrix @cm, returning the transposed version.
        static constexpr sm::vec<F, Nr * Nc> transpose (const sm::vec<F, Nr * Nc>& cm) noexcept
        {
            if constexpr (Nr != Nc) { []<bool flag = false>() { static_assert(flag, "valid only for square matrices"); }(); }

            constexpr std::uint32_t N_diamond = ((Nr * Nc) - Nr ) / 2;

            sm::vec<F, N_diamond> a;

            sm::vec<F, Nr * Nc> m;

            // Copy diagonal to m
            for (std::uint32_t c = 0; c < Nc; ++c) { m[c * Nr + c] = cm[c * Nr + c]; }

            std::uint32_t i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    a[i++] = cm[c * Nr + r];
                    m[c * Nr + r] = cm[r * Nr + c];
                }
            }
            i = 0;
            for (std::uint32_t c = 0; c < (Nc / 2) + 1; ++c) {
                for (std::uint32_t r = c + 1; r < Nr; ++r) {
                    m[r * Nr + c] = a[i++];
                }
            }

            return m;
        }

        /*!
         * Make a (frustrum) perspective projection in this matrix
         *
         * @fov_deg Field of view, in degrees. Measured from the top of the field to
         * the bottom of the field (rather than from the left to the right).
         *
         * @aspect The field's aspect ratio. For a field which is wider than it is
         * high, this will be >1. That is, this is "the number of multiples of the
         * height that the width is"
         *
         * @z_near The near/projection plane.
         *
         * @z_far The far plane.
         */
        constexpr void perspective_inplace (F fov_deg, F aspect, F z_near, F z_far) noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            (*this) = sm::mat<F, 4>::perspective (fov_deg, aspect, z_near, z_far);
        }

        /*!
         * Make a (frustrum) perspective projection
         *
         * @fov_deg Field of view, in degrees. Measured from the top of the field to
         * the bottom of the field (rather than from the left to the right).
         *
         * @aspect The field's aspect ratio. For a field which is wider than it is
         * high, this will be >1. That is, this is "the number of multiples of the
         * height that the width is"
         *
         * @z_near The near/projection plane.
         *
         * @z_far The far plane.
         *
         * \return the perspective projection matrix
         */
        static constexpr sm::mat<F, 4> perspective (F fov_deg, F aspect, F z_near, F z_far) noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }

            sm::mat<F, 4> m = sm::mat<F, 4>::identity();

            // Bail out if the projection volume is zero-sized.
            if (z_near == z_far || aspect == F{0}) { return m; }

            F fov_rad_ov2 = fov_deg * sm::mathconst<F>::pi_over_360; // fov_deg/2 converted to radians
            F sine_fov = sm::cem::sin (fov_rad_ov2);
            if (sine_fov == F{0}) { return m; }
            F cotan_fov = sm::cem::cos (fov_rad_ov2) / sine_fov;
            F clip = z_far - z_near;

            // Build perspective matrix
            m.arr.fill (F{0});
            m.arr[0] = cotan_fov / aspect; // n/(width/2) = 2n/width, or generally 2n/r-l
            m.arr[5] = cotan_fov;          // n/(height/2) = 2n/height, or generally 2n/t-b
            // For fully general frustrum not centered on the z axis, we would add these:
            //m.arr[8] = r+l/r-l
            //m.arr[9] = t+b/t-b
            m.arr[10] = -(z_near + z_far) / clip;
            m.arr[11] = F{-1};
            m.arr[14] = -(F{2} * z_near * z_far) / clip;

            return m;
        }

        /*!
         * Make an orthographic projection into this matrix
         *
         * \param rt Right-top coordinate. rt[0] is 'x' and thus the right and rt[1] ('y') is the top
         *
         * \param lb Left-bottom coordinate. lb[0] is 'x' and thus the left and lb[1] 'y' and is the bottom
         *
         * \param z_far The 'far' z coordinate of the canonical viewing volume
         *
         * \param z_near The 'near' z coordinate of the canonical viewing volume
         */
        constexpr void orthographic_inplace (const sm::vec<F, 2>& lb, const sm::vec<F, 2>& rt,
                                             const F z_near, const F z_far) noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }
            (*this) = sm::mat<F, 4>::orthographic (lb, rt, z_near, z_far);
        }

        /*!
         * Make an orthographic projection, returning as mat
         *
         * \param rt Right-top coordinate. rt[0] is 'x' and thus the right and rt[1] ('y') is the top
         *
         * \param lb Left-bottom coordinate. lb[0] is 'x' and thus the left and lb[1] 'y' and is the bottom
         *
         * \param z_far The 'far' z coordinate of the canonical viewing volume
         *
         * \param z_near The 'near' z coordinate of the canonical viewing volume
         */
        static constexpr sm::mat<F, 4> orthographic (const sm::vec<F, 2>& lb, const sm::vec<F, 2>& rt,
                                                     const F z_near, const F z_far) noexcept
        {
            if constexpr (Nr != Nc || Nr != 4) { []<bool flag = false>() { static_assert(flag, "valid only for 4x4 matrices"); }(); }

            sm::mat<F, 4> m = sm::mat<F, 4>::identity();

            if (z_near == z_far) { return m; }

            // Build orthographic matrix
            m.arr.fill (F{0});
            m.arr[0] = F{2} / (rt[0] - lb[0]);                  //      2/(r-l)
            m.arr[5] = F{2} / (rt[1] - lb[1]);                  //      2/(t-b)
            m.arr[10] = F{-2} / (z_far - z_near);               //     -2/(f-n)
            m.arr[12] = -(rt[0] + lb[0]) / (rt[0] - lb[0]);     // -(r+l)/(r-l)
            m.arr[13] = -(rt[1] + lb[1]) / (rt[1] - lb[1]);     // -(t+b)/(t-b)
            m.arr[14] = -(z_far + z_near) / (z_far - z_near);   // -(f+n)/(f-n)
            m.arr[15] = F{1};

            return m;
        }

        //! Overload the stream output operator
        friend std::ostream& operator<< <F> (std::ostream& os, const mat<F, Nr, Nc>& tm);
    };

    template <typename F, std::uint32_t Nr, std::uint32_t Nc>
    std::ostream& operator<< (std::ostream& os, const mat<F, Nr, Nc>& tm)
    {
        os << tm.str();
        return os;
    }

} // namespace sm
