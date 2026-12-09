#include "heated_plate.h"

#include <charconv>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string_view>

namespace
{
bool write_results_csv(const HeatPlateSerial &serial, const HeatPlateOpenMP &open_mp, std::time_t started_at)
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
    const double serial_time{serial.get_execution_time()};
    std::ofstream csv{csv_path};
    csv << std::setprecision(std::numeric_limits<double>::max_digits10) << "metric,serial,open_mp,open_cl\n"
        << "execution_time," << serial_time << ',' << open_mp.get_execution_time() << ",\n"
        << "speedup," << serial.get_speedup(serial_time) << ',' << open_mp.get_speedup(serial_time) << ",\n"
        << "efficiency," << serial.get_efficiency(serial_time) << ',' << open_mp.get_efficiency(serial_time) << ",\n"
        << "thread_count," << serial.get_execution_thread_count() << ',' << open_mp.get_execution_thread_count()
        << ",\n";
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

int main(int argc, char *argv[])
{
    if (argc > 2)
    {
        std::cerr << "Usage: " << argv[0] << " [thread_count]\n";
        return 1;
    }

    int thread_count{1};
    if (argc == 2)
    {
        const std::string_view argument{argv[1]};
        const auto end{argument.data() + argument.size()};
        const auto parsed{std::from_chars(argument.data(), end, thread_count)};
        if (parsed.ec != std::errc{} || parsed.ptr != end || thread_count <= 0)
        {
            std::cerr << "Thread count must be a positive integer.\n";
            return 1;
        }
    }

    constexpr int M{500};
    constexpr int N{500};
    constexpr double epsilon{0.001};
    const auto started_at{std::time(nullptr)};

    HeatPlateSerial serial{M, N, epsilon};
    std::cout << "Computing Serial ..." << std::endl;
    serial.compute();

    HeatPlateOpenMP open_mp{M, N, epsilon, thread_count};
    std::cout << "Computing OpenMP with " << thread_count << " requested threads ..." << std::endl;
    open_mp.compute();

    return write_results_csv(serial, open_mp, started_at) ? 0 : 1;
}
