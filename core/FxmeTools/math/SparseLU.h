/*
  ------------------------------------------------------------------------------
    math/SparseLU.h

    LU factorization of a small sparse square matrix, neither symmetric nor
    definite, that is factored over and over with other values: a circuit's
    matrix inside a Newton iteration.

    Why not the others
    ------------------
    SkylineCholesky needs a symmetric positive definite matrix, and may then
    order it by its graph alone (BandwidthOrdering). A network with
    transformers, op-amps or tubes gives neither: the pivots must be chosen by
    their values too. And dense elimination, even skipping zeros, pays for its
    order: of the 24 to 34 unknowns of an amplifier, four entries in five are
    zero, and eliminating in the given order fills most of them.

    How
    ---
    analyse() eliminates once, taking at each stage the entry that can create
    the fewest new nonzeros (Markowitz: the least (row count - 1) x (column
    count - 1)) among those not smaller than `selection` times the largest of
    their column, and lists the nonzeros of L and U. factor() then repeats that
    elimination on other values, touching the listed entries only.

    An order chosen for some values may be a bad one for others. Two guards:
      factor()          returns false when a pivot vanishes or a multiplier
                        exceeds `growthLimit`. Cheap, but only a sign: rows
                        in unlike units (a conductance, a voltage ratio) make
                        harmless large multipliers, and small ones can still
                        lose digits one stage after another.
      solveVerified()   looks at the answer: the residual of A x = b, row by
                        row, refined once if it is too large. True means
                        solved, whatever the order was worth.
    Refused by either, the caller analyses again. Inside an iteration, use
    solveVerified() and a very large growthLimit. For one matrix and many
    right-hand sides, factor() or else analyse(), then plain solve()s.

    The pattern is declared, not guessed: an entry that is zero today and not
    tomorrow (a tube cut off, a knob at zero) must be in it. Add what the
    assembly may touch with addClique(), and what a matrix holds with
    addNonZeros(). It only grows; growing it calls for a new analyse().

    Real time: prepare() allocates, nothing else does. analyse() costs about
    n^2 per pivot, a few dense factorizations: do it ahead when possible, and
    bound how often it may run on an audio thread. Not thread-safe, solve()
    included (it uses a work vector).

    Matrices are dense row-major arrays of n x n doubles: below a few hundred
    unknowns their storage is not what costs.

    Pure C++17, no framework dependency. Namespace fxme::math.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace fxme::math
{

class SparseLU
{
public:
    /** Pivots below this are zero. */
    double pivotFloor = 1.0e-18;
    /** analyse(): the smallest pivot accepted, relative to its column (1 is
        partial pivoting; less leaves more freedom to stay sparse). */
    double selection = 0.1;
    /** factor(): the largest multiplier accepted before the order is
        declared stale. */
    double growthLimit = 1.0e3;
    /** solveVerified(): what no unknown can be known better than, relative to
        the largest of them. A residual that such an error would explain is
        accepted: where the solution is zero, all that is left is the rounding of the
        others, and no order makes that exact to `tolerance` of itself. */
    double noise = std::numeric_limits<double>::epsilon();

    /** Allocates for n unknowns and clears the pattern. Not real-time. */
    void prepare (int numUnknowns)
    {
        n = std::max (0, numUnknowns);
        const std::size_t count = (std::size_t) n, square = count * count;
        pattern.assign (square, 0);
        filled.assign (square, 0);
        lu.assign (square, 0.0);
        lRow.assign (square, 0);
        uCol.assign (square, 0);
        pivots.assign (count, Pivot());
        inverse.assign (count, 0.0);
        work.assign (count, 0.0);
        rowCount.assign (count, 0);
        colCount.assign (count, 0);
        colMax.assign (count, 0.0);
        rowDone.assign (count, 0);
        colDone.assign (count, 0);
        residual.assign (count, 0.0);
        correction.assign (count, 0.0);
        aStart.assign (count + 1, 0);
        aCol.assign (square, 0);
        lCount = uCount = 0;
        ordered = false;
    }

    int size() const noexcept { return n; }

    /** Whether an order is known (it may still be refused by factor()). */
    bool isOrdered() const noexcept { return ordered; }

    /** Nonzeros of the factors, the diagonal included. */
    int numNonZeros() const noexcept { return ordered ? lCount + uCount + n : 0; }

    /** Declares every pair drawn from `unknowns`; negative ones are skipped. */
    void addClique (const int* unknowns, int count) noexcept
    {
        for (int i = 0; i < count; ++i)
            for (int j = 0; j < count; ++j)
                if (unknowns[i] >= 0 && unknowns[j] >= 0)
                    declare (index (unknowns[i], unknowns[j]));
    }

    /** Declares the nonzeros of A. True when some were not known. */
    bool addNonZeros (const double* A) noexcept
    {
        bool grew = false;
        for (std::size_t i = 0; i < pattern.size(); ++i)
            if (pattern[i] == 0 && isNonZero (A[i]))
            {
                declare (i);
                grew = true;
            }
        return grew;
    }

    /** Chooses the order for these values, and factors them. False when A is
        singular. A must be zero outside the pattern. */
    bool analyse (const double* A) noexcept
    {
        ordered = false;
        lCount = uCount = 0;
        std::copy (A, A + pattern.size(), lu.begin());
        std::copy (pattern.begin(), pattern.end(), filled.begin());
        std::fill (rowDone.begin(), rowDone.end(), (char) 0);
        std::fill (colDone.begin(), colDone.end(), (char) 0);
        std::fill (rowCount.begin(), rowCount.end(), 0);
        std::fill (colCount.begin(), colCount.end(), 0);
        for (int r = 0; r < n; ++r)
        {
            aStart[(std::size_t) r + 1] = aStart[(std::size_t) r];
            for (int c = 0; c < n; ++c)
                if (filled[index (r, c)] != 0)
                {
                    ++rowCount[(std::size_t) r];
                    ++colCount[(std::size_t) c];
                    aCol[(std::size_t) aStart[(std::size_t) r + 1]++] = c;
                }
        }

        for (int k = 0; k < n; ++k)
        {
            int row = -1, col = -1;
            if (! choosePivot (row, col))
                return false;
            eliminate (k, row, col);
        }
        ordered = true;
        return true;
    }

    /** Factors other values in the same order. False when there is no order,
        or when it does not suit these values: analyse() then. */
    bool factor (const double* A) noexcept
    {
        if (! ordered)
            return false;
        std::copy (A, A + pattern.size(), lu.begin());

        for (int k = 0; k < n; ++k)
        {
            const Pivot& p = pivots[(std::size_t) k];
            const double* pivotRow = lu.data() + index (p.row, 0);
            const double d = pivotRow[p.col];
            if (! (std::abs (d) > pivotFloor))          // also catches NaN
                return false;
            const double inv = 1.0 / d;
            inverse[(std::size_t) k] = inv;

            const int* cols = uCol.data() + p.uBegin;
            const int numCols = p.uEnd - p.uBegin;
            double largest = 0.0;
            for (int i = p.lBegin; i < p.lEnd; ++i)
            {
                double* target = lu.data() + index (lRow[(std::size_t) i], 0);
                const double f = target[p.col] * inv;
                target[p.col] = f;
                largest = std::max (largest, std::abs (f));
                for (int j = 0; j < numCols; ++j)
                    target[cols[j]] -= f * pivotRow[cols[j]];
            }
            if (largest > growthLimit)
                return false;
        }
        return true;
    }

    /** x = A^-1 b, from the last factors. b and x may be the same array. */
    void solve (const double* b, double* x) noexcept
    {
        std::copy (b, b + n, work.begin());
        for (int k = 0; k < n; ++k)
        {
            const Pivot& p = pivots[(std::size_t) k];
            const double v = work[(std::size_t) p.row];
            for (int i = p.lBegin; i < p.lEnd; ++i)
            {
                const int r = lRow[(std::size_t) i];
                work[(std::size_t) r] -= lu[index (r, p.col)] * v;
            }
        }
        for (int k = n - 1; k >= 0; --k)
        {
            const Pivot& p = pivots[(std::size_t) k];
            const double* row = lu.data() + index (p.row, 0);
            double v = work[(std::size_t) p.row];
            for (int j = p.uBegin; j < p.uEnd; ++j)
                v -= row[uCol[(std::size_t) j]] * x[uCol[(std::size_t) j]];
            x[p.col] = v * inverse[(std::size_t) k];
        }
    }

    /** solve(), checked: A is the matrix last factored, b and x are different
        arrays. False when some row's residual is still above `tolerance`
        times the sum of its terms' sizes, and above what `noise` explains,
        after one refinement: these factors are not good enough for this
        matrix. */
    bool solveVerified (const double* A, const double* b, double* x, double tolerance = 1.0e-12) noexcept
    {
        solve (b, x);
        if (residualWithin (A, b, x, tolerance))
            return true;
        solve (residual.data(), correction.data());
        for (int i = 0; i < n; ++i)
            x[i] += correction[(std::size_t) i];
        return residualWithin (A, b, x, tolerance);
    }

private:
    /** residual = b - A x; whether every row is within the tolerance. */
    bool residualWithin (const double* A, const double* b, const double* x, double tolerance) noexcept
    {
        bool within = true;
        double largest = -1.0;                          // of x, when a row needs it
        for (int r = 0; r < n; ++r)
        {
            const double* row = A + index (r, 0);
            double sum = b[r], terms = std::abs (b[r]);
            for (int k = aStart[(std::size_t) r]; k < aStart[(std::size_t) r + 1]; ++k)
            {
                const int c = aCol[(std::size_t) k];
                const double v = row[c] * x[c];
                sum -= v;
                terms += std::abs (v);
            }
            residual[(std::size_t) r] = sum;
            if (! within || std::abs (sum) <= tolerance * terms)
                continue;
            if (largest < 0.0)
                for (int i = 0; i < n; ++i)
                    largest = std::max (largest, std::abs (x[i]));
            double weight = 0.0;
            for (int k = aStart[(std::size_t) r]; k < aStart[(std::size_t) r + 1]; ++k)
                weight += std::abs (row[aCol[(std::size_t) k]]);
            within = std::abs (sum) <= noise * largest * weight;        // false for NaN
        }
        return within;
    }

    /** The k-th stage: its row and column, and where its part of L (rows)
        and of U (columns) is listed. */
    struct Pivot
    {
        int row = 0, col = 0;
        int lBegin = 0, lEnd = 0, uBegin = 0, uEnd = 0;
    };

    std::size_t index (int row, int col) const noexcept { return (std::size_t) row * (std::size_t) n + (std::size_t) col; }
    static bool isNonZero (double v) noexcept { return ! (std::abs (v) <= 0.0); }     // NaN is one

    void declare (std::size_t i) noexcept
    {
        if (pattern[i] == 0)
        {
            pattern[i] = 1;
            ordered = false;
        }
    }

    bool choosePivot (int& row, int& col) noexcept
    {
        std::fill (colMax.begin(), colMax.end(), 0.0);
        for (int r = 0; r < n; ++r)
            if (rowDone[(std::size_t) r] == 0)
                for (int c = 0; c < n; ++c)
                    if (filled[index (r, c)] != 0)
                        colMax[(std::size_t) c] = std::max (colMax[(std::size_t) c], std::abs (lu[index (r, c)]));

        long long leastFill = 0;
        double bestSize = 0.0;
        for (int r = 0; r < n; ++r)
        {
            if (rowDone[(std::size_t) r] != 0)
                continue;
            for (int c = 0; c < n; ++c)
            {
                if (colDone[(std::size_t) c] != 0 || filled[index (r, c)] == 0)
                    continue;
                const double v = std::abs (lu[index (r, c)]);
                if (! (v > pivotFloor) || v < selection * colMax[(std::size_t) c])
                    continue;
                const long long fill = (long long) (rowCount[(std::size_t) r] - 1) * (colCount[(std::size_t) c] - 1);
                const double size = v / colMax[(std::size_t) c];
                if (row < 0 || fill < leastFill || (fill == leastFill && size > bestSize))
                {
                    row = r;
                    col = c;
                    leastFill = fill;
                    bestSize = size;
                }
            }
        }
        return row >= 0;
    }

    void eliminate (int k, int row, int col) noexcept
    {
        Pivot& p = pivots[(std::size_t) k];
        p.row = row;
        p.col = col;
        rowDone[(std::size_t) row] = 1;
        colDone[(std::size_t) col] = 1;

        p.uBegin = uCount;
        for (int c = 0; c < n; ++c)
            if (colDone[(std::size_t) c] == 0 && filled[index (row, c)] != 0)
            {
                uCol[(std::size_t) uCount++] = c;
                --colCount[(std::size_t) c];
            }
        p.uEnd = uCount;
        p.lBegin = lCount;
        for (int r = 0; r < n; ++r)
            if (rowDone[(std::size_t) r] == 0 && filled[index (r, col)] != 0)
            {
                lRow[(std::size_t) lCount++] = r;
                --rowCount[(std::size_t) r];
            }
        p.lEnd = lCount;

        const double inv = 1.0 / lu[index (row, col)];
        inverse[(std::size_t) k] = inv;
        for (int i = p.lBegin; i < p.lEnd; ++i)
        {
            const int r = lRow[(std::size_t) i];
            const double f = lu[index (r, col)] * inv;
            lu[index (r, col)] = f;
            for (int j = p.uBegin; j < p.uEnd; ++j)
            {
                const int c = uCol[(std::size_t) j];
                if (filled[index (r, c)] == 0)
                {
                    filled[index (r, c)] = 1;
                    ++rowCount[(std::size_t) r];
                    ++colCount[(std::size_t) c];
                }
                lu[index (r, c)] -= f * lu[index (row, c)];
            }
        }
    }

    int n = 0;
    bool ordered = false;
    std::vector<char> pattern, filled, rowDone, colDone;
    std::vector<double> lu, inverse, work, colMax, residual, correction;
    std::vector<int> lRow, uCol, rowCount, colCount;
    std::vector<int> aStart, aCol;              // the pattern, by rows
    std::vector<Pivot> pivots;
    int lCount = 0, uCount = 0;
};

} // namespace fxme::math
