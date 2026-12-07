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
