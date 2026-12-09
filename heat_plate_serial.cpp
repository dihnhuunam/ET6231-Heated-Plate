#include "heated_plate.h"

#include <chrono>
#include <cmath>

void HeatPlateSerial::compute()
{
    const auto start_time{std::chrono::steady_clock::now()};
    initialize_temperatures();

    // 4. Run Jacobi iterations until the grid converges.
    double diff{epsilon};

    while (diff >= epsilon)
    {
        // 4.1. Save the old temperatures before updating the grid.
        for (int i{0}; i < M; i++)
        {
            for (int j{0}; j < N; j++)
            {
                u[i][j] = w[i][j];
            }
        }

        // 4.2. Average the four neighbors from the old grid.
        for (int i{1}; i < M - 1; i++)
        {
            for (int j{1}; j < N - 1; j++)
            {
                w[i][j] = (u[i - 1][j] + u[i + 1][j] + u[i][j - 1] + u[i][j + 1]) / 4.0;
            }
        }

        // 4.3. Find the largest temperature change.
        diff = 0.0;
        for (int i{1}; i < M - 1; i++)
        {
            for (int j{1}; j < N - 1; j++)
            {
                double d{std::fabs(w[i][j] - u[i][j])};

                if (d > diff)
                {
                    diff = d;
                }
            }
        }
    }
    const auto elapsed{std::chrono::steady_clock::now() - start_time};
    execution_time = std::chrono::duration<double>{elapsed}.count();
}
