#include "heated_plate.h"

#include <chrono>
#include <cmath>
#include <omp.h>

void HeatPlateOpenMP::compute()
{
    const auto start_time{std::chrono::steady_clock::now()};
    initialize_temperatures();

    double diff{0.0};
    bool converged{false};
    int actual_thread_count{1};

    // Reuse the same OpenMP team for all Jacobi iterations.
#pragma omp parallel num_threads(thread_count)
    {
        // Record the actual team size for efficiency calculations.
#pragma omp single nowait
        actual_thread_count = omp_get_num_threads();

        do
        {
            // Copy the grid row by row. The implicit barrier completes the snapshot before any update.
#pragma omp for schedule(static)
            for (int i = 0; i < M; ++i)
            {
                for (int j{0}; j < N; ++j)
                {
                    u[i][j] = w[i][j];
                }
            }

            // Update interior cells from the snapshot and reduce the largest change across threads.
#pragma omp for schedule(static) reduction(max : diff)
            for (int i = 1; i < M - 1; ++i)
            {
                for (int j{1}; j < N - 1; ++j)
                {
                    w[i][j] = (u[i - 1][j] + u[i + 1][j] + u[i][j - 1] + u[i][j + 1]) / 4.0;
                    const double change{std::fabs(w[i][j] - u[i][j])};
                    if (change > diff)
                    {
                        diff = change;
                    }
                }
            }

            // One thread checks convergence and resets diff. The implicit barrier shares the decision with the team.
#pragma omp single
            {
                converged = diff < epsilon;
                diff = 0.0;
            }
        } while (!converged);
    }

    execution_thread_count = actual_thread_count;
    execution_time = std::chrono::duration<double>{std::chrono::steady_clock::now() - start_time}.count();
}
