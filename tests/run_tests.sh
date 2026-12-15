#!/bin/sh
# Host-side unit tests for the bus-node logic (no ESP32 needed). Requires a C++17 compiler.
# CXX can be overridden, e.g. CXX="python -m ziglang c++" on a machine without g++.
set -e
cd "$(dirname "$0")"
mkdir -p build
CXX="${CXX:-g++} -std=c++17 -O1 -Wall -UNDEBUG -Istubs -include esphome_log.h"
$CXX -o build/diag_test diag_test.cpp -lpthread   # bus node + monitor decoders
./build/diag_test
$CXX -o build/climate_map_test climate_map_test.cpp      # thermostat <-> climate entity mapping
./build/climate_map_test
$CXX -c -o build/diag_glue_check.o diag_glue_check.cpp   # compile-only check of the YAML glue code
echo "All tests passed."
