#include "heated_plate.h"

#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

namespace
{
bool write_results_csv(const HeatPlateSerial &plate, std::time_t started_at)
{
    std::error_code error;
    const auto executable{std::filesystem::read_symlink("/proc/self/exe", error)};
    if (error)
    {
        std::cerr << "Could not determine the executable path: " << error.message() << '\n';
        return false;
    }

    const auto local_time{std::localtime(&started_at)};
    if (!local_time)
    {
        std::cerr << "Could not determine the local time.\n";
        return false;
    }

    std::ostringstream timestamp;
    timestamp << std::put_time(local_time, "%Y%m%d_%H_%M_%S");
    const auto results_dir{executable.parent_path() / "results" / timestamp.str()};

    if (!std::filesystem::create_directories(results_dir, error))
    {
        std::cerr << "Could not create " << results_dir << ": "
                  << (error ? error.message() : "directory already exists") << '\n';
        return false;
    }

    const auto csv_path{results_dir / "results.csv"};
    const double serial_time{plate.get_execution_time()};
    std::ofstream csv{csv_path};
    csv << std::setprecision(std::numeric_limits<double>::max_digits10) << "metric,serial,open_mp,open_cl\n"
        << "execution_time," << serial_time << ",,\n"
        << "speedup," << plate.get_speedup(serial_time) << ",,\n"
        << "efficiency," << plate.get_efficiency(serial_time) << ",,\n";
    csv.close();
    if (!csv)
    {
        std::cerr << "Could not write " << csv_path << '\n';
        return false;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return true;
}
} // namespace

int main()
{
    constexpr int M{500};
    constexpr int N{500};
    constexpr double epsilon{0.001};
    const auto started_at{std::time(nullptr)};

    HeatPlateSerial plate{M, N, epsilon};
    std::cout << "Computing ..." << std::endl;
    plate.compute();

    return write_results_csv(plate, started_at) ? 0 : 1;
}
