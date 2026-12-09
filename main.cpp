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

constexpr std::array<std::string_view, 3> compute_types{"serial", "opencl", "openmp"};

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
    const auto results_root{executable.parent_path() / "results"};
    std::filesystem::create_directories(results_root, error);
    if (error)
    {
        std::cerr << "Could not create " << results_root << ": " << error.message() << '\n';
        return {};
    }

    // Reserve a separate directory even when two runs start in the same second.
    const auto base_name{timestamp.str()};
    for (int suffix{0};; ++suffix)
    {
        const auto name{suffix == 0 ? base_name : base_name + "_" + std::to_string(suffix)};
        const auto results_dir{results_root / name};
        if (std::filesystem::create_directory(results_dir, error))
        {
            return results_dir;
        }
        if (error)
        {
            std::cerr << "Could not create " << results_dir << ": " << error.message() << '\n';
            return {};
        }
    }
}

void write_results_rows(std::ostream &csv, const std::array<const HeatPlate *, 3> &solvers, int array_size,
                        int requested_thread_count)
{
    // Keep a fixed CSV column for each solver, including solvers skipped for this run.
    const auto write_row = [&](std::string_view name, auto value) {
        csv << requested_thread_count << ',' << name;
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
    const HeatPlate &serial{*solvers.front()};
    const double serial_time{serial.get_execution_time()};
    write_row("speedup", [serial_time](const HeatPlate &plate) { return plate.get_speedup(serial_time); });
    write_row("efficiency", [serial_time](const HeatPlate &plate) { return plate.get_efficiency(serial_time); });
    write_row("thread_count", [](const HeatPlate &plate) { return plate.get_execution_thread_count(); });

    write_row("array_size", [array_size](const HeatPlate &) { return array_size; });

    // Compare converged grids after timing the solvers. Serial is the reference for both metrics.
    write_row("maximum_absolute_error", [&serial](const HeatPlate &plate) {
        return &plate == &serial ? 0.0 : plate.maximum_absolute_error(serial);
    });
    csv << std::boolalpha;
    write_row("bitwise_equality",
              [&serial](const HeatPlate &plate) { return &plate == &serial || plate.is_bitwise_equal(serial); });
}

void run_benchmark(const std::vector<std::string_view> &selected_types, int array_size, int thread_count,
                   const HeatPlateSerial &serial, std::ostream &csv)
{
    std::optional<HeatPlateOpenMP> open_mp;
    std::optional<HeatPlateOpenCL> open_cl;
    for (const auto compute_type : selected_types)
    {
        if (compute_type == "openmp")
        {
            std::cout << "Computing OpenMP with " << thread_count << " requested threads ..." << std::endl;
            open_mp.emplace(array_size, array_size, epsilon, thread_count).compute();
        }
        else
        {
            std::cout << "Computing OpenCL with " << thread_count << " work-items ..." << std::endl;
            open_cl.emplace(array_size, array_size, epsilon, thread_count).compute();
        }
    }
    write_results_rows(csv, {&serial, open_mp ? &*open_mp : nullptr, open_cl ? &*open_cl : nullptr}, array_size,
                       thread_count);
}

void print_usage(std::ostream &out, std::string_view program)
{
    out << "Usage: " << program << " <compute_type> <array_size> <thread_counts>\n"
        << "       " << program << " --help\n\n"
        << "compute_type  serial, openmp, opencl, or a list containing both parallel solvers.\n"
        << "array_size    Square grid side length (integer of at least 3).\n"
        << "thread_counts A positive integer or a bracketed list of distinct positive integers.\n"
        << "              Serial always uses one thread.\n\n"
        << "Example: " << program << " '[opencl,openmp]' 256 '[1,2, 4, 8]'\n";
}

std::string_view trim_whitespace(std::string_view item)
{
    constexpr std::string_view whitespace{" \t\r\n"};
    const auto start{item.find_first_not_of(whitespace)};
    if (start == std::string_view::npos)
    {
        return {};
    }
    return item.substr(start, item.find_last_not_of(whitespace) - start + 1);
}

std::vector<std::string_view> parse_compute_types(std::string_view argument)
{
    if (std::find(compute_types.begin(), compute_types.end(), argument) != compute_types.end())
    {
        return {argument};
    }
    if (argument.size() < 2 || argument.front() != '[' || argument.back() != ']')
    {
        return {};
    }

    const auto list{argument.substr(1, argument.size() - 2)};
    const auto comma{list.find(',')};
    if (comma == std::string_view::npos)
    {
        return {};
    }
    const auto first{trim_whitespace(list.substr(0, comma))};
    const auto second{trim_whitespace(list.substr(comma + 1))};
    if ((first == "opencl" && second == "openmp") || (first == "openmp" && second == "opencl"))
    {
        return {first, second};
    }
    return {};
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
std::vector<int> parse_thread_counts(std::string_view argument)
{
    if (argument.size() < 2 || argument.front() != '[' || argument.back() != ']')
    {
        const auto count{parse_integer(argument)};
        return count && *count > 0 ? std::vector<int>{*count} : std::vector<int>{};
    }

    argument.remove_prefix(1);
    argument.remove_suffix(1);

    std::vector<int> counts;
    while (true)
    {
        const auto comma{argument.find(',')};
        const auto item{trim_whitespace(argument.substr(0, comma))};
        if (item.empty())
        {
            return {};
        }

        const auto count{parse_integer(item)};
        if (!count || *count <= 0 || std::find(counts.begin(), counts.end(), *count) != counts.end())
        {
            return {};
        }
        counts.push_back(*count);

        if (comma == std::string_view::npos)
        {
            return counts;
        }
        argument.remove_prefix(comma + 1);
    }
}
} // namespace

int main(int argc, char *argv[])
try
{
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

    const auto selected_types{parse_compute_types(argv[1])};
    const auto array_size{parse_integer(argv[2])};
    const auto thread_counts{parse_thread_counts(argv[3])};
    if (selected_types.empty() || !array_size || *array_size < 3 || thread_counts.empty())
    {
        print_usage(std::cerr, argv[0]);
        return 1;
    }

    const auto results_dir{create_results_directory(std::time(nullptr))};
    if (results_dir.empty())
    {
        return 1;
    }

    // Reuse one Serial reference across all thread counts for this grid.
    std::cout << "Grid size: " << *array_size << " x " << *array_size << '\n';
    std::cout << "Computing Serial ..." << std::endl;
    HeatPlateSerial serial{*array_size, *array_size, epsilon};
    serial.compute();

    // Publish one CSV only after every requested configuration finishes.
    std::ostringstream results;
    results << std::setprecision(std::numeric_limits<double>::max_digits10)
            << "requested_thread_count,metric,serial,open_mp,open_cl\n";
    if (selected_types.front() == "serial")
    {
        write_results_rows(results, {&serial, nullptr, nullptr}, *array_size, 1);
    }
    else
    {
        for (const int count : thread_counts)
        {
            run_benchmark(selected_types, *array_size, count, serial, results);
        }
    }

    const auto csv_path{results_dir / "results.csv"};
    std::ofstream csv{csv_path};
    csv << results.str();
    csv.close();
    if (!csv)
    {
        std::cerr << "Could not write " << csv_path << '\n';
        return 1;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
