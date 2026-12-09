#include "heated_plate.h"

#include <array>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

namespace
{
std::filesystem::path create_results_directory(std::time_t started_at)
{
    std::error_code error;
    const auto executable{std::filesystem::read_symlink("/proc/self/exe", error)};
    if (error)
    {
        std::cerr << "Could not determine the executable path: " << error.message() << '\n';
        return {};
    }

    const auto local_time{std::localtime(&started_at)};
    if (!local_time)
    {
        std::cerr << "Could not determine the local time.\n";
        return {};
    }

    std::ostringstream timestamp;
    timestamp << std::put_time(local_time, "%Y%m%d_%H_%M_%S");
    const auto results_dir{executable.parent_path() / "results" / timestamp.str()};

    if (!std::filesystem::create_directories(results_dir, error))
    {
        std::cerr << "Could not create " << results_dir << ": "
                  << (error ? error.message() : "directory already exists") << '\n';
        return {};
    }

    return results_dir;
}

bool write_results_csv(const HeatPlateSerial &serial, const HeatPlateOpenMP *open_mp,
                       const std::filesystem::path &results_dir)
{
    const auto csv_path{results_dir / "results.csv"};
    const double serial_time{serial.get_execution_time()};
    std::ofstream csv{csv_path};
    csv << std::setprecision(std::numeric_limits<double>::max_digits10) << "metric,serial,open_mp,open_cl\n";
    const auto write_row = [&](std::string_view name, auto value) {
        csv << name << ',' << value(serial) << ',';
        if (open_mp)
        {
            csv << value(*open_mp);
        }
        csv << ",\n";
    };
    write_row("execution_time", [](const HeatPlate &plate) { return plate.get_execution_time(); });
    write_row("speedup", [serial_time](const HeatPlate &plate) { return plate.get_speedup(serial_time); });
    write_row("efficiency", [serial_time](const HeatPlate &plate) { return plate.get_efficiency(serial_time); });
    write_row("thread_count", [](const HeatPlate &plate) { return plate.get_execution_thread_count(); });
    csv.close();
    if (!csv)
    {
        std::cerr << "Could not write " << csv_path << '\n';
        return false;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return true;
}

bool run_benchmark(bool run_open_mp, int thread_count, const std::filesystem::path &results_dir)
{
    constexpr int M{500};
    constexpr int N{500};
    constexpr double epsilon{0.001};

    HeatPlateSerial serial{M, N, epsilon};
    std::cout << "Computing Serial ..." << std::endl;
    serial.compute();

    if (!run_open_mp)
    {
        return write_results_csv(serial, nullptr, results_dir);
    }

    HeatPlateOpenMP open_mp{M, N, epsilon, thread_count};
    std::cout << "Computing OpenMP with " << thread_count << " requested threads ..." << std::endl;
    open_mp.compute();

    return write_results_csv(serial, &open_mp, results_dir);
}
} // namespace

int main(int argc, char *argv[])
{
    std::string_view method{argc > 1 ? argv[1] : "openmp"};
    std::string_view threads{argc > 2 ? argv[2] : "1"};
    if (argc == 2 && (method == "1" || method == "2" || method == "4" || method == "8"))
    {
        threads = method;
        method = "openmp";
    }

    constexpr std::array thread_counts{1, 2, 4, 8};
    const bool all_threads{threads == "all"};
    const bool valid_thread_count{threads == "1" || threads == "2" || threads == "4" || threads == "8"};
    if (argc > 3 || (!all_threads && !valid_thread_count) ||
        (method != "serial" && method != "openmp" && method != "opencl" && method != "all"))
    {
        std::cerr << "Usage: " << argv[0] << " [serial|openmp|opencl|all] [1|2|4|8|all]\n";
        return 1;
    }

    if (method == "opencl" || method == "all")
    {
        std::cerr << "OpenCL computation is not implemented.\n";
        if (method == "opencl")
        {
            return 1;
        }
    }

    const auto results_dir{create_results_directory(std::time(nullptr))};
    if (results_dir.empty())
    {
        return 1;
    }

    const bool run_open_mp{method != "serial"};
    if (!all_threads)
    {
        return run_benchmark(run_open_mp, threads.front() - '0', results_dir) ? 0 : 1;
    }

    for (const int count : thread_counts)
    {
        const auto run_dir{results_dir / ("threads_" + std::to_string(count))};
        std::error_code error;
        if (!std::filesystem::create_directory(run_dir, error))
        {
            std::cerr << "Could not create " << run_dir << ": "
                      << (error ? error.message() : "directory already exists") << '\n';
            return 1;
        }
        if (!run_benchmark(run_open_mp, count, run_dir))
        {
            return 1;
        }
    }
    return 0;
}
