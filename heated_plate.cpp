#include "heated_plate.h"

#include <chrono>
#include <cmath>
#include <stdexcept>

HeatedPlate::HeatedPlate(int rows, int columns) : M{rows}, N{columns}
{
    if (M < 3 || N < 3)
    {
        throw std::invalid_argument{"Grid must have at least 3 rows and 3 columns"};
    }

    u.assign(M, std::vector<double>(N));
    w = u;
}

void HeatedPlate::start(ComputationMode mode)
{
    switch (mode)
    {
    case ComputationMode::SERIAL:
        serial();
        break;
    case ComputationMode::OPEN_MP:
        open_mp();
        break;
    case ComputationMode::OPEN_CL:
        open_cl();
        break;
    default:
        throw std::invalid_argument{"Unknown computation mode"};
    }
}

void HeatedPlate::open_mp()
{
    throw std::logic_error{"OpenMP computation is not implemented"};
}

void HeatedPlate::open_cl()
{
    throw std::logic_error{"OpenCL computation is not implemented"};
}

void HeatedPlate::serial()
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

    // 4. Run Jacobi iterations until the grid converges.
    double diff{epsilon};
    int iterations{0};
    differences_.clear();
    const auto start{std::chrono::steady_clock::now()};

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

        ++iterations;
        differences_.push_back(diff);
    }

    // 5. Record the result and elapsed time.
    const auto end{std::chrono::steady_clock::now()};
    save_result(mean, iterations, diff, std::chrono::duration<double>(end - start).count());
}

void HeatedPlate::save_result(double boundary_mean, int iterations, double final_difference, double elapsed_seconds)
{
    result_ = {M, N, epsilon, boundary_mean, iterations, final_difference, w[M / 2][N / 2], elapsed_seconds};
}

const HeatedPlate::Result &HeatedPlate::result() const
{
    return result_;
}

const std::vector<std::vector<double>> &HeatedPlate::temperatures() const
{
    return w;
}

const std::vector<double> &HeatedPlate::differences() const
{
    return differences_;
}
