#include "heated_plate.h"
#include "heated_plate_logger.h"

#include <iostream>
#include <string>
#include <string_view>

namespace
{
bool compute_and_write_csv(HeatedPlate &plate, ComputationMode mode, std::string_view implementation,
                           const std::string &csv_path)
{
    std::cout << "Computing ..." << std::endl;
    plate.start(mode);

    if (!HeatedPlateLogger::write_csv(csv_path, implementation, plate.result()))
    {
        std::cerr << "Could not finish writing " << csv_path << ".\n";
        return false;
    }

    std::cout << "Results written to " << csv_path << '\n';
    return true;
}
} // namespace

bool compute_serial(HeatedPlate &plate, const std::string &csv_path)
{
    return compute_and_write_csv(plate, ComputationMode::SERIAL, "serial", csv_path);
}

bool compute_open_mp(HeatedPlate &plate, const std::string &csv_path)
{
    return compute_and_write_csv(plate, ComputationMode::OPEN_MP, "open_mp", csv_path);
}

bool compute_open_cl(HeatedPlate &plate, const std::string &csv_path)
{
    return compute_and_write_csv(plate, ComputationMode::OPEN_CL, "open_cl", csv_path);
}

int main()
{
    HeatedPlate plate{500, 500};
    return compute_serial(plate, "results.csv") ? 0 : 1;
}
