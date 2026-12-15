// Analysis helper: repeats the Serial solver while counting Jacobi iterations, checks the result against
// HeatPlateSerial bit for bit, and reports simple properties of the converged grid. Optionally writes the grid
// as raw row-major doubles.
//
// Usage: count_iterations <array_size> [grid_output_path]
#include "heated_plate.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string_view>

namespace
{
constexpr double epsilon{0.001};

class CountingSerial : public HeatPlate
{
  public:
    using HeatPlate::HeatPlate;

    // Same loop as HeatPlateSerial::compute(), with an iteration counter.
    void compute() override
    {
        const auto start_time{std::chrono::steady_clock::now()};
        initialize_temperatures();
        iterations = 0;

        double diff{epsilon};
        while (diff >= epsilon)
        {
            for (int i{0}; i < M; i++)
            {
                for (int j{0}; j < N; j++)
                {
                    u[i][j] = w[i][j];
                }
            }

            for (int i{1}; i < M - 1; i++)
            {
                for (int j{1}; j < N - 1; j++)
                {
                    w[i][j] = (u[i - 1][j] + u[i + 1][j] + u[i][j - 1] + u[i][j + 1]) / 4.0;
                }
            }

            diff = 0.0;
            for (int i{1}; i < M - 1; i++)
            {
                for (int j{1}; j < N - 1; j++)
                {
                    const double d{std::fabs(w[i][j] - u[i][j])};
                    if (d > diff)
                    {
                        diff = d;
                    }
                }
            }
            ++iterations;
        }
        execution_time = std::chrono::duration<double>{std::chrono::steady_clock::now() - start_time}.count();
    }

    [[nodiscard]] long get_iterations() const
    {
        return iterations;
    }

    // Interior range, the largest left-right asymmetry, and the value at (N/2, N/2).
    void report() const
    {
        double minimum{w[1][1]};
        double maximum{w[1][1]};
        double asymmetry{0.0};
        for (int i{1}; i < M - 1; i++)
        {
            for (int j{1}; j < N - 1; j++)
            {
                minimum = std::min(minimum, w[i][j]);
                maximum = std::max(maximum, w[i][j]);
                asymmetry = std::max(asymmetry, std::fabs(w[i][j] - w[i][N - 1 - j]));
            }
        }
        std::printf("interior_min=%.17g interior_max=%.17g max_left_right_asymmetry=%.3g center=%.17g\n", minimum,
                    maximum, asymmetry, w[M / 2][N / 2]);
    }

    [[nodiscard]] bool write_grid(const char *path) const
    {
        std::ofstream out{path, std::ios::binary};
        for (const auto &row : w)
        {
            out.write(reinterpret_cast<const char *>(row.data()),
                      static_cast<std::streamsize>(row.size() * sizeof(double)));
        }
        return static_cast<bool>(out);
    }

  private:
    long iterations{0};
};
} // namespace

int main(int argc, char *argv[])
try
{
    int size{};
    const std::string_view argument{argc > 1 ? argv[1] : ""};
    const auto result{std::from_chars(argument.data(), argument.data() + argument.size(), size)};
    if (argc < 2 || argc > 3 || result.ec != std::errc{} || result.ptr != argument.data() + argument.size() ||
        size < 3)
    {
        std::fprintf(stderr, "Usage: %s <array_size> [grid_output_path]\n", argv[0]);
        return 1;
    }

    CountingSerial counting{size, size, epsilon};
    counting.compute();
    HeatPlateSerial serial{size, size, epsilon};
    serial.compute();

    std::printf("N=%d iterations=%ld counting_time=%.3f serial_time=%.3f bitwise_equal_to_HeatPlateSerial=%s\n", size,
                counting.get_iterations(), counting.get_execution_time(), serial.get_execution_time(),
                counting.is_bitwise_equal(serial) ? "true" : "false");
    counting.report();

    if (argc == 3 && !counting.write_grid(argv[2]))
    {
        std::fprintf(stderr, "Could not write %s\n", argv[2]);
        return 1;
    }
    return counting.is_bitwise_equal(serial) ? 0 : 1;
}
catch (const std::exception &error)
{
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
