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

    // 4. Run Jacobi iterations until the grid converges, reusing the same OpenMP team.
#pragma omp parallel num_threads(thread_count)
    {
        // Record the actual team size for efficiency calculations.
#pragma omp single nowait
        actual_thread_count = omp_get_num_threads();

        do
        {
            // 4.1. Save the old temperatures before updating the grid.
            // The implicit barrier ensures that all threads finish copying before any update.
#pragma omp for schedule(static)
            for (int i = 0; i < M; ++i)
            {
                for (int j{0}; j < N; ++j)
                {
                    u[i][j] = w[i][j];
                }
            }

            // 4.2. Average the four neighbors from the old grid.
            // 4.3. Find the largest temperature change in the same loop using an OpenMP reduction.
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

            // 4.4. Check convergence and reset the largest change for the next iteration.
            // The implicit barrier shares the decision with the team.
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
