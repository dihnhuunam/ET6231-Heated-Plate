#include "heated_plate.h"

// Match the host API version to the OpenCL C version used to build the kernel.
#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include <CL/cl_ext.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <type_traits>

namespace
{
constexpr char jacobi_source[] = R"CLC(
#pragma OPENCL EXTENSION cl_khr_fp64 : enable

__kernel void jacobi(__global const double *previous, __global double *next,
                     __global double *changes, int rows, int columns)
{
    const size_t worker = get_global_id(0);
    const size_t worker_count = get_global_size(0);
    double maximum = 0.0;

    // Distribute interior rows across work-items and leave the boundaries fixed.
    for (size_t row = worker + 1; row < (size_t)(rows - 1); row += worker_count)
    {
        for (int column = 1; column < columns - 1; ++column)
        {
            const size_t index = row * columns + column;
            const double value = (previous[index - columns] + previous[index + columns] +
                                  previous[index - 1] + previous[index + 1]) / 4.0;
            next[index] = value;
            maximum = fmax(maximum, fabs(value - previous[index]));
        }
    }

    // Return one maximum change per work-item for the host convergence check.
    changes[worker] = maximum;
}
)CLC";

// Release OpenCL resources automatically when leaving scope, including on errors.
template <typename Handle, auto Release>
using OpenCLHandle = std::unique_ptr<std::remove_pointer_t<Handle>, decltype(Release)>;

void check(cl_int status, const char *operation)
{
    if (status != CL_SUCCESS)
    {
        throw std::runtime_error{std::string{operation} + " failed (OpenCL error " + std::to_string(status) + ')'};
    }
}

cl_device_id select_device()
{
    // Ask the OpenCL loader for platforms registered on this system.
    cl_uint platform_count{};
    const auto status{clGetPlatformIDs(0, nullptr, &platform_count)};
    if (status == CL_PLATFORM_NOT_FOUND_KHR || (status == CL_SUCCESS && platform_count == 0))
    {
        throw HeatPlateOpenCL::Unavailable{"No OpenCL platform found"};
    }
    check(status, "Enumerating OpenCL platforms");

    std::vector<cl_platform_id> platforms(platform_count);
    check(clGetPlatformIDs(platform_count, platforms.data(), nullptr), "Reading OpenCL platforms");

    // Prefer a GPU, then consider any device that can compile and run the FP64 kernel.
    for (const auto type : {cl_device_type{CL_DEVICE_TYPE_GPU}, cl_device_type{CL_DEVICE_TYPE_ALL}})
    {
        for (const auto platform : platforms)
        {
            cl_uint device_count{};
            const auto result{clGetDeviceIDs(platform, type, 0, nullptr, &device_count)};
            if (result == CL_DEVICE_NOT_FOUND)
            {
                continue;
            }
            check(result, "Enumerating OpenCL devices");

            std::vector<cl_device_id> devices(device_count);
            check(clGetDeviceIDs(platform, type, device_count, devices.data(), nullptr), "Reading OpenCL devices");

            for (const auto device : devices)
            {
                cl_device_fp_config double_support{};
                cl_bool available{};
                cl_bool compiler{};
                if (clGetDeviceInfo(device, CL_DEVICE_DOUBLE_FP_CONFIG, sizeof(double_support), &double_support,
                                    nullptr) == CL_SUCCESS &&
                    double_support != 0 &&
                    clGetDeviceInfo(device, CL_DEVICE_AVAILABLE, sizeof(available), &available, nullptr) ==
                        CL_SUCCESS &&
                    available &&
                    clGetDeviceInfo(device, CL_DEVICE_COMPILER_AVAILABLE, sizeof(compiler), &compiler, nullptr) ==
                        CL_SUCCESS &&
                    compiler)
                {
                    return device;
                }
            }
        }
    }
    throw HeatPlateOpenCL::Unavailable{"No available OpenCL device with double precision and an online compiler"};
}
} // namespace

void HeatPlateOpenCL::compute()
{
    // Create a context and an in-order command queue for the selected device.
    const auto device{select_device()};
    cl_int status{};
    const OpenCLHandle<cl_context, clReleaseContext> context{
        clCreateContext(nullptr, 1, &device, nullptr, nullptr, &status), clReleaseContext};
    check(status, "Creating the OpenCL context");
    const OpenCLHandle<cl_command_queue, clReleaseCommandQueue> queue{
        clCreateCommandQueue(context.get(), device, 0, &status), clReleaseCommandQueue};
    check(status, "Creating the OpenCL queue");

    // Compile the Jacobi kernel and include the device build log on failure.
    const char *source{jacobi_source};
    const OpenCLHandle<cl_program, clReleaseProgram> program{
        clCreateProgramWithSource(context.get(), 1, &source, nullptr, &status), clReleaseProgram};
    check(status, "Creating the OpenCL program");
    status = clBuildProgram(program.get(), 1, &device, "-cl-std=CL1.2", nullptr, nullptr);
    if (status != CL_SUCCESS)
    {
        std::size_t log_size{};
        check(clGetProgramBuildInfo(program.get(), device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &log_size),
              "Reading the OpenCL build log size");
        std::vector<char> log(log_size);
        check(clGetProgramBuildInfo(program.get(), device, CL_PROGRAM_BUILD_LOG, log.size(), log.data(), nullptr),
              "Reading the OpenCL build log");
        throw std::runtime_error{std::string{"Building the OpenCL kernel failed: "} +
                                 (log.empty() ? "no build log" : log.data())};
    }

    const OpenCLHandle<cl_kernel, clReleaseKernel> kernel{clCreateKernel(program.get(), "jacobi", &status),
                                                          clReleaseKernel};
    check(status, "Creating the Jacobi kernel");

    // Time the solve and its transfers after the one-time OpenCL setup and compilation.
    const auto start_time{std::chrono::steady_clock::now()};
    initialize_temperatures();

    // Flatten the initial temperatures into the row-major layout used by the kernel.
    const auto columns{static_cast<std::size_t>(N)};
    std::vector<double> grid(static_cast<std::size_t>(M) * columns);
    for (std::size_t row{0}; row < w.size(); ++row)
    {
        std::copy(w[row].begin(), w[row].end(), grid.begin() + row * columns);
    }

    const auto workers{static_cast<std::size_t>(thread_count)};
    std::vector<double> changes(workers);
    const auto grid_bytes{grid.size() * sizeof(double)};
    const auto changes_bytes{changes.size() * sizeof(double)};

    // Initialize both grids so their boundary values survive each buffer swap.
    const OpenCLHandle<cl_mem, clReleaseMemObject> first{
        clCreateBuffer(context.get(), CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR, grid_bytes, grid.data(), &status),
        clReleaseMemObject};
    check(status, "Creating the first temperature buffer");
    const OpenCLHandle<cl_mem, clReleaseMemObject> second{
        clCreateBuffer(context.get(), CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR, grid_bytes, grid.data(), &status),
        clReleaseMemObject};
    check(status, "Creating the second temperature buffer");
    const OpenCLHandle<cl_mem, clReleaseMemObject> change_buffer{
        clCreateBuffer(context.get(), CL_MEM_WRITE_ONLY, changes_bytes, nullptr, &status), clReleaseMemObject};
    check(status, "Creating the convergence buffer");

    // Set arguments that stay constant across iterations.
    const auto changes_handle{change_buffer.get()};
    check(clSetKernelArg(kernel.get(), 2, sizeof(changes_handle), &changes_handle), "Setting the convergence buffer");
    const cl_int rows_arg{M};
    const cl_int columns_arg{N};
    check(clSetKernelArg(kernel.get(), 3, sizeof(rows_arg), &rows_arg), "Setting the grid height");
    check(clSetKernelArg(kernel.get(), 4, sizeof(columns_arg), &columns_arg), "Setting the grid width");

    // Alternate source and destination buffers after each Jacobi iteration.
    auto previous{first.get()};
    auto next{second.get()};
    constexpr std::size_t work_group_size{1};
    do
    {
        check(clSetKernelArg(kernel.get(), 0, sizeof(previous), &previous), "Setting the source grid");
        check(clSetKernelArg(kernel.get(), 1, sizeof(next), &next), "Setting the destination grid");
        check(clEnqueueNDRangeKernel(queue.get(), kernel.get(), 1, nullptr, &workers, &work_group_size, 0, nullptr,
                                     nullptr),
              "Launching the Jacobi kernel");

        // The blocking read waits for the kernel and returns one maximum per work-item.
        check(clEnqueueReadBuffer(queue.get(), changes_handle, CL_TRUE, 0, changes_bytes, changes.data(), 0, nullptr,
                                  nullptr),
              "Reading the temperature changes");
        std::swap(previous, next);
    } while (*std::max_element(changes.begin(), changes.end()) >= epsilon);

    // Copy the final grid back into the format used by the benchmark comparisons.
    check(clEnqueueReadBuffer(queue.get(), previous, CL_TRUE, 0, grid_bytes, grid.data(), 0, nullptr, nullptr),
          "Reading the converged grid");
    for (std::size_t row{0}; row < w.size(); ++row)
    {
        std::copy_n(grid.begin() + row * columns, columns, w[row].begin());
    }

    execution_thread_count = thread_count;
    execution_time = std::chrono::duration<double>{std::chrono::steady_clock::now() - start_time}.count();
}
