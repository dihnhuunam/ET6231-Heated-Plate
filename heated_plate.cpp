#include "heated_plate.h"

#include <chrono>
#include <cmath>
#include <stdexcept>

HeatPlate::HeatPlate(int rows, int columns, double epsilon, int thread_count)
    : M{rows}, N{columns}, epsilon{epsilon}, thread_count{thread_count}
{
    if (M < 3 || N < 3)
    {
        throw std::invalid_argument{"Grid must have at least 3 rows and 3 columns"};
    }

    if (!std::isfinite(epsilon) || epsilon <= 0.0)
    {
        throw std::invalid_argument{"Epsilon must be finite and greater than zero"};
    }

    if (thread_count <= 0)
    {
        throw std::invalid_argument{"Thread count must be greater than zero"};
    }

    u.assign(M, std::vector<double>(N));
    w = u;
}

double HeatPlate::get_execution_time() const
{
    return execution_time;
}

double HeatPlate::get_speedup(double serial_execution_time) const
{
    if (!std::isfinite(serial_execution_time) || serial_execution_time <= 0.0)
    {
        throw std::invalid_argument{"Serial execution time must be finite and greater than zero"};
    }
    if (execution_time <= 0.0)
    {
        throw std::logic_error{"A positive execution time is required to compute speedup"};
    }

    return serial_execution_time / execution_time;
}

double HeatPlate::get_efficiency(double serial_execution_time) const
{
    return get_speedup(serial_execution_time) / thread_count;
}

void HeatPlateOpenMP::compute()
{
    throw std::logic_error{"OpenMP computation is not implemented"};
}

void HeatPlateOpenCL::compute()
{
    throw std::logic_error{"OpenCL computation is not implemented"};
}

void HeatPlateSerial::compute()
{
    const auto start_time{std::chrono::steady_clock::now()};

    // 1. Set the boundary temperatures.
    // Left and right boundaries
    for (int i{1}; i < M - 1; i++)
    {
        w[i][0] = 100.0;
        w[i][N - 1] = 100.0;
    }

    // Bottom boundary
    for (int j{0}; j < N; j++)
    {
        w[M - 1][j] = 100.0;
    }

    // Top boundary
    for (int j{0}; j < N; j++)
    {
        w[0][j] = 0.0;
    }

    // 2. Calculate the mean boundary temperature.
    double mean{0.0};
    for (int i{1}; i < M - 1; i++)
    {
        mean += w[i][0] + w[i][N - 1];
    }

    for (int j{0}; j < N; j++)
    {
        mean += w[0][j] + w[M - 1][j];
    }

    mean /= (2.0 * M + 2.0 * N - 4.0);

    // 3. Fill the interior with the boundary mean.
    for (int i{1}; i < M - 1; i++)
    {
        for (int j{1}; j < N - 1; j++)
        {
            w[i][j] = mean;
        }
    }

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
