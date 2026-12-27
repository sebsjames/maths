// -*- C++ -*-
/*!
 * This file is part of sebsjames/maths, a library of maths code for modern C++
 *
 * See https://github.com/sebsjames/maths
 *
 * A quaternion class for computing rotations. Used in sm::mat and in the mathplot visualization
 * classes (mplot::Visual, mplot::HexGridVisual, etc).
 *
 * This quaternion class adopts the Hamiltonian convention - w,x,y,z.
 */
module;

#include <limits>
#include <cmath>
#include <array>
#include <iostream>
#include <sstream>
#include <type_traits>

export module sm.quaternion;

export import sm.mathconst;
import sm.constexpr_math;
export import sm.vec;

export namespace sm
{
    // Forward declare class and stream operator
    template <typename F>  requires std::is_floating_point_v<F> struct quaternion;
    template <typename F> std::ostream& operator<< (std::ostream&, const quaternion<F>&);

    /*!
     * Quaternion computations
     */
    template <typename F> requires std::is_floating_point_v<F>
    struct quaternion
    {
        //! A default quaternion has magnitude 1.
        constexpr quaternion() noexcept : w(F{1}), x(F{0}), y(F{0}), z(F{0}) {}

        //! Initialize the quaternion with explicit values for the elements
        constexpr quaternion (F _w, F _x, F _y, F _z) noexcept : w(_w), x(_x), y(_y), z(_z) {}

        /*!
         * A constructor that sets up a unit quaternion then applies a rotation (in radians) about
         * an axis.
         */
        constexpr quaternion (const sm::vec<F, 3>& axis, const F angle) noexcept : w(F{1}), x(F{0}), y(F{0}), z(F{0}) { this->rotate (axis, angle); }

        //! User-declared copy constructor
        constexpr quaternion (const quaternion<F>& rhs) noexcept : w(rhs.w), x(rhs.x), y(rhs.y), z(rhs.z) {}

        //! User-declared copy assignment constructor
        constexpr quaternion<F>& operator= (quaternion<F>& other) noexcept
        {
            w = other.w;
            x = other.x;
            y = other.y;
            z = other.z;
            return *this;
        }
        //! Explicitly defaulted  move constructor
        quaternion(quaternion<F>&& other) noexcept = default;
        //! Explicitly defaulted move assignment constructor
        quaternion<F>& operator=(quaternion<F>&& other) noexcept = default;

        alignas(F) F w;
        alignas(F) F x;
        alignas(F) F y;
        alignas(F) F z;

        /*!
         * Renormalize the quaternion, in case floating point precision errors have
         * caused it to have a magnitude significantly different from 1.
         */
        constexpr void renormalize() noexcept
        {
            F oneovermag = F{1} / sm::cem::sqrt (w * w + x * x + y * y + z * z);
            this->w *= oneovermag;
            this->x *= oneovermag;
            this->y *= oneovermag;
            this->z *= oneovermag;
        }

        /*!
         * The threshold outside of which the quaternion is no longer considered to be a
         * unit quaternion.
         */
        static constexpr F unit_thresh() noexcept
        {
            // Note: std::float16_t comes with C++23
            if constexpr (std::is_same<F, float>::value) {
                return F{1e-6};
            } else { // double
                return F{1e-14};
            }
        }

        //! Test to see if this quaternion is a unit quaternion.
        constexpr bool checkunit() const noexcept
        {
            bool rtn = true;
            F metric = F{1} - (w * w + x * x + y * y + z * z);

            if (sm::cem::abs(metric) > sm::quaternion<F>::unit_thresh()) {
                rtn = false;
            }
            return rtn;
        }

        //! Return a quaternion that contains the elements of this quaternion in type \tparam T
        template<typename T>
        constexpr quaternion<T> as() const noexcept
        {
            quaternion<T> qr;
            qr.w = static_cast<T>(this->w);
            qr.x = static_cast<T>(this->x);
            qr.y = static_cast<T>(this->y);
            qr.z = static_cast<T>(this->z);
            return qr;
        }

        //! Return this quaternion in single precision, float format
        constexpr quaternion<float> as_float() const noexcept { return this->as<float>(); }

        //! Return this quaternion in double precision, float format
        constexpr quaternion<double> as_double() const noexcept { return this->as<double>(); }

        //! Assignment operators
        void operator= (const quaternion<F>& q2) noexcept
        {
            this->w = q2.w;
            this->x = q2.x;
            this->y = q2.y;
            this->z = q2.z;
        }

        //! Equality operator. True if all elements match
        constexpr bool operator== (const quaternion<F>& rhs) const noexcept
        {
            return (sm::cem::abs(this->w - rhs.w) < std::numeric_limits<F>::epsilon()
                    && sm::cem::abs(this->x - rhs.x) < std::numeric_limits<F>::epsilon()
                    && sm::cem::abs(this->y - rhs.y) < std::numeric_limits<F>::epsilon()
                    && sm::cem::abs(this->z - rhs.z) < std::numeric_limits<F>::epsilon());
        }

        //! Not equals
        constexpr bool operator!= (const quaternion<F>& rhs) const noexcept
        {
            return (sm::cem::abs(this->w - rhs.w) >= std::numeric_limits<F>::epsilon()
                    || sm::cem::abs(this->x - rhs.x) >= std::numeric_limits<F>::epsilon()
                    || sm::cem::abs(this->y - rhs.y) >= std::numeric_limits<F>::epsilon()
                    || sm::cem::abs(this->z - rhs.z) >= std::numeric_limits<F>::epsilon());
        }

        //! Multiply this quaternion by other as: *this = *this * q2, i.e. q1 is *this
        constexpr void postmultiply (const quaternion<F>& q2) noexcept
        {
            // First make copies of w, x, y, z
            F q1_w = this->w;
            F q1_x = this->x;
            F q1_y = this->y;
            F q1_z = this->z;
            // Now compute
            this->w = q1_w * q2.w - q1_x * q2.x - q1_y * q2.y - q1_z * q2.z;
            this->x = q1_w * q2.x + q1_x * q2.w + q1_y * q2.z - q1_z * q2.y;
            this->y = q1_w * q2.y - q1_x * q2.z + q1_y * q2.w + q1_z * q2.x;
            this->z = q1_w * q2.z + q1_x * q2.y - q1_y * q2.x + q1_z * q2.w;
        }

        //! Multiply this quaternion by other as: *this = q1 * *this
        constexpr void premultiply (const quaternion<F>& q1) noexcept
        {
            // First make copies of w, x, y, z
            F q2_w = this->w;
            F q2_x = this->x;
            F q2_y = this->y;
            F q2_z = this->z;
            // Now compute
            this->w = q1.w * q2_w - q1.x * q2_x - q1.y * q2_y - q1.z * q2_z;
            this->x = q1.w * q2_x + q1.x * q2_w + q1.y * q2_z - q1.z * q2_y;
            this->y = q1.w * q2_y - q1.x * q2_z + q1.y * q2_w + q1.z * q2_x;
            this->z = q1.w * q2_z + q1.x * q2_y - q1.y * q2_x + q1.z * q2_w;
        }

        /*!
         * Overload * operator to multiply two quaternions, *this and q2.
         *
         * \return The quaternion that would be written into *this by this->postmultiply(q2)
         */
        template <typename Fy=F>
        constexpr quaternion<F> operator* (const quaternion<Fy>& q2) const noexcept
        {
            quaternion<F> q;
            q.w = this->w * q2.w - this->x * q2.x - this->y * q2.y - this->z * q2.z;
            q.x = this->w * q2.x + this->x * q2.w + this->y * q2.z - this->z * q2.y;
            q.y = this->w * q2.y - this->x * q2.z + this->y * q2.w + this->z * q2.x;
            q.z = this->w * q2.z + this->x * q2.y - this->y * q2.x + this->z * q2.w;
            return q;
        }

        /*!
         * Rotate a 3D vector. The vector may be passed as a 4D object (vec<Fy, 4>), in which case,
         * the last element is ignored.
         *
         * Note that compilers will optimize this code very well.
         *
         * It is ASSUMED that *this is a normalized quaternion. You are responsible for normalizing
         * this quaternion before rotating a vector with it.
         */
        template <typename Fy=F, std::size_t N = 3> requires (N == 3 || N == 4)
        constexpr sm::vec<F, N> rotate_vec (const sm::vec<Fy, N>& v_r) const noexcept
        {
            sm::quaternion<F> v_quat ( F{0}, static_cast<F>(v_r[0]), static_cast<F>(v_r[1]), static_cast<F>(v_r[2]) );
            sm::quaternion<F> v_rotated = (*this * v_quat) * this->conjugate();
            return { v_rotated.x, v_rotated.y, v_rotated.z };
        }

        //! Rotate a vector v_r by this quaternion, returning the resulting rotated vector
        template <typename Fy=F, std::size_t N = 3> requires (N == 3 || N == 4)
        constexpr sm::vec<F, N> operator* (const sm::vec<Fy, N>& v_r) const noexcept
        {
            return this->rotate_vec<Fy, N> (v_r);
        }

        //! Overload / operator. q1 is 'this->', so this is q = q1 / q2
        constexpr quaternion<F> operator/ (const quaternion<F>& q2) const noexcept
        {
            quaternion<F> q;
            F denom = (w*w + x*x + y*y + z*z);
            q.w = (this->w * q2.w + this->x * q2.x + this->y * q2.y + this->z * q2.z) / denom;
            q.x = (this->w * q2.x - this->x * q2.w - this->y * q2.z + this->z * q2.y) / denom;
            q.y = (this->w * q2.y + this->x * q2.z - this->y * q2.w - this->z * q2.x) / denom;
            q.z = (this->w * q2.z - this->x * q2.y + this->y * q2.x - this->z * q2.w) / denom;
            return q;
        }

        //! Division by a scalar
        constexpr quaternion<F> operator/ (const F f) const noexcept
        {
            quaternion<F> q;
            q.w = this->w / f;
            q.x = this->x / f;
            q.y = this->y / f;
            q.z = this->z / f;
            return q;
        }

        // Interpolate between this quaternion and the quaternion q2. spherical linear interpolation
        // This code was adapted from Eigen (thanks Eigen!)
        //
        // \return the interpolated quaternion, or a special quaternion with a
        // std::numeric_limits<F>::max() value indicating error. if rtn.w is max, then t was out of
        // range. If rtn.x is max, then *this is not a normalized quaternion. If rtn.y is max, then
        // q2 was not a normalized quaternion.
        constexpr quaternion<F> slerp (const quaternion<F>& q2, const F t) const noexcept
        {
            if (t < F{0} || t > F{1}) {
                // Return an invalid quaternion that indicates that t was out of range
                return quaternion<F>{ std::numeric_limits<F>::max(), F{0}, F{0}, F{0} }; // rtn.w is numeric_limits<F>::max
            }
            if (!this->checkunit()) {
                // Return an invalid quaternion that indicates that this quaternion is not a unit rotation
                return quaternion<F>{ F{0}, std::numeric_limits<F>::max(), F{0}, F{0} }; // rtn.x is numeric_limits<F>::max
            }
            if (!q2.checkunit()) {
                // Return an invalid quaternion that indicates that the input quaternion, q2, is not a unit rotation
                return quaternion<F>{ F{0}, F{0}, std::numeric_limits<F>::max(), F{0} }; // rtn.y is numeric_limits<F>::max
            }

            quaternion<F> interpolated;

            constexpr F one = F{1} - std::numeric_limits<F>::epsilon();
            sm::vec<F, 4> my_coeffs = { w, x, y, z };
            sm::vec<F, 4> q2_coeffs = { q2.w, q2.x, q2.y, q2.z };
            const F d = my_coeffs.dot (q2_coeffs);
            const F abs_d = sm::cem::abs (d);

            F scale0 = {};
            F scale1 = {};

            if (abs_d >= one) {
                scale0 = F{1} - t;
                scale1 = t;
            } else {
                // theta is the angle between the 2 quaternions
                F theta = sm::cem::acos (abs_d);
                F sin_theta = sm::cem::sqrt (F{1} - abs_d * abs_d);
                scale0 = sm::cem::sin ((F{1} - t) * theta) / sin_theta;
                scale1 = sm::cem::sin ((t * theta)) / sin_theta;
            }
            if (d < F{0}) { scale1 = -scale1; }

            //sm::vec<F> new_coeffs = scale0 * my_coeffs + scale1 * q2_coeffs;
            my_coeffs *= scale0;
            q2_coeffs *= scale1;
            my_coeffs += q2_coeffs;

            interpolated.w = my_coeffs[0];
            interpolated.x = my_coeffs[1];
            interpolated.y = my_coeffs[2];
            interpolated.z = my_coeffs[3];

            return interpolated;
        }

        //! Invert the rotation represented by this quaternion and return the result.
        constexpr quaternion<F> invert() const noexcept
        {
            quaternion<F> qi = *this;
            qi.w = -this->w;
            return qi;
        }

        /*!
         * Conjugate of the quaternion. This happens to give a quaternion representing the same
         * rotation as that returned by invert() because -q represents an quivalent rotation to q.
         */
        constexpr quaternion<F> conjugate() const noexcept
        {
            quaternion<F> qconj (this->w, -this->x, -this->y, -this->z);
            return qconj;
        }

        //! Compute the inverse, q^-1. Also known as the reciprocal, q^-1 * q = I.
        constexpr quaternion<F> inverse() const noexcept
        {
            return (this->conjugate() / this->norm_squared());
        }

        //! Return the magnitude of the quaternion (aka the norm)
        constexpr F magnitude() const noexcept { return sm::cem::sqrt (w * w + x * x + y * y + z * z); }
        //! Return the norm of the quaternion (aka the magnitude)
        constexpr F norm() const noexcept { return sm::cem::sqrt (w * w + x * x + y * y + z * z); }
        //! Sometimes you'll want the norm squared. Save the sm::cem::sqrt and a multiplication.
        constexpr F norm_squared() const noexcept { return (w * w + x * x + y * y + z * z); }

        //! Reset to a zero rotation
        constexpr void reset() noexcept
        {
            this->w = F{1};
            this->x = F{0};
            this->y = F{0};
            this->z = F{0};
        }

        //! Return true if the quaternion represents a zero rotation (1,0,0,0)
        constexpr bool is_zero_rotation() noexcept
        {
            return (this->w == F{1} && this->x == F{0} && this->y == F{0} && this->z == F{0}) ? true : false;
        }

        //! Reset the quaternion and set the rotation about the given axis and angle in
        //! radians. Axis may be 3 or 4D vec.
        template<std::size_t N = 3> requires (N == 3 || N == 4)
        constexpr void set_rotation (const vec<F, N>& axis, const F& angle) noexcept
        {
            F halfangle = angle * F{0.5};
            F cos_half = sm::cem::cos(halfangle);
            F sin_half = sm::cem::sin(halfangle);
            vec<F, 3> ax;
            ax[0] = axis[0];
            ax[1] = axis[1];
            ax[2] = axis[2];
            ax.renormalize();

            this->w = cos_half;
            this->x = ax.x() * sin_half;
            this->y = ax.y() * sin_half;
            this->z = ax.z() * sin_half;

            this->renormalize();
        }

        /*!
         * Change this quaternion to represent a new rotation by rotating it \a angle (radians)
         * around the axis given by \a axis_x, \a axis_y, \a axis_z. The axis *must* be of length 1.
         */
        constexpr void rotate (const F& axis_x, const F& axis_y, const F& axis_z, const F& angle) noexcept
        {
            F halfangle = angle * F{0.5};
            F cos_half = sm::cem::cos (halfangle);
            F sin_half = sm::cem::sin (halfangle);
            quaternion<F> local(cos_half, axis_x * sin_half, axis_y * sin_half, axis_z * sin_half);
            this->premultiply (local);
            this->renormalize();
        }

        /*!
         * Change this quaternion to represent a new rotation by rotating it \a angle (radians)
         * around the axis given by \a axis. Renormalize to finish. Axis can be given as a 3D
         * vector/array or as a 4D object (with last element being ignored).
         *
         * By default, renorm_axis is true, and so this axis is renormalized before being
         * passed to the core rotate method. You *may* set renorm_axis to false to save some
         * computations, but if you do, then the first 3 elements of your axis *must* encode a 3D
         * vector of length 1, otherwise, this function will not yield the rotation you expect!
         */
        template <typename V, bool renorm_axis = true>
        requires (std::is_same_v<V, std::array<F, 3>> || std::is_same_v<V, sm::vec<F, 3>>
                  || std::is_same_v<V, std::array<F, 4>> || std::is_same_v<V, sm::vec<F, 4>>)
        constexpr void rotate (const V& axis, const F& angle) noexcept
        {
            if constexpr (renorm_axis == true) {
                const F oneovermag = F{1} / sm::cem::sqrt (axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
                this->rotate (axis[0] * oneovermag, axis[1] * oneovermag , axis[2] * oneovermag, angle);
            } else {
                this->rotate (axis[0], axis[1], axis[2], angle);
            }
        }

        /*!
         * Return a 4 element vec containing the axis (elements 0, 1 and 2) about which to rotate an
         * angle (element 3) in radians to make a rotation equivalent to this quaternion
         */
        constexpr sm::vec<F, 4> axis_angle() const noexcept
        {
            sm::vec<F, 4> aa{F{0}};
            aa[3] =  2 * sm::cem::acos (this->w);
            F s = sm::cem::sqrt (F{1} - this->w * this->w);
            aa[0] = this->x / s;
            aa[1] = this->y / s;
            aa[2] = this->z / s;
            return aa;
        }

        /*!
         * Obtain the rotation matrix (without assumption that this is a unit quaternion)
         *
         * std::array represents a matrix with indices like this (i.e. column major format, which is
         * OpenGL friendly)
         *
         *  0  4  8 12
         *  1  5  9 13
         *  2  6 10 14
         *  3  7 11 15
         */
        constexpr sm::vec<F, 16> rotation_matrix() const noexcept
        {
            sm::vec<F, 16> mat;
            this->rotation_matrix (mat);
            return mat;
        }

        /*!
         * Fill the matrix \a mat with the values to represent the rotation that is represented by
         * this quaternion. This function *does not assume that the quaternion representing the
         * rotation is a unit quaternion*.
         */
        constexpr void rotation_matrix (sm::vec<F, 16>& mat) const noexcept
        {
            mat[0] = w * w + x * x - y * y - z * z;
            mat[1] = F{2} * x * y + F{2} * w * z;
            mat[2] = F{2} * x * z - F{2} * w * y;
            mat[3] = F{0};

            mat[4] = F{2} * x * y - F{2} * w * z;
            mat[5] = w * w - x * x + y * y - z * z;
            mat[6] = F{2} * y * z + F{2} * w * x;
            mat[7] = F{0};

            mat[8] = F{2} * x * z + F{2} * w * y;
            mat[9] = F{2} * y * z - F{2} * w * x;
            mat[10] = w * w - x * x - y * y + z * z;
            mat[11] = F{0};

            mat[12] = F{0};
            mat[13] = F{0};
            mat[14] = F{0};
            mat[15] = F{1};

            // Without this renormalization, the quaternion *would* have to be unit.
            mat /= this->norm_squared();
        }

        //! Obtain rotation matrix assuming this IS a unit quaternion
        constexpr sm::vec<F, 16> unit_rotation_matrix() const noexcept
        {
            sm::vec<F, 16> mat;
            this->unit_rotation_matrix (mat);
            return mat;
        }

        //! Populate 4x4 transform matrix \a mat with the rotation represented by this quaternion,
        //! *assuming it's a unit quaternion*.
        constexpr void unit_rotation_matrix (sm::vec<F, 16>& mat) const noexcept
        {
            mat[0] = F{1} - F{2} * y * y - F{2} * z * z;
            mat[1] = F{2} * x * y + F{2} * w * z;
            mat[2] = F{2} * x * z - F{2} * w * y;
            mat[3] = F{0};

            mat[4] = F{2} * x * y - F{2} * w * z;
            mat[5] = F{1} - F{2} * x * x - F{2} * z * z;
            mat[6] = F{2} * y * z + F{2} * w * x;
            mat[7] = F{0};

            mat[8] = F{2} * x * z + F{2} * w * y;
            mat[9] = F{2} * y * z - F{2} * w * x;
            mat[10] = F{1} - F{2} * x * x - F{2} * y * y;
            mat[11] = F{0};

            mat[12] = F{0};
            mat[13] = F{0};
            mat[14] = F{0};
            mat[15] = F{1};
        }

        //! Unary negate operator. -q represents the same rotation as q!
        constexpr quaternion<F> operator-() const noexcept
        {
            return quaternion<F>{ -this->w, -this->x, -this->y, -this->z };
        }

        //! The default string output order is w,x,y,z
        std::string str() const
        {
            std::stringstream ss;
            ss << this->w << "," << this->x << "," << this->y << "," << this->z;
            return ss.str();
        }

        //! glTF reads quaternion strings as x,y,z,w
        std::string str_gltf() const
        {
            std::stringstream ss;
            ss << this->x << "," << this->y << "," << this->z << "," << this->w;
            return ss.str();
        }

        //! Overload the stream output operator
        friend std::ostream& operator<< <F> (std::ostream& os, const quaternion<F>& q);
    };

    template <typename F>
    std::ostream& operator<< (std::ostream& os, const quaternion<F>& q)
    {
        os << "quaternion[wxyz]=(" << q.w << "," << q.x << "," << q.y << "," << q.z << ")";
        return os;
    }

} // namespace sm
