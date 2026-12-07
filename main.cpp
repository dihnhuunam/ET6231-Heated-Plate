#include "heated_plate.h"
#include "heated_plate_logger.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace
{
std::string run_timestamp()
{
    const auto now{std::chrono::system_clock::now()};
    const auto seconds{std::chrono::floor<std::chrono::seconds>(now)};
    const auto micros{std::chrono::duration_cast<std::chrono::microseconds>(now - seconds).count()};
    const auto time{std::chrono::system_clock::to_time_t(seconds)};
    std::ostringstream timestamp;
    timestamp << std::put_time(std::gmtime(&time), "%Y%m%dT%H%M%S") << '_' << std::setfill('0') << std::setw(6)
              << micros << 'Z';
    return timestamp.str();
}

bool compute_and_write_csv(HeatedPlate &plate, ComputationMode mode, std::string_view implementation,
                           const std::string &timestamp)
{
    const std::filesystem::path results_dir{"results"};
    std::error_code error;
    std::filesystem::create_directories(results_dir, error);
    if (error)
    {
        std::cerr << "Could not create the results directory: " << error.message() << '\n';
        return false;
    }

    const std::string suffix{"_" + timestamp + ".csv"};
    const auto csv_path{(results_dir / ("results" + suffix)).string()};
    std::cout << "Computing ..." << std::endl;
    plate.start(mode);

    if (!HeatedPlateLogger::write_csv(csv_path, implementation, plate.result()))
    {
        std::cerr << "Could not finish writing " << csv_path << ".\n";
        return false;
    }

    if (!HeatedPlateLogger::write_temperature_csv((results_dir / ("temperature" + suffix)).string(), plate) ||
        !HeatedPlateLogger::write_convergence_csv((results_dir / ("convergence" + suffix)).string(), plate))
    {
        std::cerr << "Could not finish writing the plot data CSV files.\n";
        return false;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return true;
}
} // namespace

bool compute_serial(HeatedPlate &plate)
{
    return compute_and_write_csv(plate, ComputationMode::SERIAL, "serial", run_timestamp());
}

bool compute_open_mp(HeatedPlate &plate)
{
    return compute_and_write_csv(plate, ComputationMode::OPEN_MP, "open_mp", run_timestamp());
}

bool compute_open_cl(HeatedPlate &plate)
{
    return compute_and_write_csv(plate, ComputationMode::OPEN_CL, "open_cl", run_timestamp());
}

int main()
{
    HeatedPlate plate{500, 500};
    return compute_serial(plate) ? 0 : 1;
}
