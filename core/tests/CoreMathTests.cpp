/*
  ------------------------------------------------------------------------------
    CoreMathTests.cpp

    Unit tests for FxmeTools/math, with no JUCE and no acoustics in sight:

      1. Sparse and dense storage multiply identically, bit for bit.
      2. Reverse Cuthill-McKee produces a valid permutation and a much smaller
         factorisation profile.
      3. The profile Cholesky agrees with the dense one, in the natural order
         and under a renumbering.
      4. The two dense symmetric eigensolvers agree with each other.
      5. The subspace eigensolver reproduces analytically known eigenvalues.
      6. The sparse LU solves unsymmetric, indefinite matrices of a circuit's
         kind, refactors other values, and says when its order is stale.

    The test problem of 1 to 5 is the 5-point Laplacian on a square grid: it
    is sparse the way a finite-element matrix is sparse, its graph is a genuine
    two-dimensional mesh graph (so the ordering test measures something real),
    and its eigenvalues are known in closed form.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/math/BandwidthOrdering.h>
#include <FxmeTools/math/DenseLinearAlgebra.h>
#include <FxmeTools/math/SkylineCholesky.h>
#include <FxmeTools/math/SparseLU.h>
#include <FxmeTools/math/SparseMatrix.h>
#include <FxmeTools/math/SubspaceEigensolver.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

using namespace fxme::math;

static int failures = 0;

static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

static void checkBelow (double got, double limit, const char* what)
{
    std::printf ("  [%s] %s: %.3e (limit %.1e)\n",
                 got <= limit ? "PASS" : "FAIL", what, got, limit);
    if (! (got <= limit))
        ++failures;
}

// ---------------------------------------------------------------------------
// The 5-point Laplacian on an m x m grid, natural (row-by-row) numbering.
// ---------------------------------------------------------------------------
struct GridLaplacian
{
    int m = 0;
    int n = 0;
    std::vector<int> index;         // grid position -> unknown number
    std::shared_ptr<const SparsityPattern> pattern;

    /** `scramble` numbers the unknowns in a fixed pseudo-random order instead
        of row by row. Row-by-row numbering of a square grid is already close
        to the best possible bandwidth, so an ordering measured against it
        looks unimpressive for reasons that have nothing to do with the
        ordering; an unstructured mesh arrives numbered by whatever the
        generator happened to do, which the scrambled case stands in for. */
    GridLaplacian (int side, bool scramble = false) : m (side), n (side * side)
    {
        index.resize ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            index[(std::size_t) i] = i;

        if (scramble)
        {
            unsigned s = 987654321u;
            for (int i = n - 1; i > 0; --i)
            {
                s = s * 1664525u + 1013904223u;
                std::swap (index[(std::size_t) i], index[(std::size_t) (s % (unsigned) (i + 1))]);
            }
        }

        SparsityBuilder builder (n);
        forEachCoupling ([&] (int i, int j)
        {
            const int pair[2] = { i, j };
            builder.addClique (pair, 2);
        });
        pattern = builder.build();
    }

    /** Calls fn(i, j) once for the diagonal of each node and once for each
        grid edge, in unknown numbering. */
    template <class Fn>
    void forEachCoupling (Fn&& fn) const
    {
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < m; ++x)
            {
                const int self = index[(std::size_t) (y * m + x)];
                fn (self, self);
                if (x + 1 < m) fn (self, index[(std::size_t) (y * m + x + 1)]);
                if (y + 1 < m) fn (self, index[(std::size_t) ((y + 1) * m + x)]);
            }
    }

    template <class Mat>
    void fill (Mat& a) const
    {
        forEachCoupling ([&a] (int i, int j)
        {
            if (i == j)
            {
                a.addEntry (i, i, 4.0);
            }
            else
            {
                a.addEntry (i, j, -1.0);
                a.addEntry (j, i, -1.0);
            }
        });
    }

    SparseSymmetricMatrix sparse() const
    {
        SparseSymmetricMatrix a (pattern);
        fill (a);
        return a;
    }

    DenseSymmetricMatrix dense() const
    {
        DenseSymmetricMatrix a (n);
        fill (a);
        return a;
    }
};

static std::vector<double> testVector (int n, int seed)
{
    std::vector<double> v ((std::size_t) n);
    unsigned s = 12345u + 7919u * (unsigned) seed;
    for (int i = 0; i < n; ++i)
    {
        s = s * 1664525u + 1013904223u;
        v[(std::size_t) i] = (double) (s >> 8) / 8388608.0 - 1.0;
    }
    return v;
}

static double worstRelative (const std::vector<double>& a, const std::vector<double>& b)
{
    double num = 0.0, den = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        num = std::max (num, std::abs (a[i] - b[i]));
        den = std::max (den, std::abs (a[i]));
    }
    return num / std::max (den, 1e-300);
}

// ---------------------------------------------------------------------------
// 1. Storage formats multiply identically
// ---------------------------------------------------------------------------
// Compressed rows keep their column indices sorted, so a sparse row walk adds
// the non-zeros in exactly the order a dense row walk does, and the two sums
// are the same floating-point number. Asserting *exact* equality rather than
// closeness is deliberate: it is what makes this able to catch a mis-set index
// rather than only a mis-set value.
static void testStorageMultiply()
{
    std::printf ("\n== Sparse and dense storage multiply identically ==\n");

    const GridLaplacian g (24);
    const auto sp = g.sparse();
    const auto dn = g.dense();

    std::printf ("  %d x %d grid: n = %d, %d non-zeros (%.1f per row)\n",
                 g.m, g.m, g.n, g.pattern->numNonZeros(),
                 (double) g.pattern->numNonZeros() / (double) g.n);

    bool identical = true;
    for (int trial = 0; trial < 4; ++trial)
    {
        const auto x = testVector (g.n, trial);
        std::vector<double> ys ((std::size_t) g.n), yd ((std::size_t) g.n);
        sp.multiply (x.data(), ys.data());
        dn.multiply (x.data(), yd.data());
        for (int i = 0; i < g.n; ++i)
            if (! (ys[(std::size_t) i] == yd[(std::size_t) i]))
                identical = false;
    }
    check (identical, "sparse and dense matrix-vector products are bit-identical");

    check ((int) sp.byteSize() * 20 < (int) dn.byteSize(), "sparse storage is far smaller");
    check (sp.droppedEntries() == 0, "no assembled entry fell outside the pattern");
}

// ---------------------------------------------------------------------------
// 2. Reverse Cuthill-McKee
// ---------------------------------------------------------------------------
static void testOrdering()
{
    std::printf ("\n== Reverse Cuthill-McKee ==\n");

    const GridLaplacian g (40, /* scramble */ true);
    const auto perm = reverseCuthillMcKee (*g.pattern);

    check ((int) perm.size() == g.n, "permutation covers every unknown");

    std::vector<char> seen ((std::size_t) g.n, 0);
    bool bijective = true;
    for (int v : perm)
    {
        if (v < 0 || v >= g.n || seen[(std::size_t) v])
            bijective = false;
        else
            seen[(std::size_t) v] = 1;
    }
    check (bijective, "permutation is a bijection");

    const auto inv = invertPermutation (perm);
    bool inverseOk = true;
    for (int i = 0; i < g.n; ++i)
        if (inv[(std::size_t) perm[(std::size_t) i]] != i)
            inverseOk = false;
    check (inverseOk, "invertPermutation inverts it");

    // Profile before and after. Rebuilding the pattern through the inverse
    // permutation is exactly what a finite-element assembly does when it
    // renumbers its degree-of-freedom map.
    SparsityBuilder builder (g.n);
    for (int i = 0; i < g.n; ++i)
        for (int k = g.pattern->rowStart[(std::size_t) i]; k < g.pattern->rowStart[(std::size_t) i + 1]; ++k)
        {
            const int pair[2] = { inv[(std::size_t) i],
                                  inv[(std::size_t) g.pattern->colIndex[(std::size_t) k]] };
            builder.addClique (pair, 2);
        }
    const auto reordered = builder.build();

    const double before = (double) profileSize (*g.pattern) / (double) g.n;
    const double after  = (double) profileSize (*reordered) / (double) g.n;
    std::printf ("  mean row bandwidth: %.1f natural -> %.1f reordered (%.1fx)\n",
                 before, after, before / after);
    check (after < before, "reordering shrinks the profile");
    check (reordered->numNonZeros() == g.pattern->numNonZeros(),
           "reordering preserves the non-zero count");
}

// ---------------------------------------------------------------------------
// 3. Profile Cholesky against the dense one
// ---------------------------------------------------------------------------
// Both are backward-stable factorisations of the same positive-definite
// matrix, so their solutions differ only by rounding — a far sharper statement
// than "both look plausible", and the one that catches an envelope indexing
// slip, which would otherwise show up as a quietly wrong answer.
static void testSkylineCholesky()
{
    std::printf ("\n== Profile Cholesky vs dense Cholesky ==\n");

    const GridLaplacian g (30);

    const SkylineCholesky skyline (g.sparse());
    check (skyline.ok(), "profile factorisation succeeded");

    auto denseCopy = g.dense();
    std::vector<double> raw (denseCopy.data(), denseCopy.data() + (std::size_t) g.n * (std::size_t) g.n);
    const DenseCholesky dense (std::move (raw), g.n);
    check (dense.ok(), "dense factorisation succeeded");

    if (! (skyline.ok() && dense.ok()))
        return;

    std::printf ("  profile %zu doubles (%.1f per row) vs dense %d\n",
                 skyline.profile(), (double) skyline.profile() / (double) g.n, g.n * g.n);

    double worstSolve = 0.0, worstResidual = 0.0;
    for (int trial = 0; trial < 4; ++trial)
    {
        const auto b = testVector (g.n, 100 + trial);

        auto xs = b, xd = b;
        skyline.solveInPlace (xs.data());
        dense.solveInPlace (xd.data());
        worstSolve = std::max (worstSolve, worstRelative (xd, xs));

        // Independent check that it really solved the stated system.
        std::vector<double> r ((std::size_t) g.n);
        g.sparse().multiply (xs.data(), r.data());
        for (int i = 0; i < g.n; ++i)
            r[(std::size_t) i] -= b[(std::size_t) i];
        double num = 0.0, den = 0.0;
        for (int i = 0; i < g.n; ++i)
        {
            num = std::max (num, std::abs (r[(std::size_t) i]));
            den = std::max (den, std::abs (b[(std::size_t) i]));
        }
        worstResidual = std::max (worstResidual, num / den);
    }
    checkBelow (worstSolve, 1e-10, "profile and dense solutions agree");
    checkBelow (worstResidual, 1e-12, "residual of the profile solve");

    // The same again on a renumbered matrix, which is how it is actually used:
    // permute the system, solve, permute back, and require the same answer.
    // An off-by-one in a renumbering survives every test that does not do this
    // round trip, because the factor of a permuted matrix is perfectly valid —
    // just of the wrong matrix.
    const auto perm = reverseCuthillMcKee (*g.pattern);
    const auto inv = invertPermutation (perm);

    SparsityBuilder builder (g.n);
    for (int i = 0; i < g.n; ++i)
        for (int k = g.pattern->rowStart[(std::size_t) i]; k < g.pattern->rowStart[(std::size_t) i + 1]; ++k)
        {
            const int pair[2] = { inv[(std::size_t) i],
                                  inv[(std::size_t) g.pattern->colIndex[(std::size_t) k]] };
            builder.addClique (pair, 2);
        }
    const auto reordered = builder.build();

    SparseSymmetricMatrix permuted (reordered);
    const auto natural = g.sparse();
    for (int i = 0; i < g.n; ++i)
        for (int k = g.pattern->rowStart[(std::size_t) i]; k < g.pattern->rowStart[(std::size_t) i + 1]; ++k)
            permuted.addEntry (inv[(std::size_t) i],
                               inv[(std::size_t) g.pattern->colIndex[(std::size_t) k]],
                               natural.values()[(std::size_t) k]);
    check (permuted.droppedEntries() == 0, "renumbered assembly stayed inside its pattern");

    const SkylineCholesky reorderedFactor (permuted);
    check (reorderedFactor.ok(), "renumbered profile factorisation succeeded");
    std::printf ("  renumbered profile %zu doubles (%.1f per row)\n",
                 reorderedFactor.profile(), (double) reorderedFactor.profile() / (double) g.n);
    check (reorderedFactor.profile() < skyline.profile(),
           "renumbering shrinks the factor");

    if (! reorderedFactor.ok())
        return;

    double worstRoundTrip = 0.0;
    for (int trial = 0; trial < 4; ++trial)
    {
        const auto b = testVector (g.n, 200 + trial);

        auto xd = b;
        dense.solveInPlace (xd.data());

        std::vector<double> pb ((std::size_t) g.n);
        for (int i = 0; i < g.n; ++i)
            pb[(std::size_t) inv[(std::size_t) i]] = b[(std::size_t) i];
        reorderedFactor.solveInPlace (pb.data());
        std::vector<double> xs ((std::size_t) g.n);
        for (int i = 0; i < g.n; ++i)
            xs[(std::size_t) i] = pb[(std::size_t) inv[(std::size_t) i]];

        worstRoundTrip = std::max (worstRoundTrip, worstRelative (xd, xs));
    }
    checkBelow (worstRoundTrip, 1e-10, "renumbered solve matches the dense one");
}

// ---------------------------------------------------------------------------
// 4. Subspace eigensolver against closed-form eigenvalues
// ---------------------------------------------------------------------------
// The 1D Laplacian tridiag(-1, 2, -1) of order n has eigenvalues
// 4 sin^2(k pi / 2(n+1)), k = 1..n, with M the identity.
// ---------------------------------------------------------------------------
// The tridiagonal-QL eigensolver against cyclic Jacobi, which it replaced
// inside the subspace iteration and which stays as its reference. A dense
// matrix with no structure to it, because the projected problems this solves
// have none either.
// ---------------------------------------------------------------------------
static void testDenseEigensolvers()
{
    std::printf ("\n== Tridiagonal QL vs cyclic Jacobi ==\n");

    constexpr int p = 96;
    const std::size_t pp = (std::size_t) p * (std::size_t) p;

    // A deterministic pseudo-random symmetric matrix, diagonally weighted so
    // the spectrum spans a few decades the way a Ritz block does.
    std::vector<double> A (pp);
    std::uint64_t seed = 0x9e3779b97f4a7c15ull;
    const auto next = [&seed]
    {
        seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
        return 2.0 * (double) (seed >> 11) / 9007199254740992.0 - 1.0;
    };
    for (int i = 0; i < p; ++i)
        for (int j = i; j < p; ++j)
        {
            const double v = next() * (i == j ? 100.0 : 1.0);
            A[(std::size_t) i * (std::size_t) p + (std::size_t) j] = v;
            A[(std::size_t) j * (std::size_t) p + (std::size_t) i] = v;
        }

    const auto solve = [&] (bool jacobi, std::vector<double>& lambda, std::vector<double>& V)
    {
        std::vector<double> B = A;
        V.assign (pp, 0.0);
        if (jacobi)
            jacobiEigenSymmetric (B.data(), V.data(), p);
        else
            symmetricEigenSolve (B.data(), V.data(), p);
        lambda.resize ((std::size_t) p);
        for (int i = 0; i < p; ++i)
            lambda[(std::size_t) i] = B[(std::size_t) i * (std::size_t) p + (std::size_t) i];
    };

    std::vector<double> lj, Vj, lq, Vq;
    solve (true, lj, Vj);
    solve (false, lq, Vq);

    check ((int) lq.size() == p, "QL returned p eigenvalues");

    // Neither routine orders its output, so compare the spectra.
    auto sj = lj, sq = lq;
    std::sort (sj.begin(), sj.end());
    std::sort (sq.begin(), sq.end());
    const double spectrum = std::max (std::abs (sj.front()), std::abs (sj.back()));
    double worstValue = 0.0;
    for (int i = 0; i < p; ++i)
        worstValue = std::max (worstValue,
                               std::abs (sj[(std::size_t) i] - sq[(std::size_t) i]) / spectrum);
    checkBelow (worstValue, 1e-11, "the two spectra agree");

    // Independent of Jacobi: the eigenpairs satisfy the problem they claim to.
    double worstResidual = 0.0, worstNorm = 0.0;
    std::vector<double> v ((std::size_t) p), av ((std::size_t) p);
    for (int k = 0; k < p; ++k)
    {
        for (int i = 0; i < p; ++i)
            v[(std::size_t) i] = Vq[(std::size_t) i * (std::size_t) p + (std::size_t) k];

        symmetricMultiply (A.data(), p, v.data(), av.data());

        double norm = 0.0;
        for (int i = 0; i < p; ++i)
        {
            worstResidual = std::max (worstResidual,
                                      std::abs (av[(std::size_t) i]
                                                 - lq[(std::size_t) k] * v[(std::size_t) i])
                                        / spectrum);
            norm += v[(std::size_t) i] * v[(std::size_t) i];
        }
        worstNorm = std::max (worstNorm, std::abs (norm - 1.0));
    }
    checkBelow (worstResidual, 1e-13, "worst residual |A v - lambda v|");
    checkBelow (worstNorm, 1e-13, "worst departure from unit eigenvector norm");
}

static void testSubspaceEigensolver()
{
    std::printf ("\n== Subspace eigensolver vs closed form ==\n");

    const int n = 300;

    SparsityBuilder builder (n);
    for (int i = 0; i < n; ++i)
    {
        int pair[2] = { i, i };
        builder.addClique (pair, 2);
        if (i + 1 < n) { pair[1] = i + 1; builder.addClique (pair, 2); }
    }
    const auto pattern = builder.build();

    SparseSymmetricMatrix A (pattern), M (pattern);
    for (int i = 0; i < n; ++i)
    {
        A.addEntry (i, i, 2.0);
        M.addEntry (i, i, 1.0);
        if (i + 1 < n)
        {
            A.addEntry (i, i + 1, -1.0);
            A.addEntry (i + 1, i, -1.0);
        }
    }

    SparseSymmetricMatrix P = A;
    const double sigma = 1.0e-5 * A.trace() / M.trace();
    P.addScaled (M, sigma);

    const SkylineCholesky factor (P);
    check (factor.ok(), "shifted operator factorised");
    if (! factor.ok())
        return;

    // The solver stops on a relative change in the eigenvalues, so its
    // accuracy is whatever was asked of it: at the default tolerances the
    // error lands at 5e-6, at 1e-12 it lands at 8e-14, tracking the request
    // over eight orders of magnitude. Asking for a tight one here tests the
    // iteration rather than its stopping rule.
    SubspaceOptions opt;
    opt.numModes = 12;
    opt.numThreads = 1;
    opt.toleranceLow = 1e-12;
    opt.toleranceHigh = 1e-12;
    const auto result = subspaceEigenSolve (A, M, factor, opt);

    check (result.valid(), "eigensolver returned modes");
    check (result.converged, "eigensolver converged");
    if (! result.valid())
        return;

    double worst = 0.0;
    for (int k = 0; k < (int) result.eigenvalues.size(); ++k)
    {
        const double s = std::sin ((double) (k + 1) * M_PI / (2.0 * (n + 1)));
        const double expected = 4.0 * s * s;
        worst = std::max (worst, std::abs (result.eigenvalues[(std::size_t) k] - expected) / expected);
    }
    std::printf ("  %d eigenvalues in %d iterations\n",
                 (int) result.eigenvalues.size(), result.iterations);
    checkBelow (worst, 1e-11, "worst relative eigenvalue error");

    // Eigenvectors: check the residual of the pencil directly, which needs no
    // reference values and no sign or scale convention.
    double worstResidual = 0.0;
    std::vector<double> ax ((std::size_t) n), mx ((std::size_t) n);
    for (int k = 0; k < (int) result.eigenvalues.size(); ++k)
    {
        const double* x = result.vector (k);
        A.multiply (x, ax.data());
        M.multiply (x, mx.data());
        const double lambda = result.eigenvalues[(std::size_t) k];
        double num = 0.0, den = 0.0;
        for (int i = 0; i < n; ++i)
        {
            num = std::max (num, std::abs (ax[(std::size_t) i] - lambda * mx[(std::size_t) i]));
            den = std::max (den, std::abs (lambda * mx[(std::size_t) i]));
        }
        worstResidual = std::max (worstResidual, num / std::max (den, 1e-300));
    }
    // Eigenvectors converge as the square root of the eigenvalues for a
    // symmetric pencil, so this limit is the square root of the one above.
    checkBelow (worstResidual, 1e-5, "worst eigenvector residual |Ax - lambda Mx|");
}

// ---------------------------------------------------------------------------
// 6. Sparse LU
// ---------------------------------------------------------------------------
// The matrices are networks: conductances over nine decades between random
// neighbours, plus branch rows (an ideal source or transformer: ones off the
// diagonal, a zero on it), which make them unsymmetric in value and
// indefinite. The measure is the backward error |Ax - b| / (|A||x| + |b|).
static double backwardError (const std::vector<double>& A, const std::vector<double>& x, const std::vector<double>& b)
{
    const std::size_t n = b.size();
    double worst = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        double sum = -b[i], size = std::abs (b[i]);
        for (std::size_t j = 0; j < n; ++j)
        {
            sum += A[i * n + j] * x[j];
            size += std::abs (A[i * n + j] * x[j]);
        }
        worst = std::max (worst, std::abs (sum) / std::max (size, 1.0e-300));
    }
    return worst;
}

static void testSparseLU()
{
    std::printf ("\n== Sparse LU ==\n");

    std::uint32_t seed = 1;
    const auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 16777216.0; };

    const int nets = 60, branches = 12, n = nets + branches;
    const auto at = [n] (int r, int c) { return (std::size_t) (r * n + c); };
    std::vector<std::pair<int, int>> edges;
    for (int i = 1; i < nets; ++i)
        edges.push_back ({ i, (int) (next() * i) });                // connected
    for (int i = 0; i < nets / 3; ++i)
        edges.push_back ({ (int) (next() * nets), (int) (next() * nets) });

    // The same network with other values at each call.
    const auto network = [&]
    {
        std::vector<double> A ((std::size_t) (n * n), 0.0);
        for (int i = 0; i < nets; ++i)
            A[at (i, i)] = 1.0e-9;
        for (const auto& [a, b] : edges)
            if (a != b)
            {
                const double g = std::pow (10.0, -7.0 + 9.0 * next());
                A[at (a, a)] += g; A[at (b, b)] += g;
                A[at (a, b)] -= g; A[at (b, a)] -= g;
                A[at (a, b)] += 0.5 * g;                            // a controlled source: unsymmetric
            }
        for (int k = 0; k < branches; ++k)
        {
            const int row = nets + k, a = 5 * k, b = 5 * k + 2;
            A[at (row, a)] = 1.0; A[at (row, b)] = -0.05;
            A[at (a, row)] = 1.0; A[at (b, row)] = -0.05;
        }
        return A;
    };

    fxme::math::SparseLU lu;
    lu.prepare (n);
    check (! lu.factor (std::vector<double> ((std::size_t) (n * n), 0.0).data()), "no order yet: factor() refuses");

    double worst = 0.0, worstAgain = 0.0;
    int refused = 0;
    bool allFound = true;
    std::vector<double> b ((std::size_t) n), x ((std::size_t) n);
    for (int trial = 0; trial < 200; ++trial)
    {
        const auto A = network();
        for (auto& v : b)
            v = next() - 0.5;
        const bool grew = lu.addNonZeros (A.data());
        if (trial > 0 && grew)
            check (false, "the pattern of the same network does not grow");
        if (lu.factor (A.data()))
        {
            lu.solve (b.data(), x.data());
            worstAgain = std::max (worstAgain, backwardError (A, x, b));
        }
        else
        {
            ++refused;
            allFound = lu.analyse (A.data()) && allFound;
            lu.solve (b.data(), x.data());
            worst = std::max (worst, backwardError (A, x, b));
        }
    }
    std::printf ("  %d unknowns, %d nonzeros in the factors (dense: %d), new order %d times in 200\n",
                 n, lu.numNonZeros(), n * n, refused);
    check (allFound, "analyse() always finds an order");
    check (refused < 200, "an order is used again");
    checkBelow (worst, 1e-10, "backward error, analysed");
    checkBelow (worstAgain, 1e-10, "backward error, other values in the same order");
    check (lu.numNonZeros() < n * n / 8, "the factors stay sparse");

    // The same with the order kept whatever the multipliers: the answer is
    // checked instead, and a refusal is the only way to a bad one.
    {
        fxme::math::SparseLU kept;
        kept.prepare (n);
        kept.growthLimit = 1.0e300;
        kept.noise = 0.0;                                       // every equation right to 1e-12 of its own terms
        double worstKept = 0.0;
        int again = 0;
        for (int trial = 0; trial < 200; ++trial)
        {
            const auto A = network();
            for (auto& v : b)
                v = next() - 0.5;
            kept.addNonZeros (A.data());
            if (! (kept.factor (A.data()) && kept.solveVerified (A.data(), b.data(), x.data())))
            {
                ++again;
                check (kept.analyse (A.data()) && kept.solveVerified (A.data(), b.data(), x.data()), "analysed again: verified");
            }
            worstKept = std::max (worstKept, backwardError (A, x, b));
        }
        std::printf ("  verified solves: new order %d times in 200\n", again);
        checkBelow (worstKept, 1.1e-12, "backward error, verified");
    }

    // In place, and an order that these values make a bad one.
    {
        // The first pivot of `good` is the 3, the largest of its column.
        const std::vector<double> good { 1.0, 2.0, 3.0, 4.0 }, bad { 1.0, 2.0, 1.0e-9, 4.0 };
        fxme::math::SparseLU small;
        small.prepare (2);
        small.addNonZeros (good.data());
        check (small.analyse (good.data()), "2 x 2: analysed");
        check (small.factor (good.data()), "its own values are accepted again");
        check (! small.factor (bad.data()), "a stale order is refused");
        std::vector<double> y { 1.0, 1.0 };
        check (small.analyse (bad.data()), "and another found");
        small.solve (y.data(), y.data());
        checkBelow (std::abs (y[0] + 2.0 * y[1] - 1.0) + std::abs (1.0e-9 * y[0] + 4.0 * y[1] - 1.0), 1e-14, "solve() in place");
    }

    // Unknowns that are zero beside others that are not (a silent stage, wired to
    // a loud one that listens to it): what is found for them is the others' rounding, right to no digit
    // of its own. That is an answer, not a bad order.
    {
        const int half = 12, m = 2 * half;
        const auto coupled = [&]                                // the first half listens to the second
        {
            std::vector<double> A ((std::size_t) (m * m), 0.0);
            for (int r = 0; r < m; ++r)
                for (int c = 0; c < m; ++c)
                    if (r == c || ((r < half || c >= half) && next() < 0.15))
                        A[(std::size_t) (r * m + c)] = (next() - 0.5) * std::pow (10.0, -4.0 * next());
            return A;
        };
        std::vector<double> loud ((std::size_t) m, 0.0), y ((std::size_t) m);
        for (int i = 0; i < half; ++i)
            loud[(std::size_t) i] = 300.0 * next();
        int strict = 0, tolerant = 0;
        double silent = 0.0;
        for (int trial = 0; trial < 200; ++trial)
        {
            const auto A = coupled();
            fxme::math::SparseLU mixed;
            mixed.prepare (m);
            mixed.growthLimit = 1.0e12;
            mixed.addNonZeros (A.data());
            if (! mixed.analyse (A.data()))
                continue;
            const double kept = mixed.noise;
            mixed.noise = 0.0;
            strict += mixed.solveVerified (A.data(), loud.data(), y.data()) ? 0 : 1;
            mixed.noise = kept;
            tolerant += mixed.solveVerified (A.data(), loud.data(), y.data()) ? 0 : 1;
            double largest = 0.0, off = 0.0;
            for (int i = 0; i < m; ++i)
                (i < half ? largest : off) = std::max (i < half ? largest : off, std::abs (y[(std::size_t) i]));
            silent = std::max (silent, off / largest);
        }
        std::printf ("  zero beside 300: refused %d times in 200 without the allowance, %d with\n", strict, tolerant);
        check (strict > 0, "asked for its own digits, a zero is refused");
        check (tolerant == 0, "rounding alone is not refused");
        checkBelow (silent, 1e-12, "and what is found there is rounding");
    }

    // Singular, and not a number.
    {
        const std::vector<double> twice { 1.0, 2.0, 2.0, 4.0 }, nan { std::nan (""), 1.0, 1.0, 1.0 };
        fxme::math::SparseLU small;
        small.prepare (2);
        small.addNonZeros (twice.data());
        check (! small.analyse (twice.data()), "singular: analyse() says so");
        check (small.analyse (std::vector<double> { 1.0, 0.5, 0.5, 1.0 }.data()), "regular again");
        check (! small.factor (nan.data()), "NaN: factor() refuses");
        check (! small.analyse (nan.data()), "NaN: analyse() refuses");
    }
}

int main()
{
    std::printf ("FxmeTools/math unit tests\n");
    testStorageMultiply();
    testOrdering();
    testSkylineCholesky();
    testDenseEigensolvers();
    testSubspaceEigensolver();
    testSparseLU();

    std::printf ("\n%s (%d failure%s)\n",
                 failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED",
                 failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
