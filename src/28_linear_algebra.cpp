/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-09-18
 */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "hft/common.hpp"
#include "hft/rng.hpp"
#include "hft/timing.hpp"

struct Matrix {
    std::size_t rows, cols;
    std::vector<double> a;

    Matrix(std::size_t r, std::size_t c) : rows(r), cols(c), a(r * c, 0.0) {}
    double& operator()(std::size_t i, std::size_t j) noexcept { return a[i * cols + j]; }
    double operator()(std::size_t i, std::size_t j) const noexcept { return a[i * cols + j]; }
};
using Vector = std::vector<double>;

Matrix multiply_ijk(const Matrix& A, const Matrix& B) {
    Matrix C(A.rows, B.cols);
    for (std::size_t i = 0; i < A.rows; ++i)
        for (std::size_t j = 0; j < B.cols; ++j) {
            double s = 0.0;
            for (std::size_t k = 0; k < A.cols; ++k) s += A(i, k) * B(k, j);
            C(i, j) = s;
        }
    return C;
}
Matrix multiply(const Matrix& A, const Matrix& B) {
    Matrix C(A.rows, B.cols);
    for (std::size_t i = 0; i < A.rows; ++i)
        for (std::size_t k = 0; k < A.cols; ++k) {
            const double aik = A(i, k);
            for (std::size_t j = 0; j < B.cols; ++j) C(i, j) += aik * B(k, j);
        }
    return C;
}
Matrix transpose(const Matrix& A) {
    Matrix T(A.cols, A.rows);
    for (std::size_t i = 0; i < A.rows; ++i)
        for (std::size_t j = 0; j < A.cols; ++j) T(j, i) = A(i, j);
    return T;
}

bool solve(Matrix A, Vector b, Vector& x) {
    const std::size_t n = A.rows;
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivot = col;
        for (std::size_t r = col + 1; r < n; ++r)
            if (std::fabs(A(r, col)) > std::fabs(A(pivot, col))) pivot = r;
        if (std::fabs(A(pivot, col)) < 1e-14) return false;
        if (pivot != col) {
            for (std::size_t j = 0; j < n; ++j) std::swap(A(col, j), A(pivot, j));
            std::swap(b[col], b[pivot]);
        }
        for (std::size_t r = col + 1; r < n; ++r) {
            const double factor = A(r, col) / A(col, col);
            for (std::size_t j = col; j < n; ++j) A(r, j) -= factor * A(col, j);
            b[r] -= factor * b[col];
        }
    }
    x.assign(n, 0.0);
    for (std::size_t i = n; i-- > 0;) {
        double s = b[i];
        for (std::size_t j = i + 1; j < n; ++j) s -= A(i, j) * x[j];
        x[i] = s / A(i, i);
    }
    return true;
}

bool cholesky(const Matrix& A, Matrix& L) {
    const std::size_t n = A.rows;
    L = Matrix(n, n);
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = 0; j <= i; ++j) {
            double s = A(i, j);
            for (std::size_t k = 0; k < j; ++k) s -= L(i, k) * L(j, k);
            if (i == j) {
                if (s <= 0.0) return false;
                L(i, i) = std::sqrt(s);
            } else {
                L(i, j) = s / L(j, j);
            }
        }
    return true;
}

Vector cholesky_solve(const Matrix& L, const Vector& b) {
    const std::size_t n = L.rows;
    Vector y(n), x(n);
    for (std::size_t i = 0; i < n; ++i) {
        double s = b[i];
        for (std::size_t k = 0; k < i; ++k) s -= L(i, k) * y[k];
        y[i] = s / L(i, i);
    }
    for (std::size_t i = n; i-- > 0;) {
        double s = y[i];
        for (std::size_t k = i + 1; k < n; ++k) s -= L(k, i) * x[k];
        x[i] = s / L(i, i);
    }
    return x;
}

Vector least_squares(const Matrix& X, const Vector& y) {
    const Matrix Xt = transpose(X);
    const Matrix XtX = multiply(Xt, X);
    Vector Xty(X.cols, 0.0);
    for (std::size_t j = 0; j < X.cols; ++j)
        for (std::size_t i = 0; i < X.rows; ++i) Xty[j] += X(i, j) * y[i];
    Matrix L(1, 1);
    cholesky(XtX, L);
    return cholesky_solve(L, Xty);
}

double largest_eigenvalue(const Matrix& A, Vector* eigenvector = nullptr) {
    const std::size_t n = A.rows;
    Vector v(n, 1.0), w(n);
    double lambda = 0.0;
    for (int it = 0; it < 1000; ++it) {
        for (std::size_t i = 0; i < n; ++i) {
            w[i] = 0.0;
            for (std::size_t j = 0; j < n; ++j) w[i] += A(i, j) * v[j];
        }
        double norm = 0.0, dot = 0.0;
        for (std::size_t i = 0; i < n; ++i) { norm += w[i] * w[i]; dot += w[i] * v[i]; }
        norm = std::sqrt(norm);
        for (std::size_t i = 0; i < n; ++i) v[i] = w[i] / norm;
        if (std::fabs(dot - lambda) < 1e-13) { lambda = dot; break; }
        lambda = dot;
    }
    if (eigenvector) *eigenvector = v;
    return lambda;
}

int main() {
    hft::Checker check;
    hft::Rng g(20250720);

    constexpr std::size_t kN = 320;
    Matrix A(kN, kN), B(kN, kN);
    for (double& x : A.a) x = g.uniform(-1, 1);
    for (double& x : B.a) x = g.uniform(-1, 1);
    const auto t0 = hft::now_ns();
    const Matrix C1 = multiply_ijk(A, B);
    const auto t1 = hft::now_ns();
    const Matrix C2 = multiply(A, B);
    const auto t2 = hft::now_ns();
    double max_diff = 0.0;
    for (std::size_t i = 0; i < C1.a.size(); ++i) max_diff = std::max(max_diff, std::fabs(C1.a[i] - C2.a[i]));
    std::printf("1. %zux%zu matrix multiply: i-j-k %.1f ms | i-k-j %.1f ms (%.1fx faster, same result)\n", kN, kN,
                double(t1 - t0) / 1e6, double(t2 - t1) / 1e6, double(t1 - t0) / double(t2 - t1));
    check.is_true("both loop orders agree", max_diff < 1e-9);

    std::printf("2. solve A x = b\n");
    Matrix M(3, 3);
    M.a = {0, 2, 1, 1, -2, -3, -1, 1, 2};
    Vector x;
    check.is_true("solvable", solve(M, {-8, 0, 3}, x));
    check.near("x0", x[0], -4.0, 1e-12);
    check.near("x1", x[1], -5.0, 1e-12);
    check.near("x2", x[2], 2.0, 1e-12);
    Matrix singular(2, 2);
    singular.a = {1, 2, 2, 4};
    check.is_true("singular matrix is detected", !solve(singular, {1, 2}, x));

    std::printf("3. Cholesky\n");
    Matrix cov(3, 3);
    cov.a = {4, 12, -16, 12, 37, -43, -16, -43, 98};
    Matrix L(1, 1);
    check.is_true("positive definite", cholesky(cov, L));
    check.near("L(1,0)", L(1, 0), 6.0, 1e-12);
    check.near("L(2,1)", L(2, 1), 5.0, 1e-12);
    check.near("L(2,2)", L(2, 2), 3.0, 1e-12);
    Matrix not_pd(2, 2);
    not_pd.a = {1, 2, 2, 1};
    check.is_true("non positive-definite matrix is rejected", !cholesky(not_pd, L));

    std::printf("4. correlated normals, target correlation 0.8\n");
    Matrix corr(2, 2);
    corr.a = {1, 0.8, 0.8, 1};
    cholesky(corr, L);
    double sxy = 0, sxx = 0, syy = 0;
    constexpr int kSamples = 400'000;
    for (int i = 0; i < kSamples; ++i) {
        const double z0 = g.normal(), z1 = g.normal();
        const double x0 = L(0, 0) * z0, x1 = L(1, 0) * z0 + L(1, 1) * z1;
        sxy += x0 * x1; sxx += x0 * x0; syy += x1 * x1;
    }
    check.near("L(1,1) = sqrt(1 - rho^2)", L(1, 1), 0.6, 1e-12);
    check.near("sample correlation", sxy / std::sqrt(sxx * syy), 0.8, 0.005);

    std::printf("5. least squares, true model y = 2 + 3 f1 - 1.5 f2 + N(0, 0.5^2)\n");
    constexpr std::size_t kObs = 50'000;
    Matrix X(kObs, 3);
    Vector y(kObs);
    for (std::size_t i = 0; i < kObs; ++i) {
        X(i, 0) = 1.0;
        X(i, 1) = g.normal();
        X(i, 2) = g.normal();
        y[i] = 2.0 + 3.0 * X(i, 1) - 1.5 * X(i, 2) + 0.5 * g.normal();
    }
    const Vector beta = least_squares(X, y);
    check.near("intercept", beta[0], 2.0, 0.02);
    check.near("beta 1", beta[1], 3.0, 0.02);
    check.near("beta 2", beta[2], -1.5, 0.02);

    std::printf("6. power iteration\n");
    Matrix S(2, 2);
    S.a = {2, 1, 1, 2};
    Vector ev;
    check.near("largest eigenvalue of [[2,1],[1,2]]", largest_eigenvalue(S, &ev), 3.0, 1e-9);
    check.near("eigenvector component", ev[0], 1.0 / std::sqrt(2.0), 1e-6);
    check.near("top eigenvalue of corr(0.8) = 1 + rho", largest_eigenvalue(corr), 1.8, 1e-9);

    return check.exit_code();
}
