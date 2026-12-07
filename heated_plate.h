#pragma once

#include <vector>

enum class ComputationMode
{
    SERIAL,
    OPEN_MP,
    OPEN_CL
};

class HeatedPlate
{
  public:
    // Grid settings and metrics from the last completed run.
    struct Result
    {
        int rows;
        int columns;
        double tolerance;

        double boundary_mean{0.0};
        int iterations{0};
        double final_difference{0.0};
        double center_temperature{0.0};
        double elapsed_seconds{0.0};
    };

  private:
    const int M;
    const int N;
    static constexpr double epsilon{0.001};

    std::vector<std::vector<double>> u; // Previous temperatures.
    std::vector<std::vector<double>> w; // Current temperatures.

    Result result_{M, N, epsilon};
    std::vector<double> differences_;

  public:
    HeatedPlate(int rows, int columns);

    // Run the selected solver and store its result.
    void start(ComputationMode mode);

    const Result &result() const;
    const std::vector<std::vector<double>> &temperatures() const;
    const std::vector<double> &differences() const;

  private:
    // Solver implementations.
    void serial();
    void open_mp();
    void open_cl();

    void save_result(double boundary_mean, int iterations, double final_difference, double elapsed_seconds);
};
