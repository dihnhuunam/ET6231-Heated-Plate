#include "heated_plate.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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

int HeatPlate::get_execution_thread_count() const
{
    return execution_thread_count;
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
    return get_speedup(serial_execution_time) / execution_thread_count;
}

double HeatPlate::maximum_absolute_error(const HeatPlate &reference) const
{
    if (M != reference.M || N != reference.N)
    {
        throw std::invalid_argument{"Maximum absolute error requires grids of the same size"};
    }

    double maximum{0.0};
    for (int row{0}; row < M; ++row)
    {
        for (int column{0}; column < N; ++column)
        {
            maximum = std::max(maximum, std::fabs(w[row][column] - reference.w[row][column]));
        }
    }
    return maximum;
}

const std::vector<std::vector<double>> &HeatPlate::get_temperatures() const
{
    return w;
}

bool HeatPlate::is_bitwise_equal(const HeatPlate &reference) const
{
    if (M != reference.M || N != reference.N)
    {
        return false;
    }

    // Each row stores its doubles contiguously. Compare their bytes, including signed zeros.
    for (int row{0}; row < M; ++row)
    {
        if (std::memcmp(w[row].data(), reference.w[row].data(), w[row].size() * sizeof(double)) != 0)
        {
            return false;
        }
    }
    return true;
}

void HeatPlate::initialize_temperatures()
{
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
}
