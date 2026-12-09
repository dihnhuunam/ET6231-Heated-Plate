#pragma once

#include <vector>

class HeatPlate
{
  protected:
    const int M;
    const int N;
    const double epsilon;
    const int thread_count;

    std::vector<std::vector<double>> u; // Previous temperatures.
    std::vector<std::vector<double>> w; // Current temperatures.
    double execution_time{0.0};         // Elapsed seconds from the last completed compute().

  public:
    HeatPlate(int rows, int columns, double epsilon, int thread_count = 1);
    virtual ~HeatPlate() = default;
    virtual void compute() = 0;

    [[nodiscard]] double get_execution_time() const;
    [[nodiscard]] double get_speedup(double serial_execution_time) const;
    [[nodiscard]] double get_efficiency(double serial_execution_time) const;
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
    using HeatPlate::HeatPlate;
    void compute() override;
};
