// Workaround for PoCL 1.8 on Ubuntu 22.04, which uses LLVM 11. LLVM 11 does not recognize newer CPUs such as the
// AMD Ryzen 7035 series, reports them as "generic", and PoCL then fails to build kernels with
// "unknown target CPU 'generic'". Preloading this library replaces llvm::sys::getHostCPUName() so that LLVM targets
// Zen 2 (znver2) instead. It changes nothing on disk and only affects the process it is preloaded into:
//
//   LD_PRELOAD=build/release/libpocl_cpu_name.so ./build/release/ET6231HeatedPlate opencl 256 8
#include <cstddef>

namespace llvm
{
// Same layout as llvm::StringRef in LLVM 11: a pointer and a length.
struct StringRef
{
    const char *Data;
    std::size_t Length;
};

namespace sys
{
StringRef getHostCPUName();
} // namespace sys
} // namespace llvm

llvm::StringRef llvm::sys::getHostCPUName()
{
    return {"znver2", 6};
}
