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
#include <utility>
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

void write_results_rows(std::ostream &csv, const std::vector<const HeatPlate *> &solvers, int array_size,
                        int requested_count, std::string_view count_metric)
{
    const auto write_row = [&](std::string_view name, auto value) {
        csv << requested_count << ',' << name;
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
    write_row(count_metric, [](const HeatPlate &plate) { return plate.get_execution_thread_count(); });

    write_row("array_size", [array_size](const HeatPlate &) { return array_size; });

    // Compare converged grids after timing the solvers. Serial is the reference for both metrics.
    write_row("maximum_absolute_error", [&serial](const HeatPlate &plate) {
        return &plate == &serial ? 0.0 : plate.maximum_absolute_error(serial);
    });
    csv << std::boolalpha;
    write_row("bitwise_equality",
              [&serial](const HeatPlate &plate) { return &plate == &serial || plate.is_bitwise_equal(serial); });
}

void print_usage(std::ostream &out, std::string_view program)
{
    out << "Usage: " << program << " [--save-temperatures] serial <array_size> 1\n"
        << "       " << program << " [--save-temperatures] openmp <array_size> <thread_counts>\n"
        << "       " << program << " [--save-temperatures] opencl <array_size> <work_item_counts>\n"
        << "       " << program
        << " [--save-temperatures] '[opencl,openmp]' <array_size> <work_item_counts> <thread_counts>\n"
        << "       " << program << " --help\n\n"
        << "array_size is a square grid side length of at least 3.\n"
        << "--save-temperatures also writes the converged Serial grid to temperature.csv, one grid row per line.\n"
        << "Each count argument is a positive integer or a bracketed list of distinct positive integers.\n"
        << "For both solvers, count arguments follow the order of the solver list.\n\n"
        << "Example: " << program << " '[opencl,openmp]' 256 '[32,64,128]' '[1,2,4,8]'\n";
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
std::vector<int> parse_counts(std::string_view argument)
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

    // Drop the optional flag so the positional arguments keep their indices.
    const bool save_temperatures{argc > 1 && std::string_view{argv[1]} == "--save-temperatures"};
    if (save_temperatures)
    {
        argv[1] = argv[0];
        ++argv;
        --argc;
    }

    if (argc < 4 || argc > 5)
    {
        print_usage(std::cerr, argv[0]);
        return 1;
    }

    const auto selected_types{parse_compute_types(argv[1])};
    const auto array_size{parse_integer(argv[2])};
    if (selected_types.empty() || !array_size || *array_size < 3 || argc != 3 + static_cast<int>(selected_types.size()))
    {
        print_usage(std::cerr, argv[0]);
        return 1;
    }

    std::vector<std::vector<int>> counts_by_solver;
    for (std::size_t index{0}; index < selected_types.size(); ++index)
    {
        auto counts{parse_counts(argv[3 + index])};
        if (counts.empty())
        {
            print_usage(std::cerr, argv[0]);
            return 1;
        }
        counts_by_solver.push_back(std::move(counts));
    }
    const auto results_dir{create_results_directory(std::time(nullptr))};
    if (results_dir.empty())
    {
        return 1;
    }

    // Reuse one Serial reference across all configurations for this grid.
    std::cout << "Grid size: " << *array_size << " x " << *array_size << '\n';
    std::cout << "Computing Serial ..." << std::endl;
    HeatPlateSerial serial{*array_size, *array_size, epsilon};
    serial.compute();

    std::vector<std::pair<std::filesystem::path, std::string>> outputs;
    if (save_temperatures)
    {
        // Every parallel grid is checked bit for bit against this one, so it stands for all solvers.
        std::ostringstream grid;
        grid << std::fixed << std::setprecision(6);
        for (const auto &row : serial.get_temperatures())
        {
            for (std::size_t column{0}; column < row.size(); ++column)
            {
                grid << (column ? "," : "") << row[column];
            }
            grid << '\n';
        }
        outputs.emplace_back(results_dir / "temperature.csv", grid.str());
    }
    for (std::size_t index{0}; index < selected_types.size(); ++index)
    {
        const auto type{selected_types[index]};
        std::ostringstream results;
        results << std::setprecision(std::numeric_limits<double>::max_digits10);
        if (type == "serial")
        {
            results << "requested_thread_count,metric,serial,open_mp,open_cl\n";
            write_results_rows(results, {&serial, nullptr, nullptr}, *array_size, 1, "thread_count");
            outputs.emplace_back(results_dir / "results.csv", results.str());
            continue;
        }

        const bool is_openmp{type == "openmp"};
        const auto count_metric{is_openmp ? "thread_count" : "work_item_count"};
        results << "requested_" << count_metric << ",metric,serial," << (is_openmp ? "open_mp" : "open_cl") << '\n';
        for (const int count : counts_by_solver[index])
        {
            if (is_openmp)
            {
                std::cout << "Computing OpenMP with " << count << " requested threads ..." << std::endl;
                HeatPlateOpenMP plate{*array_size, *array_size, epsilon, count};
                plate.compute();
                write_results_rows(results, {&serial, &plate}, *array_size, count, count_metric);
            }
            else
            {
                std::cout << "Computing OpenCL with " << count << " work-items ..." << std::endl;
                HeatPlateOpenCL plate{*array_size, *array_size, epsilon, count};
                plate.compute();
                write_results_rows(results, {&serial, &plate}, *array_size, count, count_metric);
            }
        }
        outputs.emplace_back(results_dir / (is_openmp ? "results_openmp.csv" : "results_opencl.csv"), results.str());
    }

    for (const auto &[csv_path, content] : outputs)
    {
        std::ofstream csv{csv_path};
        csv << content;
        csv.close();
        if (!csv)
        {
            std::cerr << "Could not write " << csv_path << '\n';
            return 1;
        }
        std::cout << "Results written to " << csv_path << '\n';
    }
    return 0;
}
catch (const std::exception &error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
