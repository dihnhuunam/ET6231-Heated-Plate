#include "heated_plate_logger.h"

#include <csv.hpp>
#include <fstream>
#include <tuple>

bool HeatedPlateLogger::write_csv(const std::string &path, std::string_view implementation,
                                  const HeatedPlate::Result &result)
{
    std::ofstream output{path};
    if (!output)
    {
        return false;
    }

    csv::set_decimal_places(15);
    {
        auto writer{csv::make_csv_writer(output)};
        writer << std::make_tuple("implementation", "rows", "columns", "tolerance", "boundary_mean", "iterations",
                                  "final_difference", "center_temperature", "elapsed_seconds");
        writer << std::make_tuple(implementation, result.rows, result.columns, result.tolerance, result.boundary_mean,
                                  result.iterations, result.final_difference, result.center_temperature,
                                  result.elapsed_seconds);
        writer.flush();
    }

    output.close();
    return static_cast<bool>(output);
}

bool HeatedPlateLogger::write_temperature_csv(const std::string &path, const HeatedPlate &plate)
{
    std::ofstream output{path};
    if (!output)
    {
        return false;
    }

    csv::set_decimal_places(15);
    {
        auto writer{csv::make_csv_writer(output)};
        for (const auto &row : plate.temperatures())
        {
            writer << row;
        }
        writer.flush();
    }
    output.close();
    return static_cast<bool>(output);
}

bool HeatedPlateLogger::write_convergence_csv(const std::string &path, const HeatedPlate &plate)
{
    std::ofstream output{path};
    if (!output)
    {
        return false;
    }

    csv::set_decimal_places(15);
    {
        auto writer{csv::make_csv_writer(output)};
        writer << std::make_tuple("iteration", "maximum_difference");
        const auto &differences{plate.differences()};
        for (std::size_t i{0}; i < differences.size(); ++i)
        {
            writer << std::make_tuple(i + 1, differences[i]);
        }
        writer.flush();
    }
    output.close();
    return static_cast<bool>(output);
}
