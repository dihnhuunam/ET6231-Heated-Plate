#pragma once

#include <stdexcept>
#include <vector>

class HeatPlate
{
  public:
    HeatPlate(int rows, int columns, double epsilon, int thread_count = 1);
    virtual ~HeatPlate() = default;
    virtual void compute() = 0;

    [[nodiscard]] double get_execution_time() const;
    [[nodiscard]] int get_execution_thread_count() const;
    [[nodiscard]] double get_speedup(double serial_execution_time) const;
    [[nodiscard]] double get_efficiency(double serial_execution_time) const;
    [[nodiscard]] double maximum_absolute_error(const HeatPlate &reference) const;
    [[nodiscard]] bool is_bitwise_equal(const HeatPlate &reference) const;
    // Temperatures from the last completed compute(), row 0 being the top (cold) edge.
    [[nodiscard]] const std::vector<std::vector<double>> &get_temperatures() const;

  protected:
    void initialize_temperatures();

    const int M;
    const int N;
    const double epsilon;
    const int thread_count;

    std::vector<std::vector<double>> u; // Previous temperatures.
    std::vector<std::vector<double>> w; // Current temperatures.
    double execution_time{0.0};         // Elapsed seconds from the last completed compute().
    int execution_thread_count{1};
};

class HeatPlateSerial : public HeatPlate
{
  public:
    using HeatPlate::HeatPlate;
    void compute() override;
};

class HeatPlateOpenMP : public HeatPlate
{
  public:
    using HeatPlate::HeatPlate;
    void compute() override;
};

class HeatPlateOpenCL : public HeatPlate
{
  public:
    class Unavailable : public std::runtime_error
    {
      public:
        using std::runtime_error::runtime_error;
    };

    using HeatPlate::HeatPlate;
    void compute() override;
};
