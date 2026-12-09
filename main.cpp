#include "heated_plate.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
constexpr double epsilon{0.001};

// Supported compute modes and the values expanded by each "all" argument.
constexpr std::array grid_sizes{256, 512};
constexpr std::array thread_counts{1, 2, 4, 8};
constexpr std::array<std::string_view, 4> compute_modes{"serial", "opencl", "openmp", "all"};

std::filesystem::path create_results_directory(std::time_t started_at)
{
    // Keep results next to the executable regardless of the working directory.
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

bool write_results_csv(const std::array<const HeatPlate *, 3> &solvers, const std::filesystem::path &results_dir)
{
    const auto csv_path{results_dir / "results.csv"};
    std::ofstream csv{csv_path};
    csv << std::setprecision(std::numeric_limits<double>::max_digits10) << "metric,serial,open_mp,open_cl\n";

    // Keep a fixed CSV column for each solver, including solvers skipped for this run.
    const auto write_row = [&](std::string_view name, auto value) {
        csv << name;
        for (const auto *solver : solvers)
        {
            csv << ',';
            if (solver)
            {
                csv << value(*solver);
            }
        }
        csv << '\n';
    };

    write_row("execution_time", [](const HeatPlate &plate) { return plate.get_execution_time(); });

    // Speedup and efficiency require the Serial timing from this grid.
    const double serial_time{solvers.front()->get_execution_time()};
    write_row("speedup", [serial_time](const HeatPlate &plate) { return plate.get_speedup(serial_time); });
    write_row("efficiency", [serial_time](const HeatPlate &plate) { return plate.get_efficiency(serial_time); });
    write_row("thread_count", [](const HeatPlate &plate) { return plate.get_execution_thread_count(); });

    // Closing the file flushes buffered output so any write failure can be reported.
    csv.close();
    if (!csv)
    {
        std::cerr << "Could not write " << csv_path << '\n';
        return false;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return true;
}

bool run_benchmark(std::string_view compute, int array_size, int thread_count, const HeatPlateSerial &serial,
                   const std::filesystem::path &results_dir)
{
    const bool run_all{compute == "all"};

    std::optional<HeatPlateOpenMP> open_mp;
    std::optional<HeatPlateOpenCL> open_cl;

    // Run the selected parallel solvers using the requested thread or work-item count.
    if (run_all || compute == "openmp")
    {
        std::cout << "Computing OpenMP with " << thread_count << " requested threads ..." << std::endl;
        open_mp.emplace(array_size, array_size, epsilon, thread_count).compute();
    }

    if (run_all || compute == "opencl")
    {
        try
        {
            std::cout << "Computing OpenCL with " << thread_count << " work-items ..." << std::endl;
            open_cl.emplace(array_size, array_size, epsilon, thread_count).compute();
        }
        catch (const HeatPlateOpenCL::Unavailable &error)
        {
            // An explicit OpenCL run requires a device. A combined run can save the other timings.
            if (!run_all)
            {
                throw;
            }

            std::cerr << error.what() << '\n';
            open_cl.reset();
        }
    }

    // Write solver timings and metrics relative to the Serial baseline.
    return write_results_csv({&serial, open_mp ? &*open_mp : nullptr, open_cl ? &*open_cl : nullptr}, results_dir);
}

void print_usage(std::ostream &out, std::string_view program)
{
    out << "Usage: " << program << " <serial|opencl|openmp|all> <array_size|all> <1|2|4|8|all>\n"
        << "       " << program << " --help\n\n"
        << "compute        Select a solver or use all to run all three.\n"
        << "array_size     Square grid side length (at least 3). Use all for 256, 512, 1024, 2048, 4096.\n"
        << "thread_counts  OpenMP threads or OpenCL work-items. Use all for 1, 2, 4, 8.\n\n"
        << "Example: " << program << " all 256 all\n";
}

std::optional<int> parse_integer(std::string_view argument)
{
    int value{};
    const auto end{argument.data() + argument.size()};
    const auto result{std::from_chars(argument.data(), end, value)};

    // Require the full argument to be a representable integer.
    if (result.ec != std::errc{} || result.ptr != end)
    {
        return std::nullopt;
    }

    return value;
}
} // namespace

int main(int argc, char *argv[])
try
{
    // 1. Read and validate the compute mode, grid size, and thread count.
    if (argc == 2 && std::string_view{argv[1]} == "--help")
    {
        print_usage(std::cout, argv[0]);
        return 0;
    }

    if (argc != 4)
    {
        print_usage(std::cerr, argv[0]);
        return 1;
    }

    const std::string_view compute{argv[1]};
    const std::string_view size_argument{argv[2]};
    const std::string_view thread_argument{argv[3]};

    const bool all_sizes{size_argument == "all"};
    const bool all_threads{thread_argument == "all"};
    const auto array_size{parse_integer(size_argument)};
    const auto thread_count{parse_integer(thread_argument)};

    const bool valid_compute{std::find(compute_modes.begin(), compute_modes.end(), compute) != compute_modes.end()};
    const bool valid_size{all_sizes || (array_size && *array_size >= 3)};
    const bool valid_threads{all_threads || (thread_count && std::find(thread_counts.begin(), thread_counts.end(),
                                                                       *thread_count) != thread_counts.end())};
    if (!valid_compute || !valid_size || !valid_threads)
    {
        print_usage(std::cerr, argv[0]);
        return 1;
    }

    // 2. Create one timestamped directory for the entire invocation.
    const auto results_dir{create_results_directory(std::time(nullptr))};
    if (results_dir.empty())
    {
        return 1;
    }

    // 3. Expand each "all" argument into its ordered list of benchmark values.
    const auto sizes{all_sizes ? std::vector<int>(grid_sizes.begin(), grid_sizes.end())
                               : std::vector<int>{*array_size}};
    const auto counts{all_threads ? std::vector<int>(thread_counts.begin(), thread_counts.end())
                                  : std::vector<int>{*thread_count}};

    // 4. Run every grid-size and thread-count combination, with a separate CSV for each.
    for (const int size : sizes)
    {
        const auto size_dir{all_sizes ? results_dir / ("size_" + std::to_string(size)) : results_dir};

        // Measure the one-thread Serial baseline once for this grid size.
        std::cout << "Grid size: " << size << " x " << size << '\n';
        std::cout << "Computing Serial ..." << std::endl;
        HeatPlateSerial serial{size, size, epsilon};
        serial.compute();

        for (const int count : counts)
        {
            const auto run_dir{all_threads ? size_dir / ("threads_" + std::to_string(count)) : size_dir};
            std::error_code error;
            std::filesystem::create_directories(run_dir, error);
            if (error)
            {
                std::cerr << "Could not create " << run_dir << ": " << error.message() << '\n';
                return 1;
            }

            if (!run_benchmark(compute, size, count, serial, run_dir))
            {
                return 1;
            }
        }
    }

    return 0;
}
catch (const std::exception &error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
