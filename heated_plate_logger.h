#pragma once

#include "heated_plate.h"

#include <string>
#include <string_view>

class HeatedPlateLogger
{
  public:
    [[nodiscard]] static bool write_csv(const std::string &path, std::string_view implementation,
                                        const HeatedPlate::Result &result);
    [[nodiscard]] static bool write_temperature_csv(const std::string &path, const HeatedPlate &plate);
    [[nodiscard]] static bool write_convergence_csv(const std::string &path, const HeatedPlate &plate);
};
